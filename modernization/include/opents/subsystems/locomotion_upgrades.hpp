// ============================================================================
// OpenTS Modernization - Locomotion & Pathfinding Modernization Subsystem
// File: locomotion_upgrades.hpp
// ============================================================================
#pragma once

#include <cstdint>
#include <cstddef>
#include <vector>
#include <deque>
#include <string>
#include <optional>
#include <unordered_map>
#include <span>

namespace opents::subsystems {

// Lepton & map geometry constants conforming to OpenTS coordinate conventions
constexpr int32_t kLeptonsPerCell = 256;
constexpr int32_t kCellCenterLeptonOffset = 128;
constexpr int32_t kLeptonsPerElevationLevel = 104;

// Default blockage path retry delay frames (15 FPS simulation rate)
constexpr uint32_t kPuristBlockagePathDelay = 60; // 4.0 seconds (Stock TS)
constexpr uint32_t kModernBlockagePathDelay = 15; // 1.0 second  (YR / Phobos)

// ============================================================================
// Basic Coordinate Types
// ============================================================================

struct CellCoord {
    int32_t x{0};
    int32_t y{0};

    constexpr bool operator==(const CellCoord& other) const noexcept {
        return x == other.x && y == other.y;
    }

    constexpr bool operator!=(const CellCoord& other) const noexcept {
        return !(*this == other);
    }
};

struct CellCoordHash {
    size_t operator()(const CellCoord& c) const noexcept {
        return (static_cast<size_t>(c.x) * 73856093u) ^ (static_cast<size_t>(c.y) * 19349663u);
    }
};

struct WorldCoord {
    int32_t x{0}; // Leptons
    int32_t y{0}; // Leptons
    int32_t z{0}; // Leptons

    constexpr bool operator==(const WorldCoord& other) const noexcept {
        return x == other.x && y == other.y && z == other.z;
    }

    constexpr bool operator!=(const WorldCoord& other) const noexcept {
        return !(*this == other);
    }
};

// ============================================================================
// Subsystem Configuration (Matching YRPARITY_COMPLETE.INI & ENGINE_HOOKS_SPEC.md)
// ============================================================================

struct LocomotionUpgradesConfig {
    bool     continuous_destination_check{true}; // ContinuousDestinationCheck
    bool     instant_straight_track_stop{true};  // InstantStraightTrackStop
    uint32_t blockage_path_delay{kModernBlockagePathDelay}; // BlockagePathDelay (15 vs 60)
    bool     balloon_hover_pathing_fix{true};    // BalloonHoverPathingFix
    bool     fix_piggyback_state{true};          // FixPiggybackState
    bool     preserve_glide_on_fire{true};       // PreserveGlideOnFire

    [[nodiscard]] static LocomotionUpgradesConfig ModernDefaults() noexcept {
        return LocomotionUpgradesConfig{
            .continuous_destination_check = true,
            .instant_straight_track_stop = true,
            .blockage_path_delay = kModernBlockagePathDelay,
            .balloon_hover_pathing_fix = true,
            .fix_piggyback_state = true,
            .preserve_glide_on_fire = true
        };
    }

    [[nodiscard]] static LocomotionUpgradesConfig PuristDefaults() noexcept {
        return LocomotionUpgradesConfig{
            .continuous_destination_check = false,
            .instant_straight_track_stop = false,
            .blockage_path_delay = kPuristBlockagePathDelay,
            .balloon_hover_pathing_fix = false,
            .fix_piggyback_state = false,
            .preserve_glide_on_fire = false
        };
    }
};

// ============================================================================
// 1. Continuous Destination Check Subsystem
// ============================================================================

struct QueuedMovementOrder {
    uint32_t  order_id{0};
    CellCoord target_cell{};
    uint32_t  target_entity_id{0}; // 0 if terrain cell destination
    bool      is_waypoint{false};
};

class ContinuousDestinationTracker {
public:
    ContinuousDestinationTracker() = default;

    void SetEnabled(bool enabled) noexcept { enabled_ = enabled; }
    [[nodiscard]] bool IsEnabled() const noexcept { return enabled_; }

