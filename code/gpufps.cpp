/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"
#include "gpufps.h"

#include "bgfxhooks.h"
#include "dbgprint.h"
#include "fpscamera.h"
#include "fpsview.h"
#include "gpumesh.h"
#include "gputerrain.h"
#include "ion.h"
#include "scenario.h"
#include "theatertraits.h"
#include "transientbuf.h"

#include <bgfx/bgfx.h>
#include <bx/math.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE \
	&& __has_include(<dxil/vs_fps_sky.sc.bin.h>) && __has_include(<dxil/fs_fps_sky.sc.bin.h>) \
	&& __has_include(<dxil/vs_fps_terrain.sc.bin.h>) && __has_include(<dxil/fs_fps_terrain.sc.bin.h>) \
	&& __has_include(<dxil/vs_fps_billboard.sc.bin.h>) && __has_include(<dxil/fs_fps_billboard.sc.bin.h>)
#include <dxbc/vs_fps_sky.sc.bin.h>
#include <dxil/vs_fps_sky.sc.bin.h>
#include <spirv/vs_fps_sky.sc.bin.h>
#include <dxbc/fs_fps_sky.sc.bin.h>
#include <dxil/fs_fps_sky.sc.bin.h>
#include <spirv/fs_fps_sky.sc.bin.h>
#include <dxbc/vs_fps_terrain.sc.bin.h>
#include <dxil/vs_fps_terrain.sc.bin.h>
#include <spirv/vs_fps_terrain.sc.bin.h>
#include <dxbc/fs_fps_terrain.sc.bin.h>
#include <dxil/fs_fps_terrain.sc.bin.h>
#include <spirv/fs_fps_terrain.sc.bin.h>
#include <dxbc/vs_fps_billboard.sc.bin.h>
#include <dxil/vs_fps_billboard.sc.bin.h>
#include <spirv/vs_fps_billboard.sc.bin.h>
#include <dxbc/fs_fps_billboard.sc.bin.h>
#include <dxil/fs_fps_billboard.sc.bin.h>
#include <spirv/fs_fps_billboard.sc.bin.h>
#define OPENTS_GPU_FPS_SHADERS 1
#else
#define OPENTS_GPU_FPS_SHADERS 0
#endif

