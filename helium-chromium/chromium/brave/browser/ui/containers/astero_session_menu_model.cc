// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/browser/ui/containers/astero_session_menu_model.h"

#include <memory>
#include <utility>

#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "base/strings/utf_string_conversions.h"
#include "brave/browser/containers/container_specifier_utils.h"
#include "brave/browser/containers/containers_service_factory.h"
#include "brave/browser/ui/containers/astero_share_cards.h"
#include "brave/components/containers/core/browser/container_specifier.h"
#include "brave/components/containers/core/browser/containers_service.h"
#include "brave/components/containers/core/browser/pref_names.h"
#include "brave/components/containers/core/common/features.h"
#include "brave/components/containers/core/mojom/containers.mojom.h"
#include "cc/paint/paint_flags.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/common/webui_url_constants.h"
#include "chrome/grit/generated_resources.h"
#include "components/prefs/pref_service.h"
#include "ui/base/models/image_model.h"
#include "ui/base/window_open_disposition.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/image/canvas_image_source.h"
#include "ui/gfx/image/image_skia.h"

namespace containers {

namespace {

constexpr int kCmdNoSession = 90000;
constexpr int kCmdSessionBase = 90001;
constexpr int kMaxMenuSessions = 64;
constexpr int kCmdNewTemporary = 90100;
constexpr int kCmdManageSessions = 90101;
constexpr int kCmdShareTabs = 90102;
constexpr int kSessionDotDipSize = 14;

class SessionDotImageSource : public gfx::CanvasImageSource {
 public:
  explicit SessionDotImageSource(SkColor color)
      : gfx::CanvasImageSource(
            gfx::Size(kSessionDotDipSize, kSessionDotDipSize)),
        color_(color) {}

  void Draw(gfx::Canvas* canvas) override {
    const float center = kSessionDotDipSize / 2.0f;
    cc::PaintFlags bg_flags;
    bg_flags.setAntiAlias(true);
    bg_flags.setColor(color_);
    canvas->DrawCircle(gfx::PointF(center, center), center - 1.0f, bg_flags);

    cc::PaintFlags inner_flags;
    inner_flags.setAntiAlias(true);
    inner_flags.setColor(SkColorSetARGB(0xCC, 0xFF, 0xFF, 0xFF));
    canvas->DrawCircle(gfx::PointF(center, center), 2.2f, inner_flags);
  }

