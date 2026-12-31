/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"
#include "accessoptions.h"
#include "beacondelete.h"

#include "beacon.h"
#include "flare.h"
#include "flarelogic.h"
#include "gpulight.h"
#include "teambeacon_art.h"

#include <objidl.h>

#include "_keyboar.h"
#include "_map.h"
#include "_rect.h"
#include "_rules.h"
#include "_tactica.h"
#include "_xmouse.h"
#include "command.h"
#include "conquer.h"
#include "coord.h"
#include "data.h"
#include "dbgprint.h"
#include "dialog.h"
#include "dropmode.h"
#include "dsurface.h"
#include "event.h"
#include "font.h"
#include "globals.h"
#include "goptions.h"
#include "options.h"
#include "house.h"
#include "hud.h"
#include "language/language.h"
#include "mouse.h"
#include "msglist.h"
#include "object.h"
#include "observerzoom.h"
#include "ordermode.h"
#include "revent.h"
#include "rules.h"
#include "scheme.h"
#include "session.h"
#include "shellscreen.h"
#include "spatialaudio.h"
#include "spawner.h"
#include "stimer.h"
#include "surface.h"
#include "tactical.h"
#include "vector.h"
#include "video.h"
#include "voc.h"
#include "vox.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>
#include <vector>


namespace {

/*
 * The three beacon events share one payload, which must fit the event union as it stands: the
 * size of an event is part of the packet format and of a recording.
 */
static_assert(sizeof(std::declval<EventClass>().Data.Beacon) <= sizeof(std::declval<EventClass>().Data.MegaMission));
static_assert(BEACON_TEXT_PIECE == sizeof(std::declval<EventClass>().Data.Beacon.Text));
static_assert(BEACON_LABEL_MAX % BEACON_TEXT_PIECE == 0);

/*
 * Look. Sizes are for a 1080 line view and double at 4K. The ring on the ground spreads and
 * fades once every BEACON_PULSE_MS; the radar blip's ring does the same in step with it.
 */
int const BEACON_MAST_HEIGHT = 44;
int const BEACON_RING_INNER = 10;
int const BEACON_RING_OUTER = 26;
int const BEACON_PENNANT_WIDTH = 14;
int const BEACON_PENNANT_HEIGHT = 12;
int const BEACON_HIT_RADIUS = 14;
unsigned const BEACON_PULSE_MS = 1200;
int const BEACON_RADAR_RING = 5;				// Radar pixels: how far the blip's ring spreads.
int const BEACON_PENDING_FRAMES = 90;			// A slot asked for stays spoken for this long while its event travels.
unsigned const BEACON_SAVE_VERSION = 1;

TextPrintType const BEACON_TEXT_STYLE = TextPrintType(TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW);

/*
 * One standing beacon. The list is shared state: it is changed only by executed events, so it
 * is the same on every machine, in the order the events arrived.
 */
struct BeaconType {
	int House;									// Heap index of the house that owns it.
	int Slot;									// Which of that house's beacons it is.
	Cell Where;									// The cell it marks.
	int PlacedFrame;							// The game frame it was placed on.
	char Label[BEACON_LABEL_MAX + 1];			// The owner's label; empty when none was given.
};

std::vector<BeaconType> _Beacons;

/*
 * This machine's interface state. None of it is shared, saved or read by anything but the
 * input and drawing code below.
 */
bool _Placing = false;							// Is the next map click to place a beacon?
int _SelectedSlot = -1;							// The local player's beacon that is selected, if any.
int _HoverSlot = -1;							// The local player's beacon under the mouse at the last draw (for the hint only).
int _LabelSlot = -1;							// The local player's beacon whose label is being typed.
int _PendingFrame[BEACON_PER_HOUSE] = { -1, -1, -1 };
char _LabelPrompt[40];
std::vector<Point2D> _RadarPixels;				// What the blips covered at the last radar draw.


/// <summary>
/// Finds a standing beacon by its owner and slot.
/// </summary>
/// <returns>Returns with the beacon's place in the list, or -1 when that slot is free.</returns>
int Find_Beacon(int house, int slot)
{
	for (int index = 0; index < (int)_Beacons.size(); index++) {
		if (_Beacons[(size_t)index].House == house && _Beacons[(size_t)index].Slot == slot) {
			return(index);
		}
	}
	return(-1);
}


/// <summary>
/// Is this beacon shown at this machine? The owner sees it, so does every house the owner
/// counts as an ally, and so does an observer. Nobody else ever does.
/// </summary>
bool Is_Visible_Here(BeaconType const & beacon)
{
	if (PlayerPtr == NULL || beacon.House < 0 || beacon.House >= Houses.Count()) {
		return(false);
	}
	HouseClass const * owner = Houses[beacon.House];
	if (owner == NULL) {
		return(false);
	}
	if (owner == PlayerPtr || PlayerPtr->IsObserver) {
		return(true);
	}
	return(owner->Is_Ally(PlayerPtr));
}


/// <summary>
/// May the player at this machine place, label or remove beacons right now?
/// </summary>
bool Local_Player_May_Place(void)
{
	if (PlayerPtr == NULL || !ScenarioActive || !GameActive || Debug_Map) {
		return(false);
	}
	if (PlayerPtr->IsObserver || PlayerPtr->IsDefeated) {
		return(false);
	}
	if (Session.Play) {
		return(false);
	}
	return(true);
}


/// <summary>
/// Plays one of the game's own sounds for a beacon. The sensor array's ping marks a beacon
/// going up; a sound the rules do not have falls back to the one given.
/// </summary>
void Play_Placed_Sound(void)
{
	if (Options.IsDiegeticUiAudio && Spatial.Available()) {
		Shell_Play_Sound(SHELL_SFX_BEACON);
		return;
	}
	VocType voc = VocClass::From_Name("DSAPING1");
	if (voc == VOC_NONE) {
		voc = Rule->GenericBeep;
	}
	Sound_Effect(voc);
}


/// <summary>
/// Adds a line to the message list in a house's colour.
/// </summary>
void Post_Notice(HouseClass const * house, char const * text)
{
	Session.Messages.Add_Message(NULL, 0, text, house->Scheme, BEACON_TEXT_STYLE, int(Rule->MessageDelay * TICKS_PER_MINUTE));
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
}


/// <summary>
/// Queues a beacon event from the local player. It reaches every machine, this one included,
/// through the usual event path.
/// </summary>
void Queue_Beacon_Event(EventClass::EventType type, int slot, Cell const & where, int offset, char const * text, int length)
{
	EventClass event;
	std::memset(&event, 0, sizeof(event));
	event.Type = (unsigned char)type;
	event.ID = PlayerPtr->HeapID;
	event.Frame = Frame;
	event.IsExecuted = false;
	event.Data.Beacon.Slot = (unsigned char)slot;
	event.Data.Beacon.Offset = (unsigned char)offset;
	event.Data.Beacon.Where = where;
	if (text != NULL && length > 0) {
		std::memcpy(event.Data.Beacon.Text, text, (size_t)std::min(length, BEACON_TEXT_PIECE));
	}
	char const * const name = (type == EventClass::BEACON_PLACE) ? "PLACE" : ((type == EventClass::BEACON_REMOVE) ? "REMOVE" : "TEXT");
	DebugString("[BEACON] queued %s slot %d cell %d,%d text \"%.*s\" frame %d\n", name, slot, (int)where.X, (int)where.Y,
		(text != NULL) ? std::min(length, BEACON_TEXT_PIECE) : 0, (text != NULL) ? text : "", (int)Frame);
	OutList.push_back(event);
}


bool Slot_Is_Pending(int slot)
{
	if (slot < 0 || slot >= BEACON_PER_HOUSE) {
		return(false);
	}
	int const asked = _PendingFrame[slot];
	return(asked >= 0 && Frame >= asked && Frame - asked < BEACON_PENDING_FRAMES);
}


bool Slot_May_Accept_Label(int slot)
{
	if (!Local_Player_May_Place() || slot < 0 || slot >= BEACON_PER_HOUSE) {
		return(false);
	}
	return(Find_Beacon(PlayerPtr->HeapID, slot) >= 0 || Slot_Is_Pending(slot));
}


/// <summary>
/// Picks the slot the local player's next beacon takes: the first that neither holds a
/// beacon nor was asked for a moment ago by an event still on its way.
/// </summary>
/// <returns>Returns with the slot, or -1 when the player is at the limit.</returns>
int Free_Local_Slot(void)
{
	for (int slot = 0; slot < BEACON_PER_HOUSE; slot++) {
		if (Find_Beacon(PlayerPtr->HeapID, slot) >= 0 || Slot_Is_Pending(slot)) {
			continue;
		}
		return(slot);
	}
	return(-1);
}


/// <summary>
/// Opens the message entry line for the label of one of the local player's beacons.
/// </summary>
void Begin_Label(int slot)
{
	if (Session.Messages.Is_Edit()) {
		return;
	}
	std::snprintf(_LabelPrompt, sizeof(_LabelPrompt), "Beacon %d label: ", slot + 1);
	Session.Messages.Add_Edit(PlayerPtr->Scheme, BEACON_TEXT_STYLE, _LabelPrompt, 0, -1);
	if (Session.Messages.Is_Edit()) {
		_LabelSlot = slot;
	}
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
}


/// <summary>
/// Sends the typed label for the beacon being labelled. Characters outside plain ASCII are
/// replaced, the ends are trimmed and the text is cut to the most a label holds; it travels
/// as one event for each BEACON_TEXT_PIECE characters. An empty label sends nothing.
/// </summary>
void Send_Label(int slot, char const * typed)
{
	if (typed == NULL || !Slot_May_Accept_Label(slot)) {
		return;
	}
	char label[BEACON_LABEL_MAX + 1];
	int length = 0;
	while (*typed == ' ') {
		typed++;
	}
	for (; *typed != '\0' && length < BEACON_LABEL_MAX; typed++) {
		unsigned char const chr = (unsigned char)*typed;
		label[length++] = (chr >= ' ' && chr < 127) ? (char)chr : '?';
	}
	while (length > 0 && label[length - 1] == ' ') {
		length--;
	}
	label[length] = '\0';
	if (length == 0) {
		return;
	}
	for (int offset = 0; offset < length; offset += BEACON_TEXT_PIECE) {
		Queue_Beacon_Event(EventClass::BEACON_TEXT, slot, Cell(0, 0), offset, label + offset, length - offset);
	}
}


/// <summary>
/// The whole-number size multiplier for the markers: one at 1080 lines, two at 4K.
/// </summary>
int Marker_Scale(void)
{
	return(std::max(1, (TacticalRect.Height + 540) / 1080));
}


/// <summary>
/// Where the pulse stands, from 0 to 1023 across one beat. A checksummed run takes it from the
/// game frame, so what it draws does not depend on the wall clock.
/// </summary>
int Pulse_Phase(void)
{
	if (Spawner_Frame_Checksum()) {
		return((Frame * 64) & 1023);
	}
	return((int)(((GetTickCount() % BEACON_PULSE_MS) * 1024u) / BEACON_PULSE_MS));
}


/// <summary>
/// Scales a colour toward black; level is out of 256.
/// </summary>
int Shade(RGBClass const & color, int level)
{
	return(DSurface::Build_Hicolor_Pixel((color.Get_Red() * level) >> 8, (color.Get_Green() * level) >> 8, (color.Get_Blue() * level) >> 8));
}


/// <summary>
/// Alpha-blends one RGB pixel onto `surface` at composite pixel `(x, y)` inside `TacticalRect`.
/// </summary>
void Blend_Pixel(Surface & surface, int x, int y, int r, int g, int b, int alpha_255)
{
	if (alpha_255 <= 0) {
		return;
	}
	Point2D const pt(x, y);
	if (!TacticalRect.Is_Point_Within(Point2D(x + TacticalRect.X, y + TacticalRect.Y))) {
		return;
	}
	if (alpha_255 >= 252) {
		surface.Put_Pixel(pt, DSurface::Build_Hicolor_Pixel(std::clamp(r, 0, 255), std::clamp(g, 0, 255), std::clamp(b, 0, 255)));
		return;
	}
	int const existing = surface.Get_Pixel(pt);
	RGBClass const dst = DSurface::Deconstruct_Hicolor_Pixel(static_cast<unsigned short>(existing));
	int const inv = 255 - alpha_255;
	int const nr = (r * alpha_255 + static_cast<int>(dst.Get_Red()) * inv + 127) / 255;
	int const ng = (g * alpha_255 + static_cast<int>(dst.Get_Green()) * inv + 127) / 255;
	int const nb = (b * alpha_255 + static_cast<int>(dst.Get_Blue()) * inv + 127) / 255;
	surface.Put_Pixel(pt, DSurface::Build_Hicolor_Pixel(std::clamp(nr, 0, 255), std::clamp(ng, 0, 255), std::clamp(nb, 0, 255)));
}


/// <summary>
/// Additive/screen blend for a soft strobe halo around the transponder crown.
/// </summary>
void Add_Glow_Pixel(Surface & surface, int x, int y, int r, int g, int b, int alpha_255)
{
	if (alpha_255 <= 0) {
		return;
	}
	Point2D const pt(x, y);
	if (!TacticalRect.Is_Point_Within(Point2D(x + TacticalRect.X, y + TacticalRect.Y))) {
		return;
	}
	RGBClass const dst = DSurface::Deconstruct_Hicolor_Pixel(static_cast<unsigned short>(surface.Get_Pixel(pt)));
	int const dr = static_cast<int>(dst.Get_Red());
	int const dg = static_cast<int>(dst.Get_Green());
	int const db = static_cast<int>(dst.Get_Blue());
	int const ar = (r * alpha_255) / 255;
	int const ag = (g * alpha_255) / 255;
	int const ab = (b * alpha_255) / 255;
	int const nr = dr + ((255 - dr) * ar) / 255;
	int const ng = dg + ((255 - dg) * ag) / 255;
	int const nb = db + ((255 - db) * ab) / 255;
	surface.Put_Pixel(pt, DSurface::Build_Hicolor_Pixel(std::clamp(nr, 0, 255), std::clamp(ng, 0, 255), std::clamp(nb, 0, 255)));
}


/// <summary>
/// Alpha-blends a translucent FieldHUD slate rectangle onto `surface`.
/// </summary>
void Blend_Fill_Rect(Surface & surface, Rect const & rect, int r, int g, int b, int alpha_255)
{
	int const x0 = std::max(0, rect.X);
	int const y0 = std::max(0, rect.Y);
	int const x1 = std::min(TacticalRect.Width, rect.X + rect.Width);
	int const y1 = std::min(TacticalRect.Height, rect.Y + rect.Height);
	for (int y = y0; y < y1; y++) {
		for (int x = x0; x < x1; x++) {
			Blend_Pixel(surface, x, y, r, g, b, alpha_255);
		}
	}
}


/// <summary>
/// Draws the pre-rendered folding-tripod tactical transponder sprite tinted to `house_color`,
/// using crisp opaque compositing (CompositeSurface is 1-bit color-keyed over the GPU world, so
/// soft alpha halos are emitted in the GPU additive light pass via Beacon_Add_Lights).
/// </summary>
void Draw_Transponder_Hardware(
	Surface & surface,
	Point2D const & base,
	int scale,
	RGBClass const & house_color,
	float crown_pulse,
	bool urgent)
{
	TeamBeaconArt::Sprite const & sp = TeamBeaconArt::For_Scale(scale);
	int const ox = base.X - sp.AnchorX;
	int const oy = base.Y - sp.AnchorY;

	int const hr = urgent ? 255 : static_cast<int>(house_color.Get_Red());
	int const hg = urgent ? std::min(88, static_cast<int>(house_color.Get_Green())) : static_cast<int>(house_color.Get_Green());
	int const hb = urgent ? std::min(72, static_cast<int>(house_color.Get_Blue())) : static_cast<int>(house_color.Get_Blue());

	for (int sy = 0; sy < sp.Height; sy++) {
		int const dy = oy + sy;
		if (dy < 0 || dy >= TacticalRect.Height) continue;
		for (int sx = 0; sx < sp.Width; sx++) {
			int const dx = ox + sx;
			if (dx < 0 || dx >= TacticalRect.Width) continue;
			uint8_t const * p = sp.Pixels + ((sy * sp.Width + sx) * 5);
			int const a = static_cast<int>(p[3]);
			// Crisp alpha cutout avoids dark fringe rings against the GPU world's color-keyed composite surface.
			if (a < 105) continue;
			int r = static_cast<int>(p[0]);
			int g = static_cast<int>(p[1]);
			int b = static_cast<int>(p[2]);
			int const acc = static_cast<int>(p[4]);
			if (acc > 0) {
				float const lum = (0.299f * r + 0.587f * g + 0.114f * b) / 255.0f;
				float const k = 0.55f + 0.90f * lum * (0.65f + 0.55f * crown_pulse);
				int const tr = std::clamp(static_cast<int>(hr * k + 120.0f * crown_pulse * lum), 0, 255);
				int const tg = std::clamp(static_cast<int>(hg * k + 120.0f * crown_pulse * lum), 0, 255);
				int const tb = std::clamp(static_cast<int>(hb * k + 120.0f * crown_pulse * lum), 0, 255);
				r = (r * (255 - acc) + tr * acc) / 255;
				g = (g * (255 - acc) + tg * acc) / 255;
				b = (b * (255 - acc) + tb * acc) / 255;
			} else {
				// Lift steel silhouette gently so it reads cleanly over dark night terrain.
				r = std::min(255, r + 24);
				g = std::min(255, g + 26);
				b = std::min(255, b + 30);
			}
			// Never write exact 0,0,0 key color on an opaque hardware pixel.
			if (r == 0 && g == 0 && b == 0) {
				r = 12; g = 14; b = 18;
			}
			surface.Put_Pixel(Point2D(dx, dy), DSurface::Build_Hicolor_Pixel(r, g, b));
		}
	}
}


/// <summary>
/// Strokes the flat diamond a ring makes on the ground, twice as wide as it is tall.
/// </summary>
void Draw_Ground_Ring(Surface & surface, Point2D const & centre, int half_width, int color)
{
	int const half_height = half_width / 2;
	Point2D const left(centre.X - half_width, centre.Y);
	Point2D const right(centre.X + half_width, centre.Y);
	Point2D const top(centre.X, centre.Y - half_height);
	Point2D const bottom(centre.X, centre.Y + half_height);
	surface.Draw_Line(TacticalRect, left, top, color);
	surface.Draw_Line(TacticalRect, top, right, color);
	surface.Draw_Line(TacticalRect, right, bottom, color);
	surface.Draw_Line(TacticalRect, bottom, left, color);
}


/*
 * Where a beacon's marker sits on the tactical view, in pixels from the view's top left.
 */
struct MarkerLayoutType {
	int Scale;
	Point2D Base;								// The foot of the mast, on the ground.
	Point2D Top;								// The head of the mast.
	Rect Plate;									// The name plate beside the head.
	int LineHeight;
	int Glyph;									// The wheel message the label reads as (beaconmsg.h), or -1.
	int GlyphCell;								// The width the glyph takes at the plate's left; 0 without one.
};


/// <summary>
/// Works out where a beacon's marker is drawn.
/// The drawing and the mouse test both use this routine, so a click lands on what is shown.
/// </summary>
/// <param name="hint">A further line of text the plate carries under the name and label, or
/// NULL for none.</param>
/// <returns>bool; Is the marker on, or close to, the view?</returns>
bool Marker_Layout(BeaconType const & beacon, char const * hint, MarkerLayoutType & layout)
{
	if (TacticalMap == NULL || beacon.House < 0 || beacon.House >= Houses.Count() || Houses[beacon.House] == NULL) {
		return(false);
	}
	Coord where = beacon.Where.As_Coord();
	where.Z = Map.Get_Height_GL(where);
	if (!TacticalMap->Coord_To_Pixel(where, layout.Base)) {
		return(false);
	}
	layout.Scale = Marker_Scale();
	layout.Top = Point2D(layout.Base.X, layout.Base.Y - BEACON_MAST_HEIGHT * layout.Scale);

	FontClass const * font = Font_From_TPF(BEACON_TEXT_STYLE);
	layout.LineHeight = ((font != NULL) ? font->Get_Height() + 1 : 14) * layout.Scale;
	int width = 0;
	int lines = 1;
	if (font != NULL) {
		width = font->String_Pixel_Width((char const *)Houses[beacon.House]->IniName);
	}
	if (beacon.Label[0] != '\0') {
		lines++;
		if (font != NULL) {
			width = std::max(width, font->String_Pixel_Width(beacon.Label));
		}
	}
	if (hint != NULL) {
		lines++;
		if (font != NULL) {
			width = std::max(width, font->String_Pixel_Width(hint));
		}
	}

	width *= layout.Scale;

	// A label that reads as a wheel message carries its glyph at the plate's left, as tall as the name and label.
	layout.Glyph = BeaconMessage::Index_Of(beacon.Label);
	layout.GlyphCell = (layout.Glyph >= 0) ? 2 * layout.LineHeight + 4 : 0;
	layout.Plate = Rect(layout.Top.X + (BEACON_PENNANT_WIDTH + 6) * layout.Scale, layout.Top.Y - 2, width + 10 * layout.Scale + layout.GlyphCell, lines * layout.LineHeight + 4 * layout.Scale);
	return(true);
}


/// <summary>
/// Prints a plate's line at the marker's size. The marker font is a bitmap, so a larger line is printed aside and
/// copied up by the whole-number scale.
/// </summary>
void Print_Plate_Text(Surface & surface, char const * text, Point2D const & at, ColorScheme * scheme, int scale)
{
	FontClass const * font = Font_From_TPF(BEACON_TEXT_STYLE);
	if (scale <= 1 || font == NULL) {
		Fancy_Text_Print("%s", surface, TacticalRect, at, scheme, TBLACK, BEACON_TEXT_STYLE, text);
		return;
	}
	int const width = font->String_Pixel_Width(text) + 4;
	int const height = font->Get_Height() + 4;
	static DSurface * line = NULL;
	if (line == NULL || line->Get_Width() < width || line->Get_Height() < height) {
		int const wide = std::max(width, (line != NULL) ? line->Get_Width() : 0);
		int const tall = std::max(height, (line != NULL) ? line->Get_Height() : 0);
		delete line;
		line = new DSurface(wide, tall);
	}
	int const key = DSurface::Build_Hicolor_Pixel(255, 0, 255);
	line->Fill(key);
	Fancy_Text_Print("%s", *line, line->Get_Rect(), Point2D(1, 1), scheme, TBLACK, BEACON_TEXT_STYLE, text);
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			int const pixel = line->Get_Pixel(Point2D(x, y));
			if (pixel != key) {
				surface.Fill_Rect(TacticalRect, Rect(at.X + (x - 1) * scale, at.Y + (y - 1) * scale, scale, scale), pixel);
			}
		}
	}
}


