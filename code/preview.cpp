/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "preview.h"
#include "previewscale.h"

#include "_keyboar.h"
#include "_map.h"
#include "_surface.h"
#include "_tactica.h"
#include "abuffer.h"
#include "ccfile.h"
#include "ccini.h"
#include "ccmapini.h"
#include "cell.h"
#include "dbgprint.h"
#include "dsurface.h"
#include "globals.h"
#include "house.h"
#include "imagefallback.h"
#include "inline.h"
#include "keyboard.h"
#include "pngsurface.h"
#include "isotype.h"
#include "language/language.h"
#include "lightcon.h"
#include "lzopipe.h"
#include "lzostraw.h"
#include "overlayhost.h"
#include "overtype.h"
#include "ownrdraw.h"
#include "pcx.h"
#include "mainopt.h"
#include "mapgen.h"
#include "maptrial.h"
#include "modemaps.h"
#include "mplayer.h"
#include "scenario.h"
#include "session.h"
#include "shelldialogs.h"
#include "shellload.h"
#include "shellscreen.h"
#include "surface.h"
#include "tactical.h"
#include "tc_engine_glue.h"
#include "terrain.h"
#include "version.h"
#include "windlg.h"
#include "xpipe.h"
#include "xstraw.h"
#include "zbuffer.h"

#include "color.hh"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cwchar>
#include <memory>
#include <string>
#include <vector>


/// <summary>
/// Creates an empty map preview.
/// The object starts out with no picture at all. One must be rendered or read in
/// before the preview can be drawn.
/// </summary>
MapPreviewClass::MapPreviewClass(void) :
	SurfacePtr(NULL),
	Scale(1)
{
	for (int i = 0; i < MAX_PREVIEW_WAYPOINTS; i++) {
		Waypoints[i].Valid = false;
		Waypoints[i].NormX = 0.0f;
		Waypoints[i].NormY = 0.0f;
	}
}


/// <summary>
/// Discards any preview image this object is holding.
/// </summary>
MapPreviewClass::~MapPreviewClass(void)
{
	if (SurfacePtr != NULL) {
		delete SurfacePtr;
		SurfacePtr = NULL;
	}
}


/// <summary>
/// Draws the preview image into a dialog.
/// This routine is used by the scenario selection dialogs. The picture is scaled to fit
/// the preview frame of the window while keeping its proportions.
/// </summary>
/// <param name="window">The dialog window that owns the preview frame.</param>
void MapPreviewClass::Blit_Preview(HWND window)
{
	ValidateRect(window, NULL);

	if (SurfacePtr != NULL) {
		RECT winrect;
		Get_Display_Rect(GetDlgItem(window, IDC_PREVIEW_FRAME), &winrect);
		Rect framerect(winrect.left, winrect.top, winrect.right - winrect.left, winrect.bottom - winrect.top);
		Rect destrect;
		Rect srcrect = SurfacePtr->Get_Rect();
		int scale = std::min(1000 * framerect.Width / srcrect.Width, 1000 * framerect.Height / srcrect.Height);

		destrect.X = framerect.X + framerect.Width / 2 - (scale * srcrect.Width) / 2000;
		destrect.Y = framerect.Y + framerect.Height / 2 - (scale * srcrect.Height) / 2000;
		destrect.Width = (scale * srcrect.Width) / 1000;
		destrect.Height = (scale * srcrect.Height) / 1000;
		AlternateSurface->Blit_From(destrect, *SurfacePtr, SurfacePtr->Get_Rect(), false, false);

		// Draw numbered start position markers onto AlternateSurface
		void * vbuf = AlternateSurface->Lock();
		if (vbuf != NULL) {
			int stride = AlternateSurface->Stride();
			char * base = (char *)vbuf;
			int const r = 6;
			int const r_sq = r * r;
			int const r_inner_sq = (r - 1) * (r - 1);
			uint16_t const color_border = (uint16_t)DSurface::Build_Hicolor_Pixel(235, 240, 245);
			uint16_t const color_bg = (uint16_t)DSurface::Build_Hicolor_Pixel(14, 22, 30); // Dark neutral disc, clear of house and vein colors
			uint16_t const color_fg = (uint16_t)DSurface::Build_Hicolor_Pixel(235, 240, 245);

			// 3x5 font bitmaps for digits 1..8 (each row 3 bits wide)
			static unsigned char const digit_font[8][5] = {
				{ 0x02, 0x06, 0x02, 0x02, 0x07 }, // 1
				{ 0x07, 0x01, 0x07, 0x04, 0x07 }, // 2
				{ 0x07, 0x01, 0x07, 0x01, 0x07 }, // 3
				{ 0x05, 0x05, 0x07, 0x01, 0x01 }, // 4
				{ 0x07, 0x04, 0x07, 0x01, 0x07 }, // 5
				{ 0x07, 0x04, 0x07, 0x05, 0x07 }, // 6
				{ 0x07, 0x01, 0x01, 0x01, 0x01 }, // 7
				{ 0x07, 0x05, 0x07, 0x05, 0x07 }  // 8
			};

			for (int w = 0; w < MAX_PREVIEW_WAYPOINTS; w++) {
				if (!Waypoints[w].Valid) {
					continue;
				}
				int center_x = destrect.X + (int)(Waypoints[w].NormX * (float)destrect.Width + 0.5f);
				int center_y = destrect.Y + (int)(Waypoints[w].NormY * (float)destrect.Height + 0.5f);

				// Draw badge circle
				for (int dy = -r; dy <= r; dy++) {
					int const py = center_y + dy;
					if (py < destrect.Y || py >= destrect.Y + destrect.Height) continue;
					uint16_t * line = (uint16_t *)(base + py * stride);
					for (int dx = -r; dx <= r; dx++) {
						int const px = center_x + dx;
						if (px < destrect.X || px >= destrect.X + destrect.Width) continue;
						int dist_sq = dx * dx + dy * dy;
						if (dist_sq <= r_sq) {
							line[px] = (dist_sq >= r_inner_sq) ? color_border : color_bg;
						}
					}
				}

				// Draw digit centered in badge
				if (w < 8) {
					for (int row = 0; row < 5; row++) {
						int const py = center_y - 2 + row;
						if (py < destrect.Y || py >= destrect.Y + destrect.Height) continue;
						uint16_t * line = (uint16_t *)(base + py * stride);
						unsigned char bits = digit_font[w][row];
						for (int col = 0; col < 3; col++) {
							if (bits & (0x04 >> col)) {
								int const px = center_x - 1 + col;
								if (px >= destrect.X && px < destrect.X + destrect.Width) {
									line[px] = color_fg;
								}
							}
						}
					}
				}
			}
			AlternateSurface->Unlock();
		}

		if (VisibleSurface != NULL) {
			VisibleSurface->Blit_From(destrect, *AlternateSurface, destrect, false, false);
		}
	}
}


// Gives a cell a relief shade from its height difference to the cell above it on screen, lit from the top.
static int Preview_Relief_Percent(CellClass const * cptr)
{
	Cell cell = cptr->CellID;
	Cell above(cell.X - 1, cell.Y - 1);
	if (!Map.In_Radar(above) || cptr->Cell_Building() != NULL) {
		return(0);
	}
	int delta = (int)cptr->Height - (int)Map[above].Height;
	if (delta > 3) delta = 3;
	if (delta < -3) delta = -3;
	return(delta * 10);
}


/// <summary>
/// <summary>
/// The width in pixels of one row of the diamond shaped terrain tile art.
/// The art is stored as only the pixels inside the diamond, row after row, so a row's width
/// says how many entries it takes.
/// </summary>
static int Iso_Art_Row_Width(int row)
{
	return((row < 12) ? 4 * (row + 1) : 4 * (23 - row));
}


/// <summary>
/// Converts a map cell into the map pixel at the center of its terrain tile.
/// </summary>
static Point2D Cell_To_Map_Pixel(Cell cell)
{
	int x;
	int y;
	TacticalMap->Lepton_To_Map_Pixel(Coord(cell).X, Coord(cell).Y, x, y);
	return(Point2D(x, y));
}


/// <summary>
/// Lightens or darkens a color by a percentage, towards white or towards black.
/// </summary>
static int Shade_Preview_Channel(int value, int percent)
{
	if (percent > 0) {
		value += (255 - value) * percent / 100;
	} else if (percent < 0) {
		value += value * percent / 100;
	}
	return(std::clamp(value, 0, 255));
}


struct PreviewSum
{
	unsigned R;
	unsigned G;
	unsigned B;
	unsigned N;
};


