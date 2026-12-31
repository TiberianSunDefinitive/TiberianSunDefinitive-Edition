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

#include "accessoptions.h"
#include "achicons.h"
#include "achievements.h"
#include "keyboard.h"
#include "profile.h"
#include "shellmenu.h"
#include "shellmissions.h"
#include "dbgprint.h"
#include "gpushell.h"
#include "shellholo.h"
#include "video.h"
#include "shelldialogs.h"
#include "shellscreen.h"
#include "shellscroll.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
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
unsigned const LOCKED_INK = 0x4A5058;
unsigned const HIDDEN_FACE = 0x0E1013;

int const TAB_COUNT = ACH_CAT_COUNT + 1;
int const TAB_COLUMNS = 6;
int const TAB_ROWS = 2;
int const COLUMNS = 3;
int const ROWS = 5;

float const TAB_Y = SHELL_BODY_Y;
float const TAB_H = SHELL_TAB_H;
float const TAB_GAP = 12.0f;
float const STRIP_H = 124.0f;
float const STRIP_Y = TAB_Y + TAB_ROWS * TAB_H + (TAB_ROWS - 1) * TAB_GAP + 24.0f;
float const GRID_TOP = STRIP_Y + STRIP_H + 24.0f;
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


// The medal every achievement badge stands on: the 2r square around (cx, cy) with each corner cut
// at 45 degrees, clockwise from the top left.
void Plate_Points(float cx, float cy, float r, float (&xy)[16])
{
	float const c = r * ACH_PLATE_CHAMFER;
	float const points[16] = {
		cx - r + c, cy - r,
		cx + r - c, cy - r,
		cx + r, cy - r + c,
		cx + r, cy + r - c,
		cx + r - c, cy + r,
		cx - r + c, cy + r,
		cx - r, cy + r - c,
		cx - r, cy - r + c,
	};
	std::copy(points, points + 16, xy);
}


void Draw_Plate(ShellCanvasClass & canvas, float cx, float cy, float r, unsigned rgb)
{
	float xy[16];
	Plate_Points(cx, cy, r, xy);
	canvas.Polygon(xy, 8, rgb);
}


// A tier's medal in the legend: the plate in the tier's metal with the mission record's marks
// (Shell_Draw_Medal's geometry: one chevron bronze, two silver, a star gold). A single is a steel
// plate with an inset white outline and a dot.
void Draw_Tier(ShellCanvasClass & canvas, float cx, float cy, float r, int tier)
{
	if (tier == ACH_TIER_SINGLE) {
		float xy[16];
		Draw_Plate(canvas, cx, cy, r, SHELL_PANEL2);
		Plate_Points(cx, cy, r - r * 0.07f, xy);
		canvas.Polyline(xy, 8, std::max(2.0f, r * 0.14f), SHELL_WHITE, 255, true);
		canvas.Ellipse(cx, cy, r * 0.28f, r * 0.28f, SHELL_SOFT);
		return;
	}
	Draw_Plate(canvas, cx, cy, r, Tier_Color(tier));

	if (tier == ACH_TIER_GOLD) {
		float star[20];
		for (int point = 0; point < 10; point++) {
			float const reach = (point % 2 == 0) ? r * 0.68f : r * 0.29f;
			float const angle = -PI / 2.0f + point * PI / 5.0f;
			star[point * 2] = cx + cosf(angle) * reach;
			star[point * 2 + 1] = cy + r * 0.04f + sinf(angle) * reach;
		}
		canvas.Polygon_Any(star, 10, MEDAL_MARK);
		return;
	}

	int const bars = tier == ACH_TIER_SILVER ? 2 : 1;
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
		canvas.Polygon_Any(chevron, 6, MEDAL_MARK);
	}
}


AchIconEntry const * Find_Glyph(std::string const & glyph)
{
	for (AchIconEntry const & entry : AchIcons) {
		if (glyph == entry.Name) return(&entry);
	}
	return(nullptr);
}


