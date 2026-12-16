/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

// The HUD's radial menus ("wheels"): the arch that stands on the command bar (taunts, quick replies and gifts of credits) and the
// beacon's ring (hud.cpp). Geometry, layout, paging, hit testing, the press gesture and what each pick does, as pure
// functions of their arguments; time is passed in. Lengths are screen pixels (layouts are made at the HUD scale), angles are degrees clockwise from
// straight up in [0, 360), and screen y grows downwards. Presentation only: nothing here reads or writes
// simulation state.
namespace RadialMenu
{
	float const PI_F = 3.14159265358979f;

	//---- geometry -------------------------------------------------------------------------------------------

	// The direction of (dx, dy) from the centre.
	inline float Angle_Of(float dx, float dy)
	{
		float deg = std::atan2(dx, -dy) * (180.0f / PI_F);
		if (deg < 0.0f) {
			deg += 360.0f;
		}
		if (deg >= 360.0f) {
			deg -= 360.0f;
		}
		return(deg);
	}


	inline void Point_At(float cx, float cy, float r, float deg, float & x, float & y)
	{
		float const rad = deg * (PI_F / 180.0f);
		x = cx + r * std::sin(rad);
		y = cy - r * std::cos(rad);
	}


	// Wedge i of the n of a whole ring, wedge 0 centred on the top. An angle exactly on a border belongs to the wedge
	// clockwise of it.
	inline int Wedge_At(float deg, int n)
	{
		if (n <= 0) {
			return(-1);
		}
		float const step = 360.0f / n;
		float a = std::fmod(deg + step / 2.0f, 360.0f);
		if (a < 0.0f) {
			a += 360.0f;
		}
		int const i = (int)std::floor(a / step);
		return(i < 0 ? 0 : (i >= n ? n - 1 : i));
	}


	inline float Wedge_Mid(int i, int n)
	{
		return(i * 360.0f / n);
	}


	// Outline of an annular sector, for a polygon fill: the outer arc a0 to a1, then the inner arc back, in steps of
	// at most max_step degrees. Writes x, y pairs and returns the point count, or 0 when max_points is too small.
	inline int Sector_Points(float cx, float cy, float r1, float r2, float a0, float a1, float max_step, float * xy, int max_points)
	{
		float const sweep = a1 - a0;
		int steps = (int)std::ceil(std::fabs(sweep) / (max_step > 0.0f ? max_step : 1.0f));
		if (steps < 1) {
			steps = 1;
		}
		int const count = (steps + 1) * 2;
		if (count > max_points) {
			return(0);
		}
		int at = 0;
		for (int s = 0; s <= steps; s++) {
			Point_At(cx, cy, r2, a0 + sweep * s / steps, xy[at * 2], xy[at * 2 + 1]);
			at++;
		}
		for (int s = steps; s >= 0; s--) {
			Point_At(cx, cy, r1, a0 + sweep * s / steps, xy[at * 2], xy[at * 2 + 1]);
			at++;
		}
		return(count);
	}

	//---- layout ---------------------------------------------------------------------------------------------

	struct LayoutType
	{
		float CentreR;		// The centre: the dead zone. The arch shows its words and chips there, the beacon's ring is open.
		float BandR;		// Between the arch's inner and outer row; CentreR when there is one row.
		float OuterR;		// Outer edge of the wedges.
		float PlatePad;		// The plate's radius is OuterR + PlatePad.
		float EdgeSlack;	// Where no flick is allowed, a point this far past OuterR still picks.
		float Margin;		// Kept between the wheel and the edge of the area it is clamped into.
	};


	// Design units are those of a 2160-line screen; scale is the HUD's (screen height / 2160).
	inline LayoutType Arch_Layout(float scale)
	{
		return(LayoutType{300.0f * scale, 524.0f * scale, 748.0f * scale, 3.0f * scale, 8.0f * scale, 8.0f * scale});
	}


