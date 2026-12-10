package dev.vicgermano.germanort;

import dev.vicgermano.germanort.nativebridge.NativeRendererBridge;
import dev.vicgermano.germanort.nativebridge.SdlWindowHandle;
import dev.vicgermano.germanort.nativebridge.VulkanDeviceProbe;
import dev.vicgermano.germanort.nativebridge.VulkanProbe;
import dev.vicgermano.germanort.nativebridge.VulkanSwapchainProbe;
import net.fabricmc.api.ClientModInitializer;
import net.fabricmc.fabric.api.client.event.lifecycle.v1.ClientLifecycleEvents;
import net.fabricmc.loader.api.FabricLoader;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

import java.util.List;

/** Client entrypoint for Germano RTX's SDL3/Vulkan diagnostic backend. */
public final class GermanoRtClient implements ClientModInitializer {
    private static final Logger LOGGER = LoggerFactory.getLogger("Germano RTX");
    private static VulkanProbe vulkanProbe;

    @Override
    public void onInitializeClient() {
        LOGGER.info("Germano RTX bootstrap loaded for Minecraft 26.3.");
        if (NativeRendererBridge.loadBundled(FabricLoader.getInstance().getGameDir())) {
            LOGGER.info("Germano RTX native bridge loaded successfully.");
        } else {
            LOGGER.warn("Germano RTX native bridge is unavailable: {}",
                NativeRendererBridge.getLoadError());
        }

        ClientLifecycleEvents.CLIENT_STARTED.register(client -> inspectSdlWindow());
        ClientLifecycleEvents.CLIENT_STOPPING.register(client -> closeVulkanProbe());
        LOGGER.info("Germano RTX Beta 1 diagnostic mode: vanilla rendering remains active; no Vulkan frames are presented.");
    }

    private static void inspectSdlWindow() {
        if (!NativeRendererBridge.isLoaded()) {
            LOGGER.warn("SDL3 window probe skipped because the Germano RTX native bridge did not load.");
            return;
        }

        try {
            long windowHandle = SdlWindowHandle.current();
            String description = NativeRendererBridge.describeWindow(windowHandle);
            LOGGER.info("Germano RTX SDL3 window probe: {}", description);
            if (!description.contains("Vulkan-capable=yes")) {
                LOGGER.warn("Minecraft's SDL3 window is not Vulkan-capable. Select Prefer Vulkan in Graphics settings and restart Minecraft.");
                return;
            }

            List<String> extensions = NativeRendererBridge.getVulkanInstanceExtensions(windowHandle);
            if (extensions.isEmpty()) {
                LOGGER.warn("SDL3 reported a Vulkan-capable window but returned no Vulkan instance extensions.");
            } else {
                LOGGER.info("SDL3 Vulkan instance extensions ({}): {}",
                    extensions.size(), String.join(", ", extensions));
            }

            VulkanProbe probe = VulkanProbe.create(windowHandle);
            vulkanProbe = probe;
            LOGGER.info("Germano RTX diagnostic Vulkan VkInstance=0x{} VkSurfaceKHR=0x{} created successfully.",
                Long.toHexString(probe.instanceHandle()), Long.toHexString(probe.surfaceHandle()));

            VulkanDeviceProbe device = probe.createDeviceProbe();
            LOGGER.info("Germano RTX selected Vulkan physical device: {}", device.description());
            LOGGER.info("Germano RTX VkDevice=0x{} created; graphics queue=0x{} (family {}), presentation queue=0x{} (family {}).",
                Long.toHexString(device.deviceHandle()), Long.toHexString(device.graphicsQueueHandle()),
                device.graphicsQueueFamilyIndex(), Long.toHexString(device.presentQueueHandle()),
                device.presentQueueFamilyIndex());

            VulkanSwapchainProbe swapchain = probe.createSwapchainProbe();
            LOGGER.info(
                "Germano RTX Beta 1 VkSwapchainKHR=0x{} created; images={} extent={}x{} format={} colorSpace={} presentMode={} usage=0x{}. No image was acquired and no frame was presented.",
                Long.toHexString(swapchain.swapchainHandle()), swapchain.imageCount(),
                swapchain.width(), swapchain.height(), swapchain.format(), swapchain.colorSpace(),
                swapchain.presentMode(), Integer.toHexString(swapchain.imageUsage())
            );
        } catch (RuntimeException | LinkageError error) {
            LOGGER.warn("Germano RTX Beta 1 could not initialize its diagnostic Vulkan swapchain. Vanilla rendering is unchanged.", error);
        }
    }

    private static void closeVulkanProbe() {
        VulkanProbe probe = vulkanProbe;
        vulkanProbe = null;
        if (probe == null) return;
        try {
            probe.close();
            LOGGER.info("Germano RTX Beta 1 swapchain, device, surface, and instance destroyed in dependency order.");
        } catch (RuntimeException | LinkageError error) {
            LOGGER.warn("Germano RTX Beta 1 could not cleanly destroy its diagnostic Vulkan resources.", error);
        }
    }
}
