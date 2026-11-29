// ============================================================================
// OpenTS Modernization - Psionics, Superweapons & Cloning/Grinding Subsystems
// File: psionics_superweapons.cpp
// Namespace: opents::subsystems
// ============================================================================

#include "opents/subsystems/psionics_superweapons.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace opents::subsystems {

// ============================================================================
// WorldSimulationContext Implementation
// ============================================================================

WorldSimulationContext::WorldSimulationContext(int32_t map_width, int32_t map_height)
    : map_width_(map_width), map_height_(map_height) {}

uint32_t WorldSimulationContext::RegisterEntity(TechnoEntity entity) {
    if (entity.id == 0) {
        entity.id = next_entity_id_++;
    } else {
        if (entity.id >= next_entity_id_) {
            next_entity_id_ = entity.id + 1;
        }
    }
    const uint32_t id = entity.id;
    entities_[id] = std::move(entity);
    return id;
}

bool WorldSimulationContext::UnregisterEntity(uint32_t entity_id) {
    return entities_.erase(entity_id) > 0;
}

TechnoEntity* WorldSimulationContext::GetEntity(uint32_t entity_id) noexcept {
    auto it = entities_.find(entity_id);
    if (it != entities_.end()) {
        return &it->second;
    }
    return nullptr;
}

const TechnoEntity* WorldSimulationContext::GetEntity(uint32_t entity_id) const noexcept {
    auto it = entities_.find(entity_id);
    if (it != entities_.end()) {
        return &it->second;
    }
    return nullptr;
}

bool WorldSimulationContext::EntityExists(uint32_t entity_id) const noexcept {
    auto it = entities_.find(entity_id);
    return it != entities_.end() && it->second.is_alive;
}

uint32_t WorldSimulationContext::GetCredits(uint8_t house_id) const noexcept {
    auto it = house_credits_.find(house_id);
    return (it != house_credits_.end()) ? it->second : 0u;
}

void WorldSimulationContext::SetCredits(uint8_t house_id, uint32_t amount) noexcept {
    house_credits_[house_id] = amount;
}

void WorldSimulationContext::AddCredits(uint8_t house_id, uint32_t amount) noexcept {
    house_credits_[house_id] += amount;
}

bool WorldSimulationContext::DeductCredits(uint8_t house_id, uint32_t amount) noexcept {
    uint32_t current = GetCredits(house_id);
    if (current >= amount) {
        house_credits_[house_id] = current - amount;
        return true;
    }
    return false;
}

void WorldSimulationContext::SetCellBlocked(const CellCoord& cell, bool blocked) {
    if (blocked) {
        blocked_cells_.insert(cell);
    } else {
        blocked_cells_.erase(cell);
    }
}

bool WorldSimulationContext::IsCellBlocked(const CellCoord& cell, bool is_naval) const {
    if (!IsInMapBounds(cell)) {
        return true;
    }
    // Naval units cannot enter dry land / blocked terrain; land units cannot enter impassable cells
    (void)is_naval;
    return blocked_cells_.count(cell) > 0;
}

bool WorldSimulationContext::IsCellOccupied(const CellCoord& cell, uint32_t ignore_entity_id) const {
    for (const auto& [id, entity] : entities_) {
        if (id == ignore_entity_id) {
            continue;
        }
        if (entity.is_alive && entity.position == cell) {
            return true;
        }
    }
    return false;
}

bool WorldSimulationContext::IsInMapBounds(const CellCoord& cell) const noexcept {
    return cell.x >= 0 && cell.x < map_width_ && cell.y >= 0 && cell.y < map_height_;
}

void WorldSimulationContext::RegisterDestroyedCallback(EntityDestroyedCallback cb) {
    if (cb) {
        destroyed_callbacks_.push_back(std::move(cb));
    }
}

