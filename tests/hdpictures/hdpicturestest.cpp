/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// When a true-colour twin is read, dropped and decided afresh, and which frame an HD-only picture shows.

#include "hdpicturelogic.h"
#include "tc32/tc_registry.hpp"

#include <cstdint>
#include <cstdio>
#include <map>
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


std::map<std::string, std::vector<std::uint8_t>> Files;
std::vector<std::string> Asked;
bool AskedMixed = false;


bool Read(char const * name, std::vector<std::uint8_t> & out)
{
	if (std::string(name).find("_2.") == std::string::npos) {	// The search for a further look is tests/tc32looks's.
		Asked.push_back(name);
	}
	AskedMixed = tc32::TcRegistry::Instance().Reading_Mixed();
	auto const found = Files.find(name);
	if (found == Files.end()) {
		return(false);
	}
	out = found->second;
	return(true);
}


std::vector<std::uint8_t> Picture(int width, int height, int frames)
{
	tc32::Tc32File file;
	file.canvas_w = std::uint16_t(width);
	file.canvas_h = std::uint16_t(height);
	file.frames.resize(std::size_t(frames));
	return(file.Serialize());
}


// The head of a loaded SHP: flags, width, height, frames.
struct Shape
{
	short Head[4];
};


tc32::TcRegistry & Fresh(void)
{
	Files.clear();
	Asked.clear();
	tc32::TcRegistry & registry = tc32::TcRegistry::Instance();
	registry.ResetForTests();
	registry.SetReader(Read);
	return(registry);
}


void Test_Registry(void)
{
	Shape body = { { 0, 48, 24, 4 } };
	Shape other = { { 0, 96, 48, 6 } };

	{
		tc32::TcRegistry & registry = Fresh();
		Files["NTOBEL.TC32"] = Picture(48, 24, 4);
		registry.OnShpRetrieved("NTOBEL.SHP", &body, {.read_now = false});
		registry.OnShpRetrieved("NTOBEL.SHP", &body, {.read_now = false});
		Check(Asked.empty() && registry.loaded() == 0, "noted only: no file is read");
		tc32::TcSprite const * const sprite = registry.Find(&body);
		Check(sprite != nullptr && sprite->name == "NTOBEL.TC32", "asked for: read then, also for a picture loaded long before");
		Check(registry.Find(&body) == sprite && Asked.size() == 1, "and read once");
		Check(registry.Find(&other) == nullptr, "an address never noted has none");
	}
	{
		tc32::TcRegistry & registry = Fresh();
		Files["NTOBEL.TC32"] = Picture(48, 24, 4);
		registry.OnShpRetrieved("ntobel.shp", &body);
		Check(Asked.size() == 1, "HD artwork on: read with the picture");
		Check(registry.Release() && registry.loaded() == 1, "released: there was one to drop");
		Check(!registry.Release(), "released again: nothing left to drop");
		Check(registry.Find(&body) != nullptr && Asked.size() == 2, "wanted again: read again");
	}
	{
		tc32::TcRegistry & registry = Fresh();
		Files["NTOBEL.TC32"] = Picture(48, 24, 4);
		Files["NTPOWR.TC32"] = Picture(48, 24, 4);
		registry.OnShpRetrieved("NTOBEL.SHP", &body);
		tc32::TcSprite const * const first = registry.Find(&body);
		registry.OnShpRetrieved("NTPOWR.SHP", &body);
		Check(registry.Find(&body) != nullptr && registry.Find(&body)->name == "NTPOWR.TC32", "another file at the address: its own twin, not the old one");
		registry.OnShpRetrieved("NTPOWR.PAL", &body);
		Check(registry.Find(&body) == nullptr, "a file that is no picture at the address: none");
		registry.Forget(&body);
		Check(registry.Find(&body) == nullptr, "freed: the address has none");
		Shape again = body;
		std::size_t const asked = Asked.size();
		registry.OnShpRetrieved("NTOBEL.SHP", &again, {.read_now = false});
		Check(registry.Find(&again) == first && Asked.size() == asked, "loaded again elsewhere: the same sprite, no second read");
	}
	{
		tc32::TcRegistry & registry = Fresh();
		Files["NTOBEL.TC32"] = Picture(48, 24, 4);
		registry.OnShpRetrieved("NTOBEL.SHP", &other);
		Check(registry.Find(&other) == nullptr && registry.rejected() == 1, "a twin of another size or frame count is not used");
		registry.OnShpRetrieved("NTOBEL.SHP", &body);
		Check(registry.Find(&body) != nullptr, "but still is for the picture it fits");
		registry.OnShpRetrieved("NTPOWR.SHP", &other);
		Check(registry.Find(&other) == nullptr && registry.Find(&other) == nullptr && Asked.size() == 2, "a missing twin is looked for once");
	}
	{
		tc32::TcRegistry & registry = Fresh();
		Files["NTLASR.TC32"] = Picture(48, 24, 4);
		registry.OnShpRetrieved("NTLASR.SHP", &body);
		registry.Refuse("ntlasr.shp");
		Check(registry.Find(&body) == nullptr, "refused: not drawn with its twin any more");
		registry.Release();
		registry.OnShpRetrieved("NTLASR.SHP", &other, {.read_now = false});
		Check(registry.Find(&body) == nullptr && registry.Find(&other) == nullptr, "nor after a release, nor at another address");
	}
	{
		tc32::TcRegistry & registry = Fresh();
		registry.OnShpRetrieved("NTGAR.SHP", &body);
		Check(!AskedMixed, "a retrieved picture's twin is looked for loose only");
		registry.OnShpRetrieved("NTGAR.SHP", &other, {.read_now = false, .mixed = true});
		Files["NTGAR.TC32"] = Picture(96, 48, 6);
		Check(registry.Find(&other) != nullptr && AskedMixed, "one read by its module also in the MIX files, whenever that happens");
	}
}


