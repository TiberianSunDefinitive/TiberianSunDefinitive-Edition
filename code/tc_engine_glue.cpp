// TC32 true-colour sidecar glue (COPY under modernization\truecolor32\work; not live source).
// Hook for Draw_Shape: registry lookup -> per-frame legacy fallback -> TcPlanDraw -> TcBlitter via Bit_Blit.
#include "always.h"

#include "tc_engine_glue.h"

#include "_surface.h"

#include "_convert.h"
#include "_theater.h"
#include "abuffer.h"
#include "alphalighting.h"
#include "bgfxbackend.h"
#include "blit.h"
#include "bsurface.h"
#include "ccfile.h"
#include "compositedirty.h"
#include "convert.h"
#include "dbgprint.h"
#include "gamedirs.h"
#include "globals.h"
#include "goptions.h"
#include "gpumaterial.h"
#include "hud.h"
#include "lightcon.h"
#include "mixfile.h"
#include "scenario.h"
#include "shapeset.h"
#include "surface.h"
#include "theatertraits.h"
#include "zbuffer.h"

#include <windows.h>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#define TC_WRAP_Z(p) Blit_Wrap_Z_Buffer(p)
#define TC_WRAP_A(p) Blit_Wrap_A_Buffer(p)
#include "tc32/tc_blit.hpp"
#include "tc32/tc_registry.hpp"

extern AlphaLightingRemapInitClass AlphaLightingRemapInit;

namespace {

// Far more than any sidecar needs (a whole buildup at 4x has 21 MB); a larger file is not one.
constexpr std::streamoff SIDECAR_BYTES_MAX = 256 * 1024 * 1024;

std::string const & Exe_Dir() {
    static std::string const dir = [] {
        char exe[MAX_PATH] = {0};
        DWORD const n = GetModuleFileNameA(NULL, exe, MAX_PATH);
        std::string const p(exe, (n < MAX_PATH) ? n : 0);
        size_t const slash = p.find_last_of("\\/");
        return (slash != std::string::npos) ? p.substr(0, slash + 1) : std::string();
    }();
    return dir;
}

bool Read_Loose(std::string const & path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) return false;
    std::streamoff const end = f.tellg();
    if (end <= 0 || end > SIDECAR_BYTES_MAX) return false;
    out.resize(static_cast<size_t>(end));
    f.seekg(0, std::ios::beg);
    if (f.read(reinterpret_cast<char*>(out.data()), end)) return true;
    out.clear();
    return false;
}

// Sidecar lookup: "E1.SHP" -> "E1.TC32", loose beside Game.exe first, then the working directory and Data\.
// Only a bare file name counts.
bool ReadSidecar(const char* name, std::vector<uint8_t>& out) {
    if (std::strpbrk(name, "\\/:") != nullptr) return false;
    if (!Exe_Dir().empty() && Read_Loose(Exe_Dir() + name, out)) return true;
    if (Read_Loose(name, out) || Read_Loose(std::string("Data\\") + name, out)) return true;
    std::string const data_dir = Data_Directory_Name();
    if (!data_dir.empty()) {
        std::string const base = (data_dir.back() == '\\' || data_dir.back() == '/') ? data_dir : data_dir + "\\";
        if (Read_Loose(base + name, out) || Read_Loose(base + "Data\\" + name, out)) return true;
    }
    if (tc32::TcRegistry::Instance().Reading_Mixed()) {
        CCFileClass file(name);
        if (file.Is_Available() && file.Size() > 0) {
            out.resize(file.Size());
            return file.Read(out.data(), (int)out.size()) == (int)out.size();
        }
    }
    return false;
}

