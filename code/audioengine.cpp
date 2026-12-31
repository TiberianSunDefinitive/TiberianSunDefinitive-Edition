/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"
#include "audioengine.h"

#include "dbgprint.h"
#include "ionradio.h"
#include "miniaudio.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <new>
#include <thread>

namespace AudioEngine {

namespace {

	// -------------------------------------------------------------------------
	// Custom real-time-safe graph nodes (no allocations, no locks, no file I/O)
	// -------------------------------------------------------------------------

	struct State {
		bool Initialized = false;
		bool NoDevice = false;
		std::atomic<bool> DeviceOpen{false};
		bool Suspended = false;
		bool GraphReady = false;

		ma_engine EngineObj;
		ma_device DeviceObj;
		ma_sound_group Groups[BUS_COUNT];
		bool GroupReady[BUS_COUNT] = {};

		std::mutex DeviceMutex;
		std::atomic<bool> DeviceNeedsRestart{false};
		std::atomic<long long> LastRetryMs{0};
		std::atomic<uint64_t> CallbackEpoch{0}; // Odd while reading node graph in audio callback.

		// Lock-free DSP parameters written from game thread, read from audio thread.
		std::atomic<int> Space{AudioDsp::SPACE_TEMPERATE};
		std::atomic<float> CaveMix{0.0f};
		std::atomic<bool> ReverbEnabled{true};
		std::atomic<int> MixPresetVal{AudioDsp::MIX_STANDARD};
		std::atomic<float> PendingConcussion{0.0f};
		std::atomic<float> MidScoopDb{0.0f};
		std::atomic<float> BrownoutAmount{0.0f};
		std::atomic<bool> CommsEnabled{true};
		std::atomic<bool> CrossfeedEnabled{false};
		std::atomic<int> ClassicMusicModeVal{AudioDsp::CLASSIC_MUSIC_SUBTLE};
		std::atomic<AudioTapFn> TapFn{nullptr};
		std::atomic<void *> TapUser{nullptr};
	};

	State g;

	struct BiomeReverbNode {
		ma_node_base Base;
		AudioDsp::BiomeReverbState Dsp;
		bool Ready = false;
	};

	struct ConcussionNode {
		ma_node_base Base;
		AudioDsp::ConcussionState Dsp;
		bool EmitSubThump = false;
		bool Ready = false;
	};

	struct MidScoopNode {
		ma_node_base Base;
		AudioDsp::MidScoopState Dsp;
		bool Ready = false;
	};

	struct BrownoutLpfNode {
		ma_node_base Base;
		AudioDsp::SmoothLpfState Dsp;
		bool Ready = false;
	};

	struct CommsFilterNode {
		ma_node_base Base;
		AudioDsp::CommsFilterState Dsp;
		bool Ready = false;
	};

	struct IonRadioBusNode {
		ma_node_base Base;
		IonRadioState Dsp;
		IonRadioBusType BusType = ION_RADIO_VOICE;
		bool Ready = false;
	};

	struct MasterLimiterNode {
		ma_node_base Base;
		AudioDsp::MasterLimiterState Dsp;
		bool Ready = false;
	};

	struct ClassicMusicNode {
		ma_node_base Base;
		AudioDsp::ClassicMusicEnhancerState Dsp;
		std::atomic<float> TargetGain{1.0f};
		std::atomic<bool> SnapGain{true};
		bool Ready = false;
	};

	BiomeReverbNode g_ReverbNode;
	ConcussionNode g_ConcussAmb;
	ConcussionNode g_ConcussDry;
	ConcussionNode g_ConcussWet;
	MidScoopNode g_ScoopAmb;
	MidScoopNode g_ScoopMusic;
	BrownoutLpfNode g_BrownoutMusic;
	CommsFilterNode g_CommsNode;
	IonRadioBusNode g_RadioVoiceNode;
	IonRadioBusNode g_RadioCommsNode;
	IonRadioBusNode g_RadioMusicNode;
	IonRadioBusNode g_RadioAnnouncerNode;
	MasterLimiterNode g_LimiterNode;
	MusicTrace::Monitor g_MusicTrace;

	void Copy_In_To_Out(float const * in_buf, float * out_buf, ma_uint32 frames)
	{
		if (in_buf == nullptr) {
			std::memset(out_buf, 0, sizeof(float) * frames * ENGINE_CHANNELS);
		} else if (out_buf != in_buf) {
			std::memcpy(out_buf, in_buf, sizeof(float) * frames * ENGINE_CHANNELS);
		}
	}

	void Biome_Reverb_Process(ma_node * node, float const ** frames_in, ma_uint32 *, float ** frames_out, ma_uint32 * frame_count_out)
	{
		BiomeReverbNode * n = reinterpret_cast<BiomeReverbNode *>(node);
		ma_uint32 const frames = *frame_count_out;
		Copy_In_To_Out(frames_in ? frames_in[0] : nullptr, frames_out[0], frames);
		AudioDsp::MixPresetParams const pp = AudioDsp::Preset_Params(static_cast<AudioDsp::MixPreset>(g.MixPresetVal.load(std::memory_order_relaxed)));
		float const wet_scale = g.ReverbEnabled.load(std::memory_order_relaxed) ? pp.ReverbScale : 0.0f;
		n->Dsp.Process(
			frames_out[0],
			static_cast<int>(frames),
			static_cast<int>(ENGINE_CHANNELS),
			static_cast<int>(ENGINE_SAMPLE_RATE),
			static_cast<AudioDsp::AcousticSpace>(g.Space.load(std::memory_order_relaxed)),
			g.CaveMix.load(std::memory_order_relaxed),
			wet_scale);
	}

	void Concussion_Process(ma_node * node, float const ** frames_in, ma_uint32 *, float ** frames_out, ma_uint32 * frame_count_out)
	{
		ConcussionNode * n = reinterpret_cast<ConcussionNode *>(node);
		ma_uint32 const frames = *frame_count_out;
		Copy_In_To_Out(frames_in ? frames_in[0] : nullptr, frames_out[0], frames);
		// Consume pending trigger once per node via a tiny shared broadcast? Instead, keep a per-node
		// trigger atomicity by reading the shared strength when triggered via an atomic epoch.
		n->Dsp.Process(frames_out[0], static_cast<int>(frames), static_cast<int>(ENGINE_CHANNELS), static_cast<int>(ENGINE_SAMPLE_RATE), n->EmitSubThump);
	}

