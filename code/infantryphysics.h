/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Deterministic integer fixed-point infantry collision, blast knockback, and slide physics.
// Zero engine dependencies and zero floating-point operations so every lockstep peer agrees bit-for-bit.

#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstdlib>

namespace InfantryPhysics
{
	inline constexpr int Q8 = 256;
	inline constexpr int Q12 = 4096;
	inline constexpr int CELL_LEPTONS = 256;
	inline constexpr int LEVEL_LEPTONS = 104;
	inline constexpr int GRAVITY_Q8 = 1536;
	inline constexpr int AIR_DRAG_PERMILLE = 985;
	inline constexpr int DRY_FRICTION_Q8 = 320;
	inline constexpr int MUD_FRICTION_Q8 = 210;
	inline constexpr int ICE_FRICTION_Q8 = 110;
	inline constexpr int NUDGE_FRICTION_Q8 = 128;
	inline constexpr int SLOPE_BIAS_Q8 = 112;
	inline constexpr int MAX_KNOCKBACK_TICKS = 48;
	inline constexpr int MAX_EXTENDED_KNOCKBACK_TICKS = 96;
	inline constexpr int HIT_COOLDOWN_FRAMES = 15;

	// round(sin(i * 2*pi / 256) * 4096), matching Dir256 where 0 = North (0,-1) and 64 = East (1,0).
	inline constexpr int16_t SIN_LUT_256[256] = {
		    0,  101,  201,  301,  401,  501,  601,  700,  799,  897,  995, 1092, 1189, 1285, 1380, 1474,
		 1567, 1660, 1751, 1842, 1931, 2019, 2106, 2191, 2276, 2359, 2440, 2520, 2598, 2675, 2751, 2824,
		 2896, 2967, 3035, 3102, 3166, 3229, 3290, 3349, 3406, 3461, 3513, 3564, 3612, 3659, 3703, 3745,
		 3784, 3822, 3857, 3889, 3920, 3948, 3973, 3996, 4017, 4036, 4052, 4065, 4076, 4085, 4091, 4095,
		 4096, 4095, 4091, 4085, 4076, 4065, 4052, 4036, 4017, 3996, 3973, 3948, 3920, 3889, 3857, 3822,
		 3784, 3745, 3703, 3659, 3612, 3564, 3513, 3461, 3406, 3349, 3290, 3229, 3166, 3102, 3035, 2967,
		 2896, 2824, 2751, 2675, 2598, 2520, 2440, 2359, 2276, 2191, 2106, 2019, 1931, 1842, 1751, 1660,
		 1567, 1474, 1380, 1285, 1189, 1092,  995,  897,  799,  700,  601,  501,  401,  301,  201,  101,
		    0, -101, -201, -301, -401, -501, -601, -700, -799, -897, -995,-1092,-1189,-1285,-1380,-1474,
		-1567,-1660,-1751,-1842,-1931,-2019,-2106,-2191,-2276,-2359,-2440,-2520,-2598,-2675,-2751,-2824,
		-2896,-2967,-3035,-3102,-3166,-3229,-3290,-3349,-3406,-3461,-3513,-3564,-3612,-3659,-3703,-3745,
		-3784,-3822,-3857,-3889,-3920,-3948,-3973,-3996,-4017,-4036,-4052,-4065,-4076,-4085,-4091,-4095,
		-4096,-4095,-4091,-4085,-4076,-4065,-4052,-4036,-4017,-3996,-3973,-3948,-3920,-3889,-3857,-3822,
		-3784,-3745,-3703,-3659,-3612,-3564,-3513,-3461,-3406,-3349,-3290,-3229,-3166,-3102,-3035,-2967,
		-2896,-2824,-2751,-2675,-2598,-2520,-2440,-2359,-2276,-2191,-2106,-2019,-1931,-1842,-1751,-1660,
		-1567,-1474,-1380,-1285,-1189,-1092, -995, -897, -799, -700, -601, -501, -401, -301, -201, -101,
	};

