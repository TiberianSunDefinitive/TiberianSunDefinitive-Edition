// SPDX-License-Identifier: GPL-3.0-or-later
// The instanced field's other surface. Each cross section has a shared centre in a_texcoord0.zw.
// i_data2 gives the place on the lip (negative for a feeding side), extra seconds, the optional crest along the tree, and agitation (negative under fog).
// The share of a pixel that a strand covers: strand.x is the way from its middle, strand.y its half width, both in pixels.
float Vein_Cover(vec2 strand)
{
	return clamp(min(strand.x + strand.y, 0.5) - max(strand.x - strand.y, -0.5), 0.0, 1.0);
}

void Vein_Pose(vec4 cell, vec4 corners, vec4 look, float wither, vec4 rail, inout vec2 at, inout float up, inout vec3 n, out vec3 colour, out vec2 strand)
{
	// The length of the normal carries the half width of the section as the camera sees it.
	float half_width = max(length(n) - 1.0, 0.0) * u_meshParams[14].w;
	n = normalize(n);
	// The high byte of each texture coordinate is the paint. The two lower bytes are distances along
	// the welded branches, measured from N and E in U, S and W in V. Only the attached side may start a tip.
	if (cell.w < 1.0) {
		float side = -look.x - 1.0;
		float pair_code = fract(((side < 1.5) ? rail.x : rail.y) * 256.0) * 65536.0;
		float high = floor(pair_code / 256.0);
		float along = (side == 0.0 || side == 2.0) ? high : pair_code - high * 256.0;
		float radius = smoothstep(0.0, 32.0, cell.w * 287.0 - along);
		at = mix(rail.zw, at, radius);
		up *= radius;
		half_width *= radius;
	}
	// Most strands are thinner than a pixel of the far view. They are drawn half a pixel wider on each side and laid over the ground by their share of it.
	vec2 flank = at - rail.zw;
	float seen = length(vec2(0.70710678 * (flank.x + flank.y), 0.35355339 * (flank.x - flank.y))) * u_meshParams[14].w;
	strand = vec2(seen * (1.0 + 0.5 / max(half_width, 0.02)), half_width);
	if (u_meshParams[1].z < 2.5) {
		at = rail.zw + flank * (1.0 + 0.5 / max(half_width, 0.02));
	} else {
		strand.x = seen;
	}
	vec2 uv = vec2(0.5, 0.5) + vec2(at.x, -at.y) / 33.94112550;
	vec2 base = cell.xy - u_meshParams[13].xy;
	base.y -= cell.z + 2.0;
	vec2 map = vec2(base.x / 48.0 + base.y / 24.0, base.y / 24.0 - base.x / 48.0) + uv;
	float clock = u_meshParams[13].z + look.y;
	float active = max(0.0, look.w);
	float live = (look.w < 0.0) ? 0.0 : 1.0 - wither;
	float phase = Mesh_Noise(map * 0.25) * 6.2831853;
	float wave = sin(phase - clock * u_meshParams[13].w);
	float swing = 0.5 * wave;
	float crest = 0.0;
	if (look.z > 7.0) {
		float pack = floor(look.z / 8.0);
		float strength = floor(pack / 17.0);
		float angle = (pack - strength * 17.0) * 0.3926991;
		vec2 way = vec2(cos(angle), sin(angle));
		vec2 px = vec2(0.70710678 * (at.x + at.y), 0.35355339 * (at.x - at.y));
		float path = look.z - pack * 8.0 + dot(px, way) * 0.0299;
		float throb = sin(path - clock * u_meshParams[14].x);
		float flow = strength / 15.0;
		swing = (1.0 - flow * 0.5) * swing + flow * 1.25 * throb;
		crest = pow(0.5 + 0.5 * throb, 3.0) * flow;
	}
	float night = 1.0 + u_meshParams[2].w * 0.8;
	float depth = live * u_meshParams[14].y * (1.0 + 0.8 * active) * night;
	colour = vec3(map * 33.94112550, 1.0 + swing * depth);
	colour.z += (crest * 0.03 * night * live + active * 0.05 * (0.6 + 0.4 * sin(clock * 7.0 + phase)));

	// Pin the five crossings. Inside the cell the whole network moves as one, including the branches at a fork.
	float middle = smoothstep(0.0, 0.18, min(min(uv.x, uv.y), min(1.0 - uv.x, 1.0 - uv.y)));
	at += middle * live * 0.34 * vec2(sin(map.y * 6.0 + phase - clock * 0.8), cos(map.x * 6.0 - phase + clock * 0.7));
	up *= 1.0 + middle * depth * wave;
	if (look.x > 0.5) {
		float row = floor((look.x - 1.0) / 3.0);
		vec2 from_hole = vec2(look.x - 2.0 - 3.0 * row, 1.0 - row) * 33.94112550 + at;
		up -= clamp(42.0 - length(from_hole), 0.0, 3.0);
	}
	vec2 slope = vec2(mix(corners.y - corners.x, corners.z - corners.w, uv.y),
		mix(corners.x - corners.w, corners.y - corners.z, uv.x)) / 33.94112550;
	n = normalize(vec3(n.xy - slope * n.z, n.z));
}
