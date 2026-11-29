/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The WebVTT subset the cutscene captions use (docs: modernization/docs/accessibility.md).
// Nothing here touches the engine, so a test can link it alone.

#pragma once

#include <cstddef>
#include <string>
#include <vector>

enum CaptionAlignType {
	CAPTION_ALIGN_CENTER,
	CAPTION_ALIGN_START,
	CAPTION_ALIGN_END
};

// One line of a cue. A new speaker in the middle of a cue's text starts a new line.
struct CaptionLineType
{
	std::string Speaker;			// From <v Name>; empty when the cue names nobody.
	std::string Text;
	bool IsSpeakerStart = false;	// The first line of a run by this speaker.
};

struct CaptionCueType
{
	int StartMs = 0;
	int EndMs = 0;
	CaptionAlignType Align = CAPTION_ALIGN_CENTER;
	int LinePercent = -1;			// "line:N%" as the top edge of the text; -1 for the default place.
	std::vector<CaptionLineType> Lines;
};

class CaptionTrackType
{
	public:
		/// <summary>
		/// Replaces the cues with those of a WebVTT file held in memory.
		/// A cue that cannot be read is skipped, and so is any block that is not a cue (NOTE,
		/// STYLE, REGION). The cues end up sorted by start time.
		/// </summary>
		/// <returns>bool; Did the data hold at least one cue?</returns>
		bool Parse(char const * data, size_t size);

		/// <summary>
		/// Finds the cue showing at a time. Where cues overlap, the one that started last wins.
		/// </summary>
		/// <returns>int; An index for operator [], or -1 when no cue is showing.</returns>
		int Find(int ms) const;

		int Count(void) const {return((int)Cues.size());}
		CaptionCueType const & operator [] (int index) const {return(Cues[(size_t)index]);}

	private:
		std::vector<CaptionCueType> Cues;
};
