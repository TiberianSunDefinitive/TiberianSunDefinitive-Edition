/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cstdio>
#include <string>

/*
 * The arithmetic behind the latency column of the in-game score card: smoothing of the round trip
 * to each remote player, the quality bands, the loss mark and the text. It reads no session state
 * and nothing here reaches the simulation.
 */

namespace LatencyView {

inline constexpr int TICK_MS = 17;				// The connection clock runs at 60 Hz, so a round trip has this resolution.
inline constexpr int GOOD_BELOW_MS = 80;		// The same bands the CnCNet relay list uses.
inline constexpr int FAIR_BELOW_MS = 160;
inline constexpr int HYSTERESIS_MS = 8;			// A band is left for a better one only this far inside it.
inline constexpr int AVERAGE_SAMPLES = 4;		// Readings, one per second, in the short moving average.
inline constexpr int PEAK_SAMPLES = 30;			// Readings the slow peak and the resend window span.
inline constexpr int LOSS_PERCENT_MARK = 1;		// Cumulative loss at which the mark appears.
inline constexpr int LOSS_PERCENT_BAD = 5;
inline constexpr int RESEND_MARK = 1;			// Resends within the window at which the mark appears.
inline constexpr int RESEND_BAD = 5;

enum class Quality {None, Good, Fair, Poor};
enum class Route {Unknown, Lan, Direct, Relay};

// One reading of a connection's counters.
struct Reading {
	bool HasSample = false;		// The connection has timed at least one acknowledged packet.
	int Ms = 0;					// The engine's running mean round trip, in milliseconds.
	int Resends = 0;			// Packets sent again to this player since the connection began.
	int PercentLost = 0;		// Share of this player's packets that never arrived, since the connection began.
};

inline int Ticks_To_Ms(unsigned ticks)
{
	return(static_cast<int>((static_cast<unsigned long long>(ticks) * 1000ull) / 60ull));
}

inline Quality Quality_For(int ms)
{
	if (ms < 0) return(Quality::None);
	if (ms < GOOD_BELOW_MS) return(Quality::Good);
	if (ms < FAIR_BELOW_MS) return(Quality::Fair);
	return(Quality::Poor);
}

// The band a value falls in, staying in the current one until the value is clear of its edge.
inline Quality Quality_With_Hysteresis(int ms, Quality current)
{
	Quality const raw = Quality_For(ms);
	if (current == Quality::None || raw == current) return(raw);
	if (static_cast<int>(raw) > static_cast<int>(current)) return(raw);	// Worse: show it at once.
	int const edge = (current == Quality::Poor) ? FAIR_BELOW_MS : GOOD_BELOW_MS;
	return(ms < edge - HYSTERESIS_MS ? raw : current);
}

// How many of four signal bars a band lights.
inline int Bars_For(Quality quality)
{
	switch (quality) {
		case Quality::Good: return(4);
		case Quality::Fair: return(2);
		case Quality::Poor: return(1);
		default: return(0);
	}
}

inline char const * Quality_Name(Quality quality)
{
	switch (quality) {
		case Quality::Good: return("GOOD");
		case Quality::Fair: return("FAIR");
		case Quality::Poor: return("POOR");
		default: return("");
	}
}

// Loss mark level: 0 none, 1 some, 2 heavy.
inline int Loss_Level(int percent_lost, int recent_resends)
{
	if (percent_lost >= LOSS_PERCENT_BAD || recent_resends >= RESEND_BAD) return(2);
	if (percent_lost >= LOSS_PERCENT_MARK || recent_resends >= RESEND_MARK) return(1);
	return(0);
}

// Smoothed state of one link. Push one reading about once a second.
class Link {
	public:
		void Reset(void) {*this = Link();}

		void Push(Reading const & reading)
		{
			if (!reading.HasSample) {
				// Nothing timed yet (or a fresh connection): show a dash, keep nothing old.
				Reset();
				return;
			}
			int const ms = std::max(0, reading.Ms);
			if (Count > 0 && reading.Resends < ResendRing[Newest()]) {
				// The counters went backwards: a new connection took the slot.
				Reset();
			}
			Avg[AvgNext] = ms;
			AvgNext = (AvgNext + 1) % AVERAGE_SAMPLES;
			AvgCount = std::min(AvgCount + 1, AVERAGE_SAMPLES);
			Peak[PeakNext] = ms;
			ResendRing[PeakNext] = reading.Resends;
			PeakNext = (PeakNext + 1) % PEAK_SAMPLES;
			Count = std::min(Count + 1, PEAK_SAMPLES);
			Lost = std::clamp(reading.PercentLost, 0, 100);
			Valid = true;
			Band = Quality_With_Hysteresis(Average_Ms(), Band);
		}

