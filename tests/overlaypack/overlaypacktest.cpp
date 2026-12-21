#include "overlaypack.h"

#include <array>
#include <cstdio>
#include <vector>

namespace {

int Failures = 0;

void Check(bool ok, char const * msg)
{
	std::printf("%-72s %s\n", msg, ok ? "ok" : "FAILED");
	if (!ok) {
		Failures++;
	}
}

}

int main()
{
	Check(!OverlayPack::Is_Extended_Format(4) && OverlayPack::Bytes_Per_Cell(4) == 1, "format 4 uses 1 byte per cell");
	Check(OverlayPack::Is_Extended_Format(5) && OverlayPack::Bytes_Per_Cell(5) == 2, "format 5 uses 2 bytes per cell");
	Check(OverlayPack::Choose_Write_Format(4, -1) == 4, "empty legacy map writes format 4");
	Check(OverlayPack::Choose_Write_Format(4, 254) == 4, "max legacy index 254 writes format 4");
	Check(OverlayPack::Choose_Write_Format(4, 255) == 5, "index 255 upgrades write format to 5");
	Check(OverlayPack::Choose_Write_Format(5, 10) == 5, "format 5 map keeps format 5");
	Check(OverlayPack::Required_Scratch_Bytes(512u * 512u, 5) > 512u * 512u * 2u, "scratch buffer fits full 512x512 2-byte map");

	bool invalid = false;
	Check(OverlayPack::Encode_Cell_8(-1) == 0xFFu, "legacy empty encodes 0xFF");
	Check(OverlayPack::Encode_Cell_8(255) == 0xFFu, "legacy overflow encodes empty");
	Check(OverlayPack::Encode_Cell_8(42) == 42u, "legacy index encodes verbatim");
	Check(OverlayPack::Decode_Cell_8(0xFFu, 100, invalid) == -1 && !invalid, "legacy 0xFF decodes empty without error");
	Check(OverlayPack::Decode_Cell_8(100, 100, invalid) == -1 && invalid, "legacy OOB flags invalid");
	Check(OverlayPack::Decode_Cell_8(99, 100, invalid) == 99 && !invalid, "legacy max valid decodes");

	uint8_t le[2] = {};
	OverlayPack::Encode_Cell_16(-1, le);
	Check(le[0] == 0xFFu && le[1] == 0xFFu, "extended empty encodes 0xFFFF");
	Check(OverlayPack::Decode_Cell_16(le, 65535, invalid) == -1 && !invalid, "extended 0xFFFF decodes empty without error");
	OverlayPack::Encode_Cell_16(256, le);
	Check(le[0] == 0x00u && le[1] == 0x01u, "index 256 encodes little-endian");
	Check(OverlayPack::Decode_Cell_16(le, 1000, invalid) == 256 && !invalid, "index 256 decodes accurately");
	OverlayPack::Encode_Cell_16(65534, le);
	Check(OverlayPack::Decode_Cell_16(le, 65535, invalid) == 65534 && !invalid, "index 65534 round-trips");
	OverlayPack::Encode_Cell_16(65535, le);
	Check(le[0] == 0xFFu && le[1] == 0xFFu, "65535 reserved as empty sentinel");
	OverlayPack::Encode_Cell_16(500, le);
	Check(OverlayPack::Decode_Cell_16(le, 400, invalid) == -1 && invalid, "extended OOB flags invalid");

	std::array<int, 6> const grid8 = {-1, 0, 12, 254, 1, -1};
	std::vector<uint8_t> bytes8(6, 0);
	std::array<int, 6> out8{};
	Check(OverlayPack::Encode_Grid(grid8.data(), grid8.size(), 4, bytes8.data(), bytes8.size()) == 6, "8-bit grid encodes 6 bytes");
	auto r8 = OverlayPack::Decode_Grid(bytes8.data(), bytes8.size(), grid8.size(), 4, 255, out8.data());
	Check(!r8.Truncated && r8.InvalidCount == 0 && r8.PlacedCount == 4 && out8 == grid8, "8-bit grid round-trips");

	std::array<int, 6> const grid16 = {-1, 0, 255, 256, 65534, -1};
	std::vector<uint8_t> bytes16(12, 0);
	std::array<int, 6> out16{};
	Check(OverlayPack::Encode_Grid(grid16.data(), grid16.size(), 5, bytes16.data(), bytes16.size()) == 12, "16-bit grid encodes 12 bytes");
	auto r16 = OverlayPack::Decode_Grid(bytes16.data(), bytes16.size(), grid16.size(), 5, 65535, out16.data());
	Check(!r16.Truncated && r16.InvalidCount == 0 && r16.PlacedCount == 4 && out16 == grid16, "16-bit grid round-trips with >255 indices");

	auto trunc16 = OverlayPack::Decode_Grid(bytes16.data(), 5, grid16.size(), 5, 65535, out16.data());
	Check(trunc16.Truncated && out16[3] == -1, "truncated 16-bit stream refused cleanly");
	auto trunc8 = OverlayPack::Decode_Grid(bytes8.data(), 3, grid8.size(), 4, 255, out8.data());
	Check(trunc8.Truncated && out8[3] == -1, "truncated 8-bit stream refused cleanly");

	std::printf("\n%s (%d failures)\n", Failures == 0 ? "PASSED" : "FAILED", Failures);
	return(Failures == 0 ? 0 : 1);
}