	void Mid_Scoop_Process(ma_node * node, float const ** frames_in, ma_uint32 *, float ** frames_out, ma_uint32 * frame_count_out)
	{
		MidScoopNode * n = reinterpret_cast<MidScoopNode *>(node);
		ma_uint32 const frames = *frame_count_out;
		Copy_In_To_Out(frames_in ? frames_in[0] : nullptr, frames_out[0], frames);
		float const target = g.MidScoopDb.load(std::memory_order_relaxed);
		n->Dsp.Process(frames_out[0], static_cast<int>(frames), static_cast<int>(ENGINE_CHANNELS), static_cast<int>(ENGINE_SAMPLE_RATE), target);
	}

	void Brownout_Lpf_Process(ma_node * node, float const ** frames_in, ma_uint32 *, float ** frames_out, ma_uint32 * frame_count_out)
	{
		BrownoutLpfNode * n = reinterpret_cast<BrownoutLpfNode *>(node);
		ma_uint32 const frames = *frame_count_out;
		Copy_In_To_Out(frames_in ? frames_in[0] : nullptr, frames_out[0], frames);
		float const amt = std::clamp(g.BrownoutAmount.load(std::memory_order_relaxed), 0.0f, 1.0f);
		float const cut_hz = 18000.0f - amt * (18000.0f - 1650.0f);
		n->Dsp.Set_Target(cut_hz);
		if (amt > 0.01f || n->Dsp.CutCurrent < 17800.0f) {
			n->Dsp.Process(frames_out[0], static_cast<int>(frames), static_cast<int>(ENGINE_CHANNELS), static_cast<int>(ENGINE_SAMPLE_RATE));
		}
	}

	void Comms_Filter_Process(ma_node * node, float const ** frames_in, ma_uint32 *, float ** frames_out, ma_uint32 * frame_count_out)
	{
		CommsFilterNode * n = reinterpret_cast<CommsFilterNode *>(node);
		ma_uint32 const frames = *frame_count_out;
		Copy_In_To_Out(frames_in ? frames_in[0] : nullptr, frames_out[0], frames);
		n->Dsp.Process(
			frames_out[0],
			static_cast<int>(frames),
			static_cast<int>(ENGINE_CHANNELS),
			static_cast<int>(ENGINE_SAMPLE_RATE),
			g.CommsEnabled.load(std::memory_order_relaxed));
	}

	void Ion_Radio_Process_Node(ma_node * node, float const ** frames_in, ma_uint32 *, float ** frames_out, ma_uint32 * frame_count_out)
	{
		IonRadioBusNode * n = reinterpret_cast<IonRadioBusNode *>(node);
		ma_uint32 const frames = *frame_count_out;
		Copy_In_To_Out(frames_in ? frames_in[0] : nullptr, frames_out[0], frames);
		float intensity = 0.0f;
		float crackle = 0.0f;
		Ion_Radio_Game_Level(intensity, crackle);
		Ion_Radio_Process(
			n->Dsp,
			n->BusType,
			frames_out[0],
			static_cast<int>(frames),
			static_cast<int>(ENGINE_CHANNELS),
			static_cast<int>(ENGINE_SAMPLE_RATE),
			intensity,
			crackle);
		if (n == &g_RadioMusicNode) {
			static_assert(ENGINE_CHANNELS == 2 && MusicTrace::FRAMES_PER_POINT * 100 == ENGINE_SAMPLE_RATE);
			g_MusicTrace.Capture(frames_out[0], static_cast<int>(frames));
		}
	}

	void Master_Limiter_Process(ma_node * node, float const ** frames_in, ma_uint32 *, float ** frames_out, ma_uint32 * frame_count_out)
	{
		MasterLimiterNode * n = reinterpret_cast<MasterLimiterNode *>(node);
		ma_uint32 const frames = *frame_count_out;
		Copy_In_To_Out(frames_in ? frames_in[0] : nullptr, frames_out[0], frames);
		AudioDsp::MixPresetParams const pp = AudioDsp::Preset_Params(static_cast<AudioDsp::MixPreset>(g.MixPresetVal.load(std::memory_order_relaxed)));
		n->Dsp.Process(
			frames_out[0],
			static_cast<int>(frames),
			static_cast<int>(ENGINE_CHANNELS),
			static_cast<int>(ENGINE_SAMPLE_RATE),
			pp.LimiterThresholdDb,
			pp.LimiterRatio);
	}

	void Classic_Music_Process(ma_node * node, float const ** frames_in, ma_uint32 *, float ** frames_out, ma_uint32 * frame_count_out)
	{
		ClassicMusicNode * n = reinterpret_cast<ClassicMusicNode *>(node);
		ma_uint32 const frames = *frame_count_out;
		Copy_In_To_Out(frames_in ? frames_in[0] : nullptr, frames_out[0], frames);
		bool const snap = n->SnapGain.exchange(false, std::memory_order_acq_rel);
		n->Dsp.Process(
			frames_out[0],
			static_cast<int>(frames),
			static_cast<int>(ENGINE_CHANNELS),
			static_cast<int>(ENGINE_SAMPLE_RATE),
			static_cast<AudioDsp::ClassicMusicMode>(g.ClassicMusicModeVal.load(std::memory_order_relaxed)),
			n->TargetGain.load(std::memory_order_relaxed),
			snap);
	}

	ma_node_vtable g_BiomeReverbVtable = { Biome_Reverb_Process, nullptr, 1, 1, MA_NODE_FLAG_CONTINUOUS_PROCESSING };
	ma_node_vtable g_ConcussVtable = { Concussion_Process, nullptr, 1, 1, MA_NODE_FLAG_CONTINUOUS_PROCESSING };
	ma_node_vtable g_ConcussNoContVtable = { Concussion_Process, nullptr, 1, 1, 0 };
	ma_node_vtable g_MidScoopVtable = { Mid_Scoop_Process, nullptr, 1, 1, 0 };
	ma_node_vtable g_BrownoutVtable = { Brownout_Lpf_Process, nullptr, 1, 1, 0 };
	ma_node_vtable g_CommsVtable = { Comms_Filter_Process, nullptr, 1, 1, 0 };
	ma_node_vtable g_IonRadioVtable = { Ion_Radio_Process_Node, nullptr, 1, 1, 0 };
	ma_node_vtable g_LimiterVtable = { Master_Limiter_Process, nullptr, 1, 1, 0 };
	ma_node_vtable g_ClassicMusicVtable = { Classic_Music_Process, nullptr, 1, 1, 0 };