/// <summary>
/// Draws a wheel message's glyph (beaconmsg.h) as lines, centred on a point of the tactical view.
/// </summary>
/// <param name="size">The glyph's box in pixels; its strokes are thick enough to read at 4K.</param>
void Draw_Glyph(Surface & surface, int glyph, Point2D const & centre, int size, int thickness, int color)
{
	BeaconMessage::GlyphType const shape = BeaconMessage::Glyph(glyph);
	float const unit = size / 20.0f;
	auto line = [&](float x1, float y1, float x2, float y2) {
		for (int t = 0; t < thickness; t++) {
			int const ox = t - thickness / 2;
			Point2D const a(centre.X + (int)floorf(x1 * unit + 0.5f), centre.Y + (int)floorf(y1 * unit + 0.5f));
			Point2D const b(centre.X + (int)floorf(x2 * unit + 0.5f), centre.Y + (int)floorf(y2 * unit + 0.5f));
			surface.Draw_Line(TacticalRect, Point2D(a.X + ox, a.Y), Point2D(b.X + ox, b.Y), color);
			surface.Draw_Line(TacticalRect, Point2D(a.X, a.Y + ox), Point2D(b.X, b.Y + ox), color);
		}
	};
	for (int index = 0; index < shape.Count; index++) {
		BeaconMessage::StrokeType const & stroke = shape.Strokes[index];
		if (stroke.Kind == 'C') {
			int const steps = 16;
			for (int step = 0; step < steps; step++) {
				float const a0 = step * 6.2831853f / steps;
				float const a1 = (step + 1) * 6.2831853f / steps;
				line(stroke.A + stroke.C * cosf(a0), stroke.B + stroke.C * sinf(a0), stroke.A + stroke.C * cosf(a1), stroke.B + stroke.C * sinf(a1));
			}
		} else {
			line(stroke.A, stroke.B, stroke.C, stroke.D);
		}
	}
}


