/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rmgslopes.h"
#include "rmgwaywindow.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <vector>

// Rules of the random map generator for the trees on the forest slopes and in the woods beside them.
//
// A slope's own cells are rock whether a tree stands there or not. The woods beside it close ground, so they keep off every
// way and stand alike on all sides of a symmetric map. Whole numbers only; every chance comes from a hash of the cell and a salt.

namespace RMGSlopes
{
	constexpr int TREE_NUMBERS = 25;	// TREE01 to TREE25
	constexpr int TREE_FORMS = 3;		// pictures of each
	constexpr int WHOLE = 1 << 24;		// what a hash stays below

	constexpr int WOODS_REACH = 6;		// cells the woods go out from a slope
	constexpr int WOODS_SHARE = 55;		// of a hundred cells right beside one
	constexpr int WAY_ROOM = 10;		// ground looked at round a tree for the ways past it
	constexpr int ODD_APART = 7;		// cells between two stumps or arbutus

	constexpr int Cell_Hash(int x, int y, std::uint32_t salt)
	{
		std::uint32_t value = (std::uint32_t)x * 73856093u ^ (std::uint32_t)y * 19349663u ^ salt * 83492791u;
		value = (value ^ value >> 15) * 0x2C1B3C6Du;
		value = (value ^ value >> 12) * 0x297A2D39u;
		return((int)((value ^ value >> 15) & 0xFFFFFFu));
	}

	constexpr bool Is_Under(int hash, int percent) { return((std::int64_t)hash * 100 < (std::int64_t)percent * WHOLE); }

	// Slow noise from 0 to WHOLE. The place and the length of a wave are in tenths of a cell.
	constexpr int Wave_Noise(int x, int y, int wave, std::uint32_t salt)
	{
		int const i = x / wave;
		int const j = y / wave;
		std::int64_t const f = x % wave;
		std::int64_t const g = y % wave;
		std::int64_t const whole = (std::int64_t)wave * wave * wave;
		std::int64_t const fx = f * f * (3 * wave - 2 * f);
		std::int64_t const fy = g * g * (3 * wave - 2 * g);
		std::int64_t const upper = (Cell_Hash(i, j, salt) * (whole - fx) + Cell_Hash(i + 1, j, salt) * fx) / whole;
		std::int64_t const lower = (Cell_Hash(i, j + 1, salt) * (whole - fx) + Cell_Hash(i + 1, j + 1, salt) * fx) / whole;
		return((int)((upper * (whole - fy) + lower * fy) / whole));
	}

	// An opening in the forest, about five cells wide. from: the hundredths of the noise at which there is one.
	constexpr int OPENING = 72;
	constexpr int HALF_OPENING = 82;
	constexpr bool Is_Opening(int x, int y, std::uint32_t salt, int from = OPENING) { return(!Is_Under(Wave_Noise(x * 10 + 5, y * 10 + 5, 34, 5 + salt), from)); }

	// Of a hundred cells of a front slope so many are to have a tree. A half slope is shorter and its trees are lower, so it would look thinner with the same.
	constexpr int Tree_Share(bool is_low, bool is_half) { return(is_half ? (is_low ? 95 : 90) : is_low ? 92 : 80); }

	// The crowns step down the hill: which trees stand where. A number may come twice, so that it is drawn more often.
	struct TreeList
	{
		int Count;
		int Numbers[26];
	};

	constexpr TreeList TALL_TREES = {18, {1, 3, 5, 16, 8, 2, 10, 14, 23, 2, 6, 7, 9, 10, 14, 20, 6, 7}};		// on the low cells, with middle ones between them
	constexpr TreeList MIDDLE_TREES = {13, {2, 6, 7, 9, 10, 14, 20, 6, 7, 4, 9, 15, 17}};					// on the rim, and everywhere on a half slope
	constexpr TreeList FOOT_TREES = {12, {4, 9, 15, 17, 7, 4, 15, 17, 2, 6, 7, 9}};
	constexpr TreeList LOW_TREES = {8, {4, 9, 15, 17, 7, 4, 15, 17}};
	constexpr TreeList WOODS_TREES = {26, {1, 3, 5, 16, 8, 2, 10, 14, 23, 2, 6, 7, 9, 10, 14, 20, 6, 7, 4, 9, 15, 17, 7, 4, 15, 17}};
	constexpr TreeList DEAD_TREES = {4, {12, 19, 13, 25}};
	constexpr TreeList ARBUTUS = {2, {18, 22}};

