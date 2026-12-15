package dev.vicgermano.germanort.core.scene;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.Objects;

/**
 * Pure-Java decoder for Sodium 0.9.2 CompactChunkVertex records (20 bytes).
 * The output does not retain Sodium, Minecraft, Fabric or graphics objects.
 */
public final class PackedChunkVertexDecoder {
    public static final int STRIDE_BYTES = 20;
    public static final int VERTICES_PER_QUAD = 4;
    private static final int POSITION_MAX_VALUE = 1 << 20;
    private static final float POSITION_RANGE = 32.0f;
    private static final float POSITION_ORIGIN = 8.0f;
    private static final float TEXTURE_MAX_VALUE = 1 << 15;

    private PackedChunkVertexDecoder() { }

    public static GeometryMeshSnapshot decode(
        int originX, int originY, int originZ, String layer,
        int vertexCount, int strideBytes, byte[] vertexData
    ) {
        Objects.requireNonNull(layer, "layer");
        Objects.requireNonNull(vertexData, "vertexData");
        if (vertexCount < VERTICES_PER_QUAD || vertexCount % VERTICES_PER_QUAD != 0) {
            throw new IllegalArgumentException("compact chunk meshes must contain complete four-vertex quads");
        }
        if (strideBytes != STRIDE_BYTES) {
            throw new IllegalArgumentException("unsupported vertex stride " + strideBytes + "; expected " + STRIDE_BYTES);
        }
        int expectedLength = Math.multiplyExact(vertexCount, STRIDE_BYTES);
        if (vertexData.length != expectedLength) {
            throw new IllegalArgumentException("vertex data length does not match vertex count and stride");
        }

        float[] positions = new float[vertexCount * 3];
        float[] normals = new float[vertexCount * 3];
        float[] colors = new float[vertexCount * 4];
        float[] uv = new float[vertexCount * 2];
        int[] blockLight = new int[vertexCount];
        int[] skyLight = new int[vertexCount];
        int[] materialBits = new int[vertexCount];
        int[] sectionIndices = new int[vertexCount];
        int[] indices = new int[(vertexCount / 4) * 6];
        ByteBuffer input = ByteBuffer.wrap(vertexData).order(ByteOrder.LITTLE_ENDIAN);

        for (int vertex = 0; vertex < vertexCount; vertex++) {
            int offset = vertex * STRIDE_BYTES;
            int high = input.getInt(offset);
            int low = input.getInt(offset + 4);
            int argb = input.getInt(offset + 8);
            int packedUv = input.getInt(offset + 12);
            int lightAndData = input.getInt(offset + 16);

            int x = ((low >>> 0) & 0x3FF) | (((high >>> 0) & 0x3FF) << 10);
            int y = ((low >>> 10) & 0x3FF) | (((high >>> 10) & 0x3FF) << 10);
            int z = ((low >>> 20) & 0x3FF) | (((high >>> 20) & 0x3FF) << 10);
            int p = vertex * 3;
            positions[p] = decodePosition(x);
            positions[p + 1] = decodePosition(y);
            positions[p + 2] = decodePosition(z);

            int c = vertex * 4;
            colors[c] = ((argb >>> 16) & 0xFF) / 255.0f;
            colors[c + 1] = ((argb >>> 8) & 0xFF) / 255.0f;
            colors[c + 2] = (argb & 0xFF) / 255.0f;
            colors[c + 3] = ((argb >>> 24) & 0xFF) / 255.0f;

            int t = vertex * 2;
            uv[t] = decodeTexture(packedUv & 0xFFFF);
            uv[t + 1] = decodeTexture((packedUv >>> 16) & 0xFFFF);
            blockLight[vertex] = lightAndData & 0xFF;
            skyLight[vertex] = (lightAndData >>> 8) & 0xFF;
            materialBits[vertex] = (lightAndData >>> 16) & 0xFF;
            sectionIndices[vertex] = (lightAndData >>> 24) & 0xFF;
        }

        int out = 0;
        for (int quad = 0; quad < vertexCount; quad += 4) {
            indices[out++] = quad;
            indices[out++] = quad + 1;
            indices[out++] = quad + 2;
            indices[out++] = quad + 2;
            indices[out++] = quad + 3;
            indices[out++] = quad;
            calculateQuadNormal(positions, normals, quad);
        }

        String id = "sodium-section:" + originX + ":" + originY + ":" + originZ + ":" + layer;
        return new GeometryMeshSnapshot(
            id, layer, originX, originY, originZ, positions, normals, colors, uv,
            blockLight, skyLight, materialBits, sectionIndices, indices
        );
    }

    private static float decodePosition(int packed) {
        return packed * (POSITION_RANGE / POSITION_MAX_VALUE) - POSITION_ORIGIN;
    }

    private static float decodeTexture(int packed) {
        int quantized = packed & 0x7FFF;
        int bias = (packed & 0x8000) != 0 ? -1 : 1;
        return (quantized - bias) / (TEXTURE_MAX_VALUE - 1.0f);
    }

    private static void calculateQuadNormal(float[] positions, float[] normals, int firstVertex) {
        int a = firstVertex * 3;
        int b = (firstVertex + 1) * 3;
        int c = (firstVertex + 2) * 3;
        float ax = positions[b] - positions[a];
        float ay = positions[b + 1] - positions[a + 1];
        float az = positions[b + 2] - positions[a + 2];
        float bx = positions[c] - positions[a];
        float by = positions[c + 1] - positions[a + 1];
        float bz = positions[c + 2] - positions[a + 2];
        float nx = ay * bz - az * by;
        float ny = az * bx - ax * bz;
        float nz = ax * by - ay * bx;
        float len2 = nx * nx + ny * ny + nz * nz;
        if (len2 > 1.0e-20f) {
            float inv = (float) (1.0 / Math.sqrt(len2));
            nx *= inv; ny *= inv; nz *= inv;
        } else {
            nx = 0.0f; ny = 0.0f; nz = 0.0f;
        }
        for (int vertex = firstVertex; vertex < firstVertex + 4; vertex++) {
            int offset = vertex * 3;
            normals[offset] = nx;
            normals[offset + 1] = ny;
            normals[offset + 2] = nz;
        }
    }
}
