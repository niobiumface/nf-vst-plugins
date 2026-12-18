---
name: studio-ui
description: Photoreal 19" rack-unit UI framework and style rules of the n-f.pro Studio Series (shared/studioui) - ray-marched SDF knobs, screws, toggles, lamps, meter bezels, powder-coat panels, silkscreen, VU meters. Use when building or changing any Studio Series editor or part.
---

# Studio Series UI (`shared/studioui`, namespace `sui`)

The Studio Series is the second plugin line next to the pixel-art plugins. **Effects only.** Every unit is a
photorealistic 19" rack faceplate. Nothing is drawn as flat vector art except printed things (silkscreen, meter scales)
and the meter needle; every 3D object is ray-marched with real light, shadows, AO, reflections and textures.

## Hard rules
1. **One light rig for everything** (`sui::rig()` in `Shade.h`): key softbox above-left, cool fill right, hemisphere
   ambient, studio environment for reflections (`environment()`). Never light a part differently - mismatched light is
   what makes renders look fake. Shadows always fall down-right.
2. **Physical scale**: 1280 logical px = 19" (482.6 mm) -> 2.652 px/mm. 1U = 118 px, 2U = 236, 3U = 354.
   Editor size = W x (units x 118). Keep real-world proportions (knob skirt 30-35 mm, screws 5-6 mm, rack slots,
   ears ~42 px). The VMC-1 is 3U so the meter can be big.
3. **Real perspective**: the camera sits in front of the panel centre (`camera()` = W/2, H/2, 2W). Parts on the left
   show their right flank. Always pass the editor's camera to parts.
4. **Materials from `mats::`** (bakelite, chrome, nickel, black oxide, satin black, nylon, ivory paint) or new ones
   added there. No pure black/white: real albedos (bakelite ~0.02, paper ~0.8). Add micro variation (fbm) to roughness
   or albedo of every surface.
5. **Panel** = `renderPanel()`: powder coat with orange peel bump, blotches, smudged gloss, edge bevel, rack slots with
   the rail visible behind, holes for trims. Ink comes from a silkscreen mask (ARGB, colour = ink colour) and gets a
   tiny relief.
6. **Typography**: Bahnschrift (DIN-like, Windows 10+) via `studioFont()` + `inkText()`/`inkTextAt()`. The variable
   font only renders Regular, weight is added by stroking the outline (`weight` ~0.085 x height for bold labels,
   ~0.03 x height for numbers). UPPERCASE labels with letter spacing 0.15-0.3. Black ink, red for special positions.
7. **No trade dress of real brands**: the look can follow classic hardware, but names, logos, badges and model numbers
   are our own (n-f.pro, "STUDIO SERIES", own model names). Never print Chandler, EMI, Abbey Road, Neve, UA ... on a panel.
8. **The STUDIO SERIES splash** (not the pixel splash): `studio::Splash` (`StudioSplash.h`) + `studio::SplashSound`
   (`shared/brand/StudioSplashSound.h`), timeline in `shared/brand/StudioTimeline.h`. Dark studio -> mains relay -> the
   overhead light strikes -> a glint sweeps across a brushed nameplate (Kajiya-Kay anisotropic highlight) -> the
   inverted-cross "f" (red enamel) ignites like a valve heater -> pilot click -> dissolve + slight push-in into the unit.
   Shaded per pixel every frame from precomputed normals/materials (tone LUT, all cores). Processor owns
   `studio::SplashSound splashSound; bool splashPending = true;`, the editor `studio::Splash splash;` + `setSplash (&splash)`,
   `splash.start(); proc.splashSound.trigger();` once per instance, `onSkip` / destructor -> `splashSound.stop()`.
9. **Presets on hardware**: a PROGRAM section with a VFD dot-matrix display (`VfdDisplay`, text rendered into a dot mask,
   off-dots + filament wires visible, glow, smoked glass; dims with the power) in a `WindowBezel`, and two `PushButton`s.
   Click on the display = popup (factory list, User submenu, Save preset..., Open preset folder). `*` = modified.

