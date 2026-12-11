# Beta 1.12 — Depth Buffer + Visual Preview

## Objective

Make the independent Vulkan rasterizer produce a depth-correct offscreen image and expose the actual RGBA8 result for visual debugging, without touching Minecraft's renderer or presentation resources.

## Vulkan changes

- Adds a dedicated depth image, memory allocation and depth-only image view.
- Chooses the first optimal-tiling depth attachment format supported by the selected physical device: D32 float, D24 UNORM/S8, then D16 UNORM.
- Adds color and depth attachments to the offscreen render pass and framebuffer.
- Enables depth testing and depth writes with `VK_COMPARE_OP_LESS`.
- Clears color and depth to the known background and far-depth values on every frame.
- Adds render-pass dependencies covering early/late fragment tests and transfer readback.
- Destroys the pipeline, framebuffer, render pass, image views, images and allocations in dependency order.

## Shading

The preview vertex shader forwards world-space normals. The fragment shader applies a fixed directional Lambert term plus a small ambient contribution. This is ordinary raster shading, not a physically based renderer and not ray tracing.

## PNG diagnostics

`NativeRendererBridge.readOffscreenPixels()` copies the last completed RGBA8 readback buffer to Java. The uploader converts it to an ARGB `BufferedImage` and writes:

`<game-directory>/germanort/debug/offscreen-beta-1.12.png`

The image is saved on the first successful render and then at most once every five seconds. An image-write failure is logged once and does not disable Vulkan rendering.

## Scope and exclusions

- Offscreen target remains 256×144.
- Draw cadence remains throttled to at most two renders per second.
- No SDL window, surface, swapchain, Minecraft framebuffer or Minecraft renderer object is created or modified.
- No Minecraft display replacement is attempted.
- No texture-atlas sampling, BLAS/TLAS, ray tracing pipeline, reflection, global illumination or denoiser is claimed in this version.

## Validation

GitHub Actions must compile the Vulkan 1.0 SPIR-V shaders, build the JNI library on Linux and Windows, compile Java 25/Fabric sources, and run the unit tests before a JAR is considered ready.
