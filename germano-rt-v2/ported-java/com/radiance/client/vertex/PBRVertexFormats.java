package com.radiance.client.vertex;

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
