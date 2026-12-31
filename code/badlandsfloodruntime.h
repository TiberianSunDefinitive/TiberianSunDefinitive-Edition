// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include "speed.hh"
#include <cstdint>

class Cell;
class CellClass;
class CRCEngine;
class FootClass;

namespace BadlandsFlood {

void Reset();
void Rebuild_Channel_Map();
void Invalidate_Exits(Cell const & cell);
void Advance_Tick();
std::uint32_t Snapshot();
void Restore(std::uint32_t word);
void Compute_CRC(CRCEngine & crc);
int Water_Level();
int Draw_Twin(Cell const & cell);
int Wet_Twin(CellClass const & cell);
bool Is_Channel_Cell(Cell const & cell);
bool Is_Stranded(FootClass const & foot);
bool Is_Closed(Cell const & cell);
bool Blocks_Move(Cell const & from, Cell const & to, SpeedType loco, bool on_bridge_from, bool on_bridge_to, bool same_occupied_site);
bool Blocks_Entry(FootClass const & foot, CellClass const & to, CellClass const * source, int height, bool deck);

}