/// Converts a map cell into its location on the preview.
/// </summary>
/// <returns>Returns with the preview pixel that the cell falls on.</returns>
Point2D MapPreviewClass::Cell_To_Preview_Pixel(Cell cell) const
{
	int x;
	int y;
	TacticalMap->Lepton_To_Map_Pixel(Coord(cell).X, Coord(cell).Y, x, y);
	return(Point2D(x / ISO_TILE_PIXEL_W, y / ISO_TILE_PIXEL_H));
}


/// <summary>
/// Makes the preview from the classic view's own drawing of the whole playable area, averaged down in linear
/// light with start positions marked. Returns false, leaving the object as it was, when no view exists to draw with.
/// </summary>
bool MapPreviewClass::Create_Rendered_Preview(int scale)
{
	if (TacticalMap == NULL || Map.LocalRect.Width <= 0 || Map.LocalRect.Height <= 0) {
		return(false);
	}

	Rect const play_rect = TacticalMap->Play_Area_World_Rect();
	MapBounds::Box const bounds = PreviewScale::Preview_Bounds(
		MapBounds::Box{ play_rect.X, play_rect.Y, play_rect.Width, play_rect.Height },
		Map.LocalRect.Width,
		Map.LocalRect.Height);
	Rect const world(bounds.X, bounds.Y, bounds.Width, bounds.Height);
	if (world.Width <= 0 || world.Height <= 0) {
		return(false);
	}

	static int const TILE_W = 1024;
	static int const TILE_H = 768;
	DSurface tile(TILE_W, TILE_H);
	if (tile.Bytes_Per_Pixel() != 2) {
		return(false);
	}

	// Every 16-bit pixel value to linear light once, so the format of the surface need not be assumed.
	static std::vector<PreviewScale::Accumulator::Light> linear;
	if (linear.empty()) {
		linear.resize(65536);
		for (int value = 0; value < 65536; value++) {
			RGBClass const rgb = DSurface::Deconstruct_Hicolor_Pixel(value);
			linear[value] = { PreviewScale::To_Linear(rgb.Get_Red()), PreviewScale::To_Linear(rgb.Get_Green()), PreviewScale::To_Linear(rgb.Get_Blue()) };
		}
	}

	// Wall and vein drawing dereference PlayerPtr, which in the menus is NULL or may name a house of a map loaded earlier.
	// A pointer that names no house of this map is not put back afterwards: NULL is.
	struct PlayerStandIn
	{
		HouseClass * Saved;
		PlayerStandIn() : Saved((PlayerPtr != NULL && Houses.ID(PlayerPtr) >= 0) ? PlayerPtr : NULL) { if (Saved == NULL) PlayerPtr = Houses.Count() > 0 ? Houses[0] : NULL; }
		~PlayerStandIn() { PlayerPtr = Saved; }
	} const stand_in;
	if (PlayerPtr == NULL) {
		return(false);
	}
	Tc32SyncScope const sync_hd;

	PreviewScale::Accumulator average(world.Width, world.Height, scale);
	ZBuffer scratch_depth(Rect(0, 0, TILE_W, TILE_H));
	ABuffer scratch_alpha(Rect(0, 0, TILE_W, TILE_H));

	for (int ty = 0; ty < world.Height; ty += TILE_H) {
		for (int tx = 0; tx < world.Width; tx += TILE_W) {
			if (ModeMaps::Stop_Requested()) return false;
			int const w = std::min(TILE_W, world.Width - tx);
			int const h = std::min(TILE_H, world.Height - ty);
			if (!TacticalMap->Render_Snapshot(Rect(world.X + tx, world.Y + ty, w, h), tile, &scratch_depth, &scratch_alpha)) {
				return(false);
			}

			unsigned char const * base = (unsigned char const *)tile.Lock();
			if (base == NULL) {
				return(false);
			}
			int const stride = tile.Stride();
			for (int y = 0; y < h; y++) {
				average.Add_Row(tx, ty + y, w, (unsigned short const *)(base + y * stride), linear.data());
			}
			tile.Unlock();
		}
	}

	if (SurfacePtr != NULL) {
		delete SurfacePtr;
	}
	Scale = scale;
	SurfacePtr = new DSurface(average.Out_Width(), average.Out_Height());
	SurfacePtr->Fill(0);
	SurfacePtr->Lock();
	for (int y = 0; y < average.Out_Height(); y++) {
		for (int x = 0; x < average.Out_Width(); x++) {
			int r, g, b;
			if (average.Resolve(x, y, r, g, b)) {
				SurfacePtr->Put_Pixel(Point2D(x, y), DSurface::Build_Hicolor_Pixel(r, g, b));
			}
		}
	}
	SurfacePtr->Unlock();

	for (int i = 0; i < MAX_PREVIEW_WAYPOINTS; i++) {
		Waypoints[i].Valid = false;
	}
	for (int i = 0; i < MAX_START_POSITIONS && i < MAX_PREVIEW_WAYPOINTS; i++) {
		if (Scen->Is_Valid_Waypoint(i)) {
			Cell const cell = Scen->Get_Waypoint_Cell(i);
			Point2D pos = TacticalMap->Coord_To_Pixel_Absolute(Coord_Whole(Coord(cell)));
			pos.Y += ISO_TILE_PIXEL_H / 2 - Map[cell].Height * (ISO_TILE_PIXEL_H / 2);
			Waypoints[i].NormX = (float)(pos.X - world.X) / (float)world.Width;
			Waypoints[i].NormY = (float)(pos.Y - world.Y) / (float)world.Height;
			Waypoints[i].Valid = true;
		}
	}
	return(true);
}


