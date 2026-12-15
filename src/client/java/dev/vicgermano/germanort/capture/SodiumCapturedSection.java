package dev.vicgermano.germanort.capture;

import dev.vicgermano.germanort.core.scene.GeometryMeshSnapshot;

import java.util.List;
import java.util.Objects;

/** Immutable CPU-owned geometry for one chunk section; raw Sodium buffers are not retained. */
public record SodiumCapturedSection(
    int sectionOriginX, int sectionOriginY, int sectionOriginZ,
    List<GeometryMeshSnapshot> meshes, long rawByteSize, long capturedAtNanos
) {
    public SodiumCapturedSection {
        meshes = List.copyOf(Objects.requireNonNull(meshes, "meshes"));
        if (meshes.isEmpty()) throw new IllegalArgumentException("meshes must not be empty");
        if (rawByteSize <= 0L) throw new IllegalArgumentException("rawByteSize must be positive");
        for (GeometryMeshSnapshot mesh : meshes) {
            if (mesh.sectionOriginX() != sectionOriginX || mesh.sectionOriginY() != sectionOriginY
                || mesh.sectionOriginZ() != sectionOriginZ) {
                throw new IllegalArgumentException("all meshes must belong to the section origin");
            }
        }
    }

    public int totalVertexCount() {
        return meshes.stream().mapToInt(GeometryMeshSnapshot::vertexCount).sum();
    }

    public int totalTriangleCount() {
        return meshes.stream().mapToInt(GeometryMeshSnapshot::triangleCount).sum();
    }

    public long cpuGeometryByteSize() {
        return meshes.stream().mapToLong(GeometryMeshSnapshot::cpuByteSize).sum();
    }
}
