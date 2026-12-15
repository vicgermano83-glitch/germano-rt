package dev.vicgermano.germanort.core.scene;

/** Immutable finite three-dimensional value used by captured scene data. */
public record Vec3(float x, float y, float z) {
    public static final Vec3 ZERO = new Vec3(0.0f, 0.0f, 0.0f);

    public Vec3 {
        requireFinite(x, "x");
        requireFinite(y, "y");
        requireFinite(z, "z");
    }

    public float lengthSquared() {
        return x * x + y * y + z * z;
    }

    public float dot(Vec3 other) {
        if (other == null) {
            throw new IllegalArgumentException("other must not be null");
        }
        return x * other.x + y * other.y + z * other.z;
    }

    public Vec3 cross(Vec3 other) {
        if (other == null) {
            throw new IllegalArgumentException("other must not be null");
        }
        return new Vec3(
            y * other.z - z * other.y,
            z * other.x - x * other.z,
            x * other.y - y * other.x
        );
    }

    private static void requireFinite(float value, String name) {
        if (!Float.isFinite(value)) {
            throw new IllegalArgumentException(name + " must be finite");
        }
    }
}
