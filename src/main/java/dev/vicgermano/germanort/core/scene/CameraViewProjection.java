package dev.vicgermano.germanort.core.scene;

/** Builds a Vulkan zero-to-one clip-space view-projection matrix from a captured Minecraft camera. */
public final class CameraViewProjection {
    private CameraViewProjection() { }

    /**
     * Returns a column-major matrix suitable for a GLSL mat4 push constant.
     * Camera forward is the direction into the scene; Vulkan's framebuffer Y axis is flipped here.
     */
    public static float[] create(CameraSnapshot camera, int width, int height) {
        if (camera == null) throw new IllegalArgumentException("camera must not be null");
        if (width <= 0 || height <= 0) throw new IllegalArgumentException("viewport dimensions must be positive");

        Vec3 forward = normalize(camera.forward());
        Vec3 suppliedUp = normalize(camera.up());
        Vec3 right = normalize(suppliedUp.cross(forward));
        Vec3 up = normalize(forward.cross(right));
        Vec3 eye = camera.position();

        float[] view = new float[16];
        view[0] = right.x(); view[4] = right.y(); view[8] = right.z(); view[12] = -right.dot(eye);
        view[1] = up.x(); view[5] = up.y(); view[9] = up.z(); view[13] = -up.dot(eye);
        view[2] = -forward.x(); view[6] = -forward.y(); view[10] = -forward.z(); view[14] = forward.dot(eye);
        view[15] = 1.0f;

        float near = camera.nearClip();
        float far = camera.farClip();
        float focal = (float) (1.0 / Math.tan(Math.toRadians(camera.verticalFovDegrees()) * 0.5));
        float aspect = (float) width / (float) height;
        float[] projection = new float[16];
        projection[0] = focal / aspect;
        projection[5] = -focal;
        projection[10] = far / (near - far);
        projection[11] = -1.0f;
        projection[14] = (far * near) / (near - far);

        return multiply(projection, view);
    }

    private static Vec3 normalize(Vec3 value) {
        float lengthSquared = value.lengthSquared();
        if (lengthSquared <= 1.0e-12f) throw new IllegalArgumentException("camera basis vector is too small");
        float inverseLength = (float) (1.0 / Math.sqrt(lengthSquared));
        return new Vec3(value.x() * inverseLength, value.y() * inverseLength, value.z() * inverseLength);
    }

    private static float[] multiply(float[] left, float[] right) {
        float[] result = new float[16];
        for (int column = 0; column < 4; column++) {
            for (int row = 0; row < 4; row++) {
                result[column * 4 + row] =
                    left[row] * right[column * 4]
                    + left[4 + row] * right[column * 4 + 1]
                    + left[8 + row] * right[column * 4 + 2]
                    + left[12 + row] * right[column * 4 + 3];
            }
        }
        return result;
    }
}
