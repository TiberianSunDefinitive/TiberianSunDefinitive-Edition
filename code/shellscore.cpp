/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "shellscore.h"

#include "_surface.h"
#include "cheats.h"
#include "data.h"
#include "dbgprint.h"
#include "gamemode.h"
#include "horde.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "keyboard.h"
#include "language/language.h"
#include "matchresult.h"
#include "menuprobe.h"
#include "cmdstats.h"
#include "playstats.h"
#include "mpscore.h"
#include "profile.h"
#include "roadtraffic.h"
#include "savehighlights.h"
#include "scenario.h"
#include "session.h"
#include "achievements.h"
#include "aipersonality.h"
#include "ailearnctl.h"	// learn-2431
#include "aiprofilectl.h"	// profile-2440
#include "wdtchallengectl.h"
#include "computerlevel.h"
#include "shellachieve.h"
#include "shelldraw.h"
#include "shellholo.h"
#include "shellscreen.h"
#include "simcrowd.h"
#include "video.h"
#include "techno.h"
#include "techtype.h"
#include "timer.h"
#include "stimer.h"
#include "surface.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <unordered_set>
#include <vector>


namespace {

unsigned const FACTION_GDI = SHELL_AMBER;
unsigned const FACTION_NOD = SHELL_RED;

int const SAMPLE_FRAMES = 15;			// How often the forces on the field are counted.
int const GRAPH_SECONDS = 20;			// How often a point is added to the army value graph.
int const MOMENTS_MAX = 13;
int const LEAD_MARGIN_PERCENT = 10;		// How far ahead a contender must get to take the lead from the holder,
int const LEAD_MARGIN_MIN = 100;		// and by at least this much army value, so near ties never flip it.
int const KEY_HOSTILE = -2;				// In the campaign, every house not on the player's side counts as one contender.
int const APM_POINTS_MAX = 90;			// The actions per minute graph averages longer matches down to this many points.
int const ADAPT_MOMENTS = 2;			// learn-2431: the first adaptations of a "new" computer named as moments, at most this many each.


using SaveHighlights::Moment;

struct MomentType
{
	int Seconds;
	int House;			// Index into Houses, or -1 for the battle as a whole.
	std::string Text;
	Moment Event;
};


// What is known about one house over the match.
struct TrackType
{
	std::unordered_set<int> Initial;	// What it started with, which it did not build.
	std::unordered_set<int> Units;		// Every unit, infantryman and aircraft it has had.
	std::unordered_set<int> Structures;	// Every building it has had.
	std::vector<int> Army;				// Army value at each graph point.
	bool Defeated = false;
	long DefeatedFrame = -1;
	bool LostAny = false;
	bool LostStructure = false;
	int Adapted = 0;					// learn-2431: its adaptations named so far.
};


struct MatchType
{
	bool Started = false;
	long LastFrame = -1;
	int NextGraph = 0;
	std::vector<int> Times;				// Seconds into the match of each graph point.
	std::vector<TrackType> Houses;
	std::vector<int> Teams;				// Each house's team, named by its first house; empty when the alliances make none.
	std::vector<MomentType> Moments;
	int Leader = -1;
	int HillHolder = -1;
	bool HillTaken = false;
	bool HillWon = false;
	bool CivicEmergencyNoted = false;
	bool CivicLockdownNoted = false;
	bool RiotNoted = false;
	bool StationLostNoted = false;
	bool EvacNoted = false;
};

MatchType Match;


bool Takes_Part(HouseClass const * house)
{
	return(house != nullptr && !house->Class->IsMultiplayPassive && !house->IsObserver && !Horde::Is_Horde(house));
}


int Match_Seconds(void)
{
	return(Scen != nullptr ? (int)(Scen->ElapsedTimer.Value() / TIMER_SECOND) : 0);
}


bool Is_Friendly(HouseClass const * house)
{
	if (PlayerPtr == nullptr || house == nullptr) return(false);
	return(house == PlayerPtr || (PlayerPtr->Is_Ally(house) && house->Is_Ally(PlayerPtr)));
}


std::string Side_Name(HouseClass const * house)
{
	char const * name = house->Class->Full_Name();
	if (name == nullptr || name[0] == '\0') {
		name = house->Class->Name();
	}
	return(Shell_From_Ansi(name));
}


/// <summary>
/// Names a house for the score screens. Only a multiplayer seat carries a player name: in the
/// campaign and the tour a house keeps the default "Computer", so there a human is named by the
/// local profile or the side it leads and a computer house by its side.
/// </summary>
std::string House_Name(HouseClass const * house)
{
	char const * given = house->IniName.c_str();
	char const * computer = Fetch_String(TXT_COMPUTER);
	if (given != nullptr && given[0] != '\0' && stricmp(given, computer) != 0) {
		return(Shell_From_Ansi(given));
	}

	bool const story = Session.Type == GAME_NORMAL || Session.IsWDT;
	if (house == PlayerPtr || house->Is_Human_Player()) {
		if (!story && house == PlayerPtr && !Profiles.Name().empty()) {
			return(Shell_From_Ansi(Profiles.Name().c_str()));
		}
		return(Side_Name(house));
	}
	return(story ? Side_Name(house) : Shell_From_Ansi(computer));
}


// A computer seat's level and the style it played, Random resolved; empty for humans and the campaign.
std::string Computer_Tag(HouseClass const * house)
{
	if (house->IsHuman || Session.Type == GAME_NORMAL) return(std::string());
	return(Shell_Upper(Computer_Level_Name(Computer_Level(house->Difficulty))) + " " SHELL_DOT " " + Shell_Upper(AIPersonality::Of(house).Name));
}


// Units and buildings of this house that a hostile fighting house is credited with destroying;
// scripted and unattributed losses never count.
int Enemy_Kills(int victim, bool buildings_only)
{
	if (victim < 0 || victim >= 20 || victim >= Houses.Count()) return(0);
	HouseClass const * house = Houses[victim];
	if (house == nullptr) return(0);
	int total = 0;
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass const * other = Houses[index];
		if (other == nullptr || index == victim || !Takes_Part(other) || other->Is_Ally(house) || house->Is_Ally(other)) continue;
		total += other->BuildingsKilled[victim];
		if (!buildings_only) total += other->UnitsKilled[victim];
	}
	return(total);
}


long Score_Kills(int const (&table)[20])
{
	long total = 0;
	for (int count : table) total += count;
	return(total);
}


void Note(int seconds, int house, std::string const & text, Moment event = Moment::NO_MOMENT)
{
	if ((int)Match.Moments.size() < MOMENTS_MAX) {
		Match.Moments.push_back({seconds, house, text, event});
	}
}


/// <summary>
/// Counts the forces on the field: what each house has had (for what it built) and what its
/// army is worth now.
/// </summary>
void Count_Forces(bool initial, std::vector<int> * army)
{
	if (army != nullptr) {
		army->assign(Houses.Count(), 0);
	}
	for (int index = 0; index < Technos.Count(); index++) {
		TechnoClass const * techno = Technos[index];
		if (techno == nullptr || !techno->IsActive || techno->House == nullptr || techno->TClass == nullptr || techno->TClass->IsInsignificant) continue;
		int owner = (int)techno->House->HeapID;
		if (owner < 0 || owner >= (int)Match.Houses.size()) continue;
		TrackType & track = Match.Houses[owner];
		bool building = (RTTIType)techno->RTTI == RTTI_BUILDING;
		if (initial) {
			track.Initial.insert(techno->ID);
		} else if (track.Initial.count(techno->ID) == 0) {
			(building ? track.Structures : track.Units).insert(techno->ID);
		}
		if (army != nullptr && !building && techno->Strength > 0) {
			(*army)[owner] += techno->TClass->Cost;
		}
	}
}


/// <summary>
/// Adds a point to the army value graph and, unless the point closes the match, notes a change
/// of army value leader. The contenders are the houses, or in the campaign the player's side
/// against every other fighting house; a lead is only taken from a holder that still has an
/// army, by a clear margin, so a lone army or a near tie never counts.
/// </summary>
void Graph_Point(int seconds, bool note = true)
{
	struct ContenderType
	{
		int Key = 0;
		int Army = 0;
		int House = -1;			// The contender's strongest house.
		int HouseArmy = -1;
		int Houses = 0;
	};

	std::vector<int> army;
	Count_Forces(false, &army);
	Match.Times.push_back(seconds);

	bool const sides = Session.Type == GAME_NORMAL && PlayerPtr != nullptr;
	std::vector<ContenderType> field;
	for (int index = 0; index < (int)Match.Houses.size(); index++) {
		Match.Houses[index].Army.push_back(army[index]);
		if (!Takes_Part(Houses[index])) continue;
		int key = !sides ? index : (Is_Friendly(Houses[index]) ? (int)PlayerPtr->HeapID : KEY_HOSTILE);
		ContenderType * entry = nullptr;
		for (ContenderType & each : field) {
			if (each.Key == key) entry = &each;
		}
		if (entry == nullptr) {
			field.push_back(ContenderType());
			entry = &field.back();
			entry->Key = key;
		}
		entry->Army += army[index];
		entry->Houses++;
		if (army[index] > entry->HouseArmy) {
			entry->House = index;
			entry->HouseArmy = army[index];
		}
	}

	ContenderType const * best = nullptr;
	ContenderType const * holder = nullptr;
	int armed = 0;
	for (ContenderType const & each : field) {
		if (each.Army <= 0) continue;
		armed++;
		if (best == nullptr || each.Army > best->Army) best = &each;
		if (each.Key == Match.Leader) holder = &each;
	}
	if (best == nullptr) {
		return;
	}
	if (armed < 2 || Match.Leader == -1) {
		Match.Leader = best->Key;
		return;
	}
	// A holder whose army is gone has lost the lead to whoever is ahead of the rest.
	bool const taken = holder == nullptr || (best->Key != holder->Key && best->Army >= holder->Army + std::max(holder->Army * LEAD_MARGIN_PERCENT / 100, LEAD_MARGIN_MIN));
	if (taken) {
		Match.Leader = best->Key;
		if (note && seconds > 0) {
			bool const crowd = best->Key == KEY_HOSTILE && best->Houses > 1;
			int const who = best->Key == KEY_HOSTILE ? best->House : best->Key;
			std::string name = crowd ? std::string("Hostile forces") : House_Name(Houses[who]);
			Note(seconds, who, name + (crowd ? " take" : " takes") + " the lead in army value", Moment::ARMY_LEAD);
		}
	}
}


