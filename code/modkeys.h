/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cctype>

namespace ModKeys {

inline constexpr char const * KEY_FORCE_MOVE = "ForceMove";
inline constexpr char const * KEY_FORCE_ATTACK = "ForceAttack";
inline constexpr char const * KEY_SELECT = "Select";
inline constexpr char const * KEY_QUEUE_MOVE = "QueueMove";

inline constexpr bool Is_Valid_Binding(int raw) noexcept
{
	return raw > 0 && raw <= 0xFFFF && (raw & 0xFF) != 0;
}

inline bool Equals_Ignore_Case(char const * a, char const * b) noexcept
{
	if (a == nullptr || b == nullptr) {
		return false;
	}
	while (*a != '\0' && *b != '\0') {
		unsigned char const ca = static_cast<unsigned char>(*a++);
		unsigned char const cb = static_cast<unsigned char>(*b++);
		if (std::tolower(ca) != std::tolower(cb)) {
			return false;
		}
	}
	return *a == '\0' && *b == '\0';
}

inline bool Is_Modifier_Entry(char const * name) noexcept
{
	return Equals_Ignore_Case(name, KEY_FORCE_MOVE)
		|| Equals_Ignore_Case(name, KEY_FORCE_ATTACK)
		|| Equals_Ignore_Case(name, KEY_SELECT)
		|| Equals_Ignore_Case(name, KEY_QUEUE_MOVE);
}

template <typename KeyT>
inline bool Apply_Entry(int raw, KeyT & k1, KeyT & k2) noexcept
{
	if (!Is_Valid_Binding(raw)) {
		return false;
	}
	k1 = static_cast<KeyT>(raw);
	k2 = static_cast<KeyT>(raw);
	return true;
}

template <typename KeyT>
inline bool Apply_Named_Entry(
	char const * name,
	int raw,
	KeyT & fm1,
	KeyT & fm2,
	KeyT & fa1,
	KeyT & fa2,
	KeyT & sel1,
	KeyT & sel2,
	KeyT & qm1,
	KeyT & qm2) noexcept
{
	if (Equals_Ignore_Case(name, KEY_FORCE_MOVE)) {
		Apply_Entry(raw, fm1, fm2);
		return true;
	}
	if (Equals_Ignore_Case(name, KEY_FORCE_ATTACK)) {
		Apply_Entry(raw, fa1, fa2);
		return true;
	}
	if (Equals_Ignore_Case(name, KEY_SELECT)) {
		Apply_Entry(raw, sel1, sel2);
		return true;
	}
	if (Equals_Ignore_Case(name, KEY_QUEUE_MOVE)) {
		Apply_Entry(raw, qm1, qm2);
		return true;
	}
	return false;
}

}
