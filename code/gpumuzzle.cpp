/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "gpumuzzle.h"

#include "dbgprint.h"
#include "gpupost.h"
#include "gpurectclamp.h"
#include "sceneview.h"
#include "transientbuf.h"

#include <bgfx/bgfx.h>

#include <vector>

#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE && __has_include(<dxil/vs_gpumuzzle.sc.bin.h>) && __has_include(<dxil/fs_gpumuzzle.sc.bin.h>)
#include <dxbc/vs_gpumuzzle.sc.bin.h>
#include <dxil/vs_gpumuzzle.sc.bin.h>
#include <spirv/vs_gpumuzzle.sc.bin.h>
#include <dxbc/fs_gpumuzzle.sc.bin.h>
#include <dxil/fs_gpumuzzle.sc.bin.h>
#include <spirv/fs_gpumuzzle.sc.bin.h>
#define OPENTS_GPU_MUZZLE_SHADERS 1
#else
#define OPENTS_GPU_MUZZLE_SHADERS 0
#endif

namespace {

int const MAX_FLASHES = 512;
int const PARAM_VECS = 3;		// u_muzzleParams (fs_gpumuzzle.sc).

struct MuzzleVertex
{
	float Pos[3];
	float Shape[4];
	float Place[4];
	float Look[4];
	float Clip[4];
	float Rgba[4];
};

std::vector<GpuMuzzleFlash> _Flashes;
bgfx::ProgramHandle _Prog = BGFX_INVALID_HANDLE;
bgfx::VertexLayout _Layout;
bgfx::UniformHandle _UParams = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SDepth = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SScene = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SGeom = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _Dummy = BGFX_INVALID_HANDLE;
bool _Ready = false;
bool _InitFailed = false;

#if OPENTS_GPU_MUZZLE_SHADERS
template<size_t A, size_t B, size_t C>
bgfx::ShaderHandle Load_Shader(uint8_t const (&dxbc)[A], uint8_t const (&dxil)[B], uint8_t const (&spv)[C])
{
	switch (bgfx::getRendererType()) {
		case bgfx::RendererType::Direct3D11: return bgfx::createShader(bgfx::makeRef(dxbc, uint32_t(A)));
		case bgfx::RendererType::Direct3D12: return bgfx::createShader(bgfx::makeRef(dxil, uint32_t(B)));
		case bgfx::RendererType::Vulkan: return bgfx::createShader(bgfx::makeRef(spv, uint32_t(C)));
		default: break;
	}
	return BGFX_INVALID_HANDLE;
}
#endif

bool Ensure_Init(void)
{
	if (_Ready || _InitFailed) {
		return _Ready;
	}
#if OPENTS_GPU_MUZZLE_SHADERS
	bgfx::ShaderHandle const vs = Load_Shader(vs_gpumuzzle_dxbc, vs_gpumuzzle_dxil, vs_gpumuzzle_spv);
	bgfx::ShaderHandle const fs = Load_Shader(fs_gpumuzzle_dxbc, fs_gpumuzzle_dxil, fs_gpumuzzle_spv);
	if (bgfx::isValid(vs) && bgfx::isValid(fs)) {
		_Prog = bgfx::createProgram(vs, fs, true);
	} else {
		if (bgfx::isValid(vs)) bgfx::destroy(vs);
		if (bgfx::isValid(fs)) bgfx::destroy(fs);
	}
	if (!bgfx::isValid(_Prog)) {
		_InitFailed = true;
		DebugString("[GPUMUZZLE] shader creation failed\n");
		return false;
	}
	_Layout.begin()
		.add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord0, 4, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord1, 4, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord2, 4, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord3, 4, bgfx::AttribType::Float)
		.add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Float)
		.end();
	_UParams = bgfx::createUniform("u_muzzleParams", bgfx::UniformType::Vec4, PARAM_VECS);
	_SDepth = bgfx::createUniform("s_muzzleDepth", bgfx::UniformType::Sampler);
	_SScene = bgfx::createUniform("s_muzzleScene", bgfx::UniformType::Sampler);
	_SGeom = bgfx::createUniform("s_muzzleGeom", bgfx::UniformType::Sampler);
	uint32_t const nothing = 0u;
	_Dummy = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8, 0, bgfx::copy(&nothing, sizeof(nothing)));
	_Ready = true;
	return true;
