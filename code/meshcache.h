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
#include <cstdint>

/*
 * Pure scheduling and residency policies for the real-time GPU 3D mesh loader:
 * visible-first pending load selection and LRU VRAM eviction. Unit-tested standalone.
 */
namespace GpuMeshCache {

struct PendingMeta
{
	unsigned LastRequestedPicture = 0u;
	unsigned RequestHits = 0u;
	uint64_t EnqueueSeq = 0u;
};

inline int Pick_Next_Load(PendingMeta const * metas, size_t count)
{
	if (metas == nullptr || count == 0u) {
		return -1;
	}
	int best = 0;
	for (size_t i = 1; i < count; ++i) {
		PendingMeta const & a = metas[i];
		PendingMeta const & b = metas[size_t(best)];
		if (a.LastRequestedPicture > b.LastRequestedPicture
			|| (a.LastRequestedPicture == b.LastRequestedPicture && a.RequestHits > b.RequestHits)
			|| (a.LastRequestedPicture == b.LastRequestedPicture && a.RequestHits == b.RequestHits && a.EnqueueSeq < b.EnqueueSeq)) {
			best = int(i);
		}
	}
	return best;
}

struct ResidentMeta
{
	unsigned LastUsedPicture = 0u;
	size_t VramBytes = 0u;
	bool Valid = false;
	bool Pinned = false;
};

inline int Pick_Lru_Victim(ResidentMeta const * metas, size_t count, unsigned current_picture, unsigned idle_grace_frames)
{
	if (metas == nullptr || count == 0u) {
		return -1;
	}
	int best = -1;
	for (size_t i = 0; i < count; ++i) {
		ResidentMeta const & m = metas[i];
		if (!m.Valid || m.Pinned || current_picture < m.LastUsedPicture) {
			continue;
		}
		if (current_picture - m.LastUsedPicture < idle_grace_frames) {
			continue;
		}
		if (best < 0 || m.LastUsedPicture < metas[size_t(best)].LastUsedPicture) {
			best = int(i);
		}
	}
	return best;
}

}	// namespace GpuMeshCache
