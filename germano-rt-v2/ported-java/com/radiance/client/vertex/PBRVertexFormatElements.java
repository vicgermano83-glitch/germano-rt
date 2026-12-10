package com.radiance.client.vertex;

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
