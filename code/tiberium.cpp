/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#define INCLUDE_COM
#include "always.h"

#include "tiberium.h"

#include "_map.h"
#include "_rules.h"
#include "anim.h"
#include "animtype.h"
#include "astar.h"
#include "ccini.h"
#include "ccrand.h"
#include "cell.h"
#include "findmake.h"
#include "globals.h"
#include "incdec.h"
#include "inline.h"
#include "isotype.h"
#include "overtype.h"
#include "particle.h"
#include "partsys.h"
#include "priority.h"
#include "ptype.h"
#include "resourcepips.h"
#include "rgb.h"
#include "rules.h"
#include "savestamps.h"
#include "savestream.h"
#include "stimer.h"
#include "tiberiumheal.h"
#include "tiboverlay.h"
#include "tibqueue.h"
#include "tibspreadstage.h"
#include "tibworklimit.h"
#include "tileallowlist.h"
#include "scenario.h"
#include "scheme.h"
#include "session.h"
#include "gamemode.h"
#include "ion.h"
#include "_convert.h"
#include "lightcon.h"
#include "sun.h"
#include "swizzle.h"
#include "terrain.h"
#include "terrtype.h"
#include "tracker.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

#define MAX_SPREAD_DELAY	50
#define MAX_GROWTH_DELAY	50
#define MAX_GROWTH_STAGE	11

DynamicVectorClass<TiberiumClass *> Tiberiums;

static bool _HasExplicitTiberiumRulesetMode = false;
static bool _ExplicitTiberiumYRParityMode = false;

// The Classic and CnCNet rules keep the original stepped growth and spread passes, random draws included.
static inline bool Original_Tiberium_Passes(void) { return(!Rulesets::Is_Definitive()); }

static inline bool Modern_Tiberium_Queues(void) { return(Rule != NULL && Rule->IsTiberiumModernQueues); }

static int Tiberium_Spatial_Hash(int x, int y, int salt)
{
	unsigned int h = (unsigned int)(x * 374761393u) ^ (unsigned int)(y * 668265263u) ^ (unsigned int)(salt * 1442695041u);
	h = (h ^ (h >> 13)) * 1274126177u;
	h = h ^ (h >> 16);
	return (int)(h & 0x7FFFFFFFu);
}


/// <summary>
/// Creates a tiberium type.
/// This routine builds a tiberium type and adds it to the master tiberium list. The
/// place it lands at in that list becomes the heap identifier the cells refer to it by.
/// </summary>
/// <param name="ininame">The rules section name this tiberium type is described by.</param>
TiberiumClass::TiberiumClass(char const * ininame) :
	BASECLASS(ininame),
	HeapID(TIBERIUM_NONE),
	SpreadPercentage(0.1),
	GrowthPercentage(0.1),
	SpreadDelay(0),
	GrowthDelay(0),
	CreditValue(0),
	Power(0),
	Color(0),
	Debris(),
	Overlay(NULL),
	FrameCount(0),
	Variety(0),
	RampVariety(0),
	PipIndex(1),
	PipDrawOrder(1),
	IsTiberiumHeal(true),
	HealAmount(TiberiumHeal::USE_DEFAULT_STEP),
	SpreadMax(TibWorkLimit::DEFAULT_SPREAD_MAX),
	GrowthMax(TibWorkLimit::DEFAULT_GROWTH_MAX),
	MinSpreadStage(TibSpreadStage::USE_LEGACY_MIN_STAGE),
	SpreadSpawnStage(TibSpreadStage::USE_LEGACY_SPAWN_STAGE),
	SpreadCount(0),
	SpreadQueue(NULL),
	SpreadState(NULL),
	SpreadNodes(NULL),
	SpreadTimer(),
	GrowthCount(0),
	GrowthQueue(NULL),
	GrowthState(NULL),
	GrowthNodes(NULL),
	GrowthTimer()
{
	HeapID = (TiberiumType)Tiberiums.Count();
	PipIndex = ResourcePips::Default_Pip_Index(HeapID);
	PipDrawOrder = ResourcePips::Default_Pip_Draw_Order(HeapID);
	Tiberiums.Add(this);
	Debris.Clear();
	AbstractTypePtrTracker.Add(this);
}


/// <summary>
/// Destroys the tiberium type.
/// This routine releases the spread and growth tracking data and takes the tiberium type
/// back out of the master tiberium list.
/// </summary>
TiberiumClass::~TiberiumClass(void)
{
	Detach_This_From_All(this);
	AbstractTypePtrTracker.Delete(this);
	Tiberiums.Delete(this);

	Clear_Spread();
	Clear_Growth();
}


/// <summary>
/// Fetches this tiberium type's settings from the rules.
/// This routine reads the spread and growth behavior, the harvest value and power
/// rating, and the artwork the tiberium is drawn and shattered with.
/// </summary>
/// <returns>bool; Was this tiberium type present in the database?</returns>
bool TiberiumClass::Read_INI(CCINIClass const & ini)
{
	if (BASECLASS::Read_INI(ini)) {

		SpreadDelay = ini.Get_Int(IniName, "Spread", SpreadDelay);
		SpreadPercentage = ini.Get_Float(IniName, "SpreadPercentage", SpreadPercentage);
		GrowthDelay = ini.Get_Int(IniName, "Growth", GrowthDelay);
		GrowthPercentage = ini.Get_Float(IniName, "GrowthPercentage", GrowthPercentage);
		CreditValue = ini.Get_Int(IniName, "Value", CreditValue);
		Power = ini.Get_Int(IniName, "Power", Power);
		Color = ini.Get_Scheme_Index(IniName, "Color", Color);
		Debris = TGet_TypeList<AnimTypeClass>(ini, IniName, "Debris", Debris);
		PipIndex = ini.Get_Int(IniName, "PipIndex", PipIndex);
		PipDrawOrder = ini.Get_Int(IniName, "PipDrawOrder", PipDrawOrder);
		IsTiberiumHeal = ini.Get_Bool(IniName, "TiberiumHeal", IsTiberiumHeal);
		HealAmount = TiberiumHeal::Sanitize_Heal_Amount(ini.Get_Int(IniName, "HealAmount", HealAmount));

		switch (ini.Get_Int(IniName, "Image", -1)) {
			case -1:
				break;

			case 2:
				Overlay = OverlayTypes[OVERLAY_LARGE_TIBERIUM01];
				FrameCount = 1;
				Variety = 12;
				break;

			case 3:
				Overlay = OverlayTypes[OVERLAY_TIBERIUM2_01];
				RampVariety = 8;
				FrameCount = 12;
				Variety = 12;
				break;

			case 4:
				Overlay = OverlayTypes[OVERLAY_TIBERIUM3_01];
				RampVariety = 8;
				FrameCount = 12;
				Variety = 12;
				break;

			case 1:
			default:
				Overlay = OverlayTypes[OVERLAY_TIBERIUM01];
				RampVariety = 8;
				FrameCount = 12;
				Variety = 12;
				break;
		}

		Overlay = TGet_Class(ini, IniName, "Overlay", Overlay);
		if (ini.Is_Present(IniName, "Variety")) {
			Variety = std::max(1, ini.Get_Int(IniName, "Variety", Variety));
		}
		if (ini.Is_Present(IniName, "UseSlopes")) {
			RampVariety = ini.Get_Bool(IniName, "UseSlopes", RampVariety > 0) ? 8 : 0;
		}
		if (Overlay != NULL) {
			TibOverlay::Layout const layout = TibOverlay::Validate_Range(Overlay->HeapID, Variety, RampVariety, FrameCount, OverlayTypes.Count());
			if (layout.BaseOverlay < 0) {
				Overlay = NULL;
				Variety = 0;
				RampVariety = 0;
			} else {
				Variety = layout.Variety;
				RampVariety = layout.RampVariety;
				FrameCount = layout.FrameCount;
			}
		}

		SpreadMax = TibWorkLimit::Sanitize_Spread_Limit(ini.Get_Int(IniName, "SpreadMax", SpreadMax));
		GrowthMax = TibWorkLimit::Sanitize_Growth_Limit(ini.Get_Int(IniName, "GrowthMax", GrowthMax));
		if (ini.Is_Present(IniName, "MinSpreadStage")) {
			MinSpreadStage = std::max(0, ini.Get_Int(IniName, "MinSpreadStage", 0));
		}
		if (ini.Is_Present(IniName, "SpreadSpawnStage")) {
			SpreadSpawnStage = std::max(0, ini.Get_Int(IniName, "SpreadSpawnStage", 0));
		}

		return(true);
	}
	return(false);
}


