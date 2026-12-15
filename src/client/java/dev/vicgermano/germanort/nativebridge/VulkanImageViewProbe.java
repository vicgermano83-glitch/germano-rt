package dev.vicgermano.germanort.nativebridge;

/**
 * Owns VkImageView objects created for images belonging to an isolated
 * diagnostic swapchain. Views must be destroyed before the swapchain.
 */
public final class VulkanImageViewProbe implements AutoCloseable {
    private final long instanceHandle;
    private final long deviceHandle;
    private final long[] imageViewHandles;
    private boolean closed;

    private VulkanImageViewProbe(
        long instanceHandle, long deviceHandle, long[] imageViewHandles
    ) {
        this.instanceHandle = instanceHandle;
        this.deviceHandle = deviceHandle;
        this.imageViewHandles = imageViewHandles.clone();
    }

    public static VulkanImageViewProbe create(
        long instanceHandle, long deviceHandle, int format, long[] imageHandles
    ) {
        if (instanceHandle == 0L || deviceHandle == 0L || format <= 0
            || imageHandles == null || imageHandles.length == 0) {
            throw new IllegalArgumentException("Valid Vulkan handles, format, and swapchain images are required.");
        }
        long[] views = NativeRendererBridge.createVulkanImageViews(
            instanceHandle, deviceHandle, format, imageHandles
        );
        if (views == null || views.length != imageHandles.length) {
            throw new IllegalStateException("Vulkan returned an invalid image-view array.");
        }
        for (long view : views) {
            if (view == 0L) {
                throw new IllegalStateException("Vulkan returned a null VkImageView.");
            }
        }
        return new VulkanImageViewProbe(instanceHandle, deviceHandle, views);
    }

    public int imageViewCount() {
        return imageViewHandles.length;
    }

    public long[] imageViewHandles() {
        return imageViewHandles.clone();
    }

    @Override
    public synchronized void close() {
        if (closed) return;
        closed = true;
        NativeRendererBridge.destroyVulkanImageViews(
            instanceHandle, deviceHandle, imageViewHandles
        );
    }
}
