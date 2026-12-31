/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "qrcode.h"

#include <algorithm>
#include <cstdlib>

namespace QRCode {

namespace {

constexpr int DATA_WORDS = 86;
constexpr int BLOCK_WORDS = 43;
constexpr int CHECK_WORDS = 24;

using BlockType = std::array<uint8_t, BLOCK_WORDS>;
using CheckType = std::array<uint8_t, CHECK_WORDS>;
using CodewordsType = std::array<uint8_t, DATA_WORDS + CHECK_WORDS * 2>;


uint8_t Multiply(uint8_t a, uint8_t b)
{
	int product = 0;
	for (int bit = 7; bit >= 0; --bit) {
		product = (product << 1) ^ ((product >> 7) * 0x11D);
		product ^= ((b >> bit) & 1) * a;
	}
	return(uint8_t(product));
}


CheckType Check_Words(BlockType const & data)
{
	CheckType generator = {};
	generator.back() = 1;
	uint8_t root = 1;
	for (int i = 0; i < CHECK_WORDS; ++i) {
		for (int j = 0; j < CHECK_WORDS; ++j) {
			generator[j] = Multiply(generator[j], root);
			if (j + 1 < CHECK_WORDS) generator[j] ^= generator[j + 1];
		}
		root = Multiply(root, 2);
	}
	CheckType out = {};
	for (uint8_t const byte : data) {
		uint8_t const factor = byte ^ out[0];
		std::rotate(out.begin(), out.begin() + 1, out.end());
		out.back() = 0;
		for (int j = 0; j < CHECK_WORDS; ++j) out[j] ^= Multiply(generator[j], factor);
	}
	return(out);
}


CodewordsType Codewords(std::string_view text)
{
	std::array<uint8_t, DATA_WORDS> data = {};
	// Byte mode, an eight-bit length, the text, then a four-bit end mark.
	data[0] = uint8_t(0x40 | (text.size() >> 4));
	data[1] = uint8_t(text.size() << 4);
	for (size_t i = 0; i < text.size(); ++i) {
		uint8_t const byte = uint8_t(text[i]);
		data[i + 1] |= byte >> 4;
		data[i + 2] = uint8_t(byte << 4);
	}
	bool odd = false;
	for (size_t i = text.size() + 2; i < data.size(); ++i, odd = !odd) data[i] = odd ? 0x11 : 0xEC;

	CodewordsType out;
	std::array<BlockType, 2> blocks;
	for (int block = 0; block < 2; ++block) {
		std::copy_n(data.begin() + block * BLOCK_WORDS, BLOCK_WORDS, blocks[block].begin());
		auto const check = Check_Words(blocks[block]);
		for (int i = 0; i < BLOCK_WORDS; ++i) out[i * 2 + block] = blocks[block][i];
		for (int i = 0; i < CHECK_WORDS; ++i) out[DATA_WORDS + i * 2 + block] = check[i];
	}
	return(out);
}


bool Mask(int mask, int x, int y)
{
	switch (mask) {
		case 0: return((x + y) % 2 == 0);
		case 1: return(y % 2 == 0);
		case 2: return(x % 3 == 0);
		case 3: return((x + y) % 3 == 0);
		case 4: return((x / 3 + y / 2) % 2 == 0);
		case 5: return(x * y % 2 + x * y % 3 == 0);
		case 6: return((x * y % 2 + x * y % 3) % 2 == 0);
		default: return(((x + y) % 2 + x * y % 3) % 2 == 0);
	}
}


MatrixType Build(CodewordsType const & words, int mask)
{
	MatrixType matrix = {};
	MatrixType fixed = {};
	auto set = [&](int x, int y, bool dark) {
		matrix[y][x] = dark;
		fixed[y][x] = 1;
	};
	auto rings = [&](int cx, int cy, int reach, int light, int outer) {
		for (int dy = -reach; dy <= reach; ++dy) {
			for (int dx = -reach; dx <= reach; ++dx) {
				int const x = cx + dx;
				int const y = cy + dy;
				if (x < 0 || y < 0 || x >= MODULES || y >= MODULES) continue;
				int const ring = std::max(std::abs(dx), std::abs(dy));
				set(x, y, ring != light && ring != outer);
			}
		}
	};
	for (int i = 0; i < MODULES; ++i) {
		set(6, i, i % 2 == 0);
		set(i, 6, i % 2 == 0);
	}
	rings(3, 3, 4, 2, 4);
	rings(MODULES - 4, 3, 4, 2, 4);
	rings(3, MODULES - 4, 4, 2, 4);
	rings(30, 30, 2, 1, -1);

	int remainder = mask;
	for (int i = 0; i < 10; ++i) remainder = (remainder << 1) ^ ((remainder >> 9) * 0x537);
	int const format = ((mask << 10) | remainder) ^ 0x5412;
	auto bit = [&](int i) {return(((format >> i) & 1) != 0);};
	for (int i = 0; i < 6; ++i) set(8, i, bit(i));
	set(8, 7, bit(6));
	set(8, 8, bit(7));
	set(7, 8, bit(8));
	for (int i = 9; i < 15; ++i) set(14 - i, 8, bit(i));
	for (int i = 0; i < 8; ++i) set(MODULES - 1 - i, 8, bit(i));
	for (int i = 8; i < 15; ++i) set(8, MODULES - 15 + i, bit(i));
	set(8, MODULES - 8, true);

	size_t at = 0;
	for (int right = MODULES - 1; right >= 1; right -= 2) {
		if (right == 6) right = 5;
		for (int step = 0; step < MODULES; ++step) {
			int const y = ((right + 1) & 2) == 0 ? MODULES - 1 - step : step;
			for (int x = right; x > right - 2; --x) {
				if (fixed[y][x]) continue;
				bool const dark = at < words.size() * 8 && ((words[at >> 3] >> (7 - (at & 7))) & 1);
				++at;
				matrix[y][x] = dark != Mask(mask, x, y);
			}
		}
	}
	return(matrix);
}


int Penalty(MatrixType const & matrix)
{
	int score = 0;
	int dark = 0;
	for (int axis = 0; axis < 2; ++axis) {
		auto at = [&](int line, int i) -> int {return(axis ? matrix[i][line] : matrix[line][i]);};
		for (int line = 0; line < MODULES; ++line) {
			int run = 1;
			unsigned window = 0;
			for (int i = 0; i < MODULES; ++i) {
				if (i > 0 && at(line, i) == at(line, i - 1)) ++run;
				else run = 1;
				if (run == 5) score += 3;
				else if (run > 5) ++score;
				window = ((window << 1) | at(line, i)) & 0x7FF;
				if (i >= 10 && (window == 0x5D0 || window == 0x05D)) score += 40;
				if (axis == 0) dark += at(line, i);
			}
		}
	}
	for (int y = 0; y + 1 < MODULES; ++y) {
		for (int x = 0; x + 1 < MODULES; ++x) {
			int const sum = matrix[y][x] + matrix[y][x + 1] + matrix[y + 1][x] + matrix[y + 1][x + 1];
			if (sum == 0 || sum == 4) score += 3;
		}
	}
	constexpr int AREA = MODULES * MODULES;
	return(score + std::abs(dark * 20 - AREA * 10) / AREA * 10);
}

}


std::optional<MatrixType> Encode(std::string_view text)
{
	if (text.empty() || text.size() > TEXT_MAX) return(std::nullopt);
	auto const words = Codewords(text);
	MatrixType best = Build(words, 0);
	int lowest = Penalty(best);
	for (int mask = 1; mask < 8; ++mask) {
		auto const matrix = Build(words, mask);
		int const score = Penalty(matrix);
		if (score < lowest) {
			lowest = score;
			best = matrix;
		}
	}
	return(best);
}


std::vector<uint32_t> Draw(std::string_view text, int size)
{
	int const module = size / (MODULES + MARGIN * 2);
	auto const matrix = Encode(text);
	if (!matrix || module <= 0) return {};

	// Whole-pixel modules stay sharp. The remainder widens the margin.
	std::vector<uint32_t> pixels(size_t(size) * size, 0xFFFFFFFFu);
	int const start = (size - module * MODULES) / 2;
	for (int y = 0; y < module * MODULES; ++y) {
		for (int x = 0; x < module * MODULES; ++x) {
			if ((*matrix)[y / module][x / module]) pixels[size_t(start + y) * size + start + x] = 0xFF000000u;
		}
	}
	return(pixels);
}

}
