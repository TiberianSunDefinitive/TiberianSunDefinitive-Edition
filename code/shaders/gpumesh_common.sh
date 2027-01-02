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
 *  [5]  1 / tactical size, tactical view's top left / scene size; shadow: z = 1 when textures are stored bottom up, w = 1 with the terrain's depth in s_meshDrawn,
 *       2 when it falls on that ground alone
 *  [6]  1 / scene size, sub-pixel offset of this sample (screen px)
 *  [7]  clip x0, y0, x1, y1 (tactical px)
 *  [8]  depth scale and offset (zoom pass), sample number, sample count; world pass: z = 1 tests the pixel's own key
 *  [9]  sun colour rgb (luma 1), mip bias
 *  [10] shadow: darkness, edge width (px), nodes; w = 1 when the G-buffer holds this frame's mesh marks. Material and zoom pass: x = 1 with s_meshDrawn
 *  [11] detail map (s_meshDetail): 1 when the model has one, its width and height in texels, w = base elevation in mesh units (shadow map)
 *  [12] belts: how far the left and the right one's links are on their way to the next one's place, 0 .. 1; a bridge: y the height of its
 *       road (gpumesh.h, UprightTo), w 1 + UprightRise; w below 0: an animal (Mesh_Shine), below -3.5 what it has under water (fs_gpumesh.sc)
 *  [13] a Horde Defence unit's Tiberium look: tint, glow of this moment, phase, clock (seconds); all 0 without it
 *  [14] waterline: its height over the base (px), clip code (above 0.5: nothing below code - 10 px is drawn), wet sheen, foam depth (px)
 *  [15] shadow: upward normal of the ground it falls on (mesh world axes); z = 0 is level ground, or the ground's own faces: then xy is
 *       how far along the light (px right, px down) the outline has what falls on ground a unit higher; w how high its caster reaches (px).
 *       Zoom pass: the draw point's depth key from the middle of those in view, depth per key. w: a tree's stress; a building that goes
 *       up: how far its baked shade still waits (0..1)
 *  [16] xyz: wreck burn strength, pattern seed and dissolved share. w: signed LOD dither (+t incoming, -t outgoing, 0 off)
 *  [17] the ground, or the water, that a wreck or a machine goes into: abc dot (px from the draw point xy, mesh height) + d below 0 is under
 *       it and not drawn; all 0 cuts nothing
 *  [18] a Carryall or what is under it: weight, rows nearer than the upright plane through the draw point, ground clearance; all 0 for
 *       any other. A building: y = 1 opens the ground over what of it lies lower (depth pass), w how many lamps it has
 *  [19] a machine shown as a picture (gpumesh.cpp, Submit_Tiles): how much of it shows, its lowest row, how much nearer it is than its
 *       rows say (depth keys), and how far from its middle a 1x pixel is read four times (px). Colour pass: the box in which mode 12 has
 *       drawn the model's edge, lowest and highest x and y in mesh units. Mode 12: x how much nearer the edge is than its height says
 *       (depth keys). Material pass: w = 1 for a bridge
 *  [20] the pictures' texture: its share of a tactical pixel, what is added to the place then xy, one pixel of the world. In the colour, the
 *       material and the zoom pass x is above 0 when the model's colour is read from its picture; in the zoom pass w is how much of it
 *  [21] its cloak: phase, strength, share of the bent picture; and in the zoom pass 1 to add, -1 to take off
 *  [22] the cloak's look (gpupost.h GpuCloakLook): ripple and bend (px per strength), wave number, speed
 *  [23] building controls: x has night window map, y night window strength (0..1), z fixture scale (0..1), w is building (1 = exact own_key & MAT_STRUCTURE,
 *       2 + how far it is night: a large Tiberium crystal, Mesh_Shown)
 *  [24] weather films: x wet (heat-dried), y falling rain, z snow (heat-melted/no_snow), w dust
 *  [25] weather meta: x ambient light level, y clock (game frames), z ion arc level, w ion seed
 *  [26] weather tint: xyz scene weather tint rgb, w ion rim edge level
 *  [27] ion sheen: xyz spark/rim sheen rgb, w ion clock (game seconds)
 *  [28] xyz: 1 / the world's grade (gpupost.h GpuPost_World_Grade), w: east roof (+1), south roof (-1), dry cliff (2), coast (3), or none
 *
 * Mode 11 draws a bridge upside down, as the water under it shows it (gpumesh.cpp, GpuMesh_Submit_Mirror): [2].w is then the height
 * level its ground lies at, and the alpha is MESH_MIRROR_ALPHA. Mode 12 is a model's outline, taken from its picture (fs_gpumesh.sc),
 * and mode 13 copies the depth of the bare terrain, which mode 6 lays the shadows on. Mode 14 is the outline of an enemy that is sensed
 * under the ground (fs_gpumesh_zoom.sc).
 * u_meshShadow  [0..2] affine rows mapping isotropic (Wx, Wy, Wz, 1) to shadow (su, sv, sd); [3] active mode (0 off, 1 top-left, 2 flip-V), 1/size, texel_world, base_bias
 * u_meshRamp  the house colour ramp of the unit's sprite drawer (palette entries 31 .. 16), darkest first
 * u_meshLamps  two for each lamp of a building (gpumesh.h GpuMeshLamp): its place on the posed model, 100 * kind + radius; its light rgb and
 *              its level, or how far a ring is closed or a beam has come round. A glass has the share of blue under it, its sag, a clock
 *              (seconds) and how full the tank is
 */
