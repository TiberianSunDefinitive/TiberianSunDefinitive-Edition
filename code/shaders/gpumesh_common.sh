/*
 * Shared by the real-time vehicle meshes' shaders (gpumesh.cpp): the parameters, the tests and the one lighting
 * function of the world pass (fs_gpumesh.sc) and the camera zoom pass (fs_gpumesh_zoom.sc).
 *
 * u_meshParams
 *  [0]  draw point xy (tactical px), zoom xy (screen px per tactical px)
 *  [1]  depth key base (0x8000 + z adjust), stepped key, pass mode (MESH_PASS_* in gpumesh.cpp), near bias
 *  [2]  cell light rgb (brightness x tint, as the unit's sprite drawer scales its art), alpha written in the world pass
 *  [3]  sun direction xyz (mesh world axes, toward the sun), share of the sun contrast kept
 *  [4]  zoomed view's left, top (tactical px), its place on the screen xy
 *  [5]  1 / tactical size, tactical view's top left / scene size
 *  [6]  1 / scene size, sub-pixel offset of this sample (screen px)
 *  [7]  clip x0, y0, x1, y1 (tactical px)
 *  [8]  depth scale and offset (zoom pass), sample number, sample count; world pass: z = 1 tests the pixel's own key
 *  [9]  sun colour rgb (luma 1), mip bias
 *  [10] shadow: darkness, edge width (px), nodes; w = 1 when the G-buffer holds this frame's mesh marks. Material and zoom pass: x = 1 with s_meshDrawn
 *  [11] detail map (s_meshDetail): 1 when the model has one, its width and height in texels, w = base elevation in mesh units (shadow map)
 *  [12] belts: how far the left and the right one's links are on their way to the next one's place, 0 .. 1
 *  [13] a Horde Defence unit's Tiberium look: tint, glow of this moment, phase, clock (seconds); all 0 without it
 *  [14] waterline: its height over the base (px), clip code (above 0.5: nothing below code - 10 px is drawn), wet sheen, foam depth (px)
 *  [15] shadow: upward normal of the ground it falls on (mesh world axes); z = 0 is level ground. Zoom pass: the draw point's depth key
 *       from the middle of those in view, depth per key
 *  [16] a wreck: how burnt it is (0 a sound machine, 1.4 a black shell), its pattern's seed, the share of it that is gone (dissolving)
 *  [17] a wreck's ground: abc dot (px from the draw point xy, mesh height) + d below 0 is under it and not drawn; all 0 cuts nothing
 *  [18] a Carryall or what is under it: weight, rows nearer than the upright plane through the draw point, ground clearance; all 0 for
 *       any other
 *  [19] a machine shown as a picture (gpumesh.cpp, Submit_Tiles): how much of it shows, its lowest row, how much nearer it is than its
 *       rows say (depth keys), and how far from its middle a 1x pixel is read four times (px)
 *  [20] the pictures' texture: its share of a tactical pixel, what is added to the place then xy
 *  [21] its cloak: phase, strength, share of the bent picture; and in the zoom pass 1 to add, -1 to take off
 *  [22] the cloak's look (gpupost.h GpuCloakLook): ripple and bend (px per strength), wave number, speed
 *  [23] building controls: x has night window map, y night window strength (0..1), z fixture scale (0..1), w is building (1 = exact own_key & MAT_STRUCTURE)
 *  [24] weather films: x wet (heat-dried), y falling rain, z snow (heat-melted/no_snow), w dust
 *  [25] weather meta: x ambient light level, y clock (game frames), z ion arc level, w ion seed
 *  [26] weather tint: xyz scene weather tint rgb, w ion rim edge level
 *  [27] ion sheen: xyz spark/rim sheen rgb, w ion clock (game seconds)
 * u_meshShadow  [0..2] affine rows mapping isotropic (Wx, Wy, Wz, 1) to shadow (su, sv, sd); [3] active mode (0 off, 1 top-left, 2 flip-V), 1/size, texel_world, base_bias
 * u_meshRamp  the house colour ramp of the unit's sprite drawer (palette entries 31 .. 16), darkest first
 */
