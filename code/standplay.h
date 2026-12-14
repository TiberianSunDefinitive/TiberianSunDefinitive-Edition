/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

/*
 * The decisions of the harness's scripted player (standplayer.cpp, [Benchmark] Player=), free of engine types so that
 * tests/standplay runs them alone. The player is a stand-in for a human that reacts: it looks at the game only on
 * decision frames spaced by a human reaction delay, and each of its squads walks the small phase machine below.
 * Whole numbers only; no random numbers; ties go to the lower object ID.
 */
namespace StandPlay
{
	/// Frames between two looks of the player: a reaction delay in real milliseconds at a speed given in frames per real
	/// second (20 at the default speed, about 130 at the fastest). Rounded up; at least one frame.
	constexpr int React_Frames(int milliseconds, int frames_per_second)
	{
		long long const ms = milliseconds < 0 ? 0 : milliseconds;
		long long const fps = frames_per_second < 1 ? 1 : frames_per_second;
		long long const frames = (ms * fps + 999) / 1000;
		return(frames < 1 ? 1 : (int)frames);
	}

	/// Does the player look on this frame? The first look is on frame `from`, then one every `period` frames.
	constexpr bool Is_Decision_Frame(int frame, int from, int period)
	{
		return(period > 0 && frame >= from && (frame - from) % period == 0);
	}

	/// Distance in cells, an estimate of the straight line: the longer side plus half the shorter. Exact along the axes,
	/// at most 12 % long elsewhere (a diagonal of 7 cells is 10, the straight line 9.9).
	constexpr int Distance(int dx, int dy)
	{
		dx = dx < 0 ? -dx : dx;
		dy = dy < 0 ? -dy : dy;
		return((dx > dy ? dx : dy) + (dx > dy ? dy : dx) / 2);
	}

	struct Point
	{
		int X;
		int Y;
	};

	/// The point a share num/den of the way from `from` to `to` (rounded towards `from`).
	constexpr Point Between(Point from, Point to, int num, int den)
	{
		if (den <= 0) {
			return(from);
		}
		return(Point{ from.X + (to.X - from.X) * num / den, from.Y + (to.Y - from.Y) * num / den });
	}

	/// Where a unit with a weapon of `range` cells stands to hit `target` while coming from `from`: on the line between
	/// them, `range` cells from the target (by Distance), or `from` itself when it is already that close.
	constexpr Point Stand_Off(Point from, Point target, int range)
	{
		int const dx = from.X - target.X;
		int const dy = from.Y - target.Y;
		int const length = Distance(dx, dy);
		if (length <= range || length == 0) {
			return(from);
		}
		return(Point{ target.X + dx * range / length, target.Y + dy * range / length });
	}

	/// One object the player could choose: a lower rank wins, then the shorter distance, then the lower ID.
	struct Candidate
	{
		int Id;
		int Rank;
		int Distance;
	};

	/// The index of the best candidate, or -1 for none. The result does not depend on the order of the list.
	inline int Pick(Candidate const * list, int count)
	{
		int best = -1;
		for (int index = 0; index < count; index++) {
			Candidate const & c = list[index];
			if (best < 0) {
				best = index;
				continue;
			}
			Candidate const & b = list[best];
			if (c.Rank < b.Rank || (c.Rank == b.Rank && (c.Distance < b.Distance || (c.Distance == b.Distance && c.Id < b.Id)))) {
				best = index;
			}
		}
		return(best);
	}

	/// An enemy building the player has seen: where it stood and what it was.
	struct Known
	{
		int Id;
		Point At;
		bool Armed;
		bool Refinery;
	};

	/// What the player remembers between its looks, as a person would: the enemy buildings it has seen (until it sees
	/// that one is gone) and the starts it has looked at. Harness state only, never saved.
	struct Memory
	{
		static int const MAX = 256;

		Known Items[MAX] = {};
		int Count = 0;
		unsigned Starts = 0;

		void Clear(void)
		{
			Count = 0;
			Starts = 0;
		}

		/// A building seen on this look: added, or its entry brought up to date.
		void See(Known const & known)
		{
			for (int index = 0; index < Count; index++) {
				if (Items[index].Id == known.Id) {
					Items[index] = known;
					return;
				}
			}
			if (Count < MAX) {
				Items[Count++] = known;
			}
		}

		/// Forgets every entry for which gone(entry) holds, keeping the order of the rest. Returns how many it forgot.
		template<class GONE>
		int Forget(GONE gone)
		{
			int kept = 0;
			for (int index = 0; index < Count; index++) {
				if (!gone(Items[index])) {
					Items[kept++] = Items[index];
				}
			}
			int const forgot = Count - kept;
			Count = kept;
			return(forgot);
		}

		void Visit(int start)
		{
			if (start >= 0 && start < 32) {
				Starts |= 1u << start;
			}
		}

		bool Visited(int start) const
		{
			return(start >= 0 && start < 32 && (Starts & (1u << start)) != 0);
		}

		/// The index of the best remembered building for rank (lower first, -1 not at all), then the shorter distance from
		/// `from`, then the lower ID; -1 for none.
		template<class RANK>
		int Best(Point from, RANK rank) const
		{
			Candidate list[MAX];
			int where[MAX];
			int n = 0;
			for (int index = 0; index < Count; index++) {
				int const r = rank(Items[index]);
				if (r < 0) {
					continue;
				}
				list[n] = Candidate{ Items[index].Id, r, Distance(Items[index].At.X - from.X, Items[index].At.Y - from.Y) };
				where[n++] = index;
			}
			int const pick = Pick(list, n);
			return(pick < 0 ? -1 : where[pick]);
		}
	};

