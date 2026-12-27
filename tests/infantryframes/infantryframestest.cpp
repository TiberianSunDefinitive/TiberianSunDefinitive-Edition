/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The in-between pictures of a soldier sheet and the moment they are picked for.

#include "infantryframes.h"

#include <cmath>
#include <cstdio>
#include <vector>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-86s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


using namespace InfantryFrames;

Sequence Sequences[DO_COUNT];


// The light infantry's sequence, 292 pictures.
void Set_Sequences(void)
{
	for (Sequence & sequence : Sequences) sequence = Sequence{0, 1, 1};
	Sequences[DO_PRONE] = Sequence{86, 1, 6};
	Sequences[DO_WALK] = Sequence{8, 6, 6};
	Sequences[DO_FIRE_WEAPON] = Sequence{164, 6, 6};
	Sequences[DO_LIE_DOWN] = Sequence{260, 2, 2};
	Sequences[DO_CRAWL] = Sequence{86, 6, 6};
	Sequences[DO_GET_UP] = Sequence{276, 2, 2};
	Sequences[DO_FIRE_PRONE] = Sequence{212, 6, 6};
	Sequences[DO_IDLE1] = Sequence{56, 15, 0};
	Sequences[DO_IDLE2] = Sequence{71, 14, 0};
	Sequences[DO_GUN_DEATH] = Sequence{134, 15, 0};
	Sequences[DO_EXPLOSION_DEATH] = Sequence{149, 15, 0};
	Sequences[DO_FIRE_DEATH] = Sequence{149, 15, 0};

	// Only a jump jet has these; the lookup does not care that the frames are shared here.
	Sequences[DO_FLY] = Sequence{8, 6, 6};
	Sequences[DO_HOVER] = Sequence{8, 6, 6};
	Sequences[DO_FIREFLY] = Sequence{164, 6, 6};
	Sequences[DO_TUMBLE] = Sequence{134, 15, 0};
}


Table Full_Table(int & end)
{
	Table table;
	table.Stock = 292;
	int const subs[RUN_COUNT] = {4, 4, 2, 2, 4, 4, 2, 2, 2, 2, 2, 4, 4, 2, 2, 4};
	DoType const doings[RUN_COUNT] = {DO_WALK, DO_CRAWL, DO_FIRE_WEAPON, DO_FIRE_PRONE, DO_LIE_DOWN, DO_GET_UP, DO_IDLE1, DO_IDLE2, DO_GUN_DEATH, DO_EXPLOSION_DEATH, DO_FIRE_DEATH, DO_FLY, DO_HOVER, DO_FIREFLY, DO_TUMBLE, DO_STAND_READY};
	int first = table.Stock;
	for (int i = 0; i < RUN_COUNT; i++) {
		table.Runs[i] = Run{first, subs[i]};
		first += Run_Length(RunType(i), table.Runs[i], Sequences[doings[i]]);
	}
	end = first;
	return(table);
}


Moment At(DoType doing, int stage, int timer, int rate, int slot)
{
	Moment moment;
	moment.Doing = doing;
	moment.Stage = stage;
	moment.Timer = timer;
	moment.Rate = rate;
	moment.Slot = slot;
	moment.Turn = float(slot);
	return(moment);
}


void Test_Parse(void)
{
	Run run;
	Check(Parse_Run("292,4", run) && run.First == 292 && run.Sub == 4, "first,sub is read");
	Check(Parse_Run(" 436 , 2 ", run) && run.First == 436 && run.Sub == 2, "spaces are allowed");
	bool const rejected = !Parse_Run("292", run) && !Parse_Run("", run) && !Parse_Run(nullptr, run) && !Parse_Run("a,4", run)
		&& !Parse_Run("292,0", run) && !Parse_Run("292,17", run) && !Parse_Run("-1,4", run) && !Parse_Run("99999,4", run) && !Parse_Run("292,4,1", run);
	Check(rejected && run.First == 436 && run.Sub == 2, "anything else is refused and changes nothing");
}


void Test_Fits(void)
{
	int end = 0;
	Table const table = Full_Table(end);
	Check(table.Runs[RUN_CRAWL].First == 436, "a walk split in four holds 144 in-betweens");
	Check(Fits(table, 292, end, Sequences), "a full sheet fits");
	Check(!Fits(table, 292, end - 1, Sequences), "a sheet one picture short does not");
	Check(!Fits(table, 292, 292, Sequences) && !Fits(table, 292, 100, Sequences), "a stock size sheet has no in-betweens");
	Check(!Fits(table, 300, end, Sequences), "another stock count does not fit");
	Check(!Fits(Table(), 292, end, Sequences), "no section does not fit");
	Table low = table;
	low.Runs[RUN_WALK].First = 291;
	Check(!Fits(low, 292, end, Sequences), "a run may not lie over the stock pictures");
	Table walk;
	walk.Stock = 292;
	walk.Runs[RUN_WALK] = Run{292, 4};
	Check(Fits(walk, 292, 436, Sequences) && !Fits(walk, 292, 435, Sequences), "a sheet may have in-betweens for one action only");
}


