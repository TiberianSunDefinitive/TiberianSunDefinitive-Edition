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
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

/*
 * Engine-free, presentation-only predictive asset streaming scheduler.
 * Zero simulation dependencies, zero wall-clock calls, zero pointer-keyed maps,
 * zero threads/atomics (0 simlint hits). All callers pass timestamps from the
 * main thread and never mutate gameplay state or touch Sim_Random_Pick.
 *
 * Shared across:
 *   - 3D meshes (gpumesh / building3d / vehicle3d / terrain / bridge3d)
 *   - 2D base terrain & water tiles (gputerrain)
 *   - 3D neon sign sheets (signsheet)
 */
namespace StreamSched
{
	enum class CardTier : uint8_t
	{
		Tier8GB = 0,
		Tier12GB = 1,
		Tier16GB = 2,
		Tier24GB = 3
	};

	enum class Band : uint8_t
	{
		P0_Visible = 0,		// Visible / Wreck / active build-up NOW loads (never blocked by speculative cap).
		P1_Imminent = 1,	// 0-1.5 s velocity cone, Manual_Place cursor, firing SUPER_*, incoming dropship, winter flip.
		P2_Ring = 2,		// Velocity-biased 1x unzoomed viewport + look-ahead ring.
		P3_Intent = 3,		// Debounced UI/minimap hover (>=160 ms), bookmarks, Spacebar, Home, production queue, DropshipLoadouts.
		P4_Variant = 4,		// Damage stages, rubble, BlossomTypes, secondary winter variants.
		P5_Idle = 5,		// Idle background sweep of far map assets.
		Count = 6
	};

	enum class AssetKind : uint8_t
	{
		Mesh = 0,
		Terrain = 1,
		Sign = 2,
		Count = 3
	};

	enum class IntentDomain : uint8_t
	{
		Building = 0,
		Unit = 1,
		Infantry = 2,
		Aircraft = 3,
		SuperWeapon = 4,
		Dropship = 5
	};

	inline constexpr uint32_t FLAG_NONE = 0u;
	inline constexpr uint32_t FLAG_PERSISTENT_INTENT = 1u << 0;	// Survives CameraEpoch jumps (production, dropship, bookmarks).

	inline constexpr double DEFAULT_HOVER_DEBOUNCE_SEC = 0.16;	// 160 ms (within 150-180 ms spec).
	inline constexpr float DEFAULT_IMMINENT_HORIZON_SEC = 1.5f;
	inline constexpr float DEFAULT_VELOCITY_LEAD_SEC = 0.75f;
	inline constexpr float WINTER_PREWARM_SNOW_THRESHOLD = 0.18f;
	inline constexpr int WINTER_PREWARM_SIM_SNOW_THRESHOLD = 200;

	inline constexpr uint64_t MiB(uint64_t n) { return n << 20; }

	// Classifies an effective GPU budget (from MemStats::Effective_Card_Budget) into the 4 memory tiers.
	// Handles both DXGI budgets (7168 / 11264 / 15360 / ~22000 MiB) and nominal VRAM sizes (8 / 12 / 16 / 24 GiB).
	inline CardTier Classify_Card_Tier(uint64_t effective_budget_bytes)
	{
		if (effective_budget_bytes >= MiB(19456)) {
			return CardTier::Tier24GB;
		}
		if (effective_budget_bytes >= MiB(13824)) {
			return CardTier::Tier16GB;
		}
		if (effective_budget_bytes >= MiB(9728)) {
			return CardTier::Tier12GB;
		}
		return CardTier::Tier8GB;
	}

	// Pre-dispatch speculative VRAM budget: 128 / 256 / 768 / 1,536 MiB by tier; 8 GB at <=1080p gets 256 MiB.
	inline uint64_t Speculative_Vram_Budget_Bytes(uint64_t effective_budget_bytes, int screen_height_px)
	{
		switch (Classify_Card_Tier(effective_budget_bytes)) {
			case CardTier::Tier8GB:
				return (screen_height_px > 0 && screen_height_px <= 1080) ? MiB(256) : MiB(128);
			case CardTier::Tier12GB:
				return MiB(256);
			case CardTier::Tier16GB:
				return MiB(768);
			case CardTier::Tier24GB:
				return MiB(1536);
		}
		return MiB(128);
	}

	// Tier-scaled SignSheet kept VRAM budget: 128 / 192 / 256 / 384 MiB.
	inline uint64_t SignSheet_Kept_Bytes(uint64_t effective_budget_bytes)
	{
		switch (Classify_Card_Tier(effective_budget_bytes)) {
			case CardTier::Tier8GB:  return MiB(128);
			case CardTier::Tier12GB: return MiB(192);
			case CardTier::Tier16GB: return MiB(256);
			case CardTier::Tier24GB: return MiB(384);
		}
		return MiB(128);
	}

