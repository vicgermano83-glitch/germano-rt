package dev.vicgermano.germanort.capture;

import dev.vicgermano.germanort.core.scene.GeometryMeshSnapshot;
import dev.vicgermano.germanort.core.scene.PackedChunkVertexDecoder;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.nio.ByteBuffer;
import java.util.ArrayList;
import java.util.Iterator;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.atomic.AtomicLong;

/**
 * Optional reflection-only bridge from Sodium's meshing output to bounded,
 * immutable renderer-neutral CPU geometry.
 */
public final class SodiumMeshCapture {
    private static final Logger LOGGER = LoggerFactory.getLogger("Germano RTX");
    private static final int MAX_SECTION_RAW_BYTES = 1024 * 1024;
    private static final int MAX_RETAINED_SECTIONS = 64;
    private static final long MAX_TOTAL_RAW_BYTES = 12L * 1024L * 1024L;
    private static final long MAX_TOTAL_CPU_BYTES = 48L * 1024L * 1024L;

    private static final Object STORE_LOCK = new Object();
    private static final LinkedHashMap<SectionKey, SodiumCapturedSection> RETAINED = new LinkedHashMap<>();
    private static final AtomicBoolean HOOK_REPORTED = new AtomicBoolean();
    private static final AtomicBoolean FAILURE_REPORTED = new AtomicBoolean();
    private static final AtomicInteger ACCEPTED_CAPTURE_COUNT = new AtomicInteger();
    /** Invalidates worker captures that began before a client-world unload. */
    private static final AtomicLong CAPTURE_EPOCH = new AtomicLong();
    private static long retainedRawBytes;
    private static long retainedCpuBytes;

    private SodiumMeshCapture() { }

    public static void noteHookReached() {
        if (HOOK_REPORTED.compareAndSet(false, true)) {
            LOGGER.info("Germano RTX Sodium chunk meshing hook reached; bounded multi-section capture is active.");
        }
    }

