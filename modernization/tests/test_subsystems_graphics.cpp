// ============================================================================
// OpenTS Modernization - Graphics Subsystems & RHI FrameGraph Verification Suite
// File: test_subsystems_graphics.cpp
// ============================================================================

#include "opents/subsystems/rhi_framegraph.hpp"
#include "opents/subsystems/clustered_lighting_bridge.hpp"
#include "opents/subsystems/shp_palette_gpu.hpp"
#include "opents/subsystems/render_interpolator.hpp"
#include "opents/subsystems/tabbed_sidebar_hud.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 2.0f * kPi;
constexpr float kEpsilon = 1.0e-4f;

int g_PassedChecks = 0;
int g_FailedChecks = 0;

void CheckImpl(bool condition, const char* expr, const char* file, int line) {
    if (condition) {
        ++g_PassedChecks;
    } else {
        ++g_FailedChecks;
        std::fprintf(stderr, "[FAIL] %s:%d: %s\n", file, line, expr);
    }
}

void CheckNearImpl(float actual, float expected, float tol, const char* expr, const char* file, int line) {
    if (std::fabs(actual - expected) <= tol) {
        ++g_PassedChecks;
    } else {
        ++g_FailedChecks;
        std::fprintf(
            stderr,
            "[FAIL] %s:%d: %s (actual=%.6f, expected=%.6f, tol=%.6f)\n",
            file, line, expr,
            static_cast<double>(actual),
            static_cast<double>(expected),
            static_cast<double>(tol));
    }
}

#define CHECK(cond) CheckImpl((cond), #cond, __FILE__, __LINE__)
#define CHECK_NEAR(actual, expected, tol) CheckNearImpl((actual), (expected), (tol), #actual " ~= " #expected, __FILE__, __LINE__)

} // namespace

using namespace opents::subsystems;

