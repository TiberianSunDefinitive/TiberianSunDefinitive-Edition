// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include <algorithm>
#include <cstdint>

// Advance once per simulation tick for the whole map.
namespace BadlandsFlood {

inline constexpr int ticks_per_second = 15; // OpenTS stimer.h
inline constexpr int full_rain = 1024;
inline constexpr int quiet_rain = 64;
inline constexpr int fill_budget = 2 * ticks_per_second * full_rain;
inline constexpr int warning_ticks = 3 * ticks_per_second;
inline constexpr int closed_ticks = 12 * ticks_per_second;
inline constexpr int drain_ticks = 3 * ticks_per_second;
inline constexpr int rearm_ticks = 8 * ticks_per_second;
static_assert(fill_budget <= 65535 && drain_ticks < closed_ticks);
inline constexpr int damage_interval_ticks = ticks_per_second;
inline constexpr int flood_damage_pct = 8;
inline constexpr int min_flood_damage = 6;

enum class Phase : std::uint16_t { Open, Rising, Closed, Spent };

struct State {
    Phase phase = Phase::Open;
    // Open accumulates rain units. Rising and Closed count ticks. Spent counts quiet ticks.
    int progress = 0;

    constexpr bool closed() const { return phase == Phase::Closed; }
    constexpr bool operator==(State const &) const = default;
};

constexpr State advance(State s, bool badlands, int rain)
{
    if (!badlands) return {};
    rain = std::clamp(rain, 0, full_rain);
    switch (s.phase) {
        case Phase::Open:
            s.progress = rain > quiet_rain ? s.progress + rain : std::max(0, s.progress - full_rain);
            if (s.progress >= fill_budget) return {Phase::Rising, 0};
            break;
        case Phase::Rising:
            if (++s.progress == warning_ticks) return {Phase::Closed, 0};
            break;
        case Phase::Closed:
            if (++s.progress == closed_ticks) return {Phase::Spent, 0};
            break;
        case Phase::Spent:
            s.progress = rain <= quiet_rain ? s.progress + 1 : 0;
            if (s.progress == rearm_ticks) return {};
            break;
    }
    return s;
}

// Supply the same visible high-water interval to both renderers, even with particles off.
constexpr int water_level(State s)
{
    if (s.phase == Phase::Rising) return (s.progress + 1) * full_rain / warning_ticks;
    if (s.closed()) return std::min(drain_ticks, closed_ticks - s.progress) * full_rain / drain_ticks;
    return 0;
}

constexpr bool damage_tick(State s)
{
    return s.closed() && s.progress > 0 && (s.progress % damage_interval_ticks) == 0;
}

constexpr int flood_damage(int max_strength)
{
    if (max_strength <= 0) return 0;
    int const scaled = (max_strength * flood_damage_pct + 99) / 100;
    return scaled > min_flood_damage ? scaled : min_flood_damage;
}

// Zero is dry.
constexpr std::uint32_t snapshot(State s)
{
    return (static_cast<std::uint32_t>(s.phase) << 16) | static_cast<std::uint32_t>(s.progress);
}

constexpr bool restore(std::uint32_t word, State &out)
{
    constexpr int limits[] = {fill_budget, warning_ticks, closed_ticks, rearm_ticks};
    unsigned const phase = word >> 16;
    int const progress = word & 65535;
    if (phase > static_cast<unsigned>(Phase::Spent) || progress >= limits[phase]) return false;
    out = {static_cast<Phase>(phase), progress};
    return true;
}

// Match the exact slot in DBANK -> SHORE or DBED -> WATER. Dry type 14 alone
// includes the beach. Underlying terrain stays unchanged by resource overlays.
constexpr bool channel(bool in_dry_set, int dry_type, int wet_twin_type)
{
    return in_dry_set && dry_type == 14 && wet_twin_type == 9;
}

enum class Surface { Land, Channel, BridgeDeck, Air };
struct Site {
    Surface surface = Surface::Land;
    int steps_to_bank = 0; // Positive shortest distance along legal exits, zero if unreachable.
};

// An additional veto after ordinary movement checks. Use an empty source for
// placements and landings. Only an occupant may stand or walk toward a bank.
constexpr bool blocks(State s, Site from, Site to, bool same_occupied_site = false)
{
    if (!s.closed() || to.surface != Surface::Channel) return false;
    if (from.surface != Surface::Channel) return true;
    if (same_occupied_site) return false;
    return !(to.steps_to_bank > 0 && to.steps_to_bank < from.steps_to_bank);
}

} // namespace BadlandsFlood
