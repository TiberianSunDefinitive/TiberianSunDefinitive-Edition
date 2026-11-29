// ============================================================================
// OpenTS Modernization - AI Tactical Scripts, Factory Queue & Reactive Defense
// File: ai_tactical_scripts.hpp
// Namespace: opents::subsystems
// ============================================================================
#pragma once

#include <cstdint>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>
#include <array>
#include <span>
#include <cmath>
#include <algorithm>
#include <optional>
#include <memory>

namespace opents::subsystems {

// ============================================================================
// Common Geometry & Constants
// ============================================================================

constexpr uint8_t  kNeutralHouseId             = 255;
constexpr uint32_t kDefaultAISuperDefenseFrames = 60;
constexpr uint32_t kDefaultForceShieldRadius   = 4;
constexpr uint32_t kDefaultForceShieldDuration = 450;
constexpr uint32_t kDefaultBlackoutDuration    = 300;
constexpr uint32_t kDefaultForceShieldCooldown = 1500;
constexpr double   kDefaultStagingTolerance    = 5.0;
constexpr double   kDefaultAISafeDistance      = 15.0;

struct CellCoord {
    int32_t x{0};
    int32_t y{0};

    constexpr bool operator==(const CellCoord& other) const noexcept = default;

    [[nodiscard]] double DistanceTo(const CellCoord& other) const noexcept {
        const double dx = static_cast<double>(x - other.x);
        const double dy = static_cast<double>(y - other.y);
        return std::sqrt(dx * dx + dy * dy);
    }
};

// ============================================================================
// 1. AI Script Action Dispatcher Types (RA2/YR 53..64 + TS Subterranean 65..66)
// ============================================================================

enum class ScriptActionType : int32_t {
    // Red Alert 2 / Yuri's Revenge Extended Tactical Actions (53..64)
    GatherAtEnemyBase        = 53, // 53: Gather near enemy base staging area (AISafeDistance)
    GatherAtFriendlyBase     = 54, // 54: Gather at friendly base staging area
    IronCurtainWait          = 55, // 55: Wait for Iron Curtain charge/activation
    ChronosphereWait         = 56, // 56: Wait for Chronosphere charge
    ChronoshiftToEnemy       = 57, // 57: Chronoshift to enemy base/factory
    MoveToFriendlyStructure  = 58, // 58: Move to friendly structure
    AttackStructureWithProp  = 59, // 59: Attack nearest enemy building with property
    WaitForAirSupport        = 60, // 60: Wait for air support/strike
    AttackEnemyInfantry      = 61, // 61: Attack nearest enemy infantry
    AttackEnemyUnits         = 62, // 62: Attack nearest enemy units/harvesters
    PatrolArea               = 63, // 63: Patrol waypoints/perimeter
    GarrisonNeutralBuilding  = 64, // 64: Garrison nearest neutral CanBeOccupied building

    // OpenTS Subterranean Extensions (65..66)
    SubterraneanBurrowStrike = 65, // 65: Subterranean burrow strike onto high-priority enemy target (Power Plant / Superweapon)
    SubterraneanEvacuate     = 66  // 66: Subterranean evacuate / extract team
};

enum class TeamState : uint8_t {
    Idle = 0,
    Gathering,
    Staging,
    Gathered,
    Moving,
    Attacking,
    Garrisoning,
    Garrisoned,
    Burrowing,
    BurrowStrikeActive,
    Extracting,
    Evacuated,
    Teleported,
    Patrolling
};

struct AITeamMember {
    uint32_t    unit_id{0};
    std::string type_name;             // e.g. "E1", "SHOK", "SAPC", "SUBTANK"
    CellCoord   pos{0, 0};
    int32_t     hp{100};
    int32_t     max_hp{100};
    bool        is_subterranean{false}; // Capable of underground locomotion
    bool        is_burrowed{false};     // Currently sub-surface
    bool        is_garrisoned{false};
    int32_t     garrisoned_building_id{-1};
    bool        is_chronoshifted{false};
    bool        is_iron_curtained{false};
    uint32_t    invulnerability_frames{0};
};

struct AITeam {
    uint32_t                  team_id{0};
    uint8_t                   house_id{0};
    std::string               name;
    TeamState                 state{TeamState::Idle};
    CellCoord                 staging_pos{0, 0};
    int32_t                   current_script_line{0};
    std::vector<AITeamMember> members;

