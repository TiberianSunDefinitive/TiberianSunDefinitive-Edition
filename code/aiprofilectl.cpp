/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "aiprofilectl.h"

#include "_map.h"
#include "_rules.h"
#include "_warhead.h"
#include "aidefend.h"
#include "aifix.h"
#include "aiknowctl.h"
#include "ailearn.h"
#include "ailog.h"
#include "aimemory.h"
#include "aisearchctl.h"
#include "aitrig.h"
#include "aivision.h"
#include "aircraft.h"
#include "airctype.h"
#include "building.h"
#include "builtype.h"
#include "bullettype.h"
#include "cell.h"
#include "cheats.h"
#include "computerlevel.h"
#include "foot.h"
#include "gamemode.h"
#include "globals.h"
#include "goptions.h"
#include "horde.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "ini.h"
#include "map.h"
#include "options.h"
#include "overtype.h"
#include "profile.h"
#include "rules.h"
#include "scenario.h"
#include "session.h"
#include "spawner.h"
#include "super.hh"
#include "taskforc.h"
#include "teamtype.h"
#include "techno.h"
#include "techtype.h"
#include "unit.h"
#include "unittype.h"
#include "warhead.h"
#include "weapon.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>


/*
 * Stage 8 (profile-2440): Commander profiles.
 * - Pre-match (Match_Start): names the computers of every skirmish and network match after commanders. Reads
 *   COMMANDERS.INI once if armed from skirmish setup and all single-player standard skirmish guards pass; writes
 *   whole-number Expectations, MatchId, and commander identity into each participating hostile "new" computer house's
 *   AIMemory PROF record.
 * - In-match (House_AI, Note_Kill, Pick_Weight): reads and writes PROF only (never disk, Options, wall clock, or
 *   PlayerPtr). Whole-number arithmetic, 0 random draws, fixed array order.
 * - Post-match (Match_End): pools what participating new computer houses saw of the human player and updates
 *   COMMANDERS.INI once when Frame >= Rule->Profile.MinFrames and MatchId has not been counted before.
 */
namespace
{
	constexpr int TICK = 15;
	constexpr int WATCH_PERIOD = 120;

	struct HouseState
	{
		AIProfile::HouseMemory Mem;
		uint32_t Digest = 0;
		bool Dirty = false;
		// Log-only throttle state (channels 16-19 conceptually; never consulted by simulation decisions).
		int LastWatchLogFrame = -9999;
		int LastNudgeLogFrame = -9999;
	};

	HouseState States[AIVision::HOUSE_SLOTS];

	// Armed by the skirmish setup's seating and the tour's (WDT_Seat_Bots); consumed at the start of the scenario.
	bool ArmedFromSetup = false;
	int ArmedPlayerSideChoice = AIProfile::SIDE_UNKNOWN_IDX;
	std::vector<int> ArmedComputerChoices;

	// Armed exclusively by Load_Recording_Values when playing back a skirmish recording.
	bool ArmedFromPlayback = false;
	std::vector<ReplayMeta::ProfileSeatData> ArmedPlaybackSeats;

	// Plain-English moment line prepared by Match_End for ScoreScreenClass.
	std::string PendingScoreNote;

	struct TriggerTraits
	{
		bool Done = false;
		bool HitsAir = false;
		bool HitsGround = false;
		bool AntiArmour = false;
		bool AntiInfantry = false;
	};
	std::vector<TriggerTraits> TraitsCache;

	HouseState * State_Of(HouseClass const * house)
	{
		if (house == NULL) {
			return(NULL);
		}
		int const slot = (int)house->HeapID;
		return(slot >= 0 && slot < AIVision::HOUSE_SLOTS ? &States[slot] : NULL);
	}

	AIProfile::HouseMemory & Edit(HouseState & state)
	{
		state.Dirty = true;
		return(state.Mem);
	}

	AIProfile::Values Values_Now(void)
	{
		if (Rule == NULL) {
			return(AIProfile::Values{});
		}
		AIProfile::Values v = Rule->Profile;
		v.MinFrames = std::max(1, v.MinFrames);
		v.EarlyRaidFrames = std::max(1, v.EarlyRaidFrames);
		v.BaseAttackCells = std::max(4, v.BaseAttackCells);
		v.AttackGapFrames = std::max(TICK, v.AttackGapFrames);
		v.LargeAttackUnits = std::max(1, v.LargeAttackUnits);
		v.LargeAttackWorth = std::max(100, v.LargeAttackWorth);
		v.Influence1 = std::clamp(v.Influence1, 0, AIProfile::INFLUENCE_CAP);
		v.Influence2 = std::clamp(v.Influence2, 0, AIProfile::INFLUENCE_CAP);
		v.Influence3 = std::clamp(v.Influence3, 0, AIProfile::INFLUENCE_CAP);
		for (int i = 0; i < 3; i++) {
			v.LevelScale[i] = std::clamp(v.LevelScale[i], 0, 100);
		}
		v.EarlyRushMin = std::max(1, v.EarlyRushMin);
		v.BiasPct = std::clamp(v.BiasPct, 1, 100);
		v.SpecialPct = std::clamp(v.SpecialPct, 1, 100);
		v.ApproachPct = std::clamp(v.ApproachPct, 1, 100);
		v.WatchCells = std::clamp(v.WatchCells, 2, 16);
		v.FadeSightings = std::max(1, v.FadeSightings);
		return(v);
	}

	int Side_Of_House(HouseClass const * house)
	{
		if (house == NULL || house->Class == NULL) {
			return(AIProfile::SIDE_UNKNOWN_IDX);
		}
		if (house->ActLike == HOUSE_BAD || house->Class->House == HOUSE_BAD || house->Class->Side == SIDE_NOD || _stricmp(house->Class->IniName, "Nod") == 0) {
			return(AIProfile::SIDE_NOD_IDX);
		}
		return(AIProfile::SIDE_GDI_IDX);
	}

	bool Breathing(TechnoClass const * techno)
	{
		return(techno != NULL && techno->IsActive && !techno->IsInLimbo && techno->Strength > 0);
	}

	Cell Cell_Of(TechnoClass const * techno)
	{
		return(techno->Center_Coord().As_Cell());
	}

	bool Home_Of(HouseClass const * house, Cell & home)
	{
		if (AISearchControl::Home_Cell(house, home)) {
			return(true);
		}
		home = house->Center.As_Cell();
		return(home.X > 0 || home.Y > 0);
	}

	bool Is_Major_Superweapon(SuperWeaponType sw)
	{
		return(sw == SUPER_MULTI_MISSILE
			|| sw == SUPER_EM_PULSE
			|| sw == SUPER_FIRESTORM
			|| sw == SUPER_ION_CANNON
			|| sw == SUPER_CHEM_MISSILE);
	}

