/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "gpushell.h"

#include "dbgprint.h"
#include "gpupost.h"
#include "hudanimcameo.h"
#include "transientbuf.h"
#include "zstdfile.h"

#include <bgfx/bgfx.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

// A checkout whose generated shader headers predate the holotable still builds: GpuShell_Init then reports false
// and the flat menu is used, instead of a missing include breaking the build.
#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE \
	&& __has_include(<dxbc/fs_holoshell.sc.bin.h>) && __has_include(<dxbc/fs_shell_layer.sc.bin.h>)
#define OPENTS_GPU_SHELL_SHADERS 1
#else
#define OPENTS_GPU_SHELL_SHADERS 0
#endif

#if OPENTS_GPU_SHELL_SHADERS
#include "dxbc/vs_glow.sc.bin.h"
#include "dxil/vs_glow.sc.bin.h"
#include "spirv/vs_glow.sc.bin.h"
#include "dxbc/fs_weather.sc.bin.h"
#include "dxil/fs_weather.sc.bin.h"
#include "spirv/fs_weather.sc.bin.h"
#include "dxbc/fs_holoshell.sc.bin.h"
#include "dxil/fs_holoshell.sc.bin.h"
#include "spirv/fs_holoshell.sc.bin.h"
#include "dxbc/fs_shell_layer.sc.bin.h"
#include "dxil/fs_shell_layer.sc.bin.h"
#include "spirv/fs_shell_layer.sc.bin.h"
#if __has_include(<dxbc/fs_shell_glass.sc.bin.h>) && __has_include(<dxil/fs_shell_glass.sc.bin.h>) && __has_include(<spirv/fs_shell_glass.sc.bin.h>)
#define OPENTS_GPU_GLASS 1
#include "dxbc/fs_shell_glass.sc.bin.h"
#include "dxil/fs_shell_glass.sc.bin.h"
#include "spirv/fs_shell_glass.sc.bin.h"
#endif
#endif

namespace {

struct Vertex {
	float X, Y;
	float U0, V0;
	float T0, T1, T2, T3;
	float R, G, B, A;
};

// What a layer's texture holds: premultiplied BGRA8, a 16-bit video frame (B5G6R5), or an NV12 video frame
// (Tex the luma as R8, Uv the Cb Cr pairs as RG8 at half size).
enum LayerKind {
	LAYER_BGRA,
	LAYER_565,
	LAYER_NV12
};

struct LayerTex {
	bgfx::TextureHandle Tex = BGFX_INVALID_HANDLE;
	bgfx::TextureHandle Uv = BGFX_INVALID_HANDLE;
	int Width = 0;
	int Height = 0;
	int Kind = LAYER_BGRA;
	bool Bt709 = true;
	bool Full = false;
	bool Mipped = false;
};

bool _Initialized = false;
bool _Ready = false;
bool _Armed = false;
unsigned _Generation = 0;
bgfx::VertexLayout _Layout;
bgfx::ProgramHandle _DomeProg = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _LayerProg = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _GlassProg = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _GlassBounds = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _IndicatorProg = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _IndicatorDepth = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _IndicatorTransform = BGFX_INVALID_HANDLE;

enum {
	U_FRAME, U_TIME, U_DOME, U_CLIP, U_APEX, U_INV0, U_INV1, U_INV2, U_GROUND, U_PAGE, U_LATTICE,
	U_GROUND_IN, U_GROUND_OUT, U_RULE, U_PULSE_COL, U_DRIFT, U_BLUR, U_STREAK, U_STUDIO, U_STUDIO2,
	U_CAMP_BOX, U_CAMP_PARAMS, U_COUNT
};
char const * const UNIFORM_NAMES[U_COUNT] = {
	"u_hsFrame", "u_hsTime", "u_hsDome", "u_hsClip", "u_hsApex", "u_hsInv0", "u_hsInv1", "u_hsInv2", "u_hsGround",
	"u_hsPage", "u_hsLattice", "u_hsGroundIn", "u_hsGroundOut", "u_hsRule", "u_hsPulseCol", "u_hsDrift", "u_hsBlur", "u_hsStreak",
	"u_hsStudio", "u_hsStudio2", "u_hsCampBox", "u_hsCampParams"
};
bgfx::UniformHandle _Uniforms[U_COUNT];
bgfx::UniformHandle _PulseUniform = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _PulseAlphaUniform = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _BaseSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _IdsSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _StateSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _CoronaSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SatSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _CampSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _CampIdSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _LayerSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _UvSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _LayerInfoUniform = BGFX_INVALID_HANDLE;

struct CameoAtlasTex {
	bgfx::TextureHandle Tex = BGFX_INVALID_HANDLE;
	HudAnimCameo::DdsMeta Meta;
	uint64_t LastUsed = 0;
};

struct HudCameoSlot {
	bool Active = false;
	std::string Stem;
	int X = 0, Y = 0, W = 0, H = 0;
	HoloAnim::Panel Crop;
	bool Animate = false;
	uint64_t AnimStartMs = 0;
	bgfx::TextureHandle OverlayTex = BGFX_INVALID_HANDLE;
	int OverlayTexW = 0, OverlayTexH = 0;
	int OverlayW = 0, OverlayH = 0;
};

std::unordered_map<std::string, CameoAtlasTex> _CameoAtlases;
size_t _CameoAtlasBytes = 0;
uint64_t _CameoClockSeq = 0;
HudCameoSlot _HudCameoSlots[GPUSHELL_HUD_CAMEO_SLOTS];
bool _HudCameosVisible = false;
std::chrono::steady_clock::time_point _HudCameoEpoch = std::chrono::steady_clock::now();

LayerTex _Layers[HOLO_LAYER_COUNT];
bgfx::TextureHandle _BaseTex = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _IdsTex = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _StateTex = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _CoronaTex = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _SatTex = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _CampTex = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _CampIdTex = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _WhiteTex = BGFX_INVALID_HANDLE;

std::vector<uint32_t> _Base;
int _BaseW = 0;
int _BaseH = 0;
std::vector<uint16_t> _Ids;
int _IdsW = 0;
int _IdsH = 0;
std::vector<uint32_t> _Sat;
int _SatW = 0;
int _SatH = 0;
std::vector<uint32_t> _Camp;
std::vector<uint16_t> _CampIds;
int _CampW = 0;
int _CampH = 0;
uint8_t _State[GPUSHELL_STATE_TEXELS * 4] = {};
uint8_t _Corona[180] = {};

HoloFrameType _Frame;

// The hand-over copy (brief 2.10). Kept apart from the layers: it outlives GpuShell_Release, because
// the exit fade runs after the menu has let go of its layers.
bool _CaptureWanted = false;
uint32_t _CaptureFrame = 0;			// the frame the read-back lands in; 0: none in flight
bool _CaptureLanded = false;
bgfx::TextureHandle _CaptureTex = BGFX_INVALID_HANDLE;	// READ_BACK | BLIT_DST
bgfx::TextureHandle _ExitTex = BGFX_INVALID_HANDLE;		// BLIT_DST, sampled by the exit fade
int _CaptureW = 0;
int _CaptureH = 0;
std::vector<uint32_t> _CapturePixels;
bool _ExitValid = false;
bool _IngameModalActive = false;
std::chrono::steady_clock::time_point _ModalStart;
struct ModalTransition {
	ModalLayoutType Current;
	ModalLayoutType Previous;
	HoloAnim::Navigation Motion = HoloAnim::Navigation::None;
	HoloAnim::Panel Next{0, 0, 0, 0};
	bool Closing = false;
	bool Parent = false;
};
ModalTransition _Modal;
bool _HudSuperActive = false;
int _HudSuperX = 0, _HudSuperY = 0, _HudSuperW = 0, _HudSuperH = 0;
bgfx::TextureHandle _CoverTex = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _BackdropTex = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _LiveTex = BGFX_INVALID_HANDLE;
int _CoverW = 0;
int _CoverH = 0;
bool _CoverWanted = false;
bool _CoverReady = false;
bool _LiveReady = false;
bool _CoverPage = false;
bool _LivePage = false;
std::chrono::steady_clock::time_point _ExitStart;
double _ExitLength = 0.0;

#if OPENTS_GPU_SHELL_SHADERS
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
	if (data == nullptr || size == 0) return BGFX_INVALID_HANDLE;
	return(bgfx::createShader(bgfx::makeRef(data, size)));
}


bgfx::ProgramHandle Make_Program(bgfx::ShaderHandle vs, bgfx::ShaderHandle fs)
{
	if (bgfx::isValid(vs) && bgfx::isValid(fs)) {
		return(bgfx::createProgram(vs, fs, true));
	}
	if (bgfx::isValid(vs)) bgfx::destroy(vs);
	if (bgfx::isValid(fs)) bgfx::destroy(fs);
	return BGFX_INVALID_HANDLE;
}
#endif


template<typename H>
void Destroy(H & handle)
{
	if (bgfx::isValid(handle)) {
		bgfx::destroy(handle);
		handle = BGFX_INVALID_HANDLE;
	}
}


void Destroy_Layer(LayerTex & layer)
{
	Destroy(layer.Tex);
	Destroy(layer.Uv);
	layer.Width = layer.Height = 0;
	layer.Kind = LAYER_BGRA;
	layer.Mipped = false;
}


void Destroy_Cameo_Resources(void)
{
	for (auto & kv : _CameoAtlases) {
		Destroy(kv.second.Tex);
	}
	_CameoAtlases.clear();
	_CameoAtlasBytes = 0;
	for (HudCameoSlot & s : _HudCameoSlots) {
		Destroy(s.OverlayTex);
		s.Active = false;
		s.Animate = false;
		s.AnimStartMs = 0;
		s.Stem.clear();
		s.OverlayTexW = s.OverlayTexH = 0;
		s.OverlayW = s.OverlayH = 0;
	}
	_HudCameosVisible = false;
}


void Destroy_Textures(void)
{
	_HudSuperActive = false;
	_IngameModalActive = false;
	_Modal = {};
	for (LayerTex & layer : _Layers) {
		Destroy_Layer(layer);
	}
	Destroy_Cameo_Resources();
	Destroy(_BaseTex);
	Destroy(_IdsTex);
	Destroy(_StateTex);
	Destroy(_CoronaTex);
	Destroy(_SatTex);
	Destroy(_CampTex);
	Destroy(_CampIdTex);
	Destroy(_WhiteTex);
}


static std::vector<uint32_t> Build_Mips_BGRA8_Ptr(uint32_t const * base, int w, int h)
{
	std::vector<uint32_t> out;
	size_t total = 0;
	int mw = w, mh = h;
	for (;;) {
		total += (size_t)mw * (size_t)mh;
		if (mw == 1 && mh == 1) break;
		mw = std::max(1, mw >> 1);
		mh = std::max(1, mh >> 1);
	}
	out.reserve(total);
	out.insert(out.end(), base, base + (size_t)w * (size_t)h);
	size_t prev_off = 0;
	int pw = w, ph = h;
	while (pw > 1 || ph > 1) {
		int const nw = std::max(1, pw >> 1);
		int const nh = std::max(1, ph >> 1);
		size_t const cur_off = out.size();
		out.resize(cur_off + (size_t)nw * (size_t)nh);
		uint32_t const * src = out.data() + prev_off;
		uint32_t * dst = out.data() + cur_off;
		for (int y = 0; y < nh; y++) {
			int const y0 = std::min(ph - 1, y * 2);
			int const y1 = std::min(ph - 1, y0 + 1);
			for (int x = 0; x < nw; x++) {
				int const x0 = std::min(pw - 1, x * 2);
				int const x1 = std::min(pw - 1, x0 + 1);
				uint32_t const p00 = src[(size_t)y0 * pw + x0];
				uint32_t const p10 = src[(size_t)y0 * pw + x1];
				uint32_t const p01 = src[(size_t)y1 * pw + x0];
				uint32_t const p11 = src[(size_t)y1 * pw + x1];
				uint32_t acc = 0;
				for (int shift = 0; shift <= 24; shift += 8) {
					unsigned const sum = ((p00 >> shift) & 255u) + ((p10 >> shift) & 255u) + ((p01 >> shift) & 255u) + ((p11 >> shift) & 255u) + 2u;
					acc |= (sum >> 2) << shift;
				}
				dst[(size_t)y * nw + x] = acc;
			}
		}
		prev_off = cur_off;
		pw = nw;
		ph = nh;
	}
	return(out);
}


