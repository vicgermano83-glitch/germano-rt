package dev.vicgermano.germanort.nativebridge;

/**
 * Owns the temporary Vulkan instance and SDL3 window surface used by the
 * Germano RTX startup probe, plus its optional device and swapchain diagnostics.
 */
public final class VulkanProbe implements AutoCloseable {
    private final long windowHandle;
    private final long instanceHandle;
    private final long surfaceHandle;
    private VulkanDeviceProbe deviceProbe;
    private VulkanSwapchainProbe swapchainProbe;
    private boolean closed;

    private VulkanProbe(long windowHandle, long instanceHandle, long surfaceHandle) {
        this.windowHandle = windowHandle;
        this.instanceHandle = instanceHandle;
        this.surfaceHandle = surfaceHandle;
    }

    public static VulkanProbe create(long sdlWindowHandle) {
        long[] handles = NativeRendererBridge.createVulkanProbe(sdlWindowHandle);
        if (handles == null || handles.length != 2 || handles[0] == 0L || handles[1] == 0L) {
            throw new IllegalStateException("Native Vulkan probe returned invalid handles.");
        }
        return new VulkanProbe(sdlWindowHandle, handles[0], handles[1]);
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

    public synchronized VulkanSwapchainProbe createSwapchainProbe() {
        if (closed) throw new IllegalStateException("The Vulkan probe is already closed.");
        if (swapchainProbe == null) {
            VulkanDeviceProbe device = createDeviceProbe();
            swapchainProbe = VulkanSwapchainProbe.create(
                windowHandle, instanceHandle, device.physicalDeviceHandle(), device.deviceHandle(),
                surfaceHandle, device.graphicsQueueFamilyIndex(), device.presentQueueFamilyIndex()
            );
        }
        return swapchainProbe;
    }

    @Override
    public synchronized void close() {
        if (closed) return;
        closed = true;
        RuntimeException runtimeFailure = null;
        LinkageError linkageFailure = null;

        if (swapchainProbe != null) {
            try {
                swapchainProbe.close();
            } catch (RuntimeException error) {
                runtimeFailure = error;
            } catch (LinkageError error) {
                linkageFailure = error;
            }
            swapchainProbe = null;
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