	enum Phase : uint8_t
	{
		PHASE_AIR = 0,
		PHASE_SLIDE = 1,
		PHASE_DONE = 2,
	};

	enum Mode : uint8_t
	{
		MODE_IMPACT = 0,
		MODE_BLAST = 1,
		MODE_NUDGE = 2,
	};

	enum class ContactKind : uint8_t
	{
		None = 0,
		AlliedNudge = 1,
		UnderHullCrush = 2,
		KineticRam = 3,
	};

	struct InfantryResist
	{
		int Mass;
		int DamagePermille;
		int KnockbackPermille;
	};

	struct VehicleContactInput
	{
		int VehX = 0;
		int VehY = 0;
		int Dir256 = 0;
		int SpeedLpt = 0;
		int VehMass = 1000;
		bool IsCrusher = false;
		bool IsTrain = false;
		bool IsHeavyHull = false;
		int VehicleId = 0;

		int SolX = 0;
		int SolY = 0;
		int SolMaxHp = 125;
		int SolCurHp = 125;
		bool IsCrushable = true;
		bool IsCyborg = false;
		bool IsDoggie = false;
		bool IsProneOrWebbed = false;
		bool IsAlly = false;
		int SoldierId = 0;
	};

	struct KnockbackState
	{
		int VxQ8 = 0;
		int VyQ8 = 0;
		int VzQ8 = 0;
		int RemX = 0;
		int RemY = 0;
		int RemZ = 0;
		uint8_t Phase = PHASE_DONE;
		uint8_t Mode = MODE_IMPACT;
		int8_t SpinDir = 1;
		int Tick = 0;
		int MaxTicks = 0;
		int StunFrames = 0;
		int StartGroundZ = 0;
	};

	struct ContactResult
	{
		ContactKind Kind = ContactKind::None;
		int Damage = 0;
		bool IsUnderHull = false;
		int VehicleSpeedKeepPermille = 1000;
		int RockPermille = 0;
		KnockbackState Impulse{};
	};

	struct BlastInput
	{
		int KnockbackOverride = -1;
		bool IsRocker = false;
		int InfDeath = 0;
		int CellSpreadCenti = 0;
		bool IsFire = false;
		bool IsEM = false;
		bool IsWebby = false;
		bool IsOrganic = false;
		bool IsContactBite = false;
		int RawStrength = 0;
		int ShownDamage = 0;
		int DistanceLeptons = 0;
		int RangeLeptons = 0;
		int Dx = 0;
		int Dy = 0;
		int KnockbackPermille = 1000;
		int TieSeed = 0;
	};

	struct StepTerrain
	{
		int GroundZ = 0;
		bool IsIce = false;
		int WetOrSnow01024 = 0;
		int Ramp = 0;
	};

	struct StepResult
	{
		int NewX = 0;
		int NewY = 0;
		int NewZ = 0;
		bool TouchedGround = false;
		bool Finished = false;
		int HorizSpeedQ8 = 0;
	};

	inline int Isqrt(int64_t n)
	{
		if (n <= 0) {
			return(0);
		}
		uint64_t value = static_cast<uint64_t>(n);
		uint64_t res = 0;
		uint64_t bit = uint64_t(1) << 62;
		while (bit > value) {
			bit >>= 2;
		}
		while (bit != 0) {
			if (value >= res + bit) {
				value -= res + bit;
				res = (res >> 1) + bit;
			} else {
				res >>= 1;
			}
			bit >>= 2;
		}
		return(static_cast<int>(res));
	}

	inline int Sin_Q12(int dir256)
	{
		return(SIN_LUT_256[dir256 & 0xFF]);
	}

	inline int Cos_Q12(int dir256)
	{
		return(SIN_LUT_256[(dir256 + 64) & 0xFF]);
	}

