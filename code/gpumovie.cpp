/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "gpumovie.h"

#include "dbgprint.h"
#include "gpuspan.h"
#include "movieview.h"
#include "transientbuf.h"

#include <bgfx/bgfx.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
#include "dxbc/vs_glow.sc.bin.h"
#include "dxil/vs_glow.sc.bin.h"
#include "spirv/vs_glow.sc.bin.h"
#include "dxbc/fs_vqa_decode.sc.bin.h"
#include "dxil/fs_vqa_decode.sc.bin.h"
#include "spirv/fs_vqa_decode.sc.bin.h"
#include "dxbc/fs_vqa_restore.sc.bin.h"
#include "dxil/fs_vqa_restore.sc.bin.h"
#include "spirv/fs_vqa_restore.sc.bin.h"
#include "dxbc/fs_vqa_present.sc.bin.h"
#include "dxil/fs_vqa_present.sc.bin.h"
#include "spirv/fs_vqa_present.sc.bin.h"
#endif

namespace {

// Raw frames that can be drawn between two bgfx frames, each with its own index texture.
int const SLOTS = 4;

// The codebook texture holds 131072 texels: 8192 entries of a 4x4 block, the most a 13 bit
// entry can name.
int const CB_WIDTH = 512;
int const CB_ROWS = 256;

int const PENDING = 4;

enum SourceKind {
	SRC_NONE = 0,
	SRC_VQA4,
	SRC_FALLBACK,
};

struct Vertex {
	float X, Y;
	float U0, V0;
	float T0, T1, T2, T3;
	float R, G, B, A;
};

struct Readback {
	bool Used;
	bool Tainted;
	uint32_t Ready;
	int Width;
	int Height;
	bool Rgb555;
	std::vector<uint8_t> Gpu;
	std::vector<uint16_t> Cpu;
};

struct OverlayLayer {
	bgfx::TextureHandle Tex = BGFX_INVALID_HANDLE;
	int TexW = 0;
	int TexH = 0;
	int X = 0;
	int Y = 0;
	int W = 0;
	int H = 0;
	bool Visible = false;
};

bool _Initialized = false;
bool _Ready = false;
bgfx::VertexLayout _Layout;
bgfx::ProgramHandle _Prog = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _RestoreProg = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _PresentProg = BGFX_INVALID_HANDLE;

bgfx::UniformHandle _IndexSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _CodebookSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _Geometry = BGFX_INVALID_HANDLE;

bgfx::UniformHandle _FrameSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _BlockIdSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _RestoreParams = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SizeParams = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _PassParams = BGFX_INVALID_HANDLE;

bgfx::UniformHandle _ColorSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _PresentParams = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _ScanParams = BGFX_INVALID_HANDLE;

uint16_t _View = 0xFFFF;
uint16_t _RestoreView = 0xFFFF;
uint16_t _CasView = 0xFFFF;
uint16_t _ShowView = 0xFFFF;
uint16_t _ReadView = 0xFFFF;

bool _Active = false;
bool _Armed = false;
bool _Parity = false;
bool _Finishing = false;
bool _CanRead = false;
std::string _Name;

int _Width = 0;
int _Height = 0;
int _BlockW = 4;
int _BlockH = 4;
int _BlocksWide = 0;
int _BlocksHigh = 0;
SourceKind _SourceKind = SRC_NONE;
bool _RawSubmittedThisPresent = false;

bgfx::FrameBufferHandle _Target = BGFX_INVALID_HANDLE;
bgfx::FrameBufferHandle _FilterTarget = BGFX_INVALID_HANDLE;
bgfx::FrameBufferHandle _CasTarget = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _FallbackTex = BGFX_INVALID_HANDLE;
int _FallbackW = 0;
int _FallbackH = 0;
bgfx::TextureHandle _ReadTex = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _IndexTex[SLOTS];
bgfx::TextureHandle _PersistIdTex[SLOTS];
bgfx::TextureHandle _CodebookTex[SLOTS];
uint32_t _CodebookGen[SLOTS];

int _NextSlot = 0;
int _LastPersistSlot = 0;
int _SubmitsThisFrame = 0;
bool _SubmittedSinceCheck = false;
bool _ClearPending = false;
bool _ClearSet = false;
int _BlitIndex = -1;

int _PresentX = 0;
int _PresentY = 0;
int _PresentW = 0;
int _PresentH = 0;
int _FilterMode = MovieView::FILTER_RESTORE;
float _ScanlineStrength = 0.0f;

uint32_t _DecodeSerial = 0;
uint32_t _SpanSerial = 0;
int _SpanVariant = -1;
bool _SpanValid = false;

OverlayLayer _Caption;
OverlayLayer _Skip;

Readback _Pend[PENDING];

uint32_t _Frames = 0;
uint32_t _Checked = 0;
uint32_t _Mismatched = 0;
uint32_t _Skipped = 0;
uint32_t _Unsupported = 0;
uint32_t _Flipped = 0;
bool _LoggedMismatch = false;

std::vector<uint8_t> _IndexBytes;
std::vector<uint8_t> _PersistBytes;
std::vector<uint8_t> _CodebookBytes;
std::vector<uint8_t> _FallbackBytes;

#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
bgfx::ShaderHandle Load_Shader(uint8_t const * dxbc, uint32_t dxbc_size, uint8_t const * dxil, uint32_t dxil_size, uint8_t const * spv, uint32_t spv_size)
{
	uint8_t const * data = nullptr;
	uint32_t size = 0;

	switch (bgfx::getRendererType()) {
		case bgfx::RendererType::Direct3D11:
			data = dxbc;
			size = dxbc_size;
			break;
		case bgfx::RendererType::Direct3D12:
			data = dxil;
			size = dxil_size;
			break;
		case bgfx::RendererType::Vulkan:
			data = spv;
			size = spv_size;
			break;
		default:
			return BGFX_INVALID_HANDLE;
	}

	if (data == nullptr || size == 0) {
		return BGFX_INVALID_HANDLE;
	}
	return(bgfx::createShader(bgfx::makeRef(data, size)));
}

bgfx::ProgramHandle Create_Quad_Program(uint8_t const * fs_dxbc, uint32_t fs_dxbc_size, uint8_t const * fs_dxil, uint32_t fs_dxil_size, uint8_t const * fs_spv, uint32_t fs_spv_size)
{
	bgfx::ShaderHandle vs = Load_Shader(
		vs_glow_dxbc, sizeof(vs_glow_dxbc),
		vs_glow_dxil, sizeof(vs_glow_dxil),
		vs_glow_spv, sizeof(vs_glow_spv));
	bgfx::ShaderHandle fs = Load_Shader(
		fs_dxbc, fs_dxbc_size,
		fs_dxil, fs_dxil_size,
		fs_spv, fs_spv_size);

	if (bgfx::isValid(vs) && bgfx::isValid(fs)) {
		return(bgfx::createProgram(vs, fs, true));
	}
	if (bgfx::isValid(vs)) {
		bgfx::destroy(vs);
	}
	if (bgfx::isValid(fs)) {
		bgfx::destroy(fs);
	}
	return BGFX_INVALID_HANDLE;
}
#endif

void Destroy_Overlay(OverlayLayer & layer)
{
	if (bgfx::isValid(layer.Tex)) {
		bgfx::destroy(layer.Tex);
		layer.Tex = BGFX_INVALID_HANDLE;
	}
	layer.TexW = 0;
	layer.TexH = 0;
	layer.X = 0;
	layer.Y = 0;
	layer.W = 0;
	layer.H = 0;
	layer.Visible = false;
}

void Update_Overlay(OverlayLayer & layer, int x, int y, int width, int height, uint8_t const * rgba_premul)
{
	if (!_Active || width <= 0 || height <= 0 || rgba_premul == nullptr) {
		layer.Visible = false;
		return;
	}

	uint64_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	if (!bgfx::isValid(layer.Tex) || layer.TexW != width || layer.TexH != height) {
		if (bgfx::isValid(layer.Tex)) {
			bgfx::destroy(layer.Tex);
			layer.Tex = BGFX_INVALID_HANDLE;
		}
		layer.Tex = bgfx::createTexture2D((uint16_t)width, (uint16_t)height, false, 1, bgfx::TextureFormat::RGBA8, point);
		if (!bgfx::isValid(layer.Tex)) {
			layer.TexW = 0;
			layer.TexH = 0;
			layer.Visible = false;
			return;
		}
		layer.TexW = width;
		layer.TexH = height;
	}

	bgfx::updateTexture2D(layer.Tex, 0, 0, 0, 0, (uint16_t)width, (uint16_t)height,
		bgfx::copy(rgba_premul, (uint32_t)((size_t)width * (size_t)height * 4u)));
	layer.X = x;
	layer.Y = y;
	layer.W = width;
	layer.H = height;
	layer.Visible = true;
}

void Destroy_Stream_Resources(void)
{
	if (bgfx::isValid(_Target)) {
		bgfx::destroy(_Target);
		_Target = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_FilterTarget)) {
		bgfx::destroy(_FilterTarget);
		_FilterTarget = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_CasTarget)) {
		bgfx::destroy(_CasTarget);
		_CasTarget = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_FallbackTex)) {
		bgfx::destroy(_FallbackTex);
		_FallbackTex = BGFX_INVALID_HANDLE;
	}
	_FallbackW = 0;
	_FallbackH = 0;
	if (bgfx::isValid(_ReadTex)) {
		bgfx::destroy(_ReadTex);
		_ReadTex = BGFX_INVALID_HANDLE;
	}
	for (int i = 0; i < SLOTS; i++) {
		if (bgfx::isValid(_IndexTex[i])) {
			bgfx::destroy(_IndexTex[i]);
			_IndexTex[i] = BGFX_INVALID_HANDLE;
		}
		if (bgfx::isValid(_PersistIdTex[i])) {
			bgfx::destroy(_PersistIdTex[i]);
			_PersistIdTex[i] = BGFX_INVALID_HANDLE;
		}
		if (bgfx::isValid(_CodebookTex[i])) {
			bgfx::destroy(_CodebookTex[i]);
			_CodebookTex[i] = BGFX_INVALID_HANDLE;
		}
		_CodebookGen[i] = 0xFFFFFFFFu;
	}
	Destroy_Overlay(_Caption);
	Destroy_Overlay(_Skip);
	GpuSpan_Release_Stream();
	_BlocksWide = 0;
	_BlocksHigh = 0;
	_NextSlot = 0;
	_LastPersistSlot = 0;
	_SourceKind = SRC_NONE;
	_RawSubmittedThisPresent = false;
	_SpanValid = false;
	_SpanVariant = -1;
	_PersistBytes.clear();
}

