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
#include <vector>

// Pure band-box selection filtering policy (Options.FilterBandBoxSelection and Options.BoxSelectSkipsHarvesters).
namespace GroupSelect
{
	enum class Kind { NOT_SELECTABLE, FILTERED, UNFILTERED };

	constexpr bool Is_Filtered(bool filter_band_box, bool type_filtered, bool skip_harvesters, bool is_harvester)
	{
		return((filter_band_box && type_filtered) || (skip_harvesters && is_harvester));
	}

	constexpr bool Skips_Filtered(bool alt_held, bool has_existing_selection, bool existing_has_filtered, bool sweep_has_unfiltered)
	{
		if (alt_held) {
			return(false);
		}
		if (has_existing_selection) {
			return(!existing_has_filtered);
		}
		return(sweep_has_unfiltered);
	}

	// Walks every entry so draw order cannot decide whether the sweep contains an unfiltered object.
	template <typename Range, typename KindOf>
	bool Sweep_Has_Unfiltered(Range const & range, KindOf kind_of)
	{
		for (auto const & entry : range) {
			if (kind_of(entry) == Kind::UNFILTERED) {
				return(true);
			}
		}
		return(false);
	}

	// Selects eligible candidates in order with voice muted (letting triggers run), then restores voice
	// and acknowledges the first newly selected candidate that still passes can_acknowledge.
	template <typename Range, typename IsEntryFiltered, typename TrySelect, typename CanAcknowledge, typename Acknowledge, typename SetVoice>
	void Run_Band_Selection(
		Range & candidates,
		bool skip_filtered,
		IsEntryFiltered is_entry_filtered,
		TrySelect try_select,
		CanAcknowledge can_acknowledge,
		Acknowledge acknowledge,
		SetVoice set_voice)
	{
		struct RestoreVoice {
			SetVoice & Set;
			~RestoreVoice() { Set(true); }
		} restore{set_voice};

		std::vector<std::size_t> newly_selected;
		for (std::size_t i = 0; i < candidates.size(); i++) {
			if (skip_filtered && is_entry_filtered(candidates[i])) {
				continue;
			}
			set_voice(false);
			if (try_select(candidates[i])) {
				newly_selected.push_back(i);
			}
		}

		set_voice(true);
		for (std::size_t idx : newly_selected) {
			if (can_acknowledge(candidates[idx])) {
				acknowledge(candidates[idx]);
				break;
			}
		}
	}
}
