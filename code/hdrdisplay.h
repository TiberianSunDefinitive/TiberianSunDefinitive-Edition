/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// What the display that holds the game window reports about HDR (bgfxbackend.cpp, HDR10 output).
struct HdrDisplayInfo
{
	bool Valid = false;				// The window's output was found.
	bool HdrOn = false;				// Windows runs that display in HDR (ST 2084 / BT.2020 colour space).
	int ColorSpace = -1;			// DXGI_COLOR_SPACE_TYPE of the output.
	int BitsPerColor = 0;
	float PeakNits = 0.0f;			// MaxLuminance.
	float FullFrameNits = 0.0f;		// MaxFullFrameLuminance.
	float SdrWhiteNits = 0.0f;		// Windows' SDR content brightness; 0 when not reported.
	char Name[32] = {};				// GDI device name, e.g. \\.\DISPLAY1.
};

// Reads the display under the window. Cheap enough for once a second: it returns false at once
// (leaving info untouched) when force is false and neither the monitor nor the adapter set changed.
bool HdrDisplay_Query(void * hwnd, HdrDisplayInfo & info, bool force);
void HdrDisplay_Shutdown(void);
char const * HdrDisplay_Color_Space_Name(int color_space);
