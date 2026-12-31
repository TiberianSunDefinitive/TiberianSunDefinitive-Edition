/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "gpuspan.h"

#include "dbgprint.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
#include "dxbc/cs_span_input.sc.bin.h"
#include "dxil/cs_span_input.sc.bin.h"
#include "spirv/cs_span_input.sc.bin.h"
#include "dxbc/cs_span_conv3x3.sc.bin.h"
#include "dxil/cs_span_conv3x3.sc.bin.h"
#include "spirv/cs_span_conv3x3.sc.bin.h"
#include "dxbc/cs_span_cat1x1.sc.bin.h"
#include "dxil/cs_span_cat1x1.sc.bin.h"
#include "spirv/cs_span_cat1x1.sc.bin.h"
#include "dxbc/cs_span_shuffle.sc.bin.h"
#include "dxil/cs_span_shuffle.sc.bin.h"
#include "spirv/cs_span_shuffle.sc.bin.h"
#endif

namespace {

int const LAYER_COUNT = 22;
uint32_t const EXPECTED_WORDS = 213360u;

// Packed uint32 word counts per layer (24 bias words + weight words), matching pack_span_weights.py.
uint32_t const LAYER_WORDS[LAYER_COUNT] = {
	888u,    // 0: conv_1 (3->48, 3x3)
	10392u,  // 1: block_1.c1
	10392u,  // 2: block_1.c2
	10392u,  // 3: block_1.c3
	10392u,  // 4: block_2.c1
	10392u,  // 5: block_2.c2
	10392u,  // 6: block_2.c3
	10392u,  // 7: block_3.c1
	10392u,  // 8: block_3.c2
	10392u,  // 9: block_3.c3
	10392u,  // 10: block_4.c1
	10392u,  // 11: block_4.c2
	10392u,  // 12: block_4.c3
	10392u,  // 13: block_5.c1
	10392u,  // 14: block_5.c2
	10392u,  // 15: block_5.c3
	10392u,  // 16: block_6.c1
	10392u,  // 17: block_6.c2
	10392u,  // 18: block_6.c3
	10392u,  // 19: conv_2
	4632u,   // 20: conv_cat (192->48, 1x1)
	10392u,  // 21: upsampler.0
};

struct SpanHeader {
	char Magic[4];
	uint32_t Version;
	float Mean[3];
	float Scale;
	uint32_t WordCount;
	uint32_t Reserved;
};

static_assert(sizeof(SpanHeader) == 32, "SpanHeader must be 32 bytes");

bool _Initialized = false;
bool _Ready = false;

bgfx::ProgramHandle _ProgInput = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _ProgConv3x3 = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _ProgCat1x1 = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _ProgShuffle = BGFX_INVALID_HANDLE;

bgfx::UniformHandle _InTexSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SpanParams = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SpanMean = BGFX_INVALID_HANDLE;

// One static buffer per Conv layer guarantees every dispatch gets a distinct RenderBind hash
// so bgfx D3D12 always emits exact UAV <-> GENERIC_READ transitions between layers.
bgfx::IndexBufferHandle _LayerWeights[LAYER_COUNT];
int _LoadedVariant = -1;
float _Mean[3] = { 0.44873047f, 0.43701172f, 0.40405273f };
float _Scale = 255.0f;

// Per-stream feature buffers (6 x W*H*24 uint32s) and 4x RGBA8 output texture, freed on stop.
bgfx::DynamicIndexBufferHandle _BufF0 = BGFX_INVALID_HANDLE;
bgfx::DynamicIndexBufferHandle _BufB1 = BGFX_INVALID_HANDLE;
bgfx::DynamicIndexBufferHandle _BufB6C1 = BGFX_INVALID_HANDLE;
bgfx::DynamicIndexBufferHandle _BufA = BGFX_INVALID_HANDLE;
bgfx::DynamicIndexBufferHandle _BufB = BGFX_INVALID_HANDLE;
bgfx::DynamicIndexBufferHandle _BufC = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _OutTex = BGFX_INVALID_HANDLE;

int _StreamW = 0;
int _StreamH = 0;
bool _HasOutput = false;
uint32_t _RunCount = 0;

#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
bgfx::ProgramHandle Create_Compute_Program(
	uint8_t const * dxbc, uint32_t dxbc_size,
	uint8_t const * dxil, uint32_t dxil_size,
	uint8_t const * spv, uint32_t spv_size)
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
	bgfx::ShaderHandle sh = bgfx::createShader(bgfx::makeRef(data, size));
	if (!bgfx::isValid(sh)) {
		return BGFX_INVALID_HANDLE;
	}
	return(bgfx::createProgram(sh, true));
}
#endif

