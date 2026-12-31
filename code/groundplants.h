// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
#pragma once

#include "groundvar.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

/*
 * Low plants strewn over the open ground of a theatre as pictures (presentation only; tests/groundplants). [GroundPlants] of its control file
 * names the pictures, each for one stage of what Tiberium makes of them; those at the same place of the three stages' lists are one plant.
 *
 * Where they stand comes from the map alone, so it is the same on every machine and in every frame. Whether the plants of a cell show, and at
 * which stage, follows the game (Set_State). The ground's shader finds them by blocks of half a cell: each has a list of the few plants whose
 * pictures touch it, back to front, so a pixel looks at no others (ground_plants.sh).
 */
namespace GroundPlants
{
	using GroundVar::Hash;
	using GroundVar::Value_Noise;

	// What a plant stands on, as bits. A cell has one of them.
	constexpr unsigned CLEAR = 1;
	constexpr unsigned GREEN = 2;
	constexpr unsigned ROUGH = 4;
	constexpr unsigned SAND = 8;
	constexpr unsigned SWAMP = 16;
	constexpr unsigned DRY = 32;
	constexpr unsigned MOLD = 64;
	constexpr unsigned EARTH = 128;

	constexpr int STAGES = 3;			// Untouched, touched and changed.
	constexpr int CLOSED = STAGES;		// The state of a cell whose plants do not show.

	constexpr int PICTURES = 31;		// As many as the five bits of an entry tell apart, 0 being none.
	constexpr int PER_CELL = 3;
	constexpr int GRID = 8;				// Places for a root along each side of a cell.
	constexpr int SUB = 2;				// Blocks along each side of a cell.
	constexpr int STEP = GRID / SUB;
	constexpr int ENTRIES = 4;			// Pictures that may touch a block.
	constexpr int ROOT_BIAS = 12;		// Added to the places from a block's corner to a root, which may lie before it.
	constexpr int REACH = 3;			// No picture reaches further than so many blocks from its root's.

	struct Look
	{
		static constexpr float CLUSTER = 4.6f;		// The groups follow a noise of waves this long, in cells,
		static constexpr float FINE = 1.7f;			// ragged by a finer one ...
		static constexpr float FINE_SHARE = 0.42f;	// ... of this share.
		static constexpr float FROM = 0.38f;		// Below this value of the noise, on about half of the ground, nothing stands,
		static constexpr float FULL = 0.76f;		// and from this one on as much as the ground lets.
		static constexpr float KINDS = 5.0f;		// Each kind is common here and rare there, by a noise of its own of waves this long.
		static constexpr float RARE = 0.15f;		// The share of its weight it keeps where it is rarest.

		static constexpr float ON_CLEAR = 1.7f;		// Plants of a cell at most, on average.
		static constexpr float ON_SAND = 0.9f;
		static constexpr float ON_EARTH = 0.9f;
		static constexpr float ON_DRY = 1.4f;
		static constexpr float ON_SWAMP = 1.8f;
		static constexpr float ON_ROUGH = 2.6f;
		static constexpr float ON_GREEN = 3.0f;
		static constexpr float ON_MOLD = 3.0f;
		static constexpr float BY_TREES = 1.4f;		// So many times as many near a tree, and there the groups are larger:
		static constexpr float TREE_FROM = 0.35f;	// FROM becomes this.
		static constexpr int TREE_REACH = 2;		// Cells.
		static constexpr float TWO = 0.75f;			// A cell that has any has a second one this often
		static constexpr float THREE = 0.40f;		// and a third one this often,
		static constexpr float GROUP = 19.0f;		// both no further from the first than this, pixels at 1x along the screen's rows.
		static constexpr float APART = 11.0f;		// Two roots are at least this far from each other
		static constexpr float APART_ALIKE = 24.0f;	// and two of the same kind this far.
		static constexpr float SMALLER = 0.30f;		// By how much of its size a plant may be smaller than its picture.

		static constexpr float CHANGED = 1.4f;		// Cells from Tiberium within which plants are changed ...
		static constexpr float TOUCHED = 2.8f;		// ... and touched,
		static constexpr float UNEVEN = 0.4f;		// more or less.

		static constexpr float SHADOW = 0.5f;		// What a full shadow takes off the ground's colour, as under every HD sprite.
		static constexpr float SWAY = 1.6f;			// How much further than the grass of the sheets a gust moves a plant's top ...
		static constexpr float SWAY_HEIGHT = 9.0f;	// ... at this height over the root, pixels at 1x.
		static constexpr float SHINE = 0.7f;		// How much of its light a glowing part keeps at night.
	};