/// <summary>
/// Creates the preview image of the current map.
/// This routine renders the playable area of the map into a miniature picture, coloring
/// each cell according to its terrain, tiberium, and overlay, and marking the player
/// starting positions. The picture becomes this object's current preview.
/// </summary>
void MapPreviewClass::Create_Preview(int scale, bool rendered)
{
	if (rendered && ModeMaps::Stop_Requested()) return;
	CellClass *cptr;

	scale = PreviewScale::Fit_Scale(Map.LocalRect.Width * ISO_TILE_PIXEL_W, Map.LocalRect.Height * ISO_TILE_PIXEL_H, scale);
	if (rendered && Create_Rendered_Preview(scale)) {
		return;
	}
	if (rendered && ModeMaps::Stop_Requested()) {
		return;
	}
	// When CPU snapshot rendering cannot draw without 8-bit .SHP files (or GPU isn't initialized), fall back to SHPMETA-backed radar color preview.
	Scale = scale;

	/*
	**	The terrain art is turned into colors through the standard tile drawer at normal lighting.
	*/
	int palette_r[256];
	int palette_g[256];
	int palette_b[256];
	bool have_palette = false;
	LightConvertClass * drawer = IsometricTileTypeClass::Find_Or_Make_Drawer(1000, 1000, 1000);
	if (drawer != NULL) {
		for (int i = 0; i < 256; i++) {
			RGBClass rgb = DSurface::Deconstruct_Hicolor_Pixel(drawer->Convert_Pixel(i));
			palette_r[i] = rgb.Get_Red();
			palette_g[i] = rgb.Get_Green();
			palette_b[i] = rgb.Get_Blue();
		}
		have_palette = true;
	}

	/*
	**	Find the map pixel area that the playable cells cover, tile art included. One preview pixel
	**	stands for 24 / scale map pixels in each direction.
	*/
	int const art_w = 48;
	int const art_h = 24;
	int minx = 1000000;
	int miny = 1000000;
	int maxx = -1000000;
	int maxy = -1000000;

	Map.Reset_Iterator();
	cptr = Map.Iterate();
	while (cptr != NULL) {
		if (Map.In_Local_Radar(cptr->CellID, false)) {
			Point2D pos = Cell_To_Map_Pixel(cptr->CellID);
			minx = std::min(minx, pos.X - art_w / 2);
			maxx = std::max(maxx, pos.X + art_w / 2);
			miny = std::min(miny, pos.Y - art_h / 2);
			maxy = std::max(maxy, pos.Y + art_h / 2);
		}
		cptr = Map.Iterate();
	}
	if (maxx < minx || maxy < miny) {
		minx = miny = 0;
		maxx = maxy = PreviewScale::MAP_PIXELS_PER_PREVIEW_PIXEL;
	} else {
		MapBounds::Box const bounds = PreviewScale::Preview_Bounds(
			MapBounds::Box{ minx, miny, maxx - minx, maxy - miny },
			Map.LocalRect.Width,
			Map.LocalRect.Height);
		minx = bounds.X;
		miny = bounds.Y;
		maxx = bounds.X + bounds.Width;
		maxy = bounds.Y + bounds.Height;
	}

	int const width = PreviewScale::Output_Size(maxx - minx, scale);
	int const height = PreviewScale::Output_Size(maxy - miny, scale);

	if (SurfacePtr != NULL) {
		delete SurfacePtr;
	}

	SurfacePtr = new DSurface(width, height);
	SurfacePtr->Fill(0);

	int rowbase[24];
	int run = 0;
	for (int row = 0; row < art_h; row++) {
		rowbase[row] = run;
		run += Iso_Art_Row_Width(row);
	}

	/*
	**	Every pixel of every cell's tile art is dropped onto the preview pixel it falls on, and the
	**	preview pixel shows the average of what landed on it.
	*/
	std::vector<PreviewSum> sums((size_t)width * height, PreviewSum{0, 0, 0, 0});

	Map.Reset_Iterator();
	cptr = Map.Iterate();
	while (cptr != NULL) {
		Cell cell = cptr->Fetch_CellID();
		if (Map.In_Local_Radar(cell, false)) {
			unsigned char unknown = 0;
			unsigned int packed = Map[cell].Preview_Cell_Color(unknown, false);
			unsigned int terrain_packed = Map[cell].Preview_Cell_Color(unknown, true);
			Point2D pos = Cell_To_Map_Pixel(cell);

			/// A building or a high bridge paints the whole cell in one color.
			bool const flat = (packed != terrain_packed) || cptr->IsUnderBridge;

			bool hasradarcolor = false;
			int level = 100;
			int radarcolor = 0;

			if (cptr->Overlay != OVERLAY_NONE) {
				OverlayTypeClass *optr = OverlayTypes[cptr->Overlay];
				RGBClass rgb = optr->Get_Radar_Color(cptr->OverlayData);
				if (optr->IsTiberium) {
					// Tiberium shows through over the ground, thicker where the field is denser.
					level = 75;
					hasradarcolor = true;
					radarcolor = DSurface::Build_Hicolor_Pixel(rgb.Get_Red(), rgb.Get_Green(), rgb.Get_Blue());
					if (cptr->OverlayData < 2) {
						level = 25;
					} else if (cptr->OverlayData < 5) {
						level = 50;
					}
				} else if (optr->Land == LAND_RAILROAD || optr->HeapID == OVERLAY_BRIDGE1 || optr->HeapID == OVERLAY_BRIDGE2 || optr->HeapID == OVERLAY_RAIL_BRIDGE1 || optr->HeapID == OVERLAY_RAIL_BRIDGE2 || Overlay_Is_Any_Low_Bridge(optr->HeapID)) {
					// Bridges and railways get a neutral span color, distinct from veins and house colors.
					hasradarcolor = true;
					radarcolor = DSurface::Build_Hicolor_Pixel(112, 106, 98);
				} else if (optr->IsVeins || optr->IsVeinholeMonster || optr->HeapID == OVERLAY_VEINHOLE || optr->HeapID == OVERLAY_VEINHOLE_DUMMY) {
					// The veinhole art has no usable radar color; use a fixed orange-brown that stays clear of the house colors.
					hasradarcolor = true;
					radarcolor = DSurface::Build_Hicolor_Pixel(140, 70, 25);
				} else {
					radarcolor = DSurface::Build_Hicolor_Pixel(rgb.Get_Red(), rgb.Get_Green(), rgb.Get_Blue());
					if (radarcolor != 0) {
						hasradarcolor = true;
					}
				}
			} else {
				TerrainClass *optr = (TerrainClass *)cptr->Cell_Occupier();
				if (optr != NULL && optr->What_Am_I() == RTTI_TERRAIN) {
					hasradarcolor = true;
					level = 75;
					RGBClass const & own = optr->Class->Radar_Color();
					radarcolor = DSurface::Build_Hicolor_Pixel(own.Get_Red(), own.Get_Green(), own.Get_Blue());
				}
			}

			RGBClass const overlay_rgb = DSurface::Deconstruct_Hicolor_Pixel(radarcolor);
			int const relief = Preview_Relief_Percent(cptr);

			RGBClass const lowrgb = DSurface::Deconstruct_Hicolor_Pixel((int)(packed >> 16));
			RGBClass const highrgb = DSurface::Deconstruct_Hicolor_Pixel((int)(packed & 0xFFFF));

			IsoTileRecord const * record = (!flat && have_palette) ? cptr->Terrain_Art() : NULL;
			unsigned char const * art = (record != NULL) ? (unsigned char const *)(record + 1) : NULL;

			// Fallback color for transparent (index 0) diamond pixels on multi-part tiles such as tunnels:
			// average opaque ExtraData pixels first, then non-black preview colors, then clear ground.
			int fb_r = lowrgb.Get_Red();
			int fb_g = lowrgb.Get_Green();
			int fb_b = lowrgb.Get_Blue();
			if (record != NULL && have_palette) {
				if (record->IsHasExtraData != 0 && record->ExtraWidth > 0 && record->ExtraHeight > 0 && record->ExtraOffset > 0) {
					unsigned char const * extra = reinterpret_cast<unsigned char const *>(record) + record->ExtraOffset;
					unsigned er = 0, eg = 0, eb = 0, en = 0;
					int const ecount = record->ExtraWidth * record->ExtraHeight;
					for (int ei = 0; ei < ecount; ei++) {
						int const idx = extra[ei];
						if (idx != 0) {
							er += palette_r[idx];
							eg += palette_g[idx];
							eb += palette_b[idx];
							en++;
						}
					}
					if (en > 0) {
						fb_r = (int)(er / en);
						fb_g = (int)(eg / en);
						fb_b = (int)(eb / en);
					}
				}
				if (fb_r + fb_g + fb_b <= 12) {
					if (highrgb.Get_Red() + highrgb.Get_Green() + highrgb.Get_Blue() > 12) {
						fb_r = highrgb.Get_Red();
						fb_g = highrgb.Get_Green();
						fb_b = highrgb.Get_Blue();
					} else if (IsometricTileTypes.Count() > TILE_CLEAR && IsometricTileTypes[TILE_CLEAR] != NULL) {
						unsigned short const * clear_tile = IsometricTileTypes[TILE_CLEAR]->Preview_Tile(0, cptr->Height);
						RGBClass const clear_rgb = DSurface::Deconstruct_Hicolor_Pixel(clear_tile[0]);
						fb_r = clear_rgb.Get_Red();
						fb_g = clear_rgb.Get_Green();
						fb_b = clear_rgb.Get_Blue();
					}
				}
			}

			for (int py = 0; py < art_h; py++) {
				int const rowwidth = Iso_Art_Row_Width(py);
				int const start = (art_w - rowwidth) / 2;
				for (int i = 0; i < rowwidth; i++) {
					int const px = start + i;
					int r;
					int g;
					int b;
					if (flat) {
						r = lowrgb.Get_Red();
						g = lowrgb.Get_Green();
						b = lowrgb.Get_Blue();
					} else if (art != NULL) {
						int const index = art[rowbase[py] + i];
						if (index != 0) {
							r = palette_r[index];
							g = palette_g[index];
							b = palette_b[index];
						} else {
							r = fb_r;
							g = fb_g;
							b = fb_b;
						}
					} else {
						RGBClass const & pick = (px < art_w / 2) ? lowrgb : highrgb;
						if (pick.Get_Red() + pick.Get_Green() + pick.Get_Blue() > 12) {
							r = pick.Get_Red();
							g = pick.Get_Green();
							b = pick.Get_Blue();
						} else {
							r = fb_r;
							g = fb_g;
							b = fb_b;
						}
					}

					if (hasradarcolor) {
						if (level == 100) {
							r = overlay_rgb.Get_Red();
							g = overlay_rgb.Get_Green();
							b = overlay_rgb.Get_Blue();
						} else {
							r = (overlay_rgb.Get_Red() * level + r * (100 - level)) / 100;
							g = (overlay_rgb.Get_Green() * level + g * (100 - level)) / 100;
							b = (overlay_rgb.Get_Blue() * level + b * (100 - level)) / 100;
						}
					}

					if (relief != 0) {
						r = Shade_Preview_Channel(r, relief);
						g = Shade_Preview_Channel(g, relief);
						b = Shade_Preview_Channel(b, relief);
					}

					int const map_x = pos.X - art_w / 2 + px;
					int const map_y = pos.Y - art_h / 2 + py;
					if (map_x >= minx && map_x < maxx && map_y >= miny && map_y < maxy) {
						int const ux = ((map_x - minx) * scale) / PreviewScale::MAP_PIXELS_PER_PREVIEW_PIXEL;
						int const uy = ((map_y - miny) * scale) / PreviewScale::MAP_PIXELS_PER_PREVIEW_PIXEL;
						if (ux >= 0 && ux < width && uy >= 0 && uy < height) {
							PreviewSum & sum = sums[(size_t)uy * width + ux];
							sum.R += r;
							sum.G += g;
							sum.B += b;
							sum.N++;
						}
					}
				}
			}
		}
		cptr = Map.Iterate();
	}

	SurfacePtr->Lock();
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			PreviewSum const & sum = sums[(size_t)y * width + x];
			if (sum.N > 0) {
				SurfacePtr->Put_Pixel(Point2D(x, y), DSurface::Build_Hicolor_Pixel(sum.R / sum.N, sum.G / sum.N, sum.B / sum.N));
			}
		}
	}
	SurfacePtr->Unlock();

	for (int i = 0; i < MAX_PREVIEW_WAYPOINTS; i++) {
		Waypoints[i].Valid = false;
	}
	int const span_x = std::max(maxx - minx, 1);
	int const span_y = std::max(maxy - miny, 1);
	for (int i = 0; i < MAX_START_POSITIONS && i < MAX_PREVIEW_WAYPOINTS; i++) {
		if (Scen->Is_Valid_Waypoint(i)) {
			Cell cell = Scen->Get_Waypoint_Cell(i);
			Point2D pos = Cell_To_Map_Pixel(cell);
			Waypoints[i].NormX = (float)(pos.X - minx) / (float)span_x;
			Waypoints[i].NormY = (float)(pos.Y - miny) / (float)span_y;
			Waypoints[i].Valid = true;
		}
	}
}


