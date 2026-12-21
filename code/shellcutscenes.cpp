/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "shellcutscenes.h"

#include "_keyboar.h"
#include "_rules.h"
#include "addon.h"
#include "campaign.h"
#include "captions.h"
#include "ccfile.h"
#include "ccini.h"
#include "cutscenearchive.h"
#include "dbgprint.h"
#include "globals.h"
#include "goptions.h"
#include "gscreen.h"
#include "init.h"
#include "intro.h"
#include "keyboard.h"
#include "movie.h"
#include "movies.h"
#include "moviestill.h"
#include "mp4movie.h"
#include "msgloop.h"
#include "profile.h"
#include "shelldraw.h"
#include "shellholo.h"
#include "shellmenu.h"
#include "shellmissions.h"
#include "shellscreen.h"
#include "taction.hh"
#include "theme.h"
#include "tmission.hh"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace {

using namespace CutsceneArchive;

enum CutscenesHitType {
	HIT_BACK = 1,
	HIT_TAB,
	HIT_ROW,
	HIT_LIST,
	HIT_PLAY
};

struct CampaignTabType
{
	char const * Name;		// The campaign's name in BATTLE*.INI.
	char const * Label;
	bool Nod;
};

CampaignTabType const _Tabs[] = {
	{"GDI1", "TIBERIAN SUN " SHELL_DOT " GDI", false},
	{"NOD1", "TIBERIAN SUN " SHELL_DOT " NOD", true},
	{"GDIFS", "FIRESTORM " SHELL_DOT " GDI", false},
	{"NODFS", "FIRESTORM " SHELL_DOT " NOD", true},
};
int const TAB_COUNT = (int)(sizeof(_Tabs) / sizeof(_Tabs[0]));

struct MovieFactsType
{
	bool Available = false;	// A VQA or its MP4 replacement is installed.
	bool Restored = false;	// The MP4 replacement plays in place of the VQA.
	bool Captions = false;
	int Seconds = 0;
};

// What a map names and what is installed do not change while the game runs: each is read once,
// on the archive's first opening, and only the profile's record is read after that.
std::map<std::string, std::vector<MovieRefType>> _MapMovies;
std::map<std::string, MovieFactsType> _MovieFacts;
bool _Scanned = false;


struct RowType
{
	bool Heading = false;
	int Mission = -1;
	int Entry = -1;
};

struct ArchiveType
{
	int Campaign = -1;
	bool Installed = false;
	std::vector<ShellMissionStandingType> Missions;
	std::vector<EntryType> Entries;
	std::vector<MovieFactsType> Facts;
	std::vector<RowType> Rows;
	int Open = 0;
	double ScanMs = 0.0;
};


// The length of a VQA from its header: frames over frames per second.
int Movie_Seconds(std::string const & file)
{
	CCFileClass vqa(file.c_str());
	if (!vqa.Is_Available()) return(0);
	unsigned char head[40] = {};
	if (!vqa.Open() || vqa.Read(head, sizeof(head)) != (int)sizeof(head)) {
		vqa.Close();
		return(0);
	}
	vqa.Close();
	if (memcmp(head, "FORM", 4) != 0 || memcmp(head + 8, "WVQA", 4) != 0 || memcmp(head + 12, "VQHD", 4) != 0) return(0);
	int const frames = head[24] | (head[25] << 8);
	int const fps = head[32];
	return(fps > 0 ? (frames + fps / 2) / fps : 0);
}


void Add_Movie(std::vector<MovieRefType> & movies, VQType movie, RoleType role)
{
	if (movie != VQ_NONE && (int)movie >= 0 && (int)movie < Movies.Count() && Movies[movie] != nullptr) {
		std::string name = Movies[movie];
		for (char & ch : name) ch = (char)toupper((unsigned char)ch);
		movies.push_back({name, role});
	}
}


