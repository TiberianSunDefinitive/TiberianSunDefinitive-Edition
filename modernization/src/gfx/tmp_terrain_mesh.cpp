// ============================================================================
// OpenTS Modernization - Isometric Terrain Mesh & .TMP Tile Decoder
// ============================================================================

#include "opents/gfx/tmp_terrain_mesh.hpp"

#include <cmath>
#include <cstring>
#include <limits>

namespace opents::gfx {

namespace {

struct Vec3 {
    float x{0.0f};
    float y{0.0f};
    float z{0.0f};
};

[[nodiscard]] inline Vec3 ComputeTriangleNormal(
    const float p0[3],
    const float p1[3],
    const float p2[3]) noexcept
{
    const float u[3] = { p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2] };
    const float v[3] = { p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2] };

    float nx = u[1] * v[2] - u[2] * v[1];
    float ny = u[2] * v[0] - u[0] * v[2];
    float nz = u[0] * v[1] - u[1] * v[0];

    const float len = std::sqrt(nx * nx + ny * ny + nz * nz);
    if (len > 1e-6f) {
        const float inv_len = 1.0f / len;
        nx *= inv_len;
        ny *= inv_len;
        nz *= inv_len;
    } else {
        nx = 0.0f;
        ny = 0.0f;
        nz = 1.0f;
    }
    return { nx, ny, nz };
}

[[nodiscard]] inline float ComputeTerrainReversedZ(float x_lep, float y_lep, float z_lep) noexcept {
    constexpr float kElevationToIsoDepth = 256.0f / 104.0f; // 2.46153846f
    // Reference scale for map diagonal: e.g. 256 cells * 256 leptons * 4 levels
    constexpr float kMaxIsoDepth = 256.0f * 256.0f * 3.0f;

    const float iso_depth = (x_lep + y_lep) + (z_lep * kElevationToIsoDepth);
    const float norm_depth = iso_depth / kMaxIsoDepth;
    return std::clamp(1.0f - norm_depth, 0.0f, 1.0f);
}

} // namespace

