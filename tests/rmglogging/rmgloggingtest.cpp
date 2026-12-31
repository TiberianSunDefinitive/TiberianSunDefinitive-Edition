/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pure integer rules and way proof for logged forests and slash piles (rmglogging.h).

#include "rmglogging.h"

#include <cstdio>
#include <vector>

using namespace RMGLogging;

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

static Board Make_Wood_Board(int n, uint32_t seed, RMGSymmetry::Mode mode, bool with_road, bool with_sawmill, bool with_tib)
{
	Board b;
	b.Reset(n, n);
	Stream rng(seed ^ 0x13579BDFu);
	int const sum = n - 1;
	int const copies = RMGSymmetry::Copy_Count(mode);

	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			uint8_t flags = CELL_VALID;
			if (x >= 2 && y >= 2 && x < n - 2 && y < n - 2) {
				flags |= CELL_WOOD;
				if (rng(100u) < 30u) {
					flags |= CELL_TREE;
				}
			}
			b.Flags[b.Index(x, y)] = flags;
			b.Heights[b.Index(x, y)] = 2;
		}
	}

	if (with_road) {
		int const road_y = n / 2;
		for (int x = 2; x < n - 2; ++x) {
			for (int dy = 0; dy < 2; ++dy) {
				std::size_t const idx = b.Index(x, road_y + dy);
				b.Flags[idx] |= CELL_ROAD;
				b.Flags[idx] &= static_cast<uint8_t>(~CELL_TREE);
			}
		}
	}

	// Symmetrize flags across copies.
	if (copies > 1) {
		std::vector<uint8_t> sym_flags = b.Flags;
		for (int y = 0; y < n; ++y) {
			for (int x = 0; x < n; ++x) {
				uint8_t road = (b.Flags[b.Index(x, y)] & CELL_ROAD) != 0u ? CELL_ROAD : 0u;
				uint8_t wood = (b.Flags[b.Index(x, y)] & CELL_WOOD) != 0u ? CELL_WOOD : 0u;
				uint8_t tree = (b.Flags[b.Index(x, y)] & CELL_TREE) != 0u ? CELL_TREE : 0u;
				for (int c = 1; c < copies; ++c) {
					RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell({x, y}, sum, mode, c);
					uint8_t const tf = b.Flags[b.Index(tp.X, tp.Y)];
					road |= (tf & CELL_ROAD);
					wood |= (tf & CELL_WOOD);
					tree |= (tf & CELL_TREE);
				}
				sym_flags[b.Index(x, y)] = static_cast<uint8_t>(CELL_VALID | wood | road | (road != 0u ? 0u : tree));
			}
		}
		b.Flags.swap(sym_flags);
	}

	Point const start0 = {6, 6};
	for (int c = 0; c < copies; ++c) {
		RMGSymmetry::Point const s = RMGSymmetry::Transform_Cell({start0.X, start0.Y}, sum, mode, c);
		b.Starts.push_back({s.X, s.Y});
		for (int dy = -3; dy <= 3; ++dy) {
			for (int dx = -3; dx <= 3; ++dx) {
				if (b.In_Bounds(s.X + dx, s.Y + dy)) {
					b.Flags[b.Index(s.X + dx, s.Y + dy)] &= static_cast<uint8_t>(~CELL_TREE);
				}
			}
		}
	}
	if (copies == 1) {
		b.Starts.push_back({n - 7, n - 7});
	}

	if (with_sawmill) {
		Point const m = {n / 2, n / 2 + 2};
		b.Sawmills.push_back(m);
		b.Flags[b.Index(m.X, m.Y)] |= CELL_FIRM;
		b.Flags[b.Index(m.X, m.Y)] &= static_cast<uint8_t>(~CELL_TREE);
	}

	if (with_tib) {
		Point const t0 = {n / 2 + 8, n / 2 - 14};
		for (int c = 0; c < copies; ++c) {
			RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell({t0.X, t0.Y}, sum, mode, c);
			b.Tiberium.push_back({tp.X, tp.Y});
			b.Flags[b.Index(tp.X, tp.Y)] |= static_cast<uint8_t>(CELL_TIB | CELL_FIRM);
			b.Flags[b.Index(tp.X, tp.Y)] &= static_cast<uint8_t>(~CELL_TREE);
		}
	}
	return(b);
}

static bool Is_Machine(PieceId id)
{
	return(id == PieceId::PYARD01 || id == PieceId::PNWCAR07 || id == PieceId::PNWCAR16 || id == PieceId::PNWCAR17);
}