static std::vector<uint32_t> Build_Mips_BGRA8(std::vector<uint32_t> const & base, int w, int h)
{
	return(Build_Mips_BGRA8_Ptr(base.data(), w, h));
}

void Upload_Sat(void)
{
	Destroy(_SatTex);
	if (_Sat.empty() || _SatW <= 0 || _SatH <= 0) return;
	bool const pot = (_SatW & (_SatW - 1)) == 0 && (_SatH & (_SatH - 1)) == 0;
	if (pot) {
		std::vector<uint32_t> mips = Build_Mips_BGRA8(_Sat, _SatW, _SatH);
		_SatTex = bgfx::createTexture2D((uint16_t)_SatW, (uint16_t)_SatH, true, 1, bgfx::TextureFormat::BGRA8,
			BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_MIN_ANISOTROPIC | BGFX_SAMPLER_MAG_ANISOTROPIC, bgfx::copy(mips.data(), (uint32_t)(mips.size() * 4)));
	} else {
		_SatTex = bgfx::createTexture2D((uint16_t)_SatW, (uint16_t)_SatH, false, 1, bgfx::TextureFormat::BGRA8,
			BGFX_SAMPLER_V_CLAMP, bgfx::copy(_Sat.data(), (uint32_t)(_Sat.size() * 4)));
	}
}


void Upload_Base(void)
{
	Destroy(_BaseTex);
	if (_Base.empty()) return;
	// 0xAARRGGBB little-endian is BGRA8 in memory.
	bool const pot = (_BaseW & (_BaseW - 1)) == 0 && (_BaseH & (_BaseH - 1)) == 0;
	if (pot) {
		std::vector<uint32_t> mips = Build_Mips_BGRA8(_Base, _BaseW, _BaseH);
		_BaseTex = bgfx::createTexture2D((uint16_t)_BaseW, (uint16_t)_BaseH, true, 1, bgfx::TextureFormat::BGRA8,
			BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_MIN_ANISOTROPIC | BGFX_SAMPLER_MAG_ANISOTROPIC, bgfx::copy(mips.data(), (uint32_t)(mips.size() * 4)));
	} else {
		_BaseTex = bgfx::createTexture2D((uint16_t)_BaseW, (uint16_t)_BaseH, false, 1, bgfx::TextureFormat::BGRA8,
			BGFX_SAMPLER_V_CLAMP, bgfx::copy(_Base.data(), (uint32_t)(_Base.size() * 4)));
	}
}


void Upload_Ids(void)
{
	Destroy(_IdsTex);
	if (_Ids.empty()) return;
	// Little-endian uint16 is RG8 with the low byte in R.
	_IdsTex = bgfx::createTexture2D((uint16_t)_IdsW, (uint16_t)_IdsH, false, 1, bgfx::TextureFormat::RG8,
		BGFX_SAMPLER_POINT | BGFX_SAMPLER_V_CLAMP, bgfx::copy(_Ids.data(), (uint32_t)(_Ids.size() * 2)));
}


void Upload_State(void)
{
	if (!bgfx::isValid(_StateTex)) {
		_StateTex = bgfx::createTexture2D(GPUSHELL_STATE_TEXELS, 1, false, 1, bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP);
	}
	bgfx::updateTexture2D(_StateTex, 0, 0, 0, 0, GPUSHELL_STATE_TEXELS, 1, bgfx::copy(_State, sizeof(_State)));
}


void Upload_Corona(void)
{
	if (!bgfx::isValid(_CoronaTex)) {
		_CoronaTex = bgfx::createTexture2D(180, 1, false, 1, bgfx::TextureFormat::R8, BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP);
	}
	bgfx::updateTexture2D(_CoronaTex, 0, 0, 0, 0, 180, 1, bgfx::copy(_Corona, sizeof(_Corona)));
}


void Upload_Campaign(void)
{
	Destroy(_CampTex);
	Destroy(_CampIdTex);
	if (_Camp.empty() || _CampIds.empty() || _CampW <= 0 || _CampH <= 0) return;
	_CampTex = bgfx::createTexture2D((uint16_t)_CampW, (uint16_t)_CampH, false, 1, bgfx::TextureFormat::BGRA8,
		BGFX_SAMPLER_UVW_CLAMP, bgfx::copy(_Camp.data(), (uint32_t)(_Camp.size() * 4)));
	_CampIdTex = bgfx::createTexture2D((uint16_t)_CampW, (uint16_t)_CampH, false, 1, bgfx::TextureFormat::RG8,
		BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP, bgfx::copy(_CampIds.data(), (uint32_t)(_CampIds.size() * 2)));
}


void Restore_Globe(void)
{
	Upload_Base();
	Upload_Ids();
	Upload_State();
	Upload_Corona();
	Upload_Sat();
	Upload_Campaign();
	uint32_t const white = 0xFFFFFFFFu;
	_WhiteTex = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::BGRA8, BGFX_SAMPLER_POINT, bgfx::copy(&white, 4));
}


void Set_Vec(int index, float x, float y, float z, float w)
{
	float const v[4] = {x, y, z, w};
	bgfx::setUniform(_Uniforms[index], v);
}


void Set_Rgb(int index, uint32_t rgb, float w)
{
	Set_Vec(index, ((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f, (rgb & 0xFF) / 255.0f, w);
}


bool Quad(Vertex const (&quad)[4])
{
	if (TransientBuf::Avail_Vertices(4, _Layout) < 4 || TransientBuf::Avail_Indices(6) < 6) return(false);
	bgfx::TransientVertexBuffer tvb;
	bgfx::TransientIndexBuffer tib;
	bgfx::allocTransientVertexBuffer(&tvb, 4, _Layout);
	bgfx::allocTransientIndexBuffer(&tib, 6);
	std::memcpy(tvb.data, quad, sizeof(quad));
	uint16_t * indices = reinterpret_cast<uint16_t *>(tib.data);
	uint16_t const order[6] = {0, 1, 2, 0, 2, 3};
	std::memcpy(indices, order, sizeof(order));
	bgfx::setVertexBuffer(0, &tvb);
	bgfx::setIndexBuffer(&tib);
	return(true);
}


bool Quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, float t0, float t1,
	float r, float g, float b, float a)
{
	Vertex const quad[4] = {
		{x0, y0, u0, v0, t0, t1, 0, 0, r, g, b, a},
		{x1, y0, u1, v0, t0, t1, 0, 0, r, g, b, a},
		{x1, y1, u1, v1, t0, t1, 0, 0, r, g, b, a},
		{x0, y1, u0, v1, t0, t1, 0, 0, r, g, b, a},
	};
	return(Quad(quad));
}

} // namespace


bool GpuShell_Init(void)
{
	if (_Initialized) return(_Ready);
	_Initialized = true;
	for (bgfx::UniformHandle & u : _Uniforms) u = BGFX_INVALID_HANDLE;

#if OPENTS_GPU_SHELL_SHADERS
	_Layout.begin()
		.add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord1, 4, bgfx::AttribType::Float)
		.add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Float)
		.end();

	auto vs = [] {
		return(Load_Shader(vs_glow_dxbc, sizeof(vs_glow_dxbc), vs_glow_dxil, sizeof(vs_glow_dxil), vs_glow_spv, sizeof(vs_glow_spv)));
	};
	_DomeProg = Make_Program(vs(), Load_Shader(fs_holoshell_dxbc, sizeof(fs_holoshell_dxbc), fs_holoshell_dxil, sizeof(fs_holoshell_dxil),
		fs_holoshell_spv, sizeof(fs_holoshell_spv)));
	_LayerProg = Make_Program(vs(), Load_Shader(fs_shell_layer_dxbc, sizeof(fs_shell_layer_dxbc), fs_shell_layer_dxil, sizeof(fs_shell_layer_dxil),
		fs_shell_layer_spv, sizeof(fs_shell_layer_spv)));

	if (bgfx::isValid(_DomeProg) && bgfx::isValid(_LayerProg)) {
		for (int i = 0; i < U_COUNT; i++) {
			_Uniforms[i] = bgfx::createUniform(UNIFORM_NAMES[i], bgfx::UniformType::Vec4);
		}
		_PulseUniform = bgfx::createUniform("u_hsPulse", bgfx::UniformType::Vec4, HOLO_MAX_PULSES);
		_PulseAlphaUniform = bgfx::createUniform("u_hsPulseA", bgfx::UniformType::Vec4, 2);
		_BaseSampler = bgfx::createUniform("s_hsBase", bgfx::UniformType::Sampler);
		_IdsSampler = bgfx::createUniform("s_hsIds", bgfx::UniformType::Sampler);
		_StateSampler = bgfx::createUniform("s_hsState", bgfx::UniformType::Sampler);
		_CoronaSampler = bgfx::createUniform("s_hsCorona", bgfx::UniformType::Sampler);
		_SatSampler = bgfx::createUniform("s_hsSat", bgfx::UniformType::Sampler);
		_CampSampler = bgfx::createUniform("s_hsCamp", bgfx::UniformType::Sampler);
		_CampIdSampler = bgfx::createUniform("s_hsCampId", bgfx::UniformType::Sampler);
		_LayerSampler = bgfx::createUniform("s_slTex", bgfx::UniformType::Sampler);
		_UvSampler = bgfx::createUniform("s_slUv", bgfx::UniformType::Sampler);
		_LayerInfoUniform = bgfx::createUniform("u_slInfo", bgfx::UniformType::Vec4);
#if defined(OPENTS_GPU_GLASS)
		_GlassProg = Make_Program(vs(), Load_Shader(fs_shell_glass_dxbc, sizeof(fs_shell_glass_dxbc), fs_shell_glass_dxil,
			sizeof(fs_shell_glass_dxil), fs_shell_glass_spv, sizeof(fs_shell_glass_spv)));
		if (bgfx::isValid(_GlassProg)) _GlassBounds = bgfx::createUniform("u_sgBounds", bgfx::UniformType::Vec4, 2);
#endif
		_IndicatorProg = Make_Program(vs(), Load_Shader(fs_weather_dxbc, sizeof(fs_weather_dxbc), fs_weather_dxil,
			sizeof(fs_weather_dxil), fs_weather_spv, sizeof(fs_weather_spv)));
		_IndicatorDepth = bgfx::createUniform("s_wxDepth", bgfx::UniformType::Sampler);
		_IndicatorTransform = bgfx::createUniform("u_wxDepth", bgfx::UniformType::Vec4);
		Restore_Globe();
		_Ready = true;
	} else {
		Destroy(_DomeProg);
		Destroy(_LayerProg);
		DebugString("Shell: the holotable programs did not load; the flat menu is used\n");
	}
#endif

	_Generation++;
	return(_Ready);
}


void GpuShell_Shutdown(void)
{
	if (!_Initialized) return;
	Destroy_Textures();
	// A device reset loses the copy; the hand-over then finds no read-back and the fade does not run.
	Destroy(_CaptureTex);
	Destroy(_ExitTex);
	Destroy(_CoverTex);
	Destroy(_BackdropTex);
	Destroy(_LiveTex);
	_CoverW = _CoverH = 0;
	_CoverWanted = false;
	_CoverReady = false;
	_CaptureWanted = false;
	_CaptureFrame = 0;
	_CaptureLanded = false;
	_ExitValid = false;
	Destroy(_DomeProg);
	Destroy(_LayerProg);
	for (bgfx::UniformHandle & u : _Uniforms) Destroy(u);
	Destroy(_PulseUniform);
	Destroy(_PulseAlphaUniform);
	Destroy(_BaseSampler);
	Destroy(_IdsSampler);
	Destroy(_StateSampler);
	Destroy(_CoronaSampler);
	Destroy(_SatSampler);
	Destroy(_CampSampler);
	Destroy(_CampIdSampler);
	Destroy(_LayerSampler);
	Destroy(_UvSampler);
	Destroy(_LayerInfoUniform);
	Destroy(_GlassProg);
	Destroy(_GlassBounds);
	Destroy(_IndicatorProg);
	Destroy(_IndicatorDepth);
	Destroy(_IndicatorTransform);
	_Initialized = false;
	_Ready = false;
	_Armed = false;
}


bool GpuShell_Ready(void)
{
	return(_Ready);
}


unsigned GpuShell_Generation(void)
{
	return(_Generation);
}