/// <summary>
/// Reads the teams the houses' alliances make, each named by its first house. Empty when nobody is
/// allied, or when the alliances do not divide the houses.
/// </summary>
std::vector<int> Read_Teams(void)
{
	auto const allied = [](int a, int b) {return(Houses[a]->Is_Ally(Houses[b]) && Houses[b]->Is_Ally(Houses[a]));};
	std::vector<int> teams(Houses.Count(), -1);
	bool any = false;
	for (int index = 0; index < Houses.Count(); index++) {
		if (!Takes_Part(Houses[index])) continue;
		teams[index] = index;
		for (int other = 0; other < index; other++) {
			if (teams[other] != -1 && allied(index, other)) {
				teams[index] = teams[other];
				any = true;
				break;
			}
		}
		for (int other = 0; other < index; other++) {
			if (teams[other] != -1 && allied(index, other) != (teams[index] == teams[other])) return(std::vector<int>());
		}
	}
	return(any ? teams : std::vector<int>());
}


void Start_Match_Record(void)
{
	Match = MatchType();
	Match.Started = true;
	Match.Houses.resize(Houses.Count());
	Match.Teams = Read_Teams();
	Count_Forces(true, nullptr);
}

}


void Shell_Score_Match_Loaded(void)
{
	// Loading a later save can leave both the frame order and the number of houses unchanged.
	Start_Match_Record();
	// Events that predate the save have no known timestamp.
	for (int index = 0; index < Houses.Count(); index++) {
		if (!Takes_Part(Houses[index])) continue;
		Match.Houses[index].LostAny = Enemy_Kills(index, false) > 0;
		Match.Houses[index].LostStructure = Enemy_Kills(index, true) > 0;
	}
	Match.HillTaken = GameModes::Is_Hill_Active() && GameModes::Hill_Holder() >= 0;
	if (RoadTraffic::Is_Active()) {
		RoadTrafficMath::CivicAlertLevel const alert = RoadTraffic::Civic_Alert_Level();
		Match.CivicEmergencyNoted = alert >= RoadTrafficMath::ALERT_EMERGENCY;
		Match.CivicLockdownNoted = alert >= RoadTrafficMath::ALERT_LOCKDOWN;
		Match.RiotNoted = RoadTraffic::Riot_Dispatches() > 0u;
		Match.StationLostNoted = RoadTraffic::Stations_Destroyed() > 0u;
		Match.EvacNoted = RoadTraffic::Patients_Delivered() > 0u;
	}
}


void Shell_Score_Sample(void)
{
	if (Scen == nullptr) {
		return;
	}

	if (!Match.Started || Frame < Match.LastFrame || (int)Match.Houses.size() != Houses.Count()) {
		Start_Match_Record();
	}
	if (Frame == Match.LastFrame) {
		return;
	}
	Match.LastFrame = Frame;

	int seconds = Match_Seconds();
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass const * house = Houses[index];
		if (!Takes_Part(house)) continue;
		TrackType & track = Match.Houses[index];
		if (!track.LostAny && Enemy_Kills(index, false) > 0) {
			bool first = true;
			for (TrackType const & other : Match.Houses) {
				if (other.LostAny) first = false;
			}
			track.LostAny = true;
			if (first) {
				Note(seconds, index, "First contact " SHELL_EN_DASH " " + House_Name(house) + " takes losses", Moment::FIRST_CONTACT);
			}
		}
		if (!track.LostStructure && Enemy_Kills(index, true) > 0) {
			track.LostStructure = true;
			Note(seconds, index, House_Name(house) + " loses its first structure", Moment::STRUCTURE_LOST);
		}
		if (!track.Defeated && house->IsDefeated) {
			track.Defeated = true;
			track.DefeatedFrame = Frame;
			Note(seconds, index, House_Name(house) + " is defeated");
		}
		// learn-2431: what a "new" computer adapted to within the match (stage 6, ailearnctl.h).
		// Only while room stays for a defeat line of every house still standing and for the notes at the end (Note is first come).
		if (Frame % SAMPLE_FRAMES == 0 && track.Adapted < ADAPT_MOMENTS) {
			int const adapts = std::min(ADAPT_MOMENTS, AILearnControl::Adapt_Count(house));
			int standing = 0;
			for (int other = 0; other < Houses.Count() && other < (int)Match.Houses.size(); other++) {
				standing += Takes_Part(Houses[other]) && !Match.Houses[other].Defeated ? 1 : 0;
			}
			int const reserve = (AIProfileControl::Has_Active_Memory() ? 1 : 0) + (WDT_Challenge_In_Play() ? 1 : 0);
			for (; track.Adapted < adapts && (int)Match.Moments.size() + standing + reserve < MOMENTS_MAX; track.Adapted++) {
				char text[128];
				if (AILearnControl::Adapt_Text(house, track.Adapted, text, (int)sizeof(text))) {
					Note(seconds, index, House_Name(house) + " " SHELL_EN_DASH " " + Shell_From_Ansi(text));
				}
			}
		}
	}

	// The teams stay as they were before the first house fell, for the fall of a computer turns the others' alliances
	// around. The teams of a Versus horde are the lobby's; clearing its last level allies them all.
	if (Frame % SAMPLE_FRAMES == 0 && !Horde::Is_Versus()
		&& std::none_of(Match.Houses.begin(), Match.Houses.end(), [](TrackType const & track) {return(track.Defeated);})) {
		Match.Teams = Read_Teams();
	}

	if (GameModes::Is_Hill_Active()) {
		int holder = GameModes::Hill_Holder();
		if (holder >= 0 && holder < Houses.Count() && !Match.HillTaken && !GameModes::Hill_Decided() && Takes_Part(Houses[holder])) {
			Match.HillTaken = true;
			Note(seconds, holder, House_Name(Houses[holder]) + " takes the hill first", Moment::HILL_TAKEN);
		}
		Match.HillHolder = holder;
		if (GameModes::Hill_Decided() && !Match.HillWon && holder >= 0 && holder < Houses.Count()) {
			Match.HillWon = true;
			Note(seconds, holder, House_Name(Houses[holder]) + " is king of the hill");
		}
	}

	if (RoadTraffic::Is_Active() && Frame % SAMPLE_FRAMES == 0) {
		int standing = 0;
		for (int other = 0; other < Houses.Count() && other < (int)Match.Houses.size(); other++) {
			standing += Takes_Part(Houses[other]) && !Match.Houses[other].Defeated ? 1 : 0;
		}
		int const reserve = standing + (AIProfileControl::Has_Active_Memory() ? 1 : 0) + (WDT_Challenge_In_Play() ? 1 : 0);
		auto can_note_civic = [&]() { return (int)Match.Moments.size() + reserve < MOMENTS_MAX; };

		RoadTrafficMath::CivicAlertLevel const alert = RoadTraffic::Civic_Alert_Level();
		if (!Match.CivicEmergencyNoted && alert >= RoadTrafficMath::ALERT_EMERGENCY && can_note_civic()) {
			Match.CivicEmergencyNoted = true;
			Note(seconds, -1, "City enters emergency response", Moment::EMERGENCY);
		}
		if (!Match.CivicLockdownNoted && alert >= RoadTrafficMath::ALERT_LOCKDOWN && can_note_civic()) {
			Match.CivicLockdownNoted = true;
			Note(seconds, -1, "Citywide lockdown declared", Moment::LOCKDOWN);
		}
		if (!Match.RiotNoted && RoadTraffic::Riot_Dispatches() > 0u && can_note_civic()) {
			Match.RiotNoted = true;
			Note(seconds, -1, "Riot police mobilized against urban aggressors", Moment::RIOT);
		}
		if (!Match.StationLostNoted && RoadTraffic::Stations_Destroyed() > 0u && can_note_civic()) {
			Match.StationLostNoted = true;
			Note(seconds, -1, "Civic emergency station destroyed " SHELL_EN_DASH " mutual aid active", Moment::STATION_LOST);
		}
		if (!Match.EvacNoted && RoadTraffic::Patients_Delivered() > 0u && can_note_civic()) {
			Match.EvacNoted = true;
			Note(seconds, -1, "Ambulances complete first hospital evacuation", Moment::EVACUATION);
		}
	}

	if (seconds >= Match.NextGraph) {
		Graph_Point(seconds);
		Match.NextGraph = (seconds / GRAPH_SECONDS + 1) * GRAPH_SECONDS;
	} else if (Frame % SAMPLE_FRAMES == 0) {
		Count_Forces(false, nullptr);
	}
}


/// <summary>
/// Reports a house's army value at the watcher's latest graph point, without adding a point.
/// </summary>
/// <returns>Returns with the value, or -1 when the match is not being watched.</returns>
int Shell_Score_Army(int house)
{
	if (!Match.Started || house < 0 || house >= (int)Match.Houses.size() || Match.Houses[house].Army.empty()) {
		return(-1);
	}
	return(Match.Houses[house].Army.back());
}


/// <summary>
/// Reports whether two houses are on one team, as the score screen divides the houses.
/// </summary>
/// <param name="house">The one house, by its index into Houses.</param>
/// <param name="other">The other house.</param>
bool Shell_Score_Same_Team(int house, int other)
{
	int const teams = (int)Match.Teams.size();
	return(house >= 0 && house < teams && other >= 0 && other < teams && Match.Teams[house] != -1 && Match.Teams[house] == Match.Teams[other]);
}


