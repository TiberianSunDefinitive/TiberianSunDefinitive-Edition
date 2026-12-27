/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Tunnel roofs (tunnelroof.h): which animations are roofs and the depth offset each is drawn with.

#include "tunnelroof.h"

#include <cstdio>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

void Test_Kinds()
{
	Check(TunnelRoof::Kind_Of("TUNTOP01") == 1 && TunnelRoof::Kind_Of("TUNTOP02") == 1, "TUNTOP01 and 02 are back roofs");
	Check(TunnelRoof::Kind_Of("TUNTOP03") == 2 && TunnelRoof::Kind_Of("TUNTOP04") == 2, "TUNTOP03 and 04 are front roofs");
	Check(TunnelRoof::Kind_Of("tuntop03") == 2, "names compare without case");
	Check(TunnelRoof::Kind_Of("TUNTOP05") == 0 && TunnelRoof::Kind_Of("TUNTOP0") == 0 && TunnelRoof::Kind_Of("TUNTOP010") == 0,
		"other names are no roof");
	Check(TunnelRoof::Kind_Of("PTOPA01") == 1 && TunnelRoof::Kind_Of("ptopb03") == 2 && TunnelRoof::Roof_Number("PTOPD04") == 4, "the roofs of the further tunnel sets count the same way");
	Check(!TunnelRoof::Is_Roof("PTOPE01") && !TunnelRoof::Is_Roof("PTOPA05") && !TunnelRoof::Is_Roof("PTUNA01"), "and no other names of that kind");
	Check(TunnelRoof::Kind_Of("") == 0 && TunnelRoof::Kind_Of(nullptr) == 0, "empty and null names are no roof");
}

void Test_Draw_ZAdjust()
{
	// cell.cpp attaches every roof at -45 (saved, in the sync checksum); every stock theatre gives the front roofs -100.
	Check(TunnelRoof::Draw_ZAdjust(2, -45, -100) == -100, "a front roof is drawn at its theatre ZAdjust (item 23a)");
	Check(TunnelRoof::Draw_ZAdjust(2, -45, TunnelRoof::NO_THEATRE_ZADJUST) == -45,
		"a front roof no tile set attaches keeps its own value");
	Check(TunnelRoof::Draw_ZAdjust(1, -45, -10) == -45, "a back roof keeps -45");
	Check(TunnelRoof::Draw_ZAdjust(0, 7, -100) == 7, "anything else keeps its ZAdjust");
}

void Test_Per_Pixel()
{
	Check(TunnelRoof::Plateau_Level(1, 2) == 6 && TunnelRoof::Plateau_Level(2, 6) == 6,
		"a back roof lies four levels above its tunnel cell, a front roof on its anchor's level");
	int slot = -9, level = -9, cls = -9;
	TunnelRoof::Unpack_Code(TunnelRoof::Pack_Code(5, 6, 3), slot, level, cls);
	Check(slot == 5 && level == 6 && cls == 3, "a roof code holds its slot, level and ground class");
	TunnelRoof::Unpack_Code(TunnelRoof::Pack_Code(0, 0, -1), slot, level, cls);
	Check(slot == 0 && level == 0 && cls == -1 && TunnelRoof::Pack_Code(0, 0, -1) > 1.5f, "every code is above an object light share (at most 1)");
	Check(float(int(TunnelRoof::Pack_Code(15, 31, 15))) == TunnelRoof::Pack_Code(15, 31, 15), "the largest code is an exact float");
	float mx = 0.0f, my = 0.0f;
	TunnelRoof::Screen_To_Map(24.0f, 12.0f, 0.0f, 0.0f, mx, my);
	Check(mx == 1.0f && my == 0.0f, "24 px right and 12 down is one cell along X");
	TunnelRoof::Screen_To_Map(-24.0f, 12.0f, 0.0f, 0.0f, mx, my);
	Check(mx == 0.0f && my == 1.0f, "24 px left and 12 down is one cell along Y");
	TunnelRoof::Screen_To_Map(0.0f, -60.0f, 2.0f, 6.0f, mx, my);
	Check(mx == 0.0f && my == 0.0f, "a pixel four levels up on the plateau is over the same cell as its foot");
}

