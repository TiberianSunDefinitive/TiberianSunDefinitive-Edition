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
#include "bgpolicy.h"
#include "blit.h"
#include "bsurface.h"
#include "ccfile.h"
#include "compositedirty.h"
#include "convert.h"
#include "cputopo.h"
#include "dbgprint.h"
#include "gamedirs.h"
#include "globals.h"
#include "goptions.h"
#include "gpumaterial.h"
#include "hud.h"
#include "lightcon.h"
#include "mixfile.h"
#include "modemaps.h"
#include "scenario.h"
#include "shapeset.h"
#include "shpmeta.h"
#include "surface.h"
#include "theatertraits.h"
#include "zbuffer.h"

#include <windows.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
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
    if (f.read(reinterpret_cast<char*>(out.data()), end)) {
        char absolute[MAX_PATH];
        DWORD const length = GetFullPathNameA(path.c_str(), MAX_PATH, absolute, nullptr);
        if (length > 0 && length < MAX_PATH) tc32::TcRegistry::Instance().SetSourcePath(absolute);
        return true;
    }
    out.clear();
    return false;
}

// Sidecar lookup: "E1.SHP" -> "E1.TC32", loose beside Game.exe first, then the working directory and Data\.
// Only a bare file name counts.
std::unordered_map<std::string, std::string> const & Hd_Files();

