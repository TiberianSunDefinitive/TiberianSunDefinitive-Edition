// ============================================================================
// OpenTS Phase 0 Verification Harness: Pipeline Header & Binary Layout Tests
// ============================================================================

#include "opents/gfx/opents_voxel_terrain_pipeline.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace {

constexpr float kPi      = 3.14159265358979323846f;
constexpr float kTwoPi   = 2.0f * kPi;
constexpr float kEpsilon = 1.0e-5f;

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
            "[FAIL] %s:%d: %s (actual=%.7f, expected=%.7f, tol=%.7f)\n",
            file,
            line,
            expr,
            static_cast<double>(actual),
            static_cast<double>(expected),
            static_cast<double>(tol));
    }
}

#define CHECK(cond) CheckImpl((cond), #cond, __FILE__, __LINE__)
#define CHECK_NEAR(actual, expected, tol) CheckNearImpl((actual), (expected), (tol), #actual " ~= " #expected, __FILE__, __LINE__)

// ----------------------------------------------------------------------------
// 1. Compile-Time Binary Layout & Constant Verification
// ----------------------------------------------------------------------------
using namespace opents::gfx;

static_assert(sizeof(VgaColor6Bit) == 3, "VgaColor6Bit must be 3 bytes");
static_assert(sizeof(VxlFileHeader) == 802, "VxlFileHeader must be 802 bytes");
static_assert(offsetof(VxlFileHeader, remap_start) == 32, "VxlFileHeader::remap_start offset mismatch");
static_assert(offsetof(VxlFileHeader, remap_end) == 33, "VxlFileHeader::remap_end offset mismatch");
static_assert(offsetof(VxlFileHeader, embedded_pal) == 34, "VxlFileHeader::embedded_pal offset mismatch");

static_assert(sizeof(VxlLimbHeader) == 28, "VxlLimbHeader must be 28 bytes");
static_assert(sizeof(VxlLimbTailer) == 92, "VxlLimbTailer must be 92 bytes");
static_assert(offsetof(VxlLimbTailer, scale) == 12, "VxlLimbTailer::scale offset mismatch");
static_assert(offsetof(VxlLimbTailer, base_matrix) == 16, "VxlLimbTailer::base_matrix offset mismatch");
static_assert(offsetof(VxlLimbTailer, min_bounds) == 64, "VxlLimbTailer::min_bounds offset mismatch");
static_assert(offsetof(VxlLimbTailer, max_bounds) == 76, "VxlLimbTailer::max_bounds offset mismatch");
static_assert(offsetof(VxlLimbTailer, xsize) == 88, "VxlLimbTailer::xsize offset mismatch");
static_assert(offsetof(VxlLimbTailer, normals_mode) == 91, "VxlLimbTailer::normals_mode offset mismatch");

static_assert(sizeof(HvaFileHeader) == 24, "HvaFileHeader must be 24 bytes");
static_assert(sizeof(HvaMatrix3x4) == 48, "HvaMatrix3x4 must be 48 bytes");
static_assert(sizeof(VplFile) == 8976, "VplFile must be 8976 bytes");
static_assert(offsetof(VplFile, lut_sections) == 784, "VplFile::lut_sections offset mismatch");

static_assert(sizeof(TmpFileHeader) == 16, "TmpFileHeader must be 16 bytes");
static_assert(sizeof(TmpSubTileHeader) == 52, "TmpSubTileHeader must be 52 bytes");
static_assert(sizeof(GpuVoxelInstance) == 8, "GpuVoxelInstance must be 8 bytes");
static_assert(sizeof(ClusteredPointLightGpu) == 32, "ClusteredPointLightGpu must be 32 bytes");

static_assert(IsoConstants::kLeptonsPerCell == 256);
static_assert(IsoConstants::kLeptonsPerHalfCell == 128);
static_assert(IsoConstants::kLeptonsPerLevel == 104);
static_assert(IsoConstants::kBridgeHeightLeptons == 416);
static_assert(IsoConstants::kSubterraneanZLepton == -256);
static_assert(IsoConstants::kTsDiamondByteSize == 576);