namespace
{
struct FpsSkyVert
{
	float X, Y, Z;
	float U, V;
};

struct FpsFxVert
{
	float Pos[3];
	float Tex0[4];
	float Color[4];
};
static_assert(sizeof(FpsFxVert) == 44);

struct FpsCopyVert
{
	float X, Y;
	float U, V;
	uint32_t Abgr;
};

struct FpsAtmosphere
{
	float SunDirWorld[3] = { -0.46f, -0.52f, 0.72f };
	float SunPresence = 1.0f;
	float SunRgb[3] = { 1.04f, 0.98f, 0.88f };
	float ZenithRgb[3] = { 0.14f, 0.34f, 0.64f };
	float HorizonRgb[3] = { 0.64f, 0.73f, 0.80f };
	float GroundHazeRgb[3] = { 0.42f, 0.47f, 0.50f };
	float FogColor[3] = { 0.64f, 0.73f, 0.80f };
	float FogDensity = 0.00075f;
	float FogStart = 480.0f;
	float FogEnd = 3300.0f;
	float Night = 0.0f;
	float IonStorm = 0.0f;
	float CloudCover = 0.25f;
};

bool _Ready = false;
bool _Failed = false;

bgfx::ProgramHandle _SkyProg = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _TerrProg = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _FxProg = BGFX_INVALID_HANDLE;

bgfx::UniformHandle _USky = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _UTerr = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _UFx = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SSheetCol = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SHdTile = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _STileAtlas = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SPalLut = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SWaterField = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SSunOcc = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SLatWide = BGFX_INVALID_HANDLE;

bgfx::TextureHandle _Dummy2DTex = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _DummyArrayTex = BGFX_INVALID_HANDLE;

bgfx::TextureHandle _FpsColorTex = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _FpsDepthTex = BGFX_INVALID_HANDLE;
bgfx::FrameBufferHandle _FpsFb = BGFX_INVALID_HANDLE;
int _FpsW = 0;
int _FpsH = 0;

bgfx::DynamicVertexBufferHandle _TerrVb = BGFX_INVALID_HANDLE;
bgfx::DynamicIndexBufferHandle _TerrIb = BGFX_INVALID_HANDLE;
bgfx::DynamicVertexBufferHandle _FxVb = BGFX_INVALID_HANDLE;
bgfx::DynamicIndexBufferHandle _FxIb = BGFX_INVALID_HANDLE;

bgfx::VertexLayout _SkyLayout;
bgfx::VertexLayout _TerrLayout;
bgfx::VertexLayout _FxLayout;
bgfx::VertexLayout _CopyLayout;

std::vector<GpuFpsBillboard> _Billboards;
std::vector<GpuFpsBeam> _Beams;
std::vector<FpsFxVert> _FxVerts;
std::vector<uint32_t> _FxIndices;


template<class T>
void Release_Handle(T & h)
{
	if (bgfx::isValid(h)) {
		bgfx::destroy(h);
	}
	h = BGFX_INVALID_HANDLE;
}


#if OPENTS_GPU_FPS_SHADERS
template<size_t A, size_t B, size_t C>
bgfx::ShaderHandle Load_Fps_Shader(uint8_t const (&dxbc)[A], uint8_t const (&dxil)[B], uint8_t const (&spv)[C])
{
	switch (bgfx::getRendererType()) {
		case bgfx::RendererType::Direct3D11: return bgfx::createShader(bgfx::makeRef(dxbc, uint32_t(A)));
		case bgfx::RendererType::Direct3D12: return bgfx::createShader(bgfx::makeRef(dxil, uint32_t(B)));
		case bgfx::RendererType::Vulkan: return bgfx::createShader(bgfx::makeRef(spv, uint32_t(C)));
		default: break;
	}
	return BGFX_INVALID_HANDLE;
}

bgfx::ProgramHandle Link_Fps_Prog(bgfx::ShaderHandle vs, bgfx::ShaderHandle fs)
{
	if (bgfx::isValid(vs) && bgfx::isValid(fs)) {
		return bgfx::createProgram(vs, fs, true);
	}
	Release_Handle(vs);
	Release_Handle(fs);
	return BGFX_INVALID_HANDLE;
}
#endif


void Free_Fps_Fb(void)
{
	if (bgfx::isValid(_FpsFb)) {
		if (bgfx::isValid(_FpsColorTex)) {
			g_bgfxHooks.Pre_Free_Texture(_FpsColorTex.idx);
		}
		if (bgfx::isValid(_FpsDepthTex)) {
			g_bgfxHooks.Pre_Free_Texture(_FpsDepthTex.idx);
		}
		bgfx::destroy(_FpsFb);
	}
	_FpsFb = BGFX_INVALID_HANDLE;
	_FpsColorTex = BGFX_INVALID_HANDLE;
	_FpsDepthTex = BGFX_INVALID_HANDLE;
	_FpsW = 0;
	_FpsH = 0;
}


bool Ensure_Fps_Fb(int w, int h)
{
	if (w <= 0 || h <= 0) {
		return false;
	}
	if (bgfx::isValid(_FpsFb) && _FpsW == w && _FpsH == h) {
		return true;
	}
	Free_Fps_Fb();

	bgfx::TextureFormat::Enum color_fmt = bgfx::TextureFormat::BGRA8;
	uint64_t const color_flags = BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	if (!bgfx::isTextureValid(0, false, 1, color_fmt, color_flags)) {
		color_fmt = bgfx::TextureFormat::RGBA8;
	}
	bgfx::TextureFormat::Enum depth_fmt = bgfx::TextureFormat::Count;
	uint64_t const depth_flags = BGFX_TEXTURE_RT | BGFX_TEXTURE_RT_WRITE_ONLY;
	for (bgfx::TextureFormat::Enum cand : { bgfx::TextureFormat::D32F, bgfx::TextureFormat::D24S8, bgfx::TextureFormat::D16 }) {
		if (bgfx::isTextureValid(0, false, 1, cand, depth_flags)) {
			depth_fmt = cand;
			break;
		}
	}
	if (depth_fmt == bgfx::TextureFormat::Count) {
		return false;
	}

	bgfx::TextureHandle tex[2];
	tex[0] = bgfx::createTexture2D(uint16_t(w), uint16_t(h), false, 1, color_fmt, color_flags);
	tex[1] = bgfx::createTexture2D(uint16_t(w), uint16_t(h), false, 1, depth_fmt, depth_flags);
	if (!bgfx::isValid(tex[0]) || !bgfx::isValid(tex[1])) {
		if (bgfx::isValid(tex[0])) bgfx::destroy(tex[0]);
		if (bgfx::isValid(tex[1])) bgfx::destroy(tex[1]);
		return false;
	}

	bgfx::FrameBufferHandle fb = bgfx::createFrameBuffer(2, tex, true);
	if (!bgfx::isValid(fb)) {
		bgfx::destroy(tex[0]);
		bgfx::destroy(tex[1]);
		return false;
	}
	_FpsColorTex = tex[0];
	_FpsDepthTex = tex[1];
	_FpsFb = fb;
	_FpsW = w;
	_FpsH = h;
	return true;
}


bool Ensure_Init(void)
{
	if (_Ready || _Failed) {
		return _Ready;
	}
#if OPENTS_GPU_FPS_SHADERS
	_SkyProg = Link_Fps_Prog(
		Load_Fps_Shader(vs_fps_sky_dxbc, vs_fps_sky_dxil, vs_fps_sky_spv),
		Load_Fps_Shader(fs_fps_sky_dxbc, fs_fps_sky_dxil, fs_fps_sky_spv));
	_TerrProg = Link_Fps_Prog(
		Load_Fps_Shader(vs_fps_terrain_dxbc, vs_fps_terrain_dxil, vs_fps_terrain_spv),
		Load_Fps_Shader(fs_fps_terrain_dxbc, fs_fps_terrain_dxil, fs_fps_terrain_spv));
	_FxProg = Link_Fps_Prog(
		Load_Fps_Shader(vs_fps_billboard_dxbc, vs_fps_billboard_dxil, vs_fps_billboard_spv),
		Load_Fps_Shader(fs_fps_billboard_dxbc, fs_fps_billboard_dxil, fs_fps_billboard_spv));
	if (!bgfx::isValid(_SkyProg) || !bgfx::isValid(_TerrProg) || !bgfx::isValid(_FxProg)) {
		Release_Handle(_SkyProg);
		Release_Handle(_TerrProg);
		Release_Handle(_FxProg);
		_Failed = true;
		DebugString("[GPUFPS] shader creation failed\n");
		return false;
	}

	_SkyLayout.begin()
		.add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
		.end();

	_TerrLayout.begin()
		.add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
		.add(bgfx::Attrib::Normal, 3, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord0, 4, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord1, 4, bgfx::AttribType::Float)
		.add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Float)
		.end();

