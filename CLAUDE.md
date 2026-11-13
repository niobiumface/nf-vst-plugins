# VST plugin workspace

Audio plugins (VST3 + Standalone) built with **JUCE 9 + CMake + MSVC (VS 2022)** on Windows.
All plugins share one look: **dark, modern pixel art with animations**.

## Skills (in `.claude/skills/`) — load the matching one before working
- `juce-plugin-dev` – repo layout, build commands, adding plugins, real-time rules.
- `audio-dsp` – gate / limiter / envelope recipes in `shared/dsp`.
- `pixel-ui` – the `shared/pixelui` framework, palette and animation rules.

## Quick build
```bash
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

## Setup on a fresh machine
JUCE is not committed: `git clone --depth 1 https://github.com/juce-framework/JUCE.git libs/JUCE`

## Plugins
- **CUtTA** (`plugins/CUtTA`) – noise gate + lookahead brickwall limiter. Logo: the first "t" is an inverted cross. Accent: blood red.
- **Sub** (`plugins/Sub`) – stacked lowpass (1–4 layers × 12 dB/oct, reso, drive, mix). UI: a demon nun that sinks from standing to kneeling with head bowed the darker the filter setting; face/eyes/horns darken too. Accent: sulphur violet (`subpal`).
- **Iron S** (`plugins/IronS`, target `IronS`, product name "Iron S") – de-esser + click/lip-smack remover (`shared/dsp/DeEsser.h`). UI: a steam iron on an ironing board. Wrinkle height = detector level, the height of the iron's sole = threshold (drag the iron); what sticks out is pressed flat and steams, a ghost shows what was removed. Spectrum with FIND S (learns the sibilance frequency). Accent: hot-metal orange (`ironpal`).
- **Pyre** (`plugins/Pyre`) – saturator (`shared/dsp/Saturator.h`: tube/tape/fuzz/fold, bias, tilt tone, mix, auto gain), 4× oversampled. UI: a pyre of logs around a stake with a skull; flame height = level into the shaper (drag the fire = drive), bias = wind, tone = flame colour, mode = how it burns. Live transfer curve + harmonics view. Accent: flame gold (`pyrepal`).
- **Séance** (`plugins/Seance`, product name "Seance") – tape delay (`shared/dsp/TapeDelay.h`: time 1–2000 ms or host-synced note values, feedback 0–110 % with tape saturation in the loop, wow/flutter, low/high cut in the feedback path, ping-pong). UI: a talking board between two candles; every repeat (onset on the wet signal) makes the planchette jump to the next letter of a word and leaves a fading ghost; feedback = how long ghosts linger, high/low cut = how crisp/hollow they are, wow = the hand trembles, ping-pong = which candle flares, wet level = ectoplasm fog, >100 % feedback = the board shakes. Drag the board: x = time, y = feedback. Accent: ectoplasm (`seancepal`).

- **Rot** (`plugins/Rot`, plugin code `Rotc`) – bitcrusher / decimator (`shared/dsp/Bitcrusher.h`: continuous 1–16 bits, linear or mu-law quantiser, sample & hold rate 200 Hz–48 kHz/off with jitter, drive, tone lowpass, mix). UI: a pixel skull resampled exactly like the audio – block height = bit depth, block width = rate, bone shades = quantiser levels, jitter tears rows sideways, mix dithers the intact skull back in; the crusher's error (GRIT) makes pieces crumble onto the floor, jaw = input, eyes = output. Drag the skull: x = rate, y = bits. Scope shows the staircase. "BY N-F.PRO" footer. Accent: grave-mould green (`rotpal`).

- **Moth** (`plugins/Moth`, plugin code `Mthx`) – chorus / flanger / phaser (`shared/dsp/ModFx.h`: modes CHORUS, FLANGE, PHASE, 1–6 voices, rate 0.02–10 Hz, depth, feedback ±95 % with soft saturation, stereo spread, mix). Every voice has its own LFO; chorus = detuned taps 7–23 ms panned by spread, flange = taps 0.3–6 ms in an even formation, phase = 2 allpass stages per voice in a close chain. UI: moths circle a lantern hanging from a dead branch – each moth is a voice, its angle is the DSP's LFO phase, rate = flight speed, depth = orbit radius, spread = how far the orbits open/tilt; high feedback pulls them into a spiral, above ~55 % they dive into the flame, burn up (sparks, ash falls) and return from the dark. FLANGE = jet trails, PHASE = rings of light at the allpass frequencies. Live response plot (H = (1−mix) + mix·W/(1−fb·W)). Drag the lantern: x = rate, y = depth (it swings). "BY N-F.PRO" footer. Accent: pale lantern cyan (`mothpal`).

## n-f.pro splash (`shared/brand/`, use it in every new plugin)
- `NfSplash.h` – `nf::Splash`, a `px::ModalLayer`: "n-" stands, an inverted cross falls and sticks in the ground, its top snaps over into the "f", ".pro" glitches in, zoom + dither fade into the editor. Click skips.
- `NfSplashSound.h` – `nf::SplashSound`, synthesised in `prepareToPlay`, mixed on top of the output by `mixInto()`; muted while the host plays/records or renders offline.
- `NfTimeline.h` – shared timing of picture and sound.
- Wiring (see `plugins/Rot`): processor owns `nf::SplashSound splashSound; bool splashPending = true;`, calls `splashSound.prepare(sr)` and `splashSound.mixInto(...)` at the end of `processBlock`; the editor owns `nf::Splash`, calls `setModalLayer(&splash)` and, if `splashPending`, `splash.start()` + `splashSound.trigger()` (once per instance); `onSkip` / destructor call `splashSound.stop()`.

## Conventions
- UI text and comments in English; talk to the user in German.
- Never rename parameter IDs or plugin codes once released.
