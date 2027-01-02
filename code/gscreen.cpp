/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

/* $Header: /CounterStrike/GSCREEN.CPP 1     3/03/97 10:24a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : GSCREEN.CPP                                                  *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : 12/15/94                                                     *
 *                                                                                             *
 *                  Last Update : January 19, 1995 [JLB]                                       *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   GScreenClass::Add_A_Button -- Add a gadget to the game input system.                      *
 *   GScreenClass::Blit_Display -- Redraw the display from the hidpage to the seenpage.        *
 *   GScreenClass::Flag_To_Redraw -- Flags the display to be redrawn.                          *
 *   GScreenClass::GScreenClass -- Default constructor for GScreenClass.                       *
 *   GScreenClass::Init -- Init's the entire display hierarchy by calling all Init routines.   *
 *   GScreenClass::Init_Clear -- Sets the map to a known state.                                *
 *   GScreenClass::Init_IO -- Initializes the Button list ('Buttons').                         *
 *   GScreenClass::Init_Theater -- Performs theater-specific initializations.                  *
 *   GScreenClass::Input -- Fetches input and processes gadgets.                               *
 *   GScreenClass::One_Time -- Handles one time class setups.                                  *
 *   GScreenClass::Remove_A_Button -- Removes a gadget from the game input system.             *
 *   GScreenClass::Render -- General drawing dispatcher an display update function.            *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "always.h"

#include "gscreen.h"
#include "templatedtext.h"
#include "aimemory.h"
#include "frameprof.h"

#include "accessoptions.h"
#include "_bench.h"
#include "battleoverlay.h"
#include "_keyboar.h"
#include "_map.h"
#include "cell.h"
#include "_rect.h"
#include "_surface.h"
#include "_tactica.h"
#include "_tooltip.h"
#include "compositedirty.h"
#include "_xmouse.h"
#include "bench.h"
#include "captions.h"
#include "cctooltip.h"
#include "combatfx.h"
#include "conquer.h"
#include "gadget.h"
#include "globals.h"
#include "liveplay.h"
#include "goptions.h"
#include "bgfxbackend.h"
#include "building.h"
#include "dropship.h"
#include "factory.h"
#include "gpumesh.h"
#include "ion.h"
#include "memstats.h"
#include "revent.h"
#include "streamsched.h"
#include "super.h"
#include "suprtype.h"
#include "techno.h"
#include "techtype.h"
#include "gpupost.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "house.h"
#include "keyboard.h"
#include "misc.h"
#include "savestream.h"
#include "session.h"
#include "surface.h"
#include "tactical.h"
#include "video.h"
#include "building3d.h"
#include "vehicle3d.h"
#include "dbgprint.h"
#include "ftimer.h"
#include "win.h"

#include "bench.hh"

#include "_logic.h"
#include "logic.h"
#include "object.h"
#include "previewfilm.h"
#include "queue.h"
#include "renderinterp.h"
#include "random.h"
#include "scenario.h"
#include "spawner.h"
#include "observerzoom.h"
#include "fpscamera.h"
#include "_voxel.h"
#include "voxdrsys.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include "cliffcollapse.h"
#include "collapsefx.h"
#include "icefx.h"

#include <cstdlib>
#include <cstring>
#include <vector>


/*
 * Frame time split (logging only, gpu_frametime_investigation.md question 1). Milliseconds summed
 * over the BENCH window, printed with it as one "BENCH frame_split" line: the tactical passes per
 * frame (all three calls), the gscreen work before them, Draw_It, the interface draw and close,
 * and the present's set-up in Blit_Display. No behaviour depends on any of it.
 */
namespace {
struct FrameSplit {
	double Tactical = 0.0;
	double Pre = 0.0;
	double DrawIt = 0.0;
	double UiDraw = 0.0;
	double UiClose = 0.0;
	double BlitPre = 0.0;
	unsigned int Frames = 0;
};
FrameSplit _Split;
using SplitClock = std::chrono::steady_clock;
inline double Split_Ms(SplitClock::time_point const & since)
{
	return std::chrono::duration<double, std::milli>(SplitClock::now() - since).count();
}
}

/*
 * Bench-only hash diagnostics (environment variable HASHDIAG, and only in frame-checksum mode;
 * normal play never reaches this). Per frame it logs one "BENCH band" line: the row-band hashes of
 * the tactical rectangle after the final draw, the hashes after each draw layer, and the number of
 * render passes since the last logged frame. HASHDIAG_DUMP=a-b writes the hashed rectangle of those
 * frames to HashDump_<frame>.bin (raw rows, 16 byte header: w, h, bytes per pixel, stride).
 * HASHDIAG_LAYERS adds the per-layer hashes. With HASHDIAG_STRIP also set, the first frames where the
 * button layer changed the picture are written as HashStrip_<frame>_fg.bin (before) and _btn.bin (after).
 */
namespace {
bool Diag_On(void)
{
	static int state = -1;
	if (state < 0) {
		state = (getenv("HASHDIAG") != NULL) ? 1 : 0;
	}
	return(state == 1 && Spawner_Frame_Checksum());
}

unsigned Diag_Rows_Hash(Surface & surface, int y_from, int y_to)
{
	int x0 = std::max(TacticalRect.X, 0);
	int y0 = std::max(TacticalRect.Y, 0);
	int x1 = std::min(TacticalRect.X + TacticalRect.Width, surface.Get_Width());
	int y1 = std::min(TacticalRect.Y + TacticalRect.Height, surface.Get_Height());
	y_from = std::max(y_from, y0);
	y_to = std::min(y_to, y1);
	if (x1 <= x0 || y_to <= y_from) {
		return(0);
	}
	unsigned char const * base = NULL;
	{
		CompositeDirtyKnownLockScope known_lock;
		base = static_cast<unsigned char const *>(surface.Lock(Point2D(x0, y0)));
	}
	if (base == NULL) {
		return(0);
	}
	int stride = surface.Stride();
	size_t rowbytes = static_cast<size_t>(x1 - x0) * surface.Bytes_Per_Pixel();
	std::uint64_t hash = 14695981039346656037ULL;
	for (int y = y_from; y < y_to; y++) {
		unsigned char const * row = base + static_cast<std::ptrdiff_t>(y - y0) * stride;
		size_t index = 0;
		for (; index + 8 <= rowbytes; index += 8) {
			std::uint64_t word;
			std::memcpy(&word, row + index, sizeof(word));
			hash = (hash ^ word) * 1099511628211ULL;
		}
		for (; index < rowbytes; index++) {
			hash = (hash ^ row[index]) * 1099511628211ULL;
		}
	}
	surface.Unlock();
	return(static_cast<unsigned>(hash ^ (hash >> 32)));
}

enum { DIAG_LAYERS = 8 };
char const * DiagTag[DIAG_LAYERS];
unsigned DiagVal[DIAG_LAYERS];
int DiagCount = 0;
unsigned DiagPasses = 0;

std::vector<unsigned char> DiagStripFg;
std::vector<unsigned char> DiagStripBtn;
int DiagStripHdr[4];
int DiagStripsWritten = 0;

void Diag_Strip_Copy(Surface & surface, std::vector<unsigned char> & into)
{
	int x0 = std::max(TacticalRect.X, 0);
	int y0 = std::max(TacticalRect.Y, 0);
	int x1 = std::min(TacticalRect.X + TacticalRect.Width, surface.Get_Width());
	int y1 = std::min(TacticalRect.Y + TacticalRect.Height, surface.Get_Height());
	unsigned char const * base = NULL;
	{
		CompositeDirtyKnownLockScope known_lock;
		base = static_cast<unsigned char const *>(surface.Lock(Point2D(x0, y0)));
	}
	if (base == NULL) {
		return;
	}
	size_t rowbytes = static_cast<size_t>(x1 - x0) * surface.Bytes_Per_Pixel();
	into.resize(rowbytes * static_cast<size_t>(y1 - y0));
	for (int y = y0; y < y1; y++) {
		std::memcpy(&into[static_cast<size_t>(y - y0) * rowbytes], base + static_cast<std::ptrdiff_t>(y - y0) * surface.Stride(), rowbytes);
	}
	DiagStripHdr[0] = x1 - x0;
	DiagStripHdr[1] = y1 - y0;
	DiagStripHdr[2] = surface.Bytes_Per_Pixel();
	DiagStripHdr[3] = static_cast<int>(rowbytes);
	surface.Unlock();
}

void Diag_Layer(Surface & surface, char const * tag)
{
	if (!Diag_On() || DiagCount >= DIAG_LAYERS || getenv("HASHDIAG_LAYERS") == NULL) {
		return;
	}
	if (getenv("HASHDIAG_STRIP") != NULL) {
		if (std::strcmp(tag, "fg") == 0) {
			Diag_Strip_Copy(surface, DiagStripFg);
		} else if (std::strcmp(tag, "buttons") == 0) {
			Diag_Strip_Copy(surface, DiagStripBtn);
		}
	}
	DiagTag[DiagCount] = tag;
	DiagVal[DiagCount] = Diag_Rows_Hash(surface, TacticalRect.Y, TacticalRect.Y + TacticalRect.Height);
	DiagCount++;
}

void Diag_Log(Surface & surface)
{
	static int _last = -1;
	if (!Diag_On()) {
		return;
	}
	char line[2048];
	int n = std::snprintf(line, sizeof(line), "BENCH band frame=%u passes=%u layers", static_cast<unsigned>(Frame), DiagPasses);
	for (int i = 0; i < DiagCount; i++) {
		n += std::snprintf(line + n, sizeof(line) - n, " %s=%08x", DiagTag[i], DiagVal[i]);
	}
	if (TacticalMap != NULL) {
		n += std::snprintf(line + n, sizeof(line) - n, " view=%d,%d", static_cast<int>(TacticalMap->TacPixelX), static_cast<int>(TacticalMap->TacPixelY));
	}
	n += std::snprintf(line + n, sizeof(line) - n, " rows");
	int y0 = std::max(TacticalRect.Y, 0);
	int y1 = std::min(TacticalRect.Y + TacticalRect.Height, surface.Get_Height());
	int const band = 32;
	for (int y = y0; y < y1 && n < 1900; y += band) {
		n += std::snprintf(line + n, sizeof(line) - n, " %04x", Diag_Rows_Hash(surface, y, y + band) & 0xffff);
	}
	DebugString("%s\n", line);
	DiagPasses = 0;
	if (getenv("HASHDIAG_STRIP") != NULL && DiagCount >= 4 && DiagVal[3] != DiagVal[2] && DiagStripsWritten < 6 && !DiagStripFg.empty() && DiagStripFg.size() == DiagStripBtn.size()) {
		DiagStripsWritten++;
		for (int which = 0; which < 2; which++) {
			char name[64];
			std::snprintf(name, sizeof(name), "HashStrip_%d_%s.bin", static_cast<int>(Frame), which == 0 ? "fg" : "btn");
			FILE * f = std::fopen(name, "wb");
			if (f != NULL) {
				std::fwrite(DiagStripHdr, sizeof(DiagStripHdr), 1, f);
				std::vector<unsigned char> const & src = (which == 0) ? DiagStripFg : DiagStripBtn;
				std::fwrite(src.data(), 1, src.size(), f);
				std::fclose(f);
			}
		}
	}

	char const * dump = getenv("HASHDIAG_DUMP");
	int a = 0, b = -1;
	if (dump != NULL && std::sscanf(dump, "%d-%d", &a, &b) == 2 && Frame >= a && Frame <= b && _last != Frame) {
		int x0 = std::max(TacticalRect.X, 0);
		int x1 = std::min(TacticalRect.X + TacticalRect.Width, surface.Get_Width());
		unsigned char const * base = NULL;
		{
			CompositeDirtyKnownLockScope known_lock;
			base = static_cast<unsigned char const *>(surface.Lock(Point2D(x0, y0)));
		}
		if (base != NULL) {
			char name[64];
			std::snprintf(name, sizeof(name), "HashDump_%d.bin", static_cast<int>(Frame));
			FILE * f = std::fopen(name, "wb");
			if (f != NULL) {
				int hdr[4] = { x1 - x0, y1 - y0, surface.Bytes_Per_Pixel(), surface.Stride() };
				std::fwrite(hdr, sizeof(hdr), 1, f);
				for (int y = y0; y < y1; y++) {
					std::fwrite(base + static_cast<std::ptrdiff_t>(y - y0) * surface.Stride(), 1, static_cast<size_t>(x1 - x0) * surface.Bytes_Per_Pixel(), f);
				}
				std::fclose(f);
			}
			surface.Unlock();
		}
	}
	_last = Frame;
}
}

