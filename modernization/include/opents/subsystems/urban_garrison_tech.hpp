// ============================================================================
// OpenTS Modernization - Urban Combat Garrison & Tech Buildings Subsystem
// File: urban_garrison_tech.hpp
// Namespace: opents::subsystems
// ============================================================================
#pragma once

#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include <unordered_map>
#include <optional>
#include <span>
#include <cmath>
#include <memory>
#include <random>

namespace opents::subsystems {

// ============================================================================
// Common Spatial & Coordinate Types
// ============================================================================
struct CellCoord {
    int16_t x{0};
    int16_t y{0};

    [[nodiscard]] constexpr bool operator==(const CellCoord& other) const noexcept {
        return x == other.x && y == other.y;
    }

    [[nodiscard]] constexpr bool operator!=(const CellCoord& other) const noexcept {
        return !(*this == other);
    }

    [[nodiscard]] float DistanceTo(const CellCoord& other) const noexcept {
        const float dx = static_cast<float>(x - other.x);
        const float dy = static_cast<float>(y - other.y);
        return std::sqrt(dx * dx + dy * dy);
    }
};

// ============================================================================
// 1. Urban Garrison Subsystem Definitions
// ============================================================================

enum class BuildingCondition : uint8_t {
    Green = 0,    // Health > 50%
    Yellow,       // 25% < Health <= 50%
    Red,          // 0 < Health <= 25% (Triggers automatic occupant evacuation)
    Collapsed     // Health <= 0 (Structure destroyed)
};

enum class GarrisonResult : uint8_t {
    Success = 0,
    NotOccupiable,
    AlreadyFull,
    HostileOccupied,
    ConditionRed,
    Destroyed,
    UnitNotOccupier,
    BreachedAndCleared
};

struct GarrisonOccupant {
    uint32_t    unit_id{0};
    std::string type_id{"E1"};
    int32_t     house_id{0};
    bool        is_occupier{true};    // Occupier=yes
    bool        is_assaulter{false};   // Assaulter=yes
    bool        is_elite{false};       // Elite promotion status
    int32_t     current_health{100};
    int32_t     max_health{100};
    int32_t     base_damage{20};
    std::string occupy_weapon{"UCM1Carbine"};
    std::string elite_occupy_weapon{"UCM1CarbineE"};
    std::string occupy_pip{"persongreen"};

    [[nodiscard]] const std::string& GetActiveWeapon() const noexcept {
        if (is_elite && !elite_occupy_weapon.empty()) {
            return elite_occupy_weapon;
        }
        return occupy_weapon;
    }

    // Occupants inside garrisons receive a +20% damage bonus
    [[nodiscard]] int32_t GetGarrisonDamage(float bonus_multiplier = 1.20f) const noexcept {
        return static_cast<int32_t>(std::round(static_cast<float>(base_damage) * bonus_multiplier));
    }
};

struct CivilianStructure {
    uint32_t    structure_id{0};
    std::string type_id{"CA0001"};
    std::string name{"Civilian Tenement"};
    CellCoord   position{0, 0};
    bool        can_be_occupied{true};     // CanBeOccupied=yes
    bool        can_occupy_fire{true};     // CanOccupyFire=yes
    uint32_t    max_occupants{10};          // MaxNumberOccupants
    int32_t     max_health{800};
    int32_t     current_health{800};
    float       pass_through_rate{0.15f};  // UC.PassThrough=15%
    float       damage_multiplier{0.75f};  // UC.DamageMultiplier=75%
    int32_t     garrison_house_id{-1};     // -1 = Neutral / Unoccupied
    std::vector<GarrisonOccupant> occupants;

    [[nodiscard]] float GetHealthRatio() const noexcept {
        if (max_health <= 0) return 0.0f;
        return static_cast<float>(current_health) / static_cast<float>(max_health);
    }

    [[nodiscard]] BuildingCondition GetCondition() const noexcept {
        if (current_health <= 0) return BuildingCondition::Collapsed;
        const float ratio = GetHealthRatio();
        if (ratio <= 0.25f) return BuildingCondition::Red;
        if (ratio <= 0.50f) return BuildingCondition::Yellow;
        return BuildingCondition::Green;
    }

    [[nodiscard]] bool IsGarrisoned() const noexcept {
        return !occupants.empty();
    }

    [[nodiscard]] size_t GetOccupantCount() const noexcept {
        return occupants.size();
    }

    [[nodiscard]] bool IsFull() const noexcept {
        return occupants.size() >= max_occupants;
    }
};

struct GarrisonDamageReport {
    uint32_t structure_id{0};
    int32_t  structure_damage_taken{0};
    int32_t  pass_through_damage_total{0};
    std::vector<uint32_t> killed_occupant_ids;
    std::vector<GarrisonOccupant> evacuated_occupants;
    bool building_collapsed{false};
    bool condition_red_triggered{false};
};

struct GarrisonVolley {
    uint32_t structure_id{0};
    int32_t  total_damage{0};
    size_t   shooter_count{0};
    std::vector<std::string> weapons_fired;
};

class UrbanGarrisonSystemClass {
public:
    static constexpr float kDefaultGarrisonRange  = 5.0f;     // 5-cell urban combat range
    static constexpr float kDefaultDamageBonus    = 1.20f;    // +20% garrison firepower bonus
    static constexpr float kDefaultPassThrough    = 0.15f;    // UC.PassThrough=15%
    static constexpr float kConditionRedThreshold = 0.25f;    // <= 25% health