void WorldSimulationContext::DestroyEntity(uint32_t entity_id) {
    auto it = entities_.find(entity_id);
    if (it != entities_.end() && it->second.is_alive) {
        it->second.health = 0;
        it->second.is_alive = false;
        for (const auto& cb : destroyed_callbacks_) {
            cb(entity_id);
        }
    }
}

void WorldSimulationContext::Clear() {
    entities_.clear();
    house_credits_.clear();
    blocked_cells_.clear();
    next_entity_id_ = 1;
}

// ============================================================================
// CaptureManagerSystemClass Implementation
// ============================================================================

CaptureManagerSystemClass::CaptureManagerSystemClass(WorldSimulationContext* world)
    : world_(world) {}

void CaptureManagerSystemClass::SetWorldContext(WorldSimulationContext* world) noexcept {
    world_ = world;
}

void CaptureManagerSystemClass::RegisterEntity(const TechnoEntity& entity) {
    if (world_) {
        world_->RegisterEntity(entity);
    } else {
        internal_entities_[entity.id] = entity;
    }
}

TechnoEntity* CaptureManagerSystemClass::FindEntity(uint32_t id) {
    if (world_) {
        return world_->GetEntity(id);
    }
    auto it = internal_entities_.find(id);
    return (it != internal_entities_.end()) ? &it->second : nullptr;
}

const TechnoEntity* CaptureManagerSystemClass::FindEntity(uint32_t id) const {
    if (world_) {
        return world_->GetEntity(id);
    }
    auto it = internal_entities_.find(id);
    return (it != internal_entities_.end()) ? &it->second : nullptr;
}

void CaptureManagerSystemClass::SetControllerMaxCount(uint32_t controller_id, uint32_t max_count) {
    controller_max_counts_[controller_id] = max_count;
}

uint32_t CaptureManagerSystemClass::GetControllerMaxCount(uint32_t controller_id) const noexcept {
    auto it = controller_max_counts_.find(controller_id);
    return (it != controller_max_counts_.end()) ? it->second : 1u;
}

CaptureResult CaptureManagerSystemClass::AttemptCapture(
    uint32_t controller_id,
    uint32_t victim_id,
    float max_range,
    uint32_t max_count)
{
    TechnoEntity* controller = FindEntity(controller_id);
    if (!controller) {
        return CaptureResult::ControllerNotFound;
    }
    if (!controller->is_alive) {
        return CaptureResult::ControllerDead;
    }

    TechnoEntity* victim = FindEntity(victim_id);
    if (!victim) {
        return CaptureResult::VictimNotFound;
    }
    if (!victim->is_alive) {
        return CaptureResult::VictimDead;
    }

    // Immunity Check: ImmuneToPsionics=yes rejects all mind control attempts
    if (victim->immune_to_psionics) {
        return CaptureResult::VictimImmune;
    }

    // Already controlled by this exact controller
    if (victim->is_mind_controlled && victim->controller_id == controller_id) {
        return CaptureResult::VictimAlreadyControlledBySame;
    }

    // Sever previous tether if controlled by another psionic unit
    if (victim->is_mind_controlled && victim->controller_id != 0 && victim->controller_id != controller_id) {
        SeverTetherInternal(victim_id, /*restore_original_house=*/false);
    }

    controller_max_counts_[controller_id] = max_count;

    // MindControl.MaxCount FIFO release: release oldest victim when capturing next target
    while (true) {
        auto it = controller_victims_.find(controller_id);
        if (it == controller_victims_.end() || it->second.size() < max_count) {
            break;
        }
        const uint32_t oldest_id = it->second.front();
        SeverTetherInternal(oldest_id, /*restore_original_house=*/true);
    }

    // Preserve original house if this is the unit's first time being captured
    if (!victim->is_mind_controlled) {
        victim->original_house = victim->owner_house;
    }

    // Establish tethered mind control
    victim->owner_house = controller->owner_house;
    victim->is_mind_controlled = true;
    victim->is_permanent_control = false;
    victim->controller_id = controller_id;

    controller_victims_[controller_id].push_back(victim_id);

    const float dist = controller->position.DistanceTo(victim->position);
    victim_tethers_[victim_id] = TetherLink{
        .controller_id = controller_id,
        .victim_id = victim_id,
        .max_range = max_range,
        .current_distance = dist
    };

    return CaptureResult::Success;
}