	// Dir256 forward vector in world XY (0 = North -> (0, -Q12), 64 = East -> (Q12, 0)).
	inline void Heading_Unit_Q12(int dir256, int & out_fx, int & out_fy)
	{
		out_fx = Sin_Q12(dir256);
		out_fy = -Cos_Q12(dir256);
	}

	inline int Heading_Dir256(int vx, int vy)
	{
		if (vx == 0 && vy == 0) {
			return(0);
		}
		int best_dir = 0;
		int64_t best_dot = INT64_MIN;
		for (int step = 0; step < 32; step++) {
			int const d = step * 8;
			int fx = 0;
			int fy = 0;
			Heading_Unit_Q12(d, fx, fy);
			int64_t const dot = int64_t(vx) * fx + int64_t(vy) * fy;
			if (dot > best_dot) {
				best_dot = dot;
				best_dir = d;
			}
		}
		return(best_dir);
	}

	inline int Effective_Vehicle_Mass(int weight_centi, int max_strength, bool is_train, bool is_harv_or_mcv, bool is_crusher, bool is_mech)
	{
		int const base = std::max(0, weight_centi) * 10;
		if (is_train) {
			return(5000);
		}
		if (is_harv_or_mcv) {
			return(std::clamp(std::max(base, 3800), 600, 5000));
		}
		if (is_crusher) {
			return(std::clamp(std::max(base, is_mech ? 2800 : 2600), 600, 5000));
		}
		return(std::clamp(base + std::max(0, max_strength), 650, 2100));
	}

	inline InfantryResist Infantry_Mass_And_Resist(int max_strength, bool is_cyborg, bool is_doggie)
	{
		if (is_cyborg) {
			if (max_strength > 350) {
				return(InfantryResist{420, 300, 400});
			}
			return(InfantryResist{280, 550, 600});
		}
		if (is_doggie) {
			return(InfantryResist{160, 850, 800});
		}
		return(InfantryResist{100, 1000, 1000});
	}

	inline void Normalize_Q12(int dx, int dy, int fallback_dir256, int & out_x, int & out_y)
	{
		int64_t const len_sq = int64_t(dx) * int64_t(dx) + int64_t(dy) * int64_t(dy);
		int const len = Isqrt(len_sq);
		if (len <= 0) {
			Heading_Unit_Q12(fallback_dir256, out_x, out_y);
			return;
		}
		out_x = static_cast<int>((int64_t(dx) * Q12) / len);
		out_y = static_cast<int>((int64_t(dy) * Q12) / len);
	}

