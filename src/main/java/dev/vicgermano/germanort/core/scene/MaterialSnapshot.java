package dev.vicgermano.germanort.core.scene;

import java.util.Objects;

/**
 * Renderer-neutral material description.
 *
 * <p>Texture keys are identifiers supplied by the future Minecraft capture
 * adapter. An empty key means that the channel has no captured texture.</p>
 */
public record MaterialSnapshot(
    String id,
    Vec3 baseColor,
    float opacity,
    float metallic,
    float roughness,
    Vec3 emissive,
    AlphaMode alphaMode,
    String albedoTextureKey,
    String normalTextureKey
) {
    public enum AlphaMode {
        OPAQUE,
        MASK,
        BLEND
    }

    public MaterialSnapshot {
        requireId(id, "id");
        Objects.requireNonNull(baseColor, "baseColor");
        Objects.requireNonNull(emissive, "emissive");
        Objects.requireNonNull(alphaMode, "alphaMode");
        Objects.requireNonNull(albedoTextureKey, "albedoTextureKey");
        Objects.requireNonNull(normalTextureKey, "normalTextureKey");

        requireUnit(baseColor.x(), "baseColor.x");
        requireUnit(baseColor.y(), "baseColor.y");
        requireUnit(baseColor.z(), "baseColor.z");
        requireUnit(opacity, "opacity");
        requireUnit(metallic, "metallic");
        requireUnit(roughness, "roughness");

        if (emissive.x() < 0.0f || emissive.y() < 0.0f || emissive.z() < 0.0f) {
            throw new IllegalArgumentException("emissive components must not be negative");
        }
    }

    private static void requireId(String value, String name) {
        if (value == null || value.isBlank()) {
            throw new IllegalArgumentException(name + " must not be blank");
        }
    }

    private static void requireUnit(float value, String name) {
        if (!Float.isFinite(value) || value < 0.0f || value > 1.0f) {
            throw new IllegalArgumentException(name + " must be finite and in [0, 1]");
        }
    }
}
