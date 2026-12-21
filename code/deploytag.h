/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace DeployTag {

constexpr bool Transfer_Before_Stun(bool persist_tags_on_ai_deploy)
{
	return(persist_tags_on_ai_deploy);
}

struct TransferResult {
	bool TransferredBeforeStun;
	bool TransferredAfterStun;
	bool TargetHasTag;
	bool SourceHasTag;
	int FinalAttachCount;
};

// Models the tag ownership sequence across deployment, optional pre-Stun transfer, and Unlimbo failure.
constexpr TransferResult Simulate_Transfer(
	bool has_tag,
	int initial_attach_count,
	bool unlimbo_ok,
	bool persist_tags_on_ai_deploy,
	bool stun_clears_tag)
{
	if (!unlimbo_ok) {
		return(TransferResult{false, false, false, has_tag, initial_attach_count});
	}

	bool source_has_tag = has_tag;
	bool target_has_tag = false;
	int attach_count = initial_attach_count;
	bool before_stun = false;
	bool after_stun = false;

	if (Transfer_Before_Stun(persist_tags_on_ai_deploy) && source_has_tag) {
		target_has_tag = true;
		attach_count++; // Attach_Tag
		attach_count--; // AttachCount--
		source_has_tag = false;
		before_stun = true;
	}

	if (stun_clears_tag && source_has_tag) {
		source_has_tag = false;
		attach_count--;
	}

	if (source_has_tag) {
		target_has_tag = true;
		attach_count++; // Attach_Tag
		attach_count--; // AttachCount--
		source_has_tag = false;
		after_stun = true;
	}

	return(TransferResult{before_stun, after_stun, target_has_tag, source_has_tag, attach_count});
}

}
