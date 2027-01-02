/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

/* $Header: /CounterStrike/COMBAT.CPP 1     3/03/97 10:24a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : COMBAT.CPP                                                   *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : September 19, 1994                                           *
 *                                                                                             *
 *                  Last Update : July 26, 1996 [JLB]                                          *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   Combat_Anim -- Determines explosion animation to play.                                    *
 *   Explosion_Damage -- Inflict an explosion damage affect.                                   *
 *   Modify_Damage -- Adjusts damage to reflect the nature of the target.                      *
 *   Wide_Area_Damage -- Apply wide area damage to the map.                                    *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "always.h"
#include "animcreate.h"
#include "bridgehealth.h"

#include "combat.h"

#include "_map.h"
#include "_rtti.h"
#include "_rules.h"
#include "_tactica.h"
#include "achievements.h"
#include "aircraft.h"
#include "anim.h"
#include "building.h"
#include "builtype.h"
#include "ccrand.h"
#include "cell.h"
#include "cliffcollapse.h"
#include "combatfx.h"
#include "warheadfx.h"
#include "dbgprint.h"
#include "damagefx.h"
#include "rollerfx.h"
#include "gpucrowds.h"
#include "roadtraffic.h"
#include "simcrowd.h"
#include "shaderfx.h"
#include "simcache.h"
#include "globals.h"
#include "incdec.h"
#include "infantry.h"
#include "infantryphysics.h"
#include "infantryphysicsfx.h"
#include "infatype.h"
#include "inline.h"
#include "ilocos.h"
#include "isotype.h"
#include "mouse.h"
#include "overtype.h"
#include "light.h"
#include "lightcon.h"
#include "ovrlight.h"
#include "gamemode.h"
#include "house.h"
#include "particle.h"
#include "partsys.h"
#include "psystype.h"
#include "bluetibmath.h"
#include "rulegate.h"
#include "rules.h"
#include "scenario.h"
#include "scheme.h"
#include "smudtype.h"
#include "stimer.h"
#include "suprtype.h"
#include "tactical.h"
#include "team.h"
#include "teamtype.h"
#include "tiberium.h"
#include "unit.h"
#include "unittype.h"
#include "vanim.h"
#include "vein.h"
#include "warhead.h"

#include "mph.hh"

#include "damagekeys.h"
#include "blastheight.h"
#include "combatspread.h"
#include "hitsparks.h"
#include "icedamage.h"

#include <algorithm>
#include <cstdlib>
#include <windef.h>


/***********************************************************************************************
 * Modify_Damage -- Adjusts damage to reflect the nature of the target.                        *
 *                                                                                             *
 *    This routine is the core of combat tactics. It implements the                            *
 *    affect various armor types have against various weapon types. By                         *
 *    careful exploitation of this table, tactical advantage can be                            *
 *    obtained.                                                                                *
 *                                                                                             *
 * INPUT:   damage   -- The damage points to process.                                          *
 *                                                                                             *
 *          warhead  -- The source of the damage points.                                       *
 *                                                                                             *
 *          armor    -- The type of armor defending against the damage.                        *
 *                                                                                             *
 *          distance -- The distance (in leptons) from the source of the damage.               *
 *                                                                                             *
 * OUTPUT:  Returns with the adjusted damage points to inflict upon the                        *
 *          target.                                                                            *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   04/16/1994 JLB : Created.                                                                 *
 *   04/17/1994 JLB : Always does a minimum of damage.                                         *
 *   01/01/1995 JLB : Takes into account distance from damage source.                          *
 *   04/11/1996 JLB : Changed damage fall-off formula for less damage fall-off.                *
 *=============================================================================================*/
int Modify_Damage(int damage, WarheadTypeClass const * warhead, ArmorType armor, int distance)
{
	/*
	**	If there is no raw damage value to start with, then
	**	there can be no modified damage either.
	*/
	if (!damage || Scen->Special.IsInert || warhead == NULL) return(0);

	/*
	**	Negative damage (i.e., heal) is always applied full strength, but only if the heal
	**	effect is close enough.
	*/
	if (damage < 0) {
		if (distance < 0x008) return(damage);
		return(0);
	}

	if (CombatSpread::Use_Cell_Spread(warhead->CellSpread)) {
		return(CombatSpread::Apply_Cell_Spread_Damage(
			damage,
			warhead->CellSpread,
			warhead->PercentAtMax,
			warhead->Armor_Modifier(armor),
			distance,
			CELL_LEPTON_W,
			DamageKeys::Minimum_Damage(warhead->MinDamage, Rule->MinDamage),
			Rule->MaxDamage));
	}

	int modified = static_cast<int>(damage * warhead->Armor_Modifier(armor));
	damage = (Rule->MinDamage > 0) ? 1 : 0;
	if (modified) {
		damage = modified;
	}

	/*
	**	Reduce damage according to the distance from the impact point.
	*/
	if (damage) {
		if (!warhead->SpreadFactor) {
			distance /= PIXEL_LEPTON_W/4;
		} else {
			distance /= warhead->SpreadFactor * (PIXEL_LEPTON_W/3);
		}
		distance = std::clamp(distance, 0, 16);
		if (distance) {
			damage = damage / distance;
		}

		/*
		**	Allow damage to drop to zero only if the distance would have
		**	reduced damage to less than 1/4 full damage. Otherwise, ensure
		**	that at least one damage point is done.
		*/
		if (distance < 4) {
			damage = std::max(damage, DamageKeys::Minimum_Damage(warhead->MinDamage, Rule->MinDamage));
		}
	}

	damage = std::min(damage, Rule->MaxDamage);
	return(damage);
}


/// <summary>
/// Handles the chain reaction of a tiberium field.
/// This routine is called when a cell of chain reactive growth is disturbed. The tiberium
bool Is_Blue_Tiberium_Type(TiberiumClass const * tptr)
{
	if (tptr == nullptr) {
		return false;
	}
	char const * scheme_name = nullptr;
	if (tptr->Color >= 0 && tptr->Color < ColorSchemes.Count() && ColorSchemes[tptr->Color] != nullptr) {
		scheme_name = ColorSchemes[tptr->Color]->Name;
	}
	return BlueTibMath::Is_Blue_Tiberium(tptr->HeapID, scheme_name);
}


void Spawn_Tiberium_Crystal_Shards(TiberiumClass const * tptr, Coord const & coord, int brightness, int count)
{
	if (tptr == nullptr || tptr->Debris.Count() <= 0 || count <= 0) {
		return;
	}
	ConvertClass * drawer = nullptr;
	if (tptr->Color >= 0 && tptr->Color < ColorSchemes.Count() && ColorSchemes[tptr->Color] != nullptr) {
		drawer = ColorSchemes[tptr->Color]->Converter;
	}
	for (int i = 0; i < count; ++i) {
		AnimTypeClass const * shard_type = tptr->Debris[Random_Pick(0, tptr->Debris.Count() - 1)];
		if (shard_type == nullptr) {
			continue;
		}
		Coord const spawn = coord + Coord(Random_Pick(-24, 24), Random_Pick(-24, 24), 14);
		AnimClass * debris = new AnimClass(shard_type, spawn);
		if (debris != nullptr) {
			if (drawer != nullptr) {
				debris->AlternativeDrawer = drawer;
			}
			debris->AlternativeBrightness = brightness;
		}
	}
}


void Blue_Tiberium_Lighting(Coord const & coord, int damage, float visual_scale, bool harvester)
{
	CombatFX::Blast(coord, damage, Rule->C4Warhead);
	ShaderFX::Blue_Tiberium_Blast_Note(coord, visual_scale, harvester);

	int const scaled = std::max(damage, 60) * 64;
	int const size = std::clamp(scaled >> 8, harvester ? 38 : 26, 63);
	new SpotLightClass(coord, size);
	LightSourceClass::Register_Explosion_Light(coord, size * (harvester ? 4 : 3), 360, 1080, 1580, harvester ? 9 : 6);
}