// Compile-time constexpr verification of VgaColor6Bit::ToRgba8
constexpr VgaColor6Bit kBlack6{0u, 0u, 0u};
constexpr VgaColor6Bit kWhite6{63u, 63u, 63u};
static_assert(kWhite6.ToRgba8(0u) == std::array<uint8_t, 4>{0u, 0u, 0u, 0u});
static_assert(kBlack6.ToRgba8(1u) == std::array<uint8_t, 4>{0u, 0u, 0u, 255u});
static_assert(kWhite6.ToRgba8(1u) == std::array<uint8_t, 4>{255u, 255u, 255u, 255u});

void TestStructSizesRuntime() {
    CHECK(sizeof(VxlFileHeader) == 802u);
    CHECK(sizeof(VxlLimbHeader) == 28u);
    CHECK(sizeof(VxlLimbTailer) == 92u);
    CHECK(sizeof(HvaFileHeader) == 24u);
    CHECK(sizeof(HvaMatrix3x4) == 48u);
    CHECK(sizeof(VplFile) == 8976u);
    CHECK(sizeof(TmpSubTileHeader) == 52u);
    CHECK(sizeof(GpuVoxelInstance) == 8u);
    CHECK(sizeof(ClusteredPointLightGpu) == 32u);
}

void TestVgaColor6BitReplication() {
    // Index 0 is universally transparent regardless of RGB DAC entry
    const VgaColor6Bit nonZeroPal0{63u, 31u, 15u};
    const auto rgbaTransparent = nonZeroPal0.ToRgba8(0u);
    CHECK(rgbaTransparent[0] == 0u);
    CHECK(rgbaTransparent[1] == 0u);
    CHECK(rgbaTransparent[2] == 0u);
    CHECK(rgbaTransparent[3] == 0u);

    // Exact endpoint bit-replication: 0 -> 0 and 63 -> 255 (never 252)
    const VgaColor6Bit zero6{0u, 0u, 0u};
    const auto rgbaBlack = zero6.ToRgba8(1u);
    CHECK(rgbaBlack[0] == 0u && rgbaBlack[1] == 0u && rgbaBlack[2] == 0u && rgbaBlack[3] == 255u);

    const VgaColor6Bit max6{63u, 63u, 63u};
    const auto rgbaWhite = max6.ToRgba8(255u);
    CHECK(rgbaWhite[0] == 255u && rgbaWhite[1] == 255u && rgbaWhite[2] == 255u && rgbaWhite[3] == 255u);

    // Intermediate bit-replication checks: 21 (0b010101) -> 85 (0b01010101), 42 (0b101010) -> 170 (0b10101010)
    const VgaColor6Bit mid6{21u, 42u, 32u};
    const auto rgbaMid = mid6.ToRgba8(16u);
    CHECK(rgbaMid[0] == 85u);
    CHECK(rgbaMid[1] == 170u);
    CHECK(rgbaMid[2] == 130u);
    CHECK(rgbaMid[3] == 255u);

    // Strictly monotonic across full 6-bit DAC range [0..63]
    uint8_t prevVal = 0u;
    for (uint8_t v = 0u; v <= 63u; ++v) {
        const VgaColor6Bit c{v, v, v};
        const auto out = c.ToRgba8(1u);
        if (v > 0u) {
            CHECK(out[0] > prevVal);
        }
        prevVal = out[0];
    }
}

