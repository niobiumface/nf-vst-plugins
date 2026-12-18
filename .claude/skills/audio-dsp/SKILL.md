---
name: audio-dsp
description: DSP recipes and quality rules for the plugins in this repo — envelope followers, noise gates, lookahead limiters, compressors, smoothing, metering, denormals. Use when writing or reviewing any audio processing code.
---

# Audio DSP recipes

All reusable DSP lives header-only in `shared/dsp/`. Prefer extending it over re-implementing per plugin.

## Fundamentals
- One-pole coefficient for a time constant `t` seconds: `c = exp(-1 / (t * fs))`; update `y = x + c * (y - x)`.
- dB ↔ gain: `juce::Decibels::decibelsToGain / gainToDecibels` (use a floor, e.g. -100 dB).
- Recompute coefficients when parameters change (once per block is fine), never per sample with `exp` if avoidable.
- Stereo-link detectors (max of |L|,|R|) so the image doesn't shift.
- Everything multiplying audio is smoothed (`SmoothedValue`, 20–50 ms).

## Noise gate (`shared/dsp/NoiseGate.h`)
- Detector: peak follower, instant attack, ~20 ms release.
- Hysteresis: open at `thr`, close at `thr - hyst` (≈4 dB) → no chatter.
- Hold counter (samples) before closing.
- Gain smoother: attack coefficient when opening, release coefficient when closing. Smoothing linear gain with a one-pole gives a dB-linear fade, which sounds natural.
- Range: closed gain = `dbToGain(range)` (−80 dB ≈ off) so it can also act as an expander/ducker.

## Lookahead brickwall limiter (`shared/dsp/LookaheadLimiter.h`)
Lookahead `L` samples (≈1.5 ms). Per sample, stereo-linked:
1. required gain `r = min(1, ceiling / peak)`
2. `m` = sliding-window minimum of `r` over the last `L+1` samples (monotonic deque, O(1))
3. release: `s = m < s ? m : m + rel * (s - m)` (instant attack onto the held minimum)
4. `g` = moving average of `s` over `L` samples (smooth attack ramp)
5. output = delayed sample (`L` back) × `g`, then a safety hard clip at the ceiling.
Because the min-hold window ≥ the average window, `g` never exceeds the requirement of the sample leaving the delay → no overshoot. Report `L` as latency.

## De-esser (`shared/dsp/DeEsser.h`)
- Detector on the live input: two cascaded SVF bandpasses (or highpasses) -> mean square (3 ms) -> dB.
  Relative mode compares the band with the full-band level (works at any input gain) and fades out near silence.
- Gain computer: 6 dB soft knee, reduction saturates at `range` with `tanh` (no hard corner).
- Lookahead without changing latency: the audio delay is fixed (5 ms, reported), only the gain is delayed less.
- Split mode is a `DynamicShelf` (`lp + k*sqrt(g)*bp + g*hp` from one SVF): the poles stay put, only the output mix
  follows the gain, so it is click-free and exactly the input when `g = 1`. Prefer this over a crossover
  (an LR4 split is an allpass even when idle and changes peaks).
- Smack stage: crest factor (0.5 ms vs. 120 ms up / 30 ms down mean square) above 1.5 kHz; an onset opens a
  5 ms hold + 7 ms fade window, so clicks vanish and sustained sounds only lose the first milliseconds.
- Filter coefficients are smoothed and recomputed every 16 samples, not per sample.

## Saturator (`shared/dsp/Saturator.h`)
- Runs at the oversampled rate; the plugin uses `juce::dsp::Oversampling` (4×, FIR equiripple, `useIntegerLatency = true`) and reports that latency.
- Every curve has slope 1 at 0, so 0 dB drive leaves quiet signals untouched. Bias: `f(u + b) - f(b)` (no DC at rest), then a DC blocker.
- Do the dry/wet mix *inside* the oversampled domain: dry and wet then share the same filters (no comb filtering); bypass = mix 0 through the same path keeps latency constant.
- Auto gain: RMS of a −12 dBFS sine through the curve (128-point table) vs. in, clamped to −24…+12 dB, computed once per block and smoothed.
- Mode switches crossfade the two curves over 25 ms. Tilt gains are computed per block, never `exp` per sample.

