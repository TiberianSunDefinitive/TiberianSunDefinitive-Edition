/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string_view>
#include <vector>

// Rules of the random map generator for mountains: the blocks a theater's control file lists, the course of a range
// joined out of them, which block fits which place, and the check that a range cuts nobody off.
//
// Whole numbers only, and every choice comes from the caller's roll(min, max), which draws from the map's own
// random numbers and takes both ends in, so a seed gives the same map on every machine.

namespace RMGMountain
{
	enum class Kind : unsigned char
	{
		NONE,
		RANGE,			// a straight piece of a range
		CORNER,
		SPUR,			// a straight piece another range branches off from
		END,
		MASSIF,			// stands alone, as the next two do
		CRAG,
		NEEDLE,
		SLIDE,			// a landslide units can cross
		FALL,			// a waterfall a river begins at
		TAKEN,			// overgrown with crystals
		SPRING,			// liquid Tiberium runs out of it
		COAST,			// its foot stands in the sea, as those of the next two do
		HEADLAND,
		STACK,
		GIANT,			// stands alone beyond the edge of the ground one can play on, and only there
		PEAK,			// a high mountain massif part across the upper edge (rmgpeaks.h)
	};

	// The sides of a block, as bits.
	using Sides = unsigned;
	constexpr Sides WEST = 1;
	constexpr Sides EAST = 2;
	constexpr Sides NORTH = 4;
	constexpr Sides SOUTH = 8;
	constexpr Sides ALONG_X = WEST | EAST;
	constexpr Sides ALONG_Y = NORTH | SOUTH;

	constexpr int BOX = 8;				// cells along the sides of a block that has a joint
	constexpr int PLACES = 120;			// the tiles a set of mountains may hold

	constexpr int Step_X(Sides side) { return(side == EAST ? 1 : side == WEST ? -1 : 0); }
	constexpr int Step_Y(Sides side) { return(side == SOUTH ? 1 : side == NORTH ? -1 : 0); }

	constexpr Sides Opposite(Sides sides)
	{
		return(((sides & WEST) ? EAST : 0) | ((sides & EAST) ? WEST : 0) | ((sides & NORTH) ? SOUTH : 0) | ((sides & SOUTH) ? NORTH : 0));
	}

	// What the sides become when X and Y change places, as they do on a map with four copies.
	constexpr Sides Swapped(Sides sides)
	{
		return(((sides & WEST) ? NORTH : 0) | ((sides & NORTH) ? WEST : 0) | ((sides & EAST) ? SOUTH : 0) | ((sides & SOUTH) ? EAST : 0));
	}

	constexpr int Side_Count(Sides sides)
	{
		return((int)(sides & 1) + (int)((sides >> 1) & 1) + (int)((sides >> 2) & 1) + (int)((sides >> 3) & 1));
	}

	constexpr bool Is_Straight(Sides joints) { return(joints == ALONG_X || joints == ALONG_Y); }


	// One line of the table: a tile of the mountain set and what it is good for.
	struct Block
	{
		int Place = 0;			// its place in the set, from 1
		Kind What = Kind::NONE;
		Sides Joints = 0;		// the sides the next block of a range joins
		Sides Water = 0;		// the sides that stand in the sea, or the foot of a fall if that looks north or west
		int Weight = 0;			// how often it is taken, against the others that fit
	};

	// The side by which a fall is known. One without any has its foot in the south or in the east.
	constexpr Sides Fall_Side(Sides foot)
	{
		return(foot & (WEST | NORTH));
	}

	// Do the sides of a block make sense for its kind?
	constexpr bool Is_Sound(Block const & block)
	{
		if (block.Place < 1 || block.Place > PLACES || block.Weight < 1 || block.Weight > 100 || (block.Joints & block.Water) != 0) {
			return(false);
		}
		int const joints = Side_Count(block.Joints);
		int const wet = Side_Count(block.Water);
		switch (block.What) {
			case Kind::RANGE:
			case Kind::SPRING:
				return(wet == 0 && Is_Straight(block.Joints));
			case Kind::FALL:
				return(wet <= 1 && Is_Straight(block.Joints));
			case Kind::CORNER:
				return(wet == 0 && joints == 2 && !Is_Straight(block.Joints));
			case Kind::SPUR:
				return(wet == 0 && joints == 3);
			case Kind::END:
				return(wet == 0 && joints == 1);
			case Kind::TAKEN:
				return(wet == 0 && (joints == 0 || Is_Straight(block.Joints)));
			case Kind::COAST:
				return(wet == 1 && Is_Straight(block.Joints));
			case Kind::HEADLAND:
				return(wet >= 1 && joints == 1);
			case Kind::MASSIF:
			case Kind::CRAG:
			case Kind::NEEDLE:
			case Kind::SLIDE:
			case Kind::STACK:
			case Kind::GIANT:
			case Kind::PEAK:
				return(wet == 0 && joints == 0);
			default:
				return(false);
		}
	}


