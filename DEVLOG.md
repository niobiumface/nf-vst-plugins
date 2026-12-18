# Devlog

## 2026-12-18 – LAMINA PL-1: loud bursts on program change fixed
- Cause: the DRIVE stage's ADAA kept the previous sample's antiderivative from the old curve when DRIVE moved
  (program change or automation). (F_new(x1) - F_old(x0)) / dx with a tiny dx gave bursts up to +84 dBFS that the plate
  then rang out. Now `setDriveCurve` recomputes F0 for the new curve, and the ADAA output is clamped to the curve's range.
- Last-resort guard: the wet signal is clamped to +-4 (+12 dBFS) and NaN becomes 0.
- Audit: new checks "program changes while playing" (random factory programs every 50-310 ms, blocks 64/256/1024,
  peak must stay within 3 dB of the loudest steady program) and "DRIVE automation on a quiet signal". The automation
  storm check now measures the automated run itself (it measured a second, static run before).
- KERF, Omen and Organum checked: their ADAA already re-evaluates the previous point with the current curve.

## 2026-12-18 – LAMINA PL-1: phase-3 faceplate and Schauglas

**Status:** the 3U faceplate replaces the generic editor. Not tested in a DAW yet.

- The window in the middle shows the plate the DSP is ringing: the engine exports the envelopes of the 96 lowest
  (m, n) modes 60 times a second, the editor sums the mode shapes on a 97 x 61 grid and turns every mode at a slow
  visual rate, so the plate moves in slow motion with the real modes. Driver and pickups are dragged on the plate.
- SAND sprinkles sand that collects on the nodal lines of the strongest modes and stays there when the plate stops.
- Frame cost was 8.6 ms at 2x on the first try; capping the window at 1.25 px per logical px and 30 fps brought it to
  about 1.7 ms. DSP CPU unchanged (HQ 4.8 %, ECO 2.2 % at 48 kHz), audit 12/12.

## 2026-12-18 – LAMINA PL-1: phase-2 plugin (DSP complete, stand-in UI)

**Status:** the prototype sound passed the listening test. The plugin `plugins/Lamina` has the full DSP, 16 factory
programs, user presets and A/B, a stereo sidechain bus, and a generic editor as a stand-in. The photoreal 3U UI with the
animated plate comes in phase 3. Not tested in a DAW yet.

- Engine `shared/dsp/Lamina.h`: send (mono) x THROW -> DRIVE (asymmetric tanh, ADAA1, 4x, inside a -18 dB @ 5 kHz
  de-/re-emphasis pair) -> 5 Hz DC block -> LOW/HIGH CUT -> pre-delay (Hermite, BPM sync in the processor) -> one of
  six prepared plates (3 materials x ECO/HQ, the old one rings out on a switch) -> UNMASK (12 half-octave bells, key =
  dry or external sidechain) -> BASS/TREBLE shelves -> bass mono + WIDTH -> MIX / OUTPUT / bypass. Zero latency.
- `lamina_snapshot --measure` (48 kHz, cloud Xeon, SSE2): bypass and MIX 0 null exactly; T60 per octave tracks DECAY
  0.4-6 s; material / quality switches keep the wet level within 0.11 dB; DRIVE alias floor -93.7 dB at 8, 12 and
  17 kHz, DRIVE 20 and 100 % (at the measurement floor); UNMASK 40 %: wet -10.5 dB while the voice sings, -4.7 dB
  between phrases; THROW ONLY silent when released, SEND + THROW +6.0 dB.
- CPU per stereo instance: ECO 2.2 %, HQ 4.7 % at 48 kHz (HQ 5.2 % at 44.1 kHz, where the modal bank runs at D = 4),
  0.2 % in silence (plate, drive and wet chain sleep).
- Fixes found by the measurements: the 17 kHz alias at DRIVE 100 was -44 dB without the emphasis pair; dry leaked into
  the wet-only tests because MIX/OUTPUT/THROW smoothing started from the defaults (now snapped in prepare); output
  depended on the host block size (plate decimator phase on wake-up, UNMASK detectors paused while the plate slept),
  now bit-identical for 512 vs 37 samples.
- `--audit`: 12/12 pass. Next: AVX2 dispatch for the modal bank (HQ about 1.8 % in the proto), phase 3 UI.

## 2026-12-18 – LAMINA PL-1: phase-1 plate prototype

**Status:** prototype of the plate model only (`shared/dsp/Plate.h`, `tests/lamina_proto.cpp`). No plugin, no UI, no
drive / UNMASK / THROW yet. Waiting for the listening test (gate 1).

- Hybrid plate: modal bank (Kirchhoff bending + tension, simply supported, driver and two pickups weighted by the mode
  shapes) below 1.2 kHz (ECO) or 2.4 kHz (HQ), 8-line FDN above. The modal bank runs at fs / D (D = floor(fs / 4 fTop))
  between Kaiser polyphase filters, four modes per SIMD step.
