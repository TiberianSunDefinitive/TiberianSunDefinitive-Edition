/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "vehicledeathmath.h"

#include <cmath>
#include <cstdio>

namespace
{

int _Failed = 0;
int _Passed = 0;

void Check(bool ok, char const * msg)
{
	if (ok) {
		++_Passed;
	} else {
		++_Failed;
		std::fprintf(stderr, "FAIL: %s\n", msg);
	}
}

using namespace VehicleDeathMath;

void Test_Sapc_Bypass_And_Archetypes()
{
	Check(Should_Bypass_Husk("SAPC"), "SAPC must bypass lingering husk/drill stall");
	Check(Should_Bypass_Husk("sapc"), "SAPC bypass check is case-insensitive");
	Check(!Should_Bypass_Husk("SUBTANK"), "SUBTANK does not bypass drill-stall chassis");
	Check(!Should_Bypass_Husk("HARV"), "HARV does not bypass husk");

	for (char const * name : {"BGGY", "BIKE", "PICK", "CAR", "TDJEEP",
		"TKKBOX", "TKKOBV", "TKKTR", "TKSHOB", "TKAMBU", "TKKEI", "TKDELV", "TKSEDN", "TKHATC", "TKMPV", "TKCPEX", "TKCVAN", "TKCROS"}) {
		UnitProfile p;
		p.IniName = name;
		p.IsVoxel = true;
		p.IsWheeled = true;
		Check(Classify_Archetype(p) == UnitArchetype::LightWheeled, "light wheeled/cycle classified correctly");
	}

	for (char const * name : {"4TNK", "TD4TNK", "TD2TNK", "TD1TNK", "TTNK", "HARV", "MCV", "NMCV", "SONIC", "STNK", "ART2", "TDARTY", "TDMLRS", "TDM113", "TDFTNK", "WEED", "REPAIR", "FV", "TKCLNR", "TKMAIV"}) {
		UnitProfile p;
		p.IniName = name;
		p.IsVoxel = true;
		Check(Classify_Archetype(p) == UnitArchetype::HeavyArmor, "heavy armor/siege/harvester/MCV classified correctly");
	}

	for (char const * name : {"LPST", "NLPST"}) {
		UnitProfile p;
		p.IniName = name;
		p.IsVoxel = true;
		p.IsTracked = true;
		p.IsMCV = true;
		Check(Classify_Archetype(p) == UnitArchetype::HeavyArmor, "a Mobile Sensor Array drives on tracks and breaks as other vehicles do");
	}

	for (char const * name : {"HVR", "TKTAXI", "TKSHTL"}) {
		UnitProfile p;
		p.IniName = name;
		p.IsHover = true;
		Check(Classify_Archetype(p) == UnitArchetype::Hovercraft, "hovercraft classified correctly");
	}

	{
		UnitProfile p;
		p.IniName = "SUBTANK";
		p.IsSubterranean = true;
		Check(Classify_Archetype(p) == UnitArchetype::Subterranean, "SUBTANK classified as Subterranean");
	}

	{
		UnitProfile p;
		p.IniName = "HMEC";
		p.IsVoxel = true;
		p.IsMech = true;
		Check(Classify_Archetype(p) == UnitArchetype::VoxelMech, "HMEC classified as VoxelMech");
	}

	for (char const * name : {"MMCH", "SMECH", "JUGG", "REAPER", "DEFENDER"}) {
		UnitProfile p;
		p.IniName = name;
		p.IsVoxel = false;
		p.IsMech = true;
		Check(Classify_Archetype(p) == UnitArchetype::SpriteWalker, "2D sprite walker classified correctly");
	}
}

void Test_Turret_Detachment_Eligibility()
{
	{
		UnitProfile p;
		p.IniName = "FV";
		p.IsVoxel = true;
		p.HasIfvTurret = true;
		p.HasTurretFlag = true;
		auto const spec = Evaluate_Turret_Detachment(p, UnitArchetype::HeavyArmor);
		Check(spec.HasTurretPop && !spec.UseHullBlowout, "FV pops modular turret");
	}
	for (char const * name : {"TDMLRS", "4TNK", "TTNK", "SONIC", "TDJEEP", "TKCLNR", "TKMAIV"}) {
		UnitProfile p;
		p.IniName = name;
		p.IsVoxel = true;
		p.HasTurretFlag = true;
		auto const spec = Evaluate_Turret_Detachment(p, Classify_Archetype(p));
		Check(spec.HasTurretPop, "turreted unit pops turret");
	}
	{
		UnitProfile p;
		p.IniName = "HVR";
		p.IsHover = true;
		p.HasTurretFlag = true;
		auto const spec = Evaluate_Turret_Detachment(p, UnitArchetype::Hovercraft);
		Check(spec.HasTurretPop, "HVR missile turret pops off on cushion failure");
	}
	{
		UnitProfile p;
		p.IniName = "LPST";
		auto const spec = Evaluate_Turret_Detachment(p, UnitArchetype::HeavyArmor);
		Check(!spec.HasTurretPop, "LPST has no turret to pop");
	}
	for (char const * name : {"MMCH", "JUGG"}) {
		UnitProfile p;
		p.IniName = name;
		p.IsMech = true;
		p.HasShapeTurret = true;
		auto const spec = Evaluate_Turret_Detachment(p, UnitArchetype::SpriteWalker);
		Check(spec.HasTurretPop && spec.HasBarrelPop, "turreted sprite walkers pop head/turret and barrel");
	}
	for (char const * name : {"MCV", "NMCV", "HARV", "ART2", "WEED", "REPAIR"}) {
		UnitProfile p;
		p.IniName = name;
		p.IsVoxel = true;
		auto const spec = Evaluate_Turret_Detachment(p, UnitArchetype::HeavyArmor);
		Check(!spec.HasTurretPop && spec.UseHullBlowout, "turretless heavies use multi-chunk hull blowout");
	}
	{
		UnitProfile p;
		p.IniName = "SAPC";
		p.IsSubterranean = true;
		auto const spec = Evaluate_Turret_Detachment(p, UnitArchetype::Subterranean);
		Check(!spec.HasTurretPop && !spec.HasBarrelPop && !spec.UseHullBlowout, "SAPC has zero chassis/turret detachment");
	}
}

void Test_Warhead_Classification()
{
	auto wh = [](char const * name, bool fire, bool em, bool sparky, bool tib, bool vein, bool conv = false, bool energy_weapon = false) {
		WarheadProfile w;
		w.IniName = name;
		w.IsFire = fire;
		w.IsEMEffect = em;
		w.IsSparky = sparky;
		w.IsConventional = conv;
		w.IsTiberiumDestroyer = tib;
		w.IsVeinhole = vein;
		w.FromEnergyWeapon = energy_weapon;
		return Classify_Warhead(w);
	};
	Check(wh("RedEyeLaser", false, false, true, false, false) == WarheadEffect::ThermalEnergy, "Laser warhead -> ThermalEnergy");
	Check(wh("ObeliskLaser", false, false, true, false, false) == WarheadEffect::ThermalEnergy, "Obelisk warhead -> ThermalEnergy");
	Check(wh("RailgunWH", false, false, true, false, false) == WarheadEffect::ThermalEnergy, "Railgun warhead -> ThermalEnergy");
	Check(wh("TeslaZap", false, false, true, false, false) == WarheadEffect::ThermalEnergy, "Tesla warhead -> ThermalEnergy");
	Check(wh("FirestormWH", true, false, false, false, false) == WarheadEffect::FireNapalm, "Fire/Napalm warhead -> FireNapalm");
	Check(wh("ChemSpray", false, false, false, false, false) == WarheadEffect::ChemTib, "ChemSpray name -> ChemTib");
	Check(wh("VeinGas", false, false, false, false, true) == WarheadEffect::ChemTib, "Veinhole gas -> ChemTib");
	Check(wh("HE", false, false, false, true, false, true, false) == WarheadEffect::Standard, "HE with Tiberium=yes -> Standard");
	Check(wh("Super", false, false, false, true, false, false, false) == WarheadEffect::Standard, "Super without energy weapon -> Standard");
	Check(wh("Super", false, false, false, true, false, false, true) == WarheadEffect::ThermalEnergy, "Obelisk LaserFire Super -> ThermalEnergy");
	Check(wh("TankOGas", true, false, false, true, false, false, false) == WarheadEffect::FireNapalm, "TankOGas with Fire=yes & Tiberium=yes -> FireNapalm");
	Check(wh("ORCAHE", true, false, false, true, false, true, false) == WarheadEffect::Standard, "ORCAHE with Conventional=yes, Fire=yes, Tiberium=yes -> Standard");
	Check(wh("SonicWave", false, false, false, false, false) == WarheadEffect::Sonic, "Sonic warhead -> Sonic");
	Check(wh("EMPulse", false, true, false, false, false) == WarheadEffect::EMP, "EMP warhead -> EMP");
	Check(wh("HE", false, false, false, false, false) == WarheadEffect::Standard, "HE warhead -> Standard");

	Check(Should_Vaporize_Husk(UnitArchetype::LightWheeled, WarheadEffect::ThermalEnergy), "ThermalEnergy vaporizes light wheeled units");
	Check(!Should_Vaporize_Husk(UnitArchetype::HeavyArmor, WarheadEffect::ThermalEnergy), "Heavy armor leaves thermal-charred husk");
}

void Test_Option3A_Husk_Timeline()
{
	float const settle = 0.85f;
	auto const early = Evaluate_Husk_Timeline(0.30f, settle, false, 0.0f, WarheadEffect::Standard);
	Check(early.Visible && !early.Dissolving && early.SinkFraction == 0.0f, "land husk does not sink early");

	auto const mid = Evaluate_Husk_Timeline(settle + Look::HUSK_LINGER_S * 0.75f, settle, false, 0.0f, WarheadEffect::FireNapalm);
	Check(mid.Visible && !mid.Dissolving && mid.SinkFraction == 0.0f && mid.EmberGlow > 0.0f,
		"land husk rests on surface with smoldering embers and zero sink before dissolve");

	auto const diss = Evaluate_Husk_Timeline(settle + Look::HUSK_LINGER_S + Look::HUSK_DISSOLVE_S * 0.5f, settle, false, 0.0f, WarheadEffect::Standard);
	Check(diss.Visible && diss.Dissolving && diss.DissolveFraction > 0.40f && diss.DissolveFraction < 0.60f
		&& diss.SinkFraction > 0.40f && diss.SinkFraction < 0.60f,
		"land husk slowly sinks into the ground and fades smoothly halfway through dissolve");

	auto const late = Evaluate_Husk_Timeline(settle + Look::HUSK_LINGER_S + Look::HUSK_DISSOLVE_S * 0.85f, settle, false, 0.0f, WarheadEffect::Standard);
	Check(late.Visible && late.SinkFraction > diss.SinkFraction && late.DissolveFraction > diss.DissolveFraction,
		"land husk keeps sinking and fading monotonically toward the ground");

	auto const gone = Evaluate_Husk_Timeline(settle + Look::HUSK_LINGER_S + Look::HUSK_DISSOLVE_S + 0.05f, settle, false, 0.0f, WarheadEffect::Standard);
	Check(!gone.Visible && gone.DissolveFraction >= 1.0f && gone.SinkFraction >= 1.0f,
		"land husk finishes sinking and dissolving at end of slow dissolve");

	// Fast-clear when live unit/building occupies cell (latched at t=2.0s).
	auto const fc_mid = Evaluate_Husk_Timeline(2.0f + Look::HUSK_FAST_CLEAR_S * 0.5f, settle, true, 2.0f, WarheadEffect::Standard);
	auto const fc_done = Evaluate_Husk_Timeline(2.0f + Look::HUSK_FAST_CLEAR_S + 0.02f, settle, true, 2.0f, WarheadEffect::Standard);
	Check(fc_mid.Visible && fc_mid.Dissolving && fc_mid.DissolveFraction > 0.4f && fc_mid.DissolveFraction < 0.6f
		&& fc_mid.SinkFraction > 0.4f && fc_mid.SinkFraction < 0.6f,
		"occupancy fast-clear sinks and dissolves smoothly at midpoint");
	Check(!fc_done.Visible && fc_done.DissolveFraction >= 1.0f && fc_done.SinkFraction >= 1.0f,
		"occupancy fast-clear finishes cleanly");
}

void Test_Archetype_Kinematics()
{
	auto const lw_move = Evaluate_Light_Wheeled(0.40f, 0x11223344u, true, 1.0f, 1.0f, 0.0f);
	auto const lw_stat = Evaluate_Light_Wheeled(0.30f, 0x11223344u, false, 0.0f, 1.0f, 0.0f);
	Check(lw_move.OffsetX > 20.0f && std::fabs(lw_move.YawSpinRad) > 1.0f && lw_move.DustIntensity > 0.0f,
		"moving light vehicle spins out and skids forward");
	Check(lw_stat.OffsetX == 0.0f && lw_stat.LiftZ > 5.0f && std::fabs(lw_stat.RollFlipRad) > 0.5f,
		"stationary light vehicle flips violently upward");

	auto const hc_pre = Evaluate_Heavy_Cookoff(0.12f, 0x55667788u, true);
	auto const hc_post = Evaluate_Heavy_Cookoff(0.70f, 0x55667788u, false);
	Check(hc_pre.InCookoff && !hc_pre.PopTriggered && hc_pre.JetIntensity > 0.0f,
		"heavy armor starts in 0.25-0.65s hatch flame cook-off");
	Check(hc_post.PopTriggered && hc_post.BlowoutChunks && hc_post.PostPopTimeS > 0.0f,
		"turretless heavy triggers multi-chunk hull blowout after cook-off");

	auto const hv = Evaluate_Hover_Failure(0.40f, 0x99AABBu, true, 0.9f, 90.0f);
	Check(hv.DropZ < -10.0f && hv.PitchNoseDownRad > 0.15f && hv.SkidX > 20.0f && hv.RoostertailIntensity > 0.0f,
		"hovercraft drops cushion, noses down, yaws, skids, and sprays roostertail");
	auto const hv_rest = Evaluate_Hover_Failure(2.0f, 0x99AABBu, true, 0.9f, 90.0f);
	Check(hv_rest.DropZ == -90.0f && hv_rest.PitchNoseDownRad < 0.06f && std::fabs(hv_rest.RollRad) < 0.06f,
		"it falls the whole height it floated at and lies nearly flat");

	auto const sub = Evaluate_Subtank_Stall(0.50f, 0xCCDDEEu);
	Check(sub.BuryZ < -10.0f && sub.NoseDownPitchRad > 0.50f && sub.SoilEruptIntensity > 0.0f && sub.NapalmRuptureIntensity > 0.0f,
		"SUBTANK stalls half-buried nose-down with soil clods and napalm rupture");
}

void Test_Hmec_And_Sprite_Walkers()
{
	Check(Classify_Hmec_Layer(0.0f, 5.0f, 4.0f, 5.0f, 2.0f, 2.0f) == HmecLayerRole::LeftPod, "HMEC +Y high pod classified LeftPod");
	Check(Classify_Hmec_Layer(0.0f, -5.0f, 4.0f, 5.0f, 2.0f, 2.0f) == HmecLayerRole::RightPod, "HMEC -Y high pod classified RightPod");
	Check(Classify_Hmec_Layer(0.0f, 2.5f, -4.0f, 2.0f, 2.0f, 4.0f) == HmecLayerRole::LeftLeg, "HMEC +Y low limb classified LeftLeg");
	Check(Classify_Hmec_Layer(0.0f, 0.0f, 2.5f, 4.5f, 3.0f, 3.0f) == HmecLayerRole::Torso, "HMEC center mass classified Torso");

	auto const pod_l = Evaluate_Hmec_Layer(HmecLayerRole::LeftPod, 0.45f, 0x1234u);
	auto const pod_r = Evaluate_Hmec_Layer(HmecLayerRole::RightPod, 0.30f, 0x1234u);
	auto const torso = Evaluate_Hmec_Layer(HmecLayerRole::Torso, 1.00f, 0x1234u);
	Check(pod_l.PodDetached && !pod_r.PodDetached, "HMEC side railgun pods shear off independently staggered");
	Check(torso.OffsetZ < -15.0f && torso.SlamImpactWindow, "HMEC torso pitches into heavy ground slam + shock window");

	auto const w_mid = Evaluate_Walker_Waist_Topple(Look::WALKER_COLLAPSE_S, 0x7777u, true);
	Check(std::fabs(w_mid.UpperWaistSlipPx) > 4.0f && std::fabs(w_mid.UpperToppleAngleRad) >= 1.30f && w_mid.LowerCrumpleFrac >= 0.99f && w_mid.TurretPopped,
		"2D walker shears at waist, topples ~80 deg sideways, crumples legs, and pops turret");
}

void Test_Aircraft_Crashes()
{
	auto const sp_jet = Evaluate_Aircraft_Spiral(0.8f, 0x4242u, false);
	auto const sp_helo = Evaluate_Aircraft_Spiral(0.8f, 0x4242u, true);
	Check(std::fabs(sp_jet.RollRad) > 1.5f && sp_jet.PitchNoseDownRad > 0.2f && sp_jet.FireIntensity > 0.0f,
		"crashing jet spirals and rolls with continuous fire trail");
	Check(std::fabs(sp_helo.YawSpinRad) > std::fabs(sp_jet.YawSpinRad),
		"crashing rotorcraft spins in faster tailspin yaw");

	auto const br = Evaluate_Aircraft_Skid_Breakup(0.6f, 0x4242u, 220.0f);
	Check(br.SkidX > 40.0f && br.DustIntensity > 0.0f,
		"impacted aircraft fuselage skids across ground kicking dust and sparks");
}

void Test_Reactive_Ice_Water_Shore_Swamp()
{
	auto env = [](bool bridge, bool water, bool beach, bool ice, bool shore, bool swamp, bool snow, bool adj_ice, int height_agl = 0) {
		EnvironmentQuery q;
		q.OnBridge = bridge;
		q.HeightAGL = height_agl;
		q.IsWaterLand = water;
		q.IsBeachLand = beach;
		q.IsIceTile = ice;
		q.IsShoreTile = shore;
		q.IsSwampTile = swamp;
		q.IsSnowTheater = snow;
		q.HasAdjacentIce = adj_ice;
		return Classify_Environment(q);
	};

	Check(env(true, true, false, false, false, false, false, false) == DeathEnvironment::SolidLand, "bridge deck counts as SolidLand");
	Check(env(false, true, false, false, false, false, false, false, 55) == DeathEnvironment::DeepWater, "hovercraft hovering at HeightAGL 55 over water -> DeepWater");
	Check(env(false, true, false, false, false, false, true, true, 55) == DeathEnvironment::BrokenIce, "hovercraft hovering at HeightAGL 55 over icy snow water -> BrokenIce");
	Check(env(false, true, false, false, false, false, false, false, 180) == DeathEnvironment::SolidLand, "high airborne unit -> SolidLand");
	Check(env(false, true, false, false, false, true, false, false) == DeathEnvironment::MutatedSwamp, "swamp tile classified MutatedSwamp");
	Check(env(false, true, false, true, false, false, true, false) == DeathEnvironment::BrokenIce, "ice tile classified BrokenIce");
	Check(env(false, true, false, false, false, false, true, true) == DeathEnvironment::BrokenIce, "snow water next to ice edge classified BrokenIce");
	Check(env(false, true, false, false, true, false, false, false) == DeathEnvironment::ShallowShore, "shore tile classified ShallowShore");
	Check(env(false, true, false, false, false, false, false, false) == DeathEnvironment::DeepWater, "open water classified DeepWater");

	float const dur = 1.75f;
	auto const ice = Evaluate_Reactive_Sinking(DeathEnvironment::BrokenIce, 0.85f, dur, 0x333u, true);
	Check(ice.IceFloeSpread > 0.5f && ice.SteamIntensity > 0.5f && ice.ListPitchRad > 0.2f && ice.BubbleColumnIntensity > 0.4f,
		"broken ice pushes ice floes, emits warm steam hiss, lists nose-heavy, and bubbles");

	auto const water_late = Evaluate_Reactive_Sinking(DeathEnvironment::DeepWater, dur + 2.0f, dur, 0x333u, false);
	Check(water_late.SinkFraction >= 0.99f && water_late.OilSlickRadiusFactor > 1.5f && water_late.BubbleColumnIntensity > 0.2f,
		"deep water spreads oil slick and keeps air bubbles rising for 3.5s past submergence");

	auto const shore = Evaluate_Reactive_Sinking(DeathEnvironment::ShallowShore, 4.0f, dur, 0x333u, false);
	Check(shore.SinkFraction <= Look::SHORE_SETTLE_MAX_SINK + 0.001f && !shore.EmitsWaterSubmerge && shore.FoamCollarIntensity > 0.0f,
		"shallow shore wreck rests half-submerged onto shoal with lapping surf foam");

	auto const swamp = Evaluate_Reactive_Sinking(DeathEnvironment::MutatedSwamp, 1.2f, 2.6f, 0x333u, false);
	Check(swamp.MireGooIntensity > 0.5f && swamp.BubbleColumnIntensity > 0.3f,
		"mutated swamp emits viscous green mire and toxic swamp gas bubbles");
}

}

int main()
{
	Test_Sapc_Bypass_And_Archetypes();
	Test_Turret_Detachment_Eligibility();
	Test_Warhead_Classification();
	Test_Option3A_Husk_Timeline();
	Test_Archetype_Kinematics();
	Test_Hmec_And_Sprite_Walkers();
	Test_Aircraft_Crashes();
	Test_Reactive_Ice_Water_Shore_Swamp();

	std::printf("VehicleDeathTest: %d passed, %d failed\n", _Passed, _Failed);
	return (_Failed == 0) ? 0 : 1;
}
