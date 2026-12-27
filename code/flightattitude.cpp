/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "flightattitude.h"

#include "_rules.h"
#include "aircraft.h"
#include "airctype.h"
#include "bgfxbackend.h"
#include "flightdynamics.h"
#include "fly.h"
#include "globals.h"
#include "ion.h"
#include "object.h"
#include "renderinterp.h"
#include "rules.h"
#include "spawner.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>


namespace
{
	struct AttitudeEntry
	{
		ObjectClass const * Owner = nullptr;
		FlightDynamics::AttitudeResult Current{};
		float RecoilRad = 0.0f;
		double LastGameSec = -1.0;
		int LastSimFrame = -1;
		double LastFwdSpeedLep = 0.0;
		double HeldFwdAccelLep = 0.0;
		unsigned short LastFacing16 = 0;
		double HeldYawDelta16 = 0.0;
	};

	std::unordered_map<int, AttitudeEntry> _Entries;

	void Prune_Stale_Entries(void)
	{
		if (_Entries.size() <= 128) {
			return;
		}
		int const now = (int)Frame;
		for (auto it = _Entries.begin(); it != _Entries.end(); ) {
			if (now - it->second.LastSimFrame > 300 || now < it->second.LastSimFrame) {
				it = _Entries.erase(it);
			} else {
				++it;
			}
		}
	}

	FlightDynamics::CraftKind Classify_Craft(AircraftClass const & air)
	{
		if (air.Class == nullptr) {
			return(FlightDynamics::CraftKind::VTOL);
		}
		if (air.Class->IsHunterSeeker) {
			return(FlightDynamics::CraftKind::HunterSeeker);
		}
		if (air.Class->IsDropship) {
			return(FlightDynamics::CraftKind::Dropship);
		}
		if (air.Class->IsHTOL) {
			return(FlightDynamics::CraftKind::HTOL);
		}
		return(FlightDynamics::CraftKind::VTOL);
	}
}


void FlightAttitude::Note_Fire(ObjectClass const * object, float kick_rad)
{
	if (object == nullptr || kick_rad == 0.0f) {
		return;
	}
	if (Rule == nullptr || !Rule->IsFlightDynamics || Spawner_Frame_Checksum() || Backend_Get_Visual_Mode() == VISUAL_MODE_CLASSIC_1999) {
		return;
	}
	Prune_Stale_Entries();
	AttitudeEntry & entry = _Entries[object->ID];
	if (entry.Owner != object) {
		entry = AttitudeEntry{};
		entry.Owner = object;
		entry.LastSimFrame = (int)Frame;
	}
	entry.RecoilRad = std::clamp(entry.RecoilRad + kick_rad, -0.18f, 0.18f);
}


