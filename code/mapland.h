// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include "maptext.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// The ground of a map (size, cells, overlays, tunnels) read from its text and written back to it.
// Untouched packs keep their bytes verbatim; only sections whose data really changed are rewritten.
namespace MapLand {

inline constexpr std::int32_t TILE_NONE = 0xFFFF;		// ISOTILE_NONE (isotype.hh:14).
inline constexpr std::int32_t OVERLAY_NONE = -1;
inline constexpr int MAX_SIZE_SUM = 999;				// MAP_SIZE_SUM_MAX (sun.h:88).
inline constexpr int MAX_TUBE_STEPS = 99;				// TubeClass::Dirs[100] (tube.h:86, tube.cpp:277).
inline constexpr int OVERLAY_SIDE_SMALL = 512;			// OverlayPack::FILE_SIDE_SMALL (overlaypack.h:17).
inline constexpr int OVERLAY_SIDE_LARGE = 1024;			// OverlayPack::FILE_SIDE_LARGE (overlaypack.h:18).
inline constexpr int OVERLAY_MAX_LEGACY = 254;			// OverlayPack::MAX_LEGACY_INDEX (overlaypack.h:12).
inline constexpr int OVERLAY_MAX_EXTENDED = 65534;		// OverlayPack::MAX_EXTENDED_INDEX (overlaypack.h:13).

struct Place {
	int X = 0, Y = 0;

	bool operator==(Place const &) const = default;
};

struct Rect {
	int X = 0, Y = 0, Width = 0, Height = 0;

	bool Valid() const noexcept { return Width > 0 && Height > 0; }
	bool operator==(Rect const &) const = default;
};

// One cell's ground data. Present is false when [IsoMapPack5] left this cell out.
struct Cell {
	std::int32_t Tile = TILE_NONE;
	std::uint8_t SubTile = 0;
	std::int8_t Height = 0;
	std::uint8_t Ice = 0;
	std::int32_t Overlay = OVERLAY_NONE;
	std::uint8_t OverlayData = 0;
	bool Present = false;

	bool operator==(Cell const &) const = default;
};

// A record found outside In_Map when reading a pack.
struct OutsideCell {
	int X = 0, Y = 0;
	std::int32_t Tile = TILE_NONE;
	std::uint8_t SubTile = 0;
	std::int8_t Height = 0;
	std::uint8_t Ice = 0;

	bool operator==(OutsideCell const &) const = default;
};

struct OutsideOverlay {
	int X = 0, Y = 0;
	std::int32_t Overlay = OVERLAY_NONE;
	std::uint8_t OverlayData = 0;

	bool operator==(OutsideOverlay const &) const = default;
};

// One tunnel from [Tubes] (tube.h, tube.cpp:160-241).
struct Tube {
	Place Enter;
	int EnterDir = 0;						// 0..7 (FacingType: N, NE, E, SE, S, SW, W, NW).
	Place Exit;
	std::vector<int> Steps;					// Up to MAX_TUBE_STEPS (99) values in 0..7.

	bool operator==(Tube const &) const = default;
};

// Diagnostics recorded while reading a map's ground.
struct ReadInfo {
	bool IsoTerminated = true;				// False if [IsoMapPack5] ended cleanly at EOF without (0,0).
	int MissingCells = 0;					// In-map cells absent from [IsoMapPack5].
	int DuplicateIsoCells = 0;				// Repeated in-map cell records in [IsoMapPack5] (last wins).
	int SkippedTubes = 0;					// Malformed or incomplete entries in [Tubes].
	std::vector<OutsideCell> OutsideIso;	// [IsoMapPack5] records outside In_Map.
	std::vector<OutsideOverlay> OutsideOverlays;	// Non-empty [OverlayPack]/[OverlayDataPack] entries outside In_Map.
	std::vector<Tube> OutsideTubes;			// Parsed [Tubes] entries that fail Fits_Map.
};

// One cell's before/after state for undoable terrain changes.
struct CellEdit {
	int X = 0, Y = 0;
	Cell Before;
	Cell After;