void TiberiumClass::Read_Local_Pips(CCINIClass const & ini)
{
	if (ini.Is_Present(IniName)) {
		PipIndex = ini.Get_Int(IniName, "PipIndex", PipIndex);
		PipDrawOrder = ini.Get_Int(IniName, "PipDrawOrder", PipDrawOrder);
	}
}


/// <summary>
/// Creates the tiberium types the rules ask for.
/// This routine walks the list of tiberium names in the rules and either updates the
/// matching tiberium type or creates a fresh one for each name it finds there.
/// </summary>
bool TiberiumClass::Process(CCINIClass const & ini)
{
	_HasExplicitTiberiumRulesetMode = false;
	_ExplicitTiberiumYRParityMode = false;

	char mode_buf[64];
	if (ini.Get_String("General", "RulesetMode", "", mode_buf, sizeof(mode_buf)) > 0) {
		_HasExplicitTiberiumRulesetMode = true;
		_ExplicitTiberiumYRParityMode = (stricmp(mode_buf, "YRParity") == 0);
	}

	char buffer[24];
	int count = ini.Entry_Count("Tiberiums");
	for (int i = 0; i < count; i++) {
		char const * index = ini.Get_Entry("Tiberiums", i);
		if (ini.Get_String("Tiberiums", index, "", buffer, sizeof(buffer)) > 0) {
			int tibindex = atoi(index);
			if (tibindex < 0) continue;
			TiberiumClass * tib;
			if (tibindex < Tiberiums.Count()) {
				tib = Tiberiums[tibindex];
			} else {
				tib = new TiberiumClass(buffer);
			}
			tib->Read_INI(ini);
		}
	}
	return(true);
}


/// <summary>
/// Adds this tiberium type to the game state checksum.
/// This routine is used by the network sync check to prove that every machine agrees on
/// the tiberium rules in force.
/// </summary>
void TiberiumClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
	crc(SpreadDelay);
	crc(GrowthDelay);
	crc(CreditValue);
	crc(Power);
	crc(Color);
	crc(FrameCount);
	crc(Variety);
	if (!IsTiberiumHeal) {
		crc(IsTiberiumHeal);
	}
	if (HealAmount != TiberiumHeal::USE_DEFAULT_STEP) {
		crc(HealAmount);
	}
	if (SpreadMax != TibWorkLimit::DEFAULT_SPREAD_MAX) {
		crc(SpreadMax);
	}
	if (GrowthMax != TibWorkLimit::DEFAULT_GROWTH_MAX) {
		crc(GrowthMax);
	}
	if (MinSpreadStage >= 0) {
		crc(MinSpreadStage);
	}
	if (SpreadSpawnStage >= 0) {
		crc(SpreadSpawnStage);
	}
}


/// <summary>
/// Fetches the class identifier of the tiberium class.
/// This routine tells the save game loader which kind of object to create when this
/// tiberium type is read back in.
/// </summary>
/// <returns>Returns with S_OK, or E_POINTER if no destination was supplied.</returns>
HRESULT STDMETHODCALLTYPE TiberiumClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_TiberiumClass;
	return(S_OK);
}


/// <summary>
/// Loads this tiberium type from a stream.
/// The spread and growth pools are dropped before the members arrive, since the counts
/// they track are about to be replaced with the saved ones.
/// </summary>
/// <returns>Returns with S_OK if the tiberium type was loaded.</returns>
/// <remarks>The spread and growth systems are not saved, so they come back empty. They
/// must be rebuilt once the game has finished loading.</remarks>
HRESULT STDMETHODCALLTYPE TiberiumClass::Load(IStream * stream)
{
	Clear_Spread();
	Clear_Growth();

	return(Load_Members(stream));
}


/// <summary>
/// Lists the members this tiberium type carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void TiberiumClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(HeapID);
	stream.Serialize(SpreadDelay);
	stream.Serialize(SpreadPercentage);
	stream.Serialize(GrowthDelay);
	stream.Serialize(GrowthPercentage);
	stream.Serialize(CreditValue);
	stream.Serialize(Power);
	stream.Serialize(Color);
	stream.Serialize(Debris);
	stream.Serialize(Overlay);
	stream.Serialize(FrameCount);
	stream.Serialize(Variety);
	stream.Serialize(RampVariety);
	stream.Serialize(SpreadCount);
	// SpreadQueue -- pools sized to the map rather than saved state; Load drops them and the
	// tiberium systems build them again from the map itself.
	// SpreadState
	// SpreadNodes
	stream.Serialize(SpreadTimer);
	stream.Serialize(GrowthCount);
	// GrowthQueue -- the growth pools, dropped and rebuilt the same way.
	// GrowthState
	// GrowthNodes
	stream.Serialize(GrowthTimer);
	if (stream.Version() >= SaveStamps::Unit_And_Economy_Options) {
		stream.Serialize(IsTiberiumHeal);
		stream.Serialize(HealAmount);
		if (stream.Is_Loading()) {
			HealAmount = TiberiumHeal::Sanitize_Heal_Amount(HealAmount);
		}
	} else if (stream.Is_Loading()) {
		IsTiberiumHeal = true;
		HealAmount = TiberiumHeal::USE_DEFAULT_STEP;
	}
	if (stream.Version() >= SaveStamps::Terrain_And_Tiberium_Options) {
		stream.Serialize(SpreadMax);
		stream.Serialize(GrowthMax);
		stream.Serialize(MinSpreadStage);
		stream.Serialize(SpreadSpawnStage);
		if (stream.Is_Loading()) {
			SpreadMax = TibWorkLimit::Sanitize_Spread_Limit(SpreadMax);
			GrowthMax = TibWorkLimit::Sanitize_Growth_Limit(GrowthMax);
			MinSpreadStage = (MinSpreadStage < 0) ? TibSpreadStage::USE_LEGACY_MIN_STAGE : MinSpreadStage;
			SpreadSpawnStage = (SpreadSpawnStage < 0) ? TibSpreadStage::USE_LEGACY_SPAWN_STAGE : SpreadSpawnStage;
		}
	} else if (stream.Is_Loading()) {
		SpreadMax = TibWorkLimit::DEFAULT_SPREAD_MAX;
		GrowthMax = TibWorkLimit::DEFAULT_GROWTH_MAX;
		MinSpreadStage = TibSpreadStage::USE_LEGACY_MIN_STAGE;
		SpreadSpawnStage = TibSpreadStage::USE_LEGACY_SPAWN_STAGE;
	}
}


/// <summary>
/// Removes any reference this tiberium type holds to the specified object.
/// This routine is called when an object is about to leave the game, so that the
/// tiberium type is not left pointing at artwork that no longer exists.
/// </summary>
void TiberiumClass::Detach(AbstractClass const * target, bool all)
{
	for (int i = Debris.Count() -1; i >= 0; i--) {
		if (Debris[i] == target) {
			Debris.Delete_Index(i);
		}
	}

	if (Overlay == target) {
		Overlay = NULL;
	}
}


static constexpr int SMALL_FIELD_DELAY = 30 * TICKS_PER_SECOND;


// Fast growth shortens only the spread of Vinifera; every other type keeps the pace its map was made for.
static int Spread_Pace(TiberiumClass const & type)
{
	bool const is_fast = !Original_Tiberium_Passes() && type.HeapID == TIBERIUM_VINIFERA && Scen->Special.IsTGrowth;
	return(is_fast ? int((int64_t(type.SpreadDelay) * 3) / 10) : type.SpreadDelay);
}


// Would Vinifera seed less than one cell in SMALL_FIELD_DELAY at its own pace? A campaign map keeps that pace until little is left.
static bool Small_Vinifera_Field(TiberiumClass const & type)
{
	if (type.HeapID != TIBERIUM_VINIFERA || type.SpreadQueue == NULL) {
		return(false);
	}
	int const count = type.SpreadQueue->Count();
	return(count <= 20 || (Session.Type != GAME_NORMAL && count * type.SpreadPercentage * SMALL_FIELD_DELAY < Spread_Pace(type)));
}


/// <summary>
/// Handles the spreading logic for every tiberium type.
/// This routine is called from the main game logic and gives each tiberium type a spread
/// pass whenever its spread delay has run out. Scenarios that have tiberium growth
/// switched off are skipped entirely.
/// </summary>
void TiberiumClass::Tiberium_Spread(void)
{
	if (Scen->IsTibGrowth) {
		bool const purist_passes = Original_Tiberium_Passes();
		for (int i = 0; i < Tiberiums.Count(); i++) {
			if (!purist_passes && Tiberiums[i]->SpreadTimer > SMALL_FIELD_DELAY && Small_Vinifera_Field(*Tiberiums[i])) {
				Tiberiums[i]->SpreadTimer = SMALL_FIELD_DELAY;
			}
			if (!Tiberiums[i]->SpreadTimer) {
				Tiberiums[i]->Spread_AI();
			}
		}
	}
}


