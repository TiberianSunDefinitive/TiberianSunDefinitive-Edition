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
	DebugString("RenderJobs: %d worker thread(s), walk share %d, terrain jobs %d, light jobs %d, scan jobs %d\n",
		RenderJobs::Worker_Count(), _WalksShared ? 1 : 0, _TerrainJobs ? 1 : 0, _LightJobs ? 1 : 0, _ScanJobs ? 1 : 0);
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
