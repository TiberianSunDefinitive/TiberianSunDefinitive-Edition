/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Ion storm charge (ioncharge.h): each object crackles briefly, now and then, at its own irregular times.

#include "ioncharge.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

uint32_t const STEP_MS = 16;
uint32_t const RUN_MS = 20 * 60 * 1000;

struct Run
{
	int Events = 0;				// Starts of a crackle.
	uint32_t LitMs = 0;			// Time spent lit.
	uint32_t LongestMs = 0;		// Longest unbroken crackle.
	std::vector<uint32_t> Starts;
};

Run Watch(uint32_t key, float eagerness, float storm, uint32_t from_ms)
{
	Run r;
	bool lit = false;
	uint32_t run = 0;
	for (uint32_t t = 0; t < RUN_MS; t += STEP_MS) {
		bool const now = IonCharge::Scheduled(key, from_ms + t, eagerness, storm).Strength > 0.0f;
		if (now) {
			r.LitMs += STEP_MS;
			run += STEP_MS;
			r.LongestMs = std::max(r.LongestMs, run);
			if (!lit) {
				r.Events++;
				r.Starts.push_back(t);
			}
		} else {
			run = 0;
		}
		lit = now;
	}
	return r;
}

}	// namespace

int main()
{
	// One object over twenty minutes.
	{
		int events = 0;
		uint32_t lit = 0;
		uint32_t longest = 0;
		double gap_sum = 0.0, gap_sq = 0.0;
		int gaps = 0;
		uint32_t shortest_gap = 0xFFFFFFFFu, longest_gap = 0;
		for (uint32_t key = 1; key <= 40; ++key) {
			Run const r = Watch(key * 7919u, 1.0f, 1.0f, 123456u);
			events += r.Events;
			lit += r.LitMs;
			longest = std::max(longest, r.LongestMs);
			for (size_t i = 1; i < r.Starts.size(); ++i) {
				uint32_t const gap = r.Starts[i] - r.Starts[i - 1];
				gap_sum += gap;
				gap_sq += static_cast<double>(gap) * gap;
				shortest_gap = std::min(shortest_gap, gap);
				longest_gap = std::max(longest_gap, gap);
				++gaps;
			}
		}
		double const per_object = events / 40.0;
		double const mean_gap = gap_sum / gaps;
		double const sd_gap = std::sqrt(gap_sq / gaps - mean_gap * mean_gap);
		double const lit_share = static_cast<double>(lit) / (40.0 * RUN_MS);
		std::printf("one object: %.1f events in 20 min, mean gap %.1f s (sd %.1f s, %.1f .. %.1f s), lit %.2f%% of the time, longest %u ms\n",
			per_object, mean_gap / 1000.0, sd_gap / 1000.0, shortest_gap / 1000.0, longest_gap / 1000.0, lit_share * 100.0, longest);
		Check(mean_gap > 8000.0 && mean_gap < 14000.0, "an object crackles about every ten seconds on average");
		Check(sd_gap > 0.6 * mean_gap, "at irregular intervals");
		Check(shortest_gap >= IonCharge::SLOT_MS - IonCharge::START_SPAN_MS, "never twice within two and a half seconds");
		Check(longest_gap > 20000u, "sometimes it stays dark for over twenty seconds");
		Check(lit_share > 0.025 && lit_share < 0.05, "it is lit for 2.5 to 5 percent of the time");
		Check(longest <= IonCharge::EVENT_MAX_MS + 2u * STEP_MS, "a crackle lasts at most EVENT_MAX_MS");
	}

	// Many objects at once: different objects at different times.
	{
		int const objects = 300;
		int worst = 0;
		long long total = 0;
		int samples = 0;
		std::vector<int> first(objects, -1);
		for (uint32_t t = 0; t < 120000u; t += STEP_MS) {
			int lit = 0;
			for (int k = 0; k < objects; ++k) {
				if (IonCharge::Scheduled(static_cast<uint32_t>(k) * 2654435761u + 5u, 900000u + t, 1.0f, 1.0f).Strength > 0.0f) {
					++lit;
					if (first[k] < 0) {
						first[k] = static_cast<int>(t);
					}
				}
			}
			worst = std::max(worst, lit);
			total += lit;
			++samples;
		}
		std::printf("300 objects: %.1f lit on average, %d at most\n", static_cast<double>(total) / samples, worst);
		Check(worst < objects / 6, "never more than a sixth of the objects crackle at the same moment");
		Check(total > 0, "some do crackle");
		// Their first crackles are spread over the slot, not bunched on a common beat.
		int bins[IonCharge::SLOT_MS / 100u] = {};
		int seen = 0;
		for (int k = 0; k < objects; ++k) {
			if (first[k] >= 0) {
				bins[(static_cast<uint32_t>(first[k]) % IonCharge::SLOT_MS) / 100u]++;
				++seen;
			}
		}
		int most = 0;
		for (int b : bins) {
			most = std::max(most, b);
		}
		Check(seen > objects * 9 / 10, "nearly every object crackles within two minutes");
		Check(most < seen / 4, "the objects do not share a beat");
	}

	// Objects made one after another (consecutive numbers, one kind) do not crackle together.
	{
		int const objects = 24;
		int worst = 0;
		long long total = 0;
		int samples = 0;
		for (uint32_t t = 0; t < 120000u; t += STEP_MS) {
			int lit = 0;
			for (int k = 0; k < objects; ++k) {
				lit += (IonCharge::Scheduled(IonCharge::Key(1000u + static_cast<uint32_t>(k), 1u), 300000u + t, 1.0f, 1.0f).Strength > 0.0f) ? 1 : 0;
			}
			worst = std::max(worst, lit);
			total += lit;
			++samples;
		}
		bool distinct = IonCharge::Key(7u, 1u) != IonCharge::Key(7u, 2u);
		for (uint32_t id = 0; id < 2000u; ++id) {
			distinct = distinct && IonCharge::Key(id, 1u) != IonCharge::Key(id + 1u, 1u);
		}
		std::printf("24 objects with consecutive numbers: %.2f lit on average, %d at most\n", static_cast<double>(total) / samples, worst);
		Check(distinct, "neighbouring numbers and different kinds have different keys");
		Check(static_cast<double>(total) / samples > 0.4 && static_cast<double>(total) / samples < 1.6, "of two dozen objects about one crackles at a moment on average");
		Check(worst <= objects / 4, "and never more than a quarter of them together");
	}

	// A group of six vehicles made one after another, watched for ten minutes: mostly none is lit, three at once almost never.
	{
		int const objects = 6;
		uint32_t const watch_ms = 600000u;
		long long share[objects + 1] = {};
		long long samples = 0;
		for (uint32_t t = 0; t < watch_ms; t += STEP_MS) {
			int lit = 0;
			for (int k = 0; k < objects; ++k) {
				lit += (IonCharge::Scheduled(IonCharge::Key(2000u + static_cast<uint32_t>(k), 2u), 40000u + t, IonCharge::VEHICLE_EAGER, 1.0f).Strength > 0.0f) ? 1 : 0;
			}
			share[lit]++;
			++samples;
		}
		double const none = static_cast<double>(share[0]) / samples;
		double const two_up = static_cast<double>(samples - share[0] - share[1]) / samples;
		double const three_up = static_cast<double>(samples - share[0] - share[1] - share[2]) / samples;
		std::printf("six vehicles: none lit %.1f%% of the time, one %.1f%%, two or more %.2f%%, three or more %.3f%%\n",
			none * 100.0, static_cast<double>(share[1]) / samples * 100.0, two_up * 100.0, three_up * 100.0);
		Check(none >= 0.60, "of six vehicles none is lit at three moments in five or more");
		Check(none <= 0.85, "but one of them is lit often enough to be seen");
		Check(two_up <= 0.08, "two at once are rare");
		Check(three_up <= 0.01, "three at once almost never happen");

		// Bursts of twenty looks 470 ms apart, as a capture takes them.
		int bursts = 0, bursts_ok = 0, most_in_look = 0;
		for (uint32_t from = 0; from + 20u * 470u < watch_ms; from += 20u * 470u) {
			int empty = 0;
			for (uint32_t i = 0; i < 20u; ++i) {
				int lit = 0;
				for (int k = 0; k < objects; ++k) {
					lit += (IonCharge::Scheduled(IonCharge::Key(2000u + static_cast<uint32_t>(k), 2u), 40000u + from + i * 470u, IonCharge::VEHICLE_EAGER, 1.0f).Strength > 0.0f) ? 1 : 0;
				}
				empty += (lit == 0) ? 1 : 0;
				most_in_look = std::max(most_in_look, lit);
			}
			++bursts;
			bursts_ok += (empty >= 10) ? 1 : 0;
		}
		std::printf("bursts of 20 looks: %d of %d with half or more of the looks empty, most lit in one look %d\n", bursts_ok, bursts, most_in_look);
		Check(bursts_ok * 10 >= bursts * 9, "in nine bursts of twenty looks out of ten at least half the looks show no crackle");
		Check(most_in_look <= 3, "and no look shows more than three of the six lit");

		// The schedule itself, for reading against a capture: each object's events in the first 25 s.
		for (int k = 0; k < objects; ++k) {
			std::printf("  vehicle %d:", k);
			bool lit = false;
			for (uint32_t t = 0; t < 25000u; t += 10u) {
				bool const now = IonCharge::Scheduled(IonCharge::Key(2000u + static_cast<uint32_t>(k), 2u), 40000u + t, IonCharge::VEHICLE_EAGER, 1.0f).Strength > 0.0f;
				if (now != lit) {
					std::printf(now ? " %.2f" : "-%.2f s", t / 1000.0);
				}
				lit = now;
			}
			std::printf("\n");
		}
	}

	// Tall objects and stronger storms crackle more; no storm, nothing.
	{
		int low = 0, tall = 0, weak = 0, none = 0, vehicle = 0;
		for (uint32_t key = 1; key <= 30; ++key) {
			low += Watch(key * 104729u, IonCharge::Eagerness(20.0f), 1.0f, 0u).Events;
			tall += Watch(key * 104729u, IonCharge::Eagerness(200.0f), 1.0f, 0u).Events;
			weak += Watch(key * 104729u, IonCharge::Eagerness(20.0f), 0.4f, 0u).Events;
			none += Watch(key * 104729u, IonCharge::Eagerness(20.0f), 0.0f, 0u).Events;
			vehicle += Watch(key * 104729u, IonCharge::VEHICLE_EAGER, 1.0f, 0u).Events;
		}
		std::printf("events in 20 min over 30 objects: low %d, tall %d, vehicles %d, weak storm %d, no storm %d\n", low, tall, vehicle, weak, none);
		Check(tall > low * 5 / 4, "tall objects crackle more often");
		Check(vehicle > low * 5 / 4 && vehicle >= tall, "vehicles crackle at least as often as the tallest structure");
		Check(weak < low * 2 / 3, "a weak storm crackles less");
		Check(none == 0, "no storm, no crackle");
		Check(IonCharge::Eagerness(0.0f) == 1.0f && IonCharge::Eagerness(1000.0f) == IonCharge::TALL_EAGER, "eagerness runs from 1 to TALL_EAGER");
	}

	// The schedule depends only on the key and the clock, and the clock's wrap does no harm.
	{
		bool same = true;
		for (uint32_t t = 0; t < 60000u; t += 7u) {
			IonCharge::Event const a = IonCharge::Scheduled(4242u, t, 1.3f, 1.0f);
			IonCharge::Event const b = IonCharge::Scheduled(4242u, t, 1.3f, 1.0f);
			same = same && a.Strength == b.Strength && a.Seed == b.Seed;
		}
		Check(same, "the same key and clock give the same answer");
		bool bounded = true;
		for (uint32_t i = 0; i < 20000u; ++i) {
			float const s = IonCharge::Scheduled(77u, 0xFFFFFFFFu - 10000u + i, 2.0f, 1.0f).Strength;
			bounded = bounded && s >= 0.0f && s <= 1.0f;
		}
		Check(bounded, "the strength stays in 0 .. 1 across the clock's wrap");
	}

	// The envelope.
	{
		bool ok = true;
		float peak = 0.0f;
		for (uint32_t seed = 0; seed < 200u; ++seed) {
			for (int i = -5; i <= 105; ++i) {
				float const v = IonCharge::Envelope(static_cast<float>(i) / 100.0f, seed);
				ok = ok && v >= 0.0f && v <= 1.0f;
				peak = std::max(peak, v);
			}
			ok = ok && IonCharge::Envelope(1.0f, seed) == 0.0f && IonCharge::Envelope(-0.01f, seed) == 0.0f && IonCharge::Envelope(0.999f, seed) < 0.01f;
		}
		Check(ok, "an event's brightness stays in 0 .. 1 and ends at nothing");
		Check(peak > 0.8f, "an event reaches near full brightness");
	}

	// A strike sets off the objects near it, soon after, once.
	{
		int near_hit = 0, far_hit = 0, late = 0, half_hit = 0;
		int const objects = 400;
		for (int k = 0; k < objects; ++k) {
			uint32_t const key = static_cast<uint32_t>(k) * 40503u + 11u;
			bool n = false, f = false, h = false;
			for (uint32_t t = 0; t < 1200u; t += 8u) {
				n = n || IonCharge::Struck(key, 9u, t, 1.0f).Strength > 0.0f;
				f = f || IonCharge::Struck(key, 9u, t, 0.0f).Strength > 0.0f;
				h = h || IonCharge::Struck(key, 9u, t, 0.5f).Strength > 0.0f;
			}
			near_hit += n ? 1 : 0;
			far_hit += f ? 1 : 0;
			half_hit += h ? 1 : 0;
			late += (IonCharge::Struck(key, 9u, IonCharge::STRIKE_SPREAD_MS + IonCharge::EVENT_MAX_MS, 1.0f).Strength > 0.0f) ? 1 : 0;
		}
		std::printf("strike: %d of %d beside it, %d at half nearness, %d far away\n", near_hit, objects, half_hit, far_hit);
		Check(near_hit > objects / 4 && near_hit < objects / 2, "about one in three objects beside a strike crackle");
		Check(half_hit > objects / 10 && half_hit < near_hit, "fewer farther away");
		Check(far_hit == 0, "none far away");
		Check(late == 0, "all of it is over a second and a half after the strike");
		Check(IonCharge::Nearness(0.0f, 0.0f) == 1.0f && IonCharge::Nearness(IonCharge::STRIKE_RADIUS_PX, 0.0f) == 0.0f
			&& IonCharge::Nearness(0.0f, IonCharge::STRIKE_RADIUS_PX * 0.5f) == 0.0f && IonCharge::Nearness(100.0f, 25.0f) > 0.8f,
			"nearness is 1 at the strike and 0 at its radius (half as far up and down)");
	}

	// The record tag.
	{
		bool ok = true;
		IonCharge::Event e;
		ok = ok && IonCharge::Code(e) == 1.0f;
		for (uint32_t i = 1; i <= 255u; ++i) {
			e.Strength = static_cast<float>(i) / 255.0f;
			e.Seed = i * 2654435761u;
			float strength = 0.0f, seed = 0.0f;
			IonCharge::Decode(IonCharge::Code(e), strength, seed);
			ok = ok && std::fabs(strength - e.Strength) < 0.003f && std::fabs(seed - static_cast<float>((e.Seed >> 5) & 0xFFu) / 255.0f) < 1.0e-6f;
			ok = ok && IonCharge::Code(e) < 131072.0f + 512.0f;
		}
		Check(ok, "the tag carries the strength and the seed, and 1 means no event");
	}

	// A spark is short on any image: never a bolt across a facade.
	{
		bool short_spark = true, part = true;
		for (int w = 8; w <= 400; w += 4) {
			for (int h = 8; h <= 400; h += 4) {
				float const length = 2.0f * IonCharge::Arc_Half_Length(static_cast<float>(w), static_cast<float>(h));
				short_spark = short_spark && length <= 24.0f && length >= 6.0f;
				part = part && (std::min(w, h) < 12 || length <= 0.5f * static_cast<float>(std::min(w, h)) + 1.0e-4f);
			}
		}
		Check(short_spark, "a spark is 6 to 24 pixels long on an image of any size");
		Check(part, "and at most half as long as the image's smaller side");
		Check(2.0f * IonCharge::Arc_Half_Length(200.0f, 150.0f) <= 0.16f * 150.0f, "on a structure 150 pixels tall it covers under a sixth of the facade");
	}

	std::printf("%s\n", (Failures == 0) ? "ioncharge: all checks passed" : "ioncharge: FAILED");
	return (Failures == 0) ? 0 : 1;
}