/// <summary>
/// Finds the local player's beacon whose marker covers a point of the tactical view.
/// The marker is the mast with its pennant and ring, and the name plate beside it.
/// </summary>
/// <param name="mouse">The point, in pixels from the view's top left.</param>
/// <returns>Returns with the beacon's slot, or -1 when the point is over none.</returns>
int Own_Beacon_At(Point2D const & mouse)
{
	if (PlayerPtr == NULL || TacticalMap == NULL) {
		return(-1);
	}
	if (mouse.X < 0 || mouse.Y < 0 || mouse.X >= TacticalRect.Width || mouse.Y >= TacticalRect.Height) {
		return(-1);
	}
	for (int index = (int)_Beacons.size() - 1; index >= 0; index--) {
		BeaconType const & beacon = _Beacons[(size_t)index];
		MarkerLayoutType layout;
		if (beacon.House != PlayerPtr->HeapID || !Marker_Layout(beacon, "", layout)) {
			continue;
		}
		int const reach = BEACON_HIT_RADIUS * layout.Scale;
		int const outer = BEACON_RING_OUTER * layout.Scale;
		bool const on_mast = (mouse.X >= layout.Base.X - reach && mouse.X <= layout.Base.X + reach + BEACON_PENNANT_WIDTH * layout.Scale
			&& mouse.Y >= layout.Top.Y - reach / 2 && mouse.Y <= layout.Base.Y);
		bool const on_ring = (mouse.X >= layout.Base.X - outer && mouse.X <= layout.Base.X + outer
			&& mouse.Y >= layout.Base.Y - outer / 2 && mouse.Y <= layout.Base.Y + outer / 2);
		Rect const plate(layout.Plate.X - 2, layout.Plate.Y - 2, layout.Plate.Width + 4, layout.Plate.Height + 4);
		if (on_mast || on_ring || plate.Is_Point_Within(mouse)) {
			return(beacon.Slot);
		}
	}
	return(-1);
}


