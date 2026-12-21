#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Pure mission-scoped beacon policy, UTF-8 checks, rate limiter, and convergent store (#467).
namespace BeaconPolicy {

struct Config {
	bool EnableNetwork = false;
	bool EnableSkirmish = false;
	int MaxPerOwner = 16;
	int MaxPerMatch = 128;
	std::size_t MaxLabelUtf8Bytes = 127;
	int RatePerSecond = 4;
	int BurstCapacity = 8;
};

enum class MatchKind {
	Campaign,
	Skirmish,
	Network
};

enum class ViewerRole {
	Player,
	Observer,
	Coach
};

enum class OpKind {
	Place,
	Edit,
	Delete
};

enum class OpResult {
	Applied,
	IgnoredDuplicate,
	IgnoredStaleSeq,
	RejectedDisabled,
	RejectedStaleMission,
	RejectedUnauthorized,
	RejectedInvalidCell,
	RejectedInvalidLabel,
	RejectedRateLimited,
	RejectedMatchCap,
	RejectedUnknownOwner
};

struct BeaconOp {
	uint64_t MissionEpoch = 0;
	OpKind Kind = OpKind::Place;
	int SenderOwner = -1;
	ViewerRole SenderRole = ViewerRole::Player;
	int TargetOwner = -1;
	uint64_t MarkerId = 0;
	uint64_t Sequence = 0;
	int CellX = 0;
	int CellY = 0;
	int64_t TimestampMs = 0;
	std::string Label;
};

struct MarkerRecord {
	int OwnerId = -1;
	uint64_t MarkerId = 0;
	uint64_t Sequence = 0;
	uint64_t PlacedOrder = 0;
	int CellX = 0;
	int CellY = 0;
	std::string Label;
};

inline bool Is_Enabled(Config const & cfg, MatchKind kind)
{
	switch (kind) {
		case MatchKind::Campaign:
			return(false);
		case MatchKind::Skirmish:
			return(cfg.EnableSkirmish);
		case MatchKind::Network:
			return(cfg.EnableNetwork);
	}
	return(false);
}

inline bool Validate_Utf8(std::string_view text)
{
	std::size_t i = 0;
	while (i < text.size()) {
		unsigned char const b0 = static_cast<unsigned char>(text[i]);
		if (b0 < 0x80u) {
			if (b0 < 0x20u || b0 == 0x7Fu) {
				return(false);
			}
			++i;
			continue;
		}
		if ((b0 & 0xE0u) == 0xC0u) {
			if (i + 1 >= text.size()) {
				return(false);
			}
			unsigned char const b1 = static_cast<unsigned char>(text[i + 1]);
			if ((b1 & 0xC0u) != 0x80u) {
				return(false);
			}
			uint32_t const cp = ((b0 & 0x1Fu) << 6) | (b1 & 0x3Fu);
			if (cp < 0x80u) {
				return(false);
			}
			i += 2;
			continue;
		}
		if ((b0 & 0xF0u) == 0xE0u) {
			if (i + 2 >= text.size()) {
				return(false);
			}
			unsigned char const b1 = static_cast<unsigned char>(text[i + 1]);
			unsigned char const b2 = static_cast<unsigned char>(text[i + 2]);
			if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u) {
				return(false);
			}
			uint32_t const cp = ((b0 & 0x0Fu) << 12) | ((b1 & 0x3Fu) << 6) | (b2 & 0x3Fu);
			if (cp < 0x800u || (cp >= 0xD800u && cp <= 0xDFFFu)) {
				return(false);
			}
			i += 3;
			continue;
		}
		if ((b0 & 0xF8u) == 0xF0u) {
			if (i + 3 >= text.size()) {
				return(false);
			}
			unsigned char const b1 = static_cast<unsigned char>(text[i + 1]);
			unsigned char const b2 = static_cast<unsigned char>(text[i + 2]);
			unsigned char const b3 = static_cast<unsigned char>(text[i + 3]);
			if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u || (b3 & 0xC0u) != 0x80u) {
				return(false);
			}
			uint32_t const cp = ((b0 & 0x07u) << 18) | ((b1 & 0x3Fu) << 12) | ((b2 & 0x3Fu) << 6) | (b3 & 0x3Fu);
			if (cp < 0x10000u || cp > 0x10FFFFu) {
				return(false);
			}
			i += 4;
			continue;
		}
		return(false);
	}
	return(true);
}

inline bool Validate_Label(std::string_view label, std::size_t max_bytes)
{
	if (label.size() > max_bytes) {
		return(false);
	}
	return(Validate_Utf8(label));
}

inline bool Audience_May_See(ViewerRole role, int owner_id, int viewer_id, bool mutual_ally, bool owner_active)
{
	if (!owner_active || owner_id < 0) {
		return(false);
	}
	if (role == ViewerRole::Observer) {
		return(true);
	}
	if (owner_id == viewer_id) {
		return(true);
	}
	if (role == ViewerRole::Coach) {
		return(mutual_ally);
	}
	return(mutual_ally);
}

