/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "vehicleattitude.h"

#include "_map.h"
#include "_rules.h"
#include "bgfxbackend.h"
#include "cell.h"
#include "devoptions.h"
#include "globals.h"
#include "goptions.h"
#include "ilocos.h"
#include "ion.h"
#include "map.h"
#include "renderinterp.h"
#include "rules.h"
#include "spawner.h"
#include "unit.h"
#include "unittype.h"
#include "vehicledynamics.h"
#include "walkfeet.h"
#include "wheelturn.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>


namespace
{
	struct Entry
	{
		UnitClass const * Owner = nullptr;
		VehicleDynamics::SuspensionState State{};
		double LastGameSec = -1.0;
		int LastSimFrame = -1;
		double LastSpeedLep = 0.0;
		double HeldAccelLep = 0.0;
		unsigned short LastFacing16 = 0;
		double HeldYawDelta16 = 0.0;
		int LastRamp = 0;
		GpuMeshPose::WalkClock Legs;	// Of a machine on legs,
		bool Walks = false;				// and whether its springs have been told that it walks.
		bool Initialized = false;
	};

	std::unordered_map<int, Entry> _Entries;

	bool Attitude_Visuals_Allowed(void)
	{
		if (Spawner_Frame_Checksum()) {
			return(false);
		}
		if (!Options.SmoothTurning) {
			return(false);
		}
		// Allow disabling in Developer mode for clean side-by-side comparison.
		if (DevOptions.Enabled && !DevOptions.VehicleDynamics && (Rule == nullptr || !Rule->IsVehicleDynamics)) {
			return(false);
		}
		return(true);
	}

	void Prune_Stale_Entries(void)
	{
		if (_Entries.size() <= 256) {
			return;
		}
		int const now = static_cast<int>(Frame);
		for (auto it = _Entries.begin(); it != _Entries.end(); ) {
			if (now - it->second.LastSimFrame > 300 || now < it->second.LastSimFrame) {
				it = _Entries.erase(it);
			} else {
				++it;
			}
		}
	}

	VehicleDynamics::ChassisKind Classify_Chassis(UnitClass const & unit)
	{
		if (unit.Class == nullptr) {
			return(VehicleDynamics::ChassisKind::Tracked);
		}
		CLSID const loco = unit.Class->Locomotor;
		if (loco == CLSID_MotorcycleLocomotion) {
			return(VehicleDynamics::ChassisKind::Motorcycle);
		}
		if (loco == CLSID_WheeledLocomotion) {
			return(unit.Class->Weight >= 2.2f ? VehicleDynamics::ChassisKind::HeavyWheeled : VehicleDynamics::ChassisKind::LightWheeled);
		}
		if (loco == CLSID_HoverLocomotion) {
			return(VehicleDynamics::ChassisKind::Hover);
		}
		if (loco == CLSID_MechLocomotion) {
			return(VehicleDynamics::ChassisKind::Walker);
		}
		if (unit.Class->Speed == SPEED_WHEEL) {
			return(unit.Class->Weight >= 2.2f ? VehicleDynamics::ChassisKind::HeavyWheeled : VehicleDynamics::ChassisKind::LightWheeled);
		}
		return(VehicleDynamics::ChassisKind::Tracked);
	}

	VehicleDynamics::SurfaceKind Classify_Surface(UnitClass const & unit, int & out_wetness, int & out_snow)
	{
		out_wetness = 0;
		out_snow = 0;
		if (IonStormClass::Weather_Is_Active()) {
			out_wetness = IonStormClass::Sim_Wetness();
			out_snow = IonStormClass::Sim_Snow_Cover();
		}
		if (unit.IsOnBridge) {
			return(VehicleDynamics::SurfaceKind::Road);
		}
		CellClass const & cell = Map[unit.Get_Coord()];
		LandType const land = cell.Land_Type();
		if (land == LAND_ROAD || land == LAND_TUNNEL) {
			return(VehicleDynamics::SurfaceKind::Road);
		}
		if (land == LAND_ICE) {
			return(VehicleDynamics::SurfaceKind::Ice);
		}
		if (land == LAND_ROUGH || land == LAND_BEACH || land == LAND_WEEDS) {
			return(VehicleDynamics::SurfaceKind::Rough);
		}
		if (out_wetness > 250 || out_snow > 250) {
			return(VehicleDynamics::SurfaceKind::MudOrSnow);
		}
		return(VehicleDynamics::SurfaceKind::Clear);
	}
}


