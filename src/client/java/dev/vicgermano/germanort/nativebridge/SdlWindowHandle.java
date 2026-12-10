package dev.vicgermano.germanort.nativebridge;

import com.mojang.blaze3d.platform.Window;
import net.minecraft.client.Minecraft;

/**
 * Accesses the public SDL3 window handle exposed by Minecraft 26.3.
 * Never treat this value as a GLFWwindow pointer or retain it after shutdown.
 */
public final class SdlWindowHandle {
    private SdlWindowHandle() {
    }

    public static long current() {
        Minecraft minecraft = Minecraft.getInstance();
        if (minecraft == null) {
            throw new IllegalStateException("Minecraft is not initialized yet.");
        }

        Window window = minecraft.getWindow();
        if (window == null) {
            throw new IllegalStateException("Minecraft has not created its SDL3 window yet.");
        }

        return window.handle();
    }
}
