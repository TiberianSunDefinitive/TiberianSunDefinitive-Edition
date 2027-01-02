/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "streamsched.h"

#include <algorithm>
#include <cmath>

namespace StreamSched
{

CameraSnapshot CameraTracker::Update(double now_sec, int tac_x, int tac_y, int drawn_w, int drawn_h,
	int screen_w, int screen_h, float zoom, float zoom_target)
{
	Cur.DrawnView = ViewRect{ tac_x, tac_y, drawn_w, drawn_h };
	Cur.Unzoomed1xView = Compute_Unzoomed_1x_Rect(tac_x, tac_y, drawn_w, drawn_h, screen_w, screen_h);
	Cur.Zoom = std::max(1.0f, zoom);
	Cur.ZoomTarget = std::max(1.0f, zoom_target);
	Cur.ScreenWidth = screen_w;
	Cur.ScreenHeight = screen_h;
	Cur.NowSec = now_sec;
	Cur.JumpedThisFrame = false;
	Cur.ReversedThisFrame = false;

	int const cx = Cur.Unzoomed1xView.Center_X();
	int const cy = Cur.Unzoomed1xView.Center_Y();

	if (!HasPrev || now_sec < PrevSec) {
		HasPrev = true;
		PrevCenterX = cx;
		PrevCenterY = cy;
		PrevSec = now_sec;
		Cur.VelX = 0.0f;
		Cur.VelY = 0.0f;
		Cur.SpeedPxPerSec = 0.0f;
		return Cur;
	}

	double const dt = now_sec - PrevSec;
	float const dx = float(cx - PrevCenterX);
	float const dy = float(cy - PrevCenterY);
	PrevCenterX = cx;
	PrevCenterY = cy;
	PrevSec = now_sec;

	int const ref_w = std::max(Cur.Unzoomed1xView.Width, 1);
	int const ref_h = std::max(Cur.Unzoomed1xView.Height, 1);
	float const jump_x = std::fabs(dx) / float(ref_w);
	float const jump_y = std::fabs(dy) / float(ref_h);
	if (std::max(jump_x, jump_y) >= 0.85f) {
		Cur.Epoch++;
		Cur.JumpedThisFrame = true;
		Cur.VelX = 0.0f;
		Cur.VelY = 0.0f;
		Cur.SpeedPxPerSec = 0.0f;
		return Cur;
	}

	if (dt <= 1.0e-5) {
		return Cur;
	}

	if (dt > 0.5) {
		// Pause / hitch: decay stale velocity without falsely signaling a jump.
		Cur.VelX = 0.0f;
		Cur.VelY = 0.0f;
		Cur.SpeedPxPerSec = 0.0f;
		return Cur;
	}

	float const inst_vx = dx / float(dt);
	float const inst_vy = dy / float(dt);
	float const inst_speed = std::hypot(inst_vx, inst_vy);

	// Velocity reversal detection: if moving briskly and direction opposes smoothed velocity, advance CameraEpoch.
	if (Cur.SpeedPxPerSec >= 200.0f && inst_speed >= 200.0f) {
		float const dot = Cur.VelX * inst_vx + Cur.VelY * inst_vy;
		float const cos_angle = dot / (Cur.SpeedPxPerSec * inst_speed);
		if (cos_angle < -0.35f) {
			Cur.Epoch++;
			Cur.ReversedThisFrame = true;
			Cur.VelX = inst_vx;
			Cur.VelY = inst_vy;
			Cur.SpeedPxPerSec = inst_speed;
			return Cur;
		}
	}

	// Exponential smoothing with ~80 ms time constant.
	float const alpha = 1.0f - std::exp(float(-dt / 0.08));
	Cur.VelX += (inst_vx - Cur.VelX) * alpha;
	Cur.VelY += (inst_vy - Cur.VelY) * alpha;
	Cur.SpeedPxPerSec = std::hypot(Cur.VelX, Cur.VelY);
	if (Cur.SpeedPxPerSec < 8.0f) {
		Cur.VelX = 0.0f;
		Cur.VelY = 0.0f;
		Cur.SpeedPxPerSec = 0.0f;
	}
	return Cur;
}

void CameraTracker::Force_Jump(void)
{
	Cur.Epoch++;
	Cur.JumpedThisFrame = true;
	Cur.VelX = 0.0f;
	Cur.VelY = 0.0f;
	Cur.SpeedPxPerSec = 0.0f;
}

void CameraTracker::Reset(void)
{
	uint64_t const next_epoch = Cur.Epoch + 1u;
	Cur = CameraSnapshot{};
	Cur.Epoch = next_epoch;
	HasPrev = false;
	PrevCenterX = 0;
	PrevCenterY = 0;
	PrevSec = 0.0;
}

bool HoverDebouncer::Update(uint64_t target_key, bool active, double now_sec, double debounce_sec)
{
	TriggeredThisCall = false;
	if (!active || target_key == 0u) {
		Reset();
		return false;
	}
	if (!Engaged || ActiveKey != target_key || now_sec < StartedSec) {
		ActiveKey = target_key;
		StartedSec = now_sec;
		Engaged = true;
		Ready = false;
		if (debounce_sec <= 0.0) {
			Ready = true;
			TriggeredThisCall = true;
		}
		return Ready;
	}
	if (!Ready && (now_sec - StartedSec) >= debounce_sec) {
		Ready = true;
		TriggeredThisCall = true;
	}
	return Ready;
}

void HoverDebouncer::Reset(void)
{
	ActiveKey = 0u;
	StartedSec = 0.0;
	Engaged = false;
	Ready = false;
	TriggeredThisCall = false;
}

Scheduler::Scheduler(void)
	: BandCaps{ 256u, 128u, 256u, 128u, 128u, 256u }
{
}

void Scheduler::Set_Band_Cap(Band band, size_t cap)
{
	size_t const idx = static_cast<size_t>(band);
	if (idx < BAND_COUNT) {
		BandCaps[idx] = std::max<size_t>(cap, 1u);
		auto & q = Queues[idx];
		if (q.size() > BandCaps[idx]) {
			std::sort(q.begin(), q.end(), Higher_In_Band);
			q.resize(BandCaps[idx]);
		}
	}
}

size_t Scheduler::Band_Cap(Band band) const
{
	size_t const idx = static_cast<size_t>(band);
	return (idx < BAND_COUNT) ? BandCaps[idx] : 0u;
}

void Scheduler::Set_Speculative_Cap(uint64_t bytes)
{
	SpeculativeCapBytes = bytes;
}

bool Scheduler::Can_Admit_Speculative(uint64_t est_bytes) const
{
	if (est_bytes > SpeculativeCapBytes) {
		return false;
	}
	return SpeculativeVramBytes <= SpeculativeCapBytes - est_bytes;
}

bool Scheduler::Reserve_Speculative(uint64_t bytes)
{
	if (!Can_Admit_Speculative(bytes)) {
		return false;
	}
	SpeculativeVramBytes += bytes;
	return true;
}

void Scheduler::Release_Speculative(uint64_t bytes)
{
	SpeculativeVramBytes -= std::min(SpeculativeVramBytes, bytes);
}

bool Scheduler::Higher_In_Band(Request const & a, Request const & b)
{
	if (a.Score != b.Score) {
		return a.Score < b.Score;
	}
	if (a.Priority == Band::P0_Visible && a.RequestedSec != b.RequestedSec) {
		return a.RequestedSec > b.RequestedSec;
	}
	if (a.EstVramBytes != b.EstVramBytes) {
		return a.EstVramBytes < b.EstVramBytes;
	}
	return a.Seq < b.Seq;
}

bool Scheduler::Enqueue(Request req)
{
	size_t const target_idx = static_cast<size_t>(req.Priority);
	if (target_idx >= BAND_COUNT) {
		return false;
	}
	if (req.CameraEpoch == 0u) {
		req.CameraEpoch = Tracker.Epoch();
	}
	if (req.Seq == 0u) {
		req.Seq = NextSeq++;
	}

	// Deduplicate across all bands for the same (Kind, Key).
	for (size_t b = 0u; b < BAND_COUNT; ++b) {
		auto & q = Queues[b];
		for (size_t i = 0u; i < q.size(); ++i) {
			if (q[i].Kind == req.Kind && q[i].Key == req.Key) {
				if (b < target_idx) {
					// Already queued in a strictly higher priority band: refresh metadata without demoting.
					q[i].CameraEpoch = std::max(q[i].CameraEpoch, req.CameraEpoch);
					q[i].Score = std::min(q[i].Score, req.Score);
					q[i].Flags |= req.Flags;
					return true;
				}
				if (b == target_idx) {
					q[i].CameraEpoch = std::max(q[i].CameraEpoch, req.CameraEpoch);
					q[i].Score = std::min(q[i].Score, req.Score);
					q[i].RequestedSec = std::max(q[i].RequestedSec, req.RequestedSec);
					q[i].Flags |= req.Flags;
					if (req.EstVramBytes > 0u) {
						q[i].EstVramBytes = req.EstVramBytes;
					}
					if (!req.Tag.empty()) {
						q[i].Tag = std::move(req.Tag);
					}
					return true;
				}
				// Promote from lower band b to higher band target_idx.
				req.Flags |= q[i].Flags;
				q[i] = std::move(q.back());
				q.pop_back();
				break;
			}
		}
	}

	auto & dst = Queues[target_idx];
	size_t const cap = BandCaps[target_idx];
	if (dst.size() >= cap) {
		// Replace the worst entry in THIS band only if the incoming request is strictly better.
		size_t worst = 0u;
		for (size_t i = 1u; i < dst.size(); ++i) {
			if (Higher_In_Band(dst[worst], dst[i])) {
				worst = i;
			}
		}
		if (!Higher_In_Band(req, dst[worst])) {
			return false;
		}
		dst[worst] = std::move(req);
		return true;
	}

	dst.push_back(std::move(req));
	return true;
}

bool Scheduler::Pop_From_Band(size_t band_idx, bool filter_kind, AssetKind kind, Request & out)
{
	auto & q = Queues[band_idx];
	if (q.empty()) {
		return false;
	}
	uint64_t const cur_epoch = Tracker.Epoch();
	bool const is_p0 = (band_idx == static_cast<size_t>(Band::P0_Visible));

	// Drop stale speculative requests in this band before picking the best candidate.
	if (!is_p0) {
		size_t write = 0u;
		for (size_t read = 0u; read < q.size(); ++read) {
			bool const persistent = (q[read].Flags & FLAG_PERSISTENT_INTENT) != 0u;
			if (!persistent && q[read].CameraEpoch < cur_epoch) {
				continue;
			}
			if (write != read) {
				q[write] = std::move(q[read]);
			}
			++write;
		}
		q.resize(write);
	}

	size_t best = q.size();
	for (size_t i = 0u; i < q.size(); ++i) {
		if (filter_kind && q[i].Kind != kind) {
			continue;
		}
		if (!is_p0 && !Can_Admit_Speculative(q[i].EstVramBytes)) {
			continue;
		}
		if (best == q.size() || Higher_In_Band(q[i], q[best])) {
			best = i;
		}
	}
	if (best == q.size()) {
		return false;
	}

	out = std::move(q[best]);
	q[best] = std::move(q.back());
	q.pop_back();
	if (!is_p0 && out.EstVramBytes > 0u) {
		SpeculativeVramBytes += out.EstVramBytes;
	}
	return true;
}

bool Scheduler::Pop_Next(AssetKind kind, Request & out)
{
	for (size_t b = 0u; b < BAND_COUNT; ++b) {
		if (Pop_From_Band(b, true, kind, out)) {
			return true;
		}
	}
	return false;
}

bool Scheduler::Pop_Next_Any(Request & out)
{
	for (size_t b = 0u; b < BAND_COUNT; ++b) {
		if (Pop_From_Band(b, false, AssetKind::Mesh, out)) {
			return true;
		}
	}
	return false;
}

bool Scheduler::Cancel_Request(AssetKind kind, uint64_t key)
{
	for (size_t b = 0u; b < BAND_COUNT; ++b) {
		auto & q = Queues[b];
		for (size_t i = 0u; i < q.size(); ++i) {
			if (q[i].Kind == kind && q[i].Key == key) {
				q[i] = std::move(q.back());
				q.pop_back();
				return true;
			}
		}
	}
	return false;
}

size_t Scheduler::Cancel_Stale_Speculative(uint64_t min_epoch)
{
	size_t canceled = 0u;
	for (size_t b = static_cast<size_t>(Band::P1_Imminent); b < BAND_COUNT; ++b) {
		auto & q = Queues[b];
		size_t write = 0u;
		for (size_t read = 0u; read < q.size(); ++read) {
			bool const persistent = (q[read].Flags & FLAG_PERSISTENT_INTENT) != 0u;
			if (!persistent && q[read].CameraEpoch < min_epoch) {
				++canceled;
				continue;
			}
			if (write != read) {
				q[write] = std::move(q[read]);
			}
			++write;
		}
		q.resize(write);
	}
	return canceled;
}

size_t Scheduler::Band_Size(Band band) const
{
	size_t const idx = static_cast<size_t>(band);
	return (idx < BAND_COUNT) ? Queues[idx].size() : 0u;
}

size_t Scheduler::Total_Queued(void) const
{
	size_t sum = 0u;
	for (auto const & q : Queues) {
		sum += q.size();
	}
	return sum;
}

size_t Scheduler::Total_Queued(AssetKind kind) const
{
	size_t sum = 0u;
	for (auto const & q : Queues) {
		for (Request const & r : q) {
			if (r.Kind == kind) {
				++sum;
			}
		}
	}
	return sum;
}

CameraSnapshot Scheduler::Update_Camera(double now_sec, int tac_x, int tac_y, int drawn_w, int drawn_h,
	int screen_w, int screen_h, float zoom, float zoom_target)
{
	uint64_t const prev_epoch = Tracker.Epoch();
	CameraSnapshot const snap = Tracker.Update(now_sec, tac_x, tac_y, drawn_w, drawn_h, screen_w, screen_h, zoom, zoom_target);
	if (snap.Epoch > prev_epoch) {
		Cancel_Stale_Speculative(snap.Epoch);
	}
	Prune_Expired_Intents(now_sec);
	return snap;
}

void Scheduler::Notify_Camera_Jump(void)
{
	Tracker.Force_Jump();
	Cancel_Stale_Speculative(Tracker.Epoch());
}

void Scheduler::Note_Focus_Intent(uint64_t id, int world_x, int world_y, Band priority, double now_sec, double ttl_sec)
{
	double const expire = now_sec + std::max(0.0, ttl_sec);
	for (FocusIntent & f : FocusList) {
		if (f.Id == id) {
			f.WorldX = world_x;
			f.WorldY = world_y;
			if (static_cast<uint8_t>(priority) < static_cast<uint8_t>(f.Priority)) {
				f.Priority = priority;
			}
			f.ExpireSec = std::max(f.ExpireSec, expire);
			return;
		}
	}
	if (FocusList.size() >= 16u) {
		// Evict earliest-expiring entry.
		auto oldest = std::min_element(FocusList.begin(), FocusList.end(),
			[](FocusIntent const & a, FocusIntent const & b) { return a.ExpireSec < b.ExpireSec; });
		*oldest = FocusIntent{ id, world_x, world_y, priority, expire };
		return;
	}
	FocusList.push_back(FocusIntent{ id, world_x, world_y, priority, expire });
}

void Scheduler::Note_Type_Intent(IntentDomain domain, int32_t type_index, std::string const & name,
	Band priority, double now_sec, double ttl_sec)
{
	double const expire = now_sec + std::max(0.0, ttl_sec);
	for (TypeIntent & t : TypeList) {
		if (t.Domain == domain && t.TypeIndex == type_index && t.Name == name) {
			if (static_cast<uint8_t>(priority) < static_cast<uint8_t>(t.Priority)) {
				t.Priority = priority;
			}
			t.ExpireSec = std::max(t.ExpireSec, expire);
			return;
		}
	}
	if (TypeList.size() >= 32u) {
		auto oldest = std::min_element(TypeList.begin(), TypeList.end(),
			[](TypeIntent const & a, TypeIntent const & b) { return a.ExpireSec < b.ExpireSec; });
		*oldest = TypeIntent{ domain, type_index, name, priority, expire };
		return;
	}
	TypeList.push_back(TypeIntent{ domain, type_index, name, priority, expire });
}

void Scheduler::Prune_Expired_Intents(double now_sec)
{
	FocusList.erase(std::remove_if(FocusList.begin(), FocusList.end(),
		[now_sec](FocusIntent const & f) { return f.ExpireSec <= now_sec; }), FocusList.end());
	TypeList.erase(std::remove_if(TypeList.begin(), TypeList.end(),
		[now_sec](TypeIntent const & t) { return t.ExpireSec <= now_sec; }), TypeList.end());
}

void Scheduler::Reset(void)
{
	for (auto & q : Queues) {
		q.clear();
	}
	SpeculativeVramBytes = 0u;
	Tracker.Reset();
	SidebarHover.Reset();
	MinimapHover.Reset();
	FocusList.clear();
	TypeList.clear();
	WinterPrewarmActive = false;
}

Scheduler & Global(void)
{
	static Scheduler s_global;
	return s_global;
}

}	// namespace StreamSched
