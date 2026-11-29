// ============================================================================
// OpenTS Modernization - Urban Combat Garrison & Tech Buildings Subsystem
// File: urban_garrison_tech.cpp
// Namespace: opents::subsystems
// ============================================================================

#include "opents/subsystems/urban_garrison_tech.hpp"

#include <algorithm>
#include <cmath>

namespace opents::subsystems {

// ============================================================================
// UrbanGarrisonSystemClass Implementation
// ============================================================================

uint32_t UrbanGarrisonSystemClass::RegisterCivilianStructure(CivilianStructure structure) {
    if (structure.structure_id == 0) {
        structure.structure_id = next_structure_id_++;
    } else if (structure.structure_id >= next_structure_id_) {
        next_structure_id_ = structure.structure_id + 1;
    }

    const uint32_t id = structure.structure_id;
    structures_[id] = std::move(structure);
    return id;
}

bool UrbanGarrisonSystemClass::UnregisterCivilianStructure(uint32_t structure_id) {
    return structures_.erase(structure_id) > 0;
}

CivilianStructure* UrbanGarrisonSystemClass::GetStructure(uint32_t structure_id) noexcept {
    auto it = structures_.find(structure_id);
    return (it != structures_.end()) ? &it->second : nullptr;
}

const CivilianStructure* UrbanGarrisonSystemClass::GetStructure(uint32_t structure_id) const noexcept {
    auto it = structures_.find(structure_id);
    return (it != structures_.end()) ? &it->second : nullptr;
}

std::vector<CivilianStructure*> UrbanGarrisonSystemClass::GetAllStructures() {
    std::vector<CivilianStructure*> result;
    result.reserve(structures_.size());
    for (auto& [id, structure] : structures_) {
        result.push_back(&structure);
    }
    return result;
}

GarrisonResult UrbanGarrisonSystemClass::TryEnterGarrison(
    uint32_t structure_id,
    const GarrisonOccupant& unit,
    std::vector<GarrisonOccupant>* out_cleared_occupants)
{
    auto it = structures_.find(structure_id);
    if (it == structures_.end()) {
        return GarrisonResult::NotOccupiable;
    }

    CivilianStructure& building = it->second;
    if (!building.can_be_occupied) {
        return GarrisonResult::NotOccupiable;
    }

    if (building.current_health <= 0) {
        return GarrisonResult::Destroyed;
    }

    if (building.GetCondition() == BuildingCondition::Red) {
        return GarrisonResult::ConditionRed;
    }

    // Check if the structure is occupied by a hostile house
    const bool is_enemy_occupied = building.IsGarrisoned() && (building.garrison_house_id != unit.house_id);

    if (is_enemy_occupied) {
        // Only infantry with Assaulter=yes can breach enemy-held garrisons
        if (!unit.is_assaulter) {
            return GarrisonResult::HostileOccupied;
        }

        // Breaching logic: clear all hostile occupants
        if (out_cleared_occupants != nullptr) {
            *out_cleared_occupants = building.occupants;
        }
        building.occupants.clear();
        building.garrison_house_id = -1;

        // If the assaulter is also an occupier, garrison the cleared building
        if (unit.is_occupier) {
            building.occupants.push_back(unit);
            building.garrison_house_id = unit.house_id;
        }

        return GarrisonResult::BreachedAndCleared;
    }

    // Structure is neutral or owned by friendly forces
    if (!unit.is_occupier) {
        return GarrisonResult::UnitNotOccupier;
    }

    if (building.occupants.size() >= building.max_occupants) {
        return GarrisonResult::AlreadyFull;
    }

    building.occupants.push_back(unit);
    building.garrison_house_id = unit.house_id;
    return GarrisonResult::Success;
}

std::vector<GarrisonOccupant> UrbanGarrisonSystemClass::EvacuateGarrison(uint32_t structure_id) {
    auto it = structures_.find(structure_id);
    if (it == structures_.end()) {
        return {};
    }

    CivilianStructure& building = it->second;
    std::vector<GarrisonOccupant> evacuated = std::move(building.occupants);
    building.occupants.clear();
    building.garrison_house_id = -1;
    return evacuated;
}

GarrisonDamageReport UrbanGarrisonSystemClass::ApplyDamageToStructure(
    uint32_t structure_id,
    int32_t incoming_damage,
    bool subject_to_trenches)
{
    GarrisonDamageReport report{};
    report.structure_id = structure_id;

    auto it = structures_.find(structure_id);
    if (it == structures_.end() || it->second.current_health <= 0) {
        return report;
    }

    CivilianStructure& building = it->second;
    report.structure_damage_taken = incoming_damage;
    building.current_health = std::max(0, building.current_health - incoming_damage);

    // Distribute projectile damage to garrisoned occupants
    if (!building.occupants.empty() && incoming_damage > 0) {
        if (!subject_to_trenches) {
            // SubjectToTrenches=no: 100% bypass damage directly to occupants (Flame / Chem / Sonic)
            report.pass_through_damage_total = incoming_damage;
            for (auto& occ : building.occupants) {
                occ.current_health -= incoming_damage;
            }
        } else {
            // UC.PassThrough (15%) distributed across occupants
            const float pass_through_pct = (building.pass_through_rate > 0.0f) ? building.pass_through_rate : kDefaultPassThrough;
            const int32_t pass_through_total = static_cast<int32_t>(std::round(static_cast<float>(incoming_damage) * pass_through_pct));
            report.pass_through_damage_total = pass_through_total;

            const size_t occ_count = building.occupants.size();
            const int32_t dmg_per_occ = std::max(1, static_cast<int32_t>(pass_through_total / static_cast<int32_t>(occ_count)));

            for (auto& occ : building.occupants) {
                occ.current_health -= dmg_per_occ;
            }
        }

        // Tally casualties
        std::vector<GarrisonOccupant> survivors;
        survivors.reserve(building.occupants.size());
        for (auto& occ : building.occupants) {
            if (occ.current_health <= 0) {
                report.killed_occupant_ids.push_back(occ.unit_id);
            } else {
                survivors.push_back(std::move(occ));
            }
        }
        building.occupants = std::move(survivors);
        if (building.occupants.empty()) {
            building.garrison_house_id = -1;
        }
    }

    // Automated evacuation on ConditionRed (<= 25% health) or structural collapse
    if (building.current_health <= 0) {
        report.building_collapsed = true;
        report.evacuated_occupants = std::move(building.occupants);
        building.occupants.clear();
        building.garrison_house_id = -1;
    } else if (building.GetCondition() == BuildingCondition::Red) {
        report.condition_red_triggered = true;
        report.evacuated_occupants = std::move(building.occupants);
        building.occupants.clear();
        building.garrison_house_id = -1;
    }

    return report;
}

bool UrbanGarrisonSystemClass::CanTarget(
    uint32_t structure_id,
    CellCoord target_pos,
    float max_range) const noexcept
{
    const auto* building = GetStructure(structure_id);
    if (!building || !building->IsGarrisoned() || building->current_health <= 0) {
        return false;
    }
    return building->position.DistanceTo(target_pos) <= max_range;
}

GarrisonVolley UrbanGarrisonSystemClass::FireGarrison(
    uint32_t structure_id,
    CellCoord target_pos,
    float max_range,
    float damage_bonus)
{
    GarrisonVolley volley{};
    volley.structure_id = structure_id;

    auto* building = GetStructure(structure_id);
    if (!building || !building->IsGarrisoned() || building->current_health <= 0) {
        return volley;
    }

    if (building->position.DistanceTo(target_pos) > max_range) {
        return volley;
    }

    volley.shooter_count = building->occupants.size();
    volley.weapons_fired.reserve(building->occupants.size());

    for (const auto& occ : building->occupants) {
        const std::string& weapon = occ.GetActiveWeapon();
        volley.weapons_fired.push_back(weapon);
        const int32_t dmg = occ.GetGarrisonDamage(damage_bonus);
        volley.total_damage += dmg;
    }

    return volley;
}

CivilianStructure UrbanGarrisonSystemClass::CreateTenement(uint32_t id, CellCoord pos) {
    CivilianStructure b{};
    b.structure_id = id;
    b.type_id = "CA0001";
    b.name = "Civilian Tenement";
    b.position = pos;
    b.can_be_occupied = true;
    b.can_occupy_fire = true;
    b.max_occupants = 10;
    b.max_health = 800;
    b.current_health = 800;
    b.pass_through_rate = 0.15f;
    b.damage_multiplier = 0.75f;
    return b;
}

CivilianStructure UrbanGarrisonSystemClass::CreateOffice(uint32_t id, CellCoord pos) {
    CivilianStructure b{};
    b.structure_id = id;
    b.type_id = "CA0002";
    b.name = "Civilian Office Building";
    b.position = pos;
    b.can_be_occupied = true;
    b.can_occupy_fire = true;
    b.max_occupants = 8;
    b.max_health = 700;
    b.current_health = 700;
    b.pass_through_rate = 0.15f;
    b.damage_multiplier = 0.75f;
    return b;
}

// ============================================================================
// TechBuildingSystemClass Implementation
// ============================================================================

uint32_t TechBuildingSystemClass::RegisterTechBuilding(TechBuilding building) {
    if (building.building_id == 0) {
        building.building_id = next_building_id_++;
    } else if (building.building_id >= next_building_id_) {
        next_building_id_ = building.building_id + 1;
    }

    const uint32_t id = building.building_id;
    buildings_[id] = std::move(building);
    return id;
}

bool TechBuildingSystemClass::UnregisterTechBuilding(uint32_t building_id) {
    return buildings_.erase(building_id) > 0;
}

TechBuilding* TechBuildingSystemClass::GetTechBuilding(uint32_t building_id) noexcept {
    auto it = buildings_.find(building_id);
    return (it != buildings_.end()) ? &it->second : nullptr;
}

const TechBuilding* TechBuildingSystemClass::GetTechBuilding(uint32_t building_id) const noexcept {
    auto it = buildings_.find(building_id);
    return (it != buildings_.end()) ? &it->second : nullptr;
}

int32_t TechBuildingSystemClass::GetHouseCredits(int32_t house_id) const noexcept {
    auto it = house_credits_.find(house_id);
    return (it != house_credits_.end()) ? it->second : 0;
}

void TechBuildingSystemClass::SetHouseCredits(int32_t house_id, int32_t credits) noexcept {
    house_credits_[house_id] = credits;
}

void TechBuildingSystemClass::AddHouseCredits(int32_t house_id, int32_t delta) noexcept {
    house_credits_[house_id] += delta;
}

void TechBuildingSystemClass::RegisterUnit(TrackedUnit unit) {
    tracked_units_[unit.unit_id] = std::move(unit);
}

bool TechBuildingSystemClass::UnregisterUnit(uint32_t unit_id) {
    return tracked_units_.erase(unit_id) > 0;
}

TrackedUnit* TechBuildingSystemClass::GetUnit(uint32_t unit_id) noexcept {
    auto it = tracked_units_.find(unit_id);
    return (it != tracked_units_.end()) ? &it->second : nullptr;
}

const TrackedUnit* TechBuildingSystemClass::GetUnit(uint32_t unit_id) const noexcept {
    auto it = tracked_units_.find(unit_id);
    return (it != tracked_units_.end()) ? &it->second : nullptr;
}

std::vector<TrackedUnit*> TechBuildingSystemClass::GetUnitsForHouse(int32_t house_id) {
    std::vector<TrackedUnit*> result;
    for (auto& [id, unit] : tracked_units_) {
        if (unit.house_id == house_id) {
            result.push_back(&unit);
        }
    }
    return result;
}

bool TechBuildingSystemClass::CaptureBuilding(
    uint32_t building_id,
    int32_t capturing_house_id,
    bool is_engineer,
    std::optional<uint32_t> rng_seed,
    uint64_t capture_frame)
{
    auto it = buildings_.find(building_id);
    if (it == buildings_.end()) {
        return false;
    }

    TechBuilding& building = it->second;
    if (building.current_health <= 0 || !building.capturable) {
        return false;
    }

    if (building.needs_engineer && !is_engineer) {
        return false;
    }

    const int32_t prev_owner = building.owner_house_id;
    building.owner_house_id = capturing_house_id;

    // 1. Tech Oil Derrick: ProduceCashStartup (1000 credits) on initial or capture from neutral
    if (building.type == TechBuildingType::OilDerrick) {
        if (prev_owner < 0) {
            AddHouseCredits(capturing_house_id, building.startup_cash);
        }
        building.last_cash_frame = capture_frame;
    }

    // 2. Tech Secret Lab: Random boons generator on capture
    if (building.type == TechBuildingType::SecretLab) {
        std::vector<std::string> combined_pool = building.secret_units_pool;
        combined_pool.insert(combined_pool.end(), building.secret_infantry_pool.begin(), building.secret_infantry_pool.end());

        if (!combined_pool.empty()) {
            std::mt19937 rng(rng_seed.has_value() ? *rng_seed : std::random_device{}());
            std::uniform_int_distribution<size_t> dist(0, combined_pool.size() - 1);
            const std::string chosen_boon = combined_pool[dist(rng)];
            building.granted_boon = chosen_boon;

            auto& house_boons = house_unlocked_boons_[capturing_house_id];
            if (std::find(house_boons.begin(), house_boons.end(), chosen_boon) == house_boons.end()) {
                house_boons.push_back(chosen_boon);
            }
        }
    }

    // 3. Tech Airport: Paratroopers become available
    if (building.type == TechBuildingType::Airport) {
        building.paradrop_ready = true;
        building.last_paradrop_frame = capture_frame;
    }

    if (building.type == TechBuildingType::Hospital) {
        building.last_infantry_heal_frame = capture_frame;
    }

    if (building.type == TechBuildingType::MachineShop) {
        building.last_vehicle_heal_frame = capture_frame;
    }

    return true;
}

void TechBuildingSystemClass::Update(uint64_t current_frame) {
    for (auto& [id, building] : buildings_) {
        if (building.owner_house_id < 0 || building.current_health <= 0) {
            continue;
        }

        // 1. Tech Oil Derrick: ProduceCashAmount (20 credits) every ProduceCashDelay (30 frames)
        if (building.type == TechBuildingType::OilDerrick) {
            if (current_frame >= building.last_cash_frame + building.cash_interval_frames) {
                const uint64_t elapsed = current_frame - building.last_cash_frame;
                const uint32_t ticks = static_cast<uint32_t>(elapsed / building.cash_interval_frames);
                AddHouseCredits(building.owner_house_id, building.recurring_cash * static_cast<int32_t>(ticks));
                building.last_cash_frame += static_cast<uint64_t>(ticks) * building.cash_interval_frames;
            }
        }

        // 2. Tech Hospital: InfantryGainSelfHeal (20 HP restored every 75 frames) to all owned infantry
        if (building.type == TechBuildingType::Hospital) {
            if (current_frame >= building.last_infantry_heal_frame + building.infantry_heal_delay) {
                const uint64_t elapsed = current_frame - building.last_infantry_heal_frame;
                const uint32_t ticks = static_cast<uint32_t>(elapsed / building.infantry_heal_delay);
                const int32_t heal_total = building.infantry_heal_amount * static_cast<int32_t>(ticks);

                for (auto& [unit_id, unit] : tracked_units_) {
                    if (unit.house_id == building.owner_house_id && !unit.is_vehicle && unit.current_health > 0) {
                        unit.current_health = std::min(unit.max_health, unit.current_health + heal_total);
                    }
                }
                building.last_infantry_heal_frame += static_cast<uint64_t>(ticks) * building.infantry_heal_delay;
            }
        }

        // 3. Tech Machine Shop: UnitsGainSelfHeal (5 HP restored every 75 frames) to all owned vehicles
        if (building.type == TechBuildingType::MachineShop) {
            if (current_frame >= building.last_vehicle_heal_frame + building.vehicle_heal_delay) {
                const uint64_t elapsed = current_frame - building.last_vehicle_heal_frame;
                const uint32_t ticks = static_cast<uint32_t>(elapsed / building.vehicle_heal_delay);
                const int32_t heal_total = building.vehicle_heal_amount * static_cast<int32_t>(ticks);

                for (auto& [unit_id, unit] : tracked_units_) {
                    if (unit.house_id == building.owner_house_id && unit.is_vehicle && unit.current_health > 0) {
                        unit.current_health = std::min(unit.max_health, unit.current_health + heal_total);
                    }
                }
                building.last_vehicle_heal_frame += static_cast<uint64_t>(ticks) * building.vehicle_heal_delay;
            }
        }

        // 4. Tech Airport: Paratroopers recharge timer
        if (building.type == TechBuildingType::Airport) {
            if (!building.paradrop_ready) {
                if (current_frame >= building.last_paradrop_frame + building.paradrop_recharge_frames) {
                    building.paradrop_ready = true;
                }
            }
        }
    }
}

bool TechBuildingSystemClass::IsParaDropReady(uint32_t airport_id, uint64_t current_frame) const noexcept {
    const auto* building = GetTechBuilding(airport_id);
    if (!building || building->type != TechBuildingType::Airport || building->owner_house_id < 0 || building->current_health <= 0) {
        return false;
    }
    if (building->paradrop_ready) {
        return true;
    }
    return current_frame >= (building->last_paradrop_frame + building->paradrop_recharge_frames);
}

bool TechBuildingSystemClass::HasParaDropSupportPower(int32_t house_id) const noexcept {
    for (const auto& [id, building] : buildings_) {
        if (building.type == TechBuildingType::Airport && building.owner_house_id == house_id && building.current_health > 0) {
            return true;
        }
    }
    return false;
}

ParaDropResult TechBuildingSystemClass::LaunchParaDrop(
    uint32_t airport_id,
    CellCoord target_pos,
    uint64_t current_frame)
{
    ParaDropResult result{};
    auto* building = GetTechBuilding(airport_id);
    if (!building || building->type != TechBuildingType::Airport || building->owner_house_id < 0 || building->current_health <= 0) {
        return result;
    }

    if (!IsParaDropReady(airport_id, current_frame)) {
        return result;
    }

    building->paradrop_ready = false;
    building->last_paradrop_frame = current_frame;

    result.success = true;
    result.airport_id = airport_id;
    result.house_id = building->owner_house_id;
    result.drop_coords = target_pos;
    result.squad_units = building->paradrop_squad;
    return result;
}

std::vector<std::string> TechBuildingSystemClass::GetUnlockedBoons(int32_t house_id) const {
    auto it = house_unlocked_boons_.find(house_id);
    if (it != house_unlocked_boons_.end()) {
        return it->second;
    }
    return {};
}

bool TechBuildingSystemClass::HasUnlockedBoon(int32_t house_id, const std::string& boon_id) const {
    auto it = house_unlocked_boons_.find(house_id);
    if (it == house_unlocked_boons_.end()) {
        return false;
    }
    const auto& boons = it->second;
    return std::find(boons.begin(), boons.end(), boon_id) != boons.end();
}

TechBuilding TechBuildingSystemClass::CreateOilDerrick(uint32_t id, CellCoord pos) {
    TechBuilding b{};
    b.building_id = id;
    b.type_id = "CAOIILD";
    b.name = "Tech Oil Derrick";
    b.type = TechBuildingType::OilDerrick;
    b.position = pos;
    b.max_health = 900;
    b.current_health = 900;
    b.startup_cash = kOilDerrickStartupCash;
    b.recurring_cash = kOilDerrickRecurringCash;
    b.cash_interval_frames = kOilDerrickInterval;
    return b;
}

TechBuilding TechBuildingSystemClass::CreateHospital(uint32_t id, CellCoord pos) {
    TechBuilding b{};
    b.building_id = id;
    b.type_id = "CAHOSP";
    b.name = "Tech Hospital";
    b.type = TechBuildingType::Hospital;
    b.position = pos;
    b.max_health = 800;
    b.current_health = 800;
    b.infantry_heal_amount = kHospitalHealAmount;
    b.infantry_heal_delay = kHospitalHealDelay;
    return b;
}

TechBuilding TechBuildingSystemClass::CreateMachineShop(uint32_t id, CellCoord pos) {
    TechBuilding b{};
    b.building_id = id;
    b.type_id = "CAMACH";
    b.name = "Tech Machine Shop";
    b.type = TechBuildingType::MachineShop;
    b.position = pos;
    b.max_health = 900;
    b.current_health = 900;
    b.vehicle_heal_amount = kMachineShopHealAmount;
    b.vehicle_heal_delay = kMachineShopHealDelay;
    return b;
}

TechBuilding TechBuildingSystemClass::CreateAirport(uint32_t id, CellCoord pos) {
    TechBuilding b{};
    b.building_id = id;
    b.type_id = "CAAIRP";
    b.name = "Tech Airport";
    b.type = TechBuildingType::Airport;
    b.position = pos;
    b.max_health = 1000;
    b.current_health = 1000;
    b.paradrop_recharge_frames = kAirportRechargeFrames;
    b.paradrop_squad = {"E1", "E2", "MEDIC"};
    return b;
}

TechBuilding TechBuildingSystemClass::CreateSecretLab(uint32_t id, CellCoord pos) {
    TechBuilding b{};
    b.building_id = id;
    b.type_id = "CASLAB";
    b.name = "Tech Secret Lab";
    b.type = TechBuildingType::SecretLab;
    b.position = pos;
    b.max_health = 1000;
    b.current_health = 1000;
    b.secret_units_pool = {"SONIC", "MAMM", "STNK", "FV"};
    b.secret_infantry_pool = {"CHAMSPY", "GHOST", "PSI"};
    return b;
}

} // namespace opents::subsystems
