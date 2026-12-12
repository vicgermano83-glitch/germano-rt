package dev.vicgermano.germanort.core.scene;

import org.junit.jupiter.api.Test;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;

import static org.junit.jupiter.api.Assertions.assertArrayEquals;
import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertThrows;
import static org.junit.jupiter.api.Assertions.assertTrue;

class PackedChunkVertexDecoderTest {
    @Test
    void decodesCompactQuadIntoRendererNeutralTriangles() {
        byte[] packed = makeQuad();
        GeometryMeshSnapshot mesh = PackedChunkVertexDecoder.decode(
            32, 64, -16, "SOLID", 4, PackedChunkVertexDecoder.STRIDE_BYTES, packed);

        assertEquals("sodium-section:32:64:-16:SOLID", mesh.id());
        assertEquals(32, mesh.sectionOriginX());
        assertEquals(64, mesh.sectionOriginY());
        assertEquals(-16, mesh.sectionOriginZ());
        assertEquals(4, mesh.vertexCount());
        assertEquals(2, mesh.triangleCount());
        assertArrayEquals(new int[] {0, 1, 2, 2, 3, 0}, mesh.indices());

        float[] positions = mesh.positions();
        assertEquals(0.0f, positions[0], 0.0001f);
        assertEquals(0.0f, positions[1], 0.0001f);
        assertEquals(0.0f, positions[2], 0.0001f);
        assertEquals(1.0f, positions[3], 0.0001f);
        assertEquals(0.0f, positions[4], 0.0001f);
        assertEquals(1.0f, positions[7], 0.0001f);

        float[] normals = mesh.normals();
        for (int vertex = 0; vertex < 4; vertex++) {
            int offset = vertex * 3;
            assertEquals(0.0f, normals[offset], 0.0001f);
            assertEquals(0.0f, normals[offset + 1], 0.0001f);
            assertEquals(1.0f, normals[offset + 2], 0.0001f);
        }

        float[] colors = mesh.colors();
        assertEquals(0x33 / 255.0f, colors[0], 0.0001f);
        assertEquals(0x66 / 255.0f, colors[1], 0.0001f);
        assertEquals(0x99 / 255.0f, colors[2], 0.0001f);
        assertEquals(1.0f, colors[3], 0.0001f);

        float[] uv = mesh.textureCoordinates();
        assertEquals(0.25f, uv[0], 0.0001f);
        assertEquals(0.75f, uv[1], 0.0001f);
        assertEquals(120, mesh.blockLight()[0]);
        assertEquals(192, mesh.skyLight()[0]);
        assertEquals(0x5A, mesh.materialBits()[0]);
        assertEquals(0x12, mesh.sectionIndices()[0]);
        assertTrue(mesh.cpuByteSize() > packed.length);
    }

    @Test
    void rejectsUnknownStrideAndIncompleteQuads() {
        byte[] packed = makeQuad();
        assertThrows(IllegalArgumentException.class, () -> PackedChunkVertexDecoder.decode(
            0, 0, 0, "SOLID", 4, 24, packed));
        assertThrows(IllegalArgumentException.class, () -> PackedChunkVertexDecoder.decode(
            0, 0, 0, "SOLID", 3, PackedChunkVertexDecoder.STRIDE_BYTES, new byte[60]));
    }

    @Test
    void contentHashChangesWhenMeshAttributesChangeWithoutChangingMeshShape() {
        GeometryMeshSnapshot original = PackedChunkVertexDecoder.decode(
            0, 0, 0, "SOLID", 4, PackedChunkVertexDecoder.STRIDE_BYTES, makeQuad());

        float[] changedPositions = original.positions();
        changedPositions[0] = 0.5f;
        GeometryMeshSnapshot changed = new GeometryMeshSnapshot(
            original.id(), original.renderLayer(),
            original.sectionOriginX(), original.sectionOriginY(), original.sectionOriginZ(),
            changedPositions, original.normals(), original.colors(), original.textureCoordinates(),
            original.blockLight(), original.skyLight(), original.materialBits(), original.sectionIndices(),
            original.indices());

        assertEquals(original.vertexCount(), changed.vertexCount());
        assertEquals(original.triangleCount(), changed.triangleCount());
        assertTrue(original.contentHash() != changed.contentHash());
        assertEquals(original.contentHash(), PackedChunkVertexDecoder.decode(
            0, 0, 0, "SOLID", 4, PackedChunkVertexDecoder.STRIDE_BYTES, makeQuad()).contentHash());
    }

    @Test
    void geometryBuffersAreDefensiveCopies() {
        GeometryMeshSnapshot mesh = PackedChunkVertexDecoder.decode(
            0, 0, 0, "SOLID", 4, PackedChunkVertexDecoder.STRIDE_BYTES, makeQuad());
        float[] positions = mesh.positions();
        positions[0] = 900.0f;
        assertEquals(0.0f, mesh.positions()[0], 0.0001f);
    }

    private static byte[] makeQuad() {
        ByteBuffer data = ByteBuffer.allocate(4 * PackedChunkVertexDecoder.STRIDE_BYTES)
            .order(ByteOrder.LITTLE_ENDIAN);
        writeVertex(data, 0, 0.0f, 0.0f, 0.0f);
        writeVertex(data, 1, 1.0f, 0.0f, 0.0f);
        writeVertex(data, 2, 1.0f, 1.0f, 0.0f);
        writeVertex(data, 3, 0.0f, 1.0f, 0.0f);
        return data.array();
    }

    private static void writeVertex(ByteBuffer data, int vertex, float x, float y, float z) {
        int xBits = quantizePosition(x);
        int yBits = quantizePosition(y);
        int zBits = quantizePosition(z);
        int high = (xBits >>> 10) & 0x3FF
            | (((yBits >>> 10) & 0x3FF) << 10)
            | (((zBits >>> 10) & 0x3FF) << 20);
        int low = (xBits & 0x3FF) | ((yBits & 0x3FF) << 10) | ((zBits & 0x3FF) << 20);
        int offset = vertex * PackedChunkVertexDecoder.STRIDE_BYTES;
        data.putInt(offset, high);
        data.putInt(offset + 4, low);
        data.putInt(offset + 8, 0xFF336699);
        int u = encodeTexture(0.25f, 0.5f);
        int v = encodeTexture(0.75f, 0.5f);
        data.putInt(offset + 12, u | (v << 16));
        data.putInt(offset + 16, 120 | (192 << 8) | (0x5A << 16) | (0x12 << 24));
    }

    private static int quantizePosition(float value) {
        return (int) (((8.0f + value) / 32.0f) * (1 << 20));
    }

    private static int encodeTexture(float value, float center) {
        int bias = value < center ? 1 : -1;
        int quantized = Math.round(value * ((1 << 15) - 1)) + bias;
        return (quantized & 0x7FFF) | ((bias < 0 ? 1 : 0) << 15);
    }
}