    /** Copies each accepted pass before Sodium can free or recycle its temporary NativeBuffer. */
    public static void capture(Object task, Object output) {
        if (task == null || output == null) return;
        long captureEpoch = CAPTURE_EPOCH.get();

        // Sodium completes section builds on multiple worker threads. Do not put a single
        // global capture gate here: it would silently discard every section that finishes
        // while another section is being copied. The retained map and its memory budget
        // are protected by STORE_LOCK in store() and snapshotGeometryMeshes().
        try {
            Object section = invoke(task, "getRenderSection");
            int originX = ((Number) invoke(section, "getOriginX")).intValue();
            int originY = ((Number) invoke(section, "getOriginY")).intValue();
            int originZ = ((Number) invoke(section, "getOriginZ")).intValue();

            Object rawMeshes = readField(output, "meshes");
            if (!(rawMeshes instanceof Map<?, ?> meshMap) || meshMap.isEmpty()) return;

            List<GeometryMeshSnapshot> meshes = new ArrayList<>();
            long totalRawBytes = 0L;
            for (Map.Entry<?, ?> entry : meshMap.entrySet()) {
                Object meshParts = entry.getValue();
                if (meshParts == null) continue;
                int vertexCount = countVertices(invoke(meshParts, "getVertexSegments"));
                if (vertexCount <= 0) continue;

                Object nativeBuffer = invoke(meshParts, "getVertexData");
                int byteLength = ((Number) invoke(nativeBuffer, "getLength")).intValue();
                if (byteLength <= 0 || byteLength > MAX_SECTION_RAW_BYTES) continue;
                totalRawBytes = Math.addExact(totalRawBytes, byteLength);
                if (totalRawBytes > MAX_SECTION_RAW_BYTES) return;

                int expectedLength = Math.multiplyExact(vertexCount, PackedChunkVertexDecoder.STRIDE_BYTES);
                if (byteLength != expectedLength) {
                    reportUnsupportedLayout(byteLength, vertexCount);
                    continue;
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

                String layer = describeLayer(entry.getKey());
                meshes.add(PackedChunkVertexDecoder.decode(
                    originX, originY, originZ, layer, vertexCount,
                    PackedChunkVertexDecoder.STRIDE_BYTES, ownedCopy));
            }

            if (meshes.isEmpty()) return;
            SodiumCapturedSection snapshot = new SodiumCapturedSection(
                originX, originY, originZ, meshes, totalRawBytes, System.nanoTime());

            if (store(snapshot, captureEpoch)) {
                int accepted = ACCEPTED_CAPTURE_COUNT.incrementAndGet();
                if (accepted <= 5 || accepted % 8 == 0) {
                    Stats stats = stats();
                    LOGGER.info(
                        "Germano RTX renderer-neutral geometry captured: sectionOrigin=({},{},{}) passes={} "
                            + "vertices={} triangles={} sourceBytes={} retainedSections={} retainedMeshes={} "
                            + "retainedVertices={} retainedTriangles={} retainedRawBytes={} cpuGeometryBytes={}. "
                            + "Copied and decoded on CPU; no Vulkan or Minecraft render resources were changed.",
                        originX, originY, originZ, snapshot.meshes().size(),
                        snapshot.totalVertexCount(), snapshot.totalTriangleCount(), snapshot.rawByteSize(),
                        stats.sections(), stats.meshes(), stats.vertices(), stats.triangles(),
                        stats.rawBytes(), stats.cpuBytes());
                }
            }
        } catch (ReflectiveOperationException | RuntimeException | LinkageError error) {
            if (FAILURE_REPORTED.compareAndSet(false, true)) {
                LOGGER.warn("Germano RTX could not decode one Sodium chunk build output. "
                    + "That capture was skipped; Minecraft rendering remains unchanged.", error);
            }
        }
    }

    public static List<GeometryMeshSnapshot> snapshotGeometryMeshes() {
        synchronized (STORE_LOCK) {
            List<GeometryMeshSnapshot> meshes = new ArrayList<>();
            for (SodiumCapturedSection section : RETAINED.values()) meshes.addAll(section.meshes());
            return List.copyOf(meshes);
        }
    }

    /** Clears every retained section when Minecraft unloads the client world. */
    public static int clearAll() {
        synchronized (STORE_LOCK) {
            // Any capture already decoding on a Sodium worker belongs to the world
            // that just unloaded. Invalidate it before clearing the retained map.
            CAPTURE_EPOCH.incrementAndGet();
            int removed = RETAINED.size();
            RETAINED.clear();
            retainedRawBytes = 0L;
            retainedCpuBytes = 0L;
            return removed;
        }
    }

    /** Removes cached section geometry when its owning chunk unloads. */
    public static int removeChunk(int chunkX, int chunkZ) {
        synchronized (STORE_LOCK) {
            int removed = 0;
            Iterator<Map.Entry<SectionKey, SodiumCapturedSection>> iterator = RETAINED.entrySet().iterator();
            while (iterator.hasNext()) {
                SodiumCapturedSection section = iterator.next().getValue();
                if ((section.sectionOriginX() >> 4) == chunkX && (section.sectionOriginZ() >> 4) == chunkZ) {
                    retainedRawBytes -= section.rawByteSize();
                    retainedCpuBytes -= section.cpuGeometryByteSize();
                    iterator.remove();
                    removed++;
                }
            }
            return removed;
        }
    }

    public static Stats stats() {
        synchronized (STORE_LOCK) {
            int meshes = 0;
            long vertices = 0L;
            long triangles = 0L;
            for (SodiumCapturedSection section : RETAINED.values()) {
                meshes += section.meshes().size();
                vertices += section.totalVertexCount();
                triangles += section.totalTriangleCount();
            }
            return new Stats(RETAINED.size(), meshes, vertices, triangles, retainedRawBytes, retainedCpuBytes);
        }
    }

    private static boolean store(SodiumCapturedSection section, long captureEpoch) {
        long cpuBytes = section.cpuGeometryByteSize();
        long rawBytes = section.rawByteSize();
        if (rawBytes <= 0L || rawBytes > MAX_SECTION_RAW_BYTES
            || cpuBytes <= 0L || cpuBytes > MAX_TOTAL_CPU_BYTES) return false;

        SectionKey key = new SectionKey(section.sectionOriginX(), section.sectionOriginY(), section.sectionOriginZ());
        synchronized (STORE_LOCK) {
            if (captureEpoch != CAPTURE_EPOCH.get()) {
                return false;
            }
            SodiumCapturedSection previous = RETAINED.remove(key);
            if (previous != null) {
                retainedRawBytes -= previous.rawByteSize();
                retainedCpuBytes -= previous.cpuGeometryByteSize();
            }

            while (!RETAINED.isEmpty()
                && (RETAINED.size() >= MAX_RETAINED_SECTIONS
                    || retainedRawBytes + rawBytes > MAX_TOTAL_RAW_BYTES
                    || retainedCpuBytes + cpuBytes > MAX_TOTAL_CPU_BYTES)) {
                Iterator<Map.Entry<SectionKey, SodiumCapturedSection>> iterator = RETAINED.entrySet().iterator();
                SodiumCapturedSection oldest = iterator.next().getValue();
                retainedRawBytes -= oldest.rawByteSize();
                retainedCpuBytes -= oldest.cpuGeometryByteSize();
                iterator.remove();
            }

            if (RETAINED.size() >= MAX_RETAINED_SECTIONS
                || retainedRawBytes + rawBytes > MAX_TOTAL_RAW_BYTES
                || retainedCpuBytes + cpuBytes > MAX_TOTAL_CPU_BYTES) return false;

            RETAINED.put(key, section);
            retainedRawBytes += rawBytes;
            retainedCpuBytes += cpuBytes;
            return true;
        }
    }

    private static void reportUnsupportedLayout(int byteLength, int vertexCount) {
        if (FAILURE_REPORTED.compareAndSet(false, true)) {
            LOGGER.warn("Germano RTX skipped a Sodium pass with an unsupported vertex layout: bytes={} "
                + "vertices={} expectedStride={}. It was not interpreted as geometry.",
                byteLength, vertexCount, PackedChunkVertexDecoder.STRIDE_BYTES);
        }
    }

    private static int countVertices(Object segmentsValue) {
        if (!(segmentsValue instanceof int[] segments) || segments.length % 2 != 0) {
            throw new IllegalStateException("Sodium mesh did not expose a valid vertex segment table");
        }
        int total = 0;
        for (int index = 0; index < segments.length; index += 2) {
            int count = segments[index];
            if (count < 0) throw new IllegalStateException("Sodium mesh contained a negative vertex segment");
            total = Math.addExact(total, count);
        }
        return total;
    }

    private static String describeLayer(Object pass) throws ReflectiveOperationException {
        if (pass == null) return "UNKNOWN";
        Class<?> type = pass.getClass();
        while (type != null) {
            try {
                Field field = type.getDeclaredField("renderType");
                if (!field.trySetAccessible()) break;
                Object layer = field.get(pass);
                if (layer instanceof Enum<?> enumValue) return enumValue.name();
                if (layer != null) return layer.toString();
                break;
            } catch (NoSuchFieldException ignored) {
                type = type.getSuperclass();
            }
        }
        return pass.getClass().getSimpleName();
    }

    private static Object readField(Object target, String name) throws ReflectiveOperationException {
        Class<?> type = target.getClass();
        while (type != null) {
            try {
                Field field = type.getDeclaredField(name);
                if (!field.trySetAccessible()) throw new IllegalAccessException("Cannot access " + type.getName() + "." + name);
                return field.get(target);
            } catch (NoSuchFieldException ignored) {
                type = type.getSuperclass();
            }
        }
        throw new NoSuchFieldException(target.getClass().getName() + "." + name);
    }

    private static Object invoke(Object target, String name) throws ReflectiveOperationException {
        if (target == null) throw new IllegalStateException("Cannot invoke " + name + " on null");
        Class<?> type = target.getClass();
        while (type != null) {
            try {
                return type.getMethod(name).invoke(target);
            } catch (NoSuchMethodException ignored) {
                type = type.getSuperclass();
            }
        }
        throw new NoSuchMethodException(target.getClass().getName() + "." + name);
    }

    private record SectionKey(int x, int y, int z) { }

    public record Stats(int sections, int meshes, long vertices, long triangles, long rawBytes, long cpuBytes) { }
}