    [[nodiscard]] bool HasSubterraneanCapability() const noexcept;
    [[nodiscard]] size_t ActiveMemberCount() const noexcept;
    [[nodiscard]] CellCoord CenterOfMass() const noexcept;
};

enum class BuildingCategory : uint8_t {
    General = 0,
    PowerPlant,
    Superweapon,
    WarFactory,
    Barracks,
    Defense,
    Civilian
};

struct AIBuilding {
    uint32_t         building_id{0};
    std::string      type_name;             // e.g. "GAPOWR", "NAPOWR", "GATECH", "CACHIG"
    uint8_t          owner_house_id{0};     // 255 = Neutral
    BuildingCategory category{BuildingCategory::General};
    CellCoord        pos{0, 0};
    int32_t          hp{1000};
    int32_t          max_hp{1000};
    bool             can_be_occupied{false};
    int32_t          max_occupants{0};
    int32_t          current_occupants{0};
    bool             is_power_plant{false};
    bool             is_superweapon{false};
    bool             is_factory{false};
    bool             is_invulnerable{false};
    bool             is_destroyed{false};
};

struct SuperweaponState {
    bool     chronosphere_ready{true};
    bool     iron_curtain_ready{true};
    uint32_t iron_curtain_duration_frames{450};
};

struct WorldQueryContext {
    std::vector<AIBuilding> buildings;
    SuperweaponState        superweapons;
    CellCoord               friendly_base_center{10, 10};
    CellCoord               enemy_base_center{90, 90};
    double                  ai_safe_distance{kDefaultAISafeDistance};
    double                  staging_tolerance{kDefaultStagingTolerance};
};

enum class ActionExecutionStatus : uint8_t {
    Success = 0,
    InProgress,
    TargetNotFound,
    SuperweaponNotReady,
    SubterraneanCapabilityMissing,
    Failed,
    InvalidAction
};

struct DispatchResult {
    ActionExecutionStatus status{ActionExecutionStatus::Success};
    ScriptActionType      action{ScriptActionType::GatherAtFriendlyBase};
    std::string           description;
    int32_t               target_id{-1};
    int32_t               affected_units_count{0};
};

// ============================================================================
// AIScriptActionDispatcher
// ============================================================================

class AIScriptActionDispatcher {
public:
    AIScriptActionDispatcher() = default;

    [[nodiscard]] DispatchResult Dispatch(
        ScriptActionType action,
        int32_t argument,
        AITeam& team,
        WorldQueryContext& world);

    [[nodiscard]] DispatchResult DispatchRaw(
        int32_t raw_action_id,
        int32_t argument,
        AITeam& team,
        WorldQueryContext& world);

    [[nodiscard]] static std::string_view ActionName(ScriptActionType action) noexcept;

private:
    DispatchResult ExecuteAction53_GatherAtEnemyBase(int32_t arg, AITeam& team, WorldQueryContext& world);
    DispatchResult ExecuteAction54_GatherAtFriendlyBase(int32_t arg, AITeam& team, WorldQueryContext& world);
    DispatchResult ExecuteAction55_IronCurtainWait(int32_t arg, AITeam& team, WorldQueryContext& world);
    DispatchResult ExecuteAction56_ChronosphereWait(int32_t arg, AITeam& team, WorldQueryContext& world);
    DispatchResult ExecuteAction57_ChronoshiftToEnemy(int32_t arg, AITeam& team, WorldQueryContext& world);
    DispatchResult ExecuteAction58_MoveToFriendlyStructure(int32_t arg, AITeam& team, WorldQueryContext& world);
    DispatchResult ExecuteAction59_AttackStructureWithProp(int32_t arg, AITeam& team, WorldQueryContext& world);
    DispatchResult ExecuteAction60_WaitForAirSupport(int32_t arg, AITeam& team, WorldQueryContext& world);
    DispatchResult ExecuteAction61_AttackEnemyInfantry(int32_t arg, AITeam& team, WorldQueryContext& world);
    DispatchResult ExecuteAction62_AttackEnemyUnits(int32_t arg, AITeam& team, WorldQueryContext& world);
    DispatchResult ExecuteAction63_PatrolArea(int32_t arg, AITeam& team, WorldQueryContext& world);
    DispatchResult ExecuteAction64_GarrisonNeutralBuilding(int32_t arg, AITeam& team, WorldQueryContext& world);
    DispatchResult ExecuteAction65_SubterraneanBurrowStrike(int32_t arg, AITeam& team, WorldQueryContext& world);
    DispatchResult ExecuteAction66_SubterraneanEvacuate(int32_t arg, AITeam& team, WorldQueryContext& world);
};

// ============================================================================
// 2. Multi-Factory Duplication Fix (AllowParallelAIQueues)
// ============================================================================

enum class FactoryType : uint8_t {
    Barracks = 0,
    WarFactory,
    Airfield,
    NavalYard
};

struct FactoryStructure {
    uint32_t    factory_id{0};
    uint8_t     owner_house_id{0};
    FactoryType type{FactoryType::WarFactory};
    bool        is_primary{false};
    bool        is_active{true};
    CellCoord   pos{0, 0};
    CellCoord   rally_point{0, 0};
};

struct ProductionOrder {
    uint32_t    order_id{0};
    uint8_t     owner_house_id{0};
    FactoryType factory_type{FactoryType::WarFactory};
    std::string unit_name;
    uint32_t    total_frames{100};
    uint32_t    progress_frames{0};
    bool        completed{false};
};

struct SpawnedUnitEvent {
    uint32_t    spawn_id{0};
    uint32_t    factory_id{0};
    uint8_t     owner_house_id{0};
    std::string unit_name;
    CellCoord   spawn_pos{0, 0};
    uint32_t    frame{0};
};

class AIFactoryQueueManager {
public:
    AIFactoryQueueManager() = default;