// The files that stand in for plain art while HD art is shown, by the names TcRegistry::HdNames gives them. The folders are
// listed once, so that a shape without such a file costs no look at the disk.
std::unordered_map<std::string, std::string> const & Hd_Files() {
    static std::unordered_map<std::string, std::string> const files = [] {
        std::vector<std::pair<std::string, std::string>> folders = { { "HD\\Sprites\\", "SPRITES\\" } };
        for (TheaterDataType const & theater : Theaters) {
            std::string const items = std::string("Terrain\\") + theater.Suffix + "\\Items\\";
            folders.push_back({ "HD\\" + items, items });
        }
        folders.push_back({ "", "" });
        folders.push_back({ "Data\\", "" });

        std::unordered_map<std::string, std::string> found;
        std::vector<std::string> roots = { Exe_Dir(), std::string() };
        std::string const data_dir = Data_Directory_Name();
        if (!data_dir.empty()) {
            roots.push_back((data_dir.back() == '\\' || data_dir.back() == '/') ? data_dir : data_dir + "\\");
        }
        for (std::string const & root : roots) {
            for (auto const & folder : folders) {
                WIN32_FIND_DATAA entry;
                HANDLE const search = FindFirstFileA((root + folder.first + "*.TC32").c_str(), &entry);
                if (search == INVALID_HANDLE_VALUE) continue;
                do {
                    if ((entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) continue;
                    std::string name = folder.second + entry.cFileName;
                    for (char & c : name) c = (char)toupper((unsigned char)c);
                    found.emplace(name, root + folder.first + entry.cFileName);
                } while (FindNextFileA(search, &entry));
                FindClose(search);
            }
        }
        if (!found.empty()) DebugString("HD art: %d sprite files\n", (int)found.size());
        return found;
    }();
    return files;
}

bool ReadHdSidecar(const char* name, std::vector<uint8_t>& out) {
    auto const it = Hd_Files().find(name);
    return it != Hd_Files().end() && Read_Loose(it->second, out);
}

void LogLine(const char* line) { DebugString("[TC32] %s\n", line); }

int g_form = 0;             // Tc32FormScope: which form of the pictures is drawn now.

// One cached alpha-lighting table per level count, held for the session (never Deinit: avoids rebuilding per draw).
AlphaLightingRemapClass* TcAlphaTable(int levels) {
    static std::unordered_map<int, AlphaLightingRemapClass*> cache;
    auto it = cache.find(levels);
    if (it != cache.end()) return it->second;
    AlphaLightingRemapClass* t = AlphaLightingRemapInit.Init(levels);
    cache[levels] = t;
    return t;
}

int Map_Theater() { return (Scen != nullptr) ? (int)Scen->Theater : (int)THEATER_NONE; }

bool Hd_Shown() { return Options.HdArtwork && Backend_Get_Visual_Mode() == VISUAL_MODE_MODERN_HD; }

// Notes the picture at an address. Its sidecars are read now or, with the HD artwork off, when it is first drawn with it on.
void Note_Shape(char const * filename, void const * shp_memory, bool read_now, bool mixed) {
    static bool reader_set = false;
    tc32::TcRegistry& reg = tc32::TcRegistry::Instance();
    if (!reader_set) {
        reader_set = true;
        std::vector<std::vector<std::string>> chains;
        for (int t = THEATER_FIRST; t < THEATER_COUNT; t++) {
            chains.emplace_back();
            for (TheaterType at = TheaterType(t); at != THEATER_NONE; at = Theater_Traits(at).Base) {
                chains.back().push_back(Theaters[at].Suffix);
            }
        }
        reg.SetTheaters(std::move(chains));
        reg.SetReader(ReadSidecar, Hd_Files().empty() ? nullptr : ReadHdSidecar);
        reg.SetLog(LogLine);
    }
    reg.OnShpRetrieved(filename, shp_memory, { .theater = Map_Theater(), .hd = Hd_Shown(), .read_now = read_now && Options.HdArtwork, .mixed = mixed });
}

}  // namespace

bool Tc32_Is_Shown(void) {
    return Options.HdArtwork && Backend_Get_Visual_Mode() != VISUAL_MODE_CLASSIC_1999;
}

tc32::TcSprite const * Tc32_Sprite(ShapeSet const * shapefile) {
    if (!Tc32_Is_Shown()) return nullptr;
    return tc32::TcRegistry::Instance().Find(shapefile, Hd_Shown(), Map_Theater(), g_form);
}

int Tc32_Forms(ShapeSet const * shapefile) {
    return tc32::TcRegistry::Instance().Forms(shapefile, Hd_Shown(), Map_Theater());
}

Tc32FormScope::Tc32FormScope(int form) : Before(g_form) {
    g_form = form;
}