	// A line of the list.
	struct Picture
	{
		std::string Name;
		int Stage = 0;
		unsigned Grounds = 0;
		int Weight = 0;		// How often it is taken, against the others that may stand there.
	};


	constexpr std::string_view Trimmed(std::string_view text)
	{
		while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
		while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.remove_suffix(1);
		return text;
	}


	/// Cuts off the text before the next mark; all of it when there is none.
	constexpr std::string_view Next_Part(std::string_view & text, char mark)
	{
		size_t const at = text.find(mark);
		std::string_view const part = Trimmed(text.substr(0, at));
		text = (at == std::string_view::npos) ? std::string_view() : text.substr(at + 1);
		return part;
	}


	/// The bit of a ground's name, 0 for a name that means none.
	constexpr unsigned Ground_Of_Name(std::string_view name)
	{
		struct Named { std::string_view Name; unsigned Bit; };
		constexpr Named names[] = {
			{ "clear", CLEAR }, { "green", GREEN }, { "rough", ROUGH }, { "sand", SAND },
			{ "swamp", SWAMP }, { "dry", DRY }, { "mold", MOLD }, { "earth", EARTH }
		};
		for (Named const & named : names) {
			if (named.Name.size() != name.size()) {
				continue;
			}
			bool same = true;
			for (size_t i = 0; same && i < name.size(); ++i) {
				char const c = (name[i] >= 'A' && name[i] <= 'Z') ? char(name[i] - 'A' + 'a') : name[i];
				same = (c == named.Name[i]);
			}
			if (same) {
				return named.Bit;
			}
		}
		return 0;
	}


	inline constexpr size_t NAME_MOST = 15;		// Letters of a name, as long as a type's: it becomes a file name.


	/// Reads "NAME,stage,ground:ground:..,weight". False for a line that makes no sense.
	inline bool Parse(std::string_view text, Picture & out)
	{
		out.Name = std::string(Next_Part(text, ','));
		std::string_view const stage = Next_Part(text, ',');
		std::string_view grounds = Next_Part(text, ',');
		std::string_view const weight = Next_Part(text, ',');
		if (out.Name.empty() || out.Name.size() > NAME_MOST || stage.size() != 1 || stage[0] < '0' || stage[0] >= '0' + STAGES || weight.empty()) {
			return false;
		}
		out.Stage = stage[0] - '0';
		out.Grounds = 0;
		while (!grounds.empty()) {
			unsigned const bit = Ground_Of_Name(Next_Part(grounds, ':'));
			if (bit == 0) {
				return false;
			}
			out.Grounds |= bit;
		}
		out.Weight = std::atoi(std::string(weight).c_str());
		return out.Grounds != 0 && out.Weight > 0;
	}


	/// How many plants a cell of open ground has on average, by the noise at it.
	inline float Wanted(unsigned ground, float noise, bool trees)
	{
		float most = 0.0f;
		switch (ground) {
			case CLEAR: most = Look::ON_CLEAR; break;
			case GREEN: most = Look::ON_GREEN; break;
			case ROUGH: most = Look::ON_ROUGH; break;
			case SAND: most = Look::ON_SAND; break;
			case SWAMP: most = Look::ON_SWAMP; break;
			case DRY: most = Look::ON_DRY; break;
			case MOLD: most = Look::ON_MOLD; break;
			case EARTH: most = Look::ON_EARTH; break;
			default: break;
		}
		float const from = trees ? Look::TREE_FROM : Look::FROM;
		float const t = std::clamp((noise - from) / (Look::FULL - from), 0.0f, 1.0f);
		return std::min(most * (trees ? Look::BY_TREES : 1.0f), float(PER_CELL)) * t * t * (3.0f - 2.0f * t);
	}


	/// The stage of a cell's plants so many cells from the nearest Tiberium.
	inline int Stage_At(float cells, uint32_t hash)
	{
		float const d = cells + (float(hash & 0xFFFFu) * (2.0f / 65535.0f) - 1.0f) * Look::UNEVEN;
		return (d < Look::CHANGED) ? 2 : ((d < Look::TOUCHED) ? 1 : 0);
	}


	// What there is to know of a cell before anything is strewn.
	struct Spot
	{
		unsigned Ground = 0;		// 0: nothing stands there.
		int Level = 0;
		bool IsOpen = false;		// The picture of a plant beside it may lie over it.
		bool IsTree = false;
	};