	inline ContactResult Evaluate_Vehicle_Contact(VehicleContactInput const & in)
	{
		ContactResult out;
		if (in.SpeedLpt <= 0) {
			return(out);
		}

		int fx = 0;
		int fy = 0;
		Heading_Unit_Q12(in.Dir256, fx, fy);
		int const rx = -fy;
		int const ry = fx;

		int const dx = in.SolX - in.VehX;
		int const dy = in.SolY - in.VehY;
		int const along = static_cast<int>((int64_t(dx) * fx + int64_t(dy) * fy) / Q12);
		int const lateral = static_cast<int>((int64_t(dx) * rx + int64_t(dy) * ry) / Q12);
		int const max_lat = (in.IsTrain || in.IsHeavyHull) ? 144 : 132;
		int const speed = std::clamp(in.SpeedLpt, 1, 40);
		InfantryResist const resist = Infantry_Mass_And_Resist(in.SolMaxHp, in.IsCyborg, in.IsDoggie);

		// Allied vehicles gently side-step allies in their lane with zero damage and no stun.
		if (in.IsAlly && !in.IsTrain) {
			if (along < -16 || along > 136 || std::abs(lateral) > 96) {
				return(out);
			}
			int const side = (lateral != 0) ? (lateral > 0 ? 1 : -1) : (((in.VehicleId ^ in.SoldierId) & 1) ? 1 : -1);
			int nx = 0;
			int ny = 0;
			Normalize_Q12((fx * 20) / 100 + side * rx, (fy * 20) / 100 + side * ry, (in.Dir256 + (side > 0 ? 64 : 192)) & 0xFF, nx, ny);
			int const clear_need = std::clamp(132 - std::abs(lateral), 56, 132);
			int const h_speed_q8 = (8 + (clear_need * 4) / 132) * Q8;
			out.Kind = ContactKind::AlliedNudge;
			out.Damage = 0;
			out.VehicleSpeedKeepPermille = 970;
			out.RockPermille = 0;
			out.Impulse.VxQ8 = static_cast<int>((int64_t(nx) * h_speed_q8) / Q12);
			out.Impulse.VyQ8 = static_cast<int>((int64_t(ny) * h_speed_q8) / Q12);
			out.Impulse.VzQ8 = 0;
			out.Impulse.Phase = PHASE_SLIDE;
			out.Impulse.Mode = MODE_NUDGE;
			out.Impulse.SpinDir = static_cast<int8_t>(side);
			out.Impulse.MaxTicks = 11 + (clear_need * 6) / 132;
			out.Impulse.StunFrames = 0;
			return(out);
		}

		if (along < -84 || along > 140 || std::abs(lateral) > max_lat) {
			return(out);
		}

		bool const crusher = in.IsCrusher || in.IsTrain;
		bool const centerline = std::abs(lateral) <= 58 || in.IsProneOrWebbed || in.IsTrain;
		if (crusher && in.IsCrushable && centerline) {
			out.Kind = ContactKind::UnderHullCrush;
			out.Damage = std::max(in.SolCurHp + 50, in.SolMaxHp * 2);
			out.IsUnderHull = !in.IsTrain;
			out.VehicleSpeedKeepPermille = in.IsTrain ? 1000 : 920;
			out.RockPermille = in.IsTrain ? 0 : 350;
			int const side = (lateral != 0) ? (lateral > 0 ? 1 : -1) : (((in.VehicleId ^ in.SoldierId) & 1) ? 1 : -1);
			if (in.IsTrain) {
				int nx = 0;
				int ny = 0;
				Normalize_Q12(fx + (side * rx * 55) / 100, fy + (side * ry * 55) / 100, in.Dir256, nx, ny);
				int const h_speed_q8 = std::clamp(28 + speed / 3, 28, 38) * Q8;
				out.Impulse.VxQ8 = static_cast<int>((int64_t(nx) * h_speed_q8) / Q12);
				out.Impulse.VyQ8 = static_cast<int>((int64_t(ny) * h_speed_q8) / Q12);
				out.Impulse.VzQ8 = 16 * Q8;
				out.Impulse.MaxTicks = 30;
			} else {
				int const h_speed_q8 = std::clamp(6 + speed / 3, 6, 10) * Q8;
				out.Impulse.VxQ8 = static_cast<int>((int64_t(fx) * h_speed_q8) / Q12);
				out.Impulse.VyQ8 = static_cast<int>((int64_t(fy) * h_speed_q8) / Q12);
				out.Impulse.VzQ8 = 2 * Q8;
				out.Impulse.MaxTicks = 12;
			}
			out.Impulse.Phase = PHASE_AIR;
			out.Impulse.Mode = MODE_IMPACT;
			out.Impulse.SpinDir = static_cast<int8_t>(side);
			out.Impulse.StunFrames = 40;
			return(out);
		}

		// Non-crushers need meaningful forward speed to ram enemy infantry.
		if (!crusher && speed < 3) {
			return(out);
		}

		int const side = (lateral != 0) ? (lateral > 0 ? 1 : -1) : (((in.VehicleId ^ in.SoldierId) & 1) ? 1 : -1);
		int nx = 0;
		int ny = 0;
		Normalize_Q12((fx * 35) / 100 + (side * rx * 92) / 100, (fy * 35) / 100 + (side * ry * 92) / 100, (in.Dir256 + (side > 0 ? 64 : 192)) & 0xFF, nx, ny);

		int raw_dmg = static_cast<int>((int64_t(in.VehMass) * (8 + (speed * speed) / 2)) / 320);
		int dmg = static_cast<int>((int64_t(raw_dmg) * resist.DamagePermille) / 1000);
		int h_speed_q8 = 0;
		int vz_q8 = 0;
		int stun = 0;
		int keep = 800;
		int rock = 500;
		int max_ticks = 28;

		if (in.IsCyborg) {
			if (crusher) {
				dmg = std::clamp(dmg, 35, 75);
				h_speed_q8 = static_cast<int>((int64_t(16 + std::min(speed, 12) / 2) * Q8 * resist.KnockbackPermille) / 1000);
				vz_q8 = (7 * Q8 * resist.KnockbackPermille) / 1000;
				stun = 26;
				keep = 650;
				rock = 900;
			} else {
				dmg = std::clamp(dmg / 3, 8, 18);
				h_speed_q8 = static_cast<int>((int64_t(10 + std::min(speed, 12) / 3) * Q8 * resist.KnockbackPermille) / 1000);
				vz_q8 = (4 * Q8 * resist.KnockbackPermille) / 1000;
				stun = 14;
				keep = 450;
				rock = 1000;
				max_ticks = 18;
			}
		} else if (crusher) {
			dmg = std::clamp(dmg, 45, 90);
			h_speed_q8 = static_cast<int>((int64_t(20 + std::min(speed, 12) / 2) * Q8 * resist.KnockbackPermille) / 1000);
			vz_q8 = 11 * Q8;
			stun = 42;
			keep = 880;
			rock = 450;
		} else {
			dmg = std::clamp(dmg, 25, 55);
			h_speed_q8 = static_cast<int>((int64_t(18 + std::min(speed, 14) / 2) * Q8 * resist.KnockbackPermille) / 1000);
			vz_q8 = 9 * Q8;
			stun = 36;
			keep = std::clamp(760 - (speed * 6), 680, 750);
			rock = 750;
		}

		out.Kind = ContactKind::KineticRam;
		out.Damage = std::max(1, dmg);
		out.VehicleSpeedKeepPermille = keep;
		out.RockPermille = rock;
		out.Impulse.VxQ8 = static_cast<int>((int64_t(nx) * h_speed_q8) / Q12);
		out.Impulse.VyQ8 = static_cast<int>((int64_t(ny) * h_speed_q8) / Q12);
		out.Impulse.VzQ8 = std::max(2 * Q8, vz_q8);
		out.Impulse.Phase = PHASE_AIR;
		out.Impulse.Mode = MODE_IMPACT;
		out.Impulse.SpinDir = static_cast<int8_t>(side);
		out.Impulse.MaxTicks = max_ticks;
		out.Impulse.StunFrames = stun;
		return(out);
	}