bool Create_Stream_Resources(int blocks_wide, int blocks_high)
{
	Destroy_Stream_Resources();

	uint64_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;

	_Target = bgfx::createFrameBuffer((uint16_t)_Width, (uint16_t)_Height, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_RT | point);
	if (!bgfx::isValid(_Target)) {
		return(false);
	}

	for (int i = 0; i < SLOTS; i++) {
		_IndexTex[i] = bgfx::createTexture2D((uint16_t)blocks_wide, (uint16_t)blocks_high, false, 1, bgfx::TextureFormat::RG8, point);
		_PersistIdTex[i] = bgfx::createTexture2D((uint16_t)blocks_wide, (uint16_t)blocks_high, false, 1, bgfx::TextureFormat::RGBA8, point);
		_CodebookTex[i] = bgfx::createTexture2D((uint16_t)CB_WIDTH, (uint16_t)CB_ROWS, false, 1, bgfx::TextureFormat::RGBA8, point);
		if (!bgfx::isValid(_IndexTex[i]) || !bgfx::isValid(_PersistIdTex[i]) || !bgfx::isValid(_CodebookTex[i])) {
			Destroy_Stream_Resources();
			return(false);
		}
	}

	if (_Parity && _CanRead) {
		_ReadTex = bgfx::createTexture2D((uint16_t)_Width, (uint16_t)_Height, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK);
		if (!bgfx::isValid(_ReadTex)) {
			_CanRead = false;
		}
	}

	_BlocksWide = blocks_wide;
	_BlocksHigh = blocks_high;
	_PersistBytes.assign((size_t)blocks_wide * (size_t)blocks_high * 4u, 0);
	_ClearPending = true;
	return(true);
}

