#!/usr/bin/env python3

"""Apply AloeCodi product naming to staged gettext catalogs.

Message ids remain unchanged because they are lookup keys compiled into Kodi.
For English catalogs, branded message ids receive an AloeCodi msgstr override.
For translated catalogs, only existing translations are updated. Upstream
foundation/team/website attribution is deliberately preserved.
"""

from __future__ import annotations

import argparse
import ast
from pathlib import Path


ATTRIBUTION_MARKERS = ("Kodi Foundation", "Kodi.tv", "Team Kodi", "Kodi 基金会")


def decode_po_string(line: str) -> str:
    _, value = line.split(" ", 1)
    return ast.literal_eval(value)


def encode_po_string(prefix: str, value: str) -> str:
    escaped = value.replace("\\", "\\\\").replace('"', '\\"')
    return f'{prefix} "{escaped}"\n'


def is_product_reference(value: str) -> bool:
    return "Kodi" in value and not any(marker in value for marker in ATTRIBUTION_MARKERS)


def rebrand_english(lines: list[str]) -> list[str]:
    branded_message = ""
    output: list[str] = []
    for line in lines:
        if line.startswith("msgid "):
            message = decode_po_string(line)
            branded_message = message.replace("Kodi", "AloeCodi") if is_product_reference(message) else ""
        elif line == 'msgstr ""\n' and branded_message:
            line = encode_po_string("msgstr", branded_message)
            branded_message = ""
        output.append(line)
    return output


def rebrand_translation(lines: list[str]) -> list[str]:
    output: list[str] = []
    for line in lines:
        if line.startswith("msgstr ") and "Kodi" in line and not any(
            marker in line for marker in ATTRIBUTION_MARKERS
        ):
            line = line.replace("Kodi", "AloeCodi")
        output.append(line)
    return output


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--english", action="store_true")
    parser.add_argument("catalogs", nargs="+")
    args = parser.parse_args()

    for catalog_name in args.catalogs:
        catalog = Path(catalog_name)
        lines = catalog.read_text(encoding="utf-8").splitlines(keepends=True)
        transformed = rebrand_english(lines) if args.english else rebrand_translation(lines)
        catalog.write_text("".join(transformed), encoding="utf-8")


if __name__ == "__main__":
    main()