	inline bool Evaluate_Blast_Impulse(BlastInput const & in, KnockbackState & out)
	{
		out = KnockbackState{};
		bool eligible = false;
		int scale_pct = 100;
		if (in.KnockbackOverride == 0) {
			return(false);
		} else if (in.KnockbackOverride > 0) {
			eligible = true;
			scale_pct = std::clamp(in.KnockbackOverride, 1, 300);
		} else if (!in.IsFire && !in.IsEM && !in.IsWebby && !in.IsOrganic) {
			eligible = in.IsRocker || (in.InfDeath == 2 && in.CellSpreadCenti >= 50) || in.IsContactBite;
		}
		if (!eligible) {
			return(false);
		}

		int const range = std::max(in.RangeLeptons, CELL_LEPTONS);
		int const dist = std::clamp(in.DistanceLeptons, 0, range);
		int const falloff_pm = std::clamp(((range - dist) * 700) / range + 300, 300, 1000);
		int const power = in.IsContactBite ? std::max(in.RawStrength * 8, 95) : std::max(in.RawStrength, in.ShownDamage);
		if (power <= 0) {
			return(false);
		}

		int base_speed_q8 = 0;
		if (in.IsContactBite) {
			base_speed_q8 = 14 * Q8;
		} else {
			base_speed_q8 = std::clamp((power * 16 * Q8) / 100, 0, 32 * Q8);
		}
		int64_t scaled = int64_t(base_speed_q8) * falloff_pm * in.KnockbackPermille * scale_pct;
		int const h_speed_q8 = std::clamp(static_cast<int>(scaled / (1000LL * 1000LL * 100LL)), 0, 34 * Q8);
		if (h_speed_q8 < 3 * Q8) {
			return(false);
		}

		int nx = 0;
		int ny = 0;
		if (in.Dx == 0 && in.Dy == 0) {
			Heading_Unit_Q12((in.TieSeed * 37) & 0xFF, nx, ny);
		} else {
			Normalize_Q12(in.Dx, in.Dy, (in.TieSeed * 37) & 0xFF, nx, ny);
		}

		out.VxQ8 = static_cast<int>((int64_t(nx) * h_speed_q8) / Q12);
		out.VyQ8 = static_cast<int>((int64_t(ny) * h_speed_q8) / Q12);
		out.VzQ8 = std::clamp((h_speed_q8 * 55) / 100, 4 * Q8, 16 * Q8);
		out.Phase = PHASE_AIR;
		out.Mode = MODE_BLAST;
		out.SpinDir = static_cast<int8_t>((nx != 0 ? (nx > 0 ? 1 : -1) : ((in.TieSeed & 1) ? 1 : -1)));
		out.MaxTicks = std::clamp(12 + h_speed_q8 / Q8, 12, 36);
		out.StunFrames = std::clamp(18 + h_speed_q8 / (Q8 / 2), 18, 48);
		return(true);
	}