## Tape delay (`shared/dsp/TapeDelay.h`)
- Record path: `in + fb * playback` -> highcut -> lowcut (TPT SVFs, coefficients every 16 samples) -> `tanh(k x)/k` -> tape.
  Filters and saturation sit inside the loop, so each repeat is darker than the last and >100 % feedback self-oscillates but stays bounded.
- Playback: cubic Hermite read; delay time glides through a 0.25 s one-pole (tape-motor pitch bend, never clicks).
- Wow = slow sine + random drift, flutter = two faster sines; depth scales with `wow^2` so low settings stay subtle.
- Ping-pong is a crossfade (0..1): input summed into the left line, each line feeds the other – no clicks when toggled.
- UI events: `OnsetDetector` (fast vs. slow envelope + refractory time) on the wet signal counts echo arrivals into atomics.

## Bitcrusher (`shared/dsp/Bitcrusher.h`)
- Drive -> hard clip at full scale -> stereo-linked sample & hold (phase accumulator at the host rate, so the rate is exact at any
  sample rate; no anti-alias filters on purpose) -> quantiser -> 12 dB/oct TPT lowpass (tone) -> dry/wet.
- Mid-tread quantiser `round(u*h)/h`, `h = 2^(bits-1)` with continuous bits: silence stays silent (no DC), 1 bit = -1/0/+1.
- Mu-law mode compands (mu 255) before quantising and expands after; `pow` only per held sample.
- Jitter randomises each hold period (+-90 %). Tone "open" bypasses the filter output but keeps the filter running (no click on re-entry).
- `processFrame` returns the |crushed - clean| error for the GRIT meter and can hand out the crushed mono signal for a scope.

## Metering
- Audio thread writes peak values into `std::atomic<float>` using a "max since last read" pattern; UI reads with `exchange(0)` each frame.
- Gain reduction is reported as the minimum gain in the block.

## Testing
- Feed synthetic signals (sine bursts, silence, full-scale square) in a small console harness or the Standalone build.
- Check: no output above ceiling, no clicks at gate open/close, no NaN/denormal CPU spikes on silence, correct behaviour at 44.1–192 kHz.

## VA synth voice (`shared/dsp/Hydra.h`)
- Morphing oscillator: evaluate only the two neighbouring waveforms of the morph and crossfade; all are phase-aligned (rising zero crossing at phase 0) so the crossfade never cancels. PolyBLEP with `|inc|` also works for negative increments (through-zero FM).
- Band-limited hard sync: run the oscillator output one sample late; at a reset `x` samples after the master wrap, add `h/2*x^2` to the delayed sample and `-(h - natural)/2*(1-x)^2` to the current one (`h` = naive jump, `natural` = the step the regular BLEP already corrects at phase 0).
- TPT ladder: solve the feedback loop for y4 (`(G^4 u + S) / (1 + k G^4)`), apply tanh to the loop input only, then run the four one-poles; tap stage 2 for 12 dB. Audio-rate cutoff FM: scale `g` by a fast `exp2` per sample instead of a `tan`.
- Control rate 16 samples for pitch / cutoff / filter env; amp env per sample; a voice starting mid-period runs its control step immediately.

## Wavetable synth (`shared/dsp/LichCore.h`, `Lich.h`)
- Build each voice's cycle from the spectrum instead of storing mipmaps: interpolate the frame (complex = linear, or magnitude + shortest-way phase = spectral, no cancellation), filter in the spectral domain, cut at the mip level, real IFFT. Rebuild only when an input changed and crossfade two cycle buffers.
- Band limit with 2x oversampling: keep harmonics up to the host sample rate / f0 (not Nyquist); warps then have an octave of headroom and the halfband decimator removes the rest. Include the warp's phase stretch (sync, formant) in f0.
- Resynthesis: YIN needs an octave check (a much deeper dip at 2x the lag = the true period). Phases relative to the fundamental (phi_h - h*phi_1) make frames from different windows consistent.
- Swapping big tables to the audio thread: hazard pointer (`do { p = latest; hazard = p; } while (latest != p)`), the message thread frees retired tables that are neither latest nor hazard.
