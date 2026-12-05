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

#include "campaign.h"
#include "ccfile.h"
#include "ccini.h"
#include "globals.h"
#include "goptions.h"
#include "ini.h"
#include "init.h"
#include "intro.h"
#include "movie.h"
#include "moviestill.h"
#include "options.h"
#include "profile.h"
#include "shellmapsel.h"
#include "shellmenu.h"
#include "shellscreen.h"
#include "vector.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>


namespace {

float const PI = 3.14159265f;

unsigned const FACTION_GDI = SHELL_AMBER;
unsigned const FACTION_NOD = SHELL_RED;

// The metals a medal's disc is filled with, and the dark its mark is drawn in.
unsigned const MedalFace[SHELL_RANK_COUNT] = {0xC47A3F, 0xC9D1D9, 0xE8B93D};
unsigned const MedalMark = 0x14171B;

// What a click or the wheel lands on.
enum MissionsHitType {
	HIT_BACK = 1,
	HIT_ROW,
	HIT_LIST,
	HIT_DIFFICULTY,
	HIT_REPLAY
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

	// The movies that lead into the mission, worked out the first time they are wanted: the
	// two the mission before it closes on, then the two it opens on itself. Named with ".VQA".
	bool MoviesKnown = false;
	std::string LeadIn[2];
	std::string Opening[2];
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
		VQType const movie = ini.Get_VQType("Basic", entries[index], VQ_NONE);
		if (movie != VQ_NONE && (int)movie < Movies.Count()) {
			names[index] = std::string(Movies[movie]) + ".VQA";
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
	Read_Movies(Shell_Campaign_Predecessor(nod, scenario.c_str()), "PostScore", "PreMapSelect", row.LeadIn);
	Read_Movies(scenario, "Intro", "Brief", row.Opening);

	if (row.Opening[0].empty() && row.Opening[1].empty() && row.LeadIn[0].empty() && row.LeadIn[1].empty() && row.Info.Number == 1
		&& campaign >= 0 && campaign < Campaigns.Count() && Campaigns[campaign] != nullptr && Campaigns[campaign]->CDNumber < 2) {
		row.Opening[0] = Side_Intro(Campaigns[campaign]->CDNumber);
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


ShellCampaignTallyType Tally_Of(std::vector<MissionRowType> const & rows)
{
	ShellCampaignTallyType tally;
	int counted = 0;
	int won = 0;

	for (MissionRowType const & row : rows) {
		if (row.Info.Number != counted) {
			counted = row.Info.Number;
			tally.Total++;
			won = 0;
		}
		if (!row.Record.Completed) continue;

		if (won != row.Info.Number) {
			won = row.Info.Number;
			tally.Done++;
		}
		if (row.Record.BestDifficulty >= 0 && row.Record.BestDifficulty < SHELL_RANK_COUNT) {
			tally.Medals[row.Record.BestDifficulty]++;
		} else {
			tally.Unranked++;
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
		}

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
		virtual void Wheel(int id, int arg, int steps) override;
		virtual int Abandoned(void) override {return(0);}
		virtual bool Header_Nod(void) const override {return(Nod);}

	private:
		void Select(int index);
		void Move(int direction);
		void Step_Difficulty(int direction);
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
		int Visible;
		int Difficulty;

		// A still from the movie that leads into the mission in view, kept while it stays in
		// view. A movie leaves a still behind once it has been watched; until then there is none.
		void Find_Still(void);
		int StillFor;
		std::vector<uint32_t> StillPixels;
		int StillWidth;
		int StillHeight;
		std::string StillName;
};


void MissionsScreenClass::Find_Still(void)
{
	if (StillFor == Selected) {
		return;
	}
	StillFor = Selected;
	StillPixels.clear();
	StillWidth = StillHeight = 0;
	StillName.clear();
	if (Selected < 0) {
		return;
	}

	// The last movie before the briefing is the one the briefing shows, so it is looked for
	// first; the others stand in for it.
	MissionRowType & row = Rows[Selected];
	Find_Movies(row, Campaign, Nod);
	std::string const * const order[] = {&row.Opening[1], &row.Opening[0], &row.LeadIn[1], &row.LeadIn[0]};
	for (std::string const * name : order) {
		if (name->empty()) continue;
		if (StillName.empty()) StillName = *name;
		if (Movie_Still_Get(name->c_str(), StillPixels, StillWidth, StillHeight) && !StillPixels.empty() && StillWidth > 0 && StillHeight > 0) {
			StillName = *name;
			return;
		}
		StillPixels.clear();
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
	ProfileMissionType const & record = Rows[index].Record;
	if (record.LastDifficulty >= 0) {
		Difficulty = record.LastDifficulty;
	} else if (record.BestDifficulty >= 0) {
		Difficulty = record.BestDifficulty;
	} else {
		Difficulty = std::clamp(Options.Difficulty, 0, SHELL_RANK_COUNT - 1);
	}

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


void MissionsScreenClass::Step_Difficulty(int direction)
{
	Difficulty = (Difficulty + direction + SHELL_RANK_COUNT) % SHELL_RANK_COUNT;
}


int MissionsScreenClass::Click(int id, int arg, int direction)
{
	switch (id) {
		case HIT_BACK:
			return(0);
		case HIT_ROW:
			Select(arg);
			return(-1);
		case HIT_DIFFICULTY:
			Step_Difficulty(direction);
			return(-1);
		case HIT_REPLAY:
			return(Selected >= 0 ? 1 : -1);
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
		case VK_LEFT:
			if (Selected >= 0) Step_Difficulty(-1);
			return(-1);
		case VK_RIGHT:
			if (Selected >= 0) Step_Difficulty(1);
			return(-1);
		case VK_RETURN:
		case 'R':
			return(Selected >= 0 ? 1 : -1);
	}
	return(-1);
}


void MissionsScreenClass::Wheel(int id, int, int steps)
{
	if (id == HIT_LIST || id == HIT_ROW) {
		Scroll = std::clamp(Scroll - steps, 0, std::max(0, (int)Rows.size() - Visible));
	}
}


void MissionsScreenClass::Render_List(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Panel(canvas, x, y, w, h);
	float top = Panel_Head(canvas, x, y, w, "MSN", "MISSIONS", Nod ? FACTION_NOD : FACTION_GDI);

	// The columns, from the left: number, name, place, medal and difficulty, best time.
	float const cnumber = x + 36.0f;
	float const cname = x + 200.0f;
	float const cplace = x + 1010.0f;
	float const cmedal = x + 1560.0f;
	float const ctime = x + w - 40.0f;

	canvas.Text(cnumber, top + 18.0f, "NO.", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	canvas.Text(cname, top + 18.0f, "MISSION", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	canvas.Text(cplace, top + 18.0f, "PLACE", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	canvas.Text(cmedal, top + 18.0f, "MEDAL " SHELL_DOT " DIFFICULTY", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	canvas.Text(ctime, top + 18.0f, "BEST TIME", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
	top += 58.0f;
	canvas.Fill(x, top, w, 2.0f, SHELL_RULE);
	top += 6.0f;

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

		if (selected || hover) {
			canvas.Fill(x + 6.0f, ry + 2.0f, w - 12.0f, rowh - 4.0f, selected ? SHELL_WHITE : SHELL_PANEL2);
		}

		unsigned ink = selected ? SHELL_BLACK : (done ? SHELL_WHITE : SHELL_SOFT);
		unsigned soft = selected ? SHELL_RULE : (done ? SHELL_SOFT : SHELL_MUTED);
		float const ty = ry + (rowh - 32.0f) / 2.0f;

		canvas.Text(cnumber, ty + 2.0f, row.Info.Code.c_str(), SHELL_FONT_MONO, 26.0f, row.State == MISSION_LOCKED ? SHELL_RULE2 : ink);

		if (row.State == MISSION_LOCKED) {
			// What lies beyond the next mission is not given away.
			Icon(canvas, SHELL_ICON_LOCK, cname + 14.0f, ry + rowh / 2.0f, 14.0f, SHELL_RULE2);
			canvas.Text(cname + 48.0f, ty + 4.0f, "CLASSIFIED", SHELL_FONT_MONO, 22.0f, SHELL_RULE2, SHELL_ALIGN_LEFT, 0.14f);
			continue;
		}

		canvas.Text(cname, ty, Fit(canvas, Shell_Upper(row.Info.Name.c_str()).c_str(), SHELL_FONT_BODY_BOLD, 28.0f, cplace - cname - 32.0f).c_str(), SHELL_FONT_BODY_BOLD, 28.0f, ink);

		if (!row.Info.Place.empty()) {
			std::string place = (row.Info.Approx ? "~ " : "") + row.Info.Place;
			canvas.Text(cplace, ty + 2.0f, Fit(canvas, place.c_str(), SHELL_FONT_BODY, 26.0f, cmedal - cplace - 32.0f).c_str(), SHELL_FONT_BODY, 26.0f, soft);
		} else {
			canvas.Text(cplace, ty + 2.0f, SHELL_EN_DASH, SHELL_FONT_BODY, 26.0f, soft);
		}

		if (done) {
			int const rank = row.Record.BestDifficulty;
			Shell_Draw_Medal(canvas, cmedal + 20.0f, ry + rowh / 2.0f, 24.0f, rank);
			std::string label = Shell_Rank_Name(rank);
			if (rank >= 0) {
				label += std::string(" " SHELL_DOT " ") + Shell_Rank_Difficulty(rank);
			}
			canvas.Text(cmedal + 58.0f, ty + 4.0f, label.c_str(), SHELL_FONT_MONO, 22.0f, ink, SHELL_ALIGN_LEFT, 0.1f);
			canvas.Text(ctime, ty + 2.0f, Clock(row.Record.BestSeconds).c_str(), SHELL_FONT_MONO, 26.0f, ink, SHELL_ALIGN_RIGHT);
		} else {
			// Reached but not won: no medal yet, and it can be played all the same.
			bool const next = row.State == MISSION_NEXT;
			canvas.Text(cmedal + 58.0f, ty + 4.0f, next ? "NEXT " SHELL_DOT " NOT COMPLETED" : "NOT COMPLETED", SHELL_FONT_MONO, 22.0f, selected ? SHELL_BLACK : (next ? SHELL_AMBER : SHELL_MUTED), SHELL_ALIGN_LEFT, 0.1f);
			canvas.Text(ctime, ty + 2.0f, SHELL_EN_DASH, SHELL_FONT_MONO, 26.0f, soft, SHELL_ALIGN_RIGHT);
		}
		Hit(x, ry, w, rowh, HIT_ROW, index);
	}

	// A list longer than the panel shows how far down it is.
	if (count > Visible) {
		float const track = Visible * rowh;
		float const bar = std::max(40.0f, track * Visible / count);
		float const at = (track - bar) * Scroll / std::max(1, count - Visible);
		canvas.Fill(x + w - 8.0f, top + at, 4.0f, bar, SHELL_RULE2);
	}
}


void MissionsScreenClass::Render_Detail(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Panel(canvas, x, y, w, h);
	float top = Panel_Head(canvas, x, y, w, "RNK", "MISSION RECORD", Nod ? FACTION_NOD : FACTION_GDI);
	float const cx = x + w / 2.0f;

	if (Selected < 0) {
		canvas.Ellipse_Outline(cx, top + 300.0f, 120.0f, 120.0f, 6.0f, SHELL_RULE2);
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
	float const sh = 380.0f;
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
	canvas.Frame(sx, sy, sw, sh, 2.0f, SHELL_RULE2);
	if (!StillName.empty()) {
		std::string feed = "FEED " SHELL_DOT " " + Shell_Upper(StillName.substr(0, StillName.rfind('.')).c_str());
		float const fw = canvas.Measure(feed.c_str(), SHELL_FONT_MONO, 20.0f, 0.14f) + 32.0f;
		canvas.Fill(sx, sy + sh - 44.0f, fw, 44.0f, SHELL_BLACK, 200);
		canvas.Text(sx + 16.0f, sy + sh - 34.0f, feed.c_str(), SHELL_FONT_MONO, 20.0f, SHELL_SOFT, SHELL_ALIGN_LEFT, 0.14f);
	}

	// The medal, with its rank and what it was earned on beside it.
	float const my = sy + sh + 30.0f;
	float const tx = sx + 164.0f;
	if (done) {
		Shell_Draw_Medal(canvas, sx + 64.0f, my + 64.0f, 64.0f, rank);
		canvas.Text(tx, my + 8.0f, Shell_Rank_Name(rank), SHELL_FONT_DISPLAY, 52.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.14f);
		std::string won = rank >= 0 ? std::string("BEST WIN ON ") + Shell_Rank_Difficulty(rank) : (row.Record.Unrated ? std::string("UNRATED " SHELL_DOT " CHEATS WERE USED") : std::string("WON BEFORE MEDALS WERE KEPT"));
		canvas.Text(tx, my + 86.0f, won.c_str(), SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	} else {
		// No medal yet: an empty place for one, and what playing the mission from here does.
		canvas.Ellipse_Outline(sx + 64.0f, my + 64.0f, 61.0f, 61.0f, 6.0f, SHELL_RULE2);
		canvas.Text(tx, my + 8.0f, "NOT COMPLETED", SHELL_FONT_DISPLAY, 52.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.14f);
		char const * const what = Chosen_Continues() ? "NEXT MISSION " SHELL_DOT " THE CAMPAIGN CARRIES ON FROM HERE" : "PASSED BY " SHELL_DOT " PLAYED AS A ONE-OFF";
		canvas.Text(tx, my + 86.0f, Fit(canvas, what, SHELL_FONT_MONO, 22.0f, x + w - 60.0f - tx, 0.14f).c_str(), SHELL_FONT_MONO, 22.0f, Chosen_Continues() ? SHELL_AMBER : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	}

	float ly = my + 128.0f + 30.0f;
	canvas.Fill(x + 60.0f, ly, w - 120.0f, 2.0f, SHELL_RULE);
	ly += 34.0f;
	std::string number = "MISSION " + row.Info.Code;
	canvas.Text(x + 60.0f, ly, number.c_str(), SHELL_FONT_MONO, 22.0f, Nod ? FACTION_NOD : FACTION_GDI, SHELL_ALIGN_LEFT, 0.14f);
	ly += 40.0f;
	canvas.Text(x + 60.0f, ly, Fit(canvas, Shell_Upper(row.Info.Name.c_str()).c_str(), SHELL_FONT_DISPLAY, 38.0f, w - 120.0f, 0.06f).c_str(), SHELL_FONT_DISPLAY, 38.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.06f);
	ly += 62.0f;
	if (!row.Info.Place.empty()) {
		std::string place = (row.Info.Approx ? "~ " : "") + row.Info.Place;
		canvas.Text(x + 60.0f, ly, Fit(canvas, place.c_str(), SHELL_FONT_BODY, 28.0f, w - 120.0f).c_str(), SHELL_FONT_BODY, 28.0f, SHELL_SOFT);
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
		{"LAST WON ON", done && row.Record.LastDifficulty >= 0 ? std::string(Shell_Rank_Difficulty(row.Record.LastDifficulty)) : std::string(SHELL_EN_DASH)},
		{"TIMES WON", wins},
	};
	for (auto const & fact : facts) {
		canvas.Text(x + 60.0f, ly + 4.0f, fact.Label, SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		canvas.Text(x + w - 60.0f, ly, fact.Value.c_str(), SHELL_FONT_MONO, 28.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT);
		ly += 54.0f;
	}

	// Playing it again: the difficulty to play on, and the medal a win on it is worth.
	float const by = y + h - 60.0f - 104.0f;
	float const dy = by - 24.0f - 88.0f;
	canvas.Text(x + 60.0f, dy - 44.0f, done ? "REPLAY DIFFICULTY" : "DIFFICULTY", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	std::string worth = std::string("A WIN IS WORTH ") + Shell_Rank_Name(Difficulty);
	canvas.Text(x + w - 60.0f, dy - 44.0f, worth.c_str(), SHELL_FONT_MONO, 22.0f, Difficulty > rank ? SHELL_GREEN : SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.1f);
	Cycler(canvas, x + 60.0f, dy, w - 120.0f, 88.0f, Shell_Rank_Difficulty(Difficulty), HIT_DIFFICULTY, 0);
	Shell_Draw_Medal(canvas, x + w - 60.0f - SHELL_CYCLER_ARROW - 30.0f, dy + 44.0f, 22.0f, Difficulty);
	Button(canvas, x + 60.0f, by, w - 120.0f, 104.0f, done ? "REPLAY MISSION" : (Chosen_Continues() ? "CONTINUE CAMPAIGN" : "START MISSION"), HIT_REPLAY, 0, true);
}


void MissionsScreenClass::Render_Summary(ShellCanvasClass & canvas, float x, float y)
{
	char text[48];
	snprintf(text, sizeof(text), "%d / %d", Tally.Done, Tally.Total);
	canvas.Text(x, y - 4.0f, "COMPLETE", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	canvas.Text(x, y + 24.0f, text, SHELL_FONT_DISPLAY, 40.0f, SHELL_WHITE);
	x += 260.0f;

	for (int rank = SHELL_RANK_GOLD; rank >= SHELL_RANK_BRONZE; rank--) {
		Shell_Draw_Medal(canvas, x + 26.0f, y + 46.0f, 24.0f, rank);
		snprintf(text, sizeof(text), "%d", Tally.Medals[rank]);
		canvas.Text(x + 68.0f, y - 4.0f, Shell_Rank_Name(rank), SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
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
	char fraction[32];
	snprintf(fraction, sizeof(fraction), "%d / %d", Tally.Done, Tally.Total);
	std::string profile = Shell_Upper(Shell_From_Ansi(Profiles.Name().c_str()).c_str());
	std::string title = Title + " " SHELL_DOT " MISSIONS";
	Header(canvas, title.c_str(), "CAM 02 " SHELL_DOT " MISSION RECORD", {
		{"PROFILE", profile, SHELL_WHITE, SHELL_BLACK, SHELL_ICON_PERSON},
		{"COMPLETE", fraction, Nod ? FACTION_NOD : FACTION_GDI, SHELL_BLACK},
	});

	float const top = SHELL_BODY_Y;
	float const bottom = 1800.0f;
	float const gap = 24.0f;
	float const detailw = 1180.0f;
	float const listw = SHELL_CONTENT_W - detailw - gap;

	Render_List(canvas, SHELL_MARGIN, top, listw, bottom - top);
	Render_Detail(canvas, SHELL_MARGIN + listw + gap, top, detailw, bottom - top);
	Render_Summary(canvas, SHELL_MARGIN, bottom + 44.0f);

	// The way out, and the keys that work here.
	float const by = SHELL_DESIGN_HEIGHT - 80.0f - 96.0f;
	Button(canvas, SHELL_MARGIN + SHELL_CONTENT_W - 560.0f, by, 560.0f, 96.0f, "BACK", HIT_BACK, 0, false);
	canvas.Text(SHELL_MARGIN, by + 34.0f, "\xE2\x86\x91 \xE2\x86\x93  MISSION     " SHELL_LCHEVRON " " SHELL_RCHEVRON "  DIFFICULTY     ENTER  PLAY     ESC  BACK",
		SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
}

}


char const * Shell_Rank_Name(int rank)
{
	switch (rank) {
		case SHELL_RANK_GOLD: return("GOLD");
		case SHELL_RANK_SILVER: return("SILVER");
		case SHELL_RANK_BRONZE: return("BRONZE");
	}
	return("COMPLETED");
}


char const * Shell_Rank_Difficulty(int rank)
{
	switch (rank) {
		case SHELL_RANK_GOLD: return("HARD");
		case SHELL_RANK_SILVER: return("NORMAL");
		case SHELL_RANK_BRONZE: return("EASY");
	}
	return("");
}


unsigned Shell_Rank_Color(int rank)
{
	return(rank >= 0 && rank < SHELL_RANK_COUNT ? MedalFace[rank] : SHELL_MUTED);
}


/// <summary>
/// Draws a medal: a plain disc in the rank's metal with a dark mark on it. Gold carries a
/// star, silver two chevrons and bronze one, so the ranks differ by shape as well as by
/// metal. A mission with no rank gets an open ring with a tick: completed, medal unknown.
/// </summary>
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

	canvas.Ellipse(cx, cy, r, r, MedalFace[rank]);

	if (rank == SHELL_RANK_GOLD) {
		float star[20];
		for (int point = 0; point < 10; point++) {
			float const reach = (point % 2 == 0) ? r * 0.68f : r * 0.29f;
			float const angle = -PI / 2.0f + point * PI / 5.0f;
			star[point * 2] = cx + cosf(angle) * reach;
			star[point * 2 + 1] = cy + r * 0.04f + sinf(angle) * reach;
		}
		canvas.Polygon_Any(star, 10, MedalMark);
		return;
	}

	// One chevron for bronze, two for silver, each a solid band pointing up.
	int const bars = rank == SHELL_RANK_SILVER ? 2 : 1;
	float const half = r * 0.50f;
	float const rise = r * 0.36f;
	float const band = r * 0.24f;
	for (int bar = 0; bar < bars; bar++) {
		float const apex = cy - rise / 2.0f - band / 2.0f + (bars == 2 ? (bar == 0 ? -r * 0.21f : r * 0.21f) : 0.0f);
		float const chevron[] = {
			cx, apex,
			cx + half, apex + rise,
			cx + half, apex + rise + band,
			cx, apex + band,
			cx - half, apex + rise + band,
			cx - half, apex + rise,
		};
		canvas.Polygon_Any(chevron, 6, MedalMark);
	}
}


ShellCampaignTallyType Shell_Campaign_Tally(int campaign)
{
	return(Tally_Of(Rows_Of(campaign)));
}


int Shell_Missions_Screen(int campaign, bool nod, char const * title)
{
	if (!Shell_Dialogs_Available() || !Shell_Menu_Available()) {
		return(-1);
	}

	MissionsScreenClass screen(campaign, nod, title);
	if (screen.Run() != 1) {
		return(0);
	}

	// The mission is started the way a campaign is, in place of the campaign's opening mission.
	MissionRowType & row = screen.Chosen();
	std::string const scenario = row.Info.Map + ".MAP";

	// The movies that lead into the mission are played ahead of it, however it is started.
	Find_Movies(row, campaign, nod);

	/*
	 * The mission the campaign has reached but not won is the campaign itself, picked up
	 * where it stands: winning it leads on, so it needs its place on the campaign map. The
	 * opening mission's place is the map's first stage. Any other mission is a one-off, as
	 * is the next one should the campaign map not know it.
	 */
	if (screen.Chosen_Continues()) {
		int stage = -1;
		if (campaign >= 0 && campaign < Campaigns.Count() && Campaigns[campaign] != nullptr && _stricmp(Campaigns[campaign]->ScenarioName, scenario.c_str()) == 0) {
			stage = 0;
		} else {
			stage = Shell_Campaign_Stage(nod, scenario.c_str());
		}
		if (stage >= 0) {
			Preselect_Mission_Continue(campaign, scenario.c_str(), row.Info.Number, screen.Chosen_Difficulty(), stage);
			Preselect_Mission_Lead_In(row.LeadIn[0].c_str(), row.LeadIn[1].c_str());
			return(1);
		}
	}

	Preselect_Mission_Replay(campaign, scenario.c_str(), row.Info.Number, screen.Chosen_Difficulty());
	Preselect_Mission_Lead_In(row.LeadIn[0].c_str(), row.LeadIn[1].c_str());
	return(1);
}
