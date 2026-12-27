/*
 * Ground of sheets (hdterrain.h SheetLook, gputerrain.cpp Sheets_*), for fs_gputerrain.sc with TERRAIN_SHEETS. A sheet is a picture of one
 * ground, 512 x 512 pixels at 1x, that repeats over the map; it is read at the pixel's place on the map with its level taken out, so it
 * runs on over all tiles, and its alpha is the ground's height. Grounds are mixed by height: at a border the higher one shows.
 *   s_sheetNoise: 4N x 3N texels (field_common.sh). Above, two squares side by side, one texel a cell. The first: r the noise that picks the second sheet of sand, g that of open
 *     water, swamp and river bed, b the share of clear ground that is moss, a the share of the rest that is needle floor. The second: how
 *     strong the growth is round Tiberium, r on green and g on blue (groundgrowth.h). Below them the lists of the low plants (ground_plants.sh).
 *   u_sheets[role]: the layers of the role's sheets 0 to 2, plus 0.25 for one that glows; w 1 for ground that
 *     takes the plain ground's tint, plus 2 for plants that move in the wind. Roles 1 to 6 are the groups of the blend's field.
 *   SHEET_LOOK(0): how far height moves a border, the band two grounds are mixed in, open water's height, the bed's share at the water line;
 *     (1) the bed's colour on gravel, the bank's nearness where it begins; (2) toward the sun (map axes), one level in cell sides;
 *     (3) the sun's colour, how far apart a slope's rise is taken (cells); (4) the sky's colour, the density of the tiles' pictures (texels
 *     a 1x pixel); (5) where the second sheets begin and end; (6) the growth: its largest share of the ground (0: none), the strengths
 *     where it begins and where it has that share, how far slow noise moves them; (7) what blue Tiberium turns of its green into red, green
 *     and blue, and how much of it stays; (8) the strength of a texel of 1, the noise's waves a cell, the crystals' light on the ground at
 *     strength 1, the waves a cell of the glow's breath; (9) to (12) that light: the gain and what is added, of green and then of blue
 *     Tiberium (w of (9): 1 where raised pictures keep the coarse steps of their depth); (13) the glow (groundglow.h): the share of the
 *     light of day it keeps now (0: none), the green over red and blue where it begins and where it is full, the breath's strength; (14)
 *     the same two for the growth's sheet, by green over blue, and where the breath's two waves stand; (15) the theatre's day (day_lift.sh).
 *   u_sheetRelief[role]: how steep the role's sheets 0 to 2 are to the lamps (hdterrain.h SheetLook RELIEF), w the steepest tilt.
 */
SAMPLER2D(s_sheetNoise, 11);
uniform vec4 u_sheets[34];		// SHEET_ROLES and 16.
uniform vec4 u_sheetRelief[18];

#define SHEET_ROLES 18		// hdterrain.h ROLE_COUNT.
#define SHEET_LOOK(row) u_sheets[SHEET_ROLES + (row)]
#define SHEET_RISE SHEET_LOOK(0).x
#define SHEET_BAND SHEET_LOOK(0).y

// The key of a ground of share s and height h; the highest key shows, and what is less than SHEET_BAND below it is mixed in.
float Sheet_Key(float s, float h)
{
	return s + (h - 0.5) * 4.0 * s * (1.0 - s) * SHEET_RISE;
}

// The weight of a ground of share s and height hb over one of height ha.
float Sheet_Over(float s, float ha, float hb)
{
	float d = (Sheet_Key(s, hb) - Sheet_Key(1.0 - s, ha)) / SHEET_BAND;
	float wa = clamp(1.0 - d, 0.0, 1.0);
	float wb = clamp(1.0 + d, 0.0, 1.0);
	return (s <= 0.0) ? 0.0 : ((s >= 1.0) ? 1.0 : wb / (wa + wb));
}

// The page of the tile array with the picture at `base` of the tile atlas (hdterrain.h Page_Side), and the place of `base` in it.
vec3 Sheet_Page(vec2 base)
{
	vec2 p = base * (SHEET_LOOK(4).w * (1.0 / 2048.0));
	vec2 q = floor(p);
	return vec3(p - q, q.x + q.y * 2.0 * SHEET_LOOK(4).w);
}

