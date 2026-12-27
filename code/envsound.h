/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

/// <summary>
/// The model behind the environment sounds of the ambient layer (water, waterfalls, Tiberium
/// fields and contaminated ground). It knows nothing of the game: the caller describes the cells
/// and the listener, and gets back where the few environment voices should be and how loud.
/// Everything here is presentation only and deterministic for the same input.
/// </summary>
namespace EnvSound {

	enum Kind {
		KIND_SHORE,			// Water beside land: lapping.
		KIND_RIVER,			// Water in a narrow, long channel: flowing.
		KIND_SEA,			// Other open water: a slow bed.
		KIND_FALL,			// Waterfall tiles.
		KIND_TIB_GREEN,
		KIND_TIB_BLUE,
		KIND_VEIN,
		KIND_VEINHOLE,
		KIND_FLORA,			// Blossom trees and other Tiberium flora.
		KIND_MOLD,			// Tiberium-poisoned ground tiles (crystal, blue mold).
		KIND_SWAMP,			// Green Goop / Swamp tiles.
		KIND_CAVE,			// Water cave mouths cut into cliffs at the water line.
		KIND_TREES,			// Non-Tiberium forest / tree groves.
		KIND_ICE,			// Frozen ice sheet expanses.
		KIND_SAND,			// Desert sand dunes.
		KIND_URBAN,			// Dense urban city blocks (Tokyo Blue Zone).
		KIND_SHRINE,		// Shinto shrines, temples, pagodas, torii gates.
		KIND_COUNT,
		KIND_NONE = KIND_COUNT
	};

	enum Family {
		FAMILY_WATER,
		FAMILY_FALL,
		FAMILY_TIBERIUM,
		FAMILY_CONTAMINATED,
		FAMILY_BIOME,
		FAMILY_COUNT
	};

	inline Family Family_Of(int kind)
	{
		switch (kind) {
			case KIND_SHORE:
			case KIND_RIVER:
			case KIND_SEA:
			case KIND_CAVE:			return(FAMILY_WATER);
			case KIND_FALL:			return(FAMILY_FALL);
			case KIND_TIB_GREEN:
			case KIND_TIB_BLUE:		return(FAMILY_TIBERIUM);
			case KIND_TREES:
			case KIND_ICE:
			case KIND_SAND:
			case KIND_URBAN:
			case KIND_SHRINE:		return(FAMILY_BIOME);
			default:				break;
		}
		return(FAMILY_CONTAMINATED);
	}

	/// What a cell is made of, as far as water is concerned. Ice is frozen and silent.
	enum Ground : uint8_t {
		GROUND_VOID,		// No cell (off the map).
		GROUND_LAND,
		GROUND_WATER,
		GROUND_ICE,
		GROUND_FALL
	};

	inline bool Is_Wet(uint8_t g) { return(g == GROUND_WATER || g == GROUND_FALL); }
	inline bool Is_Bank(uint8_t g) { return(g == GROUND_LAND || g == GROUND_ICE); }

