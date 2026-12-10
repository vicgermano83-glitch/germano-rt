package dev.vicgermano.germanort.nativebridge;

import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

/**
 * Owns an isolated hidden SDL3 Vulkan window, its surface, device, and
 * diagnostic swapchain. This avoids competing with Minecraft's own swapchain.
 */
public final class VulkanIsolatedSwapchainProbe implements AutoCloseable {
    private static final Logger LOGGER = LoggerFactory.getLogger("Germano RTX");

    private final long instanceHandle;
    private final long windowHandle;
    private final long surfaceHandle;
    private final VulkanDeviceProbe deviceProbe;
    private final VulkanSwapchainProbe swapchainProbe;
    private final VulkanImageViewProbe imageViewProbe;
    private boolean closed;

    private VulkanIsolatedSwapchainProbe(
        long instanceHandle,
        long windowHandle,
        long surfaceHandle,
        VulkanDeviceProbe deviceProbe,
        VulkanSwapchainProbe swapchainProbe,
        VulkanImageViewProbe imageViewProbe
    ) {
        this.instanceHandle = instanceHandle;
        this.windowHandle = windowHandle;
        this.surfaceHandle = surfaceHandle;
        this.deviceProbe = deviceProbe;
        this.swapchainProbe = swapchainProbe;
        this.imageViewProbe = imageViewProbe;
    }

    public static VulkanIsolatedSwapchainProbe create(long instanceHandle) {
        if (instanceHandle == 0L) {
            throw new IllegalArgumentException("A valid VkInstance is required for the isolated swapchain probe.");
        }

        long window = NativeRendererBridge.createHiddenVulkanWindow();
        if (window == 0L) {
            throw new IllegalStateException("SDL3 returned a null hidden Vulkan window.");
        }
        LOGGER.info("Germano RTX isolated test stage 1/5 passed: hidden SDL3 Vulkan helper window created.");

        long surface = 0L;
        VulkanDeviceProbe device = null;
        VulkanSwapchainProbe swapchain = null;
        VulkanImageViewProbe imageViews = null;
        try {
            surface = NativeRendererBridge.createVulkanSurface(window, instanceHandle);
            if (surface == 0L) {
                throw new IllegalStateException("SDL3 returned a null Vulkan surface for the hidden helper window.");
            }
            LOGGER.info("Germano RTX isolated test stage 2/5 passed: helper VkSurfaceKHR created.");

            device = VulkanDeviceProbe.create(instanceHandle, surface);
            LOGGER.info("Germano RTX isolated test stage 3/5 passed: helper VkDevice and queues created.");

            swapchain = VulkanSwapchainProbe.create(
                window,
                instanceHandle,
                device.physicalDeviceHandle(),
                device.deviceHandle(),
                surface,
                device.graphicsQueueFamilyIndex(),
                device.presentQueueFamilyIndex()
            );
            LOGGER.info("Germano RTX isolated test stage 4/5 passed: helper VkSwapchainKHR created with {} images.",
                swapchain.imageCount());

            imageViews = VulkanImageViewProbe.create(
                instanceHandle, device.deviceHandle(), swapchain.format(), swapchain.imageHandles()
            );
            LOGGER.info("Germano RTX isolated test stage 5/5 passed: created {} VkImageView objects.",
                imageViews.imageViewCount());

            return new VulkanIsolatedSwapchainProbe(
                instanceHandle, window, surface, device, swapchain, imageViews
            );
        } catch (RuntimeException | LinkageError failure) {
            if (imageViews != null) {
                try { imageViews.close(); } catch (RuntimeException | LinkageError cleanup) {
                    failure.addSuppressed(cleanup);
                }
            }
            if (swapchain != null) {
                try { swapchain.close(); } catch (RuntimeException | LinkageError cleanup) {
                    failure.addSuppressed(cleanup);
                }
            }
            if (device != null) {
                try { device.close(); } catch (RuntimeException | LinkageError cleanup) {
                    failure.addSuppressed(cleanup);
                }
            }

            boolean surfaceDestroyed = surface == 0L;
            if (surface != 0L) {
                try {
                    NativeRendererBridge.destroyVulkanSurface(instanceHandle, surface);
                    surfaceDestroyed = true;
                } catch (RuntimeException | LinkageError cleanup) {
                    failure.addSuppressed(cleanup);
                }
            }
            if (surfaceDestroyed) {
                try { NativeRendererBridge.destroyHiddenVulkanWindow(window); }
                catch (RuntimeException | LinkageError cleanup) { failure.addSuppressed(cleanup); }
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
            runtimeFailure = error;
        } catch (LinkageError error) {
            linkageFailure = error;
        }

        try {
            deviceProbe.close();
        } catch (RuntimeException error) {
            if (runtimeFailure == null) runtimeFailure = error;
        } catch (LinkageError error) {
            if (linkageFailure == null) linkageFailure = error;
        }

        boolean surfaceDestroyed = false;
        try {
            NativeRendererBridge.destroyVulkanSurface(instanceHandle, surfaceHandle);
            surfaceDestroyed = true;
        } catch (RuntimeException error) {
            if (runtimeFailure == null) runtimeFailure = error;
        } catch (LinkageError error) {
            if (linkageFailure == null) linkageFailure = error;
        }

        if (surfaceDestroyed) {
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