// Is there a picture at `base` of the tile atlas? The rows below the pages hold the 8-bit tiles.
bool Sheet_Has(vec2 base)
{
	return u_hdParams.x > 0.5 && base.x >= 0.0 && base.y >= 0.0 && base.y < 4095.5 && Sheet_Page(base).z < u_hdParams.y - 0.5;
}

// The texel at sub (1x pixels) of that picture.
vec4 Sheet_Tile_Texel(vec2 base, vec2 sub)
{
	vec3 page = Sheet_Page(base);
	return texture2DArrayLod(s_hdTileAtlas, vec3(page.xy + sub * (SHEET_LOOK(4).w * (1.0 / 2048.0)), page.z), 0.0);
}

vec4 Sheet_Texel(float layer, vec2 p)
{
	return texture2DArrayLod(s_hdTileAtlas, vec3(p * (1.0 / 512.0), floor(layer + 0.01)), u_hdParams.z);
}

// Height-preserving 3-tap triangle-grid stochastic lookup for organic ground sheets (bit 4 in row.w):
// eliminates any 512px (10.67-cell) macro repeat across large plains while preserving NW->SE directional
// lighting via pure UV translations and preventing double-exposure ghosting via height-biased weights.
vec4 Sheet_Texel_Stochastic(float layer, vec2 p)
{
	float lyr = floor(layer + 0.01);
	vec2 uv = p * (1.0 / 512.0);
	vec2 gp = vec2(p.x, p.y * 2.0) * (1.0 / 320.0);
	vec2 sk = vec2(gp.x - 0.57735027 * gp.y, 1.15470054 * gp.y);
	vec2 base = floor(sk);
	vec2 fr = sk - base;
	float fz = 1.0 - fr.x - fr.y;
	float s = step(0.0, -fz);
	float s2 = 2.0 * s - 1.0;
	vec3 w = max(vec3(-fz * s2, s - fr.y * s2, s - fr.x * s2), vec3(0.0, 0.0, 0.0));
	vec2 v1 = base + vec2(s, s);
	vec2 v2 = base + vec2(s, 1.0 - s);
	vec2 v3 = base + vec2(1.0 - s, s);
	vec2 lseed = vec2(lyr * 7.0 + 0.5, lyr * 13.0 + 0.5);
	vec2 o1 = texture2DLod(s_latNoise, (v1 * vec2(11.0, 23.0) + lseed) * (1.0 / 256.0), 0.0).rg;
	vec2 o2 = texture2DLod(s_latNoise, (v2 * vec2(11.0, 23.0) + lseed) * (1.0 / 256.0), 0.0).rg;
	vec2 o3 = texture2DLod(s_latNoise, (v3 * vec2(11.0, 23.0) + lseed) * (1.0 / 256.0), 0.0).rg;
	vec4 t1 = texture2DArrayLod(s_hdTileAtlas, vec3(uv + o1, lyr), u_hdParams.z);
	vec4 t2 = texture2DArrayLod(s_hdTileAtlas, vec3(uv + o2, lyr), u_hdParams.z);
	vec4 t3 = texture2DArrayLod(s_hdTileAtlas, vec3(uv + o3, lyr), u_hdParams.z);
	vec3 k = w + vec3(t1.a - 0.5, t2.a - 0.5, t3.a - 0.5) * (0.45 * 4.0 * w * (1.0 - w));
	float kmax = max(k.x, max(k.y, k.z));
	vec3 hb = clamp((k - kmax) * (1.0 / 0.16) + 1.0, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	hb *= step(vec3(0.0001, 0.0001, 0.0001), w);
	hb /= max(hb.x + hb.y + hb.z, 0.0001);
	return t1 * hb.x + t2 * hb.y + t3 * hb.z;
}

// How far (1x pixels) a gust moves a sheet's plants at p, by their height.
vec2 Sheet_Gust(bool plants, float layer, vec2 p, vec2 sway)
{
	vec2 moved = vec2(0.0, 0.0);
	BRANCH
	if (plants && max(abs(sway.x), abs(sway.y)) * u_hdParams.w > 0.5) {
		float h = max(Sheet_Texel(layer, p).a, Sheet_Texel(layer, p - sway).a);
		moved = floor(sway * (smoothstep(0.55, 0.90, h) * u_hdParams.w) + 0.5) / u_hdParams.w;
	}
	return moved;
}

// Is it the ground of a field (hdterrain.h Has_Rows)?
bool Sheet_Has_Rows(float role)
{
	return role > 14.5 && role < 16.5;
}

/*
 * The sheets of a role at p (1x pixels). sway: how far a gust moves the tallest plants (1x pixels); lower ones move less, the floor not
 * at all, always by whole pixels of the screen. extra: x how strongly it glows, y whether it takes the plain ground's tint, z plants,
 * w paving and asphalt. rows: the share of a field's second sheet, whose rows run the other way. top: the sheet that shows most, 4 times the
 * role and which of its sheets (one number, for it goes through every loop).
 */
vec4 Sheet_Of(float role, vec2 p, vec4 noise, float rows, vec2 sway, out vec4 extra, out float top)
{
	vec4 row = u_sheets[int(role + 0.5)];
	bool plants = mod(floor(row.w * 0.5 + 0.01), 2.0) > 0.5;
	bool stoch = floor(row.w * 0.25 + 0.01) > 0.5;
	extra = vec4(0.0, mod(row.w, 2.0), plants ? 1.0 : 0.0, (abs(role - 9.0) < 0.5 || abs(role - 11.0) < 0.5) ? 1.0 : 0.0);
	vec3 s = vec3(1.0, 0.0, 0.0);
	if (role < 1.5) {
		s = vec3((1.0 - noise.b) * (1.0 - noise.a), noise.b, (1.0 - noise.b) * noise.a);
	} else if (row.y != row.x) {
		float t = (role < 2.5) ? smoothstep(SHEET_LOOK(5).x, SHEET_LOOK(5).y, noise.r)
			: ((abs(role - 8.0) < 0.5 || abs(role - 14.0) < 0.5) ? smoothstep(SHEET_LOOK(5).z, SHEET_LOOK(5).w, noise.g)
				: (Sheet_Has_Rows(role) ? rows : smoothstep(0.32, 0.68, (mod(role, 2.0) < 0.5) ? noise.r : noise.g)));
		BRANCH
		if (abs(role - 17.0) < 0.5) {
			// Role 17 (ROLE_PATH): mix trail (0) and grit (1) by slow map noise (wave 5.5 cells, smoothstep 0.36..0.64; tools/pnw_paths/art.py gravel()).
			vec2 path_wq = vec2(p.x * (1.0 / 48.0) + p.y * (1.0 / 24.0), p.y * (1.0 / 24.0) - p.x * (1.0 / 48.0)) * (1.0 / 5.5);
			float path_n = (Lat_Octave(path_wq + vec2(8.7, 17.3)).x * 0.75 + Lat_Octave(path_wq * 2.0 + vec2(3.9, 12.1)).y * 0.4) * (1.0 / 0.62);
			float path_z = clamp(path_n * (0.80 + 0.12 * path_n * path_n), -8.0, 8.0);
			float path_e = exp(2.0 * path_z);
			t = smoothstep(0.36, 0.64, path_e / (1.0 + path_e));
		}
		if (row.z != row.x && !Sheet_Has_Rows(role)) {
			float u3 = noise.b * 0.65;
			s = vec3((1.0 - t) * (1.0 - u3), t * (1.0 - u3), u3);
		} else {
			s = vec3(1.0 - t, t, 0.0);
		}
	}
	// A sheet whose highest key stays below the best of the lowest ones is not read.
	vec3 reach = s * (1.0 - s) * (2.0 * SHEET_RISE);
	float least = max(s.x - reach.x, max(s.y - reach.y, s.z - reach.z)) - SHEET_BAND;
	vec4 c0 = vec4(0.0, 0.0, 0.0, 0.0);
	vec4 c1 = vec4(0.0, 0.0, 0.0, 0.0);
	vec4 c2 = vec4(0.0, 0.0, 0.0, 0.0);
	vec3 k = vec3(-99.0, -99.0, -99.0);
	LOOP
	for (int i = 0; i < 3; i++) {
		vec3 at = vec3((i == 0) ? 1.0 : 0.0, (i == 1) ? 1.0 : 0.0, (i == 2) ? 1.0 : 0.0);
		float si = dot(s, at);
		BRANCH
		if (si > 0.0 && si + dot(reach, at) > least) {
			float layer = dot(row.xyz, at);
			vec2 sp = p - Sheet_Gust(plants, layer, p, sway);
			vec4 t;
			BRANCH
			if (stoch) {
				t = Sheet_Texel_Stochastic(layer, sp);
			} else {
				t = Sheet_Texel(layer, sp);
			}
			c0 += t * at.x;
			c1 += t * at.y;
			c2 += t * at.z;
			k = mix(k, vec3(1.0, 1.0, 1.0) * Sheet_Key(si, t.a), at);
		}
	}
	top = floor(role + 0.5) * 4.0 + ((k.x >= max(k.y, k.z)) ? 0.0 : ((k.y >= k.z) ? 1.0 : 2.0));
	vec3 w = clamp((k - max(k.x, max(k.y, k.z))) / SHEET_BAND + 1.0, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	w /= w.x + w.y + w.z;
	vec3 web = smoothstep(SHEET_LOOK(14).xxx, SHEET_LOOK(14).yyy, vec3(c0.g - c0.b, c1.g - c1.b, c2.g - c2.b));
	extra.x = dot(w * step(vec3(0.1, 0.1, 0.1), fract(row.xyz + 0.01)), web);
	return c0 * w.x + c1 * w.y + c2 * w.z;
}

/*
 * How the ground tilts at the sheet that shows most at p (top: Sheet_Of), as its rise over its run to the right and toward the viewer: its height
 * three texels to either side, so a stone turns a lit and a dark flank and not each grain of it. A pixel down the screen is two on the ground.
 */
vec2 Sheet_Tilt(float top, vec2 p, vec2 sway)
{
	int role = int(floor(top * 0.25 + 0.01));
	float sheet = top - 4.0 * floor(top * 0.25 + 0.01);
	vec3 at = vec3((sheet < 0.5) ? 1.0 : 0.0, (sheet > 0.5 && sheet < 1.5) ? 1.0 : 0.0, (sheet > 1.5) ? 1.0 : 0.0);
	float steep = dot(u_sheetRelief[role].xyz, at);
	vec2 rise = vec2(0.0, 0.0);
	BRANCH
	if (top > 0.5 && steep > 0.01) {
		vec4 row = u_sheets[role];
		bool plants = mod(floor(row.w * 0.5 + 0.01), 2.0) > 0.5;
		float layer = dot(row.xyz, at);
		vec2 q = p - Sheet_Gust(plants, layer, p, sway);
		float d = 3.0 / u_hdParams.w;
		rise = vec2(Sheet_Texel(layer, q + vec2(d, 0.0)).a - Sheet_Texel(layer, q - vec2(d, 0.0)).a,
			0.5 * (Sheet_Texel(layer, q + vec2(0.0, d)).a - Sheet_Texel(layer, q - vec2(0.0, d)).a)) * (0.5 / 3.0 * u_hdParams.w * steep);
		rise *= min(u_sheetRelief[0].w / max(length(rise), 0.001), 1.0);
	}
	return rise;
}

// How far (cells) the borders of grounds are bent at the map place q, by noise fixed to the map.
vec2 Sheet_Bend(vec2 q)
{
	vec2 wq = q * u_latBlend[0].z;
	return Lat_Octave(wq + vec2(3.1, 7.7)) * u_latBlend[1].x + Lat_Octave(wq * u_latBlend[0].w + vec2(5.3, 1.1)) * u_latBlend[1].y;
}

// The texel of a square of s_sheetNoise (0 the first, 1 the second) at the map place q (cells), kept half a texel off its rim.
vec4 Sheet_Square(float square, vec2 q)
{
	vec2 at = clamp(q * u_cellLight.z, vec2(0.5, 0.5) * u_cellLight.z, 1.0 - vec2(0.5, 0.5) * u_cellLight.z);
	return texture2DLod(s_sheetNoise, vec2((at.x + square) * 0.25, at.y * (1.0 / 3.0)), 0.0);
}

// The slow noises at the map place q (cells).
vec4 Sheet_Noise(vec2 q)
{
	return Sheet_Square(0.0, q);
}

// The growth round Tiberium at the map place q (cells): x its share of the ground, y how far it has turned blue, z its strength.
vec3 Sheet_Growth(vec2 q)
{
	if (SHEET_LOOK(6).x <= 0.0) {
		return vec3(0.0, 0.0, 0.0);
	}
	vec2 s = Sheet_Square(1.0, q).rg * SHEET_LOOK(8).x;
	float strength = s.x + s.y;
	vec2 wq = q * SHEET_LOOK(8).y;
	float n = Lat_Octave(wq + vec2(6.3, 11.9)).x * 0.75 + Lat_Octave(wq * 2.0 + vec2(14.7, 3.1)).y * 0.4;
	float t = strength + SHEET_LOOK(6).w * n * min(strength * 4.0, 1.0);
	return vec3(SHEET_LOOK(6).x * smoothstep(SHEET_LOOK(6).y, SHEET_LOOK(6).z, t), s.y / max(strength, 0.001), strength);
}

// The ground's colour c in the light of the crystals on it.
vec3 Sheet_Crystal_Light(vec3 c, vec3 growth)
{
	float t = min(growth.z, 1.0) * SHEET_LOOK(8).z;
	return c * (1.0 + t * mix(SHEET_LOOK(9).xyz, SHEET_LOOK(11).xyz, growth.y)) + t * mix(SHEET_LOOK(10).xyz, SHEET_LOOK(12).xyz, growth.y);
}

// The shares of the groups with a share t of growth: it takes clear, rough, green and mold ground and leaves sand as it is.
void Sheet_Grow(float t, inout vec3 lo, inout vec3 hi)
{
	float taken = t * (lo.x + lo.z + hi.x + hi.z);
	lo *= vec3(1.0 - t, 1.0, 1.0 - t);
	hi *= vec3(1.0 - t, 1.0, 1.0 - t);
	hi.y += taken;
}

// The growth's colour c under blue crystals: its green turns to theirs, its moss stays.
vec3 Sheet_Blue(vec3 c, float blue)
{
	return clamp(c + SHEET_LOOK(7).xyz * (max(c.g - c.b - SHEET_LOOK(7).w, 0.0) * blue), vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
}

/*
 * The share of the light of day the colour c keeps at the map place q (cells) while it is dark; web: how strongly the ground there glows by its
 * sheet. The breath is two slow waves, each place with its own mix of them and its own phase.
 */
float Sheet_Glow(vec3 c, float web, vec2 q)
{
	float glow = max(smoothstep(SHEET_LOOK(13).y, SHEET_LOOK(13).z, c.g - max(c.r, c.b)), web);
	if (glow <= 0.0) {
		return 0.0;
	}
	vec2 n = Lat_Octave(q * SHEET_LOOK(8).w + vec2(4.7, 21.3));
	vec2 wave = sin((SHEET_LOOK(14).zw + n * 1.3) * 6.2831853);
	return SHEET_LOOK(13).x * glow * (1.0 + SHEET_LOOK(13).w * mix(wave.x, wave.y, clamp(0.5 + n.x * 1.5, 0.0, 1.0)));
}

// The shares of the six groups at the map place q (cells), which Sheet_Bend has moved: the blend's fine field.
void Sheet_Groups(vec2 q, out vec3 lo, out vec3 hi)
{
	float fn = 1.0 / u_cellLight.z;
	vec2 bq = clamp(q, vec2(0.25, 0.25), vec2(fn - 0.25, fn - 0.25));
	Lat_Cover(texture2DLod(s_latWide, vec2(bq.x, bq.y * (2.0 / 3.0)) * u_cellLight.z, 0.0), lo, hi);
}

/*
 * The ground at p under a tile's own picture: the field's groups, then the gravel apron and the second ground of the tile's ground map
 * (r its share, g that of a field's second sheet, a one less the apron's; role: which). Open water (role 7) is not in it, it is laid over
 * after the waves. blue: how far the growth (group 5) has turned blue.
 */
vec4 Sheet_Surface(vec2 p, vec3 lo, vec3 hi, vec4 map, float role, vec4 noise, vec2 sway, float blue, out vec4 extra, out float top)
{
	float second = (role > 0.5 && abs(role - 7.0) > 0.5) ? map.r : 0.0;
	vec3 reach_lo = lo * (1.0 - lo) * (2.0 * SHEET_RISE);
	vec3 reach_hi = hi * (1.0 - hi) * (2.0 * SHEET_RISE);
	vec3 low = max(lo - reach_lo, hi - reach_hi);
	float least = max(low.x, max(low.y, low.z)) - SHEET_BAND;
	vec4 c[8];
	vec4 x[8];
	float k[8];
	top = 0.0;
	float apron_top = 0.0;
	float second_top = 0.0;
	float highest = -98.0;
	LOOP
	for (int i = 0; i < 8; i++) {
		// 0 to 5 the groups, 6 the apron, 7 the second ground.
		float r = float(i) + 1.0;
		float s = 0.0;
		bool seen = false;
		if (i < 6) {
			s = Lat_Get(lo, hi, r);
			seen = second < 1.0 && s > 0.0 && s + Lat_Get(reach_lo, reach_hi, r) > least;
		} else {
			r = (i < 7) ? 2.0 : role;
			seen = (i < 7) ? (second < 1.0 && map.a < 1.0) : (second > 0.0);
		}
		c[i] = vec4(0.0, 0.0, 0.0, 0.0);
		x[i] = vec4(0.0, 0.0, 0.0, 0.0);
		k[i] = -99.0;
		BRANCH
		if (seen) {
			vec4 xi;
			float ti;
			vec4 ci = Sheet_Of(r, p, noise, map.g, (i == 6) ? vec2(0.0, 0.0) : sway, xi, ti);
			if (i == 4) {
				ci.rgb = Sheet_Blue(ci.rgb, blue);
			}
			c[i] = ci;
			x[i] = xi;
			k[i] = Sheet_Key(s, ci.a);
			if (i == 7) {
				second_top = ti;
			} else if (i == 6) {
				apron_top = ti;
			} else if (k[i] > highest) {
				highest = k[i];
				top = ti;
			}
		}
	}
	float best = max(max(k[0], max(k[1], k[2])), max(k[3], max(k[4], k[5])));
	vec3 w_lo = clamp((vec3(k[0], k[1], k[2]) - best) / SHEET_BAND + 1.0, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	vec3 w_hi = clamp((vec3(k[3], k[4], k[5]) - best) / SHEET_BAND + 1.0, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	float total = 1.0 / (w_lo.x + w_lo.y + w_lo.z + w_hi.x + w_hi.y + w_hi.z);
	w_lo *= total;
	w_hi *= total;
	vec4 sum = c[0] * w_lo.x + c[1] * w_lo.y + c[2] * w_lo.z + c[3] * w_hi.x + c[4] * w_hi.y + c[5] * w_hi.z;
	extra = x[0] * w_lo.x + x[1] * w_lo.y + x[2] * w_lo.z + x[3] * w_hi.x + x[4] * w_hi.y + x[5] * w_hi.z;
	float wa = Sheet_Over(1.0 - map.a, sum.a, c[6].a);
	sum = mix(sum, c[6], wa);
	extra = mix(extra, x[6], wa);
	float ws = Sheet_Over(second, sum.a, c[7].a);
	sum = mix(sum, c[7], ws);
	extra = mix(extra, x[7], ws);
	top = (ws > 0.5) ? second_top : ((wa > 0.5) ? apron_top : top);
	return sum;
}

// Open water at p, clear or in bloom; a the algae that float on it. thin: what the bloom's share loses here, and the part of the rest it keeps.
vec4 Sheet_Open_Water(vec2 p, vec4 noise, vec2 thin)
{
	vec4 c = Sheet_Texel(u_sheets[7].x, p);
	float s = (u_sheets[7].y != u_sheets[7].x) ? max(smoothstep(SHEET_LOOK(5).z, SHEET_LOOK(5).w, noise.g) - thin.x, 0.0) * thin.y : 0.0;
	BRANCH
	if (s > 0.0) {
		vec4 bloom = Sheet_Texel(u_sheets[7].y, p);
		c = mix(c, bloom, Sheet_Over(s, c.a, bloom.a));
	}
	return c;
}

// Its colour, near the bank (bank 1 at the water line, 0 a cell out) with the gravel of its bed seen through it.
vec3 Sheet_Water(vec2 p, float bank, vec4 noise, vec2 thin)
{
	vec3 c = Sheet_Open_Water(p, noise, thin).rgb;
	float bed = SHEET_LOOK(0).w * smoothstep(SHEET_LOOK(1).w, 1.0, bank);
	if (bed > 0.0) {
		vec4 xb;
		float tb;
		c = mix(c, Sheet_Of(2.0, p, noise, 0.0, vec2(0.0, 0.0), xb, tb).rgb * SHEET_LOOK(1).xyz, bed);
	}
	return c;
}

/*
 * A slope shows the ground as read at the level below and at the one above (l0, l1); returns the share of the upper one. It grows evenly down
 * the screen from the cell's upper edge to its lower one, not with the slope's height, so the change is as wide where the slope is seen
 * edge-on, and it is the same on both sides of every edge of a cell. tp: the pixel in the diamond; p: its place on the map (1x pixels).
 */
float Sheet_Slope_Lift(vec4 corners, vec2 tp, vec2 p, out float l0, out float l1)
{
	float d = clamp((tp.x - 24.0) * (1.0 / 24.0), -1.0, 1.0);
	float side = (d > 0.0) ? corners.y : corners.w;
	d = abs(d);
	float upper = mix(corners.x, side, d);
	float lower = mix(corners.z, side, d);
	float y0 = 12.0 * (d - upper);
	float y1 = 12.0 * (2.0 - d - lower);
	float h = mix(upper, lower, clamp((tp.y - y0) / max(y1 - y0, 0.5), 0.0, 1.0));
	l0 = min(floor(h), 1.0);
	l1 = l0 + 1.0;
	float f = h - l0;
	float n = Lat_Octave(p * (1.0 / 9.0) + vec2(19.1, 7.3)).x * 0.6 + Lat_Octave(p * (1.0 / 3.5) + vec2(2.7, 11.9)).y * 0.35;
	return smoothstep(0.18, 0.82, f + n * 4.0 * f * (1.0 - f));
}

// Is this pixel of an extra image (its place in the tile atlas, the pixel in it, its size) one of its outline, beside an empty one?
bool Sheet_Outline(vec2 place, vec2 at, vec2 size)
{
	vec2 p = place + at + 0.5;
	vec4 idx = vec4(
		texture2DLod(s_tileAtlas, (p - vec2(1.0, 0.0)) * u_lutParams.zw, 0.0).r,
		texture2DLod(s_tileAtlas, (p + vec2(1.0, 0.0)) * u_lutParams.zw, 0.0).r,
		texture2DLod(s_tileAtlas, (p - vec2(0.0, 1.0)) * u_lutParams.zw, 0.0).r,
		texture2DLod(s_tileAtlas, (p + vec2(0.0, 1.0)) * u_lutParams.zw, 0.0).r);
	vec4 solid = step(vec4_splat(0.002), idx) * vec4(step(0.5, at.x), step(at.x + 1.5, size.x), step(0.5, at.y), step(at.y + 1.5, size.y));
	return min(min(solid.x, solid.y), min(solid.z, solid.w)) < 0.5;
}

// Is the place tp in a cell's diamond in the last two pixels of its row?
bool Sheet_Diamond_Rim(vec2 tp)
{
	float left = Diamond_Half_Span(floor(tp.y)) - abs(tp.x - 24.0);
	return tp.y >= 0.0 && left >= 0.0 && left <= 2.0;
}

// The raised picture at `base` of the tile atlas one pixel above or below the place at in it, whichever is more solid.
vec4 Sheet_Beside(vec2 base, vec2 at, vec2 size)
{
	vec2 rim = vec2_splat(0.5 / SHEET_LOOK(4).w);		// Half a texel.
	vec4 above = Sheet_Tile_Texel(base, clamp(at - vec2(0.0, 1.0), rim, size - rim));
	vec4 below = Sheet_Tile_Texel(base, clamp(at + vec2(0.0, 1.0), rim, size - rim));
	return (above.a > below.a) ? above : below;
}

/*
 * The depth byte of the raised picture at `base` of the tile atlas for the place at in it, between its coarse pixels, so that no steps show where
 * two pictures cross. own is that of the pixel itself; one beside it that is empty or lies on another face counts for nothing. The hundredth on
 * top keeps clear of the bound where the readers of the depth round it.
 */
float Sheet_Picture_Depth(vec2 base, vec2 at, vec2 size, float own)
{
	vec2 p0 = floor(at - 0.5);
	vec2 f = at - 0.5 - p0;
	vec2 sum = vec2(0.0, 0.0);
	for (int i = 0; i < 4; ++i) {
		vec2 c = vec2(mod(float(i), 2.0), step(1.5, float(i)));
		vec2 t = texture2DLod(s_tileAtlas, (base + clamp(p0 + c, vec2(0.0, 0.0), size - 1.0) + 0.5) * u_lutParams.zw, 0.0).rg;
		float z = floor(t.g * 255.0 + 0.5);
		vec2 w = mix(1.0 - f, f, c);
		sum += vec2(z, 1.0) * (w.x * w.y * step(0.002, t.r) * step(abs(z - own), 6.5));
	}
	return (sum.y > 0.001) ? sum.x / sum.y + 0.0078 : own;
}

// The ground's height (levels) at the map place q: the pixel's own cell's (its ramp carried on beyond its edges), or a neighbour's that meets it.
float Sheet_Level(vec2 q, vec2 own, float level, vec4 corners)
{
	vec2 cell = floor(q);
	float mine = level + Lat_Ramp_Height(corners, q - own);
	if (cell.x == own.x && cell.y == own.y) {
		return mine;
	}
	float t = floor(texture2DLod(s_latField, (cell + 0.5) * u_cellLight.z, 0.0).r * 65535.0 + 0.5) - 1.0;
	float up = floor(t / 32.0);
	float there = up + Lat_Ramp_Height(u_ramp[int(clamp(t - 32.0 * up, 0.0, 20.0))], q - cell);
	return (t < -0.5 || abs(there - mine) > 1.2) ? mine : there;
}

// The light on the ground at q over that on level ground: the sheets' own sun and sky on the rise of the ground round the place.
vec3 Sheet_Slope_Light(vec2 q, vec2 own, float level, vec4 corners)
{
	float r = SHEET_LOOK(3).w;
	vec2 in_cell = q - own;
	bool level_own = corners.x == corners.y && corners.y == corners.z && corners.z == corners.w;
	if (level_own && min(in_cell.x, in_cell.y) >= r && max(in_cell.x, in_cell.y) < 1.0 - r) {
		return vec3(1.0, 1.0, 1.0);
	}
	vec2 rise = vec2(Sheet_Level(q + vec2(r, 0.0), own, level, corners) - Sheet_Level(q - vec2(r, 0.0), own, level, corners),
		Sheet_Level(q + vec2(0.0, r), own, level, corners) - Sheet_Level(q - vec2(0.0, r), own, level, corners)) * (0.5 / r);
	if (rise.x == 0.0 && rise.y == 0.0) {
		return vec3(1.0, 1.0, 1.0);
	}
	vec3 n = normalize(vec3(-rise * SHEET_LOOK(2).w, 1.0));
	vec3 light = SHEET_LOOK(3).xyz * max(dot(n, SHEET_LOOK(2).xyz), 0.0) + SHEET_LOOK(4).xyz * (0.5 + 0.5 * n.z);
	return pow(max(light / (SHEET_LOOK(3).xyz * SHEET_LOOK(2).z + SHEET_LOOK(4).xyz), vec3(0.0001, 0.0001, 0.0001)), vec3(1.0 / 2.2, 1.0 / 2.2, 1.0 / 2.2));
}