	constexpr std::string_view Trimmed(std::string_view text)
	{
		while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
		while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.remove_suffix(1);
		return(text);
	}

	// Cuts the text in front of the next comma off. Without a comma that is all of it.
	constexpr std::string_view Next_Part(std::string_view & text)
	{
		std::size_t const comma = text.find(',');
		std::string_view const part = Trimmed(text.substr(0, comma));
		text = (comma == std::string_view::npos) ? std::string_view() : text.substr(comma + 1);
		return(part);
	}

	constexpr Kind Read_Kind(std::string_view name)
	{
		constexpr std::string_view NAMES[] = {
			"range", "corner", "spur", "end", "massif", "crag", "needle", "slide", "fall", "taken", "spring", "coast", "headland", "stack", "giant", "peak",
		};
		for (std::size_t i = 0; i < sizeof(NAMES) / sizeof(NAMES[0]); i++) {
			if (NAMES[i] == name) return((Kind)(i + 1));
		}
		return(Kind::NONE);
	}

	// Reads sides out of the letters W, E, N and S, each at most once, or - for none.
	constexpr bool Read_Sides(std::string_view text, Sides & sides)
	{
		sides = 0;
		if (text == "-") return(true);
		if (text.empty() || text.size() > 4) return(false);
		for (char const letter : text) {
			Sides const side = letter == 'W' ? WEST : letter == 'E' ? EAST : letter == 'N' ? NORTH : letter == 'S' ? SOUTH : 0;
			if (side == 0 || (sides & side) != 0) return(false);
			sides |= side;
		}
		return(true);
	}

	// Reads a whole number from 0 to 9999. -1 for anything else.
	constexpr int Read_Number(std::string_view text)
	{
		if (text.empty() || text.size() > 4) return(-1);
		int number = 0;
		for (char const digit : text) {
			if (digit < '0' || digit > '9') return(-1);
			number = number * 10 + (digit - '0');
		}
		return(number);
	}

	/*
	 * Reads a line of the table: kind, joints, water sides, weight. It comes from a file anyone may have written, so
	 * whatever is not exactly that is refused.
	 */
	constexpr bool Read_Block(int place, std::string_view text, Block & block)
	{
		if (std::count(text.begin(), text.end(), ',') != 3) return(false);
		block = Block();
		block.Place = place;
		block.What = Read_Kind(Next_Part(text));
		if (!Read_Sides(Next_Part(text), block.Joints) || !Read_Sides(Next_Part(text), block.Water)) return(false);
		block.Weight = Read_Number(Next_Part(text));
		if (!Is_Sound(block)) return(false);
		if (block.What == Kind::FALL) block.Water = Fall_Side(block.Water);
		return(true);
	}


	constexpr unsigned Bit(Kind kind) { return(1u << (int)kind); }

	constexpr unsigned DRY_RANGE = Bit(Kind::RANGE) | Bit(Kind::CORNER) | Bit(Kind::SPUR) | Bit(Kind::END);

	using Table = std::vector<Block>;

	inline bool Has(Table const & table, unsigned kinds, Sides joints, Sides water)
	{
		return(std::any_of(table.begin(), table.end(), [&](Block const & block) {
			return((Bit(block.What) & kinds) != 0 && block.Joints == joints && block.Water == water);
		}));
	}

	// For each tile of the set: is it a block something runs out of, a waterfall or a spring?
	inline std::vector<bool> Flowing_Blocks(Table const & table, int count)
	{
		std::vector<bool> flows(std::size_t(std::max(count, 0)), false);
		for (Block const & block : table) {
			if ((Bit(block.What) & (Bit(Kind::FALL) | Bit(Kind::SPRING))) != 0 && block.Place >= 1 && block.Place <= count) {
				flows[std::size_t(block.Place - 1)] = true;
			}
		}
		return(flows);
	}

