/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "gpucompare.h"

#include "dbgprint.h"

#include <bgfx/bgfx.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {

static bool _Initialized = false;
static int _Interval = 0;

static bgfx::TextureHandle _ReadbackTex = BGFX_INVALID_HANDLE;
static int _ReadbackW = 0;
static int _ReadbackH = 0;

static bool _HasCpuRef = false;
static bool _ReadbackPending = false;
static uint32_t _ReadyFrame = 0;

static int _SimFrame = 0;
static int _MapX = 0;
static int _RefW = 0;
static int _RefH = 0;
static int _TacX = 0;
static int _TacY = 0;
static int _TacW = 0;
static int _TacH = 0;

static std::vector<uint16_t> _CpuRefPixels;
static std::vector<uint8_t> _GpuReadbackPixels;

static void Destroy_Readback_Texture(void)
{
	if (bgfx::isValid(_ReadbackTex)) {
		bgfx::destroy(_ReadbackTex);
		_ReadbackTex = BGFX_INVALID_HANDLE;
	}
	_ReadbackW = 0;
	_ReadbackH = 0;
}

static bool Ensure_Readback_Texture(int width, int height)
{
	if (width <= 0 || height <= 0) {
		return false;
	}
	if (bgfx::isValid(_ReadbackTex) && _ReadbackW == width && _ReadbackH == height) {
		return true;
	}
	Destroy_Readback_Texture();
	uint64_t const flags = BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK;
	_ReadbackTex = bgfx::createTexture2D(
		uint16_t(width),
		uint16_t(height),
		false,
		1,
		bgfx::TextureFormat::BGRA8,
		flags);
	if (!bgfx::isValid(_ReadbackTex)) {
		return false;
	}
	_ReadbackW = width;
	_ReadbackH = height;
	_GpuReadbackPixels.resize(size_t(width) * size_t(height) * 4u);
	return true;
}

} // namespace

bool GpuCompare_Init(void)
{
	if (_Initialized) {
		return true;
	}
	_Initialized = true;
	return true;
}

void GpuCompare_Shutdown(void)
{
	if (!_Initialized) {
		return;
	}
	Destroy_Readback_Texture();
	_CpuRefPixels.clear();
	_GpuReadbackPixels.clear();
	_HasCpuRef = false;
	_ReadbackPending = false;
	_Initialized = false;
}

void GpuCompare_Set_Interval(int interval)
{
	_Interval = interval > 0 ? interval : 0;
}

int GpuCompare_Get_Interval(void)
{
	return _Interval;
}

bool GpuCompare_Should_Capture(int frame)
{
	if (!_Initialized || _Interval <= 0 || _ReadbackPending) {
		return false;
	}
	return (frame % _Interval) == 0;
}

uint16_t * GpuCompare_Begin_Cpu_Reference(
	int frame,
	int map_x,
	int src_w,
	int src_h,
	int src_pitch_bytes,
	void const * src_pixels,
	int tac_x,
	int tac_y,
	int tac_w,
	int tac_h,
	int * out_ref_pitch)
{
	if (!_Initialized || _Interval <= 0 || _ReadbackPending || src_pixels == nullptr || src_w <= 0 || src_h <= 0) {
		return nullptr;
	}

	_CpuRefPixels.resize(size_t(src_w) * size_t(src_h));
	uint8_t const * src_bytes = static_cast<uint8_t const *>(src_pixels);
	for (int y = 0; y < src_h; ++y) {
		std::memcpy(
			_CpuRefPixels.data() + size_t(y) * size_t(src_w),
			src_bytes + size_t(y) * size_t(src_pitch_bytes),
			size_t(src_w) * sizeof(uint16_t));
	}

	_SimFrame = frame;
	_MapX = map_x;
	_RefW = src_w;
	_RefH = src_h;
	_TacX = tac_x;
	_TacY = tac_y;
	_TacW = tac_w;
	_TacH = tac_h;
	_HasCpuRef = true;

	if (out_ref_pitch != nullptr) {
		*out_ref_pitch = src_w * int(sizeof(uint16_t));
	}
	return _CpuRefPixels.data();
}