void GpuShell_Set_Frame(HoloFrameType const & frame)
{
	_Frame = frame;
	_Frame.DrawCount = std::clamp(frame.DrawCount, 0, HOLO_MAX_DRAWS);
	_Frame.PulseCount = std::clamp(frame.PulseCount, 0, HOLO_MAX_PULSES);
}


void GpuShell_Arm(bool armed)
{
	_Armed = armed;
}


void GpuShell_Upload(int layer, uint32_t const * pixels, int width, int height)
{
	if (!_Ready || layer < 0 || layer >= HOLO_LAYER_COUNT || pixels == nullptr || width <= 0 || height <= 0) return;
	LayerTex & l = _Layers[layer];
	if (!bgfx::isValid(l.Tex) || l.Width != width || l.Height != height || l.Kind != LAYER_BGRA || l.Mipped) {
		Destroy_Layer(l);
		l.Tex = bgfx::createTexture2D((uint16_t)width, (uint16_t)height, false, 1, bgfx::TextureFormat::BGRA8, BGFX_SAMPLER_UVW_CLAMP);
		l.Width = width;
		l.Height = height;
		l.Kind = LAYER_BGRA;
		l.Mipped = false;
	}
	bgfx::updateTexture2D(l.Tex, 0, 0, 0, 0, (uint16_t)width, (uint16_t)height, bgfx::copy(pixels, (uint32_t)width * height * 4));
}


void GpuShell_Upload_Mipped(int layer, uint32_t const * pixels, int width, int height)
{
	if (!_Ready || layer < 0 || layer >= HOLO_LAYER_COUNT || pixels == nullptr || width <= 0 || height <= 0) return;
	bool const pot = (width & (width - 1)) == 0 && (height & (height - 1)) == 0;
	if (!pot) {
		GpuShell_Upload(layer, pixels, width, height);
		return;
	}
	std::vector<uint32_t> mips = Build_Mips_BGRA8_Ptr(pixels, width, height);
	LayerTex & l = _Layers[layer];
	if (!bgfx::isValid(l.Tex) || l.Width != width || l.Height != height || l.Kind != LAYER_BGRA || !l.Mipped) {
		Destroy_Layer(l);
		l.Tex = bgfx::createTexture2D((uint16_t)width, (uint16_t)height, true, 1, bgfx::TextureFormat::BGRA8,
			BGFX_SAMPLER_UVW_CLAMP | BGFX_SAMPLER_MIN_ANISOTROPIC,
			bgfx::copy(mips.data(), (uint32_t)(mips.size() * 4)));
		l.Width = width;
		l.Height = height;
		l.Kind = LAYER_BGRA;
		l.Mipped = true;
		return;
	}
	size_t off = 0;
	int mw = width, mh = height;
	uint8_t mip = 0;
	for (;;) {
		uint32_t const bytes = (uint32_t)((size_t)mw * (size_t)mh * 4u);
		bgfx::updateTexture2D(l.Tex, 0, mip, 0, 0, (uint16_t)mw, (uint16_t)mh, bgfx::copy(mips.data() + off, bytes));
		off += (size_t)mw * (size_t)mh;
		if (mw == 1 && mh == 1) break;
		mw = std::max(1, mw >> 1);
		mh = std::max(1, mh >> 1);
		mip++;
	}
}


void GpuShell_Upload_16(int layer, uint16_t const * pixels, int pitch, int width, int height, bool rgb555)
{
	if (!_Ready || layer < 0 || layer >= HOLO_LAYER_COUNT || pixels == nullptr || width <= 0 || height <= 0 || pitch < width) return;
	// bgfx names packed formats from their low bits up: its B5G6R5 is the 565 layout the game draws in.
	bool const native = !rgb555 && (bgfx::getCaps()->formats[bgfx::TextureFormat::B5G6R5] & BGFX_CAPS_FORMAT_TEXTURE_2D) != 0;
	if (!native) {
		static std::vector<uint32_t> _convert;
		_convert.resize((size_t)width * height);
		for (int y = 0; y < height; y++) {
			uint16_t const * row = pixels + (size_t)y * pitch;
			uint32_t * out = _convert.data() + (size_t)y * width;
			for (int x = 0; x < width; x++) {
				unsigned const p = row[x];
				unsigned r, g, b;
				if (rgb555) {
					r = (p >> 10) & 0x1F; g = ((p >> 5) & 0x1F) << 1; b = p & 0x1F;
				} else {
					r = (p >> 11) & 0x1F; g = (p >> 5) & 0x3F; b = p & 0x1F;
				}
				out[x] = 0xFF000000u | ((r * 255 / 31) << 16) | ((g * 255 / 63) << 8) | (b * 255 / 31);
			}
		}
		GpuShell_Upload(layer, _convert.data(), width, height);
		return;
	}
	LayerTex & l = _Layers[layer];
	if (!bgfx::isValid(l.Tex) || l.Width != width || l.Height != height || l.Kind != LAYER_565) {
		Destroy_Layer(l);
		l.Tex = bgfx::createTexture2D((uint16_t)width, (uint16_t)height, false, 1, bgfx::TextureFormat::B5G6R5, BGFX_SAMPLER_UVW_CLAMP);
		l.Width = width;
		l.Height = height;
		l.Kind = LAYER_565;
	}
	bgfx::Memory const * mem = bgfx::alloc((uint32_t)width * height * 2);
	for (int y = 0; y < height; y++) {
		std::memcpy(mem->data + (size_t)y * width * 2, pixels + (size_t)y * pitch, (size_t)width * 2);
	}
	bgfx::updateTexture2D(l.Tex, 0, 0, 0, 0, (uint16_t)width, (uint16_t)height, mem);
}


void GpuShell_Upload_Nv12(int layer, uint8_t const * planes, int width, int height, bool bt709, bool fullrange)
{
	if (!_Ready || layer < 0 || layer >= HOLO_LAYER_COUNT || planes == nullptr || width < 2 || height < 2 || (width & 1) || (height & 1)) return;
	LayerTex & l = _Layers[layer];
	if (!bgfx::isValid(l.Tex) || !bgfx::isValid(l.Uv) || l.Width != width || l.Height != height || l.Kind != LAYER_NV12) {
		Destroy_Layer(l);
		l.Tex = bgfx::createTexture2D((uint16_t)width, (uint16_t)height, false, 1, bgfx::TextureFormat::R8, BGFX_SAMPLER_UVW_CLAMP);
		l.Uv = bgfx::createTexture2D((uint16_t)(width / 2), (uint16_t)(height / 2), false, 1, bgfx::TextureFormat::RG8, BGFX_SAMPLER_UVW_CLAMP);
		l.Width = width;
		l.Height = height;
		l.Kind = LAYER_NV12;
		if (!bgfx::isValid(l.Tex) || !bgfx::isValid(l.Uv)) {
			Destroy_Layer(l);
			return;
		}
	}
	l.Bt709 = bt709;
	l.Full = fullrange;
	size_t const luma = (size_t)width * height;
	bgfx::updateTexture2D(l.Tex, 0, 0, 0, 0, (uint16_t)width, (uint16_t)height, bgfx::copy(planes, (uint32_t)luma));
	bgfx::updateTexture2D(l.Uv, 0, 0, 0, 0, (uint16_t)(width / 2), (uint16_t)(height / 2), bgfx::copy(planes + luma, (uint32_t)(luma / 2)));
}


bool GpuShell_Layer_Size(int layer, int * width, int * height)
{
	if (layer < 0 || layer >= HOLO_LAYER_COUNT || !bgfx::isValid(_Layers[layer].Tex)) return(false);
	*width = _Layers[layer].Width;
	*height = _Layers[layer].Height;
	return(true);
}


void GpuShell_Upload_Rect(int layer, uint32_t const * pixels, int stride, int x, int y, int width, int height)
{
	if (!_Ready || layer < 0 || layer >= HOLO_LAYER_COUNT || pixels == nullptr) return;
	LayerTex & l = _Layers[layer];
	if (!bgfx::isValid(l.Tex)) return;
	x = std::max(x, 0);
	y = std::max(y, 0);
	width = std::min(width, l.Width - x);
	height = std::min(height, l.Height - y);
	if (width <= 0 || height <= 0) return;
	bgfx::Memory const * mem = bgfx::alloc((uint32_t)width * height * 4);
	for (int row = 0; row < height; row++) {
		std::memcpy(mem->data + (size_t)row * width * 4, pixels + (size_t)(y + row) * stride + x, (size_t)width * 4);
	}
	bgfx::updateTexture2D(l.Tex, 0, 0, (uint16_t)x, (uint16_t)y, (uint16_t)width, (uint16_t)height, mem);
}


bool GpuShell_Has_Layer(int layer)
{
	return(layer >= 0 && layer < HOLO_LAYER_COUNT && bgfx::isValid(_Layers[layer].Tex));
}


void GpuShell_Drop_Layer(int layer)
{
	if (layer < 0 || layer >= HOLO_LAYER_COUNT) return;
	Destroy_Layer(_Layers[layer]);
}


void GpuShell_Set_Base(uint32_t const * rgba, int width, int height)
{
	_Base.assign(rgba, rgba + (size_t)width * height);
	_BaseW = width;
	_BaseH = height;
	if (_Ready) Upload_Base();
}


void GpuShell_Set_Ids(uint16_t const * ids, int width, int height)
{
	_Ids.assign(ids, ids + (size_t)width * height);
	_IdsW = width;
	_IdsH = height;
	if (_Ready) Upload_Ids();
}


bool GpuShell_Has_Base(void)
{
	return(bgfx::isValid(_BaseTex) && bgfx::isValid(_IdsTex));
}


void GpuShell_Set_State(uint8_t const rgba[GPUSHELL_STATE_TEXELS * 4])
{
	if (std::memcmp(_State, rgba, sizeof(_State)) == 0 && bgfx::isValid(_StateTex)) return;
	std::memcpy(_State, rgba, sizeof(_State));
	if (_Ready) Upload_State();
}


void GpuShell_Set_Corona(float const energy[180])
{
	for (int i = 0; i < 180; i++) {
		_Corona[i] = (uint8_t)std::clamp((int)std::lround(energy[i] * 255.0f), 0, 255);
	}
	if (_Ready) Upload_Corona();
}


void GpuShell_Set_Sat(uint32_t const * rgba, int width, int height)
{
	if (rgba == nullptr || width <= 0 || height <= 0) {
		_Sat.clear();
		_Sat.shrink_to_fit();
		_SatW = _SatH = 0;
		Destroy(_SatTex);
		return;
	}
	_Sat.assign(rgba, rgba + (size_t)width * height);
	_SatW = width;
	_SatH = height;
	if (_Ready) Upload_Sat();
}


bool GpuShell_Has_Sat(void)
{
	return(bgfx::isValid(_SatTex));
}


void GpuShell_Set_Campaign(uint32_t const * rgba, uint16_t const * ids, int width, int height)
{
	if (rgba == nullptr || ids == nullptr || width <= 0 || height <= 0) {
		GpuShell_Clear_Campaign();
		return;
	}
	size_t const count = (size_t)width * (size_t)height;
	_Camp.assign(rgba, rgba + count);
	_CampIds.assign(ids, ids + count);
	_CampW = width;
	_CampH = height;
	if (_Ready) Upload_Campaign();
}


void GpuShell_Clear_Campaign(void)
{
	_Camp.clear();
	_Camp.shrink_to_fit();
	_CampIds.clear();
	_CampIds.shrink_to_fit();
	_CampW = _CampH = 0;
	Destroy(_CampTex);
	Destroy(_CampIdTex);
}


bool GpuShell_Has_Campaign(void)
{
	return(bgfx::isValid(_CampTex) && bgfx::isValid(_CampIdTex));
}


void GpuShell_Release(void)
{
	_Frame = HoloFrameType();
	_Base.clear();
	_Base.shrink_to_fit();
	_Ids.clear();
	_Ids.shrink_to_fit();
	_Sat.clear();
	_Sat.shrink_to_fit();
	_Camp.clear();
	_Camp.shrink_to_fit();
	_CampIds.clear();
	_CampIds.shrink_to_fit();
	_BaseW = _BaseH = _IdsW = _IdsH = _SatW = _SatH = _CampW = _CampH = 0;
	Destroy(_CoverTex);
	Destroy(_BackdropTex);
	Destroy(_LiveTex);
	_CoverW = _CoverH = 0;
	_CoverWanted = false;
	_CoverReady = false;
	if (_Ready) {
		Destroy_Textures();
		Restore_Globe();
	}
}