	/// <summary>
	/// The water kind of every cell of a w x h grid (row major), written to out. A waterfall
	/// tile is a fall. Water whose narrowest crossing between banks (along either cell axis or
	/// either diagonal) is at most channel cells, and whose longest run is more than twice that,
	/// is a river. Other water with land or ice beside it, or as narrow but short (a pond), is
	/// shore; the rest is open water.
	/// Land, ice and void are KIND_NONE. Water that runs off the map is never counted as narrow.
	/// </summary>
	inline void Classify_Water(std::vector<uint8_t> const & ground, int w, int h, int channel, std::vector<uint8_t> & out)
	{
		out.assign(size_t(w) * size_t(h), uint8_t(KIND_NONE));
		channel = std::max(channel, 1);
		auto at = [&](int x, int y) -> uint8_t {
			return((x < 0 || y < 0 || x >= w || y >= h) ? uint8_t(GROUND_VOID) : ground[size_t(y) * size_t(w) + size_t(x)]);
		};
		static int const DIRS[4][2] = { {1, 0}, {0, 1}, {1, 1}, {1, -1} };
		int const longest = channel * 2 + 1;

		for (int y = 0; y < h; y++) {
			for (int x = 0; x < w; x++) {
				uint8_t const g = at(x, y);
				uint8_t & kind = out[size_t(y) * size_t(w) + size_t(x)];
				if (g == GROUND_FALL) {
					kind = KIND_FALL;
					continue;
				}
				if (g != GROUND_WATER) continue;

				int narrow = 1 << 30;
				int wide = 0;
				for (auto const & d : DIRS) {
					int run = 1;
					bool banked = true;
					for (int side = -1; side <= 1; side += 2) {
						int step = 1;
						for (;; step++) {
							uint8_t const n = at(x + d[0] * step * side, y + d[1] * step * side);
							if (!Is_Wet(n)) {
								if (!Is_Bank(n)) banked = false;
								break;
							}
							if (run + step > longest) {
								banked = false;
								break;
							}
						}
						run += step - 1;
					}
					if (banked) narrow = std::min(narrow, run);
					wide = std::max(wide, run);
				}
				if (narrow <= channel && wide > channel * 2) {
					kind = KIND_RIVER;
					continue;
				}
				bool shore = false;
				for (int dy = -1; dy <= 1 && !shore; dy++) {
					for (int dx = -1; dx <= 1; dx++) {
						if ((dx != 0 || dy != 0) && Is_Bank(at(x + dx, y + dy))) {
							shore = true;
							break;
						}
					}
				}
				kind = (shore || narrow <= channel) ? KIND_SHORE : KIND_SEA;
			}
		}
	}

	/// What a terrain object is to the ear.
	enum Plant : uint8_t {
		PLANT_NONE,				// A rock, a street lamp, a plant that sickens: silent.
		PLANT_TREE,
		PLANT_LOW,				// A fern or a shrub nothing has to walk round.
		PLANT_FLORA				// Tiberium flora.
	};

	/// <summary>
	/// What a terrain type is heard as. Named flora is flora everywhere. Where the ground has a cover of plants
	/// (covered), one that Tiberium has changed (stage 2) is flora too, one that it changes is no grove any more, and
	/// one that leaves the whole cell free (is_open) is low.
	/// </summary>
	inline Plant Plant_Of(bool is_named, bool is_tree, bool covered, int stage, bool is_open)
	{
		if (is_named || (covered && stage >= 2)) return(PLANT_FLORA);
		if (!is_tree || (covered && stage > 0)) return(PLANT_NONE);
		return(covered && is_open ? PLANT_LOW : PLANT_TREE);
	}

	/// What one cell gives the environment, as the player is shown it.
	struct CellFacts {
		uint8_t Water = KIND_NONE;	// From Classify_Water.
		float WaterShare = 1.0f;	// How much of a cell of that water it holds.
		bool Hidden = false;		// Under the shroud: gives nothing at all.
		uint8_t Tiberium = 0;		// 0 none, 1 green, 2 blue.
		float Ripe = 0.0f;			// How far the Tiberium has grown, 0..1.
		bool Vein = false;
		bool VeinHole = false;
		bool Flora = false;
		bool Mold = false;
		bool Swamp = false;
		bool Cave = false;
		bool Tree = false;
		bool LowPlant = false;
		bool Ice = false;
		bool Sand = false;
		bool Urban = false;
		bool Shrine = false;
	};

	struct Amount {
		float Weight = 0.0f;
		float Ripe = 0.0f;			// Sum of Ripe * weight (Tiberium only).
		float SX = 0.0f;			// Sums of cell position * weight, for the weighted middle.
		float SY = 0.0f;
	};

