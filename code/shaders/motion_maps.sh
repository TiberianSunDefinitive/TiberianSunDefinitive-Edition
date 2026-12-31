/*
 * What moves in the tiles' pictures (motionmap.h), for fs_gputerrain.sc with TERRAIN_SHEETS. Below a picture on its page, at half the page's
 * density, lies its motion map, under its light map if it has one (growthlight.h): rg an arrow on the screen, 0 to 1 long, a how much of the place moves. The kind comes with the instance.
 *   u_motion[0]: where white water, liquid and creeks stand in their periods, the leaves' periods so far; [1] how far each runs in a period at
 *     an arrow of 1; [2] where the two breaths and the two swings stand; [3] the shift of a loose end, of a rim and of foam, the share of a
 *     breath that is drawn in; [4] white water: shade, foam, waves a pixel across, steps along; [5] liquid: shade, shine, waves a pixel, glow;
 *     [6] creek: glint, shade, waves, steps; [7] a rapid's foam, leaf squares a pixel, the share that has a leaf, the foam left round rocks;
 *     [8] how many periods slow noise sets places apart, its waves a pixel, the lag of a loose end, the surf's waves so far.
 */
uniform vec4 u_motion[9];

// Lat_Octave with its mean strength brought near 1.
float Motion_Noise(vec2 q)
{
	return Lat_Octave(q).x * 1.6;
}

// Between two texels a place is drawn to the nearer one, so a picture that has moved stays sharp.
vec2 Motion_Sharp(vec2 at)
{
	float d = SHEET_LOOK(12).w;
	vec2 s = at * d - 0.5;
	vec2 i = floor(s);
	return (i + clamp((s - i - 0.5) * ((d < 1.5) ? 8.0 : 2.0) + 0.5, vec2(0.0, 0.0), vec2(1.0, 1.0)) + 0.5) / d;
}

// The surf's clock at the map place q (cells): the waves that have reached the shore there so far.
float Surf_Clock(vec2 q)
{
	return u_motion[8].w + Lat_Octave(q * 0.045 + vec2(7.3, 2.9)).x * 0.42 + Lat_Octave(q * 0.13 + vec2(1.9, 12.1)).y * 0.14;
}

// Noise drawn out along dir at p (1x pixels): the part of the turning field that lies along dir changes fast across it and slowly along it.
float Motion_Streaks(vec2 p, vec2 dir, float waves, float along)
{
	float sum = 0.0;
	for (int i = 0; i < 4; ++i) {
		sum += dot(Lat_Octave((p + dir * ((float(i) - 1.5) * along)) * waves), dir);
	}
	return sum * 0.8;
}

// How far a body has swollen where its breath stands at t (motionmap.h Breath).
float Motion_Breath(float t)
{
	t = fract(t);
	float s = (t < u_motion[3].w) ? t / u_motion[3].w : (1.0 - t) / (1.0 - u_motion[3].w);
	return s * s * (3.0 - 2.0 * s);
}

// A leaf or a needle that drifts along dir at p (1x pixels), a its cover. turn: the period it lives in.
vec4 Motion_Leaf(vec2 p, vec2 dir, float turn)
{
	vec2 g = p * u_motion[7].y;
	vec2 i = floor(g);
	float h = Wc_Hash(i + vec2(turn * 3.7, turn * 1.3));
	if (h > u_motion[7].z) {
		return vec4(0.0, 0.0, 0.0, 0.0);
	}
	float h1 = Wc_Hash(i + vec2(turn * 2.1 + 5.3, 9.7));
	float h2 = Wc_Hash(i + vec2(3.1, turn * 1.9 + 7.9));
	vec2 r = (g - i - vec2(0.25 + 0.5 * h1, 0.25 + 0.5 * h2)) / u_motion[7].y;
	float spin = 6.2831853 * h1 + 1.5 * h2 * fract(u_motion[0].w);
	vec2 a = vec2(cos(spin), sin(spin) * 0.6);
	r = vec2(dot(r, a), dot(r, vec2(-a.y, a.x)));
	bool needle = h2 < 0.4;
	vec2 size = needle ? vec2(1.9, 0.42) : vec2(1.15, 0.75);
	float inside = 1.0 - smoothstep(0.75, 1.25, length(r / size));
	vec3 c = needle ? vec3(0.42, 0.24, 0.11) : mix(vec3(0.50, 0.42, 0.12), vec3(0.55, 0.22, 0.09), step(0.7, h2));
	return vec4(c * (0.8 + 0.4 * h1), inside);
}

/*
 * The texel at `at` (1x pixels) of the tile picture at `base` of the atlas, `size` large, as it looks now; rest: as it lies there. A picture of
 * a diamond is premultiplied, a raised one is not. has_map: a ground map lies below it, before the motion map. code: the kind of motion, 8 more for arrows to be read backwards. p: the pixel's place on the
 * map (1x pixels), q: the same in cells. lit: 1 when it has a light map. glow: how much of it is liquid that shines by itself. live: how its
 * light goes with it (growth_light.sh Growth_Light).
 */
