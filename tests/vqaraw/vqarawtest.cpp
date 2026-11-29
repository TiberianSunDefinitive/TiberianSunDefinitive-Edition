/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks the raw frame path of colour mode 4 movies against the delta decoders in
// vqalib/unvq.cpp: the same stream and previous frame must give byte-identical frames both
// ways. Also holds the stream expander and the checked LCW decoder to their failure contracts
// with guard bands around every output, and checks the 16 bit colour table. Needs no game data.

#include <cstdio>
#include <cstring>
#include <vector>

#include "vqalib/unvq.h"
#include "_vqa.h"
#include "dsurface.h"
#include "lcw.h"
#include "unvqtblc.h"
#include "vqaraw.h"

namespace {

unsigned int Seed = 1;
int Failures = 0;
int Checks = 0;

unsigned int Next_Random(void)
{
	Seed = Seed * 1103515245u + 12345u;
	return(Seed >> 8);
}

void Check(bool ok, char const * what)
{
	Checks++;
	if (!ok) {
		Failures++;
		std::printf("FAILED %s\n", what);
	}
}

struct Stream {
	std::vector<unsigned char> Bytes;

	void Word(unsigned int v)
	{
		Bytes.push_back((unsigned char)(v & 0xFF));
		Bytes.push_back((unsigned char)(v >> 8));
	}
	void Byte(unsigned int v) { Bytes.push_back((unsigned char)v); }
};

/// <summary>
/// Builds a valid stream that uses every command, never crossing a block row.
/// </summary>
void Build_Stream(Stream & s, int bpr, int rows, unsigned int entries)
{
	s.Bytes.clear();

	for (int row = 0; row < rows; row++) {
		int col = 0;

		while (col < bpr) {
			int const room = bpr - col;
			unsigned int const pick = Next_Random() % 8;

			if (pick == 0) {
				int n = (int)(Next_Random() % (unsigned)(room < 255 ? room + 1 : 256));
				s.Word((unsigned)n);
				col += n;
			} else if (pick == 1 && room >= 2) {
				int k = (int)(Next_Random() % 32);
				int n = k * 2 + 2;
				if (n > room) {
					k = (room - 2) / 2;
					n = k * 2 + 2;
				}
				s.Word(0x2000 | ((unsigned)k << 8) | (Next_Random() % 256 % entries));
				col += n;
			} else if (pick == 2 && room >= 3) {
				int k = (int)(Next_Random() % 32);
				int n = k * 2 + 2;
				if (n + 1 > room) {
					k = (room - 3) / 2;
					n = k * 2 + 2;
				}
				s.Word(0x4000 | ((unsigned)k << 8) | (Next_Random() % 256 % entries));
				for (int i = 0; i < n; i++) {
					s.Byte(Next_Random() % 256 % entries);
				}
				col += n + 1;
			} else if (pick == 3) {
				s.Word(0x6000 | (Next_Random() % entries));
				col += 1;
			} else if (pick == 4) {
				s.Word(0x8000 | (Next_Random() % entries));
				col += 1;
			} else if (pick == 5 || pick == 6) {
				int const n = (int)(Next_Random() % (unsigned)(room < 255 ? room + 1 : 256));
				s.Word((pick == 5 ? 0xA000u : 0xC000u) | (Next_Random() % entries));
				s.Byte((unsigned)n);
				col += n;
			} else if (pick == 7) {
				s.Word(0xE000 | (Next_Random() & 0x1FFF));
			}
		}
	}

	for (int i = 0; i < 16; i++) {
		s.Byte(0);
	}
}

typedef void (__cdecl * DecodeFunc)(uint8_t *, uint8_t *, uint8_t *, size_t, size_t, size_t);

void Frame_Parity(int block_h, DecodeFunc decode)
{
	int const bw = 4;
	int const bh = block_h;

	for (int trial = 0; trial < 300; trial++) {
		int const bpr = 1 + (int)(Next_Random() % 40);
		int const rows = 1 + (int)(Next_Random() % 12);
		unsigned int const entries = 1 + Next_Random() % 600;
		int const width = bpr * bw;
		int const height = rows * bh;

		std::vector<uint16_t> codebook((size_t)entries * bw * bh);
		for (uint16_t & w : codebook) {
			unsigned int const r = Next_Random();
			w = (r % 7 == 0) ? VQA_RAW_KEY_PIXEL : (uint16_t)(r >> 3);
		}

		std::vector<uint16_t> previous((size_t)width * height);
		for (uint16_t & w : previous) {
			w = (uint16_t)(Next_Random() >> 2);
		}

		Stream s;
		Build_Stream(s, bpr, rows, entries);

		std::vector<uint16_t> entry((size_t)bpr * rows);
		std::vector<uint8_t> masked((size_t)bpr * rows);
		bool const ok = Vqa_Rsd_Expand(s.Bytes.data(), s.Bytes.size(), bpr, rows, entries, entry.data(), masked.data());
		Check(ok, "valid stream expands");
		if (!ok) {
			continue;
		}

		std::vector<uint16_t> legacy = previous;
		decode((uint8_t *)codebook.data(), s.Bytes.data(), (uint8_t *)legacy.data(), (size_t)bpr, (size_t)rows, (size_t)width);

		std::vector<uint16_t> raw = previous;
		Vqa_Raw_Apply_555(raw.data(), width, codebook.data(), bw, bh, bpr, rows, entry.data(), masked.data());

		Check(std::memcmp(legacy.data(), raw.data(), raw.size() * 2) == 0, "legacy and raw frames match");
	}
}

void Malformed_Streams(void)
{
	int const bpr = 10;
	int const rows = 3;
	size_t const total = (size_t)bpr * rows;
	uint16_t const GUARD = 0xBEEF;

	for (int trial = 0; trial < 20000; trial++) {
		Stream s;
		if (trial % 2 == 0) {
			Build_Stream(s, bpr, rows, 50);
		} else {
			size_t n = Next_Random() % 80;
			for (size_t i = 0; i < n; i++) {
				s.Byte(Next_Random());
			}
		}

		// Truncate, or damage a byte, before expanding from an exactly sized copy.
		if (!s.Bytes.empty() && trial % 3 == 0) {
			s.Bytes.resize(Next_Random() % s.Bytes.size());
		} else if (!s.Bytes.empty() && trial % 3 == 1) {
			s.Bytes[Next_Random() % s.Bytes.size()] = (unsigned char)Next_Random();
		}

		std::vector<unsigned char> exact(s.Bytes.begin(), s.Bytes.end());
		std::vector<uint16_t> entry(total + 16, GUARD);
		std::vector<uint8_t> masked(total + 16, 0xA5);

		bool const ok = Vqa_Rsd_Expand(exact.empty() ? (unsigned char const *)"" : exact.data(), exact.size(), bpr, rows, 50, entry.data(), masked.data());

		bool guard = true;
		for (size_t i = total; i < total + 16; i++) {
			guard = guard && entry[i] == GUARD && masked[i] == 0xA5;
		}
		Check(guard, "expander writes inside its outputs");

		if (ok) {
			bool inrange = true;
			for (size_t i = 0; i < total; i++) {
				inrange = inrange && (entry[i] == VQA_RAW_KEEP || entry[i] < 50);
			}
			Check(inrange, "accepted entries exist");
		}
	}

	// Named cases.
	{
		unsigned char const run_past_row[] = { 0x2A, 0x20 + 0x1F, 0, 0 };	// run of 64 blocks.
		uint16_t e[30];
		Check(!Vqa_Rsd_Expand(run_past_row, sizeof(run_past_row), 10, 3, 256, e, nullptr), "run past row refused");

		unsigned char const bad_entry[] = { 0x05, 0x60 };	// 0x6005 solid block.
		Check(!Vqa_Rsd_Expand(bad_entry, sizeof(bad_entry), 10, 3, 5, e, nullptr), "entry past codebook refused");

		unsigned char const cut[] = { 0x00, 0xA0, 0x04 };	// 0xA000 run of 4, then nothing.
		Check(!Vqa_Rsd_Expand(cut, sizeof(cut), 10, 3, 5, e, nullptr), "short stream refused");

		unsigned char const cut2[] = { 0x00, 0xA0 };		// 0xA000 without its count.
		Check(!Vqa_Rsd_Expand(cut2, sizeof(cut2), 10, 3, 5, e, nullptr), "missing run byte refused");
	}
}

void Fill_Random(std::vector<unsigned char> & v, unsigned int n)
{
	v.resize(n);
	for (unsigned char & b : v) {
		b = (unsigned char)Next_Random();
	}
}

void Checked_Lcw(void)
{
	// Round trip through the compressor.
	for (int trial = 0; trial < 50; trial++) {
		std::vector<unsigned char> data;
		Fill_Random(data, 1 + Next_Random() % 5000);
		for (size_t i = 8; i < data.size(); i++) {
			if (trial % 2 == 0 && (Next_Random() % 4) != 0) {
				data[i] = data[i - 1 - (Next_Random() % 8)];
			}
		}

		std::vector<unsigned char> packed(LCW_Comp_Bound((int)data.size()));
		int const packed_size = LCW_Comp(data.data(), packed.data(), (int)data.size());

		std::vector<unsigned char> out(data.size() + 32, 0xA5);
		unsigned long written = 0;
		bool const ok = LCW_Uncomp_Checked(packed.data(), (unsigned long)packed_size, out.data(), (unsigned long)data.size(), &written);
		Check(ok && written == data.size() && std::memcmp(out.data(), data.data(), data.size()) == 0, "checked LCW round trip");

		// Every truncation must either fail or decode inside the buffer.
		for (int cut = 0; cut < packed_size; cut += 1 + packed_size / 40) {
			std::vector<unsigned char> exact(packed.begin(), packed.begin() + cut);
			std::vector<unsigned char> o2(data.size() + 32, 0xA5);
			unsigned long w2 = 0;
			bool const ok2 = LCW_Uncomp_Checked(exact.empty() ? (unsigned char const *)"" : exact.data(), (unsigned long)cut, o2.data(), (unsigned long)data.size(), &w2);
			bool guard = true;
			for (size_t i = data.size(); i < o2.size(); i++) {
				guard = guard && o2[i] == 0xA5;
			}
			Check(guard && w2 <= data.size(), "truncated LCW stays inside the buffer");
			if (cut < packed_size - 1) {
				Check(!ok2 || w2 == data.size(), "truncated LCW fails unless the buffer filled");
			}
		}
	}

	// Back references before the start of the output.
	{
		unsigned char out[64];
		unsigned long written = 0;
		unsigned char const rel_back[] = { 0x00, 0x00, 0x05, 0x80 };	// short copy from 5 back at position 0.
		Check(!LCW_Uncomp_Checked(rel_back, sizeof(rel_back), out, sizeof(out), &written), "early relative back reference refused");

		unsigned char const abs_far[] = { 0xC3, 0xFF, 0xFF, 0x80 };	// copy from offset 0xFFFF.
		Check(!LCW_Uncomp_Checked(abs_far, sizeof(abs_far), out, sizeof(out), &written), "absolute offset past the buffer refused");

		unsigned char const lit_cut[] = { 0x85, 1, 2 };		// five literals, two present.
		Check(!LCW_Uncomp_Checked(lit_cut, sizeof(lit_cut), out, sizeof(out), &written), "literal run past the source refused");

		unsigned char const good[] = { 0x83, 1, 2, 3, 0x80 };
		Check(LCW_Uncomp_Checked(good, sizeof(good), out, sizeof(out), &written) && written == 3, "plain literals decode");
	}

	// Garbage in, guard bands intact.
	for (int trial = 0; trial < 20000; trial++) {
		std::vector<unsigned char> src;
		Fill_Random(src, 1 + Next_Random() % 60);
		if (trial % 2 == 0) {
			src[0] = 0;
		}
		std::vector<unsigned char> exact(src);
		std::vector<unsigned char> out(100 + 32, 0xA5);
		unsigned long written = 0;
		LCW_Uncomp_Checked(exact.data(), (unsigned long)exact.size(), out.data(), 100, &written);
		bool guard = written <= 100;
		for (size_t i = 100; i < out.size(); i++) {
			guard = guard && out[i] == 0xA5;
		}
		Check(guard, "garbage LCW stays inside the buffer");
	}
}

void Colour_Table(void)
{
	Check(Hicolor_Init_Table(COLORMODE_565), "colour table builds");
	Check(HicolorTable != nullptr, "colour table exists");

	if (HicolorTable != nullptr) {
		Check(HicolorTable[VQA_RAW_KEY_PIXEL] == VQA_RAW_KEY_PIXEL, "key pixel survives translation");

		// 31,31,31 in 555 is 31,62,31 in 565.
		Check(HicolorTable[0x7FFF] == 0xFFDF, "white translates");

		bool high = true;
		for (int i = 0x8001; i < HICOLOR_TABLE_ENTRIES; i++) {
			high = high && HicolorTable[i] == HicolorTable[i & 0x7FFF];
		}
		Check(high, "entries with bit 15 set are defined");
	}
	Hicolor_Clear_Table();

	uint8_t rgba[8];
	uint16_t const words[2] = { 0x7FFF, VQA_RAW_KEY_PIXEL };
	Vqa_Codebook_To_Rgba8(words, 2, rgba);
	Check(rgba[0] == 255 && rgba[1] == 255 && rgba[2] == 255 && rgba[3] == 255, "white widens to 255");
	Check(rgba[7] == 0, "key pixel has alpha 0");
}

}	// namespace


int main(void)
{
	Frame_Parity(4, UnVQ2_C4_4x4);
	Frame_Parity(2, UnVQ2_C4_4x2);
	Malformed_Streams();
	Checked_Lcw();
	Colour_Table();

	std::printf("%-52s %s\n", "VQA raw frames, expander, checked LCW and colour table", Failures == 0 ? "ok" : "FAILED");
	std::printf("checked %d cases, %d failures\n", Checks, Failures);
	return(Failures == 0 ? 0 : 1);
}
