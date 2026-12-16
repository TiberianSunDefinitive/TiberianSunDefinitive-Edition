/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "beacon.h"

#include <cctype>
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

// The body of a function: from its signature to the closing brace at the start of a line.
std::string Body_Of(std::string const & text, char const * signature)
{
	size_t const at = text.find(signature);
	if (at == std::string::npos) {
		return(std::string());
	}
	size_t end = text.find("\n}", at);
	return(text.substr(at, (end == std::string::npos) ? std::string::npos : end - at));
}

void Check_Messages(void)
{
	using namespace BeaconMessage;
	int messages = 0;
	bool words_fit = true;
	bool ascii = true;
	bool unique = true;
	bool found = true;
	bool glyphs = true;
	for (int index = 0; index < COUNT; index++) {
		MessageType const & message = Message(index);
		glyphs = glyphs && Glyph(index).Count > 0 && Glyph(index).Strokes != nullptr;
		if (message.Kind != KIND_MESSAGE) {
			continue;
		}
		messages++;
		size_t const length = std::strlen(message.Words);
		words_fit = words_fit && length > 0 && (int)length < BEACON_TEXT_PIECE && (int)length <= BEACON_LABEL_MAX;
		for (char const * at = message.Words; *at != '\0'; at++) {
			ascii = ascii && (unsigned char)*at >= ' ' && (unsigned char)*at < 127;
		}
		for (int other = 0; other < index; other++) {
			if (Message(other).Kind == KIND_MESSAGE && _stricmp(Message(other).Words, message.Words) == 0) {
				unique = false;
			}
		}
		found = found && Index_Of(message.Words) == index;
		std::string upper = std::string("  ") + message.Words + " ";
		for (char & chr : upper) {
			chr = (char)std::toupper((unsigned char)chr);
		}
		found = found && Index_Of(upper.c_str()) == index;
	}
	Check(COUNT == 10, "the beacon wheel has ten wedges");
	Check(messages == 8 && Message(TYPE).Kind == KIND_TYPE && Message(REMOVE).Kind == KIND_REMOVE, "eight messages, then Type... and Remove");
	Check(words_fit, "every message fits one BEACON_TEXT piece, so it completes in one event");
	Check(ascii, "every message is plain ASCII");
	Check(unique, "the messages differ, case ignored");
	Check(found, "Index_Of finds each message, ignoring case and outer spaces");
	Check(Index_Of("Attack") < 0 && Index_Of("Attack here now") < 0 && Index_Of("") < 0 && Index_Of("   ") < 0 && Index_Of(nullptr) < 0,
		"Index_Of rejects prefixes, longer text and empty labels");
	Check(glyphs && Glyph(COUNT).Count == 0, "every wedge has a glyph");
}

}	// namespace