	// Can a range run this way? It needs a straight piece and both ends.
	inline bool Can_Run(Table const & table, Sides along)
	{
		return(Is_Straight(along) && Has(table, Bit(Kind::RANGE), along, 0)
			&& Has(table, Bit(Kind::END), along & (WEST | NORTH), 0) && Has(table, Bit(Kind::END), along & (EAST | SOUTH), 0));
	}


	// A block's place on the map. A block with a joint is BOX cells wide and high.
	struct Box
	{
		int X = 0;				// its top left cell
		int Y = 0;
		int Width = BOX;
		int Height = BOX;
		Sides Joints = 0;
		Sides Out = 0;			// the joints that go on past the edge of the map
		Sides Water = 0;
		int Block = -1;			// its line in the table
	};

	// A range is the list of its boxes. One that stands alone is a range of one box without joints.
	using Range = std::vector<Box>;

	// The box a joint leads to, -1 without one.
	inline int Neighbour(Range const & range, Box const & box, Sides side)
	{
		for (std::size_t i = 0; i < range.size(); i++) {
			if (range[i].X == box.X + Step_X(side) * BOX && range[i].Y == box.Y + Step_Y(side) * BOX) return((int)i);
		}
		return(-1);
	}

	/*
	 * Gives every box without a block one that fits its sides, not the one a neighbour has if there is another. False
	 * when nothing fits one of them; the range cannot be built then.
	 */
	template<class Roll>
	bool Choose_Blocks(Table const & table, Range & range, unsigned kinds, Roll && roll)
	{
		for (Box & box : range) {
			if (box.Block >= 0) continue;

			int beside[4] = {-1, -1, -1, -1};
			for (int n = 0; n < 4; n++) {
				int const at = (box.Joints & (1u << n)) ? Neighbour(range, box, 1u << n) : -1;
				beside[n] = at < 0 ? -1 : range[at].Block;
			}
			auto fits = [&](int line) {
				Block const & block = table[line];
				return((Bit(block.What) & kinds) != 0 && block.Joints == box.Joints && block.Water == box.Water);
			};
			auto is_beside = [&](int line) { return(std::find(beside, beside + 4, line) != beside + 4); };

			int fresh = 0;
			int all = 0;
			for (int line = 0; line < (int)table.size(); line++) {
				if (!fits(line)) continue;
				all += table[line].Weight;
				fresh += is_beside(line) ? 0 : table[line].Weight;
			}
			if (all <= 0) return(false);

			int pick = (int)roll(0, (fresh > 0 ? fresh : all) - 1);
			for (int line = 0; line < (int)table.size() && box.Block < 0; line++) {
				if (!fits(line) || (fresh > 0 && is_beside(line))) continue;
				pick -= table[line].Weight;
				if (pick < 0) box.Block = line;
			}
		}
		return(true);
	}

	/*
	 * Takes a box out of a range. Its neighbours end there, boxes left without any joint go with it, and every box
	 * whose sides changed needs a new block.
	 */
	inline void Take_Out(Range & range, int at)
	{
		if (at < 0 || at >= (int)range.size()) return;
		for (Sides side = WEST; side <= SOUTH; side <<= 1) {
			int const next = (range[at].Joints & side) ? Neighbour(range, range[at], side) : -1;
			if (next >= 0) {
				range[next].Joints &= ~Opposite(side);
				range[next].Water = 0;
				range[next].Block = -1;
			}
		}
		range.erase(range.begin() + at);
		std::erase_if(range, [](Box const & box) { return(box.Block < 0 && (box.Joints == 0 || box.Joints == box.Out)); });
	}


	// What Draw_Course is told about a place for a box.
	enum class Fit : unsigned char { NO, YES, OUTSIDE };

	// How a range is to run.
	struct Course
	{
		int X = 0;				// its first box
		int Y = 0;
		Sides Along = EAST;		// where it goes from there,
		Sides Aside = SOUTH;	// and where it turns to
		int Turning = 100;		// how likely it turns after one to three boxes, in percent
		int Wanted = 4;			// its length in boxes
		bool IsOneWay = false;	// Is the first box an end? Else it grows both ways.
	};