	/// A square of cells on the coarse grid, with how much of each kind it holds.
	struct Block {
		std::array<Amount, KIND_COUNT> K;
		uint32_t Stamp = 0;			// Update it was last counted on; 0 = never.
	};

	/// Weights: a veinhole, cave mouth, blossom tree or forest tree is a localized landmark source.
	float const VEINHOLE_WEIGHT = 6.0f;
	float const FLORA_WEIGHT = 3.0f;
	float const TREE_WEIGHT = 3.0f;
	float const LOW_PLANT_WEIGHT = TREE_WEIGHT * 0.25f;	// A bank of ferns is not a forest of birds.
	float const CAVE_WEIGHT = 8.0f;
	float const URBAN_WEIGHT = 1.5f;
	float const SHRINE_WEIGHT = 4.0f;

	/// Shares of a cell of water: a creek is a quarter of a river, its fall a quarter of a river's; the block of a
	/// mountain with a fall is eight cells square, and all of it together is one.
	float const CREEK_SHARE = 0.25f;
	float const MOUNTAIN_FALL_SHARE = 0.125f;

	inline void Clear(Block & block)
	{
		for (Amount & a : block.K) a = Amount();
	}

	inline void Add(Block & block, int kind, int x, int y, float weight, float ripe = 0.0f)
	{
		Amount & a = block.K[kind];
		a.Weight += weight;
		a.Ripe += ripe * weight;
		a.SX += ((float)x + 0.5f) * weight;
		a.SY += ((float)y + 0.5f) * weight;
	}

	/// Counts one cell into its block. A hidden cell counts for nothing.
	inline void Add_Cell(Block & block, int x, int y, CellFacts const & c)
	{
		if (c.Hidden) return;
		if (c.Water < KIND_COUNT) Add(block, c.Water, x, y, c.WaterShare);
		if (c.Tiberium != 0) Add(block, c.Tiberium == 2 ? KIND_TIB_BLUE : KIND_TIB_GREEN, x, y, 1.0f, std::clamp(c.Ripe, 0.0f, 1.0f));
		if (c.VeinHole) {
			Add(block, KIND_VEINHOLE, x, y, VEINHOLE_WEIGHT);
		} else if (c.Vein) {
			Add(block, KIND_VEIN, x, y, 1.0f);
		}
		if (c.Flora) Add(block, KIND_FLORA, x, y, FLORA_WEIGHT);
		if (c.Mold) Add(block, KIND_MOLD, x, y, 1.0f);
		if (c.Swamp) Add(block, KIND_SWAMP, x, y, 1.0f);
		if (c.Cave) Add(block, KIND_CAVE, x, y, CAVE_WEIGHT);
		if (c.Tree) Add(block, KIND_TREES, x, y, TREE_WEIGHT);
		if (c.LowPlant) Add(block, KIND_TREES, x, y, LOW_PLANT_WEIGHT);
		if (c.Ice) Add(block, KIND_ICE, x, y, 1.0f);
		if (c.Sand) Add(block, KIND_SAND, x, y, 1.0f);
		if (c.Urban) Add(block, KIND_URBAN, x, y, URBAN_WEIGHT);
		if (c.Shrine) Add(block, KIND_SHRINE, x, y, SHRINE_WEIGHT);
	}

	/// How strongly zoomed-in terrain detail layers are heard: 0 at <= 1.1x zoom, rising smoothly to 1 at >= 2.0x.
	inline float Zoom_Detail_Gain(float camera_zoom)
	{
		float const t = std::clamp((camera_zoom - 1.10f) / 0.90f, 0.0f, 1.0f);
		return(t * t * (3.0f - 2.0f * t));
	}

	/// A block within reach of the listener, and how well it is heard there (0..1).
	struct Spot {
		int Block;
		float Near;
	};