	// Broadcast concussion triggers cleanly to all three concussion nodes on the audio thread.
	void Service_Pending_Concussion(void)
	{
		float const trig = g.PendingConcussion.exchange(0.0f, std::memory_order_acq_rel);
		if (trig > 0.0f) {
			g_ConcussAmb.Dsp.Trigger(trig);
			g_ConcussDry.Dsp.Trigger(trig);
			g_ConcussWet.Dsp.Trigger(trig);
		}
	}

	void Device_Data_Callback(ma_device *, void * output, void const *, ma_uint32 frame_count)
	{
		g.CallbackEpoch.fetch_add(1, std::memory_order_acq_rel); // Odd = in callback.
		Service_Pending_Concussion();
		ma_uint64 frames_read = 0;
		if (g.GraphReady) {
			ma_engine_read_pcm_frames(&g.EngineObj, output, frame_count, &frames_read);
		}
		if (frames_read < frame_count) {
			float * out_f = static_cast<float *>(output);
			std::memset(out_f + frames_read * ENGINE_CHANNELS, 0, sizeof(float) * (frame_count - frames_read) * ENGINE_CHANNELS);
		}
		AudioTapFn const tap = g.TapFn.load(std::memory_order_acquire);
		if (tap != nullptr && frame_count > 0) {
			tap(static_cast<float const *>(output), frame_count, ENGINE_SAMPLE_RATE, ENGINE_CHANNELS, g.TapUser.load(std::memory_order_relaxed));
		}
		g.CallbackEpoch.fetch_add(1, std::memory_order_release); // Even = outside callback.
	}

	void Device_Notification_Callback(ma_device_notification const * notification)
	{
		if (notification == nullptr) {
			return;
		}
		if (notification->type == ma_device_notification_type_rerouted ||
			notification->type == ma_device_notification_type_stopped) {
			if (!g.Suspended && !g.NoDevice) {
				g.DeviceNeedsRestart.store(true, std::memory_order_release);
			}
		}
	}

	void Wait_Callback_Idle(void)
	{
		if (!g.DeviceOpen || g.Suspended) {
			return;
		}
		for (int spin = 0; spin < 2000; ++spin) {
			if ((g.CallbackEpoch.load(std::memory_order_acquire) & 1u) == 0u) {
				return;
			}
			std::this_thread::yield();
		}
	}

	long long Now_Ms(void)
	{
		return(std::chrono::duration_cast<std::chrono::milliseconds>(
			std::chrono::steady_clock::now().time_since_epoch()).count());
	}

	bool Open_Device_Locked(void)
	{
		if (g.NoDevice) {
			return false;
		}
		ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
		cfg.playback.format = ma_format_f32;
		cfg.playback.channels = ENGINE_CHANNELS;
		cfg.sampleRate = ENGINE_SAMPLE_RATE;
		cfg.dataCallback = Device_Data_Callback;
		cfg.notificationCallback = Device_Notification_Callback;
		cfg.periodSizeInMilliseconds = 10;

		if (ma_device_init(nullptr, &cfg, &g.DeviceObj) != MA_SUCCESS) {
			DebugString("AudioEngine: ma_device_init failed; continuing headless\n");
			g.DeviceOpen = false;
			return false;
		}
		g.DeviceOpen = true;
		if (!g.Suspended) {
			if (ma_device_start(&g.DeviceObj) != MA_SUCCESS) {
				DebugString("AudioEngine: ma_device_start failed\n");
				ma_device_uninit(&g.DeviceObj);
				g.DeviceOpen = false;
				return false;
			}
		}
		return true;
	}

	void Close_Device_Locked(void)
	{
		if (!g.DeviceOpen) {
			return;
		}
		ma_device_stop(&g.DeviceObj);
		ma_device_uninit(&g.DeviceObj);
		g.DeviceOpen = false;
	}

	template <typename NodeT>
	bool Init_Fx_Node(ma_node_graph * graph, NodeT & node, ma_node_vtable * vtable)
	{
		ma_uint32 in_ch[1] = { ENGINE_CHANNELS };
		ma_uint32 out_ch[1] = { ENGINE_CHANNELS };
		ma_node_config cfg = ma_node_config_init();
		cfg.vtable = vtable;
		cfg.pInputChannels = in_ch;
		cfg.pOutputChannels = out_ch;
		node.Ready = (ma_node_init(graph, &cfg, nullptr, &node) == MA_SUCCESS);
		return node.Ready;
	}

	template <typename NodeT>
	void Uninit_Fx_Node(NodeT & node)
	{
		if (node.Ready) {
			ma_node_uninit(&node, nullptr);
			node.Ready = false;
		}
	}

} // namespace

// -----------------------------------------------------------------------------
// PcmStream backed by ma_pcm_rb + custom ma_data_source
// -----------------------------------------------------------------------------

class PcmStream {
public:
	ma_data_source_base DsBase;
	ma_pcm_rb Rb;
	ma_sound Sound;
	ClassicMusicNode * Enhancer = nullptr;
	bool RbReady = false;
	bool SoundReady = false;

	ma_format Format = ma_format_s16;
	int Channels = 1;
	int SampleRate = 22050;
	int FrameBytes = 2;
	int RingBytes = 0;

	std::atomic<uint64_t> FramesConsumed{0};
	std::atomic<bool> EofFlag{false};
	std::atomic<bool> FinishedFlag{false};
	std::atomic<bool> PlayingFlag{false};
};

namespace {

