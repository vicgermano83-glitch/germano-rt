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
 * Stable mode loads the bundled JNI library but performs no additional SDL3
 * or Vulkan operations during Minecraft startup. Experimental diagnostics
 * are staged behind explicit JVM properties.
 */
public final class GermanoRtClient implements ClientModInitializer {
    private static final Logger LOGGER = LoggerFactory.getLogger("Germano RTX");
    private static final String DIAGNOSTICS_PROPERTY = "germanort.enableVulkanDiagnostics";
    private static final String ISOLATED_PROBE_PROPERTY = "germanort.enableIsolatedSwapchainProbe";
    private static VulkanProbe vulkanProbe;

    @Override
    public void onInitializeClient() {
        LOGGER.info("Germano RTX Beta 1.3 Staged Vulkan Diagnostics loaded for Minecraft 26.3.");

        if (NativeRendererBridge.loadBundled(FabricLoader.getInstance().getGameDir())) {
            LOGGER.info("Germano RTX native bridge loaded successfully.");
        } else {
            LOGGER.warn("Germano RTX native bridge is unavailable: {}",
                NativeRendererBridge.getLoadError());
        }

        boolean diagnosticsEnabled = Boolean.getBoolean(DIAGNOSTICS_PROPERTY);
        boolean isolatedProbeEnabled = Boolean.getBoolean(ISOLATED_PROBE_PROPERTY);

        if (diagnosticsEnabled) {
            ClientLifecycleEvents.CLIENT_STARTED.register(client -> inspectSdlWindow(isolatedProbeEnabled));
            ClientLifecycleEvents.CLIENT_STOPPING.register(client -> closeVulkanProbe());
            LOGGER.warn(
                "Germano RTX experimental SDL3/Vulkan diagnostics are ENABLED by -D{}. "
                    + "The Minecraft-surface probe runs first; the separate hidden-window swapchain "
                    + "test requires the additional -D{}=true property.",
                DIAGNOSTICS_PROPERTY, ISOLATED_PROBE_PROPERTY
            );
        } else {
            if (isolatedProbeEnabled) {
                LOGGER.warn(
                    "The isolated swapchain property is set, but it is ignored because -D{}=true is required first.",
                    DIAGNOSTICS_PROPERTY
                );
            }
            LOGGER.info(
                "Germano RTX safe mode: no extra SDL3 windows, Vulkan instances, surfaces, devices, "
                    + "or swapchains will be created. Minecraft retains full control of rendering."
            );
        }
    }

    private static void inspectSdlWindow(boolean isolatedProbeEnabled) {
        if (!NativeRendererBridge.isLoaded()) {
            LOGGER.warn("SDL3/Vulkan diagnostics skipped because the Germano RTX native bridge did not load.");
            return;
        }

        String stage = "SDL3 window inspection";
        try {
            long windowHandle = SdlWindowHandle.current();
            String description = NativeRendererBridge.describeWindow(windowHandle);
            LOGGER.info("Germano RTX Minecraft SDL3 window probe: {}", description);
            if (!description.contains("Vulkan-capable=yes")) {
                LOGGER.warn(
                    "Germano RTX diagnostics safely stopped before Vulkan object creation: "
                        + "Minecraft's SDL3 window lacks SDL_WINDOW_VULKAN. "
                        + "This is an OpenGL/non-Vulkan startup, not a failed VkImageView test. "
                        + "No Germano RTX VkInstance, VkSurfaceKHR, VkDevice, helper window, or swapchain was created."
                );
                LOGGER.warn("To run the Vulkan stages, select Prefer Vulkan in Minecraft's Graphics API settings and restart.");
                return;
            }

            stage = "SDL3 Vulkan instance-extension query";
            List<String> extensions = NativeRendererBridge.getVulkanInstanceExtensions(windowHandle);
            if (extensions.isEmpty()) {
                LOGGER.warn("SDL3 reported a Vulkan-capable window but returned no Vulkan instance extensions.");
                return;
            }
            LOGGER.info("SDL3 Vulkan instance extensions ({}): {}",
                extensions.size(), String.join(", ", extensions));

            stage = "Minecraft-window VkInstance/VkSurfaceKHR creation";
            VulkanProbe probe = VulkanProbe.create(windowHandle);
            vulkanProbe = probe;
            LOGGER.info(
                "Germano RTX diagnostic Vulkan VkInstance=0x{} and Minecraft VkSurfaceKHR=0x{} created successfully.",
                Long.toHexString(probe.instanceHandle()), Long.toHexString(probe.surfaceHandle())
            );

            stage = "Minecraft-surface VkDevice and queue probe";
            VulkanDeviceProbe gameSurfaceDevice = probe.createDeviceProbe();
            LOGGER.info("Germano RTX validated Vulkan GPU for Minecraft surface: {}",
                gameSurfaceDevice.description());
            LOGGER.info(
                "Germano RTX Minecraft-surface VkDevice=0x{}; graphics queue family={}, presentation queue family={}.",
                Long.toHexString(gameSurfaceDevice.deviceHandle()),
                gameSurfaceDevice.graphicsQueueFamilyIndex(), gameSurfaceDevice.presentQueueFamilyIndex()
            );

            if (!isolatedProbeEnabled) {
                LOGGER.info(
                    "Germano RTX staged diagnostics stopped after the Minecraft-surface device probe. "
                        + "The hidden SDL3 helper window, isolated swapchain, and VkImageViews were NOT created. "
                        + "Add -D{}=true only in a duplicated test instance to run that next stage.",
                    ISOLATED_PROBE_PROPERTY
                );
                return;
            }

            stage = "isolated helper-window swapchain and VkImageView probe";
            VulkanIsolatedSwapchainProbe isolated = probe.createIsolatedSwapchainProbe();
            VulkanDeviceProbe helperDevice = isolated.deviceProbe();
            VulkanSwapchainProbe swapchain = isolated.swapchainProbe();
            int imageViewCount = isolated.imageViewProbe().imageViewCount();
            LOGGER.info(
                "Germano RTX experimental isolated Vulkan resource test passed: GPU={} VkSwapchainKHR=0x{} "
                    + "swapchainImages={} imageViews={} extent={}x{} format={} colorSpace={} presentMode={} usage=0x{}. "
                    + "No image was acquired and no frame was presented to either window.",
                helperDevice.description(), Long.toHexString(swapchain.swapchainHandle()),
                swapchain.imageCount(), imageViewCount, swapchain.width(), swapchain.height(),
                swapchain.format(), swapchain.colorSpace(), swapchain.presentMode(),
                Integer.toHexString(swapchain.imageUsage())
            );
        } catch (RuntimeException | LinkageError error) {
            LOGGER.warn(
                "Germano RTX experimental Vulkan diagnostics stopped during stage: {}. Vanilla rendering is unchanged.",
                stage, error
            );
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