inline bool Audience_May_Mutate(ViewerRole role, int owner_id, int actor_id, bool actor_active)
{
	if (!actor_active || owner_id < 0) {
		return(false);
	}
	return(role == ViewerRole::Player && owner_id == actor_id);
}

// Integer-scaled token bucket (1000 units per token) for exact deterministic rate limiting.
class TokenBucket {
public:
	TokenBucket(int rate_per_second = 4, int burst_capacity = 8) :
		RatePerSecond(std::max(0, rate_per_second)),
		BurstUnits(static_cast<int64_t>(std::max(0, burst_capacity)) * 1000),
		TokensUnits(static_cast<int64_t>(std::max(0, burst_capacity)) * 1000),
		Initialized(false),
		LastMs(0)
	{
	}

	bool Consume(int64_t now_ms)
	{
		if (!Initialized) {
			Initialized = true;
			LastMs = now_ms;
		} else if (now_ms > LastMs) {
			int64_t const elapsed = now_ms - LastMs;
			int64_t const refill = elapsed * static_cast<int64_t>(RatePerSecond);
			TokensUnits = std::min(BurstUnits, TokensUnits + refill);
			LastMs = now_ms;
		}
		if (TokensUnits < 1000) {
			return(false);
		}
		TokensUnits -= 1000;
		return(true);
	}

private:
	int RatePerSecond;
	int64_t BurstUnits;
	int64_t TokensUnits;
	bool Initialized;
	int64_t LastMs;
};

class MissionBeaconStore {
public:
	struct MarkerKey {
		int OwnerId = -1;
		uint64_t MarkerId = 0;

		bool operator<(MarkerKey const & other) const
		{
			if (OwnerId != other.OwnerId) {
				return(OwnerId < other.OwnerId);
			}
			return(MarkerId < other.MarkerId);
		}
	};

	struct MarkerState {
		bool Deleted = false;
		bool HasPlacement = false;
		bool Live = false;
		uint64_t MaxSeq = 0;
		uint64_t PlacedSeq = 0;
		uint64_t PlacedOrder = 0;
		uint64_t EditSeq = 0;
		int CellX = 0;
		int CellY = 0;
		std::string Label;
	};

	MissionBeaconStore(Config cfg, MatchKind kind, int map_w, int map_h) :
		Cfg(cfg),
		Kind(kind),
		MapW(std::max(0, map_w)),
		MapH(std::max(0, map_h)),
		Epoch(1),
		NextOrder(1)
	{
	}

	uint64_t Mission_Epoch(void) const { return(Epoch); }

	void Reset_Mission(void)
	{
		Markers.clear();
		Buckets.clear();
		++Epoch;
		NextOrder = 1;
	}

	void Set_Owner_Active(int owner_id, bool active)
	{
		if (owner_id < 0) {
			return;
		}
		ActiveOwners[owner_id] = active;
		if (!active) {
			Remove_Owner_Markers(owner_id);
		}
	}

	void Remove_Owner_Markers(int owner_id)
	{
		for (auto it = Markers.begin(); it != Markers.end();) {
			if (it->first.OwnerId == owner_id) {
				it = Markers.erase(it);
			} else {
				++it;
			}
		}
		Buckets.erase(owner_id);
	}

	std::size_t Live_Count(void) const
	{
		std::size_t count = 0;
		for (auto const & kv : Markers) {
			if (kv.second.Live) {
				++count;
			}
		}
		return(count);
	}

	std::size_t Live_Count_For_Owner(int owner_id) const
	{
		std::size_t count = 0;
		for (auto const & kv : Markers) {
			if (kv.first.OwnerId == owner_id && kv.second.Live) {
				++count;
			}
		}
		return(count);
	}

