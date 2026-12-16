/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "passengersize.h"

#include <cstdio>
#include <vector>


namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

struct Passenger {
	int Size = 1;
	Passenger * Next = nullptr;
};

int Hold_Total(Passenger const * head)
{
	return(PassengerSize::Total(
		head,
		[](Passenger const * node) -> Passenger const * { return(node->Next); },
		[](Passenger const * node) -> int { return(node->Size); }));
}

/*
 * Draws a pip row the way TechnoClass::Draw_Pips walks the hold: the number of the passenger
 * each pip belongs to, or -1 for an empty pip.
 */
std::vector<int> Pip_Row(std::vector<int> const & sizes, int pips)
{
	std::vector<int> row;
	size_t index = 0;
	int remaining = (index < sizes.size()) ? sizes[index] : 0;

	for (int pip = 0; pip < pips; pip++) {
		if (index < sizes.size()) {
			row.push_back(static_cast<int>(index));
			if (PassengerSize::Pip_Done(remaining)) {
				index++;
				remaining = (index < sizes.size()) ? sizes[index] : 0;
			}
		} else {
			row.push_back(-1);
		}
	}
	return(row);
}

} // namespace


int main()
{
	using namespace PassengerSize;

	// At Size 1 and SizeLimit 1 the answer is the old head-count test, over-full holds included.
	{
		bool same = true;
		for (int cap = 0; cap <= 20; cap++) {
			for (int n = 0; n <= cap + 3; n++) {
				if (Fits(false, 1, false, 1, n, cap) != (n < cap)) {
					same = false;
				}
				if (Fits(false, 1, true, 1, n, cap) != (n < cap)) {
					same = false;
				}
			}
		}
		Check(same, "a Size 1 passenger fits exactly while the head count is under capacity");
	}

	// The kind of passenger.
	Check(!Fits(true, 1, false, 1, 0, 5), "a vehicle is refused by a transport that takes no vehicles");
	Check(Fits(true, 1, true, 1, 0, 5), "a vehicle is accepted by a vehicle transport");
	Check(Fits(false, 1, false, 1, 0, 5) && Fits(false, 1, true, 1, 0, 5), "infantry are accepted with or without the flag");
	Check(!Fits(true, 1, true, 1, 5, 5), "a vehicle transport without room refuses a vehicle");

	// Size against SizeLimit and against the room left.
	Check(!Fits(true, 3, true, 2, 0, 10), "a passenger over SizeLimit is refused however much room is left");
	Check(Fits(true, 3, true, 3, 0, 10), "a passenger of exactly SizeLimit is accepted");
	Check(!Fits(true, 3, true, 3, 8, 10), "a passenger within SizeLimit but over the room left is refused");
	Check(Fits(true, 3, true, 3, 7, 10), "a passenger that fills the hold exactly is accepted");
	Check(!Fits(false, 2, false, 1, 0, 5), "a Size 2 soldier is refused at the default SizeLimit");
	Check(!Fits(false, 1, false, 1, 0, 0), "a hold of no capacity takes nobody");

	// The room taken along a chain.
	{
		Check(Hold_Total(nullptr) == 0, "an empty hold has taken no room");

		Passenger lone{4, nullptr};
		Check(Hold_Total(&lone) == 4, "a single passenger takes its own Size");

		Passenger tail{1, nullptr};
		Passenger middle{3, &tail};
		Passenger head{2, &middle};
		Check(Hold_Total(&head) == 6, "a mixed hold takes the sum of its passengers' Sizes");

		Passenger c{1, nullptr};
		Passenger b{1, &c};
		Passenger a{1, &b};
		Check(Hold_Total(&a) == 3, "a hold of Size 1 passengers takes its head count");

		Passenger free_rider{0, &a};
		Check(Hold_Total(&free_rider) == 3, "a Size 0 passenger takes no room");
	}

	// The full test, which a directly filled hold may overshoot.
	Check(!Hold_Full(4, 5), "a hold under capacity is not full");
	Check(Hold_Full(5, 5), "a hold at capacity is full");
	Check(Hold_Full(8, 5), "a hold over capacity is full");
	Check(Hold_Full(0, 0), "a hold of no capacity is full");

	// The pip row.
	Check(Pip_Row({1, 1, 1}, 5) == std::vector<int>({0, 1, 2, -1, -1}), "Size 1 passengers draw one pip each");
	Check(Pip_Row({3, 1}, 5) == std::vector<int>({0, 0, 0, 1, -1}), "a Size 3 passenger draws three pips, then the next draws one");
	Check(Pip_Row({0, 1}, 5) == std::vector<int>({0, 1, -1, -1, -1}), "a Size 0 passenger still draws one pip");
	Check(Pip_Row({3, 3}, 4) == std::vector<int>({0, 0, 0, 1}), "a row shorter than the room taken stops cleanly");
	Check(Pip_Row({}, 3) == std::vector<int>({-1, -1, -1}), "an empty hold draws empty pips");
	Check(Pip_Row({1, 1}, 0).empty(), "a row of no pips draws nothing");

	return(Failures == 0 ? 0 : 1);
}
