// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_BROWSER_UI_CONTAINERS_ASTERO_SHIELD_VPN_MANAGER_H_
#define BRAVE_BROWSER_UI_CONTAINERS_ASTERO_SHIELD_VPN_MANAGER_H_

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/no_destructor.h"
#include "base/process/process.h"
#include "base/values.h"
#include "build/build_config.h"

#if BUILDFLAG(IS_WIN)
#include "base/win/scoped_handle.h"
#endif

class Profile;

namespace network {
class SimpleURLLoader;
}

namespace containers {

struct ShieldCountryNode {
  ShieldCountryNode();
  ShieldCountryNode(const ShieldCountryNode&);
  ShieldCountryNode& operator=(const ShieldCountryNode&);
  ~ShieldCountryNode();

  std::string country_code;
  std::string display_name;
  std::string city;
  int local_port = 0;
  bool china_optimized = false;
  int latency_ms = 0;
  std::string tier;
  std::vector<std::string> protocols;
};

// Native ASTERO Shield VPN controller.
//
// - Consumes 0 MB RAM when disconnected (astero_shield_core.exe is only
//   spawned while connected, attached to a Windows Job Object with
//   JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE so no orphan process can ever survive).
// - Communicates with the ASTERO Shield Control Plane (Cloudflare Worker + D1)
//   using Chromium's own SimpleURLLoader with proxy-bypass for the API host.
// - Routes global browser traffic via 127.0.0.1:41080 and per-Session country
//   traffic via 127.0.0.1:41081+ live through ProfileNetworkContextService.
// - Also supports custom VLESS REALITY / Hysteria2 URI import for power users.
class AsteroShieldVpnManager {
 public:
  using StateCallback = base::OnceCallback<void(base::DictValue)>;

  static AsteroShieldVpnManager* GetInstance();

  AsteroShieldVpnManager(const AsteroShieldVpnManager&) = delete;
  AsteroShieldVpnManager& operator=(const AsteroShieldVpnManager&) = delete;

  // Builds a snapshot of the current VPN state (account, countries, status).
  base::DictValue BuildStateDict(Profile* profile);

  // Refreshes account & available edge nodes from the Control Plane (auto-
  // registers an anonymous account key on first run).
  void RefreshFromCloud(Profile* profile, StateCallback callback);

  // Connects ASTERO Shield VPN globally (+ per-session country ports).
  // `country_code` is "AUTO" or an ISO code like "DE", "FI", "US", "JP".
  void Connect(Profile* profile,
               const std::string& country_code,
               StateCallback callback);

  // Disconnects immediately and restores direct/system networking.
  void Disconnect(Profile* profile, StateCallback callback);

  // Signs into an existing ASTERO Shield account key (ASTERO-XXXX-...) to sync
  // Pro status across devices.
  void LoginWithAccountKey(Profile* profile,
                           const std::string& account_key,
                           StateCallback callback);

  // Updates VPN settings (customApiOrigin, customNodeUri, autoConnect, country).
  void UpdateSettings(Profile* profile,
                      const std::string& api_origin,
                      const std::string& custom_uri,
                      bool auto_connect,
                      StateCallback callback);

  // Requests Pro checkout metadata (Stripe / Crypto) from the Control Plane.
  void RequestCheckout(Profile* profile,
                       const std::string& plan,
                       const std::string& method,
                       StateCallback callback);

  // Returns cached list of countries for the Sessions drawer country selector.
  const std::vector<ShieldCountryNode>& countries() const { return countries_; }

 private:
  friend class base::NoDestructor<AsteroShieldVpnManager>;
  struct LaunchResult;

  static LaunchResult LaunchSingboxBlocking(base::FilePath config_dir,
                                            std::string config_json);

  AsteroShieldVpnManager();
  ~AsteroShieldVpnManager();

  bool IsCoreProcessAlive();
  void StopCoreProcessLocked();
  void BumpNetworkRevision(Profile* profile);
  std::string BuildBypassRules(Profile* profile) const;
  std::string GetApiOrigin(Profile* profile) const;

  void EnsureAuthenticatedThen(Profile* profile,
                               bool connect_after_bootstrap,
                               std::string desired_country,
                               StateCallback callback);
  void SendRegisterRequest(Profile* profile,
                           bool connect_after_bootstrap,
                           std::string desired_country,
                           StateCallback callback);
  void SendLoginRequest(Profile* profile,
                        std::string account_key,
                        bool connect_after_bootstrap,
                        std::string desired_country,
                        StateCallback callback);
  void SendBootstrapRequest(Profile* profile,
                            bool connect_after_bootstrap,
                            std::string desired_country,
                            bool allow_relogin,
                            StateCallback callback);

  void OnRegisterResponse(Profile* profile,
                          bool connect_after_bootstrap,
                          std::string desired_country,
                          StateCallback callback,
                          std::optional<std::string> body);
  void OnLoginResponse(Profile* profile,
                       bool connect_after_bootstrap,
                       std::string desired_country,
                       StateCallback callback,
                       std::optional<std::string> body);
  void OnBootstrapResponse(Profile* profile,
                           bool connect_after_bootstrap,
                           std::string desired_country,
                           bool allow_relogin,
                           StateCallback callback,
                           std::optional<std::string> body);
  void OnCheckoutResponse(Profile* profile,
                          StateCallback callback,
                          std::optional<std::string> body);

  void LaunchCoreWithConfig(Profile* profile,
                            std::string config_json,
                            int global_port,
                            std::map<std::string, int> country_ports,
                            std::string active_label,
                            std::string mode_label,
                            StateCallback callback);
  void OnCoreLaunched(Profile* profile,
                      int global_port,
                      std::map<std::string, int> country_ports,
                      std::string active_label,
                      std::string mode_label,
                      StateCallback callback,
                      LaunchResult result);

  void FinishCallback(Profile* profile, StateCallback callback);

  std::unique_ptr<network::SimpleURLLoader> active_loader_;

  base::Process core_process_;
#if BUILDFLAG(IS_WIN)
  base::win::ScopedHandle job_handle_;
#endif
  base::FilePath active_config_path_;

  std::string status_ = "disconnected";  // disconnected | connecting | connected | error
  std::string last_error_;
  std::string active_country_label_;
  std::string active_mode_;  // "cloud" | "custom"
  int global_port_ = 41080;
  int free_speed_limit_mbps_ = 15;
  bool cloud_synced_ = false;
  std::string cached_singbox_config_json_;
  std::vector<ShieldCountryNode> countries_;
  std::map<std::string, int> country_ports_;
};

}  // namespace containers

#endif  // BRAVE_BROWSER_UI_CONTAINERS_ASTERO_SHIELD_VPN_MANAGER_H_