bool Ensure_Restore_Targets(void)
{
	if (bgfx::isValid(_FilterTarget) && bgfx::isValid(_CasTarget)) {
		return(true);
	}
	uint64_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	if (!bgfx::isValid(_FilterTarget)) {
		_FilterTarget = bgfx::createFrameBuffer((uint16_t)_Width, (uint16_t)_Height, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_RT | point);
	}
	if (!bgfx::isValid(_CasTarget)) {
		_CasTarget = bgfx::createFrameBuffer((uint16_t)_Width, (uint16_t)_Height, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_RT | point);
	}
	return(bgfx::isValid(_FilterTarget) && bgfx::isValid(_CasTarget));
}

void Build_Projection(float * result, int width, int height)
{
	bool const homogeneous = bgfx::getCaps()->homogeneousDepth;
	float const depthnear = 0.0f;
	float const depthfar = 1000.0f;

	std::memset(result, 0, sizeof(float) * 16);
	result[0] = 2.0f / (float)width;
	result[5] = -2.0f / (float)height;
	result[10] = homogeneous ? 2.0f / (depthfar - depthnear) : 1.0f / (depthfar - depthnear);
	result[12] = -1.0f;
	result[13] = 1.0f;
	result[14] = homogeneous ? -(depthfar + depthnear) / (depthfar - depthnear) : -depthnear / (depthfar - depthnear);
	result[15] = 1.0f;
}

bool Alloc_Quad(bgfx::TransientVertexBuffer & tvb, bgfx::TransientIndexBuffer & tib, float x0, float y0, float x1, float y1, bool flipv)
{
	if (TransientBuf::Avail_Vertices(4, _Layout) < 4 || TransientBuf::Avail_Indices(6) < 6) {
		return(false);
	}
	float const v0 = flipv ? 1.0f : 0.0f;
	float const v1 = flipv ? 0.0f : 1.0f;
	Vertex const quad[4] = {
		{ x0, y0, 0.0f, v0, 0, 0, 0, 0, 1, 1, 1, 1 },
		{ x1, y0, 1.0f, v0, 0, 0, 0, 0, 1, 1, 1, 1 },
		{ x1, y1, 1.0f, v1, 0, 0, 0, 0, 1, 1, 1, 1 },
		{ x0, y1, 0.0f, v1, 0, 0, 0, 0, 1, 1, 1, 1 }
	};
	bgfx::allocTransientVertexBuffer(&tvb, 4, _Layout);
	bgfx::allocTransientIndexBuffer(&tib, 6);
	std::memcpy(tvb.data, quad, sizeof(quad));
	uint16_t * indices = reinterpret_cast<uint16_t *>(tib.data);
	indices[0] = 0;
	indices[1] = 1;
	indices[2] = 2;
	indices[3] = 0;
	indices[4] = 2;
	indices[5] = 3;
	return(true);
}

void Submit_Overlay_Layer(OverlayLayer const & layer)
{
	if (!layer.Visible || !bgfx::isValid(layer.Tex) || layer.W <= 0 || layer.H <= 0) {
		return;
	}
	bgfx::TransientVertexBuffer tvb;
	bgfx::TransientIndexBuffer tib;
	if (!Alloc_Quad(tvb, tib, (float)layer.X, (float)layer.Y, (float)(layer.X + layer.W), (float)(layer.Y + layer.H), false)) {
		return;
	}
	float const present_params[4] = { (float)layer.W, (float)layer.H, -1.0f, 0.0f };
	float const scan_params[4] = { 1.0f, 1.0f, 0.0f, 0.0f };
	uint64_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	uint64_t const state = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A
		| BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA);

	bgfx::setVertexBuffer(0, &tvb);
	bgfx::setIndexBuffer(&tib);
	bgfx::setTexture(0, _ColorSampler, layer.Tex, point);
	bgfx::setUniform(_PresentParams, present_params);
	bgfx::setUniform(_ScanParams, scan_params);
	bgfx::setState(state);
	bgfx::submit(_ShowView, _PresentProg);
}

void Finish_If_Drained(void)
{
	if (!_Finishing) {
		return;
	}
	for (int i = 0; i < PENDING; i++) {
		if (_Pend[i].Used) {
			return;
		}
	}

	DebugString("[MOVIE_PARITY] %s frames=%u checked=%u mismatched=%u skipped=%u unsupported=%u flipped=%u readback=%s\n",
		_Name.c_str(), _Frames, _Checked, _Mismatched, _Skipped, _Unsupported, _Flipped, _CanRead ? "yes" : "no");

	Destroy_Stream_Resources();
	_Finishing = false;
	_Parity = false;
}

// Compares one read-back with its CPU picture. Returns the number of differing pixels, reading
// the GPU rows from the top, or from the bottom when flipped.
uint32_t Compare(Readback const & r, bool flipped, int * first_x, int * first_y)
{
	uint32_t bad = 0;

	for (int y = 0; y < r.Height; y++) {
		int const gy = flipped ? (r.Height - 1 - y) : y;
		uint16_t const * cpu = r.Cpu.data() + (size_t)y * (size_t)r.Width;
		uint8_t const * gpu = r.Gpu.data() + (size_t)gy * (size_t)r.Width * 4u;

		for (int x = 0; x < r.Width; x++) {
			uint32_t const p = cpu[x];
			uint32_t pr;
			uint32_t pg;
			uint32_t pb = p & 0x1Fu;
			if (r.Rgb555) {
				pr = (p >> 10) & 0x1Fu;
				pg = ((p >> 5) & 0x1Fu) << 1;
			} else {
				pr = (p >> 11) & 0x1Fu;
				pg = (p >> 5) & 0x3Fu;
			}

			uint8_t const * g = gpu + (size_t)x * 4u;
			uint32_t const gr = g[0] >> 3;
			uint32_t const gg = (uint32_t)(g[1] >> 3) << 1;
			uint32_t const gb = g[2] >> 3;

			if (pr != gr || pg != gg || pb != gb) {
				if (bad == 0 && first_x != nullptr) {
					*first_x = x;
					*first_y = y;
				}
				bad++;
			}
		}
	}
	return(bad);
}

}	// namespace


