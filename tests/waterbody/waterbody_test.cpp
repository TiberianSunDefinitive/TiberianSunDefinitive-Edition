/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Water body analysis (waterbody.h): labels, widths, classes and the flow of river-like water.

#include "waterbody.h"

#include <chrono>
#include <cmath>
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

struct Map
{
	int N;
	std::vector<uint8_t> Water;
	std::vector<int8_t> Height;
	std::vector<uint8_t> OnMap;
	std::vector<WaterBody::Fall> Falls;
	explicit Map(int n) : N(n), Water(size_t(n) * size_t(n), 0), Height(size_t(n) * size_t(n), 0) {}
	size_t At(int x, int y) const { return size_t(x) + size_t(y) * size_t(N); }
	void Fill(int x0, int y0, int x1, int y1, int8_t h = 0)
	{
		for (int y = y0; y <= y1; ++y) {
			for (int x = x0; x <= x1; ++x) {
				Water[At(x, y)] = 1;
				Height[At(x, y)] = h;
			}
		}
	}
	WaterBody::Analysis Run() const
	{
		WaterBody::Analysis a;
		WaterBody::Analyse(N, Water.data(), Height.data(), Falls, a, OnMap.empty() ? nullptr : OnMap.data());
		return a;
	}
};

float Len(WaterBody::Analysis const & a, size_t i)
{
	return std::sqrt(a.FlowX[i] * a.FlowX[i] + a.FlowY[i] * a.FlowY[i]);
}

float Dot(WaterBody::Analysis const & a, size_t i, float x, float y)
{
	float const l = Len(a, i);
	return l > 0.0f ? (a.FlowX[i] * x + a.FlowY[i] * y) / l : 0.0f;
}

void Test_Labels(void)
{
	Map m(40);
	m.Fill(2, 2, 5, 5);
	m.Fill(20, 20, 23, 23);
	WaterBody::Analysis a = m.Run();
	Check(a.Bodies.size() == 2, "two separate ponds are two bodies");
	Check(a.Label[m.At(3, 3)] != a.Label[m.At(21, 21)], "their cells carry different labels");
	Check(a.Label[m.At(10, 10)] == 0, "land has no label");
	Check(a.Bodies[0].Cells == 16, "area counted");

	Map d(40);
	for (int i = 0; i < 12; ++i) {
		d.Fill(5 + i, 5 + i, 5 + i, 5 + i);
	}
	a = d.Run();
	Check(a.Bodies.size() == 1, "a diagonal channel one cell wide is one body");
	Check(a.Half[d.At(10, 10)] == 1.0f, "its half width is one");

	Map h(40);
	h.Fill(5, 5, 10, 10, 0);
	h.Fill(11, 5, 16, 10, 3);
	a = h.Run();
	Check(a.Bodies.size() == 2, "water at another height is another body");
	Check(a.Half[h.At(10, 7)] <= 3.0f, "the step counts as shore");

	Map one(20);
	one.Fill(7, 7, 7, 7);
	a = one.Run();
	Check(a.Bodies.size() == 1 && a.Class[one.At(7, 7)] == 0.0f, "a single cell is the narrowest class");
	Check(a.Chan[one.At(7, 7)] == 0, "and has no channel or flow");
}

void Test_Width_And_Class(void)
{
	Map m(100);
	m.Fill(2, 10, 60, 10);			// 1 wide
	m.Fill(2, 20, 60, 22);			// 3 wide
	m.Fill(2, 30, 60, 35);			// 6 wide
	m.Fill(10, 50, 24, 64);			// 15 square lake
	m.Fill(40, 40, 94, 94);			// 55 square sea
	WaterBody::Analysis a = m.Run();
	Check(a.Half[m.At(30, 10)] == 1.0f, "a one-cell stream: half width 1");
	Check(a.Half[m.At(30, 21)] == 2.0f && a.Half[m.At(30, 20)] == 2.0f, "a three-cell river: half width 2 across the whole width");
	Check(a.Half[m.At(30, 32)] >= 3.0f && a.Half[m.At(30, 35)] >= 3.0f, "a six-cell river: half width 3 or more to the bank");
	float const stream = a.Class[m.At(30, 10)];
	float const river = a.Class[m.At(30, 21)];
	float const wide = a.Class[m.At(30, 32)];
	float const lake = a.Class[m.At(17, 57)];
	float const sea = a.Class[m.At(67, 67)];
	std::printf("classes: stream %.2f river %.2f wide river %.2f lake %.2f sea %.2f\n", stream, river, wide, lake, sea);
	Check(stream < river && river < wide && wide < lake && lake < sea, "the class grows stream, river, wide river, lake, sea");
	Check(stream < 0.05f, "a stream is at the bottom of the scale");
	Check(lake > 0.5f && lake < 0.9f, "a lake is in the middle");
	Check(sea > 0.95f, "open sea is at the top");
	Check(a.Class[m.At(45, 45)] > 0.9f, "water near the shore of a big sea is still open sea (the width covers it)");
}