uniform vec4 u_meshParams[28];
uniform vec4 u_meshShadow[4];
uniform vec4 u_meshRamp[16];

/*
 * World G-buffer alpha: class 5 (vehicles, 160) with a bit that says a mesh drew it, and in the four bits above that how far
 * something without a depth of its own (fire, an animation) lies over the mesh in the 1x picture: 161, 163 .. 191.
 */
#define MESH_MATERIAL 161.0

#define MESH_MEAN_SHADE 0.84
#define MESH_SHEEN_COLOUR 0.7

bool Is_Mesh_Mark(float mark)
{
	return mark > 160.5 && mark < 191.5 && fract(mark * 0.5) > 0.25;
}

float Mesh_Covered(float mark)
{
	return Is_Mesh_Mark(mark) ? (mark - MESH_MATERIAL) / 30.0 : 0.0;
}

bool Mesh_Clipped(vec2 tact_px)
{
	vec4 r = u_meshParams[7];
	return tact_px.x < r.x || tact_px.y < r.y || tact_px.x >= r.z || tact_px.y >= r.w;
}

// Under the water plane of an amphibious machine that has gone in (fs_gpusprite.sc does the same to its voxel). height: mesh units.
bool Mesh_Sunk(float height)
{
	return u_meshParams[14].y > 0.5 && 0.86602540 * height < u_meshParams[14].y - 10.0;
}

// What a Carryall and the machine under it add to their nearness, depth keys (meshvehicle.h, Stacked). y: below the draw point.
float Mesh_Stacked(float y, float vz)
{
	vec4 s = u_meshParams[18];
	return s.x * (s.y + (0.1732 - 0.57735027) * vz - 0.23333 * y);
}

// And against the ground. Only for a pixel: it has a bend, which a long triangle's corners do not see and a short one's behind it do.
float Mesh_Stacked_Clear(float y)
{
	return u_meshParams[18].x * max(1.3333333 * y + u_meshParams[18].z, 0.0);
}

// Under the ground a wreck sinks into.
bool Mesh_Buried(vec2 px, float height)
{
	return dot(u_meshParams[17].xyz, vec3(px, height)) + u_meshParams[17].w < 0.0;
}

// The depth key of a row of the upright picture (meshvehicle.h, Card_Key).
float Card_Key(float y)
{
	return u_meshParams[1].x - u_meshParams[19].z - u_meshParams[19].y - (u_meshParams[19].y - y) / 3.0;
}

float Mesh_Hash(vec2 p)
{
	return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float Mesh_Noise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = p - i;
	vec2 u = f * f * (3.0 - 2.0 * f);
	return mix(mix(Mesh_Hash(i), Mesh_Hash(i + vec2(1.0, 0.0)), u.x), mix(Mesh_Hash(i + vec2(0.0, 1.0)), Mesh_Hash(i + vec2(1.0, 1.0)), u.x), u.y);
}

/*
 * The damage look fs_gpusprite.sc gives a voxel wreck (Damage_Colour): soot, scorch, cracks and bare metal, by the same measures.
 * place: on the part itself, so that the pattern goes with it however it tumbles; house: how much of the colour is the owner's.
 * The voxel's coarse pixels break up the patches' edges by themselves. Here they are drawn soft and ragged, or they would look
 * like camouflage paint, and a thin film of soot lies over the whole.
 */
