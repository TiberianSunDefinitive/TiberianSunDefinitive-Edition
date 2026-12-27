/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// The flood fill that numbers a base terrain zone. It works on the engine's cell zone records but takes them as a
// template, so a test can run it without the engine.

#include <cstddef>
#include <cstdlib>
#include <vector>


/// <summary>
/// Fills one zone at a time, span by span, on a stack of its own. The program stack does not grow with the map.
/// </summary>
template<typename CellZone>
class ZoneFill
{
	public:
		struct Result
		{
			int Filled;		// The cells marked, a cell of two overlapping spans counted in both.
			int Skip;		// How far past the seed its span reaches; -1 when a step in height ends the span before the seed.
		};

		/// <summary>
		/// Marks every cell that joins the seed's zone. The table must have a rim of cells of another passability.
		/// The spans are visited in a fixed order, and `link` is told of each neighboring zone met on the way, because
		/// zone numbers and links feed the simulation.
		/// </summary>
		/// <param name="last">The zone a link was last reported for; a run of the same zone is reported once.</param>
		template<typename Link>
		Result Run(CellZone * seed, int zone, int stride, int passable_no, int & last, Link && link)
		{
			int const passability = seed->Passability;
			bool const nopass = passability == passable_no;
			int const diag = stride + 1;
			Result result = {0, 0};

			Stack.clear();
			result.Skip = Push(seed, zone, passability, nopass, stride, result.Filled, last, link);

			while (!Stack.empty()) {
				Span & span = Stack.back();
				CellZone * const at = span.At;
				if (at > span.End) {
					if (span.IsBelow) {
						Stack.pop_back();
					} else {
						span.IsBelow = true;
						span.At = span.Below;
						span.End = span.BelowEnd;
					}
					continue;
				}

				// The cell of the span that this one touches: straight across, or the nearest at the wider ends.
				int const toward = span.IsBelow ? -stride : stride;
				CellZone const * adjacent;
				if (at < span.End - 1) {
					adjacent = span.IsBelow ? at - stride + 1 : at + diag;
				} else {
					adjacent = at == span.End - 1 ? at + toward : at + toward - 1;
				}

				int const id = at->ZoneID;
				if (id == 0) {
					if (at->Passability == passability && std::abs(at->Height - adjacent->Height) < 2) {
						std::size_t const parent = Stack.size() - 1;
						int const skip = Push(at, zone, passability, nopass, stride, result.Filled, last, link);
						Stack[parent].At += skip;
					} else {
						span.At++;
					}
				} else {
					if (id != zone && id != last && (std::abs(at->Height - adjacent->Height) < 2 || nopass)) {
						link(id, zone);
						last = id;
					}
					span.At++;
				}
			}
			return(result);
		}

		std::size_t Deepest(void) const {return(Most);}

	private:
		// A marked span whose neighbors are still being looked at.
		struct Span
		{
			CellZone * At;			// The next cell to look at, in the row above and then in the row below.
			CellZone * End;
			CellZone * Below;
			CellZone * BelowEnd;
			bool IsBelow;
		};

		// Marks the span that holds the cell and adds it to the stack. Returns the advance along the cell's row.
		template<typename Link>
		int Push(CellZone * data, int zone, int passability, bool nopass, int stride, int & filled, int & last, Link && link)
		{
			int cell_height = data->Height;
			CellZone * begin = data;
			CellZone * end = data;

			while (begin->Passability == passability) {
				if (std::abs(begin->Height - cell_height) >= 2) {
					break;
				}
				begin->ZoneID = zone;
				cell_height = begin->Height;
				begin--;
			}

			int const begin_zone = begin->ZoneID;
			if (begin_zone != 0 && (std::abs(begin->Height - cell_height) < 2 || nopass) && begin_zone != last && begin_zone != zone) {
				link(begin_zone, zone);
				last = begin_zone;
			}

			// The scan to the right starts from the height at the left end and allows steps of up to three.
			while (end->Passability == passability) {
				if (std::abs(end->Height - cell_height) >= 4) {
					break;
				}
				end->ZoneID = zone;
				cell_height = end->Height;
				end++;
			}

			int const end_zone = end->ZoneID;
			if (end_zone != 0 && (std::abs(end->Height - cell_height) < 2 || nopass) && end_zone != last && end_zone != zone) {
				link(end_zone, zone);
				last = end_zone;
			}

			filled += static_cast<int>(end - begin - 1);
			begin++;
			int const skip = static_cast<int>(end - data - 1);
			end--;

			// Diagonals touch, so the rows above and below are one cell wider at each end.
			Stack.push_back({begin - stride - 1, end - stride + 1, begin + stride - 1, end + stride + 1, false});
			Most = Stack.size() > Most ? Stack.size() : Most;
			return(skip);
		}

		std::vector<Span> Stack;
		std::size_t Most = 0;
};
