// ============================================================================
// OpenTS Modernization - Westwood .MIX Archive, .VXL/.HVA, .VPL & .PAL Loader
// ============================================================================

#include "opents/gfx/mix_vxl_loader.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <fstream>
#include <iostream>

namespace opents::gfx {

namespace {

// Westwood CRC polynomial 0x04C11DB7 lookup table
constexpr std::array<uint32_t, 256> BuildCrcTable() noexcept {
    std::array<uint32_t, 256> table{};
    for (uint32_t i = 0; i < 256; ++i) {
        uint32_t crc = i;
        for (int j = 0; j < 8; ++j) {
            crc = (crc & 1) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
        }
        table[i] = crc;
    }
    return table;
}

// Westwood standard table (matches OpenTS CRC::_Table in crc.cpp)
const uint32_t kWestwoodTable[256] = {
    0x00000000L, 0x77073096L, 0xEE0E612CL, 0x990951BAL,
    0x076DC419L, 0x706AF48FL, 0xE963A535L, 0x9E6495A3L,
    0x0EDB8832L, 0x79DCB8A4L, 0xE0D5E91EL, 0x97D2D988L,
    0x09B64C2BL, 0x7EB17CBDL, 0xE7B82D07L, 0x90BF1D91L,
    0x1DB71064L, 0x6AB020F2L, 0xF3B97148L, 0x84BE41DEL,
    0x1ADAD47DL, 0x6DDDE4EBL, 0xF4D4B551L, 0x83D385C7L,
    0x136C9856L, 0x646BA8C0L, 0xFD62F97AL, 0x8A65C9ECL,
    0x14015C4FL, 0x63066CD9L, 0xFA0F3D63L, 0x8D080DF5L,
    0x3B6E20C8L, 0x4C69105EL, 0xD56041E4L, 0xA2677172L,
    0x3C03E4D1L, 0x4B04D447L, 0xD20D85FDL, 0xA50AB56BL,
    0x35B5A8FAL, 0x42B2986CL, 0xDBBBC9D6L, 0xACBCF940L,
    0x32D86CE3L, 0x45DF5C75L, 0xDCD60DCFL, 0xABD13D59L,
    0x26D930ACL, 0x51DE003AL, 0xC8D75180L, 0xBFD06116L,
    0x21B4F4B5L, 0x56B3C423L, 0xCFBA9599L, 0xB8BDA50FL,
    0x2802B89EL, 0x5F058808L, 0xC60CD9B2L, 0xB10BE924L,
    0x2F6F7C87L, 0x58684C11L, 0xC1611DABL, 0xB6662D3DL,
    0x76DC4190L, 0x01DB7106L, 0x98D220BCL, 0xEFD5102AL,
    0x71B18589L, 0x06B6B51FL, 0x9FBFE4A5L, 0xE8B8D433L,
    0x7807C9A2L, 0x0F00F934L, 0x9609A88EL, 0xE10E9818L,
    0x7F6A0DBBL, 0x086D3D2DL, 0x91646C97L, 0xE6635C01L,
    0x6B6B51F4L, 0x1C6C6162L, 0x856530D8L, 0xF262004EL,
    0x6C0695EDL, 0x1B01A57BL, 0x8208F4C1L, 0xF50FC457L,
    0x65B0D9C6L, 0x12B7E950L, 0x8BBEB8EAL, 0xFCB9887CL,
    0x62DD1DDFL, 0x15DA2D49L, 0x8CD37CF3L, 0xFBD44C65L,
    0x4DB26158L, 0x3AB551CEL, 0xA3BC0074L, 0xD4BB30E2L,
    0x4ADFA541L, 0x3DD895D7L, 0xA4D1C46DL, 0xD3D6F4FBL,
    0x4369E96AL, 0x346ED9FCL, 0xAD678846L, 0xDA60B8D0L,
    0x44042D73L, 0x33031DE5L, 0xAA0A4C5FL, 0xDD0D7CC9L,
    0x5005713CL, 0x270241AAL, 0xBE0B1010L, 0xC90C2086L,
    0x5768B525L, 0x206F85B3L, 0xB966D409L, 0xCE61E49FL,
    0x5EDEF90EL, 0x29D9C998L, 0xB0D09822L, 0xC7D7A8B4L,
    0x59B33D17L, 0x2EB40D81L, 0xB7BD5C3BL, 0xC0BA6CADL,
    0xEDB88320L, 0x9ABFB3B6L, 0x03B6E20CL, 0x74B1D29AL,
    0xEAD54739L, 0x9DD277AFL, 0x04DB2615L, 0x73DC1683L,
    0xE3630B12L, 0x94643B84L, 0x0D6D6A3EL, 0x7A6A5AA8L,
    0xE40ECF0BL, 0x9309FF9DL, 0x0A00AE27L, 0x7D079EB1L,
    0xF00F9344L, 0x8708A3D2L, 0x1E01F268L, 0x6906C2FEL,
    0xF762575DL, 0x806567CBL, 0x196C3671L, 0x6E6B06E7L,
    0xFED41B76L, 0x89D32BE0L, 0x10DA7A5AL, 0x67DD4ACCL,
    0xF9B9DF6FL, 0x8EBEEFF9L, 0x17B7BE43L, 0x60B08ED5L,
    0xD6D6A3E8L, 0xA1D1937EL, 0x38D8C2C4L, 0x4FDFF252L,
    0xD1BB67F1L, 0xA6BC5767L, 0x3FB506DDL, 0x48B2364BL,
    0xD80D2BD4L, 0xAF0A1B42L, 0x36034AF8L, 0x41047A6EL,
    0xDF60EFC3L, 0xA867DF55L, 0x31668EEFL, 0x4661BE79L,
    0xCB61B38AL, 0xBC66831CL, 0x256FD2A6L, 0x5268E230L,
    0xCC0C7795L, 0xBB0B4703L, 0x220216B9L, 0x5505262FL,
    0xC5BA3BBEL, 0xB2BD0B28L, 0x2BB45A92L, 0x5CB36A04L,
    0xC2D7FFA7L, 0xB5D0CF31L, 0x2CD99E8BL, 0x5BDEAE1DL,
    0x9B64C2B0L, 0xEC63F226L, 0x756AA39CL, 0x026D930AL,
    0x9C0906A9L, 0xEB0E363FL, 0x72076785L, 0x05005713L,
    0x95BF4A82L, 0xE2B87A14L, 0x7BB12BAEL, 0x0CB61B38L,
    0x92D28E9BL, 0xE5D5BE0DL, 0x7CDCEFB7L, 0x0BDBDF21L,
    0x86D3D2D4L, 0xF1D4E242L, 0x68DDB3F8L, 0x1FDA836EL,
    0x81BE16CDL, 0xF6B9265BL, 0x6FB077E1L, 0x18B74777L,
    0x88085AE6L, 0xFF0F6A70L, 0x66063BCAu, 0x11010B5CL,
    0x8F659EFFL, 0xF862AE69L, 0x616BFFD3L, 0x166CCF45L,
    0xA00AE278L, 0xD70DD2EEL, 0x4E048354L, 0x3903B3C2L,
    0xA7672661L, 0xD06016F7L, 0x4969474DL, 0x3E6E77DBL,
    0xAED16A4AL, 0xD9D65ADCL, 0x40DF0B66L, 0x37D83BF0L,
    0xA9BCAE53L, 0xDEBB9EC5L, 0x47B2CF7FL, 0x30B5FFE9L,
    0xBDBDF21CL, 0xCABAC28AL, 0x53B39330L, 0x24B4A3A6L,
    0xBAD03605L, 0xCDD70693L, 0x54DE5729L, 0x23D967BFL,
    0xB3667A2EL, 0xC4614AB8L, 0x5D681B02L, 0x2A6F2B94L,
    0xB40BBE37L, 0xC30C8EA1L, 0x5A05DF1BL, 0x2D02EF8DL
};

inline uint32_t MemoryCrc(const uint8_t* data, size_t length, uint32_t crc) noexcept {
    crc ^= 0xFFFFFFFFu;
    while (length--) {
        crc = kWestwoodTable[(crc ^ (*data++)) & 0xFFu] ^ ((crc >> 8) & 0x00FFFFFFu);
    }
    return crc ^ 0xFFFFFFFFu;
}

} // namespace

uint32_t CalculateWestwoodCrc(std::string_view filename) noexcept {
    // Convert to uppercase
    std::string upper;
    upper.reserve(filename.size());
    for (char c : filename) {
        upper.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    }

    // Westwood CRCEngine processes data in 4-byte chunks, then pads remainder:
    // StagingBuffer.Buffer[Index] = Index;
    // for (unsigned int i = Index + 1; i < 4; i++) StagingBuffer.Buffer[i] = StagingBuffer.Buffer[0];
    const size_t len = upper.size();
    const size_t whole_words = len / 4;
    uint32_t crc = 0;

    if (whole_words > 0) {
        crc = MemoryCrc(reinterpret_cast<const uint8_t*>(upper.data()), whole_words * 4, crc);
    }

    const size_t remainder = len % 4;
    if (remainder != 0) {
        uint8_t stage[4]{0, 0, 0, 0};
        for (size_t i = 0; i < remainder; ++i) {
            stage[i] = static_cast<uint8_t>(upper[whole_words * 4 + i]);
        }
        stage[remainder] = static_cast<uint8_t>(remainder);
        for (size_t i = remainder + 1; i < 4; ++i) {
            stage[i] = stage[0];
        }
        crc = MemoryCrc(stage, 4, crc);
    }

    return crc;
}

// ----------------------------------------------------------------------------
// MixArchive Implementation
// ----------------------------------------------------------------------------
bool MixArchive::OpenFromFile(const std::string& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) return false;

