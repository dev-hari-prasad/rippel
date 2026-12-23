// Copyright 2026 The Ripple Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SPACE_ICONS_H_
#define CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SPACE_ICONS_H_

#include <string_view>

#include "base/containers/span.h"
#include "base/memory/raw_ptr_exclusion.h"

namespace gfx {
struct VectorIcon;
}

namespace ripple {

// An icon a Space can use (Material Symbols Rounded, as in Chrome).
struct SpaceIcon {
  const char* key;    // Stored in prefs.
  const char* label;  // Shown in the picker.
  // Points into a static constant icon table; never freed.
  RAW_PTR_EXCLUSION const gfx::VectorIcon* icon;
};

// All icons, Home first.
base::span<const SpaceIcon> GetSpaceIcons();
// The icon for `key`, or Home's for an unknown key.
const SpaceIcon& GetSpaceIcon(std::string_view key);
// Dedicated folder glyph for sidebar folders (not offered as a Space icon).
const gfx::VectorIcon& GetFolderIcon();

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SPACE_ICONS_H_
