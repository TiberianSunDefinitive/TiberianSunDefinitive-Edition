/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "knockback.h"

#include "_map.h"
#include "_rules.h"
#include "anim.h"
#include "building.h"
#include "cell.h"
#include "classlist.h"
#include "crc.h"
#include "damagefx.h"
#include "foot.h"
#include "globals.h"
#include "ilocos.h"
#include "infantry.h"
#include "infantryphysicsfx.h"
#include "infatype.h"
#include "inline.h"
#include "ion.h"
#include "overlay.h"
#include "overtype.h"
#include "rules.h"
#include "savestream.h"
#include "shaderfx.h"
#include "sound.h"
#include "techno.h"
#include "tracker.h"
#include "voc.h"

#include "layer.hh"

#include <algorithm>
#include <cstdlib>


KnockbackLocomotionClass::KnockbackLocomotionClass(void) :
	BASECLASS(),
	State(),
	PeakZ(0),
	SourceHouse(-1),
	SourceID(-1),
	ResumeDest(COORD_NONE),
	GroundTouchHandled(false),
	Piggybacker(NULL)
{
}


KnockbackLocomotionClass::~KnockbackLocomotionClass(void)
{
}


void KnockbackLocomotionClass::Launch(InfantryPhysics::KnockbackState const & state, int source_house, int source_id, Coord const & resume_dest)
{
	State = state;
	State.Tick = 0;
	if (State.MaxTicks <= 0 || State.MaxTicks > InfantryPhysics::MAX_KNOCKBACK_TICKS) {
		State.MaxTicks = InfantryPhysics::MAX_KNOCKBACK_TICKS;
	}
	State.StartGroundZ = LinkedTo != NULL ? Map.Get_Height_GL(LinkedTo->PositionCoord) : 0;
	if (LinkedTo != NULL && LinkedTo->IsOnBridge) {
		State.StartGroundZ += BRIDGE_LEPTON_HEIGHT;
	}
	PeakZ = LinkedTo != NULL ? LinkedTo->PositionCoord.Z : 0;
	SourceHouse = source_house;
	SourceID = source_id;
	ResumeDest = resume_dest;
	GroundTouchHandled = false;

	if (LinkedTo != NULL) {
		LinkedTo->IsFiring = false;
		if (State.Mode == InfantryPhysics::MODE_NUDGE) {
			LinkedTo->PrimaryFacing.Set(DirType(static_cast<Dir256>(InfantryPhysics::Heading_Dir256(State.VxQ8, State.VyQ8))));
			LinkedTo->Set_Speed(1.0);
			if (LinkedTo->RTTI == RTTI_INFANTRY) {
				InfantryClass * inf = static_cast<InfantryClass *>(LinkedTo);
				if (!inf->Class->IsDoggie || inf->Class->DoControls[DO_WALK].Count > 0) {
					inf->Do_Action(inf->IsProne ? DO_CRAWL : DO_WALK, true);
				}
			}
		}
	}
}


void KnockbackLocomotionClass::Reimpulse(InfantryPhysics::KnockbackState const & state, int source_house, int source_id)
{
	// Never let a friendly nudge overwrite an active violent blast/impact launch.
	if (State.Mode != InfantryPhysics::MODE_NUDGE && state.Mode == InfantryPhysics::MODE_NUDGE) {
		return;
	}
	State.VxQ8 = state.VxQ8;
	State.VyQ8 = state.VyQ8;
	State.VzQ8 = std::max(State.VzQ8, state.VzQ8);
	State.RemX = 0;
	State.RemY = 0;
	State.RemZ = 0;
	State.Phase = state.Phase;
	State.Mode = state.Mode;
	State.SpinDir = state.SpinDir;
	State.Tick = 0;
	State.MaxTicks = std::clamp(state.MaxTicks > 0 ? state.MaxTicks : InfantryPhysics::MAX_KNOCKBACK_TICKS, 1, InfantryPhysics::MAX_KNOCKBACK_TICKS);
	State.StunFrames = std::max(State.StunFrames, state.StunFrames);
	GroundTouchHandled = false;
	if (source_id >= 0) {
		SourceHouse = source_house;
		SourceID = source_id;
	}
	if (LinkedTo != NULL) {
		if (LinkedTo->PositionCoord.Z > PeakZ) {
			PeakZ = LinkedTo->PositionCoord.Z;
		}
		if (State.Mode == InfantryPhysics::MODE_NUDGE) {
			LinkedTo->PrimaryFacing.Set(DirType(static_cast<Dir256>(InfantryPhysics::Heading_Dir256(State.VxQ8, State.VyQ8))));
		}
	}
}