	constexpr bool Is_In(TreeList const & list, int number)
	{
		for (int i = 0; i < list.Count; i++) {
			if (list.Numbers[i] == number) return(true);
		}
		return(false);
	}

	// Trees that may stand two cells further down the screen than another without hiding it: up to 88 pixels high.
	constexpr bool Is_Under_Height(TreeList const & list)
	{
		for (int const high : {1, 3, 5, 8, 16}) {
			if (Is_In(list, high)) return(false);
		}
		return(true);
	}

	// A tree that is to be planted.
	struct PlantedTree
	{
		int X;
		int Y;
		int Number;
	};

	/*
	 * The trees of a map. It refuses a tree beside its like, and one that would stand before or behind another in the same column of
	 * the screen. form_of(x, y): which picture a tree has at a place.
	 */
	template<class Form>
	class Stand
	{
	public:
		Stand(Ground & ground, unsigned loaded, std::uint32_t salt, Form const & form_of) : Of(ground), Loaded(loaded), Salt(salt), Form_Of(form_of) {}

		std::vector<PlantedTree> Trees;

		bool Is_Tree(int x, int y) const { return(Of.Seen(x, y).Tree != 0); }

		bool Is_Odd_Near(int x, int y) const
		{
			for (int dy = -ODD_APART; dy <= ODD_APART; dy++) {
				for (int dx = -ODD_APART; dx <= ODD_APART; dx++) {
					int const number = Of.Seen(x + dx, y + dy).Tree;
					if (number != 0 && (Is_In(DEAD_TREES, number) || Is_In(ARBUTUS, number))) return(true);
				}
			}
			return(false);
		}

		// may_stack: whether one may stand two cells before or behind another.
		bool Add(int x, int y, TreeList const & list, bool may_stack)
		{
			if (Is_Tree(x, y) || Is_Tree(x + 1, y + 1) || Is_Tree(x - 1, y - 1)) return(false);
			if ((Is_Tree(x + 2, y + 2) || Is_Tree(x - 2, y - 2)) && !(may_stack && (Is_Under_Height(list) || !Is_Under(Cell_Hash(x, y, 14 + Salt), 50)))) return(false);
			int const first = (int)((std::int64_t)Cell_Hash(x, y, 11 + Salt) * list.Count / WHOLE);
			int const form = Form_Of(x, y);
			for (int i = 0; i < list.Count; i++) {
				int const number = list.Numbers[(first + i) % list.Count];
				if ((Loaded >> number & 1) == 0 || Is_Like_Near(x, y, number, form)) continue;
				Of.At(x, y).Tree = number;
				Trees.push_back({x, y, number});
				return(true);
			}
			return(false);
		}

		void Take_Back(void)
		{
			Of.At(Trees.back().X, Trees.back().Y).Tree = 0;
			Trees.pop_back();
		}

	private:
		// The same tree within two cells, or the same picture within six.
		bool Is_Like_Near(int x, int y, int number, int form) const
		{
			for (int dy = -6; dy <= 6; dy++) {
				for (int dx = -6; dx <= 6; dx++) {
					if (Of.Seen(x + dx, y + dy).Tree != number) continue;
					if ((std::abs(dx) <= 2 && std::abs(dy) <= 2) || Form_Of(x + dx, y + dy) == form) return(true);
				}
			}
			return(false);
		}

		Ground & Of;
		unsigned Loaded;			// by a bit for each number
		std::uint32_t Salt;
		Form const & Form_Of;
	};

	inline bool Is_Forest(Spot const & spot) { return(spot.Kind == SlopeKind::FOREST && spot.Face != Stock::NONE); }

	// Does a tree here stand before a cell of forest slope, or of a landslide, that lies so many steps further up the screen?
	inline bool Does_Hide(Ground const & ground, int x, int y, bool is_slide, int from, int to)
	{
		for (int away = from; away <= to; away++) {
			for (Offset const beside : {Offset{0, 0}, Offset{0, 1}, Offset{1, 0}}) {
				Spot const & spot = ground.At(x - away + beside.X, y - away + beside.Y);
				if (is_slide ? spot.IsSlide : Is_Forest(spot)) return(true);
			}
		}
		return(false);
	}