void Test_Frames(void)
{
	using namespace HdPictureLogic;
	Row const & visor = ROWS[0];
	Row const & sam = ROWS[1];
	Check(visor.Frames / 2 == 36 && sam.Frames / 2 == 32, "36 pictures of the visor, 32 of the launcher, and their shadows");

	bool steps = true;
	bool inside = true;
	for (unsigned id = 0; id < 100; id++) {
		int last = Shown_Frame(visor, 0, 1000, id, true);
		for (unsigned clock = 1001; clock < 1100; clock++) {
			int const now = Shown_Frame(visor, 0, clock, id, true);
			steps = steps && now == (last + 1) % 36;
			inside = inside && now >= 0 && now < 36;
			last = now;
		}
	}
	Check(steps && inside, "the visor's light goes one picture on a game frame, round and round");
	Check(Shown_Frame(visor, 0, 1000, 1, true) != Shown_Frame(visor, 0, 1000, 2, true), "two Obelisks built one after the other are not in step");
	Check(Shown_Frame(visor, 0, 0xFFFFFFFFu, 0xFFFFFFFFu, true) >= 0, "any clock and ID give a picture");

	bool still = true;
	for (int frame = 0; frame < 12; frame++) {
		still = still && Shown_Frame(visor, frame, 1234, 5, false) == 3 * frame;
	}
	Check(still, "without power it stands at the picture of the 1999 step");
	Check(Shown_Frame(visor, 12, 0, 0, false) == -1 && Shown_Frame(visor, -1, 0, 0, false) == -1, "a step the 1999 loop has not: none");

	bool facings = true;
	for (int frame = 0; frame < 32; frame++) {
		facings = facings && Shown_Frame(sam, frame, 77, 3, true) == frame && Shown_Frame(sam, frame, 78, 4, false) == frame;
	}
	Check(facings, "the launcher shows the facing the game gives it");
	Check(Shown_Frame(sam, 32, 0, 0, true) == -1, "and never a shadow for a body");
}

}


int main()
{
	Test_Registry();
	Test_Frames();
	std::printf("%s\n", Failures == 0 ? "All HD picture tests passed." : "HD picture tests FAILED.");
	return Failures == 0 ? 0 : 1;
}