namespace {

// A whole-frame opaque texture at opacity (the fades); flip for a copy of a render target on a
// renderer whose targets start at the bottom.
void Submit_Cover(uint16_t view, bgfx::TextureHandle tex, float opacity, int framewidth, int frameheight, bool flip)
{
	if (!bgfx::isValid(tex) || opacity <= 0.0f) return;
	float const v0 = flip ? 1.0f : 0.0f;
	float const v1 = flip ? 0.0f : 1.0f;
	if (!Quad(0.0f, 0.0f, (float)framewidth, (float)frameheight, 0.0f, v0, 1.0f, v1, 3.0f, 0.0f, 1, 1, 1, std::min(opacity, 1.0f))) return;
	float const info[4] = {(float)framewidth, (float)frameheight, 0.0f, 0.0f};
	bgfx::setUniform(_LayerInfoUniform, info);
	bgfx::setTexture(0, _LayerSampler, tex, BGFX_SAMPLER_UVW_CLAMP);
	bgfx::setTexture(1, _UvSampler, _WhiteTex, BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP);
	bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA));
	bgfx::submit(view, _LayerProg);
}


using Panel = HoloAnim::Panel;


struct GlassPass {
	uint16_t View;
	float W, H;
	bool Flip;
	bool Vertical;
	bool Overlay = false;

	void Ground(Panel box, unsigned colour, float opacity = 1.0f, float brightness = 1.0f) const
	{
		if (box.W <= 0 || box.H <= 0 || opacity <= 0) return;
		float const a = brightness * opacity / 255.0f;
		if (!Quad(std::round(box.X * W), std::round(box.Y * H), std::round((box.X + box.W) * W), std::round((box.Y + box.H) * H),
			0, 0, 1, 1, 1, 0, ((colour >> 16) & 255) * a, ((colour >> 8) & 255) * a, (colour & 255) * a, opacity)) return;
		float const info[4] = {1, 1, 0, 0};
		bgfx::setUniform(_LayerInfoUniform, info);
		bgfx::setTexture(0, _LayerSampler, _WhiteTex);
		bgfx::setTexture(1, _UvSampler, _WhiteTex);
		bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA));
		bgfx::submit(View, _LayerProg);
	}

	void Draw(Panel box, Panel sample, bgfx::TextureHandle content, float tilt, float opacity, float brightness = 1.0f,
		Panel clip = {}) const
	{
		float const x = std::max(box.X, clip.X);
		float const y = std::max(box.Y, clip.Y);
		float const right = std::min(box.X + box.W, clip.X + clip.W);
		float const bottom = std::min(box.Y + box.H, clip.Y + clip.H);
		if (opacity <= 0 || right <= x || bottom <= y || sample.W <= 0 || sample.H <= 0) return;
		bool const page = Overlay || (content.idx == _CoverTex.idx && _CoverPage) || (content.idx == _LiveTex.idx && _LivePage);
		if (!Quad(x * W, y * H, right * W, bottom * H, x, y, right, bottom, page ? 1.0f : 0.0f, tilt, Vertical ? 1.0f : 0.0f, 1, 1, opacity)) return;
		float const rects[2][4] = {{box.X, box.Y, box.W, box.H}, {sample.X, sample.Y, sample.W, sample.H}};
		float const info[4] = {W, H, Flip && !page ? -1.0f : 1.0f, brightness};
		bgfx::setUniform(_GlassBounds, rects, 2);
		bgfx::setUniform(_LayerInfoUniform, info);
		bgfx::setTexture(0, _LayerSampler, content, BGFX_SAMPLER_UVW_CLAMP);
		bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA));
		bgfx::submit(View, _GlassProg);
	}

	void Still(Panel bounds, bgfx::TextureHandle content, float opacity = 1.0f, float brightness = 1.0f) const
	{
		// Snap to the same pixel edges as the page layer.
		float const x = std::round(bounds.X * W) / W;
		float const y = std::round(bounds.Y * H) / H;
		Panel const box = {x, y, std::round((bounds.X + bounds.W) * W) / W - x, std::round((bounds.Y + bounds.H) * H) / H - y};
		Draw(box, box, content, 0, opacity, brightness);
	}

	void Sheet(Panel box, Panel sample, bgfx::TextureHandle content, float tilt, float opacity, Panel clip = {}) const
	{
		if (box.W * W < 1 || box.H * H < 1 || sample.W <= 0 || sample.H <= 0 || opacity <= 0) return;
		Draw(box, HoloAnim::Fit(sample, box), content, tilt, opacity, 1.0f, clip);
	}

	void Group(Panel space, Panel sample, bgfx::TextureHandle content, float offset) const
	{
		Panel const box = HoloAnim::Slide(space, sample, offset, Vertical);
		Draw(box, sample, content, offset, 1, 1, space);
	}


	void Carousel(Panel box, Panel previous, Panel next, float t, float direction) const
	{
		auto card = [&](Panel sample, float offset, bgfx::TextureHandle front) {
			Panel const c = HoloAnim::Carousel(offset, Vertical);
			Panel const p = {box.X + c.X * box.W, box.Y + c.Y * box.H, c.W * box.W, c.H * box.H};
			Sheet(p, sample, front, offset, 1.0f, box);
		};
		card(previous, -direction * t, _CoverTex);
		card(next, direction * (1.0f - t), _LiveTex);
	}

	void Outside(Panel target, Panel hole, bgfx::TextureHandle content, float opacity = 1.0f) const
	{
		HoloAnim::Panels mask;
		mask.Add(hole);
		mask.Outside(target, [&](Panel p) {Still(p, content, opacity);});
	}

	void Preview(Panel compact, Panel full, bgfx::TextureHandle archive, bgfx::TextureHandle enlarged, float progress) const
	{
		// Keep the archive behind the moving image until it covers the enlarged viewport.
		Still({}, archive);
		// The two footers have different controls in the same positions.
		if (progress > 0.85f) Outside({}, full, enlarged);
		Sheet(HoloAnim::Grow(compact, full, progress), full, enlarged, 0, 1);
	}

	void Assemble(Panel target, Panel origin, HoloAnim::Panels const & parts, bgfx::TextureHandle content, float phase, unsigned fill = 0) const
	{
		float const t = HoloAnim::Travel(phase);
		if (origin.W <= 0 || origin.H <= 0) {
			origin = HoloAnim::Grow({target.X + target.W * 0.5f, target.Y + target.H * 0.5f, 0, 0}, target, 0.78f);
		}
		float const tilt = 2.4f * t * (1.0f - t);
		if (!parts.Count) {
			Sheet(HoloAnim::Grow(origin, target, t), target, content, tilt, HoloAnim::Travel(phase * 3.2f));
			return;
		}

		// The frame reaches its destination first. Each pane settles towards the edge nearest the button.
		float const open = HoloAnim::Travel(phase * 1.6f);
		Panel const frame = HoloAnim::Grow(origin, target, open);
		Panel const crop = HoloAnim::Fit(target, frame);
		auto project = [&](Panel rect) {
			return Panel{frame.X + (rect.X - crop.X) * frame.W / crop.W, frame.Y + (rect.Y - crop.Y) * frame.H / crop.H,
				rect.W * frame.W / crop.W, rect.H * frame.H / crop.H};
		};
		if (fill) Ground(frame, fill, open);
		parts.Outside(target, [&](Panel p) {Draw(project(p), p, content, 0, open, 1, frame);});
		for (int i = 0; i < parts.Count; i++) {
			Panel const p = parts.Items[i];
			Panel const box = HoloAnim::Dock(p, origin, phase);
			float const sign = p.X + p.W * 0.5f > origin.X + origin.W * 0.5f ? -1.0f : 1.0f;
			Sheet(project(box), p, content, sign * tilt, HoloAnim::Travel(phase * 2.5f), HoloAnim::Intersection(frame, project(p)));
		}
	}

	void Resize_Group(Panel a, Panel b, Panel moving, bgfx::TextureHandle previous, bgfx::TextureHandle current,
		float local, float direction) const
	{
		if (a.W > 0) Group(moving, a, previous, b.W > 0 ? -direction * local : 0);
		if (b.W > 0) Group(moving, b, current, a.W > 0 ? direction * (1.0f - local) : 0);
	}

	void Exchange(HoloAnim::Panels const & before, HoloAnim::Panels const & after, bgfx::TextureHandle previous,
		bgfx::TextureHandle current, float phase, HoloAnim::Navigation motion) const
	{
		if (!before.Count || !after.Count) return;
		float const direction = (float)HoloAnim::Direction(motion);
		if (HoloAnim::Shared_Columns(before, after)) {
			HoloAnim::Reflow(before, after, phase, motion, [&](Panel a, Panel b, Panel moving, float local) {
				Resize_Group(a, b, moving, previous, current, local, direction);
			});
			return;
		}
		// Unrelated layouts move on the same track so the two sets of panes cannot overlap.
		Panel bounds = before.Items[0];
		for (int i = 1; i < before.Count; i++) bounds = HoloAnim::Union(bounds, before.Items[i]);
		for (int i = 0; i < after.Count; i++) bounds = HoloAnim::Union(bounds, after.Items[i]);
		auto panes = [&](HoloAnim::Panels const & parts, bgfx::TextureHandle content, float offset) {
			for (int i = 0; i < parts.Count; i++) {
				Panel const p = parts.Items[i];
				Panel box = p;
				if (Vertical) box.Y += offset * bounds.H;
				else box.X += offset * bounds.W;
				Draw(box, p, content, offset, 1, 1, bounds);
			}
		};
		float const t = HoloAnim::Travel(phase);
		panes(before, previous, -direction * t);
		panes(after, current, direction * (1.0f - t));
	}
};


// Blits precede the draws in each view, so each copy excludes the layers about to be drawn.
bool Copy_Layer(bgfx::TextureHandle & tex, uint16_t view, uint16_t scene, int width, int height)
{
	if (!bgfx::isValid(tex)) {
		tex = bgfx::createTexture2D((uint16_t)width, (uint16_t)height, false, 1, bgfx::TextureFormat::BGRA8,
			BGFX_TEXTURE_BLIT_DST | BGFX_SAMPLER_UVW_CLAMP);
	}
	if (!bgfx::isValid(tex)) return false;
	bgfx::blit(view, tex, 0, 0, bgfx::TextureHandle{scene}, 0, 0, (uint16_t)width, (uint16_t)height);
	return true;
}


// Prefer the transparent page unless the control also contains video, sprites or a modal.
uint16_t Navigation_Source(HoloFrameType const & f, uint16_t scene, int width, int height, bool & page)
{
	page = false;
	if (f.Layout.Deck.W <= 0 && f.Layout.Sidebar.W <= 0) return scene;
	if (f.Motion == HoloAnim::Navigation::OpenDialog || f.Motion == HoloAnim::Navigation::CloseDialog) return scene;
	if (f.PageStart < 0 || f.PageStart >= f.DrawCount || f.Draws[f.DrawCount - 1].Layer == HOLO_MODAL) return scene;
	auto const & draw = f.Draws[f.PageStart];
	if (draw.Kind != HOLO_DRAW_TEXTURE || (draw.Layer != HOLO_PAGE_A && draw.Layer != HOLO_PAGE_B)) return scene;
	auto const & layer = _Layers[draw.Layer];
	if (!bgfx::isValid(layer.Tex) || layer.Width != width || layer.Height != height) return scene;
	page = true;
	return layer.Tex.idx;
}



