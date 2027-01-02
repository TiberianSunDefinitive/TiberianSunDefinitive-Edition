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

/* $Header: /CounterStrike/OVERLAY.CPP 1     3/03/97 10:25a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : OVERLAY.CPP                                                  *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : May 17, 1994                                                 *
 *                                                                                             *
 *                  Last Update : July 24, 1995 [JLB]                                          *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   OverlayClass::Read_INI -- Reads the overlay data from an INI file.                        *
 *   OverlayClass::Init -- Resets the overlay object system.                                   *
 *   OverlayClass::Mark -- Marks the overlay down on the map.                                  *
 *   OverlayClass::OverlayClass -- Overlay object constructor.                                 *
 *   OverlayClass::delete -- Returns a overlay object to the pool.                             *
 *   OverlayClass::new -- Allocates a overlay object from pool                                 *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#define INCLUDE_COM
#include "always.h"

#include "overlay.h"

#include "_map.h"
#include "_rect.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "_theater.h"
#include "anim.h"
#include "bsurface.h"
#include "building.h"
#include "ccini.h"
#include "cell.h"
#include "dbgprint.h"
#include "draw.h"
#include "globals.h"
#include "gpumesh.h"
#include "house.h"
#include "ini.h"
#include "inline.h"
#include "lcwpipe.h"
#include "lcwstraw.h"
#include "lightcon.h"
#include "overtype.h"
#include "overlaypack.h"
#include "rulegate.h"
#include <string>
#include <vector>
#include "rules.h"
#include "savestream.h"
#include "scenario.h"
#include "scheme.h"
#include "session.h"
#include "shpmeta.h"
#include "surface.h"
#include "tactical.h"
#include "tiberium.h"
#include "tracker.h"
#include "tube.h"
#include "vector.h"
#include "vein.h"
#include "wallsight.h"
#include "xpipe.h"
#include "xstraw.h"

#include "overlay.hh"
#include "ramp.hh"

#include <algorithm>


char const * const OverlayClass::INI_NAME = "OVERLAY";

HousesType OverlayClass::ToOwn = HOUSE_NONE;


/***********************************************************************************************
 * OverlayClass::OverlayClass -- Overlay object constructor.                                   *
 *                                                                                             *
 *    This is the constructor for a overlay object.                                            *
 *                                                                                             *
 * INPUT:   type  -- The overlay object this is to become.                                     *
 *                                                                                             *
 *          pos   -- The position on the map to place the object.                              *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/17/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
OverlayClass::OverlayClass(OverlayTypeClass const * ttype, Cell const & pos, HousesType house) :
	Class((OverlayTypeClass *)ttype)
{
	assert(Class != NULL);

	Create_ID();

	Overlays.Add(this);

	if (pos != CELL_NONE) {
		ToOwn = house;
		bool const placed = Unlimbo(Coord(pos));
		ToOwn = HOUSE_NONE;

		// Mark deletes the overlay on its own failures; this covers a refusal before Mark runs.
		if (!placed && IsActive) {
			Delete_Me();
		}
	}
}


/// <summary>
/// Removes the overlay from the game.
/// This routine detaches the overlay from anything that might still be referring to it
/// and then lifts it off the map.
/// </summary>
OverlayClass::~OverlayClass(void)
{
	Detach_This_From_All(this, true);
	Overlays.Delete(this);

	if (GameActive) {
		OverlayClass::Limbo();
	}
	Class = NULL;
}


/***********************************************************************************************
 * OverlayClass::Mark -- Marks the overlay down on the map.                                    *
 *                                                                                             *
 *    This routine will place the overlay onto the map. The overlay object is deleted by this  *
 *    operation. The map is updated to reflect the presence of the overlay.                    *
 *                                                                                             *
 * INPUT:   mark  -- The type of marking to perform. Only MARK_DOWN is supported.              *
 *                                                                                             *
 * OUTPUT:  bool; Was the overlay successfully marked? Failure occurs if it is not being       *
 *                marked down.                                                                 *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/24/1994 JLB : Created.                                                                 *
 *   12/23/1994 JLB : Checks low level legality before proceeding.                             *
 *=============================================================================================*/