/// <summary>
/// Finds the local player's beacon whose marker the mouse is over right now. The test is made
/// afresh from the mouse position, so it holds whenever a key or a click asks.
/// </summary>
/// <returns>Returns with the beacon's slot, or -1 when the mouse is over none.</returns>
int Own_Beacon_Under_Mouse(void)
{
	if (MouseCursor == NULL) {
		return(-1);
	}
	return(Own_Beacon_At(Observer_Zoom_Screen_To_View(Get_Mouse_Point()) - TacticalRect.Top_Left()));
}


/// <summary>
/// Closes the label entry line if one is open for a beacon.
/// </summary>
/// <param name="commit">Should whatever has been typed so far be sent as the label?</param>
void Close_Label(bool commit)
{
	if (_LabelSlot < 0) {
		return;
	}
	if (Session.Messages.Is_Edit()) {
		if (commit) {
			Send_Label(_LabelSlot, Session.Messages.Get_Edit_Buf());
		}
		Session.Messages.Remove_Edit();
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
	}
	_LabelSlot = -1;
}


/// <summary>
/// Asks for one of the local player's beacons to be removed. The request travels as an event,
/// so the beacon goes on every machine on the same frame.
/// </summary>
void Request_Remove(int slot)
{
	Queue_Beacon_Event(EventClass::BEACON_REMOVE, slot, Cell(0, 0), 0, NULL, 0);
}


/*
 * The "PlaceBeacon" command. The interface bar finds it by its unique name.
 */
class PlaceBeaconCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("PlaceBeacon");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Place beacon");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return("Press on the map or the radar to leave a beacon only you and your allies can see: hold, point at a message and let go, or click and then click a message or Type... for your own words. Up to three. Click one of your beacons to relabel or remove it; Enter and Delete still work.");
		}

		virtual void Execute(void) const {
			Beacon_Toggle_Placement();
		}
};

}	// namespace


/// <summary>
/// Carries out a beacon event.
/// This routine is called by the event system on every machine, on the frame the event is due.
/// A placement fills the slot the event names unless that slot is taken or the cell lies off
/// the map; a removal empties the slot; a text event sets or continues the slot's label. The
/// notices and sounds that follow depend on who is watching, but the list itself ends up the
/// same everywhere.
/// </summary>
/// <param name="event">The event to carry out. Its house has already been checked.</param>
void Beacon_Execute_Event(EventClass const & event)
{
	int const house_id = event.ID;
	if (house_id < 0 || house_id >= Houses.Count() || Houses[house_id] == NULL) {
		return;
	}
	HouseClass const * house = Houses[house_id];
	int const slot = event.Data.Beacon.Slot;
	if (slot >= BEACON_PER_HOUSE) {
		return;
	}
	bool const is_local = (house == PlayerPtr);
	int const index = Find_Beacon(house_id, slot);
	DebugString("[BEACON] executed %s house %d slot %d frame %d\n", (event.Type == EventClass::BEACON_PLACE) ? "PLACE" : ((event.Type == EventClass::BEACON_REMOVE) ? "REMOVE" : "TEXT"),
		house_id, slot, (int)Frame);

	switch (event.Type) {
		case EventClass::BEACON_PLACE: {
			if (is_local) {
				_PendingFrame[slot] = -1;
			}
			Cell const where(event.Data.Beacon.Where.X, event.Data.Beacon.Where.Y);
			if (index >= 0 || !Map.In_Local_Radar(where)) {
				break;
			}
			BeaconType beacon;
			std::memset(&beacon, 0, sizeof(beacon));
			beacon.House = house_id;
			beacon.Slot = slot;
			beacon.Where = where;
			beacon.PlacedFrame = Frame;
			_Beacons.push_back(beacon);

			if (Is_Visible_Here(beacon)) {
				Play_Placed_Sound();
				Submit_Radar_Event(RADAREVENT_NONCOMBAT, where);
				if (!is_local) {
					char text[HOUSE_NAME_MAX + 48];
					std::snprintf(text, sizeof(text), "%s placed a beacon", (char const *)house->IniName);
					Post_Notice(house, text);
					Speak(VOX_BEACON_PLACED);
				}
				Map.Flag_To_Redraw(GS_REDRAW_ALL);
			}
			break;
		}

		case EventClass::BEACON_REMOVE: {
			if (index < 0) {
				break;
			}
			bool const visible = Is_Visible_Here(_Beacons[(size_t)index]);
			_Beacons.erase(_Beacons.begin() + index);
			if (is_local) {
				if (_SelectedSlot == slot) {
					_SelectedSlot = -1;
				}
				if (_LabelSlot == slot) {
					Session.Messages.Remove_Edit();
					_LabelSlot = -1;
				}
				Sound_Effect(Rule->GenericClick);
			} else if (visible) {
				char text[HOUSE_NAME_MAX + 48];
				std::snprintf(text, sizeof(text), "%s removed a beacon", (char const *)house->IniName);
				Post_Notice(house, text);
				Speak(VOX_BEACON_REMOVED);
			}
			if (visible) {
				Map.Flag_To_Redraw(GS_REDRAW_ALL);
			}
			break;
		}

		case EventClass::BEACON_TEXT: {
			if (index < 0) {
				break;
			}
			BeaconType & beacon = _Beacons[(size_t)index];
			int const offset = event.Data.Beacon.Offset;
			int const have = (int)std::strlen(beacon.Label);
			if (offset % BEACON_TEXT_PIECE != 0 || offset >= BEACON_LABEL_MAX || (offset != 0 && offset != have)) {
				break;
			}
			int length = 0;
			while (length < BEACON_TEXT_PIECE && event.Data.Beacon.Text[length] != '\0') {
				unsigned char const chr = (unsigned char)event.Data.Beacon.Text[length];
				beacon.Label[offset + length] = (chr >= ' ' && chr < 127) ? (char)chr : '?';
				length++;
			}
			beacon.Label[offset + length] = '\0';

			// The last piece of a label is the one that is not full, or that fills the label.
			bool const complete = (length < BEACON_TEXT_PIECE || offset + length >= BEACON_LABEL_MAX);
			if (Is_Visible_Here(beacon)) {
				if (!is_local && complete && beacon.Label[0] != '\0') {
					char text[HOUSE_NAME_MAX + BEACON_LABEL_MAX + 48];
					std::snprintf(text, sizeof(text), "%s beacon: %s", (char const *)house->IniName, beacon.Label);
					Post_Notice(house, text);
					if (Frame - beacon.PlacedFrame > 5 * TICKS_PER_SECOND) {
						Speak(VOX_BEACON_UPDATED);
					}
				}
				Map.Flag_To_Redraw(GS_REDRAW_ALL);
			}
			break;
		}

		default:
			break;
	}
}


/// <summary>
/// Forgets every beacon and resets this machine's beacon interface.
/// </summary>
void Beacon_Clear(void)
{
	Close_Label(false);
	Hud_Wheel_Close();
	_Beacons.clear();
	_Placing = false;
	_SelectedSlot = -1;
	_HoverSlot = -1;
	for (int slot = 0; slot < BEACON_PER_HOUSE; slot++) {
		_PendingFrame[slot] = -1;
	}
	_RadarPixels.clear();
}


void Beacon_Unselect(void)
{
	Close_Label(false);
	if (_SelectedSlot >= 0) {
		_SelectedSlot = -1;
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
	}
}


bool Beacon_Delete_Selected(void)
{
	bool const may_place = Local_Player_May_Place();
	bool const alive = (may_place && _SelectedSlot >= 0 && PlayerPtr != NULL && Find_Beacon(PlayerPtr->HeapID, _SelectedSlot) >= 0);
	BeaconDelete::DeleteDecision const decision = BeaconDelete::Resolve_Delete_Command(
		may_place,
		_SelectedSlot,
		alive,
		_LabelSlot >= 0,
		_LabelSlot,
		false,
		false);
	if (decision.CancelLabel) {
		Close_Label(false);
	}
	if (decision.ClearStaleSelection) {
		_SelectedSlot = -1;
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
	}
	if (decision.RemoveBeaconSlot >= 0) {
		_SelectedSlot = -1;
		Request_Remove(decision.RemoveBeaconSlot);
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
		return(true);
	}
	return(false);
}


