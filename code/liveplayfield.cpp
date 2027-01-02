// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "always.h"

#include "liveplayfield.h"

#include "_map.h"
#include "_rect.h"
#include "_tactica.h"
#include "aichatterctl.h"
#include "aircraft.h"
#include "aisearchctl.h"
#include "astar.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "classlist.h"
#include "cliffjump.h"
#include "dsurface.h"
#include "factory.h"
#include "foot.h"
#include "globals.h"
#include "gpupost.h"
#include "gpusprite.h"
#include "hud.h"
#include "ion.h"
#include "ionblast.h"
#include "jumpjet.h"
#include "knockback.h"
#include "leap.h"
#include "liveplayrules.h"
#include "mapobjects.h"
#include "observerzoom.h"
#include "railtraffic.h"
#include "roadtraffic.h"
#include "scoutorder.h"
#include "simcache.h"
#include "simcrowd.h"
#include "urbandirector.h"
#include "surface.h"
#include "tactical.h"
#include "tiberium.h"
#include "tracker.h"
#include "video.h"
#include "walk.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <string>
#include <unordered_map>

namespace LivePlay {

bool FieldSnapshot::Queue::Capture(int cells, int count, PriorityQueueClass<CellNode> const * queue,
	CellNode const * nodes, bool const * flags)
{
	if (!queue || !nodes || !flags || cells <= 0) return false;
	Count = count;
	Flags.assign(flags, flags + cells);
	Heap.clear();
	Heap.reserve(queue->Count());
	for (int i = 0; i < queue->Count(); ++i) {
		auto const * node = queue->Node_At(i);
		if (!node || node < nodes || node >= nodes + cells) return false;
		Heap.push_back({int(node - nodes), *node});
	}
	return true;
}


bool FieldSnapshot::Queue::Restore(int cells, int & count, PriorityQueueClass<CellNode> * queue,
	CellNode * nodes, bool * flags) const
{
	if (!queue || !nodes || !flags || int(Flags.size()) != cells) return false;
	queue->Clear();
	count = Count;
	std::copy(Flags.begin(), Flags.end(), flags);
	for (auto const & entry : Heap) {
		nodes[entry.Index] = entry.Node;
		if (!queue->Insert(nodes[entry.Index])) return false;
	}
	return true;
}


bool FieldSnapshot::Capture()
{
	int const cells = Map_Cell_Count();
	Fields.resize(Tiberiums.Count());
	for (int i = 0; i < Tiberiums.Count(); ++i) {
		auto const & t = *Tiberiums[i];
		if (!Fields[i].Growth.Capture(cells, t.GrowthCount, t.GrowthQueue, t.GrowthNodes, t.GrowthState)
			|| !Fields[i].Spread.Capture(cells, t.SpreadCount, t.SpreadQueue, t.SpreadNodes, t.SpreadState)) return false;
	}
	return true;
}


bool FieldSnapshot::Restore() const
{
	if (int(Fields.size()) != Tiberiums.Count()) return false;
	int const cells = Map_Cell_Count();
	for (int i = 0; i < Tiberiums.Count(); ++i) {
		auto & t = *Tiberiums[i];
		if (!Fields[i].Growth.Restore(cells, t.GrowthCount, t.GrowthQueue, t.GrowthNodes, t.GrowthState)
			|| !Fields[i].Spread.Restore(cells, t.SpreadCount, t.SpreadQueue, t.SpreadNodes, t.SpreadState)) return false;
	}
	return true;
}


namespace {

// What waits below a walk, a blow or a leap, which take a unit over for a while.
ILocomotion * Carried(ILocomotion * by)
{
	if (auto const * const walk = dynamic_cast<WalkLocomotionClass *>(by)) return walk->Carried();
	if (auto const * const blow = dynamic_cast<KnockbackLocomotionClass *>(by)) return blow->Carried();
	if (auto const * const leap = dynamic_cast<LeapLocomotionClass *>(by)) return leap->Carried();
	return nullptr;
}


// What the unit moves by, or will again, if it is of this kind.
template<class T>
T * Drive(FootClass const & unit)
{
	for (ILocomotion * by = unit.Locomotion.GetInterfacePtr(); by; by = Carried(by)) {
		if (T * const drive = dynamic_cast<T *>(by)) return drive;
	}
	return nullptr;
}


template<class T>
std::vector<int> Order(DynamicVectorClass<T *> const & list)
{
	std::vector<int> ids;
	ids.reserve(list.Count());
	for (int i = 0; i < list.Count(); ++i) ids.push_back(list[i]->Fetch_ID());
	return ids;
}


// Whatever the load added of its own stays behind the objects that were there.
template<class T>
void Put_In_Order(DynamicVectorClass<T *> & list, std::vector<int> const & ids)
{
	if (list.Count() == 0) return;
	std::unordered_map<int, int> places;
	for (int i = 0; i < int(ids.size()); ++i) places.emplace(ids[i], i);
	auto const place = [&places](T const * object) {
		auto const it = places.find(object->Fetch_ID());
		return it == places.end() ? INT_MAX : it->second;
	};
	std::stable_sort(&list[0], &list[0] + list.Count(), [&place](T const * a, T const * b) {return place(a) < place(b);});
}

}


void DetailSnapshot::Capture()
{
	*this = {};
	for (int i = 0; i < Feet.Count(); ++i) {
		FootClass const & unit = *Feet[i];
		Post post{TargetClass(&unit), unit.ApproachTargetCell, unit.ApproachFrame, unit.IsLocked};
		if (auto const * const jet = Drive<JumpjetLocomotionClass>(unit)) {
			post.LookFrame = jet->HostileCheckFrame;
			post.LookDistance = jet->HostileDistance;
		}
		Posts.push_back(post);
	}
	for (int i = 0; i < IonBlastClass::IonBlasts.Count(); ++i) {
		IonBlastClass const & blast = *IonBlastClass::IonBlasts[i];
		Blasts.push_back({blast.Position, blast.Lifetime, blast.House});
	}
	for (int i = 0; i < Factories.Count(); ++i) Held.push_back(Factories[i]->HeldSince);
	ObjectOrder = Order(Objects);
	TechnoOrder = Order(Technos);
	FootOrder = Order(Feet);
	TrackerOrder = Order(ObjectPtrTracker);
	Modules = {IonStormClass::Keep_Sim_Ground(), UrbanDirector::Keep(), RailTraffic::Keep(), SimCrowd::Keep(), RoadTraffic::Keep(), Scout_Order_Keep(),
		CliffJump::Keep(), AISearchControl::Keep_Table(), AIChatterControl::Keep()};
}


void DetailSnapshot::Restore() const
{
	Put_In_Order(Objects, ObjectOrder);
	Put_In_Order(Technos, TechnoOrder);
	Put_In_Order(Feet, FootOrder);
	Put_In_Order(ObjectPtrTracker, TrackerOrder);
	SimCache::Reset_All();		// It names objects by their place in the list.
	for (auto const & put_back : Modules) put_back();

	for (Post const & post : Posts) {
		FootClass * const unit = post.Unit.As_Foot();
		if (!unit) continue;
		unit->ApproachTargetCell = post.ApproachTargetCell;
		unit->ApproachFrame = post.ApproachFrame;
		unit->IsLocked = post.IsLocked;
		if (auto * const jet = Drive<JumpjetLocomotionClass>(*unit)) {
			jet->HostileCheckFrame = post.LookFrame;
			jet->HostileDistance = post.LookDistance;
		}
	}

	for (Blast const & blast : Blasts) {
		IonBlastClass * const again = new IonBlastClass(blast.Position, blast.House);
		again->Lifetime = blast.Lifetime;
	}

	for (int i = 0; i < std::min(Factories.Count(), int(Held.size())); ++i) Factories[i]->HeldSince = Held[i];
}


namespace {

struct DrawnPlate {
	int Number = -1;
	MapLogic::Place At;
	Rect Box;
};

struct PickOverlayCache {
	std::uint64_t Revision = ~0ull;
	MapSession::Pick Mode = MapSession::Pick::NONE;
	std::vector<MapLogic::Waypoint> Waypoints;
	std::vector<MapLogic::CellTag> CellTags;
	std::vector<MapLogic::MapObject> TaggedObjects;
	std::vector<DrawnPlate> Plates;

