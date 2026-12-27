/*
 * The arches below the elevated road bridges (archbridge.h): finding the crossings that have them, and drawing them slice by slice.
 */

#include "always.h"

#include "archbridge.h"

#include "_map.h"
#include "_surface.h"
#include "_theater.h"
#include "ccfile.h"
#include "damagefx.h"
#include "data.h"
#include "draw.h"
#include "globals.h"
#include "gpusprite.h"
#include "inline.h"
#include "isotype.h"
#include "lightcon.h"
#include "map.h"
#include "narrowhigh.h"
#include "overtype.h"
#include "scenario.h"
#include "shapeset.h"
#include "spritefx.h"
#include "tactical.h"
#include "tc_engine_glue.h"

#include <algorithm>
#include <unordered_map>
#include <vector>

namespace {

	enum { TWO_LANES = 2, WIDE = 3 };

	struct SliceStruct {
		int Lanes;
		int Cells;			// Of its arch.
		int Slice;			// Counted from the arch's low end.
		bool IsEastWest;
		bool IsPier;		// Does one of the drawn piers stand on its low side?
		bool IsWet;			// In the water?
	};

	std::unordered_map<int, SliceStruct> _Slices;		// By map cell.


	int Key(Cell const & cell)
	{
		return(cell.Y * MAP_CELL_W + cell.X);
	}


	Cell Along(bool east_west)
	{
		return(east_west ? Cell(1, 0) : Cell(0, 1));
	}


	SliceStruct const * Slice_At(Cell const & cell)
	{
		auto const found = _Slices.find(Key(cell));
		return(found != _Slices.end() ? &found->second : NULL);
	}


	ShapeSet const * Shapes(int lanes)
	{
		struct Entry {
			TheaterType Theater;
			int Lanes;
			ShapeSet const * Shapes;
		};
		static std::vector<Entry> _loaded;		// Kept for the session: the sprite atlas knows shapes by their address.

		for (Entry const & entry : _loaded) {
			if (entry.Theater == Scen->Theater && entry.Lanes == lanes) {
				return(entry.Shapes);
			}
		}
		char const * const name = (lanes == WIDE) ? "ARCHRD" : "ARCHTW";
		char fullname[_MAX_FNAME+_MAX_EXT];
		_makepath(fullname, NULL, NULL, name, Theater_Art_Suffix(name, Scen->Theater));
		CCFileClass file(fullname);
		ShapeSet const * shapes = file.Is_Available() ? (ShapeSet const *)Load_Alloc_Data(file) : NULL;
		Tc32_On_Shp_Loaded(fullname, shapes);
		if (shapes != NULL && shapes->Get_Count() < ArchBridge::FRAMES) {
			shapes = NULL;
		}
		_loaded.push_back({ Scen->Theater, lanes, shapes });
		return(shapes);
	}


	/*
	 * Is this a cell of the deck row of a wide road bridge, whether its piece still hangs there or not?
	 */
	bool Is_Wide_Deck(CellClass const & cell)
	{
		if (cell.IsBridgeDeck) {
			return(cell.Is_Overlay_Bridge());
		}
		bool rail = false;
		return(NarrowHigh::Stock_Fallen_At(cell, rail) && !rail);
	}