GadgetClass * GScreenClass::Buttons = NULL;


/// <summary>
/// Logs a checksum of the tactical part of the composite for the benchmark harness, once per
/// simulated frame. The GPU world view draws the world, so this covers only the composited interface
/// layer; GPU frame images (viewdiag.h) cover the world. It only reads the surface, so the game cannot tell it ran.
/// </summary>
static void Log_Frame_Checksum(Surface & surface)
{
	static int _last_frame = -1;
	if (Frame == _last_frame) {
		return;
	}
	_last_frame = Frame;

	int x0 = std::max(TacticalRect.X, 0);
	int y0 = std::max(TacticalRect.Y, 0);
	int x1 = std::min(TacticalRect.X + TacticalRect.Width, surface.Get_Width());
	int y1 = std::min(TacticalRect.Y + TacticalRect.Height, surface.Get_Height());
	if (x1 <= x0 || y1 <= y0) {
		return;
	}

	unsigned char const * base = NULL;
	{
		CompositeDirtyKnownLockScope known_lock;
		base = static_cast<unsigned char const *>(surface.Lock(Point2D(x0, y0)));
	}
	if (base == NULL) {
		return;
	}

	int stride = surface.Stride();
	size_t rowbytes = static_cast<size_t>(x1 - x0) * surface.Bytes_Per_Pixel();

	/*
	 * FNV-1a over 64 bit words, with the row tail folded in a byte at a time. Fast enough to
	 * run every frame at 4K, and any one changed pixel changes the result.
	 */
	std::uint64_t hash = 14695981039346656037ULL;
	std::uint64_t const prime = 1099511628211ULL;
	for (int y = y0; y < y1; y++) {
		unsigned char const * row = base + static_cast<std::ptrdiff_t>(y - y0) * stride;
		size_t index = 0;
		for (; index + 8 <= rowbytes; index += 8) {
			std::uint64_t word;
			std::memcpy(&word, row + index, sizeof(word));
			hash = (hash ^ word) * prime;
		}
		for (; index < rowbytes; index++) {
			hash = (hash ^ row[index]) * prime;
		}
	}

	surface.Unlock();

	/*
	 * A sim fingerprint beside the image one, so a differing image can be told apart from a
	 * diverged game: the logic objects' places and kinds, and the next draw of a copy of the
	 * scenario's generator (the copy is drawn from, never the game's own).
	 */
	unsigned sim = 0;
	for (int index = 0; index < Logic.Count(); index++) {
		ObjectClass const * object = Logic[index];
		sim = sim * 31u + static_cast<unsigned>(object->PositionCoord.As_Int()) + static_cast<unsigned>(object->RTTI);
	}
	Random2Class generator = Scen->RandomNumber;
	sim = sim * 31u + static_cast<unsigned>(generator());

	// The parts of the game value are for telling where two copies' render-time values differ; they are not compared.
	char parts[256];
	Queue_Game_CRC_Parts(parts, sizeof(parts));
	unsigned const game = Queue_Game_CRC_Snapshot();
	// ai= is the computer houses' memory digest, which game= includes (aimemory.h).
	DebugString("FCRC frame=%u crc=%08x sim=%08x objs=%d game=%08x %s ai=%08x\n", static_cast<unsigned>(Frame),
		static_cast<unsigned>(hash ^ (hash >> 32)), sim, Logic.Count(), game, parts, AIMemory::Last_Digest());

	// Once a run: the tile, height and land type of every cell, so two builds or data sets can be shown to give each cell the same tile.
	if (Frame == 50) {
		unsigned tiles = 2166136261u;
		int cells = 0;
		for (int y = 0; y < Map.Cell_Extent(); y++) {
			for (int x = 0; x < Map.Cell_Extent(); x++) {
				Cell const cell(x, y);
				if (!Map.Is_Valid(cell)) {
					continue;
				}
				CellClass const & c = Map[cell];
				unsigned const values[4] = { static_cast<unsigned>(c.ITType), static_cast<unsigned>(c.SubTile), static_cast<unsigned>(c.Height), static_cast<unsigned>(c.Land_Type()) };
				for (unsigned v : values) {
					tiles = (tiles ^ v) * 16777619u;
				}
				cells++;
			}
		}
		DebugString("TILECRC frame=%u tiles=%08x cells=%d\n", static_cast<unsigned>(Frame), tiles, cells);
	}
}


// The jolt as drawn. With Screen shake off it reads as zero, and the saved offset is left alone.
static int Drawn_Shake_X(void)
{
	int cliff_x = 0;
	int cliff_y = 0;
	CliffFX::Shake(cliff_x, cliff_y);
	int coll_x = 0;
	int coll_y = 0;
	CollapseFX::Shake(coll_x, coll_y);
	int ice_x = 0;
	int ice_y = 0;
	IceFX::Shake(ice_x, ice_y);
	int destr_x = 0;
	int destr_y = 0;
	Destruction_Shake_Offset(destr_x, destr_y);
	return(AccessOptions.ScreenShake ? Map.ScreenX + cliff_x + coll_x + ice_x + destr_x : 0);
}


