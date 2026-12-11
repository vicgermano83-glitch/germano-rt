package dev.vicgermano.germanort.capture;

import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.nio.ByteBuffer;
import java.util.ArrayList;
import java.util.List;
import java.util.Map;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicReference;

/**
 * Optional, reflection-only bridge from Sodium's chunk build output to a
 * bounded CPU-owned diagnostic snapshot. Sodium is not a required dependency.
 */
public final class SodiumMeshCapture {
    private static final Logger LOGGER = LoggerFactory.getLogger("Germano RTX");
    private static final int MAX_CAPTURE_BYTES = 4 * 1024 * 1024;

    private static final AtomicReference<SodiumCapturedSection> LATEST = new AtomicReference<>();
    private static final AtomicBoolean HOOK_REPORTED = new AtomicBoolean();
    private static final AtomicBoolean FAILURE_REPORTED = new AtomicBoolean();
    private static final AtomicBoolean CAPTURE_IN_PROGRESS = new AtomicBoolean();

    private SodiumMeshCapture() {
    }

    /** Called by the optional Sodium mixin to report that its target is active. */
    public static void noteHookReached() {
        if (HOOK_REPORTED.compareAndSet(false, true)) {
            LOGGER.info("Germano RTX Sodium chunk meshing hook reached; waiting for the first non-empty section mesh.");
        }
    }

    /**
     * Copies the first non-empty Sodium build output, before Sodium takes
     * ownership of and eventually frees its NativeBuffer instances.
     */
    public static void capture(Object task, Object output) {
        if (task == null || output == null || LATEST.get() != null
            || !CAPTURE_IN_PROGRESS.compareAndSet(false, true)) {
            return;
        }

        try {
            Object rawMeshes = readField(output, "meshes");
            if (!(rawMeshes instanceof Map<?, ?> meshMap) || meshMap.isEmpty()) {
                return;
            }

            List<SodiumCapturedSection.PassMesh> passes = new ArrayList<>();
            long totalBytes = 0L;
            for (Map.Entry<?, ?> entry : meshMap.entrySet()) {
                Object meshParts = entry.getValue();
                if (meshParts == null) {
                    continue;
                }

                int vertexCount = countVertices(invoke(meshParts, "getVertexSegments"));
                if (vertexCount <= 0) {
                    continue;
                }

                Object nativeBuffer = invoke(meshParts, "getVertexData");
                int byteLength = ((Number) invoke(nativeBuffer, "getLength")).intValue();
                if (byteLength <= 0 || byteLength > MAX_CAPTURE_BYTES) {
                    continue;
                }

                totalBytes += byteLength;
                if (totalBytes > MAX_CAPTURE_BYTES) {
                    return;
                }

                Object directBuffer = invoke(nativeBuffer, "getDirectBuffer");
                if (!(directBuffer instanceof ByteBuffer source) || source.capacity() < byteLength) {
                    throw new IllegalStateException("Sodium returned an unexpected vertex buffer view");
                }

                byte[] ownedCopy = new byte[byteLength];
                ByteBuffer view = source.duplicate();
                view.position(0);
                view.limit(byteLength);
                view.get(ownedCopy);

                if (byteLength % vertexCount != 0) {
                    throw new IllegalStateException(
                        "Sodium mesh byte size is not divisible by its vertex count");
                }

                int strideBytes = byteLength / vertexCount;
                String layer = describeLayer(entry.getKey());
                passes.add(new SodiumCapturedSection.PassMesh(
                    layer, vertexCount, strideBytes, ownedCopy));
            }

            if (passes.isEmpty()) {
                return;
            }

            Object section = invoke(task, "getRenderSection");
            int originX = ((Number) invoke(section, "getOriginX")).intValue();
            int originY = ((Number) invoke(section, "getOriginY")).intValue();
            int originZ = ((Number) invoke(section, "getOriginZ")).intValue();

            SodiumCapturedSection snapshot = new SodiumCapturedSection(
                originX, originY, originZ, passes, System.nanoTime());
            if (LATEST.compareAndSet(null, snapshot)) {
                LOGGER.info(
                    "Germano RTX Sodium mesh captured: sectionOrigin=({},{},{}) passes={} "
                        + "vertices={} rawBytes={} strides={}. Data copied to Germano-owned CPU memory; "
                        + "no Vulkan or Minecraft render resources were changed.",
                    snapshot.sectionOriginX(), snapshot.sectionOriginY(), snapshot.sectionOriginZ(),
                    snapshot.passes().size(), snapshot.totalVertexCount(), snapshot.totalByteSize(),
                    describeStrides(snapshot.passes())
                );
            }
        } catch (ReflectiveOperationException | RuntimeException | LinkageError error) {
            if (FAILURE_REPORTED.compareAndSet(false, true)) {
                LOGGER.warn(
                    "Germano RTX could not copy the Sodium chunk mesh output. "
                        + "The optional capture was skipped; Minecraft rendering remains unchanged.",
                    error
                );
            }
        } finally {
            CAPTURE_IN_PROGRESS.set(false);
        }
    }

    public static SodiumCapturedSection latest() {
        return LATEST.get();
    }

    public static boolean hasCapturedMesh() {
        return LATEST.get() != null;
    }

    private static int countVertices(Object segmentsValue) {
        if (!(segmentsValue instanceof int[] segments)) {
            throw new IllegalStateException("Sodium mesh did not expose its vertex segment table");
        }

        int total = 0;
        for (int index = 0; index < segments.length; index += 2) {
            int count = segments[index];
            if (count < 0) {
                throw new IllegalStateException("Sodium mesh contained a negative vertex segment");
            }
            total = Math.addExact(total, count);
        }
        return total;
    }

    private static String describeLayer(Object pass) throws ReflectiveOperationException {
        if (pass == null) {
            return "UNKNOWN";
        }

        Class<?> type = pass.getClass();
        while (type != null) {
            try {
                Field field = type.getDeclaredField("renderType");
                if (!field.trySetAccessible()) {
                    break;
                }
                Object layer = field.get(pass);
                if (layer instanceof Enum<?> enumValue) {
                    return enumValue.name();
                }
                if (layer != null) {
                    return layer.toString();
                }
                break;
            } catch (NoSuchFieldException ignored) {
                type = type.getSuperclass();
            }
        }

        return pass.getClass().getSimpleName();
    }

    private static String describeStrides(List<SodiumCapturedSection.PassMesh> passes) {
        return passes.stream()
            .map(pass -> pass.layer() + ":" + pass.strideBytes())
            .toList()
            .toString();
    }

    private static Object readField(Object target, String name) throws ReflectiveOperationException {
        Class<?> type = target.getClass();
        while (type != null) {
            try {
                Field field = type.getDeclaredField(name);
                if (!field.trySetAccessible()) {
                    throw new IllegalAccessException("Cannot access " + type.getName() + "." + name);
                }
                return field.get(target);
            } catch (NoSuchFieldException ignored) {
                type = type.getSuperclass();
            }
        }
        throw new NoSuchFieldException(target.getClass().getName() + "." + name);
    }

    private static Object invoke(Object target, String name) throws ReflectiveOperationException {
        if (target == null) {
            throw new IllegalStateException("Cannot invoke " + name + " on null");
        }

        Class<?> type = target.getClass();
        while (type != null) {
            try {
                Method method = type.getMethod(name);
                return method.invoke(target);
            } catch (NoSuchMethodException ignored) {
                type = type.getSuperclass();
            }
        }
        throw new NoSuchMethodException(target.getClass().getName() + "." + name);
    }
}
