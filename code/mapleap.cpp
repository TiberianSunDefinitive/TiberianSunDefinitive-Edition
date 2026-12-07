/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Cliff leap links and the movement zones they join (cliffleap.h). Only unit types with CliffLeap=yes ask for any
// of this, so a game without such a type never builds a link and every other unit keeps its zones and paths.

#include "always.h"

#include "map.h"

#include "_map.h"
#include "astar.h"
#include "cell.h"
#include "cliffleap.h"
#include "dbgprint.h"
#include "foot.h"
#include "globals.h"
#include "unittype.h"
#include "zoneids.h"

#include "land.hh"
#include "tube.hh"

#include <algorithm>
#include <climits>
#include <utility>
#include <vector>


namespace {

struct LeapZoneCache
{
	MZoneType MZone;
	int Levels;
	bool Up;									// leaps up as well as down (CliffLeap=both)
	unsigned Serial;
	int NodeCount;
	std::vector<int> Root;						// both ways: the symmetric zone sets (union-find)
	CliffLeap::Reach Drops;						// down only: which zone reaches which by drops
	std::vector<std::pair<int, int>> Edges;		// one-way, from the take-off zone to the landing zone, one per link
	std::vector<int> EdgeLink;					// the link of each edge
	std::vector<unsigned char> EdgeUp;			// does the edge leap up (take off at the low end)?
	std::vector<std::pair<int, int>> Pairs;		// the edges once per zone pair, sorted, for route hops
	bool Listed;								// the zone pairs went to the debug log once
};

std::vector<CliffLeap::Link> _Links;
int _OutStride = 0;
std::vector<int> _OutOffsets;
std::vector<CliffLeap::OutEdge> _OutEdges;
bool _LinksBuilt = false;
unsigned _ZoneSerial = 1;
std::vector<LeapZoneCache> _Caches;


// The most levels any unit type may leap, or 0 when no type leaps.
int Max_Leap_Levels(void)
{
	int levels = 0;
	for (int index = 0; index < UnitTypes.Count(); index++) {
		UnitTypeClass const * type = UnitTypes[index];
		if (type != NULL && type->IsCliffLeap) {
			levels = std::max(levels, CliffLeap::Clamp_Levels(type->CliffLeapLevels));
		}
	}
	return(levels);
}


bool Is_Usable_Zone(int zone)
{
	return(zone > 1 && zone != ZoneIds::Void_Answer);
}

}


/// <summary>
/// Drops the links and leap zones, so that they are built again from the current map when next asked for.
/// </summary>
void MapClass::Cliff_Leap_Reset(void)
{
	_Links.clear();
	_OutStride = 0;
	_OutOffsets.clear();
	_OutEdges.clear();
	_LinksBuilt = false;
	_Caches.clear();
	_ZoneSerial++;
}


/// <summary>
/// Notes that the movement zones changed, so the leap zones built from them are stale.
/// </summary>
void MapClass::Cliff_Leap_Zones_Changed(void)
{
	_ZoneSerial++;
}


/// <summary>
/// Fetches the number of cliff leap links, building them first if no type has asked yet.
/// </summary>
int MapClass::Cliff_Leap_Link_Count(void)
{
	if (!_LinksBuilt) {
		_LinksBuilt = true;
		_Links.clear();
		int const levels = Max_Leap_Levels();
		if (levels > 0 && CellZones != NULL) {
			int const stride = PlayRect.Width + PlayRect.Height + 1;
			auto probe = [&](int x, int y) -> CliffLeap::Probe {
				if (x < 0 || y < 0 || x >= stride || y >= stride) {
					return(CliffLeap::Probe{false, false, 0});
				}
				Cell const cell(x, y);
				int const index = Get_Cell_Zone_Index(cell);
				if (index < 0 || index >= CellZoneCount || CellZones[index].Passability == PASSABLE_OUTSIDE || !In_Radar(cell)) {
					return(CliffLeap::Probe{false, false, 0});
				}
				// Terrain only: what stands on a cell is judged when a route asks, through its movement zone.
				CellClass const & cptr = (*this)[cell];
				LandType const land = cptr.Land_Type();
				bool const landing = cptr.Ramp == 0 && !cptr.IsUnderBridge && !cptr.Is_Tile_Bridge() && !cptr.Is_Tile_Train_Bridge()
					&& cptr.Tube == TUBE_NONE && land != LAND_ROCK && land != LAND_TUNNEL
					&& land != LAND_RAILROAD;
				return(CliffLeap::Probe{true, landing, (int)cptr.Height});
			};
			CliffLeap::Find_Links(stride, stride, levels, probe, _Links);
			_OutStride = stride;
			CliffLeap::Build_Cell_Index(stride, _Links, _OutOffsets, _OutEdges);
		}
		DebugString("[CLIFFLEAP] links=%d levels=%d\n", (int)_Links.size(), levels);
	}
	return((int)_Links.size());
}


