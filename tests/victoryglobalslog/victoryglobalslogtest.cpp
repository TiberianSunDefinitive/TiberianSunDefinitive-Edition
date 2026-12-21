/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit tests for victory scenario globals logging (#499).

#include "victoryglobalslog.h"
#include "dbgprint.h"

#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

namespace {

int Failures = 0;
std::vector<std::string> Emitted;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}

void __cdecl DebugString(char const * string, ...)
{
	char buffer[1024];
	va_list args;
	va_start(args, string);
	std::vsnprintf(buffer, sizeof(buffer), string, args);
	va_end(args);
	Emitted.emplace_back(buffer);
}

int main(void)
{
	Check(!VictoryGlobalsLog::Should_Log(false, true, true, true), "never logs outside single-player campaign");
	Check(!VictoryGlobalsLog::Should_Log(true, false, false, false), "disabled in release without diagnostic flags");
	Check(VictoryGlobalsLog::Should_Log(true, true, false, false), "enabled in debug campaign");
	Check(VictoryGlobalsLog::Should_Log(true, false, true, false), "enabled with Debug_Console in campaign");
	Check(VictoryGlobalsLog::Should_Log(true, false, false, true), "enabled with Debug_Flag in campaign");

	constexpr size_t kNativeCount = 50;
	VictoryGlobalsLog::GlobalEntry entries[kNativeCount] = {};
	entries[0] = {"AltHome", true, 1};
	entries[1] = {"Branch", true, -7};
	entries[49] = {nullptr, false, 0};

	std::vector<std::string> lines;
	size_t const written = VictoryGlobalsLog::Emit_All("GDI1A.MAP", entries, kNativeCount, [&](std::string const & line) {
		lines.push_back(line);
	});
	Check(written == kNativeCount + 1 && lines.size() == kNativeCount + 1, "emits one header plus all 50 native globals");
	Check(lines[0] == "Scenario globals on victory (GDI1A.MAP, 50 native entries):", "header matches scenario name and native count");
	Check(lines[1] == "Global 00 (AltHome) = 1 (true)", "formats named true global");
	Check(lines[2] == "Global 01 (Branch) = -7 (true)", "formats named negative integer global");
	Check(lines[50] == "Global 49 = 0 (false)", "formats unnamed false global");
	Check(entries[0].Number == 1 && entries[1].Number == -7 && entries[49].Number == 0, "input entries remain unchanged");

	Emitted.clear();
	VictoryGlobalsLog::Log_Scenario_Globals(nullptr, nullptr, 0);
	Check(Emitted.size() == 1 && Emitted[0].find("(unnamed)") != std::string::npos, "null scenario and empty list emit single unnamed header");

	return Failures == 0 ? 0 : 1;
}
