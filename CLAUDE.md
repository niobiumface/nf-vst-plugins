# VST plugin workspace

Audio plugins (VST3 + Standalone) built with **JUCE 9 + CMake + MSVC (VS 2022)** on Windows.
Two product lines:
- **Pixel plugins** (everything under "Plugins" below): **dark, modern pixel art with animations** (`shared/pixelui`).
- **Studio Series** (see "Studio Series" below): **effects only**, photorealistic 19" rack units (`shared/studioui`),
  mastering-grade audio and lean CPU.

## Skills (in `.claude/skills/`) — load the matching one before working
- `juce-plugin-dev` – repo layout, build commands, adding plugins, real-time rules.
- `audio-dsp` – gate / limiter / envelope recipes in `shared/dsp`.
- `pixel-ui` – the `shared/pixelui` framework, palette and animation rules.
- `studio-ui` – Studio Series: photoreal rack UI (`shared/studioui`: SDF ray-marched parts, panel, VU meter, controls, editor base).
- `studio-dsp` – Studio Series: quality bar (aliasing, CPU, latency), analog-modelling recipes (vari-mu, triode, transformer, rectifier), measurements.
- `dynamics-engineering` – compressor theory, ballistics, tempo-related timing, sidechain, stereo, parallel, per-instrument starting points, preset design.
- `plugin-release-qa` – release gate: automated audit, real-time/host rules, pluginval, real-host and listening tests, feature bar, honest reporting.
- `analog-modeling` – literature map and method for tube/transformer modelling, what is sourced and what is estimated.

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

