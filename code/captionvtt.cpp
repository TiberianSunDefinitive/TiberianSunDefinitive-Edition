/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "captionvtt.h"

#include <algorithm>
#include <cctype>
#include <cstring>

namespace {

int const MAX_CUES = 8000;
int const MAX_SPEAKER = 24;
int const MAX_SCAN_BACK = 16;


std::string Trim(std::string const & text)
{
	size_t first = 0;
	size_t last = text.size();
	while (first < last && std::isspace((unsigned char)text[first])) first++;
	while (last > first && std::isspace((unsigned char)text[last - 1])) last--;
	return(text.substr(first, last - first));
}


bool Read_Number(char const *& at, int & value, int & digits)
{
	value = 0;
	digits = 0;
	while (std::isdigit((unsigned char)*at)) {
		if (digits < 9) {
			value = value * 10 + (*at - '0');
		}
		digits++;
		at++;
	}
	return(digits > 0);
}


/// <summary>
/// Reads [hh:]mm:ss.mmm, with a comma accepted for the point as SRT writes it.
/// </summary>
bool Read_Time(char const *& at, int & ms)
{
	while (*at == ' ' || *at == '\t') at++;

	int parts[3] = {0, 0, 0};
	int count = 0;
	int digits;
	while (count < 3) {
		if (!Read_Number(at, parts[count], digits)) {
			return(false);
		}
		count++;
		if (*at != ':') break;
		at++;
	}
	if (count < 2) {
		return(false);
	}

	int hours = count == 3 ? parts[0] : 0;
	int minutes = parts[count - 2];
	int seconds = parts[count - 1];
	if (minutes > 59 || seconds > 59) {
		return(false);
	}

	int fraction = 0;
	if (*at == '.' || *at == ',') {
		at++;
		int scale = 100;
		while (std::isdigit((unsigned char)*at)) {
			fraction += (*at - '0') * scale;
			scale /= 10;
			at++;
		}
	}
	ms = ((hours * 60 + minutes) * 60 + seconds) * 1000 + fraction;
	return(true);
}


void Decode_Entity(std::string const & text, size_t & at, std::string & out)
{
	struct EntityType {char const * Name; char Value;};
	static EntityType const entities[] = {
		{"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'}, {"&apos;", '\''}, {"&nbsp;", ' '}
	};
	for (EntityType const & entity : entities) {
		size_t length = std::strlen(entity.Name);
		if (text.compare(at, length, entity.Name) == 0) {
			out += entity.Value;
			at += length;
			return;
		}
	}
	static char const * const marks[] = {"&lrm;", "&rlm;"};
	for (char const * mark : marks) {
		size_t length = std::strlen(mark);
		if (text.compare(at, length, mark) == 0) {
			at += length;
			return;
		}
	}
	out += '&';
	at++;
}


class CueBuilder
{
	public:
		void Add_Line(std::string const & raw);

		std::vector<CaptionLineType> Lines;

	private:
		void Flush(void);
		void Add_Text(char letter);

		std::string Speaker;
		std::string Current;
};


void CueBuilder::Add_Text(char letter)
{
	if (letter == '\t' || letter == '\r') {
		letter = ' ';
	}
	if (letter == ' ' && (Current.empty() || Current.back() == ' ')) {
		return;
	}
	Current += letter;
}


void CueBuilder::Flush(void)
{
	std::string text = Trim(Current);
	Current.clear();
	if (text.empty()) {
		return;
	}
	CaptionLineType line;
	line.Speaker = Speaker;
	line.Text = text;
	line.IsSpeakerStart = !Speaker.empty() && (Lines.empty() || Lines.back().Speaker != Speaker);
	Lines.push_back(line);
}


void CueBuilder::Add_Line(std::string const & raw)
{
	size_t at = 0;
	while (at < raw.size()) {
		char letter = raw[at];
		if (letter == '<') {
			size_t close = raw.find('>', at);
			if (close == std::string::npos) {
				break;
			}
			std::string tag = raw.substr(at + 1, close - at - 1);
			at = close + 1;

			bool const is_end = !tag.empty() && tag[0] == '/';
			size_t name_start = is_end ? 1 : 0;
			size_t name_end = tag.find_first_of(" \t.", name_start);
			std::string name = tag.substr(name_start, name_end == std::string::npos ? std::string::npos : name_end - name_start);
			if (name == "v" && !is_end) {
				size_t space = tag.find_first_of(" \t");
				std::string who = space == std::string::npos ? std::string() : Trim(tag.substr(space));
				if (who.size() > (size_t)MAX_SPEAKER) {
					who.resize(MAX_SPEAKER);
				}
				if (who != Speaker) {
					Flush();
					Speaker = who;
				}
			} else if (name == "v" && is_end) {
				Flush();
				Speaker.clear();
			}
			continue;
		}
		if (letter == '&') {
			std::string decoded;
			Decode_Entity(raw, at, decoded);
			for (char part : decoded) {
				Add_Text(part);
			}
			continue;
		}
		Add_Text(letter);
		at++;
	}
	Flush();
}


void Read_Settings(char const * at, CaptionCueType & cue)
{
	while (*at != '\0') {
		while (*at == ' ' || *at == '\t') at++;
		char const * end = at;
		while (*end != '\0' && *end != ' ' && *end != '\t') end++;
		std::string word(at, end);
		at = end;

		size_t colon = word.find(':');
		if (colon == std::string::npos) {
			continue;
		}
		std::string key = word.substr(0, colon);
		std::string value = word.substr(colon + 1);
		if (key == "line") {
			// Only a percentage places the cue; a line number counts rows of the player's own styling.
			char const * number = value.c_str();
			int percent;
			int digits;
			if (Read_Number(number, percent, digits) && *number == '%') {
				cue.LinePercent = std::min(percent, 100);
			}
		} else if (key == "align") {
			if (value == "start" || value == "left") {
				cue.Align = CAPTION_ALIGN_START;
			} else if (value == "end" || value == "right") {
				cue.Align = CAPTION_ALIGN_END;
			} else {
				cue.Align = CAPTION_ALIGN_CENTER;
			}
		}
	}
}


bool Is_Skipped_Block(std::string const & first)
{
	static char const * const words[] = {"NOTE", "STYLE", "REGION"};
	for (char const * word : words) {
		size_t length = std::strlen(word);
		if (first.compare(0, length, word) == 0 && (first.size() == length || first[length] == ' ' || first[length] == '\t')) {
			return(true);
		}
	}
	return(false);
}


bool Read_Cue(std::vector<std::string> const & block, CaptionCueType & cue)
{
	size_t timing = 0;
	while (timing < block.size() && block[timing].find("-->") == std::string::npos) {
		timing++;
	}
	if (timing >= block.size()) {
		return(false);
	}

	std::string const & row = block[timing];
	size_t arrow = row.find("-->");
	std::string left = row.substr(0, arrow);
	char const * at = left.c_str();
	int start;
	if (!Read_Time(at, start)) {
		return(false);
	}
	while (*at == ' ' || *at == '\t') at++;
	if (*at != '\0') {
		return(false);
	}

	at = row.c_str() + arrow + 3;
	int end;
	if (!Read_Time(at, end) || end <= start) {
		return(false);
	}
	cue.StartMs = start;
	cue.EndMs = end;
	Read_Settings(at, cue);

	CueBuilder builder;
	for (size_t index = timing + 1; index < block.size(); index++) {
		builder.Add_Line(block[index]);
	}
	if (builder.Lines.empty()) {
		return(false);
	}
	cue.Lines = std::move(builder.Lines);
	return(true);
}

}


bool CaptionTrackType::Parse(char const * data, size_t size)
{
	Cues.clear();
	if (data == nullptr || size == 0) {
		return(false);
	}

	// A byte order mark is not part of the first line.
	if (size >= 3 && (unsigned char)data[0] == 0xEF && (unsigned char)data[1] == 0xBB && (unsigned char)data[2] == 0xBF) {
		data += 3;
		size -= 3;
	}

	std::vector<std::string> block;
	size_t at = 0;
	bool first_block_line = true;
	bool skipping = false;

	auto finish_block = [&]() {
		if (!block.empty() && !skipping && (int)Cues.size() < MAX_CUES) {
			CaptionCueType cue;
			if (Read_Cue(block, cue)) {
				Cues.push_back(std::move(cue));
			}
		}
		block.clear();
		first_block_line = true;
		skipping = false;
	};

	while (at <= size) {
		size_t end = at;
		while (end < size && data[end] != '\n' && data[end] != '\r') end++;
		std::string line(data + at, end - at);
		if (end < size && data[end] == '\r' && end + 1 < size && data[end + 1] == '\n') {
			end++;
		}
		at = end + 1;

		if (Trim(line).empty()) {
			finish_block();
		} else {
			if (first_block_line) {
				skipping = Is_Skipped_Block(line) || line.compare(0, 6, "WEBVTT") == 0;
				first_block_line = false;
			}
			block.push_back(line);
		}
	}
	finish_block();

	std::stable_sort(Cues.begin(), Cues.end(), [](CaptionCueType const & a, CaptionCueType const & b) {
		return(a.StartMs < b.StartMs);
	});
	return(!Cues.empty());
}


int CaptionTrackType::Find(int ms) const
{
	auto after = std::upper_bound(Cues.begin(), Cues.end(), ms, [](int time, CaptionCueType const & cue) {
		return(time < cue.StartMs);
	});
	int index = (int)(after - Cues.begin()) - 1;
	for (int tried = 0; index >= 0 && tried < MAX_SCAN_BACK; index--, tried++) {
		if (ms < Cues[(size_t)index].EndMs) {
			return(index);
		}
	}
	return(-1);
}