#include "crystal_night.sh"

uniform vec4 u_meshParams[29];
uniform vec4 u_meshShadow[4];
uniform vec4 u_meshRamp[16];
uniform vec4 u_meshLamps[192];

/*
 * World G-buffer alpha: class 5 (vehicles, 160) with a bit that says a mesh drew it, and in the four bits above that how far
 * something without a depth of its own (fire, an animation) lies over the mesh in the 1x picture: 161, 163 .. 191. A bridge has the
 * even marks, 162 .. 190: the water does not look for it in the picture (fs_waterfx.sc Refl_Bridge).
 */
#define MESH_MATERIAL 161.0

#define MESH_MIRROR_ALPHA (254.0 / 255.0)

#define CRYSTAL_SOIL 0.45		// What the soil round a Tiberium crystal keeps of its brightness at full night (spritefx.h GpuCrystalLook::SOIL).

// A pixel of a model's picture that is covered this far counts as all of it. Less is its outline.
#define MESH_WHOLE 0.8

#define MESH_MEAN_SHADE 0.84
#define MESH_SHEEN_COLOUR 0.7

bool Is_Mesh_Mark(float mark)
{
	return mark > 160.5 && mark < 191.5;
}

float Mesh_Covered(float mark)
{
	return Is_Mesh_Mark(mark) ? floor((mark - MESH_MATERIAL) * 0.5 + 0.01) / 15.0 : 0.0;
}

// How much nearer than the ground its pixel would show a point this high over the model's base is, in depth keys: rows of the ground.
float Mesh_Key_Lift(float z)
{
	// A road to drive on (gpumesh.h, Upright) is as near as the ground straight under it; what stands on it (UprightTo) sorts by its own height over the road.
	bool upright = u_meshParams[12].w > 0.5 && u_meshParams[12].z == 0.0;
	float over = (u_meshParams[12].y > 0.0) ? max(z - u_meshParams[12].y, 0.0) : 0.0;
	// A low one (UprightRise) is as near as the ground its own pixel would show, a hair nearer the higher.
	float level = 0.95 * clamp(z, 0.0, max(u_meshParams[12].w - 1.0, 0.0));
	return upright ? 0.86602540 * (z - level) + 0.28867513 * over : 1.15470054 * z;
}

bool Mesh_Clipped(vec2 tact_px)
{
	vec4 r = u_meshParams[7];
	return tact_px.x < r.x || tact_px.y < r.y || tact_px.x >= r.z || tact_px.y >= r.w;
}

