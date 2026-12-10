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
    # Module attribute screen: use SDL mouse event records and the GUI screen manager.
    relative = "com/radiance/client/gui/ModuleAttributeScreen.java"
    source = sources[relative]
    source = source.replace(
        "import net.minecraft.client.gui.GuiGraphicsExtractor;",
        "import net.minecraft.client.gui.GuiGraphicsExtractor;\nimport net.minecraft.client.input.MouseButtonEvent;",
    )
    source = source.replace(
        "Minecraft.getInstance().setScreen(parent);",
        "Minecraft.getInstance().gui.setScreen(parent);",
    )
    source = replace_once(
        source,
        "public boolean mouseClicked(double mouseX, double mouseY, int button) {",
        "public boolean mouseClicked(MouseButtonEvent event, boolean doubleClick) {\n"
        "        double mouseX = event.x();\n        double mouseY = event.y();\n"
        "        int button = event.button();",
        "ModuleAttributeScreen mouseClicked event",
    )
    source = source.replace(
        "super.mouseClicked(mouseX, mouseY, button);",
        "super.mouseClicked(event, doubleClick);",
    )
    source = replace_once(
        source,
        "public boolean mouseDragged(double mouseX, double mouseY, int button, double deltaX,\n"
        "        double deltaY) {",
        "public boolean mouseDragged(MouseButtonEvent event, double deltaX, double deltaY) {\n"
        "        double mouseY = event.y();\n        int button = event.button();",
        "ModuleAttributeScreen mouseDragged event",
    )
    source = source.replace(
        "super.mouseDragged(mouseX, mouseY, button, deltaX, deltaY);",
        "super.mouseDragged(event, deltaX, deltaY);",
    )
    source = replace_once(
        source,
        "public boolean mouseReleased(double mouseX, double mouseY, int button) {",
        "public boolean mouseReleased(MouseButtonEvent event) {\n"
        "        int button = event.button();",
        "ModuleAttributeScreen mouseReleased event",
    )
    source = source.replace(
        "super.mouseReleased(mouseX, mouseY, button);",
        "super.mouseReleased(event);",
    )
    # SDL3 numbers mouse buttons from 1; right is 3 (middle remains 2).
    source = re.sub(
        r"button\s*(==|!=)\s*([01])",
        lambda m: f"button {m.group(1)} " + ({"0": "1", "1": "3"}[m.group(2)]),
        source,
    )
    sources[relative] = source

    # The shader-pack screen and its list entries use the SDL events too.
    relative = "com/radiance/client/gui/ShaderPackScreen.java"
    source = sources[relative]
    source = source.replace(
        "import net.minecraft.client.gui.GuiGraphicsExtractor;",
        "import net.minecraft.client.gui.GuiGraphicsExtractor;\nimport net.minecraft.client.input.MouseButtonEvent;",
    )
    source = source.replace(
        "Minecraft.getInstance().setScreen(",
        "Minecraft.getInstance().gui.setScreen(",
    )
    source = source.replace(
        "formatting.isColor()",
        "formatting.getColor() != null",
    )
    source = replace_once(
        source,
        "public boolean mouseClicked(double mouseX, double mouseY, int button) {\n"
        "            ShaderPackEntry entry = this.getEntryAtPosition(mouseX, mouseY);",
        "public boolean mouseClicked(MouseButtonEvent event, boolean doubleClick) {\n"
        "            ShaderPackEntry entry = this.getEntryAtPosition(event.x(), event.y());",
        "ShaderPackListWidget mouseClicked event",
    )
    source = source.replace(
        "super.mouseClicked(mouseX, mouseY, button);",
        "super.mouseClicked(event, doubleClick);",
    )
    source = replace_once(
        source,
        "public void extractRenderState(GuiGraphicsExtractor context,\n"
        "                               int index,\n"
        "                               int y,\n"
        "                               int x,\n"
        "                               int entryWidth,\n"
        "                               int entryHeight,\n"
        "                               int mouseX,\n"
        "                               int mouseY,\n"
        "                               boolean hovered,\n"
        "                               float tickDelta) {",
        "public void extractContent(GuiGraphicsExtractor context, int mouseX, int mouseY,\n"
        "                               boolean hovered, float tickDelta) {",
        "ShaderPackEntry extractContent method",
    )
    source = source.replace(
        "ShaderPackListWidget.this.width / 2,\n"
        "                    y + entryHeight / 2 - 9 / 2,",
        "getContentXMiddle(),\n"
        "                    getContentY() + getContentHeight() / 2 - 9 / 2,",
    )
    source = replace_once(
        source,
        "public boolean mouseClicked(double mouseX, double mouseY, int button) {\n"
        "                if (!Pipeline.isShaderPackSelectable(this.choice))",
        "public boolean mouseClicked(MouseButtonEvent event, boolean doubleClick) {\n"
        "                if (!Pipeline.isShaderPackSelectable(this.choice))",
        "ShaderPackEntry mouseClicked event",
    )
    source = source.replace(
        "super.mouseClicked(mouseX, mouseY, button);",
        "super.mouseClicked(event, doubleClick);",
    )
    sources[relative] = source

    # The pipeline editor scales both pointer positions and forwarded events.
    relative = "com/radiance/client/gui/RenderPipelineScreen.java"
    source = sources[relative]
    source = replace_once(
        source,
        "if (super.mouseDragged(mouseX, mouseY, button, deltaX / GLOBAL_SCALE,\n"
        "            deltaY / GLOBAL_SCALE)) {",
        "if (super.mouseDragged(scaledEvent, deltaX / GLOBAL_SCALE,\n"
        "            deltaY / GLOBAL_SCALE)) {",
        "RenderPipelineScreen scaled mouseDragged forwarding",
    )
    source = source.replace(
        "        mouseX /= GLOBAL_SCALE;\n        mouseY /= GLOBAL_SCALE;\n\n"
        "        if (mode == Mode.PRESET) {",
        "        if (mode == Mode.PRESET) {",
    )
    source = re.sub(
        r"button\s*(==|!=)\s*([01])",
        lambda m: f"button {m.group(1)} " + ({"0": "1", "1": "3"}[m.group(2)]),
        source,
    )
    sources[relative] = source

    # CycleableValueSet supplies the current vanilla implementation of the
    # button factory. The old custom override duplicated the removed builder API.
    relative = "com/radiance/client/gui/PotentialValuesBasedCallbacksNoValue.java"
    optional_path = root / relative
    if not optional_path.is_file():
        raise FileNotFoundError(f"Expected cycle value set source is missing: {optional_path}")
    optional_source = optional_path.read_text(encoding="utf-8")
    old_factory = """    @Override
    public Function<OptionInstance<T>, AbstractWidget> createButton(
        TooltipSupplier<T> tooltipFactory, Options gameOptions, int x, int y, int width,
        Consumer<T> changeCallback) {
        return option -> CycleButton.<T>builder(option.toString)
            .withValues(this.valueListSupplier())
            .withTooltip(tooltipFactory)
            .withInitialValue(option.get())
            .displayOnlyValue()
            .create(x, y, width, 20, option.caption, (button, value) -> {
                this.valueSetter().set(option, value);
                gameOptions.save();
                changeCallback.accept(value);
            });
    }
"""
    optional_source = replace_once(
        optional_source, old_factory, "", "PotentialValuesBasedCallbacksNoValue old button factory"
    )
    optional_path.write_text(optional_source, encoding="utf-8")

    sources[relative] = source

    # Older screens not covered by the first extraction pass also use
    # MouseButtonEvent and the Gui screen manager in 26.3.
    relative = "com/radiance/client/gui/ModuleAttributeScreen.java"
    source = sources[relative]
    source = source.replace(
        "import net.minecraft.client.gui.GuiGraphicsExtractor;",
        "import net.minecraft.client.gui.GuiGraphicsExtractor;\nimport net.minecraft.client.input.MouseButtonEvent;",
    )
    source = source.replace(
        "Minecraft.getInstance().setScreen(parent);",
        "Minecraft.getInstance().gui.setScreen(parent);",
    )
    source = replace_once(
        source,
        "public boolean mouseClicked(double mouseX, double mouseY, int button) {",
        "public boolean mouseClicked(MouseButtonEvent event, boolean doubleClick) {\n"
        "        double mouseX = event.x();\n        double mouseY = event.y();\n"
        "        int button = event.button();",
        "ModuleAttributeScreen mouseClicked",
    )
    source = source.replace(
        "super.mouseClicked(mouseX, mouseY, button);",
        "super.mouseClicked(event, doubleClick);",
    )
    source = replace_once(
        source,
        "public boolean mouseDragged(double mouseX, double mouseY, int button, double deltaX,\n"
        "        double deltaY) {",
        "public boolean mouseDragged(MouseButtonEvent event, double deltaX, double deltaY) {\n"
        "        double mouseY = event.y();\n        int button = event.button();",
        "ModuleAttributeScreen mouseDragged",
    )
    source = source.replace(
        "super.mouseDragged(mouseX, mouseY, button, deltaX, deltaY);",
        "super.mouseDragged(event, deltaX, deltaY);",
    )
    source = replace_once(
        source,
        "public boolean mouseReleased(double mouseX, double mouseY, int button) {",
        "public boolean mouseReleased(MouseButtonEvent event) {\n"
        "        int button = event.button();",
        "ModuleAttributeScreen mouseReleased",
    )
    source = source.replace(
        "super.mouseReleased(mouseX, mouseY, button);",
        "super.mouseReleased(event);",
    )
    source = re.sub(
        r"button\s*(==|!=)\s*([01])",
        lambda m: f"button {m.group(1)} " + ({"0": "1", "1": "3"}[m.group(2)]),
        source,
    )
    sources[relative] = source

    relative = "com/radiance/client/gui/ShaderPackScreen.java"
    source = sources[relative]
    source = source.replace(
        "import net.minecraft.client.gui.GuiGraphicsExtractor;",
        "import net.minecraft.client.gui.GuiGraphicsExtractor;\nimport net.minecraft.client.input.MouseButtonEvent;",
    )
    source = source.replace(
        "Minecraft.getInstance().setScreen(",
        "Minecraft.getInstance().gui.setScreen(",
    )
    source = source.replace("formatting.isColor()", "formatting.getColor() != null")
    source = replace_once(
        source,
        "public boolean mouseClicked(double mouseX, double mouseY, int button) {\n"
        "            ShaderPackEntry entry = this.getEntryAtPosition(mouseX, mouseY);",
        "public boolean mouseClicked(MouseButtonEvent event, boolean doubleClick) {\n"
        "            ShaderPackEntry entry = this.getEntryAtPosition(event.x(), event.y());",
        "ShaderPackListWidget mouseClicked",
    )
    source = source.replace(
        "super.mouseClicked(mouseX, mouseY, button);",
        "super.mouseClicked(event, doubleClick);",
    )
    source = replace_once(
        source,
        "public void extractRenderState(GuiGraphicsExtractor context,\n"
        "                               int index,\n"
        "                               int y,\n"
        "                               int x,\n"
        "                               int entryWidth,\n"
        "                               int entryHeight,\n"
        "                               int mouseX,\n"
        "                               int mouseY,\n"
        "                               boolean hovered,\n"
        "                               float tickDelta) {",
        "public void extractContent(GuiGraphicsExtractor context, int mouseX, int mouseY,\n"
        "                               boolean hovered, float tickDelta) {",
        "ShaderPackEntry extractContent",
    )
    source = source.replace(
        "ShaderPackListWidget.this.width / 2,\n"
        "                    y + entryHeight / 2 - 9 / 2,",
        "getContentXMiddle(),\n"
        "                    getContentY() + getContentHeight() / 2 - 9 / 2,",
    )
    source = replace_once(
        source,
        "public boolean mouseClicked(double mouseX, double mouseY, int button) {\n"
        "                if (!Pipeline.isShaderPackSelectable(this.choice))",
        "public boolean mouseClicked(MouseButtonEvent event, boolean doubleClick) {\n"
        "                if (!Pipeline.isShaderPackSelectable(this.choice))",
        "ShaderPackEntry mouseClicked",
    )
    sources[relative] = source

    relative = "com/radiance/client/gui/RenderPipelineScreen.java"
    source = sources[relative]
    source = replace_once(
        source,
        "if (super.mouseDragged(mouseX, mouseY, button, deltaX / GLOBAL_SCALE,\n"
        "            deltaY / GLOBAL_SCALE)) {",
        "if (super.mouseDragged(scaledEvent, deltaX / GLOBAL_SCALE,\n"
        "            deltaY / GLOBAL_SCALE)) {",
        "RenderPipelineScreen scaled mouseDragged",
    )
    source = source.replace(
        "        mouseX /= GLOBAL_SCALE;\n        mouseY /= GLOBAL_SCALE;\n\n"
        "        if (mode == Mode.PRESET) {",
        "        if (mode == Mode.PRESET) {",
    )
    source = re.sub(
        r"button\s*(==|!=)\s*([01])",
        lambda m: f"button {m.group(1)} " + ({"0": "1", "1": "3"}[m.group(2)]),
        source,
    )
    sources[relative] = source

    # Use CycleableValueSet's vanilla 26.3 button factory, which already
    # handles instance::get and the current CycleButton.Builder contract.
    optional_relative = "com/radiance/client/gui/PotentialValuesBasedCallbacksNoValue.java"
    optional_path = root / optional_relative
    if not optional_path.is_file():
        raise FileNotFoundError(f"Expected cycle value set source is missing: {optional_path}")
    optional_source = optional_path.read_text(encoding="utf-8")
    old_factory = """    @Override
    public Function<OptionInstance<T>, AbstractWidget> createButton(
        TooltipSupplier<T> tooltipFactory, Options gameOptions, int x, int y, int width,
        Consumer<T> changeCallback) {
        return option -> CycleButton.<T>builder(option.toString)
            .withValues(this.valueListSupplier())
            .withTooltip(tooltipFactory)
            .withInitialValue(option.get())
            .displayOnlyValue()
            .create(x, y, width, 20, option.caption, (button, value) -> {
                this.valueSetter().set(option, value);
                gameOptions.save();
                changeCallback.accept(value);
            });
    }
"""
    optional_source = replace_once(
        optional_source, old_factory, "", "PotentialValuesBasedCallbacksNoValue legacy factory"
    )
    optional_path.write_text(optional_source, encoding="utf-8")

    # SDL-era GUI input now arrives as immutable event records instead of
    # raw GLFW-style argument tuples. Preserve the custom editor's scaling.
    input_imports = (
        "import net.minecraft.client.input.CharacterEvent;\n"
        "import net.minecraft.client.input.KeyEvent;\n"
        "import net.minecraft.client.input.MouseButtonEvent;\n"
        "import net.minecraft.client.input.InputWithModifiers;\n"
    )
    for relative in (
        "com/radiance/client/gui/RenderPipelineScreen.java",
        "com/radiance/client/gui/ShaderPackSettingsScreen.java",
    ):
        source = sources[relative]
        import_anchor = "import net.minecraft.client.Minecraft;\n"
        source = replace_once(
            source, import_anchor, import_anchor + input_imports.replace(
                "import net.minecraft.client.input.InputWithModifiers;\n", ""
            ), f"{relative} input event imports"
        )
        sources[relative] = source

    relative = "com/radiance/client/gui/RenderPipelineScreen.java"
    source = sources[relative]
    source = source.replace(
        "import net.minecraft.client.renderer.rendertype.RenderType;",
        "import net.minecraft.client.renderer.RenderPipelines;",
    )
    source = source.replace(
        "Minecraft.getInstance().setScreen(",
        "Minecraft.getInstance().gui.setScreen(",
    )
    source = source.replace(
        "Minecraft.getInstance()\n                    .setScreen(",
        "Minecraft.getInstance().gui\n                    .setScreen(",
    )
    source = replace_once(
        source,
        "public boolean mouseClicked(double mouseX, double mouseY, int button) {\n        if (isRebuilding())",
        "public boolean mouseClicked(MouseButtonEvent event, boolean doubleClick) {\n"
        "        double mouseX = event.x() / GLOBAL_SCALE;\n"
        "        double mouseY = event.y() / GLOBAL_SCALE;\n"
        "        int button = event.button();\n"
        "        MouseButtonEvent scaledEvent = new MouseButtonEvent(mouseX, mouseY, event.buttonInfo());\n"
        "        if (isRebuilding())",
        "RenderPipelineScreen mouseClicked event",
    )
    source = source.replace(
        "super.mouseClicked(mouseX, mouseY, button);",
        "super.mouseClicked(scaledEvent, doubleClick);",
    )
    source = replace_once(
        source,
        "public boolean mouseDragged(double mouseX, double mouseY, int button, double deltaX,\n"
        "        double deltaY) {\n        if (isRebuilding())",
        "public boolean mouseDragged(MouseButtonEvent event, double deltaX, double deltaY) {\n"
        "        double mouseX = event.x() / GLOBAL_SCALE;\n"
        "        double mouseY = event.y() / GLOBAL_SCALE;\n"
        "        int button = event.button();\n"
        "        MouseButtonEvent scaledEvent = new MouseButtonEvent(mouseX, mouseY, event.buttonInfo());\n"
        "        if (isRebuilding())",
        "RenderPipelineScreen mouseDragged event",
    )
    source = source.replace(
        "super.mouseDragged(mouseX, mouseY, button, deltaX / GLOBAL_SCALE,\n"
        "                deltaY / GLOBAL_SCALE);",
        "super.mouseDragged(scaledEvent, deltaX / GLOBAL_SCALE, deltaY / GLOBAL_SCALE);",
    )
    source = replace_once(
        source,
        "public boolean mouseReleased(double mouseX, double mouseY, int button) {\n"
        "        if (isRebuilding())",
        "public boolean mouseReleased(MouseButtonEvent event) {\n"
        "        double mouseX = event.x() / GLOBAL_SCALE;\n"
        "        double mouseY = event.y() / GLOBAL_SCALE;\n"
        "        int button = event.button();\n"
        "        MouseButtonEvent scaledEvent = new MouseButtonEvent(mouseX, mouseY, event.buttonInfo());\n"
        "        if (isRebuilding())",
        "RenderPipelineScreen mouseReleased event",
    )
    source = source.replace(
        "super.mouseReleased(mouseX, mouseY, button);",
        "super.mouseReleased(scaledEvent);",
    )
    source = replace_once(
        source,
        "public boolean keyPressed(int keyCode, int scanCode, int modifiers) {",
        "public boolean keyPressed(KeyEvent event) {",
        "RenderPipelineScreen keyPressed event",
    )
    source = source.replace(
        "super.keyPressed(keyCode, scanCode, modifiers);",
        "super.keyPressed(event);",
    )
    source = replace_once(
        source,
        "public boolean charTyped(char chr, int modifiers) {",
        "public boolean charTyped(CharacterEvent event) {",
        "RenderPipelineScreen charTyped event",
    )
    source = source.replace("super.charTyped(chr, modifiers);", "super.charTyped(event);")
    source = source.replace(
        "context.blit(RenderType::guiTextured,",
        "context.blit(RenderPipelines.GUI_TEXTURED,",
    )
    sources[relative] = source

    # Options-screen input coordinates are not transformed.
    relative = "com/radiance/client/gui/ShaderPackSettingsScreen.java"
    source = sources[relative]
    source = replace_once(
        source,
        "public boolean mouseClicked(double mouseX, double mouseY, int button) {",
        "public boolean mouseClicked(MouseButtonEvent event, boolean doubleClick) {\n"
        "        double mouseX = event.x();\n        double mouseY = event.y();\n"
        "        int button = event.button();",
        "ShaderPackSettingsScreen mouseClicked event",
    )
    source = source.replace(
        "super.mouseClicked(mouseX, mouseY, button);",
        "super.mouseClicked(event, doubleClick);",
    )
    source = replace_once(
        source,
        "public boolean mouseDragged(double mouseX, double mouseY, int button, double deltaX,\n"
        "        double deltaY) {",
        "public boolean mouseDragged(MouseButtonEvent event, double deltaX, double deltaY) {\n"
        "        double mouseY = event.y();\n        int button = event.button();",
        "ShaderPackSettingsScreen mouseDragged event",
    )
    source = source.replace(
        "super.mouseDragged(mouseX, mouseY, button, deltaX, deltaY);",
        "super.mouseDragged(event, deltaX, deltaY);",
    )
    source = replace_once(
        source,
        "public boolean mouseReleased(double mouseX, double mouseY, int button) {",
        "public boolean mouseReleased(MouseButtonEvent event) {\n"
        "        int button = event.button();",
        "ShaderPackSettingsScreen mouseReleased event",
    )
    source = source.replace(
        "super.mouseReleased(mouseX, mouseY, button);",
        "super.mouseReleased(event);",
    )
    sources[relative] = source

    # A custom OptionsList.Entry now contributes its content only; the list
    # owns the row geometry and exposes it through the inherited accessors.
    relative = "com/radiance/client/util/CategoryVideoOptionEntry.java"
    source = sources[relative]
    source = replace_once(
        source,
        "public void extractRenderState(GuiGraphicsExtractor context, int index, int y, int x, int entryWidth,\n"
        "        int entryHeight, int mouseX, int mouseY, boolean hovered, float tickDelta) {",
        "public void extractContent(GuiGraphicsExtractor context, int mouseX, int mouseY, "
        "boolean hovered, float tickDelta) {",
        "CategoryVideoOptionEntry extractContent signature",
    )
    source = source.replace(
        "this.client.font, this.text, parent.getWidth() / 2 - this.textWidth / 2,\n"
        "            y + entryHeight - 9 - 1, CommonColors.WHITE",
        "this.client.font, this.text, getContentXMiddle() - this.textWidth / 2,\n"
        "            getContentY() + getContentHeight() - 10, CommonColors.WHITE",
    )
    sources[relative] = source

    # EditBox no longer filters keystrokes with Predicate<String>. The
    # existing strict responders still commit only valid numeric values.
    relative = "com/radiance/client/gui/AttributeWidgetUtil.java"
    source = sources[relative]
    source = source.replace(
        "import net.minecraft.client.gui.Font;",
        "import net.minecraft.client.gui.Font;\nimport net.minecraft.client.input.InputWithModifiers;",
    )
    filter_matches = re.findall(r"\s*tf\.setFilter\([\s\S]*?\);\n", source)
    if len(filter_matches) != 3:
        raise ValueError(
            f"AttributeWidgetUtil expected 3 legacy EditBox filters, found {len(filter_matches)}"
        )
    source = re.sub(r"\s*tf\.setFilter\([\s\S]*?\);\n", "\n", source)
    source = source.replace(
        "import net.minecraft.client.renderer.rendertype.RenderType;",
        "import net.minecraft.client.renderer.RenderPipelines;",
    )
    source = source.replace(
        "import com.mojang.blaze3d.systems.RenderSystem;\n",
        "",
    )
    source = replace_once(
        source,
        "private static class ResetIconButton extends Button {",
        "private static class ResetIconButton extends Button.Plain {",
        "ResetIconButton base class",
    )
    source = replace_once(
        source,
        "protected void extractWidgetRenderState(GuiGraphicsExtractor context, int mouseX, int mouseY, float delta) {\n"
        "            super.extractWidgetRenderState(context, mouseX, mouseY, delta);",
        "protected void extractContents(GuiGraphicsExtractor context, int mouseX, int mouseY, float delta) {\n"
        "            super.extractContents(context, mouseX, mouseY, delta);",
        "ResetIconButton content extraction hook",
    )
    source = re.sub(
        r"\s*int color = active \? 0xFFFFFFFF : 0xFFA0A0A0;\s*"
        r"RenderSystem\.setShaderColor\([\s\S]*?\);\s*",
        "\n\n            ",
        source,
        count=1,
    )
    source = source.replace("            RenderSystem.setShaderColor(1f, 1f, 1f, 1f);\n", "")
    source = replace_once(
        source,
        "private static class EnumAttributeButton extends Button implements ConfigValueWidget {",
        "private static class EnumAttributeButton extends Button.Plain implements ConfigValueWidget {",
        "EnumAttributeButton base class",
    )
    source = replace_once(
        source,
        "protected void extractWidgetRenderState(GuiGraphicsExtractor context, int mouseX, int mouseY, float delta) {\n"
        "            syncFromConfig();\n"
        "            super.extractWidgetRenderState(context, mouseX, mouseY, delta);",
        "protected void extractContents(GuiGraphicsExtractor context, int mouseX, int mouseY, float delta) {\n"
        "            syncFromConfig();\n"
        "            super.extractContents(context, mouseX, mouseY, delta);",
        "EnumAttributeButton content extraction hook",
    )
    on_press_count = source.count("public void onPress() {")
    if on_press_count != 2:
        raise ValueError(f"Expected 2 custom Button.onPress methods, found {on_press_count}")
    source = source.replace(
        "public void onPress() {",
        "public void onPress(InputWithModifiers input) {",
    )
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