void Destroy_Weights(void)
{
	for (int i = 0; i < LAYER_COUNT; i++) {
		if (bgfx::isValid(_LayerWeights[i])) {
			bgfx::destroy(_LayerWeights[i]);
			_LayerWeights[i] = BGFX_INVALID_HANDLE;
		}
	}
	_LoadedVariant = -1;
	_HasOutput = false;
}

bool Ensure_Weights(int variant)
{
	if (variant != 0 && variant != 1) {
		return(false);
	}
	if (_LoadedVariant == variant && bgfx::isValid(_LayerWeights[0])) {
		return(true);
	}

	Destroy_Weights();

	char const * const res_name = (variant == 1) ? "SPAN_CLEARREALITY_SOFT" : "SPAN_CLEARREALITY";
	HMODULE const mod = GetModuleHandleA(nullptr);
	HRSRC const rsrc = FindResourceA(mod, res_name, MAKEINTRESOURCEA(10));
	if (rsrc == nullptr) {
		DebugString("[GPU_SPAN] missing embedded weights resource %s\n", res_name);
		return(false);
	}
	DWORD const bytes = SizeofResource(mod, rsrc);
	HGLOBAL const glob = LoadResource(mod, rsrc);
	void const * const ptr = (glob != nullptr) ? LockResource(glob) : nullptr;
	if (ptr == nullptr || bytes < sizeof(SpanHeader)) {
		DebugString("[GPU_SPAN] failed to lock weights resource %s (%lu B)\n", res_name, (unsigned long)bytes);
		return(false);
	}

	SpanHeader hdr;
	std::memcpy(&hdr, ptr, sizeof(hdr));
	if (std::memcmp(hdr.Magic, "SPAN", 4) != 0 || hdr.Version != 1u || hdr.WordCount != EXPECTED_WORDS
		|| bytes < sizeof(SpanHeader) + (size_t)hdr.WordCount * sizeof(uint32_t)) {
		DebugString("[GPU_SPAN] invalid weights header in %s (ver=%u words=%u bytes=%lu)\n",
			res_name, hdr.Version, hdr.WordCount, (unsigned long)bytes);
		return(false);
	}

	uint32_t const * const words = reinterpret_cast<uint32_t const *>(
		reinterpret_cast<uint8_t const *>(ptr) + sizeof(SpanHeader));
	uint32_t cursor = 0;
	for (int i = 0; i < LAYER_COUNT; i++) {
		uint32_t const count = LAYER_WORDS[i];
		_LayerWeights[i] = bgfx::createIndexBuffer(
			bgfx::copy(words + cursor, count * (uint32_t)sizeof(uint32_t)),
			BGFX_BUFFER_INDEX32 | BGFX_BUFFER_COMPUTE_READ);
		if (!bgfx::isValid(_LayerWeights[i])) {
			Destroy_Weights();
			return(false);
		}
		cursor += count;
	}

	_Mean[0] = hdr.Mean[0];
	_Mean[1] = hdr.Mean[1];
	_Mean[2] = hdr.Mean[2];
	_Scale = hdr.Scale;
	_LoadedVariant = variant;
	DebugString("[GPU_SPAN] loaded %s (%u words, mean=%.4f,%.4f,%.4f)\n",
		res_name, hdr.WordCount, _Mean[0], _Mean[1], _Mean[2]);
	return(true);
}