    UrbanGarrisonSystemClass() = default;

    // Structure Management
    uint32_t RegisterCivilianStructure(CivilianStructure structure);
    bool UnregisterCivilianStructure(uint32_t structure_id);
    [[nodiscard]] CivilianStructure* GetStructure(uint32_t structure_id) noexcept;
    [[nodiscard]] const CivilianStructure* GetStructure(uint32_t structure_id) const noexcept;
    [[nodiscard]] std::vector<CivilianStructure*> GetAllStructures();
    [[nodiscard]] size_t GetStructureCount() const noexcept { return structures_.size(); }

    // Entry & Breaching Logic
    // - Infantry with Occupier=yes can enter neutral or friendly garrisons up to MaxNumberOccupants
    // - Infantry with Assaulter=yes breaching an enemy-occupied garrison clears all enemy occupants
    GarrisonResult TryEnterGarrison(
        uint32_t structure_id,
        const GarrisonOccupant& unit,
        std::vector<GarrisonOccupant>* out_cleared_occupants = nullptr
    );

    // Evacuation
    std::vector<GarrisonOccupant> EvacuateGarrison(uint32_t structure_id);

    // Damage & Pass-Through Distribution
    // - Structure takes incoming damage
    // - UC.PassThrough (15%) is distributed among occupants when subject_to_trenches=true
    // - When subject_to_trenches=false (e.g. Flame/Chem/Sonic), occupants take direct bypass damage
    // - ConditionRed (<= 25% health) or structural collapse triggers automated occupant evacuation
    GarrisonDamageReport ApplyDamageToStructure(
        uint32_t structure_id,
        int32_t incoming_damage,
        bool subject_to_trenches = true
    );

    // Garrison Fire & Targeting
    [[nodiscard]] bool CanTarget(
        uint32_t structure_id,
        CellCoord target_pos,
        float max_range = kDefaultGarrisonRange
    ) const noexcept;

    GarrisonVolley FireGarrison(
        uint32_t structure_id,
        CellCoord target_pos,
        float max_range = kDefaultGarrisonRange,
        float damage_bonus = kDefaultDamageBonus
    );

    // Factory Helpers for Standard Buildings
    static CivilianStructure CreateTenement(uint32_t id = 0, CellCoord pos = {0, 0});
    static CivilianStructure CreateOffice(uint32_t id = 0, CellCoord pos = {0, 0});

private:
    uint32_t next_structure_id_{1};
    std::unordered_map<uint32_t, CivilianStructure> structures_;
};

// ============================================================================
// 2. Tech Buildings Subsystem Definitions
// ============================================================================

enum class TechBuildingType : uint8_t {
    OilDerrick = 0, // CAOIILD
    Hospital,       // CAHOSP
    MachineShop,    // CAMACH
    Airport,        // CAAIRP
    SecretLab       // CASLAB
};

struct TrackedUnit {
    uint32_t    unit_id{0};
    std::string type_id{"E1"};
    int32_t     house_id{0};
    bool        is_vehicle{false}; // false = infantry, true = vehicle
    int32_t     current_health{100};
    int32_t     max_health{100};
};

struct TechBuilding {
    uint32_t         building_id{0};
    std::string      type_id{"CAOIILD"};
    std::string      name{"Tech Oil Derrick"};
    TechBuildingType type{TechBuildingType::OilDerrick};
    CellCoord        position{0, 0};
    int32_t          max_health{900};
    int32_t          current_health{900};
    int32_t          owner_house_id{-1}; // -1 = Neutral
    bool             capturable{true};
    bool             needs_engineer{true};

    // Oil Derrick parameters
    int32_t          startup_cash{1000};        // ProduceCashStartup=1000
    int32_t          recurring_cash{20};        // ProduceCashAmount=20
    uint32_t         cash_interval_frames{30};  // ProduceCashDelay=30
    uint64_t         last_cash_frame{0};

    // Hospital & Machine Shop healing parameters
    int32_t          infantry_heal_amount{20};  // InfantryGainSelfHeal: 20 HP
    uint32_t         infantry_heal_delay{75};   // every 75 frames
    uint64_t         last_infantry_heal_frame{0};

    int32_t          vehicle_heal_amount{5};    // UnitsGainSelfHeal: 5 HP
    uint32_t         vehicle_heal_delay{75};    // every 75 frames
    uint64_t         last_vehicle_heal_frame{0};

    // Airport paratrooper support power
    uint32_t         paradrop_recharge_frames{300};
    uint64_t         last_paradrop_frame{0};
    bool             paradrop_ready{true};
    std::vector<std::string> paradrop_squad{"E1", "E2", "MEDIC"}; // AmerParaDropInf

