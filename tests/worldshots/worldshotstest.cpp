/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Voice allocation and group loudness of the spatial effects bus's one-shot reports.

#include "worldshots.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>


namespace {

using namespace WorldShots;

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


struct Playing
{
	int64_t Start;
	float Level;
};


// Fires `men` riflemen (one report every `rof` frames at 60 frames a second, the first shots `stagger` frames
// apart) for ten seconds through a cap of `limit`, with reports that last `length_ms`. Returns the share of
// shots heard. `old_rule` refuses a shot when `limit` copies of any age are playing, as before.
float Squad_Heard(int men, int rof, int stagger, int limit, int64_t length_ms, bool old_rule)
{
	std::vector<Playing> playing;
	int fired = 0;
	int heard = 0;
	for (int frame = 0; frame < 600; frame++) {
		int64_t const now = (int64_t)frame * 1000 / 60;
		for (size_t k = 0; k < playing.size(); ) {
			if (now - playing[k].Start >= length_ms) {
				playing.erase(playing.begin() + k);
			} else {
				k++;
			}
		}
		for (int man = 0; man < men; man++) {
			if (frame < man * stagger || (frame - man * stagger) % rof != 0) continue;
			fired++;
			if (old_rule) {
				if ((int)playing.size() >= limit) continue;
			} else {
				std::vector<Copy> copies;
				for (Playing const & p : playing) copies.push_back(Copy{ now - p.Start, p.Level });
				Choice const choice = Make_Room(copies.data(), (int)copies.size(), limit);
				if (choice.What == Verdict::Drop) continue;
				if (choice.What == Verdict::Steal) playing.erase(playing.begin() + choice.Victim);
			}
			heard++;
			playing.push_back(Playing{ now, 0.4f });
		}
	}
	return(fired > 0 ? (float)heard / (float)fired : 0.0f);
}


void Test_Squad(void)
{
	// Light Infantry: [Minigun] ROF=21, comfire2 plays 1.69 s, the installed SameSound=6 shared by its three reports.
	float const before = Squad_Heard(10, 21, 2, 6, 1690, true);
	float const after = Squad_Heard(10, 21, 2, 6, 1690, false);
	std::printf("  ten riflemen, staggered: %.0f%% of shots heard before, %.0f%% after\n", before * 100.0f, after * 100.0f);
	Check(before < 0.2f, "before: a capped squad is heard as about one man");
	Check(after > 0.95f, "after: a staggered squad of ten is heard shot for shot");

	float const sync_after = Squad_Heard(10, 21, 0, 6, 1690, false);
	Check(sync_after >= 0.59f && sync_after <= 0.61f, "ten shots on one frame: six are heard, the rest add nothing");

	// Cyborg: [Vulcan3] Burst=3 every 30 frames (taken as one report every 10), gdi_apc_fire 1.89 s.
	Check(Squad_Heard(4, 10, 3, 6, 1890, true) < 0.3f, "before: four cyborgs saturate the cap");
	Check(Squad_Heard(4, 10, 3, 6, 1890, false) > 0.9f, "after: four cyborgs are heard");
}


void Test_Make_Room(void)
{
	Choice const empty = Make_Room(nullptr, 0, 6);
	Check(empty.What == Verdict::Play, "nothing playing: play");

	Copy tails[17];
	for (int i = 0; i < 17; i++) tails[i] = Copy{ 300 + i * 50, 0.4f };
	Check(Make_Room(tails, 17, 6).What == Verdict::Play, "seventeen tails under a cap of six: play");
	Copy all[18];
	for (int i = 0; i < 18; i++) all[i] = Copy{ 300 + i * 50, 0.4f };
	Choice const full = Make_Room(all, 18, 6);
	Check(full.What == Verdict::Steal && full.Victim == 17, "tail cap reached: the oldest tail goes");

	Copy fresh[6] = { { 50, 0.4f }, { 60, 0.1f }, { 150, 0.4f }, { 100, 0.4f }, { 45, 0.4f }, { 41, 0.4f } };
	Choice const pick = Make_Room(fresh, 6, 6);
	Check(pick.What == Verdict::Steal && pick.Victim == 1, "fresh cap reached: the quietest fresh copy goes");

	Copy fresh_and_tail[7] = { { 50, 0.4f }, { 60, 0.4f }, { 150, 0.4f }, { 100, 0.4f }, { 45, 0.4f }, { 41, 0.4f }, { 900, 0.01f } };
	Choice const not_tail = Make_Room(fresh_and_tail, 7, 6);
	Check(not_tail.What == Verdict::Steal && not_tail.Victim == 2, "fresh cap reached: a tail is not taken, the oldest fresh is");

	Copy too_new[6] = { { 0, 0.4f }, { 5, 0.4f }, { 10, 0.4f }, { 20, 0.4f }, { 30, 0.4f }, { 39, 0.4f } };
	Check(Make_Room(too_new, 6, 6).What == Verdict::Drop, "all copies too new to cut: drop");

	Check(Make_Room(too_new, 6, 0).What == Verdict::Play, "no cap: play");
}


void Test_Variation(void)
{
	float const low = Level_Variation(0.0f);
	float const high = Level_Variation(0.999999f);
	Check(std::fabs(20.0f * std::log10(low) + LEVEL_JITTER_DB) < 0.01f, "level variation reaches -1.5 dB");
	Check(std::fabs(20.0f * std::log10(high) - LEVEL_JITTER_DB) < 0.01f, "level variation reaches +1.5 dB");
	Check(std::fabs(Level_Variation(0.5f) - 1.0f) < 0.001f, "level variation centres on 0 dB");

	Check(Start_Delay_Ms(0.0f) == 0 && Start_Delay_Ms(0.999999f) == START_JITTER_MS, "start delay spans 0 to 12 ms");
	bool spread = true;
	for (int i = 0; i <= START_JITTER_MS; i++) {
		if (Start_Delay_Ms(((float)i + 0.5f) / (float)(START_JITTER_MS + 1)) != i) spread = false;
	}
	Check(spread, "start delay takes every whole millisecond evenly");
}


void Test_Loudness(void)
{
	Check(Age_Weight(0) == 1.0f && std::fabs(Age_Weight(FRESH_MS) - 0.5f) < 0.001f, "age weight: 1 new, half at the end of the report");
	Check(Age_Weight(1000) < 0.05f, "age weight: a second-old tail barely counts");
	Check(Age_Weight(500, 1241) == Age_Weight(500), "age weight: a short report keeps the report window");
	Check(Age_Weight(1000, 4300) > 0.2f, "age weight: a second into a 4.3 s explosion still counts");

	float const ceiling = Loudness_Ceiling(3.0f);
	Check(std::fabs(ceiling - std::sqrt(1.5f)) < 0.001f, "Budget=3.0 gives a ceiling of 1.22");

	// N copies of a 0.4 report: rms heard after the bus scale, old linear rule against the new one.
	float last_new = 0.0f;
	bool rises = true;
	bool held = true;
	bool old_falls = false;
	float last_old = 0.0f;
	for (int n = 1; n <= 40; n++) {
		float squares = 0.0f;
		for (int i = 0; i < n; i++) Accumulate(squares, 0.4f, 1.0f);
		float const loud = std::sqrt(squares);
		float const heard_new = loud * Wanted_Scale(loud, ceiling);
		float const linear = 0.4f * (float)n;
		float const heard_old = loud * ((linear > 3.0f) ? 3.0f / linear : 1.0f);
		if (heard_new + 0.0001f < last_new) rises = false;
		if (heard_new > ceiling + 0.0001f) held = false;
		if (n > 8 && heard_old < last_old - 0.0001f) old_falls = true;
		last_new = heard_new;
		last_old = heard_old;
	}
	Check(rises, "group loudness never falls as more fire");
	Check(held, "group loudness never passes the ceiling");
	Check(old_falls, "the old linear budget turned a bigger group down");

	float squares = 0.0f;
	Accumulate(squares, 0.4f, 1.0f);
	Accumulate(squares, 0.4f, 1.0f);
	Check(std::fabs(std::sqrt(squares) - 0.4f * std::sqrt(2.0f)) < 0.001f, "two reports add 3 dB, not 6");

	float scale = 1.0f;
	scale = Step_Scale(scale, 0.5f);
	Check(std::fabs(scale - 0.75f) < 0.001f, "scale goes down at half the gap per update");
	float const down = scale;
	scale = Step_Scale(scale, 1.0f);
	Check(scale > down && scale - down < 0.03f, "scale comes back up slowly");
}

}


int main(void)
{
	Test_Make_Room();
	Test_Squad();
	Test_Variation();
	Test_Loudness();

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