void CaptureManagerSystemClass::SeverTetherInternal(uint32_t victim_id, bool restore_original_house) {
    auto tether_it = victim_tethers_.find(victim_id);
    if (tether_it != victim_tethers_.end()) {
        const uint32_t ctrl_id = tether_it->second.controller_id;
        auto q_it = controller_victims_.find(ctrl_id);
        if (q_it != controller_victims_.end()) {
            auto& q = q_it->second;
            q.erase(std::remove(q.begin(), q.end(), victim_id), q.end());
        }
        victim_tethers_.erase(tether_it);
    }

    TechnoEntity* victim = FindEntity(victim_id);
    if (victim) {
        if (restore_original_house) {
            victim->owner_house = victim->original_house;
        }
        victim->is_mind_controlled = false;
        victim->controller_id = 0;
        victim->is_permanent_control = false;
    }
}

bool CaptureManagerSystemClass::ReleaseVictim(uint32_t victim_id) {
    if (victim_tethers_.count(victim_id) == 0) {
        return false;
    }
    SeverTetherInternal(victim_id, /*restore_original_house=*/true);
    return true;
}

void CaptureManagerSystemClass::ReleaseAllControlledBy(uint32_t controller_id) {
    auto it = controller_victims_.find(controller_id);
    if (it == controller_victims_.end()) {
        return;
    }

    const auto victims = it->second;
    for (uint32_t v_id : victims) {
        SeverTetherInternal(v_id, /*restore_original_house=*/true);
    }
    controller_victims_.erase(controller_id);
}

void CaptureManagerSystemClass::CheckTetherDistances() {
    std::vector<uint32_t> snapped_victims;

    for (auto& [victim_id, tether] : victim_tethers_) {
        const TechnoEntity* controller = FindEntity(tether.controller_id);
        const TechnoEntity* victim = FindEntity(victim_id);

        if (!controller || !controller->is_alive || !victim || !victim->is_alive) {
            snapped_victims.push_back(victim_id);
            continue;
        }

        const float dist = controller->position.DistanceTo(victim->position);
        tether.current_distance = dist;

        // MindControl.MaxRange tether distance check: snaps if victim moves beyond max_range (e.g. 12 cells)
        if (dist > tether.max_range) {
            snapped_victims.push_back(victim_id);
        }
    }

    for (uint32_t v_id : snapped_victims) {
        SeverTetherInternal(v_id, /*restore_original_house=*/true);
    }
}

void CaptureManagerSystemClass::Update() {
    CheckTetherDistances();
}

void CaptureManagerSystemClass::OnEntityDestroyed(uint32_t entity_id) {
    // If controller died, release all tethered victims and restore original house ownership
    auto ctrl_it = controller_victims_.find(entity_id);
    if (ctrl_it != controller_victims_.end()) {
        const auto victims = ctrl_it->second;
        for (uint32_t v_id : victims) {
            SeverTetherInternal(v_id, /*restore_original_house=*/true);
        }
        controller_victims_.erase(entity_id);
    }

    // If victim died, detach from controller
    if (victim_tethers_.count(entity_id) > 0) {
        SeverTetherInternal(entity_id, /*restore_original_house=*/false);
    }
}

bool CaptureManagerSystemClass::IsVictimControlled(uint32_t victim_id) const noexcept {
    return victim_tethers_.count(victim_id) > 0;
}

uint32_t CaptureManagerSystemClass::GetControllerOf(uint32_t victim_id) const noexcept {
    auto it = victim_tethers_.find(victim_id);
    return (it != victim_tethers_.end()) ? it->second.controller_id : 0u;
}

