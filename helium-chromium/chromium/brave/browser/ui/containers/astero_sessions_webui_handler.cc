// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/browser/ui/containers/astero_sessions_webui_handler.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/stringprintf.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "base/uuid.h"
#include "brave/browser/containers/container_specifier_utils.h"
#include "brave/browser/containers/containers_service_factory.h"
#include "brave/browser/ui/containers/astero_shield_vpn_manager.h"
#include "brave/components/containers/content/browser/storage_partition_utils.h"
#include "brave/components/containers/core/browser/container_proxy_utils.h"
#include "brave/components/containers/core/browser/container_specifier.h"
#include "brave/components/containers/core/browser/containers_service.h"
#include "brave/components/containers/core/browser/pref_names.h"
#include "brave/components/containers/core/browser/prefs.h"
#include "brave/components/containers/core/common/features.h"
#include "brave/components/containers/core/mojom/containers.mojom.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/common/pref_names.h"
#include "chrome/common/webui_url_constants.h"
#include "components/content_settings/core/browser/cookie_settings.h"
#include "components/content_settings/core/common/pref_names.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/helium_noise_tokens.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/storage_partition_config.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_ui.h"
#include "services/network/public/mojom/cookie_manager.mojom.h"
#include "third_party/blink/public/common/peerconnection/webrtc_ip_handling_policy.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/window_open_disposition.h"
#include "url/gurl.h"

