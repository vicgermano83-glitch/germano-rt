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


## Latest compile probe: block tint adapter

The CI run for the block-tint override set completed the mapping and override stages, then failed at `compileJava` as expected. Javac was configured to capture up to 500 errors. In the resulting log:

- `BlockColorEmissionProvider.java`: 0 reported compiler errors.
- `IBlockColorsExt.java`: 0 reported compiler errors.
- `BlockColorsMixins.java`: 0 reported compiler errors.
- `BlockModelRendererMixins.java`: still reports errors against the removed `BakedQuad` / old block mesh submission signatures.

This proves only that the small tint/emission adapter source files type-check against the current 26.3 compile classpath. It does not prove the mixin applies at runtime, does not validate injection targets, and does not yet connect the emission value to submitted block geometry.

The adapter now targets `BlockTintSource` and `BlockColors.getTintSources(BlockState)`. Tint sources are selected by tint index and may optionally implement `BlockColorEmissionProvider` to expose a Radiance emission value.

## Latest compile probe: NativeImage format compatibility

The latest CI run is [48428994415](https://github.com/vicgermano83-glitch/germano-rt/actions/runs/48428994415). Mapping, Class Tweaker conversion, and all source-override stages completed. The overall compileJava task still fails on the broader 26.3 renderer migration (the probe captures up to 500 javac diagnostics).

The following compatibility sources had **zero compiler diagnostics** in this run:

- TextureProxy.java
- TextureTracker.java
- VulkanConstants.java
- The replacement OpenGLUiTextureUtilMixins.java placeholder

The old TextureUtil.prepareImage(NativeImage.InternalGlFormat, ...) injection was removed from the generated OpenGL UI mixin list and excluded from the source set. In 26.3, TextureUtil no longer exposes that method; texture allocation is now owned by the RenderPearl GPU API. Keeping the old injection active would reference a method that does not exist.

The source adapter now maps channel layouts by byte count:

| NativeImage format | Component count | Vulkan storage format |
|---|---:|---|
| LUMINANCE | 1 | VK_FORMAT_R8_UNORM |
| LUMINANCE_ALPHA | 2 | VK_FORMAT_R8G8_UNORM |
| RGB | 3 | VK_FORMAT_R8G8B8_UNORM |
| RGBA | 4 | VK_FORMAT_R8G8B8A8_UNORM |

This is a compile-level storage-layout mapping for the existing JNI byte-upload contract. It does **not** prove that Vulkan sampling/swizzle semantics for luminance formats match the former OpenGL RED/RG formats. That requires native shader/resource validation.

The remaining texture task is architectural: replace the old OpenGL integer-ID tracker with resource lifetime tracking around RenderPearl GpuTexture objects, create/upload through the current GPU device/command encoder, and connect those resources to the renderer's native handles. The current source adapter does not create GPU textures, does not intercept the new device lifecycle, and does not restore actual texture uploads yet.
## 26.3 render lifecycle bridge

The old Radiance path was built around a large `LevelRenderer` injection and immediate vertex buffers. The 26.3 Fabric rendering lifecycle offers a more appropriate integration boundary:

1. **Extraction:** use `LevelExtractionEvents.END_EXTRACTION` to snapshot only the minimal immutable data required by the native renderer. Do not retain live `ClientLevel` or other thread-unsafe game objects past extraction.
2. **Terrain:** evaluate the level-terrain render context and the terrain drawing events separately from entity submit nodes.
3. **Feature submission:** `LevelRenderEvents.COLLECT_SUBMITS` runs after vanilla entity, block-entity, and particle submit nodes have been collected and before those nodes are drawn. This is the point to investigate for an interoperable custom-submit integration; it is not a replacement for extracting the original scene data.
4. **Pass sequencing:** use the documented drawing events (`START_MAIN`, `AFTER_OPAQUE_TERRAIN`, `AFTER_SOLID_FEATURES`, `AFTER_TRANSLUCENT_FEATURES`, `BEFORE_TRANSLUCENT_TERRAIN`, `AFTER_TRANSLUCENT_TERRAIN`, and `END_MAIN`) to preserve frame ordering.
5. **Invalidation:** clear frame/chunk caches when Fabric signals render-state invalidation after renderer/resource changes.

Fabric's Event Index documents the extraction and drawing boundaries and the order of the submit-node event:
https://wiki.fabricmc.net/tutorial:event_index

Before implementing listeners, verify the exact generic callback signatures against the Fabric API version pinned in `gradle.properties`. The Event Index is useful for lifecycle ordering but is not a substitute for checking the versioned API source and method signatures.

## 26.3 deferred GUI extraction migration

The CI run [48435765298](https://github.com/vicgermano83-glitch/germano-rt/actions/runs/48435765298) applied a dedicated GUI migration script to six Germano RTX sources:

- `ModuleAttributeScreen`
- `RenderPipelineScreen`
- `AttributeWidgetUtil`
- `ShaderPackScreen`
- `ShaderPackSettingsScreen`
- `CategoryVideoOptionEntry`

The migration changes the old `GuiGraphics` drawing model to `GuiGraphicsExtractor`, maps screen and list-entry callbacks to deferred extraction hooks, updates custom widget extraction, moves text and tooltip calls to the current API, changes texture blits to `RenderPipelines.GUI_TEXTURED`, and uses the 2D matrix stack. The pipeline editor's connector curves are now emitted as small GUI rectangles instead of relying on the old `RenderType.gui()` path.

**Compile result:** none of these six files appeared in the javac diagnostics for run 48435765298. The overall Java compile still fails, with diagnostics in 43 other source files (the CI probe captures up to 500 diagnostics). This is compile-level evidence only; no in-game GUI behavior has been tested.

The migration script is `scripts/apply_26_3_gui_mappings.py`. It intentionally does not alter the world renderer, PBR vertex pipeline, SDL/OpenGL lifecycle, or Vulkan backend.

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
