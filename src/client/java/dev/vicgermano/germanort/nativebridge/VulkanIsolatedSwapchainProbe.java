package dev.vicgermano.germanort.nativebridge;

import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

/**
 * Owns a fully independent hidden SDL3 Vulkan window, VkInstance, surface,
 * device, swapchain, and image views. It never reuses Minecraft's window or
 * Vulkan handles.
 */
public final class VulkanIsolatedSwapchainProbe implements AutoCloseable {
    private static final Logger LOGGER = LoggerFactory.getLogger("Germano RTX");

    private final long windowHandle;
    private final VulkanProbe helperProbe;
    private final VulkanDeviceProbe deviceProbe;
    private final VulkanSwapchainProbe swapchainProbe;
    private final VulkanImageViewProbe imageViewProbe;
    private boolean closed;

    private VulkanIsolatedSwapchainProbe(
        long windowHandle,
        VulkanProbe helperProbe,
        VulkanDeviceProbe deviceProbe,
        VulkanSwapchainProbe swapchainProbe,
        VulkanImageViewProbe imageViewProbe
    ) {
        this.windowHandle = windowHandle;
        this.helperProbe = helperProbe;
        this.deviceProbe = deviceProbe;
        this.swapchainProbe = swapchainProbe;
        this.imageViewProbe = imageViewProbe;
    }

    /**
     * Creates the complete probe using a helper-owned VkInstance. In particular,
     * it does not accept or reuse a VkInstance created for Minecraft's window.
     */
    public static VulkanIsolatedSwapchainProbe create() {
        long window = NativeRendererBridge.createHiddenVulkanWindow();
        if (window == 0L) {
            throw new IllegalStateException("SDL3 returned a null hidden Vulkan window.");
        }
        LOGGER.info("Germano RTX isolated test stage 1/5 passed: hidden SDL3 Vulkan helper window created.");

        VulkanProbe helper = null;
        VulkanDeviceProbe device = null;
        VulkanSwapchainProbe swapchain = null;
        VulkanImageViewProbe imageViews = null;
        try {
            helper = VulkanProbe.create(window);
            long instance = helper.instanceHandle();
            long surface = helper.surfaceHandle();
            LOGGER.info("Germano RTX isolated test stage 2/5 passed: independent helper VkInstance and VkSurfaceKHR created.");

            device = VulkanDeviceProbe.create(instance, surface);
            LOGGER.info("Germano RTX isolated test stage 3/5 passed: helper VkDevice and queues created.");

            swapchain = VulkanSwapchainProbe.create(
                window,
                instance,
                device.physicalDeviceHandle(),
                device.deviceHandle(),
                surface,
                device.graphicsQueueFamilyIndex(),
                device.presentQueueFamilyIndex()
            );
            LOGGER.info("Germano RTX isolated test stage 4/5 passed: helper VkSwapchainKHR created with {} images.",
                swapchain.imageCount());

            imageViews = VulkanImageViewProbe.create(
                instance, device.deviceHandle(), swapchain.format(), swapchain.imageHandles()
            );
            LOGGER.info("Germano RTX isolated test stage 5/5 passed: created {} VkImageView objects.",
                imageViews.imageViewCount());

            return new VulkanIsolatedSwapchainProbe(window, helper, device, swapchain, imageViews);
        } catch (RuntimeException | LinkageError failure) {
            if (imageViews != null) {
                try {
                    imageViews.close();
                } catch (RuntimeException | LinkageError cleanup) {
                    failure.addSuppressed(cleanup);
                }
            }
            if (swapchain != null) {
                try {
                    swapchain.close();
                } catch (RuntimeException | LinkageError cleanup) {
                    failure.addSuppressed(cleanup);
                }
            }
            if (device != null) {
                try {
                    device.close();
                } catch (RuntimeException | LinkageError cleanup) {
                    failure.addSuppressed(cleanup);
                }
            }

            boolean helperReleased = helper == null;
            if (helper != null) {
                try {
                    helper.close();
                    helperReleased = true;
                } catch (RuntimeException | LinkageError cleanup) {
                    failure.addSuppressed(cleanup);
                }
            }
            if (helperReleased) {
                try {
                    NativeRendererBridge.destroyHiddenVulkanWindow(window);
                } catch (RuntimeException | LinkageError cleanup) {
                    failure.addSuppressed(cleanup);
                }
            }
            throw failure;
        }
    }

    public VulkanDeviceProbe deviceProbe() {
        return deviceProbe;
    }

    public VulkanSwapchainProbe swapchainProbe() {
        return swapchainProbe;
    }

    public VulkanImageViewProbe imageViewProbe() {
        return imageViewProbe;
    }

    @Override
    public synchronized void close() {
        if (closed) return;
        closed = true;

        RuntimeException runtimeFailure = null;
        LinkageError linkageFailure = null;

        try {
            imageViewProbe.close();
        } catch (RuntimeException error) {
            runtimeFailure = error;
        } catch (LinkageError error) {
            linkageFailure = error;
        }

        try {
            swapchainProbe.close();
        } catch (RuntimeException error) {
            if (runtimeFailure == null) runtimeFailure = error;
        } catch (LinkageError error) {
            if (linkageFailure == null) linkageFailure = error;
        }

        try {
            deviceProbe.close();
        } catch (RuntimeException error) {
            if (runtimeFailure == null) runtimeFailure = error;
        } catch (LinkageError error) {
            if (linkageFailure == null) linkageFailure = error;
        }

        boolean helperReleased = false;
        try {
            helperProbe.close();
            helperReleased = true;
        } catch (RuntimeException error) {
            if (runtimeFailure == null) runtimeFailure = error;
        } catch (LinkageError error) {
            if (linkageFailure == null) linkageFailure = error;
        }

        if (helperReleased) {
            try {
                NativeRendererBridge.destroyHiddenVulkanWindow(windowHandle);
            } catch (RuntimeException error) {
                if (runtimeFailure == null) runtimeFailure = error;
            } catch (LinkageError error) {
                if (linkageFailure == null) linkageFailure = error;
            }
        }

        if (runtimeFailure != null) throw runtimeFailure;
        if (linkageFailure != null) throw linkageFailure;
    }
}