bool SaveHighlights::Capture(Record & record)
{
	if (!ScenarioActive || Scen == nullptr || PlayerPtr == nullptr || PlayerPtr->IsObserver) return(false);
	if (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH) return(false);

	record = Record();
	record.Seconds = Match_Seconds();
	record.Kills = Score_Kills(PlayerPtr->UnitsKilled) + Score_Kills(PlayerPtr->BuildingsKilled);
	record.Losses = PlayerPtr->UnitsLost + PlayerPtr->BuildingsLost;
	if (Match.Started && Frame == Match.LastFrame && (int)Match.Houses.size() == Houses.Count()) {
		for (auto it = Match.Moments.rbegin(); it != Match.Moments.rend(); ++it) {
			if (it->Event == Moment::NO_MOMENT || it->Seconds > record.Seconds) continue;
			// First contact is a match-wide event, whether we inflicted the first loss or took it.
			if (it->Event != Moment::FIRST_CONTACT && it->House != -1 && it->House != (int)PlayerPtr->HeapID) continue;
			record.Event = it->Event;
			record.EventSeconds = it->Seconds;
			break;
		}
	}
	return(true);
}


bool Shell_Score_Record(ShellScoreRecordType & record)
{
	record = ShellScoreRecordType();
	if (!Match.Started || (int)Match.Houses.size() != Houses.Count()) {
		return(false);
	}

	int seconds = Match_Seconds();
	if (Match.Times.empty() || Match.Times.back() < seconds) {
		Graph_Point(seconds, false);
	}

	record.Times = Match.Times;
	for (int index = 0; index < (int)Match.Houses.size(); index++) {
		TrackType const & track = Match.Houses[index];
		record.Army.push_back(track.Army);
		record.Fighting.push_back(Takes_Part(Houses[index]));
		record.UnitsBuilt.push_back((int)track.Units.size());
		record.StructuresBuilt.push_back((int)track.Structures.size());
	}
	for (MomentType const & moment : Match.Moments) {
		record.Moments.push_back({moment.Seconds, moment.House, moment.Text});
	}
	return(true);
}


namespace {

struct RowType
{
	char const * Label;
	std::vector<long> Values;
	bool Major;
	bool IsClock = false;		// Values are milliseconds, printed as M:SS.
};


// How the match ended for a side; none while its team fights on.
enum VerdictType {
	VERDICT_NONE,
	VERDICT_WON,
	VERDICT_LOST
};


struct ScoreSideType
{
	int House;
	int Team;					// The first house of its team, or -1 without teams.
	int Block;					// How many teams stand before its own in the list.
	std::string Name;
	std::string Detail;
	std::string Tag;			// A computer's level and style; empty for a human.
	std::string Faction;
	unsigned Color;
	unsigned FactionColor;
	VerdictType Verdict;		// Its team's.
	bool Standing;				// Undefeated itself.
	bool IsLocal;
	long Kills;
	long Losses;
	long Score;
	long DefeatedFrame;
};


std::string Number(long value)
{
	char digits[32];
	snprintf(digits, sizeof(digits), "%ld", value < 0 ? -value : value);
	std::string text = digits;
	for (int at = (int)text.size() - 3; at > 0; at -= 3) {
		text.insert((size_t)at, ",");
	}
	return(value < 0 ? "-" + text : text);
}


char const * Verdict_Word(VerdictType verdict)
{
	return(verdict == VERDICT_WON ? "WINNER" : (verdict == VERDICT_LOST ? "DEFEATED" : ""));
}


// Two parts of a line with a dot between them, or the first alone.
std::string With_Dot(std::string const & text, std::string const & more)
{
	return(more.empty() ? text : text + " " SHELL_DOT " " + more);
}


// The mode the match was played in, by the name the lobbies give it.
std::string Mode_Name(void)
{
	return(Session.IsWDT ? std::string("WORLD DOMINATION TOUR") : Shell_Upper(Shell_From_Ansi(GameModes::Active().Name).c_str()));
}


std::string Row_Text(RowType const & row, long value)
{
	if (!row.IsClock) {
		return(Number(value));
	}
	char text[32];
	long seconds = std::max(value, 0L) / 1000;
	snprintf(text, sizeof(text), "%ld:%02ld", seconds / 60, seconds % 60);
	return(text);
}


float const TABS_Y = 240.0f;
float const BODY_TOP = TABS_Y + SHELL_TAB_H + 16.0f;
float const BODY_BOTTOM = 1900.0f;
float const COLUMN_GAP = 48.0f;			// Between the columns of two teams.
float const ROW_GAP = 24.0f;			// Between the rows of two teams.


class ScoreScreenClass : public ShellScreenClass
{
	public:
		ScoreScreenClass(bool won, bool fighting);

		// Bench only (Menuprobe ScoreShot): writes both pages, fully grown, as BMPs into the folder.
		void Shoot(char const * folder);

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual HoloRectType Navigation_Region(void) const override
		{
			return {SHELL_MARGIN, BODY_TOP, SHELL_CONTENT_W, BODY_BOTTOM - BODY_TOP};
		}
		virtual int Click(int id, int, int) override;
		virtual int Key(int code, int) override;
		virtual bool Tick(DWORD now) override;
		virtual int Abandoned(void) override {return(0);}
		virtual bool Header_Nod(void) const override {return(!Sides.empty() && Sides[Lead_Side()].Faction == "NOD");}
		// On the holotable the card wears the scheme of the side its header names.
		virtual ShellThemeMode Holo_Page_Theme(void) const override {return(Header_Nod() ? SHELL_THEME_NOD : SHELL_THEME_GDI);}
		virtual bool Holo_Page_Nod(void) const override {return(Header_Nod());}
		virtual void Holo_Frame(double dt) override
		{
			if (!Holo_Page()) return;
			HoloShellClass & holo = HoloShellClass::Get();
			holo.Set_Pointer(MouseX, MouseY);
			holo.Fill_Studio_Backdrop(dt, HOLO_VIEW_EARTH, Holo_Page_Theme(), 0.48f);
			holo.Add_Page();
			PageMarquees.Pass();
		}
		// Test only (HoloShotSet=s3001w/s3001l): stills of both pages once they have grown in, then the card closes.
		virtual int Poll(void) override;

	private:
		void Select_Page(bool statistics, int step = 0);
		int Lead_Side(void) const;
		void Render_Header(ShellCanvasClass & canvas);
		void Render_Duel(ShellCanvasClass & canvas, float x, float y, float w, float h, float grow);
		void Render_Table(ShellCanvasClass & canvas, float x, float y, float w, float h, float grow);
		void Render_Leaderboard(ShellCanvasClass & canvas, float x, float y, float w, float h, float grow);
		float Render_Graph_Head(ShellCanvasClass & canvas, float x, float y, float w, char const * code, char const * title, unsigned bar);
		void Render_Graph(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Moments(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Apm(ShellCanvasClass & canvas, float x, float y, float w, float h);

		bool Won;
		bool Fighting;					// The local player is beaten and leaves while others fight on.
		bool Watching;					// A spectator's screen: it names the winners and gives no verdict.
		bool SoleSurvivor;				// Sole Survivor match: show survivor leaderboard and victor cleanly.
		MatchResultType Result;
		int Seconds;
		std::string Mode;
		std::string Map;
		std::string Rules;
		std::vector<ScoreSideType> Sides;
		std::vector<RowType> Rows;
		std::vector<RowType> StatRows;				// The statistics page: actions per minute and the match's tallies.
		std::vector<std::vector<int>> ApmCurves;	// Per side, commands per minute through the match.
		std::vector<RowType> const * Shown;			// The rows the table on the page being drawn shows.
		bool Statistics;							// The statistics page is up rather than the summary.
		DWORD Opened;
		DWORD Seen = 0;								// The clock of the last Tick (test-only Poll reads it, no clock read of its own).
};


ScoreScreenClass::ScoreScreenClass(bool won, bool fighting) :
	Won(won),
	Fighting(fighting),
	Watching(false),
	SoleSurvivor(Session.Type != GAME_NORMAL && GameModes::Active().SoleSurvivor),
	Result(),
	Seconds(Match_Seconds()),
	Mode(Mode_Name()),
	Map(),
	Rules(),
	Sides(),
	Rows(),
	StatRows(),
	ApmCurves(),
	Shown(&Rows),
	Statistics(false),
	Opened(GetTickCount())
{
	Match_Result(Result);
	Watching = Result.Observer;
	if (Fighting) {
		Result.Winners.clear();
		Result.Headline.clear();
	}

	Map = Scen != nullptr && Scen->Description[0] != '\0' ? Shell_Upper(Shell_From_Ansi(Scen->Description).c_str()) : std::string("UNKNOWN");

	char credits[32];
	if (Session.Options.Credits >= 1000) {
		snprintf(credits, sizeof(credits), "%dK CR", Session.Options.Credits / 1000);
	} else {
		snprintf(credits, sizeof(credits), "%d CR", Session.Options.Credits);
	}
	Rules = credits;
	Rules += Session.Options.Bases ? " " SHELL_DOT " BASES" : " " SHELL_DOT " NO BASES";
	if (Session.Options.ShortGame) Rules += " " SHELL_DOT " SHORT";
	if (Session.Options.Goodies) Rules += " " SHELL_DOT " CRATES";

	// A last point for the graph, so it runs to the very end of the match.
	if (Match.Started && (int)Match.Houses.size() == Houses.Count() && (Match.Times.empty() || Match.Times.back() < Seconds)) {
		Graph_Point(Seconds, false);
	}

	// The local player first, then everyone else in the order they joined; the player's own team comes before the others,
	// which follow by their first members.
	std::vector<int> order;
	if (PlayerPtr != nullptr && Takes_Part(PlayerPtr)) order.push_back((int)PlayerPtr->HeapID);
	for (int index = 0; index < Houses.Count(); index++) {
		if (Takes_Part(Houses[index]) && Houses[index] != PlayerPtr) order.push_back(index);
	}
	auto const team_of = [](int house) {return(house < (int)Match.Teams.size() ? Match.Teams[house] : -1);};
	int const own = !order.empty() && Houses[order[0]] == PlayerPtr ? team_of(order[0]) : -1;
	std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
		int const first = team_of(a);
		int const second = team_of(b);
		return((first == own ? -1 : first) < (second == own ? -1 : second));
	});

