package dev.vicgermano.germanort.mixin.sodium;

import dev.vicgermano.germanort.capture.SodiumMeshCapture;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Pseudo;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfoReturnable;

/**
 * Optional Sodium 0.9.x integration. The hook copies a completed CPU mesh
 * before Sodium transfers ownership of its build output to the upload stage.
 */
@Pseudo
@Mixin(
    targets = "net.caffeinemc.mods.sodium.client.render.chunk.compile.tasks.ChunkBuilderMeshingTask",
    remap = false
)
abstract class SodiumChunkBuilderMeshingTaskMixin {
    @Inject(method = "execute", at = @At("RETURN"), remap = false)
    private void germanort$captureCompletedSectionMesh(CallbackInfoReturnable<Object> callback) {
        SodiumMeshCapture.noteHookReached();
        SodiumMeshCapture.capture(this, callback.getReturnValue());
    }
}
