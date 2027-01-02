/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Displaced water (waterdisp.h, waterdispmath.h; docs/gpu_water_displacement.md). A pair of RGBA16F textures holds two layers of
// wave heights and each one's height a step before; every fixed step draws the blocks that hold water from one into the other
// (fs_wdstep.sc) and adds what pushed the water in that step (fs_wdpush.sc). Once a picture the heights become the slope the
// water passes read (fs_wdresolve.sc), with the crest close to each hull added at its drawn place (fs_wdsplat.sc). Nothing is
// read back, and nothing is drawn while the water is at rest.

#include "waterdisp.h"

#include "dbgprint.h"
#include "devoptions.h"
#include "frameprof.h"
#include "gpupost.h"
#include "renderjobs.h"
#include "renderprep.h"
#include "transientbuf.h"
#include "waterdispmath.h"

#include <bgfx/bgfx.h>
#include <bx/math.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE && __has_include(<dxil/fs_wdstep.sc.bin.h>) \
	&& __has_include(<dxil/fs_wdpush.sc.bin.h>) && __has_include(<dxil/fs_wdresolve.sc.bin.h>) && __has_include(<dxil/fs_wdsplat.sc.bin.h>)
#include <dxbc/vs_haze.sc.bin.h>
#include <dxil/vs_haze.sc.bin.h>
#include <spirv/vs_haze.sc.bin.h>
#include <dxbc/fs_wdstep.sc.bin.h>
#include <dxil/fs_wdstep.sc.bin.h>
#include <spirv/fs_wdstep.sc.bin.h>
#include <dxbc/fs_wdpush.sc.bin.h>
#include <dxil/fs_wdpush.sc.bin.h>
#include <spirv/fs_wdpush.sc.bin.h>
#include <dxbc/fs_wdresolve.sc.bin.h>
#include <dxil/fs_wdresolve.sc.bin.h>
#include <spirv/fs_wdresolve.sc.bin.h>
#include <dxbc/fs_wdsplat.sc.bin.h>
#include <dxil/fs_wdsplat.sc.bin.h>
#include <spirv/fs_wdsplat.sc.bin.h>
#define OPENTS_WATERDISP_SHADERS 1
#else
#define OPENTS_WATERDISP_SHADERS 0
#endif