namespace containers {

namespace {

std::string SkColorToHex(SkColor color) {
  return base::StringPrintf("#%02x%02x%02x", SkColorGetR(color),
                            SkColorGetG(color), SkColorGetB(color));
}

SkColor HexToSkColor(std::string_view hex, SkColor fallback) {
  if (hex.size() == 7 && hex[0] == '#') {
    hex = hex.substr(1);
  }
  if (hex.size() != 6) {
    return fallback;
  }
  uint32_t value = 0;
  if (!base::HexStringToUInt(hex, &value)) {
    return fallback;
  }
  return SkColorSetRGB((value >> 16) & 0xFF, (value >> 8) & 0xFF,
                       value & 0xFF);
}

void ClearPartitionData(Profile* profile, const std::string& container_id) {
  if (!profile || container_id.empty()) {
    return;
  }
  const content::StoragePartitionConfig config =
      content::StoragePartitionConfig::Create(
          profile, kContainersStoragePartitionDomain, container_id,
          profile->IsOffTheRecord());
  if (content::StoragePartition* partition =
          profile->GetStoragePartition(config, /*can_create=*/false)) {
    partition->ClearData(
        content::StoragePartition::REMOVE_DATA_MASK_ALL,
        /*filter_builder=*/nullptr,
        /*storage_key_policy_matcher=*/base::NullCallback(),
        /*cookie_deletion_filter=*/network::mojom::CookieDeletionFilter::New(),
        /*perform_storage_cleanup=*/true, base::Time(), base::Time::Max(),
        base::DoNothing());
  }
}

}  // namespace

AsteroSessionsWebUIHandler::AsteroSessionsWebUIHandler(Profile* profile)
    : profile_(profile) {}

AsteroSessionsWebUIHandler::~AsteroSessionsWebUIHandler() = default;

void AsteroSessionsWebUIHandler::RegisterMessages() {
  web_ui()->RegisterMessageCallback(
      "asteroGetSessionsState",
      base::BindRepeating(&AsteroSessionsWebUIHandler::HandleGetState,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "asteroCreateSession",
      base::BindRepeating(&AsteroSessionsWebUIHandler::HandleCreateSession,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "asteroUpdateSession",
      base::BindRepeating(&AsteroSessionsWebUIHandler::HandleUpdateSession,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "asteroDeleteSession",
      base::BindRepeating(&AsteroSessionsWebUIHandler::HandleDeleteSession,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "asteroWipeSessionData",
      base::BindRepeating(&AsteroSessionsWebUIHandler::HandleWipeSessionData,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "asteroOpenSessionTab",
      base::BindRepeating(&AsteroSessionsWebUIHandler::HandleOpenSessionTab,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "asteroOpenTempSession",
      base::BindRepeating(&AsteroSessionsWebUIHandler::HandleOpenTempSession,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "asteroSetPrivacyPref",
      base::BindRepeating(&AsteroSessionsWebUIHandler::HandleSetPrivacyPref,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "asteroRegenerateFingerprints",
      base::BindRepeating(
          &AsteroSessionsWebUIHandler::HandleRegenerateFingerprints,
          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "asteroGetShareState",
      base::BindRepeating(&AsteroSessionsWebUIHandler::HandleGetShareState,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "asteroOpenTabPack",
      base::BindRepeating(&AsteroSessionsWebUIHandler::HandleOpenTabPack,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "asteroSetSharePref",
      base::BindRepeating(&AsteroSessionsWebUIHandler::HandleSetSharePref,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "asteroVpnGetState",
      base::BindRepeating(&AsteroSessionsWebUIHandler::HandleVpnGetState,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "asteroVpnRefresh",
      base::BindRepeating(&AsteroSessionsWebUIHandler::HandleVpnRefresh,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "asteroVpnConnect",
      base::BindRepeating(&AsteroSessionsWebUIHandler::HandleVpnConnect,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "asteroVpnDisconnect",
      base::BindRepeating(&AsteroSessionsWebUIHandler::HandleVpnDisconnect,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "asteroVpnLoginKey",
      base::BindRepeating(&AsteroSessionsWebUIHandler::HandleVpnLoginKey,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "asteroVpnSaveSettings",
      base::BindRepeating(&AsteroSessionsWebUIHandler::HandleVpnSaveSettings,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "asteroVpnCheckout",
      base::BindRepeating(&AsteroSessionsWebUIHandler::HandleVpnCheckout,
                          base::Unretained(this)));
}

void AsteroSessionsWebUIHandler::HandleGetState(const base::ListValue& args) {
  if (args.empty()) {
    return;
  }
  AllowJavascript();
  ResolveJavascriptCallback(args[0], base::Value(BuildStateDict()));
}

void AsteroSessionsWebUIHandler::HandleCreateSession(
    const base::ListValue& args) {
  if (args.size() < 4 || !profile_ || profile_->IsOffTheRecord() ||
      !base::FeatureList::IsEnabled(features::kContainers)) {
    return;
  }
  AllowJavascript();

  std::string name = std::string(
      base::TrimWhitespaceASCII(args[1].GetString(), base::TRIM_ALL));
  const std::string& color_hex = args[2].GetString();
  std::string proxy_str = std::string(
      base::TrimWhitespaceASCII(args[3].GetString(), base::TRIM_ALL));

  if (!name.empty()) {
    PrefService* prefs = profile_->GetPrefs();
    auto list = GetContainersFromPrefs(*prefs);
    const std::string new_id =
        base::Uuid::GenerateRandomV4().AsLowercaseString();
    const SkColor color =
        HexToSkColor(color_hex, SkColorSetRGB(0x5B, 0x8C, 0xFF));
    list.push_back(
        mojom::Container::New(new_id, name, mojom::Icon::kPersonal, color));
    SetContainersToPrefs(list, *prefs);

    if (!proxy_str.empty()) {
      ScopedDictPrefUpdate update(prefs, prefs::kContainerProxies);
      update->Set(new_id, proxy_str);
    }
  }

  ResolveJavascriptCallback(args[0], base::Value(BuildStateDict()));
}

void AsteroSessionsWebUIHandler::HandleUpdateSession(
    const base::ListValue& args) {
  if (args.size() < 5 || !profile_ || profile_->IsOffTheRecord() ||
      !base::FeatureList::IsEnabled(features::kContainers)) {
    return;
  }
  AllowJavascript();

  const std::string& id = args[1].GetString();
  std::string name = std::string(
      base::TrimWhitespaceASCII(args[2].GetString(), base::TRIM_ALL));
  const std::string& color_hex = args[3].GetString();
  std::string proxy_str = std::string(
      base::TrimWhitespaceASCII(args[4].GetString(), base::TRIM_ALL));

  if (!id.empty()) {
    PrefService* prefs = profile_->GetPrefs();
    auto list = GetContainersFromPrefs(*prefs);
    for (auto& container : list) {
      if (container->id == id) {
        if (!name.empty()) {
          container->name = name;
        }
        if (!color_hex.empty()) {
          container->background_color =
              HexToSkColor(color_hex, container->background_color);
        }
        break;
      }
    }
    SetContainersToPrefs(list, *prefs);

    ScopedDictPrefUpdate update(prefs, prefs::kContainerProxies);
    if (proxy_str.empty()) {
      update->Remove(id);
    } else {
      update->Set(id, proxy_str);
    }
  }

  ResolveJavascriptCallback(args[0], base::Value(BuildStateDict()));
}

void AsteroSessionsWebUIHandler::HandleDeleteSession(
    const base::ListValue& args) {
  if (args.size() < 2 || !profile_ || profile_->IsOffTheRecord() ||
      !base::FeatureList::IsEnabled(features::kContainers)) {
    return;
  }
  AllowJavascript();

  const std::string& id = args[1].GetString();
  if (!id.empty()) {
    PrefService* prefs = profile_->GetPrefs();
    auto list = GetContainersFromPrefs(*prefs);
    std::erase_if(list, [&](const auto& c) { return c->id == id; });
    SetContainersToPrefs(list, *prefs);

    {
      ScopedDictPrefUpdate update(prefs, prefs::kContainerProxies);
      update->Remove(id);
    }
    ClearPartitionData(profile_, id);
  }

  ResolveJavascriptCallback(args[0], base::Value(BuildStateDict()));
}

void AsteroSessionsWebUIHandler::HandleWipeSessionData(
    const base::ListValue& args) {
  if (args.size() < 2 || !profile_) {
    return;
  }
  AllowJavascript();

  const std::string& id = args[1].GetString();
  if (!id.empty()) {
    ClearPartitionData(profile_, id);
    content::RegenerateHeliumNoiseTokens(profile_);
  }

  ResolveJavascriptCallback(args[0], base::Value(BuildStateDict()));
}

void AsteroSessionsWebUIHandler::HandleOpenSessionTab(
    const base::ListValue& args) {
  if (args.size() < 2 || !profile_) {
    return;
  }
  AllowJavascript();
  const std::string& id = args[1].GetString();
  const std::string url_str = args.size() >= 3 ? args[2].GetString() : "";
  OpenUrlInSession(id, url_str);
  ResolveJavascriptCallback(args[0], base::Value(true));
}

void AsteroSessionsWebUIHandler::HandleOpenTempSession(
    const base::ListValue& args) {
  if (args.empty() || !profile_ || profile_->IsOffTheRecord() ||
      !base::FeatureList::IsEnabled(features::kContainers)) {
    return;
  }
  AllowJavascript();
  const std::string url_str = args.size() >= 2 ? args[1].GetString() : "";
  if (auto* service = ContainersServiceFactory::GetForProfile(profile_)) {
    if (auto temp = service->CreateAndPersistTemporaryContainer()) {
      OpenUrlInSession(temp->id, url_str);
    }
  }
  ResolveJavascriptCallback(args[0], base::Value(true));
}

void AsteroSessionsWebUIHandler::HandleSetPrivacyPref(
    const base::ListValue& args) {
  if (args.size() < 3 || !profile_) {
    return;
  }
  AllowJavascript();
  const std::string& key = args[1].GetString();
  const bool enabled = args[2].GetBool();
  PrefService* prefs = profile_->GetPrefs();

  if (key == "noiseEnabled") {
    prefs->SetBoolean(::prefs::kHeliumNoiseEnabled, enabled);
  } else if (key == "webrtcLeakProtection") {
    prefs->SetString(
        ::prefs::kWebRTCIPHandlingPolicy,
        enabled ? blink::kWebRTCIPHandlingDisableNonProxiedUdp
                : blink::kWebRTCIPHandlingDefaultPublicInterfaceOnly);
  } else if (key == "blockThirdPartyCookies") {
    prefs->SetInteger(
        ::prefs::kCookieControlsMode,
        static_cast<int>(
            enabled ? content_settings::CookieControlsMode::kBlockThirdParty
                    : content_settings::CookieControlsMode::kIncognitoOnly));
  } else if (key == "gpcEnabled") {
    prefs->SetBoolean(::prefs::kHeliumGlobalPrivacyControl, enabled);
  } else if (key == "dntEnabled") {
    prefs->SetBoolean(::prefs::kEnableDoNotTrack, enabled);
  } else if (key == "httpsFirstEnabled") {
    prefs->SetBoolean(::prefs::kHttpsFirstBalancedMode, enabled);
  }

  ResolveJavascriptCallback(args[0], base::Value(BuildStateDict()));
}

void AsteroSessionsWebUIHandler::HandleRegenerateFingerprints(
    const base::ListValue& args) {
  if (args.empty() || !profile_) {
    return;
  }
  AllowJavascript();
  content::RegenerateHeliumNoiseTokens(profile_);
  ResolveJavascriptCallback(args[0], base::Value(BuildStateDict()));
}

void AsteroSessionsWebUIHandler::HandleGetShareState(
    const base::ListValue& args) {
  if (args.empty() || !profile_) {
    return;
  }
  AllowJavascript();
  ResolveJavascriptCallback(args[0], base::Value(BuildShareStateDict()));
}

void AsteroSessionsWebUIHandler::HandleOpenTabPack(
    const base::ListValue& args) {
  if (args.size() < 2 || !profile_ || !args[1].is_list()) {
    return;
  }
  AllowJavascript();

  const bool in_new_session = args.size() >= 3 && args[2].is_bool() &&
                              args[2].GetBool();
  std::string session_name =
      args.size() >= 4 && args[3].is_string()
          ? std::string(base::TrimWhitespaceASCII(args[3].GetString(),
                                                  base::TRIM_ALL))
          : std::string();

  std::string container_id;
  if (in_new_session && !profile_->IsOffTheRecord() &&
      base::FeatureList::IsEnabled(features::kContainers)) {
    if (!session_name.empty()) {
      PrefService* prefs = profile_->GetPrefs();
      auto list = GetContainersFromPrefs(*prefs);
      container_id = base::Uuid::GenerateRandomV4().AsLowercaseString();
      list.push_back(mojom::Container::New(container_id, session_name,
                                           mojom::Icon::kPersonal,
                                           SkColorSetRGB(0x1A, 0x73, 0xE8)));
      SetContainersToPrefs(list, *prefs);
    } else if (auto* service =
                   ContainersServiceFactory::GetForProfile(profile_)) {
      if (auto temp = service->CreateAndPersistTemporaryContainer()) {
        container_id = temp->id;
      }
    }
  }

  int opened = 0;
  constexpr int kMaxPackTabs = 30;
  for (const base::Value& entry : args[1].GetList()) {
    if (opened >= kMaxPackTabs) {
      break;
    }
    if (!entry.is_string()) {
      continue;
    }
    const GURL url(entry.GetString());
    if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
      continue;
    }
    OpenUrlInSession(container_id, url.spec());
    ++opened;
  }

  ResolveJavascriptCallback(args[0], base::Value(opened));
}

void AsteroSessionsWebUIHandler::HandleSetSharePref(
    const base::ListValue& args) {
  if (args.size() < 3 || !profile_) {
    return;
  }
  AllowJavascript();
  const std::string& key = args[1].GetString();
  PrefService* prefs = profile_->GetPrefs();

  if (key == "shareBadgeEnabled" && args[2].is_bool()) {
    prefs->SetBoolean(prefs::kAsteroShareBadgeEnabled, args[2].GetBool());
  } else if (key == "referralCode" && args[2].is_string()) {
    std::string clean;
    for (char c : args[2].GetString()) {
      if (base::IsAsciiAlphaNumeric(c) || c == '-' || c == '_') {
        clean.push_back(c);
        if (clean.size() >= 24) {
          break;
        }
      }
    }
    prefs->SetString(prefs::kAsteroReferralCode, clean);
  }

  ResolveJavascriptCallback(args[0], base::Value(BuildShareStateDict()));
}

void AsteroSessionsWebUIHandler::ResolveVpnCallback(std::string callback_id,
                                                    base::DictValue payload) {
  if (!IsJavascriptAllowed()) {
    return;
  }
  ResolveJavascriptCallback(base::Value(callback_id),
                            base::Value(std::move(payload)));
}

void AsteroSessionsWebUIHandler::HandleVpnGetState(
    const base::ListValue& args) {
  if (args.empty() || !args[0].is_string()) {
    return;
  }
  AllowJavascript();
  ResolveJavascriptCallback(
      args[0],
      base::Value(AsteroShieldVpnManager::GetInstance()->BuildStateDict(
          profile_)));
}

void AsteroSessionsWebUIHandler::HandleVpnRefresh(
    const base::ListValue& args) {
  if (args.empty() || !args[0].is_string()) {
    return;
  }
  AllowJavascript();
  AsteroShieldVpnManager::GetInstance()->RefreshFromCloud(
      profile_,
      base::BindOnce(&AsteroSessionsWebUIHandler::ResolveVpnCallback,
                     weak_factory_.GetWeakPtr(), args[0].GetString()));
}

void AsteroSessionsWebUIHandler::HandleVpnConnect(
    const base::ListValue& args) {
  if (args.empty() || !args[0].is_string()) {
    return;
  }
  AllowJavascript();
  const std::string country =
      args.size() >= 2 && args[1].is_string() ? args[1].GetString() : "AUTO";
  AsteroShieldVpnManager::GetInstance()->Connect(
      profile_, country,
      base::BindOnce(&AsteroSessionsWebUIHandler::ResolveVpnCallback,
                     weak_factory_.GetWeakPtr(), args[0].GetString()));
}

void AsteroSessionsWebUIHandler::HandleVpnDisconnect(
    const base::ListValue& args) {
  if (args.empty() || !args[0].is_string()) {
    return;
  }
  AllowJavascript();
  AsteroShieldVpnManager::GetInstance()->Disconnect(
      profile_,
      base::BindOnce(&AsteroSessionsWebUIHandler::ResolveVpnCallback,
                     weak_factory_.GetWeakPtr(), args[0].GetString()));
}

void AsteroSessionsWebUIHandler::HandleVpnLoginKey(
    const base::ListValue& args) {
  if (args.size() < 2 || !args[0].is_string() || !args[1].is_string()) {
    return;
  }
  AllowJavascript();
  AsteroShieldVpnManager::GetInstance()->LoginWithAccountKey(
      profile_, args[1].GetString(),
      base::BindOnce(&AsteroSessionsWebUIHandler::ResolveVpnCallback,
                     weak_factory_.GetWeakPtr(), args[0].GetString()));
}

void AsteroSessionsWebUIHandler::HandleVpnSaveSettings(
    const base::ListValue& args) {
  if (args.size() < 4 || !args[0].is_string() || !args[1].is_string() ||
      !args[2].is_string() || !args[3].is_bool()) {
    return;
  }
  AllowJavascript();
  AsteroShieldVpnManager::GetInstance()->UpdateSettings(
      profile_, args[1].GetString(), args[2].GetString(), args[3].GetBool(),
      base::BindOnce(&AsteroSessionsWebUIHandler::ResolveVpnCallback,
                     weak_factory_.GetWeakPtr(), args[0].GetString()));
}

void AsteroSessionsWebUIHandler::HandleVpnCheckout(
    const base::ListValue& args) {
  if (args.size() < 3 || !args[0].is_string() || !args[1].is_string() ||
      !args[2].is_string()) {
    return;
  }
  AllowJavascript();
  AsteroShieldVpnManager::GetInstance()->RequestCheckout(
      profile_, args[1].GetString(), args[2].GetString(),
      base::BindOnce(&AsteroSessionsWebUIHandler::ResolveVpnCallback,
                     weak_factory_.GetWeakPtr(), args[0].GetString()));
}

base::DictValue AsteroSessionsWebUIHandler::BuildShareStateDict() {
  base::DictValue root;
  if (!profile_) {
    return root;
  }
  PrefService* prefs = profile_->GetPrefs();
  root.Set("shareBadgeEnabled",
           prefs->GetBoolean(prefs::kAsteroShareBadgeEnabled));
  root.Set("referralCode", prefs->GetString(prefs::kAsteroReferralCode));

  int sessions_count = 0;
  if (base::FeatureList::IsEnabled(features::kContainers) &&
      !profile_->IsOffTheRecord()) {
    sessions_count = static_cast<int>(GetContainersFromPrefs(*prefs).size());
  }
  root.Set("sessionsCount", sessions_count);

  base::ListValue tabs_list;
  BrowserWindowInterface* browser = nullptr;
  if (content::WebContents* wc = web_ui()->GetWebContents()) {
    if (tabs::TabInterface* tab = tabs::TabInterface::MaybeGetFromContents(wc)) {
      browser = tab->GetBrowserWindowInterface();
    }
  }
  if (browser) {
    if (TabStripModel* tsm = browser->GetTabStripModel()) {
      const int total = std::min(tsm->count(), 40);
      for (int i = 0; i < total; ++i) {
        content::WebContents* tab_wc = tsm->GetWebContentsAt(i);
        if (!tab_wc) {
          continue;
        }
        const GURL url = tab_wc->GetVisibleURL();
        if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
          continue;
        }
        base::DictValue item;
        std::string title = base::UTF16ToUTF8(tab_wc->GetTitle());
        if (title.empty()) {
          title = std::string(url.host());
        }
        item.Set("title", title);
        item.Set("url", url.spec());
        tabs_list.Append(std::move(item));
      }
    }
  }
  root.Set("tabs", std::move(tabs_list));
  return root;
}

void AsteroSessionsWebUIHandler::OpenUrlInSession(
    const std::string& container_id,
    const std::string& url_str) {
  GURL target(url_str);
  if (!target.is_valid() || target.is_empty()) {
    target = GURL(chrome::kChromeUINewTabURL);
  }

  BrowserWindowInterface* browser = nullptr;
  if (content::WebContents* wc = web_ui()->GetWebContents()) {
    if (tabs::TabInterface* tab = tabs::TabInterface::MaybeGetFromContents(wc)) {
      browser = tab->GetBrowserWindowInterface();
    }
  }

  if (browser) {
    NavigateParams params(browser, target, ui::PAGE_TRANSITION_TYPED);
    params.disposition = WindowOpenDisposition::kNewForegroundTab;
    if (!container_id.empty()) {
      params.storage_partition_config =
          GetStoragePartitionConfigForContainerSpecifier(
              profile_, ContainerId(container_id));
    }
    Navigate(&params);
  } else {
    NavigateParams params(profile_, target, ui::PAGE_TRANSITION_TYPED);
    params.disposition = WindowOpenDisposition::kNewForegroundTab;
    if (!container_id.empty()) {
      params.storage_partition_config =
          GetStoragePartitionConfigForContainerSpecifier(
              profile_, ContainerId(container_id));
    }
    Navigate(&params);
  }
}

base::DictValue AsteroSessionsWebUIHandler::BuildStateDict() {
  base::DictValue root;
  if (!profile_) {
    return root;
  }

  PrefService* prefs = profile_->GetPrefs();
  const base::DictValue& proxies = prefs->GetDict(prefs::kContainerProxies);

  std::string current_id;
  if (base::FeatureList::IsEnabled(features::kContainers) &&
      web_ui()->GetWebContents()) {
    current_id = GetContainerIdForWebContents(web_ui()->GetWebContents());
  }

  root.Set("currentSessionId", current_id);
  root.Set("currentSessionName", "");
  root.Set("currentSessionColor", "");
  root.Set("currentSessionProxy", "");

  if (!current_id.empty() && !profile_->IsOffTheRecord()) {
    if (auto* service = ContainersServiceFactory::GetForProfile(profile_)) {
      if (auto cur = service->GetRuntimeContainerById(current_id)) {
        root.Set("currentSessionName", cur->name);
        root.Set("currentSessionColor", SkColorToHex(cur->background_color));
      }
    }
    if (auto parsed = GetProxyForContainer(*prefs, current_id)) {
      root.Set("currentSessionProxy", parsed->display_host);
    }
  }

  base::ListValue sessions_list;
  if (base::FeatureList::IsEnabled(features::kContainers) &&
      !profile_->IsOffTheRecord()) {
    for (const auto& container : GetContainersFromPrefs(*prefs)) {
      base::DictValue item;
      item.Set("id", container->id);
      item.Set("name", container->name);
      item.Set("color", SkColorToHex(container->background_color));
      const std::string* raw_proxy = proxies.FindString(container->id);
      item.Set("proxy", raw_proxy ? *raw_proxy : "");
      if (raw_proxy && !raw_proxy->empty()) {
        auto parsed = ParseContainerProxyString(*raw_proxy);
        item.Set("proxyHost", parsed ? parsed->display_host : *raw_proxy);
      } else {
        item.Set("proxyHost", "");
      }
      sessions_list.Append(std::move(item));
    }
  }
  root.Set("sessions", std::move(sessions_list));

  base::DictValue privacy;
  privacy.Set("noiseEnabled", prefs->GetBoolean(::prefs::kHeliumNoiseEnabled));
  privacy.Set("webrtcLeakProtection",
              prefs->GetString(::prefs::kWebRTCIPHandlingPolicy) ==
                  blink::kWebRTCIPHandlingDisableNonProxiedUdp);
  privacy.Set("blockThirdPartyCookies",
              prefs->GetInteger(::prefs::kCookieControlsMode) ==
                  static_cast<int>(
                      content_settings::CookieControlsMode::kBlockThirdParty));
  privacy.Set("gpcEnabled",
              prefs->GetBoolean(::prefs::kHeliumGlobalPrivacyControl));
  privacy.Set("dntEnabled", prefs->GetBoolean(::prefs::kEnableDoNotTrack));
  privacy.Set("httpsFirstEnabled",
              prefs->GetBoolean(::prefs::kHttpsFirstBalancedMode));
  root.Set("privacy", std::move(privacy));

  root.Set("vpnConnected", IsShieldVpnRuntimeActive());
  base::ListValue vpn_countries;
  for (const auto& node :
       AsteroShieldVpnManager::GetInstance()->countries()) {
    base::DictValue c;
    c.Set("countryCode", node.country_code);
    c.Set("displayName", node.display_name);
    c.Set("city", node.city);
    c.Set("tier", node.tier);
    vpn_countries.Append(std::move(c));
  }
  root.Set("vpnCountries", std::move(vpn_countries));

  return root;
}

}  // namespace containers