void Test_Pond_And_Shape(void)
{
	Map m(60);
	m.Fill(5, 5, 9, 9);				// 5 x 5 pond
	m.Fill(20, 20, 50, 22);			// canal
	WaterBody::Analysis a = m.Run();
	Check(a.Chan[m.At(7, 7)] == 0, "a pond is not a channel");
	Check(a.FlowX[m.At(7, 7)] == 0.0f && a.FlowY[m.At(7, 7)] == 0.0f, "a pond has no flow");
	Check(a.Shape[m.At(7, 7)] < 40, "a pond reads as open");
	Check(a.Shape[m.At(30, 21)] > 150, "a canal reads as elongated");
	Check(a.Class[m.At(7, 7)] < 0.5f, "a pond stays small in class");
}

void Test_Flow_To_Outlet(void)
{
	Map m(100);
	m.Fill(0, 40, 50, 42);			// river, 3 wide, fed from map edge, running east
	m.Fill(51, 25, 80, 57);			// a lake it opens into
	WaterBody::Analysis a = m.Run();
	Check(a.Channels.size() == 1 && a.Channels[0].Mouths == 1, "one channel with one mouth");
	Check(a.Channels[0].Mode == WaterBody::FLOW_MOUTH, "the outlet is the sink");
	bool toward = true;
	for (int x = 8; x <= 48; ++x) {
		toward = toward && Dot(a, m.At(x, 41), 1.0f, 0.0f) > 0.95f;
	}
	Check(toward, "the river flows east, toward the lake, along its whole length");
	Check(Len(a, m.At(20, 41)) >= WaterBody::SPEED_MIN - 0.01f, "at least the minimum speed");
	Check(Len(a, m.At(65, 41)) == 0.0f, "the lake has no flow");

	Map w(100);
	w.Fill(0, 40, 50, 40);			// the same river, one cell wide, and one 5 wide
	w.Fill(0, 60, 50, 64);
	w.Fill(51, 30, 80, 70);
	a = w.Run();
	Check(Len(a, w.At(25, 40)) > Len(a, w.At(25, 62)), "the narrow channel runs faster than the wider one");
}

void Test_River_With_Fall(void)
{
	Map m(100);
	m.Fill(5, 40, 50, 42, 4);		// upstream river
	m.Fill(53, 38, 90, 44, 0);		// the pool below, 7 wide: wide, not a channel
	WaterBody::Fall f;
	f.X = 54.0f;
	f.Y = 41.5f;
	f.DirX = 1.0f;
	f.DirY = 0.0f;
	f.LipX = 51.5f;
	f.LipY = 41.5f;
	f.HasLip = true;
	f.Height = 0;
	f.TopHeight = 4;
	m.Falls.push_back(f);
	WaterBody::Analysis a = m.Run();
	bool found = false;
	for (WaterBody::Channel const & c : a.Channels) {
		found = found || c.Mode == WaterBody::FLOW_LIP;
	}
	Check(found, "the river above the fall is solved with the lip as the sink");
	bool toward = true;
	for (int x = 8; x <= 49; ++x) {
		toward = toward && Dot(a, m.At(x, 41), 1.0f, 0.0f) > 0.95f;
	}
	Check(toward, "it flows toward the fall along its whole length");
	Check(Len(a, m.At(49, 41)) > Len(a, m.At(10, 41)) + 0.1f, "the water quickens toward the lip");
	Check(Len(a, m.At(50, 41)) > 0.85f, "and is near full speed at the lip");

}