void VehicleAttitude::Note_Fire(UnitClass const * unit, DirType fire_dir, float weapon_damage)
{
	if (unit == nullptr || unit->Class == nullptr || !Attitude_Visuals_Allowed()) {
		return;
	}
	if (unit->Class->IsTrain || unit->Class->IsLimpetDrone || unit->Class->IsJellyfish
		|| unit->Class->IsSmallVisceroid || unit->Class->IsLargeVisceroid || unit->Class->HabitatTerms.IsLocked) {
		return;
	}

	Prune_Stale_Entries();
	Entry & entry = _Entries[unit->ID];
	if (entry.Owner != unit) {
		entry = Entry{};
		entry.Owner = unit;
		entry.LastSimFrame = static_cast<int>(Frame);
		entry.LastGameSec = RenderInterp::Game_Seconds();
		entry.LastFacing16 = static_cast<unsigned short>(unit->PrimaryFacing.Current().As_Int() & 0xFFFF);
		entry.LastRamp = Map[unit->Get_Coord()].Ramp;
		entry.Initialized = true;
	}

	VehicleDynamics::ChassisKind const chassis = Classify_Chassis(*unit);
	VehicleDynamics::SuspensionParams const params = VehicleDynamics::Suspension_For(chassis);

	float const weight = std::max(0.8f, static_cast<float>(unit->Class->Weight));
	float const dmg = std::clamp(weapon_damage, 10.0f, 350.0f);
	float const impulse = std::clamp((std::sqrt(dmg) * 0.24f / std::sqrt(weight)) * params.RecoilGain, 0.25f, 1.75f);

	uint16_t const body16 = static_cast<uint16_t>(unit->PrimaryFacing.Current().As_Int() & 0xFFFF);
	uint16_t const fire16 = static_cast<uint16_t>(fire_dir.As_Int() & 0xFFFF);

	float pitch_vel = 0.0f;
	float roll_vel = 0.0f;
	VehicleDynamics::Project_Recoil_Impulse(body16, fire16, impulse, pitch_vel, roll_vel);

	entry.State.PitchVel = std::clamp(entry.State.PitchVel + pitch_vel, -2.4f, 2.4f);
	entry.State.RollVel = std::clamp(entry.State.RollVel + roll_vel, -2.4f, 2.4f);
	entry.State.HeaveVel = std::clamp(entry.State.HeaveVel - impulse * 1.1f, -4.0f, 4.0f);
	entry.State.BarrelRecoilVox = std::clamp(std::max(entry.State.BarrelRecoilVox, 1.4f + std::min(1.6f, dmg / 90.0f)), 0.0f, 3.0f);
}