TechnoClass * KnockbackLocomotionClass::Resolve_Source(void) const
{
	if (SourceID < 0) {
		return(NULL);
	}
	for (int i = 0; i < Technos.Count(); i++) {
		TechnoClass * tech = Technos[i];
		if (tech != NULL && tech->IsActive && !tech->IsInLimbo && tech->Fetch_ID() == SourceID) {
			return(tech);
		}
	}
	return(NULL);
}


boolean STDMETHODCALLTYPE KnockbackLocomotionClass::Is_Moving(void)
{
	return(State.Phase != InfantryPhysics::PHASE_DONE);
}


Coord STDMETHODCALLTYPE KnockbackLocomotionClass::Destination(void)
{
	return(ResumeDest != COORD_NONE ? ResumeDest : (LinkedTo != NULL ? LinkedTo->PositionCoord : COORD_NONE));
}


Coord STDMETHODCALLTYPE KnockbackLocomotionClass::Head_To_Coord(void)
{
	return(LinkedTo != NULL ? LinkedTo->PositionCoord : COORD_NONE);
}


void STDMETHODCALLTYPE KnockbackLocomotionClass::Move_To(Coord to)
{
	ResumeDest = to;
	if (to == COORD_NONE && Piggybacker != NULL) {
		Piggybacker->Stop_Moving();
	}
}


void STDMETHODCALLTYPE KnockbackLocomotionClass::Stop_Moving(void)
{
	ResumeDest = COORD_NONE;
	if (Piggybacker != NULL) {
		Piggybacker->Stop_Moving();
	}
}


boolean STDMETHODCALLTYPE KnockbackLocomotionClass::Power_On(void)
{
	if (Piggybacker != NULL) {
		Piggybacker->Power_On();
	}
	return(BASECLASS::Power_On());
}


boolean STDMETHODCALLTYPE KnockbackLocomotionClass::Power_Off(void)
{
	if (Piggybacker != NULL) {
		Piggybacker->Power_Off();
	}
	return(BASECLASS::Power_Off());
}


static bool Is_Wall_Or_Solid_Blocker(CellClass const & cell, bool on_bridge)
{
	if (BuildingClass const * bldg = cell.Cell_Building()) {
		if (!bldg->Class->IsInvisibleInGame) {
			if (bldg->Class->IsGate && bldg->Is_Gate_Open()) {
				return(false);
			}
			return(true);
		}
	}
	if (!on_bridge && cell.Overlay != OVERLAY_NONE && OverlayTypes[cell.Overlay]->IsWall) {
		return(true);
	}
	if (cell.Flag.Occupy.Monolith) {
		return(true);
	}
	return(false);
}


static bool Is_Current_Spot_Free(FootClass const & foot)
{
	Cell const c = foot.PositionCoord.As_Cell();
	if (!Map.In_Radar(c)) {
		return(false);
	}
	CellClass const & cell = Map[c];
	bool const bridge = foot.IsOnBridge && cell.IsUnderBridge;
	if (Is_Wall_Or_Solid_Blocker(cell, bridge)) {
		return(false);
	}
	if (!bridge && cell.Land_Type() == LAND_WATER && foot.TClass->Speed != SPEED_FLOAT) {
		return(false);
	}
	unsigned char const occ = bridge ? cell.BridgeFlag.Composite : cell.Flag.Composite;
	if (occ & 0x20) {
		return(false);
	}
	int const spot_idx = CellClass::Spot_Index(foot.PositionCoord);
	return((occ & (1u << spot_idx)) == 0);
}


