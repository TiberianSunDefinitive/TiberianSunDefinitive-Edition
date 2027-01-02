/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "facing.hh"
#include "halfcliff.h"
#include "overlay.hh"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>

/*
 * Expanded monorail / elevated rail system (including Tokyo Blue-Zone extensions):
 *   - Elevated monorail overlays at Half Cliff height (+2 levels, OVERLAY_ELEVRAIL_HALF)
 *     and Max Cliff height (+4 levels, OVERLAY_ELEVRAIL_MAX), with 44 frames per deck:
 *       0..11   : 4 straights + 8 curves (matching TRACKS01..12)
 *       12..23  : damaged states for 0..11
 *       24..25  : level elevated X-crossings (24: EW x NS '+', 25: NW-SE x NE-SW 'x')
 *       26..33  : 8 Y-switches / diverging turnouts
 *       34..37  : 4 cardinal terminal buffer stops (34=E, 35=W, 36=S, 37=N dead-end)
 *       38..41  : 4 station platform-deck edge spans (38..39 EW, 40..41 NS)
 *       42..43  : 2 acoustic-hood weather-shielded viaduct spans (42 EW, 43 NS)
 *   - Modular transition ramps (OVERLAY_ELEVRAIL_RAMP): 8 climb directions
 *     (0=E, 1=W, 2=S, 3=N, 4=SE, 5=SW, 6=NE, 7=NW) x 8 smooth parabolic-tangent steps
 *     (0..3: 4-cell 0->2 ground-to-half; 4..7: 4-cell 2->4 half-to-max, max grade 2/3 L/cell) = 64 frames.
 *   - Standalone pillars (TerrainTypeClass::IsRailPillar) placeable indiscriminately on
 *     land, slopes, roads, water, and beneath elevated rail decks.
 *   - Eight fixed rail tunnel entrance tile sets stored in HalfCliff::FURTHER_SETS
 *     (sets 215..222, tiles 6740..6819): Styles A/B/C Max & Half + Tokyo Style D Max & Half.
 */
namespace ElevRail
{
	inline constexpr int HALF_LEVELS = 2;				// Matches HalfCliff::LEVELS.
	inline constexpr int MAX_LEVELS = 4;				// Matches BRIDGE_CELL_HEIGHT.
	inline constexpr int TRACK_SHAPES = 12;				// 4 straights + 8 curves (matching TRACKS01..12).
	inline constexpr int DECK_DAMAGED_FIRST = 12;
	inline constexpr int DECK_DAMAGED_COUNT = 12;
	inline constexpr int DECK_CROSSING_FIRST = 24;
	inline constexpr int DECK_CROSSING_COUNT = 2;		// 24: EW x NS, 25: NW-SE x NE-SW.
	inline constexpr int DECK_SWITCH_FIRST = 26;
	inline constexpr int DECK_SWITCH_COUNT = 8;			// 26..33: Y-turnouts.
	inline constexpr int DECK_BUFFER_FIRST = 34;
	inline constexpr int DECK_BUFFER_COUNT = 4;			// 34=E, 35=W, 36=S, 37=N dead-end stops.
	inline constexpr int DECK_PLATFORM_FIRST = 38;
	inline constexpr int DECK_PLATFORM_COUNT = 4;		// 38..39 EW, 40..41 NS platform edge.
	inline constexpr int DECK_HOOD_FIRST = 42;
	inline constexpr int DECK_HOOD_COUNT = 2;			// 42 EW, 43 NS acoustic hood.
	inline constexpr int DECK_FRAME_COUNT = 44;

	inline constexpr int RAMP_DIRS = 8;					// 0=E, 1=W, 2=S, 3=N, 4=SE, 5=SW, 6=NE, 7=NW.
	inline constexpr int RAMP_STEPS = 8;				// 0..3: 4-cell 0->2 (ground->half); 4..7: 4-cell 2->4 (half->max).
	inline constexpr int RAMP_FRAMES = RAMP_DIRS * RAMP_STEPS;

