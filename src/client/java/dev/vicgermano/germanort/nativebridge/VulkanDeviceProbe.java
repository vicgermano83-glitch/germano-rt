package dev.vicgermano.germanort.nativebridge;

/**
 * Owns the logical Vulkan device created for the diagnostic SDL3 surface.
 * The device enables VK_KHR_swapchain and retrieves graphics/presentation
 * queues, but does not create a swapchain or submit work.
 */
public final class VulkanDeviceProbe implements AutoCloseable {
    private final long physicalDeviceHandle;
    private final long deviceHandle;
    private final long graphicsQueueHandle;
    private final long presentQueueHandle;
    private final int graphicsQueueFamilyIndex;
    private final int presentQueueFamilyIndex;
    private final String description;
    private final long instanceHandle;
    private boolean closed;

    private VulkanDeviceProbe(
        long instanceHandle,
        long physicalDeviceHandle,
        long deviceHandle,
        long graphicsQueueHandle,
        long presentQueueHandle,
        int graphicsQueueFamilyIndex,
        int presentQueueFamilyIndex,
        String description
    ) {
        this.instanceHandle = instanceHandle;
        this.physicalDeviceHandle = physicalDeviceHandle;
        this.deviceHandle = deviceHandle;
        this.graphicsQueueHandle = graphicsQueueHandle;
        this.presentQueueHandle = presentQueueHandle;
        this.graphicsQueueFamilyIndex = graphicsQueueFamilyIndex;
        this.presentQueueFamilyIndex = presentQueueFamilyIndex;
        this.description = description;
    }

    public static VulkanDeviceProbe create(long instanceHandle, long surfaceHandle) {
        long[] handles =
            NativeRendererBridge.createVulkanDeviceProbe(instanceHandle, surfaceHandle);
        if (handles == null || handles.length != 6
            || handles[0] == 0L || handles[1] == 0L
            || handles[2] == 0L || handles[3] == 0L
            || handles[4] < 0L || handles[4] > Integer.MAX_VALUE
            || handles[5] < 0L || handles[5] > Integer.MAX_VALUE) {
            throw new IllegalStateException("Native Vulkan device probe returned invalid handles.");
        }

        String description =
            NativeRendererBridge.describePhysicalDevice(instanceHandle, handles[0]);
        return new VulkanDeviceProbe(
            instanceHandle,
            handles[0],
            handles[1],
            handles[2],
            handles[3],
            (int) handles[4],
            (int) handles[5],
            description
        );
    }

    public long physicalDeviceHandle() {
        return physicalDeviceHandle;
    }

    public long deviceHandle() {
        return deviceHandle;
    }

    public long graphicsQueueHandle() {
        return graphicsQueueHandle;
    }

    public long presentQueueHandle() {
        return presentQueueHandle;
    }

    public int graphicsQueueFamilyIndex() {
        return graphicsQueueFamilyIndex;
    }

    public int presentQueueFamilyIndex() {
        return presentQueueFamilyIndex;
    }

    public String description() {
        return description;
    }

    @Override
    public synchronized void close() {
        if (closed) return;
        closed = true;
        NativeRendererBridge.destroyVulkanDeviceProbe(instanceHandle, deviceHandle);
    }
}
