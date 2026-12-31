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
#include <vector>

/*
 * The places of pictures on a page that is never emptied as a whole. The page is cut into rows over its whole width, each for pictures of about
 * one height. Tidy keeps some of it free: once in a picture, before anything is drawn, it gives up a few rows of those that the last picture
 * did not draw from, first the ones with the least that was drawn lately. Rows that this picture or the last one draws from are never taken
 * for new ones; where they alone fill the page, Give_Up lets go of those with the least of this picture, and the caller begins it anew.
 * No engine types; tested alone.
 */
class ShelfPage
{
public:
	static constexpr int BAND = 16;				// Texels. A row is so many bands high.
	static constexpr int TIDY_SHARE = 48;		// Tidy frees one part in so many of the page in a picture, or little more.
	static constexpr int FREE_SHARE = 8;		// Of the page one part in so many is kept free,
	static constexpr uint32_t IN_USE = 240u;	// and what was drawn within so many pictures counts as in use: animations come round again.
	static constexpr double CROWDED = 0.5;		// A page of which more than this share is in use is too small.
	static constexpr double FULL_ROW = 0.7;		// Tidy leaves a row alone of which more is in use: it would only be moved.
	static constexpr int PADDING = 1;
	static constexpr int KINDS = 3;				// Pictures that go out of use together share rows, those of different kinds never do.
	static constexpr int RESERVE_SHARE = 16;	// One part in so many is left to what cannot wait.
	static constexpr uint32_t KEPT = 7200u;		// The pictures of the first kind are small and wanted all at once: they stay for so many pictures
	static constexpr int KEPT_SHARE = 4;		// while they take no more than one part in so many of the page.

	// Where a picture lies. It may have been given up since: ask Use or Holds.
	struct Place
	{
		uint32_t Item = 0;
		uint32_t Made = 0;						// 0: nowhere.
	};

	void Init(int width, int height)
	{
		Width = width;
		Height = height;
		Reset();
	}

	void Reset(void)
	{
		for (Row & row : Rows) {
			Empty(row);
		}
		Rows.assign(1, Row());
		Rows[0].Count = Bands();
		std::fill(std::begin(Open), std::end(Open), -1);
	}

	// Room for w x h texels, drawn in this picture. False where only bands are left that this picture or the last one draws from, and for one
	// that can wait where only the reserve is free.
	bool Add(int w, int h, uint32_t picture, int & x, int & y, Place & place, int kind = 0, bool can_wait = false)
	{
		if (w <= 0 || h <= 0 || w > Width || h > Height) {
			return false;
		}
		int const bands = std::min(Row_Bands(h), Bands());
		int & open = Open[std::clamp(kind, 0, KINDS - 1) * OPEN_ROWS + std::min(bands, OPEN_ROWS) - 1];
		int index = Find_Row(open);
		if (index < 0 || Rows[size_t(index)].Count != bands || Rows[size_t(index)].Cursor + w > Width) {
			if (can_wait && Free_Bands() < Bands() / RESERVE_SHARE) {
				return false;
			}
			index = Open_Row(bands, picture);
			if (index < 0) {
				return false;
			}
			Rows[size_t(index)].IsKept = kind <= 0;
			open = Rows[size_t(index)].First;
		}
		Row & row = Rows[size_t(index)];
		x = row.Cursor;
		y = row.First * BAND;
		row.Cursor += w + PADDING;
		row.Used = picture;
		if (Spare.empty()) {
			Spare.push_back(uint32_t(Items.size()));
			Items.emplace_back();
		}
		uint32_t const item = Spare.back();
		Spare.pop_back();
		Made = std::max(Made + 1u, 1u);
		Items[item] = { Made, picture, row.First, uint32_t(w + PADDING) * uint32_t(h + PADDING) };
		row.Items.push_back(item);
		place = { item, Made };
		return true;
	}

	bool Holds(Place const & place) const
	{
		return place.Made != 0 && place.Item < Items.size() && Items[place.Item].Made == place.Made;
	}

	// Is it still there? Then this picture draws it.
	bool Use(Place const & place, uint32_t picture)
	{
		if (!Holds(place)) {
			return false;
		}
		Item & item = Items[place.Item];
		if (item.Used != picture) {
			item.Used = picture;
			Rows[size_t(Find_Row(item.First))].Used = picture;
		}
		return true;
	}