void Test_Pictures(void)
{
	int end = 0;
	Table const table = Full_Table(end);

	// Every in-between of every action against the formula of the sheet's contract, and inside the sheet.
	bool formula = true;
	bool inside = true;
	bool stock = true;
	bool held = true;
	for (int d = DO_FIRST; d < DO_COUNT; d++) {
		DoType const doing = DoType(d);
		RunType const type = Run_Of(doing);
		if (type == RUN_NONE) continue;
		Sequence const & sequence = Sequences[d];
		Run const & run = table.Runs[type];
		for (int slot = 0; slot < SLOTS; slot++) {
			for (int stage = 0; stage < sequence.Count; stage++) {
				int const base = sequence.Frame + stage + slot * sequence.Jump;
				stock = stock && Picture(&table, At(doing, stage, 0, 1, slot), 0.0f, sequence) == base;
				stock = stock && Picture(nullptr, At(doing, stage, 0, 1, slot), 0.9f, sequence) == base;
				for (int s = 1; s < run.Sub; s++) {
					int const got = Picture(&table, At(doing, stage, 0, 1, slot), (float(s) + 0.5f) / float(run.Sub), sequence);
					int const facing = sequence.Jump > 0 ? slot : 0;
					if (stage == sequence.Count - 1 && !Plays_On(doing)) {
						held = held && got == base;
					} else {
						formula = formula && got == run.First + (facing * sequence.Count + stage) * (run.Sub - 1) + (s - 1);
					}
					inside = inside && got >= 0 && got < end;
				}
			}
		}
	}
	Check(stock, "a stage starts on its stock picture, and without a table shows nothing else");
	Check(formula, "in-betweens follow the sheet's formula");
	Check(held, "the last stage of an action that does not play on holds its picture");
	Check(inside, "no picture lies outside the sheet");
	Check(Picture(&table, At(DO_WALK, 5, 0, 3, 0), 0.9f, Sequences[DO_WALK]) == 292 + 5 * 3 + 2, "the walk's last stage leads back to its first");
	Check(Picture(&table, At(DO_WALK, 6 * 7 + 2, 2, 3, 3), 0.0f, Sequences[DO_WALK]) == 8 + 3 * 6 + 2, "a stage counted past the cycle wraps, as Shape_Number does");
	Check(Picture(&table, At(DO_PRONE, 0, 3, 6, 2), 0.5f, Sequences[DO_PRONE]) == 86 + 12, "a pose without a run keeps its stock picture");
	Check(Picture(&table, At(DO_TUMBLE, 0, 0, 1, 2), 0.5f, Sequence{0, 0, 0}) == 0, "an action the type does not have is harmless");
}


void Test_Stage_Share(void)
{
	Check(Stage_Share(3, 2, 0.0f) == 0.0f, "the tick that begins a stage shows its start");
	Check(std::fabs(Stage_Share(3, 0, 0.5f) - 2.5f / 3.0f) < 1.0e-6f, "half way through its last tick");
	Check(Stage_Share(3, 0, 1.0f) < 1.0f && Stage_Share(0, 0, 0.5f) == 0.0f && Stage_Share(3, 9, 0.0f) == 0.0f, "never past the stage, and safe on odd timers");
}


void Test_Glide_Rule(void)
{
	Check(Glides(true) && !Glides(false), "only soldiers with in-betweens glide");
	Check(!Glides(true, GlideRule::NONE) && Glides(false, GlideRule::EVERYONE), "the rule can say none or everyone");
}


