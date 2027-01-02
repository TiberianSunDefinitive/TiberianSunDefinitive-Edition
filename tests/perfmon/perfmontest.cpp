/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "perfmonmath.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

int _Failures = 0;

void Check(bool cond, char const * msg)
{
	if (!cond) {
		std::printf("FAIL: %s\n", msg);
		++_Failures;
	}
}

void Check_Near(double actual, double expected, double tol, char const * msg)
{
	if (std::fabs(actual - expected) > tol) {
		std::printf("FAIL: %s (got %.4f, expected %.4f)\n", msg, actual, expected);
		++_Failures;
	}
}

int Count_Csv_Columns(std::string const & line)
{
	if (line.empty()) {
		return(0);
	}
	int cols = 1;
	for (char c : line) {
		if (c == ',') {
			++cols;
		}
	}
	return(cols);
}

void Test_Ring_Buffer(void)
{
	PerfMonMath::RingBuffer<int, 4> rb;
	Check(rb.Empty(), "ring initially empty");
	rb.Push(10);
	rb.Push(20);
	rb.Push(30);
	Check(rb.Size() == 3, "ring size 3");
	Check(rb.Newest() == 30, "ring newest 30");
	Check(rb.At_Chronological(0) == 10 && rb.At_Chronological(2) == 30, "ring chronological pre-wrap");
	rb.Push(40);
	rb.Push(50);
	Check(rb.Size() == 4, "ring capped at 4");
	Check(rb.Newest() == 50, "ring newest 50");
	Check(rb.At_Chronological(0) == 20 && rb.At_Chronological(3) == 50, "ring chronological post-wrap");
	rb.Clear();
	Check(rb.Empty() && rb.Size() == 0, "ring cleared");
}

void Test_Frame_Stats(void)
{
	std::vector<float> steady(120, 16.6667f);
	PerfMonMath::FrameStats s = PerfMonMath::Compute_Frame_Stats(steady, 50);
	Check(s.SampleCount == 120, "steady count");
	Check_Near(s.AvgFps, 60.0, 0.2, "steady avg fps");
	Check_Near(s.Low1PctFps, 60.0, 0.2, "steady 1% low");
	Check_Near(s.Low01PctFps, 60.0, 0.2, "steady 0.1% low");
	Check_Near(s.JitterMs, 0.0, 0.01, "steady jitter");
	Check(s.StutterCount == 0, "steady stutter count");

	std::vector<float> mixed(197, 6.944f);	// ~144 FPS
	mixed.push_back(40.0f);
	mixed.push_back(55.0f);
	mixed.push_back(80.0f);
	PerfMonMath::FrameStats m = PerfMonMath::Compute_Frame_Stats(mixed, 50);
	Check(m.SampleCount == 200, "mixed count");
	Check_Near(m.P50Ms, 6.944, 0.05, "mixed p50");
	Check(m.MaxMs == 80.0f, "mixed max");
	Check(m.Low1PctFps < m.AvgFps, "mixed 1% low < avg");
	Check(m.Low01PctFps <= m.Low1PctFps + 0.01f, "mixed 0.1% low <= 1% low");
	Check_Near(m.Low01PctFps, 12.5, 0.2, "mixed 0.1% low matches worst 80ms frame");
	Check(m.StutterCount == 3, "mixed stutter count detects 40/55/80ms spikes");

	std::vector<float> with_load_spike(199, 16.7f);
	with_load_spike.push_back(20966.0f);
	float const ceil_ms = PerfMonMath::Compute_Graph_Ceiling(with_load_spike);
	Check(ceil_ms > 16.0f && ceil_ms <= 50.0f, "graph ceiling ignores rare multi-second load spike");
}

void Test_Bottleneck_Classifier(void)
{
	using B = PerfMonMath::Bottleneck;
	Check(PerfMonMath::Classify_Bottleneck(25.0f, 5.0f, 4.0f, 6.0f, 18.0f, false, false, 0.0f) == B::NetStall, "net stall priority");
	Check(PerfMonMath::Classify_Bottleneck(16.7f, 4.0f, 3.0f, 5.0f, 0.0f, false, true, 16.667f) == B::FrameCap, "vsync cap");
	Check(PerfMonMath::Classify_Bottleneck(20.0f, 5.0f, 4.0f, 16.0f, 0.0f, false, false, 0.0f) == B::Gpu, "gpu bound");
	Check(PerfMonMath::Classify_Bottleneck(20.0f, 15.0f, 4.0f, 6.0f, 0.0f, false, false, 0.0f) == B::CpuMain, "cpu main bound");
	Check(PerfMonMath::Classify_Bottleneck(20.0f, 5.0f, 15.0f, 6.0f, 0.0f, false, false, 0.0f) == B::CpuRender, "cpu render bound");
	Check(PerfMonMath::Classify_Bottleneck(16.0f, 10.0f, 9.5f, 10.2f, 0.0f, false, false, 0.0f) == B::Balanced, "balanced");
}

