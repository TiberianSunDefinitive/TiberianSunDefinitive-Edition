/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Reads QR modules back as a scanner would, without its error correction.

#include "qrcode.h"

#include <cstdio>
#include <string>
#include <vector>


namespace {

using namespace QRCode;

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}


bool Fixed(int x, int y)
{
	if (x == 6 || y == 6) return(true);
	if ((x < 9 && y < 9) || (x < 9 && y >= MODULES - 8) || (x >= MODULES - 8 && y < 9)) return(true);
	return(x >= 28 && x <= 32 && y >= 28 && y <= 32);
}


bool Masked(int mask, int x, int y)
{
	int const p = x * y;
	bool const table[] = {(x + y) % 2 == 0, y % 2 == 0, x % 3 == 0, (x + y) % 3 == 0, (x / 3 + y / 2) % 2 == 0,
		p % 2 + p % 3 == 0, (p % 2 + p % 3) % 2 == 0, ((x + y) % 2 + p % 3) % 2 == 0};
	return(table[mask]);
}


int Times(int a, int b)
{
	int out = 0;
	for (; b; b >>= 1, a = (a << 1) ^ (a & 0x80 ? 0x11D : 0)) if (b & 1) out ^= a;
	return(out);
}


// Empty when the format bits, a check word or the layout is wrong.
std::string Read(MatrixType const & matrix)
{
	int format = 0;
	for (int i = 0; i < 8; ++i) format |= matrix[8][MODULES - 1 - i] << i;
	for (int i = 8; i < 15; ++i) format |= matrix[MODULES - 15 + i][8] << i;
	format ^= 0x5412;
	int const mask = (format >> 10) & 7;
	int rest = format;
	for (int i = 14; i >= 10; --i) if ((rest >> i) & 1) rest ^= 0x537 << (i - 10);
	if (format >> 13 || rest) return {};

	std::vector<int> words(134);
	size_t at = 0;
	bool up = true;
	for (int right = MODULES - 1; right > 0; right -= 2, up = !up) {
		if (right == 6) --right;
		for (int step = 0; step < MODULES; ++step) {
			int const y = up ? MODULES - 1 - step : step;
			for (int x = right; x >= right - 1; --x) {
				if (Fixed(x, y)) continue;
				int const bit = matrix[y][x] ^ (Masked(mask, x, y) ? 1 : 0);
				if (at < words.size() * 8) words[at / 8] |= bit << (7 - at % 8);
				++at;
			}
		}
	}
	if (at != 134 * 8 + 7) return {};

	std::vector<int> data;
	for (int block = 0; block < 2; ++block) {
		std::vector<int> line;
		for (int i = 0; i < 67; ++i) line.push_back(words[i * 2 + block]);
		for (int root = 0, value = 1; root < 24; ++root, value = Times(value, 2)) {
			int sum = 0;
			for (int const word : line) sum = Times(sum, value) ^ word;
			if (sum) return {};
		}
		data.insert(data.end(), line.begin(), line.begin() + 43);
	}
	if (data[0] >> 4 != 4) return {};
	size_t const length = (data[0] & 15) << 4 | data[1] >> 4;
	if (length > TEXT_MAX) return {};
	std::string out;
	for (size_t i = 0; i < length; ++i) out.push_back(char((data[i + 1] & 15) << 4 | data[i + 2] >> 4));
	return(out);
}


bool Round_Trip(std::string const & text)
{
	auto const matrix = Encode(text);
	return(matrix && Read(*matrix) == text);
}

}


int main(void)
{
	std::string const code = "TSJ2C-0123456789abcdef0123456789abcdef-1a2b3c4d-5e6f7081-1000021-89abcdef01234567";
	Check(code.size() == 81 && Round_Trip(code), "a room code reads back");
	bool all = true;
	for (size_t length = 1; length <= TEXT_MAX; ++length) all = all && Round_Trip(std::string(length, char('A' + length % 26)));
	Check(all, "every length up to the limit reads back");
	Check(Round_Trip("\xFF\x80\x01"), "bytes above 127 read back");
	Check(!Encode("") && !Encode(std::string(TEXT_MAX + 1, 'a')), "empty and long texts are refused");

	int const size = 280;
	auto const matrix = Encode(code);
	auto const pixels = Draw(code, size);
	Check(matrix && pixels.size() == size_t(size) * size, "the picture has the asked size");
	if (matrix && pixels.size() == size_t(size) * size) {
		int const module = size / (MODULES + MARGIN * 2);
		int const start = (size - module * MODULES) / 2;
		bool same = start >= module * MARGIN;
		for (int y = 0; y < size; ++y) {
			for (int x = 0; x < size; ++x) {
				int const column = x < start ? -1 : (x - start) / module;
				int const row = y < start ? -1 : (y - start) / module;
				bool const inside = column >= 0 && row >= 0 && column < MODULES && row < MODULES;
				uint32_t const want = inside && (*matrix)[row][column] ? 0xFF000000u : 0xFFFFFFFFu;
				same = same && pixels[size_t(y) * size + x] == want;
			}
		}
		Check(same, "every pixel matches its module and the margin is clear");
	}
	Check(Draw(code, MODULES).empty() && Draw("", size).empty(), "a small size or empty text gives no picture");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