/// <summary>
/// Writes the standing beacons to a saved game.
/// </summary>
/// <param name="stream">The beacons' own stream in the save.</param>
/// <returns>bool; Were the beacons written?</returns>
bool Beacon_Save(IStream * stream)
{
	if (stream == NULL) {
		return(false);
	}
	unsigned const version = BEACON_SAVE_VERSION;
	int const count = (int)_Beacons.size();
	if (FAILED(stream->Write(&version, sizeof(version), NULL)) || FAILED(stream->Write(&count, sizeof(count), NULL))) {
		return(false);
	}
	for (int index = 0; index < count; index++) {
		BeaconType const & beacon = _Beacons[(size_t)index];
		int const fields[5] = { beacon.House, beacon.Slot, beacon.Where.X, beacon.Where.Y, beacon.PlacedFrame };
		if (FAILED(stream->Write(fields, sizeof(fields), NULL)) || FAILED(stream->Write(beacon.Label, sizeof(beacon.Label), NULL))) {
			return(false);
		}
	}
	return(true);
}


/// <summary>
/// Reads the standing beacons back from a saved game.
/// This routine replaces whatever beacons are standing. A record that names a house or a slot
/// that cannot be, or a slot already read, is dropped.
/// </summary>
/// <param name="stream">The beacons' own stream in the save.</param>
/// <returns>bool; Was the stream read to its end?</returns>
bool Beacon_Load(IStream * stream)
{
	Close_Label(false);
	Hud_Wheel_Close();
	_SelectedSlot = -1;
	_HoverSlot = -1;
	_Placing = false;
	_Beacons.clear();
	if (stream == NULL) {
		return(false);
	}
	unsigned version = 0;
	int count = 0;
	ULONG got = 0;
	if (FAILED(stream->Read(&version, sizeof(version), &got)) || got != sizeof(version) || version != BEACON_SAVE_VERSION) {
		return(false);
	}
	if (FAILED(stream->Read(&count, sizeof(count), &got)) || got != sizeof(count) || count < 0 || count > 4096) {
		return(false);
	}
	for (int index = 0; index < count; index++) {
		int fields[5];
		BeaconType beacon;
		std::memset(&beacon, 0, sizeof(beacon));
		if (FAILED(stream->Read(fields, sizeof(fields), &got)) || got != sizeof(fields)) {
			return(false);
		}
		if (FAILED(stream->Read(beacon.Label, sizeof(beacon.Label), &got)) || got != sizeof(beacon.Label)) {
			return(false);
		}
		beacon.Label[BEACON_LABEL_MAX] = '\0';
		beacon.House = fields[0];
		beacon.Slot = fields[1];
		beacon.Where = Cell(fields[2], fields[3]);
		beacon.PlacedFrame = fields[4];
		if (beacon.House < 0 || beacon.House >= Houses.Count() || beacon.Slot < 0 || beacon.Slot >= BEACON_PER_HOUSE) {
			continue;
		}
		if (Find_Beacon(beacon.House, beacon.Slot) >= 0) {
			continue;
		}
		_Beacons.push_back(beacon);
	}
	return(true);
}


/// <summary>
/// Makes the "PlaceBeacon" command for the command list.
/// </summary>
CommandClass const * Beacon_Create_Command(void)
{
	return(new PlaceBeaconCommandClass);
}


/// <summary>
/// Enters beacon placement mode, or leaves it when it is already on.
/// This routine is what the "PlaceBeacon" command runs. Entering the mode turns the repair,
/// sell, power and waypoint modes off; it is refused while a building is waiting to be placed
/// or a message is being typed. With every beacon already standing the mode still opens, so
/// that one can be clicked or right-clicked away, and the message list says so.
/// </summary>
void Beacon_Toggle_Placement(void)
{
	Hud_Wheel_Close();
	if (_Placing) {
		_Placing = false;
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
		return;
	}
	if (!Local_Player_May_Place() || Session.Messages.Is_Edit() || Map.PendingObject != NULL) {
		return;
	}
	if (Free_Local_Slot() < 0) {
		char text[96];
		std::snprintf(text, sizeof(text), "Beacon limit reached (%d). Right-click one of yours to remove it.", BEACON_PER_HOUSE);
		Post_Notice(PlayerPtr, text);
	}
	Map.Repair_Mode_Control(0);
	Map.Sell_Mode_Control(0);
	Map.Power_Mode_Control(0);
	Map.Waypoint_Mode_Control(0);
	Map.IsTargettingMode = SUPER_NONE;
	_Placing = true;
	_SelectedSlot = -1;
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
}


/// <summary>
/// Is the next map click going to place a beacon?
/// </summary>
bool Beacon_Is_Placing(void)
{
	return(_Placing);
}


/// <summary>
/// Offers a key to the beacon interface.
/// This routine is called ahead of the message system and the hotkeys. While a label is being
/// typed it feeds every key to the message entry line and acts on Enter and Escape; Delete
/// there removes the beacon being labelled. Otherwise
/// it takes Escape to leave placement mode or drop the selection, Delete to remove the local
/// player's selected or pointed-at beacon, and Enter to label the selected one.
/// </summary>
/// <param name="input">The key. It is cleared when the message entry line consumed it.</param>
/// <returns>bool; Was the key used here?</returns>
bool Beacon_Keyboard(KeyNumType & input)
{
	if (input == KN_NONE) {
		return(false);
	}
	if (PlayerPtr == NULL) {
		Close_Label(false);
		return(false);
	}
	int const code = int(input);
	if ((code & ~KN_RLSE_BIT) == KN_LMOUSE || (code & ~KN_RLSE_BIT) == KN_RMOUSE) {
		return(false);
	}

	/*
	 * A label is being typed: the entry line takes the key. Enter on an empty line and Escape
	 * both close it without a label. If the player can no longer place or the beacon is gone,
	 * drop the draft without sending.
	 */
	if (_LabelSlot >= 0) {
		int const slot = _LabelSlot;
		if (!Session.Messages.Is_Edit() || !Slot_May_Accept_Label(slot)) {
			Close_Label(false);
		} else {
			bool const is_return = ((code & 0xFF) == (KN_RETURN & 0xFF)) && !(code & KN_RLSE_BIT);

			// Delete while the label is still open takes the beacon away, label and all.
			if (!(code & KN_RLSE_BIT) && (code & ~(WWKEY_SHIFT_BIT | WWKEY_ALT_BIT | WWKEY_CTRL_BIT | WWKEY_VK_BIT)) == KN_DELETE) {
				Close_Label(false);
				Request_Remove(slot);
				return(true);
			}
			if (is_return && Session.Messages.Get_Edit_Buf()[0] == '\0') {
				Close_Label(false);
				return(true);
			}
			int const result = Session.Messages.Input(input);
			if (result == 3) {
				Send_Label(slot, Session.Messages.Get_Edit_Buf());
			} else if (result == 4) {
				// The line is full: a label has no second line to spill into.
				Session.Messages.Clear_Overflow_Buf();
			}
			if (!Session.Messages.Is_Edit()) {
				_LabelSlot = -1;
			}
			if (result != 0) {
				Map.Flag_To_Redraw(GS_REDRAW_ALL);
			}
			return(true);
		}
	}

	if (code & KN_RLSE_BIT) {
		return(false);
	}
	int const plain = code & ~(WWKEY_SHIFT_BIT | WWKEY_ALT_BIT | WWKEY_CTRL_BIT | WWKEY_VK_BIT);

	if (plain == KN_ESC) {
		if (_Placing) {
			_Placing = false;
			Map.Flag_To_Redraw(GS_REDRAW_ALL);
			return(true);
		}
		if (_SelectedSlot >= 0) {
			_SelectedSlot = -1;
			Map.Flag_To_Redraw(GS_REDRAW_ALL);
			return(true);
		}
		return(false);
	}

	if (!Local_Player_May_Place() || Session.Messages.Is_Edit()) {
		return(false);
	}

	if (plain == KN_DELETE) {
		int const slot = (_SelectedSlot >= 0) ? _SelectedSlot : Own_Beacon_Under_Mouse();
		if (slot >= 0 && Find_Beacon(PlayerPtr->HeapID, slot) >= 0) {
			Request_Remove(slot);
			return(true);
		}
		return(false);
	}

	if (plain == KN_RETURN && _SelectedSlot >= 0 && Find_Beacon(PlayerPtr->HeapID, _SelectedSlot) >= 0) {
		Begin_Label(_SelectedSlot);
		return(true);
	}

	return(false);
}