		bool Has_Value(void) const {return(Valid);}

		int Average_Ms(void) const
		{
			if (AvgCount == 0) return(-1);
			int sum = 0;
			for (int at = 0; at < AvgCount; at++) sum += Avg[at];
			return((sum + AvgCount / 2) / AvgCount);
		}

		// The worst reading in the last PEAK_SAMPLES.
		int Peak_Ms(void) const
		{
			int peak = -1;
			for (int at = 0; at < Count; at++) peak = std::max(peak, Peak[at]);
			return(peak);
		}

		Quality Band_Of(void) const {return(Valid ? Band : Quality::None);}
		int Percent_Lost(void) const {return(Lost);}

		// Resends within the window.
		int Recent_Resends(void) const
		{
			if (Count < 2) return(0);
			int const oldest = ResendRing[Count < PEAK_SAMPLES ? 0 : PeakNext];
			return(std::max(0, ResendRing[Newest()] - oldest));
		}

		int Loss(void) const {return(Valid ? Loss_Level(Lost, Recent_Resends()) : 0);}

	private:
		int Newest(void) const {return((PeakNext + PEAK_SAMPLES - 1) % PEAK_SAMPLES);}

		int Avg[AVERAGE_SAMPLES] = {};
		int Peak[PEAK_SAMPLES] = {};
		int ResendRing[PEAK_SAMPLES] = {};
		int AvgNext = 0;
		int AvgCount = 0;
		int PeakNext = 0;
		int Count = 0;
		int Lost = 0;
		bool Valid = false;
		Quality Band = Quality::None;
};

// "<17 MS", "64 MS", "1.2 S"; a dash when there is no value.
inline std::string Format_Ms(int ms)
{
	if (ms < 0) return("-");
	char text[32];
	if (ms < TICK_MS) {
		std::snprintf(text, sizeof(text), "<%d MS", TICK_MS);
	} else if (ms < 1000) {
		std::snprintf(text, sizeof(text), "%d MS", ms);
	} else if (ms < 10000) {
		std::snprintf(text, sizeof(text), "%d.%d S", ms / 1000, (ms % 1000) / 100);
	} else {
		std::snprintf(text, sizeof(text), "9+ S");
	}
	return(text);
}

// The slow peak, "PK 140".
inline std::string Format_Peak(int peak_ms)
{
	if (peak_ms < 0) return(std::string());
	char text[32];
	std::snprintf(text, sizeof(text), "PK %d", std::min(peak_ms, 9999));
	return(text);
}

// The loss mark: "LOSS 3%", "RETRY 2", or nothing.
inline std::string Format_Loss(int percent_lost, int recent_resends)
{
	if (Loss_Level(percent_lost, recent_resends) == 0) return(std::string());
	char text[32];
	if (percent_lost >= LOSS_PERCENT_MARK) {
		std::snprintf(text, sizeof(text), "LOSS %d%%", std::min(percent_lost, 100));
	} else {
		std::snprintf(text, sizeof(text), "RETRY %d", std::min(recent_resends, 99));
	}
	return(text);
}

// The shared input delay in milliseconds at a frame rate; -1 when the rate is unknown.
inline int Input_Delay_Ms(int frames, int frames_per_second)
{
	if (frames <= 0 || frames_per_second <= 0) return(-1);
	return((frames * 1000 + frames_per_second / 2) / frames_per_second);
}

// "6 FR  400 MS" for the local row.
inline std::string Format_Input_Delay(int frames, int frames_per_second)
{
	if (frames <= 0) return("-");
	char text[48];
	int const ms = Input_Delay_Ms(frames, frames_per_second);
	if (ms < 0) {
		std::snprintf(text, sizeof(text), "%d FR", frames);
	} else {
		std::snprintf(text, sizeof(text), "%d FR  %d MS", frames, ms);
	}
	return(text);
}

inline char const * Route_Note(Route route)
{
	switch (route) {
		case Route::Relay: return("VIA RELAY: PING IS TO THE RELAY PATH");
		case Route::Direct: return("DIRECT");
		case Route::Lan: return("LAN");
		default: return("");
	}
}

}	// namespace LatencyView
