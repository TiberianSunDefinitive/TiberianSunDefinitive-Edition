/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "structlights.h"
#include "structlightrules.h"

#include "dbgprint.h"
#include "globals.h"
#include "isotype.h"
#include "shapeset.h"
#include "tc32/tc_registry.hpp"
#include "tc_engine_glue.h"

#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstring>
#include <set>
#include <tuple>
#include <unordered_map>
#include <utility>


/*
 * What shines on a structure's picture is read from its true-colour picture alone (tc32/tc32.hpp, the plane that says how much each
 * texel gives light). The 8-bit pictures have no such plane: their lamps used to be guessed from bright palette colours, which put coloured
 * spots on paint, and no light comes from them any more.
 *
 * The caches are keyed by the shape's address and frame. Shape data can be released while the game runs (theater mixfiles are freed and
 * recached on a theater change, demand-loaded animation and buildup art is deleted after use) and another shape can later be loaded at the
 * same address, so each entry also keeps a fingerprint of the frame it was scanned from; an entry whose fingerprint no longer matches is
 * scanned again (2026-11-15). Before, such an entry handed the old shape's lamps to the new one, at the old art's places.
 */
struct FrameFingerprint
{
	int Count, Width, Height, RX, RY, RW, RH;
	uint32_t Hash;
	bool operator==(FrameFingerprint const & o) const
	{
		return(Count == o.Count && Width == o.Width && Height == o.Height && RX == o.RX && RY == o.RY && RW == o.RW && RH == o.RH && Hash == o.Hash);
	}
};
struct LampEntry { FrameFingerprint Print; tc32::TcSprite const * Art = NULL; std::vector<StructureLamp> Lamps; PanelLight Light; };
struct MaskEntry { FrameFingerprint Print; StructureMask Mask; };
static std::unordered_map<uint64_t, LampEntry> _Lamps;
static std::unordered_map<uint64_t, MaskEntry> _Masks;
struct PaneEntry { FrameFingerprint Print; tc32::TcSprite const * Art = NULL; std::vector<StructureLamp> Lamps; };
static std::unordered_map<uint64_t, PaneEntry> _Panes;

static const int MERGE_DISTANCE = 9;			// Lamps closer than this (pixels) are one lamp.
static const int SITE_DISTANCE = 4;				// A frame's lamp counts for the fixed site nearest within this many pixels.
static const int LAMP_SPRITE_PIXELS = 400;		// matbake.py emissive_stage2: a frame this small is a lamp sprite.

// Per-frame render counters defined in tactical.cpp; used to bound brand-new shape scans per rendered frame.
extern int Tactical_Perf_FullRedraws;
extern int Tactical_Perf_DirtyRebuilds;

namespace {

	static constexpr int MAX_NEW_SHAPES_PER_FRAME = 4;
	static constexpr size_t FP_MEMO_SIZE = 1024;

	struct FpMemoSlot {
		void const * Shape = NULL;
		int Frame = -1;
		uint32_t Gen = 0;
		FrameFingerprint Print = { 0, 0, 0, 0, 0, 0, 0, 0 };
	};

	static FpMemoSlot _FpMemo[FP_MEMO_SIZE];
	static uint32_t _FpMemoGen = 1u;

	static int _ScanBudgetFrame = -1;
	static int _ScanBudgetRenderTick = -1;
	static int _ScanBudgetLoadCount = -1;
	static int _ScanRenderFramesInLoad = 0;
	static int _NewShapesScannedThisFrame = 0;
	static int _AnimScanDepth = 0;

	static void Advance_Scan_Epoch(void)
	{
		++_FpMemoGen;
		if (_FpMemoGen == 0u) {
			for (size_t i = 0; i < FP_MEMO_SIZE; i++) {
				_FpMemo[i].Gen = 0u;
			}
			_FpMemoGen = 1u;
		}
	}

	static void Update_Scan_Frame(void)
	{
		int const render_tick = Tactical_Perf_FullRedraws + Tactical_Perf_DirtyRebuilds;
		int const load_count = IsometricTileTypeClass::LoadCount;
		if (load_count != _ScanBudgetLoadCount) {
			_ScanBudgetLoadCount = load_count;
			_ScanRenderFramesInLoad = 0;
			_ScanBudgetFrame = Frame;
			_ScanBudgetRenderTick = render_tick;
			_NewShapesScannedThisFrame = 0;
			Advance_Scan_Epoch();
			return;
		}
		if (Frame != _ScanBudgetFrame || render_tick != _ScanBudgetRenderTick) {
			_ScanBudgetFrame = Frame;
			_ScanBudgetRenderTick = render_tick;
			_ScanRenderFramesInLoad++;
			_NewShapesScannedThisFrame = 0;
			Advance_Scan_Epoch();
		}
	}

