/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Exercises the view model of the waiting-for-players screen.

#include "reconnectview.h"

#include <cstdio>

using namespace ReconnectView;

namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


PlayerInput Seat(char const * name, int id, int conn, int frame, int heard, bool local = false)
{
	PlayerInput player;
	player.Name = name;
	player.Id = id;
	player.Color = id;
	player.ConnIndex = conn;
	player.Frame = frame;
	player.HeardTicks = heard;
	player.Local = local;
	return(player);
}


Input Game(int remaining = 1200)
{
	Input input;
	input.Where = Situation::InGame;
	input.RemainingTicks = remaining;
	input.TotalTicks = 2400;
	return(input);
}


void Test_Rows_And_Seconds(void)
{
	Input input = Game();
	input.Players = {Seat("Me", 0, -1, 0, -1, true), Seat("Ann", 1, 0, 90, 30), Seat("Bob", 2, 1, 80, 300), Seat("Cy", 3, 2, 70, 900)};
	View view = Build_View(input);
	Check(view.Rows.size() == 4, "one row per seat");
	Check(view.Rows[0].State == Link::Self && view.Rows[0].Bars == MAX_BARS, "this machine is always full");
	Check(view.Rows[1].State == Link::Good && view.Rows[1].Bars == MAX_BARS && view.Rows[1].HeardSeconds == 0,
		"heard half a second ago reads good with a full signal");
	Check(view.Rows[2].State == Link::Slow && view.Rows[2].HeardSeconds == 5 && view.Rows[2].Bars == 2,
		"heard five seconds ago reads slow");
	Check(view.Rows[3].State == Link::Silent && view.Rows[3].HeardSeconds == 15 && view.Rows[3].Bars == 1,
		"heard fifteen seconds ago reads silent");
	Check(Bars_For_Ticks(1200) == 0 && Bars_For_Ticks(-1) == 0 && Bars_For_Ticks(120) == 3 && Bars_For_Ticks(479) == 2,
		"the signal bars step down with silence");
	Check(Link_For_Ticks(239) == Link::Good && Link_For_Ticks(240) == Link::Slow && Link_For_Ticks(480) == Link::Silent
		&& Link_For_Ticks(-1) == Link::Silent, "the thresholds are four and eight seconds");
	Check(view.Rows[1].Color == 1 && view.Rows[3].Id == 3, "colour and seat id carry through");
}


void Test_Countdown(void)
{
	Input input = Game(1);
	input.Players = {Seat("Me", 0, -1, 0, -1, true), Seat("Ann", 1, 0, 5, 10)};
	View view = Build_View(input);
	Check(view.SecondsLeft == 1 && view.Left > 0.0f, "the last tick still shows one second");
	input.RemainingTicks = 2400;
	view = Build_View(input);
	Check(view.SecondsLeft == 40 && view.Left == 1.0f, "a full wait shows forty seconds and a full bar");
	input.RemainingTicks = 600;
	view = Build_View(input);
	Check(view.SecondsLeft == 10 && view.Left == 0.25f, "a quarter of the wait left");
	input.RemainingTicks = -5;
	view = Build_View(input);
	Check(view.SecondsLeft == 0 && view.Left == 0.0f, "an expired timer clamps to zero");
	input.TotalTicks = 0;
	input.RemainingTicks = 10;
	Check(Build_View(input).Left == 0.0f, "no total gives an empty bar rather than a division");
}


void Test_Who_Is_Dropped(void)
{
	Input input = Game();
	input.Players = {Seat("Me", 0, -1, 0, -1, true), Seat("Ann", 1, 0, 90, 30), Seat("Bob", 2, 1, 80, 30), Seat("Cy", 3, 2, 80, 30)};
	View view = Build_View(input);
	Check(view.DropRow == 2 && view.Rows[2].NextToDrop && !view.Rows[3].NextToDrop,
		"the lowest frame is dropped, the first connection winning a tie");
	Check(view.Kind == Headline::Behind && view.Culprits.size() == 1 && view.Culprits[0] == 2,
		"a player still heard but holding the frame back is named as behind");

	input.Players[1].Frame = -1;
	view = Build_View(input);
	Check(view.DropRow == 1, "a player who never reported is the furthest behind");

	input.Blocker = 2;
	Check(Build_View(input).DropRow == 3, "the connection the caller names is marked, whatever the frames say");
	input.Blocker = -1;

	input.Players[1] = Seat("Ann", 1, -1, 5, 30);
	view = Build_View(input);
	Check(view.DropRow == 2, "a closed connection cannot be dropped");

	input.Drops = false;
	view = Build_View(input);
	Check(view.DropRow == -1 && view.Result == Outcome::WaitAgain && view.Fate == BaseFate::None,
		"a game type that never drops waits again");
}


void Test_Headlines(void)
{
	Input input = Game();
	input.Players = {Seat("Me", 0, -1, 0, -1, true), Seat("Ann", 1, 0, 90, 30), Seat("Bob", 2, 1, 80, 700)};
	View view = Build_View(input);
	Check(view.Kind == Headline::NotResponding && view.Culprits.size() == 1 && view.Culprits[0] == 2 && !view.NobodyAnswers,
		"one silent player is named");

	input.Players[1].HeardTicks = 300;
	view = Build_View(input);
	Check(view.Kind == Headline::NotResponding && view.Culprits.size() == 2, "a slow player is named with a silent one");

	input.Players[1].HeardTicks = 900;
	view = Build_View(input);
	Check(view.Kind == Headline::YouOffline && view.NobodyAnswers, "nobody heard among several: this machine is the one cut off");

	input.Players.pop_back();
	view = Build_View(input);
	Check(view.Kind == Headline::NotResponding && view.NobodyAnswers && view.Culprits.size() == 1,
		"with one other player the headline names them and the hint still shows");
}


