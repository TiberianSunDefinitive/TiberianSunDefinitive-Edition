// ============================================================================
// OpenTS Modernization - Render Interpolator Ring Buffer (60-240+ FPS)
// File: render_interpolator.hpp
// ============================================================================
#pragma once

#include "opents/gfx/opents_voxel_terrain_pipeline.hpp"

#include <cstdint>
#include <cstddef>
#include <vector>
#include <unordered_map>
#include <span>

namespace opents::subsystems {

struct EntityRenderStateRecord {
    uint32_t                 entity_id{0};
    gfx::EntitySimSnapshot   prev_snapshot{};
    gfx::EntitySimSnapshot   curr_snapshot{};
    bool                     active{true};
};

class RenderInterpolator {
public:
    RenderInterpolator() = default;

    // Called authoritative simulation tick (15 FPS default)
    void OnSimulationTickStart();
    void PushEntitySnapshot(uint32_t entity_id, const gfx::EntitySimSnapshot& snapshot);
    void RemoveEntity(uint32_t entity_id);

    // Called per rendered frame (e.g. 60 FPS, 144 FPS, 240+ FPS)
    [[nodiscard]] gfx::InterpolatedRenderTransform EvaluateEntity(
        uint32_t entity_id,
        float frame_alpha,
        bool classic_1999_mode) const noexcept;

    void Clear() noexcept { entities_.clear(); }
    [[nodiscard]] size_t GetTrackedEntityCount() const noexcept { return entities_.size(); }

private:
    std::unordered_map<uint32_t, EntityRenderStateRecord> entities_;
};

} // namespace opents::subsystems
