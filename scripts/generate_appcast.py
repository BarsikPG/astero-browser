# Copyright 2026 ASTERO Contributors
# You can use, redistribute, and/or modify this source code under
# the terms of the GPL-3.0 license that can be found in the LICENSE file.
"""Generate a signed WinSparkle appcast.xml for an ASTERO Windows release."""

from __future__ import annotations

import argparse
import base64
from email.utils import formatdate
import os
from pathlib import Path
import sys
from xml.sax.saxutils import escape


def sign_ed25519(payload_bytes: bytes, private_key_b64: str) -> str:
    """Return base64-encoded 64-byte raw Ed25519 signature of payload_bytes."""
    raw_key = base64.b64decode(private_key_b64.strip())
    if len(raw_key) != 32:
        raise ValueError(f"Expected 32-byte Ed25519 seed, got {len(raw_key)} bytes")

    try:
        from cryptography.hazmat.primitives.asymmetric.ed25519 import (
            Ed25519PrivateKey,
        )

        key = Ed25519PrivateKey.from_private_bytes(raw_key)
        sig = key.sign(payload_bytes)
        return base64.b64encode(sig).decode("ascii")
    except ImportError:
        import nacl.signing

        signing_key = nacl.signing.SigningKey(raw_key)
        signed = signing_key.sign(payload_bytes)
        return base64.b64encode(signed.signature).decode("ascii")


def build_appcast_xml(
    *,
    version: str,
    installer_url: str,
    ed_signature: str,
    file_length: int,
    release_notes_url: str,
    pub_date: str,
) -> str:
    """Build WinSparkle 0.9+ RSS appcast XML."""
    v = escape(version)
    url = escape(installer_url)
    sig = escape(ed_signature)
    notes = escape(release_notes_url)
    date_str = escape(pub_date)
    return (
        '<?xml version="1.0" encoding="utf-8"?>\n'
        '<rss version="2.0" xmlns:sparkle="http://www.andymatuschak.org/xml-namespaces/sparkle">\n'
        "  <channel>\n"
        "    <title>ASTERO Browser Updates</title>\n"
        f"    <link>{notes}</link>\n"
        "    <description>Official ASTERO Browser Windows x64 update feed.</description>\n"
        "    <language>en</language>\n"
        "    <item>\n"
        f"      <title>ASTERO v{v}</title>\n"
        f"      <pubDate>{date_str}</pubDate>\n"
        f'      <enclosure url="{url}"\n'
        f'                 sparkle:version="{v}"\n'
        f'                 sparkle:shortVersionString="{v}"\n'
        '                 sparkle:os="windows-x64"\n'
        f'                 sparkle:edSignature="{sig}"\n'
        f'                 length="{file_length}"\n'
        '                 type="application/octet-stream" />\n'
        "    </item>\n"
        "  </channel>\n"
        "</rss>\n"
    )


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", required=True, help="Release version, e.g. 0.23.0.3")
    parser.add_argument("--installer", required=True, type=Path, help="Path to x64 installer .exe")
    parser.add_argument("--output", required=True, type=Path, help="Output appcast.xml path")
    parser.add_argument(
        "--repo",
        default="BarsikPG/astero-browser",
        help="GitHub owner/repo slug",
    )
    parser.add_argument(
        "--private-key-env",
        default="WINSPARKLE_ED_PRIVATE_KEY",
        help="Environment variable holding base64-encoded 32-byte Ed25519 private seed",
    )
    args = parser.parse_args(argv)

    private_key_b64 = os.environ.get(args.private_key_env, "").strip()
    if not private_key_b64:
        raise RuntimeError(f"Environment variable {args.private_key_env} is empty or missing")

    installer_path: Path = args.installer
    if not installer_path.is_file():
        raise FileNotFoundError(f"Installer not found: {installer_path}")

    payload = installer_path.read_bytes()
    ed_signature = sign_ed25519(payload, private_key_b64)
    tag = f"v{args.version}"
    installer_url = (
        f"https://github.com/{args.repo}/releases/download/{tag}/{installer_path.name}"
    )
    release_notes_url = f"https://github.com/{args.repo}/releases/tag/{tag}"
    xml_content = build_appcast_xml(
        version=args.version,
        installer_url=installer_url,
        ed_signature=ed_signature,
        file_length=len(payload),
        release_notes_url=release_notes_url,
        pub_date=formatdate(usegmt=True),
    )
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(xml_content, encoding="utf-8", newline="\n")
    print(f"Wrote signed appcast to {args.output} ({len(payload)} bytes signed)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