	inline LayoutType Beacon_Layout(float scale)
	{
		return(LayoutType{156.0f * scale, 156.0f * scale, 400.0f * scale, 4.0f * scale, 8.0f * scale, 16.0f * scale});
	}


	struct BoxType
	{
		float X;
		float Y;
		float W;
		float H;

		bool Contains(float x, float y) const {return(W > 0.0f && H > 0.0f && x >= X && x < X + W && y >= Y && y < Y + H);}
	};


	inline float Plate_Radius(LayoutType const & l)
	{
		return(l.OuterR + l.PlatePad);
	}


	// Moves (cx, cy) the least distance that puts the whole ring plus the margin inside the area. On an axis where the
	// area is too small for it, the ring is centred in the area.
	inline void Clamp_Centre(LayoutType const & l, BoxType const & area, float & cx, float & cy)
	{
		float const room = Plate_Radius(l) + l.Margin;
		auto clamp = [room](float at, float from, float size) -> float {
			float const lo = from + room;
			float const hi = from + size - room;
			if (lo > hi) {
				return(from + size / 2.0f);
			}
			return((at < lo) ? lo : ((at > hi) ? hi : at));
		};
		cx = clamp(cx, area.X, area.W);
		cy = clamp(cy, area.Y, area.H);
	}


	// What the wheel covers: the ring's square, or for an arch the half above its centre.
	inline BoxType Plate_Box(LayoutType const & l, float cx, float cy, bool arch)
	{
		float const r = Plate_Radius(l);
		return(BoxType{cx - r, cy - r, r * 2.0f, arch ? r : r * 2.0f});
	}


	// Where the arch stands: its centre on the bar's top edge, its left end a margin from the view's left edge.
	inline void Arch_Centre(LayoutType const & l, float area_left, float bar_top, float & cx, float & cy)
	{
		cx = area_left + l.OuterR + l.Margin;
		cy = bar_top;
	}


	// Is a ring centred on the point that was pressed, so that the direction of the hand matches the direction
	// from the centre? Not when the clamp moved it.
	inline bool Is_Flick(float cx, float cy, float px, float py)
	{
		return(std::fabs(cx - px) <= 1.0f && std::fabs(cy - py) <= 1.0f);
	}

	//---- content shape --------------------------------------------------------------------------------------

	int const INNER_MAX = 6;			// The most slots the arch's inner and outer row hold.
	int const OUTER_MAX = 7;
	int const ARCH_MAX = INNER_MAX + OUTER_MAX;		// From 14 lines on, pages of 12 and a More slot.
	int const PAGE_LINES = ARCH_MAX - 1;

	struct PageType
	{
		int First;		// The first line (in display order) on the page.
		int Count;		// Lines on the page.
		bool More;		// The last wedge is More.
		int Wedges;		// Count, plus one for More.
	};


	inline int Page_Count(int total)
	{
		if (total <= ARCH_MAX) {
			return(1);
		}
		return((total + PAGE_LINES - 1) / PAGE_LINES);
	}


	// The page wraps, so More on the last page leads back to the first.
	inline PageType Page_Of(int total, int page)
	{
		if (total <= 0) {
			return(PageType{0, 0, false, 0});
		}
		if (total <= ARCH_MAX) {
			return(PageType{0, total, false, total});
		}
		int const pages = Page_Count(total);
		page = ((page % pages) + pages) % pages;
		int const first = page * PAGE_LINES;
		int const count = (total - first < PAGE_LINES) ? total - first : PAGE_LINES;
		return(PageType{first, count, true, count + 1});
	}


	// The display order of a table's lines, given the category of each line in table order: the categories in the
	// order of their first appearance, and the lines of one category in table order.
	inline std::vector<int> Display_Order(std::vector<int> const & categories)
	{
		std::vector<int> seen;
		for (int category : categories) {
			bool found = false;
			for (int known : seen) {
				found = found || (known == category);
			}
			if (!found) {
				seen.push_back(category);
			}
		}
		std::vector<int> order;
		for (int category : seen) {
			for (int line = 0; line < (int)categories.size(); line++) {
				if (categories[(size_t)line] == category) {
					order.push_back(line);
				}
			}
		}
		return(order);
	}