	/*
	 * What it costs to stand a pier on the low side of a deck cell. Its foot lies between the last lane and the ground beside the bridge.
	 */
	int Footing(Cell const & deck, bool east_west, int lanes, bool & wet)
	{
		Cell const along = Along(east_west);
		Cell const across = Along(!east_west);
		Cell const lane = (lanes == WIDE) ? deck + across : deck;
		Cell const around[] = { lane, lane - along, lane + across, lane + across - along };

		int cost = 0;
		int water = 0;
		for (Cell const & at : around) {
			if (!Map.In_Radar(at)) {
				return(ArchBridge::FOOTING_BLOCKED);
			}
			CellClass const & ground = Map[at];
			LandType const land = (ground.ITType >= 0 && ground.ITType < IsometricTileTypes.Count()) ? IsometricTileTypes[ground.ITType]->Land_Type(ground.SubTile) : LAND_CLEAR;
			if (land == LAND_WATER || ground.Is_Tile_Water()) {
				water++;
				cost += ArchBridge::FOOTING_WATER;
			} else if (ground.Height != Map[deck].Height) {
				cost += ArchBridge::FOOTING_BLOCKED;
			} else if (land == LAND_BEACH || land == LAND_ROCK) {
				cost += ArchBridge::FOOTING_SHORE;
			} else if (land == LAND_ROAD || land == LAND_RAILROAD || land == LAND_TUNNEL) {
				cost += ArchBridge::FOOTING_BLOCKED;
			} else {
				cost += ArchBridge::FOOTING_DRY;
			}
		}
		wet = water * 2 > int(std::size(around));
		return((cost + 2) / int(std::size(around)));
	}


	/*
	 * Hangs arches below the deck cells between two banks or solid piers.
	 */
	void Lay(Cell const & first, bool east_west, int lanes, int length)
	{
		Cell const along = Along(east_west);
		std::vector<int> footing(length, 0);
		std::vector<char> wet(length, 0);
		Cell at = first;
		for (int index = 0; index < length; index++, at += along) {
			bool in_water = false;
			footing[index] = Footing(at, east_west, lanes, in_water);
			wet[index] = in_water;
		}

		std::vector<int> ends = ArchBridge::Piers(footing);
		ends.push_back(length);
		int from = 0;
		at = first;
		for (int const end : ends) {
			int const cells = end - from;
			for (int slice = 0; slice < cells; slice++, at += along) {
				if (cells >= ArchBridge::SHORTEST && cells <= ArchBridge::LONGEST) {
					_Slices[Key(at)] = { lanes, cells, slice, east_west, slice == 0 && from > 0, slice == 0 && wet[from] };
				}
			}
			from = end;
		}
	}


	/*
	 * The first cell of the crossing a wide deck belongs to, its heads and solid piers included.
	 */
	Cell First_Of_Crossing(Cell const & deck, bool east_west)
	{
		Cell at = deck;
		for (int guard = 0; guard < MAP_CELL_W; guard++) {
			Cell const before = at - Along(east_west);
			if (!Map.In_Radar(before) || !(Map[before].Is_Tile_Bridge() || Is_Wide_Deck(Map[before]))) {
				break;
			}
			at = before;
		}
		return(at);
	}
}


void ArchBridge::Read_Map(void)
{
	_Slices.clear();
	int const share = IsometricTileTypeClass::ArchBridgeShare;
	if (share <= 0) {
		return;
	}

	Map.Reset_Iterator();
	for (CellClass const * cell = Map.Iterate(); cell != NULL; cell = Map.Iterate()) {
		NarrowHigh::SpanStruct span;
		if (NarrowHigh::Span_From(*cell, span)) {
			if (span.IsHung) {
				continue;
			}
			NarrowHigh::SpanStruct first;
			if (span.Lanes == TWO_LANES && !span.IsRail && NarrowHigh::First_Span_Near(span.From, first)
				&& Is_Chosen(first.From.X, first.From.Y, share) && Shapes(TWO_LANES) != NULL) {
				Lay(span.Deck_Cell(0), span.IsEastWest, TWO_LANES, span.Length);
			}
			continue;
		}
		if (!Is_Wide_Deck(*cell)) {
			continue;
		}
		bool const east_west = cell->IsBridgeEastWest;
		Cell const along = Along(east_west);
		Cell at = cell->CellID;
		if (Map.In_Radar(at - along) && Is_Wide_Deck(Map[at - along])) {
			continue;		// Not where these decks begin.
		}
		Cell const first = First_Of_Crossing(at, east_west);
		if (!Is_Chosen(first.X, first.Y, share) || Shapes(WIDE) == NULL) {
			continue;
		}
		int length = 0;
		while (Map.In_Radar(at) && Is_Wide_Deck(Map[at])) {
			at += along;
			length++;
		}
		Lay(cell->CellID, east_west, WIDE, length);
	}

	for (int lanes = TWO_LANES; lanes <= WIDE; lanes++) {
		if (std::any_of(_Slices.begin(), _Slices.end(), [&](auto const & entry) { return(entry.second.Lanes == lanes); })) {
			Tc32_Sprite(Shapes(lanes));		// Its HD art now, not in the frame that first shows it.
		}
	}
}


