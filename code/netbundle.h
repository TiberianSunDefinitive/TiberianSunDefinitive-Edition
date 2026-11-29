/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

/*
 * A bundle carries several complete reliable-channel packets in one datagram, so a packet that has
 * not been acknowledged yet rides along with the next one and a single lost datagram no longer holds
 * the channel up for a full retry. After the ordinary packet header (code BUNDLE) the payload is a
 * run of parts, each a 16 bit length followed by that many bytes of one complete packet with its own
 * header. A part is never itself a bundle.
 */

namespace NetBundle {

constexpr std::size_t PART_LENGTH_SIZE = sizeof(std::uint16_t);
constexpr int MAX_PARTS = 4;


/// Appends parts after a header the caller has already written.
class Builder {
public:
	Builder(std::span<std::byte> out, std::size_t header_size)
		: Out(out), Used(header_size)
	{
	}

	/// Adds one packet. Returns false, and adds nothing, when it does not fit.
	bool Add(std::span<std::byte const> part)
	{
		if (Count >= MAX_PARTS || part.empty() || part.size() > UINT16_MAX
			|| Used + PART_LENGTH_SIZE + part.size() > Out.size()) {
			return(false);
		}
		std::uint16_t const length = static_cast<std::uint16_t>(part.size());
		std::memcpy(Out.data() + Used, &length, PART_LENGTH_SIZE);
		std::memcpy(Out.data() + Used + PART_LENGTH_SIZE, part.data(), part.size());
		Used += PART_LENGTH_SIZE + part.size();
		Count++;
		return(true);
	}

	std::size_t Size(void) const {return(Used);}
	int Parts(void) const {return(Count);}

private:
	std::span<std::byte> Out;
	std::size_t Used;
	int Count = 0;
};


/// Calls `visit` with each part of a bundle payload. Returns false if the payload is malformed,
/// in which case nothing has been visited.
template <class Visitor>
bool Split(std::span<std::byte const> payload, Visitor && visit)
{
	std::size_t at = 0;
	int parts = 0;
	while (at < payload.size()) {
		if (payload.size() - at < PART_LENGTH_SIZE || ++parts > MAX_PARTS) {
			return(false);
		}
		std::uint16_t length = 0;
		std::memcpy(&length, payload.data() + at, PART_LENGTH_SIZE);
		at += PART_LENGTH_SIZE;
		if (length == 0 || payload.size() - at < length) {
			return(false);
		}
		at += length;
	}

	at = 0;
	while (at < payload.size()) {
		std::uint16_t length = 0;
		std::memcpy(&length, payload.data() + at, PART_LENGTH_SIZE);
		at += PART_LENGTH_SIZE;
		visit(payload.subspan(at, length));
		at += length;
	}
	return(true);
}

}
