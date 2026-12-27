/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdint>
#include <string>

/// <summary>
/// Send pacing for the CnCNet (GameSurge) connection: a burst allowance that refills at the
/// server's rate, and the key under which a queued room state line is replaced by a newer one.
/// </summary>
namespace CnCNetPacing
{

/// <summary>
/// Adds one send credit per elapsed interval, up to the burst. The first call starts the clock.
/// </summary>
inline void Refill(int & credit, uint32_t & last, uint32_t now, int burst, uint32_t interval)
{
	if (last == 0) {
		last = now == 0 ? 1 : now;
		return;
	}
	uint32_t const elapsed = now - last;
	if (elapsed < interval) return;
	uint32_t const add = elapsed / interval;
	last += add * interval;
	if (credit >= burst) return;
	credit = (add >= (uint32_t)(burst - credit)) ? burst : credit + (int)add;
}


/// <summary>
/// What a line costs of the allowance: the server counts two seconds, and one more for every 120 characters.
/// </summary>
inline int Line_Cost(std::string const & line)
{
	return(2 + (int)line.size() / 120);
}


/// <summary>
/// For a room CTCP that states the whole of something (options, players, relay, ready, a seat
/// request, or a game list entry for one room), the prefix a newer line for the same thing
/// shares; an empty string for any other line.
/// </summary>
inline std::string Replace_Key(std::string const & line)
{
	if (line.compare(0, 7, "NOTICE ") != 0) return(std::string());
	size_t const marker = line.find(" :\x01");
	if (marker == std::string::npos) return(std::string());
	size_t const verb_start = marker + 3;
	size_t const space = line.find(' ', verb_start);
	if (space == std::string::npos) return(std::string());
	std::string const verb = line.substr(verb_start, space - verb_start);
	if (verb == "GO" || verb == "PO" || verb == "CHTNL" || verb == "OR" || verb == "R") {
		return(line.substr(0, space + 1));
	}
	if (verb == "GAME") {
		// The room's channel is the fourth field: a closed room's last word is never replaced by another room's entry.
		size_t at = space + 1;
		for (int field = 0; field < 4; field++) {
			at = line.find(';', at);
			if (at == std::string::npos) return(std::string());
			at++;
		}
		return(line.substr(0, at));
	}
	return(std::string());
}


/// <summary>
/// Whether a queued command is addressed to a channel ("NOTICE #room :...", "PRIVMSG #room :...",
/// "MODE #room ...", "TOPIC #room :..."): its second word is the channel, in any case.
/// </summary>
inline bool Addressed_To(std::string const & line, std::string const & channel)
{
	if (channel.empty()) return(false);
	size_t const space = line.find(' ');
	if (space == std::string::npos) return(false);
	size_t const start = space + 1;
	size_t end = line.find(' ', start);
	if (end == std::string::npos) end = line.size();
	if (end - start != channel.size()) return(false);
	for (size_t at = 0; at < channel.size(); at++) {
		char a = line[start + at];
		char b = channel[at];
		if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
		if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
		if (a != b) return(false);
	}
	return(true);
}


/// <summary>
/// When a room is left at once, the lines still waiting are pruned: a line for the room's channel no
/// longer matters, and a line that one of the leaving lines states anew (the room's game list entry)
/// is replaced by it. Everything else stays queued in its order.
/// </summary>
template<typename Queue>
inline void Drop_Left_Room(Queue & queue, std::string const & channel, Queue const & leaving)
{
	Queue kept;
	for (std::string const & line : queue) {
		if (Addressed_To(line, channel)) continue;
		std::string const key = Replace_Key(line);
		bool replaced = false;
		// A game list entry for the room itself, whatever seat count it carried, would list it again.
		if (key.size() > channel.size() + 1 && key.back() == ';' &&
				key.compare(key.size() - channel.size() - 2, channel.size() + 2, ";" + channel + ";") == 0) {
			continue;
		}
		if (!key.empty()) {
			for (std::string const & leave : leaving) {
				if (leave.compare(0, key.size(), key) == 0) {
					replaced = true;
					break;
				}
			}
		}
		if (!replaced) kept.push_back(line);
	}
	queue.swap(kept);
}

}
