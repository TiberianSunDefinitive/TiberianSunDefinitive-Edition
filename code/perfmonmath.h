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
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace PerfMonMath {

enum class Mode : int
{
	Off = 0,
	Compact = 1,
	Graphs = 2,
	Full = 3,
	Count = 4
};

enum class Corner : int
{
	TopRight = 0,
	TopLeft = 1,
	BottomLeft = 2,
	BottomRight = 3,
	Count = 4
};

enum class Bottleneck : int
{
	Balanced = 0,
	CpuMain = 1,
	CpuRender = 2,
	Gpu = 3,
	NetStall = 4,
	FrameCap = 5
};

enum class ThreadGroup : int
{
	GameMain = 0,
	Render = 1,
	RenderJobs = 2,
	ReadAhead = 3,
	PsoAhead = 4,
	Audio = 5,
	Capture = 6,
	NetUi = 7,
	DriverOther = 8,
	Count = 9
};

inline constexpr int THREAD_GROUP_COUNT = static_cast<int>(ThreadGroup::Count);
inline constexpr int DISPLAY_HISTORY = 300;
inline constexpr int PERCENTILE_WINDOW = 600;
inline constexpr int NET_HISTORY = 120;
inline constexpr int MAX_SPIKES = 10;

inline constexpr std::array<int, 4> SCALE_CHOICES = { 75, 100, 125, 150 };
inline constexpr std::array<int, 5> SPIKE_CHOICES_MS = { 0, 25, 33, 50, 100 };


inline int Clamp_Mode(int mode) noexcept
{
	return(std::clamp(mode, 0, static_cast<int>(Mode::Count) - 1));
}


inline int Clamp_Corner(int corner) noexcept
{
	return(std::clamp(corner, 0, static_cast<int>(Corner::Count) - 1));
}


inline int Clamp_Opacity(int opacity) noexcept
{
	return(std::clamp(opacity, 50, 100));
}


inline int Clamp_Scale(int scale) noexcept
{
	int best = SCALE_CHOICES[1];
	int best_dist = std::abs(scale - best);
	for (int choice : SCALE_CHOICES) {
		int const dist = std::abs(scale - choice);
		if (dist < best_dist) {
			best = choice;
			best_dist = dist;
		}
	}
	return(best);
}


inline int Step_Scale(int scale, int direction) noexcept
{
	int const cur = Clamp_Scale(scale);
	int idx = 1;
	for (std::size_t i = 0; i < SCALE_CHOICES.size(); ++i) {
		if (SCALE_CHOICES[i] == cur) {
			idx = static_cast<int>(i);
			break;
		}
	}
	int const n = static_cast<int>(SCALE_CHOICES.size());
	return(SCALE_CHOICES[(idx + (direction < 0 ? -1 : 1) + n) % n]);
}


inline int Clamp_Spike_Threshold(int ms) noexcept
{
	if (ms <= 0) {
		return(0);
	}
	int best = SPIKE_CHOICES_MS[3];
	int best_dist = std::abs(ms - best);
	for (std::size_t i = 1; i < SPIKE_CHOICES_MS.size(); ++i) {
		int const dist = std::abs(ms - SPIKE_CHOICES_MS[i]);
		if (dist < best_dist) {
			best = SPIKE_CHOICES_MS[i];
			best_dist = dist;
		}
	}
	return(best);
}


inline int Step_Spike_Threshold(int ms, int direction) noexcept
{
	int const cur = Clamp_Spike_Threshold(ms);
	int idx = 3;
	for (std::size_t i = 0; i < SPIKE_CHOICES_MS.size(); ++i) {
		if (SPIKE_CHOICES_MS[i] == cur) {
			idx = static_cast<int>(i);
			break;
		}
	}
	int const n = static_cast<int>(SPIKE_CHOICES_MS.size());
	return(SPIKE_CHOICES_MS[(idx + (direction < 0 ? -1 : 1) + n) % n]);
}


inline char const * Mode_Label(int mode) noexcept
{
	switch (static_cast<Mode>(Clamp_Mode(mode))) {
		case Mode::Off: return("Off");
		case Mode::Compact: return("Compact");
		case Mode::Graphs: return("Graphs");
		case Mode::Full: return("Full");
		default: return("Off");
	}
}


inline char const * Corner_Label(int corner) noexcept
{
	switch (static_cast<Corner>(Clamp_Corner(corner))) {
		case Corner::TopRight: return("Top-Right");
		case Corner::TopLeft: return("Top-Left");
		case Corner::BottomLeft: return("Bottom-Left");
		case Corner::BottomRight: return("Bottom-Right");
		default: return("Top-Right");
	}
}


inline char const * Bottleneck_Tag(Bottleneck b) noexcept
{
	switch (b) {
		case Bottleneck::Balanced: return("BALANCED");
		case Bottleneck::CpuMain: return("CPU-MAIN");
		case Bottleneck::CpuRender: return("CPU-REND");
		case Bottleneck::Gpu: return("GPU");
		case Bottleneck::NetStall: return("NET-STALL");
		case Bottleneck::FrameCap: return("VSYNC/CAP");
		default: return("BALANCED");
	}
}


inline char const * Thread_Group_Label(ThreadGroup group) noexcept
{
	switch (group) {
		case ThreadGroup::GameMain: return("Main");
		case ThreadGroup::Render: return("Render");
		case ThreadGroup::RenderJobs: return("Jobs");
		case ThreadGroup::ReadAhead: return("ReadAhead");
		case ThreadGroup::PsoAhead: return("PsoAhead");
		case ThreadGroup::Audio: return("Audio");
		case ThreadGroup::Capture: return("Capture");
		case ThreadGroup::NetUi: return("Net/UI");
		case ThreadGroup::DriverOther: return("Driver/Oth");
		default: return("Other");
	}
}


inline bool Contains_ICase(std::string_view haystack, std::string_view needle) noexcept
{
	if (needle.empty()) {
		return(true);
	}
	if (haystack.size() < needle.size()) {
		return(false);
	}
	for (std::size_t i = 0; i <= haystack.size() - needle.size(); ++i) {
		bool match = true;
		for (std::size_t j = 0; j < needle.size(); ++j) {
			unsigned char const a = static_cast<unsigned char>(haystack[i + j]);
			unsigned char const b = static_cast<unsigned char>(needle[j]);
			if (std::tolower(a) != std::tolower(b)) {
				match = false;
				break;
			}
		}
		if (match) {
			return(true);
		}
	}
	return(false);
}


inline ThreadGroup Classify_Thread_Name(std::string_view name, bool is_main, bool is_render) noexcept
{
	if (is_main) {
		return(ThreadGroup::GameMain);
	}
	if (is_render) {
		return(ThreadGroup::Render);
	}
	if (Contains_ICase(name, "renderjob") || Contains_ICase(name, "render job")) {
		return(ThreadGroup::RenderJobs);
	}
	if (Contains_ICase(name, "opents render") || Contains_ICase(name, "bgfx")) {
		return(ThreadGroup::Render);
	}
	if (Contains_ICase(name, "readahead") || Contains_ICase(name, "read ahead") || Contains_ICase(name, "motionmap") || Contains_ICase(name, "signsheet")) {
		return(ThreadGroup::ReadAhead);
	}
	if (Contains_ICase(name, "pipeline") || Contains_ICase(name, "psoahead") || Contains_ICase(name, "pso")) {
		return(ThreadGroup::PsoAhead);
	}
	if (Contains_ICase(name, "audio") || Contains_ICase(name, "wasapi") || Contains_ICase(name, "sound") || Contains_ICase(name, "speech")) {
		return(ThreadGroup::Audio);
	}
	if (Contains_ICase(name, "clip") || Contains_ICase(name, "capture") || Contains_ICase(name, "screenshot") || Contains_ICase(name, "perflog")) {
		return(ThreadGroup::Capture);
	}
	if (Contains_ICase(name, "net") || Contains_ICase(name, "discord") || Contains_ICase(name, "keyhold") || Contains_ICase(name, "epic") || Contains_ICase(name, "xwis") || Contains_ICase(name, "tunnel") || Contains_ICase(name, "p2p")) {
		return(ThreadGroup::NetUi);
	}
	return(ThreadGroup::DriverOther);
}


template <typename T, std::size_t N>
class RingBuffer
{
public:
	void Clear(void) noexcept
	{
		Head = 0;
		Count = 0;
	}

	void Push(T const & value) noexcept
	{
		Data[Head] = value;
		Head = (Head + 1) % N;
		if (Count < N) {
			++Count;
		}
	}

	std::size_t Size(void) const noexcept { return(Count); }
	constexpr std::size_t Capacity(void) const noexcept { return(N); }
	bool Empty(void) const noexcept { return(Count == 0); }

	T const & Newest(void) const noexcept
	{
		return(Data[(Head + N - 1) % N]);
	}

	T const & At_Chronological(std::size_t index) const noexcept
	{
		std::size_t const start = (Count < N) ? 0 : Head;
		return(Data[(start + index) % N]);
	}

private:
	std::array<T, N> Data = {};
	std::size_t Head = 0;
	std::size_t Count = 0;
};


struct PresentSample
{
	uint64_t TimestampMs = 0;
	uint64_t FrameSeq = 0;
	int SimFrame = 0;
	float IntervalMs = 0.0f;
	float CpuBodyMs = 0.0f;
	float SimTotalMs = 0.0f;
	float SimAiMs = 0.0f;
	float AiHousesMs = 0.0f;
	float AiTeamsMs = 0.0f;
	float SimQueueMs = 0.0f;
	float RenderPrepMs = 0.0f;
	float TerrainPrepMs = 0.0f;
	float SpriteRecMs = 0.0f;
	float LightListsMs = 0.0f;
	float ShroudMs = 0.0f;
	float WeatherMs = 0.0f;
	float CombatFxMs = 0.0f;
	float HudMs = 0.0f;
	float RadarMs = 0.0f;
	float PresentMs = 0.0f;
	float ApiWaitMs = 0.0f;
	float RtBusyMs = 0.0f;
	float RtCycleMs = 0.0f;
	float GpuMs = 0.0f;
	float GvWorldMs = 0.0f;
	float GvObjectsMs = 0.0f;
	float GvLightMs = 0.0f;
	float GvMaterialMs = 0.0f;
	float GvWavesMs = 0.0f;
	float GvShowMs = 0.0f;
	float GvHazeMs = 0.0f;
	float GvPostMs = 0.0f;
	float GvHdrMs = 0.0f;
	float GvOverlaysMs = 0.0f;
	float GvOtherMs = 0.0f;
	float WaitRenderMs = 0.0f;
	float WaitSubmitMs = 0.0f;
	float PsoMs = 0.0f;
	int PsosMade = 0;
	int PsosNew = 0;
	uint32_t DrawCalls = 0;
	uint32_t ComputeCalls = 0;
	uint32_t BlitCalls = 0;
	uint32_t Triangles = 0;
	float TransientVbKb = 0.0f;
	float TransientIbKb = 0.0f;
	float HdUploadKb = 0.0f;
	float SheetUploadKb = 0.0f;
	uint32_t MaxGpuLatency = 0;
	float VramUsedMb = 0.0f;
	float VramBudgetMb = 0.0f;
	float RamWsMb = 0.0f;
	float RamPrivMb = 0.0f;
	float ProcCpuPct = 0.0f;
	float SysCpuPct = 0.0f;
	std::array<float, THREAD_GROUP_COUNT> GroupCpuPct = {};
	int RenderJobsActive = 0;
	float RenderJobsPerFrame = 0.0f;
	float SimTps = 0.0f;
	float NetRttMs = -1.0f;
	float NetRttPeakMs = -1.0f;
	float NetJitterMs = 0.0f;
	int NetLossPct = 0;
	int NetResends = 0;
	int NetMaxAhead = 0;
	int NetInputDelayMs = -1;
	float NetStallMs = 0.0f;
	uint32_t NetStallsTotal = 0;
	float Zoom = 1.0f;
	int EntitiesTotal = 0;
	float MonitorOverheadMs = 0.0f;
	Bottleneck BottleneckState = Bottleneck::Balanced;
};


struct FrameStats
{
	float AvgFps = 0.0f;
	float AvgMs = 0.0f;
	float MinMs = 0.0f;
	float P50Ms = 0.0f;
	float P95Ms = 0.0f;
	float P99Ms = 0.0f;
	float P999Ms = 0.0f;
	float MaxMs = 0.0f;
	float Low1PctFps = 0.0f;
	float Low01PctFps = 0.0f;
	float JitterMs = 0.0f;
	uint32_t StutterCount = 0;
	std::size_t SampleCount = 0;
};


inline float Sorted_Percentile(std::vector<float> const & sorted_asc, double pct) noexcept
{
	if (sorted_asc.empty()) {
		return(0.0f);
	}
	if (sorted_asc.size() == 1) {
		return(sorted_asc[0]);
	}
	double const clamped = std::clamp(pct, 0.0, 1.0);
	std::size_t const idx = static_cast<std::size_t>(std::floor(clamped * static_cast<double>(sorted_asc.size() - 1)));
	return(sorted_asc[std::min(idx, sorted_asc.size() - 1)]);
}


inline float Compute_Low_Pct_Fps(std::vector<float> const & sorted_desc, double total_ms, double fraction) noexcept
{
	if (sorted_desc.empty() || total_ms <= 0.0) {
		return(0.0f);
	}
	double const target_ms = std::max(0.001, total_ms * fraction);
	double acc_ms = 0.0;
	std::size_t acc_frames = 0;
	for (float ms : sorted_desc) {
		acc_ms += static_cast<double>(ms);
		++acc_frames;
		if (acc_ms >= target_ms) {
			break;
		}
	}
	return(acc_ms > 0.0 ? static_cast<float>(static_cast<double>(acc_frames) * 1000.0 / acc_ms) : 0.0f);
}


inline float Compute_Graph_Ceiling(std::vector<float> const & visible_ms)
{
	std::vector<float> valid;
	valid.reserve(visible_ms.size());
	for (float ms : visible_ms) {
		if (std::isfinite(ms) && ms > 0.0f) {
			valid.push_back(ms);
		}
	}
	if (valid.empty()) {
		return(33.3f);
	}
	std::sort(valid.begin(), valid.end());
	float const p95 = Sorted_Percentile(valid, 0.95);
	float ref = std::clamp(p95 * 1.4f, 16.7f, 200.0f);
	if (valid.back() <= 200.0f) {
		ref = std::max(ref, valid.back());
	}
	static constexpr float caps[] = { 16.7f, 33.3f, 50.0f, 100.0f, 200.0f };
	for (float c : caps) {
		if (ref <= c) {
			return(c);
		}
	}
	return(200.0f);
}


inline float Effective_Spike_Threshold(float p50_ms, int user_threshold_ms) noexcept
{
	if (user_threshold_ms <= 0) {
		return(0.0f);
	}
	float const auto_floor = std::max(33.33f, p50_ms * 2.2f);
	return(std::min(static_cast<float>(user_threshold_ms), auto_floor));
}


inline FrameStats Compute_Frame_Stats(std::vector<float> const & intervals_ms, int spike_threshold_ms)
{
	FrameStats out;
	std::vector<float> valid;
	valid.reserve(intervals_ms.size());
	double total_ms = 0.0;
	double jitter_sq_sum = 0.0;
	std::size_t jitter_n = 0;
	float prev = 0.0f;
	bool have_prev = false;
	for (float ms : intervals_ms) {
		if (!std::isfinite(ms) || ms <= 0.0f) {
			continue;
		}
		valid.push_back(ms);
		total_ms += static_cast<double>(ms);
		if (have_prev) {
			double const d = static_cast<double>(ms - prev);
			jitter_sq_sum += d * d;
			++jitter_n;
		}
		prev = ms;
		have_prev = true;
	}
	if (valid.empty()) {
		return(out);
	}

	out.SampleCount = valid.size();
	out.AvgMs = static_cast<float>(total_ms / static_cast<double>(valid.size()));
	out.AvgFps = (out.AvgMs > 0.0f) ? (1000.0f / out.AvgMs) : 0.0f;
	out.JitterMs = (jitter_n > 0) ? static_cast<float>(std::sqrt(jitter_sq_sum / static_cast<double>(jitter_n))) : 0.0f;

	std::sort(valid.begin(), valid.end());
	out.MinMs = valid.front();
	out.MaxMs = valid.back();
	out.P50Ms = Sorted_Percentile(valid, 0.50);
	out.P95Ms = Sorted_Percentile(valid, 0.95);
	out.P99Ms = Sorted_Percentile(valid, 0.99);
	out.P999Ms = Sorted_Percentile(valid, 0.999);

	float const threshold = (spike_threshold_ms > 0) ? static_cast<float>(spike_threshold_ms) : 0.0f;
	if (threshold > 0.0f) {
		float const auto_thresh = std::max(33.33f, out.P50Ms * 2.2f);
		float const eff = std::max(threshold, 0.0f);
		for (float ms : valid) {
			if (ms > eff || ms > auto_thresh) {
				++out.StutterCount;
			}
		}
	}

	std::reverse(valid.begin(), valid.end());
	out.Low1PctFps = Compute_Low_Pct_Fps(valid, total_ms, 0.01);
	out.Low01PctFps = Compute_Low_Pct_Fps(valid, total_ms, 0.001);
	return(out);
}


inline Bottleneck Classify_Bottleneck(
	float interval_ms,
	float cpu_main_work_ms,
	float rt_busy_ms,
	float gpu_ms,
	float net_stall_ms,
	bool net_stall_active,
	bool vsync_or_capped,
	float target_frame_ms) noexcept
{
	if (net_stall_active || net_stall_ms >= 15.0f) {
		return(Bottleneck::NetStall);
	}
	if (interval_ms <= 0.0f) {
		return(Bottleneck::Balanced);
	}
	float const max_cpu = std::max(cpu_main_work_ms, rt_busy_ms);
	float const max_work = std::max(gpu_ms, max_cpu);
	if (vsync_or_capped && target_frame_ms > 0.0f
		&& interval_ms >= target_frame_ms * 0.90f
		&& interval_ms <= target_frame_ms * 1.10f
		&& max_work < target_frame_ms * 0.80f) {
		return(Bottleneck::FrameCap);
	}
	float const floor_ms = interval_ms * 0.45f;
	if (gpu_ms >= floor_ms && gpu_ms >= cpu_main_work_ms * 1.15f && gpu_ms >= rt_busy_ms * 1.15f) {
		return(Bottleneck::Gpu);
	}
	if (cpu_main_work_ms >= floor_ms && cpu_main_work_ms >= gpu_ms * 1.15f && cpu_main_work_ms >= rt_busy_ms * 1.15f) {
		return(Bottleneck::CpuMain);
	}
	if (rt_busy_ms >= floor_ms && rt_busy_ms >= gpu_ms * 1.15f && rt_busy_ms >= cpu_main_work_ms * 1.15f) {
		return(Bottleneck::CpuRender);
	}
	return(Bottleneck::Balanced);
}


inline float Compute_Thread_Cpu_Pct(uint64_t delta_cpu_100ns, uint64_t delta_wall_100ns, unsigned core_count, bool normalize_system) noexcept
{
	if (delta_wall_100ns == 0) {
		return(0.0f);
	}
	double pct = 100.0 * static_cast<double>(delta_cpu_100ns) / static_cast<double>(delta_wall_100ns);
	if (normalize_system) {
		double const cores = static_cast<double>(std::max(1u, core_count));
		pct = std::clamp(pct / cores, 0.0, 100.0);
	} else {
		double const cap = 100.0 * static_cast<double>(std::max(1u, core_count));
		pct = std::clamp(pct, 0.0, cap);
	}
	return(static_cast<float>(pct));
}


inline float Compute_Driver_Other_Pct(float proc_cpu_one_core_pct, std::array<float, THREAD_GROUP_COUNT> const & groups) noexcept
{
	double sum_tracked = 0.0;
	for (int g = 0; g < THREAD_GROUP_COUNT; ++g) {
		if (g != static_cast<int>(ThreadGroup::DriverOther)) {
			sum_tracked += static_cast<double>(std::max(0.0f, groups[g]));
		}
	}
	double const rem = static_cast<double>(std::max(0.0f, proc_cpu_one_core_pct)) - sum_tracked;
	return(static_cast<float>(std::max(0.0, rem)));
}


struct NetPeerInput
{
	bool HasSample = false;
	float AvgMs = -1.0f;
	float LiveMs = -1.0f;
	float PeakMs = -1.0f;
	int LossPct = 0;
	int RecentResends = 0;
};

struct NetAggSnapshot
{
	bool HasPeers = false;
	float AvgRttMs = -1.0f;
	float WorstRttMs = -1.0f;
	float PeakRttMs = -1.0f;
	float JitterMs = 0.0f;
	int MaxLossPct = 0;
	int TotalResends = 0;
	int InputDelayMs = -1;
};


inline int Input_Delay_Ms(int max_ahead_frames, int desired_fps) noexcept
{
	if (max_ahead_frames <= 0 || desired_fps <= 0) {
		return(-1);
	}
	return((max_ahead_frames * 1000 + desired_fps / 2) / desired_fps);
}


inline NetAggSnapshot Aggregate_Net_Snapshot(
	std::vector<NetPeerInput> const & peers,
	float prev_worst_rtt_ms,
	float prev_jitter_ms,
	int max_ahead_frames,
	int desired_fps) noexcept
{
	NetAggSnapshot out;
	out.InputDelayMs = Input_Delay_Ms(max_ahead_frames, desired_fps);
	double sum = 0.0;
	int count = 0;
	float worst = -1.0f;
	float peak = -1.0f;
	int max_loss = 0;
	int total_resends = 0;

	for (NetPeerInput const & p : peers) {
		max_loss = std::max(max_loss, std::clamp(p.LossPct, 0, 100));
		total_resends += std::max(0, p.RecentResends);
		if (!p.HasSample) {
			continue;
		}
		float const rtt = std::max(0.0f, p.LiveMs >= 0.0f ? p.LiveMs : p.AvgMs);
		sum += static_cast<double>(rtt);
		++count;
		worst = std::max(worst, rtt);
		peak = std::max(peak, std::max(p.PeakMs, rtt));
	}

	out.MaxLossPct = max_loss;
	out.TotalResends = total_resends;
	if (count > 0) {
		out.HasPeers = true;
		out.AvgRttMs = static_cast<float>(sum / static_cast<double>(count));
		out.WorstRttMs = worst;
		out.PeakRttMs = peak;
		if (prev_worst_rtt_ms >= 0.0f) {
			float const diff = std::fabs(worst - prev_worst_rtt_ms);
			out.JitterMs = prev_jitter_ms + (diff - prev_jitter_ms) * 0.25f;
		} else {
			out.JitterMs = prev_jitter_ms;
		}
	} else {
		out.JitterMs = prev_jitter_ms;
	}
	return(out);
}


struct PanelRect
{
	int X = 0;
	int Y = 0;
	int W = 0;
	int H = 0;
};


inline PanelRect Compute_Panel_Rect(
	int viewport_w,
	int viewport_h,
	int panel_w,
	int panel_h,
	Corner corner,
	int margin,
	int reserve_top_left_x,
	int reserve_top_left_y) noexcept
{
	PanelRect r;
	r.W = std::max(0, std::min(panel_w, viewport_w));
	r.H = std::max(0, std::min(panel_h, viewport_h));
	if (viewport_w <= 0 || viewport_h <= 0 || r.W == 0 || r.H == 0) {
		return(r);
	}
	int const m = std::max(0, margin);
	switch (corner) {
		case Corner::TopRight:
			r.X = viewport_w - r.W - m;
			r.Y = m;
			break;
		case Corner::TopLeft:
			r.X = m;
			r.Y = std::max(m, reserve_top_left_y);
			if (reserve_top_left_y <= m && reserve_top_left_x > m) {
				r.X = reserve_top_left_x;
			}
			break;
		case Corner::BottomLeft:
			r.X = m;
			r.Y = viewport_h - r.H - m;
			break;
		case Corner::BottomRight:
			r.X = viewport_w - r.W - m;
			r.Y = viewport_h - r.H - m;
			break;
		default:
			r.X = viewport_w - r.W - m;
			r.Y = m;
			break;
	}
	r.X = std::clamp(r.X, 0, std::max(0, viewport_w - r.W));
	r.Y = std::clamp(r.Y, 0, std::max(0, viewport_h - r.H));
	return(r);
}


inline char const * Dominant_Stage_Name(PresentSample const & s) noexcept
{
	float best = 0.0f;
	char const * name = "balanced";
	auto consider = [&](float v, char const * label) {
		if (v > best) {
			best = v;
			name = label;
		}
	};
	consider(s.NetStallMs, "net_stall");
	consider(s.GpuMs, "gpu");
	consider(s.RtBusyMs, "render_thread");
	consider(s.SimAiMs, "sim_ai");
	consider(s.TerrainPrepMs, "terrain_prep");
	consider(s.SpriteRecMs, "sprite_rec");
	consider(s.LightListsMs, "light_lists");
	consider(s.ShroudMs, "shroud");
	consider(s.WeatherMs, "weather");
	consider(s.CombatFxMs, "combat_fx");
	consider(s.HudMs, "hud");
	consider(s.RadarMs, "radar");
	consider(s.ApiWaitMs, "api_wait");
	consider(s.PsoMs, "pso_build");
	consider(s.PresentMs, "present");
	return(name);
}


inline char const * Csv_Header(void) noexcept
{
	return(
		"timestamp_ms,frame_seq,sim_frame,interval_ms,cpu_body_ms,sim_total_ms,sim_ai_ms,ai_houses_ms,ai_teams_ms,sim_queue_ms,"
		"render_prep_ms,terrain_prep_ms,sprite_rec_ms,light_lists_ms,shroud_ms,weather_ms,combat_fx_ms,hud_ms,radar_ms,"
		"present_ms,api_wait_ms,rt_busy_ms,rt_cycle_ms,gpu_ms,"
		"gv_world_ms,gv_objects_ms,gv_light_ms,gv_material_ms,gv_waves_ms,gv_show_ms,gv_haze_ms,gv_post_ms,gv_hdr_ms,gv_overlays_ms,gv_other_ms,"
		"wait_render_ms,wait_submit_ms,pso_ms,psos_made,psos_new,"
		"draw_calls,compute_calls,blit_calls,triangles,transient_vb_kb,transient_ib_kb,hd_upload_kb,sheet_upload_kb,max_gpu_latency,"
		"vram_used_mb,vram_budget_mb,ram_ws_mb,ram_priv_mb,"
		"proc_cpu_pct,sys_cpu_pct,"
		"cpu_main_pct,cpu_render_pct,cpu_jobs_pct,cpu_readahead_pct,cpu_psoahead_pct,cpu_audio_pct,cpu_capture_pct,cpu_netui_pct,cpu_driver_other_pct,"
		"render_jobs_active,render_jobs_per_frame,sim_tps,"
		"net_rtt_ms,net_rtt_peak_ms,net_jitter_ms,net_loss_pct,net_resends,net_max_ahead,net_input_delay_ms,net_stall_ms,net_stalls_total,"
		"zoom,entities_total,monitor_overhead_ms,bottleneck"
	);
}


inline std::string Format_Csv_Row(PresentSample const & s)
{
	char buf[1536];
	int const len = std::snprintf(buf, sizeof(buf),
		"%llu,%llu,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,"
		"%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,"
		"%.3f,%.3f,%.3f,%.3f,%.3f,"
		"%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,"
		"%.3f,%.3f,%.3f,%d,%d,"
		"%u,%u,%u,%u,%.1f,%.1f,%.1f,%.1f,%u,"
		"%.1f,%.1f,%.1f,%.1f,"
		"%.2f,%.2f,"
		"%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,"
		"%d,%.2f,%.2f,"
		"%.1f,%.1f,%.2f,%d,%d,%d,%d,%.2f,%u,"
		"%.2f,%d,%.3f,%s",
		static_cast<unsigned long long>(s.TimestampMs),
		static_cast<unsigned long long>(s.FrameSeq),
		s.SimFrame,
		s.IntervalMs, s.CpuBodyMs, s.SimTotalMs, s.SimAiMs, s.AiHousesMs, s.AiTeamsMs, s.SimQueueMs,
		s.RenderPrepMs, s.TerrainPrepMs, s.SpriteRecMs, s.LightListsMs, s.ShroudMs, s.WeatherMs, s.CombatFxMs, s.HudMs, s.RadarMs,
		s.PresentMs, s.ApiWaitMs, s.RtBusyMs, s.RtCycleMs, s.GpuMs,
		s.GvWorldMs, s.GvObjectsMs, s.GvLightMs, s.GvMaterialMs, s.GvWavesMs, s.GvShowMs, s.GvHazeMs, s.GvPostMs, s.GvHdrMs, s.GvOverlaysMs, s.GvOtherMs,
		s.WaitRenderMs, s.WaitSubmitMs, s.PsoMs, s.PsosMade, s.PsosNew,
		s.DrawCalls, s.ComputeCalls, s.BlitCalls, s.Triangles, s.TransientVbKb, s.TransientIbKb, s.HdUploadKb, s.SheetUploadKb, s.MaxGpuLatency,
		s.VramUsedMb, s.VramBudgetMb, s.RamWsMb, s.RamPrivMb,
		s.ProcCpuPct, s.SysCpuPct,
		s.GroupCpuPct[0], s.GroupCpuPct[1], s.GroupCpuPct[2], s.GroupCpuPct[3], s.GroupCpuPct[4], s.GroupCpuPct[5], s.GroupCpuPct[6], s.GroupCpuPct[7], s.GroupCpuPct[8],
		s.RenderJobsActive, s.RenderJobsPerFrame, s.SimTps,
		s.NetRttMs, s.NetRttPeakMs, s.NetJitterMs, s.NetLossPct, s.NetResends, s.NetMaxAhead, s.NetInputDelayMs, s.NetStallMs, s.NetStallsTotal,
		s.Zoom, s.EntitiesTotal, s.MonitorOverheadMs, Bottleneck_Tag(s.BottleneckState));
	return(len > 0 ? std::string(buf, static_cast<std::size_t>(std::min<int>(len, sizeof(buf) - 1))) : std::string());
}


struct SpikeRecord
{
	uint64_t TimestampMs = 0;
	uint64_t FrameSeq = 0;
	int SimFrame = 0;
	float IntervalMs = 0.0f;
	float GpuMs = 0.0f;
	float ProcCpuPct = 0.0f;
	float VramUsedMb = 0.0f;
	float NetStallMs = 0.0f;
	std::string DominantStage;
};


struct SessionSummary
{
	static constexpr std::size_t RESERVOIR_CAP = 16384;

	std::string Scenario;
	std::string Renderer;
	int ViewportW = 0;
	int ViewportH = 0;
	int LogicalCores = 1;
	uint64_t StartedMs = 0;
	uint64_t EndedMs = 0;
	uint64_t Frames = 0;
	double TotalIntervalMs = 0.0;
	double MinMs = 0.0;
	double MaxMs = 0.0;
	double SumGpuMs = 0.0;
	double SumSimTotalMs = 0.0;
	double SumSimAiMs = 0.0;
	double SumTerrainPrepMs = 0.0;
	double SumSpriteRecMs = 0.0;
	double SumLightListsMs = 0.0;
	double SumShroudMs = 0.0;
	double SumWeatherMs = 0.0;
	double SumCombatFxMs = 0.0;
	double SumHudMs = 0.0;
	double SumPresentMs = 0.0;
	double SumApiWaitMs = 0.0;
	double SumRtBusyMs = 0.0;
	double SumMonitorMs = 0.0;
	float PeakVramMb = 0.0f;
	float PeakRamWsMb = 0.0f;
	float PeakRamPrivMb = 0.0f;
	float PeakNetRttMs = -1.0f;
	double SumNetRttMs = 0.0;
	uint64_t NetRttSamples = 0;
	int MaxNetLossPct = 0;
	uint32_t NetStallsTotal = 0;
	std::array<uint64_t, 6> BottleneckCounts = {};
	std::array<double, THREAD_GROUP_COUNT> SumGroupCpu = {};
	std::array<float, THREAD_GROUP_COUNT> PeakGroupCpu = {};
	std::vector<float> IntervalSample;
	std::vector<SpikeRecord> WorstSpikes;
	uint64_t RngState = 0x9E3779B97F4A7C15ULL;
	int SpikeThresholdMs = 50;

	void Reset(std::string scenario, std::string renderer, int width, int height, int cores, uint64_t now_ms, int spike_threshold_ms)
	{
		*this = SessionSummary();
		Scenario = std::move(scenario);
		Renderer = std::move(renderer);
		ViewportW = width;
		ViewportH = height;
		LogicalCores = std::max(1, cores);
		StartedMs = now_ms;
		EndedMs = now_ms;
		SpikeThresholdMs = spike_threshold_ms;
		IntervalSample.reserve(std::min<std::size_t>(RESERVOIR_CAP, 4096));
	}

	uint64_t Next_Rng(void) noexcept
	{
		RngState += 0x9E3779B97F4A7C15ULL;
		uint64_t z = RngState;
		z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
		z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
		return(z ^ (z >> 31));
	}

	void Add(PresentSample const & s)
	{
		if (Frames == 0) {
			MinMs = s.IntervalMs;
			MaxMs = s.IntervalMs;
		} else if (s.IntervalMs > 0.0f) {
			MinMs = std::min(MinMs, static_cast<double>(s.IntervalMs));
			MaxMs = std::max(MaxMs, static_cast<double>(s.IntervalMs));
		}
		++Frames;
		EndedMs = s.TimestampMs;
		TotalIntervalMs += static_cast<double>(s.IntervalMs);
		SumGpuMs += s.GpuMs;
		SumSimTotalMs += s.SimTotalMs;
		SumSimAiMs += s.SimAiMs;
		SumTerrainPrepMs += s.TerrainPrepMs;
		SumSpriteRecMs += s.SpriteRecMs;
		SumLightListsMs += s.LightListsMs;
		SumShroudMs += s.ShroudMs;
		SumWeatherMs += s.WeatherMs;
		SumCombatFxMs += s.CombatFxMs;
		SumHudMs += s.HudMs;
		SumPresentMs += s.PresentMs;
		SumApiWaitMs += s.ApiWaitMs;
		SumRtBusyMs += s.RtBusyMs;
		SumMonitorMs += s.MonitorOverheadMs;
		PeakVramMb = std::max(PeakVramMb, s.VramUsedMb);
		PeakRamWsMb = std::max(PeakRamWsMb, s.RamWsMb);
		PeakRamPrivMb = std::max(PeakRamPrivMb, s.RamPrivMb);
		if (s.NetRttMs >= 0.0f) {
			SumNetRttMs += s.NetRttMs;
			++NetRttSamples;
			PeakNetRttMs = std::max(PeakNetRttMs, s.NetRttPeakMs >= 0.0f ? s.NetRttPeakMs : s.NetRttMs);
		}
		MaxNetLossPct = std::max(MaxNetLossPct, s.NetLossPct);
		NetStallsTotal = std::max(NetStallsTotal, s.NetStallsTotal);

		int const b = static_cast<int>(s.BottleneckState);
		if (b >= 0 && b < static_cast<int>(BottleneckCounts.size())) {
			++BottleneckCounts[b];
		}
		for (int g = 0; g < THREAD_GROUP_COUNT; ++g) {
			SumGroupCpu[g] += s.GroupCpuPct[g];
			PeakGroupCpu[g] = std::max(PeakGroupCpu[g], s.GroupCpuPct[g]);
		}

		if (s.IntervalMs > 0.0f) {
			if (IntervalSample.size() < RESERVOIR_CAP) {
				IntervalSample.push_back(s.IntervalMs);
			} else {
				uint64_t const j = Next_Rng() % Frames;
				if (j < RESERVOIR_CAP) {
					IntervalSample[static_cast<std::size_t>(j)] = s.IntervalMs;
				}
			}

			bool const qualifies = WorstSpikes.size() < MAX_SPIKES || s.IntervalMs > WorstSpikes.back().IntervalMs;
			if (qualifies && (SpikeThresholdMs <= 0 || s.IntervalMs >= static_cast<float>(SpikeThresholdMs) || WorstSpikes.size() < MAX_SPIKES)) {
				SpikeRecord rec;
				rec.TimestampMs = s.TimestampMs;
				rec.FrameSeq = s.FrameSeq;
				rec.SimFrame = s.SimFrame;
				rec.IntervalMs = s.IntervalMs;
				rec.GpuMs = s.GpuMs;
				rec.ProcCpuPct = s.ProcCpuPct;
				rec.VramUsedMb = s.VramUsedMb;
				rec.NetStallMs = s.NetStallMs;
				rec.DominantStage = Dominant_Stage_Name(s);
				WorstSpikes.push_back(std::move(rec));
				std::sort(WorstSpikes.begin(), WorstSpikes.end(), [](SpikeRecord const & a, SpikeRecord const & b) {
					return(a.IntervalMs > b.IntervalMs);
				});
				if (WorstSpikes.size() > MAX_SPIKES) {
					WorstSpikes.resize(MAX_SPIKES);
				}
			}
		}
	}
};


inline std::string Escape_Json(std::string_view text)
{
	std::string out;
	out.reserve(text.size() + 8);
	for (char c : text) {
		switch (c) {
			case '\\': out += "\\\\"; break;
			case '"': out += "\\\""; break;
			case '\n': out += "\\n"; break;
			case '\r': out += "\\r"; break;
			case '\t': out += "\\t"; break;
			default:
				if (static_cast<unsigned char>(c) < 0x20) {
					char hex[8];
					std::snprintf(hex, sizeof(hex), "\\u%04x", static_cast<unsigned char>(c));
					out += hex;
				} else {
					out.push_back(c);
				}
				break;
		}
	}
	return(out);
}


inline std::string Format_Summary_Json(SessionSummary const & sum)
{
	FrameStats const stats = Compute_Frame_Stats(sum.IntervalSample, sum.SpikeThresholdMs);
	double const denom = (sum.Frames > 0) ? static_cast<double>(sum.Frames) : 1.0;
	double const avg_ms = (sum.Frames > 0) ? (sum.TotalIntervalMs / denom) : 0.0;
	double const avg_fps = (avg_ms > 0.0) ? (1000.0 / avg_ms) : 0.0;
	double const duration_s = (sum.EndedMs >= sum.StartedMs) ? static_cast<double>(sum.EndedMs - sum.StartedMs) / 1000.0 : 0.0;

	std::string json;
	json.reserve(4096);
	char buf[512];
	std::snprintf(buf, sizeof(buf),
		"{\n"
		"  \"scenario\": \"%s\",\n"
		"  \"renderer\": \"%s\",\n"
		"  \"viewport\": [%d, %d],\n"
		"  \"logical_cores\": %d,\n"
		"  \"duration_sec\": %.2f,\n"
		"  \"frames\": %llu,\n",
		Escape_Json(sum.Scenario).c_str(),
		Escape_Json(sum.Renderer).c_str(),
		sum.ViewportW, sum.ViewportH,
		sum.LogicalCores,
		duration_s,
		static_cast<unsigned long long>(sum.Frames));
	json += buf;

	std::snprintf(buf, sizeof(buf),
		"  \"frame_time\": {\n"
		"    \"avg_fps\": %.2f,\n"
		"    \"low_1pct_fps\": %.2f,\n"
		"    \"low_0_1pct_fps\": %.2f,\n"
		"    \"avg_ms\": %.3f,\n"
		"    \"min_ms\": %.3f,\n"
		"    \"p50_ms\": %.3f,\n"
		"    \"p95_ms\": %.3f,\n"
		"    \"p99_ms\": %.3f,\n"
		"    \"p99_9_ms\": %.3f,\n"
		"    \"max_ms\": %.3f,\n"
		"    \"jitter_ms\": %.3f,\n"
		"    \"stutters\": %u\n"
		"  },\n",
		avg_fps, stats.Low1PctFps, stats.Low01PctFps,
		avg_ms, sum.MinMs, stats.P50Ms, stats.P95Ms, stats.P99Ms, stats.P999Ms, sum.MaxMs,
		stats.JitterMs, stats.StutterCount);
	json += buf;

	std::snprintf(buf, sizeof(buf),
		"  \"bottleneck_pct\": {\n"
		"    \"balanced\": %.2f,\n"
		"    \"cpu_main\": %.2f,\n"
		"    \"cpu_render\": %.2f,\n"
		"    \"gpu\": %.2f,\n"
		"    \"net_stall\": %.2f,\n"
		"    \"vsync_cap\": %.2f\n"
		"  },\n",
		100.0 * sum.BottleneckCounts[0] / denom,
		100.0 * sum.BottleneckCounts[1] / denom,
		100.0 * sum.BottleneckCounts[2] / denom,
		100.0 * sum.BottleneckCounts[3] / denom,
		100.0 * sum.BottleneckCounts[4] / denom,
		100.0 * sum.BottleneckCounts[5] / denom);
	json += buf;

	std::snprintf(buf, sizeof(buf),
		"  \"stage_avg_ms\": {\n"
		"    \"gpu\": %.3f,\n"
		"    \"sim_total\": %.3f,\n"
		"    \"sim_ai\": %.3f,\n"
		"    \"terrain_prep\": %.3f,\n"
		"    \"sprite_rec\": %.3f,\n"
		"    \"light_lists\": %.3f,\n"
		"    \"shroud\": %.3f,\n"
		"    \"weather\": %.3f,\n"
		"    \"combat_fx\": %.3f,\n"
		"    \"hud\": %.3f,\n"
		"    \"present\": %.3f,\n"
		"    \"api_wait\": %.3f,\n"
		"    \"rt_busy\": %.3f,\n"
		"    \"monitor_overhead\": %.3f\n"
		"  },\n",
		sum.SumGpuMs / denom,
		sum.SumSimTotalMs / denom,
		sum.SumSimAiMs / denom,
		sum.SumTerrainPrepMs / denom,
		sum.SumSpriteRecMs / denom,
		sum.SumLightListsMs / denom,
		sum.SumShroudMs / denom,
		sum.SumWeatherMs / denom,
		sum.SumCombatFxMs / denom,
		sum.SumHudMs / denom,
		sum.SumPresentMs / denom,
		sum.SumApiWaitMs / denom,
		sum.SumRtBusyMs / denom,
		sum.SumMonitorMs / denom);
	json += buf;

	json += "  \"thread_cpu_pct\": {\n";
	for (int g = 0; g < THREAD_GROUP_COUNT; ++g) {
		std::snprintf(buf, sizeof(buf),
			"    \"%s\": { \"avg\": %.2f, \"peak\": %.2f }%s\n",
			Thread_Group_Label(static_cast<ThreadGroup>(g)),
			sum.SumGroupCpu[g] / denom,
			sum.PeakGroupCpu[g],
			(g + 1 < THREAD_GROUP_COUNT) ? "," : "");
		json += buf;
	}
	json += "  },\n";

	std::snprintf(buf, sizeof(buf),
		"  \"memory_peak_mb\": {\n"
		"    \"vram_used\": %.1f,\n"
		"    \"ram_working_set\": %.1f,\n"
		"    \"ram_private\": %.1f\n"
		"  },\n"
		"  \"network\": {\n"
		"    \"avg_rtt_ms\": %.2f,\n"
		"    \"peak_rtt_ms\": %.2f,\n"
		"    \"max_loss_pct\": %d,\n"
		"    \"stalls\": %u\n"
		"  },\n",
		sum.PeakVramMb, sum.PeakRamWsMb, sum.PeakRamPrivMb,
		sum.NetRttSamples > 0 ? (sum.SumNetRttMs / static_cast<double>(sum.NetRttSamples)) : -1.0,
		sum.PeakNetRttMs,
		sum.MaxNetLossPct,
		sum.NetStallsTotal);
	json += buf;

	json += "  \"worst_spikes\": [\n";
	for (std::size_t i = 0; i < sum.WorstSpikes.size(); ++i) {
		SpikeRecord const & sp = sum.WorstSpikes[i];
		std::snprintf(buf, sizeof(buf),
			"    { \"timestamp_ms\": %llu, \"frame_seq\": %llu, \"sim_frame\": %d, \"interval_ms\": %.3f, \"dominant_stage\": \"%s\", \"gpu_ms\": %.3f, \"proc_cpu_pct\": %.2f, \"vram_mb\": %.1f, \"net_stall_ms\": %.2f }%s\n",
			static_cast<unsigned long long>(sp.TimestampMs),
			static_cast<unsigned long long>(sp.FrameSeq),
			sp.SimFrame,
			sp.IntervalMs,
			Escape_Json(sp.DominantStage).c_str(),
			sp.GpuMs,
			sp.ProcCpuPct,
			sp.VramUsedMb,
			sp.NetStallMs,
			(i + 1 < sum.WorstSpikes.size()) ? "," : "");
		json += buf;
	}
	json += "  ]\n}\n";
	return(json);
}

}	// namespace PerfMonMath
