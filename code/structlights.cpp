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

#include "_palette.h"
#include "dbgprint.h"
#include "gpumaterial.h"
#include "isotype.h"
#include "palette.h"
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
 * The caches are keyed by the shape's address and the frame. Shape data can be released while the
 * game runs (theater mixfiles are freed and recached on a theater change, demand-loaded animation
 * and buildup art is deleted after use) and another shape can later be loaded at the same address,
 * so each entry also keeps a fingerprint of the frame it was scanned from; an entry whose
 * fingerprint no longer matches is scanned again (2026-11-15). Before, such an entry handed the
 * old shape's lamps to the new one, at the old art's places.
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
// Load: the theatre load whose ground colours the entry was scanned with, 0 for the units' palette.
struct LampEntry { FrameFingerprint Print; int First = -1; int Last = -1; LampPalette Palette = LampPalette::UNIT; int Load = 0; tc32::TcSprite const * Art = NULL; std::vector<StructureLamp> Lamps; };
struct MaskEntry { FrameFingerprint Print; StructureMask Mask; };
static std::unordered_map<uint64_t, LampEntry> _Lamps;
static std::unordered_map<uint64_t, MaskEntry> _Masks;
static std::unordered_map<uint64_t, LampEntry> _Glows;
struct PaneEntry { FrameFingerprint Print; tc32::TcSprite const * Art = NULL; std::vector<StructureLamp> Lamps; };
static std::unordered_map<uint64_t, PaneEntry> _Panes;

static const int MAX_LAMPS = 8;					// Lamps kept per frame.
static const int MAX_LAMP_PIXELS = 48;			// A bigger lit patch is a bright surface, not a lamp.
static const int MERGE_DISTANCE = 9;			// Body clusters closer than this (pixels) are one lamp.
static const int OVERLAY_MERGE_DISTANCE = 3;	// An animation's lights are small separate dots (a chase along a door, rungs up a tower): only touching ones merge.
static const int SITE_DISTANCE = 4;				// A lit pixel counts for the fixed site nearest within this many pixels.
static const int OVERLAY_MAX_LAMPS = 14;		// Lamps kept per overlay frame.
static const int LAMP_SPRITE_PIXELS = 400;		// matbake.py emissive_stage2: a frame this small is a lamp sprite.


static PaletteClass const & Colours_Of(LampPalette palette)
{
	return(palette == LampPalette::UNIT ? SchemePalette : IsometricTileTypeClass::Ground_Palette(palette == LampPalette::BORROWED_GROUND));
}

static int Load_Of(LampPalette palette)
{
	return(palette == LampPalette::UNIT ? 0 : IsometricTileTypeClass::LoadCount);
}

static uint64_t Key(ShapeSet const * shape, int frame, int extra)
{
	return((uint64_t(uintptr_t(shape)) << 26) ^ (uint64_t(unsigned(frame) & 0xFFFFF) << 6) ^ uint64_t(extra & 63));
}

// A scan with the loop's flash test also depends on the loop: its frames are part of the key.
static uint64_t Loop_Key(uint64_t key, int first, int last)
{
	return(first < 0 ? key : key ^ ((uint64_t(unsigned(first) & 0xFFF) << 44) ^ (uint64_t(unsigned(last) & 0xFFF) << 52)));
}

// The cache key's extra bits: an overlay scan (bit 0) and the animation's glow ramp index, 16..31 stored as 1..16 (bits 1..5).
static int Scan_Extra(bool overlay, int glow)
{
	int const g = (overlay && glow >= HOUSE_RAMP_FIRST && glow <= HOUSE_RAMP_LAST) ? glow - HOUSE_RAMP_FIRST + 1 : 0;
	return((overlay ? 1 : 0) | (g << 1));
}