static int Drawn_Shake_Y(void)
{
	int cliff_x = 0;
	int cliff_y = 0;
	CliffFX::Shake(cliff_x, cliff_y);
	int coll_x = 0;
	int coll_y = 0;
	CollapseFX::Shake(coll_x, coll_y);
	int ice_x = 0;
	int ice_y = 0;
	IceFX::Shake(ice_x, ice_y);
	int destr_x = 0;
	int destr_y = 0;
	Destruction_Shake_Offset(destr_x, destr_y);
	return(AccessOptions.ScreenShake ? Map.ScreenY + cliff_y + coll_y + ice_y + destr_y : 0);
}


static bool Present_Is_Identity(void)
{
	return(Drawn_Shake_X() == 0 && Drawn_Shake_Y() == 0 && TacticalMap != NULL && TacticalMap->ZoomFactor == 1.0);
}


static bool Can_Present_Playfield(void)
{
	if (_dialog_count > 0 || !Present_Is_Identity() || CompositeSurface == NULL) {
		return(false);
	}

	if (CompositeSurface->Get_Height() != VideoModeHeight) {
		return(false);
	}

	int mapwidth = CompositeSurface->Get_Width();
	if (mapwidth == VideoModeWidth) {
		return(true);
	}

	return(SidebarSurface != NULL && mapwidth + SidebarSurface->Get_Width() == VideoModeWidth && SidebarSurface->Get_Height() == VideoModeHeight);
}


/***********************************************************************************************
 * GScreenClass::GScreenClass -- Default constructor for GScreenClass.                         *
 *                                                                                             *
 *    This constructor merely sets the display system, so that it will redraw the first time   *
 *    the render function is called.                                                           *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/15/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
GScreenClass::GScreenClass(void) :
	ScreenX(0),
	ScreenY(0),
	DrawFlags(GS_REDRAW_ALL)
{
}


/// <summary>
/// Lists the members the game screen holds.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void GScreenClass::Serialize(SaveStreamClass & stream)
{
	// Buttons -- the input button list, rebuilt from scratch by Init_IO.
	stream.Serialize(ScreenX);
	stream.Serialize(ScreenY);
	// DrawFlags -- a redraw request covers a single frame, and the load asks for a full one.
}


/***********************************************************************************************
 * GScreenClass::One_Time -- Handles one time class setups.                                    *
 *                                                                                             *
 * This routine (and all those that overload it) must perform truly one-time initialization.   *
 * Such init's would normally be done in the constructor, but other aspects of the game may    *
 * not have been initialized at the time the constructors are called (such as the file system, *
 * the display, or other WWLIB subsystems), so many initializations should be deferred to the  *
 * One_Time init's.                                                                            *
 *                                                                                             *
 * Any variables set in this routine should be declared as static, so they won't be modified   *
 * by the load/save process.  Non-static variables will be over-written by a loaded game.      *
 *                                                                                             *
 * This function allocates the shadow buffer that is used for quick screen updates. If         *
 * there were any data files to load, they would be loaded at this time as well.               *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Call this routine only ONCE at the beginning of the game.                       *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/15/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void GScreenClass::One_Time(void)
{
	Buttons = 0;
}


/***********************************************************************************************
 * GScreenClass::Init -- Init's the entire display hierarchy by calling all Init routines.     *
 *                                                                                             *
 * This routine shouldn't be overloaded.  It's the main map initialization routine, and will   *
 * perform a complete map initialization, from mixfiles to clearing the buffers.  Calling this *
 * routine results in calling every initialization routine in the entire map hierarchy.        *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      theater      theater to initialize to                                                  *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      none.                                                                                  *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/28/1994 BR : Created.                                                                  *
 *=============================================================================================*/
void GScreenClass::Init(TheaterType theater)
{
	Init_Clear();
	Init_IO();
}


/***********************************************************************************************
 * GScreenClass::Init_Clear -- Sets the map to a known state.                                  *
 *                                                                                             *
 * This routine (and those that overload it) clears any buffers and variables to a known       *
 * state.  It assumes that all buffers are allocated & valid.  The map should be displayable   *
 * after calling this function, and should draw basically an empty display.                    *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      none.                                                                                  *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      none.                                                                                  *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/28/1994 BR : Created.                                                                  *
 *=============================================================================================*/
void GScreenClass::Init_Clear(void)
{
	Clear_Destruction_Shake();
	DrawFlags = GS_REDRAW_ALL;
}


/***********************************************************************************************
 * GScreenClass::Init_IO -- Initializes the Button list ('Buttons').                           *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      none.                                                                                  *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      none.                                                                                  *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/28/1994 BR : Created.                                                                  *
 *=============================================================================================*/
void GScreenClass::Init_IO(void)
{
	/*
	**	Reset the button list.  This means that any other elements of the map that need
	**	buttons must attach them after this routine is called!
	*/
	Buttons = 0;
}


/***********************************************************************************************
 * GScreenClass::Flag_To_Redraw -- Flags the display to be redrawn.                            *
 *                                                                                             *
 *    This function is used to flag the display system whether any rendering is needed. The    *
 *    parameter tells the system either to redraw EVERYTHING, or just that something somewhere *
 *    has changed and the individual Draw_It functions must be called. When a sub system       *
 *    determines that it needs to render something local to itself, it would call this routine *
 *    with a false parameter. If the entire screen gets trashed or needs to be rebuilt, then   *
 *    this routine will be called with a true parameter.                                       *
 *                                                                                             *
 * INPUT:   complete -- bool; Should the ENTIRE screen be redrawn?                             *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   This doesn't actually draw the screen, it merely sets flags so that when the    *
 *             Render() function is called, the appropriate drawing steps will be performed.   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/15/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void GScreenClass::Flag_To_Redraw(GScreenRedrawFlags flags)
{
	if (TacticalMap != NULL) {
		TacticalMap->IsToRedraw = true;
	}

	if (flags != GS_REDRAW_DIRTY) {
		if (DrawFlags != GS_REDRAW_ALL) {
			DrawFlags = flags;
		}
		Map.Increment_Redraw_Counter();
	}
}


/***********************************************************************************************
 * GScreenClass::Input -- Fetches input and processes gadgets.                                 *
 *                                                                                             *
 *    This routine will fetch the keyboard/mouse input and dispatch this through the gadget    *
 *    system.                                                                                  *
 *                                                                                             *
 * INPUT:   key      -- Reference to the key code (for future examination).                    *
 *                                                                                             *
 *          x,y      -- Reference to mouse coordinates (for future examination).               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void GScreenClass::Input(KeyNumType & key, int & x, int & y)
{
	x = Get_Mouse_X();
	y = Get_Mouse_Y();

	// A click belongs to what lay under it. By the time it is fetched, the pointer can be elsewhere.
	Point2D clicked(x, y);
	if (LivePlay::Active()) {
		Keyboard->Next_Mouse_Point(clicked.X, clicked.Y);
	}

	if (FpsCamera::Active()) {
		key = Keyboard->Check() ? Keyboard->Get() : KN_NONE;
		if (key & KN_RLSE_BIT) {
			GadgetClass::Clear_Stuck();
		}
	} else if (LivePlay::Over_Panel(clicked)) {

		/*
		**	The map editor's bar lies over the HUD, so a click on it reaches no button below. A button
		**	pressed elsewhere is let go of when the mouse is.
		*/
		key = Keyboard->Check() ? Keyboard->Get() : KN_NONE;
		if (key & KN_RLSE_BIT) {
			GadgetClass::Clear_Stuck();
		}

	} else if (Buttons != NULL) {

		/*
		**	If any buttons need redrawing, they will do so in the Input routine, and
		**	they should draw themselves to the HidPage.  So, flag ourselves for a Blit
		**	to show the newly drawn buttons.
		*/
		if (Buttons->Is_List_To_Redraw()) {
			Flag_To_Redraw();
		}

		Surface * oldpage = LogicalSurface;
		LogicalSurface = HiddenSurface;

		// A button already held when a trigger locked input still needs its release.
		if (Scen != NULL && Scen->IsInputLocked && !LivePlay::Editing() && !GadgetClass::Is_Button_Held()) {
			Buttons->Draw_All(false);
			key = Keyboard->Check() ? Keyboard->Get() : KN_NONE;
		} else {
			key = Buttons->Input();
		}

		LogicalSurface = oldpage;

	} else {
		key = Keyboard->Check();

		if (key != 0) {
			key = Keyboard->Get();
		}
	}

	if (LivePlay::Take_Click(key)) {
		key = KN_NONE;
	}
	AI(key, clicked);
}


