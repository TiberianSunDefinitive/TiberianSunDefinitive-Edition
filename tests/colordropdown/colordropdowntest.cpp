#include "shellscreen.h"
#include "playercolors.h"

#include <cstdio>

namespace {

char const * Test_Color_Name(int c)
{
	return(PlayerColors::Is_Valid(c) ? PlayerColors::Table[c].Name : "Random");
}

unsigned Test_Color_Swatch(int c)
{
	if (!PlayerColors::Is_Valid(c)) return(0xFFFFFFFFu);
	auto const & col = PlayerColors::Table[c];
	return(((unsigned)col.Red << 16) | ((unsigned)col.Green << 8) | (unsigned)col.Blue);
}

} // namespace

int main(void)
{
	// 1. All options visible + taken color marking across Skirmish human, AI, and CnCNet schemes.
	{
		unsigned const taken = (1u << 1) | (1u << 5); // Red & Sky Blue held by others; Red happens to be current
		auto human_opts = ShellDropdown::Build_Color_Options(
			false, -1, 0, PlayerColors::COUNT, taken, 1, Test_Color_Name, Test_Color_Swatch);
		if ((int)human_opts.size() != PlayerColors::COUNT) {
			std::printf("FAIL: human option count %zu != %d\n", human_opts.size(), PlayerColors::COUNT);
			return(1);
		}
		if (human_opts[1].Disabled || !human_opts[5].Disabled || human_opts[0].Disabled) {
			std::printf("FAIL: human taken flags incorrect (self=%d other=%d free=%d)\n",
				human_opts[1].Disabled, human_opts[5].Disabled, human_opts[0].Disabled);
			return(1);
		}

		auto ai_opts = ShellDropdown::Build_Color_Options(
			true, -1, 0, PlayerColors::COUNT, (1u << 0), -1, Test_Color_Name, Test_Color_Swatch);
		if ((int)ai_opts.size() != PlayerColors::COUNT + 1 || ai_opts[0].Value != -1 || ai_opts[0].Disabled) {
			std::printf("FAIL: AI Random option incorrect\n");
			return(1);
		}
		if (!ai_opts[1].Disabled) {
			std::printf("FAIL: AI color 0 should be disabled when taken\n");
			return(1);
		}

		auto cnc_opts = ShellDropdown::Build_Color_Options(
			true, 0, 1, PlayerColors::COUNT, (1u << 2), 3, Test_Color_Name, Test_Color_Swatch);
		if ((int)cnc_opts.size() != PlayerColors::COUNT + 1 || cnc_opts[0].Value != 0 || cnc_opts[1].Value != 1 || cnc_opts[16].Value != 16) {
			std::printf("FAIL: CnCNet 1-based offset values wrong\n");
			return(1);
		}
		if (cnc_opts[3].Disabled) { // value 3 == current_value 3 (index 2 + offset 1)
			std::printf("FAIL: CnCNet current color must stay enabled\n");
			return(1);
		}
	}

	// 2. Standard 3840x2160 downward open shows ALL 17 options at once without scrollbar.
	{
		auto lp = ShellDropdown::Compute_Layout(1800.0f, 600.0f, 280.0f, 64.0f, 17, 0);
		if (lp.Upward || lp.VisibleRows != 17 || lp.HasScrollbar || lp.MaxScroll != 0) {
			std::printf("FAIL: top open should show all 17 rows downward (up=%d vis=%d sb=%d)\n",
				lp.Upward, lp.VisibleRows, lp.HasScrollbar);
			return(1);
		}
		if (lp.Y < 664.0f || lp.Y + lp.H > 2136.0f) {
			std::printf("FAIL: downward popup out of bounds (Y=%.1f H=%.1f)\n", lp.Y, lp.H);
			return(1);
		}
	}

	// 3. Bottom seat in 3840x2160 flips upward and STILL shows ALL 17 options cleanly!
	{
		auto lp = ShellDropdown::Compute_Layout(1800.0f, 1650.0f, 280.0f, 64.0f, 17, 0);
		if (!lp.Upward || lp.VisibleRows != 17 || lp.HasScrollbar) {
			std::printf("FAIL: bottom trigger should flip upward and show all 17 rows (up=%d vis=%d sb=%d)\n",
				lp.Upward, lp.VisibleRows, lp.HasScrollbar);
			return(1);
		}
		if (lp.Y < 24.0f || lp.Y + lp.H > 1650.0f) {
			std::printf("FAIL: upward popup bounds invalid (Y=%.1f H=%.1f)\n", lp.Y, lp.H);
			return(1);
		}
	}

	// 4. Tight viewport height clamps visible rows, enables scrollbar, clamps scroll, and ensures selected visible.
	{
		auto lp = ShellDropdown::Compute_Layout(3650.0f, 120.0f, 280.0f, 64.0f, 17, 999, 3840.0f, 600.0f);
		if (!lp.HasScrollbar || lp.VisibleRows >= 17 || lp.VisibleRows < 1 || lp.MaxScroll <= 0) {
			std::printf("FAIL: tight viewport did not enable scrollbar (vis=%d max=%d sb=%d)\n",
				lp.VisibleRows, lp.MaxScroll, lp.HasScrollbar);
			return(1);
		}
		if (lp.Scroll != lp.MaxScroll) {
			std::printf("FAIL: scroll 999 not clamped to MaxScroll %d (got %d)\n", lp.MaxScroll, lp.Scroll);
			return(1);
		}
		if (lp.X + lp.W > 3840.0f - 24.0f + 1e-3f || lp.Y < 24.0f || lp.Y + lp.H > 600.0f - 24.0f + 1e-3f) {
			std::printf("FAIL: horizontal/vertical viewport clamp violated (X=%.1f W=%.1f Y=%.1f H=%.1f)\n",
				lp.X, lp.W, lp.Y, lp.H);
			return(1);
		}
		if (ShellDropdown::Clamp_Scroll(-5, 17, lp.VisibleRows) != 0) {
			std::printf("FAIL: negative scroll not clamped to 0\n");
			return(1);
		}
		int const vis_scroll = ShellDropdown::Scroll_To_Ensure_Visible(0, 16, 17, lp.VisibleRows);
		if (!(16 >= vis_scroll && 16 < vis_scroll + lp.VisibleRows)) {
			std::printf("FAIL: selected item 16 not visible at scroll=%d (vis=%d)\n", vis_scroll, lp.VisibleRows);
			return(1);
		}
	}

	return(0);
}