void TestLerpAngle256WrapAround() {
    // Forward wrap across 255 -> 0 boundary: 250 -> 6 (shortest delta = +12 steps)
    const float radForwardMid = LerpAngle256ToRadians(250u, 6u, 0.5f);
    // 250 + 6 = 256 steps == 2 * pi radians (equivalent to angle 0)
    CHECK_NEAR(radForwardMid, kTwoPi, kEpsilon);
    CHECK_NEAR(std::cos(radForwardMid), 1.0f, kEpsilon);
    CHECK_NEAR(std::sin(radForwardMid), 0.0f, kEpsilon);

    // Quarter step across wrap: 250 -> 6 at alpha = 0.25 => 253 steps
    const float radForwardQuarter = LerpAngle256ToRadians(250u, 6u, 0.25f);
    CHECK_NEAR(radForwardQuarter, 253.0f * (kTwoPi / 256.0f), kEpsilon);

    // Backward wrap across 0 -> 255 boundary: 6 -> 250 (shortest delta = -12 steps)
    const float radBackwardMid = LerpAngle256ToRadians(6u, 250u, 0.5f);
    // 6 - 6 = 0 steps == 0.0 radians
    CHECK_NEAR(radBackwardMid, 0.0f, kEpsilon);

    const float radBackwardThreeQuarter = LerpAngle256ToRadians(6u, 250u, 0.75f);
    // 6 - 9 = -3 steps
    CHECK_NEAR(radBackwardThreeQuarter, -3.0f * (kTwoPi / 256.0f), kEpsilon);

    // Standard non-wrapping interpolation: 0 -> 64 (90 deg) at alpha = 0.5 => pi/4
    CHECK_NEAR(LerpAngle256ToRadians(0u, 64u, 0.5f), kPi * 0.25f, kEpsilon);
}

void TestEvaluateRenderStateSnapping() {
    EntitySimSnapshot prev{};
    prev.world_leptons       = CoordStruct{256, 512, 0};
    prev.body_facing_256     = 252u;
    prev.turret_facing_256   = 60u;
    prev.slope_pitch_256     = -4;
    prev.slope_roll_256      = 0;
    prev.hva_frame_index     = 3u;
    prev.shp_frame_index     = 10u;

    EntitySimSnapshot curr{};
    curr.world_leptons       = CoordStruct{512, 1024, 104};
    curr.body_facing_256     = 4u;   // +8 wrap-around
    curr.turret_facing_256   = 68u;  // +8
    curr.slope_pitch_256     = 4;    // +8 across 0
    curr.slope_roll_256      = 8;
    curr.hva_frame_index     = 4u;
    curr.shp_frame_index     = 11u;
    curr.teleported_this_tick = false;

    // 1. Modern smooth interpolation (alpha = 0.25)
    const auto smooth = EvaluateRenderState(prev, curr, 0.25f, false);
    CHECK_NEAR(smooth.world_x_leptons, 320.0f, kEpsilon);
    CHECK_NEAR(smooth.world_y_leptons, 640.0f, kEpsilon);
    CHECK_NEAR(smooth.world_z_leptons, 26.0f, kEpsilon);
    CHECK_NEAR(smooth.body_yaw_radians, 254.0f * (kTwoPi / 256.0f), kEpsilon);
    CHECK_NEAR(smooth.turret_yaw_radians, 62.0f * (kTwoPi / 256.0f), kEpsilon);
    CHECK_NEAR(smooth.hva_subframe_alpha, 0.25f, kEpsilon);
    // SHP infantry/building frames must remain discrete on curr tick (anti-moonwalk guarantee)
    CHECK(smooth.shp_discrete_frame == 11u);

    // 2. Teleport / Chronoshift / Tunnel exit forces immediate snap (alpha -> 1.0)
    EntitySimSnapshot teleportedCurr = curr;
    teleportedCurr.teleported_this_tick = true;
    const auto snappedTeleport = EvaluateRenderState(prev, teleportedCurr, 0.25f, false);
    CHECK_NEAR(snappedTeleport.world_x_leptons, 512.0f, kEpsilon);
    CHECK_NEAR(snappedTeleport.world_y_leptons, 1024.0f, kEpsilon);
    CHECK_NEAR(snappedTeleport.world_z_leptons, 104.0f, kEpsilon);
    CHECK_NEAR(snappedTeleport.hva_subframe_alpha, 1.0f, kEpsilon);
    CHECK(snappedTeleport.shp_discrete_frame == 11u);

    // 3. Classic 1999 visual mode forces immediate snap (alpha -> 1.0)
    const auto snappedClassic = EvaluateRenderState(prev, curr, 0.25f, true);
    CHECK_NEAR(snappedClassic.world_x_leptons, 512.0f, kEpsilon);
    CHECK_NEAR(snappedClassic.world_y_leptons, 1024.0f, kEpsilon);
    CHECK_NEAR(snappedClassic.world_z_leptons, 104.0f, kEpsilon);
    CHECK_NEAR(snappedClassic.hva_subframe_alpha, 1.0f, kEpsilon);

    // 4. Out-of-bounds alpha clamping
    const auto clampedLow  = EvaluateRenderState(prev, curr, -0.5f, false);
    const auto clampedHigh = EvaluateRenderState(prev, curr, 1.75f, false);
    CHECK_NEAR(clampedLow.world_x_leptons, 256.0f, kEpsilon);
    CHECK_NEAR(clampedHigh.world_x_leptons, 512.0f, kEpsilon);
}

