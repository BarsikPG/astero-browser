#!/usr/bin/env python3
# -*- coding: utf-8 -*-

# Copyright 2026 ASTERO Browser Authors
# Licensed under the terms of the GPL-3.0 license found in the LICENSE file.
"""Download and SHA-256 verify the official sing-box core for ASTERO Shield VPN."""

from __future__ import annotations

import argparse
import hashlib
import io
import os
import pathlib
import sys
import time
import urllib.request
import zipfile

SINGBOX_VERSION = '1.14.9'
SINGBOX_ZIP_URL = (
    f'https://github.com/SagerNet/sing-box/releases/download/'
    f'v{SINGBOX_VERSION}/sing-box-{SINGBOX_VERSION}-windows-amd64.zip'
)
SINGBOX_ZIP_SHA256 = (
    '51fe912f6b357aca1863a747e9e521603c922fdc1557eecbef5f1271186c76f1'
)
SINGBOX_EXE_SHA256 = (
    '3b05bed4dcbfcaf2cea3de786486d8bcc0354582b104a31db67c3a7c27ff9b2c'
)
SHIELD_CORE_FILENAME = 'astero_shield_core.exe'


def _sha256_file(path: pathlib.Path) -> str:
    digest = hashlib.sha256()
    with path.open('rb') as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b''):
            digest.update(chunk)
    return digest.hexdigest().lower()


def _download_bytes(url: str, attempts: int = 3) -> bytes:
    last_err: Exception | None = None
    for attempt in range(1, attempts + 1):
        try:
            req = urllib.request.Request(
                url,
                headers={'User-Agent': 'ASTERO-Build/1.0'},
            )
            with urllib.request.urlopen(req, timeout=120) as resp:
                return resp.read()
        except Exception as exc:  # noqa: BLE001
            last_err = exc
            if attempt < attempts:
                print(
                    f'[shield-core] download attempt {attempt}/{attempts} failed: {exc}; retrying...'
                )
                time.sleep(3 * attempt)
    raise RuntimeError(f'Failed to download {url}: {last_err}')


def ensure_shield_core(out_dir: pathlib.Path) -> pathlib.Path:
    """Ensure verified astero_shield_core.exe exists in out_dir."""
    out_dir.mkdir(parents=True, exist_ok=True)
    target = out_dir / SHIELD_CORE_FILENAME
    if target.is_file() and _sha256_file(target) == SINGBOX_EXE_SHA256:
        print(f'[shield-core] {target}: already verified (sing-box v{SINGBOX_VERSION})')
        return target

    print(f'[shield-core] Fetching sing-box v{SINGBOX_VERSION} ({SINGBOX_ZIP_URL})...')
    zip_bytes = _download_bytes(SINGBOX_ZIP_URL)
    zip_hash = hashlib.sha256(zip_bytes).hexdigest().lower()
    if zip_hash != SINGBOX_ZIP_SHA256:
        raise RuntimeError(
            f'sing-box ZIP SHA-256 mismatch: expected {SINGBOX_ZIP_SHA256}, got {zip_hash}'
        )

    exe_bytes: bytes | None = None
    with zipfile.ZipFile(io.BytesIO(zip_bytes)) as archive:
        for member in archive.namelist():
            if member.lower().endswith('/sing-box.exe') or member.lower() == 'sing-box.exe':
                exe_bytes = archive.read(member)
                break
    if exe_bytes is None:
        raise RuntimeError('sing-box.exe not found inside release ZIP')

    exe_hash = hashlib.sha256(exe_bytes).hexdigest().lower()
    if exe_hash != SINGBOX_EXE_SHA256:
        raise RuntimeError(
            f'sing-box.exe SHA-256 mismatch: expected {SINGBOX_EXE_SHA256}, got {exe_hash}'
        )

    tmp_path = target.with_suffix('.exe.tmp')
    tmp_path.write_bytes(exe_bytes)
    os.replace(tmp_path, target)
    print(
        f'[shield-core] Installed {target} ({len(exe_bytes)} bytes, SHA-256 verified)'
    )
    return target


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        '--out-dir',
        type=pathlib.Path,
        default=pathlib.Path(__file__).resolve().parent.parent / 'build' / 'src' / 'out' / 'Default',
        help='Chromium build output directory (default: build/src/out/Default)',
    )
    args = parser.parse_args(argv)
    ensure_shield_core(args.out_dir)
    return 0


if __name__ == '__main__':
    sys.exit(main())
