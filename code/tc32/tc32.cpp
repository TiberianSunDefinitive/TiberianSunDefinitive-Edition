// ============================================================================
// OpenTS truecolor32 - implementation. See tc32.hpp and ..\DESIGN.md.
// ============================================================================
#include "tc32/tc32.hpp"
#include "zstdfile.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <numeric>
#include <string_view>

namespace tc32 {

namespace {

constexpr size_t kHeaderSize = 64;
constexpr size_t kFrameRecSize = 32;
constexpr size_t kMaxFrameRawBytes = 64u * 1024u * 1024u;

void Put16(std::vector<uint8_t>& v, size_t off, uint32_t x) {
    v[off] = (uint8_t)x;
    v[off + 1] = (uint8_t)(x >> 8);
}
void Put32(std::vector<uint8_t>& v, size_t off, uint32_t x) {
    for (int i = 0; i < 4; ++i) v[off + i] = (uint8_t)(x >> (8 * i));
}
uint32_t Get16(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }
uint32_t Get32(const uint8_t* p) { return Get16(p) | (Get16(p + 2) << 16); }

int Luma(const uint8_t* c) { return (299 * c[0] + 587 * c[1] + 114 * c[2]) / 1000; }

bool Fail(std::string& err, const char* msg) {
    err = msg;
    return false;
}

size_t Px(const Tc32Frame& f) { return (size_t)f.w * f.h; }

}  // namespace

// ------------------------------------------------------------------ CRC32 ---
// table[k][b]: byte b with k further bytes of zero behind it, so eight bytes are taken in at once.
static constexpr std::array<std::array<uint32_t, 256>, 8> CRC_TABLE = [] {
    std::array<std::array<uint32_t, 256>, 8> table{};
    for (uint32_t i = 0; i < 256; ++i) {
        uint32_t c = i;
        for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        table[0][i] = c;
    }
    for (size_t k = 1; k < 8; ++k) {
        for (size_t i = 0; i < 256; ++i) table[k][i] = table[0][table[k - 1][i] & 0xFF] ^ (table[k - 1][i] >> 8);
    }
    return table;
}();

uint32_t Crc32(const uint8_t* data, size_t size, uint32_t seed) {
    auto const& t = CRC_TABLE;
    uint32_t c = ~seed;
    for (; size >= 8; size -= 8, data += 8) {
        uint32_t low, high;
        std::memcpy(&low, data, 4);
        std::memcpy(&high, data + 4, 4);
        low ^= c;
        c = t[7][low & 0xFF] ^ t[6][(low >> 8) & 0xFF] ^ t[5][(low >> 16) & 0xFF] ^ t[4][low >> 24]
            ^ t[3][high & 0xFF] ^ t[2][(high >> 8) & 0xFF] ^ t[1][(high >> 16) & 0xFF] ^ t[0][high >> 24];
    }
    for (; size > 0; --size, ++data) c = t[0][(c ^ *data) & 0xFF] ^ (c >> 8);
    return ~c;
}

// ---------------------------------------------------------------- palette ---
bool Palette::LoadFromBytes(const std::vector<uint8_t>& b, bool bit_replicate) {
    if (b.size() < 768) return false;
    for (int i = 0; i < 256; ++i) {
        for (int c = 0; c < 3; ++c) {
            uint32_t v = b[(size_t)i * 3 + c] & 0x3F;
            rgb[i][c] = bit_replicate ? (uint8_t)((v << 2) | (v >> 4)) : (uint8_t)(v * 255 / 63);
        }
    }
    return true;
}

void HouseRamp::Build(const uint8_t colors16[16][3]) {
    // Index order, not luma order (DESIGN 5.3): palette index 16 is the lightest end (rank 15),
    // index 31 the darkest (rank 0). Independent of how a particular house palette's luma sorts.
    for (int k = 0; k < 16; ++k) {
        rank_of_input[k] = 15 - k;
        std::memcpy(ramp[15 - k], colors16[k], 3);
    }
    for (int y = 0; y < 256; ++y) {
        int pos = y * 15;  // units of 1/255 ramp step
        int i = pos / 255, f = pos % 255;
        for (int c = 0; c < 3; ++c) {
            if (i >= 15) lut[y][c] = ramp[15][c];
            else lut[y][c] = (uint8_t)((ramp[i][c] * (255 - f) + ramp[i + 1][c] * f + 127) / 255);
        }
    }
}
// -------------------------------------------------------------- legacy SHP ---
bool ShpFile::Parse(const std::vector<uint8_t>& d, std::string& err) {
    if (d.size() < 8) return Fail(err, "SHP too small");
    zero = (uint16_t)Get16(&d[0]);
    W = (uint16_t)Get16(&d[2]);
    H = (uint16_t)Get16(&d[4]);
    size_t n = Get16(&d[6]);
    if (8 + n * 24 > d.size()) return Fail(err, "SHP frame table out of range");
    frames.assign(n, ShpFrame());
    for (size_t i = 0; i < n; ++i) {
        const uint8_t* r = &d[8 + i * 24];
        ShpFrame& f = frames[i];
        f.x = (int16_t)Get16(r);
        f.y = (int16_t)Get16(r + 2);
        f.w = (uint16_t)Get16(r + 4);
        f.h = (uint16_t)Get16(r + 6);
        f.flags = Get32(r + 8);
        std::memcpy(f.radar, r + 12, 4);
        f.reserved = Get32(r + 16);
        uint32_t off = Get32(r + 20);
        f.pix.assign((size_t)f.w * f.h, 0);
        if (!f.w || !f.h || !off) continue;
        if (f.flags & 2) {
            size_t p = off;
            for (int row = 0; row < f.h; ++row) {
                if (p + 2 > d.size()) return Fail(err, "SHP RLE row header out of range");
                size_t len = Get16(&d[p]);
                size_t q = p + 2, end = p + len;
                if (len < 2 || end > d.size()) return Fail(err, "SHP RLE row length bad");
                int col = 0;
                while (q < end && col < f.w) {
                    uint8_t v = d[q++];
                    if (v == 0) {
                        if (q >= end) return Fail(err, "SHP RLE truncated run");
                        col += d[q++];
                    } else {
                        f.pix[(size_t)row * f.w + col] = v;
                        ++col;
                    }
                }
                p = end;
            }
        } else {
            if ((size_t)off + f.pix.size() > d.size()) return Fail(err, "SHP raw frame out of range");
            std::memcpy(f.pix.data(), &d[off], f.pix.size());
        }
    }
    return true;
}

std::vector<uint8_t> ShpFile::Serialize() const {
    size_t n = frames.size();
    std::vector<uint8_t> out(8 + 24 * n, 0);
    Put16(out, 0, zero);
    Put16(out, 2, W);
    Put16(out, 4, H);
    Put16(out, 6, (uint32_t)n);
    for (size_t i = 0; i < n; ++i) {
        const ShpFrame& f = frames[i];
        size_t rec = 8 + i * 24;
        Put16(out, rec, (uint16_t)f.x);
        Put16(out, rec + 2, (uint16_t)f.y);
        Put16(out, rec + 4, f.w);
        Put16(out, rec + 6, f.h);
        std::memcpy(&out[rec + 12], f.radar, 4);
        if (!f.w || !f.h) {
            Put32(out, rec + 8, 0);
            continue;  // res and offset stay 0 like the reference writer
        }
        uint32_t flags = f.flags ? f.flags : 1;
        while (out.size() % 8) out.push_back(0);
        uint32_t off = (uint32_t)out.size();
        if (flags & 2) {
            for (int row = 0; row < f.h; ++row) {
                std::vector<uint8_t> line;
                int col = 0;
                const uint8_t* rp = &f.pix[(size_t)row * f.w];
                while (col < f.w) {
                    if (rp[col] == 0) {
                        int cnt = 0;
                        while (col < f.w && rp[col] == 0 && cnt < 255) { ++cnt; ++col; }
                        line.push_back(0);
                        line.push_back((uint8_t)cnt);
                    } else {
                        line.push_back(rp[col++]);
                    }
                }
                size_t base = out.size();
                out.resize(base + 2 + line.size());
                Put16(out, base, (uint32_t)(line.size() + 2));
                std::memcpy(&out[base + 2], line.data(), line.size());
            }
        } else {
            out.insert(out.end(), f.pix.begin(), f.pix.end());
        }
        Put32(out, rec + 8, flags);
        Put32(out, rec + 16, f.reserved);
        Put32(out, rec + 20, off);
    }
    return out;
}

// ------------------------------------------------------------------ TC32 ---
size_t FrameRawBytes(const Tc32Frame& f) {
    const uint64_t px = uint64_t(f.w) * uint64_t(f.h);
    const uint64_t bpp = ((f.flags & FF_SHADOW) ? 1ull : 4ull)
        + ((f.flags & FF_HAS_ACCENT) ? 1ull : 0ull)
        + ((f.flags & FF_HAS_EMISSIVE) ? 1ull : 0ull)
        + ((f.flags & FF_HAS_LEGACY) ? 1ull : 0ull);
    const uint64_t total = px * bpp;
    if (total > std::numeric_limits<size_t>::max()) return std::numeric_limits<size_t>::max();
    return size_t(total);
}

std::vector<uint8_t> Tc32File::Serialize() const {
    size_t n = frames.size();
    std::vector<uint8_t> out(kHeaderSize + kFrameRecSize * n, 0);
    std::vector<uint8_t> raw, comp;
    for (size_t i = 0; i < n; ++i) {
        const Tc32Frame& f = frames[i];
        while (out.size() % 4) out.push_back(0);
        uint32_t off = (uint32_t)out.size();
        uint8_t written_comp = f.compression;
        if (f.compression == COMP_ZSTD) {
            raw.clear();
            const size_t raw_cap = ((f.flags & FF_SHADOW) ? f.alpha.size() : f.rgba.size())
                + ((f.flags & FF_HAS_ACCENT) ? f.accent.size() : 0)
                + ((f.flags & FF_HAS_EMISSIVE) ? f.emissive.size() : 0)
                + ((f.flags & FF_HAS_LEGACY) ? f.legacy.size() : 0);
            raw.reserve(raw_cap);
            if (f.flags & FF_SHADOW) raw.insert(raw.end(), f.alpha.begin(), f.alpha.end());
            else raw.insert(raw.end(), f.rgba.begin(), f.rgba.end());
            if (f.flags & FF_HAS_ACCENT) raw.insert(raw.end(), f.accent.begin(), f.accent.end());
            if (f.flags & FF_HAS_EMISSIVE) raw.insert(raw.end(), f.emissive.begin(), f.emissive.end());
            if (f.flags & FF_HAS_LEGACY) raw.insert(raw.end(), f.legacy.begin(), f.legacy.end());

            comp.clear();
            if (!raw.empty() && ZstdFile::Compress(raw.data(), raw.size(), comp, 6) && comp.size() < raw.size()) {
                out.insert(out.end(), comp.begin(), comp.end());
                written_comp = COMP_ZSTD;
            } else {
                out.insert(out.end(), raw.begin(), raw.end());
                written_comp = COMP_NONE;
            }
        } else {
            if (f.flags & FF_SHADOW) out.insert(out.end(), f.alpha.begin(), f.alpha.end());
            else out.insert(out.end(), f.rgba.begin(), f.rgba.end());
            if (f.flags & FF_HAS_ACCENT) out.insert(out.end(), f.accent.begin(), f.accent.end());
            if (f.flags & FF_HAS_EMISSIVE) out.insert(out.end(), f.emissive.begin(), f.emissive.end());
            if (f.flags & FF_HAS_LEGACY) out.insert(out.end(), f.legacy.begin(), f.legacy.end());
        }
        uint32_t size = (uint32_t)out.size() - off;
        size_t rec = kHeaderSize + i * kFrameRecSize;
        Put16(out, rec + 0, (uint16_t)f.x);
        Put16(out, rec + 2, (uint16_t)f.y);
        Put16(out, rec + 4, f.w);
        Put16(out, rec + 6, f.h);
        Put32(out, rec + 8, f.flags);
        Put32(out, rec + 12, off);
        Put32(out, rec + 16, size);
        out[rec + 20] = written_comp;
        Put16(out, rec + 22, (uint16_t)f.pivot_dx);
        Put16(out, rec + 24, (uint16_t)f.pivot_dy);
        Put16(out, rec + 26, f.legacy_flags);
        std::memcpy(&out[rec + 28], f.radar, 3);
    }
    std::memcpy(&out[0], "TC32", 4);
    Put16(out, 4, version);
    Put16(out, 6, (uint32_t)kHeaderSize);
    Put32(out, 8, flags);
    Put16(out, 12, canvas_w);
    Put16(out, 14, canvas_h);
    Put16(out, 16, (uint32_t)n);
    out[18] = scale;
    out[19] = shadow_index;
    Put32(out, 20, src_shp_crc32);
    std::memcpy(&out[24], palette_name, 16);
    Put32(out, 40, (uint32_t)kHeaderSize);
    Put32(out, 44, (uint32_t)(kHeaderSize + kFrameRecSize * n));
    Put32(out, 48, (uint32_t)out.size());
    Put32(out, 60, Crc32(out.data() + kHeaderSize, out.size() - kHeaderSize));
    return out;
}

bool Tc32File::Parse(const uint8_t* d, size_t size, std::string& err, std::vector<uint32_t>* offsets) {
    if (!d || size < kHeaderSize) return Fail(err, "TC32 too small");
    if (std::memcmp(d, "TC32", 4) != 0) return Fail(err, "TC32 bad magic");
    version = (uint16_t)Get16(d + 4);
    if (version != 1) return Fail(err, "TC32 unsupported version");
    if (Get16(d + 6) != kHeaderSize) return Fail(err, "TC32 bad header size");
    flags = Get32(d + 8);
    canvas_w = (uint16_t)Get16(d + 12);
    canvas_h = (uint16_t)Get16(d + 14);
    size_t n = Get16(d + 16);
    scale = d[18];
    shadow_index = d[19];
    src_shp_crc32 = Get32(d + 20);
    std::memcpy(palette_name, d + 24, 16);
    palette_name[15] = 0;
    uint32_t table_off = Get32(d + 40), data_off = Get32(d + 44), file_size = Get32(d + 48);
    if (file_size != size) return Fail(err, "TC32 file size mismatch (truncated?)");
    if (Get32(d + 60) != Crc32(d + kHeaderSize, size - kHeaderSize)) return Fail(err, "TC32 payload CRC mismatch");
    if (scale < 1 || scale > 4) return Fail(err, "TC32 bad scale");
    if (table_off < kHeaderSize || (size_t)table_off > size || n > (size - (size_t)table_off) / kFrameRecSize)
        return Fail(err, "TC32 frame table out of range");
    const size_t table_end = (size_t)table_off + n * kFrameRecSize;
    if ((size_t)data_off < table_end || (size_t)data_off > size) return Fail(err, "TC32 data offset out of range");
    frames.assign(n, Tc32Frame());
    if (offsets) offsets->assign(n, 0);
    constexpr size_t kMaxTotalRawBytes = 256ull * 1024ull * 1024ull;
    size_t total_disk = 0;
    size_t total_raw = 0;
    std::vector<std::pair<size_t, size_t>> spans;
    spans.reserve(n);
    std::vector<uint8_t> raw;
    for (size_t i = 0; i < n; ++i) {
        const uint8_t* r = d + table_off + i * kFrameRecSize;
        Tc32Frame& f = frames[i];
        f.x = (int16_t)Get16(r);
        f.y = (int16_t)Get16(r + 2);
        f.w = (uint16_t)Get16(r + 4);
        f.h = (uint16_t)Get16(r + 6);
        f.flags = Get32(r + 8);
        uint32_t off = Get32(r + 12), dsz = Get32(r + 16);
        f.compression = r[20];
        f.pivot_dx = (int16_t)Get16(r + 22);
        f.pivot_dy = (int16_t)Get16(r + 24);
        f.legacy_flags = (uint16_t)Get16(r + 26);
        std::memcpy(f.radar, r + 28, 3);
        if (!(f.flags & FF_PRESENT)) continue;
        if (f.compression != COMP_NONE && f.compression != COMP_ZSTD) return Fail(err, "TC32 unsupported compression");
        const size_t want = FrameRawBytes(f);
        if (want > kMaxFrameRawBytes) return Fail(err, "TC32 frame dimensions too large");
        if (want > kMaxTotalRawBytes - total_raw) return Fail(err, "TC32 aggregate decoded size too large");
        total_raw += want;
        if (f.compression == COMP_NONE) {
            if (dsz != want) return Fail(err, "TC32 frame data size inconsistent");
        } else {
            if (want == 0 || dsz == 0 || dsz > size) return Fail(err, "TC32 zstd frame size invalid");
        }
        if ((size_t)off < data_off || (size_t)off > size || (size_t)dsz > size - (size_t)off) return Fail(err, "TC32 frame data out of range");
        if ((size_t)dsz > size - total_disk) return Fail(err, "TC32 frames overlap");
        total_disk += dsz;
        spans.emplace_back((size_t)off, (size_t)off + (size_t)dsz);
        f.disk_size = dsz;
        if (offsets) (*offsets)[i] = off;
    }
    std::sort(spans.begin(), spans.end());
    for (size_t i = 1; i < spans.size(); ++i) {
        if (spans[i].first < spans[i - 1].second) return Fail(err, "TC32 frames overlap");
    }
    if (offsets) return true;
    for (size_t i = 0; i < n; ++i) {
        Tc32Frame& f = frames[i];
        if (!(f.flags & FF_PRESENT)) continue;
        const uint8_t* r = d + table_off + i * kFrameRecSize;
        const uint32_t off = Get32(r + 12);
        const uint32_t dsz = f.disk_size;
        const size_t want = FrameRawBytes(f);
        const uint8_t* p = d + off;
        if (f.compression == COMP_ZSTD) {
            raw.resize(want);
            if (!ZstdFile::Decompress_Exact(d + off, dsz, raw.data(), want)) {
                return Fail(err, "TC32 zstd frame decompression failed");
            }
            p = raw.data();
        }
        const size_t px = Px(f);
        if (f.flags & FF_SHADOW) { f.alpha.assign(p, p + px); p += px; }
        else { f.rgba.assign(p, p + px * 4); p += px * 4; }
        if (f.flags & FF_HAS_ACCENT) { f.accent.assign(p, p + px); p += px; }
        if (f.flags & FF_HAS_EMISSIVE) { f.emissive.assign(p, p + px); p += px; }
        if (f.flags & FF_HAS_LEGACY) { f.legacy.assign(p, p + px); p += px; }
    }
    return true;
}

bool Tc32File::SoftShadows() const {
    const std::string_view name(palette_name);
    return !name.ends_with("TEM.PAL") && !name.ends_with("SNO.PAL");
}

// -------------------------------------------------------------- conversion ---
bool ShpToTc32(const ShpFile& shp, const Palette& pal, const ConvertOptions& opt,
               uint32_t shp_crc, Tc32File& out, std::string& err) {
    out = Tc32File();
    out.canvas_w = shp.W;
    out.canvas_h = shp.H;
    out.scale = 1;
    out.src_shp_crc32 = shp_crc;
    std::strncpy(out.palette_name, opt.palette_name.c_str(), 15);
    if (opt.shadow_half) out.flags |= FL_SHADOW_HALF;
    if (opt.keep_legacy) out.flags |= FL_HAS_LEGACY;

    uint8_t house16[16][3];
    for (int k = 0; k < 16; ++k) std::memcpy(house16[k], pal.rgb[16 + k], 3);
    HouseRamp ramp;
    ramp.Build(house16);

    size_t n = shp.frames.size();
    std::map<int, int> shadow_hist;
    for (size_t i = 0; i < n; ++i) {
        const ShpFrame& s = shp.frames[i];
        Tc32Frame f;
        f.x = s.x; f.y = s.y; f.w = s.w; f.h = s.h;
        f.flags = FF_PRESENT;
        f.legacy_flags = (uint16_t)s.flags;
        std::memcpy(f.radar, s.radar, 3);
        size_t px = (size_t)s.w * s.h;
        bool shadow = opt.shadow_half && i >= n / 2;
        if (px) {
            if (shadow) {
                f.flags |= FF_SHADOW;
                f.alpha.resize(px);
                for (size_t p = 0; p < px; ++p) {
                    f.alpha[p] = s.pix[p] ? 255 : 0;
                    if (s.pix[p]) ++shadow_hist[s.pix[p]];
                }
            } else {
                f.rgba.assign(px * 4, 0);
                std::vector<uint8_t> acc(px, 0), emi(px, 0);
                bool any_acc = false, any_emi = false;
                for (size_t p = 0; p < px; ++p) {
                    uint8_t idx = s.pix[p];
                    if (!idx) continue;
                    uint8_t* o = &f.rgba[p * 4];
                    if (idx >= 16 && idx <= 31) {
                        int g = 17 * ramp.rank_of_input[idx - 16];
                        o[0] = o[1] = o[2] = (uint8_t)g;
                        acc[p] = 255;
                        any_acc = true;
                    } else {
                        std::memcpy(o, pal.rgb[idx], 3);
                    }
                    o[3] = 255;
                    if (opt.tint_immune_240_254 && idx >= 240 && idx <= 254) { emi[p] = 255; any_emi = true; }
                }
                if (any_acc) { f.flags |= FF_HAS_ACCENT; f.accent = std::move(acc); out.flags |= FL_ANY_ACCENT; }
                if (any_emi) { f.flags |= FF_HAS_EMISSIVE; f.emissive = std::move(emi); out.flags |= FL_ANY_EMISSIVE; }
            }
            if (opt.keep_legacy) { f.flags |= FF_HAS_LEGACY; f.legacy = s.pix; }
        }
        out.frames.push_back(std::move(f));
    }
    int best = 0, bestc = -1;
    for (auto& kv : shadow_hist) if (kv.second > bestc) { best = kv.first; bestc = kv.second; }
    out.shadow_index = (uint8_t)best;
    (void)err;
    return true;
}

bool Tc32ToShp(const Tc32File& tc, const Palette& pal, ShpFile& out, std::string& err) {
    out = ShpFile();
    out.W = tc.canvas_w;
    out.H = tc.canvas_h;
    if (tc.scale != 1) return Fail(err, "Tc32ToShp: scale != 1 needs a down-filter (not implemented)");

    uint8_t house16[16][3];
    for (int k = 0; k < 16; ++k) std::memcpy(house16[k], pal.rgb[16 + k], 3);
    HouseRamp ramp;
    ramp.Build(house16);
    int input_of_rank[16];
    for (int k = 0; k < 16; ++k) input_of_rank[ramp.rank_of_input[k]] = k;

    std::map<uint32_t, uint8_t> exact;
    for (int i = 255; i >= 1; --i) {
        if (i >= 16 && i <= 31) continue;
        exact[(uint32_t)pal.rgb[i][0] | ((uint32_t)pal.rgb[i][1] << 8) | ((uint32_t)pal.rgb[i][2] << 16)] = (uint8_t)i;
    }

    for (size_t i = 0; i < tc.frames.size(); ++i) {
        const Tc32Frame& f = tc.frames[i];
        if (!(f.flags & FF_PRESENT)) return Fail(err, "Tc32ToShp: frame without pixel data");
        ShpFrame s;
        s.x = f.x; s.y = f.y; s.w = f.w; s.h = f.h;
        s.flags = f.legacy_flags;
        std::memcpy(s.radar, f.radar, 3);
        size_t px = Px(f);
        s.pix.assign(px, 0);
        for (size_t p = 0; p < px; ++p) {
            if (f.flags & FF_HAS_LEGACY) { s.pix[p] = f.legacy[p]; continue; }
            if (f.flags & FF_SHADOW) { s.pix[p] = f.alpha[p] >= 128 ? tc.shadow_index : 0; continue; }
            const uint8_t* c = &f.rgba[p * 4];
            if (c[3] < 128) continue;
            if ((f.flags & FF_HAS_ACCENT) && f.accent[p] >= 128) {
                int rank = (Luma(c) + 8) / 17;
                s.pix[p] = (uint8_t)(16 + input_of_rank[std::min(rank, 15)]);
                continue;
            }
            auto it = exact.find((uint32_t)c[0] | ((uint32_t)c[1] << 8) | ((uint32_t)c[2] << 16));
            if (it != exact.end()) { s.pix[p] = it->second; continue; }
            int bi = 1, bd = 1 << 30;
            for (int k = 1; k < 256; ++k) {
                if (k >= 16 && k <= 31) continue;
                int dr = c[0] - pal.rgb[k][0], dg = c[1] - pal.rgb[k][1], db = c[2] - pal.rgb[k][2];
                int d = dr * dr + dg * dg + db * db;
                if (d < bd) { bd = d; bi = k; }
            }
            s.pix[p] = (uint8_t)bi;
        }
        out.frames.push_back(std::move(s));
    }
    return true;
}

// ------------------------------------------------------------------ render ---
Image RenderShpFrame(const ShpFile& shp, size_t frame, const Palette& pal, const uint8_t house16[16][3]) {
    Image img;
    img.Init(shp.W, shp.H);
    const ShpFrame& f = shp.frames.at(frame);
    for (int yy = 0; yy < f.h; ++yy)
        for (int xx = 0; xx < f.w; ++xx) {
            uint8_t idx = f.pix[(size_t)yy * f.w + xx];
            if (!idx) continue;
            int X = f.x + xx, Y = f.y + yy;
            if (X < 0 || Y < 0 || X >= img.w || Y >= img.h) continue;
            uint8_t* o = &img.rgba[((size_t)Y * img.w + X) * 4];
            const uint8_t* c = (idx >= 16 && idx <= 31) ? house16[idx - 16] : pal.rgb[idx];
            o[0] = c[0]; o[1] = c[1]; o[2] = c[2]; o[3] = 255;
        }
    return img;
}

Image RenderTc32Frame(const Tc32File& tc, size_t frame, const HouseRamp& ramp) {
    Image img;
    int s = tc.scale;
    img.Init(tc.canvas_w * s, tc.canvas_h * s);
    const Tc32Frame& f = tc.frames.at(frame);
    if (!(f.flags & FF_PRESENT) || (f.flags & FF_SHADOW)) return img;
    for (int yy = 0; yy < f.h; ++yy)
        for (int xx = 0; xx < f.w; ++xx) {
            size_t p = (size_t)yy * f.w + xx;
            const uint8_t* c = &f.rgba[p * 4];
            if (!c[3]) continue;
            int X = f.x + xx, Y = f.y + yy;
            if (X < 0 || Y < 0 || X >= img.w || Y >= img.h) continue;
            uint8_t* o = &img.rgba[((size_t)Y * img.w + X) * 4];
            int a = (f.flags & FF_HAS_ACCENT) ? f.accent[p] : 0;
            if (a) {
                const uint8_t* h = ramp.lut[Luma(c)];
                for (int k = 0; k < 3; ++k) o[k] = (uint8_t)((c[k] * (255 - a) + h[k] * a + 127) / 255);
            } else {
                std::memcpy(o, c, 3);
            }
            o[3] = c[3];
        }
    return img;
}

// ---------------------------------------------------------------- PNG out ---
bool WritePng(const std::string& path, const Image& img) {
    std::vector<uint8_t> raw;
    raw.reserve((size_t)(img.w * 4 + 1) * img.h);
    for (int y = 0; y < img.h; ++y) {
        raw.push_back(0);
        raw.insert(raw.end(), img.rgba.begin() + (size_t)y * img.w * 4, img.rgba.begin() + (size_t)(y + 1) * img.w * 4);
    }
    std::vector<uint8_t> z = {0x78, 0x01};
    size_t pos = 0;
    do {
        size_t chunk = std::min<size_t>(65535, raw.size() - pos);
        bool last = pos + chunk >= raw.size();
        z.push_back(last ? 1 : 0);
        z.push_back((uint8_t)chunk); z.push_back((uint8_t)(chunk >> 8));
        z.push_back((uint8_t)~chunk); z.push_back((uint8_t)(~chunk >> 8));
        z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + chunk);
        pos += chunk;
    } while (pos < raw.size());
    uint32_t a = 1, b = 0;
    for (uint8_t v : raw) { a = (a + v) % 65521; b = (b + a) % 65521; }
    uint32_t ad = (b << 16) | a;
    for (int i = 3; i >= 0; --i) z.push_back((uint8_t)(ad >> (8 * i)));