vec4 Motion_Picture(vec2 base, vec2 at, vec2 size, vec4 rest, bool raised, bool has_map, float code, float lit, vec2 p, vec2 q, out float glow, inout vec4 live)
{
	glow = 0.0;
	vec2 rim = vec2_splat(Sheet_Rim());
	vec2 below = vec2(0.0, (has_map ? 2.0 * size.y : size.y) + lit * floor(0.5 * size.y + 0.5));
	vec4 m = Sheet_Tile_Texel(base + below, clamp(at * 0.5, rim, size * 0.5 - rim));
	float kind = mod(code, 8.0);
	BRANCH
	if (kind > 1.5 && kind < 2.5 && m.a < 0.25 && rest.g > 0.3 && rest.g > 1.3 * rest.b && rest.g > 1.15 * rest.r) {
		// The rim of a picture: the map covers it in part or not at all, but the liquid runs on in the next one.
		vec3 step_to = vec3(2.0 * rim, 0.0);
		glow = max(max(Sheet_Tile_Texel(base + below, clamp(at * 0.5 + step_to.xz, rim, size * 0.5 - rim)).a, Sheet_Tile_Texel(base + below, clamp(at * 0.5 - step_to.xz, rim, size * 0.5 - rim)).a),
			max(Sheet_Tile_Texel(base + below, clamp(at * 0.5 + step_to.zy, rim, size * 0.5 - rim)).a, Sheet_Tile_Texel(base + below, clamp(at * 0.5 - step_to.zy, rim, size * 0.5 - rim)).a));
	}
	glow = (kind > 1.5 && kind < 2.5) ? u_motion[5].w * min(max(glow, m.a) * 4.0, 1.0) : 0.0;
	if (m.a < 0.012) {
		return rest;
	}
	vec2 v = (m.rg * 255.0 - 128.0) * ((code > 7.5) ? -1.0 / 127.0 : 1.0 / 127.0);
	float len = length(v);
	vec2 dir = v / max(len, 0.001);
	float place = Motion_Noise(p * u_motion[8].y + vec2(3.7, 11.3));

	if (kind > 3.5) {
		// What lives, and foam: read once, at the place that lies here now.
		vec2 shift;
		float left = 1.0;
		if (kind < 4.5) {
			float t = 6.2831853 * (0.5 * place - u_motion[8].z * len);
			shift = vec2(-v.y, v.x) * (u_motion[3].x * (0.7 * sin(6.2831853 * u_motion[2].z + t) + 0.3 * sin(6.2831853 * u_motion[2].w + 1.7 * t)));
		} else if (kind < 5.5) {
			float t = 0.4 * place - 0.15 * len;
			float mixed = smoothstep(-0.5, 0.5, Motion_Noise(p * (1.0 / 90.0) + vec2(9.1, 4.3)));
			live.z = mix(Motion_Breath(u_motion[2].x + t), Motion_Breath(u_motion[2].y + t), mixed);
			shift = v * (u_motion[3].y * (1.35 * live.z - 0.35));
		} else {
			// Out quickly when a wave of the surf arrives, back slowly.
			float t = fract(Surf_Clock(q) - 0.03 * len);
			float out_now = smoothstep(0.0, 0.06, t) * (1.0 - smoothstep(0.10, 0.55, t));
			shift = v * (u_motion[3].z * (1.6 * out_now - 0.6));
			left = mix(1.0, mix(u_motion[7].w, 1.25, out_now), m.a);
		}
		live.xy = at - shift * m.a;
		vec4 moved = Sheet_Tile_Texel(base, clamp(Motion_Sharp(live.xy), rim, size - rim));
		return min(moved * left, vec4_splat(1.0));
	}

	// Running water: two places that wander along the arrow, half a period apart.
	float period = (kind < 1.5) ? u_motion[0].x : ((kind < 2.5) ? u_motion[0].y : u_motion[0].z);
	float reach = (kind < 1.5) ? u_motion[1].x : ((kind < 2.5) ? u_motion[1].y : u_motion[1].z);
	float f0 = fract(period + u_motion[8].x * place);
	float f1 = fract(f0 + 0.5);
	float w1 = abs(1.0 - 2.0 * f0);
	float even = 1.0 / sqrt(w1 * w1 + (1.0 - w1) * (1.0 - w1));		// Two noises laid into each other are weaker than one.
	vec2 s0 = v * ((f0 - 0.5) * reach);
	vec2 s1 = v * ((f1 - 0.5) * reach);

	if (kind > 2.5) {
		// A creek: its bed rests, the water over it runs.
		vec4 c = rest;
		float n = mix(Motion_Streaks(p - s0, dir, u_motion[6].z, u_motion[6].w), Motion_Streaks(p - s1 + vec2(57.0, 23.0), dir, u_motion[6].z, u_motion[6].w), w1) * even;
		float fast = smoothstep(0.5, 0.75, len);
		float glint = smoothstep(0.35, 0.95, n) * smoothstep(0.02, 0.2, len);
		c.rgb *= 1.0 - u_motion[6].y * m.a * smoothstep(0.1, 0.9, -n);
		c.rgb = mix(c.rgb, vec3(0.70, 0.78, 0.80) * c.a, u_motion[6].x * glint * m.a * (1.0 - fast));
		c.rgb = mix(c.rgb, vec3(0.84, 0.88, 0.87) * c.a, u_motion[7].x * fast * smoothstep(-0.05, 0.6, n) * m.a);
		BRANCH
		if (m.a > 0.6 && len > 0.05) {
			float t0 = u_motion[0].w + 0.5 * place;
			float t1 = t0 + 0.5;
			vec4 l0 = Motion_Leaf(p - v * ((fract(t0) - 0.5) * u_motion[1].w), dir, floor(t0));
			vec4 l1 = Motion_Leaf(p - v * ((fract(t1) - 0.5) * u_motion[1].w), dir, floor(t1) + 512.0);
			l0.a *= smoothstep(0.0, 0.2, 0.5 - abs(fract(t0) - 0.5));
			l1.a *= smoothstep(0.0, 0.2, 0.5 - abs(fract(t1) - 0.5));
			vec4 leaf = (l0.a > l1.a) ? l0 : l1;
			c.rgb = mix(c.rgb, leaf.rgb * c.a, leaf.a * smoothstep(0.6, 0.9, m.a));
		}
		return c;
	}

	// White water and liquid Tiberium: the picture itself runs. Where another picture's stone lies there, the place keeps its own.
	vec2 at0 = clamp(at - s0 * m.a, rim, size - rim);
	vec2 at1 = clamp(at - s1 * m.a, rim, size - rim);
	vec4 c0 = Sheet_Tile_Texel(base, clamp(Motion_Sharp(at0), rim, size - rim));
	vec4 c1 = Sheet_Tile_Texel(base, clamp(Motion_Sharp(at1), rim, size - rim));
	float there0 = Sheet_Tile_Texel(base + below, clamp(at0 * 0.5, rim, size * 0.5 - rim)).a;
	float there1 = Sheet_Tile_Texel(base + below, clamp(at1 * 0.5, rim, size * 0.5 - rim)).a;
	vec3 rgb0 = mix(rest.rgb, c0.rgb, there0);
	vec3 rgb1 = mix(rest.rgb, c1.rgb, there1);
	float blend_w = w1;
	if (kind < 1.5) {
		// Sharpen waterfall phase transitions with luminance-biased S-curve so foam streaks stay crisp instead of smearing.
		float l0 = dot(rgb0, vec3(0.299, 0.587, 0.114));
		float l1 = dot(rgb1, vec3(0.299, 0.587, 0.114));
		float bias = (l1 - l0) * 1.4 * w1 * (1.0 - w1);
		blend_w = smoothstep(0.18, 0.82, clamp(w1 + bias, 0.0, 1.0));
	}
	float a0 = mix(rest.a, c0.a, there0);
	float a1 = mix(rest.a, c1.a, there1);
	vec4 c = vec4(mix(rgb0, rgb1, blend_w), (raised && has_map) ? mix(a0, a1, blend_w) : rest.a);
	float cover = raised ? 1.0 : c.a;
	if (kind < 1.5) {
		float fall = smoothstep(0.25, 0.7, len);
		float n = mix(Motion_Streaks(p - s0, dir, u_motion[4].z, u_motion[4].w), Motion_Streaks(p - s1 + vec2(57.0, 23.0), dir, u_motion[4].z, u_motion[4].w), w1) * even;
		c.rgb *= 1.0 + u_motion[4].x * (0.35 + 0.65 * fall) * m.a * n;
		float light = dot(c.rgb, vec3(0.299, 0.587, 0.114)) / max(cover, 0.01);
		float foam = smoothstep(0.15, 1.0, n + 1.6 * (light - 0.32)) * fall * m.a;
		c.rgb = mix(c.rgb, vec3(0.82, 0.86, 0.83) * cover, u_motion[4].y * foam);
	} else {
		float n = mix(Motion_Noise((p - s0) * u_motion[5].z), Motion_Noise((p - s1) * u_motion[5].z + vec2(5.7, 2.3)), w1) * even;
		float slow = Motion_Noise(p * (u_motion[5].z * 0.6) + vec2(u_motion[0].w * 0.34375, 4.1 - u_motion[0].w * 0.21875));
		float boil = n * 0.7 + n * slow * 0.8;
		c.rgb *= 1.0 + u_motion[5].x * m.a * boil;
		c.rgb = mix(c.rgb, vec3(0.86, 1.0, 0.55) * cover, u_motion[5].y * m.a * smoothstep(0.75, 1.25, boil));
	}
	live.w = clamp((dot(c.rgb, vec3(0.299, 0.587, 0.114)) + 0.04) / (dot(rest.rgb, vec3(0.299, 0.587, 0.114)) + 0.04), 0.6, 1.5);
	return vec4(clamp(c.rgb, vec3(0.0, 0.0, 0.0), raised ? vec3(1.0, 1.0, 1.0) : vec3_splat(c.a)), c.a);
}