static int Surface_Ground_Z(Cell const & cell, Coord const & at, bool on_bridge)
{
	int ground_z = Map.Get_Height_GL(at);
	if (on_bridge && Map[cell].IsUnderBridge) {
		ground_z += BRIDGE_LEPTON_HEIGHT;
	}
	return(ground_z);
}


void KnockbackLocomotionClass::Handle_Ground_Touch(int ground_z, Cell const & cur_cell)
{
	if (GroundTouchHandled || LinkedTo == NULL) {
		return;
	}
	GroundTouchHandled = true;

	int const drop = PeakZ - ground_z;
	if (State.Mode != InfantryPhysics::MODE_NUDGE && drop >= 2 * LEVEL_LEPTON_H) {
		int fall_dmg = InfantryPhysics::Compute_Fall_Damage(drop, LEVEL_LEPTON_H, LinkedTo->TClass->MaxStrength);
		if (fall_dmg > 0) {
			ShaderFX::HitInfo const fx_hit = ShaderFX::Hit_Prepare(*LinkedTo, LinkedTo->PositionCoord);
			LinkedTo->Take_Damage(fall_dmg, 0, Rule->C4Warhead, Resolve_Source(), true);
			if (!Is_Still_Owned() || LinkedTo == NULL || !LinkedTo->IsActive || LinkedTo->Strength <= 0) {
				ShaderFX::Object_Hit(fx_hit, fall_dmg, nullptr, true);
				DamageFX::Object_Hit(fx_hit, nullptr, fall_dmg, nullptr, true);
				return;
			}
		}
	}

	if (!LinkedTo->IsOnBridge && Map[cur_cell].Land_Type() == LAND_WATER && LinkedTo->TClass->Speed != SPEED_FLOAT) {
		Coord const splash_at = LinkedTo->PositionCoord;
		static VocType const splash_vocs[3] = { VOC_SSPLASH1, VOC_SSPLASH2, VOC_SSPLASH3 };
		unsigned const sidx = (static_cast<unsigned>(Frame) * 19u + static_cast<unsigned>(LinkedTo->Fetch_ID()) * 13u + static_cast<unsigned>(splash_at.X) + static_cast<unsigned>(splash_at.Y)) % 3u;
		Sound_Effect(splash_vocs[sidx], splash_at);
		if (Rule->Wake != NULL) {
			new AnimClass(Rule->Wake, splash_at);
		}
		if (Rule->SplashList.Count() > 0) {
			new AnimClass(Rule->SplashList.Pick(0), splash_at + Coord(0, 0, 3));
		}
		int drown_dmg = LinkedTo->Strength;
		// Drawing only: his body, if this kills him. He is deleted later, and can still be read.
		InfantryClass const * const soldier = (LinkedTo->RTTI == RTTI_INFANTRY) ? static_cast<InfantryClass const *>(LinkedTo) : NULL;
		int const body_vx = State.VxQ8 / 2;
		int const body_vy = State.VyQ8 / 2;
		LinkedTo->Take_Damage(drown_dmg, 0, Rule->C4Warhead, Resolve_Source(), true);
		if (soldier != NULL && soldier->Strength <= 0) {
			InfantryPhysicsFX::Spawn_Corpse(*soldier, body_vx, body_vy, 0, false, false);
		}
	}
}