	for (int index : order) {
		HouseClass const * house = Houses[index];
		ScoreSideType side;
		side.House = index;
		side.Team = team_of(index);
		side.Block = Sides.empty() ? 0 : Sides.back().Block + (side.Team != Sides.back().Team ? 1 : 0);
		side.Name = Shell_Upper(House_Name(house).c_str());
		side.Verdict = VERDICT_NONE;
		side.Standing = house == PlayerPtr ? Won : !house->IsDefeated;
		side.IsLocal = (house == PlayerPtr);
		side.Kills = 0;
		side.Losses = 0;
		side.Score = 0;
		side.DefeatedFrame = (index < (int)Match.Houses.size()) ? Match.Houses[index].DefeatedFrame : -1;
		side.Tag = Computer_Tag(house);
		// [Nod] in RULES.INI carries Side=GDI, so a skirmish or multiplayer Nod seat is known by ActLike or House, as in the HUD.
		bool nod = house->ActLike == HOUSE_BAD || (house->Class != nullptr && (house->Class->Side == SIDE_NOD || house->Class->House == HOUSE_BAD));
		side.Faction = nod ? "NOD" : "GDI";
		side.FactionColor = nod ? FACTION_NOD : FACTION_GDI;
		side.Color = (house->RemapColorRGB.Get_Red() << 16) | (house->RemapColorRGB.Get_Green() << 8) | house->RemapColorRGB.Get_Blue();
		Sides.push_back(side);
	}

	// A fallen player shares what the rest of the team got; the local player's row says what the screen says.
	for (ScoreSideType & side : Sides) {
		bool standing = side.Standing;
		for (ScoreSideType const & other : Sides) {
			if (side.Team != -1 && other.Team == side.Team && other.Standing) standing = true;
		}
		if (side.IsLocal) {
			side.Verdict = Won ? VERDICT_WON : VERDICT_LOST;
		} else if (!standing) {
			side.Verdict = VERDICT_LOST;
		} else if (!Fighting) {
			side.Verdict = VERDICT_WON;
		}
		side.Detail = side.Tag.empty() ? std::string(Verdict_Word(side.Verdict)) : With_Dot(side.Tag, Verdict_Word(side.Verdict));
	}

	// The score as the old screen tallied it: points earned, with a bonus for the winner
	// worth half what the others earned on average.
	auto score_of = [&](ScoreSideType const & side) -> long {
		HouseClass const * house = Houses[side.House];
		long score = std::max(house->PointTotal, 0);
		if (side.Standing && !Fighting) {
			long others = 0;
			int count = 0;
			for (ScoreSideType const & other : Sides) {
				if (other.House != side.House) {
					others += Houses[other.House]->PointTotal;
					count++;
				}
			}
			others = count > 0 ? others / count : 0;
			score += std::max(others, 200L) / 2;
		}
		return(score);
	};

	RowType score = {"SCORE", {}, true};
	RowType ubuilt = {"UNITS BUILT", {}, false};
	RowType ukilled = {"UNITS KILLED", {}, false};
	RowType ulost = {"UNITS LOST", {}, false};
	RowType sbuilt = {"BUILDINGS BUILT", {}, false};
	RowType skilled = {"BUILDINGS DESTROYED", {}, false};
	RowType slost = {"BUILDINGS LOST", {}, false};
	RowType harvested = {"CREDITS HARVESTED", {}, false};
	RowType spent = {"CREDITS SPENT", {}, false};
	for (ScoreSideType & side : Sides) {
		HouseClass const * house = Houses[side.House];
		bool tracked = side.House < (int)Match.Houses.size();
		long const side_score = score_of(side);
		long const unit_kills = Score_Kills(house->UnitsKilled);
		long const struct_kills = Score_Kills(house->BuildingsKilled);
		side.Score = side_score;
		side.Kills = unit_kills + struct_kills;
		side.Losses = (long)house->UnitsLost + (long)house->BuildingsLost;
		score.Values.push_back(side_score);
		ubuilt.Values.push_back(tracked ? (long)Match.Houses[side.House].Units.size() : 0);
		ukilled.Values.push_back(unit_kills);
		ulost.Values.push_back(house->UnitsLost);
		sbuilt.Values.push_back(tracked ? (long)Match.Houses[side.House].Structures.size() : 0);
		skilled.Values.push_back(struct_kills);
		slost.Values.push_back(house->BuildingsLost);
		harvested.Values.push_back((long)house->HarvestedCredits);
		spent.Values.push_back((long)house->CreditsSpent);
	}
	Rows = {score, ubuilt, ukilled, ulost, sbuilt, skilled, slost, harvested, spent};
	if (GameModes::Is_Hill_Active()) {
		RowType hill = {"HILL TIME", {}, false};
		hill.IsClock = true;
		for (ScoreSideType const & side : Sides) {
			hill.Values.push_back(GameModes::Hill_Hold_Ms(Houses[side.House]));
		}
		Rows.insert(Rows.begin() + 1, hill);
	}
	RowType reached = {"LEVEL REACHED", {}, false};
	RowType hordekills = {"HORDE KILLS", {}, false};
	for (ScoreSideType const & side : Sides) {
		int level = 0;
		int killed = 0;
		if (!Horde::Player_Record(Houses[side.House], level, killed)) break;
		reached.Values.push_back(level);
		hordekills.Values.push_back(killed);
	}
	if (!Sides.empty() && reached.Values.size() == Sides.size()) {
		Rows.insert(Rows.begin() + 1, hordekills);
		Rows.insert(Rows.begin() + 1, reached);
	}

	// The statistics page: the measures online players compare, then the tallies the game keeps.
	RowType apm = {"APM", {}, true};
	RowType peak = {"PEAK APM", {}, false};
	RowType commands = {"COMMANDS", {}, false};
	RowType army = {"PEAK ARMY VALUE", {}, false};
	for (ScoreSideType const & side : Sides) {
		HouseClass const * house = Houses[side.House];
		std::vector<int> curve = Play_Stats_Apm_Curve(house, APM_POINTS_MAX);
		apm.Values.push_back(CommandStats::Average_APM(house));
		peak.Values.push_back(curve.empty() ? 0 : *std::max_element(curve.begin(), curve.end()));
		commands.Values.push_back((long)CommandStats::Total(house));
		long most = 0;
		if (side.House < (int)Match.Houses.size()) {
			for (int value : Match.Houses[side.House].Army) most = std::max(most, (long)value);
		}
		army.Values.push_back(most);
		ApmCurves.push_back(curve);
	}
	StatRows = {apm, peak, commands, ubuilt, ukilled, ulost, sbuilt, skilled, slost, harvested, spent, army};
	if (SimCrowd::Total_Casualties() > 0) {
		RowType civcas = {"CIVILIANS KILLED", {}, false};
		for (ScoreSideType const & side : Sides) {
			civcas.Values.push_back(static_cast<long>(SimCrowd::House_Stats(side.House).Killed));
		}
		StatRows.push_back(civcas);
	}

	if (Match.Started) {
		std::string const & prof_note = AIProfileControl::Last_Score_Note();
		if (!prof_note.empty()) {
			Note(Seconds, PlayerPtr != nullptr ? (int)PlayerPtr->HeapID : -1, Shell_From_Ansi(prof_note.c_str()));
		}
		std::string challenge_head;
		std::string challenge_rest;
		if (WDT_Challenge_Score_Note(challenge_head, challenge_rest)) {
			Note(Seconds, PlayerPtr != nullptr ? (int)PlayerPtr->HeapID : -1, challenge_head + " " SHELL_EN_DASH " " + challenge_rest);
		}
	}