	bool Is_Artillery_Unit(UnitTypeClass const * utype)
	{
		if (utype == NULL) {
			return(false);
		}
		if (utype->DeploysInto != NULL && (utype->DeploysInto->IsArtillary || utype->DeploysInto->IsICBMLauncher)) {
			return(true);
		}
		WeaponDataStruct const * wdata = utype->Get_Weapon(0);
		WeaponTypeClass const * primary = wdata != NULL ? wdata->Weapon : NULL;
		return(primary != NULL && primary->Range >= 10 * CELL_LEPTON_W);
	}

	void Read_Habit_Section(INIClass const & ini, char const * section, AIProfile::HabitRecord & h)
	{
		h = AIProfile::HabitRecord{};
		if (!ini.Is_Present(section)) {
			return;
		}
		h.Matches = std::max(0, ini.Get_Int(section, "Matches", 0));
		h.FirstAttackMin = ini.Get_Int(section, "FirstAttackMin", -1);
		h.FirstLargeAttackMin = ini.Get_Int(section, "FirstLargeAttackMin", -1);
		h.AttacksPer10MinX10 = std::max(0, ini.Get_Int(section, "AttacksPer10MinX10", 0));
		h.InfantryPct = std::clamp(ini.Get_Int(section, "InfantryPct", 0), 0, 100);
		h.VehiclePct = std::clamp(ini.Get_Int(section, "VehiclePct", 0), 0, 100);
		h.AircraftPct = std::clamp(ini.Get_Int(section, "AircraftPct", 0), 0, 100);
		h.ArtilleryPct = std::clamp(ini.Get_Int(section, "ArtilleryPct", 0), 0, 100);
		h.StealthPct = std::clamp(ini.Get_Int(section, "StealthPct", 0), 0, 100);
		h.EngineerPct = std::clamp(ini.Get_Int(section, "EngineerPct", 0), 0, 100);
		h.ApproachPct[AIProfile::APPROACH_FRONT] = std::clamp(ini.Get_Int(section, "ApproachFrontPct", 0), 0, 100);
		h.ApproachPct[AIProfile::APPROACH_LEFT] = std::clamp(ini.Get_Int(section, "ApproachLeftPct", 0), 0, 100);
		h.ApproachPct[AIProfile::APPROACH_RIGHT] = std::clamp(ini.Get_Int(section, "ApproachRightPct", 0), 0, 100);
		h.ApproachPct[AIProfile::APPROACH_BEHIND] = std::clamp(ini.Get_Int(section, "ApproachBehindPct", 0), 0, 100);
		h.ApproachPct[AIProfile::APPROACH_AIR] = std::clamp(ini.Get_Int(section, "ApproachAirPct", 0), 0, 100);
		h.SecondRefineryMin = ini.Get_Int(section, "SecondRefineryMin", -1);
		h.ExtraYardsX10 = std::max(0, ini.Get_Int(section, "ExtraYardsX10", 0));
		h.EarlyHarvRaidsX10 = std::max(0, ini.Get_Int(section, "EarlyHarvRaidsX10", 0));
		h.DefencesPer10MinX10 = std::max(0, ini.Get_Int(section, "DefencesPer10MinX10", 0));
		h.SuperweaponPct = std::clamp(ini.Get_Int(section, "SuperweaponPct", 0), 0, 100);
		h.SuperweaponMin = ini.Get_Int(section, "SuperweaponMin", -1);
	}

	void Write_Habit_Section(INIClass & ini, char const * section, AIProfile::HabitRecord const & h)
	{
		ini.Put_Int(section, "Matches", h.Matches);
		ini.Put_Int(section, "FirstAttackMin", h.FirstAttackMin);
		ini.Put_Int(section, "FirstLargeAttackMin", h.FirstLargeAttackMin);
		ini.Put_Int(section, "AttacksPer10MinX10", h.AttacksPer10MinX10);
		ini.Put_Int(section, "InfantryPct", h.InfantryPct);
		ini.Put_Int(section, "VehiclePct", h.VehiclePct);
		ini.Put_Int(section, "AircraftPct", h.AircraftPct);
		ini.Put_Int(section, "ArtilleryPct", h.ArtilleryPct);
		ini.Put_Int(section, "StealthPct", h.StealthPct);
		ini.Put_Int(section, "EngineerPct", h.EngineerPct);
		ini.Put_Int(section, "ApproachFrontPct", h.ApproachPct[AIProfile::APPROACH_FRONT]);
		ini.Put_Int(section, "ApproachLeftPct", h.ApproachPct[AIProfile::APPROACH_LEFT]);
		ini.Put_Int(section, "ApproachRightPct", h.ApproachPct[AIProfile::APPROACH_RIGHT]);
		ini.Put_Int(section, "ApproachBehindPct", h.ApproachPct[AIProfile::APPROACH_BEHIND]);
		ini.Put_Int(section, "ApproachAirPct", h.ApproachPct[AIProfile::APPROACH_AIR]);
		ini.Put_Int(section, "SecondRefineryMin", h.SecondRefineryMin);
		ini.Put_Int(section, "ExtraYardsX10", h.ExtraYardsX10);
		ini.Put_Int(section, "EarlyHarvRaidsX10", h.EarlyHarvRaidsX10);
		ini.Put_Int(section, "DefencesPer10MinX10", h.DefencesPer10MinX10);
		ini.Put_Int(section, "SuperweaponPct", h.SuperweaponPct);
		ini.Put_Int(section, "SuperweaponMin", h.SuperweaponMin);
	}

	TriggerTraits const & Traits_Of(int trigger_idx)
	{
		static TriggerTraits const empty{};
		if (trigger_idx < 0 || trigger_idx >= AITriggerTypes.Count() || AITriggerTypes[trigger_idx] == NULL) {
			return(empty);
		}
		if ((int)TraitsCache.size() < AITriggerTypes.Count()) {
			TraitsCache.resize((size_t)AITriggerTypes.Count());
		}
		TriggerTraits & traits = TraitsCache[(size_t)trigger_idx];
		if (traits.Done) {
			return(traits);
		}
		traits.Done = true;

		AITriggerTypeClass * trig = AITriggerTypes[trigger_idx];
		TeamTypeClass const * teams[2] = { trig->Get_First_TeamType(), trig->Get_Second_TeamType() };
		for (TeamTypeClass const * team : teams) {
			if (team == NULL || team->TaskForce == NULL) {
				continue;
			}
			TaskForceClass const * tf = team->TaskForce;
			for (int m = 0; m < tf->ClassCount; m++) {
				TechnoTypeClass const * type = tf->Members[m].Class;
				if (type == NULL || tf->Members[m].Quantity <= 0) {
					continue;
				}
				for (int slot = 0; slot < 2; slot++) {
					WeaponDataStruct const * wdata = type->Get_Weapon(slot);
					WeaponTypeClass const * w = wdata != NULL ? wdata->Weapon : NULL;
					if (w == NULL || w->Attack <= 0) {
						continue;
					}
					if (w->Bullet != NULL && w->Bullet->IsAntiAircraft) {
						traits.HitsAir = true;
					}
					if (w->Bullet == NULL || w->Bullet->IsAntiGround) {
						traits.HitsGround = true;
						if (w->WarheadPtr != NULL) {
							int const vs_none = (int)std::lround(w->WarheadPtr->Modifier[ARMOR_NONE] * 100.0);
							int const vs_heavy = (int)std::lround((w->WarheadPtr->Modifier[ARMOR_STEEL] + w->WarheadPtr->Modifier[ARMOR_ALUMINUM]) * 50.0);
							if (vs_none >= 60) {
								traits.AntiInfantry = true;
							}
							if (vs_heavy >= 50) {
								traits.AntiArmour = true;
							}
						}
					}
				}
			}
		}
		return(traits);
	}

