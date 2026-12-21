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

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace tc32 {

struct TcFrameRT {
    bool present = false;  // false -> caller must use the legacy SHP frame
    bool shadow = false;
    bool partial_alpha = false;
    int x = 0, y = 0;      // top-left of the pixels in logical (scale 1) canvas coordinates
    int w = 0, h = 0;      // size in logical pixels (0 = empty frame, draws nothing)
    std::vector<TcTexel> texels;
    // The file frame this was reduced from, its scale, and where its first texel lies from the top left of texels (in file texels).
    const Tc32Frame* source = nullptr;
    const Tc32File* file = nullptr;
    int scale = 1;
    int source_dx = 0, source_dy = 0;
};

class TcSprite {
public:
    std::string name;
    Tc32File file;
    // Frame i expanded to scale 1; nullptr only if i is out of range. Check ->present.
    const TcFrameRT* GetFrame(int i) const;

private:
    mutable std::vector<TcFrameRT> frames_;
    mutable std::vector<char> built_;
    void Build(int i) const;
};

class TcRegistry {
public:
    typedef bool (*ReadFn)(const char* sidecar_name, std::vector<uint8_t>& out);

    static TcRegistry& Instance();

    void SetReader(ReadFn fn) { reader_ = fn; }
    // shp_mem points at the loaded ShapeSet (short Flags, Width, Height, Count, ...).
    void OnShpRetrieved(const char* filename, const void* shp_mem);
    const TcSprite* Find(const void* shp_mem) const;
    bool Any() const { return any_; }

    // Diagnostics for tests / log.
    int loaded() const { return loaded_; }
    int rejected() const { return rejected_; }
    const std::string& last_message() const { return last_message_; }
    void ResetForTests();

private:
    ReadFn reader_ = nullptr;
    bool any_ = false;
    int loaded_ = 0, rejected_ = 0;
    std::string last_message_;
    std::unordered_map<const void*, int> seen_;  // shp_mem -> index in sprites_, or -1
    std::vector<std::unique_ptr<TcSprite>> sprites_;
};

}  // namespace tc32
