#pragma once

#include "cell.h"
#include "isotype.h"
#include "isotype.hh"
#include "map.h"

#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

extern char const IceSetLut[];		// MapClass::Smoothen_Ice_Edge.

namespace IcePictures {

inline int Base(int tile)
{
	for (auto first : { IsometricTileTypeClass::Ice1Set, IsometricTileTypeClass::Ice2Set, IsometricTileTypeClass::Ice3Set }) {
		if (first >= 0 && tile >= first && tile < first + ICE_COUNT) {
			return int(first);
		}
	}
	return -1;
}


// On maps assembled from pieces, the water-side tile can face away from the ice now beside it.
// Keep the authored corners unless an edge of solid ice has no matching lip. Never edit the map.
inline int Picture(Cell const & at, int tile, int base)
{
	int const frame = tile - base;
	if (frame < ICE_EDGE) {
		return tile;
	}
	static constexpr int DX[] = { 1, 1, 1, 0, -1, -1, -1, 0 };
	static constexpr int DY[] = { -1, 0, 1, 1, 1, 0, -1, -1 };
	static constexpr int SIDES = MASK_FACINGF_W | MASK_FACINGF_S | MASK_FACINGF_E | MASK_FACINGF_N;
	static auto const faces = [] {
		std::array<int, ICE_COUNT> out = {};
		for (int i = 0; i < 256; ++i) {
			if (IceSetLut[i] > 0) {
				out[ICE_CRACKED + IceSetLut[i]] = i & SIDES;
			}
		}
		out[2 * ICE_CRACKED - 1] = SIDES;
		return out;
	}();
	int mask = 0;
	for (int i = 0; i < 8; ++i) {
		Cell const q(at.X + DX[i], at.Y + DY[i]);
		if (Map.Is_Valid(q)) {
			int const other = int(Map[q].ITType);
			int const start = Base(other);
			if (start >= 0 && other < start + ICE_EDGE) {
				mask |= 1 << i;
			}
		}
	}
	if ((mask & SIDES & ~faces[frame]) == 0) {
		return tile;
	}
	int const shape = IceSetLut[mask];
	return base + ICE_CRACKED + ((shape > 0) ? shape : ICE_CRACKED - 1);
}


struct Change {
	int From;
	int To;
	double Start;
	double Seconds;
	float Share;
};


struct History {
	std::vector<int16_t> Tiles;
	std::unordered_map<size_t, Change> Changes;

	void Reset(size_t count)
	{
		Tiles.assign(count, -1);
		Changes.clear();
	}

	void Scan(size_t i, Cell const & cell, double now, bool initial)
	{
		int const tile = Map.Is_Valid(cell) ? int(Map[cell].ITType) : -1;
		int const base = Base(tile);
		int const old = Tiles[i];
		int const shown = base < 0 ? -1 : Picture(cell, tile, base);
		if (shown == old) {
			return;
		}
		Tiles[i] = int16_t(shown);
		if (initial || shown < 0 || old < 0) {
			Changes.erase(i);
			return;
		}
		int const before = old - Base(old);
		int const after = shown - base;
		// Newly solid ice has its own five-second freeze. Keep the old lip while it closes.
		double const span = (after < ICE_EDGE && before >= ICE_EDGE) ? 5.0
			: (before == ICE_CRACKED && after < ICE_CRACKED) ? 0.8
			: (before >= ICE_EDGE && after >= ICE_EDGE) ? 0.45 : 0.22;
		Changes[i] = { old, shown, now, span, 0.0f };
	}

	template<class Blend>
	void Step(double now, Blend blend)
	{
		for (auto it = Changes.begin(); it != Changes.end();) {
			Change & c = it->second;
			float const t = float((now - c.Start) / c.Seconds);
			bool const done = t < 0.0f || t >= 1.0f;
			c.Share = done ? 1.0f : t * t * (3.0f - 2.0f * t);
			blend(it->first, c);
			if (done) {
				it = Changes.erase(it);
			} else {
				++it;
			}
		}
	}
};

} // namespace IcePictures