	// Updates seen-only observations of the human player's units and buildings for one computer house.
	void Observe_Step(HouseClass * house, HouseState & state, AIProfile::Values const & values)
	{
		if (!AIVision::Active() || !AIVision::Governs(house)) {
			return;
		}
		int const player_id = state.Mem.PlayerHouse;
		if (player_id < 0 || player_id >= Houses.Count() || Houses[player_id] == NULL) {
			return;
		}
		HouseClass const * enemy = Houses[player_id];
		int const slot = (int)house->HeapID;

		Cell home;
		if (Home_Of(house, home)) {
			if (state.Mem.HomeX != home.X || state.Mem.HomeY != home.Y) {
				AIProfile::HouseMemory & edit = Edit(state);
				edit.HomeX = home.X;
				edit.HomeY = home.Y;
			}
		} else if (state.Mem.HomeX >= 0 && state.Mem.HomeY >= 0) {
			home = Cell((short)state.Mem.HomeX, (short)state.Mem.HomeY);
		} else {
			return;
		}

		// Track newly spotted enemy sightings from AIKnowControl::Sightings to advance InMatchEvidence fade.
		AISight::List const * sights = AIKnowControl::Sightings(house);
		int newest_sight = state.Mem.LastSightFrame;
		int new_sights = 0;
		if (sights != NULL) {
			for (AISight::Sighting const & s : sights->Items) {
				if (s.Owner == player_id && s.Frame > state.Mem.LastSightFrame) {
					newest_sight = std::max(newest_sight, s.Frame);
					new_sights++;
				}
			}
		}
		if (new_sights > 0) {
			AIProfile::HouseMemory & edit = Edit(state);
			edit.LastSightFrame = newest_sight;
			edit.InMatchEvidence = std::min(1000, edit.InMatchEvidence + new_sights);
		}

		// Seen buildings: only those with AIVision::Mark_Ever_Seen(bldg, slot) set (Stage 5 rule).
		int64_t sum_bx = 0;
		int64_t sum_by = 0;
		int seen_bcount = 0;
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass const * bldg = Buildings[index];
			if (!Breathing(bldg) || bldg->House != enemy || bldg->Class == NULL) {
				continue;
			}
			if (!AIVision::Mark_Ever_Seen(bldg, slot)) {
				continue;
			}
			Cell const bc = Cell_Of(bldg);
			sum_bx += bc.X;
			sum_by += bc.Y;
			seen_bcount++;

			if (!AIProfile::Has_Sorted_Id(state.Mem.SeenIds, bldg->ID)) {
				AIProfile::HouseMemory & edit = Edit(state);
				if (AIProfile::Insert_Sorted_Id(edit.SeenIds, bldg->ID, AIProfile::MAX_SEEN_IDS)) {
					BuildingTypeClass const * btype = bldg->Class;
					if (btype->IsRefinery) {
						edit.SeenRefineries++;
						if (edit.SeenRefineries == 2 && edit.SecondRefineryFrame < 0) {
							edit.SecondRefineryFrame = Frame;
						}
					}
					if (btype->IsConstructionYard) {
						edit.SeenConYards++;
					}
					if ((btype->IsBaseDefense && !btype->IsTickTank && !btype->IsArtillary && !btype->IsICBMLauncher)
						|| btype->IsWall || btype->IsGate || btype->IsLaserFencePost || btype->IsLaserFence || btype->IsFirestormWall) {
						edit.SeenDefencesAndWalls++;
					}
					if (btype->IsCloakGenerator) {
						edit.SeenStealth++;
					}
					if (btype->IsNukeSilo || btype->IsEMPulseCannon
						|| Is_Major_Superweapon(btype->SuperWeapon) || Is_Major_Superweapon(btype->SuperWeapon2)
						|| Is_Major_Superweapon(btype->SuperWeapon3)) {
						if (edit.FirstSuperweaponFrame < 0) {
							edit.FirstSuperweaponFrame = Frame;
						}
					}
				}
			}
		}

		if (seen_bcount > 0) {
			int const bx = (int)(sum_bx / seen_bcount);
			int const by = (int)(sum_by / seen_bcount);
			if (!state.Mem.FoundEnemyBase || state.Mem.EnemyBaseX != bx || state.Mem.EnemyBaseY != by) {
				AIProfile::HouseMemory & edit = Edit(state);
				edit.FoundEnemyBase = 1;
				edit.EnemyBaseX = bx;
				edit.EnemyBaseY = by;
			}
		}

		// Placed concrete/chain-link walls convert into cell overlays on Unlimbo rather than remaining in Buildings[];
		// count enemy wall overlays inside seen AIVision sectors every 10 ticks (150 frames).
		if ((((int)Frame + slot) / TICK) % 10 == 0) {
			int seen_walls = 0;
			int const sec_size = std::max(1, AIVision::Sector_Size());
			for (int sy = 0; sy < Map.Cell_Extent(); sy += sec_size) {
				for (int sx = 0; sx < Map.Cell_Extent(); sx += sec_size) {
					int const sec = AIVision::Sector_At(sx, sy);
					if (sec < 0 || AIVision::Sector_Seen(slot, sec) < 0) {
						continue;
					}
					int const y_end = std::min(Map.Cell_Extent(), sy + sec_size);
					int const x_end = std::min(Map.Cell_Extent(), sx + sec_size);
					for (int cy = sy; cy < y_end; cy++) {
						for (int cx = sx; cx < x_end; cx++) {
							Cell const c((short)cx, (short)cy);
							if (!Map.In_Radar(c)) {
								continue;
							}
							CellClass const & cell = Map[c];
							if ((int)cell.Owner == player_id && cell.Overlay != OVERLAY_NONE
								&& OverlayTypes[cell.Overlay] != NULL && OverlayTypes[cell.Overlay]->IsWall) {
								seen_walls++;
							}
						}
					}
				}
			}
			if (seen_walls > state.Mem.SeenWallOverlayPeak) {
				AIProfile::HouseMemory & edit = Edit(state);
				edit.SeenDefencesAndWalls += (seen_walls - edit.SeenWallOverlayPeak);
				edit.SeenWallOverlayPeak = seen_walls;
			}
		}