	// How many of a page's wedges stand in the arch's inner row; the rest stand in the outer one. categories holds the
	// category of each wedge (a More wedge may carry any). The rows part where a category ends, so that a row never
	// mixes half of one with another, at the boundary nearest to the even 5 to 6 share; without a boundary that fits the
	// rows, they part at that share.
	inline int Inner_Count(std::vector<int> const & categories)
	{
		int const total = (int)categories.size();
		int const least = (total > OUTER_MAX) ? total - OUTER_MAX : 0;
		int share = total * 5 / 11;
		share = (share < least) ? least : ((share > INNER_MAX) ? INNER_MAX : share);
		int best = -1;
		for (int at = (least > 1) ? least : 1; at < total && at <= INNER_MAX; at++) {
			if (categories[(size_t)at] == categories[(size_t)at - 1] || at > total - at) {
				continue;
			}
			if (best < 0 || std::abs(at - share) < std::abs(best - share)) {
				best = at;
			}
		}
		return(best >= 0 ? best : share);
	}


	// A slot's label on one row, or on two when it is long and has a space to part at: the one nearest the middle.
	// Returns the number of rows.
	inline int Split_Label(std::string const & label, std::string & first, std::string & second)
	{
		size_t best = std::string::npos;
		if (label.size() > 11) {
			float const middle = label.size() / 2.0f;
			for (size_t at = 0; at < label.size(); at++) {
				if (label[at] == ' ' && (best == std::string::npos || std::fabs(at - middle) < std::fabs(best - middle))) {
					best = at;
				}
			}
		}
		first = label.substr(0, best);
		second = (best == std::string::npos) ? std::string() : label.substr(best + 1);
		return(best == std::string::npos ? 1 : 2);
	}

	//---- hit testing ----------------------------------------------------------------------------------------

	enum TargetKind
	{
		TARGET_NONE,		// Nothing: a dead area, or nothing is pointed yet.
		TARGET_CENTRE,
		TARGET_WEDGE,
		TARGET_OUTSIDE,
		TARGET_ORIGIN,		// The bar button that opened the wheel.
		TARGET_CHIP			// A small button in the arch's centre.
	};

	struct TargetType
	{
		TargetKind Kind;
		int Wedge;			// For TARGET_WEDGE the wedge, for TARGET_CHIP the chip, else -1.

		bool operator == (TargetType const & that) const {return(Kind == that.Kind && Wedge == that.Wedge);}
		bool operator != (TargetType const & that) const {return(!(*this == that));}
	};

	int const CHIP_MAX = 4;

	struct WheelGeomType
	{
		float CX;			// The ring's centre, or the middle of the arch's foot on the bar's top edge.
		float CY;
		LayoutType Layout;
		int Wedges;
		bool Arch;			// A half ring standing on the bar, in two rows; else a whole ring with wedge 0 centred on the top.
		int Inner;			// Arch: wedges 0 to Inner - 1 are the inner row, the others the outer row, each left to right.
		BoxType Origin;		// Arch: the bar button it belongs to; W 0 for none.
		BoxType Chips[CHIP_MAX];
		int ChipCount;
	};


	// The sector of a wedge: its radii, and its edges in degrees from straight up (an arch runs from -90 to 90).
	struct SectorType
	{
		float R1;
		float R2;
		float A0;
		float A1;
	};


	inline SectorType Wedge_Sector(WheelGeomType const & w, int wedge)
	{
		if (!w.Arch) {
			float const half = 180.0f / w.Wedges;
			float const mid = Wedge_Mid(wedge, w.Wedges);
			return(SectorType{w.Layout.CentreR, w.Layout.OuterR, mid - half, mid + half});
		}
		bool const inner = wedge < w.Inner;
		int const count = inner ? w.Inner : w.Wedges - w.Inner;
		int const at = inner ? wedge : wedge - w.Inner;
		return(SectorType{(inner || w.Inner <= 0) ? w.Layout.CentreR : w.Layout.BandR, (inner && w.Inner < w.Wedges) ? w.Layout.BandR : w.Layout.OuterR,
			-90.0f + at * 180.0f / count, -90.0f + (at + 1) * 180.0f / count});
	}