/// <summary>
/// Starts the tiberium spread system up.
/// This routine is called once the map is ready, so that every tiberium type can build
/// a spread queue for the cells it finds there.
/// </summary>
void TiberiumClass::Init_Tiberium_Spread_System(void)
{
	for (int i = 0; i < Tiberiums.Count(); i++)	{
		Tiberiums[i]->Init_Spread();
	}
}


/// <summary>
/// Shuts the tiberium spread system down.
/// This routine is called when a scenario ends, releasing the spread tracking data held
/// by every tiberium type.
/// </summary>
void TiberiumClass::Deinit_Tiberium_Spread_System(void)
{
	for (int i = 0; i < Tiberiums.Count(); i++)	{
		Tiberiums[i]->Clear_Spread();
	}
}


/// <summary>
/// Returns whether modernized YRParity continuous organic Tiberium growth and tendril
/// spreading is active, preserving classic stepped passes in Purist and solo campaign play.
/// </summary>
bool TiberiumClass::Is_Organic_Growth_Active(void)
{
	if (Session.Type == GAME_NORMAL || !Rulesets::Is_Definitive()) {
		return(false);
	}

	if (_HasExplicitTiberiumRulesetMode) {
		return(_ExplicitTiberiumYRParityMode);
	}

	if (RuleINI != NULL) {
		char mode_buf[64];
		if (RuleINI->Get_String("General", "RulesetMode", "", mode_buf, sizeof(mode_buf)) > 0) {
			_HasExplicitTiberiumRulesetMode = true;
			_ExplicitTiberiumYRParityMode = (stricmp(mode_buf, "YRParity") == 0);
			return(_ExplicitTiberiumYRParityMode);
		}
	}

	return(Rule != NULL && Rule->MaximumQueuedObjects >= 30);
}


/// <summary>
/// Handles the spreading logic for this tiberium type.
/// Replaces coarse timer bursts in YRParity mode with continuous, per-tick deterministic
/// pacing ordered by staggered per-cell priority-queue frame timestamps and neighbor-density
/// tendril diffusion.
/// </summary>
void TiberiumClass::Spread_AI(void)
{
	int const queue_count = SpreadQueue != NULL ? SpreadQueue->Count() : 0;
	bool const purist_passes = Original_Tiberium_Passes();
	bool const small_field = !purist_passes && Small_Vinifera_Field(*this);
	int const base_delay = Spread_Pace(*this);
	int const spread_delay = std::max(1, small_field ? std::min(base_delay, SMALL_FIELD_DELAY) : base_delay);
	if (purist_passes || Modern_Tiberium_Queues()) {
		SpreadTimer = purist_passes ? SpreadDelay : spread_delay;
	}

	if (Modern_Tiberium_Queues()) {
		if (SpreadQueue && SpreadNodes && SpreadState && SpreadQueue->Count() && SpreadPercentage > 0.00001) {
			int const map_cells = Map_Cell_Count();
			int count = small_field ? 1 : TibWorkLimit::Compute_Pass_Cap(SpreadQueue->Count(), SpreadPercentage, SpreadMax);
			count = (abs(Scen->RandomNumber()) % count) + 1;

			int index = 0;
			while (index < count && SpreadQueue->Count() > 0) {
				CellNode * node = SpreadQueue->Extract_Min();
				if (node == NULL) {
					break;
				}
				int const cell_idx = Map_Cell_Index(node->Element);
				if (cell_idx < 0 || cell_idx >= map_cells) {
					continue;
				}
				SpreadState[cell_idx] = false;

				CellClass * cellptr = &Map[node->Element];
				if (cellptr->Tiberium_Type_Here() != HeapID || !cellptr->Can_Tiberium_Spread()) {
					continue;
				}

				int possible_spreads = 0;
				for (FacingType facing = FACING_N; facing < FACING_COUNT; facing++) {
					CellClass & adjacent = cellptr->Adjacent_Cell(facing);
					int const adj_tile = TileAllowlist::Fallback_Tile_Index(adjacent.ITType, IsometricTileTypes.Count(), ISOTILE_FIRST);
					TiberiumClass const * filter_tib = (adj_tile >= 0 && TileAllowlist::Has_Entries(IsometricTileTypes[adj_tile]->AllowedTiberiumsRaw)) ? this : NULL;
					if (adjacent.Can_Tiberium_Germinate(filter_tib)) {
						possible_spreads++;
					}
				}

				if (possible_spreads != 0) {
					cellptr->Spread_Tiberium();
					index++;

					if (possible_spreads > 1) {
						SpreadNodes[cell_idx].Element = cellptr->CellID;
						SpreadNodes[cell_idx].Score = float(TibQueue::Requeue_Spread_Priority(Frame, Scen->RandomNumber()));
						if (SpreadQueue->Insert(SpreadNodes[cell_idx])) {
							SpreadState[cell_idx] = true;
						}
					}
				}
			}
			SpreadCount = SpreadQueue->Count();
		}
		return;
	}

	if (Original_Tiberium_Passes()) {
		if (SpreadQueue && SpreadQueue->Count() && SpreadPercentage > 0.00001) {
			int count = TibWorkLimit::Compute_Pass_Cap(SpreadQueue->Count(), SpreadPercentage, SpreadMax);
			count = (abs(Scen->RandomNumber()) % count) + 1;

			if (SpreadQueue->Count() > Map_Cell_Count() - 20) {
				Recalc_Spread();
			}

			int index = 0;
			CellNode * node = SpreadQueue->Extract_Min();

			while (index < count && node != NULL) {
				CellClass * cellptr = &Map[node->Element];
				int possible_spreads = 0;

				for (FacingType facing = FACING_N; facing < FACING_COUNT; facing++) {
					CellClass & adjacent = cellptr->Adjacent_Cell(facing);
					int const adj_tile = TileAllowlist::Fallback_Tile_Index(adjacent.ITType, IsometricTileTypes.Count(), ISOTILE_FIRST);
					TiberiumClass const * filter_tib = (adj_tile >= 0 && TileAllowlist::Has_Entries(IsometricTileTypes[adj_tile]->AllowedTiberiumsRaw)) ? this : NULL;
					if (adjacent.Can_Tiberium_Germinate(filter_tib)) {
						possible_spreads++;
					}
				}

				if (possible_spreads != 0) {
					cellptr->Spread_Tiberium();
					index++;

					if (possible_spreads > 1) {
						// The original wrote past the node array here; a rebuild already re-queues the cell.
						if (SpreadCount >= Map_Cell_Count()) {
							Recalc_Spread();
						} else {
							SpreadNodes[SpreadCount].Element = cellptr->CellID;
							SpreadNodes[SpreadCount].Score = 0;
							SpreadQueue->Insert(SpreadNodes[SpreadCount++]);
							SpreadState[Map_Cell_Index(cellptr->CellID)] = true;
						}
					}
				} else {
					SpreadState[Map_Cell_Index(cellptr->CellID)] = false;
				}

				if (index < count) {
					node = SpreadQueue->Extract_Min();
				}
			}
		}
		return;
	}

	if (SpreadQueue && SpreadQueue->Count() && SpreadPercentage > 0.00001) {

		int const ion_tib_pct = (Rule != NULL && Rulesets::Is_Definitive() && IonStormClass::Is_Ion_Storm_Active())
			? std::clamp(Rule->IonStormTiberiumGrowthPercent, 100, 300) : 100;
		int const effective_delay = std::max(1, int((int64_t(spread_delay) * 100) / ion_tib_pct));
		if (!Is_Organic_Growth_Active()) {
			SpreadTimer = effective_delay;

			if (SpreadCount >= Map_Cell_Count() - 20) {
				Recalc_Spread();
			}

			int count = small_field ? 1 : std::max(1, (int)(SpreadQueue->Count() * SpreadPercentage));
			if (SpreadMax != TibWorkLimit::DEFAULT_SPREAD_MAX) {
				count = std::min(count, SpreadMax);
			}
			for (int index = 0; index < count && SpreadQueue->Count() > 0; index++) {
				CellNode * node = SpreadQueue->Extract_Min();
				if (node == NULL) break;

				CellClass * cellptr = &Map[node->Element];
				int possible_spreads = 0;

				for (FacingType facing = FACING_N; facing < FACING_COUNT; facing++) {
					CellClass & adjacent = cellptr->Adjacent_Cell(facing);
					if (adjacent.Can_Tiberium_Germinate(this)) {
						possible_spreads++;
					}
				}

				if (possible_spreads != 0) {
					cellptr->Spread_Tiberium();

					if (possible_spreads > 1 && SpreadCount < Map_Cell_Count() - 10) {
						SpreadNodes[SpreadCount].Element = cellptr->CellID;
						SpreadNodes[SpreadCount].Score = float(Frame + abs(Scen->RandomNumber() % MAX_SPREAD_DELAY));
						SpreadQueue->Insert(SpreadNodes[SpreadCount++]);
						SpreadState[Map_Cell_Index(cellptr->CellID)] = true;
					} else {
						SpreadState[Map_Cell_Index(cellptr->CellID)] = false;
					}
				} else {
					SpreadState[Map_Cell_Index(cellptr->CellID)] = false;
				}
			}
			return;
		}

		int spread_ppm = std::max(1, (int)(SpreadPercentage * 10000.0 + 0.5));

		/*
		 * Continuous deterministic integer pacing:
		 * Spread spores smoothly one cell at a time across jittered frame intervals
		 * rather than jumping hundreds of cells on the same SpreadDelay tick.
		 */
		int target_per_cycle_x100 = (queue_count * spread_ppm) / 100;
		int spreads_to_do = 1;
		int next_delay = 1;

		if (target_per_cycle_x100 <= effective_delay * 100) {
			spreads_to_do = 1;
			int mean_interval = (effective_delay * 100) / std::max(100, target_per_cycle_x100);
			int jitter_pct = 70 + (abs(Scen->RandomNumber()) % 61);
			next_delay = std::max(1, (mean_interval * jitter_pct) / 100);
		} else {
			int denom = std::max(1, effective_delay * 100);
			int whole = target_per_cycle_x100 / denom;
			int rem_pct = ((target_per_cycle_x100 % denom) * 100) / denom;
			spreads_to_do = whole + ((abs(Scen->RandomNumber()) % 100) < rem_pct ? 1 : 0);
			spreads_to_do = std::clamp(spreads_to_do, 1, 4);
			next_delay = 1;
		}

		SpreadTimer = small_field ? std::min(next_delay, SMALL_FIELD_DELAY) : next_delay;

		/*
		 * SpreadQueue does not recycle its node pool entries.
		 * Rebuild from the map when the SpreadCount cursor runs low on slots.
		 */
		if (SpreadCount >= Map_Cell_Count() - 32) {
			Recalc_Spread();
		}

		int done = 0;
		int attempts = 0;
		int max_attempts = spreads_to_do * 6 + 4;

		while (done < spreads_to_do && attempts < max_attempts && SpreadQueue->Count() > 0) {
			CellNode * node = SpreadQueue->Extract_Min();
			if (node == NULL) break;
			attempts++;

			CellClass * cellptr = &Map[node->Element];
			int cell_idx = Map_Cell_Index(cellptr->CellID);
			if (cell_idx < 0 || cell_idx >= Map_Cell_Count()) {
				continue;
			}

			if (cellptr->Tiberium_Type_Here() != HeapID || !cellptr->Can_Tiberium_Spread()) {
				SpreadState[cell_idx] = false;
				continue;
			}

			int possible_spreads = 0;
			for (FacingType facing = FACING_N; facing < FACING_COUNT; facing++) {
				CellClass & adjacent = cellptr->Adjacent_Cell(facing);
				if (adjacent.Can_Tiberium_Germinate(this)) {
					possible_spreads++;
				}
			}

			if (possible_spreads != 0) {
				Cell sprouted_cell = cellptr->CellID;
				if (Spread_Organic_Tendril(cellptr, sprouted_cell)) {
					done++;
					possible_spreads--;
					Spawn_Sprout_Visuals(sprouted_cell, true);
				}

				/*
				 * Re-enqueue with a staggered per-cell due-frame timestamp weighted by
				 * local crystal maturity and diffusion density so mature clusters seed
				 * tendrils faster than isolated fringe sprouts.
				 */
				if (possible_spreads > 0 && SpreadCount < Map_Cell_Count() - 16) {
					int diff_permille = (int)(Calculate_Diffusion_Weight(cellptr->CellID) * 1000.0);
					int max_stage = std::max(1, FrameCount - 1);
					int maturity_pct = ((int)cellptr->OverlayData * 100) / max_stage;
					int weight_scale = 150 - (diff_permille * 60) / 1000 - (maturity_pct * 30) / 100;
					int due_offset = std::max(12, (effective_delay * weight_scale) / 100);
					int jitter = abs(Scen->RandomNumber()) % std::max(10, effective_delay / 6);

					SpreadNodes[SpreadCount].Element = cellptr->CellID;
					SpreadNodes[SpreadCount].Score = float(Frame + due_offset + jitter);
					SpreadQueue->Insert(SpreadNodes[SpreadCount++]);
					SpreadState[cell_idx] = true;
				} else {
					SpreadState[cell_idx] = false;
				}
			} else {
				SpreadState[cell_idx] = false;
			}
		}
	}
}


