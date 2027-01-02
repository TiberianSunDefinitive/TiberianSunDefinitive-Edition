/*
 * A map can put the same side against land, another bank or open water. Keep the wet side
 * back where the opposite picture is dry. Distance is perpendicular to the edge on screen.
 * Read the adjoining mask just inside its rim, even under the coarse steps of the diamond.
 */
void Sheet_Bank_Side(inout vec4 ground, vec2 base, vec2 cell, vec2 p, float level, vec2 side, float d)
{
	BRANCH
	if (d >= 4.5) {
		return;
	}
	vec2 beside = cell + side;
	vec4 info = Sheet_Cell(beside);
	if (abs(info.r - (1.0 + level * 32.0)) > 0.5 || info.a < 0.5 || abs(info.a - 2.0) < 0.5 || info.a > 3.5) {
		return;
	}
	float other = 0.0;
	BRANCH
	if (info.a > 2.5) {
		vec2 q = p - side + (side + side.yx * 0.6) * ((d + 0.4) / 21.46625);
		vec2 at = vec2(24.0 * (1.0 + q.x - q.y), 12.0 * (q.x + q.y));
		float rim = Sheet_Rim();
		other = Sheet_Tile_Texel(info.gb, clamp(at, vec2(rim, rim), vec2(48.0, 24.0) - rim)).r;
	}
	BRANCH
	if (other < ground.r || (info.a < 1.5 && ground.a < 1.0)) {
		// A fixed, irregular margin in map space. The same bend steers the visible bed and the water mark.
		vec2 v = cell + p;
		float a = dot(v, vec2(5.2, 7.9)) + sin(dot(v, vec2(12.1, -9.3)));
		float b = dot(v, vec2(-24.7, 18.3)) + sin(dot(v, vec2(31.2, 28.1)));
		float width = 2.35 + 0.84 * sin(a) + 0.52 * sin(b) + 0.24 * sin(2.7 * b - a);
		if (info.a < 1.5) {
			// The exposed gravel also ends inside the bank, even where the mask is completely dry.
			ground.a = mix(1.0, ground.a, smoothstep(0.15, 1.45, d / width));
		} else if (Sheet_Has(base)) {
			// A matched contour may run just inside this edge. Do not push it uphill a second time.
			vec2 here = p + (side + side.yx * 0.6) * ((d - 0.4) / 21.46625);
			vec2 at = vec2(24.0 * (1.0 + here.x - here.y), 12.0 * (here.x + here.y));
			float rim = Sheet_Rim();
			float lip = Sheet_Tile_Texel(base + vec2(0.0, 24.0), clamp(at, vec2(rim, rim), vec2(48.0, 24.0) - rim)).r;
			width = mix(0.76, width, smoothstep(0.04, 0.80, lip - other));
		}
		float bank = max(other, smoothstep(width - 0.85, width + 0.85, d));
		float cut = max(ground.r - bank, 0.0);
		ground.g = max(ground.g, (ground.r - other) * (1.0 - smoothstep(0.0, 2.0, abs(d - width))));
		ground.r -= cut;
	}
}


void Sheet_Bank(inout vec4 ground, vec2 base, vec2 cell, vec2 p, float level)
{
	if (Sheet_Cell(cell).a > 3.5) {
		// Engineered harbor dock, quay wall, pier, pontoon, breakwater, or concrete seawall:
		// keep its straight water edge intact and suppress rhythmic beach-lap foam pulsing (shore_bank_pre <= 0).
		ground.g = min(ground.g, 0.58);
		return;
	}
	vec2 d = min(p, 1.0 - p) * 21.46625;
	Sheet_Bank_Side(ground, base, cell, p, level, vec2(p.x < 0.5 ? -1.0 : 1.0, 0.0), d.x);
	Sheet_Bank_Side(ground, base, cell, p, level, vec2(0.0, p.y < 0.5 ? -1.0 : 1.0), d.y);
}