boolean STDMETHODCALLTYPE KnockbackLocomotionClass::Process(void)
{
	if (LinkedTo == NULL || State.Phase == InfantryPhysics::PHASE_DONE) {
		return(false);
	}
	LocomotorHold hold(this);

	Coord const cur = LinkedTo->PositionCoord;
	if (cur.Z > PeakZ) {
		PeakZ = cur.Z;
	}
	Cell const cur_cell = cur.As_Cell();
	CellClass const & cptr = Map[cur_cell];

	InfantryPhysics::StepTerrain terrain;
	terrain.GroundZ = Surface_Ground_Z(cur_cell, cur, LinkedTo->IsOnBridge);
	terrain.IsIce = (!LinkedTo->IsOnBridge && cptr.Land_Type() == LAND_ICE);
	terrain.WetOrSnow01024 = LinkedTo->IsOnBridge ? 0 : std::max(IonStormClass::Sim_Wetness(), IonStormClass::Sim_Snow_Cover());
	terrain.Ramp = LinkedTo->IsOnBridge ? 0 : cptr.Ramp;

	InfantryPhysics::StepResult const step = InfantryPhysics::Step_Knockback_Tick(State, cur.X, cur.Y, cur.Z, terrain);
	Coord next_coord(step.NewX, step.NewY, step.NewZ);
	Cell const next_cell = next_coord.As_Cell();

	if (next_cell != cur_cell) {
		if (!Map.In_Radar(next_cell)) {
			next_coord = Coord(cur.X, cur.Y, std::max(step.NewZ, terrain.GroundZ));
			State.VxQ8 = 0;
			State.VyQ8 = 0;
			State.Phase = InfantryPhysics::PHASE_DONE;
		} else {
			CellClass const & ncptr = Map[next_cell];
			bool next_bridge = LinkedTo->IsOnBridge && ncptr.IsUnderBridge;
			int const next_ground_z = Surface_Ground_Z(next_cell, next_coord, next_bridge);
			bool const nudge_hazard = (State.Mode == InfantryPhysics::MODE_NUDGE)
				&& ((!next_bridge && ncptr.Land_Type() == LAND_WATER && LinkedTo->TClass->Speed != SPEED_FLOAT)
					|| (next_ground_z + LEVEL_LEPTON_H < terrain.GroundZ));
			bool const blocked = Is_Wall_Or_Solid_Blocker(ncptr, next_bridge)
				|| (next_ground_z > next_coord.Z + LEVEL_LEPTON_H)
				|| nudge_hazard;
			if (blocked) {
				if (State.Mode != InfantryPhysics::MODE_NUDGE) {
					bool const is_cyborg = LinkedTo->RTTI == RTTI_INFANTRY && static_cast<InfantryClass const *>(LinkedTo)->Class->IsCyborg;
					bool const is_dog = LinkedTo->RTTI == RTTI_INFANTRY && static_cast<InfantryClass const *>(LinkedTo)->Class->IsDoggie;
					InfantryPhysics::InfantryResist const resist = InfantryPhysics::Infantry_Mass_And_Resist(LinkedTo->TClass->MaxStrength, is_cyborg, is_dog);
					int slam_dmg = InfantryPhysics::Compute_Wall_Slam_Damage(step.HorizSpeedQ8, State.Mode, resist.DamagePermille);
					if (slam_dmg > 0) {
						ShaderFX::HitInfo const fx_hit = ShaderFX::Hit_Prepare(*LinkedTo, next_coord);
						InfantryClass const * const soldier = (LinkedTo->RTTI == RTTI_INFANTRY) ? static_cast<InfantryClass const *>(LinkedTo) : NULL;
						int const body_vx = -State.VxQ8 / 3;
						int const body_vy = -State.VyQ8 / 3;
						LinkedTo->Take_Damage(slam_dmg, 0, Rule->C4Warhead, Resolve_Source(), true);
						if (soldier != NULL && soldier->Strength <= 0) {
							InfantryPhysicsFX::Spawn_Corpse(*soldier, body_vx, body_vy, 2 * InfantryPhysics::Q8, false, !is_cyborg);
						}
						if (!Is_Still_Owned() || LinkedTo == NULL || !LinkedTo->IsActive || LinkedTo->Strength <= 0) {
							ShaderFX::Object_Hit(fx_hit, slam_dmg, nullptr, true);
							DamageFX::Object_Hit(fx_hit, nullptr, slam_dmg, nullptr, true);
							return(false);
						}
					}
				}
				next_coord = Coord(cur.X, cur.Y, terrain.GroundZ);
				State.VxQ8 = 0;
				State.VyQ8 = 0;
				State.VzQ8 = 0;
				State.Phase = InfantryPhysics::PHASE_DONE;
			} else {
				LinkedTo->Mark(MARK_UP);
				LinkedTo->PositionCoord = next_coord;
				if (LinkedTo->IsOnBridge && !ncptr.IsUnderBridge) {
					LinkedTo->IsOnBridge = false;
					GroundTouchHandled = false;
				}
				if (next_ground_z + LEVEL_LEPTON_H < next_coord.Z) {
					State.Phase = InfantryPhysics::PHASE_AIR;
					GroundTouchHandled = false;
					if (State.Tick >= State.MaxTicks - 2) {
						State.MaxTicks = std::min(State.MaxTicks + 24, InfantryPhysics::MAX_EXTENDED_KNOCKBACK_TICKS);
					}
				}
				LinkedTo->Mark(MARK_DOWN);
				if (!Is_Still_Owned() || LinkedTo == NULL || !LinkedTo->IsActive) {
					return(false);
				}
			}
		}
	}

	if (next_coord != LinkedTo->PositionCoord) {
		bool const down = LinkedTo->IsDown;
		LinkedTo->IsDown = false;
		LinkedTo->PositionCoord = next_coord;
		LinkedTo->IsDown = down;
	}
	if (next_coord.Z > PeakZ) {
		PeakZ = next_coord.Z;
	}

	Cell const final_cell = LinkedTo->PositionCoord.As_Cell();
	int const final_ground = Surface_Ground_Z(final_cell, LinkedTo->PositionCoord, LinkedTo->IsOnBridge);
	if (State.Phase == InfantryPhysics::PHASE_DONE && LinkedTo->PositionCoord.Z > final_ground) {
		if (State.Tick < InfantryPhysics::MAX_EXTENDED_KNOCKBACK_TICKS) {
			State.Phase = InfantryPhysics::PHASE_AIR;
			if (State.Tick >= State.MaxTicks - 2) {
				State.MaxTicks = std::min(State.MaxTicks + 24, InfantryPhysics::MAX_EXTENDED_KNOCKBACK_TICKS);
			}
		} else {
			bool const down = LinkedTo->IsDown;
			LinkedTo->IsDown = false;
			Coord clamped = LinkedTo->PositionCoord;
			clamped.Z = final_ground;
			LinkedTo->PositionCoord = clamped;
			LinkedTo->IsDown = down;
		}
	}
	if ((step.TouchedGround || State.Phase == InfantryPhysics::PHASE_DONE) && LinkedTo->PositionCoord.Z <= final_ground) {
		Handle_Ground_Touch(final_ground, final_cell);
		if (!Is_Still_Owned() || LinkedTo == NULL || !LinkedTo->IsActive || LinkedTo->Strength <= 0) {
			return(false);
		}
	}

	if (State.Phase == InfantryPhysics::PHASE_DONE && LinkedTo->PositionCoord.Z <= final_ground) {
		if (!Is_Current_Spot_Free(*LinkedTo) && State.Tick < InfantryPhysics::MAX_EXTENDED_KNOCKBACK_TICKS) {
			Coord const goal = Find_Landing_Spot(final_cell);
			int const gdx = goal.X - LinkedTo->PositionCoord.X;
			int const gdy = goal.Y - LinkedTo->PositionCoord.Y;
			int const gdist = InfantryPhysics::Isqrt(int64_t(gdx) * gdx + int64_t(gdy) * gdy);
			if (goal != COORD_NONE && gdist > 14) {
				int nx = 0;
				int ny = 0;
				InfantryPhysics::Normalize_Q12(gdx, gdy, LinkedTo->PrimaryFacing.Current().As_Dir256(), nx, ny);
				int const glide_q8 = 9 * InfantryPhysics::Q8;
				State.VxQ8 = static_cast<int>((int64_t(nx) * glide_q8) / InfantryPhysics::Q12);
				State.VyQ8 = static_cast<int>((int64_t(ny) * glide_q8) / InfantryPhysics::Q12);
				State.VzQ8 = 0;
				State.Phase = InfantryPhysics::PHASE_SLIDE;
				if (State.Tick >= State.MaxTicks - 1) {
					State.MaxTicks = std::min(State.Tick + 12, InfantryPhysics::MAX_EXTENDED_KNOCKBACK_TICKS);
				}
				if (State.Mode == InfantryPhysics::MODE_NUDGE) {
					LinkedTo->PrimaryFacing.Set(DirType(static_cast<Dir256>(InfantryPhysics::Heading_Dir256(State.VxQ8, State.VyQ8))));
				}
			}
		}
		if (State.Phase == InfantryPhysics::PHASE_DONE) {
			Land();
		}
	}
	return(State.Phase != InfantryPhysics::PHASE_DONE);
}


