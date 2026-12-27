/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

/*
**	Tiberium flora (modernization batch 14): vegetation mutated by Tiberium exposure.
**
**	Exposure. Every VisitInterval frames each terrain object that has a TiberiumMutatesTo
**	successor (or is already mutated) samples the cells within Radius of itself. A cell with
**	Tiberium counts its growth stage + 1 (1..12; a blossom tree's own cell counts 12), a vein
**	cell counts VeinExposure, and the cell is weighted by closeness (Radius + 1 - distance:
**	own cell 3, ring one 2, ring two 1). A sample of at least MinSample is added to the
**	object's TiberiumExposure; a smaller one lets the exposure decay by 1/64 per visit, so
**	trees beside a stray crystal or two never turn.
**
**	Threshold. The first visit that counts draws the object's threshold from the sim RNG,
**	uniformly in [InfestMin, InfestMax] (or [CrystalMin, CrystalMax] for an infested object).
**	When the exposure reaches it, the object swaps its type in place to the successor: same
**	cell, same occupation bits and foundation (the table refuses a successor that differs),
**	same health ratio. Exposure and threshold restart from zero for the next stage. An
**	infested object adds InfestedSelfExposure to its own sample, so it keeps ripening
**	slowly even after the field beside it is harvested.
**
**	Seeding. Mutated objects act as weak blossom trees: each visit has a per-mille chance
**	(InfestedSeedChance / CrystalSeedChance) to plant a stage-0 patch of the Tiberium that
**	dominated the last sample (Riparius when none) in one random empty adjacent cell, only
**	where Tiberium may germinate and only when the scenario allows Tiberium to spread.
**
**	Undergrowth. A theater with an [Undergrowth] table has belts of changed plants and trees
**	round every field from the start of a random map, hundreds of them. There Tiberium still
**	changes them step by step, but none adds exposure to itself, seeds, or becomes a blossom
**	tree, so the belts bring a map no more Tiberium. The rule holds for the whole theater: a
**	map keeps nothing of its flora but the types, so nobody can tell who changed a tree.
**	These are the only theaters where LogicClass::AI makes the visits.
**
**	Determinism. Visiting order is the terrain list order restricted to index % interval ==
**	Frame % interval; RNG draws happen only in that order; all maths is integer. The state is
**	two ints in TerrainClass that are saved and CRC'd in the slots of the old Unused1/Unused2.
**
**	Defaults (tuned at 15 logic frames per second, one visit every 3 seconds):
**	  a tree on the edge of a mature field samples ~150-220 -> infested after ~4-12 min,
**	  crystallized ~6-20 min later; a tree inside a field roughly twice as fast; a tree next
**	  to a single young patch (sample < 12) never.
*/
#include "always.h"
#include "tibflora.h"

#include "_map.h"
#include "_rules.h"
#include "_tactica.h"
#include "cell.h"
#include "globals.h"
#include "ini.h"
#include "lightcon.h"
#include "mapgen.h"
#include "rules.h"
#include "scenario.h"
#include "scheme.h"
#include "tactical.h"
#include "terrain.h"
#include "terrtype.h"
#include "tiberium.h"
#include "wallsight.h"

#include <algorithm>
#include <vector>


namespace
{
	struct TableStruct
	{
		CCINIClass const * Source = NULL;
		int TypeCount = -1;
		bool HasFlora = false;
		std::vector<signed char> Stage;
		std::vector<short> Next;
		std::vector<short> Previous;
		std::vector<short> BlossomTypes;
		TiberiumFlora::SettingsStruct Settings{};
	};

	TableStruct _Table;
	int _Revision = 0;


	void Read_Settings(CCINIClass const & ini, TiberiumFlora::SettingsStruct & s)
	{
		static char const * const SECTION = "TiberiumFlora";
		s.Enabled = ini.Get_Bool(SECTION, "Enabled", true);
		s.VisitInterval = std::clamp(ini.Get_Int(SECTION, "VisitInterval", 45), 1, 900);
		s.Radius = std::clamp(ini.Get_Int(SECTION, "Radius", 2), 0, 4);
		s.MinSample = std::max(1, ini.Get_Int(SECTION, "MinSample", 3));
		s.VeinExposure = std::clamp(ini.Get_Int(SECTION, "VeinExposure", 6), 0, 12);
		s.InfestMin = std::max(1, ini.Get_Int(SECTION, "InfestThresholdMin", 1800));
		s.InfestMax = std::max(s.InfestMin, ini.Get_Int(SECTION, "InfestThresholdMax", 4800));
		s.CrystalMin = std::max(1, ini.Get_Int(SECTION, "CrystalThresholdMin", 3600));
		s.CrystalMax = std::max(s.CrystalMin, ini.Get_Int(SECTION, "CrystalThresholdMax", 9600));
		s.BlossomMin = std::max(1, ini.Get_Int(SECTION, "BlossomThresholdMin", 4800));
		s.BlossomMax = std::max(s.BlossomMin, ini.Get_Int(SECTION, "BlossomThresholdMax", 12000));
		s.InfestedSelfExposure = std::max(0, ini.Get_Int(SECTION, "InfestedSelfExposure", 24));
		s.CrystalSelfExposure = std::max(0, ini.Get_Int(SECTION, "CrystalSelfExposure", 36));
		s.InfestedSeedChance = std::clamp(ini.Get_Int(SECTION, "InfestedSeedChance", 4), 0, 1000);
		s.CrystalSeedChance = std::clamp(ini.Get_Int(SECTION, "CrystalSeedChance", 15), 0, 1000);
	}