// ----------------------------------------------------------------------------
// 1. RHI FrameGraph & Deferred G-Buffer Verification
// ----------------------------------------------------------------------------
void TestRhiFrameGraph() {
    std::printf("[TEST] 1. RHI FrameGraph & Render Pipeline...\n");

    RhiFrameGraph fg;
    CHECK(!fg.IsInitialized());
    CHECK(fg.GetFrameCount() == 0);

    // Invalid dimensions rejection
    GBufferDimensions invalid_dims{0, 0, 0.0f};
    CHECK(!fg.Initialize(RenderBackendType::Direct3D12, invalid_dims));

    // Valid initialization (1080p D3D12)
    GBufferDimensions dims{1920, 1080, 16.0f / 9.0f};
    CHECK(fg.Initialize(RenderBackendType::Direct3D12, dims));
    CHECK(fg.IsInitialized());
    CHECK(fg.GetBackend() == RenderBackendType::Direct3D12);
    CHECK(fg.GetDimensions().width == 1920);
    CHECK(fg.GetDimensions().height == 1080);
    CHECK_NEAR(fg.GetDimensions().aspect_ratio, 1.777778f, 0.001f);

    // Visual Mode Management (Default ModernizedHdPbr <-> Classic1999Indexed)
    CHECK(fg.GetVisualMode() == opents::gfx::RenderVisualMode::ModernizedHdPbr);
    fg.ToggleVisualMode();
    CHECK(fg.GetVisualMode() == opents::gfx::RenderVisualMode::Classic1999Indexed);
    fg.ToggleVisualMode();
    CHECK(fg.GetVisualMode() == opents::gfx::RenderVisualMode::ModernizedHdPbr);
    fg.SetVisualMode(opents::gfx::RenderVisualMode::Classic1999Indexed);
    CHECK(fg.GetVisualMode() == opents::gfx::RenderVisualMode::Classic1999Indexed);
    fg.SetVisualMode(opents::gfx::RenderVisualMode::ModernizedHdPbr);

    // Dynamic resolution resize
    fg.Resize(2560, 1440);
    CHECK(fg.GetDimensions().width == 2560);
    CHECK(fg.GetDimensions().height == 1440);
    CHECK_NEAR(fg.GetDimensions().aspect_ratio, 2560.0f / 1440.0f, 0.001f);

    // Execute Frame passes
    fg.BeginFrame();
    CHECK(fg.GetPassStats().empty());

    fg.ExecutePass(FrameGraphPassId::GBuffer_Terrain);
    fg.ExecutePass(FrameGraphPassId::GBuffer_Voxels);
    fg.ExecutePass(FrameGraphPassId::GBuffer_Sprites);
    fg.ExecutePass(FrameGraphPassId::Cluster_Light_Cull);
    fg.ExecutePass(FrameGraphPassId::Deferred_Lighting_Resolve);
    fg.ExecutePass(FrameGraphPassId::Ion_Storm_PostProcess);
    fg.ExecutePass(FrameGraphPassId::HUD_Composite);

    const auto& stats = fg.GetPassStats();
    CHECK(stats.size() == 7);
    CHECK(stats[0].pass_id == FrameGraphPassId::GBuffer_Terrain);
    CHECK(stats[0].draw_calls > 0);
    CHECK(stats[0].primitives > 0);
    CHECK(stats[0].duration_ms > 0.0f);

    CHECK(stats[1].pass_id == FrameGraphPassId::GBuffer_Voxels);
    CHECK(stats[1].draw_calls > 0);

    CHECK(stats[2].pass_id == FrameGraphPassId::GBuffer_Sprites);
    CHECK(stats[3].pass_id == FrameGraphPassId::Cluster_Light_Cull);
    CHECK(stats[4].pass_id == FrameGraphPassId::Deferred_Lighting_Resolve);
    CHECK(stats[5].pass_id == FrameGraphPassId::Ion_Storm_PostProcess);
    CHECK(stats[6].pass_id == FrameGraphPassId::HUD_Composite);

    fg.EndFrame();
    CHECK(fg.GetFrameCount() == 1);

    // Frame 2
    fg.BeginFrame();
    CHECK(fg.GetPassStats().empty());
    fg.ExecutePass(FrameGraphPassId::GBuffer_Terrain);
    fg.EndFrame();
    CHECK(fg.GetFrameCount() == 2);

    // Shutdown
    fg.Shutdown();
    CHECK(!fg.IsInitialized());
    CHECK(fg.GetFrameCount() == 0);
    CHECK(fg.GetPassStats().empty());
}

