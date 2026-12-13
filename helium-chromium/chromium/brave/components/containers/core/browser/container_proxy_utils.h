// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_COMPONENTS_CONTAINERS_CORE_BROWSER_CONTAINER_PROXY_UTILS_H_
#define BRAVE_COMPONENTS_CONTAINERS_CORE_BROWSER_CONTAINER_PROXY_UTILS_H_

#include <map>
#include <optional>
#include <string>
#include <string_view>

class PrefService;

namespace containers {

struct ParsedContainerProxy {
  std::string proxy_rule;    // e.g. "http://1.2.3.4:8080" or "socks5://1.2.3.4:1080"
  std::string display_host;  // e.g. "1.2.3.4:8080" (never includes password)
  std::string username;      // optional unescaped proxy auth username
  std::string password;      // optional unescaped proxy auth password
};

// Runtime (in-memory only) ASTERO Shield VPN local proxy registry.
// Never persisted as Chrome's proxy pref so a browser crash can never leave
// networking stuck behind a dead local proxy port.
void SetShieldVpnRuntimePorts(int global_port,
                              std::string bypass_rules,
                              std::map<std::string, int> country_ports);
void ClearShieldVpnRuntimePorts();
bool IsShieldVpnRuntimeActive();
std::optional<std::string> GetActiveShieldGlobalProxyRule();
std::string GetActiveShieldBypassRules();
std::optional<int> GetActiveShieldCountryPort(std::string_view country_code);

// Parses a user-supplied proxy string such as:
//   "http://user:pass@1.2.3.4:8080"
//   "https://1.2.3.4:8443"
//   "socks5://1.2.3.4:1080"
//   "1.2.3.4:8080" (defaults to http://)
// Returns std::nullopt if empty or malformed.
std::optional<ParsedContainerProxy> ParseContainerProxyString(
    std::string_view raw);

// Returns the 12-char uppercase hex directory leaf name used by Chromium's
// StoragePartitionImplMap for a given container ID.
std::string GetContainerPartitionDirName(std::string_view container_id);

// Resolves a StoragePartition leaf directory name (e.g. "A1B2C3D4E5F6") back
// to a container ID known to `prefs` (checked across kContainersList,
// kLocallyUsedContainers, and kContainerProxies).
std::string FindContainerIdByPartitionDirName(
    const PrefService& prefs,
    std::string_view partition_dir_name);

// Returns the parsed proxy configured for `container_id`, or std::nullopt if
// the session uses direct/system networking.
std::optional<ParsedContainerProxy> GetProxyForContainer(
    const PrefService& prefs,
    std::string_view container_id);

}  // namespace containers

#endif  // BRAVE_COMPONENTS_CONTAINERS_CORE_BROWSER_CONTAINER_PROXY_UTILS_H_
