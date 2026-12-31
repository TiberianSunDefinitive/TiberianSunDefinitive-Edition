// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include <functional>
#include <memory>
#include <tuple>

// Copies what a module keeps to itself and a load does not bring back. The function handed out puts the copies there
// again, for the marks of the map editor (liveplayfield.h). A load makes every object anew, so such state may name one by
// its ID, never by a pointer.
template<class... T>
std::function<void()> Keep_State(T &... state)
{
	return [kept = std::make_shared<std::tuple<T...> const>(state...), places = std::tie(state...)]() mutable {places = *kept;};
}