- **Obelisk** (`plugins/Obelisk`, plugin code `Oblk`, instrument) – drone generator (`shared/dsp/Drone.h`). Up to 12 voice slots; modes DRONE (root + chord always on, MIDI note-on retunes with glide until ROOT is moved), PLAY (every key = the chosen chord, attack/release, sustain pedal), LATCH (chord held until the next one). 16 chord types, voices normalised by 1/sqrt(n). 8 layers: CORE, SUB (octave below the lowest voice), FIFTH, SWARM (10 wandering partials), WIND, CHOIR (formant vowels), BELLS (modal resonators struck at random/on note-on/on surges), SHIMMER. Per-voice filter LP12/LP24/BP/HP/NOTCH with reso, drive, filter env, key tracking. Motion LFO (sin/tri/saw/sqr/S&H/chaos, free or host-synced incl. phase lock) -> cutoff, pan, level, pitch; ORBIT circles every layer through the stereo field. UNREST = Lorenz chaos amount/speed, SURGE = dynamics (deeper breathing + occasional swells of random layers), DEPTH = darkness + sub + reverb length, SPACE = 8-line FDN reverb level. 6 dB internal headroom, limiter only as a safety net. UI (400x240, pages LAYERS/VOICE/FILTER/MOTION + global row): a monolith on a plain, every layer a glowing crack (rune = core, base fissure = sub, diagonals = fifth, top network = swarm with one spark per partial, left crack = wind, three slits = choir, ring around the rune = bells, pyramidion edges + beam = shimmer); every voice slot a standing stone with a light pillar; the sky glow is the filter (edge = cutoff, shape = type, seam = resonance); a wisp circling the stone is the LFO; surges send a shockwave, bell strikes a ripple; unrest = fog/dust, sub shakes the ground, depth sinks the stone. Drag the monolith: x = unrest, y = depth. `obelisk_snapshot` has `--wav` (all presets, prints limiter/peak/RMS) and `--pages`. "BY N-F.PRO" footer. Accent: rune-glow turquoise (`obeliskpal`).
- **Organum** (`plugins/Organum`, plugin code `Orgm`, instrument) – bone organ (`shared/dsp/Organ.h`, reuses `DroneSvf`/`DroneReverb` from Drone.h). 9 drawbars (16'..1', 0..8, 3 dB/step); every partial has its own envelope and start delay: CATHEDRAL (principal flue tables, small pipes speak first, ranks start up to 7 ms apart, chiff + breath, every pipe slightly detuned by a fixed hash), WHEEL (sines, contact bounce = real key click, CLICK sets attack sharpness + spread, noise tick on press/release, WIND = tonewheel leakage, mono), REGAL (bright reeds); foldback (5.9 kHz wheel / 9 kHz pipes), band-limited wavetables per partial. SPREAD = C/C# chest layout in stereo (pipes only). Temperaments EQUAL/WERCKMEISTER III/MEANTONE/PYTHAGOREAN (A fixed), celeste, wind sag, tremulant, velocity, single-trigger percussion 2ND/3RD, scanner VIBRATO V1-V3/C1-C3 (6.9 Hz modulated delay). Pedal = stopped bourdon on the lowest key (FOLLOW) or keys below SPLIT, 16'/32'. Chain (stereo): voices -> vibrato -> SWELL (gain + swell-box LP, also CC11) -> DRIVE (asym tanh, 1st-order ADAA, bass < 220 Hz partly bypasses the shaper) -> TONE tilt -> rotor (`OrganRotor`, mono in: 800 Hz split, horn throat peak, drum box LP, horn/drum opposite, Doppler + directivity, 2 mics, motor inertia; CC1 >= 64 = FAST) crossfaded with dry stereo -> NAVE FDN -> limiter. Processor merges `keyboardState` (mouse keyboard) into the MIDI; user presets are `.organum` XML files in Documents/n-f.pro/Organum Presets (preset menu: USER, SAVE PRESET..., OPEN PRESET FOLDER). UI (400x250, pages VOICE/WHEEL/PEDAL/ROTOR, CHIFF/WIND knobs relabel to CLICK/LEAK on the wheel): 25 bone pipes = 1/3-octave bands (lowest in the middle) glow, chatter and blow dust while sounding (fresh note = dust ring), pedal towers (32' rattles the pipes), bone drawbar levers (brown/white/charred, value plate on hover, click the footage label = all in/out), rose window = rotor (tracery = drum, rosette = horn, beam lights the dust; click = SLOW/FAST) on a skull keystone whose eyes show the output, vertebra pilasters, swell louvres (drag the pipes = swell), two candles whose flames lean with the rotor draught / wind / tremulant, drive cracks the bone + soot, playable keyboard, registration readout (00 8604 000). `organum_snapshot` has `--wav`, `--pages`, `--anim`, `--cpu`, `--userpreset`. Accent: lapis (`organpal`).
- **Omen** (`plugins/Omen`, plugin code `Omnx`, instrument) – transition FX generator (`shared/dsp/Omen.h`): RISER (5-saw supersaw + sub + octave saw fading in at the top + resonant LP noise; pitch/cutoff rise by RANGE, stereo image blooms open with the sweep, MOTION = gate accelerating RATE -> 8x), DOWNLIFTER (mirror, starts with a slam, narrows), IMPACT (soft-saturated boom with pitch drop and two-stage decay, crash, click + pitched tick; length = decay), REVERSE (exp swell, bandpassed noise + saw chord), SIREN (square/saw wailing with an LFO at RATE), SHEPARD (6 octave partials under a Hann window, endless rise of RANGE/12 octaves). CURVE warps the phase, NOISE = noise/tone, SLAM = impact after a build-up / at a downlifter's start. GAP (off..1/2 beat): build-ups end early, the reverb return is choked, the slam still lands on the boundary (pending slams). DECAY = reverb T60, LOW/HIGH CUT = 12 dB output filters, GRIT = tanh with ADAA. Pitch bend +-2 st, mod wheel adds MOTION. Lengths/rates/gap from the host tempo. LOOP = MIDI (note-on fires, note = transposition) or host-locked every 4/8/16/32 bars (events placed on the ppq grid, sample-accurate, jumps/loops restart mid-event; `soundSeconds()` maps phase with gap). User presets `.omen` in Documents/n-f.pro/Omen Presets; ROLL randomises per type (`roll()`); DRAG renders the event offline (`renderToWav()`, second engine, trimmed, 24-bit) to Documents/n-f.pro/Omen Renders and starts an external file drag (click = save + reveal). ~1 % CPU. UI (344x216): coffin on a hill, gallows, storm; lid angle = sweep, light/figure = level, ground light width = stereo bloom, eyes = cutoff; impacts slam the lid (or pop it) with dust, shake, lightning; rain sets in with loud events; last 4 beats before a host-locked drop counted down in the sky; siren swings the noose. Shape display shows gap + slam marker, Shepard as repeating ramps, PB/MW readout. Click the coffin = fire, drag: x = curve, y = range. `omen_snapshot` has `--wav`, `--anim`, `--lock` (fake transport + countdown frame), `--cpu`, `--render`, `--splash`, `--web`. Accent: storm white (`omenpal`).
- **Hydra** (`plugins/Hydra`, plugin code `Hdra`, instrument) – virtual-analog poly synth (`shared/dsp/Hydra.h`), 8 voices POLY/MONO/LEGATO with glide, sustain, bend range, mod wheel = vibrato. 3 heads (oscillators): continuous morph SINE>TRI>SAW>RECT(PW)>PULSE(PW/5), PolyBLEP, PWM from the LFO, hard sync / ring / through-zero FM from the previous head (I<-III one sample late, II<-I, III<-II; sync steps are BLEP-corrected, heads run 1 sample late for that), unison 1-16 with detune curve, spread, blend; per head DRIFT (random walk) + CHARACTER = fixed tolerances from a per-head seed (pitch, PW, level, waveform nudge, per unison voice and voice card; seeds live in `apvts.state` seed1..3 and in presets). SEVER mutes a head (still modulates), REGROW (`HydraProcessor::regrow`) rolls a new head sound + seed. Sub (-1/-2 oct, square/sine, from head I), noise white/pink/brown/crackle, feedback (filtered voice -> tanh -> mixer). Two stereo filters per voice: LADDER 12/24 (TPT ladder, resolved ZDF loop, tanh on the loop input, 12 dB = stage-2 tap), SVF LP/BP/HP/NOTCH/PEAK(+12 dB bell), COMB (tuned, damped, saturating), FORMANT (cutoff morphs A-E-I-O-U); routing SERIAL/PARALLEL(balance)/SPLIT (heads/sub/noise pick A or B); cutoff = base + filter env + key + velocity + LFO + audio-rate filter FM from a head. Control rate 16 samples, DC blocker + lookahead limiter as safety net. Factory: INIT + 150 presets (`Presets.h`: 6 banks x 5 archetypes x 5 takes AS IS/DARK/WIDE/BITE/SHIFT, overrides on top of the defaults), user presets `.hydra` in Documents/n-f.pro/Hydra Presets. UI (400x250, pages HEADS/MIX/FILTER/MOD + display: waveform / three heads / filter response / envelopes + LFO, playable keyboard): a three-headed serpent coiled in a cave - head silhouette = waveform (dome, arrow, ramp + hook, block whose length = PW, flat + one horn), jaw opening = head level, neck sway = unison detune, SYNC snaps the jaw shut in rhythm, FM = the modulator lunges and bites the carrier's neck (carrier shivers), RING = venom ring around the neck, severed heads fall to the floor, the stump drips, regrown heads grow back with a burst; the light cone from the cave mouth = filter (edge = cutoff A, faint second edge = B, flicker/rim = resonance), scales glitter with the amp envelope. Drag a head: x = detune, y = level, click = edit it. `hydra_snapshot` has `--wav` (all presets, peak/RMS), `--anim` (sever + regrow), `--cpu`, `--splash`, `--web`. Accent: poison chartreuse (`hydrapal`).
- **Lich** (`plugins/Lich`, plugin code `Lich`, instrument) – wavetable synth with resynthesis (`shared/dsp/LichCore.h` FFT / wavetable / frame pipeline / warps, `Lich.h` engine, `LichTables.h` 13 generated factory tables, `LichResynth.h` PHYLACTERY + frame-length guess). Tables up to 256 frames x 2048 (wave + complex + polar spectrum per frame). Every voice builds its own cycle at control rate: frame interpolation LINEAR (complex) or SPECTRAL (magnitude + phase rotated the short way, no cancellation) -> spectral filter (formant SHIFT = envelope stretch, COMB + TEETH, TILT dB/oct, BLUR) -> SOUL DRAIN (DRAIN = temporal smear of magnitude/phase 0.05..8 s, FREEZE = spectrum snapshot, SCATTER = fixed random phases; target A/B/A+B) -> band limit to the mip level (1024>>L harmonics by octave of the highest unison pitch x warp stretch, capped at the table's topHarm) -> real IFFT (N/2 complex), rebuilt only when something changed (every 8 control steps), crossfaded over 256 samples. Voice runs 2x oversampled, 47-tap halfband decimator. 2 warps per osc: BEND/SYNC/FOLD/FORMANT/MIRROR/QUANTIZE/PWM/FM (from the other osc; A hears B one sample late); a silent osc is skipped unless it is an FM source. Unison 1-8 shares the cycle. Sub, noise, 2 filters (L12/L24/LP/BP/HP/NOTCH/PEAK, serial/parallel/split), amp/filter/mod ADSR, 2 LFOs (free/retrig), 4-slot mod matrix (pos, warps, pitch, level, cutoff, reso, shift, tilt, blur, pan, sub, noise). Tables are message-thread `shared_ptr`s published lock-free (latest + hazard pointer per osc, retired list freed by a timer); WAV import reads the `clm ` chunk or guesses the frame length (2048 if neighbouring frames correlate, else 256/512/1024/4096), anything else is resynthesised (YIN per frame + octave check; pitched: peak search at h*f0, phases relative to the fundamental; unpitched: band energy at multiples of C3, fixed random phases); export = 32-bit float WAV + `clm ` chunk; user tables live in the state (int16 + gzip + base64) and in `.lich` user presets (Documents/n-f.pro/Lich Presets, tables in Lich Wavetables). Loads run on a `ThreadPool` (status line in the UI). 40 factory presets + INIT (`Presets.h`, values + table index per osc). UI (400x250, pages OSC/SPECT/MIX/FILT/MOD/MATRIX/EDIT): a lich (crown gems = output level, soul in the ribcage = envelope, jaw opens with the level) floats above a spellbook; page = frame (pages flip while scanning, bookmark ribbon = position), runes distorted per warp type, the current cycle glows above the book, a pixel terrain below shows the whole table (played row lit); SOUL DRAIN raises a hand and pulls the spectrum out as a thread (frozen = crystal, scatter = wisps); drag the pages: x = position, y = warp 1; drop a file on the book = resynth, elsewhere = import (book drinks particles while loading). EDIT: draw the frame, 32 harmonic sliders, SMOOTH/NORM/CLEAR (frame or ALL), IMPORT/RESYNTH/EXPORT, table strip = position. `lich_snapshot` has `--web`, `--anim`, `--splash`, `--wav`, `--cpu`, `--resynth [file]` (incl. export/re-import/state round trip). Accent: frost violet-blue (`lichpal`).
- Shared: the pixel font has `'` (footages); `px::Knob::setLabels`. `px::Widget::visible` – hidden widgets are not drawn or hit (used for pages).

## Studio Series (`shared/studioui`, skills `studio-ui` + `studio-dsp`)
Rules: effects only; every unit is a photoreal 19" faceplate (1280 px = 19", 118 px per U) rendered in one shared light
rig (ray-marched SDF parts with soft shadows/AO/reflections, powder-coat panel, silkscreen in Bahnschrift via `inkText`);
own names and logos only (no real-brand trade dress); DSP in double precision at 176-192 kHz with `sdsp::Oversampler4x`
(`shared/dsp/Oversampler.h`: 4x/2x/1x by host rate, polyphase half-band FIR designed per rate, -140 dB, linear phase, exact
integer latency - not juce::dsp::Oversampling, whose integer-latency mode adds a Thiran allpass), double-precision host
path, bypass and dry/wet at the host rate against a pure delay (null over the whole band); `--audit` must pass; factory + user presets with a VFD program display; measured with
`<name>_snapshot --measure` (alias floor <= -90 dB at +20 dB drive, bypass null <= -140 dB below 20 kHz, <= 5 % of one
core at 48 kHz stereo). Splash: **`studio::Splash`** (`shared/studioui/StudioSplash.h`, photoreal brushed nameplate,
shaded per frame) + `studio::SplashSound` (`shared/brand/StudioSplashSound.h`, timeline `StudioTimeline.h`) instead of the
pixel splash; same processor wiring (`splashSound`, `splashPending`), the editor calls `setSplash (&splash)`.
- **VMC-1** (`plugins/VMC1`, target `VMC1`, product name "VMC-1", plugin code `Vmc1`) – variable-mu tube compressor
  (`shared/dsp/VariMu.h`, double): input transformer -> 6BC8 push-pull remote-cutoff stage (exp law: GR linear in dB, sinh
  curvature, grid-current limit) -> 6CG7 triode output stage -> output transformer with 200/600 ohm load; feedback
  sidechain with a 6AL5 full-wave rectifier (soft diode knee, RC attack, discharge recovery + slow cap for program-dependent
  release), 12 ms ripple hold (no per-cycle bass ripple), 2-pole grid RC network (corner 0.4 / attack), STEREO linked / dual / mid-side (click-free rotation), SC HPF 12 dB/oct 25-400 Hz.
  INPUT 0..10 (-20..+20 dB), ATTACK 1..9 (0.2-16 ms) + voicings M1 (fast/grabby), M2 (soft wide knee), M3 (slow glue),
  RECOVERY 1..6 (60 ms-2.4 s) + HOLD (30 s), OUTPUT -6..+24 dB in 1 dB detents, IMPEDANCE 200/600, BAL trim (push-pull
  balance: nulled = clean, off = even harmonics + CV thump), METER IN/GR/OUT, MIX (parallel, OUTPUT acts on the wet path), A/B (saved with the session), POWER (= bypass). 25 factory programs
  (`Presets.h`, level-matched to +-0.5 dB on the test loop), user presets `.vmc1` in Documents/n-f.pro/VMC-1 Presets;
  PROGRAM section: VFD dot-matrix display (click = list / save / folder, `*` = modified) + prev/next push buttons.
  Measured: soft knee from about -20 dBFS, ratio ~2:1 rising to ~4:1, THD 0.1-0.4 % (H2 dominant), alias floor
  -92..-94 dB at +20 dB drive, bypass and MIX 0 are a pure delay (full-band null).
  UI (3U, 1280x354, resizable 60-200 %): bakelite pointer knobs, big backlit VU (VU + gain-reduction scales, real
  ballistics, warm-up), red jewel pilot lamp, chrome bat toggles, BAL screwdriver trim, rack ears with screws.
  `vmc1_snapshot` has `--audit` (release gate), `--measure`, `--presets`, `--wav`, `--splash` (frames + splash.wav), `--knobcost`, `--fonts`.
