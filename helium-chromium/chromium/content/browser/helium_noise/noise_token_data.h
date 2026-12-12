// Copyright 2026 The Helium Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.
// -----------------------------------------------------------------------
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CONTENT_BROWSER_HELIUM_NOISE_NOISE_TOKEN_DATA_H_
#define CONTENT_BROWSER_HELIUM_NOISE_NOISE_TOKEN_DATA_H_

#include <string_view>

#include "base/containers/flat_map.h"
#include "base/supports_user_data.h"
#include "content/common/content_export.h"
#include "third_party/blink/public/common/helium_noise/noise_token.h"

namespace blink {
class StorageKey;
}  // namespace blink

namespace net {
class SchemefulSite;
}  // namespace net

namespace url {
class Origin;
}  // namespace url

namespace content {

class BrowserContext;

// A user data class that generates and stores BrowserContext-associated noise
// tokens used for noising fingerprintable data.
class CONTENT_EXPORT HeliumNoiseTokenData
    : public base::SupportsUserData::Data {
 public:
  HeliumNoiseTokenData();
  ~HeliumNoiseTokenData() override;

  // Gets a map of BrowserContext-associated & feature-specific noise tokens
  // derived from `top_level_site` and optional storage partition key
  // (`partition_domain`, `partition_name`) so each isolated session/container
  // receives a distinct yet reload-consistent fingerprint.
  static blink::HeliumNoiseTokenMap GetTokens(
      BrowserContext* context,
      const net::SchemefulSite& top_level_site,
      std::string_view partition_domain = {},
      std::string_view partition_name = {});

  // Gets the noise tokens for a main frame document with `origin`. Opaque
  // origins use the site of their precursor origin, so that sandboxed
  // documents don't get fresh tokens on every load. Returns an empty map if
  // noising is disabled for the origin.
  static blink::HeliumNoiseTokenMap GetTokensForMainFrame(
      BrowserContext* context,
      const url::Origin& origin,
      std::string_view partition_domain = {},
      std::string_view partition_name = {});

  // Gets the noise tokens for a service worker with `storage_key`. Service
  // workers can start without any client, so the top-level origin that noising
  // settings are keyed by is approximated from the StorageKey. Returns an empty
  // map if noising is disabled for the worker's top-level context.
  static blink::HeliumNoiseTokenMap GetTokensForWorker(
      BrowserContext* context,
      const blink::StorageKey& storage_key,
      std::string_view partition_domain = {},
      std::string_view partition_name = {});

  // Regenerates all noise tokens, returning a HeliumNoiseTokenData instance.
  static HeliumNoiseTokenData* RegenerateTokens(BrowserContext* context);

 private:
  // Helper to get or create HeliumNoiseTokenData for a BrowserContext.
  static HeliumNoiseTokenData* GetBrowserTokens(
      BrowserContext* context);

  // Map of noise tokens per feature for a BrowserContext.
  base::flat_map<blink::HeliumNoiseFeature, blink::HeliumNoiseToken>
      session_tokens_;
};

}  // namespace content

#endif  // CONTENT_BROWSER_HELIUM_NOISE_NOISE_TOKEN_DATA_H_
