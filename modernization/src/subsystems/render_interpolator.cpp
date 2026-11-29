// ============================================================================
// OpenTS Modernization - Render Interpolator Ring Buffer (60-240+ FPS)
// File: render_interpolator.cpp
// ============================================================================

#include "opents/subsystems/render_interpolator.hpp"

namespace opents::subsystems {

void RenderInterpolator::OnSimulationTickStart() {
    for (auto& [id, record] : entities_) {
        // Advance ring buffer: current authoritative state becomes previous reference
        record.prev_snapshot = record.curr_snapshot;
        // Reset transient per-tick flags
        record.curr_snapshot.teleported_this_tick = false;
    }
}

void RenderInterpolator::PushEntitySnapshot(uint32_t entity_id, const gfx::EntitySimSnapshot& snapshot) {
    auto it = entities_.find(entity_id);
    if (it == entities_.end()) {
        EntityRenderStateRecord record{};
        record.entity_id = entity_id;
        record.prev_snapshot = snapshot;
        record.curr_snapshot = snapshot;
        record.active = true;
        entities_.emplace(entity_id, record);
    } else {
        it->second.curr_snapshot = snapshot;
        it->second.active = true;
    }
}

void RenderInterpolator::RemoveEntity(uint32_t entity_id) {
    entities_.erase(entity_id);
}

gfx::InterpolatedRenderTransform RenderInterpolator::EvaluateEntity(
    uint32_t entity_id,
    float frame_alpha,
    bool classic_1999_mode) const noexcept
{
    auto it = entities_.find(entity_id);
    if (it == entities_.end() || !it->second.active) {
        return gfx::InterpolatedRenderTransform{};
    }

    return gfx::EvaluateRenderState(
        it->second.prev_snapshot,
        it->second.curr_snapshot,
        frame_alpha,
        classic_1999_mode);
}

} // namespace opents::subsystems