/// <summary>
/// Stores the preview image into the INI database.
/// This routine is used when a scenario is saved. If there is no preview picture on
/// hand, one is rendered from the current map and then discarded again afterwards.
/// </summary>
/// <returns>bool; Was a preview image stored?</returns>
bool MapPreviewClass::Write_INI(CCINIClass & ini)
{
	if (ModeMaps::Stop_Requested()) return false;
	static char const * const PREVIEW = "Preview";
	static char const * const PREVIEWPACK = "PreviewPack";

	/*
	**	Map files carry the original sized picture, so a larger preview is rendered again at that size.
	*/
	if (SurfacePtr == NULL || Scale != 1) {
		MapPreviewClass original;
		original.Create_Preview(1, false);
		return(original.Write_INI(ini));
	}

	bool created = false;

	ini.Clear(PREVIEW);

	ini.Put_Rect(PREVIEW, "Size", SurfacePtr->Get_Rect());

	std::vector<unsigned char> packed(LZOPipe::Worst_Size((std::size_t)SurfacePtr->Get_Width() * SurfacePtr->Get_Height() * sizeof(RGBClass)));
	BufferPipe bpipe(packed.data(), (int)packed.size());
	LZOPipe comp(LZOPipe::COMPRESS);
	comp.Put_To(&bpipe);

	int total = 0;
	RGBClass rgb(0,0,0);

	SurfacePtr->Lock();
	for (int y = 0; y < SurfacePtr->Get_Height(); y++) {
		for (int x = 0; x < SurfacePtr->Get_Width(); x++) {
			int pixel = SurfacePtr->Get_Pixel(Point2D(x,y));
			rgb = DSurface::Deconstruct_Hicolor_Pixel(pixel);

			total += comp.Put(&rgb, sizeof(rgb));
		}
	}
	SurfacePtr->Unlock();

	total += comp.End();
	ini.Clear(PREVIEWPACK);
	if (total > 0) {
		ini.Put_UUBlock(PREVIEWPACK, packed.data(), total);
	}

	if (created) {
		delete SurfacePtr;
		SurfacePtr = NULL;
	}
	return(total > 0);
}


