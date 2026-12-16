// Copyright (c) 2025 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_COMPONENTS_CONTAINERS_CORE_BROWSER_PREF_NAMES_H_
#define BRAVE_COMPONENTS_CONTAINERS_CORE_BROWSER_PREF_NAMES_H_

namespace containers::prefs {

// Controls whether Containers feature (menus, management UI) is available;
// existing container tabs are not affected when the pref is disabled.
inline constexpr char kContainersEnabled[] = "helium.containers.enabled";

// Syncable list of containers.
inline constexpr char kContainersList[] = "helium.containers.list";

// Local-only dictionary of container snapshots that are still referenced by
// this profile even if they disappear from the synced containers list.
inline constexpr char kLocallyUsedContainers[] = "helium.containers.used";
// Dict holding at most one of {container_id: string, temporary_container: true,
// ask_each_time: true}: where blank new tabs (Ctrl+T, the new-tab button)
// open. Empty means no container. Local, like kLocallyUsedContainers.
inline constexpr char kNewTabTarget[] = "helium.containers.new_tab_target";

// Local-only dictionary mapping container_id -> proxy URL string
// (e.g. "http://user:pass@host:port", "https://host:port", "socks5://host:port").
// Empty or absent means use the browser/system default proxy.
inline constexpr char kContainerProxies[] = "helium.containers.proxies";

// Whether ASTERO screenshot and quote cards include the subtle ASTERO mark.
inline constexpr char kAsteroShareBadgeEnabled[] = "astero.share.badge_enabled";

// Optional local referral code included on shared Tab Pack links (prepared for
// upcoming ASTERO Shield VPN referrals).
inline constexpr char kAsteroReferralCode[] = "astero.share.referral_code";

// ASTERO Shield VPN preferences.
inline constexpr char kAsteroVpnApiOrigin[] = "astero.vpn.api_origin";
inline constexpr char kAsteroVpnAccountKey[] = "astero.vpn.account_key";
inline constexpr char kAsteroVpnAccessToken[] = "astero.vpn.access_token";
inline constexpr char kAsteroVpnTier[] = "astero.vpn.tier";
inline constexpr char kAsteroVpnProExpiresAt[] = "astero.vpn.pro_expires_at";
inline constexpr char kAsteroVpnReferralsCount[] =
    "astero.vpn.referrals_count";
inline constexpr char kAsteroVpnCountry[] = "astero.vpn.country";
inline constexpr char kAsteroVpnCustomUri[] = "astero.vpn.custom_uri";
inline constexpr char kAsteroVpnAutoConnect[] = "astero.vpn.auto_connect";
// Bumped whenever runtime Shield VPN proxy state changes to notify
// ProfileNetworkContextService immediately without circular dependencies.
inline constexpr char kAsteroVpnRuntimeRevision[] = "astero.vpn.runtime_rev";

// Cumulative megabytes reclaimed by ASTERO Hyper-Sleep & RAM Radar.
inline constexpr char kAsteroTotalRamSavedMb[] =
    "astero.radar.total_ram_saved_mb";

}  // namespace containers::prefs

#endif  // BRAVE_COMPONENTS_CONTAINERS_CORE_BROWSER_PREF_NAMES_H_
