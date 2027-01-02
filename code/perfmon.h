/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "frameprof.h"
#include "memstats.h"
#include "netlatency.h"
#include "perfmonmath.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace PerfMon {

struct PresentInput
{
	int ViewportW = 0;
	int ViewportH = 0;
	int FrameW = 0;
	int FrameH = 0;
	char const * RendererName = "";
	bool VSync = false;
	bool HdrActive = false;
	bool RenderThreadOn = false;
	int TargetRenderFps = 0;
	float Zoom = 1.0f;

	double ApiWaitMs = 0.0;
	double RtBusyMs = 0.0;
	double RtCycleMs = 0.0;
	double GpuMs = 0.0;
	double GvWorldMs = 0.0;
	double GvObjectsMs = 0.0;
	double GvLightMs = 0.0;
	double GvMaterialMs = 0.0;
	double GvWavesMs = 0.0;
	double GvShowMs = 0.0;
	double GvHazeMs = 0.0;
	double GvPostMs = 0.0;
	double GvHdrMs = 0.0;
	double GvOverlaysMs = 0.0;
	double GvOtherMs = 0.0;
	double WaitRenderMs = 0.0;
	double WaitSubmitMs = 0.0;
	double PsoMs = 0.0;
	int PsosMade = 0;
	int PsosNew = 0;
	uint32_t DrawCalls = 0;
	uint32_t ComputeCalls = 0;
	uint32_t BlitCalls = 0;
	uint32_t Triangles = 0;
	float TransientVbKb = 0.0f;
	float TransientIbKb = 0.0f;
	uint32_t MaxGpuLatency = 0;
	int64_t GpuMemoryUsedBytes = -1;
	int64_t GpuMemoryMaxBytes = -1;
};

struct SimTickInput
{
	int SimFrame = 0;
	double TargetTickMs = 0.0;
	std::array<double, FrameProf::S_Count> const * StageCur = nullptr;
	int EntitiesTotal = 0;
	int InfantryCount = 0;
	int UnitCount = 0;
	int BuildingCount = 0;
	int AircraftCount = 0;
	int BulletCount = 0;
	int AnimCount = 0;
	int ParticleCount = 0;
	char const * ScenarioName = nullptr;
};

struct ThreadSnapshotRow
{
	uint32_t Tid = 0;
	std::string Name;
	PerfMonMath::ThreadGroup Group = PerfMonMath::ThreadGroup::DriverOther;
	float CpuPct = 0.0f;
	float PeakCpuPct = 0.0f;
};

struct DisplaySnapshot
{
	bool Active = false;
	bool Logging = false;
	uint64_t LogElapsedMs = 0;
	std::string LogFilename;
	std::string RendererName;
	int ViewportW = 0;
	int ViewportH = 0;
	bool VSync = false;
	bool HdrActive = false;
	bool RenderThreadOn = false;
	int TargetRenderFps = 0;
	unsigned LogicalCores = 1;
	int RenderJobsTotal = 0;
	int RenderJobsActive = 0;
	float RenderJobsPerFrame = 0.0f;
	float RenderJobsBusyMs = 0.0f;
	float SimTps = 0.0f;
	float TargetSimTps = 0.0f;
	float MonitorOverheadMs = 0.0f;
	uint32_t LifetimeStutters = 0;
	bool NetActive = false;
	NetLatencySnapshot Net;
	uint32_t NetStallsTotal = 0;
	uint64_t NetStallTotalMs = 0;
	int NetLastStallMs = 0;
	uint32_t NetPacketDrops = 0;

	int InfantryCount = 0;
	int UnitCount = 0;
	int BuildingCount = 0;
	int AircraftCount = 0;
	int BulletCount = 0;
	int AnimCount = 0;
	int ParticleCount = 0;
	int EntitiesTotal = 0;

	float ProcCpuSysPct = 0.0f;
	float ProcCpuCoresPct = 0.0f;
	float SysCpuPct = 0.0f;
	std::array<float, PerfMonMath::THREAD_GROUP_COUNT> GroupCpuPct = {};
	std::vector<ThreadSnapshotRow> TopThreads;

	std::array<int64_t, MemStats::KINDS> MemCardBytes = {};
	std::array<int64_t, MemStats::KINDS> MemRamBytes = {};

	PerfMonMath::PresentSample Latest;
	PerfMonMath::FrameStats Stats;
	PerfMonMath::RingBuffer<PerfMonMath::PresentSample, PerfMonMath::DISPLAY_HISTORY> History;
	PerfMonMath::RingBuffer<float, PerfMonMath::NET_HISTORY> NetRttHistory;
	PerfMonMath::RingBuffer<float, PerfMonMath::NET_HISTORY> NetDelayHistory;
};

void Register_Main_Thread(void);
void Register_Render_Thread(void);
void Register_Thread(uint32_t tid, char const * name, PerfMonMath::ThreadGroup group);
void Name_Current_Thread(wchar_t const * name);

bool Is_Active(void);
bool Is_Logging(void);
bool Wants_Gpu_Profiler(void);
bool Wants_Live_Stage_Prof(void);

void Cycle_Mode(void);
bool Toggle_Logging(void);
void Apply_Options(void);
bool Open_Logs_Folder(void);
std::string Logs_Folder_Path(void);

void On_Match_Start(char const * scenario_name);
void On_Match_End(void);
void On_Sim_Tick(SimTickInput const & input);
void On_Present_Frame(PresentInput const & input);
void Set_Overlay_Overhead_Ms(float ms);

void Get_Display_Snapshot(DisplaySnapshot & out);
void Shutdown(void);

}	// namespace PerfMon

void PerfMon_Show_Toast(char const * msg);