	static bool Try_Consume_Scan_Budget(void)
	{
		Update_Scan_Frame();
		if (_AnimScanDepth > 0 || Frame <= 1 || _ScanRenderFramesInLoad <= 1) {
			return(true);
		}
		if (_NewShapesScannedThisFrame >= MAX_NEW_SHAPES_PER_FRAME) {
			return(false);
		}
		_NewShapesScannedThisFrame++;
		return(true);
	}

	struct AnimScanScope {
		AnimScanScope(void) { _AnimScanDepth++; }
		~AnimScanScope(void) { _AnimScanDepth--; }
	};

	static tc32::TcSprite const * Try_Tc32_Draw_Sprite(ShapeSet const * shape, int frame, bool & pending)
	{
		pending = false;
		if (shape == NULL) {
			return(NULL);
		}
		tc32::TcSprite const * art = Tc32_Draw_Sprite(shape, frame);
		if (art != NULL) {
			return(art);
		}
		if (Tc32_Is_Pending(shape)) {
			pending = true;
			return(NULL);
		}
		// Retry once after Tc32_Is_Pending's PollAsyncIfDone in case the worker completed in between.
		art = Tc32_Draw_Sprite(shape, frame);
		if (art == NULL && Tc32_Is_Pending(shape)) {
			pending = true;
		}
		return(art);
	}

} // namespace


static uint64_t Key(ShapeSet const * shape, int frame, int extra)
{
	return((uint64_t(uintptr_t(shape)) << 26) ^ (uint64_t(unsigned(frame) & 0xFFFFF) << 6) ^ uint64_t(extra & 63));
}

// What is said of a loop depends on the loop: its frames are part of the key.
static uint64_t Loop_Key(uint64_t key, int first, int last)
{
	return(first < 0 ? key : key ^ ((uint64_t(unsigned(first) & 0xFFF) << 44) ^ (uint64_t(unsigned(last) & 0xFFF) << 52)));
}

/// <summary>
/// The shape's size and frame count, the frame's rectangle, and a hash of the frame's first bytes
/// (its first RLE line, or up to 64 pixels): enough to tell one shape from another that was later
/// loaded at the same address. Reads only bytes that belong to the frame.
/// </summary>
static FrameFingerprint Fingerprint(ShapeSet const * shape, int frame)
{
	Update_Scan_Frame();
	int const count = shape->Get_Count();
	int const width = shape->Get_Width();
	int const height = shape->Get_Height();
	uint64_t const h = (uint64_t(uintptr_t(shape)) >> 4) ^ (uint64_t(unsigned(frame)) * 2654435761ull);
	FpMemoSlot & slot = _FpMemo[size_t((h ^ (h >> 10) ^ (h >> 20)) & (FP_MEMO_SIZE - 1))];
	if (slot.Gen == _FpMemoGen && slot.Shape == shape && slot.Frame == frame
		&& slot.Print.Count == count && slot.Print.Width == width && slot.Print.Height == height) {
		return(slot.Print);
	}

	Rect const rect = shape->Get_Rect(frame);
	FrameFingerprint print = { count, width, height, rect.X, rect.Y, rect.Width, rect.Height, 2166136261u };
	unsigned char const * data = static_cast<unsigned char const *>(shape->Get_Data(frame));
	if (data != NULL && rect.Width > 0 && rect.Height > 0) {
		int bytes = 0;
		if (shape->Is_RLE_Compressed(frame)) {
			bytes = std::min(int(data[0] | (data[1] << 8)), 64);
		} else {
			bytes = std::min(rect.Width * rect.Height, 64);
		}
		for (int i = 0; i < bytes; i++) {
			print.Hash = (print.Hash ^ data[i]) * 16777619u;
		}
	}
	slot.Shape = shape;
	slot.Frame = frame;
	slot.Gen = _FpMemoGen;
	slot.Print = print;
	return(print);
}