vec3 Mesh_Burnt(vec3 color, float house, vec3 place)
{
	float cv = clamp(u_meshParams[16].x, 0.0, 1.4);
	if (cv <= 0.0) {
		return color;
	}
	vec2 g = place.xy + place.z * vec2(0.37, 0.61) + u_meshParams[16].y * vec2(173.0, 91.0);
	float keep = 1.0 - 0.3 * house;		// The voxel keeps half of its few pixels of owner's colour; here whole plates have it.
	float lum = dot(color, vec3(0.299, 0.587, 0.114));
	float ragged = 0.5 * Mesh_Noise(g / 1.6 + vec2(23.0, 11.0)) + 0.3 * Mesh_Noise(g / 0.8 + vec2(9.0, 41.0)) + 0.2 * Mesh_Noise(g / 0.4 + vec2(3.0, 27.0)) - 0.5;
	color *= 1.0 - (0.16 + 0.12 * ragged) * min(cv, 1.0) * keep;
	float n1 = 0.65 * Mesh_Noise(g / 14.0) + 0.35 * Mesh_Noise(g / 6.0 + vec2(4.1, 7.7)) + 0.25 * ragged;
	color *= 1.0 - 0.45 * smoothstep(0.90 - 0.52 * cv, 1.30 - 0.52 * cv, n1) * keep;
	float n2 = 0.7 * Mesh_Noise(g / 6.0 + vec2(7.3, 1.9)) + 0.3 * Mesh_Noise(g / 2.5 + vec2(3.3, 9.1)) + 0.55 * ragged;
	float scorch = smoothstep(0.86 - 0.30 * cv, 1.24 - 0.30 * cv, n2);
	color *= mix(vec3(1.0, 1.0, 1.0), vec3(0.20, 0.17, 0.15), scorch * 0.95 * keep);
	float region = smoothstep(1.0 - 0.45 * cv, 1.1 - 0.45 * cv, Mesh_Noise(g / 20.0 + vec2(13.0, 5.0)));
	float ridge = 1.0 - abs(2.0 * Mesh_Noise(g / 8.0 + vec2(51.0, 17.0)) - 1.0);
	color *= 1.0 - 0.65 * smoothstep(0.90, 0.97, ridge) * region * keep;
	float bare = smoothstep(1.0 - 0.14 * (cv - 0.35), 1.03 - 0.14 * (cv - 0.35), Mesh_Noise(g / 3.5 + vec2(31.0, 2.0))) * step(0.35, cv);
	return mix(color, vec3(lum, lum, lum) * vec3(0.66, 0.70, 0.76), bare * 0.85 * keep);
}

/*
 * What fs_gpusprite.sc lays on a finished vehicle picture: the Horde's Tiberium look (Fx_Tiberium_Colour), and the
 * waterline with the wet sheen above it. px: from the draw point; height: mesh units over the base.
 */