Tc32FormScope::~Tc32FormScope(void) {
    g_form = Before;
}

bool Tc32_Is_Theater_Art(tc32::TcSprite const & sprite) {
    // <name>.<suffix>.TC32 is a picture made for one theatre (TcRegistry::HdNames).
    static std::vector<std::string> const tails = [] {
        std::vector<std::string> list;
        for (int index = THEATER_FIRST; index < THEATER_COUNT; index++) {
            list.push_back(std::string(".") + Theaters[index].Suffix + ".TC32");
        }
        return list;
    }();
    int const theater = Map_Theater();
    if (theater < THEATER_FIRST || theater >= THEATER_COUNT) return false;
    std::string const & tail = tails[size_t(theater - THEATER_FIRST)];
    std::string const & name = sprite.name;
    return name.size() > tail.size() && name.compare(name.size() - tail.size(), tail.size(), tail) == 0;
}

bool Tc32_Release_Unused(void) {
    tc32::TcRegistry & registry = tc32::TcRegistry::Instance();
    bool const hd = registry.ReleaseHd(Map_Theater(), Options.HdArtwork);
    bool const plain = !Options.HdArtwork && registry.Release();
    bool const dropped = registry.ReleaseDropped();
    return hd || plain || dropped;
}

tc32::TcLight const * Tc32_Resolve_Lighting(ConvertClass const * convert) {
    if (convert == nullptr) return nullptr;
    if (LightConvertClass const * lc = dynamic_cast<LightConvertClass const *>(convert)) {
        return &lc->TcLighting;
    }
    if (convert == TiberiumDrawer) {
        static tc32::TcLight s_neutral;
        static bool s_built = false;
        if (!s_built) {
            s_neutral.BuildFromTint(NUM_INTENSITY_LEVELS, tc32::kNormalLight, tc32::kNormalLight, tc32::kNormalLight);
            s_built = true;
        }
        return &s_neutral;
    }
    return nullptr;
}

void Tc32_On_Shp_Retrieved(char const * filename, void const * shp_memory) {
    if (filename == NULL || shp_memory == NULL) return;
    Hud_Note_Shape_Name(filename, shp_memory);
    // Baked material maps (gpumaterial.h): same hook, any extension (terrain objects are .TEM / .SNO).
    GpuMaterial_On_Shp_Retrieved(filename, shp_memory);
    Note_Shape(filename, shp_memory, true, false);
}

void Tc32_On_Shp_Loaded(char const * filename, void const * shp_memory) {
    if (filename == NULL || shp_memory == NULL) return;
    Note_Shape(filename, shp_memory, true, true);
}

void Tc32_On_Shp_Demand_Loaded(char const * filename, void const * shp_memory) {
    if (filename == NULL || shp_memory == NULL) return;
    Note_Shape(filename, shp_memory, false, false);
}

bool Tc32_Has_Twin(void const * shp_memory) {
    return Tc32_Is_Shown() && shp_memory != NULL && Tc32_Sprite(static_cast<ShapeSet const *>(shp_memory)) != nullptr;
}

void Tc32_Refuse_Twin(char const * filename) {
    tc32::TcRegistry::Instance().Refuse(filename);
}

void Tc32_On_Shp_Freed(void const * shp_memory) {
    tc32::TcRegistry::Instance().Forget(shp_memory);
}

void Tc32_Drop_Twin(void const * shp_memory) {
    tc32::TcRegistry::Instance().Drop(shp_memory);
}

void const * Tc32_Own_Copy(char const * type_name, char const * filename, void const * shp_memory) {
    int size = 0;
    if (shp_memory == nullptr || Hd_Files().empty() || !MixFileClass::Offset(filename, nullptr, nullptr, nullptr, &size) || size <= 0) {
        return shp_memory;
    }
    char const * const ext = strrchr(filename, '.');
    std::string const own = std::string(type_name) + ((ext != nullptr) ? ext : "");
    // Kept for the session: every map asks for them again.
    static auto & copies = *new std::unordered_map<std::string, std::vector<char>>;
    std::vector<char> & copy = copies[own];
    if (copy.empty()) {
        char const * const bytes = static_cast<char const *>(shp_memory);
        copy.assign(bytes, bytes + size);
    }
    GpuMaterial_On_Shp_Retrieved(filename, copy.data());
    Note_Shape(own.c_str(), copy.data(), true, false);
    return copy.data();
}