// ----------------------------------------------------------------------------
// DecodeTmp Implementation
// ----------------------------------------------------------------------------
std::optional<DecodedTmpFile> DecodeTmp(std::span<const uint8_t> tmp_bytes) {
    if (tmp_bytes.size() < sizeof(TmpFileHeader)) {
        return std::nullopt;
    }

    DecodedTmpFile decoded{};
    std::memcpy(&decoded.header, tmp_bytes.data(), sizeof(TmpFileHeader));

    if (decoded.header.tiles_x <= 0 || decoded.header.tiles_y <= 0 ||
        decoded.header.tiles_x > 256 || decoded.header.tiles_y > 256) {
        return std::nullopt;
    }

    const size_t total_subtiles = static_cast<size_t>(decoded.header.tiles_x) * decoded.header.tiles_y;
    const size_t index_table_bytes = total_subtiles * sizeof(int32_t);

    if (tmp_bytes.size() < sizeof(TmpFileHeader) + index_table_bytes) {
        return std::nullopt;
    }

    const int32_t* index_table = reinterpret_cast<const int32_t*>(tmp_bytes.data() + sizeof(TmpFileHeader));
    decoded.subtiles.resize(total_subtiles);

    const size_t tile_pixel_count = static_cast<size_t>(decoded.header.tile_width) * decoded.header.tile_height;

    for (size_t i = 0; i < total_subtiles; ++i) {
        const int32_t offset = index_table[i];
        if (offset <= 0 || static_cast<size_t>(offset) + sizeof(TmpSubTileHeader) > tmp_bytes.size()) {
            decoded.subtiles[i] = std::nullopt;
            continue;
        }

        DecodedTmpSubTile subtile{};
        const uint8_t* ptr = tmp_bytes.data() + offset;
        std::memcpy(&subtile.header, ptr, sizeof(TmpSubTileHeader));

        // Subtile image pixels immediately follow the subtile header
        const size_t img_offset = static_cast<size_t>(offset) + sizeof(TmpSubTileHeader);
        if (img_offset + tile_pixel_count <= tmp_bytes.size()) {
            subtile.tile_pixels.assign(tmp_bytes.begin() + img_offset,
                                       tmp_bytes.begin() + img_offset + tile_pixel_count);
        }

        // Extra image data (e.g. cliff faces)
        if ((subtile.header.flags & kTmpHasExtraData) && subtile.header.extra_data_offset > 0) {
            const size_t extra_bytes = static_cast<size_t>(subtile.header.extra_width) * subtile.header.extra_height;
            const size_t extra_off = static_cast<size_t>(subtile.header.extra_data_offset);
            if (extra_off + extra_bytes <= tmp_bytes.size()) {
                subtile.extra_pixels.assign(tmp_bytes.begin() + extra_off,
                                            tmp_bytes.begin() + extra_off + extra_bytes);
            }
        }

        // Z-depth data for base tile
        if ((subtile.header.flags & kTmpHasZData) && subtile.header.z_data_offset > 0) {
            const size_t z_off = static_cast<size_t>(subtile.header.z_data_offset);
            if (z_off + tile_pixel_count <= tmp_bytes.size()) {
                subtile.z_data.assign(tmp_bytes.begin() + z_off,
                                      tmp_bytes.begin() + z_off + tile_pixel_count);
            }
        }

        // Extra Z-depth data for cliff overhang
        if ((subtile.header.flags & (kTmpHasExtraData | kTmpHasZData)) && subtile.header.extra_z_data_offset > 0) {
            const size_t extra_bytes = static_cast<size_t>(subtile.header.extra_width) * subtile.header.extra_height;
            const size_t ez_off = static_cast<size_t>(subtile.header.extra_z_data_offset);
            if (ez_off + extra_bytes <= tmp_bytes.size()) {
                subtile.extra_z_data.assign(tmp_bytes.begin() + ez_off,
                                            tmp_bytes.begin() + ez_off + extra_bytes);
            }
        }

        decoded.subtiles[i] = std::move(subtile);
    }

    return decoded;
}

// ----------------------------------------------------------------------------
// TerrainChunkManager Implementation
// ----------------------------------------------------------------------------
void TerrainChunkManager::Initialize(int32_t map_width_cells, int32_t map_height_cells, int32_t chunk_size) {
    map_width_cells_  = std::max(1, map_width_cells);
    map_height_cells_ = std::max(1, map_height_cells);
    chunk_size_       = std::max(4, chunk_size);

    chunks_x_ = (map_width_cells_ + chunk_size_ - 1) / chunk_size_;
    chunks_y_ = (map_height_cells_ + chunk_size_ - 1) / chunk_size_;

    cells_.assign(static_cast<size_t>(map_width_cells_) * map_height_cells_, CellData{});

    chunks_.clear();
    chunks_.resize(static_cast<size_t>(chunks_x_) * chunks_y_);

    for (int32_t cy = 0; cy < chunks_y_; ++cy) {
        for (int32_t cx = 0; cx < chunks_x_; ++cx) {
            const size_t c_idx = static_cast<size_t>(cx) + static_cast<size_t>(cy) * chunks_x_;
            auto& chunk = chunks_[c_idx];
            chunk.chunk_x = cx;
            chunk.chunk_y = cy;
            chunk.chunk_cell_origin_x = cx * chunk_size_;
            chunk.chunk_cell_origin_y = cy * chunk_size_;
            chunk.is_dirty = true;
        }
    }
}

