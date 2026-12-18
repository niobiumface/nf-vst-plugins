# Releasing plugins

`catalog.json` is the single source of truth for plugin versions, series and launcher metadata. CMake reads the versions
from it. Design and roadmap are in [docs/launcher-plan.md](../docs/launcher-plan.md).

## One-time setup

Create the signing key. The private key must stay outside the repository, and **a lost key means existing launchers can
no longer accept updates**, so back it up somewhere safe.

```powershell
python tools/release/nf_release.py keygen --out "$env:USERPROFILE\.nf-release\manifest-signing.key"
```

Commit the generated `release/manifest-public-key.txt`, then store the private key as a GitHub Actions secret:

```powershell
Get-Content "$env:USERPROFILE\.nf-release\manifest-signing.key" | gh secret set NF_MANIFEST_KEY
```

## Publishing

1. Raise `version` and update `notes` for the changed plugins in `catalog.json`, and update `CHANGELOG.md`.
2. Run `python tools/release/nf_release.py check`.
3. Commit, then push a tag:

```powershell
git tag release-2026.11.23
```

```powershell
git push origin release-2026.11.23
```

The workflow builds only plugins whose version is newer than the published manifest, runs the DSP tests, publishes the
zips in a release named after the tag and replaces the signed manifest in the `catalog` release.

Do not delete the `catalog` release or old `release-*` releases: the manifest links to their files.

## New plugin

Add it to `catalog.json` and use `VERSION "${NF_VERSION_<Target>}"` in its `juce_add_plugin` call. `check` fails otherwise.