/// <summary>
/// Sets off a chain reaction in the tiberium at the cell specified.
/// Explosive growth such as Cruentus or Vinifera can be touched off by combat. Half of what sits
/// there goes up, damaging whatever is standing in the blast, and the neighboring growth
/// is set off in turn so that the reaction ripples across the field.
/// </summary>
/// <param name="cell">The cell whose growth should be set off.</param>
void Chain_Reaction_Damage(Cell const & cell)
{
	CellClass * cellptr = &Map[cell];
	TiberiumType tiberium = cellptr->Tiberium_Type_Here();

	TiberiumClass * tptr = (tiberium != TIBERIUM_NONE) ? Tiberiums[tiberium] : NULL;
	OverlayTypeClass * optr = (cellptr->Overlay != OVERLAY_NONE) ? OverlayTypes[cellptr->Overlay] : NULL;

	if (tptr == NULL || optr == NULL || !optr->IsChainReaction) {
		return;
	}

	bool const is_blue = Is_Blue_Tiberium_Type(tptr);
	if (RuleGate::Blue_Tiberium_Explosions() && is_blue) {
		BlueTibMath::CellDetonationSpec const spec = BlueTibMath::Evaluate_Cell_Detonation(
			cellptr->OverlayData, tptr->FrameCount, tptr->Power, Rule->TiberiumExplosionDamage);
		if (!spec.CanDetonate || !Percent_Chance(spec.TriggerChancePercent)) {
			return;
		}

		Coord const coord = cellptr->Cell_Coord();
		int const cell_brightness = cellptr->Brightness;
		bool const was_full = (tptr->FrameCount > 1 && cellptr->OverlayData >= OVERLAYDATA_TIBERIUM_MAX);

		cellptr->Reduce_Tiberium(spec.ConsumedLevels);
		cellptr->Register_For_Redraw();

		float const vscale = spec.ClearsCell ? 1.35f : (0.95f + 0.04f * static_cast<float>(spec.ConsumedLevels));
		Blue_Tiberium_Lighting(coord, spec.BlastDamage, vscale, false);

		AnimTypeClass const * anim = Combat_Anim(4 * spec.BlastDamage, Rule->C4Warhead, cellptr->Land_Type(), coord);
		if (anim != NULL) {
			new AnimClass(anim, coord);
		}

		int shards = spec.GuaranteedShards;
		if (Percent_Chance(spec.ExtraShardChancePercent)) {
			shards++;
		}
		Spawn_Tiberium_Crystal_Shards(tptr, coord, cell_brightness, shards);

		Explosion_Damage(coord, spec.BlastDamage, 0, Rule->C4Warhead, false);

		AnimType const inviso_id = AnimTypeClass::From_Name("INVISO");
		if (inviso_id != ANIM_NONE) {
			for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
				Coord adjacent = Adjacent_Coord_With_Height(coord, dir);
				adjacent.Z = Map[adjacent].Get_Height();

				CellClass * adjacent_ptr = &Map[adjacent];
				TiberiumType const adj_tib = adjacent_ptr->Tiberium_Type_Here();
				if (adj_tib == TIBERIUM_NONE || adjacent_ptr->Overlay == OVERLAY_NONE) {
					continue;
				}
				TiberiumClass const * adj_tptr = Tiberiums[adj_tib];
				OverlayTypeClass const * adj_optr = OverlayTypes[adjacent_ptr->Overlay];
				if (adj_tptr == NULL || adj_optr == NULL || !adj_optr->IsChainReaction) {
					continue;
				}
				bool const adj_blue = Is_Blue_Tiberium_Type(adj_tptr);
				if (BlueTibMath::Can_Neighbor_Propagate(adjacent_ptr->OverlayData, adj_tptr->FrameCount, adj_blue)
					&& Percent_Chance(spec.NeighborChancePercent)) {
					int const delay = adj_blue
						? Random_Pick(spec.NeighborDelayMinTicks, spec.NeighborDelayMaxTicks)
						: Random_Pick(TICKS_PER_SECOND, 8 * TICKS_PER_SECOND);
					new AnimClass(AnimTypes[inviso_id], adjacent, delay);
				}
			}
		}

		if (was_full && cellptr->Overlay != OVERLAY_NONE) {
			tptr->Queue_Growth(cell);
		}
		return;
	}

	if (cellptr->OverlayData > 1) {
		Coord coord = cellptr->Cell_Coord();
		if (Percent_Chance(5 * cellptr->OverlayData > 0 ? 5 * cellptr->OverlayData : 0)) {
			int amount = cellptr->OverlayData / 2;
			int damage = amount * tptr->Power;
			bool grow = false;
			if (cellptr->OverlayData >= OVERLAYDATA_TIBERIUM_MAX) {
				grow = true;
			}
			cellptr->OverlayData -= amount;
			cellptr->Register_For_Redraw();

			if (is_blue) {
				Blue_Tiberium_Lighting(coord, damage, 1.0f, false);
			}
			AnimTypeClass const * anim = Combat_Anim(4 * damage, Rule->C4Warhead, cellptr->Land_Type(), coord);
			if (anim != NULL) {
				new AnimClass(anim, coord);
			}
			Explosion_Damage(coord, damage, 0, Rule->C4Warhead, false);

			AnimType const inviso_id = AnimTypeClass::From_Name("INVISO");
			if (inviso_id != ANIM_NONE) {
				for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir++){
					Coord adjacent = Adjacent_Coord_With_Height(coord, dir);
					adjacent.Z = Map[adjacent].Get_Height();

					CellClass * adjacent_ptr = &Map[adjacent];
					if (adjacent_ptr->Tiberium_Type_Here() != TIBERIUM_NONE && adjacent_ptr->OverlayData > 2 && Percent_Chance(80)) {
						if (AnimTypeClass const * anim = AnimCreate::Resolve_Indexed(inviso_id, AnimTypes.Count() > 0 ? &AnimTypes[0] : nullptr, AnimTypes.Count())) {
							new AnimClass(anim, adjacent, Random_Pick(TICKS_PER_SECOND, 8 * TICKS_PER_SECOND));
						}
					}
				}
			}

			if (grow) {
				tptr->Queue_Growth(cell);
			}
		}
	}
}


/// <summary>
/// Determines the distance between two points, ignoring a slight height difference.
/// This routine is used when explosion damage is being dealt out, so that a victim
/// perched a fraction of a level above or below the blast is not judged to be further
/// away than one standing level with it.
/// </summary>
/// <returns>Returns with the distance between the two coordinates.</returns>
inline static int Explosion_Distance(Coord const & coord1, Coord const & coord2)
{
	int z1 = coord1.Z;
	int z2 = coord2.Z;
	if (abs(z2 - z1) < LEVEL_LEPTON_H) {
		z2 = coord1.Z;
	}
	return(Coord(coord1.X - coord2.X, coord1.Y - coord2.Y, z1 - z2).Length());
}


static void Apply_Cell_Overlay_Damage(
	Cell const & target_cell,
	Coord const & fx_coord,
	int strength,
	TechnoClass * source,
	WarheadTypeClass const * warhead,
	bool dochainreaction,
	bool can_damage_bridge)
{
	CellClass * const cellptr = &Map[target_cell];
	if (cellptr->Overlay == OVERLAY_NONE) {
		return;
	}
	OverlayTypeClass const * const optr = OverlayTypes[cellptr->Overlay];

	if (optr->IsChainReaction && (!optr->IsTiberium || warhead->IsTiberiumDestroyer) && dochainreaction) {
		Achievements_Note_Hazard(fx_coord, source, ACH_HAZARD_CHAIN);
		Chain_Reaction_Damage(target_cell);
		cellptr->Reduce_Tiberium(strength / 10);
	}

	if (optr->IsWall || (Overlay_Is_Any_Low_Bridge(cellptr->Overlay) && can_damage_bridge)) {
		DamageFX::Cell_Hit(fx_coord, strength, warhead);	// Render-only scorch on the piece.
	}

	if (optr->IsWall && (warhead->IsWallDestroyer || (warhead->IsWoodDestroyer && optr->Armor == ARMOR_WOOD))) {
		cellptr->Reduce_Wall(warhead->IsWallAbsoluteDestroyer ? -1 : strength);
	}

	if (cellptr->Overlay == OVERLAY_NONE) {
		TechnoClass::Remove_Target(cellptr);
	}
}