	ma_result Stream_Ds_Read(ma_data_source * ds, void * frames_out, ma_uint64 frame_count, ma_uint64 * frames_read)
	{
		PcmStream * s = reinterpret_cast<PcmStream *>(ds);
		if (frames_read) {
			*frames_read = 0;
		}
		if (s == nullptr || !s->RbReady || frames_out == nullptr || frame_count == 0) {
			return MA_INVALID_ARGS;
		}

		uint8_t * dst = static_cast<uint8_t *>(frames_out);
		ma_uint64 total = 0;
		while (total < frame_count) {
			ma_uint32 want = static_cast<ma_uint32>(frame_count - total);
			void * rb_ptr = nullptr;
			if (ma_pcm_rb_acquire_read(&s->Rb, &want, &rb_ptr) != MA_SUCCESS || want == 0 || rb_ptr == nullptr) {
				break;
			}
			size_t const bytes = static_cast<size_t>(want) * static_cast<size_t>(s->FrameBytes);
			std::memcpy(dst + total * static_cast<ma_uint64>(s->FrameBytes), rb_ptr, bytes);
			ma_pcm_rb_commit_read(&s->Rb, want);
			total += want;
		}

		if (total > 0) {
			s->FramesConsumed.fetch_add(total, std::memory_order_relaxed);
		}

		if (total < frame_count) {
			bool const eof = s->EofFlag.load(std::memory_order_acquire);
			if (eof) {
				if (total == 0) {
					s->FinishedFlag.store(true, std::memory_order_release);
					s->PlayingFlag.store(false, std::memory_order_release);
					return MA_AT_END;
				}
				// Zero/center-fill tail of this partial block cleanly, then next read returns MA_AT_END.
				uint8_t const sil = (s->Format == ma_format_u8) ? 0x80u : 0x00u;
				std::memset(
					dst + total * static_cast<ma_uint64>(s->FrameBytes),
					sil,
					static_cast<size_t>(frame_count - total) * static_cast<size_t>(s->FrameBytes));
				if (frames_read) {
					*frames_read = total;
				}
				return MA_SUCCESS;
			}
			// Momentary underrun while still streaming: output silence so the stream stays alive,
			// and do NOT advance FramesConsumed so movie A/V sync clocks stay exact.
			uint8_t const sil = (s->Format == ma_format_u8) ? 0x80u : 0x00u;
			std::memset(
				dst + total * static_cast<ma_uint64>(s->FrameBytes),
				sil,
				static_cast<size_t>(frame_count - total) * static_cast<size_t>(s->FrameBytes));
			if (frames_read) {
				*frames_read = frame_count;
			}
			return MA_SUCCESS;
		}

		if (frames_read) {
			*frames_read = total;
		}
		return MA_SUCCESS;
	}

	ma_result Stream_Ds_Seek(ma_data_source *, ma_uint64 frame_index)
	{
		return (frame_index == 0) ? MA_SUCCESS : MA_NOT_IMPLEMENTED;
	}

	ma_result Stream_Ds_Get_Format(ma_data_source * ds, ma_format * fmt, ma_uint32 * ch, ma_uint32 * sr, ma_channel * ch_map, size_t ch_map_cap)
	{
		PcmStream * s = reinterpret_cast<PcmStream *>(ds);
		if (fmt) *fmt = s->Format;
		if (ch) *ch = static_cast<ma_uint32>(s->Channels);
		if (sr) *sr = static_cast<ma_uint32>(s->SampleRate);
		if (ch_map && ch_map_cap > 0) {
			ma_channel_map_init_standard(ma_standard_channel_map_default, ch_map, ch_map_cap, static_cast<ma_uint32>(s->Channels));
		}
		return MA_SUCCESS;
	}

	ma_result Stream_Ds_Get_Cursor(ma_data_source * ds, ma_uint64 * cursor)
	{
		PcmStream * s = reinterpret_cast<PcmStream *>(ds);
		if (cursor) *cursor = s->FramesConsumed.load(std::memory_order_relaxed);
		return MA_SUCCESS;
	}

	ma_result Stream_Ds_Get_Length(ma_data_source *, ma_uint64 * length)
	{
		if (length) *length = 0;
		return MA_NOT_IMPLEMENTED;
	}