## Framework files
| file | content |
|---|---|
| `Shade.h` | `V3`, `ToneLut` (fast tone map for per-frame shading), noise (`vnoise`, `fbm`, `hash01`), sRGB/linear, ACES tone map, `Rig`, `environment()`, `Mat`, `shade()` (GGX + env + AO), `parallelRows()`, `boxBlur()` |
| `Sdf.h` | 2D/3D SDF primitives (`sdRoundRect`, `sdUnevenCapsule`, `sdHexagon`, `extrude`, `smin`, `sdRoundCone` ...), `renderSdf()` sprite ray-marcher (perspective, soft key shadows on the panel + self shadowing, AO, 4x supersampled silhouettes, optional panel holes, shadow-catcher surfaces) |
| `Parts.h` | `PointerKnob` (chicken-head on a ribbed skirt, ivory line), `PanScrew`, `RackScrew`, `BatToggle`, `JewelLamp` (faceted, `glow`), `FuseHolder`, `SlotTrim`, `MeterBezel` (frame, recessed face catcher, movement hood, zero screw), `WindowBezel`, `PushButtonPart`, `renderPart()`, `drawSprite()` |
| `Panel.h` | `PanelSpec`, `renderPanel()` |
| `VuMeter.h` | `NeedlePhysics` (VU ballistics: 2nd order, omega 13.5, zeta 0.78), `VuGeometry`, `renderVuFace()` (paper, lit/unlit), `printVuScale()` (VU + gain-reduction arcs), `renderVuGlass()`, `drawNeedle()` (with shadow) |
| `Ink.h` | `studioFont()`, `inkText()` |
| `StudioSplash.h` | `studio::Splash` (photoreal STUDIO SERIES splash, see rule 8) |
| `Controls.h` | `Control` base, `RotaryKnob` (continuous or detented with per-position angles), `ToggleSwitch`, `TrimPot`, `PushButton`, `VfdDisplay`, `SpriteCache` |
| `StudioEditor.h` | base editor: fixed aspect, resizable 60-200 %, HiDPI exact render scale, static background cache, dirty-rect repaint, vsync tick, value readout bubble, splash overlay |

## Writing a part
A part is a struct with `float dist (V3 p) const` (object-local, logical px, z up), `ShadeOut shade (p, n, v, shadow, ao) const`
and `float maxZ() const`. Rules:
- Early-out with a bounding distance **only when far away** (`> ~0.8 R + 6 px`); a loose bound near the part
  darkens the AO/shadow and draws rings on the panel.
- Rotations: rotate the query point (`rotZ (p, -angle)`), never the light. Angle 0 = up, clockwise positive.
- Keep the SDF close to exact (step factor 0.9); thin features need >= 1 px at 1x.
- Materials per region inside `shade()`; anti-alias painted lines with `smooth()` over ~0.6 px.
- Panel holes (trims, meter windows) are a `hole(x, y)` lambda for `renderSdf`; surfaces that are drawn separately but
  must receive shadows return `{ {}, true }` (shadow only).

## Editor recipe (see `plugins/VMC1`)
1. Subclass `sui::StudioEditor (proc, W, H, zoomFromState)`; save the zoom in `apvts.state` (`uiZoom`) via `onZoomChanged`.
2. Controls are members, constructed with the parameter, position and size; `addControl()` each. Detented switches get
   one angle per position (`spread (n, a0, a1)`), continuous pots min/max angle.
3. `renderStatic (bg, rs)`: silkscreen mask -> `renderPanel()` -> static parts (`renderPart()`) drawn at
   `round (sprite.x * rs)`. Everything static belongs here (screws, bezels, cold lamps).
4. `renderScaleChanged (rs)`: scale-dependent live layers (meter faces lit/unlit, glass, lamp-on sprites).
5. `paintLive (g, zoom)`: only what moves (meter face/needle/overlay clipped to the window, lamp glow).
6. `tick (dt)`: read meters, run physics, `repaintLogical()` **only the changed area** (needle bounds, lamp halo).

## Performance rules
- Static render: ~100 ms at 1x, ~230 ms at 2x (all cores). Only on open, scale change or after resizing settles (180 ms).
- Knob sprites are cached per angle (0.1 deg key); while dragging a continuous knob a half-resolution fast sprite
  (~4 ms at 2x) is shown, the full one is rendered on release. Detented switches only ever render their positions.
- Never repaint the whole editor per frame (except during the splash). A frame should cost < 2 ms.
- No allocation in `tick`; images are rendered on the message thread only.

## Animation rules
- Everything that moves is physical: needles use `NeedlePhysics`, lamps warm up/cool down exponentially
  (pilot bulb ~0.12 s, meter lamps ~0.35 s), toggles swing in ~70 ms.
- Power OFF = bypass: lamps out, meter dead (needle rests left), face unlit.
- No decorative motion. The UI is a piece of hardware.

## Checklist
- `tests/<name>_snapshot.cpp` renders 1x and 2x PNGs after running audio through the real processor, plus
  `--splash`, `--measure`, `--knobcost`. Look at 2x crops of every part before shipping.
- Check: no shadow rings, consistent light on all parts, text crisp at 1x, labels not overlapping, resizing works,
  readout bubble text for every control.
