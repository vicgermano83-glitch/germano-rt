package dev.vicgermano.germanort.core.scene;

import java.util.Objects;

/** Immutable, renderer-neutral triangle geometry captured from a chunk section. */
public final class GeometryMeshSnapshot {
    private static final long HASH_OFFSET_BASIS = 0xCBF29CE484222325L;
    private static final long HASH_PRIME = 0x100000001B3L;

    private final String id;
    private final String renderLayer;
    private final int sectionOriginX, sectionOriginY, sectionOriginZ;
    private final float[] positions, normals, colors, textureCoordinates;
    private final int[] blockLight, skyLight, materialBits, sectionIndices, indices;
    private final long contentHash;

    public GeometryMeshSnapshot(
        String id, String renderLayer, int sectionOriginX, int sectionOriginY, int sectionOriginZ,
        float[] positions, float[] normals, float[] colors, float[] textureCoordinates,
        int[] blockLight, int[] skyLight, int[] materialBits, int[] sectionIndices, int[] indices
    ) {
        this.id = requireText(id, "id");
        this.renderLayer = requireText(renderLayer, "renderLayer");
        Objects.requireNonNull(positions, "positions");
        Objects.requireNonNull(normals, "normals");
        Objects.requireNonNull(colors, "colors");
        Objects.requireNonNull(textureCoordinates, "textureCoordinates");
        Objects.requireNonNull(blockLight, "blockLight");
        Objects.requireNonNull(skyLight, "skyLight");
        Objects.requireNonNull(materialBits, "materialBits");
        Objects.requireNonNull(sectionIndices, "sectionIndices");
        Objects.requireNonNull(indices, "indices");

        if (positions.length < 9 || positions.length % 3 != 0) {
            throw new IllegalArgumentException("positions must contain at least three xyz vertices");
        }
        int vertexCount = positions.length / 3;
        if (normals.length != positions.length) {
            throw new IllegalArgumentException("normals must contain one xyz normal per vertex");
        }
        if (colors.length != vertexCount * 4 || textureCoordinates.length != vertexCount * 2) {
            throw new IllegalArgumentException("colors and textureCoordinates must contain rgba and uv per vertex");
        }
        requireVertexArrayLength(blockLight, vertexCount, "blockLight");
        requireVertexArrayLength(skyLight, vertexCount, "skyLight");
        requireVertexArrayLength(materialBits, vertexCount, "materialBits");
        requireVertexArrayLength(sectionIndices, vertexCount, "sectionIndices");
        if (indices.length < 3 || indices.length % 3 != 0) {
            throw new IllegalArgumentException("indices must contain complete triangles");
        }

        requireFinite(positions, "positions");
        requireFinite(normals, "normals");
        requireFinite(colors, "colors");
        requireFinite(textureCoordinates, "textureCoordinates");
        requireUnsignedBytes(blockLight, "blockLight");
        requireUnsignedBytes(skyLight, "skyLight");
        requireUnsignedBytes(materialBits, "materialBits");
        requireUnsignedBytes(sectionIndices, "sectionIndices");
        for (float color : colors) {
            if (color < 0.0f || color > 1.0f) {
                throw new IllegalArgumentException("colors must be normalized to [0, 1]");
            }
        }
        for (int index : indices) {
            if (index < 0 || index >= vertexCount) {
                throw new IllegalArgumentException("index " + index + " is outside vertex range 0.. " + (vertexCount - 1));
            }
        }

        this.sectionOriginX = sectionOriginX;
        this.sectionOriginY = sectionOriginY;
        this.sectionOriginZ = sectionOriginZ;
        this.positions = positions.clone();
        this.normals = normals.clone();
        this.colors = colors.clone();
        this.textureCoordinates = textureCoordinates.clone();
        this.blockLight = blockLight.clone();
        this.skyLight = skyLight.clone();
        this.materialBits = materialBits.clone();
        this.sectionIndices = sectionIndices.clone();
        this.indices = indices.clone();
        this.contentHash = calculateContentHash();
    }

    public String id() { return id; }
    public String renderLayer() { return renderLayer; }
    public int sectionOriginX() { return sectionOriginX; }
    public int sectionOriginY() { return sectionOriginY; }
    public int sectionOriginZ() { return sectionOriginZ; }
    public int vertexCount() { return positions.length / 3; }
    public int triangleCount() { return indices.length / 3; }

    /**
     * Stable fingerprint of all captured vertex attributes and topology.
     * Unlike the mesh ID and element counts, this changes when a remesh changes
     * block positions, light, color, UVs, material flags or indices.
     */
    public long contentHash() { return contentHash; }

    public float[] positions() { return positions.clone(); }
    public float[] normals() { return normals.clone(); }
    public float[] colors() { return colors.clone(); }
    public float[] textureCoordinates() { return textureCoordinates.clone(); }
    public int[] blockLight() { return blockLight.clone(); }
    public int[] skyLight() { return skyLight.clone(); }
    public int[] materialBits() { return materialBits.clone(); }
    public int[] sectionIndices() { return sectionIndices.clone(); }
    public int[] indices() { return indices.clone(); }

    /** Approximate primitive-array storage, excluding JVM object overhead. */
    public long cpuByteSize() {
        return 4L * (positions.length + normals.length + colors.length + textureCoordinates.length
            + blockLight.length + skyLight.length + materialBits.length + sectionIndices.length + indices.length);
    }

    private long calculateContentHash() {
        long hash = HASH_OFFSET_BASIS;
        hash = mix(hash, id.hashCode());
        hash = mix(hash, renderLayer.hashCode());
        hash = mix(hash, sectionOriginX);
        hash = mix(hash, sectionOriginY);
        hash = mix(hash, sectionOriginZ);

        hash = mix(hash, positions.length);
        for (float value : positions) hash = mix(hash, Float.floatToIntBits(value));
        hash = mix(hash, normals.length);
        for (float value : normals) hash = mix(hash, Float.floatToIntBits(value));
        hash = mix(hash, colors.length);
        for (float value : colors) hash = mix(hash, Float.floatToIntBits(value));
        hash = mix(hash, textureCoordinates.length);
        for (float value : textureCoordinates) hash = mix(hash, Float.floatToIntBits(value));

        hash = mix(hash, blockLight.length);
        for (int value : blockLight) hash = mix(hash, value);
        hash = mix(hash, skyLight.length);
        for (int value : skyLight) hash = mix(hash, value);
        hash = mix(hash, materialBits.length);
        for (int value : materialBits) hash = mix(hash, value);
        hash = mix(hash, sectionIndices.length);
        for (int value : sectionIndices) hash = mix(hash, value);
        hash = mix(hash, indices.length);
        for (int value : indices) hash = mix(hash, value);
        return hash;
    }

    private static long mix(long hash, int value) {
        return (hash ^ Integer.toUnsignedLong(value)) * HASH_PRIME;
    }

    private static String requireText(String value, String name) {
        if (value == null || value.isBlank()) throw new IllegalArgumentException(name + " must not be blank");
        return value;
    }

    private static void requireVertexArrayLength(int[] values, int count, String name) {
        if (values.length != count) throw new IllegalArgumentException(name + " must contain one value per vertex");
    }

    private static void requireFinite(float[] values, String name) {
        for (float value : values) {
            if (!Float.isFinite(value)) throw new IllegalArgumentException(name + " must contain only finite values");
        }
    }

    private static void requireUnsignedBytes(int[] values, String name) {
        for (int value : values) {
            if (value < 0 || value > 255) throw new IllegalArgumentException(name + " values must be in [0, 255]");
        }
    }
}