// ----------------------------------------------------------------------------
// 2. Clustered Lighting Bridge & Light Harvester Verification
// ----------------------------------------------------------------------------
void TestClusteredLightingBridge() {
    std::printf("[TEST] 2. Clustered Lighting Bridge & 2.5D Culling...\n");

    ClusteredLightingBridge bridge;
    bridge.Initialize(1920, 1080);
    CHECK(bridge.GetActiveLightCount() == 0);
    CHECK(!bridge.IsIonStormActive());

    // Ambient Lighting
    bridge.SetAmbientLighting(0.5f, 0.5f, 0.6f, 0.8f);
    const auto& amb = bridge.GetAmbientLinearRgb();
    CHECK_NEAR(amb[0], 0.40f, 0.001f);
    CHECK_NEAR(amb[1], 0.40f, 0.001f);
    CHECK_NEAR(amb[2], 0.48f, 0.001f);
    CHECK_NEAR(amb[3], 1.0f, 0.001f);

    // Ion Storm Lighting State
    bridge.SetIonStormActive(true, 0.5f, 0.2f, 0.4f, 0.8f);
    CHECK(bridge.IsIonStormActive());
    const auto& ion_amb = bridge.GetAmbientLinearRgb();
    CHECK_NEAR(ion_amb[0], 0.10f, 0.001f); // 0.2 * 0.5
    CHECK_NEAR(ion_amb[1], 0.20f, 0.001f); // 0.4 * 0.5
    CHECK_NEAR(ion_amb[2], 0.40f, 0.001f); // 0.8 * 0.5
    bridge.SetIonStormActive(false);
    CHECK(!bridge.IsIonStormActive());

    // Point Light Submission & Stealth Void Absorption
    opents::gfx::ClusteredPointLightGpu light_expl{};
    light_expl.world_leptons[0] = 60.0f;  // cluster cx = 0 (1920 / 16 = 120 px/tile)
    light_expl.world_leptons[1] = 30.0f;  // cluster cy = 0 (1080 / 16 = 67.5 px/tile)
    light_expl.world_leptons[2] = 0.0f;   // cluster cz = 0
    light_expl.radius_leptons   = 20.0f;
    light_expl.color_rgb[0]     = 1.0f;
    light_expl.color_rgb[1]     = 0.8f;
    light_expl.color_rgb[2]     = 0.2f;
    light_expl.intensity        = 5.0f;
    CHECK(bridge.AddPointLight(light_expl, LightSourceType::PointExplosion, 0.5f));

    opents::gfx::ClusteredPointLightGpu light_stealth{};
    light_stealth.world_leptons[0] = 1860.0f; // cluster cx = 15
    light_stealth.world_leptons[1] = 1040.0f; // cluster cy = 15
    light_stealth.world_leptons[2] = 0.0f;
    light_stealth.radius_leptons   = 30.0f;
    light_stealth.color_rgb[0]     = 0.1f;
    light_stealth.color_rgb[1]     = 0.1f;
    light_stealth.color_rgb[2]     = 0.1f;
    light_stealth.intensity        = 2.0f; // Should be inverted to negative intensity
    CHECK(bridge.AddPointLight(light_stealth, LightSourceType::StealthDarknessVoid, 0.0f));

    opents::gfx::ClusteredPointLightGpu light_tib{};
    light_tib.world_leptons[0] = 960.0f; // cluster cx = 8
    light_tib.world_leptons[1] = 540.0f; // cluster cy = 8
    light_tib.world_leptons[2] = 0.0f;
    light_tib.radius_leptons   = 40.0f;
    light_tib.color_rgb[0]     = 0.0f;
    light_tib.color_rgb[1]     = 1.0f;
    light_tib.color_rgb[2]     = 0.0f;
    light_tib.intensity        = 3.0f;
    CHECK(bridge.AddPointLight(light_tib, LightSourceType::TiberiumEmissive, 0.0f));

    CHECK(bridge.GetActiveLightCount() == 3);

    // Verify negative stealth intensity inversion
    const auto active_lights = bridge.GetActiveLights();
    CHECK(active_lights[1].source_type == LightSourceType::StealthDarknessVoid);
    CHECK(active_lights[1].gpu_data.intensity < 0.0f);
    CHECK_NEAR(active_lights[1].gpu_data.intensity, -2.0f, 0.001f);

    // 2.5D Cluster Binning
    bridge.BuildClusters();

    // Check cluster (0, 0, 0) contains explosion light (index 0)
    const auto c0 = bridge.GetClusterLightIndices(0, 0, 0);
    CHECK(c0.size() == 1);
    CHECK(c0[0] == 0);

    // Check cluster (15, 15, 0) contains stealth light (index 1)
    const auto c15 = bridge.GetClusterLightIndices(15, 15, 0);
    CHECK(c15.size() == 1);
    CHECK(c15[0] == 1);

    // Check cluster (8, 8, 0) contains tiberium light (index 2)
    const auto c8 = bridge.GetClusterLightIndices(8, 8, 0);
    CHECK(c8.size() == 1);
    CHECK(c8[0] == 2);

    // Check unrelated cluster (3, 3, 0) is empty
    const auto c3 = bridge.GetClusterLightIndices(3, 3, 0);
    CHECK(c3.empty());

    // Out of bounds cluster query
    const auto c_oob = bridge.GetClusterLightIndices(16, 16, 16);
    CHECK(c_oob.empty());

    // Transient light clearing
    bridge.ClearTransientLights();
    CHECK(bridge.GetActiveLightCount() == 2); // Explosion was transient, stealth & tib are persistent
    const auto remaining = bridge.GetActiveLights();
    CHECK(remaining[0].source_type == LightSourceType::StealthDarknessVoid);
    CHECK(remaining[1].source_type == LightSourceType::TiberiumEmissive);
}