Tc32WearerScope::Tc32WearerScope(int id) : Before(tc32::TcRegistry::Instance().SetWearer(static_cast<uint32_t>(id))) {}

Tc32WearerScope::~Tc32WearerScope() { tc32::TcRegistry::Instance().SetWearer(Before); }

int Tc32_Look_Of(ShapeSet const * shapefile, int id) {
    return Tc32_Is_Shown() ? tc32::TcRegistry::Instance().LookFileOf(shapefile, static_cast<uint32_t>(id)) : 0;
}

int Tc32_Looks(ShapeSet const * shapefile) { return Tc32_Is_Shown() ? tc32::TcRegistry::Instance().Looks(shapefile) : 0; }

void Tc32_Keep_First_Look(ShapeSet const * shapefile) { tc32::TcRegistry::Instance().KeepFirstLook(shapefile); }

bool Tc32_Would_Draw_Shape(Surface const & surface, ConvertClass & convert, ShapeSet const * shapefile, int shapenum,
                           ShapeFlags_Type flags, ShapeSet const * /*z_shapefile*/) {
    if (!Tc32_Is_Shown() || (flags & SHAPE_NO_TC32) != 0) return false;
    tc32::TcRegistry& reg = tc32::TcRegistry::Instance();
    if (!reg.Any()) return false;

    const tc32::TcSprite* sp = Tc32_Sprite(shapefile);
    if (sp == nullptr) return false;
    const tc32::TcFrameRT* tf = sp->GetFrame(shapenum);
    if (tf == nullptr || !tf->present) return false;

    tc32::TcLight const * tc_light = Tc32_Resolve_Lighting(&convert);
    if (tc_light == nullptr || surface.Bytes_Per_Pixel() != 2) return false;

    // Mirrors Tc32_Try_Draw_Shape's flag decode up to its first drawing step.
    tc32::TcDrawFlags df;
    df.remap = (flags & SHAPE_REMAP) != 0;
    df.predator = (flags & SHAPE_PREDATOR) != 0;
    df.notrans = (flags & SHAPE_NOTRANS) != 0;
    df.zwrite = (flags & SHAPE_ZWRITE) != 0;
    df.zread = (flags & (SHAPE_ZREAD | SHAPE_ZGRAD)) != 0;
    df.alpha = (flags & SHAPE_ALPHA) != 0;
    df.darken = (flags & SHAPE_DARKEN) != 0;
    switch (flags & (SHAPE_TRANSLUCENT25 | SHAPE_TRANSLUCENT50 | SHAPE_TRANSLUCENT75)) {
        case SHAPE_TRANSLUCENT25: df.t25 = true; break;
        case SHAPE_TRANSLUCENT50: df.t50 = true; break;
        case SHAPE_TRANSLUCENT75: df.t75 = true; break;
        default: break;
    }
    df.zero_alpha = (flags & SHAPE_ZERO_ALPHA) != 0;
    df.nonzero_alpha = (flags & SHAPE_NONZERO_ALPHA) != 0;
    df.alpha_write = (flags & SHAPE_ALPHA_WRITE) != 0;
    df.alpha_write_mult = (flags & SHAPE_ALPHA_WRITE_MULT) != 0;
    df.alpha_blend = (flags & SHAPE_ALPHA_BLEND) != 0;

    tc32::TcMode mode;
    tc32::TcZ z;
    bool lit;
    if (!tc32::TcPlanDraw(df, mode, z, lit)) return false;
    if (tf->shadow != df.darken) return false;
    return true;
}

bool Tc32_Will_Draw(ConvertClass * drawer, ShapeSet const * shapefile, int shapenum, bool shadow) {
    if (shapefile == nullptr || LogicalSurface == nullptr || drawer == nullptr) return false;
    ShapeFlags_Type const flags = ShapeFlags_Type(SHAPE_ALPHA | SHAPE_ZGRAD | SHAPE_CENTER | SHAPE_WIN_REL | (shadow ? SHAPE_DARKEN : SHAPE_NORMAL));
    return Tc32_Would_Draw_Shape(*LogicalSurface, *drawer, shapefile, shapenum, flags, nullptr);
}

