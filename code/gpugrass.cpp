// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
#include "gpugrass.h"
#include "gputerrain.h"
#if OPENTS_GPU_TERRAIN
#include "_infantr.h"
#include "_map.h"
#include "cell.h"
#include "dbgprint.h"
#include "gpufield.h"
#include "globals.h"
#include "house.h"
#include "infantry.h"
#include "observerzoom.h"
#include "overlay.hh"
#include "renderinterp.h"
#include "smudge.hh"
#include "unit.h"
#include <bgfx/bgfx.h>
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstring>
#include <unordered_map>
#include <vector>
#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE && __has_include(<dxbc/vs_grassblade.sc.bin.h>) && __has_include(<dxbc/fs_grassblade.sc.bin.h>)
#include <dxbc/vs_grassblade.sc.bin.h>
#include <dxbc/fs_grassblade.sc.bin.h>
#include <dxil/vs_grassblade.sc.bin.h>
#include <dxil/fs_grassblade.sc.bin.h>
#include <spirv/vs_grassblade.sc.bin.h>
#include <spirv/fs_grassblade.sc.bin.h>
#define OPENTS_GPU_GRASS_SHADERS 1
#else
#define OPENTS_GPU_GRASS_SHADERS 0
#endif

namespace {

int FIELD_N = GpuField::SIDE_SMALL * GpuGrassLook::FIELD_PER_CELL;		// Texels a side; follows gpufield.h Side (Field_Reset).
constexpr float KIND_GREEN = GpuGroundLook::KIND_FIRST + float(GROUND_GREEN);
constexpr float KIND_LAT_GREEN = GpuGroundLook::KIND_FIRST + float(GROUND_LAT_GREEN);
constexpr int INSTANCE_FLOATS = 12;
constexpr int UNIFORM_ROWS = 11;

bgfx::ProgramHandle _Program = BGFX_INVALID_HANDLE;
bgfx::VertexLayout _Layout;
bgfx::VertexBufferHandle _Vb = BGFX_INVALID_HANDLE;
bgfx::IndexBufferHandle _Ib = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _Params = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _AtlasSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _LutSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _GroundSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _FieldSampler = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _FieldTex = BGFX_INVALID_HANDLE;
bool _Ready = false;

// The grass diamonds of the prepared frame, as the terrain instances they were drawn with.
std::vector<float> _Blades;

/*
 * The trample and blade mask field, FIELD_PER_CELL texels a cell, RG8: R 255 where blades may stand (0 on a cell with an
 * overlay, smudge, structure or terrain object), G how flat a trail has laid them, 0 .. 255. Kept on the CPU, uploaded
 * as the box of texels that changed.
 */
std::vector<uint8_t> _Field;
struct Trail
{
	double Time;		// Game seconds of the last stamp.
	float Strength;		// 0 .. 1 at that stamp.
};
std::unordered_map<uint32_t, Trail> _Trails;
int _DirtyX0 = INT_MAX, _DirtyY0 = INT_MAX, _DirtyX1 = -1, _DirtyY1 = -1;
bool _FieldFull = true;
double _LastSeconds = -1.0;
float _SmoothBlades = -1.0f;
double _LastSubmitSeen = -1.0;

void Dirty(int x, int y)
{
	_DirtyX0 = std::min(_DirtyX0, x);
	_DirtyY0 = std::min(_DirtyY0, y);
	_DirtyX1 = std::max(_DirtyX1, x);
	_DirtyY1 = std::max(_DirtyY1, y);
}

void Field_Reset(void)
{
	FIELD_N = GpuField::Side * GpuGrassLook::FIELD_PER_CELL;
	_Field.assign(size_t(FIELD_N) * size_t(FIELD_N) * 2u, 0);
	for (size_t i = 0; i < _Field.size(); i += 2) {
		_Field[i] = 255;
	}
	_Trails.clear();
	_FieldFull = true;
}

void Set_Mask(int cx, int cy, bool allow)
{
	uint8_t const v = allow ? 255 : 0;
	for (int dy = 0; dy < GpuGrassLook::FIELD_PER_CELL; ++dy) {
		for (int dx = 0; dx < GpuGrassLook::FIELD_PER_CELL; ++dx) {
			int const x = cx * GpuGrassLook::FIELD_PER_CELL + dx;
			int const y = cy * GpuGrassLook::FIELD_PER_CELL + dy;
			uint8_t & r = _Field[(size_t(y) * FIELD_N + size_t(x)) * 2u];
			if (r != v) {
				r = v;
				Dirty(x, y);
			}
		}
	}
}

void Stamp(Coord const & at, float radius_cells, double now)
{
	float const k = float(GpuGrassLook::FIELD_PER_CELL);
	float const px = float(at.X) / float(CELL_LEPTON) * k;
	float const py = float(at.Y) / float(CELL_LEPTON) * k;
	float const r = std::max(radius_cells * k, 0.5f);
	int const x0 = std::max(int(std::floor(px - r - 1.0f)), 0);
	int const y0 = std::max(int(std::floor(py - r - 1.0f)), 0);
	int const x1 = std::min(int(std::ceil(px + r + 1.0f)), FIELD_N - 1);
	int const y1 = std::min(int(std::ceil(py + r + 1.0f)), FIELD_N - 1);
	for (int y = y0; y <= y1; ++y) {
		for (int x = x0; x <= x1; ++x) {
			float const d = std::hypot(float(x) + 0.5f - px, float(y) + 0.5f - py);
			float const s = 1.0f - std::clamp((d - (r - 0.5f)) / 1.0f, 0.0f, 1.0f);
			if (s <= 0.0f) {
				continue;
			}
			Trail & t = _Trails[uint32_t(y) * uint32_t(FIELD_N) + uint32_t(x)];
			float const left = (t.Time > 0.0) ? t.Strength * float(1.0 - std::clamp((now - t.Time - GpuGrassLook::TRAMPLE_HOLD) / (GpuGrassLook::TRAMPLE_RECOVER - GpuGrassLook::TRAMPLE_HOLD), 0.0, 1.0)) : 0.0f;
			t.Strength = std::max(s, left);
			t.Time = now;
		}
	}
}

// Ground units the player can see stamp their trails; nothing that is hidden (shroud, fog, stealth, underground) does.
template <class LIST>
void Stamp_Movers(LIST & list, float radius, double now)
{
	for (int i = 0; i < list.Count(); ++i) {
		auto * u = list[i];
		if (u == nullptr || u->IsInLimbo || !u->IsActive || u->Class == nullptr || u->IsOnBridge) {
			continue;
		}
		if (u->In_Air() || !u->Not_Underground()) {
			continue;
		}
		if (u->Cloak != UNCLOAKED || u->Visual_Character() != VISUAL_NORMAL) {
			continue;
		}
		Coord const at = u->Center_Coord();
		if (Map.Is_Shrouded_Apparent(at) || Map.Is_Fogged_Apparent(at)) {
			continue;
		}
		Stamp(at, radius, now);
	}
}

void Trails_Update(double now)
{
	float const span = GpuGrassLook::TRAMPLE_RECOVER - GpuGrassLook::TRAMPLE_HOLD;
	for (auto it = _Trails.begin(); it != _Trails.end();) {
		double const age = now - it->second.Time;
		float const left = it->second.Strength * (1.0f - std::clamp(float(age - GpuGrassLook::TRAMPLE_HOLD) / span, 0.0f, 1.0f));
		uint8_t const v = uint8_t(std::clamp(left * 255.0f + 0.5f, 0.0f, 255.0f));
		int const x = int(it->first % uint32_t(FIELD_N));
		int const y = int(it->first / uint32_t(FIELD_N));
		uint8_t & g = _Field[(size_t(y) * FIELD_N + size_t(x)) * 2u + 1u];
		if (g != v) {
			g = v;
			Dirty(x, y);
		}
		if (v == 0 && age > GpuGrassLook::TRAMPLE_HOLD) {
			it = _Trails.erase(it);
		} else {
			++it;
		}
	}
}

void Field_Upload(void)
{
	if (!bgfx::isValid(_FieldTex)) {
		_FieldTex = bgfx::createTexture2D(uint16_t(FIELD_N), uint16_t(FIELD_N), false, 1, bgfx::TextureFormat::RG8,
			BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_FieldFull = true;
	}
	if (_FieldFull) {
		bgfx::updateTexture2D(_FieldTex, 0, 0, 0, 0, uint16_t(FIELD_N), uint16_t(FIELD_N), bgfx::copy(_Field.data(), uint32_t(_Field.size())));
		_FieldFull = false;
	} else if (_DirtyX1 >= _DirtyX0 && _DirtyY1 >= _DirtyY0) {
		int const w = _DirtyX1 - _DirtyX0 + 1;
		int const h = _DirtyY1 - _DirtyY0 + 1;
		bgfx::Memory const * mem = bgfx::alloc(uint32_t(w * h * 2));
		for (int y = 0; y < h; ++y) {
			std::memcpy(mem->data + size_t(y) * size_t(w) * 2u, &_Field[(size_t(_DirtyY0 + y) * FIELD_N + size_t(_DirtyX0)) * 2u], size_t(w) * 2u);
		}
		bgfx::updateTexture2D(_FieldTex, 0, 0, uint16_t(_DirtyX0), uint16_t(_DirtyY0), uint16_t(w), uint16_t(h), mem);
	}
	_DirtyX0 = _DirtyY0 = INT_MAX;
	_DirtyX1 = _DirtyY1 = -1;
}

bgfx::ShaderHandle Shader(uint8_t const * data, uint32_t size, char const * name)
{
	bgfx::ShaderHandle const h = bgfx::createShader(bgfx::makeRef(data, size));
	if (bgfx::isValid(h)) {
		bgfx::setName(h, name);
	}
	return h;
}

bgfx::ProgramHandle Create_Program(void)
{
#if OPENTS_GPU_GRASS_SHADERS
	bgfx::ShaderHandle vsh = BGFX_INVALID_HANDLE;
	bgfx::ShaderHandle fsh = BGFX_INVALID_HANDLE;
	switch (bgfx::getRendererType()) {
		case bgfx::RendererType::Direct3D11:
			vsh = Shader(vs_grassblade_dxbc, uint32_t(sizeof(vs_grassblade_dxbc)), "vs_grassblade_dxbc");
			fsh = Shader(fs_grassblade_dxbc, uint32_t(sizeof(fs_grassblade_dxbc)), "fs_grassblade_dxbc");
			break;
		case bgfx::RendererType::Direct3D12:
			vsh = Shader(vs_grassblade_dxil, uint32_t(sizeof(vs_grassblade_dxil)), "vs_grassblade_dxil");
			fsh = Shader(fs_grassblade_dxil, uint32_t(sizeof(fs_grassblade_dxil)), "fs_grassblade_dxil");
			break;
		case bgfx::RendererType::Vulkan:
			vsh = Shader(vs_grassblade_spv, uint32_t(sizeof(vs_grassblade_spv)), "vs_grassblade_spv");
			fsh = Shader(fs_grassblade_spv, uint32_t(sizeof(fs_grassblade_spv)), "fs_grassblade_spv");
			break;
		default:
			break;
	}
	if (!bgfx::isValid(vsh) || !bgfx::isValid(fsh)) {
		if (bgfx::isValid(vsh)) {
			bgfx::destroy(vsh);
		}
		if (bgfx::isValid(fsh)) {
			bgfx::destroy(fsh);
		}
		return BGFX_INVALID_HANDLE;
	}
	return bgfx::createProgram(vsh, fsh, true);
#else
	return BGFX_INVALID_HANDLE;
#endif
}

template <class T>
void Release(T & h)
{
	if (bgfx::isValid(h)) {
		bgfx::destroy(h);
		h = BGFX_INVALID_HANDLE;
	}
}

} // namespace


void GpuGrass_Init(void)
{
	if (_Ready) {
		return;
	}
	_Program = Create_Program();
	if (!bgfx::isValid(_Program)) {
		DebugString("[GRASS] blade layer off: no shader for this renderer\n");
		return;
	}
	_Layout.begin()
		.add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
		.end();
	// One quad per blade slot: the corner in x and y, the slot in z (the vertex shader places and sizes it).
	int const n = GpuGrassLook::BLADES_PER_CELL;
	bgfx::Memory const * vm = bgfx::alloc(uint32_t(n * 4 * 3 * sizeof(float)));
	bgfx::Memory const * im = bgfx::alloc(uint32_t(n * 6 * sizeof(uint16_t)));
	float * v = reinterpret_cast<float *>(vm->data);
	uint16_t * ix = reinterpret_cast<uint16_t *>(im->data);
	static float const corners[4][2] = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f }, { 0.0f, 1.0f } };
	for (int b = 0; b < n; ++b) {
		for (int c = 0; c < 4; ++c) {
			*v++ = corners[c][0];
			*v++ = corners[c][1];
			*v++ = float(b);
		}
		uint16_t const base = uint16_t(b * 4);
		uint16_t const q[6] = { base, uint16_t(base + 1), uint16_t(base + 2), base, uint16_t(base + 2), uint16_t(base + 3) };
		std::memcpy(ix, q, sizeof(q));
		ix += 6;
	}
	_Vb = bgfx::createVertexBuffer(vm, _Layout);
	_Ib = bgfx::createIndexBuffer(im);
	_Params = bgfx::createUniform("u_blade", bgfx::UniformType::Vec4, UNIFORM_ROWS);
	_AtlasSampler = bgfx::createUniform("s_tileAtlas", bgfx::UniformType::Sampler);
	_LutSampler = bgfx::createUniform("s_paletteLut", bgfx::UniformType::Sampler);
	_GroundSampler = bgfx::createUniform("s_tibField", bgfx::UniformType::Sampler);
	_FieldSampler = bgfx::createUniform("s_grassField", bgfx::UniformType::Sampler);
	Field_Reset();
	_Ready = true;
}


