package dev.vicgermano.germanort;

import dev.vicgermano.germanort.nativebridge.NativeRendererBridge;
import dev.vicgermano.germanort.nativebridge.SdlWindowHandle;
import dev.vicgermano.germanort.nativebridge.VulkanDeviceProbe;
import dev.vicgermano.germanort.nativebridge.VulkanProbe;
import net.fabricmc.api.ClientModInitializer;
import net.fabricmc.fabric.api.client.event.lifecycle.v1.ClientLifecycleEvents;
import net.fabricmc.loader.api.FabricLoader;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

import java.util.List;

/**
 * Client entrypoint for Germano RTX.
 *
 * Loads the bundled native bridge and probes Minecraft's SDL3 window after
 * client startup. The probe is diagnostic only: vanilla keeps rendering.
 */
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

        LOGGER.info("Vanilla rendering remains active; the diagnostic Vulkan probe does not present frames.");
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
                LOGGER.warn(
                    "Minecraft's SDL3 window is not Vulkan-capable. In Graphics settings, select Prefer Vulkan and restart the game before the next backend test."
                );
                return;
            }

            List<String> extensions =
                NativeRendererBridge.getVulkanInstanceExtensions(windowHandle);

            if (extensions.isEmpty()) {
                LOGGER.warn("SDL3 reported a Vulkan-capable window but returned no Vulkan instance extensions.");
            } else {
                LOGGER.info(
                    "SDL3 Vulkan instance extensions ({}): {}",
                    extensions.size(),
                    String.join(", ", extensions)
                );
            }

            VulkanProbe probe = VulkanProbe.create(windowHandle);
            vulkanProbe = probe;
            LOGGER.info(
                "Germano RTX diagnostic Vulkan VkInstance=0x{} VkSurfaceKHR=0x{} created successfully.",
                Long.toHexString(probe.instanceHandle()),
                Long.toHexString(probe.surfaceHandle())
            );

            VulkanDeviceProbe device = probe.createDeviceProbe();
            LOGGER.info("Germano RTX selected Vulkan physical device: {}", device.description());
            LOGGER.info(
                "Germano RTX VkDevice=0x{} created; graphics queue=0x{} (family {}), "
                    + "presentation queue=0x{} (family {}); VK_KHR_swapchain enabled. "
                    + "No swapchain or frame was created.",
                Long.toHexString(device.deviceHandle()),
                Long.toHexString(device.graphicsQueueHandle()),
                device.graphicsQueueFamilyIndex(),
                Long.toHexString(device.presentQueueHandle()),
                device.presentQueueFamilyIndex()
            );
        } catch (RuntimeException | LinkageError error) {
            LOGGER.warn(
                "Germano RTX could not initialize the diagnostic Vulkan instance/surface. Vanilla rendering is unchanged.",
                error
            );
        }
    }

    private static void closeVulkanProbe() {
        VulkanProbe probe = vulkanProbe;
        vulkanProbe = null;
        if (probe == null) {
            return;
        }

        try {
            probe.close();
            LOGGER.info("Germano RTX diagnostic Vulkan surface and instance destroyed.");
        } catch (RuntimeException | LinkageError error) {
            LOGGER.warn("Germano RTX could not cleanly destroy its diagnostic Vulkan probe.", error);
        }
    }
}
