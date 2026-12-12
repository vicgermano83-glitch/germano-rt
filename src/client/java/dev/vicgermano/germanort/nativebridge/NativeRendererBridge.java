package dev.vicgermano.germanort.nativebridge;

import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;
import java.util.List;
import java.util.Locale;
import java.util.Objects;

/**
 * Thin JNI boundary to the SDL3 runtime already loaded by Minecraft/LWJGL.
 * The native library is bundled in the mod JAR for supported x64 platforms.
 */
public final class NativeRendererBridge {
    private static volatile boolean loaded;
    private static volatile String loadError = "Native library has not been loaded.";

    private NativeRendererBridge() {
    }

    /**
     * Extracts the platform library bundled in the mod JAR and loads it.
     * No SDL calls are made here; the Minecraft window remains untouched.
     */
    public static synchronized boolean loadBundled(Path gameDirectory) {
        Objects.requireNonNull(gameDirectory, "gameDirectory");
        if (loaded) {
            return true;
        }

        String os = System.getProperty("os.name", "").toLowerCase(Locale.ROOT);
        String arch = System.getProperty("os.arch", "").toLowerCase(Locale.ROOT);
        String resource;
        String fileName;

        if ((os.contains("win")) && (arch.equals("amd64") || arch.equals("x86_64"))) {
            resource = "/natives/windows-x86_64/germanort.dll";
            fileName = "germanort.dll";
        } else if (os.contains("linux")
            && (arch.equals("amd64") || arch.equals("x86_64"))) {
            resource = "/natives/linux-x86_64/libgermanort.so";
            fileName = "libgermanort.so";
        } else {
            loadError = "No bundled Germano RTX native library for platform: " + os + " / " + arch;
            return false;
        }

        Path library = gameDirectory.resolve("germanort").resolve(fileName)
            .toAbsolutePath().normalize();

        try (InputStream input = NativeRendererBridge.class.getResourceAsStream(resource)) {
            if (input == null) {
                loadError = "Bundled native resource is missing from the JAR: " + resource;
                return false;
            }

            Files.createDirectories(library.getParent());
            Files.copy(input, library, StandardCopyOption.REPLACE_EXISTING);
            System.load(library.toString());

            loaded = true;
            loadError = "";
            return true;
        } catch (IOException | LinkageError | SecurityException error) {
            loadError = error.getMessage() == null
                ? error.getClass().getSimpleName()
                : error.getMessage();
            return false;
        }
    }