	// What a point is over. hold: the press has turned into a hold; flick: past the outer edge the direction alone
	// picks in a hold (a ring centred on its press, or an arch dragged open from its button). On an arch the bar cancels.
	inline TargetType Hit(WheelGeomType const & w, float x, float y, bool hold, bool flick)
	{
		float const dx = x - w.CX;
		float const dy = y - w.CY;
		float const d = std::sqrt(dx * dx + dy * dy);
		if (w.Arch) {
			if (y >= w.CY) {
				return(TargetType{w.Origin.Contains(x, y) ? TARGET_ORIGIN : TARGET_OUTSIDE, -1});
			}
			for (int chip = 0; chip < w.ChipCount; chip++) {
				if (w.Chips[chip].Contains(x, y)) {
					return(TargetType{TARGET_CHIP, chip});
				}
			}
		}
		if (d < w.Layout.CentreR) {
			return(TargetType{TARGET_CENTRE, -1});
		}
		bool ring = d < w.Layout.OuterR;
		if (!ring && hold) {
			ring = flick || d < w.Layout.OuterR + w.Layout.EdgeSlack;
		}
		if (!ring) {
			return(TargetType{TARGET_OUTSIDE, -1});
		}
		if (w.Wedges <= 0) {
			return(TargetType{TARGET_NONE, -1});
		}
		if (!w.Arch) {
			return(TargetType{TARGET_WEDGE, Wedge_At(Angle_Of(dx, dy), w.Wedges)});
		}
		bool const inner = w.Inner > 0 && (d < w.Layout.BandR || w.Inner >= w.Wedges);
		int const count = inner ? w.Inner : w.Wedges - w.Inner;
		float const along = std::fmod(Angle_Of(dx, dy) + 90.0f, 360.0f);		// 0 at the left end, 180 at the right.
		int at = (int)std::floor(along * count / 180.0f);
		at = (at < 0) ? 0 : ((at >= count) ? count - 1 : at);
		return(TargetType{TARGET_WEDGE, inner ? at : w.Inner + at});
	}

	//---- gesture --------------------------------------------------------------------------------------------

	enum ControlType
	{
		CONTROL_NONE,		// Opened in click mode.
		CONTROL_LEFT,		// Opened by a left press, which is still down.
		CONTROL_KEY			// Opened by a key, which is still down.
	};

	enum PhaseType
	{
		PHASE_CLOSED,
		PHASE_PRESSED,		// The control is down and has not moved far enough to be a hold: nothing is pointed.
		PHASE_HOLDING,		// The control is down and has moved: its release picks.
		PHASE_OPEN			// Click mode: a click picks.
	};

	enum GestureEventKind
	{
		EV_NONE,
		EV_TAP,				// The control went up without moving: the wheel stays open in click mode.
		EV_HOLD_RELEASE,
		EV_CLICK,
		EV_BACK_RIGHT,
		EV_BACK_ESC,
		EV_LOST				// The control's release went missing, or input stopped: nothing is picked.
	};

	struct GestureEventType
	{
		GestureEventKind Kind;
		TargetType Target;
	};

	// No time rule: a press becomes a hold only by movement, wherever it started, however long it is held.
	float const HOLD_MOVE_UNITS = 16.0f;		// Times the HUD scale: |dx| + |dy| from the press point past this is a hold.
	unsigned const RELEASE_GRACE_MS = 250;		// Control seen up with the key queue empty this long, and no release: lost.
	unsigned const STALE_MS = 2000;				// No input poll this long: lost. A backstop; other checks close a wheel first.


