package dev.vicgermano.germanort.core.scene;

import java.util.HashSet;
import java.util.List;
import java.util.Objects;
import java.util.Set;

/** Immutable scene data published by a capture adapter for one rendered frame. */
public record SceneSnapshot(
    long frameId, long worldRevision, CameraSnapshot camera,
    List<MaterialSnapshot> materials, List<MeshSnapshot> meshes, List<LightSnapshot> lights,
    List<GeometryMeshSnapshot> geometryMeshes
) {
    /** Compatibility constructor for scenes without captured chunk geometry. */
    public SceneSnapshot(long frameId, long worldRevision, CameraSnapshot camera,
        List<MaterialSnapshot> materials, List<MeshSnapshot> meshes, List<LightSnapshot> lights) {
        this(frameId, worldRevision, camera, materials, meshes, lights, List.of());
    }

    public SceneSnapshot {
        if (frameId < 0L) throw new IllegalArgumentException("frameId must be non-negative");
        if (worldRevision < 0L) throw new IllegalArgumentException("worldRevision must be non-negative");
        Objects.requireNonNull(camera, "camera");
        materials = List.copyOf(Objects.requireNonNull(materials, "materials"));
        meshes = List.copyOf(Objects.requireNonNull(meshes, "meshes"));
        lights = List.copyOf(Objects.requireNonNull(lights, "lights"));
        geometryMeshes = List.copyOf(Objects.requireNonNull(geometryMeshes, "geometryMeshes"));

        Set<String> materialIds = collectUniqueIds(materials.stream().map(MaterialSnapshot::id).toList(), "material");
        collectUniqueIds(meshes.stream().map(MeshSnapshot::id).toList(), "mesh");
        collectUniqueIds(lights.stream().map(LightSnapshot::id).toList(), "light");
        collectUniqueIds(geometryMeshes.stream().map(GeometryMeshSnapshot::id).toList(), "geometry mesh");
        for (MeshSnapshot mesh : meshes) {
            if (!materialIds.contains(mesh.materialId())) {
                throw new IllegalArgumentException("mesh '" + mesh.id()
                    + "' references missing material '" + mesh.materialId() + "'");
            }
        }
    }

    private static Set<String> collectUniqueIds(List<String> ids, String kind) {
        Set<String> unique = new HashSet<>();
        for (String id : ids) {
            if (!unique.add(id)) throw new IllegalArgumentException("duplicate " + kind + " id: " + id);
        }
        return unique;
    }
}