bool OverlayClass::Mark(MarkType mark)
{
	int i;

	if (BASECLASS::Mark(mark)) {
		if (mark == MARK_DOWN || mark == MARK_DOWN_FORCED) {
			Cell cell = PositionCell;
			CellClass * cellptr = &Map[cell];

			OverlayType type = Class->HeapID;

			if (cellptr->Ramp > RAMP_STEEP_SW && type != OVERLAY_VEINHOLE_DUMMY && !Class->IsWall) {
				IsDown = false;
				IsInLimbo = true;
				Delete_Me();
				return(false);
			}

			if (type == OVERLAY_BRIDGE1 || type == OVERLAY_BRIDGE2) {
				if (type == OVERLAY_BRIDGE1) {
					cellptr->Set_Under_Bridge(FACING_N);
				} else {
					cellptr->Set_Under_Bridge(FACING_W);
				}
			}

			if (Overlay_Is_Narrow_High_Bridge(type)) {
				cellptr->Set_Under_Bridge(High_Bridge_Facing(type), true, High_Bridge_Lanes(type));
			}

			if (type == OVERLAY_RAIL_BRIDGE1 || type == OVERLAY_RAIL_BRIDGE2) {
				if (type == OVERLAY_RAIL_BRIDGE1) {
					cellptr->Set_Under_Rail_Bridge(FACING_N);
				} else {
					cellptr->Set_Under_Rail_Bridge(FACING_W);
				}
			} else if (Overlay_Is_Elevated_Rail(type)) {
				cellptr->Overlay = Class->HeapID;
				cellptr->Set_Elevated_Rail(true);
				WallSight::Sync_Cell(cellptr->CellID);
			}

			if (type == OVERLAY_VEINHOLE) {
				if (VeinholeMonsterClass::Can_Monster_Go_Here(cellptr->CellID)) {
					for (int face = 0; face < FACING_COUNT; face++) {
						CellClass *adj = &cellptr->Adjacent_Cell(FacingType(face));
						adj->Overlay = OVERLAY_VEINHOLE_DUMMY;
						adj->OverlayData = 0;
					}
					cellptr->Overlay = OVERLAY_VEINHOLE;
					cellptr->OverlayData = 0;
					WallSight::Sync_Cell(cellptr->CellID);
					new VeinholeMonsterClass(cellptr->CellID);
				}
			} else if (type == OVERLAY_VEINS && ScenarioInit == 0) {
				cellptr->Place_Veins();
			} else if (Class->Land == LAND_RAILROAD && !Overlay_Is_Elevated_Rail(type)) {
				cellptr->Overlay = Class->HeapID;
				cellptr->OverlayData = 0;
				WallSight::Sync_Cell(cellptr->CellID);
			}

			/*
			**	Walls have special logic when they are marked down.
			*/
			else if (Class->IsWall) {
				if (cellptr->Is_Clear_To_Build()) {
					cellptr->Remove_Ground_Cover();
					cellptr->Overlay = Class->HeapID;
					cellptr->OverlayData = 0;
					cellptr->Wall_Update(true);
					if (!ScenarioInit) {
						Map.Update_Cell_Zone_Constructively(cellptr->CellID);
						Map.Update_Cell_Subzones(cellptr->CellID);
					}

					/*
					**	Flag ownership of the cell if the 'global' ownership flag indicates that this
					**	is necessary for the overlay.
					*/
					if (ToOwn != HOUSE_NONE) {
						cellptr->Owner = Map.PendingHouse;
					}

					for (int face = 0; face < FACING_COUNT; face++) {
						cellptr->Adjacent_Cell(FacingType(face)).AdjacentObjectCount++;
					}
				} else {
					Delete_Me();
					return(false);
				}
			}
			else if (Low_Bridge_End_Index(Class->HeapID) != 0)
			{
				LowBridgeFamily const family = Low_Bridge_Family(Class->HeapID);
				bool const is_wide = (family == LowBridgeFamily::Wide);
				int const index = Low_Bridge_End_Index(Class->HeapID) - 1;
				int const width = Low_Bridge_Family_Width(family);

				static Cell const _wide_offset[4] = {Cell(0, -1), Cell(0, -1), Cell(-1, 0), Cell(-1, 0)};
				static FacingType const _type_to_direction[4] = {FACING_S, FACING_S, FACING_E, FACING_E};
				static int const _end_piece_idx[4] = {19, 21, 23, 25};
				static FacingType const _type_to_join_direction[4] = {FACING_W, FACING_E, FACING_S, FACING_N};
				static Cell const _offset_fixup[2][3] = {
					{Cell(-1, 0), Cell(0, 0), Cell(1, 0)},
					{Cell(0, -1), Cell(0, 0), Cell(0, 1)}
				};
				static int const _fixup_base_idx[2] = {10, 1};
				static int const _direction_to_end_idx[4] = {23, 19, 25, 21};

				Cell start_cell = is_wide ? (cell + _wide_offset[index]) : cell;
				Cell work_cell = start_cell;
				FacingType direction = _type_to_direction[index];
				bool clear = true;

				for (i = 0; i < width; i++) {
					if (Map[work_cell].Overlay != OVERLAY_NONE) {
						clear = false;
					}
					work_cell = Adjacent_Cell(work_cell, direction);
				}

				work_cell = start_cell;
				if (clear) {
					OverlayType const end_type = Low_Bridge_Piece_Overlay(family, _end_piece_idx[index]);
					for (i = 0; i < width; i++) {
						CellClass *cptr = &Map[work_cell];
						cptr->Overlay = end_type;
						cptr->OverlayData = i;
						cptr->Recalc_Attributes();
						work_cell = Adjacent_Cell(work_cell, direction);
					}
					FacingType join_direction = _type_to_join_direction[index];
					work_cell = Adjacent_Cell(cell, join_direction);
					bool found_end = false;
					OverlayType end_overlay = Low_Bridge_Piece_Overlay(family, _direction_to_end_idx[join_direction/2]);
					int const match_data = is_wide ? 1 : 0;

					while (Map.In_Radar(work_cell) && !found_end) {
						CellClass &check_cell_class = Map[work_cell];
						if (check_cell_class.Overlay == end_overlay && check_cell_class.OverlayData == match_data) {
							found_end = true;
						} else {
							work_cell = Adjacent_Cell(work_cell, join_direction);
						}
					}
					if (found_end) {
						FacingType fixup_direction = Facing_Add(FACING_180, join_direction);
						work_cell = Adjacent_Cell(work_cell, fixup_direction);
						int length = std::max(abs(work_cell.X - start_cell.X), abs(work_cell.Y - start_cell.Y));
						int const axis = (fixup_direction % 4) / 2;
						OverlayType const fixup_base = Low_Bridge_Piece_Overlay(family, _fixup_base_idx[axis]);
						int const fix_start = is_wide ? 0 : 1;
						for (i = 0; i < length; i++) {
							for (int j = 0; j < width; j++) {
								CellClass *cptr = &Map[work_cell + _offset_fixup[axis][fix_start + j]];
								cptr->Overlay = OverlayType(fixup_base + (Scen->RandomNumber() & 0x03));
								cptr->OverlayData = j;
								cptr->Recalc_Attributes();
							}
							work_cell = Adjacent_Cell(work_cell, fixup_direction);
						}
					}
				}
			}
			else
			{
				bool placed = false;
				bool clear;
				if (!ScenarioInit) {
					if (Class == Rule->CrateImg || Class == Rule->WoodCrateImg) {
						clear = cellptr->Is_Clear_To_Move(SPEED_TRACK, false, false);
					} else {
						if (Overlay_Is_High_Deck(Class->HeapID)) {
							clear = true;
						} else {
							if (Class->IsTiberium) {
								clear = cellptr->Is_Clear_To_Move(SPEED_TRACK, true, true);
								if (cellptr->Ramp > RAMP_STEEP_SW) clear = false;
							} else {
								clear = cellptr->Is_Clear_To_Move(SPEED_TRACK, true, true);
							}
						}
					}
				} else {
					clear = true;
				}

				if ((ScenarioInit || cellptr->Overlay == OVERLAY_NONE || !OverlayTypes[cellptr->Overlay]->IsOverrides) && clear) {
					placed = true;
					cellptr->Overlay = Class->HeapID;
					WallSight::Sync_Cell(cellptr->CellID);
					if (!Overlay_Is_High_Deck(type)) {
						cellptr->OverlayData = 0;
					}

					if (Class->Land == LAND_TIBERIUM) {
						cellptr->OverlayData = 1;
						cellptr->Tiberium_Adjust();
					}
				}

				if (placed && Class->CellAnim != NULL) {
					Coord coord = Get_Coord();
					coord.Z = Map.Get_Height_GL(Get_Coord());
					AnimClass * aptr = new AnimClass(Class->CellAnim, coord + Coord(3 * CELL_LEPTON_W / 2, 3 * CELL_LEPTON_H / 2, 0));

					TiberiumType tibtype = cellptr->Tiberium_Type_Here();
					if (tibtype != TIBERIUM_NONE) {
						TiberiumClass *tiberium = Tiberiums[tibtype];
						if (tiberium != NULL) {
							aptr->AlternativeDrawer = ColorSchemes[tiberium->Color]->Converter;
							aptr->AlternativeBrightness = cellptr->TileBrightness;
						}
					}
				}

				if (!placed) {
					IsDown = false;
					IsInLimbo = true;
					Delete_Me();
					return(false);
				}
			}

			/*
			**	*****  Is this really needed?
			*/
			cellptr->Recalc_Attributes();

			/*
			**	Remove the overlay and make sure the system thinks it was never placed down!
			*/
			IsDown = false;
			IsInLimbo = true;

			Delete_Me();
			return(true);
		}
	}
	return(false);
}


