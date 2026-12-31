#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace LakeIce {

// A texel in the third square of s_sheetNoise. The surface and the fine ice grain are
// sampled between cells. The centre identifies the picture that lies over them.
enum Kind : uint8_t { LAND = 0, BANK = 64, FALL = 96, SHORE = 128, INLET = 144, WATER = 192, FOOT = 200, ICE = 255 };

struct Sample {
	uint8_t Cover;
	uint8_t Smooth;
	uint8_t Dry;
	uint8_t Picture;

	bool operator==(Sample const &) const = default;
};
static_assert(sizeof(Sample) == 4);


// Profile groups from the packed Snow bank masks, one byte per subtile.
// Two bits per side, north first and then clockwise. Groups of sides that
// can share a painted edge have the same number wherever they meet.
inline Sample Bank(Kind kind, int piece, int slot, int cover = 0)
{
	static constexpr char const * edges[] = {
		// Shore01
		"41050000", "41050000", "45450440", "4500", "411510150101", "410550100101",
		"41000000", "41000000", "41005000", "41005000", "41005000", "5100",
		"410110500001", "410000501000", "80005000", "80005000", "88885014", "80085014",
		"80085014", "8854", "000880145455", "800050185115", "00082014", "00082014",
		"16452114", "02052454", "22152215", "2215", "020105046014", "044645245454",
		"06450440", "12050100", "41055000", "41055000", "41085014", "51185115",
		"82055014", "82055014", "55452114", "41052014", "000000040000000000000100400000000000500000000000", "000000040000000000000000000100000000000000000000001100000000000000000100005000000000000000",
		// WCliff23
		"000000000000", "0400", "0000", "0000", "0000", "000100000000",
		// W-a-01
		"0102000000001010", "00000000", "0000000000000000", "0201000000002014",
		// W-b-01
		"8000000840000014", "00000000", "0000000000000000", "4000000500000000", "00001000", "00",
		"0000", "00002010", "00000000", "00", "0000", "00000000",
	};
	unsigned sides = 0;
	if (piece >= 0 && size_t(piece) < sizeof(edges) / sizeof(*edges) && slot >= 0 && size_t(slot) < std::strlen(edges[piece]) / 2) {
		auto digit = [](char c) { return c <= '9' ? c - '0' : 10 + c - 'a'; };
		sides = 16 * digit(edges[piece][slot * 2]) + digit(edges[piece][slot * 2 + 1]);
	}
	return { uint8_t(cover), uint8_t(sides / 16), 0, uint8_t(kind + sides % 16) };
}


inline Sample Ice(int frame)
{
	if (frame <= 16) {
		// The low four bits of frame - 1 name the rough sides of a whole piece.
		int const mask = std::max(frame - 1, 0);
		int const sides = (mask & 1) + ((mask >> 1) & 1) + ((mask >> 2) & 1) + ((mask >> 3) & 1);
		return { 255, uint8_t(frame == 16 ? 0 : 255 - 46 * sides), 0, ICE };
	}
	// The interior coverage of the 47 rim silhouettes, in IceSetLut order.
	static constexpr uint8_t rim[] = {
		 85,  85, 146,  85, 155, 146, 195,  85, 146, 155, 195, 146, 195, 195, 230,
		105, 105, 164, 105, 164, 105, 164, 164, 105, 105, 105, 105, 125, 125, 125, 125,
		 29,  29,  29,  29,  56,  56,  56,  56,  73,  73,  73,  73,  56,  56,  96,   0
	};
	return { rim[frame - 17], 0, 0, ICE };
}


inline Sample Mix(Sample a, Sample b, float t)
{
	auto blend = [t](int x, int y) { return uint8_t(x + (y - x) * t + 0.5f); };
	return { blend(a.Cover, b.Cover), blend(a.Smooth, b.Smooth), b.Dry, b.Picture };
}


struct Field {
	std::vector<Sample> Pixels;
	int First = 0;
	int Last = -1;

	void Reset(int side)
	{
		Pixels.assign(size_t(side) * side, { 0, 0, 0, LAND });
		First = 0;
		Last = side - 1;
	}

	void Set(size_t index, int y, Sample pixel)
	{
		if (Pixels[index] != pixel) {
			Pixels[index] = pixel;
			First = std::min(First, y);
			Last = std::max(Last, y);
		}
	}
};

} // namespace LakeIce
