/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <string>
#include <vector>

namespace HotkeyHelp
{
	struct SessionContext
	{
		bool InScenario = false;
		bool IsCampaign = false;
		bool IsSkirmish = false;
		bool IsMultiplayer = false;
		bool IsReplay = false;
		bool IsObserver = false;
		bool AlliesAllowed = false;
		bool AllianceFixed = false;
		bool IsHordeMode = false;
		bool IsDropMode = false;
		bool IsDebugBuild = false;
		bool DeveloperAllowed = false;
		bool FpsViewAllowed = false;
	};

	struct CommandInput
	{
		std::string UniqueName;
		std::string DisplayName;
		std::string Category;
		std::string Description;
		std::string KeyLabel;
		int KeyCode = 0;
		bool IsModifier = false;
	};

	enum class Availability
	{
		Available,
		Hidden,
		Unavailable,
	};

	struct AvailabilityResult
	{
		Availability State = Availability::Available;
		std::string Reason;
	};

	struct HelpRow
	{
		std::string Category;
		std::string DisplayName;
		std::string Description;
		std::string KeyLabel;
		bool Unbound = false;
		bool Conflict = false;
		bool Available = true;
		std::string UnavailableReason;
	};

	AvailabilityResult Evaluate_Availability(std::string const & unique_name, std::string const & category, SessionContext const & ctx);

	/// <summary>
	/// Builds the read-only hotkey reference rows for the given session without executing commands or altering bindings.
	/// </summary>
	std::vector<HelpRow> Build_Rows(std::vector<CommandInput> const & inputs, SessionContext const & ctx);
}