	// Fixed rail tunnel geometry constants; set IDs and tile ranges live in HalfCliff::FURTHER_SETS (215..222, 6740..6819).
	inline constexpr int TUNNEL_STYLE_COUNT = 4;		// A: Corrugated Arch, B: Blast Bunker, C: Rock-Cut, D: Tokyo Acoustic/Concrete.
	inline constexpr int TUNNEL_TILES_PER_SET = 4;		// 4 cardinal facings (0=Back-EW, 1=Back-NS, 2=Front-EW, 3=Front-NS).
	inline constexpr int TUNNEL_MOUTH_SUBTILE = 4;		// Center cell (1, 1) of the compact 3x3 rail tunnel block.

	/// Returns true for any elevated monorail overlay (half deck, max deck, or transition ramp).
	inline constexpr bool Is_Elevated_Rail(OverlayType ov)
	{
		return(ov == OVERLAY_ELEVRAIL_HALF || ov == OVERLAY_ELEVRAIL_MAX || ov == OVERLAY_ELEVRAIL_RAMP);
	}

	/// Returns true for flat elevated monorail deck overlays (half +2 or max +4).
	inline constexpr bool Is_Elevated_Deck(OverlayType ov)
	{
		return(ov == OVERLAY_ELEVRAIL_HALF || ov == OVERLAY_ELEVRAIL_MAX);
	}

	/// Returns true for elevated monorail transition ramp overlays.
	inline constexpr bool Is_Elevated_Ramp(OverlayType ov)
	{
		return(ov == OVERLAY_ELEVRAIL_RAMP);
	}

	/// Returns true when deck OverlayData is a curved track piece (TRACKS05..12 -> frames 4..11) or Y-switch (26..33).
	inline constexpr bool Is_Curve_Deck_Data(unsigned char data)
	{
		return((data >= 4 && data <= 11) || (data >= DECK_SWITCH_FIRST && data < DECK_SWITCH_FIRST + DECK_SWITCH_COUNT));
	}

	/// Returns true when deck OverlayData is a damaged rail segment (frames 12..23).
	inline constexpr bool Is_Damaged_Deck_Data(unsigned char data)
	{
		return(data >= DECK_DAMAGED_FIRST && data < DECK_DAMAGED_FIRST + DECK_DAMAGED_COUNT);
	}

	/// Returns true when deck OverlayData is an elevated X-crossing (frames 24..25).
	inline constexpr bool Is_X_Crossing_Deck_Data(unsigned char data)
	{
		return(data >= DECK_CROSSING_FIRST && data < DECK_CROSSING_FIRST + DECK_CROSSING_COUNT);
	}

	/// Returns true when deck OverlayData is an elevated Y-switch turnout (frames 26..33).
	inline constexpr bool Is_Y_Switch_Deck_Data(unsigned char data)
	{
		return(data >= DECK_SWITCH_FIRST && data < DECK_SWITCH_FIRST + DECK_SWITCH_COUNT);
	}

	/// Returns true when deck OverlayData is a terminal buffer stop (frames 34..37).
	inline constexpr bool Is_Buffer_Deck_Data(unsigned char data)
	{
		return(data >= DECK_BUFFER_FIRST && data < DECK_BUFFER_FIRST + DECK_BUFFER_COUNT);
	}

	/// Returns true ONLY for monorail-only tunnel sets RTUNA..C / HRTUNA..C (Sets 215..220).
	/// Style D Tokyo rail tunnels TKTUND / HKTUND (Sets 221..222) return false so JR twin-rail
	/// lines through Style D tunnels are never falsely classified as monorail trough (N-04).
	inline constexpr bool Is_Monorail_Only_Tunnel_Further(int further)
	{
		return(further >= HalfCliff::FURTHER_ERAIL_TUNA_MAX && further <= HalfCliff::FURTHER_ERAIL_TUNC_HALF);
	}

	/// Extracts ramp climb direction (0=E:+X, 1=W:-X, 2=S:+Y, 3=N:-Y, 4=SE, 5=SW, 6=NE, 7=NW) from OverlayData.
	inline constexpr int Ramp_Direction(unsigned char data)
	{
		return((static_cast<int>(data) / RAMP_STEPS) & 7);
	}

	/// Extracts ramp elevation step (0..3: ground->half; 4..7: half->max) from OverlayData.
	inline constexpr int Ramp_Step(unsigned char data)
	{
		return(static_cast<int>(data) % RAMP_STEPS);
	}

