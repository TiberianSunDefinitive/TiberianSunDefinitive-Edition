/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Exercises the latency column's smoothing, quality bands and text.

#include "latencyview.h"

#include <cstdio>

using namespace LatencyView;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-64s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

Reading Sample(int ms, int resends = 0, int lost = 0)
{
	Reading reading;
	reading.HasSample = true;
	reading.Ms = ms;
	reading.Resends = resends;
	reading.PercentLost = lost;
	return(reading);
}

}	// namespace


int main(void)
{
	Check(Ticks_To_Ms(0) == 0 && Ticks_To_Ms(6) == 100 && Ticks_To_Ms(60) == 1000, "ticks convert at 60 per second");

	Check(Quality_For(0) == Quality::Good && Quality_For(79) == Quality::Good, "under 80 ms is good");
	Check(Quality_For(80) == Quality::Fair && Quality_For(159) == Quality::Fair, "80 to 159 ms is fair");
	Check(Quality_For(160) == Quality::Poor && Quality_For(2000) == Quality::Poor, "160 ms and over is poor");
	Check(Quality_For(-1) == Quality::None, "no value has no quality");
	Check(Bars_For(Quality::Good) == 4 && Bars_For(Quality::Fair) == 2 && Bars_For(Quality::Poor) == 1 && Bars_For(Quality::None) == 0, "bars follow the band");

	Check(Quality_With_Hysteresis(82, Quality::Good) == Quality::Fair, "hysteresis: a worse reading shows at once");
	Check(Quality_With_Hysteresis(90, Quality::Fair) == Quality::Fair, "hysteresis: staying fair");
	Check(Quality_With_Hysteresis(75, Quality::Fair) == Quality::Fair, "hysteresis: fair holds just inside good");
	Check(Quality_With_Hysteresis(70, Quality::Fair) == Quality::Good, "hysteresis: fair becomes good well inside it");
	Check(Quality_With_Hysteresis(100, Quality::Good) == Quality::Fair, "hysteresis: getting worse shows at once");
	Check(Quality_With_Hysteresis(155, Quality::Poor) == Quality::Poor, "hysteresis: poor holds just inside fair");
	Check(Quality_With_Hysteresis(100, Quality::Poor) == Quality::Fair, "hysteresis: poor becomes fair well inside it");

	Link link;
	Check(!link.Has_Value() && link.Band_Of() == Quality::None && link.Average_Ms() == -1, "a new link has no value");
	link.Push(Reading());
	Check(!link.Has_Value(), "a reading with no sample keeps the dash");

	link.Push(Sample(50));
	Check(link.Has_Value() && link.Average_Ms() == 50 && link.Peak_Ms() == 50, "one reading is its own average and peak");
	link.Push(Sample(50));
	link.Push(Sample(50));
	link.Push(Sample(50));
	link.Push(Sample(250));
	Check(link.Average_Ms() == 100, "the average spans the last four readings");
	Check(link.Peak_Ms() == 250, "the peak keeps the worst reading");
	for (int at = 0; at < 4; at++) link.Push(Sample(50));
	Check(link.Average_Ms() == 50, "a spike leaves the average after four readings");
	Check(link.Peak_Ms() == 250, "the peak outlives the average");
	for (int at = 0; at < PEAK_SAMPLES; at++) link.Push(Sample(50));
	Check(link.Peak_Ms() == 50, "the peak falls off after 30 readings");

	Link flicker;
	flicker.Push(Sample(82));
	Check(flicker.Band_Of() == Quality::Fair, "flicker: starts fair");
	flicker.Push(Sample(74));
	Check(flicker.Band_Of() == Quality::Fair, "flicker: an average of 78 stays fair near the edge");
	flicker.Push(Sample(60));
	flicker.Push(Sample(60));
	Check(flicker.Band_Of() == Quality::Good, "flicker: a lasting fall changes the band");

	Link loss;
	loss.Push(Sample(40, 10, 0));
	Check(loss.Loss() == 0 && loss.Recent_Resends() == 0, "no loss at the first reading, however many old resends");
	loss.Push(Sample(40, 12, 0));
	Check(loss.Recent_Resends() == 2 && loss.Loss() == 1, "new resends raise the mark");
	loss.Push(Sample(40, 20, 0));
	Check(loss.Recent_Resends() == 10 && loss.Loss() == 2, "many new resends are heavy");
	for (int at = 0; at < PEAK_SAMPLES + 1; at++) loss.Push(Sample(40, 20, 0));
	Check(loss.Recent_Resends() == 0 && loss.Loss() == 0, "old resends age out of the window");
	loss.Push(Sample(40, 20, 3));
	Check(loss.Loss() == 1 && loss.Percent_Lost() == 3, "cumulative loss shows the mark");
	loss.Push(Sample(40, 20, 9));
	Check(loss.Loss() == 2, "heavy cumulative loss is heavy");
	loss.Push(Sample(40, 0, 0));
	Check(loss.Recent_Resends() == 0 && loss.Average_Ms() == 40, "counters going backwards start the link afresh");

	Check(Format_Ms(-1) == "-", "format: no value is a dash");
	Check(Format_Ms(0) == "<17 MS" && Format_Ms(16) == "<17 MS", "format: under one tick");
	Check(Format_Ms(17) == "17 MS" && Format_Ms(64) == "64 MS" && Format_Ms(999) == "999 MS", "format: milliseconds");
	Check(Format_Ms(1234) == "1.2 S" && Format_Ms(20000) == "9+ S", "format: seconds");
	Check(Format_Peak(140) == "PK 140" && Format_Peak(-1).empty(), "format: peak");
	Check(Format_Loss(0, 0).empty(), "format: a clean link has no mark");
	Check(Format_Loss(3, 0) == "LOSS 3%" && Format_Loss(0, 2) == "RETRY 2" && Format_Loss(4, 9) == "LOSS 4%", "format: loss mark");

	Check(Input_Delay_Ms(6, 15) == 400 && Input_Delay_Ms(9, 60) == 150, "input delay in milliseconds");
	Check(Input_Delay_Ms(6, 0) == -1 && Input_Delay_Ms(0, 15) == -1, "input delay unknown");
	Check(Format_Input_Delay(6, 15) == "6 FR  400 MS" && Format_Input_Delay(6, 0) == "6 FR" && Format_Input_Delay(0, 15) == "-", "format: input delay");

	Check(std::string(Route_Note(Route::Relay)).find("RELAY") != std::string::npos, "relay route is named");
	Check(std::string(Route_Note(Route::Unknown)).empty(), "unknown route says nothing");

	std::printf("%s\n", Failures == 0 ? "ALL PASSED" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