void Test_Thread_Cpu_Math(void)
{
	using G = PerfMonMath::ThreadGroup;
	Check(PerfMonMath::Classify_Thread_Name("anything", true, false) == G::GameMain, "main flag");
	Check(PerfMonMath::Classify_Thread_Name("OpenTS Render", false, false) == G::Render, "render name");
	Check(PerfMonMath::Classify_Thread_Name("OpenTS render thread", false, false) == G::Render, "render thread name");
	Check(PerfMonMath::Classify_Thread_Name("RenderJobs #2", false, false) == G::RenderJobs, "render jobs name");
	Check(PerfMonMath::Classify_Thread_Name("OpenTS render job", false, false) == G::RenderJobs, "opents render job name");
	Check(PerfMonMath::Classify_Thread_Name("Pipelines ahead", false, false) == G::PsoAhead, "pso ahead name");
	Check(PerfMonMath::Classify_Thread_Name("OpenTS Audio", false, false) == G::Audio, "audio name");
	Check(PerfMonMath::Classify_Thread_Name("OpenTS Clip", false, false) == G::Capture, "clip name");
	Check(PerfMonMath::Classify_Thread_Name("ReadAhead Worker", false, false) == G::ReadAhead, "readahead name");
	Check(PerfMonMath::Classify_Thread_Name("nvwgf2umx worker", false, false) == G::DriverOther, "driver fallback");

	Check_Near(PerfMonMath::Compute_Thread_Cpu_Pct(2500000ULL, 5000000ULL, 8, false), 50.0, 0.01, "1-core 50%");
	Check_Near(PerfMonMath::Compute_Thread_Cpu_Pct(10000000ULL, 2500000ULL, 8, true), 50.0, 0.01, "8-core system 50%");

	std::array<float, PerfMonMath::THREAD_GROUP_COUNT> groups = {};
	groups[static_cast<int>(G::GameMain)] = 85.0f;
	groups[static_cast<int>(G::Render)] = 45.0f;
	Check_Near(PerfMonMath::Compute_Driver_Other_Pct(150.0f, groups), 20.0, 0.01, "driver other remainder");
	Check_Near(PerfMonMath::Compute_Driver_Other_Pct(100.0f, groups), 0.0, 0.01, "driver other clamped >= 0");
}

void Test_Network_Aggregation(void)
{
	std::vector<PerfMonMath::NetPeerInput> peers = {
		{ true, 40.0f, 44.0f, 65.0f, 1, 2 },
		{ true, 70.0f, 80.0f, 120.0f, 3, 4 },
	};
	PerfMonMath::NetAggSnapshot agg = PerfMonMath::Aggregate_Net_Snapshot(peers, 60.0f, 8.0f, 6, 15);
	Check(agg.HasPeers, "net has peers");
	Check_Near(agg.AvgRttMs, 62.0, 0.05, "net avg rtt");
	Check_Near(agg.WorstRttMs, 80.0, 0.05, "net worst rtt");
	Check_Near(agg.PeakRttMs, 120.0, 0.05, "net peak rtt");
	Check_Near(agg.JitterMs, 11.0, 0.05, "net ewma jitter");
	Check(agg.MaxLossPct == 3, "net max loss");
	Check(agg.TotalResends == 6, "net total resends");
	Check(agg.InputDelayMs == 400, "net input delay 6fr @ 15fps");
}

