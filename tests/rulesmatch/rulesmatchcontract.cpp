/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Exercises the folding that builds the match identity two machines compare at the start of a match.

#include "rulesmatch.h"

#include <cstdio>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-64s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


unsigned int Identity(unsigned int rules, unsigned int art, char const * ruleset, char const * mode,
	unsigned int map = 0, char const * tree = "00000000")
{
	unsigned int hash = RulesMatch::Seed;
	hash = RulesMatch::Fold_Text(hash, ruleset);
	hash = RulesMatch::Fold(hash, rules);
	hash = RulesMatch::Fold(hash, art);
	hash = RulesMatch::Fold_Text(hash, mode);
	hash = RulesMatch::Fold(hash, map);
	hash = RulesMatch::Fold_Text(hash, tree);
	return(hash);
}

}	// namespace


int main(void)
{
	unsigned int base = Identity(0x1234u, 0x5678u, "Definitive", "Standard");

	Check(base == Identity(0x1234u, 0x5678u, "Definitive", "Standard"), "the same parts give the same identity");
	Check(base != Identity(0x1235u, 0x5678u, "Definitive", "Standard"), "one changed rules digest changes it");
	Check(base != Identity(0x1234u, 0x5679u, "Definitive", "Standard"), "one changed art digest changes it");
	Check(base != Identity(0x1234u, 0x5678u, "Classic", "Standard"), "another ruleset changes it");
	Check(base != Identity(0x1234u, 0x5678u, "Definitive", "Horde"), "another mode changes it");
	Check(base != Identity(0x5678u, 0x1234u, "Definitive", "Standard"), "swapped parts change it");
	Check(base != Identity(0x1234u, 0x5678u, "Definitive", "Standard", 0xABCDu), "another map changes it");
	Check(Identity(0x1234u, 0x5678u, "Definitive", "Standard", 0xABCDu) != Identity(0x1234u, 0x5678u, "Definitive", "Standard", 0xABCEu),
		"one changed map digest changes it");
	Check(base != Identity(0x1234u, 0x5678u, "Definitive", "Standard", 0, "1A2B3C4D"), "a modified build differs from a clean one");
	Check(Identity(0x1234u, 0x5678u, "Definitive", "Standard", 0, "1A2B3C4D") != Identity(0x1234u, 0x5678u, "Definitive", "Standard", 0, "1A2B3C4E"),
		"two differently modified builds differ");
	Check(RulesMatch::Fold_Text(RulesMatch::Seed, "Horde") == RulesMatch::Fold_Text(RulesMatch::Seed, "HORDE"),
		"text folds ignore ASCII case");
	Check(RulesMatch::Fold_Text(RulesMatch::Fold_Text(RulesMatch::Seed, "ab"), "c")
			!= RulesMatch::Fold_Text(RulesMatch::Fold_Text(RulesMatch::Seed, "a"), "bc"),
		"adjacent texts cannot trade characters");
	Check(RulesMatch::Fold_Text(RulesMatch::Seed, nullptr) == RulesMatch::Fold_Text(RulesMatch::Seed, ""),
		"a missing text folds as an empty one");

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	return(0);
}