void Test_Foot_Source(void)
{
	// A channel below a fall with no outlet: it flows away from the fall's foot.
	Map m(100);
	m.Fill(30, 40, 70, 42, 0);
	WaterBody::Fall f;
	f.X = 32.0f;
	f.Y = 41.5f;
	f.DirX = 1.0f;
	f.Height = 0;
	f.TopHeight = 3;
	m.Falls.push_back(f);
	WaterBody::Analysis a = m.Run();
	Check(a.Channels.size() == 1 && a.Channels[0].Mode == WaterBody::FLOW_FOOT, "a channel at a fall's foot has the foot as its source");
	Check(Dot(a, m.At(50, 41), 1.0f, 0.0f) > 0.95f, "and flows away from it");
}

void Test_No_Clear_Direction(void)
{
	// Closed inland canals have no source and stand still.
	Map inland(100);
	inland.Fill(10, 20, 60, 21);
	inland.Fill(10, 60, 11, 95);
	WaterBody::Analysis a = inland.Run();
	Check(a.Channels.size() == 2, "two closed canals");
	Check(a.Channels[0].Mode == WaterBody::FLOW_NONE && a.Channels[1].Mode == WaterBody::FLOW_NONE, "landlocked canals stand still");

	// Edge-fed canals along x run toward ground +x; along y they run north, the map-fixed sign.
	Map m(100);
	m.Fill(0, 20, 60, 21);
	m.Fill(10, 60, 11, 99);
	a = m.Run();
	Check(a.Channels.size() == 2, "two edge-fed canals");
	Check(a.Channels[0].Mode == WaterBody::FLOW_AXIS && a.Channels[1].Mode == WaterBody::FLOW_AXIS, "each gets the long-axis current");
	Check(Dot(a, m.At(30, 20), 1.0f, 0.0f) > 0.99f, "along x the current runs east");
	Check(Dot(a, m.At(10, 80), 0.0f, -1.0f) > 0.99f, "along y the current runs north");
	Check(std::abs(Len(a, m.At(30, 20)) - WaterBody::SPEED_GENTLE) < 0.05f, "and is gentle");

	// Open at both ends along the map edge into wider water: no clear outlet, so the fixed axis rule applies.
	Map s(100);
	s.Fill(5, 0, 20, 30);
	s.Fill(21, 0, 60, 2);
	s.Fill(61, 0, 80, 30);
	a = s.Run();
	Check(a.Channels.size() == 1 && a.Channels[0].Mouths == 2, "a strait has two mouths");
	Check(a.Channels[0].Mode == WaterBody::FLOW_AXIS, "and gets the fixed axis current, not an invented outlet");
}

void Test_Landlocked_Cove_And_On_Map(void)
{
	// A landlocked cove opening into an inland lake (as on Ice Cliffs) has no water source and must stand still.
	Map cove(100);
	cove.Fill(10, 40, 45, 42);
	cove.Fill(46, 25, 75, 57);
	WaterBody::Analysis a = cove.Run();
	Check(a.Channels.size() == 1 && a.Channels[0].Mouths == 1 && a.Channels[0].Lips == 0 && a.Channels[0].Feet == 0, "cove opens into a single inland lake");
	Check(a.Channels[0].Mode == WaterBody::FLOW_NONE, "a landlocked cove gets no flow");
	Check(Len(a, cove.At(25, 41)) == 0.0f, "cove water velocity is zero");

	// An interior map boundary provided via OnMap marks a river reaching that boundary as edge-fed, unlike an enclosed cove.
	Map iso(100);
	iso.OnMap.assign(size_t(100) * size_t(100), 1);
	for (int y = 0; y < 100; ++y) {
		for (int x = 0; x < 15; ++x) {
			iso.OnMap[iso.At(x, y)] = 0;
		}
	}
	iso.Fill(15, 20, 50, 22);		// touches OnMap rim at x = 15
	iso.Fill(51, 10, 75, 34);
	iso.Fill(25, 70, 50, 72);		// strictly inside OnMap: landlocked cove
	iso.Fill(51, 60, 75, 84);
	a = iso.Run();
	Check(a.Channels.size() == 2, "two channels on diamond-masked map");
	Check(a.Channels[0].Mode == WaterBody::FLOW_MOUTH && a.Channels[1].Mode == WaterBody::FLOW_NONE, "only the channel reaching the map boundary flows");
}

