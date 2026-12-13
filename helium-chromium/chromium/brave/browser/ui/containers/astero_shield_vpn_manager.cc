// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/browser/ui/containers/astero_shield_vpn_manager.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/base_paths.h"
#include "base/command_line.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/logging.h"
#include "base/path_service.h"
#include "base/process/launch.h"
#include "base/strings/escape.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "brave/components/containers/core/browser/container_proxy_utils.h"
#include "brave/components/containers/core/browser/pref_names.h"
#include "build/build_config.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/common/chrome_paths.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/storage_partition.h"
#include "net/http/http_request_headers.h"
#include "net/http/http_response_headers.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/fetch_api.mojom.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "url/gurl.h"

#if BUILDFLAG(IS_WIN)
#include <windows.h>
#endif

namespace containers {

namespace {

constexpr int kDefaultGlobalPort = 41080;
constexpr size_t kMaxApiResponseBytes = 512 * 1024;
constexpr char kDefaultApiOrigin[] =
    "https://astero-shield-api.aslahanov-barsik.workers.dev";

constexpr net::NetworkTrafficAnnotationTag kAsteroShieldApiAnnotation =
    net::DefineNetworkTrafficAnnotation("astero_shield_vpn_api", R"(
      semantics {
        sender: "ASTERO Shield VPN"
        description:
          "Communicates with the ASTERO Shield VPN Control Plane to register "
          "an anonymous account key, fetch healthy VPN edge nodes, and check "
          "Pro subscription status."
        trigger:
          "User opens the ASTERO Shield VPN panel or clicks Connect."
        data:
          "Anonymous account key or JWT token, optional referral code, and "
          "preferred country code. Zero browsing history or traffic logs."
        destination: OTHER
      }
      policy {
        cookies_allowed: NO
        setting: "Controlled by the user in ASTERO Shield VPN (Alt+V)."
        policy_exception_justification:
          "User-initiated built-in VPN control plane request."
      })");

int GetHttpStatusCode(const network::SimpleURLLoader* loader) {
  if (!loader || !loader->ResponseInfo() || !loader->ResponseInfo()->headers) {
    return 0;
  }
  return loader->ResponseInfo()->headers->response_code();
}

base::FilePath FindShieldCoreBinaryBlocking() {
  const base::FilePath::StringViewType kExeName =
#if BUILDFLAG(IS_WIN)
      FILE_PATH_LITERAL("astero_shield_core.exe");
#else
      FILE_PATH_LITERAL("astero_shield_core");
#endif

  base::FilePath module_dir;
  if (base::PathService::Get(base::DIR_MODULE, &module_dir)) {
    base::FilePath candidate = module_dir.Append(kExeName);
    if (base::PathExists(candidate)) {
      return candidate;
    }
  }

  base::FilePath exe_dir;
  if (base::PathService::Get(base::DIR_EXE, &exe_dir)) {
    base::FilePath candidate = exe_dir.Append(kExeName);
    if (base::PathExists(candidate)) {
      return candidate;
    }
  }

  base::FilePath user_data_dir;
  if (base::PathService::Get(chrome::DIR_USER_DATA, &user_data_dir)) {
    base::FilePath candidate =
        user_data_dir.Append(FILE_PATH_LITERAL("Shield")).Append(kExeName);
    if (base::PathExists(candidate)) {
      return candidate;
    }
  }

  return base::FilePath();
}

std::map<std::string, std::string> ParseQueryParams(std::string_view query) {
  std::map<std::string, std::string> result;
  for (std::string_view pair :
       base::SplitStringPiece(query, "&", base::TRIM_WHITESPACE,
                              base::SPLIT_WANT_NONEMPTY)) {
    const size_t eq = pair.find('=');
    if (eq == std::string_view::npos) {
      result[base::ToLowerASCII(pair)] = "";
    } else {
      const std::string key = base::ToLowerASCII(pair.substr(0, eq));
      const std::string val =
          base::UnescapeBinaryURLComponent(pair.substr(eq + 1));
      result[key] = val;
    }
  }
  return result;
}

std::string GetParamOr(const std::map<std::string, std::string>& params,
                       const std::string& key,
                       const std::string& fallback) {
  auto it = params.find(key);
  if (it == params.end() || it->second.empty()) {
    return fallback;
  }
  return it->second;
}

// Builds a sing-box 1.14 compliant config JSON from a custom vless:// or
// hy2:// / hysteria2:// URI, listening on 127.0.0.1:<global_port>.
std::optional<std::string> BuildCustomUriSingboxConfig(
    std::string_view raw_uri,
    int global_port,
    std::string* out_label,
    std::string* out_error) {
  std::string trimmed =
      std::string(base::TrimWhitespaceASCII(raw_uri, base::TRIM_ALL));
  if (trimmed.empty()) {
    return std::nullopt;
  }

  const size_t scheme_sep = trimmed.find("://");
  if (scheme_sep == std::string::npos) {
    if (out_error) {
      *out_error = "Custom node URI must start with vless://, hy2://, or hysteria2://";
    }
    return std::nullopt;
  }
  const std::string scheme = base::ToLowerASCII(trimmed.substr(0, scheme_sep));
  std::string rest = trimmed.substr(scheme_sep + 3);

  std::string label = "Custom Node";
  if (const size_t hash_pos = rest.find('#'); hash_pos != std::string::npos) {
    std::string frag =
        base::UnescapeBinaryURLComponent(rest.substr(hash_pos + 1));
    if (!frag.empty()) {
      label = frag.substr(0, 48);
    }
    rest = rest.substr(0, hash_pos);
  }

  std::string query;
  if (const size_t q_pos = rest.find('?'); q_pos != std::string::npos) {
    query = rest.substr(q_pos + 1);
    rest = rest.substr(0, q_pos);
  }
  if (const size_t slash_pos = rest.find('/');
      slash_pos != std::string::npos) {
    rest = rest.substr(0, slash_pos);
  }

  const size_t at_pos = rest.rfind('@');
  if (at_pos == std::string::npos || at_pos == 0 || at_pos + 1 >= rest.size()) {
    if (out_error) {
      *out_error = "Invalid custom node URI: missing credentials or host";
    }
    return std::nullopt;
  }
  const std::string userinfo =
      base::UnescapeBinaryURLComponent(rest.substr(0, at_pos));
  const std::string host_port = rest.substr(at_pos + 1);

  std::string host;
  int port = 443;
  if (!host_port.empty() && host_port.front() == '[') {
    const size_t close = host_port.find(']');
    if (close == std::string::npos) {
      if (out_error) {
        *out_error = "Malformed IPv6 host in custom URI";
      }
      return std::nullopt;
    }
    host = host_port.substr(1, close - 1);
    if (close + 2 < host_port.size() && host_port[close + 1] == ':') {
      base::StringToInt(host_port.substr(close + 2), &port);
    }
  } else if (const size_t colon = host_port.rfind(':');
             colon != std::string::npos) {
    host = host_port.substr(0, colon);
    base::StringToInt(host_port.substr(colon + 1), &port);
  } else {
    host = host_port;
  }

  if (host.empty() || port <= 0 || port > 65535) {
    if (out_error) {
      *out_error = "Invalid host or port in custom URI";
    }
    return std::nullopt;
  }

  const auto params = ParseQueryParams(query);
  base::DictValue outbound;

  if (scheme == "vless") {
    outbound.Set("type", "vless");
    outbound.Set("tag", "proxy-custom");
    outbound.Set("server", host);
    outbound.Set("server_port", port);
    outbound.Set("uuid", userinfo);
    outbound.Set("packet_encoding", "xudp");

    const std::string flow = GetParamOr(params, "flow", "");
    if (!flow.empty()) {
      outbound.Set("flow", flow);
    }

    const std::string security =
        base::ToLowerASCII(GetParamOr(params, "security", "tls"));
    const std::string sni = GetParamOr(params, "sni", host);
    const std::string fp = GetParamOr(params, "fp", "chrome");

    if (security == "reality" || security == "tls") {
      base::DictValue tls;
      tls.Set("enabled", true);
      tls.Set("server_name", sni);
      base::DictValue utls;
      utls.Set("enabled", true);
      utls.Set("fingerprint", fp);
      tls.Set("utls", std::move(utls));

      if (security == "reality") {
        const std::string pbk = GetParamOr(params, "pbk", "");
        if (pbk.empty()) {
          if (out_error) {
            *out_error = "VLESS REALITY URI is missing pbk (public key)";
          }
          return std::nullopt;
        }
        base::DictValue reality;
        reality.Set("enabled", true);
        reality.Set("public_key", pbk);
        reality.Set("short_id", GetParamOr(params, "sid", ""));
        tls.Set("reality", std::move(reality));
      }
      outbound.Set("tls", std::move(tls));
    }

    const std::string net_type =
        base::ToLowerASCII(GetParamOr(params, "type", "tcp"));
    if (net_type == "ws") {
      base::DictValue transport;
      transport.Set("type", "ws");
      transport.Set("path", GetParamOr(params, "path", "/"));
      const std::string ws_host = GetParamOr(params, "host", sni);
      if (!ws_host.empty()) {
        base::DictValue headers;
        headers.Set("Host", ws_host);
        transport.Set("headers", std::move(headers));
      }
      outbound.Set("transport", std::move(transport));
    } else if (net_type == "grpc") {
      base::DictValue transport;
      transport.Set("type", "grpc");
      transport.Set("service_name", GetParamOr(params, "servicename", ""));
      outbound.Set("transport", std::move(transport));
    }
  } else if (scheme == "hy2" || scheme == "hysteria2") {
    outbound.Set("type", "hysteria2");
    outbound.Set("tag", "proxy-custom");
    outbound.Set("server", host);
    outbound.Set("server_port", port);
    outbound.Set("password", userinfo);

    base::DictValue tls;
    tls.Set("enabled", true);
    tls.Set("server_name", GetParamOr(params, "sni", host));
    base::ListValue alpn;
    alpn.Append("h3");
    tls.Set("alpn", std::move(alpn));
    if (GetParamOr(params, "insecure", "0") == "1") {
      tls.Set("insecure", true);
    }
    outbound.Set("tls", std::move(tls));
  } else {
    if (out_error) {
      *out_error = "Unsupported custom URI scheme (use vless:// or hy2://)";
    }
    return std::nullopt;
  }

  base::DictValue root;
  base::DictValue log;
  log.Set("level", "warn");
  log.Set("timestamp", false);
  root.Set("log", std::move(log));

  base::DictValue dns;
  base::ListValue dns_servers;
  base::DictValue dns_remote;
  dns_remote.Set("type", "https");
  dns_remote.Set("tag", "dns-remote");
  dns_remote.Set("server", "1.1.1.1");
  dns_remote.Set("server_port", 443);
  dns_remote.Set("path", "/dns-query");
  dns_remote.Set("detour", "proxy-custom");
  dns_servers.Append(std::move(dns_remote));
  base::DictValue dns_local;
  dns_local.Set("type", "local");
  dns_local.Set("tag", "dns-local");
  dns_servers.Append(std::move(dns_local));
  dns.Set("servers", std::move(dns_servers));

  base::ListValue dns_rules;
  base::DictValue local_rule;
  base::ListValue local_suffixes;
  local_suffixes.Append(".local");
  local_suffixes.Append(".lan");
  local_rule.Set("domain_suffix", std::move(local_suffixes));
  local_rule.Set("server", "dns-local");
  dns_rules.Append(std::move(local_rule));
  dns.Set("rules", std::move(dns_rules));
  dns.Set("final", "dns-remote");
  dns.Set("strategy", "prefer_ipv4");
  root.Set("dns", std::move(dns));

  base::ListValue inbounds;
  base::DictValue inbound;
  inbound.Set("type", "mixed");
  inbound.Set("tag", "in-global");
  inbound.Set("listen", "127.0.0.1");
  inbound.Set("listen_port", global_port);
  inbounds.Append(std::move(inbound));
  root.Set("inbounds", std::move(inbounds));

  base::ListValue outbounds;
  outbounds.Append(std::move(outbound));
  base::DictValue direct;
  direct.Set("type", "direct");
  direct.Set("tag", "direct");
  outbounds.Append(std::move(direct));
  root.Set("outbounds", std::move(outbounds));

  base::DictValue route;
  base::ListValue route_rules;
  base::DictValue sniff_rule;
  sniff_rule.Set("action", "sniff");
  route_rules.Append(std::move(sniff_rule));
  base::DictValue priv_rule;
  priv_rule.Set("ip_is_private", true);
  priv_rule.Set("outbound", "direct");
  route_rules.Append(std::move(priv_rule));
  base::DictValue global_rule;
  base::ListValue global_inbounds;
  global_inbounds.Append("in-global");
  global_rule.Set("inbound", std::move(global_inbounds));
  global_rule.Set("outbound", "proxy-custom");
  route_rules.Append(std::move(global_rule));
  route.Set("rules", std::move(route_rules));
  route.Set("final", "proxy-custom");
  route.Set("auto_detect_interface", true);
  route.Set("default_domain_resolver", "dns-local");
  root.Set("route", std::move(route));

  if (out_label) {
    *out_label = label;
  }
  return base::WriteJson(root);
}

}  // namespace

ShieldCountryNode::ShieldCountryNode() = default;
ShieldCountryNode::ShieldCountryNode(const ShieldCountryNode&) = default;
ShieldCountryNode& ShieldCountryNode::operator=(const ShieldCountryNode&) =
    default;
ShieldCountryNode::~ShieldCountryNode() = default;

struct AsteroShieldVpnManager::LaunchResult {
  LaunchResult() = default;
  LaunchResult(LaunchResult&&) = default;
  LaunchResult& operator=(LaunchResult&&) = default;
  ~LaunchResult() = default;