- **KERF K-808** (`plugins/Kerf`, target `Kerf`, product name "KERF K-808", plugin code `Kerf`) – soft clipper
  (`shared/dsp/Clipper.h`, double): INPUT DRIVE -12..+24 dB -> 808 SPLIT (complementary LR4:
  lo = two Butterworth TPT SVF lowpasses 40-200 Hz, hi = u - lo, so the bands sum to the input sample-exactly; the low
  band gets its own hard-knee clip at ceiling / LOW DRIVE, level-neutral below it; the switch crossfades) -> one more
  Kaiser half-band 2x stage (`Oversampler4x::HalfBand`, the curve runs at 8x the host rate) -> 6-tap pre-emphasis FIR
  (compensates the ADAA's 2-tap average) -> CLIP: CIRCUIT DIODE (symmetric, linear to the knee, tanh above) / TAPE
  (soft, slightly asymmetric knees) / TUBE (asymmetric knees, even harmonics) / HARD (clamp with quadratic knee), KNEE
  0-100 %, every curve |f| <= 1 with a closed-form antiderivative -> first-order ADAA -> DC blocker on the clipper's
  residual only (nothing below the knee is filtered) -> clamp at CEILING -12..0 dBFS -> 2x down -> 4x down ->
  `sdsp::CeilingLimiter` at the host rate (0.5 ms lookahead, 10 ms release, then clamp: the sample peak never passes the
  ceiling; a pure delay while nothing exceeds it) -> OUTPUT +-12 dB + AUTO GAIN (output follows -drive) -> MIX (host
  rate, against the dry reference downsampled with the same filters, `refDown`) -> DELTA (what clipper + ceiling
  removed, at input level; wet / drive + delta = input). Circuit changes crossfade 20 ms, knee / freq / low drive are
  smoothed at control rate. Bypass and MIX 0 (DELTA off) are a pure delay at the host rate. Latency 97 samples at
  48 kHz, 138 at 44.1, 116 at 96, 117 at 192 kHz. CEILING sits before OUTPUT and MIX: peak <= ceiling + output at MIX 100,
  a parallel MIX can pass it (PARALLEL SMASH +0.5 dB).
  16 factory programs (`Presets.h`, not level-matched: clippers get louder; `--presets` prints cut, level and peak re
  ceiling + output), user presets `.kerf` in Documents/n-f.pro/KERF K-808 Presets, A/B in the program menu.
  Measured (`kerf_snapshot --measure`, 48 kHz): alias floor, 10 kHz sine 6 dB into the ceiling: worst component
  -91.4 dB (HARD, knee 0), every other circuit / knee at the measurement floor (-97.8 dB, the window skirt of the
  fundamental); at +20 dB drive DIODE / TAPE -97.8, TUBE -95.4, HARD -84.2 dB (below the -90 dB bar: 16x or ADAA2 would be next);
  bypass / MIX 0 null -300 dB; linear path -0.0002 dB at 20 kHz; wet/drive + delta vs input -152 dB below 20 kHz;
  sample peak <= ceiling on drum / 808 loops up to +24 dB drive, all circuits; CPU 3.9 % (split off) / 4.1 % (split
  on) of one core at 48 kHz stereo.
  UI (1U, 1280x118, resizable 60-200 %): burnt-ochre powder coat, sections INPUT / CLIP / 808 / OUTPUT / METER, pointer
  knobs, detented CIRCUIT switch, bat toggles SPLIT / AUTO / POWER, DELTA push button with amber jewel lamp, amber VFD
  program display, backlit needle meter (click = dB CUT / OUTPUT dBFS), 8-LED cut chain (bottom LED = every clip).
  `kerf_snapshot` has `--audit`, `--measure`, `--wav` (808 loop + drum bus, dry vs clipped, RMS-matched), `--presets`, `--splash`.

- **LAMINA PL-1** (`plugins/Lamina`, target `Lamina`, product name "LAMINA PL-1", plugin code `Lmna`) – plate reverb,
  free (`shared/dsp/Plate.h` plate model, `shared/dsp/Lamina.h` engine, double, zero latency). Plate = modal bank
  (Kirchhoff bending + tension, simply supported, mode shapes weight one driver and two pickups, draggable) below
  fTop (1.2 kHz ECO / 2.4 kHz HQ) at fs / D between Kaiser polyphase filters, 4 modes per SIMD step, plus an 8-line
  Householder FDN above (LR4 split); calibrated to equal IR energy for every material / quality / rate (analytic modal
  energy + rendered FDN, `defaultFdnShare`). Materials STEEL / GOLD / ALU with their own size, stiffness and T60(f).
  Chain: send (mono) x THROW (THROW ONLY / SEND + THROW +6 dB) -> DRIVE (asym. tanh, ADAA1, 4x, inside a -18 dB @ 5 kHz
  emphasis pair) -> DC 5 Hz -> LOW CUT 40-400 / HIGH CUT 2-20k -> PRE-DELAY 0-250 ms or BPM note -> plate (all six
  prepared; a switch lets the old plate ring out 3 s) -> UNMASK (12 half-octave bells 200 Hz-9 kHz, ducking where the
  key - dry or the external sidechain bus - is active, up to 12 dB) -> BASS / TREBLE shelves -> BASS MONO < 120 Hz,
  WIDTH -> MIX / OUTPUT / bypass against the untouched dry. Plate, drive and wet chain sleep in silence. Output is
  bit-identical for any host block size (plate wake-up aligned to an absolute sample clock).
  16 factory programs, user presets `.lamina` in Documents/n-f.pro/LAMINA PL-1 Presets, A/B.
  Measured (`lamina_snapshot --measure`, 48 kHz): bypass / MIX 0 exact; T60 tracks DECAY 0.4-6 s; DRIVE alias floor
  -93.7 dB at 8-17 kHz up to DRIVE 100; CPU ECO 2.2 %, HQ 4.7 % (5.2 % at 44.1 kHz), silence 0.2 %.
  UI (3U, 1280x354, resizable 60-200 %): slate powder coat, warm white silkscreen. Left: brand, VFD program display,
  PERFORM (THROW momentary push button + amber lamp, THROW MODE bat toggle, SAND button + lamp). Centre: the SCHAUGLAS,
  a window into the cabinet - the plate (size per material, brushed STEEL / gold-plated GOLD / bright ALU) hangs on four
  springs and moves with the DSP's real mode envelopes (`LaminaMeters::modes`, m 1..12 x n 1..8, written by
  `ModalBank::visualAmplitudes` at 60 Hz) in slow motion; a strip light reflected in it ripples with the waves. Driver and
  pickups sit on the plate and are dragged there (double click = factory spots). SAND: grains drift to the nodal lines of
  the strongest modes (weighted a^4) while the plate rings and stay when it stops. CPU-rendered (no OpenGL), capped at
  1.25 px per logical px, 30 fps while moving, ~1.7 ms per frame at 2x. Right: SEND / PLATE / UNMASK / STEREO / TONE /
  RETURN / POWER sections with pointer knobs and bat toggles, red pilot lamp.
  `lamina_snapshot` has `--measure`, `--audit`, `--presets`, `--wav`, `--cpu`, `--ui` (PNG 1x/2x: steel, gold, sand,
  off), `--splash`; `lamina_proto` = JUCE-free plate prototype.