void Test_Band_Lines()
{
	float l[TunnelRoof::BAND_LINE_FLOATS];
	Check(TunnelRoof::Roof_Number("TUNTOP03") == 3 && TunnelRoof::Roof_Number("tuntop01") == 1 && TunnelRoof::Roof_Number("TUNNEL") == 0,
		"roofs are numbered from their names");
	Check(!TunnelRoof::Band_Lines("TUNTOP05", l) && !TunnelRoof::Band_Lines(nullptr, l) && !TunnelRoof::Band_Lines("PTOPA01", l), "only the roofs have band lines, of the narrow ones the front roofs");
	// Pixels read off the stock art (frame 0, Temperate and Snow alike).
	Check(TunnelRoof::Band_Lines("TUNTOP03", l), "TUNTOP03 has lines");
	Check(TunnelRoof::Band_Weight(l, 10.5f, 35.5f) > 0.99f, "TUNTOP03: the rubble at the far corner is band");
	Check(TunnelRoof::Band_Weight(l, 100.5f, 45.5f) < 0.01f, "TUNTOP03: the slab is not");
	Check(TunnelRoof::Band_Lines("TUNTOP04", l), "TUNTOP04 has lines");
	Check(TunnelRoof::Band_Weight(l, 130.5f, 30.5f) > 0.99f, "TUNTOP04: the rubble at the far corner is band");
	Check(TunnelRoof::Band_Weight(l, 40.5f, 35.5f) < 0.01f, "TUNTOP04: the slab is not");
	Check(TunnelRoof::Band_Lines("TUNTOP01", l), "TUNTOP01 has lines");
	Check(TunnelRoof::Band_Weight(l, 60.5f, 20.5f) < 0.01f, "TUNTOP01: the block top is not band");
	Check(TunnelRoof::Band_Weight(l, 10.5f, 100.5f) < 0.01f, "TUNTOP01: the block's end face is not band");
	Check(TunnelRoof::Band_Weight(l, 80.5f, 60.5f) > 0.99f, "TUNTOP01: the long rubble strip is band");
	Check(TunnelRoof::Band_Weight(l, 150.5f, 20.5f) > 0.99f, "TUNTOP01: the rubble past the block's end is band");
	Check(TunnelRoof::Band_Lines("TUNTOP02", l), "TUNTOP02 has lines");
	Check(TunnelRoof::Band_Weight(l, 115.5f, 20.5f) < 0.01f, "TUNTOP02: the block top is not band");
	Check(TunnelRoof::Band_Weight(l, 165.5f, 100.5f) < 0.01f, "TUNTOP02: the block's end face is not band");
	Check(TunnelRoof::Band_Weight(l, 95.5f, 60.5f) > 0.99f, "TUNTOP02: the long rubble strip is band");
	Check(TunnelRoof::Band_Weight(l, 25.5f, 20.5f) > 0.99f, "TUNTOP02: the rubble past the block's end is band");
	// The narrow roofs: the point behind the middle of the portal is ground, the face under the plateau is not.
	Check(TunnelRoof::Band_Lines("PTOPA03", l) && l[2] == 163.2f && TunnelRoof::Band_Lines("ptopb03", l) && l[2] == 139.2f && TunnelRoof::Band_Lines("PTOPD03", l) && l[2] == 139.2f,
		"over one lane the band of roof 03 begins nearer to its left than over two");
	Check(TunnelRoof::Band_Lines("PTOPA04", l) && l[2] == 49.2f && TunnelRoof::Band_Lines("PTOPC04", l) && l[2] == 49.2f, "roof 04 has the same band at both widths");
	Check(TunnelRoof::Band_Weight(l, 45.5f, 10.5f) > 0.99f && TunnelRoof::Band_Weight(l, 20.5f, 60.5f) < 0.01f, "its plateau is band, its portal is not");
}

}

int main(void)
{
	Test_Kinds();
	Test_Draw_ZAdjust();
	Test_Per_Pixel();
	Test_Band_Lines();
	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILED");
	return Failures == 0 ? 0 : 1;
}
