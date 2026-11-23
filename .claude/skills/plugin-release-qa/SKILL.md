---
name: plugin-release-qa
description: Release gate for professional audio plugins - automated audit, host behaviour, real-time safety, sample-rate and block-size independence, state recall, automation, validation with pluginval, and the feature bar of commercial plugins. Use before calling any plugin finished, when adding host-facing features, or when a plugin misbehaves in a DAW.
---

# Plugin release QA

A plugin is **not done** because it builds and the numbers look good. It is done when this list holds. Never claim
"professional" or "commercial level" for something that has not been through it; report what is open.

## Gate 1: automated (`<name>_snapshot --audit`, exit code = number of failures)
- Flat response at every rate 44.1 / 48 / 88.2 / 96 / 192 kHz, same compression curve at all of them.
- Block-size independent (varied blocks render the same audio as fixed blocks).
- Bypass and dry path null against the input over the **whole** band (pure delay, not through the filters).
- NaN / inf on the input: unit recovers, meters stay finite. Silence in = exactly silence out.
- State round trip of every parameter. A/B and non-parameter state survive a session.
- No click on any switch while audio plays: compare the largest sample step with the steady tone at **both** settings.
- Automation storm: all parameters random, random block sizes, hot noise: finite and bounded.

## Gate 2: real-time rules that hosts punish
- No allocation, lock, file or string work on the audio thread. **The VST3 wrapper can call `setCurrentProgram` from the
  audio thread** via the program-change parameter: defer it to the message thread.
- Sanitise input before it enters any filter state; one NaN must not live on.
- Report constant latency; change it only in `prepareToPlay`. Implement `reset()`.
- UI must not starve the audio threads: cap worker threads (`parallelRows` uses at most half the cores) and do not
  rebuild strings or maps every frame.

## Gate 3: external validation (needs a tool or a person)
- **pluginval** (Tracktion, open source): strictness 5 is the usual minimum for host compatibility, aim for 10.
  `pluginval --strictness-level 10 --validate "<path>.vst3"`; exit code 0 = pass. It does not prove a plugin bug-free.
- Steinberg `validator` from the VST3 SDK.
- Real hosts: Reaper, Ableton Live, Cubase, FL Studio, Studio One, Bitwig: load, save, reopen, automate, offline bounce,
  change rate and buffer, mono and stereo tracks, several instances, HiDPI, resize.
- **Listening** on real material by a human, A/B against a reference at matched loudness. Measurements cannot replace it.

## Gate 4: product bar (what a paid compressor has)
Sidechain filter, parallel mix, stereo modes, A/B, presets, value readouts, resizable HiDPI UI, double-click default,
shift for fine control, host automation with correct names and units, session recall.
Further: external sidechain input, undo/redo, manual (PDF), installer, code signing (otherwise Windows SmartScreen warns),
macOS build + notarisation + AU, version number and changelog, support channel.

## Honesty rules for reports
State what was measured, on what, and what was not tested. "Passes the audit" is not "sounds as good as X": a sonic
comparison with a named product needs a blind listening test or a null/measurement against that product.