void TerrainChunkManager::SetCell(int32_t cell_x, int32_t cell_y, const CellData& data) {
    if (cell_x < 0 || cell_x >= map_width_cells_ || cell_y < 0 || cell_y >= map_height_cells_) {
        return;
    }
    const size_t idx = static_cast<size_t>(cell_x) + static_cast<size_t>(cell_y) * map_width_cells_;
    cells_[idx] = data;

    const int32_t cx = cell_x / chunk_size_;
    const int32_t cy = cell_y / chunk_size_;
    MarkChunkDirty(cx, cy);

    // If cell lies on chunk edge, mark adjacent chunks dirty to preserve seamless normal continuity
    if (cell_x % chunk_size_ == 0 && cx > 0) MarkChunkDirty(cx - 1, cy);
    if ((cell_x + 1) % chunk_size_ == 0 && cx + 1 < chunks_x_) MarkChunkDirty(cx + 1, cy);
    if (cell_y % chunk_size_ == 0 && cy > 0) MarkChunkDirty(cx, cy - 1);
    if ((cell_y + 1) % chunk_size_ == 0 && cy + 1 < chunks_y_) MarkChunkDirty(cx, cy + 1);
}

const TerrainChunkManager::CellData* TerrainChunkManager::GetCell(int32_t cell_x, int32_t cell_y) const noexcept {
    if (cell_x < 0 || cell_x >= map_width_cells_ || cell_y < 0 || cell_y >= map_height_cells_) {
        return nullptr;
    }
    const size_t idx = static_cast<size_t>(cell_x) + static_cast<size_t>(cell_y) * map_width_cells_;
    return &cells_[idx];
}

void TerrainChunkManager::MarkChunkDirty(int32_t chunk_x, int32_t chunk_y) noexcept {
    if (chunk_x >= 0 && chunk_x < chunks_x_ && chunk_y >= 0 && chunk_y < chunks_y_) {
        const size_t c_idx = static_cast<size_t>(chunk_x) + static_cast<size_t>(chunk_y) * chunks_x_;
        chunks_[c_idx].is_dirty = true;
    }
}

void TerrainChunkManager::ProcessMutations(DeterministicTerrainSyncQueue& sync_queue) {
    auto events = sync_queue.ConsumeTickMutations();
    for (const auto& ev : events) {
        const int32_t cx = ev.cell.x;
        const int32_t cy = ev.cell.y;
        if (cx < 0 || cx >= map_width_cells_ || cy < 0 || cy >= map_height_cells_) {
            continue;
        }

        const size_t idx = static_cast<size_t>(cx) + static_cast<size_t>(cy) * map_width_cells_;
        auto& c = cells_[idx];

        c.height_level = ev.new_height_level;
        c.ramp_type    = ev.new_slope_index;
        c.land_type    = ev.new_land_type;

        if (ev.reason == CellMutationReason::MeteorCraterDepression) {
            c.crater_level = std::min<uint8_t>(4, c.crater_level + 1);
        } else if (ev.reason == CellMutationReason::HighBridgeSpanToggle) {
            // High bridge toggle: 4 levels = 416 leptons
            c.crater_level = 0;
        }

        MarkChunkDirty(cx / chunk_size_, cy / chunk_size_);
    }
    sync_queue.ClearAfterGpuUpload();
}

void TerrainChunkManager::RebuildDirtyChunks() {
    for (auto& chunk : chunks_) {
        if (chunk.is_dirty) {
            BuildChunkGeometry(chunk);
            chunk.is_dirty = false;
        }
    }
}

