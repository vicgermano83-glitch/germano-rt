# Beta 1.10 — Vulkan geometry upload

This milestone adds a renderer-independent, headless Vulkan upload path.

- Captured Sodium geometry is packed into a 52-byte interleaved vertex layout and uint32 index stream.
- A separate Vulkan instance/device is created only after the first non-empty scene exists.
- Host-visible staging buffers are copied into Germano-owned device-local vertex/index buffers.
- No SDL window, Vulkan surface, swapchain, Minecraft renderer object, or Minecraft frame loop is used.
- The uploader refreshes its full-scene buffers when the scene's chunk lifecycle revision changes, with a one-second minimum interval.
- Upload resources are released during client shutdown.

This is a GPU residency milestone, not a rendered RTX frame. It does not yet draw the uploaded buffers, perform ray tracing, or replace Minecraft's renderer. Those require a subsequent independent render/acceleration-structure stage.

Runtime validation should confirm:
- a selected discrete GPU (prefer NVIDIA),
- successful vertex and index buffer uploads,
- correct byte counts and stable shutdown cleanup,
- unchanged Minecraft rendering and world interaction.