std::vector<uint32_t> CaptureManagerSystemClass::GetControlledVictims(uint32_t controller_id) const {
    auto it = controller_victims_.find(controller_id);
    if (it != controller_victims_.end()) {
        return std::vector<uint32_t>(it->second.begin(), it->second.end());
    }
    return {};
}

std::vector<TetherLink> CaptureManagerSystemClass::GetActiveTethers() const {
    std::vector<TetherLink> result;
    result.reserve(victim_tethers_.size());
    for (const auto& [_, link] : victim_tethers_) {
        result.push_back(link);
    }
    return result;
}

size_t CaptureManagerSystemClass::GetTotalActiveTethers() const noexcept {
    return victim_tethers_.size();
}

// ============================================================================
// SuperweaponSystemClass Implementation
// ============================================================================

SuperweaponSystemClass::SuperweaponSystemClass(
    WorldSimulationContext* world,
    CaptureManagerSystemClass* capture_mgr)
    : world_(world), capture_mgr_(capture_mgr) {}

PsychicDominatorResult SuperweaponSystemClass::LaunchPsychicDominator(
    uint8_t firing_house,
    CellCoord center_cell,
    float radius,
    int32_t damage,
    bool capture_immune)
{
    PsychicDominatorResult result;
    result.target_cell = center_cell;
    result.radius = radius;
    result.damage_dealt = damage;

    if (!world_) {
        return result;
    }

    for (auto& [id, entity] : world_->GetAllEntities()) {
        if (!entity.is_alive) {
            continue;
        }

        const float dist = center_cell.DistanceTo(entity.position);
        if (dist <= radius) {
            result.units_affected++;
            entity.health -= damage;

            if (entity.health <= 0) {
                entity.health = 0;
                entity.is_alive = false;
                result.units_killed++;
                result.killed_unit_ids.push_back(id);

                if (capture_mgr_) {
                    capture_mgr_->OnEntityDestroyed(id);
                }
            } else {
                // Unit survived blast damage: evaluate permanent psionic capture
                if (entity.immune_to_psionics && !capture_immune) {
                    continue;
                }

                // If currently mind-controlled, sever the previous controller's link
                if (capture_mgr_ && entity.is_mind_controlled && entity.controller_id != 0) {
                    capture_mgr_->SeverTetherInternal(id, /*restore_original_house=*/false);
                }

                // Permanent capture to firing house
                entity.owner_house = firing_house;
                entity.is_mind_controlled = true;
                entity.is_permanent_control = true;
                entity.controller_id = 0;

                result.units_captured++;
                result.captured_unit_ids.push_back(id);
            }
        }
    }

    return result;
}

GeneticConverterResult SuperweaponSystemClass::LaunchGeneticConverter(
    uint8_t firing_house,
    CellCoord center_cell,
    float radius,
    MutantConversionType mutant_type)
{
    GeneticConverterResult result;
    result.target_cell = center_cell;
    result.radius = radius;
    result.mutant_type = mutant_type;

    if (!world_) {
        return result;
    }

    for (auto& [id, entity] : world_->GetAllEntities()) {
        if (!entity.is_alive || entity.techno_type != TechnoClassType::Infantry) {
            continue;
        }

        const float dist = center_cell.DistanceTo(entity.position);
        if (dist <= radius) {
            if (entity.immune_to_mutation) {
                continue;
            }

            // Sever active psionic tether if unit was mind controlled
            if (capture_mgr_ && entity.is_mind_controlled && entity.controller_id != 0) {
                capture_mgr_->SeverTetherInternal(id, /*restore_original_house=*/false);
            }

            // Mutate infantry into Tiberium fiend or visceroid
            if (mutant_type == MutantConversionType::TiberiumFiend) {
                entity.type_name = "FIEND";
                entity.max_health = 250;
                entity.health = 250;
            } else {
                entity.type_name = "VISC";
                entity.max_health = 300;
                entity.health = 300;
            }

            entity.owner_house = firing_house;
            entity.original_house = firing_house;
            entity.is_mind_controlled = false;
            entity.is_permanent_control = false;
            entity.controller_id = 0;

            result.infantry_converted++;
            result.converted_unit_ids.push_back(id);
        }
    }

    return result;
}