/// <summary>
/// Allocates the tiberium spread tracking data.
/// This routine sets the spread system up for the current map and primes it with every
/// cell that is able to spread. Any previous spread data is discarded first.
/// </summary>
void TiberiumClass::Init_Spread(void)
{
	Clear_Spread();

	int const map_cells = Map_Cell_Count();
	SpreadNodes = new CellNode[map_cells];
	SpreadState = new bool [map_cells];
	SpreadQueue = new PriorityQueueClass<CellNode>(Modern_Tiberium_Queues() ? map_cells + 1 : map_cells);

	Recalc_Spread();
}


/// <summary>
/// Rebuilds the tiberium spread queue from the map.
/// This routine is used when the queue has run out of spare entries. Every cell of this
/// tiberium that is able to spread is enqueued afresh.
/// </summary>
void TiberiumClass::Recalc_Spread(void)
{
	if (SpreadQueue == NULL || SpreadNodes == NULL || SpreadState == NULL) {
		return;
	}

	int const map_cells = Map_Cell_Count();
	SpreadCount = 0;
	SpreadQueue->Clear();

	for (int i = map_cells - 1; i >= 0; i--) {
		SpreadState[i] = false;
	}

	if (Modern_Tiberium_Queues()) {
		Map.Reset_Iterator();
		CellClass * iter = Map.Iterate();
		while (iter) {
			if (iter->Tiberium_Type_Here() == HeapID && iter->Can_Tiberium_Spread()) {
				int const cell_idx = Map_Cell_Index(iter->CellID);
				if (cell_idx >= 0 && cell_idx < map_cells) {
					SpreadNodes[cell_idx].Element = iter->CellID;
					SpreadNodes[cell_idx].Score = float(TibQueue::Rebuild_Priority(Scen->RandomNumber()));
					if (SpreadQueue->Insert(SpreadNodes[cell_idx])) {
						SpreadState[cell_idx] = true;
					}
				}
			}
			iter = Map.Iterate();
		}
		SpreadCount = SpreadQueue->Count();
		return;
	}

	bool organic = Is_Organic_Growth_Active();
	int span = std::max(MAX_SPREAD_DELAY, SpreadDelay);

	Map.Reset_Iterator();
	CellClass * iter = Map.Iterate();
	while (iter) {

		if (iter->Tiberium_Type_Here() == HeapID && iter->Can_Tiberium_Spread() && SpreadCount < Map_Cell_Count() - 4) {
			float score;
			if (organic) {
				int diff_permille = (int)(Calculate_Diffusion_Weight(iter->CellID) * 1000.0);
				int max_stage = std::max(1, FrameCount - 1);
				int maturity_pct = ((int)iter->OverlayData * 100) / max_stage;
				int stagger = ((1000 - diff_permille) * (span / 2)) / 1000 + ((100 - maturity_pct) * (span / 3)) / 100;
				score = float(Frame + stagger + (abs(Scen->RandomNumber()) % std::max(10, span / 4)));
			} else if (Original_Tiberium_Passes()) {
				score = 0.0;
			} else {
				score = float(Frame + abs(Scen->RandomNumber() % MAX_SPREAD_DELAY));
			}

			SpreadNodes[SpreadCount].Element = iter->CellID;
			SpreadNodes[SpreadCount].Score = score;
			SpreadQueue->Insert(SpreadNodes[SpreadCount++]);
			SpreadState[Map_Cell_Index(iter->CellID)] = true;
		}

		iter = Map.Iterate();
	}
}