    const std::streamsize size = file.tellg();
    if (size <= 0) return false;

    file.seekg(0, std::ios::beg);
    storage_.resize(static_cast<size_t>(size));
    if (!file.read(reinterpret_cast<char*>(storage_.data()), size)) {
        storage_.clear();
        return false;
    }

    return OpenFromMemory(storage_, path);
}

bool MixArchive::OpenFromMemory(std::span<const uint8_t> memory, std::string name) {
    name_ = std::move(name);
    if (storage_.empty() || memory.data() != storage_.data()) {
        storage_.clear();
        external_data_ = memory;
    }
    entries_.clear();

    if (memory.size() < 6) return false;

    const uint8_t* ptr = memory.data();
    uint16_t first_short = 0;
    std::memcpy(&first_short, ptr, 2);

    uint16_t file_count = 0;
    uint32_t data_size = 0;
    size_t header_offset = 0;

    // Tiberian Sun MIX format: if first_short == 0, flags are present in high 16 bits
    if (first_short == 0) {
        if (memory.size() < 10) return false;
        uint16_t flags = 0;
        std::memcpy(&flags, ptr + 2, 2);
        std::memcpy(&file_count, ptr + 4, 2);
        std::memcpy(&data_size, ptr + 6, 4);
        header_offset = 10;

        // Flags: bit 1 (0x02) = encrypted header (uses Blowfish).
        // If encrypted, this reader only parses unencrypted archives or unencrypted sub-MIXes.
        if ((flags & 0x02u) != 0) {
            return false;
        }
    } else {
        // Classic unflagged Westwood MIX format: 2-byte count + 4-byte size
        file_count = first_short;
        std::memcpy(&data_size, ptr + 2, 4);
        header_offset = 6;
    }

    const size_t index_bytes = static_cast<size_t>(file_count) * 12u;
    if (memory.size() < header_offset + index_bytes) {
        return false;
    }

    data_start_offset_ = static_cast<uint32_t>(header_offset + index_bytes);

    const uint8_t* index_ptr = ptr + header_offset;
    for (uint16_t i = 0; i < file_count; ++i) {
        Entry e{};
        std::memcpy(&e.id, index_ptr + i * 12u, 4);
        std::memcpy(&e.offset, index_ptr + i * 12u + 4, 4);
        std::memcpy(&e.size, index_ptr + i * 12u + 8, 4);

        if (static_cast<size_t>(data_start_offset_ + e.offset + e.size) <= memory.size()) {
            entries_[e.id] = e;
        }
    }

    return !entries_.empty();
}