/// <summary>
/// Reads the preview image from the INI database.
/// The picture is rebuilt from the compressed block that Write_INI stored and becomes
/// this object's current preview.
/// </summary>
/// <returns>bool; Was a complete preview image recovered?</returns>
bool MapPreviewClass::Read_INI(CCINIClass const & ini)
{
	static char const * const PREVIEW = "Preview";
	static char const * const PREVIEWPACK = "PreviewPack";

	if (SurfacePtr != NULL) {
		delete SurfacePtr;
		SurfacePtr = NULL;
	}

	Rect rect = ini.Get_Rect(PREVIEW, "Size", Map.LocalRect);
	if (!PreviewScale::Is_Stored_Size(rect.Width, rect.Height)) {
		return(false);
	}

	SurfacePtr = new DSurface(rect.Width, rect.Height);
	if (SurfacePtr->Lock() == NULL) {
		delete SurfacePtr;
		SurfacePtr = NULL;
		return(false);
	}
	SurfacePtr->Unlock();
	SurfacePtr->Fill(0);

	std::vector<unsigned char> packed(LZOPipe::Worst_Size((std::size_t)rect.Width * rect.Height * 3));
	int length = ini.Get_UUBlock(PREVIEWPACK, packed.data(), (int)packed.size());

	if (length > 0) {
		BufferStraw bstraw(packed.data(), length);
		LZOStraw uncomp(LZOStraw::DECOMPRESS);
		uncomp.Get_From(&bstraw);
		unsigned char rgb[3] = {0,0,0};
		SurfacePtr->Lock();

		std::vector<Point2D> raw_red_pts;
		std::vector<unsigned char> black_mask((size_t)SurfacePtr->Get_Width() * (size_t)SurfacePtr->Get_Height(), 0);
		for (int y = 0; y < SurfacePtr->Get_Height(); y++) {
			for (int x = 0; x < SurfacePtr->Get_Width(); x++) {
				if (uncomp.Get(rgb, sizeof(rgb)) != sizeof(rgb)) {
					SurfacePtr->Unlock();
					return(false);
				}
				SurfacePtr->Put_Pixel(Point2D(x,y), DSurface::Build_Hicolor_Pixel(rgb[0], rgb[1], rgb[2]));
				if (rgb[0] == 0 && rgb[1] == 0 && rgb[2] == 0) {
					black_mask[y * SurfacePtr->Get_Width() + x] = 1;
				}
				// Detect raw red start position marker pixels baked into PreviewPack
				// Pure red start marker dots from Westwood map editor are saturated red
				if (rgb[0] >= 180 && rgb[1] <= 55 && rgb[2] <= 55) {
					raw_red_pts.push_back(Point2D(x, y));
				}
			}
		}

		SurfacePtr->Unlock();

		// Stored previews bake veinholes, bridges and railways in as pure black. Chunky blobs are
		// veinholes, thin runs are spans, and black joined to the image border is background.
		{
			int const w = SurfacePtr->Get_Width();
			int const h = SurfacePtr->Get_Height();
			auto is_black = [&](int bx, int by) { return(bx >= 0 && by >= 0 && bx < w && by < h && black_mask[by * w + bx] != 0); };

			std::vector<unsigned char> background((size_t)w * (size_t)h, 0);
			std::vector<int> pending;
			for (int by = 0; by < h; by++) {
				for (int bx = 0; bx < w; bx++) {
					if ((bx == 0 || by == 0 || bx == w - 1 || by == h - 1) && is_black(bx, by)) {
						background[by * w + bx] = 1;
						pending.push_back(by * w + bx);
					}
				}
			}
			while (!pending.empty()) {
				int const at = pending.back();
				pending.pop_back();
				int const ax = at % w;
				int const ay = at / w;
				int const step_x[4] = { 1, -1, 0, 0 };
				int const step_y[4] = { 0, 0, 1, -1 };
				for (int n = 0; n < 4; n++) {
					int const nx = ax + step_x[n];
					int const ny = ay + step_y[n];
					if (is_black(nx, ny) && !background[ny * w + nx]) {
						background[ny * w + nx] = 1;
						pending.push_back(ny * w + nx);
					}
				}
			}

			std::vector<unsigned char> vein((size_t)w * (size_t)h, 0);
			for (int by = 0; by < h; by++) {
				for (int bx = 0; bx < w; bx++) {
					bool core = true;
					for (int dy = -1; dy <= 1 && core; dy++) {
						for (int dx = -1; dx <= 1; dx++) {
							if (!is_black(bx + dx, by + dy)) {
								core = false;
								break;
							}
						}
					}
					if (core) {
						for (int dy = -1; dy <= 1; dy++) {
							for (int dx = -1; dx <= 1; dx++) {
								vein[(by + dy) * w + bx + dx] = 1;
							}
						}
					}
				}
			}

			int const vein_color = DSurface::Build_Hicolor_Pixel(140, 70, 25);
			int const span_color = DSurface::Build_Hicolor_Pixel(112, 106, 98);
			SurfacePtr->Lock();
			for (int by = 0; by < h; by++) {
				for (int bx = 0; bx < w; bx++) {
					if (is_black(bx, by) && !background[by * w + bx]) {
						SurfacePtr->Put_Pixel(Point2D(bx, by), vein[by * w + bx] ? vein_color : span_color);
					}
				}
			}
			SurfacePtr->Unlock();
		}

		// A picture with far more red than a few markers has no markers to find.
		if (raw_red_pts.size() > PreviewScale::MARKER_PIXELS_MAX) {
			raw_red_pts.clear();
		}

		// Cluster connected red pixels into start position dots
		struct DetectedDot {
			float cx;
			float cy;
			int count;
			bool matched;
		};
		std::vector<DetectedDot> red_dots;
		std::vector<bool> pt_used(raw_red_pts.size(), false);
		for (size_t i = 0; i < raw_red_pts.size(); i++) {
			if (pt_used[i]) continue;
			pt_used[i] = true;
			std::vector<size_t> cluster;
			cluster.push_back(i);
			size_t qhead = 0;
			while (qhead < cluster.size()) {
				size_t curr = cluster[qhead++];
				Point2D p1 = raw_red_pts[curr];
				for (size_t j = 0; j < raw_red_pts.size(); j++) {
					if (!pt_used[j]) {
						Point2D p2 = raw_red_pts[j];
						if (std::abs(p1.X - p2.X) <= 3 && std::abs(p1.Y - p2.Y) <= 3) {
							pt_used[j] = true;
							cluster.push_back(j);
						}
					}
				}
			}
			if (cluster.size() >= 1) {
				double sx = 0, sy = 0;
				for (size_t c : cluster) {
					sx += raw_red_pts[c].X;
					sy += raw_red_pts[c].Y;
				}
				DetectedDot dot;
				dot.cx = (float)(sx / cluster.size());
				dot.cy = (float)(sy / cluster.size());
				dot.count = (int)cluster.size();
				dot.matched = false;
				red_dots.push_back(dot);
			}
		}

		Rect map_size = ini.Get_Rect("Map", "Size", Rect(0, 0, 100, 100));
		Rect local_size = ini.Get_Rect("Map", "LocalSize", map_size);
		int const limit = PreviewScale::STORED_SIDE_MAX;
		int lx = std::clamp(local_size.X, -limit, limit);
		int ly = std::clamp(local_size.Y, -limit, limit);
		int lw = (local_size.Width > 0 && local_size.Width <= limit) ? local_size.Width : 100;
		int lh = (local_size.Height > 0 && local_size.Height <= limit) ? local_size.Height : 100;
		int mw = (map_size.Width > 0 && map_size.Width <= limit) ? map_size.Width : 100;

		// Exact isometric bounds of the playable LocalRect within cell space (px - py and px + py)
		float const min_d = (float)(2 * lx - mw);
		float const max_d = (float)(2 * (lx + lw) - mw);
		float const min_sum = (float)(mw + 2 * ly);
		float const max_sum = (float)(mw + 2 * (ly + lh));
		float const span_d = (max_d > min_d) ? (max_d - min_d) : 1.0f;
		float const span_sum = (max_sum > min_sum) ? (max_sum - min_sum) : 1.0f;

		struct WpInfo {
			int cell_x;
			int cell_y;
			bool valid;
		};
		WpInfo wp_info[MAX_PREVIEW_WAYPOINTS];

		for (int i = 0; i < MAX_PREVIEW_WAYPOINTS; i++) {
			Waypoints[i].Valid = false;
			wp_info[i].valid = false;
			char key[16];
			sprintf(key, "%d", i);
			int val = ini.Get_Int("Waypoints", key, -1);
			if (val > 0) {
				wp_info[i].cell_x = val % 1000;
				wp_info[i].cell_y = val / 1000;
				wp_info[i].valid = true;
			}
		}

		int const sw = SurfacePtr->Get_Width();
		int const sh = SurfacePtr->Get_Height();
		float const fsw = (sw > 0) ? (float)sw : 1.0f;
		float const fsh = (sh > 0) ? (float)sh : 1.0f;

		float exp_nx[MAX_PREVIEW_WAYPOINTS];
		float exp_ny[MAX_PREVIEW_WAYPOINTS];
		bool wp_matched[MAX_PREVIEW_WAYPOINTS] = { false };

		for (int i = 0; i < MAX_PREVIEW_WAYPOINTS; i++) {
			if (wp_info[i].valid) {
				float const d = (float)(wp_info[i].cell_x - wp_info[i].cell_y);
				float const sum = (float)(wp_info[i].cell_x + wp_info[i].cell_y);
				exp_nx[i] = std::clamp((d - min_d) / span_d, 0.0f, 1.0f);
				exp_ny[i] = std::clamp((sum - min_sum) / span_sum, 0.0f, 1.0f);
			} else {
				exp_nx[i] = 0.5f;
				exp_ny[i] = 0.5f;
			}
		}

		// When baked red dots exist, match valid waypoints to nearby detected dots (within search radius)
		if (!red_dots.empty()) {
			while (true) {
				int best_wp = -1;
				int best_dot = -1;
				float best_dist_sq = 0.0036f; // search radius ~6% of preview dimension (~15 preview pixels)

				for (int i = 0; i < MAX_PREVIEW_WAYPOINTS; i++) {
					if (!wp_info[i].valid || wp_matched[i]) continue;

					for (size_t d = 0; d < red_dots.size(); d++) {
						if (red_dots[d].matched || red_dots[d].count < 3) continue;
						float dot_nx = (red_dots[d].cx + 0.5f) / fsw;
						float dot_ny = (red_dots[d].cy + 0.5f) / fsh;
						float dx = dot_nx - exp_nx[i];
						float dy = dot_ny - exp_ny[i];
						float dist_sq = dx * dx + dy * dy;
						if (dist_sq < best_dist_sq) {
							best_dist_sq = dist_sq;
							best_wp = i;
							best_dot = (int)d;
						}
					}
				}

				if (best_wp < 0 || best_dot < 0) {
					break;
				}

				red_dots[best_dot].matched = true;
				wp_matched[best_wp] = true;
				Waypoints[best_wp].NormX = (red_dots[best_dot].cx + 0.5f) / fsw;
				Waypoints[best_wp].NormY = (red_dots[best_dot].cy + 0.5f) / fsh;
				Waypoints[best_wp].Valid = true;
			}
		}

		// If a waypoint had no matching baked red dot, use its exact projected position
		for (int i = 0; i < MAX_PREVIEW_WAYPOINTS; i++) {
			if (!wp_info[i].valid || wp_matched[i]) continue;

			Waypoints[i].NormX = std::clamp(exp_nx[i], 0.05f, 0.95f);
			Waypoints[i].NormY = std::clamp(exp_ny[i], 0.05f, 0.95f);
			Waypoints[i].Valid = true;
		}
	}

	return(true);
}


/// <summary>
/// Loads the preview image from a picture file.
/// This routine is used for scenarios that ship a hand drawn preview picture instead
/// of one rendered from the map itself.
/// </summary>
/// <param name="filename">The name of the PCX file to load.</param>
/// <returns>bool; Was the preview picture loaded?</returns>
bool MapPreviewClass::Read_PCX_Preview(char const * filename)
{
	/*
	**	A full-color copy with the start markers sits beside the picture file when the map generator
	**	made it. It is only trusted if it is not older than the picture file it belongs to.
	*/
	char sidecar[MAX_PATH];
	_snprintf(sidecar, sizeof(sidecar), "%s.pv4", filename);
	sidecar[sizeof(sidecar) - 1] = '\0';
	WIN32_FILE_ATTRIBUTE_DATA sideinfo;
	WIN32_FILE_ATTRIBUTE_DATA pcxinfo;
	if (GetFileAttributesExA(sidecar, GetFileExInfoStandard, &sideinfo)) {
		bool fresh = true;
		if (GetFileAttributesExA(filename, GetFileExInfoStandard, &pcxinfo)) {
			ULARGE_INTEGER side;
			ULARGE_INTEGER pcx;
			side.LowPart = sideinfo.ftLastWriteTime.dwLowDateTime;
			side.HighPart = sideinfo.ftLastWriteTime.dwHighDateTime;
			pcx.LowPart = pcxinfo.ftLastWriteTime.dwLowDateTime;
			pcx.HighPart = pcxinfo.ftLastWriteTime.dwHighDateTime;
			// File times count 100 nanosecond steps; allow the picture file to be up to 10 seconds newer.
			fresh = side.QuadPart + 100000000ULL >= pcx.QuadPart;
		}
		if (fresh && Read_Raw(sidecar)) {
			return(true);
		}
	}

	auto load_png = [](std::string_view png_name) -> Surface * {
		std::string const path(png_name);
		CCFileClass png_file(path.c_str());
		return(Read_PNG_Surface(png_file));
	};
	auto load_pcx = [](std::string_view pcx_name) -> Surface * {
		std::string const path(pcx_name);
		CCFileClass pcx_file(path.c_str());
		if (!pcx_file.Is_Available()) {
			return(NULL);
		}
		return(Read_PCX_File(pcx_file));
	};
	Surface * surf = (filename != NULL)
		? ImageFallback::Resolve_Image(ImageFallback::CallerKind::MapPreview, filename, load_png, load_pcx)
		: NULL;

	if (surf != NULL && surf->Get_Width() && surf->Get_Height()) {
		if (SurfacePtr != NULL) {
			delete SurfacePtr;
			SurfacePtr = NULL;
		}
		SurfacePtr = new DSurface(surf->Get_Width(), surf->Get_Height());
		SurfacePtr->Fill(TBLACK);
		SurfacePtr->Blit_From(*surf);
		delete surf;
		return(true);
	}
	if (surf != NULL) {
		delete surf;
	}

	return(false);
}


