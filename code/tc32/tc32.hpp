// ============================================================================
// OpenTS truecolor32 - RGBA sidecar (.TC32) data structures, loader, writer,
// SHP <-> TC32 converter and PNG preview. Standalone (no engine dependencies).
// Format specification: ..\..\DESIGN.md section 5.
// ============================================================================
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace tc32 {

uint32_t Crc32(const uint8_t* data, size_t size, uint32_t seed = 0);

// ---------------------------------------------------------------- palette ---
struct Palette {
    uint8_t rgb[256][3] = {};
    // 768-byte .PAL (6-bit VGA values). expand: true = (x<<2)|(x>>4), false = x*255/63.
    bool LoadFromBytes(const std::vector<uint8_t>& bytes, bool bit_replicate = true);
};

// 16-colour house ramp, sorted by luma, darkest first, as 256-entry lut by luma.
struct HouseRamp {
    uint8_t ramp[16][3] = {};
    uint8_t lut[256][3] = {};  // lut[Y] = interpolated ramp colour at luma Y
    // Builds from the 16 colours of palette indices 16..31 in index order (index 16 = lightest end).
    void Build(const uint8_t colors16[16][3]);
    // Rank (0 = darkest) of input colour index k after sorting.
    int rank_of_input[16] = {};
};

// -------------------------------------------------------------- legacy SHP ---
struct ShpFrame {
    int16_t x = 0, y = 0;
    uint16_t w = 0, h = 0;
    uint32_t flags = 0;       // bit0 transparent, bit1 RLE
    uint8_t radar[4] = {};    // r,g,b,a as stored
    uint32_t reserved = 0;    // the 'res' dword of the 24 byte record
    std::vector<uint8_t> pix; // w*h palette indices, 0 = transparent
};

struct ShpFile {
    uint16_t zero = 0, W = 0, H = 0;
    std::vector<ShpFrame> frames;
    bool Parse(const std::vector<uint8_t>& bytes, std::string& err);
    std::vector<uint8_t> Serialize() const;
};

// ------------------------------------------------------------------- TC32 ---
enum FrameFlags : uint32_t {
    FF_PRESENT = 1u << 0,
    FF_SHADOW = 1u << 1,
    FF_HAS_ACCENT = 1u << 2,
    FF_HAS_EMISSIVE = 1u << 3,
    FF_PARTIAL_ALPHA = 1u << 4,
    FF_HAS_LEGACY = 1u << 5,
    FF_PANES = 1u << 6,        // The emissive plane marks lit window panes, whose colour shows the glass dark (gpumaterial.h GpuWindowLook).
    FF_NEON = 1u << 7,         // Pure true-color neon emissive plane: keeps exact RGB and spawns colored spill lamps.
};
enum FileFlags : uint32_t {
    FL_ANY_ACCENT = 1u << 0,
    FL_ANY_EMISSIVE = 1u << 1,
    FL_SHADOW_HALF = 1u << 2,
    FL_HAS_LEGACY = 1u << 3,
    FL_ANY_PANES = 1u << 4,
    FL_ANY_NEON = 1u << 5,
};
enum Compression : uint8_t {
    COMP_NONE = 0,
    COMP_ZSTD = 1,
};

struct Tc32Frame {
    int16_t x = 0, y = 0;          // crop origin in texels
    uint16_t w = 0, h = 0;         // crop size in texels
    uint32_t flags = 0;            // FrameFlags
    uint8_t compression = COMP_NONE;
    uint32_t disk_size = 0;        // on-disk payload byte size from frame record +16
    int16_t pivot_dx = 0, pivot_dy = 0;
    uint16_t legacy_flags = 0;
    uint8_t radar[3] = {};
    std::vector<uint8_t> rgba;     // w*h*4 (non-shadow)
    std::vector<uint8_t> alpha;    // w*h   (shadow frames only)
    std::vector<uint8_t> accent;   // w*h
    std::vector<uint8_t> emissive; // w*h
    std::vector<uint8_t> legacy;   // w*h
};

size_t FrameRawBytes(const Tc32Frame& f);

struct Tc32File {
    uint16_t version = 1;
    uint32_t flags = 0;
    uint16_t canvas_w = 0, canvas_h = 0;
    uint8_t scale = 1;
    uint8_t shadow_index = 0;
    uint32_t src_shp_crc32 = 0;
    char palette_name[16] = {};
    std::vector<Tc32Frame> frames;

    // With offsets, validate the whole file but leave pixel planes on disk for the runtime.
    bool Parse(const uint8_t* data, size_t size, std::string& err, std::vector<uint32_t>* offsets = nullptr);
    std::vector<uint8_t> Serialize() const;
    // Whether the alpha of a shadow frame is the strength of the shadow. It is not in the art made for the palettes of Temperate
    // and Snow: there a solid shadow is 128 in one file and 255 in the next, and every texel above zero stands for all of it.
    bool SoftShadows() const;
};

// -------------------------------------------------------------- conversion ---
struct ConvertOptions {
    bool shadow_half = false;       // frames N/2..N-1 are shadows
    bool keep_legacy = true;        // store the original indices
    bool tint_immune_240_254 = true;  // indices 240..254 are untinted in house converters (scheme.cpp _indexes): emissive plane = 255
    std::string palette_name = "UNITTEM.PAL";
};

bool ShpToTc32(const ShpFile& shp, const Palette& pal, const ConvertOptions& opt,
               uint32_t shp_crc, Tc32File& out, std::string& err);

// Reverse. Uses the legacy plane when present, otherwise inverse palette lookup.
bool Tc32ToShp(const Tc32File& tc, const Palette& pal, ShpFile& out, std::string& err);

// ------------------------------------------------------------------ render ---
// RGBA canvas (canvas_w*scale x canvas_h*scale for TC32; W x H for SHP), straight alpha.
struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
    void Init(int width, int height) { w = width; h = height; rgba.assign((size_t)w * h * 4, 0); }
};

// Legacy drawing: indices 16..31 take house16[idx-16] directly (what a house converter does).
Image RenderShpFrame(const ShpFile& shp, size_t frame, const Palette& pal, const uint8_t house16[16][3]);
// TC32 drawing: accent pixels use the luma-sorted ramp (DESIGN 5.3).
Image RenderTc32Frame(const Tc32File& tc, size_t frame, const HouseRamp& ramp);

// ---------------------------------------------------------------- PNG out ---
bool WritePng(const std::string& path, const Image& img);

// File helpers
bool ReadFile(const std::string& path, std::vector<uint8_t>& out);
bool WriteFile(const std::string& path, const std::vector<uint8_t>& data);

}  // namespace tc32