bool Mesh_Lod_Dither_Clip(vec2 frag_xy, float dither)
{
	if (abs(dither) <= 0.001) {
		return false;
	}
	float ign = fract(52.9829189 * fract(dot(floor(frag_xy), vec2(0.06711056, 0.00583715))));
	return (dither > 0.0) ? (ign >= dither) : (ign < -dither);
}

// Is this point of a plant cut away? shine: v_texcoord3.w. A stain on the ground (below 0) has no edge: crumbs of it lie as densely as its picture says, each in its own place.
bool Plant_Cut(float alpha, float shine, vec2 px)
{
	if (shine >= 0.0) {
		return alpha < 0.34 + 0.33 * u_meshParams[15].w;
	}
	vec2 crumb = floor(px * 4.0);
	vec2 clod = floor(px * 1.6);
	float grain = 0.6 * fract(sin(dot(crumb, vec2(12.9898, 78.233))) * 43758.5453) + 0.4 * fract(sin(dot(clod, vec2(39.3468, 11.135))) * 24634.6345);
	return alpha < 0.03 + 0.94 * grain;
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

// The depth key of a row of the upright picture (meshvehicle.h, Card_Key).
float Card_Key(float y)
{
	return u_meshParams[1].x - u_meshParams[19].z - u_meshParams[19].y - (u_meshParams[19].y - y) / 3.0;
}

float Mesh_Hash(vec2 p)
{
	return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

// "precise" on the corners: see water_common.sh Wc_Hash. Not in Mesh_Hash too, or the D3D11 compiler gives up on fs_gpumesh.
float Mesh_Noise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = p - i;
	vec2 u = f * f * (3.0 - 2.0 * f);
	precise vec2 ib = i + vec2(1.0, 0.0);
	precise vec2 ic = i + vec2(0.0, 1.0);
	precise vec2 id = i + vec2(1.0, 1.0);
	return mix(mix(Mesh_Hash(i), Mesh_Hash(ib), u.x), mix(Mesh_Hash(ic), Mesh_Hash(id), u.x), u.y);
}

// Under the ground or the water that a wreck or a machine goes into.
bool Mesh_Buried(vec2 px, float height, vec2 uv)
{
	bool buried = dot(u_meshParams[17].xyz, vec3(px, height)) + u_meshParams[17].w < 0.0;
	// A radius instead of a plane: only the inside seen through the rim opens the ground.
	if (u_meshParams[17].w < 0.0 && dot(u_meshParams[17].xyz, u_meshParams[17].xyz) == 0.0) {
		float radius = length(px * vec2(1.0, 2.0));
		buried = height < -1.1 && radius > -u_meshParams[17].w;
		if (uv.y < 0.25) {
			// Undo the projection of height so the soil edge stays in the model's plane.
			// V carries the original broken contour. Cut it once in the same place in every pass.
			vec2 ground = vec2(px.x, px.y * 2.0 + 1.73205081 * height);
			float bank = Mesh_Noise(ground * 0.36) + 0.4 * Mesh_Noise(ground * 0.93);
			buried = buried || uv.y < 0.036 + bank * 0.020 || length(ground) > 48.0 - 4.0 * bank;
		}
	}
	return buried;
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
		float non_top = 1.0 - smoothstep(0.45, 0.85, wnorm.z);
		float low = 1.0 - smoothstep(0.0, 2.2, max(height, 0.0));
		return 1.0 - 0.14 * non_top * low;
	}
	float wall = 1.0 - smoothstep(0.55, 0.85, abs(wnorm.z));
	float low = 1.0 - smoothstep(0.0, 3.5, max(height, 0.0));
	return 1.0 - 0.16 * wall * low;
}

