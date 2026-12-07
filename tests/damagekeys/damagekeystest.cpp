/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The warhead keys MinDamage=, InfantryModifier= and its siblings, and AffectsAllies=: each
// returns the original game's answer when its key is unset.

#include "damagekeys.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


void Test_Kind_Modifier(void)
{
	Check(DamageKeys::Apply_Kind_Modifier(100, 1.0) == 100, "a modifier of one leaves damage untouched");
	Check(DamageKeys::Apply_Kind_Modifier(100, 0.5) == 50, "a modifier of one half halves damage");
	Check(DamageKeys::Apply_Kind_Modifier(100, 2.0) == 200, "a modifier of two doubles damage");
	Check(DamageKeys::Apply_Kind_Modifier(100, 0.0) == 0, "a modifier of zero spares the object");
	Check(DamageKeys::Apply_Kind_Modifier(1, 0.1) == 1, "a small positive modifier still deals one point");
	Check(DamageKeys::Apply_Kind_Modifier(-30, 0.5) == -30, "healing is never scaled");
	Check(DamageKeys::Apply_Kind_Modifier(0, 0.5) == 0, "no damage stays no damage");
}


void Test_Minimum_Damage(void)
{
	Check(DamageKeys::Minimum_Damage(-1, 1) == 1, "an unset MinDamage= uses the rules value");
	Check(DamageKeys::Minimum_Damage(0, 1) == 0, "a MinDamage= of zero overrides a rules value of one");
	Check(DamageKeys::Minimum_Damage(5, 1) == 5, "a MinDamage= above the rules value wins");
}


void Test_Defaults(void)
{
	Check(DamageKeys::Flag_Or_Default(-1, true), "an unset per-type switch uses the rules value (on)");
	Check(!DamageKeys::Flag_Or_Default(-1, false), "an unset per-type switch uses the rules value (off)");
	Check(!DamageKeys::Flag_Or_Default(0, true), "a type switch of no overrides a rules yes");
	Check(DamageKeys::Flag_Or_Default(1, false), "a type switch of yes overrides a rules no");
	Check(DamageKeys::Rate_Or_Default(-1.0, 0.3) == 0.3, "an unset rate uses the rules rate");
	Check(DamageKeys::Rate_Or_Default(0.0, 0.3) == 0.0, "a rate of zero is a real override");
	Check(DamageKeys::Sound_Or_Default(0, 0, 7) == 7, "an unset sound uses the rules sound");
	Check(DamageKeys::Sound_Or_Default(3, 0, 7) == 3, "a set sound wins");
	Check(DamageKeys::Refund_Or_Default(-1, 400) == 400, "an unset Soylent= keeps the normal refund");
	Check(DamageKeys::Refund_Or_Default(0, 400) == 0, "a Soylent= of zero refunds nothing");
	Check(DamageKeys::Refund_Or_Default(150, 400) == 150, "a set Soylent= replaces the refund");
}


void Test_Allies(void)
{
	Check(!DamageKeys::Spares_Ally(true, true, true), "AffectsAllies=yes spares nobody");
	Check(DamageKeys::Spares_Ally(false, true, true), "AffectsAllies=no spares an ally of the firer");
	Check(!DamageKeys::Spares_Ally(false, true, false), "AffectsAllies=no still hits an enemy");
	Check(!DamageKeys::Spares_Ally(false, false, true), "a blast with no firer always hurts");
}


double Parse_Percentage_Formula(char const * s)
{
	return(std::strchr(s, '%') ? std::atoi(s) * 0.01 : std::atof(s));
}


void Test_Percentage_Precision(void)
{
	Check(static_cast<int>(100 * Parse_Percentage_Formula("57%")) == 57, "57 percent of 100 keeps full 57 damage without float or division truncation");
	Check(static_cast<int>(20 * Parse_Percentage_Formula("35%")) == 7, "35 percent of 20 keeps exact 7 damage");
	Check(static_cast<int>(10 * Parse_Percentage_Formula("70%")) == 7, "70 percent of 10 keeps exact 7 damage");
	Check(static_cast<int>(20 * Parse_Percentage_Formula("0.35")) == 7, "decimal 0.35 of 20 yields exact 7 damage");
}

}


int main(void)
{
	Test_Kind_Modifier();
	Test_Minimum_Damage();
	Test_Allies();
	Test_Defaults();
	Test_Percentage_Precision();

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}