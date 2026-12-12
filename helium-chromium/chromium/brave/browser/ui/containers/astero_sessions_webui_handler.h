// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_BROWSER_UI_CONTAINERS_ASTERO_SESSIONS_WEBUI_HANDLER_H_
#define BRAVE_BROWSER_UI_CONTAINERS_ASTERO_SESSIONS_WEBUI_HANDLER_H_

#include "base/memory/raw_ptr.h"
#include "base/values.h"
#include "content/public/browser/web_ui_message_handler.h"

class Profile;

namespace containers {

// Native WebUI message handler powering the ASTERO Sessions & Privacy panel
// embedded in the Start Page (chrome://new-tab-page).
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

  base::DictValue BuildStateDict();
  base::DictValue BuildShareStateDict();
  void OpenUrlInSession(const std::string& container_id,
                        const std::string& url_str);

  raw_ptr<Profile> profile_;
};

}  // namespace containers

#endif  // BRAVE_BROWSER_UI_CONTAINERS_ASTERO_SESSIONS_WEBUI_HANDLER_H_
