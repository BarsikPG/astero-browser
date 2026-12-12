// Copyright 2026 The Helium Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CONTENT_PUBLIC_BROWSER_HELIUM_NOISE_TOKENS_H_
#define CONTENT_PUBLIC_BROWSER_HELIUM_NOISE_TOKENS_H_

#include "content/common/content_export.h"

namespace content {

class BrowserContext;

// Regenerates all Helium/ASTERO anti-fingerprinting noise seeds for
// `browser_context` so subsequent page loads receive fresh per-site and
// per-session fingerprint hashes.
CONTENT_EXPORT void RegenerateHeliumNoiseTokens(
    BrowserContext* browser_context);

}  // namespace content

#endif  // CONTENT_PUBLIC_BROWSER_HELIUM_NOISE_TOKENS_H_
