# Germano RTX — Minecraft 26.3 port notes

## Verified progress

- The Radiance 1.21.4 Java snapshot has been converted from Yarn names to Mojang names: 183 Java source files.
- The legacy Access Widener has been remapped and converted to Class Tweaker v1 with the official namespace: 66 access rules.
- The Distant Horizons/Vista integration is disabled until it can be ported against a compatible API.
- A compile probe against the configured Minecraft 26.3 environment was run. It currently fails during `compileJava`; the CI job now reports that failure instead of showing a misleading green result.
- There is no working mod JAR, native DLL, JNI validation, or in-game test yet.

## Why this is a renderer port, not a simple mapping update

Minecraft 26.3's technical changes focus primarily on rendering. Fabric's 26.3 release notes and porting guide describe the version-specific developer changes:

- https://www.fabricmc.net/2026/09/15/263.html
- https://docs.fabricmc.net/develop/porting/index

The first compiler probe exposed several groups of incompatible old APIs:

| Older Radiance 1.21.4 API | Minecraft 26.3 direction | Porting treatment |
|---|---|---|
| `ResourceLocation` | `net.minecraft.resources.Identifier` | Safe standalone rename automated by `scripts/apply_26_3_safe_mappings.py`. |
| `MultiBufferSource` / immediate vertex consumers | Submission collectors and deferred render-state submission | No drop-in alias; entity/item/particle submission needs redesign. |
| `RenderType` / `RenderStateShard` | Render types in the new render-type package, backed by render pipelines and render setup | Rebuild pipeline/state mapping; moving imports alone is insufficient. |
| `com.mojang.blaze3d.vertex.VertexFormat` | RenderPearl vertex-format/topology APIs | Rewrite vertex layout and topology translation. |
| `NativeImage.InternalGlFormat` | Current `NativeImage.Format` and backend texture formats | Define an explicit format conversion; old channel enums are not one-to-one. |
| `ItemInHandRenderer` / `LightTexture` | First-person hands/items renderer / `Lightmap` | Rebind renderer lifecycle and state ownership. |
| Old atlas `SpriteSupplier` hooks | Updated sprite-source/resource loading | Rebuild atlas interception against the new loading contract. |
| Old `CompiledSection` chunk hook | New compiled section mesh/render state path | Rework chunk capture rather than renaming the old nested type. |
| Old `GameRenderer.renderLevel(DeltaTracker)`-style hooks | Extraction and render phases with deferred submission | Rebuild the frame integration around extraction and submission phases. |

Fabric's rendering guide explains the move toward render pipelines and render states, including preparing one frame while another is being drawn. That is why legacy immediate-mode mixins cannot be ported by just changing package names:
https://docs.fabricmc.net/develop/rendering/basic-concepts

## Recommended implementation order

1. Define a 26.3 frame bridge that captures world, entity, particle, and UI render state without relying on the old immediate-mode buffer provider.
2. Port the RenderPearl vertex format/topology bridge and render-pipeline translation.
3. Port texture uploads, NativeImage formats, lightmap handling, and sprite-atlas loading.
4. Reimplement entity, held-item, particle, block-entity, and chunk submission hooks against the new submission collectors.
5. Rebind the OpenGL UI integration to the current GameRenderer lifecycle.
6. Validate every Mixin target and descriptor against the 26.3 runtime before enabling it.
7. Only then build and test the native C++/Vulkan renderer and JNI bridge, package a JAR, and run an in-game smoke test.

## Guardrails

- Keep the original Germano RTX 0.1.1 untouched.
- Keep the Radiance upstream snapshot and third-party license notices intact.
- Do not mark mixins, JNI, native DLL, or runtime checks complete based only on Java compilation.
- Do not publish a JAR until the Java sources, Mixin targets, native binaries, and in-game startup have all been verified.
