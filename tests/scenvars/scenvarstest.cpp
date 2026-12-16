/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The arithmetic behind the trigger actions and events that use a variable as a number.

#include "scenvars.h"

#include <cstdio>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


void Test_Scenario_Variables(void)
{
	using namespace ScenVars;
	Check(Apply(OP_ASSIGN, 5, 9) == 9, "assign takes the operand");
	Check(Apply(OP_ADD, 5, 9) == 14 && Apply(OP_SUBTRACT, 5, 9) == -4, "add and subtract");
	Check(Apply(OP_MULTIPLY, 5, 9) == 45, "multiply");
	Check(Apply(OP_DIVIDE, 20, 6) == 3 && Apply(OP_DIVIDE, 20, 0) == 20, "divide, and zero leaves the value");
	Check(Apply(OP_MODULO, 20, 6) == 2 && Apply(OP_MODULO, 20, 0) == 20 && Apply(OP_MODULO, 20, -1) == 0, "modulo, zero leaves the value");
	Check(Apply(OP_NEGATE, 7, 0) == -7, "negate ignores the operand");
	Check(Apply(OP_SHIFT_LEFT, 3, 2) == 12 && Apply(OP_SHIFT_RIGHT, 12, 2) == 3, "shifts");
	Check(Apply(OP_SHIFT_LEFT, 1, 99) == (int)0x80000000u, "a shift count stays within the word");
	Check(Apply(OP_NOT, 0, 0) == -1, "bitwise not");
	Check(Apply(OP_XOR, 6, 3) == 5 && Apply(OP_OR, 6, 3) == 7 && Apply(OP_AND, 6, 3) == 2, "bitwise xor, or, and");
	Check(Apply(OP_MAXIMUM, 6, 3) == 6 && Apply(OP_MINIMUM, 6, 3) == 3, "maximum and minimum");
	Check(Apply(OP_ADD, 2147483647, 1) == (-2147483647 - 1), "overflow wraps");
	Check(Apply(OP_DIVIDE, -2147483647 - 1, -1) == (-2147483647 - 1), "the one overflowing division leaves the value");
	Check(Apply(99, 4, 5) == 4, "an unknown operation leaves the value");
	Check(Compare(CMP_GREATER, 3, 2) && !Compare(CMP_GREATER, 2, 2), "greater than");
	Check(Compare(CMP_LESS, 1, 2) && Compare(CMP_EQUAL, 2, 2) && Compare(CMP_NOT_EQUAL, 1, 2), "less, equal, not equal");
	Check(Compare(CMP_GREATER_EQUAL, 2, 2) && Compare(CMP_LESS_EQUAL, 2, 2), "greater or equal, less or equal");
	Check(Compare(CMP_BIT_AND, 6, 3) && !Compare(CMP_BIT_AND, 4, 3), "bitwise and is true when it leaves bits");
	Check(Compare(CMP_BIT_OR, 1, 0) && !Compare(CMP_BIT_OR, 0, 0), "bitwise or is true when it leaves bits");
	Check(!Compare(CMP_BIT_XOR, 5, 5) && Compare(CMP_BIT_XOR, 5, 4), "bitwise xor is true when it leaves bits");
	Check(!Compare(99, 1, 1), "an unknown comparison is false");
	Check(Compare(CMP_GREATER, -1, -2) && Compare(CMP_LESS, -5, 0), "numbers below zero compare as signed");
	Check(Pick_Between(-2147483647 - 1, 2147483647, 5u) == 5 && Pick_Between(-3, 3, 0) == -3 && Pick_Between(-3, 3, 6) == 3, "a pick covers every range, below zero too");
	Check(Pick_Between(3, 7, 12) == 5 && Pick_Between(7, 3, 0) == 3 && Pick_Between(4, 4, 99) == 4, "a pick stays within its bounds");
}

}


int main(void)
{
	Test_Scenario_Variables();

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
