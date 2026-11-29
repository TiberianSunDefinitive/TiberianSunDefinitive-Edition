// ============================================================================
// Open Tiberian Sun (OpenTS) - Modernized Voxel (.VXL/.HVA) & Isometric Terrain
// (.TMP / ZDATA.MP) GPU Pipeline & Deterministic Simulation Bridge (C++20)
// ============================================================================
// Architectural References & Specifications:
// - OpenTS C++20 Engine: https://github.com/OpenTS-Developers/OpenTS
// - TS++ (TSpp) Binary Headers: https://github.com/Vinifera-Developers/TSpp
// - Vinifera Engine Extension: https://github.com/Vinifera-Developers/Vinifera
// - SDL3 GPU RHI API: https://github.com/libsdl-org/SDL/blob/main/include/SDL3/SDL_gpu.h
// - SDL_shadercross Compiler: https://github.com/libsdl-org/SDL_shadercross
// - Westwood .VXL Format Spec: https://docs.rs/cnc-formats/latest/cnc_formats/vxl/index.html
// - Westwood .TMP Format Spec: https://modenc.renegadeprojects.com/TMPTiles
// - Westwood .VPL Lookup Spec: https://modenc.renegadeprojects.com/VPL
// - Voxel Normals (TS mode 2 = 36, RA2 mode 4 = 245; see OpenTS code/voxlib.cpp)
// - Voxel Turret/Barrel Positioning: https://modenc.renegadeprojects.com/Voxel_Turret_and_Barrel_Positioning
// - Clustered Deferred Shading (Olsson et al.): https://www.cse.chalmers.se/~uffe/clustered_shading_preprint.pdf
// ============================================================================

#pragma once

#include <cstdint>
#include <cstddef>
#include <array>
#include <vector>
#include <span>
#include <string_view>
#include <cmath>
#include <algorithm>

namespace opents::gfx {

// ----------------------------------------------------------------------------
// 1. Canonical Isometric & Lepton World Constants
//    Ref: https://modenc.renegadeprojects.com/Lepton
//    Ref: https://modenc.renegadeprojects.com/DamageAirConsiderBridges
// ----------------------------------------------------------------------------
struct IsoConstants {
    static constexpr int32_t kLeptonsPerCell      = 256;
    static constexpr int32_t kLeptonsPerHalfCell  = 128;
    static constexpr int32_t kLeptonsPerLevel     = 104; // 4 levels = 416 leptons (High Bridge)
    static constexpr int32_t kBridgeHeightLeptons = 416;
    static constexpr int32_t kSubterraneanZLepton = -256;

    // Tiberian Sun 2:1 dimetric cell diamond = 48x24 pixels (RA2 = 60x30 pixels)
    // Ref: https://modenc.renegadeprojects.com/TMP_creation_tutorial
    static constexpr int32_t kTsTilePixelWidth    = 48;
    static constexpr int32_t kTsTilePixelHeight   = 24;
    static constexpr int32_t kTsLevelPixelHeight  = 12;
    static constexpr size_t  kTsDiamondByteSize   = (kTsTilePixelWidth * kTsTilePixelHeight) / 2; // 576 bytes
};

// Fixed-point integer 3D Lepton coordinate (authoritative simulation space)
// Ref: https://github.com/Vinifera-Developers/TSpp
struct CoordStruct {
    int32_t x{0};
    int32_t y{0};
    int32_t z{0};

    constexpr bool operator==(const CoordStruct&) const noexcept = default;
};

struct CellStruct {
    int16_t x{0};
    int16_t y{0};

    constexpr bool operator==(const CellStruct&) const noexcept = default;
};

// ----------------------------------------------------------------------------
// 2. Binary Asset Formats: .VXL, .HVA, .VPL, .PAL, and .TMP
//    Ref: https://docs.rs/cnc-formats/latest/cnc_formats/vxl/index.html
//    Ref: https://ppmforums.com/topic-40195/reading-and-parsing-through-vxl-files/
// ----------------------------------------------------------------------------
#pragma pack(push, 1)

struct VgaColor6Bit {
    uint8_t r; // 0..63 VGA DAC range
    uint8_t g;
    uint8_t b;

