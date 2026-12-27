/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "seatlimit.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>

// What the LAN lobby takes from another machine: how many seats, which files, how much of them, and
// which option numbers. Plain rules without the engine; the host and its guests apply the same ones.
namespace LobbyRules
{
	constexpr bool Has_Room(int seats)
	{
		return(seats < SeatLimit::MAX_SEATS);
	}

	// Ends a packet's text inside its own field.
	template<std::size_t SIZE>
	void End_Text(char (&text)[SIZE])
	{
		text[SIZE - 1] = '\0';
	}

	// Only a whole serial names one copy of the game. A machine without one sends an empty or short text.
	constexpr bool Is_Full_Serial(std::string_view serial)
	{
		return(serial.size() == 22);
	}


	constexpr char RANDOM_MAP_NAME[] = "RandMap.Sed";
	constexpr char PREVIEW_NAME[] = "Preview.bin";
	constexpr std::size_t MAX_NAME_LENGTH = 255;
	constexpr std::size_t OFFERED_NAME_LENGTH = 12;		// What a file info packet carries of a name.

	constexpr char Upper(char letter)
	{
		return(letter >= 'a' && letter <= 'z' ? static_cast<char>(letter - 'a' + 'A') : letter);
	}

	constexpr bool Same_Name(std::string_view left, std::string_view right)
	{
		return(std::equal(left.begin(), left.end(), right.begin(), right.end(),
			[](char one, char two) {return(Upper(one) == Upper(two));}));
	}

	// The names Windows gives to devices, with any extension or none.
	constexpr bool Is_Device_Name(std::string_view name)
	{
		std::string_view stem = name.substr(0, name.find('.'));
		while (!stem.empty() && stem.back() == ' ') {
			stem.remove_suffix(1);
		}
		for (std::string_view const device : {"CON", "PRN", "AUX", "NUL", "CONIN$", "CONOUT$"}) {
			if (Same_Name(stem, device)) {
				return(true);
			}
		}
		return(stem.size() == 4 && (Same_Name(stem.substr(0, 3), "COM") || Same_Name(stem.substr(0, 3), "LPT"))
			&& std::string_view("123456789\xB9\xB2\xB3").find(stem[3]) != std::string_view::npos);
	}

	/*
	 * A file name and nothing else: no folder or drive, no character Windows keeps for itself, no
	 * dot or space at the end (Windows drops them, and with them a name of dots), no device.
	 */
	constexpr bool Is_Bare_File_Name(std::string_view name)
	{
		if (name.empty() || name.size() > MAX_NAME_LENGTH || name.back() == '.' || name.back() == ' ') {
			return(false);
		}
		for (char const letter : name) {
			if (static_cast<unsigned char>(letter) < ' ' || std::string_view("\\/:*?\"<>|").find(letter) != std::string_view::npos) {
				return(false);
			}
		}
		return(!Is_Device_Name(name));
	}

	// A map the lobby plays: a .MAP or .MPR file, or the settings of the random map.
	constexpr bool Is_Map_File_Name(std::string_view name)
	{
		if (!Is_Bare_File_Name(name)) {
			return(false);
		}
		if (Same_Name(name, RANDOM_MAP_NAME)) {
			return(true);
		}
		return(name.size() > 4 && (Same_Name(name.substr(name.size() - 4), ".MAP") || Same_Name(name.substr(name.size() - 4), ".MPR")));
	}

	// The game's own working files, made anew for every random map.
	constexpr bool Is_Working_File_Name(std::string_view name)
	{
		return(Same_Name(name, RANDOM_MAP_NAME) || Same_Name(name, PREVIEW_NAME));
	}

	// Is the file the host offers the one this machine waits for, a map or the preview?
	constexpr bool Is_Offered_File(std::string_view expected, std::string_view offered)
	{
		return((Is_Map_File_Name(expected) || Same_Name(expected, PREVIEW_NAME))
			&& Same_Name(expected.substr(0, OFFERED_NAME_LENGTH), offered));
	}


