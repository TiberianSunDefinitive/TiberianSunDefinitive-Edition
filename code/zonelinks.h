/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <set>
#include <utility>
#include <vector>

/*
 * Pairs of zone or subzone ids that the zone and subzone rebuilds gather, held as 32-bit values so
 * that a map with more than 65535 subzones keeps every id. A pair is held as the site that found it
 * wrote it, so one touching may appear as both (a,b) and (b,a).
 */
using ZonePair = std::pair<int, int>;
using ZonePairSet = std::set<ZonePair>;


/*
 * The subzone links one rebuild has staged. The route search reads a subzone's neighbors in list
 * order and settles a tie between equally cheap blocks by which of them it reached first, so the
 * order the links come out in decides those ties. They come out in the order the original table
 * gave them in: by bucket (the low four bits of the second id, then the low four bits of the first),
 * and within a bucket in the order they were first staged. On a map whose ids fit in 16 bits the
 * result is the same as the old packed 32-bit table, so routes do not change.
 */
class ZoneLinkStaging
{
	public:
		struct Link {
			int First;
			int Second;
			bool CrossBlock;
		};

		/// Stages a link. The first staging of a pair wins, so the flag is the one from the fill that reached it first.
		bool Add(int first, int second, bool crossblock)
		{
			if (!Seen.emplace(first, second).second) {
				return(false);
			}
			Buckets[Bucket_Of(first, second)].push_back(Link{first, second, crossblock});
			return(true);
		}

		void Clear(void)
		{
			Seen.clear();
			for (std::vector<Link> & bucket : Buckets) {
				bucket.clear();
			}
		}

		/// Calls the function for every staged link, in the order the route search expects them.
		template<typename Function>
		void For_Each(Function function) const
		{
			for (std::vector<Link> const & bucket : Buckets) {
				for (Link const & link : bucket) {
					function(link);
				}
			}
		}

		int Count(void) const {return(static_cast<int>(Seen.size()));}

		static int Bucket_Of(int first, int second) {return((second & 0xF) | ((first & 0xF) << 4));}

	private:
		std::vector<Link> Buckets[256];
		ZonePairSet Seen;
};


/*
 * The set of subzone links the route search has banned for one level. Only membership matters, and
 * a link is the same link whichever way round its ends are given.
 */
class ZoneEdgeBans
{
	public:
		void Clear(void) {Edges.clear();}
		int Count(void) const {return(static_cast<int>(Edges.size()));}

		bool Ban(int subzone1, int subzone2)
		{
			if (subzone1 == subzone2) {
				return(false);
			}
			return(Edges.insert(Ordered(subzone1, subzone2)).second);
		}

		bool Is_Banned(int subzone1, int subzone2) const {return(Edges.count(Ordered(subzone1, subzone2)) != 0);}

	private:
		static ZonePair Ordered(int a, int b) {return(a < b ? ZonePair(a, b) : ZonePair(b, a));}

		ZonePairSet Edges;
};
