$input v_texcoord0, v_texcoord1, v_texcoord2, v_texcoord3

#include <bgfx_shader.sh>
#include "water_common.sh"

// One pixel of IsometricTileTypeClass::Draw_Tile:
//   colour = IntensityTranslator[band][index], band = AlphaLightingRemap[shade][alpha buffer]
//   depth  = (u16)(base + z byte), written only where the test (*zptr >= depth) passes.
// The tile atlas is RG8: R = palette index, G = Z byte. The colour table is RG8 holding the
// drawer's 565 values (low byte, high byte), expanded here with bit replication.
SAMPLER2D(s_tileAtlas,  0);
SAMPLER2D(s_lightRt,    1);
SAMPLER2D(s_bandRemap,  2);
SAMPLER2D(s_paletteLut, 3);
// Per-cell water field (gputerrain.cpp, 512 x 512 cells, linear): r shore distance / reach,
// g waterfall churn, b mist proximity, a crater puddles (not used here).
SAMPLER2D(s_waterField, 4);
// Water bodies and currents (gputerrain.cpp Water_Build_Flow, 512 x 512 cells, linear): rg = flow vector
// in ground axes, 128/255 = zero, strength 0..1 (the length; a fall's current and a river's, the stronger),
// b = body class (waterbody.h: 0 narrow stream .. 1 open sea), a = body shape (0 open .. 1 long and thin).
SAMPLER2D(s_waterFlow, 7);
// x flow turbulence (extra wave height at full strength), y flow foam, z foam streak wave number,
// w flow clock (real time in 1/15 s, wrapped at whole cycles).
// [1] x wave height share at the shore line, y shore distance of full waves (cells), z extra wave height at a fall's
// foot, w outward ripple slope; [2] x ripple wave number (radians per cell), y churn reach (cells),
// z and w the blue share of a shore tile's art that is none / all water.
uniform vec4 u_waterFlow[3];
/*
 * Sea state (seastate.h, gputerrain.h GpuWaterLook SEA_*); every term is 0 at sea state 0.
 *   [0] extra wave time, sea state 0..1, chop wave number, chop height
 *   [1] chop stretch, chop speed, gust patchiness, body class low
 *   [2] body class high, river share, whitecap start, whitecap full
 *   [3] whitecap opacity, darkening, desaturation, caustic loss
 *   [4] deeper tint, glint dulling, sheen dulling, spray
 *   [5] shore foam gain, shore reach gain, shore width gain, whitecap slope bias
 *   [6] lightning flash 0..1, ion storm 0..1, ion tint share, flash gain
 *   [7] storm tint rgb, streak wave number across the wind
 *   [8] streak wave number along the wind, streak speed, wave A and B height gain, unused
 *   [9] wave A and B height share on the smallest water, analysis view (1 tints by class and draws arrows), unused
 */
uniform vec4 u_sea[10];

// xy = 1 / colour table size, zw = 1 / tile atlas size.
uniform vec4 u_lutParams;
// w = colour mode: 0 parity (RG8 565 table, R8 integer bands), 1 true colour (BGRA8 table at
// 8 bits per channel, R32F band before rounding; light and level interpolated).
uniform vec4 u_terrainParams;
/*
 * Straight map edge (shroudfx.cpp ShroudFX_Map_Clip_Params): u_edgeBox is the edge box in absolute world pixels
 * (left, right, top, bottom), u_edgeFade.x 1 when it applies. The map ends on it: no ground is drawn past it,
 * whatever the tile, its extra image or the cell it belongs to. Cells outside the playable map are not drawn at all
 * (gputerrain.cpp), so nothing of them can stand in front of it.
 */
uniform vec4 u_edgeBox;
uniform vec4 u_edgeFade;
/*
 * Layered water (gputerrain.h GpuWaterLook, docs/gpu_water_stealth.md section 3). v_texcoord2.w
 * is the surface kind (1 on a water cell's diamond); v_texcoord3.xy its map position in cells.
 * Layers over the lit art: depth tint, caustics, wave shading and sky, sun glints, shore foam
 * and waterfall churn.
 *   [0] clock (game frames), TacPixelX, TacPixelY, on
 *   [1] wind x, wind y (ground, unit), falling rain 0..1, night 0..1
 *   [2] wave A: wave number, stretch, speed, height
 *   [3] wave B: wave number, angle, speed, height
 *   [4] rain roughness, ring slope, ring density, art ripple px
 *   [5] ring cell, ring radius, ring rate, water mark (world alpha)
 *   [6] wave shade, sky reflect, sky sheen, sheen sharpness
 *   [7] sun glint, glint sharpness, nominal lum, snow theatre
 *   [8] tint share, shallow distance, deep distance, field reach (cells)
 *   [9] shallow tint rgb, shore lo
 *   [10] deep tint rgb, shore hi
 *   [11] caustic, caustic wave number, caustic speed, caustic sharpness
 *   [12] caustic depth, foam, foam near, foam reach
 *   [13] foam width, foam rate, second line, second line gap
 *   [14] foam break-up wave number, fall churn, flow distance (ground px per cycle), wetness 0..1
 *   [15] fall rain boost, field on, flow cycle (1/15 s), flow field on
 */
uniform vec4 u_water[16];
/*
 * Wet pavement (gputerrain.h GpuSurfaceLook PAVE_*, docs/gpu_weather_surfaces.md section 2).
 * v_texcoord2.w = the paved code (above every water code) on a paved diamond while surfaces are
 * wet. The view offset is u_water[0].yz.
 *   [0] wetness 0..1 (0: off), falling rain 0..1, clock (game frames), world alpha mark
 *   [1] darken, saturate, sky sheen, sheen kept between puddles
 *   [2] puddle wave number, rain shimmer, shimmer speed, paved code
 */
uniform vec4 u_pave[3];

/*
 * Ground shading (gputerrain.h GpuGroundLook, docs/gpu_ground_shading.md). v_texcoord2.w holds the
 * tile's ground class as kind 2 + class (up to 17); v_texcoord3.xy its map position in cells.
 * s_tibField: the per-cell ground field, RGBA8, 512 x 512, linear: r Tiberium and vein proximity,
 * g the class's plain share, b ice, a cracked ice. Plain and ice effects are weighted by
 * smoothstep(0.5, 1, g or b), which is 0 on every edge shared with a cell of another class.
 *   [0]  clock (game frames), wind x, wind y, storm 0..1
 *   [1]  night 0..1, unused, grass on, ground on
 *   [2]  relief gain, relief max, light x, light y
 *   [3]  relief y squash, grass band phase (radians, wrapped), gust speed (ground px per frame), unused
 *   [4]  grass wave number, speed, swing, gust scale
 *   [5]  shimmer scale, shimmer speed, shimmer swing, storm swing share
 *   [6]  green lo, green hi, band warp, storm speed share
 *   [7]  live sheen, sheen scale, glow, pulse speed
 *   [8]  pulse scale, glow share by day, visible lo, visible hi
 *   [9]  tint scale, tint bright, tint warm, tint drift
 *   [10] damp darken, damp near, damp far, damp saturate
 *   [11] tib desaturate, tib darken, tib field on, damp field on
 *   [12] sick tint rgb, mist reach (cells)
 *   [13] live darken, live saturate, live sheen drift (noise units per frame), crystal glow level 0..1 (the Developer page's Tiberium level)
 * u_gclassA[class]: relief, grass, grass masked, plain.  u_gclassB[class]: living, glow rgb.
 */
SAMPLER2D(s_tibField, 5);
uniform vec4 u_ground[14];
uniform vec4 u_gclassA[16];
uniform vec4 u_gclassB[16];
// Ice (kinds 16 and 17): [0] sheen, scale, speed, storm gain; [1] tint, tint scale, ripple, ripple scale;
// [2] glint, craquelure, cracked tint share, cracked ripple gain.
uniform vec4 u_ice[3];
// Grass blades (GROUND_GREEN, GROUND_LAT_GREEN; gputerrain.h GpuGroundLook BLADE_*, docs/gpu_ground_shading.md 3):
// [0] sway pixels, sway tuft variation, sway storm gain, reduce flashes (1: no pixel sway, no shimmer);
// [1] sheen, sheen lo, sheen hi, night loss; [2] depth, depth max, crest share, unused;
// [3] wet darken, wet saturate, wet sheen gain, wet sway loss.
uniform vec4 u_grass[4];

/*
 * Ground variation (gputerrain.h GpuGroundLook VAR_*, docs/gpu_ground_shading.md, Ground variation). Every term is a
 * function of the cell position and the map seed, never of time. Class tables by ground class:
 * u_gvarA bright, sat, hue, detail strength (already scaled by the Developer page and the snow theatre);
 * u_gvarB detail channel weights; u_gvarC scatter density, scatter kind.
 *   [0] on, macro wave number near, far, far share
 *   [1] seed x, seed y (cells), 1 / cells per detail repeat, detail on
 *   [2] scatter sub-cells per cell, scatter fade lo, hi, ao
 *   [3] scatter softness, snow theatre, look scale, unused
 *   [4] wear, wear desaturation, cliff foot darkening, cliff foot saturation
 *   [5] cliff foot full at, unused, unused, unused
 */
SAMPLER2D(s_gvarDetail, 11);
uniform vec4 u_gvar[6];
uniform vec4 u_gvarA[16];
uniform vec4 u_gvarB[16];
uniform vec4 u_gvarC[16];

/*
 * Material (gpumaterial.h GpuMaterialLook, docs/gpu_material_maps.md sections 3 and 5a).
 * Second output: the partial G-buffer, RGBA8: ground normal x (screen right) and y (toward the
 * viewer) as 128 + 127 n, the depth key's low byte (the light pass checks it against the world
 * depth: a sprite that wrote depth over the ground hides the ground normal), material 1 x 32.
 * Water writes no data (0). The colour output is unchanged by all of it except the darkening.
 *   u_matGround[0]: normal on, relief tilt, level height per cell width, darkening on
 *   u_matGround[1]: darkening most, darkening full at, unused, unused
 *   u_ramp[ramp]: the four corner heights in levels, map corners (0,0) (1,0) (1,1) (0,1).
 * s_aoField: per-cell ambient darkening 0..1 (gputerrain.cpp Ao_Update_Field), R8 512 x 512.
 * v_texcoord2.z: flags 1 depth tested, 2 extra image, 4 x the tile's ramp type (diamonds).
 */
SAMPLER2D(s_aoField, 6);
uniform vec4 u_matGround[2];
uniform vec4 u_ramp[21];

/*
 * Cell light field (gputerrain.cpp Cell_Light_Begin, docs/gpu_ground_shading.md section 9). True
 * colour only. Every tile is drawn through the base drawer's table; s_cellLight holds per cell
 * the tint of the cell's own drawer over the base drawer's (rgb) and its shade row (a), point
 * sampled; s_cellHeight its height in levels (255: not written). A ground diamond blends the four
 * cells around the pixel bilinearly between cell centres, leaving out cells two or more levels
 * above or below its own (no light across a cliff); an extra image takes its own cell's light.
 * v_texcoord3.zw is the tile's cell. u_cellLight: x on, y the base table's row with a level
 * scale of one, z 1 / field size.
 */
SAMPLER2D(s_cellLight, 8);
SAMPLER2D(s_cellHeight, 9);
uniform vec4 u_cellLight;

/*
 * Blended ground (gputerrain.cpp Lat_*, latblend.h, docs/gpu_ground_shading.md, Blended ground). s_latField, RGBA16,
 * 512 x 512, point: per open ground cell the atlas position of the diamond it drew (r, g), its share mask slot in the
 * high byte of b and a code (a: the ground class in the low four bits, 16 open, 64 transition piece, the group from
 * bit 8). A cell that is not open ground holds only the group it stands in for, from bit 8 of a. s_latMask, R8,
 * 16 x 16 slots of one diamond, point: the share of each pixel of a transition piece that is its family's ground
 * (LatBlend::Piece_Shares); the rest is clear ground. s_latWide, RGBA8, bilinear, one image 1024 x 1536
 * (LatBlend::CoverMap): rows 0 to 1023 are the fine field, two texels a cell: each family's coverage smoothed over
 * about a cell and levelled so a half share holds the painted area: sand (r), rough ground (g), green ground (b),
 * crystal ground (a above 128 / 255) or mold ground (a below it); clear ground is the rest. Below it two squares of
 * one texel a cell: the same channels for the ground round a place, then (b) how much of the redrawn border a small
 * patch takes (the rest stays its painted art). s_latNoise, RG8, 256 x 256, repeating, bilinear: noise, eight texels
 * to a wave (LatBlend::Noise_Fill). Groups: 1 clear, 2 sand, 3 rough, 4 green, 5 crystal, 6 mold.
 * An open ground pixel reads the fine field at its map position bent by noise fixed to the map (sand and rough
 * ground; the families that keep a share of their painted ground are read in place), mixes each family with that
 * share (u_latBlend [4], [5]), pushes each partial share with blotch noise that is
 * round on the screen, and takes a share of every group within a band of the highest (LatBlend::Shares_At): a
 * border leaves the cell grid and is an irregular, blotchy fringe, the same between two families as between a
 * family and clear ground, and three or four grounds share a corner. Its own classic ground is drawn with its own
 * art, any other with that group's plain tile at the pixel's own position. The fringe tone the pieces are painted
 * with is laid along the new border from u_latFringe, coming and going with its own noise. Sand, rough and clear
 * ground are also drawn toward the mean tone of the earth round them, at a border only, and rough ground gets a
 * slow tint that fades out toward its border.
 * In the snow theatre groups 2 and 4 are rock and grey ground, whose pieces are painted as wide soft fades ([5].w):
 * their cells keep their art and neither is drawn anywhere else. Rough ground beside them runs up to their painted
 * ground: their coverage counts as rough ground's where rough ground is near, and in their own cells rough ground
 * takes the part of a pixel that the painted share leaves.
 * u_latBlend: [0] on, unused, the bend's first wave number per cell, the wave number step to its second octave;
 * [1] the two shift amplitudes in cells, the blotch noise's push and its pixels a wave; [2] the share above which a
 * piece's pixel keeps its art away from the border, how fast the push grows as a share leaves none or all, the
 * swing of the tint's extra octave; [3] the fringe's strength, how much it comes and goes, the pixels a wave of
 * that, the rough tint's swing; [4] the share of its painted ground that sand, rough, green and crystal ground
 * keep; [5] the same for mold ground, then the difference between painted and smoothed share at which a family
 * begins to keep more of its painted ground and the one at which it keeps all of it, then 1 where groups 2 and 4
 * are painted families.
 * u_latPlain: [2 g] and [2 g + 1] the atlas positions of four plain tiles of group g; [14] and [15] the ground
 * class of each group's plain tile (-1: none).
 * u_latTone: [g] the mean colour of group g's plain tiles and its band; [7] the tone drift of clear, sand and rough.
 * u_latFringe: [2 (g - 2)] and [2 (g - 2) + 1] the painted tone of family g by its share of the pixel, eight steps.
 */
