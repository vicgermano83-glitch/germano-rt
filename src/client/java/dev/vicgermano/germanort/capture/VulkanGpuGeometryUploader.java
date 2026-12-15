package dev.vicgermano.germanort.capture;

import dev.vicgermano.germanort.core.scene.CameraViewProjection;
import dev.vicgermano.germanort.core.scene.GpuScenePacker;
import dev.vicgermano.germanort.core.scene.GeometryMeshSnapshot;
import dev.vicgermano.germanort.core.scene.SceneSnapshot;
import dev.vicgermano.germanort.nativebridge.NativeRendererBridge;
import net.fabricmc.fabric.api.client.event.lifecycle.v1.ClientLifecycleEvents;
import net.fabricmc.fabric.api.client.event.lifecycle.v1.ClientTickEvents;
import net.fabricmc.loader.api.FabricLoader;
import net.minecraft.client.Minecraft;
import org.slf4j.Logger;

import javax.imageio.ImageIO;
import java.awt.image.BufferedImage;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Objects;

/**
 * Uploads captured geometry and renders it through a Germano-owned, headless Vulkan graphics pipeline.
 * The offscreen image is read back for validation; Minecraft's renderer and window remain untouched.
 */
public final class VulkanGpuGeometryUploader implements AutoCloseable {
    private static final long MIN_UPLOAD_INTERVAL_NANOS = 1_000_000_000L;
    private static final long MIN_RENDER_INTERVAL_NANOS = 500_000_000L;
    private static final long MIN_PREVIEW_INTERVAL_NANOS = 5_000_000_000L;
    private static final int OFFSCREEN_WIDTH = 256;
    private static final int OFFSCREEN_HEIGHT = 144;
    private static final String VERTEX_SHADER = "/assets/germanort/shaders/offscreen_scene.vert.spv";
    private static final String FRAGMENT_SHADER = "/assets/germanort/shaders/offscreen_scene.frag.spv";

    private final MinecraftCaptureAdapter captureAdapter;
    private final Logger logger;
    private long sessionHandle;
    private long lastObservedFrame = -1L;
    private long lastUploadedGeometryStamp = Long.MIN_VALUE;
    private long lastUploadNanos;
    private long lastRenderNanos;
    private long lastPreviewNanos;
    private int uploadedIndexCount;
    private long renderedFrames;
    private boolean previewWarningLogged;
    private boolean disabled;

    public VulkanGpuGeometryUploader(MinecraftCaptureAdapter captureAdapter, Logger logger) {
        this.captureAdapter = Objects.requireNonNull(captureAdapter, "captureAdapter");
        this.logger = Objects.requireNonNull(logger, "logger");
    }

    public void register() {
        ClientTickEvents.END_CLIENT_TICK.register(this::onEndClientTick);
        ClientLifecycleEvents.CLIENT_STOPPING.register(client -> close());
        logger.info("Germano RTX offscreen Vulkan renderer registered; it waits for captured world geometry.");
    }

    private void onEndClientTick(Minecraft client) {
        if (disabled || !NativeRendererBridge.isLoaded()) return;
        if (client.player == null) {
            clearUploadedGeometryIfNeeded("Minecraft world unloaded");
            return;
        }

        SceneSnapshot snapshot = captureAdapter.latestSnapshot();
        if (snapshot == null || snapshot.frameId() == lastObservedFrame) return;

        lastObservedFrame = snapshot.frameId();
        try {
            if (snapshot.geometryMeshes().isEmpty()) {
                clearUploadedGeometryIfNeeded("no captured chunk sections remain");
                return;
            }
            ensurePipeline();

            long now = System.nanoTime();
            long geometryStamp = geometryStamp(snapshot);
            if (geometryStamp != lastUploadedGeometryStamp
                && (lastUploadNanos == 0L || now - lastUploadNanos >= MIN_UPLOAD_INTERVAL_NANOS)) {
                uploadScene(snapshot, geometryStamp);
                now = System.nanoTime();
            }

            if (uploadedIndexCount > 0
                && (lastRenderNanos == 0L || now - lastRenderNanos >= MIN_RENDER_INTERVAL_NANOS)) {
                renderScene(snapshot);
            }
        } catch (RuntimeException | LinkageError | IOException error) {
            disabled = true;
            logger.warn("Germano RTX offscreen Vulkan rendering was disabled after a safe failure. "
                + "Minecraft's renderer, window and swapchain were not modified.", error);
            close();
        }
    }

