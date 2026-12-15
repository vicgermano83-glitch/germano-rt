package dev.vicgermano.germanort.capture;

import dev.vicgermano.germanort.core.scene.CameraSnapshot;
import dev.vicgermano.germanort.core.scene.GeometryMeshSnapshot;
import dev.vicgermano.germanort.core.scene.SceneSnapshot;
import dev.vicgermano.germanort.core.scene.SceneSnapshotBuilder;
import dev.vicgermano.germanort.core.scene.Vec3;
import net.fabricmc.fabric.api.client.event.lifecycle.v1.ClientChunkEvents;
import net.fabricmc.fabric.api.client.event.lifecycle.v1.ClientTickEvents;
import net.minecraft.client.Camera;
import net.minecraft.client.Minecraft;
import org.slf4j.Logger;

import java.util.List;
import java.util.Objects;

/** Captures the active Minecraft render camera, chunk lifecycle and bounded Sodium geometry. */
public final class MinecraftCaptureAdapter {
    private static final int CAPTURE_INTERVAL_TICKS = 5;
    private static final int LOG_INTERVAL_FRAMES = 1200; // about once per minute

    private final Logger logger;
    private int ticksUntilCapture;
    private int loadedChunkCount;
    private long worldRevision;
    private long frameId;
    private Object lastWorldIdentity;
    private volatile SceneSnapshot latestSnapshot;
    private boolean sceneSummaryLogged;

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
            int removed = SodiumMeshCapture.removeChunk(chunk.getPos().x(), chunk.getPos().z());
            if (removed > 0) {
                logger.debug("Germano RTX removed {} captured section meshes for unloading chunk {},{}.",
                    removed, chunk.getPos().x(), chunk.getPos().z());
            }
            worldRevision++;
        });
        ClientTickEvents.END_CLIENT_TICK.register(this::onEndClientTick);
        logger.info("Germano RTX Minecraft capture adapter registered (active render camera + chunk lifecycle + geometry hooks).");
    }

    private void onEndClientTick(Minecraft client) {
        if (client.player == null) {
            if (lastWorldIdentity != null) {
                clearCapturedWorld("player left the current world");
                lastWorldIdentity = null;
            }
            ticksUntilCapture = 0;
            return;
        }

        Object currentWorldIdentity = client.player.level();
        if (lastWorldIdentity != currentWorldIdentity) {
            if (lastWorldIdentity != null) {
                clearCapturedWorld("client player changed worlds");
            }
            lastWorldIdentity = currentWorldIdentity;
        }
        if (++ticksUntilCapture < CAPTURE_INTERVAL_TICKS) return;
        ticksUntilCapture = 0;

        try {
            Camera renderCamera = client.gameRenderer.mainCamera();
            if (renderCamera == null || !renderCamera.isInitialized()) return;

            net.minecraft.world.phys.Vec3 eye = renderCamera.position();
            var look = renderCamera.forwardVector();
            var cameraUp = renderCamera.upVector();
            Vec3 position = new Vec3((float) eye.x, (float) eye.y, (float) eye.z);
            Vec3 forward = new Vec3(look.x(), look.y(), look.z());
            Vec3 up = new Vec3(cameraUp.x(), cameraUp.y(), cameraUp.z());
            CameraSnapshot camera = new CameraSnapshot(position, forward, up, 70.0f, 0.05f, 256.0f);

            SceneSnapshotBuilder builder = new SceneSnapshotBuilder(++frameId, worldRevision, camera);
            List<GeometryMeshSnapshot> geometryMeshes = SodiumMeshCapture.snapshotGeometryMeshes();
            for (GeometryMeshSnapshot mesh : geometryMeshes) builder.addGeometryMesh(mesh);
            SceneSnapshot snapshot = builder.build();
            latestSnapshot = snapshot;

            SodiumMeshCapture.Stats stats = SodiumMeshCapture.stats();
            if (stats.sections() > 0 && (!sceneSummaryLogged || frameId % LOG_INTERVAL_FRAMES == 0L)) {
                sceneSummaryLogged = true;
                long vertices = snapshot.geometryMeshes().stream().mapToLong(GeometryMeshSnapshot::vertexCount).sum();
                long triangles = snapshot.geometryMeshes().stream().mapToLong(GeometryMeshSnapshot::triangleCount).sum();
                logger.info(
                    "Germano RTX scene snapshot published: frame={} worldRevision={} loadedChunks={} "
                        + "cameraEye=({},{},{}) look=({},{},{}) cameraUp=({},{},{}) thirdPerson={} "
                        + "rendererNeutralMeshes={} geometryVertices={} geometryTriangles={} "
                        + "retainedSections={} retainedRawBytes={} cpuGeometryBytes={}.",
                    snapshot.frameId(), snapshot.worldRevision(), loadedChunkCount,
                    position.x(), position.y(), position.z(),
                    forward.x(), forward.y(), forward.z(),
                    up.x(), up.y(), up.z(), renderCamera.isDetached(),
                    snapshot.meshes().size() + snapshot.geometryMeshes().size(),
                    vertices, triangles, stats.sections(), stats.rawBytes(), stats.cpuBytes());
            }
        } catch (RuntimeException exception) {
            logger.warn("Germano RTX skipped one scene snapshot; Minecraft rendering is unchanged.", exception);
        }
    }

    /**
     * Clears retained CPU geometry when the client leaves a world or the player's
     * world object changes. This uses the lifecycle state already exposed by the
     * client tick, avoiding a dependency on a world-unload event not present in
     * every Fabric API line.
     */
    private void clearCapturedWorld(String reason) {
        int removed = SodiumMeshCapture.clearAll();
        loadedChunkCount = 0;
        worldRevision++;
        ticksUntilCapture = 0;
        latestSnapshot = null;
        sceneSummaryLogged = false;
        logger.info("Germano RTX cleared {} captured sections: {}.", removed, reason);
    }

    /** Returns the most recently published immutable scene snapshot, or null before the first capture. */
    public SceneSnapshot latestSnapshot() { return latestSnapshot; }

    public int loadedChunkCount() { return loadedChunkCount; }
}