	ma_data_source_vtable g_StreamVtable = {
		Stream_Ds_Read,
		Stream_Ds_Seek,
		Stream_Ds_Get_Format,
		Stream_Ds_Get_Cursor,
		Stream_Ds_Get_Length,
		nullptr,
		0
	};

} // namespace

// -----------------------------------------------------------------------------
// Public API
// -----------------------------------------------------------------------------

bool Init(bool no_device)
{
	if (g.Initialized) {
		return g.GraphReady;
	}
	g.NoDevice = no_device;
	g.Suspended = false;
	g.DeviceNeedsRestart.store(false, std::memory_order_release);

	ma_engine_config eng_cfg = ma_engine_config_init();
	eng_cfg.noDevice = MA_TRUE;
	eng_cfg.channels = ENGINE_CHANNELS;
	eng_cfg.sampleRate = ENGINE_SAMPLE_RATE;
	eng_cfg.listenerCount = 1;
	eng_cfg.gainSmoothTimeInMilliseconds = 20;
	eng_cfg.defaultVolumeSmoothTimeInPCMFrames = 256;

	if (ma_engine_init(&eng_cfg, &g.EngineObj) != MA_SUCCESS) {
		DebugString("AudioEngine: ma_engine_init failed\n");
		return false;
	}

	ma_node_graph * graph = ma_engine_get_node_graph(&g.EngineObj);
	ma_node * endpoint = ma_engine_get_endpoint(&g.EngineObj);

	// Initialize DSP nodes.
	g_ReverbNode.Dsp.Reset(AudioDsp::SPACE_TEMPERATE);
	g_ConcussAmb.Dsp.Reset(); g_ConcussAmb.EmitSubThump = false;
	g_ConcussDry.Dsp.Reset(); g_ConcussDry.EmitSubThump = true;
	g_ConcussWet.Dsp.Reset(); g_ConcussWet.EmitSubThump = false;
	g_ScoopAmb.Dsp.Reset();
	g_ScoopMusic.Dsp.Reset();
	g_BrownoutMusic.Dsp.Reset(18000.0f);
	g_CommsNode.Dsp.Reset();
	g_RadioVoiceNode.Dsp.Reset(Ion_Radio_Seed(11u)); g_RadioVoiceNode.BusType = ION_RADIO_VOICE; g_RadioVoiceNode.Dsp.LineLeft = 1;
	g_RadioCommsNode.Dsp.Reset(Ion_Radio_Seed(23u)); g_RadioCommsNode.BusType = ION_RADIO_VOICE; g_RadioCommsNode.Dsp.LineLeft = 1;
	g_RadioMusicNode.Dsp.Reset(Ion_Radio_Seed(37u)); g_RadioMusicNode.BusType = ION_RADIO_MUSIC; g_RadioMusicNode.Dsp.LineLeft = 1;
	g_RadioAnnouncerNode.Dsp.Reset(Ion_Radio_Seed(53u)); g_RadioAnnouncerNode.BusType = ION_RADIO_EVA; g_RadioAnnouncerNode.Dsp.LineLeft = 1;
	g_LimiterNode.Dsp.Reset();

	Init_Fx_Node(graph, g_LimiterNode, &g_LimiterVtable);
	Init_Fx_Node(graph, g_ReverbNode, &g_BiomeReverbVtable);
	Init_Fx_Node(graph, g_ConcussAmb, &g_ConcussNoContVtable);
	Init_Fx_Node(graph, g_ConcussDry, &g_ConcussVtable);
	Init_Fx_Node(graph, g_ConcussWet, &g_ConcussNoContVtable);
	Init_Fx_Node(graph, g_ScoopAmb, &g_MidScoopVtable);
	Init_Fx_Node(graph, g_ScoopMusic, &g_MidScoopVtable);
	Init_Fx_Node(graph, g_BrownoutMusic, &g_BrownoutVtable);
	Init_Fx_Node(graph, g_CommsNode, &g_CommsVtable);
	Init_Fx_Node(graph, g_RadioVoiceNode, &g_IonRadioVtable);
	Init_Fx_Node(graph, g_RadioCommsNode, &g_IonRadioVtable);
	Init_Fx_Node(graph, g_RadioMusicNode, &g_IonRadioVtable);
	Init_Fx_Node(graph, g_RadioAnnouncerNode, &g_IonRadioVtable);

	ma_node * master_in = g_LimiterNode.Ready ? static_cast<ma_node *>(&g_LimiterNode) : endpoint;
	if (g_LimiterNode.Ready) {
		ma_node_attach_output_bus(&g_LimiterNode, 0, endpoint, 0);
	}

	// Create bus sound groups and wire DSP chains.
	for (int i = 0; i < BUS_COUNT; ++i) {
		g.GroupReady[i] = (ma_sound_group_init(&g.EngineObj, 0, nullptr, &g.Groups[i]) == MA_SUCCESS);
	}

	auto wire_chain = [&](Bus bus, ma_node * first) {
		if (g.GroupReady[bus]) {
			ma_node_attach_output_bus(&g.Groups[bus], 0, first ? first : master_in, 0);
		}
	};

	if (g_ScoopAmb.Ready && g_ConcussAmb.Ready) {
		ma_node_attach_output_bus(&g_ScoopAmb, 0, &g_ConcussAmb, 0);
		ma_node_attach_output_bus(&g_ConcussAmb, 0, master_in, 0);
		wire_chain(BUS_AMBIENT, &g_ScoopAmb);
	} else {
		wire_chain(BUS_AMBIENT, master_in);
	}

	if (g_ConcussDry.Ready) {
		ma_node_attach_output_bus(&g_ConcussDry, 0, master_in, 0);
		wire_chain(BUS_WORLD_DRY, &g_ConcussDry);
		wire_chain(BUS_SAMPLE, &g_ConcussDry);
	} else {
		wire_chain(BUS_WORLD_DRY, master_in);
		wire_chain(BUS_SAMPLE, master_in);
	}

	if (g_ReverbNode.Ready && g_ConcussWet.Ready) {
		ma_node_attach_output_bus(&g_ReverbNode, 0, &g_ConcussWet, 0);
		ma_node_attach_output_bus(&g_ConcussWet, 0, master_in, 0);
		wire_chain(BUS_WORLD_WET, &g_ReverbNode);
	} else {
		wire_chain(BUS_WORLD_WET, master_in);
	}

	wire_chain(BUS_VOICE, master_in);

	if (g_RadioVoiceNode.Ready) {
		ma_node_attach_output_bus(&g_RadioVoiceNode, 0, master_in, 0);
		wire_chain(BUS_RADIO_VOICE, &g_RadioVoiceNode);
		wire_chain(BUS_SAMPLE_RADIO, &g_RadioVoiceNode);
	} else {
		wire_chain(BUS_RADIO_VOICE, master_in);
		wire_chain(BUS_SAMPLE_RADIO, master_in);
	}

	if (g_CommsNode.Ready && g_RadioCommsNode.Ready) {
		ma_node_attach_output_bus(&g_CommsNode, 0, &g_RadioCommsNode, 0);
		ma_node_attach_output_bus(&g_RadioCommsNode, 0, master_in, 0);
		wire_chain(BUS_COMMS_VOICE, &g_CommsNode);
	} else {
		wire_chain(BUS_COMMS_VOICE, master_in);
	}

	if (g_BrownoutMusic.Ready && g_ScoopMusic.Ready && g_RadioMusicNode.Ready) {
		ma_node_attach_output_bus(&g_BrownoutMusic, 0, &g_ScoopMusic, 0);
		ma_node_attach_output_bus(&g_ScoopMusic, 0, &g_RadioMusicNode, 0);
		ma_node_attach_output_bus(&g_RadioMusicNode, 0, master_in, 0);
		wire_chain(BUS_MUSIC, &g_BrownoutMusic);
	} else {
		wire_chain(BUS_MUSIC, master_in);
	}

	if (g_RadioAnnouncerNode.Ready) {
		ma_node_attach_output_bus(&g_RadioAnnouncerNode, 0, master_in, 0);
		wire_chain(BUS_ANNOUNCER, &g_RadioAnnouncerNode);
	} else {
		wire_chain(BUS_ANNOUNCER, master_in);
	}

	wire_chain(BUS_UI, master_in);
	wire_chain(BUS_MOVIE, master_in);

	g.GraphReady = true;
	g.Initialized = true;

	if (!no_device) {
		std::lock_guard<std::mutex> lock(g.DeviceMutex);
		Open_Device_Locked();
	}
	DebugString("AudioEngine: initialized (%u Hz, %u ch, device=%s)\n", ENGINE_SAMPLE_RATE, ENGINE_CHANNELS, g.DeviceOpen ? "open" : (no_device ? "none" : "headless"));
	return true;
}

void Shutdown(void)
{
	if (!g.Initialized) {
		return;
	}
	Set_Audio_Tap(nullptr, nullptr);
	{
		std::lock_guard<std::mutex> lock(g.DeviceMutex);
		Close_Device_Locked();
	}
	g.GraphReady = false;
	for (int i = 0; i < BUS_COUNT; ++i) {
		if (g.GroupReady[i]) {
			ma_sound_group_uninit(&g.Groups[i]);
			g.GroupReady[i] = false;
		}
	}
	Uninit_Fx_Node(g_ReverbNode);
	Uninit_Fx_Node(g_ConcussAmb);
	Uninit_Fx_Node(g_ConcussDry);
	Uninit_Fx_Node(g_ConcussWet);
	Uninit_Fx_Node(g_ScoopAmb);
	Uninit_Fx_Node(g_ScoopMusic);
	Uninit_Fx_Node(g_BrownoutMusic);
	Uninit_Fx_Node(g_CommsNode);
	Uninit_Fx_Node(g_RadioVoiceNode);
	Uninit_Fx_Node(g_RadioCommsNode);
	Uninit_Fx_Node(g_RadioMusicNode);
	Uninit_Fx_Node(g_RadioAnnouncerNode);
	Uninit_Fx_Node(g_LimiterNode);

	ma_engine_uninit(&g.EngineObj);
	g.Initialized = false;
	g.Suspended = false;
}

bool Is_Initialized(void)
{
	return g.Initialized;
}

bool Is_Available(void)
{
	return g.Initialized && !g.NoDevice && g.DeviceOpen.load(std::memory_order_acquire);
}

bool Poll_Music_Trace(MusicTrace::Wave & trace, bool restart)
{
	return g_MusicTrace.Poll(trace, restart);
}

void Set_Audio_Tap(AudioTapFn fn, void * user_data)
{
	g.TapFn.store(nullptr, std::memory_order_release);
	Wait_Callback_Idle();
	g.TapUser.store(user_data, std::memory_order_release);
	g.TapFn.store(fn, std::memory_order_release);
}

void Update(void)
{
	if (!g.Initialized || g.NoDevice || g.Suspended) {
		return;
	}
	if (g.DeviceNeedsRestart.exchange(false, std::memory_order_acq_rel)) {
		std::lock_guard<std::mutex> lock(g.DeviceMutex);
		DebugString("AudioEngine: device rerouted/stopped, restarting WASAPI device\n");
		Close_Device_Locked();
		// Close_Device_Locked triggers a stop notification; drop it so Update does not loop.
		g.DeviceNeedsRestart.store(false, std::memory_order_release);
		if (!Open_Device_Locked()) {
			g.DeviceNeedsRestart.store(false, std::memory_order_release);
		}
		g.LastRetryMs.store(Now_Ms(), std::memory_order_release);
	} else if (!g.DeviceOpen.load(std::memory_order_acquire)) {
		long long const now = Now_Ms();
		if (now - g.LastRetryMs.load(std::memory_order_acquire) >= 1000) {
			std::lock_guard<std::mutex> lock(g.DeviceMutex);
			g.LastRetryMs.store(now, std::memory_order_release);
			if (!g.DeviceOpen.load(std::memory_order_relaxed)) {
				if (!Open_Device_Locked()) {
					g.DeviceNeedsRestart.store(false, std::memory_order_release);
				}
			}
		}
	}
}

void Suspend(bool suspend)
{
	if (!g.Initialized || g.NoDevice) {
		return;
	}
	std::lock_guard<std::mutex> lock(g.DeviceMutex);
	if (suspend == g.Suspended) {
		return;
	}
	g.Suspended = suspend;
	if (!g.DeviceOpen) {
		return;
	}
	if (suspend) {
		ma_device_stop(&g.DeviceObj);
	} else {
		if (ma_device_start(&g.DeviceObj) != MA_SUCCESS) {
			g.DeviceNeedsRestart.store(true, std::memory_order_release);
		}
	}
}

bool Is_Suspended(void)
{
	return g.Suspended;
}

ma_engine * Engine(void)
{
	return g.Initialized ? &g.EngineObj : nullptr;
}

ma_sound * Bus_Group(Bus bus)
{
	if (!g.Initialized || bus < 0 || bus >= BUS_COUNT || !g.GroupReady[bus]) {
		return nullptr;
	}
	return &g.Groups[bus];
}

void Set_Bus_Volume(Bus bus, float gain)
{
	if (!g.Initialized || bus < 0 || bus >= BUS_COUNT || !g.GroupReady[bus]) {
		return;
	}
	ma_sound_group_set_volume(&g.Groups[bus], std::clamp(gain, 0.0f, 4.0f));
}

void Set_Acoustic_Space(AudioDsp::AcousticSpace space, float cave_mix)
{
	g.Space.store(std::clamp(static_cast<int>(space), 0, static_cast<int>(AudioDsp::SPACE_COUNT) - 1), std::memory_order_relaxed);
	g.CaveMix.store(std::clamp(cave_mix, 0.0f, 1.0f), std::memory_order_relaxed);
}

void Set_Reverb_Enabled(bool enabled)
{
	g.ReverbEnabled.store(enabled, std::memory_order_relaxed);
}

void Trigger_Concussion(float strength)
{
	AudioDsp::MixPresetParams const pp = AudioDsp::Preset_Params(static_cast<AudioDsp::MixPreset>(g.MixPresetVal.load(std::memory_order_relaxed)));
	float const scaled = std::clamp(strength * pp.ConcussionScale, 0.0f, 1.0f);
	if (scaled <= 0.001f) {
		return;
	}
	float cur = g.PendingConcussion.load(std::memory_order_relaxed);
	while (scaled > cur && !g.PendingConcussion.compare_exchange_weak(cur, scaled, std::memory_order_release, std::memory_order_relaxed)) {
	}
}

void Set_Mid_Scoop(float db)
{
	g.MidScoopDb.store(std::clamp(db, -9.0f, 0.0f), std::memory_order_relaxed);
}

void Set_Brownout(float amount)
{
	g.BrownoutAmount.store(std::clamp(amount, 0.0f, 1.0f), std::memory_order_relaxed);
}

void Set_Mix_Preset(AudioDsp::MixPreset preset)
{
	int const clamped = std::clamp(static_cast<int>(preset), 0, static_cast<int>(AudioDsp::MIX_COUNT) - 1);
	g.MixPresetVal.store(clamped, std::memory_order_relaxed);
	g.CrossfeedEnabled.store(AudioDsp::Preset_Params(static_cast<AudioDsp::MixPreset>(clamped)).CrossfeedOn, std::memory_order_relaxed);
}

AudioDsp::MixPreset Get_Mix_Preset(void)
{
	return static_cast<AudioDsp::MixPreset>(g.MixPresetVal.load(std::memory_order_relaxed));
}

void Set_Comms_Enabled(bool enabled)
{
	g.CommsEnabled.store(enabled, std::memory_order_relaxed);
}

void Set_Headphone_Crossfeed(bool enabled)
{
	g.CrossfeedEnabled.store(enabled, std::memory_order_relaxed);
}

bool Get_Headphone_Crossfeed(void)
{
	return g.CrossfeedEnabled.load(std::memory_order_relaxed);
}

void Set_Classic_Music_Enhance(AudioDsp::ClassicMusicMode mode)
{
	int const clamped = std::clamp(static_cast<int>(mode), 0, static_cast<int>(AudioDsp::CLASSIC_MUSIC_COUNT) - 1);
	g.ClassicMusicModeVal.store(clamped, std::memory_order_relaxed);
}

AudioDsp::ClassicMusicMode Get_Classic_Music_Enhance(void)
{
	return static_cast<AudioDsp::ClassicMusicMode>(g.ClassicMusicModeVal.load(std::memory_order_relaxed));
}

float Get_Reverb_Scale(void)
{
	if (!g.ReverbEnabled.load(std::memory_order_relaxed)) {
		return 0.0f;
	}
	return AudioDsp::Preset_Params(Get_Mix_Preset()).ReverbScale;
}

float Get_Biome_Duck_Db(void)
{
	return AudioDsp::Preset_Params(Get_Mix_Preset()).BiomeDuckDb;
}

float Get_Ambience_Scale(void)
{
	return AudioDsp::Preset_Params(Get_Mix_Preset()).AmbienceScale;
}

float Get_Mid_Scoop_Db(void)
{
	return AudioDsp::Preset_Params(Get_Mix_Preset()).MidScoopDb;
}

// -----------------------------------------------------------------------------
// PcmStream API
// -----------------------------------------------------------------------------

PcmStream * Create_Stream(Bus bus, PcmFormat format, int channels, int sample_rate, int ring_bytes)
{
	if (!g.Initialized || !g.GraphReady || channels < 1 || channels > 2 || sample_rate <= 0) {
		return nullptr;
	}
	ma_sound_group * group = Bus_Group(bus);
	if (group == nullptr) {
		return nullptr;
	}

	ma_format const ma_fmt = (format == PCM_U8) ? ma_format_u8 : ma_format_s16;
	int const bytes_per_sample = (format == PCM_U8) ? 1 : 2;
	int const frame_bytes = bytes_per_sample * channels;
	int const frames = std::max(256, ring_bytes / frame_bytes);

	PcmStream * s = new (std::nothrow) PcmStream();
	if (s == nullptr) {
		return nullptr;
	}
	s->Format = ma_fmt;
	s->Channels = channels;
	s->SampleRate = sample_rate;
	s->FrameBytes = frame_bytes;
	s->RingBytes = frames * frame_bytes;

	ma_data_source_config ds_cfg = ma_data_source_config_init();
	ds_cfg.vtable = &g_StreamVtable;
	if (ma_data_source_init(&ds_cfg, &s->DsBase) != MA_SUCCESS) {
		delete s;
		return nullptr;
	}
	if (ma_pcm_rb_init(ma_fmt, static_cast<ma_uint32>(channels), static_cast<ma_uint32>(frames), nullptr, nullptr, &s->Rb) != MA_SUCCESS) {
		ma_data_source_uninit(&s->DsBase);
		delete s;
		return nullptr;
	}
	s->RbReady = true;

	ma_node * attach_target = static_cast<ma_node *>(group);
	if (bus == BUS_MUSIC && AudioDsp::Is_Classic_Music_Source(channels, sample_rate)) {
		ClassicMusicNode * enh = new (std::nothrow) ClassicMusicNode();
		if (enh != nullptr) {
			enh->Dsp.Reset(sample_rate, channels);
			enh->TargetGain.store(1.0f, std::memory_order_relaxed);
			enh->SnapGain.store(true, std::memory_order_relaxed);
			ma_node_graph * graph = ma_engine_get_node_graph(&g.EngineObj);
			if (Init_Fx_Node(graph, *enh, &g_ClassicMusicVtable)) {
				ma_node_attach_output_bus(&enh->Base, 0, group, 0);
				s->Enhancer = enh;
				attach_target = &enh->Base;
			} else {
				delete enh;
			}
		}
	}

	ma_sound_config snd_cfg = ma_sound_config_init_2(&g.EngineObj);
	snd_cfg.pDataSource = &s->DsBase;
	snd_cfg.flags = MA_SOUND_FLAG_NO_SPATIALIZATION;
	snd_cfg.pInitialAttachment = attach_target;
	snd_cfg.initialAttachmentInputBusIndex = 0;
	if (ma_sound_init_ex(&g.EngineObj, &snd_cfg, &s->Sound) != MA_SUCCESS) {
		if (s->Enhancer != nullptr) {
			if (s->Enhancer->Ready) {
				ma_node_detach_all_output_buses(&s->Enhancer->Base);
				Wait_Callback_Idle();
				Uninit_Fx_Node(*s->Enhancer);
			}
			delete s->Enhancer;
			s->Enhancer = nullptr;
		}
		ma_pcm_rb_uninit(&s->Rb);
		ma_data_source_uninit(&s->DsBase);
		delete s;
		return nullptr;
	}
	s->SoundReady = true;
	return s;
}

void Destroy_Stream(PcmStream * stream)
{
	if (stream == nullptr) {
		return;
	}
	bool wait_idle = false;
	if (stream->SoundReady) {
		ma_sound_stop(&stream->Sound);
		ma_node_detach_all_output_buses(&stream->Sound);
		wait_idle = true;
	}
	if (stream->Enhancer != nullptr && stream->Enhancer->Ready) {
		ma_node_detach_all_output_buses(&stream->Enhancer->Base);
		wait_idle = true;
	}
	if (wait_idle) {
		Wait_Callback_Idle();
	}
	if (stream->SoundReady) {
		ma_sound_uninit(&stream->Sound);
		stream->SoundReady = false;
	}
	if (stream->Enhancer != nullptr) {
		Uninit_Fx_Node(*stream->Enhancer);
		delete stream->Enhancer;
		stream->Enhancer = nullptr;
	}
	if (stream->RbReady) {
		ma_pcm_rb_uninit(&stream->Rb);
		stream->RbReady = false;
	}
	ma_data_source_uninit(&stream->DsBase);
	delete stream;
}

int Stream_Write(PcmStream * stream, void const * data, int bytes)
{
	if (stream == nullptr || !stream->RbReady || data == nullptr || bytes <= 0) {
		return 0;
	}
	int const total_frames = bytes / stream->FrameBytes;
	if (total_frames <= 0) {
		return 0;
	}
	uint8_t const * src = static_cast<uint8_t const *>(data);
	int written = 0;
	while (written < total_frames) {
		ma_uint32 want = static_cast<ma_uint32>(total_frames - written);
		void * rb_ptr = nullptr;
		if (ma_pcm_rb_acquire_write(&stream->Rb, &want, &rb_ptr) != MA_SUCCESS || want == 0 || rb_ptr == nullptr) {
			break;
		}
		std::memcpy(rb_ptr, src + static_cast<size_t>(written) * static_cast<size_t>(stream->FrameBytes), static_cast<size_t>(want) * static_cast<size_t>(stream->FrameBytes));
		ma_pcm_rb_commit_write(&stream->Rb, want);
		written += static_cast<int>(want);
	}
	return written * stream->FrameBytes;
}

int Stream_Available_Write_Bytes(PcmStream const * stream)
{
	if (stream == nullptr || !stream->RbReady) {
		return 0;
	}
	return static_cast<int>(ma_pcm_rb_available_write(const_cast<ma_pcm_rb *>(&stream->Rb))) * stream->FrameBytes;
}

int Stream_Buffered_Bytes(PcmStream const * stream)
{
	if (stream == nullptr || !stream->RbReady) {
		return 0;
	}
	return static_cast<int>(ma_pcm_rb_available_read(const_cast<ma_pcm_rb *>(&stream->Rb))) * stream->FrameBytes;
}

uint64_t Stream_Played_Bytes(PcmStream const * stream)
{
	if (stream == nullptr) {
		return 0;
	}
	return stream->FramesConsumed.load(std::memory_order_relaxed) * static_cast<uint64_t>(stream->FrameBytes);
}

void Stream_Mark_Eof(PcmStream * stream)
{
	if (stream != nullptr) {
		stream->EofFlag.store(true, std::memory_order_release);
	}
}

bool Stream_Is_Finished(PcmStream const * stream)
{
	if (stream == nullptr) {
		return true;
	}
	if (stream->SoundReady) {
		return ma_sound_at_end(&stream->Sound) != MA_FALSE;
	}
	return stream->FinishedFlag.load(std::memory_order_acquire);
}

bool Stream_Is_Playing(PcmStream const * stream)
{
	if (stream == nullptr || !stream->SoundReady) {
		return false;
	}
	return stream->PlayingFlag.load(std::memory_order_acquire) && !Stream_Is_Finished(stream);
}

void Stream_Set_Volume(PcmStream * stream, float gain)
{
	if (stream != nullptr && stream->SoundReady) {
		float const clamped = std::clamp(gain, 0.0f, 4.0f);
		if (stream->Enhancer != nullptr && stream->Enhancer->Ready) {
			// Apply user volume and fades after enhancement so noise gate, harmonic drive, and loudness matching stay level-invariant.
			stream->Enhancer->TargetGain.store(clamped, std::memory_order_relaxed);
			if (!stream->PlayingFlag.load(std::memory_order_acquire)) {
				stream->Enhancer->SnapGain.store(true, std::memory_order_release);
			}
			ma_sound_set_volume(&stream->Sound, 1.0f);
		} else {
			ma_sound_set_volume(&stream->Sound, clamped);
		}
	}
}

void Stream_Set_Pan(PcmStream * stream, float pan)
{
	if (stream != nullptr && stream->SoundReady) {
		ma_sound_set_pan(&stream->Sound, std::clamp(pan, -1.0f, 1.0f));
	}
}

void Stream_Set_Pitch(PcmStream * stream, float pitch)
{
	if (stream != nullptr && stream->SoundReady) {
		ma_sound_set_pitch(&stream->Sound, std::clamp(pitch, 0.1f, 4.0f));
	}
}

bool Stream_Start(PcmStream * stream)
{
	if (stream == nullptr || !stream->SoundReady) {
		return false;
	}
	stream->PlayingFlag.store(true, std::memory_order_release);
	return ma_sound_start(&stream->Sound) == MA_SUCCESS;
}

void Stream_Stop(PcmStream * stream)
{
	if (stream == nullptr || !stream->SoundReady) {
		return;
	}
	ma_sound_stop(&stream->Sound);
	stream->PlayingFlag.store(false, std::memory_order_release);
}

void Stream_Reset(PcmStream * stream)
{
	if (stream == nullptr) {
		return;
	}
	Stream_Stop(stream);
	Wait_Callback_Idle();
	if (stream->RbReady) {
		ma_pcm_rb_reset(&stream->Rb);
	}
	stream->FramesConsumed.store(0, std::memory_order_relaxed);
	stream->EofFlag.store(false, std::memory_order_release);
	stream->FinishedFlag.store(false, std::memory_order_release);
	if (stream->SoundReady) {
		ma_sound_seek_to_pcm_frame(&stream->Sound, 0);
	}
	if (stream->Enhancer != nullptr) {
		stream->Enhancer->Dsp.Reset(stream->SampleRate, stream->Channels);
		stream->Enhancer->SnapGain.store(true, std::memory_order_release);
	}
}

} // namespace AudioEngine
