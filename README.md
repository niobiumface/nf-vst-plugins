# n-f.pro VST plugins

Free audio plugins (VST3 + Standalone, Windows x64) built with **JUCE + CMake + MSVC**, in three series:

- **Dark Series** – instruments and effects in one look: dark, modern pixel art with animations (`shared/pixelui`).
- **Studio Series** – mastering-grade effects as photoreal 19" rack units (`shared/studioui`), double-precision DSP,
  low aliasing and lean CPU.
- **Blank Series** – plain panels without a scene, just the controls.

More info and direct downloads: <https://n-f.pro/tools/vst/>

### Dark Series – effects

| Plugin | What it does | Page |
| --- | --- | --- |
| **CUtTA** | Noise gate + lookahead brickwall limiter, 12 factory presets | <https://n-f.pro/tools/cutta/> |
| **Sub** | Stacked lowpass (1–4 layers × 12 dB/oct), resonance, drive, mix; a demon nun kneels deeper the darker the filter | <https://n-f.pro/tools/sub/> |
| **Iron S** | De-esser with click / lip-smack removal, real-time spectrum and 12 factory presets; a steam iron presses the wrinkles (sibilants) out of the cloth | <https://n-f.pro/tools/iron-s/> |
| **Pyre** | Saturator (tube, tape, fuzz, wavefolder) with 4× oversampling, bias, tone, mix, auto gain and 12 factory presets; a pyre burns higher the harder you drive | <https://n-f.pro/tools/pyre/> |
| **Séance** | Tape delay with tempo sync, feedback up to 110 %, wow/flutter, filters in the feedback path, ping-pong and 12 factory presets; a planchette jumps across a talking board on every repeat | <https://n-f.pro/tools/seance/> |
| **Rot** | Bitcrusher and decimator (1–16 bits, linear or mu-law, sample & hold with jitter), 11 factory presets; a pixel skull is crushed exactly like the audio | <https://n-f.pro/tools/rot/> |
| **Moth** | Chorus, flanger and phaser with 1–6 voices, 12 factory presets; every moth circling the lantern is one voice | <https://n-f.pro/tools/moth/> |

### Dark Series – instruments

| Plugin | What it does | Page |
| --- | --- | --- |
| **Obelisk** | Evolving drone generator with 8 layers, chords, motion LFO, chaos and reverb, 16 factory presets; every layer is a glowing crack in a monolith | <https://n-f.pro/tools/obelisk/> |
| **Organum** | Bone organ: 9 drawbars, pipe / tonewheel / reed voicings, historic temperaments, pedal, rotor, 21 factory presets | <https://n-f.pro/tools/organum/> |
| **Omen** | Transition FX generator: risers, downlifters, impacts, reverse swells, sirens and Shepard risers, locked to the host grid, drag-to-DAW WAV export, 18 factory presets; a coffin lid rises with the riser and slams shut on the impact | <https://n-f.pro/tools/omen/> |
| **Hydra** | Three-oscillator virtual-analog poly synth with sync / ring / FM, unison, two filters, 150 factory presets; a three-headed serpent in a cave | <https://n-f.pro/tools/hydra/> |
| **Lich** | Spectral wavetable synth with resynthesis, wavetable editor and WAV import / export, 40 factory presets; a lich reads the table from a spellbook | <https://n-f.pro/tools/lich/> |

### Studio Series

| Plugin | What it does | Page |
| --- | --- | --- |
| **VMC-1** | Variable-mu tube compressor (3U), sidechain HPF, mix, linked / dual mono / mid-side, A/B, 25 factory programs | <https://n-f.pro/tools/vmc1/> |
| **KERF K-808** | Soft clipper (1U) with four circuits, an 808 split band with its own clip, ceiling, auto gain and delta listening, 16 factory programs | <https://n-f.pro/tools/kerf/> |

### Dark Series – with their own UI code

Boilin', Double Up and Trunk Rattle were built in their own source trees on JUCE 8 and now live here
(`plugins/Boilin`, `plugins/DoubleUp`, `plugins/TrunkRattle`). They keep their own pixel UI code instead of `shared/pixelui`,
their plugin codes and their static MSVC runtime. Downloads, checksums and every version stay in their release repositories.