int main(void)
{
	// 1. Stream determinism and non-zero seed handling.
	{
		Stream a(12345u);
		Stream b(12345u);
		Stream zero(STREAM_KEY);
		bool same = true;
		for (int i = 0; i < 64; ++i) {
			same = same && (a(1000u) == b(1000u));
		}
		Check(same && zero.State == 1u && zero(1u) == 0u, "stream is deterministic and guards zero XOR state");
	}

	// 2. Cut_Shape covers floor, straight edges, outer corners and inner corners.
	{
		auto const rect = [](int x, int y) { return(x >= 10 && x < 20 && y >= 10 && y < 18); };
		Check(Cut_Shape(rect, 14, 14) == CUT_FLOOR
			&& Cut_Shape(rect, 14, 10) == CUT_EDGE_SW
			&& Cut_Shape(rect, 19, 14) == CUT_EDGE_NW
			&& Cut_Shape(rect, 14, 17) == CUT_EDGE_NE
			&& Cut_Shape(rect, 10, 14) == CUT_EDGE_ES
			&& Cut_Shape(rect, 10, 10) == CUT_OUTER_S
			&& Cut_Shape(rect, 19, 10) == CUT_OUTER_W
			&& Cut_Shape(rect, 19, 17) == CUT_OUTER_N
			&& Cut_Shape(rect, 10, 17) == CUT_OUTER_E
			&& Cut_Shape(rect, 9, 9) == -1,
			"Cut_Shape maps rectangle interior, edges, and outer corners");

		auto const lshape = [](int x, int y) { return((x >= 0 && x < 4 && y >= 0 && y < 4) && !(x == 0 && y == 0)); };
		Check(Cut_Shape(lshape, 1, 1) == CUT_INNER_ESW, "Cut_Shape maps inner corner ESW");
	}

	// 3. Turned_Rut preserves felled offset and transforms directions for Rot180 / FourWay.
	{
		bool ok = true;
		for (int base : {0, RUT_FELLED_OFFSET}) {
			ok = ok && Turned_Rut(base + RUT_X, RMGSymmetry::Mode::Rot180, 1) == base + RUT_X
				&& Turned_Rut(base + RUT_END_XA, RMGSymmetry::Mode::Rot180, 1) == base + RUT_END_XB
				&& Turned_Rut(base + RUT_END_YA, RMGSymmetry::Mode::Rot180, 1) == base + RUT_END_YB
				&& Turned_Rut(base + RUT_BEND_N, RMGSymmetry::Mode::Rot180, 1) == base + RUT_BEND_S
				&& Turned_Rut(base + RUT_X, RMGSymmetry::Mode::FourWay, 2) == base + RUT_Y
				&& Turned_Rut(base + RUT_Y, RMGSymmetry::Mode::FourWay, 2) == base + RUT_X
				&& Turned_Rut(base + RUT_BEND_E, RMGSymmetry::Mode::FourWay, 2) == base + RUT_BEND_W
				&& Turned_Rut(base + RUT_END_XA, RMGSymmetry::Mode::FourWay, 2) == base + RUT_END_YA
				&& Turned_Rut(base + RUT_END_XB, RMGSymmetry::Mode::FourWay, 2) == base + RUT_END_YB
				&& Turned_Rut(base + RUT_END_XA, RMGSymmetry::Mode::FourWay, 3) == base + RUT_END_YB;
		}
		Check(ok && Sister_Of(PieceId::PSEED01) == PieceId::PSEED02 && Sister_Of(PieceId::PDECK01) == PieceId::PDECK02
			&& Turned_Piece(PieceId::PSEED01, RMGSymmetry::Mode::FourWay, 2) == PieceId::PSEED02
			&& Turned_Piece(PieceId::PDECK01, RMGSymmetry::Mode::FourWay, 3) == PieceId::PDECK02,
			"Turned_Rut and Turned_Piece transform axes and sisters across symmetry copies");
	}

	// 4. Way proof catches a deliberate wall across the map.
	{
		Board empty;
		empty.Reset(20, 20);
		std::vector<uint8_t> before(400u, 0u);
		std::vector<uint8_t> after = before;
		for (int x = 0; x < 20; ++x) after[empty.Index(x, 10)] = 1u;
		unsigned const faults = Prove_Group(empty, before, after, {}, RMGSymmetry::Mode::None, 19, false);
		Check((faults & FAULT_A) != 0u, "Prove_Group detects a deliberate wall splitting a two-cell way");
	}

	// 5. Missing required terrain type skips cleanly.
	{
		Board b = Make_Wood_Board(72, 101u, RMGSymmetry::Mode::None, true, true, true);
		Availability missing = Availability::All_Required();
		missing.Present[static_cast<std::size_t>(PieceId::PSLSH01)] = false;
		PlanReport const r = Plan_Map(b, 55u, RMGSymmetry::Mode::None, 71, missing);
		Check(r.PatchesLaid == 0, "missing required piece skips generation cleanly");
	}

	// 6. Anchor preference: sawmill, then dirt road, then forest edge; determinism verified.
	{
		Availability const avail = Availability::All_Required(false, false);

		Board mill_b = Make_Wood_Board(72, 202u, RMGSymmetry::Mode::None, true, true, true);
		Board mill_copy = mill_b;
		PlanReport const r1 = Plan_Map(mill_b, 777u, RMGSymmetry::Mode::None, 71, avail, true);
		PlanReport const r2 = Plan_Map(mill_copy, 777u, RMGSymmetry::Mode::None, 71, avail, true);
		bool same = r1.PatchesLaid == r2.PatchesLaid && r1.Patches.size() == r2.Patches.size();
		if (same && !r1.Patches.empty()) {
			same = r1.Patches[0].X0 == r2.Patches[0].X0 && r1.Patches[0].Y0 == r2.Patches[0].Y0
				&& r1.Patches[0].Objects.size() == r2.Patches[0].Objects.size();
		}
		Check(r1.PatchesLaid == 1 && r1.SawmillPatches == 1 && same, "sawmill anchor is preferred and deterministic");

		Board road_b = Make_Wood_Board(72, 303u, RMGSymmetry::Mode::None, true, false, false);
		PlanReport const rr = Plan_Map(road_b, 888u, RMGSymmetry::Mode::None, 71, avail, true);
		Check(rr.PatchesLaid == 1 && rr.RoadPatches == 1 && !rr.Patches[0].Ruts.empty(), "dirt road anchor is chosen when no sawmill exists");

		Board edge_b = Make_Wood_Board(72, 404u, RMGSymmetry::Mode::None, false, false, false);
		for (int y = 0; y < 20; ++y) {
			for (int x = 0; x < 72; ++x) {
				edge_b.Flags[edge_b.Index(x, y)] &= static_cast<uint8_t>(~(CELL_WOOD | CELL_TREE));
			}
		}
		PlanReport const re = Plan_Map(edge_b, 999u, RMGSymmetry::Mode::None, 71, avail, true);
		bool ruts_inside = !re.Patches.empty();
		if (ruts_inside) {
			Patch const & p = re.Patches[0];
			for (Point const & rp : p.Ruts) {
				if (rp.X < p.X0 || rp.X >= p.X0 + p.W || rp.Y < p.Y0 || rp.Y >= p.Y0 + p.H) {
					ruts_inside = false;
				}
			}
		}
		Check(re.PatchesLaid == 1 && re.EdgePatches == 1 && ruts_inside, "forest edge anchor keeps ruts inside the felled patch");
	}

	// 7. Symmetric maps: 2-way and 4-way omit machines, swap PDECK01/PDECK02 only when available, and match copies.
	{
		Availability const no_deck02 = Availability::All_Required(false, false);
		Availability const with_deck02 = Availability::All_Required(true, false);

		Board b2 = Make_Wood_Board(104, 505u, RMGSymmetry::Mode::Rot180, true, false, true);
		PlanReport const r2 = Plan_Map(b2, 1234u, RMGSymmetry::Mode::Rot180, 103, no_deck02, true);
		bool no_machines_2 = r2.GroupsLaid == 1 && r2.PatchesLaid == 2;
		for (Patch const & p : r2.Patches) {
			for (ObjectPut const & obj : p.Objects) {
				if (Is_Machine(obj.Id)) no_machines_2 = false;
			}
		}
		Check(no_machines_2, "Rot180 maps place both copies without machines");

		Board b4_no = Make_Wood_Board(104, 606u, RMGSymmetry::Mode::FourWay, true, false, true);
		PlanReport const r4_no = Plan_Map(b4_no, 2345u, RMGSymmetry::Mode::FourWay, 103, no_deck02, true);
		bool ok_4_no = r4_no.GroupsLaid == 1 && r4_no.PatchesLaid == 4;
		for (Patch const & p : r4_no.Patches) {
			for (ObjectPut const & obj : p.Objects) {
				if (Is_Machine(obj.Id) || obj.Id == PieceId::PDECK01 || obj.Id == PieceId::PDECK02) {
					ok_4_no = false;
				}
			}
		}
		Check(ok_4_no, "FourWay maps omit machines and PDECK01 when PDECK02 is unavailable");

		Board b4_yes = Make_Wood_Board(104, 606u, RMGSymmetry::Mode::FourWay, true, false, true);
		PlanReport const r4_yes = Plan_Map(b4_yes, 2345u, RMGSymmetry::Mode::FourWay, 103, with_deck02, true);
		bool ok_4_yes = r4_yes.GroupsLaid == 1 && r4_yes.PatchesLaid == 4;
		bool saw_deck01 = false;
		bool saw_deck02 = false;
		for (std::size_t i = 0; i < r4_yes.Patches.size(); ++i) {
			for (ObjectPut const & obj : r4_yes.Patches[i].Objects) {
				if (Is_Machine(obj.Id)) ok_4_yes = false;
				if (i < 2 && obj.Id == PieceId::PDECK01) saw_deck01 = true;
				if (i >= 2 && obj.Id == PieceId::PDECK02) saw_deck02 = true;
			}
		}
		Check(ok_4_yes && saw_deck01 && saw_deck02, "FourWay maps swap PDECK01 to PDECK02 when PDECK02 is loaded");
	}

	// 8. Older patches appear across seeds with seedling rows, and multi-patch maps never violate distance guards.
	{
		Availability const avail = Availability::All_Required(false, false);
		int older = 0;
		int seedlings = 0;
		int total_laid = 0;
		bool multi_ok = true;
		for (uint32_t s = 1; s <= 12; ++s) {
			Board b = Make_Wood_Board(96, 900u + s, RMGSymmetry::Mode::None, true, true, true);
			std::vector<Point> const starts = b.Starts;
			std::vector<Point> const tib = b.Tiberium;
			PlanReport const r = Plan_Map(b, s * 77u + 5u, RMGSymmetry::Mode::None, 95, avail, false);
			if (r.PatchesLaid == 0) continue;
			total_laid += r.PatchesLaid;
			older += r.OlderPatches;
			seedlings += r.SeedlingObjects;
			for (Patch const & p : r.Patches) {
				for (Point const & c : p.Felled) {
					for (Point const & st : starts) {
						if (std::max(std::abs(c.X - st.X), std::abs(c.Y - st.Y)) < FROM_START) multi_ok = false;
					}
					for (Point const & tb : tib) {
						if (std::max(std::abs(c.X - tb.X), std::abs(c.Y - tb.Y)) < FROM_TIBERIUM) multi_ok = false;
					}
				}
			}
		}
		Check(total_laid >= 12 && older > 0 && seedlings > 0 && multi_ok,
			"multi-patch sweep lays older seedling rows and keeps start/Tiberium distances");
	}

	// 9. Existing trees replaced by any object (including PEDGE) appear in ClearCells; no overlapping object footprints.
	{
		Availability const avail = Availability::All_Required(false, false);
		Board b = Make_Wood_Board(72, 1234u, RMGSymmetry::Mode::None, true, true, true);
		Board const orig = b;
		PlanReport const r = Plan_Map(b, 4321u, RMGSymmetry::Mode::None, 71, avail, true);
		bool clear_ok = r.PatchesLaid == 1;
		if (clear_ok) {
			Patch const & p = r.Patches[0];
			std::vector<uint8_t> cleared(static_cast<std::size_t>(orig.Width * orig.Height), 0u);
			for (Point const & c : p.ClearCells) {
				if ((orig.Flag_At(c.X, c.Y) & (CELL_FIRM | CELL_TIB)) != 0u) {
					clear_ok = false;
				}
				cleared[orig.Index(c.X, c.Y)] = 1u;
			}
			std::vector<uint8_t> occupied(static_cast<std::size_t>(orig.Width * orig.Height), 0u);
			for (ObjectPut const & obj : p.Objects) {
				for (int j = 0; j < obj.Height; ++j) {
					for (int i = 0; i < obj.Width; ++i) {
						std::size_t const idx = orig.Index(obj.X + i, obj.Y + j);
						if (occupied[idx] != 0u || (orig.Flag_At(obj.X + i, obj.Y + j) & CELL_ROAD) != 0u) {
							clear_ok = false;
						}
						occupied[idx] = 1u;
						if ((orig.Flag_At(obj.X + i, obj.Y + j) & CELL_TREE) != 0u && cleared[idx] == 0u) {
							clear_ok = false;
						}
					}
				}
			}
		}
		Check(clear_ok, "existing trees under objects are queued in ClearCells without overlap or roads");
	}

	// 10. Sparse 420x420 board with a single valid wooded pocket inside a 48x48 region still places deterministically.
	{
		Board b;
		b.Reset(420, 420);
		for (int y = 176; y < 224; ++y) {
			for (int x = 196; x < 244; ++x) {
				uint8_t flags = CELL_VALID;
				// Keep open meadow around the 18x16 woodlot so PEDGE trees never trap corner pockets against the region edge.
				if (x >= 211 && x < 229 && y >= 192 && y < 208) {
					flags |= CELL_WOOD;
					if (((x + y) % 3) == 0) {
						flags |= CELL_TREE;
					}
				}
				b.Flags[b.Index(x, y)] = flags;
				b.Heights[b.Index(x, y)] = 2;
			}
		}
		b.Starts.push_back({10, 10});
		b.Starts.push_back({410, 410});
		Availability const avail = Availability::All_Required(false, false);
		Board copy = b;
		PlanReport const r1 = Plan_Map(b, 2026u, RMGSymmetry::Mode::None, 419, avail, false);
		PlanReport const r2 = Plan_Map(copy, 2026u, RMGSymmetry::Mode::None, 419, avail, false);
		bool const same = r1.PatchesLaid == r2.PatchesLaid && r1.Patches.size() == r2.Patches.size()
			&& !r1.Patches.empty()
			&& r1.Patches[0].X0 == r2.Patches[0].X0 && r1.Patches[0].Y0 == r2.Patches[0].Y0
			&& r1.Patches[0].W == r2.Patches[0].W && r1.Patches[0].H == r2.Patches[0].H;
		Check(r1.PatchesLaid >= 1 && same, "sparse 420x420 board finds single valid wooded pocket deterministically");
	}

	// 11. A wood whose only level ground has rocks beside it, near to a start: nothing at a first look, a clearing at a later one.
	{
		auto make = [](int start_x) {
			Board b;
			b.Reset(90, 90);
			for (int y = 10; y < 80; ++y) {
				for (int x = 10; x < 80; ++x) {
					bool const is_wood = x >= 36 && x < 54 && y >= 36 && y < 52;
					b.Flags[b.Index(x, y)] = static_cast<uint8_t>(CELL_VALID | (is_wood ? CELL_WOOD : 0u) | (is_wood && (x + y) % 3 == 0 ? CELL_TREE : 0u));
					b.Heights[b.Index(x, y)] = 2;
				}
			}
			for (int y = 11; y < 80; y += 11) {
				for (int x = 13; x < 80; x += 12) {
					b.Flags[b.Index(x, y)] = CELL_VALID | CELL_FIRM;
				}
			}
			b.Starts.push_back({start_x, 44});
			return(b);
		};
		Availability const avail = Availability::All_Required(false, false);
		int laid = 0;
		int looks = 0;
		int nearest = 1000;
		for (uint32_t seed = 1; seed <= 12; ++seed) {
			Board b = make(19);
			std::vector<uint8_t> const before = b.Flags;
			PlanReport const r = Plan_Map(b, seed * 77u, RMGSymmetry::Mode::None, 89, avail, false);
			laid += r.PatchesLaid > 0 ? 1 : 0;
			looks = std::max(looks, r.Looks);
			for (Patch const & p : r.Patches) {
				nearest = std::min(nearest, p.X0 - 19);
				for (Point const & c : p.All) {
					if ((before[b.Index(c.X, c.Y)] & CELL_FIRM) != 0u) nearest = -1;
				}
			}
		}
		Check(laid == 12 && looks >= 2 && nearest >= LEAST_FROM_START, "a wood among rocks gets its clearing at a later look, off the rocks and off the start");
		Board first = make(19);
		Check(Plan_Map(first, 77u, RMGSymmetry::Mode::None, 89, avail, true).PatchesLaid == 0, "and has none where only the first look counts");
	}

	std::printf("%s\n", Failures == 0 ? "rmglogging: all checks passed" : "rmglogging: FAILURES");
	return(Failures == 0 ? 0 : 1);
}
