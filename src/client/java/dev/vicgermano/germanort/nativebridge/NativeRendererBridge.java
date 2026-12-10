package dev.vicgermano.germanort.nativebridge;

import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;
import java.util.Objects;

/**
 * Thin JNI boundary to the SDL3 runtime already loaded by Minecraft/LWJGL.
 * The native library is optional; vanilla rendering remains untouched if it
 * has not been installed in the game directory.
 */
public final class NativeRendererBridge {
    private static volatile boolean loaded;
    private static volatile String loadError = "Native library has not been loaded.";

    private NativeRendererBridge() {
    }

    public static synchronized boolean load(Path gameDirectory) {
        Objects.requireNonNull(gameDirectory, "gameDirectory");
        if (loaded) {
            return true;
        }

        Path library = gameDirectory.resolve("germanort")
            .resolve(System.mapLibraryName("germanort"))
            .toAbsolutePath().normalize();

        if (!Files.isRegularFile(library)) {
            loadError = "Native library not found: " + library;
            return false;
        }

        try {
            System.load(library.toString());
            loaded = true;
            loadError = "";
            return true;
        } catch (UnsatisfiedLinkError | SecurityException error) {
            loadError = error.getMessage() == null
                ? error.getClass().getSimpleName()
                : error.getMessage();
            return false;
        }
    }

    public static boolean isLoaded() {
        return loaded;
    }

    public static String getLoadError() {
        return loadError;
    }

    public static String describeWindow(long sdlWindowHandle) {
        requireLoaded();
        return nativeDescribeWindow(sdlWindowHandle);
    }

    public static int[] getWindowSizeInPixels(long sdlWindowHandle) {
        requireLoaded();
        return nativeGetWindowSizeInPixels(sdlWindowHandle);
    }

    public static List<String> getVulkanInstanceExtensions(long sdlWindowHandle) {
        requireLoaded();
        return List.of(nativeGetVulkanInstanceExtensions(sdlWindowHandle));
    }

    public static long createVulkanSurface(long sdlWindowHandle, long vkInstanceHandle) {
        requireLoaded();
        return nativeCreateVulkanSurface(sdlWindowHandle, vkInstanceHandle);
    }

    public static void destroyVulkanSurface(long vkInstanceHandle, long vkSurfaceHandle) {
        requireLoaded();
        nativeDestroyVulkanSurface(vkInstanceHandle, vkSurfaceHandle);
    }

    private static void requireLoaded() {
        if (!loaded) {
            throw new IllegalStateException(
                "Germano RTX native library is not loaded: " + loadError);
        }
    }

    private static native String nativeDescribeWindow(long sdlWindowHandle);
    private static native int[] nativeGetWindowSizeInPixels(long sdlWindowHandle);
    private static native String[] nativeGetVulkanInstanceExtensions(long sdlWindowHandle);
    private static native long nativeCreateVulkanSurface(long sdlWindowHandle, long vkInstanceHandle);
    private static native void nativeDestroyVulkanSurface(long vkInstanceHandle, long vkSurfaceHandle);
}
