package dev.vicgermano.germanort.core.scene;

import org.junit.jupiter.api.Test;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.List;

import static org.junit.jupiter.api.Assertions.assertEquals;

class GpuScenePackerTest {
    @Test
    void packsInterleavedVerticesAndRebasedTriangleIndices() {
        float[] positions = {
            0, 0, 0,
            1, 0, 0,
            1, 1, 0,
            0, 1, 0
        };
        float[] normals = {
            0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1
        };
        float[] colors = {
            1, 0, 0, 1, 1, 0, 0, 1,
            1, 0, 0, 1, 1, 0, 0, 1
        };
        float[] uv = {0, 0, 1, 0, 1, 1, 0, 1};
        int[] light = {0, 0, 0, 0};
        int[] sky = {15, 15, 15, 15};
        int[] material = {0, 0, 0, 0};
        int[] sections = {0, 0, 0, 0};
        int[] indices = {0, 1, 2, 2, 3, 0};

        GeometryMeshSnapshot mesh = new GeometryMeshSnapshot(
            "test-mesh", "SOLID", 16, 32, 48,
            positions, normals, colors, uv, light, sky, material, sections, indices
        );

        GpuScenePacker.PackedScene packed = GpuScenePacker.pack(List.of(mesh));

        assertEquals(4, packed.vertexCount());
        assertEquals(2, packed.triangleCount());
        assertEquals(208, packed.vertexBytes().length);
        assertEquals(24, packed.indexBytes().length);
        assertEquals(1, packed.meshRanges().size());
        assertEquals(16, packed.meshRanges().getFirst().originX());
        assertEquals(6, packed.meshRanges().getFirst().indexCount());

        ByteBuffer vertexData = ByteBuffer.wrap(packed.vertexBytes()).order(ByteOrder.LITTLE_ENDIAN);
        assertEquals(16.0f, vertexData.getFloat(0));
        assertEquals(32.0f, vertexData.getFloat(4));
        assertEquals(48.0f, vertexData.getFloat(8));
        assertEquals(0.0f, vertexData.getFloat(12));
        assertEquals(1.0f, vertexData.getFloat(24));

        ByteBuffer indexData = ByteBuffer.wrap(packed.indexBytes()).order(ByteOrder.LITTLE_ENDIAN);
        assertEquals(0, indexData.getInt(0));
        assertEquals(2, indexData.getInt(8));
        assertEquals(2, indexData.getInt(12));
        assertEquals(3, indexData.getInt(16));
    }
}