	// The score card takes the menu's new look (queue/w2/wave-3000.md, shellstyle-3001): the holotable is built again
	// here, after the menu let it go, and let go when the card closes (Shell_Score_Screen).
	Use_Holotable();
}


// Test only (HoloShotSet=s3001w/s3001l): the summary once it has grown in with its pass time, the statistics page,
// and the way on under the mouse; then the card closes.
int ScoreScreenClass::Poll(void)
{
	if (Holo_Shot_Score() == 0 || Seen - Opened < 1600 || Seen - Opened > 0x80000000u) return(-1);
	std::string const name = std::string("s3001_score_") + (Header_Nod() ? "nod_" : "gdi_") + (Won ? "won" : "lost")
		+ (Sides.size() == 2 ? "_duel" : "_table");
	Holo_Shot_Page_Still(*this, Holo_Page(), name.c_str());
	if (Holo_Page()) {
		double const steady = Holo_Shot_Passes(30);
		double const drawn = Holo_Shot_Passes(20, true);
		DebugString("HoloShot: %s pass %.2f ms steady, %.2f ms with the page drawn again (holotable page)\n", name.c_str(), steady, drawn);
	}
	Statistics = true;
	Dirty = true;
	if (Holo_Page()) {
		Holo_Shot_Passes(20, true);
	} else {
		Redraw();
	}
	Holo_Shot_Page_Still(*this, Holo_Page(), (name + "_stats").c_str());
	Statistics = false;
	Shot_Hover(1, 0);
	if (Holo_Page()) {
		Holo_Shot_Passes(20, true);
	} else {
		Redraw();
	}
	Holo_Shot_Page_Still(*this, Holo_Page(), (name + "_hover").c_str());
	DebugString("HoloShot: s3001: score card continues\n");
	return(0);
}


void ScoreScreenClass::Shoot(char const * folder)
{
	Opened -= 5000;
	for (int page = 0; page < 2; page++) {
		Statistics = page == 1;
		char path[MAX_PATH];
		snprintf(path, sizeof(path), "%s/%s", folder, Statistics ? "SCORE_STATS.BMP" : "SCORE_SUMMARY.BMP");
		Snapshot(path, 1920, 1080);
	}
	Statistics = false;
}


void ScoreScreenClass::Select_Page(bool statistics, int step)
{
	if (Statistics == statistics) return;
	Transition_Tab(0, step != 0 ? step : (statistics ? 1 : -1));
	Statistics = statistics;
}


int ScoreScreenClass::Click(int id, int arg, int)
{
	if (id == 1) {
		return(0);
	}
	if (id == 2) Select_Page(arg == 1);
	return(-1);
}


// The side the header takes its faction and colour from: the local player's, or for a spectator the first winner's.
int ScoreScreenClass::Lead_Side(void) const
{
	if (Watching && !Result.Winners.empty()) {
		for (int index = 0; index < (int)Sides.size(); index++) {
			if (Sides[index].House == Result.Winners[0]) return(index);
		}
	}
	return(0);
}


int ScoreScreenClass::Key(int code, int key)
{
	switch (code) {
		case VK_RETURN:
		case VK_ESCAPE:
		case VK_SPACE:
			return(0);
		case VK_TAB:
			Select_Page(!Statistics, (key & WWKEY_SHIFT_BIT) ? -1 : 1);
			return(-1);
		case 'S':
			Select_Page(!Statistics);
			return(-1);
		case VK_LEFT:
		case VK_RIGHT:
			Select_Page(code == VK_RIGHT);
			return(-1);
	}
	return(-1);
}


// The bars and the graph grow in over the first second.
bool ScoreScreenClass::Tick(DWORD now)
{
	Seen = now;
	return(now - Opened < 1200);
}


void ScoreScreenClass::Render(ShellCanvasClass & canvas)
{
	float grow = std::clamp((GetTickCount() - Opened) / 1000.0f, 0.0f, 1.0f);
	grow = 1.0f - (1.0f - grow) * (1.0f - grow) * (1.0f - grow);

	Render_Header(canvas);
	for (int page = 0; page < 2; page++) {
		float const x = SHELL_MARGIN + page * 556.0f;
		bool const active = Statistics == (page == 1);
		ShellFocusInkType const mark = Shell_Open_Tab(canvas, x, TABS_Y, 544.0f, SHELL_TAB_H, active, Is_Hover(2, page));
		canvas.Text(x + 272.0f, TABS_Y + SHELL_TAB_H / 2.0f - 16.0f, page == 1 ? "STATISTICS" : "SUMMARY", SHELL_FONT_BODY_BOLD, 28.0f, mark.Ink, SHELL_ALIGN_CENTER);
		Hit(x, TABS_Y, 544.0f, SHELL_TAB_H, 2, page, SHELL_HIT_BUTTON);
	}
	Button(canvas, SHELL_MARGIN + SHELL_CONTENT_W - 560.0f, SHELL_FOOT_Y, 560.0f, SHELL_FOOT_H, "CONTINUE", 1, 0, true);

	HoloRectType const content = Navigation_Region();
	float const top = content.Y;
	float const height = content.H;
	Shown = Statistics ? &StatRows : &Rows;
	if (Sides.size() == 2) {
		Render_Duel(canvas, SHELL_MARGIN, top, 2080.0f, height, grow);
	} else {
		Render_Table(canvas, SHELL_MARGIN, top, 2080.0f, height, grow);
	}

	float rx = 2280.0f;
	float rw = SHELL_MARGIN + SHELL_CONTENT_W - rx;
	float const graphh = 620.0f;
	Render_Graph(canvas, rx, top, rw, graphh);
	if (Statistics) {
		Render_Apm(canvas, rx, top + graphh + 24.0f, rw, height - graphh - 24.0f);
		return;
	}
	// What the match earned the player takes the foot of the log's column.
	std::vector<std::string> const earned = Watching ? std::vector<std::string>() : Achievements_Match_Earned();
	float const earnedh = earned.empty() ? 0.0f : SHELL_EARNED_H + 24.0f;
	Render_Moments(canvas, rx, top + graphh + 24.0f, rw, height - graphh - 24.0f - earnedh);
	if (!earned.empty()) {
		float const ey = top + height - SHELL_EARNED_H;
		Motion_Panel(rx, ey, rw, SHELL_EARNED_H);
		Shell_Draw_Earned_Panel(canvas, rx, ey, rw, SHELL_EARNED_H, earned);
	}
}


void ScoreScreenClass::Render_Header(ShellCanvasClass & canvas)
{
	float x = SHELL_MARGIN;
	float y = 52.0f;
	float h = 176.0f;
	float bw = 1100.0f;

	// A spectator's block is the winner's colour with the winners named; a draw is the dark block.
	bool const lit = Watching ? !Result.Winners.empty() : Won;
	unsigned faction = Sides.empty() ? SHELL_WHITE : Sides[Lead_Side()].FactionColor;
	bool const holo = Holo_Drawing(canvas);
	unsigned block = lit ? faction : SHELL_RULE;
	unsigned ink = (lit && !holo) ? SHELL_BLACK : SHELL_WHITE;
	if (holo) {
		canvas.Fill(x, y, bw, h, 0x040708, 204);
		unsigned const bar = lit ? faction : SHELL_RULE2;
		canvas.Fill(x, y, bw, 3.0f, bar, 225);
		canvas.Fill(x, y, 10.0f, h, bar);
	} else {
		canvas.Fill(x, y, bw, h, block);
	}
	std::string code = Mode;
	if (Watching) {
		code += " " SHELL_DOT " OBSERVING";
	}
	if (Cheats::Match_Unrated()) {
		code += " " SHELL_DOT " UNRATED (CHEATS)";
	}
	float const codew = Fit_Line(canvas, x + 32.0f, y + 20.0f, bw - 164.0f, code.c_str(), SHELL_FONT_MONO, 24.0f, ink, SHELL_ALIGN_LEFT, 0.16f);

	// Who won stands at the names below. Only a winner without a name there, the horde, is told here; in Sole Survivor
	// the champion stands in the big type.
	std::string verdict = Shell_Upper(Shell_From_Ansi(Result.Headline.c_str()).c_str());
	bool const champion = SoleSurvivor && !Watching && !Won && !Result.Winners.empty();
	if (!Sides.empty() && !Watching && !Won && Result.Winners.empty()) {
		Fit_Line(canvas, x + bw - 32.0f, y + 20.0f, bw - 96.0f - codew, verdict.c_str(), SHELL_FONT_MONO, 24.0f, ink, SHELL_ALIGN_RIGHT, 0.16f);
	}

	if (Watching) {
		// The winners' names in the big type, shrunk to fit beside a chip of each house colour.
		float chips = Result.Winners.size() * 52.0f;
		float room = bw - 64.0f - chips;
		float size = 84.0f;
		while (size > 36.0f && canvas.Measure(verdict.c_str(), SHELL_FONT_DISPLAY, size, 0.12f) > room) {
			size -= 4.0f;
		}
		Fit_Line(canvas, x + 32.0f, y + h - 20.0f - size * 1.167f, room, verdict.c_str(), SHELL_FONT_DISPLAY, size, ink, SHELL_ALIGN_LEFT, 0.12f);
		float cx = x + bw - 32.0f - chips + 12.0f;
		for (int winner : Result.Winners) {
			for (ScoreSideType const & side : Sides) {
				if (side.House == winner) {
					// On a dark patch: the block has a side's colour too.
					Shell_Popup_Ground(canvas, cx, y + h - 20.0f - 56.0f, 36.0f, 36.0f);
					canvas.Fill(cx + 4.0f, y + h - 20.0f - 52.0f, 28.0f, 28.0f, side.Color);
				}
			}
			cx += 52.0f;
		}
	} else if (champion) {
		// Eliminated in Sole Survivor: show both the local outcome and the actual champion prominently.
		canvas.Text(x + 32.0f, y + h - 97.0f, "ELIMINATED", SHELL_FONT_DISPLAY, 66.0f, ink, SHELL_ALIGN_LEFT, 0.10f);
		float const left_used = canvas.Measure("ELIMINATED", SHELL_FONT_DISPLAY, 66.0f, 0.10f) + 64.0f;
		float const vroom = std::max(120.0f, bw - left_used - 72.0f);
		float const vw = Fit_Line(canvas, x + bw - 32.0f, y + h - 64.0f, vroom, verdict.c_str(), SHELL_FONT_DISPLAY, 38.0f, SHELL_AMBER, SHELL_ALIGN_RIGHT, 0.08f);
		for (ScoreSideType const & side : Sides) {
			if (side.House == Result.Winners[0]) {
				float const cx = x + bw - 32.0f - vw - 44.0f;
				canvas.Fill(cx, y + h - 24.0f - 38.0f, 28.0f, 28.0f, side.Color);
				break;
			}
		}
	} else {
		canvas.Text(x + 32.0f, y + h - 118.0f, Won ? "VICTORY" : "DEFEAT", SHELL_FONT_DISPLAY, 84.0f, ink, SHELL_ALIGN_LEFT, 0.12f);
	}

	struct { char const * Key; std::string Value; } meta[] = {
		{"MAP", Map},
		{"DURATION", Shell_Score_Clock(Seconds)},
		{"RULES", Rules},
	};
	float mx = x + bw + 12.0f;
	float mw = (SHELL_CONTENT_W - bw - 12.0f * 3.0f) / 3.0f;
	for (auto const & item : meta) {
		Panel(canvas, mx, y, mw, h);
		canvas.Text(mx + 28.0f, y + 20.0f, item.Key, SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.16f);
		Marquee(canvas, mx + 28.0f, y + h - 20.0f - 40.0f, mw - 56.0f, item.Value.c_str(), SHELL_FONT_DISPLAY, 34.0f, SHELL_WHITE, 0.04f);
		mx += mw + 12.0f;
	}
}


// Two sides, mirrored about the labels down the middle as in the approved board.
void ScoreScreenClass::Render_Duel(ShellCanvasClass & canvas, float x, float y, float w, float h, float grow)
{
	Panel(canvas, x, y, w, h);
	float mid = 360.0f;
	float col = (w - mid) / 2.0f;
	float lx = x + col;					// The edge of the left column.
	float rx = x + col + mid;			// The edge of the right column.
	ScoreSideType const & left = Sides[0];
	ScoreSideType const & right = Sides[1];

	// The commanders.
	float headh = 132.0f;
	float badge = canvas.Measure(left.Faction.c_str(), SHELL_FONT_MONO, 26.0f, 0.12f) + 44.0f;
	canvas.Fill(lx - 32.0f - badge, y, badge, headh, left.FactionColor);
	canvas.Text(lx - 32.0f - badge / 2.0f, y + headh / 2.0f - 16.0f, left.Faction.c_str(), SHELL_FONT_MONO, 26.0f, SHELL_BLACK, SHELL_ALIGN_CENTER, 0.12f);
	canvas.Fill(lx - 32.0f - badge - 36.0f, y + 40.0f, 12.0f, 12.0f, left.Color);
	Fit_Line(canvas, lx - 32.0f - badge - 60.0f, y + 26.0f, col - badge - 140.0f, left.Name.c_str(), SHELL_FONT_DISPLAY, 40.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT, 0.06f);
	canvas.Text(lx - 32.0f - badge - 60.0f, y + 82.0f, left.Detail.c_str(), SHELL_FONT_MONO, 22.0f, left.Verdict == VERDICT_WON ? SHELL_SOFT : SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.12f);

	badge = canvas.Measure(right.Faction.c_str(), SHELL_FONT_MONO, 26.0f, 0.12f) + 44.0f;
	canvas.Fill(rx + 32.0f, y, badge, headh, right.FactionColor);
	canvas.Text(rx + 32.0f + badge / 2.0f, y + headh / 2.0f - 16.0f, right.Faction.c_str(), SHELL_FONT_MONO, 26.0f, SHELL_BLACK, SHELL_ALIGN_CENTER, 0.12f);
	canvas.Fill(rx + 32.0f + badge + 24.0f, y + 40.0f, 12.0f, 12.0f, right.Color);
	Fit_Line(canvas, rx + 32.0f + badge + 60.0f, y + 26.0f, col - badge - 140.0f, right.Name.c_str(), SHELL_FONT_DISPLAY, 40.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.06f);
	canvas.Text(rx + 32.0f + badge + 60.0f, y + 82.0f, right.Detail.c_str(), SHELL_FONT_MONO, 22.0f, right.Verdict == VERDICT_WON ? SHELL_SOFT : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);

	// The tallies, the score row given more room than the rest.
	float units = 0.0f;
	for (RowType const & row : (*Shown)) units += row.Major ? 1.6f : 1.0f;
	float unit = (h - headh - 2.0f) / units;
	float ry = y + headh + 2.0f;
	float barw = 440.0f;
	for (size_t index = 0; index < (*Shown).size(); index++) {
		RowType const & row = (*Shown)[index];
		float rh = unit * (row.Major ? 1.6f : 1.0f);
		long most = std::max(std::max(row.Values[0], row.Values[1]), 1L);
		float size = row.Major ? 60.0f : 32.0f;
		ShellFontType font = row.Major ? SHELL_FONT_DISPLAY : SHELL_FONT_MONO;
		float cy = ry + rh / 2.0f;

		float lbar = barw * std::max(row.Values[0], 0L) / (float)most * grow;
		canvas.Fill(lx - 32.0f - barw, cy - 9.0f, barw, 18.0f, SHELL_BLACK);
		canvas.Fill(lx - 32.0f - lbar, cy - 9.0f, lbar, 18.0f, left.Color);
		Digits(canvas, lx - 32.0f - barw - 24.0f, cy - size * 0.62f, Row_Text(row, (long)(row.Values[0] * grow)).c_str(), font, size, SHELL_WHITE, SHELL_ALIGN_RIGHT);

		canvas.Text(x + col + mid / 2.0f, cy - 14.0f, row.Label, SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.1f);

		float rbar = barw * std::max(row.Values[1], 0L) / (float)most * grow;
		canvas.Fill(rx + 32.0f, cy - 9.0f, barw, 18.0f, SHELL_BLACK);
		canvas.Fill(rx + 32.0f, cy - 9.0f, rbar, 18.0f, right.Color);
		Digits(canvas, rx + 32.0f + barw + 24.0f, cy - size * 0.62f, Row_Text(row, (long)(row.Values[1] * grow)).c_str(), font, size, SHELL_WHITE, SHELL_ALIGN_LEFT);

		ry += rh;
		if (index + 1 < (*Shown).size()) {
			Shell_Row_Rule(canvas, x + 32.0f, ry - 2.0f, w - 64.0f);
		}
	}
}


// Three or more sides: a column each, in house colour, with the labels down the left.
// Above eight players, or in Sole Survivor, switch to a row-oriented leaderboard so 16 players stay crisp.
void ScoreScreenClass::Render_Table(ShellCanvasClass & canvas, float x, float y, float w, float h, float grow)
{
	if (Sides.size() > 8 || SoleSurvivor) {
		Render_Leaderboard(canvas, x, y, w, h, grow);
		return;
	}
	Panel(canvas, x, y, w, h);
	float label = 360.0f;
	int count = std::max((int)Sides.size(), 1);
	int const blocks = Sides.empty() ? 0 : Sides.back().Block;
	float col = (w - label - 32.0f - blocks * COLUMN_GAP) / count;
	float headh = 132.0f;

	// The side, up to four players a computer's level and style, and the result: on one line, or the result on its own
	// where a column is too narrow for that.
	std::vector<std::string> about;
	bool stacked = false;
	for (ScoreSideType const & side : Sides) {
		about.push_back(With_Dot(side.Faction, Sides.size() <= 4 ? side.Tag : std::string()));
		if (canvas.Measure(With_Dot(about.back(), Verdict_Word(side.Verdict)).c_str(), SHELL_FONT_MONO, 20.0f, 0.1f) > col - 56.0f) stacked = true;
	}

	for (int index = 0; index < (int)Sides.size(); index++) {
		ScoreSideType const & side = Sides[index];
		float cx = x + label + index * col + side.Block * COLUMN_GAP;
		unsigned const ink = side.Verdict == VERDICT_WON ? side.FactionColor : SHELL_MUTED;
		char const * const word = Verdict_Word(side.Verdict);
		canvas.Fill(cx + 12.0f, y + 24.0f, 10.0f, headh - 48.0f, side.Color);
		Fit_Line(canvas, cx + 40.0f, y + 22.0f, col - 56.0f, side.Name.c_str(), SHELL_FONT_DISPLAY, 28.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.04f);
		if (stacked) {
			Fit_Line(canvas, cx + 40.0f, y + 60.0f, col - 56.0f, about[index].c_str(), SHELL_FONT_MONO, 20.0f, ink, SHELL_ALIGN_LEFT, 0.1f);
			Fit_Line(canvas, cx + 40.0f, y + 88.0f, col - 56.0f, word, SHELL_FONT_MONO, 20.0f, ink, SHELL_ALIGN_LEFT, 0.1f);
		} else {
			Fit_Line(canvas, cx + 40.0f, y + 76.0f, col - 56.0f, With_Dot(about[index], word).c_str(), SHELL_FONT_MONO, 20.0f, ink, SHELL_ALIGN_LEFT, 0.1f);
		}
	}

	float units = 0.0f;
	for (RowType const & row : (*Shown)) units += row.Major ? 1.6f : 1.0f;
	float unit = (h - headh - 2.0f) / units;
	float ry = y + headh + 2.0f;
	for (size_t index = 0; index < (*Shown).size(); index++) {
		RowType const & row = (*Shown)[index];
		float rh = unit * (row.Major ? 1.6f : 1.0f);
		float size = row.Major ? 44.0f : 28.0f;
		ShellFontType font = row.Major ? SHELL_FONT_DISPLAY : SHELL_FONT_MONO;
		long most = 1;
		for (long value : row.Values) most = std::max(most, value);

		canvas.Text(x + 32.0f, ry + rh / 2.0f - 14.0f, row.Label, SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.1f);
		for (int side = 0; side < (int)Sides.size() && side < (int)row.Values.size(); side++) {
			float cx = x + label + side * col + Sides[side].Block * COLUMN_GAP;
			float ty = ry + rh / 2.0f - size * 0.62f;
			Digits(canvas, cx + 12.0f, ty, Row_Text(row, (long)(row.Values[side] * grow)).c_str(), font, size, SHELL_WHITE, SHELL_ALIGN_LEFT);
			float barw = col - 36.0f;
			float bar = barw * std::max(row.Values[side], 0L) / (float)most * grow;
			float by = ry + rh / 2.0f + size * 0.5f + 8.0f;
			canvas.Fill(cx + 12.0f, by, barw, 10.0f, SHELL_BLACK);
			canvas.Fill(cx + 12.0f, by, bar, 10.0f, Sides[side].Color);
		}
		ry += rh;
		if (index + 1 < (*Shown).size()) {
			Shell_Row_Rule(canvas, x + 32.0f, ry - 2.0f, w - 64.0f);
		}
	}
}


// Row-oriented leaderboard for up to 16 players (Sole Survivor and large matches).
void ScoreScreenClass::Render_Leaderboard(ShellCanvasClass & canvas, float x, float y, float w, float h, float grow)
{
	Panel(canvas, x, y, w, h);

	std::vector<int> ranked(Sides.size());
	for (size_t i = 0; i < Sides.size(); i++) ranked[i] = (int)i;
	std::stable_sort(ranked.begin(), ranked.end(), [&](int a, int b) {
		ScoreSideType const & sa = Sides[a];
		ScoreSideType const & sb = Sides[b];
		if (sa.Standing != sb.Standing) return(sa.Standing > sb.Standing);
		if (sa.DefeatedFrame != sb.DefeatedFrame) {
			// Higher frame means eliminated later (survived longer); -1 (undefeated) beats any finite frame.
			if (sa.DefeatedFrame < 0) return(true);
			if (sb.DefeatedFrame < 0) return(false);
			return(sa.DefeatedFrame > sb.DefeatedFrame);
		}
		if (sa.Kills != sb.Kills) return(sa.Kills > sb.Kills);
		return(sa.Score > sb.Score);
	});
	// Each player keeps the rank among all of them, and stands with the team.
	std::vector<int> rank(Sides.size());
	for (int pos = 0; pos < (int)ranked.size(); pos++) rank[ranked[pos]] = pos + 1;
	std::stable_sort(ranked.begin(), ranked.end(), [&](int a, int b) {return(Sides[a].Block < Sides[b].Block);});

	float const headh = 72.0f;
	int const rows = std::max((int)ranked.size(), 1);
	int const blocks = Sides.empty() ? 0 : Sides.back().Block;
	float const rowh = std::min(112.0f, (h - headh - 8.0f - blocks * ROW_GAP) / (float)rows);
	if (!Statistics) {
		// Summary leaderboard: Rank, Player/House, Status, Kills, Losses, Score
		float const col_rank = x + 32.0f;
		float const col_player = x + 150.0f;
		float const col_status = x + 980.0f;
		float const col_kills = x + 1320.0f;
		float const col_losses = x + 1520.0f;
		float const col_score = x + 1700.0f;
		float const bar_right = x + w - 32.0f;

		canvas.Text(col_rank, y + 24.0f, "RANK", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		canvas.Text(col_player, y + 24.0f, "PLAYER", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		canvas.Text(col_status, y + 24.0f, "STATUS", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		canvas.Text(col_kills, y + 24.0f, "KILLS", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
		canvas.Text(col_losses, y + 24.0f, "LOSSES", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
		canvas.Text(bar_right, y + 24.0f, "SCORE", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);

		float const text_sz = rowh >= 90.0f ? 28.0f : 24.0f;
		float const mono_sz = rowh >= 90.0f ? 24.0f : 20.0f;

		long most_score = 1;
		for (ScoreSideType const & s : Sides) most_score = std::max(most_score, s.Score);

		for (int pos = 0; pos < (int)ranked.size(); pos++) {
			int const si = ranked[pos];
			ScoreSideType const & side = Sides[si];
			float const ry = y + headh + 4.0f + pos * rowh + side.Block * ROW_GAP;
			float const cy = ry + rowh * 0.5f;
			bool const winner = side.Verdict == VERDICT_WON;

			if (winner) {
				canvas.Fill(x + 8.0f, ry + 2.0f, w - 16.0f, rowh - 4.0f, SHELL_PANEL2);
			} else if (side.IsLocal) {
				// On the holotable the row ground of the menu, see-through like the rest of the page.
				canvas.Fill(x + 8.0f, ry + 2.0f, w - 16.0f, rowh - 4.0f, Holo_Drawing(canvas) ? SHELL_BLACK : 0x161B22);
			}

			char rankbuf[12];
			snprintf(rankbuf, sizeof(rankbuf), "#%02d", rank[si]);
			canvas.Text(col_rank, cy - mono_sz * 0.55f, rankbuf, SHELL_FONT_MONO, mono_sz, winner ? SHELL_AMBER : SHELL_SOFT, SHELL_ALIGN_LEFT);

			// House colour swatch + faction pill + player name
			canvas.Fill(col_player, ry + 12.0f, 10.0f, rowh - 24.0f, side.Color);
			canvas.Fill(col_player + 22.0f, cy - 15.0f, 70.0f, 30.0f, side.FactionColor);
			canvas.Text(col_player + 57.0f, cy - 11.0f, side.Faction.c_str(), SHELL_FONT_MONO, 19.0f, SHELL_BLACK, SHELL_ALIGN_CENTER);

			std::string const display_name = side.Name + (side.IsLocal ? " [YOU]" : "");
			Fit_Line(canvas, col_player + 110.0f, cy - text_sz * 0.58f, col_status - (col_player + 130.0f), display_name.c_str(),
				SHELL_FONT_DISPLAY, text_sz, winner || side.IsLocal ? SHELL_WHITE : SHELL_SOFT, SHELL_ALIGN_LEFT, 0.04f);

			unsigned const status_col = winner ? side.FactionColor : SHELL_MUTED;
			canvas.Text(col_status, cy - mono_sz * 0.55f, Verdict_Word(side.Verdict), SHELL_FONT_MONO, mono_sz, status_col, SHELL_ALIGN_LEFT, 0.12f);

			Digits(canvas, col_kills, cy - mono_sz * 0.55f, Number((long)(side.Kills * grow)).c_str(), SHELL_FONT_MONO, mono_sz, SHELL_WHITE, SHELL_ALIGN_RIGHT);
			Digits(canvas, col_losses, cy - mono_sz * 0.55f, Number((long)(side.Losses * grow)).c_str(), SHELL_FONT_MONO, mono_sz, SHELL_SOFT, SHELL_ALIGN_RIGHT);

			float const bar_x = col_score - 120.0f;
			float const bar_w = std::max(80.0f, bar_right - bar_x - 130.0f);
			float const bar = bar_w * std::max(side.Score, 0L) / (float)most_score * grow;
			canvas.Fill(bar_x, cy - 5.0f, bar_w, 10.0f, SHELL_BLACK);
			canvas.Fill(bar_x, cy - 5.0f, bar, 10.0f, side.Color);
			Digits(canvas, bar_right, cy - mono_sz * 0.55f, Number((long)(side.Score * grow)).c_str(), SHELL_FONT_MONO, mono_sz, SHELL_WHITE, SHELL_ALIGN_RIGHT);

			if (pos + 1 < (int)ranked.size() && Sides[ranked[pos + 1]].Block == side.Block) {
				Shell_Row_Rule(canvas, x + 24.0f, ry + rowh - 2.0f, w - 48.0f);
			}
		}
	} else {
		// Statistics leaderboard: Rank, Player, APM, Peak APM, Commands, Kills, Losses, Score
		float const col_rank = x + 32.0f;
		float const col_player = x + 140.0f;
		float const col_apm = x + 980.0f;
		float const col_peak = x + 1160.0f;
		float const col_cmd = x + 1380.0f;
		float const col_kills = x + 1580.0f;
		float const col_losses = x + 1760.0f;
		float const col_score = x + w - 32.0f;

		canvas.Text(col_rank, y + 24.0f, "RANK", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		canvas.Text(col_player, y + 24.0f, "PLAYER", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		canvas.Text(col_apm, y + 24.0f, "APM", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
		canvas.Text(col_peak, y + 24.0f, "PEAK", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
		canvas.Text(col_cmd, y + 24.0f, "CMDS", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
		canvas.Text(col_kills, y + 24.0f, "KILLS", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
		canvas.Text(col_losses, y + 24.0f, "LOSSES", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
		canvas.Text(col_score, y + 24.0f, "SCORE", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);

		float const text_sz = rowh >= 90.0f ? 26.0f : 22.0f;
		float const mono_sz = rowh >= 90.0f ? 22.0f : 19.0f;

		for (int pos = 0; pos < (int)ranked.size(); pos++) {
			int const si = ranked[pos];
			ScoreSideType const & side = Sides[si];
			float const ry = y + headh + 4.0f + pos * rowh + side.Block * ROW_GAP;
			float const cy = ry + rowh * 0.5f;
			bool const winner = side.Verdict == VERDICT_WON;

			if (winner) {
				canvas.Fill(x + 8.0f, ry + 2.0f, w - 16.0f, rowh - 4.0f, SHELL_PANEL2);
			}
			char rankbuf[12];
			snprintf(rankbuf, sizeof(rankbuf), "#%02d", rank[si]);
			canvas.Text(col_rank, cy - mono_sz * 0.55f, rankbuf, SHELL_FONT_MONO, mono_sz, winner ? SHELL_AMBER : SHELL_SOFT, SHELL_ALIGN_LEFT);

			canvas.Fill(col_player, ry + 12.0f, 10.0f, rowh - 24.0f, side.Color);
			std::string const display_name = side.Name + (side.IsLocal ? " [YOU]" : "");
			Fit_Line(canvas, col_player + 24.0f, cy - text_sz * 0.58f, col_apm - col_player - 130.0f, display_name.c_str(),
				SHELL_FONT_DISPLAY, text_sz, winner || side.IsLocal ? SHELL_WHITE : SHELL_SOFT, SHELL_ALIGN_LEFT, 0.04f);

			long const apm_v = (StatRows.size() > 0 && si < (int)StatRows[0].Values.size()) ? StatRows[0].Values[si] : 0;
			long const peak_v = (StatRows.size() > 1 && si < (int)StatRows[1].Values.size()) ? StatRows[1].Values[si] : 0;
			long const cmd_v = (StatRows.size() > 2 && si < (int)StatRows[2].Values.size()) ? StatRows[2].Values[si] : 0;

			Digits(canvas, col_apm, cy - mono_sz * 0.55f, Number((long)(apm_v * grow)).c_str(), SHELL_FONT_MONO, mono_sz, SHELL_WHITE, SHELL_ALIGN_RIGHT);
			Digits(canvas, col_peak, cy - mono_sz * 0.55f, Number((long)(peak_v * grow)).c_str(), SHELL_FONT_MONO, mono_sz, SHELL_SOFT, SHELL_ALIGN_RIGHT);
			Digits(canvas, col_cmd, cy - mono_sz * 0.55f, Number((long)(cmd_v * grow)).c_str(), SHELL_FONT_MONO, mono_sz, SHELL_SOFT, SHELL_ALIGN_RIGHT);
			Digits(canvas, col_kills, cy - mono_sz * 0.55f, Number((long)(side.Kills * grow)).c_str(), SHELL_FONT_MONO, mono_sz, SHELL_WHITE, SHELL_ALIGN_RIGHT);
			Digits(canvas, col_losses, cy - mono_sz * 0.55f, Number((long)(side.Losses * grow)).c_str(), SHELL_FONT_MONO, mono_sz, SHELL_SOFT, SHELL_ALIGN_RIGHT);
			Digits(canvas, col_score, cy - mono_sz * 0.55f, Number((long)(side.Score * grow)).c_str(), SHELL_FONT_MONO, mono_sz, SHELL_WHITE, SHELL_ALIGN_RIGHT);

			if (pos + 1 < (int)ranked.size() && Sides[ranked[pos + 1]].Block == side.Block) {
				Shell_Row_Rule(canvas, x + 24.0f, ry + rowh - 2.0f, w - 48.0f);
			}
		}
	}
}


/// <summary>
/// Draws the head of a graph: its heading and the key, each side's name beside its colour. Up to four
/// sides stand at the right of the heading, more in two rows under it.
/// </summary>
/// <returns>Returns with the top of the plot.</returns>
float ScoreScreenClass::Render_Graph_Head(ShellCanvasClass & canvas, float x, float y, float w, char const * code, char const * title, unsigned bar)
{
	Panel_Head(canvas, x, y, w, code, title, bar);

	int const count = (int)Sides.size();
	if (count > 4) {
		int const per_row = (count + 1) / 2;
		float const size = per_row > 4 ? 17.0f : 22.0f;
		float const pad_x = 28.0f;
		float const cell_w = (w - pad_x * 2.0f) / (float)per_row;
		for (int index = 0; index < count; index++) {
			float const lx = x + pad_x + (index % per_row) * cell_w;
			float const ly = y + 78.0f + (index / per_row) * 28.0f;
			canvas.Fill(lx, ly + size * 0.5f, 18.0f, 6.0f, Sides[index].Color);
			Fit_Line(canvas, lx + 24.0f, ly, cell_w - 30.0f, Sides[index].Name.c_str(), SHELL_FONT_MONO, size, SHELL_SOFT, SHELL_ALIGN_LEFT);
		}
		return(y + 166.0f);
	}

	// The names share what the heading leaves them once they no longer fit at their full width.
	float const headw = canvas.Measure(title, SHELL_FONT_DISPLAY, 24.0f, 0.1f)
		+ (Holo_Drawing(canvas) ? 20.0f : canvas.Measure(code, SHELL_FONT_MONO, 22.0f, 0.16f) + 72.0f);
	float const space = w - 28.0f - headw - 40.0f;
	float const mark = 68.0f;
	float room = 220.0f;
	float used = 0.0f;
	for (ScoreSideType const & side : Sides) used += std::min(canvas.Measure(side.Name.c_str(), SHELL_FONT_MONO, 22.0f), room) + mark;
	if (used > space) room = space / count - mark;
	float kx = x + w - 28.0f;
	for (int index = count - 1; index >= 0; index--) {
		float tw = Fit_Line(canvas, kx, y + 22.0f, room, Sides[index].Name.c_str(), SHELL_FONT_MONO, 22.0f, SHELL_SOFT, SHELL_ALIGN_RIGHT);
		kx -= tw + 12.0f + 28.0f;
		canvas.Fill(kx, y + 32.0f, 28.0f, 6.0f, Sides[index].Color);
		kx -= 28.0f;
	}
	return(y + 132.0f);
}


void ScoreScreenClass::Render_Graph(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Panel(canvas, x, y, w, h);
	float const gy = Render_Graph_Head(canvas, x, y, w, "ARM", "ARMY VALUE", SHELL_BLUE);

	float gx = x + 130.0f;
	float gw = w - 130.0f - 70.0f;
	float gh = h - (gy - y) - 100.0f;

	int most = 1;
	for (ScoreSideType const & side : Sides) {
		if (side.House < (int)Match.Houses.size()) {
			for (int value : Match.Houses[side.House].Army) most = std::max(most, value);
		}
	}
	// A round top for the scale: 1, 2 or 5 times a power of ten, split in four.
	int step = 1;
	while (step * 4 < most) {
		if (step * 2 * 4 >= most) { step *= 2; break; }
		if (step * 5 * 4 >= most) { step *= 5; break; }
		step *= 10;
	}
	int top = step * 4;

	for (int line = 0; line <= 4; line++) {
		float ly = gy + gh - gh * line / 4.0f;
		canvas.Fill(gx, ly - 1.0f, gw, 2.0f, SHELL_GRID);
		int value = step * line;
		char text[32];
		if (value >= 1000) snprintf(text, sizeof(text), "%gK", value / 1000.0);
		else snprintf(text, sizeof(text), "%d", value);
		canvas.Text(gx - 26.0f, ly - 14.0f, text, SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT);
	}

	int span = std::max(Seconds, 60);
	int minutes = span / 60;
	int tick = minutes <= 6 ? 1 : (minutes <= 18 ? 3 : (minutes <= 36 ? 6 : (minutes <= 90 ? 15 : 30)));
	for (int m = 0; m * 60 <= span; m += tick) {
		char text[16];
		snprintf(text, sizeof(text), (m + tick) * 60 > span ? "%d MIN" : "%d", m);
		canvas.Text(gx + gw * (m * 60.0f / span), gy + gh + 30.0f, text, SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_CENTER);
	}

	if (Match.Times.size() < 2) {
		canvas.Text(gx + gw / 2.0f, gy + gh / 2.0f - 16.0f, "TOO SHORT FOR A GRAPH", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.12f);
		return;
	}

	// Each line is drawn up to how far the screen has grown in, the local player's on top.
	float grow = std::clamp((GetTickCount() - Opened) / 1000.0f, 0.0f, 1.0f);
	int shown = std::max(2, (int)(Match.Times.size() * grow + 0.5f));
	for (int index = (int)Sides.size() - 1; index >= 0; index--) {
		int house = Sides[index].House;
		if (house >= (int)Match.Houses.size()) continue;
		std::vector<int> const & army = Match.Houses[house].Army;
		std::vector<float> points;
		for (int at = 0; at < (int)army.size() && at < (int)Match.Times.size() && at < shown; at++) {
			points.push_back(gx + gw * std::min(1.0f, Match.Times[at] / (float)span));
			points.push_back(gy + gh - gh * std::min(1.0f, army[at] / (float)top));
		}
		if (points.size() >= 4) {
			canvas.Polyline(points.data(), (int)points.size() / 2, 5.0f, Sides[index].Color);
		}
	}
}


// Commands per minute through the match, one line a side.
void ScoreScreenClass::Render_Apm(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Panel(canvas, x, y, w, h);
	float const gy = Render_Graph_Head(canvas, x, y, w, "APM", "ACTIONS PER MINUTE", SHELL_GREEN);

	float gx = x + 130.0f;
	float gw = w - 130.0f - 70.0f;
	float gh = h - (gy - y) - 100.0f;

	int most = 1;
	size_t points = 0;
	for (std::vector<int> const & curve : ApmCurves) {
		points = std::max(points, curve.size());
		for (int value : curve) most = std::max(most, value);
	}
	int step = 1;
	while (step * 4 < most) {
		if (step * 2 * 4 >= most) { step *= 2; break; }
		if (step * 5 * 4 >= most) { step *= 5; break; }
		step *= 10;
	}
	int top = step * 4;
	for (int line = 0; line <= 4; line++) {
		float ly = gy + gh - gh * line / 4.0f;
		canvas.Fill(gx, ly - 1.0f, gw, 2.0f, SHELL_GRID);
		canvas.Text(gx - 26.0f, ly - 14.0f, std::to_string(step * line).c_str(), SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT);
	}

	int span = std::max(Seconds, 60);
	int minutes = span / 60;
	int tick = minutes <= 6 ? 1 : (minutes <= 18 ? 3 : (minutes <= 36 ? 6 : (minutes <= 90 ? 15 : 30)));
	for (int m = 0; m * 60 <= span; m += tick) {
		char text[16];
		snprintf(text, sizeof(text), (m + tick) * 60 > span ? "%d MIN" : "%d", m);
		canvas.Text(gx + gw * (m * 60.0f / span), gy + gh + 30.0f, text, SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_CENTER);
	}

	if (points < 2) {
		canvas.Text(gx + gw / 2.0f, gy + gh / 2.0f - 16.0f, "TOO SHORT FOR A GRAPH", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.12f);
		return;
	}

	// Each point stands at the middle of the stretch of the match it averages. The curve counts game minutes and the
	// axis the match clock, so both run from the start to the end of the match whatever the game speed.
	float grow = std::clamp((GetTickCount() - Opened) / 1000.0f, 0.0f, 1.0f);
	for (int index = (int)Sides.size() - 1; index >= 0; index--) {
		if (index >= (int)ApmCurves.size()) continue;
		std::vector<int> const & curve = ApmCurves[index];
		int const count = (int)curve.size();
		int const shown = std::max(2, (int)(count * grow + 0.5f));
		std::vector<float> line;
		for (int at = 0; at < count && at < shown; at++) {
			line.push_back(gx + gw * (at + 0.5f) / count);
			line.push_back(gy + gh - gh * std::min(1.0f, curve[at] / (float)top));
		}
		if (line.size() >= 4) {
			canvas.Polyline(line.data(), (int)line.size() / 2, 5.0f, Sides[index].Color);
		}
	}
}


void ScoreScreenClass::Render_Moments(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Panel(canvas, x, y, w, h);
	float top = Panel_Head(canvas, x, y, w, "LOG", "KEY MOMENTS", SHELL_WHITE);

	if (Match.Moments.empty()) {
		canvas.Text(x + 32.0f, top + 40.0f, "NOTHING OF NOTE WAS RECORDED", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
		return;
	}

	// The most recent moments that fit, oldest first.
	float rowh = 64.0f;
	int fit = std::max(1, (int)((y + h - top - 24.0f) / rowh));
	int first = std::max(0, (int)Match.Moments.size() - fit);
	float my = top + 24.0f;
	for (int index = first; index < (int)Match.Moments.size(); index++) {
		MomentType const & moment = Match.Moments[index];
		unsigned color = SHELL_WHITE;
		for (ScoreSideType const & side : Sides) {
			if (side.House == moment.House) color = side.Color;
		}
		canvas.Text(x + 32.0f, my + 12.0f, Shell_Score_Clock(moment.Seconds).c_str(), SHELL_FONT_MONO, 26.0f, SHELL_WHITE, SHELL_ALIGN_LEFT);
		canvas.Fill(x + 212.0f, my + 20.0f, 20.0f, 20.0f, moment.House == -1 ? SHELL_MUTED : color);
		Marquee(canvas, x + 260.0f, my + 10.0f, w - 292.0f, moment.Text.c_str(), SHELL_FONT_BODY, 28.0f, SHELL_WHITE);
		my += rowh;
	}
}

}


bool Shell_Score_Screen(bool won, bool fighting)
{
	if (!Shell_Dialogs_Available() || HiddenSurface == nullptr || HiddenSurface->Get_Width() <= 640) {
		return(false);
	}

	// The old screen kept the multiplayer round tallies; those are still wanted for the next round.
	Single_Score_Presentation(PlayerPtr);

	int players = 0;
	for (int index = 0; index < Houses.Count(); index++) {
		if (Takes_Part(Houses[index])) players++;
	}
	if (players == 0) {
		return(false);
	}

	Shell_Mark_Transition("match end");
	ScoreScreenClass screen(won, fighting);
	if (char const * folder = Menuprobe_Score_Shot_Dir()) {
		screen.Shoot(folder);
		return(true);
	}
	screen.Run();
	// A movie or the main menu comes next: each takes the screen from a 16-bit frame.
	screen.Leave_Holotable();
	if (Holo_Shot_Score() != 0) {
		// Test only (HoloShotSet=s3001w/s3001l): nothing of the holotable is left presenting; the run ends here.
		DebugString("HoloShot: s3001: score card closed (holotable presenting: %s); the run ends\n", Video_Shell_Presenting() ? "YES" : "no");
		ExitProcess(0);
	}
	return(true);
}