 private:
  const SkColor color_;
};

gfx::ImageSkia GenerateSessionDot(SkColor color,
                                  const ui::ColorProvider* color_provider) {
  return gfx::ImageSkia(std::make_unique<SessionDotImageSource>(color),
                        gfx::Size(kSessionDotDipSize, kSessionDotDipSize));
}

ui::ImageModel MakeSessionIcon(SkColor color) {
  return ui::ImageModel::FromImageGenerator(
      base::BindRepeating(&GenerateSessionDot, color),
      gfx::Size(kSessionDotDipSize, kSessionDotDipSize));
}

}  // namespace

AsteroSessionMenuModel::AsteroSessionMenuModel(
    BrowserWindowInterface* browser,
    Profile* profile,
    const GURL& target_url,
    std::string current_container_id,
    Mode mode)
    : ui::SimpleMenuModel(this),
      browser_(browser),
      profile_(profile),
      target_url_(target_url),
      current_container_id_(std::move(current_container_id)),
      mode_(mode) {
  Build();
}

AsteroSessionMenuModel::~AsteroSessionMenuModel() = default;

void AsteroSessionMenuModel::Build() {
  if (!profile_ || profile_->IsOffTheRecord() ||
      !base::FeatureList::IsEnabled(features::kContainers)) {
    return;
  }

  auto* service = ContainersServiceFactory::GetForProfile(profile_);
  if (!service) {
    return;
  }

  if (mode_ == Mode::kReopenTab) {
    AddCheckItemWithStringId(kCmdNoSession, IDS_CXMENU_NO_CONTAINER);
  }

  const base::DictValue& proxies =
      profile_->GetPrefs()->GetDict(prefs::kContainerProxies);

  int idx = 0;
  for (const auto& container : service->GetContainers()) {
    if (idx >= kMaxMenuSessions) {
      break;
    }
    std::u16string label = base::UTF8ToUTF16(container->name);
    if (const std::string* proxy = proxies.FindString(container->id);
        proxy && !proxy->empty()) {
      label += u"  [Proxy]";
    }
    const int cmd_id = kCmdSessionBase + idx;
    if (mode_ == Mode::kReopenTab) {
      AddCheckItem(cmd_id, label);
    } else {
      AddItem(cmd_id, label);
    }
    SetIcon(GetIndexOfCommandId(cmd_id).value(),
            MakeSessionIcon(container->background_color));
    session_ids_.push_back(container->id);
    ++idx;
  }

  AddSeparator(ui::NORMAL_SEPARATOR);
  AddItemWithStringId(kCmdNewTemporary, IDS_CXMENU_NEW_TEMPORARY_CONTAINER);
  AddItemWithStringId(kCmdManageSessions, IDS_CXMENU_OPEN_CONTAINERS_SETTINGS);
  AddItem(kCmdShareTabs, GetAsteroShareLabel(AsteroShareLabel::kShareTabs));
}

bool AsteroSessionMenuModel::IsCommandIdChecked(int command_id) const {
  if (mode_ != Mode::kReopenTab) {
    return false;
  }
  if (command_id == kCmdNoSession) {
    return current_container_id_.empty();
  }
  const int idx = command_id - kCmdSessionBase;
  if (idx >= 0 && idx < static_cast<int>(session_ids_.size())) {
    return session_ids_[idx] == current_container_id_;
  }
  return false;
}

bool AsteroSessionMenuModel::IsCommandIdEnabled(int command_id) const {
  return profile_ != nullptr && !profile_->IsOffTheRecord();
}

void AsteroSessionMenuModel::ExecuteCommand(int command_id, int event_flags) {
  if (!profile_ || profile_->IsOffTheRecord()) {
    return;
  }

  if (command_id == kCmdManageSessions) {
    const GURL manage_url(std::string(chrome::kChromeUINewTabPageURL) +
                          "#sessions");
    if (browser_) {
      NavigateParams params(browser_, manage_url, ui::PAGE_TRANSITION_TYPED);
      params.disposition = WindowOpenDisposition::kNewForegroundTab;
      Navigate(&params);
    } else {
      NavigateParams params(profile_, manage_url, ui::PAGE_TRANSITION_TYPED);
      params.disposition = WindowOpenDisposition::kNewForegroundTab;
      Navigate(&params);
    }
    return;
  }

  if (command_id == kCmdShareTabs) {
    OpenShareTabsPanel(browser_, profile_);
    return;
  }

  if (command_id == kCmdNoSession) {
    OpenInPartition(std::string());
    return;
  }

  if (command_id == kCmdNewTemporary) {
    auto* service = ContainersServiceFactory::GetForProfile(profile_);
    if (!service) {
      return;
    }
    auto temp = service->CreateAndPersistTemporaryContainer();
    if (temp) {
      OpenInPartition(temp->id);
    }
    return;
  }

  const int idx = command_id - kCmdSessionBase;
  if (idx >= 0 && idx < static_cast<int>(session_ids_.size())) {
    OpenInPartition(session_ids_[idx]);
  }
}

void AsteroSessionMenuModel::OpenInPartition(const std::string& container_id) {
  const GURL url = target_url_.is_valid() && !target_url_.is_empty()
                       ? target_url_
                       : GURL(chrome::kChromeUINewTabURL);
  const ui::PageTransition transition = mode_ == Mode::kOpenLink
                                            ? ui::PAGE_TRANSITION_LINK
                                            : ui::PAGE_TRANSITION_TYPED;

  if (browser_) {
    NavigateParams params(browser_, url, transition);
    params.disposition = WindowOpenDisposition::kNewForegroundTab;
    if (!container_id.empty()) {
      params.storage_partition_config =
          GetStoragePartitionConfigForContainerSpecifier(
              profile_, ContainerId(container_id));
    }
    Navigate(&params);
  } else {
    NavigateParams params(profile_, url, transition);
    params.disposition = WindowOpenDisposition::kNewForegroundTab;
    if (!container_id.empty()) {
      params.storage_partition_config =
          GetStoragePartitionConfigForContainerSpecifier(
              profile_, ContainerId(container_id));
    }
    Navigate(&params);
  }
}

}  // namespace containers