    std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    auto chunk = [&](const char* type, const std::vector<uint8_t>& data) {
        for (int i = 3; i >= 0; --i) out.push_back((uint8_t)((uint32_t)data.size() >> (8 * i)));
        size_t start = out.size();
        out.insert(out.end(), type, type + 4);
        out.insert(out.end(), data.begin(), data.end());
        uint32_t c = Crc32(out.data() + start, out.size() - start);
        for (int i = 3; i >= 0; --i) out.push_back((uint8_t)(c >> (8 * i)));
    };
    std::vector<uint8_t> ihdr(13, 0);
    for (int i = 0; i < 4; ++i) { ihdr[i] = (uint8_t)((uint32_t)img.w >> (24 - 8 * i)); ihdr[4 + i] = (uint8_t)((uint32_t)img.h >> (24 - 8 * i)); }
    ihdr[8] = 8; ihdr[9] = 6;
    chunk("IHDR", ihdr);
    chunk("IDAT", z);
    chunk("IEND", {});
    return WriteFile(path, out);
}

bool ReadFile(const std::string& path, std::vector<uint8_t>& out) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    out.resize(n > 0 ? (size_t)n : 0);
    size_t got = out.empty() ? 0 : std::fread(out.data(), 1, out.size(), f);
    std::fclose(f);
    return got == out.size();
}

bool WriteFile(const std::string& path, const std::vector<uint8_t>& data) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    size_t put = data.empty() ? 0 : std::fwrite(data.data(), 1, data.size(), f);
    std::fclose(f);
    return put == data.size();
}

}  // namespace tc32