	/// Packs climb direction (0..7) and elevation step (0..7) into OverlayData (0..63).
	inline constexpr unsigned char Pack_Ramp_Data(int dir, int step)
	{
		return(static_cast<unsigned char>(((dir & 7) * RAMP_STEPS) + (step & 7)));
	}

	/// Returns the discrete deck height offset in elevation levels above cell ground (0 if not elevated rail).
	inline constexpr int Deck_Height_Levels(OverlayType ov, unsigned char data)
	{
		if (ov == OVERLAY_ELEVRAIL_HALF) {
			return(HALF_LEVELS);
		}
		if (ov == OVERLAY_ELEVRAIL_MAX) {
			return(MAX_LEVELS);
		}
		if (ov == OVERLAY_ELEVRAIL_RAMP) {
			return((Ramp_Step(data) / 2) + 1);
		}
		return(0);
	}

	/// Deterministic integer-interpolated elevation offset (in leptons above ground) on a 4-cell
	/// parabolic-tangent-parabolic ramp (0-deg tangent at endpoints, steady 2/3 LEVEL/cell mid-grade).
	/// sub_x and sub_y are cell-local lepton offsets in [0..255].
	inline constexpr int Ramp_Z_Offset_Leptons(unsigned char data, int sub_x, int sub_y, int level_lepton_h)
	{
		int const sx = std::clamp(sub_x, 0, 255);
		int const sy = std::clamp(sub_y, 0, 255);
		int const dir = Ramp_Direction(data);
		int const step = Ramp_Step(data);
		int frac = 0;
		switch (dir) {
			case 0: frac = sx; break;							// climbs toward +X (East)
			case 1: frac = 255 - sx; break;						// climbs toward -X (West)
			case 2: frac = sy; break;							// climbs toward +Y (South)
			case 3: frac = 255 - sy; break;						// climbs toward -Y (North)
			case 4: frac = (sx + sy) / 2; break;				// climbs toward +X,+Y (SE)
			case 5: frac = ((255 - sx) + sy) / 2; break;		// climbs toward -X,+Y (SW)
			case 6: frac = (sx + (255 - sy)) / 2; break;		// climbs toward +X,-Y (NE)
			case 7: frac = ((255 - sx) + (255 - sy)) / 2; break;// climbs toward -X,-Y (NW)
			default: break;
		}
		int const base_levels = (step / 4) * 2;
		std::int64_t const x = static_cast<std::int64_t>(step % 4) * 256 + frac; // 0..1023 across 4 cells
		std::int64_t const L = static_cast<std::int64_t>(level_lepton_h);
		std::int64_t local_lep = 0;
		if (x <= 256) {
			// Cell 0 parabolic sag: (1/3) * (x/256)^2 * L
			local_lep = (x * x * L) / (3LL * 256LL * 256LL);
		} else if (x <= 768) {
			// Cells 1..2 steady 2/3 L/cell tangent: (1/3 + 2/3 * ((x-256)/256)) * L
			local_lep = ((2LL * x - 256LL) * L) / (3LL * 256LL);
		} else {
			// Cell 3 parabolic crest: (2 - (1/3) * ((1024-x)/256)^2) * L
			std::int64_t const d = 1024LL - x;
			local_lep = ((6LL * 256LL * 256LL - d * d) * L) / (3LL * 256LL * 256LL);
		}
		return(static_cast<int>(base_levels * L + local_lep));
	}

	/// Returns the continuous elevation offset (in leptons above cell ground) for any elevated rail overlay.
	inline constexpr int Z_Offset_Leptons(OverlayType ov, unsigned char data, int sub_x, int sub_y, int level_lepton_h)
	{
		if (ov == OVERLAY_ELEVRAIL_HALF) {
			return(HALF_LEVELS * level_lepton_h);
		}
		if (ov == OVERLAY_ELEVRAIL_MAX) {
			return(MAX_LEVELS * level_lepton_h);
		}
		if (ov == OVERLAY_ELEVRAIL_RAMP) {
			return(Ramp_Z_Offset_Leptons(data, sub_x, sub_y, level_lepton_h));
		}
		return(0);
	}

