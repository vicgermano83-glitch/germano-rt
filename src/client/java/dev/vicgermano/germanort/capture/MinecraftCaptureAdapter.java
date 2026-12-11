package dev.vicgermano.germanort.capture;

import dev.vicgermano.germanort.core.scene.CameraSnapshot;
import dev.vicgermano.germanort.core.scene.SceneSnapshot;
import dev.vicgermano.germanort.core.scene.SceneSnapshotBuilder;
import dev.vicgermano.germanort.core.scene.Vec3;
import net.fabricmc.fabric.api.client.event.lifecycle.v1.ClientChunkEvents;
import net.fabricmc.fabric.api.client.event.lifecycle.v1.ClientTickEvents;
import net.minecraft.client.Minecraft;
import org.slf4j.Logger;

import java.util.Objects;

/**
 * First, renderer-neutral Minecraft capture adapter.
 *
 * <p>This stage captures the player's eye pose and chunk lifecycle counters.
 * It deliberately does not inspect chunk section meshes or change rendering.</p>
 */
public final class MinecraftCaptureAdapter {
    private static final int CAPTURE_INTERVAL_TICKS = 5;
    private static final int LOG_INTERVAL_FRAMES = 20;

    private final Logger logger;
    private int ticksUntilCapture;
    private int loadedChunkCount;
    private long worldRevision;
    private long frameId;
    private volatile SceneSnapshot latestSnapshot;

    public MinecraftCaptureAdapter(Logger logger) {
        this.logger = Objects.requireNonNull(logger, "logger");
    }

    public void register() {
        ClientChunkEvents.CHUNK_LOAD.register((level, chunk) -> {
            loadedChunkCount++;
            worldRevision++;
        });
        ClientChunkEvents.CHUNK_UNLOAD.register((level, chunk) -> {
            loadedChunkCount = Math.max(0, loadedChunkCount - 1);
            worldRevision++;
        });
        ClientTickEvents.END_CLIENT_TICK.register(this::onEndClientTick);
        logger.info("Germano RTX Minecraft capture adapter registered (tick + chunk lifecycle hooks).");
    }

    private void onEndClientTick(Minecraft client) {
        if (client.player == null) {
            ticksUntilCapture = 0;
            return;
        }

        if (++ticksUntilCapture < CAPTURE_INTERVAL_TICKS) {
            return;
        }
        ticksUntilCapture = 0;

        try {
            net.minecraft.world.phys.Vec3 eye = client.player.getEyePosition();
            net.minecraft.world.phys.Vec3 look = client.player.getLookAngle();

            Vec3 position = new Vec3((float) eye.x, (float) eye.y, (float) eye.z);
            Vec3 forward = new Vec3((float) look.x, (float) look.y, (float) look.z);
            Vec3 up = Math.abs(forward.y()) > 0.999f
                ? new Vec3(0.0f, 0.0f, 1.0f)
                : new Vec3(0.0f, 1.0f, 0.0f);

            CameraSnapshot camera = new CameraSnapshot(
                position,
                forward,
                up,
                70.0f,
                0.05f,
                256.0f
            );

            SceneSnapshot snapshot = new SceneSnapshotBuilder(
                ++frameId,
                worldRevision,
                camera
            ).build();
            latestSnapshot = snapshot;

            if (frameId == 1L || frameId % LOG_INTERVAL_FRAMES == 0L) {
                logger.info(
                    "Germano RTX scene context captured: frame={} worldRevision={} loadedChunks={} "
                        + "cameraEye=({},{},{}) look=({},{},{}) rendererNeutralMeshes={} "
                        + "(raw Sodium mesh capture is reported separately).",
                    snapshot.frameId(),
                    snapshot.worldRevision(),
                    loadedChunkCount,
                    position.x(), position.y(), position.z(),
                    forward.x(), forward.y(), forward.z(),
                    snapshot.meshes().size()
                );
            }
        } catch (RuntimeException exception) {
            logger.warn("Germano RTX skipped one scene-context capture; Minecraft rendering is unchanged.", exception);
        }
    }

    /** Returns the most recently published immutable scene snapshot, or null before the first capture. */
    public SceneSnapshot latestSnapshot() {
        return latestSnapshot;
    }

    public int loadedChunkCount() {
        return loadedChunkCount;
    }
}
