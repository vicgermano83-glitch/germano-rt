package com.radiance.client.mod_support;

import net.fabricmc.loader.api.FabricLoader;

/**
 * Germano RTX 26.3: the Radiance 1.21.4 Distant Horizons/Vista integration
 * is intentionally disabled until a compatible 26.3 API port is available.
 */
public final class ModSupport {
    public static final boolean DISTANT_HORIZONS = false;
    private static final System.Logger LOGGER = System.getLogger("Germano RTX");

    private ModSupport() {
    }

    public static void initialize() {
        if (FabricLoader.getInstance().isModLoaded("distanthorizons")) {
            LOGGER.log(System.Logger.Level.WARNING,
                "Distant Horizons was detected, but its 1.21.4 integration is disabled in Germano RTX 26.3. "
                    + "The renderer will continue without LOD/Vista support.");
        }
    }
}
