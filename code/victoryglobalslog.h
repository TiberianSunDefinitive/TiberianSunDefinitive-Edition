/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstddef>
#include <string>

namespace VictoryGlobalsLog
{
	struct GlobalEntry
	{
		char const * Name = nullptr;
		bool Value = false;
		int Number = 0;
	};

	/// <summary>
	/// Returns true only for single-player campaign victories with diagnostic logging enabled.
	/// </summary>
	bool Should_Log(bool is_campaign, bool is_debug_build, bool debug_console, bool debug_flag) noexcept;

	std::string Format_Header(char const * scenario_name, size_t count);
	std::string Format_Entry(size_t index, GlobalEntry const & entry);

	template<typename EmitFn>
	size_t Emit_All(char const * scenario_name, GlobalEntry const * entries, size_t count, EmitFn && emit)
	{
		if (entries == nullptr) {
			count = 0;
		}
		emit(Format_Header(scenario_name, count));
		for (size_t i = 0; i < count; i++) {
			emit(Format_Entry(i, entries[i]));
		}
		return count + 1;
	}

	/// <summary>
	/// Writes the header and each native scenario global once to the debug log.
	/// Does not mutate globals, random state, or progression.
	/// </summary>
	void Log_Scenario_Globals(char const * scenario_name, GlobalEntry const * entries, size_t count);
}