/// <summary>
/// Offers a left click over the map, or the radar, to the beacon interface.
/// A click on one of the local player's own beacon markers selects that beacon and drops any
/// selected units; outside placement mode an object under the mouse takes the click instead.
/// Otherwise, in placement mode the click places a beacon at the cell and opens the label
/// entry. Any other click drops the beacon selection and is left to the game. A label still
/// being typed is cancelled without sending by any click.
/// </summary>
/// <param name="cell">The cell under the mouse.</param>
/// <param name="object">The object under the mouse, if any.</param>
/// <param name="dragging">Is the release the end of a rubber band drag?</param>
/// <param name="on_radar">Did the click land on the radar rather than the battlefield?</param>
/// <returns>bool; Did the click place or select a beacon?</returns>
bool Beacon_Left_Click(Cell const & cell, ObjectClass const * object, bool dragging, bool on_radar)
{
	Close_Label(false);

	/*
	 * With the HUD the beacon wheel places and selects beacons from the press (Beacon_Takes_Press,
	 * Hud_Wheel_Takes_Press). A release that still arrives here in placement mode came from a
	 * press the wheel left alone: over a HUD panel it places nothing; while a chat line is being
	 * typed (the wheel stays shut then, see Beacon_Chat_Is_Open) it places a plain beacon below,
	 * as a click did before the wheel. Close_Label above has closed a beacon label, so an edit
	 * still open here is a chat line.
	 */
	if (Hud_Active() && !(_Placing && Session.Messages.Is_Edit())) {
		if (_Placing) {
			return(true);
		}
		if (_SelectedSlot >= 0) {
			_SelectedSlot = -1;
			Map.Flag_To_Redraw(GS_REDRAW_ALL);
		}
		return(false);
	}

	int hit = -1;
	if (!on_radar && (!dragging || _Placing) && Local_Player_May_Place() && (object == NULL || _Placing)) {
		hit = Own_Beacon_Under_Mouse();
	}
	if (hit >= 0) {
		_Placing = false;
		Unselect_All();
		_SelectedSlot = hit;
		Sound_Effect(Rule->GenericClick);
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
		return(true);
	}

	if (_Placing) {
		_Placing = false;
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
		if (!Local_Player_May_Place()) {
			return(true);
		}
		int const slot = Free_Local_Slot();
		if (slot < 0) {
			Sound_Effect(Rule->ScoldSound);
			char text[96];
			std::snprintf(text, sizeof(text), "Beacon limit reached (%d). Remove one first.", BEACON_PER_HOUSE);
			Post_Notice(PlayerPtr, text);
			return(true);
		}
		if (!Map.In_Local_Radar(cell)) {
			Sound_Effect(Rule->ScoldSound);
			return(true);
		}
		_PendingFrame[slot] = Frame;
		Queue_Beacon_Event(EventClass::BEACON_PLACE, slot, cell, 0, NULL, 0);
		Begin_Label(slot);
		return(true);
	}

	if (_SelectedSlot >= 0) {
		_SelectedSlot = -1;
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
	}
	return(false);
}


/// <summary>
/// Offers a right click to the beacon interface.
/// In placement mode a right click on one of the local player's own beacons removes it and
/// the mode stays on; anywhere else it leaves the mode. Outside the mode it drops the beacon
/// selection and the click is left to the game.
/// </summary>
/// <returns>bool; Was placement mode on? The click is then spent here.</returns>
bool Beacon_Cancel_Placement(void)
{
	Close_Label(false);
	_SelectedSlot = -1;
	if (!_Placing) {
		return(false);
	}
	int const hit = Local_Player_May_Place() ? Own_Beacon_Under_Mouse() : -1;
	if (hit >= 0) {
		Request_Remove(hit);
	} else {
		_Placing = false;
	}
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
	return(true);
}


bool Beacon_Chat_Is_Open(void)
{
	return(Session.Messages.Is_Edit() && _LabelSlot < 0);
}


/// <summary>
/// Does a left press on the battlefield open a beacon wheel? Asked by the window procedure
/// (Hud_Wheel_Takes_Press) before the map sees the press, for a point no HUD panel covers.
/// This follows the order a click has always taken (DisplayClass::Mouse_Left_Release and
/// Beacon_Left_Click): a building being placed, the Orbital Drop landing zone and the other
/// modes keep their clicks; then one of the player's own markers opens its LABEL wheel (outside
/// placement mode only where no object is under the point, which keeps that click); then in
/// placement mode a point on the map opens the PLACE wheel. The cell is fixed here, as the map
/// fixes its own presses, so a view that scrolls before the press is read cannot move it.
/// </summary>
/// <param name="screen">The press, in composite pixels.</param>
/// <param name="wheel">Receives the wheel to open.</param>
/// <returns>bool; Does the press belong to a beacon wheel?</returns>
bool Beacon_Takes_Press(Point2D const & screen, BeaconWheelType & wheel)
{
	if (TacticalMap == NULL || !Local_Player_May_Place() || Map.PendingObjectPtr != NULL || Map.PendingObject != NULL || Drop_LZ_Is_Placing() || Order_Mode() != ORDER_MODE_NONE) {
		return(false);
	}
	if (Map.IsRepairMode || Map.IsSellMode || Map.IsPowerMode || Map.IsWaypointMode || Map.IsTargettingMode != SUPER_NONE) {
		return(false);
	}
	if (Beacon_Chat_Is_Open()) {
		return(false);		// A chat line is being typed; the press is the map's, as before.
	}
	Point2D const view = Observer_Zoom_Screen_To_View(screen) - TacticalRect.Top_Left();
	Cell cell;
	Coord coord;
	ObjectClass * object = NULL;
	bool fog = false;
	bool shadow = false;
	bool const on_map = Map.Resolve_Point(view, cell, coord, object, fog, shadow);
	if (object != NULL && object->Visual_Character() == VISUAL_HIDDEN) {
		object = NULL;
	}
	int const slot = Own_Beacon_At(view);
	if (slot >= 0 && (_Placing || object == NULL)) {
		wheel.Label = true;
		wheel.Slot = slot;
		wheel.Where = Cell(0, 0);
		wheel.HasCell = false;
		return(true);
	}
	if (_Placing && on_map && cell != CELL_NONE) {
		wheel.Label = false;
		wheel.Slot = -1;
		wheel.Where = cell;
		wheel.HasCell = true;
		return(true);
	}
	return(false);
}


/// <summary>
/// Starts a beacon wheel when its press comes through the input queue.
/// A LABEL wheel selects its beacon, as a click on the marker did. A PLACE wheel is refused, as
/// a placing click was, at the beacon limit (scold and notice) or for a cell off the local radar
/// (scold); placement then ends.
/// </summary>
/// <returns>bool; May the wheel open?</returns>
bool Beacon_Wheel_Begin(BeaconWheelType & wheel)
{
	Close_Label(false);
	if (!Local_Player_May_Place()) {
		if (!wheel.Label && _Placing) {
			_Placing = false;		// As a placing click did: a defeated player's mode ends, not every later press.
			Map.Flag_To_Redraw(GS_REDRAW_ALL);
		}
		return(false);
	}
	if (wheel.Label) {
		if (Find_Beacon(PlayerPtr->HeapID, wheel.Slot) < 0 && !Slot_Is_Pending(wheel.Slot)) {
			return(false);
		}
		Unselect_All();
		_SelectedSlot = wheel.Slot;
		Sound_Effect(Rule->GenericClick);
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
		return(true);
	}
	if (!_Placing) {
		return(false);
	}
	if (Free_Local_Slot() < 0) {
		_Placing = false;
		Sound_Effect(Rule->ScoldSound);
		char text[96];
		std::snprintf(text, sizeof(text), "Beacon limit reached (%d). Remove one first.", BEACON_PER_HOUSE);
		Post_Notice(PlayerPtr, text);
		return(false);
	}
	if (!Map.In_Local_Radar(wheel.Where)) {
		_Placing = false;
		Sound_Effect(Rule->ScoldSound);
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
		return(false);
	}
	return(true);
}


bool Beacon_Wheel_Valid(BeaconWheelType const & wheel)
{
	if (!Local_Player_May_Place()) {
		return(false);
	}
	if (wheel.Label) {
		return(Slot_May_Accept_Label(wheel.Slot));
	}
	return(_Placing && Map.PendingObject == NULL);
}


bool Beacon_Wheel_Anchor(BeaconWheelType const & wheel, Point2D & screen)
{
	if (TacticalMap == NULL || PlayerPtr == NULL) {
		return(false);
	}
	Point2D view;
	bool found = false;
	if (wheel.Label) {
		int const index = Find_Beacon(PlayerPtr->HeapID, wheel.Slot);
		MarkerLayoutType layout;
		if (index >= 0 && Marker_Layout(_Beacons[(size_t)index], NULL, layout)) {
			view = layout.Base;
			found = true;
		}
	}
	if (!found && wheel.HasCell) {
		Coord where = wheel.Where.As_Coord();
		where.Z = Map.Get_Height_GL(where);
		found = TacticalMap->Coord_To_Pixel(where, view);
	}
	if (!found) {
		return(false);
	}
	screen = Observer_Zoom_View_To_Screen(view + TacticalRect.Top_Left());
	return(Tactical_Screen_Rect().Is_Point_Within(screen));
}


