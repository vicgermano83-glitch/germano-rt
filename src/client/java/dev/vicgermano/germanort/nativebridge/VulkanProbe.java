package dev.vicgermano.germanort.nativebridge;

/**
 * Owns the temporary Vulkan instance and SDL3 window surface used by the
 * Germano RTX startup probe. It deliberately owns no device or swapchain.
 */
public final class VulkanProbe implements AutoCloseable {
    private final long instanceHandle;
    private final long surfaceHandle;
    private boolean closed;

    private VulkanProbe(long instanceHandle, long surfaceHandle) {
        this.instanceHandle = instanceHandle;
        this.surfaceHandle = surfaceHandle;
    }

    public static VulkanProbe create(long sdlWindowHandle) {
        long[] handles = NativeRendererBridge.createVulkanProbe(sdlWindowHandle);
        if (handles == null || handles.length != 2 || handles[0] == 0L || handles[1] == 0L) {
            throw new IllegalStateException("Native Vulkan probe returned invalid handles.");
        }
        return new VulkanProbe(handles[0], handles[1]);
    }

    public long instanceHandle() {
        return instanceHandle;
    }

    public long surfaceHandle() {
        return surfaceHandle;
    }

    @Override
    public synchronized void close() {
        if (closed) {
            return;
        }
        NativeRendererBridge.destroyVulkanProbe(instanceHandle, surfaceHandle);
        closed = true;
    }
}