// Every movie a mission's map names: its [Basic] movies, its triggers' and its team scripts'.
std::vector<MovieRefType> Scan_Map(std::string const & map, int campaign, bool first)
{
	std::vector<MovieRefType> movies;
	CCFileClass file((map + ".MAP").c_str());
	CCINIClass ini;
	if (!file.Is_Available() || !ini.Load(file, false)) {
		return(movies);
	}

	bool const ending = ini.Get_Bool("Basic", "EndOfGame", false);
	struct {
		char const * Key;
		RoleType Role;
	} const basic[] = {
		{"Intro", ROLE_INTRO}, {"Brief", ROLE_BRIEFING}, {"Action", ROLE_OPENING},
		{"Win", ending ? ROLE_ENDING : ROLE_VICTORY}, {"Lose", ROLE_DEFEAT},
		{"PostScore", ending ? ROLE_ENDING : ROLE_AFTERMATH}, {"PreMapSelect", ROLE_NEXT_BRIEFING},
	};
	// The defeat movies are read but not listed (an open question to the owner).
	for (auto const & entry : basic) {
		if (entry.Role == ROLE_DEFEAT) continue;
		Add_Movie(movies, ini.Get_VQType("Basic", entry.Key, VQ_NONE), entry.Role);
	}

	// A Tiberian Sun campaign opens on its side's intro, which its first map does not name.
	if (first && campaign >= 0 && campaign < Campaigns.Count() && Campaigns[campaign] != nullptr && Campaigns[campaign]->CDNumber < 2
		&& ini.Get_VQType("Basic", "Intro", VQ_NONE) == VQ_NONE && ini.Get_VQType("Basic", "Brief", VQ_NONE) == VQ_NONE) {
		std::string name = Side_Intro(Campaigns[campaign]->CDNumber);
		movies.push_back({name.substr(0, name.find('.')), ROLE_INTRO});
	}
	if (ending && campaign >= 0 && campaign < Campaigns.Count() && Campaigns[campaign] != nullptr) {
		Add_Movie(movies, Campaigns[campaign]->FinalMovie, ROLE_ENDING);
	}

	static char line[8192];
	int const actions = ini.Entry_Count("Actions");
	for (int index = 0; index < actions; index++) {
		char const * id = ini.Get_Entry("Actions", index);
		if (id == nullptr || !ini.Get_String("Actions", id, "", line, sizeof(line))) continue;
		for (auto const & [movie, full] : Actions_Movies(line, TACTION_PLAY_MOVIE, TACTION_PLAY_INGAME_MOVIE)) {
			Add_Movie(movies, (VQType)movie, full ? ROLE_SCRIPTED : ROLE_TRANSMISSION);
		}
	}

	int const scripts = ini.Entry_Count("ScriptTypes");
	for (int index = 0; index < scripts; index++) {
		char script[64] = "";
		if (!ini.Get_String("ScriptTypes", ini.Get_Entry("ScriptTypes", index), "", script, sizeof(script))) continue;
		int const steps = ini.Entry_Count(script);
		for (int step = 0; step < steps; step++) {
			char const * key = ini.Get_Entry(script, step);
			if (key == nullptr || !isdigit((unsigned char)key[0])) continue;
			if (!ini.Get_String(script, key, "", line, sizeof(line))) continue;
			int const movie = Script_Movie(line, TMISSION_PLAY_MOVIE);
			if (movie >= 0) Add_Movie(movies, (VQType)movie, ROLE_SCRIPTED);
		}
	}
	return(movies);
}


ArchiveType Build_Archive(int tab)
{
	ArchiveType archive;
	LARGE_INTEGER frequency, t0, t1;
	QueryPerformanceFrequency(&frequency);
	QueryPerformanceCounter(&t0);

	if (Campaigns.Count() == 0) {
		Init_Campaigns();
	}
	archive.Campaign = (int)CampaignClass::From_Name(_Tabs[tab].Name);
	archive.Installed = archive.Campaign != (int)CAMPAIGN_NONE && (tab < 2 || Addon_Installed(ADDON_FIRESTORM));
	if (!archive.Installed) {
		return(archive);
	}

	archive.Missions = Shell_Campaign_Standing(archive.Campaign);
	std::vector<MissionMoviesType> missions;
	for (int index = 0; index < (int)archive.Missions.size(); index++) {
		MissionMoviesType mission;
		mission.Map = archive.Missions[index].Map;
		mission.Completed = archive.Missions[index].Completed;
		bool const first = archive.Missions[index].Number == 1;
		std::string const key = std::to_string(archive.Campaign) + ':' + mission.Map + (first ? ":1" : "");
		auto known = _MapMovies.find(key);
		if (known == _MapMovies.end()) {
			known = _MapMovies.emplace(key, Scan_Map(mission.Map, archive.Campaign, first)).first;
		}
		mission.Movies = known->second;
		missions.push_back(mission);
	}
	archive.Entries = Build(missions);

	int last = -1;
	for (int index = 0; index < (int)archive.Entries.size(); index++) {
		EntryType const & entry = archive.Entries[index];
		auto known = _MovieFacts.find(entry.Name);
		if (known == _MovieFacts.end()) {
			std::string const file = entry.Name + ".VQA";
			MovieFactsType facts;
			facts.Restored = Mp4Movie_Available(file.c_str());
			facts.Available = facts.Restored || CCFileClass(file.c_str()).Is_Available();
			facts.Captions = Caption_Track_For_Movie(file.c_str()) != nullptr;
			facts.Seconds = Movie_Seconds(file);
			known = _MovieFacts.emplace(entry.Name, facts).first;
		}
		MovieFactsType const & facts = known->second;
		archive.Facts.push_back(facts);
		if (entry.Open) archive.Open++;

		if (entry.Mission != last) {
			archive.Rows.push_back({true, entry.Mission, -1});
			last = entry.Mission;
		}
		archive.Rows.push_back({false, entry.Mission, index});
	}

	QueryPerformanceCounter(&t1);
	archive.ScanMs = (t1.QuadPart - t0.QuadPart) * 1000.0 / frequency.QuadPart;
	DebugString("[CUTSCENES] %s: %d missions, %d entries, %d open, scan %.1f ms\n", _Tabs[tab].Name, (int)archive.Missions.size(),
		(int)archive.Entries.size(), archive.Open, archive.ScanMs);
	return(archive);
}