		int const attack_rad = values.BaseAttackCells;
		auto inspect_mobile = [&](TechnoClass const * obj, bool is_inf, bool is_veh, bool is_air) {
			if (!Breathing(obj) || obj->House != enemy || obj->TClass == NULL || obj->TClass->IsInsignificant) {
				return;
			}
			if (!AIVision::Is_Known(obj, house)) {
				return;
			}
			if (is_veh) {
				UnitTypeClass const * utype = static_cast<UnitClass const *>(obj)->Class;
				if (utype->IsToHarvest || utype->IsToVeinHarvest) {
					return;
				}
			}
			if (!AIProfile::Has_Sorted_Id(state.Mem.SeenIds, obj->ID)) {
				AIProfile::HouseMemory & edit = Edit(state);
				if (AIProfile::Insert_Sorted_Id(edit.SeenIds, obj->ID, AIProfile::MAX_SEEN_IDS)) {
					if (is_inf) {
						edit.SeenInfantry++;
						InfantryTypeClass const * itype = static_cast<InfantryClass const *>(obj)->Class;
						if (itype != NULL && itype->IsEngineer) {
							edit.SeenEngineers++;
						}
					} else if (is_veh) {
						edit.SeenVehicles++;
						UnitTypeClass const * utype = static_cast<UnitClass const *>(obj)->Class;
						if (Is_Artillery_Unit(utype)) {
							edit.SeenArtillery++;
						}
					} else if (is_air) {
						edit.SeenAircraft++;
					}
					if (obj->TClass->IsCloakable) {
						edit.SeenStealth++;
					}
				}
			}

			// Base-attack check: enemy mobile combatant or engineer spotted within BaseAttackCells of this computer's home.
			Cell const oc = Cell_Of(obj);
			if (AILearn::Straight(oc.X, oc.Y, home.X, home.Y) <= attack_rad) {
				int const worth = std::max(100, obj->TClass->Cost_Of(obj->House));
				AIProfile::HouseMemory & edit = Edit(state);
				AIProfile::Note_Base_Attack_Unit(edit, Frame, obj->ID, worth, oc.X - home.X, oc.Y - home.Y, is_air, values);
			}
		};

		for (int index = 0; index < Infantry.Count(); index++) {
			inspect_mobile(Infantry[index], true, false, false);
		}
		for (int index = 0; index < Units.Count(); index++) {
			inspect_mobile(Units[index], false, true, false);
		}
		for (int index = 0; index < Aircraft.Count(); index++) {
			inspect_mobile(Aircraft[index], false, false, true);
		}
	}

	// Pre-sighting gentle watch nudge: shifts idle free defenders a few cells toward the expected approach side
	// until in-match sightings/attacks take over.
	void Watch_Step(HouseClass * house, HouseState & state, AIProfile::Values const & values)
	{
		AIProfile::Expectations const & exp = state.Mem.Expect;
		if (AIProfile::Effective_Influence(exp, state.Mem.InMatchEvidence, values) <= 0) {
			return;
		}
		if (state.Mem.AttacksCount > 0) {
			return;	// Stage 6 in-match side learning now has real attacks to act on.
		}
		if (exp.ExpectedApproach < 0 || exp.ExpectedApproach == AIProfile::APPROACH_AIR) {
			return;
		}
		if ((((int)Frame + (int)house->HeapID) / TICK) % std::max(1, WATCH_PERIOD / TICK) != 0) {
			return;
		}

		Cell home;
		if (!Home_Of(house, home)) {
			return;
		}
		// Reference forward vector: toward seen enemy base if known, otherwise toward map center (never reads enemy's unseen position).
		int const middle = MapBounds::Middle_Cell(Map.PlayRect.Width, Map.PlayRect.Height);
		int ref_dx = middle - home.X;
		int ref_dy = middle - home.Y;
		if (state.Mem.FoundEnemyBase) {
			ref_dx = state.Mem.EnemyBaseX - home.X;
			ref_dy = state.Mem.EnemyBaseY - home.Y;
		}
		int const side = AIProfile::Approach_To_Compass(exp.ExpectedApproach, ref_dx, ref_dy);
		if (side < 0) {
			return;
		}

		int vx = 0;
		int vy = 0;
		AIProfile::Compass_Vector(side, vx, vy);
		int const wx = std::clamp(home.X + vx * values.WatchCells / 100, 1, Map.Table_Side() - 2);
		int const wy = std::clamp(home.Y + vy * values.WatchCells / 100, 1, Map.Table_Side() - 2);
		int const leash = std::max(1, Rule->AIOverhaul.DefenceLeash);
		static int const spread_x[9] = { 0, 1, -1, 0, 0, 1, -1, 1, -1 };
		static int const spread_y[9] = { 0, 0, 0, 1, -1, 1, -1, -1, 1 };

		int moved = 0;
		auto move_defender = [&](FootClass * foot) {
			if (!Breathing(foot) || foot->House != house || foot->Team != NULL || !foot->IsTeamRecruitable || !foot->Is_Weapon_Equipped()
				|| foot->TarCom != NULL || foot->NavCom != NULL || (foot->Locomotion != NULL && foot->Locomotion->Is_Moving())
				|| AIDefend::Is_Defending(foot)) {
				return;
			}
			MissionType const mission = foot->Get_Mission();
			if (mission != MISSION_GUARD && mission != MISSION_GUARD_AREA && mission != MISSION_SLEEP) {
				return;
			}
			if (foot->RTTI == RTTI_UNIT) {
				UnitTypeClass const * type = static_cast<UnitClass const *>(foot)->Class;
				if (type->IsToHarvest || type->IsToVeinHarvest || type->DeploysInto != NULL || type->IsDeployToFire) {
					return;
				}
			} else if (foot->RTTI == RTTI_INFANTRY) {
				InfantryTypeClass const * type = static_cast<InfantryClass const *>(foot)->Class;
				if (type->IsEngineer || type->IsAgent || type->IsThief || type->IsCapture) {
					return;
				}
			}
			Cell const here = Cell_Of(foot);
			if (AILearn::Straight(here.X, here.Y, home.X, home.Y) > leash || AILearn::Straight(here.X, here.Y, wx, wy) <= 3) {
				return;
			}
			Cell const want(std::clamp(wx + spread_x[moved % 9] * 2, 1, Map.Table_Side() - 2),
				std::clamp(wy + spread_y[moved % 9] * 2, 1, Map.Table_Side() - 2));
			int const zone = Map.Get_Cell_Zone(here, foot->TClass->MZone, foot->IsOnBridge);
			Cell dest = Map.Nearby_Location(want, foot->TClass->Speed, zone, foot->TClass->MZone);
			if (dest == CELL_NONE) {
				return;
			}
			if (foot->RTTI == RTTI_INFANTRY) {
				dest = static_cast<InfantryClass *>(foot)->Clear_Of_Tiberium(dest);
			}
			foot->Assign_Target(NULL);
			foot->Assign_Mission(MISSION_GUARD_AREA);
			foot->ArchiveTarget = &Map[dest];
			foot->Assign_Destination(&Map[dest]);
			moved++;
		};

		for (int index = 0; index < Units.Count(); index++) {
			move_defender(Units[index]);
		}
		for (int index = 0; index < Infantry.Count(); index++) {
			move_defender(Infantry[index]);
		}

		if (moved > 0 || state.Mem.WatchSide != side) {
			AIProfile::HouseMemory & edit = Edit(state);
			edit.WatchSide = side;
			edit.WatchMoves += moved;
			if (moved > 0 && Frame - state.LastWatchLogFrame >= WATCH_PERIOD) {
				state.LastWatchLogFrame = Frame;
				AI_Log(house, "PROF_WATCH approach=%s side=%s at=%d,%d moved=%d inf=%d",
					AIProfile::Approach_Name(exp.ExpectedApproach), AIProfile::Compass_Name(side), wx, wy, moved,
					AIProfile::Effective_Influence(exp, edit.InMatchEvidence, values));
			}
		}
	}

	// AIMemory PROF callbacks.
	void Write_Record(HouseClass const * house, AIBlock::Writer & out)
	{
		HouseState const * state = State_Of(house);
		AIProfile::Write(out, state != NULL ? state->Mem : AIProfile::HouseMemory{});
	}

	void Read_Record(HouseClass * house, AIBlock::Reader & in)
	{
		HouseState * state = State_Of(house);
		if (state != NULL) {
			AIProfile::Read(in, state->Mem);
			state->Dirty = true;
			state->LastWatchLogFrame = -9999;
			state->LastNudgeLogFrame = -9999;
		}
	}

	void Clear_Record(HouseClass * house)
	{
		HouseState * state = State_Of(house);
		if (state != NULL) {
			*state = HouseState{};
		}
		TraitsCache.clear();
		PendingScoreNote.clear();
	}

	uint32_t Digest_Record(HouseClass const * house)
	{
		HouseState * state = State_Of(house);
		if (state == NULL || state->Mem.Active == 0) {
			return(0);
		}
		if (state->Dirty) {
			state->Digest = AIProfile::Digest(state->Mem);
			state->Dirty = false;
		}
		return(state->Digest);
	}

	bool const Registered = AIMemory::Register({ AIBlock::Tag('P', 'R', 'O', 'F'), Write_Record, Read_Record, Clear_Record, Digest_Record });
}


