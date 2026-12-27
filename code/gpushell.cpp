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
#include "hudanimcameo.h"
#include "transientbuf.h"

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
#include "dxbc/fs_holoshell.sc.bin.h"
#include "dxil/fs_holoshell.sc.bin.h"
#include "spirv/fs_holoshell.sc.bin.h"
#include "dxbc/fs_shell_layer.sc.bin.h"
#include "dxil/fs_shell_layer.sc.bin.h"
#include "spirv/fs_shell_layer.sc.bin.h"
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

enum {
	U_FRAME, U_TIME, U_DOME, U_CLIP, U_APEX, U_INV0, U_INV1, U_INV2, U_GROUND, U_PAGE, U_LATTICE,
	U_GROUND_IN, U_GROUND_OUT, U_RULE, U_PULSE_COL, U_DRIFT, U_BLUR, U_STREAK, U_STUDIO, U_STUDIO2, U_COUNT
};
char const * const UNIFORM_NAMES[U_COUNT] = {
	"u_hsFrame", "u_hsTime", "u_hsDome", "u_hsClip", "u_hsApex", "u_hsInv0", "u_hsInv1", "u_hsInv2", "u_hsGround",
	"u_hsPage", "u_hsLattice", "u_hsGroundIn", "u_hsGroundOut", "u_hsRule", "u_hsPulseCol", "u_hsDrift", "u_hsBlur", "u_hsStreak",
	"u_hsStudio", "u_hsStudio2"
};
bgfx::UniformHandle _Uniforms[U_COUNT];
bgfx::UniformHandle _PulseUniform = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _PulseAlphaUniform = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _BaseSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _IdsSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _StateSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _CoronaSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SatSampler = BGFX_INVALID_HANDLE;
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
	uint32_t PhaseOffsetMs = 0;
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
bool _HudSuperActive = false;
int _HudSuperX = 0, _HudSuperY = 0, _HudSuperW = 0, _HudSuperH = 0;
bgfx::TextureHandle _CoverTex = BGFX_INVALID_HANDLE;	// BLIT_DST: a copy of the screen before, faded out over the next
int _CoverW = 0;
int _CoverH = 0;
bool _CoverWanted = false;
bool _CoverReady = false;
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
		s.Stem.clear();
		s.OverlayTexW = s.OverlayTexH = 0;
		s.OverlayW = s.OverlayH = 0;
	}
	_HudCameosVisible = false;
}