	// Tier-scaled SignSheet wall-clock idle eviction window: 6 / 10 / 20 / 60 seconds.
	inline double SignSheet_Idle_Evict_Sec(uint64_t effective_budget_bytes)
	{
		switch (Classify_Card_Tier(effective_budget_bytes)) {
			case CardTier::Tier8GB:  return 6.0;
			case CardTier::Tier12GB: return 10.0;
			case CardTier::Tier16GB: return 20.0;
			case CardTier::Tier24GB: return 60.0;
		}
		return 6.0;
	}

	// Tier-scaled 3D model budget: 1,664 / 2,560 / 3,840 / 6,144 MiB at 4K/1440p; 2,048 MiB on 8 GB 1080p.
	inline uint64_t Mesh_Vram_Budget_Bytes(uint64_t effective_budget_bytes, int screen_height_px)
	{
		switch (Classify_Card_Tier(effective_budget_bytes)) {
			case CardTier::Tier8GB:
				return (screen_height_px > 0 && screen_height_px <= 1080) ? MiB(2048) : MiB(1664);
			case CardTier::Tier12GB:
				return MiB(2560);
			case CardTier::Tier16GB:
				return MiB(3840);
			case CardTier::Tier24GB:
				return MiB(6144);
		}
		return MiB(1664);
	}

	// Recommended target 3D mesh texture mip dimension for current/target zoom and display height.
	inline int Target_Mesh_Mip_Dim(float zoom, int screen_height_px, float obj_screen_px = 0.0f)
	{
		float const z = std::max(1.0f, zoom);
		bool const hi_res = (screen_height_px >= 1440);
		if (obj_screen_px > 0.0f) {
			float const desired = obj_screen_px * (hi_res ? 1.5f : 1.0f);
			if (desired <= 256.0f && z <= 1.25f) return 256;
			if (desired <= 512.0f) return 512;
			if (desired <= 1024.0f) return 1024;
			return 2048;
		}
		if (z >= 2.25f) return 2048;
		if (z >= 1.25f) return hi_res ? 2048 : 1024;
		return hi_res ? 1024 : 512;
	}

	inline bool Should_Prewarm_Winter(float snow_cover, int sim_snow)
	{
		return (snow_cover >= WINTER_PREWARM_SNOW_THRESHOLD) || (sim_snow >= WINTER_PREWARM_SIM_SNOW_THRESHOLD);
	}

	struct ViewRect
	{
		int X = 0;
		int Y = 0;
		int Width = 0;
		int Height = 0;

		bool Valid(void) const { return Width > 0 && Height > 0; }
		int Center_X(void) const { return X + Width / 2; }
		int Center_Y(void) const { return Y + Height / 2; }
	};

	// Expands a potentially zoomed (4x-shrunk) TacticalRect around its exact center back to the full 1x unzoomed world rect.
	inline ViewRect Compute_Unzoomed_1x_Rect(int tac_x, int tac_y, int drawn_w, int drawn_h, int screen_w, int screen_h)
	{
		int const w = std::max(drawn_w, screen_w);
		int const h = std::max(drawn_h, screen_h);
		int const x = tac_x + (drawn_w - w) / 2;
		int const y = tac_y + (drawn_h - h) / 2;
		return ViewRect{ x, y, w, h };
	}

	// Screens a world-pixel point lies outside `rect` (0 when inside).
	inline float Screens_Away(int world_x, int world_y, ViewRect const & rect)
	{
		int const w = std::max(rect.Width, 1);
		int const h = std::max(rect.Height, 1);
		int const lx = world_x - rect.X;
		int const ly = world_y - rect.Y;
		int const dx = std::max({ -lx, lx - w, 0 });
		int const dy = std::max({ -ly, ly - h, 0 });
		return std::max(float(dx) / float(w), float(dy) / float(h));
	}

	struct CameraSnapshot
	{
		ViewRect DrawnView;
		ViewRect Unzoomed1xView;
		float Zoom = 1.0f;
		float ZoomTarget = 1.0f;
		float VelX = 0.0f;			// Smoothed velocity in 1x map pixels per second.
		float VelY = 0.0f;
		float SpeedPxPerSec = 0.0f;
		double NowSec = 0.0;
		uint64_t Epoch = 1u;
		int ScreenWidth = 0;
		int ScreenHeight = 0;
		bool JumpedThisFrame = false;
		bool ReversedThisFrame = false;
	};

	// Tracks camera position, smoothed velocity, unzoomed 1x envelope, and CameraEpoch jumps/reversals.
	class CameraTracker
	{
	public:
		CameraSnapshot Update(double now_sec, int tac_x, int tac_y, int drawn_w, int drawn_h,
			int screen_w, int screen_h, float zoom, float zoom_target);
		void Force_Jump(void);
		void Reset(void);

