/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks the rules of the generator's things beside the roads: what is read from a control file, which way a thing
// faces, which one takes its place on a copy of the map, and how many there are.

#include "rmgroadside.h"

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

using namespace RMGRoadside;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-88s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

struct Source
{
	std::uint32_t State;
	int operator()(int lo, int hi)
	{
		State ^= State << 13;
		State ^= State >> 17;
		State ^= State << 5;
		return lo + (int)(State % (std::uint32_t)(hi - lo + 1));
	}
};

bool Is_Refused(std::string const & line)
{
	Thing thing;
	return !Read_Thing(line, thing);
}

void Check_Reading()
{
	Thing thing;
	Check(Read_Thing("PLMPA02N,lamp,paved+town,N,16,6,10", thing) && thing.Name == "PLMPA02N" && thing.Kind == "lamp" && thing.Places == (PAVED | TOWN)
		&& thing.Faces == Way::NORTH, "a line gives name, kind, places and way");
	Check(thing.Most == 16 && thing.Gap == 6 && thing.Weight == 10, "how many stand in a row, the cells between them, and how often");
	Check(Read_Thing(" CAR01 , car , yard + shore + tiberium , - , 1 , 0 , 3 ", thing) && thing.Places == (YARD | SHORE | TIBERIUM) && thing.Faces == Way::ANY, "blanks do not matter");
	Check(Read_Thing("R,rail,dirt+bridge,x,6,0,1", thing) && thing.Places == (DIRT | BRIDGE) && thing.Faces == Way::X && Read_Thing("R,rail,dirt,y,6,0,1", thing) && thing.Faces == Way::Y,
		"a way can be an axis");
	Check(Is_Refused("") && Is_Refused(",,,,,,") && Is_Refused("CAR01") && Is_Refused("CAR01,car,dirt,-,1,0") && Is_Refused("CAR01,car,dirt,-,1,0,1,1"),
		"a line with too few or too many parts is refused");
	Check(Is_Refused("A CAR,car,dirt,-,1,0,1") && Is_Refused("ABCDEFGHIJKLMNOP,car,dirt,-,1,0,1") && Is_Refused("CAR01,,dirt,-,1,0,1") && Is_Refused("%s%n,car,dirt,-,1,0,1"),
		"so is a name no type can have");
	Check(Is_Refused("C,car,road,-,1,0,1") && Is_Refused("C,car,,-,1,0,1") && Is_Refused("C,car,dirt+,-,1,0,1") && Is_Refused("C,car,dirt,Q,1,0,1") && Is_Refused("C,car,dirt,,1,0,1")
		&& Is_Refused("C,car,dirt,n,1,0,1") && Is_Refused("C,car,dirt,X,1,0,1"), "a place or a way nobody knows");
	Check(Is_Refused("C,car,dirt,-,0,0,1") && Is_Refused("C,car,dirt,-,21,0,1") && Is_Refused("C,car,dirt,-,1,41,1") && Is_Refused("C,car,dirt,-,1,-1,1") && Is_Refused("C,car,dirt,-,1,0,0")
		&& Is_Refused("C,car,dirt,-,1,0,101") && Is_Refused("C,car,dirt,-,1,0,99999999999"), "and a number out of its range");
	std::string const many(20000, '+');
	Check(Is_Refused("C,car," + many + ",-,1,0,1") && Is_Refused(std::string(20000, 'C') + ",car,dirt,-,1,0,1") && Is_Refused(std::string(20000, ',')), "a very long line does no harm");
}

