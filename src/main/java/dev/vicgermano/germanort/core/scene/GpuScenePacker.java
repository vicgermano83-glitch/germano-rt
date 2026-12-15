package dev.vicgermano.germanort.core.scene;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.ArrayList;
import java.util.List;
import java.util.Objects;

/**
 * Packs renderer-neutral scene geometry into a stable GPU upload layout.
 *
 * Vertex layout (52 bytes): position.xyz, normal.xyz, color.rgba, uv.xy,
 * block light, sky light, material bits and section index.
 */
public final class GpuScenePacker {
    public static final int VERTEX_STRIDE_BYTES = 52;
    public static final int MAX_TOTAL_BYTES = 64 * 1024 * 1024;

    private GpuScenePacker() { }

    public static PackedScene pack(List<GeometryMeshSnapshot> meshes) {
        Objects.requireNonNull(meshes, "meshes");
        int vertexCount = 0;
        int indexCount = 0;
        for (GeometryMeshSnapshot mesh : meshes) {
            Objects.requireNonNull(mesh, "mesh");
            vertexCount = Math.addExact(vertexCount, mesh.vertexCount());
            indexCount = Math.addExact(indexCount, mesh.indices().length);
        }
        if (vertexCount == 0 || indexCount == 0) {
            throw new IllegalArgumentException("A GPU scene upload requires non-empty triangle geometry.");
        }

        int vertexBytes = Math.multiplyExact(vertexCount, VERTEX_STRIDE_BYTES);
        int indexBytes = Math.multiplyExact(indexCount, Integer.BYTES);
        if ((long) vertexBytes + indexBytes > MAX_TOTAL_BYTES) {
            throw new IllegalArgumentException("Packed scene exceeds the 64 MiB upload safety limit.");
        }

        ByteBuffer vertices = ByteBuffer.allocate(vertexBytes).order(ByteOrder.LITTLE_ENDIAN);
        ByteBuffer indices = ByteBuffer.allocate(indexBytes).order(ByteOrder.LITTLE_ENDIAN);
        List<MeshRange> ranges = new ArrayList<>(meshes.size());
        int firstVertex = 0;
        int firstIndex = 0;

        for (GeometryMeshSnapshot mesh : meshes) {
            float[] positions = mesh.positions();
            float[] normals = mesh.normals();
            float[] colors = mesh.colors();
            float[] uv = mesh.textureCoordinates();
            int[] blockLight = mesh.blockLight();
            int[] skyLight = mesh.skyLight();
            int[] materialBits = mesh.materialBits();
            int[] sectionIndices = mesh.sectionIndices();
            int[] meshIndices = mesh.indices();
            int meshVertices = mesh.vertexCount();

            for (int vertex = 0; vertex < meshVertices; vertex++) {
                int p = vertex * 3;
                int c = vertex * 4;
                int t = vertex * 2;
                // Sodium's compact positions are section-local; GPU geometry uses absolute world space.
                vertices.putFloat(positions[p] + mesh.sectionOriginX());
                vertices.putFloat(positions[p + 1] + mesh.sectionOriginY());
                vertices.putFloat(positions[p + 2] + mesh.sectionOriginZ());
                vertices.putFloat(normals[p]);
                vertices.putFloat(normals[p + 1]);
                vertices.putFloat(normals[p + 2]);
                vertices.putFloat(colors[c]);
                vertices.putFloat(colors[c + 1]);
                vertices.putFloat(colors[c + 2]);
                vertices.putFloat(colors[c + 3]);
                vertices.putFloat(uv[t]);
                vertices.putFloat(uv[t + 1]);
                vertices.put((byte) blockLight[vertex]);
                vertices.put((byte) skyLight[vertex]);
                vertices.put((byte) materialBits[vertex]);
                vertices.put((byte) sectionIndices[vertex]);
            }

            for (int index : meshIndices) {
                indices.putInt(Math.addExact(firstVertex, index));
            }
            ranges.add(new MeshRange(
                mesh.id(), mesh.renderLayer(),
                mesh.sectionOriginX(), mesh.sectionOriginY(), mesh.sectionOriginZ(),
                firstVertex, meshVertices, firstIndex, meshIndices.length
            ));
            firstVertex = Math.addExact(firstVertex, meshVertices);
            firstIndex = Math.addExact(firstIndex, meshIndices.length);
        }

        return new PackedScene(
            vertices.array(), indices.array(), vertexCount, indexCount / 3, List.copyOf(ranges)
        );
    }

    public record MeshRange(
        String id, String renderLayer,
        int originX, int originY, int originZ,
        int firstVertex, int vertexCount, int firstIndex, int indexCount
    ) { }

    public record PackedScene(
        byte[] vertexBytes, byte[] indexBytes,
        int vertexCount, int triangleCount, List<MeshRange> meshRanges
    ) {
        public PackedScene {
            Objects.requireNonNull(vertexBytes, "vertexBytes");
            Objects.requireNonNull(indexBytes, "indexBytes");
            meshRanges = List.copyOf(Objects.requireNonNull(meshRanges, "meshRanges"));
        }
    }
}