    // Exact bit-replication to 8-bit sRGB (maps 63 -> 255 without darkening to 252)
    // Ref: https://retrocomputing.stackexchange.com/questions/27400/what-is-the-most-accurate-way-to-map-6-bit-vga-palette-to-8-bit
    [[nodiscard]] constexpr std::array<uint8_t, 4> ToRgba8(uint8_t palette_index) const noexcept {
        if (palette_index == 0u) {
            return {0u, 0u, 0u, 0u}; // Index 0 is universally transparent
        }
        const uint8_t r8 = static_cast<uint8_t>((r << 2u) | (r >> 4u));
        const uint8_t g8 = static_cast<uint8_t>((g << 2u) | (g >> 4u));
        const uint8_t b8 = static_cast<uint8_t>((b << 2u) | (b >> 4u));
        return {r8, g8, b8, 255u};
    }
};

struct VxlFileHeader {
    char          file_type[16];     // "Voxel Animation\0"
    uint32_t      palette_count;     // Always 1
    uint32_t      limb_count;        // Number of articulated sections (N)
    uint32_t      tailer_count;      // Matches limb_count (N)
    uint32_t      body_size;         // Total byte size of span-encoded body region
    uint8_t       remap_start;       // Default 16 (House color remap start index)
    uint8_t       remap_end;         // Default 31 (House color remap end index)
    VgaColor6Bit  embedded_pal[256]; // 768-byte embedded palette (overridden by unit*.pal)
};
static_assert(sizeof(VxlFileHeader) == 802, "VxlFileHeader must be exactly 802 bytes");

struct VxlLimbHeader {
    char     limb_name[16]; // ASCIIZ section name (e.g. "BODY", "TURRET", "BARREL")
    uint32_t limb_index;    // Section index (0..N-1)
    uint32_t unknown_1;     // Always 1
    uint32_t unknown_2;     // 0 or 2
};
static_assert(sizeof(VxlLimbHeader) == 28, "VxlLimbHeader must be exactly 28 bytes");

enum class VxlNormalsMode : uint8_t {
    Legacy1       = 1,
    TiberianSun   = 2, // 36-entry table (VoxelNormals2 in OpenTS code/voxlib.cpp)
    Legacy3       = 3,
    RedAlert2     = 4  // 245-entry table (VoxelNormals4 in OpenTS code/voxlib.cpp)
};

struct VxlLimbTailer {
    uint32_t       span_start_offset; // Offset into body_data for int32_t[xsize * ysize] start table
    uint32_t       span_end_offset;   // Offset into body_data for int32_t[xsize * ysize] end table
    uint32_t       span_data_offset;  // Offset into body_data for packed Z-column spans
    float          scale;             // Base scale factor (typically 0.0833333f = 1/12)
    float          base_matrix[3][4]; // Row-major 3x4 rest-pose transformation matrix
    float          min_bounds[3];     // Container box Min (MinX, MinY, MinZ)
    float          max_bounds[3];     // Container box Max (MaxX, MaxY, MaxZ)
    uint8_t        xsize;             // Grid dimension X
    uint8_t        ysize;             // Grid dimension Y
    uint8_t        zsize;             // Grid dimension Z
    VxlNormalsMode normals_mode;      // 2 = TS (36 normals), 4 = RA2 (245 normals)
};
static_assert(sizeof(VxlLimbTailer) == 92, "VxlLimbTailer must be exactly 92 bytes");

// .HVA (Hierarchical Voxel Animation) File Structures
// Ref: https://ppmforums.com/topic-39261/hva-position-is-not-used/
struct HvaFileHeader {
    char     file_name[16];
    uint32_t num_frames;
    uint32_t num_sections;
};
static_assert(sizeof(HvaFileHeader) == 24, "HvaFileHeader must be 24 bytes");

struct HvaMatrix3x4 {
    float m[3][4]; // Row-major 3x4 affine transform per section per frame