namespace {

using namespace WaterDispMath;

constexpr int MASK_SUB = 4;
constexpr float MASK_RANGE = 4.0f;		// Cells stored as 255 (WaterDepthField::RANGE).
constexpr float EDGE_DEPTH = 0.12f;		// Cells: water beside the map's edge takes waves in like a beach.
constexpr int IDLE_FRAMES = 3600;		// Pictures without a wave before the textures go.
constexpr size_t MAX_SOURCES = 128;
constexpr size_t MAX_BLASTS = 96;

// What the waves look like. Heights are ground pixels; a hull's and a wash's are a step's.
constexpr float HULL_SLOW = 1.3f;
constexpr float HULL_FAST = 0.16f;
constexpr float HULL_FOAM = 0.05f;
constexpr float HULL_COLLAR = 0.55f;
constexpr float PRESS_SLOW = 0.30f;
constexpr float PRESS_FAST = 1.9f;
constexpr float PRESS_COLLAR = 0.40f;
constexpr float BLAST_FAST = 1.1f;		// Of its strength, a step.
constexpr float BLAST_SLOW = 1.0f;		// Of its strength, once.
constexpr float SHADING = 0.75f;
constexpr float FOAM = 0.85f;
constexpr float FOAM_KEEP = 0.978f;
constexpr float FOAM_SLOPE = 0.40f;		// Slope where a wave begins to break, and where it is all foam.
constexpr float FOAM_FULL = 0.90f;

// A dam's breach, in steps (30 a second of game time): the wall holds for a moment after the blast.
constexpr int DAM_WAIT = 14;
constexpr int BORE_STEPS = 34;
constexpr int DRAW_STEPS = 60;
constexpr int TORRENT_STEPS = 300;

struct Vertex
{
	float X, Y;
	float U, V;
	float P[4];
	float C[4];
};

struct Source
{
	enum Kind { HULL, PRESS };
	Kind What = HULL;
	uint32_t Key = 0;
	float X = 0.0f, Y = 0.0f;
	float LastX = 0.0f, LastY = 0.0f;	// Where the last step left it.
	float DirX = 1.0f, DirY = 0.0f;
	float Speed = 0.0f;					// PRESS: its strength.
	float Length = 0.5f, Width = 0.5f;	// Halves; PRESS: the radius.
};

struct Blast
{
	float X = 0.0f, Y = 0.0f;
	float Radius = 1.0f;
	float Strength = 0.0f;
	float Foam = 0.0f;
	int Step = 0;
};

struct Dam
{
	float UpX = 0.0f, UpY = 0.0f, DownX = 0.0f, DownY = 0.0f;
	float DirX = 1.0f, DirY = 0.0f;
	float Half = 1.0f;
	int Step = -DAM_WAIT;
};

struct Heard
{
	uint64_t Key = 0;
	double Until = 0.0;
};

bool _On = false;						// The last picture showed displaced water; the next one's sources are taken.
bool _Live = false;						// There are waves.
bool _Failed = false;
int _Idle = 0;
int _Quiet = 0;							// Steps since the last push.
float _Fade = 1.0f;						// How much of the waves the picture shows.
double _Clock = 0.0;
Stepper _Stepper;
Window _Window;
Box _Valid;								// Blocks whose texels a step may read.
Slots _Slots;
Reach _Reach;
int _Step = 0;							// Steps drawn since the water was level.
float _View[4] = {};						// The view's left, top, right and bottom, world pixels.
int _Side = 0;							// Texels a side of the field's textures; 0: none.
int _Now = 0;							// The state texture that holds the last step.

std::vector<Source> _Sources;			// Of the picture being drawn.
std::vector<Source> _Before;			// Of the one before.
std::vector<Blast> _Blasts;
std::vector<Dam> _Dams;
std::vector<Heard> _Heard;
size_t _HeardBefore = 0;					// How many of them came in before the last picture.

int _MaskSide = 0;
std::vector<uint8_t> _Mask;				// Water depth, 0 on land.
std::vector<uint8_t> _Wet;				// Per block: it or its rim holds water.
int _WetSide = 0;
int _MaskRow0 = 0;						// Rows still to upload.
int _MaskRow1 = -1;

std::vector<Vertex> _Quads;				// Being filled, four a quad.


void Forget(void)
{
	_Sources.clear();
	_Before.clear();
	_Blasts.clear();
	_Dams.clear();
	_Heard.clear();
	_HeardBefore = 0;
}


// Level water: every texel is another block's until a step has written it.
void Level(void)
{
	_Slots.Renew_All();
	_Valid = Box();
	_Live = false;
	_Quiet = 0;
	_Fade = 1.0f;
	_Reach.Clear();
	_Step = 0;
}


// True the first time a key is heard in that many game frames.
bool Hear(uint64_t key, double frames)
{
	for (Heard const & h : _Heard) {
		if (h.Key == key) {
			return false;
		}
	}
	_Heard.push_back({ key, _Clock + frames });
	return true;
}


void Take_Source(Source const & s)
{
	for (Source & have : _Sources) {
		if (have.Key == s.Key && have.What == s.What) {
			have = s;
			return;
		}
	}
	if (_Sources.size() < MAX_SOURCES) {
		_Sources.push_back(s);
	}
}


bool Near(float x, float y)
{
	return _Window.Side > 0 && x > float(_Window.X0 * BLOCK_CELLS) && y > float(_Window.Y0 * BLOCK_CELLS)
		&& x < float((_Window.X0 + _Window.Side) * BLOCK_CELLS) && y < float((_Window.Y0 + _Window.Side) * BLOCK_CELLS);
}


#if OPENTS_WATERDISP_SHADERS

bgfx::ProgramHandle _StepProgram = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _PushProgram = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _ResolveProgram = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _SplatProgram = BGFX_INVALID_HANDLE;
enum { U_GRID, U_BOUNDS, U_WAVE, U_KEEP, U_SHORE, U_FOAM, U_MIX, U_COUNT };
bgfx::UniformHandle _Uniforms[U_COUNT] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE,
	BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
bgfx::UniformHandle _Samplers[3] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
bgfx::VertexLayout _Layout;
bgfx::TextureHandle _State[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
bgfx::TextureHandle _Foam[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
bgfx::FrameBufferHandle _Fb[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
bgfx::TextureHandle _Shown = BGFX_INVALID_HANDLE;
bgfx::FrameBufferHandle _ShownFb = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _MaskTex = BGFX_INVALID_HANDLE;


template<typename T>
void Drop(T & handle)
{
	if (bgfx::isValid(handle)) {
		bgfx::destroy(handle);
	}
	handle = BGFX_INVALID_HANDLE;
}


void Release_Field(void)
{
	Drop(_ShownFb);
	Drop(_Shown);
	for (int i = 0; i < 2; ++i) {
		Drop(_Fb[i]);
		Drop(_State[i]);
		Drop(_Foam[i]);
	}
	Drop(_MaskTex);
	_Side = 0;
	_Idle = 0;
}


template<size_t A, size_t B, size_t C>
bgfx::ShaderHandle Load(uint8_t const (&dxbc)[A], uint8_t const (&dxil)[B], uint8_t const (&spv)[C])
{
	switch (bgfx::getRendererType()) {
		case bgfx::RendererType::Direct3D11: return bgfx::createShader(bgfx::makeRef(dxbc, uint32_t(A)));
		case bgfx::RendererType::Direct3D12: return bgfx::createShader(bgfx::makeRef(dxil, uint32_t(B)));
		case bgfx::RendererType::Vulkan: return bgfx::createShader(bgfx::makeRef(spv, uint32_t(C)));
		default: break;
	}
	return BGFX_INVALID_HANDLE;
}


bgfx::ProgramHandle Link(bgfx::ShaderHandle fragment)
{
	bgfx::ShaderHandle vertex = Load(vs_haze_dxbc, vs_haze_dxil, vs_haze_spv);
	if (bgfx::isValid(vertex) && bgfx::isValid(fragment)) {
		return bgfx::createProgram(vertex, fragment, true);
	}
	Drop(vertex);
	Drop(fragment);
	return BGFX_INVALID_HANDLE;
}


bool Ensure_Programs(void)
{
	if (_Failed) {
		return false;
	}
	if (bgfx::isValid(_StepProgram)) {
		return true;
	}
	bgfx::Caps const * caps = bgfx::getCaps();
	auto draws = [caps](bgfx::TextureFormat::Enum format) { return (caps->formats[format] & BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER) != 0; };
	if (!caps->originBottomLeft && caps->limits.maxFBAttachments >= 2 && draws(bgfx::TextureFormat::RGBA16F) && draws(bgfx::TextureFormat::R8)) {
		_StepProgram = Link(Load(fs_wdstep_dxbc, fs_wdstep_dxil, fs_wdstep_spv));
		_PushProgram = Link(Load(fs_wdpush_dxbc, fs_wdpush_dxil, fs_wdpush_spv));
		_ResolveProgram = Link(Load(fs_wdresolve_dxbc, fs_wdresolve_dxil, fs_wdresolve_spv));
		_SplatProgram = Link(Load(fs_wdsplat_dxbc, fs_wdsplat_dxil, fs_wdsplat_spv));
	}
	if (!bgfx::isValid(_StepProgram) || !bgfx::isValid(_PushProgram) || !bgfx::isValid(_ResolveProgram) || !bgfx::isValid(_SplatProgram)) {
		DebugString("[WATERDISP] not available on this renderer: the water stays as it is\n");
		_Failed = true;
		return false;
	}
	char const * const names[U_COUNT] = { "u_wdGrid", "u_wdBounds", "u_wdWave", "u_wdKeep", "u_wdShore", "u_wdFoam", "u_wdMix" };
	for (int i = 0; i < U_COUNT; ++i) {
		_Uniforms[i] = bgfx::createUniform(names[i], bgfx::UniformType::Vec4);
	}
	char const * const samplers[3] = { "s_wdState", "s_wdFoam", "s_wdMask" };
	for (int i = 0; i < 3; ++i) {
		_Samplers[i] = bgfx::createUniform(samplers[i], bgfx::UniformType::Sampler);
	}
	_Layout.begin()
		.add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord1, 4, bgfx::AttribType::Float)
		.add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Float)
		.end();
	return true;
}


bool Ensure_Field(int side)
{
	if (_Side == side && bgfx::isValid(_ShownFb)) {
		return true;
	}
	Release_Field();
	uint16_t const n = uint16_t(side);
	uint64_t const flags = BGFX_TEXTURE_RT | BGFX_SAMPLER_POINT;
	bool ok = true;
	for (int i = 0; i < 2; ++i) {
		_State[i] = bgfx::createTexture2D(n, n, false, 1, bgfx::TextureFormat::RGBA16F, flags);
		_Foam[i] = bgfx::createTexture2D(n, n, false, 1, bgfx::TextureFormat::R8, flags);
		if (bgfx::isValid(_State[i]) && bgfx::isValid(_Foam[i])) {
			bgfx::TextureHandle const both[2] = { _State[i], _Foam[i] };
			_Fb[i] = bgfx::createFrameBuffer(2, both, false);
		}
		ok = ok && bgfx::isValid(_Fb[i]);
	}
	_Shown = bgfx::createTexture2D(n, n, false, 1, bgfx::TextureFormat::RGBA16F, BGFX_TEXTURE_RT);
	if (bgfx::isValid(_Shown)) {
		_ShownFb = bgfx::createFrameBuffer(1, &_Shown, false);
	}
	_MaskTex = bgfx::createTexture2D(uint16_t(_MaskSide), uint16_t(_MaskSide), false, 1, bgfx::TextureFormat::R8,
		BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	if (!ok || !bgfx::isValid(_ShownFb) || !bgfx::isValid(_MaskTex)) {
		DebugString("[WATERDISP] no field of %d texels: the water stays as it is\n", side);
		Release_Field();
		_Failed = true;
		return false;
	}
	_Side = side;
	_MaskRow0 = 0;
	_MaskRow1 = _MaskSide - 1;
	DebugString("[WATERDISP] field of %d x %d texels\n", side, side);
	return true;
}


void Upload_Mask(void)
{
	if (_MaskRow0 > _MaskRow1) {
		return;
	}
	int const rows = _MaskRow1 - _MaskRow0 + 1;
	bgfx::updateTexture2D(_MaskTex, 0, 0, 0, uint16_t(_MaskRow0), uint16_t(_MaskSide), uint16_t(rows),
		bgfx::copy(_Mask.data() + size_t(_MaskRow0) * size_t(_MaskSide), uint32_t(rows) * uint32_t(_MaskSide)));
	_MaskRow0 = 0;
	_MaskRow1 = -1;
}


bool Block_Wet(int bx, int by)
{
	return bx >= 0 && by >= 0 && bx < _WetSide && by < _WetSide && _Wet[size_t(bx) + size_t(by) * size_t(_WetSide)] != 0;
}


// Does the block lie in the view or within so many cells of it?
bool In_View(int bx, int by, float cells)
{
	float const cell = float(BLOCK_CELLS);
	float const x0 = (float(bx - by) - 1.0f) * cell * 24.0f;
	float const y0 = float(bx + by) * cell * 12.0f;
	return x0 < _View[2] + cells * 24.0f && x0 + 2.0f * cell * 24.0f > _View[0] - cells * 24.0f
		&& y0 < _View[3] + cells * 12.0f + HIGH_CELLS * 24.0f && y0 + 2.0f * cell * 12.0f > _View[1] - cells * 12.0f;
}


// Are the block's waves stepped? Every other block is written level, and left alone once it is.
bool Block_Moves(int bx, int by)
{
	return In_View(bx, by, float(MARGIN_CELLS)) && _Reach.Has(bx, by, _Step);
}


// Is the water at a point stepped? A push on water left alone would only pile up there.
bool Moves_At(float x, float y)
{
	return Block_Moves(int(std::floor(x / float(BLOCK_CELLS))), int(std::floor(y / float(BLOCK_CELLS))));
}


void Mark_Push(float x, float y)
{
	_Reach.Push(int(std::floor(x / float(BLOCK_CELLS))), int(std::floor(y / float(BLOCK_CELLS))), _Step);
}


// A block of the field, drawn at its place in the texture.
void Add_Block(int bx, int by, bool fresh)
{
	float const x = float(Wrap(bx, _Window.Side) * BLOCK_TEXELS);
	float const y = float(Wrap(by, _Window.Side) * BLOCK_TEXELS);
	float const u = float(bx * BLOCK_TEXELS);
	float const v = float(by * BLOCK_TEXELS);
	float const b = float(BLOCK_TEXELS);
	float const f = fresh ? 1.0f : 0.0f;
	_Quads.push_back({ x, y, u, v, { f, 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f } });
	_Quads.push_back({ x + b, y, u + b, v, { f, 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f } });
	_Quads.push_back({ x + b, y + b, u + b, v + b, { f, 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f } });
	_Quads.push_back({ x, y + b, u, v + b, { f, 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f } });
}


struct Four
{
	float V[4];
};


// A shape turned along (dx, dy), its halves in cells. What crosses the texture's side goes on at the other one; a shape that
// reaches out of the window is left out, for its texels there are another place's.
void Add_Shape(float x, float y, float dx, float dy, float half_x, float half_y, Four const & p, Four const & c)
{
	float const ex = std::fabs(dx) * half_x + std::fabs(dy) * half_y;
	float const ey = std::fabs(dy) * half_x + std::fabs(dx) * half_y;
	if (x - ex < float(_Window.X0 * BLOCK_CELLS) || y - ey < float(_Window.Y0 * BLOCK_CELLS)
		|| x + ex > float((_Window.X0 + _Window.Side) * BLOCK_CELLS) || y + ey > float((_Window.Y0 + _Window.Side) * BLOCK_CELLS)) {
		return;
	}
	float const n = float(_Side);
	float const sub = float(SUB);
	float const base_x = std::floor((x - ex) * sub / n) * n;
	float const base_y = std::floor((y - ey) * sub / n) * n;
	int const last_x = ((x + ex) * sub - base_x > n) ? 1 : 0;
	int const last_y = ((y + ey) * sub - base_y > n) ? 1 : 0;
	static float const corner[4][2] = { { -1.0f, -1.0f }, { 1.0f, -1.0f }, { 1.0f, 1.0f }, { -1.0f, 1.0f } };
	for (int iy = 0; iy <= last_y; ++iy) {
		for (int ix = 0; ix <= last_x; ++ix) {
			for (auto const & k : corner) {
				Vertex v;
				v.X = (x + dx * k[0] * half_x - dy * k[1] * half_y) * sub - base_x - float(ix) * n;
				v.Y = (y + dy * k[0] * half_x + dx * k[1] * half_y) * sub - base_y - float(iy) * n;
				v.U = k[0];
				v.V = k[1];
				std::memcpy(v.P, p.V, sizeof(v.P));
				std::memcpy(v.C, c.V, sizeof(v.C));
				_Quads.push_back(v);
			}
		}
	}
}


void Set_Row(int which, float a, float b, float c, float d)
{
	float const row[4] = { a, b, c, d };
	bgfx::setUniform(_Uniforms[which], row);
}


// Draws the quads gathered so far into the view and empties the list; false when there was no room for them. from: the state
// texture read, or -1.
bool Flush(bgfx::ViewId view, bgfx::ProgramHandle program, bool add, int from, float fraction)
{
	size_t const count = std::min(_Quads.size() / 4u, size_t(16384u));
	uint32_t const vertices = uint32_t(count * 4u);
	uint32_t const indices = uint32_t(count * 6u);
	if (count == 0 || TransientBuf::Avail_Vertices(vertices, _Layout) < vertices || TransientBuf::Avail_Indices(indices) < indices) {
		_Quads.clear();
		return count == 0;
	}
	bgfx::TransientVertexBuffer vb;
	bgfx::TransientIndexBuffer ib;
	bgfx::allocTransientVertexBuffer(&vb, vertices, _Layout);
	bgfx::allocTransientIndexBuffer(&ib, indices);
	std::memcpy(vb.data, _Quads.data(), size_t(vertices) * sizeof(Vertex));
	uint16_t * out = reinterpret_cast<uint16_t *>(ib.data);
	for (uint32_t q = 0; q < uint32_t(count); ++q) {
		uint32_t const a = q * 4u;
		uint16_t const list[6] = { uint16_t(a), uint16_t(a + 1u), uint16_t(a + 2u), uint16_t(a), uint16_t(a + 2u), uint16_t(a + 3u) };
		std::memcpy(out + q * 6u, list, sizeof(list));
	}
	_Quads.clear();
	bgfx::setVertexBuffer(0, &vb);
	bgfx::setIndexBuffer(&ib);
	bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | (add ? BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_ONE) : 0));
	if (from >= 0) {
		float const b = float(BLOCK_TEXELS);
		Set_Row(U_GRID, 1.0f / float(_Side), 1.0f / float(_MaskSide), MASK_RANGE, RIM_DRAG);
		Set_Row(U_BOUNDS, float(_Valid.X0) * b, float(_Valid.Y0) * b, float(_Valid.X1) * b, float(_Valid.Y1) * b);
		Set_Row(U_WAVE, Courant2(FAST), Courant2(SLOW), FAST.KeepVelocity, SLOW.KeepVelocity);
		Set_Row(U_KEEP, FAST.KeepHeight, SLOW.KeepHeight, FAST.Viscosity, SLOW.Viscosity);
		Set_Row(U_SHORE, SHOAL_CELLS, SHOAL_SPEED, BEACH_CELLS, BEACH_DRAG);
		Set_Row(U_FOAM, FOAM_KEEP, FOAM_SLOPE, FOAM_FULL, HEIGHT_LIMIT);
		Set_Row(U_MIX, fraction, 0.0f, 0.0f, 0.0f);
		bgfx::setTexture(0, _Samplers[0], _State[from]);
		bgfx::setTexture(1, _Samplers[1], _Foam[from]);
		bgfx::setTexture(2, _Samplers[2], _MaskTex);
	}
	bgfx::submit(view, program);
	return true;
}


void Open_View(bgfx::ViewId view, bgfx::FrameBufferHandle target)
{
	float proj[16];
	bx::mtxOrtho(proj, 0.0f, float(_Side), float(_Side), 0.0f, 0.0f, 1.0f, 0.0f, bgfx::getCaps()->homogeneousDepth);
	bgfx::setViewFrameBuffer(view, target);
	bgfx::setViewRect(view, 0, 0, uint16_t(_Side), uint16_t(_Side));
	bgfx::setViewClear(view, BGFX_CLEAR_NONE);
	bgfx::setViewMode(view, bgfx::ViewMode::Sequential);
	bgfx::setViewTransform(view, nullptr, proj);
}


void Push_Blast(Blast const & b)
{
	if (!Moves_At(b.X, b.Y)) {
		return;
	}
	float const fast = b.Strength * BLAST_FAST * Blast_Push(b.Step);
	float const slow = (b.Step == 0) ? b.Strength * BLAST_SLOW : 0.0f;
	float const foam = (b.Step < 8) ? b.Foam * (1.0f - float(b.Step) / 8.0f) : 0.0f;
	// The hollow fills a little under half of its quad (fs_wdpush.sc shape 0).
	float const half = b.Radius * 2.2f;
	Add_Shape(b.X, b.Y, 1.0f, 0.0f, half, half, { 0.0f, 0.0f, 0.0f, 0.0f }, { fast, slow, foam, 1.0f });
}


void Push_Source(Source const & s, float t)
{
	float const x = s.LastX + (s.X - s.LastX) * t;
	float const y = s.LastY + (s.Y - s.LastY) * t;
	if (!Moves_At(x, y)) {
		return;
	}
	if (s.What == Source::HULL) {
		if (s.Speed > 0.02f) {
			float const k = s.Speed * std::sqrt(s.Speed);
			Add_Shape(x, y, s.DirX, s.DirY, s.Length * 1.9f, s.Width * 2.4f, { 1.0f, 1.0f, 0.0f, 0.0f },
				{ HULL_FAST * k, HULL_SLOW * k, HULL_FOAM * k, 1.0f });
		}
		return;
	}
	// The pressure breathes, or it would hold a hollow open and send nothing out.
	float const breath = float(std::sin((_Clock + double(s.Key % 97u)) * 0.9));
	float const half = s.Length * 2.0f;
	Add_Shape(x, y, 1.0f, 0.0f, half, half, { 0.0f, 0.0f, 0.0f, 0.0f },
		{ PRESS_FAST * s.Speed * breath, PRESS_SLOW * s.Speed, 0.02f * s.Speed, 1.0f });
}


void Push_Dam(Dam const & d)
{
	float const step_cells = FAST.Speed / STEPS_PER_FRAME;
	if (d.Step < 0) {
		return;
	}
	float const s = float(d.Step);
	auto down = [&](float at, float half_x, float half_y, Four const & p, Four const & c) {
		if (Moves_At(d.DownX + d.DirX * at, d.DownY + d.DirY * at)) {
			Add_Shape(d.DownX + d.DirX * at, d.DownY + d.DirY * at, d.DirX, d.DirY, half_x, half_y, p, c);
		}
	};
	if (d.Step < BORE_STEPS) {
		// The wall of water, pushed on as it runs.
		float const k = 1.0f - s / float(BORE_STEPS);
		float const half = 2.2f;
		down(0.6f + s * step_cells, half, d.Half * 1.7f + 0.03f * s, { 2.0f, step_cells / half, 0.0f, 0.0f }, { 6.0f * k, 1.6f * k, 0.18f * k, 1.0f });
	}
	if (d.Step < DRAW_STEPS && Moves_At(d.UpX, d.UpY)) {
		// The water behind drops away toward the breach.
		float const k = 1.0f - s / float(DRAW_STEPS);
		Add_Shape(d.UpX - d.DirX * 0.4f, d.UpY - d.DirY * 0.4f, d.DirX, d.DirY, 2.4f, d.Half * 1.6f, { 2.0f, 0.0f, 0.0f, 0.0f },
			{ -2.0f * k, -0.6f * k, 0.03f * k, 1.0f });
	}
	if (d.Step < TORRENT_STEPS) {
		// The torrent boils at the foot of the breach and sends surges down after the first wall.
		float const k = std::min(s / 10.0f, 1.0f) * (1.0f - s / float(TORRENT_STEPS));
		float const swing = std::sin(s * 0.33f) * 0.6f + std::sin(s * 0.19f + 1.3f) * 0.4f;
		for (int i = 0; i < 3; ++i) {
			float const share = k * (1.0f - 0.3f * float(i));
			down(0.8f + 1.5f * float(i), 1.5f, d.Half * (1.2f + 0.15f * float(i)), { 3.0f, s * 0.42f + float(i) * 2.1f, 0.0f, 0.0f },
				{ 2.4f * share, 0.55f * share, 0.11f * share, 1.0f });
		}
		down(0.8f, 1.6f, d.Half * 1.3f, { 2.0f, step_cells / 1.6f, 0.0f, 0.0f }, { 2.0f * k * swing, 0.0f, 0.0f, 1.0f });
	}
}


void Add_Splats(void)
{
	float const turn = 0.70710678f;		// A cell's x axis runs right and down over the ground.
	for (Source const & s : _Sources) {
		if (s.What == Source::HULL) {
			if (s.Speed > 0.02f) {
				Add_Shape(s.X, s.Y, s.DirX, s.DirY, s.Length * 2.1f, s.Width * 3.0f,
					{ 1.0f, 0.0f, (s.DirX - s.DirY) * turn, (s.DirX + s.DirY) * turn }, { HULL_COLLAR * s.Speed, 3.0f * s.Speed, 0.7f * s.Speed, 0.0f });
			}
		} else {
			float const half = s.Length * 1.9f;
			Add_Shape(s.X, s.Y, 1.0f, 0.0f, half, half, { 2.0f, float(std::fmod(_Clock * 1.7, 6.283185307)), turn, turn },
				{ PRESS_COLLAR * std::min(s.Speed, 1.5f), 2.0f * s.Speed, 0.5f * std::min(s.Speed, 1.0f), 0.0f });
		}
	}
}


// Draws one fixed step; part is how much of the picture's time has passed after it. False when it could not be drawn.
bool Draw_Step(bgfx::ViewId view, float part)
{
	int const to = 1 - _Now;
	for (Source const & s : _Sources) {
		if (s.What == Source::PRESS || s.Speed > 0.02f) {
			Mark_Push(s.X, s.Y);
		}
	}
	for (Blast const & b : _Blasts) {
		Mark_Push(b.X, b.Y);
	}
	for (Dam const & d : _Dams) {
		if (d.Step >= 0) {
			Mark_Push(d.UpX, d.UpY);
			Mark_Push(d.DownX, d.DownY);
			Mark_Push(d.DownX + d.DirX * 4.0f, d.DownY + d.DirY * 4.0f);
		}
	}
	_Reach.Drop_Old(_Step);
	Open_View(view, _Fb[to]);
	for (int by = _Window.Y0; by < _Window.Y0 + _Window.Side; ++by) {
		for (int bx = _Window.X0; bx < _Window.X0 + _Window.Side; ++bx) {
			if (!Block_Wet(bx, by)) {
				continue;
			}
			bool const moves = Block_Moves(bx, by);
			if (moves || !_Slots.Rests(bx, by)) {
				Add_Block(bx, by, !moves || _Slots.Stale(bx, by) || _Slots.Rests(bx, by));
			}
		}
	}
	if (!Flush(view, _StepProgram, false, _Now, 0.0f)) {
		return false;
	}
	for (int by = _Window.Y0; by < _Window.Y0 + _Window.Side; ++by) {
		for (int bx = _Window.X0; bx < _Window.X0 + _Window.Side; ++bx) {
			if (Block_Wet(bx, by)) {
				_Slots.Drawn(bx, by, !Block_Moves(bx, by));
			}
		}
	}
	_Valid = { _Window.X0, _Window.Y0, _Window.X0 + _Window.Side, _Window.Y0 + _Window.Side };
	for (Source const & s : _Sources) {
		Push_Source(s, part);
	}
	for (Blast & b : _Blasts) {
		Push_Blast(b);
		++b.Step;
	}
	for (Dam & d : _Dams) {
		Push_Dam(d);
		++d.Step;
	}
	Flush(view, _PushProgram, true, -1, 0.0f);
	_Now = to;
	++_Step;
	return true;
}


// Draws what the water passes read, only over the blocks the view can show.
void Draw_Resolve(bgfx::ViewId view)
{
	Open_View(view, _ShownFb);
	for (int by = _Window.Y0; by < _Window.Y0 + _Window.Side; ++by) {
		for (int bx = _Window.X0; bx < _Window.X0 + _Window.Side; ++bx) {
			if (Block_Wet(bx, by) && In_View(bx, by, 3.0f)) {
				Add_Block(bx, by, _Slots.Stale(bx, by) || _Slots.Rests(bx, by));
			}
		}
	}
	Flush(view, _ResolveProgram, false, _Now, _Stepper.Fraction());
	Add_Splats();
	Flush(view, _SplatProgram, true, -1, 0.0f);
}

#endif

}	// namespace