void TestBuildVxlLimbLocalMatrix() {
    VxlLimbTailer tailer{};
    tailer.scale         = 1.0f / 12.0f;
    tailer.min_bounds[0] = -8.0f;
    tailer.min_bounds[1] = -4.0f;
    tailer.min_bounds[2] =  0.0f;
    tailer.max_bounds[0] = 24.0f; // span = 32 -> sx = 32 / 16 = 2.0
    tailer.max_bounds[1] = 12.0f; // span = 16 -> sy = 16 / 8  = 2.0
    tailer.max_bounds[2] = 12.0f; // span = 12 -> sz = 12 / 4  = 3.0
    tailer.xsize         = 16u;
    tailer.ysize         = 8u;
    tailer.zsize         = 4u;
    tailer.normals_mode  = VxlNormalsMode::TiberianSun;

    // 1. Zero-scaled HVA section rule (Phobos/TS visibility cull)
    HvaMatrix3x4 zeroHva{};
    zeroHva.m[0][3] = 12.0f;
    CHECK(zeroHva.IsZeroScaled());
    const Mat4x4 culledMat = BuildVxlLimbLocalMatrix(tailer, zeroHva);
    CHECK_NEAR(culledMat.m[0][0], 0.0f, kEpsilon);
    CHECK_NEAR(culledMat.m[1][1], 0.0f, kEpsilon);
    CHECK_NEAR(culledMat.m[2][2], 0.0f, kEpsilon);
    CHECK_NEAR(culledMat.m[3][3], 0.0f, kEpsilon);

    // 2. Active limb with 90-degree Z rotation + HVA translation
    HvaMatrix3x4 activeHva{};
    activeHva.m[0][0] =  0.0f; activeHva.m[0][1] = -1.0f; activeHva.m[0][2] = 0.0f; activeHva.m[0][3] =  24.0f;
    activeHva.m[1][0] =  1.0f; activeHva.m[1][1] =  0.0f; activeHva.m[1][2] = 0.0f; activeHva.m[1][3] = -12.0f;
    activeHva.m[2][0] =  0.0f; activeHva.m[2][1] =  0.0f; activeHva.m[2][2] = 1.0f; activeHva.m[2][3] =  36.0f;
    CHECK(!activeHva.IsZeroScaled());

    const Mat4x4 limbMat = BuildVxlLimbLocalMatrix(tailer, activeHva);
    CHECK_NEAR(limbMat.m[0][0],  0.0f, kEpsilon);
    CHECK_NEAR(limbMat.m[0][1], -2.0f, kEpsilon); // -1.0 * sy(2.0)
    CHECK_NEAR(limbMat.m[0][2],  0.0f, kEpsilon);
    CHECK_NEAR(limbMat.m[0][3], -6.0f, kEpsilon); // 24 * (1/12) + (-8)

    CHECK_NEAR(limbMat.m[1][0],  2.0f, kEpsilon); // 1.0 * sx(2.0)
    CHECK_NEAR(limbMat.m[1][1],  0.0f, kEpsilon);
    CHECK_NEAR(limbMat.m[1][2],  0.0f, kEpsilon);
    CHECK_NEAR(limbMat.m[1][3], -5.0f, kEpsilon); // -12 * (1/12) + (-4)

    CHECK_NEAR(limbMat.m[2][0],  0.0f, kEpsilon);
    CHECK_NEAR(limbMat.m[2][1],  0.0f, kEpsilon);
    CHECK_NEAR(limbMat.m[2][2],  3.0f, kEpsilon); // 1.0 * sz(3.0)
    CHECK_NEAR(limbMat.m[2][3],  3.0f, kEpsilon); // 36 * (1/12) + 0

    CHECK_NEAR(limbMat.m[3][0],  0.0f, kEpsilon);
    CHECK_NEAR(limbMat.m[3][1],  0.0f, kEpsilon);
    CHECK_NEAR(limbMat.m[3][2],  0.0f, kEpsilon);
    CHECK_NEAR(limbMat.m[3][3],  1.0f, kEpsilon);

    // 3. Zero-dimension safety guard (xsize=0 must clamp denominator to 1 without NaN/Inf)
    VxlLimbTailer zeroDimTailer = tailer;
    zeroDimTailer.xsize = 0u;
    zeroDimTailer.ysize = 0u;
    zeroDimTailer.zsize = 0u;
    HvaMatrix3x4 identityHva{};
    identityHva.m[0][0] = 1.0f;
    identityHva.m[1][1] = 1.0f;
    identityHva.m[2][2] = 1.0f;
    const Mat4x4 safeMat = BuildVxlLimbLocalMatrix(zeroDimTailer, identityHva);
    CHECK_NEAR(safeMat.m[0][0], 32.0f, kEpsilon);
    CHECK_NEAR(safeMat.m[1][1], 16.0f, kEpsilon);
    CHECK_NEAR(safeMat.m[2][2], 12.0f, kEpsilon);
}

