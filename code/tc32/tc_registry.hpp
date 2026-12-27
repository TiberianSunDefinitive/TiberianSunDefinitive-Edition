// ============================================================================
// OpenTS truecolor32 - sidecar registry (Stage 1) and runtime frame expansion.
// Engine hook: MixFileClass::Retrieve / Retrieve_Or_Loose call OnShpRetrieved()
// after a successful SHP lookup (patched copy in engine_copy\patched\mixfile.cpp).
// Draw_Shape asks Find(shapefile) and GetFrame(shapenum).
// Single render thread assumed (frames are expanded lazily without locking).
// ============================================================================
#pragma once

#include "tc32/tc32.hpp"
#include "tc32/tc_light.hpp"
#include "tc32/tc_look.hpp"

#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace tc32 {

struct TcFrameRT {
    bool present = false;  // false -> caller must use the legacy SHP frame
    bool shadow = false;
    bool partial_alpha = false;
    bool panes = false;    // Its emissive texels are lit window panes (tc32.hpp FF_PANES).
    bool neon = false;     // Its emissive texels are true-color neon signs (tc32.hpp FF_NEON).
    bool narrow_rim = false;  // A shadow of art with soft shadows whose own rim is hardly wider than a pixel. Told of the scale 1 frame only.
    int x = 0, y = 0;      // top-left of the pixels in logical (scale 1) canvas coordinates
    int w = 0, h = 0;      // size in logical pixels (0 = empty frame, draws nothing)
    std::vector<TcTexel> texels;  // A shadow's: a = its strength (whole where the art has hard shadows, tc32.hpp SoftShadows), r = the alpha of the art.
    // The file frame this was reduced from, its scale, and where its first texel lies from the top left of texels (in file texels).
    const Tc32Frame* source = nullptr;
    const Tc32File* file = nullptr;
    int scale = 1;
    int source_dx = 0, source_dy = 0;
};

class TcSprite {
public:
    std::string name;
    int look = 0;  // Which file it is: 0 for NAME.TC32, 1 for NAME_2.TC32.
    int form = 0;           // Its place in the row of a picture's forms (TcRegistry::BindForms), 0 for the picture itself.
    Tc32File file;
    // Frame i expanded to scale 1; nullptr only if i is out of range. Check ->present.
    const TcFrameRT* GetFrame(int i) const;
    // Frame i expanded to target_scale (1, 2, or 4, capped to file.scale), aligned to GetFrame(i)'s logical bounds.
    const TcFrameRT* GetFrameScaled(int i, int target_scale, int* out_scale = nullptr) const;

private:
    mutable std::vector<TcFrameRT> frames_;
    mutable std::vector<char> built_;
    mutable std::vector<TcFrameRT> frames_2x_;
    mutable std::vector<char> built_2x_;
    mutable std::vector<TcFrameRT> frames_4x_;
    mutable std::vector<char> built_4x_;
    void Build(int i) const;
    void BuildScaled(int i, int eff_scale, std::vector<TcFrameRT>& dst_frames, std::vector<char>& dst_built) const;
};

class TcRegistry {
public:
    typedef bool (*ReadFn)(const char* sidecar_name, std::vector<uint8_t>& out);
    typedef void (*LogFn)(const char* line);

    static TcRegistry& Instance();

    // plain reads "E1.TC32", art of every theatre and visual mode. hd reads what stands in for it while HD art is shown, by its name in upper
    // case below the HD folder ("SPRITES\\E1.TC32", "TERRAIN\\TEM\\ITEMS\\TREE01.TC32") or loose ("TREE01.TEM.TC32").
    void SetReader(ReadFn plain, ReadFn hd = nullptr) { reader_ = plain; hd_reader_ = hd; }
    void SetLog(LogFn fn) { log_ = fn; }
    // For each theatre the file extension of its art, then those of the theatres it builds on.
    void SetTheaters(std::vector<std::vector<std::string>> chains) { theaters_ = std::move(chains); }
    struct Reading {
        int theater = -1;           // The one the map is in, or -1.
        bool hd = true;             // Read its HD art now too, else when Find is first asked for it.
        bool read_now = true;       // Else no sidecar is read before it is asked for: a picture nobody draws in true colour costs no file.
        bool mixed = false;         // The plain reader may look in the MIX files too (Reading_Mixed).
    };
    // shp_mem points at the loaded ShapeSet (short Flags, Width, Height, Count, ...). An address that holds another file than
    // before is decided afresh.
    void OnShpRetrieved(const char* filename, const void* shp_mem, const Reading& how);
    void OnShpRetrieved(const char* filename, const void* shp_mem) { OnShpRetrieved(filename, shp_mem, Reading()); }
    // The sidecar a loaded SHP is drawn from: with hd its HD art, else (and without any) its plain one. form is the number of
    // a further form of the HD art, taken modulo the number of forms there are.
    // A plain picture with further looks (E1_2.TC32) is the one of the object being drawn (SetWearer), or look 0 outside of one.
    // The memory must hold the SHP still, here and in the questions below.
    const TcSprite* Find(const void* shp_mem, bool hd = false, int theater = -1, int form = 0);
    // The number of the object whose pictures are asked for from now on; returns the one before.
    std::optional<uint32_t> SetWearer(std::optional<uint32_t> object) { std::swap(wearer_, object); return object; }
    // Of the plain picture.
    int Looks(const void* shp_mem);
    // Which file the object's look comes from: 0 for NAME.TC32, 1 for NAME_2.TC32. 0 without a picture.
    int LookFileOf(const void* shp_mem, uint32_t object);
    // From now on, also after a Release, everyone wears look 0 of this SHP: its further looks are SHPs of their own.
    void KeepFirstLook(const void* shp_mem);
    // How many forms Find has to give, the picture itself included.
    int Forms(const void* shp_mem, bool hd, int theater);
    // Before the memory of a loaded SHP is given back.
    void Forget(const void* shp_mem) { entries_.erase(shp_mem); }
    // The same, and its plain sidecar may go: ReleaseDropped gives it back unless an SHP of that name was drawn again before. True when
    // one went, whose frames nobody may use any more.
    void Drop(const void* shp_mem);
    bool ReleaseDropped();
    // Never use this picture's sidecars (another file they belong with is missing).
    void Refuse(const char* filename);
    // Drops every plain sidecar; what is asked for is read again. True when there were any: pointers to them are void then.
    bool Release();
    bool Reading_Mixed() const { return reading_mixed_; }
    // Gives back the HD art that belongs to theatres the map in play does not build on, and without hd all of it. Cheap to call
    // every frame: it does something only after a change. True when art went, whose frames nobody may use any more.
    bool ReleaseHd(int theater, bool hd);
    // Where the HD art of an art file may lie, the best place first.
    std::vector<std::string> HdNames(const std::string& name, int theater) const;
    // The file of a further form (1 for the first) of a HD picture that was made for one theatre: "SPRITES\\TREE01~B.PNW.TC32"
    // beside "SPRITES\\TREE01.PNW.TC32". Empty for art of all theatres.
    std::string FormName(const std::string& side, int form) const;
    enum { MAX_FORMS = 8 };     // The picture itself and ~B to ~H.
    bool Any() const { return !entries_.empty(); }

