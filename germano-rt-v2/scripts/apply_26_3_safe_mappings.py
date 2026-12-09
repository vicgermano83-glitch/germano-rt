#!/usr/bin/env python3
"""Apply only verified, mechanical source-name changes for Minecraft 26.3.

This deliberately does not attempt to translate renderer APIs such as
MultiBufferSource, RenderStateShard, or the old immediate-mode render hooks.
Those require a semantic port and are documented in docs/PORTING_26.3.md.
"""
from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

# Replace the standalone type/class name, but do not mutate method names such as
# getResourceLocationNamespace() from third-party integrations.
RESOURCE_LOCATION_TOKEN = re.compile(
    r"(?<![A-Za-z0-9_$])ResourceLocation(?![A-Za-z0-9_$])"
)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("source_dir", type=Path, help="Root of the migrated Java source tree")
    args = parser.parse_args()

    root = args.source_dir.resolve()
    if not root.is_dir():
        print(f"Java source directory does not exist: {root}", file=sys.stderr)
        return 2

    files_changed = 0
    replacements = 0
    for java_file in sorted(root.rglob("*.java")):
        original = java_file.read_text(encoding="utf-8")
        updated, count = RESOURCE_LOCATION_TOKEN.subn("Identifier", original)
        if count:
            java_file.write_text(updated, encoding="utf-8")
            files_changed += 1
            replacements += count

    if replacements == 0:
        print("No ResourceLocation references found; refusing a silent no-op.", file=sys.stderr)
        return 1

    print(
        "Applied verified 26.3 rename: "
        f"ResourceLocation -> Identifier ({replacements} references in {files_changed} Java files)."
    )
    print("No renderer API signatures or mixin injection targets were guessed or rewritten.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