int main(void)
{
	Check(Beacon_May_Commit_Draft(true, true, true), "explicit submit with valid player and active slot commits");
	Check(!Beacon_May_Commit_Draft(false, true, true), "non-submit closure cancels draft without committing");
	Check(!Beacon_May_Commit_Draft(true, false, true), "defeated or observer player cannot publish draft");
	Check(!Beacon_May_Commit_Draft(true, true, false), "deleted slot cannot publish draft");

	Check_Messages();

	std::string const beacon = Read_Text("code/beacon.cpp");
	std::string const conquer = Read_Text("code/conquer.cpp");

	Check(beacon.find("Close_Label(true)") == std::string::npos,
		"beacon.cpp never commits unfinished draft labels with Close_Label(true)");
	Check(beacon.find("void Beacon_Unselect(void)") != std::string::npos
		&& conquer.find("Beacon_Unselect();") != std::string::npos,
		"Unselect_All calls exported Beacon_Unselect()");
	Check(beacon.find("void Send_Label(int slot, char const * typed)\r\n{\r\n\tif (typed == NULL || !Slot_May_Accept_Label(slot))") != std::string::npos
		|| beacon.find("void Send_Label(int slot, char const * typed)\n{\n\tif (typed == NULL || !Slot_May_Accept_Label(slot))") != std::string::npos,
		"Send_Label validates player eligibility and slot state");
	Check(beacon.find("void Beacon_Clear(void)\r\n{\r\n\tClose_Label(false);") != std::string::npos
		|| beacon.find("void Beacon_Clear(void)\n{\n\tClose_Label(false);") != std::string::npos,
		"Beacon_Clear cancels unfinished label via Close_Label(false)");
	Check(beacon.find("bool Beacon_Load(IStream * stream)\r\n{\r\n\tClose_Label(false);") != std::string::npos
		|| beacon.find("bool Beacon_Load(IStream * stream)\n{\n\tClose_Label(false);") != std::string::npos,
		"Beacon_Load cancels unfinished label via Close_Label(false)");

	Check(Body_Of(beacon, "void Beacon_Clear(void)").find("Hud_Wheel_Close();") != std::string::npos
		&& Body_Of(beacon, "bool Beacon_Load(IStream * stream)").find("Hud_Wheel_Close();") != std::string::npos,
		"Beacon_Clear and Beacon_Load close an open wheel");
	Check(Body_Of(beacon, "void Beacon_Toggle_Placement(void)").find("Hud_Wheel_Close();") != std::string::npos,
		"PlaceBeacon closes an open wheel before it toggles placement");
	Check(Body_Of(beacon, "void Beacon_Wheel_Set_Label(int slot, char const * words)").find("Beacon_May_Commit_Draft(true, Local_Player_May_Place(), Slot_May_Accept_Label(slot))") != std::string::npos,
		"a wheel label is an explicit submit through Beacon_May_Commit_Draft");
	{
		std::string const place = Body_Of(beacon, "int Beacon_Wheel_Place(BeaconWheelType const & wheel, char const * words)");
		size_t const pending = place.find("_PendingFrame[slot] = Frame;");
		size_t const queued = place.find("Queue_Beacon_Event(EventClass::BEACON_PLACE");
		size_t const label = place.find("Beacon_Wheel_Set_Label(slot, words)");
		Check(pending != std::string::npos && queued != std::string::npos && label != std::string::npos && pending < queued && queued < label,
			"a wheel placement claims the slot, queues PLACE, then the label");
	}
	{
		std::string const left = Body_Of(beacon, "bool Beacon_Left_Click(");
		size_t const hud = left.find("if (Hud_Active() && !(_Placing && Session.Messages.Is_Edit())) {");
		size_t const place = left.find("Queue_Beacon_Event(EventClass::BEACON_PLACE");
		Check(hud != std::string::npos && place != std::string::npos && hud < place,
			"with the HUD a left release places a beacon only while a chat line is open");
		std::string const takes = Body_Of(beacon, "bool Beacon_Takes_Press(Point2D const & screen, BeaconWheelType & wheel)");
		std::string const chat = Body_Of(beacon, "bool Beacon_Chat_Is_Open(void)");
		Check(takes.find("if (Beacon_Chat_Is_Open()) {") != std::string::npos
			&& chat.find("Session.Messages.Is_Edit() && _LabelSlot < 0") != std::string::npos,
			"no beacon wheel opens over a chat line being typed");
		std::string const begin = Body_Of(beacon, "bool Beacon_Wheel_Begin(BeaconWheelType & wheel)");
		size_t const may = begin.find("if (!Local_Player_May_Place()) {");
		size_t const ends = (may == std::string::npos) ? std::string::npos : begin.find("_Placing = false;", may);
		size_t const refuse = (may == std::string::npos) ? std::string::npos : begin.find("return(false);", may);
		Check(may != std::string::npos && ends != std::string::npos && refuse != std::string::npos && ends < refuse,
			"a player who may no longer place leaves placement on the first press");
	}

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	return(0);
}