	inline void Ramp_Downhill_Bias_Q8(int ramp, int & ax_q8, int & ay_q8)
	{
		ax_q8 = 0;
		ay_q8 = 0;
		switch (ramp) {
			case 1: ay_q8 = SLOPE_BIAS_Q8; break;
			case 2: ax_q8 = -SLOPE_BIAS_Q8; break;
			case 3: ay_q8 = -SLOPE_BIAS_Q8; break;
			case 4: ax_q8 = SLOPE_BIAS_Q8; break;
			default: break;
		}
	}

	inline int Compute_Wall_Slam_Damage(int horiz_speed_q8, uint8_t mode, int damage_permille)
	{
		if (mode == MODE_NUDGE || horiz_speed_q8 <= 0) {
			return(0);
		}
		int const base = std::clamp((horiz_speed_q8 * 14) / Q8 / 4, 0, 75);
		return(static_cast<int>((int64_t(base) * std::clamp(damage_permille, 0, 2000)) / 1000));
	}

	inline int Compute_Fall_Damage(int drop_z, int level_leptons, int max_hp)
	{
		int const lvl = std::max(1, level_leptons);
		int const levels = drop_z / lvl;
		if (levels < 2 || max_hp <= 0) {
			return(0);
		}
		if (levels >= 4) {
			return(max_hp * 2);
		}
		if (levels == 3) {
			return(std::max(1, (max_hp * 70) / 100));
		}
		return(std::max(1, (max_hp * 35) / 100));
	}