	/// Returns the visual draw lift in 1x pixels above cell ground for Draw_Overlay / Overlay_Draw_Offset.
	/// ERAILH lifts +2 levels, ERAILM lifts +4 levels, ERAILR bakes its ramp elevation into its centered 144x192 sprite.
	inline constexpr int Overlay_Visual_Lift_Levels(OverlayType ov)
	{
		if (ov == OVERLAY_ELEVRAIL_HALF) {
			return(HALF_LEVELS);
		}
		if (ov == OVERLAY_ELEVRAIL_MAX) {
			return(MAX_LEVELS);
		}
		return(0);
	}

	/// Exact 8-heading edge bitmask (FacingType bits: 0=N, 1=NE, 2=E, 3=SE, 4=S, 5=SW, 6=W, 7=NW)
	/// for all 44 elevated deck frames and 32 ramp frames. Used by RailTraffic::Build_Track_Graph().
	inline constexpr std::uint8_t Track_Allowed_Dirs(OverlayType ov, unsigned char data)
	{
		auto bit = [](int h) -> std::uint8_t { return static_cast<std::uint8_t>(1u << (h & 7)); };

		if (ov == OVERLAY_ELEVRAIL_RAMP) {
			switch (Ramp_Direction(data)) {
				case 0:
				case 1: return static_cast<std::uint8_t>(bit(2) | bit(6));	// E <-> W
				case 2:
				case 3: return static_cast<std::uint8_t>(bit(0) | bit(4));	// N <-> S
				case 4:
				case 7: return static_cast<std::uint8_t>(bit(3) | bit(7));	// SE <-> NW
				case 5:
				case 6: return static_cast<std::uint8_t>(bit(1) | bit(5));	// NE <-> SW
				default: return 0u;
			}
		}

		if (!Is_Elevated_Deck(ov)) {
			return 0u;
		}

		int const d = static_cast<int>(data);
		switch (d) {
			// 0..11: exact TRACKS01..12 bijection (matching RMGRails::Piece_Edges(d + 1)).
			case 0:  return static_cast<std::uint8_t>(bit(3) | bit(7));	// NW <-> SE
			case 1:  return static_cast<std::uint8_t>(bit(1) | bit(5));	// NE <-> SW
			case 2:  return static_cast<std::uint8_t>(bit(0) | bit(4));	// N  <-> S
			case 3:  return static_cast<std::uint8_t>(bit(2) | bit(6));	// E  <-> W
			case 4:  return static_cast<std::uint8_t>(bit(0) | bit(3));	// N  <-> SE
			case 5:  return static_cast<std::uint8_t>(bit(3) | bit(6));	// SE <-> W
			case 6:  return static_cast<std::uint8_t>(bit(2) | bit(7));	// E  <-> NW
			case 7:  return static_cast<std::uint8_t>(bit(4) | bit(7));	// S  <-> NW
			case 8:  return static_cast<std::uint8_t>(bit(0) | bit(5));	// N  <-> SW
			case 9:  return static_cast<std::uint8_t>(bit(2) | bit(5));	// E  <-> SW
			case 10: return static_cast<std::uint8_t>(bit(1) | bit(6));	// NE <-> W
			case 11: return static_cast<std::uint8_t>(bit(1) | bit(4));	// NE <-> S

			// 12..23: damaged segments are impassable.
			case 12: case 13: case 14: case 15: case 16: case 17:
			case 18: case 19: case 20: case 21: case 22: case 23:
				return 0u;

			// 24..25: X-crossings.
			case 24: return static_cast<std::uint8_t>(bit(0) | bit(2) | bit(4) | bit(6));	// '+' EW x NS
			case 25: return static_cast<std::uint8_t>(bit(1) | bit(3) | bit(5) | bit(7));	// 'x' diag x diag

			// 26..33: 8 Y-switches / diverging turnouts (main axis + 45-degree branch).
			case 26: return static_cast<std::uint8_t>(bit(2) | bit(6) | bit(1));	// W-E + NE
			case 27: return static_cast<std::uint8_t>(bit(2) | bit(6) | bit(3));	// W-E + SE
			case 28: return static_cast<std::uint8_t>(bit(2) | bit(6) | bit(7));	// E-W + NW
			case 29: return static_cast<std::uint8_t>(bit(2) | bit(6) | bit(5));	// E-W + SW
			case 30: return static_cast<std::uint8_t>(bit(0) | bit(4) | bit(3));	// N-S + SE
			case 31: return static_cast<std::uint8_t>(bit(0) | bit(4) | bit(5));	// N-S + SW
			case 32: return static_cast<std::uint8_t>(bit(0) | bit(4) | bit(1));	// S-N + NE
			case 33: return static_cast<std::uint8_t>(bit(0) | bit(4) | bit(7));	// S-N + NW

			// 34..37: cardinal terminal buffer stops (E/W/S/N bumper -> entry from opposite edge).
			case 34: return bit(6);		// East end stop (enter from W)
			case 35: return bit(2);		// West end stop (enter from E)
			case 36: return bit(0);		// South end stop (enter from N)
			case 37: return bit(4);		// North end stop (enter from S)

			// 38..41: station platform-deck edge spans; 42..43: acoustic-hood viaduct spans.
			case 38:
			case 39:
			case 42: return static_cast<std::uint8_t>(bit(2) | bit(6));	// E <-> W
			case 40:
			case 41:
			case 43: return static_cast<std::uint8_t>(bit(0) | bit(4));	// N <-> S

			default: return 0u;
		}
	}