	/*
	**	Builds the per-type table from the rules and terrain types the game is running with. It is kept until
	**	Rules_Changed drops it.
	*/
	TableStruct const & Table(void)
	{
		CCINIClass const * ini = RuleINI;
		int count = TerrainTypes.Count();
		if (_Table.Source == ini && _Table.TypeCount == count) {
			return(_Table);
		}

		_Table.Source = ini;
		_Table.TypeCount = count;
		_Table.HasFlora = false;
		_Table.Stage.assign(std::max(count, 0), 0);
		_Table.Next.assign(std::max(count, 0), -1);
		_Table.Previous.assign(std::max(count, 0), -1);
		_Table.BlossomTypes.clear();
		TiberiumFlora::SettingsStruct defaults{};
		_Table.Settings = defaults;

		if (ini == NULL) {
			return(_Table);
		}
		Read_Settings(*ini, _Table.Settings);

		// Collect classic Riparius blossom trees (TIBTRE01..03) as final Stage 2 -> Riparius targets.
		static char const * const RIPARIUS_TREES[] = { "TIBTRE01", "TIBTRE02", "TIBTRE03" };
		for (char const * name : RIPARIUS_TREES) {
			TerrainType const id = TerrainTypeClass::From_Name(name);
			if (id != TERRAIN_NONE && id >= 0 && id < count) {
				TerrainTypeClass const * btype = TerrainTypes[id];
				if (btype != NULL && btype->IsTiberiumSpawn && !btype->IsVeinhole && !btype->IsWaterBased && btype->Foundation == BSIZE_11) {
					_Table.BlossomTypes.push_back((short)id);
				}
			}
		}
		if (_Table.BlossomTypes.empty()) {
			for (int i = 0; i < count; i++) {
				TerrainTypeClass const * btype = TerrainTypes[i];
				if (btype != NULL && btype->IsTiberiumSpawn && !btype->IsVeinhole && !btype->IsWaterBased && btype->Foundation == BSIZE_11) {
					_Table.BlossomTypes.push_back((short)i);
				}
			}
		}

		for (int i = 0; i < count; i++) {
			TerrainTypeClass const * type = TerrainTypes[i];
			if (type == NULL) continue;

			int stage = std::clamp(ini->Get_Int(type->Name(), "TiberiumFloraStage", 0), 0, 2);
			_Table.Stage[i] = (signed char)stage;
			if (stage > 0) _Table.HasFlora = true;

			char buffer[64];
			if (ini->Get_String(type->Name(), "TiberiumMutatesTo", "", buffer, sizeof(buffer)) > 0) {
				TerrainType next = TerrainTypeClass::From_Name(buffer);
				if (next != TERRAIN_NONE && next != i && next < count) {
					TerrainTypeClass const * ntype = TerrainTypes[next];
					/*
					**	The swap happens in place: foundation and water-boundness must match, and
					**	neither side may be a veinhole. Riparius blossom trees (IsTiberiumSpawn)
					**	and differing infantry sub-position bits are handled safely by Mutate_To.
					*/
					if (ntype != NULL &&
						ntype->Foundation == type->Foundation &&
						ntype->IsWaterBased == type->IsWaterBased &&
						!ntype->IsVeinhole &&
						!type->IsTiberiumSpawn && !type->IsVeinhole) {
						_Table.Next[i] = (short)next;
						if (_Table.Previous[next] < 0) _Table.Previous[next] = (short)i;
					} else {
						DebugString("TiberiumFlora: %s -> %s refused (foundation/type incompatible).\n", type->Name(), buffer);
					}
				}
			}
		}
		return(_Table);
	}

