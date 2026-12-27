/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Held structure look (garrisonlook.h): the flag pole's footing, and where the sandbags stand.

#include "garrisonlook.h"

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

enum { W = 40, H = 40 };

struct Frame
{
	std::vector<unsigned char> Pix = std::vector<unsigned char>(W * H, 0);

	void Fill(int x0, int y0, int x1, int y1)
	{
		for (int y = y0; y <= y1; y++) {
			for (int x = x0; x <= x1; x++) {
				Pix[y * W + x] = 1;
			}
		}
	}
};

}

int main()
{
	using namespace GarrisonLook;

	// A roof slab from row 20 down, with a one pixel spar standing on it up to row 5 in column 20.
	Frame roof;
	roof.Fill(5, 20, 34, 39);
	roof.Fill(20, 5, 20, 19);
	int offset = 99;
	int row = 99;
	Check(Flag_Column_Foot(roof.Pix.data(), W, H, 20) == 20, "a spar is passed over: the foot stands on the slab under it");
	Check(Flag_Column_Foot(roof.Pix.data(), W, H, 17) == 20 + FLAG_INSET, "on plain roof the foot is set into the slab");
	Check(Flag_Foot(roof.Pix.data(), W, H, 20, offset, row) && offset == 0 && row == 20, "the pole stands at the wanted column on the slab");
	Check(!Flag_Solid(roof.Pix.data(), W, H, 20, 5 + FLAG_INSET), "the spar's tip is no footing");

	// A higher block beside the wanted column takes the pole where it is wide enough; one outside the band does not.
	Frame step = roof;
	step.Fill(21, 12, 27, 19);
	Check(Flag_Foot(step.Pix.data(), W, H, 20, offset, row) && offset == 2 && row == 12 + FLAG_INSET, "the highest footing within the band wins");
	Frame far_block = roof;
	far_block.Fill(26, 12, 32, 19);
	Check(Flag_Foot(far_block.Pix.data(), W, H, 12, offset, row) && offset == 0 && row == 20 + FLAG_INSET, "a block outside the band is left alone");

	// Of two equal footings the nearer column wins; a hole or two in the block is allowed.
	Frame flat;
	flat.Fill(0, 10, 39, 39);
	Check(Flag_Foot(flat.Pix.data(), W, H, 20, offset, row) && offset == 0, "level roof: the wanted column itself");
	flat.Pix[(10 + FLAG_INSET + 1) * W + 21] = 0;
	flat.Pix[(10 + FLAG_INSET + 3) * W + 19] = 0;
	Check(Flag_Solid(flat.Pix.data(), W, H, 20, 10 + FLAG_INSET), "two holes in the footing are allowed");
	flat.Pix[(10 + FLAG_INSET + 4) * W + 20] = 0;
	Check(!Flag_Solid(flat.Pix.data(), W, H, 20, 10 + FLAG_INSET), "three are not");

	// Art only at the far left: the pole walks out to it. No art at all: no flag.
	Frame left;
	left.Fill(0, 30, 6, 39);
	Check(Flag_Foot(left.Pix.data(), W, H, 30, offset, row) && offset < -FLAG_BAND && row == 30 + FLAG_INSET, "no footing near the middle: the nearest one is used");
	Frame empty;
	Check(!Flag_Foot(empty.Pix.data(), W, H, 20, offset, row), "an empty frame flies no flag");
	Check(Flag_Column_Foot(roof.Pix.data(), W, H, -1) == -1 && Flag_Column_Foot(roof.Pix.data(), W, H, W) == -1, "columns outside the frame have no footing");

	// Sandbag feet: free ground, a wall over the foot, half a foot behind a wall edge.
	Frame wall;
	wall.Fill(10, 0, 39, 39);
	Check(!Bag_Foot_Hidden(empty.Pix.data(), W, H, 20, 20), "a foot on free ground shows");
	Check(Bag_Foot_Hidden(wall.Pix.data(), W, H, 25, 20), "a foot under the body is hidden");
	Check(!Bag_Foot_Hidden(wall.Pix.data(), W, H, 10, 20), "a foot half behind a wall edge shows");
	Check(Bag_Foot_Hidden(wall.Pix.data(), W, H, 11, 20), "one column more of wall hides it");
	Check(!Bag_Foot_Hidden(wall.Pix.data(), W, H, -30, 20) && !Bag_Foot_Hidden(wall.Pix.data(), W, H, 20, 60), "a foot outside the frame is free");

	// The runs behind the body: followed from both corners until the body hides a segment.
	std::vector<bool> const all_free = Back_Run_Shown({ false, false, false });
	Check(all_free[0] && all_free[1] && all_free[2], "a ruin that hides nothing shows the whole ring");
	std::vector<bool> const box = Back_Run_Shown({ false, true, true, true, false, false });
	Check(box[0] && !box[1] && !box[2] && !box[3] && box[4] && box[5], "the ends beside the body show, the middle is hidden");
	std::vector<bool> const gap = Back_Run_Shown({ false, true, false, true, false });
	Check(gap[0] && !gap[1] && !gap[2] && !gap[3] && gap[4], "a free segment between hidden ones stays hidden");
	std::vector<bool> const none = Back_Run_Shown({ true, true });
	Check(!none[0] && !none[1] && Back_Run_Shown({}).empty(), "all hidden, and no back segments at all");

	// Runs along the walls: free ground in front, a yard reaching out in front, a fence post beside the foot.
	Frame body;
	body.Fill(0, 0, 39, 15);
	Check(!Bag_Front_Blocked(body.Pix.data(), W, H, 20, 20), "a segment in front of a plain wall stands");
	Check(!Bag_Front_Blocked(body.Pix.data(), W, H, 20, 14), "the wall base two rows into the foot leaves the segment standing");
	Frame yard = body;
	yard.Fill(17, 16, 23, 30);
	Check(Bag_Front_Blocked(yard.Pix.data(), W, H, 20, 20), "a yard reaching out in front of the wall leaves a gap");
	Check(!Bag_Front_Blocked(yard.Pix.data(), W, H, 32, 20), "past the yard the run stands again");
	Frame post = body;
	post.Fill(25, 18, 27, 27);
	Check(!Bag_Front_Blocked(post.Pix.data(), W, H, 20, 18), "a thin post beside the foot leaves room");
	Frame fence = body;
	fence.Fill(23, 18, 28, 25);
	Check(Bag_Front_Blocked(fence.Pix.data(), W, H, 20, 18), "a fence under a quarter of the foot leaves a gap");

	// A ring of three segments along the walls and two behind the body: the gaps and the run ends.
	std::vector<RingBagStruct> const ring = { { false, 2, 8 }, { false, 2, 8 }, { false, 1, 8 }, { true, 8, 4 }, { true, 4, 2 } };
	std::vector<bool> shown;
	std::vector<int> frame;
	Ring_Look(ring, { false, false, false, false, false }, { false, false, false, false, false }, shown, frame);
	Check(shown[0] && shown[1] && shown[2] && shown[3] && shown[4], "no gap: the whole ring stands");
	Check(frame[0] == 10 && frame[1] == 10 && frame[2] == 9 && frame[3] == 12 && frame[4] == 6, "no gap: every segment joins both neighbours");
	Ring_Look(ring, { false, true, false, true, true }, { false, false, false, false, false }, shown, frame);
	Check(shown[0] && !shown[1] && shown[2], "a blocked segment along the walls is a gap");
	Check(frame[0] == 8 && frame[2] == 1, "the runs either side end at the gap");
	Check(shown[3] && shown[4] && frame[3] == 12, "blocked counts only along the walls, not behind the body");
	Ring_Look(ring, { false, false, false, false, false }, { false, false, false, true, false }, shown, frame);
	Check(shown[0] && shown[1] && shown[2] && !shown[3] && shown[4], "behind the body a hidden foot hides the segment");
	Check(frame[2] == 9 && frame[4] == 6, "a segment hidden behind the body keeps the joints toward it");
	Ring_Look({}, {}, {}, shown, frame);
	Check(shown.empty() && frame.empty(), "an empty ring draws nothing");

	// The front edges of a foundation, whose corners lie at (0, 0), (width, width / 2), (-height, height / 2) and at the sum of both, in steps of 24 pixels.
	for (int width = 1; width <= 6; width++) {
		for (int height = 1; height <= 6; height++) {
			FrontEdgesStruct const edges = Front_Edges(width, height);
			int const from_left = edges.X - edges.Left + height * 24;
			int const from_right = width * 24 - edges.X - edges.Right;
			Check(from_left == 12 && from_right == 12, "both edges end a little inside the foundation's outer corners");
			Check((width + height) * 12 - edges.Y == 6 && edges.X == (width - height) * 24, "and meet a little above its lower one");
		}
	}
	Check(Front_Edges(4, 2).Left == 84 && Front_Edges(4, 2).Right == 36, "a wide foundation has the long edge on the left");
	Check(Front_Edges(2, 4).Left == 36 && Front_Edges(2, 4).Right == 84, "and a deep one on the right");

	// Garrison art: the body frames, the mark frames, the ink and the depth.
	Check(Art_Body_Frame(true, false) == ART_BODY && Art_Body_Frame(true, true) == ART_BODY_DAMAGED, "fortified body frames select intact and damaged");
	Check(Art_Body_Frame(false, false) == ART_CLEAN && Art_Body_Frame(false, true) == ART_CLEAN_DAMAGED && ART_CLEAN_DAMAGED == ART_CLEAN_FRAMES - 1, "unfortified body frames select clean intact and damaged");
	Check(Art_Mark_Frame(BANNER_PLAIN, false, false) == -1 && Art_Mark_Frame(BANNER_PLAIN, true, true) == -1, "plain cloth has no mark frame");
	Check(Art_Mark_Frame(BANNER_GDI, false, false) == 2 && Art_Mark_Frame(BANNER_NOD, true, false) == 5, "the marks of the intact banner");
	Check(Art_Mark_Frame(BANNER_GDI, false, true) == 6 && Art_Mark_Frame(BANNER_NOD, true, true) == ART_FRAMES - 1, "the marks of the damaged banner");
	Check(!Art_White_Ink(255, 210, 48) && !Art_White_Ink(230, 32, 32) && Art_White_Ink(40, 80, 220) && Art_White_Ink(40, 40, 40), "black ink on gold and red, white on blue and dark cloth");
	{
		// The body: 4 x 4 at (-2,-4), bottom row -1. The drawing adds a column of bags to the left reaching down to row 2
		// and a pole over the body.
		unsigned char body_pix[16];
		std::fill(std::begin(body_pix), std::end(body_pix), (unsigned char)5);
		unsigned char art_pix[5 * 9] = {};
		for (int y = 0; y < 9; y++) {
			for (int x = 0; x < 5; x++) {
				int const px = x - 3;
				int const py = y - 6;
				bool const on_body = px >= -2 && py >= -4 && py <= -1;
				if (on_body || (px == -3 && py >= 0) || (px == 0 && py < -4)) art_pix[y * 5 + x] = 7;
			}
		}
		signed char stock[8 * 8];
		for (int k = 0; k < 64; k++) stock[k] = (signed char)k;
		ArtImageStruct const body_image = { body_pix, -2, -4, 4, 4 };
		ArtImageStruct const art_image = { art_pix, -3, -6, 5, 9 };
		std::vector<unsigned char> const z = Art_Depth(body_image, art_image, stock, 8, 8, 4, 6, -5, -8, 10, 12);
		auto const at = [&](int px, int py) { return(int((signed char)z[size_t(py + 8) * 10 + px + 5])); };
		Check(at(0, -1) == (5 * 8 + 4) - 3 && at(-2, -4) == (2 * 8 + 2) - 3, "the body keeps its depth: the byte allows for the lower bottom row");
		Check(at(0, -5) == at(0, -4) && at(0, -6) == at(0, -4), "what stands on the body shares the depth of the pixel under it");
		Check(at(-3, 2) == 0 && at(-3, 0) == 0, "an added column stands at its foot");
		Check(at(-4, 1) == 0 && at(2, -2) == at(1, -2), "a soft edge takes its neighbour's depth");
		std::vector<unsigned char> const plain = Art_Depth(body_image, art_image, nullptr, 0, 0, 0, 0, -5, -8, 10, 12);
		Check(int((signed char)plain[size_t(-1 + 8) * 10 + 5]) == -3, "no z-shape: the body keeps the depth of its own bottom row");
	}

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
