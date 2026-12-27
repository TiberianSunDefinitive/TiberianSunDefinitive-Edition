/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// What the waiting-for-players screen says, worked out from the connection data. It holds no
// window or network code: the wait loop fills an Input, the screen draws the View. The wait has
// a Phase so that a later agreement step between machines can be shown without a new screen.

#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace ReconnectView {

constexpr int SECOND_TICKS = 60;
constexpr int GOOD_TICKS = 240;			// Heard within this long: answering.
constexpr int SLOW_TICKS = 480;			// Heard within this long: slow. Beyond it: silent.
constexpr int GONE_TICKS = 1200;		// The signal reads empty beyond this.
constexpr int MAX_BARS = 4;

enum class Situation {
	Start,			// The barrier that starts a match.
	InGame			// A stall in a running match.
};

enum class Phase {
	Waiting,		// Counting down to the drop.
	Settling		// The machines are agreeing on who goes (not raised by the netcode yet).
};

enum class Link {
	Self,
	Waiting,		// Start: not heard from yet.
	Ready,			// Start: heard from.
	Good,
	Slow,
	Silent
};

enum class Headline {
	StartWaiting,	// Start: waiting for the listed players.
	Behind,			// In game: the listed player is holding the frame back but is still heard.
	NotResponding,	// In game: the listed players have gone quiet.
	YouOffline,		// In game: nobody is heard, so this machine is the likely one cut off.
	Settling
};

enum class Outcome {
	CancelMatch,	// Start: the match is given up.
	DropPlayer,		// In game: whether the marked player goes is decided.
	WaitAgain		// A game type that never drops: the wait starts over.
};

enum class BaseFate {
	None,			// Nothing to hand over (an observer, or no drop).
	Computer,
	Destroyed
};

struct PlayerInput {
	std::string Name;
	int Id = -1;					// The seat's stable id, as the vote arrays use it.
	int Color = -1;					// Index into the player colour table, or -1.
	int ConnIndex = -1;				// Connection index; -1 for this machine or a closed connection.
	bool Local = false;
	bool Observer = false;
	bool Host = false;
	bool Heard = false;				// Start: has this player answered?
	int Frame = -1;					// The last frame this player reported; -1 for none.
	int HeardTicks = -1;			// Ticks since this player's last frame message; -1 for unknown.
	std::vector<int> VoterIds;		// Seats that voted to remove this player.
};

struct AgreementInput {
	bool Active = false;
	int Answered = 0;
	int Needed = 0;
	int RemainingTicks = 0;
	int TotalTicks = 0;
};

struct Input {
	Situation Where = Situation::InGame;
	int RemainingTicks = 0;			// Until the decision.
	int TotalTicks = 0;
	int Blocker = -1;				// The connection the time limit is charged to; -1 leaves it to the frames.
	bool Drops = true;				// Does the game drop a silent player at zero?
	bool Tournament = false;		// No kick votes; a departed base is destroyed.
	bool ComputerTakesOver = true;
	std::vector<PlayerInput> Players;
	AgreementInput Agreement;
};

struct Row {
	std::string Name;
	int Id = -1;
	int Color = -1;
	bool Local = false;
	bool Observer = false;
	bool Host = false;
	Link State = Link::Good;
	int HeardSeconds = -1;			// -1 when unknown.
	int Bars = 0;					// 0 to MAX_BARS.
	int Votes = 0;
	int VotesNeeded = 0;
	bool VotedByMe = false;
	bool CanVote = false;
	bool NextToDrop = false;
	std::vector<std::string> Voters;
};

struct View {
	Situation Where = Situation::InGame;
	Phase Stage = Phase::Waiting;
	Headline Kind = Headline::NotResponding;
	std::vector<int> Culprits;		// Rows the headline names.
	bool NobodyAnswers = false;		// Hint: this machine itself may be cut off.
	int SecondsLeft = 0;
	float Left = 0.0f;				// Share of the countdown still to run, 0 to 1.
	Outcome Result = Outcome::DropPlayer;
	BaseFate Fate = BaseFate::None;
	int DropRow = -1;				// The row the drop will take, or -1.
	int VotesAgainstMe = 0;
	int Answered = 0;				// Settling: machines that have answered.
	int Needed = 0;
	std::vector<Row> Rows;
};


inline int Bars_For_Ticks(int ticks)
{
	if (ticks < 0) {
		return(0);
	}
	if (ticks < 2 * SECOND_TICKS) {
		return(MAX_BARS);
	}
	if (ticks < GOOD_TICKS) {
		return(3);
	}
	if (ticks < SLOW_TICKS) {
		return(2);
	}
	return(ticks < GONE_TICKS ? 1 : 0);
}


inline Link Link_For_Ticks(int ticks)
{
	if (ticks < 0 || ticks >= SLOW_TICKS) {
		return(Link::Silent);
	}
	return(ticks >= GOOD_TICKS ? Link::Slow : Link::Good);
}


inline float Share_Left(int remaining, int total)
{
	if (total <= 0) {
		return(0.0f);
	}
	return(std::clamp((float)remaining / (float)total, 0.0f, 1.0f));
}


inline int Seconds_From_Ticks(int ticks)
{
	return(ticks <= 0 ? 0 : (ticks + SECOND_TICKS - 1) / SECOND_TICKS);
}