	bool Can_Blossom_Into_Riparius(TerrainTypeClass const * type, TableStruct const & t)
	{
		return(type != NULL && !t.BlossomTypes.empty() && !type->IsTiberiumSpawn && !type->IsVeinhole
			&& !type->IsWaterBased && type->Foundation == BSIZE_11);
	}
}


TiberiumFlora::SettingsStruct const & TiberiumFlora::Settings(void)
{
	return(Table().Settings);
}


void TiberiumFlora::Rules_Changed(void)
{
	_Table.Source = NULL;
	_Table.TypeCount = -1;
	_Revision++;
}


int TiberiumFlora::Revision(void)
{
	return(_Revision);
}


int TiberiumFlora::Stage(TerrainTypeClass const * type)
{
	if (type == NULL) return(0);
	TableStruct const & t = Table();
	int id = type->HeapID;
	if (id < 0 || id >= (int)t.Stage.size()) return(0);
	return(t.Stage[id]);
}


TerrainTypeClass * TiberiumFlora::Next(TerrainTypeClass const * type)
{
	if (type == NULL) return(NULL);
	TableStruct const & t = Table();
	int id = type->HeapID;
	if (id < 0 || id >= (int)t.Next.size() || t.Next[id] < 0) return(NULL);
	return(TerrainTypes[t.Next[id]]);
}


TerrainTypeClass const * TiberiumFlora::First(TerrainTypeClass const * type)
{
	if (type == NULL) return(NULL);
	TableStruct const & t = Table();
	int id = type->HeapID;
	if (id < 0 || id >= (int)t.Previous.size()) return(type);
	// The rules may name a ring of types, so no more steps than a chain has.
	for (int steps = 0; steps < 3 && t.Previous[id] >= 0; steps++) {
		id = t.Previous[id];
	}
	return(TerrainTypes[id]);
}


bool TiberiumFlora::Any(void)
{
	return(Table().HasFlora);
}


ConvertClass * TiberiumFlora::Drawer(CellClass const & cell)
{
	if (Tiberiums.Count() <= TIBERIUM_RIPARIUS) return(NULL);
	// Sample the cell and its 5-cell blight neighborhood (covering containment curbs & decon shoulders)
	// so mutated flora beside Blue Tiberium (Vinifera/Cruentus) reflects the local field's colour scheme.
	TiberiumType chosen = TIBERIUM_RIPARIUS;
	Cell const center = cell.CellID;
	if (Map.In_Radar(center)) {
		constexpr int REACH = 5;
		int weights[4] = { 0, 0, 0, 0 };
		for (int dy = -REACH; dy <= REACH; ++dy) {
			for (int dx = -REACH; dx <= REACH; ++dx) {
				Cell const probe(center.X + dx, center.Y + dy);
				if (!Map.In_Radar(probe)) continue;
				TiberiumType const t = Map[probe].Tiberium_Type_Here();
				if (t >= 0 && t < 4 && t < Tiberiums.Count()) {
					int const dist = std::max(std::abs(dx), std::abs(dy));
					weights[t] += (REACH + 1 - dist);
				}
			}
		}
		int best = weights[TIBERIUM_RIPARIUS];
		for (int t = 0; t < 4 && t < Tiberiums.Count(); ++t) {
			if (weights[t] > best) {
				best = weights[t];
				chosen = static_cast<TiberiumType>(t);
			}
		}
	}
	TiberiumClass const * tib = Tiberiums[chosen];
	if (tib == NULL || tib->Color < 0 || tib->Color >= ColorSchemes.Count()) {
		tib = Tiberiums[TIBERIUM_RIPARIUS];
	}
	if (tib == NULL || tib->Color < 0 || tib->Color >= ColorSchemes.Count()) return(NULL);
	ColorScheme * scheme = ColorSchemes[tib->Color];
	if (scheme == NULL) return(NULL);
	int r_tint, g_tint, b_tint;
	cell.Display_Tint(r_tint, g_tint, b_tint);
	ConvertClass * drawer = scheme->Converter_For_Tint(r_tint, g_tint, b_tint);
	if (drawer == NULL) drawer = scheme->Converter;
	return(drawer);
}


void TiberiumFlora::Reset(void)
{
	_Table = TableStruct();
}


void TiberiumFlora::AI(void)
{
	TableStruct const & t = Table();
	if (!t.Settings.Enabled) return;

	int const interval = t.Settings.VisitInterval;
	int const count = Terrains.Count();
	for (int index = (int)((unsigned)Frame % (unsigned)interval); index < count; index += interval) {
		TerrainClass * terrain = Terrains[index];
		if (terrain != NULL) {
			terrain->Tiberium_Flora_Logic();
		}
	}
}


