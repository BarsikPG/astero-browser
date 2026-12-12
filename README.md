# ASTERO Browser

**"ASTERO — your data is as unreachable as the stars."**

A fast, minimalist, privacy-first native C++ fork of **Chromium 159** for Windows x64 — built cleanly from public source with zero extension hacks, zero Google telemetry, vertical sidebar tabs, and an offline cosmic workspace.

## Highlights (`v0.23.0.5`)
- **Native Isolated Sessions & Per-Session Proxies (`Alt+S`):** Built-in multi-account Container Sessions with completely isolated cookies, localStorage, IndexedDB, cache, ServiceWorkers, TLS session tickets, and optional **per-session HTTP/HTTPS/SOCKS5 proxies** (with automatic `http://user:pass@host:port` proxy auth and live proxy switching without restart). Includes 1-click **Temporary Disposable Sessions**, color-coded tab indicator bars, and right-click menus on tabs, links, and the app menu.
- **Full Per-Session Anti-Fingerprinting & Privacy Shield:** Deterministic per-session noise seeds for **Canvas**, **WebAudio**, **`navigator.hardwareConcurrency`**, **`getClientRects` / `getBoundingClientRect`**, and **`Canvas::measureText`** (consistent across reloads inside each session, distinct between sessions), plus **WebRTC IP leak lockout (`disable_non_proxied_udp`)**, **HTTPS-First balanced mode**, third-party cookie blocking, **Global Privacy Control (`Sec-GPC: 1`)**, **DNT**, **1-click Fingerprint Seed Rotation**, and component **uBlock Origin** with cookie-banner, annoyance, and URL-tracking protection.
- **Non-Chrome Native UX:** Vertical collapsible sidebar tabs (`236px` spacious default), centered domain-only URL pill (`kHeliumMinimalLocationBar`), frosted macOS/Safari-inspired deep-space Settings UI (`chrome://settings`), and smooth Safari-style tab & history transitions.
- **Native In-Browser Auto-Updates:** Integrated **WinSparkle** updater with **Ed25519**-signed `appcast.xml` feeds (`Settings → About ASTERO`, top-right Update pill chip, and 1-click **Update ASTERO** Start Page dock shortcut).
- **ASTERO AI Navigator (`Alt+A`):** Optional frosted slide-over assistant on `astero://newtab` supporting **Ollama (Local)** by default plus user-supplied API keys (**Gemini**, **OpenAI**, **OpenRouter**), quick prompt chips, and **1-click disable** (zero network requests and zero RAM when turned off).
- **Cosmic Space Start Page:** Live OS-locale clock with `24h / 12h` toggle, 4 space themes (**Deep Space**, **Nebula**, **Obsidian**, **Aurora**), quick navigation dock, active session indicator pill, and adaptive light/dark styling.
- **Full Compatibility & OS Language Matching:** Native Google & YouTube sign-in, H.264/HEVC/AAC codecs, Widevine DRM, and automatic UI matching for 70+ OS languages.

## Cloud Build via GitHub Actions
1. Push changes to `main` — **Validate ASTERO C++ patch series** automatically checks patch and domain-substitution sanity in ~15 seconds.
2. Run **Actions → Build ASTERO Browser (Windows x64)** (`windows-2025`, multi-stage auto-resume from warm checkpoints).
3. Finished binaries and the Ed25519-signed `appcast.xml` are published directly to **Releases**:
   - `astero_*_x64-installer.exe` — Standard Windows installer (Start Menu, Windows Search, Default Browser, WinSparkle registration).
   - `astero_*_x64-mini-installer.exe` — Silent Chromium installer used by in-browser auto-updates.
   - `astero_*_x64-windows.zip` — Portable Windows x64 archive.

## Code Signing Policy

Free code signing provided by [SignPath.io](https://about.signpath.io/), certificate by [SignPath Foundation](https://signpath.org/) *(application in preparation — release installers are currently Ed25519-signed for in-browser updates while Authenticode signing onboarding is completed)*.

- **Committers & Reviewers:** Project Maintainer (`BarsikPG`).
- **Build Provenance:** All official Windows binaries are built solely from public commits on `main` via GitHub Actions (`.github/workflows/main.yml`) — never uploaded from developer workstations.
- **Update Verification:** Every `appcast.xml` enclosure is verified by `WinSparkle` and `helium_update_helper` against the Ed25519 public key in `flags.windows.gn`.
- **Privacy Policy:** ASTERO Browser collects zero telemetry, zero analytics, and zero crash uploads.

## License & Credits
Licensed under **GPL-3.0** (see [LICENSE](LICENSE)). For vulnerability reporting and security practices, see [SECURITY.md](SECURITY.md).

Built on top of open-source work from [Chromium](https://chromium.googlesource.com/chromium/src), [ungoogled-chromium](https://github.com/ungoogled-software/ungoogled-chromium), [Helium](https://github.com/imputnet/helium-windows), and [uBlock Origin](https://github.com/gorhill/uBlock).