/***********************************************************************************************
 * OverlayClass::Read_INI -- Reads the overlay data from an INI file.                          *
 *                                                                                             *
 *    This routine is used to load a scenario's overlay data. The overlay objects are read     *
 *    from the INI file and then created on the map.                                           *
 *                                                                                             *
 * INPUT:   buffer   -- Pointer to the INI file staging buffer.                                *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Requires that all the buildings be placed first, so the scan for assigning wall *
 *             ownership to the nearest building will work.                                    *
 * HISTORY:                                                                                    *
 *   09/01/1994 JLB : Created.                                                                 *
 *   07/24/1995 JLB : Specifically forbid manual crates in multiplayer scenarios.              *
 *=============================================================================================*/
void OverlayClass::Read_INI(CCINIClass const & ini)
{
	if (NewINIFormat > 1) {
		int const side = OverlayPack::File_Side(Map.PlayRect.Width, Map.PlayRect.Height);
		size_t const cell_count = static_cast<size_t>(side) * static_cast<size_t>(side);
		bool const extended = OverlayPack::Is_Extended_Format(NewINIFormat);
		std::vector<unsigned char> scratch(OverlayPack::Required_Scratch_Bytes(cell_count, NewINIFormat), 0);

		int len = ini.Get_UUBlock("OverlayPack", scratch.data(), static_cast<int>(scratch.size()));

		if (len > 0) {
			BufferStraw bpipe(scratch.data(), len);
			LCWStraw uncomp(LCWStraw::DECOMPRESS);
			uncomp.Get_From(&bpipe);

			bool truncated = false;
			int invalid_count = 0;
			for (int y = 0; y < side && !truncated; y++) {
				for (int x = 0; x < side; x++) {
					Cell cell(x, y);
					int classid = OVERLAY_NONE;
					bool invalid = false;

					if (extended) {
						uint8_t raw[2] = {OverlayPack::EMPTY_BYTE, OverlayPack::EMPTY_BYTE};
						if (uncomp.Get(raw, sizeof(raw)) != static_cast<int>(sizeof(raw))) {
							truncated = true;
							break;
						}
						classid = OverlayPack::Decode_Cell_16(raw, OverlayTypes.Count(), invalid);
					} else {
						uint8_t raw = OverlayPack::EMPTY_BYTE;
						if (uncomp.Get(&raw, 1) != 1) {
							truncated = true;
							break;
						}
						classid = OverlayPack::Decode_Cell_8(raw, OverlayTypes.Count(), invalid);
					}

					if (invalid) {
						invalid_count++;
						continue;
					}

					bool has_overlay_visual = (classid != OVERLAY_NONE && OverlayTypes[classid] != NULL
						&& (OverlayTypes[classid]->Get_Image_Data() != NULL || OverlayTypes[classid]->CellAnim));
					if (!has_overlay_visual && classid != OVERLAY_NONE && OverlayTypes[classid] != NULL) {
						OverlayTypeClass const * const ot = OverlayTypes[classid];
						bool const covered_3d = Overlay_Is_High_Deck(OverlayType(classid))
							|| Overlay_Is_Any_Low_Bridge(OverlayType(classid))
							|| Overlay_Is_Narrow_High_Bridge(OverlayType(classid))
							|| Overlay_Is_Truss(OverlayType(classid))
							|| ot->IsWall || ot->IsCrate || ot->IsTiberium
							|| Overlay_Is_Loose(OverlayType(classid));
						if (covered_3d) {
							has_overlay_visual = true;
						} else if (Scen != NULL) {
							char meta_name[MAX_PATH] = {};
							char meta_fallback[MAX_PATH] = {};
							if (ot->IsTheater) {
								_makepath(meta_name, NULL, NULL, ot->Graphic_Name(), Theater_Art_Suffix(ot->Graphic_Name(), Scen->Theater));
								_makepath(meta_fallback, NULL, NULL, ot->Graphic_Name(), Theater_Art_Suffix(ot->Graphic_Name(), THEATER_TEMPERATE));
							} else {
								_makepath(meta_name, NULL, NULL, ot->Graphic_Name(), ".SHP");
							}
							has_overlay_visual = (ShpMeta::Find_Loaded(meta_name, meta_fallback) != nullptr);
						}
					}
					if (has_overlay_visual) {
						if (Session.Type == GAME_NORMAL || !OverlayTypes[classid]->IsCrate || (RuleGate::Map_Crates_Kept() && Rule->MapCratesKept)) {
							if (Map.In_Radar(cell)) {
								unsigned char old_overlay_data = (&Map[cell])->OverlayData;
								new OverlayClass(OverlayTypes[classid], cell);

								if (Overlay_Is_High_Deck(OverlayType(classid))) {
									(&Map[cell])->OverlayData = old_overlay_data;
								}
							}
						}
					}
				}
			}
			if (truncated) {
				DebugString("OverlayClass::Read_INI: OverlayPack stream truncated (format %d).\n", NewINIFormat);
			}
			if (invalid_count > 0) {
				DebugString("OverlayClass::Read_INI: skipped %d out-of-range overlay entries.\n", invalid_count);
			}
		}

		std::fill(scratch.begin(), scratch.end(), static_cast<unsigned char>(0));
		len = ini.Get_UUBlock("OverlayDataPack", scratch.data(), static_cast<int>(scratch.size()));

		if (len > 0) {
			BufferStraw databpipe(scratch.data(), len);
			LCWStraw datauncomp(LCWStraw::DECOMPRESS);
			datauncomp.Get_From(&databpipe);

			bool truncated = false;
			for (int y = 0; y < side && !truncated; y++) {
				for (int x = 0; x < side; x++) {
					Cell cell(x, y);
					unsigned char overlay_data = 0;
					if (datauncomp.Get(&overlay_data, 1) != 1) {
						truncated = true;
						break;
					}

					if (Map.In_Radar(cell)) {
						CellClass *cellptr = &Map[cell];
						cellptr->OverlayData = overlay_data;
					}
				}
			}
			if (truncated) {
				DebugString("OverlayClass::Read_INI: OverlayDataPack stream truncated.\n");
			}
		}
	}
	Process_Deferred_Deletion();
}


