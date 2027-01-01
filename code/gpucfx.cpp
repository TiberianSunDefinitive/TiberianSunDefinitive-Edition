/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// GPU world view combat effects: shape lists and submission (gpucfx.h,
// docs/gpu_combat_effects.md). Render-only: nothing here reads game state or reads back.

#include "gpucfx.h"
#include "gputerrain.h"
#include "unitind.h"
#include "zoomdetail.h"
#include "cfxdepth.h"
#include "gpurectclamp.h"
#include "sceneview.h"
#include "frameprof.h"
#include "trackmath.h"
#include "transientbuf.h"
#include "devoptions.h"

#include <bgfx/bgfx.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
#include "dxbc/vs_cfx.sc.bin.h"
#include "dxil/vs_cfx.sc.bin.h"
#include "spirv/vs_cfx.sc.bin.h"
#include "dxbc/fs_cfx.sc.bin.h"
#include "dxil/fs_cfx.sc.bin.h"
#include "spirv/fs_cfx.sc.bin.h"
#endif

namespace {

struct CfxVertex {
	float X, Y;
	float L0, L1, P0, P1;		// a_texcoord0: local xy, p0, p1
	float Kind, Seed, Age, Time;	// a_texcoord1
	float Z, P2, P3, P4;		// a_texcoord2: depth offset, p2..p4
	float R, G, B, A;			// a_color0
};

bgfx::VertexLayout _Layout;
bgfx::ProgramHandle _Program = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _DepthSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _GroundSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _GasSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _AirSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _AirParams = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _ViewParams = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _DepthParams = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _ModeParams = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _GroundParams = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _DepthDummy = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _GroundDummy = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _GasFrames = BGFX_INVALID_HANDLE;
bool _Ready = false;
bool _Tried = false;

std::vector<CfxVertex> _Verts[GPU_CFX_LISTS];
std::vector<uint8_t> _Blends[GPU_CFX_LISTS];
int _Quads = 0;
bool _ZoomPrints = false;
bool _WantsAir = false;						// A shape of this frame is covered by the fliers (GPU_CFX_FLIER).
bgfx::TextureHandle _AirDepth = BGFX_INVALID_HANDLE;	// Not ours: the sprite layer's (GpuCfx_Set_Air_Depth).
int _AirDepthW = 0;
int _AirDepthH = 0;
int _BenchBudget = GPU_CFX_MAX_QUADS;		// [Benchmark] CfxBudget (viewdiag.h); the full budget in play.
int _Dropped = 0;

#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
bgfx::ShaderHandle Load_Shader(uint8_t const * dxbc, uint32_t dxbc_size, uint8_t const * dxil, uint32_t dxil_size, uint8_t const * spv, uint32_t spv_size)
{
	uint8_t const * data = nullptr;
	uint32_t size = 0;
	switch (bgfx::getRendererType()) {
		case bgfx::RendererType::Direct3D11: data = dxbc; size = dxbc_size; break;
		case bgfx::RendererType::Direct3D12: data = dxil; size = dxil_size; break;
		case bgfx::RendererType::Vulkan: data = spv; size = spv_size; break;
		default: return BGFX_INVALID_HANDLE;
	}
	if (data == nullptr || size == 0) {
		return BGFX_INVALID_HANDLE;
	}
	return bgfx::createShader(bgfx::makeRef(data, size));
}
#endif

bool Accept(GpuCfxShape const & s)
{
	if (!_Ready || s.List < 0 || s.List >= GPU_CFX_LISTS || s.A <= 0.002f) {
		return false;
	}
	if (_Quads >= GPU_CFX_MAX_QUADS) {
		++_Dropped;
		return false;
	}
	return true;
}

// The Developer page's scale for a shape kind: weapon and impact shapes, water wakes/splashes, and Tiberium motes.
float Dev_Kind_Scale(int kind)
{
	switch (kind) {
		case GPU_CFX_BEAM:
		case GPU_CFX_RAIL:
		case GPU_CFX_SONIC:
		case GPU_CFX_MUZZLE:
		case GPU_CFX_TRACER:
		case GPU_CFX_GLOW:
		case GPU_CFX_PLASMA:
		case GPU_CFX_SPRAY:
		case GPU_CFX_CHEM_SPRAY:
		case GPU_CFX_RING:
		case GPU_CFX_SHARD:
		case GPU_CFX_BLAST:
		case GPU_CFX_SHOCK_FRONT:
		case GPU_CFX_EMP_PULSE:
		case GPU_CFX_NUKE:
		case GPU_CFX_LIQTIB:
			return Dev_Look(DEVLOOK_COMBAT);
		case GPU_CFX_MOTE:
		case GPU_CFX_GLINT:
			return Dev_Look(DEVLOOK_TIBERIUM);
		case GPU_CFX_SPLASH:
		case GPU_CFX_CUSHION:
		case GPU_CFX_HOVER_TRAIL:
		case GPU_CFX_BOW_WAVE:
			return Dev_Look(DEVLOOK_WATER);
		case GPU_CFX_FLAME:
			return Dev_Look(DEVLOOK_FLAMES);
		case GPU_CFX_GAS_RAG:
			return Dev_Look(DEVLOOK_WEATHER);
		case GPU_CFX_LAMP_DUST:
			return Dev_Look(DEVLOOK_LIGHTS);
		case GPU_CFX_BIRD:
			return Dev_Look(DEVLOOK_WEATHER);
		case GPU_CFX_CROWD:
			return 1.0f;
		default:
			return 1.0f;
	}
}

float Dev_Shape_Scale(GpuCfxShape const & s)
{
	if (s.Kind == GPU_CFX_CUSHION || s.Kind == GPU_CFX_HOVER_TRAIL) {
		int const water_bits = static_cast<int>(std::floor(s.P[2]));
		return (water_bits != 0) ? Dev_Kind_Scale(s.Kind) : 1.0f;
	}
	return Dev_Kind_Scale(s.Kind);
}

bool Of_A_Flier(int kind, float p2, float p4)
{
	return kind == GPU_CFX_JET ? p2 > 0.0f : ((kind == GPU_CFX_GLOW || kind == GPU_CFX_HEAT || kind == GPU_CFX_CONTRAIL) && p4 == GPU_CFX_FLIER);
}

void Push(GpuCfxShape const & s, float const (&x)[4], float const (&y)[4], float const (&lx)[4], float const (&ly)[4], float const (&z)[4])
{
	std::vector<CfxVertex> & out = _Verts[s.List];
	float const scale = Dev_Shape_Scale(s);
	float const a = scale == 1.0f ? s.A : std::min(s.A * scale, std::max(s.A, 1.0f));
	for (int k = 0; k < 4; ++k) {
		out.push_back(CfxVertex{ x[k], y[k], lx[k], ly[k], s.P[0], s.P[1],
			float(s.Kind), s.Seed, s.Age, s.Time,
			z[k], s.P[2], s.P[3], s.P[4],
			s.R, s.G, s.B, a });
	}
	_WantsAir = _WantsAir || Of_A_Flier(s.Kind, s.P[2], s.P[4]);
	_Blends[s.List].push_back(uint8_t(s.Blend == GPU_CFX_ALPHA ? GPU_CFX_ALPHA : (s.Blend == GPU_CFX_LIFT ? GPU_CFX_LIFT : GPU_CFX_SCREEN)));
	++_Quads;
}

} // namespace


