/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Decisions behind the campaign mission fixes: an attack-waypoint step whose target is gone, the
// stock map corrections, who holds a garrisoned structure and who leaves it alive, the cheats on
// controlled houses, and a map's own lighting under the clock.

#include "cheats.h"
#include "garrisonhold.h"
#include "mapfix.h"
#include "maplight.h"
#include "teamwaypt.h"
#include "techcapture.h"

#include <cstdio>
#include <cstring>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

}


int main(void)
{
	// Attack waypoint (NOD10A: the Mammoth Mk II's weapons test).
	using TeamWaypoint::CellContentType;
	using TeamWaypoint::Target_Gone;
	CellContentType bare;
	Check(Target_Gone(false, bare), "a ground team's step on a bare cell is over when another step follows");
	Check(!Target_Gone(false, bare, false, false), "a terminal computer ground step on a bare staging cell stays active (FSGDI07)");
	Check(Target_Gone(false, bare, false, true), "a terminal human ground step on a bare cell ends (GDI1A Airborne Rangers, NOD8A)");
	Check(!Target_Gone(true, bare, false, true), "human-owned aircraft may still attack a bare cell");
	Check(!Target_Gone(true, bare), "an aircraft team may attack a bare cell (drops, bombing runs)");
	CellContentType object;
	object.Object = true;
	Check(!Target_Gone(false, object), "an object on the cell is still the target");
	CellContentType bridge;
	bridge.Overlay = true;
	Check(!Target_Gone(false, bridge), "a bridge overlay is a target (Hammerfest's MLRS bridge run)");
	CellContentType low;
	low.Bridge = true;
	Check(!Target_Gone(false, low), "a bridge tile or a cell under a bridge is a target");
	CellContentType cliff;
	cliff.Cliff = true;
	Check(!Target_Gone(false, cliff), "a cliff that can be blasted down is a target (Rescue Tratos)");

	// Stock map corrections (FSNOD09 "Make enemy 3").
	using MapFix::Entries;
	using MapFix::EntryType;
	using MapFix::Map_Matches;
	using MapFix::Applies;
	Check(Map_Matches("FSNOD09.MAP", "fsnod09.map"), "a map name matches in any case");
	Check(Map_Matches("FSNOD09.MAP", "C:\\Westwood\\SUN\\Maps\\FSNOD09.MAP"), "a map name matches through a path");
	Check(!Map_Matches("FSNOD09.MAP", "FSGDI09.MAP") && !Map_Matches("FSNOD09.MAP", "FSNOD09.MAP2"), "other maps do not match");
	EntryType const & make_enemy = Entries[0];
	Check(std::strcmp(make_enemy.Fixed, "1,38,0,1,0,0,0,0,A") == 0, "Make enemy 3 becomes TACTION_MAKE_ENEMY (38) with Nod");
	Check(Applies(make_enemy, "FSNOD09.MAP", "Actions", "0B0487C0", "1,37,0,1,0,0,0,0,A"), "the stock line is corrected");
	Check(!Applies(make_enemy, "FSNOD09.MAP", "Actions", "0B0487C0", "1,38,0,1,0,0,0,0,A"), "an already corrected line is left alone");
	Check(!Applies(make_enemy, "FSNOD09.MAP", "Actions", "0B0487C0", "1,37,0,2,0,0,0,0,A"), "an edited map is left alone");
	Check(!Applies(make_enemy, "FSGDI09.MAP", "Actions", "0B0487C0", "1,37,0,1,0,0,0,0,A"), "the GDI twin of the map is not touched");
	for (EntryType const & entry : Entries) {
		Check(std::strcmp(entry.Stock, entry.Fixed) != 0, "every correction changes its line");
	}

	// Garrisons (GDI 10: the mutants and Umagon of house Special).
	using GarrisonHold::Is_Unheld;
	using GarrisonHold::Entry_Type;
	using GarrisonHold::Entry_Takes_Over;
	Check(Is_Unheld(true, 0), "an empty neutral structure is open to anyone");
	Check(!Is_Unheld(true, 2), "Special's soldiers inside hold the structure");
	Check(!Is_Unheld(false, 0), "a structure of a fighting house is held");
	Check(Entry_Type(true, false, 0, 5, true, false) == 1, "any occupier may enter an empty neutral structure");
	Check(Entry_Type(false, false, 2, 5, true, false) == 0, "an enemy occupier may not walk into a held garrison");
	Check(Entry_Type(false, false, 2, 5, true, true) == 2, "an enemy assaulter breaches a held garrison");
	Check(Entry_Type(false, false, 0, 5, true, true) == 0, "an assaulter has nothing to breach in an empty enemy structure");
	Check(Entry_Type(false, true, 2, 5, true, false) == 1, "a friend joins a held garrison");
	Check(Entry_Type(false, true, 5, 5, true, false) == 0, "a full garrison takes no one");
	Check(Entry_Type(true, false, 0, 5, false, true) == 0, "a pure assaulter does not occupy");
	Check(Entry_Takes_Over(false, 0, true), "walking into an empty structure takes it over");
	Check(!Entry_Takes_Over(false, 2, true), "a GDI soldier joining Special's mutants leaves the structure, and them, to Special");
	Check(Entry_Takes_Over(false, 0, false), "a breach clears the structure and takes it");
	Check(!Entry_Takes_Over(true, 0, true), "a soldier of the holding house takes nothing over");

	// Mission-critical occupants leave a falling, breached or burning garrison alive.
	using GarrisonHold::Is_Critical;
	Check(Is_Critical(true, true, false, true), "a player's soldier whose death a trigger watches (Umagon dies) is critical");
	Check(Is_Critical(true, true, true, false), "a soldier of a second house handed to the player (the mutants) is critical");
	Check(!Is_Critical(true, true, false, false), "an ordinary soldier of the player's own house is not");
	Check(!Is_Critical(true, false, false, true), "an enemy whose death a trigger watches is not");
	Check(!Is_Critical(false, true, true, true), "nothing is critical outside the campaign");

	// Cheats on the other houses a mission hands the player (Umagon, the mutants, Tratos).
	using Cheats::Covers_House;
	Check(Covers_House(CHEAT_GOD_MODE, true, true) && Covers_House(CHEAT_MONEYBAGS, true, false), "every cheat covers the house that turned it on");
	Check(Covers_House(CHEAT_GOD_MODE, false, true), "God mode covers Umagon's or the mutants' house");
	Check(Covers_House(CHEAT_MANIFEST_DESTINY, false, true), "Manifest Destiny covers a controlled house");
	Check(!Covers_House(CHEAT_MONEYBAGS, false, true) && !Covers_House(CHEAT_SOCIAL_ENGINEERING, false, true), "the purse and build cheats stay with the player's house");
	Check(!Covers_House(CHEAT_GOD_MODE, false, false), "a house the player does not control is not covered");

	// Which hits God mode turns away from a covered object (Nod 12A's toxin soldiers, Jake, the captured base).
	using Cheats::Turns_Away;
	Check(Turns_Away(true, 50, false, true, false), "an enemy's shot is turned away");
	Check(Turns_Away(true, 50, false, false, false), "a blast nobody fired (an ion storm, a veinhole) is turned away");
	Check(Turns_Away(true, 50, false, true, true), "friendly fire from the object's own house is turned away");
	Check(Turns_Away(true, 50, true, true, false), "forced damage another house deals (C4, a laser fence) is turned away");
	Check(!Turns_Away(true, 50, true, false, false), "a removal with nobody behind it (stuck, crashed, the bridge gone) still kills");
	Check(!Turns_Away(true, 50, true, true, true), "forced damage of the object's own house (its own fence, its own charge) still lands");
	Check(!Turns_Away(true, -20, false, true, false), "healing is never turned away");
	Check(!Turns_Away(false, 50, false, true, false), "an object of a house God mode does not cover takes the hit");

	// A map's own lighting under the clock (GDI 1: ambient 0.37, tint 145/125/100).
	using namespace MapLight;
	int const DUSK = (18 * 60 * 65536) / 1440;
	int const gdi1[3] = {145, 125, 100};
	int const neutral[3] = {100, 101, 100};
	int const dusk_colour[3] = {116, 104, 86};
	int const night_colour[3] = {82, 92, 118};
	Check(Is_Neutral(neutral) && !Is_Neutral(gdi1), "a tint within 2 points is neutral, GDI 1's amber is not");
	Check(Anchor_U(37, 145, 100, 0) == DUSK, "a warm dark map is an 18:00 evening, not a night");
	Check(Anchor_U(55, 110, 100, 0) == (16 * 60 + 30) * 65536 / 1440, "a warm bright map is 16:30");
	Check(Anchor_U(30, 100, 115, 0) == 21 * 60 * 65536 / 1440, "a dark cool map is a night");
	Check(Anchor_U(90, 100, 100, 1234) == 1234, "any other map keeps the caller's day hour");
	Check(Ambient(37, 750, 750) == 37, "at its own hour the map keeps its ambient");
	Check(Ambient(37, 1000, 750) == 49, "noon is brighter by the hours' ratio");
	Check(Ambient(37, 400, 750) == NIGHT_FLOOR, "night never darkens a map below the floor");
	Check(Ambient(20, 400, 750) == 20, "a map authored below the floor keeps its own level");
	Check(Ambient(90, 1000, 400) == 90, "a map authored above the ceiling is not brightened past itself");
	int out[3];
	Tint(gdi1, dusk_colour, dusk_colour, out);
	Check(out[0] == 145 && out[1] == 125 && out[2] == 100, "at its own hour the map shows its own tint");
	int kept = 0;
	Tint(gdi1, night_colour, dusk_colour, out, &kept);
	Check(out[0] > out[1] && out[1] > out[2], "GDI 1 stays amber at midnight");
	Check(2 * (out[0] - out[2]) >= (gdi1[0] - gdi1[2]) - 2, "at least half of the map's own colour survives the night");
	Check(kept > 0 && kept < 1000, "the night's blue is scaled down, not dropped");
	int const plain[3] = {100, 100, 100};
	Tint(plain, night_colour, dusk_colour, out, &kept);
	Check(kept == 1000 && out[2] > out[0], "a neutral tint takes the hour's change in full");

	// Engineer capture of allied passive/neutral tech buildings and campaign objectives (17a, 17b).
	using TechCapture::Engineer_Can_Capture_Ally;
	Check(Engineer_Can_Capture_Ally(true, true, false, true, false), "an allied neutral tech building (CAMACH/CA0008/CAHOSP) is capturable");
	Check(Engineer_Can_Capture_Ally(true, false, true, true, false), "a capturable campaign objective reverted to Neutral (GDI3B CA0004) stays capturable");
	Check(!Engineer_Can_Capture_Ally(true, true, false, false, false), "an active allied faction building is repaired instead of captured");
	Check(!Engineer_Can_Capture_Ally(true, true, true, true, true), "a building already owned by the engineer's own house is never captured");
	Check(!Engineer_Can_Capture_Ally(false, true, true, true, false), "a non-capturable civilian structure cannot be captured");
	Check(!Engineer_Can_Capture_Ally(true, false, false, true, false), "a plain non-tech non-objective passive building stays allied");

	// Campaign storm gating for support powers (17c).
	using TechCapture::Support_Craft_Storm_Bound;
	Check(Support_Craft_Storm_Bound(false, false, true) && Support_Craft_Storm_Bound(false, false, false), "air raid craft are always held during an ion storm");
	Check(!Support_Craft_Storm_Bound(false, true, true), "outside the campaign dropships fly safely through ion storms");
	Check(Support_Craft_Storm_Bound(false, true, false), "in the campaign (GAME_NORMAL) dropships are held during ion storms");
	Check(!Support_Craft_Storm_Bound(true, false, false), "hunter-seekers are never storm-bound");

	// Definitive split bans mapping (17d: LPST -> NLPST, MCV -> NMCV).
	using TechCapture::SplitBans;
	Check(std::strcmp(SplitBans[0].Base, "LPST") == 0 && std::strcmp(SplitBans[0].Split, "NLPST") == 0, "LPST maps to NLPST");
	Check(std::strcmp(SplitBans[1].Base, "MCV") == 0 && std::strcmp(SplitBans[1].Split, "NMCV") == 0, "MCV maps to NMCV");

	// Campaign ConYard MCVDeploy gating (17e: FSGDI07 MCVDeploy=yes).
	using TechCapture::Can_ConYard_Redeploy;
	Check(Can_ConYard_Redeploy(true, true, true, false), "campaign honors [SpecialFlags] MCVDeploy=yes even if skirmish MCVRedeploy is off");
	Check(!Can_ConYard_Redeploy(true, true, false, true), "campaign keeps MCVDeploy=no maps blocked even if skirmish MCVRedeploy is on");
	Check(Can_ConYard_Redeploy(true, false, false, true) && !Can_ConYard_Redeploy(true, false, true, false), "skirmish/MP uses MCVRedeploy");
	Check(!Can_ConYard_Redeploy(false, true, true, true), "AI construction yards do not player-redeploy");

	// Name-keyed tech structure classification: CAMACH is the Tech Mech Bay; ABAN16/CITY19 are plain gas stations again.
	using TechCapture::Tech_Name_Flags_For;
	Check(Tech_Name_Flags_For("CAMACH") == (TechCapture::TECHNAME_MACHINE_SHOP | TechCapture::TECHNAME_MECH_BAY),
		"CAMACH carries both machine-shop and mech-bay flags");
	Check(Tech_Name_Flags_For("camach") == (TechCapture::TECHNAME_MACHINE_SHOP | TechCapture::TECHNAME_MECH_BAY),
		"CAMACH tech-name lookup is case-insensitive");
	Check(Tech_Name_Flags_For("ABAN16") == 0 && Tech_Name_Flags_For("aban16") == 0,
		"ABAN16 no longer carries any tech mech-bay flag");
	Check(Tech_Name_Flags_For("CITY19") == 0 && Tech_Name_Flags_For("city19") == 0,
		"CITY19 no longer carries any tech mech-bay flag");
	Check(Tech_Name_Flags_For("CA0008") == TechCapture::TECHNAME_MUTANT_HOVEL && Tech_Name_Flags_For("CA0009") == 0,
		"CA0008 is the mutant hovel while CA0009 stays plain civilian");
	Check(Tech_Name_Flags_For("CASENSOR") == TechCapture::TECHNAME_CIVILIAN_ARRAY && Tech_Name_Flags_For("CAARAY") == 0,
		"CASENSOR is the threat-sensor array while CAARAY stays plain civilian");
	Check(Tech_Name_Flags_For("CAHOSP") == TechCapture::TECHNAME_HOSPITAL
		&& Tech_Name_Flags_For("HOSP") == TechCapture::TECHNAME_HOSP
		&& Tech_Name_Flags_For("CAOIILD") == TechCapture::TECHNAME_OIL_DERRICK,
		"hospital and oil-derrick tech name flags stay intact");
	Check(Tech_Name_Flags_For(nullptr) == 0 && Tech_Name_Flags_For("") == 0 && Tech_Name_Flags_For("CITY01") == 0,
		"null, empty and plain civilian building names return no tech flags");

	return(Failures == 0 ? 0 : 1);
}