    /**
     * Drops the last uploaded scene when its captured world disappears.
     * Without this, an empty snapshot used to leave the previous world's buffers
     * resident and the offscreen preview kept drawing stale geometry.
     */
    private void clearUploadedGeometryIfNeeded(String reason) {
        if (sessionHandle == 0L || uploadedIndexCount == 0) return;
        try {
            NativeRendererBridge.clearUploadedGeometry(sessionHandle);
            uploadedIndexCount = 0;
            lastUploadedGeometryStamp = Long.MIN_VALUE;
            lastUploadNanos = 0L;
            lastRenderNanos = 0L;
            logger.info("Germano RTX cleared Vulkan scene buffers: {}.", reason);
        } catch (RuntimeException | LinkageError error) {
            disabled = true;
            logger.warn("Germano RTX could not clear the previous Vulkan scene after {}. " +
                "The isolated renderer is being shut down safely.", reason, error);
            close();
        }
    }

    private void ensurePipeline() throws IOException {
        if (sessionHandle != 0L) return;
        sessionHandle = NativeRendererBridge.createGpuUploadSession();
        if (sessionHandle == 0L) {
            throw new IllegalStateException("Native Vulkan upload session returned a null handle.");
        }

        logger.info("Germano RTX headless Vulkan device ready: {}. No SDL window or swapchain was created.",
            NativeRendererBridge.describeGpuUploadSession(sessionHandle));

        byte[] vertexShader = readShader(VERTEX_SHADER);
        byte[] fragmentShader = readShader(FRAGMENT_SHADER);
        NativeRendererBridge.createOffscreenGraphicsPipeline(
            sessionHandle, vertexShader, fragmentShader, OFFSCREEN_WIDTH, OFFSCREEN_HEIGHT);
        logger.info("Germano RTX offscreen graphics pipeline created: {}x{} RGBA8 target, "
            + "52-byte vertex input, camera push constants, depth test=LESS/depth write=ON, color readback enabled.",
            OFFSCREEN_WIDTH, OFFSCREEN_HEIGHT);
    }

    private void uploadScene(SceneSnapshot snapshot, long geometryStamp) {
        GpuScenePacker.PackedScene packed = GpuScenePacker.pack(snapshot.geometryMeshes());
        long[] buffers = NativeRendererBridge.uploadGeometry(
            sessionHandle, packed.vertexBytes(), packed.indexBytes());
        if (buffers == null || buffers.length != 4 || buffers[0] == 0L || buffers[1] == 0L) {
            throw new IllegalStateException("Native Vulkan upload returned invalid buffer handles.");
        }

        uploadedIndexCount = Math.multiplyExact(packed.triangleCount(), 3);
        lastUploadedGeometryStamp = geometryStamp;
        lastUploadNanos = System.nanoTime();
        logger.debug(
            "Germano RTX GPU geometry uploaded: frame={} worldRevision={} meshes={} vertices={} triangles={} "
                + "vertexBuffer=0x{} indexBuffer=0x{} vertexBytes={} indexBytes={}.",
            snapshot.frameId(), snapshot.worldRevision(), packed.meshRanges().size(),
            packed.vertexCount(), packed.triangleCount(),
            Long.toHexString(buffers[0]), Long.toHexString(buffers[1]),
            buffers[2], buffers[3]);
    }

    private void renderScene(SceneSnapshot snapshot) {
        float[] viewProjection = CameraViewProjection.create(
            snapshot.camera(), OFFSCREEN_WIDTH, OFFSCREEN_HEIGHT);
        long[] result = NativeRendererBridge.renderOffscreen(
            sessionHandle, viewProjection, uploadedIndexCount);
        if (result == null || result.length != 5) {
            throw new IllegalStateException("Native Vulkan offscreen render returned invalid readback statistics.");
        }

        lastRenderNanos = System.nanoTime();
        renderedFrames++;
        if (renderedFrames == 1L || renderedFrames % 4L == 0L) {
            logger.debug(
                "Germano RTX offscreen scene rendered: frame={} target={}x{} indices={} coveredPixels={} "
                    + "pixelHash={} depthTest=LESS drawPath=VulkanGraphicsPipeline.",
                snapshot.frameId(), result[0], result[1], result[4], result[2],
                Long.toUnsignedString(result[3]));
        }
        saveDebugPreviewWhenDue();
    }