bool ReadSidecar(const char* name, std::vector<uint8_t>& out) {
    if (std::strpbrk(name, "\\/:") != nullptr) return false;
    // Looked for on the disk each time, not in the list Hd_Files made: a file made since (a test, another -DATADIR) is found
    // too. TcRegistry asks once per name (Settle, ReadFirst), so a missing one costs these opens only once.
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
// listed once for each data folder (Set_Data_Directory), so that a shape without such a file costs no look at the disk.
std::unordered_map<std::string, std::string> Scan_Hd_Files(std::string const & data_dir) {
    std::vector<std::pair<std::string, std::string>> folders = { { "HD\\Sprites\\", "SPRITES\\" } };
    for (TheaterDataType const & theater : Theaters) {
        std::string const items = std::string("Terrain\\") + theater.Suffix + "\\Items\\";
        folders.push_back({ "HD\\" + items, items });
    }
    folders.push_back({ "", "" });
    folders.push_back({ "Data\\", "" });

    std::unordered_map<std::string, std::string> found;
    std::vector<std::string> roots = { Exe_Dir(), std::string() };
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
}

std::unordered_map<std::string, std::string> const & Hd_Files() {
    // One list for each data folder pointed at so far, never given back: a reference handed out stays good after the data
    // folder changes (tests that call Set_Data_Directory). Made and looked up under a lock of its own, which takes no other.
    struct Listing {
        std::string data_dir;
        std::unordered_map<std::string, std::string> files;
    };
    static std::mutex & lock = *new std::mutex;
    static std::deque<Listing> & listings = *new std::deque<Listing>;
    std::string data_dir = Data_Directory_Name();
    std::lock_guard<std::mutex> guard(lock);
    if (listings.empty() || listings.back().data_dir != data_dir) {
        auto known = std::find_if(listings.begin(), listings.end(), [&](Listing const & listing) { return listing.data_dir == data_dir; });
        if (known != listings.end()) return known->files;
        std::unordered_map<std::string, std::string> files = Scan_Hd_Files(data_dir);
        listings.push_back({ std::move(data_dir), std::move(files) });
    }
    return listings.back().files;
}

bool ReadHdSidecar(const char* name, std::vector<uint8_t>& out) {
    auto const & files = Hd_Files();
    auto const it = files.find(name);
    return it != files.end() && Read_Loose(it->second, out);
}

// For the background reader (TcRegistry::FindForDraw): the absolute path of a loose HD file, from the list alone. Made on the
// drawing thread, so the reader needs neither the working directory nor the engine's file classes.
bool LocateHdSidecar(const char* name, std::string& path) {
    auto const & files = Hd_Files();
    auto const it = files.find(name);
    if (it == files.end()) return false;
    char absolute[MAX_PATH];
    DWORD const length = GetFullPathNameA(it->second.c_str(), MAX_PATH, absolute, nullptr);
    path = (length > 0 && length < MAX_PATH) ? std::string(absolute) : it->second;
    return true;
}

void LogLine(const char* line) { DebugString("[TC32] %s\n", line); }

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

bool Hd_Shown() { return true; }

DWORD Tc32_Sync_Tls_Slot() {
    static DWORD const slot = TlsAlloc();
    return slot;
}

bool Tc32_Sync_Get() {
    DWORD const slot = Tc32_Sync_Tls_Slot();
    return (slot != TLS_OUT_OF_INDEXES) && (TlsGetValue(slot) != nullptr);
}

void Tc32_Sync_Set(bool active) {
    DWORD const slot = Tc32_Sync_Tls_Slot();
    if (slot != TLS_OUT_OF_INDEXES) {
        TlsSetValue(slot, active ? reinterpret_cast<void*>(uintptr_t(1)) : nullptr);
    }
}

// The first lookup selects the HD art for the theatre being drawn.
void Note_Shape(char const * filename, void const * shp_memory, bool read_now, bool mixed) {
    static tc32::TcRegistry& reg = []() -> tc32::TcRegistry& {
        auto& registry = tc32::TcRegistry::Instance();
        std::vector<std::vector<std::string>> chains;
        for (int t = THEATER_FIRST; t < THEATER_COUNT; t++) {
            chains.emplace_back();
            for (TheaterType at = TheaterType(t); at != THEATER_NONE; at = Theater_Traits(at).Base) {
                chains.back().push_back(Theaters[at].Suffix);
            }
        }
        registry.SetTheaters(std::move(chains));
        tc32::WorkerHooks sprite_hooks;
        sprite_hooks.OnStart = []() { BgThread::Configure_Worker(L"TcSprite", true); };
        sprite_hooks.RunWork = [](void (*fn)(void*), void* ctx) {
            BgQuota::Permit const permit(BgQuota::Class::FastBg);
            fn(ctx);
        };
        tc32::TcSprite::SetWorkerHooks(sprite_hooks, static_cast<unsigned>(std::max(1, CpuTopo::Current().TcSpriteWorkers)));
        tc32::WorkerHooks reg_hooks;
        reg_hooks.OnStart = []() { BgThread::Configure_Worker(L"TcRegistry", true); };
        reg_hooks.RunWork = [](void (*fn)(void*), void* ctx) {
            BgQuota::Permit const permit(BgQuota::Class::FastBg);
            fn(ctx);
        };
        registry.SetWorkerHooks(reg_hooks);
        registry.SetReader(ReadSidecar, Hd_Files().empty() ? nullptr : ReadHdSidecar);
        registry.SetLocator(Hd_Files().empty() ? nullptr : LocateHdSidecar);
        if (!Hd_Files().empty()) {
            // The registry is never destroyed: its background reader is stopped before the statics go.
            std::atexit([] {
                tc32::TcRegistry::Instance().StopReading();
                tc32::TcSprite::StopBuilding();
            });
        }
        registry.SetLog(LogLine);
        return registry;
    }();
    reg.OnShpRetrieved(filename, shp_memory, { .theater = Map_Theater(), .hd = true, .read_now = read_now, .mixed = mixed });
}

}  // namespace

bool Tc32_Is_Shown(void) {
    return true;
}

tc32::TcSprite const * Tc32_Sprite(ShapeSet const * shapefile) {
    if (!Tc32_Is_Shown()) return nullptr;
    if (auto const* sprite = tc32::TcRemapScope::For(shapefile)) return sprite;
    return tc32::TcRegistry::Instance().Find(shapefile, Hd_Shown(), Map_Theater(), tc32::TcRegistry::DrawForm());
}