#else
	_InitFailed = true;
	return false;
#endif
}

// The frame's flames as triangles: a tactical pixel p lands at out + (p - from) * zoom, the depth is the meshes' own in the camera zoom.
bool Fill_Vertices(bgfx::TransientVertexBuffer & tvb, float from_x, float from_y, float out_x, float out_y, float zoom_x, float zoom_y,
	float key_middle, float key_scale, float depth_scale, float brightness)
{
	uint32_t const count = uint32_t(_Flashes.size()) * 6u;
	if (count == 0u || TransientBuf::Avail_Vertices(count, _Layout) < count) {
		return false;
	}
	bgfx::allocTransientVertexBuffer(&tvb, count, _Layout);
	MuzzleVertex * v = reinterpret_cast<MuzzleVertex *>(tvb.data);
	int const corners[6][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 0 }, { 1, 1 }, { 0, 1 } };
	for (GpuMuzzleFlash const & f : _Flashes) {
		GpuMuzzleQuad const q = GpuMuzzle_Quad(f);
		for (int const (&c)[2] : corners) {
			float const s = q.Along[c[0]];
			float const t = c[1] != 0 ? q.Across : -q.Across;
			float const x = f.X + q.DirX * s - q.DirY * t;
			float const y = f.Y + q.DirY * s + q.DirX * t;
			float const z = std::clamp(0.5f + (q.Key[c[0]] - key_middle) * key_scale, 0.02f, 0.98f) * depth_scale;	// vs_gpumesh.sc.
			*v++ = MuzzleVertex{
				{ out_x + (x - from_x) * zoom_x, out_y + (y - from_y) * zoom_y, z },
				{ s, t, q.Seen, f.Radius },
				{ x, y, q.Key[c[0]], f.Seed },
				{ f.Age, q.Facing, 1.0f / zoom_x, f.Power * brightness },
				{ float(f.ClipX0), float(f.ClipY0), float(f.ClipX1), float(f.ClipY1) },
				{ f.Rgb[0], f.Rgb[1], f.Rgb[2], 1.0f },
			};
		}
	}
	return true;
}

void Submit(bgfx::ViewId view, bgfx::TransientVertexBuffer const & tvb, float const params[PARAM_VECS][4],
	bgfx::TextureHandle depth, bgfx::TextureHandle scene, bgfx::TextureHandle geom, uint64_t extra_state)
{
	uint32_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	bgfx::setTexture(0, _SDepth, bgfx::isValid(depth) ? depth : _Dummy, point);
	bgfx::setTexture(1, _SScene, bgfx::isValid(scene) ? scene : _Dummy, point);
	bgfx::setTexture(2, _SGeom, bgfx::isValid(geom) ? geom : _Dummy, point);
	bgfx::setUniform(_UParams, params, PARAM_VECS);
	bgfx::setVertexBuffer(0, &tvb);
	bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_COLOR) | extra_state);
	bgfx::submit(view, _Prog);
}

}	// namespace

void GpuMuzzle_Begin_Frame(void)
{
	_Flashes.clear();
}

bool GpuMuzzle_Add(GpuMuzzleFlash const & flash)
{
	if (int(_Flashes.size()) >= MAX_FLASHES || !(flash.Age >= 0.0f && flash.Age < 1.0f) || !(flash.Radius > 0.0f) || !Ensure_Init()) {
		return false;
	}
	_Flashes.push_back(flash);
	return true;
}

bool GpuMuzzle_Has_Draws(void)
{
	return _Ready && !_Flashes.empty();
}