bool GpuCfx_Init(void)
{
	if (_Ready || _Tried) {
		return _Ready;
	}
	_Tried = true;
#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
	_Layout.begin()
		.add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord0, 4, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord1, 4, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord2, 4, bgfx::AttribType::Float)
		.add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Float)
		.end();
	bgfx::ShaderHandle vs = Load_Shader(vs_cfx_dxbc, sizeof(vs_cfx_dxbc), vs_cfx_dxil, sizeof(vs_cfx_dxil), vs_cfx_spv, sizeof(vs_cfx_spv));
	bgfx::ShaderHandle fs = Load_Shader(fs_cfx_dxbc, sizeof(fs_cfx_dxbc), fs_cfx_dxil, sizeof(fs_cfx_dxil), fs_cfx_spv, sizeof(fs_cfx_spv));
	if (!bgfx::isValid(vs) || !bgfx::isValid(fs)) {
		if (bgfx::isValid(vs)) bgfx::destroy(vs);
		if (bgfx::isValid(fs)) bgfx::destroy(fs);
		return false;
	}
	_Program = bgfx::createProgram(vs, fs, true);
	if (!bgfx::isValid(_Program)) {
		return false;
	}
	_DepthSampler = bgfx::createUniform("s_cfxDepth", bgfx::UniformType::Sampler);
	_GroundSampler = bgfx::createUniform("s_cfxGround", bgfx::UniformType::Sampler);
	_GasSampler = bgfx::createUniform("s_cfxGas", bgfx::UniformType::Sampler);
	_AirSampler = bgfx::createUniform("s_cfxAir", bgfx::UniformType::Sampler);
	_AirParams = bgfx::createUniform("u_cfxAir", bgfx::UniformType::Vec4);
	_ViewParams = bgfx::createUniform("u_cfxView", bgfx::UniformType::Vec4);
	_DepthParams = bgfx::createUniform("u_cfxDepth", bgfx::UniformType::Vec4);
	_ModeParams = bgfx::createUniform("u_cfxMode", bgfx::UniformType::Vec4);
	_GroundParams = bgfx::createUniform("u_cfxGround", bgfx::UniformType::Vec4);
	float const one = 1.0f;
	_DepthDummy = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::R32F,
		BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, bgfx::copy(&one, sizeof(one)));
	uint32_t const grey = 0xFF606060u;
	_GroundDummy = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::BGRA8,
		BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, bgfx::copy(&grey, sizeof(grey)));
	_Ready = true;
	return true;
