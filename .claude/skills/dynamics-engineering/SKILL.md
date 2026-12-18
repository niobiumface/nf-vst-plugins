---
name: dynamics-engineering
description: Audio-engineering and musical knowledge for dynamics processors - compressor topologies, ballistics, knee and ratio, sidechain filtering, parallel and mid/side compression, tempo-related timing, per-instrument starting points and how to design factory presets. Use when designing, voicing or reviewing any compressor, limiter, gate or expander, or when writing presets for one.
---

# Dynamics engineering

Reference for the theory: Giannoulis, Massberg, Reiss, "Digital Dynamic Range Compressor Design - A Tutorial and
Analysis", JAES 60(6), 2012. Read it before designing a new detector.

## Topology decides the character
| topology | behaviour | use |
|---|---|---|
| feed-forward | exact ratio, can look ahead, can be hard | mastering limiters, surgical work |
| feedback (VMC-1) | the detector hears its own result: soft, self-correcting, ratio depends on level | glue, vocals, bus |
| variable-mu | feedback + gain law of a remote-cutoff tube: ratio rises with level, no fixed threshold feel | bus, mastering |
Never bolt a fixed ratio control onto a vari-mu: the rising ratio is the product.

## Ballistics
- Attack shorter than about 1 ms removes the transient and adds distortion on bass; 10-30 ms lets the transient through
  and makes things punchier. A 1 ms attack is one cycle of 1 kHz but only 1/20 cycle of 50 Hz.
- Any detector faster than the signal's period follows the waveform: that is waveshaping (harmonics, IMD). Cure with
  a ripple hold, RMS/smoothing or a sidechain high-pass, and measure it (SMPTE IMD, 40 Hz THD).
- Release is the musical control. Too fast = distortion and pumping; too slow = the unit never recovers between hits.
  Program-dependent release (fast + slow cap) recovers quickly from transients and slowly from sustained levels.
- Always state how time is defined. Hardware specs often mean "time to get within a few dB", not the 63 % RC time.

## Timing and the tempo (music theory that matters here)
Note length in ms = 60000 / BPM x beats. At 120 BPM: 1/4 = 500, 1/8 = 250, 1/16 = 125, 1/8T = 167.
- Gain should be back near 0 just before the next downbeat you want to hit: set recovery to about the note value
  between hits. On a kick on every quarter at 120 BPM that is at most 300-450 ms.
- Pumping on purpose: recovery around a 1/8 or 1/4 note so the level swells in time.
- Glue: recovery longer than a bar division, GR moving slowly, 1-3 dB.
- Sung phrases: release around a syllable (100-300 ms) follows the words; longer rides the phrase.

## Sidechain filtering
The ear is least sensitive in the bass but bass carries most energy, so an unfiltered detector lets the kick pump the
whole mix. 12 dB/oct high-pass: 60-120 Hz on buses, 100-150 Hz on vocals and guitars, off on kick and bass themselves.
A filter that only feeds the detector does not change the tone in the audio path.

## Stereo
- Linked: the image cannot shift. Default for buses and masters.
- Dual mono: wider and livelier, but the centre wanders. For double-tracked or truly independent sides.
- Mid/side: control the centre without touching the sides. Rotate click-free; check mono compatibility.

## Parallel compression
Blend heavily compressed signal (10-20 dB GR) under the dry one (typically 20-50 %). Dry and wet **must** be sample
aligned and phase matched, or the blend combs. Quiet details rise, peaks stay.

## Starting points (for GR on a program peak)
| source | GR | attack | recovery | SC HPF |
|---|---|---|---|---|
| mix bus | 1-3 dB | slow | medium-long | 80-120 Hz |
| master | 0.5-2 dB | slow | long | 100-150 Hz |
| lead vocal | 3-8 dB | medium | 100-300 ms | 100-130 Hz |
| bass | 4-8 dB | medium | medium | off |
| kick | 3-6 dB | slow (keeps click) | fast | off |
| snare | 4-8 dB | slow | fast | 100-150 Hz |
| drum bus | 3-6 dB | medium-slow | fast-medium | 60-90 Hz, mix 60-80 % |
| room mics | 10-20 dB | fast | fast | 100-200 Hz |

## Designing factory presets
1. Name after the task, not the settings. 2. Level-match every preset (+-0.5 dB) so louder never fakes better
(`<name>_snapshot --presets`). 3. Use musically justified values from the table. 4. Keep BAL/special effects for
clearly named character presets. 5. Presets are starting points: they depend on input level, so set the input knob first.
