# n-f.pro Launcher: plan

A free desktop launcher that installs and updates every n-f.pro plugin. No backend, no account, no telemetry, no running
costs for the developer or the user.

## Status

| Phase | Scope | Status |
|---|---|---|
| 1 | Release foundation: per-plugin versions, catalog, packages, signed manifest, CI | Built, first CI run pending |
| 2 | Launcher core: detect, install, update, uninstall, locked-DLL handling, rollback | Open |
| 3 | Launcher UI: glass shell, series, global search, theme morphs | UI prototype in `apps/Launcher` with demo data, no network or disk access |
| 4 | Launcher self-update and setup program | Open |
| 5 | Code signing (SignPath application), clean-machine and real-host tests, public release | Open |

## Design

### Home look: clean glass

- Modern, calm and very clean: frosted translucent panels over a slow, soft colour field, thin light-catching edges, large
  radii, generous spacing, one type family.
- **Light and dark mode:** follows Windows by default, with a manual System / Light / Dark switch. The switch is animated
  too, as a soft radial wipe from the toggle.
- Navigation: a floating glass rail with **All**, one entry per series, **Installed** and **Updates** (with a count badge).
- Plugin cards: artwork, name, type, version, status and one primary action (Install / Update / Open / Up to date).
- Detail sheet: description, changelog, size, install locations, reinstall and uninstall.
- **Update all** stays visible whenever updates exist, with per-plugin progress on the cards.

### Series themes

Series are data (`release/catalog.json`), so a new series needs a catalog entry and a theme, no change to the shell.

| Series | Theme | Material | Type | Corners | Motion |
|---|---|---|---|---|---|
| All / Installed / Updates | `glass` | Frosted glass, light or dark | Clean sans | Large radius | Soft spring |
| Dark Series | `pixel` | Dark pixel art from `shared/pixelui`, dither, palette per plugin | Pixel font | Square, stepped | Stepped frames |
| Studio Series | `rack` | Powder-coat faceplate, brushed metal, screws, VFD readouts | Bahnschrift silkscreen | Machined | Weighted, mechanical |

- The Dark Series always stays dark, because that is its identity.
- The Studio Series has a light variant (cream faceplate) and a dark variant (black faceplate), following the mode.
- On a Dark Series card the accent is the plugin's own colour (blood red for CUtTA, poison chartreuse for Hydra).

### Morph transitions

Every series change is one continuous transition of about 600-900 ms, never a hard cut. Layout stays put, so the cards
appear to change material in place.

- **Theme tokens:** each theme is a set of numeric tokens (colours, radius, blur, edge light, shadow, grain, pixel size,
  dither amount, spacing). A transition interpolates them, so any theme can morph into any other, also when interrupted
  halfway.
- **Origin:** the morph spreads from the clicked navigation entry across the window. Cards follow with a small stagger.
- **Glass to pixel:** blur collapses, the picture steps down in resolution (1, 2, 4, 8 px), colours quantise to the
  palette, a dither front sweeps through, radii snap to square, the type swaps at the moment of lowest legibility.
- **Glass to rack:** the glass frosts over and turns opaque, a light sweep reveals metal, edges bevel, screws turn in, VFD
  readouts flicker on.
- **Pixel to rack and back:** runs through a short neutral midpoint, so each pair does not need its own hand-made effect.
- **Search during a morph:** input always stays responsive. Transitions never block clicks.
- **Reduced motion:** when Windows animations are off, the morph becomes a short crossfade.

### Global search

- Always reachable: search field in the top bar, **Ctrl+K** from anywhere.
- Searches across **all** series: name, type, category, tags and description, tolerant of typos and accents ("seance"
  finds Séance).
- Results appear instantly in a glass overlay, grouped by series, with keyboard navigation and direct actions.
- Choosing a result morphs into that plugin's series and opens its detail sheet.

### Rendering

Native JUCE with `juce_opengl` fragment shaders for backdrop blur, glass and morphs. Content is drawn with JUCE into
textures, which lets the launcher reuse `shared/pixelui` and the Studio Series parts directly and keeps it a small single
exe without a web runtime. If OpenGL is unavailable, it falls back to opaque panels and crossfades. Target: 60 fps during
a morph on integrated graphics, and close to 0 % CPU when idle.

## Architecture

```
release/catalog.json  ->  GitHub Actions  ->  GitHub Releases
(versions, series)        build, package      release-*  : plugin zips
                          sign manifest       catalog    : manifest.json (signed)
                                                   |
                                                   v
                                             n-f.pro Launcher
```

- **Hosting:** GitHub Releases. The launcher reads a fixed release URL rather than the rate-limited API.
- **Manifest:** one file containing the Base64 payload and an Ed25519 signature, so it can never be half updated.
- **Rollback protection:** `sequence` rises with each publish. The launcher rejects anything lower than it has seen.
- **Packages:** a reproducible zip per plugin, verified by SHA-256 from the signed manifest.

## Launcher rules (phases 2 and 4)

- Verify the manifest signature first, then the SHA-256 of every download, before anything touches a plugin folder.
- Accept downloads only over HTTPS from the expected GitHub repository.
- Reject zip entries with absolute paths, `..`, or anything outside the declared bundle.
- Only touch bundles named in the manifest. Never touch third-party plugins in the same folders.
- Detect the installed version from the product version of the plugin DLL.
- Update **every** installed copy (system and per-user folder), otherwise a host can keep loading the old one.
- New installs go to the per-user VST3 folder without admin rights. The system folder needs one UAC prompt.
- If a host has the DLL locked: stage the update, show "close your DAW", apply when free. Swap atomically with rollback.
- Never downgrade automatically. User presets in `Documents/n-f.pro` are never touched, also not on uninstall.
- AGPL: the launcher is open source and links to the source code of each release.

## Publishing a release

See `release/README.md`.