void TerrainChunkManager::BuildChunkGeometry(TerrainChunkMesh& chunk) {
    chunk.vertices.clear();
    chunk.indices.clear();

    const int32_t start_x = chunk.chunk_cell_origin_x;
    const int32_t start_y = chunk.chunk_cell_origin_y;
    const int32_t end_x   = std::min(start_x + chunk_size_, map_width_cells_);
    const int32_t end_y   = std::min(start_y + chunk_size_, map_height_cells_);

    chunk.aabb_min[0] = static_cast<float>(start_x * CELL_LEPTON_W);
    chunk.aabb_min[1] = static_cast<float>(start_y * CELL_LEPTON_H);
    chunk.aabb_min[2] = std::numeric_limits<float>::max();

    chunk.aabb_max[0] = static_cast<float>(end_x * CELL_LEPTON_W);
    chunk.aabb_max[1] = static_cast<float>(end_y * CELL_LEPTON_H);
    chunk.aabb_max[2] = std::numeric_limits<float>::lowest();

    // Reserve memory: 4 vertices and 6 indices (2 triangles) per cell
    const size_t cell_count = static_cast<size_t>(end_x - start_x) * (end_y - start_y);
    chunk.vertices.reserve(cell_count * 4);
    chunk.indices.reserve(cell_count * 6);

    for (int32_t y = start_y; y < end_y; ++y) {
        for (int32_t x = start_x; x < end_x; ++x) {
            const size_t cell_idx = static_cast<size_t>(x) + static_cast<size_t>(y) * map_width_cells_;
            const auto& cell = cells_[cell_idx];

            const float world_base_x = static_cast<float>(x * CELL_LEPTON_W);
            const float world_base_y = static_cast<float>(y * CELL_LEPTON_H);

            // Compute corner heights for cell (NW, NE, SE, SW)
            // Cell local corner coordinates:
            // NW: (0, 0)
            // NE: (255.9f, 0)
            // SE: (255.9f, 255.9f)
            // SW: (0, 255.9f)
            float h_nw = EvaluateCellGroundHeight(cell.height_level, cell.ramp_type, 0.0f, 0.0f);
            float h_ne = EvaluateCellGroundHeight(cell.height_level, cell.ramp_type, 255.9f, 0.0f);
            float h_se = EvaluateCellGroundHeight(cell.height_level, cell.ramp_type, 255.9f, 255.9f);
            float h_sw = EvaluateCellGroundHeight(cell.height_level, cell.ramp_type, 0.0f, 255.9f);

            // Apply crater depression (each crater level depresses center/ground by 26 leptons = 0.25 level)
            if (cell.crater_level > 0) {
                const float crater_drop = static_cast<float>(cell.crater_level) * 26.0f;
                h_nw = std::max(0.0f, h_nw - crater_drop * 0.5f);
                h_ne = std::max(0.0f, h_ne - crater_drop * 0.5f);
                h_se = std::max(0.0f, h_se - crater_drop * 0.5f);
                h_sw = std::max(0.0f, h_sw - crater_drop * 0.5f);
            }

            // Positions in 3D leptons
            const float p_nw[3] = { world_base_x,                     world_base_y,                     h_nw };
            const float p_ne[3] = { world_base_x + CELL_LEPTON_W,     world_base_y,                     h_ne };
            const float p_se[3] = { world_base_x + CELL_LEPTON_W,     world_base_y + CELL_LEPTON_H,     h_se };
            const float p_sw[3] = { world_base_x,                     world_base_y + CELL_LEPTON_H,     h_sw };

            // Update bounding box Z
            chunk.aabb_min[2] = std::min({ chunk.aabb_min[2], h_nw, h_ne, h_se, h_sw });
            chunk.aabb_max[2] = std::max({ chunk.aabb_max[2], h_nw, h_ne, h_se, h_sw });

            // Triangle normals
            const auto norm_a = ComputeTriangleNormal(p_nw, p_ne, p_sw);
            const auto norm_b = ComputeTriangleNormal(p_sw, p_ne, p_se);

            // Average vertex normal for smooth shading
            const float avg_nx = (norm_a.x + norm_b.x) * 0.5f;
            const float avg_ny = (norm_a.y + norm_b.y) * 0.5f;
            const float avg_nz = (norm_a.z + norm_b.z) * 0.5f;

            const uint32_t mat_id = static_cast<uint32_t>(cell.land_type) |
                                   (static_cast<uint32_t>(cell.ramp_type) << 8) |
                                   (static_cast<uint32_t>(cell.crater_level) << 16);

            const uint32_t base_vert_idx = static_cast<uint32_t>(chunk.vertices.size());

            // 4 Vertices: NW (0), NE (1), SE (2), SW (3)
            TerrainGpuVertex v0{
                { p_nw[0], p_nw[1], p_nw[2] },
                { avg_nx, avg_ny, avg_nz },
                { 0.0f, 0.0f },
                cell.color_rgba,
                mat_id,
                ComputeTerrainReversedZ(p_nw[0], p_nw[1], p_nw[2])
            };

            TerrainGpuVertex v1{
                { p_ne[0], p_ne[1], p_ne[2] },
                { avg_nx, avg_ny, avg_nz },
                { 1.0f, 0.0f },
                cell.color_rgba,
                mat_id,
                ComputeTerrainReversedZ(p_ne[0], p_ne[1], p_ne[2])
            };

            TerrainGpuVertex v2{
                { p_se[0], p_se[1], p_se[2] },
                { avg_nx, avg_ny, avg_nz },
                { 1.0f, 1.0f },
                cell.color_rgba,
                mat_id,
                ComputeTerrainReversedZ(p_se[0], p_se[1], p_se[2])
            };

            TerrainGpuVertex v3{
                { p_sw[0], p_sw[1], p_sw[2] },
                { avg_nx, avg_ny, avg_nz },
                { 0.0f, 1.0f },
                cell.color_rgba,
                mat_id,
                ComputeTerrainReversedZ(p_sw[0], p_sw[1], p_sw[2])
            };

            chunk.vertices.push_back(v0);
            chunk.vertices.push_back(v1);
            chunk.vertices.push_back(v2);
            chunk.vertices.push_back(v3);

            // Two triangles (indices: 0-1-3, 3-1-2)
            chunk.indices.push_back(base_vert_idx + 0);
            chunk.indices.push_back(base_vert_idx + 1);
            chunk.indices.push_back(base_vert_idx + 3);

            chunk.indices.push_back(base_vert_idx + 3);
            chunk.indices.push_back(base_vert_idx + 1);
            chunk.indices.push_back(base_vert_idx + 2);
        }
    }
}