bool FlightAttitude::Compute_Pose(
	AircraftClass const & air,
	FlyLocomotionClass const & fly,
	float & out_pitch_rad,
	float & out_roll_rad)
{
	if (Spawner_Frame_Checksum() || Backend_Get_Visual_Mode() == VISUAL_MODE_CLASSIC_1999) {
		return(false);
	}
	if (!fly.Flight_Dynamics_Active()) {
		return(false);
	}
	if (air.Class == nullptr || air.Class->IsHunterSeeker) {
		return(false);
	}

	double const now_sec = RenderInterp::Game_Seconds();
	Prune_Stale_Entries();
	AttitudeEntry & entry = _Entries[air.ID];
	if (entry.Owner != &air || now_sec < entry.LastGameSec - 1.0) {
		entry = AttitudeEntry{};
		entry.Owner = &air;
		entry.LastGameSec = now_sec;
		entry.LastSimFrame = (int)Frame;
		entry.LastFacing16 = static_cast<unsigned short>(air.SecondaryFacing.Current().As_Int() & 0xFFFF);
	}

	float dt_sec = 0.0f;
	if (entry.LastGameSec >= 0.0) {
		dt_sec = static_cast<float>(std::clamp(now_sec - entry.LastGameSec, 0.0, 0.1));
	}
	entry.LastGameSec = now_sec;

	FlightDynamics::CraftKind const kind = Classify_Craft(air);
	bool const is_loaded = air.Has_Toted_Vehicle();
	unsigned short const facing16 = static_cast<unsigned short>(air.SecondaryFacing.Current().As_Int() & 0xFFFF);

	int fx_q12 = 0;
	int fy_q12 = 0;
	FlightDynamics::Heading_Unit_Q12(facing16, fx_q12, fy_q12);
	double const fwd_x = static_cast<double>(fx_q12) / FlightDynamics::Q12;
	double const fwd_y = static_cast<double>(fy_q12) / FlightDynamics::Q12;
	double const right_x = -fwd_y;
	double const right_y = fwd_x;

	double vx_lep = 0.0;
	double vy_lep = 0.0;
	double vz_lep = 0.0;
	if (fly.Has_Flight_Vel()) {
		vx_lep = static_cast<double>(fly.Vel_X_Q8()) / FlightDynamics::Q8;
		vy_lep = static_cast<double>(fly.Vel_Y_Q8()) / FlightDynamics::Q8;
		vz_lep = static_cast<double>(fly.Vel_Z_Q8()) / FlightDynamics::Q8;
	} else {
		double const speed = static_cast<double>(air.Class->MaxSpeed) * fly.Current_Speed_Frac();
		vx_lep = fwd_x * speed;
		vy_lep = fwd_y * speed;
	}

	double const fwd_speed = vx_lep * fwd_x + vy_lep * fwd_y;
	double const lat_speed = vx_lep * right_x + vy_lep * right_y;

	if (entry.LastSimFrame != (int)Frame) {
		entry.HeldFwdAccelLep = fwd_speed - entry.LastFwdSpeedLep;
		entry.HeldYawDelta16 = static_cast<double>(static_cast<short>(static_cast<unsigned short>(facing16 - entry.LastFacing16)));
		entry.LastSimFrame = (int)Frame;
		entry.LastFwdSpeedLep = fwd_speed;
		entry.LastFacing16 = facing16;
	}

	double yaw_delta16 = 0.0;
	double interp_speed = 0.0;
	if (!RenderInterp::Turn_Motion(&air, interp_speed, yaw_delta16)) {
		yaw_delta16 = entry.HeldYawDelta16;
	}

	double const fwd_accel = entry.HeldFwdAccelLep;

	FlightDynamics::AttitudeInput in{};
	in.Kind = kind;
	in.IsLanding = fly.Is_Landing_Now();
	in.IsTakingOff = fly.Is_Taking_Off_Now();
	in.IsLoaded = is_loaded;
	in.FwdSpeedLep = fwd_speed;
	in.LatSpeedLep = lat_speed;
	in.VertSpeedLep = vz_lep;
	in.FwdAccelLep = std::clamp(fwd_accel, -6.0, 6.0);
	in.YawDelta16 = yaw_delta16;
	in.MaxSpeedLep = std::max(1.0, static_cast<double>(air.Class->MaxSpeed));
	in.TypePitchRad = static_cast<float>(air.Class->PitchAngle);
	in.TypeRollRad = static_cast<float>(air.Class->RollAngle);
	in.WindGust01 = IonStormClass::Render_Wind_Storm();
	in.PhaseSec = now_sec + static_cast<double>(air.ID & 31) * 0.73;

	FlightDynamics::AttitudeResult const target = FlightDynamics::Compute_Target_Attitude(in);
	float const smooth_rate = (kind == FlightDynamics::CraftKind::HTOL) ? 7.5f : 6.0f;
	if (dt_sec > 0.0f) {
		entry.Current = FlightDynamics::Smooth_Attitude(entry.Current, target, dt_sec, smooth_rate);
		entry.RecoilRad *= std::exp(-14.0f * dt_sec);
		if (std::fabs(entry.RecoilRad) < 0.0005f) {
			entry.RecoilRad = 0.0f;
		}
	}

	out_pitch_rad = entry.Current.PitchRad - entry.RecoilRad;
	out_roll_rad = entry.Current.RollRad;
	return(true);
}


void FlightAttitude::Clear(void)
{
	_Entries.clear();
}