	/*
	 * Draws a range from its first box on. It turns aside and back again, since the edges of a map run aslant to its
	 * cells. Where it meets something it turns early or ends; where it leaves the map it needs no end. Only turns the
	 * table has blocks for are taken. A range too short to be one comes back empty.
	 */
	template<class Fits, class Roll>
	Range Draw_Course(Table const & table, Course const & course, Fits && fits, Roll && roll)
	{
		Range range;
		if (fits(course.X, course.Y) != Fit::YES) return(range);
		Box first;
		first.X = course.X;
		first.Y = course.Y;
		range.push_back(first);

		auto is_known = [&](Sides joints) {
			return(Side_Count(joints) == 1 ? Has(table, Bit(Kind::END), joints, 0)
				: Has(table, Bit(Kind::RANGE) | Bit(Kind::CORNER), joints, 0));
		};

		// The first way takes all the boxes it can get or half of them, the second what is left.
		bool const is_all_one_way = course.IsOneWay || roll(0, 1) == 0;
		for (int way = 0; way < (course.IsOneWay ? 1 : 2); way++) {
			Sides heading = way == 0 ? course.Along : Opposite(course.Along);
			Sides other = way == 0 ? course.Aside : Opposite(course.Aside);
			if (course.Turning >= 100 && roll(0, 1) == 1) std::swap(heading, other);
			int const limit = way == 0 && !is_all_one_way ? std::max(2, course.Wanted / 2) : course.Wanted;
			int run = (int)roll(1, 3);
			std::size_t last = 0;

			while ((int)range.size() < limit) {
				bool is_longer = false;
				for (int tries = 0; tries < 2 && !is_longer; tries++) {
					if (tries > 0 || run <= 0) {
						if (tries > 0 || (int)roll(0, 99) < course.Turning) std::swap(heading, other);
						run = (int)roll(1, 3);
					}
					Sides const joints = range[last].Joints | heading;
					if ((range[last].Joints & heading) != 0 || !is_known(joints) || !is_known(Opposite(heading))) continue;

					Box next;
					next.X = range[last].X + Step_X(heading) * BOX;
					next.Y = range[last].Y + Step_Y(heading) * BOX;
					next.Joints = Opposite(heading);
					Fit const fit = fits(next.X, next.Y);
					if (fit == Fit::OUTSIDE) {
						range[last].Joints = joints;
						range[last].Out |= heading;
						break;
					}
					if (fit == Fit::NO) continue;

					range[last].Joints = joints;
					last = range.size();
					range.push_back(next);
					run--;
					is_longer = true;
				}
				if (!is_longer) break;
			}
		}
		if (range.size() < 2) range.clear();
		return(range);
	}


	struct Point
	{
		int X = 0;
		int Y = 0;
	};

	/*
	 * The view from a block onto its foot: U runs along the range, V from its back to its foot, both from 0 to BOX - 1 on
	 * the block itself. So the four sides a foot can lie on need one description only.
	 */
	struct Frame
	{
		int X = 0;				// the top left cell of the block
		int Y = 0;
		Sides Foot = SOUTH;
		bool IsMirrored = false;	// U runs west or north

		Point At(int u, int v) const
		{
			int const along = IsMirrored ? BOX - 1 - u : u;
			int const out = (Foot == SOUTH || Foot == EAST) ? v : BOX - 1 - v;
			return((Foot == SOUTH || Foot == NORTH) ? Point{X + along, Y + out} : Point{X + out, Y + along});
		}

		// The side U runs to.
		Sides Ahead(void) const
		{
			bool const is_across = Foot == SOUTH || Foot == NORTH;
			return(IsMirrored ? (is_across ? WEST : NORTH) : (is_across ? EAST : SOUTH));
		}
	};

	// What stands with its foot in water: a coast between dry blocks, one that ends in a headland, a waterfall.
	enum class Foothold : unsigned char { COAST, HEADLAND, FALL };

	// A chain of blocks by the water. The one with its foot there has the number 0.
	struct WetChain
	{
		Frame View;
		Foothold What = Foothold::COAST;
		int Behind = 1;			// the blocks before it, where U is less than 0,
		int Ahead = 1;			// and those after it; behind a headland there are none
	};