    // YRParity default: AllowParallelAIQueues = false (locks to primary factory)
    void SetAllowParallelAIQueues(bool allow) noexcept { allow_parallel_ai_queues_ = allow; }
    [[nodiscard]] bool GetAllowParallelAIQueues() const noexcept { return allow_parallel_ai_queues_; }

    void RegisterFactory(const FactoryStructure& factory);
    void RemoveFactory(uint32_t factory_id);
    void SetPrimaryFactory(uint32_t factory_id);
    [[nodiscard]] const FactoryStructure* GetPrimaryFactory(uint8_t house_id, FactoryType type) const noexcept;
    [[nodiscard]] std::vector<const FactoryStructure*> GetFactoriesForHouse(uint8_t house_id, FactoryType type) const;

    uint32_t QueueUnit(uint8_t house_id, FactoryType type, const std::string& unit_name, uint32_t build_frames);

    // Advances production. When AllowParallelAIQueues == false, only primary factory produces.
    // When true (TS bug mode), all matching factories clone and spawn units.
    std::vector<SpawnedUnitEvent> Update(uint32_t delta_frames = 1);

    [[nodiscard]] std::span<const SpawnedUnitEvent> GetSpawnHistory() const noexcept { return spawn_history_; }
    [[nodiscard]] size_t GetTotalSpawnedCount() const noexcept { return spawn_history_.size(); }
    void ClearHistory() noexcept { spawn_history_.clear(); }
    void ClearOrders() noexcept { orders_.clear(); }

private:
    bool                          allow_parallel_ai_queues_{false}; // false = YRParity fix
    uint32_t                      current_frame_{0};
    uint32_t                      next_order_id_{1};
    uint32_t                      next_spawn_id_{1};
    std::vector<FactoryStructure> factories_;
    std::vector<ProductionOrder>  orders_;
    std::vector<SpawnedUnitEvent> spawn_history_;
};

// ============================================================================
// 3. Reactive AI Defense (Force Shield vs High-Threat Superweapons)
// ============================================================================

enum class SuperweaponThreatType : uint8_t {
    NuclearMissile = 0, // High threat (Nuke)
    PsychicDominator,   // High threat (Dominator)
    GeneticMutator,     // High threat (Mutator)
    IonCannon,          // Standard / Moderate threat
    LightningStorm      // Standard / Moderate threat
};

struct IncomingThreat {
    uint32_t              threat_id{0};
    SuperweaponThreatType type{SuperweaponThreatType::NuclearMissile};
    uint8_t               source_house_id{1};
    uint8_t               target_house_id{0};
    CellCoord             impact_pos{0, 0};
    int32_t               eta_frames{100}; // Frames remaining until detonation
    bool                  is_active{true};
    bool                  detonated{false};
    bool                  shield_absorbed{false};
    bool                  shield_triggered{false};
};

struct ForceShieldStatus {
    bool      is_ready{true};
    bool      is_active{false};
    uint32_t  remaining_shield_frames{0};
    uint32_t  remaining_blackout_frames{0};
    uint32_t  cooldown_frames{0};
    CellCoord shield_center{0, 0};
    uint32_t  shield_radius{kDefaultForceShieldRadius};
};

struct ReactiveDefenseEvent {
    uint32_t              frame{0};
    uint32_t              threat_id{0};
    SuperweaponThreatType threat_type{SuperweaponThreatType::NuclearMissile};
    CellCoord             defense_pos{0, 0};
    bool                  force_shield_triggered{false};
    std::string           description;
};

class AIReactiveDefenseManager {
public:
    AIReactiveDefenseManager() = default;

    void SetAISuperDefenseFrames(uint32_t frames) noexcept { ai_super_defense_frames_ = frames; }
    [[nodiscard]] uint32_t GetAISuperDefenseFrames() const noexcept { return ai_super_defense_frames_; }

