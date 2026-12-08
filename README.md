# ASTERO Browser

**"ASTERO — your data is as unreachable as the stars."**

A fast, minimalist, privacy-first native C++ fork of **Chromium 159** for Windows x64 — built cleanly from source with zero extension hacks, zero Google telemetry, native OS language detection, and a crisp monochrome interface.

## Highlights
- **True Native C++ Branding:** Built directly into Chromium (`ASTERO` product identity, `astero://` internal protocol, custom monochrome vector and raster icons, unique Windows AppID / ProgIDs `AsteroHTM` & `AsteroPDF`, and a native Windows NSIS installer with Start Menu, Windows Search, and Default Browser registration).
- **Automatic OS Language Detection:** Automatically matches your operating system language across all menus, settings, history, tabs, date/time formatting, and the native New Tab Page (70+ languages supported out of the box).
- **Native Start Page (`astero://newtab`):** Compiled directly into Chromium WebUI — instant offline deep-space backdrop (auto-adapting to dark/light mode), bold Safari-inspired clock, clean frosted search bar, native Quick-Dial shortcuts, and zero "Customize Chromium" footer nags.
- **Smooth History (`astero://history`, `Ctrl+H`):** Refined rounded cards, clean typography, and smooth hover transitions.
- **Privacy & Performance Built In:**
  - Native built-in **uBlock Origin** component
  - Canvas & audio anti-fingerprinting noise protection
  - Aggressive tab freezing (**Hyper-Sleep RAM Saver**) & lazy session restore
  - Bookmarks bar enabled by default
  - Full web compatibility: native Google & YouTube sign-in, H.264/HEVC/AAC codecs, and Widevine DRM

## Cloud Build via GitHub Actions
1. Push changes to `main` — **Validate ASTERO C++ patch series** automatically verifies patch integrity in ~15 seconds.
2. Open **Actions → Build ASTERO Browser (Windows x64) → Run workflow** (`windows-2025`, multi-stage auto-resume build).
3. Finished binaries are automatically published to **Releases** and **Workflow Artifacts**:
   - `astero_*_x64-installer.exe` — Standard Windows installer
   - `astero_*_x64-mini-installer.exe` — Silent Chromium installer
   - `astero_*_x64-windows.zip` — Portable Windows x64 archive

## License & Credits
Licensed under **GPL-3.0** (see [LICENSE](LICENSE)).

Built on top of open-source work from [Chromium](https://chromium.googlesource.com/chromium/src), [ungoogled-chromium](https://github.com/ungoogled-software/ungoogled-chromium), [Helium](https://github.com/imputnet/helium-windows), and [uBlock Origin](https://github.com/gorhill/uBlock).
