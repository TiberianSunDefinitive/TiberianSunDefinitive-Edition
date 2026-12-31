/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "maptheater.h"
#include "theatertraits.h"
#include "tiledigest.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-88s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


void Put_Word(std::vector<unsigned char> & file, std::size_t at, unsigned int value)
{
	for (int n = 0; n < 4; n++) {
		file[at + n] = static_cast<unsigned char>(value >> (n * 8));
	}
}


// A tile of 2 x 2 cells with its second cell left out, and four bytes of picture behind each record.
std::vector<unsigned char> Tile_File()
{
	std::size_t const record_size = 52 + 4;
	std::size_t const first = TileDigest::OFFSETS + 4 * 4;
	std::vector<unsigned char> file(first + 3 * record_size, 0);
	Put_Word(file, 0, 2);
	Put_Word(file, 4, 2);
	Put_Word(file, 8, 48);
	Put_Word(file, 12, 24);
	int const records[] = {0, -1, 1, 2};
	for (int cell = 0; cell < 4; cell++) {
		if (records[cell] < 0) continue;
		std::size_t const at = first + records[cell] * record_size;
		Put_Word(file, TileDigest::OFFSETS + cell * 4, static_cast<unsigned int>(at));
		file[at + TileDigest::RECORD_HEIGHT] = static_cast<unsigned char>(cell);
		file[at + TileDigest::RECORD_LAND] = 13;
		file[at + TileDigest::RECORD_RAMP] = 0;
	}
	return(file);
}


unsigned int Digest(std::vector<unsigned char> const & file)
{
	return(TileDigest::Fold_Ground(HalfCliff::DIGEST_SEED, file.data(), file.size()));
}


// A game folder without the theater's files: what a map asks for, and when its files count as installed.
void Check_Maps_And_Files()
{
	using namespace MapTheater;
	Check(Value_Of("[Map]\r\nSize=0,0,9,9\r\nTheater=PACIFICNW\r\n", "Map", "Theater") == "PACIFICNW", "a map's theater is read from its text");
	Check(Value_Of("[map]\ntheater = SNOW ; cold\n", "Map", "Theater") == "SNOW", "in any case, with blanks and a comment");
	Check(Value_Of("[Basic]\nTheater=SNOW\n[Map]\nSize=1\n[Other]\nTheater=SNOW\n", "Map", "Theater").empty(), "but not from another section");
	Check(Value_Of("[Map]\nTheater=SNOW\n[Map]\nTheater=TEMPERATE", "Map", "Theater") == "TEMPERATE", "the later of two counts, with or without an end of line");
	Check(Value_Of("", "Map", "Theater").empty() && Value_Of("[Map", "Map", "Theater").empty() && Value_Of("[]\n=\n[Map]\n=x\nTheater", "Map", "Theater").empty(),
		"a damaged file asks for none");
	Check(Biome_Of("[RandomMap]\nSeed=5\nBiome=5\n") == 5 && Biome_Of("[RandomMap]\nSeed=5\n") == -1 && Biome_Of("[RandomMap]\nBiome=wet\n") == -1
		&& Biome_Of("[RandomMap]\nBiome=99999999999999\n") == -1, "a random map's biome is a number or none");

	std::vector<std::string> const files = {"PACIFNW.INI", "PACIFNW.MIX", "ISOPNW.MIX", "PNW.MIX"};
	for (std::size_t missing = 0; missing <= files.size(); missing++) {
		bool const all = Has_All_Files("PACIFNW", "ISOPNW", "PNW", [&](std::string const & file) {
			return(std::find(files.begin(), files.end(), file) != files.end() && (missing == files.size() || file != files[missing]));
		});
		Check(all == (missing == files.size()), "a theater is installed only with all four of its files");
	}
}

}


