/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "shellcredits.h"

#include "ccfile.h"
#include "shellmenu.h"
#include "shellscreen.h"
#include "theme.h"
#include "video.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <string>
#include <vector>


namespace {

unsigned const SHELL_SEPARATOR = 0x15181C;

// What a click or the wheel lands on.
enum CreditsHitType {
	HIT_BACK = 1,
	HIT_TAB,
	HIT_ROLL,
	HIT_SEEK,
	HIT_SPEED,
	HIT_PAUSE,
	HIT_RESTART,
	HIT_SECTION
};

// The kinds of line a roll is made of.
enum CreditsLineType {
	LINE_TITLE,		// The roll's own name, large, at its very start.
	LINE_HEADING,	// A section heading.
	LINE_CENTER,	// A line of its own, centred.
	LINE_PAIR,		// A role on the left and a name on the right; either may be empty.
	LINE_GAP,		// A blank line.
	LINE_NOTE		// Small muted text, centred: a licence or notice beneath an entry.
};

// The layout, in design units.
float const TABS_Y = 320.0f;
float const TABS_H = 110.0f;
float const CONTENT_TOP = 454.0f;
float const CONTENT_BOTTOM = SHELL_FOOT_Y - 40.0f;
float const COLUMN_GAP = 24.0f;
float const SIDE_W = 820.0f;
float const ROLL_X = SHELL_MARGIN;
float const ROLL_W = SHELL_CONTENT_W - COLUMN_GAP - SIDE_W;
float const SIDE_X = ROLL_X + ROLL_W + COLUMN_GAP;
float const VIEW_Y = CONTENT_TOP + 70.0f;
float const VIEW_H = CONTENT_BOTTOM - 2.0f - VIEW_Y;

// Row heights.
float const ROW_TITLE = 270.0f;
float const ROW_HEADING = 176.0f;
float const ROW_LINE = 58.0f;
float const ROW_GAP = 40.0f;
float const ROW_NOTE = 42.0f;

// The roll's pace: design units a second at 1X, and the speeds on offer.
float const ROLL_RATE = 120.0f;
float const SPEEDS[] = {0.5f, 1.0f, 2.0f, 4.0f};
char const * const SPEED_LABELS[] = {"0.5X", "1X", "2X", "4X"};
int const SPEED_COUNT = (int)(sizeof(SPEEDS) / sizeof(SPEEDS[0]));

// How long the end of a roll holds before the next one starts.
DWORD const END_HOLD = 6000;


struct CreditLineType
{
	int Kind;
	std::string Left;
	std::string Right;
};


struct CreditRowType
{
	int Kind;
	std::string Left;
	std::string Right;
	float Y;
	float H;
};


struct CreditRollType
{
	char const * Code = "";
	char const * Name = "";
	char const * Year = "";
	unsigned Accent = SHELL_WHITE;
	std::vector<CreditRowType> Rows;
	std::vector<int> Sections;		// Indexes of the heading rows.
	float Height = 0.0f;
	int Credits = 0;
};


/// <summary>
/// Lays a roll's lines out top to bottom. A blank line just before a heading is dropped, as
/// the heading brings its own space.
/// </summary>
void Lay_Out(CreditRollType & roll, std::vector<CreditLineType> const & lines)
{
	float y = 0.0f;
	for (size_t index = 0; index < lines.size(); index++) {
		CreditLineType const & line = lines[index];
		float h = ROW_LINE;
		switch (line.Kind) {
			case LINE_TITLE:
				h = ROW_TITLE;
				break;
			case LINE_HEADING:
				h = ROW_HEADING;
				roll.Sections.push_back((int)roll.Rows.size());
				break;
			case LINE_GAP:
				if (index + 1 < lines.size() && lines[index + 1].Kind == LINE_HEADING) continue;
				h = ROW_GAP;
				break;
			case LINE_NOTE:
				h = ROW_NOTE;
				break;
			case LINE_CENTER:
				roll.Credits++;
				break;
			case LINE_PAIR:
				if (!line.Right.empty()) roll.Credits++;
				break;
		}
		roll.Rows.push_back({line.Kind, line.Left, line.Right, y, h});
		y += h;
	}
	roll.Height = y;
}


/// <summary>
/// Reads the lines of TSCREDIT.TXT the way the original credits did. Text that starts in the
/// first three columns is a role, set to the left of the centre; text that starts in columns
/// four to seven is centred; anything further over is a name, set to the right of the centre.
/// A centred line after a blank line is a section heading.
/// </summary>
void Parse_Westwood(char const * text, size_t length, std::vector<CreditLineType> & lines)
{
	size_t at = 0;
	int blanks = 1;
	while (at < length) {
		size_t end = at;
		while (end < length && text[end] != '\r' && text[end] != '\n') end++;

		std::string left;
		std::string right;
		std::string center;
		int column = 0;
		size_t pos = at;
		while (pos < end) {
			char ch = text[pos];
			if (ch == ' ') {
				column++;
				pos++;
				continue;
			}
			if (ch == '\t') {
				column = (column + 8) & ~7;
				pos++;
				continue;
			}

			// A string runs to a tab, two spaces running or the end of the line.
			int startcolumn = column;
			size_t start = pos;
			while (pos < end && text[pos] != '\t' && !(text[pos] == ' ' && pos + 1 < end && text[pos + 1] == ' ')) pos++;
			size_t stop = pos;
			while (stop > start && (text[stop - 1] == ' ' || (unsigned char)text[stop - 1] < ' ')) stop--;
			column += (int)(pos - start);

			std::string piece = Shell_From_Ansi(std::string(text + start, stop - start).c_str());
			if (piece.empty()) continue;
			std::string & target = (startcolumn > 3 && startcolumn < 8) ? center : (startcolumn < 3 ? left : right);
			if (!target.empty()) target += " ";
			target += piece;
		}

		if (left.empty() && right.empty() && center.empty()) {
			blanks++;
		} else {
			if (blanks > 0 && !lines.empty()) {
				lines.push_back({LINE_GAP, "", ""});
			}
			if (!center.empty()) {
				lines.push_back({blanks > 0 ? LINE_HEADING : LINE_CENTER, center, ""});
			}
			if (!left.empty() || !right.empty()) {
				lines.push_back({LINE_PAIR, left, right});
			}
			blanks = 0;
		}

		// One line ending, whether CR LF, LF or CR alone.
		if (end < length && text[end] == '\r') end++;
		if (end < length && text[end] == '\n') end++;
		at = end;
	}
}


bool Load_Westwood(CreditRollType & roll)
{
	CCFileClass file("TSCREDIT.txt");
	if (!file.Is_Available()) return(false);
	int size = file.Size();
	if (size <= 0) return(false);

	std::vector<char> text((size_t)size + 1, '\0');
	int read = file.Read(text.data(), size);
	if (read <= 0) return(false);

	std::vector<CreditLineType> lines;
	lines.push_back({LINE_TITLE, "TIBERIAN SUN", ""});
	Parse_Westwood(text.data(), (size_t)read, lines);
	if (lines.size() <= 1) return(false);
	lines.push_back({LINE_GAP, "", ""});

	roll.Code = "WWS";
	roll.Name = "WESTWOOD STUDIOS";
	roll.Year = "1999";
	roll.Accent = SHELL_AMBER;
	Lay_Out(roll, lines);
	return(true);
}


void Load_OpenTS(CreditRollType & roll)
{
	static CreditLineType const _lines[] = {
		{LINE_TITLE, "OPENTS", ""},
		{LINE_CENTER, "Tiberian Sun, rebuilt from its source code", ""},

		{LINE_HEADING, "Project Leads", ""},
		{LINE_PAIR, "Project co-lead and developer", "ZivDero"},
		{LINE_PAIR, "Project co-lead and developer", "tomsons26"},

		{LINE_HEADING, "Previous Work and Research", ""},
		{LINE_CENTER, "OpenTS builds on work by Command & Conquer community members", ""},
		{LINE_CENTER, "who studied, documented, patched, tested, and extended", ""},
		{LINE_CENTER, "Tiberian Sun before this project.", ""},
		{LINE_GAP, "", ""},
		{LINE_PAIR, "EA open-source releases", "CCHyper"},

		{LINE_HEADING, "Special Thanks", ""},
		{LINE_PAIR, "Advice on the public release", "Kerbiter"},

		{LINE_HEADING, "Artwork", ""},
		{LINE_PAIR, "The OpenTS logo", "Kerbiter"},
		{LINE_PAIR, "The OpenTS icon", "tomsons26"},

		{LINE_HEADING, "Engine Fixes", ""},
		{LINE_PAIR, "Fixes for the original executable", "ts-patches contributors"},
		{LINE_PAIR, "Source-level engine extension", "Vinifera contributors"},

		{LINE_HEADING, "Electronic Arts Source Releases", ""},
		{LINE_CENTER, "Command & Conquer Remastered Collection", ""},
		{LINE_CENTER, "Command & Conquer Red Alert", ""},
		{LINE_CENTER, "Command & Conquer Tiberian Dawn", ""},
		{LINE_CENTER, "Command & Conquer Renegade", ""},
		{LINE_CENTER, "Command & Conquer Generals and Zero Hour", ""},
		{LINE_GAP, "", ""},
		{LINE_PAIR, "Licence", "GNU General Public License v3"},

		{LINE_HEADING, "Communities", ""},
		{LINE_CENTER, "C&C Mod Haven", ""},
		{LINE_CENTER, "CnCNet", ""},

		{LINE_HEADING, "The Original Game", ""},
		{LINE_PAIR, "Developed by", "Westwood Studios"},
		{LINE_PAIR, "Published by", "Electronic Arts"},
		{LINE_GAP, "", ""},
		{LINE_GAP, "", ""},
		{LINE_CENTER, "Thank you for playing.", ""},
		{LINE_GAP, "", ""},
	};

	roll.Code = "OTS";
	roll.Name = "OPENTS";
	roll.Year = "2026";
	roll.Accent = SHELL_GREEN;
	Lay_Out(roll, std::vector<CreditLineType>(std::begin(_lines), std::end(_lines)));
}


//----------------------------------------------------------------------------------------------
// The Definitive Edition roll. Edit this table to change the credits; modernization/docs/
// definitive_credits.md holds the evidence behind every entry. LINE_PAIR is a role on the left
// and a name on the right, LINE_NOTE the licence or notice beneath it. Long lines are wrapped
// when the roll is built.
//----------------------------------------------------------------------------------------------
CreditLineType const DEFINITIVE_LINES[] = {
	{LINE_TITLE, "DEFINITIVE", ""},
	{LINE_CENTER, "Tiberian Sun, modernized", ""},

	{LINE_HEADING, "The Definitive Edition", ""},
	{LINE_NOTE, "The Definitive Edition builds on OpenTS and is conveyed under GPL-3.0-or-later.", ""},
	{LINE_NOTE, "Licence texts: LICENSE.md, THIRD_PARTY_NOTICES.md and OpenTS_THIRD_PARTY_LICENSES.", ""},

	{LINE_HEADING, "GPL: The Engine", ""},
	{LINE_PAIR, "Project co-lead and developer", "ZivDero"},
	{LINE_PAIR, "Project co-lead and developer", "tomsons26"},
	{LINE_PAIR, "Contributors", "Belonit, Jakub Vesely (tinix0), Krisztiaan"},
	{LINE_PAIR, "Contributors", "Gunnar Beutner, JusticarProgramming, 11EJDE11"},
	{LINE_PAIR, "OpenTS logo / icon", "Kerbiter / tomsons26"},
	{LINE_PAIR, "EA open-source releases", "CCHyper"},
	{LINE_PAIR, "Ported fixes credited in change records", "Rampastring, dkeeton, AlexB, Iran, hifi, JoyfulShush, Shush, hacklex, FunkyFr3sh, EJ"},
	{LINE_PAIR, "Fixes and extensions", "ts-patches and Vinifera contributors"},
	{LINE_NOTE, "LICENCE GNU GPL version 3 or later, with Electronic Arts' Section 7 additional terms (LICENSE.md).", ""},
	{LINE_NOTE, "No trademark or publicity rights are granted. This license does NOT give you any right, title or interest in \"Command & Conquer\" or any other Electronic Arts trademark. You may not distribute any modification of this program using any Electronic Arts trademark or claim any affiliation or association with Electronic Arts Inc. or its affiliates or their employees.", ""},
	{LINE_NOTE, "Any propagation or conveyance of this program must include this copyright notice and these terms.", ""},
	{LINE_NOTE, "You may not misrepresent the origins of this program; modified versions of the program must be marked as such and not identified as the original program.", ""},
	{LINE_NOTE, "The indemnity term and the warranty disclaimers are in LICENSE.md.", ""},

	{LINE_HEADING, "GPL: Electronic Arts Releases", ""},
	{LINE_PAIR, "Source", "Command & Conquer Remastered Collection"},
	{LINE_PAIR, "Source", "Command & Conquer Red Alert"},
	{LINE_PAIR, "Source", "Command & Conquer Tiberian Dawn"},
	{LINE_PAIR, "Source", "Command & Conquer Renegade"},
	{LINE_PAIR, "Source", "Command & Conquer Generals and Zero Hour"},
	{LINE_NOTE, "LICENCE GNU GPL version 3 with Section 7 terms. Files keep the Copyright 2025 Electronic Arts Inc. header.", ""},
	{LINE_PAIR, "LZO compression", "Markus F.X.J. Oberhumer"},
	{LINE_NOTE, "LICENCE GNU Library General Public License version 2 or later. Copyright (C) 1996 Markus Franz Xaver Johannes Oberhumer.", ""},
	{LINE_PAIR, "Blowfish", "Public domain algorithm"},
	{LINE_PAIR, "Sound library headers", "HMI, Inc. (Human Machine Interfaces)"},
	{LINE_NOTE, "Shipped in the Electronic Arts release. Copyright (c) 1994 HMI, Inc. Copyright (c) 1993, 1994 Human Machine Interfaces.", ""},

	{LINE_HEADING, "Permissive Libraries", ""},
	{LINE_PAIR, "bgfx, bx, bimg", "Branimir Karadzic"},
	{LINE_NOTE, "LICENCE BSD 2-Clause. Copyright 2010-2026 Branimir Karadzic.", ""},
	{LINE_NOTE, "Binary redistribution must reproduce this notice, the conditions and the disclaimer: see OpenTS_THIRD_PARTY_LICENSES.", ""},
	{LINE_PAIR, "tinystl", "Matthew Endsley"},
	{LINE_NOTE, "LICENCE BSD 2-Clause. Copyright 2012-2018 Matthew Endsley. All rights reserved.", ""},
	{LINE_PAIR, "DirectX-Headers", "Microsoft Corporation"},
	{LINE_NOTE, "LICENCE MIT. Copyright (c) Microsoft Corporation. The licence text is in OpenTS_THIRD_PARTY_LICENSES.", ""},
	{LINE_PAIR, "astc-encoder", "Arm Limited"},
	{LINE_NOTE, "LICENCE Apache License 2.0. The licence text is in OpenTS_THIRD_PARTY_LICENSES.", ""},
	{LINE_PAIR, "OpenGL Registry headers", "The Khronos Group Inc."},
	{LINE_NOTE, "LICENCE MIT. Copyright 2013-2020 and 2013-2025 The Khronos Group Inc. Text: OpenTS_THIRD_PARTY_LICENSES.", ""},
	{LINE_PAIR, "Vulkan Headers", "The Khronos Group Inc."},
	{LINE_NOTE, "LICENCE Apache License 2.0. Copyright 2015-2026 The Khronos Group Inc. Text: OpenTS_THIRD_PARTY_LICENSES.", ""},
	{LINE_PAIR, "RenderDoc API header", "Baldur Karlsson"},
	{LINE_NOTE, "LICENCE MIT. Copyright (c) 2019-2022 Baldur Karlsson.", ""},
	{LINE_PAIR, "FidelityFX CAS (zoom sharpening)", "Advanced Micro Devices, Inc."},
	{LINE_NOTE, "LICENCE MIT. Copyright (c) 2019 Advanced Micro Devices, Inc. Text: OpenTS_THIRD_PARTY_LICENSES.", ""},
	{LINE_PAIR, "xBR shaders (experimental zoom filters)", "Hyllian"},
	{LINE_NOTE, "LICENCE MIT. Copyright (C) 2011-2022 Hyllian. Text: OpenTS_THIRD_PARTY_LICENSES.", ""},
	{LINE_PAIR, "xBRZ (experimental zoom filter)", "Zenju"},
	{LINE_NOTE, "LICENCE GNU GPL version 3, with a MAME linking exception. Copyright (C) Zenju. Text: OpenTS_THIRD_PARTY_LICENSES.", ""},
	{LINE_PAIR, "hqx (experimental zoom filters)", "Maxim Stepin, Cameron Zemek, Jules Blok"},
	{LINE_NOTE, "LICENCE GNU Lesser GPL version 2.1 or later. Copyright (C) 2003, 2010, 2014. Text: OpenTS_THIRD_PARTY_LICENSES.", ""},
	{LINE_PAIR, "miniaudio and dr_wav", "David Reid"},
	{LINE_NOTE, "LICENCE Public domain (Unlicense) or MIT No Attribution, at your choice. No notice required.", ""},

	{LINE_HEADING, "Chat Speech Engine", ""},
	{LINE_CENTER, "A separate program in the Piper folder, started only when chat speech is switched on.", ""},
	{LINE_GAP, "", ""},
	{LINE_PAIR, "Piper and piper-phonemize", "Michael Hansen"},
	{LINE_NOTE, "LICENCE MIT. Copyright (c) 2022 and 2023 Michael Hansen. Texts: Piper/licences.", ""},
	{LINE_PAIR, "eSpeak NG", "The eSpeak NG authors"},
	{LINE_NOTE, "LICENCE GNU GPL version 3 or later. Source: github.com/rhasspy/espeak-ng. Text: Piper/licences/espeak-ng-COPYING.", ""},
	{LINE_PAIR, "ONNX Runtime", "Microsoft Corporation"},
	{LINE_NOTE, "LICENCE MIT. Copyright (c) Microsoft Corporation. Text: Piper/licences/onnxruntime-LICENSE.", ""},
	{LINE_PAIR, "libtashkeel model", "Musharraf"},
	{LINE_NOTE, "LICENCE MIT. Copyright (c) 2023 Musharraf. Text: Piper/licences/libtashkeel-LICENSE.", ""},
	{LINE_PAIR, "Voice en_US-ljspeech-medium", "Bryce Beattie; LJ Speech Dataset, Keith Ito"},
	{LINE_NOTE, "Voice repository under MIT. The LJ Speech recordings are in the public domain.", ""},
	{LINE_PAIR, "Voice en_US-norman-medium", "Bryce Beattie; LibriVox volunteer readers"},
	{LINE_NOTE, "Voice repository under MIT. The LibriVox recordings are in the public domain.", ""},

	{LINE_HEADING, "Discord Social Bridge", ""},
	{LINE_CENTER, "A separate program in the Discord folder, started for Discord sign-in, invites and lobbies.", ""},
	{LINE_GAP, "", ""},
	{LINE_PAIR, "discord-bridge.exe", "Companion bridge program"},
	{LINE_NOTE, "LICENCE MIT.", ""},
	{LINE_PAIR, "Discord Social SDK v1.10.19337", "Discord Inc."},
	{LINE_NOTE, "Proprietary SDK library (discord_partner_sdk.dll). Not covered by the GPL.", ""},
	{LINE_PAIR, "SDK open-source disclosures", "function2, jsoncpp, libuv, llhttp, minimp3, uWebSockets, WebRTC, Websocketpp"},
	{LINE_NOTE, "Boost-1.0, MIT, CC0-1.0, Apache-2.0 and BSD-3-Clause notices. Texts: Discord/License-Notices.txt.", ""},

	{LINE_HEADING, "Electronic Arts Assets", ""},
	{LINE_CENTER, "These are the property of Electronic Arts and are not covered by the GPL.", ""},
	{LINE_CENTER, "They remain subject to the licence terms of the games they come from.", ""},
	{LINE_GAP, "", ""},
	{LINE_PAIR, "Game data, movies, maps and rules", "Westwood Studios / Electronic Arts"},
	{LINE_PAIR, "Ambient and effect sounds", "Command & Conquer: Renegade"},
	{LINE_PAIR, "Added unit voices and idle chatter", "Command & Conquer: Renegade and Tiberium Wars"},
	{LINE_PAIR, "Soundtrack (Music folder)", "Frank Klepacki and The Tiberian Sons"},
	{LINE_NOTE, "All rights in the music belong to Electronic Arts.", ""},
	{LINE_PAIR, "Multiplayer taunts", "EVA and CABAL voices, Electronic Arts"},
	{LINE_PAIR, "Material maps", "Derived from Electronic Arts art"},
	{LINE_PAIR, "Orbital station image", "Command & Conquer 3: Tiberium Wars"},
	{LINE_PAIR, "Campaign map geometry", "Derived from the original map movies"},
	{LINE_PAIR, "Cutscene and announcer captions", "Transcribed from the original recordings"},

	{LINE_HEADING, "Community and Research", ""},
	{LINE_PAIR, "CnCNet network compatibility", "CnCNet"},
	{LINE_PAIR, "CnCNet Veteran Balance Patch", "Humble, Skylegend, Xme, NME, Mola, Carnage, Cambria, Trooper, Black and others"},
	{LINE_PAIR, "Earth map land and borders", "Natural Earth (public domain)"},
	{LINE_PAIR, "Tiberian Sun Image Archive (reference)", "Eric Gooch (Cybergooch)"},
	{LINE_PAIR, "Communities", "C&C Mod Haven, CnCNet"},

	{LINE_HEADING, "Fonts", ""},
	{LINE_PAIR, "Michroma", "Vernon Adams"},
	{LINE_NOTE, "LICENCE SIL Open Font License 1.1. Copyright 2011 The Michroma Project Authors. Text: Fonts/Michroma-OFL.txt.", ""},
	{LINE_PAIR, "IBM Plex Mono", "Mike Abbink, Paul van der Laan, Pieter van Rosmalen"},
	{LINE_NOTE, "LICENCE SIL Open Font License 1.1. Copyright 2017 IBM Corp. Reserved Font Name Plex. Text: Fonts/IBMPlexMono-OFL.txt.", ""},

	{LINE_HEADING, "AI Assistance and Tools", ""},
	{LINE_PAIR, "Code, tools and plans", "Claude, Anthropic"},
	{LINE_PAIR, "Plans, early GPU work, reference images", "Gemini, Google"},
	{LINE_PAIR, "HD sidebar cameos", "Generated with Gemini, Google, from the original cameos"},
	{LINE_PAIR, "Menu movie upscaling", "Topaz Starlight, Topaz Labs"},
	{LINE_NOTE, "Used under their providers' own terms.", ""},
	{LINE_PAIR, "Additional EVA and CABAL announcer lines", "Synthetic voices, OmniVoice (k2-fsa)"},
	{LINE_NOTE, "Generated for this edition with a speech model tuned on the original announcer recordings. They are not performances by the original voice cast.", ""},

	{LINE_HEADING, "Art and Inspiration", ""},
	{LINE_NOTE, "The faction emblems depict Electronic Arts trademarks.", ""},
	{LINE_PAIR, "Interface inspiration", "2001: A Space Odyssey"},
	{LINE_NOTE, "An influence on the look of the readouts only. Nothing from the film is used.", ""},

	{LINE_HEADING, "Terms Not Yet Confirmed", ""},
	{LINE_CENTER, "The author of these items, or the terms they are shared under, is not yet confirmed.", ""},
	{LINE_GAP, "", ""},
	{LINE_PAIR, "Cloud noise texture", "Origin unconfirmed"},
	{LINE_PAIR, "Land mask data behind the Earth map", "Licence unconfirmed"},

	{LINE_HEADING, "The Original Game", ""},
	{LINE_PAIR, "Developed by", "Westwood Studios"},
	{LINE_PAIR, "Published by", "Electronic Arts"},
	{LINE_GAP, "", ""},
	{LINE_CENTER, "Command & Conquer and Tiberian Sun are the property of Electronic Arts.", ""},
	{LINE_CENTER, "This edition is not affiliated with or endorsed by Electronic Arts.", ""},
	{LINE_CENTER, "This project is not for commercial distribution.", ""},
	{LINE_GAP, "", ""},
	{LINE_CENTER, "Thank you for playing.", ""},
	{LINE_GAP, "", ""},
};


/// <summary>
/// Splits text at spaces into pieces of at most limit characters; a word longer than the limit
/// stays whole.
/// </summary>
std::vector<std::string> Wrap_Text(std::string const & text, size_t limit)
{
	std::vector<std::string> pieces;
	std::string current;
	size_t at = 0;
	while (at < text.size()) {
		size_t end = text.find(' ', at);
		if (end == std::string::npos) end = text.size();
		std::string word = text.substr(at, end - at);
		if (!current.empty() && current.size() + 1 + word.size() > limit) {
			pieces.push_back(current);
			current.clear();
		}
		if (!current.empty()) current += " ";
		current += word;
		at = end + 1;
	}
	if (!current.empty() || pieces.empty()) pieces.push_back(current);
	return(pieces);
}


void Load_Definitive(CreditRollType & roll)
{
	size_t const NOTE_LIMIT = 105;
	size_t const CENTER_LIMIT = 85;
	size_t const PAIR_LIMIT = 46;

	std::vector<CreditLineType> lines;
	for (CreditLineType const & line : DEFINITIVE_LINES) {
		switch (line.Kind) {
			case LINE_NOTE:
			case LINE_CENTER:
				for (std::string const & piece : Wrap_Text(line.Left, line.Kind == LINE_NOTE ? NOTE_LIMIT : CENTER_LIMIT)) {
					lines.push_back({line.Kind, piece, ""});
				}
				break;

			case LINE_PAIR: {
				std::vector<std::string> roles = Wrap_Text(line.Left, PAIR_LIMIT);
				std::vector<std::string> names = Wrap_Text(line.Right, PAIR_LIMIT);
				size_t count = std::max(roles.size(), names.size());
				for (size_t index = 0; index < count; index++) {
					lines.push_back({LINE_PAIR, index < roles.size() ? roles[index] : std::string(), index < names.size() ? names[index] : std::string()});
				}
				break;
			}

			default:
				lines.push_back(line);
				break;
		}
	}

	roll.Code = "DEF";
	roll.Name = "DEFINITIVE EDITION";
	roll.Year = "2026";
	roll.Accent = SHELL_BLUE;
	Lay_Out(roll, lines);
}


class CreditsScreenClass : public ShellScreenClass
{
	public:
		CreditsScreenClass(void) :
			Rolls(),
			Roll(0),
			Scroll(0.0f),
			Nudge(0.0f),
			Paused(false),
			SpeedIndex(1),
			LastTick(0),
			EndedAt(0),
			Shown(false)
		{
			CreditRollType westwood;
			if (Load_Westwood(westwood)) {
				Rolls.push_back(westwood);
			}
			CreditRollType opents;
			Load_OpenTS(opents);
			Rolls.push_back(opents);
			CreditRollType definitive;
			Load_Definitive(definitive);
			Rolls.push_back(definitive);
			Restart();
			// Opened from the holotable menu, which stays up for it, the credits are drawn on the holotable
			// (queue/w2/holopages-2520.md, part 2). After a campaign's last mission (Show_Who_Was_Responsible from the
			// game's flow) the holotable has been released and is not presenting: there they stay the flat page.
			if (Video_Shell_Presenting()) {
				Use_Holotable();
			}
		}

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual void Drag(int id, int arg, float fraction) override;
		virtual void Wheel(int id, int arg, int steps) override;
		virtual bool Tick(DWORD now) override;
		virtual int Abandoned(void) override {return(0);}

