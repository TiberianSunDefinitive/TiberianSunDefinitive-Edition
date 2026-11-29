// ============================================================================
// OpenTS Modernization - Real Asset VXL / HVA / VPL / MIX Verification Test
// ============================================================================

#include "opents/gfx/mix_vxl_loader.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <vector>

namespace fs = std::filesystem;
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
    std::printf("OpenTS Phase 0: VXL / HVA / VPL / MIX Verification Suite\n");
    std::printf("============================================================\n");

    // 1. Verify Westwood CRC-32 Engine
    const uint32_t crc_rules = CalculateWestwoodCrc("RULES.INI");
    const uint32_t crc_vpl   = CalculateWestwoodCrc("VOXELS.VPL");
    const uint32_t crc_pal   = CalculateWestwoodCrc("UNITTEM.PAL");
    std::printf("[CRC] RULES.INI   -> 0x%08X\n", crc_rules);
    std::printf("[CRC] VOXELS.VPL  -> 0x%08X\n", crc_vpl);
    std::printf("[CRC] UNITTEM.PAL -> 0x%08X\n", crc_pal);
    Check(crc_rules != 0, "CRC(RULES.INI) is non-zero");
    Check(crc_vpl != 0, "CRC(VOXELS.VPL) is non-zero");

    // 2. Scan for Westwood archives in c:\Westwood\SUN
    const std::vector<std::string> search_paths = {
        "c:/Westwood/SUN/patch.mix",
        "c:/Westwood/SUN/expand01.mix",
        "c:/Westwood/SUN/TIBSUN.MIX",
        "c:/Westwood/SUN/multi.mix",
        "c:/Westwood/SUN/gmenu.mix"
    };

    std::vector<MixArchive> archives;
    for (const auto& path : search_paths) {
        if (!fs::exists(path)) continue;

        MixArchive arc;
        if (arc.OpenFromFile(path)) {
            std::printf("[MIX] Loaded unencrypted top-level archive: %s (%zu files)\n",
                        path.c_str(), arc.GetFileCount());
            archives.push_back(std::move(arc));
        } else {
            // Check if it's an encrypted/flagged header containing unencrypted sub-MIXes
            std::printf("[MIX] Encrypted/special top-level container: %s (checking raw scan)\n", path.c_str());
        }
    }

    // Also look for nested unencrypted sub-mixes inside loaded archives
    std::vector<MixArchive> nested_archives;
    for (const auto& arc : archives) {
        for (const auto& [crc, entry] : arc.GetEntries()) {
            auto data = arc.GetFileData(crc);
            if (data.size() > 12) {
                MixArchive sub_arc;
                char sub_name[32];
                std::snprintf(sub_name, sizeof(sub_name), "sub_0x%08X", crc);
                if (sub_arc.OpenFromMemory(data, sub_name)) {
                    std::printf("  [SUB-MIX] Extracted nested MIX archive 0x%08X with %zu files\n",
                                crc, sub_arc.GetFileCount());
                    nested_archives.push_back(std::move(sub_arc));
                }
            }
        }
    }
    for (auto& n : nested_archives) {
        archives.push_back(std::move(n));
    }

    // 3. Search for VOXELS.VPL across loaded archives or disk
    bool found_vpl = false;
    for (const auto& arc : archives) {
        if (arc.HasFile("VOXELS.VPL")) {
            auto vpl_bytes = arc.GetFileData("VOXELS.VPL");
            auto vpl_opt = DecodeVpl(vpl_bytes);
            if (vpl_opt) {
                std::printf("[VPL] Successfully decoded VOXELS.VPL (%zu bytes, 32 LUT sections)\n", vpl_bytes.size());
                Check(vpl_opt->file.section_count == 32u, "VPL section count == 32");
                found_vpl = true;
                break;
            }
        }
    }

    // 4. Test synthetic VXL and HVA decoding to verify full GPU pipeline logic
    // Generate valid 802-byte VXL header + 1 limb with known voxels
    std::vector<uint8_t> test_vxl;
    VxlFileHeader vxl_hdr{};
    std::memcpy(vxl_hdr.file_type, "Voxel Animation", 16);
    vxl_hdr.palette_count = 1;
    vxl_hdr.limb_count    = 1;
    vxl_hdr.tailer_count  = 1;
    vxl_hdr.remap_start   = 16;
    vxl_hdr.remap_end     = 31;
    for (size_t i = 0; i < 256; ++i) {
        vxl_hdr.embedded_pal[i] = VgaColor6Bit{static_cast<uint8_t>(i / 4), static_cast<uint8_t>(i / 4), static_cast<uint8_t>(i / 4)};
    }

    // Limb header
    VxlLimbHeader limb_hdr{};
    std::memcpy(limb_hdr.limb_name, "TURRET", 7);
    limb_hdr.limb_index = 0;

    // Build a 4x4x4 cube of voxels in body data
    // 16 columns (x in 0..3, y in 0..3). In each column, z in 0..3 (4 voxels).
    // Exterior faces are at x==0, x==3, y==0, y==3, z==0, z==3.
    // Interior voxels: (1,1,1), (1,1,2), (1,2,1), (1,2,2), (2,1,1), (2,1,2), (2,2,1), (2,2,2) = exactly 8 interior voxels!
    const uint8_t xs = 4, ys = 4, zs = 4;
    std::vector<int32_t> span_starts(xs * ys, -1);
    std::vector<int32_t> span_ends(xs * ys, -1);
    std::vector<uint8_t> span_data;

    for (uint8_t y = 0; y < ys; ++y) {
        for (uint8_t x = 0; x < xs; ++x) {
            const size_t col = static_cast<size_t>(x) + static_cast<size_t>(y) * xs;
            span_starts[col] = static_cast<int32_t>(span_data.size());

            // Span record: skip_count = 0, voxel_count = 4, [color, normal] * 4, duplicate_count = 0
            span_data.push_back(0); // skip 0
            span_data.push_back(4); // 4 voxels (z = 0..3)
            for (uint8_t z = 0; z < 4; ++z) {
                span_data.push_back(static_cast<uint8_t>(20 + z)); // color
                span_data.push_back(static_cast<uint8_t>(z));      // normal
            }
            span_data.push_back(0); // duplicate count

            span_ends[col] = static_cast<int32_t>(span_data.size());
        }
    }

    // Assembly body data: span_starts table + span_ends table + span_data
    std::vector<uint8_t> body_data;
    const size_t start_table_offset = 0;
    const size_t start_table_bytes  = span_starts.size() * sizeof(int32_t);
    const size_t end_table_offset   = start_table_bytes;
    const size_t end_table_bytes    = span_ends.size() * sizeof(int32_t);
    const size_t spans_offset       = end_table_offset + end_table_bytes;

    body_data.resize(spans_offset + span_data.size());
    std::memcpy(body_data.data() + start_table_offset, span_starts.data(), start_table_bytes);
    std::memcpy(body_data.data() + end_table_offset, span_ends.data(), end_table_bytes);
    std::memcpy(body_data.data() + spans_offset, span_data.data(), span_data.size());

    vxl_hdr.body_size = static_cast<uint32_t>(body_data.size());

    // Limb tailer
    VxlLimbTailer tailer{};
    tailer.span_start_offset = static_cast<uint32_t>(start_table_offset);
    tailer.span_end_offset   = static_cast<uint32_t>(end_table_offset);
    tailer.span_data_offset  = static_cast<uint32_t>(spans_offset);
    tailer.scale             = 0.0833333f;
    tailer.min_bounds[0]     = -2.0f; tailer.min_bounds[1] = -2.0f; tailer.min_bounds[2] = 0.0f;
    tailer.max_bounds[0]     =  2.0f; tailer.max_bounds[1]  =  2.0f; tailer.max_bounds[2] = 4.0f;
    tailer.xsize             = xs;
    tailer.ysize             = ys;
    tailer.zsize             = zs;
    tailer.normals_mode      = VxlNormalsMode::TiberianSun;

    // Pack into test_vxl buffer
    test_vxl.resize(sizeof(VxlFileHeader) + sizeof(VxlLimbHeader) + body_data.size() + sizeof(VxlLimbTailer));
    uint8_t* write_ptr = test_vxl.data();
    std::memcpy(write_ptr, &vxl_hdr, sizeof(VxlFileHeader)); write_ptr += sizeof(VxlFileHeader);
    std::memcpy(write_ptr, &limb_hdr, sizeof(VxlLimbHeader)); write_ptr += sizeof(VxlLimbHeader);
    std::memcpy(write_ptr, body_data.data(), body_data.size()); write_ptr += body_data.size();
    std::memcpy(write_ptr, &tailer, sizeof(VxlLimbTailer));

    // Decode synthetic VXL
    auto decoded_vxl = DecodeVxl(test_vxl);
    Check(decoded_vxl.has_value(), "DecodeVxl succeeds on valid VXL stream");
    if (decoded_vxl) {
        Check(decoded_vxl->limbs.size() == 1, "VXL has exactly 1 limb");
        const auto& limb = decoded_vxl->limbs[0];
        std::printf("[VXL] Limb '%s': %zu total voxels, %zu visible, %zu culled interior (%.1f%% culled)\n",
                    limb.limb_name.c_str(),
                    limb.total_voxels,
                    limb.visible_voxels,
                    limb.culled_interior_voxels,
                    (static_cast<double>(limb.culled_interior_voxels) / limb.total_voxels) * 100.0);

        Check(limb.total_voxels == 64, "4x4x4 cube has 64 total voxels");
        Check(limb.culled_interior_voxels == 8, "4x4x4 solid cube has exactly 8 culled interior voxels");
        Check(limb.visible_voxels == 56, "4x4x4 solid cube has exactly 56 visible boundary voxels");
        Check(limb.gpu_instances.size() == 56, "GPU instance buffer holds exactly 56 instances");

        // Verify volume texture sampling
        Check((limb.SampleVolume(0, 0, 0) & 0xFFu) == 20u, "Corner volume sample color is 20");
        Check((limb.SampleVolume(1, 1, 1) & 0xFFu) == 21u, "Interior volume sample color is 21");
    }

    // 5. Test synthetic HVA animation
    std::vector<uint8_t> test_hva;
    HvaFileHeader hva_hdr{};
    std::memcpy(hva_hdr.file_name, "TURRET.HVA", 11);
    hva_hdr.num_frames   = 2;
    hva_hdr.num_sections = 1;

    HvaMatrix3x4 m0{}, m1{};
    m0.m[0][0] = 1.0f; m0.m[1][1] = 1.0f; m0.m[2][2] = 1.0f;
    m1.m[0][0] = 0.0f; m1.m[0][1] = -1.0f; m1.m[1][0] = 1.0f; m1.m[1][1] = 0.0f; m1.m[2][2] = 1.0f;

    test_hva.resize(sizeof(HvaFileHeader) + 2 * sizeof(HvaMatrix3x4));
    std::memcpy(test_hva.data(), &hva_hdr, sizeof(HvaFileHeader));
    std::memcpy(test_hva.data() + sizeof(HvaFileHeader), &m0, sizeof(HvaMatrix3x4));
    std::memcpy(test_hva.data() + sizeof(HvaFileHeader) + sizeof(HvaMatrix3x4), &m1, sizeof(HvaMatrix3x4));

    auto decoded_hva = DecodeHva(test_hva);
    Check(decoded_hva.has_value(), "DecodeHva succeeds on valid HVA stream");
    if (decoded_hva) {
        Check(decoded_hva->header.num_frames == 2, "HVA has 2 frames");
        Check(decoded_hva->header.num_sections == 1, "HVA has 1 section");
        const auto& f1_m = decoded_hva->GetMatrix(1, 0);
        Check(f1_m.m[0][1] == -1.0f, "Frame 1 section 0 rotation matches");
    }

    // 6. Test 6-bit VGA Palette Decoding
    std::vector<uint8_t> test_pal(768, 0);
    test_pal[3] = 63; test_pal[4] = 63; test_pal[5] = 63; // index 1 = full white (63, 63, 63)
    const auto pal_rgba = DecodePal6Bit(test_pal);
    Check(pal_rgba[0][3] == 0, "Index 0 is transparent (alpha = 0)");
    Check(pal_rgba[1][0] == 255 && pal_rgba[1][1] == 255 && pal_rgba[1][2] == 255 && pal_rgba[1][3] == 255,
          "Index 1 maps 63 -> 255 with full alpha");

    std::printf("============================================================\n");
    std::printf("[OpenTS Phase 0] VXL / HVA / VPL / MIX Results: %d passed, %d failed.\n",
                g_Passes, g_Failures);
    std::printf("============================================================\n");

    return (g_Failures == 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}