/// <summary>
/// Expands one frame of a shape to palette indices (0 = transparent), w x h.
/// </summary>
static bool Frame_Pixels(ShapeSet const * shape, int frame, std::vector<unsigned char> & out, int & w, int & h)
{
	if (shape == NULL || frame < 0 || frame >= shape->Get_Count()) {
		return(false);
	}
	Rect const rect = shape->Get_Rect(frame);
	unsigned char const * data = static_cast<unsigned char const *>(shape->Get_Data(frame));
	w = rect.Width;
	h = rect.Height;
	if (data == NULL || w <= 0 || h <= 0 || w > 1024 || h > 1024) {
		return(false);
	}
	out.assign(size_t(w) * size_t(h), 0);

	if (!shape->Is_RLE_Compressed(frame)) {
		std::memcpy(out.data(), data, size_t(w) * size_t(h));
		return(true);
	}

	unsigned char const * line = data;
	for (int y = 0; y < h; y++) {
		int const length = line[0] | (line[1] << 8);
		if (length < 2) {
			break;
		}
		unsigned char const * p = line + 2;
		unsigned char const * const end = line + length;
		int x = 0;
		while (p < end && x < w) {
			unsigned char const value = *p++;
			if (value == 0) {
				if (p >= end) break;
				x += *p++;
			} else {
				out[size_t(y) * size_t(w) + size_t(x)] = value;
				x++;
			}
		}
		line = end;
	}
	return(true);
}


/*
 * The frame of a true-colour picture that is read for light, at one texel to a pixel of the world (TcSprite::GetFrame reduces the file's
 * own scale to that), or NULL when it gives none.
 */
static tc32::TcFrameRT const * Shining_Frame(tc32::TcSprite const * art, int frame)
{
	if (art == NULL || frame < 0 || frame >= int(art->file.frames.size())) {
		return(NULL);
	}
	tc32::Tc32Frame const & hdr = art->file.frames[size_t(frame)];
	if ((hdr.flags & tc32::FF_PRESENT) == 0 || (hdr.flags & tc32::FF_SHADOW) != 0 || (hdr.flags & tc32::FF_HAS_EMISSIVE) == 0 || hdr.w == 0 || hdr.h == 0) {
		return(NULL);
	}
	tc32::TcFrameRT const * const picture = art->GetFrame(frame);
	return((picture == NULL || !picture->present || picture->shadow) ? NULL : picture);
}


/// <summary>
/// Whether a frame of an overlay shows lamps, for keeping it off a building without power: light in its true-colour picture, or, of an
/// 8-bit one, a pixel of the palette's lamp block (240..254). Says only what is not to be drawn; no light comes of it.
/// </summary>
static bool Frame_Shows_Lamps(ShapeSet const * shape, int frame, tc32::TcSprite const * art)
{
	if (art != NULL) {
		if (tc32::TcFrameRT const * const picture = Shining_Frame(art, frame)) {
			for (tc32::TcTexel const & t : picture->texels) {
				if (t.emissive >= 120 && t.a >= 96) {
					return(true);
				}
			}
		}
		return(false);
	}
	std::vector<unsigned char> pixels;
	int w = 0;
	int h = 0;
	if (Frame_Pixels(shape, frame, pixels, w, h)) {
		for (unsigned char const p : pixels) {
			if (p >= 240 && p < 255) {
				return(true);
			}
		}
	}
	return(false);
}


bool Structure_Overlay_Is_Light(ShapeSet const * shape, int first, int last)
{
	if (shape == NULL || shape->Get_Count() <= 0) {
		return(false);
	}
	bool pending = false;
	tc32::TcSprite const * const cur_art = Try_Tc32_Draw_Sprite(shape, std::max(first, 0), pending);
	if (pending) {
		return(false);
	}
	struct LightEntry { FrameFingerprint Print; tc32::TcSprite const * Art; bool Light; };
	static std::unordered_map<uint64_t, LightEntry> _Light;
	uint64_t const lkey = Loop_Key(uint64_t(uintptr_t(shape)) << 6, first, last);
	int const count = (first >= 0) ? std::min(last, shape->Get_Count()) : shape->Get_Count();
	FrameFingerprint const print = Fingerprint(shape, std::max(first, 0));
	auto found = _Light.find(lkey);
	if (found != _Light.end() && found->second.Print == print && found->second.Art == cur_art) {
		return(found->second.Light);
	}
	if (!Try_Consume_Scan_Budget()) {
		return(false);
	}
	bool light = false;
	for (int frame = std::max(first, 0); frame < count && !light; frame++) {
		light = Frame_Shows_Lamps(shape, frame, cur_art);
	}
	_Light[lkey] = LightEntry{ print, cur_art, light };
	return(light);
}


