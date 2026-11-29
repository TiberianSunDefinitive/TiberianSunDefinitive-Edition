#pragma once

#include "gamemode.h"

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
}
