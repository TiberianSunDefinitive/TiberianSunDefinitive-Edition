/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dxgi1_6.h>

#include "hdrdisplay.h"

#include <cstdio>
#include <cstring>

#pragma comment(lib, "dxgi.lib")

static IDXGIFactory1 * _Factory = nullptr;
static HMONITOR _LastMonitor = nullptr;


char const * HdrDisplay_Color_Space_Name(int color_space)
{
	switch (color_space) {
		case DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709: return("RGB_FULL_G22_NONE_P709 (SDR sRGB)");
		case DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709: return("RGB_FULL_G10_NONE_P709 (scRGB)");
		case DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020: return("RGB_FULL_G2084_NONE_P2020 (HDR10)");
		default: return("other");
	}
}


// Windows' "SDR content brightness" for the display named by a GDI device name, in nits.
static float Sdr_White_Nits(wchar_t const * gdi_name)
{
	UINT32 path_count = 0;
	UINT32 mode_count = 0;
	if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &path_count, &mode_count) != ERROR_SUCCESS || path_count == 0) {
		return(0.0f);
	}
	DISPLAYCONFIG_PATH_INFO * paths = new DISPLAYCONFIG_PATH_INFO[path_count];
	DISPLAYCONFIG_MODE_INFO * modes = new DISPLAYCONFIG_MODE_INFO[mode_count > 0 ? mode_count : 1];
	float nits = 0.0f;
	if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &path_count, paths, &mode_count, modes, nullptr) == ERROR_SUCCESS) {
		for (UINT32 i = 0; i < path_count && nits <= 0.0f; i++) {
			DISPLAYCONFIG_SOURCE_DEVICE_NAME source = {};
			source.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
			source.header.size = sizeof(source);
			source.header.adapterId = paths[i].sourceInfo.adapterId;
			source.header.id = paths[i].sourceInfo.id;
			if (DisplayConfigGetDeviceInfo(&source.header) != ERROR_SUCCESS || wcscmp(source.viewGdiDeviceName, gdi_name) != 0) {
				continue;
			}
			DISPLAYCONFIG_SDR_WHITE_LEVEL white = {};
			white.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SDR_WHITE_LEVEL;
			white.header.size = sizeof(white);
			white.header.adapterId = paths[i].targetInfo.adapterId;
			white.header.id = paths[i].targetInfo.id;
			if (DisplayConfigGetDeviceInfo(&white.header) == ERROR_SUCCESS && white.SDRWhiteLevel > 0) {
				nits = float(white.SDRWhiteLevel) * 80.0f / 1000.0f;	// The level is in thousandths of 80 nits.
			}
		}
	}
	delete [] paths;
	delete [] modes;
	return(nits);
}


bool HdrDisplay_Query(void * hwnd, HdrDisplayInfo & info, bool force)
{
	HMONITOR const monitor = MonitorFromWindow(static_cast<HWND>(hwnd), MONITOR_DEFAULTTONEAREST);
	bool const stale = _Factory == nullptr || !_Factory->IsCurrent();
	if (!force && !stale && monitor == _LastMonitor) {
		return(false);
	}
	_LastMonitor = monitor;
	if (stale) {
		if (_Factory != nullptr) {
			_Factory->Release();
			_Factory = nullptr;
		}
		if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void **>(&_Factory)))) {
			_Factory = nullptr;
		}
	}

	HdrDisplayInfo found;
	if (_Factory != nullptr) {
		IDXGIAdapter1 * adapter = nullptr;
		for (UINT a = 0; !found.Valid && _Factory->EnumAdapters1(a, &adapter) != DXGI_ERROR_NOT_FOUND; a++) {
			IDXGIOutput * output = nullptr;
			for (UINT o = 0; !found.Valid && adapter->EnumOutputs(o, &output) != DXGI_ERROR_NOT_FOUND; o++) {
				IDXGIOutput6 * output6 = nullptr;
				DXGI_OUTPUT_DESC1 desc = {};
				if (SUCCEEDED(output->QueryInterface(__uuidof(IDXGIOutput6), reinterpret_cast<void **>(&output6)))) {
					if (SUCCEEDED(output6->GetDesc1(&desc)) && desc.Monitor == monitor) {
						found.Valid = true;
						found.ColorSpace = int(desc.ColorSpace);
						found.HdrOn = desc.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
						found.BitsPerColor = int(desc.BitsPerColor);
						found.PeakNits = desc.MaxLuminance;
						found.FullFrameNits = desc.MaxFullFrameLuminance;
						found.SdrWhiteNits = Sdr_White_Nits(desc.DeviceName);
						WideCharToMultiByte(CP_UTF8, 0, desc.DeviceName, -1, found.Name, int(sizeof(found.Name)), nullptr, nullptr);
					}
					output6->Release();
				}
				output->Release();
			}
			adapter->Release();
		}
	}
	info = found;
	return(true);
}


void HdrDisplay_Shutdown(void)
{
	if (_Factory != nullptr) {
		_Factory->Release();
		_Factory = nullptr;
	}
	_LastMonitor = nullptr;
}
