/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Debug-build guard for code that only the game's main thread may run: the simulation tick, the
// command queue and both random number generators. Lockstep play needs one fixed order of draws
// and writes, which a second thread cannot give (docs/_triage/plan-cpu-threading.md section 4).
// Release builds compile every use to nothing unless OPENTS_THREAD_ASSERTS is explicitly enabled.

#ifndef OPENTS_THREAD_ASSERTS
#ifdef _DEBUG
#define OPENTS_THREAD_ASSERTS 1
#else
#define OPENTS_THREAD_ASSERTS 0
#endif
#endif

#if OPENTS_THREAD_ASSERTS

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <cstdio>
#include <windows.h>

namespace MainThread {

inline DWORD & Id(void)
{
	static DWORD id = 0;
	return(id);
}

// Called first thing in WinMain; until then nothing is checked.
inline void Register(void)
{
	Id() = GetCurrentThreadId();
}

inline void Check(char const * what)
{
	DWORD const main_id = Id();
	if (main_id != 0 && GetCurrentThreadId() != main_id) {
		char message[256];
		std::snprintf(message, sizeof(message), "MAIN THREAD ONLY: %s ran on thread %lu, main is %lu\n", what, GetCurrentThreadId(), main_id);
		OutputDebugStringA(message);
		__debugbreak();
	}
}

// bgfx's API thread is the one that called bgfx::init (Backend_Init registers it). Today that is the main
// thread; the render thread must never run API-thread calls.
inline DWORD & Api_Id(void)
{
	static DWORD id = 0;
	return(id);
}

inline void Register_Api(void)
{
	Api_Id() = GetCurrentThreadId();
}

inline void Check_Api(char const * what)
{
	DWORD const api_id = Api_Id();
	if (api_id != 0 && GetCurrentThreadId() != api_id) {
		char message[256];
		std::snprintf(message, sizeof(message), "BGFX API THREAD ONLY: %s ran on thread %lu, API thread is %lu\n", what, GetCurrentThreadId(), api_id);
		OutputDebugStringA(message);
		__debugbreak();
	}
}

}	// namespace MainThread

#define MAIN_THREAD_REGISTER()	MainThread::Register()
#define MAIN_THREAD_ASSERT(what)	MainThread::Check(what)
#define API_THREAD_REGISTER()	MainThread::Register_Api()
#define API_THREAD_ASSERT(what)	MainThread::Check_Api(what)

#else

#define MAIN_THREAD_REGISTER()	((void)0)
#define MAIN_THREAD_ASSERT(what)	((void)0)
#define API_THREAD_REGISTER()	((void)0)
#define API_THREAD_ASSERT(what)	((void)0)

#endif