void Test_Turn(void)
{
	int end = 0;
	Table const table = Full_Table(end);
	Sequence const & ready = Sequences[DO_STAND_READY];
	int const first = table.Runs[RUN_TURN].First;
	bool formula = true;
	for (int slot = 0; slot < SLOTS; slot++) {
		formula = formula && Turn_Picture(table, float(slot), ready) == slot;
		for (int s = 1; s < 4; s++) {
			formula = formula && Turn_Picture(table, float(slot) + float(s) / 4.0f, ready) == first + slot * 3 + (s - 1);
		}
	}
	Check(formula, "turn in-betweens follow the sheet's formula");
	Check(Turn_Picture(table, 7.99f, ready) == 0 && Turn_Picture(table, -0.25f, ready) == first + 7 * 3 + 2 && Turn_Picture(table, 8.5f, ready) == first + 1, "the turn wraps round the last slot");

	Moment moment = At(DO_STAND_READY, 0, 0, 0, 7);
	int ticks = 0;
	bool short_way = true;
	while (moment.Turn != 1.0f && ticks < 20) {
		moment.Turn = Turn_Step(moment, DO_STAND_READY, 1);
		short_way = short_way && (moment.Turn >= 7.0f || moment.Turn <= 1.0f);
		ticks++;
	}
	Check(ticks == 4 && short_way, "a quarter turn takes four ticks, the short way round");
	Check(Turn_Step(At(DO_WALK, 0, 0, 3, 7), DO_WALK, 3) == 3.0f && Turn_Step(At(DO_WALK, 0, 0, 3, 7), DO_STAND_READY, 3) == 3.0f
		&& Turn_Step(At(DO_STAND_READY, 0, 0, 0, 7), DO_WALK, 3) == 3.0f, "any other action faces its way at once");
}


/*
 * A soldier walking at 12 leptons a tick, with the stage logic of StageClass and the arrival steps of
 * WalkLocomotionClass, drawn between ticks. The planted foot should stay where it is on the ground.
 */
void Test_Foot_Slide(void)
{
	int end = 0;
	Table const table = Full_Table(end);
	Sequence const & walk = Sequences[DO_WALK];
	double const stride = 12.0 * 18.0;

	struct Tick { double At; Moment Pose; };
	std::vector<Tick> ticks;
	Tick now{0.0, At(DO_WALK, 0, 3, 3, 0)};
	double head = 256.0;
	for (int i = 0; i < 2000; i++) {
		if (i > 0 && now.Pose.Timer == 0) {
			now.Pose.Stage++;
			now.Pose.Timer = now.Pose.Rate;
		}
		if (head < 0.0) {
			head = now.At + 256.0;
		} else if (head - now.At < 17.0) {
			now.At = head;
			head = -1.0;
		} else {
			now.At += 12.0;
		}
		now.Pose.Timer--;
		ticks.push_back(now);
	}

	auto drift = [&](Table const * sheet) {
		double total = 0.0;
		double low = 0.0;
		double high = 0.0;
		int stances = 0;
		int last = -1;
		for (size_t i = 0; i + 1 < ticks.size(); i++) {
			for (int f = 0; f < 7; f++) {
				float const share = float(f) / 7.0f;
				int const picture = Picture(sheet, ticks[i].Pose, share, walk);
				double const phase = picture < 292 ? double(picture - walk.Frame) / 6.0
					: (double((picture - 292) / 3) + double((picture - 292) % 3 + 1) / 4.0) / 6.0;
				int const foot = phase >= 0.5 ? 1 : 0;
				double const body = ticks[i].At + (ticks[i + 1].At - ticks[i].At) * share;
				double const at = body + stride * (0.25 - (phase - 0.5 * foot));
				if (foot != last) {
					total += high - low;
					stances++;
					low = high = at;
					last = foot;
				}
				low = std::min(low, at);
				high = std::max(high, at);
			}
		}
		return(total / stances);
	};
	double const stock = drift(nullptr);
	double const split = drift(&table);
	std::printf("foot drift a step: %.1f leptons on stock pictures, %.1f split in four\n", stock, split);
	Check(stock > 30.0, "gliding on the stock pictures slides the planted foot");
	Check(split < 14.0, "in-betweens keep it within a tick's walk or so");
}


