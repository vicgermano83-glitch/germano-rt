package dev.vicgermano.germanort.core.scene;

import org.junit.jupiter.api.Test;

import java.util.List;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertNotSame;
import static org.junit.jupiter.api.Assertions.assertThrows;

class SceneSnapshotTest {
    private static final CameraSnapshot CAMERA = new CameraSnapshot(
        new Vec3(0.0f, 2.0f, 5.0f),
        new Vec3(0.0f, 0.0f, -1.0f),
        new Vec3(0.0f, 1.0f, 0.0f),
        70.0f,
        0.05f,
        512.0f
    );

    private static MaterialSnapshot material(String id) {
        return new MaterialSnapshot(
            id,
            new Vec3(0.8f, 0.7f, 0.6f),
            1.0f,
            0.0f,
            0.7f,
            Vec3.ZERO,
            MaterialSnapshot.AlphaMode.OPAQUE,
            "",
            ""
        );
    }

    private static MeshSnapshot triangle(String id, String materialId) {
        return new MeshSnapshot(
            id,
            materialId,
            new float[] {0, 0, 0, 1, 0, 0, 0, 1, 0},
            new float[] {0, 0, 1, 0, 0, 1, 0, 0, 1},
            new float[] {0, 0, 1, 0, 0, 1},
            new int[] {0, 1, 2}
        );
    }

    private static SceneSnapshot validScene() {
        return new SceneSnapshot(
            12L,
            3L,
            CAMERA,
            List.of(material("stone")),
            List.of(triangle("section-0-0-0", "stone")),
            List.of(new LightSnapshot(
                "sun",
                LightSnapshot.Type.DIRECTIONAL,
                Vec3.ZERO,
                new Vec3(0.2f, -1.0f, 0.1f),
                new Vec3(1.0f, 0.95f, 0.85f),
                2.0f,
                0.0f
            ))
        );
    }


    @Test
    void builderPublishesAnImmutableSingleUseSnapshot() {
        SceneSnapshotBuilder builder = new SceneSnapshotBuilder(22L, 4L, CAMERA);
        SceneSnapshot scene = builder
            .addMaterial(material("stone"))
            .addMesh(triangle("section", "stone"))
            .build();

        assertEquals(22L, scene.frameId());
        assertEquals(4L, scene.worldRevision());
        assertThrows(IllegalStateException.class, builder::build);
        assertThrows(IllegalStateException.class, () -> builder.addLight(
            new LightSnapshot(
                "sun", LightSnapshot.Type.DIRECTIONAL, Vec3.ZERO,
                new Vec3(0, -1, 0), new Vec3(1, 1, 1), 1.0f, 0.0f
            )
        ));
    }

    @Test
    void acceptsAWellFormedSceneAndReportsItsContents() {
        SceneSnapshot scene = validScene();

        assertEquals(12L, scene.frameId());
        assertEquals(3L, scene.worldRevision());
        assertEquals(1, scene.materials().size());
        assertEquals(1, scene.meshes().size());
        assertEquals(1, scene.lights().size());
        assertEquals(3, scene.meshes().getFirst().vertexCount());
        assertEquals(1, scene.meshes().getFirst().triangleCount());
    }

    @Test
    void meshBuffersAreCopiedOnInputAndOutput() {
        float[] positions = {0, 0, 0, 1, 0, 0, 0, 1, 0};
        MeshSnapshot mesh = new MeshSnapshot(
            "triangle",
            "stone",
            positions,
            new float[] {0, 0, 1, 0, 0, 1, 0, 0, 1},
            new float[] {0, 0, 1, 0, 0, 1},
            new int[] {0, 1, 2}
        );
        positions[0] = 99.0f;

        float[] firstRead = mesh.positions();
        assertEquals(0.0f, firstRead[0]);
        firstRead[0] = 42.0f;
        assertEquals(0.0f, mesh.positions()[0]);
        assertNotSame(firstRead, mesh.positions());
    }

    @Test
    void publishedCollectionsCannotBeModified() {
        SceneSnapshot scene = validScene();

        assertThrows(UnsupportedOperationException.class, () -> scene.materials().clear());
        assertThrows(UnsupportedOperationException.class, () -> scene.meshes().clear());
        assertThrows(UnsupportedOperationException.class, () -> scene.lights().clear());
    }

    @Test
    void rejectsMeshThatReferencesAnUnknownMaterial() {
        assertThrows(IllegalArgumentException.class, () -> new SceneSnapshot(
            1L, 1L, CAMERA, List.of(), List.of(triangle("mesh", "missing")), List.of()
        ));
    }

    @Test
    void rejectsDuplicateIdsWithinEachResourceKind() {
        assertThrows(IllegalArgumentException.class, () -> new SceneSnapshot(
            1L, 1L, CAMERA,
            List.of(material("stone"), material("stone")),
            List.of(),
            List.of()
        ));
        assertThrows(IllegalArgumentException.class, () -> new SceneSnapshot(
            1L, 1L, CAMERA,
            List.of(material("stone")),
            List.of(triangle("same", "stone"), triangle("same", "stone")),
            List.of()
        ));
    }

    @Test
    void rejectsIndicesOutsideTheVertexBuffer() {
        assertThrows(IllegalArgumentException.class, () -> new MeshSnapshot(
            "broken",
            "stone",
            new float[] {0, 0, 0, 1, 0, 0, 0, 1, 0},
            new float[] {0, 0, 1, 0, 0, 1, 0, 0, 1},
            new float[] {0, 0, 1, 0, 0, 1},
            new int[] {0, 1, 3}
        ));
    }

    @Test
    void rejectsDegenerateCameraAndInvalidMaterialValues() {
        assertThrows(IllegalArgumentException.class, () -> new CameraSnapshot(
            Vec3.ZERO,
            new Vec3(0, 1, 0),
            new Vec3(0, 2, 0),
            70.0f,
            0.1f,
            100.0f
        ));
        assertThrows(IllegalArgumentException.class, () -> new MaterialSnapshot(
            "bad",
            new Vec3(1, 1, 1),
            1.0f,
            0.0f,
            1.5f,
            Vec3.ZERO,
            MaterialSnapshot.AlphaMode.OPAQUE,
            "",
            ""
        ));
    }
}
