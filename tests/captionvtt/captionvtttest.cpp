/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pins the WebVTT subset the cutscene captions read: timings in both forms, speaker tags,
// entities, cue settings, skipped blocks, overlapping cues and lookup by time. It needs no
// engine and no game data.

#include "captionvtt.h"

#include <cstdio>
#include <cstring>

namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-76s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


bool Parse(CaptionTrackType & track, char const * text)
{
	return(track.Parse(text, std::strlen(text)));
}

}


int main(void)
{
	{
		CaptionTrackType track;
		char const * const text =
			"\xEF\xBB\xBFWEBVTT - Test\r\n"
			"\r\n"
			"NOTE this block is a comment\r\n"
			"with two lines\r\n"
			"\r\n"
			"STYLE\r\n"
			"::cue {color: red}\r\n"
			"\r\n"
			"intro-1\r\n"
			"00:00:01.500 --> 00:00:04.000 line:80% align:start\r\n"
			"<v Kane>Peace through power.\r\n"
			"Brother &amp; sister.\r\n"
			"\r\n"
			"02:05.250 --> 02:07.000\r\n"
			"<v EVA>Incoming</v> <i>transmission</i>.\r\n"
			"\r\n"
			"1:00:00,100 --> 1:00:01,000\r\n"
			"Comma time and no speaker\r\n";
		Check(Parse(track, text), "A file with a byte order mark, comments and styles parses");
		Check(track.Count() == 3, "Three cues are read; the NOTE and STYLE blocks are not cues");
		if (track.Count() == 3) {
			CaptionCueType const & first = track[0];
			Check(first.StartMs == 1500 && first.EndMs == 4000, "mm:ss.mmm and hh:mm:ss.mmm timings");
			Check(first.LinePercent == 80 && first.Align == CAPTION_ALIGN_START, "line:80% and align:start are read");
			Check(first.Lines.size() == 2, "A two line cue has two lines");
			Check(first.Lines.size() == 2 && first.Lines[0].Speaker == "Kane" && first.Lines[0].IsSpeakerStart, "The first line names its speaker");
			Check(first.Lines.size() == 2 && first.Lines[1].Speaker == "Kane" && !first.Lines[1].IsSpeakerStart, "The speaker carries to the next line without a second label");
			Check(first.Lines.size() == 2 && first.Lines[1].Text == "Brother & sister.", "Entities are decoded");

			CaptionCueType const & second = track[1];
			Check(second.StartMs == 125250 && second.EndMs == 127000, "A time without hours reads minutes first");
			Check(second.Lines.size() == 2 && second.Lines[0].Speaker == "EVA" && second.Lines[0].Text == "Incoming", "A closed voice tag ends the speaker");
			Check(second.Lines.size() == 2 && second.Lines[1].Speaker.empty() && second.Lines[1].Text == "transmission.", "Text after the closing tag has no speaker and other tags vanish");

			CaptionCueType const & third = track[2];
			Check(third.StartMs == 3600100 && third.EndMs == 3601000, "A comma before the fraction reads like a point");
			Check(third.Lines.size() == 1 && third.Lines[0].Speaker.empty() && !third.Lines[0].IsSpeakerStart, "A cue with no voice tag has no speaker");
		}
	}

	{
		CaptionTrackType track;
		Parse(track,
			"WEBVTT\n\n"
			"00:10.000 --> 00:20.000\nLong\n\n"
			"00:12.000 --> 00:13.000\nShort\n\n"
			"00:00.000 --> 00:05.000\nEarly\n");
		Check(track.Count() == 3, "Overlapping cues are all kept");
		Check(track.Find(1000) >= 0 && track[track.Find(1000)].Lines[0].Text == "Early", "Cues are sorted by start time");
		Check(track.Find(5000) == -1, "No cue shows between cues");
		Check(track.Find(12500) >= 0 && track[track.Find(12500)].Lines[0].Text == "Short", "Where cues overlap the later start wins");
		Check(track.Find(14000) >= 0 && track[track.Find(14000)].Lines[0].Text == "Long", "The earlier cue shows again after the later one ends");
		Check(track.Find(20000) == -1, "A cue ends at its end time");
		Check(track.Find(10000) >= 0, "A cue starts at its start time");
	}

	{
		CaptionTrackType track;
		Check(!Parse(track, "WEBVTT\n\nnot a cue\n\n00:05.000 --> 00:04.000\nBackwards\n\n00:61.000 --> 00:62.000\nBad minute\n"), "A file with no usable cue reports none");
		Check(track.Count() == 0, "Backwards and malformed timings are skipped");
		Check(!track.Parse(nullptr, 0), "No data is not a file");
	}

	{
		CaptionTrackType track;
		Parse(track, "WEBVTT\n\n00:01.000 --> 00:02.000\n<v Oxanna>One</v>\n<v Kane>Two\n");
		Check(track.Count() == 1 && track[0].Lines.size() == 2, "Two speakers make two lines");
		Check(track.Count() == 1 && track[0].Lines.size() == 2 && track[0].Lines[0].IsSpeakerStart && track[0].Lines[1].IsSpeakerStart, "Each new speaker starts a label");
	}

	std::printf("%s\n", Failures == 0 ? "All checks passed." : "There were failures.");
	return(Failures == 0 ? 0 : 1);
}
