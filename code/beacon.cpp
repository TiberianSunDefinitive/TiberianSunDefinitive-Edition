/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "beacon.h"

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
#include "dsurface.h"
#include "event.h"
#include "font.h"
#include "globals.h"
#include "house.h"
#include "language/language.h"
#include "mouse.h"
#include "msglist.h"
#include "object.h"
#include "observerzoom.h"
#include "revent.h"
#include "rules.h"
#include "scheme.h"
#include "session.h"
#include "spawner.h"
#include "stimer.h"
#include "surface.h"
#include "tactical.h"
#include "vector.h"
#include "video.h"
#include "voc.h"
#include "vox.h"

#include <algorithm>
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
	layout.LineHeight = (font != NULL) ? font->Get_Height() + 1 : 14;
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
	layout.Plate = Rect(layout.Top.X + (BEACON_PENNANT_WIDTH + 6) * layout.Scale, layout.Top.Y - 2, width + 10, lines * layout.LineHeight + 4);
	return(true);
}


/// <summary>
/// Finds the local player's beacon whose marker the mouse is over right now.
/// The marker is the mast with its pennant and ring, and the name plate beside it. The test
/// is made afresh from the mouse position, so it holds whenever a key or a click asks.
/// </summary>
/// <returns>Returns with the beacon's slot, or -1 when the mouse is over none.</returns>
int Own_Beacon_Under_Mouse(void)
{
	if (PlayerPtr == NULL || TacticalMap == NULL || MouseCursor == NULL) {
		return(-1);
	}
	Point2D const mouse = Observer_Zoom_Screen_To_View(Get_Mouse_Point()) - TacticalRect.Top_Left();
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
			return("Click the map or the radar to leave a beacon only you and your allies can see, then type an optional label. Up to three. To remove one, click it and press Delete, or right-click it in beacon mode.");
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
			if (_Placing && beacon.Slot == _HoverSlot) {
				hint = "Right-click: remove beacon";
			} else if (is_selected) {
				hint = "Delete: remove beacon   Enter: label";
			} else if (beacon.Slot == _HoverSlot) {
				hint = "Click to select, Delete: remove beacon";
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

		// Name what may be touched (composite pixels): the ring, the mast and the plate.
		Video_Ui_Scope_Rect(TacticalRect.X + base.X - outer - 4, TacticalRect.Y + top.Y - 8, 2 * outer + 8, mast + outer / 2 + 16);
		Video_Ui_Scope_Rect(TacticalRect.X + plate.X - 4, TacticalRect.Y + plate.Y - 4, plate.Width + 8, plate.Height + 8);

		RGBClass const color = owner->RemapColorRGB;
		int const bright = Shade(color, 256);
		int const dark = DSurface::Build_Hicolor_Pixel(6, 10, 14);

		// The ring: a steady inner diamond and one that spreads from it and fades.
		int const spread = BEACON_RING_INNER * scale + (((BEACON_RING_OUTER - BEACON_RING_INNER) * scale) * phase) / 1024;
		Draw_Ground_Ring(surface, base, spread, Shade(color, 256 - (phase * 176) / 1024));
		Draw_Ground_Ring(surface, base, BEACON_RING_INNER * scale, bright);
		Draw_Ground_Ring(surface, base, BEACON_RING_INNER * scale - 1, bright);

		if (is_selected) {
			int const white = DSurface::Build_Hicolor_Pixel(255, 255, 255);
			Draw_Ground_Ring(surface, base, outer + 2 * scale, white);
			Draw_Ground_Ring(surface, base, outer + 2 * scale + 1, white);
		}

		// The mast, edged dark so it reads over any ground, and the pennant at its head.
		surface.Fill_Rect(TacticalRect, Rect(top.X - scale, top.Y - 1, 2 * scale + 2, mast + 2), dark);
		surface.Fill_Rect(TacticalRect, Rect(top.X - scale + 1, top.Y, 2 * scale, mast), bright);
		int const pennant_height = BEACON_PENNANT_HEIGHT * scale;
		int const pennant_width = BEACON_PENNANT_WIDTH * scale;
		for (int row = 0; row < pennant_height; row++) {
			int const from_middle = std::abs(row * 2 - (pennant_height - 1));
			int const length = (pennant_width * (pennant_height - from_middle)) / pennant_height;
			if (length > 0) {
				surface.Fill_Rect(TacticalRect, Rect(top.X + scale + 1, top.Y + row, length, 1), bright);
			}
		}

		// The plate: the owner's name and, under it, the label.
		surface.Fill_Rect(TacticalRect, plate, dark);
		surface.Fill_Rect(TacticalRect, Rect(plate.X, plate.Y, 2, plate.Height), bright);
		if (is_selected) {
			surface.Draw_Rect(TacticalRect, Rect(plate.X - 1, plate.Y - 1, plate.Width + 2, plate.Height + 2), DSurface::Build_Hicolor_Pixel(255, 255, 255));
		}
		ColorScheme * scheme = ColorSchemes[owner->Scheme];
		Fancy_Text_Print("%s", surface, TacticalRect, Point2D(plate.X + 6, plate.Y + 2), scheme, TBLACK, BEACON_TEXT_STYLE, name);
		if (beacon.Label[0] != '\0') {
			Fancy_Text_Print("%s", surface, TacticalRect, Point2D(plate.X + 6, plate.Y + 2 + line_height), scheme, TBLACK, BEACON_TEXT_STYLE, beacon.Label);
		}
		if (hint != NULL) {
			int const row = (beacon.Label[0] != '\0') ? 2 : 1;
			Fancy_Text_Print("%s", surface, TacticalRect, Point2D(plate.X + 6, plate.Y + 2 + row * line_height), Fetch_Scheme_By_Name("LightGrey"), TBLACK, BEACON_TEXT_STYLE, hint);
		}
	}

	if (_SelectedSlot >= 0 && Find_Beacon(PlayerPtr->HeapID, _SelectedSlot) < 0) {
		_SelectedSlot = -1;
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
