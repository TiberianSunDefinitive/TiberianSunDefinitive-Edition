// ============================================================================
// OpenTS Modernization - AI Tactical Scripts, Factory Queue & Reactive Defense
// File: ai_tactical_scripts.cpp
// Namespace: opents::subsystems
// ============================================================================

#include "opents/subsystems/ai_tactical_scripts.hpp"

#include <cmath>
#include <algorithm>
#include <string_view>

namespace opents::subsystems {

// ============================================================================
// AITeam Member & Helper Implementations
// ============================================================================

bool AITeam::HasSubterraneanCapability() const noexcept {
    for (const auto& m : members) {
        if (m.hp > 0 && m.is_subterranean) {
            return true;
        }
    }
    return false;
}

size_t AITeam::ActiveMemberCount() const noexcept {
    size_t count = 0;
    for (const auto& m : members) {
        if (m.hp > 0) {
            ++count;
        }
    }
    return count;
}

CellCoord AITeam::CenterOfMass() const noexcept {
    int64_t sum_x = 0;
    int64_t sum_y = 0;
    size_t count = 0;
    for (const auto& m : members) {
        if (m.hp > 0) {
            sum_x += m.pos.x;
            sum_y += m.pos.y;
            ++count;
        }
    }
    if (count == 0) {
        return staging_pos;
    }
    return CellCoord{
        static_cast<int32_t>(sum_x / static_cast<int64_t>(count)),
        static_cast<int32_t>(sum_y / static_cast<int64_t>(count))
    };
}

// ============================================================================
// AIScriptActionDispatcher Implementation
// ============================================================================

std::string_view AIScriptActionDispatcher::ActionName(ScriptActionType action) noexcept {
    switch (action) {
        case ScriptActionType::GatherAtEnemyBase:
            return "53: GatherAtEnemyBase";
        case ScriptActionType::GatherAtFriendlyBase:
            return "54: GatherAtFriendlyBase";
        case ScriptActionType::IronCurtainWait:
            return "55: IronCurtainWait";
        case ScriptActionType::ChronosphereWait:
            return "56: ChronosphereWait";
        case ScriptActionType::ChronoshiftToEnemy:
            return "57: ChronoshiftToEnemy";
        case ScriptActionType::MoveToFriendlyStructure:
            return "58: MoveToFriendlyStructure";
        case ScriptActionType::AttackStructureWithProp:
            return "59: AttackStructureWithProp";
        case ScriptActionType::WaitForAirSupport:
            return "60: WaitForAirSupport";
        case ScriptActionType::AttackEnemyInfantry:
            return "61: AttackEnemyInfantry";
        case ScriptActionType::AttackEnemyUnits:
            return "62: AttackEnemyUnits";
        case ScriptActionType::PatrolArea:
            return "63: PatrolArea";
        case ScriptActionType::GarrisonNeutralBuilding:
            return "64: GarrisonNeutralBuilding";
        case ScriptActionType::SubterraneanBurrowStrike:
            return "65: SubterraneanBurrowStrike";
        case ScriptActionType::SubterraneanEvacuate:
            return "66: SubterraneanEvacuate";
        default:
            return "UnknownAction";
    }
}

DispatchResult AIScriptActionDispatcher::Dispatch(
    ScriptActionType action,
    int32_t argument,
    AITeam& team,
    WorldQueryContext& world)
{
    switch (action) {
        case ScriptActionType::GatherAtEnemyBase:
            return ExecuteAction53_GatherAtEnemyBase(argument, team, world);
        case ScriptActionType::GatherAtFriendlyBase:
            return ExecuteAction54_GatherAtFriendlyBase(argument, team, world);
        case ScriptActionType::IronCurtainWait:
            return ExecuteAction55_IronCurtainWait(argument, team, world);
        case ScriptActionType::ChronosphereWait:
            return ExecuteAction56_ChronosphereWait(argument, team, world);
        case ScriptActionType::ChronoshiftToEnemy:
            return ExecuteAction57_ChronoshiftToEnemy(argument, team, world);
        case ScriptActionType::MoveToFriendlyStructure:
            return ExecuteAction58_MoveToFriendlyStructure(argument, team, world);
        case ScriptActionType::AttackStructureWithProp:
            return ExecuteAction59_AttackStructureWithProp(argument, team, world);
        case ScriptActionType::WaitForAirSupport:
            return ExecuteAction60_WaitForAirSupport(argument, team, world);
        case ScriptActionType::AttackEnemyInfantry:
            return ExecuteAction61_AttackEnemyInfantry(argument, team, world);
        case ScriptActionType::AttackEnemyUnits:
            return ExecuteAction62_AttackEnemyUnits(argument, team, world);
        case ScriptActionType::PatrolArea:
            return ExecuteAction63_PatrolArea(argument, team, world);
        case ScriptActionType::GarrisonNeutralBuilding:
            return ExecuteAction64_GarrisonNeutralBuilding(argument, team, world);
        case ScriptActionType::SubterraneanBurrowStrike:
            return ExecuteAction65_SubterraneanBurrowStrike(argument, team, world);
        case ScriptActionType::SubterraneanEvacuate:
            return ExecuteAction66_SubterraneanEvacuate(argument, team, world);
        default:
            return DispatchResult{
                .status = ActionExecutionStatus::InvalidAction,
                .action = action,
                .description = "Unrecognized script action type",
                .target_id = -1,
                .affected_units_count = 0
            };
    }
}

DispatchResult AIScriptActionDispatcher::DispatchRaw(
    int32_t raw_action_id,
    int32_t argument,
    AITeam& team,
    WorldQueryContext& world)
{
    if (raw_action_id >= 53 && raw_action_id <= 66) {
        return Dispatch(static_cast<ScriptActionType>(raw_action_id), argument, team, world);
    }
    return DispatchResult{
        .status = ActionExecutionStatus::InvalidAction,
        .action = ScriptActionType::GatherAtFriendlyBase,
        .description = "Action ID out of modernizer range 53..66",
        .target_id = -1,
        .affected_units_count = 0
    };
}

// 53: Gather outside enemy base (at AISafeDistance)
DispatchResult AIScriptActionDispatcher::ExecuteAction53_GatherAtEnemyBase(
    int32_t /*arg*/,
    AITeam& team,
    WorldQueryContext& world)
{
    const CellCoord enemy_pos = world.enemy_base_center;
    const CellCoord friendly_pos = world.friendly_base_center;

    // Vector from enemy to friendly base
    const double dx = static_cast<double>(friendly_pos.x - enemy_pos.x);
    const double dy = static_cast<double>(friendly_pos.y - enemy_pos.y);
    const double len = std::max(1.0, std::sqrt(dx * dx + dy * dy));

    // Standoff staging position outside enemy perimeter
    const double standoff = world.ai_safe_distance;
    const CellCoord staging_target{
        enemy_pos.x + static_cast<int32_t>((dx / len) * standoff),
        enemy_pos.y + static_cast<int32_t>((dy / len) * standoff)
    };

    int32_t affected = 0;
    for (auto& m : team.members) {
        if (m.hp > 0) {
            m.pos = staging_target;
            ++affected;
        }
    }
    team.state = TeamState::Staging;

    return DispatchResult{
        .status = ActionExecutionStatus::Success,
        .action = ScriptActionType::GatherAtEnemyBase,
        .description = "Team gathered at enemy base standoff perimeter",
        .target_id = -1,
        .affected_units_count = affected
    };
}

// 54: Gather at friendly base staging area
DispatchResult AIScriptActionDispatcher::ExecuteAction54_GatherAtFriendlyBase(
    int32_t /*arg*/,
    AITeam& team,
    WorldQueryContext& world)
{
    const CellCoord target = (team.staging_pos.x != 0 || team.staging_pos.y != 0)
                                 ? team.staging_pos
                                 : world.friendly_base_center;

    bool all_in_staging = true;
    int32_t affected = 0;

    for (auto& m : team.members) {
        if (m.hp <= 0) continue;
        ++affected;

        const double dist = m.pos.DistanceTo(target);
        if (dist > world.staging_tolerance) {
            all_in_staging = false;
            // Move unit towards staging area
            const double dx = static_cast<double>(target.x - m.pos.x);
            const double dy = static_cast<double>(target.y - m.pos.y);
            const double step = std::min(dist, 5.0);
            m.pos.x += static_cast<int32_t>((dx / dist) * step);
            m.pos.y += static_cast<int32_t>((dy / dist) * step);
        }
    }

    if (all_in_staging) {
        team.state = TeamState::Gathered;
        return DispatchResult{
            .status = ActionExecutionStatus::Success,
            .action = ScriptActionType::GatherAtFriendlyBase,
            .description = "Team successfully gathered at friendly base staging area",
            .target_id = -1,
            .affected_units_count = affected
        };
    }

    team.state = TeamState::Gathering;
    return DispatchResult{
        .status = ActionExecutionStatus::InProgress,
        .action = ScriptActionType::GatherAtFriendlyBase,
        .description = "Team members moving toward friendly staging area",
        .target_id = -1,
        .affected_units_count = affected
    };
}

// 55: Wait for / apply Iron Curtain
DispatchResult AIScriptActionDispatcher::ExecuteAction55_IronCurtainWait(
    int32_t /*arg*/,
    AITeam& team,
    WorldQueryContext& world)
{
    if (!world.superweapons.iron_curtain_ready) {
        return DispatchResult{
            .status = ActionExecutionStatus::SuperweaponNotReady,
            .action = ScriptActionType::IronCurtainWait,
            .description = "Iron Curtain superweapon charging",
            .target_id = -1,
            .affected_units_count = 0
        };
    }

    int32_t affected = 0;
    for (auto& m : team.members) {
        if (m.hp > 0) {
            m.is_iron_curtained = true;
            m.invulnerability_frames = world.superweapons.iron_curtain_duration_frames;
            ++affected;
        }
    }
    world.superweapons.iron_curtain_ready = false;

    return DispatchResult{
        .status = ActionExecutionStatus::Success,
        .action = ScriptActionType::IronCurtainWait,
        .description = "Iron Curtain activated; team granted invulnerability",
        .target_id = -1,
        .affected_units_count = affected
    };
}

// 56: Wait for Chronosphere charge
DispatchResult AIScriptActionDispatcher::ExecuteAction56_ChronosphereWait(
    int32_t /*arg*/,
    AITeam& /*team*/,
    WorldQueryContext& world)
{
    if (world.superweapons.chronosphere_ready) {
        return DispatchResult{
            .status = ActionExecutionStatus::Success,
            .action = ScriptActionType::ChronosphereWait,
            .description = "Chronosphere superweapon ready for displacement",
            .target_id = -1,
            .affected_units_count = 0
        };
    }

    return DispatchResult{
        .status = ActionExecutionStatus::InProgress,
        .action = ScriptActionType::ChronosphereWait,
        .description = "Chronosphere charging",
        .target_id = -1,
        .affected_units_count = 0
    };
}

// 57: Chronoshift to enemy base/factory
DispatchResult AIScriptActionDispatcher::ExecuteAction57_ChronoshiftToEnemy(
    int32_t argument,
    AITeam& team,
    WorldQueryContext& world)
{
    if (!world.superweapons.chronosphere_ready) {
        return DispatchResult{
            .status = ActionExecutionStatus::SuperweaponNotReady,
            .action = ScriptActionType::ChronoshiftToEnemy,
            .description = "Chronosphere superweapon is not ready",
            .target_id = -1,
            .affected_units_count = 0
        };
    }

    // Locate target: enemy factory or enemy base
    CellCoord target_cell = world.enemy_base_center;
    int32_t target_building_id = -1;

    // If argument == 6 or quarry requested, search for enemy factory
    for (const auto& b : world.buildings) {
        if (b.owner_house_id != team.house_id && b.owner_house_id != kNeutralHouseId && !b.is_destroyed) {
            if (argument == 6 || b.is_factory || b.category == BuildingCategory::WarFactory || b.category == BuildingCategory::Barracks) {
                target_cell = b.pos;
                target_building_id = static_cast<int32_t>(b.building_id);
                break;
            }
        }
    }

    // Teleport team members adjacent to target
    int32_t affected = 0;
    for (size_t i = 0; i < team.members.size(); ++i) {
        auto& m = team.members[i];
        if (m.hp > 0) {
            m.pos = CellCoord{
                target_cell.x + static_cast<int32_t>(i % 3) + 1,
                target_cell.y + static_cast<int32_t>(i / 3)
            };
            m.is_chronoshifted = true;
            ++affected;
        }
    }

    world.superweapons.chronosphere_ready = false; // Trigger cooldown
    team.state = TeamState::Teleported;

    return DispatchResult{
        .status = ActionExecutionStatus::Success,
        .action = ScriptActionType::ChronoshiftToEnemy,
        .description = "Team chronoshifted to enemy target sector",
        .target_id = target_building_id,
        .affected_units_count = affected
    };
}

// 58: Move to friendly structure
DispatchResult AIScriptActionDispatcher::ExecuteAction58_MoveToFriendlyStructure(
    int32_t /*arg*/,
    AITeam& team,
    WorldQueryContext& world)
{
    const CellCoord com = team.CenterOfMass();
    const AIBuilding* best_bld = nullptr;
    double best_dist = 1e9;

    for (const auto& b : world.buildings) {
        if (b.owner_house_id == team.house_id && !b.is_destroyed) {
            const double d = com.DistanceTo(b.pos);
            if (d < best_dist) {
                best_dist = d;
                best_bld = &b;
            }
        }
    }

    const CellCoord target = best_bld ? best_bld->pos : world.friendly_base_center;
    int32_t affected = 0;
    for (auto& m : team.members) {
        if (m.hp > 0) {
            m.pos = target;
            ++affected;
        }
    }
    team.state = TeamState::Moving;

    return DispatchResult{
        .status = ActionExecutionStatus::Success,
        .action = ScriptActionType::MoveToFriendlyStructure,
        .description = "Team moved to friendly structure",
        .target_id = best_bld ? static_cast<int32_t>(best_bld->building_id) : -1,
        .affected_units_count = affected
    };
}

// 59: Attack nearest enemy building with property
DispatchResult AIScriptActionDispatcher::ExecuteAction59_AttackStructureWithProp(
    int32_t argument,
    AITeam& team,
    WorldQueryContext& world)
{
    const CellCoord com = team.CenterOfMass();
    const AIBuilding* target = nullptr;
    double best_dist = 1e9;

    for (const auto& b : world.buildings) {
        if (b.owner_house_id != team.house_id && b.owner_house_id != kNeutralHouseId && !b.is_destroyed) {
            if (argument == 0 || static_cast<int32_t>(b.category) == argument) {
                const double d = com.DistanceTo(b.pos);
                if (d < best_dist) {
                    best_dist = d;
                    target = &b;
                }
            }
        }
    }

    if (!target) {
        return DispatchResult{
            .status = ActionExecutionStatus::TargetNotFound,
            .action = ScriptActionType::AttackStructureWithProp,
            .description = "No enemy building matching property found",
            .target_id = -1,
            .affected_units_count = 0
        };
    }

    team.state = TeamState::Attacking;
    return DispatchResult{
        .status = ActionExecutionStatus::Success,
        .action = ScriptActionType::AttackStructureWithProp,
        .description = "Team dispatched to attack enemy structure",
        .target_id = static_cast<int32_t>(target->building_id),
        .affected_units_count = static_cast<int32_t>(team.ActiveMemberCount())
    };
}

// 60: Wait for air support
DispatchResult AIScriptActionDispatcher::ExecuteAction60_WaitForAirSupport(
    int32_t /*arg*/,
    AITeam& team,
    WorldQueryContext& /*world*/)
{
    team.state = TeamState::Staging;
    return DispatchResult{
        .status = ActionExecutionStatus::Success,
        .action = ScriptActionType::WaitForAirSupport,
        .description = "Team holding position awaiting coordinated airstrike",
        .target_id = -1,
        .affected_units_count = static_cast<int32_t>(team.ActiveMemberCount())
    };
}

// 61: Attack enemy infantry
DispatchResult AIScriptActionDispatcher::ExecuteAction61_AttackEnemyInfantry(
    int32_t /*arg*/,
    AITeam& team,
    WorldQueryContext& /*world*/)
{
    team.state = TeamState::Attacking;
    return DispatchResult{
        .status = ActionExecutionStatus::Success,
        .action = ScriptActionType::AttackEnemyInfantry,
        .description = "Team engaged hostile infantry",
        .target_id = -1,
        .affected_units_count = static_cast<int32_t>(team.ActiveMemberCount())
    };
}

// 62: Attack enemy vehicles/units
DispatchResult AIScriptActionDispatcher::ExecuteAction62_AttackEnemyUnits(
    int32_t /*arg*/,
    AITeam& team,
    WorldQueryContext& /*world*/)
{
    team.state = TeamState::Attacking;
    return DispatchResult{
        .status = ActionExecutionStatus::Success,
        .action = ScriptActionType::AttackEnemyUnits,
        .description = "Team engaged hostile vehicles and units",
        .target_id = -1,
        .affected_units_count = static_cast<int32_t>(team.ActiveMemberCount())
    };
}

// 63: Patrol area
DispatchResult AIScriptActionDispatcher::ExecuteAction63_PatrolArea(
    int32_t /*arg*/,
    AITeam& team,
    WorldQueryContext& /*world*/)
{
    team.state = TeamState::Patrolling;
    return DispatchResult{
        .status = ActionExecutionStatus::Success,
        .action = ScriptActionType::PatrolArea,
        .description = "Team entered defensive patrol routine",
        .target_id = -1,
        .affected_units_count = static_cast<int32_t>(team.ActiveMemberCount())
    };
}

// 64: Garrison nearest neutral CanBeOccupied building
DispatchResult AIScriptActionDispatcher::ExecuteAction64_GarrisonNeutralBuilding(
    int32_t /*arg*/,
    AITeam& team,
    WorldQueryContext& world)
{
    const CellCoord com = team.CenterOfMass();
    AIBuilding* best_bld = nullptr;
    double best_dist = 1e9;

    for (auto& b : world.buildings) {
        if (b.owner_house_id == kNeutralHouseId &&
            b.can_be_occupied &&
            !b.is_destroyed &&
            b.current_occupants < b.max_occupants)
        {
            const double d = com.DistanceTo(b.pos);
            if (d < best_dist) {
                best_dist = d;
                best_bld = &b;
            }
        }
    }

    if (!best_bld) {
        return DispatchResult{
            .status = ActionExecutionStatus::TargetNotFound,
            .action = ScriptActionType::GarrisonNeutralBuilding,
            .description = "No vacant neutral CanBeOccupied building in range",
            .target_id = -1,
            .affected_units_count = 0
        };
    }

    int32_t available_slots = best_bld->max_occupants - best_bld->current_occupants;
    int32_t garrisoned = 0;

    for (auto& m : team.members) {
        if (m.hp > 0 && !m.is_garrisoned && available_slots > 0) {
            m.is_garrisoned = true;
            m.garrisoned_building_id = static_cast<int32_t>(best_bld->building_id);
            m.pos = best_bld->pos;
            best_bld->current_occupants++;
            --available_slots;
            ++garrisoned;
        }
    }

    team.state = TeamState::Garrisoned;

    return DispatchResult{
        .status = ActionExecutionStatus::Success,
        .action = ScriptActionType::GarrisonNeutralBuilding,
        .description = "Infantry team garrisoned neutral structure",
        .target_id = static_cast<int32_t>(best_bld->building_id),
        .affected_units_count = garrisoned
    };
}

// 65: Subterranean burrow strike onto high-priority enemy target (Power Plant / Superweapon)
DispatchResult AIScriptActionDispatcher::ExecuteAction65_SubterraneanBurrowStrike(
    int32_t /*arg*/,
    AITeam& team,
    WorldQueryContext& world)
{
    if (!team.HasSubterraneanCapability()) {
        return DispatchResult{
            .status = ActionExecutionStatus::SubterraneanCapabilityMissing,
            .action = ScriptActionType::SubterraneanBurrowStrike,
            .description = "Team lacks subterranean units (SAPC / Devil's Tongue required)",
            .target_id = -1,
            .affected_units_count = 0
        };
    }

    const CellCoord com = team.CenterOfMass();
    const AIBuilding* target = nullptr;
    double best_dist = 1e9;

    // Priority 1: Enemy Superweapons
    for (const auto& b : world.buildings) {
        if (b.owner_house_id != team.house_id && b.owner_house_id != kNeutralHouseId && !b.is_destroyed) {
            if (b.is_superweapon || b.category == BuildingCategory::Superweapon ||
                b.type_name.find("STEK") != std::string::npos ||
                b.type_name.find("TEMPLE") != std::string::npos ||
                b.type_name.find("NUKE") != std::string::npos ||
                b.type_name.find("DOM") != std::string::npos)
            {
                const double d = com.DistanceTo(b.pos);
                if (d < best_dist) {
                    best_dist = d;
                    target = &b;
                }
            }
        }
    }

    // Priority 2: Enemy Power Plants (GAPOWR, NAPOWR, etc.)
    if (!target) {
        best_dist = 1e9;
        for (const auto& b : world.buildings) {
            if (b.owner_house_id != team.house_id && b.owner_house_id != kNeutralHouseId && !b.is_destroyed) {
                if (b.is_power_plant || b.category == BuildingCategory::PowerPlant ||
                    b.type_name.find("POWR") != std::string::npos)
                {
                    const double d = com.DistanceTo(b.pos);
                    if (d < best_dist) {
                        best_dist = d;
                        target = &b;
                    }
                }
            }
        }
    }

    // Priority 3: Any enemy structure
    if (!target) {
        best_dist = 1e9;
        for (const auto& b : world.buildings) {
            if (b.owner_house_id != team.house_id && b.owner_house_id != kNeutralHouseId && !b.is_destroyed) {
                const double d = com.DistanceTo(b.pos);
                if (d < best_dist) {
                    best_dist = d;
                    target = &b;
                }
            }
        }
    }

    if (!target) {
        return DispatchResult{
            .status = ActionExecutionStatus::TargetNotFound,
            .action = ScriptActionType::SubterraneanBurrowStrike,
            .description = "No enemy high-priority target found for subterranean strike",
            .target_id = -1,
            .affected_units_count = 0
        };
    }

    // Execute burrow and emergence adjacent to high-priority target
    const CellCoord strike_pos{target->pos.x + 1, target->pos.y};
    int32_t affected = 0;

    for (auto& m : team.members) {
        if (m.hp > 0) {
            m.pos = strike_pos;
            // Emerges from subterranean tunnel at target
            m.is_burrowed = false;
            ++affected;
        }
    }

    team.state = TeamState::BurrowStrikeActive;

    return DispatchResult{
        .status = ActionExecutionStatus::Success,
        .action = ScriptActionType::SubterraneanBurrowStrike,
        .description = "Subterranean team burrowed under defenses and surfaced adjacent to high-priority target",
        .target_id = static_cast<int32_t>(target->building_id),
        .affected_units_count = affected
    };
}

// 66: Subterranean evacuate / extract team
DispatchResult AIScriptActionDispatcher::ExecuteAction66_SubterraneanEvacuate(
    int32_t /*arg*/,
    AITeam& team,
    WorldQueryContext& world)
{
    if (!team.HasSubterraneanCapability()) {
        return DispatchResult{
            .status = ActionExecutionStatus::SubterraneanCapabilityMissing,
            .action = ScriptActionType::SubterraneanEvacuate,
            .description = "Team lacks subterranean extraction vehicle",
            .target_id = -1,
            .affected_units_count = 0
        };
    }

    const CellCoord extract_pos = (team.staging_pos.x != 0 || team.staging_pos.y != 0)
                                      ? team.staging_pos
                                      : world.friendly_base_center;

    int32_t affected = 0;
    for (auto& m : team.members) {
        if (m.hp > 0) {
            // Burrow underground to evade surface pursuit
            m.is_burrowed = true;
            m.pos = extract_pos;
            ++affected;
        }
    }

    team.state = TeamState::Evacuated;

    return DispatchResult{
        .status = ActionExecutionStatus::Success,
        .action = ScriptActionType::SubterraneanEvacuate,
        .description = "Team burrowed underground and extracted back to safe perimeter",
        .target_id = -1,
        .affected_units_count = affected
    };
}

// ============================================================================
// 2. AIFactoryQueueManager Implementation (Multi-Factory Duplication Fix)
// ============================================================================

void AIFactoryQueueManager::RegisterFactory(const FactoryStructure& factory) {
    // If incoming factory is marked primary, demote any existing primary for same house & type
    if (factory.is_primary) {
        for (auto& f : factories_) {
            if (f.owner_house_id == factory.owner_house_id && f.type == factory.type) {
                f.is_primary = false;
            }
        }
    }

    factories_.push_back(factory);

    // If no factory was marked primary for this (house, type), ensure at least one is primary
    const auto* prim = GetPrimaryFactory(factory.owner_house_id, factory.type);
    if (!prim) {
        for (auto& f : factories_) {
            if (f.owner_house_id == factory.owner_house_id && f.type == factory.type && f.is_active) {
                f.is_primary = true;
                break;
            }
        }
    }
}

void AIFactoryQueueManager::RemoveFactory(uint32_t factory_id) {
    uint8_t house = 0;
    FactoryType type = FactoryType::WarFactory;
    bool was_primary = false;

    auto it = std::remove_if(factories_.begin(), factories_.end(), [&](const FactoryStructure& f) {
        if (f.factory_id == factory_id) {
            house = f.owner_house_id;
            type = f.type;
            was_primary = f.is_primary;
            return true;
        }
        return false;
    });
    factories_.erase(it, factories_.end());

    if (was_primary) {
        for (auto& f : factories_) {
            if (f.owner_house_id == house && f.type == type && f.is_active) {
                f.is_primary = true;
                break;
            }
        }
    }
}

void AIFactoryQueueManager::SetPrimaryFactory(uint32_t factory_id) {
    uint8_t target_house = 0;
    FactoryType target_type = FactoryType::WarFactory;
    bool found = false;

    for (auto& f : factories_) {
        if (f.factory_id == factory_id) {
            target_house = f.owner_house_id;
            target_type = f.type;
            found = true;
            break;
        }
    }

    if (!found) return;

    for (auto& f : factories_) {
        if (f.owner_house_id == target_house && f.type == target_type) {
            f.is_primary = (f.factory_id == factory_id);
        }
    }
}

const FactoryStructure* AIFactoryQueueManager::GetPrimaryFactory(uint8_t house_id, FactoryType type) const noexcept {
    for (const auto& f : factories_) {
        if (f.owner_house_id == house_id && f.type == type && f.is_primary && f.is_active) {
            return &f;
        }
    }
    // Fallback: first active factory
    for (const auto& f : factories_) {
        if (f.owner_house_id == house_id && f.type == type && f.is_active) {
            return &f;
        }
    }
    return nullptr;
}

std::vector<const FactoryStructure*> AIFactoryQueueManager::GetFactoriesForHouse(uint8_t house_id, FactoryType type) const {
    std::vector<const FactoryStructure*> result;
    for (const auto& f : factories_) {
        if (f.owner_house_id == house_id && f.type == type && f.is_active) {
            result.push_back(&f);
        }
    }
    return result;
}

uint32_t AIFactoryQueueManager::QueueUnit(uint8_t house_id, FactoryType type, const std::string& unit_name, uint32_t build_frames) {
    const uint32_t order_id = next_order_id_++;
    orders_.push_back(ProductionOrder{
        .order_id = order_id,
        .owner_house_id = house_id,
        .factory_type = type,
        .unit_name = unit_name,
        .total_frames = std::max(1u, build_frames),
        .progress_frames = 0,
        .completed = false
    });
    return order_id;
}

std::vector<SpawnedUnitEvent> AIFactoryQueueManager::Update(uint32_t delta_frames) {
    current_frame_ += delta_frames;
    std::vector<SpawnedUnitEvent> tick_spawns;

    for (auto& order : orders_) {
        if (order.completed) continue;

        auto matching_factories = GetFactoriesForHouse(order.owner_house_id, order.factory_type);
        if (matching_factories.empty()) {
            continue; // Cannot build without factory
        }

        order.progress_frames += delta_frames;
        if (order.progress_frames >= order.total_frames) {
            order.completed = true;

            if (!allow_parallel_ai_queues_) {
                // YRParity Fix: Only the primary factory spawns exactly ONE unit
                const auto* prim = GetPrimaryFactory(order.owner_house_id, order.factory_type);
                if (prim) {
                    const SpawnedUnitEvent ev{
                        .spawn_id = next_spawn_id_++,
                        .factory_id = prim->factory_id,
                        .owner_house_id = order.owner_house_id,
                        .unit_name = order.unit_name,
                        .spawn_pos = (prim->rally_point.x != 0 || prim->rally_point.y != 0) ? prim->rally_point : prim->pos,
                        .frame = current_frame_
                    };
                    tick_spawns.push_back(ev);
                    spawn_history_.push_back(ev);
                }
            } else {
                // Vanilla TS Bug: Each factory independently duplicates unit production
                for (const auto* f : matching_factories) {
                    const SpawnedUnitEvent ev{
                        .spawn_id = next_spawn_id_++,
                        .factory_id = f->factory_id,
                        .owner_house_id = order.owner_house_id,
                        .unit_name = order.unit_name,
                        .spawn_pos = (f->rally_point.x != 0 || f->rally_point.y != 0) ? f->rally_point : f->pos,
                        .frame = current_frame_
                    };
                    tick_spawns.push_back(ev);
                    spawn_history_.push_back(ev);
                }
            }
        }
    }

    // Clean up completed orders
    auto it = std::remove_if(orders_.begin(), orders_.end(), [](const ProductionOrder& o) {
        return o.completed;
    });
    orders_.erase(it, orders_.end());

    return tick_spawns;
}

// ============================================================================
// 3. AIReactiveDefenseManager Implementation (Force Shield Superweapon Reaction)
// ============================================================================

uint32_t AIReactiveDefenseManager::RegisterIncomingThreat(
    SuperweaponThreatType type,
    uint8_t source_house,
    uint8_t target_house,
    CellCoord impact_pos,
    int32_t eta_frames)
{
    const uint32_t tid = next_threat_id_++;
    threats_.push_back(IncomingThreat{
        .threat_id = tid,
        .type = type,
        .source_house_id = source_house,
        .target_house_id = target_house,
        .impact_pos = impact_pos,
        .eta_frames = eta_frames,
        .is_active = true,
        .detonated = false,
        .shield_absorbed = false
    });
    return tid;
}

bool AIReactiveDefenseManager::TriggerForceShield(CellCoord center) {
    if (!shield_.is_ready || shield_.is_active) {
        return false;
    }
    shield_.is_active = true;
    shield_.is_ready = false;
    shield_.shield_center = center;
    shield_.shield_radius = force_shield_radius_;
    shield_.remaining_shield_frames = force_shield_duration_;
    shield_.remaining_blackout_frames = force_shield_blackout_duration_;
    shield_.cooldown_frames = force_shield_cooldown_duration_;
    return true;
}

void AIReactiveDefenseManager::ResetForceShieldReadiness() noexcept {
    shield_.is_ready = true;
    shield_.is_active = false;
    shield_.remaining_shield_frames = 0;
    shield_.remaining_blackout_frames = 0;
    shield_.cooldown_frames = 0;
}

bool AIReactiveDefenseManager::IsCellProtectedByForceShield(CellCoord cell) const noexcept {
    if (!shield_.is_active) return false;
    return cell.DistanceTo(shield_.shield_center) <= static_cast<double>(shield_.shield_radius);
}

std::vector<ReactiveDefenseEvent> AIReactiveDefenseManager::Update(uint32_t delta_frames) {
    current_frame_ += delta_frames;
    std::vector<ReactiveDefenseEvent> tick_events;

    // 1. Advance Force Shield active & blackout timers
    if (shield_.is_active) {
        if (shield_.remaining_shield_frames > delta_frames) {
            shield_.remaining_shield_frames -= delta_frames;
        } else {
            shield_.remaining_shield_frames = 0;
            shield_.is_active = false;
        }
    }

    if (shield_.remaining_blackout_frames > 0) {
        if (shield_.remaining_blackout_frames > delta_frames) {
            shield_.remaining_blackout_frames -= delta_frames;
        } else {
            shield_.remaining_blackout_frames = 0;
        }
    }

    if (!shield_.is_ready && !shield_.is_active) {
        if (shield_.cooldown_frames > delta_frames) {
            shield_.cooldown_frames -= delta_frames;
        } else {
            shield_.cooldown_frames = 0;
            shield_.is_ready = true;
        }
    }

    // 2. Evaluate incoming threats
    for (auto& threat : threats_) {
        if (!threat.is_active) continue;

        threat.eta_frames -= static_cast<int32_t>(delta_frames);

        // Reactive AI Defense: Trigger within AISuperDefenseFrames (60) for high-threat SWs
        if (threat.target_house_id == ai_house_id_ &&
            !threat.shield_triggered &&
            IsHighThreat(threat.type) &&
            threat.eta_frames <= static_cast<int32_t>(ai_super_defense_frames_) &&
            threat.eta_frames > 0)
        {
            if (shield_.is_ready && !shield_.is_active) {
                threat.shield_triggered = true;
                TriggerForceShield(threat.impact_pos);

                const ReactiveDefenseEvent ev{
                    .frame = current_frame_,
                    .threat_id = threat.threat_id,
                    .threat_type = threat.type,
                    .defense_pos = threat.impact_pos,
                    .force_shield_triggered = true,
                    .description = "Reactive AI Force Shield deployed within AISuperDefenseFrames window"
                };
                tick_events.push_back(ev);
                event_log_.push_back(ev);
            }
        }

        // Detonation check
        if (threat.eta_frames <= 0 && !threat.detonated) {
            threat.detonated = true;
            threat.is_active = false;

            const bool protected_by_shield = IsCellProtectedByForceShield(threat.impact_pos);
            threat.shield_absorbed = protected_by_shield;

            const ReactiveDefenseEvent ev{
                .frame = current_frame_,
                .threat_id = threat.threat_id,
                .threat_type = threat.type,
                .defense_pos = threat.impact_pos,
                .force_shield_triggered = false,
                .description = protected_by_shield
                    ? "Superweapon blast absorbed by active Force Shield"
                    : "Superweapon blast struck unprotected target"
            };
            tick_events.push_back(ev);
            event_log_.push_back(ev);
        }
    }

    return tick_events;
}

} // namespace opents::subsystems
