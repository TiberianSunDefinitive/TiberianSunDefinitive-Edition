/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Classification, DXGI/D3D12 HRESULT formatting, and bounded recovery policy for
// bgfx device-lost events, kept free of bgfx headers for standalone testing.

#pragma once

#include <cstdint>
#include <cstdio>
#include <string>


enum class BgfxFatalDisposition
{
	Ignore,
	RecordDeviceLost,
	AbortImmediately,
};


constexpr BgfxFatalDisposition Classify_Bgfx_Fatal(bool is_debug_check, bool is_device_lost)
{
	if (is_debug_check) {
		return(BgfxFatalDisposition::Ignore);
	}
	if (is_device_lost) {
		return(BgfxFatalDisposition::RecordDeviceLost);
	}
	return(BgfxFatalDisposition::AbortImmediately);
}


inline char const * Describe_Dxgi_Device_Reason(std::uint32_t hresult_bits)
{
	switch (hresult_bits) {
		case 0x00000000u: return("S_OK");
		case 0x887A0001u: return("DXGI_ERROR_INVALID_CALL");
		case 0x887A0004u: return("DXGI_ERROR_UNSUPPORTED");
		case 0x887A0005u: return("DXGI_ERROR_DEVICE_REMOVED");
		case 0x887A0006u: return("DXGI_ERROR_DEVICE_HUNG");
		case 0x887A0007u: return("DXGI_ERROR_DEVICE_RESET");
		case 0x887A000Au: return("DXGI_ERROR_WAS_STILL_DRAWING");
		case 0x887A0020u: return("DXGI_ERROR_DRIVER_INTERNAL_ERROR");
		case 0x887A0022u: return("DXGI_ERROR_NOT_CURRENTLY_AVAILABLE");
		case 0x887A0024u: return("DXGI_ERROR_REMOTE_OUTOFMEMORY");
		case 0x887A0027u: return("DXGI_ERROR_WAIT_TIMEOUT");
		case 0x887A002Bu: return("DXGI_ERROR_ACCESS_DENIED");
		case 0x8007000Eu: return("E_OUTOFMEMORY");
		case 0x887E0001u: return("D3D12_ERROR_ADAPTER_NOT_FOUND");
		case 0x887E0002u: return("D3D12_ERROR_DRIVER_VERSION_MISMATCH");
		case 0x887E0003u: return("D3D12_ERROR_INVALID_REDIST");
		default: return("Unknown HRESULT");
	}
}


inline std::string Format_Bgfx_Device_Lost_Message(char const * bgfx_msg, bool has_reason, std::uint32_t reason_hr)
{
	std::string msg = (bgfx_msg != nullptr && bgfx_msg[0] != '\0') ? bgfx_msg : "Renderer device lost";
	if (!has_reason) {
		return(msg);
	}
	char suffix[160];
	std::snprintf(suffix, sizeof(suffix), " [device removed reason 0x%08X (%s)]",
		static_cast<unsigned int>(reason_hr), Describe_Dxgi_Device_Reason(reason_hr));
	msg += suffix;
	return(msg);
}


struct BgfxDeviceLostPolicy
{
	std::uint64_t RapidWindowMs = 10000;
	unsigned MaxRapidRecoveries = 1;
	unsigned MaxTotalRecoveries = 4;

	unsigned TotalRecoveries = 0;
	unsigned RapidStreak = 0;
	bool HasLastRecovery = false;
	std::uint64_t LastRecoveryMs = 0;

	void Reset(void)
	{
		TotalRecoveries = 0;
		RapidStreak = 0;
		HasLastRecovery = false;
		LastRecoveryMs = 0;
	}

	bool Begin_Recovery_Attempt(std::uint64_t now_ms)
	{
		if (TotalRecoveries >= MaxTotalRecoveries) {
			return(false);
		}
		if (HasLastRecovery && now_ms >= LastRecoveryMs && (now_ms - LastRecoveryMs) < RapidWindowMs) {
			if (RapidStreak >= MaxRapidRecoveries) {
				return(false);
			}
			RapidStreak++;
		} else {
			RapidStreak = 1;
		}
		TotalRecoveries++;
		HasLastRecovery = true;
		LastRecoveryMs = now_ms;
		return(true);
	}
};
