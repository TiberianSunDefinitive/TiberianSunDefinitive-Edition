/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace NetWindow {

// Is a reliable packet one of the next `reach` after `last_id`, the last one received in order?
// The packets are numbered from 0, and `last_id` starts at 0xFFFFFFFF.
constexpr bool Within_Reach(std::uint32_t packet_id, std::uint32_t last_id, int reach)
{
	return(packet_id - (last_id + 1u) < static_cast<std::uint32_t>(reach));
}


// Remembers which of one sender's datagram numbers have come, over the last WINDOW of them, so
// each counts once in whatever order they arrive. Numbers start at 1.
class CounterWindow
{
	public:
		static std::uint32_t constexpr WINDOW = 1024;

		bool Is_New(std::uint32_t counter) const
		{
			if (counter > Highest) return(true);
			return(counter != 0 && Highest - counter < WINDOW && (Seen[Word(counter)] & Bit(counter)) == 0);
		}

		// Call only for a number that Is_New and whose datagram has been proved genuine.
		void Mark(std::uint32_t counter)
		{
			if (counter > Highest) {
				if (counter - Highest >= WINDOW) {
					Seen.fill(0);
				} else {
					for (std::uint32_t at = Highest + 1; at != counter; at++) Seen[Word(at)] &= ~Bit(at);
				}
				Highest = counter;
			}
			Seen[Word(counter)] |= Bit(counter);
		}

	private:
		static constexpr std::size_t Word(std::uint32_t counter) {return((counter % WINDOW) / 64);}
		static constexpr std::uint64_t Bit(std::uint32_t counter) {return(std::uint64_t{1} << (counter % 64));}

		std::uint32_t Highest = 0;
		std::array<std::uint64_t, WINDOW / 64> Seen{};
};

}
