/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "speechcaptions.h"

#include "accessoptions.h"
#include "captions.h"
#include "dbgprint.h"
#include "globals.h"
#include "hud.h"
#include "spawner.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>


namespace {

unsigned const REPEAT_MS = 5000;
unsigned const MIN_SHOW_MS = 3000;
unsigned const MAX_SHOW_MS = 8000;
unsigned const BASE_MS = 2200;
unsigned const PER_CHAR_MS = 60;
size_t const MAX_ACTIVE = 3;
size_t const MAX_FILE = 1024 * 1024;

struct EntryType
{
	std::string Speaker;
	std::string Text;
};

struct ActiveType
{
	std::string Speaker;
	std::string Text;
	unsigned Until;
};

struct RecentType
{
	std::string Stem;
	unsigned At;
};

// The table is keyed by the stem, a dash, then E (EVA), C (CABAL) or A (spoken by neither).
std::unordered_map<std::string, EntryType> _Table;
std::string _TableLanguage;
bool _TableLoaded = false;

std::vector<ActiveType> _Active;
std::vector<RecentType> _Recent;
CaptionCueType _Cue;
unsigned _Serial = 1;


bool Is_Same_Word(std::string const & a, char const * b)
{
	return(_stricmp(a.c_str(), b) == 0);
}


std::string Upper(std::string text)
{
	for (char & letter : text) {
		letter = (char)std::toupper((unsigned char)letter);
	}
	return(text);
}


// Splits the CSV into rows of fields. Quoted fields may hold commas, doubled quotes and newlines.
void Parse_Csv(std::string const & data, std::vector<std::vector<std::string>> & rows)
{
	std::vector<std::string> row;
	std::string field;
	bool quoted = false;
	size_t at = (data.size() >= 3 && (unsigned char)data[0] == 0xEF && (unsigned char)data[1] == 0xBB && (unsigned char)data[2] == 0xBF) ? 3 : 0;
	for (; at < data.size(); at++) {
		char const letter = data[at];
		if (quoted) {
			if (letter == '"') {
				if (at + 1 < data.size() && data[at + 1] == '"') {
					field += '"';
					at++;
				} else {
					quoted = false;
				}
			} else {
				field += letter;
			}
		} else if (letter == '"') {
			quoted = true;
		} else if (letter == ',') {
			row.push_back(field);
			field.clear();
		} else if (letter == '\n' || letter == '\r') {
			if (letter == '\r' && at + 1 < data.size() && data[at + 1] == '\n') {
				at++;
			}
			row.push_back(field);
			field.clear();
			if (row.size() > 1 || !row[0].empty()) {
				rows.push_back(row);
			}
			row.clear();
		} else {
			field += letter;
		}
	}
	if (!field.empty() || !row.empty()) {
		row.push_back(field);
		rows.push_back(row);
	}
}


std::string Key_For(std::string const & stem, char voice)
{
	return(Upper(stem) + "-" + voice);
}


bool Read_Table(std::string const & language)
{
	std::ifstream file(Caption_Folder() + language + "\\speech.csv", std::ios::binary);
	if (!file) {
		return(false);
	}
	std::ostringstream text;
	text << file.rdbuf();
	std::string const data = text.str();
	if (data.size() > MAX_FILE) {
		return(false);
	}

	std::vector<std::vector<std::string>> rows;
	Parse_Csv(data, rows);
	int stem = -1;
	int voice = -1;
	int speaker = -1;
	int line = -1;
	if (!rows.empty()) {
		for (size_t column = 0; column < rows[0].size(); column++) {
			std::string const & name = rows[0][column];
			if (Is_Same_Word(name, "stem")) stem = (int)column;
			else if (Is_Same_Word(name, "voice")) voice = (int)column;
			else if (Is_Same_Word(name, "speaker")) speaker = (int)column;
			else if (Is_Same_Word(name, "text")) line = (int)column;
		}
	}
	if (stem < 0 || voice < 0 || speaker < 0 || line < 0) {
		DebugString("Captions: %s\\speech.csv has no stem, voice, speaker and text columns.\n", language.c_str());
		return(false);
	}

	int const needed = std::max(std::max(stem, voice), std::max(speaker, line)) + 1;
	for (size_t index = 1; index < rows.size(); index++) {
		std::vector<std::string> const & row = rows[index];
		if ((int)row.size() < needed || row[(size_t)stem].empty() || row[(size_t)line].empty()) {
			continue;
		}
		char code = 'A';
		if (Is_Same_Word(row[(size_t)voice], "EVA")) {
			code = 'E';
		} else if (Is_Same_Word(row[(size_t)voice], "CABAL")) {
			code = 'C';
		}
		_Table[Key_For(row[(size_t)stem], code)] = EntryType{row[(size_t)speaker], row[(size_t)line]};
	}
	DebugString("Captions: %s\\speech.csv has %d lines.\n", language.c_str(), (int)_Table.size());
	return(!_Table.empty());
}


// Loads the table for the player's language (falling back to English) the first time it is
// needed, and again if the language setting changes.
void Ensure_Table(void)
{
	std::string const language = AccessOptions.CaptionLanguage;
	if (_TableLoaded && _TableLanguage == language) {
		return;
	}
	_Table.clear();
	_TableLoaded = true;
	_TableLanguage = language;
	if (!Read_Table(language) && !Is_Same_Word(language, "en")) {
		Read_Table("en");
	}
}


EntryType const * Find_Entry(std::string const & stem, bool cabal)
{
	char const first = cabal ? 'C' : 'E';
	char const other = cabal ? 'E' : 'C';
	for (char code : {first, 'A', other}) {
		auto found = _Table.find(Key_For(stem, code));
		if (found != _Table.end()) {
			return(&found->second);
		}
	}
	return(nullptr);
}


void Rebuild_Cue(void)
{
	_Cue = CaptionCueType();
	for (ActiveType const & active : _Active) {
		CaptionLineType line;
		line.Speaker = active.Speaker;
		line.Text = active.Text;
		line.IsSpeakerStart = true;
		_Cue.Lines.push_back(line);
	}
	_Serial++;
}

}


