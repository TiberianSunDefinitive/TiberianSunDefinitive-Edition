/*
 * The arches below the elevated road bridges of a theatre that has pictures for them: open ribs of concrete from bank to bank,
 * a longer crossing in several arches with piers between them. Drawing only; the deck, its rules, its fall and its repair are
 * those of every other bridge.
 *
 * ARCHTW belongs to the two-lane bridge and ARCHRD to the wide road bridge, both with the suffix of the theatre and of one
 * layout. An arch spans 2 to 8 deck cells and is drawn slice by slice, each with the deck cell above it. For slice k of an arch
 * of n cells, S = First_Slice(n) + k, and SLICES more on a north-south crossing:
 *
 *     S                            the slice, whole
 *     SHAKEN + S                   the same below a damaged deck
 *     MIRROR + S                   what the water shows of one of its ribs, at the near side's place
 *     TORN + 2 * S + (0 or 1)      in the gap over that cell: the torn end that reaches in from its low or its high side
 *     PIERS + 8 * axis + 4 * (in water) + part      a pier on the low side of its cell: wall, foot, leg, the water's picture of
 *                                                    all of it (in water only)
 *
 * The middle of the deck cell's ground is the middle of every frame.
 */

#ifndef ARCHLAYOUT_H
#define ARCHLAYOUT_H

#include <algorithm>
#include <cstdint>
#include <vector>

namespace ArchBridge {

	enum {
		SHORTEST = 2,			// Deck cells of an arch.
		LONGEST = 8,
		SLICES = 35,			// Slices of all lengths together.
		SHAKEN = 2 * SLICES,
		MIRROR = 4 * SLICES,
		TORN = 6 * SLICES,
		PIERS = 10 * SLICES,
		FRAMES = PIERS + 16
	};

	enum PierPartType { PART_WALL, PART_FOOT, PART_LEG, PART_MIRROR };

	constexpr int First_Slice(int cells)
	{
		return((cells * (cells - 1) - SHORTEST * (SHORTEST - 1)) / 2);
	}

	constexpr int Slice_Index(bool east_west, int cells, int slice)
	{
		return((east_west ? 0 : int(SLICES)) + First_Slice(cells) + slice);
	}

	constexpr int Pier_Frame(bool east_west, bool wet, PierPartType part)
	{
		return(PIERS + (east_west ? 0 : 8) + (wet ? 4 : 0) + part);
	}


	/// Does the crossing that begins at this cell get arches? share: so many of a hundred do.
	inline bool Is_Chosen(int x, int y, int share)
	{
		uint32_t hash = uint32_t(x) * 73856093u ^ uint32_t(y) * 19349663u;
		hash = (hash ^ (hash >> 13)) * 0x5bd1e995u;
		hash ^= hash >> 15;
		return(int(hash % 100u) < share);
	}


	/*
	 * What it costs to stand a pier somewhere, against the squares of the cells an arch is longer or shorter than its share.
	 */
	enum FootingType { FOOTING_WATER = 0, FOOTING_SHORE = 1, FOOTING_DRY = 10, FOOTING_BLOCKED = 40 };

	/// Divides a crossing into arches as equal as the ground lets them be.
	/// footing: the cost of a pier on the low side of each deck cell.
	/// Returns with the deck cells that have a pier on their low side, lowest first; none for a single arch.
	inline std::vector<int> Piers(std::vector<int> const & footing)
	{
		enum { LEAST = 3 };						// Cells of an arch beside a pier.
		static constexpr double MORE = 3.0;		// The cost of an arch more than needed.
		static constexpr double NEVER = 1.0e9;

		int const length = int(footing.size());
		int const needed = (length + LONGEST - 1) / LONGEST;
		std::vector<int> best;
		if (needed <= 1) {
			return(best);
		}

		double lowest = NEVER;
		for (int arches = needed; arches <= needed + 1 && arches * LEAST <= length; arches++) {
			double const share = double(length) / arches;
			// cost[a][u]: the first a + 1 arches end at u; from[a][u]: where the last of them begins.
			std::vector<std::vector<double>> cost(arches, std::vector<double>(length + 1, NEVER));
			std::vector<std::vector<int>> from(arches, std::vector<int>(length + 1, 0));
			for (int a = 0; a < arches; a++) {
				for (int u = LEAST; u <= length; u++) {
					for (int cells = LEAST; cells <= LONGEST && cells <= u; cells++) {
						int const start = u - cells;
						if ((a == 0) != (start == 0)) {
							continue;
						}
						double const off = cells - share;
						double const total = (a == 0 ? 0.0 : cost[a - 1][start] + footing[start]) + off * off;
						if (total < cost[a][u]) {
							cost[a][u] = total;
							from[a][u] = start;
						}
					}
				}
			}
			double const total = cost[arches - 1][length] + MORE * (arches - needed);
			if (total < lowest) {
				lowest = total;
				best.clear();
				for (int a = arches - 1, u = length; a > 0; a--) {
					u = from[a][u];
					best.push_back(u);
				}
				std::reverse(best.begin(), best.end());
			}
		}
		return(best);
	}
}

#endif
