package dev.vicgermano.germanort;

import dev.vicgermano.germanort.nativebridge.NativeRendererBridge;
import dev.vicgermano.germanort.nativebridge.SdlWindowHandle;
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

        LOGGER.info("Vanilla rendering remains active while the Vulkan frame backend is under development.");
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
        } catch (RuntimeException | LinkageError error) {
            LOGGER.warn(
                "Germano RTX could not inspect Minecraft's SDL3 window. Vanilla rendering is unchanged.",
                error
            );
        }
    }
}