// ----------------------------------------------------------------------------
// 3. SHP Palette & GPU Texture Atlas Verification
// ----------------------------------------------------------------------------
void TestShpPaletteGpu() {
    std::printf("[TEST] 3. SHP Palette, House Remap & Reversed-Z Quad Batcher...\n");

    ShpPaletteGpu shp;

    // Palette loading check
    std::vector<uint8_t> short_pal(500, 0);
    CHECK(!shp.LoadMasterPalette(short_pal));

    // Construct synthetic 768-byte 6-bit palette
    std::vector<uint8_t> master_pal(768, 0);
    // Index 0: 0, 0, 0 (Transparent)
    // Index 1: 63, 63, 63 (Full white)
    master_pal[1 * 3 + 0] = 63;
    master_pal[1 * 3 + 1] = 63;
    master_pal[1 * 3 + 2] = 63;
    // Index 16 (GDI Yellow gold base): 63, 50, 0
    master_pal[16 * 3 + 0] = 63;
    master_pal[16 * 3 + 1] = 50;
    master_pal[16 * 3 + 2] = 0;
    // Index 32 (Nod Red base): 63, 0, 0
    master_pal[32 * 3 + 0] = 63;
    master_pal[32 * 3 + 1] = 0;
    master_pal[32 * 3 + 2] = 0;
    // Index 24 (GDI midtone): 40, 30, 0
    master_pal[24 * 3 + 0] = 40;
    master_pal[24 * 3 + 1] = 30;
    master_pal[24 * 3 + 2] = 0;

    CHECK(shp.LoadMasterPalette(master_pal));
    shp.InitializeHouseRemapTable();

    // Index 0 must resolve to transparent (Alpha = 0)
    const auto c0 = shp.ResolveColor(0, 0);
    CHECK(c0[0] == 0 && c0[1] == 0 && c0[2] == 0 && c0[3] == 0);

    // Index 1 must resolve to 255, 255, 255, 255 (exact 6-bit replication: 63 -> 255)
    const auto c1 = shp.ResolveColor(1, 0);
    CHECK(c1[0] == 255 && c1[1] == 255 && c1[2] == 255 && c1[3] == 255);

    // House Remap Resolution:
    // Palette index 16 for House 0 (GDI) -> base palette index 16
    const auto c_gdi = shp.ResolveColor(16, 0);
    CHECK(c_gdi[0] == 255); // (63 << 2) | (63 >> 4) = 255
    CHECK(c_gdi[3] == 255);

    // Palette index 16 for House 1 (Nod) -> remapped to base palette index 32 (Red)
    const auto c_nod = shp.ResolveColor(16, 1);
    CHECK(c_nod[0] == 255); // Red 63 -> 255
    CHECK(c_nod[1] == 0);   // Green 0
    CHECK(c_nod[2] == 0);   // Blue 0
    CHECK(c_nod[3] == 255);

    // Non-remap index (e.g. index 1) is identical regardless of house
    const auto c1_nod = shp.ResolveColor(1, 1);
    CHECK(c1 == c1_nod);

    // Sprite Quad Batching with Reversed-Z depth
    CHECK(shp.GetBatchedQuadCount() == 0);
    CHECK(shp.GetBatchedVertices().empty());

    shp.PushSpriteQuad(
        100.0f, 150.0f, 48.0f, 24.0f, // 48x24 TS tile dimensions
        0.0f, 0.0f, 1.0f, 1.0f,
        0, // House 0
        0.875f // Reversed-Z depth
    );

    CHECK(shp.GetBatchedQuadCount() == 1);
    const auto verts = shp.GetBatchedVertices();
    CHECK(verts.size() == 6); // 2 triangles = 6 vertices

    // Verify positions & reversed-Z depth
    CHECK_NEAR(verts[0].pos[0], 100.0f, 0.001f);
    CHECK_NEAR(verts[0].pos[1], 150.0f, 0.001f);
    CHECK_NEAR(verts[0].reversed_z, 0.875f, 0.001f);
    CHECK_NEAR(verts[1].pos[0], 148.0f, 0.001f);
    CHECK_NEAR(verts[2].pos[1], 174.0f, 0.001f);

    // Batch a second quad
    shp.PushSpriteQuad(
        200.0f, 250.0f, 48.0f, 24.0f,
        0.0f, 0.0f, 1.0f, 1.0f,
        1, // House 1
        0.500f
    );
    CHECK(shp.GetBatchedQuadCount() == 2);
    CHECK(shp.GetBatchedVertices().size() == 12);

    shp.ClearBatch();
    CHECK(shp.GetBatchedQuadCount() == 0);
    CHECK(shp.GetBatchedVertices().empty());
}

