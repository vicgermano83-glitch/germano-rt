package dev.vicgermano.germanort.core.scene;

import org.junit.jupiter.api.Test;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;

class CameraViewProjectionTest {
    @Test
    void projectsForwardPointIntoVulkanClipDepth() {
        CameraSnapshot camera = new CameraSnapshot(
            new Vec3(0, 0, 0), new Vec3(0, 0, 1), new Vec3(0, 1, 0), 70, 0.1f, 100
        );
        float[] matrix = CameraViewProjection.create(camera, 320, 180);

        float[] clip = transform(matrix, 0, 0, 5, 1);
        assertEquals(0.0f, clip[0] / clip[3], 1.0e-6f);
        assertEquals(0.0f, clip[1] / clip[3], 1.0e-6f);
        assertTrue(clip[2] / clip[3] > 0.0f && clip[2] / clip[3] < 1.0f);
    }

    @Test
    void tracksTranslatedWorldCameraPosition() {
        CameraSnapshot camera = new CameraSnapshot(
            new Vec3(32, 70, -16), new Vec3(0, 0, 1), new Vec3(0, 1, 0), 70, 0.1f, 100
        );
        float[] clip = transform(CameraViewProjection.create(camera, 320, 180), 32, 70, -11, 1);
        assertEquals(0.0f, clip[0] / clip[3], 1.0e-6f);
        assertEquals(0.0f, clip[1] / clip[3], 1.0e-6f);
    }

    @Test
    void supportsCameraFacingAlongPositiveXAxis() {
        CameraSnapshot camera = new CameraSnapshot(
            new Vec3(10, 20, 30), new Vec3(1, 0, 0), new Vec3(0, 1, 0), 70, 0.1f, 100
        );
        float[] clip = transform(CameraViewProjection.create(camera, 320, 180), 15, 20, 30, 1);
        assertEquals(0.0f, clip[0] / clip[3], 1.0e-6f);
        assertEquals(0.0f, clip[1] / clip[3], 1.0e-6f);
        assertTrue(clip[2] / clip[3] > 0.0f && clip[2] / clip[3] < 1.0f);
    }

    @Test
    void flipsWorldUpTowardTheTopOfVulkanFramebuffer() {
        CameraSnapshot camera = new CameraSnapshot(
            new Vec3(0, 0, 0), new Vec3(0, 0, 1), new Vec3(0, 1, 0), 70, 0.1f, 100
        );
        float[] clip = transform(CameraViewProjection.create(camera, 320, 180), 0, 1, 5, 1);
        assertTrue(clip[1] / clip[3] < 0.0f);
    }

    @Test
    void rejectsPointsBehindCameraThroughNegativeClipW() {
        CameraSnapshot camera = new CameraSnapshot(
            new Vec3(0, 0, 0), new Vec3(0, 0, 1), new Vec3(0, 1, 0), 70, 0.1f, 100
        );
        float[] clip = transform(CameraViewProjection.create(camera, 320, 180), 0, 0, -2, 1);
        assertTrue(clip[3] < 0.0f);
    }

    private static float[] transform(float[] m, float x, float y, float z, float w) {
        return new float[] {
            m[0] * x + m[4] * y + m[8] * z + m[12] * w,
            m[1] * x + m[5] * y + m[9] * z + m[13] * w,
            m[2] * x + m[6] * y + m[10] * z + m[14] * w,
            m[3] * x + m[7] * y + m[11] * z + m[15] * w
        };
    }
}
