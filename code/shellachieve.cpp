/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "shellachieve.h"

#include "achievements.h"
#include "keyboard.h"
#include "profile.h"
#include "shellmenu.h"
#include "shellmissions.h"
#include "shellscreen.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>


namespace {

float const PI = 3.14159265f;

unsigned const FACTION_GDI = SHELL_AMBER;
unsigned const FACTION_NOD = SHELL_RED;
unsigned const MEDAL_MARK = 0x14171B;
unsigned const LOCKED_FACE = 0x15181C;
unsigned const LOCKED_RING = 0x2A3036;
unsigned const LOCKED_INK = 0x4A5058;
unsigned const HIDDEN_FACE = 0x0E1013;

int const TAB_COUNT = ACH_CAT_COUNT + 1;
int const TAB_COLUMNS = 6;
int const TAB_ROWS = 2;
int const COLUMNS = 3;
int const ROWS = 5;

float const TAB_Y = 328.0f;
float const TAB_H = 72.0f;
float const TAB_GAP = 12.0f;
float const STRIP_H = 124.0f;
float const GRID_BOTTOM = 1900.0f;
float const CARD_GAP = 20.0f;
float const SCROLL_GUTTER = 40.0f;

float const EMBLEM_R = 46.0f;
float const CARD_PAD = 28.0f;
float const TITLE_SIZE = 32.0f;
float const TITLE_MIN = 24.0f;
float const TITLE_FROM_TOP = 24.0f;
float const DESCRIPTION_FROM_TOP = 76.0f;
float const LINE_SPACING = 1.3f;
float const STATUS_FROM_FOOT = 64.0f;
float const GAUGE_H = 10.0f;

enum AchHitType {
	HIT_BACK = 1,
	HIT_TAB,
	HIT_FILTER,
	HIT_CARD,
	HIT_SCROLL,
	HIT_PAGE
};

enum FilterType {
	FILTER_ALL,
	FILTER_DONE,
	FILTER_OPEN,