    void SetForceShieldRadius(uint32_t radius) noexcept { force_shield_radius_ = radius; }
    [[nodiscard]] uint32_t GetForceShieldRadius() const noexcept { return force_shield_radius_; }

    void SetForceShieldDuration(uint32_t duration) noexcept { force_shield_duration_ = duration; }
    [[nodiscard]] uint32_t GetForceShieldDuration() const noexcept { return force_shield_duration_; }

    void SetForceShieldBlackoutDuration(uint32_t duration) noexcept { force_shield_blackout_duration_ = duration; }
    [[nodiscard]] uint32_t GetForceShieldBlackoutDuration() const noexcept { return force_shield_blackout_duration_; }

    void SetForceShieldCooldown(uint32_t cooldown) noexcept { force_shield_cooldown_duration_ = cooldown; }
    [[nodiscard]] uint32_t GetForceShieldCooldown() const noexcept { return force_shield_cooldown_duration_; }

    void SetHouseId(uint8_t house_id) noexcept { ai_house_id_ = house_id; }
    [[nodiscard]] uint8_t GetHouseId() const noexcept { return ai_house_id_; }

    // High threat check: Nuclear Missile, Psychic Dominator, Genetic Mutator
    [[nodiscard]] static bool IsHighThreat(SuperweaponThreatType type) noexcept {
        return type == SuperweaponThreatType::NuclearMissile ||
               type == SuperweaponThreatType::PsychicDominator ||
               type == SuperweaponThreatType::GeneticMutator;
    }

    uint32_t RegisterIncomingThreat(
        SuperweaponThreatType type,
        uint8_t source_house,
        uint8_t target_house,
        CellCoord impact_pos,
        int32_t eta_frames);

    // Advances simulation frames and reacts if eta_frames <= AISuperDefenseFrames (60)
    std::vector<ReactiveDefenseEvent> Update(uint32_t delta_frames = 1);

    [[nodiscard]] const ForceShieldStatus& GetForceShieldStatus() const noexcept { return shield_; }
    [[nodiscard]] bool IsPowerBlackedOut() const noexcept { return shield_.remaining_blackout_frames > 0; }
    [[nodiscard]] bool IsCellProtectedByForceShield(CellCoord cell) const noexcept;

    bool TriggerForceShield(CellCoord center);
    void ResetForceShieldReadiness() noexcept;
    void ClearThreats() noexcept { threats_.clear(); }

    [[nodiscard]] std::span<const IncomingThreat> GetThreats() const noexcept { return threats_; }
    [[nodiscard]] std::span<const ReactiveDefenseEvent> GetEventLog() const noexcept { return event_log_; }

private:
    uint8_t                           ai_house_id_{0};
    uint32_t                          ai_super_defense_frames_{kDefaultAISuperDefenseFrames};
    uint32_t                          force_shield_radius_{kDefaultForceShieldRadius};
    uint32_t                          force_shield_duration_{kDefaultForceShieldDuration};
    uint32_t                          force_shield_blackout_duration_{kDefaultBlackoutDuration};
    uint32_t                          force_shield_cooldown_duration_{kDefaultForceShieldCooldown};
    uint32_t                          current_frame_{0};
    uint32_t                          next_threat_id_{1};

    ForceShieldStatus                 shield_{};
    std::vector<IncomingThreat>       threats_;
    std::vector<ReactiveDefenseEvent> event_log_;
};

// ============================================================================
// 4. Combined Subsystem Facade
// ============================================================================

class AITacticalSubsystem {
public:
    AITacticalSubsystem() = default;

    [[nodiscard]] AIScriptActionDispatcher& GetScriptDispatcher() noexcept { return script_dispatcher_; }
    [[nodiscard]] const AIScriptActionDispatcher& GetScriptDispatcher() const noexcept { return script_dispatcher_; }

    [[nodiscard]] AIFactoryQueueManager& GetFactoryManager() noexcept { return factory_manager_; }
    [[nodiscard]] const AIFactoryQueueManager& GetFactoryManager() const noexcept { return factory_manager_; }

    [[nodiscard]] AIReactiveDefenseManager& GetReactiveDefense() noexcept { return reactive_defense_; }
    [[nodiscard]] const AIReactiveDefenseManager& GetReactiveDefense() const noexcept { return reactive_defense_; }

    void Update(uint32_t delta_frames = 1) {
        factory_manager_.Update(delta_frames);
        reactive_defense_.Update(delta_frames);
    }

private:
    AIScriptActionDispatcher script_dispatcher_;
    AIFactoryQueueManager    factory_manager_;
    AIReactiveDefenseManager reactive_defense_;
};

} // namespace opents::subsystems
