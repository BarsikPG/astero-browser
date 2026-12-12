// Copyright (c) 2025 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/components/containers/core/common/features.h"

namespace containers::features {

// Enable Container Tabs (ASTERO Isolated Sessions). Allows users to open
// websites in isolated tabs, keeping cookies, storage, proxies, and
// fingerprints separate within the same browser profile.
BASE_FEATURE(kContainers, base::FEATURE_ENABLED_BY_DEFAULT);

}  // namespace containers::features
