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

/* $Header: /CounterStrike/WARHEAD.CPP 1     3/03/97 10:26a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : WARHEAD.CPP                                                  *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : 05/20/96                                                     *
 *                                                                                             *
 *                  Last Update : July 19, 1996 [JLB]                                          *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   WarheadTypeClass::As_Pointer -- Convert a warhead type number into a pointer.             *
 *   WarheadTypeClass::Read_INI -- Fetches the warhead data from the INI database.             *
 *   WarheadTypeClass::WarheadTypeClass -- Default constructor for warhead objects.            *
 *   WarheadTypeClass::operator delete -- Returns warhead object back to special memory pool.  *
 *   WarheadTypeClass::operator new -- Allocate a warhead object from the special heap.        *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#define INCLUDE_COM
#include "always.h"

#include "warhead.h"
#include "warheadfx.h"

#include "_rules.h"
#include "_warhead.h"
#include "animtype.h"
#include "ccini.h"
#include "ccrand.h"
#include "combatspread.h"
#include "findmake.h"
#include "gamemode.h"
#include "globals.h"
#include "partsys.h"
#include "rules.h"
#include "psystype.h"
#include "savestamps.h"
#include "savestream.h"
#include "session.h"
#include "stimer.h"
#include "sun.h"
#include "swizzle.h"
#include "tiberium.h"
#include "tracker.h"
#include "vector.h"

#include <algorithm>
#include <cstdlib>


/// <summary>
/// Converts a percentage string into a fractional multiplier.
/// This routine is used when reading the warhead's armor modifier list, where each value
/// may be written either as a percentage or as a plain fraction.
/// </summary>
/// <param name="string">The text to convert.</param>
/// <returns>Returns with the value as a fraction, such that "100%" becomes one.</returns>
double _Parse_Percentage(const char * string)
{
	return(strchr(string, '%') ? atoi(string) * 0.01 : atof(string));
}


/***********************************************************************************************
 * WarheadTypeClass::WarheadTypeClass -- Default constructor for warhead objects.              *
 *                                                                                             *
 *    This default constructor for a warhead object will fill in all the default values        *
 *    for a warhead. It is presumed that these values will be normal unless specifically       *
 *    overridden by the INI database.                                                          *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/19/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
WarheadTypeClass::WarheadTypeClass(char const * ininame) :
	BASECLASS(ininame),
	Deform(0),
	ProneDamage(1.),
	DeformThreshhold(0),
	ExplosionSet(),
	SpreadFactor(1),
	InfantryDeath(0),
	WebDuration(20 * TICKS_PER_SECOND),
	WebDurationVariation(25),
	WebRadius(2),
	LimpetFactor(0),
	Particle(NULL),
	IsWallDestroyer(false),
	IsWebby(false),
	IsWoodDestroyer(false),
	IsTiberiumDestroyer(false),
	IsOrganic(false),
	IsSparky(false),
	IsFire(false),
	IsConventional(false),
	IsRocker(false),
	IsBright(false),
	IsEMEffect(false),
	IsVeinhole(false),
	TiberiumFriendlyHeal(0),
	DamageScale(1),
	DamageSplit(1),
	SeedTiberium(-1),
	SeedRadius(0),
	SeedStage(0),
	GarrisonDamage(0),
	VisceroidChance(0),
	Knockback(-1),
	IsTiberiumHealOnly(false),
	MinDamage(-1),
	InfantryModifier(1.0),
	VehicleModifier(1.0),
	AircraftModifier(1.0),
	BuildingModifier(1.0),
	TerrainModifier(1.0),
	AffectsAllies(true),
	IsWallAbsoluteDestroyer(false),
	CellSpread(-1.0),
	PercentAtMax(1.0),
	IsSnapToCellCenter(false),
	IsVolumetric(false),
	ScorchChance(0.0),
	ScorchPercentAtMax(1.0),
	CraterChance(0.0),
	CraterPercentAtMax(1.0),
	CellAnimChance(0.0),
	CellAnimPercentAtMax(1.0),
	CellAnim(),
	CombatLightSize(0.0),
	ShakeXlo(0),
	ShakeXhi(0),
	ShakeYlo(0),
	ShakeYhi(0)
{
	Create_ID();

	Warheads.Add(this);
	AbstractTypePtrTracker.Add(this);

	for (int armor = ARMOR_FIRST; armor < ARMOR_COUNT; armor++) {
		Modifier[armor] = 1;
	}
	ArmorData.Reset_Builtins(Modifier);
}


/// <summary>
/// Destructor for warhead objects.
/// This routine will break every link to this warhead before dropping it from the list of
/// warheads the game knows about.
/// </summary>
WarheadTypeClass::~WarheadTypeClass(void)
{
	Detach_This_From_All(this, true);
	Warheads.Delete(this);
	AbstractTypePtrTracker.Delete(this);
}


/***********************************************************************************************
 * WarheadTypeClass::Read_INI -- Fetches the warhead data from the INI database.               *
 *                                                                                             *
 *    Use this routine to retrieve the data specific to this warhead type class object from    *
 *    the INI database specified. Typical use of this is when processing the rules.ini         *
 *    file.                                                                                    *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the INI database to fetch the values from.                   *
 *                                                                                             *
 * OUTPUT:  bool; Was the warhead entry found and the data retrieved?                          *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/19/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool WarheadTypeClass::Read_INI(CCINIClass const & ini)
{
	if (ini.Is_Present(IniName)) {
		SpreadFactor = ini.Get_Int(Name(), "Spread", SpreadFactor);
		Particle = TGet_Class(ini, Name(), "Particle", Particle);

		IsConventional = ini.Get_Bool(Name(), "Conventional", IsConventional);
		IsWallDestroyer = ini.Get_Bool(Name(), "Wall", IsWallDestroyer);
		IsWoodDestroyer = ini.Get_Bool(Name(), "Wood", IsWoodDestroyer);
		IsTiberiumDestroyer = ini.Get_Bool(Name(), "Tiberium", IsTiberiumDestroyer);
		IsSparky = ini.Get_Bool(Name(), "Sparky", IsSparky);
		IsRocker = ini.Get_Bool(Name(), "Rocker", IsRocker);
		IsFire = ini.Get_Bool(Name(), "Fire", IsFire);
		IsBright = ini.Get_Bool(Name(), "Bright", IsBright);

		ExplosionSet = TGet_TypeList<AnimTypeClass>(ini, Name(), "AnimList", ExplosionSet);

		InfantryDeath = ini.Get_Int(Name(), "InfDeath", InfantryDeath);

		Deform = ini.Get_Float(Name(), "Deform", Deform);
		DeformThreshhold = ini.Get_Int(Name(), "DeformThreshhold", DeformThreshhold);

		IsEMEffect = ini.Get_Bool(Name(), "EMEffect", IsEMEffect);

		IsWebby = ini.Get_Bool(Name(), "Webby", IsWebby);
		if (IsWebby) {
			WebDuration = ini.Get_Int(Name(), "WebDuration", WebDuration);
			WebDurationVariation = ini.Get_Int(Name(), "WebDurationVariation", WebDurationVariation);
			WebRadius = ini.Get_Int(Name(), "WebRadius", WebRadius);
		}
		LimpetFactor = ini.Get_Float(Name(), "LimpetFactor", LimpetFactor);

		ProneDamage = ini.Get_Float(Name(), "ProneDamage", ProneDamage);
		IsVeinhole = ini.Get_Bool(Name(), "Veinhole", IsVeinhole);
		Read_Tiberium_Friendly_Heal(ini);
		DamageScale = std::clamp(ini.Get_Int(Name(), "DamageScale", DamageScale), 1, 1000);
		DamageSplit = std::clamp(ini.Get_Int(Name(), "DamageSplit", DamageSplit), 1, 1000);

		Read_Seed_Tiberium(ini);
		SeedRadius = std::clamp(ini.Get_Int(Name(), "SeedRadius", SeedRadius), 0, 5);
		SeedStage = std::clamp(ini.Get_Int(Name(), "SeedStage", SeedStage), 0, 11);
		Read_Garrison_Damage(ini);
		Read_Visceroid_Chance(ini);
		if (ini.Is_Present(Name(), "Knockback")) {
			Knockback = std::clamp(ini.Get_Int(Name(), "Knockback", Knockback), -1, 300);
		}
		Read_Tiberium_Heal_Only(ini);

		MinDamage = std::max(-1, ini.Get_Int(Name(), "MinDamage", MinDamage));
		AffectsAllies = ini.Get_Bool(Name(), "AffectsAllies", AffectsAllies);
		IsWallAbsoluteDestroyer = ini.Get_Bool(Name(), "WallAbsoluteDestroyer", IsWallAbsoluteDestroyer);
		CellSpread = CombatSpread::Sanitize_Cell_Spread(ini.Get_Float(Name(), "CellSpread", CellSpread));
		IsSnapToCellCenter = ini.Get_Bool(Name(), "SnapToCellCenter", IsSnapToCellCenter);
		IsVolumetric = ini.Get_Bool(Name(), "Volumetric", IsVolumetric);
		{
			char pctbuf[32];
			if (ini.Get_String(Name(), "PercentAtMax", "", pctbuf, sizeof(pctbuf)) > 0) {
				PercentAtMax = CombatSpread::Sanitize_Percent_At_Max(_Parse_Percentage(pctbuf));
			}
			if (ini.Get_String(Name(), "ScorchChance", "", pctbuf, sizeof(pctbuf)) > 0) {
				ScorchChance = CombatSpread::Sanitize_Chance(_Parse_Percentage(pctbuf));
			}
			if (ini.Get_String(Name(), "ScorchPercentAtMax", "", pctbuf, sizeof(pctbuf)) > 0) {
				ScorchPercentAtMax = CombatSpread::Sanitize_Percent_At_Max(_Parse_Percentage(pctbuf));
			}
			if (ini.Get_String(Name(), "CraterChance", "", pctbuf, sizeof(pctbuf)) > 0) {
				CraterChance = CombatSpread::Sanitize_Chance(_Parse_Percentage(pctbuf));
			}
			if (ini.Get_String(Name(), "CraterPercentAtMax", "", pctbuf, sizeof(pctbuf)) > 0) {
				CraterPercentAtMax = CombatSpread::Sanitize_Percent_At_Max(_Parse_Percentage(pctbuf));
			}
			if (ini.Get_String(Name(), "CellAnimChance", "", pctbuf, sizeof(pctbuf)) > 0) {
				CellAnimChance = CombatSpread::Sanitize_Chance(_Parse_Percentage(pctbuf));
			}
			if (ini.Get_String(Name(), "CellAnimPercentAtMax", "", pctbuf, sizeof(pctbuf)) > 0) {
				CellAnimPercentAtMax = CombatSpread::Sanitize_Percent_At_Max(_Parse_Percentage(pctbuf));
			}
		}
		CellAnim = TGet_TypeList<AnimTypeClass>(ini, Name(), "CellAnim", CellAnim);
		CombatLightSize = WarheadFX::Sanitize_Light_Size(ini.Get_Float(Name(), "CombatLightSize", CombatLightSize));
		ShakeXlo = ini.Get_Int(Name(), "ShakeXlo", ShakeXlo);
		ShakeXhi = ini.Get_Int(Name(), "ShakeXhi", ShakeXhi);
		ShakeYlo = ini.Get_Int(Name(), "ShakeYlo", ShakeYlo);
		ShakeYhi = ini.Get_Int(Name(), "ShakeYhi", ShakeYhi);
		{
			// The modifiers read like Verses= entries, so a percentage or a plain fraction works.
			struct { char const * key; double * value; } const modifiers[] = {
				{"InfantryModifier", &InfantryModifier}, {"VehicleModifier", &VehicleModifier}, {"AircraftModifier", &AircraftModifier},
				{"BuildingModifier", &BuildingModifier}, {"TerrainModifier", &TerrainModifier}
			};
			char text[32];
			for (auto const & modifier : modifiers) {
				if (ini.Get_String(Name(), modifier.key, "", text, sizeof(text)) > 0) {
					*modifier.value = std::clamp((double)_Parse_Percentage(text), 0.0, 100.0);
				}
			}
		}

		auto split_csv = [](std::string const & line) -> std::vector<std::string> {
			std::vector<std::string> out;
			size_t pos = 0;
			while (pos <= line.size()) {
				size_t const comma = line.find(',', pos);
				std::string_view part = (comma == std::string::npos)
					? std::string_view(line).substr(pos)
					: std::string_view(line).substr(pos, comma - pos);
				part = ArmorRegistry::Trim_Ascii(part);
				out.emplace_back(part);
				if (comma == std::string::npos) {
					break;
				}
				pos = comma + 1;
			}
			return(out);
		};

		int const armor_count = (Rule != NULL) ? Rule->ArmorTypes.Count() : ARMOR_COUNT;
		ArmorData.Ensure_Size(armor_count);

		if (ini.Is_Present(Name(), "Verses")) {
			std::string const verses_raw = ini.Get_String(Name(), "Verses", "");
			std::vector<std::string> const tokens = split_csv(verses_raw);
			for (int armor = 0; armor < armor_count && armor < static_cast<int>(tokens.size()); ++armor) {
				if (!tokens[static_cast<size_t>(armor)].empty()) {
					double const parsed = ArmorRegistry::Parse_Modifier_Token(tokens[static_cast<size_t>(armor)].c_str(), ArmorData.Entries[static_cast<size_t>(armor)].Modifier);
					ArmorData.Entries[static_cast<size_t>(armor)].Modifier = parsed;
					ArmorData.Entries[static_cast<size_t>(armor)].HasModifier = true;
				}
			}
		} else {
			for (int armor = 0; armor < ARMOR_COUNT; ++armor) {
				if (!ArmorData.Entries[static_cast<size_t>(armor)].HasModifier) {
					ArmorData.Entries[static_cast<size_t>(armor)].Modifier = Modifier[armor];
				}
			}
		}

		if (ini.Is_Present(Name(), "ForceFire")) {
			std::vector<std::string> const tokens = split_csv(ini.Get_String(Name(), "ForceFire", ""));
			for (int armor = 0; armor < armor_count && armor < static_cast<int>(tokens.size()); ++armor) {
				if (!tokens[static_cast<size_t>(armor)].empty()) {
					auto & e = ArmorData.Entries[static_cast<size_t>(armor)];
					e.ForceFire = ArmorRegistry::Parse_Bool_Token(tokens[static_cast<size_t>(armor)].c_str(), e.ForceFire);
					e.HasForceFire = true;
				}
			}
		}
		if (ini.Is_Present(Name(), "Retaliate")) {
			std::vector<std::string> const tokens = split_csv(ini.Get_String(Name(), "Retaliate", ""));
			for (int armor = 0; armor < armor_count && armor < static_cast<int>(tokens.size()); ++armor) {
				if (!tokens[static_cast<size_t>(armor)].empty()) {
					auto & e = ArmorData.Entries[static_cast<size_t>(armor)];
					e.Retaliate = ArmorRegistry::Parse_Bool_Token(tokens[static_cast<size_t>(armor)].c_str(), e.Retaliate);
					e.HasRetaliate = true;
				}
			}
		}
		if (ini.Is_Present(Name(), "PassiveAcquire")) {
			std::vector<std::string> const tokens = split_csv(ini.Get_String(Name(), "PassiveAcquire", ""));
			for (int armor = 0; armor < armor_count && armor < static_cast<int>(tokens.size()); ++armor) {
				if (!tokens[static_cast<size_t>(armor)].empty()) {
					auto & e = ArmorData.Entries[static_cast<size_t>(armor)];
					e.PassiveAcquire = ArmorRegistry::Parse_Bool_Token(tokens[static_cast<size_t>(armor)].c_str(), e.PassiveAcquire);
					e.HasPassiveAcquire = true;
				}
			}
		}

		if (Rule != NULL) {
			for (int armor = 0; armor < armor_count; ++armor) {
				std::string const & aname = Rule->ArmorTypes.Entries[static_cast<size_t>(armor)].Name;
				auto & e = ArmorData.Entries[static_cast<size_t>(armor)];
				std::string const mkey = "Modifier." + aname;
				if (ini.Is_Present(Name(), mkey.c_str())) {
					std::string const val = ini.Get_String(Name(), mkey.c_str(), "");
					e.Modifier = ArmorRegistry::Parse_Modifier_Token(val.c_str(), e.Modifier);
					e.HasModifier = true;
				}
				std::string const fkey = "ForceFire." + aname;
				if (ini.Is_Present(Name(), fkey.c_str())) {
					e.ForceFire = ini.Get_Bool(Name(), fkey.c_str(), e.ForceFire);
					e.HasForceFire = true;
				}
				std::string const rkey = "Retaliate." + aname;
				if (ini.Is_Present(Name(), rkey.c_str())) {
					e.Retaliate = ini.Get_Bool(Name(), rkey.c_str(), e.Retaliate);
					e.HasRetaliate = true;
				}
				std::string const pkey = "PassiveAcquire." + aname;
				if (ini.Is_Present(Name(), pkey.c_str())) {
					e.PassiveAcquire = ini.Get_Bool(Name(), pkey.c_str(), e.PassiveAcquire);
					e.HasPassiveAcquire = true;
				}
			}
			ArmorRegistry::Resolve_Inheritance(Rule->ArmorTypes, ArmorData);
		}

		for (int armor = ARMOR_FIRST; armor < ARMOR_COUNT; ++armor) {
			Modifier[armor] = ArmorData.Entries[static_cast<size_t>(armor)].Modifier;
		}

		if (ini.Is_Present(Name(), "Organic")) {
			ExplicitOrganic = ini.Get_Bool(Name(), "Organic", ExplicitOrganic.value_or(false));
		}
		IsOrganic = ArmorRegistry::Effective_Organic(ExplicitOrganic, Modifier[ARMOR_STEEL]);

		if (&ini == RuleINI && Session.Type != GAME_NORMAL && strcmp(Name(), "ARTYHE") == 0) {
			ProneDamage = .3;
			Modifier[ARMOR_NONE] = .4;
			Modifier[ARMOR_WOOD] = .85;
			Modifier[ARMOR_ALUMINUM] = .68;
			Modifier[ARMOR_STEEL] = .35;
			Modifier[ARMOR_CONCRETE] = .35;
			for (int armor = ARMOR_FIRST; armor < ARMOR_COUNT; ++armor) {
				ArmorData.Entries[static_cast<size_t>(armor)].Modifier = Modifier[armor];
				ArmorData.Entries[static_cast<size_t>(armor)].HasModifier = true;
			}
		}

		return(true);
	}
	return(false);
}


void WarheadTypeClass::Read_Tiberium_Friendly_Heal(CCINIClass const & ini)
{
	char heal[32];
	if (ini.Get_String(Name(), "TiberiumFriendlyHeal", "", heal, sizeof(heal)) > 0) {
		TiberiumFriendlyHeal = std::max(0.0, (double)_Parse_Percentage(heal));
	}
}


void WarheadTypeClass::Read_Garrison_Damage(CCINIClass const & ini)
{
	char share[32];
	if (ini.Get_String(Name(), "GarrisonDamage", "", share, sizeof(share)) > 0) {
		GarrisonDamage = std::clamp((double)_Parse_Percentage(share), 0.0, 10.0);
	}
}


void WarheadTypeClass::Read_Visceroid_Chance(CCINIClass const & ini)
{
	VisceroidChance = std::clamp(ini.Get_Int(Name(), "VisceroidChance", VisceroidChance), 0, 100);
}


void WarheadTypeClass::Read_Tiberium_Heal_Only(CCINIClass const & ini)
{
	IsTiberiumHealOnly = ini.Get_Bool(Name(), "TiberiumHealOnly", IsTiberiumHealOnly);
}


void WarheadTypeClass::Read_Local_Presentation(CCINIClass const & ini)
{
	if (ini.Is_Present(Name())) {
		CombatLightSize = WarheadFX::Sanitize_Light_Size(ini.Get_Float(Name(), "CombatLightSize", CombatLightSize));
		ShakeXlo = ini.Get_Int(Name(), "ShakeXlo", ShakeXlo);
		ShakeXhi = ini.Get_Int(Name(), "ShakeXhi", ShakeXhi);
		ShakeYlo = ini.Get_Int(Name(), "ShakeYlo", ShakeYlo);
		ShakeYhi = ini.Get_Int(Name(), "ShakeYhi", ShakeYhi);
	}
}


void WarheadTypeClass::Read_Seed_Tiberium(CCINIClass const & ini)
{
	char seed[32];
	if (ini.Get_String(Name(), "SeedTiberium", "", seed, sizeof(seed)) > 0) {
		SeedTiberium = -1;
		for (int index = 0; index < Tiberiums.Count(); index++) {
			if (!strcmpi(seed, Tiberiums[index]->Name())) {
				SeedTiberium = index;
				break;
			}
		}

		// Warheads are read before the Tiberium types exist, so on the first read the name is found in the list itself.
		char name[32];
		for (int entry = 0; SeedTiberium < 0 && entry < ini.Entry_Count("Tiberiums"); entry++) {
			char const * key = ini.Get_Entry("Tiberiums", entry);
			if (ini.Get_String("Tiberiums", key, "", name, sizeof(name)) > 0 && !strcmpi(seed, name)) {
				SeedTiberium = atoi(key);
			}
		}
	}
}


/// <summary>
/// Adds this warhead's data to the game state checksum.
/// This routine is used by the multiplayer sync check to prove that every machine in the
/// game is playing with the same warhead rules.
/// </summary>
void WarheadTypeClass::Compute_CRC(CRCEngine &crc) const
{
	BASECLASS::Compute_CRC(crc);
	crc(SpreadFactor);
	crc(IsWallDestroyer);
	crc(IsWoodDestroyer);
	crc(IsTiberiumDestroyer);
	crc(IsOrganic);
	crc(IsSparky);
	crc(IsFire);
	crc(IsConventional);
	crc(IsRocker);
	crc(IsBright);
	crc(Deform);
	crc(DeformThreshhold);
	crc(ProneDamage);
	crc(IsVeinhole);
	crc(TiberiumFriendlyHeal);
	crc(DamageScale);
	crc(DamageSplit);
	crc(SeedTiberium);
	crc(SeedRadius);
	crc(SeedStage);
	crc(GarrisonDamage);
	if (VisceroidChance > 0) {
		crc(VisceroidChance);
	}
	if (Knockback != -1) {
		crc(Knockback);
	}
	if (IsTiberiumHealOnly) {
		crc(IsTiberiumHealOnly);
	}
	// Written only when a key is set, so a ruleset that sets none keeps its checksum.
	if (MinDamage >= 0 || InfantryModifier != 1.0 || VehicleModifier != 1.0 || AircraftModifier != 1.0 || BuildingModifier != 1.0
		|| TerrainModifier != 1.0 || !AffectsAllies || IsWallAbsoluteDestroyer) {
		crc(MinDamage);
		crc(InfantryModifier);
		crc(VehicleModifier);
		crc(AircraftModifier);
		crc(BuildingModifier);
		crc(TerrainModifier);
		crc(AffectsAllies);
		crc(IsWallAbsoluteDestroyer);
	}
	if (CellSpread != -1.0 || PercentAtMax != 1.0 || IsSnapToCellCenter || IsVolumetric
		|| ScorchChance != 0.0 || ScorchPercentAtMax != 1.0
		|| CraterChance != 0.0 || CraterPercentAtMax != 1.0
		|| CellAnimChance != 0.0 || CellAnimPercentAtMax != 1.0
		|| CellAnim.Count() > 0) {
		crc(CellSpread);
		crc(PercentAtMax);
		crc(IsSnapToCellCenter);
		crc(IsVolumetric);
		crc(ScorchChance);
		crc(ScorchPercentAtMax);
		crc(CraterChance);
		crc(CraterPercentAtMax);
		crc(CellAnimChance);
		crc(CellAnimPercentAtMax);
		crc(CellAnim.Count());
	}
	for (int armor = ARMOR_FIRST; armor < ARMOR_COUNT; armor++) {
		crc(Modifier[armor]);
	}
	if (static_cast<int>(ArmorData.Entries.size()) > ARMOR_COUNT || ArmorData.Has_NonDefault_Permissions() || ExplicitOrganic.has_value()) {
		crc(static_cast<int>(ArmorData.Entries.size()));
		for (auto const & entry : ArmorData.Entries) {
			crc(entry.Modifier);
			crc(entry.ForceFire);
			crc(entry.Retaliate);
			crc(entry.PassiveAcquire);
		}
		if (ExplicitOrganic.has_value()) {
			crc(*ExplicitOrganic);
		}
	}

	crc(ExplosionSet.Count());
	crc(InfantryDeath);
}


/// <summary>
/// Fetches the class identifier of this object.
/// This routine is part of the persistence interface. The save code stores the identifier
/// so that the object can be recognized when the game is loaded back in.
/// </summary>
/// <param name="retval">Pointer to the identifier to fill in.</param>
/// <returns>Returns with S_OK, or E_POINTER if no destination was supplied.</returns>
HRESULT STDMETHODCALLTYPE WarheadTypeClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_WarheadTypeClass;
	return(S_OK);
}


/// <summary>
/// Lists the members this warhead carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void WarheadTypeClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(Deform);
	stream.Serialize(Modifier);
	stream.Serialize(ProneDamage);
	stream.Serialize(DeformThreshhold);
	stream.Serialize(ExplosionSet);
	stream.Serialize(InfantryDeath);
	stream.Serialize(SpreadFactor);
	stream.Serialize(WebDuration);
	stream.Serialize(WebDurationVariation);
	stream.Serialize(WebRadius);
	stream.Serialize(LimpetFactor);
	stream.Serialize(Particle);
	stream.Serialize(IsWallDestroyer);
	stream.Serialize(IsWebby);
	stream.Serialize(IsWoodDestroyer);
	stream.Serialize(IsTiberiumDestroyer);
	stream.Serialize(IsOrganic);
	stream.Serialize(IsSparky);
	stream.Serialize(IsFire);
	stream.Serialize(IsConventional);
	stream.Serialize(IsRocker);
	stream.Serialize(IsBright);
	stream.Serialize(IsEMEffect);
	stream.Serialize(IsVeinhole);

	// An older save takes this from its ruleset once the load knows it (Get_All in saveload.cpp).
	if (stream.Version() >= 0x00020D) {
		stream.Serialize(TiberiumFriendlyHeal);
	}
	if (stream.Version() >= 0x00021A) {
		stream.Serialize(DamageScale);
		stream.Serialize(DamageSplit);
	}
	if (stream.Version() >= 0x00021B) {
		stream.Serialize(SeedTiberium);
		stream.Serialize(SeedRadius);
		stream.Serialize(SeedStage);
	}
	if (stream.Version() >= 0x00022F) {
		stream.Serialize(GarrisonDamage);
	}
	if (stream.Version() >= 0x000235) {
		stream.Serialize(MinDamage);
		stream.Serialize(InfantryModifier);
		stream.Serialize(VehicleModifier);
		stream.Serialize(AircraftModifier);
		stream.Serialize(BuildingModifier);
		stream.Serialize(TerrainModifier);
		stream.Serialize(AffectsAllies);
		stream.Serialize(IsWallAbsoluteDestroyer);
	}
	if (stream.Version() >= SaveStamps::Combat_Options) {
		stream.Serialize(CellSpread);
		stream.Serialize(PercentAtMax);
		stream.Serialize(IsSnapToCellCenter);
		stream.Serialize(IsVolumetric);
		stream.Serialize(ScorchChance);
		stream.Serialize(ScorchPercentAtMax);
		stream.Serialize(CraterChance);
		stream.Serialize(CraterPercentAtMax);
		stream.Serialize(CellAnimChance);
		stream.Serialize(CellAnimPercentAtMax);
		stream.Serialize(CellAnim);
	} else if (stream.Is_Loading()) {
		CellSpread = -1.0;
		PercentAtMax = 1.0;
		IsSnapToCellCenter = false;
		IsVolumetric = false;
		ScorchChance = 0.0;
		ScorchPercentAtMax = 1.0;
		CraterChance = 0.0;
		CraterPercentAtMax = 1.0;
		CellAnimChance = 0.0;
		CellAnimPercentAtMax = 1.0;
		CellAnim.Clear();
	}
	if (stream.Version() >= SaveStamps::Armor_And_Eva_Registries) {
		int count = static_cast<int>(ArmorData.Entries.size());
		stream.Serialize(count);
		if (stream.Is_Loading()) {
			if (count < ARMOR_COUNT || count > 1024) {
				ArmorData.Reset_Builtins(Modifier);
			} else {
				ArmorData.Entries.resize(static_cast<size_t>(count));
			}
		}
		for (auto & entry : ArmorData.Entries) {
			stream.Serialize(entry.Modifier);
			stream.Serialize(entry.ForceFire);
			stream.Serialize(entry.Retaliate);
			stream.Serialize(entry.PassiveAcquire);
			stream.Serialize(entry.HasModifier);
			stream.Serialize(entry.HasForceFire);
			stream.Serialize(entry.HasRetaliate);
			stream.Serialize(entry.HasPassiveAcquire);
		}
		bool has_org = ExplicitOrganic.has_value();
		bool org_val = ExplicitOrganic.value_or(false);
		stream.Serialize(has_org);
		stream.Serialize(org_val);
		if (stream.Is_Loading()) {
			ExplicitOrganic = has_org ? std::optional<bool>(org_val) : std::nullopt;
		}
	} else if (stream.Is_Loading()) {
		ArmorData.Reset_Builtins(Modifier);
		ExplicitOrganic.reset();
	}
	if (stream.Version() >= SaveStamps::Infantry_Physics) {
		stream.Serialize(Knockback);
	} else if (stream.Is_Loading()) {
		Knockback = -1;
	}
}


double WarheadTypeClass::Kind_Modifier(RTTIType rtti) const
{
	switch (rtti) {
		case RTTI_INFANTRY:
			return(InfantryModifier);
		case RTTI_UNIT:
			return(VehicleModifier);
		case RTTI_AIRCRAFT:
			return(AircraftModifier);
		case RTTI_BUILDING:
			return(BuildingModifier);
		case RTTI_TERRAIN:
			return(TerrainModifier);
		default:
			break;
	}
	return(1.0);
}


int WarheadTypeClass::Split_Damage(int damage) const
{
	if (DamageSplit <= 1 || damage == 0) {
		return(damage);
	}
	int const size = std::abs(damage);
	int points = size / DamageSplit;
	int const remainder = size % DamageSplit;
	if (remainder > 0 && Random_Pick(0, DamageSplit - 1) < remainder) {
		points++;
	}
	return(damage < 0 ? -points : points);
}


/// <summary>
/// Fetches the warhead of the name specified, creating it if it does not exist yet.
/// Use this routine while processing the rules so that a warhead mentioned before its own
/// section has been read will still resolve to a real object.
/// </summary>
/// <param name="name">The INI name of the warhead desired.</param>
/// <returns>Returns with a pointer to the warhead type of that name.</returns>
WarheadTypeClass * WarheadTypeClass::Find_Or_Make(const char * name)
{
	return(TFind_Or_Make<WarheadTypeClass>(name, Warheads));
}


/// <summary>
/// Removes any reference this warhead holds to the specified object.
/// This routine is called when an object is about to be destroyed so that the warhead
/// will not be left pointing at it.
/// </summary>
void WarheadTypeClass::Detach(AbstractClass const * target, bool all)
{
	if (target == (AbstractClass *)Particle) {
		Particle = NULL;
	}
	ExplosionSet.Delete((AnimTypeClass *)target);
	CellAnim.Delete((AnimTypeClass *)target);
}


/// <summary>
/// Finds the warhead type that goes by the name specified.
/// This routine is used when resolving a warhead reference in the rules database.
/// </summary>
/// <param name="name">The INI name of the warhead to search for.</param>
/// <returns>Returns with a pointer to the warhead type. Otherwise, NULL is returned.</returns>
WarheadTypeClass *WarheadTypeClass::From_Name(char const * name)
{
	for (int index = 0; index < Warheads.Count(); index++) {
		if (stricmp(Warheads[index]->Name(), name) == 0) {
			return(Warheads[index]);
		}
	}
	return(NULL);
}


/// <summary>
/// Fetches the RTTI type of this object.
/// </summary>
/// <returns>Returns with the RTTI identifier that marks this object as a warhead type.</returns>
RTTIType WarheadTypeClass::Fetch_RTTI(void) const
{
	return(RTTI_WARHEADTYPE);
}