bool Ensure_Stream_Buffers(int src_w, int src_h)
{
	if (src_w <= 0 || src_h <= 0 || src_w > 1024 || src_h > 1024) {
		return(false);
	}
	if (_StreamW == src_w && _StreamH == src_h
		&& bgfx::isValid(_OutTex) && bgfx::isValid(_BufF0)) {
		return(true);
	}

	GpuSpan_Release_Stream();

	uint32_t const words = (uint32_t)src_w * (uint32_t)src_h * 24u;
	uint16_t const rw = BGFX_BUFFER_INDEX32 | BGFX_BUFFER_COMPUTE_READ_WRITE;
	_BufF0 = bgfx::createDynamicIndexBuffer(words, rw);
	_BufB1 = bgfx::createDynamicIndexBuffer(words, rw);
	_BufB6C1 = bgfx::createDynamicIndexBuffer(words, rw);
	_BufA = bgfx::createDynamicIndexBuffer(words, rw);
	_BufB = bgfx::createDynamicIndexBuffer(words, rw);
	_BufC = bgfx::createDynamicIndexBuffer(words, rw);
	_OutTex = bgfx::createTexture2D(
		(uint16_t)(src_w * 4), (uint16_t)(src_h * 4), false, 1,
		bgfx::TextureFormat::RGBA8,
		BGFX_TEXTURE_COMPUTE_WRITE | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);

	if (!bgfx::isValid(_BufF0) || !bgfx::isValid(_BufB1) || !bgfx::isValid(_BufB6C1)
		|| !bgfx::isValid(_BufA) || !bgfx::isValid(_BufB) || !bgfx::isValid(_BufC)
		|| !bgfx::isValid(_OutTex)) {
		GpuSpan_Release_Stream();
		return(false);
	}

	_StreamW = src_w;
	_StreamH = src_h;
	_HasOutput = false;
	return(true);
}

void Dispatch_Conv3x3(
	bgfx::ViewId view,
	int layer_idx,
	bgfx::DynamicIndexBufferHandle in_buf,
	bgfx::DynamicIndexBufferHandle skip_buf,
	bgfx::DynamicIndexBufferHandle out_buf,
	int act_mode,
	int src_w,
	int src_h,
	uint32_t gx,
	uint32_t gy)
{
	float const params[4] = { (float)src_w, (float)src_h, 0.0f, (float)act_mode };
	bgfx::setUniform(_SpanParams, params);
	bgfx::setBuffer(0, in_buf, bgfx::Access::Read);
	bgfx::setBuffer(1, _LayerWeights[layer_idx], bgfx::Access::Read);
	bgfx::setBuffer(2, (act_mode == 2) ? skip_buf : in_buf, bgfx::Access::Read);
	bgfx::setBuffer(3, out_buf, bgfx::Access::Write);
	bgfx::dispatch(view, _ProgConv3x3, gx, gy, 3u);
}

}	// namespace


bool GpuSpan_Init(void)
{
	if (_Initialized) {
		return(_Ready);
	}
	_Initialized = true;
	for (int i = 0; i < LAYER_COUNT; i++) {
		_LayerWeights[i] = BGFX_INVALID_HANDLE;
	}

	bgfx::Caps const * const caps = bgfx::getCaps();
	if (caps == nullptr || (caps->supported & BGFX_CAPS_COMPUTE) == 0) {
		DebugString("[GPU_SPAN] compute shaders not supported on this renderer\n");
		return(false);
	}

#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
	_ProgInput = Create_Compute_Program(
		cs_span_input_dxbc, sizeof(cs_span_input_dxbc),
		cs_span_input_dxil, sizeof(cs_span_input_dxil),
		cs_span_input_spv, sizeof(cs_span_input_spv));
	_ProgConv3x3 = Create_Compute_Program(
		cs_span_conv3x3_dxbc, sizeof(cs_span_conv3x3_dxbc),
		cs_span_conv3x3_dxil, sizeof(cs_span_conv3x3_dxil),
		cs_span_conv3x3_spv, sizeof(cs_span_conv3x3_spv));
	_ProgCat1x1 = Create_Compute_Program(
		cs_span_cat1x1_dxbc, sizeof(cs_span_cat1x1_dxbc),
		cs_span_cat1x1_dxil, sizeof(cs_span_cat1x1_dxil),
		cs_span_cat1x1_spv, sizeof(cs_span_cat1x1_spv));
	_ProgShuffle = Create_Compute_Program(
		cs_span_shuffle_dxbc, sizeof(cs_span_shuffle_dxbc),
		cs_span_shuffle_dxil, sizeof(cs_span_shuffle_dxil),
		cs_span_shuffle_spv, sizeof(cs_span_shuffle_spv));

	if (bgfx::isValid(_ProgInput) && bgfx::isValid(_ProgConv3x3)
		&& bgfx::isValid(_ProgCat1x1) && bgfx::isValid(_ProgShuffle)) {
		_InTexSampler = bgfx::createUniform("s_inTex", bgfx::UniformType::Sampler);
		_SpanParams = bgfx::createUniform("u_spanParams", bgfx::UniformType::Vec4);
		_SpanMean = bgfx::createUniform("u_spanMean", bgfx::UniformType::Vec4);
		_Ready = true;
		DebugString("[GPU_SPAN] compute pipeline ready (renderer=%d)\n", (int)bgfx::getRendererType());
	} else {
		DebugString("[GPU_SPAN] compute program creation failed (in=%d c3=%d cat=%d shuf=%d)\n",
			bgfx::isValid(_ProgInput) ? 1 : 0,
			bgfx::isValid(_ProgConv3x3) ? 1 : 0,
			bgfx::isValid(_ProgCat1x1) ? 1 : 0,
			bgfx::isValid(_ProgShuffle) ? 1 : 0);
		GpuSpan_Shutdown();
		_Initialized = true;
	}
#endif

	return(_Ready);
}