Coord KnockbackLocomotionClass::Find_Landing_Spot(Cell const & start_cell) const
{
	if (LinkedTo == NULL) {
		return(COORD_NONE);
	}
	if (Is_Current_Spot_Free(*LinkedTo)) {
		return(LinkedTo->PositionCoord);
	}
	CellClass const & start = Map[start_cell];
	bool const bridge = LinkedTo->IsOnBridge && start.IsUnderBridge;
	unsigned char const start_occ = bridge ? start.BridgeFlag.Composite : start.Flag.Composite;
	Coord spot = start.Closest_Free_Spot(LinkedTo->PositionCoord, false, bridge);
	if (spot != COORD_NONE && (start_occ & 0x20) == 0 && start.Cell_Building() == NULL) {
		return(spot);
	}

	int fx = 0;
	int fy = 0;
	InfantryPhysics::Heading_Unit_Q12(LinkedTo->PrimaryFacing.Current().As_Dir256(), fx, fy);
	struct DirChoice
	{
		FacingType Face;
		int Dot;
	};
	DirChoice order[FACING_COUNT];
	for (int f = FACING_FIRST; f < FACING_COUNT; f++) {
		int dfx = 0;
		int dfy = 0;
		InfantryPhysics::Heading_Unit_Q12(f * 32, dfx, dfy);
		order[f] = DirChoice{ static_cast<FacingType>(f), dfx * fx + dfy * fy };
	}
	std::sort(order, order + FACING_COUNT, [](DirChoice const & a, DirChoice const & b) {
		return(a.Dot > b.Dot || (a.Dot == b.Dot && a.Face < b.Face));
	});

	int const base_height = start.Height;
	for (int i = 0; i < FACING_COUNT; i++) {
		Cell const next = Adjacent_Cell(start_cell, order[i].Face);
		if (!Map.In_Radar(next)) {
			continue;
		}
		CellClass const & ncptr = Map[next];
		bool const next_bridge = bridge && ncptr.IsUnderBridge;
		unsigned char const nocc = next_bridge ? ncptr.BridgeFlag.Composite : ncptr.Flag.Composite;
		if ((nocc & 0x20) != 0) {
			continue;
		}
		if (!next_bridge && std::abs(ncptr.Height - base_height) > 1) {
			continue;
		}
		if (Is_Wall_Or_Solid_Blocker(ncptr, next_bridge) || (!next_bridge && ncptr.Land_Type() == LAND_WATER && LinkedTo->TClass->Speed != SPEED_FLOAT)) {
			continue;
		}
		Coord const alt = ncptr.Closest_Free_Spot(ncptr.Cell_Coord(), false, next_bridge);
		if (alt != COORD_NONE) {
			return(alt);
		}
	}
	return(start.Closest_Free_Spot(LinkedTo->PositionCoord, true, bridge));
}