## n-f.pro splash (`shared/brand/`, use it in every new plugin)
- `NfSplash.h` – `nf::Splash`, a `px::ModalLayer`: "n-" stands, an inverted cross falls and sticks in the ground, its top snaps over into the "f", ".pro" glitches in, zoom + dither fade into the editor. Click skips.
- `NfSplashSound.h` – `nf::SplashSound`, synthesised in `prepareToPlay`, mixed on top of the output by `mixInto()`; muted while the host plays/records or renders offline.
- `NfTimeline.h` – shared timing of picture and sound.
- Wiring (see `plugins/Rot`): processor owns `nf::SplashSound splashSound; bool splashPending = true;`, calls `splashSound.prepare(sr)` and `splashSound.mixInto(...)` at the end of `processBlock`; the editor owns `nf::Splash`, calls `setModalLayer(&splash)` and, if `splashPending`, `splash.start()` + `splashSound.trigger()` (once per instance); `onSkip` / destructor call `splashSound.stop()`.

## Deploy
`nf_deploy_vst3(<target>)` (root CMakeLists, script `cmake/DeployVst3.cmake`) copies the .vst3 after every build into
`C:\Program Files\Common Files\VST3` and `%LOCALAPPDATA%\Programs\Common\VST3` (warns, never fails, e.g. while a DAW holds the DLL).
Call it in every new plugin's CMakeLists; option `PLUGINS_DEPLOY_VST3` (ON).

## Releases and launcher
`release/catalog.json` is the single source of truth for plugin versions, series and launcher metadata. Every new plugin
needs an entry there and `VERSION "${NF_VERSION_<Target>}"` in `juce_add_plugin`. `tools/release/nf_release.py check`
validates this. A pushed `release-*` tag runs `.github/workflows/release.yml` (build, package, signed manifest on GitHub
Releases), see `release/README.md`. Launcher design and roadmap: `docs/launcher-plan.md`. Never commit the private signing key.

## Conventions
- UI text and comments in English; talk to the user in German.
- Never rename parameter IDs or plugin codes once released.
