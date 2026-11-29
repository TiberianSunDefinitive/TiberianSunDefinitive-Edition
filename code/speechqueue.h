/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "vox.hh"

#include <array>

namespace SpeechQueueLogic {

inline constexpr int CAPACITY = 16;

inline bool Is_Extended(VoxType voice)
{
	return(voice >= VOX_EXTENDED_FIRST && voice < VOX_COUNT);
}

// The King of the Hill ending lines stand in for the original victory and defeat lines, so
// they keep an original line's place in the queue.
inline bool Yields_In_Queue(VoxType voice)
{
	return(Is_Extended(voice) && voice != VOX_KOTH_VICTORY && voice != VOX_KOTH_DEFEAT);
}

struct QueueState {
	std::array<VoxType, CAPACITY> Items{};
	int Count = 0;

	bool Empty(void) const
	{
		return(Count == 0);
	}

	VoxType Front(void) const
	{
		return(Count > 0 ? Items[0] : VOX_NONE);
	}

	bool Contains(VoxType voice) const
	{
		for (int i = 0; i < Count; i++) {
			if (Items[i] == voice) {
				return(true);
			}
		}
		return(false);
	}

	void Clear(void)
	{
		Count = 0;
	}

	VoxType Pop(void)
	{
		if (Count <= 0) {
			return(VOX_NONE);
		}
		VoxType const front = Items[0];
		for (int i = 1; i < Count; i++) {
			Items[i - 1] = Items[i];
		}
		Count--;
		return(front);
	}

	bool Push(VoxType voice, VoxType current_voice)
	{
		if (voice == VOX_NONE || voice == current_voice || Contains(voice)) {
			return(false);
		}
		bool const yielding = Yields_In_Queue(voice);
		if (yielding) {
			// Extended chatter yields whenever any higher-priority line is already queued.
			for (int i = 0; i < Count; i++) {
				if (!Yields_In_Queue(Items[i])) {
					return(false);
				}
			}
		} else {
			int write = 0;
			for (int i = 0; i < Count; i++) {
				if (!Yields_In_Queue(Items[i])) {
					Items[write++] = Items[i];
				}
			}
			Count = write;
		}
		if (Count >= CAPACITY) {
			return(false);
		}
		Items[Count++] = voice;
		return(true);
	}
};

}