void Test_Moat(void)
{
	Map m(60);
	for (int y = 10; y <= 40; ++y) {
		for (int x = 10; x <= 40; ++x) {
			bool const ring = (x < 12 || x > 38 || y < 12 || y > 38);
			if (ring) {
				m.Water[m.At(x, y)] = 1;
			}
		}
	}
	WaterBody::Analysis a = m.Run();
	Check(a.Bodies.size() == 1, "a ring-shaped moat is one body");
	Check(a.Channels.size() == 1, "and one channel");
	Check(a.Channels[0].Mode == WaterBody::FLOW_NONE, "with no flow: a loop has no direction");
	bool none = true;
	for (size_t i = 0; i < a.FlowX.size(); ++i) {
		none = none && a.FlowX[i] == 0.0f && a.FlowY[i] == 0.0f;
	}
	Check(none, "every cell of the moat is still");
	Check(a.Class[m.At(11, 25)] < 0.1f, "its class is that of a stream");
}

void Test_Edge_And_Determinism(void)
{
	Map m(64);
	m.Fill(0, 30, 63, 32);			// river from edge to edge
	m.Fill(0, 0, 63, 3);			// open water along the top edge
	WaterBody::Analysis a = m.Run();
	Check(a.Channels.size() >= 1, "a river across the map is found");
	Check(a.Channels[0].Mouths == 0, "the map edge is not a mouth");
	Check(a.Class[m.At(30, 0)] > a.Class[m.At(30, 31)], "water at the map edge is not shore");
	WaterBody::Analysis b = m.Run();
	bool same = a.FlowX == b.FlowX && a.FlowY == b.FlowY && a.Class == b.Class && a.Half == b.Half;
	Check(same, "two runs give the same result");

	Map open(64);
	open.Fill(0, 0, 63, 63);
	a = open.Run();
	Check(a.Class[open.At(30, 30)] == 1.0f && a.Class[open.At(0, 0)] == 1.0f, "all water is open sea, edge included");
}

void Test_Large_Map(void)
{
	// The largest map (512 x 512): a worst-case mix, timed for the record (the engine runs this once per map load).
	Map m(512);
	m.Fill(0, 0, 511, 150);					// open sea along the top
	m.Fill(200, 200, 400, 400);				// a lake
	for (int x = 0; x < 512; ++x) {			// a winding river 3 wide joining them
		int const y = 160 + int(20.0 * std::sin(double(x) * 0.05));
		m.Fill(x, y, x, y + 2);
	}
	for (int y = 410; y < 512; y += 2) {	// a checkerboard of single cells (diagonal chains), many small bodies on the other rows
		for (int x = (y % 4 == 0) ? 0 : 1; x < 512; x += 2) {
			m.Fill(x, y, x, y);
		}
	}
	auto const t0 = std::chrono::steady_clock::now();
	WaterBody::Analysis a = m.Run();
	double const ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	std::printf("analysis of a 512 x 512 mixed map: %.1f ms (%d bodies, %d channels)\n", ms, int(a.Bodies.size()), int(a.Channels.size()));
	Check(ms < 2000.0, "the largest map is analysed in well under two seconds");
	Check(a.Class[m.At(300, 300)] > 0.9f && a.Class[m.At(256, 20)] > 0.99f, "lake and sea are read open on it");

	Map all(512);
	all.Fill(0, 0, 511, 511);
	auto const t1 = std::chrono::steady_clock::now();
	WaterBody::Analysis b = all.Run();
	double const ms2 = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
	std::printf("analysis of 512 x 512 open water: %.1f ms\n", ms2);
	Check(b.Class[all.At(5, 5)] == 1.0f && b.Channels.empty(), "all open water has no channel");
}

}	// namespace

int main(void)
{
	Test_Labels();
	Test_Width_And_Class();
	Test_Pond_And_Shape();
	Test_Flow_To_Outlet();
	Test_River_With_Fall();
	Test_Foot_Source();
	Test_No_Clear_Direction();
	Test_Landlocked_Cove_And_On_Map();
	Test_Moat();
	Test_Edge_And_Determinism();
	Test_Large_Map();

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return 1;
	}
	return 0;
}
