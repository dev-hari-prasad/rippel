// Copyright 2026 The Helium Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.
// -----------------------------------------------------------------------
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_PUBLIC_COMMON_RIPPLE_NOISE_NOISE_TOKEN_MOJOM_TRAITS_H_
#define THIRD_PARTY_BLINK_PUBLIC_COMMON_RIPPLE_NOISE_NOISE_TOKEN_MOJOM_TRAITS_H_

#include <cstdint>

#include "base/notreached.h"
#include "mojo/public/cpp/bindings/enum_traits.h"
#include "mojo/public/cpp/bindings/struct_traits.h"
#include "third_party/blink/public/common/common_export.h"
#include "third_party/blink/public/common/ripple_noise/noise_token.h"
#include "third_party/blink/public/mojom/ripple_noise/noise_token.mojom-shared.h"

namespace mojo {

template <>
struct BLINK_COMMON_EXPORT
    EnumTraits<blink::mojom::RippleNoiseFeature, blink::RippleNoiseFeature> {
  static blink::mojom::RippleNoiseFeature ToMojom(
      blink::RippleNoiseFeature feature) {
    switch (feature) {
      case blink::RippleNoiseFeature::kCanvas:
        return blink::mojom::RippleNoiseFeature::kCanvas;
      case blink::RippleNoiseFeature::kAudio:
        return blink::mojom::RippleNoiseFeature::kAudio;
      case blink::RippleNoiseFeature::kHardware:
        return blink::mojom::RippleNoiseFeature::kHardware;
    }
    NOTREACHED();
  }

  static blink::RippleNoiseFeature FromMojom(
      blink::mojom::RippleNoiseFeature input) {
    switch (input) {
      case blink::mojom::RippleNoiseFeature::kCanvas:
        return blink::RippleNoiseFeature::kCanvas;
      case blink::mojom::RippleNoiseFeature::kAudio:
        return blink::RippleNoiseFeature::kAudio;
      case blink::mojom::RippleNoiseFeature::kHardware:
        return blink::RippleNoiseFeature::kHardware;
    }

    NOTREACHED();
  }
};

template <>
struct BLINK_COMMON_EXPORT StructTraits<blink::mojom::RippleNoiseTokenDataView,
                                        blink::RippleNoiseToken> {
  static uint64_t value(const blink::RippleNoiseToken& token) {
    return token.Value();
  }

  static bool Read(blink::mojom::RippleNoiseTokenDataView data,
                   blink::RippleNoiseToken* out) {
    *out = blink::RippleNoiseToken(data.value());
    return true;
  }
};

}  // namespace mojo

#endif  // THIRD_PARTY_BLINK_PUBLIC_COMMON_RIPPLE_NOISE_NOISE_TOKEN_MOJOM_TRAITS_H_