/// <summary>
/// Stores the map's overlay layer into the INI database.
/// This routine is used when a scenario is saved. The overlay and overlay data of every
/// cell are compressed into the OverlayPack and OverlayDataPack sections, replacing
/// whatever the database held before.
/// </summary>
void OverlayClass::Write_INI(CCINIClass & ini)
{
	/*
	**	First, clear out all existing overlay data from the ini file.
	*/
	ini.Clear(INI_NAME);
	ini.Clear("OverlayPack");

	int const side = OverlayPack::File_Side(Map.PlayRect.Width, Map.PlayRect.Height);
	int max_overlay_id = -1;
	for (int y = 0; y < side; y++) {
		for (int x = 0; x < side; x++) {
			int const ov = static_cast<int>(Map[Cell(x, y)].Overlay);
			if (ov > max_overlay_id) {
				max_overlay_id = ov;
			}
		}
	}
	int const write_format = OverlayPack::Choose_Write_Format(NewINIFormat, max_overlay_id);
	bool const extended = OverlayPack::Is_Extended_Format(write_format);
	size_t const cell_count = static_cast<size_t>(side) * static_cast<size_t>(side);
	std::vector<unsigned char> outbuf(OverlayPack::Required_Scratch_Bytes(cell_count, write_format), 0);

	BufferPipe bpipe(outbuf.data(), static_cast<int>(outbuf.size()));
	LCWPipe comppipe(LCWPipe::COMPRESS);

	comppipe.Put_To(&bpipe);

	int total = 0;
	int y;
	for (y = 0; y < side; y++) {
		for (int x = 0; x < side; x++) {
			int const ov = static_cast<int>(Map[Cell(x, y)].Overlay);
			if (extended) {
				uint8_t raw[2];
				OverlayPack::Encode_Cell_16(ov, raw);
				total += comppipe.Put(raw, sizeof(raw));
			} else {
				uint8_t raw = OverlayPack::Encode_Cell_8(ov);
				total += comppipe.Put(&raw, 1);
			}
		}
	}
	if (total) {
		ini.Put_UUBlock("OverlayPack", outbuf.data(), total);
	}

	ini.Clear("OverlayDataPack");

	std::fill(outbuf.begin(), outbuf.end(), static_cast<unsigned char>(0));
	BufferPipe databpipe(outbuf.data(), static_cast<int>(outbuf.size()));
	LCWPipe datacomppipe(LCWPipe::COMPRESS);

	datacomppipe.Put_To(&databpipe);

	total = 0;
	for (y = 0; y < side; y++) {
		for (int x = 0; x < side; x++) {
			total += datacomppipe.Put(&(char&)(Map[Cell(x, y)].OverlayData), sizeof(char));
		}
	}
	if (total) {
		ini.Put_UUBlock("OverlayDataPack", outbuf.data(), total);
	}

}