	// Before the first Add or Use of a picture. Returns whether it gave anything up.
	bool Tidy(uint32_t picture, uint32_t in_use = IN_USE)
	{
		if (Free_Bands() >= Bands() / FREE_SHARE) {
			return false;
		}
		struct Choice { size_t Index; double Cost; };
		std::vector<Choice> order;
		bool const keeps = Keeps();
		for (size_t i = 0; i < Rows.size(); ++i) {
			Row const & row = Rows[i];
			// One that still takes pictures has not had the time to be full.
			if (row.IsOpened && std::find(std::begin(Open), std::end(Open), row.First) == std::end(Open)) {
				double const cost = double(Drawn_Since(row, picture, keeps && row.IsKept ? KEPT : in_use)) / (double(row.Count) * BAND * Width);
				if (cost <= FULL_ROW && !Is_Recent(row, picture)) order.push_back({ i, cost });
			}
		}
		std::sort(order.begin(), order.end(), [](Choice const & a, Choice const & b) { return a.Cost != b.Cost ? a.Cost < b.Cost : a.Index < b.Index; });
		int freed = 0;
		for (Choice const & choice : order) {
			if (freed >= std::max(Bands() / TIDY_SHARE, 1)) {
				break;
			}
			freed += Rows[choice.Index].Count;
			Empty(Rows[choice.Index]);
		}
		Join();
		return freed != 0;
	}

	// Gives up the rows with the least of this picture until so many texels are free. Returns how many texels of this picture went with them.
	size_t Give_Up(size_t texels, uint32_t picture)
	{
		struct Choice { size_t Index, Now; bool Before; };
		std::vector<Choice> order;
		for (size_t i = 0; i < Rows.size(); ++i) {
			if (Rows[i].IsOpened) {
				order.push_back({ i, Drawn_Since(Rows[i], picture, 0u), Is_Recent(Rows[i], picture) });
			}
		}
		std::sort(order.begin(), order.end(), [](Choice const & a, Choice const & b) {
			return a.Now != b.Now ? a.Now < b.Now : (a.Before != b.Before ? b.Before : a.Index < b.Index);
		});
		size_t lost = 0;
		size_t freed = 0;
		for (Choice const & choice : order) {
			if (freed >= texels) {
				break;
			}
			lost += choice.Now;
			freed += size_t(Rows[choice.Index].Count) * size_t(BAND) * size_t(Width);
			Empty(Rows[choice.Index]);
		}
		Join();
		return lost;
	}

	// The texels of what was drawn in this picture or in so many before it.
	size_t Drawn_Since(uint32_t picture, uint32_t before) const
	{
		size_t sum = 0;
		for (Row const & row : Rows) {
			sum += Drawn_Since(row, picture, before);
		}
		return sum;
	}

	bool Is_Crowded(uint32_t picture) const { return double(Drawn_Since(picture, IN_USE)) > CROWDED * double(Texels()); }

	// Counts texels towards a limit of the caller's. They leave the count when the picture is given up.
	void Mark(Place const & place, size_t texels)
	{
		if (Holds(place)) {
			Rows[size_t(Find_Row(Items[place.Item].First))].Marked += texels;
			All_Marked += texels;
		}
	}

	size_t Marked(void) const { return All_Marked; }
	size_t Texels(void) const { return size_t(Width) * size_t(Height); }
	size_t Count(void) const { return Items.size() - Spare.size(); }
	uint32_t Given_Up(void) const { return Emptied; }	// Rows, since the beginning.

	int Percent_Full(void) const { return (Bands() - Free_Bands()) * 100 / Bands(); }

private:
	struct Item
	{
		uint32_t Made = 0;						// 0: nothing.
		uint32_t Used = 0;						// The picture that drew it last.
		int First = 0;							// Its row's.
		uint32_t Texels = 0;
	};

	struct Row
	{
		int First = 0;							// Bands.
		int Count = 0;
		int Cursor = 0;
		uint32_t Used = 0;
		size_t Marked = 0;
		bool IsOpened = false;
		bool IsKept = false;					// Of the first kind.
		std::vector<uint32_t> Items;
	};

	static constexpr int OPEN_ROWS = 64;		// Higher ones share the last of them.