    // Phobos/TS rule: if all 3 main diagonal elements are 0.0f, skip drawing section
    // Ref: https://phobos.readthedocs.io/en/latest/Fixed-or-Improved-Logics.html
    [[nodiscard]] constexpr bool IsZeroScaled() const noexcept {
        return (m[0][0] == 0.0f) && (m[1][1] == 0.0f) && (m[2][2] == 0.0f);
    }
};
static_assert(sizeof(HvaMatrix3x4) == 48, "HvaMatrix3x4 must be 48 bytes");

// voxels.vpl (Voxel Palette Lookup Table)
// Ref: https://modenc.renegadeprojects.com/VPL
struct VplFile {
    uint32_t     remap_start;
    uint32_t     remap_end;
    uint32_t     section_count;      // 32 sections
    uint32_t     unknown;
    VgaColor6Bit unused_palette[256];
    uint8_t      lut_sections[32][256]; // Blinn-Phong shaded palette indices
};
static_assert(sizeof(VplFile) == 8976, "VplFile must be 8976 bytes");

// .TMP (.tem / .sno) Isometric Terrain Sub-Tile Header
// Ref: https://modenc.renegadeprojects.com/TMPTiles
// Ref: https://ppmforums.com/topic-41873/tmp-file-format-has-damaged-art/
struct TmpFileHeader {
    int32_t tiles_x;     // Template grid width in cells
    int32_t tiles_y;     // Template grid height in cells
    int32_t tile_width;  // 48 in Tiberian Sun, 60 in Red Alert 2
    int32_t tile_height; // 24 in Tiberian Sun, 30 in Red Alert 2
};

enum TmpSubTileFlags : uint32_t {
    kTmpHasExtraData   = 0x01u,
    kTmpHasZData       = 0x02u,
    kTmpHasDamagedData = 0x04u
};

struct TmpSubTileHeader {
    int32_t  x_projected;
    int32_t  y_projected;
    int32_t  extra_data_offset;
    int32_t  z_data_offset;
    int32_t  extra_z_data_offset;
    int32_t  extra_x;
    int32_t  extra_y;
    uint32_t extra_width;
    uint32_t extra_height;
    uint32_t flags;             // Bitmask of TmpSubTileFlags
    uint8_t  height;            // Internal elevation step within template
    uint8_t  terrain_type;      // LandType passability enum
    uint8_t  ramp_type;         // Slope orientation index (0 = flat, 1..20 = slopes)
    uint8_t  radar_red_left;
    uint8_t  radar_green_left;
    uint8_t  radar_blue_left;
    uint8_t  radar_red_right;
    uint8_t  radar_green_right;
    uint8_t  radar_blue_right;
    uint8_t  padding[3];
};
static_assert(sizeof(TmpSubTileHeader) == 52, "TmpSubTileHeader must be 52 bytes");

// Compact 8-Byte GPU Voxel Instance Layout (for Instanced Face/Cube Pipeline)
struct GpuVoxelInstance {
    uint8_t x;
    uint8_t y;
    uint8_t z;
    uint8_t color_index;       // 1..255 index into active unit*.pal
    uint8_t normal_index;      // 0..244 (TS) or 0..241 (RA2)
    uint8_t visible_face_mask; // 6-bit mask (+X, -X, +Y, -Y, +Z, -Z) to cull interior faces
    uint8_t ambient_occlusion; // Baked 3x3x3 neighborhood AO (0..255)
    uint8_t material_flags;    // Bit 0: House Remap (16..31), Bit 1: Self-Illum (240..254)
};
static_assert(sizeof(GpuVoxelInstance) == 8, "GpuVoxelInstance must be 8 bytes");

#pragma pack(pop)

// ----------------------------------------------------------------------------
// 3. Decoupled Simulation-to-Render Interpolation Ring Buffer
//    Guarantees zero gameplay denaturation while rendering at 60-240+ FPS.
//    Ref: https://github.com/OpenRA/OpenRA/blob/bleed/OpenRA.Game/Graphics/WorldRenderer.cs
// ----------------------------------------------------------------------------
struct EntitySimSnapshot {
    CoordStruct world_leptons{};        // Authoritative integer position (256 leptons/cell)
    uint16_t    body_facing_256{0};     // Quantized 256-step binary angle (or 1024 WAngle)
    uint16_t    turret_facing_256{0};   // Quantized turret angle
    int16_t     slope_pitch_256{0};     // Cell ramp pitch from SlopeIndex
    int16_t     slope_roll_256{0};      // Cell ramp roll from SlopeIndex
    int16_t     barrel_recoil_leptons{0};
    uint16_t    hva_frame_index{0};     // Discrete .HVA skeletal frame stepped by simulation
    uint16_t    shp_frame_index{0};     // Discrete .SHP sprite frame (locked to tick to prevent moonwalking)
    uint8_t     house_color_id{0};      // Index into House Remap LUT
    uint8_t     cloak_stage{0};         // 0 = uncloaked, 1..N = shimmering
    bool        teleported_this_tick{false}; // Forces alpha = 1.0 on Chronoshift/Tunnel/Spawn
    bool        is_subterranean{false};
};

struct InterpolatedRenderTransform {
    float world_x_leptons{0.0f};
    float world_y_leptons{0.0f};
    float world_z_leptons{0.0f};
    float body_yaw_radians{0.0f};
    float turret_yaw_radians{0.0f};
    float pitch_radians{0.0f};
    float roll_radians{0.0f};
    float hva_subframe_alpha{0.0f};
    uint16_t shp_discrete_frame{0}; // Never interpolated for 8-facing infantry walk cycles
};

[[nodiscard]] inline float LerpAngle256ToRadians(uint16_t prev_angle, uint16_t curr_angle, float alpha) noexcept {
    constexpr float kByteToRad = 2.0f * 3.14159265358979323846f / 256.0f;
    int32_t diff = (static_cast<int32_t>(curr_angle) - static_cast<int32_t>(prev_angle)) & 0xFF;
    if (diff > 128) {
        diff -= 256; // Shortest arc wrap-around
    }
    const float interp = static_cast<float>(prev_angle) + static_cast<float>(diff) * alpha;
    return interp * kByteToRad;
}

[[nodiscard]] inline InterpolatedRenderTransform EvaluateRenderState(
    const EntitySimSnapshot& prev_state,
    const EntitySimSnapshot& curr_state,
    float frame_alpha,
    bool classic_1999_mode) noexcept
{
    // Snap immediately if unit teleported, exited factory/tunnel, or classic mode is active
    const float a = (curr_state.teleported_this_tick || classic_1999_mode)
                        ? 1.0f
                        : std::clamp(frame_alpha, 0.0f, 1.0f);

    InterpolatedRenderTransform out{};
    out.world_x_leptons = static_cast<float>(prev_state.world_leptons.x) +
                          static_cast<float>(curr_state.world_leptons.x - prev_state.world_leptons.x) * a;
    out.world_y_leptons = static_cast<float>(prev_state.world_leptons.y) +
                          static_cast<float>(curr_state.world_leptons.y - prev_state.world_leptons.y) * a;
    out.world_z_leptons = static_cast<float>(prev_state.world_leptons.z) +
                          static_cast<float>(curr_state.world_leptons.z - prev_state.world_leptons.z) * a;

    out.body_yaw_radians   = LerpAngle256ToRadians(prev_state.body_facing_256, curr_state.body_facing_256, a);
    out.turret_yaw_radians = LerpAngle256ToRadians(prev_state.turret_facing_256, curr_state.turret_facing_256, a);
    out.pitch_radians      = LerpAngle256ToRadians(
        static_cast<uint16_t>(prev_state.slope_pitch_256),
        static_cast<uint16_t>(curr_state.slope_pitch_256), a);
    out.roll_radians       = LerpAngle256ToRadians(
        static_cast<uint16_t>(prev_state.slope_roll_256),
        static_cast<uint16_t>(curr_state.slope_roll_256), a);

    out.hva_subframe_alpha = a;
    // Keep SHP infantry/building frames phase-locked to authoritative simulation ticks
    out.shp_discrete_frame = curr_state.shp_frame_index;
    return out;
}

// ----------------------------------------------------------------------------
// 4. Limb Matrix Assembly (.VXL Tailer Bounds + .HVA Frame Transform)
//    Preserves exact Westwood voxel silhouettes, bounds shrinkage, and FLH offsets.
//    Ref: https://modenc.renegadeprojects.com/Voxel_Bounds
//    Ref: https://modenc.renegadeprojects.com/Voxel_Turret_and_Barrel_Positioning
// ----------------------------------------------------------------------------
struct Mat4x4 {
    float m[4][4]{
        {1.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, 1.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 1.0f, 0.0f},
        {0.0f, 0.0f, 0.0f, 1.0f}
    };
};

[[nodiscard]] inline Mat4x4 BuildVxlLimbLocalMatrix(
    const VxlLimbTailer& tailer,
    const HvaMatrix3x4& hva_frame) noexcept
{
    Mat4x4 result{};
    if (hva_frame.IsZeroScaled()) {
        result.m[0][0] = result.m[1][1] = result.m[2][2] = result.m[3][3] = 0.0f;
        return result;
    }

    // Per-axis bounds shrinkage: fits (xsize, ysize, zsize) inside (MaxBounds - MinBounds)
    const float sx = (tailer.max_bounds[0] - tailer.min_bounds[0]) / static_cast<float>(std::max<uint8_t>(tailer.xsize, 1u));
    const float sy = (tailer.max_bounds[1] - tailer.min_bounds[1]) / static_cast<float>(std::max<uint8_t>(tailer.ysize, 1u));
    const float sz = (tailer.max_bounds[2] - tailer.min_bounds[2]) / static_cast<float>(std::max<uint8_t>(tailer.zsize, 1u));

    for (int r = 0; r < 3; ++r) {
        result.m[r][0] = hva_frame.m[r][0] * sx;
        result.m[r][1] = hva_frame.m[r][1] * sy;
        result.m[r][2] = hva_frame.m[r][2] * sz;
        // Translation column scaled by tailer.scale + MinBounds offset
        result.m[r][3] = hva_frame.m[r][3] * tailer.scale + tailer.min_bounds[r];
    }
    result.m[3][0] = 0.0f;
    result.m[3][1] = 0.0f;
    result.m[3][2] = 0.0f;
    result.m[3][3] = 1.0f;
    return result;
}

// ----------------------------------------------------------------------------
// 5. DirtyCellQueue: Deterministic Synchronization Between CellClass & GPU Mesh
//    Ensures craters, bridges, ice sheets, veins, and Firestorm walls stay 1:1.
//    Ref: https://modenc.renegadeprojects.com/CraterLevel
//    Ref: https://modenc.renegadeprojects.com/IceCrackingWeight
// ----------------------------------------------------------------------------
enum class CellMutationReason : uint8_t {
    MeteorCraterDepression = 0, // CraterLevel 1..4 vertex depression
    CliffFaceCollapse      = 1, // CollapseChance warhead cliff destruction
    HighBridgeSpanToggle   = 2, // Bridge destruction or CABHUT Engineer repair
    IceSheetStateChange    = 3, // Intact <-> Cracked <-> Broken Water transition
    VeinholeGrowthOrShrink = 4, // VeinholeGrowthRate / VeinholeShrinkRate step
    TiberiumStageUpdate    = 5, // Riparius/Vinifera/Cruentus/Aboreus growth/harvest
    FirestormBarrierToggle = 6  // GAFSDF active plasma wall state change
};

struct DirtyCellEvent {
    CellStruct         cell{};
    CellMutationReason reason{CellMutationReason::TiberiumStageUpdate};
    uint8_t            new_height_level{0};
    uint8_t            new_slope_index{0};
    uint8_t            new_land_type{0};
};

class DeterministicTerrainSyncQueue {
public:
    void PushCellMutation(DirtyCellEvent ev) {
        dirty_events_.push_back(ev);
    }

