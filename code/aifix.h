#pragma once

#include "gamemode.h"

class HouseClass;

// Switches for the Definitive computer-player fixes; modernization/docs/ai_review.md section 5 owns the list.
namespace AIFix
{
	// The active ruleset is saved and shared by every player, so the simulation may test it.
	inline bool Active(void) { return(Rulesets::Is_Definitive()); }

	// Economy and team fixes (lane E, b54-ai-economy).
	inline bool Power_Headroom(void) { return(Active()); }
	inline bool Tiberium_Short_Recheck(void) { return(Active()); }
	inline bool Placement_Fallback(void) { return(Active()); }
	inline bool Early_Refineries(void) { return(Active()); }
	inline bool Team_Cap_Release(void) { return(Active()); }
	inline bool Team_From_Owned_Units(void) { return(Active()); }
	inline bool Launch_Unfillable_Teams(void) { return(Active()); }
	inline bool Crush_Hard_Computer_Only(void) { return(Active()); }

	// Target and vision fixes (lane T, b54-ai-targets).
	inline bool Enemy_Never_None(void) { return(Active()); }
	inline bool Threat_Distance_In_Cells(void) { return(Active()); }
	inline bool Ring_Scan_Keeps_Best(void) { return(Active()); }
	inline bool Super_Weapons_Need_Vision(void) { return(Active()); }
	inline bool Building_Picks_Need_Vision(void) { return(Active()); }
	inline bool Attack_Teams_Scout_First(void) { return(Active()); }
	// A scout goes to the enemy start positions it has not seen before any other ground.
	inline bool Scout_Enemy_Starts_First(void) { return(Active()); }

	// Defence, retaliation and learning fixes (lane D, b54-ai-defence).
	inline bool Retaliation_Reach(void) { return(Active()); }
	inline bool Artillery_Stays_Deployed(void) { return(Active()); }
	inline bool Trigger_Credit_By_Level(void) { return(Active()); }
	inline bool Base_Defence_Reach(void) { return(Active()); }
	inline bool Base_Defence_Air(void) { return(Active()); }
	inline bool Drop_Pods_At_Enemy(void) { return(Active()); }
	inline bool Hunter_Seeker_Known_Value(void) { return(Active()); }
	// The computer rates an object whose first weapon cannot hit aircraft by its second weapon (TechnoClass::Anti_Air).
	inline bool Anti_Air_Secondary(void) { return(Active()); }

	// Vision, opportunity and base fixes that ran under every ruleset (b55-leaks-world).
	inline bool Vision_Limits_Targets(void) { return(Active()); }
	inline bool Seize_Opportunities(void) { return(Active()); }
	inline bool Defences_On_Wall_Nodes(void) { return(Active()); }
	inline bool Upgrade_Skips_Leaving_Hosts(void) { return(Active()); }

	// A captured tech structure that builds (the Abandoned War Factory) neither produces for the computer nor counts as its last factory.
	inline bool Tech_Factories_Idle(void) { return(Active()); }

	// Every ruleset: only a mode that bars structures (Megawealth) reaches it, and without it no house there can build a War Factory or Radar.
	inline bool Barred_Prerequisites_Met(void) { return(true); }

	// The computer-player overhaul runs only for houses whose seat is "new" (aiseat.h, HouseClass::AISeat); each
	// query also honours its feature's rules key (RulesClass::AIOverhaul). Defined in aiseat.cpp.
	// The search of stage 1a: off in the campaign, Sole Survivor, Disc Arena, Orbital Drop and for the horde.
	bool New_Search(HouseClass const * house);
	// The defence of stage 2: off in the campaign and for the horde; on for the computer allies in Horde Defence.
	bool New_Defence(HouseClass const * house);
	// The bigger and sooner attacks of stage 3 (aiattack.h): off in the campaign and in the modes the search is off in.
	bool New_Attack(HouseClass const * house);
	// The waves that gather and fight of stage 4 (aiarmy.h): where stage 3 runs, and its own rules key.
	bool New_Army(HouseClass const * house);
	// learn-2431: learning within a match of stage 6 (ailearn.h): where stage 3 runs, and its own rules key.
	bool New_Learn(HouseClass const * house);
	// styles-2432: the style and level tables of stage 7 as rules data (aistyles.h): every new computer, and the rules
	// key AINewStyles=.
	bool New_Styles(HouseClass const * house);
	// --- tactics-2441 ---
	bool New_Powers(HouseClass const * house);
	bool New_Retreat(HouseClass const * house);
	bool New_Faction_Tools(HouseClass const * house);
	// --- tactics-2441 ---
	// A computer house that defends in a Horde Defence match, classic or new; not the horde's own house.
	bool Horde_Defender(HouseClass const * house);
	// The seat value for a computer house made now, or for a house a computer takes over; forced is a harness force
	// (AISeat::FORCE_NONE for none).
	int Initial_Seat(int forced);
}