void Test_Start(void)
{
	Input input;
	input.Where = Situation::Start;
	input.RemainingTicks = 3600;
	input.TotalTicks = 2400;
	input.Players = {Seat("Me", 0, -1, 0, -1, true), Seat("Ann", 1, 0, 0, -1), Seat("Bob", 2, 1, -1, -1)};
	input.Players[1].Heard = true;
	View view = Build_View(input);
	Check(view.Kind == Headline::StartWaiting && view.Culprits.size() == 1 && view.Culprits[0] == 2,
		"the start barrier names the players not heard from");
	Check(view.Rows[1].State == Link::Ready && view.Rows[2].State == Link::Waiting, "ready and waiting states");
	Check(view.Result == Outcome::CancelMatch && view.DropRow == -1 && view.Fate == BaseFate::None,
		"at the start nobody is dropped; the match is given up");
	Check(view.Left == 1.0f, "an overlong timer does not exceed a full bar");
	input.Players[1].Heard = false;
	Check(Build_View(input).NobodyAnswers, "nobody answered yet at the start");
}


void Test_Fate(void)
{
	Input input = Game();
	input.Players = {Seat("Me", 0, -1, 0, -1, true), Seat("Ann", 1, 0, 10, 700)};
	Check(Build_View(input).Fate == BaseFate::Computer, "the computer takes over the base by default");
	input.ComputerTakesOver = false;
	Check(Build_View(input).Fate == BaseFate::Destroyed, "the base is destroyed when takeover is off");
	input.ComputerTakesOver = true;
	input.Tournament = true;
	Check(Build_View(input).Fate == BaseFate::Destroyed, "a tournament game destroys the base");
	input.Tournament = false;
	input.Players[1].Observer = true;
	Check(Build_View(input).Fate == BaseFate::None, "an observer has no base");
}


void Test_Votes(void)
{
	Input input = Game();
	input.Players = {Seat("Me", 0, -1, 0, -1, true), Seat("Ann", 1, 0, 90, 30), Seat("Bob", 2, 1, 80, 700), Seat("Cy", 3, 2, 80, 30)};
	input.Players[2].VoterIds = {1, 0, 1, 2, 7};
	View view = Build_View(input);
	Check(view.Rows[2].VotesNeeded == 3, "every other seat has to agree");
	Check(view.Rows[2].Votes == 3 && view.Rows[2].VotedByMe && !view.Rows[2].CanVote,
		"repeat and self votes are not counted, and a voter cannot vote twice");
	Check(view.Rows[2].Voters.size() == 2 && view.Rows[2].Voters[0] == "Ann" && view.Rows[2].Voters[1] == "Me",
		"voters are named in the order they voted; an unknown seat has no name");
	Check(view.Rows[3].CanVote && view.Rows[1].CanVote && !view.Rows[0].CanVote, "other seats can be voted on, not oneself");

	input.Players[0].VoterIds = {1, 3};
	view = Build_View(input);
	Check(view.VotesAgainstMe == 2 && view.Rows[0].Votes == 2, "votes against this machine are counted");

	input.Tournament = true;
	view = Build_View(input);
	Check(!view.Rows[1].CanVote && !view.Rows[2].CanVote, "a tournament game has no kick votes");
	input.Tournament = false;
	input.Players[3].ConnIndex = -1;
	Check(!Build_View(input).Rows[3].CanVote, "a closed connection takes no vote");

	Input pair = Game();
	pair.Players = {Seat("Me", 0, -1, 0, -1, true), Seat("Ann", 1, 0, 90, 30)};
	Check(Build_View(pair).Rows[1].VotesNeeded == 1, "in a pair one vote is enough");
}


void Test_Settling(void)
{
	Input input = Game();
	input.Players = {Seat("Me", 0, -1, 0, -1, true), Seat("Ann", 1, 0, 90, 30), Seat("Bob", 2, 1, 80, 700)};
	View view = Build_View(input);
	Check(view.Stage == Phase::Waiting && view.Answered == 0, "waiting is the normal phase");
	input.Agreement.Active = true;
	input.Agreement.Answered = 1;
	input.Agreement.Needed = 2;
	input.Agreement.RemainingTicks = 300;
	input.Agreement.TotalTicks = 600;
	view = Build_View(input);
	Check(view.Stage == Phase::Settling && view.Kind == Headline::Settling && view.Answered == 1 && view.Needed == 2,
		"an agreement step swaps the headline and carries the tally");
	Check(view.SecondsLeft == 5 && view.Left == 0.5f, "the agreement has its own countdown");
	Check(view.Rows.size() == 3 && view.DropRow == 2, "the rows are unchanged while settling");
}

}	// namespace


int main(void)
{
	Test_Rows_And_Seconds();
	Test_Countdown();
	Test_Who_Is_Dropped();
	Test_Headlines();
	Test_Start();
	Test_Fate();
	Test_Votes();
	Test_Settling();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
