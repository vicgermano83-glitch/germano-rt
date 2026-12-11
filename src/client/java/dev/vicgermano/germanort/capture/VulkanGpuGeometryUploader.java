package dev.vicgermano.germanort.capture;

import dev.vicgermano.germanort.core.scene.GpuScenePacker;
import dev.vicgermano.germanort.core.scene.SceneSnapshot;
import dev.vicgermano.germanort.nativebridge.NativeRendererBridge;
import net.fabricmc.fabric.api.client.event.lifecycle.v1.ClientLifecycleEvents;
import net.fabricmc.fabric.api.client.event.lifecycle.v1.ClientTickEvents;
import net.minecraft.client.Minecraft;
import org.slf4j.Logger;

import java.util.Objects;

/**
 * Uploads a bounded snapshot of Germano-owned geometry through an isolated,
 * headless Vulkan device. It never touches Minecraft's renderer or swapchain.
 */
public final class VulkanGpuGeometryUploader implements AutoCloseable {
    private static final long MIN_UPLOAD_INTERVAL_NANOS = 1_000_000_000L;

    private final MinecraftCaptureAdapter captureAdapter;
    private final Logger logger;
    private long sessionHandle;
    private long lastObservedFrame = -1L;
    private long lastUploadedWorldRevision = -1L;
    private long lastUploadNanos;
    private boolean disabled;

    public VulkanGpuGeometryUploader(MinecraftCaptureAdapter captureAdapter, Logger logger) {
        this.captureAdapter = Objects.requireNonNull(captureAdapter, "captureAdapter");
        this.logger = Objects.requireNonNull(logger, "logger");
    }

    public void register() {
        ClientTickEvents.END_CLIENT_TICK.register(this::onEndClientTick);
        ClientLifecycleEvents.CLIENT_STOPPING.register(client -> close());
        logger.info("Germano RTX headless Vulkan geometry uploader registered; it waits for the first non-empty scene.");
    }

    private void onEndClientTick(Minecraft client) {
        if (disabled || client.player == null || !NativeRendererBridge.isLoaded()) return;
        SceneSnapshot snapshot = captureAdapter.latestSnapshot();
        if (snapshot == null || snapshot.frameId() == lastObservedFrame
            || snapshot.geometryMeshes().isEmpty()) return;

        lastObservedFrame = snapshot.frameId();
        if (snapshot.worldRevision() == lastUploadedWorldRevision) return;

        long now = System.nanoTime();
        if (lastUploadNanos != 0L && now - lastUploadNanos < MIN_UPLOAD_INTERVAL_NANOS) return;

        try {
            if (sessionHandle == 0L) {
                sessionHandle = NativeRendererBridge.createGpuUploadSession();
                if (sessionHandle == 0L) {
                    throw new IllegalStateException("Native Vulkan upload session returned a null handle.");
                }
                logger.info("Germano RTX headless Vulkan device ready: {}. No SDL window, surface or swapchain was created.",
                    NativeRendererBridge.describeGpuUploadSession(sessionHandle));
            }

            GpuScenePacker.PackedScene packed = GpuScenePacker.pack(snapshot.geometryMeshes());
            long[] buffers = NativeRendererBridge.uploadGeometry(
                sessionHandle, packed.vertexBytes(), packed.indexBytes());
            if (buffers == null || buffers.length != 4 || buffers[0] == 0L || buffers[1] == 0L) {
                throw new IllegalStateException("Native Vulkan upload returned invalid buffer handles.");
            }

            lastUploadedWorldRevision = snapshot.worldRevision();
            lastUploadNanos = System.nanoTime();
            logger.info(
                "Germano RTX GPU geometry uploaded: frame={} worldRevision={} meshes={} vertices={} triangles={} "
                    + "vertexBuffer=0x{} indexBuffer=0x{} vertexBytes={} indexBytes={}. "
                    + "Data now resides in Germano-owned device-local Vulkan buffers; draw and ray tracing are not enabled yet.",
                snapshot.frameId(), snapshot.worldRevision(), packed.meshRanges().size(),
                packed.vertexCount(), packed.triangleCount(),
                Long.toHexString(buffers[0]), Long.toHexString(buffers[1]),
                buffers[2], buffers[3]);
        } catch (RuntimeException | LinkageError error) {
            disabled = true;
            logger.warn("Germano RTX headless Vulkan geometry upload was disabled after a safe failure. "
                + "Minecraft's own renderer and swapchain were not modified.", error);
            close();
        }
    }

    @Override
    public void close() {
        long handle = sessionHandle;
        sessionHandle = 0L;
        if (handle == 0L || !NativeRendererBridge.isLoaded()) return;
        try {
            NativeRendererBridge.destroyGpuUploadSession(handle);
            logger.info("Germano RTX headless Vulkan upload buffers and device were released.");
        } catch (RuntimeException | LinkageError error) {
            logger.warn("Germano RTX could not fully release its isolated Vulkan upload session.", error);
        }
    }
}
