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
#include <cctype>
#include <cmath>
#include <cstdint>

/*
 * Render-only specialty vehicle lighting for the Tokyo Blue-Zone street fleet:
 *   - TKKOBV (Koban-EV panda patrol): alternating crimson/blue-white roof patlite + rear responder blue LED
 *   - TKSHOB (Keishobo-30 alley rescue): dual alternating crimson/vermilion fire-rescue roof lightbar
 *   - TKAMBU (HiMedic-30 ambulance): alternating crimson/ice-white fore LED patlite + aft crimson roof beacon
 *   - TKTAXI (Andon-Glider hover-taxi): warm amber dorsal andon rooftop lantern + cyan hover-skirt underglow
 *   - TKSHTL (Kaze-Loop hover-shuttle): cyan hover-skirt ground underglow + dual-end cyan lightblade flares
 *   - TKCLNR (Hibiki-Sweep sonic neutralizer): forward UV/cyan hover apron + plasma drums + amber sweep strobe
 *   - TKMAIV (Kiri-Yellow quad-track rig): Doctor Yellow amber roof inspection warning strobe
 *
 * Pure render-only math (no engine types, no simulation state, no RNG, unit-tested).
 */
namespace TokyoVehLight
{
	inline constexpr int MAX_EMITTERS = 3;

	struct Emitter
	{
		int FwdLeptons = 0;				// Along PrimaryFacing (+ forward, - aft).
		int SideLeptons = 0;			// Along Right_90 (+ right, - left).
		int HeightLeptons = 0;			// Above ground (excluding unit AGL).
		float R = 0.0f;
		float G = 0.0f;
		float B = 0.0f;
		float FlareStrength = 0.0f;		// 0..1 optical flare intensity (0 = no flare).
		float FlareRadiusPx = 0.0f;		// Flare radius in tactical pixels.
		float GroundStrength = 0.0f;	// 0..1 ground wash intensity (0 = no ground glow).
		float GroundReach = 0.0f;		// Ground glow reach in leptons.
		bool Streak = false;			// Horizontal anamorphic streak flag on bright strobes.
	};

	struct Result
	{
		int Count = 0;
		Emitter Emitters[MAX_EMITTERS] = {};
	};

	inline bool Name_Equals(char const * a, char const * b)
	{
		if (a == nullptr || b == nullptr) {
			return false;
		}
		while (*a != '\0' && *b != '\0') {
			if (std::tolower(static_cast<unsigned char>(*a)) != std::tolower(static_cast<unsigned char>(*b))) {
				return false;
			}
			++a;
			++b;
		}
		return *a == '\0' && *b == '\0';
	}

	inline bool Is_Street_Hover(char const * name)
	{
		return Name_Equals(name, "TKTAXI") || Name_Equals(name, "TKSHTL");
	}

	inline bool Has_Specialty_Lights(char const * name)
	{
		return Name_Equals(name, "TKKOBV")
			|| Name_Equals(name, "TKSHOB")
			|| Name_Equals(name, "TKAMBU")
			|| Name_Equals(name, "TKTAXI")
			|| Name_Equals(name, "TKSHTL")
			|| Name_Equals(name, "TKCLNR")
			|| Name_Equals(name, "TKMAIV");
	}