/// <summary>
/// Lists the members this overlay carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void OverlayClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(Class);
}


/// <summary>
/// Draws this overlay onto the tactical map.
/// This routine handles the three flavors of overlay separately. Tiberium is drawn with
/// the color scheme of the tiberium it belongs to, veins with the player's own scheme,
/// and every other overlay with the drawer of the cell it occupies.
/// </summary>
/// <param name="point">The pixel location to draw the overlay at.</param>
/// <param name="cliprect">The clipping rectangle to draw within.</param>
void OverlayClass::Editor_Draw_It(Point2D const & point, Rect const & cliprect) const
{
	ShapeSet const * shapefile = (ShapeSet const *)Class->Get_Image_Data();
	int yadjust = TacticalMap->Z_Lepton_To_Pixel(Map.Get_Height_GL(Get_Coord()));

	Point2D drawpoint = point + Overlay_Draw_Offset(OverlayType(OverlayTypes.ID(Class)));
	drawpoint.Y += TacticalRect.Y;

	if (Class->IsTiberium) {
		TiberiumClass const * tib = Tiberiums[Which_Tiberium_Type(OverlayType(OverlayTypes.ID(Class)))];
		ColorScheme const * scheme = ColorSchemes[tib->Color];
		int variety = 0;
		shapefile = (ShapeSet const *)OverlayTypes[tib->Overlay->HeapID + variety]->Get_Image_Data();
		if (!shapefile && Class->CellAnim) {
			shapefile = (ShapeSet const *)Class->CellAnim->Get_Image_Data();
		}
		Draw_Shape(*LogicalSurface, *(ConvertClass *)scheme->Converter, shapefile, 0, drawpoint, cliprect, (ShapeFlags_Type)(SHAPE_CENTER|SHAPE_WIN_REL|SHAPE_ALPHA), NULL, -2-yadjust, ZGRAD_GROUND);
	} else if (Class->IsVeins) {
		if (Class->HeapID == OVERLAY_VEINHOLE) {
			drawpoint.Y -= 38;
		}
		Draw_Shape(*LogicalSurface, *ColorSchemes[PlayerPtr->Scheme]->Converter, shapefile, 0, drawpoint, cliprect, (ShapeFlags_Type)(SHAPE_CENTER|SHAPE_WIN_REL|SHAPE_ALPHA), NULL, -2-yadjust, ZGRAD_GROUND, Map[Get_Coord()].TileBrightness);
	} else {
		CellClass *cellptr = NULL;
		if (Map.In_Radar(Get_Coord().As_Cell())) {
			cellptr = &Map[Get_Coord()];
		} else if (Map.In_Radar(TacticalMap->Pixel_To_Cell(drawpoint))) {
			cellptr = &Map[TacticalMap->Pixel_To_Cell(drawpoint)];
		} else {
			cellptr = &Map[Cell(1, Map.PlayRect.Width)];
		}
		Draw_Shape(*LogicalSurface, *(ConvertClass *)(cellptr->Drawer), shapefile, 0, drawpoint, cliprect, (ShapeFlags_Type)(SHAPE_CENTER|SHAPE_WIN_REL|SHAPE_ALPHA), NULL, -2-yadjust, ZGRAD_GROUND, cellptr->TileBrightness);
	}
}


