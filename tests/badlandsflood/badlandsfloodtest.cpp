// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "badlandsflood.h"
#include <array>
#include <cstdlib>
#include <iostream>
#include <queue>
#include <stdexcept>
#include <string>

using namespace BadlandsFlood;

void check(bool ok, std::string const &what)
{
    if (!ok) throw std::runtime_error(what);
}

// The haul track crosses a three-cell wash. An elevated span six steps
// out of the way is the only other route to the pit floor.
int route(State s, bool bridge)
{
    constexpr int width = 7, height = 5;
    constexpr int start = 3 * width, pit = start + width - 1;
    auto site = [bridge](int i) -> Site {
        int x = i % width;
        if (x < 2 || x > 4) return {};
        if (bridge && i < width) return {Surface::BridgeDeck};
        return {Surface::Channel, x == 3 ? 2 : 1};
    };
    std::array<int, width * height> dist{};
    dist.fill(-1);
    std::queue<int> queue;
    dist[start] = 0;
    queue.push(start);
    while (!queue.empty()) {
        int i = queue.front();
        queue.pop();
        for (int j : {i - width, i - 1, i + 1, i + width}) {
            if (j < 0 || j >= width * height || dist[j] >= 0) continue;
            if (std::abs(j - i) == 1 && i / width != j / width) continue;
            if (blocks(s, site(i), site(j))) continue;
            queue.push(j);
            dist[j] = dist[i] + 1;
        }
    }
    return dist[pit];
}

void test_gate()
{
    State const flood{Phase::Closed, 0};
    Site const centre{Surface::Channel, 2}, edge{Surface::Channel, 1};
    Site const trapped{Surface::Channel}, deck{Surface::BridgeDeck}, air{Surface::Air};
    check(!blocks(flood, centre, centre, true) && !blocks(flood, trapped, trapped, true), "occupied cell");
    check(!blocks(flood, centre, edge) && !blocks(flood, edge, {}), "exit to high ground");
    check(blocks(flood, edge, centre) && blocks(flood, edge, edge), "no deeper or lateral entry");
    check(blocks(flood, {}, centre) && blocks(flood, centre, trapped), "no placement or unreachable exit");
    check(!blocks(flood, {}, deck) && blocks(flood, deck, edge), "bridge surface separated");
    check(!blocks(flood, {}, air) && blocks(flood, air, edge), "flight and landing separated");
    check(route(flood, true) == 12 && route(flood, false) == -1, "flooded crossing");
    check(route({}, false) == 6, "normal crossing");
    check(channel(true,14,9) && !channel(false,14,9) && !channel(true,14,10)
          && !channel(true,15,15) && !channel(true,13,13), "river subcells");
}

void test_rain()
{
    State s{};
    for (int i = 0; i < 29; ++i) {
        s = advance(s, true, 4096);
        check(s.phase == Phase::Open, "premature flash flood");
    }
    State drizzle = s;
    for (int i = 0; i < 30; ++i) drizzle = advance(drizzle, true, -20);
    check(drizzle == State{}, "dry interval should discharge partial rain");
    for (int i = 0; i < 74; ++i) drizzle = advance(drizzle, true, 420);
    check(drizzle.phase == Phase::Rising && drizzle.progress == 0, "sustained light rain");

    int level = 0;
    for (int i = 0; i < 45; ++i) {
        s = advance(s, true, i ? 0 : 1024);
        check(s.phase == Phase::Rising && !blocks(s, {}, {Surface::Channel}), "warning remains open");
        check(water_level(s) > level, "water should rise during warning");
        level = water_level(s);
    }
    for (int i = 0; i < 180; ++i) {
        s = advance(s, true, 1024);
        check(s.closed() && water_level(s) > 0, "closure duration");
        check(i < 135 ? water_level(s) == 1024 : water_level(s) <= level, "crest and drainage");
        level = water_level(s);
    }
    for (int i = 0; i < 3000; ++i) {
        s = advance(s, true, 1024);
        check(!s.closed() && water_level(s) == 0, "one pulse per storm");
    }
    check(route(s, false) == 6, "reopened track");
    for (int i = 0; i < 119; ++i) s = advance(s, true, 0);
    check(s.phase == Phase::Spent, "short break does not rearm");
    s = advance(s, true, 420);
    check(s.progress == 0, "quiet ticks must be consecutive");
    for (int i = 0; i < 120; ++i) s = advance(s, true, 0);
    check(s == State{}, "rearmed after eight seconds");
}

void test_replay()
{
    State reference{}, resumed{}, other{};
    int transitions = 0;
    for (int frame = 0; frame < 1000; ++frame) {
        int rain = frame < 150 ? 420 : (frame >= 440 && frame < 760 ? 750 : 0);
        bool was_closed = reference.closed();
        reference = advance(reference, true, rain);
        transitions += reference.closed() != was_closed;
        other = advance(other, false, rain);
        check(other == State{} && !blocks(other, {}, {Surface::Channel}), "unrelated theatre");
        std::uint32_t word = snapshot(resumed);
        resumed = {};
        check(restore(word, resumed), "load valid flood state");
        resumed = advance(resumed, true, rain);
        check(resumed == reference && route(resumed, true) == route(reference, true), "save/replay divergence");
        check(advance(resumed, false, rain) == State{}, "changing theatre clears state");
    }
    check(transitions == 4, "exactly two close/reopen events");
    State keep{Phase::Closed, 5};
    check(!restore(0xffff0000u, keep) && !restore(0x000200b4u, keep) && keep == State{Phase::Closed, 5},
          "reject corrupt phase or timer without mutating state");
}

void test_damage()
{
    check(!damage_tick(State{Phase::Open, 15}), "open wash must not damage");
    check(!damage_tick(State{Phase::Rising, 15}), "rising wash must not damage");
    check(!damage_tick(State{Phase::Spent, 15}), "spent wash must not damage");
    check(!damage_tick(State{Phase::Closed, 0}), "progress 0 must not damage");
    int fires = 0;
    for (int p = 0; p < closed_ticks; ++p) {
        if (damage_tick(State{Phase::Closed, p})) {
            check(p > 0 && (p % ticks_per_second) == 0, "damage tick alignment");
            ++fires;
        }
    }
    check(fires == 11, "expected 11 damage ticks during closed wash");
    check(flood_damage(0) == 0, "zero hp damage");
    check(flood_damage(-10) == 0, "negative hp damage");
    check(flood_damage(50) == 6, "min floor damage");
    check(flood_damage(125) == 10, "125 hp damage");
    check(flood_damage(400) == 32, "400 hp damage");
    check(flood_damage(1000) == 80, "1000 hp damage");
}

int main() try
{
    test_gate();
    test_rain();
    test_replay();
    test_damage();
    std::cout << "Passed timing, egress, deck, landing, dry route, theatre, save, replay and damage checks.\n";
    return 0;
} catch (std::exception const &error) {
    std::cerr << error.what() << '\n';
    return 1;
}
