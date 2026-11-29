// ============================================================================
// OpenTS Modernization - AI Tactical Scripts & Reactive Defense Test Suite
// File: test_ai_scripts.cpp
// ============================================================================

#include "opents/subsystems/ai_tactical_scripts.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cassert>
#include <string>
#include <vector>

using namespace opents::subsystems;

namespace {

int g_Passes = 0;
int g_Failures = 0;

void Check(bool cond, const char* msg) {
    if (cond) {
        ++g_Passes;
    } else {
        ++g_Failures;
        std::fprintf(stderr, "[FAIL] %s\n", msg);
    }
}

} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);

    std::printf("============================================================\n");
    std::printf("OpenTS AI Tactical Scripts & Reactive Defense Verification\n");
    std::printf("============================================================\n");

    // ========================================================================
    // 1. Script Action Dispatcher: Action 54 (Gather at Friendly Base)
    // ========================================================================
    {
        std::printf("\n[Test 1] Script Action 54: Gather at Friendly Base Staging Area\n");
        AIScriptActionDispatcher dispatcher;
        WorldQueryContext world;
        world.friendly_base_center = CellCoord{20, 20};
        world.staging_tolerance = 5.0;

        AITeam team;
        team.team_id = 1;
        team.house_id = 0;
        team.staging_pos = CellCoord{22, 22};
        team.members.push_back(AITeamMember{.unit_id = 101, .type_name = "E1", .pos = CellCoord{50, 50}, .hp = 100});
        team.members.push_back(AITeamMember{.unit_id = 102, .type_name = "E1", .pos = CellCoord{60, 60}, .hp = 100});

        // Step 1: Units are distant from staging pos -> InProgress
        auto res1 = dispatcher.Dispatch(ScriptActionType::GatherAtFriendlyBase, 0, team, world);
        Check(res1.status == ActionExecutionStatus::InProgress, "Action 54 returns InProgress when distant");
        Check(team.state == TeamState::Gathering, "Team state transitions to Gathering");
        Check(team.members[0].pos.x < 50 && team.members[0].pos.y < 50, "Member 1 moved towards staging area");

        // Step 2: Teleport units within tolerance -> Success
        team.members[0].pos = CellCoord{23, 23};
        team.members[1].pos = CellCoord{21, 22};
        auto res2 = dispatcher.Dispatch(ScriptActionType::GatherAtFriendlyBase, 0, team, world);
        Check(res2.status == ActionExecutionStatus::Success, "Action 54 returns Success when within tolerance");
        Check(team.state == TeamState::Gathered, "Team state transitions to Gathered");
        Check(res2.affected_units_count == 2, "Action 54 affected both team members");
    }

    // ========================================================================
    // 2. Script Action Dispatcher: Action 57 (Chronoshift to Enemy Factory/Base)
    // ========================================================================
    {
        std::printf("\n[Test 2] Script Action 57: Chronoshift to Enemy Base/Factory\n");
        AIScriptActionDispatcher dispatcher;
        WorldQueryContext world;
        world.friendly_base_center = CellCoord{10, 10};
        world.enemy_base_center = CellCoord{80, 80};

        // Enemy War Factory
        world.buildings.push_back(AIBuilding{
            .building_id = 501,
            .type_name = "GAWEAP",
            .owner_house_id = 1,
            .category = BuildingCategory::WarFactory,
            .pos = CellCoord{85, 85},
            .is_factory = true
        });

        AITeam team;
        team.team_id = 2;
        team.house_id = 0;
        team.members.push_back(AITeamMember{.unit_id = 201, .type_name = "1TNK", .pos = CellCoord{10, 10}, .hp = 400});
        team.members.push_back(AITeamMember{.unit_id = 202, .type_name = "1TNK", .pos = CellCoord{11, 10}, .hp = 400});

        // Subtest 2A: Chronosphere not ready -> SuperweaponNotReady
        world.superweapons.chronosphere_ready = false;
        auto res_fail = dispatcher.Dispatch(ScriptActionType::ChronoshiftToEnemy, 6, team, world);
        Check(res_fail.status == ActionExecutionStatus::SuperweaponNotReady, "Action 57 fails when Chronosphere charging");

        // Subtest 2B: Chronosphere ready -> Successful Chronoshift displacement
        world.superweapons.chronosphere_ready = true;
        auto res_ok = dispatcher.Dispatch(ScriptActionType::ChronoshiftToEnemy, 6, team, world);
        Check(res_ok.status == ActionExecutionStatus::Success, "Action 57 succeeds when Chronosphere ready");
        Check(team.state == TeamState::Teleported, "Team state transitions to Teleported");
        Check(team.members[0].is_chronoshifted && team.members[1].is_chronoshifted, "Members marked is_chronoshifted");
        Check(team.members[0].pos.DistanceTo(CellCoord{85, 85}) < 5.0, "Team members displaced adjacent to enemy War Factory");
        Check(!world.superweapons.chronosphere_ready, "Chronosphere placed on cooldown after chronoshift");
        Check(res_ok.target_id == 501, "Action 57 correctly identified enemy War Factory target ID");
    }

    // ========================================================================
    // 3. Script Action Dispatcher: Action 64 (Garrison Neutral CanBeOccupied Building)
    // ========================================================================
    {
        std::printf("\n[Test 3] Script Action 64: Garrison Neutral CanBeOccupied Building\n");
        AIScriptActionDispatcher dispatcher;
        WorldQueryContext world;

        // Neutral civilian structure with CanBeOccupied=yes, capacity 5
        world.buildings.push_back(AIBuilding{
            .building_id = 701,
            .type_name = "CACHIG01",
            .owner_house_id = kNeutralHouseId,
            .category = BuildingCategory::Civilian,
            .pos = CellCoord{30, 30},
            .can_be_occupied = true,
            .max_occupants = 5,
            .current_occupants = 0
        });

        AITeam team;
        team.team_id = 3;
        team.house_id = 0;
        team.members.push_back(AITeamMember{.unit_id = 301, .type_name = "E1", .pos = CellCoord{28, 28}, .hp = 100});
        team.members.push_back(AITeamMember{.unit_id = 302, .type_name = "E1", .pos = CellCoord{29, 28}, .hp = 100});
        team.members.push_back(AITeamMember{.unit_id = 303, .type_name = "E2", .pos = CellCoord{28, 29}, .hp = 100});

        auto res = dispatcher.Dispatch(ScriptActionType::GarrisonNeutralBuilding, 0, team, world);
        Check(res.status == ActionExecutionStatus::Success, "Action 64 succeeds with vacant CanBeOccupied building");
        Check(team.state == TeamState::Garrisoned, "Team state transitions to Garrisoned");
        Check(res.target_id == 701, "Target ID matches neutral building");
        Check(res.affected_units_count == 3, "3 infantry members garrisoned inside");
        Check(world.buildings[0].current_occupants == 3, "Building current_occupants incremented to 3");
        Check(team.members[0].is_garrisoned && team.members[0].garrisoned_building_id == 701, "Member 1 marked garrisoned");
        Check(team.members[0].pos == CellCoord{30, 30}, "Member 1 position snap to garrison cell");

        // Subtest 3B: Fill remaining 2 slots and test overfill rejection
        team.members.push_back(AITeamMember{.unit_id = 304, .type_name = "E1", .pos = CellCoord{28, 28}, .hp = 100});
        team.members.push_back(AITeamMember{.unit_id = 305, .type_name = "E1", .pos = CellCoord{28, 28}, .hp = 100});
        team.members.push_back(AITeamMember{.unit_id = 306, .type_name = "E1", .pos = CellCoord{28, 28}, .hp = 100}); // 6th member exceeds cap

        auto res_fill = dispatcher.Dispatch(ScriptActionType::GarrisonNeutralBuilding, 0, team, world);
        Check(res_fill.status == ActionExecutionStatus::Success, "Action 64 fills remaining slots");
        Check(world.buildings[0].current_occupants == 5, "Building capacity capped strictly at max_occupants=5");
        Check(team.members[3].is_garrisoned && team.members[4].is_garrisoned, "Members 4 & 5 garrisoned");
        Check(!team.members[5].is_garrisoned, "Member 6 not garrisoned due to full capacity");

        // Subtest 3C: When fully occupied, subsequent garrison attempt fails with TargetNotFound
        AITeam team_late;
        team_late.team_id = 4;
        team_late.members.push_back(AITeamMember{.unit_id = 401, .type_name = "E1", .pos = CellCoord{28, 28}, .hp = 100});
        auto res_none = dispatcher.Dispatch(ScriptActionType::GarrisonNeutralBuilding, 0, team_late, world);
        Check(res_none.status == ActionExecutionStatus::TargetNotFound, "Action 64 returns TargetNotFound when all garrisons full");
    }

    // ========================================================================
    // 4. Script Action Dispatcher: Action 65 (Subterranean Burrow Strike)
    // ========================================================================
    {
        std::printf("\n[Test 4] Script Action 65: Subterranean Burrow Strike on Power / Superweapon\n");
        AIScriptActionDispatcher dispatcher;
        WorldQueryContext world;

        // Enemy Power Plant (GAPOWR) and Superweapon (STEK / Temple)
        world.buildings.push_back(AIBuilding{
            .building_id = 801,
            .type_name = "GAPOWR",
            .owner_house_id = 1,
            .category = BuildingCategory::PowerPlant,
            .pos = CellCoord{70, 70},
            .is_power_plant = true
        });
        world.buildings.push_back(AIBuilding{
            .building_id = 802,
            .type_name = "GATECH",
            .owner_house_id = 1,
            .category = BuildingCategory::General,
            .pos = CellCoord{80, 80}
        });
        world.buildings.push_back(AIBuilding{
            .building_id = 803,
            .type_name = "TEMPLE",
            .owner_house_id = 1,
            .category = BuildingCategory::Superweapon,
            .pos = CellCoord{90, 90},
            .is_superweapon = true
        });

        // Subtest 4A: Missing subterranean capability
        AITeam surf_team;
        surf_team.team_id = 5;
        surf_team.house_id = 0;
        surf_team.members.push_back(AITeamMember{.unit_id = 501, .type_name = "LTNK", .pos = CellCoord{10, 10}, .hp = 300, .is_subterranean = false});
        auto res_nosub = dispatcher.Dispatch(ScriptActionType::SubterraneanBurrowStrike, 0, surf_team, world);
        Check(res_nosub.status == ActionExecutionStatus::SubterraneanCapabilityMissing, "Action 65 rejects teams lacking subterranean capability");

        // Subtest 4B: Subterranean APC team priority strikes Superweapon (TEMPLE, ID 803)
        AITeam sub_team;
        sub_team.team_id = 6;
        sub_team.house_id = 0;
        sub_team.members.push_back(AITeamMember{
            .unit_id = 601,
            .type_name = "SAPC",
            .pos = CellCoord{10, 10},
            .hp = 250,
            .is_subterranean = true,
            .is_burrowed = false
        });

        auto res_strike = dispatcher.Dispatch(ScriptActionType::SubterraneanBurrowStrike, 0, sub_team, world);
        Check(res_strike.status == ActionExecutionStatus::Success, "Action 65 subterranean strike succeeds");
        Check(sub_team.state == TeamState::BurrowStrikeActive, "Team state transitions to BurrowStrikeActive");
        Check(res_strike.target_id == 803, "Action 65 correctly prioritized enemy Superweapon (ID 803)");
        Check(sub_team.members[0].pos == CellCoord{91, 90}, "Subterranean unit surfaced adjacent to target coordinates");
        Check(!sub_team.members[0].is_burrowed, "Unit surfaced (is_burrowed=false) ready for ambush");

        // Subtest 4C: If Superweapon destroyed, strikes Power Plant next
        world.buildings[2].is_destroyed = true;
        auto res_power = dispatcher.Dispatch(ScriptActionType::SubterraneanBurrowStrike, 0, sub_team, world);
        Check(res_power.target_id == 801, "Action 65 prioritized Power Plant (ID 801) when superweapon unavailable");
        Check(sub_team.members[0].pos == CellCoord{71, 70}, "Unit surfaced adjacent to Power Plant");
    }

    // ========================================================================
    // 5. Script Action Dispatcher: Action 66 (Subterranean Evacuate / Extract)
    // ========================================================================
    {
        std::printf("\n[Test 5] Script Action 66: Subterranean Evacuate / Extract Team\n");
        AIScriptActionDispatcher dispatcher;
        WorldQueryContext world;
        world.friendly_base_center = CellCoord{15, 15};

        AITeam sub_team;
        sub_team.team_id = 7;
        sub_team.house_id = 0;
        sub_team.staging_pos = CellCoord{12, 12};
        sub_team.members.push_back(AITeamMember{
            .unit_id = 701,
            .type_name = "SAPC",
            .pos = CellCoord{85, 85}, // In enemy territory
            .hp = 250,
            .is_subterranean = true,
            .is_burrowed = false
        });

        auto res = dispatcher.Dispatch(ScriptActionType::SubterraneanEvacuate, 0, sub_team, world);
        Check(res.status == ActionExecutionStatus::Success, "Action 66 subterranean evacuation succeeds");
        Check(sub_team.state == TeamState::Evacuated, "Team state transitions to Evacuated");
        Check(sub_team.members[0].is_burrowed, "Unit is subterranean burrowed (underground) during extract");
        Check(sub_team.members[0].pos == CellCoord{12, 12}, "Unit extracted back to staging / friendly base position");
    }

    // ========================================================================
    // 6. Script Action Dispatcher: Additional RA2/YR Actions (53, 55, 63, Raw Dispatch)
    // ========================================================================
    {
        std::printf("\n[Test 6] Additional Script Actions (53 Standoff, 55 Iron Curtain, Raw Dispatch)\n");
        AIScriptActionDispatcher dispatcher;
        WorldQueryContext world;
        world.friendly_base_center = CellCoord{10, 10};
        world.enemy_base_center = CellCoord{90, 90};
        world.ai_safe_distance = 15.0;
        world.superweapons.iron_curtain_ready = true;

        AITeam team;
        team.team_id = 8;
        team.house_id = 0;
        team.members.push_back(AITeamMember{.unit_id = 801, .type_name = "3TNK", .pos = CellCoord{10, 10}, .hp = 800});

        // Action 53: Standoff at enemy base perimeter
        auto res53 = dispatcher.Dispatch(ScriptActionType::GatherAtEnemyBase, 0, team, world);
        Check(res53.status == ActionExecutionStatus::Success, "Action 53 standoff succeeds");
        Check(team.state == TeamState::Staging, "Team state transitions to Staging");
        Check(team.members[0].pos.DistanceTo(world.enemy_base_center) >= 14.0, "Team maintains AISafeDistance from enemy base");

        // Action 55: Iron Curtain application
        auto res55 = dispatcher.Dispatch(ScriptActionType::IronCurtainWait, 0, team, world);
        Check(res55.status == ActionExecutionStatus::Success, "Action 55 grants Iron Curtain");
        Check(team.members[0].is_iron_curtained, "Unit marked is_iron_curtained");
        Check(team.members[0].invulnerability_frames == 450, "Unit granted 450 invulnerability frames");

        // Raw Dispatch: test dispatching by raw integers (e.g. INI entries "63,0")
        auto res_raw = dispatcher.DispatchRaw(63, 0, team, world);
        Check(res_raw.status == ActionExecutionStatus::Success, "Raw dispatch of Action 63 succeeds");
        Check(team.state == TeamState::Patrolling, "Team state transitions to Patrolling");

        // Invalid raw dispatch outside 53..66
        auto res_inv = dispatcher.DispatchRaw(99, 0, team, world);
        Check(res_inv.status == ActionExecutionStatus::InvalidAction, "Raw dispatch outside range returns InvalidAction");
    }

    // ========================================================================
    // 7. Multi-Factory Duplication Fix (AllowParallelAIQueues)
    // ========================================================================
    {
        std::printf("\n[Test 7] Multi-Factory Duplication Fix: AllowParallelAIQueues\n");
        AIFactoryQueueManager factory_mgr;

        // Register 3 War Factories for House 0:
        // Factory 1: Primary War Factory (pos {20, 20}, rally {22, 20})
        // Factory 2: Secondary War Factory (pos {30, 20}, rally {32, 20})
        // Factory 3: Secondary War Factory (pos {40, 20}, rally {42, 20})
        factory_mgr.RegisterFactory(FactoryStructure{
            .factory_id = 1,
            .owner_house_id = 0,
            .type = FactoryType::WarFactory,
            .is_primary = true,
            .pos = CellCoord{20, 20},
            .rally_point = CellCoord{22, 20}
        });
        factory_mgr.RegisterFactory(FactoryStructure{
            .factory_id = 2,
            .owner_house_id = 0,
            .type = FactoryType::WarFactory,
            .is_primary = false,
            .pos = CellCoord{30, 20},
            .rally_point = CellCoord{32, 20}
        });
        factory_mgr.RegisterFactory(FactoryStructure{
            .factory_id = 3,
            .owner_house_id = 0,
            .type = FactoryType::WarFactory,
            .is_primary = false,
            .pos = CellCoord{40, 20},
            .rally_point = CellCoord{42, 20}
        });

        // Subtest 7A: YRParity Mode (AllowParallelAIQueues = false, default)
        // Ensures only primary factory produces units, preventing cloning bug.
        Check(!factory_mgr.GetAllowParallelAIQueues(), "Default AllowParallelAIQueues is false (YRParity default)");

        factory_mgr.QueueUnit(0, FactoryType::WarFactory, "RHINO", 50);

        // Advance 49 frames -> not yet finished
        auto spawns_mid = factory_mgr.Update(49);
        Check(spawns_mid.empty(), "No units spawned before build time completes");

        // Advance 1 frame -> build finishes at frame 50
        auto spawns_fin = factory_mgr.Update(1);
        Check(spawns_fin.size() == 1, "Exactly 1 unit spawned when AllowParallelAIQueues=false (No cloning!)");
        Check(spawns_fin[0].factory_id == 1, "Spawned strictly from primary factory (ID 1)");
        Check(spawns_fin[0].spawn_pos == CellCoord{22, 20}, "Spawned at primary factory rally point");
        Check(factory_mgr.GetTotalSpawnedCount() == 1, "Total history recorded exactly 1 unit spawned");

        // Subtest 7B: Switch Primary Factory to Factory 2
        factory_mgr.SetPrimaryFactory(2);
        const auto* prim = factory_mgr.GetPrimaryFactory(0, FactoryType::WarFactory);
        Check(prim != nullptr && prim->factory_id == 2, "Primary factory successfully changed to ID 2");

        factory_mgr.QueueUnit(0, FactoryType::WarFactory, "RHINO", 50);
        factory_mgr.Update(50);
        Check(factory_mgr.GetTotalSpawnedCount() == 2, "Second unit produced");
        Check(factory_mgr.GetSpawnHistory()[1].factory_id == 2, "Second unit spawned at new primary factory ID 2");

        // Subtest 7C: Vanilla TS Bug Mode (AllowParallelAIQueues = true)
        // Verifies the classic Tiberian Sun cloning bug where every factory produces duplicate units.
        factory_mgr.SetAllowParallelAIQueues(true);
        Check(factory_mgr.GetAllowParallelAIQueues(), "AllowParallelAIQueues enabled (TS bug replication)");

        factory_mgr.QueueUnit(0, FactoryType::WarFactory, "APOC", 60);
        auto bug_spawns = factory_mgr.Update(60);

        Check(bug_spawns.size() == 3, "Vanilla TS bug duplicated 1 queued order into 3 spawned units across 3 factories!");
        Check(bug_spawns[0].factory_id == 1 && bug_spawns[1].factory_id == 2 && bug_spawns[2].factory_id == 3,
              "All 3 factories concurrently cloned and spawned the unit");
    }

    // ========================================================================
    // 8. Reactive AI Defense: Triggering Force Shield vs High-Threat Superweapons
    // ========================================================================
    {
        std::printf("\n[Test 8] Reactive AI Defense: Force Shield vs High-Threat Superweapons\n");
        AIReactiveDefenseManager defense_mgr;
        defense_mgr.SetHouseId(0);
        defense_mgr.SetAISuperDefenseFrames(60); // AISuperDefenseFrames=60 from INI
        defense_mgr.SetForceShieldRadius(4);
        defense_mgr.SetForceShieldDuration(450);
        defense_mgr.SetForceShieldBlackoutDuration(300);

        Check(defense_mgr.GetAISuperDefenseFrames() == 60, "AISuperDefenseFrames correctly initialized to 60");

        // High threat discriminator check
        Check(AIReactiveDefenseManager::IsHighThreat(SuperweaponThreatType::NuclearMissile), "Nuke is high threat");
        Check(AIReactiveDefenseManager::IsHighThreat(SuperweaponThreatType::PsychicDominator), "Psychic Dominator is high threat");
        Check(AIReactiveDefenseManager::IsHighThreat(SuperweaponThreatType::GeneticMutator), "Genetic Mutator is high threat");
        Check(!AIReactiveDefenseManager::IsHighThreat(SuperweaponThreatType::IonCannon), "Ion Cannon is not high threat (does not trigger Force Shield)");

        // Subtest 8A: Nuclear Strike with ETA = 120 frames
        // Frame 0..60: ETA drops from 120 to 60. Shield should NOT deploy until ETA <= 60.
        uint32_t nuke_id = defense_mgr.RegisterIncomingThreat(
            SuperweaponThreatType::NuclearMissile,
            1, // Source: Enemy House 1
            0, // Target: AI House 0
            CellCoord{50, 50},
            120 // ETA = 120 frames
        );
        Check(nuke_id > 0, "Registered nuke threat has valid ID");

        // Advance 50 frames (ETA drops to 70 > 60) -> Force Shield should still be ready / inactive
        defense_mgr.Update(50);
        Check(defense_mgr.GetForceShieldStatus().is_ready, "Force Shield holds fire while threat ETA (70) > 60");
        Check(!defense_mgr.GetForceShieldStatus().is_active, "Force Shield not activated prematurely");
        Check(!defense_mgr.IsPowerBlackedOut(), "No power blackout while holding fire");

        // Advance 20 frames (ETA drops to 50 <= 60) -> Force Shield MUST REACTIVELY DEPLOY!
        auto evs_react = defense_mgr.Update(20);
        Check(!evs_react.empty() && evs_react[0].force_shield_triggered, "Reactive Force Shield deployed within 60 frames window");
        Check(defense_mgr.GetForceShieldStatus().is_active, "Force Shield is currently ACTIVE");
        Check(!defense_mgr.GetForceShieldStatus().is_ready, "Force Shield is not ready (on cooldown / active)");
        Check(defense_mgr.GetForceShieldStatus().shield_center == CellCoord{50, 50}, "Force Shield centered on nuke impact point");
        Check(defense_mgr.IsPowerBlackedOut(), "Base entered temporary power blackout from Force Shield");
        Check(defense_mgr.IsCellProtectedByForceShield(CellCoord{52, 51}), "Adjacent friendly building at {52, 51} is protected");

        // Advance remaining 50 frames -> Detonation at ETA = 0!
        auto evs_det = defense_mgr.Update(50);
        Check(!evs_det.empty(), "Detonation event emitted at ETA = 0");
        Check(defense_mgr.GetThreats()[0].detonated, "Threat marked detonated");
        Check(defense_mgr.GetThreats()[0].shield_absorbed, "Nuclear blast COMPLETELY ABSORBED by active Force Shield!");

        // Subtest 8B: Advance past blackout and shield duration
        // Total duration = 450 frames. We've spent 50 frames since activation.
        // Blackout duration = 300 frames. We've spent 50 frames (remaining 250).
        defense_mgr.Update(260);
        Check(!defense_mgr.IsPowerBlackedOut(), "Power blackout expires after 300 frames");
        Check(defense_mgr.GetForceShieldStatus().is_active, "Force Shield still active (duration 450 frames)");

        defense_mgr.Update(150);
        Check(!defense_mgr.GetForceShieldStatus().is_active, "Force Shield expired after 450 frames");

        // Subtest 8C: Moderate threat (Ion Cannon) does NOT trigger Force Shield
        defense_mgr.ResetForceShieldReadiness();
        defense_mgr.RegisterIncomingThreat(
            SuperweaponThreatType::IonCannon,
            1, 0, CellCoord{60, 60}, 50 // ETA = 50 <= 60
        );
        defense_mgr.Update(30);
        Check(!defense_mgr.GetForceShieldStatus().is_active, "Ion Cannon (moderate threat) does NOT trigger Force Shield");

        // Subtest 8D: Psychic Dominator & Genetic Mutator Trigger Force Shield
        defense_mgr.ClearThreats();
        defense_mgr.ResetForceShieldReadiness();
        defense_mgr.RegisterIncomingThreat(
            SuperweaponThreatType::PsychicDominator,
            1, 0, CellCoord{70, 70}, 40
        );
        auto dom_ev = defense_mgr.Update(10);
        Check(!dom_ev.empty() && dom_ev[0].force_shield_triggered, "Psychic Dominator triggers reactive Force Shield");

        defense_mgr.ClearThreats();
        defense_mgr.ResetForceShieldReadiness();
        defense_mgr.RegisterIncomingThreat(
            SuperweaponThreatType::GeneticMutator,
            1, 0, CellCoord{80, 80}, 30
        );
        auto mut_ev = defense_mgr.Update(10);
        Check(!mut_ev.empty() && mut_ev[0].force_shield_triggered, "Genetic Mutator triggers reactive Force Shield");
    }

    // ========================================================================
    // 9. Facade Verification: Combined AITacticalSubsystem
    // ========================================================================
    {
        std::printf("\n[Test 9] Integrated AITacticalSubsystem Facade\n");
        AITacticalSubsystem subsystem;

        // Verify subcomponent access
        auto& dispatcher = subsystem.GetScriptDispatcher();
        auto& factories = subsystem.GetFactoryManager();
        auto& defense = subsystem.GetReactiveDefense();

        factories.RegisterFactory(FactoryStructure{
            .factory_id = 10,
            .owner_house_id = 0,
            .type = FactoryType::Barracks,
            .is_primary = true
        });

        defense.SetHouseId(0);
        defense.RegisterIncomingThreat(SuperweaponThreatType::NuclearMissile, 1, 0, CellCoord{10, 10}, 50);

        factories.QueueUnit(0, FactoryType::Barracks, "E1", 20);

        // Update facade for 30 frames
        subsystem.Update(30);

        Check(factories.GetTotalSpawnedCount() == 1, "Factory produced unit via unified subsystem tick");
        Check(defense.GetForceShieldStatus().is_active, "Reactive defense triggered via unified subsystem tick");

        AITeam team;
        team.team_id = 99;
        team.staging_pos = CellCoord{5, 5};
        team.members.push_back(AITeamMember{.unit_id = 999, .pos = CellCoord{5, 5}, .hp = 100});
        WorldQueryContext world;
        auto res = dispatcher.Dispatch(ScriptActionType::GatherAtFriendlyBase, 0, team, world);
        Check(res.status == ActionExecutionStatus::Success, "Script dispatcher functional through subsystem");
    }

    // ========================================================================
    // Summary
    // ========================================================================
    std::printf("\n============================================================\n");
    std::printf("Results: %d Passed, %d Failed\n", g_Passes, g_Failures);
    std::printf("============================================================\n");

    return g_Failures > 0 ? 1 : 0;
}
