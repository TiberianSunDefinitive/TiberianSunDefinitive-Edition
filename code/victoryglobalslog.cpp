/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "victoryglobalslog.h"

#include "dbgprint.h"

#include <cstdio>

namespace VictoryGlobalsLog
{

bool Should_Log(bool is_campaign, bool is_debug_build, bool debug_console, bool debug_flag) noexcept
{
	return is_campaign && (is_debug_build || debug_console || debug_flag);
}

std::string Format_Header(char const * scenario_name, size_t count)
{
	char const * name = (scenario_name != nullptr && scenario_name[0] != '\0') ? scenario_name : "(unnamed)";
	char buf[320];
	std::snprintf(buf, sizeof(buf), "Scenario globals on victory (%s, %zu native entries):", name, count);
	return std::string(buf);
}

std::string Format_Entry(size_t index, GlobalEntry const & entry)
{
	char buf[320];
	bool const has_name = entry.Name != nullptr && entry.Name[0] != '\0';
	if (has_name) {
		std::snprintf(buf, sizeof(buf), "Global %02zu (%s) = %d (%s)", index, entry.Name, entry.Number, entry.Value ? "true" : "false");
	} else {
		std::snprintf(buf, sizeof(buf), "Global %02zu = %d (%s)", index, entry.Number, entry.Value ? "true" : "false");
	}
	return std::string(buf);
}

void Log_Scenario_Globals(char const * scenario_name, GlobalEntry const * entries, size_t count)
{
	Emit_All(scenario_name, entries, count, [](std::string const & line) {
		DebugString("%s\n", line.c_str());
	});
}

}