/// <summary>
/// One exposure visit of this terrain object (see the notes at the top of tibflora.cpp).
/// Simulation code: integer maths, sim RNG only, called in terrain list order.
/// </summary>
void TerrainClass::Tiberium_Flora_Logic(void)
{
	if (Class == NULL || IsInLimbo || !IsActive || Strength <= 0 || IsCrumbling || IsOnFire) return;

	TableStruct const & t = Table();
	int const stage = TiberiumFlora::Stage(Class);
	TerrainTypeClass * next = TiberiumFlora::Next(Class);
	bool const is_barren = RMG_Has_Undergrowth();
	bool const can_blossom = (next == NULL && stage == 2 && !is_barren && Can_Blossom_Into_Riparius(Class, t));
	if (next == NULL && !can_blossom && (stage == 0 || is_barren)) return;

	TiberiumFlora::SettingsStruct const & s = t.Settings;

	/*
	**	Sample the Tiberium around the object.
	*/
	Cell const center = Get_Cell();
	int sample = 0;
	int species_weight[4] = {0, 0, 0, 0};
	int const radius = s.Radius;
	for (int dy = -radius; dy <= radius; dy++) {
		for (int dx = -radius; dx <= radius; dx++) {
			Cell c(center.X + dx, center.Y + dy);
			if (!Map.In_Radar(c)) continue;
			CellClass const & cell = Map[c];
			int amount = 0;
			TiberiumType tib = cell.Tiberium_Type_Here();
			if (tib != TIBERIUM_NONE) {
				amount = (cell.Overlay != OVERLAY_NONE) ? std::clamp((int)cell.OverlayData + 1, 1, 12) : 12;
			} else if (cell.Overlay == OVERLAY_VEINS) {
				amount = s.VeinExposure;
			}
			if (amount <= 0) continue;
			int const dist = std::max(std::abs(dx), std::abs(dy));
			int const weighted = amount * (radius + 1 - dist);
			sample += weighted;
			if (tib >= 0 && tib < 4) species_weight[tib] += weighted;
		}
	}
	if (stage == 1 && !is_barren) {
		sample += s.InfestedSelfExposure;
	} else if (stage == 2 && !is_barren && (next != NULL || can_blossom)) {
		sample += s.CrystalSelfExposure;
	}

	/*
	**	Accumulate towards the next stage (normal -> infested -> crystallized -> Riparius blossom tree).
	*/
	if (next != NULL || can_blossom) {
		if (sample >= s.MinSample) {
			if (TiberiumThreshold <= 0) {
				int const lo = (stage == 0) ? s.InfestMin : ((stage == 1) ? s.CrystalMin : s.BlossomMin);
				int const hi = (stage == 0) ? s.InfestMax : ((stage == 1) ? s.CrystalMax : s.BlossomMax);
				TiberiumThreshold = lo + ((hi > lo) ? Scen->RandomNumber(0, hi - lo) : 0);
			}
			TiberiumExposure = std::min(TiberiumExposure + sample, 0x3FFFFFFF);
		} else if (TiberiumExposure > 0) {
			TiberiumExposure -= std::max(1, TiberiumExposure >> 6);
		}

		if (TiberiumThreshold > 0 && TiberiumExposure >= TiberiumThreshold) {
			TerrainTypeClass * target = next;
			if (target == NULL && can_blossom) {
				int const pick = (t.BlossomTypes.size() > 1)
					? Scen->RandomNumber(0, (int)t.BlossomTypes.size() - 1)
					: 0;
				target = TerrainTypes[t.BlossomTypes[pick]];
			}
			if (target != NULL && Mutate_To(target)) {
				return;
			}
		}
	}

	/*
	**	Mutated vegetation seeds Tiberium next to itself now and then.
	*/
	if (stage > 0 && !is_barren && Scen->Special.IsTSpread) {
		int const chance = (stage == 1) ? s.InfestedSeedChance : s.CrystalSeedChance;
		if (chance > 0 && Scen->RandomNumber(0, 999) < chance) {
			FacingType facing = FacingType(Scen->RandomNumber(0, FACING_COUNT - 1));
			CellClass & adjacent = Map[center].Adjacent_Cell(facing);
			if (Map.In_Radar(adjacent.CellID) && adjacent.Overlay == OVERLAY_NONE) {
				/*
				**	Seed the Tiberium that dominated the sample (Riparius by default);
				**	Cruentus never grows, so it seeds Riparius as well.
				*/
				TiberiumType seed = TIBERIUM_RIPARIUS;
				int best = 0;
				for (int k = 0; k < 4; k++) {
					if (species_weight[k] > best && k != TIBERIUM_CRUENTUS && k < Tiberiums.Count()) {
						best = species_weight[k];
						seed = TiberiumType(k);
					}
				}
				if (seed < Tiberiums.Count() && Tiberiums[seed] != NULL && Tiberiums[seed]->Overlay != NULL) {
					adjacent.Place_Tiberium(seed, 0);
				}
			}
		}
	}
}


