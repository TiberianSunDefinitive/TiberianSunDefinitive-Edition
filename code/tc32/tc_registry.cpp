#include "tc32/tc_registry.hpp"

#include <cctype>
#include <cstring>

namespace tc32 {

static int FloorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
static int CeilDiv(int a, int b) { return -FloorDiv(-a, b); }

const TcFrameRT* TcSprite::GetFrame(int i) const {
    if (i < 0 || i >= (int)file.frames.size()) return nullptr;
    if (frames_.empty()) { frames_.resize(file.frames.size()); built_.assign(file.frames.size(), 0); }
    if (!built_[i]) Build(i);
    return &frames_[i];
}

void TcSprite::Build(int i) const {
    built_[i] = 1;
    const Tc32Frame& f = file.frames[i];
    TcFrameRT& o = frames_[i];
    o = TcFrameRT();
    if (!(f.flags & FF_PRESENT)) return;  // legacy fallback
    o.present = true;
    o.shadow = (f.flags & FF_SHADOW) != 0;
    const int s = file.scale;
    if (f.w == 0 || f.h == 0) return;
    const bool has_acc = (f.flags & FF_HAS_ACCENT) != 0, has_emi = (f.flags & FF_HAS_EMISSIVE) != 0;

    auto texel_at = [&](int tx, int ty, int& r, int& g, int& b, int& a, int& acc, int& emi) {
        size_t p = (size_t)ty * f.w + tx;
        if (o.shadow) { r = g = b = 0; a = f.alpha[p]; acc = emi = 0; return; }
        r = f.rgba[p * 4]; g = f.rgba[p * 4 + 1]; b = f.rgba[p * 4 + 2]; a = f.rgba[p * 4 + 3];
        acc = has_acc ? f.accent[p] : 0;
        emi = has_emi ? f.emissive[p] : 0;
    };

    int px = FloorDiv(f.x + f.pivot_dx, s), py = FloorDiv(f.y + f.pivot_dy, s);
    int lx0 = FloorDiv(f.x, s), ly0 = FloorDiv(f.y, s);
    int lx1 = CeilDiv(f.x + f.w, s), ly1 = CeilDiv(f.y + f.h, s);
    o.x = px;
    o.y = py;
    o.w = lx1 - lx0;
    o.h = ly1 - ly0;
    o.source = &f;
    o.file = &file;
    o.scale = s;
    o.source_dx = f.x - lx0 * s;
    o.source_dy = f.y - ly0 * s;
    o.texels.assign((size_t)o.w * o.h, TcTexel());
    for (int y = 0; y < o.h; ++y)
        for (int x = 0; x < o.w; ++x) {
            long sr = 0, sg = 0, sb = 0, sa = 0, sacc = 0, semi = 0;
            for (int dy = 0; dy < s; ++dy)
                for (int dx = 0; dx < s; ++dx) {
                    int tx = (lx0 + x) * s + dx - f.x, ty = (ly0 + y) * s + dy - f.y;
                    if (tx < 0 || ty < 0 || tx >= f.w || ty >= f.h) continue;
                    int r, g, b, a, acc, emi;
                    texel_at(tx, ty, r, g, b, a, acc, emi);
                    sr += (long)r * a; sg += (long)g * a; sb += (long)b * a; sa += a;
                    sacc += (long)acc * a; semi += (long)emi * a;
                }
            TcTexel& t = o.texels[(size_t)y * o.w + x];
            if (sa == 0) continue;
            t.r = (uint8_t)((sr + sa / 2) / sa);
            t.g = (uint8_t)((sg + sa / 2) / sa);
            t.b = (uint8_t)((sb + sa / 2) / sa);
            t.a = (uint8_t)((sa + (s * s) / 2) / (s * s));
            t.accent = (uint8_t)((sacc + sa / 2) / sa);
            t.emissive = (uint8_t)((semi + sa / 2) / sa);
            if (t.a != 0 && t.a != 255) o.partial_alpha = true;
        }
}

TcRegistry& TcRegistry::Instance() {
    static TcRegistry inst;
    return inst;
}

void TcRegistry::ResetForTests() {
    any_ = false; loaded_ = rejected_ = 0; last_message_.clear(); seen_.clear(); sprites_.clear();
}

const TcSprite* TcRegistry::Find(const void* shp_mem) const {
    if (!any_) return nullptr;
    auto it = seen_.find(shp_mem);
    if (it == seen_.end() || it->second < 0) return nullptr;
    return sprites_[it->second].get();
}

void TcRegistry::OnShpRetrieved(const char* filename, const void* shp_mem) {
    if (!reader_ || !filename || !shp_mem) return;
    if (seen_.find(shp_mem) != seen_.end()) return;  // hot path: already decided for this pointer
    seen_[shp_mem] = -1;

    std::string name(filename);
    size_t dot = name.rfind('.');
    if (dot == std::string::npos || name.size() - dot != 4) return;
    std::string ext = name.substr(dot + 1);
    for (char& c : ext) c = (char)std::toupper((unsigned char)c);
    if (ext != "SHP") return;
    std::string side = name.substr(0, dot) + ".TC32";

    std::vector<uint8_t> bytes;
    if (!reader_(side.c_str(), bytes)) return;  // no sidecar: perfectly normal

    auto sp = std::make_unique<TcSprite>();
    std::string err;
    if (!sp->file.Parse(bytes.data(), bytes.size(), err)) {
        ++rejected_; last_message_ = side + ": " + err; return;
    }
    const short* hdr = (const short*)shp_mem;  // ShapeSet: Flags, Width, Height, Count
    if (sp->file.canvas_w != hdr[1] || sp->file.canvas_h != hdr[2] || (int)sp->file.frames.size() != hdr[3]) {
        ++rejected_; last_message_ = side + ": canvas/frame count does not match the SHP"; return;
    }
    sp->name = side;
    seen_[shp_mem] = (int)sprites_.size();
    sprites_.push_back(std::move(sp));
    any_ = true;
    ++loaded_;
    last_message_ = side + ": loaded";
}

}  // namespace tc32
