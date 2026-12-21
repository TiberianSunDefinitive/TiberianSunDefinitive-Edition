/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <string>

class MapPreviewClass;

/*
 * A saved game's thumbnail is the rendered map preview of the battlefield it was saved on,
 * kept beside the save under the same name with a .PRV extension. It is drawn from the map
 * alone, never from the synchronized game state, so taking one cannot disturb a multiplayer
 * match, and it needs no screenshot of the frame, so it costs no stall at 4K.
 *
 * A save without a thumbnail, such as one made before they existed or copied by hand, is
 * still a perfectly good save; the picker simply has no picture to show for it.
 */

/// The file a save's thumbnail is kept in.
std::string Save_Thumbnail_Name(char const * save_file);

/// Renders the loaded map and files its picture beside the save.
bool Save_Thumbnail_Write(char const * save_file);

/// Removes a save's thumbnail along with the save.
void Save_Thumbnail_Delete(char const * save_file);

/// Loads a save's thumbnail into a preview, ready for the picker to draw.
bool Save_Thumbnail_Read(char const * save_file, MapPreviewClass & preview);

/// Reads up to max_bytes of raw OPV1 RGB565 surface bytes as uppercase hex (empty if missing/invalid).
std::string Save_Thumbnail_Read_Hex(char const * save_file, size_t max_bytes = 256);