	/// A merged group of neighbouring blocks of one kind: where it is heard from and how much it holds.
	struct Source {
		int Kind = KIND_NONE;
		float X = 0.0f;				// Weighted middle, in cells.
		float Y = 0.0f;
		float Weight = 0.0f;
		float Ripe = 0.0f;			// Mean ripeness, 0..1.
		float Level = 0.0f;			// From the amount alone, 0..1.
		float Score = 0.0f;			// Level as heard from the listener.
	};

	/// How loud an amount sounds: half of full at half, never more than full.
	inline float Amount_Level(float weight, float half)
	{
		return(weight <= 0.0f ? 0.0f : weight / (weight + std::max(half, 0.01f)));
	}

	/// <summary>
	/// Merges the reachable blocks holding a kind into sources: the most audible block seeds a
	/// source and takes every unclaimed block of that kind within merge blocks of it (on either
	/// axis), and so on. Appends the sources to out. bw is the grid width in blocks.
	/// </summary>
	inline void Gather(std::vector<Block> const & blocks, int bw, std::vector<Spot> const & spots, int kind, int merge, float half, std::vector<Source> & out)
	{
		struct Item { int Index; int BX; int BY; float Weight; float Near; bool Taken; };
		std::vector<Item> items;
		for (Spot const & s : spots) {
			float const weight = blocks[s.Block].K[kind].Weight;
			if (weight <= 0.0f || s.Near <= 0.0f) continue;
			items.push_back(Item{s.Block, s.Block % bw, s.Block / bw, weight, s.Near, false});
		}
		std::sort(items.begin(), items.end(), [](Item const & a, Item const & b) {
			float const ka = a.Weight * a.Near;
			float const kb = b.Weight * b.Near;
			return(ka != kb ? ka > kb : a.Index < b.Index);
		});
		for (size_t i = 0; i < items.size(); i++) {
			if (items[i].Taken) continue;
			Source src;
			src.Kind = kind;
			float sx = 0.0f, sy = 0.0f, ripe = 0.0f, heard = 0.0f;
			for (size_t j = i; j < items.size(); j++) {
				Item & it = items[j];
				if (it.Taken || std::abs(it.BX - items[i].BX) > merge || std::abs(it.BY - items[i].BY) > merge) continue;
				it.Taken = true;
				Amount const & a = blocks[it.Index].K[kind];
				src.Weight += a.Weight;
				sx += a.SX;
				sy += a.SY;
				ripe += a.Ripe;
				heard += it.Near * a.Weight;
			}
			src.X = sx / src.Weight;
			src.Y = sy / src.Weight;
			src.Ripe = ripe / src.Weight;
			src.Level = Amount_Level(src.Weight, half);
			src.Score = src.Level * heard / src.Weight;
			out.push_back(src);
		}
	}

	/// One environment voice: what it plays, where it is heard from now and how loud.
	struct Voice {
		int Kind = KIND_NONE;		// KIND_NONE: free.
		float X = 0.0f;
		float Y = 0.0f;
		float ToX = 0.0f;
		float ToY = 0.0f;
		float Level = 0.0f;			// Current level, 0..1, moving toward Target.
		float Target = 0.0f;
		float Ripe = 0.0f;
		float Weight = 0.0f;		// Amount of the source it follows.
		float Layer = 0.0f;			// Level of an extra layer the caller adds on top (surf, flies).
	};

	struct Tuning {
		float Enter = 0.06f;		// Score a new source needs to be given a voice.
		float Exit = 0.03f;			// Score below which a held source lets its voice go.
		float Hold = 1.3f;			// A source a voice is already following counts this much more.
		float FadeSeconds = 1.0f;	// Time to fade fully in or out.
		float GlideSeconds = 1.0f;	// Time to move most of the way to a new place.
	};

	inline void Approach(float & value, float target, float step)
	{
		value = (value < target) ? std::min(value + step, target) : std::max(value - step, target);
	}

