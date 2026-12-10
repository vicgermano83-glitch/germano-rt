package com.vicgermano.germanortx;

import net.fabricmc.api.ClientModInitializer;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

/**
 * Minimal client bootstrap for the Minecraft 26.3 Fabric integration.
 *
 * The native Vulkan renderer is intentionally not loaded in this pre-alpha.
 */
public final class GermanoRtxClient implements ClientModInitializer {
    private static final Logger LOGGER = LoggerFactory.getLogger("Germano RTX");
    private static final String VERSION = "0.0.1-prealpha.1";

    @Override
    public void onInitializeClient() {
        LOGGER.info("Germano RTX {} initialized.", VERSION);
        LOGGER.info("Target: Minecraft 26.3 / Fabric Loader 0.20.1");
        LOGGER.info(
            "Pre-Alpha stage: bootstrap only. Vulkan and hardware ray tracing are not active in this build."
        );
        LOGGER.info(
            "Runtime: {} {} | Java {}",
            System.getProperty("os.name", "unknown"),
            System.getProperty("os.arch", "unknown"),
            Runtime.version()
        );
    }
}