    // Secret Lab boons generator
    std::vector<std::string> secret_units_pool{"SONIC", "MAMM", "STNK", "FV"};
    std::vector<std::string> secret_infantry_pool{"CHAMSPY", "GHOST", "PSI"};
    std::string      granted_boon;
};

struct ParaDropResult {
    bool success{false};
    uint32_t airport_id{0};
    int32_t house_id{0};
    CellCoord drop_coords{0, 0};
    std::vector<std::string> squad_units;
};

class TechBuildingSystemClass {
public:
    static constexpr int32_t  kOilDerrickStartupCash   = 1000;
    static constexpr int32_t  kOilDerrickRecurringCash = 20;
    static constexpr uint32_t kOilDerrickInterval      = 30;   // frames

    static constexpr int32_t  kHospitalHealAmount      = 20;   // HP
    static constexpr uint32_t kHospitalHealDelay       = 75;   // frames

    static constexpr int32_t  kMachineShopHealAmount   = 5;    // HP
    static constexpr uint32_t kMachineShopHealDelay    = 75;   // frames

    static constexpr uint32_t kAirportRechargeFrames   = 300;  // frames

    TechBuildingSystemClass() = default;

    // Building Management
    uint32_t RegisterTechBuilding(TechBuilding building);
    bool UnregisterTechBuilding(uint32_t building_id);
    [[nodiscard]] TechBuilding* GetTechBuilding(uint32_t building_id) noexcept;
    [[nodiscard]] const TechBuilding* GetTechBuilding(uint32_t building_id) const noexcept;
    [[nodiscard]] size_t GetTechBuildingCount() const noexcept { return buildings_.size(); }

    // House Economy (Credits)
    [[nodiscard]] int32_t GetHouseCredits(int32_t house_id) const noexcept;
    void SetHouseCredits(int32_t house_id, int32_t credits) noexcept;
    void AddHouseCredits(int32_t house_id, int32_t delta) noexcept;

    // Unit Tracking (for Hospital & Machine Shop Self-Healing)
    void RegisterUnit(TrackedUnit unit);
    bool UnregisterUnit(uint32_t unit_id);
    [[nodiscard]] TrackedUnit* GetUnit(uint32_t unit_id) noexcept;
    [[nodiscard]] const TrackedUnit* GetUnit(uint32_t unit_id) const noexcept;
    [[nodiscard]] std::vector<TrackedUnit*> GetUnitsForHouse(int32_t house_id);
    [[nodiscard]] size_t GetUnitCount() const noexcept { return tracked_units_.size(); }

    // Engineer Capture Logic:
    // - Oil Derrick: ProduceCashStartup (1000 credits) immediately awarded on neutral capture
    // - Hospital: InfantryGainSelfHeal activated for owner
    // - Machine Shop: UnitsGainSelfHeal activated for owner
    // - Airport: Grants recurring AmerParaDropInf paratrooper power
    // - Secret Lab: Randomly generates a boon from SecretUnits and SecretInfantry
    bool CaptureBuilding(
        uint32_t building_id,
        int32_t capturing_house_id,
        bool is_engineer = true,
        std::optional<uint32_t> rng_seed = std::nullopt,
        uint64_t capture_frame = 0
    );

    // Frame-by-frame Tick Update:
    // - Handles Oil Derrick recurring cash (20 credits every 30 frames)
    // - Handles Hospital infantry self-heal (20 HP every 75 frames)
    // - Handles Machine Shop vehicle self-heal (5 HP every 75 frames)
    // - Handles Airport paratrooper recharge
    void Update(uint64_t current_frame);

    // Support Power: Tech Airport Paratroopers
    [[nodiscard]] bool IsParaDropReady(uint32_t airport_id, uint64_t current_frame) const noexcept;
    [[nodiscard]] bool HasParaDropSupportPower(int32_t house_id) const noexcept;
    ParaDropResult LaunchParaDrop(uint32_t airport_id, CellCoord target_pos, uint64_t current_frame);

    // Tech Secret Lab Boons
    [[nodiscard]] std::vector<std::string> GetUnlockedBoons(int32_t house_id) const;
    [[nodiscard]] bool HasUnlockedBoon(int32_t house_id, const std::string& boon_id) const;

    // Factory Helpers for Standard Tech Buildings
    static TechBuilding CreateOilDerrick(uint32_t id = 0, CellCoord pos = {0, 0});
    static TechBuilding CreateHospital(uint32_t id = 0, CellCoord pos = {0, 0});
    static TechBuilding CreateMachineShop(uint32_t id = 0, CellCoord pos = {0, 0});
    static TechBuilding CreateAirport(uint32_t id = 0, CellCoord pos = {0, 0});
    static TechBuilding CreateSecretLab(uint32_t id = 0, CellCoord pos = {0, 0});

private:
    uint32_t next_building_id_{1};
    std::unordered_map<uint32_t, TechBuilding> buildings_;
    std::unordered_map<int32_t, int32_t> house_credits_;
    std::unordered_map<uint32_t, TrackedUnit> tracked_units_;
    std::unordered_map<int32_t, std::vector<std::string>> house_unlocked_boons_;
};

} // namespace opents::subsystems