void AIProfileControl::Init_Roster_Only(AIProfile::Dossier & out)
{
	out = AIProfile::Dossier{};
	char const * gdi_csv = (Rule != NULL && !Rule->Profile.CommandersGDI.empty()) ? Rule->Profile.CommandersGDI.c_str() : NULL;
	char const * nod_csv = (Rule != NULL && !Rule->Profile.CommandersNod.empty()) ? Rule->Profile.CommandersNod.c_str() : NULL;
	AIProfile::Ensure_Roster(out, gdi_csv, nod_csv);
}


void AIProfileControl::Load_Dossier(AIProfile::Dossier & out)
{
	Init_Roster_Only(out);
	char const * gdi_csv = (Rule != NULL && !Rule->Profile.CommandersGDI.empty()) ? Rule->Profile.CommandersGDI.c_str() : NULL;
	char const * nod_csv = (Rule != NULL && !Rule->Profile.CommandersNod.empty()) ? Rule->Profile.CommandersNod.c_str() : NULL;

	INIClass ini;
	if (!Profiles.Load_Commanders(ini)) {
		return;
	}

	int const ver = ini.Get_Int("Commanders", "Version", 0);
	if (ver != AIProfile::RECORD_VERSION) {
		return;
	}

	Read_Habit_Section(ini, "Overall", out.Overall);
	Read_Habit_Section(ini, "Side.GDI", out.BySide[AIProfile::SIDE_GDI_IDX]);
	Read_Habit_Section(ini, "Side.Nod", out.BySide[AIProfile::SIDE_NOD_IDX]);

	for (int side = 0; side < AIProfile::SIDES; side++) {
		char const * pfx = side == AIProfile::SIDE_NOD_IDX ? "Nod" : "GDI";
		for (int i = 0; i < out.CommanderCount[side]; i++) {
			char sec[32];
			std::snprintf(sec, sizeof(sec), "Commander.%s.%d", pfx, i);
			if (!ini.Is_Present(sec)) {
				continue;
			}
			AIProfile::CommanderRecord & cmd = out.Commanders[side][i];
			std::string const saved_name = ini.Get_String(sec, "Name");
			if (!saved_name.empty() && ((side == 0 && gdi_csv == NULL) || (side == 1 && nod_csv == NULL))) {
				cmd.Name = AIProfile::Retitled_Commander_Name(saved_name);
			}
			cmd.Wins = std::max(0, ini.Get_Int(sec, "Wins", 0));
			cmd.Losses = std::max(0, ini.Get_Int(sec, "Losses", 0));
			cmd.LastPlayed = ini.Get_String(sec, "LastPlayed");
			Read_Habit_Section(ini, sec, cmd.Habits);
		}
	}

	int const ring_count = std::clamp(ini.Get_Int("MatchHistory", "Count", 0), 0, AIProfile::MATCH_RING_MAX);
	for (int i = 0; i < ring_count; i++) {
		char key[16];
		std::snprintf(key, sizeof(key), "Match%d", i);
		std::string const hex = ini.Get_String("MatchHistory", key);
		if (!hex.empty()) {
			uint64_t const id = std::strtoull(hex.c_str(), NULL, 16);
			AIProfile::Push_Match_Id(out, id);
		}
	}
}


bool AIProfileControl::Save_Dossier(AIProfile::Dossier const & dossier)
{
	INIClass ini;
	ini.Put_Int("Commanders", "Version", AIProfile::RECORD_VERSION);

	Write_Habit_Section(ini, "Overall", dossier.Overall);
	Write_Habit_Section(ini, "Side.GDI", dossier.BySide[AIProfile::SIDE_GDI_IDX]);
	Write_Habit_Section(ini, "Side.Nod", dossier.BySide[AIProfile::SIDE_NOD_IDX]);

	for (int side = 0; side < AIProfile::SIDES; side++) {
		char const * pfx = side == AIProfile::SIDE_NOD_IDX ? "Nod" : "GDI";
		for (int i = 0; i < dossier.CommanderCount[side]; i++) {
			char sec[32];
			std::snprintf(sec, sizeof(sec), "Commander.%s.%d", pfx, i);
			AIProfile::CommanderRecord const & cmd = dossier.Commanders[side][i];
			ini.Put_String(sec, "Name", cmd.Name.c_str());
			ini.Put_Int(sec, "Wins", cmd.Wins);
			ini.Put_Int(sec, "Losses", cmd.Losses);
			if (!cmd.LastPlayed.empty()) {
				ini.Put_String(sec, "LastPlayed", cmd.LastPlayed.c_str());
			}
			Write_Habit_Section(ini, sec, cmd.Habits);
		}
	}

	int const ring_count = std::min((int)dossier.MatchIds.size(), AIProfile::MATCH_RING_MAX);
	ini.Put_Int("MatchHistory", "Count", ring_count);
	for (int i = 0; i < ring_count; i++) {
		char key[16];
		char hex[24];
		std::snprintf(key, sizeof(key), "Match%d", i);
		std::snprintf(hex, sizeof(hex), "%016llX", (unsigned long long)dossier.MatchIds[(size_t)i]);
		ini.Put_String("MatchHistory", key, hex);
	}

	return(Profiles.Save_Commanders(ini));
}


