#include "shelldraw.h"

#include <cmath>
#include <cstdio>

namespace {

bool Nearly_Equal(float a, float b, float eps = 1e-3f)
{
	return(std::fabs(a - b) <= eps);
}

int Check_Viewport(int width, int height, bool expect_x_bleed, bool expect_y_bleed)
{
	ShellGrid::ViewportType const vp = ShellGrid::Viewport(width, height);
	if (vp.FullScale <= 0.0f) {
		std::printf("FAIL: FullScale <= 0 for %dx%d\n", width, height);
		return(1);
	}
	if (vp.Stroke < 2.0f || vp.Stroke + 1e-4f < 1.0f / vp.FullScale) {
		std::printf("FAIL: invalid stroke %.3f for %dx%d (scale %.4f)\n", vp.Stroke, width, height, vp.FullScale);
		return(1);
	}
	if (expect_x_bleed && !(vp.Left < 0.0f && vp.Right > SHELL_DESIGN_WIDTH)) {
		std::printf("FAIL: expected horizontal bleed for %dx%d (L=%.1f R=%.1f)\n", width, height, vp.Left, vp.Right);
		return(1);
	}
	if (expect_y_bleed && !(vp.Top < 0.0f && vp.Bottom > SHELL_DESIGN_HEIGHT)) {
		std::printf("FAIL: expected vertical bleed for %dx%d (T=%.1f B=%.1f)\n", width, height, vp.Top, vp.Bottom);
		return(1);
	}

	std::vector<ShellGrid::SegmentType> const lines = ShellGrid::Lines(vp);
	if (lines.empty()) {
		std::printf("FAIL: no lines emitted for %dx%d\n", width, height);
		return(1);
	}

	bool saw_center_plus = false;
	bool saw_center_minus = false;
	for (ShellGrid::SegmentType const & s : lines) {
		float const dx = s.X2 - s.X1;
		float const dy = s.Y2 - s.Y1;
		if (dx == 0.0f || dy == 0.0f) {
			std::printf("FAIL: axis-aligned line in isometric grid for %dx%d\n", width, height);
			return(1);
		}
		float const slope = dy / dx;
		float const expected_slope = (s.Family > 0) ? 0.5f : -0.5f;
		if (!Nearly_Equal(slope, expected_slope, 1e-3f)) {
			std::printf("FAIL: slope %.4f != %.4f for %dx%d\n", slope, expected_slope, width, height);
			return(1);
		}
		if (s.Index == 0) {
			float const expected_u = (s.X1 - ShellGrid::ANCHOR_X) - (s.Family > 0 ? 2.0f : -2.0f) * (s.Y1 - ShellGrid::ANCHOR_Y);
			if (!Nearly_Equal(expected_u, 0.0f, 1e-2f)) {
				std::printf("FAIL: index 0 does not pass through center anchor for %dx%d\n", width, height);
				return(1);
			}
			if (s.Family > 0) saw_center_plus = true;
			else saw_center_minus = true;
		}
	}
	if (!saw_center_plus || !saw_center_minus) {
		std::printf("FAIL: missing center symmetry diagonal for %dx%d\n", width, height);
		return(1);
	}
	return(0);
}

} // namespace