/// <summary>
/// Frees the tiberium spread tracking data.
/// This routine tears down the spread queue and its bookkeeping, leaving the spread
/// system idle until Init_Spread builds it again.
/// </summary>
void TiberiumClass::Clear_Spread(void)
{
	if (SpreadQueue) {
		SpreadQueue->Clear();
		delete SpreadQueue;
		SpreadQueue = NULL;
	}

	if (SpreadNodes) {
		delete [] SpreadNodes;
		SpreadNodes = NULL;
	}

	if (SpreadState) {
		delete [] SpreadState;
		SpreadState = NULL;
	}

	SpreadCount = 0;
}


/// <summary>
/// Clears the pending spread record for a cell.
/// This routine is called when the contents of a cell change, so that every tiberium
/// type will consider the cell afresh the next time it is offered for spreading.
/// </summary>
void TiberiumClass::Clear_Spread_State(Cell const & cell)
{
	int cellindex = Map_Cell_Index(cell);
	if (cellindex < 0 || cellindex >= Map_Cell_Count()) {
		return;
	}
	for (int i = 0; i < Tiberiums.Count(); i++) {
		if (Tiberiums[i]->SpreadState != NULL) {
			Tiberiums[i]->SpreadState[cellindex] = false;
		}
	}
}


/// <summary>
/// Queues a cell for tiberium spreading.
/// This routine is used when a cell becomes ripe enough to seed its neighbors, so that
/// the spread system will visit it on a later pass.
/// </summary>
void TiberiumClass::Queue_Spread(Cell const & cell)
{
	if (SpreadQueue == NULL || SpreadNodes == NULL || SpreadState == NULL) {
		return;
	}

	int cellindex = Map_Cell_Index(cell);
	if (cellindex < 0 || cellindex >= Map_Cell_Count()) {
		return;
	}

	if (Modern_Tiberium_Queues()) {
		if (Map[cell].Can_Tiberium_Spread() && !SpreadState[cellindex]) {
			SpreadNodes[cellindex].Element = cell;
			SpreadNodes[cellindex].Score = float(TibQueue::Requeue_Spread_Priority(Frame, Scen->RandomNumber()));
			if (SpreadQueue->Insert(SpreadNodes[cellindex])) {
				SpreadState[cellindex] = true;
			}
			SpreadCount = SpreadQueue->Count();
		}
		return;
	}

	if (Map[cell].Can_Tiberium_Spread() && !SpreadState[cellindex]) {

		/*
		 * SpreadQueue does not recycle its entries.
		 * When space runs low, we need to clear and recalculate it.
		 */
		if (SpreadCount >= Map_Cell_Count() - 20) {
			Recalc_Spread();
			if (Original_Tiberium_Passes() ? SpreadCount >= Map_Cell_Count() : (SpreadState[cellindex] || SpreadCount >= Map_Cell_Count() - 4)) {
				return;
			}
		}

		float priority_score;
		if (Is_Organic_Growth_Active()) {
			int span = std::max(MAX_SPREAD_DELAY, SpreadDelay);
			int diff_permille = (int)(Calculate_Diffusion_Weight(cell) * 1000.0);
			int max_stage = std::max(1, FrameCount - 1);
			int maturity_pct = ((int)Map[cell].OverlayData * 100) / max_stage;
			int due_offset = ((1000 - diff_permille) * (span / 2)) / 1000 + ((100 - maturity_pct) * (span / 4)) / 100;
			priority_score = float(Frame + std::max(8, due_offset) + (abs(Scen->RandomNumber()) % std::max(10, span / 5)));
		} else if (Original_Tiberium_Passes()) {
			priority_score = float(Frame + abs(Scen->RandomNumber()) % MAX_SPREAD_DELAY);
		} else {
			priority_score = float(Frame + abs(Scen->RandomNumber() % MAX_SPREAD_DELAY));
		}

		SpreadNodes[SpreadCount].Element = cell;
		SpreadNodes[SpreadCount].Score = priority_score;
		SpreadQueue->Insert(SpreadNodes[SpreadCount++]);
		SpreadState[cellindex] = true;
	}
}


/// <summary>
/// Handles the growth logic for every tiberium type.
/// This routine is called from the main game logic and gives each tiberium type a growth
/// pass whenever its growth delay has run out. Scenarios that have tiberium growth
/// switched off are skipped entirely.
/// </summary>
void TiberiumClass::Tiberium_Growth(void)
{
	if (Scen->IsTibGrowth) {
		for (int i = 0; i < Tiberiums.Count(); i++) {
			if (!Tiberiums[i]->GrowthTimer) {
				Tiberiums[i]->Growth_AI();
				if (Original_Tiberium_Passes()) {
					Tiberiums[i]->GrowthTimer = Tiberiums[i]->GrowthDelay * (Scen->Special.IsTGrowth ? 0.3 : 1.0);
				}
			}
		}
	}
}


/// <summary>
/// Starts the tiberium growth system up.
/// This routine is called once the map is ready, so that every tiberium type can build
/// a growth queue for the cells it finds there.
/// </summary>
void TiberiumClass::Init_Tiberium_Growth_System(void)
{
	for (int i = 0; i < Tiberiums.Count(); i++)	{
		Tiberiums[i]->Init_Growth();
	}
}


/// <summary>
/// Shuts the tiberium growth system down.
/// This routine is called when a scenario ends, releasing the growth tracking data held
/// by every tiberium type.
/// </summary>
void TiberiumClass::Deinit_Tiberium_Growth_System(void)
{
	for (int i = 0; i < Tiberiums.Count(); i++)	{
		Tiberiums[i]->Clear_Growth();
	}
}


