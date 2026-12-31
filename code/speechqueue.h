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

// Warnings of a rival's superweapon and the achievement unlock line are spoken once for an event
// that is not repeated, so dropping them for routine chatter loses them for good.
inline bool Is_Priority_Extended(VoxType voice)
{
	switch (voice) {
		case VOX_ENEMY_ION_READY:
		case VOX_ENEMY_ION_LAUNCHED:
		case VOX_ENEMY_CLUSTER_READY:
		case VOX_ENEMY_CHEM_READY:
		case VOX_ENEMY_EMP_READY:
		case VOX_ENEMY_FIRESTORM_ACTIVE:
		case VOX_ENEMY_HUNTER_LAUNCHED:
		case VOX_ENEMY_DROPPODS_INCOMING:
		case VOX_ENEMY_ION_CHARGING:
		case VOX_ENEMY_CLUSTER_CHARGING:
		case VOX_ENEMY_CHEM_CHARGING:
		case VOX_ENEMY_EMP_CHARGING:
		case VOX_ENEMY_EMP_LAUNCHED:
		case VOX_ENEMY_FIRESTORM_READY:
		case VOX_ACHIEVEMENT_UNLOCKED:
			return(true);
		default:
			return(false);
	}
}

// The King of the Hill ending lines stand in for the original victory and defeat lines, so
// they keep an original line's place in the queue, as do the priority lines above.
inline bool Yields_In_Queue(VoxType voice)
{
	return(Is_Extended(voice) && voice != VOX_KOTH_VICTORY && voice != VOX_KOTH_DEFEAT && !Is_Priority_Extended(voice));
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

	// Does a line wait that does not give way to an original one?
	bool Holds_Original(void) const
	{
		for (int i = 0; i < Count; i++) {
			if (!Yields_In_Queue(Items[i])) {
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

	// Puts a line at the head of the queue, ahead of everything waiting; a copy further back is
	// dropped, and so is the last line when the queue is full.
	bool Push_Front(VoxType voice)
	{
		if (voice == VOX_NONE) {
			return(false);
		}
		int write = 0;
		for (int i = 0; i < Count; i++) {
			if (Items[i] != voice) {
				Items[write++] = Items[i];
			}
		}
		Count = (write < CAPACITY) ? write : CAPACITY - 1;
		for (int i = Count; i > 0; i--) {
			Items[i] = Items[i - 1];
		}
		Items[0] = voice;
		Count++;
		return(true);
	}
};

/*
**	A line that losing the focus cuts off is spoken again from its start when the focus returns,
**	once: a replay that is cut off in its turn is not replayed again. A line whose voice had already
**	been heard to the end (cut in its silent tail) is not cut off. Nothing is replayed when the match
**	the line was cut in has ended meanwhile, nor after the queue was emptied (Stop_Speaking).
*/
struct ReplayState {
	VoxType Pending = VOX_NONE;		// Cut off by the focus loss; spoken again when the focus returns.
	bool PendingInMatch = false;	// It was cut off during a match.
	VoxType Queued = VOX_NONE;		// Put back at the head of the queue, not started yet.
	VoxType Replaying = VOX_NONE;	// Being spoken again now.

	// The focus is lost. Playing is the line sounding now (VOX_NONE when none).
	void Focus_Lost(VoxType playing, bool voice_heard_to_end, bool in_match)
	{
		if (playing == VOX_NONE || voice_heard_to_end || playing == Replaying) {
			return;
		}
		Pending = playing;
		PendingInMatch = in_match;
	}

	// The focus is back. Returns the line to put at the head of the queue, or VOX_NONE.
	VoxType Focus_Restored(bool in_match)
	{
		VoxType const voice = Pending;
		Pending = VOX_NONE;
		if (voice == VOX_NONE || (PendingInMatch && !in_match)) {
			return(VOX_NONE);
		}
		Queued = voice;
		return(voice);
	}

	// A line starts. Returns true when it is the replay.
	bool Started(VoxType voice)
	{
		bool const replay = voice != VOX_NONE && voice == Queued;
		Queued = VOX_NONE;
		Replaying = replay ? voice : VOX_NONE;
		return(replay);
	}

	void Clear(void)
	{
		*this = ReplayState();
	}
};

}