void Check_Ways()
{
	Check(Is_Facing(Way::EAST, Way::EAST, Way::Y) && !Is_Facing(Way::EAST, Way::WEST, Way::Y) && !Is_Facing(Way::EAST, Way::NORTH, Way::X), "a thing with a side stands where its road lies there");
	Check(Is_Facing(Way::X, Way::NORTH, Way::X) && Is_Facing(Way::X, Way::SOUTH, Way::X) && !Is_Facing(Way::X, Way::EAST, Way::X) && !Is_Facing(Way::X, Way::NORTH, Way::Y)
		&& Is_Facing(Way::Y, Way::WEST, Way::Y) && !Is_Facing(Way::Y, Way::SOUTH, Way::Y) && !Is_Facing(Way::X, Way::NORTH, Way::ANY),
		"one with an axis stands beside a road that runs along it");
	bool is_any = true;
	for (int side = 0; side < SIDES; side++) is_any = is_any && Is_Facing(Way::ANY, (Way)side, Way::X) && Is_Facing(Way::ANY, (Way)side, Way::ANY);
	Check(is_any, "and the rest anywhere");

	bool is_turned = true;
	for (int side = 0; side < SIDES; side++) {
		Offset const step = Step((Way)side);
		Offset const half = Step(Turned((Way)side, 1));
		Offset const swapped = Step(Turned((Way)side, 2));
		Offset const both = Step(Turned((Way)side, 3));
		is_turned = is_turned && Turned((Way)side, 0) == (Way)side && half.X == -step.X && half.Y == -step.Y && swapped.X == step.Y && swapped.Y == step.X
			&& both.X == -step.Y && both.Y == -step.X;
	}
	Check(is_turned && Turned(Way::X, 1) == Way::X && Turned(Way::X, 2) == Way::Y && Turned(Way::Y, 3) == Way::X && Turned(Way::ANY, 2) == Way::ANY, "a way turns with the copy of the map");
}

Table Some_Things()
{
	Table table;
	for (char const * line : {
		"SIGNN,sign,paved,N,1,0,4", "SIGNE,sign,paved,E,1,0,4", "SIGNS,sign,paved,S,1,0,4", "SIGNW,sign,paved,W,1,0,4",
		"RAILX,rail,paved,x,6,0,1", "RAILY,rail,paved,y,6,0,1", "OLDX,rail,paved,x,6,0,1", "OLDY,rail,paved,y,6,0,1",
		"ONLYN,stop,paved,N,1,0,1", "CONE,cone,paved+town,-,1,0,9"}) {
		Thing thing;
		if (Read_Thing(line, thing)) table.push_back(thing);
	}
	return table;
}

void Check_Sisters()
{
	Table const table = Some_Things();
	Check(table.size() == 10 && Find_Sister(table, 0, Way::NORTH) == 0 && Find_Sister(table, 9, Way::ANY) == 9, "where its way stays the same a thing is its own copy");
	Check(Find_Sister(table, 0, Way::SOUTH) == 2 && Find_Sister(table, 3, Way::EAST) == 1, "else the one that differs in nothing but the way takes its place");
	Check(Find_Sister(table, 4, Way::Y) == 5 && Find_Sister(table, 5, Way::X) == 4 && Find_Sister(table, 6, Way::Y) == 7 && Find_Sister(table, 7, Way::X) == 6, "of two makes each finds its own pair");
	Check(Find_Sister(table, 8, Way::SOUTH) == -1, "without a sister there is none");
}

void Check_Choice()
{
	Table const table = Some_Things();
	Source roll{4711};
	int taken[10] = {};
	std::vector<int> const lines = {0, 4, 9};
	for (int n = 0; n < 7000; n++) {
		int const line = Choose(table, lines, roll);
		if (line >= 0) taken[line]++;
	}
	Check(taken[0] + taken[4] + taken[9] == 7000 && taken[9] > taken[0] && taken[0] > taken[4] && taken[4] > 300, "of the lines that fit the heavier is taken more often");
	Check(Choose(table, std::vector<int>(), roll) == -1, "and without one there is nothing");
}

