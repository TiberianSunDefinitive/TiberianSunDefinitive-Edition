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


// How the debrief is dressed for each side, in the briefing's terms: GDI's report goes back
// up EVA's uplink, Nod's to CABAL.
struct DebriefThemeType
{
	unsigned Accent;
	unsigned Hostile;
	char const * Side;
	char const * Logo;
	char const * Title;
	char const * Source;
	char const * Won;
	char const * Lost;
	char const * Friendly;
	char const * Enemy;
	char const * Logged;
};

DebriefThemeType const _Themes[2] = {
	{SHELL_AMBER, SHELL_RED, "GDI", "GDI.PNG", "MISSION DEBRIEF", "GDI COMMAND " SHELL_DOT " EVA UPLINK",
		"MISSION ACCOMPLISHED", "MISSION FAILED", "GDI FORCES", "HOSTILE FORCES", "DEBRIEF LOGGED WITH GDI COMMAND"},
	{SHELL_RED, SHELL_AMBER, "NOD", "NOD.PNG", "MISSION REPORT", "BROTHERHOOD OF NOD " SHELL_DOT " CABAL RELAY",
		"DIRECTIVE FULFILLED", "DIRECTIVE FAILED", "FORCES OF NOD", "HOSTILE FORCES", "REPORT TRANSMITTED TO CABAL"},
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


// Hours, minutes and seconds, as the old screen printed the mission time.
std::string Clock(int seconds)
{
	seconds = std::clamp(seconds, 0, 359999);
	char text[32];
	snprintf(text, sizeof(text), "%02d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60);
	return(text);
}


std::string Short_Clock(int seconds)
{
	char text[32];
	if (seconds >= 3600) {
		snprintf(text, sizeof(text), "%d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60);
	} else {
		snprintf(text, sizeof(text), "%02d:%02d", seconds / 60, seconds % 60);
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
				holo.Add_Spinning_Emblem(15, !GDI, BannerSpinX, BannerSpinY, BannerSpinSize, true, Won ? 1.0f : 0.65f);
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
		int Mission;
		std::string Name;
		std::string Campaign;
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

		FameType Fame[FAME_NAMES];
		int FameEntry;

		DWORD Opened;
		DWORD Seen = 0;		// the clock of the last Tick (test-only Poll reads it, no clock read of its own)
};


DebriefScreenClass::DebriefScreenClass(bool won) :
	Won(won),
	CanLoad(!won && Session.Type == GAME_NORMAL && LoadOptionsClass().Files_Present()),
	GDI(Scen == nullptr || Scen->IsGDI),
	Theme(_Themes[GDI ? 0 : 1]),
	Seconds(Scen != nullptr ? (int)(Scen->ElapsedTimer.Value() / TIMER_SECOND) : 0),
	Mission(Scen != nullptr ? std::max(Scen->Scenario, 1) : 1),
	Name(),
	Campaign(),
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
	FameEntry(-1),
	Opened(GetTickCount())
{
	memset(Fame, 0, sizeof(Fame));

	if (Scen != nullptr && Scen->ScorePlayerColor.has_value()) {
		Theme.Accent = Pack_Shell_Color(*Scen->ScorePlayerColor);
	}
	if (Scen != nullptr && Scen->ScoreEnemyColor.has_value()) {
		Theme.Hostile = Pack_Shell_Color(*Scen->ScoreEnemyColor);
	}

	if (Scen != nullptr && Scen->Description[0] != '\0') {
		Name = Shell_Upper(Shell_From_Ansi(Scen->Description).c_str());
	} else if (Scen != nullptr) {
		Name = Shell_Upper(Scen->ScenarioName);
	}
	if (Scen != nullptr && Scen->Campaign != CAMPAIGN_NONE && (int)Scen->Campaign < Campaigns.Count() && Campaigns[Scen->Campaign] != nullptr) {
		Campaign = Shell_Upper(Shell_From_Ansi(Campaigns[Scen->Campaign]->Description).c_str());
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
/// are reckoned exactly as the old score screen reckoned them; the rest come from the houses'
/// own tallies and the score watcher.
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
	Retained = funds > 0 ? (float)Credits / (float)funds : 0.0f;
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
	MirrorRowType ubuilt = {"NEW UNITS", 0, 0};
	MirrorRowType ukilled = {"UNITS KILLED", 0, 0};
	MirrorRowType ulost = {"UNITS LOST", 0, 0};
	MirrorRowType sbuilt = {"NEW STRUCTURES", 0, 0};
	MirrorRowType skilled = {"STRUCT DESTROYED", 0, 0};
	MirrorRowType slost = {"STRUCT LOST", 0, 0};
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
		// The outcome closes the log, in sentence case like the other moments.
		std::string outcome = Won ? Theme_Of().Won : Theme_Of().Lost;
		for (size_t at = 1; at < outcome.size(); at++) {
			outcome[at] = (char)tolower((unsigned char)outcome[at]);
		}
		if (Won && Cheats::Match_Unrated()) {
			outcome += " " SHELL_EN_DASH " unrated, cheats used";
		}
		Moments.push_back({Seconds, (int)PlayerPtr->HeapID, outcome});
		MomentFriendly.push_back(true);
	}
}


/// <summary>
/// Reads the best scores the old screen keeps. A won mission takes its place among them under
/// the player's profile name, by the old screen's rule, and the list is written back.
/// </summary>
void DebriefScreenClass::Hall_Of_Fame(void)
{
	static_assert(sizeof(FameType) == FAME_NAME_LENGTH + 3 * sizeof(int), "The best scores file layout has changed.");

	CCFileClass file(FAME_FILE_NAME);
	if (file.Is_Available()) {
		file.Read(Fame, sizeof(Fame));
		file.Close();
	}
	for (FameType & entry : Fame) {
		entry.Name[FAME_NAME_LENGTH - 1] = '\0';
	}
	// A match that used cheats is unrated and takes no place (cheats.h).
	if (!Won || PlayerPtr == nullptr || Cheats::Match_Unrated()) return;

	int total = Efficiency;
	if (Fame[FAME_NAMES - 1].Score >= total) {
		Fame[FAME_NAMES - 1].Score = 0;
	}
	for (int index = 0; index < FAME_NAMES; index++) {
		if (total > Fame[index].Score) {
			for (int move = FAME_NAMES - 1; move > index; move--) {
				Fame[move] = Fame[move - 1];
			}
			memset(&Fame[index], 0, sizeof(Fame[index]));
			std::string name = Profiles.Name().empty() ? std::string("COMMANDER") : Profiles.Name();
			strncpy(Fame[index].Name, name.c_str(), FAME_NAME_LENGTH - 1);
			Fame[index].Score = total;
			Fame[index].Level = Scen->Scenario;
			Fame[index].Side = PlayerPtr->Class->Side;
			FameEntry = index;
			break;
		}
	}

	if (file.Open(FAME_FILE_NAME, FileClass::WRITE)) {
		file.Write(Fame, sizeof(Fame));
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

	std::vector<ShellTileType> tiles = {
		{"SIDE", theme.Side, theme.Accent, SHELL_BLACK},
		{"DIFFICULTY", Difficulty.empty() ? std::string(SHELL_EN_DASH) : Difficulty, SHELL_WHITE, SHELL_BLACK},
		{"MISSION TIME", Clock(Seconds), SHELL_WHITE, SHELL_BLACK},
		{"RESULT", Won ? std::string("SUCCESS") : std::string("FAILED"), Won ? SHELL_GREEN : SHELL_RED, SHELL_BLACK, Won ? SHELL_ICON_ONLINE : SHELL_ICON_WARNING},
	};
	char number[16];
	snprintf(number, sizeof(number), "MSN %02d", Mission);
	std::string code = std::string(theme.Side) + " " + number + " " SHELL_DOT " " + Name;
	Header(canvas, theme.Title, code.c_str(), tiles);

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

	float graphh = 620.0f;
	float fameh = 470.0f;
	Render_Graph(canvas, rx, top, rw, graphh);
	std::vector<std::string> const earned = Achievements_Match_Earned();
	float const earnedh = earned.empty() ? 0.0f : 150.0f + 24.0f;
	Render_Moments(canvas, rx, top + graphh + 24.0f, rw, bottom - top - graphh - fameh - 48.0f - earnedh);
	Shell_Draw_Earned_Panel(canvas, rx, bottom - fameh - 24.0f - 150.0f, rw, 150.0f, earned);
	Render_Fame(canvas, rx, bottom - fameh, rw, fameh);

	// The way on.
	float buttons = Won ? 436.0f : (CanLoad ? 300.0f + 24.0f : 0.0f) + 300.0f + 24.0f + 436.0f;
	float bw = SHELL_CONTENT_W - buttons - 24.0f;
	Panel(canvas, SHELL_MARGIN, SHELL_FOOT_Y, bw, SHELL_FOOT_H);
	Icon(canvas, SHELL_ICON_ONLINE, SHELL_MARGIN + 50.0f, SHELL_FOOT_Y + SHELL_FOOT_H / 2.0f, 15.0f, theme.Accent);
	std::string status = std::string(theme.Logged) + " " SHELL_DOT " " + (Won ? "PRESS ENTER TO CONTINUE" : (CanLoad ? "ENTER RETRIES THE MISSION, L LOADS A SAVE" : "PRESS ENTER TO RETRY THE MISSION"));
	Marquee(canvas, SHELL_MARGIN + 86.0f, SHELL_FOOT_Y + 40.0f, bw - 118.0f, status.c_str(), SHELL_FONT_MONO, 22.0f, SHELL_SOFT, 0.14f);
	float bx = SHELL_MARGIN + bw + 24.0f;
	if (Won) {
		Button(canvas, bx, SHELL_FOOT_Y, 436.0f, SHELL_FOOT_H, "CONTINUE", DEBRIEF_CONTINUE, 0, true);
	} else {
		Button(canvas, bx, SHELL_FOOT_Y, 300.0f, SHELL_FOOT_H, "MAIN MENU", DEBRIEF_MENU, 0, false);
		if (CanLoad) {
			bx += 324.0f;
			Button(canvas, bx, SHELL_FOOT_Y, 300.0f, SHELL_FOOT_H, "LOAD GAME", DEBRIEF_LOAD, 0, false);
		}
		Button(canvas, bx + 324.0f, SHELL_FOOT_Y, 436.0f, SHELL_FOOT_H, "RETRY MISSION", DEBRIEF_RETRY, 0, true);
	}
}


// The outcome, large, in the side's colour when the mission was won.
void DebriefScreenClass::Render_Banner(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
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
	std::string source = theme.Source;
	if (!Campaign.empty()) source += " " SHELL_DOT " " + Campaign;
	if (Cheats::Match_Unrated()) source += " " SHELL_DOT " UNRATED: CHEATS WERE USED";
	Marquee(canvas, tx, y + 32.0f, tw, source.c_str(), SHELL_FONT_MONO, 22.0f, (Won && !holo) ? SHELL_BLACK : theme.Accent, 0.16f);
	Marquee(canvas, tx, y + 84.0f, tw, Won ? theme.Won : theme.Lost, SHELL_FONT_DISPLAY, 88.0f, ink, 0.1f);
	char number[16];
	snprintf(number, sizeof(number), "MSN %02d", Mission);
	float nw = canvas.Text(tx, y + h - 72.0f, number, SHELL_FONT_MONO, 26.0f, ink, SHELL_ALIGN_LEFT, 0.14f);
	Marquee(canvas, tx + nw + 32.0f, y + h - 78.0f, tw - nw - 32.0f, Name.c_str(), SHELL_FONT_DISPLAY, 34.0f, ink, 0.06f);
}


// The old screen's headline: the efficiency rating, with the two halves it is made of.
void DebriefScreenClass::Render_Efficiency(ShellCanvasClass & canvas, float x, float y, float w, float h, float grow)
{
	DebriefThemeType const & theme = Theme_Of();
	Panel(canvas, x, y, w, h);
	float ty = Panel_Head(canvas, x, y, w, "EFF", "MISSION EFFICIENCY", theme.Accent);

	char percent[16];
	snprintf(percent, sizeof(percent), "%d%%", (int)(Efficiency * grow + 0.5f));
	Digits(canvas, x + 40.0f, ty + 36.0f, percent, SHELL_FONT_DISPLAY, 120.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.04f);
	char const * rating = Efficiency >= 90 ? "OUTSTANDING" : (Efficiency >= 70 ? "COMMENDABLE" : (Efficiency >= 40 ? "ADEQUATE" : "COSTLY"));
	canvas.Text(x + w - 40.0f, ty + 56.0f, rating, SHELL_FONT_MONO, 22.0f, theme.Accent, SHELL_ALIGN_RIGHT, 0.16f);

	struct { char const * Label; float Value; } parts[] = {
		{"FORCES PRESERVED", Preserved},
		{"FUNDS RETAINED", Retained},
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
	float ty = Panel_Head(canvas, x, y, w, "CR", "ECONOMY", SHELL_TIBERIUM);

	canvas.Text(x + 40.0f, ty + 28.0f, "CREDITS REMAINING", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
	Digits(canvas, x + 40.0f, ty + 64.0f, Number((long)(Credits * grow)).c_str(), SHELL_FONT_HUD_NUM, 84.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.04f);

	struct { char const * Label; long Value; } lines[] = {
		{"STARTING FUNDS", Initial},
		{"CREDITS HARVESTED", Harvested},
		{"CREDITS SPENT", Spent},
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
	float ty = Panel_Head(canvas, x, y, w, "CAS", "FORCES AND CASUALTIES", theme.Accent);

	float mid = 360.0f;
	float col = (w - mid) / 2.0f;
	float lx = x + col;
	float rx = x + col + mid;

	float headh = 76.0f;
	canvas.Fill(lx - 32.0f - 12.0f, ty + 24.0f, 12.0f, 28.0f, theme.Accent);
	canvas.Text(lx - 32.0f - 36.0f, ty + 22.0f, theme.Friendly, SHELL_FONT_DISPLAY, 28.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT, 0.06f);
	canvas.Text(x + col + mid / 2.0f, ty + 26.0f, "VS", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.2f);
	canvas.Fill(rx + 32.0f, ty + 24.0f, 12.0f, 28.0f, theme.Hostile);
	canvas.Text(rx + 32.0f + 36.0f, ty + 22.0f, theme.Enemy, SHELL_FONT_DISPLAY, 28.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.06f);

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
	Panel_Head(canvas, x, y, w, "ARMY VALUE", "", SHELL_BLUE);

	// The key, right-aligned in the head.
	float kx = x + w - 28.0f;
	float tw = canvas.Text(kx, y + 22.0f, "HOSTILE", SHELL_FONT_MONO, 22.0f, SHELL_SOFT, SHELL_ALIGN_RIGHT);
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
		snprintf(text, sizeof(text), "T+%d", m);
		canvas.Text(gx + gw * (m * 60.0f / span), gy + gh + 30.0f, text, SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_CENTER);
	}

	if (Times.size() < 2) {
		canvas.Text(gx + gw / 2.0f, gy + gh / 2.0f - 16.0f, "NOT ENOUGH OF THE MISSION WAS SEEN", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.12f);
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

	if (Moments.empty()) {
		canvas.Text(x + 32.0f, top + 40.0f, "NOTHING OF NOTE WAS RECORDED", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
		return;
	}

	// The most recent moments that fit, oldest first.
	float rowh = 60.0f;
	int fit = std::max(1, (int)((y + h - top - 24.0f) / rowh));
	int first = std::max(0, (int)Moments.size() - fit);
	float my = top + 20.0f;
	for (int index = first; index < (int)Moments.size(); index++) {
		ShellScoreMomentType const & moment = Moments[index];
		unsigned color = moment.House < 0 ? SHELL_MUTED : (MomentFriendly[index] ? theme.Accent : theme.Hostile);
		canvas.Text(x + 32.0f, my + 12.0f, ("T+" + Short_Clock(moment.Seconds)).c_str(), SHELL_FONT_HUD_NUM, 26.0f, SHELL_WHITE, SHELL_ALIGN_LEFT);
		canvas.Fill(x + 212.0f, my + 20.0f, 20.0f, 20.0f, color);
		Marquee(canvas, x + 260.0f, my + 10.0f, w - 292.0f, moment.Text.c_str(), SHELL_FONT_BODY, 28.0f, SHELL_WHITE);
		my += rowh;
	}
}


// The best efficiency ratings, kept across missions the way the old screen kept them.
void DebriefScreenClass::Render_Fame(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	DebriefThemeType const & theme = Theme_Of();
	Panel(canvas, x, y, w, h);
	float top = Panel_Head(canvas, x, y, w, "TOP", "BEST SCORES", theme.Accent);

	float rowh = (y + h - 16.0f - top - 12.0f) / FAME_NAMES;
	float ry = top + 12.0f;
	bool any = false;
	for (int index = 0; index < FAME_NAMES; index++) {
		FameType const & entry = Fame[index];
		if (entry.Score <= 0) continue;
		any = true;
		float cy = ry + index * rowh;
		bool mine = index == FameEntry;
		if (mine) {
			canvas.Fill(x + 2.0f, cy, w - 4.0f, rowh - 4.0f, theme.Accent, 40);
			canvas.Fill(x + 2.0f, cy, 8.0f, rowh - 4.0f, theme.Accent);
		}
		unsigned ink = mine ? SHELL_WHITE : SHELL_SOFT;
		float ty = cy + rowh / 2.0f - 16.0f;
		char rank[8];
		snprintf(rank, sizeof(rank), "%02d", index + 1);
		canvas.Text(x + 32.0f, ty, rank, SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT);
		unsigned side = entry.Side == SIDE_NOD ? SHELL_RED : SHELL_AMBER;
		canvas.Fill(x + 100.0f, cy + rowh / 2.0f - 8.0f, 16.0f, 16.0f, side);
		std::string name = entry.Name[0] != '\0' ? Shell_From_Ansi(entry.Name) : std::string(SHELL_EN_DASH);
		Marquee(canvas, x + 140.0f, ty, w - 140.0f - 360.0f, name.c_str(), SHELL_FONT_BODY_BOLD, 26.0f, ink);
		char level[16];
		snprintf(level, sizeof(level), "MSN %02d", entry.Level);
		canvas.Text(x + w - 200.0f, ty, level, SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.1f);
		char score[16];
		snprintf(score, sizeof(score), "%d%%", entry.Score);
		canvas.Text(x + w - 32.0f, ty - 2.0f, score, SHELL_FONT_MONO, 26.0f, ink, SHELL_ALIGN_RIGHT);
	}
	if (!any) {
		canvas.Text(x + 32.0f, top + 40.0f, "NO SCORES RECORDED YET", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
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
		ThemeType score = Theme.From_Name("SCORE");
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