    [[nodiscard]] std::span<const DirtyCellEvent> ConsumeTickMutations() noexcept {
        return dirty_events_;
    }

    void ClearAfterGpuUpload() noexcept {
        dirty_events_.clear();
    }

private:
    std::vector<DirtyCellEvent> dirty_events_;
};

// ----------------------------------------------------------------------------
// 6. Dual-Mode Render Proxy & 8-Pass SDL_GPU / bgfx Frame Graph Specification
//    Supports instant Spacebar toggle between Classic 1999 and Modernized HD PBR.
//    Ref: https://wiki.libsdl.org/SDL3/CategoryGPU
// ----------------------------------------------------------------------------
enum class RenderVisualMode : uint8_t {
    Classic1999Indexed = 0, // R8_UINT palette + voxels.vpl 32-slice LUT + ZDATA.MP
    ModernizedHdPbr    = 1  // BC7/BC5 PBR + DDA/Instanced Voxels + 2.5D Clustered HDR Lights
};

struct DualModeAssetProxy {
    uint32_t asset_crc32_id{0};        // Westwood TS signed CRC32 hash
    uint32_t classic_atlas_handle{0};  // Resident R8_UINT / R8G8_UINT descriptor index
    uint32_t modern_pbr_handle{0};     // Streamed BC7 Albedo + BC5 Normal + ORM descriptor
    uint32_t vxl_instance_ssbo{0};     // 8-byte GpuVoxelInstance buffer
    uint32_t vxl_3d_volume_tex{0};     // R8G8_UINT 3D texture for OBB Backface DDA Ray-March
};

struct ClusteredPointLightGpu {
    float    world_leptons[3]; // (X_w, Y_w, Z_w) in leptons
    float    radius_leptons;   // LightVisibility radius
    float    color_rgb[3];     // Linear RGB (supports negative LightIntensity for Stealth/Darkness)
    float    intensity;        // Positive brightens, negative absorbs ambient light
};
static_assert(sizeof(ClusteredPointLightGpu) == 32, "ClusteredPointLightGpu must be 32 bytes");

} // namespace opents::gfx
