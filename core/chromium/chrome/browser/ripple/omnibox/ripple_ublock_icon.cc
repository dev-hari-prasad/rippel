// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/omnibox/ripple_ublock_icon.h"

#include <iterator>

namespace ripple {

namespace {

using gfx::CANVAS_DIMENSIONS;
using gfx::CLOSE;
using gfx::CUBIC_TO;
using gfx::FILL_RULE_NONZERO;
using gfx::H_LINE_TO;
using gfx::LINE_TO;
using gfx::MOVE_TO;
using gfx::V_LINE_TO;

// 20x20 canvas: #S13 SF Rounded Crest (outline), self-contained vector path.
constexpr gfx::PathElement kRippleUBlockPath[] = {
    CANVAS_DIMENSIONS, 20,
    FILL_RULE_NONZERO,
    // Outer contour (clockwise)
    MOVE_TO, 10.0f, 1.8f,
    CUBIC_TO, 11.9f, 3.1f, 14.0f, 3.8f, 16.2f, 4.0f,
    CUBIC_TO, 16.8f, 4.06f, 17.2f, 4.55f, 17.2f, 5.15f,
    V_LINE_TO, 8.9f,
    CUBIC_TO, 17.2f, 13.4f, 14.4f, 16.8f, 10.45f, 18.3f,
    CUBIC_TO, 10.16f, 18.41f, 9.84f, 18.41f, 9.55f, 18.3f,
    CUBIC_TO, 5.6f, 16.8f, 2.8f, 13.4f, 2.8f, 8.9f,
    V_LINE_TO, 5.15f,
    CUBIC_TO, 2.8f, 4.55f, 3.2f, 4.06f, 3.8f, 4.0f,
    CUBIC_TO, 6.0f, 3.8f, 8.1f, 3.1f, 10.0f, 1.8f,
    CLOSE,
    // Inner cutout (counter-clockwise for crisp 1.5px stroke)
    MOVE_TO, 10.0f, 3.55f,
    CUBIC_TO, 8.2f, 4.68f, 6.3f, 5.28f, 4.35f, 5.48f,
    V_LINE_TO, 8.9f,
    CUBIC_TO, 4.35f, 12.65f, 6.65f, 15.55f, 10.0f, 16.85f,
    CUBIC_TO, 13.35f, 15.55f, 15.65f, 12.65f, 15.65f, 8.9f,
    V_LINE_TO, 5.48f,
    CUBIC_TO, 13.7f, 5.28f, 11.8f, 4.68f, 10.0f, 3.55f,
    CLOSE,
};

constexpr gfx::PathElement kRippleUBlockFilledPath[] = {
    CANVAS_DIMENSIONS, 20,
    FILL_RULE_NONZERO,
    MOVE_TO, 10.0f, 1.8f,
    CUBIC_TO, 11.9f, 3.1f, 14.0f, 3.8f, 16.2f, 4.0f,
    CUBIC_TO, 16.8f, 4.06f, 17.2f, 4.55f, 17.2f, 5.15f,
    V_LINE_TO, 8.9f,
    CUBIC_TO, 17.2f, 13.4f, 14.4f, 16.8f, 10.45f, 18.3f,
    CUBIC_TO, 10.16f, 18.41f, 9.84f, 18.41f, 9.55f, 18.3f,
    CUBIC_TO, 5.6f, 16.8f, 2.8f, 13.4f, 2.8f, 8.9f,
    V_LINE_TO, 5.15f,
    CUBIC_TO, 2.8f, 4.55f, 3.2f, 4.06f, 3.8f, 4.0f,
    CUBIC_TO, 6.0f, 3.8f, 8.1f, 3.1f, 10.0f, 1.8f,
    CLOSE,
};

constexpr gfx::VectorIconRep kRippleUBlockRepList[] = {{kRippleUBlockPath}};
constexpr gfx::VectorIconRep kRippleUBlockFilledRepList[] = {
    {kRippleUBlockFilledPath}};

}  // namespace

constexpr gfx::VectorIcon kRippleUBlockIcon(kRippleUBlockRepList,
                                            std::size(kRippleUBlockRepList),
                                            "ripple::kRippleUBlockIcon");
constexpr gfx::VectorIcon kRippleUBlockFilledIcon(
    kRippleUBlockFilledRepList,
    std::size(kRippleUBlockFilledRepList),
    "ripple::kRippleUBlockFilledIcon");

}  // namespace ripple
