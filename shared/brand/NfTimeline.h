#pragma once

/** Shared timeline of the n-f.pro splash (seconds from start). The picture (NfSplash.h) and the sound
    (NfSplashSound.h) both read these, so they stay in sync. */
namespace nf::timeline
{
inline constexpr float appearEnd  = 0.35f;  // "n" and "-" fade in
inline constexpr float fallStart  = 0.45f;  // the inverted cross drops out of the sky
inline constexpr float impact     = 1.05f;  // ...and bites into the ground
inline constexpr float crack      = 1.65f;  // the top cracks
inline constexpr float bendStart  = 1.72f;  // and snaps over to the right -> "f"
inline constexpr float bendEnd    = 2.05f;
inline constexpr float proStart   = 2.25f;  // ".pro" appears glyph by glyph
inline constexpr float proStep    = 0.09f;
inline constexpr float zoomStart  = 3.00f;  // zoom + fade out
inline constexpr float end        = 3.60f;
} // namespace nf::timeline
