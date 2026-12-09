package com.radiance.mixins.opengl_ui;

/**
 * Disabled for Minecraft 26.3.
 *
 * The legacy TextureUtil.prepareImage hook no longer exists. Texture resource
 * tracking must be reimplemented against RenderPearl GpuDevice/GpuTexture
 * lifecycle before a replacement Mixin can safely be registered.
 */
public final class OpenGLUiTextureUtilMixins {
    private OpenGLUiTextureUtilMixins() {
    }
}
