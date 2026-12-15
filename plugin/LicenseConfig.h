#pragma once

// eq1's licensing settings (ADR 0004; plugkit's Licensing.h and Upgrade.h). The values marked PLACEHOLDER must be
// replaced before the first sale; tools/license/README.md says how.

#include <juce_core/juce_core.h>

namespace eq1::licensing
{

inline const juce::String product { "eq1" };
inline const juce::String company { "eq1" }; // names the per-machine Trial folder: /Users/Shared/eq1/eq1
// The major version License Keys must name: eq1 1.x (spec #1, "License Keys").
inline constexpr int majorVersion = 1;
inline const juce::String keyFileExtension { ".eq1license" };

// PLACEHOLDER: the built-in public key, from `plugkit_license_tool genkey` (tools/license/README.md). While it is
// empty, every License Key is refused with "This build can't check License Keys yet.", so nothing unlocks by accident.
inline const juce::String publicKey {};

// PLACEHOLDER: Buy's checkout page, until Pat picks the store (Lemon Squeezy or Paddle, eq1#62). The Heartbeat's
// answer will override it once it exists (spec #1, "Store and server").
inline const juce::String checkoutUrl { "https://example.com/PLACEHOLDER-eq1-checkout" };

} // namespace eq1::licensing