bool MixArchive::HasFile(std::string_view filename) const noexcept {
    return HasFile(CalculateWestwoodCrc(filename));
}

bool MixArchive::HasFile(uint32_t crc) const noexcept {
    return entries_.find(crc) != entries_.end();
}

std::span<const uint8_t> MixArchive::GetFileData(std::string_view filename) const noexcept {
    return GetFileData(CalculateWestwoodCrc(filename));
}

std::span<const uint8_t> MixArchive::GetFileData(uint32_t crc) const noexcept {
    auto it = entries_.find(crc);
    if (it == entries_.end()) return {};

    const Entry& e = it->second;
    const size_t abs_offset = static_cast<size_t>(data_start_offset_) + e.offset;
    const auto raw = GetRawSpan();
    if (abs_offset + e.size > raw.size()) return {};

    return raw.subspan(abs_offset, e.size);
}

// ----------------------------------------------------------------------------
// High-Level Decoders: .PAL, .VPL, .HVA, .VXL
// ----------------------------------------------------------------------------

std::array<std::array<uint8_t, 4>, 256> DecodePal6Bit(std::span<const uint8_t> pal_768_bytes) {
    std::array<std::array<uint8_t, 4>, 256> palette{};
    if (pal_768_bytes.size() < 768) return palette;

    for (size_t i = 0; i < 256; ++i) {
        VgaColor6Bit vga{
            pal_768_bytes[i * 3 + 0],
            pal_768_bytes[i * 3 + 1],
            pal_768_bytes[i * 3 + 2]
        };
        palette[i] = vga.ToRgba8(static_cast<uint8_t>(i));
    }
    return palette;
}