	class Field
	{
	public:
		// Blocks whose lists changed.
		struct Box
		{
			int X = 0;
			int Y = 0;
			int W = 0;
			int H = 0;
		};

		/// Sets the list and forgets every shape and plant.
		void Set_List(std::vector<Picture> const & list)
		{
			*this = Field();
			int count[STAGES] = {};
			for (size_t i = 0; i < std::min(list.size(), size_t(PICTURES)); ++i) {
				Picture const & picture = list[i];
				size_t const place = size_t(count[picture.Stage]++);
				if (Kinds.size() <= place) {
					Kinds.resize(place + 1);
				}
				Kind & kind = Kinds[place];
				kind.Of[size_t(picture.Stage)] = int(i);
				if (kind.Weight == 0) {
					kind.Grounds = picture.Grounds;
					kind.Weight = picture.Weight;
				}
			}
			for (Kind & kind : Kinds) {
				// A plant without a picture of its own for a stage keeps that of the one before it.
				for (int stage = 0; stage < STAGES; ++stage) {
					int const before = (stage > 0) ? kind.Of[size_t(stage - 1)] : *std::max_element(kind.Of.begin(), kind.Of.end());
					kind.Of[size_t(stage)] = (kind.Of[size_t(stage)] >= 0) ? kind.Of[size_t(stage)] : before;
				}
			}
			Touches.resize(std::min(list.size(), size_t(PICTURES)));
		}