	std::uint64_t StartsRevision = ~0ull;
	std::vector<MapObjects::StartPos> Starts;
	std::uint64_t BaseRevision = ~0ull;
	std::string BaseHouse;
	std::vector<MapObjects::BaseNode> BaseNodes;
};

PickOverlayCache Overlay;

// 5x7 crisp bitmap digits (bit 4 = leftmost pixel).
constexpr unsigned char DIGITS[10][7] = {
	{0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E},
	{0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E},
	{0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F},
	{0x0E, 0x11, 0x01, 0x06, 0x01, 0x11, 0x0E},
	{0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02},
	{0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E},
	{0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E},
	{0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08},
	{0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E},
	{0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C},
};


void Sync_Overlay(MapSession::Pick mode)
{
	std::uint64_t const rev = MapSession::Revision();
	if (Overlay.Revision == rev && Overlay.Mode == mode) return;
	Overlay.Revision = rev;
	Overlay.Mode = mode;
	Overlay.Waypoints.clear();
	Overlay.CellTags.clear();
	Overlay.TaggedObjects.clear();
	if (!MapSession::Is_Open()) return;

	MapLogic::Map const map = MapSession::Map();
	if (mode == MapSession::Pick::WAYPOINT) {
		Overlay.Waypoints = map.Waypoints();
	} else if (mode == MapSession::Pick::CELL_TAGS) {
		Overlay.CellTags = map.Cell_Tags();
	} else if (mode == MapSession::Pick::OBJECT_TAGS) {
		for (MapLogic::MapObject const & obj : map.Objects()) {
			if (!obj.Tag.empty() && Compare_NoCase(obj.Section, "Terrain") != 0) {
				Overlay.TaggedObjects.push_back(obj);
			}
		}
	}
}


void Draw_Diamond_Stroke(Surface & surface, Rect const & clip, Point2D const & center, int dx, int dy, int color)
{
	Video_Ui_Scope_Rect(center.X - dx - 2, center.Y - dy - 2, 2 * dx + 5, 2 * dy + 5);
	auto stroke = [&](Point2D const & a, Point2D const & b) {
		surface.Draw_Line(clip, a + Point2D(0, 2), b + Point2D(0, 2), 0);
		surface.Draw_Line(clip, a + Point2D(0, 1), b + Point2D(0, 1), color);
		surface.Draw_Line(clip, a, b, color);
	};
	for (int sx : {-1, 1}) {
		for (int sy : {-1, 1}) stroke(center + Point2D(dx * sx, 0), center + Point2D(0, dy * sy));
	}
}


void Draw_Cell_Diamond(Surface & surface, Rect const & clip, Cell const & cell, bool accent, float zoom)
{
	if (!Map.In_Radar(cell)) return;
	Point2D view_px;
	if (!TacticalMap->Coord_To_Pixel(Map[cell].Cell_Coord(), view_px)) return;
	Point2D const screen = Observer_Zoom_View_To_Screen(view_px + TacticalRect.Top_Left());
	int const dx_s = int(std::lround(ISO_TILE_PIXEL_W * zoom * 0.5f));
	int const dy_s = int(std::lround(ISO_TILE_PIXEL_H * zoom * 0.5f));
	if (screen.X + dx_s < clip.X || screen.X - dx_s >= clip.X + clip.Width
		|| screen.Y + dy_s < clip.Y || screen.Y - dy_s >= clip.Y + clip.Height) {
		return;
	}

	if (GpuSprite_Skip_Cpu) {
		float const vx = float(view_px.X);
		float const vy = float(view_px.Y);
		float const dx_v = ISO_TILE_PIXEL_W * 0.5f;
		float const dy_v = ISO_TILE_PIXEL_H * 0.5f;
		float const r = accent ? 0.96f : 0.55f;
		float const g = accent ? 0.76f : 0.66f;
		float const b = accent ? 0.28f : 0.74f;
		float const fill_a = accent ? 0.36f : 0.16f;
		float const line_a = accent ? 0.90f : 0.45f;
		GpuPost_Add_Overlay_Quad(vx, vy - dy_v, vx + dx_v, vy, vx, vy + dy_v, vx - dx_v, vy, r, g, b, fill_a);
		float const hw = accent ? 0.9f : 0.6f;
		GpuPost_Add_Overlay_Line(vx, vy - dy_v, vx + dx_v, vy, hw, r, g, b, line_a, GPU_WEATHER_ALPHA);
		GpuPost_Add_Overlay_Line(vx + dx_v, vy, vx, vy + dy_v, hw, r, g, b, line_a, GPU_WEATHER_ALPHA);
		GpuPost_Add_Overlay_Line(vx, vy + dy_v, vx - dx_v, vy, hw, r, g, b, line_a, GPU_WEATHER_ALPHA);
		GpuPost_Add_Overlay_Line(vx - dx_v, vy, vx, vy - dy_v, hw, r, g, b, line_a, GPU_WEATHER_ALPHA);
		return;
	}

	int const color = accent ? DSurface::Build_Hicolor_Pixel(255, 209, 133) : DSurface::Build_Hicolor_Pixel(140, 170, 190);
	Draw_Diamond_Stroke(surface, clip, screen, dx_s, dy_s, color);
	if (accent) {
		surface.Draw_Line(clip, screen + Point2D(-dx_s / 2, 0), screen + Point2D(dx_s / 2, 0), color);
		surface.Draw_Line(clip, screen + Point2D(0, -dy_s / 2), screen + Point2D(0, dy_s / 2), color);
	}
}


void Draw_Number_Plate(Surface & surface, Rect const & clip, Point2D const & screen, int number, bool accent, bool hover,
	int scale, Rect & out_box)
{
	char text[16];
	int const len = std::snprintf(text, sizeof(text), "%d", number);
	if (len <= 0) return;

	int const glyph_w = 5 * scale;
	int const glyph_h = 7 * scale;
	int const gap = scale;
	int const text_w = len * glyph_w + (len - 1) * gap;
	int const pad_x = 4 * scale;
	int const pad_y = 3 * scale;
	int const pw = text_w + pad_x * 2;
	int const ph = glyph_h + pad_y * 2;
	Rect const box(screen.X - pw / 2, screen.Y - ph / 2, pw, ph);
	out_box = box;

	Rect const vis = Intersect(clip, box);
	if (!vis.Is_Valid()) return;

	Video_Ui_Scope_Rect(vis.X - 1, vis.Y - 1, vis.Width + 2, vis.Height + 2);
	int const bg = accent ? DSurface::Build_Hicolor_Pixel(54, 40, 14) : (hover ? DSurface::Build_Hicolor_Pixel(30, 44, 52) : DSurface::Build_Hicolor_Pixel(14, 20, 24));
	int const border = (accent || hover) ? DSurface::Build_Hicolor_Pixel(255, 209, 133) : DSurface::Build_Hicolor_Pixel(175, 202, 212);
	int const ink = (accent || hover) ? DSurface::Build_Hicolor_Pixel(255, 245, 215) : DSurface::Build_Hicolor_Pixel(236, 240, 242);

	surface.Fill_Rect(clip, box, bg);
	surface.Draw_Rect(clip, box, border);

	int gx = box.X + pad_x;
	int const gy = box.Y + pad_y;
	for (int i = 0; i < len; ++i) {
		if (text[i] < '0' || text[i] > '9') continue;
		unsigned char const * const rows = DIGITS[text[i] - '0'];
		for (int r = 0; r < 7; ++r) {
			unsigned char const bits = rows[r];
			int c = 0;
			while (c < 5) {
				if ((bits & (1u << (4 - c))) == 0) {
					++c;
					continue;
				}
				int const start = c;
				while (c < 5 && (bits & (1u << (4 - c))) != 0) ++c;
				surface.Fill_Rect(clip, Rect(gx + start * scale, gy + r * scale, (c - start) * scale, scale), ink);
			}
		}
		gx += glyph_w + gap;
	}
}


void Draw_Frame_Box(Surface & surface, Rect const & clip, Rect const & box, int color)
{
	Rect const outer(box.X - 1, box.Y - 1, box.Width + 2, box.Height + 2);
	Rect const vis = Intersect(clip, outer);
	if (!vis.Is_Valid()) return;
	Video_Ui_Scope_Rect(vis.X - 1, vis.Y - 1, vis.Width + 2, vis.Height + 2);
	surface.Draw_Rect(clip, outer, 0);
	surface.Draw_Rect(clip, box, color);
	if (box.Width > 4 && box.Height > 4) {
		surface.Draw_Rect(clip, Rect(box.X + 1, box.Y + 1, box.Width - 2, box.Height - 2), color);
	}
}


bool Object_Screen_Box(Cell const & cell, bool is_building, int bldg_w, int bldg_h, float zoom, Rect & out_box)
{
	if (!Map.In_Radar(cell)) return false;
	if (is_building && bldg_w > 0 && bldg_h > 0) {
		int min_x = INT_MAX, min_y = INT_MAX, max_x = INT_MIN, max_y = INT_MIN;
		int const dx = int(std::lround(ISO_TILE_PIXEL_W * zoom * 0.5f));
		int const dy = int(std::lround(ISO_TILE_PIXEL_H * zoom * 0.5f));
		int const xs[2] = {cell.X, cell.X + bldg_w - 1};
		int const ys[2] = {cell.Y, cell.Y + bldg_h - 1};
		bool any = false;
		for (int cx : xs) {
			for (int cy : ys) {
				Cell const corner(cx, cy);
				if (!Map.In_Radar(corner)) continue;
				Point2D view_px;
				if (!TacticalMap->Coord_To_Pixel(Map[corner].Cell_Coord(), view_px)) continue;
				Point2D const scr = Observer_Zoom_View_To_Screen(view_px + TacticalRect.Top_Left());
				min_x = std::min(min_x, scr.X - dx);
				max_x = std::max(max_x, scr.X + dx);
				min_y = std::min(min_y, scr.Y - dy - int(std::lround(14.0f * zoom)));
				max_y = std::max(max_y, scr.Y + dy);
				any = true;
			}
		}
		if (!any) return false;
		out_box = Rect(min_x, min_y, std::max(16, max_x - min_x), std::max(16, max_y - min_y));
		return true;
	}

	Point2D view_px;
	if (!TacticalMap->Coord_To_Pixel(Map[cell].Cell_Coord(), view_px)) return false;
	Point2D const scr = Observer_Zoom_View_To_Screen(view_px + TacticalRect.Top_Left());
	int const rx = std::max(10, int(std::lround(ISO_TILE_PIXEL_W * zoom * 0.42f)));
	int const ry = std::max(10, int(std::lround(ISO_TILE_PIXEL_H * zoom * 0.85f)));
	out_box = Rect(scr.X - rx, scr.Y - ry - int(std::lround(4.0f * zoom)), rx * 2, ry * 2);
	return true;
}

}


void Draw_Pick_Overlay(Surface & surface, MapSession::Request const & request, Point2D const & pointer, bool at_start)
{
	if (!TacticalMap || !MapSession::Is_Open() || request.What == MapSession::Pick::NONE) return;
	Sync_Overlay(request.What);

	Rect const & clip = Tactical_Screen_Rect();
	float const zoom = Camera_Zoom();
	bool const over_field = clip.Is_Point_Within(pointer) && !Hud_Panel_At(pointer);

	Overlay.Plates.clear();

	if (request.What == MapSession::Pick::WAYPOINT) {
		if (over_field) {
			Cell cell = CELL_NONE;
			Coord coord;
			ObjectClass * object = nullptr;
			bool fog = false, shadow = false;
			if (Map.Resolve_Point(Observer_Zoom_Screen_To_View(pointer) - TacticalRect.Top_Left(), cell, coord, object, fog, shadow)
				&& Map.In_Radar(cell)) {
				Point2D view_px;
				if (TacticalMap->Coord_To_Pixel(Map[cell].Cell_Coord(), view_px)) {
					Point2D const screen = Observer_Zoom_View_To_Screen(view_px + TacticalRect.Top_Left());
					Draw_Diamond_Stroke(surface, clip, screen, int(std::lround(ISO_TILE_PIXEL_W * zoom * 0.5f)),
						int(std::lround(ISO_TILE_PIXEL_H * zoom * 0.5f)), DSurface::Build_Hicolor_Pixel(255, 209, 133));
				}
			}
		}
		int const px_scale = Hud_Scale() >= 0.75f ? 2 : 1;
		for (MapLogic::Waypoint const & wp : Overlay.Waypoints) {
			Cell const cell(wp.At.X, wp.At.Y);
			if (!Map.In_Radar(cell)) continue;
			Point2D view_px;
			if (!TacticalMap->Coord_To_Pixel(Map[cell].Cell_Coord(), view_px)) continue;
			Point2D const screen = Observer_Zoom_View_To_Screen(view_px + TacticalRect.Top_Left());
			if (screen.X + 48 < clip.X || screen.X - 48 >= clip.X + clip.Width
				|| screen.Y + 32 < clip.Y || screen.Y - 32 >= clip.Y + clip.Height) {
				continue;
			}
			bool const accent = request.Waypoint >= 0 && wp.Number == request.Waypoint;
			Rect plate;
			Draw_Number_Plate(surface, clip, screen, wp.Number, accent, false, px_scale, plate);
			if (plate.Is_Valid() && plate.Is_Point_Within(pointer) && over_field) {
				Draw_Number_Plate(surface, clip, screen, wp.Number, accent, true, px_scale, plate);
			}
			if (plate.Is_Valid()) Overlay.Plates.push_back({wp.Number, wp.At, plate});
		}
		return;
	}

	if (request.What == MapSession::Pick::CELL) {
		if (over_field) {
			Cell cell = CELL_NONE;
			Coord coord;
			ObjectClass * object = nullptr;
			bool fog = false, shadow = false;
			if (Map.Resolve_Point(Observer_Zoom_Screen_To_View(pointer) - TacticalRect.Top_Left(), cell, coord, object, fog, shadow)
				&& Map.In_Radar(cell)) {
				Draw_Cell_Diamond(surface, clip, cell, true, zoom);
			}
		}
		return;
	}

	if (request.What == MapSession::Pick::CELL_TAGS) {
		for (MapLogic::CellTag const & ct : Overlay.CellTags) {
			bool const accent = !request.Tag.empty() && Compare_NoCase(ct.Tag, request.Tag) == 0;
			Draw_Cell_Diamond(surface, clip, Cell(ct.At.X, ct.At.Y), accent, zoom);
		}
		if (over_field) {
			Cell cell = CELL_NONE;
			Coord coord;
			ObjectClass * object = nullptr;
			bool fog = false, shadow = false;
			if (Map.Resolve_Point(Observer_Zoom_Screen_To_View(pointer) - TacticalRect.Top_Left(), cell, coord, object, fog, shadow)
				&& Map.In_Radar(cell)) {
				Point2D view_px;
				if (TacticalMap->Coord_To_Pixel(Map[cell].Cell_Coord(), view_px)) {
					Point2D const screen = Observer_Zoom_View_To_Screen(view_px + TacticalRect.Top_Left());
					Draw_Diamond_Stroke(surface, clip, screen, int(std::lround(ISO_TILE_PIXEL_W * zoom * 0.5f)),
						int(std::lround(ISO_TILE_PIXEL_H * zoom * 0.5f)), DSurface::Build_Hicolor_Pixel(240, 245, 248));
				}
			}
		}
		return;
	}

	if (request.What == MapSession::Pick::OBJECT_TAGS) {
		if (!at_start) return;
		int const accent_col = DSurface::Build_Hicolor_Pixel(255, 209, 133);
		int const quiet_col = DSurface::Build_Hicolor_Pixel(145, 175, 192);
		for (MapLogic::MapObject const & obj : Overlay.TaggedObjects) {
			bool const is_building = Compare_NoCase(obj.Section, "Structures") == 0;
			int bw = 1, bh = 1;
			if (is_building) {
				StructType const sid = BuildingTypeClass::From_Name(obj.Type.c_str());
				if (sid != STRUCT_NONE && int(sid) < BuildingTypes.Count() && BuildingTypes[sid]) {
					bw = BuildingTypes[sid]->Width();
					bh = BuildingTypes[sid]->Height();
				}
			}
			Rect box;
			if (!Object_Screen_Box(Cell(obj.At.X, obj.At.Y), is_building, bw, bh, zoom, box)) continue;
			if (!Intersect(clip, box).Is_Valid()) continue;
			bool const accent = !request.Tag.empty() && Compare_NoCase(obj.Tag, request.Tag) == 0;
			Draw_Frame_Box(surface, clip, box, accent ? accent_col : quiet_col);
		}
		return;
	}

	if (request.What == MapSession::Pick::BUILDING && over_field) {
		Cell cell = CELL_NONE;
		Coord coord;
		ObjectClass * object = nullptr;
		bool fog = false, shadow = false;
		if (Map.Resolve_Point(Observer_Zoom_Screen_To_View(pointer) - TacticalRect.Top_Left(), cell, coord, object, fog, shadow)) {
			BuildingClass const * bldg = (object && object->RTTI == RTTI_BUILDING)
				? static_cast<BuildingClass const *>(object)
				: (Map.In_Radar(cell) ? Map[cell].Cell_Building() : nullptr);
			if (bldg && bldg->Class) {
				Rect box;
				if (Object_Screen_Box(bldg->PositionCoord.As_Cell(), true, bldg->Class->Width(), bldg->Class->Height(), zoom, box)) {
					Draw_Frame_Box(surface, clip, box, DSurface::Build_Hicolor_Pixel(255, 209, 133));
				}
			}
		}
	}
}


bool Hit_Waypoint_Plate(Point2D const & screen, int & waypoint, MapLogic::Place & at)
{
	for (auto it = Overlay.Plates.rbegin(); it != Overlay.Plates.rend(); ++it) {
		if (it->Box.Is_Point_Within(screen)) {
			waypoint = it->Number;
			at = it->At;
			return true;
		}
	}
	return false;
}


void Clear_Pick_Overlay()
{
	Overlay = {};
}


void Draw_Field_Diamond(Surface & surface, Cell const & cell, float r, float g, float b, float fill_a, float line_a, float line_w)
{
	if (!TacticalMap || !Map.In_Radar(cell)) return;
	Point2D view_px;
	if (!TacticalMap->Coord_To_Pixel(Map[cell].Cell_Coord(), view_px)) return;
	Rect const & clip = Tactical_Screen_Rect();
	float const zoom = Camera_Zoom();
	Point2D const screen = Observer_Zoom_View_To_Screen(view_px + TacticalRect.Top_Left());
	int const dx_s = int(std::lround(ISO_TILE_PIXEL_W * zoom * 0.5f));
	int const dy_s = int(std::lround(ISO_TILE_PIXEL_H * zoom * 0.5f));
	if (screen.X + dx_s < clip.X || screen.X - dx_s >= clip.X + clip.Width
		|| screen.Y + dy_s < clip.Y || screen.Y - dy_s >= clip.Y + clip.Height) {
		return;
	}

	if (GpuSprite_Skip_Cpu) {
		float const vx = float(view_px.X);
		float const vy = float(view_px.Y);
		float const dx_v = ISO_TILE_PIXEL_W * 0.5f;
		float const dy_v = ISO_TILE_PIXEL_H * 0.5f;
		if (fill_a > 0.0f) {
			GpuPost_Add_Overlay_Quad(vx, vy - dy_v, vx + dx_v, vy, vx, vy + dy_v, vx - dx_v, vy, r, g, b, fill_a);
		}
		GpuPost_Add_Overlay_Line(vx, vy - dy_v, vx + dx_v, vy, line_w, r, g, b, line_a, GPU_WEATHER_ALPHA);
		GpuPost_Add_Overlay_Line(vx + dx_v, vy, vx, vy + dy_v, line_w, r, g, b, line_a, GPU_WEATHER_ALPHA);
		GpuPost_Add_Overlay_Line(vx, vy + dy_v, vx - dx_v, vy, line_w, r, g, b, line_a, GPU_WEATHER_ALPHA);
		GpuPost_Add_Overlay_Line(vx - dx_v, vy, vx, vy - dy_v, line_w, r, g, b, line_a, GPU_WEATHER_ALPHA);
		return;
	}

	int const color = DSurface::Build_Hicolor_Pixel(int(std::clamp(r, 0.0f, 1.0f) * 255.0f),
		int(std::clamp(g, 0.0f, 1.0f) * 255.0f), int(std::clamp(b, 0.0f, 1.0f) * 255.0f));
	Draw_Diamond_Stroke(surface, clip, screen, dx_s, dy_s, color);
}


void Draw_Field_Arrow(Surface & surface, Cell const & cell, int dir256, float r, float g, float b)
{
	if (!TacticalMap || !Map.In_Radar(cell)) return;
	Point2D view_px;
	if (!TacticalMap->Coord_To_Pixel(Map[cell].Cell_Coord(), view_px)) return;

	// Dir256: 0 = N (upper-right in isometric projection), 64 = E (lower-right), 128 = S (lower-left), 192 = W (upper-left).
	// On screen, cell (+dx, +dy) projects to (+(dx - dy) * 24, +(dx + dy) * 12).
	// Facing compass index 0..7 -> cell deltas (N=-Y, NE=+X-Y, E=+X, SE=+X+Y, S=+Y, SW=-X+Y, W=-X, NW=-X-Y).
	constexpr float DIR_SX[8] = { 0.894f,  1.000f,  0.894f,  0.000f, -0.894f, -1.000f, -0.894f,  0.000f };
	constexpr float DIR_SY[8] = {-0.447f,  0.000f,  0.447f,  1.000f,  0.447f,  0.000f, -0.447f, -1.000f };
	int const idx = MapObjects::Nearest_Compass(dir256);
	float const ux = DIR_SX[idx];
	float const uy = DIR_SY[idx];
	float const len = 14.0f;
	float const tx = float(view_px.X) + ux * len;
	float const ty = float(view_px.Y) + uy * len * 0.65f;
	float const px = -uy * 5.0f;
	float const py = ux * 3.5f;
	float const bx = float(view_px.X) + ux * (len - 6.0f);
	float const by = float(view_px.Y) + uy * (len - 6.0f) * 0.65f;

	if (GpuSprite_Skip_Cpu) {
		GpuPost_Add_Overlay_Line(float(view_px.X), float(view_px.Y), tx, ty, 1.3f, r, g, b, 0.95f, GPU_WEATHER_ALPHA);
		GpuPost_Add_Overlay_Line(bx + px, by + py, tx, ty, 1.3f, r, g, b, 0.95f, GPU_WEATHER_ALPHA);
		GpuPost_Add_Overlay_Line(bx - px, by - py, tx, ty, 1.3f, r, g, b, 0.95f, GPU_WEATHER_ALPHA);
		return;
	}

	Rect const & clip = Tactical_Screen_Rect();
	Point2D const sa = Observer_Zoom_View_To_Screen(view_px + TacticalRect.Top_Left());
	Point2D const sb = Observer_Zoom_View_To_Screen(Point2D(int(std::lround(tx)), int(std::lround(ty))) + TacticalRect.Top_Left());
	Point2D const sl = Observer_Zoom_View_To_Screen(Point2D(int(std::lround(bx + px)), int(std::lround(by + py))) + TacticalRect.Top_Left());
	Point2D const sr = Observer_Zoom_View_To_Screen(Point2D(int(std::lround(bx - px)), int(std::lround(by - py))) + TacticalRect.Top_Left());
	int const color = DSurface::Build_Hicolor_Pixel(int(std::clamp(r, 0.0f, 1.0f) * 255.0f),
		int(std::clamp(g, 0.0f, 1.0f) * 255.0f), int(std::clamp(b, 0.0f, 1.0f) * 255.0f));
	Video_Ui_Scope_Rect(std::min({sa.X, sb.X, sl.X, sr.X}) - 2, std::min({sa.Y, sb.Y, sl.Y, sr.Y}) - 2,
		std::max({sa.X, sb.X, sl.X, sr.X}) - std::min({sa.X, sb.X, sl.X, sr.X}) + 5,
		std::max({sa.Y, sb.Y, sl.Y, sr.Y}) - std::min({sa.Y, sb.Y, sl.Y, sr.Y}) + 5);
	surface.Draw_Line(clip, sa, sb, color);
	surface.Draw_Line(clip, sl, sb, color);
	surface.Draw_Line(clip, sr, sb, color);
}


void Draw_Field_Plate(Surface & surface, Cell const & cell, int number, bool accent, bool hover)
{
	if (!TacticalMap || !Map.In_Radar(cell)) return;
	Point2D view_px;
	if (!TacticalMap->Coord_To_Pixel(Map[cell].Cell_Coord(), view_px)) return;
	Rect const & clip = Tactical_Screen_Rect();
	Point2D const screen = Observer_Zoom_View_To_Screen(view_px + TacticalRect.Top_Left());
	if (screen.X + 48 < clip.X || screen.X - 48 >= clip.X + clip.Width
		|| screen.Y + 32 < clip.Y || screen.Y - 32 >= clip.Y + clip.Height) {
		return;
	}
	int const px_scale = Hud_Scale() >= 0.75f ? 2 : 1;
	Rect box;
	Draw_Number_Plate(surface, clip, screen, number, accent, hover, px_scale, box);
}


void Draw_Light_Post_Markers(Surface & surface)
{
	if (!TacticalMap) return;
	Rect const & clip = Tactical_Screen_Rect();
	float const zoom = Camera_Zoom();

	for (int i = 0; i < Buildings.Count(); ++i) {
		BuildingClass const * const b = Buildings[i];
		if (!b || !b->IsActive || b->IsInLimbo || !b->Class) continue;
		if (!b->Class->IsInvisibleInGame || b->Class->LightIntensity == 0) continue;

		Cell const cell = b->PositionCoord.As_Cell();
		if (!Map.In_Radar(cell)) continue;
		Point2D view_px;
		if (!TacticalMap->Coord_To_Pixel(Map[cell].Cell_Coord(), view_px)) continue;
		Point2D const screen = Observer_Zoom_View_To_Screen(view_px + TacticalRect.Top_Left());
		if (screen.X + 24 < clip.X || screen.X - 24 >= clip.X + clip.Width
			|| screen.Y + 24 < clip.Y || screen.Y - 24 >= clip.Y + clip.Height) {
			continue;
		}

		float r = 1.0f, g = 0.86f, bl = 0.42f;
		if (b->Class->LightIntensity < 0) {
			r = 0.68f; g = 0.56f; bl = 0.96f;
		} else if (b->Class->LightRedTint != 1000 || b->Class->LightGreenTint != 1000 || b->Class->LightBlueTint != 1000) {
			r = std::clamp(float(b->Class->LightRedTint) / 1000.0f, 0.25f, 1.0f);
			g = std::clamp(float(b->Class->LightGreenTint) / 1000.0f, 0.25f, 1.0f);
			bl = std::clamp(float(b->Class->LightBlueTint) / 1000.0f, 0.25f, 1.0f);
		}
		if (b->IsSelected) {
			r = std::min(1.0f, r + 0.25f);
			g = std::min(1.0f, g + 0.25f);
			bl = std::min(1.0f, bl + 0.25f);
		}

		Draw_Field_Diamond(surface, cell, r, g, bl, b->IsSelected ? 0.34f : 0.18f, 0.92f, b->IsSelected ? 1.4f : 1.0f);
		int const rad = std::max(4, int(std::lround(6.0f * zoom)));
		int const color = DSurface::Build_Hicolor_Pixel(int(r * 255.0f), int(g * 255.0f), int(bl * 255.0f));
		Rect const dot(screen.X - rad, screen.Y - rad, rad * 2 + 1, rad * 2 + 1);
		if (Intersect(clip, dot).Is_Valid()) {
			Video_Ui_Scope_Rect(dot.X - 1, dot.Y - 1, dot.Width + 2, dot.Height + 2);
			surface.Draw_Line(clip, screen + Point2D(-rad, 0), screen + Point2D(rad, 0), color);
			surface.Draw_Line(clip, screen + Point2D(0, -rad), screen + Point2D(0, rad), color);
			surface.Draw_Rect(clip, Rect(screen.X - 2, screen.Y - 2, 5, 5), color);
		}
	}
}


void Draw_Start_Plates(Surface & surface, Point2D const & pointer, int active_start)
{
	if (!TacticalMap || !MapSession::Is_Open()) return;
	std::uint64_t const rev = MapSession::Revision();
	if (Overlay.StartsRevision != rev) {
		Overlay.StartsRevision = rev;
		Overlay.Starts = MapObjects::Read_Starts(MapSession::Project().Text());
	}
	Rect const & clip = Tactical_Screen_Rect();
	bool const over_field = clip.Is_Point_Within(pointer) && !Hud_Panel_At(pointer);
	int const px_scale = Hud_Scale() >= 0.75f ? 2 : 1;

	for (MapObjects::StartPos const & sp : Overlay.Starts) {
		Cell const cell(sp.At.X, sp.At.Y);
		if (!Map.In_Radar(cell)) continue;
		Point2D view_px;
		if (!TacticalMap->Coord_To_Pixel(Map[cell].Cell_Coord(), view_px)) continue;
		Point2D const screen = Observer_Zoom_View_To_Screen(view_px + TacticalRect.Top_Left());
		if (screen.X + 48 < clip.X || screen.X - 48 >= clip.X + clip.Width
			|| screen.Y + 32 < clip.Y || screen.Y - 32 >= clip.Y + clip.Height) {
			continue;
		}
		bool const accent = (sp.Index == active_start);
		Draw_Field_Diamond(surface, cell, accent ? 0.98f : 0.65f, accent ? 0.82f : 0.80f, accent ? 0.34f : 0.90f,
			accent ? 0.24f : 0.12f, 0.85f, accent ? 1.3f : 0.9f);
		Rect plate;
		Draw_Number_Plate(surface, clip, screen, sp.Index + 1, accent, false, px_scale, plate);
		if (plate.Is_Valid() && plate.Is_Point_Within(pointer) && over_field) {
			Draw_Number_Plate(surface, clip, screen, sp.Index + 1, accent, true, px_scale, plate);
		}
	}
}


void Draw_Base_Plan_Ghosts(Surface & surface, std::string_view house_name)
{
	if (!TacticalMap || !MapSession::Is_Open() || house_name.empty()) return;
	std::uint64_t const rev = MapSession::Revision();
	if (Overlay.BaseRevision != rev || Compare_NoCase(Overlay.BaseHouse, house_name) != 0) {
		Overlay.BaseRevision = rev;
		Overlay.BaseHouse = std::string(house_name);
		Overlay.BaseNodes = MapObjects::Read_Base_Nodes(MapSession::Project().Text(), house_name);
	}
	for (MapObjects::BaseNode const & node : Overlay.BaseNodes) {
		Cell const origin(node.At.X, node.At.Y);
		if (!Map.In_Radar(origin)) continue;
		StructType const sid = BuildingTypeClass::From_Name(node.Type.c_str());
		BuildingTypeClass const * const btype = (sid != STRUCT_NONE && int(sid) < BuildingTypes.Count())
			? BuildingTypes[sid] : nullptr;
		int sum_x = 0, sum_y = 0, cnt = 0;
		if (btype != nullptr && btype->Occupy_List(false) != nullptr) {
			for (Cell const * list = btype->Occupy_List(false); *list != REFRESH_EOL; ++list) {
				Cell const c(origin.X + list->X, origin.Y + list->Y);
				if (!Map.In_Radar(c)) continue;
				Draw_Field_Diamond(surface, c, 0.34f, 0.86f, 0.96f, 0.22f, 0.90f, 1.1f);
				sum_x += c.X;
				sum_y += c.Y;
				++cnt;
			}
		}
		if (cnt == 0) {
			Draw_Field_Diamond(surface, origin, 0.34f, 0.86f, 0.96f, 0.22f, 0.90f, 1.1f);
			sum_x = origin.X;
			sum_y = origin.Y;
			cnt = 1;
		}
		Draw_Field_Plate(surface, Cell(sum_x / cnt, sum_y / cnt), node.Index + 1, false, false);
	}
}

}