std::string Clock(int seconds)
{
	char text[16];
	if (seconds <= 0) return(SHELL_EN_DASH);
	snprintf(text, sizeof(text), "%d:%02d", seconds / 60, seconds % 60);
	return(text);
}


class CutscenesScreenClass : public ShellScreenClass
{
	public:
		explicit CutscenesScreenClass(int campaign) :
			Archives(TAB_COUNT),
			Wanted(campaign),
			Loading(true),
			Tab(0),
			Selected(-1),
			Scroll(0),
			Visible(1),
			KeepInView(false),
			StillFor(-1),
			StillWidth(0),
			StillHeight(0)
		{
			// Opened from the holotable menu, it is drawn on the holotable (queue/w2/holopages-2520.md, part 2).
			Use_Holotable();
		}

		void Load(void);
		bool Is_Loaded(void) const {return(!Loading);}
		void Show_Tab(int tab);
		bool Play_Selected(void);
		bool Select_Named(char const * name);
		virtual void Holo_Frame(double dt) override
		{
			if (!Holo_Page()) return;
			HoloShellClass & holo = HoloShellClass::Get();
			holo.Set_Pointer(MouseX, MouseY);
			holo.Fill_Studio_Backdrop(dt, HOLO_VIEW_EARTH, Holo_Page_Theme(), 0.48f);
			holo.Add_Page();
			PageMarquees.Pass();
		}
		double Time_Render(int width, int height, int count);
		int Open_Count(void) const {int open = 0; for (ArchiveType const & a : Archives) open += a.Open; return(open);}
		int Total_Count(void) const {int total = 0; for (ArchiveType const & a : Archives) total += (int)a.Entries.size(); return(total);}
		ArchiveType const & Archive(int tab) const {return(Archives[tab]);}

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual void Wheel(int id, int arg, int steps) override;
		virtual int Abandoned(void) override {return(0);}
		virtual bool Header_Nod(void) const override {return(_Tabs[Tab].Nod);}
		// A page about a side: the campaign of the tab in view sets the scheme on the holotable.
		virtual ShellThemeMode Holo_Page_Theme(void) const override {return(_Tabs[Tab].Nod ? SHELL_THEME_NOD : SHELL_THEME_GDI);}
		virtual bool Holo_Page_Nod(void) const override {return(_Tabs[Tab].Nod);}

