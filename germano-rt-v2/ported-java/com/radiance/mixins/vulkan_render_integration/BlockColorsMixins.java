package com.radiance.mixins.vulkan_render_integration;

import com.radiance.client.util.BlockColorEmissionProvider;
import com.radiance.mixin_related.extensions.vulkan_render_integration.IBlockColorsExt;
import java.util.List;
import net.minecraft.client.color.block.BlockTintSource;
import net.minecraft.client.color.block.BlockColors;
import net.minecraft.client.renderer.block.BlockAndTintGetter;
import net.minecraft.core.BlockPos;
import net.minecraft.world.level.block.state.BlockState;
import org.jetbrains.annotations.Nullable;
import org.spongepowered.asm.mixin.Mixin;

@Mixin(BlockColors.class)
public abstract class BlockColorsMixins implements IBlockColorsExt {

    @Override
    public float radiance$getEmission(
        BlockState state,
        @Nullable BlockAndTintGetter level,
        @Nullable BlockPos pos,
        int tintIndex
    ) {
        if (tintIndex < 0) {
            return 0.0F;
        }

        List<BlockTintSource> tintSources = ((BlockColors) (Object) this).getTintSources(state);
        if (tintIndex >= tintSources.size()) {
            return 0.0F;
        }

        BlockTintSource tintSource = tintSources.get(tintIndex);
        if (tintSource instanceof BlockColorEmissionProvider emissionProvider) {
            return emissionProvider.getEmission(state, level, pos);
        }

        return 0.0F;
    }
}
