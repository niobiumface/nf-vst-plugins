# Changelog

All notable changes to the n-f.pro plugins are listed here, newest first. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Entries are grouped by date. Each plugin has its own version in
`release/catalog.json`. The story behind the changes is in [DEVLOG.md](DEVLOG.md).

## 2026-12-18

### Boilin', Double Up, Trunk Rattle and LOFI Maker Pro moved into this repository

The source of four plugins that were built in their own source trees is now public here under the AGPL-3.0:
`plugins/Boilin`, `plugins/DoubleUp`, `plugins/TrunkRattle` and `plugins/LofiMaker` (LOFI Maker Pro, Blank Series).
Their versions are unchanged (Boilin' 1.0.0, Double Up 1.0.0, Trunk Rattle 1.0.0, LOFI Maker Pro 1.0.2); no new
release. Downloads stay in their release repositories.

#### Added
- The four plugins in the root `CMakeLists.txt` and in `release/catalog.json`, plus the `blank` series.
- Their own tests (`BoilinTests`, `DoubleUpTests`, `TrunkRattleTests`) and benchmarks.

#### Changed
- Built with this repository's JUCE 9 instead of a FetchContent copy of JUCE 8; versions come from the catalog,
  plugin codes, parameter IDs and product names stay as published.

### KERF K-808 0.1.0 (Studio Series)

First public version, released 2026-12-18 as an unsigned Windows build on [n-f.pro/tools/kerf](https://n-f.pro/tools/kerf/)
and [niobiumface/kerf-vst](https://github.com/niobiumface/kerf-vst/releases/tag/v0.1.0). A code-signed build follows.

#### Added
- Soft clipper with four circuits (DIODE, TAPE, TUBE, HARD), knee, 808 split band with its own clip, ceiling,
  output, auto gain, mix and delta listening; 4x oversampling with first-order ADAA, double precision.
- 1U photoreal rack faceplate with needle meter (dB cut / output) and LED clip chain, 16 factory programs, user presets, A/B.
- `shared/dsp/Clipper.h`, `tests/kerf_snapshot.cpp`, clipper tests in `tests/dsp_test.cpp`.
- `sui::MeterBezel::hoodScale` for smaller meters.
- Clipper curve at 8x the host rate (extra half-band stage) and a host-rate ceiling limiter after the downsampling:
  the sample peak holds the ceiling, alias floor <= -90 dB at 6 dB into the ceiling for every circuit.

#### Fixed
- Every parameter is synced from the state tree after a preset or session is restored (pluginval strictness 10,
  state restoration).

#### Known limits
- HARD circuit at +20 dB drive: alias floor -84.2 dB, below the -90 dB bar of the Studio Series.

## 2026-11-23

### Release system

#### Added
- Individual plugin versions, series and launcher metadata in `release/catalog.json`.
- Release tool and GitHub Actions workflow: reproducible plugin packages and an Ed25519-signed update manifest.
- Launcher design and roadmap in `docs/launcher-plan.md`.

### VMC-1

#### Added
- **SC HPF:** 12 dB/oct sidechain high-pass, 25-400 Hz.
- **MIX:** parallel compression, sample-aligned with the dry signal. OUTPUT acts on the compressed path.
- **STEREO:** linked, dual mono and mid/side, with click-free switching.
- **A/B compare:** two complete settings, saved with the session. "Copy A to B" / "Copy B to A" in the program menu.
- Three factory programs: MASTER M/S GLUE, STEREO DUAL LEVEL, PARALLEL DRUMS (25 in total).
- Host reset handling through `AudioProcessor::reset()` and a reported 50 ms tail.

#### Changed
- Oversampling follows the host rate: 4x up to 60 kHz, 2x up to 120 kHz, none above. CPU at 96 kHz drops from 6.7 % to 3.6 %
  of one core.
- Oversampling filters are designed per sample rate. **Latency is now 110 samples at 44.1 kHz, 67 at 48 kHz, 57 at 96 kHz
  and 0 at 176.4 kHz and above** (constant at each rate and reported to the host).
- Bypass and the dry path are a pure delay, blended at the host rate.
- Each channel has its own detector.
- Factory programs use the new controls and are level-matched to within +-0.5 dB on the test loop (except INIT).
- The right-hand model plate and the big knobs moved to make room for a second control row.

#### Fixed
- High-frequency loss at 44.1 kHz, also in bypass (-0.16 dB at 20 kHz).
- A single NaN or infinite input sample could freeze the VU meter permanently.
- Silence produced a tiny non-zero output.
- A host program change on the audio thread could allocate memory.
- UI rendering could occupy all CPU cores; it now uses at most half of them (maximum 6).
- A stopped splash sound could mute the next splash.

#### Verified
- `vmc1_snapshot --audit`: 39 of 39 checks pass.
- pluginval 1.0.4: passes strictness 5 and 10, including five extra strictness 10 runs with different seeds.
- **Not yet tested:** real DAWs, listening tests, Steinberg's VST3 validator.

### Project
- Added `DEVLOG.md` and `CHANGELOG.md`.
- Added the skills `dynamics-engineering`, `plugin-release-qa` and `analog-modeling`.

## 2026-11-19

### Added
- **Studio Series:** a new line of effects with photorealistic 19" rack panels (`shared/studioui`), its own splash and sound.
- **VMC-1:** variable-mu tube compressor with 6BC8, 6CG7 and 6AL5 stages, input and output transformers, 200/600 ohm output,
  large VU meter, BAL trim, factory and user presets, program display.
- **Lich:** wavetable synth with resynthesis, spectral processing, warps, mod matrix, WAV import/export and 40 factory presets.
- Hydra snapshot tool: `--scenes`.

## 2026-11-18

### Added
- **Hydra:** virtual-analog poly synth with three oscillators ("heads"), two stereo filters and 150 factory presets.
- **Omen:** transition FX generator with risers, downlifters, impacts, reverse swells, sirens, Shepard risers and drag-to-DAW export.

## 2026-11-17

### Added
- **Obelisk:** drone generator with 12 voice slots and 8 sound layers.
- **Organum:** bone organ with drawbars, pipe and wheel modes, rotor, pedal section.

### Changed
- Organum: richer engine, playable keyboard, user presets, more detailed scene.

## 2026-11-14

### Added
- **Rot:** bitcrusher / decimator with a decaying-skull UI.
- **Moth:** chorus, flanger and phaser with moths circling a lantern.
- Reusable n-f.pro splash screen and sound.
- Snapshot tools: `--anim` and `--stages` for Pyre, Rot and Seance.

## 2026-11-13

### Added
- **Iron S:** de-esser and click / lip-smack remover with a steam-iron UI.
- **Pyre:** tube, tape, fuzz and wavefolder saturator with 4x oversampling.
- **Seance:** tape delay with tempo sync, wow/flutter and a talking-board UI.

## 2026-11-10

### Added
- A/B demo renderers that run the real CUtTA and Sub processors on test signals.

### Changed
- The repository is licensed under AGPLv3.

## 2026-11-09

### Added
- Snapshot tools: `--web` export of native frames and darkness stages.

## 2026-11-08

### Added
- **CUtTA:** noise gate and lookahead brickwall limiter.
- **Sub:** stacked lowpass filter with a demon-nun UI.
- Shared pixel UI and DSP libraries.