tc32::TcSprite const * Tc32_Draw_Sprite(ShapeSet const * shapefile, int shapenum) {
    if (!Tc32_Is_Shown()) return nullptr;
    if (auto const* sprite = tc32::TcRemapScope::For(shapefile)) return sprite;
    tc32::TcRegistry & registry = tc32::TcRegistry::Instance();
    if (Tc32SyncScope::Active()) {
        registry.PollAsyncIfDone();
        return registry.Find(shapefile, Hd_Shown(), Map_Theater(), tc32::TcRegistry::DrawForm());
    }
    return registry.FindForDraw(shapefile, Hd_Shown(), Map_Theater(), tc32::TcRegistry::DrawForm(), shapenum);
}

bool Tc32_Is_Pending(void const * shp_memory) {
    if (shp_memory == nullptr) return false;
    tc32::TcRegistry & registry = tc32::TcRegistry::Instance();
    // A read finished since is taken in first, so a pending state ends without the start of a GPU frame.
    registry.PollAsyncIfDone();
    return registry.IsPending(shp_memory);
}

bool Tc32_Is_Reading(void) {
    tc32::TcRegistry & registry = tc32::TcRegistry::Instance();
    registry.PollAsyncIfDone();
    return registry.IsReading();
}

void Tc32_Wait_Pending(void const * shp_memory, int max_ms) {
    if (shp_memory == nullptr) return;
    tc32::TcRegistry::Instance().WaitPending(shp_memory, max_ms);
}

int Tc32_Forms(ShapeSet const * shapefile) {
    return tc32::TcRegistry::Instance().Forms(shapefile, Hd_Shown(), Map_Theater());
}

Tc32FormScope::Tc32FormScope(int form) : Before(tc32::TcRegistry::SetDrawForm(form)) {}

Tc32FormScope::~Tc32FormScope(void) {
    tc32::TcRegistry::SetDrawForm(Before);
}

Tc32SyncScope::Tc32SyncScope(void) : Before(Tc32_Sync_Get()) {
    Tc32_Sync_Set(true);
}

Tc32SyncScope::~Tc32SyncScope(void) {
    Tc32_Sync_Set(Before);
}

bool Tc32SyncScope::Active(void) {
    return Tc32_Sync_Get();
}

