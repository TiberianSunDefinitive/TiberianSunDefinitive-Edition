/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Captions over the game's pictures (docs: modernization/docs/accessibility.md). The cutscene
// captions read Captions\<language>\<movie>.vtt beside the program and show the cue for the
// movie's own frame clock. The caption look (size, plate, speaker names) comes from
// AccessOptions and is shared with any other caption source: build a CaptionBlockType from a
// cue and blit it onto a 16-bit surface.
//
// Everything here is presentation. Nothing reads or writes simulation state.

#pragma once

#include "captionvtt.h"
#include "rect.h"

#include <cstdint>
#include <string>
#include <vector>

class Surface;
class VQAClass;

// Text laid out and rendered once, then blended onto a surface as often as needed.
struct CaptionBlockType
{
	struct BandType
	{
		int Top = 0;
		int Bottom = 0;
		int LabelLeft = 0;
		int LabelRight = 0;		// Empty when the line has no speaker label.
		unsigned LabelRgb = 0xECEEF0;
	};

	int Width = 0;
	int Height = 0;
	std::vector<uint8_t> Cover;			// Text coverage, Width x Height.
	std::vector<uint8_t> Halo;			// The coverage grown by a few pixels, for text with no plate.
	std::vector<BandType> Bands;
	std::vector<int8_t> RowBand;		// The band of each row, or -1.

	bool Is_Valid(void) const {return(Width > 0 && Height > 0);}
};

// The Captions folder beside the program, with a trailing backslash.
std::string Caption_Folder(void);

// The text height in pixels for the player's caption size on a screen of this height.
int Caption_Font_Px(int screen_height);

// The height of a block of this many lines at this text height, so a window can make room.
int Caption_Block_Height(int font_px, int lines);

/// <summary>
/// Lays out a cue within a width and renders it. Long lines wrap; a cue that needs more than
/// max_lines first shrinks its text (never below 70 percent), then is cut with an ellipsis.
/// </summary>
/// <returns>bool; Was the block built?</returns>
bool Caption_Block_Build(CaptionBlockType & block, CaptionCueType const & cue, int max_width, int font_px, int max_lines);

// How many lines the cue wraps to within the width at this text height, before any shrinking.
int Caption_Cue_Line_Count(CaptionCueType const & cue, int max_width, int font_px);

/// <summary>
/// Blends a block onto a 16-bit surface with its top left at x, y. The plate is the player's
/// background setting unless plate_percent says otherwise (-1 takes the setting); a plate of
/// 100 does not read the picture under it, so it is the one to use over a key colour.
/// </summary>
void Caption_Block_Blit(Surface & surface, CaptionBlockType const & block, int x, int y, int plate_percent = -1);

// Follows one movie's clock. Keep one per place the captions are drawn.
struct CaptionFollowType
{
	std::string Name;
	CaptionTrackType const * Track = nullptr;
	int Cue = -2;

	void Reset(void);
};

/// <summary>
/// Finds the caption file for a movie, when cutscene captions are on and the file exists.
/// </summary>
/// <param name="movie_name">The name the movie was opened with, with or without folder and extension.</param>
CaptionTrackType const * Caption_Track_For_Movie(char const * movie_name);

/// <summary>
/// Moves a follower to the cue showing at the movie's current frame.
/// </summary>
/// <returns>bool; Did the cue change since the last call?</returns>
bool Caption_Follow(CaptionFollowType & follow, VQAClass const & vqa);

// The movie's clock in milliseconds, from its frame number and the frame rate in its header.
int Caption_Movie_Ms(VQAClass const & vqa);

// Draws the cue of a full-screen movie in the lower part of the picture's area.
void Caption_Movie_Draw(Surface & surface, Rect const & area, VQAClass const & vqa);

// Builds a premultiplied RGBA8 overlay for the current cue of a full-screen GPU movie.
// Returns true while a caption is active; out_changed is true only when pixels or placement changed.
bool Caption_Movie_Overlay(Rect const & area, VQAClass const & vqa, int screen_height, Rect & out_rect, std::vector<uint8_t> & out_rgba, bool & out_changed);
void Caption_Movie_Reset_Overlay(void);

// The movie in the radar pane of the classic interface: the cue is kept here and drawn as a
// strip over the battlefield by Caption_Classic_Draw.
void Caption_Radar_Update(VQAClass const & vqa);
void Caption_Radar_End(void);
void Caption_Classic_Draw(void);
