package dev.vicgermano.germanort.nativebridge;

/**
 * Owns the diagnostic Vulkan instance and SDL3 surface associated with
 * Minecraft's window. A separate hidden helper window is used for swapchain
 * tests so the game's own native window is never assigned a second swapchain.
 */
public final class VulkanProbe implements AutoCloseable {
    private final long instanceHandle;
    private final long surfaceHandle;
    private VulkanDeviceProbe deviceProbe;
    private VulkanIsolatedSwapchainProbe isolatedSwapchainProbe;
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

    public long instanceHandle() { return instanceHandle; }
    public long surfaceHandle() { return surfaceHandle; }

    public synchronized VulkanDeviceProbe createDeviceProbe() {
        if (closed) throw new IllegalStateException("The Vulkan probe is already closed.");
        if (deviceProbe == null) {
            deviceProbe = VulkanDeviceProbe.create(instanceHandle, surfaceHandle);
        }
        return deviceProbe;
    }

    public synchronized VulkanIsolatedSwapchainProbe createIsolatedSwapchainProbe() {
        if (closed) throw new IllegalStateException("The Vulkan probe is already closed.");
        if (isolatedSwapchainProbe == null) {
            isolatedSwapchainProbe = VulkanIsolatedSwapchainProbe.create(instanceHandle);
        }
        return isolatedSwapchainProbe;
    }

    @Override
    public synchronized void close() {
        if (closed) return;
        closed = true;
        RuntimeException runtimeFailure = null;
        LinkageError linkageFailure = null;

        if (isolatedSwapchainProbe != null) {
            try {
                isolatedSwapchainProbe.close();
            } catch (RuntimeException error) {
                runtimeFailure = error;
            } catch (LinkageError error) {
                linkageFailure = error;
            }
            isolatedSwapchainProbe = null;
        }

        if (deviceProbe != null) {
            try {
                deviceProbe.close();
            } catch (RuntimeException error) {
                if (runtimeFailure == null) runtimeFailure = error;
            } catch (LinkageError error) {
                if (linkageFailure == null) linkageFailure = error;
            }
            deviceProbe = null;
        }

        try {
            NativeRendererBridge.destroyVulkanProbe(instanceHandle, surfaceHandle);
        } catch (RuntimeException error) {
            if (runtimeFailure == null) runtimeFailure = error;
        } catch (LinkageError error) {
            if (linkageFailure == null) linkageFailure = error;
        }

        if (runtimeFailure != null) throw runtimeFailure;
        if (linkageFailure != null) throw linkageFailure;
    }
}
