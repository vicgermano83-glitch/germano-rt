package dev.vicgermano.germanort;

import dev.vicgermano.germanort.capture.MinecraftCaptureAdapter;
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
 * <p>Scene capture remains CPU-side and renderer-neutral. The optional Sodium
 * mixin copies at most one completed section mesh. Experimental Vulkan
 * diagnostics remain opt-in and do not participate in mesh capture.</p>
 */
public final class GermanoRtClient implements ClientModInitializer {
    private static final Logger LOGGER = LoggerFactory.getLogger("Germano RTX");
    private static final String DIAGNOSTICS_PROPERTY = "germanort.enableVulkanDiagnostics";
    private static final String ISOLATED_PROBE_PROPERTY = "germanort.enableIsolatedSwapchainProbe";
    private static VulkanProbe vulkanProbe;
    private static VulkanIsolatedSwapchainProbe isolatedSwapchainProbe;
    private static MinecraftCaptureAdapter captureAdapter;

    @Override
    public void onInitializeClient() {
        LOGGER.info("Germano RTX Beta 1.8 Sodium Chunk Mesh Capture loaded for Minecraft 26.3.");

        captureAdapter = new MinecraftCaptureAdapter(LOGGER);
        captureAdapter.register();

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
                    + "With -D{}=true, the isolated test uses its own hidden SDL3 window, VkInstance, "
                    + "surface, device, and swapchain; it does not create Vulkan resources for Minecraft's window.",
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

        if (isolatedProbeEnabled) {
            inspectIndependentSwapchainProbe();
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
                        + "No Germano RTX VkInstance, VkSurfaceKHR, or VkDevice was created for Minecraft's window."
                );
                LOGGER.warn("To run the main-window diagnostic, select Prefer Vulkan in Minecraft's Graphics API settings and restart.");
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
            LOGGER.info(
                "Germano RTX main-window diagnostics stopped after the device probe. "
                    + "No swapchain or image views were created for Minecraft's window."
            );
        } catch (RuntimeException | LinkageError error) {
            LOGGER.warn(
                "Germano RTX main-window Vulkan diagnostics stopped during stage: {}. Vanilla rendering is unchanged.",
                stage, error
            );
        }
    }

    private static void inspectIndependentSwapchainProbe() {
        String stage = "VkImageView JNI linkage smoke test";
        try {
            NativeRendererBridge.verifyImageViewJniLinkage();
            LOGGER.info(
                "Germano RTX JNI linkage check passed: create/destroy VkImageView native methods both resolved."
            );

            stage = "independent hidden-window Vulkan swapchain and image-view probe";
            VulkanIsolatedSwapchainProbe isolated = VulkanIsolatedSwapchainProbe.create();
            isolatedSwapchainProbe = isolated;

            VulkanDeviceProbe helperDevice = isolated.deviceProbe();
            VulkanSwapchainProbe swapchain = isolated.swapchainProbe();
            int imageViewCount = isolated.imageViewProbe().imageViewCount();
            LOGGER.info(
                "Germano RTX independent Vulkan resource test passed: GPU={} VkSwapchainKHR=0x{} "
                    + "swapchainImages={} imageViews={} extent={}x{} format={} colorSpace={} presentMode={} usage=0x{}. "
                    + "The Minecraft window, instance, device, swapchain, and frame loop were not used. "
                    + "No image was acquired and no frame was presented.",
                helperDevice.description(), Long.toHexString(swapchain.swapchainHandle()),
                swapchain.imageCount(), imageViewCount, swapchain.width(), swapchain.height(),
                swapchain.format(), swapchain.colorSpace(), swapchain.presentMode(),
                Integer.toHexString(swapchain.imageUsage())
            );
        } catch (RuntimeException | LinkageError error) {
            LOGGER.warn(
                "Germano RTX independent Vulkan diagnostics stopped during stage: {}. "
                    + "Minecraft's own renderer was not given any Germano RTX Vulkan objects.",
                stage, error
            );
        }
    }

    private static void closeVulkanProbe() {
        VulkanIsolatedSwapchainProbe isolated = isolatedSwapchainProbe;
        isolatedSwapchainProbe = null;
        VulkanProbe mainWindowProbe = vulkanProbe;
        vulkanProbe = null;

        boolean cleaned = isolated == null && mainWindowProbe == null;
        if (isolated != null) {
            try {
                isolated.close();
                cleaned = true;
            } catch (RuntimeException | LinkageError error) {
                LOGGER.warn("Germano RTX could not fully clean up the independent helper-window Vulkan probe.", error);
            }
        }
        if (mainWindowProbe != null) {
            try {
                mainWindowProbe.close();
                cleaned = true;
            } catch (RuntimeException | LinkageError error) {
                LOGGER.warn("Germano RTX could not fully clean up the main-window diagnostic probe.", error);
            }
        }
        if (cleaned) {
            LOGGER.info("Germano RTX experimental Vulkan resources cleaned up in dependency order.");
        }
    }
}