vec3 Mesh_Overlay(vec3 color, vec2 px, float height)
{
	vec4 horde = u_meshParams[13];
	if (horde.x > 0.0 || horde.y > 0.0) {
		float lum = dot(color, vec3(0.299, 0.587, 0.114));
		color = mix(color, vec3(0.30, 1.0, 0.42) * (0.20 + 1.05 * lum), horde.x);
		float facet = Mesh_Hash(floor(px / 3.0) + vec2(horde.z * 3.1, 0.0));
		float glint = smoothstep(0.80, 0.97, facet) * (0.5 + 0.5 * sin(horde.w * 1.3 + facet * 6.2831853));
		color += vec3(0.25, 0.95, 0.40) * (horde.y * (0.3 + lum) + 0.18 * glint * lum);
		color = clamp(color, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	}
	vec4 water = u_meshParams[14];
	float hw = 0.86602540 * height;
	if (water.z > 0.005) {
		float lw_w = dot(color, vec3(0.299, 0.587, 0.114));
		float ew = clamp(water.z, 0.0, 1.0) * mix(1.0, 0.55, clamp(hw / 14.0, 0.0, 1.0));
		color = mix(vec3(lw_w, lw_w, lw_w), color, 1.0 + 0.16 * ew) * (1.0 - 0.17 * ew);
		color += vec3(0.11, 0.15, 0.19) * ew * (0.35 + 0.65 * clamp(hw / 10.0, 0.0, 1.0)) * (0.45 + 0.55 * lw_w);
		color = clamp(color, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	}
	if (water.x > hw && water.x > 0.0) {
		float sub = water.x - hw;
		float lw = dot(color, vec3(0.299, 0.587, 0.114));
		color = mix(color, lw * vec3(0.30, 0.45, 0.58), mix(0.45, 0.80, clamp(sub / max(water.x, 1.0), 0.0, 1.0)));
		color = mix(color, vec3(lw, lw, lw) * 1.5 + 0.03, 0.55 * (1.0 - clamp(sub / max(water.w, 0.01), 0.0, 1.0)));
	}
	return color;
}

// The house ramp at a luma, as fs_gpusprite.sc looks it up for true-colour sprites.
vec3 Mesh_Ramp(float luma)
{
	float pos = clamp(luma, 0.0, 1.0) * 15.0;
	float i0 = min(floor(pos), 14.0);
	return mix(u_meshRamp[int(i0 + 0.5)].rgb, u_meshRamp[int(i0 + 1.5)].rgb, pos - i0);
}

float Mesh_Key(vec3 n)
{
	float ndl = clamp((dot(n, u_meshParams[3].xyz) + 0.25) / 1.25, 0.0, 1.0);
	return 0.40 + 0.11 * (1.0 + n.z) + 0.78 * ndl;
}

float Mesh_Key_Lit(vec3 n, float shadow_vis)
{
	float ndl = clamp((dot(n, u_meshParams[3].xyz) + 0.25) / 1.25, 0.0, 1.0);
	return 0.40 + 0.11 * (1.0 + n.z) + 0.78 * ndl * shadow_vis;
}

/*
 * The shade as a factor per channel: the sun's contrast in the sun's colour, as voxels take it. A model as a whole is darker than
 * the face toward the viewer the factor is 1 on; its colour turns about that middle, or the whole machine would lean to blue.
 */
vec3 Mesh_Contrast(float shade)
{
	vec3 tint = u_meshParams[9].rgb - vec3(1.0, 1.0, 1.0);
	return max(vec3(1.0, 1.0, 1.0) + ((shade - 1.0) + (shade - MESH_MEAN_SHADE) * tint) * u_meshParams[3].w, vec3(0.2, 0.2, 0.2));
}

// The sheen on paint, as bright as a white one but mostly in the paint's own colour: white would grey the whole machine.
vec3 Mesh_Sheen(vec3 base)
{
	return mix(vec3(1.0, 1.0, 1.0), base / max(dot(base, vec3(0.299, 0.587, 0.114)), 0.02), MESH_SHEEN_COLOUR);
}

vec3 World_To_View_Normal(vec3 wnorm)
{
	float nrx = 0.70710678 * (wnorm.x + wnorm.y);
	float nry = 0.70710678 * (-wnorm.x + wnorm.y);
	return normalize(vec3(
		nrx,
		0.5 * nry + 0.86602540 * wnorm.z,
		-0.86602540 * nry + 0.5 * wnorm.z
	));
}

float Mesh_Contact_AO(vec3 wnorm, float height)
{
	if (u_meshParams[23].w < 0.5) {
		return 1.0;
	}
	float wall = 1.0 - smoothstep(0.55, 0.85, abs(wnorm.z));
	float low = 1.0 - smoothstep(0.0, 3.5, max(height, 0.0));
	return 1.0 - 0.16 * wall * low;
}

/*
 * The unit's sprite is its art times the cell light, and the art is painted as the sun lights it. Here the shade is 1
 * on a face toward the viewer, so an albedo lands where the same colour in the sprite does; the cell light already
 * holds the hour, the scenario's tint and the night floor, and nothing else darkens the picture.
 */
vec3 Mesh_Lit(vec3 wnorm, vec4 alb, vec4 msk, float height, float shadow_vis)
{
	vec3 to_viewer = vec3(0.6123724, -0.6123724, 0.5);
	float rough = clamp(msk.b, 0.08, 0.95);
	if (u_meshParams[24].x > 0.005) {
		float up_wet = smoothstep(0.35, 0.85, wnorm.z) * mix(0.25, 1.0, smoothstep(0.35, 0.95, msk.a));
		rough = mix(rough, min(rough, 0.22), clamp(u_meshParams[24].x * up_wet * 0.75, 0.0, 1.0));
	}
	float ao = mix(0.62, 1.0, msk.a) * Mesh_Contact_AO(wnorm, height);

	vec3 base = mix(alb.rgb, Mesh_Ramp(dot(alb.rgb, vec3(0.299, 0.587, 0.114))), msk.r);

	float shade = Mesh_Key_Lit(wnorm, shadow_vis) / Mesh_Key(to_viewer);
	vec3 k = Mesh_Contrast(shade);
	if (u_meshParams[23].w > 0.5) {
		float shadow_side = 1.0 - clamp(dot(wnorm, u_meshParams[3].xyz), 0.0, 1.0) * shadow_vis;
		vec3 hemi = mix(vec3(1.03, 1.00, 0.96), vec3(0.96, 0.99, 1.05), clamp(wnorm.z * 0.5 + 0.5, 0.0, 1.0));
		k *= mix(vec3(1.0, 1.0, 1.0), hemi, 0.55 * shadow_side);
	}

	vec3 half_v = normalize(u_meshParams[3].xyz + to_viewer);
	float spec = pow(max(dot(wnorm, half_v), 0.0), mix(64.0, 8.0, rough)) * (1.0 - rough) * 0.40 * u_meshParams[3].w * mix(1.0, shadow_vis, 0.90);

	vec3 lit = (base * k + u_meshParams[9].rgb * Mesh_Sheen(base) * spec) * ao * u_meshParams[2].rgb;
	// Lamps hold their own brightness however dark the cell, as sprites' emissive pixels do.
	return clamp(max(lit, alb.rgb * (msk.g * 1.15 * u_meshParams[23].z)), vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
}

// How much of the detail normal shows: none once ~5.5 texels of the atlas share a pixel (1x), so nothing sparkles.
float Mesh_Detail_Weight(vec2 uv)
{
	vec2 tex_size = max(u_meshParams[11].yz, vec2(1.0, 1.0));
	vec2 across = dFdx(uv) * tex_size;
	vec2 down = dFdy(uv) * tex_size;
	float texels = sqrt(max(dot(across, across), dot(down, down)));
	return 1.0 - smoothstep(2.4, 5.5, texels);
}

/*
 * The normal with the detail map's slopes laid on it. The map has no tangents: the frame comes from how the place in the
 * view and the texture coordinates change from pixel to pixel. vpos and vnorm are in view axes (x right, y up, z near).
 */
vec3 Mesh_Detail_Normal(vec3 wnorm, vec3 vnorm, vec3 vpos, vec2 uv, vec2 rg, float weight)
{
	vec3 p1 = dFdx(vpos);
	vec3 p2 = dFdy(vpos);
	vec2 t1 = dFdx(uv);
	vec2 t2 = dFdy(uv);
	vec3 c1 = cross(p2, vnorm);
	vec3 c2 = cross(vnorm, p1);
	vec3 tu = c1 * t1.x + c2 * t2.x;
	vec3 tv = c1 * t1.y + c2 * t2.y;
	float len2 = max(dot(tu, tu), dot(tv, tv));
	vec2 xy = (rg * 255.0 - 128.0) / 127.0 * weight;
	if (len2 < 1.0e-20) {
		return wnorm;
	}
	// Screen rows run down on some backends and up on others.
	float side = (dot(cross(p1, p2), vnorm) < 0.0) ? -1.0 : 1.0;
	vec3 d = (tu * xy.x + tv * xy.y) * (side / sqrt(len2));
	float ry = 0.5 * d.y - 0.86602540 * d.z;
	vec3 wd = vec3(0.70710678 * (d.x - ry), 0.70710678 * (d.x + ry), 0.86602540 * d.y + 0.5 * d.z);
	return normalize(wnorm * sqrt(max(1.0 - dot(xy, xy), 0.04)) + wd);
}

/*
 * Mesh_Lit for a model with a detail map. Paint: the same shade with a broader sheen. Metal: a stronger highlight in its
 * own colour, and part of its light is the sky above and the ground below mirrored in it.
 */
vec3 Mesh_Lit_Detail(vec3 wnorm, vec4 alb, vec4 msk, float metal, float weight, float height, float shadow_vis)
{
	vec3 to_viewer = vec3(0.6123724, -0.6123724, 0.5);
	float rough = clamp(msk.b + 0.12 * (1.0 - weight), 0.08, 0.95);
	if (u_meshParams[24].x > 0.005) {
		float up_wet = smoothstep(0.35, 0.85, wnorm.z) * mix(0.25, 1.0, smoothstep(0.35, 0.95, msk.a));
		rough = mix(rough, min(rough, 0.22), clamp(u_meshParams[24].x * up_wet * 0.75, 0.0, 1.0));
	}
	float ao = mix(0.50, 1.0, msk.a) * Mesh_Contact_AO(wnorm, height);

	vec3 base = mix(alb.rgb, Mesh_Ramp(dot(alb.rgb, vec3(0.299, 0.587, 0.114))), msk.r);

	float shade = Mesh_Key_Lit(wnorm, shadow_vis) / Mesh_Key(to_viewer);
	vec3 k = Mesh_Contrast(shade);
	vec3 diff_k = k;
	if (u_meshParams[23].w > 0.5) {
		float shadow_side = 1.0 - clamp(dot(wnorm, u_meshParams[3].xyz), 0.0, 1.0) * shadow_vis;
		vec3 hemi = mix(vec3(1.03, 1.00, 0.96), vec3(0.96, 0.99, 1.05), clamp(wnorm.z * 0.5 + 0.5, 0.0, 1.0));
		diff_k *= mix(vec3(1.0, 1.0, 1.0), hemi, 0.55 * shadow_side);
	}

	float ndh = max(dot(wnorm, normalize(u_meshParams[3].xyz + to_viewer)), 0.0);
	vec3 sun = u_meshParams[9].rgb * u_meshParams[3].w * mix(1.0, shadow_vis, 0.90);
	vec3 paint = base * diff_k + sun * Mesh_Sheen(base) * (pow(ndh, mix(36.0, 5.0, rough)) * (1.0 - rough) * 0.30);

	float up = 2.0 * dot(wnorm, to_viewer) * wnorm.z - to_viewer.z;		// The mirrored view's climb.
	vec3 mirrored = mix(vec3(0.46, 0.41, 0.34), vec3(1.10, 1.14, 1.20), smoothstep(-0.45, 0.70, up));
	vec3 steel = base * (k * 0.5 + mirrored * 0.5) + (base * 0.8 + 0.2) * sun * (pow(ndh, mix(150.0, 9.0, rough)) * mix(1.5, 0.15, rough));

	vec3 lit = mix(paint, steel, metal) * ao * u_meshParams[2].rgb;
	return clamp(max(lit, alb.rgb * (msk.g * 1.15 * u_meshParams[23].z)), vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
}

/*
 * Live surface weathering on 3D meshes using true world normals (wetness, dust, snow dusting,
 * and ion-storm crackle). Applied after Mesh_Burnt and before Mesh_Overlay; callers restore
 * bright fixtures/windows afterward so emissives stay vivid through weather.
 */
vec3 Mesh_Weather(vec3 color, vec3 wnorm, vec4 msk, float metal, float night_emis, vec2 px, vec3 part)
{
	vec4 wx = u_meshParams[24];
	float ion_arc = u_meshParams[25].z;
	float ion_edge = u_meshParams[26].w;
	if (wx.x + wx.z + wx.w + ion_arc + ion_edge <= 0.001) {
		return color;
	}
	float up = smoothstep(0.35, 0.85, wnorm.z) * mix(0.25, 1.0, smoothstep(0.35, 0.95, msk.a));
	float film = 1.0 - msk.r * 0.65;
	float no_snow = smoothstep(0.08, 0.30, max(msk.g * u_meshParams[23].z, night_emis));
	float cell_lit = dot(u_meshParams[2].rgb, vec3(0.299, 0.587, 0.114));
	float amb = min(u_meshParams[25].x, cell_lit);
	float lum = dot(color, vec3(0.299, 0.587, 0.114));
	float lit_level = amb * (0.55 + 0.45 * clamp(2.0 * lum / max(amb, 0.05), 0.0, 1.0));

	if (wx.x > 0.001) {
		float wet = wx.x * film;
		float sheen_mod = mix(0.65, 1.35, 1.0 - clamp(msk.b, 0.08, 0.95)) * mix(0.35, 1.0, msk.a);
		color = max(mix(vec3(lum, lum, lum), color, 1.0 + 0.12 * wet), vec3(0.0, 0.0, 0.0)) * (1.0 - 0.07 * wet);
		float flick = 1.0 + 0.50 * wx.y * sin(px.x * 1.7 + px.y * 2.3 + u_meshParams[25].y * 0.9);
		color += vec3(0.80, 0.88, 1.0) * (0.10 * wet * up * sheen_mod * lit_level * flick);
	}
	if (wx.w > 0.001) {
		float dust = wx.w * 0.30 * film * mix(0.45, 1.0, up) * (1.0 - 0.65 * no_snow);
		color = mix(color, vec3(0.66, 0.55, 0.40) * u_meshParams[26].rgb * lit_level, dust);
	}
	if (wx.z > 0.001) {
		float grain = Mesh_Noise(part.xy * 0.55 + part.z * vec2(0.31, 0.53));
		float snow = wx.z * 0.55 * film * up * (1.0 - no_snow) * (1.0 - 0.25 * grain);
		color = mix(color, vec3(0.76, 0.80, 0.86) * u_meshParams[26].rgb * lit_level, snow);
	}
	if (ion_arc > 0.001 || ion_edge > 0.001) {
		float ion_seed = u_meshParams[25].w;
		float jit = mod(floor(u_meshParams[27].w * 24.0), 512.0) + ion_seed * 97.0;
		float metal_w = (0.35 + 0.65 * max(metal, 1.0 - clamp(msk.b, 0.08, 0.95))) * film;
		if (ion_edge > 0.001) {
			vec3 to_viewer = vec3(0.6123724, -0.6123724, 0.5);
			float rim = pow(1.0 - clamp(dot(wnorm, to_viewer), 0.0, 1.0), 2.2);
			float flicker = smoothstep(0.68, 0.96, Mesh_Hash(floor(px / 3.0) + vec2(jit * 1.7, ion_seed * 31.0)));
			color += u_meshParams[27].rgb * (ion_edge * metal_w * rim * flicker);
		}
		if (ion_arc > 0.001) {
			vec2 arc_c = vec2(fract(ion_seed * 7.31 + 0.13) - 0.5, fract(ion_seed * 3.17 + 0.71) - 0.5) * 18.0;
			float arc_a = 6.2831853 * fract(ion_seed * 5.77) + (Mesh_Hash(vec2(jit, 17.0)) - 0.5) * 0.8;
			vec2 arc_d = vec2(cos(arc_a), sin(arc_a));
			vec2 arc_r = px - arc_c;
			float along = dot(arc_r, arc_d);
			float knot = floor(along / 3.0);
			float t = fract(along / 3.0);
			float z0 = Mesh_Hash(vec2(knot + jit * 7.0, 53.0)) - 0.5;
			float z1 = Mesh_Hash(vec2(knot + 1.0 + jit * 7.0, 53.0)) - 0.5;
			float across = abs(dot(arc_r, vec2(-arc_d.y, arc_d.x)) - mix(z0, z1, t) * 4.5);
			float span = 1.0 - smoothstep(6.0, 10.0, abs(along));
			float core = (1.0 - smoothstep(0.35, 1.05, across)) * span;
			float halo = (1.0 - smoothstep(0.5, 3.0, across)) * span;
			color += (u_meshParams[27].rgb * halo * 0.45 + vec3(1.0, 1.0, 1.0) * core) * (ion_arc * metal_w);
		}
	}
	return clamp(color, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
}