		CameraSnapshot const & Current(void) const { return Cur; }
		uint64_t Epoch(void) const { return Cur.Epoch; }

	private:
		CameraSnapshot Cur;
		bool HasPrev = false;
		int PrevCenterX = 0;
		int PrevCenterY = 0;
		double PrevSec = 0.0;
	};

	// Screens away from a velocity-lead unzoomed 1x viewport (gives ahead-of-pan assets higher priority than trailing ones).
	inline float Velocity_Biased_Screens_Away(int world_x, int world_y, CameraSnapshot const & cam, float lead_sec = DEFAULT_VELOCITY_LEAD_SEC)
	{
		ViewRect const & base = cam.Unzoomed1xView.Valid() ? cam.Unzoomed1xView : cam.DrawnView;
		float const direct = Screens_Away(world_x, world_y, base);
		if (direct <= 0.0f || cam.SpeedPxPerSec < 80.0f) {
			return direct;
		}
		int const w = std::max(base.Width, 1);
		int const h = std::max(base.Height, 1);
		float const max_shift_x = 1.5f * float(w);
		float const max_shift_y = 1.5f * float(h);
		float const sx = std::clamp(cam.VelX * lead_sec, -max_shift_x, max_shift_x);
		float const sy = std::clamp(cam.VelY * lead_sec, -max_shift_y, max_shift_y);
		ViewRect shifted{ base.X + int(std::lround(sx)), base.Y + int(std::lround(sy)), base.Width, base.Height };
		float const ahead = Screens_Away(world_x, world_y, shifted);
		// Forward points pull closer; trailing points are penalized gently.
		float const dx = float(world_x - base.Center_X());
		float const dy = float(world_y - base.Center_Y());
		float const dot = dx * cam.VelX + dy * cam.VelY;
		if (dot >= 0.0f) {
			return std::min(direct, ahead);
		}
		return direct + 0.35f;
	}

	// True when a world-pixel point lies inside the swept 0..horizon_sec camera cone while moving.
	inline bool In_Imminent_Cone(int world_x, int world_y, CameraSnapshot const & cam, float horizon_sec = DEFAULT_IMMINENT_HORIZON_SEC)
	{
		if (cam.SpeedPxPerSec < 120.0f) {
			return false;
		}
		ViewRect const & base = cam.Unzoomed1xView.Valid() ? cam.Unzoomed1xView : cam.DrawnView;
		if (!base.Valid()) {
			return false;
		}
		float const max_shift_x = 2.0f * float(base.Width);
		float const max_shift_y = 2.0f * float(base.Height);
		float const sx = std::clamp(cam.VelX * horizon_sec, -max_shift_x, max_shift_x);
		float const sy = std::clamp(cam.VelY * horizon_sec, -max_shift_y, max_shift_y);
		int const x0 = std::min(base.X, base.X + int(std::floor(sx)));
		int const y0 = std::min(base.Y, base.Y + int(std::floor(sy)));
		int const x1 = std::max(base.X + base.Width, base.X + base.Width + int(std::ceil(sx)));
		int const y1 = std::max(base.Y + base.Height, base.Y + base.Height + int(std::ceil(sy)));
		if (world_x < x0 || world_x > x1 || world_y < y0 || world_y > y1) {
			return false;
		}
		// Reject points behind the camera center relative to motion.
		float const dx = float(world_x - base.Center_X());
		float const dy = float(world_y - base.Center_Y());
		return (dx * cam.VelX + dy * cam.VelY) >= 0.0f;
	}

	// Scalar sort score for base terrain look-ahead tiles (lower = higher priority).
	inline float Terrain_Tile_Score(int world_x, int world_y, CameraSnapshot const & cam)
	{
		float const biased = Velocity_Biased_Screens_Away(world_x, world_y, cam, 1.0f);
		if (In_Imminent_Cone(world_x, world_y, cam, DEFAULT_IMMINENT_HORIZON_SEC)) {
			return biased * 0.5f;
		}
		return biased + 0.1f;
	}

	// Debounces hover targets (sidebar cameo or minimap cell) so transient cursor sweeps never trigger speculative preloads.
	class HoverDebouncer
	{
	public:
		// Returns true while `active` holds on the exact same non-zero `target_key` for >= debounce_sec.
		bool Update(uint64_t target_key, bool active, double now_sec, double debounce_sec = DEFAULT_HOVER_DEBOUNCE_SEC);
		bool Just_Triggered(void) const { return TriggeredThisCall; }
		uint64_t Active_Key(void) const { return ActiveKey; }
		void Reset(void);

	private:
		uint64_t ActiveKey = 0u;
		double StartedSec = 0.0;
		bool Engaged = false;
		bool Ready = false;
		bool TriggeredThisCall = false;
	};