#else
	return false;
#endif
}


void GpuCfx_Shutdown(void)
{
	auto kill = [](auto & h) { if (bgfx::isValid(h)) { bgfx::destroy(h); } h = BGFX_INVALID_HANDLE; };
	kill(_Program);
	kill(_DepthSampler);
	kill(_GroundSampler);
	kill(_GasSampler);
	kill(_AirSampler);
	kill(_AirParams);
	kill(_ViewParams);
	kill(_DepthParams);
	kill(_ModeParams);
	kill(_GroundParams);
	kill(_DepthDummy);
	kill(_GroundDummy);
	kill(_GasFrames);
	for (int l = 0; l < GPU_CFX_LISTS; ++l) {
		_Verts[l].clear();
		_Blends[l].clear();
	}
	_Quads = 0;
	_ZoomPrints = false;
	_WantsAir = false;
	_AirDepth = BGFX_INVALID_HANDLE;
	_Ready = false;
	_Tried = false;
}


void GpuCfx_Set_Gas_Frames(std::vector<uint8_t> const (&sizes)[GPU_CFX_GAS_SIZES])
{
	if (bgfx::isValid(_GasFrames)) {
		bgfx::destroy(_GasFrames);
		_GasFrames = BGFX_INVALID_HANDLE;
	}
	for (int m = 0; m < GPU_CFX_GAS_SIZES; ++m) {
		if (!_Ready || sizes[m].size() != size_t(GPU_CFX_GAS_WIDTH >> m) * size_t(GPU_CFX_GAS_HEIGHT >> m) * 4u) {
			return;
		}
	}
	_GasFrames = bgfx::createTexture2D(uint16_t(GPU_CFX_GAS_WIDTH), uint16_t(GPU_CFX_GAS_HEIGHT), true, 1, bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	if (!bgfx::isValid(_GasFrames)) {
		return;
	}
	for (int m = 0; m < GPU_CFX_GAS_SIZES; ++m) {
		bgfx::updateTexture2D(_GasFrames, 0, uint8_t(m), 0, 0, uint16_t(GPU_CFX_GAS_WIDTH >> m), uint16_t(GPU_CFX_GAS_HEIGHT >> m), bgfx::copy(sizes[m].data(), uint32_t(sizes[m].size())));
	}
}


bool GpuCfx_Has_Gas_Frames(void)
{
	return bgfx::isValid(_GasFrames);
}


bool GpuCfx_Lift_Wanted(void)
{
	return true;
}


bool GpuCfx_Recording(void)
{
	if (!GpuPost_Fx_Recording()) {
		return false;
	}
	// Created on the first GPU world view frame (bgfx is up by then); released by GpuPost_Shutdown.
	return _Ready || GpuCfx_Init();
}


void GpuCfx_Begin_Frame(void)
{
	for (int l = 0; l < GPU_CFX_LISTS; ++l) {
		_Verts[l].clear();
		_Blends[l].clear();
	}
	_Quads = 0;
	_ZoomPrints = false;
	_WantsAir = false;
}


bool GpuCfx_Wants_Air(void)
{
	return _WantsAir;
}


void GpuCfx_Set_Air_Depth(uint16_t tex_idx, int w, int h)
{
	_AirDepth = { tex_idx };
	_AirDepthW = w;
	_AirDepthH = h;
}


uint16_t GpuCfx_Get_Air_Depth(void)
{
	return _AirDepth.idx;
}


void GpuCfx_Oriented(GpuCfxShape const & s, float ox, float oy, float ux, float uy, float along0, float along1, float across, float z0, float z1)
{
	if (!Accept(s) || along1 <= along0 || across <= 0.0f) {
		return;
	}
	float const len = std::sqrt(ux * ux + uy * uy);
	if (len < 1.0e-4f) {
		ux = 1.0f;
		uy = 0.0f;
	} else {
		ux /= len;
		uy /= len;
	}
	// Across = right of the direction on screen (y down): (-uy, ux).
	float const nx = -uy;
	float const ny = ux;
	float const x[4] = {
		ox + ux * along0 - nx * across, ox + ux * along0 + nx * across,
		ox + ux * along1 + nx * across, ox + ux * along1 - nx * across };
	float const y[4] = {
		oy + uy * along0 - ny * across, oy + uy * along0 + ny * across,
		oy + uy * along1 + ny * across, oy + uy * along1 - ny * across };
	float const lx[4] = { -across, across, across, -across };
	float const ly[4] = { along0, along0, along1, along1 };
	bool const nod = z0 <= GPU_CFX_NO_DEPTH * 0.5f;
	float const zz0 = nod ? GPU_CFX_NO_DEPTH : z0;
	float const zz1 = nod ? GPU_CFX_NO_DEPTH : (z1 <= GPU_CFX_NO_DEPTH * 0.5f ? z0 : z1);
	float z[4] = { zz0, zz0, zz1, zz1 };
	if (s.Upright && !nod) {
		for (int k = 0; k < 4; ++k) {
			z[k] += CfxDepth::Upright_Offset(ny * across * (k == 0 || k == 3 ? -1.0f : 1.0f));
		}
	}
	Push(s, x, y, lx, ly, z);
}


void GpuCfx_Line(GpuCfxShape s, float x0, float y0, float x1, float y1, float across, float pad, float z0, float z1)
{
	float const dx = x1 - x0;
	float const dy = y1 - y0;
	float const len = std::sqrt(dx * dx + dy * dy);
	s.P[0] = len;
	float ux = 1.0f;
	float uy = 0.0f;
	if (len > 1.0e-3f) {
		ux = dx / len;
		uy = dy / len;
	}
	// Depth extrapolated to the padded ends.
	float zs = z0;
	float ze = z1;
	if (z0 > GPU_CFX_NO_DEPTH * 0.5f && z1 > GPU_CFX_NO_DEPTH * 0.5f && len > 1.0e-3f) {
		float const dz = (z1 - z0) / len;
		zs = z0 - dz * pad;
		ze = z1 + dz * pad;
	}
	GpuCfx_Oriented(s, x0, y0, ux, uy, -pad, len + pad, across, zs, ze);
}


void GpuCfx_Box(GpuCfxShape const & s, float cx, float cy, float rx, float ry, float z)
{
	if (!Accept(s) || rx <= 0.0f || ry <= 0.0f) {
		return;
	}
	float const x[4] = { cx - rx, cx + rx, cx + rx, cx - rx };
	float const y[4] = { cy - ry, cy - ry, cy + ry, cy + ry };
	float const lx[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
	float const ly[4] = { -1.0f, -1.0f, 1.0f, 1.0f };
	float zz[4] = { z, z, z, z };
	if (s.Upright && z > GPU_CFX_NO_DEPTH * 0.5f) {
		for (int k = 0; k < 4; ++k) {
			zz[k] += CfxDepth::Upright_Offset(y[k] - cy);
		}
	}
	Push(s, x, y, lx, ly, zz);
}


void GpuCfx_Box_Depths(GpuCfxShape const & s, float cx, float cy, float rx, float ry, float z_top, float z_bottom)
{
	if (!Accept(s) || rx <= 0.0f || ry <= 0.0f) {
		return;
	}
	float const x[4] = { cx - rx, cx + rx, cx + rx, cx - rx };
	float const y[4] = { cy - ry, cy - ry, cy + ry, cy + ry };
	float const lx[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
	float const ly[4] = { -1.0f, -1.0f, 1.0f, 1.0f };
	float const zz[4] = { z_top, z_top, z_bottom, z_bottom };
	Push(s, x, y, lx, ly, zz);
}


void GpuCfx_Upright(GpuCfxShape const & s, float cx, float base_y, float half_w, float height, float z)
{
	if (!Accept(s) || half_w <= 0.0f || height <= 0.0f) {
		return;
	}
	float const x[4] = { cx - half_w, cx + half_w, cx + half_w, cx - half_w };
	float const y[4] = { base_y - height, base_y - height, base_y, base_y };
	float const lx[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
	float const ly[4] = { 1.0f, 1.0f, 0.0f, 0.0f };
	// The whole curtain sorts at its base row: its depth offset grows by the rows above the base.
	bool const nod = z <= GPU_CFX_NO_DEPTH * 0.5f;
	float const zt = nod ? GPU_CFX_NO_DEPTH : z - height;
	float const zz[4] = { zt, zt, z, z };
	Push(s, x, y, lx, ly, zz);
}


void GpuCfx_Quad(GpuCfxShape const & s, float const (&x)[4], float const (&y)[4], float const (&lx)[4], float const (&ly)[4], float const (&z)[4])
{
	if (!Accept(s)) {
		return;
	}
	Push(s, x, y, lx, ly, z);
}


void GpuCfx_Boot_Print(float cx, float cy, float depth, float heading, bool left, bool snow,
	float const (&shade)[3], float alpha, float sun_x, float sun_y)
{
	float const fx = std::cos(heading), fy = -std::sin(heading);
	float const side = left ? 1.0f : -1.0f;
	float const lx = side * fy, ly = -side * fx;
	// The sole lies about twelve leptons from the walking centre line in the CIV1 and E1 clips.
	constexpr float STANCE = 12.0f;
	float const across[4] = { -12.0f, 12.0f, 12.0f, -12.0f };
	float const along[4] = { -20.0f, -20.0f, 20.0f, 20.0f };
	float x[4], y[4];
	float const z[4] = { depth, depth, depth, depth };
	for (int i = 0; i < 4; ++i) {
		float const dx = fx * along[i] + lx * (STANCE + across[i]);
		float const dy = fy * along[i] + ly * (STANCE + across[i]);
		TrackMath::Project_World(dx, dy, 0.0, -cx, -cy, x[i], y[i]);
	}

	GpuCfxShape s;
	s.List = GPU_CFX_GROUND;
	s.Blend = GPU_CFX_ALPHA;
	s.Kind = GPU_CFX_BOOT;
	s.R = shade[0];
	s.G = shade[1];
	s.B = shade[2];
	s.A = alpha;
	// Rotate the ground light into the mirrored sole's axes before the view flattens the ground.
	float const k = 0.70710678f * std::clamp(Dev_Look(DEVLOOK_RELIEF), 0.0f, 1.5f);
	s.P[0] = k * ((lx - ly) * sun_x + (lx + ly) * sun_y);
	s.P[1] = k * ((fx - fy) * sun_x + (fx + fy) * sun_y);
	s.P[2] = snow ? 1.0f : 0.0f;
	GpuCfx_Quad(s, x, y, across, along, z);
}


void GpuCfx_Corners(int list, int blend, int kind, GpuCfxCorner const (&corners)[4])
{
	GpuCfxShape s;
	s.List = list;
	if (!Accept(s)) {
		return;
	}
	for (GpuCfxCorner const & c : corners) {
		_Verts[list].push_back(CfxVertex{ c.X, c.Y, c.T0[0], c.T0[1], c.T0[2], c.T0[3],
			float(kind), c.T1[0], c.T1[1], c.T1[2],
			c.Z, c.T2[0], c.T2[1], c.T2[2],
			c.Rgba[0], c.Rgba[1], c.Rgba[2], c.Rgba[3] });
	}
	_WantsAir = _WantsAir || Of_A_Flier(kind, corners[0].T2[0], corners[0].T2[2]);
	_Blends[list].push_back(uint8_t(blend));
	++_Quads;
}


int GpuCfx_Count(int list)
{
	return (list >= 0 && list < GPU_CFX_LISTS) ? int(_Blends[list].size()) : 0;
}


int GpuCfx_Remaining_Quads(void)
{
	return _Ready ? std::max(0, _BenchBudget - _Quads) : 0;
}


bool GpuCfx_Can_Record(int needed)
{
	return _Ready && (_Quads + std::max(needed, 1) <= _BenchBudget);
}


void GpuCfx_Bench_Budget(int quads)
{
	_BenchBudget = (quads < 0) ? GPU_CFX_MAX_QUADS : std::min(quads, GPU_CFX_MAX_QUADS);
}


int GpuCfx_Take_Dropped(void)
{
	int const d = _Dropped;
	_Dropped = 0;
	return d;
}


bool GpuCfx_Terrain_Copy_Bounds(float & x0, float & y0, float & x1, float & y1)
{
	bool found = false;
	for (int list = GPU_CFX_GROUND; list <= GPU_CFX_WORLD; ++list) {
		std::vector<CfxVertex> const & verts = _Verts[list];
		size_t const quads = verts.size() / 4u;
		for (size_t q = 0; q < quads; ++q) {
			CfxVertex const & v0 = verts[q * 4u];
			int const kind = static_cast<int>(v0.Kind + 0.5f);
			bool const is_snow_track = (kind == GPU_CFX_TRACK) && ((static_cast<int>(v0.Age) & 8) != 0);
			if (kind != GPU_CFX_BURROW && kind != GPU_CFX_CRUST_SHARD && kind != GPU_CFX_BURROW_RIDGE && !is_snow_track) {
				continue;
			}
			for (size_t k = 0; k < 4u; ++k) {
				CfxVertex const & v = verts[q * 4u + k];
				if (!found) {
					x0 = x1 = v.X;
					y0 = y1 = v.Y;
					found = true;
				} else {
					x0 = std::min(x0, v.X);
					y0 = std::min(y0, v.Y);
					x1 = std::max(x1, v.X);
					y1 = std::max(y1, v.Y);
				}
			}
			if (kind == GPU_CFX_CRUST_SHARD) {
				// Launch pixel on the ground texture (p0, p1) must also lie inside the blitted rect.
				x0 = std::min(x0, v0.P0);
				y0 = std::min(y0, v0.P1);
				x1 = std::max(x1, v0.P0);
				y1 = std::max(y1, v0.P1);
			}
		}
	}
	return found;
}


extern bool Backend_Zoom_Detail_Due(void);


bool GpuCfx_Has_Zoomed_Prints(void)
{
	return _ZoomPrints;
}


static void Submit_Cfx(int list, uint16_t view_id, float dx, float dy, GpuPostRect const * pieces, int piece_count, uint16_t depth_tex_idx, int w, int h, float brightness, uint16_t ground_tex_idx, int ground_w, int ground_h, int ground_ss, float zx, float zy, bool zoom, int scene_wx = 0, int scene_wy = 0)
{
	FrameProf::Scope prof(FrameProf::S_Cfx_Sub);
	if (!_Ready || list < 0 || list >= GPU_CFX_LISTS) {
		return;
	}
	std::vector<CfxVertex> const & verts = _Verts[list];
	std::vector<uint8_t> const & blends = _Blends[list];
	int const quads = int(blends.size());
	if (quads <= 0 || verts.size() < size_t(quads) * 4u) {
		if (list == GPU_CFX_GROUND && !zoom) {
			_ZoomPrints = false;
		}
		return;
	}
	bool const light = (list == GPU_CFX_LIGHT);
	if (light && (pieces == nullptr || piece_count <= 0)) {
		return;
	}
	bool const shader_test = depth_tex_idx != bgfx::kInvalidHandle && w > 0 && h > 0;
	// A boot is only a few texels wide on a 1x tactical surface. When the world target is already
	// supersampled (world_ss > 1), rasterize directly into it in GPU_CFX_GROUND; otherwise defer
	// to VIEW_ZOOM under the native-res 3D models.
	if (list == GPU_CFX_GROUND && !zoom) {
		bool const want_zoom = GpuTerrain_Get_World_Supersample() <= 1
			&& UnitInd_Is_Zoomed() && Backend_Zoom_Detail_Due() && GpuTerrain_World_Depth_Sampleable();
		_ZoomPrints = false;
		if (want_zoom) {
			for (int i = 0; i < quads; ++i) {
				if (verts[size_t(i) * 4u].Kind == GPU_CFX_BOOT) {
					_ZoomPrints = true;
					break;
				}
			}
		}
	}
	auto deferred = [&](int i) { return list == GPU_CFX_GROUND && _ZoomPrints && verts[size_t(i) * 4].Kind == GPU_CFX_BOOT; };
	bool const have_ground = !light && ground_tex_idx != bgfx::kInvalidHandle && ground_w > 0 && ground_h > 0;
	float const view[4] = { dx, dy, 0.0f, bgfx::getCaps()->homogeneousDepth ? 1.0f : 0.0f };
	float const depth[4] = { dx, dy, w > 0 ? 1.0f / (w * zx) : 0.0f, h > 0 ? 1.0f / (h * zy) : 0.0f };
	float const mode[4] = { shader_test && light ? 1.0f : 0.0f, 1.0f, 1.0f / float(std::max(ground_ss, 1)), shader_test && !light ? 1.0f : 0.0f };
	float const ground[4] = {
		have_ground ? (zoom ? float(w) : 1.0f) / float(ground_w) : 0.0f,
		have_ground ? (zoom ? float(h) : 1.0f) / float(ground_h) : 0.0f,
		have_ground ? 1.0f : 0.0f,
		bgfx::getCaps()->originBottomLeft ? 1.0f : 0.0f
	};
	// The fliers' depth lies on the world target, which is this list's own target or stands at (dx, dy) in it.
	// In zoom boot mode s_cfxGround carries the scene alpha mask and u_cfxAir.xy carries its world origin UV (z = 0).
	bool const have_air = !zoom && bgfx::isValid(_AirDepth) && _AirDepthW > 0 && _AirDepthH > 0 && list != GPU_CFX_GROUND && (!light || (w > 0 && h > 0));
	float const air[4] = {
		zoom ? (have_ground ? float(scene_wx) / float(ground_w) : 0.0f) : (light ? dx : 0.0f),
		zoom ? (have_ground ? float(scene_wy) / float(ground_h) : 0.0f) : (light ? dy : 0.0f),
		have_air ? 1.0f / float(shader_test ? w : _AirDepthW) : 0.0f,
		have_air ? 1.0f / float(shader_test ? h : _AirDepthH) : 0.0f
	};
	bgfx::TextureHandle const atex = have_air ? _AirDepth : _DepthDummy;
	bgfx::TextureHandle const dtex = { shader_test ? depth_tex_idx : _DepthDummy.idx };
	bgfx::TextureHandle const gtex = { have_ground ? ground_tex_idx : _GroundDummy.idx };
	bgfx::TextureHandle const gas = bgfx::isValid(_GasFrames) ? _GasFrames : _GroundDummy;

	int run = 0;
	while (run < quads) {
		if (deferred(run) != zoom) {
			++run;
			continue;
		}
		uint8_t const blend = blends[size_t(run)];
		int end = run + 1;
		while (end < quads && end - run < 16000 && blends[size_t(end)] == blend && deferred(end) == zoom) {
			++end;
		}
		int const count = end - run;
		if (TransientBuf::Avail_Vertices(uint32_t(count) * 4u, _Layout) < uint32_t(count) * 4u
			|| TransientBuf::Avail_Indices(uint32_t(count) * 6u) < uint32_t(count) * 6u) {
			break;
		}
		bgfx::TransientVertexBuffer tvb;
		bgfx::TransientIndexBuffer tib;
		bgfx::allocTransientVertexBuffer(&tvb, uint32_t(count) * 4u, _Layout);
		bgfx::allocTransientIndexBuffer(&tib, uint32_t(count) * 6u);
		CfxVertex * dst = reinterpret_cast<CfxVertex *>(tvb.data);
		std::memcpy(dst, verts.data() + size_t(run) * 4u, size_t(count) * 4u * sizeof(CfxVertex));
		if (zoom || dx != 0.0f || dy != 0.0f) {
			for (int i = 0; i < count * 4; ++i) {
				// vs_cfx subtracts the row relative to dy. Undo the extra rows in its depth offset.
				if (zoom) dst[i].Z += dst[i].Y * (zy - 1.0f);
				dst[i].X = dst[i].X * zx + dx;
				dst[i].Y = dst[i].Y * zy + dy;
			}
		}
		uint16_t * idx = reinterpret_cast<uint16_t *>(tib.data);
		for (int i = 0; i < count; ++i) {
			uint16_t const base = uint16_t(i * 4);
			idx[i * 6 + 0] = uint16_t(base + 0);
			idx[i * 6 + 1] = uint16_t(base + 1);
			idx[i * 6 + 2] = uint16_t(base + 2);
			idx[i * 6 + 3] = uint16_t(base + 0);
			idx[i * 6 + 4] = uint16_t(base + 2);
			idx[i * 6 + 5] = uint16_t(base + 3);
		}
		bool const dim = (light || zoom) && brightness < 0.999f;
		uint64_t const one_src = dim ? BGFX_STATE_BLEND_FACTOR : BGFX_STATE_BLEND_ONE;
		uint32_t rgba = 0u;
		uint64_t state = BGFX_STATE_WRITE_RGB;
		if (blend == GPU_CFX_ALPHA) {
			state |= BGFX_STATE_BLEND_FUNC(one_src, BGFX_STATE_BLEND_INV_SRC_ALPHA);
		} else if (blend == GPU_CFX_LIFT) {
			state |= BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_DST_COLOR, BGFX_STATE_BLEND_ONE);
		} else {
			state |= BGFX_STATE_BLEND_FUNC(one_src, BGFX_STATE_BLEND_INV_SRC_COLOR);
		}
		if (dim && blend != GPU_CFX_LIFT) {
			uint32_t const level = uint32_t(std::clamp(brightness, 0.0f, 1.0f) * 255.0f + 0.5f);
			rgba = (level << 24) | (level << 16) | (level << 8) | 0xFFu;
		}
		if (!light && !shader_test) {
			state |= BGFX_STATE_DEPTH_TEST_LESS;
		}
		uint32_t const ground_flags = (zoom ? BGFX_SAMPLER_POINT : 0u) | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
		auto const bind = [&]() {
			bgfx::setTexture(0, _DepthSampler, dtex, BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
			bgfx::setTexture(1, _GroundSampler, gtex, ground_flags);
			bgfx::setTexture(2, _GasSampler, gas, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
			bgfx::setTexture(3, _AirSampler, atex, BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
			bgfx::setUniform(_AirParams, air);
			bgfx::setUniform(_ViewParams, view);
			bgfx::setUniform(_DepthParams, depth);
			bgfx::setUniform(_ModeParams, mode);
			bgfx::setUniform(_GroundParams, ground);
			bgfx::setVertexBuffer(0, &tvb);
			bgfx::setIndexBuffer(&tib);
			if (!shader_test && list == GPU_CFX_WORLD && ZoomDetail_Mask_Bound()) {
				// Drawn into the sprites' view, whose second colour target is the full-detail mask: that stays as it is.
				bgfx::setState(state | BGFX_STATE_BLEND_INDEPENDENT, BGFX_STATE_BLEND_FUNC_RT_1(BGFX_STATE_BLEND_ZERO, BGFX_STATE_BLEND_ONE));
			} else {
				bgfx::setState(state, rgba);
			}
		};
		if (zoom) {
			bgfx::setScissor(uint16_t(pieces->X0), uint16_t(pieces->Y0), uint16_t(pieces->X1 - pieces->X0), uint16_t(pieces->Y1 - pieces->Y0));
			bind();
			bgfx::submit(bgfx::ViewId(view_id), _Program);
		} else if (pieces == nullptr || piece_count <= 0) {
			bind();
			bgfx::submit(bgfx::ViewId(view_id), _Program);
		} else {
			for (int pi = 0; pi < piece_count; ++pi) {
				GpuPostRect const & p = pieces[pi];
				int sx = 0, sy = 0, sw = 0, sh = 0;
				if (!Scene_Scissor(p.X0, p.Y0, p.X1, p.Y1, sx, sy, sw, sh)) {
					continue;
				}
				bgfx::setScissor(uint16_t(sx), uint16_t(sy), uint16_t(sw), uint16_t(sh));
				bind();
				bgfx::submit(bgfx::ViewId(view_id), _Program);
			}
		}
		run = end;
	}
}


void GpuCfx_Submit(int list, uint16_t view_id, float dx, float dy, GpuPostRect const * pieces, int piece_count, uint16_t depth_tex_idx, int w, int h, float brightness, uint16_t ground_tex_idx, int ground_w, int ground_h, int ground_ss)
{
	Submit_Cfx(list, view_id, dx, dy, pieces, piece_count, depth_tex_idx, w, h, brightness, ground_tex_idx, ground_w, ground_h, ground_ss, 1.0f, 1.0f, false);
}


void GpuCfx_Submit_Zoomed_Prints(uint16_t view, float ox, float oy, float zx, float zy, int w, int h,
	GpuPostRect const & clip, uint16_t depth_idx, uint16_t scene_idx, int scene_w, int scene_h,
	int world_x, int world_y, float brightness)
{
	if (!_ZoomPrints || depth_idx == bgfx::kInvalidHandle || w <= 0 || h <= 0 || clip.X1 <= clip.X0 || clip.Y1 <= clip.Y0) return;
	Submit_Cfx(GPU_CFX_GROUND, view, ox, oy, &clip, 1, depth_idx, w, h, brightness, scene_idx, scene_w, scene_h, 1, zx, zy, true, world_x, world_y);
}