    void ClearOrders() noexcept;
    void SetInitialOrder(const QueuedMovementOrder& primary_order);
    void EnqueueOrder(const QueuedMovementOrder& order);

    // Per-simulation step evaluation: validates target position & advances waypoints
    bool StepSimulation(
        const std::unordered_map<uint32_t, CellCoord>& live_entities,
        CellCoord current_unit_cell,
        bool is_current_destination_blocked = false);

    [[nodiscard]] std::optional<QueuedMovementOrder> GetActiveOrder() const noexcept;
    [[nodiscard]] size_t GetQueuedOrderCount() const noexcept;
    [[nodiscard]] bool HasActiveDestination() const noexcept;
    [[nodiscard]] uint32_t GetDestinationReevaluationCount() const noexcept { return reeval_count_; }
    [[nodiscard]] uint32_t GetCompletedWaypointsCount() const noexcept { return completed_waypoints_; }
    [[nodiscard]] bool WereQueuedOrdersPreserved() const noexcept { return orders_preserved_; }

private:
    bool enabled_{true};
    std::optional<QueuedMovementOrder> active_order_{std::nullopt};
    std::deque<QueuedMovementOrder> pending_queue_;
    uint32_t reeval_count_{0};
    uint32_t completed_waypoints_{0};
    bool orders_preserved_{true};
};

// ============================================================================
// 2. Instant Straight Track Stop Subsystem
// ============================================================================

enum class DriveTrackType : uint8_t {
    Straight = 0, // Track 0 / North-South / East-West straight cell traversal
    Turn45,       // 45 degree curve track
    Turn90,       // 90 degree sharp curve track
    None
};

class DriveTrackStopController {
public:
    DriveTrackStopController() = default;

    void SetEnabled(bool enabled) noexcept { enabled_ = enabled; }
    [[nodiscard]] bool IsEnabled() const noexcept { return enabled_; }

    void StartTrack(DriveTrackType type, int32_t track_num, int32_t max_points, int32_t speed_leptons, CellCoord from_cell, CellCoord to_cell);
    void AdvanceTrackProgress(int32_t steps = 1);

    // Stop trigger: ReadyToNextMission / cancel order
    // Returns the glide overshoot in leptons (0 in instant stop mode)
    int32_t HandleReadyToNextMissionStop();

    [[nodiscard]] bool IsDriving() const noexcept { return is_driving_; }
    [[nodiscard]] DriveTrackType GetTrackType() const noexcept { return current_track_type_; }
    [[nodiscard]] int32_t GetTrackIndex() const noexcept { return track_index_; }
    [[nodiscard]] int32_t GetSpeed() const noexcept { return speed_; }
    [[nodiscard]] int32_t GetLastOvershootLeptons() const noexcept { return last_overshoot_leptons_; }
    [[nodiscard]] WorldCoord GetCurrentPositionLeptons() const noexcept { return current_pos_; }

private:
    bool           enabled_{true};
    bool           is_driving_{false};
    DriveTrackType current_track_type_{DriveTrackType::None};
    int32_t        track_number_{-1};
    int32_t        track_index_{0};
    int32_t        max_track_points_{16};
    int32_t        speed_{0};
    CellCoord      from_cell_{};
    CellCoord      to_cell_{};
    WorldCoord     current_pos_{};
    int32_t        last_overshoot_leptons_{0};
};

// ============================================================================
// 3. Blockage Path Delay Subsystem
// ============================================================================

class BlockagePathDelayController {
public:
    BlockagePathDelayController() = default;
    explicit BlockagePathDelayController(uint32_t configured_delay_frames)
        : configured_delay_frames_(configured_delay_frames) {}

    void SetConfiguredDelay(uint32_t frames) noexcept { configured_delay_frames_ = frames; }
    [[nodiscard]] uint32_t GetConfiguredDelay() const noexcept { return configured_delay_frames_; }

    void OnBlockageEncountered();
    void Tick();

    [[nodiscard]] bool IsPathingAroundBlockage() const noexcept { return is_pathing_around_blockage_; }
    [[nodiscard]] uint32_t GetRemainingDelayFrames() const noexcept { return remaining_delay_frames_; }
    [[nodiscard]] bool ShouldRetryPath() const noexcept;
    void OnPathRetryStarted() noexcept;

