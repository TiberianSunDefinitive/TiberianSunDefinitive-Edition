/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "mainloop.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

std::string Read_Text(char const * rel_path)
{
	std::string full = std::string(SOURCE_ROOT) + "/" + rel_path;
	std::ifstream file(full, std::ios::binary);
	std::ostringstream ss;
	ss << file.rdbuf();
	return(ss.str());
}

// The body of a function's definition (a declaration ending in ';' is skipped): from its signature to the closing
// brace at the start of a line.
std::string Definition_Of(std::string const & text, char const * signature)
{
	size_t at = text.find(signature);
	while (at != std::string::npos) {
		size_t const next = text.find_first_not_of(" \t\r\n", at + std::strlen(signature));
		if (next != std::string::npos && text[next] == '{') {
			size_t const end = text.find("\n}", next);
			return(text.substr(at, (end == std::string::npos) ? std::string::npos : end - at));
		}
		at = text.find(signature, at + 1);
	}
	return(std::string());
}

}	// namespace

int main(void)
{
	Check(InputLock_Should_Execute(false, true, false, false), "unlocked allows any bound command");
	Check(InputLock_Should_Execute(false, false, false, false), "unlocked allows unbound key");

	// Locked: only bound "Options" command or unbound plain Escape may run.
	Check(InputLock_Should_Execute(true, true, true, false), "locked allows bound Options command on any key");
	Check(InputLock_Should_Execute(true, true, true, true), "locked allows Escape when bound to Options");
	Check(!InputLock_Should_Execute(true, true, false, true), "locked blocks Escape when bound to a non-Options command");
	Check(!InputLock_Should_Execute(true, true, false, false), "locked blocks non-Options bound hotkeys");
	Check(InputLock_Should_Execute(true, false, false, true), "locked allows unbound Escape for Queue_Options");
	Check(!InputLock_Should_Execute(true, false, false, false), "locked blocks unbound game keys");

	std::string const mainloop = Read_Text("code/mainloop.cpp");
	size_t const lock_pos = mainloop.find("Scen != NULL && Scen->IsInputLocked");
	size_t const beacon_pos = mainloop.find("Beacon_Keyboard(input)");
	size_t const drop_pos = mainloop.find("Drop_LZ_Keyboard(input)");
	size_t const move_pos = mainloop.find("MovePreview::Keyboard(input)");
	size_t const order_pos = mainloop.find("Order_Mode_Keyboard(input)");
	size_t const taunt_pos = mainloop.find("Taunt_Keyboard(input)");
	Check(lock_pos != std::string::npos
		&& beacon_pos != std::string::npos && lock_pos < beacon_pos
		&& drop_pos != std::string::npos && lock_pos < drop_pos
		&& move_pos != std::string::npos && lock_pos < move_pos
		&& order_pos != std::string::npos && lock_pos < order_pos
		&& taunt_pos != std::string::npos && lock_pos < taunt_pos,
		"Keyboard_Process checks IsInputLocked before beacons/drop-LZ/move-preview/orders/taunts");
	Check(mainloop.find("Find_Command(\"Options\")") != std::string::npos,
		"Keyboard_Process checks bound Options command during input lock");

	std::string const screen = Definition_Of(Read_Text("code/gscreen.cpp"), "void GScreenClass::Input(KeyNumType & key, int & x, int & y)");
	Check(screen.find("Scen->IsInputLocked && !LivePlay::Editing() && !GadgetClass::Is_Button_Held()") < screen.find("Buttons->Input()")
		&& screen.find("Buttons->Draw_All(false)") != std::string::npos,
		"locked sidebar and radar still draw and can finish an existing press");

	std::string const hud = Read_Text("code/hud.cpp");
	Check(hud.find("if (!(Scen != NULL && Scen->IsInputLocked) && Bay_Keyboard(input))") != std::string::npos,
		"Hud_Input guards Bay_Keyboard on !IsInputLocked");
	Check(hud.find("if (!(Scen != NULL && Scen->IsInputLocked && !_LaidPalette) && input != KN_NONE && (input & KN_RLSE_BIT) == 0 && (Map.IsSidebarActive || _LaidPalette) && Grid_Keys_On()") != std::string::npos,
		"Hud_Input guards sidebar grid keys on !IsInputLocked");

	Check(hud.find("if (!(Scen != NULL && Scen->IsInputLocked) && Wheel_Keyboard(input))") != std::string::npos,
		"Hud_Input guards the wheel's keys on !IsInputLocked");
	{
		size_t const gate = hud.find("bool Wheel_Takes_Press(Point2D const & screen, bool left)");
		size_t const gate_end = (gate == std::string::npos) ? std::string::npos : hud.find("\n}", gate);
		size_t const lock = (gate == std::string::npos) ? std::string::npos : hud.find("IsInputLocked", gate);
		Check(gate != std::string::npos && lock != std::string::npos && lock < gate_end, "the wheel's press gate refuses while the input is locked");
		size_t const radar = hud.find("bool Hud_Wheel_Radar_Press(Cell const & cell, Point2D const & screen)");
		size_t const radar_end = (radar == std::string::npos) ? std::string::npos : hud.find("\n}", radar);
		size_t const radar_lock = (radar == std::string::npos) ? std::string::npos : hud.find("IsInputLocked", radar);
		Check(radar != std::string::npos && radar_lock != std::string::npos && radar_lock < radar_end, "the radar's beacon wheel refuses while the input is locked");
		std::string const stay = Definition_Of(hud, "bool Wheel_May_Stay(void)");
		Check(stay.find("IsInputLocked") != std::string::npos, "an open wheel closes when the input lock takes the HUD");
		Check(stay.find("_WheelFocusLost") != std::string::npos && stay.find("_WheelScale") != std::string::npos,
			"an open wheel closes after a focus loss and after a relayout");
		// Review of wheel-3201: a queued press or release must not pick in a wheel that may no longer stay (the
		// input lock set in the same frame, a focus loss the skirmish loop slept through, a relayout).
		std::string const mouse = Definition_Of(hud, "bool Wheel_Mouse(unsigned flags, Point2D const & at)");
		size_t const mouse_stay = mouse.find("Wheel_May_Stay()");
		size_t const mouse_pick = mouse.find("Wheel_Apply(");
		Check(mouse_stay != std::string::npos && mouse_pick != std::string::npos && mouse_stay < mouse_pick,
			"the wheel's mouse handler closes a wheel that may not stay before a pick");
		std::string const tick = Definition_Of(hud, "void Wheel_Input_Tick(void)");
		size_t const tick_stay = tick.find("Wheel_May_Stay()");
		size_t const tick_gesture = tick.find("_Gesture.Tick(");
		Check(tick_stay != std::string::npos && tick_gesture != std::string::npos && tick_stay < tick_gesture,
			"the wheel's input poll closes a wheel that may not stay before its keys");
		// The keyboard hook keeps Ctrl/Alt/function-key combinations from Windows, so the device never reads the
		// TauntMenu key (Ctrl+T) as down: a key that holds the wheel is not polled (its release is queued).
		Check(tick.find("_Gesture.Control != RadialMenu::CONTROL_KEY") != std::string::npos,
			"a key that holds the wheel is not polled for its release");
		Check(Definition_Of(hud, "void Hud_Wheel_Close(void)").find("_WheelTicket.Live = false;") != std::string::npos
			&& Definition_Of(hud, "void Hud_Wheel_Focus_Lost(void)").find("_WheelTicket.Live = false;") != std::string::npos,
			"closing the wheel from outside, or a focus loss, drops a waiting press ticket");
	}
	{
		std::string const winstub = Read_Text("code/winstub.cpp");
		Check(Definition_Of(winstub, "void Focus_Loss(void)").find("Hud_Wheel_Focus_Lost();") != std::string::npos,
			"a focus loss tells the HUD wheel");
	}
	std::string const scroll = Read_Text("code/scroll.cpp");
	{
		size_t const handler = scroll.find("void ScrollClass::Message_Handler(");
		size_t const overlay = (handler == std::string::npos) ? std::string::npos : scroll.find("Overlay_Is_Active() && (msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN)", handler);
		size_t const gate = (handler == std::string::npos) ? std::string::npos : scroll.find("Hud_Wheel_Takes_Press(", handler);
		size_t const sw = (handler == std::string::npos) ? std::string::npos : scroll.find("switch (msg)", handler);
		Check(overlay != std::string::npos && gate != std::string::npos && sw != std::string::npos && overlay < gate && gate < sw,
			"the map asks the wheel's gate after the overlay test and before it acts on a press");
	}
	std::string const window = Read_Text("code/gamewindow.cpp");
	{
		size_t const wheel = window.find("void Game_Window_On_Mouse_Wheel(");
		size_t const test = (wheel == std::string::npos) ? std::string::npos : window.find("Hud_Wheel_Is_Open()", wheel);
		size_t const zoom = (wheel == std::string::npos) ? std::string::npos : window.find("Camera_Zoom_Takes_Input()", wheel);
		Check(test != std::string::npos && zoom != std::string::npos && test < zoom, "the mouse wheel neither zooms nor scrolls under an open wheel");
	}

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	return(0);
}