bool AIProfileControl::Reset_Dossier(void)
{
	PendingScoreNote.clear();
	return(Profiles.Reset_Commanders());
}


int AIProfileControl::Side_Index_From_House_Type(int house_type_index)
{
	if (house_type_index < 0 || house_type_index >= HouseTypes.Count() || HouseTypes[house_type_index] == NULL) {
		return(AIProfile::SIDE_UNKNOWN_IDX);
	}
	HouseTypeClass const * ht = HouseTypes[house_type_index];
	if (ht->House == HOUSE_BAD || ht->Side == SIDE_NOD || _stricmp(ht->IniName, "Nod") == 0) {
		return(AIProfile::SIDE_NOD_IDX);
	}
	return(AIProfile::SIDE_GDI_IDX);
}


void AIProfileControl::Arm_Skirmish_Setup(int player_side_choice, std::vector<int> const & computer_choices)
{
	ArmedFromSetup = true;
	ArmedPlayerSideChoice = player_side_choice;
	ArmedComputerChoices = computer_choices;
}


void AIProfileControl::Disarm_Skirmish_Setup(void)
{
	ArmedFromSetup = false;
	ArmedPlayerSideChoice = AIProfile::SIDE_UNKNOWN_IDX;
	ArmedComputerChoices.clear();
}


void AIProfileControl::Export_Recording_Expectations(std::vector<ReplayMeta::ProfileSeatData> & out)
{
	out.clear();
	for (int i = 0; i < Houses.Count(); i++) {
		HouseClass const * h = Houses[i];
		HouseState const * state = State_Of(h);
		if (h == NULL || state == NULL || state->Mem.Active == 0) {
			continue;
		}
		ReplayMeta::ProfileSeatData seat;
		seat.HouseID = (int32_t)h->HeapID;
		seat.Active = state->Mem.Active;
		seat.MatchIdLo = state->Mem.MatchIdLo;
		seat.MatchIdHi = state->Mem.MatchIdHi;
		seat.CommanderSide = state->Mem.CommanderSide;
		seat.CommanderIndex = state->Mem.CommanderIndex;
		seat.PlayerHouse = state->Mem.PlayerHouse;
		seat.PlayerSide = state->Mem.PlayerSide;
		seat.HomeX = state->Mem.HomeX;
		seat.HomeY = state->Mem.HomeY;
		seat.Expect = state->Mem.Expect;
		out.push_back(seat);
	}
}


void AIProfileControl::Arm_Playback_Expectations(std::vector<ReplayMeta::ProfileSeatData> const & seats)
{
	ArmedFromPlayback = true;
	ArmedPlaybackSeats = seats;
}


void AIProfileControl::Disarm_Playback_Expectations(void)
{
	ArmedFromPlayback = false;
	ArmedPlaybackSeats.clear();
}


bool AIProfileControl::Session_Allows_Memory(void)
{
	if (Rule == NULL || !Rule->Profile.Enabled || !AIFix::Active() || !Options.RememberHabits) {
		return(false);
	}
	// A World Domination Tour battle is a local skirmish and counts like one.
	if (Session.Type != GAME_SKIRMISH || Session.Play || Session.Observe || Session.AIOnly) {
		return(false);
	}
	if (Spawner_Is_Active() || Spawner_Is_Requested() || Spawner_Benchmark_Frames() > 0
		|| Spawner_Frame_Checksum() || Spawner_Background()) {
		return(false);
	}
	if (Cheats::Match_Unrated()) {
		return(false);
	}
	GameModeType const & mode = GameModes::Active();
	if (mode.SoleSurvivor || mode.Horde || mode.DiscArena || mode.DropshipMode) {
		return(false);
	}
	return(true);
}


bool AIProfileControl::Runs(HouseClass const * house)
{
	HouseState const * state = State_Of(house);
	return(Registered && state != NULL && state->Mem.Active != 0 && AIFix::New_Attack(house)
		&& Rule != NULL && Rule->Profile.Enabled);
}


bool AIProfileControl::Has_Active_Memory(void)
{
	if (!Registered || Rule == NULL || !Rule->Profile.Enabled) {
		return(false);
	}
	for (int i = 0; i < Houses.Count(); i++) {
		if (Runs(Houses[i])) {
			return(true);
		}
	}
	return(false);
}


bool AIProfileControl::Peek_Expectations(HouseClass const * house, AIProfile::Expectations & out)
{
	HouseState const * state = State_Of(house);
	if (!Runs(house) || state == NULL || state->Mem.Active == 0) {
		return(false);
	}
	out = state->Mem.Expect;
	return(true);
}