		/*
		 * What a picture covers: w x h pixels of 1x, not 0 where it is seen, its root at the corner of the pixel root_x, root_y. A pixel more
		 * on each side is counted in, for the wind and the filter.
		 */
		void Set_Shape(int picture, uint8_t const * solid, int w, int h, int root_x, int root_y)
		{
			std::array<uint64_t, STEP * STEP> & touch = Touches[size_t(picture)];
			touch.fill(0);
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < w; ++x) {
					if (solid[size_t(y) * size_t(w) + size_t(x)] == 0) {
						continue;
					}
					for (int side = 0; side < 4; ++side) {
						float const px = float(x - root_x) + ((side & 1) ? 2.0f : -1.0f);
						float const py = float(y - root_y) + ((side & 2) ? 1.5f : -0.5f);
						float const u = (py * (1.0f / 12.0f) + px * (1.0f / 24.0f)) * (0.5f * SUB);
						float const v = (py * (1.0f / 12.0f) - px * (1.0f / 24.0f)) * (0.5f * SUB);
						for (int sub = 0; sub < STEP * STEP; ++sub) {
							int const ox = int(std::floor(float(sub % STEP) * (1.0f / STEP) + u));
							int const oy = int(std::floor(float(sub / STEP) * (1.0f / STEP) + v));
							if (std::abs(ox) <= REACH && std::abs(oy) <= REACH) {
								touch[size_t(sub)] |= Bit(ox, oy);
							}
						}
					}
				}
			}
		}

		bool Is_Empty(void) const { return Kinds.empty(); }
		int Dimension(void) const { return Size; }

		/// Strews size x size cells. No plant shows until its cell has a state.
		template <class SPOT_OF>
		void Strew(int size, uint32_t seed, SPOT_OF && spot_of)
		{
			Size = size;
			size_t const cells = size_t(size) * size_t(size);
			Plants.assign(cells * PER_CELL, Plant());
			State.assign(cells, uint8_t(CLOSED));
			Lists.assign(cells * SUB * SUB * ENTRIES, uint16_t(0));
			Due.clear();
			IsAllDue = true;
			Standing = 0;

			std::vector<Spot> spots(cells);
			std::vector<uint8_t> trees(cells, uint8_t(0));
			for (int y = 0; y < size; ++y) {
				for (int x = 0; x < size; ++x) {
					spots[At(x, y)] = spot_of(x, y);
				}
			}
			int const reach = Look::TREE_REACH;
			for (int y = 0; y < size; ++y) {
				for (int x = 0; x < size; ++x) {
					if (!spots[At(x, y)].IsTree) {
						continue;
					}
					for (int ny = std::max(y - reach, 0); ny <= std::min(y + reach, size - 1); ++ny) {
						std::fill_n(trees.begin() + std::ptrdiff_t(At(std::max(x - reach, 0), ny)), std::min(x + reach, size - 1) - std::max(x - reach, 0) + 1, uint8_t(1));
					}
				}
			}

			std::vector<uint8_t> load(cells * SUB * SUB, uint8_t(0));
			for (int y = 0; y < size; ++y) {
				for (int x = 0; x < size; ++x) {
					Spot const & spot = spots[At(x, y)];
					if (spot.Ground == 0) {
						continue;
					}
					// Turned against the map's rows, which the edges of the groups would follow else.
					float const u = float(x) * 0.86f + float(y) * 0.51f;
					float const v = float(y) * 0.86f - float(x) * 0.51f;
					float const noise = (1.0f - Look::FINE_SHARE) * Value_Noise(u / Look::CLUSTER, v / Look::CLUSTER, seed + 11u)
						+ Look::FINE_SHARE * Value_Noise(float(x) / Look::FINE, float(y) / Look::FINE, seed + 23u);
					uint32_t const hash = Hash(uint32_t(x), uint32_t(y), seed);
					// They stand in twos and threes rather than evenly, so a cell has several or none.
					float const more = float(hash >> 10 & 1023u) * (1.0f / 1024.0f);
					bool const any = float(hash & 1023u) * (1.0f / 1024.0f) < Wanted(spot.Ground, noise, trees[At(x, y)] != 0) / (1.0f + Look::TWO + Look::THREE);
					int const count = any ? 1 + int(more < Look::TWO) + int(more < Look::THREE) : 0;
					std::array<float, PICTURES> weight = {};
					for (size_t k = 0; count > 0 && k < Kinds.size(); ++k) {
						if ((Kinds[k].Grounds & spot.Ground) != 0) {
							float const common = std::clamp((Value_Noise(u / Look::KINDS, v / Look::KINDS, seed + 101u + uint32_t(k)) - 0.3f) * 2.5f, 0.0f, 1.0f);
							weight[k] = float(Kinds[k].Weight) * (Look::RARE + (1.0f - Look::RARE) * 2.0f * common);
						}
					}
					int stood = 0;
					for (int attempt = 0; attempt < 8 * count && stood < count; ++attempt) {
						uint32_t const roll = Hash(hash, uint32_t(attempt), seed);
						Plant plant;
						plant.X = uint8_t(roll & (GRID - 1));
						plant.Y = uint8_t((roll >> 3) & (GRID - 1));
						Plant const & first = Plants[At(x, y) * PER_CELL];
						if (stood > 0 && Apart(int(plant.X) - int(first.X), int(plant.Y) - int(first.Y)) > Look::GROUP * Look::GROUP) {
							continue;
						}
						if (!Pick(x, y, weight, float(roll >> 8 & 0xFFFFu) * (1.0f / 65536.0f), plant) || !Take(spots, load, x, y, plant, spot.Level)) {
							continue;
						}
						Plants[At(x, y) * PER_CELL + size_t(stood++)] = plant;
						++Standing;
					}
				}
			}
		}

		/// How many plants stand on the map, shown or not.
		int Count(void) const { return Standing; }
		bool Has_Plants(int x, int y) const { return Plants[At(x, y) * PER_CELL].Kind != NONE; }
		int State_Of(int x, int y) const { return State[At(x, y)]; }

		/// The stage at which a cell's plants show from now on, or CLOSED.
		void Set_State(int x, int y, int state)
		{
			uint8_t & now = State[At(x, y)];
			if (now != state) {
				now = uint8_t(state);
				if (!IsAllDue && Has_Plants(x, y)) {
					Due.push_back(At(x, y));
				}
			}
		}

		/// Brings the lists round at most `most` changed cells up to date and says which they are.
		std::vector<Box> const & Update(size_t most)
		{
			Changed.clear();
			if (IsAllDue) {
				IsAllDue = false;
				Due.clear();
				Fill({ 0, 0, Size * SUB, Size * SUB });
			}
			for (size_t i = 0; i < most && !Due.empty(); ++i) {
				int const x = int(Due.back() % size_t(Size));
				int const y = int(Due.back() / size_t(Size));
				Due.pop_back();
				int const x0 = std::max(x * SUB - REACH, 0);
				int const y0 = std::max(y * SUB - REACH, 0);
				Fill({ x0, y0, std::min(x * SUB + SUB + REACH, Size * SUB) - x0, std::min(y * SUB + SUB + REACH, Size * SUB) - y0 });
			}
			return Changed;
		}

		/// The list of a block, ENTRIES of them: Entry_Of a plant's picture and root, 0 for none.
		uint16_t const * List(int bx, int by) const { return &Lists[(size_t(by) * size_t(Size * SUB) + size_t(bx)) * ENTRIES]; }

		/// x and y: the places from the block's corner to the root.
		static uint16_t Entry_Of(int picture, int x, int y)
		{
			return uint16_t(uint32_t(picture + 1) << 10 | uint32_t(y + ROOT_BIAS) << 5 | uint32_t(x + ROOT_BIAS));
		}

		// For the test: what stands on a cell, and whether a picture reaches a block.
		struct Plant
		{
			uint8_t Kind = 0xFF;
			uint8_t X = 0;		// The root's place in the cell.
			uint8_t Y = 0;
		};
		static constexpr uint8_t NONE = 0xFF;

		Plant const & Plant_At(int x, int y, int i) const { return Plants[At(x, y) * PER_CELL + size_t(i)]; }
		int Picture_Of(int kind, int stage) const { return Kinds[size_t(kind)].Of[size_t(stage)]; }
		unsigned Grounds_Of(int kind) const { return Kinds[size_t(kind)].Grounds; }

		bool Touches_Block(int picture, int root_x, int root_y, int bx, int by) const
		{
			int const ox = bx - root_x / STEP;
			int const oy = by - root_y / STEP;
			return std::abs(ox) <= REACH && std::abs(oy) <= REACH && (Touch_Of(picture, root_x, root_y) & Bit(ox, oy)) != 0;
		}

	private:
		struct Kind
		{
			std::array<int, STAGES> Of = { -1, -1, -1 };	// Its picture for each stage.
			unsigned Grounds = 0;
			int Weight = 0;
		};

		size_t At(int x, int y) const { return size_t(y) * size_t(Size) + size_t(x); }
		static constexpr uint64_t Bit(int ox, int oy) { return uint64_t(1) << ((oy + REACH) * (2 * REACH + 1) + ox + REACH); }
		uint64_t Touch_Of(int picture, int root_x, int root_y) const
		{
			return (picture >= 0) ? Touches[size_t(picture)][size_t(root_y % STEP * STEP + root_x % STEP)] : 0;
		}

		/// The square of the way between two places of the grid: along the screen's rows and twice down them, pixels at 1x.
		static float Apart(int dx, int dy)
		{
			return float(dx * dx + dy * dy) * (2.0f * (24.0f / GRID) * (24.0f / GRID));
		}

		/// Calls fn(kind, Apart) for what stands already on a cell and the ones beside it.
		template <class FN>
		void Around(int x, int y, Plant const & plant, FN && fn) const
		{
			for (int ny = std::max(y - 1, 0); ny <= std::min(y + 1, Size - 1); ++ny) {
				for (int nx = std::max(x - 1, 0); nx <= std::min(x + 1, Size - 1); ++nx) {
					for (int i = 0; i < PER_CELL; ++i) {
						Plant const & other = Plants[At(nx, ny) * PER_CELL + size_t(i)];
						if (other.Kind != NONE) {
							fn(other.Kind, Apart((nx - x) * GRID + int(other.X) - int(plant.X), (ny - y) * GRID + int(other.Y) - int(plant.Y)));
						}
					}
				}
			}
		}

		/// Gives a plant a kind by the weights of the kinds on its cell and a roll of 0 .. 1. False where another stands too near.
		bool Pick(int x, int y, std::array<float, PICTURES> weight, float roll, Plant & plant) const
		{
			bool apart = true;
			Around(x, y, plant, [&](uint8_t kind, float square) {
				apart = apart && square >= Look::APART * Look::APART;
				if (square < Look::APART_ALIKE * Look::APART_ALIKE) {
					weight[kind] = 0.0f;
				}
			});
			float left = 0.0f;
			for (float const one : weight) {
				left += one * roll;
			}
			plant.Kind = NONE;
			for (size_t k = 0; apart && k < Kinds.size(); ++k) {
				if (weight[k] > 0.0f) {
					plant.Kind = uint8_t(k);
					left -= weight[k];
					if (left < 0.0f) {
						break;
					}
				}
			}
			return plant.Kind != NONE;
		}

		/// Room for a plant in the lists of all blocks its pictures touch, on open cells of its own level alone.
		bool Take(std::vector<Spot> const & spots, std::vector<uint8_t> & load, int x, int y, Plant const & plant, int level) const
		{
			int const root_x = x * GRID + plant.X;
			int const root_y = y * GRID + plant.Y;
			uint64_t touch = 0;
			for (int const picture : Kinds[plant.Kind].Of) {
				touch |= Touch_Of(picture, root_x, root_y);
			}
			std::array<size_t, (2 * REACH + 1) * (2 * REACH + 1)> taken;
			size_t count = 0;
			for (int oy = -REACH; oy <= REACH; ++oy) {
				for (int ox = -REACH; ox <= REACH; ++ox) {
					if ((touch & Bit(ox, oy)) == 0) {
						continue;
					}
					int const bx = root_x / STEP + ox;
					int const by = root_y / STEP + oy;
					if (bx < 0 || by < 0 || bx >= Size * SUB || by >= Size * SUB) {
						return false;
					}
					Spot const & under = spots[At(bx / SUB, by / SUB)];
					size_t const block = size_t(by) * size_t(Size * SUB) + size_t(bx);
					if (!under.IsOpen || under.Level != level || load[block] >= ENTRIES) {
						return false;
					}
					taken[count++] = block;
				}
			}
			for (size_t i = 0; i < count; ++i) {
				++load[taken[i]];
			}
			return count > 0;
		}

		/// Writes the lists of a box of blocks anew.
		void Fill(Box const & box)
		{
			for (int by = box.Y; by < box.Y + box.H; ++by) {
				std::fill_n(Lists.begin() + std::ptrdiff_t((size_t(by) * size_t(Size * SUB) + size_t(box.X)) * ENTRIES), size_t(box.W) * ENTRIES, uint16_t(0));
			}
			int const x0 = std::max((box.X - REACH) / SUB, 0);
			int const y0 = std::max((box.Y - REACH) / SUB, 0);
			int const x1 = std::min((box.X + box.W + REACH) / SUB, Size - 1);
			int const y1 = std::min((box.Y + box.H + REACH) / SUB, Size - 1);
			for (int y = y0; y <= y1; ++y) {
				for (int x = x0; x <= x1; ++x) {
					int const state = State[At(x, y)];
					for (int i = 0; state != CLOSED && i < PER_CELL; ++i) {
						Plant const & plant = Plants[At(x, y) * PER_CELL + size_t(i)];
						if (plant.Kind != NONE) {
							Enter(box, Kinds[plant.Kind].Of[size_t(state)], x * GRID + plant.X, y * GRID + plant.Y);
						}
					}
				}
			}
			Changed.push_back(box);
		}

		/// Enters a picture into the lists of the blocks of a box it touches, behind those whose roots lie further down the screen.
		void Enter(Box const & box, int picture, int root_x, int root_y)
		{
			uint64_t const touch = Touch_Of(picture, root_x, root_y);
			for (int oy = -REACH; oy <= REACH; ++oy) {
				for (int ox = -REACH; ox <= REACH; ++ox) {
					int const bx = root_x / STEP + ox;
					int const by = root_y / STEP + oy;
					if ((touch & Bit(ox, oy)) == 0 || bx < box.X || by < box.Y || bx >= box.X + box.W || by >= box.Y + box.H) {
						continue;
					}
					uint16_t * const list = &Lists[(size_t(by) * size_t(Size * SUB) + size_t(bx)) * ENTRIES];
					uint16_t const entry = Entry_Of(picture, root_x - bx * STEP, root_y - by * STEP);
					int at = 0;
					while (at < ENTRIES && list[at] != 0 && Row_Of(list[at]) <= Row_Of(entry)) {
						++at;
					}
					for (int i = ENTRIES - 1; i > at; --i) {
						list[i] = list[i - 1];
					}
					if (at < ENTRIES) {
						list[at] = entry;
					}
				}
			}
		}

		// Rises down the screen; along a row the picture and the place decide, so that every block has two plants in the same order.
		static uint32_t Row_Of(uint16_t entry)
		{
			return ((entry & 31u) + (entry >> 5 & 31u)) << 16 | (entry & 31u) << 8 | entry >> 10;
		}

		int Size = 0;
		int Standing = 0;
		bool IsAllDue = false;
		std::vector<Kind> Kinds;
		std::vector<std::array<uint64_t, STEP * STEP>> Touches;		// For each picture and place of its root in a block: Bit of the blocks it touches.
		std::vector<Plant> Plants;									// PER_CELL a cell.
		std::vector<uint8_t> State;
		std::vector<uint16_t> Lists;
		std::vector<size_t> Due;									// Cells whose state changed.
		std::vector<Box> Changed;
	};
}


// [GroundPlants] of the theatre in play (isotype.cpp).
extern std::vector<GroundPlants::Picture> TheaterPlants;
