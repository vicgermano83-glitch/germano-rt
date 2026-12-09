package com.radiance.client.util;

import net.minecraft.client.color.block.BlockTintSource;
import net.minecraft.client.renderer.block.BlockAndTintGetter;
import net.minecraft.core.BlockPos;
import net.minecraft.world.level.block.state.BlockState;
import org.jetbrains.annotations.Nullable;

/**
 * Adds a Radiance emission value to the 26.3 block-tint source model.
 *
 * A separate BlockTintSource represents each tint layer, so the former
 * tintIndex parameter is now supplied by BlockColors.getTintSources(state).
 */
public interface BlockColorEmissionProvider extends BlockTintSource {

    ColorEmission getColorEmission(
        BlockState state,
        @Nullable BlockAndTintGetter level,
        @Nullable BlockPos pos
    );

    @Override
    default int color(BlockState state) {
        return getColorEmission(state, null, null).color();
    }

    @Override
    default int colorInWorld(BlockState state, BlockAndTintGetter level, BlockPos pos) {
        return getColorEmission(state, level, pos).color();
    }

    default float getEmission(
        BlockState state,
        @Nullable BlockAndTintGetter level,
        @Nullable BlockPos pos
    ) {
        return getColorEmission(state, level, pos).emission();
    }

    record ColorEmission(int color, float emission) {
    }
}