std::optional<DecodedVplTable> DecodeVpl(std::span<const uint8_t> vpl_bytes) {
    if (vpl_bytes.size() < sizeof(VplFile)) return std::nullopt;

    DecodedVplTable result{};
    std::memcpy(&result.file, vpl_bytes.data(), sizeof(VplFile));
    return result;
}

std::optional<DecodedHvaAnimation> DecodeHva(std::span<const uint8_t> hva_bytes) {
    if (hva_bytes.size() < sizeof(HvaFileHeader)) return std::nullopt;

    DecodedHvaAnimation anim{};
    std::memcpy(&anim.header, hva_bytes.data(), sizeof(HvaFileHeader));

    const size_t total_matrices = static_cast<size_t>(anim.header.num_frames) * anim.header.num_sections;
    const size_t required_bytes = sizeof(HvaFileHeader) + total_matrices * sizeof(HvaMatrix3x4);
    if (hva_bytes.size() < required_bytes) return std::nullopt;

    anim.matrices.resize(total_matrices);
    std::memcpy(anim.matrices.data(), hva_bytes.data() + sizeof(HvaFileHeader), total_matrices * sizeof(HvaMatrix3x4));
    return anim;
}

std::optional<DecodedVxlModel> DecodeVxl(std::span<const uint8_t> vxl_bytes) {
    if (vxl_bytes.size() < sizeof(VxlFileHeader)) return std::nullopt;

    DecodedVxlModel model{};
    std::memcpy(&model.header, vxl_bytes.data(), sizeof(VxlFileHeader));

    // Convert embedded palette
    for (size_t i = 0; i < 256; ++i) {
        model.palette_rgba8[i] = model.header.embedded_pal[i].ToRgba8(static_cast<uint8_t>(i));
    }

    const uint32_t limb_count = model.header.limb_count;
    if (limb_count == 0) return std::nullopt;

    // Offset layout:
    // Header: 802 bytes
    // Limb Headers: limb_count * 28 bytes
    // Limb Body Spans: model.header.body_size bytes
    // Limb Tailers: limb_count * 92 bytes
    const size_t limb_headers_offset = sizeof(VxlFileHeader);
    const size_t body_offset         = limb_headers_offset + static_cast<size_t>(limb_count) * sizeof(VxlLimbHeader);
    const size_t tailers_offset      = body_offset + model.header.body_size;

    if (vxl_bytes.size() < tailers_offset + static_cast<size_t>(limb_count) * sizeof(VxlLimbTailer)) {
        return std::nullopt;
    }

    model.limbs.resize(limb_count);

    for (uint32_t i = 0; i < limb_count; ++i) {
        DecodedVxlLimb& limb = model.limbs[i];
        limb.limb_index = i;

        // Parse Limb Header
        VxlLimbHeader limb_hdr{};
        std::memcpy(&limb_hdr, vxl_bytes.data() + limb_headers_offset + i * sizeof(VxlLimbHeader), sizeof(VxlLimbHeader));
        limb.limb_name = std::string(limb_hdr.limb_name, strnlen(limb_hdr.limb_name, 16));

        // Parse Limb Tailer
        std::memcpy(&limb.tailer, vxl_bytes.data() + tailers_offset + i * sizeof(VxlLimbTailer), sizeof(VxlLimbTailer));

        const uint8_t xs = limb.tailer.xsize;
        const uint8_t ys = limb.tailer.ysize;
        const uint8_t zs = limb.tailer.zsize;
        const size_t total_volume_voxels = static_cast<size_t>(xs) * ys * zs;

        // Allocate 3D volume texture: uint16_t (low 8 bits: color, high 8 bits: normal)
        limb.volume_3d_r8g8.assign(total_volume_voxels, 0u);

        const uint8_t* body_ptr = vxl_bytes.data() + body_offset;

        // Span start/end tables are int32_t offsets relative to body_ptr
        const int32_t* span_starts = reinterpret_cast<const int32_t*>(body_ptr + limb.tailer.span_start_offset);
        const int32_t* span_ends   = reinterpret_cast<const int32_t*>(body_ptr + limb.tailer.span_end_offset);

        // Decompress each (x, y) column into the 3D volume grid
        for (uint8_t y = 0; y < ys; ++y) {
            for (uint8_t x = 0; x < xs; ++x) {
                const size_t col_idx = static_cast<size_t>(x) + static_cast<size_t>(y) * xs;
                const int32_t start_off = span_starts[col_idx];
                const int32_t end_off   = span_ends[col_idx];

                if (start_off == -1 || end_off == -1 || start_off >= end_off) {
                    continue; // Empty column
                }

                const uint8_t* cur  = body_ptr + limb.tailer.span_data_offset + start_off;
                const uint8_t* stop = body_ptr + limb.tailer.span_data_offset + end_off;
                uint8_t z = 0;

                while (cur < stop && z < zs) {
                    const uint8_t skip_count  = *cur++;
                    const uint8_t voxel_count = *cur++;
                    z += skip_count;

                    for (uint8_t v = 0; v < voxel_count && z < zs; ++v) {
                        const uint8_t color_idx  = *cur++;
                        const uint8_t normal_idx = *cur++;

                        const size_t cell_idx = static_cast<size_t>(x) +
                                                static_cast<size_t>(y) * xs +
                                                static_cast<size_t>(z) * (static_cast<size_t>(xs) * ys);
                        limb.volume_3d_r8g8[cell_idx] = static_cast<uint16_t>(color_idx) | (static_cast<uint16_t>(normal_idx) << 8);
                        ++limb.total_voxels;
                        ++z;
                    }

                    // Westwood duplicate count byte
                    if (cur < stop) {
                        const uint8_t duplicate_count = *cur++;
                        (void)duplicate_count;
                    }
                }
            }
        }

        // Generate compact 8-byte GpuVoxelInstance array with 6-bit face culling & baked 3x3x3 AO
        for (uint8_t z = 0; z < zs; ++z) {
            for (uint8_t y = 0; y < ys; ++y) {
                for (uint8_t x = 0; x < xs; ++x) {
                    const uint16_t sample = limb.SampleVolume(x, y, z);
                    const uint8_t color_idx  = static_cast<uint8_t>(sample & 0xFFu);
                    const uint8_t normal_idx = static_cast<uint8_t>((sample >> 8u) & 0xFFu);

                    if (color_idx == 0) continue; // Empty voxel

                    // 6-bit face visibility mask:
                    // bit 0: +X, bit 1: -X, bit 2: +Y, bit 3: -Y, bit 4: +Z, bit 5: -Z
                    uint8_t face_mask = 0;
                    if (x + 1 >= xs || (limb.SampleVolume(x + 1, y, z) & 0xFFu) == 0) face_mask |= (1u << 0);
                    if (x == 0     || (limb.SampleVolume(x - 1, y, z) & 0xFFu) == 0) face_mask |= (1u << 1);
                    if (y + 1 >= ys || (limb.SampleVolume(x, y + 1, z) & 0xFFu) == 0) face_mask |= (1u << 2);
                    if (y == 0     || (limb.SampleVolume(x, y - 1, z) & 0xFFu) == 0) face_mask |= (1u << 3);
                    if (z + 1 >= zs || (limb.SampleVolume(x, y, z + 1) & 0xFFu) == 0) face_mask |= (1u << 4);
                    if (z == 0     || (limb.SampleVolume(x, y, z - 1) & 0xFFu) == 0) face_mask |= (1u << 5);

                    // Fully enclosed interior voxel?
                    if (face_mask == 0) {
                        ++limb.culled_interior_voxels;
                        continue; // Cull interior hidden voxel!
                    }

                    // Baked 3x3x3 neighborhood ambient occlusion (0 = heavily occluded, 255 = fully open)
                    uint32_t open_neighbors = 0;
                    uint32_t total_neighbors = 0;
                    for (int dz = -1; dz <= 1; ++dz) {
                        for (int dy = -1; dy <= 1; ++dy) {
                            for (int dx = -1; dx <= 1; ++dx) {
                                if (dx == 0 && dy == 0 && dz == 0) continue;
                                const int nx = static_cast<int>(x) + dx;
                                const int ny = static_cast<int>(y) + dy;
                                const int nz = static_cast<int>(z) + dz;
                                ++total_neighbors;
                                if (nx < 0 || nx >= xs || ny < 0 || ny >= ys || nz < 0 || nz >= zs ||
                                    (limb.SampleVolume(static_cast<uint8_t>(nx), static_cast<uint8_t>(ny), static_cast<uint8_t>(nz)) & 0xFFu) == 0) {
                                    ++open_neighbors;
                                }
                            }
                        }
                    }
                    const uint8_t ao = static_cast<uint8_t>((open_neighbors * 255u) / total_neighbors);

                    // Material flags: bit 0 = House remap (16..31), bit 1 = self-illuminated glow (240..254)
                    uint8_t mat_flags = 0;
                    if (color_idx >= 16u && color_idx <= 31u)   mat_flags |= 0x01u;
                    if (color_idx >= 240u && color_idx <= 254u) mat_flags |= 0x02u;

                    GpuVoxelInstance inst{};
                    inst.x = x;
                    inst.y = y;
                    inst.z = z;
                    inst.color_index       = color_idx;
                    inst.normal_index      = normal_idx;
                    inst.visible_face_mask = face_mask;
                    inst.ambient_occlusion = ao;
                    inst.material_flags    = mat_flags;

                    limb.gpu_instances.push_back(inst);
                    ++limb.visible_voxels;
                }
            }
        }
    }

    return model;
}

} // namespace opents::gfx
