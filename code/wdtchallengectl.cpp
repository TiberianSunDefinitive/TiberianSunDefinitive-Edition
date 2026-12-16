/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "wdtchallengectl.h"

#include "_rules.h"
#include "aircraft.h"
#include "airctype.h"
#include "building.h"
#include "builtype.h"
#include "cheats.h"
#include "dbgprint.h"
#include "globals.h"
#include "house.h"
#include "infantry.h"
#include "rules.h"
#include "scenario.h"
#include "session.h"
#include "stimer.h"
#include "techno.h"
#include "unit.h"
#include "worlddom.h"

#include <algorithm>
#include <cstdio>
#include <string>


namespace {

struct ChallengeStateType
{
	bool Started = false;
	long LastFrame = -1;
	bool Announced = false;
	bool Judged = false;
	WDTChallengeType Challenge;
	int Slot = -1;
	WDTChallengeFactsType Facts;
	bool Met = false;
	int MetSlot = -1;			// Handed to the tour record once.
};

ChallengeStateType State;


bool Takes_Part(void)
{
	return(Session.IsWDT && !Session.Play && Scen != nullptr && PlayerPtr != nullptr && !PlayerPtr->IsObserver);
}


bool Is_Enemy(HouseClass const * house)
{
	return(house != nullptr && house != PlayerPtr && !PlayerPtr->Is_Ally(house));
}


// Every figure is read from what a saved game carries, so a battle saved and loaded part way is judged alike.
WDTChallengeFactsType Gather(bool won)
{
	WDTChallengeFactsType f;
	HouseClass const * player = PlayerPtr;
	f.Won = won;
	f.Seconds = std::max((int)(Scen->ElapsedTimer.Value() / TIMER_SECOND), 0);
	f.StructuresLost = std::max(player->BuildingsLost, 0);
	f.UnitsLost = std::max(player->UnitsLost, 0);
	for (int index = 0; index < Houses.Count() && index < (int)ARRAY_SIZE(player->UnitsKilled); index++) {
		if (Is_Enemy(Houses[index])) f.UnitsKilled += std::max(player->UnitsKilled[index], 0);
	}
	for (int index = 0; index < AircraftTypes.Count(); index++) {
		f.AircraftBuilt += player->PAQuantity.Value(index);
	}
	for (int index = 0; index < BuildingTypes.Count(); index++) {
		BuildingTypeClass const * type = BuildingTypes[index];
		int const built = player->PBQuantity.Value(index);
		if (type == nullptr || built <= 0) continue;
		if (type->IsBaseDefense) f.DefencesBuilt += built;
		if (type->ToOverlay == nullptr && !type->IsFirestormWall && type->PowersUpBuilding.empty()) f.StructuresBuilt += built;
	}
	f.Harvested = (int)std::min<unsigned>(player->HarvestedCredits, 2000000000u);
	auto elite = [&](TechnoClass const * techno) {
		return(techno != nullptr && techno->IsActive && techno->Strength > 0 && techno->House == player && techno->Veterancy.Is_Elite());
	};
	for (int index = 0; index < Infantry.Count(); index++) if (elite(Infantry[index])) f.EliteUnits++;
	for (int index = 0; index < Units.Count(); index++) if (elite(Units[index])) f.EliteUnits++;
	for (int index = 0; index < Aircraft.Count(); index++) if (elite(Aircraft[index])) f.EliteUnits++;
	return(f);
}


// A new battle starts over; so does a saved one picked up part way through (WDT_Challenge_Match_Loaded).
void Restart_If_New(void)
{
	if (!State.Started || Frame < State.LastFrame || (State.Judged && ScenarioActive)) {
		State = ChallengeStateType();
		State.Started = true;
	}
}

}


bool WDT_Challenge_Aircraft_At(int tech)
{
	if (AircraftTypes.Count() == 0) {
		return(true);
	}
	for (int index = 0; index < AircraftTypes.Count(); index++) {
		AircraftTypeClass const * type = AircraftTypes[index];
		if (type != nullptr && type->Level >= 0 && type->Level <= tech) {
			return(true);
		}
	}
	return(false);
}


void WDT_Challenge_Sample(void)
{
	if (!Takes_Part()) {
		return;
	}
	Restart_If_New();
	State.LastFrame = Frame;
	if (State.Announced || State.Judged || Frame < 2 * TICKS_PER_SECOND) {
		return;
	}
	State.Announced = true;
	State.Challenge = WDT_Battle_Challenge(&State.Slot);
	if (!State.Challenge.Valid()) {
		return;
	}
	DebugString("WDT: challenge for territory %d: %s (%s)\n", State.Slot, WDT_Format_Challenge(State.Challenge).c_str(), WDT_Challenge_Text(State.Challenge).c_str());
	char text[128];
	std::snprintf(text, sizeof(text), "Challenge: %s.", WDT_Challenge_Sentence(State.Challenge).c_str());
	Session.Messages.Add_Message(NULL, 0, text, PlayerPtr->Scheme, TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW),
		int(Rule->MessageDelay * TICKS_PER_MINUTE));
}


void WDT_Challenge_Match_Loaded(void)
{
	State = ChallengeStateType();
}


void WDT_Challenge_Judge(bool won)
{
	if (!Takes_Part()) {
		return;
	}
	Restart_If_New();
	if (State.Judged) {
		return;
	}
	State.Judged = true;
	State.Challenge = WDT_Battle_Challenge(&State.Slot);
	if (!State.Challenge.Valid() || Cheats::Match_Unrated()) {
		State.Challenge = WDTChallengeType();
		return;
	}
	State.Facts = Gather(won);
	State.Met = WDT_Challenge_Met(State.Challenge, State.Facts);
	State.MetSlot = State.Met ? State.Slot : -1;
	DebugString("WDT: challenge %s for territory %d: %s; facts %s\n", WDT_Format_Challenge(State.Challenge).c_str(), State.Slot,
		State.Met ? "met" : "missed", WDT_Format_Challenge_Facts(State.Facts).c_str());
}


bool WDT_Challenge_Score_Note(std::string & head, std::string & rest)
{
	return(WDT_Challenge_Score_Line(Takes_Part(), State.Judged, State.Challenge, State.Facts, State.Met, head, rest));
}


// State outlives its battle (it is reset only when the next tour battle starts or a save loads), so both readers
// answer only while the game in play is a tour battle.
bool WDT_Challenge_In_Play(void)
{
	return(Takes_Part() && State.Started && State.Announced && State.Challenge.Valid());
}


int WDT_Challenge_Take_Met(void)
{
	int const slot = State.MetSlot;
	State.MetSlot = -1;
	return(slot);
}


void WDT_Challenge_Probe(void)
{
	if (!Takes_Part()) {
		DebugString("WDT: challenge probe: not a tour battle\n");
		return;
	}
	int slot = -1;
	WDTChallengeType const challenge = WDT_Battle_Challenge(&slot);
	if (!challenge.Valid()) {
		DebugString("WDT: challenge probe for territory %d: none\n", slot);
		return;
	}
	WDTChallengeFactsType const facts = Gather(true);
	DebugString("WDT: challenge probe %s for territory %d at frame %ld: %s if won now; facts %s\n", WDT_Format_Challenge(challenge).c_str(), slot,
		(long)Frame, WDT_Challenge_Met(challenge, facts) ? "met" : "missed", WDT_Format_Challenge_Facts(facts).c_str());
}
