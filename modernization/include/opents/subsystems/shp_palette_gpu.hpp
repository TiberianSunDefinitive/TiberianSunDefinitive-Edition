// ============================================================================
// OpenTS Modernization - SHP Palette & GPU Texture Atlas
// File: shp_palette_gpu.hpp
// ============================================================================
#pragma once

#include "opents/gfx/opents_voxel_terrain_pipeline.hpp"

#include <cstdint>
#include <cstddef>
#include <array>
#include <vector>
#include <span>
#include <string_view>
#include <optional>

namespace opents::subsystems {

constexpr size_t kHouseCount = 16;
constexpr size_t kRemapColorCount = 16; // Indices 16..31

struct ShpSpriteQuadVertex {
    float    pos[3];       // Screen or world leptons
    float    uv[2];        // Atlas UV
    uint32_t color_rgba8;  // Remapped tint
    float    reversed_z;   // Depth
};

class ShpPaletteGpu {
public:
    ShpPaletteGpu() = default;

    // Load master 768-byte 6-bit palette
    bool LoadMasterPalette(std::span<const uint8_t> pal_768_bytes);

    // Initialize 16-entry House Color Remap LUTs (16 houses x 16 colors)
    void InitializeHouseRemapTable();

    // Query RGBA8 color for palette index and house remap
    [[nodiscard]] std::array<uint8_t, 4> ResolveColor(uint8_t palette_index, uint8_t house_id) const noexcept;

    // Batching sprite quad
    void PushSpriteQuad(
        float screen_x, float screen_y, float width, float height,
        float uv_min_u, float uv_min_v, float uv_max_u, float uv_max_v,
        uint8_t house_id, float reversed_z);

    void ClearBatch() noexcept { quads_.clear(); }
    [[nodiscard]] std::span<const ShpSpriteQuadVertex> GetBatchedVertices() const noexcept { return quads_; }
    [[nodiscard]] size_t GetBatchedQuadCount() const noexcept { return quads_.size() / 6; }

private:
    std::array<std::array<uint8_t, 4>, 256> base_palette_rgba_{};
    // [house_id (0..15)][remap_slot (0..15)] -> palette_index
    std::array<std::array<uint8_t, kRemapColorCount>, kHouseCount> house_remap_lut_{};

    std::vector<ShpSpriteQuadVertex> quads_;
};

} // namespace opents::subsystems