	FILTER_COUNT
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


// The colour of the side an entry belongs to, or 0 for an entry that belongs to neither.
unsigned Faction_Color(AchievementDefType const & def)
{
	if (def.Category == ACH_CAT_GDI) return(FACTION_GDI);
	if (def.Category == ACH_CAT_NOD) return(FACTION_NOD);
	if (def.Category == ACH_CAT_FIRESTORM) {
		std::string campaign = def.Condition("Campaign");
		bool gdi = campaign.find("GDI") != std::string::npos;
		bool nod = campaign.find("NOD") != std::string::npos;
		if (gdi && !nod) return(FACTION_GDI);
		if (nod && !gdi) return(FACTION_NOD);
	}
	return(0);
}


int Rank_Of(int tier)
{
	return(tier == ACH_TIER_SILVER ? SHELL_RANK_SILVER : (tier == ACH_TIER_GOLD ? SHELL_RANK_GOLD : SHELL_RANK_BRONZE));
}


unsigned Tier_Color(int tier)
{
	return(tier == ACH_TIER_SINGLE ? SHELL_SOFT : Shell_Rank_Color(Rank_Of(tier)));
}


// A tier's medal: plain disc and chevrons or star, as on the mission record. A single is a steel
// disc with a white ring.
void Draw_Tier(ShellCanvasClass & canvas, float cx, float cy, float r, int tier)
{
	if (tier == ACH_TIER_SINGLE) {
		canvas.Ellipse(cx, cy, r, r, SHELL_PANEL2);
		canvas.Ellipse_Outline(cx, cy, r - r * 0.07f, r - r * 0.07f, std::max(2.0f, r * 0.14f), SHELL_WHITE);
		canvas.Ellipse(cx, cy, r * 0.28f, r * 0.28f, SHELL_SOFT);
		return;
	}
	Shell_Draw_Medal(canvas, cx, cy, r, Rank_Of(tier));
}


void Chevron(ShellCanvasClass & canvas, float cx, float cy, float s, unsigned ink)
{
	float const points[] = {
		cx, cy - 0.55f * s,
		cx + 0.85f * s, cy + 0.05f * s,
		cx + 0.85f * s, cy + 0.42f * s,
		cx, cy - 0.18f * s,
		cx - 0.85f * s, cy + 0.42f * s,
		cx - 0.85f * s, cy + 0.05f * s,
	};
	canvas.Polygon_Any(points, 6, ink);
}


void Star(ShellCanvasClass & canvas, float cx, float cy, float s, unsigned ink)
{
	float points[20];
	for (int point = 0; point < 10; point++) {
		float reach = (point % 2 == 0) ? s * 0.98f : s * 0.40f;
		float angle = -PI / 2.0f + point * PI / 5.0f;
		points[point * 2] = cx + cosf(angle) * reach;
		points[point * 2 + 1] = cy + s * 0.05f + sinf(angle) * reach;
	}
	canvas.Polygon_Any(points, 10, ink);
}


// Draws a glyph by name in a box about 2 * s across, in vector shapes. hole is the colour the
// glyph's cut-outs show, which is the disc behind it.
void Draw_Glyph(ShellCanvasClass & canvas, std::string const & glyph, float cx, float cy, float s, unsigned ink, unsigned hole)
{
	float const t = std::max(2.0f, s * 0.16f);

	if (glyph == "CHEVRON") {
		Chevron(canvas, cx, cy - s * 0.30f, s, ink);
		Chevron(canvas, cx, cy + s * 0.30f, s, ink);
	} else if (glyph == "STAR") {
		Star(canvas, cx, cy, s, ink);
	} else if (glyph == "TARGET") {
		canvas.Ellipse_Outline(cx, cy, s * 0.88f, s * 0.88f, t, ink);
		canvas.Ellipse_Outline(cx, cy, s * 0.50f, s * 0.50f, t, ink);
		canvas.Ellipse(cx, cy, s * 0.17f, s * 0.17f, ink);
		canvas.Line(cx, cy - s, cx, cy - s * 0.55f, t, ink);
		canvas.Line(cx, cy + s, cx, cy + s * 0.55f, t, ink);
		canvas.Line(cx - s, cy, cx - s * 0.55f, cy, t, ink);
		canvas.Line(cx + s, cy, cx + s * 0.55f, cy, t, ink);
	} else if (glyph == "SHIELD") {
		float const points[] = {cx - 0.78f * s, cy - 0.85f * s, cx + 0.78f * s, cy - 0.85f * s, cx + 0.78f * s, cy + 0.10f * s, cx, cy + 0.98f * s, cx - 0.78f * s, cy + 0.10f * s};
		canvas.Polygon(points, 5, ink);
		canvas.Line(cx, cy - 0.55f * s, cx, cy + 0.55f * s, t, hole);
		canvas.Line(cx - 0.42f * s, cy - 0.12f * s, cx + 0.42f * s, cy - 0.12f * s, t, hole);
	} else if (glyph == "HELMET") {
		canvas.Pie(cx, cy + 0.12f * s, 0.86f * s, 0.86f * s, 180.0f, 180.0f, ink);
		canvas.Fill(cx - 0.98f * s, cy + 0.06f * s, 1.96f * s, 0.30f * s, ink);
		canvas.Fill(cx - 0.55f * s, cy - 0.28f * s, 1.10f * s, 0.17f * s, hole);
	} else if (glyph == "TANK") {
		canvas.Fill(cx - 0.92f * s, cy + 0.14f * s, 1.84f * s, 0.52f * s, ink);
		canvas.Fill(cx - 0.46f * s, cy - 0.30f * s, 0.92f * s, 0.46f * s, ink);
		canvas.Line(cx + 0.20f * s, cy - 0.08f * s, cx + 1.02f * s, cy - 0.08f * s, t, ink);
		for (int wheel = -1; wheel <= 1; wheel++) {
			canvas.Ellipse(cx + wheel * 0.55f * s, cy + 0.40f * s, 0.12f * s, 0.12f * s, hole);
		}
	} else if (glyph == "FACTORY") {
		canvas.Fill(cx - 0.92f * s, cy - 0.05f * s, 1.84f * s, 0.84f * s, ink);
		float const roof[] = {cx - 0.92f * s, cy - 0.05f * s, cx - 0.92f * s, cy - 0.62f * s, cx - 0.30f * s, cy - 0.05f * s, cx - 0.30f * s, cy - 0.62f * s,
			cx + 0.30f * s, cy - 0.05f * s, cx + 0.30f * s, cy - 0.62f * s, cx + 0.92f * s, cy - 0.05f * s};
		canvas.Polygon_Any(roof, 7, ink);
		canvas.Fill(cx + 0.58f * s, cy - 0.92f * s, 0.26f * s, 0.50f * s, ink);
		canvas.Fill(cx - 0.20f * s, cy + 0.30f * s, 0.40f * s, 0.49f * s, hole);
	} else if (glyph == "BOLT") {
		float const points[] = {cx + 0.15f * s, cy - s, cx + 0.68f * s, cy - s, cx + 0.22f * s, cy - 0.18f * s, cx + 0.66f * s, cy - 0.18f * s,
			cx - 0.38f * s, cy + s, cx - 0.06f * s, cy + 0.10f * s, cx - 0.58f * s, cy + 0.10f * s};
		canvas.Polygon_Any(points, 7, ink);
	} else if (glyph == "SKULL") {
		canvas.Ellipse(cx, cy - 0.18f * s, 0.82f * s, 0.72f * s, ink);
		canvas.Fill(cx - 0.46f * s, cy + 0.32f * s, 0.92f * s, 0.60f * s, ink);
		canvas.Ellipse(cx - 0.32f * s, cy - 0.12f * s, 0.23f * s, 0.26f * s, hole);
		canvas.Ellipse(cx + 0.32f * s, cy - 0.12f * s, 0.23f * s, 0.26f * s, hole);
		float const nose[] = {cx, cy + 0.08f * s, cx - 0.10f * s, cy + 0.30f * s, cx + 0.10f * s, cy + 0.30f * s};
		canvas.Polygon(nose, 3, hole);
		canvas.Line(cx - 0.16f * s, cy + 0.55f * s, cx - 0.16f * s, cy + 0.88f * s, std::max(2.0f, t * 0.6f), hole);
		canvas.Line(cx + 0.16f * s, cy + 0.55f * s, cx + 0.16f * s, cy + 0.88f * s, std::max(2.0f, t * 0.6f), hole);
	} else if (glyph == "GLOBE") {
		canvas.Ellipse_Outline(cx, cy, s * 0.90f, s * 0.90f, t, ink);
		canvas.Ellipse_Outline(cx, cy, s * 0.38f, s * 0.90f, t * 0.75f, ink);
		canvas.Line(cx - 0.90f * s, cy, cx + 0.90f * s, cy, t * 0.75f, ink);
		canvas.Line(cx - 0.78f * s, cy - 0.45f * s, cx + 0.78f * s, cy - 0.45f * s, t * 0.6f, ink);
		canvas.Line(cx - 0.78f * s, cy + 0.45f * s, cx + 0.78f * s, cy + 0.45f * s, t * 0.6f, ink);
	} else if (glyph == "CRATE") {
		canvas.Frame(cx - 0.82f * s, cy - 0.82f * s, 1.64f * s, 1.64f * s, t, ink);
		canvas.Line(cx - 0.82f * s, cy - 0.82f * s, cx + 0.82f * s, cy + 0.82f * s, t * 0.8f, ink);
		canvas.Line(cx + 0.82f * s, cy - 0.82f * s, cx - 0.82f * s, cy + 0.82f * s, t * 0.8f, ink);
	} else if (glyph == "BIOHAZARD") {
		for (int lobe = 0; lobe < 3; lobe++) {
			float angle = -PI / 2.0f + lobe * 2.0f * PI / 3.0f;
			canvas.Ellipse_Outline(cx + cosf(angle) * 0.50f * s, cy + sinf(angle) * 0.50f * s, 0.46f * s, 0.46f * s, t, ink);
		}
		canvas.Ellipse(cx, cy, 0.22f * s, 0.22f * s, ink);
	} else if (glyph == "RADAR") {
		canvas.Pie(cx - 0.12f * s, cy - 0.10f * s, 0.80f * s, 0.80f * s, 20.0f, 140.0f, ink);
		canvas.Line(cx - 0.12f * s, cy + 0.30f * s, cx - 0.12f * s, cy + 0.80f * s, t, ink);
		canvas.Fill(cx - 0.50f * s, cy + 0.76f * s, 0.76f * s, 0.18f * s, ink);
		canvas.Arc(cx - 0.12f * s, cy - 0.10f * s, 0.98f * s, 0.98f * s, 290.0f, 60.0f, t * 0.8f, ink);
		canvas.Arc(cx - 0.12f * s, cy - 0.10f * s, 0.66f * s, 0.66f * s, 290.0f, 60.0f, t * 0.8f, ink);
	} else if (glyph == "EMP") {
		canvas.Ellipse(cx, cy, 0.20f * s, 0.20f * s, ink);
		canvas.Ellipse_Outline(cx, cy, 0.54f * s, 0.54f * s, t * 0.8f, ink);
		canvas.Ellipse_Outline(cx, cy, 0.90f * s, 0.90f * s, t * 0.8f, ink);
		for (int spoke = 0; spoke < 4; spoke++) {
			float angle = PI / 4.0f + spoke * PI / 2.0f;
			canvas.Line(cx + cosf(angle) * 0.22f * s, cy + sinf(angle) * 0.22f * s, cx + cosf(angle) * 0.50f * s, cy + sinf(angle) * 0.50f * s, t * 0.8f, ink);
		}
	} else if (glyph == "FLAME") {
		float const outer[] = {cx, cy - s, cx + 0.34f * s, cy - 0.42f * s, cx + 0.72f * s, cy + 0.10f * s, cx + 0.66f * s, cy + 0.56f * s,
			cx + 0.30f * s, cy + 0.94f * s, cx - 0.30f * s, cy + 0.94f * s, cx - 0.66f * s, cy + 0.56f * s, cx - 0.62f * s, cy - 0.02f * s,
			cx - 0.30f * s, cy - 0.30f * s, cx - 0.22f * s, cy - 0.62f * s};
		canvas.Polygon_Any(outer, 10, ink);
		float const inner[] = {cx, cy + 0.12f * s, cx + 0.26f * s, cy + 0.52f * s, cx + 0.16f * s, cy + 0.82f * s, cx - 0.16f * s, cy + 0.82f * s, cx - 0.26f * s, cy + 0.52f * s};
		canvas.Polygon(inner, 5, hole);
	} else if (glyph == "TACITUS") {
		float octagon[16];
		for (int corner = 0; corner < 8; corner++) {
			float angle = PI / 8.0f + corner * PI / 4.0f;
			octagon[corner * 2] = cx + cosf(angle) * 0.94f * s;
			octagon[corner * 2 + 1] = cy + sinf(angle) * 0.94f * s;
		}
		canvas.Polyline(octagon, 8, t, ink, 255, true);
		float const diamond[] = {cx, cy - 0.48f * s, cx + 0.48f * s, cy, cx, cy + 0.48f * s, cx - 0.48f * s, cy};
		canvas.Polygon(diamond, 4, ink);
		canvas.Ellipse(cx, cy, 0.14f * s, 0.14f * s, hole);
	} else {
		canvas.Ellipse_Outline(cx, cy, 0.82f * s, 0.82f * s, t, ink);
		canvas.Ellipse(cx, cy, 0.34f * s, 0.34f * s, ink);
	}
}


// How the entries of a view are ordered: those under way first, nearest done first, then those
// earned, newest first, then those not started, then the sealed hidden ones, each in catalog
// order within its own kind.
enum SortKindType {
	SORT_STARTED,
	SORT_EARNED,
	SORT_OPEN,
	SORT_SEALED
};

int Sort_Kind(AchievementDefType const & def, AchievementProgressType const & progress)
{
	if (progress.Unlocked) return(SORT_EARNED);
	if (def.Hidden) return(SORT_SEALED);
	return(def.Counter && progress.Progress > 0 ? SORT_STARTED : SORT_OPEN);
}


// The text of a card that sits right of the emblem, fitted to the width and to the room under
// the title. Cut is set when something had to be shortened.
struct CardTextType
{
	std::string Title;
	float TitleSize = 0.0f;
	std::vector<std::string> Lines;
	float LineSize = 0.0f;
	bool Cut = false;
};

CardTextType Card_Text(ShellCanvasClass & canvas, AchievementDefType const & def, bool sealed, float width, float space)
{
	CardTextType text;
	char const * title = sealed ? "CLASSIFIED" : def.Name.c_str();
	text.TitleSize = TITLE_SIZE;
	text.Title = Shell_Achievement_Fit(canvas, title, SHELL_FONT_DISPLAY, text.TitleSize, TITLE_MIN, width);
	text.Cut = text.Title != title;

	char const * description = sealed ? "Conditions sealed until field observation." : def.Description.c_str();
	static float const _sizes[] = {26.0f, 24.0f, 22.0f, 20.0f};
	for (float size : _sizes) {
		text.LineSize = size;
		text.Lines = Shell_Wrap(canvas, description, SHELL_FONT_BODY, size, width);
		if ((int)text.Lines.size() * size * LINE_SPACING <= space) return(text);
	}
	int const room = std::max(1, (int)(space / (text.LineSize * LINE_SPACING)));
	text.Lines.resize(room);
	text.Lines.back() += SHELL_ELLIPSIS;
	text.Cut = true;
	return(text);
}


std::string Tag_Text(AchievementDefType const & def)
{
	return(Achievements_Tier_Name(def.Tier));
}


// Where an entry belongs, shown on the all tab: its category, and the side for a Firestorm entry.
std::string Where_Text(AchievementDefType const & def)
{
	std::string where = std::string(SHELL_DOT "  ") + Achievements_Category_Short(def.Category);
	if (def.Category == ACH_CAT_FIRESTORM && Faction_Color(def) != 0) {
		where += Faction_Color(def) == FACTION_GDI ? " GDI" : " NOD";
	}
	return(where);
}


// The one status line of a card: the date earned, how far along, or that it is still locked.
std::string Status_Text(AchievementDefType const & def, AchievementProgressType const & progress, bool sealed)
{
	if (progress.Unlocked) {
		return("UNLOCKED " + (progress.Date.size() >= 10 ? progress.Date.substr(0, 10) : std::string(SHELL_EN_DASH)));
	}
	if (!sealed && def.Counter) {
		return(Number(progress.Progress) + " / " + Number(def.Goal));
	}
	return("LOCKED");
}


void Render_Tooltip(ShellCanvasClass & canvas, float x, float y, char const * key)
{
	float label = canvas.Measure("HOTKEY", SHELL_FONT_MONO, 22.0f, 0.12f);
	float keyw = std::max(52.0f, canvas.Measure(key, SHELL_FONT_MONO, 24.0f) + 28.0f);
	float width = 18.0f + label + 16.0f + keyw + 18.0f;
	x = std::min(x, SHELL_DESIGN_WIDTH - SHELL_MARGIN - width);
	canvas.Fill(x, y, width, 64.0f, SHELL_PANEL2);
	canvas.Frame(x, y, width, 64.0f, 2.0f, SHELL_WHITE);
	canvas.Text(x + 18.0f, y + 20.0f, "HOTKEY", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
	canvas.Frame(x + 18.0f + label + 16.0f, y + 10.0f, keyw, 44.0f, 2.0f, SHELL_WHITE);
	canvas.Text(x + 18.0f + label + 16.0f + keyw / 2.0f, y + 18.0f, key, SHELL_FONT_MONO, 24.0f, SHELL_WHITE, SHELL_ALIGN_CENTER);
}


class AchievementsScreenClass : public ShellScreenClass
{
	public:
		AchievementsScreenClass(void) :
			Tab(0),
			Filter(FILTER_ALL),
			Scroll(0),
			TotalRows(0),
			TrackH(0.0f),
			ThumbH(0.0f)
		{
			Achievements_Refresh(true);
			Achievements_Take_Notice(Notice);
		}

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual void Drag(int id, int arg, float fraction) override;
		virtual void Wheel(int id, int arg, int steps) override;
		virtual int Abandoned(void) override {return(0);}

	private:
		void Select_Tab(int tab);
		void Set_Filter(int filter);
		void Scroll_To(int row);
		std::vector<int> Visible(void) const;

		void Render_Tabs(ShellCanvasClass & canvas, float y);
		void Render_Summary(ShellCanvasClass & canvas, float y, float h);
		void Render_Grid(ShellCanvasClass & canvas, float y, float h);
		void Render_Card(ShellCanvasClass & canvas, float x, float y, float w, float h, int index, bool hover);

		int Tab;
		int Filter;
		int Scroll;
		int TotalRows;
		float TrackH;
		float ThumbH;
		std::string Notice;
};


void AchievementsScreenClass::Select_Tab(int tab)
{
	tab = std::clamp(tab, 0, TAB_COUNT - 1);
	if (tab != Tab) {
		Tab = tab;
		Scroll = 0;
	}
}


void AchievementsScreenClass::Set_Filter(int filter)
{
	Filter = (filter % FILTER_COUNT + FILTER_COUNT) % FILTER_COUNT;
	Scroll = 0;
}


void AchievementsScreenClass::Scroll_To(int row)
{
	Scroll = std::clamp(row, 0, std::max(0, TotalRows - ROWS));
}


// The entries the tab and status filter show, in the order SortKindType describes.
std::vector<int> AchievementsScreenClass::Visible(void) const
{
	struct EntryType {
		int Index;
		int Kind;
		int Fraction;
		std::string Date;
	};
	std::vector<EntryType> shown;
	for (int index = 0; index < Achievements_Count(); index++) {
		AchievementDefType const * def = Achievements_Def(index);
		if (def == nullptr || (Tab > 0 && def->Category != Tab - 1)) continue;
		AchievementProgressType progress = Achievements_Progress(index);
		if (Filter == FILTER_DONE && !progress.Unlocked) continue;
		if (Filter == FILTER_OPEN && progress.Unlocked) continue;
		int fraction = def->Goal > 0 ? (int)(progress.Progress * 10000LL / def->Goal) : 0;
		shown.push_back({index, Sort_Kind(*def, progress), fraction, progress.Date});
	}
	std::stable_sort(shown.begin(), shown.end(), [](EntryType const & a, EntryType const & b) {
		if (a.Kind != b.Kind) return(a.Kind < b.Kind);
		if (a.Kind == SORT_STARTED) return(a.Fraction > b.Fraction);
		if (a.Kind == SORT_EARNED) return(a.Date > b.Date);
		return(false);
	});
	std::vector<int> order;
	for (EntryType const & entry : shown) order.push_back(entry.Index);
	return(order);
}


int AchievementsScreenClass::Click(int id, int arg, int direction)
{
	switch (id) {
		case HIT_BACK:
			return(0);
		case HIT_TAB:
			Select_Tab(arg);
			return(-1);
		case HIT_FILTER:
			Set_Filter(Filter + (direction < 0 ? -1 : 1));
			return(-1);
	}
	return(-1);
}


int AchievementsScreenClass::Key(int code, int key)
{
	switch (code) {
		case VK_ESCAPE:
		case VK_BACK:
			return(0);
		case VK_LEFT:
			Select_Tab(Tab == 0 ? TAB_COUNT - 1 : Tab - 1);
			return(-1);
		case VK_RIGHT:
			Select_Tab((Tab + 1) % TAB_COUNT);
			return(-1);
		case VK_TAB:
			Select_Tab((Tab + ((key & WWKEY_SHIFT_BIT) != 0 ? TAB_COUNT - 1 : 1)) % TAB_COUNT);
			return(-1);
		case VK_UP:
			Scroll_To(Scroll - 1);
			return(-1);
		case VK_DOWN:
			Scroll_To(Scroll + 1);
			return(-1);
		case VK_PRIOR:
			Scroll_To(Scroll - ROWS);
			return(-1);
		case VK_NEXT:
			Scroll_To(Scroll + ROWS);
			return(-1);
		case VK_HOME:
			Scroll_To(0);
			return(-1);
		case VK_END:
			Scroll_To(TotalRows);
			return(-1);
		case 'F':
			Set_Filter(Filter + 1);
			return(-1);
		case VK_OEM_MINUS:
			Select_Tab(10);
			return(-1);
		case '0':
			Select_Tab(9);
			return(-1);
	}
	if (code >= '1' && code <= '9') {
		Select_Tab(code - '1');
	}
	return(-1);
}


void AchievementsScreenClass::Drag(int id, int, float fraction)
{
	// The pointer holds the middle of the thumb, so grabbing it does not move the list.
	if (id == HIT_SCROLL && TrackH > ThumbH) {
		float const at = std::clamp((fraction * TrackH - ThumbH / 2.0f) / (TrackH - ThumbH), 0.0f, 1.0f);
		Scroll_To((int)(at * std::max(0, TotalRows - ROWS) + 0.5f));
	}
}


void AchievementsScreenClass::Wheel(int, int, int steps)
{
	Scroll_To(Scroll - steps);
}


void AchievementsScreenClass::Render(ShellCanvasClass & canvas)
{
	// Under everything else, so the wheel scrolls the list from anywhere on the screen.
	Hit(0.0f, 0.0f, (float)SHELL_DESIGN_WIDTH, (float)SHELL_DESIGN_HEIGHT, HIT_PAGE, 0);

	std::string profile = Shell_Upper(Shell_From_Ansi(Profiles.Name().c_str()).c_str());
	if (profile.empty()) profile = SHELL_EN_DASH;
	Header(canvas, "ACHIEVEMENTS", "ACH 07", {
		{"PROFILE", profile, SHELL_WHITE, SHELL_BLACK, SHELL_ICON_PERSON},
	});

	Render_Tabs(canvas, TAB_Y);
	float const strip = TAB_Y + TAB_ROWS * TAB_H + (TAB_ROWS - 1) * TAB_GAP + 24.0f;
	Render_Summary(canvas, strip, STRIP_H);

	// The import notice sits in the header row beside the title, so the list below keeps its size.
	if (!Notice.empty()) {
		canvas.Fill(1160.0f, SHELL_TITLE_Y + 4.0f, 6.0f, 48.0f, SHELL_GREEN);
		canvas.Text(1190.0f, SHELL_TITLE_Y + 16.0f, Fit(canvas, Notice.c_str(), SHELL_FONT_MONO, 24.0f, 1700.0f, 0.12f).c_str(), SHELL_FONT_MONO, 24.0f, SHELL_GREEN, SHELL_ALIGN_LEFT, 0.12f);
	}

	float const top = strip + STRIP_H + 24.0f;
	Render_Grid(canvas, top, GRID_BOTTOM - top);

	float by = SHELL_DESIGN_HEIGHT - 80.0f - 96.0f;
	float backx = SHELL_MARGIN + SHELL_CONTENT_W - 560.0f;
	Button(canvas, backx, by, 560.0f, 96.0f, "BACK", HIT_BACK, 0, true);
	canvas.Text(SHELL_MARGIN, by + 34.0f, "WHEEL  SCROLL     " SHELL_LCHEVRON " " SHELL_RCHEVRON "  CATEGORY     F  STATUS     ESC  BACK",
		SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);

	// Hotkeys beyond the ones the tabs show are given as tooltips, drawn last so nothing covers them.
	if (Is_Hover(HIT_BACK, 0)) {
		Render_Tooltip(canvas, backx + 120.0f, by - 76.0f, "ESC");
	}
	if (Is_Hover(HIT_FILTER, 0)) {
		float const w = (SHELL_CONTENT_W - TAB_GAP * (TAB_COLUMNS - 1)) / TAB_COLUMNS;
		Render_Tooltip(canvas, SHELL_MARGIN + SHELL_CONTENT_W - w + 80.0f, TAB_Y + TAB_H + TAB_GAP + TAB_H + 8.0f, "F");
	}
}


// The ten categories and All as a grid of tabs, and the status filter in the place left over.
void AchievementsScreenClass::Render_Tabs(ShellCanvasClass & canvas, float y)
{
	static char const * const _keys[TAB_COUNT] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "-"};
	float const w = (SHELL_CONTENT_W - TAB_GAP * (TAB_COLUMNS - 1)) / TAB_COLUMNS;
	for (int tab = 0; tab < TAB_COUNT; tab++) {
		float x = SHELL_MARGIN + (tab % TAB_COLUMNS) * (w + TAB_GAP);
		float ty = y + (tab / TAB_COLUMNS) * (TAB_H + TAB_GAP);
		bool selected = tab == Tab;
		bool hover = Is_Hover(HIT_TAB, tab);
		unsigned background = selected ? SHELL_WHITE : (hover ? SHELL_PANEL2 : SHELL_PANEL);
		unsigned ink = selected ? SHELL_BLACK : SHELL_WHITE;
		unsigned soft = selected ? SHELL_RULE : SHELL_MUTED;
		canvas.Fill(x, ty, w, TAB_H, background);
		canvas.Frame(x, ty, w, TAB_H, 2.0f, selected ? SHELL_WHITE : (hover ? SHELL_RULE2 : SHELL_RULE));

		int unlocked = 0;
		int total = 0;
		if (tab == 0) {
			total = Achievements_Count();
			unlocked = Achievements_Unlocked_Count();
		} else {
			total = Achievements_Category_Count(tab - 1, &unlocked);
		}

		// The key that jumps to the tab, as a hint.
		float const cap = 40.0f;
		canvas.Frame(x + 16.0f, ty + (TAB_H - cap) / 2.0f - 2.0f, cap, cap, 2.0f, soft);
		canvas.Text(x + 16.0f + cap / 2.0f, ty + (TAB_H - cap) / 2.0f + 6.0f, _keys[tab], SHELL_FONT_MONO, 22.0f, soft, SHELL_ALIGN_CENTER);

		char count[24];
		snprintf(count, sizeof(count), "%d/%d", unlocked, total);
		float const cw = canvas.Measure(count, SHELL_FONT_MONO, 22.0f, 0.06f);
		canvas.Text(x + w - 20.0f, ty + 22.0f, count, SHELL_FONT_MONO, 22.0f, soft, SHELL_ALIGN_RIGHT, 0.06f);
		char const * label = tab == 0 ? "ALL" : Achievements_Category_Short(tab - 1);
		float const lx = x + 16.0f + cap + 16.0f;
		canvas.Text(lx, ty + 20.0f, Fit(canvas, label, SHELL_FONT_DISPLAY, 26.0f, x + w - 20.0f - cw - 16.0f - lx, 0.06f).c_str(),
			SHELL_FONT_DISPLAY, 26.0f, ink, SHELL_ALIGN_LEFT, 0.06f);
		if (total > 0) {
			canvas.Fill(x, ty + TAB_H - 6.0f, w, 6.0f, selected ? SHELL_SOFT : SHELL_RULE);
			canvas.Fill(x, ty + TAB_H - 6.0f, w * unlocked / total, 6.0f, SHELL_GREEN);
		}
		Hit(x, ty, w, TAB_H, HIT_TAB, tab);
	}

	static char const * const _filters[FILTER_COUNT] = {"STATUS " SHELL_DOT " ALL", "STATUS " SHELL_DOT " UNLOCKED", "STATUS " SHELL_DOT " LOCKED"};
	float const fx = SHELL_MARGIN + (TAB_COUNT % TAB_COLUMNS) * (w + TAB_GAP);
	float const fy = y + (TAB_COUNT / TAB_COLUMNS) * (TAB_H + TAB_GAP);
	Cycler(canvas, fx, fy, w, TAB_H, _filters[Filter], HIT_FILTER, 0);
}


// How much of the whole catalog is held, as one readout, and how it divides by tier.
void AchievementsScreenClass::Render_Summary(ShellCanvasClass & canvas, float y, float h)
{
	int const total = Achievements_Count();
	int const unlocked = Achievements_Unlocked_Count();
	float const x = SHELL_MARGIN;
	Panel(canvas, x, y, SHELL_CONTENT_W, h);
	canvas.Fill(x, y, 6.0f, h, unlocked > 0 ? SHELL_GREEN : SHELL_RULE);
	canvas.Text(x + 32.0f, y + 18.0f, "OVERALL PROGRESS", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	char text[48];
	snprintf(text, sizeof(text), "%d / %d", unlocked, total);
	float vw = canvas.Text(x + 32.0f, y + 50.0f, text, SHELL_FONT_DISPLAY, 56.0f, SHELL_WHITE);
	snprintf(text, sizeof(text), "%d%%", total > 0 ? (unlocked * 100 + total / 2) / total : 0);
	canvas.Text(x + 32.0f + vw + 28.0f, y + 70.0f, text, SHELL_FONT_MONO, 30.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.06f);

	float const bx = x + 620.0f;
	float const bw = 920.0f;
	canvas.Fill(bx, y + h / 2.0f - 8.0f, bw, 16.0f, SHELL_BLACK);
	if (total > 0) canvas.Fill(bx, y + h / 2.0f - 8.0f, bw * unlocked / total, 16.0f, SHELL_GREEN);

	float tx = x + 1680.0f;
	static int const _tiers[] = {ACH_TIER_GOLD, ACH_TIER_SILVER, ACH_TIER_BRONZE, ACH_TIER_SINGLE};
	for (int tier : _tiers) {
		int tier_done = 0;
		int tier_total = Achievements_Tier_Count(tier, &tier_done);
		Draw_Tier(canvas, tx + 34.0f, y + h / 2.0f, 34.0f, tier);
		snprintf(text, sizeof(text), "%d / %d", tier_done, tier_total);
		canvas.Text(tx + 84.0f, y + h / 2.0f - 36.0f, text, SHELL_FONT_DISPLAY, 34.0f, tier_done > 0 ? SHELL_WHITE : SHELL_MUTED);
		canvas.Text(tx + 84.0f, y + h / 2.0f + 14.0f, Achievements_Tier_Name(tier), SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		tx += 460.0f;
	}
}


void AchievementsScreenClass::Render_Grid(ShellCanvasClass & canvas, float y, float h)
{
	float const gridw = SHELL_CONTENT_W - SCROLL_GUTTER;
	float const cardw = (gridw - CARD_GAP * (COLUMNS - 1)) / COLUMNS;
	float const cardh = (h - CARD_GAP * (ROWS - 1)) / ROWS;

	std::vector<int> shown = Visible();
	TotalRows = ((int)shown.size() + COLUMNS - 1) / COLUMNS;
	Scroll = std::clamp(Scroll, 0, std::max(0, TotalRows - ROWS));

	if (Achievements_Count() == 0) {
		canvas.Text(SHELL_MARGIN + SHELL_CONTENT_W / 2.0f, y + h / 2.0f - 20.0f, "ACHIEVEMENTS.INI NOT FOUND OR EMPTY",
			SHELL_FONT_MONO, 26.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.14f);
		return;
	}
	if (shown.empty()) {
		char const * empty = Filter == FILTER_DONE ? "NOTHING UNLOCKED HERE YET" : (Filter == FILTER_OPEN ? "EVERYTHING HERE IS UNLOCKED" : "NO ACHIEVEMENTS IN THIS CATEGORY");
		canvas.Text(SHELL_MARGIN + SHELL_CONTENT_W / 2.0f, y + h / 2.0f - 20.0f, empty,
			SHELL_FONT_MONO, 26.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.14f);
		return;
	}

	for (int row = 0; row < ROWS; row++) {
		for (int column = 0; column < COLUMNS; column++) {
			int slot = (Scroll + row) * COLUMNS + column;
			if (slot >= (int)shown.size()) continue;
			float x = SHELL_MARGIN + column * (cardw + CARD_GAP);
			float cy = y + row * (cardh + CARD_GAP);
			int index = shown[slot];
			Hit(x, cy, cardw, cardh, HIT_CARD, index);
			Render_Card(canvas, x, cy, cardw, cardh, index, Is_Hover(HIT_CARD, index));
		}
	}

	if (TotalRows > ROWS) {
		float tx = SHELL_MARGIN + SHELL_CONTENT_W - 14.0f;
		canvas.Fill(tx, y, 12.0f, h, SHELL_PANEL2);
		float thumb = std::max(60.0f, h * ROWS / TotalRows);
		TrackH = h;
		ThumbH = thumb;
		float at = y + (h - thumb) * Scroll / std::max(1, TotalRows - ROWS);
		canvas.Fill(tx, at, 12.0f, thumb, Is_Hover_Id(HIT_SCROLL) ? SHELL_SOFT : SHELL_MUTED);
		Hit(tx - 20.0f, y, 40.0f, h, HIT_SCROLL, 0, SHELL_HIT_DRAG);
	}
}


void AchievementsScreenClass::Render_Card(ShellCanvasClass & canvas, float x, float y, float w, float h, int index, bool hover)
{
	AchievementDefType const * def = Achievements_Def(index);
	if (def == nullptr) return;
	AchievementProgressType progress = Achievements_Progress(index);
	bool const done = progress.Unlocked;
	bool const sealed = def->Hidden && !done;

	canvas.Fill(x, y, w, h, done ? SHELL_PANEL2 : (sealed ? HIDDEN_FACE : SHELL_PANEL));
	if (sealed && !hover) {
		canvas.Line(x + 1.0f, y + 1.0f, x + w - 1.0f, y + 1.0f, 2.0f, SHELL_RULE, 255, true);
		canvas.Line(x + 1.0f, y + h - 1.0f, x + w - 1.0f, y + h - 1.0f, 2.0f, SHELL_RULE, 255, true);
		canvas.Line(x + 1.0f, y + 1.0f, x + 1.0f, y + h - 1.0f, 2.0f, SHELL_RULE, 255, true);
		canvas.Line(x + w - 1.0f, y + 1.0f, x + w - 1.0f, y + h - 1.0f, 2.0f, SHELL_RULE, 255, true);
	} else {
		canvas.Frame(x, y, w, h, 2.0f, hover ? SHELL_WHITE : (done ? SHELL_RULE2 : SHELL_RULE));
	}
	if (done) {
		canvas.Fill(x, y, 6.0f, h, SHELL_GREEN);
	}

	// The emblem: the earned badge, as the unlock notice and the score screens draw it, or a dark
	// outlined disc until then.
	float const r = EMBLEM_R;
	float const dx = x + CARD_PAD + r;
	float const dy = y + (h - GAUGE_H) / 2.0f;
	if (done) {
		Shell_Draw_Achievement_Badge(canvas, index, dx, dy, r);
	} else {
		canvas.Ellipse(dx, dy, r, r, sealed ? HIDDEN_FACE : LOCKED_FACE);
		canvas.Ellipse_Outline(dx, dy, r - 2.0f, r - 2.0f, 4.0f, LOCKED_RING);
		if (sealed) {
			Icon(canvas, SHELL_ICON_LOCK, dx, dy, 22.0f, LOCKED_INK);
		} else {
			Draw_Glyph(canvas, def->Glyph, dx, dy, r * 0.58f, LOCKED_INK, LOCKED_FACE);
		}
	}

	float const tx = x + CARD_PAD + r * 2.0f + CARD_PAD;
	float const tw = x + w - CARD_PAD - tx;
	float const status_y = y + h - STATUS_FROM_FOOT;
	float const top = y + DESCRIPTION_FROM_TOP;
	CardTextType text = Card_Text(canvas, *def, sealed, tw, status_y - 10.0f - top);

	canvas.Text(tx, y + TITLE_FROM_TOP + (TITLE_SIZE - text.TitleSize) * 0.5f, text.Title.c_str(), SHELL_FONT_DISPLAY, text.TitleSize,
		done ? SHELL_WHITE : (sealed ? SHELL_MUTED : SHELL_SOFT));
	for (int line = 0; line < (int)text.Lines.size(); line++) {
		canvas.Text(tx, top + line * text.LineSize * LINE_SPACING, text.Lines[line].c_str(), SHELL_FONT_BODY, text.LineSize, done ? SHELL_SOFT : SHELL_MUTED);
	}

	// The status line sits in the same place on every card: tier, and category on the all tab,
	// at the left; date earned, count or LOCKED at the right.
	std::string status = Status_Text(*def, progress, sealed);
	canvas.Text(x + w - CARD_PAD, status_y, status.c_str(), SHELL_FONT_MONO, 22.0f,
		done ? SHELL_GREEN : (def->Counter && !sealed && progress.Progress > 0 ? SHELL_WHITE : SHELL_MUTED), SHELL_ALIGN_RIGHT, 0.06f);
	// A sealed entry keeps its tier secret until it is earned.
	std::string const tag = sealed ? "HIDDEN" : Tag_Text(*def);
	float const left = canvas.Measure(tag.c_str(), SHELL_FONT_MONO, 20.0f, 0.14f);
	canvas.Text(tx, status_y + 1.0f, tag.c_str(), SHELL_FONT_MONO, 20.0f, done ? Tier_Color(def->Tier) : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	if (Tab == 0) {
		unsigned const faction = sealed ? 0 : Faction_Color(*def);
		canvas.Text(tx + left + 24.0f, status_y + 1.0f, Where_Text(*def).c_str(), SHELL_FONT_MONO, 20.0f, faction != 0 ? faction : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	}

	// A count still open shows as a gauge along the foot, as the tabs have; an earned or
	// all-or-nothing entry has none, so every earned card looks alike.
	if (def->Counter && !sealed && !done) {
		canvas.Fill(x + 2.0f, y + h - GAUGE_H - 2.0f, w - 4.0f, GAUGE_H, SHELL_BLACK);
		canvas.Fill(x + 2.0f, y + h - GAUGE_H - 2.0f, (w - 4.0f) * std::min(1.0f, progress.Progress / (float)std::max(1, def->Goal)), GAUGE_H, SHELL_BLUE);
	}
}

}


bool Shell_Achievements_Screen(void)
{
	if (!Shell_Dialogs_Available() || !Shell_Menu_Available()) {
		return(false);
	}

	AchievementsScreenClass screen;
	screen.Run();
	return(true);
}


void Shell_Draw_Achievement_Badge(ShellCanvasClass & canvas, int index, float cx, float cy, float r)
{
	AchievementDefType const * def = Achievements_Def(index);
	if (def == nullptr) {
		return;
	}
	canvas.Ellipse(cx, cy, r, r, Tier_Color(def->Tier));
	Draw_Glyph(canvas, def->Glyph, cx, cy, r * 0.58f, MEDAL_MARK, Tier_Color(def->Tier));
}


std::string Shell_Achievement_Fit(ShellCanvasClass & canvas, char const * text, ShellFontType font, float & size, float min_size, float width)
{
	std::string fitted = text != nullptr ? text : "";
	while (size > min_size && canvas.Measure(fitted.c_str(), font, size) > width) {
		size -= 1.0f;
	}
	if (canvas.Measure(fitted.c_str(), font, size) <= width) {
		return(fitted);
	}
	// Cut at whole UTF-8 characters until the text and its ellipsis fit.
	while (!fitted.empty()) {
		do {
			fitted.pop_back();
		} while (!fitted.empty() && ((unsigned char)fitted.back() & 0xC0) == 0x80);
		if (!fitted.empty() && ((unsigned char)fitted.back() & 0xC0) == 0xC0) fitted.pop_back();
		if (canvas.Measure((fitted + SHELL_ELLIPSIS).c_str(), font, size) <= width) break;
	}
	return(fitted + SHELL_ELLIPSIS);
}


void Shell_Draw_Earned_Panel(ShellCanvasClass & canvas, float x, float y, float w, float h, std::vector<std::string> const & ids)
{
	if (ids.empty()) {
		return;
	}
	canvas.Fill(x, y, w, h, SHELL_PANEL);
	canvas.Frame(x, y, w, h, 2.0f, SHELL_RULE);

	// The head, as the other panels of the screen have it.
	float const headh = 56.0f;
	char const * code = "ACH";
	float const codewidth = canvas.Measure(code, SHELL_FONT_MONO, 22.0f, 0.16f) + 48.0f;
	canvas.Fill(x, y, codewidth, headh, SHELL_GREEN);
	canvas.Text(x + 24.0f, y + 15.0f, code, SHELL_FONT_MONO, 22.0f, SHELL_BLACK, SHELL_ALIGN_LEFT, 0.16f);
	canvas.Text(x + codewidth + 24.0f, y + 14.0f, "EARNED THIS MATCH", SHELL_FONT_DISPLAY, 24.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.1f);
	char count[16];
	snprintf(count, sizeof(count), "%d", (int)ids.size());
	canvas.Text(x + w - 24.0f, y + 16.0f, count, SHELL_FONT_MONO, 22.0f, SHELL_SOFT, SHELL_ALIGN_RIGHT, 0.06f);
	canvas.Fill(x, y + headh, w, 2.0f, SHELL_RULE);

	// As many as fit side by side, the last place saying how many more there are.
	float const slotw = 440.0f;
	int const slots = std::max(1, (int)((w - 24.0f) / slotw));
	int const shown = (int)ids.size() > slots ? slots - 1 : (int)ids.size();
	float const each = (w - 24.0f) / slots;
	float const r = std::min(34.0f, (h - headh - 24.0f) / 2.0f);
	float const cy = y + headh + (h - headh) / 2.0f;
	for (int slot = 0; slot < shown; slot++) {
		int index = -1;
		for (int at = 0; at < Achievements_Count(); at++) {
			if (Achievements_Def(at)->Id == ids[slot]) index = at;
		}
		AchievementDefType const * def = Achievements_Def(index);
		if (def == nullptr) continue;
		float const sx = x + 24.0f + slot * each;
		Shell_Draw_Achievement_Badge(canvas, index, sx + r, cy, r);
		float const tx = sx + r * 2.0f + 20.0f;
		float const tw = each - (tx - sx) - 24.0f;
		float size = 28.0f;
		std::string name = Shell_Achievement_Fit(canvas, def->Name.c_str(), SHELL_FONT_DISPLAY, size, 20.0f, tw);
		canvas.Text(tx, cy - 32.0f, name.c_str(), SHELL_FONT_DISPLAY, size, SHELL_WHITE);
		canvas.Text(tx, cy + 6.0f, Achievements_Tier_Name(def->Tier), SHELL_FONT_MONO, 18.0f, Tier_Color(def->Tier), SHELL_ALIGN_LEFT, 0.14f);
	}
	if (shown < (int)ids.size()) {
		char more[32];
		snprintf(more, sizeof(more), "+%d MORE", (int)ids.size() - shown);
		canvas.Text(x + 24.0f + shown * each + 12.0f, cy - 16.0f, more, SHELL_FONT_MONO, 26.0f, SHELL_SOFT, SHELL_ALIGN_LEFT, 0.08f);
	}
}
