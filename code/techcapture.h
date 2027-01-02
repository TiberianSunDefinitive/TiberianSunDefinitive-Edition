/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pure policy helpers for campaign engine fixes: allied passive/neutral tech and objective capture,
// storm-held campaign support air strikes and dropships, definitive split unit bans, and campaign
// MCV redeploy gating.

#pragma once

namespace TechCapture
{

enum : unsigned char
{
	TECHNAME_OIL_DERRICK = 0x01,
	TECHNAME_HOSPITAL = 0x02,
	TECHNAME_HOSP = 0x04,
	TECHNAME_MACHINE_SHOP = 0x08,
	TECHNAME_MECH_BAY = 0x10,
	TECHNAME_MUTANT_HOVEL = 0x20,
	TECHNAME_CIVILIAN_ARRAY = 0x40,
};

inline bool Equals_Ascii_NoCase(char const * a, char const * b)
{
	if (a == nullptr || b == nullptr) {
		return(false);
	}
	while (*a != '\0' && *b != '\0') {
		unsigned char ca = static_cast<unsigned char>(*a++);
		unsigned char cb = static_cast<unsigned char>(*b++);
		if (ca >= 'a' && ca <= 'z') ca = static_cast<unsigned char>(ca - ('a' - 'A'));
		if (cb >= 'a' && cb <= 'z') cb = static_cast<unsigned char>(cb - ('a' - 'A'));
		if (ca != cb) {
			return(false);
		}
	}
	return(*a == '\0' && *b == '\0');
}

// Name-keyed tech structure classification for BuildingTypeClass::Tech_Name_Flags.
// ABAN16 and CITY19 are restored to ordinary civilian gas stations; CAMACH is the Tech Mech Bay.
inline unsigned char Tech_Name_Flags_For(char const * ini_name)
{
	unsigned char flags = 0;
	if (Equals_Ascii_NoCase(ini_name, "CAOIILD")) flags |= TECHNAME_OIL_DERRICK;
	if (Equals_Ascii_NoCase(ini_name, "CAHOSP")) flags |= TECHNAME_HOSPITAL;
	if (Equals_Ascii_NoCase(ini_name, "HOSP")) flags |= TECHNAME_HOSP;
	if (Equals_Ascii_NoCase(ini_name, "CAMACH")) flags |= TECHNAME_MACHINE_SHOP | TECHNAME_MECH_BAY;
	if (Equals_Ascii_NoCase(ini_name, "CA0008")) flags |= TECHNAME_MUTANT_HOVEL;
	if (Equals_Ascii_NoCase(ini_name, "CASENSOR")) flags |= TECHNAME_CIVILIAN_ARRAY;
	return(flags);
}

struct SplitBanEntry
{
	char const * Base;
	char const * Split;
};

// Map bans on stock units also cover the Definitive Edition Nod variants introduced when Nod
// received dedicated types after the original campaign maps were authored.
inline constexpr SplitBanEntry SplitBans[] = {
	{"LPST", "NLPST"},
	{"MCV", "NMCV"},
};


/// <summary>
/// Can an engineer capture an allied building instead of repairing it?
/// True only for capturable tech structures or campaign objective buildings held by a neutral or
/// passive house (never the engineer's own house or an active allied fighting house).
/// </summary>
inline bool Engineer_Can_Capture_Ally(
	bool is_captureable_here,
	bool is_tech_structure,
	bool is_objective,
	bool owner_is_passive_or_neutral,
	bool same_house)
{
	if (!is_captureable_here || same_house || !owner_is_passive_or_neutral) {
		return(false);
	}
	return(is_tech_structure || is_objective);
}


/// <summary>
/// Can a construction yard pack up back into an MCV/NMCV on move order?
/// In the campaign (GAME_NORMAL), honors the scenario's [SpecialFlags] MCVDeploy flag; outside
/// the campaign, honors the lobby/skirmish MCVRedeploy option. Only human-controlled yards redeploy.
/// </summary>
inline bool Can_ConYard_Redeploy(
	bool is_human_player,
	bool is_campaign,
	bool campaign_mcv_deploy,
	bool session_mcv_redeploy)
{
	if (!is_human_player) {
		return(false);
	}
	return(is_campaign ? campaign_mcv_deploy : session_mcv_redeploy);
}


/// <summary>
/// Is an edge-arriving support craft held by an active ion storm under Definitive rules?
/// Hunter-Seekers are always immune. Dropships fly through storms outside the campaign (where
/// Ion_Storm_Rules exempts them), so they are only held during campaign (GAME_NORMAL) storms.
/// </summary>
inline bool Support_Craft_Storm_Bound(bool is_hunter_seeker, bool is_dropship, bool dropship_storm_safe)
{
	if (is_hunter_seeker) {
		return(false);
	}
	return(!is_dropship || !dropship_storm_safe);
}

}