/// <summary>
/// The shape's size and frame count, the frame's rectangle, and a hash of the frame's first bytes
/// (its first RLE line, or up to 64 pixels): enough to tell one shape from another that was later
/// loaded at the same address. Reads only bytes that belong to the frame.
/// </summary>
static FrameFingerprint Fingerprint(ShapeSet const * shape, int frame)
{
	Rect const rect = shape->Get_Rect(frame);
	FrameFingerprint print = { shape->Get_Count(), shape->Get_Width(), shape->Get_Height(), rect.X, rect.Y, rect.Width, rect.Height, 2166136261u };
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


/// <summary>
/// Is this palette entry a lit colour? Rules in structlightrules.h: near white or a strong colour on a body, and on an
/// overlay animation also the lamp block and the glow ramp steps of the animation (glow = highest house ramp index).
/// </summary>
static bool Is_Lit_Index(PaletteClass const & colours, int index, bool overlay, int glow, float & r, float & g, float & b, float & bright, bool * ramp = NULL, bool * coloured = NULL, bool flash = false, bool * house = NULL, bool * flash_only = NULL)
{
	if (index <= 0) {
		return(false);
	}
	RGBClass const & c = colours[index];
	LampPixel lp;
	bool only_flash = false;
	if (!Lamp_Pixel(index, c.Get_Red(), c.Get_Green(), c.Get_Blue(), overlay, glow, lp)) {
		if (!(overlay && flash && Flash_Pixel(index, c.Get_Red(), c.Get_Green(), c.Get_Blue(), lp))) {
			return(false);
		}
		only_flash = true;
	}
	r = lp.Red;
	g = lp.Green;
	b = lp.Blue;
	bright = lp.Bright;
	if (ramp != NULL) *ramp = lp.Ramp;
	if (coloured != NULL) *coloured = lp.Coloured;
	if (house != NULL) *house = lp.House;
	if (flash_only != NULL) *flash_only = only_flash;
	return(true);
}


/// <summary>
/// The lit-by-flash masks of the frames first .. last - 1 of an animation shape (Flash_Masks in structlightrules.h),
/// one per frame, or NULL when the loop cannot be a flash candidate. Cached per shape and loop.
/// </summary>
static std::vector<std::vector<unsigned char>> const * Loop_Flash(ShapeSet const * shape, int first, int last)
{
	if (shape == NULL || first < 0 || last - first < 2 || last > shape->Get_Count() || last - first > 256) {
		return(NULL);
	}
	struct FlashEntry { FrameFingerprint Print; int First, Last; std::vector<std::vector<unsigned char>> Masks; };
	static std::unordered_map<uint64_t, FlashEntry> _Flash;
	uint64_t const key = Loop_Key(uint64_t(uintptr_t(shape)) << 6, first, last);
	FrameFingerprint const print = Fingerprint(shape, first);
	auto found = _Flash.find(key);
	if (found != _Flash.end() && found->second.Print == print && found->second.First == first && found->second.Last == last) {
		return(found->second.Masks.empty() ? NULL : &found->second.Masks);
	}
	FlashEntry & entry = _Flash[key];
	entry.Print = print;
	entry.First = first;
	entry.Last = last;
	entry.Masks.clear();
	std::vector<std::vector<unsigned char>> pixels(size_t(last - first));
	std::vector<LoopFrame> frames(size_t(last - first));
	for (int frame = first; frame < last; frame++) {
		int w = 0;
		int h = 0;
		size_t const at = size_t(frame - first);
		frames[at] = LoopFrame{ 0, 0, 0, 0, NULL };
		if (Frame_Pixels(shape, frame, pixels[at], w, h)) {
			Rect const rect = shape->Get_Rect(frame);
			frames[at] = LoopFrame{ rect.X, rect.Y, w, h, pixels[at].data() };
		}
	}
	Flash_Masks(frames, entry.Masks);
	return(&entry.Masks);
}


bool Structure_Overlay_Is_Light(ShapeSet const * shape, int glow, int first, int last)
{
	if (shape == NULL || shape->Get_Count() <= 0) {
		return(false);
	}
	struct LightEntry { FrameFingerprint Print; bool Light; };
	static std::unordered_map<uint64_t, LightEntry> _Light;
	uint64_t const lkey = Loop_Key((uint64_t(uintptr_t(shape)) << 6) ^ uint64_t(Scan_Extra(true, glow)), first, last);
	int const count = (first >= 0) ? std::min(last, shape->Get_Count()) : shape->Get_Count();
	FrameFingerprint const print = Fingerprint(shape, std::max(first, 0));
	auto found = _Light.find(lkey);
	if (found != _Light.end() && found->second.Print == print) {
		return(found->second.Light);
	}
	bool light = false;
	for (int frame = std::max(first, 0); frame < count && !light; frame++) {
		light = !Structure_Lamps(shape, frame, true, glow, first, last).empty();
	}
	_Light[lkey] = LightEntry{ print, light };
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


static void Tc32_Overlay_Lamps(ShapeSet const * shape, int frame, std::vector<StructureLamp> & lamps);

std::vector<StructureLamp> const & Structure_Lamps(ShapeSet const * shape, int frame, bool overlay, int glow, int first, int last, LampPalette palette)
{
	static std::vector<StructureLamp> const _None;
	if (shape == NULL || frame < 0 || frame >= shape->Get_Count()) {
		return(_None);
	}
	// The loop's flash test needs the loop; a body, a frame outside it or an animation marked no-flash is scanned without it.
	bool const in_loop = overlay && glow >= 0 && first >= 0 && frame >= first && frame < last;
	if (!in_loop) {
		first = -1;
		last = -1;
	}
	uint64_t const key = Loop_Key(Key(shape, frame, Scan_Extra(overlay, glow)), first, last);
	FrameFingerprint const print = Fingerprint(shape, frame);
	tc32::TcSprite const * const cur_art = overlay ? Tc32_Sprite(shape) : NULL;
	auto found = _Lamps.find(key);
	if (found != _Lamps.end() && found->second.Print == print && found->second.First == first && found->second.Last == last
		&& found->second.Palette == palette && found->second.Load == Load_Of(palette) && found->second.Art == cur_art) {
		return(found->second.Lamps);
	}

	PaletteClass const & colours = Colours_Of(palette);
	LampEntry & entry = _Lamps[key];
	entry.Print = print;
	entry.Palette = palette;
	entry.Load = Load_Of(palette);
	entry.First = first;
	entry.Last = last;
	entry.Art = cur_art;
	entry.Lamps.clear();
	std::vector<StructureLamp> & lamps = entry.Lamps;

	std::vector<unsigned char> pixels;
	int w = 0;
	int h = 0;
	if (!Frame_Pixels(shape, frame, pixels, w, h)) {
		return(lamps);
	}
	Rect const rect = shape->Get_Rect(frame);
	int const origin_x = rect.X - shape->Get_Width() / 2;		// Frame pixel -> offset from the shape centre.
	int const origin_y = rect.Y - shape->Get_Height() / 2;
	int const min_pixels = overlay ? 1 : 2;
	std::vector<std::vector<unsigned char>> const * const loop_flash = in_loop ? Loop_Flash(shape, first, last) : NULL;
	unsigned char const * const flash = (loop_flash != NULL && (*loop_flash)[size_t(frame - first)].size() == pixels.size())
		? (*loop_flash)[size_t(frame - first)].data() : NULL;

	/*
	 * Connected patches of lit pixels (4-neighbour flood fill).
	 */
	struct Patch { float SumX, SumY, R, G, B, Bright; int Count; int Ramp; int House; int Flash; };
	std::vector<Patch> patches;
	std::vector<unsigned char> seen(pixels.size(), 0);
	std::vector<int> stack;
	// Each lit pixel's colour class: 0 not lit, else 1 + (coloured ? 1 : 0). An overlay's flood fill only joins pixels of one class, so a coloured sign on a white panel is its own patch.
	std::vector<unsigned char> cls(pixels.size(), 0);
	for (size_t i = 0; i < pixels.size(); i++) {
		float r, g, b, br;
		bool coloured = false;
		if (Is_Lit_Index(colours, pixels[i], overlay, glow, r, g, b, br, NULL, &coloured, flash != NULL && flash[i] != 0)) {
			cls[i] = (overlay && coloured) ? 2 : 1;
		}
	}
	int const patch_limit = Lamp_Patch_Limit(overlay, overlay && glow >= HOUSE_RAMP_FIRST);
	for (int start = 0; start < w * h; start++) {
		if (seen[start] || cls[start] == 0) {
			continue;
		}
		Patch patch = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
		unsigned char const pclass = cls[start];
		stack.clear();
		stack.push_back(start);
		seen[start] = 1;
		while (!stack.empty()) {
			int const at = stack.back();
			stack.pop_back();
			float pr, pg, pb, pbr;
			bool pramp = false;
			bool phouse = false;
			bool pflash = false;
			Is_Lit_Index(colours, pixels[at], overlay, glow, pr, pg, pb, pbr, &pramp, NULL, flash != NULL && flash[at] != 0, &phouse, &pflash);
			int const x = at % w;
			int const y = at / w;
			patch.SumX += float(x);
			patch.SumY += float(y);
			patch.R += pr;
			patch.G += pg;
			patch.B += pb;
			patch.Bright += pbr;
			patch.Count++;
			patch.Ramp += pramp ? 1 : 0;
			patch.House += phouse ? 1 : 0;
			patch.Flash += pflash ? 1 : 0;
			int const next[4] = { x > 0 ? at - 1 : -1, x < w - 1 ? at + 1 : -1, y > 0 ? at - w : -1, y < h - 1 ? at + w : -1 };
			for (int n : next) {
				if (n >= 0 && !seen[n] && cls[n] == pclass) {
					seen[n] = 1;
					stack.push_back(n);
				}
			}
		}

		/*
		 * A lamp is a small patch clearly brighter than the art around it; a highlight on bright
		 * paint is not. A patch of the overlay lamp block or glow ramp is lit by its palette index
		 * alone and needs no such contrast.
		 */
		if (patch.Count < min_pixels || patch.Count > (patch.Ramp * 2 >= patch.Count ? patch_limit : MAX_LAMP_PIXELS)
			|| (patch.Flash * 2 >= patch.Count && patch.Count < FLASH_MIN_PATCH)) {
			continue;
		}
		float ring = 0.0f;
		int ring_count = 0;
		float ring_sat = 0.0f;
		int ring_sat_count = 0;
		int const x0 = int(patch.SumX / patch.Count + 0.5f);
		int const y0 = int(patch.SumY / patch.Count + 0.5f);
		int const span = 2 + int(patch.Count / 6);
		for (int yy = std::max(0, y0 - span); yy <= std::min(h - 1, y0 + span); yy++) {
			for (int xx = std::max(0, x0 - span); xx <= std::min(w - 1, x0 + span); xx++) {
				unsigned char const index = pixels[yy * w + xx];
				float tr, tg, tb, tbr;
				if (index == 0 || Is_Lit_Index(colours, index, overlay, glow, tr, tg, tb, tbr, NULL, NULL, flash != NULL && flash[yy * w + xx] != 0)) {
					continue;
				}
				RGBClass const & c = colours[index];
				int const hi = std::max({int(c.Get_Red()), int(c.Get_Green()), int(c.Get_Blue())});
				int const lo = std::min({int(c.Get_Red()), int(c.Get_Green()), int(c.Get_Blue())});
				ring += float(hi) / 255.0f;
				ring_count++;
				if (index < 16 || index > 31) {
					ring_sat += float(hi - lo) / float(std::max(hi, 1));
					ring_sat_count++;
				}
			}
		}
		float const mean = patch.Bright / float(patch.Count);
		bool const ramp_patch = patch.Ramp * 2 >= patch.Count;
		if (!ramp_patch && ring_count > 0 && ring / float(ring_count) > 0.62f * mean) {
			/*
			 * On an overlay, a pure-colour dot on grey or snow-white paint is still a lamp: it stands out by hue
			 * where it cannot by brightness (the Construction Yard's amber roof chase on the snow art). House
			 * colour pixels are remapped when drawn, so their palette hue says nothing. Single stray pixels are
			 * left out: they would turn a damaged Waste Facility's status dot into a chase.
			 */
			float const phi = std::max({ patch.R, patch.G, patch.B, 0.001f });
			float const psat = 1.0f - std::min({ patch.R, patch.G, patch.B }) / phi;
			float const rsat = (ring_sat_count > 0) ? ring_sat / float(ring_sat_count) : 1.0f;
			bool const hue_lamp = overlay && patch.Count >= 3 && psat >= 0.9f && rsat <= 0.3f && ring / float(ring_count) <= 0.85f * mean;
			if (!hue_lamp) {
				continue;
			}
		}
		patches.push_back(patch);
	}

	/*
	 * Merge nearby patches (a row of window panes is one lamp), then keep the strongest.
	 */
	int const merge_distance = overlay ? OVERLAY_MERGE_DISTANCE : MERGE_DISTANCE;
	bool merged = true;
	while (merged) {
		merged = false;
		for (size_t i = 0; i < patches.size() && !merged; i++) {
			for (size_t j = i + 1; j < patches.size(); j++) {
				float const dx = patches[i].SumX / patches[i].Count - patches[j].SumX / patches[j].Count;
				float const dy = patches[i].SumY / patches[i].Count - patches[j].SumY / patches[j].Count;
				if (dx * dx + dy * dy <= float(merge_distance * merge_distance)) {
					patches[i].SumX += patches[j].SumX;
					patches[i].SumY += patches[j].SumY;
					patches[i].R += patches[j].R;
					patches[i].G += patches[j].G;
					patches[i].B += patches[j].B;
					patches[i].Bright += patches[j].Bright;
					patches[i].Count += patches[j].Count;
					patches[i].Ramp += patches[j].Ramp;
					patches[i].House += patches[j].House;
					patches[i].Flash += patches[j].Flash;
					patches.erase(patches.begin() + j);
					merged = true;
					break;
				}
			}
		}
	}
	std::sort(patches.begin(), patches.end(), [](Patch const & a, Patch const & b) { return(a.Bright > b.Bright); });
	size_t const max_lamps = overlay ? size_t(OVERLAY_MAX_LAMPS) : size_t(MAX_LAMPS);
	if (patches.size() > max_lamps) {
		patches.resize(max_lamps);
	}

	float const top = patches.empty() ? 1.0f : std::max(0.001f, patches.front().Bright);
	for (Patch const & p : patches) {
		float r = p.R / p.Count;
		float g = p.G / p.Count;
		float b = p.B / p.Count;
		float const hi = std::max({r, g, b, 0.001f});
		StructureLamp lamp;
		lamp.DX = short(int(p.SumX / p.Count + 0.5f) + origin_x);
		lamp.DY = short(int(p.SumY / p.Count + 0.5f) + origin_y);
		lamp.Red = r / hi;
		lamp.Green = g / hi;
		lamp.Blue = b / hi;
		lamp.Weight = std::clamp(p.Bright / top, 0.0f, 1.0f);
		lamp.Pixels = p.Count;
		lamp.House = float(p.House) / float(p.Count);
		lamps.push_back(lamp);
	}
	if (overlay && lamps.empty()) {
		Tc32_Overlay_Lamps(shape, frame, lamps);
	}
	return(lamps);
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
/// The strongest cells of the grid as faint lamps, none near another or near one of the lamps already found.
/// </summary>
static void Glow_Lamps(GlowGrid const & grid, std::vector<StructureLamp> const & found_lamps, int origin_x, int origin_y, std::vector<StructureLamp> & lamps, int max_lamps = MAX_GLOW_LAMPS)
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
		for (StructureLamp const & l : found_lamps) {
			near_other = near_other || (int(l.DX - dx) * int(l.DX - dx) + int(l.DY - dy) * int(l.DY - dy) <= MERGE_DISTANCE * MERGE_DISTANCE);
		}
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


static void Tc32_Overlay_Lamps(ShapeSet const * shape, int frame, std::vector<StructureLamp> & lamps)
{
	tc32::TcSprite const * const art = (shape != NULL && frame >= 0 && frame < shape->Get_Count()) ? Tc32_Sprite(shape) : NULL;
	tc32::TcFrameRT const * const picture = (art != NULL) ? art->GetFrame(frame) : NULL;
	if (picture == NULL || !picture->present || picture->shadow) {
		return;
	}
	int const s = std::max(1, int(art->file.scale));
	float const inv_area = 1.0f / float(s * s);
	GlowGrid grid((picture->w + s - 1) / s, (picture->h + s - 1) / s);
	for (int y = 0; y < picture->h; y++) {
		for (int x = 0; x < picture->w; x++) {
			tc32::TcTexel const & t = picture->texels[size_t(y) * size_t(picture->w) + size_t(x)];
			if (t.emissive >= 120 && t.a >= 96) {
				float const w = (float(t.emissive) / 255.0f) * inv_area;
				grid.Add(x / s, y / s, w, float(t.r) / 255.0f, float(t.g) / 255.0f, float(t.b) / 255.0f);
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
	int const ox = picture->x / s - shape->Get_Width() / 2;
	int const oy = picture->y / s - shape->Get_Height() / 2;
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
}


std::vector<StructureLamp> const * Structure_Pane_Lamps(ShapeSet const * shape, int frame, bool is_house)
{
	static std::vector<StructureLamp> const _Dark;
	tc32::TcSprite const * const art = (shape != NULL && frame >= 0 && frame < shape->Get_Count()) ? Tc32_Sprite(shape) : NULL;
	tc32::TcFrameRT const * const picture = (art != NULL) ? art->GetFrame(frame) : NULL;
	if (picture == NULL || !picture->present) {
		return(NULL);
	}
	if (!picture->panes && !picture->neon) {
		return(is_house ? &_Dark : NULL);
	}
	PaneEntry & entry = _Panes[Key(shape, frame, 0)];
	FrameFingerprint const print = Fingerprint(shape, frame);
	if (entry.Art != art || !(entry.Print == print)) {
		entry.Art = art;
		entry.Print = print;
		entry.Lamps.clear();
		int const s = std::max(1, int(art->file.scale));
		float const inv_area = 1.0f / float(s * s);
		GlowGrid grid((picture->w + s - 1) / s, (picture->h + s - 1) / s);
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
					grid.Add(x / s, y / s, lw * inv_area, lr, lg, lb);
				}
			}
		}
		Glow_Lamps(grid, {}, picture->x / s - shape->Get_Width() / 2, picture->y / s - shape->Get_Height() / 2, entry.Lamps,
			has_neon ? MAX_NEON_GLOW_LAMPS : MAX_GLOW_LAMPS);
	}
	return(&entry.Lamps);
}


std::vector<StructureLamp> const & Structure_Glow_Lamps(ShapeSet const * shape, int frame, LampPalette palette)
{
	static std::vector<StructureLamp> const _None;
	if (shape == NULL || frame < 0 || frame >= shape->Get_Count()) {
		return(_None);
	}
	uint64_t const key = Key(shape, frame, 0);
	FrameFingerprint const print = Fingerprint(shape, frame);
	auto found = _Glows.find(key);
	if (found != _Glows.end() && found->second.Print == print && found->second.Palette == palette && found->second.Load == Load_Of(palette)) {
		return(found->second.Lamps);
	}
	LampEntry & entry = _Glows[key];
	entry.Print = print;
	entry.Palette = palette;
	entry.Load = Load_Of(palette);
	entry.Lamps.clear();
	std::vector<StructureLamp> & lamps = entry.Lamps;

	GpuMaterialFrame map;
	Rect const rect = shape->Get_Rect(frame);
	if (!GpuMaterial_Find_Frame(shape, frame, map) || map.Texels == NULL || map.Category != GpuMaterialLook::MAT_STRUCTURE
		|| map.X != rect.X || map.Y != rect.Y || map.W != rect.Width || map.H != rect.Height) {
		return(lamps);
	}
	std::vector<unsigned char> pixels;
	int w = 0;
	int h = 0;
	if (!Frame_Pixels(shape, frame, pixels, w, h) || w != map.W || h != map.H) {
		return(lamps);
	}
	int const origin_x = rect.X - shape->Get_Width() / 2;
	int const origin_y = rect.Y - shape->Get_Height() / 2;
	std::vector<StructureLamp> const & found_lamps = Structure_Lamps(shape, frame, false, 0, -1, -1, palette);
	PaletteClass const & colours = Colours_Of(palette);

	GlowGrid grid(w, h);
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			int const em = map.Texels[(size_t(y) * size_t(w) + size_t(x)) * 4 + 3] & 31;
			if (em < 8 || pixels[size_t(y) * size_t(w) + size_t(x)] == 0) {
				continue;
			}
			RGBClass const & c = colours[pixels[size_t(y) * size_t(w) + size_t(x)]];
			grid.Add(x, y, float(em) / 31.0f, float(c.Get_Red()), float(c.Get_Green()), float(c.Get_Blue()));
		}
	}
	Glow_Lamps(grid, found_lamps, origin_x, origin_y, lamps);
	return(lamps);
}


StructureAnimLamps const & Structure_Anim_Lamps(ShapeSet const * shape, int first, int last, int glow)
{
	static StructureAnimLamps const _None = { STRUCTURE_ANIM_NONE, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0, 0, 0, 0, 0.0f, 0.0f };
	if (shape == NULL || shape->Get_Count() <= 0) {
		return(_None);
	}
	first = std::clamp(first, 0, shape->Get_Count() - 1);
	last = std::clamp(last, first + 1, shape->Get_Count());
	struct AnimEntry { FrameFingerprint Print; StructureAnimLamps Lamps; };
	static std::unordered_map<uint64_t, AnimEntry> _Anim;
	uint64_t const key = (uint64_t(uintptr_t(shape)) << 26) ^ (uint64_t(Scan_Extra(true, glow)) << 20) ^ (uint64_t(first) << 10) ^ uint64_t(last);
	FrameFingerprint const print = Fingerprint(shape, first);
	auto found = _Anim.find(key);
	if (found != _Anim.end() && found->second.Print == print) {
		return(found->second.Lamps);
	}

	StructureAnimLamps out = _None;
	float sx = 0.0f, sy = 0.0f, sr = 0.0f, sg = 0.0f, sb = 0.0f, sh = 0.0f;
	int total = 0;
	int lit_frames = 0;
	int dark_frames = 0;
	int min_lit = INT_MAX;
	float cx0 = 1.0e9f, cy0 = 1.0e9f, cx1 = -1.0e9f, cy1 = -1.0e9f;
	for (int frame = first; frame < last; frame++) {
		int pixels = 0;
		float fx = 0.0f, fy = 0.0f;
		for (StructureLamp const & l : Structure_Lamps(shape, frame, true, glow, first, last)) {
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
	_Anim[key] = AnimEntry{ print, out };
	return(_Anim[key].Lamps);
}


StructureAnimSites const & Structure_Anim_Lamp_Sites(ShapeSet const * shape, int first, int last, int glow)
{
	static StructureAnimSites const _None = { false, 0, 0, {}, {} };
	if (shape == NULL || shape->Get_Count() <= 0) {
		return(_None);
	}
	first = std::clamp(first, 0, shape->Get_Count() - 1);
	last = std::clamp(last, first + 1, shape->Get_Count());
	struct SiteEntry { FrameFingerprint Print; StructureAnimSites Sites; };
	static std::unordered_map<uint64_t, SiteEntry> _Sites;
	uint64_t const key = (uint64_t(uintptr_t(shape)) << 26) ^ (uint64_t(Scan_Extra(true, glow)) << 20) ^ (uint64_t(first) << 10) ^ uint64_t(last);
	FrameFingerprint const print = Fingerprint(shape, first);
	auto found = _Sites.find(key);
	if (found != _Sites.end() && found->second.Print == print) {
		return(found->second.Sites);
	}
	SiteEntry & entry = _Sites[key];
	entry.Print = print;
	entry.Sites = _None;
	StructureAnimSites & out = entry.Sites;
	out.First = first;
	out.Frames = last - first;

	// The sites: the lamps of the loop's most lit frame (the first of equals), as that frame shows them.
	int best = -1;
	int best_pixels = 0;
	for (int frame = first; frame < last; frame++) {
		int pixels = 0;
		for (StructureLamp const & l : Structure_Lamps(shape, frame, true, glow, first, last)) {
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
	for (StructureLamp const & l : Structure_Lamps(shape, best, true, glow, first, last)) {
		out.Sites.push_back(StructureAnimSite{ l.DX, l.DY, l.Red, l.Green, l.Blue, l.House });
	}
	size_t const count = out.Sites.size();
	out.Lit.assign(size_t(out.Frames) * count, 0);

	/*
	 * Per frame, each lit pixel counts for the nearest site within the merge distance. A frame whose own scan
	 * finds no lamp lights no site (a blinker's dark frames stay dark). The sites stand for the loop only when
	 * every lamp a frame finds lies within the merge distance of a site lit in that frame; a light that travels
	 * over the art (mast lights climbing, welding sparks) fails this and keeps its per-frame flares.
	 */
	out.Fixed = true;
	std::vector<std::vector<unsigned char>> const * const loop_flash = (glow >= 0) ? Loop_Flash(shape, first, last) : NULL;
	std::vector<unsigned char> pixels;
	for (int fi = 0; fi < out.Frames && out.Fixed; fi++) {
		int const frame = first + fi;
		std::vector<StructureLamp> const & lamps = Structure_Lamps(shape, frame, true, glow, first, last);
		if (lamps.empty()) {
			continue;
		}
		unsigned short * lit = &out.Lit[size_t(fi) * count];
		int w = 0;
		int h = 0;
		if (Frame_Pixels(shape, frame, pixels, w, h)) {
			Rect const rect = shape->Get_Rect(frame);
			int const origin_x = rect.X - shape->Get_Width() / 2;
			int const origin_y = rect.Y - shape->Get_Height() / 2;
			unsigned char const * const site_flash = (loop_flash != NULL && (*loop_flash)[size_t(fi)].size() == pixels.size()) ? (*loop_flash)[size_t(fi)].data() : NULL;
			for (int y = 0; y < h; y++) {
				for (int x = 0; x < w; x++) {
					float r, g, b, br;
					if (!Is_Lit_Index(SchemePalette, pixels[size_t(y) * size_t(w) + size_t(x)], true, glow, r, g, b, br, NULL, NULL, site_flash != NULL && site_flash[size_t(y) * size_t(w) + size_t(x)] != 0)) {
						continue;
					}
					int nearest = -1;
					int nearest_d = SITE_DISTANCE * SITE_DISTANCE + 1;
					for (size_t si = 0; si < count; si++) {
						int const dx = origin_x + x - int(out.Sites[si].DX);
						int const dy = origin_y + y - int(out.Sites[si].DY);
						if (dx * dx + dy * dy < nearest_d) {
							nearest_d = dx * dx + dy * dy;
							nearest = int(si);
						}
					}
					if (nearest >= 0 && lit[nearest] < 0xFFFF) {
						lit[nearest]++;
					}
				}
			}
		}
		for (StructureLamp const & l : lamps) {
			bool near_site = false;
			for (size_t si = 0; si < count && !near_site; si++) {
				int const dx = int(l.DX) - int(out.Sites[si].DX);
				int const dy = int(l.DY) - int(out.Sites[si].DY);
				near_site = lit[si] > 0 && dx * dx + dy * dy <= SITE_DISTANCE * SITE_DISTANCE;
			}
			out.Fixed = out.Fixed && near_site;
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