/// <summary>
/// Places the PLACE wheel's beacon, with a label when one is given, and ends placement mode.
/// The PLACE event is queued first and the label's TEXT event after it in the same frame; one
/// house's events run in the order they were queued on every machine and in a recording, so
/// the label always finds the beacon. The slot is spoken for at once, as a placing click did.
/// </summary>
/// <returns>int; The slot, or -1 when the beacon was refused.</returns>
int Beacon_Wheel_Place(BeaconWheelType const & wheel, char const * words)
{
	if (_Placing) {
		_Placing = false;
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
	}
	if (wheel.Label || !Local_Player_May_Place()) {
		return(-1);
	}
	int const slot = Free_Local_Slot();
	if (slot < 0) {
		Sound_Effect(Rule->ScoldSound);
		char text[96];
		std::snprintf(text, sizeof(text), "Beacon limit reached (%d). Remove one first.", BEACON_PER_HOUSE);
		Post_Notice(PlayerPtr, text);
		return(-1);
	}
	if (!Map.In_Local_Radar(wheel.Where)) {
		Sound_Effect(Rule->ScoldSound);
		return(-1);
	}
	_PendingFrame[slot] = Frame;
	Queue_Beacon_Event(EventClass::BEACON_PLACE, slot, wheel.Where, 0, NULL, 0);
	if (words != NULL && words[0] != '\0') {
		Beacon_Wheel_Set_Label(slot, words);
		int const glyph = BeaconMessage::Index_Of(words);
		if (FlareLogic::Team_Beacon_Is_Urgent(glyph) && wheel.HasCell && Map.In_Local_Radar(wheel.Where) && Map[wheel.Where].IsMapped) {
			Flare::Queue_Local_Drop(FlareLogic::FlareKind::EMERGENCY, wheel.Where);
		}
	}
	return(slot);
}


/// <summary>
/// Sends a wheel message as the label of one of the local player's beacons. A pick is an
/// explicit submit, so it goes through the same check as a typed label sent with Enter.
/// </summary>
void Beacon_Wheel_Set_Label(int slot, char const * words)
{
	if (words == NULL || !Beacon_May_Commit_Draft(true, Local_Player_May_Place(), Slot_May_Accept_Label(slot))) {
		return;
	}
	if (_LabelSlot == slot) {
		Close_Label(false);
	}
	Send_Label(slot, words);
}


void Beacon_Wheel_Type(int slot)
{
	if (!Slot_May_Accept_Label(slot)) {
		return;
	}
	Close_Label(false);
	Begin_Label(slot);
}


void Beacon_Wheel_Remove(int slot)
{
	if (!Slot_May_Accept_Label(slot)) {
		return;
	}
	if (_LabelSlot == slot) {
		Close_Label(false);
	}
	Request_Remove(slot);
}


void Beacon_Wheel_End_Placement(void)
{
	if (_Placing) {
		_Placing = false;
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
	}
}


char const * Beacon_Wheel_Label(int slot)
{
	if (PlayerPtr == NULL) {
		return("");
	}
	int const index = Find_Beacon(PlayerPtr->HeapID, slot);
	return((index >= 0) ? _Beacons[(size_t)index].Label : "");
}


/// <summary>
/// Draws the beacons this player may see onto the tactical view.
/// Each is a mast with a pennant standing on a ring that spreads and fades, in the owner's
/// colour, with the owner's name and the label beside it. The local player's selected beacon
/// gets a white ring and a white edge to its plate. The local player's own beacon, while it
/// is selected or under the mouse, carries a line saying how to remove it. Shrouded ground is
/// drawn over, never revealed.
/// </summary>
/// <param name="surface">The surface the tactical view is being drawn onto. The caller holds
/// an interface scope.</param>
void Beacon_Draw(Surface & surface)
{
	_HoverSlot = -1;

	/*
	 * Another mode taken up while placing ends the placement.
	 */
	if (_Placing && (Map.IsRepairMode || Map.IsSellMode || Map.IsPowerMode || Map.IsWaypointMode || Map.IsTargettingMode != SUPER_NONE || Map.PendingObject != NULL)) {
		_Placing = false;
	}

	if (_Beacons.empty() || PlayerPtr == NULL || TacticalMap == NULL || Debug_Map) {
		if (_Beacons.empty()) {
			_SelectedSlot = -1;
		}
		return;
	}

	int const phase = Pulse_Phase();
	bool const may_remove = Local_Player_May_Place();
	_HoverSlot = may_remove ? Own_Beacon_Under_Mouse() : -1;
	int const ring_slot = Hud_Wheel_Beacon_Slot();

	for (size_t index = 0; index < _Beacons.size(); index++) {
		BeaconType const & beacon = _Beacons[index];
		if (!Is_Visible_Here(beacon)) {
			continue;
		}
		HouseClass const * owner = Houses[beacon.House];

		/*
		 * The player's own beacon says how to remove it while it is selected or pointed at.
		 */
		bool const is_own = (owner == PlayerPtr);
		bool const is_selected = (is_own && beacon.Slot == _SelectedSlot);
		char const * hint = NULL;
		if (is_own && may_remove) {
			bool const wheel = Hud_Active();
			if (_Placing && beacon.Slot == _HoverSlot) {
				hint = wheel ? "Click: label or remove   Right-click: remove" : "Right-click: remove beacon";
			} else if (is_selected) {
				hint = "Delete: remove beacon   Enter: label";
			} else if (beacon.Slot == _HoverSlot) {
				hint = wheel ? "Click: label or remove beacon" : "Click to select, Delete: remove beacon";
			}
		}

		MarkerLayoutType layout;
		if (!Marker_Layout(beacon, hint, layout)) {
			continue;
		}
		int const scale = layout.Scale;
		int const line_height = layout.LineHeight;
		Point2D const base = layout.Base;
		Point2D const top = layout.Top;
		Rect const plate = layout.Plate;
		int const mast = BEACON_MAST_HEIGHT * scale;
		int const outer = BEACON_RING_OUTER * scale;
		char const * name = (char const *)owner->IniName;

		// Name what may be touched (composite pixels): the ring, the transponder hardware and the plate.
		Video_Ui_Scope_Rect(TacticalRect.X + base.X - outer - 12, TacticalRect.Y + top.Y - 18 * scale, 2 * outer + 24, mast + outer / 2 + 30 * scale);
		Video_Ui_Scope_Rect(TacticalRect.X + plate.X - 4, TacticalRect.Y + plate.Y - 4, plate.Width + 8, plate.Height + 8);

		RGBClass const color = owner->RemapColorRGB;
		bool const urgent = FlareLogic::Team_Beacon_Is_Urgent(layout.Glyph);
		bool const reduced = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED);
		float const crown_pulse = FlareLogic::Team_Beacon_Crown_Pulse(phase, urgent, reduced);
		RGBClass const ring_col = urgent ? RGBClass(255, 72, 56) : color;
		int const bright = Shade(ring_col, 256);
		int const slate_border = DSurface::Build_Hicolor_Pixel(64, 78, 92);

		// Concentric tactical ground reticle: steady inner diamond, pulsing outer diamond, and corner ticks.
		int const spread = BEACON_RING_INNER * scale + (((BEACON_RING_OUTER - BEACON_RING_INNER) * scale) * phase) / 1024;
		Draw_Ground_Ring(surface, base, spread, Shade(ring_col, 240 - (phase * 185) / 1024));
		Draw_Ground_Ring(surface, base, BEACON_RING_INNER * scale, bright);
		Draw_Ground_Ring(surface, base, BEACON_RING_INNER * scale - 1, Shade(ring_col, 190));

		// Subtle tactical corner chevron ticks on the outer ground ring.
		int const tick = 3 * scale;
		int const outer_h = outer / 2;
		surface.Draw_Line(TacticalRect, Point2D(base.X - outer - tick, base.Y), Point2D(base.X - outer + tick, base.Y), Shade(ring_col, 180));
		surface.Draw_Line(TacticalRect, Point2D(base.X + outer - tick, base.Y), Point2D(base.X + outer + tick, base.Y), Shade(ring_col, 180));
		surface.Draw_Line(TacticalRect, Point2D(base.X, base.Y - outer_h - tick / 2), Point2D(base.X, base.Y - outer_h + tick / 2), Shade(ring_col, 180));
		surface.Draw_Line(TacticalRect, Point2D(base.X, base.Y + outer_h - tick / 2), Point2D(base.X, base.Y + outer_h + tick / 2), Shade(ring_col, 180));

		if (is_selected) {
			int const white = DSurface::Build_Hicolor_Pixel(255, 255, 255);
			Draw_Ground_Ring(surface, base, outer + 2 * scale, white);
			Draw_Ground_Ring(surface, base, outer + 2 * scale + 1, white);
		}

		// Reworked folding-tripod tactical transponder hardware with house-tinted Fresnel strobe crown.
		Draw_Transponder_Hardware(surface, base, scale, color, crown_pulse, urgent);

		// The plate: sleek translucent FieldHUD slate beside the crown. It would lie across the beacon's own open ring.
		if (is_own && beacon.Slot == ring_slot) {
			continue;
		}
		Blend_Fill_Rect(surface, plate, 10, 14, 20, 212);
		surface.Draw_Rect(TacticalRect, plate, slate_border);
		surface.Fill_Rect(TacticalRect, Rect(plate.X, plate.Y, 2 * scale, plate.Height), bright);
		if (is_selected) {
			surface.Draw_Rect(TacticalRect, Rect(plate.X - 1, plate.Y - 1, plate.Width + 2, plate.Height + 2), DSurface::Build_Hicolor_Pixel(255, 255, 255));
		}
		ColorScheme * scheme = ColorSchemes[owner->Scheme];
		int const text_x = plate.X + 6 * scale + layout.GlyphCell;
		int const text_y = plate.Y + 2 * scale;
		if (layout.Glyph >= 0) {
			int const size = 2 * line_height - 2 * scale;
			Draw_Glyph(surface, layout.Glyph, Point2D(plate.X + 4 * scale + layout.GlyphCell / 2, text_y + line_height), size, scale, bright);
		}
		Print_Plate_Text(surface, name, Point2D(text_x, text_y), scheme, scale);
		if (beacon.Label[0] != '\0') {
			Print_Plate_Text(surface, beacon.Label, Point2D(text_x, text_y + line_height), scheme, scale);
		}
		if (hint != NULL) {
			int const row = (beacon.Label[0] != '\0') ? 2 : 1;
			Print_Plate_Text(surface, hint, Point2D(text_x, text_y + row * line_height), Fetch_Scheme_By_Name("LightGrey"), scale);
		}
	}

	if (_SelectedSlot >= 0 && Find_Beacon(PlayerPtr->HeapID, _SelectedSlot) < 0) {
		_SelectedSlot = -1;
	}
}