	struct Request
	{
		uint64_t Key = 0u;
		AssetKind Kind = AssetKind::Mesh;
		Band Priority = Band::P5_Idle;
		uint64_t CameraEpoch = 0u;
		uint64_t EstVramBytes = 0u;
		float Score = 0.0f;			// Lower is better (screens away / urgency).
		double RequestedSec = 0.0;
		uint64_t Seq = 0u;
		int32_t AuxA = 0;
		int32_t AuxB = 0;
		uint32_t Flags = FLAG_NONE;
		std::string Tag;
	};

	struct FocusIntent
	{
		uint64_t Id = 0u;
		int WorldX = 0;
		int WorldY = 0;
		Band Priority = Band::P3_Intent;
		double ExpireSec = 0.0;
	};

	struct TypeIntent
	{
		IntentDomain Domain = IntentDomain::Building;
		int32_t TypeIndex = -1;
		std::string Name;
		Band Priority = Band::P3_Intent;
		double ExpireSec = 0.0;
	};

	class Scheduler
	{
	public:
		static constexpr size_t BAND_COUNT = static_cast<size_t>(Band::Count);

		Scheduler(void);

		void Set_Band_Cap(Band band, size_t cap);
		size_t Band_Cap(Band band) const;

		// Pre-dispatch speculative VRAM admission (P0 always bypasses; P1..P5 check against SpeculativeCapBytes).
		void Set_Speculative_Cap(uint64_t bytes);
		uint64_t Speculative_Cap(void) const { return SpeculativeCapBytes; }
		uint64_t Speculative_In_Flight_Bytes(void) const { return SpeculativeVramBytes; }
		bool Can_Admit_Speculative(uint64_t est_bytes) const;
		bool Reserve_Speculative(uint64_t bytes);
		void Release_Speculative(uint64_t bytes);

		// Enqueues or promotes a request into its isolated priority band.
		bool Enqueue(Request req);

		// Pops the highest-priority admissible request for `kind` (or any kind).
		// Automatically discards stale non-P0, non-persistent entries whose CameraEpoch < Camera_Epoch().
		// Automatically reserves EstVramBytes for speculative (P1..P5) pops; caller must Release_Speculative() when finished.
		bool Pop_Next(AssetKind kind, Request & out);
		bool Pop_Next_Any(Request & out);

		bool Cancel_Request(AssetKind kind, uint64_t key);
		size_t Cancel_Stale_Speculative(uint64_t min_epoch);

		size_t Band_Size(Band band) const;
		size_t Total_Queued(void) const;
		size_t Total_Queued(AssetKind kind) const;

		// Camera & predictive intent hooks (strictly read-only on gameplay state).
		CameraSnapshot Update_Camera(double now_sec, int tac_x, int tac_y, int drawn_w, int drawn_h,
			int screen_w, int screen_h, float zoom, float zoom_target);
		CameraSnapshot const & Camera(void) const { return Tracker.Current(); }
		uint64_t Camera_Epoch(void) const { return Tracker.Epoch(); }
		void Notify_Camera_Jump(void);

		void Note_Focus_Intent(uint64_t id, int world_x, int world_y, Band priority, double now_sec, double ttl_sec = 2.0);
		void Note_Type_Intent(IntentDomain domain, int32_t type_index, std::string const & name, Band priority, double now_sec, double ttl_sec = 2.0);
		void Prune_Expired_Intents(double now_sec);
		std::vector<FocusIntent> const & Focus_Intents(void) const { return FocusList; }
		std::vector<TypeIntent> const & Type_Intents(void) const { return TypeList; }

		HoverDebouncer & Sidebar_Hover(void) { return SidebarHover; }
		HoverDebouncer & Minimap_Hover(void) { return MinimapHover; }

		void Set_Winter_Prewarm(bool active) { WinterPrewarmActive = active; }
		bool Winter_Prewarm(void) const { return WinterPrewarmActive; }

		void Reset(void);

	private:
		bool Pop_From_Band(size_t band_idx, bool filter_kind, AssetKind kind, Request & out);
		static bool Higher_In_Band(Request const & a, Request const & b);

		std::array<size_t, BAND_COUNT> BandCaps;
		std::array<std::vector<Request>, BAND_COUNT> Queues;
		uint64_t SpeculativeCapBytes = MiB(256);
		uint64_t SpeculativeVramBytes = 0u;
		uint64_t NextSeq = 1u;
		CameraTracker Tracker;
		HoverDebouncer SidebarHover;
		HoverDebouncer MinimapHover;
		std::vector<FocusIntent> FocusList;
		std::vector<TypeIntent> TypeList;
		bool WinterPrewarmActive = false;
	};

	// Main-thread engine singleton (defined in streamsched.cpp).
	Scheduler & Global(void);
}
