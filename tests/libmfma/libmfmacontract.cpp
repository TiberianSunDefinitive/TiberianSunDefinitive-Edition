/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The simulation calls sin, cos, atan2, sqrt and pow. The C runtime may pick FMA3 code for them on
// a CPU that has it, which can differ in the last bit from the plain path on another CPU. This
// harness computes the functions both ways over the ranges the engine uses, reports how many inputs
// differ, and fails only if the plain path is not repeatable.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#if defined(_M_X64)
#include <math.h>
#endif


namespace {

constexpr int FUNCTIONS = 6;
char const * const Names[FUNCTIONS] = {"sin", "cos", "atan2", "sqrt", "pow", "sinf/cosf/atan2f"};


std::uint64_t Bits(double value)
{
	std::uint64_t bits;
	std::memcpy(&bits, &value, sizeof(bits));
	return(bits);
}


std::uint64_t Bits(float value)
{
	std::uint32_t bits;
	std::memcpy(&bits, &value, sizeof(bits));
	return(bits);
}


// Fills one result per function per probe, so two passes can be compared.
void Evaluate(std::vector<std::uint64_t> (&out)[FUNCTIONS])
{
	for (int f = 0; f < FUNCTIONS; f++) {
		out[f].clear();
	}
	// Angles over several turns, heights and distances in the engine's lepton and cell ranges.
	for (int i = -20000; i <= 20000; i++) {
		double const angle = i * 0.000613592315154256;
		double const x = (i % 977) * 3.5 + 0.25;
		double const y = (i % 463) * -2.25 - 0.5;
		out[0].push_back(Bits(std::sin(angle)));
		out[1].push_back(Bits(std::cos(angle)));
		out[2].push_back(Bits(std::atan2(y, x)));
		out[3].push_back(Bits(std::sqrt(x * x + y * y)));
		out[4].push_back(Bits(std::pow(1.0 + (i & 1023) / 1024.0, (i % 7) * 0.5 - 1.0)));
		float const fa = static_cast<float>(angle);
		out[5].push_back(Bits(std::sin(fa)) ^ (Bits(std::cos(fa)) << 1) ^ (Bits(std::atan2(static_cast<float>(y), static_cast<float>(x))) << 2));
	}
}

}	// namespace


int main(void)
{
#if defined(_M_X64)
	static std::vector<std::uint64_t> with_fma[FUNCTIONS];
	static std::vector<std::uint64_t> without_fma[FUNCTIONS];

	static std::vector<std::uint64_t> again[FUNCTIONS];

	_set_FMA3_enable(1);
	Evaluate(with_fma);
	_set_FMA3_enable(0);
	Evaluate(without_fma);
	Evaluate(again);

	// The engine runs with the FMA3 paths off (startup.cpp), so that is the result that must be
	// stable. A difference against the FMA3 path is expected on CPUs that have it and is reported.
	int failures = 0;
	for (int f = 0; f < FUNCTIONS; f++) {
		int differing = 0;
		int unstable = 0;
		for (std::size_t i = 0; i < with_fma[f].size(); i++) {
			if (with_fma[f][i] != without_fma[f][i]) {
				differing++;
			}
			if (without_fma[f][i] != again[f][i]) {
				unstable++;
			}
		}
		std::printf("%-20s %d of %zu inputs differ from the FMA3 path, %d unstable  %s\n", Names[f], differing,
			with_fma[f].size(), unstable, unstable == 0 ? "ok" : "FAILED");
		if (unstable != 0) {
			failures++;
		}
	}
	return(failures == 0 ? 0 : 1);
#else
	std::printf("32-bit build: no FMA3 switch to compare\n");
	return(0);
#endif
}