void Submit_Navigation(uint16_t view, uint16_t scene, HoloFrameType const & frame, int width, int height, bool flip)
{
	using Motion = HoloAnim::Navigation;
	uint16_t const source = Navigation_Source(frame, scene, width, height, _LivePage);
	_LiveReady = Copy_Layer(_LiveTex, view, source, width, height);
	if (!_LiveReady) return;

	GlassPass const pass = {view, (float)width, (float)height, flip, HoloAnim::Vertical(frame.Motion)};
	auto area = [&](HoloRectType r) -> Panel {
		return {(frame.OffX + r.X * frame.Scale) / width, (frame.OffY + r.Y * frame.Scale) / height,
			r.W * frame.Scale / width, r.H * frame.Scale / height};
	};
	auto const & old = frame.PreviousLayout;
	auto const & now = frame.Layout;
	float const direction = (float)HoloAnim::Direction(frame.Motion);
	bool const tabs = direction != 0.0f;
	bool const popup = tabs && (old.Popup.W > 0) != (now.Popup.W > 0);
	bool const dialog = popup || frame.Motion == Motion::OpenDialog || frame.Motion == Motion::CloseDialog;
	bool const back = frame.Motion == Motion::Back || frame.Motion == Motion::CloseDialog || (popup && old.Popup.W > 0);
	bool const deck = !tabs && !dialog && old.Deck.W > 0 && now.Deck.W > 0;
	auto const & child = back ? old : now;
	auto const & parent = back ? now : old;
	auto const face = back ? _CoverTex : _LiveTex;
	auto const base = back ? _LiveTex : _CoverTex;
	float const phase = back ? frame.Cover : 1.0f - frame.Cover;
	float const t = HoloAnim::Travel(phase);

	if (tabs && old.Expanded != now.Expanded) {
		// Match the expanded image to the current save, including after browsing in the enlarged view.
		if (old.Preview.W > 0 && now.Preview.W > 0) {
			if (now.Expanded) pass.Preview(area(old.Preview), area(now.Preview), base, face, t);
			else pass.Preview(area(now.Preview), area(old.Preview), face, base, 1.0f - t);
		}
		return;
	}

	if (tabs && !popup) {
		Panel const slot = frame.Destination;
		if (old.Popup.W > 0 && now.Popup.W > 0 && (old.Popup.W != now.Popup.W || old.Popup.H != now.Popup.H)) {
			Panel const box = HoloAnim::Grow(area(old.Popup), area(now.Popup), t);
			Panel const target = area(now.Popup);
			pass.Outside(target, box, base);
			pass.Sheet(box, t < 0.5f ? area(old.Popup) : target, t < 0.5f ? base : face, direction * (t - 0.5f) * t * (1.0f - t), 1.0f);
			return;
		}
		if (!_CoverPage || !_LivePage || old.Sidebar.W <= 0 || now.Sidebar.W <= 0 ||
			slot.X < area(now.Sidebar).X + area(now.Sidebar).W) {
			auto const from = old.Parts.Within(slot);
			auto const to = now.Parts.Within(slot);
			if (from.Count && to.Count) {
				auto clear = [&](HoloAnim::Panels const & parts) {
					for (int i = 0; i < parts.Count; i++) {
						if (now.ModalFill) pass.Ground(parts.Items[i], now.ModalFill);
						else pass.Still(parts.Items[i], _BackdropTex, 1, 1.0f - now.Shade);
					}
				};
				clear(from);
				clear(to);
				pass.Exchange(from, to, base, face, phase, frame.Motion);
				return;
			}
			pass.Still(slot, _BackdropTex);
			pass.Carousel(slot, slot, slot, t, direction);
			return;
		}
		pass.Still(slot, _BackdropTex);
		// Interpolate the actual group boundaries. Missing rows open below their neighbours.
		for (int col = 0; col < 2; ++col) {
			float const local = HoloAnim::Stack_Progress(phase, frame.Motion, col);
			float oldBottom = slot.Y, newBottom = slot.Y;
			for (int row = 0; row < HoloLayoutType::Rows; ++row) {
				auto const a = area(old.Groups[col][row]);
				auto const b = area(now.Groups[col][row]);
				if (a.W <= 0 && b.W <= 0) continue;
				Panel const from = a.W > 0 ? a : HoloAnim::Collapse(b, oldBottom);
				Panel const to = b.W > 0 ? b : HoloAnim::Collapse(a, newBottom);
				oldBottom = from.Y + from.H;
				newBottom = to.Y + to.H;
				Panel const moving = HoloAnim::Grow(from, to, local);
				pass.Resize_Group(a, b, moving, base, face, local, direction);
			}
		}
		return;
	}

	Panel const body = area({160.0f, 340.0f, 3520.0f, 1576.0f});
	bool const groups = !dialog && !deck && child.Sidebar.W > 0;
	Panel const target = deck ? area(child.Deck) : popup ? area(child.Popup) : dialog ? frame.Destination
		: groups ? area(child.Sidebar) : body;
	auto const & anchor = popup ? child.PopupOrigin : frame.Origin;
	Panel const origin = anchor.W > 0 && anchor.H > 0 ? area(anchor)
		: HoloAnim::Grow({target.X + target.W * 0.5f, target.Y + target.H * 0.5f, 0, 0}, target, dialog ? 0.78f : 0.88f);
	if (deck) {
		Panel const stage = HoloAnim::Union(area(parent.Deck), target);
		Panel const reveal = HoloAnim::Menu_Reveal(stage, origin, t);
		pass.Still(stage, _BackdropTex);
		pass.Outside(stage, reveal, base);
		pass.Still(reveal, face);
		return;
	}
	if (!groups && !dialog && child.Parts.Count) {
		auto const parts = child.Parts.Within(area({160.0f, 320.0f, 3520.0f, 1596.0f}));
		if (parts.Count) {
			if (!back) {
				for (int i = 0; i < parts.Count; i++) pass.Still(parts.Items[i], _BackdropTex);
				if (parent.Deck.W > 0) pass.Still(area(parent.Deck), base, 1.0f - HoloAnim::Travel(phase * 2.2f));
			}
			for (int i = 0; i < parts.Count; i++) {
				Panel const p = parts.Items[i];
				Panel const box = HoloAnim::Dock(p, origin, phase);
				float const sign = p.X + p.W * 0.5f > origin.X + origin.W * 0.5f ? -1.0f : 1.0f;
				pass.Sheet(box, p, face, sign * 2.4f * t * (1.0f - t), HoloAnim::Travel(phase * 2.2f), p);
			}
			return;
		}
	}
	if (dialog) {
		// On close the live parent is already in place. On open match the surrounding dimmer.
		if (!back) {
			float const keep = 1.0f - (popup ? now.Shade : frame.Dim);
			if (_CoverPage) pass.Still(target, _BackdropTex, 1.0f, keep);
			pass.Still(target, base, 1.0f, keep);
		}
		if (popup && child.Lifted.W > 0) {
			// A control shared with the popup must not peek through the old page as the window moves.
			float const opacity = HoloAnim::Travel(phase * 2.5f);
			pass.Still(area(child.Lifted), _BackdropTex, opacity, back ? 1.0f : 1.0f - child.Shade);
		}
		pass.Assemble(target, origin, child.Parts.Within(target), face, phase, child.ModalFill);
		return;
	} else {
		Panel const stage = parent.Deck.W > 0 ? HoloAnim::Union(area(parent.Deck), body) : body;
		pass.Still(stage, _BackdropTex);
		pass.Still(parent.Deck.W > 0 ? area(parent.Deck) : body, base, 1.0f - HoloAnim::Travel(phase * 2.2f));
	}
	float const dock = groups ? HoloAnim::Travel(phase / 0.72f) : t;
	Panel const moving = HoloAnim::Grow(origin, target, dock);
	if (groups && child.Count > 0 && child.Count <= HoloLayoutType::MaxItems) {
		// The options sidebar opens from the selected button.
		float const centre = origin.Y + 0.5f * origin.H;
		float const ink = HoloAnim::Travel((dock - 0.23f) * 2.2f);
		for (int i = 0; i < child.Count; ++i) {
			Panel const item = area(child.Items[i]);
			Panel const row = {moving.X, std::lerp(centre, item.Y, dock), moving.W, item.H * dock};
			pass.Sheet(row, item, face, 2.2f * dock * (1.0f - dock), ink);
		}
	} else {
		pass.Sheet(moving, target, face, 2.4f * dock * (1.0f - dock), HoloAnim::Travel(phase * 3.2f));
	}
	if (!groups) return;

	for (int col = 0; col < 2; ++col) {
		for (int row = 0; row < HoloLayoutType::Rows; ++row) {
			Panel const panel = area(child.Groups[col][row]);
			if (panel.W <= 0) continue;
			float const delay = 0.23f + col * 0.075f + row * 0.035f;
			float const u = HoloAnim::Travel((phase - delay) / (1.0f - delay));
			Panel const box = panel.X >= target.X + target.W ? HoloAnim::Unfold(panel, moving, u)
				: HoloAnim::Grow(HoloAnim::Collapse(panel, moving.Y + moving.H), panel, u);
			pass.Sheet(box, panel, face, -2.0f * u * (1.0f - u), HoloAnim::Travel(u * 1.8f));
		}
	}
}


// Takes the copies GpuShell_Request_Capture asked for, from the finished scene, in blitview.
void Submit_Capture(uint16_t blitview, uint16_t scene, int framewidth, int frameheight)
{
	_CaptureWanted = false;
	if (scene == bgfx::kInvalidHandle) return;
	if (!bgfx::isValid(_CaptureTex) || _CaptureW != framewidth || _CaptureH != frameheight) {
		Destroy(_CaptureTex);
		Destroy(_ExitTex);
		_CaptureTex = bgfx::createTexture2D((uint16_t)framewidth, (uint16_t)frameheight, false, 1, bgfx::TextureFormat::BGRA8,
			BGFX_TEXTURE_READ_BACK | BGFX_TEXTURE_BLIT_DST);
		_ExitTex = bgfx::createTexture2D((uint16_t)framewidth, (uint16_t)frameheight, false, 1, bgfx::TextureFormat::BGRA8,
			BGFX_TEXTURE_BLIT_DST | BGFX_SAMPLER_UVW_CLAMP);
		_CaptureW = framewidth;
		_CaptureH = frameheight;
	}
	if (!bgfx::isValid(_ExitTex)) {
		_ExitTex = bgfx::createTexture2D((uint16_t)framewidth, (uint16_t)frameheight, false, 1, bgfx::TextureFormat::BGRA8,
			BGFX_TEXTURE_BLIT_DST | BGFX_SAMPLER_UVW_CLAMP);
	}
	if (!bgfx::isValid(_CaptureTex) || !bgfx::isValid(_ExitTex)) return;
	bgfx::TextureHandle const source = {scene};
	bgfx::blit(blitview, _CaptureTex, 0, 0, source, 0, 0, (uint16_t)framewidth, (uint16_t)frameheight);
	bgfx::blit(blitview, _ExitTex, 0, 0, source, 0, 0, (uint16_t)framewidth, (uint16_t)frameheight);
	_CapturePixels.resize((size_t)framewidth * frameheight);
	_CaptureLanded = false;
	_CaptureFrame = bgfx::readTexture(_CaptureTex, _CapturePixels.data());
}

// Keep the outgoing surface until the transition completes.
void Submit_Cover_Copy(uint16_t blitview, uint16_t scene, int framewidth, int frameheight)
{
	_CoverWanted = false;
	if (scene == bgfx::kInvalidHandle) return;
	if (!bgfx::isValid(_CoverTex) || _CoverW != framewidth || _CoverH != frameheight) {
		Destroy(_CoverTex);
		Destroy(_BackdropTex);
		Destroy(_LiveTex);
		_CoverTex = bgfx::createTexture2D((uint16_t)framewidth, (uint16_t)frameheight, false, 1, bgfx::TextureFormat::BGRA8,
			BGFX_TEXTURE_BLIT_DST | BGFX_SAMPLER_UVW_CLAMP);
		_CoverW = framewidth;
		_CoverH = frameheight;
	}
	if (!bgfx::isValid(_CoverTex)) return;
	bgfx::blit(blitview, _CoverTex, 0, 0, bgfx::TextureHandle{scene}, 0, 0, (uint16_t)framewidth, (uint16_t)frameheight);
	_CoverReady = true;
}

} // namespace


bool GpuShell_Reverse_Cover(void)
{
	if (!_CoverReady || !_LiveReady) return false;
	std::swap(_LiveTex, _CoverTex);
	std::swap(_LivePage, _CoverPage);
	_LiveReady = false;
	return true;
}


void GpuShell_Request_Cover(void)
{
	_CoverWanted = _Ready;
	_LiveReady = false;
	_CoverReady = false;
}


void GpuShell_Request_Capture(void)
{
	_CaptureWanted = _Ready;
	_CaptureFrame = 0;
	_CaptureLanded = false;
}