	/*
	 * Plants the forest slopes. The columns of the screen take turns: in one the low cells come first, in the next rim and foot.
	 */
	template<class Trees>
	void Plant_Slopes(Ground const & ground, Trees & stand, std::uint32_t salt)
	{
		struct Turn
		{
			int Cell;
			int Order;
		};
		std::vector<Turn> turns;
		for (int cell = 0; cell < (int)ground.Spots.size(); cell++) {
			Spot const & spot = ground.Spots[(std::size_t)cell];
			if (!Is_Forest(spot)) continue;
			int const x = cell % ground.Width;
			int const y = cell / ground.Width;
			int const column = x - y;
			bool const is_low = !spot.IsFoot && spot.Slope != Stock::NONE;
			bool const is_low_last = ((column + (Is_Under(Cell_Hash(column, 0, 16 + salt), 80) ? 0 : 1)) & 1) != 0;
			turns.push_back({cell, (is_low == is_low_last ? WHOLE : 0) + Cell_Hash(x, y, 15 + salt)});
		}
		std::sort(turns.begin(), turns.end(), [](Turn const & one, Turn const & other) { return(one.Order != other.Order ? one.Order < other.Order : one.Cell < other.Cell); });
		for (Turn const & turn : turns) {
			Spot const & spot = ground.Spots[(std::size_t)turn.Cell];
			int const x = turn.Cell % ground.Width;
			int const y = turn.Cell / ground.Width;
			bool const is_low = !spot.IsFoot && spot.Slope != Stock::NONE;
			bool const is_rim = !spot.IsFoot && !is_low;
			bool const is_half = spot.Face == Stock::HALF;
			int const chance = Cell_Hash(x, y, 1 + salt);
			if (spot.IsFar) {
				if (Is_Under(chance, is_rim ? 20 : 35)) stand.Add(x, y, LOW_TREES, true);
				continue;
			}
			if (!Is_Under(chance, Is_Opening(x, y, salt, is_half ? HALF_OPENING : OPENING) ? 10 : Tree_Share(is_low, is_half))) continue;
			int const odd = Cell_Hash(x, y, 2 + salt);
			bool const is_dead = Is_Under(odd, 4);
			bool const is_arbutus = !is_half && (std::int64_t)odd * 1000 > (std::int64_t)984 * WHOLE;
			if ((is_dead || is_arbutus) && !stand.Is_Odd_Near(x, y)) {
				stand.Add(x, y, is_dead ? DEAD_TREES : ARBUTUS, true);
			} else if (Does_Hide(ground, x, y, true, 1, 4)) {
				stand.Add(x, y, LOW_TREES, true);
			} else {
				stand.Add(x, y, is_rim || is_half ? MIDDLE_TREES : is_low ? TALL_TREES : FOOT_TREES, true);
			}
		}
	}