  bool ok = false;
  std::string error;
  base::Process process;
#if BUILDFLAG(IS_WIN)
  base::win::ScopedHandle job_handle;
#endif
  base::FilePath config_path;
};

// static
AsteroShieldVpnManager::LaunchResult
AsteroShieldVpnManager::LaunchSingboxBlocking(base::FilePath config_dir,
                                              std::string config_json) {
  AsteroShieldVpnManager::LaunchResult result;

  const base::FilePath binary = FindShieldCoreBinaryBlocking();
  if (binary.empty()) {
    result.error =
        "ASTERO Shield engine (astero_shield_core.exe) was not found in the "
        "browser directory.";
    return result;
  }

  if (!base::CreateDirectory(config_dir)) {
    result.error = "Failed to create ASTERO Shield runtime directory.";
    return result;
  }

  const base::FilePath config_path =
      config_dir.Append(FILE_PATH_LITERAL("singbox_runtime.json"));
  if (!base::WriteFile(config_path, config_json)) {
    result.error = "Failed to write ASTERO Shield runtime configuration.";
    return result;
  }

  base::CommandLine cmd(binary);
  cmd.AppendArg("run");
  cmd.AppendArg("-c");
  cmd.AppendArgPath(config_path);

  base::LaunchOptions options;
#if BUILDFLAG(IS_WIN)
  options.start_hidden = true;
  base::win::ScopedHandle job(::CreateJobObjectW(nullptr, nullptr));
  if (job.is_valid()) {
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info = {};
    info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (::SetInformationJobObject(job.get(),
                                  JobObjectExtendedLimitInformation, &info,
                                  sizeof(info))) {
      options.job_handle = job.get();
    }
  }
#endif

  base::Process proc = base::LaunchProcess(cmd, options);
  if (!proc.IsValid()) {
    base::DeleteFile(config_path);
    result.error = "Failed to start ASTERO Shield VPN engine.";
    return result;
  }

  result.ok = true;
  result.process = std::move(proc);
#if BUILDFLAG(IS_WIN)
  result.job_handle = std::move(job);
#endif
  result.config_path = config_path;
  return result;
}

// static
AsteroShieldVpnManager* AsteroShieldVpnManager::GetInstance() {
  static base::NoDestructor<AsteroShieldVpnManager> instance;
  return instance.get();
}

AsteroShieldVpnManager::AsteroShieldVpnManager() = default;

AsteroShieldVpnManager::~AsteroShieldVpnManager() {
  StopCoreProcessLocked();
}

bool AsteroShieldVpnManager::IsCoreProcessAlive() {
  if (!core_process_.IsValid()) {
    return false;
  }
#if BUILDFLAG(IS_WIN)
  return ::WaitForSingleObject(core_process_.Handle(), 0) == WAIT_TIMEOUT;
#else
  int exit_code = 0;
  return !core_process_.WaitForExitWithTimeout(base::TimeDelta(), &exit_code);
#endif
}

void AsteroShieldVpnManager::StopCoreProcessLocked() {
  ClearShieldVpnRuntimePorts();
  if (core_process_.IsValid()) {
    core_process_.Terminate(/*exit_code=*/0, /*wait=*/false);
    core_process_.Close();
  }
#if BUILDFLAG(IS_WIN)
  job_handle_.Close();
#endif
  if (!active_config_path_.empty()) {
    base::FilePath to_delete = std::move(active_config_path_);
    base::ThreadPool::PostTask(
        FROM_HERE, {base::MayBlock(), base::TaskPriority::BEST_EFFORT},
        base::BindOnce(
            [](base::FilePath path) { base::DeleteFile(path); },
            std::move(to_delete)));
  }
}

void AsteroShieldVpnManager::BumpNetworkRevision(Profile* profile) {
  if (!profile) {
    return;
  }
  PrefService* prefs = profile->GetPrefs();
  const int next = prefs->GetInteger(prefs::kAsteroVpnRuntimeRevision) + 1;
  prefs->SetInteger(prefs::kAsteroVpnRuntimeRevision, next);
}

std::string AsteroShieldVpnManager::GetApiOrigin(Profile* profile) const {
  if (!profile) {
    return kDefaultApiOrigin;
  }
  std::string origin = std::string(base::TrimWhitespaceASCII(
      profile->GetPrefs()->GetString(prefs::kAsteroVpnApiOrigin),
      base::TRIM_ALL));
  if (origin.empty()) {
    return kDefaultApiOrigin;
  }
  while (!origin.empty() && origin.back() == '/') {
    origin.pop_back();
  }
  const GURL parsed(origin);
  if (!parsed.is_valid() ||
      (!parsed.SchemeIs("https") && !parsed.SchemeIs("http"))) {
    return kDefaultApiOrigin;
  }
  return origin;
}

std::string AsteroShieldVpnManager::BuildBypassRules(Profile* profile) const {
  std::string rules =
      "localhost;127.0.0.1;<local>;*.workers.dev;"
      "astero-shield-api.aslahanov-barsik.workers.dev";
  const GURL api_url(GetApiOrigin(profile));
  if (api_url.is_valid() && !api_url.host().empty()) {
    rules += ";";
    rules += std::string(api_url.host());
  }
  return rules;
}

base::DictValue AsteroShieldVpnManager::BuildStateDict(Profile* profile) {
  // Detect unexpected core exit so browsing is never stuck behind a dead port.
  if (status_ == "connected" && !IsCoreProcessAlive()) {
    StopCoreProcessLocked();
    status_ = "error";
    if (last_error_.empty()) {
      last_error_ = "ASTERO Shield engine exited unexpectedly.";
    }
    BumpNetworkRevision(profile);
  }

  base::DictValue root;
  root.Set("status", status_);
  root.Set("connected", status_ == "connected" && IsShieldVpnRuntimeActive());
  root.Set("lastError", last_error_);
  root.Set("activeCountry", active_country_label_);
  root.Set("activeMode", active_mode_);
  root.Set("globalPort", global_port_);
  root.Set("cloudSynced", cloud_synced_);
  root.Set("freeSpeedLimitMbps", free_speed_limit_mbps_);

  if (profile) {
    PrefService* prefs = profile->GetPrefs();
    root.Set("apiOrigin", GetApiOrigin(profile));
    root.Set("accountKey", prefs->GetString(prefs::kAsteroVpnAccountKey));
    root.Set("tier", prefs->GetString(prefs::kAsteroVpnTier));
    root.Set("proExpiresAt", prefs->GetDouble(prefs::kAsteroVpnProExpiresAt));
    root.Set("referralCode", prefs->GetString(prefs::kAsteroReferralCode));
    root.Set("referralsCount",
             prefs->GetInteger(prefs::kAsteroVpnReferralsCount));
    root.Set("selectedCountry", prefs->GetString(prefs::kAsteroVpnCountry));
    root.Set("customUri", prefs->GetString(prefs::kAsteroVpnCustomUri));
    root.Set("autoConnect", prefs->GetBoolean(prefs::kAsteroVpnAutoConnect));
  }

  base::ListValue countries_list;
  for (const auto& node : countries_) {
    base::DictValue item;
    item.Set("countryCode", node.country_code);
    item.Set("displayName", node.display_name);
    item.Set("city", node.city);
    item.Set("localPort", node.local_port);
    item.Set("chinaOptimized", node.china_optimized);
    item.Set("latencyMs", node.latency_ms);
    item.Set("tier", node.tier);
    base::ListValue protos;
    for (const auto& proto : node.protocols) {
      protos.Append(proto);
    }
    item.Set("protocols", std::move(protos));
    countries_list.Append(std::move(item));
  }
  root.Set("countries", std::move(countries_list));
  return root;
}

void AsteroShieldVpnManager::RefreshFromCloud(Profile* profile,
                                              StateCallback callback) {
  if (!profile) {
    std::move(callback).Run(BuildStateDict(nullptr));
    return;
  }
  last_error_.clear();
  const std::string country =
      profile->GetPrefs()->GetString(prefs::kAsteroVpnCountry);
  EnsureAuthenticatedThen(profile, /*connect_after_bootstrap=*/false,
                          country.empty() ? "AUTO" : country,
                          std::move(callback));
}

void AsteroShieldVpnManager::Connect(Profile* profile,
                                     const std::string& country_code,
                                     StateCallback callback) {
  if (!profile) {
    std::move(callback).Run(BuildStateDict(nullptr));
    return;
  }
  PrefService* prefs = profile->GetPrefs();
  std::string desired = base::ToUpperASCII(
      std::string(base::TrimWhitespaceASCII(country_code, base::TRIM_ALL)));
  if (desired.empty()) {
    desired = "AUTO";
  }
  prefs->SetString(prefs::kAsteroVpnCountry, desired);
  last_error_.clear();
  status_ = "connecting";

  // If the user explicitly chose CUSTOM mode or configured a custom node URI
  // and selected "CUSTOM", start immediately with their custom URI.
  const std::string custom_uri = std::string(base::TrimWhitespaceASCII(
      prefs->GetString(prefs::kAsteroVpnCustomUri), base::TRIM_ALL));
  if (desired == "CUSTOM" && !custom_uri.empty()) {
    std::string label;
    std::string parse_error;
    auto cfg = BuildCustomUriSingboxConfig(custom_uri, kDefaultGlobalPort,
                                           &label, &parse_error);
    if (!cfg) {
      status_ = "error";
      last_error_ = parse_error.empty() ? "Invalid custom node URI." : parse_error;
      FinishCallback(profile, std::move(callback));
      return;
    }
    LaunchCoreWithConfig(profile, std::move(*cfg), kDefaultGlobalPort, {},
                         label, "custom", std::move(callback));
    return;
  }

  EnsureAuthenticatedThen(profile, /*connect_after_bootstrap=*/true, desired,
                          std::move(callback));
}

void AsteroShieldVpnManager::Disconnect(Profile* profile,
                                        StateCallback callback) {
  active_loader_.reset();
  StopCoreProcessLocked();
  status_ = "disconnected";
  active_country_label_.clear();
  active_mode_.clear();
  last_error_.clear();
  BumpNetworkRevision(profile);
  FinishCallback(profile, std::move(callback));
}

void AsteroShieldVpnManager::LoginWithAccountKey(
    Profile* profile,
    const std::string& account_key,
    StateCallback callback) {
  if (!profile) {
    std::move(callback).Run(BuildStateDict(nullptr));
    return;
  }
  const std::string clean = base::ToUpperASCII(
      std::string(base::TrimWhitespaceASCII(account_key, base::TRIM_ALL)));
  if (clean.empty()) {
    last_error_ = "Please enter an ASTERO account key.";
    FinishCallback(profile, std::move(callback));
    return;
  }
  last_error_.clear();
  const std::string country =
      profile->GetPrefs()->GetString(prefs::kAsteroVpnCountry);
  SendLoginRequest(profile, clean, /*connect_after_bootstrap=*/false,
                   country.empty() ? "AUTO" : country, std::move(callback));
}

void AsteroShieldVpnManager::UpdateSettings(Profile* profile,
                                            const std::string& api_origin,
                                            const std::string& custom_uri,
                                            bool auto_connect,
                                            StateCallback callback) {
  if (profile) {
    PrefService* prefs = profile->GetPrefs();
    std::string clean_api = std::string(
        base::TrimWhitespaceASCII(api_origin, base::TRIM_ALL));
    if (clean_api.empty()) {
      clean_api = kDefaultApiOrigin;
    }
    prefs->SetString(prefs::kAsteroVpnApiOrigin, clean_api);
    prefs->SetString(
        prefs::kAsteroVpnCustomUri,
        std::string(base::TrimWhitespaceASCII(custom_uri, base::TRIM_ALL)));
    prefs->SetBoolean(prefs::kAsteroVpnAutoConnect, auto_connect);
  }
  FinishCallback(profile, std::move(callback));
}

void AsteroShieldVpnManager::RequestCheckout(Profile* profile,
                                             const std::string& plan,
                                             const std::string& method,
                                             StateCallback callback) {
  if (!profile) {
    std::move(callback).Run(base::DictValue());
    return;
  }
  PrefService* prefs = profile->GetPrefs();
  const std::string token = prefs->GetString(prefs::kAsteroVpnAccessToken);
  if (token.empty()) {
    base::DictValue err;
    err.Set("error", "Sync your ASTERO Shield account first.");
    std::move(callback).Run(std::move(err));
    return;
  }

  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(GetApiOrigin(profile) + "/v1/billing/checkout");
  request->method = "POST";
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  request->headers.SetHeader("Authorization", "Bearer " + token);

  base::DictValue body;
  body.Set("plan", plan == "yearly" ? "yearly" : "monthly");
  body.Set("method", method == "crypto" ? "crypto" : "card");
  std::string body_str = base::WriteJson(body).value_or("{}");

  active_loader_ = network::SimpleURLLoader::Create(
      std::move(request), kAsteroShieldApiAnnotation);
  active_loader_->AttachStringForUpload(body_str, "application/json");
  active_loader_->SetAllowHttpErrorResults(true);
  active_loader_->SetTimeoutDuration(base::Seconds(15));
  active_loader_->DownloadToString(
      profile->GetDefaultStoragePartition()
          ->GetURLLoaderFactoryForBrowserProcess()
          .get(),
      base::BindOnce(&AsteroShieldVpnManager::OnCheckoutResponse,
                     base::Unretained(this), profile, std::move(callback)),
      kMaxApiResponseBytes);
}

void AsteroShieldVpnManager::EnsureAuthenticatedThen(
    Profile* profile,
    bool connect_after_bootstrap,
    std::string desired_country,
    StateCallback callback) {
  PrefService* prefs = profile->GetPrefs();
  const std::string token = prefs->GetString(prefs::kAsteroVpnAccessToken);
  const std::string key = prefs->GetString(prefs::kAsteroVpnAccountKey);

  if (!token.empty()) {
    SendBootstrapRequest(profile, connect_after_bootstrap,
                         std::move(desired_country), /*allow_relogin=*/true,
                         std::move(callback));
    return;
  }
  if (!key.empty()) {
    SendLoginRequest(profile, key, connect_after_bootstrap,
                     std::move(desired_country), std::move(callback));
    return;
  }
  SendRegisterRequest(profile, connect_after_bootstrap,
                      std::move(desired_country), std::move(callback));
}

void AsteroShieldVpnManager::SendRegisterRequest(Profile* profile,
                                                 bool connect_after_bootstrap,
                                                 std::string desired_country,
                                                 StateCallback callback) {
  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(GetApiOrigin(profile) + "/v1/accounts/register");
  request->method = "POST";
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;

  base::DictValue payload;
  const std::string ref_code =
      profile->GetPrefs()->GetString(prefs::kAsteroReferralCode);
  if (!ref_code.empty()) {
    payload.Set("referralCode", ref_code);
  }
  std::string body_str = base::WriteJson(payload).value_or("{}");

  active_loader_ = network::SimpleURLLoader::Create(
      std::move(request), kAsteroShieldApiAnnotation);
  active_loader_->AttachStringForUpload(body_str, "application/json");
  active_loader_->SetAllowHttpErrorResults(true);
  active_loader_->SetTimeoutDuration(base::Seconds(15));
  active_loader_->DownloadToString(
      profile->GetDefaultStoragePartition()
          ->GetURLLoaderFactoryForBrowserProcess()
          .get(),
      base::BindOnce(&AsteroShieldVpnManager::OnRegisterResponse,
                     base::Unretained(this), profile, connect_after_bootstrap,
                     std::move(desired_country), std::move(callback)),
      kMaxApiResponseBytes);
}

void AsteroShieldVpnManager::OnRegisterResponse(
    Profile* profile,
    bool connect_after_bootstrap,
    std::string desired_country,
    StateCallback callback,
    std::optional<std::string> body) {
  const int code = GetHttpStatusCode(active_loader_.get());
  active_loader_.reset();

  if (!body || code < 200 || code >= 300) {
    if (connect_after_bootstrap) {
      status_ = "error";
    }
    last_error_ = "Unable to reach ASTERO Shield Control Plane (HTTP " +
                  base::NumberToString(code) + ").";
    FinishCallback(profile, std::move(callback));
    return;
  }

  auto parsed = base::JSONReader::ReadDict(*body, base::JSON_PARSE_RFC);
  if (!parsed) {
    if (connect_after_bootstrap) {
      status_ = "error";
    }
    last_error_ = "Invalid registration response from ASTERO Shield API.";
    FinishCallback(profile, std::move(callback));
    return;
  }

  PrefService* prefs = profile->GetPrefs();
  if (const std::string* key = parsed->FindString("accountKey")) {
    prefs->SetString(prefs::kAsteroVpnAccountKey, *key);
  }
  if (const std::string* token = parsed->FindString("accessToken")) {
    prefs->SetString(prefs::kAsteroVpnAccessToken, *token);
  }
  if (const std::string* tier = parsed->FindString("tier")) {
    prefs->SetString(prefs::kAsteroVpnTier, *tier);
  }
  if (std::optional<double> exp = parsed->FindDouble("proExpiresAt")) {
    prefs->SetDouble(prefs::kAsteroVpnProExpiresAt, *exp);
  }
  if (const std::string* ref = parsed->FindString("referralCode");
      ref && !ref->empty()) {
    prefs->SetString(prefs::kAsteroReferralCode, *ref);
  }

  SendBootstrapRequest(profile, connect_after_bootstrap,
                       std::move(desired_country), /*allow_relogin=*/false,
                       std::move(callback));
}

void AsteroShieldVpnManager::SendLoginRequest(Profile* profile,
                                              std::string account_key,
                                              bool connect_after_bootstrap,
                                              std::string desired_country,
                                              StateCallback callback) {
  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(GetApiOrigin(profile) + "/v1/accounts/login");
  request->method = "POST";
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;

  base::DictValue payload;
  payload.Set("accountKey", account_key);
  std::string body_str = base::WriteJson(payload).value_or("{}");

  // Save key optimistically only after a 200 response; keep it in callback via
  // prefs if login succeeds.
  active_loader_ = network::SimpleURLLoader::Create(
      std::move(request), kAsteroShieldApiAnnotation);
  active_loader_->AttachStringForUpload(body_str, "application/json");
  active_loader_->SetAllowHttpErrorResults(true);
  active_loader_->SetTimeoutDuration(base::Seconds(15));

  profile->GetPrefs()->SetString(prefs::kAsteroVpnAccountKey, account_key);

  active_loader_->DownloadToString(
      profile->GetDefaultStoragePartition()
          ->GetURLLoaderFactoryForBrowserProcess()
          .get(),
      base::BindOnce(&AsteroShieldVpnManager::OnLoginResponse,
                     base::Unretained(this), profile, connect_after_bootstrap,
                     std::move(desired_country), std::move(callback)),
      kMaxApiResponseBytes);
}

void AsteroShieldVpnManager::OnLoginResponse(Profile* profile,
                                             bool connect_after_bootstrap,
                                             std::string desired_country,
                                             StateCallback callback,
                                             std::optional<std::string> body) {
  const int code = GetHttpStatusCode(active_loader_.get());
  active_loader_.reset();

  if (!body || code < 200 || code >= 300) {
    if (connect_after_bootstrap) {
      status_ = "error";
    }
    last_error_ = code == 401
                      ? "Invalid ASTERO account key."
                      : "Login failed (HTTP " + base::NumberToString(code) + ").";
    FinishCallback(profile, std::move(callback));
    return;
  }

  auto parsed = base::JSONReader::ReadDict(*body, base::JSON_PARSE_RFC);
  if (!parsed) {
    if (connect_after_bootstrap) {
      status_ = "error";
    }
    last_error_ = "Invalid login response from ASTERO Shield API.";
    FinishCallback(profile, std::move(callback));
    return;
  }

  PrefService* prefs = profile->GetPrefs();
  if (const std::string* token = parsed->FindString("accessToken")) {
    prefs->SetString(prefs::kAsteroVpnAccessToken, *token);
  }
  if (const std::string* tier = parsed->FindString("tier")) {
    prefs->SetString(prefs::kAsteroVpnTier, *tier);
  }
  if (std::optional<double> exp = parsed->FindDouble("proExpiresAt")) {
    prefs->SetDouble(prefs::kAsteroVpnProExpiresAt, *exp);
  }
  if (const std::string* ref = parsed->FindString("referralCode");
      ref && !ref->empty()) {
    prefs->SetString(prefs::kAsteroReferralCode, *ref);
  }
  if (std::optional<int> cnt = parsed->FindInt("referralsCount")) {
    prefs->SetInteger(prefs::kAsteroVpnReferralsCount, *cnt);
  }

  SendBootstrapRequest(profile, connect_after_bootstrap,
                       std::move(desired_country), /*allow_relogin=*/false,
                       std::move(callback));
}

void AsteroShieldVpnManager::SendBootstrapRequest(Profile* profile,
                                                  bool connect_after_bootstrap,
                                                  std::string desired_country,
                                                  bool allow_relogin,
                                                  StateCallback callback) {
  const std::string token =
      profile->GetPrefs()->GetString(prefs::kAsteroVpnAccessToken);
  auto request = std::make_unique<network::ResourceRequest>();
  request->url =
      GURL(GetApiOrigin(profile) + "/v1/bootstrap?country=" +
           base::EscapeQueryParamValue(desired_country, /*use_plus=*/false));
  request->method = "GET";
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  request->headers.SetHeader("Authorization", "Bearer " + token);

  active_loader_ = network::SimpleURLLoader::Create(
      std::move(request), kAsteroShieldApiAnnotation);
  active_loader_->SetAllowHttpErrorResults(true);
  active_loader_->SetTimeoutDuration(base::Seconds(15));
  active_loader_->DownloadToString(
      profile->GetDefaultStoragePartition()
          ->GetURLLoaderFactoryForBrowserProcess()
          .get(),
      base::BindOnce(&AsteroShieldVpnManager::OnBootstrapResponse,
                     base::Unretained(this), profile, connect_after_bootstrap,
                     std::move(desired_country), allow_relogin,
                     std::move(callback)),
      kMaxApiResponseBytes);
}

void AsteroShieldVpnManager::OnBootstrapResponse(
    Profile* profile,
    bool connect_after_bootstrap,
    std::string desired_country,
    bool allow_relogin,
    StateCallback callback,
    std::optional<std::string> body) {
  const int code = GetHttpStatusCode(active_loader_.get());
  active_loader_.reset();

  if (code == 401 && allow_relogin) {
    const std::string key =
        profile->GetPrefs()->GetString(prefs::kAsteroVpnAccountKey);
    if (!key.empty()) {
      SendLoginRequest(profile, key, connect_after_bootstrap,
                       std::move(desired_country), std::move(callback));
      return;
    }
    SendRegisterRequest(profile, connect_after_bootstrap,
                        std::move(desired_country), std::move(callback));
    return;
  }

  if (!body || code < 200 || code >= 300) {
    if (connect_after_bootstrap) {
      status_ = "error";
    }
    last_error_ = "Failed to sync ASTERO Shield nodes (HTTP " +
                  base::NumberToString(code) + ").";
    FinishCallback(profile, std::move(callback));
    return;
  }

  auto parsed = base::JSONReader::ReadDict(*body, base::JSON_PARSE_RFC);
  if (!parsed) {
    if (connect_after_bootstrap) {
      status_ = "error";
    }
    last_error_ = "Malformed bootstrap payload from ASTERO Shield API.";
    FinishCallback(profile, std::move(callback));
    return;
  }

  PrefService* prefs = profile->GetPrefs();
  if (const base::DictValue* acct = parsed->FindDict("account")) {
    if (const std::string* tier = acct->FindString("tier")) {
      prefs->SetString(prefs::kAsteroVpnTier, *tier);
    }
    if (std::optional<double> exp = acct->FindDouble("proExpiresAt")) {
      prefs->SetDouble(prefs::kAsteroVpnProExpiresAt, *exp);
    }
    if (const std::string* ref = acct->FindString("referralCode");
        ref && !ref->empty()) {
      prefs->SetString(prefs::kAsteroReferralCode, *ref);
    }
    if (std::optional<int> cnt = acct->FindInt("referralsCount")) {
      prefs->SetInteger(prefs::kAsteroVpnReferralsCount, *cnt);
    }
    if (std::optional<int> speed = acct->FindInt("freeSpeedLimitMbps")) {
      free_speed_limit_mbps_ = *speed;
    }
  }

  global_port_ = parsed->FindInt("globalPort").value_or(kDefaultGlobalPort);
  countries_.clear();
  country_ports_.clear();

  if (const base::ListValue* list = parsed->FindList("countryPorts")) {
    for (const base::Value& entry : *list) {
      const base::DictValue* item = entry.GetIfDict();
      if (!item) {
        continue;
      }
      ShieldCountryNode node;
      node.country_code =
          item->FindString("countryCode") ? *item->FindString("countryCode") : "";
      node.display_name =
          item->FindString("displayName") ? *item->FindString("displayName") : "";
      node.city = item->FindString("city") ? *item->FindString("city") : "";
      node.local_port = item->FindInt("localPort").value_or(0);
      node.china_optimized = item->FindBool("chinaOptimized").value_or(false);
      node.latency_ms = item->FindInt("latencyMs").value_or(0);
      node.tier = item->FindString("tier") ? *item->FindString("tier") : "pro";
      if (const base::ListValue* protos = item->FindList("protocols")) {
        for (const base::Value& p : *protos) {
          if (p.is_string()) {
            node.protocols.push_back(p.GetString());
          }
        }
      }
      if (!node.country_code.empty() && node.local_port > 0) {
        country_ports_[base::ToUpperASCII(node.country_code)] = node.local_port;
        countries_.push_back(std::move(node));
      }
    }
  }

  cached_singbox_config_json_.clear();
  if (const base::DictValue* cfg = parsed->FindDict("singboxConfig")) {
    if (auto serialized = base::WriteJson(*cfg)) {
      cached_singbox_config_json_ = std::move(*serialized);
    }
  }
  cloud_synced_ = true;

  if (!connect_after_bootstrap) {
    FinishCallback(profile, std::move(callback));
    return;
  }

  // If the cloud fleet has no healthy edge nodes registered yet, fall back to
  // a configured custom node URI if present; otherwise explain clearly.
  if (countries_.empty()) {
    const std::string custom_uri = std::string(base::TrimWhitespaceASCII(
        prefs->GetString(prefs::kAsteroVpnCustomUri), base::TRIM_ALL));
    if (!custom_uri.empty()) {
      std::string label;
      std::string parse_error;
      auto custom_cfg = BuildCustomUriSingboxConfig(
          custom_uri, kDefaultGlobalPort, &label, &parse_error);
      if (custom_cfg) {
        LaunchCoreWithConfig(profile, std::move(*custom_cfg),
                             kDefaultGlobalPort, {}, label, "custom",
                             std::move(callback));
        return;
      }
    }
    status_ = "error";
    last_error_ =
        "Cloud account synced, but no ASTERO edge servers are online yet. "
        "Provision an edge VPS or paste a custom vless:// or hy2:// node URI.";
    FinishCallback(profile, std::move(callback));
    return;
  }

  if (cached_singbox_config_json_.empty()) {
    status_ = "error";
    last_error_ = "Empty sing-box configuration from ASTERO Shield API.";
    FinishCallback(profile, std::move(callback));
    return;
  }

  std::string label = "Auto (Fastest)";
  if (desired_country != "AUTO") {
    for (const auto& node : countries_) {
      if (base::EqualsCaseInsensitiveASCII(node.country_code, desired_country)) {
        label = node.display_name;
        break;
      }
    }
  }

  LaunchCoreWithConfig(profile, cached_singbox_config_json_, global_port_,
                       country_ports_, std::move(label), "cloud",
                       std::move(callback));
}

void AsteroShieldVpnManager::OnCheckoutResponse(
    Profile* profile,
    StateCallback callback,
    std::optional<std::string> body) {
  const int code = GetHttpStatusCode(active_loader_.get());
  active_loader_.reset();

  if (body && code >= 200 && code < 300) {
    if (auto parsed = base::JSONReader::ReadDict(*body, base::JSON_PARSE_RFC)) {
      std::move(callback).Run(std::move(*parsed));
      return;
    }
  }
  base::DictValue err;
  err.Set("error",
          "Could not fetch Pro checkout info (HTTP " +
              base::NumberToString(code) + ").");
  std::move(callback).Run(std::move(err));
}

void AsteroShieldVpnManager::LaunchCoreWithConfig(
    Profile* profile,
    std::string config_json,
    int global_port,
    std::map<std::string, int> country_ports,
    std::string active_label,
    std::string mode_label,
    StateCallback callback) {
  StopCoreProcessLocked();
  const base::FilePath config_dir =
      profile->GetPath().Append(FILE_PATH_LITERAL("AsteroShield"));

  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&AsteroShieldVpnManager::LaunchSingboxBlocking, config_dir,
                     std::move(config_json)),
      base::BindOnce(&AsteroShieldVpnManager::OnCoreLaunched,
                     base::Unretained(this), profile, global_port,
                     std::move(country_ports), std::move(active_label),
                     std::move(mode_label), std::move(callback)));
}

void AsteroShieldVpnManager::OnCoreLaunched(
    Profile* profile,
    int global_port,
    std::map<std::string, int> country_ports,
    std::string active_label,
    std::string mode_label,
    StateCallback callback,
    LaunchResult result) {
  if (!result.ok) {
    StopCoreProcessLocked();
    status_ = "error";
    last_error_ = result.error;
    BumpNetworkRevision(profile);
    FinishCallback(profile, std::move(callback));
    return;
  }

  core_process_ = std::move(result.process);
#if BUILDFLAG(IS_WIN)
  job_handle_ = std::move(result.job_handle);
#endif
  active_config_path_ = std::move(result.config_path);
  global_port_ = global_port;
  active_country_label_ = std::move(active_label);
  active_mode_ = std::move(mode_label);
  status_ = "connected";
  last_error_.clear();

  SetShieldVpnRuntimePorts(global_port, BuildBypassRules(profile),
                           std::move(country_ports));
  BumpNetworkRevision(profile);
  FinishCallback(profile, std::move(callback));
}

void AsteroShieldVpnManager::FinishCallback(Profile* profile,
                                            StateCallback callback) {
  if (callback) {
    std::move(callback).Run(BuildStateDict(profile));
  }
}

}  // namespace containers