void Test_Option_Sanitization(void)
{
	Check(PerfMonMath::Clamp_Mode(-5) == 0 && PerfMonMath::Clamp_Mode(99) == 3, "mode clamp");
	Check(PerfMonMath::Clamp_Corner(-1) == 0 && PerfMonMath::Clamp_Corner(7) == 3, "corner clamp");
	Check(PerfMonMath::Clamp_Opacity(10) == 50 && PerfMonMath::Clamp_Opacity(150) == 100, "opacity clamp");
	Check(PerfMonMath::Clamp_Scale(80) == 75 && PerfMonMath::Clamp_Scale(140) == 150, "scale clamp");
	Check(PerfMonMath::Step_Scale(150, 1) == 75 && PerfMonMath::Step_Scale(75, -1) == 150, "scale wrap");
	Check(PerfMonMath::Clamp_Spike_Threshold(0) == 0 && PerfMonMath::Clamp_Spike_Threshold(30) == 33, "spike clamp");
	Check(PerfMonMath::Step_Spike_Threshold(100, 1) == 0 && PerfMonMath::Step_Spike_Threshold(0, -1) == 100, "spike wrap");
}

void Test_Panel_Rect(void)
{
	struct Case { int w, h; PerfMonMath::Corner c; };
	Case const cases[] = {
		{ 800, 600, PerfMonMath::Corner::TopRight },
		{ 1920, 1080, PerfMonMath::Corner::TopLeft },
		{ 3840, 2160, PerfMonMath::Corner::BottomLeft },
		{ 3440, 1440, PerfMonMath::Corner::BottomRight },
	};
	for (Case const & cs : cases) {
		PerfMonMath::PanelRect const r = PerfMonMath::Compute_Panel_Rect(cs.w, cs.h, 430, 320, cs.c, 16, 0, 64);
		Check(r.X >= 0 && r.Y >= 0 && r.X + r.W <= cs.w && r.Y + r.H <= cs.h, "panel clamped inside viewport");
		if (cs.c == PerfMonMath::Corner::TopLeft) {
			Check(r.Y >= 64, "top-left respects rec badge reservation");
		}
	}
	PerfMonMath::PanelRect const huge = PerfMonMath::Compute_Panel_Rect(400, 200, 900, 500, PerfMonMath::Corner::BottomRight, 10, 0, 0);
	Check(huge.X == 0 && huge.Y == 0 && huge.W == 400 && huge.H == 200, "oversized panel clamped to viewport");
}

void Test_Csv_And_Json(void)
{
	std::string const hdr = PerfMonMath::Csv_Header();
	PerfMonMath::PresentSample sample;
	sample.TimestampMs = 123456;
	sample.FrameSeq = 42;
	sample.SimFrame = 10;
	sample.IntervalMs = 16.5f;
	sample.GpuMs = 9.2f;
	sample.VramUsedMb = 4096.0f;
	sample.BottleneckState = PerfMonMath::Bottleneck::Gpu;
	std::string const row = PerfMonMath::Format_Csv_Row(sample);
	Check(Count_Csv_Columns(hdr) == Count_Csv_Columns(row), "csv header and row column counts match");

	PerfMonMath::SessionSummary sum;
	sum.Reset("test\"map\\1", "Direct3D 12", 1920, 1080, 16, 1000, 25);
	for (int i = 0; i < 40; ++i) {
		PerfMonMath::PresentSample s = sample;
		s.TimestampMs = 1000 + static_cast<uint64_t>(i * 16);
		s.FrameSeq = static_cast<uint64_t>(i + 1);
		s.IntervalMs = (i == 10) ? 75.0f : ((i == 25) ? 45.0f : 16.6f);
		sum.Add(s);
	}
	std::string const json = PerfMonMath::Format_Summary_Json(sum);
	Check(!json.empty() && json.front() == '{' && json.find("}\n") != std::string::npos, "json envelope valid");
	Check(json.find("test\\\"map\\\\1") != std::string::npos, "json escapes quotes and backslashes");
	Check(json.find("\"worst_spikes\"") != std::string::npos, "json contains worst_spikes");
	Check(!sum.WorstSpikes.empty() && sum.WorstSpikes[0].IntervalMs == 75.0f, "worst spike ranked first");
}

}	// namespace

int main(void)
{
	Test_Ring_Buffer();
	Test_Frame_Stats();
	Test_Bottleneck_Classifier();
	Test_Thread_Cpu_Math();
	Test_Network_Aggregation();
	Test_Option_Sanitization();
	Test_Panel_Rect();
	Test_Csv_And_Json();
	if (_Failures == 0) {
		std::printf("perfmon: ALL PASSED\n");
		return(0);
	}
	std::printf("perfmon: %d FAILURE(S)\n", _Failures);
	return(1);
}