bool GpuShell_Take_Capture(uint32_t const ** pixels, int * width, int * height)
{
	if (!_CaptureLanded || _CapturePixels.empty()) return(false);
	_CaptureLanded = false;
	*pixels = _CapturePixels.data();
	*width = _CaptureW;
	*height = _CaptureH;
	return(true);
}


void GpuShell_On_Frame_End(uint32_t completed_frame)
{
	if (_CaptureFrame != 0 && completed_frame >= _CaptureFrame) {
		_CaptureFrame = 0;
		_CaptureLanded = true;
	}
}


void GpuShell_Start_Exit_Fade(double seconds)
{
	_ExitValid = bgfx::isValid(_ExitTex) && seconds > 0.0;
	_ExitStart = std::chrono::steady_clock::now();
	_ExitLength = seconds;
}


bool GpuShell_Fading(void)
{
	return(_ExitValid);
}


void GpuShell_Set_Ingame_Modal(uint32_t const * pixels, int width, int height, ModalLayoutType & layout,
	HoloAnim::Navigation motion, bool animate)
{
	using Motion = HoloAnim::Navigation;
	if (!_Ready || pixels == nullptr || width <= 0 || height <= 0) return;
	auto & live = _Layers[HOLO_INGAME_MODAL];
	auto & previous = _Layers[HOLO_INGAME_PREVIOUS];
	bool const linked = _IngameModalActive && live.Width == width && live.Height == height && bgfx::isValid(live.Tex);
	auto const now = std::chrono::steady_clock::now();
	if (!animate || !bgfx::isValid(_GlassProg) || !bgfx::isValid(_GlassBounds)) {
		_Modal = {};
	} else if (motion != Motion::None) {
		// The game dispatches Pause and Settings consecutively, while Save and confirmations nest.
		bool const handoff = linked && _Modal.Closing && now - _ModalStart < std::chrono::seconds(1);
		if (handoff && layout.Root && !_Modal.Current.Root && _Modal.Current.Origin.W > 0) {
			motion = Motion::CloseDialog;
		} else if (handoff && _Modal.Next.W > 0) {
			layout.Origin = _Modal.Next;
		}
		_Modal.Parent = linked && (!_Modal.Closing || (handoff && (_Modal.Next.W > 0 || motion == Motion::CloseDialog)));
		if (_Modal.Parent) {
			std::swap(previous, live);
			_Modal.Previous = _Modal.Current;
		}
		_Modal.Motion = _Modal.Parent || motion == Motion::OpenDialog ? motion : Motion::None;
		_Modal.Closing = false;
		_Modal.Next = {0, 0, 0, 0};
		_ModalStart = now;
	}
	_Modal.Current = layout;
	GpuShell_Upload(HOLO_INGAME_MODAL, pixels, width, height);
	_IngameModalActive = true;
}


void GpuShell_Dismiss_Ingame_Modal(HoloAnim::Panel next, bool animate)
{
	if (!animate || !_IngameModalActive || !bgfx::isValid(_GlassProg)) {
		GpuShell_Clear_Ingame_Modal();
		return;
	}
	_Modal.Closing = true;
	_Modal.Next = next;
	_Modal.Motion = HoloAnim::Navigation::CloseDialog;
	_ModalStart = std::chrono::steady_clock::now();
}


void GpuShell_Clear_Ingame_Modal(void)
{
	_Modal = {};
	_IngameModalActive = false;
	Destroy_Layer(_Layers[HOLO_INGAME_PREVIOUS]);
}


bool GpuShell_Ingame_Modal_Active(void)
{
	return(_IngameModalActive);
}


void GpuShell_Set_Hud_Super(uint32_t const * pixels, int stride, int x, int y, int width, int height)
{
	if (!_Ready || pixels == nullptr || width <= 0 || height <= 0 || stride < width) return;
	LayerTex & l = _Layers[HOLO_HUD_SUPER];
	if (!bgfx::isValid(l.Tex) || l.Width < width || l.Height < height || l.Kind != LAYER_BGRA || l.Mipped) {
		int const tex_w = std::max(l.Width, std::max(stride, width));
		int const tex_h = std::max(l.Height, height);
		Destroy_Layer(l);
		l.Tex = bgfx::createTexture2D((uint16_t)tex_w, (uint16_t)tex_h, false, 1, bgfx::TextureFormat::BGRA8, BGFX_SAMPLER_UVW_CLAMP);
		l.Width = tex_w;
		l.Height = tex_h;
		l.Kind = LAYER_BGRA;
		l.Mipped = false;
	}
	GpuShell_Upload_Rect(HOLO_HUD_SUPER, pixels, stride, 0, 0, width, height);
	_HudSuperX = x;
	_HudSuperY = y;
	_HudSuperW = width;
	_HudSuperH = height;
	_HudSuperActive = true;
}


void GpuShell_Clear_Hud_Super(void)
{
	_HudSuperActive = false;
}


bool GpuShell_Hud_Super_Active(void)
{
	return(_HudSuperActive);
}


bool GpuShell_Indicators_Ready(void)
{
	return _Ready && bgfx::isValid(_IndicatorProg) && bgfx::isValid(_WhiteTex)
		&& bgfx::isValid(_IndicatorDepth) && bgfx::isValid(_IndicatorTransform);
}


void GpuShell_Submit_Indicators(uint16_t view, GpuWeatherVertex const * vertices, int quads,
	int x, int y, int width, int height, uint16_t depth, float const * depth_transform)
{
	if (!GpuShell_Indicators_Ready() || (_Armed && _Frame.Active)
		|| vertices == nullptr || quads <= 0 || depth_transform == nullptr) return;
	if (x < 0) {
		width += x;
		x = 0;
	}
	if (y < 0) {
		height += y;
		y = 0;
	}
	if (width <= 0 || height <= 0) return;
	static_assert(sizeof(GpuWeatherVertex) == sizeof(Vertex));
	bgfx::TextureHandle const texture = {depth};
	while (quads > 0) {
		int const want = std::min(quads, TransientBuf::MAX_QUADS_PER_BATCH);
		int const count = (int)std::min(TransientBuf::Avail_Vertices(want * 4u, _Layout) / 4u,
			TransientBuf::Avail_Indices(want * 6u) / 6u);
		if (count <= 0) break;
		bgfx::TransientVertexBuffer vb;
		bgfx::TransientIndexBuffer ib;
		bgfx::allocTransientVertexBuffer(&vb, count * 4u, _Layout);
		bgfx::allocTransientIndexBuffer(&ib, count * 6u);
		if (!TransientBuf::Granted(vb, ib, count, 4u, 6u, _Layout.getStride())) break;
		std::memcpy(vb.data, vertices, (size_t)count * 4 * sizeof(Vertex));
		auto * out = reinterpret_cast<uint16_t *>(ib.data);
		for (int i = 0; i < count; ++i) {
			for (int corner : {0, 1, 2, 0, 2, 3}) *out++ = uint16_t(i * 4 + corner);
		}
		bgfx::setScissor(uint16_t(x), uint16_t(y), uint16_t(width), uint16_t(height));
		bgfx::setVertexBuffer(0, &vb);
		bgfx::setIndexBuffer(&ib);
		bgfx::setTexture(0, _IndicatorDepth, bgfx::isValid(texture) ? texture : _WhiteTex, BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP);
		bgfx::setUniform(_IndicatorTransform, depth_transform);
		bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA));
		bgfx::submit(view, _IndicatorProg);
		vertices += count * 4;
		quads -= count;
	}
}


void GpuShell_Submit_Hud_Super(uint16_t view, int framewidth, int frameheight)
{
	if (_Armed && _Frame.Active) return;
	if (!_Ready || framewidth <= 0 || frameheight <= 0) return;
	LayerTex const & l = _Layers[HOLO_HUD_SUPER];
	if (!_HudSuperActive || !bgfx::isValid(l.Tex) || l.Width <= 0 || l.Height <= 0 || _HudSuperW <= 0 || _HudSuperH <= 0) return;
	float const u1 = (float)_HudSuperW / (float)l.Width;
	float const v1 = (float)_HudSuperH / (float)l.Height;
	if (Quad((float)_HudSuperX, (float)_HudSuperY, (float)(_HudSuperX + _HudSuperW), (float)(_HudSuperY + _HudSuperH), 0.0f, 0.0f, u1, v1, 0.0f, 0.0f, 1, 1, 1, 1)) {
		float const info[4] = {(float)l.Width, (float)l.Height, 0.0f, 0.0f};
		bgfx::setUniform(_LayerInfoUniform, info);
		bgfx::setTexture(0, _LayerSampler, l.Tex, BGFX_SAMPLER_UVW_CLAMP);
		bgfx::setTexture(1, _UvSampler, _WhiteTex, BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP);
		bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA));
		bgfx::submit(view, _LayerProg);
	}
}


static void Trim_Cameo_Atlases(size_t incoming)
{
	while (_CameoAtlasBytes + incoming > HudAnimCameo::GPU_VRAM_BUDGET_BYTES && !_CameoAtlases.empty()) {
		auto oldest = _CameoAtlases.end();
		for (auto it = _CameoAtlases.begin(); it != _CameoAtlases.end(); ++it) {
			bool in_use = false;
			for (HudCameoSlot const & s : _HudCameoSlots) {
				if (s.Active && s.Stem == it->first) {
					in_use = true;
					break;
				}
			}
			if (in_use) continue;
			if (oldest == _CameoAtlases.end() || it->second.LastUsed < oldest->second.LastUsed) {
				oldest = it;
			}
		}
		if (oldest == _CameoAtlases.end()) {
			break;
		}
		_CameoAtlasBytes -= std::min(_CameoAtlasBytes, oldest->second.Meta.PayloadSize);
		Destroy(oldest->second.Tex);
		_CameoAtlases.erase(oldest);
	}
}


bool GpuShell_Upload_Cameo_Dds(char const * stem, uint8_t const * dds_bytes, size_t dds_size)
{
	if (!_Ready || stem == nullptr || stem[0] == '\0' || dds_bytes == nullptr || dds_size == 0) {
		return(false);
	}
	std::string const key(stem);
	auto existing = _CameoAtlases.find(key);
	if (existing != _CameoAtlases.end() && bgfx::isValid(existing->second.Tex)) {
		existing->second.LastUsed = ++_CameoClockSeq;
		return(true);
	}

	std::vector<uint8_t> unpacked;
	if (ZstdFile::Is_Zstd_Frame(dds_bytes, dds_size)) {
		if (!ZstdFile::Decompress_Frame(dds_bytes, dds_size, unpacked, 16u * 1024u * 1024u) || unpacked.empty()) {
			return(false);
		}
		dds_bytes = unpacked.data();
		dds_size = unpacked.size();
	}

	HudAnimCameo::DdsMeta meta;
	if (!HudAnimCameo::Parse_Dds(dds_bytes, dds_size, meta)) {
		return(false);
	}
	bgfx::TextureFormat::Enum const fmt = (meta.Format == HudAnimCameo::DdsFormat::BC7)
		? bgfx::TextureFormat::BC7
		: bgfx::TextureFormat::BC1;
	if (!bgfx::isTextureValid(0, false, 1, fmt, 0)) {
		return(false);
	}

	Trim_Cameo_Atlases(meta.PayloadSize);
	bgfx::Memory const * mem = bgfx::copy(dds_bytes + meta.PayloadOffset, static_cast<uint32_t>(meta.PayloadSize));
	bgfx::TextureHandle tex = bgfx::createTexture2D(
		static_cast<uint16_t>(meta.Width),
		static_cast<uint16_t>(meta.Height),
		false,
		1,
		fmt,
		BGFX_SAMPLER_UVW_CLAMP,
		mem);
	if (!bgfx::isValid(tex)) {
		return(false);
	}

	if (existing != _CameoAtlases.end()) {
		_CameoAtlasBytes -= std::min(_CameoAtlasBytes, existing->second.Meta.PayloadSize);
		Destroy(existing->second.Tex);
	}
	CameoAtlasTex entry;
	entry.Tex = tex;
	entry.Meta = meta;
	entry.LastUsed = ++_CameoClockSeq;
	_CameoAtlases[key] = entry;
	_CameoAtlasBytes += meta.PayloadSize;
	return(true);
}


bool GpuShell_Has_Cameo_Dds(char const * stem)
{
	if (!_Ready || stem == nullptr || stem[0] == '\0') return(false);
	auto it = _CameoAtlases.find(stem);
	return(it != _CameoAtlases.end() && bgfx::isValid(it->second.Tex));
}


