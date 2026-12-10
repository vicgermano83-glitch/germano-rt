#!/usr/bin/env python3
"""Migrate Radiance's custom PBR vertex format to the 26.3 RenderPearl API."""
from __future__ import annotations

import sys
from pathlib import Path


def replace_once(source: str, old: str, new: str, label: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"{label}: expected one match, got {count}")
    return source.replace(old, new, 1)


def replace_at_least(source: str, old: str, new: str, minimum: int, label: str) -> str:
    count = source.count(old)
    if count < minimum:
        raise ValueError(f"{label}: expected at least {minimum} matches, got {count}")
    return source.replace(old, new)


def main() -> int:
    if len(sys.argv) != 2:
        print("usage: apply_26_3_vertex_format_mappings.py <ported-java-root>", file=sys.stderr)
        return 2

    root = Path(sys.argv[1]).resolve()
    if not root.is_dir():
        print(f"Java source directory does not exist: {root}", file=sys.stderr)
        return 2

    vertex_dir = root / "com" / "radiance" / "client" / "vertex"
    required = (
        "PBRVertexFormatElements.java",
        "PBRVertexFormats.java",
        "PBRVertexConsumer.java",
        "StorageVertexConsumerProvider.java",
        "StorageOutlineVertexConsumerProvider.java",
    )
    for filename in required:
        if not (vertex_dir / filename).is_file():
            raise FileNotFoundError(f"Expected vertex source is missing: {vertex_dir / filename}")

    # The 26.3 VertexFormatElement is a data record created by VertexFormat.
    # Keep Radiance's stable local bit IDs separately because its PBR writer
    # uses these masks to track packed attributes while filling a vertex.
    elements = """package com.radiance.client.vertex;

import com.mojang.renderpearl.api.GpuFormat;
import com.mojang.renderpearl.api.vertex.VertexFormat;
import com.mojang.renderpearl.api.vertex.VertexFormatElement;
import java.util.List;
import java.util.stream.Stream;

public final class PBRVertexFormatElements {

    public record Element(int id, String name, GpuFormat format) {
        public int mask() {
            return 1 << id;
        }
    }

    public static final Element PBR_POS =
        new Element(0, "Pos", GpuFormat.RGB32_FLOAT);
    public static final Element PBR_NORM =
        new Element(1, "NormalOct", GpuFormat.R32_UINT);
    public static final Element PBR_COLOR_LAYER =
        new Element(2, "ColorRGBA8", GpuFormat.R32_UINT);
    public static final Element PBR_TEXTURE_UV =
        new Element(3, "TextureUV", GpuFormat.RG32_FLOAT);
    public static final Element PBR_OVERLAY_UV =
        new Element(4, "OverlayUV", GpuFormat.R32_UINT);
    public static final Element PBR_TEXTURE_ID =
        new Element(5, "TextureID", GpuFormat.R32_UINT);
    public static final Element PBR_GLINT_UV =
        new Element(6, "GlintUVHalf", GpuFormat.R32_UINT);
    public static final Element PBR_GLINT_TEXTURE =
        new Element(7, "GlintTexture", GpuFormat.R32_UINT);
    public static final Element PBR_LIGHT_UV =
        new Element(8, "LightUV", GpuFormat.R32_UINT);
    public static final Element PBR_COORDINATE =
        new Element(9, "PackedData", GpuFormat.R32_UINT);
    public static final Element PBR_POST_BASE =
        new Element(10, "PostBase", GpuFormat.RGB32_FLOAT);

    public static final List<Element> ALL = List.of(
        PBR_POS, PBR_NORM, PBR_COLOR_LAYER, PBR_TEXTURE_UV, PBR_OVERLAY_UV,
        PBR_TEXTURE_ID, PBR_GLINT_UV, PBR_GLINT_TEXTURE, PBR_LIGHT_UV,
        PBR_COORDINATE, PBR_POST_BASE
    );

    private PBRVertexFormatElements() {
    }

    public static int maskForFormat(VertexFormat format) {
        int mask = 0;
        for (Element element : ALL) {
            if (format.contains(element.name())) {
                mask |= element.mask();
            }
        }
        return mask;
    }

    public static int[] offsetsForFormat(VertexFormat format) {
        int[] offsets = new int[ALL.size()];
        java.util.Arrays.fill(offsets, -1);
        for (Element element : ALL) {
            VertexFormatElement attribute = format.getElement(element.name());
            if (attribute != null) {
                offsets[element.id()] = attribute.offset();
            }
        }
        return offsets;
    }

    public static Stream<Element> elementsFromMask(int mask) {
        return ALL.stream().filter(element -> (mask & element.mask()) != 0);
    }
}
"""
    (vertex_dir / "PBRVertexFormatElements.java").write_text(elements, encoding="utf-8")

    # Attribute names and exact GPU storage formats keep the original byte
    # layout: 64 bytes/entity vertex and 40 bytes/chunk vertex.
    formats = """package com.radiance.client.vertex;

import static com.radiance.client.vertex.PBRVertexFormatElements.PBR_COLOR_LAYER;
import static com.radiance.client.vertex.PBRVertexFormatElements.PBR_COORDINATE;
import static com.radiance.client.vertex.PBRVertexFormatElements.PBR_GLINT_TEXTURE;
import static com.radiance.client.vertex.PBRVertexFormatElements.PBR_GLINT_UV;
import static com.radiance.client.vertex.PBRVertexFormatElements.PBR_LIGHT_UV;
import static com.radiance.client.vertex.PBRVertexFormatElements.PBR_NORM;
import static com.radiance.client.vertex.PBRVertexFormatElements.PBR_OVERLAY_UV;
import static com.radiance.client.vertex.PBRVertexFormatElements.PBR_POS;
import static com.radiance.client.vertex.PBRVertexFormatElements.PBR_POST_BASE;
import static com.radiance.client.vertex.PBRVertexFormatElements.PBR_TEXTURE_ID;
import static com.radiance.client.vertex.PBRVertexFormatElements.PBR_TEXTURE_UV;

import com.mojang.renderpearl.api.vertex.VertexFormat;

public final class PBRVertexFormats {

    public static final VertexFormat ENTITY_PBR_TRIANGLE =
        VertexFormat.builder(0)
            .addAttribute(PBR_POS.name(), PBR_POS.format())
            .addAttribute(PBR_NORM.name(), PBR_NORM.format())
            .addAttribute(PBR_TEXTURE_UV.name(), PBR_TEXTURE_UV.format())
            .addAttribute(PBR_COLOR_LAYER.name(), PBR_COLOR_LAYER.format())
            .addAttribute(PBR_LIGHT_UV.name(), PBR_LIGHT_UV.format())
            .addAttribute(PBR_OVERLAY_UV.name(), PBR_OVERLAY_UV.format())
            .addAttribute(PBR_GLINT_UV.name(), PBR_GLINT_UV.format())
            .addAttribute(PBR_TEXTURE_ID.name(), PBR_TEXTURE_ID.format())
            .addAttribute(PBR_GLINT_TEXTURE.name(), PBR_GLINT_TEXTURE.format())
            .addAttribute(PBR_POST_BASE.name(), PBR_POST_BASE.format())
            .addAttribute(PBR_COORDINATE.name(), PBR_COORDINATE.format())
            .build();

    public static final VertexFormat CHUNK_PBR_TRIANGLE =
        VertexFormat.builder(0)
            .addAttribute(PBR_POS.name(), PBR_POS.format())
            .addAttribute(PBR_NORM.name(), PBR_NORM.format())
            .addAttribute(PBR_TEXTURE_UV.name(), PBR_TEXTURE_UV.format())
            .addAttribute(PBR_COLOR_LAYER.name(), PBR_COLOR_LAYER.format())
            .addAttribute(PBR_LIGHT_UV.name(), PBR_LIGHT_UV.format())
            .addAttribute(PBR_TEXTURE_ID.name(), PBR_TEXTURE_ID.format())
            .addAttribute(PBR_COORDINATE.name(), PBR_COORDINATE.format())
            .build();
}
"""
    (vertex_dir / "PBRVertexFormats.java").write_text(formats, encoding="utf-8")

    path = vertex_dir / "PBRVertexConsumer.java"
    source = path.read_text(encoding="utf-8")
    source = source.replace(
        "import com.mojang.renderpearl.api.vertex.VertexFormatElement;\n", ""
    )
    source = source.replace(
        "import com.mojang.renderpearl.api.vertex.VertexFormat;\n",
        "import com.mojang.renderpearl.api.vertex.VertexFormat;\n"
        "import com.mojang.renderpearl.api.pipeline.IndexType;\n"
        "import com.mojang.renderpearl.api.pipeline.PrimitiveTopology;\n",
    )
    source = source.replace("VertexFormat.Mode", "PrimitiveTopology")
    source = replace_once(
        source,
        """    @Override
    public VertexConsumer setColor(int red, int green, int blue, int alpha) {
        setPackedFlag(USE_COLOR_LAYER_BIT);

        long p = beginElement(PBR_COLOR_LAYER);
        if (p != -1L) {
            putInt(p, packColorRGBA8(red, green, blue, alpha));
        }
        return this;
    }
""",
        """    @Override
    public VertexConsumer setColor(int argb) {
        return this.setColor((argb >>> 16) & 0xFF, (argb >>> 8) & 0xFF,
            argb & 0xFF, (argb >>> 24) & 0xFF);
    }

    @Override
    public VertexConsumer setColor(int red, int green, int blue, int alpha) {
        setPackedFlag(USE_COLOR_LAYER_BIT);

        long p = beginElement(PBR_COLOR_LAYER);
        if (p != -1L) {
            putInt(p, packColorRGBA8(red, green, blue, alpha));
        }
        return this;
    }
""",
        "PBRVertexConsumer ARGB color overload",
    )
    source = replace_at_least(
        source,
        """        @Override
        public VertexConsumer setColor(int red, int green, int blue, int alpha) {
            delegate.setColor(red, green, blue, alpha);
            return this;
        }
""",
        """        @Override
        public VertexConsumer setColor(int argb) {
            delegate.setColor(argb);
            return this;
        }

        @Override
        public VertexConsumer setColor(int red, int green, int blue, int alpha) {
            delegate.setColor(red, green, blue, alpha);
            return this;
        }
""",
        2,
        "PBR glint ARGB forwarding overloads",
    )
    source = replace_once(
        source,
        """    @Override
    public VertexConsumer setColor(int red, int green, int blue, int alpha) {
        setPackedFlag(USE_COLOR_LAYER_BIT);

        long p = beginElement(PBR_COLOR_LAYER);
        if (p != -1L) {
            putInt(p, packColorRGBA8(red, green, blue, alpha));
        }
        return this;
    }
""",
        """    @Override
    public VertexConsumer setColor(int argb) {
        return this.setColor((argb >>> 16) & 0xFF, (argb >>> 8) & 0xFF,
            argb & 0xFF, (argb >>> 24) & 0xFF);
    }

    @Override
    public VertexConsumer setColor(int red, int green, int blue, int alpha) {
        setPackedFlag(USE_COLOR_LAYER_BIT);

        long p = beginElement(PBR_COLOR_LAYER);
        if (p != -1L) {
            putInt(p, packColorRGBA8(red, green, blue, alpha));
        }
        return this;
    }
""",
        "PBRVertexConsumer ARGB color overload",
    )
    source = replace_at_least(
        source,
        """        @Override
        public VertexConsumer setColor(int red, int green, int blue, int alpha) {
            delegate.setColor(red, green, blue, alpha);
            return this;
        }
""",
        """        @Override
        public VertexConsumer setColor(int argb) {
            delegate.setColor(argb);
            return this;
        }

        @Override
        public VertexConsumer setColor(int red, int green, int blue, int alpha) {
            delegate.setColor(red, green, blue, alpha);
            return this;
        }
""",
        2,
        "PBR glint ARGB forwarding overloads",
    )
    source = source.replace("VertexFormatElement element", "PBRVertexFormatElements.Element element")
    source = source.replace(
        "format.getElementsMask() & ~PBR_POS.mask()",
        "PBRVertexFormatElements.maskForFormat(format) & ~PBR_POS.mask()",
    )
    source = source.replace(
        "format.getOffsetsByElement()",
        "PBRVertexFormatElements.offsetsForFormat(format)",
    )
    source = source.replace("format.contains(PBR_POS)", "format.contains(PBR_POS.name())")
    source = source.replace(
        "VertexFormat.IndexType indexType = VertexFormat.IndexType.least(vertexCount);",
        "IndexType indexType = IndexType.least(vertexCount);",
    )
    source = source.replace(
        "VertexFormatElement.elementsFromMask(currentMask)\n"
        "                    .map(format::getElementName)",
        "PBRVertexFormatElements.elementsFromMask(currentMask)\n"
        "                    .map(PBRVertexFormatElements.Element::name)",
    )
    source = source.replace(
        "drawParameters.mode() == PrimitiveTopology.QUADS",
        "drawParameters.primitiveTopology() == PrimitiveTopology.QUADS",
    )

    source = replace_once(
        source,
        """    @Override
    public VertexConsumer setNormal(float x, float y, float z) {
        setPackedFlag(USE_NORM_BIT);

        long p = beginElement(PBR_NORM);
        if (p != -1L) {
            putInt(p, packNormalOct(x, y, z));
        }

        if (normalOffset) {
            applyNormalOffset(x, y, z);
        }
        return this;
    }
""",
        """    @Override
    public VertexConsumer setNormal(float x, float y, float z) {
        setPackedFlag(USE_NORM_BIT);

        long p = beginElement(PBR_NORM);
        if (p != -1L) {
            putInt(p, packNormalOct(x, y, z));
        }

        if (normalOffset) {
            applyNormalOffset(x, y, z);
        }
        return this;
    }

    @Override
    public VertexConsumer setUv3(float u, float v) {
        // Neither packed Germano PBR format contains a third UV attribute.
        return this;
    }

    @Override
    public VertexConsumer setLineWidth(float lineWidth) {
        // This consumer only backs the PBR quad formats; there is no line-width
        // attribute in either layout. Keep the interface contract without
        // writing bytes into an unrelated packed attribute.
        return this;
    }
""",
        "PBRVertexConsumer setLineWidth",
    )
    source = replace_once(
        source,
        """        @Override
        public VertexConsumer setNormal(float x, float y, float z) {
            delegate.setNormal(x, y, z);
            return this;
        }
    }

    public static class GLintOverlay""",
        """        @Override
        public VertexConsumer setNormal(float x, float y, float z) {
            delegate.setNormal(x, y, z);
            return this;
        }

        @Override
        public VertexConsumer setUv3(float u, float v) {
            delegate.setUv3(u, v);
            return this;
        }

        @Override
        public VertexConsumer setLineWidth(float lineWidth) {
            delegate.setLineWidth(lineWidth);
            return this;
        }
    }

    public static class GLintOverlay""",
        "PBRVertexConsumer GLint setLineWidth",
    )
    source = replace_once(
        source,
        """            return this;
        }
    }
}
""",
        """            return this;
        }

        @Override
        public VertexConsumer setUv3(float u, float v) {
            delegate.setUv3(u, v);
            return this;
        }

        @Override
        public VertexConsumer setLineWidth(float lineWidth) {
            delegate.setLineWidth(lineWidth);
            return this;
        }
    }
}
""",
        "PBRVertexConsumer GLintOverlay setLineWidth",
    )
    path.write_text(source, encoding="utf-8")

    # RenderType now exposes PrimitiveTopology instead of VertexFormat.Mode.
    # The old unused bufferSize helper also relied on a removed RenderType API.
    path = vertex_dir / "StorageVertexConsumerProvider.java"
    source = path.read_text(encoding="utf-8")
    source = source.replace(
        "import net.minecraft.client.renderer.MultiBufferSource;\n", ""
    )
    source = source.replace(" implements MultiBufferSource {", " {")
    source = source.replace(
        "    @Override\n    public VertexConsumer getBuffer(RenderType renderLayer)",
        "    public VertexConsumer getBuffer(RenderType renderLayer)",
    )
    source = source.replace(
        "import com.mojang.renderpearl.api.vertex.VertexFormat;\n",
        "import com.mojang.renderpearl.api.vertex.VertexFormat;\n"
        "import com.mojang.renderpearl.api.pipeline.PrimitiveTopology;\n",
    )
    old_helper = """    private static void assignBufferBuilder(
        Object2ObjectLinkedOpenHashMap<RenderType, ByteBufferBuilder> builderStorage,
        RenderType layer) {
        builderStorage.put(layer, new ByteBufferBuilder(layer.bufferSize()));
    }

"""
    source = replace_once(source, old_helper, "", "unused RenderType bufferSize helper")
    source = source.replace("VertexFormat.Mode drawMode = renderLayer.mode();",
                            "PrimitiveTopology drawMode = renderLayer.primitiveTopology();")
    source = source.replace("VertexFormat.Mode.QUADS", "PrimitiveTopology.QUADS")
    path.write_text(source, encoding="utf-8")

    # 26.3 removed MultiBufferSource/VertexMultiConsumer. Retain these as
    # local Germano collectors and explicitly fan out outline vertices.
    path = vertex_dir / "StorageOutlineVertexConsumerProvider.java"
    source = path.read_text(encoding="utf-8")
    source = source.replace(
        "    @Override\n    public VertexConsumer getBuffer(RenderType renderLayer)",
        "    public VertexConsumer getBuffer(RenderType renderLayer)",
    )
    source = source.replace(
        "    @Override\n    public VertexConsumer getBuffer(RenderType renderLayer)",
        "    public VertexConsumer getBuffer(RenderType renderLayer)",
    )
    source = source.replace(
        "import com.mojang.blaze3d.vertex.VertexMultiConsumer;\n", ""
    )
    source = source.replace(
        "import net.minecraft.client.renderer.MultiBufferSource;\n", ""
    )
    source = source.replace(" implements MultiBufferSource {", " {")
    source = source.replace(
        "VertexMultiConsumer.create(outlineVertexConsumer, vertexConsumer)",
        "new CompositeVertexConsumer(outlineVertexConsumer, vertexConsumer)",
    )
    source = replace_once(
        source,
        """        @Override
        public VertexConsumer setColor(int red, int green, int blue, int alpha) {
            return this;
        }
""",
        """        @Override
        public VertexConsumer setColor(int red, int green, int blue, int alpha) {
            return this;
        }

        @Override
        public VertexConsumer setColor(int argb) {
            return this;
        }
""",
        "OutlineVertexConsumer setColor(int)",
    )
    source = replace_once(
        source,
        """        @Override
        public VertexConsumer setUv2(int u, int v) {
            return this;
        }
""",
        """        @Override
        public VertexConsumer setUv2(int u, int v) {
            return this;
        }

        @Override
        public VertexConsumer setUv3(float u, float v) {
            this.delegate.setUv3(u, v);
            return this;
        }
""",
        "OutlineVertexConsumer setUv3",
    )
    source = replace_once(
        source,
        """        @Override
        public VertexConsumer setNormal(float x, float y, float z) {
            return this;
        }
    }
""",
        """        @Override
        public VertexConsumer setNormal(float x, float y, float z) {
            return this;
        }

        @Override
        public VertexConsumer setLineWidth(float lineWidth) {
            this.delegate.setLineWidth(lineWidth);
            return this;
        }
    }
""",
        "OutlineVertexConsumer setLineWidth",
    )
    composite_code = """    private record CompositeVertexConsumer(VertexConsumer first, VertexConsumer second)
        implements VertexConsumer {
        @Override
        public VertexConsumer addVertex(float x, float y, float z) {
            first.addVertex(x, y, z);
            second.addVertex(x, y, z);
            return this;
        }

        @Override
        public VertexConsumer setColor(int red, int green, int blue, int alpha) {
            first.setColor(red, green, blue, alpha);
            second.setColor(red, green, blue, alpha);
            return this;
        }

        @Override
        public VertexConsumer setColor(int argb) {
            first.setColor(argb);
            second.setColor(argb);
            return this;
        }

        @Override
        public VertexConsumer setUv(float u, float v) {
            first.setUv(u, v);
            second.setUv(u, v);
            return this;
        }

        @Override
        public VertexConsumer setUv1(int u, int v) {
            first.setUv1(u, v);
            second.setUv1(u, v);
            return this;
        }

        @Override
        public VertexConsumer setUv2(int u, int v) {
            first.setUv2(u, v);
            second.setUv2(u, v);
            return this;
        }

        @Override
        public VertexConsumer setUv3(float u, float v) {
            first.setUv3(u, v);
            second.setUv3(u, v);
            return this;
        }

        @Override
        public VertexConsumer setNormal(float x, float y, float z) {
            first.setNormal(x, y, z);
            second.setNormal(x, y, z);
            return this;
        }

        @Override
        public VertexConsumer setLineWidth(float lineWidth) {
            first.setLineWidth(lineWidth);
            second.setLineWidth(lineWidth);
            return this;
        }
    }
"""
    if not source.endswith("}\n"):
        raise ValueError("StorageOutlineVertexConsumerProvider must end with a class brace and newline")
    source = source[:-2] + "\n" + composite_code + "}\n"

    path.write_text(source, encoding="utf-8")

    print(
        "Migrated PBR vertex attributes to named RenderPearl GpuFormat fields; "
        "preserved packed local attribute IDs, buffer offsets, and 64/40-byte layouts."
    )
    print(
        "Migrated PrimitiveTopology/IndexType and added setLineWidth contract handling "
        "to PBR and outline consumers."
    )
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, ValueError) as error:
        print(f"Vertex migration failed: {error}", file=sys.stderr)
        raise SystemExit(1)