void GpuGrass_Shutdown(void)
{
	Release(_Program);
	Release(_Vb);
	Release(_Ib);
	Release(_Params);
	Release(_AtlasSampler);
	Release(_LutSampler);
	Release(_GroundSampler);
	Release(_FieldSampler);
	Release(_FieldTex);
	std::vector<float>().swap(_Blades);
	std::vector<uint8_t>().swap(_Field);
	_Trails.clear();
	_LastSeconds = -1.0;
	_SmoothBlades = -1.0f;
	_LastSubmitSeen = -1.0;
	_Ready = false;
}


void GpuGrass_Drop_Field(void)
{
	Release(_FieldTex);
	std::vector<uint8_t>().swap(_Field);
	_Trails.clear();
	_DirtyX0 = _DirtyY0 = INT_MAX;
	_DirtyX1 = _DirtyY1 = -1;
}


void GpuGrass_Prepare(float const * instances, uint32_t count, bool on,
	float const * extra_instances, uint32_t extra_count)
{
	_Blades.clear();
	if (!_Ready || !on || (instances == nullptr && extra_instances == nullptr)) {
		static int off_count = 0;
		if ((off_count++ % 600) == 0) {
			DebugString("[GRASS] no blades this frame (ready %d, ground shading %d)\n", _Ready ? 1 : 0, on ? 1 : 0);
		}
		return;
	}
	double const now = RenderInterp::Game_Seconds();
	if (_Field.empty() || (_LastSeconds >= 0.0 && now < _LastSeconds - 1.0)) {
		Field_Reset();		// A new game or a load: no trail carries over. Empty: the fields' side changed.
	}
	_LastSeconds = now;

	auto add_batch = [&](float const * buf, uint32_t n) {
		if (buf == nullptr || n == 0) {
			return;
		}
		for (uint32_t i = 0; i < n; ++i) {
			float const * t = buf + size_t(i) * INSTANCE_FLOATS;
			int const flags = int(t[10]);
			int const kind = GpuField::Instance_Kind(t[9]);
			bool const use_z = (flags & 1) != 0;
			bool const extra = (flags & 2) != 0;
			int const ramp = (flags >> 2) & 31;
			bool const inside = (flags & 128) != 0;
			if (!use_z || extra || ramp != 0 || !inside || (kind != int(KIND_GREEN) && kind != int(KIND_LAT_GREEN))) {
				continue;
			}
			int cx, cy;
			GpuField::Instance_Cell(t[11], cx, cy);
			Cell const c(cx, cy);
			if (!Map.Is_Valid(c)) {
				continue;
			}
			CellClass const & cc = Map[c];
			bool const clear = cc.Overlay == OVERLAY_NONE && cc.Smudge == SMUDGE_NONE && cc.Cell_Building() == nullptr && cc.Cell_Terrain() == nullptr && cc.Land_Type() != LAND_ROAD;
			Set_Mask(cx, cy, clear);
			_Blades.insert(_Blades.end(), t, t + INSTANCE_FLOATS);
		}
	};
	add_batch(instances, count);
	add_batch(extra_instances, extra_count);

	Stamp_Movers(Units, GpuGrassLook::TRAMPLE_RADIUS_VEHICLE, now);
	Stamp_Movers(Infantry, GpuGrassLook::TRAMPLE_RADIUS_INFANTRY, now);
	Trails_Update(now);

	static int log_count = 0;
	if ((log_count++ % 600) == 0) {
		DebugString("[GRASS] diamonds=%d of %u instances, trail texels=%d\n", int(_Blades.size() / INSTANCE_FLOATS), count, int(_Trails.size()));
	}
}


