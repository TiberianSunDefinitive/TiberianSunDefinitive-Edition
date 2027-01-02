/*
 * The surf of wide water (watersurf.h), for fs_gputerrain.sc with TERRAIN_SHEETS: lines of foam that run in over the water, break at a steep
 * bank and run up a flat one. All of it goes by Surf_Clock (motion_maps.sh), the waves that have reached the shore so far. Lengths are cells,
 * times shares of the period.
 *   u_surf[0]: x on, y from line to line, z light and shade of the waves, w the range of the field's distance, whose inland end is [1].w;
 *     [1]: where a line begins, where it is whole, how white; [2] crest, trail, lace, bend; [3] how far up sand, cobbles and any other bank, how
 *     uneven; [4] rise, fall, drying, a breaker's time; [5] wet sand: darker, richer, shine; the film's shine; [6] the front's width and foam, a
 *     breaker's reach and foam; [7] algae: where they begin to thin out and where they have, by how much, patches a cell; [8] the foam's threads:
 *     waves a cell, how broken the lines are, the lobes of the front, the threads behind it; [9] between two banks the lines end from this slope
 *     of the distance on and are whole from that one, how thin a line begins, how light the thin places of its foam are.
 */
uniform vec4 u_surf[10];

// x how far out on the water the map place q lies (negative inland), y the share of wide water there, z how steep the nearest bank is.
vec3 Surf_Field(vec2 q)
{
	vec3 f = texture2DLod(s_waterField, SURF_FIELD_UV(q), 0.0).rgb;
	return vec3(f.r * u_surf[0].w - u_surf[1].w, f.gb);
}

// How steeply the distance falls to the bank at q: 1 before a straight one, 0 midway between two.
float Surf_Slope(vec2 q)
{
	vec2 fall = vec2(texture2DLod(s_waterField, SURF_FIELD_UV(q + vec2(0.4, 0.0)), 0.0).r - texture2DLod(s_waterField, SURF_FIELD_UV(q - vec2(0.4, 0.0)), 0.0).r,
		texture2DLod(s_waterField, SURF_FIELD_UV(q + vec2(0.0, 0.4)), 0.0).r - texture2DLod(s_waterField, SURF_FIELD_UV(q - vec2(0.0, 0.4)), 0.0).r);
	return length(fall) * u_surf[0].w / 0.8;
}

// What the algae lose d cells out: x taken off their share, y the part of the rest that patches leave.
vec2 Surf_Algae(vec2 q, float d)
{
	float far_out = smoothstep(u_surf[7].x, u_surf[7].y, d);
	return vec2(u_surf[7].z * far_out, mix(1.0, smoothstep(-0.22, 0.22, Lat_Octave(q * u_surf[7].w + vec2(13.7, 4.9)).x), far_out));
}

// The threads foam draws together to, round holes: x how far q is from one, y fine noise. n: every wave has its own.
vec2 Surf_Web(vec2 q, float n)
{
	float k = u_surf[8].x;
	vec2 a = Lat_Octave(vec2(q.x * 0.83 + q.y * 0.56, q.y * 0.83 - q.x * 0.56) * k + vec2(n * 1.7, n * 2.9));
	k *= 2.3;
	vec2 b = Lat_Octave(vec2(q.x * 0.34 - q.y * 0.94, q.x * 0.94 + q.y * 0.34) * k + a.yx * 0.45 + vec2(5.1, n * 1.3));
	return vec2(min(abs(dot(a, vec2(0.75, 0.66)) + 0.30 * b.x), abs(dot(b, vec2(0.55, -0.83))) * 0.8 + 0.10), a.y * 0.8 + b.y * 0.5);
}

// The foam of threads this wide; from about 1 on there are no holes left.
float Surf_Threads(float away, float width)
{
	return (1.0 - smoothstep(width * 0.5, max(width, 0.001), away)) * smoothstep(0.015, 0.13, width) * min(0.6 + 0.5 * width, 1.0);
}

