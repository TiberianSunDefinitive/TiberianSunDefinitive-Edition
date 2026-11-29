// ============================================================================
// OpenTS Modernization - Westwood .MIX Archive, .VXL/.HVA, .VPL & .PAL Loader
// ============================================================================
#pragma once

#include "opents/gfx/opents_voxel_terrain_pipeline.hpp"

#include <cstdint>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>
#include <memory>
#include <span>
#include <unordered_map>
#include <optional>

namespace opents::gfx {

// ----------------------------------------------------------------------------
// Westwood CRC-32 for MIX Archives (Polynomial 0x04C11DB7)
// Matches Westwood's uppercase 4-byte padded CRC algorithm
// ----------------------------------------------------------------------------
[[nodiscard]] uint32_t CalculateWestwoodCrc(std::string_view filename) noexcept;

// ----------------------------------------------------------------------------
// Unencrypted & Nested Westwood MIX Archive Reader
// ----------------------------------------------------------------------------
class MixArchive {
public:
    MixArchive() = default;
    ~MixArchive() = default;

    [[nodiscard]] bool OpenFromFile(const std::string& path);
    [[nodiscard]] bool OpenFromMemory(std::span<const uint8_t> memory, std::string name = "");

    [[nodiscard]] bool HasFile(std::string_view filename) const noexcept;
    [[nodiscard]] bool HasFile(uint32_t crc) const noexcept;

    [[nodiscard]] std::span<const uint8_t> GetFileData(std::string_view filename) const noexcept;
    [[nodiscard]] std::span<const uint8_t> GetFileData(uint32_t crc) const noexcept;

    [[nodiscard]] size_t GetFileCount() const noexcept { return entries_.size(); }
    [[nodiscard]] const std::string& GetName() const noexcept { return name_; }

    struct Entry {
        uint32_t id{0};
        uint32_t offset{0};
        uint32_t size{0};
    };

    [[nodiscard]] const std::unordered_map<uint32_t, Entry>& GetEntries() const noexcept { return entries_; }

private:
    std::string name_;
    std::vector<uint8_t> storage_;
    std::span<const uint8_t> external_data_;
    std::unordered_map<uint32_t, Entry> entries_;
    uint32_t data_start_offset_{0};

    [[nodiscard]] std::span<const uint8_t> GetRawSpan() const noexcept {
        return storage_.empty() ? external_data_ : std::span<const uint8_t>(storage_);
    }
};

// ----------------------------------------------------------------------------
// Decoded VXL Limb with GPU Buffers
// ----------------------------------------------------------------------------
struct DecodedVxlLimb {
    std::string limb_name;
    uint32_t limb_index{0};
    VxlLimbTailer tailer{};

    // Compact GPU instance buffer (with interior culled faces & baked AO)
    std::vector<GpuVoxelInstance> gpu_instances;
    size_t total_voxels{0};
    size_t visible_voxels{0};
    size_t culled_interior_voxels{0};

    // Dense 3D volume texture: (xsize * ysize * zsize) * uint16_t (R8 = color, G8 = normal)
    std::vector<uint16_t> volume_3d_r8g8;

    [[nodiscard]] uint16_t SampleVolume(uint8_t x, uint8_t y, uint8_t z) const noexcept {
        if (x >= tailer.xsize || y >= tailer.ysize || z >= tailer.zsize) return 0;
        const size_t idx = static_cast<size_t>(x) +
                           static_cast<size_t>(y) * tailer.xsize +
                           static_cast<size_t>(z) * (static_cast<size_t>(tailer.xsize) * tailer.ysize);
        return volume_3d_r8g8[idx];
    }
};

struct DecodedVxlModel {
    VxlFileHeader header{};
    std::vector<DecodedVxlLimb> limbs;
    std::array<std::array<uint8_t, 4>, 256> palette_rgba8{};
};

// ----------------------------------------------------------------------------
// Decoded HVA Animation
// ----------------------------------------------------------------------------
struct DecodedHvaAnimation {
    HvaFileHeader header{};
    std::vector<HvaMatrix3x4> matrices; // num_frames * num_sections

    [[nodiscard]] const HvaMatrix3x4& GetMatrix(uint32_t frame, uint32_t section) const noexcept {
        const size_t idx = static_cast<size_t>(frame) * header.num_sections + section;
        return matrices[idx];
    }
};

// ----------------------------------------------------------------------------
// Decoded VPL Lookup Table
// ----------------------------------------------------------------------------
struct DecodedVplTable {
    VplFile file{};
};

// ----------------------------------------------------------------------------
// High-Level Asset Decoders
// ----------------------------------------------------------------------------
[[nodiscard]] std::optional<DecodedVxlModel> DecodeVxl(std::span<const uint8_t> vxl_bytes);
[[nodiscard]] std::optional<DecodedHvaAnimation> DecodeHva(std::span<const uint8_t> hva_bytes);
[[nodiscard]] std::optional<DecodedVplTable> DecodeVpl(std::span<const uint8_t> vpl_bytes);
[[nodiscard]] std::array<std::array<uint8_t, 4>, 256> DecodePal6Bit(std::span<const uint8_t> pal_768_bytes);

} // namespace opents::gfx