	private:
		CreditRollType const & Current(void) const {return(Rolls[Roll]);}
		float Scroll_Min(void) const {return(-VIEW_H * 0.82f);}
		float Scroll_Max(void) const {return(std::max(Scroll_Min(), Current().Height - VIEW_H * 0.55f));}
		float Progress(void) const;
		int Current_Section(void) const;

		void Select_Roll(int roll);
		void Restart(void);
		void Toggle_Pause(void);
		void Glide_To(float target);
		void Jump_To_Section(int section);

		void Render_Tabs(ShellCanvasClass & canvas);
		void Render_Roll(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Row(ShellCanvasClass & canvas, CreditRowType const & row, float x, float y, float w, unsigned accent);
		void Render_Controls(ShellCanvasClass & canvas, float x, float y, float w, float h);

		std::vector<CreditRollType> Rolls;
		int Roll;
		float Scroll;		// How far the roll has moved up, in design units.
		float Nudge;		// Distance still to glide after a scroll or jump.
		bool Paused;
		int SpeedIndex;
		DWORD LastTick;
		DWORD EndedAt;		// When the roll reached its end; 0 while it has not.
		bool Shown;
};


float CreditsScreenClass::Progress(void) const
{
	float span = Scroll_Max() - Scroll_Min();
	if (span <= 0.0f) return(1.0f);
	return(std::clamp((Scroll - Scroll_Min()) / span, 0.0f, 1.0f));
}


/// <returns>The section at the reading line, a little above the middle of the roll, or -1
/// before the first heading.</returns>
int CreditsScreenClass::Current_Section(void) const
{
	CreditRollType const & roll = Current();
	float reading = Scroll + VIEW_H * 0.4f;
	int found = -1;
	for (int index = 0; index < (int)roll.Sections.size(); index++) {
		if (roll.Rows[roll.Sections[index]].Y <= reading) found = index;
	}
	return(found);
}


void CreditsScreenClass::Select_Roll(int roll)
{
	int count = (int)Rolls.size();
	roll = ((roll % count) + count) % count;
	if (roll != Roll) {
		Roll = roll;
		Restart();
	}
}


void CreditsScreenClass::Restart(void)
{
	Scroll = Scroll_Min();
	Nudge = 0.0f;
	EndedAt = 0;
	Paused = false;
}


void CreditsScreenClass::Toggle_Pause(void)
{
	Paused = !Paused;
	if (!Paused && EndedAt != 0) {
		// The hold at the end starts over, so the next roll does not cut in at once.
		EndedAt = GetTickCount() | 1;
	}
}


void CreditsScreenClass::Glide_To(float target)
{
	target = std::clamp(target, Scroll_Min(), Scroll_Max());
	Nudge = target - Scroll;
	if (target < Scroll_Max()) EndedAt = 0;
}


void CreditsScreenClass::Jump_To_Section(int section)
{
	CreditRollType const & roll = Current();
	if (section < 0 || section >= (int)roll.Sections.size()) return;
	Glide_To(roll.Rows[roll.Sections[section]].Y - VIEW_H * 0.18f);
}


bool CreditsScreenClass::Tick(DWORD now)
{
	if (LastTick == 0) {
		LastTick = now;
		return(false);
	}
	DWORD elapsed = now - LastTick;
	if (elapsed < 15) return(false);
	LastTick = now;
	float seconds = std::min<DWORD>(elapsed, 100) / 1000.0f;
	bool moved = false;

	// A scroll or jump glides in rather than snapping.
	if (Nudge != 0.0f) {
		float target = std::clamp(Scroll + Nudge, Scroll_Min(), Scroll_Max());
		Nudge = target - Scroll;
		float step = Nudge * std::min(1.0f, seconds * 12.0f);
		if (std::fabs(Nudge - step) < 0.5f) step = Nudge;
		Scroll += step;
		Nudge -= step;
		moved = true;
	}

	if (Scroll < Scroll_Max()) {
		EndedAt = 0;
		if (!Paused) {
			Scroll = std::min(Scroll_Max(), Scroll + ROLL_RATE * SPEEDS[SpeedIndex] * seconds);
			moved = true;
		}
	}
	if (Scroll >= Scroll_Max() && EndedAt == 0) {
		EndedAt = now | 1;
		moved = true;
	}

	// Once a roll has held at its end for a while, the next one starts.
	if (EndedAt != 0 && !Paused && Nudge == 0.0f && now - EndedAt >= END_HOLD) {
		int next = (Roll + 1) % (int)Rolls.size();
		Roll = next;
		Restart();
		moved = true;
	}
	return(moved);
}


int CreditsScreenClass::Click(int id, int arg, int)
{
	switch (id) {
		case HIT_BACK:
			return(0);
		case HIT_TAB:
			Select_Roll(arg);
			break;
		case HIT_ROLL:
		case HIT_PAUSE:
			Toggle_Pause();
			break;
		case HIT_RESTART:
			Restart();
			break;
		case HIT_SPEED:
			SpeedIndex = std::clamp(arg, 0, SPEED_COUNT - 1);
			break;
		case HIT_SECTION:
			Jump_To_Section(arg);
			break;
	}
	return(-1);
}


int CreditsScreenClass::Key(int code, int)
{
	switch (code) {
		case VK_ESCAPE:
		case VK_BACK:
		case VK_RETURN:
			return(0);
		case VK_SPACE:
		case 'P':
			Toggle_Pause();
			break;
		case 'R':
			Restart();
			break;
		case VK_LEFT:
			Select_Roll(Roll - 1);
			break;
		case VK_RIGHT:
		case VK_TAB:
			Select_Roll(Roll + 1);
			break;
		case VK_UP:
			Glide_To(Scroll + Nudge - ROW_LINE * 2.0f);
			break;
		case VK_DOWN:
			Glide_To(Scroll + Nudge + ROW_LINE * 2.0f);
			break;
		case VK_PRIOR:
			Glide_To(Scroll + Nudge - VIEW_H * 0.8f);
			break;
		case VK_NEXT:
			Glide_To(Scroll + Nudge + VIEW_H * 0.8f);
			break;
		case VK_HOME:
			Glide_To(Scroll_Min());
			break;
		case VK_END:
			Glide_To(Scroll_Max());
			break;
		case VK_ADD:
		case VK_OEM_PLUS:
			SpeedIndex = std::min(SPEED_COUNT - 1, SpeedIndex + 1);
			break;
		case VK_SUBTRACT:
		case VK_OEM_MINUS:
			SpeedIndex = std::max(0, SpeedIndex - 1);
			break;
		default:
			if (code >= '1' && code < '1' + (int)Rolls.size()) {
				Select_Roll(code - '1');
			}
			break;
	}
	return(-1);
}


void CreditsScreenClass::Drag(int id, int, float fraction)
{
	if (id == HIT_SEEK) {
		Scroll = Scroll_Min() + (Scroll_Max() - Scroll_Min()) * std::clamp(fraction, 0.0f, 1.0f);
		Nudge = 0.0f;
		if (Scroll < Scroll_Max()) EndedAt = 0;
	}
}


void CreditsScreenClass::Wheel(int, int, int steps)
{
	Glide_To(Scroll + Nudge - steps * ROW_LINE * 3.0f);
}


void CreditsScreenClass::Render(ShellCanvasClass & canvas)
{
	if (!Shown) {
		Shown = true;
		Shell_Transition_Shown("the credits");
	}

	CreditRollType const & roll = Current();
	std::string status;
	if (Paused) {
		status = "PAUSED";
	} else if (EndedAt != 0) {
		status = "END OF ROLL";
	} else {
		status = std::string("ROLLING ") + SPEED_LABELS[SpeedIndex];
	}
	Header(canvas, "CREDITS", "CRD 07", {
		{"ROLL", roll.Name, roll.Accent, SHELL_BLACK},
		{"STATUS", status, SHELL_PANEL2, Paused ? SHELL_AMBER : SHELL_WHITE},
	});

	Render_Tabs(canvas);
	Render_Roll(canvas, ROLL_X, CONTENT_TOP, ROLL_W, CONTENT_BOTTOM - CONTENT_TOP);
	Render_Controls(canvas, SIDE_X, CONTENT_TOP, SIDE_W, CONTENT_BOTTOM - CONTENT_TOP);

	// The way out.
	float backx = SHELL_MARGIN + SHELL_CONTENT_W - 560.0f;
	Button(canvas, backx, SHELL_FOOT_Y, 560.0f, SHELL_FOOT_H, "BACK", HIT_BACK, 0, true);
}


void CreditsScreenClass::Render_Tabs(ShellCanvasClass & canvas)
{
	int count = (int)Rolls.size();
	float gap = 12.0f;
	float w = (SHELL_CONTENT_W - gap * (count - 1)) / count;
	for (int index = 0; index < count; index++) {
		CreditRollType const & roll = Rolls[index];
		float x = SHELL_MARGIN + index * (w + gap);
		bool selected = index == Roll;
		bool hover = Is_Hover(HIT_TAB, index);
		unsigned ink = SHELL_WHITE;
		unsigned soft = SHELL_MUTED;
		if (selected) {
			// The open roll's block is the focus mark (item 9).
			ShellFocusInkType const mark = Shell_Focus(canvas, x, TABS_Y, w, TABS_H);
			ink = mark.Ink;
			soft = mark.InkSoft;
			Shell_Focus_Frame(canvas, x, TABS_Y, w, TABS_H, 2.0f, mark);
		} else {
			canvas.Fill(x, TABS_Y, w, TABS_H, hover ? SHELL_PANEL2 : SHELL_PANEL);
			canvas.Frame(x, TABS_Y, w, TABS_H, 2.0f, hover ? SHELL_RULE2 : SHELL_RULE);
		}
		canvas.Fill(x, TABS_Y, 8.0f, TABS_H, roll.Accent);

		char code[8];
		snprintf(code, sizeof(code), "%02d", index + 1);
		canvas.Text(x + 36.0f, TABS_Y + 22.0f, code, SHELL_FONT_MONO, 22.0f, soft, SHELL_ALIGN_LEFT, 0.12f);
		canvas.Text(x + 36.0f, TABS_Y + 54.0f, roll.Name, SHELL_FONT_DISPLAY, 34.0f, ink, SHELL_ALIGN_LEFT, 0.1f);

		char detail[64];
		snprintf(detail, sizeof(detail), "%s " SHELL_DOT " %d CREDITS " SHELL_DOT " %d SECTIONS", roll.Year, roll.Credits, (int)roll.Sections.size());
		canvas.Text(x + w - 28.0f, TABS_Y + 22.0f, detail, SHELL_FONT_MONO, 22.0f, soft, SHELL_ALIGN_RIGHT, 0.1f);

		// How far through its roll the open tab is, along its foot.
		if (selected) {
			canvas.Fill(x, TABS_Y + TABS_H - 8.0f, w, 8.0f, SHELL_SOFT);
			canvas.Fill(x, TABS_Y + TABS_H - 8.0f, w * Progress(), 8.0f, roll.Accent);
		}
		Hit(x, TABS_Y, w, TABS_H, HIT_TAB, index);
	}
}


void CreditsScreenClass::Render_Row(ShellCanvasClass & canvas, CreditRowType const & row, float x, float y, float w, unsigned accent)
{
	float cx = x + w / 2.0f;
	switch (row.Kind) {
		case LINE_TITLE: {
			Fit_Line(canvas, cx, y + 60.0f, w - 160.0f, Shell_Upper(row.Left.c_str()).c_str(), SHELL_FONT_DISPLAY, 104.0f, SHELL_WHITE, SHELL_ALIGN_CENTER, 0.14f);
			canvas.Fill(cx - 120.0f, y + 200.0f, 240.0f, 8.0f, accent);
			break;
		}

		case LINE_HEADING: {
			float tw = Fit_Line(canvas, cx, y + 72.0f, w - 400.0f, Shell_Upper(row.Left.c_str()).c_str(), SHELL_FONT_DISPLAY, 42.0f, SHELL_WHITE, SHELL_ALIGN_CENTER, 0.12f);
			float rule = std::min(360.0f, (w - tw) / 2.0f - 80.0f);
			if (rule > 0.0f) {
				canvas.Fill(cx - tw / 2.0f - 48.0f - rule, y + 96.0f, rule, 2.0f, SHELL_RULE);
				canvas.Fill(cx + tw / 2.0f + 48.0f, y + 96.0f, rule, 2.0f, SHELL_RULE);
			}
			canvas.Fill(cx - 48.0f, y + 136.0f, 96.0f, 6.0f, accent);
			break;
		}

		case LINE_CENTER: {
			Fit_Line(canvas, cx, y + 10.0f, w - 160.0f, row.Left.c_str(), SHELL_FONT_BODY_BOLD, 32.0f, SHELL_WHITE, SHELL_ALIGN_CENTER);
			break;
		}

		case LINE_NOTE: {
			Fit_Line(canvas, cx, y + 8.0f, w - 160.0f, row.Left.c_str(), SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.06f);
			break;
		}

		case LINE_PAIR: {
			float half = w / 2.0f - 28.0f - 80.0f;
			if (!row.Left.empty()) {
				Fit_Line(canvas, cx - 28.0f, y + 16.0f, half, Shell_Upper(row.Left.c_str()).c_str(), SHELL_FONT_MONO, 24.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.12f);
			}
			if (!row.Left.empty() && !row.Right.empty()) {
				canvas.Fill(cx - 1.0f, y + 16.0f, 2.0f, 28.0f, SHELL_RULE2);
			}
			if (!row.Right.empty()) {
				Fit_Line(canvas, cx + 28.0f, y + 10.0f, half, row.Right.c_str(), SHELL_FONT_BODY_BOLD, 32.0f, SHELL_WHITE, SHELL_ALIGN_LEFT);
			}
			break;
		}
	}
}


void CreditsScreenClass::Render_Roll(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	CreditRollType const & roll = Current();
	Panel(canvas, x, y, w, h);
	float top = Panel_Head(canvas, x, y, w, roll.Code, roll.Name, roll.Accent);

	int section = Current_Section();
	char where[64];
	if (section >= 0) {
		snprintf(where, sizeof(where), "SECTION %d OF %d", section + 1, (int)roll.Sections.size());
	} else {
		snprintf(where, sizeof(where), "OPENING");
	}
	canvas.Text(x + w - 28.0f, y + 24.0f, where, SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);

	float vx = x + 2.0f;
	float vy = top;
	float vw = w - 4.0f;
	float vh = y + h - 2.0f - vy;
	Hit(vx, vy, vw, vh, HIT_ROLL, 0);

	canvas.Set_Clip(vx, vy, vw, vh);
	// On the holotable a roll line too long for its room scrolls on the page itself, not in a sprite: the roll moves
	// and a sprite is not clipped to the view. Such a line clips itself, so the view's clip is set again after it.
	bool const open = PageMarquees.Open;
	PageMarquees.Open = false;
	for (CreditRowType const & row : roll.Rows) {
		float ry = vy + row.Y - Scroll;
		if (ry + row.H < vy) continue;
		if (ry > vy + vh) break;
		Render_Row(canvas, row, vx, ry, vw, roll.Accent);
		canvas.Set_Clip(vx, vy, vw, vh);
	}
	PageMarquees.Open = open;

	// The roll fades in at the foot and out at the head.
	int const strips = 16;
	float const strip = 8.0f;
	for (int index = 0; index < strips; index++) {
		int alpha = 255 * (strips - index) / (strips + 1);
		canvas.Fill(vx, vy + index * strip, vw, strip, SHELL_PANEL, alpha);
		canvas.Fill(vx, vy + vh - (index + 1) * strip, vw, strip, SHELL_PANEL, alpha);
	}
	canvas.Clear_Clip();

	if (Paused) {
		float tagw = canvas.Measure("PAUSED", SHELL_FONT_MONO, 22.0f, 0.16f) + 48.0f;
		canvas.Fill(x + w / 2.0f - tagw / 2.0f, vy + vh - 80.0f, tagw, 48.0f, SHELL_AMBER);
		canvas.Text(x + w / 2.0f, vy + vh - 68.0f, "PAUSED", SHELL_FONT_MONO, 22.0f, SHELL_BLACK, SHELL_ALIGN_CENTER, 0.16f);
	}
}


void CreditsScreenClass::Render_Controls(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	CreditRollType const & roll = Current();
	Panel(canvas, x, y, w, h);
	float top = Panel_Head(canvas, x, y, w, "CTL", "PLAYBACK", SHELL_WHITE);

	float sx = x + 40.0f;
	float sw = w - 80.0f;
	int section = Current_Section();

	// What is on screen now.
	float ny = top + 32.0f;
	canvas.Text(sx, ny, "NOW SHOWING", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	std::string now = section >= 0 ? Shell_Upper(roll.Rows[roll.Sections[section]].Left.c_str()) : std::string(roll.Name);
	Marquee(canvas, sx, ny + 36.0f, sw, now.c_str(), SHELL_FONT_DISPLAY, 34.0f, SHELL_WHITE, 0.08f);

	// How far through the roll, with a mark for each section; drag it to scrub.
	float py = ny + 124.0f;
	char percent[16];
	snprintf(percent, sizeof(percent), "%d%%", (int)(Progress() * 100.0f + 0.5f));
	canvas.Text(sx, py, "PROGRESS", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	Digits(canvas, sx + sw, py - 4.0f, percent, SHELL_FONT_MONO, 26.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT);
	float by = py + 52.0f;
	bool seekhover = Is_Hover(HIT_SEEK, 0);
	canvas.Fill(sx, by, sw, 14.0f, SHELL_BLACK);
	canvas.Frame(sx, by, sw, 14.0f, 2.0f, seekhover ? SHELL_RULE2 : SHELL_RULE);
	float span = Scroll_Max() - Scroll_Min();
	if (span > 0.0f) {
		for (int index : roll.Sections) {
			float mark = std::clamp((roll.Rows[index].Y - VIEW_H * 0.4f - Scroll_Min()) / span, 0.0f, 1.0f);
			canvas.Fill(sx + sw * mark - 1.0f, by - 6.0f, 2.0f, 26.0f, SHELL_RULE2);
		}
	}
	canvas.Fill(sx, by, sw * Progress(), 14.0f, roll.Accent);
	canvas.Fill(sx + sw * Progress() - 6.0f, by - 14.0f, 12.0f, 42.0f, seekhover ? roll.Accent : SHELL_WHITE);
	Hit(sx - 12.0f, by - 24.0f, sw + 24.0f, 62.0f, HIT_SEEK, 0, SHELL_HIT_DRAG);

	// The pace.
	float vy = by + 72.0f;
	canvas.Text(sx, vy, "SPEED", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	float gap = 12.0f;
	float segw = (sw - gap * (SPEED_COUNT - 1)) / SPEED_COUNT;
	float segy = vy + 40.0f;
	for (int index = 0; index < SPEED_COUNT; index++) {
		float segx = sx + index * (segw + gap);
		bool selected = index == SpeedIndex;
		bool hover = Is_Hover(HIT_SPEED, index);
		unsigned ink = SHELL_WHITE;
		if (selected) {
			// The chosen pace's block is the focus mark (item 9).
			ShellFocusInkType const mark = Shell_Focus(canvas, segx, segy, segw, 72.0f);
			ink = mark.Ink;
			Shell_Focus_Frame(canvas, segx, segy, segw, 72.0f, 2.0f, mark);
		} else {
			canvas.Fill(segx, segy, segw, 72.0f, hover ? SHELL_PANEL2 : SHELL_BLACK);
			canvas.Frame(segx, segy, segw, 72.0f, 2.0f, hover ? SHELL_SOFT : SHELL_RULE2);
		}
		canvas.Text(segx + segw / 2.0f, segy + 20.0f, SPEED_LABELS[index], SHELL_FONT_MONO, 28.0f, ink, SHELL_ALIGN_CENTER, 0.08f);
		Hit(segx, segy, segw, 72.0f, HIT_SPEED, index);
	}

	// Pause and restart.
	float ky = segy + 72.0f + 32.0f;
	float kw = (sw - gap) / 2.0f;
	Button(canvas, sx, ky, kw, 96.0f, Paused ? "RESUME" : "PAUSE", HIT_PAUSE, 0, Paused);
	Button(canvas, sx + kw + gap, ky, kw, 96.0f, "RESTART", HIT_RESTART, 0, false);

	// Every section of the roll, the one showing marked; a click jumps to it.
	float ly = ky + 96.0f + 40.0f;
	canvas.Fill(x, ly - 20.0f, w, 2.0f, SHELL_SEPARATOR);
	canvas.Text(sx, ly, "SECTIONS", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	float listy = ly + 40.0f;
	float rowh = 60.0f;
	int count = (int)roll.Sections.size();
	int rows = std::max(1, (int)((y + h - 20.0f - listy) / rowh));
	int first = std::clamp(section - rows / 2, 0, std::max(0, count - rows));
	if (count > rows) {
		char more[48];
		snprintf(more, sizeof(more), "%d" SHELL_EN_DASH "%d OF %d", first + 1, std::min(first + rows, count), count);
		canvas.Text(sx + sw, ly, more, SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.1f);
	}
	if (count == 0) {
		canvas.Text(x + w / 2.0f, listy + 20.0f, "NO SECTIONS IN THIS ROLL", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.14f);
	}
	for (int row = 0; row < rows && first + row < count; row++) {
		int index = first + row;
		float ry = listy + row * rowh;
		bool active = index == section;
		bool hover = Is_Hover(HIT_SECTION, index);
		if (active || hover) {
			canvas.Fill(x + 2.0f, ry, w - 4.0f, rowh - 4.0f, SHELL_PANEL2);
		}
		if (active) {
			canvas.Fill(x + 2.0f, ry, 6.0f, rowh - 4.0f, roll.Accent);
		}
		char number[8];
		snprintf(number, sizeof(number), "%02d", index + 1);
		canvas.Text(sx, ry + 16.0f, number, SHELL_FONT_MONO, 20.0f, active ? roll.Accent : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.1f);
		Fit_Line(canvas, sx + 60.0f, ry + 12.0f, sw - 70.0f, Shell_Upper(roll.Rows[roll.Sections[index]].Left.c_str()).c_str(), SHELL_FONT_BODY_BOLD, 26.0f, active || hover ? SHELL_WHITE : SHELL_SOFT);
		Hit(x, ry, w, rowh, HIT_SECTION, index);
	}
}

}


bool Shell_Credits_Screen(void)
{
	if (!Shell_Dialogs_Available() || !Shell_Menu_Available()) {
		return(false);
	}

	Shell_Mark_Transition("opening the credits");

	// The credits have their own song; whatever was playing comes back afterwards.
	ThemeType previous = Theme.What_Is_Playing();
	bool wasplaying = previous != THEME_NONE && Theme.Still_Playing();
	ThemeType song = Theme.From_Name("MADRAP");
	bool started = false;
	if (song != THEME_NONE && Theme.Is_Available(song) && song != previous) {
		Theme.Stop();
		Theme.Play_Song(song);
		started = true;
	}

	{
		CreditsScreenClass screen;
		screen.Run();
	}

	if (started) {
		Theme.Stop();
		if (wasplaying && Theme.Is_Available(previous)) {
			Theme.Play_Song(previous);
		}
	}
	return(true);
}


void Shell_Credits_Holo_Shoot(char const * folder, char const * scheme)
{
	CreditsScreenClass screen;
	screen.Holo_Shot_Page(folder, "credits", scheme, [](ShellScreenClass & shown, void *) {
		shown.Shot_Key(VK_RIGHT);
	}, nullptr, "roll");
	// The same page drawn flat (the holotable off), as it always was.
	{
		char path[MAX_PATH];
		snprintf(path, sizeof(path), "%s/p2_credits_%s_flat_1920x1080.bmp", folder, scheme);
		screen.Snapshot(path, 1920, 1080);
	}
}
