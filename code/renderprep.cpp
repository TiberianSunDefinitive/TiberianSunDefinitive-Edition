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
#include "ccini.h"
#include "dbgprint.h"
#include "renderjobs.h"

#include <algorithm>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>


namespace RenderPrep {

namespace {

bool _Read = false;
bool _JobsWanted = true;
int _ThreadCap = -1;
bool _WalksShared = true;
bool _TerrainJobs = true;
bool _LightJobs = true;
bool _ScanJobs = true;
bool _CacheCoresWanted = true;
std::vector<ULONG> _CacheCores;		// CPU set ids; empty = no preference. Filled before the other threads start.


// The CPU sets that share a third level cache at least twice as large as another group's, on one kind of core only.
std::vector<ULONG> Find_Cache_Cores(void)
{
	typedef BOOL (WINAPI * GetCpuSetsFn)(PSYSTEM_CPU_SET_INFORMATION, ULONG, PULONG, HANDLE, ULONG);
	HMODULE const kernel = GetModuleHandleA("kernel32.dll");
	GetCpuSetsFn const get_sets = kernel != NULL ? (GetCpuSetsFn)GetProcAddress(kernel, "GetSystemCpuSetInformation") : NULL;
	DWORD size = 0;
	GetLogicalProcessorInformationEx(RelationCache, NULL, &size);
	if (get_sets == NULL || size == 0) {
		return(std::vector<ULONG>());
	}
	std::vector<BYTE> caches(size);
	if (!GetLogicalProcessorInformationEx(RelationCache, (PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX)caches.data(), &size)) {
		return(std::vector<ULONG>());
	}

	DWORD largest = 0;
	DWORD smallest = MAXDWORD;
	GROUP_AFFINITY where = {};
	for (DWORD at = 0; at < size; ) {
		SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX const & entry = *(SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX const *)&caches[at];
		if (entry.Cache.Level == 3) {
			smallest = std::min(smallest, entry.Cache.CacheSize);
			if (entry.Cache.CacheSize > largest) {
				largest = entry.Cache.CacheSize;
				where = entry.Cache.GroupMask;
			}
		}
		at += entry.Size;
	}
	if (largest == 0 || largest / 2 < smallest) {
		return(std::vector<ULONG>());
	}

	ULONG length = 0;
	get_sets(NULL, 0, &length, GetCurrentProcess(), 0);
	std::vector<BYTE> sets(length);
	if (length == 0 || !get_sets((PSYSTEM_CPU_SET_INFORMATION)sets.data(), length, &length, GetCurrentProcess(), 0)) {
		return(std::vector<ULONG>());
	}
	std::vector<ULONG> found;
	int kind = -1;
	for (ULONG at = 0; at < length; ) {
		SYSTEM_CPU_SET_INFORMATION const & entry = *(SYSTEM_CPU_SET_INFORMATION const *)&sets[at];
		if (entry.Type == CpuSetInformation) {
			if (kind >= 0 && kind != entry.CpuSet.EfficiencyClass) {
				return(std::vector<ULONG>());
			}
			kind = entry.CpuSet.EfficiencyClass;
			if (entry.CpuSet.Group == where.Group && ((where.Mask >> entry.CpuSet.LogicalProcessorIndex) & 1) != 0) {
				found.push_back(entry.CpuSet.Id);
			}
		}
		at += entry.Size;
	}
	// Too few for the game, the renderer and the workers together: the scheduler does better alone.
	return(found.size() >= 12 ? found : std::vector<ULONG>());
}


void Worker_Start_Up(int index)
{
	// Naming is optional (Windows 10 and later); the stack guarantee lets the exception report run
	// after a stack overflow on this thread.
	typedef HRESULT (WINAPI * SetThreadDescriptionFn)(HANDLE, PCWSTR);
	HMODULE const kernel = GetModuleHandleA("kernel32.dll");
	SetThreadDescriptionFn const set_name = kernel != NULL ? (SetThreadDescriptionFn)GetProcAddress(kernel, "SetThreadDescription") : NULL;
	if (set_name != NULL) {
		wchar_t name[48];
		wsprintfW(name, L"OpenTS render job %d", index);
		set_name(GetCurrentThread(), name);
	}
	ULONG guarantee = 64 * 1024;
	SetThreadStackGuarantee(&guarantee);
	Prefer_Cache_Cores();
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
		_CacheCoresWanted = ConfigINI.Get_Bool("Debug", "CacheCores", true);
		if (_CacheCoresWanted) {
			_CacheCores = Find_Cache_Cores();
		}
		Prefer_Cache_Cores();
	}

	if (RenderJobs::Worker_Count() == 0) {
		RenderJobs::Config config;
		config.Workers = _JobsWanted ? RenderJobs::Pool_Size(RenderJobs::Hardware_Threads()) : 0;
		if (_ThreadCap >= 0) {
			config.Workers = std::min(config.Workers, _ThreadCap);
		}
		config.On_Start = Worker_Start_Up;
		RenderJobs::Start(config);
	}
	DebugString("RenderJobs: %d worker thread(s), walk share %d, terrain jobs %d, light jobs %d, scan jobs %d, cache cores %d\n",
		RenderJobs::Worker_Count(), _WalksShared ? 1 : 0, _TerrainJobs ? 1 : 0, _LightJobs ? 1 : 0, _ScanJobs ? 1 : 0, (int)_CacheCores.size());
}


void Prefer_Cache_Cores(void)
{
	typedef BOOL (WINAPI * SetThreadCpuSetsFn)(HANDLE, ULONG const *, ULONG);
	if (_CacheCores.empty()) {
		return;
	}
	HMODULE const kernel = GetModuleHandleA("kernel32.dll");
	SetThreadCpuSetsFn const set_sets = kernel != NULL ? (SetThreadCpuSetsFn)GetProcAddress(kernel, "SetThreadSelectedCpuSets") : NULL;
	if (set_sets != NULL) {
		set_sets(GetCurrentThread(), _CacheCores.data(), (ULONG)_CacheCores.size());
	}
}


void Shutdown(void)
{
	RenderJobs::Stop();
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

}	// namespace RenderPrep
