/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The environment sound model on a small synthetic map: open sea, a coast, a channel, a pond,
// a waterfall and ice; a Tiberium field that grows; shroud hiding a block; and voices that hold
// their source, glide to a new one without restarting, and fade rather than pop.

#include "envsound.h"

#include <cmath>
#include <cstdio>

using namespace EnvSound;


namespace {

int Failures = 0;

constexpr int W = 40;
constexpr int H = 24;
constexpr int B = 8;
constexpr int BW = W / B;
constexpr int BH = H / B;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


// x 0-13 open sea; land beyond, cut by a channel (rows 10-12) that ends in a waterfall at
// x 36, a 3 x 3 pond at x 33-35, y 2-4, and a patch of ice.
std::vector<uint8_t> Test_Ground(void)
{
	std::vector<uint8_t> g(size_t(W) * H, GROUND_LAND);
	for (int y = 0; y < H; y++) {
		for (int x = 0; x < W; x++) {
			uint8_t & c = g[size_t(y) * W + x];
			if (x < 14) c = GROUND_WATER;
			if (y >= 10 && y <= 12 && x >= 14 && x < 36) c = GROUND_WATER;
			if (y == 11 && x == 36) c = GROUND_FALL;
			if (x >= 33 && x <= 35 && y >= 2 && y <= 4) c = GROUND_WATER;
			if (x >= 26 && x <= 28 && y >= 18 && y <= 20) c = GROUND_ICE;
		}
	}
	return(g);
}


struct World {
	std::vector<uint8_t> Kinds;
	bool HidePond = false;
	int Tiberium = 0;				// Cells of green Tiberium in block (2, 2).
	float Ripe = 0.0f;
};


std::vector<Block> Count(World const & w)
{
	std::vector<Block> blocks(size_t(BW) * BH);
	for (int y = 0; y < H; y++) {
		for (int x = 0; x < W; x++) {
			CellFacts f;
			f.Water = w.Kinds[size_t(y) * W + x];
			f.Hidden = w.HidePond && x >= 32 && y < 8;
			int const tx = x - 16, ty = y - 16;
			if (tx >= 0 && tx < 8 && ty >= 0 && ty < 8 && ty * 8 + tx < w.Tiberium) {
				f.Tiberium = 1;
				f.Ripe = w.Ripe;
			}
			Add_Cell(blocks[size_t(y / B) * BW + (x / B)], x, y, f);
		}
	}
	return(blocks);
}


std::vector<Spot> All_Spots(void)
{
	std::vector<Spot> spots;
	for (int i = 0; i < BW * BH; i++) spots.push_back(Spot{i, 1.0f});
	return(spots);
}


Source const * Find(std::vector<Source> const & sources, int kind, float x, float y, float within)
{
	for (Source const & s : sources) {
		if (s.Kind == kind && std::fabs(s.X - x) <= within && std::fabs(s.Y - y) <= within) return(&s);
	}
	return(nullptr);
}


Source Made(int kind, float x, float y, float level, float score)
{
	Source s;
	s.Kind = kind;
	s.X = x;
	s.Y = y;
	s.Weight = 10.0f;
	s.Level = level;
	s.Score = score;
	return(s);
}

}