static void Apply_Cell_Smudges_And_Anims(
	Cell const & target_cell,
	int cell_range,
	int cell_dist,
	WarheadTypeClass const * warhead)
{
	double const scorch_chance = CombatSpread::Effective_Cell_Chance(warhead->ScorchChance, cell_range, cell_dist, warhead->ScorchPercentAtMax);
	double const crater_chance = CombatSpread::Effective_Cell_Chance(warhead->CraterChance, cell_range, cell_dist, warhead->CraterPercentAtMax);
	double const anim_chance = CombatSpread::Effective_Cell_Chance(warhead->CellAnimChance, cell_range, cell_dist, warhead->CellAnimPercentAtMax);
	int const custom_anim_count = warhead->CellAnim.Count();
	int const anim_count = (custom_anim_count > 0) ? custom_anim_count : Rule->OnFire.Count();

	CombatSpread::CellEffectOutcome const outcome = CombatSpread::Evaluate_Cell_Effects(
		scorch_chance,
		crater_chance,
		anim_chance,
		anim_count > 0,
		[](double prob) { return Probability_Of(prob); });

	if (!outcome.SpawnScorch && !outcome.SpawnCrater && !outcome.SpawnAnim) {
		return;
	}

	Coord cell_coord = target_cell.As_Coord();
	cell_coord.Z = Map.Get_Height_GL(cell_coord);

	if (outcome.SpawnScorch) {
		SmudgeTypeClass::Scorch_The_Ground(cell_coord, 100, 100, false);
	} else if (outcome.SpawnCrater) {
		SmudgeTypeClass::Crater_The_Ground(cell_coord, 100, 100, false);
	}
	if (outcome.SpawnAnim) {
		int const index = Random_Pick(0, anim_count - 1);
		AnimTypeClass const * const anim = (custom_anim_count > 0) ? warhead->CellAnim[index] : Rule->OnFire[index];
		if (anim != NULL) {
			new AnimClass(anim, cell_coord);
		}
	}
}


/***********************************************************************************************
 * Explosion_Damage -- Inflict an explosion damage affect.                                     *
 *                                                                                             *
 *    Processes the collateral damage affects typically caused by an                           *
 *    explosion.                                                                               *
 *                                                                                             *
 * INPUT:   coord    -- The coordinate of ground zero.                                         *
 *                                                                                             *
 *          strength -- Raw damage points at ground zero.                                      *
 *                                                                                             *
 *          source   -- Source of the explosion (who is responsible).                          *
 *                                                                                             *
 *          warhead  -- The kind of explosion to process.                                      *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   This routine can consume some time and will affect the AI                       *
 *             of nearby enemy units (possibly).                                               *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/16/1991 JLB : Created.                                                                 *
 *   11/30/1991 JLB : Uses coordinate system.                                                  *
 *   12/27/1991 JLB : Radius of explosion damage effect.                                       *
 *   04/13/1994 JLB : Streamlined.                                                             *
 *   04/16/1994 JLB : Warhead damage type modifier.                                            *
 *   04/17/1994 JLB : Cleaned up.                                                              *
 *   06/20/1994 JLB : Uses object pointers to distribute damage.                               *
 *   06/20/1994 JLB : Source is a pointer.                                                     *
 *   06/18/1996 JLB : Strength could be negative for healing effects.                          *
 *=============================================================================================*/