// Draws a glyph of the achievement set (achicons.h) by name, its 48-unit box 2.4 * s across and
// centred on (cx, cy). hole is the colour the glyph's cut-outs show, which is the plate behind it.
// A name the set does not hold gets a ring and a dot.
void Draw_Glyph(ShellCanvasClass & canvas, std::string const & glyph, float cx, float cy, float s, unsigned ink, unsigned hole)
{
	AchIconEntry const * icon = Find_Glyph(glyph);
	if (icon == nullptr) {
		float const t = std::max(2.0f, s * 0.16f);
		canvas.Ellipse_Outline(cx, cy, 0.82f * s, 0.82f * s, t, ink);
		canvas.Ellipse(cx, cy, 0.34f * s, 0.34f * s, ink);
		return;
	}

	float const unit = s * 2.4f / 48.0f;
	float const left = cx - 24.0f * unit;
	float const top = cy - 24.0f * unit;
	float xy[ACH_ICON_MOST_POINTS * 2];
	for (int at = icon->First; at < icon->First + icon->Count; at++) {
		AchIconElement const & element = AchIconElements[at];
		float const * points = AchIconPoints + element.Start * 2;
		unsigned const rgb = element.Cut ? hole : ink;
		if (element.Kind == ACH_ICON_ELLIPSE) {
			canvas.Ellipse(left + points[0] * unit, top + points[1] * unit, points[2] * unit, points[3] * unit, rgb);
			continue;
		}
		int const count = std::min((int)element.Count, ACH_ICON_MOST_POINTS);
		for (int point = 0; point < count; point++) {
			xy[point * 2] = left + points[point * 2] * unit;
			xy[point * 2 + 1] = top + points[point * 2 + 1] * unit;
		}
		canvas.Polygon_Any(xy, count, rgb);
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
	bool LastScrolls = false;	// on the holotable: the last line holds the rest of the text and scrolls
};

CardTextType Card_Text(ShellCanvasClass & canvas, AchievementDefType const & def, bool sealed, float width, float space)
{
	CardTextType text;
	char const * title = sealed ? "CLASSIFIED" : def.Name.c_str();
	text.TitleSize = TITLE_SIZE;
	text.Title = Shell_Achievement_Fit(canvas, title, SHELL_FONT_DISPLAY, text.TitleSize, TITLE_MIN, width);
	text.Cut = text.Title != title;

	char const * description = sealed ? "Conditions sealed until field observation." : def.Description.c_str();
	// On the holotable text is not cut while it can still shrink: the description goes down to the floor (16).
	static float const _sizes[] = {26.0f, 24.0f, 22.0f, 20.0f, 18.0f, 16.0f};
	int const sizes = canvas.Get_Skin() != nullptr ? 6 : 4;
	for (int at = 0; at < sizes; at++) {
		float const size = _sizes[at];
		text.LineSize = size;
		text.Lines = Shell_Wrap(canvas, description, SHELL_FONT_BODY, size, width);
		if ((int)text.Lines.size() * size * LINE_SPACING <= space) return(text);
	}
	int const room = std::max(1, (int)(space / (text.LineSize * LINE_SPACING)));
	text.Cut = true;
	if (canvas.Get_Skin() != nullptr && room < (int)text.Lines.size()) {
		// On the holotable a description is never cut (decision 31): the last line that has room holds the rest of
		// the text, and scrolls.
		std::string rest;
		for (size_t at = (size_t)room - 1; at < text.Lines.size(); at++) {
			if (!rest.empty()) rest += ' ';
			rest += text.Lines[at];
		}
		text.Lines.resize(room);
		text.Lines.back() = rest;
		text.LastScrolls = true;
		return(text);
	}
	text.Lines.resize(room);
	text.Lines.back() += SHELL_ELLIPSIS;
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


// The day of a catalog date (YYYY-MM-DDTHH:MM:SS) in the game's one date form.
std::string Day_Text(std::string const & date)
{
	int year = 0;
	int month = 0;
	int day = 0;
	if (sscanf(date.c_str(), "%4d-%2d-%2d", &year, &month, &day) != 3) return(std::string());
	SYSTEMTIME time = {};
	time.wYear = (WORD)year;
	time.wMonth = (WORD)month;
	time.wDay = (WORD)day;
	return(Shell_Short_Date(time));
}


// The one status line of a card: the date earned, how far along, or that it is still locked.
std::string Status_Text(AchievementDefType const & def, AchievementProgressType const & progress, bool sealed)
{
	if (progress.Unlocked) {
		std::string const day = Day_Text(progress.Date);
		return("UNLOCKED " + (day.empty() ? std::string(SHELL_EN_DASH) : day));
	}
	if (!sealed && def.Counter) {
		return(Number(progress.Progress) + " / " + Number(def.Goal));
	}
	return("LOCKED");
}


class AchievementsScreenClass : public ShellScreenClass
{
	public:
		AchievementsScreenClass(void) :
			Tab(0),
			Filter(FILTER_ALL),
			Scroll(0),
			TotalRows(0)
		{
			Achievements_Refresh(true);
			Achievements_Take_Notice(Notice);
			// Opened from the holotable menu or the service record, it is drawn on the holotable
			// (queue/w2/holopages-2520.md, part 2).
			Use_Holotable();
		}

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual HoloRectType Navigation_Region(void) const override
		{
			return {SHELL_MARGIN, GRID_TOP, SHELL_CONTENT_W, GRID_BOTTOM - GRID_TOP};
		}
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual void Drag(int id, int arg, float fraction) override;
		virtual void Release(int, int) override {ScrollBar.Release();}
		virtual void Wheel(int id, int arg, int steps) override;
		virtual int Abandoned(void) override {return(0);}
		virtual void Holo_Frame(double dt) override
		{
			if (!Holo_Page()) return;
			HoloShellClass & holo = HoloShellClass::Get();
			holo.Set_Pointer(MouseX, MouseY);
			holo.Fill_Studio_Backdrop(dt, HOLO_VIEW_EARTH, Holo_Page_Theme(), 0.48f);
			holo.Add_Page();
			PageMarquees.Pass();
		}

	private:
		void Select_Tab(int tab, int step = 0);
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
		int Selected = -1;
		ShellRowScrollClass ScrollBar;
		std::string Notice;
};


void AchievementsScreenClass::Select_Tab(int tab, int step)
{
	tab = std::clamp(tab, 0, TAB_COUNT - 1);
	if (tab != Tab) {
		if (step == 0 && Tab / TAB_COLUMNS != tab / TAB_COLUMNS) {
			Transition_Section(Tab / TAB_COLUMNS, tab / TAB_COLUMNS);
		} else {
			Transition_Tab(0, step != 0 ? step : tab - Tab);
		}
		Tab = tab;
		Selected = -1;
		Scroll = 0;
	}
}


void AchievementsScreenClass::Set_Filter(int filter)
{
	Transition_Tab(Filter, filter);
	Filter = (filter % FILTER_COUNT + FILTER_COUNT) % FILTER_COUNT;
	Selected = -1;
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
		case HIT_CARD:
			Selected = arg;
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
		case VK_RIGHT:
		case VK_TAB: {
			int const step = code == VK_LEFT || (code == VK_TAB && (key & WWKEY_SHIFT_BIT)) ? -1 : 1;
			Select_Tab((Tab + TAB_COUNT + step) % TAB_COUNT, step);
			return(-1);
		}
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
	if (id == HIT_SCROLL) Scroll_To(ScrollBar.Drag(fraction));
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
	Header(canvas, "ACHIEVEMENTS", "", {
		{"PROFILE", profile, SHELL_WHITE, SHELL_BLACK, SHELL_ICON_PERSON},
	});

	Render_Tabs(canvas, TAB_Y);
	Render_Summary(canvas, STRIP_Y, STRIP_H);

	// The import notice sits in the header row beside the title, so the list below keeps its size.
	if (!Notice.empty()) {
		canvas.Fill(1160.0f, SHELL_TITLE_Y + 4.0f, 6.0f, 48.0f, SHELL_GREEN);
		Fit_Line(canvas, 1190.0f, SHELL_TITLE_Y + 16.0f, 1700.0f, Notice.c_str(), SHELL_FONT_MONO, 24.0f, SHELL_GREEN, SHELL_ALIGN_LEFT, 0.12f);
	}

	Render_Grid(canvas, GRID_TOP, GRID_BOTTOM - GRID_TOP);

	bool const holo = Holo_Drawing(canvas);
	float const by = SHELL_FOOT_Y;
	float const backx = holo ? SHELL_MARGIN : (SHELL_MARGIN + SHELL_CONTENT_W - SHELL_BACK_W);
	Button(canvas, backx, by, SHELL_BACK_W, SHELL_FOOT_H, "BACK", HIT_BACK, 0, !holo);

	Tip(backx, by, SHELL_BACK_W, SHELL_FOOT_H, "Back (Esc)");
}


// The ten categories and All as a grid of tabs, and the status filter in the place left over.
void AchievementsScreenClass::Render_Tabs(ShellCanvasClass & canvas, float y)
{
	float const w = (SHELL_CONTENT_W - TAB_GAP * (TAB_COLUMNS - 1)) / TAB_COLUMNS;
	for (int tab = 0; tab < TAB_COUNT; tab++) {
		float x = SHELL_MARGIN + (tab % TAB_COLUMNS) * (w + TAB_GAP);
		float ty = y + (tab / TAB_COLUMNS) * (TAB_H + TAB_GAP);
		bool selected = tab == Tab;
		bool hover = Is_Hover(HIT_TAB, tab);
		ShellFocusInkType const mark = Shell_Open_Tab(canvas, x, ty, w, TAB_H, selected, hover);
		unsigned const ink = mark.Ink;
		unsigned const soft = selected ? mark.Accent : mark.InkSoft;

		int unlocked = 0;
		int total = 0;
		if (tab == 0) {
			total = Achievements_Count();
			unlocked = Achievements_Unlocked_Count();
		} else {
			total = Achievements_Category_Count(tab - 1, &unlocked);
		}

		char count[24];
		snprintf(count, sizeof(count), "%d/%d", unlocked, total);
		float const cw = canvas.Measure(count, SHELL_FONT_MONO, 22.0f, 0.06f);
		canvas.Text(x + w - 20.0f, ty + TAB_H / 2.0f - 14.0f, count, SHELL_FONT_MONO, 22.0f, soft, SHELL_ALIGN_RIGHT, 0.06f);
		char const * label = tab == 0 ? "ALL" : Achievements_Category_Short(tab - 1);
		float const lx = x + 28.0f;
		float const room = x + w - 20.0f - cw - 16.0f - lx;
		float size = 26.0f;
		while (size > 16.0f && canvas.Measure(label, SHELL_FONT_DISPLAY, size, 0.06f) > room) size -= 1.0f;
		Fit_Line(canvas, lx, ty + TAB_H / 2.0f - 16.0f + (26.0f - size) * 0.5f, room, label, SHELL_FONT_DISPLAY, size, ink, SHELL_ALIGN_LEFT, 0.06f);
		if (unlocked > 0 && total > 0) {
			Shell_Quiet_Ground(canvas, x, ty + TAB_H - 6.0f, w, 6.0f, true);
			canvas.Fill(x, ty + TAB_H - 6.0f, w * unlocked / total, 6.0f, SHELL_GREEN);
		}
		Hit(x, ty, w, TAB_H, HIT_TAB, tab);
	}

	static char const * const _filters[FILTER_COUNT] = {"STATUS " SHELL_DOT " ALL", "STATUS " SHELL_DOT " UNLOCKED", "STATUS " SHELL_DOT " LOCKED"};
	float const fx = SHELL_MARGIN + (TAB_COUNT % TAB_COLUMNS) * (w + TAB_GAP);
	float const fy = y + (TAB_COUNT / TAB_COLUMNS) * (TAB_H + TAB_GAP);
	Cycler(canvas, fx, fy, w, TAB_H, _filters[Filter], HIT_FILTER, 0);
	Tip(fx, fy, w, TAB_H, "Cycle achievement status (F)");
}


// How many of each tier are held. The whole count stands on the tab of all categories.
void AchievementsScreenClass::Render_Summary(ShellCanvasClass & canvas, float y, float h)
{
	Panel(canvas, SHELL_MARGIN, y, SHELL_CONTENT_W, h);
	char text[48];
	static int const _tiers[] = {ACH_TIER_GOLD, ACH_TIER_SILVER, ACH_TIER_BRONZE, ACH_TIER_SINGLE};
	float tx = SHELL_MARGIN + 32.0f;
	for (int tier : _tiers) {
		int tier_done = 0;
		int tier_total = Achievements_Tier_Count(tier, &tier_done);
		Draw_Tier(canvas, tx + 34.0f, y + h / 2.0f, 34.0f, tier);
		snprintf(text, sizeof(text), "%d / %d", tier_done, tier_total);
		canvas.Text(tx + 84.0f, y + h / 2.0f - 36.0f, text, SHELL_FONT_DISPLAY, 34.0f, tier_done > 0 ? SHELL_WHITE : SHELL_MUTED);
		canvas.Text(tx + 84.0f, y + h / 2.0f + 14.0f, Achievements_Tier_Name(tier), SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		tx += SHELL_CONTENT_W / 4.0f;
	}
}


void AchievementsScreenClass::Render_Grid(ShellCanvasClass & canvas, float y, float h)
{
	bool const holo = Holo_Drawing(canvas);
	float const hero_w = holo ? 700.0f : 0.0f;
	float const hero_gap = holo ? 28.0f : 0.0f;
	float const area_w = SHELL_CONTENT_W - hero_w - hero_gap;
	Motion_Panel(SHELL_MARGIN, y, area_w, h);
	float const gridw = area_w - SCROLL_GUTTER;
	int const cols = holo ? 2 : COLUMNS;
	float const cardw = (gridw - CARD_GAP * (cols - 1)) / cols;
	float const cardh = (h - CARD_GAP * (ROWS - 1)) / ROWS;

	std::vector<int> shown = Visible();
	TotalRows = ((int)shown.size() + cols - 1) / cols;
	Scroll = std::clamp(Scroll, 0, std::max(0, TotalRows - ROWS));

	if (Achievements_Count() == 0) {
		canvas.Text(SHELL_MARGIN + SHELL_CONTENT_W / 2.0f, y + h / 2.0f - 20.0f, "ACHIEVEMENTS.INI NOT FOUND OR EMPTY",
			SHELL_FONT_MONO, 26.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.14f);
		return;
	}
	if (shown.empty()) {
		char const * empty = Filter == FILTER_DONE ? "NOTHING UNLOCKED HERE YET" : (Filter == FILTER_OPEN ? "EVERYTHING HERE IS UNLOCKED" : "NO ACHIEVEMENTS IN THIS CATEGORY");
		canvas.Text(SHELL_MARGIN + area_w / 2.0f, y + h / 2.0f - 20.0f, empty,
			SHELL_FONT_MONO, 26.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.14f);
		return;
	}

	if (std::find(shown.begin(), shown.end(), Selected) == shown.end()) {
		Selected = shown.front();
		for (int slot = 0; slot < std::min((int)shown.size(), ROWS * cols); slot++) {
			if (Achievements_Progress(shown[slot]).Unlocked) {
				Selected = shown[slot];
				break;
			}
		}
	}

	// The choice stays in view: scrolled past, it goes to the card at the edge in the same column.
	int const chosen = (int)(std::find(shown.begin(), shown.end(), Selected) - shown.begin());
	int const line = std::clamp(chosen / cols, Scroll, Scroll + ROWS - 1);
	Selected = shown[std::min(line * cols + chosen % cols, (int)shown.size() - 1)];

	for (int row = 0; row < ROWS; row++) {
		for (int column = 0; column < cols; column++) {
			int slot = (Scroll + row) * cols + column;
			if (slot >= (int)shown.size()) continue;
			float x = SHELL_MARGIN + column * (cardw + CARD_GAP);
			float cy = y + row * (cardh + CARD_GAP);
			int index = shown[slot];
			Hit(x, cy, cardw, cardh, HIT_CARD, index);
			Render_Card(canvas, x, cy, cardw, cardh, index, Is_Hover(HIT_CARD, index));
		}
	}

	float const right = SHELL_MARGIN + area_w;
	if (ScrollBar.Draw(canvas, right, y, h, TotalRows, ROWS, Scroll, Is_Hover_Id(HIT_SCROLL))) {
		Hit(right - ScrollBar.WIDTH, y, ScrollBar.WIDTH, h, HIT_SCROLL, 0, SHELL_HIT_DRAG);
	}

	if (holo && Selected >= 0) {
		AchievementDefType const * def = Achievements_Def(Selected);
		if (def != nullptr) {
			AchievementProgressType const prog = Achievements_Progress(Selected);
			bool const done = prog.Unlocked;
			bool const sealed = def->Hidden && !done;
			float const hx = SHELL_MARGIN + area_w + hero_gap;
			float const hw = hero_w;
			Motion_Panel(hx, y, hw, h);
			// The medal, its name and how far along it is stand in the middle of the panel.
			float const py = y + (h - 944.0f) / 2.0f;
			unsigned const trim = Shell_Highlight(canvas);
			canvas.Fill(hx, y, hw, h, 0x05090Bu, 186);
			canvas.Fill_Radial_Gradient(hx + hw * 0.5f, py + 360.0f, 340.0f, 340.0f, done ? Tier_Color(def->Tier) : 0x31413Cu, done ? 46 : 26, 12, 0.58f, 0);
			canvas.Fill(hx, y, hw, 3.0f, trim);
			canvas.Fill(hx, y + h - 3.0f, hw, 3.0f, trim);
			static unsigned const _ribbons[10] = {0xCC9428u, 0xBA251Eu, 0x7651ABu, 0x408364u, 0x476895u, 0x7A9D4Au, 0x218D96u, 0xAC612Fu, 0x618963u, 0x973C45u};
			int const medal_tier = (def->Tier == ACH_TIER_GOLD) ? 2 : (def->Tier == ACH_TIER_SILVER ? 1 : (def->Tier == ACH_TIER_BRONZE ? 0 : 3));
			unsigned const ribbon = _ribbons[std::abs((int)def->Category) % 10];
			float const spin = 0.0f;
			canvas.Draw_Sculpted_Medal(hx + hw * 0.5f, py + 368.0f, 168.0f, done ? medal_tier : 3, done ? ribbon : 0x2A3236u,
				sealed ? "LOCK" : def->Glyph.c_str(), spin, true, 0, !done);
			std::string const tag = sealed ? "HIDDEN COMMENDATION" : Tag_Text(*def);
			canvas.Text(hx + hw * 0.5f, py + 610.0f, tag.c_str(), SHELL_FONT_MONO, 22.0f, done ? Tier_Color(def->Tier) : SHELL_MUTED, SHELL_ALIGN_CENTER, 0.16f);
			char const * title = sealed ? "CLASSIFIED" : def->Name.c_str();
			float tsz = 38.0f;
			while (tsz > 22.0f && canvas.Measure(title, SHELL_FONT_DISPLAY, tsz, 0.04f) > hw - 96.0f) tsz -= 2.0f;
			canvas.Text(hx + hw * 0.5f, py + 660.0f + (38.0f - tsz) * 0.5f, title, SHELL_FONT_DISPLAY, tsz, done ? SHELL_WHITE : SHELL_SOFT, SHELL_ALIGN_CENTER, 0.04f);
			std::string const status = Status_Text(*def, prog, sealed);
			canvas.Text(hx + hw * 0.5f, py + 736.0f, status.c_str(), SHELL_FONT_MONO, 26.0f, done ? SHELL_GREEN : SHELL_WHITE, SHELL_ALIGN_CENTER, 0.10f);
			if (def->Counter && !sealed && !done) {
				canvas.Fill(hx + 72.0f, py + 788.0f, hw - 144.0f, 12.0f, SHELL_BLACK);
				canvas.Fill(hx + 72.0f, py + 788.0f, (hw - 144.0f) * std::min(1.0f, prog.Progress / (float)std::max(1, def->Goal)), 12.0f, trim);
			}
		}
	}
}


void AchievementsScreenClass::Render_Card(ShellCanvasClass & canvas, float x, float y, float w, float h, int index, bool hover)
{
	AchievementDefType const * def = Achievements_Def(index);
	if (def == nullptr) return;
	AchievementProgressType progress = Achievements_Progress(index);
	bool const done = progress.Unlocked;
	bool const sealed = def->Hidden && !done;

	// On the holotable a sealed card stands on the rows' translucent ground, not an opaque face.
	if (done || sealed) {
		canvas.Fill(x, y, w, h, done ? SHELL_PANEL2 : (Holo_Drawing(canvas) ? SHELL_BLACK : HIDDEN_FACE));
	} else {
		Shell_Open_Ground(canvas, x, y, w, h);
	}
	if (Holo_Drawing(canvas) && index == Selected) {
		Shell_Focus(canvas, x, y, w, h);
	} else {
		if (hover) Shell_Quiet_Ground(canvas, x, y, w, h, true);
		if (done) canvas.Fill(x, y, 6.0f, h, SHELL_GREEN);
	}

	// The emblem: the earned badge, as the unlock notice and the score screens draw it, or a dark
	// plate until then, with the glyph or, sealed, the lock.
	float const r = EMBLEM_R;
	float const dx = x + CARD_PAD + r;
	float const dy = y + (h - GAUGE_H) / 2.0f;
	if (done) {
		Shell_Draw_Achievement_Badge(canvas, index, dx, dy, r);
	} else if (Holo_Drawing(canvas)) {
		canvas.Draw_Sculpted_Medal(dx, dy, r, 3, 0x2A3236u, sealed ? "LOCK" : def->Glyph.c_str(), 0.0f, false, 0, true);
	} else {
		unsigned const face = sealed ? HIDDEN_FACE : LOCKED_FACE;
		Draw_Plate(canvas, dx, dy, r, face);
		Draw_Glyph(canvas, sealed ? std::string("LOCK") : def->Glyph, dx, dy, r * 0.58f, LOCKED_INK, face);
	}

	float const tx = x + CARD_PAD + r * 2.0f + CARD_PAD;
	float const tw = x + w - CARD_PAD - tx;
	float const status_y = y + h - STATUS_FROM_FOOT;
	float const top = y + DESCRIPTION_FROM_TOP;
	CardTextType text = Card_Text(canvas, *def, sealed, tw, status_y - 10.0f - top);

	unsigned const title_ink = done ? SHELL_WHITE : (sealed ? SHELL_MUTED : SHELL_SOFT);
	if (text.Cut && Holo_Drawing(canvas)) {
		// On the holotable a title is never cut: it shrinks to its floor, then scrolls.
		Fit_Line(canvas, tx, y + TITLE_FROM_TOP, tw, sealed ? "CLASSIFIED" : def->Name.c_str(), SHELL_FONT_DISPLAY, TITLE_SIZE, title_ink);
	} else {
		canvas.Text(tx, y + TITLE_FROM_TOP + (TITLE_SIZE - text.TitleSize) * 0.5f, text.Title.c_str(), SHELL_FONT_DISPLAY, text.TitleSize, title_ink);
	}
	for (int line = 0; line < (int)text.Lines.size(); line++) {
		if (text.LastScrolls && line == (int)text.Lines.size() - 1) {
			Fit_Line(canvas, tx, top + line * text.LineSize * LINE_SPACING, tw, text.Lines[line].c_str(), SHELL_FONT_BODY, text.LineSize, done ? SHELL_SOFT : SHELL_MUTED);
			continue;
		}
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
		canvas.Fill(x + 2.0f, y + h - GAUGE_H - 2.0f, (w - 4.0f) * std::min(1.0f, progress.Progress / (float)std::max(1, def->Goal)), GAUGE_H, Shell_Highlight(canvas));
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
	if (canvas.Get_Skin() != nullptr) {
		static unsigned const _ribbons[10] = {0xCC9428u, 0xBA251Eu, 0x7651ABu, 0x408364u, 0x476895u, 0x7A9D4Au, 0x218D96u, 0xAC612Fu, 0x618963u, 0x973C45u};
		int const medal_tier = (def->Tier == ACH_TIER_GOLD) ? 2 : (def->Tier == ACH_TIER_SILVER ? 1 : (def->Tier == ACH_TIER_BRONZE ? 0 : 3));
		unsigned const ribbon = _ribbons[std::abs((int)def->Category) % 10];
		canvas.Draw_Sculpted_Medal(cx, cy, r, medal_tier, ribbon, def->Glyph.c_str(), 0.0f, r >= 64.0f, 0, false);
		return;
	}
	Draw_Plate(canvas, cx, cy, r, Tier_Color(def->Tier));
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
	Shell_Open_Ground(canvas, x, y, w, h);

	// The head, as the other panels of the screen have it.
	float headx = x + 20.0f;
	if (canvas.Get_Skin() != nullptr) {
		canvas.Fill(x, y + 18.0f, 6.0f, 32.0f, Shell_Highlight(canvas));
	} else {
		canvas.Fill(x, y, 12.0f, 68.0f, SHELL_GREEN);
		headx = x + 36.0f;
	}
	canvas.Text(headx, y + 15.0f, "EARNED", SHELL_FONT_DISPLAY, 24.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.1f);

	// Up to three share the width, or two and a word of how many more there are. A medal with its ribbon stands
	// 1.34 radii above its centre and 1.06 below.
	float const top = y + 66.0f;
	float const room = y + h - 10.0f - top;
	int const count = (int)ids.size();
	int const slots = std::min(count, 3);
	int const shown = count > slots ? slots - 1 : count;
	char more[32] = {};
	if (shown < count) snprintf(more, sizeof(more), "+%d MORE", count - shown);
	float const morew = shown < count ? canvas.Measure(more, SHELL_FONT_MONO, 26.0f, 0.08f) + 24.0f : 0.0f;
	float const each = (w - 48.0f - morew) / shown;
	float const r = std::min(48.0f, room / 2.4f);
	float const cy = top + (room - r * 2.4f) / 2.0f + r * 1.34f;
	for (int slot = 0; slot < shown; slot++) {
		int index = -1;
		for (int at = 0; at < Achievements_Count(); at++) {
			if (Achievements_Def(at)->Id == ids[slot]) index = at;
		}
		AchievementDefType const * def = Achievements_Def(index);
		if (def == nullptr) continue;
		float const sx = x + 24.0f + slot * each;
		Shell_Draw_Achievement_Badge(canvas, index, sx + r * 1.2f, cy, r);
		float const tx = sx + r * 2.4f + 24.0f;
		float const tw = each - (tx - sx) - 24.0f;
		// The name, and under it what it was given for where that fits in two lines.
		std::vector<std::string> const lines = Shell_Wrap(canvas, def->Description.c_str(), SHELL_FONT_BODY, 22.0f, tw);
		bool const told = !def->Description.empty() && lines.size() <= 2;
		float size = 30.0f;
		std::string const name = Shell_Achievement_Fit(canvas, def->Name.c_str(), SHELL_FONT_DISPLAY, size, 20.0f, tw);
		float ty = top + (room - 38.0f - (told ? lines.size() * 30.0f : 0.0f)) / 2.0f;
		canvas.Text(tx, ty, name.c_str(), SHELL_FONT_DISPLAY, size, SHELL_WHITE);
		ty += 40.0f;
		for (size_t line = 0; told && line < lines.size(); line++, ty += 30.0f) {
			canvas.Text(tx, ty, lines[line].c_str(), SHELL_FONT_BODY, 22.0f, SHELL_MUTED);
		}
	}
	if (shown < count) {
		canvas.Text(x + 24.0f + shown * each + 24.0f, top + room / 2.0f - 16.0f, more, SHELL_FONT_MONO, 26.0f, SHELL_SOFT, SHELL_ALIGN_LEFT, 0.08f);
	}
}


void Shell_Achievements_Holo_Shoot(char const * folder, char const * scheme)
{
	AchievementsScreenClass screen;
	screen.Holo_Shot_Page(folder, "achievements", scheme, [](ShellScreenClass & shown, void *) {
		shown.Shot_Key(VK_RIGHT);
	}, nullptr, "tab");
	// The same page drawn flat (the holotable off), as it always was.
	{
		char path[MAX_PATH];
		snprintf(path, sizeof(path), "%s/p2_achievements_%s_flat_1920x1080.bmp", folder, scheme);
		screen.Snapshot(path, 1920, 1080);
	}
}


void Shell_Achievements_Nested_Holo_Shoot(char const * folder, char const * scheme)
{
	AchievementsScreenClass screen;
	screen.Begin();
	screen.Holo_Shot_Passes(60);
	struct ShotType {
		ShellScreenClass * Screen;
		char const * Folder;
		std::string Name;
	};
	ShotType shot = {&screen, folder, std::string("p2r_nested_prompt_") + scheme};
	DebugString("HoloShot: nested: before the prompt the holotable %s a window over it (presenting %s)\n",
		HoloShellClass::Get().Can_Modal() ? "can take" : "CANNOT take", Video_Shell_Presenting() ? "yes" : "no");
	Shell_Holo_Shot_Prompt("Review test: a window over a page opened from a page.", [](void * context) {
		ShotType & s = *static_cast<ShotType *>(context);
		// Over the holotable the prompt is its modal layer and the holotable keeps presenting; a prompt that is not
		// hands the holotable over to the 16-bit surface first.
		DebugString("HoloShot: %s: the prompt %s the holotable's modal layer\n", s.Name.c_str(), GpuShell_Has_Layer(HOLO_MODAL) && Video_Shell_Presenting() ? "is on" : "is NOT on");
		s.Screen->Holo_Shot_Passes(30);
		s.Screen->Holo_Shot_Still(s.Folder, s.Name.c_str());
	}, &shot);
	screen.Holo_Shot_Passes(20);
	screen.End();
}


void Shell_Achievements_Badge_Shoot(char const * folder, char const * scheme)
{
	char name[MAX_PATH];
	AchievementsScreenClass screen;
	HoloShellClass::Get().Freeze(Holo_Shot_Clock());
	screen.Begin();
	screen.Holo_Shot_Passes(72);
	// The last rows hold the oldest earned entries, then those not started, then the sealed ones.
	screen.Shot_Key(VK_END);
	screen.Holo_Shot_Passes(20, true);
	snprintf(name, sizeof(name), "ach_%s_holo", scheme);
	screen.Holo_Shot_Still(folder, name);
	screen.Holo_Shot_Passes(3, true);
	screen.End();
	for (int lines : {1080, 2160}) {
		snprintf(name, sizeof(name), "%s/ach_%s_flat_%dx%d.bmp", folder, scheme, lines * 16 / 9, lines);
		screen.Snapshot(name, lines * 16 / 9, lines);
	}

	// The unlock notice, laid out as Update_Achievement_Toast (hud.cpp) lays it out, one entry of each tier.
	int entries[ACH_TIER_COUNT] = {-1, -1, -1, -1};
	for (int index = 0; index < Achievements_Count(); index++) {
		int const tier = Achievements_Def(index)->Tier;
		if (tier >= 0 && tier < ACH_TIER_COUNT && entries[tier] < 0) entries[tier] = index;
	}
	float const boxw = 760.0f;
	float const boxh = 140.0f;
	float const gap = 20.0f;
	for (int lines : {1080, 2160}) {
		float const scale = lines / 2160.0f;
		int const width = (int)ceilf(boxw * scale);
		int const height = (int)ceilf((ACH_TIER_COUNT * (boxh + gap) - gap) * scale);
		ShellCanvasClass canvas;
		if (!canvas.Resize(width, height)) continue;
		canvas.Clear(SHELL_BLACK);
		for (int tier = 0; tier < ACH_TIER_COUNT; tier++) {
			AchievementDefType const * def = Achievements_Def(entries[tier]);
			if (def == nullptr) continue;
			unsigned const metal = Tier_Color(def->Tier);
			canvas.Set_Transform(scale, 0.0f, floorf(tier * (boxh + gap) * scale));
			canvas.Fill(0.0f, 0.0f, boxw, boxh, SHELL_PANEL);
			canvas.Fill(0.0f, 0.0f, 8.0f, boxh, metal);
			Shell_Draw_Achievement_Badge(canvas, entries[tier], 32.0f + 50.0f, boxh / 2.0f, 50.0f);
			float const tx = 32.0f + 100.0f + 28.0f;
			float const tw = boxw - tx - 24.0f;
			canvas.Text(tx, 16.0f, "ACHIEVEMENT UNLOCKED", SHELL_FONT_MONO, 20.0f, metal, SHELL_ALIGN_LEFT, 0.14f);
			float size = 34.0f;
			std::string const title = Shell_Achievement_Fit(canvas, def->Name.c_str(), SHELL_FONT_DISPLAY, size, 22.0f, tw);
			canvas.Text(tx, 44.0f + (34.0f - size) * 0.5f, title.c_str(), SHELL_FONT_DISPLAY, size, SHELL_WHITE);
			size = 20.0f;
			std::string const line = Shell_Achievement_Fit(canvas, def->Description.c_str(), SHELL_FONT_BODY, size, 15.0f, tw);
			canvas.Text(tx, 96.0f + (20.0f - size) * 0.5f, line.c_str(), SHELL_FONT_BODY, size, SHELL_SOFT);
			canvas.Frame(0.0f, 0.0f, boxw, boxh, 2.0f, SHELL_RULE2);
		}
		canvas.Sync();
		snprintf(name, sizeof(name), "%s/ach_toast_%s_%d.bmp", folder, scheme, lines);
		FILE * file = fopen(name, "wb");
		if (file == nullptr) continue;
		uint32_t const image = (uint32_t)width * (uint32_t)height * 4u;
		uint8_t header[54] = {'B', 'M'};
		auto put32 = [&header](int at, uint32_t value) {
			for (int byte = 0; byte < 4; byte++) header[at + byte] = (uint8_t)(value >> (8 * byte));
		};
		put32(2, 54u + image);
		put32(10, 54u);
		put32(14, 40u);
		put32(18, (uint32_t)width);
		put32(22, (uint32_t)-height);
		header[26] = 1;
		header[28] = 32;
		put32(34, image);
		fwrite(header, 1, sizeof(header), file);
		fwrite(canvas.Get_Pixels(), 4, (size_t)width * height, file);
		fclose(file);
		DebugString("HoloShot: %s saved\n", name);
	}
}