/// <summary>
/// Returns all directed cliff-leap edges taking off from the given cell (O(1) CSR lookup).
/// </summary>
CliffLeap::OutEdge const * MapClass::Cliff_Leap_Edges_At(Cell const & cell, int & count)
{
	count = 0;
	if (Cliff_Leap_Link_Count() == 0 || _OutStride <= 0) {
		return(NULL);
	}
	if (cell.X < 0 || cell.Y < 0 || cell.X >= _OutStride || cell.Y >= _OutStride) {
		return(NULL);
	}
	int const idx = cell.Y * _OutStride + cell.X;
	if (idx + 1 >= (int)_OutOffsets.size()) {
		return(NULL);
	}
	int const begin = _OutOffsets[size_t(idx)];
	int const end = _OutOffsets[size_t(idx + 1)];
	count = end - begin;
	return(count > 0 ? &_OutEdges[size_t(begin)] : NULL);
}


/// <summary>
/// Fetches the leap zones of a movement zone kind for a type that leaps up to the given levels, rebuilding them
/// when the movement zones changed since they were built.
/// </summary>
static LeapZoneCache * Leap_Zones(MapClass & map, MZoneType mzone, int levels, bool up)
{
	if ((unsigned)mzone >= (unsigned)MZONE_COUNT || map.Zones[mzone] == NULL || map.Cliff_Leap_Link_Count() == 0) {
		return(NULL);
	}
	levels = CliffLeap::Clamp_Levels(levels);
	if (levels == 0) {
		return(NULL);
	}

	LeapZoneCache * cache = NULL;
	for (LeapZoneCache & entry : _Caches) {
		if (entry.MZone == mzone && entry.Levels == levels && entry.Up == up) {
			cache = &entry;
			break;
		}
	}
	if (cache == NULL) {
		_Caches.push_back(LeapZoneCache{mzone, levels, up, 0, 0, {}, {}, {}, {}, {}, {}, false});
		cache = &_Caches.back();
	}
	if (cache->Serial == _ZoneSerial) {
		return(cache);
	}

	cache->Serial = _ZoneSerial;
	cache->Edges.clear();
	cache->EdgeLink.clear();
	cache->EdgeUp.clear();
	cache->Pairs.clear();

	int node_count = 2;
	int const * layer = map.Zones[mzone];
	for (int index = 0; index < map.ZoneCount; index++) {
		if (Is_Usable_Zone(layer[index])) {
			node_count = std::max(node_count, layer[index] + 1);
		}
	}
	cache->NodeCount = node_count;

	CliffLeap::Joiner join(node_count);
	for (int index = 0; index < (int)_Links.size(); index++) {
		CliffLeap::Link const & link = _Links[index];
		if (link.Levels > levels) {
			continue;
		}
		int const low = map.Get_Cell_Zone(Cell(link.LowX, link.LowY), mzone, false);
		int const high = map.Get_Cell_Zone(Cell(link.HighX, link.HighY), mzone, false);
		if (!Is_Usable_Zone(low) || !Is_Usable_Zone(high) || low == high || low >= node_count || high >= node_count) {
			continue;
		}
		if (up) {
			join.Join(low, high);
			cache->Edges.emplace_back(low, high);
			cache->EdgeLink.push_back(index);
			cache->EdgeUp.push_back(1);
		}
		cache->Edges.emplace_back(high, low);
		cache->EdgeLink.push_back(index);
		cache->EdgeUp.push_back(0);
	}
	cache->Pairs = cache->Edges;
	std::sort(cache->Pairs.begin(), cache->Pairs.end());
	cache->Pairs.erase(std::unique(cache->Pairs.begin(), cache->Pairs.end()), cache->Pairs.end());
	if (up) {
		cache->Root.resize(node_count);
		for (int node = 0; node < node_count; node++) {
			cache->Root[node] = join.Root(node);
		}
		cache->Drops = CliffLeap::Reach();
	} else {
		cache->Root.clear();
		cache->Drops = CliffLeap::Reach(node_count, cache->Pairs);
	}
	if (!cache->Listed) {
		// Debug log only: the first link of each zone pair, so a test can find a cliff to leap.
		cache->Listed = true;
		int shown = 0;
		for (std::pair<int, int> const & pair : cache->Pairs) {
			for (int edge = 0; edge < (int)cache->Edges.size() && shown < 80; edge++) {
				if (cache->Edges[edge] != pair) {
					continue;
				}
				CliffLeap::Link const & link = _Links[cache->EdgeLink[edge]];
				DebugString("[CLIFFLEAP] pair %d->%d %s low=%d,%d high=%d,%d levels=%d\n", pair.first, pair.second,
					cache->EdgeUp[edge] ? "up" : "down", link.LowX, link.LowY, link.HighX, link.HighY, link.Levels);
				shown++;
				break;
			}
		}
	}
	DebugString("[CLIFFLEAP] zones mzone=%d levels=%d mode=%s edges=%d pairs=%d nodes=%d\n", (int)mzone, levels,
		up ? "both" : "down", (int)cache->Edges.size(), (int)cache->Pairs.size(), up ? node_count : cache->Drops.Nodes());
	return(cache);
}


