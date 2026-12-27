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
#include <cstdlib>
#include <string>
#include <string_view>

// What a line of a map, a rules value or an archive index must hold before the engine uses it.
// Plain rules without the engine.
namespace MapRules
{
	// The fields a line must at least carry. A map of the newer format gives a cell as two fields.
	constexpr int TRIGGER_FIELDS = 2;		// Owner and linked trigger.
	constexpr int SMUDGE_FIELDS = 3;		// Name and cell.
	constexpr int NODE_FIELDS = 3;			// Structure and cell.
	constexpr int TUBE_FIELDS = 6;			// Entrance, facing, exit and at least the end of the path.

	// Units and aircraft: owner, type, strength, cell and facing. Structures: the same.
	constexpr int Object_Fields(bool two_field_cell) {return(two_field_cell ? 6 : 5);}

	// Infantry: owner, type, strength, cell and the place in the cell.
	constexpr int Infantry_Fields(bool two_field_cell) {return(two_field_cell ? 6 : 5);}


	// Takes the next field as strtok does with a comma, so empty fields do not count.
	inline bool Next_Field(std::string_view & line, std::string_view & field)
	{
		std::size_t const start = line.find_first_not_of(',');
		if (start == std::string_view::npos) {
			line = {};
			return(false);
		}
		line.remove_prefix(start);
		std::size_t const length = std::min(line.find(','), line.size());
		field = line.substr(0, length);
		line.remove_prefix(length);
		return(true);
	}


	inline int Field_Count(std::string_view line)
	{
		int count = 0;
		std::string_view field;
		while (Next_Field(line, field)) {
			count++;
		}
		return(count);
	}


	// A field's number as atoi reads it.
	inline int Field_Number(std::string_view field)
	{
		return(std::atoi(std::string(field).c_str()));
	}


	// How many of the events a line announces it really holds. An event is its number, a parameter
	// code and a parameter; codes 3 and 4 may carry one or two more.
	inline int Event_Count(std::string_view line)
	{
		std::string_view field;
		if (!Next_Field(line, field)) {
			return(0);
		}
		int const wanted = Field_Number(field);
		int count = 0;
		while (count < wanted) {
			std::string_view event;
			std::string_view code;
			std::string_view parameter;
			if (!Next_Field(line, event) || !Next_Field(line, code) || !Next_Field(line, parameter)) {
				break;
			}
			int const extra = Field_Number(code) == 3 ? 1 : Field_Number(code) == 4 ? 2 : 0;
			for (int index = 0; index < extra; index++) {
				Next_Field(line, field);
			}
			count++;
		}
		return(count);
	}


	// How many of the actions a line announces it has any field for. An action takes up to eight.
	inline int Action_Count(std::string_view line)
	{
		std::string_view field;
		if (!Next_Field(line, field)) {
			return(0);
		}
		int const wanted = Field_Number(field);
		return(std::clamp(wanted, 0, (Field_Count(line) + 7) / 8));
	}


	// The place of an infantry man in its cell. There are five; another number means the middle.
	constexpr int Sub_Cell(int spot)
	{
		return(spot >= 0 && spot < 5 ? spot : 0);
	}


	// Every step of a tunnel is one of the eight directions, and only a mouth that is its own exit has none.
	template<typename Step>
	constexpr bool Path_Usable(Step const * path, int count, bool own_exit)
	{
		for (int index = 0; index < count; index++) {
			if (path[index] < 0 || path[index] > 7) {
				return(false);
			}
		}
		return(count > 0 || own_exit);
	}


	// Does a chain of links lead from one item to another within so many links?
	template<typename Item, typename Next>
	constexpr bool Chain_Reaches(Item const * from, Item const * wanted, int limit, Next next)
	{
		Item const * item = from;
		for (int steps = 0; item != nullptr && item != wanted && steps < limit; steps++) {
			item = next(item);
		}
		return(item != nullptr && item == wanted);
	}


	// Ends a tunnel's path inside its array and returns the number of steps.
	template<typename Step, int SIZE>
	int End_Path(Step (&path)[SIZE], Step none)
	{
		int count = 0;
		while (count < SIZE - 1 && path[count] != none) {
			count++;
		}
		for (int index = count; index < SIZE; index++) {
			path[index] = none;
		}
		return(count);
	}


	// A value that divides: zero and minus one count as one.
	constexpr int Divisor(int value)
	{
		return(value != 0 && value != -1 ? value : 1);
	}


	// An entry of an archive index must lie inside the data that follows the index.
	constexpr bool Entry_Inside(long long offset, long long size, long long data_size)
	{
		return(offset >= 0 && size >= 0 && offset <= data_size && size <= data_size - offset);
	}
}