/***********************************************************************************************
 * GScreenClass::Add_A_Button -- Add a gadget to the game input system.                        *
 *                                                                                             *
 *    This will add a gadget to the game input system. The gadget will be processed in         *
 *    subsequent calls to the GScreenClass::Input() function.                                  *
 *                                                                                             *
 * INPUT:   gadget   -- Reference to the gadget that will be added to the input system.        *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void GScreenClass::Add_A_Button(GadgetClass & gadget)
{
	/*
	**	If this gadget is already in the list, remove it before adding it in:
	**	- If 1st gadget in list, use Remove_A_Button to remove it, to reset the
	**	value of 'Buttons' appropriately
	**	- Otherwise, just call the Remove function for that gadget to remove it
	**	from any list it may be in
	*/
	if (Buttons == &gadget) {
		Remove_A_Button(gadget);
	} else {
		gadget.Remove();
	}

	/*
	**	Now add the gadget to our list:
	**	- If there are not buttons, start the list with this one
	**	- Otherwise, add it to the tail of the existing list
	*/
	if (Buttons) {
		gadget.Add_Tail(*Buttons);
	} else {
		Buttons = &gadget;
	}
}


/***********************************************************************************************
 * GScreenClass::Remove_A_Button -- Removes a gadget from the game input system.               *
 *                                                                                             *
 * INPUT:   gadget   -- Reference to the gadget that will be removed from the input system.    *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   'gadget' MUST be already a part of 'Buttons', or the new value of 'Buttons'     *
 *               will be invalid!                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void GScreenClass::Remove_A_Button(GadgetClass & gadget)
{
	Buttons = (GadgetClass *)gadget.Remove();
}


/***********************************************************************************************
 * GScreenClass::Render -- General drawing dispatcher an display update function.              *
 *                                                                                             *
 *    This routine should be called in the main game loop (once every game frame). It will     *
 *    call the Draw_It() function if necessary. All rendering is performed to the LogicPage    *
 *    which is set to the HIDPAGE. After rendering has been performed, the HIDPAGE is          *
 *    copied to the visible page.                                                              *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   This actually updates the graphic display. As a result it can take quite a      *
 *             while to perform.                                                               *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/15/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
static void Render_Low_Power_Interference(Surface * composite, unsigned long now)
{
	if (!Options.LowPowerInterference || !ScenarioActive || !GameActive || Debug_Map || PlayerPtr == NULL || PlayerPtr->IsObserver
		|| PlayerPtr->Drain <= 0 || PlayerPtr->Power >= PlayerPtr->Drain || Spawner_Frame_Checksum()
		|| !TacticalRect.Is_Valid() || TacticalRect.Width <= 0 || TacticalRect.Height <= 0 || composite == NULL) {
		return;
	}
	int const w = TacticalRect.Width;
	int const h = TacticalRect.Height;
	float const severity = std::clamp(1.0f - static_cast<float>(PlayerPtr->Power_Fraction()), 0.25f, 1.0f);
	float const reduce = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED) ? 0.45f : 1.0f;
	int const roll_h = std::max(4, h / 120);
	int const roll_y = static_cast<int>(((now / 6u) % static_cast<unsigned long>(h + roll_h))) - roll_h;
	unsigned seed = static_cast<unsigned>((now / 70u) * 2654435761u + 0x9E3779B9u);
	auto next_u = [&seed]() -> unsigned {
		seed = seed * 1664525u + 1013904223u;
		return(seed >> 16);
	};
	int const glitch_y0 = static_cast<int>(next_u() % static_cast<unsigned>(h));
	int const glitch_y1 = static_cast<int>(next_u() % static_cast<unsigned>(h));

	if (GpuSprite_Skip_Cpu) {
		if (!GpuPost_Overlay_Available()) {
			return;
		}
		int const stride_px = std::max(28, h / 14);
		int const phase = static_cast<int>((now / 45u) % static_cast<unsigned long>(stride_px));
		for (int y = phase; y < h; y += stride_px) {
			GpuPost_Add_Overlay_Rect(0.0f, static_cast<float>(y), static_cast<float>(w), static_cast<float>(std::min(y + 1, h)), 0.02f, 0.05f, 0.06f, 0.035f * reduce);
		}
		int const ry0 = std::max(0, roll_y);
		int const ry1 = std::min(h, roll_y + roll_h);
		if (ry1 > ry0) {
			GpuPost_Add_Overlay_Rect(0.0f, static_cast<float>(ry0), static_cast<float>(w), static_cast<float>(ry1), 0.05f, 0.08f, 0.09f, (0.045f + 0.035f * severity) * reduce);
		}
		float const ga = (0.045f + 0.045f * severity) * reduce;
		GpuPost_Add_Overlay_Rect(0.0f, static_cast<float>(glitch_y0), static_cast<float>(w), static_cast<float>(std::min(glitch_y0 + 1, h)), 0.62f, 0.76f, 0.80f, ga);
		GpuPost_Add_Overlay_Rect(0.0f, static_cast<float>(glitch_y1), static_cast<float>(w), static_cast<float>(std::min(glitch_y1 + 2, h)), 0.10f, 0.14f, 0.16f, ga);
		return;
	}

	if (composite->Bytes_Per_Pixel() != 2) {
		return;
	}
	Rect const bounds(0, 0, composite->Get_Width(), composite->Get_Height());
	Rect const area = Intersect(TacticalRect, bounds);
	if (!area.Is_Valid() || area.Width <= 0 || area.Height <= 0) {
		return;
	}
	void * base = NULL;
	{
		CompositeDirtyKnownLockScope known_lock;
		base = composite->Lock(Point2D(area.X, area.Y));
	}
	if (base == NULL) {
		return;
	}
	unsigned char * const pixels = static_cast<unsigned char *>(base);
	int const stride = composite->Stride();
	auto draw_band = [&](int by, int bh, bool bright) {
		int const y0 = std::max(0, by);
		int const y1 = std::min(area.Height, by + bh);
		if (y1 <= y0) return;
		Rect const rect(area.X, area.Y + y0, area.Width, y1 - y0);
		CompositeDirty_Mark_Surface(composite, rect);
		Video_Ui_Scope_Rect(rect.X, rect.Y, rect.Width, rect.Height);
		int const scale = bright ? 28 : 26;
		for (int row = y0; row < y1; row++) {
			unsigned short * dst = reinterpret_cast<unsigned short *>(pixels + static_cast<size_t>(row) * stride);
			for (int col = 0; col < area.Width; col++) {
				unsigned const p = dst[col];
				unsigned const wide = ((p | (p << 16)) & 0x07E0F81Fu);
				unsigned const scaled = ((wide * static_cast<unsigned>(scale)) >> 5) & 0x07E0F81Fu;
				unsigned const out = static_cast<unsigned short>(scaled | (scaled >> 16));
				if (bright) {
					unsigned const add = ((2u << 11) | (4u << 5) | 3u);
					dst[col] = static_cast<unsigned short>(std::min(0xFFFFu, out + add));
				} else {
					dst[col] = static_cast<unsigned short>(out);
				}
			}
		}
	};
	draw_band(roll_y, roll_h, false);
	draw_band(glitch_y0, 1, true);
	draw_band(glitch_y1, 2, false);
	composite->Unlock();
}


void GScreenClass::Render(void)
{
	BStart(BENCH_GSCREEN_RENDER);
	SplitClock::time_point split_at = SplitClock::now();	// Logging only (FrameSplit).

	// The camera zoom eases, and resizes the view when a gesture needs it (observerzoom.h).
	if (!FpsCamera::Active()) {
		FrameProf::Scope prof_zoom(FrameProf::S_Zoom_Apply);
		Observer_Zoom_Apply();
	}
	FrameProf::Add(FrameProf::S_V_Zoom, Camera_Zoom());
	FrameProf::Add(FrameProf::S_V_View, Camera_Buffer_Zoom());

	// The moment of the simulation this frame shows, for every smoothed position and fade drawn in it.
	RenderInterp::Begin_Frame();
	FpsCamera::Update();

	// Presentation-only predictive streaming scheduler update: unzoomed 1x camera envelope, velocity,
	// CameraEpoch jump detection, speculative VRAM cap, winter pre-warm, and read-only gameplay intents.
	{
		StreamSched::Scheduler & sched = StreamSched::Global();
		double const sched_now = std::chrono::duration<double>(split_at.time_since_epoch()).count();
		uint64_t const eff_budget = MemStats::Effective_Card_Budget(
			static_cast<uint64_t>(std::max<int64_t>(0, MemStats::Card_Budget.load(std::memory_order_relaxed))));
		sched.Set_Speculative_Cap(StreamSched::Speculative_Vram_Budget_Bytes(eff_budget, VideoModeHeight));

		bool jumped_this_frame = false;
		if (TacticalMap != NULL && TacticalRect.Width > 0 && TacticalRect.Height > 0) {
			Rect const & scr = Tactical_Screen_Rect();
			StreamSched::CameraSnapshot const cam = sched.Update_Camera(
				sched_now,
				static_cast<int>(TacticalMap->TacPixelX),
				static_cast<int>(TacticalMap->TacPixelY),
				TacticalRect.Width,
				TacticalRect.Height,
				scr.Width > 0 ? scr.Width : TacticalRect.Width,
				scr.Height > 0 ? scr.Height : TacticalRect.Height,
				Camera_Zoom(),
				Camera_Zoom_Target());
			jumped_this_frame = cam.JumpedThisFrame;
			if (jumped_this_frame) {
				FrameProf::Add(FrameProf::S_V_View_Jumped, 1.0);
			}
		}

		// Read-only predictive intent gathering: Manual_Place (P1) stays immediate; 2.0 s TTL P3 intents
		// and winter surface check throttle to 8 Hz (>= 0.125 s) or camera jumps to keep gs_pre lean on 4c/6c.
		if (TacticalMap != NULL && Scen != NULL && GameActive && ScenarioActive) {
			// Active Manual_Place cursor building (P1_Imminent): immediate on selection change, refreshed at 4 Hz while held.
			static ObjectTypeClass const * s_last_pending = NULL;
			static double s_last_pending_sec = -1.0;
			if (Map.PendingObject != NULL && Map.PendingObject->Fetch_RTTI() == RTTI_BUILDINGTYPE) {
				if (Map.PendingObject != s_last_pending || s_last_pending_sec < 0.0
					|| sched_now < s_last_pending_sec || (sched_now - s_last_pending_sec) >= 0.25) {
					s_last_pending = Map.PendingObject;
					s_last_pending_sec = sched_now;
					sched.Note_Type_Intent(StreamSched::IntentDomain::Building,
						static_cast<int32_t>(Map.PendingObject->Fetch_Heap_ID()), Map.PendingObject->Name(),
						StreamSched::Band::P1_Imminent, sched_now, 1.5);
				}
			} else {
				s_last_pending = NULL;
			}

			static double s_last_p3_scan_sec = -1.0;
			static ScenarioClass const * s_last_p3_scen = NULL;
			bool const p3_due = jumped_this_frame
				|| s_last_p3_scen != Scen
				|| s_last_p3_scan_sec < 0.0
				|| sched_now < s_last_p3_scan_sec
				|| (sched_now - s_last_p3_scan_sec) >= 0.125;
			if (p3_due) {
				s_last_p3_scan_sec = sched_now;
				s_last_p3_scen = Scen;

				// Winter dual-residency pre-warm (snow >= 0.18 or sim_snow >= 200).
				{
					float wet = 0.0f, rain = 0.0f, snow = 0.0f, dust = 0.0f;
					IonStormClass::Render_Surface_State(wet, rain, snow, dust);
					sched.Set_Winter_Prewarm(StreamSched::Should_Prewarm_Winter(snow, IonStormClass::Sim_Snow_Cover()));
				}

				auto note_cell_focus = [&](uint64_t id, Cell const & cell, StreamSched::Band band) {
					if (cell != CELL_NONE && Map.In_Radar(cell)) {
						Point2D const abs_pt = TacticalMap->Coord_To_Pixel_Absolute(Map[cell].Cell_Coord());
						sched.Note_Focus_Intent(id, abs_pt.X, abs_pt.Y, band, sched_now, 2.0);
					}
				};
				// Player bookmarks (F9..F12).
				for (int bi = 0; bi < 4; ++bi) {
					note_cell_focus(0x100u + static_cast<uint64_t>(bi), Scen->Views[bi], StreamSched::Band::P3_Intent);
				}
				// Spacebar (last radar event cell).
				note_cell_focus(0x180u, LastRadarEventCell, StreamSched::Band::P3_Intent);

				if (PlayerPtr != NULL) {
					// Home key focus (primary ConYard or spawn waypoint).
					if (PlayerPtr->ConYards.Count() > 0 && PlayerPtr->ConYards[0] != NULL) {
						Point2D const home_pt = TacticalMap->Coord_To_Pixel_Absolute(PlayerPtr->ConYards[0]->Center_Coord());
						sched.Note_Focus_Intent(0x200u, home_pt.X, home_pt.Y, StreamSched::Band::P3_Intent, sched_now, 2.0);
					} else if (PlayerPtr->SpawnWaypoint >= 0 && Scen->Is_Valid_Waypoint(PlayerPtr->SpawnWaypoint)) {
						note_cell_focus(0x200u, Scen->Get_Waypoint_Cell(PlayerPtr->SpawnWaypoint), StreamSched::Band::P3_Intent);
					}

					auto note_techno_type = [&](TechnoTypeClass const * tt, StreamSched::Band band) {
						if (tt == NULL) return;
						StreamSched::IntentDomain dom = StreamSched::IntentDomain::Unit;
						switch (tt->Fetch_RTTI()) {
							case RTTI_BUILDINGTYPE: dom = StreamSched::IntentDomain::Building; break;
							case RTTI_UNITTYPE:     dom = StreamSched::IntentDomain::Unit; break;
							case RTTI_INFANTRYTYPE: dom = StreamSched::IntentDomain::Infantry; break;
							case RTTI_AIRCRAFTTYPE: dom = StreamSched::IntentDomain::Aircraft; break;
							default: return;
						}
						sched.Note_Type_Intent(dom, static_cast<int32_t>(tt->Fetch_Heap_ID()), tt->Name(), band, sched_now, 2.0);
					};

					// Active production factories & queued items (P3_Intent).
					FactoryClass const * const factories[5] = {
						PlayerPtr->BuildingFactory, PlayerPtr->DefenseFactory,
						PlayerPtr->UnitFactory, PlayerPtr->InfantryFactory, PlayerPtr->AircraftFactory
					};
					for (FactoryClass const * fac : factories) {
						if (fac == NULL) continue;
						TechnoClass const * obj = fac->Get_Object();
						if (obj != NULL && obj->TClass != NULL) {
							note_techno_type(obj->TClass, StreamSched::Band::P3_Intent);
						}
						for (int qi = 0; qi < 8; ++qi) {
							TechnoTypeClass const * wt = fac->Waiting_Type(qi);
							if (wt == NULL) break;
							note_techno_type(wt, StreamSched::Band::P3_Intent);
						}
					}

					// DropshipLoadouts (P3_Intent, or P1_Imminent for current active loadout).
					for (int slot = 0; slot < 3; ++slot) {
						DropshipLoadoutClass const & loadout = PlayerPtr->DropshipLoadouts[slot];
						StreamSched::Band const band = (slot == PlayerPtr->CurrentDropship)
							? StreamSched::Band::P1_Imminent : StreamSched::Band::P3_Intent;
						for (int ei = 0; ei < loadout.EntryCount && ei < 5; ++ei) {
							note_techno_type(loadout.Entries[ei], band);
						}
					}

					// Ready or armed superweapons / support powers (SUPER_*).
					for (int si = 0; si < PlayerPtr->SuperWeapon.Count(); ++si) {
						SuperClass const * super = PlayerPtr->SuperWeapon[si];
						if (super == NULL || super->Class == NULL || !super->Is_Present()) continue;
						bool const armed = (Map.IsTargettingMode == static_cast<SuperWeaponType>(si));
						if (!armed && !super->Is_Ready()) continue;
						StreamSched::Band const band = armed ? StreamSched::Band::P1_Imminent : StreamSched::Band::P3_Intent;
						sched.Note_Type_Intent(StreamSched::IntentDomain::SuperWeapon,
							static_cast<int32_t>(super->Class->Type), super->Class->Name(), band, sched_now, 2.0);
						if (super->Class->Aircraft != NULL) {
							note_techno_type(super->Class->Aircraft, band);
						}
						if (super->Class->Transport != NULL) {
							note_techno_type(super->Class->Transport, band);
						}
						for (int pi = 0; pi < super->Class->Payload.Count(); ++pi) {
							note_techno_type(super->Class->Payload[pi], band);
						}
					}
				}
			}
		}
	}

	Surface * oldpage = LogicalSurface;
	LogicalSurface = CompositeSurface;

	/*
	**	Shadow-mode GPU sprite pass (debug compare, or the GPU world view). On a compare frame, and
	**	on every frame while the world view is on, everything is redrawn, so the recorder sees the
	**	objects that normally stay cached in the tile layer (buildings, overlays, terrain objects).
	**	That full CPU redraw every frame is a known cost of the world view; the view only needs the
	**	tactical map redrawn, so it leaves the sidebar to its own dirty flags.
	*/
	DiagCount = 0;
	DiagPasses++;
	Video_Sync_Overlay_Brightness();
	GpuSprite_Begin_Frame();
	{
		FrameProf::Scope prof_preload(FrameProf::S_Preload);
		Vehicle3D::Preload();
		Building3D::Preload();
		extern void Terrain_Look_Ahead_Trees(void);
		Terrain_Look_Ahead_Trees();
	}
	if (GpuSprite_Active) {
		if (GpuTerrain_Want_Compare(Frame)) {
			DrawFlags = GS_REDRAW_ALL;
		} else if (DrawFlags == GS_REDRAW_DIRTY && GpuTerrain_World_View_Active()) {
			DrawFlags = GS_REDRAW_TACTICAL;
		}
	}

	/*
	**	GPU world view, slice 2: on the frames where the GPU draws the world (GpuSprite_Skip_Cpu),
	**	the CPU only records it, and the composite inside the tactical view holds the overlay set
	**	over a key colour. The first frame after such frames (view switched off, a compare frame,
	**	a backdrop dimming the battlefield) has no valid tile layer or picture to restore from,
	**	so it is redrawn completely. View off: two bool tests, nothing else changes.
	*/
	static bool _CpuSkippedLastFrame = false;
	if (GpuSprite_Skip_Cpu || _CpuSkippedLastFrame) {
		if (!GpuSprite_Skip_Cpu) {
			DrawFlags = GS_REDRAW_ALL;
		}
		_CpuSkippedLastFrame = GpuSprite_Skip_Cpu;
		CompositeDirty_Set_Overlay_Key(GpuSprite_Skip_Cpu, GPU_WORLD_OVERLAY_KEY);
		Backend_Set_World_Overlay(GpuSprite_Skip_Cpu, GPU_WORLD_OVERLAY_KEY);
		GpuPost_Begin_Overlay_Frame();
	}

	bool redraw = DrawFlags != GS_REDRAW_DIRTY;
	bool complete = DrawFlags == GS_REDRAW_ALL;
	if (complete) {
		CompositeDirty_Reset();
	}

	_Split.Pre += Split_Ms(split_at);
	FrameProf::Add_Since(FrameProf::S_Gs_Pre, split_at);
	split_at = SplitClock::now();
	TacticalMap->Render(*CompositeSurface, redraw, DRAW_PASS_PAN);
	TacticalMap->Render(*CompositeSurface, redraw, DRAW_PASS_BACKGROUND);
	Diag_Layer(*CompositeSurface, "bg");
	_Split.Tactical += Split_Ms(split_at);
	FrameProf::Add_Since(FrameProf::S_Tac_PanBg, split_at);
	split_at = SplitClock::now();
	Draw_It(complete);
	Diag_Layer(*CompositeSurface, "drawit");
	_Split.DrawIt += Split_Ms(split_at);
	FrameProf::Add_Since(FrameProf::S_Draw_It, split_at);
	split_at = SplitClock::now();
	TacticalMap->Render(*CompositeSurface, redraw, DRAW_PASS_FOREGROUND);
	Diag_Layer(*CompositeSurface, "fg");
	_Split.Tactical += Split_Ms(split_at);
	FrameProf::Add_Since(FrameProf::S_Tac_Fg, split_at);
	split_at = SplitClock::now();

	/*
	 * Interface drawn over the battlefield after the map: buttons, messages and the tooltip are
	 * kept out of the weather grade (video.h interface scopes; the messages and the tooltip
	 * name their own rectangles). Suppressed while FPS perspective view is active.
	 */
	if (!FpsCamera::Active()) {
		// The threat glow is laid out on the drawn view's edges, so it magnifies with the view: a scope of its own, not lifted.
		Video_Ui_Scope_Open();
		Render_Low_Power_Interference(CompositeSurface, PreviewFilm::Running ? PreviewFilm::Ms() : static_cast<unsigned long>(std::chrono::duration_cast<std::chrono::milliseconds>(split_at.time_since_epoch()).count()));
		BattleOverlay_Draw_Threats(*CompositeSurface);	// Directional threat glow (battleoverlay.h): interface, under the buttons and readouts.
		Video_Ui_Scope_Close();
		Video_Ui_Screen_Layer(true);	// Kept at native size over a zoomed view (observerzoom.cpp).
		Video_Ui_Scope_Open();
		for (GadgetClass * gadget = Buttons; gadget != NULL; gadget = (GadgetClass *)gadget->Get_Next()) {
			/*
			 * The tactical input gadget (DisplayClass::TacButton) spans the whole view and draws
			 * nothing. Naming it filled every interface slot each frame (2048 tiles of copies and
			 * compares in video.cpp, plus the mask scan at present) for no pixel: skip any gadget
			 * that covers the whole screen area (not the drawn view, which a zoom shrinks).
			 */
			Rect const & area = Tactical_Screen_Rect();
			if (area.Width > 0 && gadget->Width >= area.Width && gadget->Height >= area.Height) {
				continue;
			}
			if (!Video_Ui_Lifts_Composite_Rect(gadget->X, gadget->Y, gadget->Width, gadget->Height)) {
				continue;
			}
			Video_Ui_Scope_Rect(gadget->X - 2, gadget->Y - 2, gadget->Width + 4, gadget->Height + 4);
		}

		if (Buttons) Buttons->Draw_All(false);
		Diag_Layer(*CompositeSurface, "buttons");

#ifdef _DEBUG
		/*
		**	Draw the Editor's buttons
		*/
		if (Debug_Map) {
			if (Buttons) {
				Buttons->Draw_All();
			}
		}
#endif
		/*
		**	Draw the multiplayer message system to the Hidpage at this point.
		**	This way, they'll Blit along with the rest of the map.
		*/
		if (!PreviewFilm::Running) {
			Session.Messages.Draw();
			TemplatedText::Draw();
			Caption_Classic_Draw();
		}
		Diag_Layer(*CompositeSurface, "msgs");

		// A tooltip follows the real mouse, so a checksummed run leaves it out.
		if (ToolTips != NULL && !Spawner_Frame_Checksum() && !PreviewFilm::Running) {
			ToolTips->Draw_Current();
		}
		if (LivePlay::Active()) LivePlay::Draw(*CompositeSurface);
		_Split.UiDraw += Split_Ms(split_at);
		FrameProf::Add_Since(FrameProf::S_Ui_Draw, split_at);
		split_at = SplitClock::now();
		Video_Ui_Scope_Close();	// Before the present, which reads the interface mask.
		_Split.UiClose += Split_Ms(split_at);
		FrameProf::Add_Since(FrameProf::S_Ui_Close, split_at);
		_Split.Frames++;
		Video_Ui_Screen_Layer(false);
	} else {
		_Split.Frames++;
	}
	FrameProf::Note_Popin_Frame();

	/*
	 * GPU world view (gpusprite.h, record lifetime): the frame is recorded; its sprites are
	 * emitted now, so a present that is held back and comes after the game logic has run never
	 * reads a drawer or shape freed since. View off: two bool tests, nothing else happens.
	 */
	{
		FrameProf::Scope prof_end(FrameProf::S_End_Rec);
		GpuTerrain_End_Recording();
	}
	FrameProf::Add(FrameProf::S_V_Density, GpuTerrain_Get_World_Supersample());
	ScreenCapture_Flush_Clean_Requests();

	{
		FrameProf::Scope prof_blit(FrameProf::S_Blit);
		Blit_Display();
	}
	{
		FrameProf::Scope prof_ended(FrameProf::S_Rec_Ended);
		GpuSprite_Render_Ended();
	}
	DrawFlags = GS_REDRAW_DIRTY;

	BEnd(BENCH_GSCREEN_RENDER);
	LogicalSurface = oldpage;

	if (Spawner_Frame_Checksum() && CompositeSurface != NULL) {
		static int _diag_last = -1;
		if (_diag_last != Frame) {
			_diag_last = Frame;
			Diag_Log(*CompositeSurface);
		}
		Log_Frame_Checksum(*CompositeSurface);
	}

	static int s_last_sample_frame = -1;
	static bool s_has_prev_qpc = false;
	static LARGE_INTEGER s_prev_qpc = {};
	static LARGE_INTEGER s_qpc_freq = {};
	static double s_frame_ms_samples[128] = {};
	static int s_frame_ms_count = 0;

	if (Frame != s_last_sample_frame) {
		s_last_sample_frame = Frame;
		if (s_qpc_freq.QuadPart == 0) {
			QueryPerformanceFrequency(&s_qpc_freq);
		}
		LARGE_INTEGER now_qpc = {};
		QueryPerformanceCounter(&now_qpc);
		if (s_has_prev_qpc && s_qpc_freq.QuadPart > 0) {
			double dt_ms = static_cast<double>(now_qpc.QuadPart - s_prev_qpc.QuadPart) * 1000.0 / static_cast<double>(s_qpc_freq.QuadPart);
			if (s_frame_ms_count < 128) {
				s_frame_ms_samples[s_frame_ms_count++] = dt_ms;
			}
		}
		s_prev_qpc = now_qpc;
		s_has_prev_qpc = true;
	}

	// Once a second: how many pictures there were, the longest, and what was brought in for them. The lines below are means and hide a hitch.
	if (Benches != NULL && s_qpc_freq.QuadPart > 0) {
		static LARGE_INTEGER s_picture = {};
		static LARGE_INTEGER s_second = {};
		static double s_longest_ms = 0.0;
		static unsigned s_pictures = 0;
		static unsigned s_files = 0;
		static uint64_t s_bytes = 0;
		LARGE_INTEGER now = {};
		QueryPerformanceCounter(&now);
		double const per_ms = static_cast<double>(s_qpc_freq.QuadPart) / 1000.0;
		if (s_picture.QuadPart != 0) {
			s_longest_ms = std::max(s_longest_ms, static_cast<double>(now.QuadPart - s_picture.QuadPart) / per_ms);
		}
		s_picture = now;
		s_pictures++;
		double const span_ms = static_cast<double>(now.QuadPart - s_second.QuadPart) / per_ms;
		if (span_ms >= 1000.0) {
			unsigned const files = GpuMesh_Files_Loaded();
			uint64_t const bytes = GpuSprite_Page_Bytes();
			if (s_second.QuadPart != 0) {
				DebugString("BENCH second frame=%d pictures=%.1f longest=%.1f models=%u page_kb=%u gpu=%.2f zoom=%.2f world_ss=%d\n", static_cast<int>(Frame),
					s_pictures * 1000.0 / span_ms, s_longest_ms, files - s_files, static_cast<unsigned>((bytes - s_bytes) / 1024u), Video_Gpu_Time_Ms(), Camera_Zoom(), GpuTerrain_Get_World_Supersample());
			}
			s_second = now;
			s_longest_ms = 0.0;
			s_pictures = 0;
			s_files = files;
			s_bytes = bytes;
		}
	}

	if (Benches != NULL && (Frame & 127) == 0) {
		static int last_logged_frame = -1;
		if (Frame != last_logged_frame) {
			last_logged_frame = Frame;
			double avg_framems = 0.0;
			double p99_framems = 0.0;
			if (s_frame_ms_count > 0) {
				double sum_ms = 0.0;
				for (int i = 0; i < s_frame_ms_count; ++i) {
					sum_ms += s_frame_ms_samples[i];
				}
				avg_framems = sum_ms / static_cast<double>(s_frame_ms_count);
				std::sort(s_frame_ms_samples, s_frame_ms_samples + s_frame_ms_count);
				int const p99_idx = std::min(s_frame_ms_count - 1, (s_frame_ms_count * 99) / 100);
				p99_framems = s_frame_ms_samples[p99_idx];
				s_frame_ms_count = 0;
			}
			MEMORYSTATUSEX mem_status = {};
			mem_status.dwLength = sizeof(mem_status);
			unsigned int vmem_mb = 0;
			if (GlobalMemoryStatusEx(&mem_status) && mem_status.ullTotalVirtual >= mem_status.ullAvailVirtual) {
				vmem_mb = static_cast<unsigned int>((mem_status.ullTotalVirtual - mem_status.ullAvailVirtual) / (1024ULL * 1024ULL));
			}
			/*
			 * glow/weather are per-call means (one call per frame, foreground pass). fullredraw,
			 * dirtyrebuild and relight are counts over the last 128 frames: whole tile-cache
			 * rebuilds, dirty-area-only background rebuilds, and weather-director relights
			 * (Relight_Map or Update_Cell_Colors, each of which forces a full rebuild).
			 */
			extern int Tactical_Perf_FullRedraws;
			extern int Tactical_Perf_DirtyRebuilds;
			extern int Weather_Perf_Relights;
			extern int Weather_Perf_RelightMaxUs;	// Slowest director relight pass (map-wide, before the redraw).
			CompositeDirtyPerfStats const dirty_stats = CompositeDirty_Take_Perf_Stats();
			DebugString("BENCH gscreen=%u tactical=%u objects=%u blit=%u cell=%u shroud=%u findpath=%u ai=%u threat=%u glow=%u weather=%u shroudfx=%u fullredraw=%d dirtyrebuild=%d relight=%d relightms=%.2f present=%s %dx%d framems=%.2f p99ms=%.2f glow_gather=%u glow_pixels=%u upload=%u submit=%u gpu=%.2f vmem=%uMB crestore_rects=%u crestore_kb=%u cupload_rects=%u cupload_kb=%u cfull=%d\n",
				Benches[BENCH_GSCREEN_RENDER].Value(),
				Benches[BENCH_TACTICAL].Value(),
				Benches[BENCH_OBJECTS].Value(),
				Benches[BENCH_BLIT_DISPLAY].Value(),
				Benches[BENCH_CELL].Value(),
				Benches[BENCH_SHROUD].Value(),
				Benches[BENCH_FINDPATH].Value(),
				Benches[BENCH_AI].Value(),
				Benches[BENCH_GREATEST_THREAT].Value(),
				Benches[BENCH_GLOW].Value(),
				Benches[BENCH_WEATHER].Value(),
				Benches[BENCH_SHROUDFX].Value(),
				Tactical_Perf_FullRedraws,
				Tactical_Perf_DirtyRebuilds,
				Weather_Perf_Relights,
				static_cast<double>(Weather_Perf_RelightMaxUs) / 1000.0,
				Video_Frame_Is_565() ? "B5G6R5" : "BGRA8",
				VideoModeWidth,
				VideoModeHeight,
				avg_framems,
				p99_framems,
				Benches[BENCH_GLOW_GATHER].Value(),
				Benches[BENCH_GLOW_PIXELS].Value(),
				Benches[BENCH_PRESENT_UPLOAD].Value(),
				Benches[BENCH_PRESENT_SUBMIT].Value(),
				Video_Gpu_Time_Ms(),
				vmem_mb,
				dirty_stats.RestoreRectsAvg,
				dirty_stats.RestoreKbAvg,
				dirty_stats.UploadRectsAvg,
				dirty_stats.UploadKbAvg,
				dirty_stats.FullFallbacks);

			/*
			 * Frame time split (logging only, FrameSplit above): per-frame means in ms over this
			 * window, the presents in it (the submit bench's events since its last reset), the time
			 * in bgfx::frame() per present, and the sidebar, power, tabs and radar benches (per-call means,
			 * TSC/16 ticks as the line above).
			 */
			{
				double frame_call_ms = 0.0;
				unsigned int frame_calls = 0;
				Backend_Take_Frame_Call_Stats(&frame_call_ms, &frame_calls);
				double const n = static_cast<double>(std::max(_Split.Frames, 1u));
				DebugString("BENCH frame_split frames=%u tac_frame=%.3f gs_pre=%.3f gs_drawit=%.3f ui_draw=%.3f ui_close=%.3f blit_pre=%.3f presents=%u frame_call=%.3f frame_calls=%u sidebar=%u power=%u tabs=%u radar=%u\n",
					_Split.Frames,
					_Split.Tactical / n,
					_Split.Pre / n,
					_Split.DrawIt / n,
					_Split.UiDraw / n,
					_Split.UiClose / n,
					_Split.BlitPre / n,
					Benches[BENCH_PRESENT_SUBMIT].Count(),
					(frame_calls > 0) ? frame_call_ms / static_cast<double>(frame_calls) : 0.0,
					frame_calls,
					Benches[BENCH_SIDEBAR].Value(),
					Benches[BENCH_POWER].Value(),
					Benches[BENCH_TABS].Value(),
					Benches[BENCH_RADAR].Value());
				_Split = FrameSplit();
				DebugString("BENCH mem frame=%d %s\n", (int)Frame, MemStats::Line().c_str());
				{
					FrameProf::PopinStats const pop = FrameProf::Take_Popin_Window();
					DebugString("BENCH popin frame=%d frames=%u jumped=%llu fallback2d=%llu standin=%llu miss_max_ms=%.2f reloads=%llu sign_standin=%llu terrain_coarse=%llu d3d12_creates=%llu tex_live=%llu tex_live_max=%llu invisible3d=%llu\n",
						(int)Frame, pop.Frames, pop.ViewJumped, pop.MeshFallback2D, pop.MeshStandinStage,
						pop.MeshMissWaitMaxMs, pop.MeshReloads, pop.SignStandin, pop.TerrainCoarse,
						pop.D3D12TexCreates, pop.TexHandlesLive, pop.TexHandlesLiveMax, pop.Invisible3D);
				}

				// Zoomed presents only (none at 1x): screen interface tiles and texture updates per present.
				unsigned int ui_tiles = 0;
				unsigned int ui_updates = 0;
				unsigned int ui_skipped = 0;
				unsigned int ui_calls = 0;
				Backend_Take_Screen_Ui_Stats(&ui_tiles, &ui_updates, &ui_skipped, &ui_calls);
				if (ui_calls > 0) {
					double const c = static_cast<double>(ui_calls);
					DebugString("BENCH zoom_ui presents=%u tiles=%.1f updates=%.2f unchanged=%.2f zoom=%.2f view=%dx%d\n",
						ui_calls,
						ui_tiles / c,
						ui_updates / c,
						ui_skipped / c,
						Camera_Zoom(),
						TacticalRect.Width,
						TacticalRect.Height);
				}
			}
			Tactical_Perf_FullRedraws = 0;
			Tactical_Perf_DirtyRebuilds = 0;
			Weather_Perf_Relights = 0;
			Weather_Perf_RelightMaxUs = 0;
			Benches[BENCH_GLOW_GATHER].Reset();
			Benches[BENCH_GLOW_PIXELS].Reset();
			Benches[BENCH_PRESENT_UPLOAD].Reset();
			Benches[BENCH_PRESENT_SUBMIT].Reset();

			/*
			 * Cosmetic combat effects: per-call mean of CombatFX::Render, live pool particles
			 * now, and particles dropped to the pool cap over the last 128 frames.
			 */
			DebugString("BENCH combatfx=%u fxlive=%d fxdropped=%d\n",
				Benches[BENCH_COMBATFX].Value(),
				CombatFX::Live_Count(),
				CombatFX::Take_Dropped_Count());

			/*
			 * Voxel pipeline, counts over the last 128 frames: full object renders (cache misses
			 * plus uncached draws such as turrets and aircraft bodies), shadow renders, images
			 * added to the cache, whole-cache flushes, and the arena's fill level now.
			 */
			DebugString("BENCH voxcache renders=%d shadows=%d fills=%d flushes=%d relights=%d used=%dKB/%dKB\n",
				VoxelStats::ObjectRenders,
				VoxelStats::ShadowRenders,
				VoxelStats::CacheFills,
				VoxelStats::CacheFlushes,
				VoxelStats::SectionRelights,
				VoxelStaticBuffer.Used() / 1024,
				VoxelStaticBuffer.Capacity() / 1024);
			VoxelStats::ObjectRenders = 0;
			VoxelStats::ShadowRenders = 0;
			VoxelStats::CacheFills = 0;
			VoxelStats::CacheFlushes = 0;
			VoxelStats::SectionRelights = 0;
		}
	}
}