	_FxLayout.begin()
		.add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord0, 4, bgfx::AttribType::Float)
		.add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Float)
		.end();

	_CopyLayout.begin()
		.add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
		.end();

	_USky = bgfx::createUniform("u_fpsSky", bgfx::UniformType::Vec4, 8);
	_UTerr = bgfx::createUniform("u_fpsTerr", bgfx::UniformType::Vec4, 14);
	_UFx = bgfx::createUniform("u_fpsFx", bgfx::UniformType::Vec4, 3);
	_SSheetCol = bgfx::createUniform("s_fpsSheetCol", bgfx::UniformType::Sampler);
	_SHdTile = bgfx::createUniform("s_fpsHdTile", bgfx::UniformType::Sampler);
	_STileAtlas = bgfx::createUniform("s_fpsTileAtlas", bgfx::UniformType::Sampler);
	_SPalLut = bgfx::createUniform("s_fpsPalLut", bgfx::UniformType::Sampler);
	_SWaterField = bgfx::createUniform("s_fpsWaterField", bgfx::UniformType::Sampler);
	_SSunOcc = bgfx::createUniform("s_fpsSunOcc", bgfx::UniformType::Sampler);
	_SLatWide = bgfx::createUniform("s_fpsLatWide", bgfx::UniformType::Sampler);

	static uint8_t const kGrey1[4] = { 128, 128, 128, 255 };
	static uint8_t const kGrey2[8] = { 128, 128, 128, 255, 128, 128, 128, 255 };
	_Dummy2DTex = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8,
		BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, bgfx::copy(kGrey1, sizeof(kGrey1)));
	// 2 layers guarantees a true Texture2DArray view across D3D11, D3D12, and Vulkan.
	_DummyArrayTex = bgfx::createTexture2D(1, 1, false, 2, bgfx::TextureFormat::RGBA8,
		BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, bgfx::copy(kGrey2, sizeof(kGrey2)));

	_TerrVb = bgfx::createDynamicVertexBuffer(4096, _TerrLayout, BGFX_BUFFER_ALLOW_RESIZE);
	_TerrIb = bgfx::createDynamicIndexBuffer(8192, BGFX_BUFFER_ALLOW_RESIZE | BGFX_BUFFER_INDEX32);
	_FxVb = bgfx::createDynamicVertexBuffer(1024, _FxLayout, BGFX_BUFFER_ALLOW_RESIZE);
	_FxIb = bgfx::createDynamicIndexBuffer(2048, BGFX_BUFFER_ALLOW_RESIZE | BGFX_BUFFER_INDEX32);

	_Ready = true;
	DebugString("[GPUFPS] initialized\n");
	return true;
#else
	_Failed = true;
	return false;
#endif
}