/// <summary>
/// Handles the growth logic for this tiberium type.
/// In YRParity mode, eliminates simultaneous batch stage jumps by ripening crystals
/// continuously across staggered per-cell priority-queue frame timestamps weighted by
/// neighbor crystal maturity and Blossom Tree proximity.
/// </summary>
void TiberiumClass::Growth_AI(void)
{
	if (Modern_Tiberium_Queues()) {
		if (!Original_Tiberium_Passes()) {
			GrowthTimer = std::max(1, Scen->Special.IsTGrowth ? (GrowthDelay * 3) / 10 : GrowthDelay);
		}
		if (GrowthQueue && GrowthNodes && GrowthState && GrowthQueue->Count() && GrowthPercentage > 0.00001) {
			int const map_cells = Map_Cell_Count();
			int const max_stage = (FrameCount > 0) ? std::max(1, FrameCount - 1) : MAX_GROWTH_STAGE;
			int count = TibWorkLimit::Compute_Pass_Cap(GrowthQueue->Count(), GrowthPercentage, GrowthMax);
			count = (abs(Scen->RandomNumber()) % count) + 1;

			int index = 0;
			while (index < count && GrowthQueue->Count() > 0) {
				CellNode * node = GrowthQueue->Extract_Min();
				if (node == NULL) {
					break;
				}
				int const cell_idx = Map_Cell_Index(node->Element);
				if (cell_idx < 0 || cell_idx >= map_cells) {
					continue;
				}
				GrowthState[cell_idx] = false;

				CellClass * cellptr = &Map[node->Element];
				if (cellptr->Tiberium_Type_Here() != HeapID || !cellptr->Can_Tiberium_Grow()) {
					continue;
				}

				cellptr->Grow_Tiberium();
				index++;

				if (cellptr->OverlayData < max_stage) {
					GrowthNodes[cell_idx].Element = node->Element;
					GrowthNodes[cell_idx].Score = float(TibQueue::Requeue_Growth_Priority(Frame, Scen->RandomNumber()));
					if (GrowthQueue->Insert(GrowthNodes[cell_idx])) {
						GrowthState[cell_idx] = true;
					}
				}
				Queue_Spread(node->Element);
			}
			GrowthCount = GrowthQueue->Count();
		}
		return;
	}

	if (Original_Tiberium_Passes()) {
		if (GrowthQueue && GrowthQueue->Count() && GrowthPercentage > 0.00001) {
			int count = TibWorkLimit::Compute_Pass_Cap(GrowthQueue->Count(), GrowthPercentage, GrowthMax);
			count = (abs(Scen->RandomNumber()) % count) + 1;

			if (GrowthQueue->Count() > Map_Cell_Count() - 2 * count) {
				Recalc_Growth();
			}

			int index = 0;
			CellNode * node = GrowthQueue->Extract_Min();

			while (index < count && node != NULL) {
				CellClass * cellptr = &Map[node->Element];

				if (cellptr->Tiberium_Type_Here() == HeapID) {
					cellptr->Grow_Tiberium();

					if (cellptr->OverlayData < MAX_GROWTH_STAGE) {
						// The original wrote past the node array here; a rebuild already re-queues the cell.
						if (GrowthCount >= Map_Cell_Count()) {
							Cell grown = node->Element;
							Recalc_Growth();
							Queue_Spread(grown);
						} else {
							GrowthNodes[GrowthCount].Element = node->Element;
							GrowthNodes[GrowthCount].Score = float(Frame + abs(Scen->RandomNumber() % MAX_GROWTH_DELAY));
							GrowthState[Map_Cell_Index(node->Element)] = true;
							GrowthQueue->Insert(GrowthNodes[GrowthCount++]);
							Queue_Spread(node->Element);
						}
					} else {
						GrowthState[Map_Cell_Index(node->Element)] = false;
					}
				}

				index++;
				if (index < count) {
					node = GrowthQueue->Extract_Min();
				}
			}
		}
		return;
	}

	if (GrowthQueue && GrowthQueue->Count() && GrowthPercentage > 0.00001) {

		int effective_delay = std::max(1, Scen->Special.IsTGrowth ? (GrowthDelay * 3) / 10 : GrowthDelay);
		if (Rule != NULL && Rulesets::Is_Definitive() && IonStormClass::Is_Ion_Storm_Active() && Rule->IonStormTiberiumGrowthPercent > 100) {
			effective_delay = std::max(1, (effective_delay * 100) / std::clamp(Rule->IonStormTiberiumGrowthPercent, 100, 300));
		}
		int max_stage = std::max(1, FrameCount - 1);

		if (!Is_Organic_Growth_Active()) {
			GrowthTimer = effective_delay;

			if (GrowthCount >= Map_Cell_Count() - 20) {
				Recalc_Growth();
			}

			int count = std::max(1, (int)(GrowthQueue->Count() * GrowthPercentage));
			if (GrowthMax != TibWorkLimit::DEFAULT_GROWTH_MAX) {
				count = std::min(count, GrowthMax);
			}
			for (int index = 0; index < count && GrowthQueue->Count() > 0; index++) {
				CellNode * node = GrowthQueue->Extract_Min();
				if (node == NULL) break;

				CellClass * cellptr = &Map[node->Element];
				int cell_idx = Map_Cell_Index(node->Element);
				if (cellptr->Tiberium_Type_Here() == HeapID && cellptr->Can_Tiberium_Grow()) {
					cellptr->Grow_Tiberium();

					if (cellptr->OverlayData < max_stage && GrowthCount < Map_Cell_Count() - 10) {
						GrowthNodes[GrowthCount].Element = node->Element;
						GrowthNodes[GrowthCount].Score = float(Frame + abs(Scen->RandomNumber() % MAX_GROWTH_DELAY));
						GrowthState[cell_idx] = true;
						GrowthQueue->Insert(GrowthNodes[GrowthCount++]);
					} else {
						GrowthState[cell_idx] = false;
					}
					Queue_Spread(node->Element);
				} else if (cell_idx >= 0 && cell_idx < Map_Cell_Count()) {
					GrowthState[cell_idx] = false;
				}
			}
			return;
		}

		int queue_count = GrowthQueue->Count();
		int growth_ppm = std::max(1, (int)(GrowthPercentage * 10000.0 + 0.5));
		// Compensate smoothly for newly spread tendrils germinating as young stage-0/1 buds.
		growth_ppm = (growth_ppm * 115) / 100;

		/*
		 * Continuous per-tick deterministic pacing:
		 * Calculate expected crystal maturation rate across the field so growth unfolds
		 * smoothly frame by frame with zero stepped batch jumps.
		 */
		int target_per_cycle_x100 = (queue_count * growth_ppm) / 100;
		int crystals_to_grow = 1;
		int next_delay = 1;

		if (target_per_cycle_x100 <= effective_delay * 100) {
			crystals_to_grow = 1;
			int mean_interval = (effective_delay * 100) / std::max(100, target_per_cycle_x100);
			int jitter_pct = 65 + (abs(Scen->RandomNumber()) % 71);
			next_delay = std::max(1, (mean_interval * jitter_pct) / 100);
		} else {
			int denom = std::max(1, effective_delay * 100);
			int whole = target_per_cycle_x100 / denom;
			int rem_pct = ((target_per_cycle_x100 % denom) * 100) / denom;
			crystals_to_grow = whole + ((abs(Scen->RandomNumber()) % 100) < rem_pct ? 1 : 0);
			crystals_to_grow = std::clamp(crystals_to_grow, 1, 6);
			next_delay = 1;
		}

		GrowthTimer = next_delay;

		/*
		 * GrowthQueue does not recycle its node pool entries.
		 * Rebuild from the map when the GrowthCount cursor runs low on slots.
		 */
		if (GrowthCount >= Map_Cell_Count() - 32) {
			Recalc_Growth();
		}

		int grown = 0;
		int attempts = 0;
		int max_attempts = crystals_to_grow * 6 + 4;

		while (grown < crystals_to_grow && attempts < max_attempts && GrowthQueue->Count() > 0) {
			CellNode * node = GrowthQueue->Extract_Min();
			if (node == NULL) break;
			attempts++;

			int cell_idx = Map_Cell_Index(node->Element);
			if (cell_idx < 0 || cell_idx >= Map_Cell_Count()) {
				continue;
			}

			CellClass * cellptr = &Map[node->Element];
			if (cellptr->Tiberium_Type_Here() == HeapID && cellptr->Can_Tiberium_Grow()) {
				if (cellptr->Grow_Tiberium()) {
					Spawn_Sprout_Visuals(node->Element, false);
					grown++;
				}

				/*
				 * Schedule next maturation using staggered per-cell priority-queue frame
				 * timestamps: cells surrounded by mature Riparius/Vinifera/Cruentus crystals
				 * or Blossom Trees ripen nearly twice as quickly as isolated outer spores,
				 * and young sprouts bud briskly through their early tender stages.
				 */
				if (cellptr->OverlayData < max_stage && GrowthCount < Map_Cell_Count() - 16) {
					int diff_permille = (int)(Calculate_Diffusion_Weight(node->Element) * 1000.0);
					int stage_factor = (cellptr->OverlayData < 4) ? 60 : 100;
					int weight_scale = 145 - (diff_permille * 80) / 1000;
					int due_offset = std::max(6, (effective_delay * weight_scale * stage_factor) / 10000);
					int jitter = abs(Scen->RandomNumber()) % std::max(8, effective_delay / 8);

					GrowthNodes[GrowthCount].Element = node->Element;
					GrowthNodes[GrowthCount].Score = float(Frame + due_offset + jitter);
					GrowthState[cell_idx] = true;
					GrowthQueue->Insert(GrowthNodes[GrowthCount++]);
				} else {
					GrowthState[cell_idx] = false;
				}
				Queue_Spread(node->Element);
			} else {
				GrowthState[cell_idx] = false;
			}
		}
	}
}


/// <summary>
/// Allocates the tiberium growth tracking data.
/// This routine sets the growth system up for the current map and primes it with every
/// cell that is able to grow. Any previous growth data is discarded first.
/// </summary>
void TiberiumClass::Init_Growth(void)
{
	Clear_Growth();

	int const map_cells = Map_Cell_Count();
	GrowthNodes = new CellNode[map_cells];
	GrowthState = new bool [map_cells];
	GrowthQueue = new PriorityQueueClass<CellNode>(Modern_Tiberium_Queues() ? map_cells + 1 : map_cells);

	Recalc_Growth();
}


/// <summary>
/// Rebuilds the tiberium growth queue from the map.
/// This routine is used when the queue has run out of spare entries. Every cell of this
/// tiberium that is able to grow is enqueued afresh.
/// </summary>
void TiberiumClass::Recalc_Growth(void)
{
	if (GrowthQueue == NULL || GrowthNodes == NULL || GrowthState == NULL) {
		return;
	}

	int const map_cells = Map_Cell_Count();
	GrowthCount = 0;
	GrowthQueue->Clear();

	for (int i = map_cells - 1; i >= 0; i--) {
		GrowthState[i] = false;
	}

	if (Modern_Tiberium_Queues()) {
		Map.Reset_Iterator();
		CellClass * iter = Map.Iterate();
		while (iter) {
			if (iter->Tiberium_Type_Here() == HeapID && iter->Can_Tiberium_Grow()) {
				int const cell_idx = Map_Cell_Index(iter->CellID);
				if (cell_idx >= 0 && cell_idx < map_cells) {
					GrowthNodes[cell_idx].Element = iter->CellID;
					GrowthNodes[cell_idx].Score = float(TibQueue::Rebuild_Priority(Scen->RandomNumber()));
					if (GrowthQueue->Insert(GrowthNodes[cell_idx])) {
						GrowthState[cell_idx] = true;
					}
				}
			}
			iter = Map.Iterate();
		}
		GrowthCount = GrowthQueue->Count();
		return;
	}

	bool organic = Is_Organic_Growth_Active();
	int span = std::max(MAX_GROWTH_DELAY, Scen->Special.IsTGrowth ? (GrowthDelay * 3) / 10 : GrowthDelay);

	Map.Reset_Iterator();
	CellClass * iter = Map.Iterate();
	while (iter) {
		if (iter->Tiberium_Type_Here() == HeapID && iter->Can_Tiberium_Grow() && GrowthCount < Map_Cell_Count() - 4) {
			float score;
			if (organic) {
				int diff_permille = (int)(Calculate_Diffusion_Weight(iter->CellID) * 1000.0);
				int stagger = ((1000 - diff_permille) * (span * 2 / 3)) / 1000;
				score = float(Frame + stagger + (abs(Scen->RandomNumber()) % std::max(10, span / 4)));
			} else if (Original_Tiberium_Passes()) {
				score = 0.0;
			} else {
				score = float(Frame + abs(Scen->RandomNumber() % MAX_GROWTH_DELAY));
			}

			GrowthNodes[GrowthCount].Element = iter->CellID;
			GrowthNodes[GrowthCount].Score = score;
			GrowthQueue->Insert(GrowthNodes[GrowthCount++]);
			GrowthState[Map_Cell_Index(iter->CellID)] = true;
		}
		iter = Map.Iterate();
	}
}