void Explosion_Damage(Coord const & coord, int strength, TechnoClass * source, WarheadTypeClass const * warhead, bool dochainreaction)
{
	Cell								cell;		// Cell number under explosion.
	ObjectClass *						object;		// Working object pointer.
	DynamicVectorClass<ObjectClass *>	objects;	// Maximum number of objects that can be damaged.
	int									distance;	// Distance to unit.
	int									range;		// Damage effect radius.

	if (Scen->Special.IsInert || warhead == NULL) return;

	if (warhead->SeedTiberium >= 0 && warhead->SeedTiberium < Tiberiums.Count()) {
		Cell const center = coord.As_Cell();
		int const seedradius = SuperWeaponTypeClass::Seed_Radius(source, warhead->SeedRadius);
		int planted = 0;
		for (int y = -seedradius; y <= seedradius; y++) {
			for (int x = -seedradius; x <= seedradius; x++) {
				Cell const seedcell(center.X + x, center.Y + y);
				if (abs(x) + abs(y) <= seedradius && Map.In_Local_Radar(seedcell) && Map[seedcell].Cell_Building() == NULL) {
					planted += Map[seedcell].Place_Tiberium((TiberiumType)warhead->SeedTiberium, warhead->SeedStage) ? 1 : 0;
				}
			}
		}
		DebugString("SeedTiberium: %s at %d,%d planted %d cells\n", warhead->Name(), center.X, center.Y, planted);
	}

	if (!strength && !warhead->IsWebby) return;

	if (strength > 0) {
		SimCrowd::On_Explosion(coord, strength, source, warhead);
		RoadTraffic::On_Explosion(coord, strength);
		GpuCrowds::Blast(coord, strength, warhead);
	}

	Coord damage_coord = coord;
	if (warhead->IsSnapToCellCenter) {
		CombatSpread::Snap_XY_To_Cell_Center(damage_coord.X, damage_coord.Y, CELL_LEPTON_W, CELL_LEPTON_H);
	}
	bool const use_cell_spread = CombatSpread::Use_Cell_Spread(warhead->CellSpread);
	range = CombatSpread::Range_Leptons(warhead->CellSpread, CELL_LEPTON_W);
	int const cell_radius = use_cell_spread ? CombatSpread::Search_Cell_Radius(range, CELL_LEPTON_W) : 1;
	int const air_limit = use_cell_spread ? std::max(CELL_LEPTON_W, range * 2 + CELL_LEPTON_W) : CELL_LEPTON_W;
	cell = damage_coord.As_Cell();

	CellClass * cellptr = &Map[cell];

	if (CombatSpread::Should_Collect_Airborne(warhead->IsVolumetric, Map.Get_Height_GL(cell), damage_coord.Z)) {
		extern bool Phase2_Optimisations;
		int index;

		if (Phase2_Optimisations) {
			for (index = 0; index < Aircraft.Count(); index++) {
				AircraftClass * aircraft = Aircraft[index];

				if (aircraft->IsActive && aircraft->IsDown && aircraft->Strength > 0) {
					Coord const pos = aircraft->PositionCoord;
					if (std::abs(damage_coord.X - pos.X) < air_limit
						&& std::abs(damage_coord.Y - pos.Y) < air_limit
						&& std::abs(damage_coord.Z - pos.Z) < air_limit) {
						distance = damage_coord.Distance_To(pos);
						if (distance < air_limit) {
							objects.Delete(aircraft);
							objects.Add(aircraft);
						}
					}
				}
			}

			std::vector<InfantryClass *> const & jumpjets = SimCache::JumpJet_Infantry();
			for (size_t jj_idx = 0; jj_idx < jumpjets.size(); jj_idx++) {
				InfantryClass * infantry = jumpjets[jj_idx];

				if (infantry->IsActive && SimCache::Is_Flying_Capable_Infantry(infantry) && infantry->IsDown && infantry->Strength > 0) {
					Coord const pos = infantry->PositionCoord;
					if (std::abs(damage_coord.X - pos.X) < air_limit
						&& std::abs(damage_coord.Y - pos.Y) < air_limit
						&& std::abs(damage_coord.Z - pos.Z) < air_limit) {
						distance = damage_coord.Distance_To(pos);
						if (distance < air_limit) {
							objects.Delete(infantry);
							objects.Add(infantry);
						}
					}
				}
			}

			std::vector<UnitClass *> const & flyers = SimCache::Flying_Units();
			for (size_t fl_idx = 0; fl_idx < flyers.size(); fl_idx++) {
				UnitClass * unit = flyers[fl_idx];

				if (unit->IsActive && SimCache::Is_Flying_Capable_Unit(unit) && unit->IsDown && unit->Strength > 0) {
					Coord const pos = unit->PositionCoord;
					if (std::abs(damage_coord.X - pos.X) < air_limit
						&& std::abs(damage_coord.Y - pos.Y) < air_limit
						&& std::abs(damage_coord.Z - pos.Z) < air_limit) {
						distance = damage_coord.Distance_To(pos);
						if (distance < air_limit) {
							objects.Delete(unit);
							objects.Add(unit);
						}
					}
				}
			}
		} else {
			for (index = 0; index < Aircraft.Count(); index++) {
				AircraftClass * aircraft = Aircraft[index];

				if (aircraft->IsActive) {
					if (aircraft->IsDown && aircraft->Strength > 0) {
						distance = damage_coord.Distance_To(aircraft->PositionCoord);
						if (distance < air_limit) {
							objects.Delete(aircraft);
							objects.Add(aircraft);
						}
					}
				}
			}

			for (index = 0; index < Infantry.Count(); index++) {
				InfantryClass * infantry = Infantry[index];

				if (infantry->IsActive && SimCache::Is_Flying_Capable_Infantry(infantry)) {
					if (infantry->IsDown && infantry->Strength > 0) {
						distance = damage_coord.Distance_To(infantry->PositionCoord);
						if (distance < air_limit) {
							objects.Delete(infantry);
							objects.Add(infantry);
						}
					}
				}
			}

			for (index = 0; index < Units.Count(); index++) {
				UnitClass * unit = Units[index];

				if (unit->IsActive && SimCache::Is_Flying_Capable_Unit(unit)) {
					if (unit->IsDown && unit->Strength > 0) {
						distance = damage_coord.Distance_To(unit->PositionCoord);
						if (distance < air_limit) {
							objects.Delete(unit);
							objects.Add(unit);
						}
					}
				}
			}
		}

	}

	CellClass *cptr = cellptr;
	bool const can_damage_bridge = (warhead != NULL && warhead->IsWallDestroyer && Scen->Special.IsDestroyBridges);
	if (can_damage_bridge) {
		DamageFX::Explosion_Hit(coord, strength, warhead);
	}
	ObjectClass *impacto;
	bool isbridge = false;
	int const elev_bridge_h = (cptr->IsUnderBridge && cptr->Is_Overlay_Elevated_Rail())
		? cptr->Bridge_Height_Leptons(damage_coord) : 0;
	bool const hit_bridge = cptr->IsUnderBridge && (cptr->Is_Overlay_Elevated_Rail()
		? (elev_bridge_h > 0 && damage_coord.Z >= Map.Get_Height_GL(damage_coord) + std::max(LEVEL_LEPTON_H / 2, elev_bridge_h / 2))
		: (damage_coord.Z > Map.Get_Height_GL(damage_coord) + BRIDGE_LEPTON_HEIGHT / 2));
	if (hit_bridge) {
		impacto = cptr->Cell_Bridge_Occupier();
		isbridge = true;
		if (can_damage_bridge) {
			DamageFX::Bridge_Hit(coord, strength, warhead);	// Render-only scorch on the deck.
		}
	} else {
		impacto = cptr->Cell_Occupier(false);
	}

	/*
	**	Fill the list of unit IDs that will have damage
	**	assessed upon them. The units can be lifted from
	**	the cell data directly.
	*/
	if (use_cell_spread) {
		for (int dy = -cell_radius; dy <= cell_radius; dy++) {
			for (int dx = -cell_radius; dx <= cell_radius; dx++) {
				Cell const newcell(cell.X + dx, cell.Y + dy);
				if (!Map.In_Local_Radar(newcell)) {
					continue;
				}
				cptr = &Map[newcell];
				object = cptr->Cell_Occupier(isbridge);
				while (object) {
					if (object != source) {
						if (object->RTTI != RTTI_UNIT || !Scen->Special.IsHarvesterImmune || !Rule->HarvesterUnit.Is_In_List((UnitTypeClass *)object->Class_Of())) {
							objects.Delete(object);
							objects.Add(object);
						}
					}
					object = object->Next;
				}

				if (cptr->Overlay != OVERLAY_NONE && OverlayTypes[cptr->Overlay]->IsVeinholeMonster) {
					VeinholeMonsterClass * veinhole = VeinholeMonsterClass::Get_Monster_At(newcell);
					if (veinhole != NULL) {
						objects.Add(veinhole);
					}
				}
			}
		}
	} else {
		for (FacingType i = FACING_NONE; i < FACING_COUNT; i++) {

			/*
			**	Fetch a pointer to the cell to examine. This is either
			**	an adjacent cell or the center cell. Damage never spills
			**	further than one cell away.
			*/
			if (i != FACING_NONE) {
				cptr = &Map[cell].Adjacent_Cell(i);
			}

			/*
			**	Add all objects in this cell to the list of objects to possibly apply
			**	damage to. The list stops building when the object pointer list becomes
			**	full.  Do not include overlapping objects; selection state can affect
			**	the overlappers, and this causes multiplayer games to go out of sync.
			*/
			object = cptr->Cell_Occupier(isbridge);
			while (object) {
				if (object != source) {
					if (object->RTTI != RTTI_UNIT || !Scen->Special.IsHarvesterImmune || !Rule->HarvesterUnit.Is_In_List((UnitTypeClass *)object->Class_Of())) {
						objects.Delete(object);
						objects.Add(object);
					}
				}
				object = object->Next;
			}

			if (cptr->Overlay != OVERLAY_NONE) {
				if (OverlayTypes[cptr->Overlay]->IsVeinholeMonster) {
					VeinholeMonsterClass * veinhole = VeinholeMonsterClass::Get_Monster_At(cell);
					if (veinhole != NULL) {
						objects.Add(veinhole);
					}
				}
			}
		}
	}

	/*
	**	Sweep through the units to be damaged and damage them. When damaging
	**	buildings, consider a hit on any cell the building occupies as if it
	**	were a direct hit on the building's center.
	*/
	for (int index = 0; index < objects.Count(); index++) {
		object = objects[index];

		object->IsToDamage = false;
		if (object->IsActive && (object->RTTI != RTTI_BUILDING || !((BuildingClass *)object)->Class->IsInvisibleInGame)) {
			if (object->RTTI == RTTI_BUILDING && impacto == object) {
				BuildingClass const * bldg = static_cast<BuildingClass const *>(object);
				int const bldg_height = (bldg->Class != NULL) ? bldg->Class->Lepton_Dimensions().Z : 0;
				distance = BlastHeight::Direct_Building_Distance(damage_coord.Z, bldg->PositionCoord.Z, bldg_height, LEVEL_LEPTON_H);
			} else if (object->RTTI == RTTI_BUILDING && use_cell_spread) {
				BuildingClass const * bldg = static_cast<BuildingClass const *>(object);
				Cell const * list = bldg->Occupy_List();
				int count = 0;
				while (list != NULL && list[count] != REFRESH_EOL) {
					count++;
				}
				distance = CombatSpread::Nearest_Occupied_Cell_Distance(
					count,
					[&](int idx) {
						Coord cell_coord = Cell(bldg->PositionCell + list[idx]).As_Coord();
						cell_coord.Z = bldg->PositionCoord.Z;
						return Explosion_Distance(damage_coord, cell_coord);
					},
					Explosion_Distance(damage_coord, object->Target_Coord()));
			} else {
				distance = Explosion_Distance(damage_coord, object->Target_Coord());
				distance = CombatSpread::Scale_Aircraft_Distance(
					distance,
					object->RTTI == RTTI_AIRCRAFT,
					object->In_Air(),
					Rule->AircraftExplosionHalfDistanceAirborneOnly);
			}
			if (object->Strength > 0 && object->IsDown && !object->IsInLimbo
				&& CombatSpread::Within_Explosion_Range(distance, range, use_cell_spread, Rule->ExplosionEdgeInclusive)
				&& !DamageKeys::Spares_Ally(warhead->AffectsAllies, source != NULL && source->House != NULL, !warhead->AffectsAllies && source != NULL && source->House != NULL && source->House->Is_Ally(object))
				&& !(TechnoClass::Contact_Weapon_Spares(object) && source != NULL && source->Is_Contact_Bite(warhead))) {
				int const scaled = strength * warhead->DamageScale;
				int damage = scaled;
				if (warhead != Rule->IonStormWarhead || !object->Is_Foot() || ((FootClass *)object)->Team == NULL || !((FootClass *)object)->Team->Class->IsIonImmune) {
					// Render-only (shaderfx.h group C): what the player sees of the object is captured
					// before the damage, the reaction recorded with the damage actually dealt.
					ShaderFX::HitInfo const fx_hit = ShaderFX::Hit_Prepare(*object, coord);
					bool const is_soldier = object->RTTI == RTTI_INFANTRY;
					bool const want_kb = Rule->IsInfantryPhysics && is_soldier;
					InfantryPhysics::InfantryResist kb_resist{};
					Coord kb_pos{};
					int kb_id = -1;
					if (is_soldier) {
						InfantryClass const * inf_pre = static_cast<InfantryClass const *>(object);
						kb_id = inf_pre->Fetch_ID();
						kb_pos = inf_pre->PositionCoord;
						kb_resist = InfantryPhysics::Infantry_Mass_And_Resist(
							inf_pre->Class->MaxStrength, inf_pre->Class->IsCyborg, inf_pre->Class->IsDoggie);
					}
					ResultType const fx_result = object->Take_Damage(damage, distance, warhead, source);
					// A split warhead's damage comes back unsplit when the object turned the hit away.
					int const shown = (warhead->DamageSplit > 1 && damage == scaled) ? damage / warhead->DamageSplit : damage;
					// Crusher rollers hit several times a second and draw their own work: only their kills react here.
					bool const is_bite = RollerFX::Is_Bite(source, warhead);
					if (fx_result == RESULT_DESTROYED || !is_bite) {
						ShaderFX::Object_Hit(fx_hit, shown, warhead, fx_result == RESULT_DESTROYED);
						DamageFX::Object_Hit(fx_hit, (fx_result == RESULT_DESTROYED) ? nullptr : object, shown, warhead, fx_result == RESULT_DESTROYED);
						HitSparks::Struck(fx_hit, shown, warhead, source);
					}
					// Whatever the rule says, a soldier the player saw die is thrown on the screen (infantryphysicsfx.h). That
					// depends on this computer's options, so it changes nothing the simulation reads.
					bool const want_body = is_soldier && fx_result == RESULT_DESTROYED && fx_hit.Valid && InfantryPhysicsFX::Enabled();
					if (want_kb || want_body) {
						InfantryPhysics::BlastInput bin;
						bin.KnockbackOverride = warhead->Knockback;
						bin.IsRocker = warhead->IsRocker;
						bin.InfDeath = warhead->InfantryDeath;
						bin.CellSpreadCenti = static_cast<int>(warhead->CellSpread * 100.0);
						bin.IsFire = warhead->IsFire;
						bin.IsEM = warhead->IsEMEffect;
						bin.IsWebby = warhead->IsWebby;
						bin.IsOrganic = warhead->IsOrganic;
						bin.IsContactBite = is_bite;
						bin.RawStrength = strength;
						bin.ShownDamage = shown;
						bin.DistanceLeptons = distance;
						bin.RangeLeptons = range;
						bin.Dx = kb_pos.X - damage_coord.X;
						bin.Dy = kb_pos.Y - damage_coord.Y;
						bin.KnockbackPermille = kb_resist.KnockbackPermille;
						bin.TieSeed = kb_id ^ static_cast<int>(Frame);
						// On the screen every explosion throws the men it kills, a weak one as far as a grenade can; a mod's Knockback= still decides.
						if (want_body && !is_bite && warhead->Knockback < 0 && (warhead->InfantryDeath == 2 || warhead->InfantryDeath == 3)
							&& !warhead->IsEMEffect && !warhead->IsWebby && !warhead->IsOrganic) {
							bin.KnockbackOverride = 100;
							bin.RawStrength = std::max(strength, 90);
						}
						InfantryPhysics::KnockbackState kb{};
						if (InfantryPhysics::Evaluate_Blast_Impulse(bin, kb)) {
							if (want_body) {
								InfantryPhysicsFX::Throw_Killed(*static_cast<InfantryClass const *>(object), warhead->InfantryDeath, kb);
							} else if (want_kb && fx_result != RESULT_DESTROYED && object->IsActive && !object->IsInLimbo && object->IsDown && object->Strength > 0) {
								int const src_house = (source != NULL && source->House != NULL) ? static_cast<int>(source->House->HeapID) : -1;
								int const src_id = source != NULL ? source->Fetch_ID() : -1;
								static_cast<InfantryClass *>(object)->Link_Knockback(kb, src_house, src_id);
							}
						}
					}
				}
			}
		}
	}

	double rocking_force = std::min(strength * 0.01, 4.0);
	if (warhead->IsRocker && rocking_force > 0.3) {
		for (int x = cell.X - 3; x <= cell.X + 3; x++) {
			for (int y = cell.Y - 3; y <= cell.Y + 3; y++) {
				object = isbridge ? Map[Cell(x, y)].Cell_Occupier(true) : Map[Cell(x, y)].Cell_Occupier(false);

				while (object) {
					TechnoClass * techno = Dynamic_Cast<TechnoClass *>(object);
					if (techno != NULL) {
						if (Cell(x, y) == cell && source) {
							Coord tcoord = techno->PositionCoord;

							Coord scoord = source->PositionCoord;
							TPoint3D<float> rockdirf((float)(scoord.X - tcoord.X), (float)(scoord.Y - tcoord.Y), (float)(scoord.Z - tcoord.Z));
							rockdirf = rockdirf.Normalize() * 10;

							tcoord += Coord(rockdirf.X, rockdirf.Y, rockdirf.Z);
							techno->Rock(tcoord, rocking_force);
						} else {
							techno->Rock(coord, rocking_force);
						}
					}
					object = object->Next;
				}
			}
		}
	}

	/*
	**	If there is a wall present at this location, it may be destroyed. Check to
	**	make sure that the warhead is of the kind that can destroy walls.
	*/
	bool const near_ground = std::abs(damage_coord.Z - Map.Get_Height_GL(damage_coord)) < LEVEL_LEPTON_H;
	cellptr = &Map[cell];
	if (near_ground) {
		if (use_cell_spread) {
			for (int dy = -cell_radius; dy <= cell_radius; dy++) {
				for (int dx = -cell_radius; dx <= cell_radius; dx++) {
					Cell const newcell(cell.X + dx, cell.Y + dy);
					if (!Map.In_Local_Radar(newcell)) {
						continue;
					}
					int const cell_dist = newcell.As_Coord().Distance_To(cell.As_Coord());
					if (cell_dist <= range) {
						Apply_Cell_Overlay_Damage(newcell, newcell == cell ? coord : newcell.As_Coord(), strength, source, warhead, dochainreaction, can_damage_bridge);
						Apply_Cell_Smudges_And_Anims(newcell, range, cell_dist, warhead);
					}
				}
			}
		} else {
			Apply_Cell_Overlay_Damage(cell, coord, strength, source, warhead, dochainreaction, can_damage_bridge);
			Apply_Cell_Smudges_And_Anims(cell, 0, 0, warhead);
		}
	}

	/*
	**	If there is a bridge at this location, then it may be destroyed by the
	**	combat damage.
	*/
	bool ion_cannon = warhead == Rule->IonCannonWarhead;
	auto bridge_hit_triggers = [&](CellClass * target_cell) -> bool {
		if (!Rule->IsUseBridgeHealth || target_cell == NULL) {
			return(ion_cannon || Random_Pick(1, Rule->BridgeStrength) < strength);
		}
		double const mod = (Rule->BridgeArmor >= ARMOR_FIRST) ? warhead->Armor_Modifier(Rule->BridgeArmor) : 1.0;
		BridgeHealth::HitOutcome const outcome = BridgeHealth::Apply_Hit(target_cell->BridgeHealth, Rule->BridgeStrength, strength, mod, ion_cannon);
		target_cell->BridgeHealth = outcome.RemainingHealth;
		return(outcome.TriggerDamageStep);
	};
	if (Scen->Special.IsDestroyBridges && warhead->IsWallDestroyer) {

		IsometricTileType ittype1 = IsometricTileType(cellptr->ITType - IsometricTileTypeClass::BridgeSet + 1);
		CellClass * bridge_deck = cellptr->Get_Bridge_Deck_CellClass();

		if (bridge_deck && bridge_deck->Is_Overlay_Bridge() || cellptr->Is_Narrow_Bridge_Target() ||
			ittype1 == IsometricTileTypeClass::BridgeMiddle1 + 0 || ittype1 == IsometricTileTypeClass::BridgeMiddle1 + 1 ||
			ittype1 == IsometricTileTypeClass::BridgeMiddle1 + 2 || ittype1 == IsometricTileTypeClass::BridgeMiddle1 + 3 ||
			ittype1 == IsometricTileTypeClass::BridgeMiddle2 + 0 || ittype1 == IsometricTileTypeClass::BridgeMiddle2 + 1 ||
			ittype1 == IsometricTileTypeClass::BridgeMiddle2 + 2 || ittype1 == IsometricTileTypeClass::BridgeMiddle2 + 3) {
			if (!cellptr->IsUnderBridge || coord.Z <= BRIDGE_LEPTON_HEIGHT + LEVEL_LEPTON_H * (cellptr->Height + 1) && coord.Z > BRIDGE_LEPTON_HEIGHT + LEVEL_LEPTON_H * (cellptr->Height - 2)) {
				if (warhead->IsWallDestroyer && bridge_hit_triggers(cellptr)) {
					bool bridge_damaged = false;
					int tries=4;
					do {
						bridge_damaged = Map.Damage_Bridge(cell);
						tries--;
						if (bridge_damaged) {
							break;
						}
					} while (ion_cannon && tries > 0);

					if (bridge_damaged) {
						TechnoClass::Remove_Target(cellptr);
						Achievements_Note_Hazard(coord, source, ACH_HAZARD_BRIDGE);
					}
					Point2D point;
					TacticalMap->Coord_To_Pixel(coord, point);
					TacticalMap->Register_Dirty_Area(Rect(point.X - 128, point.Y - 128, 256, 256), false);
				}
			}
		}

		IsometricTileType ittype2 = IsometricTileType(cellptr->ITType - IsometricTileTypeClass::TrainBridgeSet + 1);

		if (bridge_deck && bridge_deck->Is_Overlay_Rail_Bridge() ||
			ittype2 == IsometricTileTypeClass::BridgeMiddle1 + 0 || ittype2 == IsometricTileTypeClass::BridgeMiddle1 + 1 ||
			ittype2 == IsometricTileTypeClass::BridgeMiddle1 + 2 || ittype2 == IsometricTileTypeClass::BridgeMiddle1 + 3 ||
			ittype2 == IsometricTileTypeClass::BridgeMiddle2 + 0 || ittype2 == IsometricTileTypeClass::BridgeMiddle2 + 1 ||
			ittype2 == IsometricTileTypeClass::BridgeMiddle2 + 2 || ittype2 == IsometricTileTypeClass::BridgeMiddle2 + 3) {
			if (!cellptr->IsUnderBridge || coord.Z <= BRIDGE_LEPTON_HEIGHT + LEVEL_LEPTON_H * (cellptr->Height + 1) && coord.Z > BRIDGE_LEPTON_HEIGHT + LEVEL_LEPTON_H * (cellptr->Height - 2)) {
				if (warhead->IsWallDestroyer && bridge_hit_triggers(cellptr)) {
					bool bridge_damaged = false;
					int tries=4;
					do {
						bridge_damaged = Map.Damage_Bridge(cell);
						tries--;
						if (bridge_damaged) {
							break;
						}
					} while (ion_cannon && tries > 0);

					if (bridge_damaged) {
						TechnoClass::Remove_Target(cellptr);
						Achievements_Note_Hazard(coord, source, ACH_HAZARD_BRIDGE);
					}
					Point2D point;
					TacticalMap->Coord_To_Pixel(coord, point);
					TacticalMap->Register_Dirty_Area(Rect(point.X - 96, point.Y - 96, 192, 192), false);
				}
			}
		}

		if (near_ground && Overlay_Is_Standing_Low_Bridge(cellptr->Overlay)) {
			if (bridge_hit_triggers(cellptr)) {
				bool destroyed = Map.Damage_Low_Bridge(cell);
				Map.Damage_Low_Bridge(cell);
				if (destroyed) {
					TechnoClass::Remove_Target(cellptr);
				}
			}
		}
	}

	if (near_ground && cellptr->Overlay != OVERLAY_NONE && OverlayTypes[cellptr->Overlay]->IsExplosive) {
		cellptr->Register_For_Redraw();
		cellptr->Overlay = OVERLAY_NONE;
		cellptr->Recalc_Attributes();
		Map.Update_Cell_Zone(cellptr->CellID);
		Map.Update_Cell_Subzones(cellptr->CellID);
		TechnoClass::Remove_Target(cellptr);

		new AnimClass(Rule->BarrelExplode, coord);
		Explosion_Damage(coord, Rule->AmmoCrateDamage, NULL, Rule->C4Warhead, true);
		for (int i = 0; i < Rule->BarrelDebris.Count(); i++) {
			if (Percent_Chance(15)) {
				new VoxelAnimClass(Rule->BarrelDebris[i], coord);
				break;
			}
		}
		if (Percent_Chance(25) && Rule->BarrelParticle != NULL) {
			ParticleSystemClass * psys = new ParticleSystemClass(Rule->BarrelParticle, coord);
			psys->Spawn_Held_Particle(coord, coord);
		}

		static FacingType _part_facings[] = { FACING_N, FACING_E, FACING_S, FACING_W };

		for (int f = 0; f < ARRAY_SIZE(_part_facings); f++) {
			Coord adjacent = Adjacent_Coord_With_Height(coord, _part_facings[f]);
			if (Map[adjacent].Overlay != OVERLAY_NONE && OverlayTypes[Map[adjacent].Overlay]->IsExplosive) {
				if (AnimTypeClass const * anim = AnimCreate::Resolve_Indexed(AnimTypeClass::From_Name("FIRE3"), AnimTypes.Count() > 0 ? &AnimTypes[0] : nullptr, AnimTypes.Count())) {
					new AnimClass(anim, adjacent, Random_Pick(1, 3) + 3);
				}
			}
		}
	}

	if (near_ground && strength > warhead->DeformThreshhold) {
		if (Percent_Chance((strength * 0.01) * warhead->Deform * 100.0) && !(Map[coord].IsUnderBridge && coord.Z >= Map[coord].Bridge_Height_Leptons(coord) + Map.Get_Height_GL(coord))) {
			CliffFX::SoilCause const cause((warhead == Rule->IonStormWarhead) ? SoilMath::CAUSE_STORM : SoilMath::CAUSE_EXPLOSION);	// Render only.
			Map.Deform_Terrain(coord.As_Cell(), false);
		}
	}

	if (near_ground && cellptr->Is_Tile_Destroyable_Cliff()) {
		if (Percent_Chance(Rule->CollapseChance)) {
			Map.Collapse_Cliff(cellptr);
		}
	}

	if (warhead->Particle) {
		ParticleSystemClass * psys;
		if (warhead->Particle->BehavesLike == PSYS_BEHAVIOR_GAS) {
			psys = GasSystem;
		} else {
			psys = new ParticleSystemClass(warhead->Particle, coord);
		}
		ParticleClass * particle = (psys != NULL) ? psys->Spawn_Held_Particle(coord, coord) : NULL;
		if (particle != NULL) {
			particle->CreditHouse = (source != NULL && source->House != NULL) ? source->House->HeapID : GameModes::Kill_Credit();
		}
	}

	bool const on_high_bridge = (Map[damage_coord].IsUnderBridge && damage_coord.Z >= Map[damage_coord].Bridge_Height_Leptons(damage_coord) + Map.Get_Height_GL(damage_coord));
	if (IceDamage::Can_Explosion_Attempt_Crack(Scen->IsIceDestruction, near_ground, warhead->IsWallDestroyer || warhead->IsFire, on_high_bridge)) {
		if (!IceDamage::Needs_Strength_Roll(Rule->IceStrength) || IceDamage::Roll_Cracks_Ice(Rule->IceStrength, strength, Random_Pick(0, Rule->IceStrength))) {
			Map.DirtyIceCells.Clear();
			if (Map.Crack_Ice(cellptr, NULL)) {
				Map.Recalc_Ice_Cells();
				Achievements_Note_Hazard(coord, source, ACH_HAZARD_ICE);
			}
		}
	}
}