	bool operator==(CellEdit const &) const = default;
};

struct Change {
	std::vector<CellEdit> Edits;

	bool Empty() const noexcept { return Edits.empty(); }
	std::size_t Size() const noexcept { return Edits.size(); }

	Change Inverted() const;
	void Invert();
	void Merge(Change const & next);
	static Change Merged(Change const & first, Change const & next);

	bool operator==(Change const &) const = default;
};

// A relative copy of a set of cells around an anchor.
struct RegionCell {
	int DX = 0, DY = 0;
	Cell Value;

	bool operator==(RegionCell const &) const = default;
};

struct Region {
	std::vector<RegionCell> Cells;

	bool Empty() const noexcept { return Cells.empty(); }
	std::size_t Size() const noexcept { return Cells.size(); }

	bool operator==(Region const &) const = default;
};

struct PasteOptions {
	int MinHeight = 0;
	int MaxHeight = 127;
	bool IncludeOverlay = true;
	bool IncludeIce = true;
};

struct PasteReport {
	int Placed = 0;
	int Cut = 0;
	int HeightClamped = 0;
	std::vector<Place> CutCells;
	Change Applied;
};

// Full columns/rows to add (> 0) or cut (< 0) on each side.
// NewWidth = Width + Left + Right, NewHeight = Height + Top + Bottom.
// Cell shift: dX = Left + Top, dY = Right + Top. LocalSize shift: dX = Left, dY = Top.
struct ResizeSpec {
	int Left = 0;
	int Right = 0;
	int Top = 0;
	int Bottom = 0;
	std::int32_t FillTile = 0;				// Tile for newly added cells (0 = clear).
	std::int8_t FillHeight = 0;				// Height for newly added cells.
	bool ClearPreview = true;				// Drop stale [Preview]/[PreviewPack] when dimensions or origin change.

	static ResizeSpec To_Size(int old_w, int old_h, int new_w, int new_h, int left = 0, int top = 0) noexcept
	{
		return ResizeSpec{left, new_w - old_w - left, top, new_h - old_h - top};
	}
};

struct DroppedItem {
	std::string Section;
	std::string Key;
	Place OldCell;
	Place NewCell;

	bool operator==(DroppedItem const &) const = default;
};

struct ResizeReport {
	bool Ok = false;
	std::string Error;
	int OldWidth = 0, OldHeight = 0;
	int NewWidth = 0, NewHeight = 0;
	int ShiftX = 0, ShiftY = 0;
	int CutCells = 0;
	int CutOverlays = 0;
	bool LocalSizeClipped = false;
	bool PreviewCleared = false;
	std::vector<DroppedItem> Dropped;		// Entries that fell outside the new map.
};

struct WriteOptions {
	bool ForceIso = false;
	bool ForceOverlay = false;
	bool ForceOverlayData = false;
	bool ForceTubes = false;
	bool ForceHeader = false;

	static WriteOptions All() noexcept { return WriteOptions{true, true, true, true, true}; }
};

struct WriteReport {
	bool HeaderWritten = false;
	bool IsoWritten = false;
	bool OverlayWritten = false;
	bool OverlayDataWritten = false;
	bool TubesWritten = false;
};

// Pure geometry helpers matching MapClass::In_Radar (map.cpp:1309-1319) and MapBounds::Size_Fits (mapbounds.h:42).
bool Size_Fits(int width, int height) noexcept;
bool In_Map(int width, int height, int x, int y) noexcept;
int Overlay_File_Side(int width, int height) noexcept;
Place Adjacent(Place cell, int dir) noexcept;

class Land {
public:
	Land() = default;

	// Reads [Map], [IsoMapPack5], [OverlayPack], [OverlayDataPack] and [Tubes].
	// Returns false with a plain-English error if any header or pack is broken; never reads past a buffer.
	bool Read(MapText::Document const & doc, std::string & error);

