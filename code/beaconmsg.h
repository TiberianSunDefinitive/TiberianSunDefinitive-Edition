/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cctype>
#include <cstring>

// The ready-made messages of the beacon wheel (hud.cpp) and the glyph each one carries, on the wheel and on a beacon's
// name plate (beacon.cpp). The words travel as an ordinary beacon label (BEACON_TEXT), so a label that reads as one of
// the messages gets its glyph wherever it is drawn: on an ally's machine, in a recording and after a load. No engine
// includes: the tables are checked by tests/beaconedit.
namespace BeaconMessage
{
	enum KindType
	{
		KIND_MESSAGE,		// Labels the beacon with Words.
		KIND_TYPE,			// Type... : the label line, for words of one's own.
		KIND_REMOVE			// Remove the beacon; Cancel (nothing placed) while it is being placed.
	};

	struct MessageType
	{
		char const * Tag;	// The short name on the wedge.
		char const * Words;	// The label sent (KIND_MESSAGE), at most 15 characters so that it is one BEACON_TEXT piece.
		KindType Kind;
	};

	int const COUNT = 10;		// Ten wedges of 36 degrees, the first centred on the top, clockwise.
	int const TYPE = 8;			// The wedge of Type...
	int const REMOVE = 9;		// The wedge of Remove / Cancel.

	inline MessageType const & Message(int index)
	{
		static MessageType const table[COUNT] = {
			{"Attack", "Attack here", KIND_MESSAGE},
			{"Defend", "Defend here", KIND_MESSAGE},
			{"Regroup", "Regroup here", KIND_MESSAGE},
			{"Need help", "Need help here", KIND_MESSAGE},
			{"Enemy", "Enemy spotted", KIND_MESSAGE},
			{"Build here", "Build here", KIND_MESSAGE},
			{"Scout", "Scout here", KIND_MESSAGE},
			{"Danger", "Danger", KIND_MESSAGE},
			{"Type...", "", KIND_TYPE},
			{"Remove", "", KIND_REMOVE},
		};
		return(table[(index >= 0 && index < COUNT) ? index : 0]);
	}

	// The message a label reads as: a whole match, case ignored, spaces at either end ignored. -1 for none.
	inline int Index_Of(char const * label)
	{
		if (label == nullptr) {
			return(-1);
		}
		while (*label == ' ') {
			label++;
		}
		size_t length = std::strlen(label);
		while (length > 0 && label[length - 1] == ' ') {
			length--;
		}
		if (length == 0) {
			return(-1);
		}
		for (int index = 0; index < COUNT; index++) {
			MessageType const & message = Message(index);
			if (message.Kind != KIND_MESSAGE || std::strlen(message.Words) != length) {
				continue;
			}
			bool same = true;
			for (size_t at = 0; at < length && same; at++) {
				same = std::tolower((unsigned char)label[at]) == std::tolower((unsigned char)message.Words[at]);
			}
			if (same) {
				return(index);
			}
		}
		return(-1);
	}

	// A glyph is drawn from strokes in a box of 20 units centred on (0, 0), y down: lines and circles. The shapes are
	// those of the approved concept (docs/_triage/concept-wheel-3201.html).
	struct StrokeType
	{
		char Kind;		// 'L': a line from (A, B) to (C, D); 'C': a circle centred on (A, B) with radius C.
		float A;
		float B;
		float C;
		float D;
	};

	struct GlyphType
	{
		StrokeType const * Strokes;
		int Count;
	};

