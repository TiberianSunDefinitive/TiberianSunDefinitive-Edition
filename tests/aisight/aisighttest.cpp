/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Stage 5 of the computer player and the sightings list of part 1b: the list, the places, the record of what it saw
// an enemy own, the power and money evidence, and the KNOW and SGHT record bodies.

#include "aiknow.h"
#include "aisight.h"

#include <cstdio>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


AISight::Sighting Look(int kind, int owner, int x, int y, int frame, int strength, int count = 1, int object = -1)
{
	AISight::Sighting look;
	look.Kind = kind;
	look.Owner = owner;
	look.X = x;
	look.Y = y;
	look.Frame = frame;
	look.Strength = strength;
	look.Count = count;
	look.Object = object;
	return(look);
}

}


int main(void)
{
	using namespace AISight;
	Values values;
	values.Max = 4;

	// The list: looks of one kind and owner close in place and time merge.
	List list;
	Check(Digest(list) == 0, "an empty list digests to 0");
	Check(Note(list, Look(KIND_VEHICLE, 1, 100, 100, 10, 50, 2, 7), values) == 0, "the first look makes an entry");
	Check(Note(list, Look(KIND_VEHICLE, 1, 104, 101, 100, 30, 1, 8), values) == 0 && list.Items.size() == 1, "a look 4 cells on joins it");
	Check(list.Items[0].X == 104 && list.Items[0].Frame == 100 && list.Items[0].First == 10, "the entry moves to the latest look, keeps its first frame");
	Check(list.Items[0].Strength == 50 && list.Items[0].Count == 2 && list.Items[0].Object == 7, "strength and count keep the most seen at once");
	Check(Note(list, Look(KIND_VEHICLE, 2, 104, 101, 100, 30), values) == 1, "another owner makes its own entry");
	Check(Note(list, Look(KIND_INFANTRY, 1, 104, 101, 100, 30), values) == 2, "another kind makes its own entry");
	Check(Note(list, Look(KIND_VEHICLE, 1, 120, 101, 110, 30), values) == 3, "a look beyond the merge distance makes its own entry");
	Check(Note(list, Look(KIND_VEHICLE, 1, 120, 101, 110 + values.MergeFrames + 1, 30), values) == 3 && list.Items.size() == 4,
		"a look after the merge time is a new entry; the full list drops its oldest");
	Check(list.Items[3].First == 110 + values.MergeFrames + 1, "the new entry starts at its own frame");
	uint32_t const digest = Digest(list);
	Check(digest != 0, "a list with entries digests to non-zero");

	// The newest of some kinds, and the danger near a place.
	Check(Newest(list, Mask(KIND_INFANTRY), 0) != nullptr && Newest(list, Mask(KIND_INFANTRY), 0)->Kind == KIND_INFANTRY, "the newest entry of a kind");
	Check(Newest(list, Mask(KIND_SCOUT_DEATH), 0) == nullptr, "no entry of a kind not seen");
	List danger;
	Values wide;
	Note(danger, Look(KIND_VEHICLE, 1, 50, 50, 1000, 100), wide);
	Note(danger, Look(KIND_DEFENCE, 1, 52, 50, 1000, 40), wide);
	Note(danger, Look(KIND_SCOUT_DEATH, -1, 50, 50, 1000, 999), wide);
	Check(Danger_Near(danger, MASK_UNITS, 50, 50, 8, 1000, 2700) == 100, "fresh danger counts in full");
	Check(Danger_Near(danger, MASK_UNITS, 50, 50, 8, 1000 + 1350, 2700) == 50, "it fades in whole steps with age");
	Check(Danger_Near(danger, MASK_UNITS, 50, 50, 8, 1000 + 2700, 2700) == 0, "and is gone after the fading time");
	Check(Danger_Near(danger, MASK_UNITS, 70, 50, 8, 1000, 2700) == 0, "nothing beyond the reach");
	Check(Danger_Near(danger, MASK_DANGER, 50, 50, 8, 1000, 2700) == 140, "the kinds asked for only (no scout death)");

	// The list's record body.
	AIBlock::Writer out;
	Write(list, out);
	AIBlock::Reader in(out.Bytes.data(), out.Bytes.size());
	List back;
	Check(Read(back, in) && back == list && Digest(back) == digest, "the list survives a save and a load");
	AIBlock::Reader cut(out.Bytes.data(), out.Bytes.size() - 4);
	List partial;
	Check(!Read(partial, cut) && partial.Items.size() == list.Items.size() - 1, "a cut body reads the whole entries only");

	// The places.
	Places places;
	Check(Set(places, Place{ 30, 1, 5, 5, 10 }) && Set(places, Place{ 10, 1, 6, 6, 20 }) && Set(places, Place{ 20, 2, 7, 7, 30 }), "places go in");
	Check(places[0].Object == 10 && places[1].Object == 20 && places[2].Object == 30, "sorted by object");
	Check(!Set(places, Place{ 10, 1, 6, 6, 20 }), "the same place again changes nothing");
	Check(Set(places, Place{ 10, 1, 9, 9, 40 }) && Find(places, 10)->X == 9 && places.size() == 3, "a place moves");
	Check(Find(places, 11) == nullptr, "no place for an object never seen");
	Check(Expire(places, 25) == 1 && Find(places, 30) == nullptr && places.size() == 2, "old places go");
	Check(Remove(places, 20) && !Remove(places, 20) && places.size() == 1, "a deleted object's place goes");
	AIBlock::Writer pout;
	Write(places, pout);
	AIBlock::Reader pin(pout.Bytes.data(), pout.Bytes.size());
	Places pback;
	Check(Read(pback, pin) && pback == places && Digest(pback) == Digest(places) && Digest(Places{}) == 0, "places survive a save and a load");
	Place const fired{ 5, 1, 100, 100, 1000 };
	Check(Fired_Known(fired, 102, 101, 1200, 3, 450), "a shooter near where it fired is known");
	Check(!Fired_Known(fired, 104, 100, 1200, 3, 450), "not once it has moved on");
	Check(!Fired_Known(fired, 100, 100, 1451, 3, 450), "not after the time");
	// Seen at A at frame 100, fired later from B at frame 300: last seen at B (the seen place first would give A).
	Place const seen_a{ 7, 1, 20, 20, 100 };
	Place const fired_b{ 7, 1, 40, 40, 300 };
	Check(Latest(&seen_a, &fired_b) == &fired_b && Latest(&fired_b, &seen_a) == &fired_b, "a newer shot wins over an older sighting");
	Place const seen_c{ 7, 1, 50, 50, 400 };
	Check(Latest(&seen_c, &fired_b) == &seen_c, "a newer sighting wins over an older shot");
	Place const fired_same{ 7, 1, 60, 60, 400 };
	Check(Latest(&seen_c, &fired_same) == &seen_c, "the sighting on a tie");
	Check(Latest(nullptr, &fired_b) == &fired_b && Latest(&seen_a, nullptr) == &seen_a && Latest(nullptr, nullptr) == nullptr, "either alone, or none");

	// What it saw an enemy own.
	using namespace AIKnow;
	std::vector<Owned> owned;
	int const titan = Type_Key(2, 12);
	int const orca = Type_Key(3, 4);
	int const silo = Type_Key(4, 30);
	Check(Note_Owned(owned, Owned{ 100, 1, titan, 0 }) && Note_Owned(owned, Owned{ 90, 1, titan, 0 }) && Note_Owned(owned, Owned{ 95, 2, titan, 0 }),
		"objects seen go in");
	Check(!Note_Owned(owned, Owned{ 100, 1, titan, 0 }), "the same object seen again counts once");
	Check(Count_Owned(owned, 1, titan) == 2 && Count_Owned(owned, 2, titan) == 1 && Count_Owned(owned, 1, orca) == 0, "counts per owner and type");
	Check(Compare(3, Count_Owned(owned, 1, titan), 2) && !Compare(3, Count_Owned(owned, 1, titan), 3), "\"at least N\" against what it saw");
	Check(Note_Owned(owned, Owned{ 95, 1, titan, 0 }) && Count_Owned(owned, 1, titan) == 3 && Count_Owned(owned, 2, titan) == 0, "a captured object moves owner when seen");
	Check(Forget_Owned(owned, 90) && Count_Owned(owned, 1, titan) == 2, "a deleted object leaves the count");
	Note_Owned(owned, Owned{ 200, 1, silo, 60 });
	Note_Owned(owned, Owned{ 201, 1, silo, 60 });
	Check(Money_Seen(owned, 1, 25) == 3000 && Money_Seen(owned, 2, 25) == 0, "money from the storage seen");
	Check(Compare(0, 1, 2) && Compare(1, 2, 2) && Compare(2, 2, 2) && Compare(4, 3, 2) && Compare(5, 3, 2) && !Compare(6, 3, 2), "the six comparisons");

	// Power evidence.
	AIKnow::Values know;
	Record record;
	Check(!Power_Red(record, 1, 5000, know) && !Power_Yellow(record, 1, 5000, know), "no evidence, no low power");
	record.DarkAt[1] = 5000;
	Check(Power_Red(record, 1, 5000 + know.DarkFrames, know) && !Power_Red(record, 1, 5001 + know.DarkFrames, know), "dark seen: red for a while");
	Check(Power_Yellow(record, 1, 5000, know), "red is also yellow");
	record.PlantLostAt[2] = 6000;
	Check(Power_Yellow(record, 2, 6000 + know.PlantFrames, know) && !Power_Red(record, 2, 6000, know), "a plant seen destroyed: yellow, not red");
	Check(!Power_Yellow(record, 2, 6001 + know.PlantFrames, know) && !Power_Red(record, -1, 0, know) && !Power_Red(record, 16, 0, know), "the evidence fades; no slot, no answer");

	// The KNOW record body.
	Record empty;
	Check(AIKnow::Digest(empty) == 0, "an empty record digests to 0");
	record.Seen_Owned = owned;
	record.Seen = places;
	record.Fired.push_back(fired);
	AIBlock::Writer kout;
	AIKnow::Write(record, kout);
	AIBlock::Reader kin(kout.Bytes.data(), kout.Bytes.size());
	Record kback;
	kback.Sightings = list;
	Check(AIKnow::Read(kback, kin) && kin.At_End(), "the record reads back to its end");
	kback.Sightings = record.Sightings;
	Check(kback == record && AIKnow::Digest(kback) == AIKnow::Digest(record) && AIKnow::Digest(record) != 0, "the record survives a save and a load");
	record.DarkAt[1] = 5001;
	Check(AIKnow::Digest(kback) != AIKnow::Digest(record), "a changed frame changes the digest");

	if (Failures != 0) {
		std::printf("%d FAILED\n", Failures);
		return(1);
	}
	std::printf("all passed\n");
	return(0);
}