// ----------------------------------------------------------------------------
// 4. Render Interpolator Ring Buffer Verification
// ----------------------------------------------------------------------------
void TestRenderInterpolator() {
    std::printf("[TEST] 4. Render Interpolator Ring Buffer & Shortest-Arc Lerp...\n");

    RenderInterpolator interp;
    CHECK(interp.GetTrackedEntityCount() == 0);

    // Register unit snapshot at Tick 0
    opents::gfx::EntitySimSnapshot snap0{};
    snap0.world_leptons.x = 256;
    snap0.world_leptons.y = 512;
    snap0.world_leptons.z = 104;
    snap0.body_facing_256 = 0;       // Facing North (0 / 256)
    snap0.turret_facing_256 = 16;
    snap0.slope_pitch_256 = 0;
    snap0.slope_roll_256 = 0;
    snap0.shp_frame_index = 3;

    interp.PushEntitySnapshot(1001, snap0);
    CHECK(interp.GetTrackedEntityCount() == 1);

    // At frame 0 before tick advance: prev == curr
    auto t0 = interp.EvaluateEntity(1001, 0.5f, false);
    CHECK_NEAR(t0.world_x_leptons, 256.0f, 0.001f);
    CHECK_NEAR(t0.world_y_leptons, 512.0f, 0.001f);
    CHECK_NEAR(t0.world_z_leptons, 104.0f, 0.001f);
    CHECK(t0.shp_discrete_frame == 3);

    // Advance simulation tick: Tick 0 becomes previous, Tick 1 incoming
    interp.OnSimulationTickStart();

    opents::gfx::EntitySimSnapshot snap1 = snap0;
    snap1.world_leptons.x = 512;
    snap1.world_leptons.y = 768;
    snap1.world_leptons.z = 208;
    snap1.body_facing_256 = 64;      // Rotated 90 deg (64 / 256)
    snap1.turret_facing_256 = 80;
    snap1.shp_frame_index = 4;
    interp.PushEntitySnapshot(1001, snap1);

    // Evaluate interpolated frame at alpha = 0.5f (e.g. 120 FPS between 15 FPS ticks)
    auto t_mid = interp.EvaluateEntity(1001, 0.5f, false);
    CHECK_NEAR(t_mid.world_x_leptons, 384.0f, 0.001f); // 256 + 128
    CHECK_NEAR(t_mid.world_y_leptons, 640.0f, 0.001f); // 512 + 128
    CHECK_NEAR(t_mid.world_z_leptons, 156.0f, 0.001f); // 104 + 52
    // 32 / 256 * 2pi = pi / 4 = 0.785398 rad
    CHECK_NEAR(t_mid.body_yaw_radians, 32.0f * (kTwoPi / 256.0f), 0.001f);
    // SHP animation frame stays phase-locked to tick to prevent moonwalking
    CHECK(t_mid.shp_discrete_frame == 4);

    // Shortest-Arc Lerp across 0/256 boundary (e.g. angle 250 -> 10)
    interp.OnSimulationTickStart();
    opents::gfx::EntitySimSnapshot snap2 = snap1;
    snap2.body_facing_256 = 250;
    interp.PushEntitySnapshot(1001, snap2);

    interp.OnSimulationTickStart();
    opents::gfx::EntitySimSnapshot snap3 = snap2;
    snap3.body_facing_256 = 10; // Delta is +16 through 0, NOT -240
    interp.PushEntitySnapshot(1001, snap3);

    auto t_wrap = interp.EvaluateEntity(1001, 0.5f, false);
    // (250 + 8) = 258 steps. In radians, (258 % 256) * (2pi / 256) = 2 * (2pi / 256)
    const float expected_rad = 2.0f * (kTwoPi / 256.0f);
    const float normalized_rad = std::fmod(t_wrap.body_yaw_radians, kTwoPi);
    CHECK_NEAR(normalized_rad, expected_rad, 0.01f);

    // Teleportation instantaneous snap (Chronoshift / Tunneling)
    interp.OnSimulationTickStart();
    opents::gfx::EntitySimSnapshot snap_teleport = snap3;
    snap_teleport.world_leptons.x = 20000;
    snap_teleport.teleported_this_tick = true;
    interp.PushEntitySnapshot(1001, snap_teleport);

    auto t_tele = interp.EvaluateEntity(1001, 0.25f, false);
    CHECK_NEAR(t_tele.world_x_leptons, 20000.0f, 0.001f); // Snaps to curr without interpolating

    // Classic 1999 Mode (snaps without interpolation)
    interp.OnSimulationTickStart();
    opents::gfx::EntitySimSnapshot snap_move = snap_teleport;
    snap_move.world_leptons.x = 25000;
    snap_move.teleported_this_tick = false;
    interp.PushEntitySnapshot(1001, snap_move);

    auto t_classic = interp.EvaluateEntity(1001, 0.5f, true); // classic_1999_mode = true
    CHECK_NEAR(t_classic.world_x_leptons, 25000.0f, 0.001f); // Snaps immediately

    // Removal
    interp.RemoveEntity(1001);
    CHECK(interp.GetTrackedEntityCount() == 0);
    auto t_empty = interp.EvaluateEntity(1001, 0.5f, false);
    CHECK_NEAR(t_empty.world_x_leptons, 0.0f, 0.001f);
}

