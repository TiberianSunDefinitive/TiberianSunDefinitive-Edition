/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "shellmissions.h"

#include "_surface.h"
#include "campaign.h"
#include "campaignback.h"
#include "campaignintro.h"
#include "campaignsteps.h"
#include "ccfile.h"
#include "ccini.h"
#include "data.h"
#include "dbgprint.h"
#include "globals.h"
#include "goptions.h"
#include "ini.h"
#include "init.h"
#include "intro.h"
#include "movie.h"
#include "movies.h"
#include "moviestill.h"
#include "mp4movie.h"
#include "options.h"
#include "profile.h"
#include "shellmapsel.h"
#include "shellmenu.h"
#include "shellscreen.h"
#include "shellscroll.h"
#include "shellholo.h"
#include "stockmissions.h"
#include "vector.h"
#include "vqa.h"
#include "vqoption.h"
#include "xsurface.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>


namespace {

unsigned const FACTION_GDI = SHELL_AMBER;
unsigned const FACTION_NOD = SHELL_RED;

unsigned const MedalFace[SHELL_RANK_COUNT] = {0xC47A3F, 0xC9D1D9, 0xE8B93D};

// What a click or the wheel lands on.
enum MissionsHitType {
	HIT_BACK = 1,
	HIT_ROW,
	HIT_LIST,
	HIT_REPLAY,
	HIT_SCROLL
};

// Where a mission stands for the player.
enum MissionStateType {
	MISSION_COMPLETED,		// Won; it has a medal and can be played again.
	MISSION_PASSED,			// Reached and gone past without being won; it can be played.
	MISSION_NEXT,			// The furthest the campaign has reached; not won yet, and playable.
	MISSION_LOCKED			// Further on than the player has been; kept out of sight.
};

struct MissionRowType
{
	ShellMissionInfoType Info;
	ProfileMissionType Record;
	MissionStateType State = MISSION_LOCKED;
	bool Resume = false;	// The one chosen on the campaign map after the last win.

	// The movies that lead into the mission, worked out the first time they are wanted: the
	// two the mission before it closes on, then the two it opens on itself. Named with ".VQA".
	bool MoviesKnown = false;
	std::string LeadIn[2];
	std::string Opening[2];
	std::string ActionOpening;

