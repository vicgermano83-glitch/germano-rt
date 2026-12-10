package dev.vicgermano.germanort;

import dev.vicgermano.germanort.nativebridge.NativeRendererBridge;
import dev.vicgermano.germanort.nativebridge.SdlWindowHandle;
import dev.vicgermano.germanort.nativebridge.VulkanDeviceProbe;
import dev.vicgermano.germanort.nativebridge.VulkanIsolatedSwapchainProbe;
import dev.vicgermano.germanort.nativebridge.VulkanProbe;
import dev.vicgermano.germanort.nativebridge.VulkanSwapchainProbe;
import net.fabricmc.api.ClientModInitializer;
import net.fabricmc.fabric.api.client.event.lifecycle.v1.ClientLifecycleEvents;
import net.fabricmc.loader.api.FabricLoader;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

import java.util.List;

/**
 * Client entrypoint for Germano RTX.
 *
 * Stable mode loads the bundled JNI library but deliberately performs no
 * additional SDL3 or Vulkan operations during Minecraft startup. The
 * experimental diagnostics remain available behind an explicit JVM flag.
 */
public final class GermanoRtClient implements ClientModInitializer {
    private static final Logger LOGGER = LoggerFactory.getLogger("Germano RTX");
    private static final String DIAGNOSTICS_PROPERTY = "germanort.enableVulkanDiagnostics";
    private static VulkanProbe vulkanProbe;

    @Override
    public void onInitializeClient() {
        LOGGER.info("Germano RTX Beta 1.2 Offscreen Resource Probe loaded for Minecraft 26.3.");

        if (NativeRendererBridge.loadBundled(FabricLoader.getInstance().getGameDir())) {
            LOGGER.info("Germano RTX native bridge loaded successfully.");
        } else {
            LOGGER.warn("Germano RTX native bridge is unavailable: {}",
                NativeRendererBridge.getLoadError());
        }

        if (Boolean.getBoolean(DIAGNOSTICS_PROPERTY)) {
            ClientLifecycleEvents.CLIENT_STARTED.register(client -> inspectSdlWindow());
            ClientLifecycleEvents.CLIENT_STOPPING.register(client -> closeVulkanProbe());
            LOGGER.warn(
                "Germano RTX experimental SDL3/Vulkan diagnostics are ENABLED by -D{}. "
                    + "These diagnostics are not part of the default stable startup path.",
                DIAGNOSTICS_PROPERTY
            );
        } else {
            LOGGER.info(
                "Germano RTX safe mode: no extra SDL3 windows, Vulkan instances, surfaces, devices, "
                    + "or swapchains will be created. Minecraft retains full control of rendering."
            );
        }
    }

    private static void inspectSdlWindow() {
        if (!NativeRendererBridge.isLoaded()) {
            LOGGER.warn("SDL3 window probe skipped because the Germano RTX native bridge did not load.");
            return;
        }

        try {
            long windowHandle = SdlWindowHandle.current();
            String description = NativeRendererBridge.describeWindow(windowHandle);
            LOGGER.info("Germano RTX Minecraft SDL3 window probe: {}", description);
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
            LOGGER.info("Germano RTX diagnostic Vulkan VkInstance=0x{} and Minecraft VkSurfaceKHR=0x{} created successfully.",
                Long.toHexString(probe.instanceHandle()), Long.toHexString(probe.surfaceHandle()));

            VulkanDeviceProbe gameSurfaceDevice = probe.createDeviceProbe();
            LOGGER.info("Germano RTX validated Vulkan GPU for Minecraft surface: {}", gameSurfaceDevice.description());
            LOGGER.info("Germano RTX Minecraft-surface VkDevice=0x{}; graphics queue family={}, presentation queue family={}.",
                Long.toHexString(gameSurfaceDevice.deviceHandle()),
                gameSurfaceDevice.graphicsQueueFamilyIndex(), gameSurfaceDevice.presentQueueFamilyIndex());

            VulkanIsolatedSwapchainProbe isolated = probe.createIsolatedSwapchainProbe();
            VulkanDeviceProbe helperDevice = isolated.deviceProbe();
            VulkanSwapchainProbe swapchain = isolated.swapchainProbe();
            int imageViewCount = isolated.imageViewProbe().imageViewCount();
            LOGGER.info(
                "Germano RTX experimental isolated Vulkan resource test passed: GPU={} VkSwapchainKHR=0x{} swapchainImages={} imageViews={} extent={}x{} format={} colorSpace={} presentMode={} usage=0x{}. No image was acquired and no frame was presented to either window.",
                helperDevice.description(), Long.toHexString(swapchain.swapchainHandle()),
                swapchain.imageCount(), imageViewCount, swapchain.width(), swapchain.height(),
                swapchain.format(), swapchain.colorSpace(), swapchain.presentMode(),
                Integer.toHexString(swapchain.imageUsage())
            );
        } catch (RuntimeException | LinkageError error) {
            LOGGER.warn("Germano RTX experimental Vulkan diagnostics failed. Vanilla rendering is unchanged.", error);
        }
    }

    private static void closeVulkanProbe() {
        VulkanProbe probe = vulkanProbe;
        vulkanProbe = null;
        if (probe == null) return;
        try {
            probe.close();
            LOGGER.info("Germano RTX experimental diagnostic resources cleaned up in dependency order.");
        } catch (RuntimeException | LinkageError error) {
            LOGGER.warn("Germano RTX could not cleanly destroy experimental Vulkan diagnostic resources.", error);
        }
    }
}
