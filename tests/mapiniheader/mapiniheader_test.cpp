/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "mapiniheader.h"

#include <cstdio>
#include <string>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}

int main()
{
	// 1. Metadata before AND after bulk sections (especially [Digest] at EOF).
	{
		std::string const input =
			"[Basic]\r\n"
			"Name=Test Map\r\n"
			"[Preview]\r\n"
			"Size=0,0,100,100\r\n"
			"[PreviewPack]\r\n"
			"1=AAAA\r\n"
			"2=BBBB\r\n"
			"[IsoMapPack5]\r\n"
			"1=ZZZZ\r\n"
			"[OverlayPack]\r\n"
			"1=YYYY\r\n"
			"[OverlayDataPack]\r\n"
			"1=XXXX\r\n"
			"[Waypoints]\r\n"
			"0=1020\r\n"
			"[Digest]\r\n"
			"1=ABCDEF\r\n";

		std::string const no_preview = MapIniHeader::Strip_Bulk_Sections(input, false);
		Check(no_preview.find("[Basic]") != std::string::npos
			&& no_preview.find("[Preview]\r\n") != std::string::npos
			&& no_preview.find("[Waypoints]") != std::string::npos
			&& no_preview.find("0=1020") != std::string::npos
			&& no_preview.find("[Digest]") != std::string::npos
			&& no_preview.find("1=ABCDEF") != std::string::npos,
			"keeps metadata before and after bulk sections when stripping PreviewPack");
		Check(no_preview.find("[PreviewPack]") == std::string::npos
			&& no_preview.find("1=AAAA") == std::string::npos
			&& no_preview.find("[IsoMapPack5]") == std::string::npos
			&& no_preview.find("[OverlayPack]") == std::string::npos
			&& no_preview.find("[OverlayDataPack]") == std::string::npos
			&& no_preview.find("1=ZZZZ") == std::string::npos,
			"strips IsoMapPack5, OverlayPack, OverlayDataPack, and PreviewPack");

		// 2. keep_preview_pack = true keeps [Preview] and [PreviewPack].
		std::string const with_preview = MapIniHeader::Strip_Bulk_Sections(input, true);
		Check(with_preview.find("[PreviewPack]") != std::string::npos
			&& with_preview.find("1=AAAA") != std::string::npos
			&& with_preview.find("2=BBBB") != std::string::npos
			&& with_preview.find("[Digest]") != std::string::npos,
			"keep_preview_pack=true retains PreviewPack and trailing Digest");
		Check(with_preview.find("[IsoMapPack5]") == std::string::npos
			&& with_preview.find("[OverlayPack]") == std::string::npos
			&& with_preview.find("[OverlayDataPack]") == std::string::npos,
			"keep_preview_pack=true still strips map and overlay packs");
	}

	// 3. Case-insensitive matching, leading whitespace, trailing comments, MapPack & IsoMapPack prefix.
	{
		std::string const input =
			"  \t[isomappack5] ; comment\n"
			"1=SKIP\n"
			"[OVERLAYPACK]\n"
			"1=SKIP2\n"
			"\t[MapPack]\n"
			"1=SKIP3\n"
			"[IsoMapPack99]\n"
			"1=SKIP4\n"
			"  [Weather]\n"
			"Environment=Rain\n";
		std::string const out = MapIniHeader::Strip_Bulk_Sections(input, false);
		Check(out == "  [Weather]\nEnvironment=Rain\n",
			"handles case-insensitivity, leading whitespace, and header comments");
	}

	// 4. Chunk boundary splitting mid-header, mid-CRLF, and long lines (>1000 chars).
	{
		std::string const long_skip(2048, 'Q');
		std::string const long_keep(1500, 'K');
		std::string const input =
			"[Basic]\r\n"
			"Long=" + long_keep + "\r\n"
			"[IsoMapPack5]\r\n"
			"1=" + long_skip + "\r\n"
			"[Digest]\r\n"
			"1=END";
		std::string const whole = MapIniHeader::Strip_Bulk_Sections(input, false);
		bool all_same = true;
		for (std::size_t chunk : { std::size_t(1), std::size_t(3), std::size_t(7), std::size_t(19), std::size_t(64) }) {
			if (MapIniHeader::Strip_Bulk_Sections(input, false, chunk) != whole) {
				all_same = false;
			}
		}
		Check(all_same && whole.find(long_keep) != std::string::npos
			&& whole.find("QQQQ") == std::string::npos
			&& whole.ends_with("[Digest]\r\n1=END"),
			"chunk boundaries and long lines produce identical output without trailing LF");
	}

	// 5. Empty input and no trailing newline.
	{
		Check(MapIniHeader::Strip_Bulk_Sections("", false).empty(), "empty input returns empty string");
		Check(MapIniHeader::Strip_Bulk_Sections("[Basic]\nName=NoLF", false) == "[Basic]\nName=NoLF",
			"preserves content with no trailing newline");
		Check(MapIniHeader::Strip_Bulk_Sections("[IsoMapPack5]\n1=EOF", false).empty(),
			"strips trailing bulk section with no trailing newline");
	}

	// 6. Brackets inside values must not end a skipped section.
	{
		std::string const input =
			"[IsoMapPack5]\n"
			"1=[NotASection]\n"
			"[Basic]\n"
			"Name=After\n";
		std::string const out = MapIniHeader::Strip_Bulk_Sections(input, false);
		Check(out == "[Basic]\nName=After\n", "brackets inside skipped value do not fake a section");
	}

	// 7. Leading whitespace-only line at start of kept section stays intact; inside skipped section is dropped.
	{
		std::string const input =
			"[Basic]\n"
			"   \n"
			"Name=A\n"
			"[IsoMapPack5]\n"
			"   \n"
			"1=SKIP\n"
			"[Map]\n"
			"Theater=SNOW\n";
		std::string const out = MapIniHeader::Strip_Bulk_Sections(input, false);
		Check(out == "[Basic]\n   \nName=A\n[Map]\nTheater=SNOW\n",
			"drops whitespace-only lines inside bulk sections and keeps them outside");
	}

	// 8. Overlong header comments (>512 bytes) and leading whitespace (>512 spaces) still parse as valid headers.
	{
		std::string const long_comment(600, 'C');
		std::string const long_spaces(600, ' ');
		std::string const input =
			"[IsoMapPack5] ; " + long_comment + "\n"
			"1=SKIP_ME\n"
			"[Digest] ; " + long_comment + "\n"
			"1=KEEP_DIGEST\n"
			"[OverlayPack]\n"
			"1=SKIP_TOO\n"
			+ long_spaces + "[Waypoints]\n"
			"0=1234\n";
		std::string const out = MapIniHeader::Strip_Bulk_Sections(input, false);
		Check(out.find("1=SKIP_ME") == std::string::npos
			&& out.find("1=SKIP_TOO") == std::string::npos
			&& out.find("[Digest] ; " + long_comment) != std::string::npos
			&& out.find("1=KEEP_DIGEST") != std::string::npos
			&& out.find("[Waypoints]") != std::string::npos
			&& out.find("0=1234") != std::string::npos,
			"handles >512-byte header comments and leading spaces after bulk sections");
		// Verify identical output with tiny chunk boundaries.
		Check(MapIniHeader::Strip_Bulk_Sections(input, false, 13) == out,
			"overlong headers are chunk-boundary invariant");
	}

	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