/// <summary>
/// Fetches the drawing offset that an overlay requires.
/// Not every overlay sits centered on its cell the way the generic draw code assumes.
/// This routine is used to nudge those overlays into place before their shape is drawn.
/// </summary>
/// <param name="overlay">The overlay type to fetch the offset for.</param>
/// <returns>Returns with the pixel offset to add to the overlay's draw point.</returns>
Point2D Overlay_Draw_Offset(OverlayType overlay)
{
	OverlayTypeClass const & otype = *OverlayTypes[overlay];
	Point2D offset(0, 0);

	if (otype.IsTiberium || otype.IsWall || otype.HeapID == OVERLAY_VEINS || otype.HeapID == OVERLAY_VEINHOLE_DUMMY || otype.IsCrate) {
		offset.Y -= 12;
	}
	if (otype.Land == LAND_RAILROAD) {
		offset.Y -= 1;
	}
	if (overlay == OVERLAY_VEINS || overlay == OVERLAY_VEINHOLE_DUMMY) {
		offset.Y -= 1;
	}

	return(offset);
}


/// <summary>
/// Finds the model a loose prop or a loose rock is drawn from.
/// A prop is the same thing in every theater, so its model may only have a winter version (NAME_W). A rock is not: each
/// theater has a stone of another shape in another place, so its model belongs to the theater the picture comes from,
/// NAME for TEM, NAME_W for SNO and NAME_SUF for any other, and a theater without one keeps the picture.
/// </summary>
/// <param name="overlay">The prop or rock.</param>
/// <param name="winter">Is the winter version of a prop wanted, if there is one?</param>
/// <param name="name">Receives the model's name.</param>
/// <param name="size">The room in name.</param>
/// <returns>Is there such a model?</returns>
bool Overlay_Model_Name(OverlayType overlay, bool winter, char * name, int size)
{
	char const * const stem = OverlayTypes[overlay]->Name();

	if (Overlay_Is_Loose_Rock(overlay)) {
		if (Scen == NULL || Scen->Theater < THEATER_FIRST || Scen->Theater >= THEATER_COUNT) {
			return(false);
		}

		// The lookup may ask the disk whether a file is there, and this runs for every rock in every picture.
		static TheaterType _theater = THEATER_NONE;
		static char const * _suffix[OVERLAY_CLEAR_ROCK_05 - OVERLAY_SAND_ROCK_01 + 1];
		static std::string _graphic[ARRAY_SIZE(_suffix)];
		if (_theater != Scen->Theater) {
			_theater = Scen->Theater;
			for (auto & entry : _suffix) entry = nullptr;
		}
		int const index = overlay - OVERLAY_SAND_ROCK_01;
		char const * const graphic = OverlayTypes[overlay]->Graphic_Name();
		if (!_suffix[index] || _graphic[index] != graphic) {
			_graphic[index] = graphic;
			_suffix[index] = Theater_Art_Suffix(graphic, _theater);
		}
		char const * const suffix = _suffix[index];
		if (stricmp(suffix, Theaters[THEATER_TEMPERATE].Suffix) == 0) {
			snprintf(name, size, "%s", stem);
		} else {
			snprintf(name, size, "%s_%s", stem, stricmp(suffix, Theaters[THEATER_SNOW].Suffix) == 0 ? "W" : suffix);
		}
		return(GpuMesh_Has_Model(name));
	}

	if (winter) {
		snprintf(name, size, "%s_W", stem);
		if (GpuMesh_Has_Model(name)) {
			return(true);
		}
	}
	snprintf(name, size, "%s", stem);
	return(GpuMesh_Has_Model(name));
}