int main(void)
{
	int failures = 0;
	if (!Nearly_Equal(ShellGrid::STEP, 160.0f) ||
		!Nearly_Equal(ShellGrid::ANCHOR_X, 1920.0f) ||
		!Nearly_Equal(ShellGrid::ANCHOR_Y, 1080.0f)) {
		std::printf("FAIL: unexpected step/anchor constants\n");
		return(1);
	}

	failures += Check_Viewport(3840, 2160, false, false);
	failures += Check_Viewport(1920, 1080, false, false);
	failures += Check_Viewport(1920, 1200, false, true);
	failures += Check_Viewport(3440, 1440, true, false);
	failures += Check_Viewport(640, 400, false, true);

	// Verify 2:1 dimetric 160x80 diamond dimensions between adjacent indices (k=0..1, m=0..1).
	float const left_x = ShellGrid::ANCHOR_X;
	float const right_x = ShellGrid::ANCHOR_X + ShellGrid::STEP;
	float const top_y = ShellGrid::ANCHOR_Y - ShellGrid::STEP * 0.25f;
	float const bot_y = ShellGrid::ANCHOR_Y + ShellGrid::STEP * 0.25f;
	if (!Nearly_Equal(right_x - left_x, 160.0f) || !Nearly_Equal(bot_y - top_y, 80.0f)) {
		std::printf("FAIL: diamond dimensions %.1fx%.1f != 160x80\n", right_x - left_x, bot_y - top_y);
		return(1);
	}

	// Verify smooth edge/vignette fade.
	int const vw = 1920;
	int const vh = 1080;
	float const v_center = ShellGrid::Vignette(vw * 0.5f, vh * 0.5f, (float)vw, (float)vh);
	float const v_mid_edge = ShellGrid::Vignette(vw * 0.12f, vh * 0.5f, (float)vw, (float)vh);
	float const v_left = ShellGrid::Vignette(0.0f, vh * 0.5f, (float)vw, (float)vh);
	float const v_top = ShellGrid::Vignette(vw * 0.5f, 0.0f, (float)vw, (float)vh);
	float const v_corner = ShellGrid::Vignette((float)(vw - 1), (float)(vh - 1), (float)vw, (float)vh);
	if (!Nearly_Equal(v_center, 1.0f, 1e-4f) ||
		!(v_center > v_mid_edge && v_mid_edge > v_left && v_left >= 0.0f && v_left < 0.05f) ||
		!(v_top >= 0.0f && v_top < 0.05f) ||
		!(v_corner >= 0.0f && v_corner < 0.01f)) {
		std::printf("FAIL: vignette attenuation c=%.3f mid=%.3f l=%.3f t=%.3f corner=%.3f\n",
			v_center, v_mid_edge, v_left, v_top, v_corner);
		return(1);
	}

	// Verify continuous scroll wrapping modulo period.
	float sx0 = -1.0f, sy0 = -1.0f;
	ShellGrid::Wrap_Scroll(0.0, sx0, sy0);
	if (!Nearly_Equal(sx0, 0.0f) || !Nearly_Equal(sy0, 0.0f)) {
		std::printf("FAIL: scroll at t=0 not zero\n");
		return(1);
	}
	for (int step = 0; step < 200; ++step) {
		double const t = step * 0.37;
		float sx = 0.0f, sy = 0.0f;
		ShellGrid::Wrap_Scroll(t, sx, sy);
		if (sx < 0.0f || sx >= ShellGrid::SCROLL_PERIOD_X || sy < 0.0f || sy >= ShellGrid::SCROLL_PERIOD_Y) {
			std::printf("FAIL: scroll wrap out of bounds (%.3f, %.3f) at t=%.2f\n", sx, sy, t);
			return(1);
		}
	}

	// Verify pixel rasterization determinism, vignette fade on rendered alpha, and period wrap.
	auto render_buf = [](int w, int h, float sx, float sy) {
		std::vector<uint32_t> alpha((size_t)w * h, 0);
		ShellGrid::Render_Grid(w, h, sx, sy, [&](int x, int y, uint32_t a) {
			alpha[(size_t)y * (size_t)w + (size_t)x] = a;
		});
		return(alpha);
	};
	int const rw = 640;
	int const rh = 360;
	std::vector<uint32_t> const p0a = render_buf(rw, rh, 0.0f, 0.0f);
	std::vector<uint32_t> const p0b = render_buf(rw, rh, 0.0f, 0.0f);
	std::vector<uint32_t> const px_wrap = render_buf(rw, rh, ShellGrid::SCROLL_PERIOD_X, 0.0f);
	std::vector<uint32_t> const py_wrap = render_buf(rw, rh, 0.0f, ShellGrid::SCROLL_PERIOD_Y);
	std::vector<uint32_t> const p_shift = render_buf(rw, rh, 27.5f, 13.25f);
	if (p0a != p0b || p0a != px_wrap || p0a != py_wrap || p0a == p_shift) {
		std::printf("FAIL: rendered grid determinism or periodic wrap failed\n");
		return(1);
	}

	uint32_t center_peak = 0;
	uint32_t edge_peak = 0;
	for (int y = 0; y < rh; ++y) {
		for (int x = 0; x < rw; ++x) {
			uint32_t const a = p0a[(size_t)y * rw + x];
			if (x >= rw / 3 && x <= (2 * rw) / 3 && y >= rh / 3 && y <= (2 * rh) / 3) {
				center_peak = std::max(center_peak, a);
			}
			if (x <= 4 || x >= rw - 5 || y <= 4 || y >= rh - 5) {
				edge_peak = std::max(edge_peak, a);
			}
		}
	}
	if (center_peak < 150u || edge_peak >= center_peak / 4u) {
		std::printf("FAIL: grid pixel vignette check center=%u edge=%u\n", center_peak, edge_peak);
		return(1);
	}

	return(failures == 0 ? 0 : 1);
}
