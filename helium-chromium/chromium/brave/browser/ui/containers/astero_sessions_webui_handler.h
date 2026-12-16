// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_BROWSER_UI_CONTAINERS_ASTERO_SESSIONS_WEBUI_HANDLER_H_
#define BRAVE_BROWSER_UI_CONTAINERS_ASTERO_SESSIONS_WEBUI_HANDLER_H_

#include <string>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/values.h"
#include "content/public/browser/web_ui_message_handler.h"

class Profile;

namespace containers {

// Native WebUI message handler powering the ASTERO Sessions, Privacy, Share,
// and Shield VPN panels embedded in the Start Page (chrome://new-tab-page).
class AsteroSessionsWebUIHandler : public content::WebUIMessageHandler {
 public:
  explicit AsteroSessionsWebUIHandler(Profile* profile);
  AsteroSessionsWebUIHandler(const AsteroSessionsWebUIHandler&) = delete;
  AsteroSessionsWebUIHandler& operator=(const AsteroSessionsWebUIHandler&) =
      delete;
  ~AsteroSessionsWebUIHandler() override;

  // content::WebUIMessageHandler:
  void RegisterMessages() override;

 private:
  void HandleGetState(const base::ListValue& args);
  void HandleCreateSession(const base::ListValue& args);
  void HandleUpdateSession(const base::ListValue& args);
  void HandleDeleteSession(const base::ListValue& args);
  void HandleWipeSessionData(const base::ListValue& args);
  void HandleOpenSessionTab(const base::ListValue& args);
  void HandleOpenTempSession(const base::ListValue& args);
  void HandleSetPrivacyPref(const base::ListValue& args);
  void HandleRegenerateFingerprints(const base::ListValue& args);
  void HandleGetShareState(const base::ListValue& args);
  void HandleOpenTabPack(const base::ListValue& args);
  void HandleSetSharePref(const base::ListValue& args);

  void HandleVpnGetState(const base::ListValue& args);
  void HandleVpnRefresh(const base::ListValue& args);
  void HandleVpnConnect(const base::ListValue& args);
  void HandleVpnDisconnect(const base::ListValue& args);
  void HandleVpnLoginKey(const base::ListValue& args);
  void HandleVpnSaveSettings(const base::ListValue& args);
  void HandleVpnCheckout(const base::ListValue& args);
  void ResolveVpnCallback(std::string callback_id, base::DictValue payload);

  void HandleRadarGetState(const base::ListValue& args);
  void HandleRadarSleepTab(const base::ListValue& args);
  void HandleRadarSleepAll(const base::ListValue& args);
  void HandleRadarActivateTab(const base::ListValue& args);
  void HandleRadarCloseTab(const base::ListValue& args);
  void HandleRadarSetAutoSleep(const base::ListValue& args);

  base::DictValue BuildStateDict();
  base::DictValue BuildShareStateDict();
  base::DictValue BuildRadarStateDict(int last_freed_mb, int last_slept_count);
  void OpenUrlInSession(const std::string& container_id,
                        const std::string& url_str);

  raw_ptr<Profile> profile_;
  base::WeakPtrFactory<AsteroSessionsWebUIHandler> weak_factory_{this};
};

}  // namespace containers

#endif  // BRAVE_BROWSER_UI_CONTAINERS_ASTERO_SESSIONS_WEBUI_HANDLER_H_