ChronoTeleportEntry SuperweaponSystemClass::TeleportUnit(
    uint8_t firing_house,
    uint32_t unit_id,
    CellCoord dest_cell,
    bool kill_organic_infantry)
{
    ChronoTeleportEntry entry{
        .unit_id = unit_id,
        .dest_cell = dest_cell,
        .status = TeleportStatus::Success
    };

    if (!world_) {
        entry.status = TeleportStatus::EntityNotFound;
        return entry;
    }

    TechnoEntity* entity = world_->GetEntity(unit_id);
    if (!entity) {
        entry.status = TeleportStatus::EntityNotFound;
        return entry;
    }
    if (!entity->is_alive) {
        entry.status = TeleportStatus::EntityDead;
        return entry;
    }

    // Buildings cannot be chronoshifted
    if (entity->techno_type == TechnoClassType::Building) {
        entry.status = TeleportStatus::BuildingNotTeleportable;
        return entry;
    }

    // Organic infantry cannot survive chronal vortex shear unless transported
    if (entity->techno_type == TechnoClassType::Infantry && kill_organic_infantry) {
        entity->health = 0;
        entity->is_alive = false;
        if (capture_mgr_) {
            capture_mgr_->OnEntityDestroyed(unit_id);
        }
        world_->DestroyEntity(unit_id);
        entry.status = TeleportStatus::ChronoKilledInfantry;
        return entry;
    }

    // Obstacle validation: terrain blockage, map bounds, or occupied cell
    if (world_->IsCellBlocked(dest_cell, entity->is_naval) ||
        world_->IsCellOccupied(dest_cell, unit_id))
    {
        entry.status = TeleportStatus::ObstacleBlocked;
        return entry;
    }

    // Successful chronoshift
    entity->position = dest_cell;
    (void)firing_house;
    return entry;
}

ChronosphereResult SuperweaponSystemClass::LaunchChronosphere(
    uint8_t firing_house,
    const std::vector<uint32_t>& unit_ids,
    const std::vector<CellCoord>& dest_cells,
    bool kill_organic_infantry)
{
    ChronosphereResult result;
    result.firing_house = firing_house;

    if (!world_) {
        return result;
    }

    const size_t count = std::min(unit_ids.size(), dest_cells.size());
    std::unordered_set<CellCoord, CellCoordHash> reserved_destinations;

    for (size_t i = 0; i < count; ++i) {
        const uint32_t unit_id = unit_ids[i];
        const CellCoord dest_cell = dest_cells[i];

        TechnoEntity* entity = world_->GetEntity(unit_id);
        if (!entity) {
            result.teleport_entries.push_back(ChronoTeleportEntry{
                .unit_id = unit_id,
                .dest_cell = dest_cell,
                .status = TeleportStatus::EntityNotFound
            });
            result.failed_teleports++;
            continue;
        }

        // Duplicate destination clash within same chronoshift batch
        if (reserved_destinations.count(dest_cell) > 0) {
            result.teleport_entries.push_back(ChronoTeleportEntry{
                .unit_id = unit_id,
                .dest_cell = dest_cell,
                .status = TeleportStatus::ObstacleBlocked
            });
            result.failed_teleports++;
            continue;
        }

        ChronoTeleportEntry entry = TeleportUnit(firing_house, unit_id, dest_cell, kill_organic_infantry);
        if (entry.status == TeleportStatus::Success) {
            reserved_destinations.insert(dest_cell);
            result.units_teleported++;
        } else if (entry.status == TeleportStatus::ChronoKilledInfantry) {
            result.infantry_killed_by_shear++;
        } else {
            result.failed_teleports++;
        }

        result.teleport_entries.push_back(entry);
    }

    return result;
}

