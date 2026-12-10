#!/usr/bin/env python3
# -*- coding: utf-8 -*-

# Copyright 2026 ASTERO Browser Authors
# Licensed under the terms of the GPL-3.0 license found in the LICENSE file.
"""Refresh ASTERO WebUI patches inside a resumed Chromium build checkpoint.

When resuming from a previous workflow run's build checkpoint, this script
updates only the four ASTERO WebUI source files (NTP CSS/TS and History CSS)
in-place so Ninja/Siso re-runs only WebUI lint/TS targets without invalidating
tens of thousands of already-compiled C++ object files.
"""

import pathlib
import sys

ROOT_DIR = pathlib.Path(__file__).resolve().parent.parent
HELIUM_REPO = ROOT_DIR / 'helium-chromium'
DEFAULT_SOURCE_TREE = ROOT_DIR / 'build' / 'src'

sys.path.insert(0, str(HELIUM_REPO / 'devutils'))
from third_party import unidiff  # noqa: E402


def apply_unidiff_file(original_text: str, patched_file) -> str:
    """Apply a single unidiff PatchedFile cleanly to text (exact context match)."""
    lines = original_text.splitlines(keepends=True)
    for hunk in reversed(patched_file):
        start_idx = hunk.source_start - 1
        src_lines = []
        dst_lines = []
        for line in hunk:
            if line.is_context:
                src_lines.append(line.value)
                dst_lines.append(line.value)
            elif line.is_removed:
                src_lines.append(line.value)
            elif line.is_added:
                dst_lines.append(line.value)
        actual = lines[start_idx:start_idx + len(src_lines)]
        if actual != src_lines:
            raise RuntimeError(
                f'Hunk mismatch in {patched_file.path} at line {hunk.source_start}:\n'
                f'Expected: {src_lines[:4]!r}\n'
                f'Actual:   {actual[:4]!r}'
            )
        lines[start_idx:start_idx + len(src_lines)] = dst_lines
    return ''.join(lines)


def load_patch_map(patch_path: pathlib.Path) -> dict:
    patch_set = unidiff.PatchSet(patch_path.read_text(encoding='utf-8'))
    return {pf.path: pf for pf in patch_set}


def refresh_app_css(src_tree: pathlib.Path, ntp_patches: dict) -> None:
    rel = 'chrome/browser/resources/new_tab_page/app.css'
    target = src_tree / rel
    text = target.read_text(encoding='utf-8')
    if ('padding-top: var(--ntp-one-google-bar-height);' not in text
            and '#ffffff' not in text
            and 'justify-content: flex-start;' in text):
        print(f'[refresh] {rel}: already up-to-date')
        return

    marker = '\n/* ASTERO Native Start Page (compiled directly into Chromium WebUI) */\n'
    idx = text.find(marker)
    if idx == -1:
        raise RuntimeError(f'Could not find previous ASTERO block marker in {rel}')

    base_text = text[:idx]
    updated = apply_unidiff_file(base_text, ntp_patches[rel])
    target.write_text(updated, encoding='utf-8', newline='\n')
    print(f'[refresh] {rel}: updated cleanly ({len(updated)} bytes)')


def refresh_app_ts(src_tree: pathlib.Path) -> None:
    rel = 'chrome/browser/resources/new_tab_page/app.ts'
    target = src_tree / rel
    text = target.read_text(encoding='utf-8')
    replacement = (
        "      const searchBase = ['https://www.', 'google', '.com/search?q='].join('');\n"
        "      target = `${searchBase}${encodeURIComponent(raw)}`;\n"
    )
    if replacement in text:
        print(f'[refresh] {rel}: already up-to-date')
        return

    old_variants = (
        "      target = `https://www.9oo91e.qjz9zk/search?q=${encodeURIComponent(raw)}`;\n",
        "      target = `https://www.google.com/search?q=${encodeURIComponent(raw)}`;\n",
    )
    for old_line in old_variants:
        if old_line in text:
            updated = text.replace(old_line, replacement, 1)
            target.write_text(updated, encoding='utf-8', newline='\n')
            print(f'[refresh] {rel}: fixed NTP search URL cleanly')
            return

    raise RuntimeError(f'Expected ASTERO search URL line not found in {rel}')


def refresh_history_css(src_tree: pathlib.Path, hist_patches: dict) -> None:
    specs = (
        (
            'chrome/browser/resources/history/shared_vars.css',
            '\n/* ASTERO Safari/Brave smooth History spacing vars */\n',
            '--cr-card-border-radius: 14px;',
        ),
        (
            'chrome/browser/resources/history/history_item.css',
            '\n/* ASTERO Safari/Brave smooth History typography and row transitions */\n',
            "font-family: 'SF Pro Text'",
        ),
    )
    for rel, old_marker, new_sentinel in specs:
        target = src_tree / rel
        text = target.read_text(encoding='utf-8')
        idx = text.find(old_marker)
        if idx == -1 and new_sentinel in text:
            print(f'[refresh] {rel}: already up-to-date')
            continue
        if idx == -1:
            raise RuntimeError(f'Could not find previous ASTERO block marker in {rel}')
        base_text = text[:idx]
        updated = apply_unidiff_file(base_text, hist_patches[rel])
        target.write_text(updated, encoding='utf-8', newline='\n')
        print(f'[refresh] {rel}: updated cleanly ({len(updated)} bytes)')


def main() -> None:
    src_tree = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else DEFAULT_SOURCE_TREE
    if not (src_tree / 'BUILD.gn').exists():
        raise RuntimeError(f'Chromium source tree not found at {src_tree}')

    ntp_patches = load_patch_map(
        HELIUM_REPO / 'patches' / 'helium' / 'ui' / 'astero-new-tab-page.patch')
    hist_patches = load_patch_map(
        HELIUM_REPO / 'patches' / 'helium' / 'ui' / 'astero-history-style.patch')

    refresh_app_css(src_tree, ntp_patches)
    refresh_app_ts(src_tree)
    refresh_history_css(src_tree, hist_patches)
    print('[refresh] All ASTERO WebUI files verified and refreshed.')


if __name__ == '__main__':
    main()
