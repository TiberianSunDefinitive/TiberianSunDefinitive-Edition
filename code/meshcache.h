/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

/*
 * Pure scheduling and residency policies for the real-time GPU 3D mesh loader:
 * visible-first pending load selection, speculative unseen-model cap, card-pressure
 * budget hysteresis, and tiered LRU VRAM eviction. Unit-tested standalone.
 */
namespace GpuMeshCache {

inline constexpr size_t SPECULATIVE_BUDGET_BYTES = size_t(256) << 20;
inline constexpr size_t SPECULATIVE_SPARE_MARGIN = size_t(24) << 20;	// Stop queueing new SPARE loads when close to cap so nothing churns.
inline constexpr size_t MIN_PRESSURE_BUDGET_BYTES = size_t(128) << 20;
inline constexpr size_t NOW_PRESSURE_HEADROOM_BYTES = size_t(256) << 20;	// Cap visible NOW growth under pressure to _Pressure.Limit + 256 MB.
inline constexpr int64_t CARD_FREE_MIN_BYTES = int64_t(512) << 20;
inline constexpr int64_t CARD_HYSTERESIS_MIN_BYTES = int64_t(256) << 20;
inline constexpr int64_t COMPACT_MAPS_BUDGET_BYTES = int64_t(12) << 30;	// <= 12 GB DXGI budget drops mip 0 of 2048 aux maps.
inline constexpr int64_t LARGE_CARD_BUDGET_BYTES = int64_t(13) << 30;	// >= 16 GB card (~13.5..15.2 GB DXGI budget) preloads whole map.
inline constexpr unsigned PRESSURE_SETTLE_FRAMES = 4u;
inline constexpr unsigned PRESSURE_RESET_RELEASE_FRAMES = 8u;
inline constexpr unsigned PRESSURE_RELEASE_FRAMES = 450u;		// Free VRAM must stay >= high_free for this many pictures before SPARE resumes.
inline constexpr unsigned SPECULATIVE_AHEAD_AGE_FRAMES = 1800u;	// Idle never-drawn AHEAD models age out so Has_Spare() recovers.

struct PendingMeta
{
	unsigned LastRequestedPicture = 0u;
	unsigned RequestHits = 0u;
	uint64_t EnqueueSeq = 0u;
	bool Urgent = false;
	bool IsSpare = false;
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
		if (a.Urgent != b.Urgent) {
			if (a.Urgent) best = int(i);
			continue;
		}
		if (a.IsSpare != b.IsSpare) {
			if (!a.IsSpare) best = int(i);
			continue;
		}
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
	bool NeverDrawn = false;
	bool Speculative = false;
	bool IsSpare = false;
	size_t UniqueReclaimableBytes = 0u;	// Unique VRAM bytes freed if evicted (0 = unspecified or fully shared).
	size_t DemotableMipBytes = 0u;		// High-mip (>256px) tiled bytes reclaimable without evicting geometry.
};

inline int Evict_Tier(ResidentMeta const & m)
{
	if (m.NeverDrawn && m.Speculative) return 2;
	if (m.NeverDrawn) return 1;
	return 0;
}

// Tiered LRU eviction weighted by UniqueReclaimableBytes: speculative never-drawn models go first,
// then other never-drawn models, then drawn models. Within a tier, models with unique reclaimable VRAM
// beat shared-only models and rank by (idle_frames * UniqueReclaimableBytes); falls back to pure LRU
// when UniqueReclaimableBytes is 0 across candidates.
inline int Pick_Evict_Victim(ResidentMeta const * metas, size_t count, unsigned current_picture,
	unsigned drawn_grace, unsigned unseen_grace, unsigned speculative_grace)
{
	if (metas == nullptr || count == 0u) {
		return -1;
	}
	int best = -1;
	int best_tier = -1;
	bool best_has_unique = false;
	double best_score = -1.0;
	for (size_t i = 0; i < count; ++i) {
		ResidentMeta const & m = metas[i];
		if (!m.Valid || m.Pinned || current_picture < m.LastUsedPicture) {
			continue;
		}
		int const tier = Evict_Tier(m);
		unsigned const grace = (tier == 2) ? speculative_grace : ((tier == 1) ? unseen_grace : drawn_grace);
		unsigned const idle = current_picture - m.LastUsedPicture;
		if (idle < grace) {
			continue;
		}
		bool const has_unique = (m.UniqueReclaimableBytes > 0u);
		double const score = has_unique ? (double(idle + 1u) * double(m.UniqueReclaimableBytes)) : 0.0;
		bool better = false;
		if (best < 0 || tier > best_tier) {
			better = true;
		} else if (tier == best_tier) {
			if (has_unique != best_has_unique) {
				better = has_unique;
			} else if (has_unique) {
				better = (score > best_score)
					|| (score == best_score && m.LastUsedPicture < metas[size_t(best)].LastUsedPicture);
			} else {
				better = (m.LastUsedPicture < metas[size_t(best)].LastUsedPicture);
			}
		}
		if (better) {
			best = int(i);
			best_tier = tier;
			best_has_unique = has_unique;
			best_score = score;
		}
	}
	return best;
}

// Selects the best tiled-streaming resident model to demote high mips (>256px) back to its always-resident
// <=256px tail without evicting geometry. Returns -1 if no eligible model has demotable mips.
inline int Pick_Mip_Demote_Victim(ResidentMeta const * metas, size_t count, unsigned current_picture,
	unsigned drawn_grace, unsigned unseen_grace, unsigned speculative_grace)
{
	if (metas == nullptr || count == 0u) {
		return -1;
	}
	int best = -1;
	int best_tier = -1;
	double best_score = -1.0;
	for (size_t i = 0; i < count; ++i) {
		ResidentMeta const & m = metas[i];
		if (!m.Valid || m.Pinned || m.DemotableMipBytes == 0u || current_picture < m.LastUsedPicture) {
			continue;
		}
		int const tier = Evict_Tier(m);
		unsigned const grace = (tier == 2) ? speculative_grace : ((tier == 1) ? unseen_grace : drawn_grace);
		unsigned const idle = current_picture - m.LastUsedPicture;
		if (idle < grace) {
			continue;
		}
		double const score = double(idle + 1u) * double(m.DemotableMipBytes);
		if (best < 0 || tier > best_tier
			|| (tier == best_tier && (score > best_score
				|| (score == best_score && m.LastUsedPicture < metas[size_t(best)].LastUsedPicture)))) {
			best = int(i);
			best_tier = tier;
			best_score = score;
		}
	}
	return best;
}

inline int Pick_Lru_Victim(ResidentMeta const * metas, size_t count, unsigned current_picture, unsigned idle_grace_frames)
{
	return Pick_Evict_Victim(metas, count, current_picture, idle_grace_frames, idle_grace_frames, idle_grace_frames);
}

// Two-pass victim selection for the 256 MB unseen speculative share:
// pass 0 evicts stale SPARE models first; pass 1 evicts stale never-drawn AHEAD models if no SPARE victim remains.
inline int Pick_Speculative_Victim(ResidentMeta const * metas, size_t count, unsigned current_picture, unsigned grace)
{
	if (metas == nullptr || count == 0u) {
		return -1;
	}
	for (int pass = 0; pass < 2; ++pass) {
		bool const want_spare = (pass == 0);
		int best = -1;
		for (size_t i = 0; i < count; ++i) {
			ResidentMeta const & m = metas[i];
			if (!m.Valid || m.Pinned || !m.NeverDrawn || !m.Speculative || m.IsSpare != want_spare) {
				continue;
			}
			if (current_picture < m.LastUsedPicture || current_picture - m.LastUsedPicture < grace) {
				continue;
			}
			if (best < 0 || m.LastUsedPicture < metas[size_t(best)].LastUsedPicture) {
				best = int(i);
			}
		}
		if (best >= 0) {
			return best;
		}
	}
	return -1;
}

// Ages out never-drawn AHEAD models (IsSpare == false) unrequested for age_frames while the share sits at or above cap - margin.
// SPARE models are deliberately excluded because SPARE requests do not refresh LastUsedPicture.
inline int Pick_Aged_Ahead_Victim(ResidentMeta const * metas, size_t count, unsigned current_picture,
	size_t speculative_bytes, size_t speculative_cap, size_t speculative_margin,
	unsigned age_frames = SPECULATIVE_AHEAD_AGE_FRAMES)
{
	if (metas == nullptr || count == 0u || speculative_bytes + speculative_margin < speculative_cap) {
		return -1;
	}
	int best = -1;
	for (size_t i = 0; i < count; ++i) {
		ResidentMeta const & m = metas[i];
		if (!m.Valid || m.Pinned || !m.NeverDrawn || !m.Speculative || m.IsSpare) {
			continue;
		}
		if (current_picture < m.LastUsedPicture || current_picture - m.LastUsedPicture < age_frames) {
			continue;
		}
		if (best < 0 || m.LastUsedPicture < metas[size_t(best)].LastUsedPicture) {
			best = int(i);
		}
	}
	return best;
}

// Target byte ceiling for Evict_Lru_If_Needed:
// Visible (NOW) and wreck loads (incoming != 0 && allow_base_budget) cap pressure growth at
// min(base_budget, active_budget + NOW_PRESSURE_HEADROOM_BYTES) so 8 GB cards never bypass _Pressure.Limit.
// End-of-picture idle calls and AHEAD loads follow the active (possibly pressure-lowered) budget.
inline constexpr size_t Now_Budget_Ceiling(size_t active_budget, size_t base_budget)
{
	if (base_budget > active_budget && base_budget - active_budget > NOW_PRESSURE_HEADROOM_BYTES) {
		return active_budget + NOW_PRESSURE_HEADROOM_BYTES;
	}
	return std::max(active_budget, base_budget);
}

inline constexpr size_t Evict_Target_Bytes(size_t active_budget, size_t base_budget, size_t incoming, bool allow_base_budget)
{
	size_t const budget = (incoming != 0u && allow_base_budget) ? Now_Budget_Ceiling(active_budget, base_budget) : active_budget;
	return (budget > incoming) ? (budget - incoming) : 0u;
}

// Tier-scaled 3D model budget from MemStats::Effective_Card_Budget:
// 1,664 / 2,560 / 3,840 / 6,144 MB at 4K/1440p; 2,048 MB on 8 GB 1080p.
inline constexpr size_t Tier_Model_Vram_Budget(int64_t card_max_bytes, int screen_height_px)
{
	constexpr size_t MB = size_t(1) << 20;
	if (card_max_bytes <= 0) {
		return 2048u * MB;
	}
	size_t budget = 1664u * MB;
	if (card_max_bytes >= int64_t(19456) << 20) {
		budget = 6144u * MB;
	} else if (card_max_bytes >= int64_t(13824) << 20) {
		budget = 3840u * MB;
	} else if (card_max_bytes >= int64_t(9728) << 20) {
		budget = 2560u * MB;
	} else {
		budget = (screen_height_px > 0 && screen_height_px <= 1080) ? (2048u * MB) : (1664u * MB);
	}
	if (sizeof(void *) <= 4) {
		budget = std::min(budget, 2048u * MB);
	}
	return budget;
}

// Tier-scaled unseen speculative VRAM cap: 128 / 256 / 768 / 1,536 MB (256 MB on 8 GB <=1080p).
inline constexpr size_t Tier_Speculative_Budget(int64_t card_max_bytes, int screen_height_px)
{
	constexpr size_t MB = size_t(1) << 20;
	if (card_max_bytes <= 0) {
		return SPECULATIVE_BUDGET_BYTES;
	}
	if (card_max_bytes >= int64_t(19456) << 20) {
		return 1536u * MB;
	}
	if (card_max_bytes >= int64_t(13824) << 20) {
		return 768u * MB;
	}
	if (card_max_bytes >= int64_t(9728) << 20) {
		return 256u * MB;
	}
	return (screen_height_px > 0 && screen_height_px <= 1080) ? (256u * MB) : (128u * MB);
}

inline constexpr bool Compact_Aux_Maps_For_Budget(int64_t card_max_bytes)
{
	return card_max_bytes > 0 && card_max_bytes <= COMPACT_MAPS_BUDGET_BYTES;
}

inline constexpr bool Has_Large_Card_Budget(int64_t card_max_bytes)
{
	return card_max_bytes >= LARGE_CARD_BUDGET_BYTES;
}

inline constexpr bool Has_Spare_Room(size_t waiting, size_t spare_waiting_limit,
	size_t total_vram, size_t spare_headroom, size_t vram_budget,
	size_t speculative_unseen_bytes, size_t speculative_cap, bool card_pressure,
	size_t speculative_margin = 0u)
{
	return !card_pressure
		&& waiting < spare_waiting_limit
		&& total_vram + spare_headroom <= vram_budget
		&& speculative_unseen_bytes + speculative_margin < speculative_cap;
}

struct PressureState
{
	bool Active = false;
	size_t Limit = 0u;
	size_t ReleasedInFlight = 0u;
	unsigned LastAdjustPicture = 0u;
	unsigned LastBelowHighPicture = 0u;
	unsigned LastReleasePicture = 0u;
	int64_t LastCardUsed = 0;
};

inline void Note_Pressure_Release(PressureState & state, unsigned picture, size_t bytes)
{
	if (state.Active && bytes != 0u) {
		state.ReleasedInFlight += bytes;
		state.LastReleasePicture = picture;
	}
}

inline int64_t Low_Free_Watermark(int64_t card_max)
{
	return std::max(CARD_FREE_MIN_BYTES, card_max / 8);
}

inline int64_t High_Free_Watermark(int64_t card_max)
{
	int64_t const low = Low_Free_Watermark(card_max);
	return low + std::max(CARD_HYSTERESIS_MIN_BYTES, low / 2);
}

// Adjusts the model VRAM budget when the card has less than an eighth (at least 512 MB) free,
// with settled growth bounded to current_models + (free - low)/2 and a sustained high-free hold
// before clearing Active (and re-enabling SPARE loads), so heap-sized target steps cannot oscillate.
inline size_t Update_Pressure_Budget(PressureState & state, unsigned picture,
	int64_t card_max, int64_t card_used, size_t base_budget, size_t current_models_bytes)
{
	if (card_max <= 0 || card_used < 0) {
		state.Active = false;
		state.Limit = 0u;
		state.ReleasedInFlight = 0u;
		state.LastBelowHighPicture = picture;
		return base_budget;
	}
	int64_t const free_bytes = std::max<int64_t>(0, card_max - card_used);
	int64_t const low_free = Low_Free_Watermark(card_max);
	int64_t const high_free = High_Free_Watermark(card_max);
	int64_t const gap = high_free - low_free;

	if (free_bytes < high_free) {
		state.LastBelowHighPicture = picture;
	}

	// Drain in-flight release credit only as card_used actually falls (ignore upward heap steps), or once D3D12 retirement has settled.
	if (card_used < state.LastCardUsed) {
		size_t const dropped = size_t(state.LastCardUsed - card_used);
		state.ReleasedInFlight = (state.ReleasedInFlight > dropped) ? (state.ReleasedInFlight - dropped) : 0u;
	}
	state.LastCardUsed = card_used;
	unsigned const release_ref = std::max(state.LastAdjustPicture, state.LastReleasePicture);
	if (picture >= release_ref && picture - release_ref >= PRESSURE_RESET_RELEASE_FRAMES) {
		state.ReleasedInFlight = 0u;
	}

	if (!state.Active) {
		if (free_bytes >= low_free) {
			return base_budget;
		}
		int64_t const deficit = (low_free + gap / 2) - free_bytes;
		int64_t const target = int64_t(current_models_bytes) - deficit;
		state.Active = true;
		state.Limit = size_t(std::clamp<int64_t>(target, int64_t(MIN_PRESSURE_BUDGET_BYTES), int64_t(base_budget)));
		state.LastAdjustPicture = picture;
		state.LastBelowHighPicture = picture;
		state.LastReleasePicture = picture;
		state.LastCardUsed = card_used;
		state.ReleasedInFlight = 0u;
		return state.Limit;
	}

	if (free_bytes >= high_free) {
		if (picture >= state.LastBelowHighPicture && picture - state.LastBelowHighPicture >= PRESSURE_RELEASE_FRAMES) {
			state.Active = false;
			state.Limit = 0u;
			state.ReleasedInFlight = 0u;
			return base_budget;
		}
		if (picture >= state.LastAdjustPicture && picture - state.LastAdjustPicture >= PRESSURE_SETTLE_FRAMES) {
			int64_t const headroom = (free_bytes - low_free) / 2;
			size_t const grown = size_t(std::clamp<int64_t>(int64_t(current_models_bytes) + headroom,
				int64_t(MIN_PRESSURE_BUDGET_BYTES), int64_t(base_budget)));
			state.Limit = grown;
			state.LastAdjustPicture = picture;
		}
		return std::min(state.Limit, base_budget);
	}

	if (free_bytes < low_free && picture >= state.LastAdjustPicture && picture - state.LastAdjustPicture >= PRESSURE_SETTLE_FRAMES) {
		int64_t const effective_free = free_bytes + int64_t(state.ReleasedInFlight);
		if (effective_free < low_free) {
			int64_t const deficit = (low_free + gap / 2) - effective_free;
			int64_t const target = int64_t(current_models_bytes) - deficit;
			size_t const next = size_t(std::clamp<int64_t>(target, int64_t(MIN_PRESSURE_BUDGET_BYTES), int64_t(base_budget)));
			if (next < state.Limit) {
				state.Limit = next;
			}
			state.LastAdjustPicture = picture;
			state.LastCardUsed = card_used;
		}
	}
	return std::min(state.Limit, base_budget);
}

}	// namespace GpuMeshCache