void Test_Sheet_Of(void)
{
	auto const stem = [](char const * picture, char const * type, char const * name) { return(Sheet_Of(picture, type, name).Stem); };
	Check(stem("SLAV", "SLAV", "Slavick") == "SLAV" && stem("slav", "Slav", "SLAVIK") == "slav", "Slavik keeps his own sheet");
	Check(stem("SLAV", "ELCAD", "Elite Cadre") == "ELITE", "the Elite Cadre does not");
	Check(stem("SLAV", "Steve", "Steve Tall") == "ELITE" && stem("SLAV", "SLAV", "") == "ELITE", "nor does anyone unknown with his picture");
	Check(stem("SLAV", "SLAV", "Riot Infantry") == "RIOT" && stem("SLAV", "SLAV", "Commander") == "MICHAEL", "GDI's men with his picture are not Nod's elite");
	Check(stem("SLAV", "SLAV", "Captured Commander") == "CMDNOD" && stem("SLAV", "SLAV", "Hassan") == "HASSAN" && stem("SLAV", "SLAV", "Toxin Soldier") == "TOXIN" && stem("SLAV", "SLAV", "Priest") == "PRIEST",
		"Nod's have sheets of their own");
	Check(stem("MUTANT", "MUTANT", "Jake McNeil") == "JAKE" && stem("MUTANT", "MUTANT", "Mutant") == "MUTANT", "Jake is no mutant");
	Check(stem("CIV2", "CIV2", "Mortimer") == "MORTIMER" && stem("CIV2", "CIV2", "Civilian") == "CIV2", "Mortimer is no civilian");
	Check(stem("CIV3", "CTECH", "Technician") == "TECH" && Sheet_Of("CIV3", "CTECH", "Technician").Split, "a technician has a sheet per side");
	Check(stem("CIV3", "CTECH", "Believer") == "CIV3" && stem("CIV3", "CIV3", "Civilian") == "CIV3" && !Sheet_Of("CIV3", "CTECH", "Believer").Split, "Mortimer's believers stay civilians");
	Check(stem("E2", "SLAV", "Priest") == "E2" && stem("SLAVE", "SLAVE", "Slave") == "SLAVE" && stem("DOGGIE", "DOGGIE", "Tiberian Fiend") == "DOGGIE" && !Sheet_Of("E2", "E2", "").Split,
		"any other picture names its sheet");
}


void Test_Fits_Anim(void)
{
	Check(Fits_Anim(61, 61, 296, 61, 61, 296) && Fits_Anim(61, 61, 296, 87, 77, 296), "an animation's sheet may have a larger canvas");
	Check(!Fits_Anim(61, 61, 296, 61, 61, 300) && !Fits_Anim(61, 61, 296, 61, 61, 290), "but not more or fewer pictures");
	Check(!Fits_Anim(61, 61, 296, 60, 61, 296) && !Fits_Anim(61, 61, 296, 61, 60, 296), "nor a smaller canvas");
	Check(!Fits_Anim(0, 0, 0, 0, 0, 0), "an empty sheet fits nothing");
}


void Test_Pick_Sheet(void)
{
	bool const none[tc32::kMaxLooks] = {};
	bool const one[tc32::kMaxLooks] = { true };
	bool const two[tc32::kMaxLooks] = { true, true };
	bool const gap[tc32::kMaxLooks] = { true, false, true };
	int worn[2] = {};
	int worn_gap[3] = {};
	bool plain = true;
	bool keeps = true;
	bool by_stock = true;
	for (unsigned int object = 0; object < 300; object++) {
		plain = plain && Pick_Sheet(object, 0, 0, 0, none) == -1 && Pick_Sheet(object, 1, 0, 0, one) == 0;
		int const look = Pick_Sheet(object, 0, 0, 0, two);
		keeps = keeps && (look == 0 || look == 1) && Pick_Sheet(object, 1, 0, 0, two) == look;
		worn[look == 1]++;
		int const wide = Pick_Sheet(object, 0, 0, 0, gap);
		keeps = keeps && (wide == 0 || wide == 2);
		worn_gap[wide == 2 ? 2 : 0]++;
		for (int stock_look = 0; stock_look < 3; stock_look++) {
			by_stock = by_stock && Pick_Sheet(object, 3, stock_look, 0, gap) == (stock_look == 1 ? -1 : stock_look);
		}
	}
	bool files = true;
	for (int worn_look = 0; worn_look < 3; worn_look++) {
		for (int first_look = 0; first_look < 3; first_look++) {
			files = files && Pick_Sheet(7u, 3, worn_look, first_look, one) == (first_look == worn_look ? 0 : -1);
		}
	}
	Check(files, "a sheet with several true-colour files is used where it shows the look of the stock picture");
	Check(Run_Of(DO_FIRE_DEATH) == RUN_DIE5, "the death by fire has a run of its own");
	Check(plain, "without a sheet the stock picture is drawn, a single sheet serves all");
	Check(keeps && worn[0] == 150 && worn[1] == 150, "of two sheets each soldier keeps one, and as many wear either");
	Check(worn_gap[0] == 150 && worn_gap[2] == 150, "a sheet that does not fit is left out");
	Check(by_stock, "a look of the stock picture is kept, and stays with the stock picture where it has no sheet");
}

}	// namespace


int main()
{
	Set_Sequences();
	Test_Parse();
	Test_Fits();
	Test_Pictures();
	Test_Stage_Share();
	Test_Glide_Rule();
	Test_Turn();
	Test_Foot_Slide();
	Test_Sheet_Of();
	Test_Fits_Anim();
	Test_Pick_Sheet();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