	inline StepResult Step_Knockback_Tick(KnockbackState & s, int cur_x, int cur_y, int cur_z, StepTerrain const & terrain)
	{
		StepResult out;
		out.NewX = cur_x;
		out.NewY = cur_y;
		out.NewZ = cur_z;
		if (s.Phase == PHASE_DONE) {
			out.Finished = true;
			return(out);
		}

		s.Tick++;
		int const max_ticks = std::clamp(s.MaxTicks > 0 ? s.MaxTicks : MAX_KNOCKBACK_TICKS, 1, MAX_EXTENDED_KNOCKBACK_TICKS);

		if (s.Phase == PHASE_AIR) {
			s.VzQ8 -= GRAVITY_Q8;
			s.VxQ8 = static_cast<int>((int64_t(s.VxQ8) * AIR_DRAG_PERMILLE) / 1000);
			s.VyQ8 = static_cast<int>((int64_t(s.VyQ8) * AIR_DRAG_PERMILLE) / 1000);
		} else if (s.Phase == PHASE_SLIDE) {
			if (s.Mode != MODE_NUDGE) {
				int bx = 0;
				int by = 0;
				Ramp_Downhill_Bias_Q8(terrain.Ramp, bx, by);
				s.VxQ8 += bx;
				s.VyQ8 += by;
			}

			int const h_spd = Isqrt(int64_t(s.VxQ8) * int64_t(s.VxQ8) + int64_t(s.VyQ8) * int64_t(s.VyQ8));
			int const decel = (s.Mode == MODE_NUDGE)
				? NUDGE_FRICTION_Q8
				: (terrain.IsIce ? ICE_FRICTION_Q8 : (terrain.WetOrSnow01024 > 256 ? MUD_FRICTION_Q8 : DRY_FRICTION_Q8));
			if (h_spd <= decel) {
				s.VxQ8 = 0;
				s.VyQ8 = 0;
			} else {
				int const next_spd = h_spd - decel;
				s.VxQ8 = static_cast<int>((int64_t(s.VxQ8) * next_spd) / h_spd);
				s.VyQ8 = static_cast<int>((int64_t(s.VyQ8) * next_spd) / h_spd);
			}
			s.VzQ8 = 0;
		}

		int const tot_x = s.VxQ8 + s.RemX;
		int const tot_y = s.VyQ8 + s.RemY;
		int const tot_z = s.VzQ8 + s.RemZ;
		int const dx = tot_x / Q8;
		int const dy = tot_y / Q8;
		int const dz = tot_z / Q8;
		s.RemX = tot_x - dx * Q8;
		s.RemY = tot_y - dy * Q8;
		s.RemZ = tot_z - dz * Q8;

		out.NewX = cur_x + dx;
		out.NewY = cur_y + dy;
		out.NewZ = cur_z + dz;
		out.HorizSpeedQ8 = Isqrt(int64_t(s.VxQ8) * int64_t(s.VxQ8) + int64_t(s.VyQ8) * int64_t(s.VyQ8));

		if (s.Phase == PHASE_AIR && out.NewZ <= terrain.GroundZ) {
			out.NewZ = terrain.GroundZ;
			s.VzQ8 = 0;
			s.RemZ = 0;
			out.TouchedGround = true;
			if (s.Mode == MODE_NUDGE || out.HorizSpeedQ8 < 2 * Q8) {
				s.Phase = PHASE_DONE;
			} else {
				s.Phase = PHASE_SLIDE;
			}
		} else if (s.Phase == PHASE_SLIDE) {
			if (s.Mode != MODE_NUDGE && out.NewZ > terrain.GroundZ + LEVEL_LEPTONS / 2) {
				// Slid off a bridge deck or cliff edge; switch back to airborne drop.
				s.Phase = PHASE_AIR;
			} else {
				out.NewZ = terrain.GroundZ;
				int const stop_q8 = (s.Mode == MODE_NUDGE) ? (2 * Q8) : Q8;
				if (out.HorizSpeedQ8 < stop_q8) {
					s.Phase = PHASE_DONE;
				}
			}
		}

		if (s.Tick >= max_ticks) {
			s.Phase = PHASE_DONE;
			out.NewZ = terrain.GroundZ;
			s.VxQ8 = 0;
			s.VyQ8 = 0;
			s.VzQ8 = 0;
		}
		out.Finished = (s.Phase == PHASE_DONE);
		return(out);
	}
}
