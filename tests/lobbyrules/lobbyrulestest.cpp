/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The LAN lobby's rules: seats, the files a host sends, their blocks, the option numbers and the
// list of received maps.

#include "lobbyrules.h"

#include <cstdio>
#include <cstring>
#include <string>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


void Test_Seats_And_Texts(void)
{
	Check(LobbyRules::Has_Room(0) && LobbyRules::Has_Room(15), "the sixteenth seat is still given");
	Check(!LobbyRules::Has_Room(16), "a room of sixteen is full");

	char text[4] = {'a', 'b', 'c', 'd'};
	LobbyRules::End_Text(text);
	Check(std::strcmp(text, "abc") == 0, "a text as long as its field ends inside it");
	char shorter[4] = "a";
	LobbyRules::End_Text(shorter);
	Check(std::strcmp(shorter, "a") == 0, "a shorter text is left alone");

	Check(LobbyRules::Is_Full_Serial("1234567890123456789012"), "a serial of 22 characters is whole");
	Check(!LobbyRules::Is_Full_Serial(""), "an empty serial is not");
	Check(!LobbyRules::Is_Full_Serial("7"), "a serial of one digit is not");
}


void Test_File_Names(void)
{
	Check(LobbyRules::Is_Map_File_Name("Arena.mpr"), "a loose .mpr is a map");
	Check(LobbyRules::Is_Map_File_Name("SS_ARENA.MAP"), "a loose .MAP is a map");
	Check(LobbyRules::Is_Map_File_Name("My arena, take 2 (final).Mpr"), "a long name with spaces is a map");
	Check(LobbyRules::Is_Map_File_Name("Arena v1.2.map"), "a name with a second dot is a map");
	Check(LobbyRules::Is_Map_File_Name("RandMap.Sed") && LobbyRules::Is_Map_File_Name("RANDMAP.SED"), "the random map is a map");
	Check(LobbyRules::Is_Map_File_Name(std::string(251, 'a') + ".map"), "a name of 255 characters is a map");

	Check(!LobbyRules::Is_Map_File_Name(""), "no name is no map");
	Check(!LobbyRules::Is_Map_File_Name("Arena"), "a name without an extension is no map");
	Check(!LobbyRules::Is_Map_File_Name(".mpr"), "an extension alone is no map");
	Check(!LobbyRules::Is_Map_File_Name("Arena.txt"), "another extension is no map");
	Check(!LobbyRules::Is_Map_File_Name("Arena.map.txt"), "only the last extension counts");
	Check(!LobbyRules::Is_Map_File_Name("Other.Sed"), "another .sed is no map");
	Check(!LobbyRules::Is_Map_File_Name("Preview.bin"), "the preview is no map");
	Check(!LobbyRules::Is_Map_File_Name(std::string(252, 'a') + ".map"), "a name of 256 characters is no map");

	Check(!LobbyRules::Is_Bare_File_Name("Maps\\Arena.map"), "a name with a folder is not bare");
	Check(!LobbyRules::Is_Bare_File_Name("Maps/Arena.map"), "neither with the other slash");
	Check(!LobbyRules::Is_Bare_File_Name("C:Arena.map"), "a name with a drive is not bare");
	Check(!LobbyRules::Is_Bare_File_Name(".") && !LobbyRules::Is_Bare_File_Name(".."), "dots are no file name");
	Check(!LobbyRules::Is_Bare_File_Name("Arena.map.") && !LobbyRules::Is_Bare_File_Name("Arena.map "), "no dot or space at the end");
	Check(!LobbyRules::Is_Bare_File_Name("Arena*.map") && !LobbyRules::Is_Bare_File_Name("Arena\t.map"), "no wildcards or control characters");
	Check(!LobbyRules::Is_Bare_File_Name("aux.map") && !LobbyRules::Is_Bare_File_Name("COM1.map"), "a device name is no file name");
	Check(LobbyRules::Is_Bare_File_Name("Auxiliary.map") && LobbyRules::Is_Bare_File_Name("Com10.map"), "a longer word is one");
	Check(LobbyRules::Is_Bare_File_Name("Ar\xE9na.map"), "letters past ASCII are kept");

	Check(LobbyRules::Is_Working_File_Name("randmap.sed") && LobbyRules::Is_Working_File_Name("Preview.bin"), "the game's own working files");
	Check(!LobbyRules::Is_Working_File_Name("Arena.map"), "a map is not one of them");
}