	struct GestureType
	{
		PhaseType Phase = PHASE_CLOSED;
		ControlType Control = CONTROL_NONE;
		int Key = 0;				// The key's code for CONTROL_KEY.
		float PressX = 0.0f;
		float PressY = 0.0f;
		bool Flick = false;
		bool UpSeen = false;		// The control has been seen up (with an empty queue) since UpSinceMs.
		unsigned UpSinceMs = 0;
		unsigned LastTickMs = 0;

		bool Is_Open(void) const {return(Phase != PHASE_CLOSED);}
		bool Is_Down(void) const {return(Phase == PHASE_PRESSED || Phase == PHASE_HOLDING);}

		// The control (left button or key) went down at (px, py) and opened the wheel.
		void Open(ControlType control, int key, float px, float py, unsigned now, bool flick)
		{
			Phase = (control == CONTROL_NONE) ? PHASE_OPEN : PHASE_PRESSED;
			Control = control;
			Key = key;
			PressX = px;
			PressY = py;
			Flick = flick;
			UpSeen = false;
			UpSinceMs = 0;
			LastTickMs = now;
		}

		// Straight to click mode.
		void Open_Clicked(unsigned now)
		{
			Open(CONTROL_NONE, 0, 0.0f, 0.0f, now, false);
		}

		bool Moved(float x, float y, float scale) const
		{
			return(std::fabs(x - PressX) + std::fabs(y - PressY) > HOLD_MOVE_UNITS * scale);
		}

		void Move(float x, float y, float scale)
		{
			if (Phase == PHASE_PRESSED && Moved(x, y, scale)) {
				Phase = PHASE_HOLDING;
			}
		}

		// What the pointer points at for the highlight and the centre text.
		TargetType Pointed(WheelGeomType const & w, float x, float y) const
		{
			if (Phase == PHASE_HOLDING) {
				return(Hit(w, x, y, true, Flick));
			}
			if (Phase == PHASE_OPEN) {
				return(Hit(w, x, y, false, false));
			}
			return(TargetType{TARGET_NONE, -1});
		}

		// The control went up at (x, y). A release past the hold distance while still PRESSED counts as a hold
		// release there: the movement fell between two input polls. Afterwards the wheel is in click mode; the
		// caller closes it when the pick says so. An arch opens on the bar wherever the pointer is, so its key let go
		// before the pointer has reached it is a tap (key_up: it is the key itself that went up).
		GestureEventType Release(WheelGeomType const & w, float x, float y, float scale, bool key_up = true)
		{
			if (!Is_Down()) {
				return(GestureEventType{EV_NONE, TargetType{TARGET_NONE, -1}});
			}
			bool const by_key = key_up && Control == CONTROL_KEY;
			bool const hold = (Phase == PHASE_HOLDING) || Moved(x, y, scale);
			Phase = PHASE_OPEN;
			Control = CONTROL_NONE;
			TargetType const target = Hit(w, x, y, true, Flick);
			if (!hold || (by_key && w.Arch && target.Kind == TARGET_OUTSIDE)) {
				return(GestureEventType{EV_TAP, TargetType{TARGET_NONE, -1}});
			}
			return(GestureEventType{EV_HOLD_RELEASE, target});
		}

		// A new left press at (x, y). While a key holds the wheel it stands for the key's release there.
		GestureEventType Left_Press(WheelGeomType const & w, float x, float y, float scale)
		{
			if (Phase == PHASE_OPEN) {
				return(GestureEventType{EV_CLICK, Hit(w, x, y, false, false)});
			}
			if (Is_Down() && Control == CONTROL_KEY) {
				return(Release(w, x, y, scale, false));
			}
			return(GestureEventType{EV_NONE, TargetType{TARGET_NONE, -1}});
		}

		GestureEventType Right_Press(void) const
		{
			return(GestureEventType{Is_Open() ? EV_BACK_RIGHT : EV_NONE, TargetType{TARGET_NONE, -1}});
		}

		GestureEventType Escape(void) const
		{
			return(GestureEventType{Is_Open() ? EV_BACK_ESC : EV_NONE, TargetType{TARGET_NONE, -1}});
		}