/***********************************************************************************************
 * Combat_Anim -- Determines explosion animation to play.                                      *
 *                                                                                             *
 *    This routine is called when a projectile impacts. This routine will determine what       *
 *    animation should be played.                                                              *
 *                                                                                             *
 * INPUT:   damage   -- The amount of damage this warhead possess (warhead size).              *
 *                                                                                             *
 *          warhead  -- The type of warhead.                                                   *
 *                                                                                             *
 *          land     -- The land type that this explosion is over. Sometimes, this makes       *
 *                      a difference (especially over water).                                  *
 *                                                                                             *
 * OUTPUT:  Returns with the animation to play. If no animation is to be played, then          *
 *          ANIM_NONE is returned.                                                             *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/19/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
AnimTypeClass const * Combat_Anim(int damage, WarheadTypeClass const * warhead, LandType land, Coord const & coord)
{
	enum {
		DAMAGE_PER_SPLASH_ANIM = 35,
		DAMAGE_PER_EXPLOSION_ANIM = 25
	};

	/*
	**	For cases of no damage or invalid warhead, don't have any
	**	animation effect at all.
	*/
	if (damage == 0 || warhead == NULL) {
		return(NULL);
	}

	if (land == LAND_WATER && warhead->IsConventional && !(Map[coord].IsUnderBridge && coord.Z >= Map[coord].Bridge_Height_Leptons(coord) + Map.Get_Height_GL(coord))) {
		if (Rule->SplashList.Count()) {
			int val = std::min(std::max(damage, 0), DAMAGE_PER_SPLASH_ANIM * Rule->SplashList.Count() - 1);
			return(Rule->SplashList[val / DAMAGE_PER_SPLASH_ANIM]);
		}
		return(NULL);
	}

	if (warhead->ExplosionSet.Count()) {
		if (warhead->IsEMEffect) {
			return(warhead->ExplosionSet[Random_Pick(0, warhead->ExplosionSet.Count() - 1)]);
		}
		int val = std::min(std::max(damage, 0), DAMAGE_PER_EXPLOSION_ANIM * warhead->ExplosionSet.Count() - 1);
		return(warhead->ExplosionSet[val / DAMAGE_PER_EXPLOSION_ANIM]);
	}

	return(NULL);
}