void Test_Offered_Files(void)
{
	Check(LobbyRules::Is_Offered_File("Arena.mpr", "ARENA.MPR"), "the map waited for is taken");
	Check(LobbyRules::Is_Offered_File("Twelve12.map", "Twelve12.map"), "a name of twelve characters travels whole");
	Check(LobbyRules::Is_Offered_File("A longer name.map", "A longer nam"), "a longer one by its first twelve");
	Check(!LobbyRules::Is_Offered_File("A longer name.map", "A longer"), "fewer than twelve do not name it");
	Check(!LobbyRules::Is_Offered_File("Arena.mpr", "Arena.m"), "a part of a short name does not either");
	Check(!LobbyRules::Is_Offered_File("Arena.mpr", "Other.mpr"), "another map is not the one waited for");
	Check(LobbyRules::Is_Offered_File("Preview.bin", "Preview.bin"), "the preview is taken when it is waited for");
	Check(!LobbyRules::Is_Offered_File("Arena.mpr", "Preview.bin") && !LobbyRules::Is_Offered_File("Preview.bin", "Arena.mpr"), "a map and the preview are told apart");
	Check(!LobbyRules::Is_Offered_File("", ""), "nothing is taken when nothing is waited for");
	Check(!LobbyRules::Is_Offered_File("Arena.txt", "Arena.txt"), "a file that is no map is not taken");
}


void Test_Listed_Texts(void)
{
	for (char const * const name : {"Terraces", "Sun, sand and sea", "Ben: 2nd", " ", ""}) {
		std::string listed = LobbyRules::To_Listed(name);
		Check(!listed.empty() && listed.find_first_of(",:") == std::string::npos, "a text travels without the string's own separators");
		LobbyRules::From_Listed(listed.data());
		Check(std::strcmp(listed.c_str(), name) == 0, "and arrives as it was");
	}
}


void Test_Lists_And_Marks(void)
{
	Check(LobbyRules::Is_New_List(1, 0) && LobbyRules::Is_New_List(8, 7), "a list with a higher number is new");
	Check(!LobbyRules::Is_New_List(7, 7) && !LobbyRules::Is_New_List(6, 7), "the same one again or an older one is not");

	Check(LobbyRules::Mark_Counts(5, 5) && LobbyRules::Mark_Counts(6, 5), "a mark for the present seats counts");
	Check(!LobbyRules::Mark_Counts(4, 5), "one given for the seats before does not");
	Check(!LobbyRules::Mark_Counts(0, 0), "a mark that names no list is none");
}


void Test_Blocks(void)
{
	Check(LobbyRules::Block_Count(0) == 0, "an empty file has no blocks");
	Check(LobbyRules::Block_Count(1) == 1 && LobbyRules::Block_Count(192) == 1, "one block up to 192 bytes");
	Check(LobbyRules::Block_Count(193) == 2, "a second one from 193");
	Check(LobbyRules::Block_Count(LobbyRules::MAX_FILE_LENGTH) == 65536, "the longest file has 65536");
	Check(LobbyRules::Block_Count(LobbyRules::MAX_FILE_LENGTH + 1) == 0, "a longer file has none");
	Check(LobbyRules::Block_Count(0xFFFFFFFFu) == 0, "nor has the largest number");

	Check(LobbyRules::Block_Fits(0, 192, 192, 400) && LobbyRules::Block_Fits(1, 192, 192, 400), "whole blocks fit");
	Check(LobbyRules::Block_Fits(2, 16, 192, 400), "the last one carries the rest, in a packet of full size");
	Check(LobbyRules::Block_Fits(2, 16, 16, 400), "or in a packet cut to it");
	Check(!LobbyRules::Block_Fits(3, 0, 192, 400), "there is no block past the end");
	Check(!LobbyRules::Block_Fits(2, 192, 192, 400), "the last block has no more than the rest");
	Check(!LobbyRules::Block_Fits(0, 191, 192, 400), "a block has no less than its share");
	Check(!LobbyRules::Block_Fits(0, 192, 191, 400), "a block that did not arrive whole does not fit");
	Check(!LobbyRules::Block_Fits(0, 192, -4, 400), "nor does one without content");
	Check(LobbyRules::Block_Fits(65535, 192, 192, LobbyRules::MAX_FILE_LENGTH), "the last block of the longest file fits");
	Check(!LobbyRules::Block_Fits(0, 0, 192, 0), "an empty file takes no block");
}


