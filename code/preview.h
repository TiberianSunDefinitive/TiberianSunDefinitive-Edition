/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "point.h"

#include <cstdint>
#include <span>
#include <windows.h>

class Surface;
class XSurface;
class CCINIClass;
class Cell;

class MapPreviewClass
{
public:
	MapPreviewClass(void);
	~MapPreviewClass(void);

	bool Write_INI(CCINIClass & ini);
	bool Read_INI(CCINIClass const & ini);

	bool Read_PCX_Preview(char const * filename);
	bool Read_INI_Preview(char const * filename);

	/*
	 * Rendered previews of scenario files are kept in Cache\Previews so that the map pickers can
	 * show the full-fidelity picture instead of the low quality one stored inside the map file.
	 * Cache_Loaded_Map renders the map that is currently loaded and files the picture away.
	 */
	bool Read_Cache(char const * filename);
	bool Write_Cache(char const * filename) const;
	bool Read_Raw(char const * path);
	bool Write_Raw(char const * path) const;
	bool Set_Still(std::span<uint32_t const> pixels, int width, int height);
	static void Cache_Loaded_Map(char const * filename);
	static bool Render_Missing_Previews(void);
	static int Cache_Version(void);		// Changes whenever the preview renderer does.
	// The marker the preparing batches share for a map; see maptrial.h.
	static bool Trial_Marker_Path(char const * filename, char * path, int size);

	/*
	 * Rendered previews are PREVIEW_SCALE times larger than the original two-by-one pixels per
	 * cell. The copies stored in map files and sent over the network stay at the original size.
	 */
	static int const PREVIEW_SCALE = 4;
	// A rendered preview is the map drawn as the classic view shows it (terrain, overlays, terrain objects and
	// structures; no shroud) and averaged down in linear light. The quick form paints radar colours and is used
	// where the picture is made often or mid-game.
	void Create_Preview(int scale = PREVIEW_SCALE, bool rendered = true);
	void Blit_Preview(HWND window);

	unsigned * Create_Paletted_Preview(int, int & size);
	bool Create_Preview_Surface(char * buffer, int length);
	XSurface * Get_Preview_Surface(void) { return(SurfacePtr); }

	static int const MAX_PREVIEW_WAYPOINTS = 8;
	struct WaypointMarker {
		bool Valid;
		float NormX;
		float NormY;
	};
	WaypointMarker Waypoints[MAX_PREVIEW_WAYPOINTS];

private:
	Point2D Cell_To_Preview_Pixel(Cell cell) const;
	bool Create_Rendered_Preview(int scale);

public:
	static int const MAX_BLOCK_SIZE = 8 * 1024 * 1024;
	static int const MAX_COLOR_COUNT = 4096;

	struct Header {
		/*
		 * These are the pixel dimensions of the paletted preview image that follows this
		 * header, which is packed as the header, the color count, the palette, and then one
		 * byte of palette index per pixel.
		 */
		int Width;
		int Height;
	};


private:
	/*
	 * This is the surface the map preview image lives on, created when a preview is rendered
	 * from the loaded map or expanded from a packed preview block, and destroyed along with
	 * this object. If NULL, then there is no preview available to display.
	 */
	XSurface * SurfacePtr;

	/*
	 * How many times larger than the original size the picture on the surface is.
	 */
	int Scale;
};
