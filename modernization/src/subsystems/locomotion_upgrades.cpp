// ============================================================================
// OpenTS Modernization - Locomotion & Pathfinding Modernization Subsystem
// File: locomotion_upgrades.cpp
// ============================================================================
#include "opents/subsystems/locomotion_upgrades.hpp"

#include <cmath>
#include <algorithm>

namespace opents::subsystems {

// ============================================================================
// 1. Continuous Destination Check Subsystem
// ============================================================================

void ContinuousDestinationTracker::ClearOrders() noexcept {
    active_order_.reset();
    pending_queue_.clear();
    reeval_count_ = 0;
    completed_waypoints_ = 0;
    orders_preserved_ = true;
}

void ContinuousDestinationTracker::SetInitialOrder(const QueuedMovementOrder& primary_order) {
    active_order_ = primary_order;
}

void ContinuousDestinationTracker::EnqueueOrder(const QueuedMovementOrder& order) {
    if (!active_order_.has_value()) {
        active_order_ = order;
    } else {
        pending_queue_.push_back(order);
    }
}

bool ContinuousDestinationTracker::StepSimulation(
    const std::unordered_map<uint32_t, CellCoord>& live_entities,
    CellCoord current_unit_cell,
    bool is_current_destination_blocked)
{
    if (!active_order_.has_value()) {
        if (!pending_queue_.empty()) {
            active_order_ = pending_queue_.front();
            pending_queue_.pop_front();
        } else {
            return false;
        }
    }

    if (!enabled_) {
        // Stock TS Purist Mode:
        // Polling or updating waypoints in vanilla causes queued orders to be dropped/wiped.
        if (!pending_queue_.empty()) {
            orders_preserved_ = false;
            pending_queue_.clear(); // Vanilla bug: queued orders are clobbered!
        }

        // Entity movement is not tracked continuously
        if (current_unit_cell == active_order_->target_cell) {
            completed_waypoints_++;
            active_order_.reset();
        }
        return true;
    }

    // Modern Mode: ContinuousDestinationCheck == true
    orders_preserved_ = true;

    // 1. Dynamic entity tracking: validate moving target coordinates per simulation step
    if (active_order_->target_entity_id != 0) {
        const auto it = live_entities.find(active_order_->target_entity_id);
        if (it != live_entities.end()) {
            if (it->second != active_order_->target_cell) {
                active_order_->target_cell = it->second;
                reeval_count_++;
            }
        }
    }

    // 2. Destination validation under blockage
    if (is_current_destination_blocked) {
        reeval_count_++;
    }

    // 3. Waypoint advancement without losing queued orders
    if (current_unit_cell == active_order_->target_cell) {
        completed_waypoints_++;
        if (!pending_queue_.empty()) {
            active_order_ = pending_queue_.front();
            pending_queue_.pop_front();
        } else {
            active_order_.reset();
        }
    }

    return true;
}

std::optional<QueuedMovementOrder> ContinuousDestinationTracker::GetActiveOrder() const noexcept {
    return active_order_;
}

size_t ContinuousDestinationTracker::GetQueuedOrderCount() const noexcept {
    return pending_queue_.size();
}

bool ContinuousDestinationTracker::HasActiveDestination() const noexcept {
    return active_order_.has_value();
}

// ============================================================================
// 2. Instant Straight Track Stop Subsystem
// ============================================================================

void DriveTrackStopController::StartTrack(
    DriveTrackType type,
    int32_t track_num,
    int32_t max_points,
    int32_t speed_leptons,
    CellCoord from_cell,
    CellCoord to_cell)
{
    current_track_type_ = type;
    track_number_ = track_num;
    track_index_ = 0;
    max_track_points_ = (max_points > 0) ? max_points : 16;
    speed_ = speed_leptons;
    from_cell_ = from_cell;
    to_cell_ = to_cell;
    current_pos_ = WorldCoord{
        from_cell.x * kLeptonsPerCell + kCellCenterLeptonOffset,
        from_cell.y * kLeptonsPerCell + kCellCenterLeptonOffset,
        0
    };
    is_driving_ = true;
    last_overshoot_leptons_ = 0;
}

void DriveTrackStopController::AdvanceTrackProgress(int32_t steps) {
    if (!is_driving_) return;

    track_index_ += steps;
    if (track_index_ >= max_track_points_) {
        track_index_ = max_track_points_;
        current_pos_ = WorldCoord{
            to_cell_.x * kLeptonsPerCell + kCellCenterLeptonOffset,
            to_cell_.y * kLeptonsPerCell + kCellCenterLeptonOffset,
            0
        };
    } else {
        const float t = static_cast<float>(track_index_) / static_cast<float>(max_track_points_);
        const float start_x = static_cast<float>(from_cell_.x * kLeptonsPerCell + kCellCenterLeptonOffset);
        const float start_y = static_cast<float>(from_cell_.y * kLeptonsPerCell + kCellCenterLeptonOffset);
        const float end_x = static_cast<float>(to_cell_.x * kLeptonsPerCell + kCellCenterLeptonOffset);
        const float end_y = static_cast<float>(to_cell_.y * kLeptonsPerCell + kCellCenterLeptonOffset);

        current_pos_.x = static_cast<int32_t>(std::round(start_x + t * (end_x - start_x)));
        current_pos_.y = static_cast<int32_t>(std::round(start_y + t * (end_y - start_y)));
    }
}

int32_t DriveTrackStopController::HandleReadyToNextMissionStop() {
    if (!is_driving_) {
        last_overshoot_leptons_ = 0;
        return 0;
    }

    if (enabled_) {
        // Phobos InstantStraightTrackStop:
        // On straight tracks, stops immediately on ReadyToNextMission / cancel without gliding overshoot!
        if (current_track_type_ == DriveTrackType::Straight) {
            is_driving_ = false;
            speed_ = 0;
            track_number_ = -1;
            track_index_ = -1;
            last_overshoot_leptons_ = 0;
            return 0;
        } else {
            // Turning tracks settle facing before stopping
            is_driving_ = false;
            speed_ = 0;
            track_number_ = -1;
            last_overshoot_leptons_ = 0;
            return 0;
        }
    }

    // Stock TS Purist Mode:
    // Glides through the remainder of the straight track, overshooting by remaining track leptons!
    const int32_t remaining_steps = (std::max)(0, max_track_points_ - track_index_);
    const int32_t overshoot = (remaining_steps * kLeptonsPerCell) / max_track_points_;
    last_overshoot_leptons_ = (overshoot > 0) ? overshoot : 64;

    current_pos_.x += last_overshoot_leptons_;
    is_driving_ = false;
    speed_ = 0;
    return last_overshoot_leptons_;
}

// ============================================================================
// 3. Blockage Path Delay Subsystem
// ============================================================================

void BlockagePathDelayController::OnBlockageEncountered() {
    is_pathing_around_blockage_ = true;
    remaining_delay_frames_ = configured_delay_frames_;
}

void BlockagePathDelayController::Tick() {
    if (is_pathing_around_blockage_ && remaining_delay_frames_ > 0) {
        --remaining_delay_frames_;
    }
}

bool BlockagePathDelayController::ShouldRetryPath() const noexcept {
    return is_pathing_around_blockage_ && remaining_delay_frames_ == 0;
}

void BlockagePathDelayController::OnPathRetryStarted() noexcept {
    if (ShouldRetryPath()) {
        is_pathing_around_blockage_ = false;
        ++retries_triggered_;
    }
}

// ============================================================================
// 4. Balloon Hover Pathing & Clearance Subsystem
// ============================================================================

bool BalloonHoverNavigator::CanHoverTraverse(
    CellCoord from_cell,
    CellCoord to_cell,
    const TerrainCellInfo& from_tile,
    const TerrainCellInfo& to_tile) const noexcept
{
    (void)from_cell;
    (void)to_cell;

    if (to_tile.kind == TerrainTileKind::ImpassableRock) {
        return false;
    }

    if (enabled_) {
        // Modern BalloonHoverPathingFix:
        // 1. Detect and avoid bridge pillars underneath / adjacent to bridges
        if (to_tile.kind == TerrainTileKind::BridgePillar || to_tile.has_bridge_pillar) {
            return false;
        }

        // 2. Detect cliff edges and avoid sheer vertical height drops (> 1 elevation level)
        const int32_t elev_diff = std::abs(to_tile.elevation_level - from_tile.elevation_level);
        if (to_tile.kind == TerrainTileKind::CliffEdge || elev_diff > 1) {
            return false;
        }

        // 3. Allow valid water, shore, clear ground, and bridge deck traversing
        return true;
    }

    // Stock TS Purist Mode:
    // Buggy check: ignores bridge pillars and allows pathing into bridge pillars
    // and sheer cliff drops, causing hovercraft cluster deadlocks!
    if (to_tile.kind == TerrainTileKind::BridgePillar || to_tile.has_bridge_pillar) {
        return true; // Bug in purist: steps into pillar and gets trapped!
    }
    if (to_tile.kind == TerrainTileKind::CliffEdge) {
        return true; // Bug in purist: falls off cliff into deadlock!
    }

    return true;
}

std::vector<CellCoord> BalloonHoverNavigator::PlanHoverDetourAroundObstacle(
    CellCoord current,
    CellCoord target,
    const std::unordered_map<CellCoord, TerrainCellInfo, CellCoordHash>& map_tiles,
    const std::vector<CellCoord>& friendly_hover_positions) const
{
    std::vector<CellCoord> path;
    CellCoord curr = current;

    // Deterministic greedy path step with obstacle avoidance
    for (int iter = 0; iter < 100 && curr != target; ++iter) {
        const int32_t dx = (target.x > curr.x) ? 1 : ((target.x < curr.x) ? -1 : 0);
        const int32_t dy = (target.y > curr.y) ? 1 : ((target.y < curr.y) ? -1 : 0);

        // Candidate steps: primary direction, horizontal detour, vertical detour
        std::vector<CellCoord> candidates = {
            CellCoord{curr.x + dx, curr.y + dy},
            CellCoord{curr.x + dx, curr.y},
            CellCoord{curr.x, curr.y + dy},
            CellCoord{curr.x - dy, curr.y + dx}, // Orthogonal detour
            CellCoord{curr.x + dy, curr.y - dx}
        };

        bool found_step = false;
        for (const auto& next : candidates) {
            auto it_to = map_tiles.find(next);
            TerrainCellInfo to_tile{};
            if (it_to != map_tiles.end()) {
                to_tile = it_to->second;
            }

            auto it_from = map_tiles.find(curr);
            TerrainCellInfo from_tile{};
            if (it_from != map_tiles.end()) {
                from_tile = it_from->second;
            }

            if (CanHoverTraverse(curr, next, from_tile, to_tile)) {
                // Avoid friendly vehicle cluster congestion
                bool congested = false;
                for (const auto& friendly : friendly_hover_positions) {
                    if (friendly == next) {
                        congested = true;
                        break;
                    }
                }

                if (!congested) {
                    curr = next;
                    path.push_back(curr);
                    found_step = true;
                    break;
                }
            }
        }

        if (!found_step) {
            break; // No clear detour found
        }
    }

    return path;
}

// ============================================================================
// 5. Fix Piggyback State Subsystem
// ============================================================================

void PiggybackStateManager::RegisterUnit(uint32_t unit_id, CellCoord initial_cell) {
    PiggybackedEntityRecord rec{};
    rec.unit_id = unit_id;
    rec.source_cell = initial_cell;
    rec.current_cell = initial_cell;
    rec.is_piggybacking = false;
    rec.is_powered = true;
    rec.is_locomotor_unlocked = true;
    rec.is_suspended_airborne = false;

    units_[unit_id] = rec;
    cell_occupation_bits_[initial_cell] = true;
    ghost_cells_[initial_cell] = false;
}

bool PiggybackStateManager::BeginPiggybackLift(uint32_t unit_id, PiggybackLiftSource lift_source) {
    auto it = units_.find(unit_id);
    if (it == units_.end()) return false;

    auto& rec = it->second;
    rec.is_piggybacking = true;
    rec.is_suspended_airborne = true;
    rec.source_cell = rec.current_cell;
    rec.source_type = lift_source;

    if (enabled_) {
        // Modern FixPiggybackState:
        // Source cell is immediately unoccupied when lifted by Chrono or Magnetron!
        cell_occupation_bits_[rec.source_cell] = false;
        ghost_cells_[rec.source_cell] = false;
    } else {
        // Stock TS Purist Mode:
        // Leaves source cell marked as occupied! Other units cannot enter this empty cell.
        cell_occupation_bits_[rec.source_cell] = true;
        ghost_cells_[rec.source_cell] = true; // GHOST CELL BUG
    }

    return true;
}

bool PiggybackStateManager::EndPiggybackDrop(uint32_t unit_id, CellCoord landing_cell) {
    auto it = units_.find(unit_id);
    if (it == units_.end()) return false;

    auto& rec = it->second;
    rec.is_piggybacking = false;
    rec.is_suspended_airborne = false;
    rec.current_cell = landing_cell;

    if (enabled_) {
        // Modern FixPiggybackState:
        // Restores Power_On, unlocks locomotor, cleanly occupies landing cell
        rec.is_powered = true;
        rec.is_locomotor_unlocked = true;
        cell_occupation_bits_[landing_cell] = true;
        cell_occupation_bits_[rec.source_cell] = false;
        ghost_cells_[rec.source_cell] = false;
    } else {
        // Stock TS Purist Mode:
        // Locomotor remains unpowered / locked, leaving unit unresponsive
        rec.is_powered = false; // Power_On bug
        rec.is_locomotor_unlocked = false;
        cell_occupation_bits_[landing_cell] = true;
        // Source cell still has ghost cell bit set
    }

    return true;
}

bool PiggybackStateManager::IsCellOccupied(CellCoord cell) const noexcept {
    auto it = cell_occupation_bits_.find(cell);
    return (it != cell_occupation_bits_.end()) ? it->second : false;
}

bool PiggybackStateManager::IsUnitPowered(uint32_t unit_id) const noexcept {
    auto it = units_.find(unit_id);
    return (it != units_.end()) ? it->second.is_powered : false;
}

bool PiggybackStateManager::IsUnitLocomotorUnlocked(uint32_t unit_id) const noexcept {
    auto it = units_.find(unit_id);
    return (it != units_.end()) ? it->second.is_locomotor_unlocked : false;
}

bool PiggybackStateManager::HasGhostCellBugOccurred(CellCoord source_cell) const noexcept {
    auto it = ghost_cells_.find(source_cell);
    return (it != ghost_cells_.end()) ? it->second : false;
}

// ============================================================================
// 6. Preserve Glide On Fire Subsystem
// ============================================================================

void HoverGlideController::SetVelocity(int32_t vx_leptons, int32_t vy_leptons) noexcept {
    vx_ = vx_leptons;
    vy_ = vy_leptons;
}

void HoverGlideController::SetPosition(int32_t x_leptons, int32_t y_leptons) noexcept {
    pos_x_ = x_leptons;
    pos_y_ = y_leptons;
}

void HoverGlideController::OnFireAtTarget(CellCoord target_cell) {
    (void)target_cell;
    is_firing_ = true;
    fire_burst_timer_ = 8; // 8 simulation frames missile burst

    if (!enabled_) {
        // Stock TS Purist Mode:
        // Fires weapon -> calls Stop() / Set_Speed(0) -> immediate dead stop!
        vx_ = 0;
        vy_ = 0;
        glided_distance_while_firing_ = 0;
    } else {
        // Modern PreserveGlideOnFire:
        // Linear momentum and glide velocity vector are strictly preserved!
    }
}

void HoverGlideController::Tick() {
    if (is_firing_) {
        if (fire_burst_timer_ > 0) {
            --fire_burst_timer_;
        } else {
            is_firing_ = false;
        }
    }

    if (vx_ != 0 || vy_ != 0) {
        pos_x_ += vx_;
        pos_y_ += vy_;

        if (is_firing_) {
            const int32_t step_dist = static_cast<int32_t>(std::round(std::hypot(static_cast<float>(vx_), static_cast<float>(vy_))));
            glided_distance_while_firing_ += step_dist;
        }

        // Aerodynamic damping (decay towards rest)
        vx_ = static_cast<int32_t>(std::round(static_cast<float>(vx_) * damping_factor_));
        vy_ = static_cast<int32_t>(std::round(static_cast<float>(vy_) * damping_factor_));

        if (std::abs(vx_) < 2) vx_ = 0;
        if (std::abs(vy_) < 2) vy_ = 0;
    }
}

int32_t HoverGlideController::GetScalarSpeed() const noexcept {
    return static_cast<int32_t>(std::round(std::hypot(static_cast<float>(vx_), static_cast<float>(vy_))));
}

// ============================================================================
// Unified Subsystem Coordinator
// ============================================================================

LocomotionUpgradesSubsystem::LocomotionUpgradesSubsystem(const LocomotionUpgradesConfig& config) {
    ApplyConfig(config);
}

void LocomotionUpgradesSubsystem::ApplyConfig(const LocomotionUpgradesConfig& config) {
    config_ = config;
    destination_tracker_.SetEnabled(config_.continuous_destination_check);
    drive_stop_.SetEnabled(config_.instant_straight_track_stop);
    blockage_delay_.SetConfiguredDelay(config_.blockage_path_delay);
    hover_navigator_.SetEnabled(config_.balloon_hover_pathing_fix);
    piggyback_manager_.SetEnabled(config_.fix_piggyback_state);
    hover_glide_.SetEnabled(config_.preserve_glide_on_fire);
}

} // namespace opents::subsystems
