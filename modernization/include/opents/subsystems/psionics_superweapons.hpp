// ============================================================================
// OpenTS Modernization - Psionics, Superweapons & Cloning/Grinding Subsystems
// File: psionics_superweapons.hpp
// Namespace: opents::subsystems
// ============================================================================
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace opents::subsystems {

// ----------------------------------------------------------------------------
// Grid Coordinates & Hash Function
// ----------------------------------------------------------------------------
struct CellCoord {
    int32_t x{0};
    int32_t y{0};

    constexpr bool operator==(const CellCoord& other) const noexcept {
        return x == other.x && y == other.y;
    }

    [[nodiscard]] float DistanceTo(const CellCoord& other) const noexcept {
        const float dx = static_cast<float>(x - other.x);
        const float dy = static_cast<float>(y - other.y);
        return std::sqrt(dx * dx + dy * dy);
    }
};

struct CellCoordHash {
    size_t operator()(const CellCoord& c) const noexcept {
        return (static_cast<size_t>(c.x) * 73856093u) ^ (static_cast<size_t>(c.y) * 19349663u);
    }
};

// ----------------------------------------------------------------------------
// Entity Classifications and Types
// ----------------------------------------------------------------------------
enum class TechnoClassType : uint8_t {
    Infantry = 0,
    Vehicle,
    Aircraft,
    Building
};

enum class MutantConversionType : uint8_t {
    TiberiumFiend = 0,
    Visceroid
};

// ----------------------------------------------------------------------------
// Simulation Techno Entity Representation
// ----------------------------------------------------------------------------
struct TechnoEntity {
    uint32_t          id{0};
    TechnoClassType   techno_type{TechnoClassType::Infantry};
    std::string       type_name{"E1"};
    uint8_t           owner_house{0};
    uint8_t           original_house{0};
    CellCoord         position{0, 0};
    int32_t           health{100};
    int32_t           max_health{100};
    uint32_t          cost{100};
    bool              is_alive{true};
    bool              immune_to_psionics{false};
    bool              immune_to_mutation{false};
    bool              is_mind_controlled{false};
    bool              is_permanent_control{false};
    uint32_t          controller_id{0};
    bool              is_naval{false};
    bool              is_cloning_vat{false};  // Cloning=yes
    bool              is_grinder{false};      // Grinding=yes
    bool              is_powered{true};       // Power state for structures
};

// ----------------------------------------------------------------------------
// World Simulation Context
// ----------------------------------------------------------------------------
class WorldSimulationContext {
public:
    explicit WorldSimulationContext(int32_t map_width = 128, int32_t map_height = 128);

    uint32_t RegisterEntity(TechnoEntity entity);
    bool UnregisterEntity(uint32_t entity_id);

    TechnoEntity* GetEntity(uint32_t entity_id) noexcept;
    [[nodiscard]] const TechnoEntity* GetEntity(uint32_t entity_id) const noexcept;

    [[nodiscard]] bool EntityExists(uint32_t entity_id) const noexcept;
    [[nodiscard]] const std::unordered_map<uint32_t, TechnoEntity>& GetAllEntities() const noexcept {
        return entities_;
    }
    std::unordered_map<uint32_t, TechnoEntity>& GetAllEntities() noexcept {
        return entities_;
    }

    // Credits management
    [[nodiscard]] uint32_t GetCredits(uint8_t house_id) const noexcept;
    void SetCredits(uint8_t house_id, uint32_t amount) noexcept;
    void AddCredits(uint8_t house_id, uint32_t amount) noexcept;
    bool DeductCredits(uint8_t house_id, uint32_t amount) noexcept;

    // Obstacle & Terrain Navigation
    void SetCellBlocked(const CellCoord& cell, bool blocked);
    [[nodiscard]] bool IsCellBlocked(const CellCoord& cell, bool is_naval = false) const;
    [[nodiscard]] bool IsCellOccupied(const CellCoord& cell, uint32_t ignore_entity_id = 0) const;
    [[nodiscard]] bool IsInMapBounds(const CellCoord& cell) const noexcept;

    // Entity lifecycle hooks (dispatches to registered listeners)
    using EntityDestroyedCallback = std::function<void(uint32_t)>;
    void RegisterDestroyedCallback(EntityDestroyedCallback cb);
    void DestroyEntity(uint32_t entity_id);

    void Clear();

private:
    int32_t map_width_{128};
    int32_t map_height_{128};
    uint32_t next_entity_id_{1};
    std::unordered_map<uint32_t, TechnoEntity> entities_;
    std::unordered_map<uint8_t, uint32_t> house_credits_;
    std::unordered_set<CellCoord, CellCoordHash> blocked_cells_;
    std::vector<EntityDestroyedCallback> destroyed_callbacks_;
};

// ----------------------------------------------------------------------------
// Mind Control Status & Records
// ----------------------------------------------------------------------------
enum class CaptureResult : uint8_t {
    Success = 0,
    VictimNotFound,
    ControllerNotFound,
    VictimImmune,
    VictimAlreadyControlledBySame,
    VictimDead,
    ControllerDead
};

struct TetherLink {
    uint32_t controller_id{0};
    uint32_t victim_id{0};
    float    max_range{12.0f};
    float    current_distance{0.0f};
};

class CaptureManagerSystemClass {
public:
    explicit CaptureManagerSystemClass(WorldSimulationContext* world = nullptr);

    void SetWorldContext(WorldSimulationContext* world) noexcept;
    [[nodiscard]] WorldSimulationContext* GetWorldContext() const noexcept { return world_; }

    // Standalone entity registration (if external world context is not used)
    void RegisterEntity(const TechnoEntity& entity);
    TechnoEntity* FindEntity(uint32_t id);
    [[nodiscard]] const TechnoEntity* FindEntity(uint32_t id) const;

    // Configuration
    void SetControllerMaxCount(uint32_t controller_id, uint32_t max_count);
    [[nodiscard]] uint32_t GetControllerMaxCount(uint32_t controller_id) const noexcept;

    void SetDefaultMaxRange(float range) noexcept { default_max_range_ = range; }
    [[nodiscard]] float GetDefaultMaxRange() const noexcept { return default_max_range_; }

    // Core Mind Control Operations
    CaptureResult AttemptCapture(
        uint32_t controller_id,
        uint32_t victim_id,
        float max_range = 12.0f,
        uint32_t max_count = 1);

    bool ReleaseVictim(uint32_t victim_id);
    void ReleaseAllControlledBy(uint32_t controller_id);

    // Tether & Link distance checks (breaks control if victim moves beyond 12 cells)
    void Update();
    void CheckTetherDistances();

    // Death / Destruction lifecycle
    void OnEntityDestroyed(uint32_t entity_id);

    // Queries
    [[nodiscard]] bool IsVictimControlled(uint32_t victim_id) const noexcept;
    [[nodiscard]] uint32_t GetControllerOf(uint32_t victim_id) const noexcept;
    [[nodiscard]] std::vector<uint32_t> GetControlledVictims(uint32_t controller_id) const;
    [[nodiscard]] std::vector<TetherLink> GetActiveTethers() const;
    [[nodiscard]] size_t GetTotalActiveTethers() const noexcept;

    // Sever tether helper (used by Superweapons or Internal)
    void SeverTetherInternal(uint32_t victim_id, bool restore_original_house);

private:
    WorldSimulationContext* world_{nullptr};
    std::unordered_map<uint32_t, TechnoEntity> internal_entities_;

    // Controller ID -> FIFO queue of controlled victims
    std::unordered_map<uint32_t, std::deque<uint32_t>> controller_victims_;
    std::unordered_map<uint32_t, uint32_t> controller_max_counts_;

    // Victim ID -> Tether info
    std::unordered_map<uint32_t, TetherLink> victim_tethers_;

    float default_max_range_{12.0f};
};

// ----------------------------------------------------------------------------
// Superweapon Results & Handlers
// ----------------------------------------------------------------------------
struct PsychicDominatorResult {
    CellCoord             target_cell{0, 0};
    float                 radius{3.0f};
    int32_t               damage_dealt{500};
    uint32_t              units_affected{0};
    uint32_t              units_killed{0};
    uint32_t              units_captured{0};
    std::vector<uint32_t> captured_unit_ids;
    std::vector<uint32_t> killed_unit_ids;
};

struct GeneticConverterResult {
    CellCoord             target_cell{0, 0};
    float                 radius{6.0f};
    MutantConversionType  mutant_type{MutantConversionType::TiberiumFiend};
    uint32_t              infantry_converted{0};
    std::vector<uint32_t> converted_unit_ids;
};

enum class TeleportStatus : uint8_t {
    Success = 0,
    EntityNotFound,
    EntityDead,
    ObstacleBlocked,
    BuildingNotTeleportable,
    ChronoKilledInfantry
};

struct ChronoTeleportEntry {
    uint32_t       unit_id{0};
    CellCoord      dest_cell{0, 0};
    TeleportStatus status{TeleportStatus::Success};
};

struct ChronosphereResult {
    uint8_t                          firing_house{0};
    uint32_t                         units_teleported{0};
    uint32_t                         infantry_killed_by_shear{0};
    uint32_t                         failed_teleports{0};
    std::vector<ChronoTeleportEntry> teleport_entries;
};

class SuperweaponSystemClass {
public:
    explicit SuperweaponSystemClass(
        WorldSimulationContext* world = nullptr,
        CaptureManagerSystemClass* capture_mgr = nullptr);

    void SetWorldContext(WorldSimulationContext* world) noexcept { world_ = world; }
    void SetCaptureManager(CaptureManagerSystemClass* capture_mgr) noexcept { capture_mgr_ = capture_mgr; }

    // Superweapon Handlers
    PsychicDominatorResult LaunchPsychicDominator(
        uint8_t firing_house,
        CellCoord center_cell,
        float radius = 3.0f,
        int32_t damage = 500,
        bool capture_immune = false);

    GeneticConverterResult LaunchGeneticConverter(
        uint8_t firing_house,
        CellCoord center_cell,
        float radius = 6.0f,
        MutantConversionType mutant_type = MutantConversionType::TiberiumFiend);

    ChronosphereResult LaunchChronosphere(
        uint8_t firing_house,
        const std::vector<uint32_t>& unit_ids,
        const std::vector<CellCoord>& dest_cells,
        bool kill_organic_infantry = true);

    ChronoTeleportEntry TeleportUnit(
        uint8_t firing_house,
        uint32_t unit_id,
        CellCoord dest_cell,
        bool kill_organic_infantry = true);

private:
    WorldSimulationContext* world_{nullptr};
    CaptureManagerSystemClass* capture_mgr_{nullptr};
};

// ----------------------------------------------------------------------------
// Cloning Vats System (Cloning=yes)
// ----------------------------------------------------------------------------
struct CloningVatRecord {
    uint32_t  building_id{0};
    uint8_t   owner_house{0};
    CellCoord exit_cell{0, 0};
    bool      is_powered{true};
    bool      is_alive{true};
};

class CloningVatsSystemClass {
public:
    explicit CloningVatsSystemClass(WorldSimulationContext* world = nullptr);

    void SetWorldContext(WorldSimulationContext* world) noexcept { world_ = world; }

    void RegisterCloningVat(uint32_t building_id, uint8_t owner_house, CellCoord exit_cell);
    void UnregisterCloningVat(uint32_t building_id);
    void SetVatPower(uint32_t building_id, bool is_powered);

    [[nodiscard]] bool HasOperationalVat(uint8_t house_id) const;
    [[nodiscard]] std::vector<CloningVatRecord> GetVatsForHouse(uint8_t house_id) const;

    // Duplicates infantry trained at primary barracks
    std::optional<uint32_t> OnInfantryTrained(uint32_t original_infantry_id);

    // Lifecycle
    void OnEntityDestroyed(uint32_t entity_id);

private:
    WorldSimulationContext* world_{nullptr};
    std::unordered_map<uint32_t, CloningVatRecord> vats_;
};

// ----------------------------------------------------------------------------
// Reclamation Grinder System (Grinding=yes)
// ----------------------------------------------------------------------------
struct GrinderRecord {
    uint32_t  building_id{0};
    uint8_t   owner_house{0};
    CellCoord position{0, 0};
    float     refund_rate{1.0f}; // 1.0f = 100% refund of cost
    bool      infantry_absorb{true};
    bool      unit_absorb{true};
    bool      is_powered{true};
    bool      is_alive{true};
};

struct GrindResult {
    bool        success{false};
    uint32_t    entity_id{0};
    uint32_t    grinder_id{0};
    uint32_t    credits_refunded{0};
    uint8_t     recipient_house{0};
    std::string message;
};

class ReclamationGrinderSystemClass {
public:
    explicit ReclamationGrinderSystemClass(
        WorldSimulationContext* world = nullptr,
        CaptureManagerSystemClass* capture_mgr = nullptr);

    void SetWorldContext(WorldSimulationContext* world) noexcept { world_ = world; }
    void SetCaptureManager(CaptureManagerSystemClass* capture_mgr) noexcept { capture_mgr_ = capture_mgr; }

    void RegisterGrinder(
        uint32_t building_id,
        uint8_t owner_house,
        CellCoord position,
        float refund_rate = 1.0f,
        bool infantry_absorb = true,
        bool unit_absorb = true);

    void UnregisterGrinder(uint32_t building_id);
    void SetGrinderPower(uint32_t building_id, bool is_powered);

    [[nodiscard]] bool HasOperationalGrinder(uint8_t house_id) const;

    // Grind entity: Absorbs units/infantry and grants credit refunds
    GrindResult GrindEntity(uint32_t grinder_id, uint32_t victim_entity_id);

    // Lifecycle
    void OnEntityDestroyed(uint32_t entity_id);

private:
    WorldSimulationContext* world_{nullptr};
    CaptureManagerSystemClass* capture_mgr_{nullptr};
    std::unordered_map<uint32_t, GrinderRecord> grinders_;
};

// ----------------------------------------------------------------------------
// Unified Manager for Modernization Subsystems
// ----------------------------------------------------------------------------
class PsionicsSuperweaponsManager {
public:
    explicit PsionicsSuperweaponsManager(int32_t map_width = 128, int32_t map_height = 128);

    WorldSimulationContext& World() noexcept { return world_; }
    CaptureManagerSystemClass& CaptureManager() noexcept { return capture_mgr_; }
    SuperweaponSystemClass& Superweapons() noexcept { return superweapons_; }
    CloningVatsSystemClass& CloningVats() noexcept { return cloning_; }
    ReclamationGrinderSystemClass& Grinder() noexcept { return grinder_; }

    void Update();

private:
    WorldSimulationContext        world_;
    CaptureManagerSystemClass     capture_mgr_;
    SuperweaponSystemClass        superweapons_;
    CloningVatsSystemClass        cloning_;
    ReclamationGrinderSystemClass grinder_;
};

} // namespace opents::subsystems