    [[nodiscard]] uint32_t GetTotalRetriesTriggered() const noexcept { return retries_triggered_; }

private:
    uint32_t configured_delay_frames_{kModernBlockagePathDelay};
    uint32_t remaining_delay_frames_{0};
    bool     is_pathing_around_blockage_{false};
    uint32_t retries_triggered_{0};
};

// ============================================================================
// 4. Balloon Hover Pathing & Clearance Subsystem
// ============================================================================

enum class TerrainTileKind : uint8_t {
    ClearGround = 0,
    Water,
    Shore,
    BridgeDeck,
    BridgePillar, // Vertical support pillar underneath / adjacent to bridge
    CliffEdge,    // Sheer cliff drop without ramp
    ImpassableRock
};

struct TerrainCellInfo {
    TerrainTileKind kind{TerrainTileKind::ClearGround};
    int32_t         elevation_level{0}; // 0..15 elevation steps
    bool            is_under_bridge{false};
    bool            has_bridge_pillar{false};
};

class BalloonHoverNavigator {
public:
    BalloonHoverNavigator() = default;

    void SetEnabled(bool enabled) noexcept { enabled_ = enabled; }
    [[nodiscard]] bool IsEnabled() const noexcept { return enabled_; }

    // Evaluates passability for hovercraft navigation
    [[nodiscard]] bool CanHoverTraverse(
        CellCoord from_cell,
        CellCoord to_cell,
        const TerrainCellInfo& from_tile,
        const TerrainCellInfo& to_tile) const noexcept;

    // Resolves group pathing around chokepoints / bridge heads without clustering deadlock
    [[nodiscard]] std::vector<CellCoord> PlanHoverDetourAroundObstacle(
        CellCoord current,
        CellCoord target,
        const std::unordered_map<CellCoord, TerrainCellInfo, CellCoordHash>& map_tiles,
        const std::vector<CellCoord>& friendly_hover_positions) const;

private:
    bool enabled_{true};
};

// ============================================================================
// 5. Fix Piggyback State Subsystem (Chrono & Magnetron Lift / Drop)
// ============================================================================

enum class PiggybackLiftSource : uint8_t {
    MagnetronBeam = 0,
    ChronosphereWarp,
    DropPodTouchdown
};

struct PiggybackedEntityRecord {
    uint32_t            unit_id{0};
    CellCoord           source_cell{};
    CellCoord           current_cell{};
    PiggybackLiftSource source_type{PiggybackLiftSource::MagnetronBeam};
    bool                is_piggybacking{false};
    bool                is_powered{true};
    bool                is_locomotor_unlocked{true};
    bool                is_suspended_airborne{false};
};

class PiggybackStateManager {
public:
    PiggybackStateManager() = default;

    void SetEnabled(bool enabled) noexcept { enabled_ = enabled; }
    [[nodiscard]] bool IsEnabled() const noexcept { return enabled_; }

    void RegisterUnit(uint32_t unit_id, CellCoord initial_cell);
    
    // Lift / Teleport transition
    bool BeginPiggybackLift(uint32_t unit_id, PiggybackLiftSource lift_source);

    // Drop / Touchdown transition
    bool EndPiggybackDrop(uint32_t unit_id, CellCoord landing_cell);

    [[nodiscard]] bool IsCellOccupied(CellCoord cell) const noexcept;
    [[nodiscard]] bool IsUnitPowered(uint32_t unit_id) const noexcept;
    [[nodiscard]] bool IsUnitLocomotorUnlocked(uint32_t unit_id) const noexcept;
    [[nodiscard]] bool HasGhostCellBugOccurred(CellCoord source_cell) const noexcept;

private:
    bool enabled_{true};
    std::unordered_map<uint32_t, PiggybackedEntityRecord> units_;
    std::unordered_map<CellCoord, bool, CellCoordHash> cell_occupation_bits_;
    std::unordered_map<CellCoord, bool, CellCoordHash> ghost_cells_;
};

// ============================================================================
// 6. Preserve Glide On Fire Subsystem (Hover MLRS Kiting)
// ============================================================================

class HoverGlideController {
public:
    HoverGlideController() = default;