void GpuSpan_Shutdown(void)
{
	if (!_Initialized) {
		return;
	}

	GpuSpan_Release_Stream();
	Destroy_Weights();

	bgfx::ProgramHandle * progs[] = { &_ProgInput, &_ProgConv3x3, &_ProgCat1x1, &_ProgShuffle };
	for (bgfx::ProgramHandle * p : progs) {
		if (bgfx::isValid(*p)) {
			bgfx::destroy(*p);
			*p = BGFX_INVALID_HANDLE;
		}
	}
	bgfx::UniformHandle * uniforms[] = { &_InTexSampler, &_SpanParams, &_SpanMean };
	for (bgfx::UniformHandle * u : uniforms) {
		if (bgfx::isValid(*u)) {
			bgfx::destroy(*u);
			*u = BGFX_INVALID_HANDLE;
		}
	}

	_Ready = false;
	_Initialized = false;
}


bool GpuSpan_Available(void)
{
	return(_Ready);
}


void GpuSpan_Release_Stream(void)
{
	if (_RunCount > 0) {
		DebugString("[GPU_SPAN] stream released (%dx%d -> %dx%d, runs=%u)\n",
			_StreamW, _StreamH, _StreamW * 4, _StreamH * 4, _RunCount);
		_RunCount = 0;
	}

	bgfx::DynamicIndexBufferHandle * bufs[] = { &_BufF0, &_BufB1, &_BufB6C1, &_BufA, &_BufB, &_BufC };
	for (bgfx::DynamicIndexBufferHandle * b : bufs) {
		if (bgfx::isValid(*b)) {
			bgfx::destroy(*b);
			*b = BGFX_INVALID_HANDLE;
		}
	}
	if (bgfx::isValid(_OutTex)) {
		bgfx::destroy(_OutTex);
		_OutTex = BGFX_INVALID_HANDLE;
	}
	_StreamW = 0;
	_StreamH = 0;
	_HasOutput = false;
}


