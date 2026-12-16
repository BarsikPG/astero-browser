// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_BROWSER_UI_CONTAINERS_ASTERO_SHARE_CARDS_H_
#define BRAVE_BROWSER_UI_CONTAINERS_ASTERO_SHARE_CARDS_H_

#include <string>

class BrowserWindowInterface;
class GURL;
class Profile;

namespace content {
class WebContents;
}  // namespace content

namespace containers {

// Dedicated ASTERO command IDs (adjacent to IDC_ASTERO_SESSIONS_MENU = 57390).
inline constexpr int kIdcAsteroShareTabs = 57391;
inline constexpr int kIdcAsteroBeautifulScreenshot = 57392;
inline constexpr int kIdcAsteroQuoteCard = 57393;
inline constexpr int kIdcAsteroShieldVpn = 57394;
inline constexpr int kIdcAsteroRamRadar = 57395;

enum class AsteroShareLabel {
  kShareTabs,
  kScreenshot,
  kQuoteCard,
  kShieldVpn,
  kRamRadar,
};

// Returns a localized UI menu label matching the active OS/browser locale.
std::u16string GetAsteroShareLabel(AsteroShareLabel label);

// Opens the ASTERO Share & Tab Pack studio on the Start Page (#share).
void OpenShareTabsPanel(BrowserWindowInterface* browser, Profile* profile);

// Opens the ASTERO Shield VPN panel on the Start Page (#vpn).
void OpenShieldVpnPanel(BrowserWindowInterface* browser, Profile* profile);

// Opens the ASTERO Hyper-Sleep & RAM Radar panel on the Start Page (#radar).
void OpenRamRadarPanel(BrowserWindowInterface* browser, Profile* profile);

// Captures the visible webpage into a dark cosmic framed screenshot card and
// copies the resulting PNG directly onto the system clipboard.
void CaptureBeautifulScreenshot(content::WebContents* web_contents,
                                Profile* profile);

// Renders selected text as a clean Retina-styled ASTERO Quote Card and copies
// the resulting PNG directly onto the system clipboard.
void CopyQuoteCardToClipboard(const std::u16string& raw_quote,
                              const GURL& page_url,
                              Profile* profile);

}  // namespace containers

#endif  // BRAVE_BROWSER_UI_CONTAINERS_ASTERO_SHARE_CARDS_H_
