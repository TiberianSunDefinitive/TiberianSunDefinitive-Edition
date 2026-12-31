/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The v2 campaign debrief: what comes up when a campaign mission is won or lost. It carries
// the figures the old 640 by 400 score screen worked out (the efficiency rating, the credits
// left, the time taken, both sides' losses and the best scores) together with the army value
// graph and the key moments the score watcher keeps, dressed for the player's side the way
// the mission briefing is.

#include "always.h"

#include "shellscore.h"

#include "_surface.h"
#include "campaign.h"
#include "ccfile.h"
#include "cheats.h"
#include "data.h"
#include "dbgprint.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "language/language.h"
#include "loaddlg.h"
#include "profile.h"
#include "scenario.h"
#include "session.h"
#include "achievements.h"
#include "shellachieve.h"
#include "shelldraw.h"
#include "shellholo.h"
#include "shellscreen.h"
#include "simcrowd.h"
#include "surface.h"
#include "theme.h"
#include "timer.h"
#include "stimer.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>


#ifndef FAME_FILE_NAME
#define FAME_FILE_NAME "HALLFAME.DAT"
#endif


namespace {

// The best scores file, as the old score screen reads and writes it.
int const FAME_NAMES = 9;
int const FAME_NAME_LENGTH = 104;

struct FameType
{
	char Name[FAME_NAME_LENGTH];
	int Score;
	int Level;
	int Side;
};

// The names of the missions stand behind the table in the same file, one for each entry; the old screen reads past
// them and writes none, and entries it wrote have an empty name.
int const FAME_MISSION_LENGTH = 64;

struct FameRowType
{
	FameType Entry = {};
	char Mission[FAME_MISSION_LENGTH] = {};
};


// How the debrief is dressed for each side, in the briefing's terms.
struct DebriefThemeType
{
	unsigned Accent;
	unsigned Hostile;
	char const * Side;
	char const * Logo;
	char const * Title;
	char const * Won;
	char const * Lost;
};

DebriefThemeType const _Themes[2] = {
	{SHELL_AMBER, SHELL_RED, "GDI", "GDI.PNG", "MISSION DEBRIEF",
		"MISSION ACCOMPLISHED", "MISSION FAILED"},
	{SHELL_RED, SHELL_AMBER, "NOD", "NOD.PNG", "MISSION REPORT",
		"DIRECTIVE FULFILLED", "DIRECTIVE FAILED"},
};


unsigned Pack_Shell_Color(RGBClass const & color)
{
	return((static_cast<unsigned>(color.Get_Red()) << 16)
		| (static_cast<unsigned>(color.Get_Green()) << 8)
		| static_cast<unsigned>(color.Get_Blue()));
}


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


std::string Short_Clock(int seconds)
{
	char text[32];
	if (seconds >= 3600) {
		snprintf(text, sizeof(text), "%d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60);
	} else {
		snprintf(text, sizeof(text), "%02d:%02d", std::max(seconds, 0) / 60, std::max(seconds, 0) % 60);
	}
	return(text);
}


// Is this house on the player's side, as the old screen reckoned it: the player, or a house
// the player and it both count as allies.
bool Is_Friendly(HouseClass * house)
{
	if (PlayerPtr == nullptr || house == nullptr) return(false);
	return(house == PlayerPtr || (PlayerPtr->Is_Ally(house) && house->Is_Ally(PlayerPtr)));
}


struct MirrorRowType
{
	char const * Label;
	long Friendly;
	long Hostile;
};


enum {
	DEBRIEF_CONTINUE = 1,
	DEBRIEF_RETRY = 2,
	DEBRIEF_MENU = 3,
	DEBRIEF_LOAD = 4
};


class DebriefScreenClass : public ShellScreenClass
{
	public:
		DebriefScreenClass(bool won);

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual int Click(int id, int, int) override;
		virtual int Key(int code, int) override;
		virtual bool Tick(DWORD now) override {Seen = now; return(now - Opened < 1200);}
		virtual int Abandoned(void) override {return(Won ? DEBRIEF_CONTINUE : DEBRIEF_MENU);}
		virtual bool Header_Nod(void) const override {return(!GDI);}
		// The debrief is about a side and wears its scheme on the holotable, as the briefing does.
		virtual ShellThemeMode Holo_Page_Theme(void) const override {return(GDI ? SHELL_THEME_GDI : SHELL_THEME_NOD);}
		virtual bool Holo_Page_Nod(void) const override {return(!GDI);}
		virtual void Holo_Frame(double dt) override
		{
			if (!Holo_Page()) return;
			HoloShellClass & holo = HoloShellClass::Get();
			holo.Set_Pointer(MouseX, MouseY);
			holo.Fill_Studio_Backdrop(dt, HOLO_VIEW_EARTH, Holo_Page_Theme(), 0.48f);
			holo.Add_Page();
			PageMarquees.Pass();
			if (BannerSpinActive) {
				holo.Add_Spinning_Emblem(15, !GDI, BannerSpinX, BannerSpinY, BannerSpinSize, false, Won ? 1.0f : 0.65f);
			}
		}
		// Test only (HoloShotSet=s3001w/s3001l): stills once the figures have grown in, then the way on.
		virtual int Poll(void) override;

	private:
		void Calculate(void);
		void Hall_Of_Fame(void);
		void Render_Banner(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Efficiency(ShellCanvasClass & canvas, float x, float y, float w, float h, float grow);
		void Render_Economy(ShellCanvasClass & canvas, float x, float y, float w, float h, float grow);
		void Render_Forces(ShellCanvasClass & canvas, float x, float y, float w, float h, float grow);
		void Render_Graph(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Moments(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Fame(ShellCanvasClass & canvas, float x, float y, float w, float h);

		DebriefThemeType const & Theme_Of(void) const {return(Theme);}

		bool Won;
		bool CanLoad;
		bool GDI;
		bool BannerSpinActive = false;
		float BannerSpinX = 0.0f;
		float BannerSpinY = 0.0f;
		float BannerSpinSize = 0.0f;
		DebriefThemeType Theme;
		int Seconds;
		std::string Name;
		std::string Difficulty;

		int Efficiency;
		float Preserved;
		float Retained;
		long Credits;
		long Initial;
		long Harvested;
		long Spent;
		std::vector<MirrorRowType> Rows;

		bool Recorded;
		std::vector<int> Times;
		std::vector<int> FriendlyArmy;
		std::vector<int> HostileArmy;
		std::vector<ShellScoreMomentType> Moments;
		std::vector<bool> MomentFriendly;

		std::vector<FameRowType> Fame;
		int FameEntry;		// The mission just won, or -1.
		int Fame_Rows(void) const;

		DWORD Opened;
		DWORD Seen = 0;		// the clock of the last Tick (test-only Poll reads it, no clock read of its own)
};


DebriefScreenClass::DebriefScreenClass(bool won) :
	Won(won),
	CanLoad(!won && Session.Type == GAME_NORMAL && LoadOptionsClass().Files_Present()),
	GDI(Scen == nullptr || Scen->IsGDI),
	Theme(_Themes[GDI ? 0 : 1]),
	Seconds(Scen != nullptr ? (int)(Scen->ElapsedTimer.Value() / TIMER_SECOND) : 0),
	Name(),
	Difficulty(),
	Efficiency(0),
	Preserved(0.0f),
	Retained(0.0f),
	Credits(0),
	Initial(0),
	Harvested(0),
	Spent(0),
	Rows(),
	Recorded(false),
	Times(),
	FriendlyArmy(),
	HostileArmy(),
	Moments(),
	MomentFriendly(),
	Fame(),
	FameEntry(-1),
	Opened(GetTickCount())
{
	if (Scen != nullptr && Scen->ScorePlayerColor.has_value()) {
		Theme.Accent = Pack_Shell_Color(*Scen->ScorePlayerColor);
	}
	if (Scen != nullptr && Scen->ScoreEnemyColor.has_value()) {
		Theme.Hostile = Pack_Shell_Color(*Scen->ScoreEnemyColor);
	}

	if (Scen != nullptr && Scen->Description[0] != '\0') {
		Name = Shell_Upper(Shell_Mission_Name(Shell_From_Ansi(Scen->Description)).c_str());
	} else if (Scen != nullptr) {
		Name = Shell_Upper(Scen->ScenarioName);
	}

	// Named the way the briefing names it.
	if (Session.DifficultyName[0] != '\0') {
		Difficulty = Shell_Upper(Session.DifficultyName);
	} else if (Scen != nullptr) {
		static int const _names[3] = {TXT_HARD, TXT_MEDIUM, TXT_EASY};
		Difficulty = Shell_Upper(Shell_From_Ansi(Fetch_String(_names[std::clamp((int)Scen->CDifficulty, 0, 2)])).c_str());
	}

	Calculate();
	Hall_Of_Fame();

	// The debrief takes the menu's new look (queue/w2/wave-3000.md, shellstyle-3001): the holotable is built again
	// here, after the menu let it go, and let go when the debrief closes (Shell_Debrief_Screen).
	Use_Holotable();
}


/// <summary>
/// Works out the figures. The efficiency rating, the credits left and the losses on each side
/// are reckoned as the old score screen reckoned them, but neither half of the rating counts for
/// more than all; the rest come from the houses' own tallies and the score watcher.
/// </summary>
void DebriefScreenClass::Calculate(void)
{
	if (PlayerPtr == nullptr) return;

	// Efficiency: how much of what the player's side fielded came through, and how much of
	// the money it had went unspent, each counting for half.
	int remain = 0;
	int total = 0;
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass * house = Houses[index];
		if (!Is_Friendly(house)) continue;
		remain += house->ABQuantity.Total();
		remain += house->AUQuantity.Total();
		remain += house->AIQuantity.Total();
		remain += house->AAQuantity.Total();
		total += house->BuildingsLost;
		total += house->UnitsLost;
	}
	total += remain;
	Preserved = total > 0 ? (float)remain / total : 0.0f;

	Credits = PlayerPtr->Own_Money();
	Initial = PlayerPtr->Control.InitialCredits;
	Harvested = (long)PlayerPtr->HarvestedCredits;
	Spent = (long)PlayerPtr->CreditsSpent;
	long funds = Harvested + Initial;
	Retained = funds > 0 ? std::clamp((float)Credits / (float)funds, 0.0f, 1.0f) : 0.0f;
	Efficiency = (int)(unsigned)(((Retained + Preserved) / 2.0) * 100.0);

	ShellScoreRecordType record;
	Recorded = Shell_Score_Record(record);

	// Each side's tallies, every house counted on one side or the other as the old casualty
	// graphs counted them.
	auto kills = [](int const * table) -> long {
		long sum = 0;
		for (int index = 0; index < 20; index++) sum += table[index];
		return(sum);
	};
	MirrorRowType ubuilt = {"UNITS BUILT", 0, 0};
	MirrorRowType ukilled = {"UNITS KILLED", 0, 0};
	MirrorRowType ulost = {"UNITS LOST", 0, 0};
	MirrorRowType sbuilt = {"BUILDINGS BUILT", 0, 0};
	MirrorRowType skilled = {"BUILDINGS DESTROYED", 0, 0};
	MirrorRowType slost = {"BUILDINGS LOST", 0, 0};
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass * house = Houses[index];
		if (house == nullptr) continue;
		bool friendly = Is_Friendly(house);
		long & ub = friendly ? ubuilt.Friendly : ubuilt.Hostile;
		long & uk = friendly ? ukilled.Friendly : ukilled.Hostile;
		long & ul = friendly ? ulost.Friendly : ulost.Hostile;
		long & sb = friendly ? sbuilt.Friendly : sbuilt.Hostile;
		long & sk = friendly ? skilled.Friendly : skilled.Hostile;
		long & sl = friendly ? slost.Friendly : slost.Hostile;
		if (Recorded && index < (int)record.UnitsBuilt.size()) {
			ub += record.UnitsBuilt[index];
			sb += record.StructuresBuilt[index];
		}
		uk += kills(house->UnitsKilled);
		sk += kills(house->BuildingsKilled);
		ul += house->UnitsLost;
		sl += house->BuildingsLost;
	}
	if (Recorded) {
		Rows = {ubuilt, ukilled, ulost, sbuilt, skilled, slost};
	} else {
		Rows = {ukilled, ulost, skilled, slost};
	}
	if (SimCrowd::Total_Casualties() > 0) {
		MirrorRowType civcas = {"CIVILIANS KILLED", 0, 0};
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass * house = Houses[index];
			if (house == nullptr) continue;
			long const killed = static_cast<long>(SimCrowd::House_Stats(index).Killed);
			if (Is_Friendly(house)) {
				civcas.Friendly += killed;
			} else {
				civcas.Hostile += killed;
			}
		}
		Rows.push_back(civcas);
	}

	// The graph shows the two sides' armies; houses that sit out the fighting are left off.
	if (Recorded) {
		Times = record.Times;
		FriendlyArmy.assign(Times.size(), 0);
		HostileArmy.assign(Times.size(), 0);
		for (int index = 0; index < Houses.Count() && index < (int)record.Army.size(); index++) {
			HouseClass * house = Houses[index];
			if (house == nullptr) continue;
			bool friendly = Is_Friendly(house);
			if (!friendly && !record.Fighting[index]) continue;
			std::vector<int> & sum = friendly ? FriendlyArmy : HostileArmy;
			for (size_t at = 0; at < sum.size() && at < record.Army[index].size(); at++) {
				sum[at] += record.Army[index][at];
			}
		}
		Moments = record.Moments;
		for (ShellScoreMomentType const & moment : Moments) {
			MomentFriendly.push_back(moment.House >= 0 && moment.House < Houses.Count() && Is_Friendly(Houses[moment.House]));
		}
	}
}


/// <summary>
/// Reads the best scores. A won mission takes its place among them under the player's profile
/// name, once for each player and mission, and the list is written back. Entries that name no
/// mission stand below those that do and are the first to leave a full list.
/// </summary>
void DebriefScreenClass::Hall_Of_Fame(void)
{
	static_assert(sizeof(FameType) == FAME_NAME_LENGTH + 3 * sizeof(int), "The best scores file layout has changed.");

	FameType table[FAME_NAMES] = {};
	char missions[FAME_NAMES][FAME_MISSION_LENGTH] = {};
	CCFileClass file(FAME_FILE_NAME);
	// Held open for both reads: a closed file is opened by each read and starts again at the top.
	if (file.Is_Available() && file.Open(FileClass::READ)) {
		file.Read(table, sizeof(table));
		if (file.Read(missions, sizeof(missions)) != sizeof(missions)) memset(missions, 0, sizeof(missions));
		file.Close();
	}
	for (int index = 0; index < FAME_NAMES; index++) {
		if (table[index].Score <= 0) continue;
		FameRowType row;
		row.Entry = table[index];
		row.Entry.Name[FAME_NAME_LENGTH - 1] = '\0';
		memcpy(row.Mission, missions[index], sizeof(row.Mission));
		row.Mission[FAME_MISSION_LENGTH - 1] = '\0';
		Fame.push_back(row);
	}
	auto const better = [](FameRowType const & a, FameRowType const & b) {
		if ((a.Mission[0] != '\0') != (b.Mission[0] != '\0')) return(a.Mission[0] != '\0');
		return(a.Entry.Score > b.Entry.Score);
	};
	std::stable_sort(Fame.begin(), Fame.end(), better);

	// A match that used cheats is unrated and takes no place (cheats.h).
	if (!Won || PlayerPtr == nullptr || Scen == nullptr || Efficiency <= 0 || Cheats::Match_Unrated()) return;

	FameRowType mine;
	std::string const player = Profiles.Name().empty() ? std::string("COMMANDER") : Profiles.Name();
	std::string const mission = Shell_Mission_Name(Scen->Description[0] != '\0' ? Scen->Description : Scen->ScenarioName);
	snprintf(mine.Entry.Name, sizeof(mine.Entry.Name), "%s", player.c_str());
	snprintf(mine.Mission, sizeof(mine.Mission), "%s", mission.c_str());
	mine.Entry.Score = Efficiency;
	mine.Entry.Level = Scen->Scenario;
	mine.Entry.Side = PlayerPtr->Class->Side;
	auto const same = [&mine](FameRowType const & row) {
		return(row.Entry.Side == mine.Entry.Side && strcmp(row.Mission, mine.Mission) == 0 && strcmp(row.Entry.Name, mine.Entry.Name) == 0);
	};

	auto const held = std::find_if(Fame.begin(), Fame.end(), same);
	if (held != Fame.end() && held->Entry.Score >= Efficiency) {
		FameEntry = (int)(held - Fame.begin());
		return;
	}
	if (held != Fame.end()) Fame.erase(held);
	Fame.insert(std::upper_bound(Fame.begin(), Fame.end(), mine, better), mine);
	if (Fame.size() > FAME_NAMES) Fame.resize(FAME_NAMES);
	auto const placed = std::find_if(Fame.begin(), Fame.end(), same);
	if (placed == Fame.end()) return;
	FameEntry = (int)(placed - Fame.begin());

	memset(table, 0, sizeof(table));
	memset(missions, 0, sizeof(missions));
	for (size_t index = 0; index < Fame.size(); index++) {
		table[index] = Fame[index].Entry;
		memcpy(missions[index], Fame[index].Mission, sizeof(missions[index]));
	}
	if (file.Open(FAME_FILE_NAME, FileClass::WRITE)) {
		file.Write(table, sizeof(table));
		file.Write(missions, sizeof(missions));
		file.Close();
	}
}


int DebriefScreenClass::Click(int id, int, int)
{
	switch (id) {
		case DEBRIEF_CONTINUE:
		case DEBRIEF_RETRY:
		case DEBRIEF_MENU:
			return(id);
		case DEBRIEF_LOAD:
			return(CanLoad ? id : -1);
	}
	return(-1);
}


int DebriefScreenClass::Key(int code, int)
{
	switch (code) {
		case VK_RETURN:
		case VK_SPACE:
			return(Won ? DEBRIEF_CONTINUE : DEBRIEF_RETRY);
		case VK_ESCAPE:
			return(Won ? DEBRIEF_CONTINUE : DEBRIEF_MENU);
		case 'L':
			if (CanLoad) return(DEBRIEF_LOAD);
			break;
	}
	return(-1);
}


// Test only (HoloShotSet=s3001w/s3001l): the debrief once its figures have grown in, its pass time, and the way on
// under the mouse; then that way is taken.
int DebriefScreenClass::Poll(void)
{
	if (Holo_Shot_Score() == 0 || Seen - Opened < 1600 || Seen - Opened > 0x80000000u) return(-1);
	std::string const name = std::string("s3001_debrief_") + (GDI ? "gdi_" : "nod_") + (Won ? "won" : "lost");
	Holo_Shot_Page_Still(*this, Holo_Page(), name.c_str());
	if (Holo_Page()) {
		double const steady = Holo_Shot_Passes(30);
		double const drawn = Holo_Shot_Passes(20, true);
		DebugString("HoloShot: %s pass %.2f ms steady, %.2f ms with the page drawn again (holotable page)\n", name.c_str(), steady, drawn);
	}
	int const way = Won ? DEBRIEF_CONTINUE : DEBRIEF_RETRY;
	Shot_Hover(way, 0);
	if (Holo_Page()) {
		Holo_Shot_Passes(20, true);
	} else {
		Redraw();
	}
	Holo_Shot_Page_Still(*this, Holo_Page(), (name + "_hover").c_str());
	DebugString("HoloShot: s3001: debrief %s\n", Won ? "continues" : "retries the mission");
	return(way);
}


void DebriefScreenClass::Render(ShellCanvasClass & canvas)
{
	DebriefThemeType const & theme = Theme_Of();
	float grow = std::clamp((GetTickCount() - Opened) / 1000.0f, 0.0f, 1.0f);
	grow = 1.0f - (1.0f - grow) * (1.0f - grow) * (1.0f - grow);

	std::vector<ShellTileType> tiles;
	if (!Difficulty.empty()) tiles.push_back({"DIFFICULTY", Difficulty, SHELL_WHITE, SHELL_BLACK});
	tiles.push_back({"MISSION TIME", Short_Clock(Seconds), SHELL_WHITE, SHELL_BLACK});
	Header(canvas, theme.Title, "", tiles);

	float top = SHELL_BODY_Y;
	float bottom = SHELL_FOOT_Y - 24.0f;
	float lw = 1960.0f;
	float rx = SHELL_MARGIN + lw + 24.0f;
	float rw = SHELL_MARGIN + SHELL_CONTENT_W - rx;

	float bannerh = 300.0f;
	Render_Banner(canvas, SHELL_MARGIN, top, lw, bannerh);

	float sy = top + bannerh + 24.0f;
	float sh = 500.0f;
	float half = (lw - 24.0f) / 2.0f;
	Render_Efficiency(canvas, SHELL_MARGIN, sy, half, sh, grow);
	Render_Economy(canvas, SHELL_MARGIN + half + 24.0f, sy, half, sh, grow);

	float fy = sy + sh + 24.0f;
	Render_Forces(canvas, SHELL_MARGIN, fy, lw, bottom - fy, grow);

	// The graph, what happened, what was earned and the best scores; a mission without moments leaves their room to
	// the graph.
	float const gap = 24.0f;
	std::vector<std::string> const earned = Achievements_Match_Earned();
	float const earnedh = earned.empty() ? 0.0f : SHELL_EARNED_H + gap;
	int const famerows = Fame_Rows();
	float const fameh = famerows == 0 ? 0.0f : 84.0f + famerows * (earned.empty() ? 43.0f : 37.0f) + gap;
	float const room = bottom - top - fameh - earnedh;
	float const graphh = Moments.empty() ? room : (earned.empty() ? 620.0f : 460.0f);
	Render_Graph(canvas, rx, top, rw, graphh);
	if (!Moments.empty()) {
		Render_Moments(canvas, rx, top + graphh + gap, rw, room - graphh - gap);
	}
	if (!earned.empty()) {
		float const ey = bottom - fameh - SHELL_EARNED_H;
		Motion_Panel(rx, ey, rw, SHELL_EARNED_H);
		Shell_Draw_Earned_Panel(canvas, rx, ey, rw, SHELL_EARNED_H, earned);
	}
	Render_Fame(canvas, rx, bottom - fameh + gap, rw, fameh - gap);

	// The way on at the right, the way out at the left.
	float const right = SHELL_MARGIN + SHELL_CONTENT_W;
	if (Won) {
		Button(canvas, right - SHELL_MAIN_W, SHELL_FOOT_Y, SHELL_MAIN_W, SHELL_FOOT_H, "CONTINUE", DEBRIEF_CONTINUE, 0, true);
		return;
	}
	Button(canvas, SHELL_MARGIN, SHELL_FOOT_Y, SHELL_BACK_W, SHELL_FOOT_H, "MAIN MENU", DEBRIEF_MENU, 0, false);
	if (CanLoad) {
		Button(canvas, right - SHELL_MAIN_W - gap - SHELL_SECOND_W, SHELL_FOOT_Y, SHELL_SECOND_W, SHELL_FOOT_H, "LOAD GAME", DEBRIEF_LOAD, 0, false);
	}
	Button(canvas, right - SHELL_MAIN_W, SHELL_FOOT_Y, SHELL_MAIN_W, SHELL_FOOT_H, "RETRY MISSION", DEBRIEF_RETRY, 0, true);
}


// The outcome, large, in the side's colour when the mission was won.
void DebriefScreenClass::Render_Banner(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Motion_Panel(x, y, w, h);
	DebriefThemeType const & theme = Theme_Of();
	bool const holo = Holo_Drawing(canvas);
	unsigned block = Won ? theme.Accent : SHELL_PANEL2;
	unsigned ink = (Won && !holo) ? SHELL_BLACK : SHELL_WHITE;
	if (holo) {
		canvas.Fill(x, y, w, h, 0x040708, 204);
		unsigned const bar = Won ? theme.Accent : SHELL_RED;
		canvas.Fill(x, y, w, 3.0f, bar, 225);
		canvas.Fill(x, y, 10.0f, h, bar);
	} else {
		canvas.Fill(x, y, w, h, block);
		if (!Won) {
			canvas.Fill(x, y, 12.0f, h, SHELL_RED);
		}
	}

	BannerSpinActive = false;
	float logo = 0.0f;
	if (Shell_Has_Spin_Emblem(!GDI) && !(Won && !holo)) {
		float const side = h - 64.0f;
		float const ex = x + w - 40.0f - side;
		float const ey = y + (h - side) / 2.0f;
		logo = side + 40.0f;
		if (holo) {
			BannerSpinActive = true;
			BannerSpinX = ex;
			BannerSpinY = ey;
			BannerSpinSize = side;
		} else {
			Shell_Draw_Spin_Emblem(canvas, !GDI, ex, ey, side, 0.0, false, Won ? 255 : 140);
		}
	} else {
		int logow = 0;
		int logoh = 0;
		if (Shell_Image_Size(theme.Logo, logow, logoh) && logow > 0 && logoh > 0) {
			float box = h - 64.0f;
			float scale = std::min(box / logow, box / logoh);
			logo = logow * scale + 40.0f;
			// On the coloured block of a win the emblem is printed in black, like the text.
			std::string emblem = theme.Logo;
			if (Won && !holo) {
				std::string black = emblem.substr(0, emblem.find_last_of('.')) + "_BLACK.PNG";
				int bw = 0;
				int bh = 0;
				if (Shell_Image_Size(black.c_str(), bw, bh) && bw > 0) emblem = black;
			}
			canvas.Draw_Image(emblem.c_str(), x + w - 40.0f - logow * scale, y + (h - logoh * scale) / 2.0f, logow * scale, logoh * scale, Won ? 255 : 140);
		}
	}

	float tx = x + 48.0f;
	float tw = w - 96.0f - logo;
	if (Cheats::Match_Unrated()) {
		Marquee(canvas, tx, y + 24.0f, tw, "UNRATED: CHEATS WERE USED", SHELL_FONT_MONO, 22.0f, (Won && !holo) ? SHELL_BLACK : theme.Accent, 0.16f);
	}
	Marquee(canvas, tx, y + 66.0f, tw, Won ? theme.Won : theme.Lost, SHELL_FONT_DISPLAY, 88.0f, ink, 0.1f);
	Marquee(canvas, tx, y + h - 96.0f, tw, Name.c_str(), SHELL_FONT_DISPLAY, 34.0f, ink, 0.06f);
}


// The efficiency rating, with the two halves it is the average of.
void DebriefScreenClass::Render_Efficiency(ShellCanvasClass & canvas, float x, float y, float w, float h, float grow)
{
	DebriefThemeType const & theme = Theme_Of();
	Panel(canvas, x, y, w, h);
	float ty = Panel_Head(canvas, x, y, w, "EFF", "MISSION EFFICIENCY", theme.Accent);

	char percent[16];
	snprintf(percent, sizeof(percent), "%d%%", (int)(Efficiency * grow + 0.5f));
	Digits(canvas, x + 40.0f, ty + 36.0f, percent, SHELL_FONT_DISPLAY, 120.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.04f);
	struct { char const * Label; float Value; } parts[] = {
		{"FORCES KEPT", Preserved},
		{"CREDITS KEPT", Retained},
	};
	float py = ty + 230.0f;
	for (auto const & part : parts) {
		char value[16];
		snprintf(value, sizeof(value), "%d%%", (int)(part.Value * 100.0f + 0.5f));
		canvas.Text(x + 40.0f, py, part.Label, SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
		canvas.Text(x + w - 40.0f, py - 4.0f, value, SHELL_FONT_MONO, 28.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT);
		float track = w - 80.0f;
		canvas.Fill(x + 40.0f, py + 46.0f, track, 14.0f, SHELL_BLACK);
		canvas.Fill(x + 40.0f, py + 46.0f, track * std::clamp(part.Value, 0.0f, 1.0f) * grow, 14.0f, theme.Accent);
		py += 100.0f;
	}
}


// The player's money: what is left, as the old screen showed it, and how it came and went.
void DebriefScreenClass::Render_Economy(ShellCanvasClass & canvas, float x, float y, float w, float h, float grow)
{
	Panel(canvas, x, y, w, h);
	float ty = Panel_Head(canvas, x, y, w, "CR", "CREDITS", SHELL_TIBERIUM);

	canvas.Text(x + 40.0f, ty + 28.0f, "LEFT", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
	Digits(canvas, x + 40.0f, ty + 64.0f, Number((long)(Credits * grow)).c_str(), SHELL_FONT_HUD_NUM, 84.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.04f);

	struct { char const * Label; long Value; } lines[] = {
		{"AT THE START", Initial},
		{"HARVESTED", Harvested},
		{"SPENT", Spent},
	};
	float ly = ty + 214.0f;
	float rowh = (y + h - 20.0f - ly) / 3.0f;
	for (auto const & line : lines) {
		Shell_Row_Rule(canvas, x + 40.0f, ly, w - 80.0f);
		canvas.Text(x + 40.0f, ly + rowh / 2.0f - 12.0f, line.Label, SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
		Digits(canvas, x + w - 40.0f, ly + rowh / 2.0f - 18.0f, Number((long)(line.Value * grow)).c_str(), SHELL_FONT_MONO, 32.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT);
		ly += rowh;
	}
}


// Both sides' tallies, facing each other across the labels as on the skirmish screen.
void DebriefScreenClass::Render_Forces(ShellCanvasClass & canvas, float x, float y, float w, float h, float grow)
{
	DebriefThemeType const & theme = Theme_Of();
	Panel(canvas, x, y, w, h);
	float ty = Panel_Head(canvas, x, y, w, "CAS", "FORCES", theme.Accent);

	float mid = 360.0f;
	float col = (w - mid) / 2.0f;
	float lx = x + col;
	float rx = x + col + mid;

	float headh = 76.0f;
	canvas.Fill(lx - 32.0f - 12.0f, ty + 24.0f, 12.0f, 28.0f, theme.Accent);
	canvas.Text(lx - 32.0f - 36.0f, ty + 22.0f, theme.Side, SHELL_FONT_DISPLAY, 28.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT, 0.06f);
	canvas.Fill(rx + 32.0f, ty + 24.0f, 12.0f, 28.0f, theme.Hostile);
	canvas.Text(rx + 32.0f + 36.0f, ty + 22.0f, "ENEMY", SHELL_FONT_DISPLAY, 28.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.06f);

	if (Rows.empty()) return;
	float ry = ty + headh + 2.0f;
	float rowh = (y + h - ry) / Rows.size();
	float barw = 460.0f;
	for (size_t index = 0; index < Rows.size(); index++) {
		MirrorRowType const & row = Rows[index];
		long most = std::max(std::max(row.Friendly, row.Hostile), 1L);
		float cy = ry + rowh / 2.0f;

		float lbar = barw * std::max(row.Friendly, 0L) / (float)most * grow;
		canvas.Fill(lx - 32.0f - barw, cy - 9.0f, barw, 18.0f, SHELL_BLACK);
		canvas.Fill(lx - 32.0f - lbar, cy - 9.0f, lbar, 18.0f, theme.Accent);
		Digits(canvas, lx - 32.0f - barw - 24.0f, cy - 20.0f, Number((long)(row.Friendly * grow)).c_str(), SHELL_FONT_MONO, 32.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT);

		canvas.Text(x + col + mid / 2.0f, cy - 14.0f, row.Label, SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.1f);

		float rbar = barw * std::max(row.Hostile, 0L) / (float)most * grow;
		canvas.Fill(rx + 32.0f, cy - 9.0f, barw, 18.0f, SHELL_BLACK);
		canvas.Fill(rx + 32.0f, cy - 9.0f, rbar, 18.0f, theme.Hostile);
		Digits(canvas, rx + 32.0f + barw + 24.0f, cy - 20.0f, Number((long)(row.Hostile * grow)).c_str(), SHELL_FONT_MONO, 32.0f, SHELL_WHITE, SHELL_ALIGN_LEFT);

		ry += rowh;
		if (index + 1 < Rows.size()) {
			Shell_Row_Rule(canvas, x + 32.0f, ry - 2.0f, w - 64.0f);
		}
	}
}


void DebriefScreenClass::Render_Graph(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	DebriefThemeType const & theme = Theme_Of();
	Panel(canvas, x, y, w, h);
	Panel_Head(canvas, x, y, w, "ARM", "ARMY VALUE", SHELL_BLUE);

	// The key, right-aligned in the head.
	float kx = x + w - 28.0f;
	float tw = canvas.Text(kx, y + 22.0f, "ENEMY", SHELL_FONT_MONO, 22.0f, SHELL_SOFT, SHELL_ALIGN_RIGHT);
	kx -= tw + 12.0f + 28.0f;
	canvas.Fill(kx, y + 32.0f, 28.0f, 6.0f, theme.Hostile);
	kx -= 28.0f;
	tw = canvas.Text(kx, y + 22.0f, theme.Side, SHELL_FONT_MONO, 22.0f, SHELL_SOFT, SHELL_ALIGN_RIGHT);
	kx -= tw + 12.0f + 28.0f;
	canvas.Fill(kx, y + 32.0f, 28.0f, 6.0f, theme.Accent);

	float gx = x + 130.0f;
	float gw = w - 130.0f - 70.0f;
	float gy = y + 72.0f + 60.0f;
	float gh = h - 72.0f - 60.0f - 100.0f;

	int most = 1;
	for (int value : FriendlyArmy) most = std::max(most, value);
	for (int value : HostileArmy) most = std::max(most, value);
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

	if (Times.size() < 2) {
		canvas.Text(gx + gw / 2.0f, gy + gh / 2.0f - 16.0f, "TOO SHORT FOR A GRAPH", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.12f);
		return;
	}

	float grow = std::clamp((GetTickCount() - Opened) / 1000.0f, 0.0f, 1.0f);
	int shown = std::max(2, (int)(Times.size() * grow + 0.5f));
	std::vector<int> const * series[2] = {&HostileArmy, &FriendlyArmy};
	unsigned colors[2] = {theme.Hostile, theme.Accent};
	for (int index = 0; index < 2; index++) {
		std::vector<float> points;
		for (int at = 0; at < (int)series[index]->size() && at < (int)Times.size() && at < shown; at++) {
			points.push_back(gx + gw * std::min(1.0f, Times[at] / (float)span));
			points.push_back(gy + gh - gh * std::min(1.0f, (*series[index])[at] / (float)top));
		}
		if (points.size() >= 4) {
			canvas.Polyline(points.data(), (int)points.size() / 2, 5.0f, colors[index]);
		}
	}
}


void DebriefScreenClass::Render_Moments(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	DebriefThemeType const & theme = Theme_Of();
	Panel(canvas, x, y, w, h);
	float top = Panel_Head(canvas, x, y, w, "LOG", "KEY MOMENTS", SHELL_WHITE);

	// The most recent moments that fit, oldest first.
	float rowh = 60.0f;
	int fit = std::max(1, (int)((y + h - top - 24.0f) / rowh));
	int first = std::max(0, (int)Moments.size() - fit);
	float my = top + 20.0f;
	for (int index = first; index < (int)Moments.size(); index++) {
		ShellScoreMomentType const & moment = Moments[index];
		unsigned color = moment.House < 0 ? SHELL_MUTED : (MomentFriendly[index] ? theme.Accent : theme.Hostile);
		canvas.Text(x + 32.0f, my + 12.0f, Short_Clock(moment.Seconds).c_str(), SHELL_FONT_HUD_NUM, 26.0f, SHELL_WHITE, SHELL_ALIGN_LEFT);
		canvas.Fill(x + 212.0f, my + 20.0f, 20.0f, 20.0f, color);
		Marquee(canvas, x + 260.0f, my + 10.0f, w - 292.0f, moment.Text.c_str(), SHELL_FONT_BODY, 28.0f, SHELL_WHITE);
		my += rowh;
	}
}


// The best efficiency ratings: the mission, whose they are when several players have one, and the rating.
/// <summary>
/// How many entries of the best scores are shown. Those the old screen wrote name no mission and were reckoned
/// differently, so they stay in the file and out of the list; they stand behind the others.
/// </summary>
int DebriefScreenClass::Fame_Rows(void) const
{
	return((int)std::count_if(Fame.begin(), Fame.end(), [](FameRowType const & row) {return(row.Mission[0] != '\0');}));
}


void DebriefScreenClass::Render_Fame(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	int const rows = Fame_Rows();
	if (rows == 0) return;
	DebriefThemeType const & theme = Theme_Of();
	Panel(canvas, x, y, w, h);
	float const top = Panel_Head(canvas, x, y, w, "TOP", "BEST EFFICIENCY", theme.Accent);

	std::set<std::string> players;
	for (int index = 0; index < rows; index++) players.insert(Fame[index].Entry.Name);
	float const playerw = players.size() > 1 ? 420.0f : 0.0f;
	float const scorew = 140.0f;
	float const namex = x + 72.0f;
	float const right = x + w - 32.0f;
	float const size = 26.0f;
	float const rowh = (y + h - 16.0f - top) / rows;
	for (int index = 0; index < rows; index++) {
		FameRowType const & row = Fame[index];
		bool const nod = row.Entry.Side == SIDE_NOD;
		float const cy = top + index * rowh;
		bool const mine = index == FameEntry;
		if (mine) {
			canvas.Fill(x + 2.0f, cy, w - 4.0f, rowh - 4.0f, theme.Accent, 40);
			canvas.Fill(x + 2.0f, cy, 8.0f, rowh - 4.0f, theme.Accent);
		}
		unsigned const ink = mine ? SHELL_WHITE : SHELL_SOFT;
		float const mid = cy + (rowh - 4.0f) / 2.0f;
		float const ty = mid - size * 0.62f;
		canvas.Fill(x + 32.0f, mid - 8.0f, 16.0f, 16.0f, nod ? SHELL_RED : SHELL_AMBER);
		Marquee(canvas, namex, ty, right - scorew - playerw - 24.0f - namex, Shell_From_Ansi(row.Mission).c_str(), SHELL_FONT_BODY_BOLD, size, ink);
		if (playerw > 0.0f) {
			Marquee(canvas, right - scorew - playerw, ty, playerw - 24.0f, Shell_From_Ansi(row.Entry.Name).c_str(), SHELL_FONT_BODY, size, SHELL_MUTED);
		}
		canvas.Text(right, ty, (std::to_string(std::min(row.Entry.Score, 100)) + "%").c_str(), SHELL_FONT_BODY_BOLD, size, ink, SHELL_ALIGN_RIGHT);
	}
}

}


int Shell_Debrief_Screen(bool won)
{
	if (!Shell_Dialogs_Available() || HiddenSurface == nullptr || HiddenSurface->Get_Width() <= 640 || Scen == nullptr || PlayerPtr == nullptr) {
		return(SHELL_DEBRIEF_NONE);
	}

	// The old screen played the score theme over a won mission's results.
	bool music = false;
	if (won) {
		ThemeType score = Theme.Playlist_Theme("SCORE");
		if (score != THEME_NONE) {
			Theme.Stop();
			Theme.Play_Song(score);
			music = true;
		}
	}

	Shell_Mark_Transition("mission end");
	int result = DEBRIEF_CONTINUE;
	{
		DebriefScreenClass screen(won);
		result = screen.Run();
		// Movies, the map, the briefing of a retry, the load list or the main menu come next: each takes the screen
		// from a 16-bit frame.
		screen.Leave_Holotable();
	}

	if (music) {
		Theme.Stop(true);
		Theme.Queue_Song(THEME_NONE);
	}

	switch (result) {
		case DEBRIEF_RETRY: return(SHELL_DEBRIEF_RETRY);
		case DEBRIEF_MENU: return(SHELL_DEBRIEF_MENU);
		case DEBRIEF_LOAD: return(SHELL_DEBRIEF_LOAD);
	}
	return(won ? SHELL_DEBRIEF_CONTINUE : SHELL_DEBRIEF_MENU);
}