    /**
     * Optional development path for a manually installed native library.
     */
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
        } catch (LinkageError | SecurityException error) {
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

    /** Creates a tiny hidden SDL3 Vulkan window, separate from Minecraft's native window. */
    public static long createHiddenVulkanWindow() {
        requireLoaded();
        return nativeCreateHiddenVulkanWindow();
    }

    /** Destroys the hidden SDL3 helper window after its Vulkan surface is gone. */
    public static void destroyHiddenVulkanWindow(long sdlWindowHandle) {
        requireLoaded();
        nativeDestroyHiddenVulkanWindow(sdlWindowHandle);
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

    /**
     * Creates an isolated Vulkan instance and an SDL3 surface for diagnostics.
     * No device, swapchain, or presentation queue is created.
     */
    public static long[] createVulkanProbe(long sdlWindowHandle) {
        requireLoaded();
        return nativeCreateVulkanProbe(sdlWindowHandle);
    }

    /**
     * Creates a logical device with graphics and presentation queues for the SDL3 surface.
     * VK_KHR_swapchain is enabled, but no swapchain is created.
     */
    public static long[] createVulkanDeviceProbe(long vkInstanceHandle, long vkSurfaceHandle) {
        requireLoaded();
        return nativeCreateVulkanDeviceProbe(vkInstanceHandle, vkSurfaceHandle);
    }

    /**
     * Creates a diagnostic swapchain and enumerates its VkImage handles.
     * It does not acquire images, submit work, or present frames.
     */
    public static long[] createVulkanSwapchainProbe(
        long sdlWindowHandle, long vkInstanceHandle, long vkPhysicalDeviceHandle,
        long vkDeviceHandle, long vkSurfaceHandle, int graphicsQueueFamily, int presentQueueFamily
    ) {
        requireLoaded();
        return nativeCreateVulkanSwapchainProbe(
            sdlWindowHandle, vkInstanceHandle, vkPhysicalDeviceHandle, vkDeviceHandle,
            vkSurfaceHandle, graphicsQueueFamily, presentQueueFamily
        );
    }

    public static void destroyVulkanSwapchainProbe(
        long vkInstanceHandle, long vkDeviceHandle, long vkSwapchainHandle
    ) {
        requireLoaded();
        nativeDestroyVulkanSwapchainProbe(vkInstanceHandle, vkDeviceHandle, vkSwapchainHandle);
    }

    /** Creates one 2D color image view for each image in an isolated diagnostic swapchain. */
    public static long[] createVulkanImageViews(
        long vkInstanceHandle, long vkDeviceHandle, int format, long[] imageHandles
    ) {
        requireLoaded();
        return nativeCreateVulkanImageViews(vkInstanceHandle, vkDeviceHandle, format, imageHandles);
    }

    /**
     * Resolves both VkImageView JNI entry points without creating Vulkan objects.
     * The create call is deliberately supplied invalid arguments and must be
     * rejected by the native implementation before any Vulkan call is made.
     */
    public static void verifyImageViewJniLinkage() {
        requireLoaded();
        try {
            nativeCreateVulkanImageViews(0L, 0L, 0, null);
            throw new IllegalStateException(
                "The native image-view linkage probe unexpectedly accepted invalid handles.");
        } catch (IllegalArgumentException expected) {
            // Expected: the native method was found and executed its argument guard.
        }
        nativeDestroyVulkanImageViews(0L, 0L, null);
    }

    /** Destroys diagnostic image views before their parent swapchain and device. */
    public static void destroyVulkanImageViews(
        long vkInstanceHandle, long vkDeviceHandle, long[] imageViewHandles
    ) {
        requireLoaded();
        nativeDestroyVulkanImageViews(vkInstanceHandle, vkDeviceHandle, imageViewHandles);
    }

    public static String describePhysicalDevice(long vkInstanceHandle, long physicalDeviceHandle) {
        requireLoaded();
        return nativeDescribePhysicalDevice(vkInstanceHandle, physicalDeviceHandle);
    }

    public static void destroyVulkanDeviceProbe(long vkInstanceHandle, long vkDeviceHandle) {
        requireLoaded();
        nativeDestroyVulkanDeviceProbe(vkInstanceHandle, vkDeviceHandle);
    }

    /**
     * Destroys the diagnostic surface before destroying its Vulkan instance.
     */
    public static void destroyVulkanProbe(long vkInstanceHandle, long vkSurfaceHandle) {
        requireLoaded();
        nativeDestroyVulkanProbe(vkInstanceHandle, vkSurfaceHandle);
    }

    /** Creates an isolated headless Vulkan device for Germano-owned geometry buffers. */
    public static long createGpuUploadSession() {
        requireLoaded();
        return nativeCreateGpuUploadSession();
    }

    public static String describeGpuUploadSession(long sessionHandle) {
        requireLoaded();
        return nativeDescribeGpuUploadSession(sessionHandle);
    }

    /** Uploads interleaved vertex bytes and rebased uint32 indices into device-local buffers. */
    public static long[] uploadGeometry(long sessionHandle, byte[] vertexBytes, byte[] indexBytes) {
        requireLoaded();
        return nativeUploadGeometry(sessionHandle, vertexBytes, indexBytes);
    }

    /** Clears the currently uploaded geometry buffers after all queued use has completed. */
    public static void clearUploadedGeometry(long sessionHandle) {
        requireLoaded();
        if (sessionHandle != 0L) nativeClearUploadedGeometry(sessionHandle);
    }

    /** Creates a graphics pipeline and a color target separate from Minecraft's rendering window. */
    public static void createOffscreenGraphicsPipeline(
        long sessionHandle, byte[] vertexShaderSpirv, byte[] fragmentShaderSpirv, int width, int height
    ) {
        requireLoaded();
        nativeCreateOffscreenGraphicsPipeline(
            sessionHandle, vertexShaderSpirv, fragmentShaderSpirv, width, height);
    }

    /** Draws the uploaded scene with depth testing and returns offscreen color statistics. */
    public static long[] renderOffscreen(long sessionHandle, float[] viewProjection, int indexCount) {
        requireLoaded();
        return nativeRenderOffscreen(sessionHandle, viewProjection, indexCount);
    }

    /** Copies the last completed offscreen RGBA8 frame from Vulkan host-visible readback memory. */
    public static byte[] readOffscreenPixels(long sessionHandle) {
        requireLoaded();
        return nativeReadOffscreenPixels(sessionHandle);
    }

    public static void destroyGpuUploadSession(long sessionHandle) {
        requireLoaded();
        if (sessionHandle != 0L) nativeDestroyGpuUploadSession(sessionHandle);
    }

    private static void requireLoaded() {
        if (!loaded) {
            throw new IllegalStateException(
                "Germano RTX native library is not loaded: " + loadError);
        }
    }

    private static native long nativeCreateGpuUploadSession();
    private static native String nativeDescribeGpuUploadSession(long sessionHandle);
    private static native long[] nativeUploadGeometry(long sessionHandle, byte[] vertexBytes, byte[] indexBytes);
    private static native void nativeClearUploadedGeometry(long sessionHandle);
    private static native void nativeCreateOffscreenGraphicsPipeline(
        long sessionHandle, byte[] vertexShaderSpirv, byte[] fragmentShaderSpirv, int width, int height
    );
    private static native long[] nativeRenderOffscreen(long sessionHandle, float[] viewProjection, int indexCount);
    private static native byte[] nativeReadOffscreenPixels(long sessionHandle);
    private static native void nativeDestroyGpuUploadSession(long sessionHandle);
    private static native long nativeCreateHiddenVulkanWindow();
    private static native void nativeDestroyHiddenVulkanWindow(long sdlWindowHandle);
    private static native String nativeDescribeWindow(long sdlWindowHandle);
    private static native int[] nativeGetWindowSizeInPixels(long sdlWindowHandle);
    private static native String[] nativeGetVulkanInstanceExtensions(long sdlWindowHandle);
    private static native long nativeCreateVulkanSurface(long sdlWindowHandle, long vkInstanceHandle);
    private static native void nativeDestroyVulkanSurface(long vkInstanceHandle, long vkSurfaceHandle);
    private static native long[] nativeCreateVulkanProbe(long sdlWindowHandle);
    private static native void nativeDestroyVulkanProbe(long vkInstanceHandle, long vkSurfaceHandle);
    private static native long[] nativeCreateVulkanDeviceProbe(long vkInstanceHandle, long vkSurfaceHandle);
    private static native long[] nativeCreateVulkanSwapchainProbe(
        long sdlWindowHandle, long vkInstanceHandle, long vkPhysicalDeviceHandle,
        long vkDeviceHandle, long vkSurfaceHandle, int graphicsQueueFamily, int presentQueueFamily
    );
    private static native void nativeDestroyVulkanSwapchainProbe(
        long vkInstanceHandle, long vkDeviceHandle, long vkSwapchainHandle
    );
    private static native long[] nativeCreateVulkanImageViews(
        long vkInstanceHandle, long vkDeviceHandle, int format, long[] imageHandles
    );
    private static native void nativeDestroyVulkanImageViews(
        long vkInstanceHandle, long vkDeviceHandle, long[] imageViewHandles
    );
    private static native String nativeDescribePhysicalDevice(long vkInstanceHandle, long physicalDeviceHandle);
    private static native void nativeDestroyVulkanDeviceProbe(long vkInstanceHandle, long vkDeviceHandle);
}