    // Diagnostics for tests / log.
    int loaded() const { return loaded_; }
    int rejected() const { return rejected_; }
    const std::string& last_message() const { return last_message_; }
    const std::string& last_rejection() const { return last_rejection_; }
    void ResetForTests();

private:
    enum { NOT_YET = -2 };      // No theatre so far; -1 stands for a map without one.
    // What was read of one name: look 0 first, then the further looks that fit it. Empty: no picture.
    struct LookFiles {
        std::vector<std::unique_ptr<TcSprite>> sprites;
        bool searched = false;      // For further looks.
    };
    struct Entry {
        std::string file;           // The file at this address, as it was retrieved.
        std::string name;           // The same without its folder and in upper case, "E1.SHP".
        const LookFiles* looks = nullptr;   // Null: no plain picture, or not settled.
        bool settled = false;       // Whether the plain picture was looked for.
        bool mixed = false;
        bool first_only = false;    // KeepFirstLook.
        int Count() const { return !looks ? 0 : first_only ? 1 : (int)looks->sprites.size(); }
        int hd = -1;            // Its place in sprites_.
        std::vector<int> forms;   // Of hd's further forms, by their place in the row.
        int theater = NOT_YET;  // The theatre hd was looked up for.
    };

    bool IsTheaterArt(const std::string& ext) const;
    std::string TheaterOf(const std::string& side) const;
    // The entry of an address, its plain sidecars read; null for one never noted.
    const Entry* Settled(const void* shp_mem);
    void Settle(Entry& e, const void* shp_mem);
    LookFiles& ReadFirst(const std::string& stem, bool mixed);
    void ReadFurther(const std::string& stem, bool mixed, LookFiles& looks);
    void BindHd(Entry& e, const void* shp_mem, int theater);
    void BindForms(Entry& e, const std::string& side, const void* shp_mem);
    void Reject(const std::string& message, const std::string& as);
    std::unique_ptr<TcSprite> Load(ReadFn reader, const std::string& side, bool& found, const std::string& as = std::string());
    int LoadHd(const std::string& side, bool& found);
    bool Fits(const TcSprite& sprite, const std::string& side, const void* shp_mem);
    void Log(const std::string& line) const { if (log_) log_(line.c_str()); }

    ReadFn reader_ = nullptr, hd_reader_ = nullptr;
    LogFn log_ = nullptr;
    std::optional<uint32_t> wearer_;
    bool reading_mixed_ = false;
    int loaded_ = 0, rejected_ = 0;
    std::string last_message_, last_rejection_;
    std::vector<std::vector<std::string>> theaters_;
    std::unordered_map<const void*, Entry> entries_;    // By shp_mem.
    std::unordered_map<std::string, LookFiles> plain_files_;    // Plain pictures looked for so far, by the SHP's name without its extension.
    std::unordered_set<std::string> dropped_;           // Those of them that ReleaseDropped has to look at.
    std::unordered_set<std::string> refused_;           // Likewise, without a folder.
    std::unordered_map<std::string, int> hd_files_;     // HD files read so far -> index in sprites_, or -1.
    std::vector<std::unique_ptr<TcSprite>> sprites_;    // The HD art read. Null where the art was given back.
    int kept_theater_ = NOT_YET;                        // What ReleaseHd last left the HD art for.
    bool kept_hd_ = true;
};

}  // namespace tc32