	inline Range Boxes_Of(WetChain const & chain)
	{
		Range range;
		Sides const ahead = chain.View.Ahead();
		for (int n = -chain.Behind; n <= chain.Ahead; n++) {
			Box box;
			box.X = chain.View.X + Step_X(ahead) * BOX * n;
			box.Y = chain.View.Y + Step_Y(ahead) * BOX * n;
			box.Joints = (n > -chain.Behind ? Opposite(ahead) : 0) | (n < chain.Ahead ? ahead : 0);
			if (n == 0) box.Water = chain.What == Foothold::FALL ? Fall_Side(chain.View.Foot) : chain.View.Foot;
			if (chain.What == Foothold::HEADLAND && n == chain.Ahead) box.Water = chain.View.Foot | ahead;
			range.push_back(box);
		}
		return(range);
	}

	/*
	 * The same chain on a copy of the map (RMGSymmetry): turned by half a circle, with x and y changed, or both. The corner is
	 * where the block with its foot in the water lies there.
	 */
	constexpr WetChain Turned(WetChain chain, Point const & corner, int copy)
	{
		chain.View.X = corner.X;
		chain.View.Y = corner.Y;
		if (copy >= 2) chain.View.Foot = Swapped(chain.View.Foot);
		if ((copy & 1) != 0) {
			chain.View.Foot = Opposite(chain.View.Foot);
			chain.View.IsMirrored = !chain.View.IsMirrored;
		}
		return(chain);
	}

	// What a cell round such a chain has to be while its water has no shores yet.
	struct Wish
	{
		Point At;
		bool IsWater = false;
		bool IsFixed = false;	// Has it to be so already?
	};

	// Where a shore meets the chain: the waterline runs between the two cells, bare ground and open water lie beyond them.
	struct Bank
	{
		Point Dry;
		Point Wet;
	};

	struct Shoreline
	{
		std::vector<Wish> Wishes;
		std::vector<Bank> Banks;
		std::vector<Point> Open;	// open water before the foot, once the shores are there
	};

	constexpr int TONGUE = 4;		// cells a shore runs straight away from a block before it may turn

	/*
	 * The ground such a chain needs. A shore tile covers the two dry cells nearest to the water, and its waterline lies
	 * between them. That line has to meet the corner of a block, so the dry ground reaches one cell in before the block's
	 * foot. The water reaches in under the block, where its pieces do not show.
	 *
	 * The shores with water to the west are drawn otherwise: their waterline is the outer edge of the wet cell. On the
	 * map, not in the view, such a bank lies one cell further east.
	 */
	inline Shoreline Shoreline_Of(WetChain const & chain)
	{
		Shoreline shore;
		auto wish = [&](int u0, int u1, int v0, int v1, bool is_water, bool is_fixed) {
			for (int v = v0; v <= v1; v++) {
				for (int u = u0; u <= u1; u++) shore.Wishes.push_back(Wish{chain.View.At(u, v), is_water, is_fixed});
			}
		};
		auto bank = [&](int dry_u, int dry_v, int wet_u, int wet_v) {
			shore.Banks.push_back(Bank{chain.View.At(dry_u, dry_v), chain.View.At(wet_u, wet_v)});
		};
		int const first = -chain.Behind * BOX;
		int const last = (chain.Ahead + 1) * BOX - 1;

		// Which of the banks have their water to the west: those before the block, those after it, or the one behind a headland.
		int const before = chain.View.Ahead() == WEST ? 1 : 0;
		int const after = chain.View.Ahead() == EAST ? 1 : 0;
		int const behind = chain.View.Foot == WEST ? 1 : 0;

		if (chain.What == Foothold::FALL) {
			// Its pool ends at the cells 3 to 5, of which the outer two are half dry.
			wish(first - 2, last + 2, -2, BOX - 3, false, true);
			wish(first - 2, 3 - before, BOX - 2, BOX - 1, false, true);
			wish(5 + after, last + 2, BOX - 2, BOX - 1, false, true);
			wish(first - 2, -2, BOX, BOX + 1, false, true);
			wish(BOX + 2, last + 2, BOX, BOX + 1, false, true);
			wish(-1, 3 - before, BOX, BOX + TONGUE - 1, false, true);
			wish(5 + after, BOX + 1, BOX, BOX + TONGUE - 1, false, true);
			wish(4 - before, 4 + after, BOX - 2, BOX + TONGUE - 1, true, false);
			wish(3, 5, BOX + TONGUE, BOX + TONGUE + 1, true, false);
			bank(2 - before, BOX, 3 - before, BOX);
			bank(6 + after, BOX, 5 + after, BOX);
			shore.Open.push_back(chain.View.At(4, BOX));
			return(shore);
		}

		bool const is_headland = chain.What == Foothold::HEADLAND;
		wish(first - 2, is_headland ? last - 2 : last + 2, -2, 3, false, true);
		wish(first - 2, is_headland ? last - 2 : last + 2, 4, BOX - 3, false, false);
		wish(first - 2, -before, BOX - 2, BOX - 1, false, false);
		wish(first - 2, -TONGUE - 2, BOX, BOX + 1, false, false);
		wish(-TONGUE - 1, -before, BOX, BOX + TONGUE - 1, false, false);
		wish(-2, BOX + 1, BOX + TONGUE, BOX + TONGUE + 1, true, true);
		bank(-1 - before, BOX, -before, BOX);
		if (is_headland) {
			wish(last - 1, last + TONGUE, -2 - behind, 1 - behind, false, false);
			wish(last + TONGUE + 1, last + TONGUE + 2, -behind, 1 - behind, true, false);
			wish(last - 1, last + TONGUE + 2, 2 - behind, BOX - 3, true, false);
			wish(1 - before, last + TONGUE + 2, BOX - 2, BOX + TONGUE - 1, true, false);
			bank(last + 1, -behind, last + 1, 1 - behind);
			for (int u = 1 - before; u <= last; u++) shore.Open.push_back(chain.View.At(u, BOX));
			for (int v = 2 - behind; v < BOX; v++) shore.Open.push_back(chain.View.At(last + 1, v));
		} else {
			wish(BOX - 1 + after, last + 2, BOX - 2, BOX - 1, false, false);
			wish(BOX + TONGUE + 1, last + 2, BOX, BOX + 1, false, false);
			wish(BOX - 1 + after, BOX + TONGUE, BOX, BOX + TONGUE - 1, false, false);
			wish(1 - before, BOX - 2 + after, BOX - 2, BOX + TONGUE - 1, true, false);
			bank(BOX + after, BOX, BOX - 1 + after, BOX);
			for (int u = 1 - before; u < BOX - 1 + after; u++) shore.Open.push_back(chain.View.At(u, BOX));
		}
		return(shore);
	}