// ============================================================================
// CloningVatsSystemClass Implementation
// ============================================================================

CloningVatsSystemClass::CloningVatsSystemClass(WorldSimulationContext* world)
    : world_(world) {}

void CloningVatsSystemClass::RegisterCloningVat(uint32_t building_id, uint8_t owner_house, CellCoord exit_cell) {
    vats_[building_id] = CloningVatRecord{
        .building_id = building_id,
        .owner_house = owner_house,
        .exit_cell = exit_cell,
        .is_powered = true,
        .is_alive = true
    };
}

void CloningVatsSystemClass::UnregisterCloningVat(uint32_t building_id) {
    vats_.erase(building_id);
}

void CloningVatsSystemClass::SetVatPower(uint32_t building_id, bool is_powered) {
    auto it = vats_.find(building_id);
    if (it != vats_.end()) {
        it->second.is_powered = is_powered;
    }
}

bool CloningVatsSystemClass::HasOperationalVat(uint8_t house_id) const {
    for (const auto& [_, vat] : vats_) {
        if (vat.owner_house == house_id && vat.is_alive && vat.is_powered) {
            return true;
        }
    }
    return false;
}

std::vector<CloningVatRecord> CloningVatsSystemClass::GetVatsForHouse(uint8_t house_id) const {
    std::vector<CloningVatRecord> result;
    for (const auto& [_, vat] : vats_) {
        if (vat.owner_house == house_id) {
            result.push_back(vat);
        }
    }
    return result;
}

std::optional<uint32_t> CloningVatsSystemClass::OnInfantryTrained(uint32_t original_infantry_id) {
    if (!world_) {
        return std::nullopt;
    }

    const TechnoEntity* original = world_->GetEntity(original_infantry_id);
    if (!original || !original->is_alive || original->techno_type != TechnoClassType::Infantry) {
        return std::nullopt;
    }

    const uint8_t house_id = original->owner_house;

    // Find an operational Cloning Vat owned by the same house
    for (const auto& [_, vat] : vats_) {
        if (vat.owner_house == house_id && vat.is_alive && vat.is_powered) {
            TechnoEntity clone;
            clone.techno_type = TechnoClassType::Infantry;
            clone.type_name = original->type_name;
            clone.owner_house = house_id;
            clone.original_house = house_id;
            clone.position = vat.exit_cell;
            clone.health = original->max_health;
            clone.max_health = original->max_health;
            clone.cost = original->cost;
            clone.immune_to_psionics = original->immune_to_psionics;
            clone.immune_to_mutation = original->immune_to_mutation;
            clone.is_alive = true;

            const uint32_t clone_id = world_->RegisterEntity(std::move(clone));
            return clone_id;
        }
    }

    return std::nullopt;
}

void CloningVatsSystemClass::OnEntityDestroyed(uint32_t entity_id) {
    auto it = vats_.find(entity_id);
    if (it != vats_.end()) {
        it->second.is_alive = false;
    }
}

// ============================================================================
// ReclamationGrinderSystemClass Implementation
// ============================================================================

ReclamationGrinderSystemClass::ReclamationGrinderSystemClass(
    WorldSimulationContext* world,
    CaptureManagerSystemClass* capture_mgr)
    : world_(world), capture_mgr_(capture_mgr) {}

void ReclamationGrinderSystemClass::RegisterGrinder(
    uint32_t building_id,
    uint8_t owner_house,
    CellCoord position,
    float refund_rate,
    bool infantry_absorb,
    bool unit_absorb)
{
    grinders_[building_id] = GrinderRecord{
        .building_id = building_id,
        .owner_house = owner_house,
        .position = position,
        .refund_rate = refund_rate,
        .infantry_absorb = infantry_absorb,
        .unit_absorb = unit_absorb,
        .is_powered = true,
        .is_alive = true
    };
}

