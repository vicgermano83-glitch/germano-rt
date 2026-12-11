# Beta 1.13 — Active Camera Capture

## What changed

- Captures the active `GameRenderer` camera rather than reconstructing a camera from the player entity.
- Uses the active camera's world position, look vector and up vector.
- Includes detached/third-person state and camera-up coordinates in periodic scene snapshot diagnostics.
- Keeps the camera snapshot immutable and renderer-neutral.
- Expands view-projection tests to cover translated world coordinates, a camera facing the positive X axis, Vulkan framebuffer Y orientation, forward depth and points behind the camera.

## Why

The player entity's eye position and look angle can differ from the camera actually used by Minecraft, most visibly when the camera is detached or in third-person mode. The offscreen preview should follow the active render camera, not an approximation based on player state.

## Preserved safety boundaries

- No changes to Minecraft's render graph, framebuffer, window, or swapchain.
- No extra SDL window, surface, or presentation path.
- Vulkan preview remains 256×144 and is throttled.
- This beta is still conventional Vulkan rasterization with depth testing, not ray tracing.

## Runtime diagnostics

Scene snapshot lines now include:

- `cameraEye=(x,y,z)`
- `look=(x,y,z)`
- `cameraUp=(x,y,z)`
- `thirdPerson=true|false`

Build validation remains the responsibility of the GitHub Actions workflow: Windows/Linux native builds, SPIR-V validation, Java/Fabric compilation and unit tests.
