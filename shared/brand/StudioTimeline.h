#pragma once

/** Timeline of the n-f.pro STUDIO SERIES splash (seconds). Picture (StudioSplash.h) and sound (StudioSplashSound.h)
    both read it.  Dark studio -> mains relay -> the overhead light strikes (flickers) -> a light glint sweeps across the
    brushed nameplate -> the inverted-cross "f" ignites like a valve heater -> pilot click -> the plate dissolves into the unit. */
namespace studio::timeline
{
inline constexpr float relay      = 0.06f;
inline constexpr float flicker[]  = { 0.26f, 0.34f, 0.47f };   // light strikes (onsets)
inline constexpr float flickerLen[] = { 0.035f, 0.045f, 0.0f }; // 0 = stays on
inline constexpr float lightFull  = 0.75f;
inline constexpr float sweepStart = 0.80f;   // glint travels left -> right
inline constexpr float sweepEnd   = 2.05f;
inline constexpr float ignite     = 1.30f;   // the cross starts to glow
inline constexpr float igniteFull = 1.95f;
inline constexpr float pilot      = 2.30f;   // little toggle click
inline constexpr float fadeStart  = 2.80f;
inline constexpr float end        = 3.45f;
} // namespace studio::timeline