/// <summary>
/// Determines which tiberium an overlay belongs to.
/// Each tiberium claims a block of overlay types for its growth and ramp stages. Use
/// this routine to get back from one of those overlays to the tiberium that owns it.
/// </summary>
/// <param name="overlay">The overlay type to identify.</param>
/// <returns>Returns with the tiberium type that owns the overlay. If the overlay is not
/// tiberium at all, then TIBERIUM_NONE is returned.</returns>
TiberiumType Which_Tiberium_Type(OverlayType overlay)
{
	if (overlay != OVERLAY_NONE) {
		OverlayTypeClass const * otype = OverlayTypes[overlay];
		if (otype->IsTiberium) {
			for (int index = 0; index < Tiberiums.Count(); index++) {
				TiberiumClass const * tiberium = Tiberiums[index];
				if (tiberium == NULL || tiberium->Overlay == NULL) {
					continue;
				}

				if (overlay >= tiberium->Overlay->HeapID && overlay < tiberium->Overlay->HeapID + tiberium->Variety) {
					return(TiberiumType(tiberium->HeapID));
				}

				if (overlay >= tiberium->Overlay->HeapID + tiberium->Variety && overlay < tiberium->Overlay->HeapID + tiberium->Variety+tiberium->RampVariety) {
					return(tiberium->HeapID);
				}
			}

			DebugString("Overlay %s not really tiberium\n", (char const *)otype->GivenName);
			return(TIBERIUM_RIPARIUS);
		}
	}
	return(TIBERIUM_NONE);
}


