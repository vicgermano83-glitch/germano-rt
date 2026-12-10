# Germano RTX — Java Edition

**Pre-Alpha 0.0.1 — Minecraft 26.3 / Fabric**

This directory is the new Java Edition engine workspace. It is separate from the existing shader-pack ZIP files in the repository root; those files are preserved and are not loaded by this Fabric mod.

## What this pre-alpha does

- Provides a minimal client-side Fabric mod entrypoint for Minecraft 26.3.
- Confirms that Fabric discovers and initializes the mod.
- Prints the game target, operating system, architecture, and Java runtime to `logs/latest.log`.
- Establishes a reproducible Gradle build and a GitHub Actions artifact.

## What it does not do yet

- It does **not** render with Vulkan.
- It does **not** activate hardware ray tracing.
- It does **not** replace Minecraft's renderer or load a Radiance/MCVR native library.
- It does **not** provide DLSS, FSR, reflections, path tracing, or visual changes.

This limitation is deliberate: the public Radiance source currently documents Java branches for 1.20.1, 1.21.1, and 1.21.4, while its 26.x port is marked in progress. Copying its older renderer straight into 26.3 would not make a valid test build.

## Build locally

Requirements: JDK 25 and Gradle 9.8.2.

```powershell
cd java
gradle clean build
```

The mod JAR is written to `build/libs/germanortx-0.0.1-prealpha.1.jar`.

## Test in Minecraft

1. Use a Minecraft 26.3 Fabric instance with Fabric Loader 0.20.1.
2. Put the JAR in that instance's `mods` folder.
3. Launch the game and inspect `logs/latest.log`.
4. Search for `Germano RTX 0.0.1-prealpha.1 initialized.`

A successful test means the Java/Fabric bootstrap works. It is **not** a ray-tracing test yet.

## Build artifact

Pushing changes to the `prealpha-26.3` branch runs the build workflow. The resulting JAR is uploaded as a downloadable workflow artifact when CI succeeds.
