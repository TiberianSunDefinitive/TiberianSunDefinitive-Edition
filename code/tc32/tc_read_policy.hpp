// ============================================================================
// OpenTS truecolor32 - policy for which HD pictures and frames are read ahead,
// listed for zoom warm-up, or kept shadow-only when a 3D model stands in.
// Header-only maths/policy, no engine dependencies.
// ============================================================================
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace tc32 {

// Frame selector passed from HdPictures::For_Each_Near to List_Wanted and Map_Tc_Demand.
inline constexpr int FRAME_ALL = -1;
inline constexpr int FRAME_SHADOWS_ONLY = -2;
inline constexpr int FRAME_1X_ONLY = -3;

enum class ReadMode : uint8_t {
    Full,        // Read ahead and build body + shadow frames.
    ShadowOnly,  // 3D model draws the body; only shadow frames are drawn from the picture.
    Skip,        // 3D model draws everything (including shadow); load nothing unless a fallback draws it.
};

struct TerrainReadFacts {
    bool gpu_mesh_available = false;
    bool has_tree_mesh = false;        // TreeMesh::Find(type, form, model)
    bool is_large_crystal = false;     // Tiberium3D::Is_Large_Crystal(type)
    bool is_signal = false;            // type.Has_Traffic_Signal()
    bool is_on_fire = false;           // terrain.IsOnFire (needs flames from body picture)
    bool is_crumbling = false;         // terrain.IsCrumbling
    bool is_damaged_monolith = false;  // is_large_crystal && Strength < 2
    bool is_editor = false;            // Debug_Map / Editor_Draw_It
    bool is_ghost = false;             // GpuSprite_Ghost_Open()
    bool mesh_room_low = false;        // GpuMesh_Remaining_Room() <= TreeMesh::ROOM_FOR_OTHERS
};

inline ReadMode TerrainReadMode(const TerrainReadFacts& f) {
    if (!f.gpu_mesh_available || f.is_editor || f.is_ghost || f.mesh_room_low || f.is_signal) {
        return ReadMode::Full;
    }
    if (f.has_tree_mesh) {
        return (f.is_on_fire || f.is_crumbling) ? ReadMode::Full : ReadMode::ShadowOnly;
    }
    if (f.is_large_crystal) {
        return (f.is_on_fire || f.is_crumbling || f.is_damaged_monolith) ? ReadMode::Full : ReadMode::Skip;
    }
    return ReadMode::Full;
}

struct OverlayReadFacts {
    bool gpu_mesh_available = false;
    bool is_bridge_3d = false;    // Bridge3D / NarrowBridge3D / LowBridge3D / Suspension3D covers it
    bool is_tiberium_3d = false;  // Tiberium3D::Is_Field_Cell covers it
    bool is_editor = false;       // Debug_Map
};

inline ReadMode OverlayReadMode(const OverlayReadFacts& f) {
    if (!f.gpu_mesh_available || f.is_editor) {
        return ReadMode::Full;
    }
    if (f.is_bridge_3d || f.is_tiberium_3d) {
        return ReadMode::Skip;
    }
    return ReadMode::Full;
}

struct AnimReadFacts {
    bool gpu_mesh_available = false;
    bool is_building_anim = false;
    bool hidden_by_3d = false;      // Building3D::Hides_Building_Anim || Vehicle3D::Hides_Building_Anim
    bool is_large_crystal = false;  // Tiberium3D::Is_Large_Crystal(anim_type)
    bool is_editor = false;         // Debug_Map
};

inline ReadMode AnimReadMode(const AnimReadFacts& f) {
    if (!f.gpu_mesh_available || f.is_editor) {
        return ReadMode::Full;
    }
    if ((f.is_building_anim && f.hidden_by_3d) || f.is_large_crystal) {
        return ReadMode::Skip;
    }
    return ReadMode::Full;
}

// Translates a frame selector (FRAME_ALL, FRAME_SHADOWS_ONLY, FRAME_1X_ONLY, or a single frame index) into [first, last).
inline void FrameRange(int frame_arg, int frame_count, int& out_first, int& out_last) {
    if (frame_count <= 0) {
        out_first = out_last = 0;
        return;
    }
    if (frame_arg == FRAME_ALL || frame_arg == FRAME_1X_ONLY) {
        out_first = 0;
        out_last = frame_count;
    } else if (frame_arg == FRAME_SHADOWS_ONLY) {
        if (frame_count < 2) {
            out_first = out_last = 0;
        } else {
            out_first = frame_count / 2;
            out_last = frame_count;
        }
    } else if (frame_arg >= 0 && frame_arg < frame_count) {
        out_first = frame_arg;
        out_last = frame_arg + 1;
    } else {
        out_first = out_last = 0;
    }
}

// Frame selector for a visible building animation in For_Each_Near: a sign panel whose 3D wall will take a sheet
// needs only 1x frames (for light scans) and stays off the sprite page.
inline int SignPanelListFrame(bool gpu_mesh_available, bool is_editor, bool is_building_anim,
                              bool is_panel, bool building_stands_in, bool sheet_takes) {
    if (gpu_mesh_available && !is_editor && is_building_anim && is_panel && building_stands_in && sheet_takes) {
        return FRAME_1X_ONLY;
    }
    return FRAME_ALL;
}

// Whether 3D bridge models draw the whole bridge collapse and wreck for this theater ending, making the 2D wreck
// picture preload unnecessary.
inline bool BridgeWreckHas3D(bool gpu_mesh_available, bool building3d_enabled, bool is_editor,
                             const char* bridge_ending, bool is_suspension) {
    if (!gpu_mesh_available || !building3d_enabled || is_editor || bridge_ending == nullptr) {
        return false;
    }
    if (is_suspension) {
        return std::strcmp(bridge_ending, "_PNW") == 0 || std::strcmp(bridge_ending, "_TKY") == 0;
    }
    return bridge_ending[0] == '\0'
        || std::strcmp(bridge_ending, "_W") == 0
        || std::strcmp(bridge_ending, "_PNW") == 0
        || std::strcmp(bridge_ending, "_TKY") == 0;
}

// True when the shown view centre moved by more than half a screen between two pictures, so new HD frames
// should be paced like a density change rather than built all at once on the drawing thread.
inline bool ViewJumped(bool had_view, int prev_cx, int prev_cy, int cx, int cy, int view_w, int view_h) {
    if (!had_view || view_w <= 0 || view_h <= 0) {
        return false;
    }
    const int64_t dx = std::abs(int64_t(cx) - int64_t(prev_cx));
    const int64_t dy = std::abs(int64_t(cy) - int64_t(prev_cy));
    return (dx * 2 > int64_t(view_w)) || (dy * 2 > int64_t(view_h));
}

// On a theatre change between matches, release valid models that the new match's preload did not ask for
// (LastUsedPicture older than the preload mark) and that do not have an in-flight wreck job.
inline bool ShouldReleaseModelOnTheaterChange(bool valid, uint32_t last_used, uint32_t match_mark, bool wreck_queued) {
    return valid && !wreck_queued && last_used < match_mark;
}

}  // namespace tc32