	// Has the table a block for every box of a range?
	inline bool Is_Known(Table const & table, Range const & range, unsigned kinds)
	{
		return(std::all_of(range.begin(), range.end(), [&](Box const & box) { return(Has(table, kinds, box.Joints, box.Water)); }));
	}

	// How many ranges stand in a body of water. A lake has to be large to get one.
	constexpr int Coast_Count(int water, int cliffs, bool is_sea)
	{
		if (cliffs <= 0 || water < (is_sea ? 500 : 900)) return(0);
		return(std::clamp((int)((std::int64_t)water * (std::min(cliffs, 100) + 20) / 180000), 1, is_sea ? 3 : 1));
	}


	// Two places units must be able to get from one to the other.
	struct Link
	{
		Point From;
		Point To;
	};

	// The ground as units see it. A step leads over a shared side and at most one level up or down.
	class Ways
	{
	public:
		Ways(int width, int height) :
			Width(std::max(width, 0)),
			Height(std::max(height, 0)),
			Levels((std::size_t)Width * Height, CLOSED)
		{
		}

		void Set_Open(int x, int y, int level) { if (Is_Inside(x, y)) Levels[At(x, y)] = (signed char)std::clamp(level, 0, 100); }
		void Close(int x, int y) { if (Is_Inside(x, y)) Levels[At(x, y)] = CLOSED; }

		// Closes the ground of a box and one cell round it.
		void Close(Box const & box)
		{
			for (int y = box.Y - 1; y <= box.Y + box.Height; y++) {
				for (int x = box.X - 1; x <= box.X + box.Width; x++) Close(x, y);
			}
		}