bool ArchBridge::Is_Arch(Cell const & cell)
{
	return(!_Slices.empty() && Slice_At(cell) != NULL);
}


Rect ArchBridge::Render_Rect(Point2D const & middle)
{
	enum { SIDE = 80, UP = 56, DOWN = 88 };
	return(Rect(middle.X - SIDE, middle.Y - UP, 2 * SIDE, UP + DOWN));
}


/// <summary>
/// Draws what hangs below one deck cell: its slice of the arch, the pier on its low side and what the water shows of both. Where the
/// deck has come down only the pier stands, and the arch ends torn on either side of the gap.
/// The side turned to the viewer is a picture that stands upright along the last lane, so traffic under the deck goes behind it and
/// whatever drives beside the bridge stays in front.
/// </summary>
/// <param name="xpoint">The pixel position to draw the cell at.</param>
/// <param name="cliprect">The clipping rectangle to draw within.</param>
void ArchBridge::Draw(CellClass & cell, Point2D const & xpoint, Rect const & cliprect)
{
	enum { BEHIND = 5, WALL = 1, FOOT = 3, LEG_ROW = 4 };		// Depths against the ground line of the near side, in rows.
	static constexpr float SHOWN_BY_WATER = 0.5f;		// As much as of the steel truss (CellClass::Draw_Truss).

	SliceStruct const * const slice = _Slices.empty() ? NULL : Slice_At(cell.CellID);
	ShapeSet const * const shapes = (slice != NULL) ? Shapes(slice->Lanes) : NULL;
	if (shapes == NULL) {
		return;
	}
	bool const east_west = slice->IsEastWest;
	int const index = Slice_Index(east_west, slice->Cells, slice->Slice);

	if (cell.Drawer == NULL) {
		cell.Init_Drawer();
	}
	LightConvertClass * drawer = cell.Drawer;
	int brightness = cell.Brightness;
	int tile_brightness = cell.TileBrightness;
	int alt_brightness = cell.AltBrightness;
	int red = cell.RedTint;
	int green = cell.GreenTint;
	int blue = cell.BlueTint;
	if (GpuSprite_Light_Frame()) {
		cell.Pick_Gpu_Base_Drawer(drawer, brightness, tile_brightness, alt_brightness, red, green, blue);
		if (drawer == NULL) {
			drawer = cell.Drawer;
		}
	}

	DamageCellScope const damage_look(cell);
	TheaterArtScope const theater_art(true);
	WeatheringState const weathering = Gpu_Weathering_For_Overlay(true, 0, 0, true);
	WeatheringScope const weather(weathering, weathering.active);

	Point2D const ground = xpoint - cliprect.Top_Left() + Point2D(ISO_TILE_PIXEL_W / 2, ISO_TILE_PIXEL_H / 2 + TacticalRect.Y - LEVEL_PIXEL_H_1 * cell.Height);
	int const low = -2 - LEVEL_PIXEL_H_1 * cell.Height;
	ShapeFlags_Type const flags = (ShapeFlags_Type)(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA | SHAPE_ZWRITE);

	auto const draw = [&](int frame, int depth, ZGradientType zgrad, Point2D const & shift = Point2D(0, 0)) {
		Draw_Shape(*LogicalSurface, *drawer, shapes, frame, ground + shift, cliprect, flags, 0, depth, zgrad, alt_brightness);
	};
	/*
	 * Upright pictures count their depth from their lowest row. That row lies above the line on the ground the thing stands over.
	 */
	auto const draw_upright = [&](int frame, int row, int depth, int drop = 0) {
		Rect const rect = shapes->Get_Rect(frame);
		int const lift = std::max(row - (rect.Y + rect.Height - shapes->Get_Height() / 2), 0);
		draw(frame, depth - lift - lift / 3 + drop, ZGRAD_90DEG, Point2D(0, drop));
	};
	auto const draw_mirror = [&](int frame, int behind = 0) {		// Half cells further away than the near side.
		if (GpuSprite_Skip_Cpu) {
			GpuSprite_Set_Mirror_Only(true);
			bool const faint = SpriteFx_Tag_Frame_Blend(SHOWN_BY_WATER);
			draw(frame, low - LEVEL_PIXEL_H_1 * BRIDGE_CELL_HEIGHT, ZGRAD_GROUND,
				Point2D((east_west ? behind : -behind) * (ISO_TILE_PIXEL_W / 4), -behind * (ISO_TILE_PIXEL_H / 4)));
			SpriteFx_Clear(faint);
			GpuSprite_Set_Mirror_Only(false);
		}
	};

	GpuSprite_Set_Deck(2);		// No road for the lamps; what the water shows of it is a picture of its own.
	if (slice->IsPier) {
		draw(Pier_Frame(east_west, slice->IsWet, PART_WALL), low - WALL, ZGRAD_GROUND);
	}

	int const near_row = ISO_TILE_PIXEL_H / 4 * (2 * slice->Lanes - 3);		// The line below the near rib, in the middle of the cell.
	if (cell.IsBridgeDeck) {
		int const state = cell.OverlayData % OVERLAYDATA_BRIDGE_NS_FULL1;
		draw_upright(index + (state >= OVERLAYDATA_BRIDGE_EW_DAMAGED ? int(SHAKEN) : 0), near_row, low + BEHIND);
		for (int rib = 2 * slice->Lanes; rib >= 0; rib -= (slice->Lanes == WIDE) ? 3 : 4) {
			draw_mirror(MIRROR + index, rib);
		}
	} else {
		float age = 0.0f;
		if (slice->Lanes == WIDE) {
			NarrowHigh::Piece_Falling(cell.CellID, age);
		} else {
			NarrowHigh::SpanStruct span;
			int at = 0;
			age = NarrowHigh::Fallen_At(cell, span, at) ? NarrowHigh::Fall_Age(span, at) : 1.0e6f;
		}
		if (age < float(NarrowHigh::FALL_FRAMES)) {
			float const fallen = std::max(age, 0.0f) / float(NarrowHigh::FALL_FRAMES);
			bool const fading = SpriteFx_Tag_Frame_Blend(1.0f - fallen);
			draw_upright(index + SHAKEN, near_row, low + BEHIND, int(float(LEVEL_PIXEL_H_1 * BRIDGE_CELL_HEIGHT) * fallen * fallen));
			SpriteFx_Clear(fading);
		}
		Cell const along = Along(east_west);
		if (slice->Slice == 0 || Map[cell.CellID - along].IsBridgeDeck) {
			draw_upright(TORN + 2 * index, near_row, low + BEHIND);
		}
		if (slice->Slice == slice->Cells - 1 || Map[cell.CellID + along].IsBridgeDeck) {
			draw_upright(TORN + 2 * index + 1, near_row, low + BEHIND);
		}
	}

	if (slice->IsPier) {
		draw(Pier_Frame(east_west, slice->IsWet, PART_FOOT), low - FOOT, ZGRAD_GROUND);
		draw_upright(Pier_Frame(east_west, slice->IsWet, PART_LEG), ISO_TILE_PIXEL_H / 2 * (slice->Lanes - 2) + LEG_ROW, low);
		draw_mirror(Pier_Frame(east_west, true, PART_MIRROR));
	}
	GpuSprite_Set_Deck(0);
}