StructureMask const * Structure_Frame_Mask(ShapeSet const * shape, int frame)
{
	if (shape == NULL || frame < 0 || frame >= shape->Get_Count()) {
		return(NULL);
	}
	uint64_t const key = Key(shape, frame, 0);
	FrameFingerprint const print = Fingerprint(shape, frame);
	auto found = _Masks.find(key);
	if (found != _Masks.end() && found->second.Print == print) {
		return(found->second.Mask.Opaque.empty() ? NULL : &found->second.Mask);
	}
	MaskEntry & entry = _Masks[key];
	entry.Print = print;
	entry.Mask = StructureMask();
	StructureMask & mask = entry.Mask;
	std::vector<unsigned char> pixels;
	int w = 0;
	int h = 0;
	if (!Frame_Pixels(shape, frame, pixels, w, h)) {
		return(NULL);
	}
	Rect const rect = shape->Get_Rect(frame);
	mask.X = rect.X - shape->Get_Width() / 2;
	mask.Y = rect.Y - shape->Get_Height() / 2;
	mask.Width = w;
	mask.Height = h;
	mask.Opaque.resize(pixels.size());
	for (size_t i = 0; i < pixels.size(); i++) {
		mask.Opaque[i] = pixels[i] != 0 ? 1 : 0;
	}
	return(&mask);
}


bool Structure_Frame_Is_Lamp_Sprite(ShapeSet const * shape, int frame)
{
	if (shape == NULL || frame < 0 || frame >= shape->Get_Count()) {
		return(false);
	}
	struct SmallEntry { FrameFingerprint Print; bool Small; };
	static std::unordered_map<uint64_t, SmallEntry> _Small;
	uint64_t const key = Key(shape, frame, 0);
	FrameFingerprint const print = Fingerprint(shape, frame);
	auto found = _Small.find(key);
	if (found != _Small.end() && found->second.Print == print) {
		return(found->second.Small);
	}
	std::vector<unsigned char> pixels;
	int w = 0;
	int h = 0;
	int opaque = 0;
	if (Frame_Pixels(shape, frame, pixels, w, h)) {
		for (unsigned char const p : pixels) {
			opaque += (p != 0) ? 1 : 0;
		}
	}
	bool const is_small = opaque > 0 && opaque <= LAMP_SPRITE_PIXELS;
	_Small[key] = SmallEntry{ print, is_small };
	return(is_small);
}


/*
 * Glowing pixels summed on a coarse grid; a cell is a window or sign when it holds enough of them.
 */
struct GlowCluster { float Sum, X, Y, R, G, B; };
static int const GLOW_CELL = 6;
static int const MAX_GLOW_LAMPS = 4;
static int const MAX_NEON_GLOW_LAMPS = 10;

struct GlowGrid
{
	GlowGrid(int w, int h) : Width((w + GLOW_CELL - 1) / GLOW_CELL), Cells(size_t(Width) * size_t((h + GLOW_CELL - 1) / GLOW_CELL), GlowCluster{ 0, 0, 0, 0, 0, 0 }) {}

	void Add(int x, int y, float glow, float r, float g, float b)
	{
		GlowCluster & cell = Cells[size_t(y / GLOW_CELL) * size_t(Width) + size_t(x / GLOW_CELL)];
		cell.Sum += glow;
		cell.X += glow * float(x);
		cell.Y += glow * float(y);
		cell.R += glow * r;
		cell.G += glow * g;
		cell.B += glow * b;
	}

	int Width;
	std::vector<GlowCluster> Cells;
};


