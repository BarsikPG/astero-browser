// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/components/containers/core/browser/container_proxy_utils.h"

#include <utility>

#include "base/containers/span.h"
#include "base/no_destructor.h"
#include "base/strings/escape.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/synchronization/lock.h"
#include "brave/components/containers/core/browser/pref_names.h"
#include "components/prefs/pref_service.h"
#include "crypto/hash.h"

namespace containers {

namespace {

struct ShieldRuntimeState {
  base::Lock lock;
  int global_port = 0;
  std::string bypass_rules;
  std::map<std::string, int> country_ports;
};

ShieldRuntimeState& GetShieldRuntimeState() {
  static base::NoDestructor<ShieldRuntimeState> state;
  return *state;
}

}  // namespace

void SetShieldVpnRuntimePorts(int global_port,
                              std::string bypass_rules,
                              std::map<std::string, int> country_ports) {
  auto& state = GetShieldRuntimeState();
  base::AutoLock guard(state.lock);
  state.global_port = global_port > 0 ? global_port : 0;
  state.bypass_rules = std::move(bypass_rules);
  state.country_ports.clear();
  for (const auto& [code, port] : country_ports) {
    if (port > 0) {
      state.country_ports[base::ToUpperASCII(code)] = port;
    }
  }
}

void ClearShieldVpnRuntimePorts() {
  auto& state = GetShieldRuntimeState();
  base::AutoLock guard(state.lock);
  state.global_port = 0;
  state.bypass_rules.clear();
  state.country_ports.clear();
}

bool IsShieldVpnRuntimeActive() {
  auto& state = GetShieldRuntimeState();
  base::AutoLock guard(state.lock);
  return state.global_port > 0;
}

std::optional<std::string> GetActiveShieldGlobalProxyRule() {
  auto& state = GetShieldRuntimeState();
  base::AutoLock guard(state.lock);
  if (state.global_port <= 0) {
    return std::nullopt;
  }
  return "socks5://127.0.0.1:" + base::NumberToString(state.global_port);
}

std::string GetActiveShieldBypassRules() {
  auto& state = GetShieldRuntimeState();
  base::AutoLock guard(state.lock);
  return state.bypass_rules;
}

std::optional<int> GetActiveShieldCountryPort(std::string_view country_code) {
  auto& state = GetShieldRuntimeState();
  base::AutoLock guard(state.lock);
  if (state.global_port <= 0) {
    return std::nullopt;
  }
  const std::string upper = base::ToUpperASCII(country_code);
  if (upper.empty() || upper == "AUTO") {
    return state.global_port;
  }
  auto it = state.country_ports.find(upper);
  if (it != state.country_ports.end() && it->second > 0) {
    return it->second;
  }
  return state.global_port;
}

std::optional<ParsedContainerProxy> ParseContainerProxyString(
    std::string_view raw) {
  std::string trimmed = std::string(base::TrimWhitespaceASCII(
      raw, base::TRIM_ALL));
  if (trimmed.empty()) {
    return std::nullopt;
  }

  // Dedicated ASTERO Shield VPN per-session country route: "shield://DE",
  // "shield://JP", "shield://AUTO".
  if (base::StartsWith(trimmed, "shield://",
                       base::CompareCase::INSENSITIVE_ASCII)) {
    std::string country = base::ToUpperASCII(trimmed.substr(9));
    if (size_t slash = country.find('/'); slash != std::string::npos) {
      country = country.substr(0, slash);
    }
    if (country.empty()) {
      country = "AUTO";
    }
    std::optional<int> local_port = GetActiveShieldCountryPort(country);
    if (!local_port) {
      return std::nullopt;
    }
    ParsedContainerProxy result;
    result.proxy_rule =
        "socks5://127.0.0.1:" + base::NumberToString(*local_port);
    result.display_host = "ASTERO Shield (" + country + ")";
    return result;
  }

  std::string scheme = "http";
  std::string rest = trimmed;
  if (size_t sep = trimmed.find("://"); sep != std::string::npos) {
    scheme = base::ToLowerASCII(trimmed.substr(0, sep));
    rest = trimmed.substr(sep + 3);
  }
  if (scheme == "socks") {
    scheme = "socks5";
  }
  if (scheme != "http" && scheme != "https" &&
      scheme != "socks5" && scheme != "socks4") {
    return std::nullopt;
  }

  // Strip optional trailing slash/path.
  if (size_t slash = rest.find('/'); slash != std::string::npos) {
    rest = rest.substr(0, slash);
  }
  if (rest.empty()) {
    return std::nullopt;
  }

  ParsedContainerProxy result;
  std::string host_port = rest;
  if (size_t at = rest.rfind('@'); at != std::string::npos) {
    std::string userinfo = rest.substr(0, at);
    host_port = rest.substr(at + 1);
    if (size_t colon = userinfo.find(':'); colon != std::string::npos) {
      result.username = base::UnescapeBinaryURLComponent(
          userinfo.substr(0, colon));
      result.password = base::UnescapeBinaryURLComponent(
          userinfo.substr(colon + 1));
    } else {
      result.username = base::UnescapeBinaryURLComponent(userinfo);
    }
  }

  if (host_port.empty() || host_port.find_first_of(" \t\r\n") != std::string::npos) {
    return std::nullopt;
  }

  result.display_host = host_port;
  result.proxy_rule = scheme + "://" + host_port;
  return result;
}

std::string GetContainerPartitionDirName(std::string_view container_id) {
  constexpr size_t kPartitionNameHashBytes = 6;
  auto hash = crypto::hash::Sha256(container_id);
  auto truncated_hash = base::span(hash).first<kPartitionNameHashBytes>();
  return base::HexEncode(truncated_hash);
}

std::string FindContainerIdByPartitionDirName(
    const PrefService& prefs,
    std::string_view partition_dir_name) {
  if (partition_dir_name.empty()) {
    return std::string();
  }

  auto matches = [&](std::string_view candidate_id) {
    return !candidate_id.empty() &&
           base::EqualsCaseInsensitiveASCII(
               GetContainerPartitionDirName(candidate_id), partition_dir_name);
  };

  for (const auto& entry : prefs.GetList(prefs::kContainersList)) {
    if (const base::DictValue* dict = entry.GetIfDict()) {
      if (const std::string* id = dict->FindString("id"); id && matches(*id)) {
        return *id;
      }
    }
  }

  for (const auto [id, _] : prefs.GetDict(prefs::kLocallyUsedContainers)) {
    if (matches(id)) {
      return id;
    }
  }

  for (const auto [id, _] : prefs.GetDict(prefs::kContainerProxies)) {
    if (matches(id)) {
      return id;
    }
  }

  return std::string();
}

std::optional<ParsedContainerProxy> GetProxyForContainer(
    const PrefService& prefs,
    std::string_view container_id) {
  if (container_id.empty()) {
    return std::nullopt;
  }
  const std::string* raw =
      prefs.GetDict(prefs::kContainerProxies).FindString(container_id);
  if (!raw || raw->empty()) {
    return std::nullopt;
  }
  return ParseContainerProxyString(*raw);
}

}  // namespace containers
