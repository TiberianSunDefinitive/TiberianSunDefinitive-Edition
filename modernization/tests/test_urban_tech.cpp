// ============================================================================
// OpenTS Modernization - Urban Combat Garrison & Tech Buildings Test Suite
// File: test_urban_tech.cpp
// ============================================================================

#include "opents/subsystems/urban_garrison_tech.hpp"

#include <cstdio>
#include <cstdlib>
#include <vector>
#include <string>
#include <cmath>
#include <algorithm>

using namespace opents::subsystems;

namespace {

int g_Passes = 0;
int g_Failures = 0;

void Check(bool cond, const char* msg) {
    if (cond) {
        ++g_Passes;
        std::printf("  [PASS] %s\n", msg);
    } else {
        ++g_Failures;
        std::fprintf(stderr, "  [FAIL] %s\n", msg);
    }
}

// ----------------------------------------------------------------------------
// 1. Urban Garrison: Registration and Tracking
// ----------------------------------------------------------------------------
void TestUrbanGarrisonRegistration() {
    std::printf("\n--- Test: Urban Garrison Structure Registration ---\n");
    UrbanGarrisonSystemClass sys;

    // Register Civilian Tenement CA0001
    CivilianStructure ten = UrbanGarrisonSystemClass::CreateTenement(101, {10, 20});
    const uint32_t id1 = sys.RegisterCivilianStructure(ten);
    Check(id1 == 101, "Registered Tenement has ID 101");

    CivilianStructure* p_ten = sys.GetStructure(id1);
    Check(p_ten != nullptr, "Tenement structure lookup succeeded");
    Check(p_ten->can_be_occupied == true, "Tenement has CanBeOccupied=yes");
    Check(p_ten->max_occupants == 10, "Tenement MaxNumberOccupants is 10");
    Check(p_ten->max_health == 800, "Tenement max health is 800");
    Check(p_ten->current_health == 800, "Tenement current health is 800");
    Check(p_ten->pass_through_rate == 0.15f, "Tenement UC.PassThrough is 15%");
    Check(p_ten->GetCondition() == BuildingCondition::Green, "Tenement initial condition is Green");

    // Register Civilian Office CA0002
    CivilianStructure off = UrbanGarrisonSystemClass::CreateOffice(102, {15, 25});
    const uint32_t id2 = sys.RegisterCivilianStructure(off);
    Check(id2 == 102, "Registered Office has ID 102");
    Check(sys.GetStructureCount() == 2, "Structure count is 2");

    CivilianStructure* p_off = sys.GetStructure(id2);
    Check(p_off != nullptr && p_off->max_occupants == 8, "Office MaxNumberOccupants is 8");

    // Unregister
    const bool unregistered = sys.UnregisterCivilianStructure(id2);
    Check(unregistered == true, "Unregistered Office successfully");
    Check(sys.GetStructure(id2) == nullptr, "Unregistered Office no longer found");
    Check(sys.GetStructureCount() == 1, "Remaining structure count is 1");
}

// ----------------------------------------------------------------------------
// 2. Urban Garrison: Entry & Capacity Logic (Occupier=yes)
// ----------------------------------------------------------------------------
void TestInfantryGarrisonEntryAndCapacity() {
    std::printf("\n--- Test: Infantry Garrison Entry & Capacity ---\n");
    UrbanGarrisonSystemClass sys;

    const uint32_t bld_id = sys.RegisterCivilianStructure(UrbanGarrisonSystemClass::CreateTenement(1, {5, 5}));

    // Unit without Occupier=yes cannot enter
    GarrisonOccupant civilian_non_occupier{};
    civilian_non_occupier.unit_id = 10;
    civilian_non_occupier.type_id = "CIV1";
    civilian_non_occupier.house_id = 0;
    civilian_non_occupier.is_occupier = false;

    GarrisonResult res_non_occ = sys.TryEnterGarrison(bld_id, civilian_non_occupier);
    Check(res_non_occ == GarrisonResult::UnitNotOccupier, "Non-occupier rejected with UnitNotOccupier");

    // Unit with Occupier=yes can enter
    GarrisonOccupant e1{};
    e1.unit_id = 100;
    e1.type_id = "E1";
    e1.house_id = 0;
    e1.is_occupier = true;
    e1.current_health = 100;
    e1.max_health = 100;

    GarrisonResult res_e1 = sys.TryEnterGarrison(bld_id, e1);
    Check(res_e1 == GarrisonResult::Success, "Occupier E1 successfully entered garrison");

    CivilianStructure* bld = sys.GetStructure(bld_id);
    Check(bld->IsGarrisoned() == true, "Structure is now garrisoned");
    Check(bld->GetOccupantCount() == 1, "Structure has 1 occupant");
    Check(bld->garrison_house_id == 0, "Structure garrison house set to House 0");

    // Fill garrison to capacity (MaxNumberOccupants = 10)
    for (uint32_t i = 1; i < 10; ++i) {
        GarrisonOccupant unit{};
        unit.unit_id = 100 + i;
        unit.type_id = "E1";
        unit.house_id = 0;
        unit.is_occupier = true;
        GarrisonResult r = sys.TryEnterGarrison(bld_id, unit);
        Check(r == GarrisonResult::Success, "Garrison occupant added");
    }

    Check(bld->GetOccupantCount() == 10, "Structure has 10 occupants");
    Check(bld->IsFull() == true, "Structure is full");

    // 11th unit rejected with AlreadyFull
    GarrisonOccupant e1_overflow{};
    e1_overflow.unit_id = 111;
    e1_overflow.type_id = "E1";
    e1_overflow.house_id = 0;
    e1_overflow.is_occupier = true;
    GarrisonResult res_overflow = sys.TryEnterGarrison(bld_id, e1_overflow);
    Check(res_overflow == GarrisonResult::AlreadyFull, "11th occupant rejected with AlreadyFull");

    // Hostile unit (without Assaulter) cannot enter friendly garrison
    GarrisonOccupant enemy_e1{};
    enemy_e1.unit_id = 200;
    enemy_e1.type_id = "E1";
    enemy_e1.house_id = 1; // Enemy house
    enemy_e1.is_occupier = true;
    enemy_e1.is_assaulter = false;

    // Create a new structure with space for enemy test
    const uint32_t bld_id2 = sys.RegisterCivilianStructure(UrbanGarrisonSystemClass::CreateOffice(2, {10, 10}));
    sys.TryEnterGarrison(bld_id2, e1); // House 0 occupies it

    GarrisonResult res_hostile = sys.TryEnterGarrison(bld_id2, enemy_e1);
    Check(res_hostile == GarrisonResult::HostileOccupied, "Hostile non-assaulter rejected with HostileOccupied");
}

// ----------------------------------------------------------------------------
// 3. Urban Garrison: Weapon Selection, 5-Cell Range & +20% Firepower Bonus
// ----------------------------------------------------------------------------
void TestOccupantWeaponSelectionAndBonus() {
    std::printf("\n--- Test: Occupant Weapons, 5-Cell Range & Firepower Bonus ---\n");
    UrbanGarrisonSystemClass sys;

    const uint32_t bld_id = sys.RegisterCivilianStructure(UrbanGarrisonSystemClass::CreateTenement(1, {10, 10}));

    // Standard E1 occupant
    GarrisonOccupant reg_e1{};
    reg_e1.unit_id = 1;
    reg_e1.type_id = "E1";
    reg_e1.house_id = 0;
    reg_e1.is_occupier = true;
    reg_e1.is_elite = false;
    reg_e1.base_damage = 20;
    reg_e1.occupy_weapon = "UCM1Carbine";
    reg_e1.elite_occupy_weapon = "UCM1CarbineE";

    // Elite E1 occupant
    GarrisonOccupant elite_e1{};
    elite_e1.unit_id = 2;
    elite_e1.type_id = "E1";
    elite_e1.house_id = 0;
    elite_e1.is_occupier = true;
    elite_e1.is_elite = true;
    elite_e1.base_damage = 30;
    elite_e1.occupy_weapon = "UCM1Carbine";
    elite_e1.elite_occupy_weapon = "UCM1CarbineE";

    Check(reg_e1.GetActiveWeapon() == "UCM1Carbine", "Regular occupant selects OccupyWeapon (UCM1Carbine)");
    Check(elite_e1.GetActiveWeapon() == "UCM1CarbineE", "Elite occupant selects EliteOccupyWeapon (UCM1CarbineE)");

    // Check +20% damage bonus
    // 20 * 1.20 = 24
    Check(reg_e1.GetGarrisonDamage() == 24, "Regular occupant base 20 gets +20% bonus -> 24");
    // 30 * 1.20 = 36
    Check(elite_e1.GetGarrisonDamage() == 36, "Elite occupant base 30 gets +20% bonus -> 36");

    sys.TryEnterGarrison(bld_id, reg_e1);
    sys.TryEnterGarrison(bld_id, elite_e1);

    // Test 5-cell range constraint
    // Building at (10, 10)
    // Target at (13, 14) -> dx = 3, dy = 4 -> dist = sqrt(9 + 16) = 5.0 cells (in range)
    Check(sys.CanTarget(bld_id, {13, 14}) == true, "Target at distance 5.0 cells is within range");

    // Target at (10, 15) -> dist = 5.0 cells (in range)
    Check(sys.CanTarget(bld_id, {10, 15}) == true, "Target at distance 5.0 cells on axis is within range");

    // Target at (15, 15) -> dx = 5, dy = 5 -> dist = sqrt(50) = 7.07 cells (out of range)
    Check(sys.CanTarget(bld_id, {15, 15}) == false, "Target at distance 7.07 cells is out of range");

    // Firing in range
    GarrisonVolley volley = sys.FireGarrison(bld_id, {13, 14});
    Check(volley.shooter_count == 2, "Volley fired by 2 shooters");
    Check(volley.weapons_fired.size() == 2, "2 weapons recorded");
    Check(volley.weapons_fired[0] == "UCM1Carbine", "First shooter fired UCM1Carbine");
    Check(volley.weapons_fired[1] == "UCM1CarbineE", "Second shooter fired UCM1CarbineE");
    Check(volley.total_damage == (24 + 36), "Total volley damage is 60 (24 + 36 with +20% bonus)");

    // Firing out of range
    GarrisonVolley volley_out = sys.FireGarrison(bld_id, {15, 15});
    Check(volley_out.shooter_count == 0, "Out-of-range fire produces 0 shooters");
    Check(volley_out.total_damage == 0, "Out-of-range fire produces 0 damage");
}

// ----------------------------------------------------------------------------
// 4. Urban Garrison: Assaulter=yes Breaching Logic
// ----------------------------------------------------------------------------
void TestAssaulterBreachLogic() {
    std::printf("\n--- Test: Assaulter Breaching Logic ---\n");
    UrbanGarrisonSystemClass sys;

    const uint32_t bld_id = sys.RegisterCivilianStructure(UrbanGarrisonSystemClass::CreateTenement(1, {0, 0}));

    // Enemy House 1 occupies the building with 4 units
    for (uint32_t i = 1; i <= 4; ++i) {
        GarrisonOccupant enemy{};
        enemy.unit_id = 500 + i;
        enemy.type_id = "E1";
        enemy.house_id = 1;
        enemy.is_occupier = true;
        sys.TryEnterGarrison(bld_id, enemy);
    }

    CivilianStructure* bld = sys.GetStructure(bld_id);
    Check(bld->garrison_house_id == 1, "Building held by Enemy House 1");
    Check(bld->GetOccupantCount() == 4, "Building has 4 enemy occupants");

    // Friendly House 0 unit with Assaulter=yes (e.g. E2 Disc Thrower / Urban Assaulter) breaches
    GarrisonOccupant assaulter{};
    assaulter.unit_id = 10;
    assaulter.type_id = "E2";
    assaulter.house_id = 0;
    assaulter.is_occupier = true;
    assaulter.is_assaulter = true; // Assaulter=yes!
    assaulter.occupy_weapon = "UCDiscLauncher";

    std::vector<GarrisonOccupant> cleared;
    GarrisonResult res = sys.TryEnterGarrison(bld_id, assaulter, &cleared);

    Check(res == GarrisonResult::BreachedAndCleared, "Assaulter entry returns BreachedAndCleared");
    Check(cleared.size() == 4, "All 4 enemy occupants cleared from garrison");
    Check(bld->garrison_house_id == 0, "Building garrison house switched to friendly House 0");
    Check(bld->GetOccupantCount() == 1, "Building now occupied by the friendly assaulter");
    Check(bld->occupants[0].unit_id == 10, "Occupant is the breaching assaulter");

    // Test Assaulter with Occupier=no (e.g. Ghost Stalker with Assaulter=yes, Occupier=no)
    // Enemy House 1 recaptures with 2 units
    const uint32_t bld_id2 = sys.RegisterCivilianStructure(UrbanGarrisonSystemClass::CreateOffice(2, {5, 5}));
    for (uint32_t i = 1; i <= 2; ++i) {
        GarrisonOccupant enemy{};
        enemy.unit_id = 600 + i;
        enemy.house_id = 1;
        enemy.is_occupier = true;
        sys.TryEnterGarrison(bld_id2, enemy);
    }

    GarrisonOccupant ghost{};
    ghost.unit_id = 99;
    ghost.type_id = "GHOST";
    ghost.house_id = 0;
    ghost.is_occupier = false;
    ghost.is_assaulter = true;

    std::vector<GarrisonOccupant> cleared2;
    GarrisonResult res_ghost = sys.TryEnterGarrison(bld_id2, ghost, &cleared2);
    CivilianStructure* bld2 = sys.GetStructure(bld_id2);

    Check(res_ghost == GarrisonResult::BreachedAndCleared, "Non-occupier assaulter returns BreachedAndCleared");
    Check(cleared2.size() == 2, "2 enemy occupants cleared by Ghost");
    Check(bld2->GetOccupantCount() == 0, "Building left empty after breach");
    Check(bld2->garrison_house_id == -1, "Building reset to neutral (-1)");
}

// ----------------------------------------------------------------------------
// 5. Urban Garrison: UC.PassThrough (15%) Damage Distribution
// ----------------------------------------------------------------------------
void TestPassThroughDamage() {
    std::printf("\n--- Test: UC.PassThrough Projectile Damage Distribution ---\n");
    UrbanGarrisonSystemClass sys;

    const uint32_t bld_id = sys.RegisterCivilianStructure(UrbanGarrisonSystemClass::CreateTenement(1, {0, 0}));

    // Add 3 occupants with 100 HP each
    for (uint32_t i = 1; i <= 3; ++i) {
        GarrisonOccupant occ{};
        occ.unit_id = i;
        occ.house_id = 0;
        occ.is_occupier = true;
        occ.current_health = 100;
        occ.max_health = 100;
        sys.TryEnterGarrison(bld_id, occ);
    }

    CivilianStructure* bld = sys.GetStructure(bld_id);
    Check(bld->current_health == 800, "Initial structure health is 800");

    // Apply 100 damage with subject_to_trenches = true
    // Pass-through rate = 15% -> 15 damage
    // 3 occupants -> 15 / 3 = 5 damage per occupant
    GarrisonDamageReport rep = sys.ApplyDamageToStructure(bld_id, 100, true);

    Check(rep.structure_damage_taken == 100, "Structure took 100 damage");
    Check(bld->current_health == 700, "Structure health reduced to 700");
    Check(rep.pass_through_damage_total == 15, "Pass-through total is 15 (15% of 100)");
    Check(bld->GetOccupantCount() == 3, "All 3 occupants survived");
    Check(bld->occupants[0].current_health == 95, "Occupant 1 took 5 pass-through damage (95 HP)");
    Check(bld->occupants[1].current_health == 95, "Occupant 2 took 5 pass-through damage (95 HP)");
    Check(bld->occupants[2].current_health == 95, "Occupant 3 took 5 pass-through damage (95 HP)");

    // Test SubjectToTrenches=no (e.g. FlameSeeker / ChemStream / SonicWave direct bypass)
    // 100% bypass damage applied directly to occupants
    GarrisonDamageReport rep_bypass = sys.ApplyDamageToStructure(bld_id, 50, false);
    Check(rep_bypass.pass_through_damage_total == 50, "Direct bypass damage total is 50");
    Check(bld->occupants[0].current_health == 45, "Occupant 1 took 50 bypass damage (45 HP)");

    // Test lethal occupant damage kills individual occupant
    // Occupant 1 has 45 HP. We apply a direct bypass damage of 50.
    GarrisonDamageReport rep_lethal = sys.ApplyDamageToStructure(bld_id, 50, false);
    Check(rep_lethal.killed_occupant_ids.size() == 3, "Lethal direct damage killed all occupants with <= 45 HP");
    Check(bld->GetOccupantCount() == 0, "No occupants remain in building");
    Check(bld->garrison_house_id == -1, "Garrison house reset to -1");
}

// ----------------------------------------------------------------------------
// 6. Urban Garrison: Automated Evacuation on ConditionRed (<=25%) and Collapse
// ----------------------------------------------------------------------------
void TestAutomatedEvacuationConditionRedAndCollapse() {
    std::printf("\n--- Test: Automated Evacuation (ConditionRed & Collapse) ---\n");
    UrbanGarrisonSystemClass sys;

    // Tenement with 800 max health. ConditionRed threshold is <= 25% (200 HP).
    const uint32_t bld_id = sys.RegisterCivilianStructure(UrbanGarrisonSystemClass::CreateTenement(1, {0, 0}));

    for (uint32_t i = 1; i <= 2; ++i) {
        GarrisonOccupant occ{};
        occ.unit_id = 10 + i;
        occ.house_id = 0;
        occ.is_occupier = true;
        occ.current_health = 100;
        sys.TryEnterGarrison(bld_id, occ);
    }

    CivilianStructure* bld = sys.GetStructure(bld_id);
    Check(bld->GetCondition() == BuildingCondition::Green, "Initial condition is Green (>50%)");

    // Inflict 400 damage -> Health 400 (50%) -> Yellow
    sys.ApplyDamageToStructure(bld_id, 400, true);
    Check(bld->GetCondition() == BuildingCondition::Yellow, "Condition at 50% is Yellow");
    Check(bld->GetOccupantCount() == 2, "Occupants still in building in ConditionYellow");

    // Inflict 210 more damage -> Health 190 (23.75% <= 25%) -> Triggers ConditionRed evacuation!
    GarrisonDamageReport rep = sys.ApplyDamageToStructure(bld_id, 210, true);
    Check(rep.condition_red_triggered == true, "ConditionRed evacuation triggered");
    Check(rep.evacuated_occupants.size() == 2, "2 occupants automatically evacuated");
    Check(bld->GetCondition() == BuildingCondition::Red, "Building condition is Red");
    Check(bld->GetOccupantCount() == 0, "Building has 0 occupants after ConditionRed evacuation");
    Check(bld->garrison_house_id == -1, "Building garrison house reset to neutral");

    // Further entry into building at ConditionRed is rejected
    GarrisonOccupant fresh_unit{};
    fresh_unit.unit_id = 99;
    fresh_unit.is_occupier = true;
    GarrisonResult res_enter = sys.TryEnterGarrison(bld_id, fresh_unit);
    Check(res_enter == GarrisonResult::ConditionRed, "Cannot garrison building in ConditionRed");

    // Test structural collapse (<= 0 health)
    const uint32_t bld_id2 = sys.RegisterCivilianStructure(UrbanGarrisonSystemClass::CreateOffice(2, {5, 5}));
    GarrisonOccupant occ{};
    occ.unit_id = 55;
    occ.is_occupier = true;
    sys.TryEnterGarrison(bld_id2, occ);

    GarrisonDamageReport rep_collapse = sys.ApplyDamageToStructure(bld_id2, 1000, true);
    CivilianStructure* bld2 = sys.GetStructure(bld_id2);

    Check(rep_collapse.building_collapsed == true, "Building collapse flag set");
    Check(bld2->GetCondition() == BuildingCondition::Collapsed, "Building condition is Collapsed");
    Check(bld2->current_health == 0, "Building health is 0");
    Check(bld2->GetOccupantCount() == 0, "Collapsed building is empty");

    GarrisonResult res_collapse_enter = sys.TryEnterGarrison(bld_id2, fresh_unit);
    Check(res_collapse_enter == GarrisonResult::Destroyed, "Cannot enter destroyed building");
}

// ----------------------------------------------------------------------------
// 7. Tech Buildings: Tech Oil Derrick (Startup Cash & Recurring Credits)
// ----------------------------------------------------------------------------
void TestTechOilDerrick() {
    std::printf("\n--- Test: Tech Oil Derrick ---\n");
    TechBuildingSystemClass sys;

    const uint32_t derrick_id = sys.RegisterTechBuilding(TechBuildingSystemClass::CreateOilDerrick(1, {10, 10}));
    const int32_t house_gdi = 0;

    Check(sys.GetHouseCredits(house_gdi) == 0, "Initial GDI credits are 0");

    // Non-engineer cannot capture NeedsEngineer building
    const bool cap_non_eng = sys.CaptureBuilding(derrick_id, house_gdi, false);
    Check(cap_non_eng == false, "Non-engineer capture rejected");
    Check(sys.GetTechBuilding(derrick_id)->owner_house_id == -1, "Derrick remains neutral");

    // Engineer captures Derrick from neutral -> ProduceCashStartup (1000 credits) awarded!
    const bool cap_eng = sys.CaptureBuilding(derrick_id, house_gdi, true);
    Check(cap_eng == true, "Engineer successfully captured Oil Derrick");
    Check(sys.GetTechBuilding(derrick_id)->owner_house_id == house_gdi, "Derrick owned by GDI");
    Check(sys.GetHouseCredits(house_gdi) == 1000, "ProduceCashStartup (1000 credits) instantly awarded");

    // Advance simulation frames
    // Frame 1 to 29: no recurring income yet (delay is 30 frames)
    sys.Update(10);
    Check(sys.GetHouseCredits(house_gdi) == 1000, "Frame 10: No recurring cash yet");

    // Frame 30: 1st interval elapsed -> +20 credits
    sys.Update(30);
    Check(sys.GetHouseCredits(house_gdi) == 1020, "Frame 30: +20 recurring credits -> 1020");

    // Frame 60: 2nd interval elapsed -> +20 credits
    sys.Update(60);
    Check(sys.GetHouseCredits(house_gdi) == 1040, "Frame 60: +20 recurring credits -> 1040");

    // Multi-frame leap: Advance to Frame 120 (2 more intervals) -> +40 credits
    sys.Update(120);
    Check(sys.GetHouseCredits(house_gdi) == 1080, "Frame 120: +40 recurring credits -> 1080");
}

// ----------------------------------------------------------------------------
// 8. Tech Buildings: Tech Hospital (InfantryGainSelfHeal: 20 HP / 75 frames)
// ----------------------------------------------------------------------------
void TestTechHospitalSelfHeal() {
    std::printf("\n--- Test: Tech Hospital (InfantryGainSelfHeal) ---\n");
    TechBuildingSystemClass sys;

    const int32_t house_gdi = 0;
    const int32_t house_nod = 1;

    // Register tracked infantry and vehicles
    TrackedUnit inf1{1, "E1", house_gdi, false, 40, 100};   // Injured GDI infantry (40/100)
    TrackedUnit inf2{2, "E2", house_gdi, false, 90, 100};   // Slightly injured GDI infantry (90/100)
    TrackedUnit veh1{3, "WMMT", house_gdi, true, 200, 400}; // Injured GDI vehicle (200/400)
    TrackedUnit inf_nod{4, "E1", house_nod, false, 50, 100}; // Injured Nod infantry (50/100)

    sys.RegisterUnit(inf1);
    sys.RegisterUnit(inf2);
    sys.RegisterUnit(veh1);
    sys.RegisterUnit(inf_nod);

    const uint32_t hosp_id = sys.RegisterTechBuilding(TechBuildingSystemClass::CreateHospital(1, {5, 5}));
    sys.CaptureBuilding(hosp_id, house_gdi, true);

    // Frame 10: No heal yet
    sys.Update(10);
    Check(sys.GetUnit(1)->current_health == 40, "Frame 10: Inf1 health unchanged at 40");

    // Frame 75: 1st heal tick (+20 HP to owned infantry)
    sys.Update(75);
    Check(sys.GetUnit(1)->current_health == 60, "Frame 75: Inf1 healed +20 HP -> 60 HP");
    Check(sys.GetUnit(2)->current_health == 100, "Frame 75: Inf2 healed +10 HP (capped at max 100 HP)");
    Check(sys.GetUnit(3)->current_health == 200, "Frame 75: GDI vehicle NOT healed by Hospital (still 200 HP)");
    Check(sys.GetUnit(4)->current_health == 50, "Frame 75: Enemy Nod infantry NOT healed (still 50 HP)");

    // Frame 150: 2nd heal tick (+20 HP)
    sys.Update(150);
    Check(sys.GetUnit(1)->current_health == 80, "Frame 150: Inf1 healed +20 HP -> 80 HP");
    Check(sys.GetUnit(2)->current_health == 100, "Frame 150: Inf2 remains at max 100 HP");
}

// ----------------------------------------------------------------------------
// 9. Tech Buildings: Tech Machine Shop (UnitsGainSelfHeal: 5 HP / 75 frames)
// ----------------------------------------------------------------------------
void TestTechMachineShopSelfHeal() {
    std::printf("\n--- Test: Tech Machine Shop (UnitsGainSelfHeal) ---\n");
    TechBuildingSystemClass sys;

    const int32_t house_gdi = 0;

    TrackedUnit tank1{10, "FV", house_gdi, true, 200, 260};   // Injured vehicle (200/260)
    TrackedUnit tank2{11, "SONIC", house_gdi, true, 298, 300}; // Slightly injured vehicle (298/300)
    TrackedUnit inf1{12, "E1", house_gdi, false, 50, 100};     // Injured infantry (50/100)

    sys.RegisterUnit(tank1);
    sys.RegisterUnit(tank2);
    sys.RegisterUnit(inf1);

    const uint32_t shop_id = sys.RegisterTechBuilding(TechBuildingSystemClass::CreateMachineShop(1, {12, 12}));
    sys.CaptureBuilding(shop_id, house_gdi, true);

    // Frame 75: 1st vehicle heal tick (+5 HP to owned vehicles)
    sys.Update(75);
    Check(sys.GetUnit(10)->current_health == 205, "Frame 75: Tank1 healed +5 HP -> 205 HP");
    Check(sys.GetUnit(11)->current_health == 300, "Frame 75: Tank2 healed +2 HP (capped at max 300 HP)");
    Check(sys.GetUnit(12)->current_health == 50, "Frame 75: Infantry NOT healed by Machine Shop (remains 50 HP)");

    // Frame 150: 2nd vehicle heal tick (+5 HP)
    sys.Update(150);
    Check(sys.GetUnit(10)->current_health == 210, "Frame 150: Tank1 healed +5 HP -> 210 HP");
}

// ----------------------------------------------------------------------------
// 10. Tech Buildings: Tech Airport (Paratroopers Support Power)
// ----------------------------------------------------------------------------
void TestTechAirportParatroopers() {
    std::printf("\n--- Test: Tech Airport Paratrooper Support Power ---\n");
    TechBuildingSystemClass sys;

    const int32_t house_gdi = 0;
    const uint32_t airport_id = sys.RegisterTechBuilding(TechBuildingSystemClass::CreateAirport(1, {20, 20}));

    Check(sys.HasParaDropSupportPower(house_gdi) == false, "GDI does not have paradrop before capture");

    sys.CaptureBuilding(airport_id, house_gdi, true);
    Check(sys.HasParaDropSupportPower(house_gdi) == true, "GDI has paradrop support power after capture");
    Check(sys.IsParaDropReady(airport_id, 0) == true, "Paradrop is ready on capture");

    // Launch Paradrop at target cell (40, 50)
    ParaDropResult drop = sys.LaunchParaDrop(airport_id, {40, 50}, 0);
    Check(drop.success == true, "LaunchParaDrop succeeded");
    Check(drop.house_id == house_gdi, "Drop belongs to GDI");
    Check(drop.drop_coords.x == 40 && drop.drop_coords.y == 50, "Drop coordinates are (40, 50)");
    Check(drop.squad_units.size() == 3, "Squad size is 3 (AmerParaDropInf)");
    Check(drop.squad_units[0] == "E1", "Squad unit 0 is E1");
    Check(drop.squad_units[1] == "E2", "Squad unit 1 is E2");
    Check(drop.squad_units[2] == "MEDIC", "Squad unit 2 is MEDIC");

    // Power is on cooldown immediately after launch
    Check(sys.IsParaDropReady(airport_id, 0) == false, "Power is not ready immediately after use");

    // Frame 100 (< 300 cooldown frames): still not ready
    sys.Update(100);
    Check(sys.IsParaDropReady(airport_id, 100) == false, "Frame 100: Still on cooldown");

    // Frame 300 (cooldown elapsed): ready again!
    sys.Update(300);
    Check(sys.IsParaDropReady(airport_id, 300) == true, "Frame 300: Cooldown elapsed, paradrop ready again");
}

// ----------------------------------------------------------------------------
// 11. Tech Buildings: Tech Secret Lab (Random Boons Generator)
// ----------------------------------------------------------------------------
void TestTechSecretLabBoons() {
    std::printf("\n--- Test: Tech Secret Lab Boons Generator ---\n");
    TechBuildingSystemClass sys;

    const int32_t house_gdi = 0;
    const uint32_t lab_id = sys.RegisterTechBuilding(TechBuildingSystemClass::CreateSecretLab(1, {30, 30}));

    // Capture with deterministic seed 12345
    const bool cap = sys.CaptureBuilding(lab_id, house_gdi, true, 12345);
    Check(cap == true, "Captured Secret Lab successfully");

    const TechBuilding* lab = sys.GetTechBuilding(lab_id);
    Check(!lab->granted_boon.empty(), "Granted boon is non-empty");
    std::printf("  [INFO] Granted boon with seed 12345: %s\n", lab->granted_boon.c_str());

    // Check that granted boon comes from either SecretUnits or SecretInfantry pool
    const std::vector<std::string> valid_boons = {
        "SONIC", "MAMM", "STNK", "FV", "CHAMSPY", "GHOST", "PSI"
    };
    const bool is_valid_boon = std::find(valid_boons.begin(), valid_boons.end(), lab->granted_boon) != valid_boons.end();
    Check(is_valid_boon == true, "Granted boon belongs to SecretUnits or SecretInfantry pool");

    Check(sys.HasUnlockedBoon(house_gdi, lab->granted_boon) == true, "House has unlocked granted boon");
    Check(sys.GetUnlockedBoons(house_gdi).size() == 1, "House has 1 unlocked boon");

    // Capture second Secret Lab with different seed to verify diverse rolls
    const uint32_t lab2_id = sys.RegisterTechBuilding(TechBuildingSystemClass::CreateSecretLab(2, {35, 35}));
    sys.CaptureBuilding(lab2_id, house_gdi, true, 99999);
    const TechBuilding* lab2 = sys.GetTechBuilding(lab2_id);
    std::printf("  [INFO] Granted boon with seed 99999: %s\n", lab2->granted_boon.c_str());
    Check(!lab2->granted_boon.empty(), "Second Secret Lab granted a valid boon");
}

} // namespace

// ============================================================================
// Main Test Runner
// ============================================================================
int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);

    std::printf("============================================================\n");
    std::printf("OpenTS Modernization: Urban Combat & Tech Buildings Suite\n");
    std::printf("============================================================\n");

    TestUrbanGarrisonRegistration();
    TestInfantryGarrisonEntryAndCapacity();
    TestOccupantWeaponSelectionAndBonus();
    TestAssaulterBreachLogic();
    TestPassThroughDamage();
    TestAutomatedEvacuationConditionRedAndCollapse();
    TestTechOilDerrick();
    TestTechHospitalSelfHeal();
    TestTechMachineShopSelfHeal();
    TestTechAirportParatroopers();
    TestTechSecretLabBoons();

    std::printf("\n============================================================\n");
    std::printf("Test Results: %d Passed, %d Failed\n", g_Passes, g_Failures);
    std::printf("============================================================\n");

    return (g_Failures == 0) ? 0 : 1;
}