/// <summary>
/// Reads the preview image out of a scenario file.
/// This routine is used to peek at a scenario without loading it. Only as much of the
/// file as is needed to reach the map section is parsed, so that browsing a directory
/// full of scenarios stays cheap.
/// </summary>
/// <param name="filename">The name of the scenario file to peek into.</param>
/// <returns>bool; Was a preview image recovered from the file?</returns>
bool MapPreviewClass::Read_INI_Preview(char const * filename)
{
	if (Read_Cache(filename)) {
		return(true);
	}

	CCFileClass file(filename);
	CCINIClass ini;
	if (Load_Map_INI_Header(file, ini, true)) {
		return(Read_INI(ini));
	}
	return(false);
}


// Bump this whenever the preview renderer changes so that old cached pictures are rebuilt.
static int const PREVIEW_CACHE_VERSION = 7;

void ModeMaps::Prune_Previews(void)
{
	WIN32_FIND_DATAW found;
	HANDLE search = FindFirstFileW(L"Cache\\Previews\\*_v*.pvw", &found);
	if (search != INVALID_HANDLE_VALUE) {
		do {
			if (Stop_Requested()) break;
			if (found.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) continue;
			std::wstring const name = found.cFileName;
			size_t const v = name.rfind(L"_v");
			if (v == std::wstring::npos || v == 0 || v + 6 >= name.size() || !name.ends_with(L".pvw")) continue;
			size_t const sep = name.rfind(L'_', v - 1);
			if (sep == std::wstring::npos || sep == 0 || sep + 1 == v) continue;
			if (name.find_first_not_of(L"0123456789", sep + 1) != v
				|| name.find_first_not_of(L"0123456789", v + 2) != name.size() - 4) continue;
			unsigned long const version = std::wcstoul(name.c_str() + v + 2, nullptr, 10);
			if (version < PREVIEW_CACHE_VERSION) DeleteFileW((L"Cache\\Previews\\" + name).c_str());
		} while (FindNextFileW(search, &found));
		FindClose(search);
	}

	if (Stop_Requested()) return;
	search = FindFirstFileW(L"Cache\\Previews\\Worker-*", &found);
	if (search != INVALID_HANDLE_VALUE) {
		DWORD const self_pid = GetCurrentProcessId();
		do {
			if (Stop_Requested()) break;
			if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0
				|| (found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) continue;
			std::wstring const name = found.cFileName;
			if (name.size() <= 7 || name.find_first_not_of(L"0123456789", 7) != std::wstring::npos) continue;
			DWORD const pid = std::wcstoul(name.c_str() + 7, nullptr, 10);
			if (pid == self_pid) continue;
			HANDLE proc = OpenProcess(SYNCHRONIZE, FALSE, pid);
			if (proc != nullptr) {
				bool const alive = WaitForSingleObject(proc, 0) == WAIT_TIMEOUT;
				CloseHandle(proc);
				if (alive) continue;
			} else if (GetLastError() == ERROR_ACCESS_DENIED) {
				continue;
			}
			std::wstring const dir = L"Cache\\Previews\\" + name;
			DeleteFileW((dir + L"\\SPAWN.INI").c_str());
			RemoveDirectoryW(dir.c_str());
		} while (FindNextFileW(search, &found));
		FindClose(search);
	}
}


int MapPreviewClass::Cache_Version(void)
{
	return(PREVIEW_CACHE_VERSION);
}

/// <summary>
/// Works out where the cached preview of a scenario file lives.
/// The name is keyed by the scenario file name and its size, so an edited map gets a fresh picture.
/// </summary>
static bool Preview_Cache_Path(char const * filename, char * path, int size)
{
	if (filename == NULL || filename[0] == '\0') {
		return(false);
	}

	long length = 0;
	CCFileClass file(filename);
	if (!file.Is_Available() || !file.Open(FileClass::READ)) {
		return(false);
	}
	length = (long)file.Size();
	file.Close();

	char const * base = filename;
	for (char const * scan = filename; *scan != '\0'; scan++) {
		if (*scan == '\\' || *scan == '/') {
			base = scan + 1;
		}
	}

	char name[96];
	strncpy(name, base, sizeof(name) - 1);
	name[sizeof(name) - 1] = '\0';
	strupr(name);
	for (char * scan = name; *scan != '\0'; scan++) {
		if (!isalnum((unsigned char)*scan) && *scan != '.' && *scan != '_' && *scan != '-') {
			*scan = '_';
		}
	}

	_snprintf(path, size, "Cache\\Previews\\%s_%ld_v%d.pvw", name, length, PREVIEW_CACHE_VERSION);
	path[size - 1] = '\0';
	return(true);
}


/// <summary>
/// Loads the cached full-fidelity preview of a scenario file, if one was filed away earlier.
/// </summary>
/// <param name="filename">The scenario file the preview belongs to.</param>
/// <returns>bool; Was a cached picture found and loaded?</returns>
bool MapPreviewClass::Read_Cache(char const * filename)
{
	char path[MAX_PATH];
	if (!Preview_Cache_Path(filename, path, sizeof(path))) {
		return(false);
	}
	return(Read_Raw(path));
}


bool MapPreviewClass::Set_Still(std::span<uint32_t const> pixels, int width, int height)
{
	if (!PreviewScale::Is_Stored_Size(width, height) || pixels.size() != (size_t)width * height) return(false);

	auto image = std::make_unique<DSurface>(width, height);
	if (image->Bytes_Per_Pixel() != 2) return(false);
	auto * base = static_cast<uint8_t *>(image->Lock());
	if (base == nullptr) return(false);
	for (int y = 0; y < height; ++y) {
		auto * row = reinterpret_cast<uint16_t *>(base + (size_t)y * image->Stride());
		for (int x = 0; x < width; ++x) {
			uint32_t const p = pixels[(size_t)y * width + x];
			row[x] = (uint16_t)DSurface::Build_Hicolor_Pixel((p >> 16) & 255, (p >> 8) & 255, p & 255);
		}
	}
	image->Unlock();
	delete SurfacePtr;
	SurfacePtr = image.release();
	Scale = PREVIEW_SCALE;
	for (auto & point : Waypoints) point = {};
	return(true);
}


/// <summary>
/// Loads a full-color preview file written by Write_Raw, with its start position markers.
/// </summary>
/// <param name="path">The preview file to load.</param>
/// <returns>bool; Was the picture loaded?</returns>
bool MapPreviewClass::Read_Raw(char const * path)
{
	FILE * fp = fopen(path, "rb");
	if (fp == NULL) {
		return(false);
	}

	char magic[4];
	int width = 0;
	int height = 0;
	WaypointMarker markers[MAX_PREVIEW_WAYPOINTS];
	bool ok = fread(magic, 4, 1, fp) == 1 && memcmp(magic, "OPV1", 4) == 0 &&
		fread(&width, sizeof(width), 1, fp) == 1 && fread(&height, sizeof(height), 1, fp) == 1 &&
		width > 0 && width <= 8192 && height > 0 && height <= 8192 &&
		fread(markers, sizeof(markers), 1, fp) == 1;

	std::vector<unsigned short> pixels;
	if (ok) {
		pixels.resize((size_t)width * height);
		ok = fread(pixels.data(), sizeof(unsigned short), pixels.size(), fp) == pixels.size();
	}
	fclose(fp);
	if (!ok) {
		return(false);
	}

	if (SurfacePtr != NULL) {
		delete SurfacePtr;
		SurfacePtr = NULL;
	}
	SurfacePtr = new DSurface(width, height);
	if (SurfacePtr->Bytes_Per_Pixel() != 2) {
		delete SurfacePtr;
		SurfacePtr = NULL;
		return(false);
	}

	unsigned char * base = (unsigned char *)SurfacePtr->Lock();
	if (base == NULL) {
		delete SurfacePtr;
		SurfacePtr = NULL;
		return(false);
	}
	int stride = SurfacePtr->Stride();
	for (int y = 0; y < height; y++) {
		memcpy(base + y * stride, &pixels[(size_t)y * width], width * sizeof(unsigned short));
	}
	SurfacePtr->Unlock();

	memcpy(Waypoints, markers, sizeof(Waypoints));
	Scale = PREVIEW_SCALE;
	return(true);
}