	/// Returns true when deck/ramp overlay data represents a straight piece (for crossing/routing heuristics).
	inline constexpr bool Is_Straight_Deck_Data(unsigned char data)
	{
		return(data <= 3 || (data >= DECK_PLATFORM_FIRST && data < DECK_FRAME_COUNT));
	}

	/// Returns true if a train moving between discrete levels `from_lvl` and `to_lvl` can step across a cell boundary.
	inline constexpr bool Can_Train_Step_Height(int from_lvl, int to_lvl)
	{
		int const diff = from_lvl - to_lvl;
		return(diff >= -1 && diff <= 1);
	}

	/// Returns the tunnel entrance facing for index 0..3 inside any of the 8 rail tunnel sets (matches stock Tunnels).
	inline constexpr FacingType Tunnel_Facing(int index_in_set)
	{
		switch (index_in_set) {
			case 0: return(FACING_E);
			case 1: return(FACING_S);
			case 2: return(FACING_W);
			case 3: return(FACING_N);
			default: return(FACING_NONE);
		}
	}

	/// Returns the roof depth (4 for Max rail tunnels RTTOP[A-C]01..04 & TKTOPD01..04,
	/// 2 for Half HRTOP[A-C]01..04 & HKTOPD01..04, 0 otherwise) and outputs roof kind (1 = back 01/02, 2 = front 03/04).
	inline int Rail_Tunnel_Roof_Depth(char const * name, int & out_kind)
	{
		out_kind = 0;
		if (name == nullptr) {
			return(0);
		}
		auto up = [](char c) -> char {
			return(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
		};
		int depth = 0;
		bool valid_style = false;
		if (up(name[0]) == 'R' && up(name[1]) == 'T' && up(name[2]) == 'T' && up(name[3]) == 'O' && up(name[4]) == 'P') {
			depth = MAX_LEVELS;
			char const s = up(name[5]);
			valid_style = (s == 'A' || s == 'B' || s == 'C');
		} else if (up(name[0]) == 'H' && up(name[1]) == 'R' && up(name[2]) == 'T' && up(name[3]) == 'O' && up(name[4]) == 'P') {
			depth = HALF_LEVELS;
			char const s = up(name[5]);
			valid_style = (s == 'A' || s == 'B' || s == 'C');
		} else if (up(name[0]) == 'T' && up(name[1]) == 'K' && up(name[2]) == 'T' && up(name[3]) == 'O' && up(name[4]) == 'P') {
			depth = MAX_LEVELS;
			valid_style = (up(name[5]) == 'D');
		} else if (up(name[0]) == 'H' && up(name[1]) == 'K' && up(name[2]) == 'T' && up(name[3]) == 'O' && up(name[4]) == 'P') {
			depth = HALF_LEVELS;
			valid_style = (up(name[5]) == 'D');
		}
		if (!valid_style || name[6] != '0' || name[7] == '\0' || name[8] != '\0') {
			return(0);
		}
		if (name[7] == '1' || name[7] == '2') {
			out_kind = 1;
			return(depth);
		}
		if (name[7] == '3' || name[7] == '4') {
			out_kind = 2;
			return(depth);
		}
		return(0);
	}
}
