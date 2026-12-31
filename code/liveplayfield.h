// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include "coord.h"
#include "mapsession.h"
#include "nodes.h"
#include "point.h"
#include "priority.h"
#include "target.h"

#include <functional>
#include <vector>

class Surface;

namespace LivePlay {

// A normal load generates new priorities for every Tiberium cell. A mark keeps only the
// live nodes, their original pool indices, and the flags that control requeueing.
class FieldSnapshot {
public:
	bool Capture();
	bool Restore() const;

private:
	struct Entry {
		int Index;
		CellNode Node;
	};
	struct Queue {
		std::vector<Entry> Heap;
		std::vector<bool> Flags;
		int Count = 0;

		bool Capture(int cells, int count, PriorityQueueClass<CellNode> const * queue, CellNode const * nodes, bool const * flags);
		bool Restore(int cells, int & count, PriorityQueueClass<CellNode> * queue, CellNode * nodes, bool * flags) const;
	};
	struct Field {
		Queue Growth;
		Queue Spread;
	};
	std::vector<Field> Fields;
};


// The other things a saved game does without, and a battle that is to run the same way again does not. A load makes
// every object anew, so they are named by their IDs.
class DetailSnapshot {
public:
	void Capture();
	void Restore() const;

private:
	// When a unit last planned its way to a target, and whether it belongs on the map, which a load goes by its place for.
	// Then a jumpjet's last look for hostile structures.
	struct Post {
		TargetClass Unit;
		Cell ApproachTargetCell;
		int ApproachFrame;
		bool IsLocked;
		int LookFrame = 0;
		int LookDistance = 0;
	};
	// An ion cannon's strike on its way.
	struct Blast {
		Coord Position;
		int Lifetime;
		int House;
	};

	std::vector<Post> Posts;
	std::vector<Blast> Blasts;
	std::vector<int> Held;			// Since when each factory holds a finished unit.
	std::vector<int> ObjectOrder;	// A load lists the objects type by type, and choices between equals go by the list.
	std::vector<int> TechnoOrder;
	std::vector<int> FootOrder;
	std::vector<int> TrackerOrder;	// Those who are told that an object is gone, one after the other.
	std::vector<std::function<void()>> Modules;		// What some modules keep to themselves (keepstate.h).
};

// Battlefield marks drawn only during MapSession::Pick_On_Map (waypoints, cell tags, tagged objects).
void Draw_Pick_Overlay(Surface & surface, MapSession::Request const & request, Point2D const & pointer, bool at_start);
bool Hit_Waypoint_Plate(Point2D const & screen, int & waypoint, MapLogic::Place & at);
void Clear_Pick_Overlay();

// Battlefield overlays and preview primitives shared by object/feature tools while time is held.
void Draw_Field_Diamond(Surface & surface, Cell const & cell, float r, float g, float b, float fill_a, float line_a, float line_w = 1.0f);
void Draw_Field_Arrow(Surface & surface, Cell const & cell, int dir256, float r, float g, float b);
void Draw_Field_Plate(Surface & surface, Cell const & cell, int number, bool accent, bool hover = false);
void Draw_Light_Post_Markers(Surface & surface);
void Draw_Start_Plates(Surface & surface, Point2D const & pointer, int active_start);
void Draw_Base_Plan_Ghosts(Surface & surface, std::string_view house_name);

}
