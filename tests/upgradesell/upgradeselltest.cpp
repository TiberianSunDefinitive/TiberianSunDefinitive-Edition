/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Selling one upgrade off its host: the refund, the checks, the slot taken, the stack closing up and the pick.

#include "upgradesell.h"

#include <cstdio>
#include <cstdlib>


namespace {

using namespace UpgradeSell;

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


void Test_Refund(void)
{
	// The upgrade costs of RULES.INI / FIRESTRM.INI: Threat Node, Seeker, Ion Uplink, Drop Pod, Vulcan, RPG, SAM.
	struct Row { int Cost, At25, At50; } const rows[] = {
		{500, 125, 250}, {1000, 250, 500}, {1500, 375, 750}, {1000, 250, 500}, {150, 37, 75}, {600, 150, 300}, {300, 75, 150},
	};
	bool ok25 = true, ok50 = true, ok0 = true, ok100 = true;
	for (Row const & row : rows) {
		ok25 = ok25 && Refund(row.Cost, 25, -1) == row.At25;
		ok50 = ok50 && Refund(row.Cost, 50, -1) == row.At50;
		ok0 = ok0 && Refund(row.Cost, 0, -1) == 0;
		ok100 = ok100 && Refund(row.Cost, 100, -1) == row.Cost;
	}
	Check(ok25, "25 percent of every upgrade cost, rounded down (Vulcan 150 -> 37)");
	Check(ok50, "50 percent equals the stock refund the traced sale paid");
	Check(ok0, "0 percent pays nothing");
	Check(ok100, "100 percent pays the cost");
	Check(Refund(1500, 25, 200) == 200, "a Soylent= refund caps it");
	Check(Refund(1500, 25, 1000) == 375, "a Soylent= refund above it changes nothing");
	Check(Refund(1500, 25, 0) == 0, "Soylent=0 pays nothing, as a whole sale of that type would");
	Check(Refund(1500, -5, -1) == 0 && Refund(1500, 400, -1) == 1500, "the percent is held to 0..100");
	Check(Refund(0, 25, -1) == 0 && Refund(-10, 25, -1) == 0, "no cost, no refund");
	Check(Refund(2000000000, 100, -1) == 2000000000, "large costs do not overflow");
}


void Test_Check(void)
{
	Order const ok = {true, true, true, true, true, false, 1};
	Check(UpgradeSell::Check(ok) == OK, "a legal order runs");
	Order o = ok; o.RuleOn = false;
	Check(UpgradeSell::Check(o) == RULE_OFF, "rule off: refused");
	o = ok; o.HostLive = false;
	Check(UpgradeSell::Check(o) == HOST_GONE, "a dead or limbo host: refused");
	o = ok; o.SendersHost = false;
	Check(UpgradeSell::Check(o) == NOT_SENDERS, "another player's host: refused");
	o = ok; o.Human = false;
	Check(UpgradeSell::Check(o) == NOT_HUMAN, "a computer player: refused");
	o = ok; o.Sellable = false;
	Check(UpgradeSell::Check(o) == NOT_SELLABLE, "a host type without UpgradeSellable (power plant): refused");
	o = ok; o.Busy = true;
	Check(UpgradeSell::Check(o) == BUSY, "building up or being sold: refused");
	o = ok; o.Slot = -1;
	Check(UpgradeSell::Check(o) == NOT_INSTALLED, "type not installed: refused");
	o = ok; o.RuleOn = false; o.Slot = -1; o.Busy = true;
	Check(UpgradeSell::Check(o) == RULE_OFF, "the rule is checked first");
}


void Test_Find_Slot(void)
{
	int const plugs[SLOTS] = {7, 9, -1};
	Check(Find_Slot(plugs, 2, 7) == 0, "older plug found in slot 0");
	Check(Find_Slot(plugs, 2, 9) == 1, "newer plug found in slot 1");
	Check(Find_Slot(plugs, 2, 4) == -1, "a type not on the host is not found");
	Check(Find_Slot(plugs, 1, 9) == -1, "slots at or above the level are not looked at");
	int const same[SLOTS] = {7, 7, -1};
	Check(Find_Slot(same, 2, 7) == 1, "two plugs of one type: the newer goes");
	int const tower[SLOTS] = {-1, 12, -1};
	Check(Find_Slot(tower, 2, 12) == 1, "a level 2 tower weapon is in its top slot");
	int const tower3[SLOTS] = {-1, -1, 13};
	Check(Find_Slot(tower3, 3, 13) == 2, "a level 3 tower weapon is in slot 2");
	Check(Find_Slot(tower, 2, -1) == -1, "no type, no slot (the empty lower tower slots never match)");
}


void Test_Remove_At(void)
{
	int const one[SLOTS] = {7, -1, -1};
	Stack s = Remove_At(one, 1, 0);
	Check(s.Level == 0 && s.Types[0] == -1 && s.Restart_From == 0, "1-slot stack: emptied, nothing restarts");

	int const two[SLOTS] = {7, 9, -1};
	s = Remove_At(two, 2, 0);
	Check(s.Level == 1 && s.Types[0] == 9 && s.Types[1] == -1 && s.Restart_From == 0, "2-slot stack, older sold: the newer moves to slot 0 and restarts");
	s = Remove_At(two, 2, 1);
	Check(s.Level == 1 && s.Types[0] == 7 && s.Types[1] == -1 && s.Restart_From == 1, "2-slot stack, newer sold: nothing moves");

	int const three[SLOTS] = {4, 7, 9};
	s = Remove_At(three, 3, 0);
	Check(s.Level == 2 && s.Types[0] == 7 && s.Types[1] == 9 && s.Types[2] == -1 && s.Restart_From == 0, "3-slot stack, slot 0 sold: both move down, install order kept");
	s = Remove_At(three, 3, 1);
	Check(s.Level == 2 && s.Types[0] == 4 && s.Types[1] == 9 && s.Types[2] == -1 && s.Restart_From == 1, "3-slot stack, slot 1 sold: slot 2 moves down");
	s = Remove_At(three, 3, 2);
	Check(s.Level == 2 && s.Types[0] == 4 && s.Types[1] == 7 && s.Restart_From == 2, "3-slot stack, top sold: nothing restarts");

	s = Remove_At(two, 2, 2);
	Check(s.Level == 2 && s.Types[0] == 7 && s.Types[1] == 9, "a slot above the level changes nothing");
	s = Remove_At(two, 2, -1);
	Check(s.Level == 2 && s.Restart_From == 2, "no slot changes nothing");
}


void Test_Pick(void)
{
	Box const boxes[] = {
		{100, 100, 40, 30, 10, true},		// slot 0
		{120, 110, 40, 30, 20, true},		// slot 1, in front
		{300, 300, 10, 10, 30, false},		// no picture
	};
	Check(Pick(boxes, 3, 105, 105) == 0, "a point on one picture picks it");
	Check(Pick(boxes, 3, 130, 120) == 1, "overlap: the picture drawn in front wins");
	Check(Pick(boxes, 3, 155, 135) == 1, "a point only on the front picture");
	Check(Pick(boxes, 3, 99, 105) == -1, "left of every picture: nothing");
	Check(Pick(boxes, 3, 140, 100) == -1, "right edge is outside (half-open)");
	Check(Pick(boxes, 3, 305, 305) == -1, "an invalid box is never picked");
	Box const tie[] = {{0, 0, 10, 10, 5, true}, {0, 0, 10, 10, 5, true}};
	Check(Pick(tie, 2, 5, 5) == 1, "equal draw order: the newer upgrade");
	Box const empty[] = {{0, 0, 0, 10, 5, true}};
	Check(Pick(empty, 1, 0, 0) == -1, "an empty picture is never picked");
}


void Test_Pulse(void)
{
	Check(Pulse(0.0f, 1.0f, 0.4f) == 1.0f, "the mark starts at normal brightness");
	Check(Pulse(0.5f, 1.0f, 0.4f) > 1.39f && Pulse(0.5f, 1.0f, 0.4f) < 1.41f, "half a period: brightest");
	Check(Pulse(1.0f, 1.0f, 0.4f) < 1.001f, "one period: back to normal");
	bool bounded = true;
	for (int i = 0; i < 200; i++) {
		float const p = Pulse(i * 0.037f, 0.8f, 0.4f);
		bounded = bounded && p >= 1.0f && p <= 1.4001f;
	}
	Check(bounded, "the mark stays between 1 and 1 + depth");
	Check(Pulse(3.0f, 0.0f, 0.4f) == 1.0f && Pulse(3.0f, 1.0f, 0.0f) == 1.0f, "no period or depth: no mark");
}

}


int main(void)
{
	Test_Refund();
	Test_Check();
	Test_Find_Slot();
	Test_Remove_At();
	Test_Pick();
	Test_Pulse();
	std::printf("%s (%d failed)\n", Failures == 0 ? "PASS" : "FAIL", Failures);
	return(Failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE);
}
