/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The arithmetic of the numeric scenario variables behind the Vinifera trigger actions that
// modify a global or local and the events that compare one. Every result is the same on every
// machine: whole-number overflow wraps and a shift count is kept within the word.

#pragma once

namespace ScenVars {

/// <summary>
/// The operation types of the Modify Global and Modify Local actions, numbered as Vinifera numbers them.
/// </summary>
enum Operation {
	OP_ASSIGN = 0,
	OP_ADD,
	OP_SUBTRACT,
	OP_MULTIPLY,
	OP_DIVIDE,
	OP_MODULO,
	OP_NEGATE,
	OP_SHIFT_LEFT,
	OP_SHIFT_RIGHT,
	OP_NOT,
	OP_XOR,
	OP_OR,
	OP_AND,
	OP_MAXIMUM,
	OP_MINIMUM,
	OP_COUNT
};


/// <summary>
/// The comparison types of the compare events, numbered as Vinifera numbers them. The last three
/// are true when the bitwise result is not zero.
/// </summary>
enum Comparison {
	CMP_GREATER = 0,
	CMP_LESS,
	CMP_EQUAL,
	CMP_NOT_EQUAL,
	CMP_GREATER_EQUAL,
	CMP_LESS_EQUAL,
	CMP_BIT_AND,
	CMP_BIT_OR,
	CMP_BIT_XOR,
	CMP_COUNT
};


/// <summary>
/// The value a variable takes when the operation is applied with the operand. Dividing or taking
/// a remainder by zero, and an unknown operation, leave the variable as it was.
/// </summary>
inline int Apply(int operation, int current, int operand)
{
	unsigned int const a = (unsigned int)current;
	unsigned int const b = (unsigned int)operand;
	int const shift = operand < 0 ? 0 : (operand > 31 ? 31 : operand);

	switch (operation) {
		case OP_ASSIGN: return(operand);
		case OP_ADD: return((int)(a + b));
		case OP_SUBTRACT: return((int)(a - b));
		case OP_MULTIPLY: return((int)(a * b));
		case OP_DIVIDE:
			if (operand == 0 || (current == (-2147483647 - 1) && operand == -1)) {
				return(current);
			}
			return(current / operand);
		case OP_MODULO:
			if (operand == 0 || operand == -1) {
				return(operand == -1 ? 0 : current);
			}
			return(current % operand);
		case OP_NEGATE: return((int)(0u - a));
		case OP_SHIFT_LEFT: return((int)(a << shift));
		case OP_SHIFT_RIGHT: return(current >> shift);
		case OP_NOT: return(~current);
		case OP_XOR: return(current ^ operand);
		case OP_OR: return(current | operand);
		case OP_AND: return(current & operand);
		case OP_MAXIMUM: return(current > operand ? current : operand);
		case OP_MINIMUM: return(current < operand ? current : operand);
		default: break;
	}
	return(current);
}


/// <summary>
/// Whether the comparison holds between the variable and the other value. An unknown comparison is false.
/// </summary>
inline bool Compare(int comparison, int value, int other)
{
	switch (comparison) {
		case CMP_GREATER: return(value > other);
		case CMP_LESS: return(value < other);
		case CMP_EQUAL: return(value == other);
		case CMP_NOT_EQUAL: return(value != other);
		case CMP_GREATER_EQUAL: return(value >= other);
		case CMP_LESS_EQUAL: return(value <= other);
		case CMP_BIT_AND: return((value & other) != 0);
		case CMP_BIT_OR: return((value | other) != 0);
		case CMP_BIT_XOR: return((value ^ other) != 0);
		default: break;
	}
	return(false);
}


/// <summary>
/// A whole number from low to high inclusive picked from a roll; reversed bounds are put in order.
/// </summary>
inline int Pick_Between(int low, int high, unsigned int roll)
{
	if (high < low) {
		int const swap = low;
		low = high;
		high = swap;
	}
	unsigned int const span = (unsigned int)high - (unsigned int)low + 1u;
	return(span == 0u ? (int)roll : (int)((unsigned int)low + roll % span));
}

}
