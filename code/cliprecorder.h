/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Presentation-only gameplay video clip recorder (Shift+F9 live start/stop) and
// optional rolling instant-replay clip buffer (Shift+F10, OFF by default).
// Drives asynchronous NV12 read-back from bgfxbackend.cpp and internal stereo mixer
// tapping from AudioEngine onto dedicated worker threads.
// Never modifies simulation, random numbers, checksums, saves, or network state.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

void ClipCapture_On_Startup(void);
void ClipCapture_Shutdown(int timeout_ms = 3000);

void ClipCapture_Toggle_Record(void);
void ClipCapture_Save_Buffer(void);
void ClipCapture_Apply_Options(void);

bool ClipCapture_Is_Recording(void);
bool ClipCapture_Is_Buffer_Active(void);
bool ClipCapture_Is_Paused(void);
bool ClipCapture_Is_Capture_Active(void);

// Called from bgfxbackend.cpp (API thread) during Backend_Submit_Present.
bool ClipCapture_Poll_Frame_Due(std::int64_t & out_pts_hns);
void ClipCapture_Submit_Video_Frame(std::uint8_t const * nv12_data, std::size_t nv12_bytes, std::int64_t pts_hns);
void ClipCapture_Note_Gpu_Slot_Dropped(void);
void ClipCapture_On_Device_Lost(void);

// Called from winstub.cpp and conquer.cpp on focus/minimize changes and periodic service.
void ClipCapture_On_Focus_Change(bool focused);
void ClipCapture_On_Minimized(bool minimized);
void ClipCapture_Service(void);

// Shared Clips folder helpers (Controls -> CAPTURE -> OPEN FOLDER).
std::string ClipCapture_Folder_Path(void);
bool ClipCapture_Open_Folder(void);

// Explicit benchmark/hidden-run test hook only: clip encoding never runs in background or
// benchmark mode unless explicitly enabled here by menuprobe.cpp.
void ClipCapture_Set_Benchmark_Hook_Allowed(bool allowed);
bool ClipCapture_Wait_Idle(int timeout_ms);
bool ClipCapture_Wait_Save_Idle(int timeout_ms);
void ClipCapture_Note_Bench_Frame(int sim_frame, bool recording);
void ClipCapture_Log_Bench_Frame_Times(void);