/// <summary>
/// Determines if a type that leaps up to the given levels can get from one cell to the other with leaps: both
/// ways through the symmetric leap zones, down only through the one-way drop closure (Zone_Reaches_By_Drop).
/// </summary>
bool MapClass::Is_Same_Leap_Zone(Cell const & from, Cell const & to, MZoneType mzone, int levels, bool up, bool from_bridge, bool to_bridge)
{
	int const a = Get_Cell_Zone(from, mzone, from_bridge);
	int const b = Get_Cell_Zone(to, mzone, to_bridge);
	if (!up) {
		return(Zone_Reaches_By_Drop(a, b, mzone, levels));
	}
	LeapZoneCache const * cache = Leap_Zones(*this, mzone, levels, true);
	if (cache == NULL) {
		return(false);
	}
	if (!Is_Usable_Zone(a) || !Is_Usable_Zone(b) || a >= cache->NodeCount || b >= cache->NodeCount) {
		return(false);
	}
	return(cache->Root[a] == cache->Root[b]);
}


/// <summary>
/// Determines if a type that only drops down cliffs (CliffLeap=down) can get from one movement zone to another:
/// along the ground, then over high-to-low links only. A zone at the foot of a cliff never reaches the top.
/// </summary>
bool MapClass::Zone_Reaches_By_Drop(int from_zone, int to_zone, MZoneType mzone, int levels)
{
	if (!Is_Usable_Zone(from_zone) || !Is_Usable_Zone(to_zone)) {
		return(false);
	}
	LeapZoneCache const * cache = Leap_Zones(*this, mzone, levels, false);
	if (cache == NULL) {
		return(false);
	}
	return(cache->Drops.Reaches(from_zone, to_zone));
}