	/*
	 * Plants the woods beside the forest slopes, thinning out with the distance. The copies of a tree on a symmetric map are planted
	 * with it, or their ground is closed already.
	 */
	template<class Trees>
	void Plant_Woods(Ground & ground, Trees & stand, std::uint32_t salt)
	{
		auto is_place = [&](int x, int y) {
			Spot const & spot = ground.Seen(x, y);
			return(ground.Is_Inside(x, y) && spot.IsFree && spot.IsOpen && spot.Tree == 0 && spot.Ramp == 0 && !spot.IsFirm && !spot.IsSlide && !spot.IsFoot && !ground.Is_Near_Footless(x, y));
		};
		std::vector<unsigned char> is_near(ground.Spots.size(), 0);			// steps from a slope, one more than there are
		for (int cell = 0; cell < (int)ground.Spots.size(); cell++) {
			if (!Is_Forest(ground.Spots[(std::size_t)cell])) continue;
			for (int dy = -WOODS_REACH; dy <= WOODS_REACH; dy++) {
				for (int dx = -WOODS_REACH; dx <= WOODS_REACH; dx++) {
					int const x = cell % ground.Width + dx;
					int const y = cell / ground.Width + dy;
					if (!ground.Is_Inside(x, y)) continue;
					unsigned char & nearest = is_near[(std::size_t)ground.Index(x, y)];
					int const steps = std::max(std::abs(dx), std::abs(dy)) + 1;
					if (nearest == 0 || steps < nearest) nearest = (unsigned char)steps;
				}
			}
		}
		for (int cell = 0; cell < (int)ground.Spots.size(); cell++) {
			int const distance = (int)is_near[(std::size_t)cell] - 1;
			int const x = cell % ground.Width;
			int const y = cell / ground.Width;
			if (distance < 1 || !is_place(x, y)) continue;
			std::int64_t const share = (std::int64_t)WOODS_SHARE * (WOODS_REACH + 1 - distance) * (Is_Opening(x, y, 7) ? 25 : 100) * (Is_Under(Wave_Noise(x * 10, y * 10, 40, 9), 45) ? 50 : 125);
			if ((std::int64_t)Cell_Hash(x, y, 3 + salt) * 1000000 * (WOODS_REACH + 1) >= share * WHOLE) continue;

			std::vector<int> cells(1, cell);
			bool is_good = true;
			bool is_low = false;
			for (int copy = 0; copy < ground.Copies() && is_good; copy++) {
				RMGSymmetry::Point const at = copy == 0 ? RMGSymmetry::Point{x, y} : ground.Copy_Of(x, y, copy);
				is_good = ground.Is_Inside(at.X, at.Y) && (is_place(at.X, at.Y) || ground.Seen(at.X, at.Y).IsClosed);
				if (!is_good || !is_place(at.X, at.Y)) continue;
				is_good = !Does_Hide(ground, at.X, at.Y, false, 1, 3) && !Does_Hide(ground, at.X, at.Y, true, 1, 4);
				is_low = is_low || Does_Hide(ground, at.X, at.Y, false, 4, 4) || Does_Hide(ground, at.X, at.Y, true, 5, 5);
				int const index = ground.Index(at.X, at.Y);
				is_good = is_good && index >= cell;			// else that copy has been asked
				if (std::find(cells.begin(), cells.end(), index) == cells.end()) cells.push_back(index);
			}
			for (std::size_t i = 0; i < cells.size() && is_good; i++) {
				std::vector<int> const closing(1, cells[i]);
				is_good = Is_Way_Left(ground, closing) && Are_Lanes_Left(ground, closing, WAY_ROOM);
			}
			// Copies planted together near a symmetry centre or narrow gap must be checked together too.
			std::vector<unsigned char> is_grouped(cells.size(), 0);
			for (std::size_t i = 0; i < cells.size() && is_good; i++) {
				if (is_grouped[i] != 0) continue;
				std::vector<int> part(1, cells[i]);
				is_grouped[i] = 1;
				for (std::size_t k = 0; k < part.size(); k++) {
					for (std::size_t n = 0; n < cells.size(); n++) {
						int const dx = cells[n] % ground.Width - part[k] % ground.Width;
						int const dy = cells[n] / ground.Width - part[k] / ground.Width;
						if (is_grouped[n] == 0 && dx >= -2 * WAY_ROOM && dx <= 2 * WAY_ROOM && dy >= -2 * WAY_ROOM && dy <= 2 * WAY_ROOM) {
							is_grouped[n] = 1;
							part.push_back(cells[n]);
						}
					}
				}
				if (part.size() > 1) {
					is_good = Is_Way_Left(ground, part) && Are_Lanes_Left(ground, part, WAY_ROOM);
				}
			}
			std::size_t planted = 0;
			while (planted < cells.size() && is_good) {
				is_good = stand.Add(cells[planted] % ground.Width, cells[planted] / ground.Width, is_low ? LOW_TREES : WOODS_TREES, false);
				planted += is_good ? 1 : 0;
			}
			for (std::size_t i = 0; i < planted; i++) {
				if (is_good) {
					ground.Spots[(std::size_t)cells[i]].IsOpen = false;
					ground.Spots[(std::size_t)cells[i]].IsFree = false;
				} else {
					stand.Take_Back();
				}
			}
		}
	}
}