	enum Phase
	{
		ADVANCE,	// on the way to its goal (the enemy, or its post)
		HOLD,		// at its post, waiting for an enemy to come in reach
		ENGAGE,		// fighting what it saw
		RETREAT,	// pulling back home
		REST,		// at home, waiting before the next sortie
		GONE,		// every unit dead
		PHASE_COUNT
	};

	inline char const * Phase_Name(Phase phase)
	{
		static char const * const _names[PHASE_COUNT] = { "ADVANCE", "HOLD", "ENGAGE", "RETREAT", "REST", "GONE" };
		return(phase >= 0 && phase < PHASE_COUNT ? _names[phase] : "?");
	}

	/// What a squad's role makes of the phases.
	struct Role
	{
		bool Retreats;		// pulls back home when hurt (a rush and an ambush never do)
		bool Holds;			// stops at its goal and waits there (an ambush, artillery at its stand-off point)
		int FleePercent;	// retreats when its strength falls below this share of the sortie's start; 0 never
		int EngageFor;		// frames of fighting after which it runs (hit and run, bait); 0 fights on
		int Rest;			// frames it waits at home before the next sortie
		bool HitsFirst;		// a target in reach comes before danger: it strikes, and danger counts only after EngageFor
		bool ShortRetreat;	// a retreat ends once no armed enemy is near and it is not hurt, not only at home (slow guns
							// that would otherwise cross the map home from every passing unit)
		bool StrikesAtGoal;	// its hit-and-run clock sends it home only near its goal: a fight on the way that it is not
							// losing goes on, and then the march (a poke meant for the base that meets a lone unit)
	};

	/// What the squad saw on this decision frame.
	struct Look
	{
		int Frame;
		int PhaseFrame;		// frame the current phase began
		int Alive;			// units of the squad still alive
		int Strength;		// their strength now
		int SortieStrength;	// their strength when this sortie began
		bool AtHome;		// the squad's middle is within the home radius
		bool AtGoal;		// the squad's middle is within two cells of its goal
		bool TargetSeen;	// an enemy it may fight is in reach (for a holding role: in reach of its post)
		bool Danger;		// an armed enemy it does not stand up to is close (raider, artillery)
		bool EnemyNear;		// an armed enemy it can see is within 10 cells: what it could pull back from
		bool NearGoal;		// the squad's middle is within the strike radius of its goal
	};

	/// Has the squad lost more than its flee share of the strength it set out with?
	inline bool Is_Hurt(Role const & role, Look const & look)
	{
		return(role.FleePercent > 0 && look.SortieStrength > 0 && look.Strength * 100 < look.SortieStrength * role.FleePercent);
	}

	/// Is the squad hurt (in a fight it can see) or threatened enough to pull back?
	inline bool Must_Retreat(Role const & role, Look const & look)
	{
		if (!role.Retreats) {
			return(false);
		}
		if (look.Danger) {
			return(true);
		}
		// Hurt with no armed enemy in sight (a veinhole bites it on the way): it presses on out of it rather than turning
		// back through it, as a person who sees no one to pull back from would.
		return(look.EnemyNear && Is_Hurt(role, look));
	}

	/// Must a squad that is fighting pull back now? A hit-and-run squad ignores danger until its strike time is up (only
	/// its losses send it back before that); every other squad as Must_Retreat.
	inline bool Must_Break_Off(Role const & role, Look const & look)
	{
		if (role.HitsFirst && role.EngageFor > 0 && look.Frame - look.PhaseFrame < role.EngageFor) {
			return(role.Retreats && Is_Hurt(role, look));
		}
		return(Must_Retreat(role, look));
	}

	/// The squad's next phase. A new sortie begins where REST (or a fresh squad) turns into ADVANCE.
	inline Phase Next(Phase now, Role const & role, Look const & look)
	{
		if (look.Alive <= 0) {
			return(GONE);
		}
		switch (now) {
		case GONE:
			return(ADVANCE);	// a new wave was made
		case ADVANCE:
			if (role.HitsFirst && !role.Holds && look.TargetSeen && !(role.Retreats && Is_Hurt(role, look))) return(ENGAGE);
			if (Must_Retreat(role, look)) return(RETREAT);
			if (role.Holds) {
				if (!look.AtGoal) return(ADVANCE);
				return(look.TargetSeen ? ENGAGE : HOLD);
			}
			return(look.TargetSeen ? ENGAGE : ADVANCE);
		case HOLD:
			if (Must_Retreat(role, look)) return(RETREAT);
			if (look.TargetSeen) return(ENGAGE);
			return(look.AtGoal ? HOLD : ADVANCE);
		case ENGAGE:
			if (Must_Break_Off(role, look)) return(RETREAT);
			if (role.EngageFor > 0 && look.Frame - look.PhaseFrame >= role.EngageFor) {
				if (role.StrikesAtGoal && !look.NearGoal) return(look.TargetSeen ? ENGAGE : ADVANCE);
				return(RETREAT);
			}
			return(look.TargetSeen ? ENGAGE : ADVANCE);
		case RETREAT:
			if (role.ShortRetreat && !look.EnemyNear && !look.Danger && !Is_Hurt(role, look)) return(REST);
			return(look.AtHome ? REST : RETREAT);
		case REST:
			return(look.Frame - look.PhaseFrame >= role.Rest ? ADVANCE : REST);
		default:
			return(now);
		}
	}
}
