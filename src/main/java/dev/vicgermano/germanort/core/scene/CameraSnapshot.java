package dev.vicgermano.germanort.core.scene;

import java.util.Objects;

/** Immutable camera state captured for one renderer frame. */
public record CameraSnapshot(
    Vec3 position,
    Vec3 forward,
    Vec3 up,
    float verticalFovDegrees,
    float nearClip,
    float farClip
) {
    public CameraSnapshot {
        Objects.requireNonNull(position, "position");
        Objects.requireNonNull(forward, "forward");
        Objects.requireNonNull(up, "up");

        if (forward.lengthSquared() <= 1.0e-12f) {
            throw new IllegalArgumentException("forward must be non-zero");
        }
        if (up.lengthSquared() <= 1.0e-12f) {
            throw new IllegalArgumentException("up must be non-zero");
        }
        if (forward.cross(up).lengthSquared() <= 1.0e-12f) {
            throw new IllegalArgumentException("forward and up must not be parallel");
        }
        if (!Float.isFinite(verticalFovDegrees)
            || verticalFovDegrees <= 1.0f || verticalFovDegrees >= 179.0f) {
            throw new IllegalArgumentException("verticalFovDegrees must be between 1 and 179");
        }
        if (!Float.isFinite(nearClip) || nearClip <= 0.0f) {
            throw new IllegalArgumentException("nearClip must be finite and greater than zero");
        }
        if (!Float.isFinite(farClip) || farClip <= nearClip) {
            throw new IllegalArgumentException("farClip must be finite and greater than nearClip");
        }
    }
}
