// ============================================================================
// OpenTS Modernization - SHP Palette & GPU Texture Atlas
// File: shp_palette_gpu.cpp
// ============================================================================

#include "opents/subsystems/shp_palette_gpu.hpp"

#include <algorithm>

namespace opents::subsystems {

bool ShpPaletteGpu::LoadMasterPalette(std::span<const uint8_t> pal_768_bytes) {
    if (pal_768_bytes.size() < 768) {
        return false;
    }

    // Index 0 is universally transparent
    base_palette_rgba_[0] = {0u, 0u, 0u, 0u};

    // Remaining 255 palette entries (indices 1..255)
    for (size_t i = 1; i < 256; ++i) {
        const uint8_t r6 = pal_768_bytes[i * 3 + 0];
        const uint8_t g6 = pal_768_bytes[i * 3 + 1];
        const uint8_t b6 = pal_768_bytes[i * 3 + 2];

        // Exact 6-bit VGA to 8-bit sRGB bit-replication: (x << 2) | (x >> 4)
        const uint8_t r8 = static_cast<uint8_t>((r6 << 2u) | (r6 >> 4u));
        const uint8_t g8 = static_cast<uint8_t>((g6 << 2u) | (g6 >> 4u));
        const uint8_t b8 = static_cast<uint8_t>((b6 << 2u) | (b6 >> 4u));

        base_palette_rgba_[i] = {r8, g8, b8, 255u};
    }

    return true;
}

void ShpPaletteGpu::InitializeHouseRemapTable() {
    // Westwood Tiberian Sun 16-house remap table for slots 16..31
    // House 0 (GDI / Gold) starts at index 16
    // House 1 (Nod / Red) starts at index 32
    // Each subsequent house steps by 16 palette indices
    for (size_t h = 0; h < kHouseCount; ++h) {
        for (size_t slot = 0; slot < kRemapColorCount; ++slot) {
            // Keep mapped indices within valid 16..239 ranges (240..255 are reserved/emissive)
            const uint8_t remapped_idx = static_cast<uint8_t>(16 + ((h % 14) * 16) + slot);
            house_remap_lut_[h][slot] = remapped_idx;
        }
    }
}

std::array<uint8_t, 4> ShpPaletteGpu::ResolveColor(uint8_t palette_index, uint8_t house_id) const noexcept {
    if (palette_index == 0u) {
        return {0u, 0u, 0u, 0u};
    }

    // Check if palette index falls into 16..31 remap window
    if (palette_index >= 16u && palette_index <= 31u) {
        const size_t h = static_cast<size_t>(house_id % kHouseCount);
        const size_t slot = static_cast<size_t>(palette_index - 16u);
        const uint8_t mapped_index = house_remap_lut_[h][slot];
        return base_palette_rgba_[mapped_index];
    }

    return base_palette_rgba_[palette_index];
}

void ShpPaletteGpu::PushSpriteQuad(
    float screen_x, float screen_y, float width, float height,
    float uv_min_u, float uv_min_v, float uv_max_u, float uv_max_v,
    uint8_t house_id, float reversed_z)
{
    // Midtone house tint (index 24 = slot 8)
    const auto hc = ResolveColor(24, house_id);
    const uint32_t tint_rgba8 = static_cast<uint32_t>(hc[0]) |
                                (static_cast<uint32_t>(hc[1]) << 8u) |
                                (static_cast<uint32_t>(hc[2]) << 16u) |
                                (static_cast<uint32_t>(hc[3]) << 24u);

    // 4 Corner Vertices
    const ShpSpriteQuadVertex v_tl = {
        { screen_x, screen_y, reversed_z },
        { uv_min_u, uv_min_v },
        tint_rgba8,
        reversed_z
    };
    const ShpSpriteQuadVertex v_tr = {
        { screen_x + width, screen_y, reversed_z },
        { uv_max_u, uv_min_v },
        tint_rgba8,
        reversed_z
    };
    const ShpSpriteQuadVertex v_bl = {
        { screen_x, screen_y + height, reversed_z },
        { uv_min_u, uv_max_v },
        tint_rgba8,
        reversed_z
    };
    const ShpSpriteQuadVertex v_br = {
        { screen_x + width, screen_y + height, reversed_z },
        { uv_max_u, uv_max_v },
        tint_rgba8,
        reversed_z
    };

    // 2 Triangles: (TL, TR, BL) and (TR, BR, BL)
    quads_.push_back(v_tl);
    quads_.push_back(v_tr);
    quads_.push_back(v_bl);

    quads_.push_back(v_tr);
    quads_.push_back(v_br);
    quads_.push_back(v_bl);
}

} // namespace opents::subsystems
