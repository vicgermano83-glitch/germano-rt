package dev.vicgermano.germanort.nativebridge;

/**
 * Owns a diagnostic Vulkan swapchain and the images returned by it.
 * It deliberately does not acquire an image or submit/present a frame.
 */
public final class VulkanSwapchainProbe implements AutoCloseable {
    private final long instanceHandle;
    private final long deviceHandle;
    private final long swapchainHandle;
    private final long[] imageHandles;
    private final int width;
    private final int height;
    private final int format;
    private final int colorSpace;
    private final int presentMode;
    private final int imageUsage;
    private boolean closed;

    private VulkanSwapchainProbe(
        long instanceHandle, long deviceHandle, long swapchainHandle, long[] imageHandles,
        int width, int height, int format, int colorSpace, int presentMode, int imageUsage
    ) {
        this.instanceHandle = instanceHandle;
        this.deviceHandle = deviceHandle;
        this.swapchainHandle = swapchainHandle;
        this.imageHandles = imageHandles.clone();
        this.width = width;
        this.height = height;
        this.format = format;
        this.colorSpace = colorSpace;
        this.presentMode = presentMode;
        this.imageUsage = imageUsage;
    }

    public static VulkanSwapchainProbe create(
        long windowHandle, long instanceHandle, long physicalDeviceHandle, long deviceHandle,
        long surfaceHandle, int graphicsQueueFamily, int presentQueueFamily
    ) {
        long[] values = NativeRendererBridge.createVulkanSwapchainProbe(
            windowHandle, instanceHandle, physicalDeviceHandle, deviceHandle, surfaceHandle,
            graphicsQueueFamily, presentQueueFamily
        );
        if (values == null || values.length < 9 || values[0] == 0L
            || values[1] <= 0L || values[1] > 64L
            || values.length != 8 + (int) values[1]
            || values[2] <= 0L || values[2] > Integer.MAX_VALUE
            || values[3] <= 0L || values[3] > Integer.MAX_VALUE
            || values[4] < 0L || values[4] > Integer.MAX_VALUE
            || values[5] < 0L || values[5] > Integer.MAX_VALUE
            || values[6] < 0L || values[6] > Integer.MAX_VALUE
            || values[7] <= 0L || values[7] > Integer.MAX_VALUE) {
            throw new IllegalStateException("Native Vulkan swapchain probe returned invalid metadata.");
        }

        long[] images = new long[(int) values[1]];
        System.arraycopy(values, 8, images, 0, images.length);
        for (long image : images) {
            if (image == 0L) {
                throw new IllegalStateException("Vulkan swapchain probe returned a null VkImage.");
            }
        }

        return new VulkanSwapchainProbe(
            instanceHandle, deviceHandle, values[0], images,
            (int) values[2], (int) values[3], (int) values[4],
            (int) values[5], (int) values[6], (int) values[7]
        );
    }

    public long swapchainHandle() { return swapchainHandle; }
    public int imageCount() { return imageHandles.length; }
    public long[] imageHandles() { return imageHandles.clone(); }
    public int width() { return width; }
    public int height() { return height; }
    public int format() { return format; }
    public int colorSpace() { return colorSpace; }
    public int presentMode() { return presentMode; }
    public int imageUsage() { return imageUsage; }

    @Override
    public synchronized void close() {
        if (closed) return;
        closed = true;
        NativeRendererBridge.destroyVulkanSwapchainProbe(
            instanceHandle, deviceHandle, swapchainHandle
        );
    }
}
