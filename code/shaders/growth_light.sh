/*
 * The light changed growth gives by itself at night (growthlight.h), for fs_gputerrain.sc with TERRAIN_SHEETS. The light map of a picture lies
 * below it on its page, at half the page's density.
 *   u_growth[0]: how much of the light shows, the pulse at rest, what a breath adds, the light of a full texel; [1] the sea's colour in the
 *     bloom, w how much of its light shows; [2] far from it, w the points' clock; [3] the light of the foam, of the points, the share of both
 *     without a bloom, how many squares have a point.
 */
uniform vec4 u_growth[4];

// The light map's own texel, linear. has_map: a ground map lies between it and the picture. live: xy the place read, z where its breath stands (below 0: none), w the strength of what runs there.
// lamps: 1 when the map holds the light of lamps too. Those burn steadily, and only their light has as much red as green.
vec3 Growth_Light(vec2 base, vec2 size, bool has_map, vec4 live, vec2 p, float lamps)
{
	vec2 rim = vec2_splat(Sheet_Rim());
	vec4 m = Sheet_Tile_Texel(base + vec2(0.0, has_map ? 2.0 * size.y : size.y), clamp(live.xy * 0.5, rim, size * 0.5 - rim));
	if (m.a < 0.004) {
		return vec3(0.0, 0.0, 0.0);
	}
	float wave = live.z;
	if (wave < 0.0) {
		vec2 n = Lat_Octave(p * (1.0 / 210.0) + vec2(6.1, 2.7));
		vec2 s = sin((u_motion[2].xy + n * 1.3) * 6.2831853);
		wave = 0.5 + 0.5 * mix(s.x, s.y, clamp(0.5 + n.x * 1.5, 0.0, 1.0));
	}
	wave = mix(wave, 0.49, lamps * smoothstep(0.92, 0.98, m.r / max(m.g, 0.004)));
	return m.rgb * m.rgb * (u_growth[0].w * m.a * m.a * live.w * (u_growth[0].y + u_growth[0].z * wave));
}

// The pool of light c ends softly at the edges and corners its map does not cross (growthlight.h Edge); what shines there stays. at: the place in
// the cell, 0..1. The share runs from the middle of the cell to the middles of its edges and to its corners, the same from both sides of an edge.
vec3 Growth_Fade(vec3 c, float ends, vec2 at)
{
	vec4 edge = 1.0 - mod(floor(vec4(ends, ends * 0.5, ends * 0.25, ends * 0.125)), 2.0);
	vec4 corner = 1.0 - mod(floor(vec4(ends * 0.0625, ends * 0.03125, ends * 0.015625, ends * 0.0078125)), 2.0);
	vec2 s = smoothstep(vec2(0.0, 0.0), vec2(1.0, 1.0), abs(at * 2.0 - 1.0));
	float x = (at.x < 0.5) ? edge.x : edge.y;
	float y = (at.y < 0.5) ? edge.z : edge.w;
	float d = x * y * ((at.y < 0.5) ? ((at.x < 0.5) ? corner.x : corner.y) : ((at.x < 0.5) ? corner.z : corner.w));
	float share = mix(mix(1.0, x, s.x), mix(y, d, s.x), s.y);
	return c * mix(share, 1.0, smoothstep(0.35, 1.2, max(c.r, max(c.g, c.b))));
}

// The light of water that breaks at the map place p (1x pixels). foam: how much of it is foam, bloom: how much of it is algae.
vec3 Growth_Sea(vec2 p, float foam, float bloom)
{
	vec2 g = p * vec2(0.3846154, 0.5);
	vec2 i = floor(g);
	float turn = u_growth[2].w + Wc_Hash(i + vec2(3.1, 17.7));
	float slot = floor(turn);
	float age = turn - slot;
	float h = Wc_Hash(i + vec2(mod(slot, 61.0) * 7.3, mod(slot, 53.0) * 3.9));
	vec2 at = vec2(0.3, 0.3) + 0.4 * vec2(Wc_Hash(i + vec2(slot * 0.37, 5.3)), Wc_Hash(i + vec2(9.1, slot * 0.53)));
	vec2 off = (g - i - at) / vec2(0.3846154, 0.5);
	float dot_near = exp(-dot(off, off) * 2.6);
	float flash = step(h, u_growth[3].w) * smoothstep(0.0, 0.08, age) * (1.0 - age) * (1.0 - age);
	float strong = mix(u_growth[3].z, 1.0, bloom);
	vec3 c = mix(u_growth[2].xyz, u_growth[1].xyz, bloom);
	return c * c * (strong * foam * (u_growth[3].x * foam + u_growth[3].y * flash * dot_near));
}

// The colour rgb with that much light on it.
vec3 Growth_Lit(vec3 rgb, vec3 light, float share)
{
	vec3 lin = pow(max(rgb, vec3(0.0, 0.0, 0.0)), vec3(2.2, 2.2, 2.2)) + (1.0 - exp(-light)) * share;
	return pow(clamp(lin, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0)), vec3(0.4545455, 0.4545455, 0.4545455));
}