void Check_Numbers()
{
	Check(Is_By_Houses("bench") && Is_By_Houses("car") && !Is_By_Houses("rail") && !Is_By_Houses("lamp") && !Is_By_Houses(""), "small things and cars stand by the houses");
	Check(Kind_Room("car") == 5 && Kind_Room("sign") == 9, "cars may stand closer than the rest");

	auto is_in_rows = [](char const * text) {
		Thing thing;
		return(Read_Thing(text, thing) && Is_In_Rows(thing));
	};
	Check(is_in_rows("A,pole,paved+dirt,x,5,8,3") && is_in_rows("A,lamp,town+paved,E,4,8,1"), "poles and lamps with several to a row stand in rows");
	Check(!is_in_rows("A,pole,paved+dirt,-,1,0,2") && !is_in_rows("A,lamp,town+paved,-,1,0,2"), "one that stands alone goes with the other things");
	Check(!is_in_rows("A,lamp,dirt,E,2,10,1") && !is_in_rows("A,lamp,town+dirt,E,2,10,1"), "and so does a lamp for dirt roads");
	Check(!is_in_rows("A,barrier,town,x,4,0,5") && !is_in_rows("A,rail,paved,x,6,0,8"), "nothing else makes such a row");
	Check(Is_Rail("rail") && Is_Rail("railend") && !Is_Rail("pole") && !Is_Rail("barrier"), "a run of rails has two kinds");
	Check(Is_Traffic_Kind("signal") && Is_Traffic_Kind("pedsignal") && Is_Traffic_Kind("pedcross") && Is_Traffic_Kind("stopsign")
		&& Is_Traffic_Kind("xwalk") && Is_Traffic_Kind("railxng") && Is_Traffic_Kind("barrierend")
		&& !Is_Traffic_Kind("barrier") && !Is_Traffic_Kind("lamp"), "traffic signal, stop, and crossing kinds are separated from random roadside drops");
	Check(Classify_Junction_Control(RoadTier::MAJOR, RoadTier::MAJOR, false) == ControlKind::TRAFFIC_SIGNAL, "major x major intersection gets traffic signals");
	Check(Classify_Junction_Control(RoadTier::MAJOR, RoadTier::MINOR, false) == ControlKind::NONE, "major arterial keeps priority over minor side street");
	Check(Classify_Junction_Control(RoadTier::MINOR, RoadTier::MAJOR, false) == ControlKind::STOP_SIGN, "minor street joining major arterial gets stop sign");
	Check(Classify_Junction_Control(RoadTier::MINOR, RoadTier::MINOR, false) == ControlKind::STOP_SIGN, "minor x minor intersection gets stop signs");
	Check(Classify_Junction_Control(RoadTier::MAJOR, RoadTier::NONE, true) == ControlKind::RAIL_GATE
		&& Classify_Junction_Control(RoadTier::MINOR, RoadTier::NONE, true) == ControlKind::RAIL_GATE, "railroad grade crossings get crossing gates on both major and minor roads");
	Check(Max_Things(20000, false) == MOST_THINGS && Max_Things(230400, false) == MOST_THINGS
		&& Max_Lamps(20000, false) == MOST_LAMPS && Max_Lamps(230400, false) == MOST_LAMPS, "non-Tokyo roadside and lamp caps remain strictly invariant");
	Check(Max_Things(20000, true) == TOKYO_CLASSIC_THINGS && Max_Things(52900, true) > TOKYO_CLASSIC_THINGS && Max_Things(230400, true) == TOKYO_MAX_THINGS
		&& Max_Lamps(20000, true) == TOKYO_CLASSIC_LAMPS && Max_Lamps(52900, true) > TOKYO_CLASSIC_LAMPS && Max_Lamps(230400, true) == TOKYO_MAX_LAMPS,
		"Tokyo urban roadside and lamp budgets scale cleanly across Giant maps");
	Check(Things_For_Road(0) == 0 && Things_For_Road(9) == 1 && Things_For_Road(90) == 10 && Things_For_Town(0) == 0 && Things_For_Town(54) == 10, "one thing for nine cells of road, in a town almost two");
	Check(Things_For_Yards(0) == 0 && Things_For_Yards(25) == 1 && Things_For_Yards(26) == 2 && Things_For_Yards(100000) == 10, "one off the road for 25 cells of dirt, ten at most");
	Check(Things_For_Shore(0) == 0 && Things_For_Shore(1) == 1 && Things_For_Shore(91) == 2, "one on the beach for 90 cells of sand");
}

}


int main()
{
	Check_Reading();
	Check_Ways();
	Check_Sisters();
	Check_Choice();
	Check_Numbers();
	std::printf("%d failed\n", Failures);
	return Failures == 0 ? 0 : 1;
}