bool VehicleAttitude::Compute_Pose(UnitClass const & unit, Pose & out_pose)
{
	out_pose = Pose{};
	if (!Attitude_Visuals_Allowed() || unit.Class == nullptr) {
		return(false);
	}
	if (unit.Class->IsTrain || unit.Class->IsLimpetDrone || unit.Class->IsJellyfish
		|| unit.Class->IsSmallVisceroid || unit.Class->IsLargeVisceroid
		|| unit.Class->HabitatTerms.IsLocked || unit.Class->IsHunterSeeker) {
		return(false);
	}
	if (unit.IsFalling || unit.IsSinking || unit.CurrentTube >= 0 || unit.IsInLimbo || (unit.IsInTransport && unit.IsInLimbo)) {
		return(false);
	}
	bool const is_hover = (unit.Class->Locomotor == CLSID_HoverLocomotion);
	if (!is_hover && unit.HeightAGL > 0) {
		return(false);
	}

	double const now_sec = RenderInterp::Game_Seconds();
	Prune_Stale_Entries();
	Entry & entry = _Entries[unit.ID];
	if (entry.Owner != &unit || !entry.Initialized || now_sec < entry.LastGameSec - 1.0) {
		entry = Entry{};
		entry.Owner = &unit;
		entry.LastGameSec = now_sec;
		entry.LastSimFrame = static_cast<int>(Frame);
		entry.LastFacing16 = static_cast<unsigned short>(unit.PrimaryFacing.Current().As_Int() & 0xFFFF);
		entry.LastRamp = Map[unit.Get_Coord()].Ramp;
		entry.Initialized = true;
	}

	float dt_sec = 0.0f;
	if (entry.LastGameSec >= 0.0) {
		dt_sec = static_cast<float>(std::clamp(now_sec - entry.LastGameSec, 0.0, 0.1));
	}
	entry.LastGameSec = now_sec;

	VehicleDynamics::ChassisKind const chassis = Classify_Chassis(unit);
	int wetness = 0;
	int snow = 0;
	VehicleDynamics::SurfaceKind const surface = Classify_Surface(unit, wetness, snow);
	int const mu_q8 = VehicleDynamics::Surface_Friction_Q8(surface, wetness, snow);

	double max_speed = static_cast<double>(std::max(1, static_cast<int>(unit.Get_Max_Speed())));
	if (Is_Wheeled_Locomotion(unit.Class->Locomotor)) {
		max_speed = std::max(1.0, static_cast<double>(WheeledTurn::Car_Max_Step_Leptons(static_cast<int>(unit.Get_Max_Speed()))));
	}

	double speed_lep = 0.0;
	double yaw16 = 0.0;
	bool const has_interp_motion = RenderInterp::Turn_Motion(&unit, speed_lep, yaw16);
	if (!has_interp_motion) {
		speed_lep = static_cast<double>(unit.Locomotion != nullptr ? unit.Locomotion->Apparent_Speed() : 0);
	}

	unsigned short const facing16 = static_cast<unsigned short>(unit.PrimaryFacing.Current().As_Int() & 0xFFFF);
	int const ramp = unit.IsOnBridge ? 0 : Map[unit.Get_Coord()].Ramp;
	if (entry.LastSimFrame != static_cast<int>(Frame)) {
		entry.HeldAccelLep = speed_lep - entry.LastSpeedLep;
		entry.HeldYawDelta16 = static_cast<double>(static_cast<short>(static_cast<unsigned short>(facing16 - entry.LastFacing16)));
		// Inject a spring jounce when crossing onto or off a terrain slope crest.
		if (!is_hover && ramp != entry.LastRamp && speed_lep > 2.0) {
			float const crest_kick = std::clamp(static_cast<float>(speed_lep / max_speed) * 0.75f, 0.15f, 0.90f);
			entry.State.HeaveVel = std::clamp(entry.State.HeaveVel + crest_kick * 1.4f, -3.5f, 3.5f);
			entry.State.PitchVel = std::clamp(entry.State.PitchVel + (ramp == 0 ? 0.45f : -0.45f) * crest_kick, -1.8f, 1.8f);
		}
		entry.LastRamp = ramp;
		entry.LastSimFrame = static_cast<int>(Frame);
		entry.LastSpeedLep = speed_lep;
		entry.LastFacing16 = facing16;
	}
	if (!has_interp_motion) {
		yaw16 = entry.HeldYawDelta16;
	}

	VehicleDynamics::SuspensionInput in{};
	in.Chassis = chassis;
	in.Surface = surface;
	in.SurfaceMu01 = static_cast<float>(mu_q8) / static_cast<float>(VehicleDynamics::Q8);
	in.FwdSpeedLep = speed_lep;
	in.FwdAccelLep = std::clamp(entry.HeldAccelLep, -8.0, 8.0);
	in.YawDelta16 = yaw16;
	in.MaxSpeedLep = max_speed;
	in.IsReverse = unit.IsReverseDriving;
	in.IsPowered = (unit.Locomotion == nullptr || unit.Locomotion->Is_Powered() != 0);
	in.IsHoverResting = is_hover && (unit.HeightAGL <= 0);
	in.WindGust01 = IonStormClass::Render_Wind_Storm();
	in.PhaseSec = now_sec + static_cast<double>(unit.ID & 31) * 0.61;

	// A walker's springs hear only that it sets off or stops, and run on the clock (VehicleDynamics::Note_Walker).
	if (chassis == VehicleDynamics::ChassisKind::Walker) {
		GpuMeshPose::WalkMotion motion;
		RenderInterp::Stride_Motion(&unit, motion);
		bool const moving = unit.Locomotion != nullptr && unit.Locomotion->Is_Moving() != 0;
		VehicleDynamics::Note_Walker(entry.State, entry.Walks, moving && (motion.March > 0.0 || (entry.Walks && motion.Turn != 0.0)), in.IsReverse);
		in.FwdSpeedLep = entry.Walks ? max_speed : 0.0;
		in.FwdAccelLep = 0.0;
		in.YawDelta16 = 0.0;
		dt_sec = static_cast<float>(std::min(entry.Legs.Step(Spawner_Render_Clock_Ms(), now_sec), 100.0) / 1000.0) * VehicleDynamics::WALKER_SPRING_PACE;
	}

	VehicleDynamics::Step_Suspension(entry.State, in, dt_sec);

	// Deadzone settled micro-oscillations so stationary vehicles keep cached voxel poses.
	bool const active =
		std::fabs(entry.State.PitchRad) >= 0.0025f
		|| std::fabs(entry.State.RollRad) >= 0.0025f
		|| std::fabs(entry.State.HeaveVox) >= 0.06f
		|| std::fabs(entry.State.SlipYawRad) >= 0.004f
		|| entry.State.BarrelRecoilVox >= 0.05f;
	if (!active) {
		return(false);
	}

	out_pose.PitchRad = entry.State.PitchRad;
	// The formulas mean a tip to the left by a positive roll; whatever draws the pose turns about the length of the hull, which raises the left side.
	out_pose.RollRad = -entry.State.RollRad;
	out_pose.HeaveVox = entry.State.HeaveVox;
	out_pose.SlipYawRad = entry.State.SlipYawRad;
	out_pose.BarrelRecoilVox = entry.State.BarrelRecoilVox;
	out_pose.Active = true;
	return(true);
}


void VehicleAttitude::Forget(int id)
{
	_Entries.erase(id);
}


void VehicleAttitude::Clear(void)
{
	_Entries.clear();
}