/// <summary>
/// Frees the tiberium growth tracking data.
/// This routine tears down the growth queue and its bookkeeping, leaving the growth
/// system idle until Init_Growth builds it again.
/// </summary>
void TiberiumClass::Clear_Growth(void)
{
	if (GrowthQueue) {
		GrowthQueue->Clear();
		delete GrowthQueue;
		GrowthQueue = NULL;
	}

	if (GrowthNodes) {
		delete [] GrowthNodes;
		GrowthNodes = NULL;
	}

	if (GrowthState) {
		delete [] GrowthState;
		GrowthState = NULL;
	}

	GrowthCount = 0;
}


/// <summary>
/// Queues a cell for tiberium growth.
/// This routine is used whenever tiberium turns up in a cell that has not reached full
/// bloom, so that the growth system will visit the cell on a later pass.
/// </summary>
void TiberiumClass::Queue_Growth(Cell const & cell)
{
	if (GrowthQueue == NULL || GrowthNodes == NULL || GrowthState == NULL) {
		return;
	}

	int cellindex = Map_Cell_Index(cell);
	if (cellindex < 0 || cellindex >= Map_Cell_Count()) {
		return;
	}

	if (Modern_Tiberium_Queues()) {
		int const max_stage = (FrameCount > 0) ? std::max(1, FrameCount - 1) : MAX_GROWTH_STAGE;
		if (!GrowthState[cellindex] && Map[cell].OverlayData < max_stage) {
			GrowthNodes[cellindex].Element = cell;
			GrowthNodes[cellindex].Score = float(TibQueue::Requeue_Growth_Priority(Frame, Scen->RandomNumber()));
			if (GrowthQueue->Insert(GrowthNodes[cellindex])) {
				GrowthState[cellindex] = true;
			}
			GrowthCount = GrowthQueue->Count();
		}
		return;
	}

	if (Original_Tiberium_Passes()) {
		if (Map[cell].OverlayData < MAX_GROWTH_STAGE) {
			if (GrowthCount > Map_Cell_Count() - 10) {
				Recalc_Growth();
			}

			GrowthNodes[GrowthCount].Element = cell;
			GrowthNodes[GrowthCount].Score = float(Frame + abs(Scen->RandomNumber()) % MAX_GROWTH_DELAY);
			GrowthQueue->Insert(GrowthNodes[GrowthCount++]);
			GrowthState[cellindex] = true;
		}
		return;
	}

	int max_stage = std::max(1, FrameCount - 1);
	if (!GrowthState[cellindex] && Map[cell].OverlayData < max_stage) {

		/*
		 * GrowthQueue does not recycle its entries.
		 * When space runs low, we need to clear and recalculate it.
		 */
		if (GrowthCount >= Map_Cell_Count() - 20) {
			Recalc_Growth();
			if (GrowthState[cellindex] || GrowthCount >= Map_Cell_Count() - 4) {
				return;
			}
		}

		float priority_score;
		if (Is_Organic_Growth_Active()) {
			int span = std::max(MAX_GROWTH_DELAY, Scen->Special.IsTGrowth ? (GrowthDelay * 3) / 10 : GrowthDelay);
			int diff_permille = (int)(Calculate_Diffusion_Weight(cell) * 1000.0);
			int stage_factor = (Map[cell].OverlayData < 4) ? 45 : 85;
			int due_offset = (((1200 - diff_permille) * span) / 1000 * stage_factor) / 100;
			priority_score = float(Frame + std::max(6, due_offset / 2) + (abs(Scen->RandomNumber()) % std::max(10, span / 6)));
		} else {
			priority_score = float(Frame + abs(Scen->RandomNumber() % MAX_GROWTH_DELAY));
		}

		GrowthNodes[GrowthCount].Element = cell;
		GrowthNodes[GrowthCount].Score = priority_score;
		GrowthQueue->Insert(GrowthNodes[GrowthCount++]);
		GrowthState[cellindex] = true;
	}
}


/// <summary>
/// Calculates the deterministic organic neighbor-density diffusion weight for a cell.
/// Scales with proximity to mature Blossom Trees (IsTiberiumSpawn) and surrounding mature
/// Riparius, Vinifera, Cruentus, and Aboreus crystals using pure integer arithmetic.
/// </summary>
double TiberiumClass::Calculate_Diffusion_Weight(Cell const & cell) const
{
	/*
	 * 1. Proximity to mature Tiberium Blossom Trees (IsTiberiumSpawn):
	 * Exact integer rational bell-curve falloff (~12-cell characteristic radius).
	 */
	int tree_permille = 0;
	int tree_count = Terrains.Count();
	for (int i = 0; i < tree_count; i++) {
		TerrainClass const * terrain = Terrains[i];
		if (terrain != NULL && terrain->Class != NULL && terrain->Class->IsTiberiumSpawn) {
			Cell tcell = terrain->Get_Cell();
			int dx = (int)cell.X - (int)tcell.X;
			int dy = (int)cell.Y - (int)tcell.Y;
			int dist_sq = dx * dx + dy * dy;
			if (dist_sq < 900) {
				int factor = (288 * 1000) / (288 + dist_sq);
				if (factor > tree_permille) {
					tree_permille = factor;
				}
			}
		}
	}

	/*
	 * 2. Local crystal neighborhood density and maturity:
	 * Cells nestled beside mature Riparius, Vinifera, or large Cruentus crystals
	 * receive strong catalytic nourishment.
	 */
	int maturity_sum = 0;
	for (FacingType facing = FACING_FIRST; facing < FACING_COUNT; facing++) {
		CellClass const & adj_cell = Map[cell].Adjacent_Cell(facing);
		Cell adjacent = adj_cell.CellID;
		if (Map.In_Local_Radar(adjacent)) {
			TiberiumType adj_tib = adj_cell.Tiberium_Type_Here();
			if (adj_tib != TIBERIUM_NONE && adj_tib < Tiberiums.Count()) {
				TiberiumClass const * adj_type = Tiberiums[adj_tib];
				if (adj_tib == TIBERIUM_CRUENTUS || (adj_type != NULL && adj_type->FrameCount <= 1)) {
					// Large Cruentus monolith crystals act as rich mature anchors.
					maturity_sum += 165;
				} else if (adj_tib == HeapID) {
					int max_stage = std::max(1, FrameCount - 1);
					int stage_permille = ((int)adj_cell.OverlayData * 1000) / max_stage;
					maturity_sum += 40 + (stage_permille * 115) / 1000;
				} else {
					int max_stage = std::max(1, (adj_type != NULL ? adj_type->FrameCount : 12) - 1);
					int stage_permille = ((int)adj_cell.OverlayData * 1000) / max_stage;
					maturity_sum += 25 + (stage_permille * 80) / 1000;
				}
			}
		}
	}

	int density_permille = std::min(1000, maturity_sum);
	int core_permille = std::max(tree_permille, density_permille);
	int base_permille = 260 + (720 * core_permille) / 1000;

	/*
	 * 3. Deterministic spatial perturbation for irregular organic field contours.
	 */
	int hash = Tiberium_Spatial_Hash(cell.X, cell.Y, (int)HeapID + 17);
	int noise_permille = 820 + (hash % 361);
	int final_permille = std::clamp((base_permille * noise_permille) / 1000, 200, 980);

	return (double)final_permille / 1000.0;
}