	// Rear bumper visibility attenuation [0, 1] for Tiberian Sun isometric Dir256 facing
	// (0=N, 64=E, 96=SE toward camera, 128=S, 192=W, 224=NW away from camera).
	// Matches HeadlightLook::Facing_Flare_Gain(back_x, back_y, false): returns 1.0 when
	// driving away (NW/N/W, rear facing camera) and smoothly fades to 0.0 when driving
	// toward the camera (SE/S/E, rear occluded by hood/cab).
	inline float Rear_Facing_Gain(int facing_dir256)
	{
		int const wrapped = ((facing_dir256 % 256) + 256) % 256;
		float const theta = static_cast<float>(wrapped) * (6.28318530718f / 256.0f);
		float const back_x = -std::sin(theta);
		float const back_y = std::cos(theta);
		float const toward = (back_x + back_y) * 0.70710678f;
		float const t = std::clamp((toward + 0.18f) / 0.73f, 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}

	// Crisp automotive amber turn-signal blinker pulse (0..1); softens cleanly in calm mode.
	inline float Blinker_Wave(double game_s, float hz, float phase, bool calm)
	{
		double const cyc = std::fmod(std::max(0.0, game_s) * double(hz) + double(phase), 1.0);
		float const f = static_cast<float>(cyc < 0.0 ? cyc + 1.0 : cyc);
		if (calm) {
			return 0.20f + 0.80f * (0.5f + 0.5f * std::sin(f * 6.2831853f));
		}
		if (f < 0.06f) {
			return f / 0.06f;
		}
		if (f < 0.46f) {
			return 1.0f;
		}
		if (f < 0.54f) {
			return (0.54f - f) / 0.08f;
		}
		return 0.0f;
	}

	// Smooth alternating flash pulse (0..1); softens cleanly in calm mode.
	inline float Strobe_Wave(double game_s, float hz, float phase, bool calm)
	{
		double const cyc = std::fmod(std::max(0.0, game_s) * double(hz) + double(phase), 1.0);
		float const f = static_cast<float>(cyc < 0.0 ? cyc + 1.0 : cyc);
		if (calm) {
			return 0.35f + 0.65f * (0.5f + 0.5f * std::sin(f * 6.2831853f));
		}
		// Double-blip Japanese LED patlite envelope on the active half-cycle.
		if (f < 0.48f) {
			float const u = f / 0.48f;
			float const b1 = std::exp(-std::pow((u - 0.25f) / 0.16f, 2.0f));
			float const b2 = std::exp(-std::pow((u - 0.72f) / 0.16f, 2.0f));
			return std::clamp(std::max(b1, b2 * 0.88f), 0.0f, 1.0f);
		}
		return 0.06f;
	}

	inline Result Evaluate(char const * name, double game_s, uint32_t unit_hash, float night_level, float emp_mul, bool active, bool calm)
	{
		Result out;
		if (name == nullptr || emp_mul <= 0.002f) {
			return out;
		}
		float const night = std::clamp(night_level, 0.0f, 1.0f);
		float const emp = std::clamp(emp_mul, 0.0f, 1.0f);
		float const phase = static_cast<float>(unit_hash & 255u) / 255.0f;
		// Emergency & transit accents stay softly readable at dusk/storm and reach full punch at night.
		float const vis_emerg = (0.28f + 0.72f * night) * (active ? 1.0f : 0.62f) * emp;
		float const vis_night = (0.14f + 0.86f * night) * emp;

		if (Name_Equals(name, "TKKOBV")) {
			float const red_p = Strobe_Wave(game_s, calm ? 0.65f : 1.85f, phase, calm);
			float const blu_p = Strobe_Wave(game_s, calm ? 0.65f : 1.85f, phase + 0.5f, calm);

			// Left patlite pod: crimson red flash + soft red ground wash.
			Emitter & e0 = out.Emitters[out.Count++];
			e0.FwdLeptons = 14;
			e0.SideLeptons = -18;
			e0.HeightLeptons = 82;
			e0.R = 1.00f; e0.G = 0.10f; e0.B = 0.08f;
			e0.FlareStrength = std::clamp(0.92f * red_p * vis_emerg, 0.0f, 1.0f);
			e0.FlareRadiusPx = 2.45f;
			e0.GroundStrength = std::clamp(0.30f * red_p * vis_emerg, 0.0f, 0.45f);
			e0.GroundReach = 155.0f;
			e0.Streak = !calm && red_p > 0.65f;

			// Right patlite pod: alternating crimson/white-blue pulse + cool ground reflection.
			Emitter & e1 = out.Emitters[out.Count++];
			e1.FwdLeptons = 14;
			e1.SideLeptons = 18;
			e1.HeightLeptons = 82;
			e1.R = 0.22f; e1.G = 0.58f; e1.B = 1.00f;
			e1.FlareStrength = std::clamp(0.86f * blu_p * vis_emerg, 0.0f, 1.0f);
			e1.FlareRadiusPx = 2.30f;
			e1.GroundStrength = std::clamp(0.24f * blu_p * vis_emerg, 0.0f, 0.40f);
			e1.GroundReach = 145.0f;
			e1.Streak = !calm && blu_p > 0.65f;

			// Rear blue responder beacon on roof tail.
			Emitter & e2 = out.Emitters[out.Count++];
			e2.FwdLeptons = -55;
			e2.SideLeptons = 0;
			e2.HeightLeptons = 80;
			e2.R = 0.14f; e2.G = 0.50f; e2.B = 1.00f;
			e2.FlareStrength = std::clamp((0.35f + 0.55f * blu_p) * vis_emerg, 0.0f, 1.0f);
			e2.FlareRadiusPx = 1.75f;
			e2.GroundStrength = 0.0f;
			e2.GroundReach = 0.0f;
			return out;
		}

		if (Name_Equals(name, "TKSHOB")) {
			float const l_p = Strobe_Wave(game_s, calm ? 0.70f : 2.15f, phase, calm);
			float const r_p = Strobe_Wave(game_s, calm ? 0.70f : 2.15f, phase + 0.5f, calm);

			Emitter & e0 = out.Emitters[out.Count++];
			e0.FwdLeptons = 72;
			e0.SideLeptons = -22;
			e0.HeightLeptons = 92;
			e0.R = 1.00f; e0.G = 0.14f; e0.B = 0.06f;
			e0.FlareStrength = std::clamp(0.95f * l_p * vis_emerg, 0.0f, 1.0f);
			e0.FlareRadiusPx = 2.60f;
			e0.GroundStrength = std::clamp(0.32f * l_p * vis_emerg, 0.0f, 0.45f);
			e0.GroundReach = 175.0f;
			e0.Streak = !calm && l_p > 0.65f;

			Emitter & e1 = out.Emitters[out.Count++];
			e1.FwdLeptons = 72;
			e1.SideLeptons = 22;
			e1.HeightLeptons = 92;
			e1.R = 1.00f; e1.G = 0.24f; e1.B = 0.10f;
			e1.FlareStrength = std::clamp(0.92f * r_p * vis_emerg, 0.0f, 1.0f);
			e1.FlareRadiusPx = 2.50f;
			e1.GroundStrength = std::clamp(0.28f * r_p * vis_emerg, 0.0f, 0.45f);
			e1.GroundReach = 170.0f;
			e1.Streak = !calm && r_p > 0.65f;
			return out;
		}

		if (Name_Equals(name, "TKAMBU")) {
			float const r_p = Strobe_Wave(game_s, calm ? 0.65f : 2.10f, phase, calm);
			float const w_p = Strobe_Wave(game_s, calm ? 0.65f : 2.10f, phase + 0.5f, calm);

			// Fore left crimson LED patlite wing + red ground wash.
			Emitter & e0 = out.Emitters[out.Count++];
			e0.FwdLeptons = 69;
			e0.SideLeptons = -22;
			e0.HeightLeptons = 88;
			e0.R = 1.00f; e0.G = 0.12f; e0.B = 0.14f;
			e0.FlareStrength = std::clamp(0.94f * r_p * vis_emerg, 0.0f, 1.0f);
			e0.FlareRadiusPx = 2.50f;
			e0.GroundStrength = std::clamp(0.28f * r_p * vis_emerg, 0.0f, 0.42f);
			e0.GroundReach = 165.0f;
			e0.Streak = !calm && r_p > 0.62f;

			// Fore right ice-white EMS strobe wing alternating out of phase.
			Emitter & e1 = out.Emitters[out.Count++];
			e1.FwdLeptons = 69;
			e1.SideLeptons = 22;
			e1.HeightLeptons = 88;
			e1.R = 0.94f; e1.G = 0.98f; e1.B = 1.00f;
			e1.FlareStrength = std::clamp(0.90f * w_p * vis_emerg, 0.0f, 1.0f);
			e1.FlareRadiusPx = 2.35f;
			e1.GroundStrength = std::clamp(0.24f * w_p * vis_emerg, 0.0f, 0.38f);
			e1.GroundReach = 150.0f;
			e1.Streak = !calm && w_p > 0.62f;

			// Aft roof crimson warning bar.
			Emitter & e2 = out.Emitters[out.Count++];
			e2.FwdLeptons = -90;
			e2.SideLeptons = 0;
			e2.HeightLeptons = 88;
			e2.R = 1.00f; e2.G = 0.12f; e2.B = 0.14f;
			e2.FlareStrength = std::clamp((0.30f + 0.62f * r_p) * vis_emerg, 0.0f, 1.0f);
			e2.FlareRadiusPx = 2.05f;
			e2.GroundStrength = 0.0f;
			e2.GroundReach = 0.0f;
			return out;
		}

		if (Name_Equals(name, "TKTAXI")) {
			float const hum = 0.90f + 0.10f * std::sin(static_cast<float>(game_s) * 3.2f + phase * 6.2831853f);

			// Warm amber dorsal andon rooftop sign.
			Emitter & e0 = out.Emitters[out.Count++];
			e0.FwdLeptons = -9;
			e0.SideLeptons = 0;
			e0.HeightLeptons = 68;
			e0.R = 1.00f; e0.G = 0.72f; e0.B = 0.16f;
			e0.FlareStrength = std::clamp(0.76f * vis_night, 0.0f, 1.0f);
			e0.FlareRadiusPx = 2.05f;
			e0.GroundStrength = 0.0f;
			e0.GroundReach = 0.0f;

			// Subtle cool cyan catamaran hover-skirt underglow on wet asphalt.
			Emitter & e1 = out.Emitters[out.Count++];
			e1.FwdLeptons = 0;
			e1.SideLeptons = 0;
			e1.HeightLeptons = 8;
			e1.R = 0.14f; e1.G = 0.88f; e1.B = 1.00f;
			e1.FlareStrength = 0.0f;
			e1.GroundStrength = std::clamp(0.26f * hum * vis_night * (active ? 1.0f : 0.75f), 0.0f, 0.40f);
			e1.GroundReach = 148.0f;
			return out;
		}

		if (Name_Equals(name, "TKSHTL")) {
			float const hum = 0.92f + 0.08f * std::sin(static_cast<float>(game_s) * 2.8f + phase * 6.2831853f);

			// Cyan maglev/hover-skirt ground underglow.
			Emitter & e0 = out.Emitters[out.Count++];
			e0.FwdLeptons = 0;
			e0.SideLeptons = 0;
			e0.HeightLeptons = 8;
			e0.R = 0.16f; e0.G = 0.90f; e0.B = 1.00f;
			e0.FlareStrength = 0.0f;
			e0.GroundStrength = std::clamp(0.30f * hum * vis_night * (active ? 1.0f : 0.78f), 0.0f, 0.42f);
			e0.GroundReach = 195.0f;

			// Twin cyan lightblade accents fore & aft.
			Emitter & e1 = out.Emitters[out.Count++];
			e1.FwdLeptons = 118;
			e1.SideLeptons = 0;
			e1.HeightLeptons = 26;
			e1.R = 0.24f; e1.G = 0.94f; e1.B = 1.00f;
			e1.FlareStrength = std::clamp(0.62f * vis_night, 0.0f, 1.0f);
			e1.FlareRadiusPx = 1.80f;

			Emitter & e2 = out.Emitters[out.Count++];
			e2.FwdLeptons = -118;
			e2.SideLeptons = 0;
			e2.HeightLeptons = 26;
			e2.R = 0.24f; e2.G = 0.94f; e2.B = 1.00f;
			e2.FlareStrength = std::clamp(0.56f * vis_night, 0.0f, 1.0f);
			e2.FlareRadiusPx = 1.70f;
			return out;
		}

		if (Name_Equals(name, "TKCLNR")) {
			float const pulse = 0.85f + 0.15f * std::sin(static_cast<float>(game_s) * 4.2f + phase * 6.2831853f);
			float const amb = Strobe_Wave(game_s, calm ? 0.55f : 1.35f, phase, calm);

			// Forward UV/cyan sweep apron ground underglow.
			Emitter & e0 = out.Emitters[out.Count++];
			e0.FwdLeptons = 94;
			e0.SideLeptons = 0;
			e0.HeightLeptons = 10;
			e0.R = 0.14f; e0.G = 0.92f; e0.B = 1.00f;
			e0.FlareStrength = std::clamp(0.55f * pulse * vis_night, 0.0f, 1.0f);
			e0.FlareRadiusPx = 1.90f;
			e0.GroundStrength = std::clamp(0.32f * pulse * vis_night * (active ? 1.0f : 0.70f), 0.0f, 0.45f);
			e0.GroundReach = 142.0f;

			// Aft cyan pressurized containment drums flare.
			Emitter & e1 = out.Emitters[out.Count++];
			e1.FwdLeptons = -66;
			e1.SideLeptons = 0;
			e1.HeightLeptons = 74;
			e1.R = 0.22f; e1.G = 0.95f; e1.B = 1.00f;
			e1.FlareStrength = std::clamp(0.66f * pulse * vis_night, 0.0f, 1.0f);
			e1.FlareRadiusPx = 2.00f;

			// Municipal amber work-zone strobe on deck collar.
			Emitter & e2 = out.Emitters[out.Count++];
			e2.FwdLeptons = -20;
			e2.SideLeptons = 0;
			e2.HeightLeptons = 82;
			e2.R = 1.00f; e2.G = 0.68f; e2.B = 0.12f;
			e2.FlareStrength = std::clamp(0.76f * amb * vis_emerg, 0.0f, 1.0f);
			e2.FlareRadiusPx = 1.85f;
			e2.GroundStrength = std::clamp(0.16f * amb * vis_emerg, 0.0f, 0.30f);
			e2.GroundReach = 125.0f;
			return out;
		}

		if (Name_Equals(name, "TKMAIV")) {
			float const amb = Strobe_Wave(game_s, calm ? 0.55f : 1.40f, phase, calm);

			// Doctor Yellow amber inspection strobe atop turret mast.
			Emitter & e0 = out.Emitters[out.Count++];
			e0.FwdLeptons = -10;
			e0.SideLeptons = 0;
			e0.HeightLeptons = 90;
			e0.R = 1.00f; e0.G = 0.72f; e0.B = 0.12f;
			e0.FlareStrength = std::clamp(0.84f * amb * vis_emerg, 0.0f, 1.0f);
			e0.FlareRadiusPx = 2.25f;
			e0.GroundStrength = std::clamp(0.24f * amb * vis_emerg, 0.0f, 0.38f);
			e0.GroundReach = 155.0f;
			e0.Streak = !calm && amb > 0.70f;
			return out;
		}

		return out;
	}
}	// namespace TokyoVehLight