bool Tc32_Is_Theater_Art(tc32::TcSprite const & sprite) {
    // <name>.<suffix>.TC32 or [HD\]TERRAIN\<suffix>\ITEMS\<name>.TC32 is a picture made for a theatre (TcRegistry::HdNames).
    static std::vector<std::string> const tails = [] {
        std::vector<std::string> list;
        for (int index = THEATER_FIRST; index < THEATER_COUNT; index++) {
            std::string s = std::string(".") + Theaters[index].Suffix + ".TC32";
            for (char & c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
            list.push_back(std::move(s));
        }
        return list;
    }();
    static std::vector<std::string> const terrain_prefixes = [] {
        std::vector<std::string> list;
        for (int index = THEATER_FIRST; index < THEATER_COUNT; index++) {
            std::string s = std::string("TERRAIN\\") + Theaters[index].Suffix + "\\";
            for (char & c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
            list.push_back(std::move(s));
        }
        return list;
    }();
    int const theater = Map_Theater();
    if (theater < THEATER_FIRST || theater >= THEATER_COUNT) return false;
    std::string upper = sprite.name;
    for (char & c : upper) {
        if (c == '/') c = '\\';
        else c = char(std::toupper(static_cast<unsigned char>(c)));
    }
    std::string const & tail = tails[size_t(theater - THEATER_FIRST)];
    if (upper.size() > tail.size() && upper.compare(upper.size() - tail.size(), tail.size(), tail) == 0) {
        return true;
    }
    size_t const start = (upper.rfind("HD\\", 0) == 0) ? 3u : 0u;
    for (std::string const & prefix : terrain_prefixes) {
        if (upper.size() > start + prefix.size() && upper.compare(start, prefix.size(), prefix) == 0) {
            return true;
        }
    }
    return false;
}

bool Tc32_Release_Unused(void) {
    tc32::TcSprite::BeginFrame();
    tc32::TcRegistry & registry = tc32::TcRegistry::Instance();
    bool const hd = registry.ReleaseHd(Map_Theater(), true);
    bool const dropped = registry.ReleaseDropped();
    // HD art read in the background since the last frame, for this frame's draws (it only adds art: nothing to forget).
    registry.PollAsync();
    return hd || dropped;
}

tc32::TcLight const * Tc32_Resolve_Lighting(ConvertClass const * convert) {
    if (convert == nullptr) return nullptr;
    if (LightConvertClass const * lc = convert->As_Light_Convert()) {
        return &lc->TcLighting;
    }
    auto const build_neutral = [](int levels) {
        tc32::TcLight light;
        light.BuildFromTint(levels, tc32::kNormalLight, tc32::kNormalLight, tc32::kNormalLight);
        // Neutral grayscale ramp so an accent texel (if any) preserves luminance instead of going black.
        uint8_t gray16[16][3];
        for (int k = 0; k < 16; ++k) {
            uint8_t const v = static_cast<uint8_t>(255 - 17 * k);
            gray16[k][0] = v;
            gray16[k][1] = v;
            gray16[k][2] = v;
        }
        light.SetRampFromIndices16(gray16);
        return light;
    };
    if (convert == TiberiumDrawer || convert == AnimDrawer || convert == NormalDrawer || convert == TerrainDrawer) {
        static tc32::TcLight const s_neutral = build_neutral(NUM_INTENSITY_LEVELS);
        return &s_neutral;
    }
    if (convert == MouseDrawer) {
        static tc32::TcLight const s_unlit = build_neutral(1);
        return &s_unlit;
    }
    return nullptr;
}

void Tc32_On_Shp_Retrieved(char const * filename, void const * shp_memory) {
    if (filename == NULL || shp_memory == NULL) return;
    Hud_Note_Shape_Name(filename, shp_memory);
    // Baked material maps (gpumaterial.h): same hook, any extension (terrain objects are .TEM / .SNO).
    if (!ModeMaps::Is_Worker()) GpuMaterial_On_Shp_Retrieved(filename, shp_memory);
    Note_Shape(filename, shp_memory, false, false);
}

void Tc32_On_Shp_Loaded(char const * filename, void const * shp_memory) {
    if (filename == NULL || shp_memory == NULL) return;
    Note_Shape(filename, shp_memory, true, true);
}

void Tc32_On_Shp_Demand_Loaded(char const * filename, void const * shp_memory) {
    if (filename == NULL || shp_memory == NULL) return;
    Note_Shape(filename, shp_memory, false, false);
}

void Tc32_Read_Ahead(char const * filename) {
    std::string name(filename);
    for (char & c : name) c = (char)toupper((unsigned char)c);
    tc32::TcRegistry & registry = tc32::TcRegistry::Instance();
    if ((Hd_Shown() && registry.ReadAheadHd(name, Map_Theater())) || registry.KnowsPlain(name)) return;
    std::string const file = name.substr(0, name.rfind('.')) + ".TC32";
    std::string const data_dir = Data_Directory_Name();

    static std::string cached_data_dir;
    static std::unordered_set<std::string> missing_plain;
    if (cached_data_dir != data_dir) {
        cached_data_dir = data_dir;
        missing_plain.clear();
    }
    if (missing_plain.contains(file)) return;

    // Hd_Files() already scanned Exe_Dir(), CWD, Data\, data_dir, and data_dir\Data\ for *.TC32 at startup.
    auto const & hd_files = Hd_Files();
    if (!hd_files.empty()) {
        auto const it = hd_files.find(file);
        if (it != hd_files.end()) {
            char absolute[MAX_PATH];
            DWORD const length = GetFullPathNameA(it->second.c_str(), MAX_PATH, absolute, nullptr);
            registry.ReadAhead(name, (length > 0 && length < MAX_PATH) ? std::string(absolute) : it->second);
            return;
        }
        missing_plain.insert(file);
        return;
    }

    // Fallback when no HD listing exists: probe each loose location once and negative-cache misses.
    std::vector<std::string> places = { Exe_Dir() + file, file, "Data\\" + file };
    if (!data_dir.empty()) {
        std::string const base = (data_dir.back() == '\\' || data_dir.back() == '/') ? data_dir : data_dir + "\\";
        places.push_back(base + file);
        places.push_back(base + "Data\\" + file);
    }
    for (std::string const & path : places) {
        char absolute[MAX_PATH];
        DWORD const length = GetFullPathNameA(path.c_str(), MAX_PATH, absolute, nullptr);
        if (length == 0 || length >= MAX_PATH || GetFileAttributesA(absolute) == INVALID_FILE_ATTRIBUTES) continue;
        registry.ReadAhead(name, absolute);
        return;
    }
    missing_plain.insert(file);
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
    if (!ModeMaps::Is_Worker()) GpuMaterial_On_Shp_Retrieved(filename, copy.data());
    Note_Shape(own.c_str(), copy.data(), false, false);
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
    Tc32Resolved resolved;
    return Tc32_Resolve_Shape(surface, convert, shapefile, shapenum, flags, resolved);
}

bool Tc32_Resolve_Shape(Surface const & surface, ConvertClass & convert, ShapeSet const * shapefile, int shapenum,
                        ShapeFlags_Type flags, Tc32Resolved & out) {
    out = Tc32Resolved();
    if (!Tc32_Is_Shown() || (flags & SHAPE_NO_TC32) != 0) return false;
    tc32::TcRegistry& reg = tc32::TcRegistry::Instance();
    if (!reg.Any()) return false;

    const tc32::TcSprite* sp = Tc32_Draw_Sprite(shapefile, shapenum);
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
    if (!tc32::TcPlanDraw(df, mode, z, lit, shapefile)) return false;
    if (tf->shadow != df.darken) return false;
    out.Sprite = sp;
    out.Frame = tf;
    out.Light = tc_light;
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

    const tc32::TcSprite* sp = Tc32_Draw_Sprite(shapefile, shapenum);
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
    if (!tc32::TcPlanDraw(df, mode, z, lit, shapefile)) return false;
    if (tf->shadow != df.darken) return false;  // body drawn as darken (or shadow drawn normally): keep legacy art
    if (tf->w == 0 || tf->h == 0) return true;  // empty frame draws nothing, like the legacy one

    AlphaLightingRemapClass* alr = (lit && tc_light->Levels() > 1) ? TcAlphaTable(tc_light->Levels()) : nullptr;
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

namespace ShpMeta
{
    Table const & Global(void)
    {
        static std::once_flag once;
        static Table table;
        std::call_once(once, []() {
            CCFileClass file("SHPMETA.INI");
            if (!file.Is_Available()) {
                return;
            }
            int const size = file.Size();
            if (size <= 0) {
                return;
            }
            std::string text;
            text.resize(static_cast<size_t>(size));
            int const read = file.Read(text.data(), size);
            if (read > 0) {
                text.resize(static_cast<size_t>(read));
                table.Load_Text(text);
                DebugString("[SHPMETA] loaded %zu shapes, %zu building overrides\n",
                    table.Entry_Count(), table.Bldg_Override_Count());
            }
        });
        return table;
    }

    Entry const * Find_Loaded(char const * fullname, char const * fallback_fullname)
    {
        Table const & table = Global();
        if (table.Empty()) {
            return nullptr;
        }
        if (fullname != nullptr && fullname[0] != '\0') {
            if (Entry const * const entry = table.Find(fullname)) {
                return entry;
            }
        }
        if (fallback_fullname != nullptr && fallback_fullname[0] != '\0') {
            return table.Find(fallback_fullname);
        }
        return nullptr;
    }
}
