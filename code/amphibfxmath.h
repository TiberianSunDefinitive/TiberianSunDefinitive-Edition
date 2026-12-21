/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Smooth marine <-> land transition and orientation/face-affected splashing for
// amphibious APCs (amphibfx.h). Presentation only and free of engine types so
// tests/amphibfx can exercise every curve and splash emitter directly.

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace AmphibFXMath
{
	constexpr float PI = 3.14159265358979323846f;
	constexpr float TWO_PI = 6.28318530717958647692f;

	// Hull footprint extents in world leptons (1 cell = 256 leptons).
	constexpr float HALF_LEN_LEPTONS = 108.0f;
	constexpr float HALF_WID_LEPTONS = 74.0f;

	// Fine water depth (cells) at which an amphibious hull reaches full floating draft.
	constexpr float FULL_DEPTH_CELLS = 0.55f;

	// Hysteresis thresholds for swapping between land hull (APC.VXL) and water hull (APCW.VXL).
	// High thresholds keep APC.VXL active while its wheels submerge and clip pixel-by-pixel
	// beneath the water plane, so the swap to/from APCW.VXL happens with matching silhouettes.
	constexpr float SWAP_TO_WATER = 0.86f;
	constexpr float SWAP_TO_LAND = 0.74f;

	// Default voxel Z difference between land and water hulls when bounds cannot be measured.
	constexpr float DEFAULT_DRAFT_VOX = 4.0f;
	// Isometric vertical projection factor: sin(60 deg) pixels per voxel Z unit.
	constexpr float ISO_Z_TO_PX = 0.8660254f;

	// Pose limits (radians) and smoothing constants (seconds).
	constexpr float MAX_PITCH_RAD = 0.36f;
	constexpr float MAX_ROLL_RAD = 0.26f;
	constexpr float STATIC_PITCH_RAD = 0.22f;
	constexpr float STATIC_ROLL_RAD = 0.18f;
	constexpr float PLUNGE_PITCH_RAD = 0.20f;
	constexpr float EXIT_CLIMB_PITCH_RAD = 0.14f;
	constexpr float TURN_BANK_RAD = 0.08f;
	constexpr float BOB_PITCH_RAD = 0.026f;
	constexpr float BOB_ROLL_RAD = 0.022f;
	constexpr float BOB_Z_VOX = 0.45f;

	constexpr float SUBMERGE_TAU_SLOW_S = 0.32f;
	constexpr float SUBMERGE_TAU_FAST_S = 0.18f;
	constexpr float VEL_SMOOTH_TAU_S = 0.14f;
	constexpr float WAKE_RISE_TAU_S = 0.62f;
	constexpr float WAKE_FALL_TAU_S = 0.24f;
	constexpr float WET_CARRY_DECAY_S = 3.60f;
	constexpr float PLUNGE_DECAY_S = 0.44f;
	constexpr float EXIT_DECAY_S = 0.48f;

	// Reference speed (leptons per game tick) for full-strength entry/exit dynamics.
	constexpr float REF_SPEED_LPT = 12.0f;
	constexpr float MIN_SPLASH_SPEED_LPT = 0.75f;


	struct Vec2
	{
		float X = 0.0f;
		float Y = 0.0f;
	};


	struct HullAxes
	{
		Vec2 Forward;		// Bow direction in world leptons (unit length).
		Vec2 Starboard;		// Right flank in world leptons (unit length, 90 deg CW from Forward).
	};


	struct HullSamplePoints
	{
		Vec2 Center;
		Vec2 Bow;
		Vec2 Stern;
		Vec2 Starboard;
		Vec2 Port;
	};


	// Wetness 0 (dry land) .. 1 (full water draft) sampled at each oriented hull point.
	struct HullSamples
	{
		float Center = 0.0f;
		float Bow = 0.0f;
		float Stern = 0.0f;
		float Starboard = 0.0f;
		float Port = 0.0f;
	};


	struct TransitionState
	{
		bool Initialized = false;
		bool UsingWaterHull = false;
		float Submersion = 0.0f;		// 0 = fully on land, 1 = fully floating in water.
		float SubmersionVel = 0.0f;		// Smoothed d(Submersion)/dt, 1/s.
		float WakeStrength = 0.0f;		// Stern-gated gradual wake ramp, 0..1.
		float PlungeAmp = 0.0f;			// Water-entry plunge impulse 0..1.
		float PlungeSign = 1.0f;		// +1 bow-first entry, -1 stern-first entry.
		float PlungeAge = 10.0f;		// Seconds since entry plunge impulse.
		float ExitAmp = 0.0f;			// Land-exit climb/settle impulse 0..1.
		float ExitSign = 1.0f;			// +1 bow-first exit, -1 stern-first exit.
		float ExitAge = 10.0f;			// Seconds since land exit impulse.
		float WetCarry = 0.0f;			// Residual hull wetness after leaving water, 0..1.
		float PrevBowWet = 0.0f;
		float PrevSternWet = 0.0f;
		float PrevPortWet = 0.0f;
		float PrevStarboardWet = 0.0f;
	};


	struct HullPose
	{
		bool Active = false;
		bool UseWaterHull = false;
		float PitchRad = 0.0f;			// Positive raises bow (nose up).
		float RollRad = 0.0f;			// Positive dips starboard down (lifts port).
		float OffsetZVox = 0.0f;		// Voxel-space Z shift (negative sinks hull into water).
		float WaterlinePx = 0.0f;		// Tactical-pixel waterline height during transition.
		float WaterClipPx = 0.0f;		// Water-plane voxel clip height (tactical px over base).
		bool WaterClipOn = false;		// True while land hull wheels clip beneath the water surface.
		float WetSheen = 0.0f;			// 0..1 hull wetness darkening & specular sheen after water exit.
	};


	enum SplashFace : uint8_t
	{
		FACE_BOW = 0,
		FACE_STERN = 1,
		FACE_PORT = 2,
		FACE_STARBOARD = 3
	};


	enum SplashRegime : uint8_t
	{
		REGIME_NONE = 0,
		REGIME_ENTRY = 1,		// Land -> marine plunge & bow-cheek parting.
		REGIME_EXIT = 2,		// Marine -> land climb-out cascade & stern wash.
		REGIME_CRUISE = 3,		// Active marine movement bow wave & turn spray.
		REGIME_SHED = 4			// Post-exit dripping & wet shore wash.
	};


	// Directional splash instruction for one hull face or corner jet.
	struct FaceJet
	{
		SplashFace Face = FACE_BOW;
		Vec2 WorldOffset;		// Offset from unit center in world leptons.
		Vec2 ThrowDir;			// Unit horizontal splash throw direction in world leptons.
		float Intensity = 0.0f;	// 0..1.5 strength for plume/spray/foam scaling.
		float Upward = 1.0f;	// Vertical launch factor (high for bow plunge, low for stern wash / cascade).
		float Spread = 1.0f;	// Width factor (wider for blunt stern than tapered bow).
		bool Cascade = false;	// True for water sheeting off a rising face climbing onto land.
	};


	struct FaceSplashPlan
	{
		static constexpr int MAX_JETS = 6;
		SplashRegime Regime = REGIME_NONE;
		int Count = 0;
		FaceJet Jets[MAX_JETS];
		float FoamStrength = 0.0f;		// Oriented ground foam/trough wash intensity 0..1.
		Vec2 FoamOffset;				// World lepton offset for the primary surface wash.
		Vec2 FoamAxis;					// Unit world axis the wash elongates along.
		float FoamLengthScale = 1.0f;
		float FoamWidthScale = 1.0f;
	};


	inline float Smoothstep(float e0, float e1, float x)
	{
		if (e1 <= e0) {
			return(x >= e1 ? 1.0f : 0.0f);
		}
		float const t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
		return(t * t * (3.0f - 2.0f * t));
	}


	inline Vec2 Normalize_Or(Vec2 v, Vec2 fallback)
	{
		float const len = std::sqrt(v.X * v.X + v.Y * v.Y);
		if (len <= 1.0e-5f) {
			return(fallback);
		}
		return(Vec2{ v.X / len, v.Y / len });
	}


	inline Vec2 Rotate_World(Vec2 v, float angle_rad)
	{
		float const c = std::cos(angle_rad);
		float const s = std::sin(angle_rad);
		return(Vec2{ v.X * c - v.Y * s, v.X * s + v.Y * c });
	}


	// Builds world-space hull axes from DirType::As_Radian() (N = +pi/2 -> (0,-1), E = 0 -> (+1,0)).
	inline HullAxes Axes_From_Heading(float heading_rad)
	{
		float const fx = std::cos(heading_rad);
		float const fy = -std::sin(heading_rad);
		// Starboard is 90 degrees clockwise from Forward in world coordinates (+X east, +Y south).
		return(HullAxes{ Vec2{ fx, fy }, Vec2{ -fy, fx } });
	}


	inline HullSamplePoints Sample_Points(Vec2 center, HullAxes const & axes, float half_len = HALF_LEN_LEPTONS, float half_wid = HALF_WID_LEPTONS)
	{
		HullSamplePoints p;
		p.Center = center;
		p.Bow = Vec2{ center.X + axes.Forward.X * half_len, center.Y + axes.Forward.Y * half_len };
		p.Stern = Vec2{ center.X - axes.Forward.X * half_len, center.Y - axes.Forward.Y * half_len };
		p.Starboard = Vec2{ center.X + axes.Starboard.X * half_wid, center.Y + axes.Starboard.Y * half_wid };
		p.Port = Vec2{ center.X - axes.Starboard.X * half_wid, center.Y - axes.Starboard.Y * half_wid };
		return(p);
	}


	// Maps fine water depth (cells from bank) to 0..1 hull wetness.
	inline float Wetness_From_Depth(float depth_cells)
	{
		if (depth_cells <= 0.0f) {
			return(0.0f);
		}
		return(Smoothstep(0.0f, FULL_DEPTH_CELLS, depth_cells));
	}


	inline float Target_Submersion(HullSamples const & s)
	{
		float const w = 0.36f * s.Center + 0.22f * s.Bow + 0.22f * s.Stern + 0.10f * s.Starboard + 0.10f * s.Port;
		return(std::clamp(w, 0.0f, 1.0f));
	}


	// Positive when bow is wetter than stern; negative when stern is wetter than bow.
	inline float Fore_Aft_Gradient(HullSamples const & s)
	{
		return(std::clamp(s.Bow - s.Stern, -1.0f, 1.0f));
	}


	// Positive when starboard is wetter than port; negative when port is wetter than starboard.
	inline float Side_Gradient(HullSamples const & s)
	{
		return(std::clamp(s.Starboard - s.Port, -1.0f, 1.0f));
	}


	// Shortest signed angular difference a - b wrapped into [-pi, +pi].
	inline float Wrap_Angle_Delta(float a, float b)
	{
		float d = a - b;
		while (d > PI) {
			d -= TWO_PI;
		}
		while (d < -PI) {
			d += TWO_PI;
		}
		return(d);
	}


	// Advances the smooth marine <-> land transition state by dt seconds.
	// forward_sign is +1 when moving bow-first, -1 when reversing stern-first.
	inline void Step_Transition(
		TransitionState & st,
		HullSamples const & samples,
		float dt,
		float speed_lpt,
		float forward_sign,
		bool allowed_in_water)
	{
		float const target = allowed_in_water ? Target_Submersion(samples) : 0.0f;
		float const clamped_sign = (forward_sign < 0.0f) ? -1.0f : 1.0f;

		if (!st.Initialized) {
			st.Initialized = true;
			st.Submersion = target;
			st.SubmersionVel = 0.0f;
			st.WakeStrength = allowed_in_water ? (Smoothstep(0.25f, 0.92f, samples.Stern) * Smoothstep(0.38f, 0.92f, target)) : 0.0f;
			st.UsingWaterHull = target >= 0.5f;
			st.WetCarry = target > 0.35f ? 1.0f : 0.0f;
			st.PlungeAmp = 0.0f;
			st.PlungeAge = 10.0f;
			st.ExitAmp = 0.0f;
			st.ExitAge = 10.0f;
			st.PrevBowWet = samples.Bow;
			st.PrevSternWet = samples.Stern;
			st.PrevPortWet = samples.Port;
			st.PrevStarboardWet = samples.Starboard;
			return;
		}

		dt = std::clamp(dt, 0.0f, 0.25f);
		if (dt <= 1.0e-5f) {
			return;
		}

		float const speed_k = std::clamp(speed_lpt / REF_SPEED_LPT, 0.0f, 1.5f);
		float const tau = SUBMERGE_TAU_SLOW_S + (SUBMERGE_TAU_FAST_S - SUBMERGE_TAU_SLOW_S) * std::min(speed_k, 1.0f);
		float const alpha = 1.0f - std::exp(-dt / std::max(tau, 0.04f));
		float const prev_sub = st.Submersion;
		st.Submersion = std::clamp(st.Submersion + (target - st.Submersion) * alpha, 0.0f, 1.0f);
		float const inst_vel = (st.Submersion - prev_sub) / dt;
		float const vel_alpha = 1.0f - std::exp(-dt / VEL_SMOOTH_TAU_S);
		st.SubmersionVel += (inst_vel - st.SubmersionVel) * vel_alpha;

		// Hysteresis avoids model flicker if a unit stops directly on a shoreline boundary.
		if (!allowed_in_water) {
			st.UsingWaterHull = false;
		} else if (!st.UsingWaterHull && st.Submersion >= SWAP_TO_WATER) {
			st.UsingWaterHull = true;
		} else if (st.UsingWaterHull && st.Submersion <= SWAP_TO_LAND) {
			st.UsingWaterHull = false;
		}

		st.PlungeAge = std::min(st.PlungeAge + dt, 10.0f);
		st.ExitAge = std::min(st.ExitAge + dt, 10.0f);

		// Entry plunge impulse: leading face hits water while moving into the shoreline.
		float const lead_wet = (clamped_sign > 0.0f) ? samples.Bow : samples.Stern;
		float const prev_lead_wet = (clamped_sign > 0.0f) ? st.PrevBowWet : st.PrevSternWet;
		bool const entering = allowed_in_water && st.SubmersionVel > 0.22f && st.Submersion > 0.06f && st.Submersion < 0.85f;
		bool const lead_hit = allowed_in_water && (lead_wet - prev_lead_wet) > 0.06f && prev_sub < 0.65f;
		if ((entering || lead_hit) && speed_lpt >= MIN_SPLASH_SPEED_LPT) {
			float const impulse = std::clamp(0.32f + 0.55f * speed_k + 0.18f * std::min(st.SubmersionVel, 2.0f), 0.25f, 1.15f);
			if (st.PlungeAge > 0.28f || impulse > st.PlungeAmp * std::exp(-st.PlungeAge / PLUNGE_DECAY_S)) {
				st.PlungeAmp = impulse;
				st.PlungeSign = clamped_sign;
				st.PlungeAge = 0.0f;
			}
		}

		// Land exit impulse: leading face climbs onto dry ground while stern leaves water.
		bool const exiting = st.SubmersionVel < -0.22f && st.Submersion < 0.92f && st.Submersion > 0.05f;
		bool const lead_dried = (prev_lead_wet - lead_wet) > 0.06f && prev_sub > 0.30f;
		if ((exiting || lead_dried) && speed_lpt >= MIN_SPLASH_SPEED_LPT) {
			float const impulse = std::clamp(0.28f + 0.50f * speed_k + 0.16f * std::min(-st.SubmersionVel, 2.0f), 0.22f, 1.05f);
			if (st.ExitAge > 0.28f || impulse > st.ExitAmp * std::exp(-st.ExitAge / EXIT_DECAY_S)) {
				st.ExitAmp = impulse;
				st.ExitSign = clamped_sign;
				st.ExitAge = 0.0f;
			}
		}

		if (st.Submersion > 0.35f) {
			st.WetCarry = 1.0f;
		} else if (st.WetCarry > 0.0f) {
			st.WetCarry = std::max(0.0f, st.WetCarry - dt / WET_CARRY_DECAY_S);
		}

		// Stern-gated rear wake builds slowly after the stern enters water and fades cleanly on exit.
		float const wake_target = allowed_in_water
			? (Smoothstep(0.25f, 0.92f, samples.Stern) * Smoothstep(0.38f, 0.92f, st.Submersion))
			: 0.0f;
		float const wake_tau = (wake_target > st.WakeStrength) ? WAKE_RISE_TAU_S : WAKE_FALL_TAU_S;
		st.WakeStrength = std::clamp(
			st.WakeStrength + (wake_target - st.WakeStrength) * (1.0f - std::exp(-dt / wake_tau)),
			0.0f, 1.0f);

		st.PrevBowWet = samples.Bow;
		st.PrevSternWet = samples.Stern;
		st.PrevPortWet = samples.Port;
		st.PrevStarboardWet = samples.Starboard;
	}


	// Computes continuous hull pitch, roll, deck-matched voxel Z offset, and waterline height.
	inline HullPose Evaluate_Pose(
		TransitionState const & st,
		HullSamples const & samples,
		float time_s,
		float seed,
		float speed_lpt,
		float turn_rate_rad_s,
		float draft_vox,
		bool has_water_hull)
	{
		HullPose pose;
		pose.UseWaterHull = has_water_hull && st.UsingWaterHull;

		float const s = std::clamp(st.Submersion, 0.0f, 1.0f);
		float const fore_aft = Fore_Aft_Gradient(samples);
		float const side_grad = Side_Gradient(samples);
		float const speed_k = std::clamp(speed_lpt / REF_SPEED_LPT, 0.0f, 1.25f);

		// 1. Shoreline orientation pitch: bow wetter than stern dips nose down; stern wetter raises nose.
		float pitch = -STATIC_PITCH_RAD * fore_aft;

		// 2. Dynamic entry plunge (nose dives then rebounds buoyantly) and exit climb/settle.
		if (st.PlungeAge < 2.2f && st.PlungeAmp > 0.01f) {
			float const env = st.PlungeAmp * std::exp(-st.PlungeAge / PLUNGE_DECAY_S);
			// Forward entry (+1) pitches nose down first (-cos), reverse entry (-1) dips stern first (+cos).
			pitch += -st.PlungeSign * PLUNGE_PITCH_RAD * env * std::cos(st.PlungeAge * 8.5f);
		}
		if (st.ExitAge < 2.2f && st.ExitAmp > 0.01f) {
			float const env = st.ExitAmp * std::exp(-st.ExitAge / EXIT_DECAY_S);
			// Climbing out bow-first raises nose initially, then dips gently as suspension settles on land.
			pitch += st.ExitSign * EXIT_CLIMB_PITCH_RAD * env * std::cos(st.ExitAge * 7.2f);
		}

		// 3. Subtle buoyant wave motion and hydrodynamic trim while floating.
		float const float_k = Smoothstep(0.30f, 0.85f, s);
		float const phase = seed * TWO_PI;
		float const idle_calm = 1.0f - 0.30f * std::min(speed_k, 1.0f);
		pitch += float_k * (BOB_PITCH_RAD * idle_calm * std::sin(time_s * 2.1f + phase) + 0.025f * speed_k);

		// 4. Orientation roll: oblique bank crossing dips the wetter flank; turns bank gently in water.
		float roll = STATIC_ROLL_RAD * side_grad;
		roll += float_k * std::clamp(turn_rate_rad_s * 0.08f, -TURN_BANK_RAD, TURN_BANK_RAD);
		roll += float_k * BOB_ROLL_RAD * idle_calm * std::cos(time_s * 1.65f + phase * 1.7f);

		// 5. Deck-continuous vertical Z offset across the APC.VXL <-> APCW.VXL swap.
		float const eff_draft = std::clamp(draft_vox, 1.5f, 10.0f);
		float const bob_z = float_k * BOB_Z_VOX * idle_calm * std::sin(time_s * 2.4f + phase * 0.8f);
		float plunge_sink = 0.0f;
		if (st.PlungeAge < 1.8f && st.PlungeAmp > 0.01f) {
			plunge_sink = -0.75f * st.PlungeAmp * std::exp(-st.PlungeAge / 0.34f) * std::sin(st.PlungeAge * 7.5f);
		}
		float base_z = 0.0f;
		if (pose.UseWaterHull) {
			// APCW.VXL is already shorter by eff_draft; lift by (1 - s) * eff_draft so deck height matches at swap.
			base_z = (1.0f - s) * eff_draft;
		} else {
			// APC.VXL sinks smoothly downward by s * eff_draft as it enters water.
			base_z = -s * eff_draft;
		}

		pose.PitchRad = std::clamp(pitch, -MAX_PITCH_RAD, MAX_PITCH_RAD);
		pose.RollRad = std::clamp(roll, -MAX_ROLL_RAD, MAX_ROLL_RAD);
		pose.OffsetZVox = base_z + bob_z + plunge_sink;

		// 6. Water-plane voxel clip, waterline foam height, and post-exit wet hull sheen.
		pose.WetSheen = std::clamp(st.WetCarry, 0.0f, 1.0f);
		if (s > 0.02f) {
			if (!pose.UseWaterHull) {
				// Clip sunken wheel pixels smoothly beneath the water plane (hw < ~0.35 px)
				// and draw the tinted waterline + foam band directly above the cut.
				float const clip_ramp = Smoothstep(0.03f, 0.15f, s);
				pose.WaterClipOn = (s > 0.04f);
				pose.WaterClipPx = -2.6f * (1.0f - clip_ramp) + 0.35f * clip_ramp;
				pose.WaterlinePx = 1.6f + 1.8f * s;
			} else {
				pose.WaterClipOn = false;
				pose.WaterClipPx = 0.0f;
				pose.WaterlinePx = 1.8f + 1.4f * s;
			}
		}

		pose.Active = (s > 0.008f)
			|| std::fabs(pose.PitchRad) > 0.004f
			|| std::fabs(pose.RollRad) > 0.004f
			|| std::fabs(pose.OffsetZVox) > 0.03f;
		return(pose);
	}


	// Smooth stern-gated wake strength factor 0..1 with gentle quadratic ease-in.
	inline float Wake_Factor(TransitionState const & st)
	{
		float const w = std::clamp(st.WakeStrength, 0.0f, 1.0f);
		return(w * w);
	}


	// Computes orientation- and face-affected splash jets and surface foam wash for this instant.
	// vel_world is velocity in leptons per tick; turn_rate_rad_s > 0 means turning CCW (toward port).
	inline FaceSplashPlan Compute_Face_Splash(
		TransitionState const & st,
		HullSamples const & samples,
		HullAxes const & axes,
		Vec2 vel_world,
		float speed_lpt,
		float turn_rate_rad_s,
		bool allowed_in_water)
	{
		FaceSplashPlan plan;
		float const s = st.Submersion;
		float const speed_k = std::clamp(speed_lpt / REF_SPEED_LPT, 0.0f, 1.4f);
		float const fwd_dot = vel_world.X * axes.Forward.X + vel_world.Y * axes.Forward.Y;
		bool const reversing = (speed_lpt > 0.25f) && (fwd_dot < -0.15f * speed_lpt);
		float const travel_sign = reversing ? -1.0f : 1.0f;

		Vec2 const lead_dir = reversing ? Vec2{ -axes.Forward.X, -axes.Forward.Y } : axes.Forward;
		Vec2 const trail_dir = reversing ? axes.Forward : Vec2{ -axes.Forward.X, -axes.Forward.Y };
		Vec2 const port_dir = Vec2{ -axes.Starboard.X, -axes.Starboard.Y };
		Vec2 const stbd_dir = axes.Starboard;
		SplashFace const lead_face = reversing ? FACE_STERN : FACE_BOW;
		SplashFace const trail_face = reversing ? FACE_BOW : FACE_STERN;

		float const side_grad = Side_Gradient(samples);		// +1 starboard wetter, -1 port wetter.
		float const fore_aft = Fore_Aft_Gradient(samples);
		float const turn_bias = std::clamp(turn_rate_rad_s * 0.45f, -0.65f, 0.65f);
		// Positive turn_rate_rad_s turns bow toward port, so starboard is the outer swinging flank (and bow-port leads inward).
		float const stbd_wet_bias = std::clamp(1.0f + 0.55f * side_grad + 0.35f * turn_bias, 0.30f, 1.65f);
		float const port_wet_bias = std::clamp(1.0f - 0.55f * side_grad - 0.35f * turn_bias, 0.30f, 1.65f);

		auto push_jet = [&](FaceJet const & jet) {
			if (plan.Count < FaceSplashPlan::MAX_JETS && jet.Intensity > 0.04f) {
				plan.Jets[plan.Count++] = jet;
			}
		};

		// Regime 1: Land -> Marine entry splash.
		float const lead_wet_now = reversing ? samples.Stern : samples.Bow;
		bool const entering = allowed_in_water
			&& (s >= 0.10f || lead_wet_now >= 0.28f)
			&& ((st.SubmersionVel > 0.18f && s <= 0.90f)
				|| (st.PlungeAge < 0.32f && st.PlungeAmp > 0.22f && s >= 0.12f && s <= 0.86f));
		// Regime 2: Marine -> Land exit splash & stern wash.
		bool const exiting = (st.SubmersionVel < -0.18f && s >= 0.06f && s <= 0.92f)
			|| (st.ExitAge < 0.32f && st.ExitAmp > 0.22f && s >= 0.06f && s <= 0.86f);

		if (entering && (speed_lpt >= MIN_SPLASH_SPEED_LPT || st.SubmersionVel > 0.35f)) {
			plan.Regime = REGIME_ENTRY;
			float const shore_ramp = Smoothstep(0.08f, 0.34f, std::max(lead_wet_now, s));
			float const entry_k = std::clamp(0.42f + 0.60f * speed_k + 0.32f * std::max(st.SubmersionVel, 0.0f), 0.32f, 1.35f) * shore_ramp;
			// Tapered bow parts water at ~44 deg; blunt stern throws a wider ~58 deg churn.
			float const cheek_angle = reversing ? 1.01f : 0.77f;
			float const cheek_up = reversing ? 0.72f : 0.95f;
			float const cheek_spread = reversing ? 1.25f : 0.95f;
			float const lead_gate = std::clamp(0.40f + 0.60f * std::max(lead_wet_now, s), 0.35f, 1.0f);

			// Starboard and port leading-face cheek plumes (asymmetric on oblique shore entry!).
			Vec2 const stbd_corner = Vec2{
				lead_dir.X * (HALF_LEN_LEPTONS * 0.92f) + stbd_dir.X * (HALF_WID_LEPTONS * 0.68f),
				lead_dir.Y * (HALF_LEN_LEPTONS * 0.92f) + stbd_dir.Y * (HALF_WID_LEPTONS * 0.68f)
			};
			Vec2 const port_corner = Vec2{
				lead_dir.X * (HALF_LEN_LEPTONS * 0.92f) + port_dir.X * (HALF_WID_LEPTONS * 0.68f),
				lead_dir.Y * (HALF_LEN_LEPTONS * 0.92f) + port_dir.Y * (HALF_WID_LEPTONS * 0.68f)
			};
			// In world (+X east, +Y south), +angle rotates CW (toward starboard when moving forward).
			float const stbd_rot = travel_sign * cheek_angle;
			float const port_rot = -travel_sign * cheek_angle;

			push_jet(FaceJet{
				lead_face,
				stbd_corner,
				Normalize_Or(Rotate_World(lead_dir, stbd_rot), stbd_dir),
				entry_k * lead_gate * stbd_wet_bias,
				cheek_up,
				cheek_spread,
				false
			});
			push_jet(FaceJet{
				lead_face,
				port_corner,
				Normalize_Or(Rotate_World(lead_dir, port_rot), port_dir),
				entry_k * lead_gate * port_wet_bias,
				cheek_up,
				cheek_spread,
				false
			});

			// Central leading-face bow crest surge pushed forward along hull facing.
			if (!reversing || speed_k > 0.45f) {
				push_jet(FaceJet{
					lead_face,
					Vec2{ lead_dir.X * (HALF_LEN_LEPTONS * 1.02f), lead_dir.Y * (HALF_LEN_LEPTONS * 1.02f) },
					lead_dir,
					entry_k * (reversing ? 0.55f : 0.78f) * lead_gate,
					reversing ? 0.60f : 0.85f,
					reversing ? 1.35f : 1.05f,
					false
				});
			}

			// Flank side-face churn as tracks & mid-hull submerge.
			float const flank_env = Smoothstep(0.16f, 0.50f, s) * (1.0f - Smoothstep(0.75f, 0.95f, s));
			if (flank_env > 0.05f) {
				Vec2 const stbd_throw = Normalize_Or(Vec2{ stbd_dir.X + trail_dir.X * 0.35f, stbd_dir.Y + trail_dir.Y * 0.35f }, stbd_dir);
				Vec2 const port_throw = Normalize_Or(Vec2{ port_dir.X + trail_dir.X * 0.35f, port_dir.Y + trail_dir.Y * 0.35f }, port_dir);
				push_jet(FaceJet{
					FACE_STARBOARD,
					Vec2{ stbd_dir.X * HALF_WID_LEPTONS, stbd_dir.Y * HALF_WID_LEPTONS },
					stbd_throw,
					entry_k * 0.62f * flank_env * stbd_wet_bias * (0.4f + 0.6f * samples.Starboard),
					0.65f,
					1.15f,
					false
				});
				push_jet(FaceJet{
					FACE_PORT,
					Vec2{ port_dir.X * HALF_WID_LEPTONS, port_dir.Y * HALF_WID_LEPTONS },
					port_throw,
					entry_k * 0.62f * flank_env * port_wet_bias * (0.4f + 0.6f * samples.Port),
					0.65f,
					1.15f,
					false
				});
			}

			// Oriented bow foam apron pushed forward along the leading face.
			plan.FoamStrength = std::clamp(entry_k * 0.78f, 0.20f, 1.0f);
			plan.FoamOffset = Vec2{
				lead_dir.X * (HALF_LEN_LEPTONS * 0.78f) + stbd_dir.X * (side_grad * 24.0f),
				lead_dir.Y * (HALF_LEN_LEPTONS * 0.78f) + stbd_dir.Y * (side_grad * 24.0f)
			};
			plan.FoamAxis = lead_dir;
			plan.FoamLengthScale = 1.20f + 0.25f * speed_k;
			plan.FoamWidthScale = reversing ? 1.35f : 1.10f;
			return(plan);
		}

		if (exiting && (speed_lpt >= MIN_SPLASH_SPEED_LPT || st.SubmersionVel < -0.30f)) {
			plan.Regime = REGIME_EXIT;
			float const exit_k = std::clamp(0.40f + 0.60f * speed_k + 0.30f * std::max(-st.SubmersionVel, 0.0f), 0.30f, 1.35f);
			float const trail_wet = reversing ? samples.Bow : samples.Stern;

			// 1. Trailing-face prop/track churn pushed backward into the water as APC climbs the bank.
			float const stern_k = exit_k * std::clamp(0.45f + 0.55f * std::max(trail_wet, s), 0.30f, 1.0f);
			push_jet(FaceJet{
				trail_face,
				Vec2{ trail_dir.X * (HALF_LEN_LEPTONS * 0.95f) + stbd_dir.X * (HALF_WID_LEPTONS * 0.48f),
					  trail_dir.Y * (HALF_LEN_LEPTONS * 0.95f) + stbd_dir.Y * (HALF_WID_LEPTONS * 0.48f) },
				Normalize_Or(Vec2{ trail_dir.X + stbd_dir.X * 0.32f, trail_dir.Y + stbd_dir.Y * 0.32f }, trail_dir),
				stern_k * stbd_wet_bias,
				0.58f,
				1.22f,
				false
			});
			push_jet(FaceJet{
				trail_face,
				Vec2{ trail_dir.X * (HALF_LEN_LEPTONS * 0.95f) + port_dir.X * (HALF_WID_LEPTONS * 0.48f),
					  trail_dir.Y * (HALF_LEN_LEPTONS * 0.95f) + port_dir.Y * (HALF_WID_LEPTONS * 0.48f) },
				Normalize_Or(Vec2{ trail_dir.X + port_dir.X * 0.32f, trail_dir.Y + port_dir.Y * 0.32f }, trail_dir),
				stern_k * port_wet_bias,
				0.58f,
				1.22f,
				false
			});

			// 2. Leading-face water cascade shedding down off the climbing bow/tracks toward the waterline.
			float const climb_k = exit_k * 0.62f * Smoothstep(0.05f, 0.55f, s + 0.25f * std::fabs(fore_aft));
			push_jet(FaceJet{
				lead_face,
				Vec2{ lead_dir.X * (HALF_LEN_LEPTONS * 0.65f) + stbd_dir.X * (HALF_WID_LEPTONS * 0.55f),
					  lead_dir.Y * (HALF_LEN_LEPTONS * 0.65f) + stbd_dir.Y * (HALF_WID_LEPTONS * 0.55f) },
				Normalize_Or(Vec2{ stbd_dir.X * 0.72f + trail_dir.X * 0.68f, stbd_dir.Y * 0.72f + trail_dir.Y * 0.68f }, trail_dir),
				climb_k * (0.75f + 0.25f * stbd_wet_bias),
				0.34f,
				0.85f,
				true
			});
			push_jet(FaceJet{
				lead_face,
				Vec2{ lead_dir.X * (HALF_LEN_LEPTONS * 0.65f) + port_dir.X * (HALF_WID_LEPTONS * 0.55f),
					  lead_dir.Y * (HALF_LEN_LEPTONS * 0.65f) + port_dir.Y * (HALF_WID_LEPTONS * 0.55f) },
				Normalize_Or(Vec2{ port_dir.X * 0.72f + trail_dir.X * 0.68f, port_dir.Y * 0.72f + trail_dir.Y * 0.68f }, trail_dir),
				climb_k * (0.75f + 0.25f * port_wet_bias),
				0.34f,
				0.85f,
				true
			});

			// 3. Oblique seaward-flank trailing wash along the water edge.
			if (std::fabs(side_grad) > 0.14f) {
				bool const stbd_seaward = side_grad > 0.0f;
				Vec2 const fdir = stbd_seaward ? stbd_dir : port_dir;
				push_jet(FaceJet{
					stbd_seaward ? FACE_STARBOARD : FACE_PORT,
					Vec2{ fdir.X * HALF_WID_LEPTONS, fdir.Y * HALF_WID_LEPTONS },
					Normalize_Or(Vec2{ fdir.X * 0.65f + trail_dir.X * 0.75f, fdir.Y * 0.65f + trail_dir.Y * 0.75f }, fdir),
					exit_k * 0.65f * std::fabs(side_grad),
					0.46f,
					1.05f,
					false
				});
			}

			// Oriented aft foam wash behind the climbing stern.
			plan.FoamStrength = std::clamp(exit_k * 0.72f, 0.18f, 0.95f);
			plan.FoamOffset = Vec2{
				trail_dir.X * (HALF_LEN_LEPTONS * 0.88f) + stbd_dir.X * (side_grad * 22.0f),
				trail_dir.Y * (HALF_LEN_LEPTONS * 0.88f) + stbd_dir.Y * (side_grad * 22.0f)
			};
			plan.FoamAxis = trail_dir;
			plan.FoamLengthScale = 1.32f + 0.22f * speed_k;
			plan.FoamWidthScale = 1.15f;
			return(plan);
		}

		// Regime 3: Active marine bow-cheek spray & turn-side splash while swimming.
		if (allowed_in_water && s >= 0.52f && (speed_lpt > 1.5f || std::fabs(turn_rate_rad_s) > 0.35f)) {
			plan.Regime = REGIME_CRUISE;
			float const cruise_k = std::clamp(0.20f + 0.42f * speed_k + 0.22f * std::fabs(turn_bias), 0.14f, 0.75f) * Smoothstep(0.50f, 0.85f, s);
			float const cheek_angle = reversing ? 1.05f : 0.80f;
			float const stbd_rot = travel_sign * cheek_angle;
			float const port_rot = -travel_sign * cheek_angle;

			push_jet(FaceJet{
				lead_face,
				Vec2{ lead_dir.X * (HALF_LEN_LEPTONS * 0.88f) + stbd_dir.X * (HALF_WID_LEPTONS * 0.58f),
					  lead_dir.Y * (HALF_LEN_LEPTONS * 0.88f) + stbd_dir.Y * (HALF_WID_LEPTONS * 0.58f) },
				Normalize_Or(Rotate_World(lead_dir, stbd_rot), stbd_dir),
				cruise_k * stbd_wet_bias * 0.72f,
				0.34f,
				0.86f,
				false
			});
			push_jet(FaceJet{
				lead_face,
				Vec2{ lead_dir.X * (HALF_LEN_LEPTONS * 0.88f) + port_dir.X * (HALF_WID_LEPTONS * 0.58f),
					  lead_dir.Y * (HALF_LEN_LEPTONS * 0.88f) + port_dir.Y * (HALF_WID_LEPTONS * 0.58f) },
				Normalize_Or(Rotate_World(lead_dir, port_rot), port_dir),
				cruise_k * port_wet_bias * 0.72f,
				0.34f,
				0.86f,
				false
			});
			plan.FoamStrength = std::clamp(cruise_k * 0.42f, 0.0f, 0.48f);
			plan.FoamOffset = Vec2{ lead_dir.X * (HALF_LEN_LEPTONS * 0.70f), lead_dir.Y * (HALF_LEN_LEPTONS * 0.70f) };
			plan.FoamAxis = lead_dir;
			plan.FoamLengthScale = 0.88f;
			plan.FoamWidthScale = 0.95f;
			return(plan);
		}

		// Regime 4: Post-exit water shedding off wet lower flanks while pulling away onto land.
		if (st.WetCarry > 0.62f && s < 0.25f && speed_lpt > 0.9f) {
			plan.Regime = REGIME_SHED;
			float const shed_k = Smoothstep(0.62f, 1.0f, st.WetCarry) * std::clamp(speed_k * 0.55f, 0.16f, 0.48f);
			push_jet(FaceJet{
				FACE_STARBOARD,
				Vec2{ trail_dir.X * (HALF_LEN_LEPTONS * 0.35f) + stbd_dir.X * (HALF_WID_LEPTONS * 0.72f),
					  trail_dir.Y * (HALF_LEN_LEPTONS * 0.35f) + stbd_dir.Y * (HALF_WID_LEPTONS * 0.72f) },
				Normalize_Or(Vec2{ stbd_dir.X * 0.55f + trail_dir.X * 0.85f, stbd_dir.Y * 0.55f + trail_dir.Y * 0.85f }, trail_dir),
				shed_k,
				0.26f,
				0.72f,
				true
			});
			push_jet(FaceJet{
				FACE_PORT,
				Vec2{ trail_dir.X * (HALF_LEN_LEPTONS * 0.35f) + port_dir.X * (HALF_WID_LEPTONS * 0.72f),
					  trail_dir.Y * (HALF_LEN_LEPTONS * 0.35f) + port_dir.Y * (HALF_WID_LEPTONS * 0.72f) },
				Normalize_Or(Vec2{ port_dir.X * 0.55f + trail_dir.X * 0.85f, port_dir.Y * 0.55f + trail_dir.Y * 0.85f }, trail_dir),
				shed_k,
				0.26f,
				0.72f,
				true
			});
		}

		return(plan);
	}
}