// Subtle upper-hemisphere grazing sky/sun rim on 3D vehicles: modulated by roughness/metallic so rubber treads
// and mud stay matte while armor bevels catch a crisp silhouette edge, strictly gated by local cell light.
vec3 Mesh_Vehicle_Rim(vec3 wnorm, vec3 to_viewer, vec3 base, float rough, float metal, float shadow_vis)
{
	if (u_meshParams[23].w > 0.5) {
		return vec3(0.0, 0.0, 0.0);
	}
	float cell_luma = dot(u_meshParams[2].rgb, vec3(0.299, 0.587, 0.114));
	float lit_gate = smoothstep(0.08, 0.35, cell_luma);
	if (lit_gate <= 0.001) {
		return vec3(0.0, 0.0, 0.0);
	}
	float ndv = clamp(dot(wnorm, to_viewer), 0.0, 1.0);
	float fres = pow(1.0 - ndv, 2.6);
	float upper = smoothstep(-0.15, 0.65, wnorm.z);
	float mat_k = clamp((1.0 - rough) * 1.15 + metal * 0.45, 0.0, 1.0) * (1.0 - smoothstep(0.75, 0.94, rough));
	float sun_align = smoothstep(-0.20, 0.80, dot(wnorm, u_meshParams[3].xyz)) * mix(0.25, 1.0, shadow_vis);
	vec3 rim_col = mix(vec3(0.84, 0.91, 1.0) * 0.75, u_meshParams[9].rgb * 1.10, sun_align);
	rim_col = mix(rim_col, rim_col * Mesh_Sheen(base), 0.35 * (1.0 - 0.5 * metal));
	return rim_col * (0.24 * fres * upper * mat_k * lit_gate);
}

// The baked shade is that of the finished building. While it stands open its floor lies in the light.
vec4 Mesh_Open(vec4 msk)
{
	if (u_meshParams[23].w > 0.5) {
		msk.a = mix(msk.a, 1.0, u_meshParams[15].w);
	}
	return msk;
}

