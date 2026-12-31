/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "gpudepth.h"

#include <cstdio>
#include <cstring>
#include <limits>

namespace {

using namespace GpuDepth;

int Failures = 0;

void Check(bool ok, char const * message)
{
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", message);
		++Failures;
	}
}


template<typename T>
void Put(std::vector<uint8_t> & dst, size_t pos, T value)
{
	std::memcpy(dst.data() + pos, &value, sizeof(value));
}


void Test_Pack()
{
	std::vector<uint8_t> header{'D', 'E', 'P', 'M', 1, 0, 0, 0, 1, 0, 0, 0, 56, 0, 0, 0};
	Header h;
	Check(!Parse_Header(header, 111, h), "truncated index");
	header[0] = 'M';
	Check(!Parse_Header(header, 112, h), "wrong magic");
	header[0] = 'D';
	header[4] = 2;
	Check(!Parse_Header(header, 112, h), "wrong version");
	header[4] = 1;
	Check(Parse_Header(header, 112, h) && h.Count == 1 && h.IndexOffset == 56, "v1 header");
	std::vector<uint8_t> idx(56);
	std::memcpy(idx.data(), "TEST.SHP", 8);
	idx[32] = 16;
	idx[36] = idx[40] = 40;
	idx[44] = 6;
	idx[46] = 8;
	idx[48] = 2;
	idx[50] = 4;
	idx[52] = 3;
	std::vector<Entry> entries;
	idx[51] = 1;
	Check(!Parse_Index(h, idx, entries), "unknown codec");
	idx[51] = 0;
	idx[32] = 17;
	Check(!Parse_Index(h, idx, entries), "block overlaps index");
	idx[32] = 16;
	Check(Parse_Index(h, idx, entries) && entries.size() == 1, "v1 index");
	if (entries.empty()) return;
	auto const & e = entries.front();
	Check(e.Name == "TEST.SHP" && e.Flags == 3 && e.Category == 4 && e.Frames == 2, "entry fields");

	std::vector<uint8_t> data(40);
	data[16] = 4;
	data[18] = 7;
	data[20] = 2;
	data[22] = 1;
	Put(data, 24, 1.25f);
	Put(data, 28, 8.75f);
	data[32] = 133;
	data[33] = 42;
	data[34] = 21;
	data[35] = 17;
	Block block;
	Frame f;
	std::vector<uint8_t> rows;
	Check(Decode_Block(e, data, block), "stored multi-frame record");
	Check(!Decode_Frame(block, 0, f, rows) && !Decode_Frame(block, -1, f, rows)
		&& !Decode_Frame(block, 2, f, rows), "empty and invalid frames have no depth");
	Check(Decode_Frame(block, 1, f, rows) && f.X == 4 && f.Y == 7 && f.W == 2 && f.H == 1
		&& f.NearZ == 1.25f && f.FarZ == 8.75f && rows == std::vector<uint8_t>{133, 0}, "edge crop with transparent gap");
	data[16] = 5;
	Check(!Decode_Block(e, data, block), "out-of-canvas crop");
	data[16] = 4;
	data[17] = 255;
	Check(!Decode_Block(e, data, block), "negative origin");
	data[17] = 0;
	Put(data, 28, std::numeric_limits<float>::infinity());
	Check(!Decode_Block(e, data, block), "invalid camera range");
	Put(data, 28, 8.75f);
	data[20] = 1;
	Check(!Decode_Block(e, data, block), "trailing pixels");
	data.pop_back();
	Check(!Decode_Block(e, data, block), "truncated payload");
}


void Test_Compression()
{
	// RtlCompressBuffer fixtures for a 16x16 frame filled with (128, 0, 0, 0).
	std::vector<uint8_t> lznt{19, 176, 10, 0, 0, 0, 16, 0, 16, 0, 0, 128, 63, 25, 0, 64, 64, 128, 1, 72, 248, 27};
	std::vector<uint8_t> huff(269);
	huff[0] = 2;
	huff[8] = huff[32] = huff[128] = huff[136] = huff[144] = 4;
	huff[31] = 64;
	huff[64] = 3;
	huff[151] = huff[152] = 48;
	uint8_t tail[] = {174, 0, 191, 2, 68, 113, 0, 205, 0, 0, 255, 248, 3};
	std::memcpy(huff.data() + 256, tail, sizeof(tail));
	for (auto const * blob : {&lznt, &huff}) {
		Entry e;
		e.Packed = uint32_t(blob->size());
		e.Raw = 1040;
		e.Codec = blob == &lznt ? 2 : 4;
		e.CanvasW = e.CanvasH = 16;
		e.Frames = 1;
		Block block;
		Frame f;
		std::vector<uint8_t> rows;
		Check(Decode_Block(e, *blob, block) && Decode_Frame(block, 0, f, rows)
			&& rows == std::vector<uint8_t>(256, 128), e.Codec == 2 ? "LZNT1" : "XPRESS_HUFF");
		++e.Raw;
		Check(!Decode_Block(e, *blob, block), "incorrect decompressed length");
	}
}


void Test_Shelf()
{
	Shelf s;
	uint16_t x, y;
	Check(!s.Place(0, 1, x, y) && !s.Place(ATLAS_SIZE + 1, 1, x, y), "invalid sizes");
	Check(s.Place(3, 16, x, y) && x == 0 && y == 0, "first rectangle");
	Check(s.Place(ATLAS_SIZE - 3, 2, x, y) && x == 3 && y == 0, "exact row fit");
	Check(!s.Place(1, ATLAS_SIZE, x, y), "failed wrap leaves shelf intact");
	Check(s.Place(ATLAS_SIZE, ATLAS_SIZE - 16, x, y) && x == 0 && y == 16, "exact vertical fit");
	Check(!s.Place(1, 1, x, y), "atlas full");
	Shelf mixed;
	Check(mixed.Place(25, 10, x, y) && mixed.Place(100, 350, x, y) && y == 16
		&& mixed.Place(12, 16, x, y) && x == 25 && y == 0, "reuse short shelf after landmark");
}

} // namespace


int main()
{
	Test_Pack();
	Test_Compression();
	Test_Shelf();
	return Failures != 0;
}