		// Once per input poll. control_down: the control's device state; queue_empty: no input event waits; polling:
		// device state may be read (not in demo or frame-checksum runs). Returns EV_LOST when the wheel must close.
		GestureEventType Tick(unsigned now, bool control_down, bool queue_empty, bool polling)
		{
			GestureEventType const none{EV_NONE, TargetType{TARGET_NONE, -1}};
			if (!Is_Open()) {
				return(none);
			}
			if (now - LastTickMs >= STALE_MS) {
				return(GestureEventType{EV_LOST, TargetType{TARGET_NONE, -1}});
			}
			LastTickMs = now;
			if (!polling || !Is_Down() || control_down || !queue_empty) {
				UpSeen = false;
				return(none);
			}
			if (!UpSeen) {
				UpSeen = true;
				UpSinceMs = now;
				return(none);
			}
			if (now - UpSinceMs >= RELEASE_GRACE_MS) {
				return(GestureEventType{EV_LOST, TargetType{TARGET_NONE, -1}});
			}
			return(none);
		}

		// Has the wheel gone without a poll for so long that it must close?
		bool Is_Stale(unsigned now) const
		{
			return(Is_Open() && now - LastTickMs >= STALE_MS);
		}

		void Close(void)
		{
			Phase = PHASE_CLOSED;
			Control = CONTROL_NONE;
			Key = 0;
			UpSeen = false;
		}
	};


	// Mouse releases to hold back from the rest of the game, kept apart from the gesture because a release can come
	// after the wheel has closed. A flag is set when the wheel takes a press, or closes while that button is down;
	// it is cleared by the release it waits for, or by the next press of that button, so that a release lost to a
	// focus change never eats a later click's release.
	struct SwallowType
	{
		bool Left = false;
		bool Right = false;

		void Taken(bool left) {(left ? Left : Right) = true;}
		void Press(bool left) {(left ? Left : Right) = false;}

		// Is this release one to hold back? Clears the flag.
		bool Release(bool left)
		{
			bool & flag = left ? Left : Right;
			bool const was = flag;
			flag = false;
			return(was);
		}
	};

	//---- what a pick does -----------------------------------------------------------------------------------

	enum KindType
	{
		KIND_TAUNT,
		KIND_CHAT,				// Quick replies.
		KIND_GIVE,				// Gifts of credits to an ally.
		KIND_BEACON_PLACE,		// Opened by a press in beacon placement mode; the cell is fixed at the press.
		KIND_BEACON_LABEL		// On a standing (or just placed) beacon; always in click mode.
	};

	enum ChoiceKind
	{
		CHOICE_LINE,			// A taunt, a quick reply or a gift.
		CHOICE_MORE,			// The next page of taunts.
		CHOICE_MESSAGE,			// A beacon message.
		CHOICE_TYPE,			// Type... : the label line for words of one's own.
		CHOICE_REMOVE			// Remove, or Cancel in a PLACE wheel.
	};

	struct ChoiceType
	{
		ChoiceKind Kind;
		bool Enabled;
	};

	enum OutcomeType
	{
		OUT_NONE,
		OUT_TO_OPEN,				// Stay open in click mode.
		OUT_SEND,					// Send the pointed taunt or reply and close.
		OUT_SCOLD,					// Scold sound, nothing sent, stay open.
		OUT_SCOLD_CLOSE,			// Scold sound, nothing sent, close.
		OUT_PAGE,					// Next page, stay open.
		OUT_CHIP,					// Press the chip the event names; what it does, and whether the wheel closes, is the chip's.
		OUT_PLACE_PLAIN_TO_LABEL,	// Place a beacon now; the wheel becomes its LABEL wheel.
		OUT_PLACE_MESSAGE,			// Place with the pointed message, close, placement ends.
		OUT_PLACE_TYPE,				// Place, close, placement ends, open the label line.
		OUT_PLACE_PLAIN,			// Place without a label, close, placement ends.
		OUT_LABEL,					// Label the beacon with the pointed message, close, placement ends.
		OUT_TYPE,					// Close and open the label line, placement ends.
		OUT_REMOVE,					// Remove the beacon, close, placement ends.
		OUT_CLOSE,					// Close, nothing sent, placement as it was.
		OUT_CLOSE_END_PLACEMENT		// Close, nothing sent, placement ends.
	};