inline View Build_View(Input const & input)
{
	View view;
	view.Where = input.Where;
	view.SecondsLeft = Seconds_From_Ticks(input.RemainingTicks);
	view.Left = Share_Left(input.RemainingTicks, input.TotalTicks);

	int const seats = (int)input.Players.size();
	int const needed = std::max(1, seats - 1);
	int localid = -1;
	for (PlayerInput const & player : input.Players) {
		if (player.Local) {
			localid = player.Id;
		}
	}

	for (PlayerInput const & player : input.Players) {
		Row row;
		row.Name = player.Name;
		row.Id = player.Id;
		row.Color = player.Color;
		row.Local = player.Local;
		row.Observer = player.Observer;
		row.Host = player.Host;

		if (player.Local) {
			row.State = Link::Self;
			row.Bars = MAX_BARS;
		} else if (input.Where == Situation::Start) {
			row.State = player.Heard ? Link::Ready : Link::Waiting;
			row.Bars = player.Heard ? MAX_BARS : 0;
		} else {
			row.State = Link_For_Ticks(player.HeardTicks);
			row.Bars = Bars_For_Ticks(player.HeardTicks);
		}
		if (!player.Local && player.HeardTicks >= 0) {
			row.HeardSeconds = player.HeardTicks / SECOND_TICKS;
		}

		row.VotesNeeded = needed;
		for (std::size_t at = 0; at < player.VoterIds.size(); at++) {
			int const voter = player.VoterIds[at];
			bool const repeat = std::find(player.VoterIds.begin(), player.VoterIds.begin() + (std::ptrdiff_t)at, voter) != player.VoterIds.begin() + (std::ptrdiff_t)at;
			if (voter == player.Id || repeat) {
				continue;
			}
			row.Votes++;
			if (voter == localid) {
				row.VotedByMe = true;
			}
			for (PlayerInput const & other : input.Players) {
				if (other.Id == voter) {
					row.Voters.push_back(other.Name);
					break;
				}
			}
		}
		row.CanVote = !player.Local && !input.Tournament && !row.VotedByMe && player.ConnIndex >= 0;
		if (player.Local) {
			view.VotesAgainstMe = row.Votes;
		}
		view.Rows.push_back(row);
	}

	// The limit is charged to the connection the caller names. Without one it is the lowest frame, the first one winning a tie.
	if (input.Where == Situation::InGame && input.Drops) {
		int lowest = 0;
		bool found = false;
		for (std::size_t index = 0; index < input.Players.size(); index++) {
			PlayerInput const & player = input.Players[index];
			if (player.Local || player.ConnIndex < 0 || (input.Blocker >= 0 && player.ConnIndex != input.Blocker)) {
				continue;
			}
			if (!found || player.Frame < lowest
				|| (player.Frame == lowest && player.ConnIndex < input.Players[(std::size_t)view.DropRow].ConnIndex)) {
				found = true;
				lowest = player.Frame;
				view.DropRow = (int)index;
			}
		}
		if (view.DropRow >= 0) {
			view.Rows[(std::size_t)view.DropRow].NextToDrop = true;
		}
	}

	if (input.Where == Situation::Start) {
		view.Result = Outcome::CancelMatch;
	} else {
		view.Result = input.Drops ? Outcome::DropPlayer : Outcome::WaitAgain;
	}
	if (view.Result == Outcome::DropPlayer && view.DropRow >= 0 && !view.Rows[(std::size_t)view.DropRow].Observer) {
		view.Fate = (!input.Tournament && input.ComputerTakesOver) ? BaseFate::Computer : BaseFate::Destroyed;
	}

	int remotes = 0;
	int heard = 0;
	for (std::size_t index = 0; index < view.Rows.size(); index++) {
		Row const & row = view.Rows[index];
		if (row.Local) {
			continue;
		}
		remotes++;
		bool const answering = input.Where == Situation::Start ? row.State == Link::Ready : row.State != Link::Silent;
		if (answering) {
			heard++;
		}
	}
	view.NobodyAnswers = remotes > 0 && heard == 0;

	if (input.Where == Situation::Start) {
		view.Kind = Headline::StartWaiting;
		for (std::size_t index = 0; index < view.Rows.size(); index++) {
			if (!view.Rows[index].Local && view.Rows[index].State == Link::Waiting) {
				view.Culprits.push_back((int)index);
			}
		}
	} else if (view.NobodyAnswers && remotes >= 2) {
		view.Kind = Headline::YouOffline;
	} else {
		for (std::size_t index = 0; index < view.Rows.size(); index++) {
			Link const state = view.Rows[index].State;
			if (state == Link::Slow || state == Link::Silent) {
				view.Culprits.push_back((int)index);
			}
		}
		view.Kind = Headline::NotResponding;
		if (view.Culprits.empty()) {
			view.Kind = Headline::Behind;
			if (view.DropRow >= 0) {
				view.Culprits.push_back(view.DropRow);
			}
		}
	}

	if (input.Agreement.Active) {
		view.Stage = Phase::Settling;
		view.Kind = Headline::Settling;
		view.Answered = input.Agreement.Answered;
		view.Needed = input.Agreement.Needed;
		view.SecondsLeft = Seconds_From_Ticks(input.Agreement.RemainingTicks);
		view.Left = Share_Left(input.Agreement.RemainingTicks, input.Agreement.TotalTicks);
	}

	return(view);
}

}	// namespace ReconnectView