/// <summary>
/// Creates the lighting flash of an explosion.
/// This routine is called alongside the explosion animation so that a bright warhead
/// briefly lights up the terrain around the blast.
/// </summary>
/// <param name="coord">The coordinate the blast is centered upon.</param>
/// <param name="damage">The strength of the blast, which governs the size of the flash.</param>
/// <param name="forced">Should the flash occur even if the warhead is not a bright one?</param>
void Combat_Lighting(Coord coord, int damage, WarheadTypeClass const * warhead, bool forced)
{
	/*
	 * Forced flashes come from projectile detonations, which already laid their cosmetic
	 * layers (BulletClass::Detonate). Every other caller is a blast of its own: a destroyed
	 * unit or building, a crash, a scripted or storm explosion. Render-side only.
	 */
	if (!forced) {
		CombatFX::Blast(coord, damage, warhead);
		ShaderFX::Blast_Note(coord, damage, warhead);
	}

	bool const ion_wh = (warhead != NULL && warhead == Rule->IonCannonWarhead);
	bool const c4_wh = (warhead != NULL && warhead == Rule->C4Warhead);
	if (forced || ion_wh || c4_wh || (warhead != NULL && (warhead->IsBright || warhead->IsEMEffect))) {
		int const size = WarheadFX::Flash_Size(damage, (warhead != NULL) ? warhead->CombatLightSize : 0.0);

		new SpotLightClass(coord, size);

		// Glow scales with the clamped flash size; the raw damage was scaled by 64 above.
		if (ion_wh || (warhead != NULL && (warhead == Rule->IonStormWarhead || warhead->IsEMEffect))) {
			LightSourceClass::Register_Explosion_Light(coord, size * 3, 450, 1050, 1500, ion_wh ? 8 : 5);
		} else if (warhead != NULL && (_stricmp(warhead->IniName, "PlasmaWH") == 0 || _stricmp(warhead->IniName, "Gas") == 0)) {
			LightSourceClass::Register_Explosion_Light(coord, size * 3, 450, 1300, 450, 5);
		} else {
			LightSourceClass::Register_Explosion_Light(coord, size * 3);
		}
	}
}


