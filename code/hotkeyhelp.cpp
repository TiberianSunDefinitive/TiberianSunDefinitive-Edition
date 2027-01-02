/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "hotkeyhelp.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <string_view>

namespace HotkeyHelp
{
namespace
{
	bool Equals_ICase(std::string_view a, std::string_view b) noexcept
	{
		if (a.size() != b.size()) {
			return false;
		}
		for (size_t i = 0; i < a.size(); i++) {
			if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
				return false;
			}
		}
		return true;
	}

	bool Starts_With_ICase(std::string_view text, std::string_view prefix) noexcept
	{
		if (text.size() < prefix.size()) {
			return false;
		}
		return Equals_ICase(text.substr(0, prefix.size()), prefix);
	}

	bool Is_Developer_Command(std::string_view unique_name, std::string_view category) noexcept
	{
		return Equals_ICase(category, "Debug")
			|| Equals_ICase(category, "Developer")
			|| Starts_With_ICase(unique_name, "Debug");
	}

	bool Is_Taunt_Command(std::string_view unique_name) noexcept
	{
		if (Equals_ICase(unique_name, "TauntMenu")) {
			return true;
		}
		if (!Starts_With_ICase(unique_name, "Taunt") || unique_name.size() <= 5) {
			return false;
		}
		for (char c : unique_name.substr(5)) {
			if (!std::isdigit(static_cast<unsigned char>(c))) {
				return false;
			}
		}
		return true;
	}
}

AvailabilityResult Evaluate_Availability(std::string const & unique_name, std::string const & category, SessionContext const & ctx)
{
	// Developer commands never expose in multiplayer, including one-human-player matches.
	if (Is_Developer_Command(unique_name, category)) {
		if (ctx.IsMultiplayer || !ctx.DeveloperAllowed) {
			return {Availability::Hidden, ""};
		}
		return {Availability::Available, ""};
	}

	if (Equals_ICase(unique_name, "QuickSave") || Equals_ICase(unique_name, "QuickLoad")) {
		if (!ctx.InScenario) {
			return {Availability::Unavailable, "Only during a match"};
		}
		if (ctx.IsObserver) {
			return {Availability::Unavailable, "Unavailable while observing"};
		}
		if (ctx.IsMultiplayer) {
			return {Availability::Unavailable, "Single-player and skirmish only"};
		}
		if (ctx.IsReplay) {
			return {Availability::Unavailable, "Unavailable in replay"};
		}
		return {Availability::Available, ""};
	}

	if (Equals_ICase(unique_name, "ToggleAlliance")) {
		if (ctx.InScenario && ctx.IsObserver) {
			return {Availability::Unavailable, "Unavailable while observing"};
		}
		if (ctx.InScenario && ctx.IsCampaign) {
			return {Availability::Unavailable, "Disabled in campaign"};
		}
		if (ctx.InScenario && ctx.AllianceFixed) {
			return {Availability::Unavailable, "Alliances locked"};
		}
		if (ctx.InScenario && !ctx.AlliesAllowed) {
			return {Availability::Unavailable, "Alliances disabled"};
		}
		return {Availability::Available, ""};
	}

	if (Equals_ICase(unique_name, "GiveCredits")) {
		if (ctx.InScenario && ctx.IsObserver) {
			return {Availability::Unavailable, "Unavailable while observing"};
		}
		if (ctx.InScenario && ctx.IsCampaign) {
			return {Availability::Unavailable, "Skirmish and multiplayer only"};
		}
		return {Availability::Available, ""};
	}

	if (Is_Taunt_Command(unique_name)
		|| Equals_ICase(unique_name, "ChatToAll")
		|| Equals_ICase(unique_name, "ChatToAllies")) {
		if (ctx.InScenario && ctx.IsCampaign) {
			return {Availability::Unavailable, "Skirmish and multiplayer only"};
		}
		return {Availability::Available, ""};
	}

	if (Equals_ICase(unique_name, "HordeSendNow") || Equals_ICase(unique_name, "HordeVoteHarder")) {
		if (ctx.InScenario && !ctx.IsHordeMode) {
			return {Availability::Hidden, ""};
		}
		return {Availability::Available, ""};
	}

	if (Equals_ICase(unique_name, "SetDropZone") || Equals_ICase(unique_name, "DropshipBay")) {
		if (ctx.InScenario && !ctx.IsDropMode) {
			return {Availability::Hidden, ""};
		}
		return {Availability::Available, ""};
	}

	if (Equals_ICase(unique_name, "ToggleFpsView")) {
		if (!ctx.FpsViewAllowed) {
			return {Availability::Hidden, ""};
		}
		return {Availability::Available, ""};
	}

	return {Availability::Available, ""};
}

std::vector<HelpRow> Build_Rows(std::vector<CommandInput> const & inputs, SessionContext const & ctx)
{
	struct Pending
	{
		CommandInput const * Input = nullptr;
		AvailabilityResult Status;
	};

	std::vector<Pending> visible;
	visible.reserve(inputs.size());
	std::map<int, int> key_counts;
	std::vector<std::string> category_order;

	for (CommandInput const & input : inputs) {
		AvailabilityResult status = input.IsModifier
			? AvailabilityResult{Availability::Available, ""}
			: Evaluate_Availability(input.UniqueName, input.Category, ctx);
		if (status.State == Availability::Hidden) {
			continue;
		}
		visible.push_back({&input, std::move(status)});
		if (!input.IsModifier && input.KeyCode != 0) {
			key_counts[input.KeyCode]++;
		}
		bool known = false;
		for (std::string const & existing : category_order) {
			if (Equals_ICase(existing, input.Category)) {
				known = true;
				break;
			}
		}
		if (!known) {
			category_order.push_back(input.Category);
		}
	}

	std::vector<HelpRow> rows;
	rows.reserve(visible.size());
	for (std::string const & cat : category_order) {
		for (Pending const & item : visible) {
			if (!Equals_ICase(item.Input->Category, cat)) {
				continue;
			}
			HelpRow row;
			row.Category = item.Input->Category;
			row.DisplayName = item.Input->DisplayName;
			row.Description = item.Input->Description;
			row.KeyLabel = item.Input->KeyLabel;
			row.Unbound = (item.Input->KeyCode == 0 || item.Input->KeyLabel.empty());
			row.Conflict = (!item.Input->IsModifier && item.Input->KeyCode != 0 && key_counts[item.Input->KeyCode] > 1);
			row.Available = (item.Status.State == Availability::Available);
			row.UnavailableReason = item.Status.Reason;
			rows.push_back(std::move(row));
		}
	}
	return rows;
}

}