static uint64_t Cameo_Time_Ms(void)
{
	return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
		std::chrono::steady_clock::now() - _HudCameoEpoch).count());
}


void GpuShell_Set_Hud_Cameo_Slot(int slot, char const * stem, int x, int y, int width, int height,
	bool animate, uint32_t const * overlay_pixels, int overlay_stride, int overlay_w, int overlay_h, HoloAnim::Panel crop)
{
	if (!_Ready || slot < 0 || slot >= GPUSHELL_HUD_CAMEO_SLOTS) return;
	if (stem == nullptr || stem[0] == '\0' || width <= 0 || height <= 0) {
		GpuShell_Clear_Hud_Cameo_Slot(slot);
		return;
	}
	HudCameoSlot & s = _HudCameoSlots[slot];
	if (animate && (!s.Animate || s.Stem != stem)) {
		s.AnimStartMs = Cameo_Time_Ms();
	}
	s.Animate = animate;
	s.Stem = stem;
	s.Crop = crop;
	s.X = x;
	s.Y = y;
	s.W = width;
	s.H = height;
	s.OverlayW = 0;
	s.OverlayH = 0;

	if (overlay_pixels != nullptr && overlay_w > 0 && overlay_h > 0 && overlay_stride >= overlay_w) {
		if (!bgfx::isValid(s.OverlayTex) || s.OverlayTexW < overlay_w || s.OverlayTexH < overlay_h) {
			int const tw = std::max(s.OverlayTexW, overlay_w);
			int const th = std::max(s.OverlayTexH, overlay_h);
			Destroy(s.OverlayTex);
			s.OverlayTex = bgfx::createTexture2D(
				static_cast<uint16_t>(tw), static_cast<uint16_t>(th),
				false, 1, bgfx::TextureFormat::BGRA8, BGFX_SAMPLER_UVW_CLAMP);
			s.OverlayTexW = tw;
			s.OverlayTexH = th;
		}
		if (bgfx::isValid(s.OverlayTex)) {
			bgfx::Memory const * mem = bgfx::alloc(static_cast<uint32_t>(overlay_w * overlay_h * 4));
			for (int row = 0; row < overlay_h; ++row) {
				std::memcpy(mem->data + (size_t)row * (size_t)overlay_w * 4u,
					overlay_pixels + (size_t)row * (size_t)overlay_stride,
					(size_t)overlay_w * 4u);
			}
			bgfx::updateTexture2D(s.OverlayTex, 0, 0, 0, 0,
				static_cast<uint16_t>(overlay_w), static_cast<uint16_t>(overlay_h), mem);
			s.OverlayW = overlay_w;
			s.OverlayH = overlay_h;
		}
	}
	s.Active = true;
}


void GpuShell_Clear_Hud_Cameo_Slot(int slot)
{
	if (slot < 0 || slot >= GPUSHELL_HUD_CAMEO_SLOTS) return;
	_HudCameoSlots[slot].Active = false;
	_HudCameoSlots[slot].Animate = false;
	_HudCameoSlots[slot].AnimStartMs = 0;
	_HudCameoSlots[slot].Stem.clear();
	_HudCameoSlots[slot].OverlayW = 0;
	_HudCameoSlots[slot].OverlayH = 0;
}


void GpuShell_Clear_Hud_Cameos(void)
{
	for (int i = 0; i < GPUSHELL_HUD_CAMEO_SLOTS; ++i) {
		GpuShell_Clear_Hud_Cameo_Slot(i);
	}
	_HudCameosVisible = false;
}


void GpuShell_Set_Hud_Cameos_Visible(bool visible)
{
	_HudCameosVisible = visible;
}


void GpuShell_Submit_Hud_Cameos(uint16_t view, int framewidth, int frameheight)
{
	if (!_Ready || !_HudCameosVisible || (_Armed && _Frame.Active) || framewidth <= 0 || frameheight <= 0) {
		return;
	}
	uint64_t const now_ms = Cameo_Time_Ms();

	uint64_t const blend = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A
		| BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA);

	for (int i = 0; i < GPUSHELL_HUD_CAMEO_SLOTS; ++i) {
		HudCameoSlot const & s = _HudCameoSlots[i];
		if (!s.Active || s.W <= 0 || s.H <= 0) continue;
		auto it = _CameoAtlases.find(s.Stem);
		if (it == _CameoAtlases.end() || !bgfx::isValid(it->second.Tex)) continue;

		CameoAtlasTex & atlas = it->second;
		atlas.LastUsed = ++_CameoClockSeq;
		bool const ping_pong = (atlas.Meta.Flags & HudAnimCameo::FLAG_PINGPONG) != 0u;
		int const frame = s.Animate ? HudAnimCameo::Frame_Index(now_ms - s.AnimStartMs, atlas.Meta.FrameCount, atlas.Meta.Fps, ping_pong) : 0;
		float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
		HudAnimCameo::Frame_Uv(frame, atlas.Meta.Cols, atlas.Meta.Rows, atlas.Meta.Width, atlas.Meta.Height, u0, v0, u1, v1);
		auto const & crop = s.Crop;
		if (crop.W < 1.0f || crop.H < 1.0f) {
			float const left = std::lerp(u0, u1, crop.X);
			float const top = std::lerp(v0, v1, crop.Y);
			u1 = std::lerp(u0, u1, crop.X + crop.W);
			v1 = std::lerp(v0, v1, crop.Y + crop.H);
			u0 = left;
			v0 = top;
		}

		float const x0 = static_cast<float>(s.X);
		float const y0 = static_cast<float>(s.Y);
		float const x1 = static_cast<float>(s.X + s.W);
		float const y1 = static_cast<float>(s.Y + s.H);

		// Pass 1: GPU-compressed BC7/BC1 DDS cameo frame (opaque, zero CPU decode/upload).
		if (Quad(x0, y0, x1, y1, u0, v0, u1, v1, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f)) {
			float const info[4] = {static_cast<float>(atlas.Meta.Width), static_cast<float>(atlas.Meta.Height), 0.0f, 0.0f};
			bgfx::setUniform(_LayerInfoUniform, info);
			bgfx::setTexture(0, _LayerSampler, atlas.Tex, BGFX_SAMPLER_UVW_CLAMP);
			bgfx::setTexture(1, _UvSampler, _WhiteTex, BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP);
			bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
			bgfx::submit(view, _LayerProg);
		}

		// Pass 2: Cached premultiplied BGRA8 badge overlay (scrim, progress wash, %, READY, xN, rank, border).
		if (bgfx::isValid(s.OverlayTex) && s.OverlayW > 0 && s.OverlayH > 0 && s.OverlayTexW > 0 && s.OverlayTexH > 0) {
			float const ou1 = static_cast<float>(s.OverlayW) / static_cast<float>(s.OverlayTexW);
			float const ov1 = static_cast<float>(s.OverlayH) / static_cast<float>(s.OverlayTexH);
			if (Quad(x0, y0, x1, y1, 0.0f, 0.0f, ou1, ov1, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f)) {
				float const oinfo[4] = {static_cast<float>(s.OverlayTexW), static_cast<float>(s.OverlayTexH), 0.0f, 0.0f};
				bgfx::setUniform(_LayerInfoUniform, oinfo);
				bgfx::setTexture(0, _LayerSampler, s.OverlayTex, BGFX_SAMPLER_UVW_CLAMP);
				bgfx::setTexture(1, _UvSampler, _WhiteTex, BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP);
				bgfx::setState(blend);
				bgfx::submit(view, _LayerProg);
			}
		}
	}
}


void GpuShell_Submit_Ingame_Modal(uint16_t view, int framewidth, int frameheight)
{
	using Motion = HoloAnim::Navigation;
	if (_Armed && _Frame.Active) return;
	if (!_Ready || framewidth <= 0 || frameheight <= 0) return;
	auto const live = _Layers[HOLO_INGAME_MODAL].Tex;
	if (!_IngameModalActive || !bgfx::isValid(live)) return;
	auto const motion = _Modal.Motion;
	if (motion != Motion::None) {
		double const elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - _ModalStart).count();
		float const phase = (float)HoloAnim::Progress(elapsed, 0, HoloAnim::Duration(motion));
		float const t = HoloAnim::Travel(phase);
		GlassPass const pass = {view, (float)framewidth, (float)frameheight, false, HoloAnim::Vertical(motion), true};
		auto const & now = _Modal.Current;
		auto const & old = _Modal.Previous;
		auto const previous = _Layers[HOLO_INGAME_PREVIOUS].Tex;
		if (_Modal.Closing) {
			if (phase >= 1.0f) {
				GpuShell_Clear_Ingame_Modal();
			} else {
				pass.Assemble(now.Window, now.Origin, now.Parts.Within(now.Window), live, 1.0f - phase, now.Fill);
			}
			return;
		}
		if (phase >= 1.0f) {
			_Modal.Motion = Motion::None;
			Destroy_Layer(_Layers[HOLO_INGAME_PREVIOUS]);
		} else if (motion == Motion::OpenDialog || motion == Motion::CloseDialog) {
			bool const back = motion == Motion::CloseDialog;
			auto const & child = back ? old : now;
			float const progress = back ? 1.0f - phase : phase;
			if (_Modal.Parent) {
				pass.Still({}, back ? live : previous, 1.0f - HoloAnim::Travel(progress * 1.7f));
			}
			pass.Assemble(child.Window, child.Origin, child.Parts.Within(child.Window), back ? previous : live, progress, child.Fill);
			return;
		} else if (old.Expanded != now.Expanded && old.Preview.W > 0 && now.Preview.W > 0) {
			if (now.Expanded) pass.Preview(old.Preview, now.Preview, previous, live, t);
			else pass.Preview(now.Preview, old.Preview, live, previous, 1.0f - t);
			return;
		} else if ((old.Popup.W > 0) != (now.Popup.W > 0)) {
			bool const back = old.Popup.W > 0;
			auto const & child = back ? old : now;
			float const progress = back ? 1.0f - phase : phase;
			float const keep = 1.0f - 0.66f * HoloAnim::Travel(progress);
			pass.Still({}, back ? live : previous, 1.0f, keep);
			pass.Ground(child.Lifted, child.Fill, HoloAnim::Travel(progress * 2.5f), keep);
			pass.Assemble(child.Popup, child.PopupOrigin, child.Parts.Within(child.Popup), back ? previous : live, progress, child.Fill);
			return;
		} else {
			Panel const region = HoloAnim::Intersection(now.Region, now.Window);
			auto from = old.Parts.Within(region);
			auto to = now.Parts.Within(region);
			if (!from.Count) from.Add(region);
			if (!to.Count) to.Add(region);
			to.Outside({}, [&](Panel p) {pass.Still(p, live);});
			for (int i = 0; i < from.Count; i++) pass.Ground(from.Items[i], now.Fill);
			for (int i = 0; i < to.Count; i++) pass.Ground(to.Items[i], now.Fill);
			pass.Exchange(from, to, previous, live, phase, motion);
			return;
		}
	}
	if (Quad(0, 0, (float)framewidth, (float)frameheight, 0, 0, 1, 1, 0, 0, 1, 1, 1, 1)) {
		float const info[4] = {(float)_Layers[HOLO_INGAME_MODAL].Width, (float)_Layers[HOLO_INGAME_MODAL].Height, 0.0f, 0.0f};
		bgfx::setUniform(_LayerInfoUniform, info);
		bgfx::setTexture(0, _LayerSampler, _Layers[HOLO_INGAME_MODAL].Tex, BGFX_SAMPLER_UVW_CLAMP);
		bgfx::setTexture(1, _UvSampler, _WhiteTex, BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP);
		bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA));
		bgfx::submit(view, _LayerProg);
	}
}