void GpuMuzzle_Submit_World(uint16_t view_id, int origin_x, int origin_y, GpuPostRect const * pieces, int piece_count,
	uint16_t depth_tex, int w, int h, float brightness)
{
	bgfx::TransientVertexBuffer tvb;
	if (!GpuMuzzle_Has_Draws() || pieces == nullptr || piece_count <= 0
		|| !Fill_Vertices(tvb, 0.0f, 0.0f, float(origin_x), float(origin_y), 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, std::clamp(brightness, 0.0f, 1.0f))) {
		return;
	}
	bgfx::TextureHandle const depth = { depth_tex };
	bgfx::TextureHandle const none = BGFX_INVALID_HANDLE;
	bool const tested = bgfx::isValid(depth) && w > 0 && h > 0;
	float const params[PARAM_VECS][4] = { { tested ? 1.0f / float(w) : 0.0f, tested ? 1.0f / float(h) : 0.0f, tested ? 1.0f : 0.0f, 0.0f } };
	for (int i = 0; i < piece_count; ++i) {
		int sx = 0, sy = 0, sw = 0, sh = 0;
		if (!Scene_Scissor(pieces[i].X0, pieces[i].Y0, pieces[i].X1, pieces[i].Y1, sx, sy, sw, sh)) {
			continue;
		}
		bgfx::setScissor(uint16_t(sx), uint16_t(sy), uint16_t(sw), uint16_t(sh));
		Submit(bgfx::ViewId(view_id), tvb, params, depth, none, none, 0);
	}
}

void GpuMuzzle_Submit_Zoom(uint16_t view_id, GpuMuzzleZoom const & zoom)
{
	bgfx::TextureHandle const depth = { zoom.DepthTex };
	bgfx::TextureHandle const scene = { zoom.SceneTex };
	bgfx::TextureHandle const geom = { zoom.GeomTex };
	bgfx::TransientVertexBuffer tvb;
	int sx = 0, sy = 0, sw = 0, sh = 0;
	if (!GpuMuzzle_Has_Draws() || !bgfx::isValid(depth) || !bgfx::isValid(scene) || zoom.SceneW <= 0 || zoom.SceneH <= 0
		|| zoom.TactW <= 0 || zoom.TactH <= 0
		|| !Clamp_NonNegative_Scissor(zoom.DstX, zoom.DstY, zoom.DstX + zoom.DstW, zoom.DstY + zoom.DstH, sx, sy, sw, sh)
		|| !Fill_Vertices(tvb, zoom.Left, zoom.Top, float(zoom.DstX), float(zoom.DstY), zoom.ZoomX, zoom.ZoomY, zoom.KeyMiddle, zoom.KeyScale, zoom.DepthScale, 1.0f)) {
		return;
	}
	float const params[PARAM_VECS][4] = {
		{ 1.0f / float(zoom.TactW), 1.0f / float(zoom.TactH), 1.0f, 1.0f },
		{ float(zoom.WorldX) / float(zoom.SceneW), float(zoom.WorldY) / float(zoom.SceneH), 1.0f / float(zoom.SceneW), 1.0f / float(zoom.SceneH) },
		{ bgfx::isValid(geom) ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f },
	};
	bgfx::setScissor(uint16_t(sx), uint16_t(sy), uint16_t(sw), uint16_t(sh));
	Submit(bgfx::ViewId(view_id), tvb, params, depth, scene, geom, BGFX_STATE_DEPTH_TEST_LESS);
}

void GpuMuzzle_Shutdown(void)
{
	_Flashes.clear();
	if (bgfx::isValid(_Prog)) bgfx::destroy(_Prog);
	if (bgfx::isValid(_UParams)) bgfx::destroy(_UParams);
	if (bgfx::isValid(_SDepth)) bgfx::destroy(_SDepth);
	if (bgfx::isValid(_SScene)) bgfx::destroy(_SScene);
	if (bgfx::isValid(_SGeom)) bgfx::destroy(_SGeom);
	if (bgfx::isValid(_Dummy)) bgfx::destroy(_Dummy);
	_Prog = BGFX_INVALID_HANDLE;
	_UParams = BGFX_INVALID_HANDLE;
	_SDepth = BGFX_INVALID_HANDLE;
	_SScene = BGFX_INVALID_HANDLE;
	_SGeom = BGFX_INVALID_HANDLE;
	_Dummy = BGFX_INVALID_HANDLE;
	_Ready = false;
	_InitFailed = false;
}