/// <summary>
/// The strongest cells of the grid as faint lamps, none near another.
/// </summary>
static void Glow_Lamps(GlowGrid const & grid, int origin_x, int origin_y, std::vector<StructureLamp> & lamps, int max_lamps = MAX_GLOW_LAMPS)
{
	std::vector<GlowCluster> picked;
	for (GlowCluster const & g : grid.Cells) {
		if (g.Sum >= 2.0f) {
			picked.push_back(g);
		}
	}
	std::sort(picked.begin(), picked.end(), [](GlowCluster const & a, GlowCluster const & b) { return(a.Sum > b.Sum); });
	float const top = picked.empty() ? 1.0f : picked.front().Sum;
	for (GlowCluster const & g : picked) {
		if (lamps.size() >= size_t(max_lamps)) {
			break;
		}
		short const dx = short(int(g.X / g.Sum + 0.5f) + origin_x);
		short const dy = short(int(g.Y / g.Sum + 0.5f) + origin_y);
		bool near_other = false;
		for (StructureLamp const & l : lamps) {
			near_other = near_other || (int(l.DX - dx) * int(l.DX - dx) + int(l.DY - dy) * int(l.DY - dy) <= MERGE_DISTANCE * MERGE_DISTANCE);
		}
		if (near_other) {
			continue;
		}
		float const hi = std::max({ g.R, g.G, g.B, 0.001f });
		StructureLamp lamp;
		lamp.DX = dx;
		lamp.DY = dy;
		lamp.Red = g.R / hi;
		lamp.Green = g.G / hi;
		lamp.Blue = g.B / hi;
		lamp.Weight = 0.35f * std::clamp(g.Sum / top, 0.3f, 1.0f);
		lamp.Pixels = 0;
		lamp.House = 0.0f;
		lamps.push_back(lamp);
	}
}


/// <summary>
/// The lamps of an overlay's frame and the light the whole of it gives, once read.
/// </summary>
static LampEntry const & Frame_Light(ShapeSet const * shape, int frame)
{
	static LampEntry const _None{};
	if (shape == NULL || frame < 0 || frame >= shape->Get_Count()) {
		return(_None);
	}
	bool pending = false;
	tc32::TcSprite const * const art = Try_Tc32_Draw_Sprite(shape, frame, pending);
	if (art == NULL) {
		return(_None);
	}
	uint64_t const key = Key(shape, frame, 0);
	FrameFingerprint const print = Fingerprint(shape, frame);
	auto found = _Lamps.find(key);
	if (found != _Lamps.end() && found->second.Print == print && found->second.Art == art) {
		return(found->second);
	}
	if (!Try_Consume_Scan_Budget()) {
		return(_None);
	}
	LampEntry & entry = _Lamps[key];
	entry = LampEntry();
	entry.Print = print;
	entry.Art = art;
	std::vector<StructureLamp> & lamps = entry.Lamps;
	tc32::TcFrameRT const * const picture = Shining_Frame(art, frame);
	if (picture == NULL) {
		return(entry);
	}
	GlowGrid grid(picture->w, picture->h);
	for (int y = 0; y < picture->h; y++) {
		for (int x = 0; x < picture->w; x++) {
			tc32::TcTexel const & t = picture->texels[size_t(y) * size_t(picture->w) + size_t(x)];
			entry.Light.Add(picture->x + x - shape->Get_Width() / 2, picture->y + y - shape->Get_Height() / 2, t.r, t.g, t.b, t.emissive, t.a);
			if (t.emissive >= 120 && t.a >= 96) {
				grid.Add(x, y, float(t.emissive) / 255.0f, float(t.r) / 255.0f, float(t.g) / 255.0f, float(t.b) / 255.0f);
			}
		}
	}
	std::vector<GlowCluster> picked;
	for (GlowCluster const & g : grid.Cells) {
		if (g.Sum >= 1.2f) {
			picked.push_back(g);
		}
	}
	std::sort(picked.begin(), picked.end(), [](GlowCluster const & a, GlowCluster const & b) { return(a.Sum > b.Sum); });
	float const top = picked.empty() ? 1.0f : std::max(0.001f, picked.front().Sum);
	int const ox = picture->x - shape->Get_Width() / 2;
	int const oy = picture->y - shape->Get_Height() / 2;
	for (GlowCluster const & g : picked) {
		if (lamps.size() >= size_t(MAX_GLOW_LAMPS)) {
			break;
		}
		short const dx = short(int(g.X / g.Sum + 0.5f) + ox);
		short const dy = short(int(g.Y / g.Sum + 0.5f) + oy);
		bool near_other = false;
		for (StructureLamp const & l : lamps) {
			near_other = near_other || (int(l.DX - dx) * int(l.DX - dx) + int(l.DY - dy) * int(l.DY - dy) <= MERGE_DISTANCE * MERGE_DISTANCE);
		}
		if (near_other) {
			continue;
		}
		float const hi = std::max({ g.R, g.G, g.B, 0.001f });
		StructureLamp lamp;
		lamp.DX = dx;
		lamp.DY = dy;
		lamp.Red = g.R / hi;
		lamp.Green = g.G / hi;
		lamp.Blue = g.B / hi;
		lamp.Weight = 0.78f * std::clamp(g.Sum / top, 0.40f, 1.0f);
		lamp.Pixels = std::max(1, int(std::lround(g.Sum)));
		lamp.House = 0.0f;
		lamps.push_back(lamp);
	}
	return(entry);
}