bool GpuMovie_Init(void)
{
	if (_Initialized) {
		return(_Ready);
	}
	_Initialized = true;

	for (int i = 0; i < SLOTS; i++) {
		_IndexTex[i] = BGFX_INVALID_HANDLE;
		_PersistIdTex[i] = BGFX_INVALID_HANDLE;
		_CodebookTex[i] = BGFX_INVALID_HANDLE;
		_CodebookGen[i] = 0xFFFFFFFFu;
	}

#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
	_Layout.begin()
		.add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord1, 4, bgfx::AttribType::Float)
		.add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Float)
		.end();

	_Prog = Create_Quad_Program(
		fs_vqa_decode_dxbc, sizeof(fs_vqa_decode_dxbc),
		fs_vqa_decode_dxil, sizeof(fs_vqa_decode_dxil),
		fs_vqa_decode_spv, sizeof(fs_vqa_decode_spv));
	_RestoreProg = Create_Quad_Program(
		fs_vqa_restore_dxbc, sizeof(fs_vqa_restore_dxbc),
		fs_vqa_restore_dxil, sizeof(fs_vqa_restore_dxil),
		fs_vqa_restore_spv, sizeof(fs_vqa_restore_spv));
	_PresentProg = Create_Quad_Program(
		fs_vqa_present_dxbc, sizeof(fs_vqa_present_dxbc),
		fs_vqa_present_dxil, sizeof(fs_vqa_present_dxil),
		fs_vqa_present_spv, sizeof(fs_vqa_present_spv));

	if (bgfx::isValid(_Prog) && bgfx::isValid(_RestoreProg) && bgfx::isValid(_PresentProg)) {
		_IndexSampler = bgfx::createUniform("s_vqaIndex", bgfx::UniformType::Sampler);
		_CodebookSampler = bgfx::createUniform("s_vqaCodebook", bgfx::UniformType::Sampler);
		_Geometry = bgfx::createUniform("u_vqaGeom", bgfx::UniformType::Vec4);

		_FrameSampler = bgfx::createUniform("s_vqaFrame", bgfx::UniformType::Sampler);
		_BlockIdSampler = bgfx::createUniform("s_vqaBlockId", bgfx::UniformType::Sampler);
		_RestoreParams = bgfx::createUniform("u_vqaRestore", bgfx::UniformType::Vec4);
		_SizeParams = bgfx::createUniform("u_vqaSize", bgfx::UniformType::Vec4);
		_PassParams = bgfx::createUniform("u_vqaPass", bgfx::UniformType::Vec4);

		_ColorSampler = bgfx::createUniform("s_vqaColor", bgfx::UniformType::Sampler);
		_PresentParams = bgfx::createUniform("u_vqaPresent", bgfx::UniformType::Vec4);
		_ScanParams = bgfx::createUniform("u_vqaScan", bgfx::UniformType::Vec4);
		GpuSpan_Init();
		_Ready = true;
	} else {
		if (bgfx::isValid(_Prog)) {
			bgfx::destroy(_Prog);
			_Prog = BGFX_INVALID_HANDLE;
		}
		if (bgfx::isValid(_RestoreProg)) {
			bgfx::destroy(_RestoreProg);
			_RestoreProg = BGFX_INVALID_HANDLE;
		}
		if (bgfx::isValid(_PresentProg)) {
			bgfx::destroy(_PresentProg);
			_PresentProg = BGFX_INVALID_HANDLE;
		}
	}
#endif

	return(_Ready);
}


void GpuMovie_Shutdown(void)
{
	if (!_Initialized) {
		return;
	}

	Destroy_Stream_Resources();
	GpuSpan_Shutdown();

	if (bgfx::isValid(_Prog)) {
		bgfx::destroy(_Prog);
		_Prog = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_RestoreProg)) {
		bgfx::destroy(_RestoreProg);
		_RestoreProg = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_PresentProg)) {
		bgfx::destroy(_PresentProg);
		_PresentProg = BGFX_INVALID_HANDLE;
	}
	bgfx::UniformHandle * uniforms[] = {
		&_IndexSampler, &_CodebookSampler, &_Geometry,
		&_FrameSampler, &_BlockIdSampler, &_RestoreParams, &_SizeParams, &_PassParams,
		&_ColorSampler, &_PresentParams, &_ScanParams,
	};
	for (bgfx::UniformHandle * u : uniforms) {
		if (bgfx::isValid(*u)) {
			bgfx::destroy(*u);
			*u = BGFX_INVALID_HANDLE;
		}
	}

	for (Readback & r : _Pend) {
		r.Used = false;
	}
	_Active = false;
	_Armed = false;
	_Finishing = false;
	_Ready = false;
	_Initialized = false;
}


void GpuMovie_Set_Views(uint16_t decode_view, uint16_t restore_view, uint16_t cas_view, uint16_t show_view, uint16_t read_view)
{
	_View = decode_view;
	_RestoreView = restore_view;
	_CasView = cas_view;
	_ShowView = show_view;
	_ReadView = read_view;
}


bool GpuMovie_Available(void)
{
	return(_Initialized && _Ready
		&& _View != 0xFFFF && _RestoreView != 0xFFFF && _CasView != 0xFFFF
		&& _ShowView != 0xFFFF && _ReadView != 0xFFFF);
}