	// Heights that lie close together share their rows: 16, 32, 48, 64, 80, 96, 112, 128, then in steps of an eighth to a quarter.
	static int Row_Bands(int height)
	{
		int const bands = (height + BAND - 1) / BAND;
		int step = 1;
		while (bands > step * 8) {
			step *= 2;
		}
		return (bands + step - 1) / step * step;
	}

	int Bands(void) const { return std::max(Height / BAND, 1); }

	int Free_Bands(void) const
	{
		int free = Bands();
		for (Row const & row : Rows) {
			free -= row.IsOpened ? row.Count : 0;
		}
		return free;
	}

	bool Keeps(void) const
	{
		int kept = 0;
		for (Row const & row : Rows) {
			kept += row.IsOpened && row.IsKept ? row.Count : 0;
		}
		return kept <= Bands() / KEPT_SHARE;
	}

	static bool Is_Recent(Row const & row, uint32_t picture) { return picture - row.Used <= 1u; }

	int Find_Row(int first) const
	{
		auto const it = std::lower_bound(Rows.begin(), Rows.end(), first, [](Row const & row, int band) { return row.First < band; });
		return (it != Rows.end() && it->First == first && it->IsOpened) ? int(it - Rows.begin()) : -1;
	}

	size_t Drawn_Since(Row const & row, uint32_t picture, uint32_t before) const
	{
		size_t sum = 0;
		if (picture - row.Used <= before) {
			for (uint32_t const item : row.Items) {
				sum += picture - Items[item].Used <= before ? Items[item].Texels : 0u;
			}
		}
		return sum;
	}

	void Empty(Row & row)
	{
		for (uint32_t const item : row.Items) {
			Items[item].Made = 0;
			Spare.push_back(item);
		}
		All_Marked -= row.Marked;
		Emptied += row.IsOpened ? 1u : 0u;
		Row const bare = { row.First, row.Count };
		row = bare;
	}

	// Free rows that touch become one.
	void Join(void)
	{
		size_t kept = 0;
		for (size_t i = 1; i < Rows.size(); ++i) {
			if (!Rows[kept].IsOpened && !Rows[i].IsOpened) {
				Rows[kept].Count += Rows[i].Count;
			} else if (++kept != i) {
				Rows[kept] = std::move(Rows[i]);
			}
		}
		Rows.resize(std::min(Rows.size(), kept + 1));
	}

	// Opens so many bands that lie together: free ones, or else those whose last use is the longest ago.
	int Open_Row(int bands, uint32_t picture)
	{
		int best = -1;
		uint32_t best_age = 0;
		bool const keeps = Keeps();
		for (size_t i = 0; i < Rows.size(); ++i) {
			int count = 0;
			uint32_t age = ~0u;					// Pictures since the youngest of them was drawn from.
			for (size_t k = i; k < Rows.size() && count < bands; ++k) {
				if (Rows[k].IsOpened) {
					if (Is_Recent(Rows[k], picture)) break;
					uint32_t const since = picture - Rows[k].Used;
					age = std::min(age, keeps && Rows[k].IsKept ? std::max(since / 64u, 1u) : since);
				}
				count += Rows[k].Count;
			}
			if (count >= bands && age > best_age) {
				best = Rows[i].First;
				best_age = age;
			}
		}
		if (best < 0) {
			return -1;
		}
		for (Row & row : Rows) {
			if (row.First >= best && row.First < best + bands && row.IsOpened) {
				Empty(row);
			}
		}
		Join();
		size_t at = 0;
		while (at + 1 < Rows.size() && Rows[at + 1].First <= best) {
			++at;
		}
		// The free row it lies in now may begin before it: the new one is cut from its front, or from where the old ones began.
		Row & free = Rows[at];
		int const first = free.First;
		if (free.Count > bands) {
			Row rest = { first + bands, free.Count - bands };
			free.Count = bands;
			Rows.insert(Rows.begin() + std::ptrdiff_t(at) + 1, std::move(rest));
		}
		Rows[at].IsOpened = true;
		return int(at);
	}

	int Width = 0;
	int Height = 0;
	int Open[KINDS * OPEN_ROWS] = {};			// The rows that take the next picture of a kind and height, by their first band.
	uint32_t Made = 0;
	uint32_t Emptied = 0;
	size_t All_Marked = 0;
	std::vector<Row> Rows = std::vector<Row>(1);	// In their order down the page, over all of its bands.
	std::vector<Item> Items;
	std::vector<uint32_t> Spare;
};