std::vector<StructureLamp> const & Structure_Lamps(ShapeSet const * shape, int frame)
{
	return(Frame_Light(shape, frame).Lamps);
}


PanelLight const & Structure_Panel_Light(ShapeSet const * shape, int frame)
{
	return(Frame_Light(shape, frame).Light);
}


std::vector<StructureLamp> const & Structure_Pane_Lamps(ShapeSet const * shape, int frame)
{
	static std::vector<StructureLamp> const _None;
	if (shape == NULL || frame < 0 || frame >= shape->Get_Count()) {
		return(_None);
	}
	bool pending = false;
	tc32::TcSprite const * const art = Try_Tc32_Draw_Sprite(shape, frame, pending);
	if (art == NULL || frame >= int(art->file.frames.size()) || (art->file.frames[size_t(frame)].flags & (tc32::FF_PANES | tc32::FF_NEON)) == 0) {
		return(_None);
	}
	uint64_t const key = Key(shape, frame, 0);
	FrameFingerprint const print = Fingerprint(shape, frame);
	auto found = _Panes.find(key);
	if (found != _Panes.end() && found->second.Art == art && found->second.Print == print) {
		return(found->second.Lamps);
	}
	if (!Try_Consume_Scan_Budget()) {
		return(_None);
	}
	PaneEntry & entry = _Panes[key];
	entry.Art = art;
	entry.Print = print;
	entry.Lamps.clear();
	tc32::TcFrameRT const * const picture = Shining_Frame(art, frame);
	if (picture == NULL || (!picture->panes && !picture->neon)) {
		return(entry.Lamps);
	}
	GlowGrid grid(picture->w, picture->h);
	bool has_neon = picture->neon;
	for (int y = 0; y < picture->h; y++) {
		for (int x = 0; x < picture->w; x++) {
			tc32::TcTexel const & t = picture->texels[size_t(y) * size_t(picture->w) + size_t(x)];
			if (t.emissive >= 64 && t.a >= 128) {
				float lr = 0.0f, lg = 0.0f, lb = 0.0f, lw = 0.0f;
				float const ns = Structure_Pane_Classify_Texel(t.r, t.g, t.b, t.emissive, picture->neon, lr, lg, lb, lw);
				if (ns > 0.25f) {
					has_neon = true;
				}
				grid.Add(x, y, lw, lr, lg, lb);
			}
		}
	}
	Glow_Lamps(grid, picture->x - shape->Get_Width() / 2, picture->y - shape->Get_Height() / 2, entry.Lamps,
		has_neon ? MAX_NEON_GLOW_LAMPS : MAX_GLOW_LAMPS);
	return(entry.Lamps);
}


