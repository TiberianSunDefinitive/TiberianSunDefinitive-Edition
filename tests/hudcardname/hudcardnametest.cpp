/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "hudcardname.h"

#include <cstdio>
#include <string>

static int Failures = 0;

#define CHECK(expr) \
	do { \
		if (!(expr)) { \
			std::printf("FAIL: %s at %s:%d\n", #expr, __FILE__, __LINE__); \
			Failures++; \
		} \
	} while (0)

// Stands for the canvas: every character is as wide as half the size, whatever its bytes are.
static float Measure(std::string const & text, float size)
{
	int count = 0;
	for (char c : text) if (((unsigned char)c & 0xC0) != 0x80) count++;
	return(count * size * 0.5f);
}


// The title of a name in a room for so many characters.
static std::string Title(char const * name, int room)
{
	return(HudCardName::Title(name, [room](char const * text) {return(Measure(text, 16.0f) <= room * 8.0f);}));
}


static bool Two_Lines(char const * text, int room)
{
	return(HudCardName::Fits_Two_Lines(text, [room](std::string const & line) {return((int)line.size() <= room);}));
}


int main(int, char **)
{
	// Capitals, also of letters with accents and of Cyrillic ones.
	CHECK(HudCardName::Upper("Light Tank") == "LIGHT TANK");
	CHECK(HudCardName::Upper("Devil's Tongue") == "DEVIL'S TONGUE");
	CHECK(HudCardName::Upper("Panzerj\xC3\xA4ger") == "PANZERJ\xC3\x84GER");
	CHECK(HudCardName::Upper("\xD0\xA2\xD0\xB0\xD0\xBD\xD0\xBA \xD1\x91") == "\xD0\xA2\xD0\x90\xD0\x9D\xD0\x9A \xD0\x81");
	CHECK(HudCardName::Upper("") == "" && HudCardName::Upper(nullptr) == "");
	if (GetACP() == 1252) {
		CHECK(HudCardName::Upper("Panzerj\xE4ger") == "PANZERJ\xC3\x84GER");
		CHECK(HudCardName::To_Code_Page("PANZERJ\xC3\x84GER") == "PANZERJ\xC4GER");
	}

	// A name with the room stands in full, one without gives way to its short names in turn.
	CHECK(Title("Advanced Power Plant", 20) == "ADVANCED POWER PLANT");
	CHECK(Title("Advanced Power Plant", 19) == "ADV POWER PLANT");
	CHECK(Title("Advanced Power Plant", 14) == "ADV POWER");
	CHECK(Title("Mobile Construction Vehicle", 14) == "MCV");

	// Both sides' structures of one name read the same.
	CHECK(Title("GDI War Factory", 40) == "WAR FACTORY" && Title("NOD War Factory", 40) == "WAR FACTORY");
	CHECK(Title("NOD Radar", 40) == Title("Radar", 40));

	// A type renamed by a map or a mod keeps its own name: abbreviated first, cut only then.
	CHECK(Title("Tiberium Works", 14) == "TIBERIUM WORKS");
	CHECK(Title("Tiberium Works", 13) == "TIB WORKS");
	CHECK(Title("Tiberiumwerk", 20) == "TIBERIUMWERK");
	CHECK(Title("Advanced Tiberium Works", 20) == "ADV TIBERIUM WORKS");
	CHECK(Title("Advanced Tiberium Works", 14) == "ADV TIB WORKS");
	CHECK(Title("Connelly Court Apartments", 18) == "CONNELLY COURT...");
	CHECK(Title("Raffineriegeb\xC3\xA4ude", 16) == "RAFFINERIEGEB...");
	CHECK(Title("Raffinerie\xC3\xA4\xC3\xB6\xC3\xBCxx", 14) == "RAFFINERIE\xC3\x84...");
	CHECK(Title("Orca", 0) == "" && Title("", 5) == "");

	// Whatever the room, a title stays inside it.
	for (HudCardName::ShortNameType const & entry : HudCardName::SHORT_NAMES) {
		std::string const name(entry.Name);
		for (int room = 3; room < 30; room++) {
			CHECK((int)Title(name.c_str(), room).size() <= room);
		}
		CHECK(HudCardName::Upper(name.c_str()) == name);
		CHECK(!entry.Short.empty() && entry.Short.size() < entry.Name.size());
		CHECK(entry.Shorter.empty() || entry.Shorter.size() < entry.Short.size());
		int same = 0;
		for (HudCardName::ShortNameType const & other : HudCardName::SHORT_NAMES) if (other.Name == entry.Name) same++;
		CHECK(same == 1);
	}

	// The old sidebar's two lines.
	CHECK(Two_Lines("RADAR", 8) && Two_Lines("POWER PLANT", 8) && Two_Lines("MULTI-MISSILE", 8));
	CHECK(!Two_Lines("JUGGERNAUT", 8) && !Two_Lines("ADV POWER PLANT", 8));

	if (Failures == 0) std::printf("hudcardname: all checks passed\n");
	return(Failures == 0 ? 0 : 1);
}