/// <summary>
/// Picks the next leap on the way from one cell to another: the fewest leaps first, then a take-off and landing no
/// other object stands on, then the take-off nearest the start, then the link found first.
/// </summary>
/// <param name="up">Does the type leap up as well as down? A down-only type takes off only from a link's high end.</param>
/// <param name="self">The object asking: it does not block its own take-off or landing.</param>
/// <param name="takeoff">Receives the cell to leap from, in the start's movement zone.</param>
/// <param name="landing">Receives the cell the leap lands on.</param>
/// <returns>bool; Was a leap found? False when the cells share a movement zone or no chain of leaps joins them.</returns>
bool MapClass::Cliff_Leap_Next(Cell const & from, Cell const & to, MZoneType mzone, int levels, bool up, bool from_bridge, Cell & takeoff, Cell & landing, TechnoClass const * self)
{
	LeapZoneCache const * cache = Leap_Zones(*this, mzone, levels, up);
	if (cache == NULL) {
		return(false);
	}
	int const start = Get_Cell_Zone(from, mzone, from_bridge);
	int const goal = Get_Cell_Zone(to, mzone, false);
	if (!Is_Usable_Zone(start) || !Is_Usable_Zone(goal) || start == goal || start >= cache->NodeCount || goal >= cache->NodeCount) {
		return(false);
	}
	if (up ? cache->Root[start] != cache->Root[goal] : !cache->Drops.Reaches(start, goal)) {
		return(false);
	}
	int const hop = CliffLeap::First_Hop(cache->NodeCount, cache->Pairs, start, goal, true);
	if (hop < 0) {
		return(false);
	}

	int best = -1;
	int best_distance = 0;
	for (int edge = 0; edge < (int)cache->Edges.size(); edge++) {
		std::pair<int, int> const & pair = cache->Edges[edge];
		if (pair.first != start || pair.second != hop) {
			continue;
		}
		CliffLeap::Link const & link = _Links[cache->EdgeLink[edge]];
		bool const rising = cache->EdgeUp[edge] != 0;
		int const dx = (rising ? link.LowX : link.HighX) - from.X;
		int const dy = (rising ? link.LowY : link.HighY) - from.Y;
		int distance = dx * dx + dy * dy;
		// A take-off or landing another object stands on is used only when every leap of this hop is blocked.
		Cell const start_cell = rising ? Cell(link.LowX, link.LowY) : Cell(link.HighX, link.HighY);
		Cell const end_cell = rising ? Cell(link.HighX, link.HighY) : Cell(link.LowX, link.LowY);
		if (start_cell != from && (*this)[start_cell].Cell_Techno(Point2D(0, 0), false, self) != NULL) {
			distance += 1 << 20;
		}
		if ((*this)[end_cell].Cell_Techno(Point2D(0, 0), false, self) != NULL || (*this)[end_cell].Cell_Building() != NULL) {
			distance += 1 << 20;
		}
		if (best < 0 || distance < best_distance) {
			best = edge;
			best_distance = distance;
		}
	}
	if (best < 0) {
		return(false);
	}
	CliffLeap::Link const & link = _Links[cache->EdgeLink[best]];
	if (cache->EdgeUp[best] != 0) {
		takeoff = Cell(link.LowX, link.LowY);
		landing = Cell(link.HighX, link.HighY);
	} else {
		takeoff = Cell(link.HighX, link.HighY);
		landing = Cell(link.LowX, link.LowY);
	}
	return(true);
}


