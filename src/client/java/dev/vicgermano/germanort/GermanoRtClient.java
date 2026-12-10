package dev.vicgermano.germanort;

import net.fabricmc.api.ClientModInitializer;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

/**
 * Client entrypoint for Germano RTX.
 *
 * This bootstrap deliberately does not replace Minecraft's renderer yet.
 * The native Vulkan/ray-tracing backend will be integrated in a later stage.
 */
public final class GermanoRtClient implements ClientModInitializer {
    private static final Logger LOGGER = LoggerFactory.getLogger("Germano RTX");

    @Override
    public void onInitializeClient() {
        LOGGER.info("Germano RTX bootstrap loaded for Minecraft 26.3.");
        LOGGER.warn("Native Vulkan/ray-tracing backend is not connected yet; vanilla rendering remains active.");
    }
}
