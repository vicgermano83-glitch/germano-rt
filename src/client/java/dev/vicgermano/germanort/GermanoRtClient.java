package dev.vicgermano.germanort;

import dev.vicgermano.germanort.nativebridge.NativeRendererBridge;
import net.fabricmc.api.ClientModInitializer;
import net.fabricmc.loader.api.FabricLoader;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

/**
 * Client entrypoint for Germano RTX.
 *
 * Loads the bundled native bridge but deliberately leaves Minecraft's
 * renderer untouched until the full SDL3/Vulkan backend is ready.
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

        LOGGER.info("Vanilla rendering remains active while the Vulkan frame backend is under development.");
    }
}