		bool Is_Joined(Link const & link) const
		{
			if (!Is_Open(link.From.X, link.From.Y) || !Is_Open(link.To.X, link.To.Y)) return(false);
			std::vector<unsigned char> seen(Levels.size(), 0);
			std::vector<int> waiting(1, At(link.From.X, link.From.Y));
			int const goal = At(link.To.X, link.To.Y);
			seen[waiting[0]] = 1;
			while (!waiting.empty()) {
				int const at = waiting.back();
				waiting.pop_back();
				if (at == goal) return(true);
				int const x = at % Width;
				int const y = at / Width;
				for (Sides side = WEST; side <= SOUTH; side <<= 1) {
					int const nx = x + Step_X(side);
					int const ny = y + Step_Y(side);
					if (!Is_Open(nx, ny)) continue;
					int const next = At(nx, ny);
					if (seen[next] == 0 && std::abs(Levels[next] - Levels[at]) <= 1) {
						seen[next] = 1;
						waiting.push_back(next);
					}
				}
			}
			return(false);
		}

	private:
		static constexpr signed char CLOSED = -1;

		int At(int x, int y) const { return(y * Width + x); }
		bool Is_Inside(int x, int y) const { return(x >= 0 && y >= 0 && x < Width && y < Height); }
		bool Is_Open(int x, int y) const { return(Is_Inside(x, y) && Levels[At(x, y)] != CLOSED); }

		int Width;
		int Height;
		std::vector<signed char> Levels;
	};

	/*
	 * Keeps the mountains from cutting anybody off: every link that held on the bare ground holds afterwards. Where one
	 * does not, the box nearest to the middle of it goes whose loss alone joins it again, else the nearest of all, until
	 * all hold. Returns how many went. The boxes beside them have no block then.
	 */
	inline int Open_Ways(Ways const & ground, std::vector<Range> & ranges, std::vector<Link> const & links)
	{
		auto closed = [&](int skipped_range, int skipped_box) {
			Ways ways = ground;
			for (int r = 0; r < (int)ranges.size(); r++) {
				for (int b = 0; b < (int)ranges[r].size(); b++) {
					if (r != skipped_range || b != skipped_box) ways.Close(ranges[r][b]);
				}
			}
			return(ways);
		};

		int removed = 0;
		for (Link const & link : links) {
			if (!ground.Is_Joined(link)) continue;
			while (!closed(-1, -1).Is_Joined(link)) {
				struct Choice
				{
					int Range;
					int Box;
					std::int64_t Far;
				};
				std::vector<Choice> choices;
				for (int r = 0; r < (int)ranges.size(); r++) {
					for (int b = 0; b < (int)ranges[r].size(); b++) {
						Box const & box = ranges[r][b];
						std::int64_t const dx = 2 * box.X + box.Width - link.From.X - link.To.X;
						std::int64_t const dy = 2 * box.Y + box.Height - link.From.Y - link.To.Y;
						choices.push_back(Choice{r, b, dx * dx + dy * dy});
					}
				}
				if (choices.empty()) break;
				std::stable_sort(choices.begin(), choices.end(), [](Choice const & a, Choice const & b) { return(a.Far < b.Far); });
				Choice taken = choices[0];
				for (Choice const & choice : choices) {
					if (closed(choice.Range, choice.Box).Is_Joined(link)) {
						taken = choice;
						break;
					}
				}
				std::size_t const before = ranges[taken.Range].size();
				Take_Out(ranges[taken.Range], taken.Box);
				removed += (int)(before - ranges[taken.Range].size());
			}
		}
		return(removed);
	}


	// How many ranges a map gets, for one of its copies: by its size one to six at a middling cliff setting, up to twice as many at the highest.
	constexpr int Range_Count(int cells, int cliffs, int copies)
	{
		if (cells <= 0 || cliffs <= 0) return(0);
		int const by_size = std::clamp((int)(((std::int64_t)cells + 7000) / 11000), 1, 6);
		int const ranges = std::max(1, (by_size * (std::min(cliffs, 100) + 20) + 30) / 60);
		return((ranges + std::max(copies, 1) - 1) / std::max(copies, 1));
	}

	// How many boxes long a range is to be.
	template<class Roll>
	int Range_Length(int cells, Roll && roll)
	{
		return((int)roll(3, cells < 12000 ? 4 : 6));
	}

	// How many massifs and crags stand by themselves, for one of the map's copies.
	constexpr int Lone_Count(int cells, int cliffs, int copies)
	{
		if (cells <= 0 || cliffs <= 0) return(0);
		return((int)((std::int64_t)cells * (std::min(cliffs, 100) + 20) / 480000 / std::max(copies, 1)));
	}
}