/***********************************************************************************************
 * GScreenClass::Blit_Display -- Redraw the display from the hidpage to the seenpage.          *
 *                                                                                             *
 *    This routine is used to copy the correct display from the HIDPAGE                        *
 *    to the SEENPAGE.                                                                         *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   02/14/1994 JLB : Created.                                                                 *
 *   05/01/1994 JLB : Converted to member function.                                            *
 *=============================================================================================*/
void GScreenClass::Blit_Display(void)
{
	BStart(BENCH_BLIT_DISPLAY);
	SplitClock::time_point const split_at = SplitClock::now();	// Logging only (FrameSplit).
	Step_Destruction_Shake();
	bool playfield = Can_Present_Playfield();
	if (playfield) {
		Backend_Set_World_Shake(0, 0);
		Video_Set_Playfield_Present(true);
		Video_Mark_Dirty();
		Heal_Dialog_Controls();
		_Split.BlitPre += Split_Ms(split_at);
		FrameProf::Add_Since(FrameProf::S_Blit_Pre, split_at);
		Video_Present_Playfield_If_Dirty();
	} else {
		Video_Set_Playfield_Present(false);
		Update_Visible_Surface(CompositeSurface, NULL);
	}
	BEnd(BENCH_BLIT_DISPLAY);
}