void GpuShell_Submit(uint16_t view, uint16_t pageview, uint16_t navview, uint16_t blitview, uint16_t scene, uint16_t frametex, int framewidth, int frameheight)
{
	if (!_Ready || framewidth <= 0 || frameheight <= 0) return;
	bool const flip = bgfx::getCaps()->originBottomLeft;
	if (!_Armed || !_Frame.Active) {
		// A 16-bit present: the last holotable frame fades out over it (brief item 11, L11).
		if (_ExitValid) {
			double const t = std::chrono::duration<double>(std::chrono::steady_clock::now() - _ExitStart).count() / _ExitLength;
			if (t >= 1.0) {
				_ExitValid = false;
			} else {
				Submit_Cover(view, _ExitTex, (float)(1.0 - t), framewidth, frameheight, flip);
			}
		}
		return;
	}
	_ExitValid = false;
	HoloFrameType const & f = _Frame;
	float const k = f.Scale * 2.0f;
	float const fh = (float)frameheight;
	uint64_t const blend = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA);

	// The backdrop or the opaque movie covers the full frame.
	if (f.DrawBackdrop && Quad(0.0f, 0.0f, (float)framewidth, fh, 0, 0, 1, 1, 0, 0, 1, 1, 1, 1)) {
		Set_Vec(U_FRAME, fh, k, f.OffX, f.OffY);
		Set_Vec(U_TIME, f.Time, f.Mono, f.Nod, f.Azimuth);
		Set_Vec(U_DOME, f.OffX + f.CX * k, fh - (f.OffY + f.CY * k), f.R * k, f.DomeOn ? 1.0f : 0.0f);
		Set_Vec(U_CLIP, f.OffX + f.Clip.X * k, fh - (f.OffY + (f.Clip.Y + f.Clip.H) * k), f.OffX + (f.Clip.X + f.Clip.W) * k, fh - (f.OffY + f.Clip.Y * k));
		Set_Vec(U_APEX, f.Apex[0], f.Apex[1], f.Apex[2], GpuShell_Has_Base() ? 1.0f : 0.0f);
		// The preview's uInv is G.M sent column-major: world = M^T view.
		Set_Vec(U_INV0, f.M[0], f.M[3], f.M[6], 0.0f);
		Set_Vec(U_INV1, f.M[1], f.M[4], f.M[7], 0.0f);
		Set_Vec(U_INV2, f.M[2], f.M[5], f.M[8], 0.0f);
		Set_Vec(U_GROUND, f.Ground.X, f.Ground.Y, f.Ground.W, f.Ground.H);
		Set_Rgb(U_PAGE, f.Page, f.LatticeOn ? 1.0f : 0.0f);
		Set_Rgb(U_LATTICE, f.Lattice, (f.Lattice >> 24) / 255.0f);
		Set_Rgb(U_GROUND_IN, f.GroundIn, 0.0f);
		Set_Rgb(U_GROUND_OUT, f.GroundOut, 0.0f);
		Set_Rgb(U_RULE, f.Rule, (float)f.PulseCount);
		Set_Rgb(U_PULSE_COL, f.PulseRgb, f.CoronaOn ? 1.0f : 0.0f);
		bool const blur = f.Blur.W > 0.0f && f.Blur.H > 0.0f && f.BlurSigma > 0.0f;
		Set_Vec(U_DRIFT, f.Drift[0], f.Drift[1], f.Streaks ? 1.0f : 0.0f, blur ? f.BlurSigma : 0.0f);
		Set_Vec(U_BLUR, f.Blur.X, f.Blur.Y, f.Blur.X + f.Blur.W, f.Blur.Y + f.Blur.H);
		Set_Vec(U_STREAK, f.Streak[0], f.Streak[1], f.Streak[2], f.Streak[3]);
		Set_Vec(U_STUDIO, f.Neutral, f.Tiberium, f.RotorAngle, f.DimGlobe);
		Set_Vec(U_STUDIO2, f.ScanAlpha, f.MapNod, f.MapNeutral, GpuShell_Has_Sat() ? 1.0f : 0.0f);
		bool const camp_ok = GpuShell_Has_Campaign() && f.CampBox[2] > 0.0f && f.CampBox[3] > 0.0f;
		Set_Vec(U_CAMP_BOX, f.CampBox[0], f.CampBox[1], camp_ok ? f.CampBox[2] : 0.0f, camp_ok ? f.CampBox[3] : 0.0f);
		Set_Vec(U_CAMP_PARAMS, f.CampParams[0], f.CampParams[1], f.CampParams[2], f.CampParams[3]);
		float pulses[HOLO_MAX_PULSES][4] = {};
		float alphas[8] = {};
		for (int i = 0; i < f.PulseCount; i++) {
			std::memcpy(pulses[i], f.Pulses[i], sizeof(float) * 4);
			alphas[i] = f.Pulses[i][4];
		}
		bgfx::setUniform(_PulseUniform, pulses, HOLO_MAX_PULSES);
		bgfx::setUniform(_PulseAlphaUniform, alphas, 2);
		bgfx::TextureHandle const white = _WhiteTex;
		bgfx::setTexture(0, _BaseSampler, bgfx::isValid(_BaseTex) ? _BaseTex : white, BGFX_SAMPLER_V_CLAMP);
		bgfx::setTexture(1, _IdsSampler, bgfx::isValid(_IdsTex) ? _IdsTex : white, BGFX_SAMPLER_POINT | BGFX_SAMPLER_V_CLAMP);
		bgfx::setTexture(2, _StateSampler, _StateTex, BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP);
		bgfx::setTexture(3, _CoronaSampler, _CoronaTex, BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP);
		bgfx::setTexture(4, _SatSampler, bgfx::isValid(_SatTex) ? _SatTex : white, BGFX_SAMPLER_V_CLAMP);
		bgfx::setTexture(5, _CampSampler, bgfx::isValid(_CampTex) ? _CampTex : white, BGFX_SAMPLER_UVW_CLAMP);
		bgfx::setTexture(6, _CampIdSampler, bgfx::isValid(_CampIdTex) ? _CampIdTex : white, BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP);
		bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
		bgfx::submit(view, _DomeProg);
	}

	bool const navigate = f.Cover > 0.0f && _CoverReady && _CoverW == framewidth && _CoverH == frameheight &&
		scene != bgfx::kInvalidHandle && bgfx::isValid(_GlassProg) && bgfx::isValid(_GlassBounds);
	bool backdrop = false;
	for (int i = 0; i < f.DrawCount; i++) {
		if (navigate && i == f.PageStart) {
			view = pageview;
			backdrop = Copy_Layer(_BackdropTex, pageview, scene, framewidth, frameheight);
		}
		HoloDrawType const & d = f.Draws[i];
		float const x0 = f.OffX + d.Rect.X * f.Scale;
		float const y0 = f.OffY + d.Rect.Y * f.Scale;
		float const x1 = f.OffX + (d.Rect.X + d.Rect.W) * f.Scale;
		float const y1 = f.OffY + (d.Rect.Y + d.Rect.H) * f.Scale;
		if (x1 <= x0 || y1 <= y0 || (d.Opacity <= 0.0f && d.Kind != HOLO_DRAW_CROSSFADE)) continue;
		bgfx::TextureHandle tex = _WhiteTex;
		bgfx::TextureHandle uv = _WhiteTex;
		uint64_t sampler = BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP;
		float r = 1.0f, g = 1.0f, b = 1.0f, a = d.Opacity;
		float mode = 0.0f;
		// The texture's size (for the feed's minification) and, for NV12, its colour space.
		float info[4] = {1.0f, 1.0f, 0.0f, 0.0f};
		float qu0 = d.U0, qv0 = d.V0, qu1 = d.U1, qv1 = d.V1;
		if (d.Kind == HOLO_DRAW_TEXTURE || d.Kind == HOLO_DRAW_FEED || d.Kind == HOLO_DRAW_ARCHIVE_CARD) {
			if (d.Layer < 0 || d.Layer >= HOLO_LAYER_COUNT || !bgfx::isValid(_Layers[d.Layer].Tex)) continue;
			LayerTex const & l = _Layers[d.Layer];
			tex = l.Tex;
			info[0] = (float)l.Width;
			info[1] = (float)l.Height;
			if (d.Kind == HOLO_DRAW_FEED) {
				mode = 3.0f;
				sampler = BGFX_SAMPLER_UVW_CLAMP;
				if (l.Kind == LAYER_NV12) {
					if (!bgfx::isValid(l.Uv)) continue;
					mode = 4.0f;
					uv = l.Uv;
					info[2] = l.Bt709 ? 1.0f : 0.0f;
					info[3] = l.Full ? 1.0f : 0.0f;
				}
			} else if (d.Kind == HOLO_DRAW_ARCHIVE_CARD) {
				mode = 6.0f;
				sampler = BGFX_SAMPLER_UVW_CLAMP;
				info[2] = (d.Argb != 0u) ? 1.0f : 0.0f;
				info[3] = std::max(2.0f, 8.0f * f.Scale);
			} else if (d.Kind == HOLO_DRAW_TEXTURE) {
				float const qw = std::round(x1) - std::round(x0);
				float const qh = std::round(y1) - std::round(y0);
				float const tw_sub = (float)l.Width * std::fabs(qu1 - qu0);
				float const th_sub = (float)l.Height * std::fabs(qv1 - qv0);
				if (l.Mipped) {
					sampler = BGFX_SAMPLER_UVW_CLAMP | BGFX_SAMPLER_MIN_ANISOTROPIC;
				} else if (std::fabs(qw - tw_sub) > 0.5f || std::fabs(qh - th_sub) > 0.5f) {
					sampler = BGFX_SAMPLER_UVW_CLAMP;
				}
			}
		} else if (d.Kind == HOLO_DRAW_CROSSFADE) {
			if (d.Layer < 0 || d.Layer >= HOLO_LAYER_COUNT || !bgfx::isValid(_Layers[d.Layer].Tex)) continue;
			if (d.AltLayer < 0 || d.AltLayer >= HOLO_LAYER_COUNT || !bgfx::isValid(_Layers[d.AltLayer].Tex)) continue;
			LayerTex const & l = _Layers[d.Layer];
			tex = l.Tex;
			uv = _Layers[d.AltLayer].Tex;
			info[0] = (float)l.Width;
			info[1] = (float)l.Height;
			mode = 5.0f;
			a = d.Opacity < 0.0f ? 0.0f : (d.Opacity > 1.0f ? 1.0f : d.Opacity);
		} else if (d.Kind == HOLO_DRAW_RADIAL) {
			mode = 7.0f;
			qu0 = 0.0f;
			qv0 = 0.0f;
			qu1 = 1.0f;
			qv1 = 1.0f;
			info[0] = d.U0;
			info[1] = d.V0;
			info[2] = d.U1;
			info[3] = d.V1;
			r = ((d.Argb >> 16) & 0xFF) / 255.0f;
			g = ((d.Argb >> 8) & 0xFF) / 255.0f;
			b = (d.Argb & 0xFF) / 255.0f;
			a = d.Opacity;
		} else if (d.Kind == HOLO_DRAW_FILL) {
			mode = 1.0f;
			a = ((d.Argb >> 24) / 255.0f) * d.Opacity;
			r = ((d.Argb >> 16) & 0xFF) / 255.0f * a;
			g = ((d.Argb >> 8) & 0xFF) / 255.0f * a;
			b = (d.Argb & 0xFF) / 255.0f * a;
		} else {
			mode = 2.0f;
		}
		float const param = d.Kind == HOLO_DRAW_FEED ? (d.Layer == HOLO_STARTUP ? 1.0f : 0.85f) : d.Rect.H * 0.5f;
		if (!Quad(std::round(x0), std::round(y0), std::round(x1), std::round(y1), qu0, qv0, qu1, qv1, mode, param, r, g, b, a)) break;
		bgfx::setUniform(_LayerInfoUniform, info);
		bgfx::setTexture(0, _LayerSampler, tex, (uint32_t)sampler);
		bgfx::setTexture(1, _UvSampler, uv, (uint32_t)sampler);
		bgfx::setState(blend);
		bgfx::submit(view, _LayerProg);
	}

	// The holotable screen before, going (HoloShellClass::Take_Cover).
	if (backdrop) {
		Submit_Navigation(navview, scene, f, framewidth, frameheight, flip);
	}

	// The fade in: the 16-bit frame shown before this holotable screen, going.
	if (f.Entry > 0.0f && frametex != bgfx::kInvalidHandle) {
		Submit_Cover(navview, bgfx::TextureHandle{frametex}, f.Entry, framewidth, frameheight, false);
	}

	if (_CaptureWanted) {
		Submit_Capture(blitview, scene, framewidth, frameheight);
	}
	if (_CoverWanted) {
		Submit_Cover_Copy(blitview, Navigation_Source(f, scene, framewidth, frameheight, _CoverPage), framewidth, frameheight);
	}
}
