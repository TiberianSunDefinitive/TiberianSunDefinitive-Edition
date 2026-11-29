/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdlib>


/*
 * The price of a planned wall run (buildplan.cpp), worked from the stock purchase rule: one wall
 * bought from the sidebar and placed in line with the house's own wall of the same kind fills the
 * cells between them up to GuardRange cells along the four straight directions
 * (MapClass::Place_Wall, Place_Firestorm_Wall), so one purchase lays a straight line of at most
 * GuardRange sections (5 for concrete and Firestorm walls). A planned run is split into such lines
 * and costs one purchase per line, rounded up per line.
 */
namespace WallCost
{
	struct Step {
		int X;
		int Y;
		bool Ok;	// The cell takes a wall; any other cell breaks the line.
	};


	// Sections one purchase lays: the type's GuardRange in cells; a laser fence post is one post.
	inline int Line_Length(int guard_range_cells, bool is_fence_post)
	{
		if (is_fence_post || guard_range_cells < 1) {
			return(1);
		}
		return(guard_range_cells);
	}


	/*
	 * Splits the cells of a plan, in build order, into paid lines: a line runs on while each next
	 * cell takes a wall and lies one straight step on in the line's direction, up to line_length
	 * cells. lead[i] is set for the first cell of each line (false for cells that do not take a
	 * wall). Returns the number of lines, which is the number of purchases the plan costs.
	 */
	inline int Split_Lines(Step const * cells, int count, int line_length, bool * lead)
	{
		if (line_length < 1) {
			line_length = 1;
		}
		int lines = 0;
		int length = 0;
		int dir_x = 0;
		int dir_y = 0;
		for (int i = 0; i < count; i++) {
			lead[i] = false;
			if (!cells[i].Ok) {
				length = 0;
				continue;
			}
			bool joins = false;
			if (length > 0 && length < line_length && cells[i - 1].Ok) {
				int const dx = cells[i].X - cells[i - 1].X;
				int const dy = cells[i].Y - cells[i - 1].Y;
				bool const straight = std::abs(dx) + std::abs(dy) == 1;
				joins = straight && (length == 1 || (dx == dir_x && dy == dir_y));
				if (joins) {
					dir_x = dx;
					dir_y = dy;
				}
			}
			if (joins) {
				length++;
			} else {
				lead[i] = true;
				lines++;
				length = 1;
				dir_x = 0;
				dir_y = 0;
			}
		}
		return(lines);
	}


	// The end of a straight run from a toward b: b moved onto a's row or column, whichever axis is longer; a tie keeps the row.
	inline void Snap_Straight(int ax, int ay, int bx, int by, int & tx, int & ty)
	{
		if (std::abs(bx - ax) >= std::abs(by - ay)) {
			tx = bx;
			ty = ay;
		} else {
			tx = ax;
			ty = by;
		}
	}


	// Frames the stock factory takes for one purchase of an object with this build time (FactoryClass::Build_Rate: 54 steps of at least one frame).
	inline int Purchase_Frames(int time_to_build)
	{
		int step = time_to_build / 54;
		if (step < 1) {
			step = 1;
		}
		if (step > 255) {
			step = 255;
		}
		return(step * 54);
	}


	// The cameo clock's stage, 0 to 53, for a line due in frames_left of line_frames; a line that is due and waits shows 53, never a full clock.
	inline int Clock_Stage(int frames_left, int line_frames)
	{
		if (line_frames < 1) {
			return(0);
		}
		if (frames_left <= 0) {
			return(53);
		}
		int stage = 54 - frames_left * 54 / line_frames;
		if (stage < 0) {
			stage = 0;
		}
		if (stage > 53) {
			stage = 53;
		}
		return(stage);
	}


	// The price of one cell where a purchase of purchase_cost lays cells_per_purchase cells, to the nearest credit and at least one.
	inline int Cell_Price(int purchase_cost, int cells_per_purchase)
	{
		if (purchase_cost <= 0) {
			return(0);
		}
		if (cells_per_purchase < 1) {
			cells_per_purchase = 1;
		}
		int const price = (purchase_cost + cells_per_purchase / 2) / cells_per_purchase;
		return(price < 1 ? 1 : price);
	}


	// The price of cells cells where a purchase of purchase_cost lays cells_per_purchase: whole credits, rounded up, so a full purchase costs exactly its price.
	inline int Total_Price(int cells, int purchase_cost, int cells_per_purchase)
	{
		if (cells <= 0 || purchase_cost <= 0) {
			return(0);
		}
		if (cells_per_purchase < 1) {
			cells_per_purchase = 1;
		}
		long long const total = (long long)cells * purchase_cost;
		return((int)((total + cells_per_purchase - 1) / cells_per_purchase));
	}


	/*
	 * The build time of one wall or pavement cell bought by a human player under the Definitive
	 * rules: the stock time of a purchase divided by the cells that purchase laid, so a run of
	 * cells takes about as long as the stock purchase did. Never below one frame a production step
	 * (steps frames), and never longer than the stock time.
	 */
	inline int Cell_Build_Time(int stock_time, int cells_per_purchase, int steps)
	{
		if (cells_per_purchase <= 1 || stock_time <= 0) {
			return(stock_time);
		}
		int const share = stock_time / cells_per_purchase;
		int const floor_time = stock_time < steps ? stock_time : steps;
		return(share > floor_time ? share : floor_time);
	}


	// How many cells, taken in order at price each, a purse of credits pays for.
	inline int Affordable_Cells(int credits, int price, int cells)
	{
		if (cells <= 0 || credits <= 0) {
			return(0);
		}
		if (price <= 0) {
			return(cells);
		}
		int const paid = credits / price;
		return(paid < cells ? paid : cells);
	}


	// The cameo clock's stage, 0 to 53, for a whole plan: the share of the peak's lines already paid. 0 when peak is below one.
	inline int Plan_Stage(int lines_left, int peak)
	{
		if (peak < 1) {
			return(0);
		}
		int stage = 53 * (peak - lines_left) / peak;
		if (stage < 0) {
			stage = 0;
		}
		if (stage > 53) {
			stage = 53;
		}
		return(stage);
	}
}