void AIProfileControl::Match_Start(char const * scenario_name)
{
	PendingScoreNote.clear();
	bool const was_armed = ArmedFromSetup;
	int const setup_player_side = ArmedPlayerSideChoice;
	std::vector<int> const setup_choices = ArmedComputerChoices;
	Disarm_Skirmish_Setup();

	bool const was_playback = ArmedFromPlayback;
	std::vector<ReplayMeta::ProfileSeatData> const playback_seats = ArmedPlaybackSeats;
	Disarm_Playback_Expectations();

	if (Session.Play) {
		if (!was_playback || Rule == NULL || !Rule->Profile.Enabled || !AIFix::Active()) {
			return;
		}
		for (ReplayMeta::ProfileSeatData const & seat : playback_seats) {
			if (seat.HouseID < 0 || seat.HouseID >= Houses.Count() || seat.Active == 0) {
				continue;
			}
			HouseClass * bot = Houses[seat.HouseID];
			HouseState * state = State_Of(bot);
			if (bot == NULL || state == NULL || !AIFix::New_Attack(bot)) {
				continue;
			}
			AIProfile::HouseMemory & edit = Edit(*state);
			edit = AIProfile::HouseMemory{};
			edit.Active = 1;
			edit.MatchIdLo = seat.MatchIdLo;
			edit.MatchIdHi = seat.MatchIdHi;
			edit.CommanderSide = seat.CommanderSide;
			edit.CommanderIndex = seat.CommanderIndex;
			edit.PlayerHouse = seat.PlayerHouse;
			edit.PlayerSide = seat.PlayerSide;
			edit.HomeX = seat.HomeX;
			edit.HomeY = seat.HomeY;
			edit.Expect = seat.Expect;
		}
		return;
	}

	if (Session.Type == GAME_NORMAL || Rule == NULL || !AIFix::Active()) {
		return;
	}
	// Every machine of a network match picks the names itself, so nothing local (PlayerPtr, the map's file name, the
	// dossier) may enter the pick there.
	bool const shared = Session.Type != GAME_SKIRMISH;

	int human_count = 0;
	std::vector<HouseClass *> bots;
	std::vector<int> bot_choices;
	uint32_t seat_sig = 2166136261u;
	if (!shared && PlayerPtr != NULL) {
		seat_sig = (seat_sig ^ (uint32_t)(PlayerPtr->SpawnWaypoint + 31)) * 16777619u;
	}

	for (int i = 0; i < Houses.Count(); i++) {
		HouseClass * h = Houses[i];
		if (h == NULL || h->Class == NULL || h->Class->IsMultiplayPassive || h->IsObserver || Horde::Is_Horde(h)) {
			continue;
		}
		if (h->IsHuman || h->Is_Human_Player()) {
			human_count++;
			continue;
		}
		int choice = AIProfile::CMD_CHOICE_AUTO;
		bool named = false;
		for (int c = 0; c < Session.Computers.Count(); c++) {
			NodeNameType const * node = Session.Computers[c];
			if (node != NULL && node->Player.ID == (int)h->HeapID) {
				if (c < (int)setup_choices.size()) {
					choice = setup_choices[(size_t)c];
				}
				// A launch file may name its computer seats itself (DifficultyBasedAINames).
				named = !was_armed && Spawner_Is_Active() && node->Name[0] != '\0';
				break;
			}
		}
		bots.push_back(h);
		bot_choices.push_back(named ? AIProfile::CMD_CHOICE_GENERIC : choice);
		seat_sig = (seat_sig ^ (uint32_t)((int)h->HeapID + 17)) * 16777619u;
		seat_sig = (seat_sig ^ (uint32_t)(Side_Of_House(h) + 3)) * 16777619u;
		seat_sig = (seat_sig ^ (uint32_t)((int)h->Difficulty + 5)) * 16777619u;
		seat_sig = (seat_sig ^ (uint32_t)(h->SpawnWaypoint + 43)) * 16777619u;
	}

	if (bots.empty()) {
		return;
	}
	bool const memory_active = was_armed && Session_Allows_Memory() && (Options.CheatFlags & CHEAT_ALL) == 0
		&& human_count == 1 && PlayerPtr != NULL && PlayerPtr->IsHuman && PlayerPtr->Is_Human_Player() && !PlayerPtr->IsObserver;
	if (!Rule->Profile.CommanderNames && !memory_active) {
		return;
	}

	AIProfile::Values const values = Values_Now();
	AIProfile::Dossier dossier;
	if (memory_active) {
		Load_Dossier(dossier);
	} else {
		Init_Roster_Only(dossier);
	}

	int const resolved_player_side = (!shared && PlayerPtr != NULL && !PlayerPtr->IsObserver) ? Side_Of_House(PlayerPtr) : AIProfile::SIDE_UNKNOWN_IDX;
	// Before the match starts, a Random player seat hides which faction the player rolled from the computer's expectations.
	int const pre_match_player_side = (setup_player_side == AIProfile::SIDE_GDI_IDX || setup_player_side == AIProfile::SIDE_NOD_IDX)
		? setup_player_side
		: AIProfile::SIDE_UNKNOWN_IDX;

	uint32_t const scen_seed = ScenarioMapDigest ^ ((uint32_t)Seed * 2654435761u);
	uint64_t const match_id = AIProfile::Generate_Match_Id(
		dossier, (!shared && scenario_name != NULL) ? scenario_name : "", scen_seed, resolved_player_side, (int)bots.size(), seat_sig);

	unsigned used_mask[AIProfile::SIDES] = {};
	for (size_t idx = 0; idx < bots.size(); idx++) {
		HouseClass * bot = bots[idx];
		int const bot_side = Side_Of_House(bot) == AIProfile::SIDE_NOD_IDX ? AIProfile::SIDE_NOD_IDX : AIProfile::SIDE_GDI_IDX;
		int const cmd_idx = Rule->Profile.CommanderNames
			? AIProfile::Resolve_Commander_Choice(dossier, bot_side, bot_choices[idx], used_mask[bot_side], (int)idx, values, match_id)
			: -1;
		if (cmd_idx >= 0 && cmd_idx < AIProfile::MAX_COMMANDERS_PER_SIDE) {
			used_mask[bot_side] |= (1u << cmd_idx);
			std::string const & cname = dossier.Commanders[bot_side][cmd_idx].Name;
			if (!cname.empty()) {
				bot->IniName = cname.c_str();
				for (int c = 0; c < Session.Computers.Count(); c++) {
					NodeNameType * node = Session.Computers[c];
					if (node != NULL && node->Player.ID == (int)bot->HeapID) {
						std::snprintf(node->Name, sizeof(node->Name), "%s", cname.c_str());
						break;
					}
				}
			}
		}

		if (!memory_active || !AIFix::New_Attack(bot) || bot->Is_Ally(PlayerPtr) || PlayerPtr->Is_Ally(bot)) {
			continue;
		}
		HouseState * state = State_Of(bot);
		if (state == NULL) {
			continue;
		}

		AIProfile::HabitRecord const & habits = AIProfile::Select_Habits_For_Seat(
			dossier, bot_side, cmd_idx, pre_match_player_side, values);
		int const level = (int)Computer_Level(bot->Difficulty);

		AIProfile::HouseMemory & edit = Edit(*state);
		edit = AIProfile::HouseMemory{};
		edit.Active = 1;
		AIProfile::Split_Match_Id(match_id, edit.MatchIdLo, edit.MatchIdHi);
		edit.CommanderSide = bot_side;
		edit.CommanderIndex = cmd_idx;
		edit.PlayerHouse = (int)PlayerPtr->HeapID;
		edit.PlayerSide = resolved_player_side;
		Cell home;
		if (Home_Of(bot, home)) {
			edit.HomeX = home.X;
			edit.HomeY = home.Y;
		}
		edit.Expect = AIProfile::Derive_Expectations(habits, level, values);

		AI_Log(bot, "PROF_START cmd=%s idx=%d matches=%d inf=%d approach=%s rush_min=%d bias=%s air=%d raid=%d stealth=%d art=%d",
			cmd_idx >= 0 ? dossier.Commanders[bot_side][cmd_idx].Name.c_str() : "generic",
			cmd_idx, edit.Expect.RemembersMatches, edit.Expect.InfluencePct,
			AIProfile::Approach_Name(edit.Expect.ExpectedApproach), edit.Expect.EarlyAttackMin,
			AIProfile::Bias_Name(edit.Expect.UnitBias), edit.Expect.ExpectsAir ? 1 : 0,
			edit.Expect.ExpectsRaid ? 1 : 0, edit.Expect.ExpectsStealth ? 1 : 0, edit.Expect.ExpectsArtillery ? 1 : 0);
	}
}


