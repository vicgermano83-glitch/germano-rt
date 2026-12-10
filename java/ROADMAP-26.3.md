# Germano RTX — technical roadmap for Minecraft 26.3

## Stage 0 — Bootstrap

- [x] Isolated Java/Fabric project directory.
- [x] Minecraft 26.3 / Fabric Loader 0.20.1 build settings.
- [x] Client entrypoint and startup diagnostics.
- [x] Automated build workflow.
- [ ] Confirm the first CI build and test the JAR in a clean 26.3 instance.

## Stage 1 — Renderer compatibility research

- Port Java-side world, chunk, and entity extraction to 26.3.
- Replace old-version assumptions and mixins with 26.3 APIs and Mojang mappings.
- Define a stable JNI boundary before integrating the native renderer.
- Keep the OpenGL UI path separate from the Vulkan world-rendering path.

## Stage 2 — Native renderer foundation

- Establish the C++23 / CMake / Vulkan build for Windows x64.
- Detect Vulkan ray-tracing device extensions and required features at runtime.
- Fail safely to vanilla rendering when the device or driver cannot create the renderer.
- Keep NVIDIA-specific features optional; do not bundle proprietary runtime DLLs.

## Stage 3 — First actual ray-traced frame

- Submit world geometry and material data to the native renderer.
- Add a minimal ray-traced scene with direct lighting and shadows.
- Validate entities, water, transparent materials, chunk rebuilds, resizing, and resource reloads.
- Add performance controls before enabling expensive effects by default.

## Stage 4 — Visual features

- Indirect lighting and reflections.
- PBR materials and emissive surfaces.
- Atmosphere, fog, water, rain, and clouds.
- Optional reconstruction/upscaling pipelines where hardware and licenses permit.

## Compatibility policy

- Initial target: Windows x64, Minecraft 26.3, Fabric.
- Keep the existing Bedrock-oriented shader-pack files separate from Java renderer code.
- Do not load or overwrite an existing shader pipeline during bootstrap.
- Keep each experimental renderer stage switchable and easy to disable.