	// Creates a fresh blank map of the given size (must satisfy Size_Fits).
	bool Create(int width, int height, std::string_view theater = "TEMPERATE", std::int32_t fill_tile = 0, std::int8_t fill_height = 0);

	// Writes back only the sections whose data really changed (or forced via WriteOptions).
	// Untouched sections keep their bytes verbatim.
	WriteReport Write(MapText::Document & doc, WriteOptions const & opts = {}) const;

	// Resizes this map and shifts every coordinate-bearing section/key in doc accordingly,
	// writing back the resized ground and reporting what fell outside the new map.
	ResizeReport Resize(MapText::Document & doc, ResizeSpec const & spec);

	int Width() const noexcept { return MapSize.Width; }
	int Height() const noexcept { return MapSize.Height; }
	int Extent() const noexcept { return GridExtent; }		// Width + Height; valid coords are 1 .. Extent - 1.
	Rect Size() const noexcept { return MapSize; }
	Rect Local_Size() const noexcept { return LocalSize; }
	std::string const & Theater() const noexcept { return TheaterName; }
	int New_INI_Format() const noexcept { return NewIniFormat; }
	ReadInfo const & Info() const noexcept { return ReadDiag; }

	bool In_Bounds(int x, int y) const noexcept { return In_Map(MapSize.Width, MapSize.Height, x, y); }
	Cell const * Get(int x, int y) const noexcept;
	Cell * Get(int x, int y) noexcept;
	bool Set(int x, int y, Cell const & value, Change * out_change = nullptr);

	void Set_Local_Size(Rect const & rect) noexcept { LocalSize = rect; HasLocalSize = true; }
	void Set_Theater(std::string_view theater) { TheaterName = std::string(theater); HasTheater = true; }

	std::vector<Tube> const & Tubes() const noexcept { return TubeList; }
	std::vector<Tube> & Tubes() noexcept { return TubeList; }
	bool Tube_Fits(Tube const & tube) const noexcept;

	bool Apply(Change const & change);
	static Change Diff(Land const & before, Land const & after);

	Region Copy_Region(Place anchor, std::vector<Place> const & cells) const;
	Region Copy_Rect(int min_x, int min_y, int max_x, int max_y, Place anchor) const;
	PasteReport Paste_Region(Region const & region, Place anchor, int height_offset = 0, PasteOptions const & opts = {});

	// Lists all in-map cells (row-major) that were left out of [IsoMapPack5] (Present == false).
	std::vector<Place> Missing_Cells() const;
	int Cell_Count() const noexcept;						// Total cells inside In_Map: Height * (2 * Width - 1).

	bool Same_Ground(Land const & other) const noexcept;

private:
	struct Digest {
		std::uint64_t A = 0, B = 0;
		bool operator==(Digest const &) const = default;
	};

	struct Baseline {
		bool Valid = false;
		Rect Size;
		Rect LocalSize;
		bool HasLocalSize = false;
		std::string Theater;
		bool HasTheater = false;
		bool HadIso = false;
		bool HadOverlay = false;
		bool HadOverlayData = false;
		bool HadTubes = false;
		Digest Iso;
		Digest Overlay;
		Digest OverlayData;
		Digest Tubes;
	};

	Digest Hash_Iso() const noexcept;
	Digest Hash_Overlay() const noexcept;
	Digest Hash_Overlay_Data() const noexcept;
	Digest Hash_Tubes() const noexcept;
	void Capture_Baseline(bool had_iso, bool had_ov, bool had_ovd, bool had_tubes);

	Rect MapSize;
	Rect LocalSize;
	bool HasLocalSize = false;
	std::string TheaterName = "TEMPERATE";
	bool HasTheater = false;
	int NewIniFormat = 4;
	int GridExtent = 0;
	std::vector<Cell> Cells;
	std::vector<Tube> TubeList;
	ReadInfo ReadDiag;
	Baseline Loaded;
};

}