	private:
		void Select(int row);
		void Move(int direction);
		void Find_Still(void);
		void Render_Tabs(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_List(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Detail(ShellCanvasClass & canvas, float x, float y, float w, float h);

		std::vector<ArchiveType> Archives;
		int Wanted;
		bool Loading;		// The first opening in a session draws once before it reads the mission files.
		int Tab;
		int Selected;
		int Scroll;
		int Visible;
		bool KeepInView;	// Bring the selected row, and its mission's heading, into view at the next draw.

		int StillFor;
		std::vector<uint32_t> StillPixels;
		int StillWidth;
		int StillHeight;
};


void CutscenesScreenClass::Load(void)
{
	Tab = 0;
	for (int tab = 0; tab < TAB_COUNT; tab++) {
		Archives[tab] = Build_Archive(tab);
		if (Archives[tab].Installed && Archives[tab].Campaign == Wanted && Wanted >= 0) Tab = tab;
	}
	_Scanned = true;
	Loading = false;
	Show_Tab(Tab);
	Dirty = true;
}


void CutscenesScreenClass::Show_Tab(int tab)
{
	if (tab < 0 || tab >= TAB_COUNT || !Archives[tab].Installed) return;
	Tab = tab;
	Selected = -1;
	Scroll = 0;
	StillFor = -2;
	ArchiveType const & archive = Archives[Tab];
	// The list opens on the first open cutscene, or on the first entry when none is open.
	for (int row = 0; row < (int)archive.Rows.size() && Selected < 0; row++) {
		if (!archive.Rows[row].Heading && archive.Entries[archive.Rows[row].Entry].Open) Select(row);
	}
	for (int row = 0; row < (int)archive.Rows.size() && Selected < 0; row++) {
		if (!archive.Rows[row].Heading) Select(row);
	}
}


void CutscenesScreenClass::Select(int row)
{
	ArchiveType const & archive = Archives[Tab];
	if (row < 0 || row >= (int)archive.Rows.size() || archive.Rows[row].Heading) return;
	Selected = row;
	KeepInView = true;
}


void CutscenesScreenClass::Move(int direction)
{
	ArchiveType const & archive = Archives[Tab];
	for (int row = Selected + direction; row >= 0 && row < (int)archive.Rows.size(); row += direction) {
		if (!archive.Rows[row].Heading) {
			Select(row);
			return;
		}
	}
}


bool CutscenesScreenClass::Select_Named(char const * name)
{
	for (int tab = 0; tab < TAB_COUNT; tab++) {
		ArchiveType const & archive = Archives[tab];
		for (int row = 0; row < (int)archive.Rows.size(); row++) {
			if (!archive.Rows[row].Heading && _stricmp(archive.Entries[archive.Rows[row].Entry].Name.c_str(), name) == 0) {
				Show_Tab(tab);
				Select(row);
				return(true);
			}
		}
	}
	return(false);
}


void CutscenesScreenClass::Find_Still(void)
{
	if (StillFor == Selected) return;
	StillFor = Selected;
	StillPixels.clear();
	StillWidth = StillHeight = 0;
	ArchiveType const & archive = Archives[Tab];
	if (Selected < 0) return;
	EntryType const & entry = archive.Entries[archive.Rows[Selected].Entry];
	if (!entry.Open) return;
	if (!Movie_Still_Get((entry.Name + ".VQA").c_str(), StillPixels, StillWidth, StillHeight) || StillWidth <= 0 || StillHeight <= 0) {
		StillPixels.clear();
		StillWidth = StillHeight = 0;
	}
}


/// <summary>
/// Plays the cutscene in focus full screen, with captions as in play, the music held while it runs.
/// </summary>
bool CutscenesScreenClass::Play_Selected(void)
{
	ArchiveType const & archive = Archives[Tab];
	if (Selected < 0) return(false);
	EntryType const & entry = archive.Entries[archive.Rows[Selected].Entry];
	MovieFactsType const & facts = archive.Facts[archive.Rows[Selected].Entry];
	if (!entry.Open || !facts.Available) return(false);

	std::string const file = entry.Name + ".VQA";
	DebugString("[CUTSCENES] play %s (%s, %s)\n", file.c_str(), Role_Label(entry.Role), facts.Restored ? "restored MP4" : "VQA");
	// The movie log tells the next briefing what was watched on the way to it; a movie seen here
	// was not, so the log is put back as it was.
	std::vector<std::string> const log = Movie_Log();
	ThemeType const theme = Theme.What_Is_Playing();
	Theme.Stop();
	// On the holotable the page's frame goes to the 16-bit surface first, which the movie plays on; the page takes the
	// holotable back when it runs again.
	if (Holo_Page()) Shell_Holo_Hand_Over();
	// A transmission is smaller than the full-screen movies; here it is shown stretched as they are.
	Movie_Allow_Small(true);
	Play_Movie(file.c_str(), THEME_NONE, true, true, true);
	Movie_Allow_Small(false);
	Theme.Play_Song(theme);
	Movie_Log_Set(log);
	Keyboard->Clear();
	StillFor = -2;
	Dirty = true;
	return(true);
}


int CutscenesScreenClass::Click(int id, int arg, int direction)
{
	(void)direction;
	if (Loading && id != HIT_BACK) return(-1);
	switch (id) {
		case HIT_BACK:
			return(0);
		case HIT_TAB:
			Show_Tab(arg);
			return(-1);
		case HIT_ROW:
			if (arg == Selected) return(2);
			Select(arg);
			return(-1);
		case HIT_PLAY:
			return(2);
	}
	return(-1);
}


int CutscenesScreenClass::Key(int code, int)
{
	if (Loading && code != VK_ESCAPE && code != VK_BACK) return(-1);
	switch (code) {
		case VK_ESCAPE:
		case VK_BACK:
			return(0);
		case VK_UP:
			Move(-1);
			return(-1);
		case VK_DOWN:
			Move(1);
			return(-1);
		case VK_LEFT:
		case VK_RIGHT:
		case VK_TAB:
			for (int step = 1; step < TAB_COUNT; step++) {
				int const tab = (Tab + (code == VK_LEFT ? TAB_COUNT - step : step)) % TAB_COUNT;
				if (Archives[tab].Installed) {
					Show_Tab(tab);
					break;
				}
			}
			return(-1);
		case VK_RETURN:
		case 'P':
			return(2);
	}
	return(-1);
}


void CutscenesScreenClass::Wheel(int id, int, int steps)
{
	if (id == HIT_LIST || id == HIT_ROW) {
		Scroll = std::clamp(Scroll - steps, 0, std::max(0, (int)Archives[Tab].Rows.size() - Visible));
	}
}


void CutscenesScreenClass::Render_Tabs(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	float const gap = 16.0f;
	float const tabw = (w - gap * (TAB_COUNT - 1)) / TAB_COUNT;
	for (int tab = 0; tab < TAB_COUNT; tab++) {
		ArchiveType const & archive = Archives[tab];
		bool const on = tab == Tab;
		bool const usable = archive.Installed;
		bool const hover = usable && !on && Is_Hover(HIT_TAB, tab);
		float const tx = x + tab * (tabw + gap);
		ShellFocusInkType const mark = Shell_Open_Tab(canvas, tx, y, tabw, h, on, hover);
		canvas.Fill(tx, y, 8.0f, h, _Tabs[tab].Nod ? SHELL_RED : SHELL_AMBER, usable ? 255 : 90);
		unsigned const ink = on ? mark.Ink : (usable || Loading ? SHELL_WHITE : SHELL_RULE2);
		canvas.Text(tx + 36.0f, y + (h - 26.0f) / 2.0f - 2.0f, _Tabs[tab].Label, SHELL_FONT_MONO, 26.0f, ink, SHELL_ALIGN_LEFT, 0.14f);
		char count[32];
		if (Loading) {
			count[0] = '\0';
		} else if (usable) {
			snprintf(count, sizeof(count), "%d / %d", archive.Open, (int)archive.Entries.size());
		} else {
			snprintf(count, sizeof(count), "NOT INSTALLED");
		}
		canvas.Text(tx + tabw - 28.0f, y + (h - 26.0f) / 2.0f - 2.0f, count, SHELL_FONT_MONO, 26.0f, on ? mark.Ink : (usable ? SHELL_MUTED : SHELL_RULE2), SHELL_ALIGN_RIGHT);
		if (usable && !on) Hit(tx, y, tabw, h, HIT_TAB, tab);
	}
}


void CutscenesScreenClass::Render_List(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	ArchiveType const & archive = Archives[Tab];
	unsigned const bar = _Tabs[Tab].Nod ? SHELL_RED : SHELL_AMBER;
	Panel(canvas, x, y, w, h);
	float top = Panel_Head(canvas, x, y, w, "CUT", "CUTSCENES", bar);

	float const crole = x + 36.0f;
	float const cfeed = x + 560.0f;
	float const clen = x + w - 300.0f;
	float const ctag = x + w - 40.0f;
	canvas.Text(crole, top + 18.0f, "MISSION " SHELL_DOT " CUTSCENE", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	canvas.Text(cfeed, top + 18.0f, "FEED", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	canvas.Text(clen, top + 18.0f, "LENGTH", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
	canvas.Text(ctag, top + 18.0f, "CC " SHELL_DOT " SOURCE", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
	top += 58.0f;
	top += 6.0f;

	float const rowh = 72.0f;
	int const count = (int)archive.Rows.size();
	Visible = std::max(1, (int)((y + h - 8.0f - top) / rowh));
	if (KeepInView && Selected >= 0) {
		// The row above a mission's first entry is its heading, which comes into view with it.
		int const first = (Selected > 0 && archive.Rows[Selected - 1].Heading) ? Selected - 1 : Selected;
		if (first < Scroll) Scroll = first;
		if (Selected >= Scroll + Visible) Scroll = Selected - Visible + 1;
		KeepInView = false;
	}
	Scroll = std::clamp(Scroll, 0, std::max(0, count - Visible));
	Hit(x, top, w, Visible * rowh, HIT_LIST, 0);

	if (Loading || !archive.Installed || count == 0) {
		canvas.Text(x + w / 2.0f, y + h / 2.0f - 14.0f, Loading ? "READING MISSION FILES" : (archive.Installed ? "THE CAMPAIGN'S MISSIONS NAME NO CUTSCENES" : "CAMPAIGN NOT INSTALLED"),
			SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.14f);
		return;
	}

	for (int line = 0; line < Visible && Scroll + line < count; line++) {
		int const index = Scroll + line;
		RowType const & row = archive.Rows[index];
		float const ry = top + line * rowh;
		ShellMissionStandingType const & mission = archive.Missions[row.Mission];

		if (row.Heading) {
			// A mission's heading: its number and name, the name kept back while the mission is out of reach.
			canvas.Fill(x + 6.0f, ry + 6.0f, w - 12.0f, rowh - 8.0f, SHELL_PANEL2);
			canvas.Text(crole, ry + 20.0f, ("MISSION " + mission.Code).c_str(), SHELL_FONT_MONO, 22.0f, bar, SHELL_ALIGN_LEFT, 0.14f);
			if (mission.Locked) {
				Icon(canvas, SHELL_ICON_LOCK, crole + 260.0f, ry + rowh / 2.0f + 2.0f, 13.0f, SHELL_RULE2);
				canvas.Text(crole + 290.0f, ry + 22.0f, "CLASSIFIED", SHELL_FONT_MONO, 22.0f, SHELL_RULE2, SHELL_ALIGN_LEFT, 0.14f);
			} else {
				Fit_Line(canvas, crole + 250.0f, ry + 18.0f, clen - crole - 420.0f, Shell_Upper(mission.Name.c_str()).c_str(), SHELL_FONT_BODY_BOLD, 26.0f, SHELL_WHITE);
			}
			canvas.Text(ctag, ry + 22.0f, mission.Completed ? "COMPLETE" : "NOT COMPLETE", SHELL_FONT_MONO, 20.0f, mission.Completed ? SHELL_GREEN : SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
			continue;
		}

		EntryType const & entry = archive.Entries[row.Entry];
		MovieFactsType const & facts = archive.Facts[row.Entry];
		bool const selected = index == Selected;
		bool const hover = Is_Hover(HIT_ROW, index);
		ShellFocusInkType mark = {SHELL_BLACK, SHELL_RULE, SHELL_WHITE};
		if (selected) {
			mark = Shell_Focus(canvas, x + 6.0f, ry + 2.0f, w - 12.0f, rowh - 4.0f);
		} else if (hover) {
			canvas.Fill(x + 6.0f, ry + 2.0f, w - 12.0f, rowh - 4.0f, SHELL_PANEL2);
		}
		if (line + 1 < Visible && index + 1 < count && !archive.Rows[index + 1].Heading) {
			Shell_Row_Rule(canvas, crole, ry + rowh - 1.0f, w - 76.0f);
		}
		float const ty = ry + (rowh - 28.0f) / 2.0f;
		if (!entry.Open) {
			// A locked cutscene shows that it is there, and nothing of what it is.
			unsigned const ink = selected ? mark.InkSoft : SHELL_RULE2;
			Icon(canvas, SHELL_ICON_LOCK, crole + 40.0f, ry + rowh / 2.0f, 13.0f, ink);
			canvas.Text(crole + 72.0f, ty + 2.0f, "CLASSIFIED", SHELL_FONT_MONO, 22.0f, ink, SHELL_ALIGN_LEFT, 0.14f);
			Hit(x, ry, w, rowh, HIT_ROW, index);
			continue;
		}

		unsigned const ink = selected ? mark.Ink : (facts.Available ? SHELL_WHITE : SHELL_MUTED);
		unsigned const soft = selected ? mark.InkSoft : SHELL_MUTED;
		canvas.Text(crole + 40.0f, ty, Role_Label(entry.Role), SHELL_FONT_BODY_BOLD, 28.0f, ink);
		canvas.Text(cfeed, ty + 2.0f, entry.Name.c_str(), SHELL_FONT_MONO, 24.0f, soft, SHELL_ALIGN_LEFT, 0.1f);
		if (facts.Available) {
			canvas.Text(clen, ty + 2.0f, Clock(facts.Seconds).c_str(), SHELL_FONT_HUD_NUM, 24.0f, ink, SHELL_ALIGN_RIGHT);
			std::string tags = std::string(facts.Captions ? "CC  " : "") + (facts.Restored ? "RESTORED" : "ORIGINAL");
			canvas.Text(ctag, ty + 4.0f, tags.c_str(), SHELL_FONT_MONO, 20.0f, soft, SHELL_ALIGN_RIGHT, 0.12f);
		} else {
			canvas.Text(ctag, ty + 4.0f, "NOT INSTALLED", SHELL_FONT_MONO, 20.0f, selected ? mark.Ink : SHELL_AMBER, SHELL_ALIGN_RIGHT, 0.12f);
		}
		Hit(x, ry, w, rowh, HIT_ROW, index);
	}

	if (count > Visible) {
		float const track = Visible * rowh;
		float const bar_h = std::max(40.0f, track * Visible / count);
		float const at = (track - bar_h) * Scroll / std::max(1, count - Visible);
		canvas.Fill(x + w - 8.0f, top + at, 4.0f, bar_h, SHELL_RULE2);
	}
}


void CutscenesScreenClass::Render_Detail(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	ArchiveType const & archive = Archives[Tab];
	unsigned const bar = _Tabs[Tab].Nod ? SHELL_RED : SHELL_AMBER;
	Panel(canvas, x, y, w, h);
	float const top = Panel_Head(canvas, x, y, w, "VID", "PLAYBACK", bar);
	float const sx = x + 60.0f;
	float const sy = top + 30.0f;
	float const sw = w - 120.0f;
	float const sh = std::floor(sw * 0.625f);

	canvas.Fill(sx, sy, sw, sh, SHELL_BLACK);
	if (Selected < 0) {
		return;
	}
	EntryType const & entry = archive.Entries[archive.Rows[Selected].Entry];
	MovieFactsType const & facts = archive.Facts[archive.Rows[Selected].Entry];
	ShellMissionStandingType const & mission = archive.Missions[entry.Mission];

	Find_Still();
	if (!entry.Open) {
		Icon(canvas, SHELL_ICON_LOCK, sx + sw / 2.0f, sy + sh / 2.0f - 40.0f, 48.0f, SHELL_RULE2);
		canvas.Text(sx + sw / 2.0f, sy + sh / 2.0f + 40.0f, "CLASSIFIED", SHELL_FONT_DISPLAY, 34.0f, SHELL_RULE2, SHELL_ALIGN_CENTER, 0.14f);
	} else if (!StillPixels.empty()) {
		float const scale = std::min(sw / StillWidth, sh / StillHeight);
		float const dw = StillWidth * scale;
		float const dh = StillHeight * scale;
		float const dx = sx + (sw - dw) * 0.5f;
		float const dy = sy + (sh - dh) * 0.5f;
		canvas.Draw_Pixels(StillPixels.data(), StillWidth, StillHeight, dx, dy, dw, dh);
		if (Holo_Drawing(canvas)) {
			if (Options.MenuScanlines) {
				for (float j = dy; j < dy + dh; j += 8.0f) canvas.Fill(dx, j, dw, 2.5f, 0x000000u, 44);
			}
			for (int ix : {-1, 1}) {
				for (int iy : {-1, 1}) {
					float const ax = ix > 0 ? dx + dw + 6.0f : dx - 6.0f;
					float const ay = iy > 0 ? dy + dh + 6.0f : dy - 6.0f;
					float const br[6] = {ax - ix * 44.0f, ay, ax, ay, ax, ay - iy * 32.0f};
					canvas.Polyline(br, 3, 3.6f, 0xE5E9CEu);
				}
			}
		}
	} else {
		canvas.Text(sx + sw / 2.0f, sy + sh / 2.0f - 12.0f, facts.Available ? "NO STILL YET" : "MOVIE FILE NOT INSTALLED", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.14f);
	}

	float ly = sy + sh + 40.0f;
	std::string const where = "MISSION " + mission.Code;
	canvas.Text(sx, ly, where.c_str(), SHELL_FONT_MONO, 22.0f, bar, SHELL_ALIGN_LEFT, 0.14f);
	ly += 40.0f;
	if (!entry.Open) {
		canvas.Text(sx, ly, "CLASSIFIED", SHELL_FONT_DISPLAY, 44.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.1f);
		ly += 80.0f;
		std::string const why = "Complete mission " + mission.Code + " to open this cutscene.";
		canvas.Text(sx, ly, why.c_str(), SHELL_FONT_BODY, 28.0f, SHELL_MUTED);
	} else {
		canvas.Text(sx, ly, Role_Label(entry.Role), SHELL_FONT_DISPLAY, 44.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.1f);
		ly += 70.0f;
		Fit_Line(canvas, sx, ly, sw, Shell_Upper(mission.Name.c_str()).c_str(), SHELL_FONT_BODY, 28.0f, SHELL_SOFT);
		ly += 66.0f;
		struct {
			char const * Label;
			std::string Value;
		} const facts_rows[] = {
			{"FEED", entry.Name},
			{"LENGTH", facts.Available ? Clock(facts.Seconds) : std::string(SHELL_EN_DASH)},
			{"CAPTIONS", facts.Captions ? "YES" : "NONE"},
			{"SOURCE", !facts.Available ? "NOT INSTALLED" : (facts.Restored ? "RESTORED VIDEO" : "ORIGINAL VIDEO")},
		};
		for (auto const & fact : facts_rows) {
			canvas.Text(sx, ly + 4.0f, fact.Label, SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
			canvas.Text(sx + sw, ly, fact.Value.c_str(), SHELL_FONT_MONO, 28.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT);
			ly += 54.0f;
		}
	}
	float const by = y + h - 60.0f - 104.0f;
	Button(canvas, sx, by, sw, 104.0f, "PLAY CUTSCENE", HIT_PLAY, 0, true, entry.Open && facts.Available);
}


void CutscenesScreenClass::Render(ShellCanvasClass & canvas)
{
	std::string const profile = Shell_Upper(Shell_From_Ansi(Profiles.Name().c_str()).c_str());
	char fraction[32];
	if (Loading) {
		strcpy(fraction, SHELL_EN_DASH);
	} else {
		snprintf(fraction, sizeof(fraction), "%d / %d", Open_Count(), Total_Count());
	}
	Header(canvas, "CAMPAIGN CUTSCENES", "", {
		{"PROFILE", profile, SHELL_WHITE, SHELL_BLACK, SHELL_ICON_PERSON},
		{"OPEN", fraction, _Tabs[Tab].Nod ? SHELL_RED : SHELL_AMBER, SHELL_BLACK},
	});

	float const tabh = 76.0f;
	float const top = SHELL_BODY_Y;
	float const bottom = 1840.0f;
	float const gap = 24.0f;
	float const detailw = 1180.0f;
	float const listw = SHELL_CONTENT_W - detailw - gap;
	Render_Tabs(canvas, SHELL_MARGIN, top, SHELL_CONTENT_W, tabh);
	Render_List(canvas, SHELL_MARGIN, top + tabh + 24.0f, listw, bottom - top - tabh - 24.0f);
	Render_Detail(canvas, SHELL_MARGIN + listw + gap, top + tabh + 24.0f, detailw, bottom - top - tabh - 24.0f);

	float const by = SHELL_FOOT_Y;
	Button(canvas, SHELL_MARGIN, by, 560.0f, SHELL_FOOT_H, "BACK", HIT_BACK, 0, false);
}


double CutscenesScreenClass::Time_Render(int width, int height, int count)
{
	ShellCanvasClass canvas;
	if (!canvas.Resize(width, height)) return(0.0);
	float const scale = std::min(width / (float)SHELL_DESIGN_WIDTH, height / (float)SHELL_DESIGN_HEIGHT);
	canvas.Set_Transform(scale, (width - SHELL_DESIGN_WIDTH * scale) / 2.0f, (height - SHELL_DESIGN_HEIGHT * scale) / 2.0f);
	LARGE_INTEGER frequency, t0, t1;
	QueryPerformanceFrequency(&frequency);
	QueryPerformanceCounter(&t0);
	for (int pass = 0; pass < count; pass++) {
		canvas.Clear(SHELL_BLACK);
		Shell_Draw_Grid(canvas);
		Render(canvas);
		canvas.Sync();
	}
	QueryPerformanceCounter(&t1);
	return((t1.QuadPart - t0.QuadPart) * 1000.0 / frequency.QuadPart / std::max(1, count));
}

}


int Shell_Cutscenes_Screen(int campaign)
{
	if (!Shell_Dialogs_Available() || !Shell_Menu_Available()) {
		return(-1);
	}

	CutscenesScreenClass screen(campaign);
	if (!_Scanned) {
		screen.Show_Once();
	}
	screen.Load();
	while (screen.Run() == 2) {
		screen.Play_Selected();
	}
	return(0);
}


void Shell_Cutscenes_Holo_Shoot(char const * folder, char const * scheme, bool nod)
{
	CutscenesScreenClass screen((int)CampaignClass::From_Name(nod ? "NOD1" : "GDI1"));
	// The first opening in a session draws the page once before it reads the mission files, as the menu opens it.
	if (!_Scanned) {
		screen.Show_Once();
		char name[64];
		snprintf(name, sizeof(name), "p2_cutscenes_%s_reading", scheme);
		screen.Holo_Shot_Still(folder, name);
	}
	screen.Load();
	screen.Holo_Shot_Page(folder, "cutscenes", scheme, [](ShellScreenClass & shown, void *) {
		shown.Shot_Key(VK_DOWN);
	}, nullptr, "next_row");
	// A cutscene played from the page: the page's frame goes to the 16-bit surface, the movie plays there (here that
	// frame is presented a few times in its place), and the page takes the holotable back.
	Shell_Holo_Hand_Over();
	for (int pass = 0; pass < 20; pass++) {
		Windows_Message_Handler();
		Update_Visible_Surface(HiddenSurface);
		Sleep(10);
	}
	std::string const after = std::string("cutscenes_after_movie");
	screen.Holo_Shot_Page(folder, after.c_str(), scheme);
}


bool Shell_Cutscenes_Count(int & open, int & total)
{
	open = 0;
	total = 0;
	if (!_Scanned) {
		return(false);
	}
	for (int tab = 0; tab < TAB_COUNT; tab++) {
		ArchiveType const archive = Build_Archive(tab);
		open += archive.Open;
		total += (int)archive.Entries.size();
	}
	return(true);
}


void Shell_Cutscenes_Shoot(char const * folder)
{
	if (folder == nullptr || folder[0] == '\0') return;
	CutscenesScreenClass screen(-1);
	std::string const profile = Profiles.Name();
	char const * const rules = Addon_Enabled(ADDON_FIRESTORM) ? "fsrules" : "tsrules";
	char path[MAX_PATH];
	if (!_Scanned) {
		snprintf(path, sizeof(path), "%s/cutscenes_%s_reading_1920x1080.bmp", folder, profile.c_str());
		screen.Snapshot(path, 1920, 1080);
	}
	screen.Load();
	for (int tab = 0; tab < TAB_COUNT; tab++) {
		if (!screen.Archive(tab).Installed) continue;
		screen.Show_Tab(tab);
		snprintf(path, sizeof(path), "%s/cutscenes_%s_%s_tab%d_1920x1080.bmp", folder, profile.c_str(), rules, tab);
		screen.Snapshot(path, 1920, 1080);
		snprintf(path, sizeof(path), "%s/cutscenes_%s_%s_tab%d_3840x2160.bmp", folder, profile.c_str(), rules, tab);
		screen.Snapshot(path, 3840, 2160);
	}

	// A locked entry in focus, where the profile has one.
	for (int tab = 0; tab < TAB_COUNT; tab++) {
		ArchiveType const & archive = screen.Archive(tab);
		for (EntryType const & entry : archive.Entries) {
			if (!entry.Open && screen.Select_Named(entry.Name.c_str())) {
				snprintf(path, sizeof(path), "%s/cutscenes_%s_%s_locked_1920x1080.bmp", folder, profile.c_str(), rules);
				screen.Snapshot(path, 1920, 1080);
				tab = TAB_COUNT;
				break;
			}
		}
	}

	screen.Show_Tab(0);
	DebugString("[CUTSCENES] render %.2f ms at 3840x2160, %.2f ms at 1920x1080 (profile %s, %s, %d of %d open)\n",
		screen.Time_Render(3840, 2160, 20), screen.Time_Render(1920, 1080, 20), profile.c_str(), rules, screen.Open_Count(), screen.Total_Count());

	// [Debug] CutscenePlay=NAME,NAME plays those entries through the archive's own path, once per run,
	// with a picture at frame [Debug] CutsceneShotFrame of each.
	static bool played_once = false;
	char list[256] = "";
	ConfigINI.Get_String("Debug", "CutscenePlay", "", list, sizeof(list));
	if (played_once || list[0] == '\0') return;
	played_once = true;
	int const frame = ConfigINI.Get_Int("Debug", "CutsceneShotFrame", 90);
	for (char * play = strtok(list, ", "); play != nullptr; play = strtok(nullptr, ", ")) {
		bool played = false;
		LARGE_INTEGER frequency, t0, t1;
		QueryPerformanceFrequency(&frequency);
		QueryPerformanceCounter(&t0);
		if (screen.Select_Named(play)) {
			snprintf(path, sizeof(path), "%s/cutscene_playing_%s.bmp", folder, play);
			Movie_Shot_Request(path, frame);
			played = screen.Play_Selected();
			Movie_Shot_Request(nullptr, 0);
		}
		QueryPerformanceCounter(&t1);
		DebugString("[CUTSCENES] played %s: %s, %.0f ms\n", play, played ? "yes" : "no (locked, missing or not listed)", (t1.QuadPart - t0.QuadPart) * 1000.0 / frequency.QuadPart);
	}
}
