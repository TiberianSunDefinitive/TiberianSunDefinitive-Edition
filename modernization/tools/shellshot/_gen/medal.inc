unsigned Shell_Rank_Color(int rank)
{
	return(rank >= 0 && rank < SHELL_RANK_COUNT ? MedalFace[rank] : SHELL_MUTED);
}


void Shell_Draw_Medal(ShellCanvasClass & canvas, float cx, float cy, float r, int rank)
{
	bool const ranked = rank >= 0 && rank < SHELL_RANK_COUNT;

	if (!ranked) {
		float const thick = std::max(1.5f, r * 0.13f);
		float const tick[] = {cx - r * 0.38f, cy + r * 0.02f, cx - r * 0.10f, cy + r * 0.30f, cx + r * 0.40f, cy - r * 0.28f};
		canvas.Ellipse(cx, cy, r, r, SHELL_PANEL2);
		canvas.Ellipse_Outline(cx, cy, r - thick / 2.0f, r - thick / 2.0f, thick, SHELL_MUTED);
		canvas.Polyline(tick, 3, thick, SHELL_SOFT);
		return;
	}

	canvas.Ellipse(cx, cy, r, r, MedalFace[rank]);

	if (rank == SHELL_RANK_GOLD) {
		float star[20];
		for (int point = 0; point < 10; point++) {
			float const reach = (point % 2 == 0) ? r * 0.68f : r * 0.29f;
			float const angle = -PI / 2.0f + point * PI / 5.0f;
			star[point * 2] = cx + cosf(angle) * reach;
			star[point * 2 + 1] = cy + r * 0.04f + sinf(angle) * reach;
		}
		canvas.Polygon_Any(star, 10, MedalMark);
		return;
	}

	// One chevron for bronze, two for silver, each a solid band pointing up.
	int const bars = rank == SHELL_RANK_SILVER ? 2 : 1;
	float const half = r * 0.50f;
	float const rise = r * 0.36f;
	float const band = r * 0.24f;
	for (int bar = 0; bar < bars; bar++) {
		float const apex = cy - rise / 2.0f - band / 2.0f + (bars == 2 ? (bar == 0 ? -r * 0.21f : r * 0.21f) : 0.0f);
		float const chevron[] = {
			cx, apex,
			cx + half, apex + rise,
			cx + half, apex + rise + band,
			cx, apex + band,
			cx - half, apex + rise + band,
			cx - half, apex + rise,
		};
		canvas.Polygon_Any(chevron, 6, MedalMark);
	}
}