	OpResult Apply(BeaconOp const & op)
	{
		if (!Is_Enabled(Cfg, Kind)) {
			return(OpResult::RejectedDisabled);
		}
		if (op.MissionEpoch != Epoch) {
			return(OpResult::RejectedStaleMission);
		}
		auto active_it = ActiveOwners.find(op.SenderOwner);
		bool const sender_active = (active_it != ActiveOwners.end() && active_it->second);
		if (op.SenderOwner < 0 || op.TargetOwner < 0) {
			return(OpResult::RejectedUnknownOwner);
		}
		if (!Audience_May_Mutate(op.SenderRole, op.TargetOwner, op.SenderOwner, sender_active)) {
			return(OpResult::RejectedUnauthorized);
		}
		if (op.Kind == OpKind::Place) {
			if (op.CellX < 0 || op.CellX >= MapW || op.CellY < 0 || op.CellY >= MapH) {
				return(OpResult::RejectedInvalidCell);
			}
		}
		if (op.Kind == OpKind::Place || op.Kind == OpKind::Edit) {
			if (!Validate_Label(op.Label, Cfg.MaxLabelUtf8Bytes)) {
				return(OpResult::RejectedInvalidLabel);
			}
		}

		MarkerKey const key{op.TargetOwner, op.MarkerId};
		auto existing = Markers.find(key);
		if (existing != Markers.end()) {
			MarkerState const & st = existing->second;
			if (op.Kind == OpKind::Delete && st.Deleted && op.Sequence <= st.MaxSeq) {
				return(OpResult::IgnoredDuplicate);
			}
			if (op.Kind == OpKind::Place && st.HasPlacement && op.Sequence == st.PlacedSeq) {
				return(OpResult::IgnoredDuplicate);
			}
			if (op.Kind == OpKind::Edit && op.Sequence <= st.EditSeq) {
				return(OpResult::IgnoredDuplicate);
			}
			if (st.Deleted && op.Kind != OpKind::Delete) {
				return(OpResult::IgnoredStaleSeq);
			}
		}

		auto bucket_it = Buckets.find(op.SenderOwner);
		if (bucket_it == Buckets.end()) {
			bucket_it = Buckets.emplace(op.SenderOwner, TokenBucket(Cfg.RatePerSecond, Cfg.BurstCapacity)).first;
		}
		if (!bucket_it->second.Consume(op.TimestampMs)) {
			return(OpResult::RejectedRateLimited);
		}

		MarkerState & state = Markers[key];
		if (op.Kind == OpKind::Delete) {
			state.Deleted = true;
			state.Live = false;
			if (op.Sequence > state.MaxSeq) {
				state.MaxSeq = op.Sequence;
			}
			return(OpResult::Applied);
		}

		if (op.Kind == OpKind::Place) {
			if (state.Deleted) {
				return(OpResult::IgnoredStaleSeq);
			}
			if (!state.Live) {
				int const owner_cap = std::max(0, Cfg.MaxPerOwner);
				int const match_cap = std::max(0, Cfg.MaxPerMatch);
				if (owner_cap <= 0 || match_cap <= 0) {
					return(OpResult::RejectedMatchCap);
				}
				if (static_cast<int>(Live_Count_For_Owner(op.TargetOwner)) >= owner_cap) {
					Evict_Oldest_For_Owner(op.TargetOwner);
				} else if (static_cast<int>(Live_Count()) >= match_cap) {
					return(OpResult::RejectedMatchCap);
				}
			}
			state.HasPlacement = true;
			state.Live = true;
			state.PlacedSeq = op.Sequence;
			state.PlacedOrder = NextOrder++;
			state.CellX = op.CellX;
			state.CellY = op.CellY;
			if (op.Sequence > state.EditSeq) {
				state.Label = op.Label;
			}
			if (op.Sequence > state.MaxSeq) {
				state.MaxSeq = op.Sequence;
			}
			return(OpResult::Applied);
		}

		// OpKind::Edit: record highest sequence label even if placement arrives later.
		if (state.Deleted) {
			return(OpResult::IgnoredStaleSeq);
		}
		if (op.Sequence > state.EditSeq) {
			state.EditSeq = op.Sequence;
			state.Label = op.Label;
			if (op.Sequence > state.MaxSeq) {
				state.MaxSeq = op.Sequence;
			}
			return(OpResult::Applied);
		}
		return(OpResult::IgnoredStaleSeq);
	}

	template<class MutualAllyFn>
	std::vector<MarkerRecord> Visible_Markers_For(ViewerRole role, int viewer_id, MutualAllyFn && is_mutual_ally) const
	{
		std::vector<MarkerRecord> out;
		if (!Is_Enabled(Cfg, Kind)) {
			return(out);
		}
		for (auto const & kv : Markers) {
			MarkerKey const & key = kv.first;
			MarkerState const & st = kv.second;
			if (!st.Live) {
				continue;
			}
			auto active_it = ActiveOwners.find(key.OwnerId);
			bool const owner_active = (active_it != ActiveOwners.end() && active_it->second);
			bool const ally = (key.OwnerId == viewer_id) ? true : is_mutual_ally(key.OwnerId, viewer_id);
			if (!Audience_May_See(role, key.OwnerId, viewer_id, ally, owner_active)) {
				continue;
			}
			out.push_back(MarkerRecord{key.OwnerId, key.MarkerId, st.MaxSeq, st.PlacedOrder, st.CellX, st.CellY, st.Label});
		}
		return(out);
	}

private:
	void Evict_Oldest_For_Owner(int owner_id)
	{
		auto oldest = Markers.end();
		for (auto it = Markers.begin(); it != Markers.end(); ++it) {
			if (it->first.OwnerId != owner_id || !it->second.Live) {
				continue;
			}
			if (oldest == Markers.end() ||
				it->second.PlacedOrder < oldest->second.PlacedOrder ||
				(it->second.PlacedOrder == oldest->second.PlacedOrder && it->first.MarkerId < oldest->first.MarkerId)) {
				oldest = it;
			}
		}
		if (oldest != Markers.end()) {
			oldest->second.Live = false;
			oldest->second.Deleted = true;
		}
	}

	Config Cfg;
	MatchKind Kind;
	int MapW;
	int MapH;
	uint64_t Epoch;
	uint64_t NextOrder;
	std::map<MarkerKey, MarkerState> Markers;
	std::map<int, bool> ActiveOwners;
	std::map<int, TokenBucket> Buckets;
};

}
