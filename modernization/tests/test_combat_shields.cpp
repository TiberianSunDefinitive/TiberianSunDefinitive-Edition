// ============================================================================
// OpenTS Modernization - Combat, Shields & Radiation Verification Suite
// File: test_combat_shields.cpp
// ============================================================================

#include "opents/subsystems/modular_combat_shields.hpp"

#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <vector>
#include <string>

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

bool FloatNear(float a, float b, float eps = 0.001f) {
    return std::fabs(a - b) <= eps;
}

} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);

    std::printf("============================================================\n");
    std::printf("OpenTS Modular Combat, Shields & Radiation Subsystems Suite\n");
    std::printf("============================================================\n\n");

    // ------------------------------------------------------------------------
    // 1. Veterancy Combat Formula: Additive vs Multiplicative
    // ------------------------------------------------------------------------
    std::printf("[SECTION 1] Veterancy Damage Formula Calculations\n");
    {
        const float base_dmg = 100.0f;
        const float combat_factor = 0.25f; // VeteranCombat=0.25

        // Level 0 (Rookie)
        const float add_0 = CalculateVeteranDamage(base_dmg, 0, VeterancyFormula::Additive, combat_factor);
        const float mul_0 = CalculateVeteranDamage(base_dmg, 0, VeterancyFormula::Multiplicative, combat_factor);
        Check(FloatNear(add_0, 100.0f), "Additive Level 0 damage is base damage (100.0)");
        Check(FloatNear(mul_0, 100.0f), "Multiplicative Level 0 damage is base damage (100.0)");

        // Level 1 (Veteran)
        const float add_1 = CalculateVeteranDamage(base_dmg, 1, VeterancyFormula::Additive, combat_factor);
        const float mul_1 = CalculateVeteranDamage(base_dmg, 1, VeterancyFormula::Multiplicative, combat_factor);
        Check(FloatNear(add_1, 125.0f), "Additive Level 1 damage is 125.0 (+25%)");
        Check(FloatNear(mul_1, 125.0f), "Multiplicative Level 1 damage is 125.0 (+25%)");

        // Level 2 (Elite)
        const float add_2 = CalculateVeteranDamage(base_dmg, 2, VeterancyFormula::Additive, combat_factor);
        const float mul_2 = CalculateVeteranDamage(base_dmg, 2, VeterancyFormula::Multiplicative, combat_factor);
        Check(FloatNear(add_2, 150.0f), "Additive Level 2 damage is 150.0 (+50%)");
        Check(FloatNear(mul_2, 156.25f), "Multiplicative Level 2 damage is 156.25 (1.25^2 = 1.5625)");

        // Level 3 (Heroic / Super Elite)
        const float mul_3 = CalculateVeteranDamage(base_dmg, 3, VeterancyFormula::Multiplicative, combat_factor);
        Check(FloatNear(mul_3, 195.3125f), "Multiplicative Level 3 damage is 195.3125 (1.25^3)");
    }
    std::printf("\n");

    // ------------------------------------------------------------------------
    // 2. Modular Gunner IFV System: 8 Modes & Turret Voxel Swaps (fvtur1..8.vxl)
    // ------------------------------------------------------------------------
    std::printf("[SECTION 2] Modular Gunner System - 8 IFV Modes & Voxel Swap\n");
    {
        ModularGunnerSystemClass ifv;

        // Default empty IFV state: Mode 0 HoverMissile, Turret 1 (fvtur1.vxl)
        Check(ifv.GetCurrentIFVMode() == IFVMode::HoverMissile, "Empty IFV defaults to Mode 0 (HoverMissile)");
        Check(ifv.GetTurretVoxelIndex() == 1, "Mode 0 maps to Turret Voxel index 1");
        Check(ifv.GetTurretVoxelFilename() == "fvtur1.vxl", "Mode 0 maps to 'fvtur1.vxl'");
        Check(ifv.GetActiveIFVWeapon().name == "HoverMissile", "Mode 0 active weapon is 'HoverMissile'");
        Check(FloatNear(ifv.GetActiveIFVWeapon().damage, 50.0f), "Mode 0 missile damage is 50.0");

        // Test all 8 IFV Modes with corresponding passengers
        struct ModeTestCase {
            IFVMode mode;
            uint32_t expected_voxel_idx;
            const char* expected_voxel_file;
            const char* expected_weapon_name;
            bool is_healing;
        };

        const ModeTestCase test_cases[8] = {
            { IFVMode::HoverMissile,   1, "fvtur1.vxl", "HoverMissile",   false },
            { IFVMode::Repair,         2, "fvtur2.vxl", "RepairArm",      true  },
            { IFVMode::VulcanMG,       3, "fvtur3.vxl", "VulcanMG",       false },
            { IFVMode::ClusterGrenade, 4, "fvtur4.vxl", "ClusterGrenade", false },
            { IFVMode::PackMissile,    5, "fvtur5.vxl", "PackMissile",    false },
            { IFVMode::SensorPulse,    6, "fvtur6.vxl", "SensorPulse",    false },
            { IFVMode::MiniRailgun,    7, "fvtur7.vxl", "MiniRailgun",    false },
            { IFVMode::ChemSprayer,    8, "fvtur8.vxl", "ChemSprayer",    false }
        };

        for (const auto& tc : test_cases) {
            ifv.ClearPassengers();
            Passenger p{
                .id = "gunner_" + std::string(GetIFVModeName(tc.mode)),
                .name = std::string(GetIFVModeName(tc.mode)),
                .ifv_mode = tc.mode
            };
            const bool embarked = ifv.EmbarkPassenger(p);
            Check(embarked, "Passenger embarked successfully");
            Check(ifv.GetCurrentIFVMode() == tc.mode, "IFV mode matches passenger mode");
            Check(ifv.GetTurretVoxelIndex() == tc.expected_voxel_idx, "Turret voxel index matches expectation");
            Check(ifv.GetTurretVoxelFilename() == tc.expected_voxel_file, "Turret voxel filename matches expectation");
            Check(ifv.GetActiveIFVWeapon().name == tc.expected_weapon_name, "Active weapon name matches mode definition");
            Check(ifv.GetActiveIFVWeapon().is_healing == tc.is_healing, "Active weapon healing flag matches mode definition");
        }

        // Passenger capacity limits & disembarkation
        ifv.ClearPassengers();
        ifv.SetPassengerCapacity(3);
        Check(ifv.GetPassengerCapacity() == 3, "IFV passenger capacity configured to 3");
        Check(ifv.EmbarkPassenger(Passenger{.id = "p1", .ifv_mode = IFVMode::VulcanMG}), "Embark passenger 1");
        Check(ifv.EmbarkPassenger(Passenger{.id = "p2", .ifv_mode = IFVMode::Repair}), "Embark passenger 2");
        Check(ifv.EmbarkPassenger(Passenger{.id = "p3", .ifv_mode = IFVMode::MiniRailgun}), "Embark passenger 3");
        Check(!ifv.EmbarkPassenger(Passenger{.id = "p4", .ifv_mode = IFVMode::ChemSprayer}), "Embark fails when capacity reached");
        Check(ifv.GetPassengerCount() == 3, "Passenger count is 3");

        // Primary gunner is the first passenger (VulcanMG)
        Check(ifv.GetCurrentIFVMode() == IFVMode::VulcanMG, "First passenger dictates IFV mode (VulcanMG)");

        // Disembark first passenger -> second passenger (Repair) becomes primary gunner
        auto disembarked = ifv.DisembarkPassenger(0);
        Check(disembarked.has_value() && disembarked->id == "p1", "Passenger 1 successfully disembarked");
        Check(ifv.GetCurrentIFVMode() == IFVMode::Repair, "Second passenger now dictates IFV mode (Repair)");
        Check(ifv.GetTurretVoxelIndex() == 2, "Voxel swap dynamically updated to 2 (fvtur2.vxl)");
    }
    std::printf("\n");

    // ------------------------------------------------------------------------
    // 3. OpenTopped Transport Logic & Range Bonus (+1 Cell)
    // ------------------------------------------------------------------------
    std::printf("[SECTION 3] OpenTopped Transport Logic & +1 Cell Range Bonus\n");
    {
        ModularGunnerSystemClass transport;
        transport.SetOpenTopped(false); // Closed transport initially
        transport.SetOpenToppedRangeBonus(1.0f); // +1 cell bonus

        WeaponDefinition carbine{
            .name = "M16Carbine",
            .damage = 20.0f,
            .range_cells = 4.0f,
            .rof_frames = 20,
            .damage_type = WeaponDamageType::Bullet
        };

        Passenger sniper{
            .id = "sniper_01",
            .name = "Sniper",
            .primary_weapon = WeaponDefinition{
                .name = "SniperRifle",
                .damage = 60.0f,
                .range_cells = 6.0f,
                .rof_frames = 40,
                .damage_type = WeaponDamageType::Bullet
            },
            .veteran_level = 1 // Veteran (+25%)
        };

        Passenger rifleman{
            .id = "rifle_01",
            .name = "Rifleman",
            .primary_weapon = carbine,
            .veteran_level = 0 // Rookie
        };

        transport.EmbarkPassenger(sniper);
        transport.EmbarkPassenger(rifleman);

        // In a closed transport, passengers cannot fire!
        Check(!transport.IsOpenTopped(), "Transport is closed");
        Check(!transport.CanPassengerFire(0, 3.0f), "Passengers cannot fire when transport is closed");
        Check(!transport.CanPassengerFire(1, 3.0f), "Rifleman cannot fire when transport is closed");

        auto closed_salvo = transport.FireOpenToppedSalvo(3.0f);
        Check(closed_salvo.firing_passengers == 0, "No passengers fire in closed transport");
        Check(FloatNear(closed_salvo.total_damage, 0.0f), "Zero passenger damage in closed transport");

        // Convert to OpenTopped transport (e.g. Battle Fortress / Flak Track)
        transport.SetOpenTopped(true);
        Check(transport.IsOpenTopped(), "Transport is now OpenTopped");

        // Range bonus verification:
        // Rifleman base range is 4.0 cells. With +1 cell bonus, effective range is 5.0 cells!
        Check(FloatNear(transport.GetPassengerEffectiveRange(1), 5.0f), "Rifleman effective range is 5.0 cells (4.0 base + 1.0 bonus)");
        Check(FloatNear(transport.GetPassengerEffectiveRange(0), 7.0f), "Sniper effective range is 7.0 cells (6.0 base + 1.0 bonus)");

        // Target at distance 4.5 cells:
        // Base range (4.0) would fail, but with bonus (5.0), rifleman CAN fire!
        Check(transport.CanPassengerFire(1, 4.5f), "Rifleman fires at distance 4.5 (in range thanks to +1 cell bonus)");
        Check(!transport.CanPassengerFire(1, 5.2f), "Rifleman cannot fire at distance 5.2 (beyond 5.0 range)");

        // Salvo fire at distance 4.5 cells: both Sniper (range 7.0) and Rifleman (range 5.0) can fire
        auto salvo = transport.FireOpenToppedSalvo(4.5f, VeterancyFormula::Multiplicative);
        Check(salvo.firing_passengers == 2, "Both passengers participate in open-topped salvo");

        // Sniper is Veteran (damage 60 * 1.25 = 75.0), Rifleman is Rookie (damage 20.0). Total = 95.0
        Check(FloatNear(salvo.total_damage, 95.0f), "Salvo damage correctly sums veteran sniper (75.0) + rifleman (20.0) = 95.0");

        // Immediately after firing, weapons are on cooldown
        Check(!transport.CanPassengerFire(0, 4.5f), "Sniper on cooldown immediately after firing");
        Check(!transport.CanPassengerFire(1, 4.5f), "Rifleman on cooldown immediately after firing");

        // Update cooldown by 20 frames -> Rifleman (rof 20) ready, Sniper (rof 40) still cooling down (20 frames left)
        transport.UpdateCooldowns(20);
        Check(transport.CanPassengerFire(1, 4.5f), "Rifleman ready after 20 frames");
        Check(!transport.CanPassengerFire(0, 4.5f), "Sniper still cooling down (20 frames remaining)");

        // Update cooldown by another 20 frames -> Sniper ready
        transport.UpdateCooldowns(20);
        Check(transport.CanPassengerFire(0, 4.5f), "Sniper ready after total 40 frames");
    }
    std::printf("\n");

    // ------------------------------------------------------------------------
    // 4. Shield System: Force Shield Deployment, Blackout & Personal Shields
    // ------------------------------------------------------------------------
    std::printf("[SECTION 4] Shield System - Force Shield, Base Blackout & Self-Healing\n");
    {
        ForceShieldConfig config{
            .radius_cells = 4.0f,
            .duration_frames = 450,       // 30 seconds at 15 FPS
            .blackout_duration_frames = 300 // 20 seconds at 15 FPS
        };
        ShieldSystemClass shields(config);

        // Personal shield configuration
        shields.SetShieldCapacity(200.0f);
        shields.SetCurrentShieldHp(200.0f);
        shields.SetSelfHealingRate(1.0f);      // 1.0 HP per frame
        shields.SetHealDelayFrames(30);        // 30 frames heal delay
        shields.SetHitFlashColor(ColorRGBA::Cyan());

        Check(!shields.IsForceShieldActive(), "Force Shield inactive before deployment");
        Check(!shields.IsBaseBlackoutActive(), "Base Blackout inactive before deployment");

        // Deploy Force Shield at cell (100.0, 100.0)
        shields.DeployForceShield(100.0f, 100.0f);
        Check(shields.IsForceShieldActive(), "Force Shield is active after deployment");
        Check(shields.GetForceShieldRemainingFrames() == 450, "Force Shield duration is 450 frames (30s)");
        Check(shields.IsBaseBlackoutActive(), "Base Blackout active upon deployment");
        Check(shields.GetBlackoutRemainingFrames() == 300, "Base Blackout duration is 300 frames (20s)");

        // Protection within 4-cell radius
        Check(shields.IsPositionProtected(100.0f, 100.0f), "Center (dist 0.0) is protected");
        Check(shields.IsPositionProtected(102.5f, 100.0f), "Dist 2.5 cells is protected");
        Check(shields.IsPositionProtected(100.0f, 104.0f), "Exact radius edge (dist 4.0 cells) is protected");
        Check(!shields.IsPositionProtected(100.0f, 104.1f), "Outside radius (dist 4.1 cells) is NOT protected");
        Check(!shields.IsPositionProtected(105.0f, 105.0f), "Far position is NOT protected");

        // Complete damage invulnerability under Force Shield
        auto fs_hit = shields.AbsorbDamage(500.0f, 101.0f, 100.0f); // Target inside shield
        Check(fs_hit.force_shield_absorbed, "Force Shield absorbed massive 500 damage attack");
        Check(FloatNear(fs_hit.damage_absorbed, 500.0f), "Damage absorbed is 500.0");
        Check(FloatNear(fs_hit.damage_penetrated, 0.0f), "Zero damage penetrated through Force Shield");
        Check(fs_hit.flash_color == ColorRGBA::Gold(), "Force Shield hit-flash color is Gold");
        Check(FloatNear(shields.GetCurrentShieldHp(), 200.0f), "Personal shield HP untouched under Force Shield");

        // Advance frames past blackout: 300 frames
        shields.UpdateFrame(300);
        Check(!shields.IsBaseBlackoutActive(), "Base Blackout restored after 300 frames (20s)");
        Check(shields.GetBlackoutRemainingFrames() == 0, "Blackout frames reached 0");
        Check(shields.IsForceShieldActive(), "Force Shield still active after 300 frames");
        Check(shields.GetForceShieldRemainingFrames() == 150, "Force Shield has 150 frames (10s) remaining");

        // Advance another 150 frames -> Force Shield expires
        shields.UpdateFrame(150);
        Check(!shields.IsForceShieldActive(), "Force Shield expires after 450 total frames");
        Check(!shields.IsPositionProtected(100.0f, 100.0f), "Force Shield no longer protects positions");

        // Personal Energy Shield damage absorption & hit-flash outside Force Shield
        auto ps_hit = shields.AbsorbDamage(80.0f, 100.0f, 100.0f);
        Check(!ps_hit.force_shield_absorbed, "Force Shield not involved");
        Check(FloatNear(ps_hit.damage_absorbed, 80.0f), "Personal shield absorbed 80 damage");
        Check(FloatNear(ps_hit.damage_penetrated, 0.0f), "Zero damage penetrated personal shield");
        Check(FloatNear(shields.GetCurrentShieldHp(), 120.0f), "Personal shield reduced from 200 to 120 HP");
        Check(shields.IsHitFlashActive(), "Hit-flash active on shield hit");
        Check(ps_hit.flash_color == ColorRGBA::Cyan(), "Hit-flash color is Cyan");
        Check(shields.GetCurrentHealDelayFrames() == 30, "Heal delay timer reset to 30 frames");

        // While heal delay active, shield does not regenerate
        shields.UpdateFrame(15);
        Check(FloatNear(shields.GetCurrentShieldHp(), 120.0f), "No healing during heal delay (15 frames left)");
        Check(!shields.IsHitFlashActive(), "Hit flash expired after 10 frames");

        // Advance past heal delay (15 more frames) -> healing begins
        shields.UpdateFrame(15);
        Check(shields.GetCurrentHealDelayFrames() == 0, "Heal delay timer elapsed");

        // Regenerate 40 frames at 1.0 HP/frame -> 120 + 40 = 160 HP
        shields.UpdateFrame(40);
        Check(FloatNear(shields.GetCurrentShieldHp(), 160.0f), "Shield self-healed 40 HP up to 160 HP");

        // Overkill damage depletes shield and bleeds through
        auto overkill = shields.AbsorbDamage(200.0f, 100.0f, 100.0f);
        Check(overkill.shield_depleted, "Personal shield depleted by overkill damage");
        Check(FloatNear(overkill.damage_absorbed, 160.0f), "Absorbed remaining 160 HP of shield");
        Check(FloatNear(overkill.damage_penetrated, 40.0f), "Bleed-through 40 damage penetrated to hull");
        Check(FloatNear(shields.GetCurrentShieldHp(), 0.0f), "Personal shield current HP is 0");
    }
    std::printf("\n");

    // ------------------------------------------------------------------------
    // 5. Radiation & Tiberium Field Subsystem
    // ------------------------------------------------------------------------
    std::printf("[SECTION 5] Radiation Field Decay, Interval Damage & Scaling\n");
    {
        RadiationFieldSystemClass rad_sys;
        rad_sys.SetDecayRatePerFrame(0.5f);
        rad_sys.SetInfantryDamageInterval(15); // Infantry ticks every 15 frames
        rad_sys.SetBuildingDamageInterval(30); // Buildings tick every 30 frames
        rad_sys.SetInfantryBaseDamage(30.0f);
        rad_sys.SetBuildingBaseDamage(10.0f);
        rad_sys.SetVehicleBaseDamage(5.0f);

        // Emit radiation at center (50, 50) with radius 2.0 cells
        rad_sys.EmitRadiationRadius(50, 50, 100.0f, 2.0f);
        Check(rad_sys.GetActiveCellCount() > 0, "Radiation cells emitted in radius");
        Check(FloatNear(rad_sys.GetRadiationAt(50, 50), 100.0f), "Center radiation intensity is 100.0");
        Check(rad_sys.GetRadiationAt(51, 50) > 0.0f, "Adjacent cell (51, 50) has radiation");
        Check(rad_sys.GetRadiationAt(60, 60) == 0.0f, "Distant cell (60, 60) has 0 radiation");

        // Setup test techno targets
        std::vector<TechnoTarget> targets = {
            TechnoTarget{
                .id = "nod_cyborg_commando",
                .category = TechnoCategory::Infantry,
                .cell_x = 50,
                .cell_y = 50,
                .current_hp = 100.0f,
                .is_rad_immune = true // Rad-immune
            },
            TechnoTarget{
                .id = "gdi_light_infantry",
                .category = TechnoCategory::Infantry,
                .cell_x = 50,
                .cell_y = 50,
                .current_hp = 100.0f,
                .is_rad_immune = false,
                .rad_resistance = 0.0f // Non-immune, 0% resistance
            },
            TechnoTarget{
                .id = "tiberium_refinery",
                .category = TechnoCategory::Building,
                .cell_x = 50,
                .cell_y = 50,
                .current_hp = 200.0f,
                .is_rad_immune = false,
                .rad_resistance = 0.5f // 50% resistance
            }
        };

        // Advance 10 frames: neither 15-frame infantry tick nor 30-frame building tick should fire
        auto evts_10 = rad_sys.UpdateAndApplyDamage(targets, 10);
        Check(evts_10.empty(), "No damage applied before interval tick (frame 10 < 15)");
        Check(!rad_sys.IsInfantryTickFrame(), "Infantry tick flag false at frame 10");
        Check(!rad_sys.IsBuildingTickFrame(), "Building tick flag false at frame 10");

        // Advance 5 frames (total 15 frames): Infantry tick should fire!
        auto evts_15 = rad_sys.UpdateAndApplyDamage(targets, 5);
        Check(rad_sys.IsInfantryTickFrame(), "Infantry tick fires at frame 15");
        Check(!rad_sys.IsBuildingTickFrame(), "Building tick does NOT fire at frame 15");

        // Check rad immunity: Nod Cyborg takes 0 damage
        bool cyborg_safe = false;
        bool gdi_damaged = false;
        for (const auto& ev : evts_15) {
            if (ev.target_id == "nod_cyborg_commando") {
                Check(ev.was_rad_immune, "Cyborg commando registered as rad-immune");
                Check(FloatNear(ev.damage_dealt, 0.0f), "Rad-immune unit took 0 damage");
                cyborg_safe = true;
            } else if (ev.target_id == "gdi_light_infantry") {
                // Radiation at (50, 50) after 15 frames decay (0.5 * 15 = 7.5 decay -> 92.5 intensity)
                // Base infantry damage is 30.0 * (92.5 / 100.0) = 27.75
                Check(ev.damage_dealt > 25.0f && ev.damage_dealt < 30.0f, "Non-rad-immune infantry took scaled damage");
                Check(FloatNear(ev.hp_after, targets[1].current_hp), "Target HP state synchronized");
                gdi_damaged = true;
            }
        }
        Check(cyborg_safe, "Cyborg was evaluated for immunity");
        Check(gdi_damaged, "GDI infantry took radiation damage");

        // Advance another 15 frames (total 30 frames): BOTH Infantry and Building tick should fire!
        auto evts_30 = rad_sys.UpdateAndApplyDamage(targets, 15);
        Check(rad_sys.IsInfantryTickFrame(), "Infantry tick fires at frame 30");
        Check(rad_sys.IsBuildingTickFrame(), "Building tick fires at frame 30");

        bool bldg_damaged = false;
        for (const auto& ev : evts_30) {
            if (ev.target_id == "tiberium_refinery") {
                // Building has 50% resistance
                Check(ev.damage_dealt > 0.0f, "Refinery took corrosive building radiation damage");
                Check(ev.hp_after < 200.0f, "Refinery HP dropped");
                bldg_damaged = true;
            }
        }
        Check(bldg_damaged, "Refinery was damaged on building tick");

        // Persistent field decay over time:
        // Advance 200 frames (at 0.5 decay/frame, 100 intensity decays in 200 frames)
        rad_sys.UpdateAndApplyDamage(targets, 200);
        Check(rad_sys.GetRadiationAt(50, 50) == 0.0f, "Radiation field decayed to 0 over time");
        Check(rad_sys.GetActiveCellCount() == 0, "Decayed radiation cells pruned from grid");
    }
    std::printf("\n");

    // ------------------------------------------------------------------------
    // Summary
    // ------------------------------------------------------------------------
    std::printf("============================================================\n");
    std::printf("Results: %d Passed, %d Failed\n", g_Passes, g_Failures);
    std::printf("============================================================\n");

    return (g_Failures == 0) ? 0 : 1;
}