| Plugin | What it does | Releases | Page |
| --- | --- | --- | --- |
| **Boilin'** | Saturation, glue compression and loudness in one HEAT knob, COLOR picks the flame, 10 factory presets; a pot of water on a gas stove | [Boilin](https://github.com/niobiumface/Boilin) | <https://n-f.pro/tools/boilin/> |
| **Double Up** | Zero-latency vocal doubler and stack for rap and R&B: 1/2/4 voices, transient tightening, octave layer, de-essed AIR, 12 factory presets; a graffiti vocal booth | [double-up-vst](https://github.com/niobiumface/double-up-vst) | <https://n-f.pro/tools/double-up/> |
| **Trunk Rattle** | Monophonic 808 synth (instrument) with PUNCH pitch drop, SUB octave, oversampled DRIVE and GLIDE, 12 factory presets; a lowrider trunk | [trunk-rattle-vst](https://github.com/niobiumface/trunk-rattle-vst) | <https://n-f.pro/tools/trunk-rattle/> |

### Blank Series

| Plugin | What it does | Releases | Page |
| --- | --- | --- | --- |
| **LOFI Maker Pro** | The first n-f.pro plugin: bitcrusher, sample-rate reducer, tape saturation with wow and flutter, and vinyl noise on a plain panel (`plugins/LofiMaker`) | [lofi-maker-pro-vst](https://github.com/niobiumface/lofi-maker-pro-vst) | <https://n-f.pro/tools/lofi-maker-pro/> |

### Other n-f.pro plugins

Abyss is built in its own repository, source included: [abyss-vst](https://github.com/niobiumface/abyss-vst) ·
<https://n-f.pro/tools/abyss/>. Screenshot: [Abyss](#abyss) below.
Every plugin and every version is collected in [nf-vst-downloads](https://github.com/niobiumface/nf-vst-downloads).

Versions per plugin are in [`release/catalog.json`](release/catalog.json), changes in [CHANGELOG.md](CHANGELOG.md),
the story behind them in [DEVLOG.md](DEVLOG.md).

## CUtTA

<img src="docs/screenshots/cutta.png" alt="CUtTA plugin window" width="720">

Gate and limiter in one strip, for drums, guitars, vocals and podcasts.

- **Gate:** threshold (−80…0 dB), range (−80…0 dB), attack (0.05–50 ms), hold (0–500 ms), release (5–2000 ms)
- **Limiter:** drive (0–24 dB), ceiling (−12…0 dBFS), release (1–500 ms), stereo-linked, 1.5 ms lookahead
- Latency stays constant, also when the limiter is switched off
- Presets: INIT, KICK TIGHT, SNARE CLEAN, TOMS, GUITAR CHUG, BASS DI, VOCAL CLEANUP, PODCAST, SOFT EXPANDER, GATED VERB, BRICKWALL, CRUSHER

## Sub

<img src="docs/screenshots/sub.png" alt="Sub plugin window" width="720">

Up to four cascaded zero-delay-feedback state-variable lowpass layers (12–48 dB/oct).

- **Cutoff** 20 Hz–20 kHz, **Resonance** 0–100 %, **Layers** 1–4, **Drive** 0–24 dB, **Mix** 0–100 %, **Output** −24…+12 dB
- The UI is a demon nun: the darker the filter, the further she sinks from standing to kneeling, head bowed

## Iron S

<img src="docs/screenshots/irons.png" alt="Iron S plugin window" width="720">

De-esser for vocals, podcasts and anything harsh, with a second stage for lip smacks and clicks.

- **Threshold** (−60…0 dB) – or simply drag the iron: the height of its sole above the board *is* the threshold
- **Range** 0–24 dB (maximum reduction), **Frequency** 2–16 kHz, **Width** 0.3–3 oct, **Speed** (release) 5–300 ms
- **Mode** relative (level-independent, follows the voice at any input gain) or absolute
- **Detect** band or highpass, **Cut** wideband or split (dynamic high shelf – bit-transparent while nothing is reduced)
- **Smack** 0–100 %: transient detector that ducks short clicks and lip smacks above 1.5 kHz
- **Lookahead** 0–5 ms at a constant 5 ms latency, **Stereo link** 0–100 %, **Output** ±12 dB, bypass with latency compensation
- **Listen**: output, detector sidechain, or delta (only what is removed)
- **Displays**: spectrum of input and output with the removed part highlighted, detector band and filter curve (drag: frequency / width), IN / GR / SMK / OUT meters with peak hold, the cloth as level and reduction history
- **FIND S** listens to the playing audio for three seconds and sets the frequency to the sibilance peak
- Presets: INIT, FEMALE VOX, MALE VOX, BRIGHT POP VOX, PODCAST, SMACK KILLER, WHISPER, HEAVY LISP, GENTLE WIDE, CYMBAL TAME, GUITAR FIZZ, MASTER DE-HARSH

## Pyre

<img src="docs/screenshots/pyre.png" alt="Pyre plugin window" width="720">

Waveshaping saturator, 4× oversampled (linear-phase FIR, constant integer latency).

- **Drive** 0–36 dB – or drag the fire up and down; the flame height *is* the level hitting the curve
- **Mode** TUBE (asymmetric tanh), TAPE (soft cubic), FUZZ (nearly hard clip), FOLD (sine wavefolder), crossfaded on switch
- **Bias** ±100 % (asymmetry → even harmonics; the wind in the scene), **Tone** ±100 % (tilt around 700 Hz)
- **Mix** 0–100 % (dry and wet share the oversampling filters, so parallel saturation has no comb effects), **Output** −24…+12 dB
- **Auto gain** keeps the level of a −12 dBFS sine constant at any drive / mode / bias; bypass with latency compensation
- **Displays**: live transfer curve (the part your signal uses is lit), harmonics 2–10 of the current curve at the current input level, IN / HEAT / OUT meters (HEAT = dB into the curve, 0 = knee)
- Presets: INIT, EMBERS, WARM TUBE, TAPE GLUE, HOT TAPE, PARALLEL HEAT, DRUM CRUSH, BASS BURN, FUZZ BOX, SPUTTER, FOLDBACK, WITCH HOWL

## Séance

<img src="docs/screenshots/seance.png" alt="Séance plugin window" width="720">

Tape delay: every repeat goes through the record head again – darker, thinner and a little more saturated each time.

- **Time** 1–2000 ms, or **Sync** to the host tempo (1/64 … 1/1 incl. dotted and triplets, up to 4 s); time changes glide like a tape motor (pitch bends, no clicks)
- **Feedback** 0–110 % with tape saturation in the loop: above 100 % it swells into self-oscillation instead of blowing up
- **Wow/Flutter** 0–100 % (slow wow with random drift + fast flutter)
- **Low cut** 20 Hz–2 kHz and **High cut** 1–20 kHz (12 dB/oct each) in the feedback path, so they act on every repeat
- **Ping-pong** (input summed into the left line, the repeats bounce between the sides), **Mix** 0–100 % (dry stays at full level up to 50 %), bypass lets the tails die out unheard
- **Display**: drag the board (left/right = time, up/down = feedback). Each repeat makes the planchette jump to the next letter and leaves a fading ghost; the candles flare on the side the echo comes from; the REPEATS view shows the level of every repeat
- Presets: INIT, SLAPBACK, DOTTED EIGHTHS, WHISPERING WALLS, PING PONG GHOSTS, DUB SPIRITS, WARPED TAPE, CELLAR ECHO, THIN AIR, LONG GOODBYE, VOICES, POSSESSED

## Rot

<img src="docs/screenshots/rot.png" alt="Rot plugin window" width="720">

Bitcrusher / decimator. No oversampling and no lookahead: 0 samples latency, the aliasing of the sample & hold is part of the sound.

- **Bits** 1–16 (continuous), **Quant** linear or mu-law, **Drive**
- **Rate** (sample & hold) 200 Hz–48 kHz or off, **Jitter**, **Tone** lowpass, **Mix**, **Output**
- **Display**: a pixel skull resampled like the audio (block height = bit depth, block width = rate, jitter tears rows sideways); drag it: left/right = rate, up/down = bits. Scope shows the staircase
- Presets: INIT, FRESH CORPSE, ROTTING, TELEPHONE GHOST, GAME OVER, DUST, BONE DUST, GRAVE NOISE, ONE BIT SOUL, PARALLEL ROT, MU DECAY

## Moth

<img src="docs/screenshots/moth.png" alt="Moth plugin window" width="720">

Chorus, flanger and phaser in one unit. Every voice has its own LFO; the dry signal passes with 0 samples latency.

- **Mode** CHORUS / FLANGE / PHASE, **Moths** (voices) 1–6, **Rate** 0.02–10 Hz, **Depth**, **Spread** (stereo)
- **Feedback** ±95 % with soft saturation, **Mix**, **Output**
- **Display**: each moth circling the lantern is one voice, its angle is the LFO phase; high feedback pulls them into the flame. Live response plot. Drag the lantern: left/right = rate, up/down = depth
- Presets: INIT, LANTERN GLOW, MOTH SWARM, WING BEAT, DUSTY WINGS, JET ASH, SINGED, INTO THE FLAME, DUSK PHASE, NIGHT CYCLE, CANDLE FLICKER, DEATHS HEAD

## Obelisk

<img src="docs/screenshots/obelisk.png" alt="Obelisk plugin window" width="720">

Drone generator – an instrument: up to 12 voices, 16 chord types.

- **Modes** DRONE (always sounding, MIDI retunes with glide), PLAY (every key plays the chord), LATCH (chord held until the next one)
- **8 layers**: CORE, SUB, FIFTH, SWARM (wandering partials), WIND, CHOIR (formant vowels), BELLS (modal resonators), SHIMMER
- **Filter** LP12 / LP24 / BP / HP / NOTCH with resonance, drive, envelope and key tracking
- **Motion** LFO (sine … chaos, free or host-synced) to cutoff, pan, level and pitch; **Orbit** moves every layer through the stereo field
- **Unrest** (Lorenz chaos), **Surge** (breathing and swells), **Depth** (darkness, sub, reverb length), **Space** (FDN reverb)
- **Display**: a monolith on a plain, every layer a glowing crack, every voice a standing stone, the sky glow is the filter; drag the stone: left/right = unrest, up/down = depth
- 16 factory presets

## Organum

<img src="docs/screenshots/organum.png" alt="Organum plugin window" width="720">

Bone organ – an instrument.

- **9 drawbars** (16' … 1'), voicings CATHEDRAL (pipes with chiff and breath), WHEEL (tonewheels with key click and leakage), REGAL (reeds)
- Temperaments EQUAL, WERCKMEISTER III, MEANTONE, PYTHAGOREAN; celeste, wind sag, tremulant, percussion, scanner vibrato V1–V3 / C1–C3
- **Pedal** bourdon 16' / 32' (lowest key or split), **Swell** (also CC11), **Drive**, **Tone**, **Rotor** (horn + drum, Doppler, motor inertia, CC1 = fast), **Nave** reverb
- User presets (`Documents\n-f.pro\Organum Presets`)
- **Display**: 25 bone pipes glow and blow dust while they sound, bone drawbar levers, a rose window is the rotor (click = slow / fast), playable keyboard
- 21 factory presets

## Omen

<img src="docs/screenshots/omen.png" alt="Omen plugin window" width="720">

Transition FX generator for drops and transitions – an instrument: put it on its own track.

- **FX** RISER (supersaw + sub, the stereo image opens as it rises), DOWNLIFTER, IMPACT, REVERSE (swell / reverse cymbal), SIREN, SHEPARD (endless rise); **Length** 1/4 … 16 bars, always from the host tempo
- **Loop** MIDI = every note fires an event (note = transposition, velocity = level, pitch bend ±2 st, mod wheel adds motion; clicking the coffin or FIRE works too);
  4 / 8 / 16 / 32 bars = locked to the host transport: build-ups *end* on every N-bar boundary, the rest start on it. Follows loops and jumps (starts mid-event); the display and the sky count down to the drop
- **Gap** off / 1/16 / 1/8 / 1/4 / 1/2: the build-up stops early, the reverb is choked – a real moment of silence – and the slam still lands exactly on the drop
- **Pitch**, **Range** (sweep in semitones), **Curve** (log … lin … exp), **Noise** (noise / tone balance), **Reso**, **Motion** (rhythmic gate that accelerates into the drop; siren: LFO depth), **Rate** (1/1 … 1/32), **Grit** (anti-aliased saturation), **Width**, **Space** + **Decay** (reverb), **Low / High Cut**, **Slam** (impact at the end of a build-up, at the start of a downlifter), **Output**
- **ROLL** randomises the sound in musical ranges for the chosen FX type; **DRAG** renders the event (with slam and tail, trimmed, 24-bit WAV at the current tempo) and lets you drag it straight onto a DAW track – a click saves it to `Documents\n-f.pro\Omen Renders` and shows it
- User presets (`SAVE PRESET...` in the preset menu, `Documents\n-f.pro\Omen Presets`)
- **Display**: the lid opens with the sweep, the light inside is the level, every impact slams it shut (dust, shake, lightning), rain sets in when it gets loud; click the coffin to fire, drag it (left/right = curve, up/down = range)
- Presets: INIT RISER, OPEN THE LID, WHITE NOISE ASCENT, BUILD TO DROP, FALLING ANGEL, DESCENT, COFFIN SLAM, THUNDER, SUB BOOM, GATED GRAVE, REVERSE CYMBAL, SUCKED INTO DARK, AIR RAID, OMEN SIREN, ENDLESS STAIRS, PANIC ROOM, SILENCE BEFORE, TELEPHONE OMEN

## Hydra

<img src="docs/screenshots/hydra.png" alt="Hydra plugin window" width="720">

Virtual-analog poly synth – an instrument: 8 voices, poly / mono / legato with glide.

- **3 heads** (oscillators): continuous morph sine → triangle → saw → rectangle → pulse, PWM, hard sync, ring and through-zero FM from the previous head, unison 1–16 with detune, spread and blend, **Drift** and **Character** (per-head analog tolerances); **Sever** mutes a head, **Regrow** rolls a new one
- Sub oscillator, noise (white / pink / brown / crackle), feedback path
- **Two filters**: ladder 12 / 24, SVF LP / BP / HP / notch / peak, comb and formant; serial, parallel or split
- Envelopes, LFO, velocity and key tracking, audio-rate filter FM; lookahead safety limiter (1.5 ms, reported to the host)
- 150 factory presets in six banks, user presets (`Documents\n-f.pro\Hydra Presets`)
- **Display**: a three-headed serpent – head shape = waveform, jaw = level, FM bites, severed heads fall; the light cone from the cave mouth is the filter

## Lich

<img src="docs/screenshots/lich.png" alt="Lich plugin window" width="720">

Spectral wavetable synth with resynthesis – an instrument.

- Tables up to 256 frames, 13 factory tables; frame interpolation linear or **spectral** (no cancellation between frames)
- **Spectral section**: formant shift, comb, tilt, blur; **Soul Drain** (temporal smear), **Freeze**, **Scatter**
- 2 warps per oscillator: bend, sync, fold, formant, mirror, quantize, PWM, FM
- Unison 1–8, sub, noise, 2 filters, 3 envelopes, 2 LFOs, 4-slot mod matrix; voices run 2× oversampled
- **Import** any WAV: wavetables are read directly, anything else is resynthesised; **Export** as WAV with `clm ` chunk; draw frames and harmonics in the EDIT page
- 40 factory presets, user presets and tables (`Documents\n-f.pro\Lich Presets`, `Lich Wavetables`)
- **Display**: a lich floats above a spellbook – page = frame, runes show the warps; drop a file on the book to resynthesise it

## VMC-1

<img src="docs/screenshots/vmc1.webp" alt="VMC-1 plugin window" width="960">

Variable-mu tube compressor, the first Studio Series unit: a photoreal 3U faceplate with a backlit VU meter.

- Modelled chain: input transformer → 6BC8 remote-cutoff push-pull stage → 6CG7 output stage → output transformer (200 / 600 Ω load); feedback sidechain with a 6AL5 rectifier
- **Input**, **Attack**, **Recovery**, **Output**, **Impedance**, **Balance** trim
- **SC HPF** 25–400 Hz, **Mix** (parallel compression, sample-aligned), **Stereo** linked / dual mono / mid-side
- **A/B** compare, 25 level-matched factory programs, user presets (`Documents\n-f.pro\VMC-1 Presets`)
- Oversampling follows the host rate (4× up to 60 kHz); latency 67 samples at 48 kHz, reported to the host
- Measured: soft knee from about −20 dBFS, ratio ~2:1 rising to ~4:1, THD 0.1–0.4 %, alias floor −92 dB at +20 dB drive, bypass and MIX 0 null over the whole band

## KERF K-808

<img src="docs/screenshots/kerf.webp" alt="KERF K-808 plugin window" width="960">

Soft clipper, the second Studio Series unit: a photoreal 1U faceplate with needle meter and LED clip chain.

- **Drive** −12…+24 dB, **Circuit** DIODE / TAPE / TUBE / HARD, **Knee** 0–100 %
- **808 split** 40–200 Hz: the low band gets its own clip with **Low drive**; the bands sum back sample-exactly
- **Ceiling** −12…0 dBFS (a lookahead limiter after the downsampling holds the sample peak), **Output** ±12 dB, **Auto gain**, **Mix**, **Delta** (hear only what is clipped)
- Clip curve at 8× the host rate with ADAA; latency 97 samples at 48 kHz, constant and reported to the host
- Measured: alias floor ≤ −90 dB at 6 dB into the ceiling for every circuit, CPU about 4 % of one core at 48 kHz stereo
- A/B, user presets (`Documents\n-f.pro\KERF K-808 Presets`)
- Presets: INIT, 808 LOUD, 808 TUBE GROWL, 808 SPLIT CLEAN, DRILL SLIDE CLIP, KICK SNAP, SNARE CRACK, DRUM BUS +4, HATS TAME, MIX BUS 2 DB, MASTER TRANSPARENT, MASTER LOUD, STREAMING SAFE, TAPE CRUNCH, PARALLEL SMASH, DELTA CHECK

## Boilin'

<img src="docs/screenshots/boilin.png" alt="Boilin' plugin window, HEAT at 100 %" width="720">

One-knob loudness: HEAT drives an asymmetric waveshaper, a glue compressor and makeup gain at once, COLOR tilts the tone
and blends even and odd harmonics. Source `plugins/Boilin` (own pixel UI, 11 HEAT stages × 3 frames, 3 skins), tests
`BoilinTests`, benchmark `BoilinBench`. Releases: [Boilin](https://github.com/niobiumface/Boilin) ·
<https://n-f.pro/tools/boilin/>

## Double Up

<img src="docs/screenshots/doubleup.png" alt="Double Up plugin window" width="720">

Zero-latency vocal doubler: up to four voices with fractional delays, micro-pitch and humanize LFOs, syllable-tracking
TIGHT, AIR de-esser + shelf, OCT layer, RAP / RNB voicing; click the booth for the built-in test phrase. Source
`plugins/DoubleUp`, tests `DoubleUpTests`, benchmark `DoubleUpBench`. Releases:
[double-up-vst](https://github.com/niobiumface/double-up-vst) · <https://n-f.pro/tools/double-up/>

## Trunk Rattle

<img src="docs/screenshots/trunkrattle.png" alt="Trunk Rattle plugin window" width="720">

Monophonic 808 instrument: bridged-T oscillator, SUB octave, PUNCH pitch drop, DECAY, legato GLIDE, WARMTH, oversampled
DRIVE, TONE filter, COMPRESS and a safety limiter; click the woofers to trigger C1. Source `plugins/TrunkRattle`, tests
`TrunkRattleTests`, benchmark `TrunkRattleBench`. Releases:
[trunk-rattle-vst](https://github.com/niobiumface/trunk-rattle-vst) · <https://n-f.pro/tools/trunk-rattle/>

## LOFI Maker Pro

<img src="docs/screenshots/lofimakerpro.webp" alt="LOFI Maker Pro plugin window" width="720">

Bitcrusher, sample-rate reducer, filters, tape wobble and vinyl noise on a plain panel. Source `plugins/LofiMaker`
(target and binary name `LofiMaker`, vendor name `LofiStudio` as in every published version). Releases:
[lofi-maker-pro-vst](https://github.com/niobiumface/lofi-maker-pro-vst) · <https://n-f.pro/tools/lofi-maker-pro/>

## Abyss

<img src="docs/screenshots/abyss.png" alt="Abyss plugin window" width="720">

Built in its own repository, source included: [abyss-vst](https://github.com/niobiumface/abyss-vst) ·
<https://n-f.pro/tools/abyss/>

## n-f.pro Launcher (in development)

`apps/Launcher` is a free desktop app that will install and update every plugin: no backend, no account, no telemetry.
Right now it is a UI prototype with demo data. Plan and status: [docs/launcher-plan.md](docs/launcher-plan.md).

## Build

Needs Visual Studio 2022 (MSVC) and CMake ≥ 3.22. JUCE is not committed:

```bash
git clone --depth 1 https://github.com/juce-framework/JUCE.git libs/JUCE
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Artefacts: `build/plugins/<Name>/<Name>_artefacts/Release/{VST3,Standalone}/`.
The release workflow pins the JUCE commit it builds with (`JUCE_COMMIT` in `.github/workflows/release.yml`).

## Install

Copy `<Name>.vst3` to `C:\Program Files\Common Files\VST3\` and rescan plugins in your DAW.
Plugins that call `nf_deploy_vst3()` in their CMakeLists (Omen, Hydra, Lich, VMC-1, KERF K-808) are copied there and to `%LOCALAPPDATA%\Programs\Common\VST3\` after every build (`-DPLUGINS_DEPLOY_VST3=OFF` turns it off; a folder that cannot be written only warns).

## Layout

```
plugins/CUtTA     gate + limiter
plugins/Sub       stacked lowpass
plugins/IronS     de-esser + smack remover
plugins/Pyre      saturator
plugins/Seance    tape delay
plugins/Rot       bitcrusher / decimator
plugins/Moth      chorus / flanger / phaser
plugins/Obelisk   drone generator (instrument)
plugins/Organum   organ (instrument)
plugins/Omen      transition FX generator (instrument)
plugins/Hydra     virtual-analog synth (instrument)
plugins/Lich      wavetable synth (instrument)
plugins/Boilin    saturator / glue / loudness (own pixel UI)
plugins/DoubleUp  vocal doubler (own pixel UI)
plugins/TrunkRattle  808 synth (instrument, own pixel UI)
plugins/LofiMaker Blank Series: LOFI Maker Pro
plugins/VMC1      Studio Series: variable-mu compressor
plugins/Kerf      Studio Series: soft clipper
apps/Launcher     n-f.pro Launcher (UI prototype)
shared/dsp        header-only DSP (NoiseGate, LookaheadLimiter, Saturator, TapeDelay, Bitcrusher, ModFx, Drone, Organ,
                  Omen, Hydra, Lich*, VariMu, Clipper, Oversampler, ...)
shared/pixelui    header-only pixel-art UI framework (Dark Series)
shared/studioui   photoreal rack UI framework (Studio Series)
shared/brand      n-f.pro splash screens and sounds
tests/            DSP unit test (dsp_test) and per-plugin snapshot / render tools
release/          catalog.json (versions, series, launcher metadata) and the release guide
tools/release     release tool (packages + signed update manifest)
docs/             launcher plan, plugin screenshots (docs/screenshots)
```

## Releases

Every plugin has its own version in `release/catalog.json`. Pushing a `release-*` tag runs
`.github/workflows/release.yml`: it builds every plugin whose version is newer than the published manifest, runs the DSP
tests and publishes the zips with an Ed25519-signed update manifest. Details: [release/README.md](release/README.md).

## License

Copyright (C) 2026 n-f.pro

This project is free software: you can redistribute it and/or modify it under the terms of the
**GNU Affero General Public License v3.0** as published by the Free Software Foundation – see [`LICENSE`](LICENSE).
It is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

- Built with [JUCE](https://juce.com), used under the AGPLv3 option of JUCE's dual licence.
- The licence covers the code and the assets in this repository. It grants no rights to the names
  “n-f.pro” or the plugin names as trademarks.
- VST is a registered trademark of Steinberg Media Technologies GmbH.

Ready-made Windows builds with SHA-256 checksums: [n-f.pro/tools](https://n-f.pro/tools/), the release repository of each
plugin (for example [niobiumface/kerf-vst](https://github.com/niobiumface/kerf-vst)) and
[niobiumface/nf-vst-downloads](https://github.com/niobiumface/nf-vst-downloads), which keeps every version.