void AIProfileControl::House_AI(HouseClass * house)
{
	if (house == NULL || house->IsDefeated || !Runs(house) || ((int)Frame + (int)house->HeapID) % TICK != 0) {
		return;
	}
	HouseState & state = *State_Of(house);
	AIProfile::Values const values = Values_Now();
	Observe_Step(house, state, values);
	Watch_Step(house, state, values);
}


void AIProfileControl::Note_Kill(TechnoClass const * victim, TechnoClass const * source)
{
	if (victim == NULL || victim->House == NULL || victim->RTTI != RTTI_UNIT || !Runs(victim->House)) {
		return;
	}
	AIProfile::Values const values = Values_Now();
	if (Frame >= values.EarlyRaidFrames) {
		return;
	}
	UnitTypeClass const * utype = static_cast<UnitClass const *>(victim)->Class;
	if (utype == NULL || (!utype->IsToHarvest && !utype->IsToVeinHarvest)) {
		return;
	}
	HouseState * state = State_Of(victim->House);
	if (state == NULL || source == NULL || source->House == NULL || (int)source->House->HeapID != state->Mem.PlayerHouse) {
		return;
	}
	Edit(*state).EarlyHarvestersLost++;
}


int AIProfileControl::Pick_Weight(HouseClass const * house, AITriggerTypeClass const * trigger, int weight)
{
	if (trigger == NULL || weight <= 0 || !Runs(house)) {
		return(weight);
	}
	HouseState & state = *State_Of(house);
	AIProfile::Values const values = Values_Now();
	int const inf = AIProfile::Effective_Influence(state.Mem.Expect, state.Mem.InMatchEvidence, values);
	if (inf <= 0) {
		return(weight);
	}
	int const trig_idx = trigger->Fetch_Heap_ID();
	TriggerTraits const & traits = Traits_Of(trig_idx);
	int const adjusted = AIProfile::Dual_Use_Weight(
		weight, state.Mem.Expect, state.Mem.InMatchEvidence, values,
		trigger->Is_Base_Defense_Pick(), traits.HitsAir, traits.HitsGround, traits.AntiArmour, traits.AntiInfantry);
	if (adjusted != weight) {
		Edit(state).WeightNudges++;
		if (Frame - state.LastNudgeLogFrame >= 450) {
			state.LastNudgeLogFrame = Frame;
			AI_Log(house, "PROF_NUDGE trigger=%s from=%d to=%d inf=%d evidence=%d",
				trigger->Name(), weight, adjusted, inf, state.Mem.InMatchEvidence);
		}
	}
	return(adjusted);
}


void AIProfileControl::Log_Match_End(HouseClass const * house)
{
	if (!Runs(house)) {
		return;
	}
	AIProfile::HouseMemory const & mem = State_Of(house)->Mem;
	AI_Log(house,
		"PROFSUM cmd_side=%d cmd_idx=%d inf=%d evidence=%d watch=%s watch_moves=%d nudges=%d attacks=%d first_atk=%d large_atk=%d seen_u=%d,%d,%d harv_lost_early=%d base_found=%d",
		mem.CommanderSide, mem.CommanderIndex, mem.Expect.InfluencePct, mem.InMatchEvidence,
		AIProfile::Compass_Name(mem.WatchSide), mem.WatchMoves, mem.WeightNudges,
		mem.AttacksCount, mem.FirstAttackFrame, mem.FirstLargeAttackFrame,
		mem.SeenInfantry, mem.SeenVehicles, mem.SeenAircraft, mem.EarlyHarvestersLost, mem.FoundEnemyBase);
}


void AIProfileControl::Match_End(bool player_won, char const * when_text)
{
	PendingScoreNote.clear();
	if (!Session_Allows_Memory()) {
		return;
	}
	AIProfile::Values const values = Values_Now();
	if (Frame < values.MinFrames) {
		return;
	}
	if (PlayerPtr == NULL || !PlayerPtr->IsHuman || !PlayerPtr->Is_Human_Player() || PlayerPtr->IsObserver) {
		return;
	}

	std::vector<AIProfile::HouseMemory const *> active_seats;
	std::vector<int> cmd_sides;
	std::vector<int> cmd_indices;
	std::vector<AIProfile::MatchObservation> cmd_obs;
	uint64_t match_id = 0;
	int player_side = Side_Of_House(PlayerPtr);

	for (int i = 0; i < Houses.Count(); i++) {
		HouseClass const * h = Houses[i];
		if (h == NULL || !Runs(h)) {
			continue;
		}
		HouseState const * state = State_Of(h);
		if (state == NULL || !state->Mem.Active || state->Mem.PlayerHouse != (int)PlayerPtr->HeapID) {
			continue;
		}
		uint64_t const seat_id = AIProfile::Make_Match_Id(state->Mem.MatchIdLo, state->Mem.MatchIdHi);
		if (seat_id == 0) {
			continue;
		}
		if (match_id == 0) {
			match_id = seat_id;
		}
		if (player_side < 0 && state->Mem.PlayerSide >= 0) {
			player_side = state->Mem.PlayerSide;
		}
		active_seats.push_back(&state->Mem);
	}

	if (active_seats.empty() || match_id == 0) {
		return;
	}

	AIProfile::MatchObservation const pooled = AIProfile::Pool_Observations(active_seats, Frame, player_side);
	for (AIProfile::HouseMemory const * mem : active_seats) {
		if (mem->CommanderIndex >= 0) {
			std::vector<AIProfile::HouseMemory const *> single = { mem };
			cmd_sides.push_back(mem->CommanderSide);
			cmd_indices.push_back(mem->CommanderIndex);
			cmd_obs.push_back(AIProfile::Pool_Observations(single, Frame, player_side));
		}
	}

	AIProfile::Dossier dossier;
	Load_Dossier(dossier);
	std::string when = when_text != NULL ? std::string(when_text) : std::string();
	if (when.size() > 16) {
		when.resize(16);
	}
	if (!AIProfile::Record_Match(dossier, match_id, Frame, player_side, player_won, when.c_str(),
			pooled, cmd_sides, cmd_indices, cmd_obs, values)) {
		return;
	}

	if (Save_Dossier(dossier)) {
		PendingScoreNote = AIProfile::Format_Score_Line(pooled);
	}
}


std::string const & AIProfileControl::Last_Score_Note(void)
{
	return(PendingScoreNote);
}
