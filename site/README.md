# Tonetrace website

Static product page, published to GitHub Pages at https://taiigris.github.io/tonetrace/.
`index.html` plus `assets/`. No build step, no external fonts, scripts or trackers.

## Preview locally

```bash
cd site && python3 -m http.server 8765
# open http://localhost:8765
```

## Publishing

`.github/workflows/pages.yml` deploys this folder whenever a push to `main` changes `site/`
(or by hand: Actions → *Deploy website* → *Run workflow*).
One-time setup: repo Settings → Pages → Source: **GitHub Actions**.

## Release a download

1. Build both ZIPs:
   - macOS: `./build.sh --release-zip` (creates `dist/Tonetrace-<version>-macOS.zip`)
   - Windows (from WSL): `./build-windows.sh --release-zip` (creates `dist/Tonetrace-<version>-Windows.zip`)
2. On GitHub: Releases → *Draft a new release* (or edit the existing one), tag `v<version>` (e.g. `v5.2.0`),
   attach both ZIPs and paste their checksums (`sha256sum dist/Tonetrace-*.zip`) into the notes.
3. Update `RELEASE.version` at the bottom of `index.html` and push.
   The download buttons, version labels and install commands follow it.

The download links have the form
`https://github.com/taiigris/tonetrace/releases/download/v<version>/Tonetrace-<version>-macOS.zip` and
`.../Tonetrace-<version>-Windows.zip`, so the tag and file names must match exactly. Visitors on Windows see the
Windows button first.

## Updating screenshots

`./build.sh` regenerates the screenshots in `docs/` (`./build-windows.sh` the Windows ones in `docs/windows/`). Copy the ones used here:

```bash
cp docs/screenshot.png docs/screenshot-instruments.png docs/screenshot-done.png site/assets/
```
