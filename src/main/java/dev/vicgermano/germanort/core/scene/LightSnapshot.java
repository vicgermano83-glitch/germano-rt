package dev.vicgermano.germanort.core.scene;

import java.util.Objects;

/** Immutable light description independent of Minecraft and Vulkan types. */
public record LightSnapshot(
    String id,
    Type type,
    Vec3 position,
    Vec3 direction,
    Vec3 color,
    float intensity,
    float radius
) {
    public enum Type {
        POINT,
        DIRECTIONAL
    }

    public LightSnapshot {
        if (id == null || id.isBlank()) {
            throw new IllegalArgumentException("id must not be blank");
        }
        Objects.requireNonNull(type, "type");
        Objects.requireNonNull(position, "position");
        Objects.requireNonNull(direction, "direction");
        Objects.requireNonNull(color, "color");

        requireUnit(color.x(), "color.x");
        requireUnit(color.y(), "color.y");
        requireUnit(color.z(), "color.z");

        if (!Float.isFinite(intensity) || intensity < 0.0f) {
            throw new IllegalArgumentException("intensity must be finite and non-negative");
        }
        if (!Float.isFinite(radius) || radius < 0.0f) {
            throw new IllegalArgumentException("radius must be finite and non-negative");
        }
        if (type == Type.POINT && radius <= 0.0f) {
            throw new IllegalArgumentException("point lights must have a positive radius");
        }
        if (type == Type.DIRECTIONAL && direction.lengthSquared() <= 1.0e-12f) {
            throw new IllegalArgumentException("directional lights must have a non-zero direction");
        }
    }

    private static void requireUnit(float value, String name) {
        if (!Float.isFinite(value) || value < 0.0f || value > 1.0f) {
            throw new IllegalArgumentException(name + " must be finite and in [0, 1]");
        }
    }
}