// The foam of the lines d cells out where the clock stands at w; share: of wide water; light: the light and shade of the waves they ride on.
float Surf_Lines(vec2 q, float d, float share, float steep, float w, out float light)
{
	float grown = 1.0 - smoothstep(u_surf[1].y, u_surf[1].x, d);
	float bend = Lat_Octave(q * 0.31 + vec2(5.7, 1.3)).x + 0.45 * Lat_Octave(q * 1.1 + vec2(2.9, 8.1)).x;
	float at = w + (d + u_surf[2].w * 1.6 * bend * smoothstep(0.0, 1.0, d)) / u_surf[0].y;
	// Change wave identity in the trough, where both foam and swell have faded.
	float n = floor(at + 0.25);
	float slope = Surf_Slope(q);
	float seen = smoothstep(u_surf[9].x, u_surf[9].y, slope);
	float across = u_surf[0].y / max(slope, u_surf[9].x);		// From this line to the next in cells, so none grows wide where the distance is flat.
	float behind = (at - n) * across;
	float some = Lat_Octave(q * 0.36 + vec2(n * 0.73, n * 1.41)).x * 1.3 + Lat_Octave(q * 1.7 + vec2(n * 2.17, 3.3)).y * 0.6;
	float whole = smoothstep(mix(0.30, u_surf[8].y - 0.6, grown), mix(0.75, u_surf[8].y, grown), some);
	vec2 web = Surf_Web(q, n);
	float edge = behind + web.y * 0.065 + (1.0 - whole) * 0.05;
	float crest = edge / u_surf[2].x;
	float trail = exp(-max(edge, 0.0) / u_surf[2].y) * smoothstep(-0.09, 0.04, edge);
	float width = whole * mix(u_surf[9].z, 1.0, smoothstep(0.0, 0.5, grown * seen * share)) * (0.86 * exp(-crest * crest) + u_surf[2].z * trail);
	float froth = Lat_Octave(q * 8.0 + web * vec2(1.5, 1.0)).x + 0.6 * Lat_Octave(q * 16.8 + vec2(3.1, 7.7)).y;
	width += 0.2 * froth * smoothstep(0.0, 0.2, width);
	float harbor = texture2DLod(s_waterField, SURF_FIELD_UV(q), 0.0).a;
	float body = seen * grown * mix(1.0, 0.55, steep * smoothstep(0.4, 1.2, d));
	body *= 1.0 - harbor * (1.0 - smoothstep(0.6, 2.4, d));
	body *= smoothstep(-0.25, -0.10, at - n) * (1.0 - smoothstep(0.48, 0.75, at - n));
	light = u_surf[0].z * body * (0.3 + 0.7 * whole) * (0.75 * exp(-edge * edge / 0.035) - 0.45 * exp(-(edge + 0.18) * (edge + 0.18) / 0.03));
	return u_surf[1].z * body * mix(u_surf[9].w, 1.12, smoothstep(-0.5, 0.45, froth)) * Surf_Threads(web.x, width);
}

// The foam a wave throws back from a steep bank d cells away.
float Surf_Breaker(vec2 q, float d, float w)
{
	float harbor = texture2DLod(s_waterField, SURF_FIELD_UV(q), 0.0).a;
	float t = fract(w) / u_surf[4].w;
	if (t > 1.0 || harbor >= 0.99) {
		return 0.0;
	}
	float n = floor(w);
	float some = Lat_Octave(q * 0.7 + vec2(n * 2.3, n * 4.1)).x * 1.6;
	vec2 web = Surf_Web(q, n + 3.0);
	float reach = u_surf[6].z * max(0.55 + 0.6 * some + 0.22 * web.y, 0.05) * (0.35 + 0.65 * smoothstep(0.0, 0.45, t));
	float width = 1.25 * max(1.0 - d / reach, 0.0) * (1.0 - 0.55 * smoothstep(0.25, 1.0, t));
	float burst = min(1.6 * smoothstep(0.0, 0.10, t) * (1.0 - smoothstep(0.35, 1.0, t)), 1.0);
	return (1.0 - harbor) * u_surf[6].w * burst * Surf_Threads(web.x, width) * min(0.85 + 0.3 * web.y, 1.0);
}

/*
 * The bank `up` cells inland, which a wave runs up to `reach`: x how wet the last two have left it, y the sheet of water on it now, z the foam at
 * the front of that and in it.
 */
vec3 Surf_Swash(vec2 q, float up, float reach, float w)
{
	float t = fract(w);
	float n = floor(w);
	vec2 web = Surf_Web(q, 1.0);
	vec3 sum = vec3(0.0, 0.0, 0.0);
	for (int i = 0; i < 2; ++i) {
		float uneven = u_surf[3].w * 1.6 * Lat_Octave(q * 0.42 + vec2(n * 5.3, n * 2.7)).x + u_surf[8].z * Lat_Octave(q * 1.5 + vec2(n * 3.1, n * 1.9)).y;
		float top = max(reach * (1.0 + uneven) + web.y * 0.03, 0.01);
		bool rising = t < u_surf[4].x;
		float rest = max(1.0 - t / u_surf[4].x, 0.0);								// What is left of the rise,
		float ebb = clamp((t - u_surf[4].x) / u_surf[4].y, 0.0, 1.0);				// and how much of the way back is done.
		float front = top * (rising ? 1.0 - rest * rest : 1.0 - pow(ebb, 1.7));
		float under = 1.0 - smoothstep(-0.02, 0.02, up - front);
		float left = u_surf[4].x + u_surf[4].y * pow(clamp(1.0 - up / top, 0.0, 1.0), 0.588);	// When the water has left this place.
		float been = rising ? under : 1.0 - smoothstep(-0.05, 0.02, up - top);
		sum.x = max(sum.x, been * (1.0 - smoothstep(0.0, 1.0, (t - left) / u_surf[4].z)));
		if (i == 0 && front > 0.012) {
			float behind = max(front - up, 0.0);
			float width = (1.1 * exp(-behind * behind / (u_surf[6].x * u_surf[6].x)) + u_surf[8].w * exp(-behind / 0.13)) * mix(1.0, 0.3, ebb);
			sum.y = under * (0.35 + 0.65 * smoothstep(0.0, 0.25, behind));
			sum.z = u_surf[6].y * under * Surf_Threads(web.x, width);
		}
		t += 1.0;
		n -= 1.0;
	}
	return sum;
}