    private void saveDebugPreviewWhenDue() {
        long now = System.nanoTime();
        if (lastPreviewNanos != 0L && now - lastPreviewNanos < MIN_PREVIEW_INTERVAL_NANOS) return;
        try {
            byte[] rgba = NativeRendererBridge.readOffscreenPixels(sessionHandle);
            int expectedBytes = Math.multiplyExact(Math.multiplyExact(OFFSCREEN_WIDTH, OFFSCREEN_HEIGHT), 4);
            if (rgba.length != expectedBytes) {
                throw new IllegalStateException("Offscreen RGBA readback returned " + rgba.length
                    + " bytes; expected " + expectedBytes + ".");
            }

            int[] argb = new int[OFFSCREEN_WIDTH * OFFSCREEN_HEIGHT];
            for (int pixel = 0; pixel < argb.length; pixel++) {
                int offset = pixel * 4;
                int red = rgba[offset] & 0xFF;
                int green = rgba[offset + 1] & 0xFF;
                int blue = rgba[offset + 2] & 0xFF;
                int alpha = rgba[offset + 3] & 0xFF;
                argb[pixel] = (alpha << 24) | (red << 16) | (green << 8) | blue;
            }

            BufferedImage image = new BufferedImage(
                OFFSCREEN_WIDTH, OFFSCREEN_HEIGHT, BufferedImage.TYPE_INT_ARGB);
            image.setRGB(0, 0, OFFSCREEN_WIDTH, OFFSCREEN_HEIGHT, argb, 0, OFFSCREEN_WIDTH);
            Path preview = FabricLoader.getInstance().getGameDir()
                .resolve("germanort").resolve("debug").resolve("offscreen-beta-1.14.png");
            Files.createDirectories(preview.getParent());
            if (!ImageIO.write(image, "PNG", preview.toFile())) {
                throw new IOException("No PNG ImageIO writer is available.");
            }
            lastPreviewNanos = now;
            logger.debug("Germano RTX Vulkan preview image saved: {}", preview.toAbsolutePath());
        } catch (IOException | RuntimeException | LinkageError error) {
            if (!previewWarningLogged) {
                previewWarningLogged = true;
                logger.warn("Germano RTX could not save the optional offscreen preview PNG; Vulkan rendering remains active.", error);
            }
        }
    }

    private static long geometryStamp(SceneSnapshot snapshot) {
        long value = 0xCBF29CE484222325L ^ snapshot.worldRevision();
        for (GeometryMeshSnapshot mesh : snapshot.geometryMeshes()) {
            value = (value ^ mesh.id().hashCode()) * 0x100000001B3L;
            value = (value ^ mesh.vertexCount()) * 0x100000001B3L;
            value = (value ^ mesh.triangleCount()) * 0x100000001B3L;
            value = (value ^ mesh.contentHash()) * 0x100000001B3L;
        }
        return value;
    }

    private static byte[] readShader(String resource) throws IOException {
        try (InputStream input = VulkanGpuGeometryUploader.class.getResourceAsStream(resource)) {
            if (input == null) {
                throw new IOException("Compiled Germano RTX shader resource is missing: " + resource);
            }
            byte[] bytes = input.readAllBytes();
            if (bytes.length < 20 || (bytes.length & 3) != 0) {
                throw new IOException("Compiled Germano RTX shader has an invalid SPIR-V size: " + resource);
            }
            return bytes;
        }
    }

    @Override
    public void close() {
        long handle = sessionHandle;
        sessionHandle = 0L;
        uploadedIndexCount = 0;
        if (handle == 0L || !NativeRendererBridge.isLoaded()) return;
        try {
            NativeRendererBridge.destroyGpuUploadSession(handle);
            logger.info("Germano RTX offscreen pipeline, readback target, geometry buffers and Vulkan device were released.");
        } catch (RuntimeException | LinkageError error) {
            logger.warn("Germano RTX could not fully release its isolated Vulkan rendering session.", error);
        }
    }
}