/// <summary>
/// Swaps this terrain object to another type in place: same cell, footprint and occupation
/// (checked when the table is built), health ratio kept, flora state reset. The area it
/// draws into is dirtied so the cached background redraws it.
/// Low growth may turn into something that blocks its cell. That waits until nobody is in the
/// cell or on the way into it, and the zones follow.
/// </summary>
bool TerrainClass::Mutate_To(TerrainTypeClass * type)
{
	if (type == NULL || type == Class || Class == NULL) return(false);

	int const old_bits = Class->Occupation_Bits(Scen->Theater);
	int const new_bits = type->Occupation_Bits(Scen->Theater);
	bool const bits_changed = (old_bits != new_bits);
	bool const was_down = IsDown;
	Cell const cell = Get_Cell();
	Cell const * const footprint = Occupy_List();

	/*
	**	If the successor changes infantry sub-position occupation bits (e.g. a regular tree
	**	mutating into a Riparius blossom tree), wait while any other occupier stands on this
	**	cell so we never clobber its occupation bits.
	*/
	for (Cell const * list = footprint; bits_changed && was_down && *list != REFRESH_EOL; list++) {
		Cell const place = cell + *list;
		if (!Map.In_Radar(place)) {
			continue;
		}
		unsigned char const new_mask = (unsigned char)(((new_bits & ~old_bits) & 7) << 2);
		if ((Map[place].Flag.Composite & new_mask) != 0) {
			return(false);
		}
		// Vehicles drive over low growth. One on its way in has marked this cell but is listed in the one it comes from.
		if (old_bits == 0 && Map[place].Flag.Occupy.Vehicle) {
			return(false);
		}
		for (ObjectClass const * occ = Map[place].Cell_Occupier(); occ != NULL; occ = occ->Next) {
			if (occ != this) {
				return(false);
			}
		}
	}

	Rect old_rect = Get_Render_Rect();
	std::vector<int> old_passability;
	for (Cell const * list = footprint; *list != REFRESH_EOL; list++) {
		old_passability.push_back(Map[cell + *list].Passability);
	}

	if (bits_changed && was_down) {
		Mark(MARK_UP);
	}

	int const old_max = std::max(1, (int)Class->MaxStrength);
	int const new_max = std::max(1, (int)type->MaxStrength);
	int strength = (int)(((long long)Strength * new_max) / old_max);
	strength = std::clamp(strength, 1, new_max);

	Class = type;
	Strength = strength;
	TiberiumExposure = 0;
	TiberiumThreshold = 0;
	Set_Stage(0);
	Set_Rate(0);

	if (Class->IsTiberiumSpawn && Map.In_Radar(cell) && Map[cell].Tiberium_Type_Here() != TIBERIUM_NONE) {
		Map[cell].Overlay = OVERLAY_NONE;
		Map[cell].OverlayData = 0;
		WallSight::Sync_Cell(cell);
	}

	if (bits_changed && was_down) {
		Mark(MARK_DOWN);
		for (size_t i = 0; !ScenarioInit && i < old_passability.size(); i++) {
			Cell const place = cell + footprint[i];
			if (Map[place].Passability == old_passability[i]) {
				continue;
			}
			if (new_bits == 0) {
				Map.Update_Cell_Zone(place);
			} else {
				Map.Update_Cell_Zone_Constructively(place);
			}
			Map.Update_Cell_Subzones(place);
		}
	}

	// The changed plant glows as its new type does.
	if (!IsInLimbo) {
		Renew_Light_Source();
	}

	if (TacticalMap != NULL) {
		TacticalMap->Coord_To_Pixel(Render_Coord(), RenderPixelPos);
		RenderPixelPos += Point2D(TacticalMap->TacPixelX, TacticalMap->TacPixelY);
		RenderPixelPos.Y += Class->Draw_Fudge();

		Rect new_rect = Get_Render_Rect();
		Rect area = old_rect;
		if (new_rect.Is_Valid()) {
			area = area.Is_Valid() ? Union(area, new_rect) : new_rect;
		}
		if (area.Is_Valid()) {
			TacticalMap->Register_Dirty_Area(area, false);
		}
	}
	return(true);
}