	auto Still_Order(void) const
	{
		return std::array{&Opening[1], &Opening[0], &LeadIn[1], &LeadIn[0], &ActionOpening};
	}
};


/// <summary>
/// Reads two of a mission's movies out of its map, by their entries under [Basic].
/// </summary>
void Read_Movies(std::string const & scenario, char const * first, char const * second, std::string * names)
{
	CCFileClass file(scenario.c_str());
	CCINIClass ini;
	if (scenario.empty() || !file.Is_Available() || !ini.Load(file, false)) {
		return;
	}

	char const * const entries[2] = {first, second};
	for (int index = 0; index < 2; index++) {
		if (entries[index] == nullptr) continue;
		VQType const movie = ini.Get_VQType("Basic", entries[index], VQ_NONE);
		if (movie != VQ_NONE && (int)movie < Movies.Count()) {
			names[index] = std::string(Movies[movie]) + ".VQA";
		} else if (Movies.Count() == 0) {
			// The archive can open before rules have populated the movie table.
			char raw[128] = {};
			if (ini.Get_String("Basic", entries[index], "", raw, sizeof(raw)) && _stricmp(raw, "<none>")) {
				names[index] = CampaignIntro::Normalize_Movie_Name(raw);
			}
		}
	}
}


/// <summary>
/// Works out the movies that lead into a mission, the way the campaign plays them: what the
/// mission before it shows after its score and ahead of the map selection, and then the
/// mission's own introduction and briefing. The first mission of a Tiberian Sun campaign names
/// none; it opens on its side's introduction, which the mission start plays by itself.
/// </summary>
void Find_Movies(MissionRowType & row, int campaign, bool nod)
{
	if (row.MoviesKnown) {
		return;
	}
	row.MoviesKnown = true;

	std::string const scenario = row.Info.Map + ".MAP";
	std::string const pred = Shell_Campaign_Predecessor(nod, scenario.c_str());
	Read_Movies(pred, "PostScore", "PreMapSelect", row.LeadIn);
	if (row.LeadIn[0].empty() && row.LeadIn[1].empty() && !pred.empty()) {
		std::string const pred2 = Shell_Campaign_Predecessor(nod, pred.c_str());
		if (!pred2.empty()) {
			Read_Movies(pred2, "PostScore", "PreMapSelect", row.LeadIn);
		}
	}
	Read_Movies(scenario, "Intro", "Brief", row.Opening);
	Read_Movies(scenario, "Action", nullptr, &row.ActionOpening);

	if (row.Opening[0].empty() && row.Opening[1].empty() && row.ActionOpening.empty() && row.LeadIn[0].empty() && row.LeadIn[1].empty() && row.Info.Number == 1
		&& campaign >= 0 && campaign < Campaigns.Count() && Campaigns[campaign] != nullptr) {
		if (char const * camp_intro = Campaign_Intro_Movie(Campaigns[campaign])) {
			row.Opening[0] = camp_intro;
		}
	}
}


/// <summary>
/// The maps of a campaign begin with the same letters as the scenario it opens with. Should
/// the rules name an opening the campaign map does not know, the campaign's own name settles
/// which of the four it is.
/// </summary>
std::vector<ShellMissionInfoType> Missions_Of(int campaign)
{
	std::vector<ShellMissionInfoType> missions;
	if (campaign < 0 || campaign >= Campaigns.Count() || Campaigns[campaign] == nullptr) {
		return(missions);
	}

	missions = Shell_Campaign_Missions(Campaigns[campaign]->ScenarioName);
	if (missions.empty()) {
		static char const * const _known[][2] = {
			{"GDI1", "GDI1A"}, {"NOD1", "NOD1A"}, {"GDIFS", "FSGDI01"}, {"NODFS", "FSNOD01"},
		};
		for (auto const & known : _known) {
			if (CampaignClass::From_Name(known[0]) == (CampaignType)campaign) {
				missions = Shell_Campaign_Missions(known[1]);
				break;
			}
		}
	}
	return(missions);
}


// A map's name as the campaign map knows it: no extension, in capitals ("NOD6A").
std::string Bare_Map(std::string const & name)
{
	std::string bare = name.substr(0, name.find('.'));
	for (char & ch : bare) ch = (char)toupper((unsigned char)ch);
	return(bare);
}


/// <summary>
/// Reads where every mission of a campaign stands for the active profile, by the campaign
/// map's graph of which mission leads on to which. A mission can be played once a mission
/// that leads to it is won (so the alternatives a mission offers open together), and so can
/// the opening mission and the mission the campaign is to be resumed at. A mission tried and
/// lost opens nothing by itself. The next missions are those the campaign stands at: the ones that the latest wins lead
/// to (a win none of whose own follow-ups is won yet), or the mission to be resumed at. A mission
/// that can be played but is behind that point has been passed by, and the rest stay locked.
/// </summary>
std::vector<MissionRowType> Rows_Of(int campaign)
{
	std::vector<MissionRowType> rows;
	INIClass record;
	Profiles.Load_Campaign_Record(record);

	int resume_campaign = -1;
	int resume_number = 0;
	std::string resume_name;
	bool const resumed = Profiles.Get_Resume(resume_campaign, resume_number, resume_name) && resume_campaign == campaign;
	std::string const resume_map = resumed ? Bare_Map(resume_name) : std::string();

	bool graph = false;
	int reached = 1;
	for (ShellMissionInfoType const & info : Missions_Of(campaign)) {
		MissionRowType row;
		row.Info = info;
		row.Record = ProfileClass::Mission_Record(record, campaign, (info.Map + ".MAP").c_str());
		if (row.Record.Completed) {
			reached = std::max(reached, info.Number + 1);
		} else if (row.Record.Attempted) {
			reached = std::max(reached, info.Number);
		}
		if (!info.Before.empty()) graph = true;
		rows.push_back(row);
	}

	if (graph) {
		auto won = [&](std::string const & map) {
			for (MissionRowType const & row : rows) {
				if (row.Info.Map == map) return(row.Record.Completed);
			}
			return(false);
		};

		// A win at the campaign's front: nothing it leads to has been won since.
		auto at_front = [&](std::string const & map) {
			if (!won(map)) return(false);
			for (MissionRowType const & row : rows) {
				if (row.Record.Completed && std::find(row.Info.Before.begin(), row.Info.Before.end(), map) != row.Info.Before.end()) {
					return(false);
				}
			}
			return(true);
		};

		bool any_won = false;
		for (MissionRowType const & row : rows) {
			if (row.Record.Completed) any_won = true;
		}

		for (MissionRowType & row : rows) {
			bool const opening = row.Info.Before.empty();
			bool const resume = row.Info.Map == resume_map;
			row.Resume = resume;
			bool open = opening || resume;
			bool next = resume || (opening && !any_won);
			for (std::string const & before : row.Info.Before) {
				if (won(before)) open = true;
				if (at_front(before)) next = true;
			}

			if (row.Record.Completed) {
				row.State = MISSION_COMPLETED;
			} else if (open && next) {
				row.State = MISSION_NEXT;
			} else if (open) {
				row.State = MISSION_PASSED;
			} else {
				row.State = MISSION_LOCKED;
			}
		}
		return(rows);
	}

	// Without the campaign map's graph, the numbers the maps' names carry are the order.
	if (resumed) {
		reached = std::max(reached, resume_number);
	}

	for (MissionRowType & row : rows) {
		if (row.Record.Completed) {
			row.State = MISSION_COMPLETED;
		} else if (row.Info.Number < reached) {
			row.State = MISSION_PASSED;
		} else if (row.Info.Number == reached) {
			row.State = MISSION_NEXT;
		} else {
			row.State = MISSION_LOCKED;
		}
	}
	return(rows);
}


// Where the campaign goes on: at a fork the mission chosen there, else the first one reached. -1 for nowhere.
int Next_Row(std::vector<MissionRowType> const & rows)
{
	int next = -1;
	for (int index = 0; index < (int)rows.size(); index++) {
		if (rows[(size_t)index].State != MISSION_NEXT) continue;
		if (rows[(size_t)index].Resume) return(index);
		if (next < 0) next = index;
	}
	return(next);
}


ShellCampaignTallyType Tally_Of(std::vector<MissionRowType> const & rows)
{
	ShellCampaignTallyType tally;
	// Alternate routes share a campaign step. Only its best medal counts in the total.
	for (size_t begin = 0; begin < rows.size();) {
		int const step = rows[begin].Info.Number;
		bool won = false;
		int best = SHELL_RANK_UNRANKED;
		do {
			auto const & record = rows[begin++].Record;
			if (!record.Completed) continue;
			won = true;
			if (record.BestDifficulty < SHELL_RANK_COUNT) best = std::max(best, (int)record.BestDifficulty);
		} while (begin < rows.size() && rows[begin].Info.Number == step);
		tally.Total++;
		if (won) {
			tally.Done++;
			if (best >= 0) tally.Medals[best]++;
			else tally.Unranked++;
		}
	}
	return(tally);
}


std::string Clock(int seconds)
{
	char text[32];
	if (seconds <= 0) {
		return(SHELL_EN_DASH);
	}
	if (seconds >= 3600) {
		snprintf(text, sizeof(text), "%d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60);
	} else {
		snprintf(text, sizeof(text), "%d:%02d", seconds / 60, seconds % 60);
	}
	return(text);
}


static int Offered_Difficulty(ProfileMissionType const & record)
{
	if (record.LastDifficulty >= 0) return(record.LastDifficulty);
	if (record.BestDifficulty >= 0) return(record.BestDifficulty);
	return(std::clamp(Options.Difficulty, 0, SHELL_RANK_COUNT - 1));
}


class DifficultyScreenClass : public ShellScreenClass
{
	public:
		explicit DifficultyScreenClass(int initial) : Focus(std::clamp(initial, 0, SHELL_RANK_COUNT - 1))
		{
			Use_Backdrop(142);
			Use_MenuStudio_Skin();
		}

	protected:
		float Box_Width(void) const override {return(1420.0f);}
		float Box_Height(void) const override {return(604.0f);}

		void Render(ShellCanvasClass & canvas) override
		{
			float const w = Box_Width();
			Panel(canvas, 0, 0, w, Box_Height());
			Panel_Head(canvas, 0, 0, w, "DIF", "CHOOSE DIFFICULTY", Shell_Highlight(canvas));
			float const width = (w - 160.0f) / (float)SHELL_RANK_COUNT;
			for (int rank = 0; rank < SHELL_RANK_COUNT; rank++) {
				float const x = 60.0f + rank * (width + 20.0f);
				bool const over = Is_Hover(CHOICE, rank);
				bool const active = rank == Focus;
				Motion_Panel(x, 120.0f, width, 280.0f);
				auto const mark = Shell_Open_Tab(canvas, x, 120.0f, width, 280.0f, active, over);
				Shell_Draw_Medal(canvas, x + width * 0.5f, 228.0f, 70.0f, rank);
				canvas.Text(x + width * 0.5f, 322.0f, Shell_Rank_Difficulty(rank), SHELL_FONT_DISPLAY, 36.0f,
					active ? mark.Ink : SHELL_WHITE, SHELL_ALIGN_CENTER, 0.08f);
				Hit(x, 120.0f, width, 280.0f, CHOICE, rank, SHELL_HIT_BUTTON);
			}
			Button(canvas, 60.0f, 448.0f, width, 96.0f, "BACK", BACK, 0, false);
		}

		int Click(int id, int arg, int) override
		{
			return(id == CHOICE ? arg + 1 : 0);
		}

		int Key(int code, int) override
		{
			switch (code) {
				case VK_ESCAPE:
				case VK_BACK: return(0);
				case VK_RETURN:
				case VK_SPACE: return(Focus + 1);
				case VK_LEFT:
				case VK_UP: Focus = (Focus + SHELL_RANK_COUNT - 1) % SHELL_RANK_COUNT; break;
				case VK_RIGHT:
				case VK_DOWN: Focus = (Focus + 1) % SHELL_RANK_COUNT; break;
				case '1': case '2': case '3': return(code - '0');
				default: return(-1);
			}
			Shell_Play_Sound(SHELL_SFX_ROLLOVER);
			Dirty = true;
			return(-1);
		}

	private:
		enum {CHOICE = 1, BACK};
		int Focus;
};


class MissionsScreenClass : public ShellScreenClass
{
	public:
		MissionsScreenClass(int campaign, bool nod, char const * title) :
			Campaign(campaign),
			Nod(nod),
			Title(title != nullptr ? title : ""),
			Rows(Rows_Of(campaign)),
			Tally(Tally_Of(Rows)),
			Selected(-1),
			Scroll(0),
			Visible(1),
			Difficulty(1),
			StillFor(-1),
			StillPixels(),
			StillWidth(0),
			StillHeight(0),
			StillName()
		{
			// The list opens on the latest mission won, which is the likeliest to be wanted;
			// with none won yet, on the first mission that can be played.
			for (int index = (int)Rows.size() - 1; index >= 0 && Selected < 0; index--) {
				if (Rows[index].State == MISSION_COMPLETED) {
					Select(index);
				}
			}
			for (int index = 0; index < (int)Rows.size() && Selected < 0; index++) {
				Select(index);
			}
			// Opened from the holotable menu, it is drawn on the holotable (queue/w2/holopages-2520.md, part 2).
			Use_Holotable();
		}
		virtual ~MissionsScreenClass(void) override {Feed_Stop();}

		void Stop_Feed(void) {Feed_Stop();}

		// Is the mission chosen the campaign's own next one, to be carried on from, rather
		// than one to be played as a one-off?
		bool Chosen_Continues(void) const {return(Selected >= 0 && Rows[Selected].State == MISSION_NEXT);}

		// The mission to play and how hard, once the screen has answered 1.
		MissionRowType & Chosen(void) {return(Rows[Selected]);}
		int Chosen_Difficulty(void) const {return(Difficulty);}

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual void Drag(int id, int, float fraction) override
		{
			if (id == HIT_SCROLL) Scroll = ScrollBar.Drag(fraction);
		}
		virtual void Release(int, int) override {ScrollBar.Release();}
		virtual void Wheel(int id, int arg, int steps) override;
		virtual int Abandoned(void) override {return(0);}
		virtual bool Tick(DWORD now) override {return(Feed_Advance(now));}
		virtual bool Header_Nod(void) const override {return(Nod);}
		// A page about a side wears that side's scheme on the holotable.
		virtual ShellThemeMode Holo_Page_Theme(void) const override {return(Nod ? SHELL_THEME_NOD : SHELL_THEME_GDI);}
		virtual bool Holo_Page_Nod(void) const override {return(Nod);}
		virtual void Holo_Frame(double dt) override
		{
			if (!Holo_Page()) return;
			HoloShellClass & holo = HoloShellClass::Get();
			holo.Set_Pointer(MouseX, MouseY);
			holo.Fill_Studio_Backdrop(dt, HOLO_VIEW_EARTH, Holo_Page_Theme(), 0.48f);
			holo.Add_Page();
			PageMarquees.Pass();
			Draw_Header_Emblem_Sprite();
		}

	private:
		void Select(int index);
		void Move(int direction);
		int Launch(void);
		void Render_List(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Detail(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Summary(ShellCanvasClass & canvas, float x, float y);

		int Campaign;
		bool Nod;
		std::string Title;
		std::vector<MissionRowType> Rows;
		ShellCampaignTallyType Tally;
		int Selected;
		int Scroll;
		ShellRowScrollClass ScrollBar;
		int Visible;
		int Difficulty;

		// A still or live silent loop of the movie that leads into the mission in view.
		void Find_Still(void);
		void Feed_Start(void);
		void Feed_Stop(void);
		bool Feed_Advance(DWORD now);
		int StillFor;
		std::vector<uint32_t> StillPixels;
		int StillWidth;
		int StillHeight;
		std::string StillName;
		VQHandle * Feed = nullptr;
		DWORD FeedLast = 0;
		std::string FeedName;
};


void MissionsScreenClass::Feed_Stop(void)
{
	if (Feed != nullptr) {
		Movie_Destroy(Feed);
		delete Feed;
		Feed = nullptr;
	}
	FeedName.clear();
	FeedLast = 0;
}


void MissionsScreenClass::Feed_Start(void)
{
	FeedLast = 0;
	if (Feed != nullptr || AlternateSurface == nullptr || StillName.empty()) return;
	FeedName = StillName;
	if (!CCFileClass(FeedName.c_str()).Is_Available() && !Mp4Movie_Available(FeedName.c_str())) {
		FeedName.clear();
		return;
	}

	bool const muted = Get_Option(OPTION_NO_AUDIO);
	Set_Option(OPTION_NO_AUDIO);
	Feed = Movie_Create(FeedName.c_str(), AlternateSurface, Rect(0, 0, 0, 0), Rect(0, 0, 0, 0), 0, false);
	if (!muted) Clear_Option(OPTION_NO_AUDIO);
	if (Feed != nullptr) {
		int const width = std::clamp(Feed->VQA != nullptr ? Feed->VQA->Get_VQA_Width() : 640, 8, AlternateSurface->Get_Width());
		int const height = std::clamp(Feed->VQA != nullptr ? Feed->VQA->Get_VQA_Height() : 400, 8, AlternateSurface->Get_Height());
		Feed->InitialRect = Rect((AlternateSurface->Get_Width() - width) / 2, (AlternateSurface->Get_Height() - height) / 2, width, height);
		Feed->StretchRect = Feed->InitialRect;
		uint8_t * clear = (uint8_t *)AlternateSurface->Lock();
		if (clear != nullptr) {
			for (int y = 0; y < AlternateSurface->Get_Height(); y++) {
				memset(clear + (size_t)y * AlternateSurface->Stride(), 0, (size_t)AlternateSurface->Get_Width() * AlternateSurface->Bytes_Per_Pixel());
			}
			AlternateSurface->Unlock();
		}
		if (StillPixels.empty()) {
			Feed_Advance(0);
		}
	}
}


bool MissionsScreenClass::Feed_Advance(DWORD now)
{
	if (Feed == nullptr) return(false);
	bool finished = false;
	if (now != 0 && FeedLast == 0) FeedLast = now;
	if (!Movie_Advance_Frame(Feed, finished)) {
		if (!finished && GameInFocus && now != 0 && FeedLast != 0 && now - FeedLast > 1500) finished = true;
		if (finished) {
			std::string const same = FeedName;
			Feed_Stop();
			FeedName = same;
			Feed_Start();
		}
		return(false);
	}

	if (now != 0) FeedLast = now;
	Rect const source = Feed->InitialRect;
	uint8_t const * base = (uint8_t const *)AlternateSurface->Lock();
	if (base == nullptr) return(false);
	int const stride = AlternateSurface->Stride();
	bool const is565 = Shell_Surface_Is_565();
	StillWidth = source.Width;
	StillHeight = source.Height;
	StillPixels.resize((size_t)StillWidth * StillHeight);
	for (int y = 0; y < StillHeight; y++) {
		uint16_t const * row = (uint16_t const *)(base + (size_t)(source.Y + y) * stride) + source.X;
		uint32_t * out = &StillPixels[(size_t)y * StillWidth];
		for (int x = 0; x < StillWidth; x++) {
			unsigned const p = row[x];
			unsigned r, g, b;
			if (is565) {
				r = (p >> 11) & 0x1F; g = (p >> 5) & 0x3F; b = p & 0x1F;
				r = (r << 3) | (r >> 2); g = (g << 2) | (g >> 4); b = (b << 3) | (b >> 2);
			} else {
				r = (p >> 10) & 0x1F; g = (p >> 5) & 0x1F; b = p & 0x1F;
				r = (r << 3) | (r >> 2); g = (g << 3) | (g >> 2); b = (b << 3) | (b >> 2);
			}
			out[x] = 0xFF000000u | (r << 16) | (g << 8) | b;
		}
	}
	AlternateSurface->Unlock();
	return(true);
}


void MissionsScreenClass::Find_Still(void)
{
	if (StillFor == Selected) {
		return;
	}
	Feed_Stop();
	StillFor = Selected;
	StillPixels.clear();
	StillWidth = StillHeight = 0;
	StillName.clear();
	if (Selected < 0) {
		return;
	}

	// The last movie before the briefing is the one the briefing shows, so it is looked for
	// first; the others stand in for it, playing silently in the monitor box.
	MissionRowType & row = Rows[Selected];
	Find_Movies(row, Campaign, Nod);
	for (std::string const * name : row.Still_Order()) {
		if (name->empty()) continue;
		bool const has_movie = CCFileClass(name->c_str()).Is_Available() || Mp4Movie_Available(name->c_str());
		if (Movie_Still_Get(name->c_str(), StillPixels, StillWidth, StillHeight) && !StillPixels.empty() && StillWidth > 0 && StillHeight > 0) {
			StillName = *name;
			if (has_movie) Feed_Start();
			return;
		}
		StillPixels.clear();
		if (has_movie && StillName.empty()) {
			StillName = *name;
		}
	}
	if (!StillName.empty()) {
		Feed_Start();
	}
}


/// <summary>
/// Picks a mission the player has reached. The difficulty to play on starts at the one the
/// mission was last won on; a record too old to say falls back on its rank, and a mission
/// never won on the player's own setting.
/// </summary>
void MissionsScreenClass::Select(int index)
{
	if (index < 0 || index >= (int)Rows.size() || Rows[index].State == MISSION_LOCKED) {
		return;
	}

	Selected = index;
	Difficulty = Offered_Difficulty(Rows[index].Record);

	if (Selected < Scroll) Scroll = Selected;
	if (Selected >= Scroll + Visible) Scroll = Selected - Visible + 1;
}


// Moves to the next mission up or down the list that can be played, passing over the rest.
void MissionsScreenClass::Move(int direction)
{
	for (int index = Selected + direction; index >= 0 && index < (int)Rows.size(); index += direction) {
		if (Rows[index].State != MISSION_LOCKED) {
			Select(index);
			return;
		}
	}
}


int MissionsScreenClass::Launch(void)
{
	if (Selected < 0) return(-1);
	int const choice = Shell_Choose_Difficulty(Difficulty);
	Dirty = true;
	if (choice < 0) return(-1);
	Difficulty = choice;
	return(1);
}


int MissionsScreenClass::Click(int id, int arg, int)
{
	switch (id) {
		case HIT_BACK:
			return(0);
		case HIT_ROW:
			Select(arg);
			return(-1);
		case HIT_REPLAY:
			return(Launch());
	}
	return(-1);
}


int MissionsScreenClass::Key(int code, int)
{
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
		case VK_HOME:
			for (int index = 0; index < (int)Rows.size(); index++) {
				if (Rows[index].State != MISSION_LOCKED) {
					Select(index);
					break;
				}
			}
			return(-1);
		case VK_END:
			for (int index = (int)Rows.size() - 1; index >= 0; index--) {
				if (Rows[index].State != MISSION_LOCKED) {
					Select(index);
					break;
				}
			}
			return(-1);
		case VK_RETURN:
		case 'R':
			return(Launch());
	}
	return(-1);
}


void MissionsScreenClass::Wheel(int id, int, int steps)
{
	if (id == HIT_LIST || id == HIT_ROW || id == HIT_SCROLL) {
		Scroll = std::clamp(Scroll - steps, 0, std::max(0, (int)Rows.size() - Visible));
	}
}


void MissionsScreenClass::Render_List(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Panel(canvas, x, y, w, h);
	float top = y + 12.0f;

	// The columns, from the left: number, name, place, medal and difficulty, best time.
	float const cnumber = x + 36.0f;
	float const cname = x + 200.0f;
	float const cplace = x + 1010.0f;
	float const cmedal = x + 1560.0f;
	float const ctime = x + w - 40.0f;

	canvas.Text(cnumber, top + 18.0f, "NO.", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	canvas.Text(cname, top + 18.0f, "MISSION", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	canvas.Text(cplace, top + 18.0f, "PLACE", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	canvas.Text(cmedal, top + 18.0f, "DIFFICULTY", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	canvas.Text(ctime, top + 18.0f, "BEST TIME", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
	top += 64.0f;

	// The rows are tall and butt against each other, so the whole of a row takes the click.
	float const rowh = 96.0f;
	int const count = (int)Rows.size();
	Visible = std::max(1, (int)((y + h - 8.0f - top) / rowh));
	Scroll = std::clamp(Scroll, 0, std::max(0, count - Visible));
	Hit(x, top, w, Visible * rowh, HIT_LIST, 0);

	if (count == 0) {
		canvas.Text(x + w / 2.0f, y + h / 2.0f - 14.0f, "THE CAMPAIGN MAP HOLDS NO MISSIONS FOR THIS CAMPAIGN", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.14f);
		return;
	}

	for (int line = 0; line < Visible && Scroll + line < count; line++) {
		int const index = Scroll + line;
		MissionRowType const & row = Rows[index];
		float const ry = top + line * rowh;
		bool const selected = index == Selected;
		bool const done = row.State == MISSION_COMPLETED;
		bool const open = row.State != MISSION_LOCKED;
		bool const hover = open && Is_Hover(HIT_ROW, index);

		ShellFocusInkType mark = {SHELL_BLACK, SHELL_RULE, SHELL_WHITE};
		if (selected) {
			mark = Shell_Focus(canvas, x + 6.0f, ry + 2.0f, w - 12.0f, rowh - 4.0f);
		} else if (hover) {
			canvas.Fill(x + 6.0f, ry + 2.0f, w - 12.0f, rowh - 4.0f, SHELL_PANEL2);
		}
		if (line + 1 < Visible && index + 1 < count) Shell_Row_Rule(canvas, cnumber, ry + rowh - 1.0f, w - 76.0f);

		unsigned ink = selected ? mark.Ink : (done ? SHELL_WHITE : SHELL_SOFT);
		unsigned soft = selected ? mark.InkSoft : (done ? SHELL_SOFT : SHELL_MUTED);
		float const ty = ry + (rowh - 32.0f) / 2.0f;

		canvas.Text(cnumber, ty + 2.0f, row.Info.Code.c_str(), SHELL_FONT_MONO, 26.0f, row.State == MISSION_LOCKED ? SHELL_RULE2 : ink);

		if (row.State == MISSION_LOCKED) {
			// What lies beyond the next mission is not given away.
			Icon(canvas, SHELL_ICON_LOCK, cname + 14.0f, ry + rowh / 2.0f, 14.0f, SHELL_RULE2);
			canvas.Text(cname + 48.0f, ty + 4.0f, "CLASSIFIED", SHELL_FONT_MONO, 22.0f, SHELL_RULE2, SHELL_ALIGN_LEFT, 0.14f);
			continue;
		}

		Fit_Line(canvas, cname, ty, cplace - cname - 32.0f, Shell_Upper(row.Info.Name.c_str()).c_str(), SHELL_FONT_BODY_BOLD, 28.0f, ink);

		if (!row.Info.Place.empty()) {
			std::string const & place = row.Info.Place;
			Fit_Line(canvas, cplace, ty + 2.0f, cmedal - cplace - 32.0f, place.c_str(), SHELL_FONT_BODY, 26.0f, soft);
		} else {
			canvas.Text(cplace, ty + 2.0f, SHELL_EN_DASH, SHELL_FONT_BODY, 26.0f, soft);
		}

		if (done) {
			int const rank = row.Record.BestDifficulty;
			Shell_Draw_Medal(canvas, cmedal + 20.0f, ry + rowh / 2.0f, 24.0f, rank);
			canvas.Text(cmedal + 58.0f, ty + 4.0f, Shell_Rank_Difficulty(rank), SHELL_FONT_MONO, 22.0f, ink, SHELL_ALIGN_LEFT, 0.1f);
			canvas.Text(ctime, ty + 2.0f, Clock(row.Record.BestSeconds).c_str(), SHELL_FONT_HUD_NUM, 26.0f, ink, SHELL_ALIGN_RIGHT);
		} else {
			// Reached but not won: no medal yet, and it can be played all the same.
			bool const next = row.State == MISSION_NEXT;
			canvas.Text(cmedal + 58.0f, ty + 4.0f, next ? "NEXT" : "NOT COMPLETED", SHELL_FONT_MONO, 22.0f, selected ? mark.Ink : (next ? SHELL_AMBER : SHELL_MUTED), SHELL_ALIGN_LEFT, 0.1f);
			canvas.Text(ctime, ty + 2.0f, SHELL_EN_DASH, SHELL_FONT_MONO, 26.0f, soft, SHELL_ALIGN_RIGHT);
		}
		Hit(x, ry, w, rowh, HIT_ROW, index);
	}

	if (ScrollBar.Draw(canvas, x + w, top, Visible * rowh, count, Visible, Scroll, Is_Hover_Id(HIT_SCROLL))) {
		Hit(x + w - ScrollBar.WIDTH, top, ScrollBar.WIDTH, Visible * rowh, HIT_SCROLL, 0, SHELL_HIT_DRAG);
	}
}


void MissionsScreenClass::Render_Detail(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Panel(canvas, x, y, w, h);
	float top = Panel_Head(canvas, x, y, w, "RNK", "MISSION RECORD", Nod ? FACTION_NOD : FACTION_GDI);
	float const cx = x + w / 2.0f;

	if (Selected < 0) {
		canvas.Ellipse(cx, top + 300.0f, 123.0f, 123.0f, SHELL_RULE, SHELL_QUIET_HOVER);
		canvas.Text(cx, top + 520.0f, "NO MISSIONS COMPLETED YET", SHELL_FONT_DISPLAY, 34.0f, SHELL_WHITE, SHELL_ALIGN_CENTER, 0.1f);
		float ly = top + 600.0f;
		for (std::string const & line : Shell_Wrap(canvas, "Win a mission of this campaign and it is listed here with its medal: gold for hard, silver for normal, bronze for easy.", SHELL_FONT_BODY, 28.0f, w - 160.0f)) {
			canvas.Text(cx, ly, line.c_str(), SHELL_FONT_BODY, 28.0f, SHELL_MUTED, SHELL_ALIGN_CENTER);
			ly += 42.0f;
		}
		return;
	}

	MissionRowType const & row = Rows[Selected];
	bool const done = row.State == MISSION_COMPLETED;
	int const rank = done ? row.Record.BestDifficulty : SHELL_RANK_UNRANKED;

	// A still from the movie that leads into the mission, cropped to fill its frame.
	float const sx = x + 60.0f;
	float const sy = top + 30.0f;
	float const sw = w - 120.0f;
	float const sh = 530.0f;
	Find_Still();
	canvas.Fill(sx, sy, sw, sh, SHELL_BLACK);
	if (!StillPixels.empty()) {
		float const scale = std::max(sw / StillWidth, sh / StillHeight);
		float const dw = StillWidth * scale;
		float const dh = StillHeight * scale;
		canvas.Set_Clip(sx, sy, sw, sh);
		canvas.Draw_Pixels(StillPixels.data(), StillWidth, StillHeight, sx + (sw - dw) / 2.0f, sy + (sh - dh) / 2.0f, dw, dh);
		canvas.Clear_Clip();
	} else {
		canvas.Text(sx + sw / 2.0f, sy + sh / 2.0f - 12.0f, StillName.empty() ? "NO BRIEFING FOOTAGE" : "BRIEFING FOOTAGE PLAYS AS THE MISSION STARTS", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.14f);
	}

	float const my = sy + sh + 30.0f;
	float const tx = sx + 164.0f;
	if (done) {
		Shell_Draw_Medal(canvas, sx + 64.0f, my + 64.0f, 64.0f, rank);
		canvas.Text(tx, my + 36.0f, Shell_Rank_Difficulty(rank), SHELL_FONT_DISPLAY, 52.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.14f);
		if (rank < 0 && row.Record.Unrated) {
			canvas.Text(tx, my + 86.0f, "CHEATS USED", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		}
	} else {
		canvas.Text(sx, my + 40.0f, Chosen_Continues() ? "NEXT MISSION" : "NOT COMPLETED",
			SHELL_FONT_DISPLAY, 42.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.1f);
	}

	float ly = my + 128.0f + 30.0f;
	Shell_Row_Rule(canvas, x + 60.0f, ly, w - 120.0f);
	ly += 34.0f;
	std::string number = "MISSION " + row.Info.Code;
	canvas.Text(x + 60.0f, ly, number.c_str(), SHELL_FONT_MONO, 22.0f, Nod ? FACTION_NOD : FACTION_GDI, SHELL_ALIGN_LEFT, 0.14f);
	ly += 40.0f;
	Fit_Line(canvas, x + 60.0f, ly, w - 120.0f, Shell_Upper(row.Info.Name.c_str()).c_str(), SHELL_FONT_DISPLAY, 38.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.06f);
	ly += 62.0f;
	if (!row.Info.Place.empty()) {
		std::string const & place = row.Info.Place;
		Fit_Line(canvas, x + 60.0f, ly, w - 120.0f, place.c_str(), SHELL_FONT_BODY, 28.0f, SHELL_SOFT);
	}
	ly += 66.0f;

	char wins[16];
	snprintf(wins, sizeof(wins), "%d", done ? (row.Record.Unrated ? row.Record.Wins : std::max(row.Record.Wins, 1)) : 0);
	struct {
		char const * Label;
		std::string Value;
	} const facts[] = {
		{"BEST TIME", Clock(row.Record.BestSeconds)},
		{"LAST WON", !done || row.Record.LastCompleted.empty() ? std::string(SHELL_EN_DASH) : row.Record.LastCompleted.substr(0, 16)},
		{"TIMES WON", wins},
	};
	for (auto const & fact : facts) {
		canvas.Text(x + 60.0f, ly + 4.0f, fact.Label, SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		canvas.Text(x + w - 60.0f, ly, fact.Value.c_str(), SHELL_FONT_MONO, 28.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT);
		ly += 54.0f;
	}
}


void MissionsScreenClass::Render_Summary(ShellCanvasClass & canvas, float x, float y)
{
	char text[48];
	snprintf(text, sizeof(text), "%d / %d", Tally.Done, Tally.Total);
	canvas.Text(x, y - 4.0f, "COMPLETE", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	canvas.Text(x, y + 24.0f, text, SHELL_FONT_DISPLAY, 40.0f, SHELL_WHITE);
	x += 260.0f;

	for (int rank = SHELL_RANK_BRONZE; rank <= SHELL_RANK_GOLD; rank++) {
		Shell_Draw_Medal(canvas, x + 26.0f, y + 46.0f, 24.0f, rank);
		snprintf(text, sizeof(text), "%d", Tally.Medals[rank]);
		canvas.Text(x + 68.0f, y - 4.0f, Shell_Rank_Difficulty(rank), SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		canvas.Text(x + 68.0f, y + 24.0f, text, SHELL_FONT_DISPLAY, 40.0f, SHELL_WHITE);
		x += 250.0f;
	}

	if (Tally.Unranked > 0) {
		Shell_Draw_Medal(canvas, x + 26.0f, y + 46.0f, 24.0f, SHELL_RANK_UNRANKED);
		snprintf(text, sizeof(text), "%d", Tally.Unranked);
		canvas.Text(x + 68.0f, y - 4.0f, "UNRANKED", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		canvas.Text(x + 68.0f, y + 24.0f, text, SHELL_FONT_DISPLAY, 40.0f, SHELL_WHITE);
	}
}


void MissionsScreenClass::Render(ShellCanvasClass & canvas)
{
	std::string profile = Shell_Upper(Shell_From_Ansi(Profiles.Name().c_str()).c_str());
	Header(canvas, Title.c_str(), "", {{"PROFILE", profile, SHELL_WHITE, SHELL_BLACK, SHELL_ICON_PERSON}});

	float const top = SHELL_BODY_Y;
	float const bottom = 1800.0f;
	float const gap = 24.0f;
	float const detailw = 1180.0f;
	float const listw = SHELL_CONTENT_W - detailw - gap;

	Render_List(canvas, SHELL_MARGIN, top, listw, bottom - top);
	Render_Detail(canvas, SHELL_MARGIN + listw + gap, top, detailw, bottom - top);
	Render_Summary(canvas, SHELL_MARGIN, bottom + 44.0f);

	// The way out at the lower left, the chosen mission's start at the lower right.
	float const by = SHELL_FOOT_Y;
	Button(canvas, SHELL_MARGIN, by, SHELL_BACK_W, SHELL_FOOT_H, "BACK", HIT_BACK, 0, false);
	if (Selected >= 0) {
		char const * const start = Rows[Selected].State == MISSION_COMPLETED ? "REPLAY MISSION" : (Chosen_Continues() ? "CONTINUE CAMPAIGN" : "START MISSION");
		Button(canvas, SHELL_MARGIN + SHELL_CONTENT_W - SHELL_MAIN_W, by, SHELL_MAIN_W, SHELL_FOOT_H, start, HIT_REPLAY, 0, true);
	}
}

}


// In Firestorm a mission's briefing often belongs to the preceding map's PreMapSelect.
// Use the same campaign links as the mission record. A scenario number alone is ambiguous.
bool Shell_Mission_Still(char const * scenario, std::vector<uint32_t> & pixels, int & width, int & height)
{
	if (!scenario || !*scenario) return(false);
	for (int side = 0; side < (int)std::size(StockMissions::Maps); ++side) {
		auto const maps = StockMissions::Maps[side];
		for (size_t index = 0; index < maps.size(); ++index) {
			std::string const map = maps[index];
			if (_stricmp(scenario, (map + ".MAP").c_str()) != 0) continue;
			MissionRowType row;
			row.Info.Map = map;
			if (index == 0) row.Info.Number = 1;
			Find_Movies(row, CampaignClass::From_Name(StockMissions::CampaignNames[side]), side % 2 != 0);
			for (auto const * name : row.Still_Order()) {
				if (!name->empty() && Movie_Still_Get(name->c_str(), pixels, width, height)) return(true);
			}
			return(false);
		}
	}
	return(false);
}


ShellSaveMissionType Shell_Save_Mission(int campaign, unsigned step, std::string const & title, char const * scenario)
{
	ShellSaveMissionType result;
	if (campaign < 0 || campaign >= CAMPAIGN_COUNT || (!step && (!scenario || !*scenario))) return(result);
	struct CatalogType {
		std::vector<CampaignSteps::SavedMissionType> Choices;
		std::vector<MissionRowType> Rows;
	};
	static CatalogType catalogs[CAMPAIGN_COUNT];
	auto & catalog = catalogs[campaign];
	if (catalog.Rows.empty()) {
		for (auto const & mission : Shell_Campaign_Missions(StockMissions::Maps[campaign].front())) {
			catalog.Choices.push_back({(unsigned)mission.Number, Shell_Upper(mission.Name.c_str())});
			catalog.Rows.emplace_back().Info = mission;
		}
	}

	std::vector<int> candidates;
	if (scenario && *scenario) {
		// The new slot knows its exact map even when the player has typed a custom name.
		std::string const map = Bare_Map(scenario);
		for (int i = 0; i < (int)catalog.Rows.size(); ++i) {
			if (catalog.Rows[i].Info.Map == map) candidates.push_back(i);
		}
	} else {
		candidates = CampaignSteps::Saved_Missions(catalog.Choices, step, Shell_Upper(title.c_str()));
	}
	if (candidates.empty()) return(result);
	if (candidates.size() == 1) result.Map = catalog.Rows[candidates.front()].Info.Map + ".MAP";
	bool const nod = campaign == CAMPAIGN_NOD || campaign == CAMPAIGN_FIRESTORM_NOD;
	for (int index : candidates) {
		auto & row = catalog.Rows[index];
		Find_Movies(row, campaign, nod);
		if (row.Info.Number == 1 && campaign <= CAMPAIGN_NOD && row.Opening[0].empty() && row.Opening[1].empty()) {
			row.Opening[0] = Side_Intro(nod ? 1 : 0);
		}
	}

	// Some missions, e.g. Capture Umagon, have two variants with the same name and
	// briefing. In a tie, use only footage shared by every possible branch.
	for (auto const * name : catalog.Rows[candidates.front()].Still_Order()) {
		if (name->empty()) continue;
		if (!std::all_of(candidates.begin(), candidates.end(), [&](int index) {
			auto const order = catalog.Rows[index].Still_Order();
			return std::any_of(order.begin(), order.end(), [&](auto const * item) {return *item == *name;});
		})) continue;
		result.Movies.push_back(*name);
	}
	return(result);
}


int Shell_Choose_Difficulty(int initial)
{
	DifficultyScreenClass dialog(initial);
	return(dialog.Run() - 1);
}


char const * Shell_Rank_Difficulty(int rank)
{
	switch (rank) {
		case SHELL_RANK_GOLD: return("HARD");
		case SHELL_RANK_SILVER: return("MEDIUM");
		case SHELL_RANK_BRONZE: return("EASY");
	}
	return("UNRANKED");
}


unsigned Shell_Rank_Color(int rank)
{
	return(rank >= 0 && rank < SHELL_RANK_COUNT ? MedalFace[rank] : SHELL_MUTED);
}


void Shell_Draw_Medal(ShellCanvasClass & canvas, float cx, float cy, float r, int rank)
{
	bool const ranked = rank >= 0 && rank < SHELL_RANK_COUNT;

	if (!ranked) {
		float const thick = std::max(1.5f, r * 0.13f);
		float const tick[] = {cx - r * 0.38f, cy + r * 0.02f, cx - r * 0.10f, cy + r * 0.30f, cx + r * 0.40f, cy - r * 0.28f};
		canvas.Ellipse(cx, cy, r, r, SHELL_PANEL2);
		canvas.Ellipse_Outline(cx, cy, r - thick / 2.0f, r - thick / 2.0f, thick, SHELL_MUTED);
		canvas.Polyline(tick, 3, thick, SHELL_SOFT);
		return;
	}

	static unsigned const _rib[3] = {0x476895u, 0x9DAEB1u, 0xCC9428u};
	char const * const glyph = (rank == SHELL_RANK_GOLD) ? "MEDAL_STAR" : (rank == SHELL_RANK_SILVER ? "MEDAL_CHEV2" : "MEDAL_CHEV1");
	canvas.Draw_Sculpted_Medal(cx, cy, r, rank, _rib[rank], glyph, 0.0f, r >= 64.0f, 0, false);
}


ShellCampaignTallyType Shell_Campaign_Tally(int campaign)
{
	return(Tally_Of(Rows_Of(campaign)));
}


std::vector<ShellMissionStandingType> Shell_Campaign_Standing(int campaign)
{
	std::vector<ShellMissionStandingType> standing;
	for (MissionRowType const & row : Rows_Of(campaign)) {
		ShellMissionStandingType mission;
		mission.Map = row.Info.Map;
		mission.Code = row.Info.Code;
		mission.Name = row.Info.Name;
		mission.Number = row.Info.Number;
		mission.Completed = row.Record.Completed;
		mission.Locked = row.State == MISSION_LOCKED;
		standing.push_back(mission);
	}
	return(standing);
}


static int Start_Row(MissionRowType & row, int campaign, bool nod, int difficulty);


void Shell_Missions_Holo_Shoot(char const * folder, char const * scheme, int campaign, bool nod, char const * title)
{
	bool const fs = (title != nullptr && _strnicmp(title, "FIRESTORM", 9) == 0);
	if (fs && nod && Tally_Of(Rows_Of(campaign)).Done == 0) {
		Profiles.Record_Mission_Won(campaign, "FSNOD01.MAP", 120, DIFF_EASY, DIFF_EASY);
		Profiles.Record_Mission_Won(campaign, "FSNOD02.MAP", 263, DIFF_EASY, DIFF_EASY);
	}
	MissionsScreenClass screen(campaign, nod, title);
	char const * const page = fs ? "missions_fs" : "missions";
	struct ShotContext {
		char const * Folder;
		bool Difficulty;
	} context = {folder, fs && nod};
	screen.Holo_Shot_Page(folder, page, scheme, [](ShellScreenClass & shown, void * data) {
		auto const & shot = *static_cast<ShotContext *>(data);
		if (shot.Difficulty) {
			DifficultyScreenClass dialog(DIFF_NORMAL);
			dialog.Begin();
			dialog.Holo_Shot_Passes(36);
			dialog.Holo_Shot_Still(shot.Folder, "p2_missions_difficulty");
			bool const keys = dialog.Shot_Key(VK_RIGHT) == -1 && dialog.Shot_Key(VK_RETURN) == DIFF_HARD + 1;
			bool const cancel = dialog.Shot_Key(VK_ESCAPE) == 0;
			DebugString("HoloInput: difficulty navigation and cancel: %s\n", keys && cancel ? "ok" : "FAILED");
			dialog.End();
		}
		shown.Shot_Key(VK_DOWN);
		shown.Shot_Hover(HIT_BACK, 0);
	}, &context, "selection");
	screen.Stop_Feed();
}


int Shell_Missions_Screen(int campaign, bool nod, char const * title)
{
	if (!Shell_Dialogs_Available() || !Shell_Menu_Available()) {
		return(-1);
	}

	MissionsScreenClass screen(campaign, nod, title);
	int const run = screen.Run();
	screen.Stop_Feed();
	if (run != 1) {
		return(0);
	}

	return(Start_Row(screen.Chosen(), campaign, nod, screen.Chosen_Difficulty()));
}


/// <summary>
/// The map selection stage a mission started from the record carries on from when won, or -1
/// where the campaign map has no place for it (campaignback.h Campaign_Pick_Stage).
/// </summary>
static int Row_Stage(MissionRowType const & row, int campaign, bool nod)
{
	std::string const scenario = row.Info.Map + ".MAP";
	bool const opening = campaign >= 0 && campaign < Campaigns.Count() && Campaigns[campaign] != nullptr && _stricmp(Campaigns[campaign]->ScenarioName, scenario.c_str()) == 0;
	return(Campaign_Pick_Stage(opening, opening ? -1 : Shell_Campaign_Stage(nod, scenario.c_str())));
}


/// <summary>
/// Starts a mission picked on the record, or the campaign's next one from the main menu.
/// </summary>
static int Start_Row(MissionRowType & row, int campaign, bool nod, int difficulty)
{
	// The mission is started the way a campaign is, in place of the campaign's opening mission.
	std::string const scenario = row.Info.Map + ".MAP";

	// The movies that lead into the mission are played ahead of it, however it is started.
	Find_Movies(row, campaign, nod);

	/*
	 * Any mission picked here, won before, passed by or the one the campaign has reached, is
	 * the campaign picked up there: winning it leads on to the map selection and the next
	 * mission as it does the first time, so it needs its place on the campaign map. The
	 * opening mission's place is the map's first stage. Only a mission the campaign map does
	 * not know is a one-off, since there is nowhere to lead on from (campaignback.h).
	 */
	int const stage = Row_Stage(row, campaign, nod);
	if (stage >= 0) {
		Preselect_Mission_Continue(campaign, scenario.c_str(), row.Info.Number, difficulty, stage);
		Preselect_Mission_Lead_In(row.LeadIn[0].c_str(), row.LeadIn[1].c_str());
		return(1);
	}

	DebugString("Mission record: %s has no place on the campaign map; played as a one-off\n", scenario.c_str());
	Preselect_Mission_Replay(campaign, scenario.c_str(), row.Info.Number, difficulty);
	Preselect_Mission_Lead_In(row.LeadIn[0].c_str(), row.LeadIn[1].c_str());
	return(1);
}


ShellCampaignNextType Shell_Campaign_Next(int campaign)
{
	ShellCampaignNextType next;
	ShellCampaignTallyType tally;
	Shell_Campaign_Summary(campaign, next, tally);
	return(next);
}


void Shell_Campaign_Summary(int campaign, ShellCampaignNextType & next, ShellCampaignTallyType & tally)
{
	std::vector<MissionRowType> const rows = Rows_Of(campaign);
	tally = Tally_Of(rows);
	next = ShellCampaignNextType();
	for (MissionRowType const & row : rows) {
		next.Total++;
		if (row.Record.Completed) next.Done++;
		if (row.Record.Completed || row.Record.Attempted) next.UnderWay = true;
		if (row.Record.LastCompleted > next.Last) {
			next.Last = row.Record.LastCompleted;
			next.LastName = row.Info.Name;
		}
	}
	int const at = Next_Row(rows);
	if (at >= 0) {
		MissionRowType const & row = rows[(size_t)at];
		next.Valid = true;
		next.Code = row.Info.Code;
		next.Name = row.Info.Name;
		next.Difficulty = Offered_Difficulty(row.Record);
	}
}


int Shell_Campaign_Continue(int campaign, bool nod, int difficulty)
{
	std::vector<MissionRowType> rows = Rows_Of(campaign);
	int const next = Next_Row(rows);
	return(next >= 0 ? Start_Row(rows[(size_t)next], campaign, nod, difficulty) : 0);
}


void Shell_Missions_Start_Probe(int campaign, bool nod)
{
	static char const * const _states[] = {"completed", "passed", "next", "locked"};
	int missions = 0;
	int one_off = 0;
	for (MissionRowType const & row : Rows_Of(campaign)) {
		int const stage = Row_Stage(row, campaign, nod);
		missions++;
		if (stage < 0) one_off++;
		DebugString("[MISSIONSTART] campaign=%d nod=%d number=%d map=%s state=%s stage=%d start=%s\n", campaign, (int)nod, row.Info.Number,
			row.Info.Map.c_str(), _states[(int)row.State], stage, stage >= 0 ? "leads_on" : "one_off");
	}
	DebugString("[MISSIONSTART] campaign=%d nod=%d missions=%d leads_on=%d one_off=%d\n", campaign, (int)nod, missions, missions - one_off, one_off);
}


bool Shell_Missions_Replay_Bench(int campaign, bool nod, char const * scenario_name)
{
	if (scenario_name == nullptr || scenario_name[0] == '\0') {
		return(false);
	}
	Profiles.Record_Mission_Won(campaign, scenario_name, 60, DIFF_NORMAL, DIFF_NORMAL);
	std::string const wanted = Bare_Map(scenario_name);
	for (MissionRowType & row : Rows_Of(campaign)) {
		if (row.Info.Map == wanted) {
			bool const completed = row.State == MISSION_COMPLETED;
			int const started = Start_Row(row, campaign, nod, DIFF_NORMAL);
			DebugString("[REPLAYADV] pick campaign=%d nod=%d map=%s completed=%d started=%d\n",
				campaign, (int)nod, row.Info.Map.c_str(), (int)completed, started);
			return(completed && started == 1);
		}
	}
	return(false);
}