void Speech_Caption_Post(char const * stem, bool cabal)
{
	if (!AccessOptions.AnnouncerCaptions || stem == nullptr || *stem == '\0' || Spawner_Frame_Checksum()) {
		return;
	}
	Ensure_Table();
	EntryType const * entry = Find_Entry(stem, cabal);
	if (entry == nullptr) {
		return;
	}

	unsigned const now = timeGetTime();
	std::string const key = Upper(stem);
	for (size_t index = 0; index < _Recent.size();) {
		if ((int)(now - _Recent[index].At) >= (int)REPEAT_MS) {
			_Recent.erase(_Recent.begin() + (long)index);
		} else if (_Recent[index].Stem == key) {
			return;
		} else {
			index++;
		}
	}
	_Recent.push_back({key, now});

	unsigned show = BASE_MS + PER_CHAR_MS * (unsigned)entry->Text.size();
	show = std::clamp(show, MIN_SHOW_MS, MAX_SHOW_MS);
	_Active.push_back({entry->Speaker, entry->Text, now + show});
	if (_Active.size() > MAX_ACTIVE) {
		_Active.erase(_Active.begin());
	}
	Rebuild_Cue();

	// The chat panel keeps what was said, so a line that has gone from the strip can be read back.
	if (ScenarioActive) {
		std::string text = entry->Speaker.empty() ? entry->Text : entry->Speaker + ": " + entry->Text;
		Hud_Log_Message(text.c_str(), 0);
	}
}


void Speech_Caption_Post_Text(char const * stem, char const * text, bool cabal)
{
	if (stem == nullptr || *stem == '\0' || text == nullptr || *text == '\0' || Spawner_Frame_Checksum()) {
		return;
	}
	unsigned const now = timeGetTime();
	std::string const key = Upper(stem);
	for (size_t index = 0; index < _Recent.size();) {
		if ((int)(now - _Recent[index].At) >= (int)REPEAT_MS) {
			_Recent.erase(_Recent.begin() + (long)index);
		} else if (_Recent[index].Stem == key) {
			return;
		} else {
			index++;
		}
	}
	_Recent.push_back({key, now});

	std::string const speaker = cabal ? "CABAL" : "EVA";
	std::string const body(text);
	unsigned show = BASE_MS + PER_CHAR_MS * (unsigned)body.size();
	show = std::clamp(show, MIN_SHOW_MS, MAX_SHOW_MS);
	_Active.push_back({speaker, body, now + show});
	if (_Active.size() > MAX_ACTIVE) {
		_Active.erase(_Active.begin());
	}
	Rebuild_Cue();

	if (ScenarioActive) {
		std::string const logged = speaker + ": " + body;
		Hud_Log_Message(logged.c_str(), 0);
	}
}


CaptionCueType const * Speech_Caption_Current(unsigned & serial)
{
	unsigned const now = timeGetTime();
	size_t const before = _Active.size();
	_Active.erase(std::remove_if(_Active.begin(), _Active.end(), [now](ActiveType const & active) {
		return((int)(now - active.Until) >= 0);
	}), _Active.end());
	if (_Active.size() != before) {
		Rebuild_Cue();
	}
	serial = _Serial;
	return(_Active.empty() ? nullptr : &_Cue);
}


void Speech_Caption_Clear(void)
{
	if (!_Active.empty()) {
		_Active.clear();
		Rebuild_Cue();
	}
	_Recent.clear();
}