/// <summary>
/// Files this rendered preview away in the preview cache.
/// </summary>
/// <param name="filename">The scenario file the preview belongs to.</param>
/// <returns>bool; Is the picture now in the cache?</returns>
bool MapPreviewClass::Write_Cache(char const * filename) const
{
	if (SurfacePtr == NULL || SurfacePtr->Bytes_Per_Pixel() != 2) {
		return(false);
	}

	char path[MAX_PATH];
	if (!Preview_Cache_Path(filename, path, sizeof(path))) {
		return(false);
	}
	if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) {
		return(true);
	}

	CreateDirectoryA("Cache", NULL);
	CreateDirectoryA("Cache\\Previews", NULL);
	return(Write_Raw(path));
}


/// <summary>
/// Writes this preview to a file in full color, together with its start position markers.
/// Paletted picture files cannot hold either, so random maps keep a copy like this beside theirs.
/// </summary>
/// <param name="path">The file to write.</param>
/// <returns>bool; Was the file written?</returns>
bool MapPreviewClass::Write_Raw(char const * path) const
{
	if (SurfacePtr == NULL || SurfacePtr->Bytes_Per_Pixel() != 2) {
		return(false);
	}

	wchar_t target[MAX_PATH];
	if (!MultiByteToWideChar(CP_ACP, 0, path, -1, target, MAX_PATH)) return false;
	std::wstring const tmp = std::wstring(target) + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
	FILE * fp = _wfopen(tmp.c_str(), L"wb");
	if (fp == NULL) {
		return(false);
	}

	int width = SurfacePtr->Get_Width();
	int height = SurfacePtr->Get_Height();
	bool ok = fwrite("OPV1", 4, 1, fp) == 1
		&& fwrite(&width, sizeof(width), 1, fp) == 1
		&& fwrite(&height, sizeof(height), 1, fp) == 1
		&& fwrite(Waypoints, sizeof(Waypoints), 1, fp) == 1;
	unsigned char const * base = (unsigned char const *)SurfacePtr->Lock();
	if (base != NULL) {
		int stride = SurfacePtr->Stride();
		for (int y = 0; y < height; y++) {
			if (fwrite(base + y * stride, sizeof(unsigned short), width, fp) != (size_t)width) {
				ok = false;
				break;
			}
		}
		SurfacePtr->Unlock();
	} else {
		ok = false;
	}
	if (fclose(fp) != 0) ok = false;
	// A picker can still have the old thumbnail open for the duration of a read.
	for (int attempt = 0; ok && attempt < 5 && !ModeMaps::Stop_Requested(); ++attempt) {
		if (MoveFileExW(tmp.c_str(), target, MOVEFILE_REPLACE_EXISTING)) return true;
		DWORD const err = GetLastError();
		if (!ModeMaps::Is_Worker() || (err != ERROR_SHARING_VIOLATION && err != ERROR_ACCESS_DENIED)) break;
		Sleep(10);
	}
	DeleteFileW(tmp.c_str());
	return false;
}


/// <summary>
/// Caches the worker's loaded map. Match startup skips the snapshot pass.
/// </summary>
/// <param name="filename">The scenario file that was loaded.</param>
void MapPreviewClass::Cache_Loaded_Map(char const * filename)
{
	if (!ModeMaps::Is_Worker() || ModeMaps::Stop_Requested()) {
		return;
	}
	char path[MAX_PATH];
	if (!Preview_Cache_Path(filename, path, sizeof(path)) || GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) {
		return;
	}

	MapPreviewClass preview;
	preview.Create_Preview();
	preview.Write_Cache(filename);
}


static bool Preview_Fail_Path(char const * filename, char * path, int size)
{
	char cache[MAX_PATH];
	if (!Preview_Cache_Path(filename, cache, sizeof(cache))) {
		return(false);
	}
	int const wrote = _snprintf(path, size, "%s.fail", cache);
	path[size - 1] = '\0';
	return(wrote > 0 && wrote < size);
}


bool MapPreviewClass::Trial_Marker_Path(char const * filename, char * path, int size)
{
	char cache[MAX_PATH];
	if (!Preview_Cache_Path(filename, cache, sizeof(cache))) {
		return(false);
	}
	// The version in the name lets each release try again.
	int const wrote = _snprintf(path, size, "%s.%s.try", cache, Version_Name());
	path[size - 1] = '\0';
	return(wrote > 0 && wrote < size);
}


/// <summary>
/// Renders a full-fidelity preview for every multiplayer map that does not have one yet.
/// Maps that fail to load get a per-map failure marker so broken maps are not retried every
/// launch while newly added, converted, or expansion maps still get previews rendered.
/// </summary>
bool MapPreviewClass::Render_Missing_Previews(void)
{
	if (!ModeMaps::Is_Worker() || Session.Type != GAME_SKIRMISH) {
		return(true);
	}

	/*
	**	Work out which maps have neither a cached preview nor a per-map failure marker yet,
	**	so that nothing is touched if there are none.
	*/
	std::vector<int> missing;
	for (int index = 0; index < Session.Scenarios.Count(); index++) {
		if (ModeMaps::Stop_Requested()) return false;
		char const * filename = Session.Scenarios[index]->Get_Filename();
		if (filename == NULL || stricmp(filename, RANDOM_MAP_FILE_NAME) == 0 || !CCFileClass(filename).Is_Available()) {
			continue;
		}

		char path[MAX_PATH];
		char failpath[MAX_PATH];
		if (Preview_Cache_Path(filename, path, sizeof(path)) &&
			GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES &&
			(!Preview_Fail_Path(filename, failpath, sizeof(failpath)) || GetFileAttributesA(failpath) == INVALID_FILE_ATTRIBUTES)) {
			char marker[MAX_PATH] = "";
			Trial_Marker_Path(filename, marker, sizeof(marker));
			if (MapTrial::Is_Blocked(marker)) {
				DebugString("No preview for %s: preparing it did not finish before\n", filename);
			} else {
				missing.push_back(index);
			}
		}
	}
	if (missing.empty()) {
		return(true);
	}

	// Group missing maps by theater so consecutive preview renders reuse theater assets.
	std::vector<int> theaters;
	theaters.reserve(missing.size());
	for (int entry : missing) {
		if (ModeMaps::Stop_Requested()) return false;
		theaters.push_back(static_cast<int>(Map_File_Theater(Session.Scenarios[entry]->Get_Filename())));
	}
	std::vector<size_t> order(missing.size());
	for (size_t i = 0; i < order.size(); ++i) order[i] = i;
	std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
		return theaters[a] < theaters[b];
	});
	std::vector<int> sorted_missing;
	sorted_missing.reserve(missing.size());
	for (size_t idx : order) sorted_missing.push_back(missing[idx]);
	missing.swap(sorted_missing);

	CreateDirectoryA("Cache", NULL);
	CreateDirectoryA("Cache\\Previews", NULL);

	std::vector<NodeNameType *> saved_players;
	std::vector<NodeNameType *> saved_computers;
	for (int index = 0; index < Session.Players.Count(); index++) saved_players.push_back(Session.Players[index]);
	for (int index = 0; index < Session.Computers.Count(); index++) saved_computers.push_back(Session.Computers[index]);
	Session.Players.Clear();
	Session.Computers.Clear();

	NodeNameType * human = new NodeNameType;
	strcpy(human->Name, "Player");
	human->Player.House = Session.House;
	human->Player.Color = Session.ColorIdx;
	human->Player.SpawnChoice = -1;
	human->Player.ProcessTime = -1;
	human->Player.IsObserver = false;
	human->Player.AlliesMask = 0;
	Session.Players.Add(human);

	NodeNameType * bot = new NodeNameType;
	strcpy(bot->Name, "Medium Enemy 1");
	bot->Player.Handicap = DIFF_NORMAL;
	bot->Player.House = -1;
	bot->Player.Color = (Session.ColorIdx == 0) ? 1 : 0;
	bot->Player.SpawnChoice = -1;
	bot->Player.ProcessTime = -1;
	bot->Player.IsObserver = false;
	bot->Player.AlliesMask = 0;
	Session.Computers.Add(bot);

	int const old_ai_players = Session.Options.AIPlayers;
	Session.Options.AIPlayers = 1;

	int const total = (int)missing.size();
	int done = 0;
	bool canceled = false;
	for (int entry : missing) {
		if (ModeMaps::Stop_Requested()) {
			DebugString("Preview batch: stopped after %d of %d\n", done, total);
			canceled = true;
			break;
		}
		char const * filename = Session.Scenarios[entry]->Get_Filename();
		DebugString("Rendering preview for %s\n", filename);
		bool cached = false;
		char marker[MAX_PATH] = "";
		Trial_Marker_Path(filename, marker, sizeof(marker));
		MapTrial::Begin(marker);
		bool const loaded = Read_Scenario(filename);
		if (loaded) {
			Cache_Loaded_Map(filename);
			char cachepath[MAX_PATH];
			cached = Preview_Cache_Path(filename, cachepath, sizeof(cachepath)) && GetFileAttributesA(cachepath) != INVALID_FILE_ATTRIBUTES;
		}
		MapTrial::End(marker);
		if (ModeMaps::Stop_Requested()) {
			canceled = true;
			break;
		}
		if (loaded && !cached) {
			DebugString("Preview batch: could not publish %s, will retry next time\n", filename);
		} else if (!loaded) {
			char failpath[MAX_PATH];
			if (Preview_Fail_Path(filename, failpath, sizeof(failpath))) {
				FILE * fail = fopen(failpath, "wb");
				if (fail != NULL) {
					fclose(fail);
				}
			}
		}
		done++;
	}
	Session.Options.AIPlayers = old_ai_players;
	Clear_Vector(&Session.Players);
	Clear_Vector(&Session.Computers);
	for (NodeNameType * node : saved_players) Session.Players.Add(node);
	for (NodeNameType * node : saved_computers) Session.Computers.Add(node);
	PlayerPtr = NULL;

	if (Keyboard != nullptr) Keyboard->Clear();
	return(!canceled);
}