// The colour of the paint, the owner's where it is house coloured.
vec3 Mesh_Paint(vec4 alb, vec4 msk)
{
	return mix(alb.rgb, Mesh_Ramp(dot(alb.rgb, vec3(0.299, 0.587, 0.114))), msk.r);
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

	vec3 base = Mesh_Paint(alb, msk);

	float shade = Mesh_Key_Lit(wnorm, shadow_vis) / Mesh_Key(to_viewer);
	vec3 k = Mesh_Contrast(shade);
	if (u_meshParams[23].w > 0.5) {
		float shadow_side = 1.0 - clamp(dot(wnorm, u_meshParams[3].xyz), 0.0, 1.0) * shadow_vis;
		vec3 hemi = mix(vec3(1.03, 1.00, 0.96), vec3(0.96, 0.99, 1.05), clamp(wnorm.z * 0.5 + 0.5, 0.0, 1.0));
		k *= mix(vec3(1.0, 1.0, 1.0), hemi, 0.55 * shadow_side);
	}

	vec3 half_v = normalize(u_meshParams[3].xyz + to_viewer);
	float spec = pow(max(dot(wnorm, half_v), 0.0), mix(64.0, 8.0, rough)) * (1.0 - rough) * 0.40 * u_meshParams[3].w * mix(1.0, shadow_vis, 0.90);

	vec3 rim = Mesh_Vehicle_Rim(wnorm, to_viewer, base, rough, 0.0, shadow_vis);
	vec3 lit = (base * k + u_meshParams[9].rgb * Mesh_Sheen(base) * spec + rim) * ao * u_meshParams[2].rgb;
	// Lamps hold their own brightness however dark the cell, as sprites' emissive pixels do; on the owner's paint they shine in the owner's colour.
	return clamp(max(lit, base * (msk.g * 1.15 * u_meshParams[23].z)), vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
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

// -1 where one looks at the back of a surface, which is lit as the side one sees. vpos and vnorm are in view axes (x right, y up, z near).
float Mesh_Side(vec3 vpos, vec3 vnorm)
{
	vec3 face = cross(dFdx(vpos), dFdy(vpos));
	return (dot(face, vnorm) * face.z < -0.25 * length(face) * abs(face.z)) ? -1.0 : 1.0;
}

// The inside of a building that has come apart: bare and matt, and in none of its paint. side: Mesh_Side.
bool Mesh_Inside(float side)
{
	return side < 0.0 && u_meshParams[23].w > 0.5 && u_meshParams[16].x > 0.0;
}

#define MESH_INSIDE_PAINT vec3(0.200, 0.190, 0.178)
#define MESH_INSIDE_MASK vec4(0.0, 0.0, 0.95, 1.0)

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

	vec3 base = Mesh_Paint(alb, msk);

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

	vec3 rim = Mesh_Vehicle_Rim(wnorm, to_viewer, base, rough, metal, shadow_vis);
	vec3 lit = (mix(paint, steel, metal) + rim) * ao * u_meshParams[2].rgb;
	return clamp(max(lit, base * (msk.g * 1.15 * u_meshParams[23].z)), vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
}

/*
 * What is seen through a pixel of a tank's glass dome: the line of sight goes on to the liquid or, short of it, to the wall behind.
 * d: from the dome's top; r, sag: the dome; look: u_meshLamps. a: how much of the pixel is glass. glow: what the liquid shines by itself.
 */
vec4 Mesh_Tank(vec3 d, float r, vec4 look, inout vec3 glow)
{
	float across = length(d.xy);
	float glass = (1.0 - smoothstep(0.975 * r, r, across)) * (1.0 - smoothstep(0.30, 0.50, abs(d.z + look.y * across * across / (r * r))));
	if (glass <= 0.0) {
		return vec4(0.0, 0.0, 0.0, 0.0);
	}
	float inner = 0.96 * r;
	float deep = 0.46 * r;
	float top = -look.y - deep * (1.0 - 0.94 * look.w);
	float down = max(d.z - top, 0.0) * 2.0;
	vec2 hit = d.xy + vec2(-0.6123724, 0.6123724) * down;
	float wall = length(hit) - inner;
	float wet = (1.0 - smoothstep(-0.25, 0.10, wall)) * smoothstep(0.0, 0.03, look.w);
	vec3 tint = mix(vec3(0.16, 0.92, 0.26), vec3(0.20, 0.46, 1.0), look.x);
	vec2 q = hit * 0.42;
	float swirl = 0.6 * Mesh_Noise(q + vec2(0.11, 0.07) * look.z) + 0.4 * Mesh_Noise(q * 2.3 - vec2(0.09, 0.15) * look.z);
	float edge = 1.0 - smoothstep(0.0, 0.55, abs(wall + 0.35));		// The liquid climbs a little where it meets the wall.
	vec3 liquid = tint * (0.30 + 0.62 * smoothstep(0.28, 0.80, swirl) + 0.30 * edge);
	float near = exp(-0.30 * max(wall, 0.0)) * look.w;
	vec3 steel = vec3(0.085, 0.095, 0.115) + tint * (0.20 * near);
	glow = max(glow, (liquid * (0.55 * wet) + tint * (0.10 * near * (1.0 - wet))) * glass);
	return vec4(mix(steel, liquid, wet), glass);
}

/*
 * A building's lamps at a place on it. lens: the light of the ones the place is a part of, and how wholly it is; glow: what shines there
 * though nothing is painted lit; wash: what falls on it from those around, as a share of its own colour; glass: Mesh_Tank. house: how much
 * of its paint is the owner's.
 */
void Mesh_Lamps(vec4 at, vec3 n, float house, out vec4 lens, out vec4 glass, out vec3 glow, out vec3 wash)
{
	lens = vec4(0.0, 0.0, 0.0, 0.0);
	glass = vec4(0.0, 0.0, 0.0, 0.0);
	glow = vec3(0.0, 0.0, 0.0);
	wash = vec3(0.0, 0.0, 0.0);
	float rx = at.x - u_meshParams[0].x;
	float ry = 1.15470054 * (0.5 * at.z - at.w);
	vec3 place = vec3(0.70710678 * (rx - ry), 0.70710678 * (rx + ry), at.z);
	float day = clamp(dot(u_meshParams[2].rgb, vec3(0.299, 0.587, 0.114)), 0.0, 1.0);
	float dark = 1.0 - 0.65 * day;
	for (int i = 0; i < 96; ++i) {
		if (float(i) > u_meshParams[18].w - 0.5) {
			break;
		}
		vec4 spot = u_meshLamps[i * 2];
		vec4 look = u_meshLamps[i * 2 + 1];
		float kind = floor(spot.w * 0.01);
		float r = spot.w - 100.0 * kind;
		vec3 d = place - spot.xyz;
		float off = length(d);
		float facing = 0.35 + 0.65 * clamp(-dot(n, d) / max(off, 0.2), 0.0, 1.0);
		if (kind < 2.5) {
			bool area = kind > 0.5 && kind < 1.5;
			float held = 1.0 - smoothstep(0.9 * r, 1.3 * r, off);
			vec3 hot = mix(look.rgb, vec3(look.w, look.w, look.w), 0.18 * look.w * look.w);
			lens = vec4(max(lens.rgb, hot * held), max(lens.a, held));
			if (area) {
				wash += look.rgb * (1.5 * (1.0 - smoothstep(0.35 * r, 1.15 * r, off)));
			} else if (kind < 0.5) {
				glow = max(glow, hot * (1.0 - smoothstep(0.25 * r, 0.8 * r, off)));
			}
			float fade = clamp(1.0 - off / (area ? 2.2 * r + 4.0 : 8.0 * r + 6.0), 0.0, 1.0);
			wash += look.rgb * ((area ? 0.22 : 0.30) * dark * facing * fade * fade);
		} else if (kind < 3.5) {
			float band = (1.0 - smoothstep(0.35, 0.80, abs(length(d.xy) - r))) * (1.0 - smoothstep(0.6, 1.4, abs(d.z)));
			// It closes from the far side, the way a clock's hand goes.
			float way = fract(0.375 - atan2(d.y, d.x) / 6.2831853);
			glow = max(glow, look.rgb * (band * mix(1.0, 0.16, smoothstep(look.w - 0.004, look.w + 0.004, way))));
		} else if (kind < 4.5) {
			float lobe = 0.5 + 0.5 * cos(4.0 * (atan2(d.z, d.x) - 6.2831853 * look.w));
			wash += look.rgb * (1.7 * lobe * lobe * lobe * clamp(1.0 - off / r, 0.0, 1.0) * exp(-0.35 * abs(d.y)) * facing);
		} else if (kind < 5.5) {
			glass = max(glass, Mesh_Tank(d, r, look, glow));
		} else if (kind < 6.5) {
			vec2 gap = vec2(max(abs(d.x), abs(d.y)) - r, max(abs(d.z) - 1.3, 0.0));
			glow = max(glow, look.rgb * ((1.0 - smoothstep(0.35, 0.80, abs(gap.x))) * (1.0 - smoothstep(0.0, 0.5, gap.y))));
			float fade = clamp(1.0 - length(gap) / 7.0, 0.0, 1.0);
			wash += look.rgb * (0.55 * dark * fade * fade);
		} else {
			// What stands off a dome, such as its frame, stays dark against it.
			float past = off - r;
			float own = (1.0 - smoothstep(0.30, 0.90, past)) * ((kind < 7.5) ? smoothstep(-2.4, -1.5, past) : house);
			float fade = clamp(1.0 - past / (0.6 * r + 4.0), 0.0, 1.0);
			wash += look.rgb * (1.05 * own + 0.16 * dark * facing * fade * fade * (1.0 - own)) - 0.42 * day * (1.0 - look.w) * own;
		}
	}
}

// What is painted lit, as its own light shines at this moment (v_texcoord3.w): a building's that is out is dark glass. In a wreck all are.
void Mesh_Shine(float shine, inout vec4 alb, inout vec4 msk)
{
	if (u_meshParams[12].w < -0.5) {
		// An animal whose skin parts between its lobes: what is under it, in the place of a house's colours, for it has none.
		// With -2 it lights up in that colour instead.
		float under = clamp(shine - 1.0, 0.0, 1.0);
		alb.rgb = mix(alb.rgb, u_meshRamp[0].rgb, under);
		msk.g = max(msk.g, under * 0.93 * (-1.0 - u_meshParams[12].w));
		shine = 1.0;
	}
	if (u_meshParams[23].w > 0.5) {
		alb.rgb *= 1.0 - 0.72 * smoothstep(0.05, 0.60, msk.g) * (1.0 - clamp(shine, 0.0, 1.0));
	}
	msk.g *= (u_meshParams[16].x > 0.0) ? 0.0 : max(shine, 0.0);
}

/*
 * The hour and the weather tint the finished picture. own: the part of lit that shines by itself; it takes the colour that comes out
 * as its own after that, a warm window at night too.
 */
vec3 Mesh_Own_Light(vec3 lit, vec3 own)
{
	float share = smoothstep(0.5, 1.0, max(own.r, max(own.g, own.b)) / max(max(lit.r, max(lit.g, lit.b)), 0.004));
	vec3 kept = lit * u_meshParams[28].xyz;
	return mix(lit, kept / max(max(kept.r, max(kept.g, kept.b)), 1.0), share);
}


// How much of a place on a Tiberium model is crystal, and not pod or soil. glow: its mask's.
float Crystal_Share(float glow)
{
	return smoothstep(0.02, 0.10, glow);
}


// Crystal_Shine for a share of a place. It keeps its colour through the hour's tint, as in Mesh_Own_Light.
vec3 Crystal_By_Night(vec3 c, float share)
{
	vec3 kept = Crystal_Shine(c) * u_meshParams[28].xyz;
	return mix(c, kept / max(max(kept.r, max(kept.g, kept.b)), 1.0), share);
}


// Mesh_Own_Light for a model that may be a large Tiberium crystal: by night the soil round that one goes down as that of the field does. glow: the mask's.
vec3 Mesh_Shown(vec3 lit, vec3 own, float glow)
{
	if (u_meshParams[23].w < 1.5) {
		return Mesh_Own_Light(lit, own);
	}
	float night = u_meshParams[23].w - 2.0;
	float crystal = Crystal_Share(glow);
	return Crystal_By_Night(lit * (1.0 - (1.0 - CRYSTAL_SOIL) * night * (1.0 - crystal)), night * crystal * min(u_meshParams[23].z, 1.0));
}


// What is painted at a place as the lamps leave it: a lens that is out is dark glass. Answers what shines there.
vec3 Mesh_Lamp_Paint(vec4 lens, vec4 glass, vec3 glow, inout vec4 alb, inout vec4 msk)
{
	float painted = smoothstep(0.05, 0.60, msk.g);
	msk.g *= 1.0 - lens.a;
	alb.rgb = mix(alb.rgb * (1.0 - 0.72 * painted * lens.a), glass.rgb + 0.30 * alb.rgb, glass.a);
	return max(glow, lens.rgb * painted);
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
	float film = 1.0 - msk.r * 0.85;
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
		float dust_opacity = (u_meshParams[23].w < 0.5) ? 0.15 : 0.30;
		float dust = wx.w * dust_opacity * film * mix(0.45, 1.0, up) * (1.0 - 0.65 * no_snow);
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
			precise float knot1 = knot + 1.0;
			precise float at0 = knot + jit * 7.0;
			precise float at1 = knot1 + jit * 7.0;
			float z0 = Mesh_Hash(vec2(at0, 53.0)) - 0.5;
			float z1 = Mesh_Hash(vec2(at1, 53.0)) - 0.5;
			float across = abs(dot(arc_r, vec2(-arc_d.y, arc_d.x)) - mix(z0, z1, t) * 4.5);
			float span = 1.0 - smoothstep(6.0, 10.0, abs(along));
			float core = (1.0 - smoothstep(0.35, 1.05, across)) * span;
			float halo = (1.0 - smoothstep(0.5, 3.0, across)) * span;
			color += (u_meshParams[27].rgb * halo * 0.45 + vec3(1.0, 1.0, 1.0) * core) * (ion_arc * metal_w);
		}
	}
	return clamp(color, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
}