	inline bool Is_Arch_Kind(KindType kind)
	{
		return(kind == KIND_TAUNT || kind == KIND_CHAT || kind == KIND_GIVE);
	}


	inline ChoiceType const * Choice_At(TargetType const & target, ChoiceType const * wedges, int count)
	{
		if (target.Kind != TARGET_WEDGE || wedges == nullptr || target.Wedge < 0 || target.Wedge >= count) {
			return(nullptr);
		}
		return(&wedges[target.Wedge]);
	}


	// The tables of the design (design-wheel-3201.md section 5, and the restyle of 2026-12-15). cooling: the taunt wait
	// is running; quick replies have none.
	inline OutcomeType Decide(KindType kind, GestureEventType const & ev, ChoiceType const * wedges, int count, bool cooling)
	{
		ChoiceType const * const choice = Choice_At(ev.Target, wedges, count);
		TargetKind const at = ev.Target.Kind;
		switch (ev.Kind) {
			case EV_NONE:
				return(OUT_NONE);
			case EV_BACK_RIGHT:
			case EV_LOST:
				return(OUT_CLOSE);
			case EV_BACK_ESC:
				return(Is_Arch_Kind(kind) ? OUT_CLOSE : OUT_CLOSE_END_PLACEMENT);
			default:
				break;
		}

		if (Is_Arch_Kind(kind)) {
			if (ev.Kind == EV_TAP) {
				return(OUT_TO_OPEN);
			}
			bool const hold = (ev.Kind == EV_HOLD_RELEASE);
			if (choice != nullptr && choice->Kind == CHOICE_LINE) {
				if (cooling || !choice->Enabled) {
					return(hold ? OUT_SCOLD_CLOSE : OUT_SCOLD);
				}
				return(OUT_SEND);
			}
			if (choice != nullptr && choice->Kind == CHOICE_MORE) {
				return(OUT_PAGE);
			}
			if (at == TARGET_CHIP) {
				return(OUT_CHIP);
			}
			return((hold && at == TARGET_ORIGIN) ? OUT_TO_OPEN : OUT_CLOSE);
		}

		if (kind == KIND_BEACON_PLACE) {
			if (ev.Kind == EV_TAP) {
				return(OUT_PLACE_PLAIN_TO_LABEL);
			}
			if (ev.Kind != EV_HOLD_RELEASE) {
				return(OUT_CLOSE);
			}
			if (choice != nullptr) {
				switch (choice->Kind) {
					case CHOICE_MESSAGE:	return(choice->Enabled ? OUT_PLACE_MESSAGE : OUT_CLOSE);
					case CHOICE_TYPE:		return(OUT_PLACE_TYPE);
					case CHOICE_REMOVE:		return(OUT_CLOSE_END_PLACEMENT);
					default:				return(OUT_CLOSE);
				}
			}
			return(at == TARGET_CENTRE ? OUT_PLACE_PLAIN : OUT_CLOSE);
		}

		// KIND_BEACON_LABEL: click mode only.
		if (ev.Kind != EV_CLICK) {
			return(OUT_CLOSE);
		}
		if (choice != nullptr) {
			switch (choice->Kind) {
				case CHOICE_MESSAGE:	return(choice->Enabled ? OUT_LABEL : OUT_SCOLD);
				case CHOICE_TYPE:		return(OUT_TYPE);
				case CHOICE_REMOVE:		return(OUT_REMOVE);
				default:				return(OUT_CLOSE);
			}
		}
		return(OUT_CLOSE_END_PLACEMENT);
	}
}