/// <summary>
/// Creates a compact paletted copy of the preview image.
/// The picture is scaled down and its colors are matched against a palette built from
/// the shades that appear most often in it. Use this routine when the preview must be
/// handed on in as few bytes as possible.
/// </summary>
/// <param name="colorcount">The number of palette entries to allow.</param>
/// <param name="size">Filled in with the number of bytes in the block returned.</param>
/// <returns>Returns with a pointer to the newly allocated paletted block, which the caller
/// takes ownership of. If there is no preview to convert, then NULL is returned.</returns>
unsigned * MapPreviewClass::Create_Paletted_Preview(int colorcount, int & size)
{
	int i;
	int k;
	int x;
	int y;

	if (SurfacePtr == NULL) {
		return(NULL);
	}

	DSurface surf(SurfacePtr->Get_Width() / (2 * Scale), SurfacePtr->Get_Height() / (2 * Scale));
	surf.Blit_From(surf.Get_Rect(), *SurfacePtr, SurfacePtr->Get_Rect(), false, false);

	int *counts = new int[4096];
	memset(counts, 0, 4096 * sizeof(int));
	int colorsused = 0;

	surf.Lock();
	for (y = 0; y < surf.Get_Height(); y++) {
		for (x = 0; x < surf.Get_Width(); x++) {
			int pixel = surf.Get_Pixel(Point2D(x,y));
			RGBClass color = DSurface::Deconstruct_Hicolor_Pixel(pixel);
			int red = color.Get_Red() & 0xF0;
			int green = color.Get_Green() & 0xF0;
			int blue = color.Get_Blue() & 0xF0;
			surf.Put_Pixel(Point2D(x,y), DSurface::Build_Hicolor_Pixel(red, green, blue));
			int colorindex = (red << 4) | green | (blue >> 4);
			int count = counts[colorindex];
			if (count == 0) {
				colorsused++;
			}
			counts[colorindex] = count + 1;
		}
	}
	surf.Unlock();

	unsigned short *palette = new unsigned short[colorcount]();	// Entries past the image's last colour stay zero.
	for (i = 0; i < colorcount; i++) {
		int bestcolor = -1;
		int bestcount = 0;
		for (k = 0; k < 4096; k++) {
			if (counts[k] > bestcount) {
				bestcount = counts[k];
				bestcolor = k;
			}
		}
		if (bestcolor == -1) {
			break;
		}
		counts[bestcolor] = 0;
		palette[i] = bestcolor;
	}

	unsigned char *indexbuf = new unsigned char[surf.Get_Width() * surf.Get_Height()];
	unsigned char *indexptr = indexbuf;

	surf.Lock();
	for (y = 0; y < surf.Get_Height(); y++) {
		for (x = 0; x < surf.Get_Width(); x++) {
			int pixel = surf.Get_Pixel(Point2D(x,y));
			RGBClass color = DSurface::Deconstruct_Hicolor_Pixel(pixel);

			int bestindex = -1;
			int bestdist = 0xFFFF;
			for (k = 0; k < colorcount; k++) {
				unsigned short entry = palette[k];
				int dist = abs(((entry >> 4) & 0xF0) - color.Get_Red()) + abs((16 * (entry & 0x000F)) - color.Get_Blue()) + abs((entry & 0x00F0) - color.Get_Green());
				if (dist == 0) {
					bestindex = k;
					break;
				}
				if (dist < bestdist) {
					bestdist = dist;
					bestindex = k;
				}
			}
			*indexptr++ = (unsigned char)bestindex;
		}
	}
	surf.Unlock();

	int offset = (colorcount * sizeof(unsigned short)) + sizeof(Header) + sizeof(int);
	int bytes = offset + surf.Get_Width() * surf.Get_Height();
	Header *block = (Header *)new unsigned char[bytes];
	block->Width = surf.Get_Width();
	block->Height = surf.Get_Height();
	*(int *)(block + 1) = colorcount;
	memcpy((unsigned char *)block + sizeof(Header) + sizeof(int), palette, colorcount << 1);
	memcpy(((unsigned char *)block) + offset, indexbuf, (size_t)surf.Get_Width() * (size_t)surf.Get_Height());
	delete [] palette;
	delete [] indexbuf;
	delete [] counts;
	size = bytes;
	DebugString("Created paletted preview of size %d bytes\n", bytes);

	return((unsigned *)block);
}


/// <summary>
/// Creates the preview surface from a paletted preview block.
/// This routine is the counterpart of Create_Paletted_Preview. Use it when the preview
/// arrives already packed, rather than being rendered from the map that is loaded.
/// </summary>
/// <param name="buffer">Pointer to the paletted preview block to expand.</param>
/// <param name="length">Number of bytes the block occupies.</param>
/// <returns>bool; Was a preview surface created? A block whose geometry does not fit in the
/// length given is refused and the current preview is left alone.</returns>
bool MapPreviewClass::Create_Preview_Surface(char * buffer, int length)
{
	if (buffer == NULL || length < (int)(sizeof(Header) + sizeof(int))) {
		return(false);
	}

	int * header = (int *)buffer;

	int width = *header++;
	int height = *header++;
	int colorcount = *header;
	unsigned short *palette = (unsigned short *)header;

	if (width <= 0 || height <= 0) {
		return(false);
	}
	if (colorcount <= 0 || colorcount > MAX_COLOR_COUNT) {
		return(false);
	}

	int offset = (colorcount * sizeof(unsigned short)) + sizeof(Header) + sizeof(int);

	// Widened because the dimensions come off the wire and their product overflows an int.
	long long const needed = (long long)offset + (long long)width * (long long)height;
	if (needed > (long long)length) {
		return(false);
	}

	if (SurfacePtr != NULL) {
		delete SurfacePtr;
	}
	SurfacePtr = new DSurface(width, height);
	SurfacePtr->Fill(TBLACK);

	unsigned char * indexptr = (unsigned char *)buffer + offset;
	for (int y = 0; y < height; ++y) {
		for (int x = 0; x < width; ++x) {
			// The palette starts two shorts past the count that precedes it.
			int index = *indexptr++;
			unsigned short entry = (index < colorcount) ? palette[index + 2] : 0;
			int color = DSurface::Build_Hicolor_Pixel((entry >> 4) & 0x00F0, entry & 0x00F0, 16 * (entry & 0x000F));

			SurfacePtr->Put_Pixel_Clip(Point2D(x, y), color, SurfacePtr->Get_Rect());
		}
	}

	return(true);
}