// ----------------------------------------------------------------------------
// 5. Tabbed Sidebar HUD & Tactical Beacons Verification
// ----------------------------------------------------------------------------
void TestTabbedSidebarHud() {
    std::printf("[TEST] 5. Tabbed Sidebar HUD & Tactical Beacons...\n");

    TabbedSidebarHud hud;
    CHECK(hud.GetActiveTab() == SidebarTab::Structures);
    CHECK(hud.GetMaxQueueLimit() == 30);

    // Tab switching (Q, W, E, R hotkeys)
    hud.SetActiveTab(SidebarTab::Infantry);
    CHECK(hud.GetActiveTab() == SidebarTab::Infantry);
    hud.SetActiveTab(SidebarTab::Vehicles);
    CHECK(hud.GetActiveTab() == SidebarTab::Vehicles);
    hud.SetActiveTab(SidebarTab::SupportWeapons);
    CHECK(hud.GetActiveTab() == SidebarTab::SupportWeapons);
    hud.SetActiveTab(SidebarTab::Structures);

    // Register Cameos
    CameoItem c_powr{};
    c_powr.item_id = 1;
    c_powr.tab = SidebarTab::Structures;
    c_powr.ininame = "GAPOWR";
    c_powr.cost = 300;
    c_powr.build_time_frames = 150;
    hud.RegisterCameo(c_powr);

    CameoItem c_barr{};
    c_barr.item_id = 2;
    c_barr.tab = SidebarTab::Structures;
    c_barr.ininame = "GABARR";
    c_barr.cost = 500;
    c_barr.build_time_frames = 250;
    hud.RegisterCameo(c_barr);

    CameoItem c_e1{};
    c_e1.item_id = 10;
    c_e1.tab = SidebarTab::Infantry;
    c_e1.ininame = "E1";
    c_e1.cost = 100;
    c_e1.build_time_frames = 50;
    hud.RegisterCameo(c_e1);

    CameoItem c_harv{};
    c_harv.item_id = 20;
    c_harv.tab = SidebarTab::Vehicles;
    c_harv.ininame = "HARV";
    c_harv.cost = 1400;
    c_harv.build_time_frames = 700;
    hud.RegisterCameo(c_harv);

    // Tab filtering
    const auto struct_cameos = hud.GetCameosForTab(SidebarTab::Structures);
    CHECK(struct_cameos.size() == 2);
    CHECK(struct_cameos[0].item_id == 1);
    CHECK(struct_cameos[1].item_id == 2);

    const auto inf_cameos = hud.GetCameosForTab(SidebarTab::Infantry);
    CHECK(inf_cameos.size() == 1);
    CHECK(inf_cameos[0].item_id == 10);

    const auto veh_cameos = hud.GetCameosForTab(SidebarTab::Vehicles);
    CHECK(veh_cameos.size() == 1);
    CHECK(veh_cameos[0].item_id == 20);

    const auto supp_cameos = hud.GetCameosForTab(SidebarTab::SupportWeapons);
    CHECK(supp_cameos.empty());

    // 30-Unit Build Queue Management
    CHECK(hud.QueueItem(10)); // Queue 1 E1
    CHECK(hud.GetCameosForTab(SidebarTab::Infantry)[0].queue_count == 1);

    // Queue up to maximum 30 units
    for (int i = 0; i < 29; ++i) {
        CHECK(hud.QueueItem(10));
    }
    CHECK(hud.GetCameosForTab(SidebarTab::Infantry)[0].queue_count == 30);

    // 31st queue attempt must fail
    CHECK(!hud.QueueItem(10));
    CHECK(hud.GetCameosForTab(SidebarTab::Infantry)[0].queue_count == 30);

    // Dequeue item (Right-click)
    CHECK(hud.DequeueItem(10));
    CHECK(hud.GetCameosForTab(SidebarTab::Infantry)[0].queue_count == 29);

    // Cancel Production
    hud.CancelProduction(10);
    CHECK(hud.GetCameosForTab(SidebarTab::Infantry)[0].queue_count == 0);

    // Dequeue at 0 fails
    CHECK(!hud.DequeueItem(10));

    // Tactical Beacons & Auto-Expiration
    CHECK(hud.GetActiveBeacons().empty());
    hud.PlaceBeacon(50, 60, 0, "ATTACK_POINT", 3);
    hud.PlaceBeacon(75, 85, 1, "DEFEND_BASE", 5);
    CHECK(hud.GetActiveBeacons().size() == 2);
    CHECK(hud.GetActiveBeacons()[0].label == "ATTACK_POINT");
    CHECK(hud.GetActiveBeacons()[1].label == "DEFEND_BASE");

    // Advance 3 frames: Beacon 1 should expire
    hud.UpdateBeacons();
    hud.UpdateBeacons();
    hud.UpdateBeacons();
    CHECK(hud.GetActiveBeacons().size() == 1);
    CHECK(hud.GetActiveBeacons()[0].label == "DEFEND_BASE");
    CHECK(hud.GetActiveBeacons()[0].remaining_duration_frames == 2);

    // Advance 2 frames: Beacon 2 should expire
    hud.UpdateBeacons();
    hud.UpdateBeacons();
    CHECK(hud.GetActiveBeacons().empty());
}

// ----------------------------------------------------------------------------
// Main Entry Point
// ----------------------------------------------------------------------------
int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);

    std::printf("============================================================\n");
    std::printf("OpenTS Modernization: Graphics Subsystems & FrameGraph Suite\n");
    std::printf("============================================================\n");

    TestRhiFrameGraph();
    TestClusteredLightingBridge();
    TestShpPaletteGpu();
    TestRenderInterpolator();
    TestTabbedSidebarHud();

    std::printf("============================================================\n");
    std::printf("Results: %d Passed, %d Failed\n", g_PassedChecks, g_FailedChecks);
    std::printf("============================================================\n");

    if (g_FailedChecks > 0) {
        std::fprintf(stderr, "TEST SUITE FAILED!\n");
        return EXIT_FAILURE;
    }

    std::printf("ALL GRAPHICS SUBSYSTEM TESTS PASSED (100%%).\n");
    return EXIT_SUCCESS;
}