	inline GlyphType Glyph(int index)
	{
		static StrokeType const attack[] = {
			{'C', 0.0f, 0.0f, 6.0f, 0.0f},
			{'L', 0.0f, -10.0f, 0.0f, -4.0f}, {'L', 0.0f, 4.0f, 0.0f, 10.0f},
			{'L', -10.0f, 0.0f, -4.0f, 0.0f}, {'L', 4.0f, 0.0f, 10.0f, 0.0f},
		};
		static StrokeType const defend[] = {
			{'L', 0.0f, -9.0f, 7.0f, -6.0f}, {'L', 7.0f, -6.0f, 7.0f, 0.0f}, {'L', 7.0f, 0.0f, 5.5f, 4.5f},
			{'L', 5.5f, 4.5f, 0.0f, 9.0f}, {'L', 0.0f, 9.0f, -5.5f, 4.5f}, {'L', -5.5f, 4.5f, -7.0f, 0.0f},
			{'L', -7.0f, 0.0f, -7.0f, -6.0f}, {'L', -7.0f, -6.0f, 0.0f, -9.0f},
		};
		static StrokeType const regroup[] = {
			{'L', -6.0f, 9.0f, -6.0f, -9.0f},
			{'L', -6.0f, -8.0f, 7.0f, -8.0f}, {'L', 7.0f, -8.0f, 4.0f, -4.5f}, {'L', 4.0f, -4.5f, 7.0f, -1.0f},
			{'L', 7.0f, -1.0f, -6.0f, -1.0f},
		};
		static StrokeType const help[] = {
			{'C', 0.0f, 0.0f, 8.0f, 0.0f},
			{'L', 0.0f, -4.0f, 0.0f, 1.0f}, {'L', 0.0f, 4.0f, 0.0f, 4.6f},
		};
		static StrokeType const enemy[] = {
			{'L', -9.0f, 0.0f, -5.0f, -4.5f}, {'L', -5.0f, -4.5f, 0.0f, -5.5f}, {'L', 0.0f, -5.5f, 5.0f, -4.5f},
			{'L', 5.0f, -4.5f, 9.0f, 0.0f}, {'L', 9.0f, 0.0f, 5.0f, 4.5f}, {'L', 5.0f, 4.5f, 0.0f, 5.5f},
			{'L', 0.0f, 5.5f, -5.0f, 4.5f}, {'L', -5.0f, 4.5f, -9.0f, 0.0f},
			{'C', 0.0f, 0.0f, 2.4f, 0.0f},
		};
		static StrokeType const build[] = {
			{'L', -7.0f, -7.0f, 7.0f, -7.0f}, {'L', 7.0f, -7.0f, 7.0f, 7.0f}, {'L', 7.0f, 7.0f, -7.0f, 7.0f},
			{'L', -7.0f, 7.0f, -7.0f, -7.0f},
			{'L', 0.0f, -4.0f, 0.0f, 4.0f}, {'L', -4.0f, 0.0f, 4.0f, 0.0f},
		};
		static StrokeType const scout[] = {
			{'C', -2.0f, -2.0f, 5.5f, 0.0f},
			{'L', 2.5f, 2.5f, 8.0f, 8.0f},
		};
		static StrokeType const danger[] = {
			{'L', 0.0f, -9.0f, 9.0f, 7.0f}, {'L', 9.0f, 7.0f, -9.0f, 7.0f}, {'L', -9.0f, 7.0f, 0.0f, -9.0f},
			{'L', 0.0f, -3.0f, 0.0f, 2.0f}, {'L', 0.0f, 4.4f, 0.0f, 5.0f},
		};
		static StrokeType const type[] = {
			{'L', -8.0f, -7.0f, 8.0f, -7.0f}, {'L', 0.0f, -7.0f, 0.0f, 8.0f}, {'L', -3.0f, 8.0f, 3.0f, 8.0f},
		};
		static StrokeType const remove[] = {
			{'L', -6.0f, -6.0f, 6.0f, 6.0f}, {'L', 6.0f, -6.0f, -6.0f, 6.0f},
		};
		switch (index) {
			case 0:		return(GlyphType{attack, (int)(sizeof(attack) / sizeof(attack[0]))});
			case 1:		return(GlyphType{defend, (int)(sizeof(defend) / sizeof(defend[0]))});
			case 2:		return(GlyphType{regroup, (int)(sizeof(regroup) / sizeof(regroup[0]))});
			case 3:		return(GlyphType{help, (int)(sizeof(help) / sizeof(help[0]))});
			case 4:		return(GlyphType{enemy, (int)(sizeof(enemy) / sizeof(enemy[0]))});
			case 5:		return(GlyphType{build, (int)(sizeof(build) / sizeof(build[0]))});
			case 6:		return(GlyphType{scout, (int)(sizeof(scout) / sizeof(scout[0]))});
			case 7:		return(GlyphType{danger, (int)(sizeof(danger) / sizeof(danger[0]))});
			case 8:		return(GlyphType{type, (int)(sizeof(type) / sizeof(type[0]))});
			case 9:		return(GlyphType{remove, (int)(sizeof(remove) / sizeof(remove[0]))});
			default:	return(GlyphType{nullptr, 0});
		}
	}
}
