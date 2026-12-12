// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_BROWSER_UI_CONTAINERS_ASTERO_SESSION_MENU_MODEL_H_
#define BRAVE_BROWSER_UI_CONTAINERS_ASTERO_SESSION_MENU_MODEL_H_

#include <string>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/menus/simple_menu_model.h"
#include "url/gurl.h"

class BrowserWindowInterface;
class Profile;

namespace containers {

// Self-contained submenu listing all isolated ASTERO sessions (containers),
// plus a one-click disposable temporary session and a shortcut to the
// Sessions & Proxies manager.
class AsteroSessionMenuModel : public ui::SimpleMenuModel,
                               public ui::SimpleMenuModel::Delegate {
 public:
  enum class Mode {
    kReopenTab,
    kOpenLink,
    kNewTab,
  };

  AsteroSessionMenuModel(BrowserWindowInterface* browser,
                         Profile* profile,
                         const GURL& target_url,
                         std::string current_container_id,
                         Mode mode);
  AsteroSessionMenuModel(const AsteroSessionMenuModel&) = delete;
  AsteroSessionMenuModel& operator=(const AsteroSessionMenuModel&) = delete;
  ~AsteroSessionMenuModel() override;

  // ui::SimpleMenuModel::Delegate:
  bool IsCommandIdChecked(int command_id) const override;
  bool IsCommandIdEnabled(int command_id) const override;
  void ExecuteCommand(int command_id, int event_flags) override;

 private:
  void Build();
  void OpenInPartition(const std::string& container_id);

  raw_ptr<BrowserWindowInterface> browser_;
  raw_ptr<Profile> profile_;
  GURL target_url_;
  std::string current_container_id_;
  Mode mode_;
  std::vector<std::string> session_ids_;
};

}  // namespace containers

#endif  // BRAVE_BROWSER_UI_CONTAINERS_ASTERO_SESSION_MENU_MODEL_H_