SAMPLER2D(s_latField, 10);
SAMPLER2D(s_latMask, 13);
SAMPLER2D(s_latWide, 14);
SAMPLER2D(s_latNoise, 15);
uniform vec4 u_latBlend[6];
uniform vec4 u_latPlain[16];
uniform vec4 u_latTone[8];
uniform vec4 u_latFringe[10];

/*
 * Sun shadow from the ground's own heights (sunshadow.h, docs/gpu_lighting.md section 27). s_sunOcc is the light pass's
 * occluder map, RGBA16, 512 x 512, one value per cell: B the ground height alone, leptons x 16, zero under shroud and
 * off the map. u_sunShadow: [0] on, direction to the sun (map x, y); [1] shadow length per height now and at the
 * reference sun, darkness now and at the reference; [2] first sample and step (leptons), bias, edge half width.
 */
SAMPLER2D(s_sunOcc, 12);
uniform vec4 u_sunShadow[3];

float Sun_Height(vec2 cells)
{
	return texture2DLod(s_sunOcc, cells * (1.0 / 512.0), 0.0).b * (65535.0 / 16.0);
}

// The steepest slope up toward the sun from a pixel (sunshadow.h Horizon_Slope).
float Sun_Horizon_Slope(vec2 p, float own_h)
{
	// The field holds zero for a cell the shroud test hides (a raised cell at the map's top rows is judged by the cell it appears over). The tile is drawn all the same, and with its height read as zero the ground beside it would stand up as an occluder: own_h, the tile's own height in leptons, is the least its ground is.
	float h0 = max(Sun_Height(floor(p) + 0.5), own_h);
	float best = 0.0;
	for (int i = 0; i < 10; ++i) {
		float d = u_sunShadow[2].x + u_sunShadow[2].y * float(i);
		float h = Sun_Height(p + u_sunShadow[0].yz * (d * (1.0 / 256.0)));
		best = max(best, (h - h0 - u_sunShadow[2].z) / d);
	}
	return best;
}

float Lat_Code(vec4 t)
{
	return floor(t.a * 65535.0 + 0.5);
}

float Lat_Bit(float code, float bit)
{
	return step(0.5, mod(floor(code / bit), 2.0));
}

// One octave of the noise at q (waves): two values -1 to 1 (LatBlend::Noise_Octave).
vec2 Lat_Octave(vec2 q)
{
	return (texture2DLod(s_latNoise, q * (1.0 / 32.0), 0.0).rg * 255.0 - 128.0) * (1.0 / 127.0);
}

// The coverage of groups 1 to 3 (lo) and 4 to 6 (hi) from a texel of the wide or fine field (LatBlend::Cover_Decode).
void Lat_Cover(vec4 t, out vec3 lo, out vec3 hi)
{
	float a = t.a * 255.0 - 128.0;
	hi = vec3(t.b, max(a, 0.0) / 127.0, max(-a, 0.0) / 127.0);
	lo = vec3(max(1.0 - t.r - t.g - hi.x - hi.y - hi.z, 0.0), t.r, t.g);
}

float Lat_Get(vec3 lo, vec3 hi, float g)
{
	return g < 3.5 ? (g < 1.5 ? lo.x : (g < 2.5 ? lo.y : lo.z)) : (g < 4.5 ? hi.x : (g < 5.5 ? hi.y : hi.z));
}