bool GpuMovie_Busy(void)
{
	return(_Active || _Finishing);
}


bool GpuMovie_Is_Active(void)
{
	return(_Active);
}


bool GpuMovie_Begin(char const * name, int width, int height, bool parity)
{
	if (!GpuMovie_Available() || _Active || width <= 0 || height <= 0 || width > 4096 || height > 4096) {
		return(false);
	}

	// A read-back still in flight belongs to the movie before this one. Its buffer stays reserved
	// until bgfx has written it, and its result is not counted.
	if (_Finishing) {
		DebugString("[MOVIE_PARITY] %s frames=%u checked=%u mismatched=%u skipped=%u unsupported=%u flipped=%u readback=%s (cut short)\n",
			_Name.c_str(), _Frames, _Checked, _Mismatched, _Skipped, _Unsupported, _Flipped, _CanRead ? "yes" : "no");
	}
	for (Readback & r : _Pend) {
		r.Tainted = true;
	}
	_Finishing = false;
	Destroy_Stream_Resources();

	_Name = (name != nullptr) ? name : "";
	_Width = width;
	_Height = height;
	_BlockW = 4;
	_BlockH = 4;
	_Parity = parity;
	_CanRead = parity
		&& (bgfx::getCaps()->supported & BGFX_CAPS_TEXTURE_BLIT) != 0
		&& (bgfx::getCaps()->supported & BGFX_CAPS_TEXTURE_READ_BACK) != 0;

	_Frames = 0;
	_Checked = 0;
	_Mismatched = 0;
	_Skipped = 0;
	_Unsupported = 0;
	_Flipped = 0;
	_LoggedMismatch = false;
	_SubmitsThisFrame = 0;
	_SubmittedSinceCheck = false;
	_RawSubmittedThisPresent = false;
	_BlitIndex = -1;
	_PresentX = 0;
	_PresentY = 0;
	_PresentW = 0;
	_PresentH = 0;
	_FilterMode = MovieView::FILTER_RESTORE;
	_ScanlineStrength = 0.0f;
	_Armed = false;
	_Active = true;
	return(true);
}


void GpuMovie_Submit(VqaRawFrame const & frame)
{
	if (!_Active) {
		return;
	}
	_Frames++;

	int const blocks = frame.BlocksPerRow * frame.Rows;
	bool const fits = frame.Width == _Width && frame.Height == _Height && blocks > 0
		&& frame.BlockWidth == 4 && (frame.BlockHeight == 4 || frame.BlockHeight == 2)
		&& (size_t)frame.CodebookWords <= (size_t)CB_WIDTH * (size_t)CB_ROWS
		&& frame.Codebook != nullptr && frame.Entries != nullptr;

	if (!fits || _SubmitsThisFrame >= SLOTS) {
		_Unsupported++;
		return;
	}

	if (!bgfx::isValid(_Target) || _BlocksWide != frame.BlocksPerRow || _BlocksHigh != frame.Rows) {
		if (!Create_Stream_Resources(frame.BlocksPerRow, frame.Rows)) {
			_Unsupported++;
			return;
		}
	}

	// A comparison queued earlier in this bgfx frame would now read a target with two frames in it.
	if (_BlitIndex >= 0) {
		_Pend[_BlitIndex].Tainted = true;
	}

	int const slot = _NextSlot;
	_NextSlot = (_NextSlot + 1) % SLOTS;
	_LastPersistSlot = slot;
	_SubmitsThisFrame++;
	_BlockW = frame.BlockWidth;
	_BlockH = frame.BlockHeight;

	uint32_t const gen_tag = frame.CodebookGeneration + 1u;
	uint8_t const gen_lo = (uint8_t)(gen_tag & 0xFFu);
	uint8_t const gen_hi = (uint8_t)((gen_tag >> 8) & 0xFFu);

	_IndexBytes.resize((size_t)blocks * 2u);
	for (int i = 0; i < blocks; i++) {
		uint32_t value = frame.Entries[i];
		if (value != VQA_RAW_KEEP) {
			uint8_t * pb = _PersistBytes.data() + (size_t)i * 4u;
			pb[0] = (uint8_t)(value & 0xFFu);
			pb[1] = (uint8_t)((value >> 8) & 0xFFu);
			pb[2] = gen_lo;
			pb[3] = gen_hi;
			if (frame.Masked != nullptr && frame.Masked[i] != 0) {
				value |= 0x8000u;
			}
		}
		_IndexBytes[(size_t)i * 2] = (uint8_t)(value & 0xFFu);
		_IndexBytes[(size_t)i * 2 + 1] = (uint8_t)(value >> 8);
	}
	bgfx::updateTexture2D(_IndexTex[slot], 0, 0, 0, 0, (uint16_t)frame.BlocksPerRow, (uint16_t)frame.Rows,
		bgfx::copy(_IndexBytes.data(), (uint32_t)_IndexBytes.size()));
	bgfx::updateTexture2D(_PersistIdTex[slot], 0, 0, 0, 0, (uint16_t)frame.BlocksPerRow, (uint16_t)frame.Rows,
		bgfx::copy(_PersistBytes.data(), (uint32_t)_PersistBytes.size()));

	if (_CodebookGen[slot] != frame.CodebookGeneration) {
		int const rows = (int)((frame.CodebookWords + CB_WIDTH - 1) / CB_WIDTH);
		_CodebookBytes.assign((size_t)rows * CB_WIDTH * 4u, 0);
		Vqa_Codebook_To_Rgba8(frame.Codebook, frame.CodebookWords, _CodebookBytes.data());
		if (rows > 0) {
			bgfx::updateTexture2D(_CodebookTex[slot], 0, 0, 0, 0, (uint16_t)CB_WIDTH, (uint16_t)rows,
				bgfx::copy(_CodebookBytes.data(), (uint32_t)_CodebookBytes.size()));
		}
		_CodebookGen[slot] = frame.CodebookGeneration;
	}

	float projection[16];
	Build_Projection(projection, _Width, _Height);
	bgfx::setViewFrameBuffer(_View, _Target);
	bgfx::setViewRect(_View, 0, 0, (uint16_t)_Width, (uint16_t)_Height);
	bgfx::setViewTransform(_View, nullptr, projection);
	bgfx::setViewMode(_View, bgfx::ViewMode::Sequential);
	if (_ClearPending) {
		bgfx::setViewClear(_View, BGFX_CLEAR_COLOR, 0x000000FF);
		_ClearSet = true;
	} else {
		bgfx::setViewClear(_View, BGFX_CLEAR_NONE);
	}

	bgfx::TransientVertexBuffer tvb;
	bgfx::TransientIndexBuffer tib;
	if (Alloc_Quad(tvb, tib, 0.0f, 0.0f, (float)_Width, (float)_Height, false)) {
		float const geometry[4] = { (float)frame.BlockWidth, (float)frame.BlockHeight, 0.0f, 0.0f };
		uint64_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;

		bgfx::setVertexBuffer(0, &tvb);
		bgfx::setIndexBuffer(&tib);
		bgfx::setTexture(0, _IndexSampler, _IndexTex[slot], point);
		bgfx::setTexture(1, _CodebookSampler, _CodebookTex[slot], point);
		bgfx::setUniform(_Geometry, geometry);
		bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
		bgfx::submit(_View, _Prog);
	}

	_SourceKind = SRC_VQA4;
	_DecodeSerial++;
	_SubmittedSinceCheck = true;
	_RawSubmittedThisPresent = true;
}