/// <summary>
/// Repaints the dialog controls that the last frame drew over.
/// The dialogs are ordinary child windows that paint themselves onto the game's own
/// surfaces, so a frame put on top of them takes their pixels with it. Windows is asked
/// to repaint them straight away, and the controls are grandchildren of the main window
/// rather than children, so the whole subtree has to be included.
/// </summary>
void Heal_Dialog_Controls(void)
{
	if (_dialog_count <= 0 || MainWindow == NULL) {
		return;
	}

	for (HWND child = GetWindow(MainWindow, GW_CHILD); child != NULL; child = GetWindow(child, GW_HWNDNEXT)) {
		if (IsWindowVisible(child)) {
			RedrawWindow(child, NULL, NULL, RDW_INVALIDATE|RDW_UPDATENOW|RDW_ERASE|RDW_ALLCHILDREN);
		}
	}
}


/// <summary>
/// Presents a rendered surface onto the visible surface.
/// This is the low level routine that gets a finished frame in front of the player. The
/// destination is the visible surface, adjusted for the screen shake and for a sidebar
/// sitting on the left, and the source is narrowed when the tactical map is zoomed. Any
/// strip that the shake has left uncovered is filled with black.
/// </summary>
/// <param name="surface">The surface holding the frame to present.</param>
/// <param name="rect">The portion of the surface to present, or NULL for all of it.</param>
void Update_Visible_Surface(Surface *surface, Rect *rect)
{
	Video_Set_Playfield_Present(false);
	Rect fill_rect;

	if (rect == NULL) {
		fill_rect = surface->Get_Rect();
		rect = &fill_rect;
	}

	Rect dest_rect(0, 0, surface->Get_Width(), surface->Get_Height());

	/// Screen shake handling
	int const shake_x = Drawn_Shake_X();
	int const shake_y = Drawn_Shake_Y();
	Backend_Set_World_Shake(shake_x, shake_y);
	if (shake_x == 0 && shake_y == 0) {
		// Do nothing
	} else {
		if (shake_x > 0) {
			dest_rect.X += shake_x;
			dest_rect.Width -= shake_x;
		} else if (shake_x < 0) {
			dest_rect.Width += shake_x;
		}
		if (shake_y > 0) {
			dest_rect.Y += shake_y;
			dest_rect.Height -= shake_y;
		} else if (shake_y < 0) {
			dest_rect.Height += shake_y;
		}
	}

	/// Adjust for sidebar position
	if (!Options.IsSidebarOnRight && !Debug_Map) {
		dest_rect.X += std::max(std::min(SidebarSurface->Get_Width(), VisibleRect.Width - dest_rect.Width), 0);
	}

	/*
	 * Copy input rect to source rect
	 */
	Rect src_rect = *rect;

	/// Apply zoom factor if tactical map is zoomed
	if (TacticalMap && (TacticalMap->ZoomFactor != 1.0)) {

		/*
		 * Compute zoomed source rect centered
		 */
		int zoom_surface_width = surface->Get_Width();
		int zoom_surface_height = surface->Get_Height();

		Rect tmp;
		double zoomed_width = (double)zoom_surface_width / TacticalMap->ZoomFactor;
		tmp.X = (int)(((double)zoom_surface_width - zoomed_width) / 2.0);
		double zoomed_height = (double)zoom_surface_height / TacticalMap->ZoomFactor;
		tmp.Y = (int)(((double)zoom_surface_height - zoomed_height) / 2.0);
		tmp.Width = (int)zoomed_width;
		tmp.Height = (int)zoomed_height;

		src_rect = tmp;

	} else {

		if (src_rect.Width >= dest_rect.Width) {
			src_rect.Width = dest_rect.Width;
		}
		if (src_rect.Height >= dest_rect.Height) {
			src_rect.Height = dest_rect.Height;
		}

	}

	if (shake_y < 0) {
		src_rect.Y -= shake_y;
	}

	if (shake_x < 0) {
		src_rect.X -= shake_x;
	}

	/// Draw filler for X offset
	if (shake_x != 0) {
		fill_rect.Set(fill_rect.X, 0, abs(shake_x), surface->Get_Height());
		fill_rect.X = shake_x < 0 ? dest_rect.X + dest_rect.Width : dest_rect.X - shake_x;

		VisibleSurface->Fill_Rect(VisibleSurface->Get_Rect(), fill_rect, 0);
	}

	/// Draw filler for Y offset
	if (shake_y != 0) {
		fill_rect.Set(0, fill_rect.Y, surface->Get_Width(), abs(shake_y));
		fill_rect.Y = shake_y < 0 ? dest_rect.Y + dest_rect.Height : dest_rect.Y - shake_y;

		VisibleSurface->Fill_Rect(VisibleSurface->Get_Rect(), fill_rect, 0);
	}

	/*
	 * Now blit the source surface to the visible surface
	 */
	VisibleSurface->Blit_From(dest_rect, *surface, src_rect, false, true);

	Heal_Dialog_Controls();
	Video_Present_If_Dirty();
}


/// <summary>
/// Performs the per frame logic for the game screen.
/// This routine eases the screen shake offset back toward its resting position, so that a
/// jolt requested by an explosion or a superweapon settles down of its own accord. Derived
/// screens call this routine from their own logic pass.
/// </summary>
/// <param name="xy">The current mouse position.</param>
void GScreenClass::AI(KeyNumType &, Point2D const & xy)
{
	ScreenX < 0 ? ScreenX += 1 : ScreenX > 0 ? ScreenX -= 1 : 0;
	ScreenY < 0 ? ScreenY += 1 : ScreenY > 0 ? ScreenY -= 1 : 0;
}