// The share of each group from its coverage (LatBlend::Weights).
void Lat_Weights(inout vec3 lo, inout vec3 hi)
{
	vec3 blo = vec3(u_latTone[1].a, u_latTone[2].a, u_latTone[3].a);
	vec3 bhi = vec3(u_latTone[4].a, u_latTone[5].a, u_latTone[6].a);
	float m = max(max(lo.x, max(lo.y, lo.z)), max(hi.x, max(hi.y, hi.z)));
	vec3 tlo = step(vec3(m, m, m), lo) * blo;
	vec3 thi = step(vec3(m, m, m), hi) * bhi;
	float btop = max(max(tlo.x, max(tlo.y, tlo.z)), max(thi.x, max(thi.y, thi.z)));
	lo = clamp((lo - m) / max(blo, vec3(btop, btop, btop)) + 1.0, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	hi = clamp((hi - m) / max(bhi, vec3(btop, btop, btop)) + 1.0, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	float total = lo.x + lo.y + lo.z + hi.x + hi.y + hi.z;
	lo /= total;
	hi /= total;
}

float Lat_Pick(vec4 v, float i)
{
	return i < 0.5 ? v.x : (i < 1.5 ? v.y : (i < 2.5 ? v.z : v.w));
}

// The ground class of group g's plain tile (-1: none).
float Lat_Plain_Class(float g)
{
	return Lat_Pick(g < 3.5 ? u_latPlain[14] : u_latPlain[15], mod(g, 4.0));
}

// The atlas position of the plain tile of group g that the cell with hash value pv (0 to 3) shows.
vec2 Lat_Plain_At(float g, float pv)
{
	vec4 pa = u_latPlain[int(g * 2.0 + floor(pv * 0.5) + 0.5)];
	return mod(pv, 2.0) < 0.5 ? pa.xy : pa.zw;
}

float Diamond_Half_Span(float y);

// The share of pixel px of the diamond in mask slot `slot` that is the piece's family ground.
float Lat_Mask(float slot, vec2 px)
{
	vec2 so = vec2(mod(slot, 16.0) * 48.0, floor(slot / 16.0) * 24.0);
	return texture2DLod(s_latMask, (so + px + 0.5) * vec2(1.0 / 768.0, 1.0 / 384.0), 0.0).r;
}

// Step `bin` (0 to 7) of the painted fringe of family 2 + fi.
float Lat_Fringe(int fi, float bin)
{
	vec4 v = bin < 3.5 ? u_latFringe[fi * 2] : u_latFringe[fi * 2 + 1];
	return Lat_Pick(v, mod(bin, 4.0));
}

void Cell_Light_Tap(vec2 c, float bw, float ho, vec4 lo, inout vec4 sum, inout float wsum, inout float diff)
{
	vec2 uv = (c + 0.5) * u_cellLight.z;
	vec4 l = texture2DLod(s_cellLight, uv, 0.0);
	float h = floor(texture2DLod(s_cellHeight, uv, 0.0).r * 255.0 + 0.5);
	float w = bw * clamp(2.0 - abs(h - ho), 0.0, 1.0) * step(h, 254.5);
	sum += l * w;
	wsum += w;
	vec4 d = abs(l - lo);
	diff = max(diff, w > 0.0 ? max(max(d.x, d.y), max(d.z, d.w)) : 0.0);
}

// The cell light at this pixel (rgb tint over the base table's, a shade row); blended is false
// where it is exactly the tile's own cell's value.
vec4 Cell_Light(vec4 mp, bool extra, out bool blended)
{
	vec2 own = floor(mp.zw + 0.5);
	vec2 ouv = (own + 0.5) * u_cellLight.z;
	vec4 lo = texture2DLod(s_cellLight, ouv, 0.0);
	blended = false;
	if (extra) {
		return lo;
	}
	float ho = floor(texture2DLod(s_cellHeight, ouv, 0.0).r * 255.0 + 0.5);
	vec2 q = mp.xy - 0.5;
	vec2 i0 = floor(q);
	vec2 f = q - i0;
	vec4 sum = vec4(0.0, 0.0, 0.0, 0.0);
	float wsum = 0.0;
	float diff = 0.0;
	Cell_Light_Tap(i0, (1.0 - f.x) * (1.0 - f.y), ho, lo, sum, wsum, diff);
	Cell_Light_Tap(i0 + vec2(1.0, 0.0), f.x * (1.0 - f.y), ho, lo, sum, wsum, diff);
	Cell_Light_Tap(i0 + vec2(0.0, 1.0), (1.0 - f.x) * f.y, ho, lo, sum, wsum, diff);
	Cell_Light_Tap(i0 + vec2(1.0, 1.0), f.x * f.y, ho, lo, sum, wsum, diff);
	if (diff <= 0.0 || wsum < 0.0001) {
		return lo;
	}
	blended = true;
	return sum / wsum;
}

float Diamond_Half_Span(float y)
{
	if (y < 11.5) {
		return 2.0 * (y + 1.0);
	}
	if (y < 22.5) {
		return 2.0 * (23.0 - y);
	}
	return 0.0;
}

/*
 * One relief tap: the lit-table luminance of the art pixel at tile texel tx, at the band row of
 * the centre pixel. x = luminance, y = 1 when the texel is inside the tile's diamond. A tap that
 * would cross into the next tile (outside the diamond) returns the centre value instead, so the
 * slope never reads another tile's art and relief fades out over the last art pixel of the edge.
 */
vec2 Ground_Tap(vec2 abase, vec2 tx, vec2 slot, float row, float lc)
{
	float hs = Diamond_Half_Span(tx.y);
	if (tx.y < 0.0 || tx.x < 24.0 - hs || tx.x >= 24.0 + hs) {
		return vec2(lc, 0.0);
	}
	float idx = floor(texture2DLod(s_tileAtlas, (abase + tx + 0.5) * u_lutParams.zw, 0.0).r * 255.0 + 0.5);
	vec3 c = texture2DLod(s_paletteLut, (slot + vec2(idx, row) + 0.5) * u_lutParams.xy, 0.0).rgb;
	return vec2(dot(c, vec3(0.299, 0.587, 0.114)), 1.0);
}

/*
 * Liquid Tiberium ground (Firestorm swampy and blue mold ground, ground classes 11 and 12; gputerrain.h GROUND_SWAMP and
 * GROUND_MOLD): a thick slow ripple whose slopes catch the ground relief light as drifting glints, and bubbles that swell
 * and pop now and then. Goo_Hash is a per-cell random in 0 .. 1.
 */
float Goo_Hash(vec2 p)
{
	return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float Goo_Ground_Height(vec2 g, float gt)
{
	vec2 q = g * 0.035;
	float a = Wc_Noise(q + vec2(gt * 0.0021, -gt * 0.0012));
	float b = Wc_Noise(q * 1.9 + vec2(-gt * 0.0017, gt * 0.0026) + vec2(5.3, 1.7));
	return 0.6 * a + 0.4 * b;
}

/*
 * The ground detail layer, read stochastically (Heitz and Neyret, "High-performance by-example noise using a
 * histogram-preserving blending operator"): the texture is read three times on a triangle grid at hashed offsets
 * and the zero-mean reads are blended by weights divided by the root of their squared sum, which keeps the
 * texture's spread. The channels are Gaussian-spread by construction (groundvar.h), so no inverse histogram table is
 * needed. Returns the four channels in standard deviations; the result has no repeat period.
 */
vec4 Ground_Detail(vec2 uv)
{
	vec2 sk = vec2(uv.x - 0.57735027 * uv.y, 1.15470054 * uv.y) * 3.4641016;
	vec2 base = floor(sk);
	vec2 fr = sk - base;
	float fz = 1.0 - fr.x - fr.y;
	float s = step(0.0, -fz);
	float s2 = 2.0 * s - 1.0;
	vec3 w = vec3(-fz * s2, s - fr.y * s2, s - fr.x * s2);
	vec2 v1 = base + vec2(s, s);
	vec2 v2 = base + vec2(s, 1.0 - s);
	vec2 v3 = base + vec2(1.0 - s, s);
	vec2 o1 = vec2(Wc_Hash(v1 + 0.5), Wc_Hash(v1 + vec2(17.3, 4.1)));
	vec2 o2 = vec2(Wc_Hash(v2 + 0.5), Wc_Hash(v2 + vec2(17.3, 4.1)));
	vec2 o3 = vec2(Wc_Hash(v3 + 0.5), Wc_Hash(v3 + vec2(17.3, 4.1)));
	vec4 g1 = texture2DLod(s_gvarDetail, uv + o1, 0.0) - 0.5;
	vec4 g2 = texture2DLod(s_gvarDetail, uv + o2, 0.0) - 0.5;
	vec4 g3 = texture2DLod(s_gvarDetail, uv + o3, 0.0) - 0.5;
	vec4 g = (w.x * g1 + w.y * g2 + w.z * g3) / sqrt(dot(w, w));
	return g * (255.0 / 40.0);
}

// Distance from p to the segment a b.
float Seg_Dist(vec2 p, vec2 a, vec2 b)
{
	vec2 pa = p - a;
	vec2 ba = b - a;
	float h = clamp(dot(pa, ba) / max(dot(ba, ba), 0.00001), 0.0, 1.0);
	return length(pa - ba * h);
}

/*
 * One scatter decal of the sub-cell the pixel is in (ground variation, item 4): returns the colour factor.
 * sf is the position in the sub-cell (0 .. 1), h the cell's four hashes. The shape stays inside its sub-cell
 * (centre 0.3 .. 0.7, half extent at most 0.3), so one lookup per pixel is enough. Shapes live in ground axes, so
 * they are foreshortened with the ground.
 */
float Scatter_Decal(int kind, vec2 sf, vec4 h, float soft)
{
	vec2 c = vec2(0.3 + 0.4 * h.x, 0.3 + 0.4 * h.y);
	float ang = h.z * 3.14159265;
	float ca = cos(ang);
	float sa = sin(ang);
	vec2 d = sf - c;
	vec2 dr = vec2(ca * d.x + sa * d.y, -sa * d.x + ca * d.y);
	float r = 0.10 + 0.08 * h.w;
	float f = 1.0;
	if (kind == 1) {
		// A pebble: a lighter body with a shadow on its lower side.
		vec2 e = dr / vec2(r, r * 0.7);
		float body = 1.0 - smoothstep(1.0 - soft * 8.0, 1.0 + soft * 8.0, length(e));
		vec2 ds = d - vec2(0.35, 0.35) * r;
		vec2 es = vec2(ca * ds.x + sa * ds.y, -sa * ds.x + ca * ds.y) / vec2(r * 1.05, r * 0.75);
		float shade = 1.0 - smoothstep(1.0 - soft * 8.0, 1.0 + soft * 8.0, length(es));
		f = 1.0 - 0.20 * max(shade - body, 0.0) + 0.10 * body;
	} else if (kind == 2) {
		// A tuft: three short dark blades from one base.
		float w = soft * 1.6;
		float dist = 1.0;
		for (int i = 0; i < 3; i++) {
			float a = ang + (float(i) - 1.0) * 0.55;
			dist = min(dist, Seg_Dist(d, vec2(0.0, 0.0), vec2(cos(a), sin(a)) * (r * 2.3)));
		}
		f = 1.0 - 0.24 * (1.0 - smoothstep(w * 0.4, w, dist));
	} else if (kind == 3) {
		// A crack: a thin dark line with one kink.
		vec2 u = vec2(cos(ang), sin(ang));
		vec2 k = vec2(-u.y, u.x) * (r * 0.8);
		float w = soft * 1.1;
		float dist = min(Seg_Dist(d, -u * (r * 2.6), k), Seg_Dist(d, k, u * (r * 2.6)));
		f = 1.0 - 0.30 * (1.0 - smoothstep(w * 0.3, w, dist));
	} else if (kind == 4) {
		// A drift line: a long soft ridge, lit along one edge and shadowed along the other.
		vec2 e = dr / vec2(r * 3.2, r * 0.45);
		float core = 1.0 - smoothstep(0.55, 1.0, length(e));
		float side = clamp(dr.y / (r * 0.45), -1.0, 1.0);
		f = 1.0 + 0.10 * core * (0.6 - side) * 0.9;
	}
	return f;
}

void main()
{
	vec2 texel = floor(v_texcoord0.xy);
	float kind = floor(v_texcoord2.w + 0.5);

	/*
	 * Blended ground: the pixel's share of each ground group; the art it shows (abase) is its own tile's or the plain
	 * tile of its first group, with up to two more plain tiles mixed in after the colour table (lat_sa, lat_sb).
	 */
	vec2 abase = v_texcoord0.zw;
	vec2 atexel = texel;
	bool lat_px = false;
	bool lat_moved = false;
	vec4 lat_ca = vec4(0.0, 0.0, 0.0, 0.0);
	vec4 lat_cb = vec4(0.0, 0.0, 0.0, 0.0);
	vec3 lat_tone = vec3(1.0, 1.0, 1.0);
	vec4 lat_sa = vec4(0.0, 0.0, 0.0, 0.0);		// A second ground: its plain tile's atlas position, its group, its share.
	vec4 lat_sb = vec4(0.0, 0.0, 0.0, 0.0);
	vec3 lat_ta = vec3(1.0, 1.0, 1.0);
	vec3 lat_tb = vec3(1.0, 1.0, 1.0);
	float lat_w1 = 1.0;
	float dbg_code = 0.0;
	vec3 dbg_lo = vec3(0.0, 0.0, 0.0);
	vec3 dbg_hi = vec3(0.0, 0.0, 0.0);
	float lat_flags = floor(v_texcoord2.z + 0.5);
	if (u_latBlend[0].x > 0.5 && u_terrainParams.w > 0.5 && kind > 1.5 && kind < 17.5
		&& mod(floor(lat_flags / 2.0), 2.0) < 0.5 && mod(floor(lat_flags / 128.0), 2.0) > 0.5) {
		vec2 lown = floor(v_texcoord3.zw + 0.5);
		vec4 lt_own = texture2DLod(s_latField, (lown + 0.5) * u_cellLight.z, 0.0);
		float ocode = Lat_Code(lt_own);
		dbg_code = ocode;
		if (Lat_Bit(ocode, 16.0) > 0.5) {
			vec2 lq = v_texcoord3.xy;
			float fn = 1.0 / u_cellLight.z;
			// The ground round the pixel (the first wide square). Where every cell in reach is one plain ground the pixel keeps its art.
			vec3 dlo;
			vec3 dhi;
			vec2 wuv = vec2(clamp(lq.x, 0.5, fn - 0.5) * 0.5, (2.0 * fn + clamp(lq.y, 0.5, fn - 0.5)) * (1.0 / 3.0)) * u_cellLight.z;
			Lat_Cover(texture2DLod(s_latWide, wuv, 0.0), dlo, dhi);
			float fam = floor(ocode / 256.0);
			float hgroup = fam;
			bool solid = true;
			// Painted families (the snow theatre's rock and grey ground, groups 2 and 4): a cell of one keeps its art against clear ground.
			bool painted_on = u_latBlend[5].w > 0.5;
			bool painted_cell = painted_on && (abs(fam - 2.0) < 0.5 || abs(fam - 4.0) < 0.5);
			vec3 wlo = step(vec3(0.998, 0.998, 0.998), dlo);
			vec3 whi = step(vec3(0.998, 0.998, 0.998), dhi);
			float gtop = hgroup;
			float wtop = 1.0;
			float fringe = 1.0;
			float lat_keep = 0.0;
			float rough_in = wlo.z;
			if (wlo.x + wlo.y + wlo.z + whi.x + whi.y + whi.z < 0.5) {
				// The ground the pixel's own art shows, and whether it is that ground through and through.
				float lb = floor(lt_own.b * 65535.0 + 0.5);
				float oshare = 1.0;
				if (Lat_Bit(ocode, 64.0) > 0.5) {
					oshare = Lat_Mask(floor(lb / 256.0), texel);
					solid = max(oshare, 1.0 - oshare) >= u_latBlend[2].x;
					hgroup = oshare >= 0.5 ? fam : 1.0;
				}
				lat_keep = 1.0 - texture2DLod(s_latWide, wuv + vec2(0.5, 0.0), 0.0).b;
				// The fine field at the bent position (LatBlend::Bend, CoverMap::Fine_At_Place).
				vec2 wq = lq * u_latBlend[0].z;
				vec2 sh = Lat_Octave(wq + vec2(3.1, 7.7)) * u_latBlend[1].x
					+ Lat_Octave(wq * u_latBlend[0].w + vec2(5.3, 1.1)) * u_latBlend[1].y;
				vec2 bq = clamp(lq + sh, vec2(0.25, 0.25), vec2(fn - 0.25, fn - 0.25));
				Lat_Cover(texture2DLod(s_latWide, vec2(bq.x, bq.y * (2.0 / 3.0)) * u_cellLight.z, 0.0), wlo, whi);
				if (dhi.x + dhi.y + dhi.z > 0.001 && !painted_on) {
					// Grass, crystal and mold ground are mixed with their painted picture, which is not bent: they are read in place.
					vec3 ulo;
					Lat_Cover(texture2DLod(s_latWide, vec2(lq.x, min(lq.y, fn - 0.25) * (2.0 / 3.0)) * u_cellLight.z, 0.0), ulo, whi);
				}
				// Each family keeps a share of the pixel's own painted ground, and all of it where the two differ widely: a frond, a notch, a hole (LatBlend::Detail_Mix).
				vec3 one = vec3(1.0, 1.0, 1.0);
				vec3 zero = vec3(0.0, 0.0, 0.0);
				vec3 olo = oshare * (one - step(vec3(0.5, 0.5, 0.5), abs(vec3(1.0, 2.0, 3.0) - vec3(fam, fam, fam))));
				vec3 ohi = oshare * (one - step(vec3(0.5, 0.5, 0.5), abs(vec3(4.0, 5.0, 6.0) - vec3(fam, fam, fam))));
				vec3 dn = vec3(u_latBlend[5].y, u_latBlend[5].y, u_latBlend[5].y);
				vec3 df = vec3(u_latBlend[5].z, u_latBlend[5].z, u_latBlend[5].z);
				vec3 llo = vec3(0.0, u_latBlend[4].x, u_latBlend[4].y);
				vec3 lhi = vec3(u_latBlend[4].z, u_latBlend[4].w, u_latBlend[5].x);
				llo += (one - llo) * smoothstep(dn, df, abs(olo - wlo)) * step(vec3(0.0001, 0.0001, 0.0001), llo);
				lhi += (one - lhi) * smoothstep(dn, df, abs(ohi - whi)) * step(vec3(0.0001, 0.0001, 0.0001), lhi);
				wlo.yz = mix(wlo.yz, olo.yz, llo.yz);
				whi = mix(whi, ohi, lhi);
				wlo.x = max(1.0 - wlo.y - wlo.z - whi.x - whi.y - whi.z, 0.0);
				rough_in = wlo.z;
				if (painted_on) {
					// The painted ground goes to rough ground beside it, by rough ground's coverage there, and the rest of it to clear ground (LatBlend::Shares_At, PAINTED_ZONE_*).
					float pzone = smoothstep(0.04, 0.30, wlo.z + whi.y + whi.z);
					wlo.z += (wlo.y + whi.x) * pzone * wlo.z / max(wlo.z + whi.y + whi.z, 0.0001);
					wlo.x = max(1.0 - wlo.z - whi.y - whi.z, 0.0);
					wlo.y = 0.0;
					whi.x = 0.0;
					solid = solid || painted_cell;
				}
				// The pixel position of the map place: noise read there is round on the screen (LatBlend::Screen_Octave).
				vec2 scr = vec2((lq.x - lq.y) * 24.0, (lq.x + lq.y) * 12.0);
				// The painted fringe of each family by its share here, coming and going along the border (LatBlend::Fringe_Tone).
				float fsw = u_latBlend[3].x * clamp(1.0 + u_latBlend[3].y * Lat_Octave(scr / u_latBlend[3].z + vec2(41.7, 13.3)).x, 0.0, 2.5);
				for (int fi = 0; fi < 5; fi++) {
					float fs = Lat_Get(wlo, whi, float(fi) + 2.0);
					float fk = clamp(16.0 * fs * (1.0 - fs), 0.0, 1.0);
					if (fk > 0.0) {
						float fx = clamp(fs * 8.0 - 0.5, 0.0, 7.0);
						float f0 = floor(fx);
						fringe *= 1.0 + fsw * (mix(Lat_Fringe(fi, f0), Lat_Fringe(fi, min(f0 + 1.0, 7.0)), fx - f0) - 1.0) * fk;
					}
				}
				// Blotch noise pushes each partial share (LatBlend::Share_Noise); a ground that is not here stays out.
				float nw = 1.0 / u_latBlend[1].w;
				vec2 na = Lat_Octave(scr * nw + vec2(2.3, 9.1));
				vec2 nb = Lat_Octave(scr * nw + vec2(17.3, 31.7));
				vec2 nc = Lat_Octave(scr * (nw * 2.1) + vec2(5.5, 1.5));
				vec2 nd = Lat_Octave(scr * (nw * 2.1) + vec2(23.5, 11.5));
				vec3 nlo = vec3(na.x + 0.5 * nc.x, na.y + 0.5 * nc.y, nb.x + 0.5 * nd.x);
				vec3 nhi = vec3(nb.y + 0.5 * nd.y, na.x - 0.5 * nd.y, nb.y - 0.5 * nc.x);
				vec3 plo = step(vec3(0.0005, 0.0005, 0.0005), wlo);
				vec3 phi = step(vec3(0.0005, 0.0005, 0.0005), whi);
				float ne = 4.0 * u_latBlend[2].y;
				wlo += u_latBlend[1].z * nlo * clamp(ne * wlo * (one - wlo), zero, one);
				whi += u_latBlend[1].z * nhi * clamp(ne * whi * (one - whi), zero, one);
				wlo = mix(vec3(-9.0, -9.0, -9.0), wlo, plo);
				whi = mix(vec3(-9.0, -9.0, -9.0), whi, phi);
				Lat_Weights(wlo, whi);
				// A small patch keeps its painted picture: its classic ground takes what the patch does not give to the redrawn border.
				wlo = mix(wlo, one - step(vec3(0.5, 0.5, 0.5), abs(vec3(1.0, 2.0, 3.0) - vec3(hgroup, hgroup, hgroup))), lat_keep);
				whi = mix(whi, one - step(vec3(0.5, 0.5, 0.5), abs(vec3(4.0, 5.0, 6.0) - vec3(hgroup, hgroup, hgroup))), lat_keep);
				if (painted_on && (painted_cell || fam < 1.5)) {
					// The cell's own art is what clear ground and its painted family show; another family takes only the part of the pixel the painted family does not hold (PAINTED_OWN_*).
					float pfree = painted_cell ? 1.0 - smoothstep(0.20, 0.65, oshare) : 1.0;
					wlo.z *= pfree;
					whi.yz *= pfree;
					float prest = 1.0 - wlo.z - whi.y - whi.z;
					wlo.x = 0.0;
					wlo.y = 0.0;
					whi.x = 0.0;
					if (abs(hgroup - 2.0) < 0.5) {
						wlo.y = prest;
					} else if (abs(hgroup - 4.0) < 0.5) {
						whi.x = prest;
					} else {
						wlo.x = prest;
					}
				}
				// The ground with the largest share; the pixel's own where two are level.
				gtop = hgroup;
				wtop = Lat_Get(wlo, whi, hgroup);
				for (int gi = 1; gi <= 6; gi++) {
					float wg = Lat_Get(wlo, whi, float(gi));
					if (wg > wtop) {
						wtop = wg;
						gtop = float(gi);
					}
				}
			}
			dbg_lo = wlo;
			dbg_hi = whi;
			if (u_cellLight.w > 7.5) {
				// Debug views 8 and 9: the classic ground of the pixel, the ground with the largest share.
				float dg = u_cellLight.w > 8.5 ? gtop : hgroup;
				dbg_lo = vec3(1.0, 1.0, 1.0) - step(vec3(0.5, 0.5, 0.5), abs(vec3(1.0, 2.0, 3.0) - vec3(dg, dg, dg)));
				dbg_hi = vec3(1.0, 1.0, 1.0) - step(vec3(0.5, 0.5, 0.5), abs(vec3(4.0, 5.0, 6.0) - vec3(dg, dg, dg)));
			}
			// The tone of the earth round the pixel: near a border each earth ground is drawn toward it.
			vec3 drift = u_latTone[7].xyz * clamp((vec3(0.95, 0.95, 0.95) - dlo) * (1.0 / 0.45), vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
			vec3 de = dlo * step(vec3(0.0001, 0.0001, 0.0001), u_latTone[7].xyz);
			float dsum = de.x + de.y + de.z;
			vec3 earth = (de.x * u_latTone[1].rgb + de.y * u_latTone[2].rgb + de.z * u_latTone[3].rgb) / max(dsum, 0.0001);
			vec3 tone1 = vec3(1.0, 1.0, 1.0);
			vec3 tone2 = vec3(1.0, 1.0, 1.0);
			vec3 tone3 = vec3(1.0, 1.0, 1.0);
			// Rough ground: a slow tint, features several cells wide, so its repeated art differs from place to place. It grows from nothing at the patch's border, so it has no edge of its own.
			float rt = u_latBlend[3].w * smoothstep(0.5, 1.0, rough_in);
			float rk = clamp((0.6 * Wc_Noise(lq * 0.17 + vec2(3.3, 14.7)) + 0.4 * Wc_Noise(lq * 0.41 + vec2(7.9, 3.1)) - 0.5) * 4.0, -1.0, 1.0) * rt;
			float rc = clamp((Wc_Noise(lq * 0.23 + vec2(41.3, 8.7)) - 0.5) * 4.0, -1.0, 1.0) * rt * 0.5;
			tone3 *= (1.0 + rk) * vec3(1.0 + rc, 1.0, 1.0 - rc);
			if (dsum > 0.001) {
				tone1 += drift.x * (earth / u_latTone[1].rgb - 1.0);
				tone2 += drift.y * (earth / u_latTone[2].rgb - 1.0);
				tone3 += drift.z * (earth / u_latTone[3].rgb - 1.0);
			}
			float pv = floor(Wc_Hash(lown + vec2(13.7, 4.9)) * 3.999);
			float wown = Lat_Get(wlo, whi, hgroup);
			bool classic = solid && wown > 0.999;
			// A piece's fringe pixel that the bent border has left behind shows its ground's plain tile, not the fringe.
			bool own_art = solid || wown <= 0.93 || lat_keep > 0.5;
			float sgroup = classic ? hgroup : gtop;
			// A painted family's cell keeps its own ground class, and its own art takes no tone: away from a border it is drawn as a cell that is not blended.
			float hcls = painted_cell ? kind - 2.0 : Lat_Plain_Class(hgroup);
			float pcls = sgroup == hgroup ? hcls : Lat_Plain_Class(sgroup);
			bool own_plain = painted_cell && sgroup == hgroup;
			if (pcls > -0.5 && !(classic && painted_cell)) {
				lat_px = true;
				lat_ca = u_gclassA[int(pcls + 0.5)];
				lat_cb = u_gclassB[int(pcls + 0.5)];
				lat_tone = own_plain ? vec3(1.0, 1.0, 1.0) : (sgroup < 1.5 ? tone1 : (sgroup < 2.5 ? tone2 : (sgroup < 3.5 ? tone3 : vec3(1.0, 1.0, 1.0))));
				if (!classic) {
					if (gtop != hgroup || !own_art) {
						abase = Lat_Plain_At(gtop, pv);
						kind = 2.0 + pcls;
						lat_moved = true;
					}
					lat_w1 = wtop;
					lat_ca *= wtop;
					lat_cb *= wtop;
					float left = wtop;
					for (int gj = 1; gj <= 6; gj++) {
						float g = float(gj);
						float wg = Lat_Get(wlo, whi, g);
						float gcls = g == hgroup ? hcls : Lat_Plain_Class(g);
						if (wg > 0.0 && g != gtop && gcls > -0.5) {
							lat_ca += wg * u_gclassA[int(gcls + 0.5)];
							lat_cb += wg * u_gclassB[int(gcls + 0.5)];
							left += wg;
							vec3 tg = g < 1.5 ? tone1 : (g < 2.5 ? tone2 : (g < 3.5 ? tone3 : vec3(1.0, 1.0, 1.0)));
							vec2 ga = (g == hgroup && own_art) ? v_texcoord0.zw : Lat_Plain_At(g, pv);
							// A piece's own fringe pixel is painted with its fringe already.
							tg *= (g == hgroup && own_art && !solid) ? 1.0 : fringe;
							if (painted_cell && g == hgroup) {
								tg = vec3(1.0, 1.0, 1.0);
							}
							if (lat_sa.w <= 0.0) {
								lat_sa = vec4(ga, g, wg);
								lat_ta = tg;
							} else if (lat_sb.w <= 0.0) {
								lat_sb = vec4(ga, g, wg);
								lat_tb = tg;
							}
						}
					}
					lat_ca /= left;
					lat_cb /= left;
				}
				lat_tone *= ((lat_moved || solid) && !own_plain) ? fringe : 1.0;
			}
		}
	}

	vec2 tile = texture2DLod(s_tileAtlas, (abase + atexel + 0.5) * u_lutParams.zw, 0.0).rg;
	float pal_idx = floor(tile.r * 255.0 + 0.5);
	float z_byte = floor(tile.g * 255.0 + 0.5);
	if (lat_moved) {
		// The depth stays that of the cell's own tile.
		z_byte = floor(texture2DLod(s_tileAtlas, (v_texcoord0.zw + texel + 0.5) * u_lutParams.zw, 0.0).g * 255.0 + 0.5);
	}

	// Water: the surface (waves, rain rings) and the per-cell field are read first, so the art
	// can still move a pixel along the steepest slopes (inside the same diamond); the depth keeps
	// the pixel's own z byte.
	// Kind 33: a shore, cliff/water or waterfall cell next to water; the water layers apply to its blue pixels only.
	bool shorew = u_water[0].w > 0.5 && kind > 32.5 && kind < 33.5;
	bool water = shorew || (u_water[0].w > 0.5 && kind > 0.5 && kind < 1.5);
	bool paved = u_pave[0].x > 0.0 && abs(kind - u_pave[2].w) < 0.5;
	vec2 wpx = vec2(0.0, 0.0);
	vec2 wg = vec2(0.0, 0.0);
	vec2 wgrad = vec2(0.0, 0.0);
	float wd = 0.0;			// Shore distance, cells.
	float wchurn = 0.0;		// Waterfall churn 0..1.
	float wshore = 0.0;		// 0 at the shore line .. 1 in the water.
	vec2 wflow = vec2(0.0, 0.0);	// Current, ground axes, length 0..1.
	float wfs = 0.0;
	float wph0 = 0.0;		// The two flow phases (half a cycle apart) and the weight of the first.
	float wph1 = 0.5;
	float wfw = 0.5;
	float wsea = 0.0;		// Sea state at this pixel 0..1 (seastate.h).
	float wcl = 1.0;		// Body class 0 stream .. 1 open sea (waterbody.h); open where there is no texture.
	if (water) {
		vec2 frag = floor(gl_FragCoord.xy);
		if (u_terrainParams.z > 0.5) {
			frag.y = floor(1.0 / u_terrainParams.y + 0.5) - 1.0 - frag.y;
		}
		wpx = frag + u_water[0].yz;
		wg = vec2(wpx.x, wpx.y * 2.0);
		// The field, smoothed over four bilinear taps (a tent about a cell wide), so no cell grid shows.
		vec2 cp = v_texcoord3.xy;
		vec4 fld = texture2DLod(s_waterField, (cp + vec2(-0.35, -0.35)) * (1.0 / 512.0), 0.0)
			+ texture2DLod(s_waterField, (cp + vec2(0.35, -0.35)) * (1.0 / 512.0), 0.0)
			+ texture2DLod(s_waterField, (cp + vec2(-0.35, 0.35)) * (1.0 / 512.0), 0.0)
			+ texture2DLod(s_waterField, (cp + vec2(0.35, 0.35)) * (1.0 / 512.0), 0.0);
		fld *= 0.25;
		wd = (u_water[15].y > 0.5) ? fld.r * u_water[8].w : u_water[8].w;
		wchurn = (u_water[15].y > 0.5) ? fld.g : 0.0;
		wshore = smoothstep(u_water[9].w, u_water[10].w, wd);

		// The water body here (class and current in one read), then the sea state it allows: small water takes a share.
		if (u_water[15].w > 0.5) {
			vec4 fvw = texture2DLod(s_waterFlow, cp * (1.0 / 512.0), 0.0);
			wflow = (fvw.rg * 255.0 - 128.0) * (1.0 / 127.0);
			wfs = length(wflow);
			wcl = fvw.b;
		}
		float sl = u_sea[0].y;
		if (sl > 0.002) {
			float fu = clamp((wcl - u_sea[1].w) / max(u_sea[2].x - u_sea[1].w, 0.0001), 0.0, 1.0);
			sl *= u_sea[2].y + (1.0 - u_sea[2].y) * fu * fu * (3.0 - 2.0 * fu);
		}
		wsea = sl;
		float wcs = smoothstep(0.0, 0.9, wcl);
		vec4 sea0 = vec4(u_sea[0].x, sl, u_sea[0].z, u_sea[0].w);
		vec4 wave_a = u_water[2];
		vec4 wave_b = u_water[3];
		wave_a.w *= (1.0 + u_sea[8].z * sl) * mix(u_sea[9].x, 1.0, wcs);
		wave_b.w *= (1.0 + u_sea[8].z * sl) * mix(u_sea[9].y, 1.0, wcs);
		float rain = u_water[1].z;
		vec4 rp2 = vec4(rain, u_water[4].x, u_water[4].y, u_water[4].z);
		vec4 rp3 = vec4(u_water[5].x, u_water[5].y, u_water[5].z, 0.0);
		if (wfs > 0.004) {

			// Two-phase flow map: the waves are read twice, each carried along the current and reset half a
			// cycle apart, blended so the pattern never visibly restarts.
			float ft = u_waterFlow[0].w / u_water[15].z;
			wph0 = fract(ft);
			wph1 = fract(ft + 0.5);
			wfw = 1.0 - abs(1.0 - 2.0 * wph0);
			vec2 s0 = Wc_Surface(wg - wflow * (wph0 * u_water[14].z), u_water[0].x, u_water[1].xy, wave_a, wave_b, rp2, rp3, sea0, u_sea[1]);
			vec2 s1 = Wc_Surface(wg - wflow * (wph1 * u_water[14].z), u_water[0].x, u_water[1].xy, wave_a, wave_b, rp2, rp3, sea0, u_sea[1]);
			wgrad = mix(s1, s0, wfw) * (1.0 + u_waterFlow[0].x * wfs);
		} else {
			wgrad = Wc_Surface(wg, u_water[0].x, u_water[1].xy, wave_a, wave_b, rp2, rp3, sea0, u_sea[1]);
		}
		// Waves are lower near the shore (never zero) and higher at a fall's foot; ripples run out from
		// the foot (the churn field's distance, moving outward at the flow clock's pace).
		wgrad *= mix(u_waterFlow[1].x, 1.0, smoothstep(0.5, u_waterFlow[1].y, wd)) * (1.0 + u_waterFlow[1].z * wchurn);
		if (wchurn > 0.004) {
			float rg = texture2DLod(s_waterField, (cp + vec2(0.5, 0.0)) * (1.0 / 512.0), 0.0).g - texture2DLod(s_waterField, (cp - vec2(0.5, 0.0)) * (1.0 / 512.0), 0.0).g;
			float rh = texture2DLod(s_waterField, (cp + vec2(0.0, 0.5)) * (1.0 / 512.0), 0.0).g - texture2DLod(s_waterField, (cp - vec2(0.0, 0.5)) * (1.0 / 512.0), 0.0).g;
			vec2 od = -vec2(rg - rh, rg + rh) * 6.0 + ((wfs > 0.004) ? wflow / wfs * 0.08 : vec2(0.0, 0.0));
			vec2 odir = od / max(length(od), 0.0001);
			float rph = (1.0 - wchurn) * u_waterFlow[2].y * u_waterFlow[2].x - 6.2832 * fract(2.0 * u_waterFlow[0].w / u_water[15].z);
			wgrad += odir * (u_waterFlow[1].w * smoothstep(0.0, 1.0, wchurn) * cos(rph));
		}
		vec2 moved = texel + floor(clamp(wgrad * (u_water[4].w * 2.5 * wshore), vec2(-1.0, -1.0), vec2(1.0, 1.0)) + 0.5);
		if (shorew) {
			moved = texel;
		}
		float hs = Diamond_Half_Span(moved.y);
		if (moved.y >= 0.0 && moved.x >= 24.0 - hs && moved.x < 24.0 + hs) {
			float moved_idx = texture2DLod(s_tileAtlas, (v_texcoord0.zw + moved + 0.5) * u_lutParams.zw, 0.0).r;
			pal_idx = floor(moved_idx * 255.0 + 0.5);
		}
	}

	// Grass: the weight of the grass look at this pixel (class share, faded toward cells that are not grass), the
	// wind wave, and the sway: in a gust crest the art is read up to a pixel upwind, only between grass pixels.
	float grass_w = 0.0;
	float grass_rv = 0.0;
	if (u_ground[1].z > 0.5 && u_ground[1].w > 0.5 && u_terrainParams.w > 0.5 && kind > 1.5 && kind < 17.5) {
		vec4 sca = u_gclassA[int(kind - 1.5)];
		if (sca.y > 0.0) {
			grass_w = sca.y;
			if (u_ground[11].z > 0.5) {
				grass_w = smoothstep(0.5, 1.0, texture2DLod(s_tibField, v_texcoord3.xy * (1.0 / 512.0), 0.0).b);
			}
			if (grass_w > 0.001) {
				vec2 sfrag = floor(gl_FragCoord.xy);
				if (u_terrainParams.z > 0.5) {
					sfrag.y = floor(1.0 / u_terrainParams.y + 0.5) - 1.0 - sfrag.y;
				}
				vec2 sg = (sfrag + u_water[0].yz) * vec2(1.0, 2.0);
				vec2 swind = u_ground[0].yz;
				float sstorm = u_ground[0].w;
				float sph = dot(sg, swind) * u_ground[4].x - u_ground[3].y
					+ (Wc_Noise(sg * 0.004 + vec2(4.1, 9.2)) - 0.5) * 2.0 * u_ground[6].z;
				float srr = (sin(sph) + 0.5 * sin(2.0 * sph + 1.7)) * (1.0 / 1.5);
				float sgn = Wc_Noise((sg - swind * (u_ground[0].x * u_ground[3].z)) * u_ground[4].w);
				float senv = mix(0.35, 1.0, smoothstep(0.25, 0.75, sgn));
				senv = mix(senv, 1.0, 0.5 * sstorm);
				grass_rv = srr * senv;
				float sway_amp = u_grass[0].x * (1.0 + u_grass[0].z * sstorm) * (1.0 - u_grass[3].w * u_water[14].w) * (1.0 - u_grass[0].w);
				if (sway_amp > 0.01) {
					float gust = max(smoothstep(0.35, 0.8, sgn), 0.8 * sstorm);
					float sv = (srr + (Wc_Noise(sg * 0.32 + vec2(3.7, 1.9)) - 0.5) * 2.0 * u_grass[0].y) * gust;
					vec2 wdir = vec2(swind.x, swind.y * 0.5);
					wdir /= max(max(abs(wdir.x), abs(wdir.y)), 0.0001);
					vec2 smoved = atexel - floor(clamp(wdir * (sv * sway_amp * grass_w), vec2(-1.0, -1.0), vec2(1.0, 1.0)) + 0.5);
					float shs = Diamond_Half_Span(smoved.y);
					if ((smoved.x != atexel.x || smoved.y != atexel.y) && smoved.y >= 0.0 && smoved.x >= 24.0 - shs && smoved.x < 24.0 + shs) {
						float sidx = floor(texture2DLod(s_tileAtlas, (abase + smoved + 0.5) * u_lutParams.zw, 0.0).r * 255.0 + 0.5);
						bool sok = sidx > 0.5;
						if (sok && sca.z > 0.5) {
							// A blend tile: only a green pixel takes a green pixel's place.
							vec2 sslot = floor(v_texcoord1.zw + 0.5);
							float srow = (u_cellLight.y > 0.5) ? u_cellLight.y : 32.0;
							vec3 s0 = texture2DLod(s_paletteLut, (sslot + vec2(pal_idx, srow) + 0.5) * u_lutParams.xy, 0.0).rgb;
							vec3 s1 = texture2DLod(s_paletteLut, (sslot + vec2(sidx, srow) + 0.5) * u_lutParams.xy, 0.0).rgb;
							float gd0 = (s0.g - max(s0.r, s0.b)) / max(dot(s0, vec3(0.299, 0.587, 0.114)), 0.05);
							float gd1 = (s1.g - max(s1.r, s1.b)) / max(dot(s1, vec3(0.299, 0.587, 0.114)), 0.05);
							sok = min(gd0, gd1) > u_ground[6].x;
						}
						if (sok) {
							pal_idx = sidx;
						}
					}
				}
			}
		}
	}

	float flags = floor(v_texcoord2.z + 0.5);
	float use_z = mod(flags, 2.0);
	float is_extra = mod(floor(flags / 2.0), 2.0);
	float ramp = mod(floor(flags / 4.0), 32.0);
	float owner_inside = mod(floor(flags / 128.0), 2.0);
	float lift_levels = mod(floor(flags / 256.0), 32.0);

	/*
	 * Old face of a collapsing cliff (cliffcollapse.h, cliffmath.h Ghost_Flag): flags / 8192 = 1 + slab + 16 q. The
	 * quad is drawn once per slab, shifted on the CPU; only this slab's pixels (blocks of strata, cut by position
	 * and the cell) are kept. q 0..15 is the lead-in (cracks open), 16..63 the fall (dust coats, then the rock
	 * erodes away). Not a tile of any surface kind, so none of the water or ground treatment applies to it.
	 */
	float ghost_g = floor(flags / 8192.0);
	float ghost_t = 0.0;
	float ghost_crack = 0.0;
	float ghost_hash = 0.0;
	vec2 ghost_p = v_texcoord0.xy;
	if (ghost_g > 0.5) {
		float gk = mod(ghost_g - 1.0, 16.0);
		float gq = floor((ghost_g - 1.0) / 16.0);
		ghost_t = gq / 63.0;
		ghost_hash = Wc_Hash(v_texcoord3.zw + vec2(3.7, 1.3));
		float gcol = floor(ghost_p.x / 20.0);
		float goff = Wc_Hash(vec2(gcol, ghost_hash * 37.0 + is_extra)) * 16.0;
		float gband = floor((ghost_p.y + goff) / 13.0);
		float sid = mod(gband * 3.0 + gcol * 5.0 + floor(ghost_hash * 8.0), 8.0);
		if (abs(sid - gk) > 0.5) {
			discard;
		}
		float gn = 0.6 * Wc_Noise(ghost_p * 0.35 + vec2(ghost_hash * 10.0, 4.0)) + 0.4 * Wc_Hash(floor(ghost_p) + vec2(ghost_hash * 50.0, 9.0));
		float gdis = smoothstep(0.55, 1.0, ghost_t);
		if (gn < gdis * 1.05) {
			discard;
		}
		// Cracks: Worley edges, opening over the lead-in and widening as the slabs let go.
		vec2 cp = ghost_p * 0.11 + vec2(ghost_hash * 20.0, 0.0);
		vec2 ci = floor(cp);
		float d1 = 9.0;
		float d2 = 9.0;
		for (int j = -1; j <= 1; j++) {
			for (int i = -1; i <= 1; i++) {
				vec2 cc = ci + vec2(float(i), float(j));
				vec2 fp = cc + vec2(Wc_Hash(cc + 1.7), Wc_Hash(cc + 8.3));
				float dd = length(cp - fp);
				if (dd < d1) {
					d2 = d1;
					d1 = dd;
				} else if (dd < d2) {
					d2 = dd;
				}
			}
		}
		float crack_open = smoothstep(0.0, 15.0, gq) * (1.0 - smoothstep(30.0, 50.0, gq)) + 0.35 * smoothstep(15.0, 30.0, gq) * (1.0 - smoothstep(30.0, 50.0, gq));
		ghost_crack = (1.0 - smoothstep(0.02, 0.05 + 0.07 * ghost_t, d2 - d1)) * crack_open;
	}

	if (is_extra > 0.5) {
		// The extra image skips index 0.
		if (pal_idx < 0.5) {
			discard;
		}
	} else {
		// The diamond draws every pixel inside its span, index 0 included.
		float half_span = 0.0;
		if (texel.y < 11.5) {
			half_span = 2.0 * (texel.y + 1.0);
		} else if (texel.y < 22.5) {
			half_span = 2.0 * (23.0 - texel.y);
		}
		if (texel.x < 24.0 - half_span || texel.x >= 24.0 + half_span) {
			discard;
		}
	}

	float light_val = texture2DLod(s_lightRt, v_texcoord1.xy, 0.0).r;
	float shade = floor(v_texcoord2.y + 0.5);
	float shade_v = (shade + 0.5) / 256.0;
	vec2 slot = floor(v_texcoord1.zw + 0.5);
	vec3 rgb;
	float g_row0 = 0.0;		// True colour: the lower of the two level rows around the band (relief taps).

	if (u_terrainParams.w > 0.5) {
		// True colour: the alpha buffer value and the band as floats, the colour interpolated
		// between the two level rows around the band. Rounded, both give the parity choice.
		float a = clamp(light_val * 127.0, 0.0, 255.0);
		float a0 = floor(a);
		float a1 = min(a0 + 1.0, 255.0);
		vec4 cl = vec4(1.0, 1.0, 1.0, shade);
		bool cl_blended = false;
		if (u_cellLight.x > 0.5) {
			cl = Cell_Light(v_texcoord3, is_extra > 0.5, cl_blended);
			shade_v = (floor(cl.a) + 0.5) / 256.0;
		}
		float b0 = texture2DLod(s_bandRemap, vec2((a0 + 0.5) / 256.0, shade_v), 0.0).r;
		float b1 = texture2DLod(s_bandRemap, vec2((a1 + 0.5) / 256.0, shade_v), 0.0).r;
		float band_f = mix(b0, b1, a - a0);
		float cl_sf = cl.a - floor(cl.a);
		if (cl_sf > 0.0) {
			// A shade between two rows: the band of the next row too (linear in the shade).
			float shade_v1 = min(shade_v + 1.0 / 256.0, 255.5 / 256.0);
			float b2 = texture2DLod(s_bandRemap, vec2((a0 + 0.5) / 256.0, shade_v1), 0.0).r;
			float b3 = texture2DLod(s_bandRemap, vec2((a1 + 0.5) / 256.0, shade_v1), 0.0).r;
			band_f = mix(band_f, mix(b2, b3, a - a0), cl_sf);
		}
		float row0 = floor(band_f);
		g_row0 = row0;
		float row1 = min(row0 + 1.0, 63.0);
		vec3 c0 = texture2DLod(s_paletteLut, (slot + vec2(pal_idx, row0) + 0.5) * u_lutParams.xy, 0.0).rgb;
		vec3 c1 = texture2DLod(s_paletteLut, (slot + vec2(pal_idx, row1) + 0.5) * u_lutParams.xy, 0.0).rgb;
		rgb = mix(c0, c1, band_f - row0);
		if (u_cellLight.x > 0.5) {
			/*
			 * The cell's tint over the base table's. A channel the base table holds at full lost what
			 * was above it; where the tint lowers that channel it is rebuilt from the row with a level
			 * scale of one, which is never full, scaled to this band.
			 */
			vec3 sat = step(vec3(254.5 / 255.0, 254.5 / 255.0, 254.5 / 255.0), max(c0, c1)) * step(cl.rgb, vec3(0.9999, 0.9999, 0.9999));
			rgb *= cl.rgb;
			if (sat.x + sat.y + sat.z > 0.0 && u_cellLight.y > 0.5) {
				vec3 cm = texture2DLod(s_paletteLut, (slot + vec2(pal_idx, u_cellLight.y) + 0.5) * u_lutParams.xy, 0.0).rgb;
				rgb = mix(rgb, cm * (band_f / u_cellLight.y) * cl.rgb, sat);
			}
			rgb *= lat_tone;
			if (lat_sa.w > 0.0) {
				// The other grounds at a border: their plain tiles through the same rows of the colour table.
				float ia = floor(texture2DLod(s_tileAtlas, (lat_sa.xy + atexel + 0.5) * u_lutParams.zw, 0.0).r * 255.0 + 0.5);
				vec3 ra = mix(texture2DLod(s_paletteLut, (slot + vec2(ia, row0) + 0.5) * u_lutParams.xy, 0.0).rgb,
					texture2DLod(s_paletteLut, (slot + vec2(ia, row1) + 0.5) * u_lutParams.xy, 0.0).rgb, band_f - row0) * cl.rgb * lat_ta;
				vec3 rb = vec3(0.0, 0.0, 0.0);
				if (lat_sb.w > 0.0) {
					float ib = floor(texture2DLod(s_tileAtlas, (lat_sb.xy + atexel + 0.5) * u_lutParams.zw, 0.0).r * 255.0 + 0.5);
					rb = mix(texture2DLod(s_paletteLut, (slot + vec2(ib, row0) + 0.5) * u_lutParams.xy, 0.0).rgb,
						texture2DLod(s_paletteLut, (slot + vec2(ib, row1) + 0.5) * u_lutParams.xy, 0.0).rgb, band_f - row0) * cl.rgb * lat_tb;
				}
				rgb = (rgb * lat_w1 + ra * lat_sa.w + rb * lat_sb.w) / max(lat_w1 + lat_sa.w + lat_sb.w, 0.0001);
			}
			rgb = min(rgb, vec3(1.0, 1.0, 1.0));
			if (cl_blended) {
				// The world target is 8 bits a channel: half a step of noise fixed to the map keeps a gradient from banding.
				vec2 dq = floor(gl_FragCoord.xy);
				if (u_terrainParams.z > 0.5) {
					dq.y = floor(1.0 / u_terrainParams.y + 0.5) - 1.0 - dq.y;
				}
				dq += u_water[0].yz;
				float dn = fract(52.9829189 * fract(dot(dq, vec2(0.06711056, 0.00583715))));
				rgb = max(rgb + (dn - 0.5) / 255.0, vec3(0.0, 0.0, 0.0));
			}
		}
	} else {
		float alpha_byte = clamp(floor(light_val * 127.0 + 0.5), 0.0, 255.0);
		vec2 remap_uv = vec2((alpha_byte + 0.5) / 256.0, shade_v);
		float band = floor(texture2DLod(s_bandRemap, remap_uv, 0.0).r * 255.0 + 0.5);

		vec2 lut_texel = slot + vec2(pal_idx, band);
		vec2 lut_rg = texture2DLod(s_paletteLut, (lut_texel + 0.5) * u_lutParams.xy, 0.0).rg;
		float c565 = floor(lut_rg.x * 255.0 + 0.5) + 256.0 * floor(lut_rg.y * 255.0 + 0.5);
		float r5 = floor(c565 / 2048.0);
		float g6 = floor((c565 - r5 * 2048.0) / 32.0);
		float b5 = c565 - r5 * 2048.0 - g6 * 32.0;
		vec3 rgb8 = vec3(
			r5 * 8.0 + floor(r5 / 4.0),
			g6 * 4.0 + floor(g6 / 16.0),
			b5 * 8.0 + floor(b5 / 4.0));
		rgb = rgb8 / 255.0;
	}

	// Same encoding as the sprite pass: integer z-buffer units / 65535, cleared to 1.0 (0xFFFF).
	float depth_units = mod(floor(v_texcoord2.x + 0.5) + use_z * z_byte, 65536.0);
	gl_FragDepth = depth_units / 65535.0;

	/*
	 * Ground shading (docs/gpu_ground_shading.md): relief, large-scale tint, soil bleeding near
	 * water and Tiberium, wind ripples on grass, the Firestorm Tiberium ground. True colour only.
	 * Everything multiplies the lit colour (so light level, fog and shroud darkness stay) except the
	 * Tiberium glow, which is gated by the pixel's own lit luminance. Writes no depth or alpha.
	 */
	vec2 relief_g = vec2(0.0, 0.0);		// Relief slope (relative luminance, ground axes) for the G-buffer normal.
	if (u_ground[1].w > 0.5 && kind > 1.5 && kind < 17.5 && u_terrainParams.w > 0.5 && abs(u_cellLight.w - 4.0) > 0.5) {
		int ci = int(kind - 1.5);
		vec4 ca = u_gclassA[ci];
		vec4 cb = u_gclassB[ci];
		if (lat_px) {
			ca.x = lat_ca.x;
			ca.w = lat_ca.w;
			cb = lat_cb;
		}
		vec3 lw3 = vec3(0.299, 0.587, 0.114);
		vec2 gfrag = floor(gl_FragCoord.xy);
		if (u_terrainParams.z > 0.5) {
			gfrag.y = floor(1.0 / u_terrainParams.y + 0.5) - 1.0 - gfrag.y;
		}
		vec2 gpx = gfrag + u_water[0].yz;
		vec2 gg = vec2(gpx.x, gpx.y * 2.0);
		float gt = u_ground[0].x;
		vec2 gwind = u_ground[0].yz;
		float gstorm = u_ground[0].w;
		bool ice = kind > 15.5;
		bool field_on = u_ground[11].z > 0.5;
		vec4 gfield = vec4(0.0, 1.0, 1.0, kind > 16.5 ? 1.0 : 0.0);
		if (field_on) {
			gfield = texture2DLod(s_tibField, v_texcoord3.xy * (1.0 / 512.0), 0.0);
		}
		float plain_fade = field_on ? smoothstep(0.5, 1.0, gfield.g) : 1.0;
		float ice_w = ice ? (field_on ? smoothstep(0.5, 1.0, gfield.b) : 1.0) : 0.0;
		float ice_crack = ice ? gfield.a : 0.0;
		// Ice relief follows the bilinear crack share, so a cracked diamond has no edge against whole ice.
		float relief_k = ice ? mix(u_gclassA[14].x, u_gclassA[15].x, ice_crack) : ca.x;
		float ice_line = 0.0;
		// The relief's taps, kept for the grass blades: slope toward the light, the pixel against its neighbours, the edge fade.
		float g_slope = 0.0;
		float g_rel = 0.0;
		float g_rfade = 0.0;

		// 1. Relief: the art's luminance as height; its slope against a fixed light, never read
		// across the diamond's edge (those taps return the centre, and the effect fades there).
		if (relief_k > 0.0 && abs(u_cellLight.w - 5.0) > 0.5) {
			vec2 t0c = Ground_Tap(abase, atexel, slot, g_row0, 0.0);
			float lc = t0c.x;
			vec2 tl = Ground_Tap(abase, atexel + vec2(-1.0, 0.0), slot, g_row0, lc);
			vec2 tr = Ground_Tap(abase, atexel + vec2(1.0, 0.0), slot, g_row0, lc);
			vec2 tu = Ground_Tap(abase, atexel + vec2(0.0, -1.0), slot, g_row0, lc);
			vec2 td = Ground_Tap(abase, atexel + vec2(0.0, 1.0), slot, g_row0, lc);
			float nin = tl.y + tr.y + tu.y + td.y;
			float gx = 0.5 * (tr.x - tl.x);
			float gy = 0.5 * (td.x - tu.x);
			float lmean = max(0.2 * (lc + tl.x + tr.x + tu.x + td.x), 0.02);
			float slope = (u_ground[2].z * gx + u_ground[2].w * u_ground[3].x * gy) / lmean;
			float rfade = clamp((nin - 2.0) * 0.5, 0.0, 1.0);
			// The art's luminance is a height hint only for grain. A large step (the edge of a patch, a class border) is
			// colour, not height: it would saturate to a bright ridge and a dark groove, so it fades out; so does the middle
			// of a blend band, where the two classes' reliefs meet.
			float rel_step = 1.0 - smoothstep(0.22, 0.5, length(vec2(gx, gy)) / lmean);
			float rfade_r = rfade * rel_step;
			float rs = clamp(slope * u_ground[2].x, -u_ground[2].y, u_ground[2].y) * rfade_r * relief_k;
			rgb *= 1.0 + rs;
			g_slope = slope;
			g_rel = lc / lmean - 1.0;
			g_rfade = rfade_r;
			ice_line = clamp((abs(gx) + abs(gy)) / lmean * 3.0, 0.0, 1.0) * rfade;
			// The same slope as a height gradient (luminance as height), screen y halved on the ground.
			relief_g = clamp(vec2(gx, gy * u_ground[3].x) / lmean, vec2(-1.0, -1.0), vec2(1.0, 1.0)) * (rfade_r * relief_k);
		}

		// 4. Plain ground: large-scale tint, soil bleeding near water and Tiberium.
		float plain = abs(u_cellLight.w - 6.0) < 0.5 ? 0.0 : ca.w * plain_fade;
		if (plain > 0.0) {
			vec2 gcp = v_texcoord3.xy * (1.0 / 512.0);
			float tibf = 0.0;
			if (field_on) {
				tibf = smoothstep(0.0, 1.0, gfield.r);
			}
			float tw = plain * (1.0 - smoothstep(0.45, 0.85, tibf));
			vec2 tq = gg * u_ground[9].x + vec2(gt * u_ground[9].w, gt * u_ground[9].w * 0.6);
			float tn = 0.65 * Wc_Noise(tq) + 0.35 * Wc_Noise(tq * 2.3 + vec2(8.1, 2.7));
			float tn2 = Wc_Noise(tq * 0.7 + vec2(31.0, 17.0));
			float tn3 = Wc_Noise(tq * 0.29 + vec2(53.0, 7.0));
			float tb = ((tn - 0.5) + (tn3 - 0.5) * 0.6) * 2.0 * u_ground[9].y * tw;
			if (u_latBlend[0].x > 0.5) {
				// With blended ground: a finer octave (features a few cells wide), so repeated tile art differs from place to place.
				tb += clamp((0.6 * Wc_Noise(tq * 4.3 + vec2(11.3, 4.7)) + 0.4 * Wc_Noise(tq * 9.7 + vec2(1.9, 23.1)) - 0.5) * 5.0, -1.0, 1.0) * u_latBlend[2].z * tw;
			}
			float tc = (tn2 - 0.5) * 2.0 * u_ground[9].z * tw;
			rgb *= (1.0 + tb) * vec3(1.0 + tc, 1.0, 1.0 - tc);

			if (u_ground[11].w > 0.5) {
				float mb = texture2DLod(s_waterField, gcp, 0.0).b;
				float damp = (1.0 - smoothstep(u_ground[10].y, u_ground[10].z, (1.0 - mb) * u_ground[12].w)) * plain;
				if (damp > 0.0) {
					float dl = dot(rgb, lw3);
					rgb = max(mix(vec3(dl, dl, dl), rgb, 1.0 + u_ground[10].w * damp), vec3(0.0, 0.0, 0.0)) * (1.0 - u_ground[10].x * damp);
				}
			}
			if (tibf > 0.0) {
				float sk = tibf * plain;
				float sl = dot(rgb, lw3);
				rgb = mix(rgb, vec3(sl, sl, sl) * u_ground[12].xyz, u_ground[11].x * sk) * (1.0 - u_ground[11].y * sk);
			}
		}

		// 2. Grass (GROUND_GREEN and the green blend tiles): wind bands and gusts, shimmer in the crests, the grass
		// darker and more saturated when wet, depth between tufts and a sheen on blades facing the light, all from the
		// art's own pixels (the relief taps above, so the same light the relief uses). The weight grass_w fades toward
		// cells that are not grass; the sway itself is in the art read at the top of main.
		float gw = grass_w;
		if (gw > 0.0) {
			if (ca.z > 0.5) {
				float gl = dot(rgb, lw3);
				float gd = (rgb.g - max(rgb.r, rgb.b)) / max(gl, 0.05);
				gw *= smoothstep(u_ground[6].x, u_ground[6].y, gd);
			}
			if (gw > 0.001) {
				float rv = grass_rv;
				float swing = u_ground[4].z * (1.0 + u_ground[5].w * gstorm);
				rgb *= 1.0 + swing * rv * gw * vec3(1.0, 1.0, 0.7);
				float crest = smoothstep(0.45, 1.0, rv);
				if (crest > 0.0 && u_grass[0].w < 0.5) {
					float sn = Wc_Noise(gg * u_ground[5].x + vec2(gt * u_ground[5].y, -gt * u_ground[5].y * 0.6));
					rgb *= 1.0 + u_ground[5].z * (1.0 + gstorm) * crest * (sn - 0.5) * 2.0 * gw;
				}
				float wet = u_water[14].w;
				if (wet > 0.0) {
					float wl = dot(rgb, lw3);
					rgb = max(mix(vec3(wl, wl, wl), rgb, 1.0 + u_grass[3].y * wet * gw), vec3(0.0, 0.0, 0.0)) * (1.0 - u_grass[3].x * wet * gw);
				}
				float dep = clamp(u_grass[2].x * (u_grass[2].z * clamp(g_rel, 0.0, 1.0) - clamp(-g_rel, 0.0, 1.0)), -u_grass[2].y, u_grass[2].y);
				rgb *= 1.0 + dep * gw * g_rfade;
				float bl = dot(rgb, lw3);
				float facing = smoothstep(u_grass[1].y, u_grass[1].z, g_slope);
				float bend = 0.6 + 0.2 * (1.0 + rv);
				float sheen_k = u_grass[1].x * (1.0 + u_grass[3].z * wet) * (1.0 - u_grass[1].w * u_ground[1].x);
				float bvis = smoothstep(u_ground[8].z, u_ground[8].w, bl);
				rgb += vec3(1.0, 0.96, 0.72) * (bl * sheen_k * facing * bend * bvis * gw * g_rfade);
			}
		}

		// 3. Firestorm Tiberium ground: wet look, slow sheen, an uneven slow glow (stronger at night).
		float lv = cb.x;
		if (lv > 0.0) {
			float ll = dot(rgb, lw3);
			rgb = max(mix(vec3(ll, ll, ll), rgb, 1.0 + u_ground[13].y * lv), vec3(0.0, 0.0, 0.0)) * (1.0 - u_ground[13].x * lv);
			ll = dot(rgb, lw3);
			float sn = Wc_Noise(gg * u_ground[7].y + vec2(gt * u_ground[13].z, -gt * u_ground[13].z * 0.6));
			float sheen = 0.4 + 0.6 * smoothstep(0.45, 0.85, sn);
			rgb += vec3(0.80, 0.90, 1.0) * (ll * u_ground[7].x * lv * sheen);
			float pa = Wc_Noise(gg * u_ground[8].x + vec2(0.0, gt * u_ground[7].w));
			float pb = Wc_Noise(gg * (u_ground[8].x * 1.7) + vec2(gt * u_ground[7].w * 0.6, 13.0));
			float pulse = smoothstep(0.25, 0.85, 0.6 * pa + 0.4 * pb);
			float vis = smoothstep(u_ground[8].z, u_ground[8].w, ll);
			float gain = mix(u_ground[8].y, 1.0, u_ground[1].x);
			rgb += cb.yzw * (u_ground[7].z * lv * pulse * gain * vis);
			if (ci == 10 && u_ground[13].w > 0.0) {
				// Crystal ground: its green pixels are lit as the Tiberium flora's crystals are (Fx_Flora_Colour): full light from the
				// unlit table row, so the night of the cell never dims them, a slow pulse, and a faint glow in their own colour at night.
				float nrow = (u_cellLight.y > 0.5) ? u_cellLight.y : 32.0;
				vec3 nc = texture2DLod(s_paletteLut, (slot + vec2(pal_idx, nrow) + 0.5) * u_lutParams.xy, 0.0).rgb;
				float gdn = (nc.g - max(nc.r, nc.b)) / max(dot(nc, lw3), 0.05);
				float cmask = smoothstep(u_ground[6].x, u_ground[6].y, gdn) * u_ground[13].w;
				if (cmask > 0.0) {
					float cnight = u_ground[1].x;
					float cwave = 0.5 + 0.5 * sin(gt / 15.0 * 1.2 + dot(gg, vec2(0.011, 0.017)));
					vec3 clit = max(rgb, nc) * (1.0 + 0.18 * (1.0 + 0.8 * cnight) * (cwave - 0.5));
					float cpeak = max(max(nc.r, nc.g), max(nc.b, 0.05));
					clit += (nc / cpeak) * ((0.05 + 0.12 * cnight) * (0.4 + 0.6 * cwave) * (0.3 + 0.7 * cpeak));
					rgb = mix(rgb, clamp(clit, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0)), cmask);
				}
			}
			if (ci == 11 || ci == 12) {
				// Liquid: glints where the ripple's slope turns the relief light to the viewer, bubbles in 14 px cells.
				float ge = 3.0;
				float gh0 = Goo_Ground_Height(gg, gt);
				float ghx = Goo_Ground_Height(gg + vec2(ge, 0.0), gt);
				float ghy = Goo_Ground_Height(gg + vec2(0.0, ge), gt);
				vec3 gn = normalize(vec3(-(ghx - gh0) / ge * 14.0, -(ghy - gh0) / ge * 14.0, 1.0));
				vec3 gl = normalize(vec3(-u_ground[2].z, -u_ground[2].w, 0.8));
				float gspec = pow(max(dot(gn, normalize(gl + vec3(0.0, 0.866, 0.5))), 0.0), 50.0);
				rgb += vec3(0.85, 0.95, 0.80) * (gspec * 0.30 * (0.15 + ll) * min(lv, 1.0) * vis);
				float gsec = gt / 15.0;
				vec2 gbc = gg / 14.0;
				vec2 gcid = floor(gbc);
				vec2 gfc = fract(gbc);
				float gper = 4.0 + 5.0 * Goo_Hash(gcid + vec2(9.1, 2.3));
				float gcyc = gsec / gper + Goo_Hash(gcid + vec2(3.7, 8.2)) * 7.0;
				float gcn = floor(gcyc);
				float gf = gcyc - gcn;
				float gshow = step(0.80, Goo_Hash(gcid + vec2(gcn * 1.7, 5.0)));
				vec2 goff = vec2(Goo_Hash(gcid + vec2(gcn, 11.0)), Goo_Hash(gcid + vec2(gcn, 17.0))) * 0.2 + 0.4;
				float grmax = (0.9 + 1.3 * Goo_Hash(gcid + vec2(gcn, 23.0))) / 14.0;
				float gpop = smoothstep(0.80, 0.84, gf);
				float grb = grmax * mix(0.15 + 0.85 * smoothstep(0.0, 0.8, gf), 1.25, gpop);
				vec2 gdv = gfc - goff;
				float gdb = length(gdv);
				float galive = smoothstep(0.0, 0.08, gf) * (1.0 - smoothstep(0.86, 1.0, gf));
				float gflash = gpop * (1.0 - smoothstep(0.84, 0.95, gf));
				float gring = exp(-pow((gdb - grb) / 0.05, 2.0));
				vec2 gsd = grb * 0.5 * normalize(gl.xy + vec2(0.001, 0.001));
				float gspot = exp(-dot(gdv - gsd, gdv - gsd) / (grb * grb * 0.08 + 0.0004));
				float gbub = gshow * galive * (gring * (0.45 + 1.1 * gflash * (1.0 - 0.6 * u_grass[0].w)) + gspot * 0.9 * (1.0 - gpop));
				rgb += vec3(0.80, 1.0, 0.80) * (gbub * 0.30 * (0.2 + ll) * vis);
			}
		}
		// 5. Ice: bluer where thick, a faint ripple of the water below, a slow sheen band, hairline glints.
		// Every term is scaled by ice_w (0 on an edge shared with another class) and blends whole and
		// cracked by the bilinear crack share, so none of it ends at a diamond's edge.
		if (ice_w > 0.0) {
			float il = dot(rgb, lw3);
			float thick = Wc_Noise(gg * u_ice[1].y + vec2(7.3, 2.9));
			float tint = u_ice[1].x * thick * mix(1.0, u_ice[2].z, ice_crack) * ice_w;
			rgb = mix(rgb, rgb * vec3(0.82, 0.93, 1.06), tint);
			float rn = Wc_Noise(gg * u_ice[1].w + vec2(gt * u_ice[0].z * 0.5, -gt * u_ice[0].z * 0.3));
			float ramp = u_ice[1].z * mix(1.0, u_ice[2].w, ice_crack) * (rn * 2.0 - 0.5);
			rgb = mix(rgb, rgb * vec3(0.85, 0.92, 1.0), clamp(ramp, 0.0, 1.0) * ice_w);
			float vis = smoothstep(u_ground[8].z, u_ground[8].w, il);
			float ph = dot(gg, gwind) * u_ice[0].y - gt * u_ice[0].z * 14.0
				+ (Wc_Noise(gg * 0.004 + vec2(11.7, 3.1)) - 0.5) * 6.0;
			float band = pow(max(0.5 + 0.5 * sin(ph), 0.0), 6.0);
			rgb += vec3(0.85, 0.95, 1.0) * (il * u_ice[0].x * (1.0 + u_ice[0].w * gstorm) * band * vis * ice_w);
			// The glint's slow twinkle is phased by smooth noise over the ground, not per cell.
			float hp = Wc_Noise(gg * 0.006 + vec2(2.3, 8.1));
			float tw = 0.65 + 0.35 * sin(gt * 0.003 + hp * 6.2831853);
			rgb += vec3(0.85, 0.95, 1.0) * (il * u_ice[2].x * ice_line * tw * vis * ice_crack * ice_w);
			float ridge = 1.0 - abs(2.0 * Wc_Noise(gg * 0.09 + vec2(5.2, 1.3)) - 1.0);
			rgb *= 1.0 - u_ice[2].y * smoothstep(0.88, 1.0, ridge) * (1.0 - ice_crack) * ice_w;
		}
		// 6. Ground variation: map-fixed macro drift of brightness, saturation and hue (two octaves, tens and hundreds
		// of cells), per ground class. Multiplies the lit colour, so shroud and fog darkness stay.
		if (u_gvar[0].x > 0.5 && is_extra < 0.5 && abs(u_cellLight.w - 7.0) > 0.5) {
			vec4 gva = u_gvarA[ci];
			vec2 vp = v_texcoord3.xy + u_gvar[1].xy;
			if (gva.x + gva.y + gva.z > 0.0) {
				vec2 pn = vp * u_gvar[0].y;
				vec2 pf = vp * u_gvar[0].z;
				float fs = u_gvar[0].w;
				vec3 mc = vec3(
					(Wc_Noise(pn + vec2(3.1, 7.7)) - 0.5) * (1.0 - fs) + (Wc_Noise(pf + vec2(11.3, 2.9)) - 0.5) * fs,
					(Wc_Noise(pn + vec2(41.9, 13.3)) - 0.5) * (1.0 - fs) + (Wc_Noise(pf + vec2(27.1, 61.7)) - 0.5) * fs,
					(Wc_Noise(pn + vec2(77.7, 29.1)) - 0.5) * (1.0 - fs) + (Wc_Noise(pf + vec2(5.9, 93.3)) - 0.5) * fs) * 3.2;
				rgb *= 1.0 + mc.x * gva.x;
				float vl = dot(rgb, lw3);
				rgb = max(mix(vec3(vl, vl, vl), rgb, 1.0 + mc.y * gva.y), vec3(0.0, 0.0, 0.0));
				float ha = mc.z * gva.z;
				vec3 hk = vec3(0.57735, 0.57735, 0.57735);
				rgb = rgb * cos(ha) + cross(hk, rgb) * sin(ha) + hk * (dot(hk, rgb) * (1.0 - cos(ha)));
			}
			// Detail layer read stochastically: no repeat period, not aligned to tiles.
			if (u_gvar[1].w > 0.5 && gva.w > 0.0) {
				vec4 gdw = u_gvarB[ci];
				vec4 gdt = Ground_Detail(vp * u_gvar[1].z);
				float gds = clamp(dot(gdt, gdw) / max(length(gdw), 0.001), -2.5, 2.5);
				rgb *= 1.0 + gds * gva.w * 0.5;
			}
			// Micro scatter: sparse hashed decals, a few per several cells, faded near roads, pavement, cliffs,
			// structures and other ground.
			vec4 gvc = u_gvarC[ci];
			int skind = int(gvc.y + 0.5);
			if (skind == 1 && u_gvar[3].y > 0.5) {
				skind = 4;
			}
			if (gvc.x > 0.0 && skind > 0) {
				vec2 sp = vp * u_gvar[2].x;
				vec2 sid = floor(sp);
				vec4 sh = vec4(Wc_Hash(sid + vec2(3.3, 8.9)), Wc_Hash(sid + vec2(61.7, 12.1)), Wc_Hash(sid + vec2(29.9, 77.3)), Wc_Hash(sid + vec2(5.1, 41.7)));
				float sgate = Wc_Hash(sid + vec2(97.1, 23.9));
				float sfade = 1.0;
				if (field_on) {
					sfade = smoothstep(u_gvar[2].y, u_gvar[2].z, gfield.g) * (1.0 - smoothstep(0.3, 0.8, gfield.r));
				}
				if (u_matGround[0].w > 0.5) {
					float sao = texture2DLod(s_aoField, v_texcoord3.xy * (1.0 / 512.0), 0.0).r;
					sfade *= 1.0 - smoothstep(0.0, u_gvar[2].w, sao);
				}
				if (sgate < gvc.x) {
					rgb *= mix(1.0, Scatter_Decal(skind, sp - sid, sh, u_gvar[3].x), sfade);
				}
			}
		}
		// Context tint on plain ground: wear beside roads and pavement (the plain share field falls toward any
		// other ground; water is left to the dampness above), and a damp, darker look at a cliff's foot.
		if (u_gvar[0].x > 0.5 && is_extra < 0.5 && ca.w > 0.0 && abs(u_cellLight.w - 7.0) > 0.5) {
			vec2 cvp = v_texcoord3.xy + u_gvar[1].xy;
			float irreg = 0.35 + 1.3 * Wc_Noise(cvp * 1.9 + vec2(14.1, 6.3));
			if (field_on && u_gvar[4].x > 0.0) {
				float wear = clamp((1.0 - gfield.g) * 2.0, 0.0, 1.0) * clamp(irreg, 0.0, 1.0);
				if (u_ground[11].w > 0.5) {
					wear *= 1.0 - smoothstep(0.5, 0.8, texture2DLod(s_waterField, v_texcoord3.xy * (1.0 / 512.0), 0.0).b);
				}
				float wl = dot(rgb, lw3);
				rgb = mix(rgb, vec3(wl, wl, wl), u_gvar[4].y * wear) * (1.0 - u_gvar[4].x * wear);
			}
			if (u_cellLight.x > 0.5 && u_gvar[4].z > 0.0) {
				vec2 fq = v_texcoord3.xy - 0.5;
				vec2 fi = floor(fq);
				vec2 ff = fq - fi;
				float own_h = floor(texture2DLod(s_cellHeight, (floor(v_texcoord3.zw + 0.5) + 0.5) * u_cellLight.z, 0.0).r * 255.0 + 0.5);
				vec4 hn = vec4(
					texture2DLod(s_cellHeight, (fi + 0.5) * u_cellLight.z, 0.0).r,
					texture2DLod(s_cellHeight, (fi + vec2(1.5, 0.5)) * u_cellLight.z, 0.0).r,
					texture2DLod(s_cellHeight, (fi + vec2(0.5, 1.5)) * u_cellLight.z, 0.0).r,
					texture2DLod(s_cellHeight, (fi + 1.5) * u_cellLight.z, 0.0).r) * 255.0;
				vec4 up = step(own_h + 1.5, hn) * step(hn, vec4(254.5, 254.5, 254.5, 254.5));
				float foot = dot(up, vec4((1.0 - ff.x) * (1.0 - ff.y), ff.x * (1.0 - ff.y), (1.0 - ff.x) * ff.y, ff.x * ff.y));
				foot = smoothstep(0.0, u_gvar[5].x, foot) * clamp(irreg, 0.6, 1.0);
				float fl = dot(rgb, lw3);
				rgb = max(mix(vec3(fl, fl, fl), rgb, 1.0 + u_gvar[4].w * foot), vec3(0.0, 0.0, 0.0)) * (1.0 - u_gvar[4].z * foot);
			}
		}
		rgb = clamp(rgb, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	}

	/*
	 * Ambient darkening in tight places (docs/gpu_material_maps.md 5a): the cell field, bilinear,
	 * on ground diamonds that are not water, before the wet pavement sheen. It multiplies the
	 * map's own lit colour (the ambient term); GPU lights are added later by the light pass.
	 */
	if (u_matGround[0].w > 0.5 && (!water || shorew) && is_extra < 0.5 && !(u_edgeFade.y > 4.5 && u_edgeFade.y < 5.5)) {
		float ao = texture2DLod(s_aoField, v_texcoord3.xy * (1.0 / 512.0), 0.0).r;
		rgb *= 1.0 - u_matGround[1].x * smoothstep(0.0, u_matGround[1].y, ao);
	}

	// Sun shadow of cliffs and ridges: the difference from the reference sun, whose shadow the art has baked in.
	// Cells outside the playable map have no heights (the horizon field reads them as a pit), so their tiles would take a sun shadow lift the ground beside them does not: they keep the art's own light. EdgeDebug 9 (bench) leaves them in.
	if (u_sunShadow[0].x > 0.5 && (!water || shorew) && is_extra < 0.5 && (owner_inside > 0.5 || u_edgeFade.y > 8.5) && !(u_edgeFade.y > 3.5 && u_edgeFade.y < 4.5)) {
		float slope = Sun_Horizon_Slope(v_texcoord3.xy, (u_edgeFade.y > 5.5 && u_edgeFade.y < 6.5) ? 0.0 : lift_levels * 104.0);
		float k = u_sunShadow[2].w;
		float occ_now = smoothstep(1.0 - k, 1.0 + k, slope * u_sunShadow[1].x);
		float occ_ref = smoothstep(1.0 - k, 1.0 + k, slope * u_sunShadow[1].y);
		float sun_f = (1.0 - u_sunShadow[1].z * occ_now) / (1.0 - u_sunShadow[1].w * occ_ref);
		// Never above 1: the ground is not painted with the reference shadow, so lifting it out of one drew a bright strip along the foot of a cliff that runs along the sun (the low side of the height step), at night and under cloud.
		rgb *= clamp(sun_f, 0.35, 1.0);
		rgb = min(rgb, vec3(1.0, 1.0, 1.0));
	}

	float out_a = 0.0;	// Only written while the water treatment is on (WRITE_A); 0 = no water.
	if (water) {
		/*
		 * Layers over the lit art (the map's light level, fog and shroud darkness are already in
		 * rgb; every added light is scaled by the water's own lit brightness, so nothing glows in
		 * the dark or under shroud). All fade to nothing at the shore line (wshore).
		 */
		float t = u_water[0].x;
		float day = 1.0 - u_water[1].w;
		float lum = dot(rgb, vec3(0.299, 0.587, 0.114));
		float lit = min(lum / u_water[7].z, 1.25);
		float wsb = 1.0;		// Water share of the pixel: 1 on water tiles, the art's blueness on a shore tile.
		if (shorew) {
			wsb = smoothstep(u_waterFlow[2].z, u_waterFlow[2].w, (rgb.b - rgb.r) / max(rgb.r + rgb.g + rgb.b, 0.02));
			wshore *= wsb;
		}

		// 1. Depth tint: shallows lighter and greener, open water darker and bluer.
		float deep = smoothstep(u_water[8].y, u_water[8].z, wd);
		deep = max(deep, u_sea[4].x * wsea);
		vec3 tint = mix(u_water[9].xyz, u_water[10].xyz, deep);
		rgb *= mix(vec3(1.0, 1.0, 1.0), tint, u_water[8].x * wshore);
		if (wsea > 0.002) {
			// Rough water: darker, greyer and less see-through (fewer caustics below).
			float dk = wsea * wshore;
			float grey = dot(rgb, vec3(0.299, 0.587, 0.114));
			rgb = mix(rgb, vec3(grey, grey, grey), u_sea[3].z * dk) * (1.0 - u_sea[3].y * dk);
		}

		// 3. Caustics: a shifting light net over the shallows, by day, carried by the waves.
		float cdepth = (1.0 - smoothstep(0.5, u_water[12].x, wd)) * wshore * smoothstep(0.2, 0.8, day) * (1.0 - u_sea[3].w * wsea);
		if (cdepth > 0.01) {
			vec2 cq = wg * u_water[11].y + wgrad * 6.0;
			float cs = t * u_water[11].z;
			float n1 = Wc_Noise(cq + vec2(cs, cs * 0.6));
			float n2 = Wc_Noise(cq * 1.37 + vec2(-cs * 0.8, cs * 0.5) + vec2(7.7, 3.1));
			float c = pow(max((1.0 - abs(2.0 * n1 - 1.0)) * (1.0 - abs(2.0 * n2 - 1.0)), 0.0), u_water[11].w);
			rgb *= 1.0 + u_water[11].x * c * cdepth;
		}

		// 2. Wave surface: slopes toward the light brighter, the sky caught by tilted facets.
		vec3 nrm = Wc_Normal(wgrad);
		vec3 vdir = Wc_View();
		float slope = clamp(dot(nrm.xy, vec2(-0.55, -0.83)) * 4.0, -1.0, 1.0);
		rgb *= 1.0 + u_water[6].x * slope * wshore;
		float ndv = clamp(dot(nrm, vdir), 0.0, 1.0);
		float fres = pow(max(1.0 - ndv, 0.0), 5.0) - 0.0021;		// Change from flat water (0.98 x).
		vec3 refl = reflect(-vdir, nrm);
		float sheen = pow(clamp(dot(refl, vec3(-0.449, -0.849, 0.280)), 0.0, 1.0), u_water[6].w);
		vec3 sky = (u_water[7].w > 0.5) ? vec3(0.86, 0.90, 0.95) : vec3(0.78, 0.88, 1.0);
		float ion_share = u_sea[6].y * u_sea[6].z;
		vec3 storm_tint = u_sea[7].xyz;
		if (wsea > 0.002) {
			// Under heavy cloud the sky in the water is grey, and the storm's own colour tints it.
			sky = mix(sky, vec3(0.62, 0.66, 0.72), min(u_sea[4].z * wsea * 2.0, 1.0));
			sky *= mix(vec3(1.0, 1.0, 1.0), 0.55 + 0.45 * storm_tint, ion_share);
		}
		rgb += sky * (lit * wshore * (fres * 7.8 * u_water[6].y + u_water[6].z * sheen) * (1.0 - u_sea[4].z * wsea));
		// Sun sparkles: only the steepest facets of the small waves catch it (moves with them).
		float glint = pow(clamp(dot(refl, vec3(-0.501, -0.751, 0.431)), 0.0, 1.0), u_water[7].y);
		rgb += vec3(1.0, 0.97, 0.90) * (glint * u_water[7].x * lit * day * wshore * (1.0 - u_sea[4].y * wsea));

		// 4. Shore foam: two soft broken lines lapping in and out along the shore distance,
		// each stretch of coast on its own timing; and the churn below a waterfall.
		float lt = t * u_water[13].y + Wc_Noise(wg * 0.004) * 6.2832;
		float lap1 = 0.5 + 0.5 * sin(lt);
		float lap2 = 0.5 + 0.5 * sin(lt - 1.9);
		float reach_k = 1.0 + u_sea[5].y * wsea;
		float width_k = 1.0 + u_sea[5].z * wsea;
		float x1 = (wd - (u_water[12].z + u_water[12].w * reach_k * lap1)) / (u_water[13].x * width_k);
		float x2 = (wd - (u_water[12].z + u_water[13].w + u_water[12].w * reach_k * lap2)) / (u_water[13].x * width_k * 1.3);
		float lines = max(exp(-x1 * x1) * (0.55 + 0.45 * (1.0 - lap1)), exp(-x2 * x2) * u_water[13].z);
		float brk = smoothstep(0.30, 0.70, Wc_Noise(wg * u_water[14].x + vec2(t * 0.01, -t * 0.004)));
		float foam = lines * mix(0.35, 1.0, brk) * u_water[12].y * (1.0 + u_sea[5].x * wsea);
		float capfoam = 0.0;
		if (wchurn > 0.004) {
			float boost = 1.0 + u_water[15].x * u_water[14].w;
			vec2 bo = wgrad * 4.0 + vec2(0.0, -t * 0.05);
			float bn = Wc_Noise(wg * 0.11 + bo);
			if (wfs > 0.004) {
				bn = mix(Wc_Noise((wg - wflow * (wph1 * u_water[14].z)) * 0.11 + bo), Wc_Noise((wg - wflow * (wph0 * u_water[14].z)) * 0.11 + bo), wfw);
			}
			float boil = smoothstep(0.25, 0.70, bn);
			foam = max(foam, wchurn * u_water[14].y * boost * mix(0.4, 1.0, boil));
		}
		if (wfs > 0.1) {
			// Foam streaks stretched along the current, carried by it and thinning as it calms.
			vec2 fd = wflow / wfs;
			vec2 fa = vec2(-fd.y, fd.x);
			float sk = u_waterFlow[0].z;
			vec2 ga = wg - wflow * (wph0 * u_water[14].z);
			vec2 gb = wg - wflow * (wph1 * u_water[14].z);
			float na = 0.65 * Wc_Noise(vec2(dot(ga, fd), dot(ga, fa) * 8.0) * sk) + 0.35 * Wc_Noise(vec2(dot(ga, fd), dot(ga, fa) * 8.0) * (sk * 2.3) + vec2(5.1, 9.7));
			float nb = 0.65 * Wc_Noise(vec2(dot(gb, fd), dot(gb, fa) * 8.0) * sk) + 0.35 * Wc_Noise(vec2(dot(gb, fd), dot(gb, fa) * 8.0) * (sk * 2.3) + vec2(5.1, 9.7));
			float streak = smoothstep(0.5, 0.75, mix(nb, na, wfw)) * smoothstep(0.3, 0.8, wfs) * u_waterFlow[0].y;
			foam = max(foam, streak);
		}
		if (wsea > u_sea[2].z) {
			// Whitecaps on the steepest crests and foam streaks, both carried with the wind.
			vec2 wdir = u_water[1].xy;
			vec2 wacr = vec2(-wdir.y, wdir.x);
			float tw = t + u_sea[0].x;
			float al = dot(wg, wdir);
			float ac = dot(wg, wacr);
			float capk = smoothstep(u_sea[2].z, u_sea[2].w, wsea) * u_sea[3].x;
			vec2 cq = vec2(al * u_sea[8].x - tw * u_sea[8].y, ac * u_sea[7].w);
			float cn = 0.65 * Wc_Noise(cq) + 0.35 * Wc_Noise(cq * 2.1 + vec2(3.3, 8.1));
			float crest = smoothstep(u_sea[5].w, u_sea[5].w + 0.22, length(wgrad));
			vec2 sq = vec2(al * u_sea[8].x * 0.18 - tw * u_sea[8].y * 0.3, ac * u_sea[7].w * 1.1);
			float sn = 0.7 * Wc_Noise(sq + vec2(21.3, 4.4)) + 0.3 * Wc_Noise(sq * 2.3 + vec2(5.1, 9.7));
			capfoam = max(smoothstep(0.50, 0.72, cn) * crest, 0.55 * smoothstep(0.58, 0.80, sn));
			foam = max(foam, capfoam * capk);
			// Spray at a shore the wind blows onto: flecks just off the line, driven along the wind.
			if (u_sea[4].w > 0.0 && wsea > 0.3 && wd < 1.4 && u_water[15].y > 0.5) {
				vec2 cp = v_texcoord3.xy;
				float rx = texture2DLod(s_waterField, (cp + vec2(0.5, 0.0)) * (1.0 / 512.0), 0.0).r - texture2DLod(s_waterField, (cp - vec2(0.5, 0.0)) * (1.0 / 512.0), 0.0).r;
				float ry = texture2DLod(s_waterField, (cp + vec2(0.0, 0.5)) * (1.0 / 512.0), 0.0).r - texture2DLod(s_waterField, (cp - vec2(0.0, 0.5)) * (1.0 / 512.0), 0.0).r;
				vec2 gd = vec2(rx - ry, rx + ry);
				float gl = length(gd);
				if (gl > 0.0005) {
					float windward = smoothstep(0.35, 0.9, -dot(gd / gl, wdir));
					float band = smoothstep(0.5, 0.65, wd) * (1.0 - smoothstep(0.75, 1.4, wd));
					float fl = smoothstep(0.60, 0.82, 0.6 * Wc_Noise(wg * 0.30 - wdir * (tw * 0.35)) + 0.4 * Wc_Noise(wg * 0.8 - wdir * (tw * 0.9) + vec2(4.0, 1.0)));
					foam = max(foam, windward * band * fl * smoothstep(0.3, 0.8, wsea) * u_sea[4].w);
				}
			}
		}
		foam = min(foam, 0.85) * smoothstep(0.45, 0.55, wd) * wsb;
		vec3 foam_col = vec3(0.86, 0.90, 0.93) * mix(vec3(1.0, 1.0, 1.0), 0.6 + 0.4 * u_sea[7].xyz, u_sea[6].y * u_sea[6].z);
		rgb = mix(rgb, foam_col * min(lit, 1.1), foam);
		if (wsea > 0.002 && u_sea[6].x > 0.002) {
			// A lightning flash lights the whitecaps and the steepest crests (not under shroud).
			float seen = smoothstep(0.01, 0.12, lum);
			float crest_lit = max(foam, smoothstep(0.25, 0.9, length(wgrad)) * wsea);
			vec3 fcol = mix(vec3(1.0, 1.0, 1.0), 0.55 + 0.45 * u_sea[7].xyz, u_sea[6].y * u_sea[6].z);
			rgb += fcol * (u_sea[6].x * u_sea[6].w * wshore * seen * (0.15 + 0.85 * crest_lit));
		}

		if (u_sea[9].z > 0.5) {
			// Analysis view (hidden, [Debug] WaterAnalysisView): class colour from red (stream) through orange (river), yellow (pond)
			// and green (lake) to blue (open sea), and the current's arrows at every cell: longer when faster.
			float cc = clamp(wcl, 0.0, 1.0);
			vec3 ccol = (cc < 0.25) ? mix(vec3(1.0, 0.1, 0.1), vec3(1.0, 0.55, 0.1), cc * 4.0)
				: ((cc < 0.5) ? mix(vec3(1.0, 0.55, 0.1), vec3(1.0, 0.95, 0.2), (cc - 0.25) * 4.0)
				: ((cc < 0.75) ? mix(vec3(1.0, 0.95, 0.2), vec3(0.2, 0.9, 0.3), (cc - 0.5) * 4.0)
				: mix(vec3(0.2, 0.9, 0.3), vec3(0.15, 0.4, 1.0), (cc - 0.75) * 4.0)));
			rgb = mix(rgb, ccol, 0.5 * wsb);
			vec2 dcp = v_texcoord3.xy;
			vec2 dcf = fract(dcp) - 0.5;
			vec2 dfl = (texture2DLod(s_waterFlow, (floor(dcp) + 0.5) * (1.0 / 512.0), 0.0).rg * 255.0 - 128.0) * (1.0 / 127.0);
			float dgl = length(dfl);
			if (dgl > 0.03) {
				vec2 dd = vec2(dfl.x + dfl.y, dfl.y - dfl.x) * (0.70710678 / dgl);
				float dal = dot(dcf, dd);
				float dac = abs(dot(dcf, vec2(-dd.y, dd.x)));
				float dln = 0.12 + 0.30 * dgl;
				float shaft = (1.0 - smoothstep(0.035, 0.06, dac)) * step(-dln, dal) * step(dal, dln);
				float head = step(dac, (dln - dal) * 0.6) * step(dln - 0.2, dal) * step(dal, dln);
				rgb = mix(rgb, vec3(1.0, 1.0, 1.0), max(shaft, head) * wsb);
			}
		}
		rgb = min(rgb, vec3(1.0, 1.0, 1.0));
		out_a = (wsb > 0.5) ? u_water[5].w : 0.0;

	}
	if (paved) {
		/*
		 * Wet pavement: a little darker and more saturated, a cool sky sheen in slow puddle
		 * patches fixed to the map, a little stronger while rain is falling. Everything is
		 * scaled by the pavement's own lit brightness (the map's light level, fog and shroud
		 * darkness are already in rgb), so it never glows in the dark; lights reflect on it in
		 * the light pass, which finds it by the mark written here.
		 */
		float pw = u_pave[0].x;
		vec2 pfrag = floor(gl_FragCoord.xy);
		if (u_terrainParams.z > 0.5) {
			pfrag.y = floor(1.0 / u_terrainParams.y + 0.5) - 1.0 - pfrag.y;
		}
		vec2 ppx = pfrag + u_water[0].yz;
		float plum = dot(rgb, vec3(0.299, 0.587, 0.114));
		rgb = max(mix(vec3(plum, plum, plum), rgb, 1.0 + u_pave[1].y * pw), vec3(0.0, 0.0, 0.0)) * (1.0 - u_pave[1].x * pw);
		vec2 pq = ppx * u_pave[2].x;
		float puddle = 0.5 + 0.25 * (sin(pq.x + 1.7 * sin(pq.y * 0.7)) + sin(pq.y * 1.3 - 1.3 * sin(pq.x * 0.9)));
		float film = pw * mix(u_pave[1].w, 1.0, smoothstep(0.45, 0.75, puddle));
		// No moving fine pattern: light pools multiply this pixel, and one would show as dots sliding in the light.
		rgb += vec3(0.80, 0.88, 1.0) * (plum * film * (u_pave[1].z + u_pave[2].y * u_pave[0].y));
		rgb = min(rgb, vec3(1.0, 1.0, 1.0));
		out_a = u_pave[0].w;
	}

	if (ghost_g > 0.5) {
		// Dark seams, then the dust the fall raises (powder in the snow theatre) coating the rock; both keep the lit darkness.
		float dust_k = smoothstep(0.2, 0.6, ghost_t) * 0.55;
		float gl = dot(rgb, vec3(0.299, 0.587, 0.114));
		vec3 dust = (u_water[7].w > 0.5) ? vec3(gl * 1.32, gl * 1.34, gl * 1.40) : vec3(gl * 1.28, gl * 1.18, gl * 1.02);
		rgb = mix(rgb, min(dust, vec3(1.0, 1.0, 1.0)), dust_k);
		rgb *= 1.0 - 0.6 * ghost_crack;
	}

	if (u_edgeFade.x > 0.0) {
		vec2 efrag = floor(gl_FragCoord.xy);
		if (u_terrainParams.z > 0.5) {
			efrag.y = floor(1.0 / u_terrainParams.y + 0.5) - 1.0 - efrag.y;
		}
		vec2 epx = efrag + 0.5 + u_water[0].yz;
		if (epx.x < u_edgeBox.x || epx.x > u_edgeBox.y || epx.y < u_edgeBox.z || epx.y > u_edgeBox.w) {
			discard;
		}
		// Bench only ([Benchmark] EdgeDebug, u_edgeFade.y): 1 tints the tiles of cells outside the playable map magenta, 3 paints playable tiles white and the rest black.
		if (u_edgeFade.y > 0.5 && u_edgeFade.y < 1.5 && owner_inside < 0.5) {
			rgb = mix(rgb, vec3(1.0, 0.0, 1.0), 0.75);
		} else if (u_edgeFade.y > 2.5 && u_edgeFade.y < 3.5) {
			rgb = vec3(owner_inside, owner_inside, owner_inside);
		}
	}
	if ((u_cellLight.w > 0.5 && u_cellLight.w < 3.5) || u_cellLight.w > 7.5) {
		// Debug view (viewdiag LatDebug): 1 the field code (hue the class; dark not open, dim a transition piece), 2 the pixel's share of each group as a colour (dim where it keeps its own art), 3 ground class, 8 the pixel's classic ground, 9 the ground with its largest share.
		float dm = u_cellLight.w > 7.5 ? 2.0 : u_cellLight.w;
		vec3 dc = vec3(0.3, 0.3, 0.3);
		float kc = dm < 1.5 ? mod(dbg_code, 16.0) + 2.0 : kind;
		vec3 dhue = vec3(fract(kc * 0.37 + 0.1), fract(kc * 0.61 + 0.5), fract(kc * 0.83 + 0.3));
		if (dm < 1.5) {
			dc = dbg_code < 15.5 ? vec3(0.12, 0.12, 0.12) : dhue * (Lat_Bit(dbg_code, 64.0) > 0.5 ? 0.5 : 1.0);
		} else if (dm < 2.5) {
			dc = dbg_lo.x * vec3(0.47, 0.31, 0.16) + dbg_lo.y * vec3(1.0, 0.9, 0.31) + dbg_lo.z * vec3(0.6, 0.6, 0.6)
				+ dbg_hi.x * vec3(0.16, 0.78, 0.16) + dbg_hi.y * vec3(0.0, 1.0, 0.78) + dbg_hi.z * vec3(0.24, 0.24, 1.0);
			dc = lat_px ? dc * ((lat_moved || u_cellLight.w > 7.5) ? 1.0 : 0.6) : vec3(0.0, 0.0, 0.35);
		} else {
			dc = dhue;
		}
		rgb = (kind > 1.5 && kind < 17.5) ? dc : rgb * 0.3;
	}
	gl_FragData[0] = vec4(rgb, out_a);

	/*
	 * G-buffer (gpumaterial.h): the ground normal from the cell's ramp (bilinear over the game's
	 * corner heights; v_texcoord3 holds the map position, its fraction the place in the cell)
	 * plus the art's relief, in ground axes (x screen right, y toward the viewer, z up). Extra
	 * images (the raised ridges, cliff faces, upright parts) carry the same ground id with the
	 * relief alone (no ramp), so the light pass still knows them for terrain; water: no data.
	 */
	vec4 geom = vec4(0.0, 0.0, 0.0, 0.0);
	if (u_matGround[0].x > 0.5 && (!water || shorew)) {
		vec4 c = u_ramp[int(clamp(ramp, 0.0, 20.0))];
		vec2 f = fract(v_texcoord3.xy);
		float hx = mix(c.y - c.x, c.z - c.w, f.y);		// d height / d map X (levels per cell).
		float hy = mix(c.w - c.x, c.z - c.y, f.x);		// d height / d map Y.
		vec2 g = vec2(hx - hy, hx + hy) * (0.70710678 * u_matGround[0].z * (1.0 - is_extra)) + relief_g * u_matGround[0].y;
		vec3 n = normalize(vec3(-g.x, -g.y, 1.0));
		float key_low = mod(depth_units, 256.0);
		geom = vec4((128.0 + 127.0 * n.x) / 255.0, (128.0 + 127.0 * n.y) / 255.0, key_low / 255.0, 32.0 / 255.0);
	}
	gl_FragData[1] = geom;
}
