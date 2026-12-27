/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#ifndef LEAVERUBBLE_H
#define LEAVERUBBLE_H

namespace LeaveRubble {

inline constexpr int Rubble_Frame_Index = 2;
inline constexpr int Rubble_Min_Frame_Count = 6;
inline constexpr int Occupy_Building_Bit = 0x80;

inline constexpr bool Should_Convert_On_Death(bool leave_rubble, bool is_rubble)
{
	return(leave_rubble && !is_rubble);
}

inline constexpr int Rubble_Frame(int frame_count)
{
	if (frame_count >= Rubble_Min_Frame_Count) {
		return(Rubble_Frame_Index);
	}
	if (frame_count >= 4) {
		return(1);
	}
	return(0);
}

inline constexpr bool Blocks_Build(bool is_rubble)
{
	return(is_rubble);
}

inline constexpr bool Blocks_Vehicles(bool is_rubble)
{
	return(is_rubble);
}

inline constexpr bool Allows_Infantry(bool is_rubble)
{
	return(is_rubble);
}

inline constexpr bool Is_Interactive(bool is_rubble)
{
	return(!is_rubble);
}

inline constexpr int Mask_Occupy_For_Foot(bool is_foot_ground, bool has_rubble, int composite)
{
	if (is_foot_ground && has_rubble) {
		return(composite & ~Occupy_Building_Bit);
	}
	return(composite);
}

}

#endif
