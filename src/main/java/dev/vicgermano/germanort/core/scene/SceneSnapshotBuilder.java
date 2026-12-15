package dev.vicgermano.germanort.core.scene;

import java.util.ArrayList;
import java.util.List;
import java.util.Objects;

/** Single-use builder for publishing one complete scene snapshot. */
public final class SceneSnapshotBuilder {
    private final long frameId;
    private final long worldRevision;
    private final CameraSnapshot camera;
    private final List<MaterialSnapshot> materials = new ArrayList<>();
    private final List<MeshSnapshot> meshes = new ArrayList<>();
    private final List<LightSnapshot> lights = new ArrayList<>();
    private final List<GeometryMeshSnapshot> geometryMeshes = new ArrayList<>();
    private boolean built;

    public SceneSnapshotBuilder(long frameId, long worldRevision, CameraSnapshot camera) {
        this.frameId = frameId;
        this.worldRevision = worldRevision;
        this.camera = Objects.requireNonNull(camera, "camera");
    }

    public SceneSnapshotBuilder addMaterial(MaterialSnapshot material) {
        ensureOpen(); materials.add(Objects.requireNonNull(material, "material")); return this;
    }

    public SceneSnapshotBuilder addMesh(MeshSnapshot mesh) {
        ensureOpen(); meshes.add(Objects.requireNonNull(mesh, "mesh")); return this;
    }

    public SceneSnapshotBuilder addLight(LightSnapshot light) {
        ensureOpen(); lights.add(Objects.requireNonNull(light, "light")); return this;
    }

    public SceneSnapshotBuilder addGeometryMesh(GeometryMeshSnapshot mesh) {
        ensureOpen(); geometryMeshes.add(Objects.requireNonNull(mesh, "mesh")); return this;
    }

    public SceneSnapshot build() {
        ensureOpen();
        built = true;
        return new SceneSnapshot(frameId, worldRevision, camera, materials, meshes, lights, geometryMeshes);
    }

    private void ensureOpen() {
        if (built) throw new IllegalStateException("scene snapshot builder has already been used");
    }
}
