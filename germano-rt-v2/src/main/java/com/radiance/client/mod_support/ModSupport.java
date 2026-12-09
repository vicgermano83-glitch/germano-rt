package com.radiance.client.mod_support;

import com.radiance.client.RadianceClient;
import net.fabricmc.loader.api.FabricLoader;

/**
 * Germano RTX 26.3 currently ships without the old 1.21.4 Distant Horizons
 * renderer integration. Keep startup safe and report the unsupported pairing.
 */
public final class ModSupport {
    public static final boolean DISTANT_HORIZONS = false;

    private ModSupport() {
    }

    public static void initialize() {
        if (FabricLoader.getInstance().isModLoaded("distanthorizons")) {
            RadianceClient.LOGGER.warn(
                "Germano RTX: Distant Horizons integration is disabled for Minecraft 26.3. " +
                "The renderer will continue without Vista/LOD support."
            );
        }
    }
}
