# Build artifact

This branch runs the final CI build for the self-contained Minecraft 26.3 Germano RTX JAR. The native bridge libraries are built for Windows x86-64 and Linux x86-64, embedded into the JAR, and published as the `germano-rt-minecraft-26.3` workflow artifact.

The current implementation loads the native library but does not yet replace the vanilla renderer or enable Ray Tracing.