/// <summary>
/// Scores a candidate empty neighbor cell for organic tendril/cluster germination.
/// Favors axial crystal filament extension and irregular cluster lobes while penalizing
/// enclosed pockets so fields branch into natural tendrils rather than square blobs.
/// </summary>
int TiberiumClass::Calculate_Tendril_Spread_Score(Cell const & parent, FacingType facing, Cell const & target) const
{
	int adj_tib_neighbors = 0;
	int adj_maturity_bonus = 0;

	for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
		CellClass const & nref = Map[target].Adjacent_Cell(dir);
		Cell ncell = nref.CellID;
		if (Map.In_Local_Radar(ncell)) {
			TiberiumType ntib = nref.Tiberium_Type_Here();
			if (ntib != TIBERIUM_NONE && ntib < Tiberiums.Count()) {
				adj_tib_neighbors++;
				if (ntib == TIBERIUM_CRUENTUS || Tiberiums[ntib]->FrameCount <= 1) {
					adj_maturity_bonus += 35;
				} else {
					adj_maturity_bonus += ((int)nref.OverlayData * 28) / std::max(1, Tiberiums[ntib]->FrameCount - 1);
				}
			}
		}
	}

	int morphology_score = 0;
	if (adj_tib_neighbors <= 2) {
		// Outward crystal tendril tip or nascent cluster bud.
		morphology_score = 260;
	} else if (adj_tib_neighbors == 3) {
		// Natural irregular cluster lobe.
		morphology_score = 215;
	} else if (adj_tib_neighbors == 4) {
		morphology_score = 125;
	} else {
		// Concave interior pocket: resist filling into a uniform square/circle blob.
		morphology_score = 35;
	}

	/*
	 * Axial filament continuity: if the cell behind the parent along the opposite
	 * compass axis is also mature Tiberium or a Blossom Tree, reinforce the tendril spine.
	 */
	FacingType opposite = FacingType(((int)facing + 4) & 7);
	CellClass const & back_ref = Map[parent].Adjacent_Cell(opposite);
	Cell back_cell = back_ref.CellID;
	int axial_bonus = 0;
	if (Map.In_Local_Radar(back_cell)) {
		TiberiumType btib = back_ref.Tiberium_Type_Here();
		if (btib == TIBERIUM_CRUENTUS || (btib != TIBERIUM_NONE && back_ref.OverlayData >= 5)) {
			axial_bonus = 135;
		} else {
			TerrainClass const * bterr = back_ref.Cell_Terrain();
			if (bterr != NULL && bterr->Class != NULL && bterr->Class->IsTiberiumSpawn) {
				axial_bonus = 160;
			}
		}
	}

	int channel_noise = Tiberium_Spatial_Hash(target.X / 2, target.Y / 2, (int)HeapID + 91) % 160;
	int fine_jitter = abs(Scen->RandomNumber()) % 110;

	return morphology_score + adj_maturity_bonus + axial_bonus + channel_noise + fine_jitter;
}


/// <summary>
/// Germinates a new crystal sprout from parent_cell into the highest-scoring neighbor
/// along an organic tendril/cluster contour, starting as a tender early-stage bud.
/// </summary>
bool TiberiumClass::Spread_Organic_Tendril(CellClass * parent_cell, Cell & out_sprouted) const
{
	if (parent_cell == NULL || !parent_cell->Can_Tiberium_Spread()) {
		return(false);
	}

	CellClass * best_target = NULL;
	int best_score = -1;

	FacingType start_facing = Random_Pick(FACING_N, FACING_NW);
	for (int step = 0; step < (int)FACING_COUNT; step++) {
		FacingType facing = FacingType(((int)start_facing + step) & 7);
		CellClass const & adj_cand = parent_cell->Adjacent_Cell(facing);
		Cell adj_id = adj_cand.CellID;
		if (!Map.In_Local_Radar(adj_id)) {
			continue;
		}

		CellClass * candidate = &Map[adj_id];
		if (candidate->Can_Tiberium_Germinate(this)) {
			int score = Calculate_Tendril_Spread_Score(parent_cell->CellID, facing, adj_id);
			if (score > best_score) {
				best_score = score;
				best_target = candidate;
			}
		}
	}

	if (best_target != NULL) {
		int max_sprout = std::max(0, FrameCount - 1);
		int sprout_stage = (SpreadSpawnStage >= 0)
			? TibSpreadStage::Effective_Spawn_Stage(SpreadSpawnStage, FrameCount)
			: ((parent_cell->OverlayData >= 9 && max_sprout >= 2) ? 1 : 0);
		if (best_target->Place_Tiberium(HeapID, sprout_stage)) {
			out_sprouted = best_target->CellID;
			return(true);
		}
	}

	return(false);
}


/// <summary>
/// Spawns subtle deterministic crystalline shimmer and spore micro-particles at a cell
/// to visually communicate organic crystal emergence and stage advancement without
/// risking multiplayer lockstep desync.
/// </summary>
void TiberiumClass::Spawn_Sprout_Visuals(Cell const & cell, bool is_new_sprout) const
{
	if (!Is_Organic_Growth_Active() || GasSystem == NULL) {
		return;
	}

	Coord center = cell.As_Coord();
	center.Z = Map.Get_Height_GL(center);

	/*
	 * If this Tiberium defines harmless crystal shard animations (free of warhead/impact
	 * damage), occasionally toss a tiny tinted crystal glint on fresh tendril germination.
	 */
	if (is_new_sprout && Debris.Count() > 0 && (abs(Scen->RandomNumber()) % 5) == 0) {
		int idx = abs(Scen->RandomNumber()) % Debris.Count();
		AnimTypeClass const * shard_type = Debris[idx];
		if (shard_type != NULL && shard_type->Damage <= 0.0 && shard_type->ExpireAnim == NULL && !shard_type->IsTiberiumChainReaction) {
			AnimClass * shard = new AnimClass(shard_type, center + Coord(0, 0, 8));
			if (shard != NULL) {
				shard->IsInert = true;
				if (Color >= 0 && Color < ColorSchemes.Count() && ColorSchemes[Color] != NULL) {
					shard->AlternativeDrawer = ColorSchemes[Color]->Converter;
				}
				shard->AlternativeBrightness = Map[cell].Brightness;
			}
		}
	}

	ParticleType ptype = ParticleTypeClass::From_Name("Spark");
	if (ptype == PARTICLE_NONE || Particles.Count() > 450) {
		return;
	}

	int count = is_new_sprout ? (2 + (abs(Scen->RandomNumber()) % 2)) : (1 + (abs(Scen->RandomNumber()) % 2));
	for (int i = 0; i < count; i++) {
		int ox = (abs(Scen->RandomNumber()) % 96) - 48;
		int oy = (abs(Scen->RandomNumber()) % 96) - 48;
		Coord spawn_pos(center.X + ox, center.Y + oy, center.Z + 8);

		ParticleClass * particle = GasSystem->Spawn_Particle(ParticleTypes[ptype], spawn_pos);
		if (particle != NULL) {
			/*
			 * Color-tune the crystalline shimmer according to the Tiberium species, and
			 * keep lifetime concise so ColorIndex remains on slot 0 (emerald / cyan).
			 */
			if (HeapID == TIBERIUM_RIPARIUS) {
				particle->Color = RGBClass(45 + (abs(Scen->RandomNumber()) % 45),
				                           225 + (abs(Scen->RandomNumber()) % 30),
				                           65 + (abs(Scen->RandomNumber()) % 45));
			} else {
				particle->Color = RGBClass(55 + (abs(Scen->RandomNumber()) % 45),
				                           180 + (abs(Scen->RandomNumber()) % 55),
				                           240 + (abs(Scen->RandomNumber()) % 16));
			}
			particle->ColorIndex = 0;
			particle->ColorAccum = 0.0;

			// Upward emergence arc calibrated against Spark_Behavior_AI's 2x Rule->Gravity step.
			int vx = (abs(Scen->RandomNumber()) % 5) - 2;
			int vy = (abs(Scen->RandomNumber()) % 5) - 2;
			int vz = 18 + (abs(Scen->RandomNumber()) % 8);
			particle->MovementDirection = Vector3((float)vx, (float)vy, (float)vz);
			particle->Speed = 1.0f;
			particle->RemainingEC = (unsigned short)(5 + (abs(Scen->RandomNumber()) % 4));
		}
	}
}


/// <summary>
/// Handles the post load processing for the tiberium types.
/// This routine is called by the save game loader once every object has been read back
/// in, giving the tiberium types a chance to repair anything that does not survive the
/// trip.
/// </summary>
void TiberiumClass::Post_Load_Game(void)
{
	// nothing
}