	/// <summary>
	/// Brings one family's voices up to date over dt seconds. The sources (any kinds of the
	/// family) compete for cap voices by score. A source near which a voice of its kind already
	/// plays is held by that voice and scores higher, so two sources of similar standing do not
	/// swap. A chosen source with no voice takes over a voice of its kind that has lost its own
	/// (the voice glides there and its loop carries on), or else a free voice, which starts at
	/// the source. A voice with no source fades out and is freed when silent. Levels move at
	/// most 1/FadeSeconds per second, so nothing pops.
	/// </summary>
	inline void Update_Family(std::vector<Voice> & voices, std::vector<Source> sources, int cap, Tuning const & t, float dt)
	{
		std::vector<int> claim(sources.size(), -1);
		for (size_t v = 0; v < voices.size(); v++) {
			Voice const & voice = voices[v];
			if (voice.Kind == KIND_NONE || voice.Target <= 0.0f) continue;
			int best = -1;
			float best_d = 0.0f;
			for (size_t s = 0; s < sources.size(); s++) {
				if (sources[s].Kind != voice.Kind || claim[s] >= 0) continue;
				float const dx = sources[s].X - voice.ToX;
				float const dy = sources[s].Y - voice.ToY;
				float const d = dx * dx + dy * dy;
				if (best < 0 || d < best_d) {
					best = (int)s;
					best_d = d;
				}
			}
			if (best >= 0) {
				claim[best] = (int)v;
				sources[best].Score *= t.Hold;
			}
		}

		std::vector<int> order(sources.size());
		for (size_t i = 0; i < order.size(); i++) order[i] = (int)i;
		std::sort(order.begin(), order.end(), [&sources](int a, int b) {
			return(sources[a].Score != sources[b].Score ? sources[a].Score > sources[b].Score : a < b);
		});

		std::vector<bool> fed(voices.size(), false);
		auto feed = [&](int v, Source const & s, bool jump) {
			Voice & voice = voices[v];
			voice.Kind = s.Kind;
			voice.ToX = s.X;
			voice.ToY = s.Y;
			if (jump) {
				voice.X = s.X;
				voice.Y = s.Y;
			}
			voice.Target = s.Level;
			voice.Ripe = s.Ripe;
			voice.Weight = s.Weight;
			fed[v] = true;
		};

		std::vector<int> chosen;
		for (int s : order) {
			if ((int)chosen.size() >= cap) break;
			float const need = (claim[s] >= 0) ? t.Exit : t.Enter;
			if (sources[s].Score < need) continue;
			chosen.push_back(s);
		}
		for (int s : chosen) {
			if (claim[s] >= 0) feed(claim[s], sources[s], false);
		}
		for (int s : chosen) {
			if (claim[s] >= 0) continue;
			int pick = -1;
			for (size_t v = 0; v < voices.size() && pick < 0; v++) {
				if (!fed[v] && voices[v].Kind == sources[s].Kind && voices[v].Level > 0.0f) pick = (int)v;
			}
			if (pick >= 0) {
				feed(pick, sources[s], false);
				continue;
			}
			for (size_t v = 0; v < voices.size() && pick < 0; v++) {
				if (!fed[v] && voices[v].Kind == KIND_NONE) pick = (int)v;
			}
			if (pick >= 0) {
				voices[pick].Level = 0.0f;
				voices[pick].Layer = 0.0f;
				feed(pick, sources[s], true);
			}
		}

		float const step = dt / std::max(t.FadeSeconds, 0.01f);
		float const glide = std::min(1.0f, dt * 2.3f / std::max(t.GlideSeconds, 0.01f));
		for (size_t v = 0; v < voices.size(); v++) {
			Voice & voice = voices[v];
			if (voice.Kind == KIND_NONE) continue;
			if (!fed[v]) voice.Target = 0.0f;
			Approach(voice.Level, voice.Target, step);
			voice.X += (voice.ToX - voice.X) * glide;
			voice.Y += (voice.ToY - voice.Y) * glide;
			if (voice.Level <= 0.0f && voice.Target <= 0.0f) voice = Voice();
		}
	}
}