- STEEL 2 x 1 m: 1473 modes (ECO), 3023 (HQ). T60 at DECAY 2.2 s: 2.2-2.3 s to 1 kHz, 1.9 s at 4 kHz, 1.5 s at 8 kHz.
  Echo density 0.96-1.0 at 50 ms. L/R correlation 0.0.
- Moving the pickups changes the onset colour by 4-7 dB RMS (1/12 octave) at equal overall level.
- CPU at 48 kHz, cloud Xeon 2.3 GHz, SSE2 build: ECO 1.1 %, HQ 3.1 % (3.4 % while pickups move every block).
  AVX2 build: ECO 0.9 %, HQ 1.8 %. Still to do: sleeping when silent, measurement on the Windows build.

## 2026-11-23 – VMC-1: from good numbers to a release gate

**Status:** VMC-1 passes our own 39-point audit and pluginval at strictness 10. It has not yet been tested in real DAWs,
listened to on real material, or compared with hardware. Until that happens it is not "finished".

VMC-1 is the first unit of the **Studio Series**: a variable-mu tube compressor on a photorealistic 3U rack panel.
The goal of this round was simple to state and hard to prove: make it behave like a plugin people would pay for.

### Audit first, features second

Before adding anything, I wrote `vmc1_snapshot --audit`, a pass/fail test of the things hosts and mastering engineers
find out the hard way. It immediately caught problems the earlier measurements had missed:

| Problem | Fix |
|---|---|
| At 44.1 kHz the oversampling filters cut highs, even in bypass (-0.16 dB at 20 kHz) | Half-band filters are now designed per sample rate |
| Bypass and the dry path ran through those filters | Dry is a pure delay of exactly the latency, blended at the host rate, so bypass and MIX 0 null over the whole band |
| One NaN sample froze the meters permanently | Input is sanitised before it reaches any filter state |
| Silence produced a tiny residual (about -250 dBFS) | The triode's rest point now uses the same tanh approximation as the signal path, so silence maps to exactly 0 |
| The VST3 wrapper can call `setCurrentProgram` on the audio thread, where it allocated | Program changes from other threads are deferred to the message thread |
| UI rendering could occupy every CPU core | Render workers are capped at half the cores (max. 6) |
| A stopped splash sound could mute the next one | Trigger clears the fade state |

The lesson: a good THD number says nothing about what happens at 44.1 kHz or after one broken sample.

### Oversampling that follows the host

The model now always runs at about 176-192 kHz: 4x up to 60 kHz, 2x up to 120 kHz, and no oversampling above that.
The filters remain linear phase with a -140 dB stop band and an exact integer latency.

| Host rate | CPU (one core, stereo) | Latency |
|---|---|---|
| 44.1 kHz | 3.65 % | 110 samples |
| 48 kHz | 3.67 % | 67 samples |
| 96 kHz | 3.57 % (was 6.7 %) | 57 samples |

The worst non-harmonic component in the audible band is about -92 dB with high sines driven +20 dB.

### New controls

- **SC HPF:** 12 dB/oct sidechain high-pass, 25-400 Hz, so bass stops pumping the whole mix.
- **MIX:** parallel compression, sample-aligned against the dry path. OUTPUT acts on the wet signal.
- **STEREO:** linked, dual mono or mid/side. The M/S matrix is a rotation, so switching morphs instead of clicking.
- **A/B:** two complete settings, saved with the session.
- **Presets:** 25 factory programs, re-voiced with the new controls. All except INIT are level-matched to within
  +-0.5 dB on the test loop, so louder never pretends to be better.

### Validation

- `vmc1_snapshot --audit`: 39 of 39 checks pass (five sample rates, block-size independence, full-band null, NaN recovery,
  state recall, click tests for every switch, automation storm).
- [pluginval](https://github.com/Tracktion/pluginval) 1.0.4: passes strictness 5 and 10, plus five more strictness 10 runs
  with different seeds on the installed plugin. Its Steinberg validator step was skipped because that tool is not set up.

### New project knowledge

Three skills now live in `.claude/skills/`:

- `dynamics-engineering`: compressor theory, ballistics, tempo-related timing, per-instrument starting points, preset design.
- `plugin-release-qa`: the release gate, real-time and host rules, and how to report results honestly.
- `analog-modeling`: literature map and method, separating sourced facts from estimates.

### Still open

1. Listening tests on real material, level-matched against a reference compressor.
2. Real hosts: Reaper, Ableton Live, Cubase, FL Studio, Studio One, Bitwig.
3. Steinberg's VST3 validator.
4. Calibration: the model is inspired by the classic 436-style circuit but has not been measured against hardware.
5. For a public release: external sidechain input, undo/redo, manual, installer, code signing.