void TestDeterministicTerrainSyncQueue() {
    DeterministicTerrainSyncQueue queue;
    CHECK(queue.ConsumeTickMutations().empty());

    queue.PushCellMutation(DirtyCellEvent{
        CellStruct{42, 64},
        CellMutationReason::MeteorCraterDepression,
        2u,
        5u,
        1u
    });
    queue.PushCellMutation(DirtyCellEvent{
        CellStruct{100, 101},
        CellMutationReason::HighBridgeSpanToggle,
        4u,
        0u,
        9u
    });
    queue.PushCellMutation(DirtyCellEvent{
        CellStruct{15, 29},
        CellMutationReason::FirestormBarrierToggle,
        1u,
        0u,
        3u
    });

    const auto mutations = queue.ConsumeTickMutations();
    CHECK(mutations.size() == 3u);
    CHECK((mutations[0].cell == CellStruct{42, 64}));
    CHECK(mutations[0].reason == CellMutationReason::MeteorCraterDepression);
    CHECK(mutations[0].new_height_level == 2u);
    CHECK(mutations[0].new_slope_index == 5u);

    CHECK((mutations[1].cell == CellStruct{100, 101}));
    CHECK(mutations[1].reason == CellMutationReason::HighBridgeSpanToggle);
    CHECK(mutations[1].new_height_level == 4u);

    CHECK((mutations[2].cell == CellStruct{15, 29}));
    CHECK(mutations[2].reason == CellMutationReason::FirestormBarrierToggle);
    CHECK(mutations[2].new_land_type == 3u);

    queue.ClearAfterGpuUpload();
    CHECK(queue.ConsumeTickMutations().empty());
}

} // namespace

int main() {
    TestStructSizesRuntime();
    TestVgaColor6BitReplication();
    TestLerpAngle256WrapAround();
    TestEvaluateRenderStateSnapping();
    TestBuildVxlLimbLocalMatrix();
    TestDeterministicTerrainSyncQueue();

    std::printf(
        "[OpenTS Phase 0] Pipeline Compile & Verification Suite: %d passed, %d failed.\n",
        g_PassedChecks,
        g_FailedChecks);

    return (g_FailedChecks == 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}
