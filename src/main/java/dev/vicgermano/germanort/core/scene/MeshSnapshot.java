package dev.vicgermano.germanort.core.scene;

import java.util.Objects;

/**
 * Immutable triangle mesh copied out of a Minecraft capture operation.
 *
 * <p>Positions and normals use three floats per vertex, texture coordinates
 * use two floats per vertex, and indices describe triangles. Arrays are copied
 * both on input and output so worker threads cannot mutate a published frame.</p>
 */
public final class MeshSnapshot {
    private final String id;
    private final String materialId;
    private final float[] positions;
    private final float[] normals;
    private final float[] textureCoordinates;
    private final int[] indices;

    public MeshSnapshot(
        String id,
        String materialId,
        float[] positions,
        float[] normals,
        float[] textureCoordinates,
        int[] indices
    ) {
        this.id = requireId(id, "id");
        this.materialId = requireId(materialId, "materialId");
        Objects.requireNonNull(positions, "positions");
        Objects.requireNonNull(normals, "normals");
        Objects.requireNonNull(textureCoordinates, "textureCoordinates");
        Objects.requireNonNull(indices, "indices");

        if (positions.length < 9 || positions.length % 3 != 0) {
            throw new IllegalArgumentException("positions must contain at least three xyz vertices");
        }

        int vertexCount = positions.length / 3;
        if (normals.length != positions.length) {
            throw new IllegalArgumentException("normals must contain one xyz normal per vertex");
        }
        if (textureCoordinates.length != vertexCount * 2) {
            throw new IllegalArgumentException("textureCoordinates must contain one uv pair per vertex");
        }
        if (indices.length < 3 || indices.length % 3 != 0) {
            throw new IllegalArgumentException("indices must contain one or more complete triangles");
        }

        requireFinite(positions, "positions");
        requireFinite(normals, "normals");
        requireFinite(textureCoordinates, "textureCoordinates");
        for (int index : indices) {
            if (index < 0 || index >= vertexCount) {
                throw new IllegalArgumentException("index " + index + " is outside vertex range 0.." + (vertexCount - 1));
            }
        }

        this.positions = positions.clone();
        this.normals = normals.clone();
        this.textureCoordinates = textureCoordinates.clone();
        this.indices = indices.clone();
    }

    public String id() {
        return id;
    }

    public String materialId() {
        return materialId;
    }

    public int vertexCount() {
        return positions.length / 3;
    }

    public int triangleCount() {
        return indices.length / 3;
    }

    public float[] positions() {
        return positions.clone();
    }

    public float[] normals() {
        return normals.clone();
    }

    public float[] textureCoordinates() {
        return textureCoordinates.clone();
    }

    public int[] indices() {
        return indices.clone();
    }

    private static String requireId(String value, String name) {
        if (value == null || value.isBlank()) {
            throw new IllegalArgumentException(name + " must not be blank");
        }
        return value;
    }

    private static void requireFinite(float[] values, String name) {
        for (float value : values) {
            if (!Float.isFinite(value)) {
                throw new IllegalArgumentException(name + " must contain only finite values");
            }
        }
    }
}
