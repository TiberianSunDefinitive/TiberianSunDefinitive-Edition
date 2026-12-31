/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "audiodsp.h"
#include "musictrace.h"

#include <cstdint>

struct ma_engine;
struct ma_sound;

// Unified miniaudio device, mixing graph, real-time bus DSP nodes, and lock-free PCM
// streaming service replacing DirectSound across SFX, music, announcer, unit voices,
// spatial world emitters, UI cues, VQA movies, and MP4 cutscenes.
namespace AudioEngine {

	constexpr uint32_t ENGINE_SAMPLE_RATE = 48000;
	constexpr uint32_t ENGINE_CHANNELS = 2;

	enum Bus {
		BUS_AMBIENT = 0,
		BUS_WORLD_DRY,
		BUS_WORLD_WET,
		BUS_VOICE,
		BUS_RADIO_VOICE,
		BUS_COMMS_VOICE,
		BUS_MUSIC,
		BUS_ANNOUNCER,
		BUS_UI,
		BUS_MOVIE,
		BUS_SAMPLE,			// Plain samples of the classic mixer, whose own gain already holds the effects slider and the duck.
		BUS_SAMPLE_RADIO,	// The classic unit replies: the same, through the ion storm's radio interference.
		BUS_COUNT
	};

	enum PcmFormat {
		PCM_U8 = 0,
		PCM_S16 = 1
	};

	class PcmStream;

	// Initializes the single miniaudio engine and (unless no_device is true) its WASAPI output
	// device. Safe to call once at startup; returns true if the engine graph is ready.
	bool Init(bool no_device = false);

	// Stops all streaming/mixing, shuts down the device and engine, and releases graph resources.
	void Shutdown(void);

	// True once Init() has succeeded (even in no_device test mode).
	bool Is_Initialized(void);

	// True when Init() succeeded with live output (not no_device).
	bool Is_Available(void);

	// The UI drains music levels in playback order and restarts the history on a seek or track change.
	bool Poll_Music_Trace(MusicTrace::Wave & trace, bool restart);

	// Presentation-only read-only tap on the mixed stereo float32 game output right after the master
	// limiter. Never captures microphone or other programs' audio. Callbacks must be lock-free and fast.
	using AudioTapFn = void (*)(float const * interleaved_frames, uint32_t frame_count, uint32_t sample_rate, uint32_t channels, void * user_data);
	void Set_Audio_Tap(AudioTapFn fn, void * user_data);

	// Services device hot-swap restarts flagged by WASAPI notifications. Call from main/update thread.
	void Update(void);

	// Pauses or resumes the output device (e.g. on focus loss / restore).
	void Suspend(bool suspend);
	bool Is_Suspended(void);

	// Accessors for SpatialAudio to attach voices directly onto the unified mixing graph.
	ma_engine * Engine(void);
	ma_sound * Bus_Group(Bus bus);

	// Bus gain and real-time DSP controls (lock-free, safe from any game thread).
	void Set_Bus_Volume(Bus bus, float gain);
	void Set_Acoustic_Space(AudioDsp::AcousticSpace space, float cave_mix = 0.0f);
	void Set_Reverb_Enabled(bool enabled);
	void Trigger_Concussion(float strength);
	void Set_Mid_Scoop(float db);
	void Set_Brownout(float amount);
	void Set_Mix_Preset(AudioDsp::MixPreset preset);
	AudioDsp::MixPreset Get_Mix_Preset(void);
	void Set_Comms_Enabled(bool enabled);
	void Set_Headphone_Crossfeed(bool enabled);
	bool Get_Headphone_Crossfeed(void);
	void Set_Classic_Music_Enhance(AudioDsp::ClassicMusicMode mode);
	AudioDsp::ClassicMusicMode Get_Classic_Music_Enhance(void);
	float Get_Reverb_Scale(void);
	float Get_Biome_Duck_Db(void);
	float Get_Ambience_Scale(void);
	float Get_Mid_Scoop_Db(void);

	// Allocates a streaming PCM voice attached to the chosen bus. ring_bytes is rounded down to
	// whole frames; miniaudio automatically resamples sample_rate to ENGINE_SAMPLE_RATE.
	PcmStream * Create_Stream(Bus bus, PcmFormat format, int channels, int sample_rate, int ring_bytes);
	void Destroy_Stream(PcmStream * stream);

	// Writes interleaved PCM bytes into the lock-free ring buffer. Returns bytes written.
	int Stream_Write(PcmStream * stream, void const * data, int bytes);
	int Stream_Available_Write_Bytes(PcmStream const * stream);
	int Stream_Buffered_Bytes(PcmStream const * stream);
	uint64_t Stream_Played_Bytes(PcmStream const * stream);

	void Stream_Mark_Eof(PcmStream * stream);
	bool Stream_Is_Finished(PcmStream const * stream);
	bool Stream_Is_Playing(PcmStream const * stream);

	void Stream_Set_Volume(PcmStream * stream, float gain);
	void Stream_Set_Pan(PcmStream * stream, float pan);
	void Stream_Set_Pitch(PcmStream * stream, float pitch);

	bool Stream_Start(PcmStream * stream);
	void Stream_Stop(PcmStream * stream);
	void Stream_Reset(PcmStream * stream);

} // namespace AudioEngine