void KnockbackLocomotionClass::Land(void)
{
	if (LinkedTo == NULL) {
		return;
	}
	Cell const cur_cell = LinkedTo->PositionCoord.As_Cell();
	Coord spot = Find_Landing_Spot(cur_cell);
	if (spot == COORD_NONE) {
		spot = LinkedTo->PositionCoord;
	}
	bool const bridge = LinkedTo->IsOnBridge && Map[spot.As_Cell()].IsUnderBridge;
	spot.Z = Map.Get_Height_GL(spot) + (bridge ? BRIDGE_LEPTON_HEIGHT : 0);

	if (spot.As_Cell() != cur_cell) {
		LinkedTo->Mark(MARK_UP);
		LinkedTo->PositionCoord = spot;
		LinkedTo->IsOnBridge = bridge;
		LinkedTo->Mark(MARK_DOWN);
	} else {
		LinkedTo->Clear_Occupy_Bit(LinkedTo->PositionCoord);
		bool const down = LinkedTo->IsDown;
		LinkedTo->IsDown = false;
		LinkedTo->PositionCoord = spot;
		LinkedTo->IsOnBridge = bridge;
		LinkedTo->IsDown = down;
	}

	LinkedTo->Set_Occupy_Bit(LinkedTo->PositionCoord);
	LinkedTo->Path[0] = FACING_NONE;
	LinkedTo->PathDelay = 0;

	if (ResumeDest != COORD_NONE && Piggybacker != NULL) {
		int const saved_stun = LinkedTo->StunDuration;
		LinkedTo->StunDuration = 0;
		Piggybacker->Move_To(ResumeDest);
		LinkedTo->StunDuration = saved_stun;
	}

	if (State.Mode == InfantryPhysics::MODE_NUDGE) {
		if (ResumeDest == COORD_NONE || Piggybacker == NULL) {
			LinkedTo->Set_Speed(0.0);
			if (LinkedTo->RTTI == RTTI_INFANTRY) {
				InfantryClass * inf = static_cast<InfantryClass *>(LinkedTo);
				inf->Do_Action(inf->IsProne ? DO_PRONE : DO_STAND_READY, true);
			}
		}
	} else {
		if (ResumeDest == COORD_NONE) {
			LinkedTo->Set_Speed(0.0);
		}
		LinkedTo->StunDuration = std::max(static_cast<int>(LinkedTo->StunDuration), State.StunFrames);
		if (LinkedTo->RTTI == RTTI_INFANTRY) {
			InfantryClass * inf = static_cast<InfantryClass *>(LinkedTo);
			if (!inf->Class->IsDoggie && !inf->Class->IsFearless && !inf->Has_Ability(ABILITY_FEARLESS)
				&& inf->Class->DoControls[DO_PRONE].Count > 0) {
				inf->IsProne = true;
				inf->Fear = std::max(inf->Fear, FEAR_SCARED);
				inf->Do_Action(DO_PRONE, true);
			}
		}
	}
}