	/*
	 * The options string keeps ',' and ':' for itself. A name or description travels with control
	 * characters, which none has, in their place, and an empty one as such a character.
	 */
	inline std::string To_Listed(std::string_view text)
	{
		std::string listed(text.empty() ? std::string_view("\x03") : text);
		std::replace(listed.begin(), listed.end(), ',', '\x01');
		std::replace(listed.begin(), listed.end(), ':', '\x02');
		return(listed);
	}

	inline void From_Listed(char * text)
	{
		for (; *text != '\0'; text++) {
			if (*text == '\x01') {
				*text = ',';
			} else if (*text == '\x02') {
				*text = ':';
			} else if (*text == '\x03') {
				*text = '\0';
				return;
			}
		}
	}

	// The options lists of a room count up. One that a newer list has overtaken says nothing new.
	constexpr bool Is_New_List(int list, int last)
	{
		return(list > last);
	}

	// A ready mark names the list it was given for. It counts from the first list with the present seats on.
	constexpr bool Mark_Counts(int mark, int seats_since)
	{
		return(mark > 0 && mark >= seats_since);
	}


	constexpr unsigned BLOCK_SIZE = 192;				// MAX_SEND_FILE_PACKET_SIZE.
	constexpr unsigned MAX_BLOCKS = 65536;				// The packet's block number has sixteen bits.
	constexpr unsigned MAX_FILE_LENGTH = BLOCK_SIZE * MAX_BLOCKS;

	// The blocks a file of this length travels in, or 0 for a length no transfer can have.
	constexpr unsigned Block_Count(unsigned length)
	{
		return(length <= MAX_FILE_LENGTH ? (length + BLOCK_SIZE - 1) / BLOCK_SIZE : 0);
	}

	// Is this a block of a file that long, claiming exactly its share of it, and did all of that arrive?
	constexpr bool Block_Fits(unsigned block, unsigned claimed, int received, unsigned length)
	{
		return(block < Block_Count(length)
			&& claimed == std::min(length - block * BLOCK_SIZE, BLOCK_SIZE)
			&& received >= static_cast<int>(claimed));
	}


	/*
	 * The range of each option number a match is set up with. They hold every setting the host's
	 * screen, stored rules and launch files offer.
	 */
	constexpr int Unit_Count(int units) {return(std::clamp(units, 0, 100));}
	constexpr int Tech_Level(int level) {return(std::clamp(level, 1, 10));}
	constexpr int Credits(int credits) {return(std::clamp(credits, 0, 1000000));}
	constexpr int Game_Speed(int speed) {return(std::clamp(speed, 0, 6));}
	constexpr int Computer_Players(int players) {return(std::clamp(players, 0, SeatLimit::MAX_SEATS - 1));}
	constexpr int Computer_Level(int level) {return(std::clamp(level, 0, 2));}
	constexpr int Max_Ahead(int frames) {return(std::clamp(frames, 2, 250));}


	// Cuts the next line off a text, without its line end.
	constexpr std::string_view Take_Line(std::string_view & text)
	{
		std::size_t const end = std::min(text.find('\n'), text.size());
		std::string_view line = text.substr(0, end);
		text.remove_prefix(std::min(end + 1, text.size()));
		if (!line.empty() && line.back() == '\r') {
			line.remove_suffix(1);
		}
		return(line);
	}

	/*
	 * The list of the maps that came from a host has a line for each: the digest of the content, a
	 * space, the file name. A file whose content is not the one noted is the player's own.
	 */
	constexpr std::string_view Noted_Digest(std::string_view list, std::string_view name)
	{
		while (!list.empty()) {
			std::string_view const line = Take_Line(list);
			std::size_t const space = line.find(' ');
			if (space != std::string_view::npos && Same_Name(line.substr(space + 1), name)) {
				return(line.substr(0, space));
			}
		}
		return(std::string_view());
	}

	// The list with this map noted, in place of what it said about the name before.
	inline std::string Note_Received(std::string_view list, std::string_view name, std::string_view digest)
	{
		std::string noted;
		while (!list.empty()) {
			std::string_view const line = Take_Line(list);
			if (!line.empty() && Noted_Digest(line, name).empty()) {
				noted.append(line).append("\r\n");
			}
		}
		noted.append(digest).append(" ").append(name).append("\r\n");
		return(noted);
	}
}