bgfx::TextureHandle GpuSpan_Run(
	bgfx::ViewId view,
	bgfx::TextureHandle src_tex,
	int src_w,
	int src_h,
	int variant,
	bool force_rerun)
{
	if (!_Ready || !bgfx::isValid(src_tex)) {
		return BGFX_INVALID_HANDLE;
	}
	if (!Ensure_Weights(variant) || !Ensure_Stream_Buffers(src_w, src_h)) {
		return BGFX_INVALID_HANDLE;
	}

	if (!force_rerun && _HasOutput) {
		return(_OutTex);
	}

	uint32_t const gx = (uint32_t)((src_w + 7) / 8);
	uint32_t const gy = (uint32_t)((src_h + 7) / 8);
	uint64_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;

	bgfx::setViewMode(view, bgfx::ViewMode::Sequential);

	// Layer 0: conv_1 (3 -> 48, 3x3) -> f0
	{
		float const params[4] = { (float)src_w, (float)src_h, _Scale, 0.0f };
		float const mean[4] = { _Mean[0], _Mean[1], _Mean[2], 0.0f };
		bgfx::setUniform(_SpanParams, params);
		bgfx::setUniform(_SpanMean, mean);
		bgfx::setTexture(0, _InTexSampler, src_tex, point);
		bgfx::setBuffer(1, _LayerWeights[0], bgfx::Access::Read);
		bgfx::setBuffer(2, _BufF0, bgfx::Access::Write);
		bgfx::dispatch(view, _ProgInput, gx, gy, 1u);
	}

	// Block 1: f0 -> b1 (saved for conv_cat)
	Dispatch_Conv3x3(view,  1, _BufF0,  _BufF0,  _BufA,  1, src_w, src_h, gx, gy);
	Dispatch_Conv3x3(view,  2, _BufA,   _BufA,   _BufB,  1, src_w, src_h, gx, gy);
	Dispatch_Conv3x3(view,  3, _BufB,   _BufF0,  _BufB1, 2, src_w, src_h, gx, gy);

	// Block 2: b1 -> bufC
	Dispatch_Conv3x3(view,  4, _BufB1,  _BufB1,  _BufA,  1, src_w, src_h, gx, gy);
	Dispatch_Conv3x3(view,  5, _BufA,   _BufA,   _BufB,  1, src_w, src_h, gx, gy);
	Dispatch_Conv3x3(view,  6, _BufB,   _BufB1,  _BufC,  2, src_w, src_h, gx, gy);

	// Block 3: bufC -> bufA
	Dispatch_Conv3x3(view,  7, _BufC,   _BufC,   _BufA,  1, src_w, src_h, gx, gy);
	Dispatch_Conv3x3(view,  8, _BufA,   _BufA,   _BufB,  1, src_w, src_h, gx, gy);
	Dispatch_Conv3x3(view,  9, _BufB,   _BufC,   _BufA,  2, src_w, src_h, gx, gy);

	// Block 4: bufA -> bufC
	Dispatch_Conv3x3(view, 10, _BufA,   _BufA,   _BufC,  1, src_w, src_h, gx, gy);
	Dispatch_Conv3x3(view, 11, _BufC,   _BufC,   _BufB,  1, src_w, src_h, gx, gy);
	Dispatch_Conv3x3(view, 12, _BufB,   _BufA,   _BufC,  2, src_w, src_h, gx, gy);

	// Block 5: bufC -> bufA
	Dispatch_Conv3x3(view, 13, _BufC,   _BufC,   _BufA,  1, src_w, src_h, gx, gy);
	Dispatch_Conv3x3(view, 14, _BufA,   _BufA,   _BufB,  1, src_w, src_h, gx, gy);
	Dispatch_Conv3x3(view, 15, _BufB,   _BufC,   _BufA,  2, src_w, src_h, gx, gy);

	// Block 6: bufA -> bufC (saving block_6.c1 in b6c1 for conv_cat)
	Dispatch_Conv3x3(view, 16, _BufA,   _BufA,   _BufB6C1, 1, src_w, src_h, gx, gy);
	Dispatch_Conv3x3(view, 17, _BufB6C1, _BufB6C1, _BufB,  1, src_w, src_h, gx, gy);
	Dispatch_Conv3x3(view, 18, _BufB,   _BufA,   _BufC,    2, src_w, src_h, gx, gy);

	// Layer 19: conv_2 (48 -> 48, 3x3 linear): bufC -> bufA (f_end)
	Dispatch_Conv3x3(view, 19, _BufC,   _BufC,   _BufA,    0, src_w, src_h, gx, gy);

	// Layer 20: conv_cat (192 -> 48, 1x1) over [f0, f_end(bufA), b1, b6c1] -> bufB
	{
		float const params[4] = { (float)src_w, (float)src_h, 0.0f, 0.0f };
		bgfx::setUniform(_SpanParams, params);
		bgfx::setBuffer(0, _BufF0, bgfx::Access::Read);
		bgfx::setBuffer(1, _BufA, bgfx::Access::Read);
		bgfx::setBuffer(2, _BufB1, bgfx::Access::Read);
		bgfx::setBuffer(3, _BufB6C1, bgfx::Access::Read);
		bgfx::setBuffer(4, _LayerWeights[20], bgfx::Access::Read);
		bgfx::setBuffer(5, _BufB, bgfx::Access::Write);
		bgfx::dispatch(view, _ProgCat1x1, gx, gy, 12u);
	}

	// Layer 21: upsampler.0 (48 -> 48, 3x3 linear): bufB -> bufC
	Dispatch_Conv3x3(view, 21, _BufB, _BufB, _BufC, 0, src_w, src_h, gx, gy);

	// Final 4x DepthToSpace (CRD PixelShuffle): bufC -> _OutTex (src_w*4 x src_h*4 RGBA8)
	{
		float const params[4] = { (float)src_w, (float)src_h, 0.0f, 0.0f };
		bgfx::setUniform(_SpanParams, params);
		bgfx::setBuffer(0, _BufC, bgfx::Access::Read);
		bgfx::setImage(1, _OutTex, 0, bgfx::Access::Write, bgfx::TextureFormat::RGBA8);
		bgfx::dispatch(view, _ProgShuffle, gx, gy, 1u);
	}

	_HasOutput = true;
	_RunCount++;
	return(_OutTex);
}