int main()
{
	Check(Theater_Traits(THEATER_TEMPERATE).Base == THEATER_NONE && Theater_Traits(THEATER_SNOW).Base == THEATER_NONE,
		"the theatres of the original game build on none");
	Check(Theater_Traits(THEATER_PACIFICNW).Base == THEATER_TEMPERATE, "Pacific Northwest builds on Temperate");
	Check(Theater_Traits(THEATER_TOKYO).Base == THEATER_TEMPERATE, "Tokyo builds on Temperate");
	Check(!Theater_Traits(THEATER_TEMPERATE).IsBlueZone && !Theater_Traits(THEATER_SNOW).IsBlueZone
		&& !Theater_Traits(THEATER_PACIFICNW).IsBlueZone && Theater_Traits(THEATER_TOKYO).IsBlueZone,
		"only Tokyo is marked as an active GDI Blue Zone");
	Check(Theater_Traits(THEATER_TOKYO).TibGrowthScale > 0.0f && Theater_Traits(THEATER_TOKYO).TibGrowthScale < 1.0f,
		"Tokyo uses restrained Blue-Zone ground desiccation under Tiberium");
	for (int n = 0; n < THEATER_COUNT; n++) {
		TheaterType const theater = TheaterType(n);
		int steps = 0;
		for (TheaterType at = theater; at != THEATER_NONE && steps <= THEATER_COUNT; at = Theater_Traits(at).Base) {
			steps++;
		}
		Check(steps <= THEATER_COUNT, "the chain of base theatres ends");
		Check(std::strlen(Theater_Traits(theater).UnitPalette) == 11 && std::strstr(Theater_Traits(theater).UnitPalette, ".PAL") != nullptr,
			"a theatre names its unit palette");
		TheaterType const painted_for = Theater_Traits(theater).Base != THEATER_NONE ? Theater_Traits(theater).Base : theater;
		Check(std::strlen(Theater_Traits(theater).ArtPalette) == 10 && std::strcmp(Theater_Traits(theater).ArtPalette, Theater_Traits(painted_for).ArtPalette) == 0,
			"borrowed art keeps the palette of the theatre it comes from");
		Check(std::strlen(Theater_Traits(theater).MarbleSuffix) == 3, "a theatre names the extension of its wire frame tiles");
		Check(Theater_Traits(theater).BuildingLetter == 'T' || Theater_Traits(theater).BuildingLetter == 'A', "a theatre's building art exists");
		Check(Theater_Traits(theater).RadarLight > 0.0f && Theater_Traits(theater).RandomMapLight > 0.0, "a theatre is not black");
	}
	Check(Theater_Traits(THEATER_SNOW).IsSnow && Theater_Traits(THEATER_SNOW).BuildingLetter == 'A' && Theater_Traits(THEATER_SNOW).RadarLight == 0.8f
		&& Theater_Traits(THEATER_SNOW).RadarHeightLight == 1.1f && Theater_Traits(THEATER_SNOW).RandomMapLight == 0.75, "Snow keeps the values it had");
	Check(!Theater_Traits(THEATER_TEMPERATE).IsSnow && Theater_Traits(THEATER_TEMPERATE).RadarLight == 1.0f
		&& Theater_Traits(THEATER_TEMPERATE).RadarHeightLight == 1.6f && Theater_Traits(THEATER_TEMPERATE).RandomMapLight == 1.0, "Temperate keeps the values it had");
	Check(!Theater_Traits(THEATER_TEMPERATE).IsTileDigest && !Theater_Traits(THEATER_SNOW).IsTileDigest
		&& Theater_Traits(THEATER_PACIFICNW).IsTileDigest && Theater_Traits(THEATER_TOKYO).IsTileDigest,
		"only the new theatres' digests cover all of their tiles");
	Check(!Theater_Traits(THEATER_TEMPERATE).IsClearGrass && !Theater_Traits(THEATER_SNOW).IsClearGrass
		&& !Theater_Traits(THEATER_PACIFICNW).IsClearGrass && Theater_Traits(THEATER_TOKYO).IsClearGrass,
		"only Tokyo marks its ClearTile as green grass turf");
	Check(std::strcmp(Theater_Traits(THEATER_TEMPERATE).ArtPalette, "ISOTEM.PAL") == 0 && std::strcmp(Theater_Traits(THEATER_SNOW).ArtPalette, "ISOSNO.PAL") == 0,
		"Temperate and Snow draw their art in the palette of their tiles");
	Check(Theater_Traits(THEATER_TEMPERATE).Environment == Atmosphere::ENV_TEMPERATE && Theater_Traits(THEATER_SNOW).Environment == Atmosphere::ENV_TUNDRA
		&& Theater_Traits(THEATER_PACIFICNW).Environment == Atmosphere::ENV_PACIFICNW && Theater_Traits(THEATER_TOKYO).Environment == Atmosphere::ENV_TOKYO,
		"each theatre has its own weather");
	static_assert(THEATER_TEMPERATE == 0 && THEATER_SNOW == 1 && THEATER_PACIFICNW == 2 && THEATER_TOKYO == 3 && THEATER_BADLANDS == 4);
	TheaterTraitsType const & bad = Theater_Traits(THEATER_BADLANDS);
	Check(bad.Base == THEATER_TEMPERATE && bad.Environment == Atmosphere::ENV_BADLANDS && !bad.IsBlueZone
		&& bad.IsVeinholes && bad.IsTileDigest && !bad.IsClearGrass && std::strcmp(bad.UnitPalette, "UNITBAD.PAL") == 0,
		"Badlands uses its own arid Yellow Zone profile and borrows Temperate buildings");
	TheaterTraitsType const & tokyo = Theater_Traits(THEATER_TOKYO);
	Check(tokyo.Base == THEATER_TEMPERATE && !tokyo.IsVeinholes && tokyo.IsTileDigest && tokyo.IsNightLamps && tokyo.TibGrowthScale > 0.0f && tokyo.TibGrowthScale < 1.0f
		&& std::strcmp(tokyo.UnitPalette, "UNITTKY.PAL") == 0 && tokyo.WaterDeep[2] > tokyo.WaterDeep[1] && tokyo.WaterDeep[1] > tokyo.WaterDeep[0],
		"Tokyo is a clean Blue-Zone theatre with no veinholes, restrained ground desiccation, and slate-cobalt water");
	Check(Theater_Traits(THEATER_TEMPERATE).TibGrowthScale == 1.0f && Theater_Traits(THEATER_SNOW).TibGrowthScale == 1.0f
		&& Theater_Traits(THEATER_PACIFICNW).TibGrowthScale == 1.0f, "existing theatres keep full ground growth");
	auto same = [](float const (&have)[3], float r, float g, float b) { return(have[0] == r && have[1] == g && have[2] == b); };
	TheaterTraitsType const & temperate = Theater_Traits(THEATER_TEMPERATE);
	TheaterTraitsType const & snow = Theater_Traits(THEATER_SNOW);
	Check(same(temperate.WaterShallow, 1.06f, 1.14f, 1.04f) && same(temperate.WaterDeep, 0.78f, 0.88f, 1.06f) && same(temperate.WaterBed, 0.40f, 0.36f, 0.25f)
		&& same(snow.WaterShallow, 1.02f, 1.08f, 1.08f) && same(snow.WaterDeep, 0.80f, 0.87f, 0.98f) && same(snow.WaterBed, 0.26f, 0.26f, 0.25f),
		"the water of Temperate and Snow keeps its colours");
	TheaterTraitsType const & coast = Theater_Traits(THEATER_PACIFICNW);
	Check(coast.WaterShallow[1] > coast.WaterShallow[2] && coast.WaterShallow[2] > coast.WaterShallow[0] && coast.WaterDeep[1] > coast.WaterDeep[0]
		&& coast.WaterDeep[1] < coast.WaterShallow[1], "the Pacific Northwest has jade shallows and darker green open water");
	Check(&Theater_Traits(THEATER_NONE) == &Theater_Traits(THEATER_TEMPERATE) && &Theater_Traits(THEATER_COUNT) == &Theater_Traits(THEATER_TEMPERATE),
		"a number that is no theatre reads Temperate's row");

	std::vector<unsigned char> const tile = Tile_File();
	std::size_t const first = TileDigest::OFFSETS + 4 * 4;
	unsigned int const digest = Digest(tile);

	std::vector<unsigned char> changed = tile;
	changed[first + 52] = 99;
	changed[first] = 5;
	Check(Digest(changed) == digest, "another picture on the same ground keeps the digest");

	for (std::size_t const field : {TileDigest::RECORD_HEIGHT, TileDigest::RECORD_LAND, TileDigest::RECORD_RAMP}) {
		changed = tile;
		changed[first + field]++;
		Check(Digest(changed) != digest, "another height, land type or ramp changes the digest");
	}

	changed = tile;
	Put_Word(changed, TileDigest::OFFSETS + 4, TileDigest::Word(&tile[TileDigest::OFFSETS]));
	Check(Digest(changed) != digest, "a cell that is filled in changes the digest");

	changed = tile;
	Put_Word(changed, 0, 4);
	Put_Word(changed, 4, 1);
	Check(Digest(changed) != digest, "another shape of the same number of cells changes the digest");

	Check(TileDigest::Fold_Ground(HalfCliff::DIGEST_SEED, nullptr, 0) != HalfCliff::DIGEST_SEED, "a missing file is folded as missing");
	for (std::size_t size = 0; size <= tile.size(); size++) {
		std::vector<unsigned char> const cut(tile.begin(), tile.begin() + size);
		Digest(cut);
	}
	changed = tile;
	Put_Word(changed, 0, 0x7FFFFFFF);
	Put_Word(changed, 4, 0x7FFFFFFF);
	Check(Digest(changed) != digest, "a cut short or damaged file is read within its bounds");

	Check_Maps_And_Files();

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