StructureAnimLamps const & Structure_Anim_Lamps(ShapeSet const * shape, int first, int last)
{
	static StructureAnimLamps const _None = { STRUCTURE_ANIM_NONE, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0, 0, 0, 0, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
	if (shape == NULL || shape->Get_Count() <= 0) {
		return(_None);
	}
	first = std::clamp(first, 0, shape->Get_Count() - 1);
	last = std::clamp(last, first + 1, shape->Get_Count());
	bool pending = false;
	tc32::TcSprite const * const cur_art = Try_Tc32_Draw_Sprite(shape, first, pending);
	if (pending) {
		return(_None);
	}
	struct AnimEntry { FrameFingerprint Print; tc32::TcSprite const * Art; StructureAnimLamps Lamps; };
	static std::unordered_map<uint64_t, AnimEntry> _Anim;
	uint64_t const key = (uint64_t(uintptr_t(shape)) << 26) ^ (uint64_t(first) << 10) ^ uint64_t(last);
	FrameFingerprint const print = Fingerprint(shape, first);
	auto found = _Anim.find(key);
	if (found != _Anim.end() && found->second.Print == print && found->second.Art == cur_art) {
		return(found->second.Lamps);
	}
	if (!Try_Consume_Scan_Budget()) {
		return(_None);
	}
	AnimScanScope const scan_scope;

	StructureAnimLamps out = _None;
	float sx = 0.0f, sy = 0.0f, sr = 0.0f, sg = 0.0f, sb = 0.0f, sh = 0.0f;
	int total = 0;
	int lit_frames = 0;
	int dark_frames = 0;
	int min_lit = INT_MAX;
	float cx0 = 1.0e9f, cy0 = 1.0e9f, cx1 = -1.0e9f, cy1 = -1.0e9f;
	PanelLight whole;
	for (int frame = first; frame < last; frame++) {
		int pixels = 0;
		float fx = 0.0f, fy = 0.0f;
		PanelLight const & shown = Structure_Panel_Light(shape, frame);
		whole.Add(shown);
		out.PanelMost = std::max(out.PanelMost, shown.Sum);
		for (StructureLamp const & l : Structure_Lamps(shape, frame)) {
			int const n = std::max(l.Pixels, 1);
			pixels += n;
			fx += float(l.DX) * float(n);
			fy += float(l.DY) * float(n);
			sr += l.Red * float(n);
			sg += l.Green * float(n);
			sb += l.Blue * float(n);
			sh += l.House * float(n);
		}
		if (pixels == 0) {
			dark_frames++;
			continue;
		}
		lit_frames++;
		total += pixels;
		sx += fx;
		sy += fy;
		min_lit = std::min(min_lit, pixels);
		out.MaxPixels = std::max(out.MaxPixels, pixels);
		fx /= float(pixels);
		fy /= float(pixels);
		cx0 = std::min(cx0, fx);
		cy0 = std::min(cy0, fy);
		cx1 = std::max(cx1, fx);
		cy1 = std::max(cy1, fy);
	}
	whole.Place(out.PanelDX, out.PanelDY);
	if (lit_frames > 0) {
		float const hi = std::max({ sr, sg, sb, 0.001f });
		out.DX = sx / float(total);
		out.DY = sy / float(total);
		out.Red = sr / hi;
		out.Green = sg / hi;
		out.Blue = sb / hi;
		out.House = sh / float(total);
		out.Weight = std::clamp(float(total) / float(lit_frames) / 12.0f, 0.15f, 1.0f);
		out.MinPixels = min_lit;
		out.LitFrames = lit_frames;
		out.Move = std::max(cx1 - cx0, cy1 - cy0);
		bool const moves = out.Move > 4.0f;
		// A beacon's dot stays the same size while lit; a status dot swells and shrinks, or is a pixel or two.
		bool const pulse = out.MaxPixels <= 8 && out.MaxPixels >= 2 * min_lit;
		if (out.MaxPixels <= 2) {
			out.Kind = STRUCTURE_ANIM_PULSE;
		} else if (moves) {
			out.Kind = STRUCTURE_ANIM_CHASE;
		} else if (pulse) {
			out.Kind = STRUCTURE_ANIM_PULSE;
		} else if (dark_frames > 0) {
			out.Kind = STRUCTURE_ANIM_BLINK;
		} else {
			out.Kind = STRUCTURE_ANIM_CHASE;
		}
	}
	out.DarkFrames = dark_frames;
	_Anim[key] = AnimEntry{ print, cur_art, out };
	return(_Anim[key].Lamps);
}


StructureAnimSites const & Structure_Anim_Lamp_Sites(ShapeSet const * shape, int first, int last)
{
	static StructureAnimSites const _None = { false, 0, 0, {}, {} };
	if (shape == NULL || shape->Get_Count() <= 0) {
		return(_None);
	}
	first = std::clamp(first, 0, shape->Get_Count() - 1);
	last = std::clamp(last, first + 1, shape->Get_Count());
	bool pending = false;
	tc32::TcSprite const * const cur_art = Try_Tc32_Draw_Sprite(shape, first, pending);
	if (pending) {
		return(_None);
	}
	struct SiteEntry { FrameFingerprint Print; tc32::TcSprite const * Art; StructureAnimSites Sites; };
	static std::unordered_map<uint64_t, SiteEntry> _Sites;
	uint64_t const key = (uint64_t(uintptr_t(shape)) << 26) ^ (uint64_t(first) << 10) ^ uint64_t(last);
	FrameFingerprint const print = Fingerprint(shape, first);
	auto found = _Sites.find(key);
	if (found != _Sites.end() && found->second.Print == print && found->second.Art == cur_art) {
		return(found->second.Sites);
	}
	if (!Try_Consume_Scan_Budget()) {
		return(_None);
	}
	AnimScanScope const scan_scope;
	SiteEntry & entry = _Sites[key];
	entry.Print = print;
	entry.Art = cur_art;
	entry.Sites = _None;
	StructureAnimSites & out = entry.Sites;
	out.First = first;
	out.Frames = last - first;

	// The sites: the lamps of the loop's most lit frame (the first of equals), as that frame shows them.
	int best = -1;
	int best_pixels = 0;
	for (int frame = first; frame < last; frame++) {
		int pixels = 0;
		for (StructureLamp const & l : Structure_Lamps(shape, frame)) {
			pixels += l.Pixels;
		}
		if (pixels > best_pixels) {
			best_pixels = pixels;
			best = frame;
		}
	}
	if (best < 0) {
		return(out);
	}
	for (StructureLamp const & l : Structure_Lamps(shape, best)) {
		out.Sites.push_back(StructureAnimSite{ l.DX, l.DY, l.Red, l.Green, l.Blue, l.House });
	}
	size_t const count = out.Sites.size();
	out.Lit.assign(size_t(out.Frames) * count, 0);

	/*
	 * Per frame, each lamp counts for the nearest site within the merge distance. The sites stand for the loop only when every lamp a frame
	 * has lies that near one; a light that travels over the art (mast lights climbing, welding sparks) fails this and keeps its per-frame flares.
	 */
	out.Fixed = true;
	for (int fi = 0; fi < out.Frames && out.Fixed; fi++) {
		unsigned short * const lit = &out.Lit[size_t(fi) * count];
		for (StructureLamp const & l : Structure_Lamps(shape, first + fi)) {
			int nearest = -1;
			int nearest_d = SITE_DISTANCE * SITE_DISTANCE + 1;
			for (size_t si = 0; si < count; si++) {
				int const dx = int(l.DX) - int(out.Sites[si].DX);
				int const dy = int(l.DY) - int(out.Sites[si].DY);
				if (dx * dx + dy * dy < nearest_d) {
					nearest_d = dx * dx + dy * dy;
					nearest = int(si);
				}
			}
			if (nearest < 0) {
				out.Fixed = false;
				break;
			}
			lit[nearest] = static_cast<unsigned short>(std::min(int(lit[nearest]) + l.Pixels, 0xFFFF));
		}
	}
	return(out);
}


void Structure_Anim_Lamps_Log(char const * building, char const * anim, int first, int last, StructureAnimLamps const & lamps, StructureAnimSites const * sites)
{
	// Keyed by the names' addresses (the type classes' own fields) and the result, so another theatre's art logs again.
	static std::set<std::tuple<void const *, void const *, int, int, int, int>> _Logged;
	int const site_count = (sites != NULL) ? int(sites->Sites.size()) : -1;
	if (!_Logged.insert({ building, anim, (first << 16) ^ last, int(lamps.Kind) ^ ((site_count + 1) << 4), (lamps.LitFrames << 16) ^ lamps.DarkFrames, (lamps.MinPixels << 16) ^ lamps.MaxPixels }).second) {
		return;
	}
	static char const * const _Names[] = { "none", "pulse", "blink", "chase" };
	int const kind = std::clamp(int(lamps.Kind), 0, 3);
	DebugString("[GPULIGHT_ANIMLAMP] %s %s frames=%d..%d kind=%s lit=%d dark=%d px=%d..%d move=%.1f light=%s flares=%s sites=%d\n",
		building != NULL ? building : "?", anim != NULL ? anim : "?", first, last - 1, _Names[kind],
		lamps.LitFrames, lamps.DarkFrames, lamps.LitFrames > 0 ? lamps.MinPixels : 0, lamps.MaxPixels, lamps.Move,
		(lamps.Kind == STRUCTURE_ANIM_BLINK || lamps.Kind == STRUCTURE_ANIM_CHASE) ? "yes" : "no",
		(sites != NULL && sites->Fixed) ? "fixed" : "per-frame", std::max(site_count, 0));
}


bool Structure_Frame_Indices(ShapeSet const * shape, int frame, std::vector<unsigned char> & out, int & w, int & h, int & origin_x, int & origin_y)
{
	if (!Frame_Pixels(shape, frame, out, w, h)) {
		return(false);
	}
	Rect const rect = shape->Get_Rect(frame);
	origin_x = rect.X - shape->Get_Width() / 2;
	origin_y = rect.Y - shape->Get_Height() / 2;
	return(true);
}
