# Security Policy

## Supported Versions

Only the latest published release tag in `BarsikPG/astero-browser` receives security patches and in-browser WinSparkle updates (`appcast.xml` verified via Ed25519).

| Version | Supported |
| ------- | --------- |
| 0.23.0.4 (and latest) | Yes |
| < 0.23.0.4 | Upgrade to latest |

## Reporting a Vulnerability

If you discover a security vulnerability in ASTERO Browser (Chromium integration, WinSparkle updater verification, installer, or WebUI surfaces):

1. Open a private GitHub Security Advisory at https://github.com/BarsikPG/astero-browser/security/advisories/new whenever possible instead of a public issue.
2. Include the ASTERO version (`chrome://settings/help`), minimal reproduction steps, and expected vs. observed behavior.
3. Initial acknowledgement is provided within 72 hours, and validated issues are patched cleanly in public commits and shipped through the automated GitHub Actions release pipeline.

## Build & Signing Integrity

- Every Windows release binary (`astero_*_x64-installer.exe`, `astero_*_x64-mini-installer.exe`, `astero_*_x64-windows.zip`, and `appcast.xml`) is built deterministically from public source in this repository via GitHub Actions (`main.yml`) without local binary injection.
- In-browser update payloads are cryptographically verified using an Ed25519 signature (`appcast.xml`) embedded in `flags.windows.gn` and verified by `helium_update_helper`.
