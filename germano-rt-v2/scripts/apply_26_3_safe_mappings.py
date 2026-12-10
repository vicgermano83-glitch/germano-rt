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

# Verified 26.3 package moves from the RenderPearl migration primer.
PACKAGE_MAPPINGS = (
    (
        "com.mojang.blaze3d.vertex.VertexFormat",
        "com.mojang.renderpearl.api.vertex.VertexFormat",
    ),
    (
        "net.minecraft.client.renderer.RenderType",
        "net.minecraft.client.renderer.rendertype.RenderType",
    ),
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
    package_counts = {old: 0 for old, _ in PACKAGE_MAPPINGS}
    for java_file in sorted(root.rglob("*.java")):
        original = java_file.read_text(encoding="utf-8")
        updated, count = RESOURCE_LOCATION_TOKEN.subn("Identifier", original)
        if count:
            replacements += count
        for old_package, new_package in PACKAGE_MAPPINGS:
            package_count = updated.count(old_package)
            if package_count:
                updated = updated.replace(old_package, new_package)
                package_counts[old_package] += package_count
        if updated != original:
            java_file.write_text(updated, encoding="utf-8")
            files_changed += 1

    if any(count == 0 for count in package_counts.values()):
        print(
            f"Expected verified RenderPearl package moves were not found: {package_counts}",
            file=sys.stderr,
        )
        return 1

    if replacements == 0:
        print("No ResourceLocation references found; refusing a silent no-op.", file=sys.stderr)
        return 1

    # OptionEnum was removed from the current client API. These Radiance enums
    # keep their helper methods for source compatibility, but no longer
    # implement the removed vanilla interface.
    enum_files = (
        "DLSSMode.java",
        "DenoiserMode.java",
        "UpscalerQuality.java",
        "UpscalerType.java",
    )
    enum_changes = 0
    option_dir = root / "com" / "radiance" / "client" / "option"
    for enum_name in enum_files:
        enum_path = option_dir / enum_name
        if not enum_path.is_file():
            print(f"Expected option enum is missing: {enum_path}", file=sys.stderr)
            return 2
        enum_source = enum_path.read_text(encoding="utf-8")
        transformations = (
            ("import net.minecraft.util.OptionEnum;\n", ""),
            ("implements OptionEnum, StringRepresentable", "implements StringRepresentable"),
            ("    @Override\n    public int getId()", "    public int getId()"),
            ("    @Override\n    public String getKey()", "    public String getKey()"),
        )
        for old, new in transformations:
            if enum_source.count(old) != 1:
                print(
                    f"Unexpected OptionEnum source shape in {enum_path}: expected one {old!r}",
                    file=sys.stderr,
                )
                return 1
            enum_source = enum_source.replace(old, new, 1)
            enum_changes += 1
        enum_path.write_text(enum_source, encoding="utf-8")

    # Minecraft screen management moved from Minecraft.setScreen to Gui.setScreen.
    settings_screen = root / "com" / "radiance" / "client" / "gui" / "ShaderPackSettingsScreen.java"
    if not settings_screen.is_file():
        print(f"Expected settings screen is missing: {settings_screen}", file=sys.stderr)
        return 2
    screen_source = settings_screen.read_text(encoding="utf-8")
    old_screen_call = "Minecraft.getInstance().setScreen(parent);"
    new_screen_call = "Minecraft.getInstance().gui.setScreen(parent);"
    if screen_source.count(old_screen_call) == 1:
        screen_source = screen_source.replace(old_screen_call, new_screen_call, 1)
        settings_screen.write_text(screen_source, encoding="utf-8")
    elif screen_source.count(new_screen_call) != 1:
        print("Unexpected ShaderPackSettingsScreen screen-navigation call.", file=sys.stderr)
        return 1

    print(
        "Removed obsolete OptionEnum linkage from four option enums "
        f"({enum_changes} verified source transformations); kept their helper methods."
    )
    print("Migrated ShaderPackSettingsScreen to Minecraft.gui.setScreen.")


    print(
        "Applied verified 26.3 rename: "
        f"ResourceLocation -> Identifier ({replacements} references in {files_changed} Java files)."
    )
    print(
        "Applied verified RenderPearl package moves: "
        f"{package_counts}."
    )
    print("No renderer API signatures or mixin injection targets were guessed or rewritten.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
