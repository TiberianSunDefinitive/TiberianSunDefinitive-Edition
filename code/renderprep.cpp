/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "renderprep.h"

#include "_rules.h"
#include "bgpolicy.h"
#include "ccini.h"
#include "cputopo.h"
#include "dbgprint.h"
#include "renderjobs.h"

#include <algorithm>
#include <cwchar>


namespace RenderPrep {

namespace {

bool _Read = false;
bool _JobsWanted = true;
int _ThreadCap = -1;
bool _WalksShared = true;
bool _TerrainJobs = true;
bool _LightJobs = true;
bool _ScanJobs = true;
bool _WaterFieldJobs = true;
bool _FlipBeforePost = true;
bool _D3D12BatchKicks = true;
bool _D3D12TiledStreaming = true;
bool _D3D12AsyncCopy = true;
bool _CacheCoresWanted = true;
bool _HybridCoresWanted = true;
int _BgQuotaPlay = -1;
int _BgQuotaLoad = -1;


void Worker_Start_Up(int index)
{
	wchar_t name[48];
	std::swprintf(name, 48, L"OpenTS render job %d", index);
	CpuTopo::Set_Thread_Name(name);
	CpuTopo::Set_Thread_Stack_Guarantee(64u * 1024u);
	Prefer_Primary_Cores();
}

}	// namespace


void Configure(void)
{
	if (!_Read) {
		_Read = true;
		_JobsWanted = ConfigINI.Get_Bool("Debug", "RenderJobs", true);
		_ThreadCap = ConfigINI.Get_Int("Debug", "RenderJobThreads", -1);
		_WalksShared = ConfigINI.Get_Bool("Debug", "RenderWalkShare", true);
		_TerrainJobs = ConfigINI.Get_Bool("Debug", "TerrainJobs", true);
		_LightJobs = ConfigINI.Get_Bool("Debug", "LightJobs", true);
		_ScanJobs = ConfigINI.Get_Bool("Debug", "ScanJobs", true);
		_WaterFieldJobs = ConfigINI.Get_Bool("Debug", "WaterFieldJobs", true);
		_FlipBeforePost = ConfigINI.Get_Bool("Debug", "FlipBeforePost", true);
		_D3D12BatchKicks = ConfigINI.Get_Bool("Debug", "D3D12BatchKicks", true);
		_D3D12TiledStreaming = ConfigINI.Get_Bool("Debug", "D3D12TiledStreaming", true);
		_D3D12AsyncCopy = ConfigINI.Get_Bool("Debug", "D3D12AsyncCopy", true);
		_CacheCoresWanted = ConfigINI.Get_Bool("Debug", "CacheCores", true);
		_HybridCoresWanted = ConfigINI.Get_Bool("Debug", "HybridCores", true);
		_BgQuotaPlay = ConfigINI.Get_Int("Debug", "BgQuotaPlay", -1);
		_BgQuotaLoad = ConfigINI.Get_Int("Debug", "BgQuotaLoad", -1);

		CpuTopo::PlanOptions options;
		options.UseCacheCores = _CacheCoresWanted;
		options.UseHybridCores = _HybridCoresWanted;
		CpuTopo::Set_Options(options);
		BgQuota::Configure_From_Topology(_BgQuotaPlay, _BgQuotaLoad);
		Prefer_Primary_Cores();
	}

	CpuTopo::Plan const topo = CpuTopo::Current();

	if (!AsyncDecode::Running()) {
		AsyncDecode::Start(topo.AsyncDecodeWorkers);
	}

	if (RenderJobs::Worker_Count() == 0) {
		RenderJobs::Config config;
		config.Workers = _JobsWanted ? topo.RenderJobsWorkers : 0;
		if (_ThreadCap >= 0) {
			config.Workers = std::min(config.Workers, _ThreadCap);
		}
		config.On_Start = Worker_Start_Up;
		RenderJobs::Start(config);
	}

	BgQuota::Limits const active = BgQuota::Active_Limits();
	DebugString(
		"RenderJobs: %d worker(s), topo P=%dp/%dt B=%dp/%dt total=%dp/%dt pinP=%d pinB=%d eco=%d, "
		"walk share %d, terrain %d, light %d, scan %d, water %d, flipBeforePost %d, d3d12BatchKicks %d, "
		"d3d12Tiled %d, d3d12AsyncCopy %d, bgQuota(fast=%d heavy=%d) asyncDecode=%d\n",
		RenderJobs::Worker_Count(),
		topo.PrimaryPhysicalCores, topo.PrimaryLogicalThreads,
		topo.BackgroundPhysicalCores, topo.BackgroundLogicalThreads,
		topo.TotalPhysicalCores, topo.TotalLogicalThreads,
		topo.PinPrimaryToCluster ? 1 : 0, topo.PinBackgroundToCluster ? 1 : 0, topo.AllowPlayEcoQos ? 1 : 0,
		_WalksShared ? 1 : 0, _TerrainJobs ? 1 : 0, _LightJobs ? 1 : 0, _ScanJobs ? 1 : 0,
		_WaterFieldJobs ? 1 : 0, _FlipBeforePost ? 1 : 0, _D3D12BatchKicks ? 1 : 0,
		_D3D12TiledStreaming ? 1 : 0, _D3D12AsyncCopy ? 1 : 0,
		active.FastBg, active.HeavyCpu, AsyncDecode::Worker_Count());
}


void Prefer_Primary_Cores(void)
{
	CpuTopo::Apply_Primary_Cpu_Sets();
}


void Prefer_Cache_Cores(void)
{
	Prefer_Primary_Cores();
}


void Shutdown(void)
{
	RenderJobs::Stop();
	AsyncDecode::Stop();
}


bool Walks_Shared(void)
{
	return(_WalksShared);
}


bool Terrain_Jobs(void)
{
	return(_TerrainJobs);
}


bool Light_Jobs(void)
{
	return(_LightJobs);
}


bool Scan_Jobs(void)
{
	return(_ScanJobs);
}


bool Water_Field_Jobs(void)
{
	return(_WaterFieldJobs);
}


bool Flip_Before_Post(void)
{
	return(_FlipBeforePost);
}


bool D3D12_Batch_Kicks(void)
{
	return(_D3D12BatchKicks);
}


bool D3D12_Tiled_Streaming(void)
{
	return(_D3D12TiledStreaming);
}


bool D3D12_Async_Copy(void)
{
	return(_D3D12AsyncCopy);
}

}	// namespace RenderPrep