/// <summary>
/// Picks a leap that cuts a long drive between two cells the ground already joins (the way round runs over a ramp
/// far off): the measured walk to the take-off, the leap and the measured walk from the landing must beat the
/// measured walk between the cells by CliffLeap::SHORTCUT_GAIN_MIN cells. Both ends of the link lie in the start's
/// movement zone, so the zones, the zone caches and A* stay as they are.
/// </summary>
/// <param name="foot">The object asking: its type measures the walks, and it does not block its own take-off.</param>
/// <param name="from_only">Only a leap taking off on the from cell counts (Drive asks this every frame a leaper
/// waits for a path, so no walk is measured unless a link starts there).</param>
/// <param name="takeoff">Receives the cell to leap from.</param>
/// <param name="landing">Receives the cell the leap lands on.</param>
/// <returns>bool; Does a leap pay? False when the cells lie in different movement zones (Cliff_Leap_Next).</returns>
bool MapClass::Cliff_Leap_Shortcut(Cell const & from, Cell const & to, MZoneType mzone, int levels, bool up, bool from_bridge, bool to_bridge, FootClass const * foot, Cell & takeoff, Cell & landing, bool from_only)
{
	if (foot == NULL || (unsigned)mzone >= (unsigned)MZONE_COUNT || Zones[mzone] == NULL || from_bridge || to_bridge) {
		return(false);
	}
	if (Cliff_Leap_Link_Count() == 0) {
		return(false);
	}
	int const zone = Get_Cell_Zone(from, mzone, false);
	if (!Is_Usable_Zone(zone) || Get_Cell_Zone(to, mzone, false) != zone) {
		return(false);
	}

	std::vector<CliffLeap::Shortcut> const candidates = CliffLeap::Shortcut_Candidates(_Links, levels, up, from.X, from.Y, to.X, to.Y,
		[&](int x, int y) {
			return(Get_Cell_Zone(Cell(x, y), mzone, false) == zone);
		}, from_only);
	if (candidates.empty()) {
		return(false);
	}

	int const ground = Search.Test_Cell_Walk(from, to, foot, false, false, MZONE_NONE);
	if (ground == INT_MAX || !CliffLeap::Shortcut_Pays(ground, candidates.front().Bound, 0, 0)) {
		return(false);
	}

	int best = -1;
	int best_cost = 0;
	int tried = 0;
	for (int index = 0; index < (int)candidates.size() && tried < CliffLeap::SHORTCUT_TRIES; index++) {
		CliffLeap::Shortcut const & shortcut = candidates[index];
		if (!CliffLeap::Shortcut_Pays(ground, shortcut.Bound, 0, 0)) {
			break;
		}
		CliffLeap::Link const & link = _Links[shortcut.Link];
		Cell const start_cell = shortcut.Rising ? Cell(link.LowX, link.LowY) : Cell(link.HighX, link.HighY);
		Cell const end_cell = shortcut.Rising ? Cell(link.HighX, link.HighY) : Cell(link.LowX, link.LowY);
		if ((*this)[end_cell].Cell_Building() != NULL || (start_cell != from && (*this)[start_cell].Cell_Building() != NULL)) {
			continue;
		}
		tried++;
		int const walk_to = start_cell == from ? 0 : Search.Test_Cell_Walk(from, start_cell, foot, false, false, MZONE_NONE);
		int const walk_on = end_cell == to ? 0 : Search.Test_Cell_Walk(end_cell, to, foot, false, false, MZONE_NONE);
		if (walk_to == INT_MAX || walk_on == INT_MAX || !CliffLeap::Shortcut_Pays(ground, walk_to, link.Span, walk_on)) {
			continue;
		}
		int cost = walk_to + link.Span + walk_on;
		// An object on the take-off or landing costs a few cells, so a free leap close by wins over a taken one.
		if (start_cell != from && (*this)[start_cell].Cell_Techno(Point2D(0, 0), false, foot) != NULL) {
			cost += 4;
		}
		if ((*this)[end_cell].Cell_Techno(Point2D(0, 0), false, foot) != NULL) {
			cost += 4;
		}
		if (best < 0 || cost < best_cost) {
			best = index;
			best_cost = cost;
		}
	}
	if (best < 0) {
		return(false);
	}
	CliffLeap::Link const & link = _Links[candidates[best].Link];
	if (candidates[best].Rising) {
		takeoff = Cell(link.LowX, link.LowY);
		landing = Cell(link.HighX, link.HighY);
	} else {
		takeoff = Cell(link.HighX, link.HighY);
		landing = Cell(link.LowX, link.LowY);
	}
	return(true);
}
