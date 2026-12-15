# Germano RTX 0.2.0-alpha.2 — build package

The CI build is intended to produce one self-contained Fabric mod JAR for Minecraft Java 26.3.

The package includes the Java client bootstrap and platform native bridge resources generated from the matching Windows x86-64 and Linux x86-64 native CI jobs.

Loading the native library does not enable Vulkan rendering. The current build keeps Minecraft's vanilla renderer active until the SDL3 window, Vulkan instance/device, swapchain and frame submission stages have been completed and tested in-game.

The downloadable JAR is published as the `germano-rt-minecraft-26.3` GitHub Actions artifact after all native and Java build jobs pass.