/***********************************************************************************************
 * Wide_Area_Damage -- Apply wide area damage to the map.                                      *
 *                                                                                             *
 *    This routine will apply damage to a very wide area on the map. The damage will be        *
 *    spread out from the coordinate specified by the radius specified. The amount of damage   *
 *    will attenuate according to the distance from center.                                    *
 *                                                                                             *
 * INPUT:   coord    -- The coordinate that the explosion damage will center about.            *
 *                                                                                             *
 *          radius   -- The radius of the explosion.                                           *
 *                                                                                             *
 *          damage   -- The amount of damage to apply at the center location.                  *
 *                                                                                             *
 *          source   -- Pointer to the purpetrator of the damage (if any).                     *
 *                                                                                             *
 *          warhead  -- The type of warhead that is causing the damage.                        *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/26/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void Wide_Area_Damage(Coord const & coord, LEPTON radius, int rawdamage, TechnoClass * source, WarheadTypeClass const * warhead)
{
	if (warhead == NULL) return;

	int cell_radius = (radius + CELL_LEPTON_W-1) / CELL_LEPTON_W;
	Cell cell = coord.As_Cell();

	if (rawdamage > warhead->DeformThreshhold) {
		if (Percent_Chance((rawdamage * 0.01) * warhead->Deform * 100.0)) {
			Map.Deform_Terrain(coord.As_Cell(), false);
		}
	}

	for (int x = -cell_radius; x <= cell_radius; x++) {
		for (int y = -cell_radius; y <= cell_radius; y++) {
			int xpos = cell.X + x;
			int ypos = cell.Y + y;

			/*
			**	If the potential damage cell is outside of the map bounds,
			**	then don't process it. This unusual check method ensures that
			**	damage won't wrap from one side of the map to the other.
			*/
			if ((unsigned)xpos > MAP_CELL_W) {
				continue;
			}
			if ((unsigned)ypos > MAP_CELL_H) {
				continue;
			}
			Cell tcell = Cell(xpos, ypos);
			if (!Map.In_Radar(tcell)) continue;

			int dist_from_center = Distance(Coord(x+cell_radius, y+cell_radius), Coord(cell_radius, cell_radius));
			double damagemod = 1;
			if (dist_from_center > 0) {
				damagemod = 1.0 / ((double)cell_radius / dist_from_center);
			}
			Coord tcoord = tcell.As_Coord();
			tcoord.Z = Map.Get_Height_GL(tcoord.As_Cell());
			Explosion_Damage(tcoord, rawdamage * damagemod, source, warhead);
		}
	}
}