int main()
{
	World w;
	Classify_Water(Test_Ground(), W, H, 6, w.Kinds);
	auto kind_at = [&w](int x, int y) { return(w.Kinds[size_t(y) * W + x]); };

	Check(kind_at(5, 5) == KIND_SEA, "open water away from land is the sea bed");
	Check(kind_at(13, 3) == KIND_SHORE, "water beside the coast is shore");
	Check(kind_at(20, 11) == KIND_RIVER, "a channel three cells wide and long is a river");
	Check(kind_at(14, 10) == KIND_RIVER, "the channel's mouth is still river");
	Check(kind_at(34, 3) == KIND_SHORE, "a small pond is shore, not a river");
	Check(kind_at(36, 11) == KIND_FALL, "a waterfall tile is a fall");
	Check(kind_at(27, 19) == KIND_NONE, "ice is silent");
	Check(kind_at(20, 5) == KIND_NONE, "land is silent");

	std::vector<Spot> const spots = All_Spots();
	std::vector<Block> blocks = Count(w);
	std::vector<Source> water;
	for (int k : {KIND_SHORE, KIND_RIVER, KIND_SEA}) Gather(blocks, BW, spots, k, 0, 40.0f, water);
	Check(Find(water, KIND_SEA, 6.0f, 12.0f, 6.0f) != nullptr, "the sea gives a sea source over the open water");
	Check(Find(water, KIND_RIVER, 24.0f, 11.5f, 8.0f) != nullptr, "the channel gives a river source along it");
	Source const * pond = Find(water, KIND_SHORE, 34.5f, 3.5f, 1.0f);
	Check(pond != nullptr && std::fabs(pond->Weight - 9.0f) < 0.01f, "the pond is a shore source of nine cells at its middle");

	w.HidePond = true;
	blocks = Count(w);
	water.clear();
	for (int k : {KIND_SHORE, KIND_RIVER, KIND_SEA}) Gather(blocks, BW, spots, k, 0, 40.0f, water);
	Check(Find(water, KIND_SHORE, 34.5f, 3.5f, 3.0f) == nullptr, "a pond under the shroud makes no sound");
	Check(blocks[4].K[KIND_SHORE].Weight == 0.0f, "the shrouded block counts nothing");
	w.HidePond = false;

	// A field that grows: more cells and riper cells give a louder, fuller source.
	w.Tiberium = 4;
	w.Ripe = 0.1f;
	blocks = Count(w);
	std::vector<Source> small;
	Gather(blocks, BW, spots, KIND_TIB_GREEN, 1, 24.0f, small);
	w.Tiberium = 40;
	w.Ripe = 0.9f;
	blocks = Count(w);
	std::vector<Source> grown;
	Gather(blocks, BW, spots, KIND_TIB_GREEN, 1, 24.0f, grown);
	Check(small.size() == 1 && grown.size() == 1, "one Tiberium source before and after growth");
	if (small.size() == 1 && grown.size() == 1) {
		Check(grown[0].Level > small[0].Level * 3.0f, "the grown field is much louder");
		Check(grown[0].Level < 1.0f, "but never past full");
		Check(std::fabs(grown[0].Ripe - 0.9f) < 0.001f && small[0].Ripe < 0.2f, "and fuller (its ripeness follows the cells)");
	}

	// Further blocks are heard less: the same amount at half the closeness scores half.
	{
		std::vector<Spot> far = spots;
		for (Spot & s : far) s.Near = 0.5f;
		std::vector<Source> heard;
		Gather(blocks, BW, far, KIND_TIB_GREEN, 1, 24.0f, heard);
		Check(heard.size() == 1 && std::fabs(heard[0].Score - grown[0].Score * 0.5f) < 1e-4f, "distance lowers the score, not the level");
	}

	// Voices: fading in, holding, gliding to a new source without a restart, fading out.
	Tuning t;
	std::vector<Voice> voices(2);
	Source const a = Made(KIND_TIB_GREEN, 10.0f, 10.0f, 0.5f, 0.5f);
	Update_Family(voices, {a}, 1, t, 0.1f);
	Check(voices[0].Kind == KIND_TIB_GREEN && std::fabs(voices[0].Level - 0.1f) < 1e-4f, "a new voice starts quiet and fades in");
	for (int i = 0; i < 9; i++) Update_Family(voices, {a}, 1, t, 0.1f);
	Check(std::fabs(voices[0].Level - 0.5f) < 1e-4f, "it reaches its level within a second");

	Source b = Made(KIND_TIB_GREEN, 40.0f, 10.0f, 0.55f, 0.55f);
	Update_Family(voices, {a, b}, 1, t, 0.1f);
	Check(voices[0].ToX == 10.0f && voices[1].Kind == KIND_NONE, "a held source beats a slightly stronger one");

	b.Level = 0.9f;
	b.Score = 0.9f;
	Update_Family(voices, {a, b}, 1, t, 0.1f);
	Check(voices[0].Kind == KIND_TIB_GREEN && voices[0].ToX == 40.0f && voices[1].Kind == KIND_NONE,
		"a much stronger source takes over the same voice (its loop is not restarted)");
	Check(voices[0].X > 10.0f && voices[0].X < 40.0f && voices[0].Level > 0.45f, "the voice glides there at its level");
	for (int i = 0; i < 20; i++) Update_Family(voices, {a, b}, 1, t, 0.1f);
	Check(std::fabs(voices[0].X - 40.0f) < 0.5f && std::fabs(voices[0].Level - 0.9f) < 1e-4f, "and arrives");

	Source weak = b;
	weak.Score = t.Enter * 0.8f;
	Update_Family(voices, {weak}, 1, t, 0.1f);
	Check(voices[0].Kind == KIND_TIB_GREEN && voices[0].Target > 0.0f, "a held source fading below the start score keeps its voice");
	weak.Score = t.Exit * 0.5f;
	Update_Family(voices, {weak}, 1, t, 0.1f);
	Check(voices[0].Target == 0.0f && voices[0].Level > 0.7f, "below the exit score it fades, without a jump");
	for (int i = 0; i < 12; i++) Update_Family(voices, {}, 1, t, 0.1f);
	Check(voices[0].Kind == KIND_NONE, "and is freed once silent");

	// A family cap: two kinds compete, the strongest within the cap play.
	std::vector<Voice> water_voices(4);
	Update_Family(water_voices, {Made(KIND_SHORE, 1, 1, 0.4f, 0.4f), Made(KIND_RIVER, 9, 9, 0.6f, 0.6f), Made(KIND_SEA, 5, 5, 0.2f, 0.2f)}, 2, t, 0.1f);
	int playing = 0, sea = 0;
	for (Voice const & v : water_voices) {
		if (v.Kind != KIND_NONE) playing++;
		if (v.Kind == KIND_SEA) sea++;
	}
	Check(playing == 2 && sea == 0, "the cap keeps the two strongest water sources");

	// Family mapping for water caves, swamp, and the new biome family.
	Check(Family_Of(KIND_CAVE) == FAMILY_WATER, "water caves belong to the water family");
	Check(Family_Of(KIND_SWAMP) == FAMILY_CONTAMINATED, "swamp belongs to the contaminated family");
	Check(Family_Of(KIND_TREES) == FAMILY_BIOME && Family_Of(KIND_ICE) == FAMILY_BIOME && Family_Of(KIND_SAND) == FAMILY_BIOME,
		"trees, ice and sand belong to the biome family");

	// New cell facts: weights, accumulation, and shroud suppression.
	{
		Block b;
		CellFacts visible;
		visible.Swamp = true;
		visible.Cave = true;
		visible.Tree = true;
		visible.Ice = true;
		visible.Sand = true;
		Add_Cell(b, 3, 4, visible);
		Check(std::fabs(b.K[KIND_SWAMP].Weight - 1.0f) < 1e-4f, "swamp cell adds unit weight");
		Check(std::fabs(b.K[KIND_CAVE].Weight - CAVE_WEIGHT) < 1e-4f, "water cave cell adds CAVE_WEIGHT");
		Check(std::fabs(b.K[KIND_TREES].Weight - TREE_WEIGHT) < 1e-4f, "tree cell adds TREE_WEIGHT");
		Check(std::fabs(b.K[KIND_ICE].Weight - 1.0f) < 1e-4f, "ice cell adds unit weight");
		Check(std::fabs(b.K[KIND_SAND].Weight - 1.0f) < 1e-4f, "sand cell adds unit weight");

		Block shrouded;
		CellFacts hidden = visible;
		hidden.Hidden = true;
		Add_Cell(shrouded, 3, 4, hidden);
		Check(shrouded.K[KIND_SWAMP].Weight == 0.0f && shrouded.K[KIND_CAVE].Weight == 0.0f
			&& shrouded.K[KIND_TREES].Weight == 0.0f && shrouded.K[KIND_ICE].Weight == 0.0f
			&& shrouded.K[KIND_SAND].Weight == 0.0f,
			"shrouded cells count nothing for swamp, cave or biome terrain");

		// Gather swamp, cave, trees, ice, and sand sources cleanly.
		std::vector<Block> grid(size_t(BW) * BH);
		grid[0] = b;
		std::vector<Source> extra;
		for (int k : {KIND_SWAMP, KIND_CAVE, KIND_TREES, KIND_ICE, KIND_SAND}) {
			Gather(grid, BW, {Spot{0, 1.0f}}, k, 1, 24.0f, extra);
		}
		Check(Find(extra, KIND_SWAMP, 3.5f, 4.5f, 0.1f) != nullptr
			&& Find(extra, KIND_CAVE, 3.5f, 4.5f, 0.1f) != nullptr
			&& Find(extra, KIND_TREES, 3.5f, 4.5f, 0.1f) != nullptr
			&& Find(extra, KIND_ICE, 3.5f, 4.5f, 0.1f) != nullptr
			&& Find(extra, KIND_SAND, 3.5f, 4.5f, 0.1f) != nullptr,
			"gather produces swamp, cave, tree, ice and sand sources");
	}

	// Where the ground has a cover of plants, a changed one is flora, a sickening one silent, a fern a quarter of a tree.
	Check(Plant_Of(true, true, false, 0, false) == PLANT_FLORA && Plant_Of(true, false, true, 0, true) == PLANT_FLORA, "named flora is flora in every theater");
	Check(Plant_Of(false, true, false, 0, true) == PLANT_TREE && Plant_Of(false, true, false, 2, true) == PLANT_TREE,
		"without a cover of plants everything that burns is a tree, as before");
	Check(Plant_Of(false, true, true, 0, false) == PLANT_TREE && Plant_Of(false, true, true, 0, true) == PLANT_LOW, "with one, a plant that leaves its cell free is low");
	Check(Plant_Of(false, true, true, 1, false) == PLANT_NONE && Plant_Of(false, true, true, 2, false) == PLANT_FLORA
		&& Plant_Of(false, false, true, 2, true) == PLANT_FLORA, "one that Tiberium changes is silent, a changed one is flora");
	Check(Plant_Of(false, false, true, 0, true) == PLANT_NONE && Plant_Of(false, false, false, 0, false) == PLANT_NONE, "a rock is silent");

	// One block of a wood at a bog, below a mountain with a waterfall: sixteen ferns weigh as much as four trees, all cells of the
	// mountain's block as much as eight of a river's fall, a creek a quarter of a river.
	{
		Block wood;
		for (int n = 0; n < 64; n++) {
			CellFacts f;
			f.LowPlant = n < 16;
			f.Tree = n >= 60;
			f.Flora = n >= 40 && n < 43;
			f.Swamp = n >= 20 && n < 30;
			if (n >= 48 && n < 56) {
				f.Water = KIND_RIVER;
				f.WaterShare = CREEK_SHARE;
			}
			Add_Cell(wood, n % 8, n / 8, f);
		}
		Check(std::fabs(wood.K[KIND_TREES].Weight - 24.0f) < 1e-4f, "sixteen ferns and four trees weigh eight trees");
		Check(std::fabs(wood.K[KIND_FLORA].Weight - 3.0f * FLORA_WEIGHT) < 1e-4f, "three changed plants weigh three blossom trees");
		Check(std::fabs(wood.K[KIND_SWAMP].Weight - 10.0f) < 1e-4f, "ten cells of bog");
		Check(std::fabs(wood.K[KIND_RIVER].Weight - 2.0f) < 1e-4f, "eight cells of creek weigh two of a river");

		Block mountain;
		for (int n = 0; n < 64; n++) {
			CellFacts f;
			f.Water = KIND_FALL;
			f.WaterShare = MOUNTAIN_FALL_SHARE;
			Add_Cell(mountain, n % 8, n / 8, f);
		}
		Check(std::fabs(mountain.K[KIND_FALL].Weight - 8.0f) < 1e-4f && std::fabs(mountain.K[KIND_FALL].SX / mountain.K[KIND_FALL].Weight - 4.0f) < 1e-4f,
			"a mountain's fall is one fall, heard from the middle of its block");
	}

	// Biome family cap: keeps the two strongest biome sources.
	{
		std::vector<Voice> biome_voices(4);
		Update_Family(biome_voices, {
			Made(KIND_TREES, 2, 2, 0.7f, 0.7f),
			Made(KIND_SAND, 10, 10, 0.5f, 0.5f),
			Made(KIND_ICE, 18, 18, 0.25f, 0.25f)
		}, 2, t, 0.1f);
		int biome_playing = 0, ice_playing = 0;
		for (Voice const & v : biome_voices) {
			if (v.Kind != KIND_NONE) biome_playing++;
			if (v.Kind == KIND_ICE) ice_playing++;
		}
		Check(biome_playing == 2 && ice_playing == 0, "biome cap keeps the two strongest biome sources");
	}

	// Zoom detail gain: 0 at <= 1.10x, smooth inside (1.10, 2.00), 1 at >= 2.00x, monotonic non-decreasing.
	Check(Zoom_Detail_Gain(0.5f) == 0.0f && Zoom_Detail_Gain(1.0f) == 0.0f && Zoom_Detail_Gain(1.10f) == 0.0f,
		"zoom detail gain stays zero up to 1.10x zoom");
	Check(Zoom_Detail_Gain(1.55f) > 0.0f && Zoom_Detail_Gain(1.55f) < 1.0f,
		"zoom detail gain is strictly in (0, 1) at 1.55x zoom");
	Check(Zoom_Detail_Gain(2.0f) == 1.0f && Zoom_Detail_Gain(4.0f) == 1.0f,
		"zoom detail gain reaches full 1.0 by 2.0x zoom");
	{
		bool mono = true;
		float prev = Zoom_Detail_Gain(1.0f);
		for (int i = 1; i <= 60; i++) {
			float const cur = Zoom_Detail_Gain(1.0f + 0.05f * (float)i);
			if (cur < prev - 1e-6f) {
				mono = false;
				break;
			}
			prev = cur;
		}
		Check(mono, "zoom detail gain is monotonic non-decreasing across [1.0, 4.0]");
	}

	// Tokyo urban & shrine biome environment kinds.
	{
		Check(Family_Of(KIND_URBAN) == FAMILY_BIOME && Family_Of(KIND_SHRINE) == FAMILY_BIOME,
			"KIND_URBAN and KIND_SHRINE belong to FAMILY_BIOME");
		std::vector<Block> blocks(size_t(BW) * BH);
		CellFacts uf; uf.Urban = true;
		CellFacts sf; sf.Shrine = true;
		Add_Cell(blocks[size_t(1) * BW + 1], 10, 10, uf);
		Add_Cell(blocks[size_t(1) * BW + 1], 11, 10, uf);
		Add_Cell(blocks[size_t(1) * BW + 3], 26, 10, sf);
		std::vector<Source> src;
		Gather(blocks, BW, All_Spots(), KIND_URBAN, 2, 24.0f, src);
		Gather(blocks, BW, All_Spots(), KIND_SHRINE, 2, 24.0f, src);
		Check(Find(src, KIND_URBAN, 11.0f, 10.5f, 1.0f) != nullptr, "urban block cells gather into KIND_URBAN source");
		Check(Find(src, KIND_SHRINE, 26.5f, 10.5f, 1.0f) != nullptr, "shrine cells gather into KIND_SHRINE source");
	}

	std::printf("%s\n", Failures == 0 ? "envsound: all checks passed" : "envsound: FAILURES");
	return(Failures == 0 ? 0 : 1);
}