bool Tc32_Try_Draw_Shape(Surface & surface, ConvertClass & convert, ShapeSet const * shapefile, int shapenum,
                         int base_x, int base_y, Rect const & window, ShapeFlags_Type flags,
                         int height_offset, ZGradientType zgrad, int intensity, ShapeSet const * z_shapefile) {
    if (!Tc32_Is_Shown() || (flags & SHAPE_NO_TC32) != 0) return false;
    tc32::TcRegistry& reg = tc32::TcRegistry::Instance();
    if (!reg.Any() || z_shapefile != NULL) return false;

    const tc32::TcSprite* sp = Tc32_Sprite(shapefile);
    if (sp == nullptr) return false;
    const tc32::TcFrameRT* tf = sp->GetFrame(shapenum);
    if (tf == nullptr || !tf->present) return false;  // per-frame legacy fallback

    tc32::TcLight const * tc_light = Tc32_Resolve_Lighting(&convert);
    if (tc_light == nullptr || surface.Bytes_Per_Pixel() != 2) return false;

    tc32::TcDrawFlags df;
    df.remap = (flags & SHAPE_REMAP) != 0;
    df.predator = (flags & SHAPE_PREDATOR) != 0;
    df.notrans = (flags & SHAPE_NOTRANS) != 0;
    df.zwrite = (flags & SHAPE_ZWRITE) != 0;
    df.zread = (flags & (SHAPE_ZREAD | SHAPE_ZGRAD)) != 0;
    df.alpha = (flags & SHAPE_ALPHA) != 0;
    df.darken = (flags & SHAPE_DARKEN) != 0;
    switch (flags & (SHAPE_TRANSLUCENT25 | SHAPE_TRANSLUCENT50 | SHAPE_TRANSLUCENT75)) {
        case SHAPE_TRANSLUCENT25: df.t25 = true; break;
        case SHAPE_TRANSLUCENT50: df.t50 = true; break;
        case SHAPE_TRANSLUCENT75: df.t75 = true; break;
        default: break;
    }
    df.zero_alpha = (flags & SHAPE_ZERO_ALPHA) != 0;
    df.nonzero_alpha = (flags & SHAPE_NONZERO_ALPHA) != 0;
    df.alpha_write = (flags & SHAPE_ALPHA_WRITE) != 0;
    df.alpha_write_mult = (flags & SHAPE_ALPHA_WRITE_MULT) != 0;
    df.alpha_blend = (flags & SHAPE_ALPHA_BLEND) != 0;

    tc32::TcMode mode;
    tc32::TcZ z;
    bool lit;
    if (!tc32::TcPlanDraw(df, mode, z, lit)) return false;
    if (tf->shadow != df.darken) return false;  // body drawn as darken (or shadow drawn normally): keep legacy art
    if (tf->w == 0 || tf->h == 0) return true;  // empty frame draws nothing, like the legacy one

    AlphaLightingRemapClass* alr = lit ? TcAlphaTable(tc_light->Levels()) : nullptr;
    // Dither is on by default (RGB565 destination); phase is the screen position of each pixel.
    tc32::TcBlitter<AlphaLightingRemapClass> blitter(tc_light, alr, mode, z, true, true);
    // Announced lock: Bit_Blit below marks the clipped destination rectangle it writes, so the
    // composite dirty tracking does not have to treat this draw as a raw full-surface write.
    void* base = nullptr;
    {
        CompositeDirtyKnownLockScope known_lock;
        base = surface.Lock();
    }
    if (base != nullptr) blitter.SetDestSurface(base, surface.Stride());

    BSurface const src(tf->w, tf->h, (int)sizeof(tc32::TcTexel), (void*)tf->texels.data());
    Rect rect(0, 0, tf->w, tf->h);
    Bit_Blit(surface, window, Rect(base_x + tf->x, base_y + tf->y, tf->w, tf->h), src, src.Get_Rect(), rect, blitter,
             height_offset, zgrad, intensity, 0);

    if (base != nullptr) surface.Unlock();
    return true;
}