/// <summary>
/// Submits clean additive GPU crown flares for visible team map beacons standing on explored
/// ground (never on shrouded/fogged cells, so team beacons never leak shroud).
/// </summary>
void Beacon_Add_Lights(void)
{
	if (_Beacons.empty() || PlayerPtr == NULL || TacticalMap == NULL || Debug_Map || !GpuLight_Is_Available()) {
		return;
	}
	int const phase = Pulse_Phase();
	bool const reduced = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED);
	for (size_t index = 0; index < _Beacons.size(); index++) {
		BeaconType const & beacon = _Beacons[index];
		if (!Is_Visible_Here(beacon)) {
			continue;
		}
		Coord at = beacon.Where.As_Coord();
		at.Z = Map.Get_Height_GL(at);
		if (!Map.In_Local_Radar(beacon.Where) || Map.Is_Shrouded_Apparent(at) || Map.Is_Fogged_Apparent(at)) {
			continue;
		}
		MarkerLayoutType layout;
		if (!Marker_Layout(beacon, NULL, layout)) {
			continue;
		}
		HouseClass const * owner = Houses[beacon.House];
		bool const urgent = FlareLogic::Team_Beacon_Is_Urgent(layout.Glyph);
		float const pulse = FlareLogic::Team_Beacon_Crown_Pulse(phase, urgent, reduced);
		RGBClass const col = urgent ? RGBClass(255, 68, 52) : owner->RemapColorRGB;
		float const r = static_cast<float>(col.Get_Red()) / 255.0f;
		float const g = static_cast<float>(col.Get_Green()) / 255.0f;
		float const b = static_cast<float>(col.Get_Blue()) / 255.0f;

		TeamBeaconArt::Sprite const & sp = TeamBeaconArt::For_Scale(layout.Scale);
		float const cx = static_cast<float>(layout.Base.X - sp.AnchorX + sp.DomeX);
		float const cy = static_cast<float>(layout.Base.Y - sp.AnchorY + sp.DomeY);
		float const depth_row = static_cast<float>(at.X + at.Y) * (12.0f / 256.0f) - static_cast<float>(TacticalMap->TacPixelY) + 96.0f;
		float const str = pulse * (reduced ? 0.55f : 0.90f);

		GpuWorldLight halo;
		halo.Kind = GPU_LIGHT_FLARE;
		halo.Flags = GPU_LIGHT_UNIT_FLARE;
		halo.X = cx;
		halo.Y = cy;
		halo.Z = depth_row;
		halo.Reach = (layout.Scale >= 2) ? 14.0f : 9.0f;
		halo.R = r * str * 0.45f;
		halo.G = g * str * 0.45f;
		halo.B = b * str * 0.45f;
		GpuLight_Add(GPU_LIGHT_WORLD, halo);

		GpuWorldLight core = halo;
		core.Flags = GPU_LIGHT_UNIT_FLARE | (!reduced ? GPU_LIGHT_STREAK : 0);
		core.Reach = (layout.Scale >= 2) ? 6.0f : 4.0f;
		core.R = (0.55f + 0.45f * r) * str;
		core.G = (0.55f + 0.45f * g) * str;
		core.B = (0.55f + 0.45f * b) * str;
		GpuLight_Add(GPU_LIGHT_WORLD, core);
	}
}


/// <summary>
/// Has the radar put back the pixels the blips covered when they were last drawn.
/// This routine is called once a frame ahead of the radar's own drawing. Handing the pixels
/// back also keeps the radar drawing while a beacon stands, which is what lets the blip ping.
/// </summary>
void Beacon_Radar_Process(void)
{
	for (size_t index = 0; index < _RadarPixels.size(); index++) {
		Map.Radar_Pixel(_RadarPixels[index]);
	}
	_RadarPixels.clear();

	if (_Beacons.empty() || !Map.Is_Radar_Tactical()) {
		return;
	}
	for (size_t index = 0; index < _Beacons.size(); index++) {
		if (Is_Visible_Here(_Beacons[index])) {
			Map.Radar_Pixel(Map.Coord_To_Radar_Pixel(_Beacons[index].Where.As_Coord(), false));
		}
	}
}


/// <summary>
/// Draws the radar blips of the beacons this player may see.
/// Each blip is a small cross in the owner's colour with a white heart, and a diamond ring
/// that spreads out from it in step with the marker on the battlefield.
/// </summary>
/// <param name="radar_rect">Where the radar map sits in the sidebar; the pixels drawn are
/// added to the radar's dirty rectangle through it.</param>
void Beacon_Radar_Draw(Rect const & radar_rect)
{
	if (_Beacons.empty() || PlayerPtr == NULL || Map.RadarSurface == NULL || !Map.Is_Radar_Tactical()) {
		return;
	}
	Rect const bounds = Map.RadarSurface->Get_Rect();
	int const phase = Pulse_Phase();
	int const ring = 2 + (BEACON_RADAR_RING * phase) / 1024;

	auto plot = [&](int x, int y, int color) {
		Point2D const point(x, y);
		if (!bounds.Is_Point_Within(point)) {
			return;
		}
		Map.RadarSurface->Put_Pixel(point, color);
		_RadarPixels.push_back(point);
		Map.LastDrawRect = Intersect(Union(Map.LastDrawRect, Rect(x, y, 1, 1) + radar_rect.Top_Left()), radar_rect);
	};

	for (size_t index = 0; index < _Beacons.size(); index++) {
		BeaconType const & beacon = _Beacons[index];
		if (!Is_Visible_Here(beacon)) {
			continue;
		}
		Point2D const centre = Map.Coord_To_Radar_Pixel(beacon.Where.As_Coord(), false);
		if (!bounds.Is_Point_Within(centre)) {
			continue;
		}
		RGBClass const color = Houses[beacon.House]->RemapColorRGB;
		int const bright = Shade(color, 256);
		int const fading = Shade(color, 256 - (phase * 160) / 1024);

		for (int step = 0; step < ring; step++) {
			plot(centre.X - ring + step, centre.Y - step, fading);
			plot(centre.X + step, centre.Y - ring + step, fading);
			plot(centre.X + ring - step, centre.Y + step, fading);
			plot(centre.X - step, centre.Y + ring - step, fading);
		}
		plot(centre.X - 1, centre.Y, bright);
		plot(centre.X + 1, centre.Y, bright);
		plot(centre.X, centre.Y - 1, bright);
		plot(centre.X, centre.Y + 1, bright);
		plot(centre.X, centre.Y, DSurface::Build_Hicolor_Pixel(255, 255, 255));
	}
}