float TerrainChunkManager::SampleHeight(float world_x_leptons, float world_y_leptons) const noexcept {
    const int32_t cell_x = static_cast<int32_t>(std::floor(world_x_leptons / static_cast<float>(CELL_LEPTON_W)));
    const int32_t cell_y = static_cast<int32_t>(std::floor(world_y_leptons / static_cast<float>(CELL_LEPTON_H)));

    const auto* cell = GetCell(cell_x, cell_y);
    if (!cell) {
        return 0.0f;
    }

    const float local_x = world_x_leptons - static_cast<float>(cell_x * CELL_LEPTON_W);
    const float local_y = world_y_leptons - static_cast<float>(cell_y * CELL_LEPTON_H);

    float h = EvaluateCellGroundHeight(cell->height_level, cell->ramp_type, local_x, local_y);
    if (cell->crater_level > 0) {
        const float crater_drop = static_cast<float>(cell->crater_level) * 26.0f;
        h = std::max(0.0f, h - crater_drop);
    }
    return h;
}

size_t TerrainChunkManager::GetTotalVertexCount() const noexcept {
    size_t count = 0;
    for (const auto& c : chunks_) {
        count += c.vertices.size();
    }
    return count;
}

size_t TerrainChunkManager::GetTotalIndexCount() const noexcept {
    size_t count = 0;
    for (const auto& c : chunks_) {
        count += c.indices.size();
    }
    return count;
}

size_t TerrainChunkManager::GetDirtyChunkCount() const noexcept {
    size_t count = 0;
    for (const auto& c : chunks_) {
        if (c.is_dirty) ++count;
    }
    return count;
}

} // namespace opents::gfx