LayerType STDMETHODCALLTYPE KnockbackLocomotionClass::In_Which_Layer(void)
{
	return(LAYER_GROUND);
}


int STDMETHODCALLTYPE KnockbackLocomotionClass::Apparent_Speed(void)
{
	return(InfantryPhysics::Isqrt(int64_t(State.VxQ8) * int64_t(State.VxQ8) + int64_t(State.VyQ8) * int64_t(State.VyQ8)) / InfantryPhysics::Q8);
}


HRESULT STDMETHODCALLTYPE KnockbackLocomotionClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_KnockbackLocomotion;
	return(S_OK);
}


void KnockbackLocomotionClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(State.VxQ8);
	stream.Serialize(State.VyQ8);
	stream.Serialize(State.VzQ8);
	stream.Serialize(State.RemX);
	stream.Serialize(State.RemY);
	stream.Serialize(State.RemZ);
	stream.Serialize(State.Phase);
	stream.Serialize(State.Mode);
	stream.Serialize(State.SpinDir);
	stream.Serialize(State.Tick);
	stream.Serialize(State.MaxTicks);
	stream.Serialize(State.StunFrames);
	stream.Serialize(State.StartGroundZ);
	stream.Serialize(PeakZ);
	stream.Serialize(SourceHouse);
	stream.Serialize(SourceID);
	stream.Serialize(ResumeDest);
	stream.Serialize(GroundTouchHandled);

	bool haspiggy = (Piggybacker != NULL);
	stream.Serialize(haspiggy);

	if (haspiggy) {
		if (stream.Is_Saving()) {
			IPersistStreamPtr persist(Piggybacker);
			OleSaveToStream(persist, stream.Get_Stream());
		} else {
			if (FAILED(Load_Object(stream.Get_Stream(), IID_ILocomotion, (LPVOID *)&Piggybacker))) {
				stream.Fail();
			}
		}
	}
}


