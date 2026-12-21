// TC32 true-colour sidecar glue (COPY under modernization\truecolor32\work; not live source).
// Hook for Draw_Shape: registry lookup -> per-frame legacy fallback -> TcPlanDraw -> TcBlitter via Bit_Blit.
#include "always.h"

#include "tc_engine_glue.h"

#include "abuffer.h"
#include "alphalighting.h"
#include "blit.h"
#include "bsurface.h"
#include "ccfile.h"
#include "compositedirty.h"
#include "convert.h"
#include "gpumaterial.h"
#include "hud.h"
#include "lightcon.h"
#include "shapeset.h"
#include "surface.h"
#include "zbuffer.h"

#include <windows.h>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <unordered_map>
#include <vector>

#define TC_WRAP_Z(p) Blit_Wrap_Z_Buffer(p)
#define TC_WRAP_A(p) Blit_Wrap_A_Buffer(p)
#include "tc32/tc_blit.hpp"
#include "tc32/tc_registry.hpp"

extern AlphaLightingRemapInitClass AlphaLightingRemapInit;

namespace {

bool g_read_mixed = false;  // Tc32_On_Shp_Loaded: look in the MIX files too.

// Sidecar lookup: "E1.SHP" -> "E1.TC32", loose beside Game.exe first, then the working directory and Data\.
bool ReadSidecar(const char* name, std::vector<uint8_t>& out) {
    static std::string exe_dir;
    static bool exe_dir_init = false;
    if (!exe_dir_init) {
        exe_dir_init = true;
        char exe[MAX_PATH] = {0};
        DWORD n = GetModuleFileNameA(NULL, exe, MAX_PATH);
        if (n > 0 && n < MAX_PATH) {
            std::string p(exe);
            size_t slash = p.find_last_of("\\/");
            if (slash != std::string::npos) exe_dir = p.substr(0, slash + 1);
        }
    }
    char const * const dirs[3] = { exe_dir.empty() ? nullptr : exe_dir.c_str(), "", "Data\\" };
    for (int di = 0; di < 3; di++) {
        if (dirs[di] == nullptr) continue;
        std::string path(dirs[di]);
        path += name;
        std::ifstream f(path, std::ios::binary | std::ios::ate);
        if (!f) continue;
        std::streampos const end = f.tellg();
        if (end <= 0) continue;
        out.resize(static_cast<size_t>(end));
        f.seekg(0, std::ios::beg);
        if (f.read(reinterpret_cast<char*>(out.data()), end)) {
            return true;
        }
        out.clear();
    }
    if (g_read_mixed) {
        CCFileClass file(name);
        if (file.Is_Available() && file.Size() > 0) {
            out.resize(file.Size());
            return file.Read(out.data(), (int)out.size()) == (int)out.size();
        }
    }
    return false;
}

bool g_reader_set = false;

// One cached alpha-lighting table per level count, held for the session (never Deinit: avoids rebuilding per draw).
AlphaLightingRemapClass* TcAlphaTable(int levels) {
    static std::unordered_map<int, AlphaLightingRemapClass*> cache;
    auto it = cache.find(levels);
    if (it != cache.end()) return it->second;
    AlphaLightingRemapClass* t = AlphaLightingRemapInit.Init(levels);
    cache[levels] = t;
    return t;
}

}  // namespace

void Tc32_On_Shp_Retrieved(char const * filename, void const * shp_memory) {
    if (filename == NULL || shp_memory == NULL) return;
    Hud_Note_Shape_Name(filename, shp_memory);
    // Baked material maps (gpumaterial.h): same hook, any extension (terrain objects are .TEM / .SNO).
    GpuMaterial_On_Shp_Retrieved(filename, shp_memory);
    if (!g_reader_set) {
        tc32::TcRegistry::Instance().SetReader(ReadSidecar);
        g_reader_set = true;
    }
    tc32::TcRegistry::Instance().OnShpRetrieved(filename, shp_memory);
}

void Tc32_On_Shp_Loaded(char const * filename, void const * shp_memory) {
    if (filename == NULL || shp_memory == NULL) return;
    if (!g_reader_set) {
        tc32::TcRegistry::Instance().SetReader(ReadSidecar);
        g_reader_set = true;
    }
    g_read_mixed = true;
    tc32::TcRegistry::Instance().OnShpRetrieved(filename, shp_memory);
    g_read_mixed = false;
}

bool Tc32_Would_Draw_Shape(Surface const & surface, ConvertClass & convert, ShapeSet const * shapefile, int shapenum,
                           ShapeFlags_Type flags, ShapeSet const * /*z_shapefile*/) {
    if ((flags & SHAPE_NO_TC32) != 0) return false;
    tc32::TcRegistry& reg = tc32::TcRegistry::Instance();
    if (!reg.Any()) return false;

    const tc32::TcSprite* sp = reg.Find(shapefile);
    if (sp == nullptr) return false;
    const tc32::TcFrameRT* tf = sp->GetFrame(shapenum);
    if (tf == nullptr || !tf->present) return false;

    LightConvertClass* lc = dynamic_cast<LightConvertClass*>(&convert);
    if (lc == nullptr || surface.Bytes_Per_Pixel() != 2) return false;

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

bool Tc32_Try_Draw_Shape(Surface & surface, ConvertClass & convert, ShapeSet const * shapefile, int shapenum,
                         int base_x, int base_y, Rect const & window, ShapeFlags_Type flags,
                         int height_offset, ZGradientType zgrad, int intensity, ShapeSet const * z_shapefile) {
    if ((flags & SHAPE_NO_TC32) != 0) return false;
    tc32::TcRegistry& reg = tc32::TcRegistry::Instance();
    if (!reg.Any() || z_shapefile != NULL) return false;

    const tc32::TcSprite* sp = reg.Find(shapefile);
    if (sp == nullptr) return false;
    const tc32::TcFrameRT* tf = sp->GetFrame(shapenum);
    if (tf == nullptr || !tf->present) return false;  // per-frame legacy fallback

    LightConvertClass* lc = dynamic_cast<LightConvertClass*>(&convert);
    if (lc == nullptr || surface.Bytes_Per_Pixel() != 2) return false;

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

    AlphaLightingRemapClass* alr = lit ? TcAlphaTable(lc->Tc_Levels()) : nullptr;
    // Dither is on by default (RGB565 destination); phase is the screen position of each pixel.
    tc32::TcBlitter<AlphaLightingRemapClass> blitter(&lc->TcLighting, alr, mode, z, true, true);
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
