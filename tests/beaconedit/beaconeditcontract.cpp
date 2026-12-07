/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "beacon.h"

#include <cstdio>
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

}	// namespace

int main(void)
{
	Check(Beacon_May_Commit_Draft(true, true, true), "explicit submit with valid player and active slot commits");
	Check(!Beacon_May_Commit_Draft(false, true, true), "non-submit closure cancels draft without committing");
	Check(!Beacon_May_Commit_Draft(true, false, true), "defeated or observer player cannot publish draft");
	Check(!Beacon_May_Commit_Draft(true, true, false), "deleted slot cannot publish draft");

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

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	return(0);
}
