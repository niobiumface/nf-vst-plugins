---
name: studio-dsp
description: Audio quality and performance rules plus analog-modelling recipes (tubes, transformers, variable-mu, rectifier detectors, VU) for the n-f.pro Studio Series effects. Use when writing, tuning or reviewing DSP for any Studio Series plugin.
---

# Studio Series DSP

The Studio Series promises **mastering-grade audio and lean CPU**. These rules come on top of `audio-dsp`
(real-time safety, smoothing, denormals).

## Quality bar (must be measured, not assumed)
| item | requirement |
|---|---|
| aliasing | worst non-harmonic component in 0-20 kHz <= -90 dB re fundamental with 8-17 kHz sines driven +20 dB |
| bypass / dry path | nulls against the latency-compensated input to <= -140 dB below 20 kHz (linear phase, integer latency) |
| precision | double for all state and math; double-precision host path (`supportsDoublePrecisionProcessing`) |
| idle noise / DC | none added; silence in = silence out (DC blockers / coupling HPFs after asymmetric stages) |
| linearity at rest | below the knee the unit is level-exact (+-0.05 dB) and THD follows the model, not numerical error |
| latency | constant, reported via `setLatencySamples`, identical in bypass |
| bypass / power | click-free crossfade **inside** the oversampled domain (dry and wet share the same filters) |
| CPU | <= 5 % of one core per stereo instance at 48 kHz (measure with `<name>_snapshot --measure`) |
| automation | every parameter smoothed or crossfaded; switches never click |

## Structure
- Nonlinear processing runs at **4x** with `sdsp::Oversampler4x` (`shared/dsp/Oversampler.h`): two polyphase
  half-band FIR stages, Kaiser windowed for -140 dB (stage 1: flat to 20 kHz, stop from 28 kHz, 119 taps; stage 2: flat to
  28 kHz, stop from 68 kHz, 51 taps), exact integer latency (72 samples) by padding stage 2 to a multiple of 4.
  **Do not use juce::dsp::Oversampling** here: its max-quality stop band is only -75 dB on the way down, and its
  integer-latency option adds a Thiran allpass, so the dry path no longer nulls (measured -16 dB).
- The processor converts float host buffers into a preallocated double buffer per chunk; `processBlock (AudioBuffer<double>&)`
  is implemented too (one template for both).
- DSP lives JUCE-free in `shared/dsp/<Model>.h` (namespace `sdsp`), processes a **stereo frame** per call, takes
  smoothed gains from the processor. The processor only reads parameters once per block and chunks the buffer to the
  oversampler's block size.
- Internal reference: 1.0 = 0 dBFS. Meters: 0 VU = -18 dBFS RMS sine (mean-rectified 0.1134).
- Every nonlinearity is normalised to slope 1 at its operating point, so the drive control changes colour, not level.

## Analog recipes (as used in `shared/dsp/VariMu.h`)
- **Variable-mu (remote-cutoff) push-pull stage**: exponential plate law `I = I0 exp(vg / Vk)`. Push-pull difference =
  `exp(-bias) * sinh(u)` -> gain reduction exactly linear in dB from the control voltage, odd curvature from the grid
  swing. Half mismatch `eps` adds `exp(-bias) * eps * cosh(u)`: even harmonics + control-voltage thump (BAL trim nulls it).
  Grid current: `u / (1 + (u / (bias0 + cv))^4)^(1/4)`.
- **Feedback compression**: detect after the gain stage (and the output triode), apply the bias to the next sample.
  Ratio rises with level automatically (vari-mu "variable ratio").
- **Diode rectifier detector (6AL5)**: full-wave, conduction threshold with a quadratic soft knee, RC charge = attack,
  cap discharge towards 0 = recovery (not towards the target: that is what a real peak detector does), a second slow
  cap shares the charge for program-dependent release; HOLD = very long discharge.
- **Triode stage (6CG7)**: `(tanh(k (x + c)) - tanh(kc)) / (k (1 - tanh^2(kc)))` - asymmetric, 2nd harmonic dominant,
  slope 1 at rest. Remove DC afterwards (transformer HPF).
- **Transformer**: coupling HPF (4-9 Hz), low band (one-pole 90 Hz) saturates `lf / sqrt(1 + s lf^2)` (core flux grows
  towards low frequencies), 2-pole TPT lowpass for the leakage resonance (Q 0.6-0.9). Load/impedance changes = different
  saturation + HF corner (200 ohm: more iron, ~-1.7 dB at 20 kHz; 600 ohm: open, slight bump).
- **Sidechain HPF** (~25 Hz) keeps DC thump and sub rumble out of the detector.
- **Ripple hold**: after the detector charges, wait 12 ms before discharging - a full-wave rectified bass note no longer
  modulates the gain every half cycle (less LF distortion / IMD than the hardware, same attack and release feel).
- **Grid RC network**: 2-pole lowpass between detector and bias, corner 0.4 / attack time (40 Hz .. 3 kHz).
- **High-passes** as TPT one-poles (`x - lp`), never `a * (y1 + x - x1)` - better precision at 5 Hz / 192 kHz.

## Performance tricks that keep the sound
- Taylor series for transcendental functions in their common range (sinh/cosh for |u| < 0.5 to 9th order, error
  < 1e-10), exact functions only outside; no cancellation for small signals.
- `fastTanh` (7/6 Lambert continued fraction, |err| < 2e-7 for |x| < 2), constants precomputed (`constexpr`).
- Run only the active branch of switchable models; crossfade both only while switching and copy the live state into the
  idle branch when a crossfade starts.
- Coefficients (`exp`, `tan`) once per block or on change, never per sample.
- One `exp(-cv)` per frame for the gain, shared by both channels (stereo-linked detector).

## Measurement (`tests/<name>_snapshot.cpp --measure`)
Always print and check: numerical floor (non-harmonic residual of a -60 dBFS sine), bypass null (band-limited noise vs
the latency-compensated input, full band and below 20 kHz) + impulse alignment, SMPTE IMD, static curve (input sweep ->
output, gain, THD, H2, H3), aliasing with hard-driven high sines (Blackman-Harris window, scan 0-20 kHz), frequency
response of every voicing/impedance, CPU at 44.1/48/96 kHz with latency. `--presets` plays every program and prints GR
and level change (keep factory programs level-matched within +-0.5 dB). Re-run after every DSP change and compare with the numbers in the plugin's CLAUDE.md entry.
