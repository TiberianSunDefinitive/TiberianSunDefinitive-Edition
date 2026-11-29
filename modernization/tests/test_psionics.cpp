// ============================================================================
// OpenTS Modernization - Psionics, Superweapons & Cloning/Grinding Test Suite
// File: test_psionics.cpp
// ============================================================================

#include "opents/subsystems/psionics_superweapons.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace opents::subsystems;

namespace {

int g_Passes = 0;
int g_Failures = 0;

void Check(bool condition, const char* test_name) {
    if (condition) {
        ++g_Passes;
        std::printf("  [PASS] %s\n", test_name);
    } else {
        ++g_Failures;
        std::fprintf(stderr, "  [FAIL] %s\n", test_name);
    }
}

// ----------------------------------------------------------------------------
// Test Group 1: Mind Control & CaptureManagerSystemClass
// ----------------------------------------------------------------------------

void Test_PsionicAdept_SingleCapture() {
    std::printf("\n--- Test: Psionic Adept Single Mind Control ---\n");
    CaptureManagerSystemClass capture_mgr;

    TechnoEntity adept{
        .id = 1,
        .techno_type = TechnoClassType::Infantry,
        .type_name = "PSI",
        .owner_house = 2, // Cabal/Yuri
        .original_house = 2,
        .position = {10, 10},
        .health = 150,
        .max_health = 150,
        .cost = 1200,
        .is_alive = true,
        .immune_to_psionics = true
    };

    TechnoEntity tank{
        .id = 2,
        .techno_type = TechnoClassType::Vehicle,
        .type_name = "HTNK",
        .owner_house = 1, // GDI
        .original_house = 1,
        .position = {14, 10},
        .health = 800,
        .max_health = 800,
        .cost = 800,
        .is_alive = true,
        .immune_to_psionics = false
    };

    capture_mgr.RegisterEntity(adept);
    capture_mgr.RegisterEntity(tank);

    CaptureResult res = capture_mgr.AttemptCapture(1, 2, 12.0f, 1);
    Check(res == CaptureResult::Success, "AttemptCapture returns Success");

    TechnoEntity* captured = capture_mgr.FindEntity(2);
    Check(captured != nullptr, "Captured tank found");
    Check(captured->owner_house == 2, "Tank ownership transferred to Adept's house (House 2)");
    Check(captured->original_house == 1, "Tank original house retained as House 1");
    Check(captured->is_mind_controlled == true, "Tank marked as mind controlled");
    Check(captured->controller_id == 1, "Tank controller ID points to Adept");
    Check(capture_mgr.IsVictimControlled(2), "CaptureManager reports tank is controlled");
    Check(capture_mgr.GetControllerOf(2) == 1, "GetControllerOf returns Adept ID 1");
}

void Test_PsionicAdept_FIFOCapture() {
    std::printf("\n--- Test: Psionic Adept FIFO Release (MaxCount=1) ---\n");
    CaptureManagerSystemClass capture_mgr;

    TechnoEntity adept{
        .id = 1,
        .techno_type = TechnoClassType::Infantry,
        .type_name = "PSI",
        .owner_house = 2,
        .original_house = 2,
        .position = {10, 10},
        .is_alive = true
    };

    TechnoEntity tank_a{
        .id = 2,
        .techno_type = TechnoClassType::Vehicle,
        .type_name = "LTNK",
        .owner_house = 1,
        .original_house = 1,
        .position = {12, 10},
        .is_alive = true
    };

    TechnoEntity tank_b{
        .id = 3,
        .techno_type = TechnoClassType::Vehicle,
        .type_name = "HTNK",
        .owner_house = 1,
        .original_house = 1,
        .position = {13, 10},
        .is_alive = true
    };

    capture_mgr.RegisterEntity(adept);
    capture_mgr.RegisterEntity(tank_a);
    capture_mgr.RegisterEntity(tank_b);

    // Capture Tank A (MaxCount = 1)
    capture_mgr.AttemptCapture(1, 2, 12.0f, 1);
    Check(capture_mgr.FindEntity(2)->owner_house == 2, "Tank A captured by House 2");

    // Capture Tank B with same Adept (MaxCount = 1) -> Tank A released FIFO
    capture_mgr.AttemptCapture(1, 3, 12.0f, 1);

    Check(capture_mgr.FindEntity(3)->owner_house == 2, "Tank B captured by House 2");
    Check(capture_mgr.FindEntity(3)->is_mind_controlled == true, "Tank B is mind controlled");

    // Tank A should have reverted to original owner (House 1)
    TechnoEntity* tank_a_ptr = capture_mgr.FindEntity(2);
    Check(tank_a_ptr->owner_house == 1, "Tank A reverted ownership to original House 1 (FIFO release)");
    Check(tank_a_ptr->is_mind_controlled == false, "Tank A is no longer mind controlled");
    Check(tank_a_ptr->controller_id == 0, "Tank A controller ID cleared");
    Check(!capture_mgr.IsVictimControlled(2), "CaptureManager no longer tracks Tank A");

    auto controlled = capture_mgr.GetControlledVictims(1);
    Check(controlled.size() == 1 && controlled[0] == 3, "Adept currently controls only Tank B");
}

void Test_PsionicAdept_MultiCountFIFOCapture() {
    std::printf("\n--- Test: Multi-Victim FIFO Queue (MaxCount=2) ---\n");
    CaptureManagerSystemClass capture_mgr;

    TechnoEntity master{
        .id = 10,
        .techno_type = TechnoClassType::Infantry,
        .type_name = "YURIPR",
        .owner_house = 2,
        .original_house = 2,
        .position = {20, 20},
        .is_alive = true
    };

    TechnoEntity t1{.id = 11, .techno_type = TechnoClassType::Vehicle, .owner_house = 1, .original_house = 1, .position = {22, 20}, .is_alive = true};
    TechnoEntity t2{.id = 12, .techno_type = TechnoClassType::Vehicle, .owner_house = 1, .original_house = 1, .position = {23, 20}, .is_alive = true};
    TechnoEntity t3{.id = 13, .techno_type = TechnoClassType::Vehicle, .owner_house = 1, .original_house = 1, .position = {24, 20}, .is_alive = true};

    capture_mgr.RegisterEntity(master);
    capture_mgr.RegisterEntity(t1);
    capture_mgr.RegisterEntity(t2);
    capture_mgr.RegisterEntity(t3);

    // Capture T1 and T2 (MaxCount = 2)
    capture_mgr.AttemptCapture(10, 11, 12.0f, 2);
    capture_mgr.AttemptCapture(10, 12, 12.0f, 2);

    Check(capture_mgr.GetControlledVictims(10).size() == 2, "Master holds 2 victims simultaneously");

    // Capture T3 -> T1 released FIFO, T2 and T3 remain held
    capture_mgr.AttemptCapture(10, 13, 12.0f, 2);

    Check(capture_mgr.FindEntity(11)->owner_house == 1, "Oldest victim T1 released back to House 1");
    Check(capture_mgr.FindEntity(12)->owner_house == 2, "T2 remains controlled by House 2");
    Check(capture_mgr.FindEntity(13)->owner_house == 2, "T3 is now controlled by House 2");

    auto current_victims = capture_mgr.GetControlledVictims(10);
    Check(current_victims.size() == 2, "Master holds exactly 2 victims");
    Check(current_victims[0] == 12 && current_victims[1] == 13, "Victims are T2 and T3");
}

void Test_PsionicAdept_MaxRangeTetherBreak() {
    std::printf("\n--- Test: Mind Control Tether Range Check (MaxRange=12) ---\n");
    CaptureManagerSystemClass capture_mgr;

    TechnoEntity adept{
        .id = 1,
        .techno_type = TechnoClassType::Infantry,
        .owner_house = 2,
        .original_house = 2,
        .position = {10, 10},
        .is_alive = true
    };

    TechnoEntity victim{
        .id = 2,
        .techno_type = TechnoClassType::Vehicle,
        .owner_house = 1,
        .original_house = 1,
        .position = {15, 10}, // Distance 5 cells <= 12
        .is_alive = true
    };

    capture_mgr.RegisterEntity(adept);
    capture_mgr.RegisterEntity(victim);

    capture_mgr.AttemptCapture(1, 2, 12.0f, 1);
    Check(capture_mgr.IsVictimControlled(2), "Victim controlled within tether range");

    // Move victim to (23, 10) -> distance is 13 cells > 12.0f
    TechnoEntity* v_ptr = capture_mgr.FindEntity(2);
    v_ptr->position = {23, 10};

    capture_mgr.Update(); // Evaluates tether distances

    Check(!capture_mgr.IsVictimControlled(2), "Tether snapped when victim exceeded 12 cells");
    Check(v_ptr->owner_house == 1, "Victim restored to original House 1 on tether break");
    Check(v_ptr->is_mind_controlled == false, "Victim mind control flag cleared");
    Check(capture_mgr.GetControlledVictims(1).empty(), "Adept has 0 victims after snap");
}

void Test_PsionicImmunityCheck() {
    std::printf("\n--- Test: Psionic Immunity Check (ImmuneToPsionics=yes) ---\n");
    CaptureManagerSystemClass capture_mgr;

    TechnoEntity adept{
        .id = 1,
        .techno_type = TechnoClassType::Infantry,
        .owner_house = 2,
        .original_house = 2,
        .position = {10, 10},
        .is_alive = true
    };

    TechnoEntity immune_unit{
        .id = 2,
        .techno_type = TechnoClassType::Infantry,
        .type_name = "CYC3", // Cyborg Commando
        .owner_house = 1,
        .original_house = 1,
        .position = {12, 10},
        .is_alive = true,
        .immune_to_psionics = true // Immune!
    };

    capture_mgr.RegisterEntity(adept);
    capture_mgr.RegisterEntity(immune_unit);

    CaptureResult res = capture_mgr.AttemptCapture(1, 2, 12.0f, 1);
    Check(res == CaptureResult::VictimImmune, "Capture rejected with VictimImmune");

    TechnoEntity* unit_ptr = capture_mgr.FindEntity(2);
    Check(unit_ptr->owner_house == 1, "Immune unit retains original House 1");
    Check(!unit_ptr->is_mind_controlled, "Immune unit is not mind controlled");
    Check(!capture_mgr.IsVictimControlled(2), "CaptureManager does not register immune unit");
}

void Test_ControllerDeathRestoresOwnership() {
    std::printf("\n--- Test: Death of Controller Restores Ownership ---\n");
    CaptureManagerSystemClass capture_mgr;

    TechnoEntity adept{
        .id = 1,
        .techno_type = TechnoClassType::Infantry,
        .owner_house = 2,
        .original_house = 2,
        .position = {10, 10},
        .is_alive = true
    };

    TechnoEntity tank{
        .id = 2,
        .techno_type = TechnoClassType::Vehicle,
        .owner_house = 1,
        .original_house = 1,
        .position = {14, 10},
        .is_alive = true
    };

    capture_mgr.RegisterEntity(adept);
    capture_mgr.RegisterEntity(tank);

    capture_mgr.AttemptCapture(1, 2, 12.0f, 1);
    Check(capture_mgr.FindEntity(2)->owner_house == 2, "Tank controlled by Adept");

    // Adept dies
    adept.is_alive = false;
    capture_mgr.OnEntityDestroyed(1);

    TechnoEntity* tank_ptr = capture_mgr.FindEntity(2);
    Check(tank_ptr->owner_house == 1, "Tank ownership reverted to House 1 upon controller death");
    Check(tank_ptr->is_mind_controlled == false, "Tank is no longer mind controlled");
    Check(tank_ptr->controller_id == 0, "Tank controller ID cleared");
    Check(!capture_mgr.IsVictimControlled(2), "CaptureManager shows no active tethers");
}

void Test_VictimDeathCleansUpTether() {
    std::printf("\n--- Test: Death of Victim Cleans Up Controller Slot ---\n");
    CaptureManagerSystemClass capture_mgr;

    TechnoEntity adept{.id = 1, .techno_type = TechnoClassType::Infantry, .owner_house = 2, .original_house = 2, .position = {10, 10}, .is_alive = true};
    TechnoEntity tank{.id = 2, .techno_type = TechnoClassType::Vehicle, .owner_house = 1, .original_house = 1, .position = {12, 10}, .is_alive = true};

    capture_mgr.RegisterEntity(adept);
    capture_mgr.RegisterEntity(tank);

    capture_mgr.AttemptCapture(1, 2, 12.0f, 1);
    Check(capture_mgr.GetControlledVictims(1).size() == 1, "Adept has 1 victim");

    // Tank is destroyed in combat
    capture_mgr.OnEntityDestroyed(2);

    Check(capture_mgr.GetControlledVictims(1).empty(), "Controller victim slot freed after victim death");
    Check(!capture_mgr.IsVictimControlled(2), "Victim tether record erased");
}

// ----------------------------------------------------------------------------
// Test Group 2: Superweapons
// ----------------------------------------------------------------------------

void Test_PsychicDominator_DamageAndPermanentCapture() {
    std::printf("\n--- Test: Psychic Dominator Blast Damage & Permanent Capture ---\n");
    WorldSimulationContext world;
    CaptureManagerSystemClass capture_mgr(&world);
    SuperweaponSystemClass superweapons(&world, &capture_mgr);

    // Target center is (50, 50), radius 3 cells
    // Unit 1: Inside blast (dist 1.0 <= 3.0), HP 800 -> survives 500 dmg (remains 300 HP), Enemy House 1
    TechnoEntity heavy_tank{
        .id = 1,
        .techno_type = TechnoClassType::Vehicle,
        .type_name = "HTNK",
        .owner_house = 1,
        .original_house = 1,
        .position = {51, 50},
        .health = 800,
        .max_health = 800,
        .is_alive = true,
        .immune_to_psionics = false
    };

    // Unit 2: Inside blast (dist 2.0 <= 3.0), HP 100 -> takes 500 dmg and dies, Enemy House 1
    TechnoEntity rifleman{
        .id = 2,
        .techno_type = TechnoClassType::Infantry,
        .type_name = "E1",
        .owner_house = 1,
        .original_house = 1,
        .position = {52, 50},
        .health = 100,
        .max_health = 100,
        .is_alive = true,
        .immune_to_psionics = false
    };

    // Unit 3: Outside blast (dist 6.0 > 3.0), Enemy House 1
    TechnoEntity far_tank{
        .id = 3,
        .techno_type = TechnoClassType::Vehicle,
        .type_name = "LTNK",
        .owner_house = 1,
        .original_house = 1,
        .position = {56, 50},
        .health = 600,
        .max_health = 600,
        .is_alive = true,
        .immune_to_psionics = false
    };

    // Unit 4: Inside blast (dist 1.0 <= 3.0), HP 700, Immune to psionics!
    TechnoEntity robot_tank{
        .id = 4,
        .techno_type = TechnoClassType::Vehicle,
        .type_name = "ROBO",
        .owner_house = 1,
        .original_house = 1,
        .position = {50, 51},
        .health = 700,
        .max_health = 700,
        .is_alive = true,
        .immune_to_psionics = true
    };

    world.RegisterEntity(heavy_tank);
    world.RegisterEntity(rifleman);
    world.RegisterEntity(far_tank);
    world.RegisterEntity(robot_tank);

    // Launch Psychic Dominator by House 2 (damage=500, radius=3.0)
    PsychicDominatorResult result = superweapons.LaunchPsychicDominator(
        /*firing_house=*/2,
        /*center=*/{50, 50},
        /*radius=*/3.0f,
        /*damage=*/500,
        /*capture_immune=*/false
    );

    Check(result.units_affected == 3, "3 units inside 3-cell blast radius");
    Check(result.units_killed == 1, "1 infantry killed by 500 damage blast");
    Check(result.units_captured == 1, "1 surviving non-immune unit permanently captured");

    // Check surviving Heavy Tank
    const TechnoEntity* t1 = world.GetEntity(1);
    Check(t1 != nullptr && t1->is_alive, "Heavy tank survived");
    Check(t1->health == 300, "Heavy tank took 500 damage (800 - 500 = 300)");
    Check(t1->owner_house == 2, "Heavy tank permanently transferred to House 2");
    Check(t1->is_permanent_control == true, "Heavy tank marked as permanent mind control");
    Check(t1->controller_id == 0, "Heavy tank has no mortal tether");

    // Check Rifleman
    const TechnoEntity* e1 = world.GetEntity(2);
    Check(!e1->is_alive, "Rifleman killed by Psychic Dominator");

    // Check Far Tank
    const TechnoEntity* t3 = world.GetEntity(3);
    Check(t3->health == 600, "Far tank suffered no damage");
    Check(t3->owner_house == 1, "Far tank retained House 1 ownership");

    // Check Robot Tank (Immune)
    const TechnoEntity* t4 = world.GetEntity(4);
    Check(t4->health == 200, "Robot tank took 500 damage (700 - 500 = 200)");
    Check(t4->owner_house == 1, "Robot tank retained House 1 ownership (ImmuneToPsionics=yes)");
}

void Test_GeneticConverter_InfantryMutation() {
    std::printf("\n--- Test: Genetic Converter / Tiberium Mutator ---\n");
    WorldSimulationContext world;
    SuperweaponSystemClass superweapons(&world);

    // Blast center (20, 20), radius 6.0
    TechnoEntity soldier1{
        .id = 1,
        .techno_type = TechnoClassType::Infantry,
        .type_name = "E1",
        .owner_house = 1,
        .original_house = 1,
        .position = {21, 20},
        .health = 100,
        .max_health = 100,
        .is_alive = true
    };

    TechnoEntity soldier2{
        .id = 2,
        .techno_type = TechnoClassType::Infantry,
        .type_name = "E2",
        .owner_house = 1,
        .original_house = 1,
        .position = {22, 22},
        .health = 100,
        .max_health = 100,
        .is_alive = true
    };

    TechnoEntity tank{
        .id = 3,
        .techno_type = TechnoClassType::Vehicle,
        .type_name = "HTNK",
        .owner_house = 1,
        .original_house = 1,
        .position = {20, 21},
        .health = 800,
        .max_health = 800,
        .is_alive = true
    };

    world.RegisterEntity(soldier1);
    world.RegisterEntity(soldier2);
    world.RegisterEntity(tank);

    // Launch Genetic Converter targeting Tiberium Fiends under House 2 control
    GeneticConverterResult result = superweapons.LaunchGeneticConverter(
        /*firing_house=*/2,
        /*center=*/{20, 20},
        /*radius=*/6.0f,
        MutantConversionType::TiberiumFiend
    );

    Check(result.infantry_converted == 2, "2 infantry converted into mutants");

    const TechnoEntity* m1 = world.GetEntity(1);
    Check(m1->type_name == "FIEND", "Soldier 1 mutated into Tiberium Fiend (FIEND)");
    Check(m1->health == 250 && m1->max_health == 250, "Fiend health initialized to 250");
    Check(m1->owner_house == 2, "Fiend owned by firing House 2");

    const TechnoEntity* m2 = world.GetEntity(2);
    Check(m2->type_name == "FIEND", "Soldier 2 mutated into Tiberium Fiend (FIEND)");
    Check(m2->owner_house == 2, "Soldier 2 owned by firing House 2");

    // Tank should not be affected
    const TechnoEntity* t = world.GetEntity(3);
    Check(t->type_name == "HTNK", "Vehicle was not converted by Genetic Converter");
    Check(t->owner_house == 1, "Vehicle remains owned by House 1");

    // Test Visceroid mutation
    TechnoEntity soldier3{
        .id = 4,
        .techno_type = TechnoClassType::Infantry,
        .type_name = "E1",
        .owner_house = 1,
        .original_house = 1,
        .position = {20, 20},
        .health = 100,
        .max_health = 100,
        .is_alive = true
    };
    world.RegisterEntity(soldier3);

    GeneticConverterResult visc_res = superweapons.LaunchGeneticConverter(
        2, {20, 20}, 3.0f, MutantConversionType::Visceroid
    );
    Check(visc_res.infantry_converted >= 1, "Infantry converted to Visceroid");
    const TechnoEntity* visc = world.GetEntity(4);
    Check(visc->type_name == "VISC", "Mutated unit is Visceroid (VISC)");
    Check(visc->health == 300, "Visceroid HP is 300");
}

void Test_Chronosphere_TeleportAndObstacleValidation() {
    std::printf("\n--- Test: Chronosphere Teleportation & Obstacle Validation ---\n");
    WorldSimulationContext world;
    SuperweaponSystemClass superweapons(&world);

    // Setup map obstacles
    world.SetCellBlocked({30, 30}, true); // Blocked cliff / obstacle

    // Tank 1: Normal vehicle teleport
    TechnoEntity tank1{
        .id = 1,
        .techno_type = TechnoClassType::Vehicle,
        .type_name = "HTNK",
        .owner_house = 1,
        .position = {10, 10},
        .is_alive = true
    };

    // Tank 2: Teleport to blocked destination
    TechnoEntity tank2{
        .id = 2,
        .techno_type = TechnoClassType::Vehicle,
        .type_name = "LTNK",
        .owner_house = 1,
        .position = {11, 10},
        .is_alive = true
    };

    // Stationary unit blocking cell (40, 40)
    TechnoEntity obstacle_unit{
        .id = 3,
        .techno_type = TechnoClassType::Vehicle,
        .type_name = "APOC",
        .owner_house = 2,
        .position = {40, 40},
        .is_alive = true
    };

    // Organic Infantry: Should suffer chronal shear death
    TechnoEntity organic_soldier{
        .id = 4,
        .techno_type = TechnoClassType::Infantry,
        .type_name = "E1",
        .owner_house = 1,
        .position = {12, 10},
        .is_alive = true
    };

    world.RegisterEntity(tank1);
    world.RegisterEntity(tank2);
    world.RegisterEntity(obstacle_unit);
    world.RegisterEntity(organic_soldier);

    // Teleport Tank 1 to clear cell (25, 25)
    ChronoTeleportEntry res1 = superweapons.TeleportUnit(1, 1, {25, 25});
    Check(res1.status == TeleportStatus::Success, "Tank 1 teleports to clear cell (25, 25)");
    Check(world.GetEntity(1)->position == CellCoord{25, 25}, "Tank 1 position updated to (25, 25)");

    // Teleport Tank 2 to blocked terrain (30, 30)
    ChronoTeleportEntry res2 = superweapons.TeleportUnit(1, 2, {30, 30});
    Check(res2.status == TeleportStatus::ObstacleBlocked, "Teleport to blocked cell rejected (ObstacleBlocked)");
    Check(world.GetEntity(2)->position == CellCoord{11, 10}, "Tank 2 remained at origin");

    // Teleport Tank 2 to occupied cell (40, 40)
    ChronoTeleportEntry res3 = superweapons.TeleportUnit(1, 2, {40, 40});
    Check(res3.status == TeleportStatus::ObstacleBlocked, "Teleport to occupied cell rejected (ObstacleBlocked)");

    // Teleport organic infantry -> Chrono shear death
    ChronoTeleportEntry res4 = superweapons.TeleportUnit(1, 4, {26, 26}, /*kill_organic_infantry=*/true);
    Check(res4.status == TeleportStatus::ChronoKilledInfantry, "Organic infantry killed by Chronosphere shear");
    Check(!world.GetEntity(4)->is_alive, "Organic infantry is dead");

    // Batch Chronosphere launch test with duplicate destination protection
    TechnoEntity batch_t1{.id = 10, .techno_type = TechnoClassType::Vehicle, .position = {5, 5}, .is_alive = true};
    TechnoEntity batch_t2{.id = 11, .techno_type = TechnoClassType::Vehicle, .position = {6, 5}, .is_alive = true};
    world.RegisterEntity(batch_t1);
    world.RegisterEntity(batch_t2);

    ChronosphereResult batch_res = superweapons.LaunchChronosphere(
        1,
        {10, 11},
        {{50, 50}, {50, 50}} // Both targeting exact same cell!
    );
    Check(batch_res.units_teleported == 1, "First unit in batch teleports successfully");
    Check(batch_res.failed_teleports == 1, "Duplicate cell collision rejected second unit");
}

// ----------------------------------------------------------------------------
// Test Group 3: Cloning Vats & Reclamation Grinder
// ----------------------------------------------------------------------------

void Test_CloningVats_DuplicateInfantry() {
    std::printf("\n--- Test: Cloning Vats Duplication (Cloning=yes) ---\n");
    WorldSimulationContext world;
    CloningVatsSystemClass cloning(&world);

    // Register Cabal Cloning Vats (NACLON) for House 2 at (60, 60), exit cell (60, 61)
    TechnoEntity vat_building{
        .id = 100,
        .techno_type = TechnoClassType::Building,
        .type_name = "NACLON",
        .owner_house = 2,
        .original_house = 2,
        .position = {60, 60},
        .is_alive = true,
        .is_cloning_vat = true,
        .is_powered = true
    };
    world.RegisterEntity(vat_building);
    cloning.RegisterCloningVat(100, 2, {60, 61});

    Check(cloning.HasOperationalVat(2), "Cloning Vat operational for House 2");
    Check(!cloning.HasOperationalVat(1), "No Cloning Vat for House 1");

    // Primary Barracks trains Psionic Adept (cost 1200)
    TechnoEntity trained_adept{
        .id = 101,
        .techno_type = TechnoClassType::Infantry,
        .type_name = "PSI",
        .owner_house = 2,
        .original_house = 2,
        .position = {10, 10},
        .health = 150,
        .max_health = 150,
        .cost = 1200,
        .is_alive = true,
        .immune_to_psionics = true
    };
    world.RegisterEntity(trained_adept);

    // Signal infantry trained -> Cloning Vats duplicates it!
    auto clone_id = cloning.OnInfantryTrained(101);
    Check(clone_id.has_value(), "Clone successfully produced by Cloning Vat");

    const TechnoEntity* clone = world.GetEntity(*clone_id);
    Check(clone != nullptr, "Clone entity found in simulation world");
    Check(clone->id != 101, "Clone has distinct entity ID");
    Check(clone->type_name == "PSI", "Clone type matches original (PSI)");
    Check(clone->owner_house == 2, "Clone owned by House 2");
    Check(clone->position == CellCoord{60, 61}, "Clone spawned at Cloning Vat exit cell");
    Check(clone->health == 150, "Clone has full health");
    Check(clone->immune_to_psionics == true, "Clone inherited psionic immunity");

    // Unpowered Cloning Vat should not clone
    cloning.SetVatPower(100, false);
    Check(!cloning.HasOperationalVat(2), "Cloning Vat disabled when unpowered");
    auto unpowered_clone = cloning.OnInfantryTrained(101);
    Check(!unpowered_clone.has_value(), "No clone produced when Cloning Vat is unpowered");
}

void Test_ReclamationGrinder_RefundCredits() {
    std::printf("\n--- Test: Reclamation Grinder (Grinding=yes) ---\n");
    WorldSimulationContext world;
    CaptureManagerSystemClass capture_mgr(&world);
    ReclamationGrinderSystemClass grinder(&world, &capture_mgr);

    // Initial credits for House 2 = 1000
    world.SetCredits(2, 1000);

    // Register Reclamation Grinder (NAGRND) at (70, 70) for House 2
    TechnoEntity grinder_bldg{
        .id = 200,
        .techno_type = TechnoClassType::Building,
        .type_name = "NAGRND",
        .owner_house = 2,
        .original_house = 2,
        .position = {70, 70},
        .is_alive = true,
        .is_grinder = true,
        .is_powered = true
    };
    world.RegisterEntity(grinder_bldg);
    grinder.RegisterGrinder(200, 2, {70, 70}, /*refund_rate=*/1.0f);

    // Tank (cost 800) enters grinder
    TechnoEntity tank{
        .id = 201,
        .techno_type = TechnoClassType::Vehicle,
        .type_name = "HTNK",
        .owner_house = 2,
        .position = {70, 70},
        .cost = 800,
        .is_alive = true
    };
    world.RegisterEntity(tank);

    GrindResult res1 = grinder.GrindEntity(200, 201);
    Check(res1.success, "Tank ground successfully");
    Check(res1.credits_refunded == 800, "Refunded 800 credits (100% of cost)");
    Check(world.GetCredits(2) == 1800, "House 2 credits updated from 1000 to 1800");
    Check(!world.GetEntity(201)->is_alive, "Ground tank absorbed and destroyed");

    // Grinding Infantry (cost 200)
    TechnoEntity infantry{
        .id = 202,
        .techno_type = TechnoClassType::Infantry,
        .type_name = "E1",
        .owner_house = 2,
        .position = {70, 71}, // Distance 1.0 <= 2.0
        .cost = 200,
        .is_alive = true
    };
    world.RegisterEntity(infantry);

    GrindResult res2 = grinder.GrindEntity(200, 202);
    Check(res2.success, "Infantry ground successfully");
    Check(res2.credits_refunded == 200, "Refunded 200 credits");
    Check(world.GetCredits(2) == 2000, "House 2 credits updated to 2000");

    // Rejection: Building cannot be ground
    TechnoEntity factory{
        .id = 203,
        .techno_type = TechnoClassType::Building,
        .type_name = "NAWEAP",
        .owner_house = 2,
        .position = {70, 70},
        .is_alive = true
    };
    world.RegisterEntity(factory);
    GrindResult res3 = grinder.GrindEntity(200, 203);
    Check(!res3.success, "Building cannot be ground into Reclamation Grinder");
}

void Test_MindControlledEnemyGrinding() {
    std::printf("\n--- Test: Grinding Mind-Controlled Enemy Unit (Tactical Synergy) ---\n");
    WorldSimulationContext world;
    CaptureManagerSystemClass capture_mgr(&world);
    ReclamationGrinderSystemClass grinder(&world, &capture_mgr);

    world.SetCredits(2, 500);

    // House 2 Grinder at (80, 80)
    grinder.RegisterGrinder(300, 2, {80, 80}, 1.0f);

    // House 2 Adept
    TechnoEntity adept{
        .id = 301,
        .techno_type = TechnoClassType::Infantry,
        .type_name = "PSI",
        .owner_house = 2,
        .original_house = 2,
        .position = {75, 80},
        .is_alive = true
    };

    // House 1 Mammoth Tank (cost 1500)
    TechnoEntity mammoth{
        .id = 302,
        .techno_type = TechnoClassType::Vehicle,
        .type_name = "MMTH",
        .owner_house = 1,
        .original_house = 1,
        .position = {78, 80},
        .cost = 1500,
        .is_alive = true
    };

    world.RegisterEntity(adept);
    world.RegisterEntity(mammoth);

    // Adept mind-controls Mammoth Tank
    capture_mgr.AttemptCapture(301, 302, 12.0f, 1);
    Check(capture_mgr.IsVictimControlled(302), "Mammoth Tank mind controlled by House 2 Adept");
    Check(capture_mgr.GetControlledVictims(301).size() == 1, "Adept has 1 tethered victim");

    // Mind-controlled Mammoth marches to House 2 Grinder
    world.GetEntity(302)->position = {80, 80};

    // Grind the mind-controlled enemy unit!
    GrindResult res = grinder.GrindEntity(300, 302);
    Check(res.success, "Mind-controlled enemy Mammoth ground into credits");
    Check(res.credits_refunded == 1500, "House 2 granted 1500 credits bounty");
    Check(world.GetCredits(2) == 2000, "House 2 credits updated (500 + 1500 = 2000)");

    // Very important: Adept's tether must be cleanly released upon grinding the victim!
    Check(!capture_mgr.IsVictimControlled(302), "Mammoth Tank removed from mind control");
    Check(capture_mgr.GetControlledVictims(301).empty(), "Adept capture slot immediately freed for next victim!");
}

// ----------------------------------------------------------------------------
// Test Group 4: Unified Subsystems Manager End-to-End
// ----------------------------------------------------------------------------

void Test_UnifiedManager_EndToEnd() {
    std::printf("\n--- Test: PsionicsSuperweaponsManager End-to-End Integration ---\n");
    PsionicsSuperweaponsManager mgr(128, 128);

    // 1. Setup base structures for House 2
    mgr.World().SetCredits(2, 0);

    TechnoEntity vat{.id = 1, .techno_type = TechnoClassType::Building, .owner_house = 2, .position = {10, 10}, .is_alive = true, .is_powered = true};
    TechnoEntity grinder{.id = 2, .techno_type = TechnoClassType::Building, .owner_house = 2, .position = {15, 15}, .is_alive = true, .is_powered = true};

    mgr.World().RegisterEntity(vat);
    mgr.World().RegisterEntity(grinder);

    mgr.CloningVats().RegisterCloningVat(1, 2, {10, 11});
    mgr.Grinder().RegisterGrinder(2, 2, {15, 15}, 1.0f);

    // 2. Train infantry -> Duplication through Cloning Vat
    TechnoEntity adept{.id = 10, .techno_type = TechnoClassType::Infantry, .type_name = "PSI", .owner_house = 2, .position = {5, 5}, .cost = 1000, .is_alive = true};
    mgr.World().RegisterEntity(adept);

    auto clone_id = mgr.CloningVats().OnInfantryTrained(10);
    Check(clone_id.has_value(), "Unified manager handles cloning trigger");

    // 3. Enemy column approaches
    TechnoEntity enemy1{.id = 20, .techno_type = TechnoClassType::Vehicle, .owner_house = 1, .position = {8, 5}, .cost = 700, .is_alive = true};
    TechnoEntity enemy2{.id = 21, .techno_type = TechnoClassType::Infantry, .owner_house = 1, .position = {40, 40}, .health = 100, .is_alive = true};
    mgr.World().RegisterEntity(enemy1);
    mgr.World().RegisterEntity(enemy2);

    // Adept mind-controls enemy1
    CaptureResult cap_res = mgr.CaptureManager().AttemptCapture(10, 20, 12.0f, 1);
    Check(cap_res == CaptureResult::Success, "Adept captures enemy1");

    // Enemy1 moves into grinder
    mgr.World().GetEntity(20)->position = {15, 15};
    GrindResult grind_res = mgr.Grinder().GrindEntity(2, 20);
    Check(grind_res.success, "Mind-controlled unit ground in unified world");
    Check(mgr.World().GetCredits(2) == 700, "House 2 earned 700 credits");
    Check(mgr.CaptureManager().GetControlledVictims(10).empty(), "Adept slot freed");

    // 4. Psychic Dominator strike on cell (40, 40)
    PsychicDominatorResult dom_res = mgr.Superweapons().LaunchPsychicDominator(2, {40, 40}, 3.0f, 500);
    Check(dom_res.units_killed == 1, "Enemy2 killed by Psychic Dominator strike");

    // 5. Update tick
    mgr.Update();
    Check(true, "Unified manager Update tick completed without error");
}

} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);

    std::printf("============================================================\n");
    std::printf("OpenTS Modernization: Psionics, Superweapons & Cloning/Grinding\n");
    std::printf("============================================================\n");

    // Group 1: Mind Control
    Test_PsionicAdept_SingleCapture();
    Test_PsionicAdept_FIFOCapture();
    Test_PsionicAdept_MultiCountFIFOCapture();
    Test_PsionicAdept_MaxRangeTetherBreak();
    Test_PsionicImmunityCheck();
    Test_ControllerDeathRestoresOwnership();
    Test_VictimDeathCleansUpTether();

    // Group 2: Superweapons
    Test_PsychicDominator_DamageAndPermanentCapture();
    Test_GeneticConverter_InfantryMutation();
    Test_Chronosphere_TeleportAndObstacleValidation();

    // Group 3: Cloning Vats & Reclamation Grinder
    Test_CloningVats_DuplicateInfantry();
    Test_ReclamationGrinder_RefundCredits();
    Test_MindControlledEnemyGrinding();

    // Group 4: Unified Manager End-to-End
    Test_UnifiedManager_EndToEnd();

    std::printf("\n============================================================\n");
    std::printf("Results: %d passed, %d failed\n", g_Passes, g_Failures);
    std::printf("============================================================\n");

    if (g_Failures > 0) {
        std::fprintf(stderr, "TEST SUITE FAILED with %d failure(s)!\n", g_Failures);
        return 1;
    }

    std::printf("ALL MODERNIZATION TESTS PASSED SUCCESSFULLY!\n");
    return 0;
}
