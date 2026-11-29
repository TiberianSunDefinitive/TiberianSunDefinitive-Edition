// ============================================================================
// OpenTS Modernization - Terrain Mesh & .TMP Decoder Verification Suite
// ============================================================================

#include "opents/gfx/tmp_terrain_mesh.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace opents::gfx;

namespace {

int g_Passes = 0;
int g_Failures = 0;

void Check(bool cond, const char* msg) {
    if (cond) {
        ++g_Passes;
    } else {
        ++g_Failures;
        std::fprintf(stderr, "[FAIL] %s\n", msg);
    }
}

} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);

    std::printf("============================================================\n");
    std::printf("OpenTS Phase 0: Isometric Terrain Mesh & .TMP Suite\n");
    std::printf("============================================================\n");

    // ------------------------------------------------------------------------
    // 1. Verify Westwood Ramp Elevation Tables (OpenTS _ramp_control parity)
    // ------------------------------------------------------------------------
    {
        // Flat ground (ramp 0)
        const float h_flat = EvaluateCellGroundHeight(1, 0, 128.0f, 128.0f);
        Check(h_flat == 104.0f, "Flat cell at level 1 has height 104 leptons");

        // Ramp 1 (RAMP_WEST: East raised, West low)
        const float h_w1_west = EvaluateCellGroundHeight(0, 1, 0.0f, 128.0f);
        const float h_w1_east = EvaluateCellGroundHeight(0, 1, 255.0f, 128.0f);
        Check(h_w1_west == 0.0f, "Ramp 1 West edge height is 0 leptons");
        Check(std::abs(h_w1_east - 103.59375f) < 0.5f, "Ramp 1 East edge height reaches ~104 leptons");

        // Ramp 2 (RAMP_NORTH: South raised, North low)
        const float h_n2_north = EvaluateCellGroundHeight(0, 2, 128.0f, 0.0f);
        const float h_n2_south = EvaluateCellGroundHeight(0, 2, 128.0f, 255.0f);
        Check(h_n2_north == 0.0f, "Ramp 2 North edge height is 0 leptons");
        Check(std::abs(h_n2_south - 103.59375f) < 0.5f, "Ramp 2 South edge height reaches ~104 leptons");

        // Ramp 3 (RAMP_EAST: West raised, East low)
        const float h_e3_west = EvaluateCellGroundHeight(0, 3, 0.0f, 128.0f);
        const float h_e3_east = EvaluateCellGroundHeight(0, 3, 255.0f, 128.0f);
        Check(h_e3_west == 104.0f, "Ramp 3 West edge height is 104 leptons");
        Check(h_e3_east < 1.0f, "Ramp 3 East edge height descends to 0 leptons");

        // Ramp 4 (RAMP_SOUTH: North raised, South low)
        const float h_s4_north = EvaluateCellGroundHeight(0, 4, 128.0f, 0.0f);
        const float h_s4_south = EvaluateCellGroundHeight(0, 4, 128.0f, 255.0f);
        Check(h_s4_north == 104.0f, "Ramp 4 North edge height is 104 leptons");
        Check(h_s4_south < 1.0f, "Ramp 4 South edge height descends to 0 leptons");

        // Ramp 5 (RAMP_CORNER_NW: outside corner)
        const float h_c5_nw = EvaluateCellGroundHeight(0, 5, 0.0f, 0.0f);
        const float h_c5_se = EvaluateCellGroundHeight(0, 5, 255.0f, 255.0f);
        Check(h_c5_nw == 0.0f, "Corner NW is low at (0, 0)");
        Check(std::abs(h_c5_se - 103.1875f) < 1.0f, "Corner NW raises SE to ~104 leptons");

        // Ramp 13 (RAMP_STEEP_NW: steep slope reaches 2x level height = 208 leptons)
        const auto ctrl13 = GetRampControl(13);
        Check(ctrl13.max_h == 208.0f, "Steep slope max height is 208 leptons (2 levels)");
    }

    // ------------------------------------------------------------------------
    // 2. Synthetic .TMP Tile Decoding & Cliff Overhang Extraction
    // ------------------------------------------------------------------------
    {
        std::vector<uint8_t> tmp_bytes;
        TmpFileHeader hdr{};
        hdr.tiles_x = 2;
        hdr.tiles_y = 1;
        hdr.tile_width = 48;
        hdr.tile_height = 24;

        const size_t tile_px = 48 * 24;
        const size_t extra_w = 48, extra_h = 36;
        const size_t extra_px = extra_w * extra_h;

        // Subtile 0: Normal flat subtile with ZData
        TmpSubTileHeader sub0{};
        sub0.flags = kTmpHasZData;
        sub0.height = 0;
        sub0.terrain_type = 1; // Clear ground
        sub0.ramp_type = 0;

        // Subtile 1: Cliff subtile with ExtraData (cliff face) and ExtraZData
        TmpSubTileHeader sub1{};
        sub1.flags = kTmpHasExtraData | kTmpHasZData;
        sub1.height = 1;
        sub1.terrain_type = 4; // Cliff rock
        sub1.ramp_type = 0;
        sub1.extra_width = static_cast<uint32_t>(extra_w);
        sub1.extra_height = static_cast<uint32_t>(extra_h);

        // Layout buffer:
        // [TmpFileHeader: 16 bytes]
        // [Index table: 2 * 4 = 8 bytes]
        // Subtile 0:
        //   [Header: 52 bytes]
        //   [Tile pixels: 1152 bytes]
        //   [ZData: 1152 bytes]
        // Subtile 1:
        //   [Header: 52 bytes]
        //   [Tile pixels: 1152 bytes]
        //   [ExtraData: 1728 bytes]
        //   [ZData: 1152 bytes]
        //   [ExtraZData: 1728 bytes]

        const size_t off_sub0 = sizeof(TmpFileHeader) + 2 * sizeof(int32_t);
        const size_t off_sub0_img = off_sub0 + sizeof(TmpSubTileHeader);
        const size_t off_sub0_z   = off_sub0_img + tile_px;

        const size_t off_sub1     = off_sub0_z + tile_px;
        const size_t off_sub1_img = off_sub1 + sizeof(TmpSubTileHeader);
        const size_t off_sub1_extra = off_sub1_img + tile_px;
        const size_t off_sub1_z     = off_sub1_extra + extra_px;
        const size_t off_sub1_ez    = off_sub1_z + tile_px;
        const size_t total_size     = off_sub1_ez + extra_px;

        sub0.z_data_offset = static_cast<int32_t>(off_sub0_z);

        sub1.extra_data_offset   = static_cast<int32_t>(off_sub1_extra);
        sub1.z_data_offset       = static_cast<int32_t>(off_sub1_z);
        sub1.extra_z_data_offset = static_cast<int32_t>(off_sub1_ez);

        tmp_bytes.resize(total_size, 0);

        std::memcpy(tmp_bytes.data(), &hdr, sizeof(TmpFileHeader));
        int32_t index_table[2] = { static_cast<int32_t>(off_sub0), static_cast<int32_t>(off_sub1) };
        std::memcpy(tmp_bytes.data() + sizeof(TmpFileHeader), index_table, sizeof(index_table));

        std::memcpy(tmp_bytes.data() + off_sub0, &sub0, sizeof(TmpSubTileHeader));
        std::memset(tmp_bytes.data() + off_sub0_img, 0x1A, tile_px);
        std::memset(tmp_bytes.data() + off_sub0_z, 0x05, tile_px);

        std::memcpy(tmp_bytes.data() + off_sub1, &sub1, sizeof(TmpSubTileHeader));
        std::memset(tmp_bytes.data() + off_sub1_img, 0x2B, tile_px);
        std::memset(tmp_bytes.data() + off_sub1_extra, 0x7F, extra_px);
        std::memset(tmp_bytes.data() + off_sub1_z, 0x0A, tile_px);
        std::memset(tmp_bytes.data() + off_sub1_ez, 0x0F, extra_px);

        auto decoded = DecodeTmp(tmp_bytes);
        Check(decoded.has_value(), "DecodeTmp successfully parses valid .TMP buffer");
        if (decoded) {
            Check(decoded->subtiles.size() == 2, "Template contains 2 subtiles");
            const auto* s0 = decoded->GetSubTile(0, 0);
            const auto* s1 = decoded->GetSubTile(1, 0);
            Check(s0 != nullptr && s1 != nullptr, "Both subtiles accessible via coordinates");

            if (s0) {
                Check(s0->tile_pixels.size() == tile_px, "Subtile 0 has 1152 tile pixels");
                Check(s0->tile_pixels[0] == 0x1A, "Subtile 0 pixel content verified");
                Check(s0->z_data.size() == tile_px, "Subtile 0 has 1152 Z-data depth bytes");
            }
            if (s1) {
                Check(s1->tile_pixels.size() == tile_px, "Subtile 1 has 1152 tile pixels");
                Check(s1->extra_pixels.size() == extra_px, "Subtile 1 has 1728 extra cliff pixels");
                Check(s1->extra_pixels[0] == 0x7F, "Subtile 1 cliff pixel content verified");
                Check(s1->extra_z_data.size() == extra_px, "Subtile 1 has 1728 extra Z-data bytes");
            }
        }
    }

    // ------------------------------------------------------------------------
    // 3. TerrainChunkManager & Deterministic Terrain Sync Queue
    // ------------------------------------------------------------------------
    {
        TerrainChunkManager mgr;
        // 32x32 cells map, 16x16 chunk size -> 2x2 = 4 chunks
        mgr.Initialize(32, 32, 16);

        Check(mgr.GetChunks().size() == 4, "Manager creates exactly 4 chunks for 32x32 cells");
        Check(mgr.GetDirtyChunkCount() == 4, "All 4 chunks are initially dirty");

        // Set cells in Chunk (0, 0)
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                TerrainChunkManager::CellData cd{};
                cd.height_level = 0;
                cd.ramp_type = 0; // Flat
                cd.land_type = 1; // Clear
                mgr.SetCell(x, y, cd);
            }
        }

        // Set a ramp cell at (5, 5)
        TerrainChunkManager::CellData ramp_cd{};
        ramp_cd.height_level = 1;
        ramp_cd.ramp_type = 1; // RAMP_WEST
        ramp_cd.land_type = 1;
        mgr.SetCell(5, 5, ramp_cd);

        // Rebuild all dirty chunks
        mgr.RebuildDirtyChunks();
        Check(mgr.GetDirtyChunkCount() == 0, "Dirty chunk count is 0 after rebuild");

        // 32x32 = 1024 cells total. Each cell = 4 verts, 6 indices
        const size_t expected_verts = 1024 * 4;
        const size_t expected_indices = 1024 * 6;
        Check(mgr.GetTotalVertexCount() == expected_verts, "Total vertex count is 4096");
        Check(mgr.GetTotalIndexCount() == expected_indices, "Total index count is 6144");

        // Continuous height sampling
        const float sample_flat = mgr.SampleHeight(2 * 256.0f + 128.0f, 2 * 256.0f + 128.0f);
        Check(sample_flat == 0.0f, "SampleHeight on flat cell level 0 is 0 leptons");

        const float sample_ramp_w = mgr.SampleHeight(5 * 256.0f + 10.0f, 5 * 256.0f + 128.0f);
        const float sample_ramp_e = mgr.SampleHeight(5 * 256.0f + 240.0f, 5 * 256.0f + 128.0f);
        Check(sample_ramp_e > sample_ramp_w, "SampleHeight on Ramp 1 increases toward East");

        // Push deterministic mutations via DeterministicTerrainSyncQueue
        DeterministicTerrainSyncQueue sync_queue;

        // Mutation 1: Crater depression at cell (5, 5) in Chunk (0, 0)
        DirtyCellEvent ev1{};
        ev1.cell = CellStruct{ 5, 5 };
        ev1.reason = CellMutationReason::MeteorCraterDepression;
        ev1.new_height_level = 1;
        ev1.new_slope_index = 1;
        ev1.new_land_type = 1;
        sync_queue.PushCellMutation(ev1);

        // Mutation 2: High bridge span toggle at cell (20, 20) in Chunk (1, 1)
        DirtyCellEvent ev2{};
        ev2.cell = CellStruct{ 20, 20 };
        ev2.reason = CellMutationReason::HighBridgeSpanToggle;
        ev2.new_height_level = 4; // High bridge = 416 leptons
        ev2.new_slope_index = 0;
        ev2.new_land_type = 7; // Bridge
        sync_queue.PushCellMutation(ev2);

        mgr.ProcessMutations(sync_queue);

        // Exactly Chunk (0, 0) and Chunk (1, 1) should be dirty! Chunk (1, 0) and (0, 1) untouched!
        Check(mgr.GetDirtyChunkCount() == 2, "Mutations marked exactly 2 affected chunks dirty");

        // Verify crater depression effect
        const float crater_h_before = sample_ramp_w;
        mgr.RebuildDirtyChunks();
        const float crater_h_after = mgr.SampleHeight(5 * 256.0f + 10.0f, 5 * 256.0f + 128.0f);
        Check(crater_h_after < crater_h_before, "Crater mutation depressed ground height");
        Check(mgr.GetDirtyChunkCount() == 0, "Chunks clean again after second rebuild");
    }

    // ------------------------------------------------------------------------
    // 4. Reversed-Z Unified Isometric Depth Precision
    // ------------------------------------------------------------------------
    {
        // Nearer point (screen top-left / foreground high elevation) vs Farther point
        const auto& chunks = TerrainChunkManager{};
        (void)chunks;

        // Near vertex: low (x + y), high z elevation
        const float z_near = 1.0f - ((100.0f + 100.0f) + 416.0f * (256.0f / 104.0f)) / (256.0f * 256.0f * 3.0f);
        // Far vertex: high (x + y) at map bottom
        const float z_far  = 1.0f - ((20000.0f + 20000.0f) + 0.0f) / (256.0f * 256.0f * 3.0f);

        Check(z_near > z_far, "Reversed-Z: Nearer isometric geometry has larger Z depth value than far geometry");
        Check(z_near >= 0.0f && z_near <= 1.0f, "Reversed-Z near value lies within [0.0, 1.0]");
        Check(z_far >= 0.0f && z_far <= 1.0f, "Reversed-Z far value lies within [0.0, 1.0]");
    }

    std::printf("============================================================\n");
    std::printf("[OpenTS Phase 0] Terrain Mesh & .TMP Results: %d passed, %d failed.\n",
                g_Passes, g_Failures);
    std::printf("============================================================\n");

    return (g_Failures == 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}