/// <summary>
/// Fetches the type class of this overlay.
/// </summary>
/// <returns>Returns with a pointer to the type class this overlay was made from.</returns>
ObjectTypeClass const * OverlayClass::Class_Of(void) const
{
	return(Class);
}


/// <summary>
/// Repairs the vein overlay after a scenario has been loaded.
/// This routine is called once the map cells are in place. The saved veins are
/// stripped back to bare ground and the solid ones are then placed again, so that the
/// vein network ends up consistent with the terrain it grew over.
/// </summary>
void OverlayClass::Post_Read_Vein_Fixups(void)
{
	int index;
	Map.Reset_Iterator();
	CellClass *cellptr = Map.Iterate();

	DynamicVectorClass<CellClass *> solid_vein_cells;
	solid_vein_cells.Set_Growth_Step(1000);

	while (cellptr) {
		if (cellptr->Overlay == OVERLAY_VEINS) {
			if (cellptr->OverlayData >= OVERLAYDATA_FIRST_SOLID_VEIN) {
				solid_vein_cells.Add(cellptr);
			}
			cellptr->Overlay = OVERLAY_NONE;
			cellptr->OverlayData = 0;
		}
		cellptr = Map.Iterate();
	}

	for (index = solid_vein_cells.Count() - 1; index >= 0; index--) {
		CellClass *tmp = solid_vein_cells[index];
		if (tmp->Can_Place_Veins()) {
			tmp->Place_Veins();
		}
	}
}
