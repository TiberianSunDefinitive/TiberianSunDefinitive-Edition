/*
 * How far the ground under a view pixel stands above the lowest level, in screen pixels, for what lies on the ground as a
 * soft layer (the weather's fog, the Tiberium haze). A slope's depth is that of flat ground at its foot over the whole cell,
 * so the raw height jumps a full level along its upper edges, and a layer shaped by it shows the diamonds. The mean over one
 * cell's diamond turns the jump into the slope it stands for. What is further off than a cliff is high is another thing (a
 * building, a tall tree) and has no say. Before including: GROUND_KEY(at), the depth key of a view pixel, and viewgrid.sh.
 * at counts map pixels from pixel centres; a key holds its whole map row.
 */
float Ground_Rise_At(vec2 at, float zero)
{
	return zero - GROUND_KEY(at) - floor(at.y + 0.5);
}

float Ground_Rise(vec2 at, float zero)
{
	float own = Ground_Rise_At(at, zero);
	// The diamond's corners first: on level ground they agree and nothing more is read.
	vec4 corner = abs(vec4(
		Ground_Rise_At(at + vec2(24.0, 0.0), zero), Ground_Rise_At(at - vec2(24.0, 0.0), zero),
		Ground_Rise_At(at + vec2(0.0, 12.0), zero), Ground_Rise_At(at - vec2(0.0, 12.0), zero)) - vec4_splat(own));
	if (max(max(corner.x, corner.y), max(corner.z, corner.w)) < 1.5) {
		return own;
	}
	// Sixteen taps, shifted a little from pixel to pixel so that their steps do not show.
	float n = fract(52.9829189 * fract(dot(Grid_Index(at), vec2(0.06711056, 0.00583715))));
	vec2 shift = vec2(n, fract(n * 4.0));
	// Between map pixels the grain would lie open, so there no two taps share a line along the cell's sides, where the height steps.
	bool skew = Grid_Density() > 1.5;
	float sum = 0.0;
	float weight = 0.0;
	LOOP for (int i = 0; i < 16; ++i) {
		vec2 t = vec2(mod(float(i), 4.0), floor(float(i) * 0.25));
		vec2 c = (t + (skew ? (t.yx + shift) * 0.25 : shift)) * 0.25 - 0.5;
		float r = Ground_Rise_At(Grid_Snap(at + vec2((c.x - c.y) * 24.0, (c.x + c.y) * 12.0), Grid_Density()), zero);
		float w = 1.0 - smoothstep(56.0, 84.0, abs(r - own));
		sum += r * w;
		weight += w;
	}
	return (weight > 0.5) ? sum / weight : own;
}