void KnockbackLocomotionClass::Compute_CRC(CRCEngine & crc) const
{
	crc(State.VxQ8);
	crc(State.VyQ8);
	crc(State.VzQ8);
	crc(State.RemX);
	crc(State.RemY);
	crc(State.RemZ);
	crc(State.Phase);
	crc(State.Mode);
	crc(State.SpinDir);
	crc(State.Tick);
	crc(State.MaxTicks);
	crc(State.StunFrames);
	crc(State.StartGroundZ);
	crc(PeakZ);
	crc(SourceHouse);
	crc(SourceID);
	crc(ResumeDest.X);
	crc(ResumeDest.Y);
	crc(ResumeDest.Z);
	crc(GroundTouchHandled);
}


HRESULT STDMETHODCALLTYPE KnockbackLocomotionClass::Begin_Piggyback(ILocomotion * pointer)
{
	if (pointer == NULL) {
		return(E_POINTER);
	}
	if (Piggybacker == NULL) {
		Piggybacker = pointer;
		return(S_OK);
	}
	return(E_FAIL);
}


HRESULT STDMETHODCALLTYPE KnockbackLocomotionClass::End_Piggyback(ILocomotion ** pointer)
{
	if (pointer == NULL) {
		return(E_POINTER);
	}
	if (Piggybacker != NULL) {
		*pointer = Piggybacker;
		Piggybacker.Detach();
		return(S_OK);
	}
	return(S_FALSE);
}


boolean STDMETHODCALLTYPE KnockbackLocomotionClass::Is_Ok_To_End(void)
{
	return(State.Phase == InfantryPhysics::PHASE_DONE && Piggybacker != NULL);
}


HRESULT STDMETHODCALLTYPE KnockbackLocomotionClass::Piggyback_CLSID(GUID * classid)
{
	if (classid == NULL) {
		return(E_POINTER);
	}
	IPersistPtr ptr = Piggybacker != NULL ? IPersistPtr(Piggybacker) : IPersistPtr(this);
	if (ptr == NULL) {
		return(E_FAIL);
	}
	return(ptr->GetClassID(classid));
}


HRESULT STDMETHODCALLTYPE KnockbackLocomotionClass::QueryInterface(REFIID riid, LPVOID * ppvObject)
{
	HRESULT result = BASECLASS::QueryInterface(riid, ppvObject);

	if (result == E_NOINTERFACE) {
		if (riid == IID_IPiggyback) {
			*ppvObject = (IPiggyback *)this;
		}
		if (*ppvObject == NULL) {
			result = E_NOINTERFACE;
		} else {
			AddRef();
			result = S_OK;
		}
	}
	return(result);
}