void Test_Option_Numbers(void)
{
	Check(LobbyRules::Unit_Count(10) == 10 && LobbyRules::Unit_Count(-1) == 0 && LobbyRules::Unit_Count(101) == 100, "units: 0 to 100");
	Check(LobbyRules::Tech_Level(7) == 7 && LobbyRules::Tech_Level(0) == 1 && LobbyRules::Tech_Level(11) == 10, "tech level: 1 to 10");
	Check(LobbyRules::Credits(5000) == 5000 && LobbyRules::Credits(-1) == 0 && LobbyRules::Credits(1000001) == 1000000, "credits: 0 to a million");
	Check(LobbyRules::Game_Speed(3) == 3 && LobbyRules::Game_Speed(-1) == 0 && LobbyRules::Game_Speed(7) == 6, "game speed: 0 to 6");
	Check(LobbyRules::Computer_Players(7) == 7 && LobbyRules::Computer_Players(-1) == 0 && LobbyRules::Computer_Players(16) == 15, "computer players: 0 to 15");
	Check(LobbyRules::Computer_Level(1) == 1 && LobbyRules::Computer_Level(-1) == 0 && LobbyRules::Computer_Level(3) == 2, "computer level: 0 to 2");
	Check(LobbyRules::Max_Ahead(6) == 6 && LobbyRules::Max_Ahead(0) == 2 && LobbyRules::Max_Ahead(1000) == 250, "command delay: 2 to 250 frames");
}


void Test_Received_List(void)
{
	Check(LobbyRules::Noted_Digest("", "Arena.mpr").empty(), "an empty list knows no map");

	std::string list = LobbyRules::Note_Received("", "Arena.mpr", "FILE-00000001");
	Check(list == "FILE-00000001 Arena.mpr\r\n", "a map takes one line");
	Check(LobbyRules::Noted_Digest(list, "ARENA.MPR") == "FILE-00000001", "it is found in any case");
	Check(LobbyRules::Noted_Digest(list, "Arena").empty(), "a part of the name is not it");

	list = LobbyRules::Note_Received(list, "A longer name.map", "FILE-00000002");
	Check(LobbyRules::Noted_Digest(list, "A longer name.map") == "FILE-00000002", "a name with spaces is found whole");
	Check(LobbyRules::Noted_Digest(list, "Arena.mpr") == "FILE-00000001", "the map before it is kept");

	list = LobbyRules::Note_Received(list, "arena.mpr", "FILE-00000003");
	Check(list == "FILE-00000002 A longer name.map\r\nFILE-00000003 arena.mpr\r\n", "a map received again replaces its line");

	list = LobbyRules::Note_Received("FILE-00000004 Last.map", "Arena.mpr", "FILE-00000001");
	Check(LobbyRules::Noted_Digest(list, "Last.map") == "FILE-00000004", "a last line without an end is kept");
}

}

int main()
{
	Test_Seats_And_Texts();
	Test_File_Names();
	Test_Offered_Files();
	Test_Listed_Texts();
	Test_Lists_And_Marks();
	Test_Blocks();
	Test_Option_Numbers();
	Test_Received_List();

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
