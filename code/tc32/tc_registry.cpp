#include "tc32/tc_registry.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>

namespace tc32 {

static int FloorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
static int CeilDiv(int a, int b) { return -FloorDiv(-a, b); }

// Is the rim of a shadow narrow: fewer than 1.5 half dark texels for each step over half its strength, along both axes?
static bool HasNarrowRim(const TcFrameRT& f) {
    int most = 0;
    for (const TcTexel& t : f.texels) most = std::max(most, (int)t.a);
    if (most == 0) return false;
    auto strength = [&](int x, int y) { return (x < 0 || y < 0 || x >= f.w || y >= f.h) ? 0 : (int)f.texels[(size_t)y * f.w + x].a; };
    long steps = 0, half = 0;
    for (int y = 0; y <= f.h; ++y)
        for (int x = 0; x <= f.w; ++x) {
            const int a = strength(x, y);
            const bool dark = a * 2 >= most;
            steps += (dark != (strength(x - 1, y) * 2 >= most)) + (dark != (strength(x, y - 1) * 2 >= most));
            half += a * 100 > most * 15 && a * 100 < most * 85;
        }
    return half * 2 < steps * 3;
}

const TcFrameRT* TcSprite::GetFrame(int i) const {
    if (i < 0 || i >= (int)file.frames.size()) return nullptr;
    if (frames_.empty()) { frames_.resize(file.frames.size()); built_.assign(file.frames.size(), 0); }
    if (!built_[i]) Build(i);
    return &frames_[i];
}

const TcFrameRT* TcSprite::GetFrameScaled(int i, int target_scale, int* out_scale) const {
    if (out_scale) *out_scale = 1;
    if (i < 0 || i >= (int)file.frames.size()) return nullptr;
    const int s = (int)file.scale;
    int eff = 1;
    if (target_scale >= 4 && s >= 4 && (s % 4) == 0) {
        eff = 4;
    } else if (target_scale >= 2 && s >= 2 && (s % 2) == 0) {
        eff = 2;
    }
    if (eff == 1) {
        return GetFrame(i);
    }
    if (out_scale) *out_scale = eff;
    std::vector<TcFrameRT>& vec = (eff == 4) ? frames_4x_ : frames_2x_;
    std::vector<char>& blt = (eff == 4) ? built_4x_ : built_2x_;
    if (vec.empty()) { vec.resize(file.frames.size()); blt.assign(file.frames.size(), 0); }
    if (!blt[i]) BuildScaled(i, eff, vec, blt);
    return &vec[i];
}

void TcSprite::Build(int i) const {
    BuildScaled(i, 1, frames_, built_);
}

void TcSprite::BuildScaled(int i, int eff_scale, std::vector<TcFrameRT>& dst_frames, std::vector<char>& dst_built) const {
    dst_built[i] = 1;
    const Tc32Frame& f = file.frames[i];
    TcFrameRT& o = dst_frames[i];
    o = TcFrameRT();
    if (!(f.flags & FF_PRESENT)) return;  // legacy fallback
    o.present = true;
    o.shadow = (f.flags & FF_SHADOW) != 0;
    const int s = file.scale;
    if (f.w == 0 || f.h == 0 || s <= 0 || eff_scale <= 0 || (s % eff_scale) != 0) return;
    const int div = s / eff_scale;
    const bool has_acc = (f.flags & FF_HAS_ACCENT) != 0, has_emi = (f.flags & FF_HAS_EMISSIVE) != 0;
    const bool hard_shadow = o.shadow && !file.SoftShadows();
    o.panes = has_emi && (f.flags & FF_PANES) != 0;
    o.neon = has_emi && (f.flags & FF_NEON) != 0;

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
    o.w = (lx1 - lx0) * eff_scale;
    o.h = (ly1 - ly0) * eff_scale;
    o.source = &f;
    o.file = &file;
    o.scale = s;
    o.source_dx = f.x - lx0 * s;
    o.source_dy = f.y - ly0 * s;
    o.texels.assign((size_t)o.w * o.h, TcTexel());
    const long area = (long)div * div;
    for (int y = 0; y < o.h; ++y)
        for (int x = 0; x < o.w; ++x) {
            long sr = 0, sg = 0, sb = 0, sa = 0, sacc = 0, semi = 0;
            for (int dy = 0; dy < div; ++dy)
                for (int dx = 0; dx < div; ++dx) {
                    int tx = lx0 * s + x * div + dx - f.x, ty = ly0 * s + y * div + dy - f.y;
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
            t.a = (uint8_t)((sa + area / 2) / area);
            if (o.shadow) t.r = t.a;
            if (hard_shadow && t.a != 0) t.a = 255;
            t.accent = (uint8_t)((sacc + sa / 2) / sa);
            t.emissive = (uint8_t)((semi + sa / 2) / sa);
            if (t.a != 0 && t.a != 255) o.partial_alpha = true;
        }
    o.narrow_rim = o.shadow && !hard_shadow && eff_scale == 1 && HasNarrowRim(o);
}

TcRegistry& TcRegistry::Instance() {
    // Never destroyed: the game gives its art back at exit, when the statics of this file are gone.
    static TcRegistry& inst = *new TcRegistry;
    return inst;
}

void TcRegistry::ResetForTests() {
    loaded_ = rejected_ = 0; last_message_.clear(); last_rejection_.clear();
    entries_.clear(); plain_files_.clear(); dropped_.clear(); refused_.clear(); hd_files_.clear(); sprites_.clear(); wearer_.reset();
    kept_theater_ = NOT_YET;
    kept_hd_ = true;
}

static bool SameName(const char* a, const char* b) {
    while (*a != '\0' && std::toupper((unsigned char)*a) == std::toupper((unsigned char)*b)) { ++a; ++b; }
    return *a == *b;
}

static std::string Upper(std::string text) {
    for (char& c : text) c = (char)std::toupper((unsigned char)c);
    return text;
}

// "e1.shp" -> "E1", what its plain sidecars are named after; empty for anything that is not an SHP.
static std::string StemOf(const std::string& file) {
    const size_t dot = file.rfind('.');
    if (dot == std::string::npos || !SameName(file.c_str() + dot, ".SHP")) return std::string();
    return Upper(file.substr(0, dot));
}

const TcRegistry::Entry* TcRegistry::Settled(const void* shp_mem) {
    auto it = entries_.find(shp_mem);
    if (it == entries_.end()) return nullptr;
    if (!it->second.settled) Settle(it->second, shp_mem);
    return &it->second;
}

const TcSprite* TcRegistry::Find(const void* shp_mem, bool hd, int theater, int form) {
    auto it = entries_.find(shp_mem);
    if (it == entries_.end()) return nullptr;
    Entry& e = it->second;
    if (hd && e.theater != theater) BindHd(e, shp_mem, theater);
    if (hd && e.hd >= 0) {
        const int further = form > 0 ? form % (1 + (int)e.forms.size()) : 0;
        return sprites_[further > 0 ? e.forms[further - 1] : e.hd].get();
    }
    if (!e.settled) Settle(e, shp_mem);
    if (!e.looks) return nullptr;
    return e.looks->sprites[wearer_ ? LookOf(*wearer_, e.Count()) : 0].get();
}

int TcRegistry::Looks(const void* shp_mem) {
    const Entry* const e = Settled(shp_mem);
    return e ? e->Count() : 0;
}

int TcRegistry::LookFileOf(const void* shp_mem, uint32_t object) {
    const Entry* const e = Settled(shp_mem);
    if (!e || !e->looks) return 0;
    return e->looks->sprites[LookOf(object, e->Count())]->look;
}

void TcRegistry::KeepFirstLook(const void* shp_mem) {
    auto it = entries_.find(shp_mem);
    if (it != entries_.end()) it->second.first_only = true;
}

void TcRegistry::Settle(Entry& e, const void* shp_mem) {
    e.settled = true;
    e.looks = nullptr;
    const std::string stem = StemOf(e.file);
    if (stem.empty() || !reader_ || refused_.count(StemOf(e.name)) != 0) return;
    LookFiles& looks = ReadFirst(stem, e.mixed);
    if (looks.sprites.empty() || !Fits(*looks.sprites[0], looks.sprites[0]->name, shp_mem)) return;
    if (!looks.searched) ReadFurther(stem, e.mixed, looks);
    e.looks = &looks;
}

TcRegistry::LookFiles& TcRegistry::ReadFirst(const std::string& stem, bool mixed) {
    // A file missing beside the exe may still be in a MIX file.
    auto const [it, is_new] = plain_files_.try_emplace(mixed ? stem + "|" : stem);
    LookFiles& looks = it->second;
    if (is_new) {
        bool found = false;
        reading_mixed_ = mixed;
        std::unique_ptr<TcSprite> sp = Load(reader_, LookFile(stem, 0), found);
        reading_mixed_ = false;
        if (sp) looks.sprites.push_back(std::move(sp));
    }
    return looks;
}

// Counted up to the first file that is not there; one that does not fit is only left out. It may be no mistake:
// GAWEAP_2.TC32 is the picture of GAWEAP_2.SHP, not a look of GAWEAP.SHP. A further look has to be made against the same
// SHP as the first.
void TcRegistry::ReadFurther(const std::string& stem, bool mixed, LookFiles& looks) {
    looks.searched = true;
    const TcSprite& first = *looks.sprites[0];
    for (int look = 1; look < kMaxLooks; ++look) {
        const std::string side = LookFile(stem, look), as = " as a look of " + stem + ".SHP";
        bool found = false;
        reading_mixed_ = mixed;
        std::unique_ptr<TcSprite> sp = Load(reader_, side, found, as);
        reading_mixed_ = false;
        if (!found) break;
        if (!sp) continue;
        if (sp->file.src_shp_crc32 != first.file.src_shp_crc32) {
            --loaded_;
            Reject(side + ": made against another SHP than " + first.name, as);
        } else if (sp->file.canvas_w != first.file.canvas_w || sp->file.canvas_h != first.file.canvas_h
                || sp->file.frames.size() != first.file.frames.size()) {
            --loaded_;
            Reject(side + ": canvas/frame count does not match the SHP", as);
        } else {
            sp->look = look;
            looks.sprites.push_back(std::move(sp));
        }
    }
    if (looks.sprites.size() > 1) Log(stem + ": " + std::to_string(looks.sprites.size()) + " looks");
}

void TcRegistry::Refuse(const char* filename) {
    const std::string stem = StemOf(filename);
    if (stem.empty() || !refused_.insert(stem).second) return;
    for (auto& entry : entries_) {
        Entry& e = entry.second;
        if (StemOf(e.name) != stem) continue;
        e.looks = nullptr;
        e.settled = true;
        e.hd = -1;
        e.forms.clear();
    }
}

bool TcRegistry::Release() {
    bool any = false;
    for (auto const& file : plain_files_) any = any || !file.second.sprites.empty();
    if (!any) return false;
    plain_files_.clear();
    for (auto& entry : entries_) {
        entry.second.looks = nullptr;
        entry.second.settled = false;
    }
    return true;
}

void TcRegistry::Drop(const void* shp_mem) {
    auto it = entries_.find(shp_mem);
    if (it == entries_.end()) return;
    const std::string stem = StemOf(it->second.file);
    if (!stem.empty()) dropped_.insert(it->second.mixed ? stem + "|" : stem);
    entries_.erase(it);
}

bool TcRegistry::ReleaseDropped() {
    bool any = false;
    for (const std::string& name : dropped_) {
        auto const file = plain_files_.find(name);
        if (file == plain_files_.end()) continue;
        const LookFiles* const looks = &file->second;
        if (std::any_of(entries_.begin(), entries_.end(), [looks](const auto& entry) { return entry.second.looks == looks; })) continue;
        any = any || !looks->sprites.empty();
        plain_files_.erase(file);
    }
    dropped_.clear();
    return any;
}

int TcRegistry::Forms(const void* shp_mem, bool hd, int theater) {
    if (!hd) return 1;
    auto it = entries_.find(shp_mem);
    if (it == entries_.end()) return 1;
    Entry& e = it->second;
    if (e.theater != theater) BindHd(e, shp_mem, theater);
    return 1 + (int)e.forms.size();
}

void TcRegistry::OnShpRetrieved(const char* filename, const void* shp_mem, const Reading& how) {
    if (!filename || !shp_mem || (!reader_ && !hd_reader_)) return;

    auto it = entries_.find(shp_mem);
    if (it == entries_.end() || !SameName(it->second.file.c_str(), filename)) {  // else already decided for this file here
        const std::string path(filename);
        const size_t slash = path.find_last_of("\\/");
        const std::string name = Upper(path.substr(slash == std::string::npos ? 0 : slash + 1));
        const size_t dot = name.rfind('.');
        const bool is_art = dot != std::string::npos && (name.compare(dot, std::string::npos, ".SHP") == 0
            || (hd_reader_ && IsTheaterArt(name.substr(dot + 1))));
        if (!is_art) {  // The address of art that was freed comes back with another file in it.
            if (it != entries_.end()) entries_.erase(it);
            return;
        }
        Entry fresh;
        fresh.file = path;
        fresh.name = name;
        fresh.mixed = how.mixed;
        it = entries_.insert_or_assign(shp_mem, std::move(fresh)).first;
    }
    Entry& e = it->second;
    if (!how.read_now) return;
    if (!e.settled) Settle(e, shp_mem);
    if (how.hd && e.theater != how.theater) BindHd(e, shp_mem, how.theater);
}

bool TcRegistry::ReleaseHd(int theater, bool hd) {
    if (hd == kept_hd_ && theater == kept_theater_) return false;
    if (hd && theater < 0) return false;  // Between two maps: the next one may be in the same theatre.
    kept_hd_ = hd;
    kept_theater_ = theater;

    const std::vector<std::string> none;
    const std::vector<std::string>& chain = theater < (int)theaters_.size() && theater >= 0 ? theaters_[theater] : none;
    std::vector<char> used(sprites_.size(), 0), gone(sprites_.size(), 0);
    if (hd)
        for (const auto& entry : entries_)
            if (entry.second.hd >= 0 && entry.second.theater == theater) {
                used[entry.second.hd] = 1;
                for (int i : entry.second.forms) used[i] = 1;
            }
    bool any = false;
    for (auto it = hd_files_.begin(); it != hd_files_.end();) {
        const std::string of = TheaterOf(it->first);
        const int i = it->second;
        if (hd && (of.empty() || std::find(chain.begin(), chain.end(), of) != chain.end() || (i >= 0 && used[i]))) {
            ++it;
            continue;
        }
        if (i >= 0) {
            gone[i] = 1;
            any = true;
        }
        it = hd_files_.erase(it);
    }
    if (!any) return false;
    for (auto& entry : entries_) {
        Entry& e = entry.second;
        if (e.hd >= 0 && gone[e.hd]) { e.hd = -1; e.forms.clear(); e.theater = NOT_YET; }
    }
    for (size_t i = 0; i < gone.size(); ++i)
        if (gone[i]) sprites_[i].reset();
    return true;
}

bool TcRegistry::IsTheaterArt(const std::string& ext) const {
    for (const std::vector<std::string>& chain : theaters_)
        if (!chain.empty() && chain[0] == ext) return true;
    return false;
}

// The theatre whose art a HD file is, as its name says, or nothing for art of all of them.
std::string TcRegistry::TheaterOf(const std::string& side) const {
    for (const std::vector<std::string>& chain : theaters_)
        if (!chain.empty() && (side.starts_with("TERRAIN\\" + chain[0] + "\\") || side.ends_with("." + chain[0] + ".TC32"))) return chain[0];
    return std::string();
}

std::vector<std::string> TcRegistry::HdNames(const std::string& name, int theater) const {
    std::vector<std::string> out;
    const size_t dot = name.rfind('.');
    const std::string stem = name.substr(0, dot), ext = name.substr(dot + 1);
    const bool is_shp = ext == "SHP";
    if (!is_shp && !IsTheaterArt(ext)) return out;
    std::vector<std::string> suffixes;  // Whose picture may stand for this file, the best first.
    if (theater >= 0 && theater < (int)theaters_.size()) {
        const std::vector<std::string>& chain = theaters_[theater];
        size_t n = 0;
        while (n < chain.size() && chain[n] != ext) ++n;
        if (is_shp) suffixes = chain;
        else if (n < chain.size()) suffixes.assign(chain.begin(), chain.begin() + n + 1);
    }
    if (!is_shp && suffixes.empty()) suffixes.push_back(ext);
    for (const std::string& suffix : suffixes) {
        out.push_back("TERRAIN\\" + suffix + "\\ITEMS\\" + stem + ".TC32");
        out.push_back("SPRITES\\" + stem + "." + suffix + ".TC32");
    }
    out.push_back("SPRITES\\" + stem + ".TC32");
    if (is_shp) {
        // The same SHP serves every theatre, so another one's picture of it is right as well.
        for (const std::vector<std::string>& chain : theaters_)
            if (!chain.empty()) out.push_back("TERRAIN\\" + chain[0] + "\\ITEMS\\" + stem + ".TC32");
    } else {
        out.push_back(stem + "." + ext + ".TC32");
        out.push_back(stem + ".TC32");
    }
    return out;
}

std::string TcRegistry::FormName(const std::string& side, int form) const {
    for (const std::vector<std::string>& chain : theaters_) {
        if (chain.empty()) continue;
        const std::string tail = "." + chain[0] + ".TC32";
        if (side.ends_with(tail)) return side.substr(0, side.size() - tail.size()) + "~" + (char)('A' + form) + tail;
    }
    return std::string();
}

// The row ends at the first form that is missing or does not fit. What does not fit is given back at once, so it is said once.
void TcRegistry::BindForms(Entry& e, const std::string& side, const void* shp_mem) {
    for (int form = 1; form < MAX_FORMS; ++form) {
        const std::string name = FormName(side, form);
        if (name.empty()) return;
        auto it = hd_files_.find(name);
        if (it == hd_files_.end()) {
            bool found = false;
            const int i = LoadHd(name, found);
            if (!found) return;
            it = hd_files_.emplace(name, i).first;
        }
        if (it->second < 0) return;
        if (!Fits(*sprites_[it->second], name, shp_mem)) {
            sprites_[it->second].reset();
            it->second = -1;
            return;
        }
        sprites_[it->second]->form = form;
        e.forms.push_back(it->second);
    }
}

void TcRegistry::BindHd(Entry& e, const void* shp_mem, int theater) {
    e.hd = -1;
    e.forms.clear();
    e.theater = theater;
    if (!hd_reader_ || refused_.count(StemOf(e.name)) != 0) return;
    for (const std::string& side : HdNames(e.name, theater)) {
        auto it = hd_files_.find(side);
        if (it == hd_files_.end()) {
            bool found = false;
            const int i = LoadHd(side, found);
            if (!found) continue;
            it = hd_files_.emplace(side, i).first;
        }
        if (it->second >= 0 && Fits(*sprites_[it->second], side, shp_mem)) {
            e.hd = it->second;
            BindForms(e, side, shp_mem);
            return;
        }
    }
}

std::unique_ptr<TcSprite> TcRegistry::Load(ReadFn reader, const std::string& side, bool& found, const std::string& as) {
    std::vector<uint8_t> bytes;
    found = reader(side.c_str(), bytes) && !bytes.empty();
    if (!found) return nullptr;  // no sidecar: perfectly normal
    auto sp = std::make_unique<TcSprite>();
    std::string err;
    if (!sp->file.Parse(bytes.data(), bytes.size(), err)) {
        Reject(side + ": " + err, as);
        return nullptr;
    }
    sp->name = side;
    ++loaded_;
    last_message_ = side + ": loaded";
    return sp;
}

int TcRegistry::LoadHd(const std::string& side, bool& found) {
    std::unique_ptr<TcSprite> sp = Load(hd_reader_, side, found);
    if (!sp) return -1;
    sprites_.push_back(std::move(sp));
    return (int)sprites_.size() - 1;
}

void TcRegistry::Reject(const std::string& message, const std::string& as) {
    ++rejected_;
    last_message_ = last_rejection_ = message;
    Log(message + ", not used" + as);
}

bool TcRegistry::Fits(const TcSprite& sprite, const std::string& side, const void* shp_mem) {
    const Tc32File& file = sprite.file;
    const short* hdr = (const short*)shp_mem;  // ShapeSet: Flags, Width, Height, Count
    if (file.canvas_w == hdr[1] && file.canvas_h == hdr[2] && (int)file.frames.size() == hdr[3]) return true;
    Reject(side + ": canvas/frame count does not match the SHP", std::string());
    return false;
}

}  // namespace tc32