void GpuCompare_On_Post_Scene(uint16_t blit_view_id, uint16_t scene_tex_idx, int frame_w, int frame_h)
{
	if (!_Initialized || !_HasCpuRef || _ReadbackPending || scene_tex_idx == bgfx::kInvalidHandle) {
		return;
	}
	if ((bgfx::getCaps()->supported & BGFX_CAPS_TEXTURE_BLIT) == 0 ||
		(bgfx::getCaps()->supported & BGFX_CAPS_TEXTURE_READ_BACK) == 0) {
		_HasCpuRef = false;
		return;
	}
	if (!Ensure_Readback_Texture(frame_w, frame_h)) {
		_HasCpuRef = false;
		return;
	}

	bgfx::TextureHandle const scene_tex{ scene_tex_idx };
	bgfx::blit(blit_view_id, _ReadbackTex, 0, 0, scene_tex, 0, 0, uint16_t(frame_w), uint16_t(frame_h));
	_ReadyFrame = bgfx::readTexture(_ReadbackTex, _GpuReadbackPixels.data());
	_ReadbackPending = true;
	_HasCpuRef = false;
}

void GpuCompare_On_Frame_End(uint32_t completed_bgfx_frame)
{
	if (!_Initialized || !_ReadbackPending) {
		return;
	}
	if (int32_t(completed_bgfx_frame - _ReadyFrame) < 0) {
		return;
	}

	_ReadbackPending = false;
	if (_ReadbackW <= 0 || _ReadbackH <= 0 || _RefW <= 0 || _RefH <= 0) {
		return;
	}

	int const x0 = std::clamp(_TacX, 0, _RefW);
	int const y0 = std::clamp(_TacY, 0, _RefH);
	int const x1 = std::clamp(_TacX + _TacW, 0, _RefW);
	int const y1 = std::clamp(_TacY + _TacH, 0, _RefH);
	if (x0 >= x1 || y0 >= y1) {
		return;
	}

	bool const flip_y = bgfx::getCaps()->originBottomLeft;
	int max_dr = 0;
	int max_dg = 0;
	int max_db = 0;
	double sum_err = 0.0;
	uint64_t gt2 = 0;
	uint64_t gt8 = 0;
	uint64_t total = 0;

	for (int y = y0; y < y1; ++y) {
		int const gx_base = _MapX;
		int const gy = flip_y ? (_ReadbackH - 1 - y) : y;
		if (gy < 0 || gy >= _ReadbackH) {
			continue;
		}
		uint16_t const * cpu_row = _CpuRefPixels.data() + size_t(y) * size_t(_RefW);
		uint8_t const * gpu_row = _GpuReadbackPixels.data() + size_t(gy) * size_t(_ReadbackW) * 4u;

		for (int x = x0; x < x1; ++x) {
			int const gx = gx_base + x;
			if (gx < 0 || gx >= _ReadbackW) {
				continue;
			}
			uint16_t const c565 = cpu_row[x];
			int const r5 = (c565 >> 11) & 0x1F;
			int const g6 = (c565 >> 5) & 0x3F;
			int const b5 = c565 & 0x1F;
			int const cr = (r5 << 3) | (r5 >> 2);
			int const cg = (g6 << 2) | (g6 >> 4);
			int const cb = (b5 << 3) | (b5 >> 2);

			uint8_t const * gp = gpu_row + size_t(gx) * 4u;
			int const gb = gp[0];
			int const gg = gp[1];
			int const gr = gp[2];

			int const dr = std::abs(gr - cr);
			int const dg = std::abs(gg - cg);
			int const db = std::abs(gb - cb);
			int const dm = std::max(dr, std::max(dg, db));

			max_dr = std::max(max_dr, dr);
			max_dg = std::max(max_dg, dg);
			max_db = std::max(max_db, db);
			sum_err += double(dr + dg + db) / 3.0;
			if (dm > 2) {
				++gt2;
			}
			if (dm > 8) {
				++gt8;
			}
			++total;
		}
	}

	if (total > 0) {
		double const mean_err = sum_err / double(total);
		double const gt2_pct = 100.0 * double(gt2) / double(total);
		DebugString(
			"GPUCOMPARE frame=%d rect=%dx%d max_dr=%d max_dg=%d max_db=%d mean_err=%.3f gt2=%llu (%.3f%%) gt8=%llu\n",
			_SimFrame,
			x1 - x0,
			y1 - y0,
			max_dr,
			max_dg,
			max_db,
			mean_err,
			static_cast<unsigned long long>(gt2),
			gt2_pct,
			static_cast<unsigned long long>(gt8));
	}
}
