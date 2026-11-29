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
#include "transientbuf.h"

#include <bgfx/bgfx.h>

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
#endif

namespace {

// Raw frames that can be drawn between two bgfx frames, each with its own index texture.
int const SLOTS = 4;

// The codebook texture holds 131072 texels: 8192 entries of a 4x4 block, the most a 13 bit
// entry can name.
int const CB_WIDTH = 512;
int const CB_ROWS = 256;

int const PENDING = 4;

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

bool _Initialized = false;
bool _Ready = false;
bgfx::VertexLayout _Layout;
bgfx::ProgramHandle _Prog = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _IndexSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _CodebookSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _Geometry = BGFX_INVALID_HANDLE;
uint16_t _View = 0xFFFF;
uint16_t _ReadView = 0xFFFF;

bool _Active = false;
bool _Parity = false;
bool _Finishing = false;
bool _CanRead = false;
std::string _Name;

int _Width = 0;
int _Height = 0;
int _BlocksWide = 0;
int _BlocksHigh = 0;
bgfx::FrameBufferHandle _Target = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _ReadTex = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _IndexTex[SLOTS];
bgfx::TextureHandle _CodebookTex[SLOTS];
uint32_t _CodebookGen[SLOTS];

int _NextSlot = 0;
int _SubmitsThisFrame = 0;
bool _SubmittedSinceCheck = false;
bool _ClearPending = false;
bool _ClearSet = false;
int _BlitIndex = -1;

Readback _Pend[PENDING];

uint32_t _Frames = 0;
uint32_t _Checked = 0;
uint32_t _Mismatched = 0;
uint32_t _Skipped = 0;
uint32_t _Unsupported = 0;
uint32_t _Flipped = 0;
bool _LoggedMismatch = false;

std::vector<uint8_t> _IndexBytes;
std::vector<uint8_t> _CodebookBytes;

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
#endif

void Destroy_Stream_Resources(void)
{
	if (bgfx::isValid(_Target)) {
		bgfx::destroy(_Target);
		_Target = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_ReadTex)) {
		bgfx::destroy(_ReadTex);
		_ReadTex = BGFX_INVALID_HANDLE;
	}
	for (int i = 0; i < SLOTS; i++) {
		if (bgfx::isValid(_IndexTex[i])) {
			bgfx::destroy(_IndexTex[i]);
			_IndexTex[i] = BGFX_INVALID_HANDLE;
		}
		if (bgfx::isValid(_CodebookTex[i])) {
			bgfx::destroy(_CodebookTex[i]);
			_CodebookTex[i] = BGFX_INVALID_HANDLE;
		}
		_CodebookGen[i] = 0xFFFFFFFFu;
	}
	_BlocksWide = 0;
	_BlocksHigh = 0;
	_NextSlot = 0;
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
		_CodebookTex[i] = bgfx::createTexture2D((uint16_t)CB_WIDTH, (uint16_t)CB_ROWS, false, 1, bgfx::TextureFormat::RGBA8, point);
		if (!bgfx::isValid(_IndexTex[i]) || !bgfx::isValid(_CodebookTex[i])) {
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
	_ClearPending = true;
	return(true);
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

	bgfx::ShaderHandle vs = Load_Shader(
		vs_glow_dxbc, sizeof(vs_glow_dxbc),
		vs_glow_dxil, sizeof(vs_glow_dxil),
		vs_glow_spv, sizeof(vs_glow_spv));
	bgfx::ShaderHandle fs = Load_Shader(
		fs_vqa_decode_dxbc, sizeof(fs_vqa_decode_dxbc),
		fs_vqa_decode_dxil, sizeof(fs_vqa_decode_dxil),
		fs_vqa_decode_spv, sizeof(fs_vqa_decode_spv));

	if (bgfx::isValid(vs) && bgfx::isValid(fs)) {
		_Prog = bgfx::createProgram(vs, fs, true);
	} else {
		if (bgfx::isValid(vs)) {
			bgfx::destroy(vs);
		}
		if (bgfx::isValid(fs)) {
			bgfx::destroy(fs);
		}
	}

	if (bgfx::isValid(_Prog)) {
		_IndexSampler = bgfx::createUniform("s_vqaIndex", bgfx::UniformType::Sampler);
		_CodebookSampler = bgfx::createUniform("s_vqaCodebook", bgfx::UniformType::Sampler);
		_Geometry = bgfx::createUniform("u_vqaGeom", bgfx::UniformType::Vec4);
		_Ready = true;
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

	if (bgfx::isValid(_Prog)) {
		bgfx::destroy(_Prog);
		_Prog = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_IndexSampler)) {
		bgfx::destroy(_IndexSampler);
		_IndexSampler = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_CodebookSampler)) {
		bgfx::destroy(_CodebookSampler);
		_CodebookSampler = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_Geometry)) {
		bgfx::destroy(_Geometry);
		_Geometry = BGFX_INVALID_HANDLE;
	}

	for (Readback & r : _Pend) {
		r.Used = false;
	}
	_Active = false;
	_Finishing = false;
	_Ready = false;
	_Initialized = false;
}


void GpuMovie_Set_Views(uint16_t decode_view, uint16_t read_view)
{
	_View = decode_view;
	_ReadView = read_view;
}


bool GpuMovie_Available(void)
{
	return(_Initialized && _Ready && _View != 0xFFFF && _ReadView != 0xFFFF);
}


bool GpuMovie_Busy(void)
{
	return(_Active || _Finishing);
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
	_BlitIndex = -1;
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
	_SubmitsThisFrame++;

	_IndexBytes.resize((size_t)blocks * 2u);
	for (int i = 0; i < blocks; i++) {
		uint32_t value = frame.Entries[i];
		if (value != VQA_RAW_KEEP && frame.Masked != nullptr && frame.Masked[i] != 0) {
			value |= 0x8000u;
		}
		_IndexBytes[(size_t)i * 2] = (uint8_t)(value & 0xFFu);
		_IndexBytes[(size_t)i * 2 + 1] = (uint8_t)(value >> 8);
	}
	bgfx::updateTexture2D(_IndexTex[slot], 0, 0, 0, 0, (uint16_t)frame.BlocksPerRow, (uint16_t)frame.Rows,
		bgfx::copy(_IndexBytes.data(), (uint32_t)_IndexBytes.size()));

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

	if (TransientBuf::Avail_Vertices(4, _Layout) >= 4 && TransientBuf::Avail_Indices(6) >= 6) {
		float const x1 = (float)_Width;
		float const y1 = (float)_Height;
		Vertex const quad[4] = {
			{ 0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0, 0, 1, 1, 1, 1 },
			{ x1, 0.0f, 1.0f, 0.0f, 0, 0, 0, 0, 1, 1, 1, 1 },
			{ x1, y1, 1.0f, 1.0f, 0, 0, 0, 0, 1, 1, 1, 1 },
			{ 0.0f, y1, 0.0f, 1.0f, 0, 0, 0, 0, 1, 1, 1, 1 }
		};

		bgfx::TransientVertexBuffer tvb;
		bgfx::TransientIndexBuffer tib;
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

	_SubmittedSinceCheck = true;
}


void GpuMovie_End(void)
{
	if (!_Active) {
		return;
	}
	_Active = false;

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
