package dev.vicgermano.germanort.capture;

import java.util.List;
import java.util.Objects;

/**
 * One bounded, CPU-owned copy of a section mesh produced by Sodium.
 *
 * <p>The vertex payload is deliberately kept in the renderer's native packed
 * format. It is not decoded into the renderer-neutral float mesh format yet.</p>
 */
public record SodiumCapturedSection(
    int sectionOriginX,
    int sectionOriginY,
    int sectionOriginZ,
    List<PassMesh> passes,
    long capturedAtNanos
) {
    public SodiumCapturedSection {
        passes = List.copyOf(Objects.requireNonNull(passes, "passes"));
        if (passes.isEmpty()) {
            throw new IllegalArgumentException("passes must not be empty");
        }
        if (capturedAtNanos < 0L) {
            throw new IllegalArgumentException("capturedAtNanos must be non-negative");
        }
    }

    public int totalVertexCount() {
        return passes.stream().mapToInt(PassMesh::vertexCount).sum();
    }

    public long totalByteSize() {
        return passes.stream().mapToLong(PassMesh::byteSize).sum();
    }

    public record PassMesh(String layer, int vertexCount, int strideBytes, byte[] vertexData) {
        public PassMesh {
            if (layer == null || layer.isBlank()) {
                throw new IllegalArgumentException("layer must not be blank");
            }
            if (vertexCount <= 0) {
                throw new IllegalArgumentException("vertexCount must be positive");
            }
            if (strideBytes <= 0) {
                throw new IllegalArgumentException("strideBytes must be positive");
            }
            vertexData = Objects.requireNonNull(vertexData, "vertexData").clone();
            if (vertexData.length == 0 || vertexData.length % vertexCount != 0) {
                throw new IllegalArgumentException("vertexData must contain complete per-vertex records");
            }
            if (vertexData.length / vertexCount != strideBytes) {
                throw new IllegalArgumentException("strideBytes does not match vertexData length");
            }
        }

        @Override
        public byte[] vertexData() {
            return vertexData.clone();
        }

        public long byteSize() {
            return vertexData.length;
        }
    }
}