    void SetEnabled(bool enabled) noexcept { enabled_ = enabled; }
    [[nodiscard]] bool IsEnabled() const noexcept { return enabled_; }

    void SetVelocity(int32_t vx_leptons, int32_t vy_leptons) noexcept;
    void SetPosition(int32_t x_leptons, int32_t y_leptons) noexcept;

    // Triggered when Hover MLRS launches missile attack
    void OnFireAtTarget(CellCoord target_cell);

    // Simulation tick advancing physics & damping
    void Tick();

    [[nodiscard]] bool IsFiring() const noexcept { return is_firing_; }
    [[nodiscard]] int32_t GetVelocityX() const noexcept { return vx_; }
    [[nodiscard]] int32_t GetVelocityY() const noexcept { return vy_; }
    [[nodiscard]] int32_t GetScalarSpeed() const noexcept;
    [[nodiscard]] int32_t GetPositionX() const noexcept { return pos_x_; }
    [[nodiscard]] int32_t GetPositionY() const noexcept { return pos_y_; }
    [[nodiscard]] int32_t GetGlidedDistanceWhileFiring() const noexcept { return glided_distance_while_firing_; }

private:
    bool    enabled_{true};
    int32_t pos_x_{0}; // Leptons
    int32_t pos_y_{0}; // Leptons
    int32_t vx_{0};    // Leptons per tick
    int32_t vy_{0};    // Leptons per tick
    bool    is_firing_{false};
    int32_t fire_burst_timer_{0};
    int32_t glided_distance_while_firing_{0};
    float   damping_factor_{0.92f};
};

// ============================================================================
// Unified Subsystem Coordinator
// ============================================================================

class LocomotionUpgradesSubsystem {
public:
    LocomotionUpgradesSubsystem() = default;
    explicit LocomotionUpgradesSubsystem(const LocomotionUpgradesConfig& config);

    void ApplyConfig(const LocomotionUpgradesConfig& config);
    [[nodiscard]] const LocomotionUpgradesConfig& GetConfig() const noexcept { return config_; }

    // Component accessors
    [[nodiscard]] ContinuousDestinationTracker& DestinationTracker() noexcept { return destination_tracker_; }
    [[nodiscard]] const ContinuousDestinationTracker& DestinationTracker() const noexcept { return destination_tracker_; }

    [[nodiscard]] DriveTrackStopController& DriveTrackStop() noexcept { return drive_stop_; }
    [[nodiscard]] const DriveTrackStopController& DriveTrackStop() const noexcept { return drive_stop_; }

    [[nodiscard]] BlockagePathDelayController& BlockageDelay() noexcept { return blockage_delay_; }
    [[nodiscard]] const BlockagePathDelayController& BlockageDelay() const noexcept { return blockage_delay_; }

    [[nodiscard]] BalloonHoverNavigator& HoverNavigator() noexcept { return hover_navigator_; }
    [[nodiscard]] const BalloonHoverNavigator& HoverNavigator() const noexcept { return hover_navigator_; }

    [[nodiscard]] PiggybackStateManager& PiggybackManager() noexcept { return piggyback_manager_; }
    [[nodiscard]] const PiggybackStateManager& PiggybackManager() const noexcept { return piggyback_manager_; }

    [[nodiscard]] HoverGlideController& HoverGlide() noexcept { return hover_glide_; }
    [[nodiscard]] const HoverGlideController& HoverGlide() const noexcept { return hover_glide_; }

private:
    LocomotionUpgradesConfig     config_{LocomotionUpgradesConfig::ModernDefaults()};
    ContinuousDestinationTracker destination_tracker_;
    DriveTrackStopController     drive_stop_;
    BlockagePathDelayController  blockage_delay_;
    BalloonHoverNavigator        hover_navigator_;
    PiggybackStateManager        piggyback_manager_;
    HoverGlideController         hover_glide_;
};

} // namespace opents::subsystems
