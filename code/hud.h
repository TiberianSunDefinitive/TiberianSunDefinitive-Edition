/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The v2 in-game HUD: the sidebar (faction header, clocks, credits, power, radar frame,
// mode buttons, build tabs, cameo cards, production queue and pager), the objective time
// limit readout, the HUD's own tooltips and the transmission window for in-game movies.
//
// Nothing here is drawn per game frame. Each piece is rasterised into a cached picture only
// when what it shows changes, and the changed rectangle alone is copied to the sidebar
// surface, whose dirty rectangles the presenter already tracks. The readouts that sit over
// the battlefield are cached pictures too, copied onto the composite once a frame while
// they are showing. The HUD only reads the game; it never alters the simulation.

#pragma once

#include "keyboard.h"
#include "point.h"
#include "rect.h"

namespace LivePlay {struct Hit;}

#include <cctype>
#include <cstddef>
#include <cstring>
#include <string>

inline constexpr std::size_t HUD_CAMEO_MIN_DIM = 16u;
inline constexpr std::size_t HUD_CAMEO_MAX_DIM = 2048u;
inline constexpr std::size_t HUD_CAMEO_BUDGET_BYTES = 96u * 1024u * 1024u;

/// Normalizes a cameo path or filename into an uppercase filename stem without directories or extension.
inline std::string Hud_Normalize_Cameo_Stem(char const * filename)
{
	if (filename == nullptr || filename[0] == '\0') {
		return(std::string());
	}
	char const * slash = std::strrchr(filename, '\\');
	char const * slash2 = std::strrchr(filename, '/');
	char const * base = (slash != nullptr && (slash2 == nullptr || slash > slash2)) ? slash + 1 : ((slash2 != nullptr) ? slash2 + 1 : filename);
	std::string stem(base);
	std::size_t const dot = stem.find_last_of('.');
	if (dot != std::string::npos) {
		std::string ext = stem.substr(dot);
		for (char & c : ext) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
		if (ext == ".SHP" || ext == ".PNG" || ext == ".PCX") {
			stem.resize(dot);
		}
	}
	if (stem.empty() || stem.size() >= 64) {
		return(std::string());
	}
	for (char & c : stem) {
		c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
	}
	return(stem);
}

/// Returns true when decoded bitmap cameo dimensions are valid for native-resolution caching.
inline bool Hud_Cameo_Dimensions_Valid(int width, int height)
{
	return(width >= static_cast<int>(HUD_CAMEO_MIN_DIM)
		&& width <= static_cast<int>(HUD_CAMEO_MAX_DIM)
		&& height >= static_cast<int>(HUD_CAMEO_MIN_DIM)
		&& height <= static_cast<int>(HUD_CAMEO_MAX_DIM));
}

class Cell;
class CommandClass;
struct VQHandle;

/// Finds a registered command by its unique name.
CommandClass const * Find_Command(char const * name);

/// Is the v2 HUD in use? False when the v2 canvas cannot draw, which leaves the old sidebar.
bool Hud_Active(void);

/// The Options button in full display pixels when the command bar is visible.
bool Hud_Options_Bounds(Rect & bounds);

/// The width of the sidebar surface, in pixels, for the current display.
int Hud_Side_Width(void);

/// The height of the strip kept clear above the tactical view (the old tab bar; none with the HUD).
int Hud_Top_Height(void);

/// The cameo rows shown on one page of the build grid; it follows the strip height.
int Hud_Rows(void);

/// The most rows Hud_Rows can ever report, for sizing arrays of grid buttons.
int Hud_Max_Rows(void);

/// Re-lays the build grid out after the sidebar's cameo captions were switched on or off.
void Hud_Cameo_Text_Changed(void);

/// Lays the HUD out for the current display and moves the sidebar's gadgets and the radar to suit.
void Hud_Layout(void);

/// Adds or removes the gadgets that carry the readouts drawn over the battlefield.
void Hud_Activate(bool on);

/// Opens the sidebar tab of the one own factory building the player has selected, in either sidebar.
void Hud_Follow_Factory_Selection(void);

/// Toggles tactical super-weapon recharge timers outside campaign missions.
void Hud_Toggle_Super_Timers(void);

/// Sends a production command (BuildQueue::CommandType) to every queue of the selected factory group (buildqueue.h). False when no group applies.
bool Hud_Mirror_Send(int command, int otype, int oid, int copies, bool all);

/// The factory of a selected group queue that holds the item, or NULL; a hold or cancel looks here when the shown queue has none.
class FactoryClass * Hud_Mirror_Holder(int otype, int oid);

/// Forgets every cached piece, so that the next draw paints the whole HUD again.
void Hud_Invalidate(void);

/// Records which file a cameo shape was read from, so the HUD can look for an HD picture of it in the Cameos folder.
void Hud_Note_Shape_Name(char const * filename, void const * shape);

/// Is a HUD panel that takes clicks under this point of the screen?
bool Hud_Panel_At(Point2D const & point);

/// The map editor's bar over the battlefield (liveplaypanel.cpp) is put together from the command bar's parts: its ground,
/// the wells behind its readouts and its keys. Hud_Bar_Key returns the ink for what is written on the key, and Hud_Look
/// changes whenever the parts look different.
float Hud_Scale(void);
unsigned long long Hud_Look(void);
void Hud_Bar_Ground(class ShellCanvasClass & canvas, float width, float height);
void Hud_Bar_Well(class ShellCanvasClass & canvas, float x, float y, float w, float h);
unsigned Hud_Bar_Key(class ShellCanvasClass & canvas, int cap, float x, float y, float w, float h, bool on, bool enabled, bool hover);

/// Test only (liveplayshot.cpp): where a tool, a tab, a side, a card or a page arrow of the map editor is on the screen.
Rect Hud_Palette_Rect(struct LivePlay::Hit const & hit);

/// True while the editor sidebar still has uncached card thumbnails queued for subsequent frames.
bool Hud_Editor_Art_Pending(void);

/// Handles the mouse over the HUD: hovering, and the clicks the sidebar's gadgets do not take.
void Hud_Input(KeyNumType & input, Point2D const & xy);

// Restore the last fight markers before the radar updates, then draw the current ones.
void Hud_Observer_Radar_Process();
void Hud_Observer_Radar_Draw(Rect const & radar);

/// Brings the HUD up to date and copies what changed to the sidebar surface.
void Hud_Draw(bool complete, bool listchanged);

/// Flashes the objective time limit readout once, for a spoken reminder.
void Hud_Timer_Flash(void);

/// Clears the radar pane, in place of the old radar frame artwork.
void Hud_Radar_Backdrop(void);

/// Takes an in-game movie for the transmission window: it will decode off screen, not into the radar.
bool Hud_Transmission_Attach(VQHandle * handle);

/// Plays any queued in-game movies as a transmission, with the scenario paused, in solo play.
void Hud_Transmission_Run(void);

/// Puts a transmission away at once, giving back the volume it ducked.
void Hud_Transmission_Reset(void);

/// The height of the command bar along the bottom of the battlefield (none without the HUD).
int Hud_Bottom_Height(void);

/// Shows the end-of-game message as a v2 banner. Returns false without the HUD, so that the old caption is used.
bool Hud_Banner(bool won, int text_id);

/// Shows the end of a match to a spectator as a v2 banner naming the winners, in the colour and
/// emblem of house `winner` (a heap ID, or -1 for none). Returns false without the HUD.
bool Hud_Banner_Result(char const * text, int winner);

/// Is a force-move latched on screen? Read where the engine reads the force-move key. Nothing latches it yet.
bool Hud_Force_Move(void);

/// Is a queued move latched on screen? Read where the engine reads the queue-move key. Nothing latches it yet.
bool Hud_Queue_Move(void);

/// One line of the game's message list, as the HUD draws it.
struct HudMessageStruct
{
	char const * Text;
	int Color;			// The colour scheme the engine gave the line.
	int Remaining;		// Ticks until the line times out, or -1 if it does not.
};

/// Draws the message list (objectives, messages, chat, the chat entry line) in the v2 style.
void Hud_Messages(int x, int y, HudMessageStruct const * lines, int count, char const * edit);

/// Draws the label under the pointer in the v2 style. Returns false when the caller should draw its own.
bool Hud_Label(char const * text, int x, int y);

/// Notes a message in the game's log (the recap panel, Backspace) as the message list takes it.
void Hud_Log_Message(char const * text, int color);

/// Does for the Nth superweapon card (from one) what a click on it does; the Superweapon1 to 4 commands call this.
void Hud_Super_Activate(int number);

// Is this point of the screen on a super weapon's card?
bool Hud_Super_Card_At(Point2D const & point);

/// Copies the badge a build card of this type would show (linked: the factory the card follows, or NULL) and returns
/// true when the card is locked. The bench hooks read it; it draws nothing.
bool Hud_Card_Badge(int rtti, int id, class FactoryClass * linked, char * badge, int size);

/// Opens or closes the message log panel; the ChatLog command calls this.
void Hud_Log_Toggle(void);

/// Opens the chat panel (the message log with its entry line) if it is shut.
void Hud_Chat_Open(void);

/// Opens or closes the taunts' arch on the command bar; the TauntMenu command calls this. The press or the key that
/// opened it holds it: moving to a line and letting go sends it, letting go without moving leaves it open for a click.
void Hud_Taunt_Toggle(void);

/// Opens or closes the arch of gifts of credits on the command bar; the GiveCredits command calls this, as above.
void Hud_Give_Toggle(void);

/// The window procedure asks this before the tactical map acts on a mouse press (scroll.cpp): true when the press
/// belongs to an open wheel, which then gets it from the input queue instead.
bool Hud_Wheel_Takes_Press(Point2D const & screen, bool left);

/// The slot of the local player's beacon whose ring is open on it, or -1; beacon.cpp leaves its name plate out then.
int Hud_Wheel_Beacon_Slot(void);

/// Is a wheel (taunts, quick replies or the beacon's ring) open?
bool Hud_Wheel_Is_Open(void);

/// Closes an open wheel without sending anything, and drops a press the gate is waiting for.
void Hud_Wheel_Close(void);

/// The window lost the focus (winstub.cpp Focus_Loss): an open wheel closes, sending nothing, at its next input or
/// draw. In a skirmish the loop neither reads input nor draws while the window is in the background, so the wheel
/// cannot see the loss itself, and the click that brings the window back must not pick in it.
void Hud_Wheel_Focus_Lost(void);

/// The radar's left press in beacon placement mode (radar.cpp, after its own tests have found the cell): opens the
/// beacon wheel for that cell and returns true, so that the press is the wheel's.
bool Hud_Wheel_Radar_Press(Cell const & cell, Point2D const & screen);

/// The capture demo of the wheels ([Benchmark] WheelDemo, viewdiag.cpp): runs one step of a script (taunt,
/// taunt-cool, chat, beacon, beacon-corner, beacon-label; with +n, n support power cards are shown) through the functions the mouse and the bar use.
void Hud_Wheel_Demo(char const * script, int step);

/// Orbital Drop: opens or closes the dropship bay drawer; the DropshipBay command calls this.
void Hud_Drop_Bay_Toggle(void);

/// Test only (HoloShotSet=hudtrial): displays n demo support power cards without owning their buildings.
void Hud_Set_Trial_Demo(int super_count);
/// Test only (HoloShotSet=hudtrial): forces offline radar cause (-1 = live engine state, 1 = NO_RADAR, 2 = LOW_POWER, 3 = JAMMED).
void Hud_Set_Trial_Radar_Cause(int cause);