bool GpuMovie_Raw_Submitted_This_Present(void)
{
	return(_Active && _RawSubmittedThisPresent);
}


bool GpuMovie_Upload_Fallback(uint16_t const * pixels, int pitch_pixels, int width, int height, bool rgb555)
{
	if (!_Active || pixels == nullptr || width <= 0 || height <= 0 || width > 4096 || height > 4096) {
		return(false);
	}

	uint64_t const linear = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	if (!bgfx::isValid(_FallbackTex) || _FallbackW != width || _FallbackH != height) {
		if (bgfx::isValid(_FallbackTex)) {
			bgfx::destroy(_FallbackTex);
			_FallbackTex = BGFX_INVALID_HANDLE;
		}
		_FallbackTex = bgfx::createTexture2D((uint16_t)width, (uint16_t)height, false, 1, bgfx::TextureFormat::RGBA8, linear);
		if (!bgfx::isValid(_FallbackTex)) {
			_FallbackW = 0;
			_FallbackH = 0;
			return(false);
		}
		_FallbackW = width;
		_FallbackH = height;
	}

	_FallbackBytes.resize((size_t)width * (size_t)height * 4u);
	for (int y = 0; y < height; y++) {
		uint16_t const * src = pixels + (ptrdiff_t)y * pitch_pixels;
		uint8_t * dst = _FallbackBytes.data() + (size_t)y * (size_t)width * 4u;
		for (int x = 0; x < width; x++) {
			uint32_t const p = src[x];
			uint32_t r;
			uint32_t g;
			uint32_t b = p & 0x1Fu;
			if (rgb555) {
				r = (p >> 10) & 0x1Fu;
				g = (p >> 5) & 0x1Fu;
				dst[x * 4 + 0] = (uint8_t)((r << 3) | (r >> 2));
				dst[x * 4 + 1] = (uint8_t)((g << 3) | (g >> 2));
				dst[x * 4 + 2] = (uint8_t)((b << 3) | (b >> 2));
			} else {
				r = (p >> 11) & 0x1Fu;
				g = (p >> 5) & 0x3Fu;
				dst[x * 4 + 0] = (uint8_t)((r << 3) | (r >> 2));
				dst[x * 4 + 1] = (uint8_t)((g << 2) | (g >> 4));
				dst[x * 4 + 2] = (uint8_t)((b << 3) | (b >> 2));
			}
			dst[x * 4 + 3] = 255;
		}
	}

	bgfx::updateTexture2D(_FallbackTex, 0, 0, 0, 0, (uint16_t)width, (uint16_t)height,
		bgfx::copy(_FallbackBytes.data(), (uint32_t)_FallbackBytes.size()));
	_Width = width;
	_Height = height;
	_SourceKind = SRC_FALLBACK;
	return(true);
}


void GpuMovie_Set_Present(int dest_x, int dest_y, int dest_w, int dest_h, int filter_mode, float scanline_strength)
{
	_PresentX = dest_x;
	_PresentY = dest_y;
	_PresentW = dest_w;
	_PresentH = dest_h;
	_FilterMode = (filter_mode >= 0 && filter_mode < MovieView::FILTER_COUNT) ? filter_mode : MovieView::FILTER_RESTORE;
	_ScanlineStrength = std::clamp(scanline_strength, 0.0f, 0.35f);
}


void GpuMovie_Set_Caption_Overlay(int x, int y, int width, int height, uint8_t const * rgba_premul)
{
	Update_Overlay(_Caption, x, y, width, height, rgba_premul);
}


void GpuMovie_Clear_Caption_Overlay(void)
{
	_Caption.Visible = false;
}


void GpuMovie_Set_Skip_Overlay(int x, int y, int width, int height, uint8_t const * rgba_premul)
{
	Update_Overlay(_Skip, x, y, width, height, rgba_premul);
}


void GpuMovie_Clear_Skip_Overlay(void)
{
	_Skip.Visible = false;
}


void GpuMovie_Arm(bool armed)
{
	_Armed = armed && _Active && _SourceKind != SRC_NONE;
}


bool GpuMovie_Armed(void)
{
	return(_Armed && _Active && _SourceKind != SRC_NONE);
}


