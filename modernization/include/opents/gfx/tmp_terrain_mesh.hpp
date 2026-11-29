// ============================================================================
// OpenTS Modernization - Isometric Terrain Mesh & .TMP Tile Decoder
// ============================================================================
#pragma once

#include "opents/gfx/opents_voxel_terrain_pipeline.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace opents::gfx {

// Westwood Lepton dimension aliases
constexpr int32_t CELL_LEPTON_W = IsoConstants::kLeptonsPerCell;     // 256
constexpr int32_t CELL_LEPTON_H = IsoConstants::kLeptonsPerCell;     // 256
constexpr int32_t LEVEL_LEPTON_H = IsoConstants::kLeptonsPerLevel;   // 104

// ----------------------------------------------------------------------------
// Westwood Ramp Geometry Constants (Matching OpenTS code/ramp.hh & cell.cpp)
// ----------------------------------------------------------------------------
constexpr size_t kRampCount = 21; // 0 = RAMP_NONE, 1..20 are ramps

struct RampControlParam {
    float x_change;
    float y_change;
    float base;
    float max_h;
    float extra;
};

// Returns ramp control parameters for ramp 1..20 (ramp 0 has no elevation change)
[[nodiscard]] inline RampControlParam GetRampControl(uint8_t ramp) noexcept {
    constexpr float kLevelHeight = static_cast<float>(LEVEL_LEPTON_H); // 104.0f

    // Matches OpenTS _ramp_control in code/cell.cpp
    static constexpr RampControlParam kRampTable[20] = {
        {  1.0f,  0.0f,  0.0f,                         kLevelHeight,         0.0f },                // 1  RAMP_WEST
        {  0.0f,  1.0f,  0.0f,                         kLevelHeight,         0.0f },                // 2  RAMP_NORTH
        { -1.0f,  0.0f,  kLevelHeight,                 kLevelHeight,         0.0f },                // 3  RAMP_EAST
        {  0.0f, -1.0f,  kLevelHeight,                 kLevelHeight,         0.0f },                // 4  RAMP_SOUTH
        {  1.0f,  1.0f, -kLevelHeight,                 kLevelHeight,         0.0f },                // 5  RAMP_CORNER_NW
        { -1.0f,  1.0f,  0.0f,                         kLevelHeight,         0.0f },                // 6  RAMP_CORNER_NE
        { -1.0f, -1.0f,  kLevelHeight,                 kLevelHeight,         0.0f },                // 7  RAMP_CORNER_SE
        {  1.0f, -1.0f,  0.0f,                         kLevelHeight,         0.0f },                // 8  RAMP_CORNER_SW
        {  1.0f,  1.0f,  0.0f,                         kLevelHeight,         0.0f },                // 9  RAMP_MID_NW
        { -1.0f,  1.0f,  kLevelHeight,                 kLevelHeight,         0.0f },                // 10 RAMP_MID_NE
        { -1.0f, -1.0f,  kLevelHeight + kLevelHeight,  kLevelHeight,         0.0f },                // 11 RAMP_MID_SE
        {  1.0f, -1.0f,  kLevelHeight,                 kLevelHeight,         0.0f },                // 12 RAMP_MID_SW
        {  1.0f,  1.0f,  0.0f,                         kLevelHeight * 2.0f,  0.0f },                // 13 RAMP_STEEP_NW
        { -1.0f,  1.0f,  kLevelHeight,                 kLevelHeight * 2.0f,  0.0f },                // 14 RAMP_STEEP_NE
        { -1.0f, -1.0f,  kLevelHeight + kLevelHeight,  kLevelHeight * 2.0f,  0.0f },                // 15 RAMP_STEEP_SE
        {  1.0f, -1.0f,  kLevelHeight,                 kLevelHeight * 2.0f,  0.0f },                // 16 RAMP_STEEP_SW
        {  0.0f,  0.0f,  0.0f,                         kLevelHeight * 0.5f,  kLevelHeight * 0.5f }, // 17 RAMP_DOUBLE_UP_SW_NE
        {  0.0f,  0.0f,  kLevelHeight,                 kLevelHeight * 0.5f, -kLevelHeight * 0.5f },// 18 RAMP_DOUBLE_DOWN_SW_NE
        {  0.0f,  0.0f,  0.0f,                         kLevelHeight * 0.5f,  kLevelHeight * 0.5f }, // 19 RAMP_DOUBLE_UP_NW_SE
        {  0.0f,  0.0f,  kLevelHeight,                 kLevelHeight * 0.5f, -kLevelHeight * 0.5f } // 20 RAMP_DOUBLE_DOWN_NW_SE
    };

    if (ramp >= 1 && ramp <= 20) {
        return kRampTable[ramp - 1];
    }
    return {0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
}

// Computes the continuous ground height in leptons within a cell given its base level and ramp
[[nodiscard]] inline float EvaluateCellGroundHeight(
    uint8_t base_height_level,
    uint8_t ramp,
    float local_x_leptons, // 0..255.99f
    float local_y_leptons  // 0..255.99f
) noexcept {
    const float base_h = static_cast<float>(base_height_level) * static_cast<float>(LEVEL_LEPTON_H);
    if (ramp == 0 || ramp > 20) {
        return base_h;
    }

    const auto ctrl = GetRampControl(ramp);
    constexpr float kLevelSlope = static_cast<float>(LEVEL_LEPTON_H) / static_cast<float>(CELL_LEPTON_W); // 104.0f / 256.0f

    const float px = std::clamp(local_x_leptons, 0.0f, 255.0f);
    const float py = std::clamp(local_y_leptons, 0.0f, 255.0f);

    float ramp_h = (px * ctrl.x_change * kLevelSlope) +
                   (py * ctrl.y_change * kLevelSlope) +
                   ctrl.base + ctrl.extra;

    ramp_h = std::clamp(ramp_h, 0.0f, ctrl.max_h);
    return base_h + ramp_h;
}

// ----------------------------------------------------------------------------
// Decoded .TMP Sub-Tile & Template Structures
// ----------------------------------------------------------------------------
struct DecodedTmpSubTile {
    TmpSubTileHeader     header{};
    std::vector<uint8_t> tile_pixels;    // Subtile diamond pixels (48x24 or packed)
    std::vector<uint8_t> extra_pixels;   // Cliff overhang pixel buffer (extra_width * extra_height)
    std::vector<uint8_t> z_data;         // Subtile depth map
    std::vector<uint8_t> extra_z_data;   // Cliff depth map
};

struct DecodedTmpFile {
    TmpFileHeader header{};
    std::vector<std::optional<DecodedTmpSubTile>> subtiles;

    [[nodiscard]] const DecodedTmpSubTile* GetSubTile(int x, int y) const noexcept {
        if (x < 0 || x >= header.tiles_x || y < 0 || y >= header.tiles_y) return nullptr;
        const size_t idx = static_cast<size_t>(x) + static_cast<size_t>(y) * static_cast<size_t>(header.tiles_x);
        if (idx >= subtiles.size() || !subtiles[idx].has_value()) return nullptr;
        return &(*subtiles[idx]);
    }
};

// Decodes raw .TMP (.tem / .sno) binary stream
[[nodiscard]] std::optional<DecodedTmpFile> DecodeTmp(std::span<const uint8_t> tmp_bytes);

// ----------------------------------------------------------------------------
// GPU Terrain Mesh Structures
// ----------------------------------------------------------------------------
struct TerrainGpuVertex {
    float    position[3];      // World position in leptons (X_w, Y_w, Z_w)
    float    normal[3];        // Shading normal (unit vector)
    float    uv[2];            // Texture coordinate
    uint32_t color_rgba;       // Packed 8888 ambient / radar / lighting tint
    uint32_t material_id;      // Packed: land_type (8), ramp (8), crater_level (8), flags (8)
    float    reversed_z_depth; // Unified reversed-Z depth [1.0 = near, 0.0 = far]
};
static_assert(sizeof(TerrainGpuVertex) == 44, "TerrainGpuVertex must be 44 bytes");

struct TerrainChunkMesh {
    int32_t chunk_x{0};
    int32_t chunk_y{0};
    int32_t chunk_cell_origin_x{0};
    int32_t chunk_cell_origin_y{0};

    std::vector<TerrainGpuVertex> vertices;
    std::vector<uint32_t>         indices;

    float aabb_min[3]{0.0f, 0.0f, 0.0f};
    float aabb_max[3]{0.0f, 0.0f, 0.0f};
    bool  is_dirty{true};
};

// ----------------------------------------------------------------------------
// Terrain Chunk Manager with Deterministic Mutation Synchronization
// ----------------------------------------------------------------------------
class TerrainChunkManager {
public:
    TerrainChunkManager() = default;

    void Initialize(int32_t map_width_cells, int32_t map_height_cells, int32_t chunk_size = 16);

    struct CellData {
        uint8_t  height_level{0};
        uint8_t  ramp_type{0};
        uint8_t  land_type{0};
        uint8_t  crater_level{0};
        uint32_t color_rgba{0xFFFFFFFFu};
    };

    void SetCell(int32_t cell_x, int32_t cell_y, const CellData& data);
    [[nodiscard]] const CellData* GetCell(int32_t cell_x, int32_t cell_y) const noexcept;

    // Consumes tick mutations from DeterministicTerrainSyncQueue and marks affected chunks dirty
    void ProcessMutations(DeterministicTerrainSyncQueue& sync_queue);

    // Rebuilds vertices and indices for dirty chunks
    void RebuildDirtyChunks();

    [[nodiscard]] float SampleHeight(float world_x_leptons, float world_y_leptons) const noexcept;

    [[nodiscard]] const std::vector<TerrainChunkMesh>& GetChunks() const noexcept { return chunks_; }
    [[nodiscard]] size_t GetTotalVertexCount() const noexcept;
    [[nodiscard]] size_t GetTotalIndexCount() const noexcept;
    [[nodiscard]] size_t GetDirtyChunkCount() const noexcept;

    [[nodiscard]] int32_t GetMapWidthCells() const noexcept { return map_width_cells_; }
    [[nodiscard]] int32_t GetMapHeightCells() const noexcept { return map_height_cells_; }
    [[nodiscard]] int32_t GetChunkSize() const noexcept { return chunk_size_; }

private:
    int32_t map_width_cells_{0};
    int32_t map_height_cells_{0};
    int32_t chunk_size_{16};
    int32_t chunks_x_{0};
    int32_t chunks_y_{0};

    std::vector<CellData> cells_;
    std::vector<TerrainChunkMesh> chunks_;

    void MarkChunkDirty(int32_t chunk_x, int32_t chunk_y) noexcept;
    void BuildChunkGeometry(TerrainChunkMesh& chunk);
};

} // namespace opents::gfx