void GpuGrass_Stamp_Burrow(int lepton_x, int lepton_y, float radius_cells)
{
	if (!_Ready || _Field.empty() || radius_cells <= 0.0f) {
		return;
	}
	Coord const at(lepton_x, lepton_y, 0);
	Stamp(at, radius_cells, RenderInterp::Game_Seconds());
}


void GpuGrass_Submit(GpuGrassFrame const & f)
{
	uint32_t const count = uint32_t(_Blades.size() / INSTANCE_FLOATS);
	if (!_Ready || count == 0 || f.Ground == nullptr || f.Grass == nullptr || f.Proj == nullptr
		|| f.TileAtlas == UINT16_MAX || f.PaletteLut == UINT16_MAX) {
		return;
	}
	if (bgfx::getAvailInstanceDataBuffer(count, INSTANCE_FLOATS * sizeof(float)) < count) {
		return;
	}
	Field_Upload();
	bgfx::InstanceDataBuffer idb;
	bgfx::allocInstanceDataBuffer(&idb, count, uint16_t(INSTANCE_FLOATS * sizeof(float)));
	std::memcpy(idb.data, _Blades.data(), size_t(count) * INSTANCE_FLOATS * sizeof(float));

	using GL = GpuGrassLook;
	float const * g = f.Ground;
	float const * gr = f.Grass;
	bool const calm = gr[3] > 0.5f;
	// Smooth zoom density fade: compute visible diamond area from continuous shown zoom (Camera_Zoom)
	// instead of jumping discretely when Camera_Buffer_Zoom resizes TactW*TactH, and slew-limit blade count
	// + fractional density uniform (preserving bit-exact 1x steady state with zero shader changes).
	int const cell_area = ISO_TILE_PIXEL_W * ISO_TILE_PIXEL_H / 2;
	float const shown_zoom = std::max(1.0f, Camera_Zoom());
	float const buf_zoom = std::max(1.0f, Camera_Buffer_Zoom());
	float const zoom_ratio = buf_zoom / shown_zoom;
	float const continuous_cells = std::max(1.0f,
		static_cast<float>(f.TactW) * static_cast<float>(f.TactH) * (zoom_ratio * zoom_ratio) / static_cast<float>(cell_area));
	bool const at_rest = std::fabs(shown_zoom - buf_zoom) < 1.0e-3f;
	int const rest_cells = std::max(1, f.TactW * f.TactH / cell_area);
	float const target_blades = at_rest
		? static_cast<float>(std::clamp(120000 / rest_cells, 12, int(GL::BLADES_PER_CELL)))
		: std::clamp(120000.0f / continuous_cells, 12.0f, static_cast<float>(GL::BLADES_PER_CELL));
	double const seen_now = RenderInterp::Seen_Seconds();
	if (_SmoothBlades < 0.0f || _LastSubmitSeen < 0.0 || seen_now < _LastSubmitSeen || (seen_now - _LastSubmitSeen) > 1.0) {
		_SmoothBlades = target_blades;
	} else {
		float const dt = static_cast<float>(std::clamp(seen_now - _LastSubmitSeen, 0.0, 0.25));
		float const max_step = 48.0f * dt;
		float const delta = target_blades - _SmoothBlades;
		if (std::fabs(delta) <= max_step) {
			_SmoothBlades = target_blades;
		} else {
			_SmoothBlades += (delta > 0.0f ? max_step : -max_step);
		}
	}
	_LastSubmitSeen = seen_now;
	int const blades = std::clamp(static_cast<int>(std::ceil(_SmoothBlades - 1.0e-4f)), 12, int(GL::BLADES_PER_CELL));
	float const density = GL::DENSITY * std::clamp(_SmoothBlades / static_cast<float>(blades), 0.5f, 1.0f);
	float const p[UNIFORM_ROWS * 4] = {
		f.TacX, f.TacY, float(blades), calm ? 1.0f : 0.0f,
		g[1], g[2], g[3], g[13],						// Wind x, y, storm, band phase.
		g[16], g[14], g[19], g[26],						// Band wave number, gust speed, gust scale, band warp.
		gr[16], gr[17], gr[18], gr[19],					// Clump size, outward, own slant, wind push.
		gr[22], gr[23], g[10], g[11],					// Phase spread, storm push, light x, light y.
		GL::HEIGHT_MIN, GL::HEIGHT_MAX, GL::LEAN_PX, density,
		f.AtlasInvW, f.AtlasInvH, f.LutInvW, f.LutInvH,
		f.ColourRow, g[24], GL::OWN_SCATTER, g[0],		// Colour row, green lo, own scatter, clock.
		GL::ROOT_TONE, GL::TIP_TONE, GL::LIT_SIDE, g[4] * GL::NIGHT_CALM,
		gr[24], GL::DRY_TIP, gr[26], GL::TRAMPLE_FLAT,	// Dry share, dry tip, Tiberium wilt, trample.
		(f.GroundField != UINT16_MAX) ? 1.0f : 0.0f, 1.0f, calm ? 0.0f : GL::FLUTTER, GL::FLUTTER_SPEED
	};
	uint32_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	uint32_t const linear = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	bgfx::TextureHandle const atlas = { f.TileAtlas };
	bgfx::TextureHandle const lut = { f.PaletteLut };
	bgfx::TextureHandle const ground = { (f.GroundField != UINT16_MAX) ? f.GroundField : f.TileAtlas };
	// dst' = dst x (src.rgb + src.a): the blade scales the picture under it by 0 .. 2 on an 8-bit target.
	bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LEQUAL
		| BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_DST_COLOR, BGFX_STATE_BLEND_SRC_ALPHA));
	bgfx::setUniform(_Params, p, UNIFORM_ROWS);
	GpuField_Bind();
	bgfx::setVertexBuffer(0, _Vb);
	bgfx::setIndexBuffer(_Ib, 0, uint32_t(blades * 6));
	bgfx::setInstanceDataBuffer(&idb);
	bgfx::setTexture(0, _AtlasSampler, atlas, point);
	bgfx::setTexture(1, _LutSampler, lut, point);
	bgfx::setTexture(2, _GroundSampler, ground, (f.GroundField != UINT16_MAX) ? linear : point);
	bgfx::setTexture(3, _FieldSampler, _FieldTex, linear);
	bgfx::submit(f.View, _Program);
}

#else

void GpuGrass_Init(void) {}
void GpuGrass_Shutdown(void) {}
void GpuGrass_Drop_Field(void) {}
void GpuGrass_Prepare(float const *, uint32_t, bool) {}
void GpuGrass_Stamp_Burrow(int, int, float) {}
void GpuGrass_Submit(GpuGrassFrame const &) {}

#endif