void Destroy_Textures(void)
{
	for (LayerTex & layer : _Layers) {
		Destroy_Layer(layer);
	}
	Destroy_Cameo_Resources();
	Destroy(_BaseTex);
	Destroy(_IdsTex);
	Destroy(_StateTex);
	Destroy(_CoronaTex);
	Destroy(_SatTex);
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


void Restore_Globe(void)
{
	Upload_Base();
	Upload_Ids();
	Upload_State();
	Upload_Corona();
	Upload_Sat();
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


bool Quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, float t0, float t1,
	float r, float g, float b, float a)
{
	if (TransientBuf::Avail_Vertices(4, _Layout) < 4 || TransientBuf::Avail_Indices(6) < 6) return(false);
	Vertex const quad[4] = {
		{x0, y0, u0, v0, t0, t1, 0, 0, r, g, b, a},
		{x1, y0, u1, v0, t0, t1, 0, 0, r, g, b, a},
		{x1, y1, u1, v1, t0, t1, 0, 0, r, g, b, a},
		{x0, y1, u0, v1, t0, t1, 0, 0, r, g, b, a},
	};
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
		_LayerSampler = bgfx::createUniform("s_slTex", bgfx::UniformType::Sampler);
		_UvSampler = bgfx::createUniform("s_slUv", bgfx::UniformType::Sampler);
		_LayerInfoUniform = bgfx::createUniform("u_slInfo", bgfx::UniformType::Vec4);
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
	Destroy(_LayerSampler);
	Destroy(_UvSampler);
	Destroy(_LayerInfoUniform);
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


void GpuShell_Release(void)
{
	_Frame = HoloFrameType();
	_Base.clear();
	_Base.shrink_to_fit();
	_Ids.clear();
	_Ids.shrink_to_fit();
	_Sat.clear();
	_Sat.shrink_to_fit();
	_BaseW = _BaseH = _IdsW = _IdsH = _SatW = _SatH = 0;
	Destroy(_CoverTex);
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

// Takes the copy GpuShell_Request_Cover asked for, from the finished scene, in blitview.
void Submit_Cover_Copy(uint16_t blitview, uint16_t scene, int framewidth, int frameheight)
{
	_CoverWanted = false;
	if (scene == bgfx::kInvalidHandle) return;
	if (!bgfx::isValid(_CoverTex) || _CoverW != framewidth || _CoverH != frameheight) {
		Destroy(_CoverTex);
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


void GpuShell_Request_Cover(void)
{
	_CoverWanted = _Ready;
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


void GpuShell_Set_Ingame_Modal(uint32_t const * pixels, int width, int height)
{
	if (!_Ready || pixels == nullptr || width <= 0 || height <= 0) return;
	GpuShell_Upload(HOLO_INGAME_MODAL, pixels, width, height);
	_IngameModalActive = true;
}


void GpuShell_Clear_Ingame_Modal(void)
{
	_IngameModalActive = false;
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


void GpuShell_Submit_Hud_Super(uint16_t view, int framewidth, int frameheight)
{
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


void GpuShell_Set_Hud_Cameo_Slot(int slot, char const * stem, int x, int y, int width, int height,
	uint32_t phase_offset_ms, uint32_t const * overlay_pixels, int overlay_stride, int overlay_w, int overlay_h)
{
	if (!_Ready || slot < 0 || slot >= GPUSHELL_HUD_CAMEO_SLOTS) return;
	if (stem == nullptr || stem[0] == '\0' || width <= 0 || height <= 0) {
		GpuShell_Clear_Hud_Cameo_Slot(slot);
		return;
	}
	HudCameoSlot & s = _HudCameoSlots[slot];
	s.Stem = stem;
	s.X = x;
	s.Y = y;
	s.W = width;
	s.H = height;
	s.PhaseOffsetMs = phase_offset_ms;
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
	uint64_t const now_ms = static_cast<uint64_t>(
		std::chrono::duration_cast<std::chrono::milliseconds>(
			std::chrono::steady_clock::now() - _HudCameoEpoch).count());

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
		int const frame = HudAnimCameo::Frame_Index(now_ms + s.PhaseOffsetMs, atlas.Meta.FrameCount, atlas.Meta.Fps, ping_pong);
		float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
		HudAnimCameo::Frame_Uv(frame, atlas.Meta.Cols, atlas.Meta.Rows, atlas.Meta.Width, atlas.Meta.Height, u0, v0, u1, v1);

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
	if (!_Ready || framewidth <= 0 || frameheight <= 0) return;
	if (!_IngameModalActive || !bgfx::isValid(_Layers[HOLO_INGAME_MODAL].Tex)) return;
	if (Quad(0.0f, 0.0f, (float)framewidth, (float)frameheight, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1, 1, 1, 1)) {
		float const info[4] = {(float)_Layers[HOLO_INGAME_MODAL].Width, (float)_Layers[HOLO_INGAME_MODAL].Height, 0.0f, 0.0f};
		bgfx::setUniform(_LayerInfoUniform, info);
		bgfx::setTexture(0, _LayerSampler, _Layers[HOLO_INGAME_MODAL].Tex, BGFX_SAMPLER_UVW_CLAMP);
		bgfx::setTexture(1, _UvSampler, _WhiteTex, BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP);
		bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA));
		bgfx::submit(view, _LayerProg);
	}
}


void GpuShell_Submit(uint16_t view, uint16_t blitview, uint16_t scene, uint16_t frametex, int framewidth, int frameheight)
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

	// The backdrop pass covers the frame: whatever the frame texture held is hidden.
	if (Quad(0.0f, 0.0f, (float)framewidth, fh, 0, 0, 1, 1, 0, 0, 1, 1, 1, 1)) {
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
		bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
		bgfx::submit(view, _DomeProg);
	}

	for (int i = 0; i < f.DrawCount; i++) {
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
		if (!Quad(std::round(x0), std::round(y0), std::round(x1), std::round(y1), qu0, qv0, qu1, qv1, mode, d.Rect.H * 0.5f, r, g, b, a)) break;
		bgfx::setUniform(_LayerInfoUniform, info);
		bgfx::setTexture(0, _LayerSampler, tex, (uint32_t)sampler);
		bgfx::setTexture(1, _UvSampler, uv, (uint32_t)sampler);
		bgfx::setState(blend);
		bgfx::submit(view, _LayerProg);
	}

	// The holotable screen before, going (HoloShellClass::Take_Cover).
	if (f.Cover > 0.0f && _CoverReady && _CoverW == framewidth && _CoverH == frameheight) {
		Submit_Cover(view, _CoverTex, f.Cover, framewidth, frameheight, flip);
	}

	// The fade in: the 16-bit frame shown before this holotable screen, going.
	if (f.Entry > 0.0f && frametex != bgfx::kInvalidHandle) {
		Submit_Cover(view, bgfx::TextureHandle{frametex}, f.Entry, framewidth, frameheight, false);
	}

	if (_CaptureWanted) {
		Submit_Capture(blitview, scene, framewidth, frameheight);
	}
	if (_CoverWanted) {
		Submit_Cover_Copy(blitview, scene, framewidth, frameheight);
	}
}