/// <summary>
/// Determines the pitch to launch a ballistic projectile at.
/// This is the routine the weapon code calls when it wants to lob something at a target.
/// It takes the solution from Calculate_Projectile_Angle and turns it into a pitch the launcher
/// can be aimed with, correcting the flat solution when it would send the shot skyward.
/// </summary>
/// <param name="high_arc">Should the shot be lobbed rather than fired flat?</param>
/// <param name="speed">The speed the projectile will be launched at.</param>
/// <param name="distance">The horizontal distance to the target.</param>
/// <param name="height">The height of the target relative to the launch point.</param>
/// <param name="gravity">The gravity that will act upon the projectile.</param>
/// <param name="pitch">Reference to the pitch to be filled in.</param>
/// <returns>bool; Was a firing solution found?</returns>
bool Calculate_Projectile_Pitch(bool high_arc, int speed, int distance, int height, double gravity, DirType & pitch)
{
	/*
	 * Try launching the projectile as requested.
	 */
	double angle;
	if (Calculate_Projectile_Angle(high_arc, speed, distance, height, gravity, angle)) {

		/*
		 * The high arc always goes upwards, so just return the angle.
		 */
		if (high_arc) {
			pitch = DirType(angle);
			return(true);
		}

		/*
		 * The low arc solution can also come back pointing upwards, which makes no sense for
		 * a flat shot. Solving again for a slightly greater distance reveals which way it
		 * points: a smaller angle means the solution is the wrong way round and is reversed.
		 */
		// This fails if the target is at the very end of the range.
		double test;
		if (Calculate_Projectile_Angle(false, speed, distance + 1, height, gravity, test) && test < angle) {
			pitch = DirType(-angle);
		} else {
			pitch = DirType(angle);
		}
		return(true);
	}
	return(false);
}


/// <summary>
/// Determines the elevation angle for a ballistic shot.
/// This routine solves the projectile equation for the angle that will drop the shot onto
/// the target. A reachable target usually has two answers -- a flat fast one and a lobbed
/// one -- and the caller says which of them it wants.
/// </summary>
/// <param name="high_arc">Should the lobbed solution be returned rather than the flat one?</param>
/// <param name="speed">The speed the projectile will be launched at.</param>
/// <param name="distance">The horizontal distance to the target.</param>
/// <param name="height">The height of the target relative to the launch point.</param>
/// <param name="gravity">The gravity that will act upon the projectile.</param>
/// <param name="angle">Reference to the angle, in radians, to be filled in.</param>
/// <returns>bool; Was a firing solution found?</returns>
bool Calculate_Projectile_Angle(bool high_arc, int speed, int distance, int height, double gravity, double & angle)
{
	if (speed <= 0) {
		return(false);
	}

	double dx = (double)distance;
	if (dx == 0.0) {
		dx = 0.001; /// Avoid division by zero
	}
	double dy = (double)height;
	double v = (double)speed;

	double dy2 = dy * dy;
	double vsq = v * v;
	double base = vsq - (dy * gravity);
	double g2 = gravity * gravity;
	double dx2 = dx * dx;

	/*
	 * Check if the equation has solutions.
	 */
	double value = (v * v * vsq)
				 - (2 * vsq * dy * gravity)
				 - (g2 * dx2);

	/*
	 * Ensure we're not trying to divide by zero.
	 */
	double denominator = ((dy2 / dx2) + 1.0) * 2;

	if (value < 0.0 || denominator == 0.0) {
		return(false); /// No valid trajectory
	}

	double numerator = !high_arc ? base + std::sqrt(value)
								  : base - std::sqrt(value);

	value = numerator / denominator;

	if (value >= 0.0) {
		/// Calculate the angle
		angle = std::acos(std::clamp(std::sqrt(value) / v, 0.0, 1.0));
		return(true);
	}
	return(false);
}


/// <summary>
/// Determines the launch speed needed to cover a range.
/// This routine is used by artillery style weapons to pick a muzzle velocity that will
/// carry the shot out as far as the target sits.
/// </summary>
/// <param name="range">The distance the projectile must cover.</param>
/// <param name="gravity">The gravity that will act upon the projectile.</param>
/// <returns>Returns with the speed to launch the projectile at.</returns>
MPHType Calculate_Projectile_Speed(int range, double gravity)
{
	return((MPHType)(int)std::sqrt((double)range * gravity * 1.2));
}


/// <summary>
/// Can a ballistic projectile reach the target at all?
/// This routine is used before a lobbed weapon is allowed to fire so that the object does
/// not line up a shot that gravity will never let it complete.
/// </summary>
/// <param name="speed">The speed the projectile would be launched at.</param>
/// <param name="distance">The horizontal distance to the target.</param>
/// <param name="height">The height of the target relative to the launch point.</param>
/// <param name="gravity">The gravity that will act upon the projectile.</param>
/// <returns>bool; Does a firing solution exist?</returns>
bool Is_Projectile_Trajectory_Valid(int speed, int distance, int height, double gravity)
{
	double v = (double)speed;
	double dx = (double)distance;
	if (dx == 0.0) dx = 0.001; /// Avoid division by zero
	double dy = (double)height;

	double y2 = dy * dy;
	double vsq = v * v;
	double g2 = gravity * gravity;
	double x2 = dx * dx;

	/*
	 * Check if the equation has solutions.
	 */
	double discriminant = (v * v * vsq)
						- (2 * vsq * dy * gravity)
						- (g2 * x2);

	if (discriminant < 0.0) {
		return(false);
	}

	/*
	 * Ensure we're not trying to divide by zero.
	 */
	double denominator = 2 * ((y2 / x2) + 1.0);
	if (denominator == 0.0) {
		return(false); /// No valid trajectory
	}

	double base = vsq - (dy * gravity);

	if (((base + std::sqrt(discriminant)) / denominator) >= 0.0 ||
		((base - std::sqrt(discriminant)) / denominator) >= 0.0) {
		return(true); /// Valid trajectory exists
	}
	return(false); /// No valid trajectory
}


/// <summary>
/// Fetches the Z adjustment to display an explosion with.
/// Explosion animations are nudged toward the viewer so that the blast draws over the
/// object it is consuming instead of disappearing behind it.
/// </summary>
/// <returns>Returns with the Z adjustment to hand to the animation.</returns>
int Get_Explosion_Z(Coord coord)
{
	return(-15);
}


/// <summary>
/// Fetches the gravity that acts upon a floating projectile.
/// Bullets marked as floaters drift toward their target rather than plummeting, so the
/// firing and trajectory routines use this gentler pull in place of the rule gravity.
/// </summary>
/// <returns>Returns with the gravity to use for a floating projectile.</returns>
double Get_Floater_Gravity(void)
{
	return(Rule->Gravity * 0.5);
}
