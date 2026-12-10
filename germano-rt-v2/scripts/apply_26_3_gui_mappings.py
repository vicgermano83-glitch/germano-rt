#!/usr/bin/env python3
"""Port the small, self-contained GUI layer from 1.21.4 to Minecraft 26.3.

This covers the deferred GUI extraction API only. It deliberately does not
translate world rendering, model/vertex pipelines, or Mixin targets.
"""
from __future__ import annotations

import re
import sys
from pathlib import Path


def replace_once(source: str, old: str, new: str, label: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"{label}: expected exactly one match, found {count}")
    return source.replace(old, new, 1)


def replace_at_least(source: str, old: str, new: str, minimum: int, label: str) -> str:
    count = source.count(old)
    if count < minimum:
        raise ValueError(f"{label}: expected at least {minimum} matches, found {count}")
    return source.replace(old, new)


def main() -> int:
    if len(sys.argv) != 2:
        print("usage: apply_26_3_gui_mappings.py <ported-java-root>", file=sys.stderr)
        return 2

    root = Path(sys.argv[1]).resolve()
    if not root.is_dir():
        print(f"Java source directory does not exist: {root}", file=sys.stderr)
        return 2

    gui_files = (
        "com/radiance/client/gui/ModuleAttributeScreen.java",
        "com/radiance/client/gui/RenderPipelineScreen.java",
        "com/radiance/client/gui/AttributeWidgetUtil.java",
        "com/radiance/client/gui/ShaderPackScreen.java",
        "com/radiance/client/gui/ShaderPackSettingsScreen.java",
        "com/radiance/client/util/CategoryVideoOptionEntry.java",
    )
    sources: dict[str, str] = {}
    for relative in gui_files:
        path = root / relative
        if not path.is_file():
            raise FileNotFoundError(f"Expected GUI source file is missing: {path}")
        sources[relative] = path.read_text(encoding="utf-8")

    # Rename the old immediate GUI canvas type in this isolated group.
    for relative, source in sources.items():
        if "GuiGraphics" not in source:
            raise ValueError(f"Expected GuiGraphics references in {relative}")
        sources[relative] = source.replace("GuiGraphics", "GuiGraphicsExtractor")

    # Screen entry points now collect deferred render state.
    screen_files = (
        "com/radiance/client/gui/ModuleAttributeScreen.java",
        "com/radiance/client/gui/RenderPipelineScreen.java",
        "com/radiance/client/gui/ShaderPackScreen.java",
        "com/radiance/client/gui/ShaderPackSettingsScreen.java",
    )
    for relative in screen_files:
        source = sources[relative]
        source = replace_once(
            source,
            "public void render(GuiGraphicsExtractor context, int mouseX, int mouseY, float delta)",
            "public void extractRenderState(GuiGraphicsExtractor context, int mouseX, int mouseY, float delta)",
            f"{relative} Screen render override",
        )
        super_render = "super.render(context, mouseX, mouseY, delta);"
        super_extract = "super.extractRenderState(context, mouseX, mouseY, delta);"
        if super_render in source:
            source = replace_once(
                source, super_render, super_extract, f"{relative} super render call"
            )
        elif relative != "com/radiance/client/gui/RenderPipelineScreen.java":
            raise ValueError(f"{relative}: expected Screen super render call")
        if "this.renderBackground(context, mouseX, mouseY, delta);" in source:
            source = source.replace(
                "this.renderBackground(context, mouseX, mouseY, delta);",
                "this.extractBackground(context, mouseX, mouseY, delta);",
            )
        sources[relative] = source

    # The video-options list entry is itself a Renderable in 26.3.
    relative = "com/radiance/client/util/CategoryVideoOptionEntry.java"
    sources[relative] = replace_once(
        sources[relative],
        "public void render(GuiGraphicsExtractor context, int index, int y, int x, int entryWidth,",
        "public void extractRenderState(GuiGraphicsExtractor context, int index, int y, int x, int entryWidth,",
        "CategoryVideoOptionEntry render method",
    )

    # Widget custom draw methods are now extraction hooks on AbstractWidget.
    relative = "com/radiance/client/gui/AttributeWidgetUtil.java"
    source = sources[relative]
    source = replace_at_least(
        source,
        "protected void renderWidget(GuiGraphicsExtractor context, int mouseX, int mouseY, float delta)",
        "protected void extractWidgetRenderState(GuiGraphicsExtractor context, int mouseX, int mouseY, float delta)",
        2,
        "custom AbstractWidget render hooks",
    )
    source = replace_at_least(
        source,
        "super.renderWidget(context, mouseX, mouseY, delta);",
        "super.extractWidgetRenderState(context, mouseX, mouseY, delta);",
        2,
        "custom AbstractWidget super hooks",
    )
    source = source.replace(
        "import net.minecraft.client.renderer.RenderType;",
        "import net.minecraft.client.renderer.RenderPipelines;",
    )
    source = source.replace("context.blit(RenderType::guiTextured,", "context.blit(RenderPipelines.GUI_TEXTURED,")
    source = source.replace("context.drawString(", "context.text(")
    source = source.replace("context.pose().pushPose();", "context.pose().pushMatrix();")
    source = source.replace("context.pose().popPose();", "context.pose().popMatrix();")
    source = source.replace(
        "context.pose().scale(GROUP_HEADER_SCALE, GROUP_HEADER_SCALE, 1f);",
        "context.pose().scale(GROUP_HEADER_SCALE, GROUP_HEADER_SCALE);",
    )
    old_tooltip = """context.renderTooltip(textRenderer, orderedLines, new AttributeTooltipPositioner(focus),
                mouseX, mouseY);"""
    new_tooltip = """context.tooltip(textRenderer,
                orderedLines.stream().map(ClientTooltipComponent::create).toList(),
                mouseX, mouseY, new AttributeTooltipPositioner(focus), null, false);"""
    source = replace_once(source, old_tooltip, new_tooltip, "attribute tooltip extraction")
    source = source.replace(
        "import net.minecraft.client.gui.Font;",
        "import net.minecraft.client.gui.Font;\nimport net.minecraft.client.gui.screens.inventory.tooltip.ClientTooltipComponent;",
    )
    sources[relative] = source

    # The large pipeline screen retains its custom selector draw helpers, but
    # delegates ordinary widgets through the 26.3 Renderable extraction hook.
    relative = "com/radiance/client/gui/RenderPipelineScreen.java"
    source = sources[relative]
    source = source.replace(
        "import com.radiance.mixin_related.extensions.vulkan_render_integration.IDrawContextExt;\n",
        "",
    )
    source = source.replace(
        "import net.minecraft.client.renderer.RenderType;",
        "import net.minecraft.client.renderer.RenderPipelines;",
    )
    source = source.replace("drawable.render(context, scaledMouseX, scaledMouseY, delta);",
                            "drawable.extractRenderState(context, scaledMouseX, scaledMouseY, delta);")
    source = source.replace("context.drawString(", "context.text(")
    source = source.replace("ctx.drawString(", "ctx.text(")
    source = source.replace("context.drawCenteredString(", "context.centeredText(")
    source = source.replace("context.fill(", "context.fill(")
    source = source.replace("context.blit(RenderType::guiTextured,", "context.blit(RenderPipelines.GUI_TEXTURED,")
    source = source.replace("context.pose().pushPose();", "context.pose().pushMatrix();")
    source = source.replace("context.pose().popPose();", "context.pose().popMatrix();")
    source = source.replace("context.pose().scale(GLOBAL_SCALE, GLOBAL_SCALE, 1f);",
                            "context.pose().scale(GLOBAL_SCALE, GLOBAL_SCALE);")
    source = source.replace(
        """context.pose().pushMatrix();
                context.pose().translate(0, 0, 200);
                activeSelector.render(context, scaledMouseX, scaledMouseY);
                context.pose().popMatrix();""",
        """context.nextStratum();
                activeSelector.render(context, scaledMouseX, scaledMouseY);""",
    )
    source = source.replace(
        """context.pose().pushMatrix();
                context.pose().translate(0, 0, 200);
                activePresetSelector.render(context, scaledMouseX, scaledMouseY);
                context.pose().popMatrix();""",
        """context.nextStratum();
                activePresetSelector.render(context, scaledMouseX, scaledMouseY);""",
    )
    bezier_start = "    private void drawBezier(GuiGraphicsExtractor ctx, int x1, int y1, int x2, int y2, int color) {"
    bezier_end = "\n    private void drawConnections(GuiGraphicsExtractor context) {"
    start = source.find(bezier_start)
    end = source.find(bezier_end, start + len(bezier_start))
    if start < 0 or end < 0:
        raise ValueError("RenderPipelineScreen Bezier method boundary was not found")
    bezier = """    private void drawBezier(GuiGraphicsExtractor ctx, int x1, int y1, int x2, int y2, int color) {
        int segments = 32;
        float ctrlOffset = Math.abs(x2 - x1) * 0.5f;
        for (int i = 0; i <= segments; i++) {
            float t = i / (float) segments;
            float invT = 1.0f - t;
            float b0 = invT * invT * invT;
            float b1 = 3.0f * invT * invT * t;
            float b2 = 3.0f * invT * t * t;
            float b3 = t * t * t;
            int x = Math.round(b0 * x1 + b1 * (x1 + ctrlOffset)
                + b2 * (x2 - ctrlOffset) + b3 * x2);
            int y = Math.round(b0 * y1 + b1 * y1 + b2 * y2 + b3 * y2);
            ctx.fill(x - 1, y - 1, x + 2, y + 2, color);
        }
    }
"""
    source = source[:start] + bezier + source[end:]
    sources[relative] = source

    # The video-options header entry also uses the deferred GUI text API.
    relative = "com/radiance/client/util/CategoryVideoOptionEntry.java"
    sources[relative] = sources[relative].replace("context.drawString(", "context.text(")

    # Tooltip extraction in the shader-pack screen now consumes tooltip parts.
    relative = "com/radiance/client/gui/ShaderPackScreen.java"
    source = sources[relative]
    source = source.replace("context.drawCenteredString(", "context.centeredText(")
    old_tooltip = "context.renderTooltip(this.font, hoveredTooltip, mouseX, mouseY);"
    new_tooltip = """context.tooltip(this.font,
                List.of(ClientTooltipComponent.create(hoveredTooltip.getVisualOrderText())),
                mouseX, mouseY, DefaultTooltipPositioner.INSTANCE, null, false);"""
    source = replace_once(source, old_tooltip, new_tooltip, "shader pack tooltip extraction")
    source = source.replace(
        "import net.minecraft.client.gui.GuiGraphicsExtractor;",
        "import net.minecraft.client.gui.GuiGraphicsExtractor;\nimport net.minecraft.client.gui.screens.inventory.tooltip.ClientTooltipComponent;\nimport net.minecraft.client.gui.screens.inventory.tooltip.DefaultTooltipPositioner;",
    )
    source = replace_once(
        source,
        "public void render(GuiGraphicsExtractor context,",
        "public void extractRenderState(GuiGraphicsExtractor context,",
        "shader pack list entry render method",
    )
    sources[relative] = source

    # All text calls made on the new extractor use text()/centeredText().
    relative = "com/radiance/client/gui/ModuleAttributeScreen.java"
    source = sources[relative].replace("context.drawString(", "context.text(")
    sources[relative] = source
    relative = "com/radiance/client/gui/ShaderPackSettingsScreen.java"
    source = sources[relative].replace("context.drawString(", "context.text(")
    sources[relative] = source

    for relative, source in sources.items():
        path = root / relative
        path.write_text(source, encoding="utf-8")

    print(
        "Migrated six Germano RTX GUI sources to GuiGraphicsExtractor, "
        "deferred Screen/Renderable hooks, and 2D pose-stack APIs."
    )
    print(
        "Updated custom widget extraction, text/tooltip calls, texture blits, "
        "and the pipeline-screen connector curve drawing."
    )
    print(
        "World-renderer and OpenGL/Vulkan backend mixins were not altered by this script."
    )
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, ValueError) as error:
        print(f"GUI migration failed: {error}", file=sys.stderr)
        raise SystemExit(1)