bool GpuMovie_Submit_Present(uint16_t scene_fbo_idx, int frame_w, int frame_h)
{
	if (!GpuMovie_Available() || !_Active || _SourceKind == SRC_NONE || frame_w <= 0 || frame_h <= 0 || _PresentW <= 0 || _PresentH <= 0) {
		return(false);
	}

	bgfx::TextureHandle src_tex = BGFX_INVALID_HANDLE;
	int src_w = _Width;
	int src_h = _Height;
	bool src_is_rt = false;
	uint64_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	uint64_t const linear = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;

	if (_SourceKind == SRC_VQA4 && bgfx::isValid(_Target)) {
		src_tex = bgfx::getTexture(_Target);
		src_is_rt = true;

		bool const want_ai = MovieView::Filter_Uses_Ai(_FilterMode) && GpuSpan_Available();
		int const ai_variant = MovieView::Filter_Ai_Variant(_FilterMode);
		bool const ai_cached = want_ai && _SpanValid && _SpanSerial == _DecodeSerial && _SpanVariant == ai_variant;
		bool ai_ok = false;

		if (ai_cached && bgfx::isValid(_FilterTarget)) {
			bgfx::setViewFrameBuffer(_CasView, BGFX_INVALID_HANDLE);
			bgfx::TextureHandle const span_tex = GpuSpan_Run(_CasView, bgfx::getTexture(_FilterTarget), _Width, _Height, ai_variant, false);
			if (bgfx::isValid(span_tex)) {
				src_tex = span_tex;
				src_w = _Width * 4;
				src_h = _Height * 4;
				src_is_rt = false;
				ai_ok = true;
			}
		}

		if (!ai_ok && MovieView::Filter_Uses_Restore(_FilterMode)
			&& bgfx::isValid(_PersistIdTex[_LastPersistSlot])
			&& Ensure_Restore_Targets()) {
			float native_proj[16];
			Build_Projection(native_proj, _Width, _Height);

			// Pass 1: optional RGB555 Bayer de-dither + persistent-block-ID VPTR seam deblock.
			bgfx::setViewFrameBuffer(_RestoreView, _FilterTarget);
			bgfx::setViewRect(_RestoreView, 0, 0, (uint16_t)_Width, (uint16_t)_Height);
			bgfx::setViewTransform(_RestoreView, nullptr, native_proj);
			bgfx::setViewClear(_RestoreView, BGFX_CLEAR_NONE);
			bgfx::setViewMode(_RestoreView, bgfx::ViewMode::Sequential);

			bgfx::TransientVertexBuffer tvb;
			bgfx::TransientIndexBuffer tib;
			if (Alloc_Quad(tvb, tib, 0.0f, 0.0f, (float)_Width, (float)_Height, false)) {
				float const restore_params[4] = {
					(float)_BlockW,
					(float)_BlockH,
					MovieView::DEBLOCK_STRENGTH,
					MovieView::Filter_Uses_DeDither(_FilterMode) ? MovieView::DEDITH_STRENGTH : 0.0f
				};
				float const size_params[4] = {
					(float)_Width,
					(float)_Height,
					MovieView::EDGE_CUTOFF,
					MovieView::DEDITH_THRESHOLD
				};
				float const pass0[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

				bgfx::setVertexBuffer(0, &tvb);
				bgfx::setIndexBuffer(&tib);
				bgfx::setTexture(0, _FrameSampler, bgfx::getTexture(_Target), point);
				bgfx::setTexture(1, _BlockIdSampler, _PersistIdTex[_LastPersistSlot], point);
				bgfx::setUniform(_RestoreParams, restore_params);
				bgfx::setUniform(_SizeParams, size_params);
				bgfx::setUniform(_PassParams, pass0);
				bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
				bgfx::submit(_RestoreView, _RestoreProg);
			}

			if (want_ai) {
				bgfx::setViewFrameBuffer(_CasView, BGFX_INVALID_HANDLE);
				bgfx::TextureHandle const span_tex = GpuSpan_Run(_CasView, bgfx::getTexture(_FilterTarget), _Width, _Height, ai_variant, true);
				if (bgfx::isValid(span_tex)) {
					_SpanValid = true;
					_SpanSerial = _DecodeSerial;
					_SpanVariant = ai_variant;
					src_tex = span_tex;
					src_w = _Width * 4;
					src_h = _Height * 4;
					src_is_rt = false;
					ai_ok = true;
				}
			}

			if (!ai_ok) {
				// Pass 2: 3x3 FidelityFX CAS at native movie resolution on the deblocked picture.
				bgfx::setViewFrameBuffer(_CasView, _CasTarget);
				bgfx::setViewRect(_CasView, 0, 0, (uint16_t)_Width, (uint16_t)_Height);
				bgfx::setViewTransform(_CasView, nullptr, native_proj);
				bgfx::setViewClear(_CasView, BGFX_CLEAR_NONE);
				bgfx::setViewMode(_CasView, bgfx::ViewMode::Sequential);

				if (Alloc_Quad(tvb, tib, 0.0f, 0.0f, (float)_Width, (float)_Height, false)) {
					float const restore_zero[4] = { (float)_BlockW, (float)_BlockH, 0.0f, 0.0f };
					float const size_params[4] = {
						(float)_Width,
						(float)_Height,
						MovieView::EDGE_CUTOFF,
						MovieView::DEDITH_THRESHOLD
					};
					float const pass1[4] = { 1.0f, MovieView::CAS_SHARPEN, 0.0f, 0.0f };

					bgfx::setVertexBuffer(0, &tvb);
					bgfx::setIndexBuffer(&tib);
					bgfx::setTexture(0, _FrameSampler, bgfx::getTexture(_FilterTarget), point);
					bgfx::setTexture(1, _BlockIdSampler, _PersistIdTex[_LastPersistSlot], point);
					bgfx::setUniform(_RestoreParams, restore_zero);
					bgfx::setUniform(_SizeParams, size_params);
					bgfx::setUniform(_PassParams, pass1);
					bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
					bgfx::submit(_CasView, _RestoreProg);
				}

				src_tex = bgfx::getTexture(_CasTarget);
				src_w = _Width;
				src_h = _Height;
				src_is_rt = true;
			}
		}
	} else if (_SourceKind == SRC_FALLBACK && bgfx::isValid(_FallbackTex)) {
		src_tex = _FallbackTex;
		src_is_rt = false;
	}

	if (!bgfx::isValid(src_tex)) {
		return(false);
	}

	// Pass 3: upscale movie into the scene target over black bars, then composite native-res overlays.
	float scene_proj[16];
	Build_Projection(scene_proj, frame_w, frame_h);
	bgfx::FrameBufferHandle const scene_fbo = { scene_fbo_idx };
	bgfx::setViewFrameBuffer(_ShowView, scene_fbo);
	bgfx::setViewRect(_ShowView, 0, 0, (uint16_t)frame_w, (uint16_t)frame_h);
	bgfx::setViewTransform(_ShowView, nullptr, scene_proj);
	bgfx::setViewClear(_ShowView, BGFX_CLEAR_COLOR, 0x000000FF);
	bgfx::setViewMode(_ShowView, bgfx::ViewMode::Sequential);

	bool const flipv = src_is_rt && bgfx::getCaps()->originBottomLeft;
	bool const use_catmull = (_FilterMode != MovieView::FILTER_SHARP);

	bgfx::TransientVertexBuffer tvb;
	bgfx::TransientIndexBuffer tib;
	if (Alloc_Quad(tvb, tib, (float)_PresentX, (float)_PresentY, (float)(_PresentX + _PresentW), (float)(_PresentY + _PresentH), flipv)) {
		float const present_params[4] = {
			(float)src_w,
			(float)src_h,
			use_catmull ? 1.0f : 0.0f,
			0.0f
		};
		float const scan_params[4] = {
			(float)_PresentW / (float)std::max(1, src_w),
			(float)_PresentH / (float)std::max(1, src_h),
			_ScanlineStrength,
			0.0f
		};

		bgfx::setVertexBuffer(0, &tvb);
		bgfx::setIndexBuffer(&tib);
		bgfx::setTexture(0, _ColorSampler, src_tex, linear);
		bgfx::setUniform(_PresentParams, present_params);
		bgfx::setUniform(_ScanParams, scan_params);
		bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
		bgfx::submit(_ShowView, _PresentProg);
	}

	Submit_Overlay_Layer(_Skip);
	Submit_Overlay_Layer(_Caption);
	return(true);
}


void GpuMovie_End(void)
{
	if (!_Active) {
		return;
	}
	_Active = false;
	_Armed = false;

	if (_Parity) {
		_Finishing = true;
		Finish_If_Drained();
	} else {
		Destroy_Stream_Resources();
	}
}


void GpuMovie_Parity_Frame(uint16_t const * pixels, int pitch_pixels, int width, int height, bool rgb555)
{
	if (!_Active || !_Parity) {
		return;
	}

	bool const submitted = _SubmittedSinceCheck;
	_SubmittedSinceCheck = false;

	int free_slot = -1;
	for (int i = 0; i < PENDING; i++) {
		if (!_Pend[i].Used) {
			free_slot = i;
			break;
		}
	}

	if (!submitted || !_CanRead || _BlitIndex >= 0 || free_slot < 0 || !bgfx::isValid(_ReadTex)
			|| width != _Width || height != _Height || pixels == nullptr) {
		_Skipped++;
		return;
	}

	Readback & r = _Pend[free_slot];
	r.Width = width;
	r.Height = height;
	r.Rgb555 = rgb555;
	r.Cpu.resize((size_t)width * (size_t)height);
	for (int y = 0; y < height; y++) {
		std::memcpy(r.Cpu.data() + (size_t)y * (size_t)width, pixels + (ptrdiff_t)y * pitch_pixels, (size_t)width * sizeof(uint16_t));
	}
	r.Gpu.resize((size_t)width * (size_t)height * 4u);

	bgfx::TextureHandle const source = bgfx::getTexture(_Target);
	bgfx::blit(_ReadView, _ReadTex, 0, 0, source, 0, 0, (uint16_t)width, (uint16_t)height);
	r.Ready = bgfx::readTexture(_ReadTex, r.Gpu.data());
	r.Used = true;
	r.Tainted = false;
	_BlitIndex = free_slot;
}


void GpuMovie_On_Frame_End(uint32_t completed_bgfx_frame)
{
	if (!_Initialized) {
		return;
	}

	_SubmitsThisFrame = 0;
	_RawSubmittedThisPresent = false;
	_BlitIndex = -1;

	if (_ClearSet) {
		bgfx::setViewClear(_View, BGFX_CLEAR_NONE);
		_ClearSet = false;
		_ClearPending = false;
	}

	for (Readback & r : _Pend) {
		if (!r.Used || (int32_t)(completed_bgfx_frame - r.Ready) < 0) {
			continue;
		}
		r.Used = false;

		if (r.Tainted) {
			_Skipped++;
			continue;
		}

		int x = 0;
		int y = 0;
		uint32_t const bad = Compare(r, false, &x, &y);
		_Checked++;
		if (bad != 0) {
			_Mismatched++;
			if (Compare(r, true, nullptr, nullptr) == 0) {
				_Flipped++;
			}
			if (!_LoggedMismatch) {
				_LoggedMismatch = true;
				DebugString("[MOVIE_PARITY] %s first mismatch at %d,%d: %u pixels differ, cpu %04X, gpu %02X%02X%02X\n",
					_Name.c_str(), x, y, bad, (unsigned)r.Cpu[(size_t)y * (size_t)r.Width + (size_t)x],
					(unsigned)r.Gpu[((size_t)y * (size_t)r.Width + (size_t)x) * 4u],
					(unsigned)r.Gpu[((size_t)y * (size_t)r.Width + (size_t)x) * 4u + 1],
					(unsigned)r.Gpu[((size_t)y * (size_t)r.Width + (size_t)x) * 4u + 2]);
			}
		}
	}

	Finish_If_Drained();
}
