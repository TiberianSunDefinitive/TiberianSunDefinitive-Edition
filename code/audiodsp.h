/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Pure, allocation-free, real-time-safe DSP primitives for spatial audio, biome-adaptive
// outdoor reverb, headphone crossfeed, concussion blast wave, comms voice coloration,
// mid-range announcer presence scoop, master bus compressor/limiter, and mix presets.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace AudioDsp {

	constexpr float PI = 3.14159265358979323846f;
	constexpr float TWO_PI = 6.28318530717958647692f;

	enum AcousticSpace {
		SPACE_TEMPERATE = 0,
		SPACE_SNOW,
		SPACE_DESERT,
		SPACE_URBAN,
		SPACE_CAVE,
		SPACE_COUNT
	};

	enum MixPreset {
		MIX_STANDARD = 0,
		MIX_CINEMATIC,
		MIX_COMPETITIVE,
		MIX_HEADPHONES_NIGHT,
		MIX_COUNT
	};

	struct MixPresetParams {
		float ReverbScale;
		float ConcussionScale;
		float BiomeDuckDb;
		bool CrossfeedOn;
		float LimiterThresholdDb;
		float LimiterRatio;
		float AmbienceScale;
		float MidScoopDb;
	};

	inline MixPresetParams Preset_Params(MixPreset preset)
	{
		switch (preset) {
			case MIX_CINEMATIC:
				return MixPresetParams{1.35f, 1.35f, -3.5f, false, -2.5f, 3.0f, 1.15f, -3.0f};
			case MIX_COMPETITIVE:
				return MixPresetParams{0.35f, 0.25f, -6.5f, false, -3.5f, 4.5f, 0.72f, -5.5f};
			case MIX_HEADPHONES_NIGHT:
				return MixPresetParams{0.85f, 0.60f, -4.5f, true, -6.0f, 6.0f, 0.90f, -4.0f};
			case MIX_STANDARD:
			default:
				return MixPresetParams{1.00f, 1.00f, -4.0f, false, -3.0f, 3.5f, 1.00f, -3.5f};
		}
	}

	inline float Db_To_Gain(float db)
	{
		return std::pow(10.0f, db / 20.0f);
	}

	inline float Gain_To_Db(float gain)
	{
		return 20.0f * std::log10(std::max(gain, 1e-6f));
	}

	// Projects emitter world-space velocity onto unit vector toward listener focus so
	// scrolling or zooming the camera never pitch-bends stationary units.
	inline float World_Doppler_Pitch(
		float vx,
		float vy,
		float to_listener_x,
		float to_listener_y,
		float strength,
		float max_shift = 0.08f)
	{
		if (!(strength > 0.0f) || !(max_shift > 0.0f)) {
			return 1.0f;
		}
		float const dist_sq = to_listener_x * to_listener_x + to_listener_y * to_listener_y;
		if (dist_sq < 1e-4f) {
			return 1.0f;
		}
		float const inv_dist = 1.0f / std::sqrt(dist_sq);
		float const closing = (vx * to_listener_x + vy * to_listener_y) * inv_dist;
		// Normalize velocity in leptons/s (typical aircraft ~400..900 lpt/s, tank ~150..250 lpt/s)
		// to a gentle shift proportional to strength.
		float const shift = std::clamp(closing * strength * (1.0f / 2048.0f), -max_shift, max_shift);
		return 1.0f + shift;
	}

	// Speed-of-sound propagation delay: 0 ms on screen, smooth ramp up to max_delay_ms past the edge.
	inline int Propagation_Delay_Ms(float outside_px, float world_range_px, int max_delay_ms)
	{
		if (outside_px <= 0.0f || world_range_px <= 1.0f || max_delay_ms <= 0) {
			return 0;
		}
		float const t = std::clamp(outside_px / world_range_px, 0.0f, 1.0f);
		return std::clamp(static_cast<int>(std::lround(t * static_cast<float>(max_delay_ms))), 0, max_delay_ms);
	}

	// Adjusts effective listener distance and treble opening for elevated units / aircraft.
	inline void Elevation_Adjust(int agl_leptons, float & height_boost, float & cut_mult)
	{
		float const alt = std::clamp(static_cast<float>(agl_leptons) / 1024.0f, 0.0f, 2.5f);
		height_boost = alt * 0.14f;
		cut_mult = 1.0f + std::min(alt, 1.5f) * 0.12f;
	}

	// Smooth per-sample 2-pole low-pass filter (cascaded one-pole TPT/RC) that slews cutoff
	// without clicks or zippering when zooming or sweeping storm muffling.
	struct SmoothLpfState {
		float CutCurrent = 18000.0f;
		float CutTarget = 18000.0f;
		float S1[2] = {0.0f, 0.0f};
		float S2[2] = {0.0f, 0.0f};

		void Reset(float cutoff_hz = 18000.0f)
		{
			CutCurrent = std::clamp(cutoff_hz, 120.0f, 20000.0f);
			CutTarget = CutCurrent;
			S1[0] = S1[1] = 0.0f;
			S2[0] = S2[1] = 0.0f;
		}

		void Set_Target(float cutoff_hz)
		{
			CutTarget = std::clamp(cutoff_hz, 120.0f, 20000.0f);
		}

		void Process(float * pcm, int frames, int channels, int rate)
		{
			if (pcm == nullptr || frames <= 0 || channels <= 0 || rate <= 0) {
				return;
			}
			int const ch_used = std::min(channels, 2);
			float const slew = std::clamp(22.0f / static_cast<float>(rate), 0.0001f, 0.05f);
			float const sr = static_cast<float>(rate);
			for (int f = 0; f < frames; f++) {
				CutCurrent += (CutTarget - CutCurrent) * slew;
				float const hz = std::min(CutCurrent, sr * 0.45f);
				float const w = TWO_PI * hz / sr;
				float const a = std::clamp(w / (1.0f + w), 0.001f, 0.999f);
				float * frame = pcm + f * channels;
				for (int c = 0; c < ch_used; c++) {
					float const x = frame[c];
					S1[c] += a * (x - S1[c]);
					S2[c] += a * (S1[c] - S2[c]);
					frame[c] = S2[c];
				}
			}
		}
	};

	// Fixed-buffer headphone binaural crossfeed + subtle ITD (0..0.38 ms) + head-shadow LPF.
	struct HeadphoneCrossfeedState {
		static constexpr int MAX_DELAY = 32; // >= 0.66 ms at 48 kHz
		float RingL[MAX_DELAY] = {};
		float RingR[MAX_DELAY] = {};
		int WritePos = 0;
		float ShadowL = 0.0f;
		float ShadowR = 0.0f;

		void Reset()
		{
			for (int i = 0; i < MAX_DELAY; i++) {
				RingL[i] = 0.0f;
				RingR[i] = 0.0f;
			}
			WritePos = 0;
			ShadowL = 0.0f;
			ShadowR = 0.0f;
		}

		void Process(float * pcm, int frames, int channels, int rate, bool enabled, float pan_hint = 0.0f)
		{
			if (!enabled || pcm == nullptr || frames <= 0 || channels < 2 || rate <= 0) {
				return;
			}
			float const clamped_pan = std::clamp(pan_hint, -1.0f, 1.0f);
			int const base_delay = std::clamp(static_cast<int>(std::lround(0.00028f * static_cast<float>(rate))), 1, MAX_DELAY - 2);
			int const itd_extra = static_cast<int>(std::lround(std::fabs(clamped_pan) * 0.00010f * static_cast<float>(rate)));
			int const delay_l = std::clamp(base_delay + (clamped_pan > 0.0f ? itd_extra : 0), 1, MAX_DELAY - 1);
			int const delay_r = std::clamp(base_delay + (clamped_pan < 0.0f ? itd_extra : 0), 1, MAX_DELAY - 1);
			float const w = TWO_PI * 4200.0f / static_cast<float>(rate);
			float const a_shadow = std::clamp(w / (1.0f + w), 0.05f, 0.9f);
			float const xfeed = 0.24f;
			float const dry_norm = 0.86f;

			for (int f = 0; f < frames; f++) {
				float * frame = pcm + f * channels;
				float const in_l = frame[0];
				float const in_r = frame[1];
				RingL[WritePos] = in_l;
				RingR[WritePos] = in_r;

				int const idx_r_to_l = (WritePos - delay_l + MAX_DELAY) & (MAX_DELAY - 1);
				int const idx_l_to_r = (WritePos - delay_r + MAX_DELAY) & (MAX_DELAY - 1);
				ShadowL += a_shadow * (RingR[idx_r_to_l] - ShadowL);
				ShadowR += a_shadow * (RingL[idx_l_to_r] - ShadowR);

				frame[0] = in_l * dry_norm + ShadowL * xfeed;
				frame[1] = in_r * dry_norm + ShadowR * xfeed;
				WritePos = (WritePos + 1) & (MAX_DELAY - 1);
			}
		}
	};

	struct SpaceParams {
		float Decay;       // FDN feedback gain (0..0.85)
		float DampHz;      // High-frequency damping LPF in tail
		float EarlyGain;   // Early reflection tap gain
		float LateGain;    // Late FDN diffuse gain
		float EarlyScale;  // Multiplier on early tap times
		float Width;       // Stereo cross-mix width (0..1)
	};

	inline SpaceParams Space_Preset(AcousticSpace space)
	{
		switch (space) {
			case SPACE_SNOW:
				return SpaceParams{0.34f, 2000.0f, 0.24f, 0.26f, 0.82f, 0.68f};
			case SPACE_DESERT:
				return SpaceParams{0.58f, 4400.0f, 0.42f, 0.46f, 1.48f, 0.92f};
			case SPACE_URBAN:
				return SpaceParams{0.48f, 3800.0f, 0.50f, 0.36f, 0.68f, 0.85f};
			case SPACE_CAVE:
				return SpaceParams{0.74f, 2600.0f, 0.46f, 0.62f, 1.25f, 1.00f};
			case SPACE_TEMPERATE:
			default:
				return SpaceParams{0.46f, 3200.0f, 0.34f, 0.38f, 1.00f, 0.82f};
		}
	}

	// Allocation-free biome-adaptive outdoor reverb: 4-tap early reflections + 4-channel
	// Hadamard Feedback Delay Network with HPF (180 Hz) and smooth parameter crossfade.
	struct BiomeReverbState {
		static constexpr int MAX_EARLY = 16384; // > 340 ms at 48 kHz (power of 2)
		static constexpr int FDN_MAX = 8192;    // > 170 ms at 48 kHz (power of 2)
		float EarlyL[MAX_EARLY] = {};
		float EarlyR[MAX_EARLY] = {};
		int EarlyPos = 0;

		float Fdn[4][FDN_MAX] = {};
		int FdnPos[4] = {};
		float Damp[4] = {};
		float HpfState[2] = {};

		float Decay = 0.46f;
		float DampHz = 3200.0f;
		float EarlyGain = 0.34f;
		float LateGain = 0.38f;
		float EarlyScale = 1.00f;
		float Width = 0.82f;
		bool Initialized = false;

		void Reset(AcousticSpace initial = SPACE_TEMPERATE)
		{
			for (int i = 0; i < MAX_EARLY; i++) {
				EarlyL[i] = 0.0f;
				EarlyR[i] = 0.0f;
			}
			EarlyPos = 0;
			for (int k = 0; k < 4; k++) {
				for (int i = 0; i < FDN_MAX; i++) {
					Fdn[k][i] = 0.0f;
				}
				FdnPos[k] = 0;
				Damp[k] = 0.0f;
			}
			HpfState[0] = HpfState[1] = 0.0f;
			SpaceParams const p = Space_Preset(initial);
			Decay = p.Decay;
			DampHz = p.DampHz;
			EarlyGain = p.EarlyGain;
			LateGain = p.LateGain;
			EarlyScale = p.EarlyScale;
			Width = p.Width;
			Initialized = true;
		}

		void Process(float * pcm, int frames, int channels, int rate, AcousticSpace space, float cave_mix, float wet_scale)
		{
			if (pcm == nullptr || frames <= 0 || channels < 2 || rate <= 0) {
				return;
			}
			if (!Initialized) {
				Reset(space);
			}
			if (!(wet_scale > 0.0001f)) {
				for (int f = 0; f < frames; f++) {
					pcm[f * channels] = 0.0f;
					pcm[f * channels + 1] = 0.0f;
				}
				return;
			}

			SpaceParams target = Space_Preset(space);
			if (cave_mix > 0.0f) {
				SpaceParams const cave = Space_Preset(SPACE_CAVE);
				float const cm = std::clamp(cave_mix, 0.0f, 1.0f);
				target.Decay += (cave.Decay - target.Decay) * cm;
				target.DampHz += (cave.DampHz - target.DampHz) * cm;
				target.EarlyGain += (cave.EarlyGain - target.EarlyGain) * cm;
				target.LateGain += (cave.LateGain - target.LateGain) * cm;
				target.EarlyScale += (cave.EarlyScale - target.EarlyScale) * cm;
				target.Width += (cave.Width - target.Width) * cm;
			}

			float const sr = static_cast<float>(rate);
			float const param_slew = std::clamp(1.2f / sr, 0.00001f, 0.005f);
			float const hp_w = TWO_PI * 180.0f / sr;
			float const a_hp = std::clamp(hp_w / (1.0f + hp_w), 0.001f, 0.99f);

			// Coprime FDN delay lengths (ms) for smooth diffuse tail without metallic ringing.
			int const fdn_len[4] = {
				std::clamp(static_cast<int>(sr * 0.0297f), 16, FDN_MAX - 1),
				std::clamp(static_cast<int>(sr * 0.0431f), 16, FDN_MAX - 1),
				std::clamp(static_cast<int>(sr * 0.0673f), 16, FDN_MAX - 1),
				std::clamp(static_cast<int>(sr * 0.0977f), 16, FDN_MAX - 1),
			};
			// Early reflection base taps (ms).
			float const early_ms_l[4] = {23.0f, 47.0f, 83.0f, 129.0f};
			float const early_ms_r[4] = {31.0f, 59.0f, 97.0f, 149.0f};

			for (int f = 0; f < frames; f++) {
				Decay += (target.Decay - Decay) * param_slew;
				DampHz += (target.DampHz - DampHz) * param_slew;
				EarlyGain += (target.EarlyGain - EarlyGain) * param_slew;
				LateGain += (target.LateGain - LateGain) * param_slew;
				EarlyScale += (target.EarlyScale - EarlyScale) * param_slew;
				Width += (target.Width - Width) * param_slew;

				float const dp_w = TWO_PI * std::min(DampHz, sr * 0.44f) / sr;
				float const a_damp = std::clamp(dp_w / (1.0f + dp_w), 0.01f, 0.95f);

				float * frame = pcm + f * channels;
				float const raw_l = frame[0];
				float const raw_r = frame[1];
				HpfState[0] += a_hp * (raw_l - HpfState[0]);
				HpfState[1] += a_hp * (raw_r - HpfState[1]);
				float const in_l = raw_l - HpfState[0];
				float const in_r = raw_r - HpfState[1];

				EarlyL[EarlyPos] = in_l;
				EarlyR[EarlyPos] = in_r;

				float er_l = 0.0f;
				float er_r = 0.0f;
				static constexpr float ER_W[4] = {0.42f, 0.28f, 0.18f, 0.12f};
				for (int t = 0; t < 4; t++) {
					int const dl = std::clamp(static_cast<int>(sr * (early_ms_l[t] * EarlyScale) * 0.001f), 1, MAX_EARLY - 1);
					int const dr = std::clamp(static_cast<int>(sr * (early_ms_r[t] * EarlyScale) * 0.001f), 1, MAX_EARLY - 1);
					int const il = (EarlyPos - dl + MAX_EARLY) & (MAX_EARLY - 1);
					int const ir = (EarlyPos - dr + MAX_EARLY) & (MAX_EARLY - 1);
					er_l += EarlyL[il] * ER_W[t] * 0.8f + EarlyR[ir] * ER_W[t] * 0.2f;
					er_r += EarlyR[ir] * ER_W[t] * 0.8f + EarlyL[il] * ER_W[t] * 0.2f;
				}
				EarlyPos = (EarlyPos + 1) & (MAX_EARLY - 1);

				float y[4];
				for (int k = 0; k < 4; k++) {
					int const rp = (FdnPos[k] - fdn_len[k] + FDN_MAX) & (FDN_MAX - 1);
					float const s = Fdn[k][rp];
					Damp[k] += a_damp * (s - Damp[k]);
					y[k] = Damp[k];
				}
				// Orthogonal 4x4 Hadamard matrix * 0.5
				float const h0 = 0.5f * (y[0] + y[1] + y[2] + y[3]);
				float const h1 = 0.5f * (y[0] - y[1] + y[2] - y[3]);
				float const h2 = 0.5f * (y[0] + y[1] - y[2] - y[3]);
				float const h3 = 0.5f * (y[0] - y[1] - y[2] + y[3]);
				float const mono = 0.5f * (in_l + in_r);

				Fdn[0][FdnPos[0]] = in_l * 0.55f + mono * 0.15f + h0 * Decay;
				Fdn[1][FdnPos[1]] = in_r * 0.55f + mono * 0.15f + h1 * Decay;
				Fdn[2][FdnPos[2]] = (in_l - in_r) * 0.35f + mono * 0.30f + h2 * Decay;
				Fdn[3][FdnPos[3]] = (in_r - in_l) * 0.35f + mono * 0.30f + h3 * Decay;
				for (int k = 0; k < 4; k++) {
					FdnPos[k] = (FdnPos[k] + 1) & (FDN_MAX - 1);
				}

				float const late_l = 0.5f * (y[0] + y[2]);
				float const late_r = 0.5f * (y[1] + y[3]);
				float const mid = 0.5f * (late_l + late_r);
				float const side = 0.5f * (late_l - late_r) * Width;
				float const out_l = (er_l * EarlyGain + (mid + side) * LateGain) * wet_scale;
				float const out_r = (er_r * EarlyGain + (mid - side) * LateGain) * wet_scale;
				frame[0] = std::clamp(out_l, -2.0f, 2.0f);
				frame[1] = std::clamp(out_r, -2.0f, 2.0f);
			}
		}
	};

	// Superweapon / massive blast concussion processor: damped 52 Hz sub-bass thump +
	// momentary LPF sweep down to ~1100 Hz + brief dip recovering over ~0.85 s.
	struct ConcussionState {
		float Env = 0.0f;
		float SubEnv = 0.0f;
		float Phase = 0.0f;
		float Lpf[2] = {0.0f, 0.0f};

		void Reset()
		{
			Env = 0.0f;
			SubEnv = 0.0f;
			Phase = 0.0f;
			Lpf[0] = Lpf[1] = 0.0f;
		}

		void Trigger(float strength)
		{
			float const s = std::clamp(strength, 0.0f, 1.0f);
			Env = std::max(Env, s);
			SubEnv = std::max(SubEnv, s);
		}

		void Process(float * pcm, int frames, int channels, int rate, bool emit_sub_thump)
		{
			if (pcm == nullptr || frames <= 0 || channels <= 0 || rate <= 0) {
				return;
			}
			if (Env < 0.0005f && SubEnv < 0.0005f) {
				Env = 0.0f;
				SubEnv = 0.0f;
				return;
			}
			int const ch_used = std::min(channels, 2);
			float const sr = static_cast<float>(rate);
			float const env_decay = std::exp(-1.0f / (0.34f * sr));
			float const sub_decay = std::exp(-1.0f / (0.20f * sr));
			float const phase_step = TWO_PI * 52.0f / sr;

			for (int f = 0; f < frames; f++) {
				Env *= env_decay;
				SubEnv *= sub_decay;
				float const dip = 1.0f - 0.30f * Env;
				float const cut_hz = std::min(16000.0f - 14900.0f * Env, sr * 0.45f);
				float const w = TWO_PI * std::max(cut_hz, 400.0f) / sr;
				float const a = std::clamp(w / (1.0f + w), 0.01f, 0.99f);
				float thump = 0.0f;
				if (emit_sub_thump && SubEnv > 0.001f) {
					float const pitch_drop = 0.65f + 0.55f * SubEnv;
					Phase += phase_step * pitch_drop;
					if (Phase >= TWO_PI) {
						Phase -= TWO_PI;
					}
					thump = std::sin(Phase) * SubEnv * 0.28f;
				}
				float * frame = pcm + f * channels;
				for (int c = 0; c < ch_used; c++) {
					Lpf[c] += a * (frame[c] - Lpf[c]);
					float const blended = frame[c] + (Lpf[c] - frame[c]) * Env;
					frame[c] = std::clamp(blended * dip + thump, -2.0f, 2.0f);
				}
			}
		}
	};

	// Biquad peaking EQ at 2200 Hz (Q = 1.0) so EVA/CABAL cuts cleanly through music & ambience.
	struct MidScoopState {
		float CurrentDb = 0.0f;
		float Z1[2] = {0.0f, 0.0f};
		float Z2[2] = {0.0f, 0.0f};
		float B0 = 1.0f, B1 = 0.0f, B2 = 0.0f, A1 = 0.0f, A2 = 0.0f;
		int LastRate = 0;
		float LastCoeffDb = 100.0f;

		void Reset()
		{
			CurrentDb = 0.0f;
			Z1[0] = Z1[1] = 0.0f;
			Z2[0] = Z2[1] = 0.0f;
			B0 = 1.0f; B1 = 0.0f; B2 = 0.0f; A1 = 0.0f; A2 = 0.0f;
			LastRate = 0;
			LastCoeffDb = 100.0f;
		}

		void Update_Coeffs(float db, int rate)
		{
			float const amp = std::pow(10.0f, db / 40.0f);
			float const w0 = TWO_PI * 2200.0f / static_cast<float>(rate);
			float const cosw = std::cos(w0);
			float const alpha = std::sin(w0) / (2.0f * 1.0f); // Q = 1.0
			float const a0 = 1.0f + alpha / amp;
			B0 = (1.0f + alpha * amp) / a0;
			B1 = (-2.0f * cosw) / a0;
			B2 = (1.0f - alpha * amp) / a0;
			A1 = (-2.0f * cosw) / a0;
			A2 = (1.0f - alpha / amp) / a0;
			LastRate = rate;
			LastCoeffDb = db;
		}

		void Process(float * pcm, int frames, int channels, int rate, float target_db)
		{
			if (pcm == nullptr || frames <= 0 || channels <= 0 || rate <= 0) {
				return;
			}
			float const clamped = std::clamp(target_db, -9.0f, 0.0f);
			float const slew = std::clamp(25.0f / static_cast<float>(rate), 0.0005f, 0.05f);
			CurrentDb += (clamped - CurrentDb) * std::min(1.0f, slew * static_cast<float>(frames));
			if (std::fabs(CurrentDb) < 0.05f && std::fabs(clamped) < 0.05f) {
				CurrentDb = 0.0f;
				return;
			}
			if (LastRate != rate || std::fabs(CurrentDb - LastCoeffDb) > 0.08f) {
				Update_Coeffs(CurrentDb, rate);
			}
			int const ch_used = std::min(channels, 2);
			for (int f = 0; f < frames; f++) {
				float * frame = pcm + f * channels;
				for (int c = 0; c < ch_used; c++) {
					float const x = frame[c];
					float const y = B0 * x + Z1[c];
					Z1[c] = B1 * x - A1 * y + Z2[c];
					Z2[c] = B2 * x - A2 * y;
					frame[c] = y;
				}
			}
		}
	};

	// Helmet / cockpit radio coloration: 2nd-order HPF (320 Hz) + LPF (3400 Hz) + subtle soft-clip.
	struct CommsFilterState {
		float Hp1[2] = {}, Hp2[2] = {};
		float Lp1[2] = {}, Lp2[2] = {};

		void Reset()
		{
			Hp1[0] = Hp1[1] = Hp2[0] = Hp2[1] = 0.0f;
			Lp1[0] = Lp1[1] = Lp2[0] = Lp2[1] = 0.0f;
		}

		void Process(float * pcm, int frames, int channels, int rate, bool enabled)
		{
			if (!enabled || pcm == nullptr || frames <= 0 || channels <= 0 || rate <= 0) {
				return;
			}
			int const ch_used = std::min(channels, 2);
			float const sr = static_cast<float>(rate);
			float const hp_w = TWO_PI * 320.0f / sr;
			float const a_hp = std::clamp(hp_w / (1.0f + hp_w), 0.001f, 0.99f);
			float const lp_w = TWO_PI * std::min(3400.0f, sr * 0.44f) / sr;
			float const a_lp = std::clamp(lp_w / (1.0f + lp_w), 0.01f, 0.99f);

			for (int f = 0; f < frames; f++) {
				float * frame = pcm + f * channels;
				for (int c = 0; c < ch_used; c++) {
					float const x = frame[c];
					Hp1[c] += a_hp * (x - Hp1[c]);
					float const h1 = x - Hp1[c];
					Hp2[c] += a_hp * (h1 - Hp2[c]);
					float const h2 = h1 - Hp2[c];
					Lp1[c] += a_lp * (h2 - Lp1[c]);
					Lp2[c] += a_lp * (Lp1[c] - Lp2[c]);
					float const sat = std::tanh(Lp2[c] * 1.35f) * (1.0f / 1.15f);
					frame[c] = sat * 1.12f; // Subtle loudness match after bandpass.
				}
			}
		}
	};

	// Stereo-linked soft-knee bus compressor + true-peak soft limiter (-0.5 dBFS ceiling).
	struct MasterLimiterState {
		float Env = 0.0f;

		void Reset() { Env = 0.0f; }

		void Process(float * pcm, int frames, int channels, int rate, float threshold_db, float ratio)
		{
			if (pcm == nullptr || frames <= 0 || channels <= 0 || rate <= 0) {
				return;
			}
			int const ch_used = std::min(channels, 2);
			float const sr = static_cast<float>(rate);
			float const attack = std::exp(-1.0f / (0.004f * sr));
			float const release = std::exp(-1.0f / (0.140f * sr));
			float const thr = std::clamp(Db_To_Gain(threshold_db), 0.1f, 1.0f);
			float const inv_ratio = 1.0f / std::max(ratio, 1.0f);
			constexpr float CEILING = 0.944f; // -0.5 dBFS

			for (int f = 0; f < frames; f++) {
				float * frame = pcm + f * channels;
				float peak = 0.0f;
				for (int c = 0; c < ch_used; c++) {
					peak = std::max(peak, std::fabs(frame[c]));
				}
				float const coeff = (peak > Env) ? attack : release;
				Env = coeff * Env + (1.0f - coeff) * peak;

				float gain = 1.0f;
				if (Env > thr) {
					float const over_db = Gain_To_Db(Env / thr);
					float const comp_db = over_db * (inv_ratio - 1.0f);
					gain = Db_To_Gain(comp_db);
				}

				for (int c = 0; c < ch_used; c++) {
					float y = frame[c] * gain;
					// Smooth saturation ceiling at -0.5 dBFS so transients never hard-clip.
					if (y > CEILING) {
						y = CEILING + (1.0f - CEILING) * std::tanh((y - CEILING) / (1.0f - CEILING));
					} else if (y < -CEILING) {
						y = -CEILING + (1.0f - CEILING) * std::tanh((y + CEILING) / (1.0f - CEILING));
					}
					frame[c] = std::clamp(y, -CEILING, CEILING);
				}
			}
		}
	};

} // namespace AudioDsp