void ReclamationGrinderSystemClass::UnregisterGrinder(uint32_t building_id) {
    grinders_.erase(building_id);
}

void ReclamationGrinderSystemClass::SetGrinderPower(uint32_t building_id, bool is_powered) {
    auto it = grinders_.find(building_id);
    if (it != grinders_.end()) {
        it->second.is_powered = is_powered;
    }
}

bool ReclamationGrinderSystemClass::HasOperationalGrinder(uint8_t house_id) const {
    for (const auto& [_, g] : grinders_) {
        if (g.owner_house == house_id && g.is_alive && g.is_powered) {
            return true;
        }
    }
    return false;
}

GrindResult ReclamationGrinderSystemClass::GrindEntity(uint32_t grinder_id, uint32_t victim_entity_id) {
    GrindResult result;
    result.entity_id = victim_entity_id;
    result.grinder_id = grinder_id;

    if (!world_) {
        result.message = "WorldSimulationContext not set";
        return result;
    }

    auto g_it = grinders_.find(grinder_id);
    if (g_it == grinders_.end() || !g_it->second.is_alive) {
        result.message = "Grinder not found or destroyed";
        return result;
    }

    const auto& grinder = g_it->second;
    if (!grinder.is_powered) {
        result.message = "Grinder is unpowered";
        return result;
    }

    TechnoEntity* victim = world_->GetEntity(victim_entity_id);
    if (!victim || !victim->is_alive) {
        result.message = "Victim entity not found or dead";
        return result;
    }

    // Type validation
    if (victim->techno_type == TechnoClassType::Infantry) {
        if (!grinder.infantry_absorb) {
            result.message = "Grinder does not accept infantry";
            return result;
        }
    } else if (victim->techno_type == TechnoClassType::Vehicle) {
        if (!grinder.unit_absorb) {
            result.message = "Grinder does not accept vehicles";
            return result;
        }
    } else {
        result.message = "Structure or aircraft cannot be ground";
        return result;
    }

    // Proximity check: victim must be in grinder vicinity (within 2 cells)
    const float dist = grinder.position.DistanceTo(victim->position);
    if (dist > 2.0f) {
        result.message = "Victim too far from grinder";
        return result;
    }

    // Credit refund calculated from victim's cost
    const uint32_t refund = static_cast<uint32_t>(static_cast<float>(victim->cost) * grinder.refund_rate);
    world_->AddCredits(grinder.owner_house, refund);

    // If victim was tethered/mind-controlled, free the controller's capture slot
    if (capture_mgr_) {
        capture_mgr_->OnEntityDestroyed(victim_entity_id);
    }

    // Destroy and absorb the entity
    world_->DestroyEntity(victim_entity_id);

    result.success = true;
    result.credits_refunded = refund;
    result.recipient_house = grinder.owner_house;
    result.message = "Entity ground successfully";
    return result;
}

void ReclamationGrinderSystemClass::OnEntityDestroyed(uint32_t entity_id) {
    auto it = grinders_.find(entity_id);
    if (it != grinders_.end()) {
        it->second.is_alive = false;
    }
}

// ============================================================================
// PsionicsSuperweaponsManager Implementation
// ============================================================================

PsionicsSuperweaponsManager::PsionicsSuperweaponsManager(int32_t map_width, int32_t map_height)
    : world_(map_width, map_height),
      capture_mgr_(&world_),
      superweapons_(&world_, &capture_mgr_),
      cloning_(&world_),
      grinder_(&world_, &capture_mgr_)
{
    world_.RegisterDestroyedCallback([this](uint32_t id) {
        capture_mgr_.OnEntityDestroyed(id);
        cloning_.OnEntityDestroyed(id);
        grinder_.OnEntityDestroyed(id);
    });
}

void PsionicsSuperweaponsManager::Update() {
    capture_mgr_.Update();
}

} // namespace opents::subsystems