void Compute_Atmosphere(FpsViewState const & state, FpsAtmosphere & out)
{
	DaylightLookType look;
	IonStormClass::Render_Daylight_Look(look);
	float const night = std::clamp(float(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
	float const storm = std::clamp(IonStormClass::Render_Ion_Storm(), 0.0f, 1.0f);
	float const clouds = std::clamp(IonStormClass::Render_Cloud_Cover(), 0.0f, 1.0f);
	float const dust = std::clamp(IonStormClass::Render_Dust_Level(), 0.0f, 1.0f);
	float const blizzard = std::clamp(IonStormClass::Render_Blizzard_Level(), 0.0f, 1.0f);
	bool const snow = (Scen != nullptr && Scen->Theater == THEATER_SNOW);

	// Directional sun vector in unified world axes (East, North, Up).
	float sx = -0.46f;
	float sy = -0.52f;
	float sz = 0.72f;
	if (look.Hourly) {
		float const t = std::clamp((look.Hour - 6.0f) / 12.0f, 0.0f, 1.0f);
		float const az = (t - 0.5f) * 2.2f;
		float const elev = 0.22f + 0.85f * std::sin(t * FpsCoord::PI_F);
		sx = std::sin(az) * std::cos(elev);
		sy = -std::cos(az) * std::cos(elev);
		sz = std::max(std::sin(elev), 0.18f);
	}
	float const slen = std::sqrt(sx * sx + sy * sy + sz * sz);
	out.SunDirWorld[0] = sx / slen;
	out.SunDirWorld[1] = sy / slen;
	out.SunDirWorld[2] = sz / slen;

	float const day_zen[3] = { snow ? 0.20f : 0.13f, snow ? 0.35f : 0.33f, snow ? 0.56f : 0.64f };
	float const day_hor[3] = { snow ? 0.74f : 0.63f, snow ? 0.80f : 0.73f, snow ? 0.86f : 0.81f };
	float const night_zen[3] = { 0.015f, 0.028f, 0.068f };
	float const night_hor[3] = { 0.055f, 0.085f, 0.145f };
	float const storm_zen[3] = { 0.07f, 0.18f, 0.15f };
	float const storm_hor[3] = { 0.22f, 0.37f, 0.30f };
	float const dawn_hor[3] = { 0.84f, 0.52f, 0.34f };

	auto mix3 = [](float const a[3], float const b[3], float t, float (&dst)[3]) {
		for (int c = 0; c < 3; ++c) {
			dst[c] = a[c] + (b[c] - a[c]) * t;
		}
	};

	mix3(day_zen, night_zen, night, out.ZenithRgb);
	mix3(day_hor, night_hor, night, out.HorizonRgb);
	if (look.LowSun > 0.01f && night < 0.8f) {
		float const dw = look.LowSun * (1.0f - night) * 0.55f;
		mix3(out.HorizonRgb, dawn_hor, dw, out.HorizonRgb);
	}
	if (storm > 0.01f) {
		mix3(out.ZenithRgb, storm_zen, storm * 0.85f, out.ZenithRgb);
		mix3(out.HorizonRgb, storm_hor, storm * 0.85f, out.HorizonRgb);
	}
	if (dust > 0.01f) {
		float const dust_rgb[3] = { 0.66f * (1.0f - 0.65f * night), 0.54f * (1.0f - 0.65f * night), 0.38f * (1.0f - 0.65f * night) };
		mix3(out.HorizonRgb, dust_rgb, dust * 0.75f, out.HorizonRgb);
		mix3(out.ZenithRgb, dust_rgb, dust * 0.45f, out.ZenithRgb);
	}
	if (blizzard > 0.01f) {
		float const bliz_rgb[3] = { 0.74f * (1.0f - 0.65f * night), 0.79f * (1.0f - 0.65f * night), 0.86f * (1.0f - 0.65f * night) };
		mix3(out.HorizonRgb, bliz_rgb, blizzard * 0.80f, out.HorizonRgb);
		mix3(out.ZenithRgb, bliz_rgb, blizzard * 0.55f, out.ZenithRgb);
	}

	for (int c = 0; c < 3; ++c) {
		out.GroundHazeRgb[c] = out.HorizonRgb[c] * 0.72f;
		out.FogColor[c] = out.HorizonRgb[c];
		out.SunRgb[c] = std::clamp(look.Sun[c] * (1.0f - 0.55f * night) + (night * 0.25f) * (c == 2 ? 1.15f : 0.85f), 0.15f, 1.4f);
	}

	out.SunPresence = std::clamp(look.SunStrength * (1.0f - storm * 0.75f) * (1.0f - blizzard * 0.8f) * (1.0f - dust * 0.6f), 0.08f, 1.0f);
	out.Night = night;
	out.IonStorm = storm;
	out.CloudCover = clouds;

	float const haze = std::clamp(storm * 0.65f + dust * 0.85f + blizzard * 0.9f + look.Fog * 0.7f, 0.0f, 1.0f);
	out.FogStart = 520.0f - haze * 300.0f;
	out.FogEnd = std::max(state.FarZ * (0.96f - haze * 0.35f), out.FogStart + 400.0f);
	out.FogDensity = 0.00058f + haze * 0.00145f;
}


bgfx::TextureHandle Handle_Or_Dummy2D(uint16_t idx)
{
	bgfx::TextureHandle const h = { idx };
	return bgfx::isValid(h) ? h : _Dummy2DTex;
}


bgfx::TextureHandle Handle_Or_DummyArray(uint16_t idx)
{
	bgfx::TextureHandle const h = { idx };
	return bgfx::isValid(h) ? h : _DummyArrayTex;
}


void Submit_Sky(bgfx::ViewId view, FpsViewState const & state, FpsAtmosphere const & atmo, float aspect, float time_sec)
{
	if (TransientBuf::Avail_Vertices(6, _SkyLayout) < 6) {
		return;
	}
	float const fov_rad = FpsCamera_Clamp_Fov(state.FovYDeg) * FpsCoord::DEG_TO_RAD_F;
	float const tan_y = std::tan(fov_rad * 0.5f);
	float const tan_x = tan_y * std::clamp(aspect, 0.25f, 8.0f);

	float sky_u[8][4] = {
		{ state.Forward[0], state.Forward[1], state.Forward[2], tan_y },
		{ state.Right[0], state.Right[1], state.Right[2], tan_x },
		{ state.Up[0], state.Up[1], state.Up[2], 0.0f },
		{ atmo.SunDirWorld[0], atmo.SunDirWorld[1], atmo.SunDirWorld[2], atmo.SunPresence },
		{ atmo.ZenithRgb[0], atmo.ZenithRgb[1], atmo.ZenithRgb[2], atmo.Night },
		{ atmo.HorizonRgb[0], atmo.HorizonRgb[1], atmo.HorizonRgb[2], atmo.IonStorm },
		{ atmo.SunRgb[0], atmo.SunRgb[1], atmo.SunRgb[2], time_sec },
		{ atmo.GroundHazeRgb[0], atmo.GroundHazeRgb[1], atmo.GroundHazeRgb[2], atmo.CloudCover },
	};

	bgfx::TransientVertexBuffer tvb;
	bgfx::allocTransientVertexBuffer(&tvb, 6, _SkyLayout);
	FpsSkyVert * v = reinterpret_cast<FpsSkyVert *>(tvb.data);
	v[0] = { -1.0f,  1.0f, 1.0f, 0.0f, 0.0f };
	v[1] = {  1.0f,  1.0f, 1.0f, 1.0f, 0.0f };
	v[2] = {  1.0f, -1.0f, 1.0f, 1.0f, 1.0f };
	v[3] = { -1.0f,  1.0f, 1.0f, 0.0f, 0.0f };
	v[4] = {  1.0f, -1.0f, 1.0f, 1.0f, 1.0f };
	v[5] = { -1.0f, -1.0f, 1.0f, 0.0f, 1.0f };

	bgfx::setUniform(_USky, sky_u, 8);
	bgfx::setVertexBuffer(0, &tvb);
	bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
	bgfx::submit(view, _SkyProg);
}


void Submit_Terrain(bgfx::ViewId view, FpsViewState const & state, FpsAtmosphere const & atmo, GpuFpsTerrainData const & td)
{
	if (td.Verts == nullptr || td.Indices == nullptr || td.VertCount == 0u || td.IndexCount == 0u) {
		return;
	}
	bgfx::update(_TerrVb, 0, bgfx::copy(td.Verts, td.VertCount * uint32_t(sizeof(GpuFpsTerrainVert))));
	bgfx::update(_TerrIb, 0, bgfx::copy(td.Indices, td.IndexCount * uint32_t(sizeof(uint32_t))));

	float terr_u[14][4] = {
		{ state.EyeWorld[0], state.EyeWorld[1], state.EyeWorld[2], td.TimeSec },
		{ atmo.SunDirWorld[0], atmo.SunDirWorld[1], atmo.SunDirWorld[2], atmo.SunPresence },
		{ atmo.SunRgb[0], atmo.SunRgb[1], atmo.SunRgb[2], atmo.Night },
		{ atmo.FogColor[0], atmo.FogColor[1], atmo.FogColor[2], atmo.FogDensity },
		{ atmo.FogStart, atmo.FogEnd, td.FieldInvSide, td.WaterFieldOn ? 1.0f : 0.0f },
		{ td.WaterShallowRgb[0], td.WaterShallowRgb[1], td.WaterShallowRgb[2], td.WaterOn ? 1.0f : 0.0f },
		{ td.WaterDeepRgb[0], td.WaterDeepRgb[1], td.WaterDeepRgb[2], td.SheetsOn ? 1.0f : 0.0f },
		{ td.HdOn ? 1.0f : 0.0f, float(td.HdLayerCount), td.SheetDensity, td.SheetViewDensity },
		{ td.LutInvW, td.LutInvH, td.AtlasInvW, td.AtlasInvH },
		{ td.SunShadowOn ? 1.0f : 0.0f, td.SunTan, td.SunPageScale, td.LutMidRow },
		{ atmo.HorizonRgb[0], atmo.HorizonRgb[1], atmo.HorizonRgb[2], td.WindX },
		{ atmo.ZenithRgb[0], atmo.ZenithRgb[1], atmo.ZenithRgb[2], td.WindY },
		{ td.ClearLayer, td.SandLayer, td.RoughLayer, td.GreenLayer },
		{ td.CliffLayer, td.CrystalLayer, td.MoldLayer, td.LatWideOn ? 1.0f : 0.0f },
	};

	uint32_t const sheet_flags = BGFX_SAMPLER_MIN_ANISOTROPIC | BGFX_SAMPLER_MAG_ANISOTROPIC;
	uint32_t const hd_flags = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	uint32_t const point_clamp = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	uint32_t const lin_clamp = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;

	bgfx::setUniform(_UTerr, terr_u, 14);
	bgfx::setTexture(0, _SSheetCol, Handle_Or_DummyArray(td.SheetColourTex), sheet_flags);
	bgfx::setTexture(1, _SHdTile, Handle_Or_DummyArray(td.HdTileAtlasTex), hd_flags);
	bgfx::setTexture(2, _STileAtlas, Handle_Or_Dummy2D(td.TileAtlasTex), point_clamp);
	bgfx::setTexture(3, _SPalLut, Handle_Or_Dummy2D(td.PaletteLutTex), point_clamp);
	bgfx::setTexture(4, _SWaterField, Handle_Or_Dummy2D(td.WaterFieldTex), lin_clamp);
	bgfx::setTexture(5, _SSunOcc, Handle_Or_Dummy2D(td.SunOccTex), lin_clamp);
	bgfx::setTexture(6, _SLatWide, Handle_Or_Dummy2D(td.LatWideTex), lin_clamp);
	bgfx::setVertexBuffer(0, _TerrVb, 0, td.VertCount);
	bgfx::setIndexBuffer(_TerrIb, 0, td.IndexCount);
	bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS);
	bgfx::submit(view, _TerrProg);
}


void Submit_Fx(bgfx::ViewId view, FpsViewState const & state, FpsAtmosphere const & atmo, float time_sec)
{
	if (_Billboards.empty() && _Beams.empty()) {
		return;
	}
	_FxVerts.clear();
	_FxIndices.clear();

	auto push_billboard = [&](GpuFpsBillboard const & bb) {
		uint32_t const base = uint32_t(_FxVerts.size());
		float const r = bb.Radius;
		float const rx = state.Right[0] * r, ry = state.Right[1] * r, rz = state.Right[2] * r;
		float const ux = state.Up[0] * r, uy = state.Up[1] * r, uz = state.Up[2] * r;
		float const kind = float(bb.Kind);
		FpsFxVert v[4];
		v[0] = { { bb.Pos[0] - rx - ux, bb.Pos[1] - ry - uy, bb.Pos[2] - rz - uz }, { -1.0f,  1.0f, kind, bb.Seed }, { bb.Color[0], bb.Color[1], bb.Color[2], bb.Color[3] } };
		v[1] = { { bb.Pos[0] + rx - ux, bb.Pos[1] + ry - uy, bb.Pos[2] + rz - uz }, {  1.0f,  1.0f, kind, bb.Seed }, { bb.Color[0], bb.Color[1], bb.Color[2], bb.Color[3] } };
		v[2] = { { bb.Pos[0] + rx + ux, bb.Pos[1] + ry + uy, bb.Pos[2] + rz + uz }, {  1.0f, -1.0f, kind, bb.Seed }, { bb.Color[0], bb.Color[1], bb.Color[2], bb.Color[3] } };
		v[3] = { { bb.Pos[0] - rx + ux, bb.Pos[1] - ry + uy, bb.Pos[2] - rz + uz }, { -1.0f, -1.0f, kind, bb.Seed }, { bb.Color[0], bb.Color[1], bb.Color[2], bb.Color[3] } };
		for (int k = 0; k < 4; ++k) _FxVerts.push_back(v[k]);
		_FxIndices.push_back(base + 0u);
		_FxIndices.push_back(base + 1u);
		_FxIndices.push_back(base + 2u);
		_FxIndices.push_back(base + 0u);
		_FxIndices.push_back(base + 2u);
		_FxIndices.push_back(base + 3u);
	};

	auto push_beam = [&](GpuFpsBeam const & bm) {
		float const dx = bm.End[0] - bm.Start[0];
		float const dy = bm.End[1] - bm.Start[1];
		float const dz = bm.End[2] - bm.Start[2];
		float const dlen = std::sqrt(dx * dx + dy * dy + dz * dz);
		if (dlen < 0.25f) {
			return;
		}
		float const mid_x = 0.5f * (bm.Start[0] + bm.End[0]);
		float const mid_y = 0.5f * (bm.Start[1] + bm.End[1]);
		float const mid_z = 0.5f * (bm.Start[2] + bm.End[2]);
		float const ex = state.EyeWorld[0] - mid_x;
		float const ey = state.EyeWorld[1] - mid_y;
		float const ez = state.EyeWorld[2] - mid_z;
		float sx = dy * ez - dz * ey;
		float sy = dz * ex - dx * ez;
		float sz = dx * ey - dy * ex;
		float const sl = std::sqrt(sx * sx + sy * sy + sz * sz);
		if (sl > 1.0e-4f) {
			float const inv = bm.HalfWidth / sl;
			sx *= inv; sy *= inv; sz *= inv;
		} else {
			sx = state.Up[0] * bm.HalfWidth;
			sy = state.Up[1] * bm.HalfWidth;
			sz = state.Up[2] * bm.HalfWidth;
		}
		uint32_t const base = uint32_t(_FxVerts.size());
		FpsFxVert v[4];
		v[0] = { { bm.Start[0] - sx, bm.Start[1] - sy, bm.Start[2] - sz }, { -1.0f, -1.0f, 3.0f, 0.0f }, { bm.Color[0], bm.Color[1], bm.Color[2], bm.Color[3] } };
		v[1] = { { bm.End[0]   - sx, bm.End[1]   - sy, bm.End[2]   - sz }, {  1.0f, -1.0f, 3.0f, 0.0f }, { bm.Color[0], bm.Color[1], bm.Color[2], bm.Color[3] } };
		v[2] = { { bm.End[0]   + sx, bm.End[1]   + sy, bm.End[2]   + sz }, {  1.0f,  1.0f, 3.0f, 0.0f }, { bm.Color[0], bm.Color[1], bm.Color[2], bm.Color[3] } };
		v[3] = { { bm.Start[0] + sx, bm.Start[1] + sy, bm.Start[2] + sz }, { -1.0f,  1.0f, 3.0f, 0.0f }, { bm.Color[0], bm.Color[1], bm.Color[2], bm.Color[3] } };
		for (int k = 0; k < 4; ++k) _FxVerts.push_back(v[k]);
		_FxIndices.push_back(base + 0u);
		_FxIndices.push_back(base + 1u);
		_FxIndices.push_back(base + 2u);
		_FxIndices.push_back(base + 0u);
		_FxIndices.push_back(base + 2u);
		_FxIndices.push_back(base + 3u);
	};

	// Sort alpha-blended billboards back-to-front before emitting additive FX on top.
	std::vector<size_t> alpha_idx;
	alpha_idx.reserve(_Billboards.size());
	for (size_t i = 0; i < _Billboards.size(); ++i) {
		if (!_Billboards[i].Additive) {
			alpha_idx.push_back(i);
		}
	}
	auto dist2 = [&](float const p[3]) {
		float const dx = p[0] - state.EyeWorld[0];
		float const dy = p[1] - state.EyeWorld[1];
		float const dz = p[2] - state.EyeWorld[2];
		return dx * dx + dy * dy + dz * dz;
	};
	std::sort(alpha_idx.begin(), alpha_idx.end(), [&](size_t a, size_t b) {
		return dist2(_Billboards[a].Pos) > dist2(_Billboards[b].Pos);
	});
	for (size_t idx : alpha_idx) {
		push_billboard(_Billboards[idx]);
	}
	uint32_t const alpha_index_count = uint32_t(_FxIndices.size());

	for (GpuFpsBillboard const & bb : _Billboards) {
		if (bb.Additive) {
			push_billboard(bb);
		}
	}
	for (GpuFpsBeam const & bm : _Beams) {
		push_beam(bm);
	}
	uint32_t const total_indices = uint32_t(_FxIndices.size());
	if (_FxVerts.empty() || total_indices == 0u) {
		return;
	}

	bgfx::update(_FxVb, 0, bgfx::copy(_FxVerts.data(), uint32_t(_FxVerts.size() * sizeof(FpsFxVert))));
	bgfx::update(_FxIb, 0, bgfx::copy(_FxIndices.data(), total_indices * uint32_t(sizeof(uint32_t))));

	float fx_u[3][4] = {
		{ state.EyeWorld[0], state.EyeWorld[1], state.EyeWorld[2], time_sec },
		{ atmo.FogColor[0], atmo.FogColor[1], atmo.FogColor[2], atmo.FogDensity },
		{ atmo.FogStart, atmo.FogEnd, 0.0f, 0.0f },
	};

	if (alpha_index_count > 0u) {
		bgfx::setUniform(_UFx, fx_u, 3);
		bgfx::setVertexBuffer(0, _FxVb, 0, uint32_t(_FxVerts.size()));
		bgfx::setIndexBuffer(_FxIb, 0, alpha_index_count);
		bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LESS
			| BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA));
		bgfx::submit(view, _FxProg);
	}
	if (total_indices > alpha_index_count) {
		bgfx::setUniform(_UFx, fx_u, 3);
		bgfx::setVertexBuffer(0, _FxVb, 0, uint32_t(_FxVerts.size()));
		bgfx::setIndexBuffer(_FxIb, alpha_index_count, total_indices - alpha_index_count);
		bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LESS
			| BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_ONE));
		bgfx::submit(view, _FxProg);
	}
}
}	// namespace