namespace WaterDisp {

bool On(void)
{
	return _On && GpuPost_Fx_Recording();
}


void Hull(uint32_t key, float x, float y, float dir_x, float dir_y, float speed, float half_length, float half_width)
{
	if (!On() || !Near(x, y)) {
		return;
	}
	Source s;
	s.What = Source::HULL;
	s.Key = key;
	s.X = x;
	s.Y = y;
	s.DirX = dir_x;
	s.DirY = dir_y;
	s.Speed = std::clamp(speed, 0.0f, 1.5f);
	s.Length = half_length;
	s.Width = half_width;
	Take_Source(s);
}


void Press(uint32_t key, float x, float y, float radius, float strength)
{
	if (!On() || !Near(x, y) || !(strength > 0.01f)) {
		return;
	}
	Source s;
	s.What = Source::PRESS;
	s.Key = key;
	s.X = x;
	s.Y = y;
	s.Speed = std::min(strength, 3.0f);
	s.Length = radius;
	Take_Source(s);
}


void Impact(uint64_t key, float x, float y, float radius, float strength, float foam)
{
	if (!On() || !Near(x, y) || !Hear(key, 300.0)) {
		return;
	}
	if (_Blasts.size() >= MAX_BLASTS) {
		_Blasts.erase(_Blasts.begin());
	}
	_Blasts.push_back({ x, y, std::clamp(radius, 0.15f, 6.0f), std::clamp(strength, 0.0f, 30.0f), std::clamp(foam, 0.0f, 1.0f), 0 });
}


void Breach(uint64_t key, float up_x, float up_y, float down_x, float down_y, float dir_x, float dir_y, float half_width)
{
	if (!On() || !Near(down_x, down_y) || !Hear(key, 900.0)) {
		return;
	}
	_Dams.push_back({ up_x, up_y, down_x, down_y, dir_x, dir_y, std::clamp(half_width, 0.5f, 5.0f) });
}


void Set_Shore(uint8_t const * depth, uint8_t const * water, uint8_t const * kind, int side, int row0, int row1)
{
	size_t const count = size_t(side) * size_t(side);
	if (_MaskSide != side || _Mask.size() != count) {
		_MaskSide = side;
		_Mask.assign(count, 0);
		row0 = 0;
		row1 = side - 1;
	}
	int const cells = side / MASK_SUB;
	uint8_t const edge = uint8_t(EDGE_DEPTH / MASK_RANGE * 255.0f + 0.5f);
	row0 = std::clamp(row0, 0, side - 1);
	row1 = std::clamp(row1, row0, side - 1);
	auto off_map = [&](int cx, int cy) {
		return cx < 0 || cy < 0 || cx >= cells || cy >= cells || kind[size_t(cx) + size_t(cy) * size_t(cells)] == 0;
	};
	bool const parallel = RenderPrep::Water_Field_Jobs();
	RenderJobs::Scope scope;
	auto run_bands = [&](int start, int count_rows, int min_rows, auto && fn) {
		if (count_rows <= 0) {
			return;
		}
		int const parts = parallel ? RenderJobs::Parts_For(count_rows, min_rows) : 1;
		if (parts > 1) {
			FrameProf::Scope prof_rj(FrameProf::S_Render_Jobs);
			RenderJobs::Run(parts, [&](int part) {
				fn(start + RenderJobs::Band_Begin(count_rows, parts, part),
					start + RenderJobs::Band_Begin(count_rows, parts, part + 1));
			});
		} else {
			fn(start, start + count_rows);
		}
	};
	run_bands(row0, row1 - row0 + 1, 128, [&](int y_begin, int y_end) {
		for (int y = y_begin; y < y_end; ++y) {
			int const cy = y / MASK_SUB;
			for (int x = 0; x < side; ++x) {
				size_t const i = size_t(x) + size_t(y) * size_t(side);
				if (water[i] == 0) {
					_Mask[i] = 0;
					continue;
				}
				int const cx = x / MASK_SUB;
				bool const rim = off_map(cx - 1, cy) || off_map(cx + 1, cy) || off_map(cx, cy - 1) || off_map(cx, cy + 1);
				_Mask[i] = std::max(rim ? std::min(depth[i], edge) : depth[i], uint8_t(1));
			}
		}
	});
	_MaskRow0 = (_MaskRow0 > _MaskRow1) ? row0 : std::min(_MaskRow0, row0);
	_MaskRow1 = std::max(_MaskRow1, row1);
	// Blocks with water in them or within a cell of them: a bank pixel drawn as water beside a block's edge reads it too.
	int const wet_side = (cells + BLOCK_CELLS - 1) / BLOCK_CELLS;
	if (_WetSide != wet_side) {
		_WetSide = wet_side;
		_Wet.assign(size_t(wet_side) * size_t(wet_side), 0);
	}
	int const texels = BLOCK_CELLS * MASK_SUB;
	int const by0 = std::max(row0 - MASK_SUB, 0) / texels;
	int const by1 = std::min((row1 + MASK_SUB) / texels, wet_side - 1);
	run_bands(by0, by1 - by0 + 1, 8, [&](int b_begin, int b_end) {
		for (int by = b_begin; by < b_end; ++by) {
			int const y0 = std::max(by * texels - MASK_SUB, 0);
			int const y1 = std::min((by + 1) * texels + MASK_SUB, side);
			for (int bx = 0; bx < wet_side; ++bx) {
				int const x0 = std::max(bx * texels - MASK_SUB, 0);
				int const x1 = std::min((bx + 1) * texels + MASK_SUB, side);
				bool wet = false;
				for (int y = y0; y < y1 && !wet; ++y) {
					uint8_t const * row = _Mask.data() + size_t(y) * size_t(side);
					wet = std::any_of(row + x0, row + x1, [](uint8_t d) { return d != 0; });
				}
				_Wet[size_t(bx) + size_t(by) * size_t(wet_side)] = wet ? 1 : 0;
			}
		}
	});
}


void Submit(Frame const & frame)
{
#if OPENTS_WATERDISP_SHADERS
	// The view's middle and reach in cells: a pixel right is (1, -1) / 48 cells, a pixel down (1, 1) / 24.
	float const mid_x = frame.CornerX + 0.5f * float(frame.TactW);
	float const mid_y = frame.CornerY + 0.5f * float(frame.TactH);
	float const span = float(frame.TactW) / 48.0f + float(frame.TactH) / 24.0f + HIGH_CELLS;
	float const mid = mid_y / 24.0f + 0.5f * HIGH_CELLS;
	int const side = Side_For(span, float(frame.WideW) / 48.0f + float(frame.WideH) / 24.0f + HIGH_CELLS);
	_On = frame.On && _MaskSide > 0 && !_Failed && side > 0;
	if (!_On) {
		Level();
		Forget();
		_Stepper.Stop();
		if (_Side != 0 && ++_Idle > IDLE_FRAMES / 10) {
			Release_Field();
		}
		return;
	}
	_View[0] = frame.CornerX;
	_View[1] = frame.CornerY;
	_View[2] = frame.CornerX + float(frame.TactW);
	_View[3] = frame.CornerY + float(frame.TactH);
	Window const window = Place(_Window, side, mid + mid_x / 48.0f, mid - mid_x / 48.0f, 0.5f * span);
	if (window.X0 != _Window.X0 || window.Y0 != _Window.Y0 || window.Side != _Window.Side) {
		_Valid = (window.Side == _Window.Side) ? Shared(_Valid, window) : Box();
		_Window = window;
		_Slots.Move(window);
	}
	double const jump = frame.Clock - _Clock;
	_Clock = frame.Clock;
	int steps = 0;
	if (_Stepper.Advance(frame.Clock, steps) == Stepper::JUMPED) {
		// What came in since the last picture belongs to the new clock and stays.
		Level();
		_Blasts.erase(std::remove_if(_Blasts.begin(), _Blasts.end(), [](Blast const & b) { return b.Step > 0; }), _Blasts.end());
		_Dams.erase(std::remove_if(_Dams.begin(), _Dams.end(), [](Dam const & d) { return d.Step > -DAM_WAIT; }), _Dams.end());
		_Heard.erase(_Heard.begin(), _Heard.begin() + std::ptrdiff_t(std::min(_HeardBefore, _Heard.size())));
		for (Heard & h : _Heard) {
			h.Until += jump;
		}
	}
	_Heard.erase(std::remove_if(_Heard.begin(), _Heard.end(), [](Heard const & h) { return h.Until < _Clock; }), _Heard.end());
	_HeardBefore = _Heard.size();

	// A source goes on from where the last step left it; a new one starts where it is.
	bool pushing = !_Blasts.empty() || !_Dams.empty();
	for (Source & s : _Sources) {
		s.LastX = s.X;
		s.LastY = s.Y;
		for (Source const & b : _Before) {
			if (b.Key == s.Key && b.What == s.What && std::hypot(b.LastX - s.X, b.LastY - s.Y) < 3.0f) {
				s.LastX = b.LastX;
				s.LastY = b.LastY;
				break;
			}
		}
		pushing = pushing || s.What == Source::PRESS || s.Speed > 0.02f;
	}

	_Quiet = pushing ? 0 : _Quiet + steps;
	_Fade = std::min(std::clamp(float(QUIET_STEPS - _Quiet) / float(FADE_STEPS), 0.0f, 1.0f), _Fade + float(steps) / float(RISE_STEPS));
	if (_Live && _Quiet >= QUIET_STEPS) {
		Level();
	}
	if (!pushing && !_Live) {
		_Before.clear();
		_Sources.clear();
		if (_Side != 0 && ++_Idle > IDLE_FRAMES) {
			Release_Field();
		}
		return;
	}
	if (_Side != side * BLOCK_TEXELS) {
		Level();
	}
	if (!Ensure_Programs() || !Ensure_Field(side * BLOCK_TEXELS)) {
		_On = false;
		return;
	}
	Upload_Mask();
	_Idle = 0;
	_Live = true;

	bgfx::ViewId view = bgfx::ViewId(frame.View);
	for (int k = 0; k < steps && Draw_Step(view, float(k + 1) / float(steps)); ++k) {
		++view;
	}
	if (steps > 0) {
		for (Source & s : _Sources) {
			s.LastX = s.X;
			s.LastY = s.Y;
		}
		_Blasts.erase(std::remove_if(_Blasts.begin(), _Blasts.end(), [](Blast const & b) { return b.Step >= BLAST_STEPS; }), _Blasts.end());
		_Dams.erase(std::remove_if(_Dams.begin(), _Dams.end(), [](Dam const & d) { return d.Step >= TORRENT_STEPS; }), _Dams.end());
	}
	Draw_Resolve(view);

	_Before.swap(_Sources);
	_Sources.clear();
#else
	(void)frame;
#endif
}


bool Get(uint16_t * texture, float params[4])
{
	params[0] = params[1] = params[2] = params[3] = 0.0f;
#if OPENTS_WATERDISP_SHADERS
	if (!_On || !_Live || !bgfx::isValid(_Shown)) {
		return false;
	}
	float const look = Dev_Look(DEVLOOK_WATER);
	*texture = _Shown.idx;
	params[0] = _Fade * look;
	params[1] = float(SUB) / float(_Side);
	params[2] = SHADING * look;
	params[3] = FOAM * _Fade * look;
	return true;
#else
	(void)texture;
	return false;
#endif
}


void Shutdown(void)
{
#if OPENTS_WATERDISP_SHADERS
	Release_Field();
	Drop(_StepProgram);
	Drop(_PushProgram);
	Drop(_ResolveProgram);
	Drop(_SplatProgram);
	for (bgfx::UniformHandle & u : _Uniforms) {
		Drop(u);
	}
	for (bgfx::UniformHandle & u : _Samplers) {
		Drop(u);
	}
#endif
	Level();
	Forget();
	_On = false;
	_Failed = false;
	_Window = Window();
}

}	// namespace WaterDisp