void GpuFps_Begin_Frame(void)
{
	_Billboards.clear();
	_Beams.clear();
}


void GpuFps_Add_Billboard(GpuFpsBillboard const & bb)
{
	if (_Billboards.size() < 4096u) {
		_Billboards.push_back(bb);
	}
}


void GpuFps_Add_Beam(GpuFpsBeam const & beam)
{
	if (_Beams.size() < 512u) {
		_Beams.push_back(beam);
	}
}


bool GpuFps_Submit(
	uint16_t view_scene,
	uint16_t view_copy,
	uint16_t scene_fb,
	int frame_w,
	int frame_h,
	uint16_t copy_prog_idx,
	uint16_t copy_sampler_idx)
{
	if (!FpsCamera::Active() || frame_w <= 0 || frame_h <= 0) {
		return false;
	}
	if (!Ensure_Init() || !Ensure_Fps_Fb(frame_w, frame_h)) {
		return false;
	}

	FpsViewState const & state = FpsCamera::State();
	GpuFpsTerrainData td;
	bool const has_terrain = GpuTerrain_Get_Fps_Data(td);

	FpsAtmosphere atmo;
	Compute_Atmosphere(state, atmo);

	bgfx::ViewId const v_scene = bgfx::ViewId(view_scene);
	bgfx::ViewId const v_copy = bgfx::ViewId(view_copy);
	float const aspect = float(frame_w) / float(std::max(frame_h, 1));

	// Right-handed Z-up perspective matrices matching FpsCoord & FpsCamera_Build_Basis.
	bx::Vec3 const eye(state.EyeWorld[0], state.EyeWorld[1], state.EyeWorld[2]);
	bx::Vec3 const at(
		state.EyeWorld[0] + state.Forward[0] * 100.0f,
		state.EyeWorld[1] + state.Forward[1] * 100.0f,
		state.EyeWorld[2] + state.Forward[2] * 100.0f);
	bx::Vec3 const up(state.Up[0], state.Up[1], state.Up[2]);
	float view_mtx[16];
	float proj_mtx[16];
	bx::mtxLookAt(view_mtx, eye, at, up, bx::Handedness::Right);
	bx::mtxProj(proj_mtx, FpsCamera_Clamp_Fov(state.FovYDeg), aspect,
		std::max(state.NearZ, 0.5f), std::max(state.FarZ, 100.0f),
		bgfx::getCaps()->homogeneousDepth, bx::Handedness::Right);

	bgfx::setViewFrameBuffer(v_scene, _FpsFb);
	bgfx::setViewRect(v_scene, 0, 0, uint16_t(frame_w), uint16_t(frame_h));
	bgfx::setViewClear(v_scene, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0x101828FFu, 1.0f, 0);
	bgfx::setViewTransform(v_scene, view_mtx, proj_mtx);
	bgfx::setViewMode(v_scene, bgfx::ViewMode::Sequential);
	bgfx::touch(v_scene);

	float const time_sec = has_terrain ? td.TimeSec : 0.0f;

	// 1. Procedural atmospheric sky dome.
	Submit_Sky(v_scene, state, atmo, aspect, time_sec);

	// 2. 3D terrain mesh, cliff skirts, and animated water.
	if (has_terrain) {
		Submit_Terrain(v_scene, state, atmo, td);
	}

	// 3. All gathered 3D models (buildings, vehicles, aircraft, infantry, trees, bridges, tunnels, animals, Tiberium, veins).
	float const fps_mesh_u[16] = {
		state.EyeWorld[0], state.EyeWorld[1], state.EyeWorld[2], 0.0f,
		atmo.FogColor[0], atmo.FogColor[1], atmo.FogColor[2], atmo.FogDensity,
		atmo.FogStart, atmo.FogEnd, atmo.Night, 0.0f,
		float(has_terrain ? td.TacPixelX : 0), float(has_terrain ? td.TacPixelY : 0), 0.0f, 0.0f,
	};
	GpuMesh_Submit_Fps(view_scene, fps_mesh_u, has_terrain ? td.TactW : frame_w, has_terrain ? td.TactH : frame_h);

	// 4. World-space FX billboards & energy beam ribbons.
	Submit_Fx(v_scene, state, atmo, time_sec);

	// 5. Copy finished FPS scene into RT_SCENE with alpha=0 so FXAA/SMAA + CAS anti-alias the full frame.
	bgfx::FrameBufferHandle const dst_fb = { scene_fb };
	bgfx::ProgramHandle const copy_prog = { copy_prog_idx };
	bgfx::UniformHandle const copy_samp = { copy_sampler_idx };
	if (!bgfx::isValid(dst_fb) || !bgfx::isValid(copy_prog) || !bgfx::isValid(copy_samp)) {
		return false;
	}

	float ortho[16];
	bx::mtxOrtho(ortho, 0.0f, float(frame_w), float(frame_h), 0.0f, -1.0f, 1.0f, 0.0f, bgfx::getCaps()->homogeneousDepth);
	bgfx::setViewFrameBuffer(v_copy, dst_fb);
	bgfx::setViewRect(v_copy, 0, 0, uint16_t(frame_w), uint16_t(frame_h));
	bgfx::setViewClear(v_copy, BGFX_CLEAR_NONE);
	bgfx::setViewTransform(v_copy, nullptr, ortho);
	bgfx::setViewMode(v_copy, bgfx::ViewMode::Sequential);

	if (TransientBuf::Avail_Vertices(6, _CopyLayout) >= 6) {
		bool const flipv = bgfx::getCaps()->originBottomLeft;
		float const vt = flipv ? 1.0f : 0.0f;
		float const vb = flipv ? 0.0f : 1.0f;
		float const fw = float(frame_w);
		float const fh = float(frame_h);
		uint32_t const rgb_alpha0 = 0x00FFFFFFu;	// Alpha = 0 marks world pixels for VIEW_AA_* FXAA/SMAA + CAS.

		bgfx::TransientVertexBuffer tvb;
		bgfx::allocTransientVertexBuffer(&tvb, 6, _CopyLayout);
		FpsCopyVert * cv = reinterpret_cast<FpsCopyVert *>(tvb.data);
		cv[0] = { 0.0f, 0.0f, 0.0f, vt, rgb_alpha0 };
		cv[1] = { fw,   0.0f, 1.0f, vt, rgb_alpha0 };
		cv[2] = { fw,   fh,   1.0f, vb, rgb_alpha0 };
		cv[3] = { 0.0f, 0.0f, 0.0f, vt, rgb_alpha0 };
		cv[4] = { fw,   fh,   1.0f, vb, rgb_alpha0 };
		cv[5] = { 0.0f, fh,   0.0f, vb, rgb_alpha0 };

		bgfx::setVertexBuffer(0, &tvb);
		bgfx::setTexture(0, copy_samp, _FpsColorTex, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT);
		bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
		bgfx::submit(v_copy, copy_prog);
	}
	return true;
}


void GpuFps_Shutdown(void)
{
	_Billboards.clear();
	_Beams.clear();
	_FxVerts.clear();
	_FxIndices.clear();
	Free_Fps_Fb();
	Release_Handle(_TerrVb);
	Release_Handle(_TerrIb);
	Release_Handle(_FxVb);
	Release_Handle(_FxIb);
	Release_Handle(_Dummy2DTex);
	Release_Handle(_DummyArrayTex);
	Release_Handle(_SkyProg);
	Release_Handle(_TerrProg);
	Release_Handle(_FxProg);
	Release_Handle(_USky);
	Release_Handle(_UTerr);
	Release_Handle(_UFx);
	Release_Handle(_SSheetCol);
	Release_Handle(_SHdTile);
	Release_Handle(_STileAtlas);
	Release_Handle(_SPalLut);
	Release_Handle(_SWaterField);
	Release_Handle(_SSunOcc);
	Release_Handle(_SLatWide);
	_Ready = false;
	_Failed = false;
}
