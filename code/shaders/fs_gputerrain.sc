$input v_texcoord0, v_texcoord1, v_texcoord2, v_texcoord3, v_texcoord4

#include <bgfx_shader.sh>
#include "water_common.sh"
#include "grass_common.sh"

// One pixel of IsometricTileTypeClass::Draw_Tile:
//   colour = IntensityTranslator[band][index], band = AlphaLightingRemap[shade][alpha buffer]
//   depth  = (u16)(base + z byte), written only where the test (*zptr >= depth) passes.
// The tile atlas is RG8: R = palette index, G = Z byte. The colour table is RG8 holding the
// drawer's 565 values (low byte, high byte), expanded here with bit replication.
SAMPLER2D(s_tileAtlas,  0);
SAMPLER2D(s_lightRt,    1);
SAMPLER2D(s_bandRemap,  2);
SAMPLER2D(s_paletteLut, 3);
// Per-cell water field (gputerrain.cpp, N x N cells (field_common.sh), linear; WATER_FIELD_UV): r shore distance / reach,
// g waterfall churn, b mist proximity, a crater puddles (not used here).
// Beside it (WATER_FLOW_UV) the water bodies and currents (Water_Build_Flow): rg = flow vector
// in ground axes, 128/255 = zero, strength 0..1 (the length; a fall's current and a river's, the stronger),
// b = body class (waterbody.h: 0 narrow stream .. 1 open sea), a = body shape (0 open .. 1 long and thin).
SAMPLER2D(s_waterField, 4);
// Displaced water (waterdisp.h, docs/gpu_water_displacement.md): xy its slope over the ground, z height, w foam, repeating.
SAMPLER2D(s_waterDisp, 7);
// x strength (0 off), y texture sides a cell, z shading per unit of slope, w foam strength.
uniform vec4 u_waterDisp;
// x flow turbulence (extra wave height at full strength), y flow foam, z foam fleck wave number (per ground px),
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
 * Map edge clip (shroudfx.cpp ShroudFX_Map_Clip_Params): u_edgeBox is a box in absolute world pixels (left, right,
 * top, bottom), u_edgeFade.x 1 when it applies. No ground is drawn past it, whatever the tile, its extra image or
 * the cell it belongs to. With the soft edge it is the line the shroud over the map outside the playable area is
 * complete on, so the cut is never seen; without it, the line through the centres of the outermost playable cells.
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
// The hour on water: [0] the sky's colour over noon's (1 at noon), what the weather leaves of the glint;
// [1] the sun's or moon's colour over noon's, the share of it in the broad sheen; [2] the low light's path: strength,
// sharpness, how low the sun stands 0 .. 1 (grass reads it), how strong the sun's or moon's path is now; [3] the tint the
// colour table gives the art (the scenario's tint, luma 1), the sparkles' gain. waterglint.h: [4] the sun's direction and
// [5] the path's (moon at night), each with its spread; [6] the part of the view shown: left, top (view px), 2 / width,
// 2 / height; [7] multi-lobe water light diffusion: master gain, virtual telephoto fov_y, sun presence 0 .. 1, moon strength 0 .. 1.
uniform vec4 u_waterSky[8];
#ifdef TERRAIN_SHEETS
// Still water in a tile's own picture (gputerrain.h GpuWaterLook STILL_*): [0] the sky it mirrors, what a cloud adds, the clouds' wave number, their
// speed; [1] a ring's shade, the sky on its flank, on, the slope that gives half the shade.
uniform vec4 u_still[2];
#endif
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
 * s_tibField: the per-cell ground field, RGBA8, two squares of N x N side by side, linear. The first: r Tiberium
 * and vein proximity, g the plain share (the plain classes and natural ground of no class: cliffs, rock slopes), b ice,
 * a cracked ice. Plain and ice effects are weighted by smoothstep(0.5, 1, g or b), which is 0 on every edge shared
 * with a cell of another kind. The second: the macro drift of each cell (r brightness, g saturation, b hue: the map's
 * slow noise there times the swing of the cell's class, 128 none, 1 and 255 -/+ GpuGroundLook::VAR_FIELD_RANGE),
 * read between cell centres by every tile that is not water, so the drift has no step at any cell border and costs
 * no noise here. Kind 2 (class 0) is natural ground of no class: it takes the tint, the soil bleeding and the drift
 * of the ground beside it and nothing else.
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
#ifdef TERRAIN_SHEETS
SAMPLER2D(s_sheetNoise, 11);		// Its last row holds this field and s_latField's (ground_sheets.sh): the sheets take slots 5 and 10.
#else
SAMPLER2D(s_tibField, 5);
#endif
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
// Clumps (grass_common.sh, GpuGroundLook CLUMP_*): [4] clump size (ground px, 0: off), outward lean, own slant, wind push;
// [5] tuft light, gap darkening, wind phase spread (radians), storm push share; [6] dry share, dry tint, Tiberium wilt, backlight.
uniform vec4 u_grass[7];
// Dew and dust of the atmosphere options on open ground (gputerrain.h GpuGroundLook FILM_*, atmosfeatures.h Dew_Wet,
// Dust_Film), or accumulated snow dusting on snow theaters; zero draws nothing. [0] dew 0..1, dew darken, dew saturate,
// dust/snow 0..1; [1] the dust/snow colour, share.
uniform vec4 u_groundFilm[2];

/*
 * Ground variation (gputerrain.h GpuGroundLook VAR_*, docs/gpu_ground_shading.md, Ground variation). Every term is a
 * function of the cell position and the map seed, never of time. Class tables by ground class:
 * u_gvarA bright, sat, hue (not read here: the macro drift takes them per cell from the ground field), detail strength (already scaled by the Developer page and the snow theatre);
 * u_gvarB detail channel weights; u_gvarC scatter density, scatter kind.
 *   [0] on, macro wave number near, far, far share (the macro's noise is evaluated per cell on the CPU)
 *   [1] seed x, seed y (cells), 1 / cells per detail repeat, detail on
 *   [2] scatter sub-cells per cell, scatter fade lo, hi, ao
 *   [3] scatter softness, snow theatre, look scale, the drift a full byte of the macro field stands for (0: no macro drift)
 *   [4] wear, wear desaturation, cliff foot darkening, cliff foot saturation
 *   [5] cliff foot full at, then the absolute pixel of the map's corner (cell 0, 0 at level 0) x and y, and the pixels a level lifts a tile
 */
#ifndef TERRAIN_SHEETS
SAMPLER2D(s_gvarDetail, 11);
#endif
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
 *   u_matGround[1]: darkening most, darkening full at, pavement relief strength (0 off), cliff face tilt (0 off)
 * Pavement and paved roads (kind 36 dry, 32 wet) write their art's relief to the normal, not to the colour. A pixel of
 * an extra image that the sun shadow's fine height map places on a cliff face writes a normal facing down the slope.
 *   u_ramp[ramp]: the four corner heights in levels, map corners (0,0) (1,0) (1,1) (0,1).
 * s_aoField: per-cell ambient darkening 0..1 (gputerrain.cpp Ao_Update_Field), R8 N x N; with u_matGround[0].w 2 or
 * more the contact field instead (Contact_Update_Field), RGBA8 4N x 4N: R contact, G the per-cell darkening at
 * that point, B what casts there (ContactDebug); ContactDebug 1 binds the ground reference (R16, leptons x 16).
 * v_texcoord2.z: flags 1 depth tested, 2 extra image, 4 x the ramp type (0..20) or HD cliff level code (21..28).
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
 * above or below its own (no light across a cliff); an extra image takes the same blend at the point of its diamond
 * straight below the pixel on the screen, so its light has no step from cell to cell along a cliff.
 * v_texcoord3.zw is the tile's cell. u_cellLight: x on, y the base table's row with a level
 * scale of one, z 1 / field size.
 */
SAMPLER2D(s_cellLight, 8);
SAMPLER2D(s_cellHeight, 9);
uniform vec4 u_cellLight;
/*
 * s_cellHeight is one R8 atlas of 4N x 5N texels, point sampled: the cell heights in the first N rows and columns,
 * the transition-piece share masks beside them, columns N..N+767, rows 0..383 (768 x 384, 16 x 16 slots of one diamond,
 * LatBlend::Piece_Shares), and the fine water depth below them (gputerrain.cpp Water_Depth_*, waterdepthfield.h): four
 * texels a cell, the 4N rows after them, the distance to the bank in cells / u_wdepth[0].w. CELL_H_UV turns a uv over
 * the field into the atlas's.
 * u_wdepth[0]: x on, y the bed's reach (cells), z strength, w depth range (cells); u_wdepth[1]: rgb the bed colour, w rain share.
 */
#define CELL_H_UV(uv) ((uv) * vec2(0.25, 0.2))
uniform vec4 u_wdepth[2];

/*
 * Blended ground (gputerrain.cpp Lat_*, latblend.h, docs/gpu_ground_shading.md, Blended ground). s_latField, RGBA16,
 * N x N, point: per open ground cell the atlas position of the diamond it drew (r, g), its share mask slot in the
 * high byte of b and a code (a: the ground class in the low four bits, 16 open, 64 transition piece, the group from
 * bit 8); the low byte of b holds the neighbours that are stock slopes (LatBlend::SLOPE_NEAR_*). A stock slope's
 * texel has code 32 too (drawn as clear ground under the field) and holds the atlas place of its light box (r, g) and
 * the rows of raised art above its diamond (b). A cell that is not open ground holds only the group it stands in for, from bit 8 of a. s_latMask, R8,
 * 16 x 16 slots of one diamond, point: the share of each pixel of a transition piece that is its family's ground
 * (LatBlend::Piece_Shares); the rest is clear ground. s_latWide, RGBA8, bilinear, one image 2N x 3N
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
 * u_latPlain: [4 g] .. [4 g + 3] the atlas positions of up to eight plain tiles of group g; [28] and [29] the ground
 * class of each group's plain tile (-1: none).
 * u_latTone: [g] the mean colour of group g's plain tiles and its band; [7] the tone drift of clear, sand and rough.
 * u_latFringe: [2 (g - 2)] and [2 (g - 2) + 1] the painted tone of family g by its share of the pixel, eight steps.
 */
#ifndef TERRAIN_SHEETS
SAMPLER2D(s_latField, 10);
#endif
SAMPLER2DARRAY(s_hdTileAtlas, 13);
SAMPLER2D(s_latWide, 14);
SAMPLER2D(s_latNoise, 15);
uniform vec4 u_latBlend[6];
uniform vec4 u_latPlain[30];
uniform vec4 u_latTone[8];
uniform vec4 u_latFringe[10];
// High-definition terrain pages (hdterrain.h): non-sheet RG8 origins use twice the HD page Y to leave room for masks.
// u_hdParams: x on, y allocated layers, z mip lod (2 at 1x, 1 at 2x, 0 at 4x), w world supersample factor (1, 2 or 4).
// u_hdBaseTint: rgb the base colour table's scale at its mid row, w 1 / mid row.
uniform vec4 u_hdParams;
uniform vec4 u_hdBaseTint;

/*
 * Sun shadow from the ground's own heights (sunshadow.h, docs/gpu_lighting.md section 27). s_sunOcc is RG16, four texels a
 * cell and axis, heights in leptons x 16, in two pages (gputerrain.cpp Sun_Tex_Rows; u_sunPage x the fine page's rows per
 * cell over the texture's rows, y where the deck page begins). The fine page: R the fine field (cell heights bilinear, a
 * step of two levels or more sharpened to a quarter cell across its mid contour), zero under shroud and off the map; G the
 * larger of the cell's reach (the height under which a receiver there can be in a cliff's shadow at all, sunshadow.h
 * Build_Reach) and its deck reach. The deck page: R 1 where an intact elevated span's deck covers the cell; G the deck
 * reach, the highest deck within DECK_REACH cells toward the sun (0: no span can shade the cell; sunshadow.h
 * Ground::Deck_Reach_Cell). u_sunShadow: [0] on (2 where the map has mountains: the fine page's R says in its lowest
 * bit whether the texel lies at one), direction to the sun (map x, y), the far samples' growth; [1] x shadow length per height,
 * y samples at the fixed step, z darkness, w share of it a face in its own shade takes; [2] first sample and step
 * (leptons), bias, edge half width; [3] x 1 / the map's width in cells, y cells a face pixel's ray starts in front of
 * its wall, z the reach map's fall over its slack (0: the reach is not used), w what a shadow's edge loses per cell
 * beyond that fall (sunshadow.h March_Limit; REACH_SLACK 3 and REACH_MARGIN 1.5 cells are repeated below). u_sunPage.z: 1 in
 * the snow theatre. The sample and halving counts and the face thresholds are sunshadow.h MARCH_STEPS, MARCH_REFINE, MARCH_REFINE_ROCK,
 * MARCH_BURY, WALL_LO, WALL_HI, FACE_REACH, FACE_WIDE_1, FACE_WIDE_2, FACE_LIT, FACE_DARK, TURN_LUM_LO, TURN_LUM_HI, TURN_FLOOR,
 * SNOW_SHADE_R/G/B.
 */
SAMPLER2D(s_sunOcc, 12);
uniform vec4 u_sunShadow[4];
uniform vec4 u_sunPage;
// Soft terrain (softterrain.h): x = smooth normal on (0/1), y = sun/sky slope strength,
// z = 3D cliff ground contact AO & scree wash on (0/1, gated on Options.Cliffs3D), w = gradient page V start in s_sunOcc (0 when off).
uniform vec4 u_softTerrain;

vec2 Sun_Uv(vec2 cells)
{
	return vec2(cells.x * u_sunShadow[3].x, cells.y * u_sunPage.x);
}

vec2 Sun_Deck_Uv(vec2 cells)
{
	return vec2(cells.x * u_sunShadow[3].x, cells.y * u_sunPage.x + u_sunPage.y);
}

vec2 Soft_Grad_Map(vec2 cells)
{
	float inv_side = max(u_sunShadow[3].x, 1.0e-6);
	float side = 1.0 / inv_side;
	vec2 c = clamp(cells, vec2(0.125, 0.125), vec2(side - 0.125, side - 0.125));
	vec2 uv = vec2(c.x * inv_side, c.y * u_sunPage.x + u_softTerrain.w);
	return (texture2DLod(s_sunOcc, uv, 0.0).rg - 0.5) * 4.0;
}

// The fine page at p (cells): x the fine field, y the larger of the reach and the deck reach (leptons).
vec4 Sun_Here(vec2 p)
{
	vec2 t = texture2DLod(s_sunOcc, Sun_Uv(p), 0.0).rg * (65535.0 / 16.0);
	return vec4(t.x, t.y, 0.0, 0.0);
}

float Sun_Fine(vec2 cells)
{
	return texture2DLod(s_sunOcc, Sun_Uv(cells), 0.0).r * (65535.0 / 16.0);
}

#ifdef TERRAIN_SHEETS
// The TMP depth byte orders overlaps. It can change abruptly between two pictures of the same wall.
// For lighting only, intersect the view ray with the continuous sun height field between foot and crest.
// A level raises the picture by 12 pixels, or half a cell along each axis. Finish with linear interpolation
// so even a shallow slope has no visible steps between successive bisections.
void Sun_Cliff_Point(inout vec2 p, inout float z, float lift, float code)
{
	bool half_wall = code > 25.5;
	float lo = max(0.0, lift - code + (half_wall ? 26.0 : 21.0)) * 104.0;
	float hi = lo + (half_wall ? 208.0 : 416.0);
	vec2 ray = p - z / 208.0;
	// At a bend the ray can hit a second slope behind the visible one. Start at the
	// near end and bracket the first crossing, including a flat patch on the rim.
	if (Sun_Fine(ray + hi / 208.0) >= hi) {
		p = ray + hi / 208.0;
		z = hi;
		return;
	}
	float stride = (hi - lo) * 0.25;
	for (int i = 0; i < 4; ++i) {
		lo = hi - stride;
		if (Sun_Fine(ray + lo / 208.0) >= lo || i == 3) {
			break;
		}
		hi = lo;
	}
	for (int step_index = 0; step_index < 5; ++step_index) {
		float mid = 0.5 * (lo + hi);
		if (Sun_Fine(ray + mid / 208.0) > mid) {
			lo = mid;
		} else {
			hi = mid;
		}
	}
	float a = max(0.0, Sun_Fine(ray + lo / 208.0) - lo);
	float b = max(0.0, hi - Sun_Fine(ray + hi / 208.0));
	z = mix(lo, hi, a / max(0.001, a + b));
	p = ray + z / 208.0;
}

// True where the fine texel that holds p (cells) lies at a mountain (sunshadow.h Rock_At).
bool Sun_Rock(vec2 p)
{
	if (u_sunShadow[0].x < 1.5) {
		return false;
	}
	float code = floor(texture2DLod(s_sunOcc, Sun_Uv((floor(p * 4.0) + 0.5) * 0.25), 0.0).r * 65535.0 + 0.5);
	return fract(code * 0.5) > 0.25;
}
#endif

// The steepest slope up toward the sun over the fine field from a receiver at p (cells) and height z (sunshadow.h Horizon_Slope_Hit), returning the hit distance out_dist (leptons; 0 for open ground); here: Sun_Here(p).
float Sun_Horizon_Slope_Hit(vec2 p, float z, vec4 here, out float out_dist)
{
	out_dist = 0.0;
	float zb = z + u_sunShadow[2].z;
	// A receiver the fine field has inside a cliff (ground in the notch of a diagonal cliff line) counts nothing until its ray has come out, and takes continuous buried slope when the ray stays inside.
	// Most ground has nothing high enough toward the sun: its reach says so and the march is skipped. Where it is not, the reach bounds how far the march need look.
	float limit = 1.0e9;
	if (u_sunShadow[3].z > 0.0) {
		float room = here.y - zb;
		if (room <= 0.0) {
			return 0.0;
		}
		limit = (max((room - u_sunShadow[3].z) / u_sunShadow[3].w, 3.0) + 1.5) * 256.0;
	}
	float r0 = here.x - zb;
	float open = (r0 > 0.0) ? 0.0 : 1.0;
	float open_d = (open > 0.5) ? 0.0 : 1.0e9;
	float open_at = max(0.5 * (r0 + u_sunShadow[2].z) - u_sunShadow[2].z, 0.0);
	float best = 0.0;
	float best_d = u_sunShadow[2].x;
	float best_step = u_sunShadow[2].y;
	float d = u_sunShadow[2].x;
	float prev = 0.0;
	float buried = 0.0;
	for (int i = 0; i < 18; ++i) {
		if (d > limit) {
			break;
		}
		float r = Sun_Fine(p + u_sunShadow[0].yz * (d * (1.0 / 256.0))) - zb;
		if (open < 0.5 && r <= open_at) {
			open = 1.0;
			open_d = d;
		}
		float w_open = (open > 0.5) ? 1.0 : smoothstep(8.0, 64.0, r - r0);
		float v = (w_open * r) / d;
		if (v > best) {
			best = v;
			best_d = d;
			best_step = d - prev;
		}
		if (i == 2 && open < 0.5) {
			buried = 1.0;
			break;
		}
		prev = d;
		float step_inc = (i < 4) ? 0.5 * u_sunShadow[2].y : u_sunShadow[2].y;
		d = (float(i) + 1.5 < u_sunShadow[1].y) ? d + step_inc : d * u_sunShadow[0].w;
	}
	if (buried > 0.5) {
		out_dist = best_d;
		return max(r0 * (1.0 / 48.0), best);
	}
	if (best <= 0.0) {
		return 0.0;
	}
	// The cliff's edge lies between two samples: halvings round the best one find it, or the shadow's edge shows the steps as bands.
	float half_step = best_step * 0.5;
#ifdef TERRAIN_SHEETS
	for (int k = 0; k < 5; ++k) {
		if (k == 3 && u_sunShadow[0].x < 1.5) {
			break;
		}
#else
	for (int k = 0; k < 3; ++k) {
#endif
		float lo = max(best_d - half_step, 8.0);
		float hi = best_d + half_step;
		float r_lo_raw = Sun_Fine(p + u_sunShadow[0].yz * (lo * (1.0 / 256.0))) - zb;
		float r_hi_raw = Sun_Fine(p + u_sunShadow[0].yz * (hi * (1.0 / 256.0))) - zb;
		float w_lo = (lo >= open_d) ? 1.0 : smoothstep(8.0, 64.0, r_lo_raw - r0);
		float w_hi = (hi >= open_d) ? 1.0 : smoothstep(8.0, 64.0, r_hi_raw - r0);
		float r_lo = (w_lo * r_lo_raw) / lo;
		float r_hi = (w_hi * r_hi_raw) / hi;
		if (r_lo > best) {
			best = r_lo;
			best_d = lo;
		}
		if (r_hi > best) {
			best = r_hi;
			best_d = hi;
		}
		half_step *= 0.5;
	}
	out_dist = best_d;
	return best;
}

float Sun_Horizon_Slope(vec2 p, float z, vec4 here)
{
	float hit_d = 0.0;
	return Sun_Horizon_Slope_Hit(p, z, here, hit_d);
}

// The ground field's first square (0) or second (1) at a map position in cells.
vec4 Ground_Field(vec2 cells, float square)
{
#ifdef TERRAIN_SHEETS
	return texture2DLod(s_sheetNoise, (clamp(cells, vec2(0.5, 0.5), u_field.zz) + u_field.x * vec2(square, 3.0)) * (u_field.y * 0.25), 0.0);
#else
	return texture2DLod(s_tibField, vec2(clamp(cells.x, 0.5, u_field.z) + u_field.x * square, cells.y) * u_field.wy, 0.0);
#endif
}

float Sun_Occlusion(float slope)
{
	float k = u_sunShadow[2].w;
	return smoothstep(1.0 - k, 1.0 + k, slope * u_sunShadow[1].x);
}

// Sun_Occlusion with an edge `wide` times as wide.
float Sun_Occlusion_Wide(float slope, float wide)
{
	float k = u_sunShadow[2].w * wide;
	return smoothstep(1.0 - k, 1.0 + k, slope * u_sunShadow[1].x);
}

// Grazing attenuation from the occluder wall's uphill alignment with the sun (sunshadow.h GRAZE_LO, GRAZE_HI, GRAZE_GRAD).
float Sun_Graze_Factor(vec2 p, float slope, float dist)
{
	if (slope <= 0.0 || dist <= 0.0) {
		return 1.0;
	}
	vec2 hp = p + u_sunShadow[0].yz * (dist * (1.0 / 256.0));
#ifdef TERRAIN_SHEETS
	if (Sun_Rock(hp)) {
		return 1.0;
	}
#endif
	float near_x = Sun_Fine(hp + vec2(0.50, 0.0)) - Sun_Fine(hp - vec2(0.50, 0.0));
	float near_y = Sun_Fine(hp + vec2(0.0, 0.50)) - Sun_Fine(hp - vec2(0.0, 0.50));
	float rw = 1.35;
	float rs = 0.80;
	float wide_x = (Sun_Fine(hp + vec2(rw, -rs)) - Sun_Fine(hp + vec2(-rw, -rs)))
		+ (Sun_Fine(hp + vec2(rw, 0.0)) - Sun_Fine(hp + vec2(-rw, 0.0)))
		+ (Sun_Fine(hp + vec2(rw, rs)) - Sun_Fine(hp + vec2(-rw, rs)));
	float wide_y = (Sun_Fine(hp + vec2(-rs, rw)) - Sun_Fine(hp + vec2(-rs, -rw)))
		+ (Sun_Fine(hp + vec2(0.0, rw)) - Sun_Fine(hp + vec2(0.0, -rw)))
		+ (Sun_Fine(hp + vec2(rs, rw)) - Sun_Fine(hp + vec2(rs, -rw)));
	float gx = near_x * 1.6 + wide_x;
	float gy = near_y * 1.6 + wide_y;
	float gl = sqrt(gx * gx + gy * gy);
	if (gl <= 1.0) {
		return 1.0;
	}
	return smoothstep(0.08, 0.58, dot(vec2(gx, gy) / gl, u_sunShadow[0].yz));
}

// Cast occlusion with grazing +X wall attenuation and inward penumbra softening (sunshadow.h Occlusion_Cast).
float Sun_Cast_Occlusion(vec2 p, float slope, float dist)
{
	float k = u_sunShadow[2].w;
	float s = slope * u_sunShadow[1].x;
	if (s <= 1.0 - k) {
		return 0.0;
	}
	float graze = Sun_Graze_Factor(p, slope, dist);
	float wide = 1.0 + 2.5 * (1.0 - graze);
	float k_in = max(0.25, min(0.38, 128.0 / max(dist, 96.0)));
	return smoothstep(1.0 - k, 1.0 + k_in * wide, s) * graze;
}

/*
 * Share of a receiver at p (cells) and height z in the shadow of an elevated span's slab (sunshadow.h Deck_Cover); gate:
 * the fine page's G there, which no deck reach exceeds. The ray lies at the slab's height (DECK_THICK 280 leptons under
 * the deck top) over a stretch toward the sun; that stretch, widened by the edge's share of the distance, is averaged
 * over the deck's footprint (DECK_SAMPLES 4). A receiver at or above the underside (DECK_BIAS 16) is the bridge's own or
 * above it and takes none. What lies under the deck lacks the light of the sky as well, wherever the sun stands
 * (Deck_Shelter): u_sunPage.w is its share, from four samples DECK_SHELTER_REACH 0.5 cells round the receiver.
 */
float Sun_Deck_Cover(vec2 p, float z, float gate)
{
	if (gate - 86.0 <= z) {
		return 0.0;
	}
	float raw = floor(texture2DLod(s_sunOcc, Sun_Deck_Uv((floor(p * 4.0) + 0.5) * 0.25), 0.0).g * 65535.0 + 0.5);
	float thin = step(0.25, fract(raw * 0.5));
	float top = (raw - thin) * (1.0 / 16.0);
	float thick = mix(280.0, 70.0, thin);
	float under = top - thick;
	if (top <= 0.0 || z + 16.0 >= under) {
		return 0.0;
	}
	float d0 = (under - z) * u_sunShadow[1].x * (1.0 - u_sunShadow[2].w);
	float d1 = (top - z) * u_sunShadow[1].x * (1.0 + u_sunShadow[2].w);
	float sum = 0.0;
	for (int i = 0; i < 4; ++i) {
		float d = d0 + (d1 - d0) * (float(i) + 0.5) * 0.25;
		sum += texture2DLod(s_sunOcc, Sun_Deck_Uv(p + u_sunShadow[0].yz * (d * (1.0 / 256.0))), 0.0).r;
	}
	if (u_sunPage.w > 0.0) {
		float over = texture2DLod(s_sunOcc, Sun_Deck_Uv(p - vec2(0.5, 0.0)), 0.0).r + texture2DLod(s_sunOcc, Sun_Deck_Uv(p + vec2(0.5, 0.0)), 0.0).r
			+ texture2DLod(s_sunOcc, Sun_Deck_Uv(p - vec2(0.0, 0.5)), 0.0).r + texture2DLod(s_sunOcc, Sun_Deck_Uv(p + vec2(0.0, 0.5)), 0.0).r;
		sum = max(sum, 4.0 * u_sunPage.w * clamp(0.5 * over - 1.0, 0.0, 1.0));
	}
	return sum * 0.25;
}

// Share in shadow of a ground point (sunshadow.h Ground_Cover): open ground, with nothing high enough near it, costs the one fetch.
float Sun_Ground_Cover(vec2 p, float z)
{
	vec4 here = Sun_Here(p);
	float hit_d = 0.0;
	float slope = Sun_Horizon_Slope_Hit(p, z, here, hit_d);
	return max(Sun_Cast_Occlusion(p, slope, hit_d), Sun_Deck_Cover(p, z, here.y));
}

/*
 * A pixel of an upright image at plan position p and height z on the fine height map (sunshadow.h Face_Cover): n the
 * way down the slope (map axes, unit or zero), low and high the ground below and above it, and the result how surely it stands on a face
 * between low and high ground (0 .. 1). piece: the image is a bridge head's (deck edge, rail ends, abutment), no face.
 */
float Face_Frame(vec2 p, float z, float piece, out vec2 n, out float low, out float high)
{
	float gx = Sun_Fine(p + vec2(0.5, 0.0)) - Sun_Fine(p - vec2(0.5, 0.0));
	float gy = Sun_Fine(p + vec2(0.0, 0.5)) - Sun_Fine(p - vec2(0.0, 0.5));
	float gl = sqrt(gx * gx + gy * gy);
	n = (gl > 1.0) ? vec2(-gx, -gy) / gl : vec2(0.0, 0.0);
	low = Sun_Fine(p + n * 0.5);
	high = Sun_Fine(p - n * 0.5);
	float lip_j = (Wc_Noise(p * 2.7 + vec2(z * 0.012, 0.0)) - 0.5) * 26.0;
	float top_fade = smoothstep(16.0, 118.0, high - z + lip_j);
	float up = smoothstep(12.0, 40.0, z - low) * top_fade * smoothstep(130.0, 190.0, high - low) * (1.0 - piece);
	if (up > 0.0) {
		// The way the face looks over 1 and 1.5 cells as well (sunshadow.h Face_Facing): a diagonal cliff line is a staircase of short walls, and only the wider slope gives the line's own direction.
		vec2 s = vec2(gx, gy) * 2.0;
		for (int i = 0; i < 2; ++i) {
			float r = (i == 0) ? 1.0 : 1.5;
			float k = r * 0.70710678;
			float ax = Sun_Fine(p + vec2(r, 0.0)) - Sun_Fine(p - vec2(r, 0.0));
			float ay = Sun_Fine(p + vec2(0.0, r)) - Sun_Fine(p - vec2(0.0, r));
			float ga = Sun_Fine(p + vec2(k, k)) - Sun_Fine(p - vec2(k, k));
			float gb = Sun_Fine(p + vec2(k, -k)) - Sun_Fine(p - vec2(k, -k));
			s += vec2(ax + (ga + gb) * 0.70710678, ay + (ga - gb) * 0.70710678) / r;
		}
		float sl = length(s);
		if (sl > 1.0) {
			n = -s / sl;
		}
	}
	return up;
}

// Share in shade of that pixel (sunshadow.h Face_Cover), from its Face_Frame: x other cliffs' shadows, y its own shade (FACE_LIT 0.10 to FACE_DARK -0.6). piece: a bridge head's has no shade of its own, blends smoothly at its ground foot (FACE_FOOT_LO..FACE_FOOT_HI), and keeps rail ends clear.
vec2 Sun_Face_Cover(vec2 p, float z, float piece, vec2 n, float low, float high, float up)
{
	float base_t = smoothstep(8.0, 56.0, z - low);
	float push = mix(u_sunShadow[3].y * up, 0.5 * u_sunShadow[3].y * (1.0 - base_t), piece);
	vec2 pf = p + n * push;
	float zf = mix(z, max(z, high), piece * base_t);
	vec4 here = Sun_Here(pf);
	float hit_d = 0.0;
	float slope = Sun_Horizon_Slope_Hit(pf, zf, here, hit_d);
	float cast = max(Sun_Cast_Occlusion(pf, slope, hit_d), Sun_Deck_Cover(pf, zf, here.y) * (1.0 - piece));
	float turned = up * smoothstep(0.10, -0.6, dot(n, u_sunShadow[0].yz)) * u_sunShadow[1].w;
	return vec2(cast, turned);
}

// Other cliffs' shadows on falling water at face point p, height z (Face_Frame's n, low, high and up): softer (edge FALL_SOFT 2.5 times as wide) and averaged over FALL_SPREAD 0.3 cells to either side along its wall, so a cliff's straight outline leaves no slab on the falls. Back-facing falls (NE W-C, East W-B) lift their horizon test height to high so their own cliff step casts no horizontal two-tone self-shadow band across the cascade.
float Sun_Fall_Cast(vec2 p, float z, vec2 n, float low, float high, float up)
{
	float wall = smoothstep(130.0, 190.0, high - low);
	float push = max(u_sunShadow[3].y * wall * smoothstep(8.0, 40.0, high - z), u_sunShadow[3].y * up);
	vec2 pf = p + n * push;
	float behind = smoothstep(0.05, -0.25, dot(n, u_sunShadow[0].yz)) * wall;
	float zf = mix(z, max(z, high), behind);
	vec2 t = (dot(n, n) > 0.25) ? vec2(-n.y, n.x) : vec2(0.70710678, -0.70710678);
	float sum = 0.0;
	for (int i = 0; i < 3; ++i) {
		vec2 q = pf + t * (0.3 * float(i - 1));
		vec4 here = Sun_Here(q);
		float hit_d = 0.0;
		float slope = Sun_Horizon_Slope_Hit(q, zf, here, hit_d);
		float graze = (slope * u_sunShadow[1].x > 1.0 - 2.5 * u_sunShadow[2].w) ? Sun_Graze_Factor(q, slope, hit_d) : 1.0;
		sum += max(Sun_Occlusion_Wide(slope, 2.5) * graze, Sun_Deck_Cover(q, z, here.y));
	}
	return sum * (1.0 / 3.0);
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
	return Lat_Pick(g < 3.5 ? u_latPlain[28] : u_latPlain[29], mod(g, 4.0));
}

// The atlas position of the plain tile of group g that the cell with hash value pv (0 to 7) shows.
vec2 Lat_Plain_At(float g, float pv)
{
	vec4 pa = u_latPlain[int(g * 4.0 + floor(pv * 0.5) + 0.5)];
	return mod(pv, 2.0) < 0.5 ? pa.xy : pa.zw;
}

float Diamond_Half_Span(float y);

// The share of pixel px of the diamond in mask slot `slot` that is the piece's family ground.
float Lat_Mask(float slot, vec2 px)
{
	vec2 so = vec2(u_field.x + mod(slot, 16.0) * 48.0, floor(slot / 16.0) * 24.0);
	return texture2DLod(s_cellHeight, (so + px + 0.5) * CELL_H_UV(u_field.yy), 0.0).r;
}

float Lat_Mask_Clamp_X(float x, float y)
{
	float hs = (y < 11.5) ? (2.0 * (y + 1.0)) : (2.0 * (23.0 - y));
	return clamp(x, 24.0 - hs, 24.0 + hs - 1.0);
}

float Lat_Mask_At(float slot, vec2 sub_px, vec2 texel_1x)
{
	float res = 0.0;
	if (u_hdParams.w < 1.5) {
		res = Lat_Mask(slot, texel_1x);
	} else {
		vec2 p = sub_px - 0.5;
		vec2 p0 = floor(p);
		vec2 f = p - p0;
		float y0 = clamp(p0.y, 0.0, 22.0);
		float y1 = clamp(p0.y + 1.0, 0.0, 22.0);
		float m00 = Lat_Mask(slot, vec2(Lat_Mask_Clamp_X(p0.x, y0), y0));
		float m10 = Lat_Mask(slot, vec2(Lat_Mask_Clamp_X(p0.x + 1.0, y0), y0));
		float m01 = Lat_Mask(slot, vec2(Lat_Mask_Clamp_X(p0.x, y1), y1));
		float m11 = Lat_Mask(slot, vec2(Lat_Mask_Clamp_X(p0.x + 1.0, y1), y1));
		res = mix(mix(m00, m10, f.x), mix(m01, m11, f.x), f.y);
	}
	return res;
}

bool Hd_Has(vec2 atlas_base)
{
	vec2 base_1x = atlas_base * vec2(1.0, 0.5);
	bool ok = false;
	if (u_hdParams.x > 0.5 && base_1x.x >= 0.0 && base_1x.y >= 0.0 && base_1x.y < 2047.5 && base_1x.x < 4095.5) {
		vec2 q = floor(base_1x * (1.0 / 512.0));
		float layer = q.x + q.y * 8.0;
		ok = layer < u_hdParams.y - 0.5;
	}
	return ok;
}

bool Hd_Sample_Rgba(vec2 atlas_base, vec2 sub_1x, out vec4 hd_rgba)
{
	vec2 base_1x = atlas_base * vec2(1.0, 0.5); // Local offsets stay in image texels.
	hd_rgba = vec4(0.0, 0.0, 0.0, 0.0);
	if (u_hdParams.x < 0.5 || base_1x.x < 0.0 || base_1x.y < 0.0 || base_1x.y >= 2047.5 || base_1x.x >= 4095.5) {
		return false;
	}
	vec2 q = floor(base_1x * (1.0 / 512.0));
	float layer = q.x + q.y * 8.0;
	if (layer >= u_hdParams.y - 0.5) {
		return false;
	}
	vec2 uv = (base_1x - q * 512.0 + sub_1x) * (1.0 / 512.0);
	hd_rgba = texture2DArrayLod(s_hdTileAtlas, vec3(uv, layer), u_hdParams.z);
	return true;
}

bool Hd_Sample(vec2 base_1x, vec2 sub_1x, out vec3 hd_rgb)
{
	vec4 rgba;
	if (!Hd_Sample_Rgba(base_1x, sub_1x, rgba)) {
		hd_rgb = vec3(0.0, 0.0, 0.0);
		return false;
	}
	hd_rgb = rgba.rgb;
	return true;
}

// Logical 1x tactical fragment coordinate (top-left origin): integer at 1x, continuous sub-pixel at 2x/4x supersampling.
vec2 Logical_Frag(vec2 raw_frag)
{
	float ss = max(u_hdParams.w, 1.0);
	vec2 f = (ss > 1.5) ? (raw_frag / ss - 0.5) : floor(raw_frag);
	if (u_terrainParams.z > 0.5) {
		f.y = floor(1.0 / u_terrainParams.y + 0.5) - 1.0 - f.y;
	}
	return f;
}

/*
 * The place (u, v) in its cell of the ground a stock slope shows at tile pixel tp (from the diamond's top left; the
 * raised art above it has negative y): the ramp's corners lift the ground LEVEL_PIXELS (12) rows a level
 * (LatGen::Ramp_Place, solved in closed form as a quadratic along the pixel's column).
 */
vec2 Lat_Ramp_Place(vec4 rc, vec2 tp)
{
	float d = clamp((tp.x - 24.0) / 24.0, -1.0, 1.0);
	float ad = abs(d);
	float bx = rc.y - rc.x;
	float by = rc.w - rc.x;
	float k = rc.x - rc.y + rc.z - rc.w;
	float a = -3.0 * k;
	float b = 12.0 - 6.0 * (bx + by);
	float c = -(12.0 * rc.x + 6.0 * (bx - by) * d - 3.0 * k * d * d + tp.y);
	float denom = b + sqrt(max(b * b - 4.0 * a * c, 0.0));
	float s = (denom > 1.0e-5) ? (-2.0 * c / denom) : ((c < 0.0) ? (2.0 - ad) : ad);
	float sm = clamp(s, ad, 2.0 - ad);
	return clamp(0.5 * vec2(sm + d, sm - d), vec2(0.0, 0.0), vec2(1.0, 1.0));
}

// The height (levels above the cell's own) of a ramp at the place (u, v) of its cell (LatGen::Ramp_Height).
float Lat_Ramp_Height(vec4 rc, vec2 uv)
{
	return mix(mix(rc.x, rc.y, uv.x), mix(rc.w, rc.z, uv.x), uv.y);
}

/*
 * Which level's flat ground a plain tile drawn on a slope reads from (l0 and l1 = min(l0 + 1, 2)), returning the
 * cross-fade weight toward l1: exact 0 at the level boundaries (f = 0, 1, 2) regardless of noise n (-1..1), while
 * dithering smoothly across the middle of each level step so there is no 12-pixel jump seam.
 */
float Lat_Slope_Lift(float h, float n, out float l0, out float l1)
{
	l0 = clamp(floor(h), 0.0, 2.0);
	l1 = min(l0 + 1.0, 2.0);
	if (l1 <= l0 + 0.5) {
		return 0.0;
	}
	float f = clamp(h - l0, 0.0, 1.0);
	float wobble = 4.0 * f * (1.0 - f);
	return smoothstep(0.18, 0.82, f + 0.35 * n * wobble);
}

/*
 * The texel of a plain tile at the place q of a pixel's centre on flat ground (LatGen::Slope_Texel), and in cell the
 * cell whose diamond holds that pixel: the art's diamond lies half a row above the cell's outline, so q is taken half
 * a row lower to find them.
 */
vec2 Lat_Slope_Sub(vec2 q, out vec2 cell, out vec2 sub_out)
{
	vec2 aq = q + vec2(1.0 / 48.0, 1.0 / 48.0);
	cell = floor(aq);
	vec2 uv = aq - cell;
	float raw_y = (uv.x + uv.y) * 12.0 - 0.5;
	float raw_x = 24.0 + (uv.x - uv.y) * 24.0;
	float cy = clamp(raw_y, 0.125, 23.625);
	float sy4 = floor(cy * 4.0);
	float h4 = (sy4 < 47.5) ? (2.0 * (sy4 + 1.0)) : (2.0 * (95.0 - sy4));
	sub_out = vec2(clamp(raw_x, 24.0 - 0.25 * h4 + 0.125, 24.0 + 0.25 * h4 - 0.125), cy);
	float y = clamp(floor(raw_y), 0.0, 22.0);
	float hs = y < 11.5 ? 2.0 * (y + 1.0) : 2.0 * (23.0 - y);
	return vec2(clamp(floor(raw_x), 24.0 - hs, 24.0 + hs - 1.0), y);
}

// Step `bin` (0 to 7) of the painted fringe of family 2 + fi.
float Lat_Fringe(int fi, float bin)
{
	vec4 v = bin < 3.5 ? u_latFringe[fi * 2] : u_latFringe[fi * 2 + 1];
	return Lat_Pick(v, mod(bin, 4.0));
}

/*
 * Light over a colour's daylight value: linear for the first LIT_KNEE of the headroom left above day, then a smooth
 * shoulder that never passes LIT_MOST of it, so lit snow keeps its texture instead of clipping to flat white.
 */
#define LIT_KNEE 0.3
#define LIT_MOST 0.6
vec3 Lit_Shoulder(vec3 day, vec3 lit)
{
	vec3 head = max(vec3(1.0, 1.0, 1.0) - day, vec3(1.0e-3, 1.0e-3, 1.0e-3));
	vec3 x = max(lit - day, vec3(0.0, 0.0, 0.0)) / head;
	float r = LIT_MOST - LIT_KNEE;
	vec3 y = mix(x, LIT_KNEE + r * (vec3(1.0, 1.0, 1.0) - exp(-(x - LIT_KNEE) / r)), step(vec3(LIT_KNEE, LIT_KNEE, LIT_KNEE), x));
	return day + head * y;
}

void Cell_Light_Tap(vec2 c, float bw, float ho, vec4 lo, inout vec4 sum, inout float wsum, inout float diff)
{
	vec2 uv = (c + 0.5) * u_cellLight.z;
	vec4 l = texture2DLod(s_cellLight, uv, 0.0);
	float h = floor(texture2DLod(s_cellHeight, CELL_H_UV(uv), 0.0).r * 255.0 + 0.5);
	float w = bw * clamp(2.0 - abs(h - ho), 0.0, 1.0) * step(h, 254.5);
	sum += l * w;
	wsum += w;
	vec4 d = abs(l - lo);
	diff = max(diff, w > 0.0 ? max(max(d.x, d.y), max(d.z, d.w)) : 0.0);
}

// The cell light at map position place for a tile of the cell mp.zw (rgb tint over the base table's, a shade
// row); blended is false where it is exactly the tile's own cell's value.
vec4 Cell_Light(vec4 mp, vec2 place, out bool blended, out float own_h)
{
	vec2 own = floor(mp.zw + 0.5);
	vec2 ouv = (own + 0.5) * u_cellLight.z;
	vec4 lo = texture2DLod(s_cellLight, ouv, 0.0);
	blended = false;
	float ho = floor(texture2DLod(s_cellHeight, CELL_H_UV(ouv), 0.0).r * 255.0 + 0.5);
	own_h = ho;
	vec2 q = place - 0.5;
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
 * Falling water (sunshadow.h FALL_*): how much an unlit art colour looks like foam and spray (Fall_Likeness), and the water
 * weight of a water piece's pixel at texel `tx` of its image (`size` pixels at atlas texel `abase`; a diamond: `diamond` 1)
 * from the colours round it, taller than wide because falls are drawn as vertical streaks (Fall_Weight). On a diamond, where
 * only the lighter cast follows it, the taps are FALL_DIAMOND_TAPS_X wide, FALL_TAP_DX_DIAMOND apart, and the weight rises
 * gently (Fall_Diamond_Weight), so that cast eases over the art's rock/water border. Taps stay inside the image, or the diamond.
 */
float Fall_Likeness(vec3 c, float snow)
{
	float lum = dot(c, vec3(0.299, 0.587, 0.114));
	float sum = max(c.r + c.g + c.b, 0.02);
	if (snow < 0.5) {
		return smoothstep(0.30, 0.45, lum) * (1.0 - smoothstep(0.0, 0.08, (c.r - c.b) / sum));
	}
	float hi = max(max(c.r, c.g), c.b);
	float sat = (hi - min(min(c.r, c.g), c.b)) / max(hi, 0.02);
	return smoothstep(0.40, 0.55, lum) * (1.0 - smoothstep(0.06, 0.12, (c.b - c.r) / sum)) * (1.0 - smoothstep(0.20, 0.32, sat));
}

// The water mask code (watermask.h) at texel tx of a snow water piece's image, from the rows below it in the atlas: its class
// (0 outside the art, 1 rock, 2 ice, 3 open water, 4 foam and falling water), or 255 where the piece has no mask file.
float Fall_Mask_Code(vec2 tx, vec2 abase, vec2 size)
{
	vec2 t = clamp(tx, vec2(0.0, 0.0), size - 1.0);
	return floor(texture2DLod(s_tileAtlas, (abase + vec2(t.x, t.y + size.y) + 0.5) * u_lutParams.zw, 0.0).r * 255.0 + 0.5);
}

// With `masked` 1 the taps read the piece's hand-made mask in place of the art's colour: open water and foam count, ice and rock not.
float Fall_Water(vec2 tx, vec2 abase, vec2 size, vec2 slot, float snow, float diamond, float masked)
{
	float row = (u_cellLight.y > 0.5) ? u_cellLight.y : 32.0;
	float across = (diamond > 0.5) ? 5.0 : 3.0;
	float sum = 0.0;
	float n = 0.0;
	for (int k = 0; k < 15; ++k) {
		float j = floor(float(k) / across);
		float i = float(k) - j * across;
		vec2 t = tx + ((diamond > 0.5) ? vec2((i - 2.0) * 3.0, (j - 1.0) * 5.0) : vec2((i - 1.0) * 2.0, (j - 2.0) * 2.0));
		float hs = (diamond > 0.5) ? Diamond_Half_Span(t.y) : 1.0e4;
#ifdef TERRAIN_SNOW
		if (masked > 0.5 && t.x >= 0.0 && t.y >= 0.0 && t.x < size.x && t.y < size.y) {
			float mc = floor(texture2DLod(s_tileAtlas, (abase + vec2(t.x, t.y + size.y) + 0.5) * u_lutParams.zw, 0.0).r * 255.0 + 0.5);
			if (mc > 0.5) {
				sum += (mc > 2.5) ? 1.0 : 0.0;
				n += 1.0;
			}
		} else
#endif
		if (t.x >= 0.0 && t.y >= 0.0 && t.x < size.x && t.y < size.y && abs(t.x + 0.5 - 24.0) < hs) {
			float idx = floor(texture2DLod(s_tileAtlas, (abase + t + 0.5) * u_lutParams.zw, 0.0).r * 255.0 + 0.5);
			if (idx > 0.5) {
				sum += Fall_Likeness(texture2DLod(s_paletteLut, (slot + vec2(idx, row) + 0.5) * u_lutParams.xy, 0.0).rgb, snow);
				n += 1.0;
			}
		}
	}
	float mean = sum / max(n, 1.0);
	return (diamond > 0.5) ? smoothstep(0.15, 0.85, mean) : smoothstep(0.30, 0.65, mean);
}

// Share of the lighter cast a water piece's pixel takes at d_left, d_right from its cell's two sides along the wall (pixels of an
// image or cells of a diamond, fading over `width`): nothing at a side where its run of water pieces ends (sunshadow.h
// Fall_End_Fade; ends: 1 wall along Y, 2 the run ends at the left, 4 at the right).
float Fall_End_Fade(float d_left, float d_right, float ends, float width)
{
	float f = 1.0;
	if (mod(floor(ends / 2.0), 2.0) > 0.5) {
		f *= smoothstep(0.0, width, d_left);
	}
	if (floor(ends / 4.0) > 0.5) {
		f *= smoothstep(0.0, width, d_right);
	}
	return f;
}

/*
 * One relief tap: the lit-table luminance of the art pixel at tile texel tx, at the band row of
 * the centre pixel. x = luminance, y = 1 when the texel is inside (or seamlessly wrapped across)
 * the tile's diamond. When wrap is false, a tap outside the diamond returns the centre value with
 * y = 0 so slopes keep hard art borders isolated; when wrap is true (lat_moved plain tiles), the
 * tap wraps across opposite diamond edges so relief stays continuous with no 48x24 grid seams.
 */
vec2 Ground_Tap(vec2 abase, vec2 tx, vec2 slot, float row, float lc, bool wrap)
{
	float hs = Diamond_Half_Span(tx.y);
	if (tx.y < 0.0 || tx.x < 24.0 - hs || tx.x >= 24.0 + hs) {
		if (!wrap) {
			return vec2(lc, 0.0);
		}
		float s = (tx.y + 1.0) * (1.0 / 12.0);
		float d = (tx.x + 0.5 - 24.0) * (1.0 / 24.0);
		vec2 uv = fract(0.5 * vec2(s + d, s - d));
		float wy = clamp(floor((uv.x + uv.y) * 12.0 - 0.5), 0.0, 22.0);
		float whs = Diamond_Half_Span(wy);
		float wx = clamp(floor(24.0 + (uv.x - uv.y) * 24.0), 24.0 - whs, 24.0 + whs - 1.0);
		tx = vec2(wx, wy);
	}
	float idx = floor(texture2DLod(s_tileAtlas, (abase + tx + 0.5) * u_lutParams.zw, 0.0).r * 255.0 + 0.5);
	vec3 c = texture2DLod(s_paletteLut, (slot + vec2(idx, row) + 0.5) * u_lutParams.xy, 0.0).rgb;
	return vec2(dot(c, vec3(0.299, 0.587, 0.114)), 1.0);
}

/*
 * Snow theatre shores (kind 33): the share of an art colour that is open water, from the unlit table row so the hour and
 * the lights never change it. The theatre's water is dark slate (luminance 0.18 to 0.36, blue over red, green close to
 * blue); snow is bright, rock and gravel grey (no blue), ice shadow strongly blue over green.
 */
float Snow_Water_Art(vec3 c)
{
	float s = max(c.r + c.g + c.b, 0.02);
	float lum = dot(c, vec3(0.299, 0.587, 0.114));
	return smoothstep(0.06, 0.10, (c.b - c.r) / s) * (1.0 - smoothstep(0.14, 0.18, (c.b - c.g) / s)) * (1.0 - smoothstep(0.56, 0.66, lum));
}

float Snow_Water_At(vec2 slot, float idx)
{
	if (idx < 0.5) {
		return 0.0;
	}
	return Snow_Water_Art(texture2DLod(s_paletteLut, (slot + vec2(idx, 32.0) + 0.5) * u_lutParams.xy, 0.0).rgb);
}

#ifdef TERRAIN_SNOW
vec3 Snow_Soft_Clip(vec3 c)
{
	float peak = max(c.r, max(c.g, c.b));
	if (peak <= 0.78) {
		return c;
	}
	float over = (peak - 0.78) / 0.17;
	float mapped = 0.78 + 0.17 * (1.0 - exp(-over));
	return c * (mapped / peak);
}
#endif

#ifndef TERRAIN_NO_WATER
/*
 * The share of a shore piece's art colour that is open water, from the unlit table row: the snow theatre by Snow_Water_Art,
 * the others by the blue share the water layers take on a shore piece (u_waterFlow[2].zw).
 */
float Shore_Water_At(vec2 slot, float idx)
{
	if (idx < 0.5) {
		return 0.0;
	}
	vec3 c = texture2DLod(s_paletteLut, (slot + vec2(idx, 32.0) + 0.5) * u_lutParams.xy, 0.0).rgb;
#ifdef TERRAIN_SNOW
	if (u_water[7].w > 0.5) {
		return Snow_Water_Art(c);
	}
#endif
	return smoothstep(u_waterFlow[2].z, u_waterFlow[2].w, (c.b - c.r) / max(c.r + c.g + c.b, 0.02));
}

// The share of an art colour of an extra image standing in water (kinds 18 to 20, 22 to 29) that is water: as a shore piece's.
float Shore_Extra_Water(vec2 slot, float idx)
{
	return Shore_Water_At(slot, idx);
}

#ifdef TERRAIN_SNOW
// The land share of the art at texel tx of the tile's diamond; 0 off the diamond, where the next tile's art is not known.
float Shore_Land_Tap(vec2 abase, vec2 tx, vec2 slot)
{
	float hs = Diamond_Half_Span(tx.y);
	if (tx.y < 0.0 || tx.x < 24.0 - hs || tx.x >= 24.0 + hs) {
		return 0.0;
	}
	float idx = floor(texture2DLod(s_tileAtlas, (abase + tx + 0.5) * u_lutParams.zw, 0.0).r * 255.0 + 0.5);
	return (idx < 0.5) ? 0.0 : 1.0 - Shore_Water_At(slot, idx);
}

/*
 * How close the painted bank is to a water pixel of a shore piece: 0 in open water (10 px and more from it, the ground
 * distance on screen) to 1 against it. Twelve taps in three rings, flattened by the view's 2:1.
 */
float Shore_Bank_Near(vec2 abase, vec2 tx, vec2 slot)
{
	float l1 = Shore_Land_Tap(abase, tx + vec2(3.0, 0.0), slot) + Shore_Land_Tap(abase, tx + vec2(-3.0, 0.0), slot)
		+ Shore_Land_Tap(abase, tx + vec2(0.0, 2.0), slot) + Shore_Land_Tap(abase, tx + vec2(0.0, -2.0), slot);
	float l2 = Shore_Land_Tap(abase, tx + vec2(5.0, 3.0), slot) + Shore_Land_Tap(abase, tx + vec2(-5.0, 3.0), slot)
		+ Shore_Land_Tap(abase, tx + vec2(5.0, -3.0), slot) + Shore_Land_Tap(abase, tx + vec2(-5.0, -3.0), slot);
	float l3 = Shore_Land_Tap(abase, tx + vec2(10.0, 0.0), slot) + Shore_Land_Tap(abase, tx + vec2(-10.0, 0.0), slot)
		+ Shore_Land_Tap(abase, tx + vec2(0.0, 5.0), slot) + Shore_Land_Tap(abase, tx + vec2(0.0, -5.0), slot);
	return clamp((0.45 * l1 + 0.33 * l2 + 0.22 * l3) * 0.5, 0.0, 1.0);
}

// The water share of the art at texel tx of a shore or water tile's diamond (y: 1 where the tap is on the diamond; off it the next
// tile's art is not known, so it is not counted).
vec2 Shore_Tap(vec2 abase, vec2 tx, vec2 slot)
{
	float hs = Diamond_Half_Span(tx.y);
	if (tx.y < 0.0 || tx.x < 24.0 - hs || tx.x >= 24.0 + hs) {
		return vec2(0.0, 0.0);
	}
	float idx = floor(texture2DLod(s_tileAtlas, (abase + tx + 0.5) * u_lutParams.zw, 0.0).r * 255.0 + 0.5);
	return (idx < 0.5) ? vec2(0.0, 0.0) : vec2(Shore_Extra_Water(slot, idx), 1.0);
}

/*
 * The water coverage round texel tx of a diamond (own: the pixel's own water share): the water layers fade over it across the
 * painted shore line, a few pixels wide, instead of stopping on the art's pixel steps; the art itself is not blurred. Four taps two
 * pixels out (one row up and down: the view is 2:1); where they all agree with the pixel no line is near and it keeps its own share,
 * else eight more taps one to four pixels out are counted, the pixel's own twice.
 */
float Shore_Cover(vec2 abase, vec2 tx, vec2 slot, float own)
{
	vec2 s = Shore_Tap(abase, tx + vec2(2.0, 0.0), slot) + Shore_Tap(abase, tx + vec2(-2.0, 0.0), slot)
		+ Shore_Tap(abase, tx + vec2(0.0, 1.0), slot) + Shore_Tap(abase, tx + vec2(0.0, -1.0), slot);
	if (s.y < 0.5 || abs(s.x - own * s.y) < 0.05 * s.y) {
		return own;
	}
	s += Shore_Tap(abase, tx + vec2(1.0, 0.0), slot) + Shore_Tap(abase, tx + vec2(-1.0, 0.0), slot)
		+ Shore_Tap(abase, tx + vec2(4.0, 0.0), slot) + Shore_Tap(abase, tx + vec2(-4.0, 0.0), slot)
		+ Shore_Tap(abase, tx + vec2(2.0, 1.0), slot) + Shore_Tap(abase, tx + vec2(-2.0, 1.0), slot)
		+ Shore_Tap(abase, tx + vec2(2.0, -1.0), slot) + Shore_Tap(abase, tx + vec2(-2.0, -1.0), slot);
	return (2.0 * own + s.x) / (2.0 + s.y);
}
#endif
#endif

/*
 * Shifts yellow-lime Firestorm goop/crystal greens toward the cool Riparius emerald-mint palette of Fx_Field_Crystal,
 * trimming excess red toward blue and lifting blue subtly toward green without altering non-green pixels.
 */
vec3 Goop_Emerald_Mint(vec3 c)
{
	float excess_r = max(c.r - c.b, 0.0);
	c.r = max(c.r - 0.95 * excess_r, 0.0);
	float gmax = max(c.g, 0.001);
	float gdom = clamp((c.g - max(c.r, c.b)) / gmax, 0.0, 1.0);
	c.b = mix(c.b, c.g, 0.26 * gdom);
	return c;
}


/*
 * Firestorm green goop (GROUND_CRYSTAL 10, non-water GROUND_SWAMP 11, and CrystalCliff kind 34): shifts green crystal
 * and goop pixels into cool Riparius emerald-mint with crisp facet highlights and deeper crevices. Daylight preserves
 * cell lighting, AO, and sun shadows naturally; at night, lit unshrouded pixels rise smoothly from the unlit crystal
 * row with a slow mint pulse, frosted crest highlights, and subtle emission. Brown soil, cliff faces, and pods stay untouched.
 */
vec3 Crystal_Night(vec3 rgb, vec2 slot, float pal_idx, vec2 gg, float gt)
{
	vec3 lw3 = vec3(0.299, 0.587, 0.114);
	float nrow = (u_cellLight.y > 0.5) ? u_cellLight.y : 32.0;
	vec3 nc = texture2DLod(s_paletteLut, (slot + vec2(pal_idx, nrow) + 0.5) * u_lutParams.xy, 0.0).rgb;
	float gdn = (nc.g - max(nc.r, nc.b)) / max(dot(nc, lw3), 0.05);
	float cmask = smoothstep(u_ground[6].x, u_ground[6].y, gdn) * u_ground[13].w;
	if (cmask <= 0.0) {
		return rgb;
	}
	float cnight = u_ground[1].x;
	float vis = smoothstep(u_ground[8].z, u_ground[8].w, dot(rgb, lw3));
	float cwave = 0.5 + 0.5 * sin(gt / 15.0 * 1.2 + dot(gg, vec2(0.011, 0.017)));
	vec3 mint = Goop_Emerald_Mint(rgb);
	vec3 nmint = Goop_Emerald_Mint(nc);
	float npeak = max(max(nmint.r, nmint.g), max(nmint.b, 0.05));
	vec3 clit = max(mint, nmint * (0.90 * cnight * vis));
	clit *= (1.0 + 0.12 * (0.4 + 0.6 * cnight) * (cwave - 0.5)) * (1.0 - 0.18 * (1.0 - npeak));
	float cpeak = max(max(clit.r, clit.g), max(clit.b, 0.05));
	clit = mix(clit, vec3(cpeak, cpeak, cpeak), (0.20 + 0.16 * cnight) * npeak * npeak);
	clit += (nmint / npeak) * (0.08 * cnight * vis * (0.4 + 0.6 * cwave) * (0.3 + 0.7 * npeak));
	float ctip = smoothstep(0.80, 0.98, npeak);
	clit = mix(clit, vec3(1.0, 1.0, 1.0), 0.45 * cnight * vis * ctip);
	return mix(rgb, clamp(clit, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0)), cmask);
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
#ifndef TERRAIN_SHEETS
vec4 Ground_Detail(vec2 uv)
{
	vec2 sk = vec2(uv.x - 0.57735027 * uv.y, 1.15470054 * uv.y) * 3.4641016;
	vec2 base = floor(sk);
	vec2 fr = sk - base;
	float fz = 1.0 - fr.x - fr.y;
	float s = step(0.0, -fz);
	float s2 = 2.0 * s - 1.0;
	vec3 w = vec3(-fz * s2, s - fr.y * s2, s - fr.x * s2);
	// "precise": the triangles round a corner must get the same offset for it (water_common.sh Wc_Hash).
	precise vec2 v1 = base + vec2(s, s);
	precise vec2 v2 = base + vec2(s, 1.0 - s);
	precise vec2 v3 = base + vec2(1.0 - s, s);
	vec2 o1 = vec2(Wc_Hash(v1 + 0.5), Wc_Hash(v1 + vec2(17.3, 4.1)));
	vec2 o2 = vec2(Wc_Hash(v2 + 0.5), Wc_Hash(v2 + vec2(17.3, 4.1)));
	vec2 o3 = vec2(Wc_Hash(v3 + 0.5), Wc_Hash(v3 + vec2(17.3, 4.1)));
	vec4 g1 = texture2DLod(s_gvarDetail, uv + o1, 0.0) - 0.5;
	vec4 g2 = texture2DLod(s_gvarDetail, uv + o2, 0.0) - 0.5;
	vec4 g3 = texture2DLod(s_gvarDetail, uv + o3, 0.0) - 0.5;
	vec4 g = (w.x * g1 + w.y * g2 + w.z * g3) / sqrt(dot(w, w));
	return g * (255.0 / 40.0);
}
#endif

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

// 2D Voronoi F2 - F1 edge distance for sharp polygonal crystalline ice fracture networks.
float Ice_Voronoi_Edge(vec2 p)
{
	vec2 n = floor(p);
	vec2 f = p - n;
	float d1 = 8.0;
	float d2 = 8.0;
	for (int j = -1; j <= 1; ++j) {
		for (int i = -1; i <= 1; ++i) {
			vec2 g = vec2(float(i), float(j));
			precise vec2 cell = n + g;
			vec2 o = 0.14 + 0.72 * vec2(Wc_Hash(cell + vec2(1.7, 9.2)), Wc_Hash(cell + vec2(8.3, 2.8)));
			vec2 r = g + o - f;
			float d = dot(r, r);
			if (d < d1) {
				d2 = d1;
				d1 = d;
			} else if (d < d2) {
				d2 = d;
			}
		}
	}
	return sqrt(d2) - sqrt(d1);
}

#ifdef TERRAIN_SHEETS
#include "day_lift.sh"
#include "ground_sheets.sh"
#ifndef TERRAIN_SNOW
#include "shore_bank.sh"
#endif
#include "motion_maps.sh"
#include "growth_light.sh"
#include "ground_plants.sh"

// Smoothly ramps low-plant density from the far subset (0.55) to full coverage (1.0) across camera zoom 1.2..2.0
// using the same per-root hash in every half cell touched by a plant so roots never clip on cell boundaries.
vec4 Plants_Far(vec4 under, vec2 q, vec2 wind, inout float shines, float keep)
{
	vec2 block = clamp(floor(q * 2.0), vec2_splat(0.0), u_field.xx * 2.0 - 1.0);
	vec2 at = q - block * 0.5;
	vec2 uv = vec2(block.x * 2.0 + 0.5, block.y + u_field.x + 0.5) * (u_field.y * 0.25);
	for (int pair_idx = 0; pair_idx < 2; ++pair_idx) {
		vec4 two = floor(texture2DLod(s_sheetNoise, uv, 0.0) * 255.0 + 0.5);
		for (int slot = 0; slot < 2; ++slot) {
			float entry = two.r + two.g * 256.0;
			if (entry < 0.5) return under;
			vec2 root = block * 4.0 + vec2(mod(entry, 32.0), mod(floor(entry / 32.0), 32.0)) - 12.0;
			float h = fract(dot(root, vec2(0.7548777, 0.5698403)));
			BRANCH
			if (h < keep) {
				float fade = smoothstep(h, min(h + 0.08, 1.0), keep);
				if (fade >= 0.999) {
					under = Plants_One(entry, block, at, wind, under, shines);
				} else if (fade > 0.001) {
					float prev_sh = shines;
					vec4 next = Plants_One(entry, block, at, wind, under, shines);
					under = mix(under, next, fade);
					shines = mix(prev_sh, shines, fade);
				}
			}
			two = two.barg;
		}
		uv.x += u_field.y * 0.25;
	}
	return under;
}

#ifndef TERRAIN_NO_WATER
#include "water_surf.sh"
#endif
#endif

void main()
{
	bool is_mesh = v_texcoord4.z < -1.5;
	float mesh_h = max(-v_texcoord4.z - 2.0, 0.0);
	vec2 texel = floor(v_texcoord0.xy);
	vec2 lfrag = Logical_Frag(gl_FragCoord.xy);
	if (is_mesh) {
		float mramp = mod(floor(floor(v_texcoord2.z + 0.5) / 4.0), 32.0);
		if (mramp > 0.5) {
			vec2 muv = clamp(v_texcoord3.xy - floor(v_texcoord3.zw + 0.5), vec2(0.0, 0.0), vec2(1.0, 1.0));
			vec4 mrc = u_ramp[int(clamp(mramp, 0.0, 20.0))];
			float mrise = mix(mix(mrc.x, mrc.y, muv.x), mix(mrc.w, mrc.z, muv.x), muv.y);
			float btop = max(v_texcoord4.y - 24.0, 0.0);
			texel = vec2(
				clamp(floor(24.0 + (muv.x - muv.y) * 24.0), 0.0, 47.0),
				clamp(floor((muv.x + muv.y) * 12.0 - mrise * 12.0 - 0.5) + btop, 0.0, 23.0 + btop)
			);
		} else {
			texel.y = clamp(texel.y, 0.0, 22.0);
			float mhs = (texel.y < 11.5) ? 2.0 * (texel.y + 1.0) : 2.0 * (23.0 - texel.y);
			texel.x = clamp(texel.x, 24.0 - mhs, 24.0 + mhs - 1.0);
		}
	} else if (u_hdParams.w > 1.5 && mod(floor(floor(v_texcoord2.z + 0.5) / 2.0), 2.0) < 0.5) {
		float dss = u_hdParams.w;
		vec2 stex = floor(v_texcoord0.xy * dss);
		float dH = 12.0 * dss;
		float dW2 = 24.0 * dss;
		float half_span = (stex.y < dH - 0.5) ? (2.0 * (stex.y + 1.0)) : ((stex.y < 2.0 * dH - 1.5) ? (2.0 * (2.0 * dH - 1.0 - stex.y)) : 0.0);
		if (abs(floor(v_texcoord2.w + 0.5) - 35.0) > 0.5) {
			float hs1 = (texel.y < 11.5) ? (2.0 * (texel.y + 1.0)) : ((texel.y < 22.5) ? (2.0 * (23.0 - texel.y)) : 0.0);
			half_span = max(half_span, dss * hs1);
		}
		if (stex.x < dW2 - half_span || stex.x >= dW2 + half_span) {
			discard;
		}
		float dy1 = clamp(texel.y, 0.0, 22.0);
		float dhs1 = (dy1 < 11.5) ? (2.0 * (dy1 + 1.0)) : (2.0 * (23.0 - dy1));
		texel = vec2(clamp(texel.x, 24.0 - dhs1, 24.0 + dhs1 - 1.0), dy1);
	}
	float kind = floor(v_texcoord2.w + 0.5);
	// A piece with water painted on it carries 48 + its kind (0 or 2) + its run's ends, a shore diamond of one 37 + the ends for 33
	// (gputerrain.h WATER_PIECE_CODE, SHORE_FALL_CODE; sunshadow.h Fall_Code_Decode). wends: 1 wall along Y, 2 open left, 4 open right.
	float wpiece = 0.0;
	float wends = 0.0;
	bool water_rock = false;
	bool snow_shore = false;
	bool shore_extra = false;
	bool shore_hole = false;
#ifndef TERRAIN_NO_WATER
	if (kind > 47.5) {
		wpiece = 1.0;
		float wr = kind - 48.0;
		wends = mod(wr, 2.0) + 2.0 * mod(floor(wr / 4.0), 2.0) + 4.0 * floor(wr / 8.0);
		kind = 2.0 * mod(floor(wr / 2.0), 2.0);
	} else if (kind > 36.5 && kind < 44.5) {
		wpiece = 1.0;
		wends = kind - 37.0;
		kind = 33.0;
	}
	// Kind 21 (gputerrain.h WATER_ROCK_CODE): a water tile that paints a rock, drawn as a shore; its rock is marked for the reflections.
	water_rock = kind > 20.5 && kind < 21.5;
	if (water_rock) {
		kind = 33.0;
	}
#ifdef TERRAIN_SNOW
	// A snow theatre shore (kind 33) is drawn as the natural ground it is (kind 2); the water layers still take its water pixels.
	snow_shore = u_water[0].w > 0.5 && u_water[7].w > 0.5 && kind > 32.5 && kind < 33.5;
	if (snow_shore) {
		kind = 2.0;
	}
#endif
	// Kinds 18 to 20 (gputerrain.h SHORE_EXTRA_*): the extra image of a piece standing in water, drawn as kind 0, KIND_FIRST or a
	// bridge head; its pixels of water at the water's level take the water layers (Shore_Extra_Water below). Kinds 22 to 29
	// (SHORE_EXTRA_PIECE_CODE): such an image of a water piece, drawn as kind 0 or KIND_FIRST, with its run's open ends.
	shore_extra = (kind > 17.5 && kind < 20.5) || (kind > 21.5 && kind < 29.5);
	if (kind > 21.5 && kind < 29.5) {
		float xr = kind - 22.0;
		float xt = mod(xr, 2.0);
		wpiece = 1.0;
		wends = xr - xt;
		kind = 2.0 * xt;
	} else if (shore_extra) {
		kind = (kind < 18.5) ? 0.0 : ((kind < 19.5) ? 2.0 : 35.0);
	}
#endif
	bool shore_slope = false;
#ifndef TERRAIN_NO_WATER
	shore_slope = (kind > 32.5 && kind < 33.5);
#endif
	bool raw_shore_extra = shore_extra;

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
	float lat_gtop = 1.0;
	float slift_w = 0.0;
	float lat_flags = floor(v_texcoord2.z + 0.5);
	bool lat_extra = mod(floor(lat_flags / 2.0), 2.0) > 0.5;
	/*
	 * Old face of a collapsing cliff (cliffmath.h Ghost_Flag: gk 0..7) or collapsing/heaving soil surface
	 * (soilmath.h Soil_Ghost_Flag: gk 8..15, v_texcoord4.w = 4-bit changed-corner mask). Run early so discarded
	 * slabs skip expensive LAT / GroundSheets shading.
	 */
	float ghost_g = floor(lat_flags / 8192.0);
	bool is_ghost = ghost_g > 0.5;
	bool soil_ghost = false;
	float ghost_t = 0.0;
	float ghost_crack = 0.0;
	float soil_edge_dust = 0.0;
	if (is_ghost) {
		float gk_raw = mod(ghost_g - 1.0, 16.0);
		soil_ghost = gk_raw > 7.5;
		float gk = soil_ghost ? (gk_raw - 8.0) : gk_raw;
		float gq = floor((ghost_g - 1.0) / 16.0);
		ghost_t = gq / 63.0;
		vec2 ghost_p = v_texcoord0.xy;
		if (soil_ghost) {
			if (!lat_extra) {
				float g_ymin = min(ghost_p.y, 23.0 - ghost_p.y);
				if (g_ymin < -0.25 || abs(ghost_p.x - 24.0) > 2.0 * max(g_ymin, 0.0) + 0.5) {
					discard;
				}
			}
			vec2 gcell = floor(v_texcoord3.zw + 0.5);
			vec2 local_p = lat_extra ? (ghost_p + vec2(0.0, 24.0 - v_texcoord4.y)) : ghost_p;
			vec2 soil_wp = vec2((gcell.x - gcell.y) * 24.0 - 24.0, (gcell.x + gcell.y) * 12.0) + local_p;
			float cmask = floor(v_texcoord4.w + 0.5);
			float drop_w = 1.0;
			if (!lat_extra && cmask > 0.5 && cmask < 14.5) {
				float c0 = mod(cmask, 2.0);
				float c1 = mod(floor(cmask * 0.5), 2.0);
				float c2 = mod(floor(cmask * 0.25), 2.0);
				float c3 = mod(floor(cmask * 0.125), 2.0);
				vec2 cf = clamp(v_texcoord3.xy - gcell, vec2(0.0, 0.0), vec2(1.0, 1.0));
				float raw_drop = mix(mix(c0, c1, cf.x), mix(c3, c2, cf.x), cf.y);
				float wn = (Wc_Noise(soil_wp * 0.14 + vec2(3.1, 7.9)) - 0.5) * 0.14;
				drop_w = raw_drop + wn * smoothstep(0.04, 0.28, raw_drop) * (1.0 - smoothstep(0.72, 0.96, raw_drop));
				if (drop_w < 0.20) {
					discard;
				}
			}
			vec2 cp = vec2(soil_wp.x, soil_wp.y * 1.45) * 0.085;
			vec2 ci = floor(cp);
			float d1 = 9.0;
			float d2 = 9.0;
			vec2 best_cc = ci;
			for (int j = -1; j <= 1; j++) {
				for (int i = -1; i <= 1; i++) {
					precise vec2 cc = ci + vec2(float(i), float(j));
					vec2 fp = cc + vec2(Wc_Hash(cc + 1.7), Wc_Hash(cc + 8.3));
					float dd = length(cp - fp);
					if (dd < d1) {
						d2 = d1;
						d1 = dd;
						best_cc = cc;
					} else if (dd < d2) {
						d2 = dd;
					}
				}
			}
			float sid = mod(floor(Wc_Hash(best_cc + vec2(5.1, 2.9)) * 8.0), 8.0);
			if (abs(sid - gk) > 0.5) {
				discard;
			}
			float edge_d = d2 - d1;
			float fall_t = clamp((gq - 15.0) / 48.0, 0.0, 1.0);
			float grain = 0.65 * Wc_Noise(soil_wp * 0.38 + vec2(7.3, 2.1)) + 0.35 * Wc_Noise(soil_wp * 0.95 + vec2(19.7, 11.3));
			float clod_keep = clamp(smoothstep(0.0, 0.32, edge_d) * 0.55 + grain * 0.65, 0.0, 1.15) * mix(0.72, 1.0, smoothstep(0.20, 0.55, drop_w));
			if (fall_t > 0.01 && clod_keep < smoothstep(0.02, 0.94, fall_t) * 1.18) {
				discard;
			}
			float rim_fade = (cmask > 0.5 && cmask < 14.5) ? smoothstep(0.20, 0.38, drop_w) : 1.0;
			float crack_open = smoothstep(0.0, 14.0, gq) * (1.0 - smoothstep(22.0, 44.0, gq));
			float lip_crack = (cmask > 0.5 && cmask < 14.5) ? ((1.0 - smoothstep(0.20, 0.30, drop_w)) * rim_fade * crack_open * 0.42) : 0.0;
			ghost_crack = max((1.0 - smoothstep(0.012, 0.045 + 0.04 * fall_t, edge_d)) * crack_open * rim_fade * 0.68, lip_crack);
			soil_edge_dust = (1.0 - smoothstep(0.0, 0.24, edge_d)) * smoothstep(0.05, 0.55, fall_t) * 0.24;
		} else {
			float ghost_hash = Wc_Hash(v_texcoord3.zw + vec2(3.7, 1.3));
			float gcol = floor(ghost_p.x / 20.0);
			float goff = Wc_Hash(vec2(gcol, ghost_hash * 37.0 + (lat_extra ? 1.0 : 0.0))) * 16.0;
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
			vec2 cp = ghost_p * 0.11 + vec2(ghost_hash * 20.0, 0.0);
			vec2 ci = floor(cp);
			float d1 = 9.0;
			float d2 = 9.0;
			for (int j = -1; j <= 1; j++) {
				for (int i = -1; i <= 1; i++) {
					precise vec2 cc = ci + vec2(float(i), float(j));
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
	}
	vec2 own_sub_init = clamp(v_texcoord0.xy, vec2(0.125, 0.125), v_texcoord4.xy - 0.125);
	if (!lat_extra && u_hdParams.x > 0.5) {
		float cy4 = clamp(own_sub_init.y, 0.375, 23.375);
		float sy4 = floor(cy4 * 4.0);
		float h4 = (sy4 < 47.5) ? (2.0 * (sy4 + 1.0)) : (2.0 * (95.0 - sy4));
		float inset = min(0.5, 0.25 * h4 - 0.125);
		own_sub_init = vec2(clamp(own_sub_init.x, 24.0 - 0.25 * h4 + inset, 24.0 + 0.25 * h4 - inset), cy4);
	}
	vec2 ftexel1 = texel;
	vec2 fsub = own_sub_init;
	vec2 fsub1 = own_sub_init;
	vec2 lat_pcell1 = vec2(0.0, 0.0);
	float lat_shore_dry = 1.0;
	float dbg_code = 0.0;
	vec2 dbg_q = vec2(-1.0, -1.0);
	vec3 dbg_lo = vec3(0.0, 0.0, 0.0);
	vec3 dbg_hi = vec3(0.0, 0.0, 0.0);
	// A stock slope is clear ground under the field: its diamond and its raised art take the ground of the field at
	// the place of the slope they show, and a family's plain tile drawn there takes the slope's light (lat_k).
	bool lat_slope = false;
	float lat_k = 1.0;
	float lat_pv = 0.0;
	vec2 ftexel = texel;		// The texel a plain tile drawn at this pixel shows.
	vec2 lat_pcell = vec2(0.0, 0.0);	// The cell whose variation of a plain tile this pixel shows.
#ifndef TERRAIN_SHEETS
	if (u_latBlend[0].x > 0.5 && u_terrainParams.w > 0.5 && ((kind > 1.5 && kind < 17.5) || shore_slope)
		&& (!lat_extra || mod(floor(lat_flags / 4.0), 32.0) > 0.5)
		&& mod(floor(lat_flags / 128.0), 2.0) > 0.5) {
		vec2 lown = floor(v_texcoord3.zw + 0.5);
		lat_pcell = lown;
		vec4 lt_own = texture2DLod(s_latField, (lown + 0.5) * u_cellLight.z, 0.0);
		float ocode = Lat_Code(lt_own);
		dbg_code = ocode;
		float own_sramp = mod(floor(lat_flags / 4.0), 32.0);
		lat_slope = soil_ghost ? (own_sramp > 0.5) : (Lat_Bit(ocode, 16.0) > 0.5 && Lat_Bit(ocode, 32.0) > 0.5 && own_sramp > 0.5);
		if (Lat_Bit(ocode, 16.0) > 0.5 && Lat_Bit(ocode, 128.0) < 0.5 && (!lat_extra || lat_slope) && (!shore_slope || lat_slope)) {
			vec2 lq = v_texcoord3.xy;
			if (lat_slope) {
				vec2 pq = lq;
				if (lat_extra) {
					// The raised art's pixel on the plane of its cell's diamond (as the ground fields place it further on).
					vec2 sfrag = lfrag;
					vec2 smd = sfrag + 0.5 + u_water[0].yz - u_gvar[5].yz;
					smd.y += u_gvar[5].w * mod(floor(lat_flags / 256.0), 32.0);
					pq = vec2(smd.y * (1.0 / 24.0) + smd.x * (1.0 / 48.0), smd.y * (1.0 / 24.0) - smd.x * (1.0 / 48.0));
				}
				vec2 dl = pq - lown;
				vec2 tp = vec2(24.0 + (dl.x - dl.y) * 24.0, (dl.x + dl.y) * 12.0);
				if (is_mesh) {
					vec2 suv = clamp(v_texcoord3.xy - lown, vec2(0.0, 0.0), vec2(1.0, 1.0));
					float sramp = mod(floor(lat_flags / 4.0), 32.0);
					vec4 sramp_rc = u_ramp[int(clamp(sramp, 0.0, 20.0))];
					float srise = Lat_Ramp_Height(sramp_rc, suv);
					lq = lown + suv;
					vec2 stp = vec2(24.0 + (suv.x - suv.y) * 24.0, (suv.x + suv.y) * 12.0 - srise * 12.0);
					// Match stock flat-ground texture density on blended slopes.
					vec2 spq = lown + vec2(stp.y * (1.0 / 24.0) + (stp.x - 24.0) * (1.0 / 48.0),
					                       stp.y * (1.0 / 24.0) - (stp.x - 24.0) * (1.0 / 48.0));
					vec2 swp = vec2((spq.x - spq.y) * 24.0, (spq.x + spq.y) * 12.0 - 12.0 * mod(floor(lat_flags / 256.0), 32.0));
					float l0 = 0.0;
					float l1 = 0.0;
					slift_w = Lat_Slope_Lift(srise, Lat_Octave(swp * (1.0 / 6.0) + vec2(19.1, 7.3)).x, l0, l1);
					ftexel = Lat_Slope_Sub(spq + 0.5 * l0, lat_pcell, fsub);
					ftexel1 = Lat_Slope_Sub(spq + 0.5 * l1, lat_pcell1, fsub1);
					float stop = floor(lt_own.b * 65535.0 + 0.5);
					vec2 sbox = vec2(clamp(floor(stp.x), 0.0, 47.0), clamp(floor(stp.y - 0.5) + stop, 0.0, 23.0 + stop));
					vec2 sat0 = floor(lt_own.rg * 65535.0 + 0.5);
					if (soil_ghost) {
						float shx = 0.5 * ((sramp_rc.y - sramp_rc.x) + (sramp_rc.z - sramp_rc.w));
						float shy = 0.5 * ((sramp_rc.w - sramp_rc.x) + (sramp_rc.z - sramp_rc.y));
						lat_k = clamp(1.0 - 0.11 * (shx + shy), 0.84, 1.14);
					} else {
						lat_k = texture2DLod(s_tileAtlas, (sat0 + sbox + 0.5) * u_lutParams.zw, 0.0).r * (255.0 / 128.0);
					}
				} else {
					float sramp = mod(floor(lat_flags / 4.0), 32.0);
					vec4 sramp_rc = u_ramp[int(clamp(sramp, 0.0, 20.0))];
					vec2 suv = Lat_Ramp_Place(sramp_rc, tp);
					lq = lown + suv;
					/*
					 * A plain tile on the slope is drawn at the density of flat ground: it is read where the pixel would be
					 * on flat ground at the level of the slope there (moving half a cell per level), smoothly cross-faded
					 * across the mid-slope so there is no 12-pixel floor seam.
					 */
					vec2 swp = vec2((pq.x - pq.y) * 24.0, (pq.x + pq.y) * 12.0 - 12.0 * mod(floor(lat_flags / 256.0), 32.0));
					float l0 = 0.0;
					float l1 = 0.0;
					slift_w = Lat_Slope_Lift(Lat_Ramp_Height(sramp_rc, suv), Lat_Octave(swp * (1.0 / 6.0) + vec2(19.1, 7.3)).x, l0, l1);
					ftexel = Lat_Slope_Sub(pq + 0.5 * l0, lat_pcell, fsub);
					ftexel1 = Lat_Slope_Sub(pq + 0.5 * l1, lat_pcell1, fsub1);
					float stop = floor(lt_own.b * 65535.0 + 0.5);
					vec2 sbox = vec2(clamp(floor(tp.x), 0.0, 47.0), clamp(floor(tp.y) + stop, 0.0, 23.0 + stop));
					vec2 sat0 = floor(lt_own.rg * 65535.0 + 0.5);
					if (soil_ghost) {
						float shx = 0.5 * ((sramp_rc.y - sramp_rc.x) + (sramp_rc.z - sramp_rc.w));
						float shy = 0.5 * ((sramp_rc.w - sramp_rc.x) + (sramp_rc.z - sramp_rc.y));
						lat_k = clamp(1.0 - 0.11 * (shx + shy), 0.84, 1.14);
					} else if (u_hdParams.w > 1.5) {
						vec2 sp = vec2(tp.x - 0.5, tp.y + stop - 0.5);
						vec2 sp0 = floor(sp);
						vec2 sf = sp - sp0;
						float ymax_s = 23.0 + stop;
						vec2 sb00 = vec2(clamp(sp0.x, 0.0, 47.0), clamp(sp0.y, 0.0, ymax_s));
						vec2 sb10 = vec2(clamp(sp0.x + 1.0, 0.0, 47.0), sb00.y);
						vec2 sb01 = vec2(sb00.x, clamp(sp0.y + 1.0, 0.0, ymax_s));
						vec2 sb11 = vec2(sb10.x, sb01.y);
						float k00 = texture2DLod(s_tileAtlas, (sat0 + sb00 + 0.5) * u_lutParams.zw, 0.0).r;
						float k10 = texture2DLod(s_tileAtlas, (sat0 + sb10 + 0.5) * u_lutParams.zw, 0.0).r;
						float k01 = texture2DLod(s_tileAtlas, (sat0 + sb01 + 0.5) * u_lutParams.zw, 0.0).r;
						float k11 = texture2DLod(s_tileAtlas, (sat0 + sb11 + 0.5) * u_lutParams.zw, 0.0).r;
						float w00 = (k00 > 0.002) ? (1.0 - sf.x) * (1.0 - sf.y) : 0.0;
						float w10 = (k10 > 0.002) ? sf.x * (1.0 - sf.y) : 0.0;
						float w01 = (k01 > 0.002) ? (1.0 - sf.x) * sf.y : 0.0;
						float w11 = (k11 > 0.002) ? sf.x * sf.y : 0.0;
						float kw = w00 + w10 + w01 + w11;
						float raw_sbox = texture2DLod(s_tileAtlas, (sat0 + sbox + 0.5) * u_lutParams.zw, 0.0).r;
						float fallback_k = (raw_sbox > 0.002) ? (raw_sbox * (255.0 / 128.0)) : 1.0;
						lat_k = (kw > 0.0001) ? (((k00 * w00 + k10 * w10 + k01 * w01 + k11 * w11) / kw) * (255.0 / 128.0)) : fallback_k;
					} else {
						float raw_sbox = texture2DLod(s_tileAtlas, (sat0 + sbox + 0.5) * u_lutParams.zw, 0.0).r;
						lat_k = (raw_sbox > 0.002 || u_hdParams.x < 0.5) ? (raw_sbox * (255.0 / 128.0)) : 1.0;
					}
					if (u_hdParams.x > 0.5 && u_cellLight.x > 0.5) {
						// Preserve 3D hillside directional relief while smoothing raw 8-bit per-tile facet steps.
						lat_k = mix(1.0, clamp(lat_k, 0.80, 1.16), 0.56);
					}
				}
			}
			dbg_q = lq;
			float fn = 1.0 / u_cellLight.z;
			// The ground round the pixel (the first wide square). Where every cell in reach is one plain ground the pixel keeps its art.
			vec3 dlo;
			vec3 dhi;
			vec2 wuv = vec2(clamp(lq.x, 0.5, fn - 0.5) * 0.5, (2.0 * fn + clamp(lq.y, 0.5, fn - 0.5)) * (1.0 / 3.0)) * u_cellLight.z;
			Lat_Cover(texture2DLod(s_latWide, wuv, 0.0), dlo, dhi);
			float fam = mod(floor(ocode / 256.0), 8.0);
			float bfam_raw = mod(floor(ocode / 2048.0), 8.0);
			float bfam = bfam_raw > 0.5 ? bfam_raw : 1.0;
			float hgroup = fam;
			bool solid = true;
			// Painted families (when enabled): a cell keeps its art against clear ground.
#ifdef TERRAIN_SNOW
			bool painted_on = u_latBlend[5].w > 0.5;
			bool painted_cell = painted_on && !lat_slope && (abs(fam - 2.0) < 0.5 || abs(fam - 4.0) < 0.5);
#else
			bool painted_on = false;
			bool painted_cell = false;
#endif
			vec3 wlo = step(vec3(0.998, 0.998, 0.998), dlo);
			vec3 whi = step(vec3(0.998, 0.998, 0.998), dhi);
			float gtop = hgroup;
			float wtop = 1.0;
			if (lat_slope) {
				// A slope is not in the wide field: where every cell round it is one ground, the slope is that ground.
				for (int si = 1; si <= 6; si++) {
					gtop = Lat_Get(wlo, whi, float(si)) > 0.5 ? float(si) : gtop;
				}
			}
			float fringe = 1.0;
			float lat_keep = 0.0;
			float rough_in = wlo.z;
			bool is_piece = false;
			if (wlo.x + wlo.y + wlo.z + whi.x + whi.y + whi.z < 0.5) {
				// The ground the pixel's own art shows, and whether it is that ground through and through.
				float lb = floor(lt_own.b * 65535.0 + 0.5);
				float pslot = floor(lb / 256.0);
				is_piece = Lat_Bit(ocode, 64.0) > 0.5 && !lat_slope && pslot > 0.5;
				float oshare = 1.0;
				if (is_piece) {
					oshare = Lat_Mask_At(pslot, own_sub_init, texel);
					solid = max(oshare, 1.0 - oshare) >= u_latBlend[2].x;
					hgroup = oshare >= 0.5 ? fam : bfam;
				}
				// Toward a neighbouring slope, which has no painted picture and follows the field, the cell's own painted
				// picture gives way to the field over half a cell, so the two meet without a step (LatBlend::SLOPE_NEAR_*).
				float snear = lat_slope ? 0.0 : mod(lb, 256.0);
				float sfree = lat_slope ? 0.0 : 1.0;
				if (snear > 0.5) {
					vec2 cu = clamp(lq - lown, vec2(0.0, 0.0), vec2(1.0, 1.0));
					float sd = 2.0;
					sd = Lat_Bit(snear, 1.0) > 0.5 ? min(sd, cu.y) : sd;
					sd = Lat_Bit(snear, 2.0) > 0.5 ? min(sd, 1.0 - cu.x) : sd;
					sd = Lat_Bit(snear, 4.0) > 0.5 ? min(sd, 1.0 - cu.y) : sd;
					sd = Lat_Bit(snear, 8.0) > 0.5 ? min(sd, cu.x) : sd;
					sd = Lat_Bit(snear, 16.0) > 0.5 ? min(sd, length(cu)) : sd;
					sd = Lat_Bit(snear, 32.0) > 0.5 ? min(sd, length(cu - vec2(1.0, 0.0))) : sd;
					sd = Lat_Bit(snear, 64.0) > 0.5 ? min(sd, length(cu - vec2(1.0, 1.0))) : sd;
					sd = Lat_Bit(snear, 128.0) > 0.5 ? min(sd, length(cu - vec2(0.0, 1.0))) : sd;
					sfree = smoothstep(0.0, 0.5, sd);
				}
				// Only transition pieces keep their painted mask art; plain tiles always blend smoothly across cell edges.
				lat_keep = is_piece ? sfree * (1.0 - texture2DLod(s_latWide, wuv + vec2(0.5, 0.0), 0.0).b) : 0.0;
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
				vec3 olo = oshare * (one - step(vec3(0.5, 0.5, 0.5), abs(vec3(1.0, 2.0, 3.0) - vec3(fam, fam, fam))))
					+ (1.0 - oshare) * (one - step(vec3(0.5, 0.5, 0.5), abs(vec3(1.0, 2.0, 3.0) - vec3(bfam, bfam, bfam))));
				vec3 ohi = oshare * (one - step(vec3(0.5, 0.5, 0.5), abs(vec3(4.0, 5.0, 6.0) - vec3(fam, fam, fam))))
					+ (1.0 - oshare) * (one - step(vec3(0.5, 0.5, 0.5), abs(vec3(4.0, 5.0, 6.0) - vec3(bfam, bfam, bfam))));
				vec3 dn = vec3(u_latBlend[5].y, u_latBlend[5].y, u_latBlend[5].y);
				vec3 df = vec3(u_latBlend[5].z, u_latBlend[5].z, u_latBlend[5].z);
				// Only transition pieces keep a share of their painted ground; plain ground and slopes follow the field.
				float dkeep = is_piece ? sfree : 0.0;
				vec3 llo = vec3(0.0, u_latBlend[4].x, u_latBlend[4].y);
				vec3 lhi = vec3(u_latBlend[4].z, u_latBlend[4].w, u_latBlend[5].x);
				llo += (one - llo) * smoothstep(dn, df, abs(olo - wlo)) * step(vec3(0.0001, 0.0001, 0.0001), llo);
				lhi += (one - lhi) * smoothstep(dn, df, abs(ohi - whi)) * step(vec3(0.0001, 0.0001, 0.0001), lhi);
				llo *= dkeep;
				lhi *= dkeep;
				wlo.yz = mix(wlo.yz, olo.yz, llo.yz);
				whi = mix(whi, ohi, lhi);
				wlo.x = max(1.0 - wlo.y - wlo.z - whi.x - whi.y - whi.z, 0.0);
				rough_in = wlo.z;
#ifdef TERRAIN_SNOW
				if (painted_on && !lat_slope) {
					// The painted ground goes to rough ground beside it, by rough ground's coverage there, and the rest of it to clear ground (LatBlend::Shares_At, PAINTED_ZONE_*).
					// Hand off smoothly to s_latWide near snow slopes via sfree so flat painted pieces never leave a 2:1 diamond seam against slopes.
					float pzone = smoothstep(0.04, 0.30, wlo.z + whi.y + whi.z);
					vec3 p_lo = vec3(0.0, 0.0, wlo.z + (wlo.y + whi.x) * pzone * wlo.z / max(wlo.z + whi.y + whi.z, 0.0001));
					vec3 p_hi = vec3(0.0, whi.y, whi.z);
					p_lo.x = max(1.0 - p_lo.z - p_hi.y - p_hi.z, 0.0);
					wlo = mix(wlo, p_lo, sfree);
					whi = mix(whi, p_hi, sfree);
					solid = solid || (painted_cell && sfree > 0.999);
				}
#endif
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
#ifdef TERRAIN_SNOW
				if (painted_on && painted_cell) {
					// A painted family's cell keeps its own art for its family share while handing off smoothly via sfree near slopes.
					float pfree = 1.0 - smoothstep(0.20, 0.65, oshare);
					vec3 pwlo = vec3(0.0, 0.0, wlo.z * pfree);
					vec3 pwhi = vec3(0.0, whi.y * pfree, whi.z * pfree);
					float prest = 1.0 - pwlo.z - pwhi.y - pwhi.z;
					if (abs(hgroup - 2.0) < 0.5) {
						pwlo.y = prest;
					} else if (abs(hgroup - 4.0) < 0.5) {
						pwhi.x = prest;
					} else {
						pwlo.x = prest;
					}
					wlo = mix(wlo, pwlo, sfree);
					whi = mix(whi, pwhi, sfree);
				}
#endif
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
			if (u_hdParams.x > 0.5 && painted_on) {
				// Painted Snow families (ROCK/RLAT) keep lat_tone = 1.0 on their own cells; do not darken adjacent CLEAR snow toward dark rock.
				de.y = 0.0;
			}
			float dsum = de.x + de.y + de.z;
			vec3 earth = (de.x * u_latTone[1].rgb + de.y * u_latTone[2].rgb + de.z * u_latTone[3].rgb) / max(dsum, 0.0001);
			vec3 tone1 = vec3(1.0, 1.0, 1.0);
			vec3 tone2 = vec3(1.0, 1.0, 1.0);
			vec3 tone3 = vec3(1.0, 1.0, 1.0);
			// Rough ground: a slow tint, features several cells wide, so its repeated art differs from place to place. It grows from nothing at the patch's border, so it has no edge of its own.
			float rt = u_latBlend[3].w * smoothstep(0.5, 1.0, rough_in);
			if (rt > 0.001) {
				float rk = clamp((0.6 * Wc_Noise(lq * 0.17 + vec2(3.3, 14.7)) + 0.4 * Wc_Noise(lq * 0.41 + vec2(7.9, 3.1)) - 0.5) * 4.0, -1.0, 1.0) * rt;
				float rc = clamp((Wc_Noise(lq * 0.23 + vec2(41.3, 8.7)) - 0.5) * 4.0, -1.0, 1.0) * rt * 0.5;
				tone3 *= (1.0 + rk) * vec3(1.0 + rc, 1.0, 1.0 - rc);
			}
			if (dsum > 0.001) {
				tone1 += drift.x * (earth / u_latTone[1].rgb - 1.0);
				tone2 += drift.y * (earth / u_latTone[2].rgb - 1.0);
				tone3 += drift.z * (earth / u_latTone[3].rgb - 1.0);
			}
			float pv = floor(Wc_Hash(lat_pcell + vec2(13.7, 4.9)) * 7.999);
			lat_pv = pv;
			float wown = Lat_Get(wlo, whi, hgroup);
			// Non-piece tiles (clear, rough ground, ice, swamp) keep their own ground class rather than Clear's.
			float hcls = shore_slope ? 0.0 : ((painted_cell || lat_slope || !is_piece) ? kind - 2.0 : Lat_Plain_Class(hgroup));
			// In HD mode, route plain LAT grounds (CLEAR/ROUGH/SAND/GREEN/CRYS/BLUE) and stock ground slopes (lat_slope)
			// through u_latPlain so all cells randomize 8 variations and slopes project continuous flat-density ground + lat_k.
			bool hd_plain_ground = u_hdParams.x > 0.5 && !shore_slope && !is_piece && !painted_cell
				&& (lat_slope || (!lat_extra && abs(hcls - Lat_Plain_Class(hgroup)) < 0.5))
				&& Hd_Has(Lat_Plain_At(hgroup, pv));
			bool hd_no_own = u_hdParams.x > 0.5 && !lat_extra && !shore_slope && !Hd_Has(v_texcoord0.zw)
				&& (is_piece || abs(hcls - Lat_Plain_Class(hgroup)) < 0.5) && Hd_Has(Lat_Plain_At(hgroup, pv));
			bool classic = !hd_no_own && !hd_plain_ground && solid && wown > 0.999;
			// A piece's fringe pixel that the bent border has left behind shows its ground's plain tile, not the fringe.
#ifdef TERRAIN_SNOW
			bool own_art = !hd_no_own && !hd_plain_ground && (solid || ((abs(hgroup - 3.0) >= 0.5 || !is_piece) && wown <= 0.93) || lat_keep > 0.5);
#else
			bool own_art = !hd_no_own && !hd_plain_ground && (solid || wown <= 0.93 || lat_keep > 0.5);
#endif
			float sgroup = classic ? hgroup : gtop;
			lat_gtop = gtop;
			float pcls = sgroup == hgroup ? hcls : Lat_Plain_Class(sgroup);
			bool own_plain = !hd_no_own && painted_cell && sgroup == hgroup;
			if (pcls > -0.5 && !(classic && painted_cell)) {
				lat_px = true;
				lat_ca = u_gclassA[int(pcls + 0.5)];
				lat_cb = u_gclassB[int(pcls + 0.5)];
				lat_tone = own_plain ? vec3(1.0, 1.0, 1.0) : (sgroup < 1.5 ? tone1 : (sgroup < 2.5 ? tone2 : (sgroup < 3.5 ? tone3 : vec3(1.0, 1.0, 1.0))));
				if (!classic) {
					if (gtop != hgroup || !own_art) {
						abase = Lat_Plain_At(gtop, pv);
						atexel = ftexel;
						kind = shore_slope ? 33.0 : (2.0 + pcls);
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
							// A piece's own fringe pixel is painted with its fringe already; a plain tile on a slope takes its light.
							tg *= (g == hgroup && own_art && !solid) ? 1.0 : fringe;
							tg *= (g == hgroup && own_art) ? 1.0 : lat_k;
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
				lat_tone *= lat_moved ? lat_k : 1.0;
			}
		}
	}
#endif

#ifdef TERRAIN_SHEETS
	/*
	 * Ground of sheets. A diamond shows the ground, with the tile's own picture over it (premultiplied); an extra image shows its raised
	 * picture where that is solid. The raised half of a slope, and an extra image of a slope outside its raised picture, is ground too.
	 */
	vec2 tile = texture2DLod(s_tileAtlas, (v_texcoord0.zw + texel + 0.5) * u_lutParams.zw, 0.0).rg;
	float pal_idx = floor(tile.r * 255.0 + 0.5);
	float z_byte = floor(tile.g * 255.0 + 0.5);
	float sheet_ramp = mod(floor(lat_flags / 4.0), 32.0);
	float cliff_code = sheet_ramp > 20.5 ? sheet_ramp : 0.0;
	if (cliff_code > 0.0) {
		sheet_ramp = 0.0;
	}
	float sheet_lift = mod(floor(lat_flags / 256.0), 32.0);
	bool sheet_hd = Sheet_Has(v_texcoord0.zw);
	// The raised channel still owns its ground map after a snow shore has become natural ground.
	bool sheet_water_extra = lat_extra && sheet_ramp > 0.5 && ((kind > 32.5 && kind < 33.5) || snow_shore);
	bool sheet_has_map = !lat_extra || sheet_water_extra;
	bool sheet_ground = !lat_extra;
	/*
	 * How many units of depth the pixel lies further back than its picture says. The coarse pixels of a cell end in steps up to a row beyond
	 * its true edge, where a slope's picture ends too. There the neighbour goes first (its depth differs by one at the most), then the slope's
	 * own picture, taken a row further, then the ground of its raised image, then its diamond.
	 */
	float sheet_back = 0.0;
	vec4 sheet_own = vec4(0.0, 0.0, 0.0, 0.0);
	// The pixel's place with its level taken out, in 1x pixels from the map's corner. A slab of a falling cliff keeps the ground it fell with.
	vec2 sheet_cell = floor(v_texcoord3.zw + 0.5);
	vec2 sheet_p = lfrag + 0.5 + u_water[0].yz - u_gvar[5].yz + vec2(0.0, u_gvar[5].w * sheet_lift);
	if (lat_flags > 8191.5 && !lat_extra) {
		sheet_p = vec2((sheet_cell.x - sheet_cell.y) * 24.0 - 24.0, (sheet_cell.x + sheet_cell.y) * 12.0) + v_texcoord0.xy;
	}
	// The ground map: r the share of a second ground, g how near the bank is or, on a field, the share of the rows along y,
	// b that ground's role, a one less the share of a gravel apron. Role 254 is the water below a deck: open water, and the tile's own
	// picture lies on it after the waves (hdterrain.h MAP_ON_WATER).
	bool sheet_open = kind > 0.5 && kind < 1.5;		// A water tile without one is open water.
	float sheet_pool = 0.0;		// Still water in the tile's own picture.
	vec4 sheet_map = vec4(sheet_open ? 1.0 : 0.0, 0.0, 0.0, 1.0);
	float sheet_role = sheet_open ? 7.0 : 0.0;
	vec4 sheet_on = vec4(0.0, 0.0, 0.0, 0.0);		// What lies on the water below a deck: its shade, the mirrored piles and their foam.
	float sheet_on_dark = 0.0;		// The share of the water's colour that shade takes.
	vec2 sheet_q = vec2(sheet_p.y * (1.0 / 24.0) + sheet_p.x * (1.0 / 48.0), sheet_p.y * (1.0 / 24.0) - sheet_p.x * (1.0 / 48.0));
	float sheet_shines = 0.0;		// How much of the tile's own picture is liquid that shines by itself.
	float sheet_lit = 0.0;			// 1: the picture has a light map (growth_light.sh),
	vec3 sheet_light = vec3(0.0, 0.0, 0.0);		// and this is its light.
#ifdef TERRAIN_SNOW
	bool ice_change = v_texcoord1.z < -0.5;
	float ice_left = 0.0;
	float lake_ice = 0.0;
	float freezing = -1.0;
#endif
	if (sheet_hd) {
		float rim = Sheet_Rim();
		vec2 at = clamp(v_texcoord0.xy, vec2(rim, rim), v_texcoord4.xy - rim);
		sheet_own = Sheet_Tile_Texel(v_texcoord0.zw, at);
		float motion_word = floor(v_texcoord4.w + 0.5);
#ifdef TERRAIN_SNOW
		if (ice_change) {
			motion_word = mod(motion_word, 16.0);
		}
#endif
		BRANCH
		if (motion_word > 0.5 && !soil_ghost) {
			float code = motion_word;
			float edges = floor(code / 16.0);
			code -= 16.0 * edges;
			float lamps = step(255.5, edges);
			edges -= 256.0 * lamps;
			sheet_lit = min(edges, 1.0);
			vec4 live = vec4(at, -1.0, 1.0);
			BRANCH
			if (code > 0.5) {
				sheet_own = Motion_Picture(v_texcoord0.zw, at, v_texcoord4.xy, sheet_own, lat_extra, sheet_has_map, code, sheet_lit, sheet_p, sheet_q, sheet_shines, live);
			}
			BRANCH
			if (sheet_lit > 0.5 && u_growth[0].x > 0.0) {
				sheet_light = Growth_Light(v_texcoord0.zw, v_texcoord4.xy, sheet_has_map, live, sheet_p, lamps);
				if (edges > 1.5 && !lat_extra) {
					sheet_light = Growth_Fade(sheet_light, edges - 1.0, vec2(v_texcoord0.y / 24.0 + (v_texcoord0.x - 24.0) / 48.0, v_texcoord0.y / 24.0 - (v_texcoord0.x - 24.0) / 48.0));
				}
			}
			sheet_lit *= lat_extra ? 1.0 : sheet_own.a;
		}
		if (sheet_has_map) {
			vec4 map = Sheet_Tile_Texel(v_texcoord0.zw + vec2(0.0, v_texcoord4.y), at);
			float role = floor(map.b * 255.0 + 0.5);
			if (role < float(SHEET_ROLES) - 0.5) {
				sheet_map = map;
				sheet_role = role;
				// Over wet sand, a bog, packed earth and a dry bed g is water in the tile's own picture (hdterrain.h Holds_Pools).
				sheet_pool = (min(abs(role - 2.0), abs(role - 8.0)) < 0.5 || min(abs(role - 12.0), abs(role - 14.0)) < 0.5) ? map.g : 0.0;
			} else if (abs(role - 254.0) < 0.5) {
				sheet_on = sheet_own;
				float solid = max(max(sheet_on.r, sheet_on.g), sheet_on.b) / max(sheet_on.a, 0.004);
				sheet_on_dark = min(sheet_on.a, 0.9) * (1.0 - smoothstep(0.04, 0.12, solid));
				sheet_own = vec4(0.0, 0.0, 0.0, 0.0);
				sheet_map = vec4(1.0, 0.0, 0.0, 1.0);
				sheet_role = 7.0;
			}
		}
	}
#ifdef TERRAIN_SNOW
	BRANCH
	if (ice_change) {
		vec2 old_at = mod(floor(-v_texcoord1.zw - 0.5), 4096.0);
		float rim = Sheet_Rim();
		vec2 sample_at = clamp(v_texcoord0.xy, vec2(rim, rim), v_texcoord4.xy - rim);
		vec4 old = Sheet_Tile_Texel(old_at, sample_at);
		vec4 old_map = Sheet_Tile_Texel(old_at + vec2(0.0, v_texcoord4.y), sample_at);
		float previous_role = old_map.b * 255.0;
		float share = floor((v_texcoord4.w + 0.5) / 16.0) / 255.0;
		if (previous_role > 12.5 && sheet_role < 7.5) {
			// A hole opens over the water. Keep unpainted parts of the former sheet solid too.
			old.rgb += (1.0 - old.a) * Sheet_Colour(u_sheets[13].x, sheet_p);
			old.a = 1.0;
		} else if (previous_role < 7.5 && sheet_role > 12.5) {
			// The old white lip stays above the water as the new sheet freezes.
			ice_left = old.a;
			freezing = share;
			old += sheet_own * (1.0 - old.a);
		}
		if (sheet_role > 12.5) {
			sheet_map.g = mix((previous_role > 12.5) ? old_map.g : 1.0, sheet_map.g, share);
		}
		sheet_own = mix(old, sheet_own, share);
	}
#endif
#ifdef TERRAIN_SNOW
	// The third square of s_sheetNoise carries the lake across cell borders. Only the
	// centre read names a picture. Every other read, including the grain, is in map space.
	BRANCH
	if (!lat_extra && !is_ghost && sheet_ramp < 0.5 && u_water[7].w > 0.5 && u_ground[11].z > 0.5
		&& (abs(sheet_role - 7.0) < 0.5 || abs(sheet_role - 13.0) < 0.5)) {
		vec2 centre = sheet_cell + vec2_splat(0.5);
		vec4 owner = Sheet_Square(2.0, centre);
		BRANCH
		if (owner.a > 0.1) {
			bool frozen = owner.a > 0.875;
			bool bank = owner.a < 0.31;
			bool fall = owner.a >= 0.31 && owner.a < 0.47;
			bool beach = owner.a >= 0.47 && owner.a < 0.562;
			bool inlet = owner.a >= 0.562 && owner.a < 0.625;
			vec2 q = v_texcoord3.xy;
			vec2 d = abs(q - centre);
			float inside = 0.5 - max(d.x, d.y);
			// Meet the opposite picture at the same point along the side. A screen
			// normal advances three fifths as far on the other map axis.
			vec2 side = (d.x > d.y) ? vec2(sign(q.x - centre.x), 0.0) : vec2(0.0, sign(q.y - centre.y));
			vec2 edge = q + (side + 0.6 * side.yx) * inside;
			// At the bisector the nearest side changes. End that side's pull
			// smoothly there, leaving the continuous field at the corner.
			float turn = smoothstep(0.0, 0.058, abs(d.x - d.y));
			float inset = 1.0 - turn * (1.0 - smoothstep(0.02, 0.11, inside));
			vec2 sample_q = mix(edge, q, inset);
			vec4 lake = Sheet_Square(2.0, sample_q);
			BRANCH
			if (frozen || bank || lake.r > 0.075 || lake.b > 0.12 || beach || inlet || fall) {
				// Follow the side only a little here. Drawn out along its normal the teeth turn into dashes.
				vec2 grit = mix(q, sample_q, 0.25);
				q = sample_q;
				float rough = Wc_Noise(grit * 4.7 + vec2(7.1, 3.8)) - 0.5;
				float chips = Wc_Noise(grit * 13.8 + vec2(1.3, 4.9)) - 0.5;
				float tooth = 0.27 * rough + 0.15 * chips + 0.065 * (Wc_Noise(grit * 32.0) - 0.5);
				float core = smoothstep(0.028, 0.255, inside);
				float dry = smoothstep(0.19, 0.32, lake.b + 0.55 * tooth);
				// A shore piece can meet either another bank or a plain water tile.
				// Keep the shaped bank between shores. Carry the pool through a wet join.
				if (inside < 0.24) {
					vec4 beside = Sheet_Square(2.0, centre + side);
					// Keep compatible shores on their common painted contour. Where the
					// map places a wet side against a dry side, turn the lip inland.
					if ((beach || inlet || fall) && beside.a > 0.31 && beside.a < 0.625) {
						float bit = side.x > 0.5 ? 4.0 : (side.x < -0.5 ? 64.0 : (side.y > 0.5 ? 16.0 : 1.0));
						float opposite = bit < 8.0 ? bit * 16.0 : bit * 0.0625;
						float here = mod(floor((mod(floor(owner.a * 255.0 + 0.5), 16.0) + 16.0 * floor(owner.g * 255.0 + 0.5)) / bit), 4.0);
						float there = mod(floor((mod(floor(beside.a * 255.0 + 0.5), 16.0) + 16.0 * floor(beside.g * 255.0 + 0.5)) / opposite), 4.0);
						dry = max(dry, turn * min(abs(here - there), 1.0) * (1.0 - smoothstep(0.04, 0.20, inside + tooth * 0.30)));
					}
					if (beside.b > 0.5) {
						dry = max(dry, turn * (1.0 - smoothstep(0.04, 0.18, inside + tooth * 0.30)));
					}
					if ((beach || inlet || fall) && beside.a > 0.625) {
						float wet = turn * (1.0 - smoothstep(0.035, 0.19, inside + tooth * 0.36));
						sheet_map.r = mix(sheet_map.r, 1.0, wet);
						sheet_own *= beach ? 1.0 - wet : 1.0;
					}
				}
				float cover = lake.r - 0.415 + tooth;
				float blend_ice = lake.g;
				float skin = 0.0;
				if (frozen) {
					// The art sets the silhouette in the interior. Its movement and the
					// previous picture's alpha survive a break or a change of rim.
					float art = (sheet_role > 12.5) ? 1.0 : sheet_own.a;
					// Freeze above real water. Keeping the old lip inside this same
					// contour avoids darkening an entire diamond as a separate pass.
					BRANCH
					if (freezing >= 0.0) {
						vec2 fg = sheet_p * vec2(1.0, 2.0);
						float beside = max(Ground_Field(q, 0.0).b - freezing, 0.0);
						float needles = clamp(Ice_Voronoi_Edge(fg * 0.06 + vec2(3.7, 8.2)) * 1.6, 0.0, 1.0);
						float late = 0.65 * Wc_Noise(fg * 0.055 + vec2(14.3, 5.9)) + 0.35 * needles;
						float ahead = freezing * 1.34 - 0.17 + beside * 1.1 - late;
						art = max(ice_left, smoothstep(-0.15, 0.15, ahead));
						skin = core * 0.35 * min(freezing * 6.0, 1.0) * smoothstep(-0.45, -0.10, ahead);
					}
					cover = mix(cover, (art - 0.5) * 0.48 + tooth * 0.52, core * 0.90);
					if (sheet_role > 12.5) {
						blend_ice = mix(blend_ice, 1.0 - sheet_map.g, core * 0.67);
					}
					sheet_own = vec4_splat(0.0);
					sheet_map.g = 0.0;
				}
				if (!bank) {
					if (sheet_role > 12.5) {
						sheet_map.r = 1.0 - dry;
						sheet_role = 7.0;
					} else {
						sheet_map.r *= 1.0 - dry;
						sheet_map.g *= core;
						if (beach) {
							sheet_own *= 1.0 - dry;
						}
					}
				} else {
					// The ice shore is on land. Keep its backing snow and let the same
					// ragged lip cross it as crosses the water beside it.
					sheet_map.r = 0.0;
					sheet_own *= core;
				}
				float frost = max(skin, smoothstep(-0.053, 0.053, cover));
				BRANCH
				if (frost > 0.0) {
					float clear = smoothstep(0.17, 0.87, blend_ice + tooth * 0.58);
					vec3 grain = Sheet_Colour(u_sheets[13].x, sheet_p);
					vec3 blue = mix(vec3(0.563, 0.667, 0.824), vec3(0.687, 0.801, 0.924), clear);
					blue += (grain - vec3(0.676, 0.780, 0.885)) * mix(0.60, 0.41, clear);
					blue += vec3(0.033, 0.031, 0.023) * (1.0 - smoothstep(0.04, 0.13, cover));
					// A cracked sheet is opaque. Its fissures must survive even when no
					// ground underneath it is left for the ordinary ground tint pass.
					float cracks = smoothstep(0.08, 0.72, Ground_Field(q, 0.0).a);
					BRANCH
					if (cracks > 0.0) {
						float fissure_d = Ice_Voronoi_Edge(sheet_p * vec2(0.045, 0.09) + vec2(rough, chips) * 0.24);
						blue *= 1.0 - cracks * (0.036 + 0.36 * (1.0 - smoothstep(0.012, 0.072, fissure_d)));
					}
					lake_ice = frost * (1.0 - sheet_own.a);
					sheet_own += vec4(blue, 1.0) * lake_ice;
				}
			}
		}
	}
#endif
	if (sheet_water_extra) {
		if (pal_idx < 0.5) {
			discard;
		}
		sheet_ground = true;
		if (sheet_own.a < 0.5 && sheet_map.r < 0.02) {
			sheet_back = Sheet_Outline(v_texcoord0.zw, texel, v_texcoord4.xy) ? 3.0 : 0.0;
		}
		sheet_own.rgb *= sheet_own.a;
	} else if (lat_extra) {
		if (!sheet_hd || sheet_own.a < 0.5) {
			bool outline = sheet_ramp > 0.5 && Sheet_Outline(v_texcoord0.zw, texel, v_texcoord4.xy);
			vec2 in_diamond = sheet_p - vec2((sheet_cell.x - sheet_cell.y) * 24.0 - 24.0, (sheet_cell.x + sheet_cell.y) * 12.0);
			vec4 beside = vec4(0.0, 0.0, 0.0, 0.0);
			if (sheet_hd && sheet_ramp > 0.5 && ((outline && pal_idx > 0.5) || Sheet_Diamond_Rim(in_diamond))) {
				beside = Sheet_Beside(v_texcoord0.zw, v_texcoord0.xy + vec2((in_diamond.x < 24.0) ? 0.75 : -0.75, 0.0), v_texcoord4.xy);
			}
			if (beside.a >= 0.5) {
				// A picture's colour runs on past its outline, but not over all of its rectangle.
				sheet_own = vec4((dot(sheet_own.rgb, vec3(1.0, 1.0, 1.0)) > 0.0) ? sheet_own.rgb : beside.rgb, 1.0);
				sheet_back = 2.0;
			} else {
				if (pal_idx < 0.5 || (sheet_hd && sheet_ramp < 0.5)) {
					discard;
				}
				sheet_ground = sheet_ramp > 0.5;
				sheet_back = outline ? 3.0 : 0.0;
				sheet_own = vec4(0.0, 0.0, 0.0, 0.0);
				sheet_light = vec3(0.0, 0.0, 0.0);
				sheet_lit = 0.0;
			}
		}
	} else {
		float half_span = Diamond_Half_Span(texel.y);
		if (texel.x < 24.0 - half_span || texel.x >= 24.0 + half_span) {
			discard;
		}
		float edge = (sheet_ramp > 0.5) ? 2.0 * v_texcoord0.y - 0.5 : 2.0 * (floor(v_texcoord0.y * u_hdParams.w) + 1.0) / u_hdParams.w;
		if (abs(v_texcoord0.x - 24.0) > edge) {
			if (is_ghost) {
				discard;
			}
			sheet_back = 4.0;
		}
	}
	if (lat_extra && !sheet_ground && u_hdParams.w > 1.5 && SHEET_LOOK(9).w < 0.5) {
		z_byte = Sheet_Picture_Depth(v_texcoord0.zw, v_texcoord0.xy, v_texcoord4.xy, z_byte);
	}

	vec4 sheet_noise = vec4(0.0, 0.0, 0.0, 0.0);
	vec4 sheet_c = vec4(0.0, 0.0, 0.0, 0.5);	// The ground's colour and height,
	vec4 sheet_x = vec4(0.0, 0.0, 0.0, 0.0);	// the share of it that glows, takes the plain ground's tint, is plants, is paved (Sheet_Of),
	vec2 sheet_tilt = vec2(0.0, 0.0);			// how it tilts to the lamps (Sheet_Tilt),
	float sheet_ws = 0.0;						// and the share of open water over it.
#ifndef TERRAIN_SNOW
	BRANCH
	if (!lat_extra && !is_ghost && sheet_ramp < 0.5 && abs(sheet_role - 7.0) < 0.5 && (sheet_map.r > 0.0 || sheet_map.a < 1.0)) {
		vec2 local = vec2(v_texcoord0.y / 24.0 + (v_texcoord0.x - 24.0) / 48.0, v_texcoord0.y / 24.0 - (v_texcoord0.x - 24.0) / 48.0);
		Sheet_Bank(sheet_map, v_texcoord0.zw, sheet_cell, local, sheet_lift);
	}
#endif
	bool sheet_on_slope = sheet_ground && sheet_ramp > 0.5;		// Its place on the map is sheet_q.
	if (sheet_ground) {
		vec4 corners = u_ramp[int(clamp(sheet_ramp, 0.0, 20.0))];
		float l0 = 0.0;
		float l1 = 0.0;
		if (sheet_on_slope) {
			/*
			 * On a slope the field is read at the place of the slope the pixel shows. The sheets keep the density of flat ground: they are
			 * read as on flat ground at the level below the place and at the one above, which change over between the two (Sheet_Slope_Lift).
			 */
			vec2 dl = sheet_q - sheet_cell;
			vec2 tp = vec2(24.0 + (dl.x - dl.y) * 24.0, (dl.x + dl.y) * 12.0);
			if (lat_extra && !sheet_water_extra) {
				float own_lift = sheet_lift;
				sheet_ramp = Sheet_Behind(sheet_ramp, sheet_cell, sheet_lift, tp);
				corners = u_ramp[int(clamp(sheet_ramp, 0.0, 20.0))];
				sheet_p.y += u_gvar[5].w * (sheet_lift - own_lift);
			}
			sheet_q = sheet_cell + Lat_Ramp_Place(corners, tp);
			slift_w = Sheet_Slope_Lift(corners, tp, sheet_p - vec2(0.0, u_gvar[5].w * sheet_lift), l0, l1);
		}
		vec2 bent = sheet_q + Sheet_Bend(sheet_q);
		// Bent once more, finely: the slow noise's own contours are nearly straight.
		sheet_noise = Sheet_Noise(bent + Lat_Octave(sheet_q * 1.7 + vec2(8.9, 2.3)) * 0.45 + Lat_Octave(sheet_q * 4.3 + vec2(1.7, 15.1)) * 0.2);
		if (sheet_role < 6.5 || sheet_role > 7.5 || sheet_map.r < 1.0) {
			// The wind on plants, with the gusts of the grass (see Grass below) and off with its option.
			vec2 sway = vec2(0.0, 0.0);
			if (u_ground[1].z > 0.5 && u_grass[4].x > 0.5) {
				vec2 sg = (lfrag + u_water[0].yz) * vec2(1.0, 2.0);
				vec2 swind = u_ground[0].yz;
				float sph = dot(sg, swind) * u_ground[4].x - u_ground[3].y + (Wc_Noise(sg * 0.004 + vec2(4.1, 9.2)) - 0.5) * 2.0 * u_ground[6].z;
				float srr = (sin(sph) + 0.5 * sin(2.0 * sph + 1.7)) * (1.0 / 1.5);
				float sgn = Wc_Noise((sg - swind * (u_ground[0].x * u_ground[3].z)) * u_ground[4].w);
				float gust = max(smoothstep(0.35, 0.8, sgn), 0.8 * u_ground[0].w);
				float amp = u_grass[0].x * (1.0 + u_grass[0].z * u_ground[0].w) * (1.0 - u_grass[3].w * u_water[14].w) * (1.0 - u_grass[0].w);
				vec2 wdir = vec2(swind.x, swind.y * 0.5);
				wdir /= max(max(abs(wdir.x), abs(wdir.y)), 0.0001);
				sway = clamp(wdir * ((srr + (Wc_Noise(sg * 0.32 + vec2(3.7, 1.9)) - 0.5) * 2.0 * u_grass[0].y) * gust * amp), vec2(-1.0, -1.0), vec2(1.0, 1.0));
			}
			Sheet_Groups(bent, dbg_lo, dbg_hi);
			vec3 growth = Sheet_Growth(sheet_q);
			if (growth.x > 0.0) {
				float grown = growth.x;
				if (abs(sheet_role - 12.0) < 0.5 || Sheet_Has_Rows(sheet_role) || abs(sheet_role - 17.0) < 0.5) {
					// Of the second grounds only packed earth, fields and walk paths go over into it, as open ground does.
					sheet_map.r *= 1.0 - grown;
					grown /= 1.0 - sheet_map.r;
				}
				Sheet_Grow(grown, dbg_lo, dbg_hi);
			}
			vec2 slope_rise = is_ghost
				? ((sheet_ramp > 0.5) ? Sheet_Slope_Rise(sheet_cell + vec2(0.5, 0.5), sheet_cell, sheet_lift, corners) : vec2(0.0, 0.0))
				: Sheet_Slope_Rise(sheet_q, sheet_cell, sheet_lift, corners);
			vec3 surf_lo = dbg_lo;
			vec3 surf_hi = dbg_hi;
			dbg_q = sheet_q;
			lat_px = true;
			lat_ca.w = 1.0;
			float sheet_top;
			vec2 sheet_at = sheet_p + vec2(0.0, u_gvar[5].w * l0);
			sheet_c = Sheet_Surface(sheet_at, surf_lo, surf_hi, sheet_map, sheet_role, sheet_noise, sway, growth.yz, sheet_x, sheet_top);
			if (slift_w > 0.0) {
				vec4 above_x;
				float above_top;
				vec4 above = Sheet_Surface(sheet_p + vec2(0.0, u_gvar[5].w * l1), surf_lo, surf_hi, sheet_map, sheet_role, sheet_noise, sway, growth.yz, above_x, above_top);
				float aw = Sheet_Over(slift_w, sheet_c.a, above.a);
				sheet_top = (aw > 0.5) ? above_top : sheet_top;
				sheet_at.y = sheet_p.y + u_gvar[5].w * ((aw > 0.5) ? l1 : l0);
				sheet_c = mix(sheet_c, above, aw);
				sheet_x = mix(sheet_x, above_x, aw);
			}
			sheet_tilt = Sheet_Tilt(sheet_top, sheet_at, sway);
			bool on_slope = dot(slope_rise, slope_rise) > 0.0001;
			float scree = 0.0;
			BRANCH
			if (on_slope && !is_ghost && cliff_code < 0.5 && sheet_x.w < 0.5) {
				float second = (sheet_role >= 6.5 || abs(sheet_role - 5.0) <= 0.5) ? sheet_map.r : 0.0;
				float shoulder = max(max(1.0 - sheet_map.a, second), max(max(growth.x, dbg_hi.y), sheet_pool));
				BRANCH
				if (shoulder < 0.15) {
					scree = Sheet_Slope_Scree(sheet_q, slope_rise) * (1.0 - smoothstep(0.0, 0.15, shoulder));
				}
			}
			bool natural_scree = scree > 0.0;
			BRANCH
			if (natural_scree) {
				// The stones are those of the theatre's scree sheet, or of its rough ground where it has none (its row then holds the
				// plain ground's sheets), half in the hue of the ground they lie on; between them the ground shows as it is.
				float stone_role = (abs(u_sheets[10].x - u_sheets[1].x) < 0.5) ? 3.0 : 10.0;
				vec4 rough_x;
				float rough_top;
				vec2 rough_at = sheet_p + vec2(0.0, u_gvar[5].w * l0);
				vec4 rough_c = Sheet_Of(stone_role, rough_at, sheet_noise, sheet_map.g, vec2(0.0, 0.0), rough_x, rough_top);
				if (slift_w > 0.0) {
					vec4 rough_above_x;
					float rough_above_top;
					vec4 rough_above = Sheet_Of(stone_role, sheet_p + vec2(0.0, u_gvar[5].w * l1), sheet_noise, sheet_map.g,
						vec2(0.0, 0.0), rough_above_x, rough_above_top);
					float rw = Sheet_Over(slift_w, rough_c.a, rough_above.a);
					rough_c = mix(rough_c, rough_above, rw);
					rough_top = (rw > 0.5) ? rough_above_top : rough_top;
					rough_at.y = sheet_p.y + u_gvar[5].w * ((rw > 0.5) ? l1 : l0);
				}
				float pebble_mask = smoothstep(0.0, 0.12, rough_c.a - (1.0 - 0.74 * scree));
				float rough_luma = dot(rough_c.rgb, vec3(0.299, 0.587, 0.114));
				float gravel = pebble_mask * (1.0 - smoothstep(0.45, 0.85, dbg_lo.z));
				float soil_luma = dot(sheet_c.rgb, vec3(0.299, 0.587, 0.114));
				vec3 stone = mix(rough_c.rgb, sheet_c.rgb * (rough_luma / max(soil_luma, 0.02)), 0.5);
				float stone_share = gravel * mix(0.45, 0.85, smoothstep(0.30, 0.55, rough_c.a));
#ifdef TERRAIN_SNOW
				stone_share *= 0.6;		// Snow lies over the stones, and none of them is brighter than it.
#else
				stone *= 1.3;		// Bare rock is darker than the open ground.
#endif
				sheet_c.rgb = mix(sheet_c.rgb, min(stone, vec3(1.0, 1.0, 1.0)), stone_share);
				vec2 rough_tilt = Sheet_Tilt(rough_top, rough_at, vec2(0.0, 0.0));
				sheet_tilt = mix(sheet_tilt, rough_tilt, pebble_mask) * (1.0 + 0.55 * pebble_mask);
				sheet_tilt *= min(u_sheetRelief[0].w / max(length(sheet_tilt), 0.001), 1.0);
			}
			vec3 slope_lit = Sheet_Slope_Light_Rise(slope_rise);
			if (!is_ghost) {
				float slope_boost = natural_scree ? (0.35 * scree) : 0.0;
				if (sheet_ramp > 0.5) {
					// Subtle mid-slope contrast lift across height-changing diagonal slopes so they separate cleanly from flat ground.
					float cmin = min(min(corners.x, corners.y), min(corners.z, corners.w));
					float cmax = max(max(corners.x, corners.y), max(corners.z, corners.w));
					if (cmax - cmin > 0.5) {
						float diag = abs((corners.y - corners.w) * (corners.x - corners.z)) > 0.5
							? 1.0
							: clamp(abs(corners.y - corners.x + corners.z - corners.w) * 0.5, 0.0, 1.0);
						float mid_band = 4.0 * slift_w * (1.0 - slift_w);
						slope_boost = max(slope_boost, diag * mid_band);
					}
				}
				if (slope_boost > 0.001) {
					float lit_luma = dot(slope_lit, vec3(0.299, 0.587, 0.114));
					slope_lit = mix(vec3(1.0, 1.0, 1.0), slope_lit, 1.0 + 0.18 * slope_boost);
					slope_lit *= 1.0 + (lit_luma - 1.0) * (0.10 * slope_boost);
					slope_lit = clamp(slope_lit, vec3(0.55, 0.55, 0.55), vec3(1.28, 1.28, 1.28));
				}
			}
			sheet_c.rgb = Sheet_Crystal_Light(sheet_c.rgb * slope_lit, growth);
			BRANCH
			if (u_plants[1].w > 0.5 && sheet_x.w < 0.5) {
				float plant_keep = mix(0.55, 1.0, smoothstep(1.2, 2.0, Sheet_Zoom()));
				BRANCH
				if (on_slope) {
					float macro_slope = smoothstep(0.25, 0.75, length(slope_rise));
					plant_keep *= 1.0 - 0.55 * macro_slope;
				}
				BRANCH
				if (plant_keep < 1.0) {
					sheet_own = Plants_Far(sheet_own, sheet_q, sway, sheet_shines, plant_keep);
				} else {
					sheet_own = Plants_Over(sheet_own, sheet_q, sway, sheet_shines);
				}
			}
		}
		if (abs(sheet_role - 7.0) < 0.5) {
			sheet_ws = Sheet_Over(sheet_map.r, sheet_c.a, SHEET_LOOK(0).z);
		}
	}
	float sheet_seen = 1.0 - sheet_own.a;		// What the tile's own picture leaves of the ground.
	vec2 sheet_thin = vec2(0.0, 1.0);			// What the algae lose out on the water (Surf_Algae).
#ifndef TERRAIN_NO_WATER
	vec3 surf = vec3(-9.0, 0.0, 0.0);			// Where the pixel lies in the surf (Surf_Field).
	if (sheet_ground && u_surf[0].x > 0.5) {
		surf = Surf_Field(sheet_q);
		if (surf.x > u_surf[7].x) {
			sheet_thin = Surf_Algae(sheet_q, surf.x);
		}
	}
#endif
	float sheet_mat = (sheet_ws > 0.0) ? smoothstep(0.12, 0.70, Sheet_Open_Water(sheet_p, sheet_noise, sheet_thin).a) : 0.0;	// Algae on the water: waves and sheen end under them.
	vec2 sheet_shift = vec2(0.0, 0.0);			// Where the waves move the place the water is read from (1x pixels).
	float own_idx = pal_idx;
#else
	vec2 tile = texture2DLod(s_tileAtlas, (abase + atexel + 0.5) * u_lutParams.zw, 0.0).rg;
	float pal_idx = floor(tile.r * 255.0 + 0.5);
	float z_byte = floor(tile.g * 255.0 + 0.5);
	float own_idx = pal_idx;
	if (lat_moved) {
		// The depth, and on raised art which pixels are drawn at all, stay those of the cell's own tile.
		vec2 own_tile = texture2DLod(s_tileAtlas, (v_texcoord0.zw + texel + 0.5) * u_lutParams.zw, 0.0).rg;
		z_byte = floor(own_tile.g * 255.0 + 0.5);
		own_idx = floor(own_tile.r * 255.0 + 0.5);
	}
#ifndef TERRAIN_NO_WATER
	if (lat_px && (shore_slope || (snow_shore && lat_slope))) {
		float wmask = 0.0;
#ifdef TERRAIN_SNOW
		wmask = (u_water[0].w > 0.5) ? Shore_Extra_Water(floor(v_texcoord1.zw + 0.5), own_idx) : 0.0;
#else
		wmask = (u_water[0].w > 0.5) ? texture2DLod(s_tileAtlas, (v_texcoord0.zw + vec2(texel.x, texel.y + 24.0) + 0.5) * u_lutParams.zw, 0.0).g : 0.0;
#endif
		lat_shore_dry = 1.0 - smoothstep(0.05, 0.55, wmask);
		if (lat_shore_dry < 0.5 && lat_moved) {
			pal_idx = own_idx;
			lat_moved = false;
			lat_tone = vec3(1.0, 1.0, 1.0);
		}
		if (lat_shore_dry < 0.02) {
			lat_px = false;
			lat_sa.w = 0.0;
			lat_sb.w = 0.0;
		} else {
			lat_sa.w *= lat_shore_dry;
			lat_sb.w *= lat_shore_dry;
		}
	}
#endif
	if (lat_extra) {
		// The extra image skips index 0; when supersampled, an HD extra follows its 2x/4x alpha silhouette smoothly.
		vec4 hd_probe;
		if (u_hdParams.w > 1.5 && Hd_Sample_Rgba(v_texcoord0.zw, own_sub_init, hd_probe)) {
			if (hd_probe.a < 0.49 && !(lat_slope && own_idx >= 0.5)) {
				discard;
			}
			if (own_idx < 0.5) {
				vec2 tmax = max(v_texcoord4.xy - 1.0, vec2(0.0, 0.0));
				vec2 n0 = texture2DLod(s_tileAtlas, (v_texcoord0.zw + clamp(texel + vec2(1.0, 0.0), vec2(0.0, 0.0), tmax) + 0.5) * u_lutParams.zw, 0.0).rg;
				vec2 n1 = texture2DLod(s_tileAtlas, (v_texcoord0.zw + clamp(texel + vec2(-1.0, 0.0), vec2(0.0, 0.0), tmax) + 0.5) * u_lutParams.zw, 0.0).rg;
				vec2 n2 = texture2DLod(s_tileAtlas, (v_texcoord0.zw + clamp(texel + vec2(0.0, 1.0), vec2(0.0, 0.0), tmax) + 0.5) * u_lutParams.zw, 0.0).rg;
				vec2 n3 = texture2DLod(s_tileAtlas, (v_texcoord0.zw + clamp(texel + vec2(0.0, -1.0), vec2(0.0, 0.0), tmax) + 0.5) * u_lutParams.zw, 0.0).rg;
				vec2 nb = (n0.r > 0.002) ? n0 : ((n1.r > 0.002) ? n1 : ((n2.r > 0.002) ? n2 : n3));
				if (nb.r <= 0.002) {
					vec2 d0 = texture2DLod(s_tileAtlas, (v_texcoord0.zw + clamp(texel + vec2(1.0, 1.0), vec2(0.0, 0.0), tmax) + 0.5) * u_lutParams.zw, 0.0).rg;
					vec2 d1 = texture2DLod(s_tileAtlas, (v_texcoord0.zw + clamp(texel + vec2(-1.0, 1.0), vec2(0.0, 0.0), tmax) + 0.5) * u_lutParams.zw, 0.0).rg;
					vec2 d2 = texture2DLod(s_tileAtlas, (v_texcoord0.zw + clamp(texel + vec2(1.0, -1.0), vec2(0.0, 0.0), tmax) + 0.5) * u_lutParams.zw, 0.0).rg;
					vec2 d3 = texture2DLod(s_tileAtlas, (v_texcoord0.zw + clamp(texel + vec2(-1.0, -1.0), vec2(0.0, 0.0), tmax) + 0.5) * u_lutParams.zw, 0.0).rg;
					nb = (d0.r > 0.002) ? d0 : ((d1.r > 0.002) ? d1 : ((d2.r > 0.002) ? d2 : d3));
				}
				own_idx = floor(nb.r * 255.0 + 0.5);
				if (own_idx < 0.5) {
					discard;
				}
				z_byte = floor(nb.g * 255.0 + 0.5);
				if (!lat_moved) {
					pal_idx = own_idx;
				}
			}
		} else if (own_idx < 0.5) {
			discard;
		}
	} else if (!is_mesh) {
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
#endif

	// Water: the surface (waves, rain rings) and the per-cell field are read first, so the art
	// can still move a pixel along the steepest slopes (inside the same diamond); the depth keeps
	// the pixel's own z byte.
#ifdef TERRAIN_NO_WATER
	bool shorew = false;
	bool water = false;
	bool snow_open = false;
	bool paved = false;
	bool bridge_paved = false;
	vec2 wpx = vec2(0.0, 0.0);
	vec2 wg = vec2(0.0, 0.0);
	vec2 wgrad = vec2(0.0, 0.0);
	float wd = 0.0;
	float wchurn = 0.0;
	float wshore = 0.0;
	float wdb = 0.0;
	float wedge = 1.0;
	vec2 wflow = vec2(0.0, 0.0);
	float wfs = 0.0;
	float wph0 = 0.0;
	float wph1 = 0.5;
	float wfw = 0.5;
	float wsea = 0.0;
	float wcl = 1.0;
#else
	if (shore_extra) {
		// Painted water is the colour of water (unlit), and lies no higher than its cell's ground: a face's pixels stand above it.
		vec2 xfrag = lfrag;
		float xrow = 32767.0 - mod(floor(v_texcoord2.x + 0.5) + z_byte, 65536.0);
		float xlift = mod(floor(floor(v_texcoord2.z + 0.5) / 256.0), 32.0) * 12.0;
		bool xpaint = u_water[0].w > 0.5 && Shore_Extra_Water(floor(v_texcoord1.zw + 0.5), pal_idx) > 0.5;
		shore_extra = xpaint && xrow - xfrag.y <= xlift + 1.5;
		/*
		 * Water painted higher than that (up to two levels) is water seen behind the face, through a cave's mouth or a gap in the
		 * piece: the art's z data gives it the face's key, as if it were rock standing over the water. It keeps its art; the
		 * G-buffer marks it (A's low bit 4) so the reflections show it as the opening it is, the inside seen through it, not as
		 * rock (fs_waterfx.sc Refl_Kind 5, Refl_Opening).
		 */
		shore_hole = xpaint && !shore_extra && xrow - xfrag.y <= xlift + 24.5;
	}
	// Kind 33: a shore, cliff/water or waterfall cell next to water; the water layers apply to its blue pixels only.
#ifdef TERRAIN_SHEETS
	bool shorew = u_water[0].w > 0.5 && sheet_ws * sheet_seen > 0.004;		// Every tile's water has its share in its ground map.
	bool water = shorew;
#else
	bool shorew = snow_shore || shore_extra || (u_water[0].w > 0.5 && kind > 32.5 && kind < 33.5);
	bool water = shorew || (u_water[0].w > 0.5 && kind > 0.5 && kind < 1.5);
#endif
	/*
	 * The snow theatre's water tiles also paint ice floes and the edges of ice sheets. Those pixels are ice, not water: they take no
	 * water layers and carry the ice mark instead of the water mark (fs_waterfx.sc ICE_MARK), so the reflections treat them as the
	 * ice cells beside them and the ice reads as one sheet rather than diamond by diamond. Told by the art as a snow shore's are.
	 */
#ifdef TERRAIN_SNOW
	bool snow_open = water && !shorew && u_water[7].w > 0.5;
#else
	bool snow_open = false;
#endif
	bool paved = u_pave[0].x > 0.0 && abs(kind - u_pave[2].w) < 0.5;
	// Bridge head ramp/deck extra pieces (BRIDGE_PIECE_CODE 35, and non-water pixels of SHORE_EXTRA_BRIDGE_CODE 20)
	// share wet pavement darkening, puddle sheen and mark with paved roads while preserving water reflection marks.
	bool bridge_paved = u_pave[0].x > 0.0
		&& ((kind > 34.5 && kind < 35.5) || (kind > 19.5 && kind < 20.5 && !water && !shore_hole));
	vec2 wpx = vec2(0.0, 0.0);
	vec2 wg = vec2(0.0, 0.0);
	vec2 wgrad = vec2(0.0, 0.0);
	float wd = 0.0;			// Shore distance, cells.
	float wchurn = 0.0;		// Waterfall churn 0..1.
	float wshore = 0.0;		// 0 at the shore line .. 1 in the water.
	float wdb = 0.0;		// Shore distance bent by slow noise (cells): what lines along the shore follow.
	float wedge = 1.0;		// 0 at a water tile's border with land or ice that is no shore piece .. 1 half a cell or less inside.
	vec2 wflow = vec2(0.0, 0.0);	// Current, ground axes, length 0..1.
	float wfs = 0.0;
	float wph0 = 0.0;		// The two flow phases (half a cycle apart) and the weight of the first.
	float wph1 = 0.5;
	float wfw = 0.5;
	float wsea = 0.0;		// Sea state at this pixel 0..1 (seastate.h).
	vec4 wdisp = vec4(0.0, 0.0, 0.0, 0.0);	// Displaced water here: slope, height, foam.
	float wcl = 1.0;		// Body class 0 stream .. 1 open sea (waterbody.h); open where there is no texture.
	vec2 wcp = vec2(0.0, 0.0);	// The pixel's map position (cells) for the fine water depth.
	if (water) {
		vec2 frag = lfrag;
		wpx = frag + u_water[0].yz;
		wg = vec2(wpx.x, wpx.y * 2.0);
		// The field, smoothed over four bilinear taps (a tent about a cell wide), so no cell grid shows.
#ifdef TERRAIN_SHEETS
		vec2 cp = sheet_on_slope ? sheet_q : (shore_extra ? v_texcoord3.zw + 0.5 : v_texcoord3.xy);
#else
		vec2 cp = shore_extra ? v_texcoord3.zw + 0.5 : v_texcoord3.xy;
#endif
		wcp = cp;
		vec4 f00 = texture2DLod(s_waterField, WATER_FIELD_UV(cp + vec2(-0.35, -0.35)), 0.0);
		vec4 f10 = texture2DLod(s_waterField, WATER_FIELD_UV(cp + vec2(0.35, -0.35)), 0.0);
		vec4 f01 = texture2DLod(s_waterField, WATER_FIELD_UV(cp + vec2(-0.35, 0.35)), 0.0);
		vec4 f11 = texture2DLod(s_waterField, WATER_FIELD_UV(cp + vec2(0.35, 0.35)), 0.0);
		vec4 fld = (f00 + f10 + f01 + f11) * 0.25;
		wd = (u_water[15].y > 0.5) ? fld.r * u_water[8].w : u_water[8].w;
		wchurn = (u_water[15].y > 0.5) ? fld.g : 0.0;
		/*
		 * The shore distance is a value a cell read between cell centres, so its contours run along the tile rows and turn
		 * at the tile corners. Everything drawn along it (the lapping foam, the waves calming toward the shore) takes it bent
		 * by slow noise (up to about a third of a cell either way, the bend changing over one to two cells), so nothing
		 * traces the tile outline. Where a water tile meets land or ice that is no shore piece the water's own art ends at
		 * the tile's straight border (distance 0.5); there every layer fades to nothing at the border, over a width that
		 * wanders between a seventh and a third of a cell. Beside a shore piece (distance 0.9 there) nothing changes.
		 */
		wdb = wd + (Wc_Noise(wg * 0.011 + vec2(3.1, 7.4)) - 0.5) * 0.48 + (Wc_Noise(wg * 0.029 + vec2(11.2, 1.3)) - 0.5) * 0.2;
		if (!shorew && u_water[15].y > 0.5) {
			wedge = smoothstep(0.5, 0.5 + 0.38 * (0.4 + 0.6 * Wc_Noise(wg * 0.017 + vec2(5.7, 2.9))), wd);
		}
		wshore = smoothstep(u_water[9].w, u_water[10].w, wd) * wedge;

		// The water body here (class and current in one read), then the sea state it allows: small water takes a share.
		if (u_water[15].w > 0.5) {
			vec4 fvw = texture2DLod(s_waterField, WATER_FLOW_UV(cp), 0.0);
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
		wgrad *= mix(u_waterFlow[1].x, 1.0, smoothstep(0.5, u_waterFlow[1].y, wdb)) * (1.0 + u_waterFlow[1].z * wchurn);
		if (wchurn > 0.004) {
			float rg = texture2DLod(s_waterField, WATER_FIELD_UV(cp + vec2(0.5, 0.0)), 0.0).g - texture2DLod(s_waterField, WATER_FIELD_UV(cp - vec2(0.5, 0.0)), 0.0).g;
			float rh = texture2DLod(s_waterField, WATER_FIELD_UV(cp + vec2(0.0, 0.5)), 0.0).g - texture2DLod(s_waterField, WATER_FIELD_UV(cp - vec2(0.0, 0.5)), 0.0).g;
			vec2 od = -vec2(rg - rh, rg + rh) * 6.0 + ((wfs > 0.004) ? wflow / wfs * 0.08 : vec2(0.0, 0.0));
			vec2 odir = od / max(length(od), 0.0001);
			float rph = (1.0 - wchurn) * u_waterFlow[2].y * u_waterFlow[2].x - 6.2832 * fract(2.0 * u_waterFlow[0].w / u_water[15].z);
			wgrad += odir * (u_waterFlow[1].w * smoothstep(0.0, 1.0, wchurn) * cos(rph));
		}
		// What hulls, blasts and a broken dam did to the water. An extra image has no map position of its own.
		if (u_waterDisp.x > 0.0 && !shore_extra) {
			wdisp = texture2DLod(s_waterDisp, cp * u_waterDisp.y, 0.0) * vec4(u_waterDisp.xxx, u_waterDisp.w);
			wdisp.xy *= 0.65 / (1.0 + 0.85 * length(wdisp.xy));
			wgrad += wdisp.xy;
		}
		/*
		 * The art moves a pixel along the slope. A move that would leave the tile's diamond takes the opposite pixel
		 * instead, so the rim of every tile moves like its inside and no still line marks the border; on a shore tile
		 * only a water pixel takes a water pixel's place, so the art's own shore line stays and its water moves like
		 * the water tile beside it.
		 */
#ifdef TERRAIN_SHEETS
		sheet_shift = clamp(wgrad * (u_water[4].w * 2.5 * wshore), vec2(-1.0, -1.0), vec2(1.0, 1.0)) * (1.0 - sheet_mat);
#else
		vec2 step1 = floor(clamp(wgrad * (u_water[4].w * 2.5 * wshore), vec2(-1.0, -1.0), vec2(1.0, 1.0)) + 0.5);
		vec2 moved = texel + step1;
		float hs = Diamond_Half_Span(moved.y);
		if (!(moved.y >= 0.0 && moved.x >= 24.0 - hs && moved.x < 24.0 + hs)) {
			moved = texel - step1;
			hs = Diamond_Half_Span(moved.y);
		}
		if (!shore_extra && (moved.x != texel.x || moved.y != texel.y) && moved.y >= 0.0 && moved.x >= 24.0 - hs && moved.x < 24.0 + hs) {
			float moved_pal = floor(texture2DLod(s_tileAtlas, (v_texcoord0.zw + moved + 0.5) * u_lutParams.zw, 0.0).r * 255.0 + 0.5);
			bool take = moved_pal > 0.5;
			if (take && (shorew || snow_open)) {
				vec2 mslot = floor(v_texcoord1.zw + 0.5);
				vec3 m0 = texture2DLod(s_paletteLut, (mslot + vec2(pal_idx, 32.0) + 0.5) * u_lutParams.xy, 0.0).rgb;
				vec3 m1 = texture2DLod(s_paletteLut, (mslot + vec2(moved_pal, 32.0) + 0.5) * u_lutParams.xy, 0.0).rgb;
#ifdef TERRAIN_SNOW
				if (u_water[7].w > 0.5) {
					take = min(Snow_Water_Art(m0), Snow_Water_Art(m1)) > 0.5;
				} else
#endif
				{
					float mb0 = (m0.b - m0.r) / max(m0.r + m0.g + m0.b, 0.02);
					float mb1 = (m1.b - m1.r) / max(m1.r + m1.g + m1.b, 0.02);
					take = min(mb0, mb1) >= u_waterFlow[2].w;
				}
			}
			if (take) {
				pal_idx = moved_pal;
			}
		}
#endif
	}
#endif

	// Grass: the weight of the grass look at this pixel (class share, faded toward cells that are not grass), the
	// wind wave, and the sway: in a gust crest the art is read up to a pixel upwind, only between grass pixels.
	float grass_w = 0.0;
	float grass_rv = 0.0;
	float grass_ph = 0.0;
	float grass_env = 0.0;
	vec2 grass_delta = vec2(0.0, 0.0);
#ifndef TERRAIN_SHEETS
	if (u_ground[1].z > 0.5 && u_ground[1].w > 0.5 && u_terrainParams.w > 0.5 && kind > 1.5 && kind < 17.5) {
		vec4 sca = u_gclassA[int(kind - 1.5)];
		if (sca.y > 0.0) {
			grass_w = sca.y;
			if (u_ground[11].z > 0.5) {
				grass_w = smoothstep(0.5, 1.0, Ground_Field(v_texcoord3.xy, 0.0).b);
			}
			if (grass_w > 0.001) {
				vec2 sfrag = lfrag;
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
				grass_ph = sph;
				grass_env = senv;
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
							grass_delta = smoved - atexel;
						}
					}
				}
			}
		}
	}
#endif

	float flags = floor(v_texcoord2.z + 0.5);
	float use_z = mod(flags, 2.0);
	float is_extra = mod(floor(flags / 2.0), 2.0);
	float ramp = mod(floor(flags / 4.0), 32.0);
	float owner_inside = mod(floor(flags / 128.0), 2.0);
	float lift_levels = mod(floor(flags / 256.0), 32.0);
#ifdef TERRAIN_SHEETS
	// The raised half of a slope is ground like its diamond, and both are lit at the place of the slope they show.
	ramp = sheet_ramp;
	is_extra = sheet_ground ? 0.0 : is_extra;
	lift_levels = sheet_ground ? sheet_lift : lift_levels;
	vec2 ground_at = sheet_on_slope ? sheet_q : v_texcoord3.xy;
#define GROUND_AT ground_at
#define GROUND_IN_CELL clamp(ground_at - sheet_cell, vec2(0.0, 0.0), vec2(1.0, 1.0))
#else
#define GROUND_AT v_texcoord3.xy
#define GROUND_IN_CELL fract(v_texcoord3.xy)
#endif

	// The map position of the pixel in cells. An extra image's own value means nothing: its pixel is placed on the
	// plane of its tile's diamond.
	vec2 mpos = GROUND_AT;
	if (is_extra > 0.5) {
		vec2 mfrag = lfrag;
		vec2 md = mfrag + 0.5 + u_water[0].yz - u_gvar[5].yz;
		md.y += u_gvar[5].w * lift_levels;
		mpos = vec2(md.y * (1.0 / 24.0) + md.x * (1.0 / 48.0), md.y * (1.0 / 24.0) - md.x * (1.0 / 48.0));
	}
	// Where the pixel reads the per-cell fields (cell light, ground field, macro drift). An extra image (a cliff face, a
	// ridge) reads them as its diamond does where it stands on it: at the point of the diamond straight below the pixel
	// on the screen. They then run on along a cliff without a step at each cell, at the level of the ground at its foot.
	vec2 lpos = mpos;
	if (is_extra > 0.5) {
		vec2 lown = floor(v_texcoord3.zw + 0.5);
		float lback = max(max(lown.x - mpos.x, lown.y - mpos.y), 0.0);
		lpos = clamp(mpos + lback, lown, lown + 1.0);
	}

	bool sun_on = u_sunShadow[0].x > 0.5 && (owner_inside > 0.5 || u_edgeFade.y > 8.5) && !(u_edgeFade.y > 3.5 && u_edgeFade.y < 4.5);
	// The face an extra image's pixel stands on, for the sun shadow, crest cell-light feathering and the G-buffer normal (cliff faces lit by direction).
	bool face_on = u_matGround[1].w > 0.0 && u_matGround[0].x > 0.5 && owner_inside > 0.5 && (!water || shorew);
	bool sun_occ_ok = (u_sunShadow[0].x > 0.5 || u_matGround[1].w > 0.0) && (owner_inside > 0.5 || u_edgeFade.y > 8.5);
	vec2 face_p = vec2(0.0, 0.0);
	float face_z = 0.0;
	vec2 face_n = vec2(0.0, 0.0);
	float face_low = 0.0;
	float face_high = 0.0;
	float face_up = 0.0;
	float face_piece = (kind > 34.5 && kind < 35.5) ? 1.0 : 0.0;
	// High mountain massif raised strips (GpuGroundLook::PEAK_STRIP_KIND = 30) carry painted light; skip game sun shadow and face-frame lookup.
	bool peak_strip = is_extra > 0.5 && kind > 29.5 && kind < 30.5;
	float cliff_weight = 0.0;
#ifdef TERRAIN_SHEETS
	// The unpainted part of a diamond belongs to the surrounding ground. Where a
	// cap tapers off, crossfade to that ground's own shadow with the artwork.
	if (cliff_code > 0.0 && sheet_hd && sun_on) {
		cliff_weight = sheet_ground ? smoothstep(0.02, 0.95, sheet_own.a) : 1.0;
	}
	// A mountain's block whose rock the sun shadow's height field holds (rockrise.h).
	bool mountain = v_texcoord4.z < -0.5;
#endif
	bool sun_cliff = cliff_weight > 0.0;
	if (!peak_strip && (is_extra > 0.5 || sun_cliff) && ((u_cellLight.x > 0.5 && sun_occ_ok) || sun_on || face_on)) {
		vec2 sfrag = lfrag;
		float ground_row = 32767.0 - mod(floor(v_texcoord2.x + 0.5) + z_byte, 65536.0);
		float sa = (ground_row + 0.5 + u_water[0].z) * (1.0 / 12.0);		// X + Y, cells.
		float sb = (sfrag.x + 0.5 + u_water[0].y) * (1.0 / 24.0);		// X - Y.
		face_p = vec2((sa + sb) * 0.5, (sa - sb) * 0.5);
		face_z = (ground_row - sfrag.y) * (104.0 / 12.0);
#ifdef TERRAIN_SHEETS
		if (sun_cliff) {
			Sun_Cliff_Point(face_p, face_z, sheet_lift, cliff_code);
		}
		// The field knows a mountain by one height a cell: a pixel of its rock below that surface stands on it, or half the rock would lie in the ground.
		if (mountain && u_sunShadow[0].x > 0.5) {
			face_z = max(face_z, Sun_Fine(face_p));
		}
#endif
		face_up = Face_Frame(face_p, face_z, face_piece, face_n, face_low, face_high);
	}

	float surf_foam_px = 0.0;		// The surf's foam and what stirs the water here, for their light at night.
	float stirred_px = 0.0;
	float light_val = texture2DLod(s_lightRt, v_texcoord1.xy, 0.0).r;
	float shade = floor(v_texcoord2.y + 0.5);
	float shade_v = (shade + 0.5) / 256.0;
	vec2 slot = floor(v_texcoord1.zw + 0.5);
#if defined(TERRAIN_SHEETS) && defined(TERRAIN_SNOW)
	if (ice_change) {
		slot = floor((-slot - 1.0) / 4096.0) * vec2(256.0, 64.0);
	}
#endif
	vec3 rgb;
	vec3 snow_lit = vec3(0.0, 0.0, 0.0);
	float g_row0 = 0.0;		// True colour: the lower of the two level rows around the band (relief taps).
	bool hd_own = false;
	vec3 hd_unlit = vec3(0.0, 0.0, 0.0);
#ifdef TERRAIN_SHEETS
	if (sheet_ws > 0.0) {
		vec3 underlying = Sheet_Water(sheet_p + sheet_shift, sheet_map.g, sheet_noise, sheet_thin);
#ifdef TERRAIN_SNOW
		// Below the existing cascade use the same two levels as the snow on its banks.
		BRANCH
		if (u_water[7].w > 0.5 && sheet_on_slope && sheet_ramp > 2.5 && sheet_ramp < 4.5 && slift_w > 0.0) {
			vec2 above = sheet_p + sheet_shift + vec2(0.0, u_gvar[5].w);
			underlying = mix(underlying, Sheet_Water(above, sheet_map.g, sheet_noise, sheet_thin), slift_w);
		}
#endif
		sheet_c.rgb = mix(sheet_c.rgb, underlying, sheet_ws);
	}
	sheet_ws *= sheet_seen;
	sheet_x *= sheet_seen - sheet_ws;
	if (sheet_ground || sheet_hd) {
		hd_own = true;
		hd_unlit = sheet_ground ? sheet_own.rgb + sheet_c.rgb * sheet_seen : sheet_own.rgb;
	}
#endif

	if (u_terrainParams.w > 0.5) {
		// True colour: the alpha buffer value and the band as floats, the colour interpolated
		// between the two level rows around the band. Rounded, both give the parity choice.
		float a = clamp(light_val * 127.0, 0.0, 255.0);
		float a0 = floor(a);
		float a1 = min(a0 + 1.0, 255.0);
		vec4 cl = vec4(1.0, 1.0, 1.0, shade);
		bool cl_blended = false;
		if (u_cellLight.x > 0.5) {
			float ho = 0.0;
			cl = Cell_Light(v_texcoord3, lpos, cl_blended, ho);
			if (is_extra > 0.5 && sun_occ_ok && face_piece < 0.5 && face_high - face_low > 110.0) {
				float crest_n = (Wc_Noise(face_p * 2.3) - 0.5) * 0.16;
				float crest_h = (face_z - face_low) / max(face_high - face_low, 104.0);
				float crest_t = smoothstep(0.50 + crest_n, 0.96 + crest_n * 0.5, crest_h) * smoothstep(110.0, 180.0, face_high - face_low);
				if (crest_t > 0.0) {
					vec2 hi_cell = floor(face_p - face_n * 0.85);
					vec2 hi_uv = (hi_cell + 0.5) * u_cellLight.z;
					float h_hi = floor(texture2DLod(s_cellHeight, CELL_H_UV(hi_uv), 0.0).r * 255.0 + 0.5);
					if (h_hi < 254.5 && h_hi > ho + 0.5) {
						vec4 cl_hi = texture2DLod(s_cellLight, hi_uv, 0.0);
						cl = mix(cl, cl_hi, crest_t);
						cl_blended = true;
					}
				}
			}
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
		/*
		 * A cell lit past daylight (a light post's cell light): the colour table's rows above the row with a level scale of
		 * one are clipped at full, so bright snow went flat white in steps of whole cells. The colour is made at daylight
		 * (that row, the tint held to one), borders and all, and the light over it is eased into the headroom at the end.
		 */
		float lit_k = 1.0;
		vec3 tint_k = vec3(1.0, 1.0, 1.0);
		if (u_cellLight.x > 0.5 && u_cellLight.y > 0.5 && (band_f > u_cellLight.y || max(cl.r, max(cl.g, cl.b)) > 1.0)) {
			lit_k = max(band_f / u_cellLight.y, 1.0);
			band_f = min(band_f, u_cellLight.y);
			vec3 held = min(cl.rgb, vec3(1.0, 1.0, 1.0));
			tint_k = cl.rgb / max(held, vec3(1.0e-3, 1.0e-3, 1.0e-3));
			cl.rgb = held;
		}
		float row0 = floor(band_f);
		g_row0 = row0;
		float row1 = min(row0 + 1.0, (u_hdParams.x > 0.5) ? 62.0 : 63.0);
		vec3 c0 = texture2DLod(s_paletteLut, (slot + vec2(pal_idx, row0) + 0.5) * u_lutParams.xy, 0.0).rgb;
		vec3 c1 = texture2DLod(s_paletteLut, (slot + vec2(pal_idx, row1) + 0.5) * u_lutParams.xy, 0.0).rgb;
		rgb = mix(c0, c1, band_f - row0);
		vec2 own_sub = own_sub_init;
		vec2 hd_sub = (lat_moved ? fsub : own_sub) + grass_delta;
		vec3 hd_c = vec3(0.0, 0.0, 0.0);
		vec3 hd_dscale = (u_cellLight.x > 0.5)
			? (u_hdBaseTint.xyz * (band_f * u_hdBaseTint.w))
			: (texture2DLod(s_paletteLut, (slot + vec2(0.0, 63.0) + 0.5) * u_lutParams.xy, 0.0).rgb * (2.0 * band_f * (1.0 / 31.0)));
#ifdef TERRAIN_SHEETS
		hd_c = Day_Lift(hd_unlit, SHEET_LOOK(15));
		if (sheet_on.a > 0.0) {
			sheet_on.rgb = min(Day_Lift(sheet_on.rgb / sheet_on.a, SHEET_LOOK(15)) * hd_dscale * cl.rgb * lit_k * tint_k, vec3(1.0, 1.0, 1.0)) * sheet_on.a;
		}
		if (hd_own) {
			if (SHEET_LOOK(13).x > 0.0) {
				// What glows keeps a part of the light of day, but not under fog and shroud.
				float seen_day = min(light_val, 1.0);
				hd_dscale = mix(hd_dscale, max(hd_dscale, vec3(seen_day, seen_day, seen_day) / max(cl.rgb, vec3(0.02, 0.02, 0.02))),
					Sheet_Glow(hd_unlit, max(sheet_x.x, sheet_shines), sheet_q) * (1.0 - sheet_lit));
			}
			rgb = min(hd_c * hd_dscale, vec3(1.0, 1.0, 1.0));
		}
#else
		if (Hd_Sample(abase, hd_sub, hd_c)) {
			if (lat_moved && lat_gtop > 0.5) {
				// Sharp S-curve world-space region swap (no 50/50 micro-pebble washout!) across 8 rhombic-rim-locked HD plain variations.
				float mn_sel = Wc_Noise(mpos * 0.13 + vec2(17.3, 9.7));
				float pv_alt = mod(lat_pv + 2.0 + floor(mn_sel * 4.99), 8.0);
				vec3 hd_alt = vec3(0.0, 0.0, 0.0);
				if (Hd_Sample(Lat_Plain_At(lat_gtop, pv_alt), hd_sub, hd_alt)) {
					float mw_alt = smoothstep(0.43, 0.57, Wc_Noise(mpos * 0.24 + vec2(5.3, 11.9)));
					hd_c = mix(hd_c, hd_alt, mw_alt);
				}
			}
			hd_own = true;
			hd_unlit = hd_c;
			rgb = min(hd_c * hd_dscale, vec3(1.0, 1.0, 1.0));
		}
#endif
		if (u_cellLight.x > 0.5) {
			/*
			 * The cell's tint over the base table's. A channel the base table holds at full lost what
			 * was above it; where the tint lowers that channel it is rebuilt from the row with a level
			 * scale of one, which is never full, scaled to this band.
			 */
			if (hd_own) {
				rgb = min(hd_c * hd_dscale * cl.rgb, vec3(1.0, 1.0, 1.0));
			} else {
				vec3 sat = step(vec3(254.5 / 255.0, 254.5 / 255.0, 254.5 / 255.0), max(c0, c1)) * step(cl.rgb, vec3(0.9999, 0.9999, 0.9999));
				rgb *= cl.rgb;
				if (sat.x + sat.y + sat.z > 0.0 && u_cellLight.y > 0.5) {
					vec3 cm = texture2DLod(s_paletteLut, (slot + vec2(pal_idx, u_cellLight.y) + 0.5) * u_lutParams.xy, 0.0).rgb;
					rgb = mix(rgb, cm * (band_f / u_cellLight.y) * cl.rgb, sat);
				}
			}
			float base_mid = (u_cellLight.x > 0.5 && u_cellLight.y > 0.5) ? u_cellLight.y : 32.0;
			snow_lit = min(cl.rgb * (band_f / base_mid) * lit_k * tint_k, vec3(1.25, 1.25, 1.25));
#ifndef TERRAIN_SHEETS
			rgb *= lat_tone;
			float pv1 = 0.0;
			bool slope_xfade = lat_slope && slift_w > 0.002;
			if (slope_xfade) {
				pv1 = floor(Wc_Hash(lat_pcell1 + vec2(13.7, 4.9)) * 7.999);
				if (lat_moved) {
					vec2 ap1 = Lat_Plain_At(lat_gtop, pv1);
					vec3 hd1;
					vec3 rgb1;
					if (Hd_Sample(ap1, fsub1, hd1)) {
						float mn_sel1 = Wc_Noise(mpos * 0.13 + vec2(17.3, 9.7));
						float pv1_alt = mod(pv1 + 2.0 + floor(mn_sel1 * 4.99), 8.0);
						vec3 hd1_alt = vec3(0.0, 0.0, 0.0);
						if (Hd_Sample(Lat_Plain_At(lat_gtop, pv1_alt), fsub1, hd1_alt)) {
							float mw1_alt = smoothstep(0.43, 0.57, Wc_Noise(mpos * 0.24 + vec2(5.3, 11.9)));
							hd1 = mix(hd1, hd1_alt, mw1_alt);
						}
						rgb1 = min(hd1 * hd_dscale * cl.rgb, vec3(1.0, 1.0, 1.0)) * lat_tone;
					} else {
						float i1 = floor(texture2DLod(s_tileAtlas, (ap1 + ftexel1 + 0.5) * u_lutParams.zw, 0.0).r * 255.0 + 0.5);
						rgb1 = mix(texture2DLod(s_paletteLut, (slot + vec2(i1, row0) + 0.5) * u_lutParams.xy, 0.0).rgb,
							texture2DLod(s_paletteLut, (slot + vec2(i1, row1) + 0.5) * u_lutParams.xy, 0.0).rgb, band_f - row0) * cl.rgb * lat_tone;
					}
					rgb = mix(rgb, rgb1, slift_w);
				}
			}
			if (lat_sa.w > 0.0) {
				// The other grounds at a border: their plain tiles through the same rows of the colour table.
				// The cell's own art at its own texel, a plain tile at the texel of the place (they differ on a slope).
				bool sa_own = (lat_sa.x == v_texcoord0.z && lat_sa.y == v_texcoord0.w);
				vec2 sta = sa_own ? texel : ftexel;
				vec3 hda;
				vec3 ra;
				if (Hd_Sample(lat_sa.xy, sa_own ? own_sub : fsub, hda)) {
					ra = min(hda * hd_dscale * cl.rgb, vec3(1.0, 1.0, 1.0)) * lat_ta;
				} else {
					float ia = floor(texture2DLod(s_tileAtlas, (lat_sa.xy + sta + 0.5) * u_lutParams.zw, 0.0).r * 255.0 + 0.5);
					ra = mix(texture2DLod(s_paletteLut, (slot + vec2(ia, row0) + 0.5) * u_lutParams.xy, 0.0).rgb,
						texture2DLod(s_paletteLut, (slot + vec2(ia, row1) + 0.5) * u_lutParams.xy, 0.0).rgb, band_f - row0) * cl.rgb * lat_ta;
				}
				if (!sa_own && slope_xfade) {
					vec2 sa1 = Lat_Plain_At(lat_sa.z, pv1);
					vec3 hda1;
					vec3 ra1;
					if (Hd_Sample(sa1, fsub1, hda1)) {
						ra1 = min(hda1 * hd_dscale * cl.rgb, vec3(1.0, 1.0, 1.0)) * lat_ta;
					} else {
						float ia1 = floor(texture2DLod(s_tileAtlas, (sa1 + ftexel1 + 0.5) * u_lutParams.zw, 0.0).r * 255.0 + 0.5);
						ra1 = mix(texture2DLod(s_paletteLut, (slot + vec2(ia1, row0) + 0.5) * u_lutParams.xy, 0.0).rgb,
							texture2DLod(s_paletteLut, (slot + vec2(ia1, row1) + 0.5) * u_lutParams.xy, 0.0).rgb, band_f - row0) * cl.rgb * lat_ta;
					}
					ra = mix(ra, ra1, slift_w);
				}
				vec3 rb = vec3(0.0, 0.0, 0.0);
				if (lat_sb.w > 0.0) {
					bool sb_own = (lat_sb.x == v_texcoord0.z && lat_sb.y == v_texcoord0.w);
					vec2 stb = sb_own ? texel : ftexel;
					vec3 hdb;
					if (Hd_Sample(lat_sb.xy, sb_own ? own_sub : fsub, hdb)) {
						rb = min(hdb * hd_dscale * cl.rgb, vec3(1.0, 1.0, 1.0)) * lat_tb;
					} else {
						float ib = floor(texture2DLod(s_tileAtlas, (lat_sb.xy + stb + 0.5) * u_lutParams.zw, 0.0).r * 255.0 + 0.5);
						rb = mix(texture2DLod(s_paletteLut, (slot + vec2(ib, row0) + 0.5) * u_lutParams.xy, 0.0).rgb,
							texture2DLod(s_paletteLut, (slot + vec2(ib, row1) + 0.5) * u_lutParams.xy, 0.0).rgb, band_f - row0) * cl.rgb * lat_tb;
					}
					if (!sb_own && slope_xfade) {
						vec2 sb1 = Lat_Plain_At(lat_sb.z, pv1);
						vec3 hdb1;
						vec3 rb1;
						if (Hd_Sample(sb1, fsub1, hdb1)) {
							rb1 = min(hdb1 * hd_dscale * cl.rgb, vec3(1.0, 1.0, 1.0)) * lat_tb;
						} else {
							float ib1 = floor(texture2DLod(s_tileAtlas, (sb1 + ftexel1 + 0.5) * u_lutParams.zw, 0.0).r * 255.0 + 0.5);
							rb1 = mix(texture2DLod(s_paletteLut, (slot + vec2(ib1, row0) + 0.5) * u_lutParams.xy, 0.0).rgb,
								texture2DLod(s_paletteLut, (slot + vec2(ib1, row1) + 0.5) * u_lutParams.xy, 0.0).rgb, band_f - row0) * cl.rgb * lat_tb;
						}
						rb = mix(rb, rb1, slift_w);
					}
				}
				float w1_blend = (lat_shore_dry < 0.999) ? lat_w1 * lat_shore_dry + (1.0 - lat_shore_dry) : lat_w1;
				rgb = (rgb * w1_blend + ra * lat_sa.w + rb * lat_sb.w) / max(w1_blend + lat_sa.w + lat_sb.w, 0.0001);
			}
#endif
			if (lit_k > 1.0 || max(tint_k.r, max(tint_k.g, tint_k.b)) > 1.0) {
				rgb = Lit_Shoulder(rgb, rgb * lit_k * tint_k);
			}
			rgb = min(rgb, vec3(1.0, 1.0, 1.0));
			if (cl_blended) {
				// The world target is 8 bits a channel: half a step of noise fixed to the map keeps a gradient from banding.
				vec2 dq = floor(lfrag + 0.0001) + u_water[0].yz;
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
	// Deferred water-run tiles lose equal-depth LEQUAL ties against earlier land while keeping water-over-water order.
	float depth_units = is_mesh ? ceil(clamp(v_texcoord2.x, 0.0, 65535.0) - 0.0001) : mod(floor(v_texcoord2.x + 0.5) + use_z * z_byte, 65536.0);
	float depth_bias = 0.0;
#ifndef TERRAIN_NO_WATER
#ifdef TERRAIN_SHEETS
	if (use_z > 0.5 && (water || paved || sheet_open || shore_slope || wpiece > 0.5)) {
#else
	if (use_z > 0.5 && (water || paved || shore_hole || raw_shore_extra || wpiece > 0.5)) {
#endif
		depth_bias = 0.03125;
	}
#endif
#ifdef TERRAIN_SHEETS
	depth_bias = max(depth_bias, sheet_back);
#endif
	float biased_depth = clamp(depth_units + depth_bias, 0.0, 65535.0);
	gl_FragDepth = biased_depth / 65535.0;

	/*
	 * Ground shading (docs/gpu_ground_shading.md): relief, large-scale tint, soil bleeding near
	 * water and Tiberium, wind ripples on grass, the Firestorm Tiberium ground. True colour only.
	 * Everything multiplies the lit colour (so light level, fog and shroud darkness stay) except the
	 * Tiberium glow, which is gated by the pixel's own lit luminance. Writes no depth or alpha.
	 */
	float shore_dry = 1.0;
#ifdef TERRAIN_SHEETS
	shore_dry = 1.0 - sheet_ws;
#elif !defined(TERRAIN_NO_WATER)
	if (shorew) {
#ifdef TERRAIN_SNOW
		shore_dry = 1.0 - ((u_water[7].w > 0.5) ? Snow_Water_At(slot, pal_idx)
			: smoothstep(u_waterFlow[2].z, u_waterFlow[2].w, (rgb.b - rgb.r) / max(rgb.r + rgb.g + rgb.b, 0.02)));
#else
		shore_dry = 1.0 - smoothstep(u_waterFlow[2].z, u_waterFlow[2].w, (rgb.b - rgb.r) / max(rgb.r + rgb.g + rgb.b, 0.02));
#endif
	}
#endif
	lat_shore_dry *= shore_dry;
	vec2 relief_g = vec2(0.0, 0.0);		// Relief slope (relative luminance, ground axes) for the G-buffer normal.
#ifdef TERRAIN_SNOW
	/*
	 * New ice (kind 16) closes over its cell in place of standing there at once: the ground field's b at the cell's own centre is how
	 * far it has come (gputerrain.cpp ICE_FORM_SECONDS; 1 on ice that has set). It grows from the ice beside the cell, where the field
	 * between the cells is higher, in needles and plates; what is still open shows the water's tone, lit as the ice there is.
	 */
	if (kind > 15.5 && kind < 16.5 && is_extra < 0.5 && u_ground[11].z > 0.5 && u_terrainParams.w > 0.5) {
		// The first fine sample can lie half a sample outside the mathematical diamond.
		// Formation belongs to the owner, even where the adjoining water is already open.
		float formed = Ground_Field(floor(v_texcoord3.zw + 0.5) + 0.5, 0.0).b;
		BRANCH
		if (formed < 0.996
#ifdef TERRAIN_SHEETS
			&& freezing < 0.0
#endif
			) {
			vec2 fg = (lfrag + u_water[0].yz) * vec2(1.0, 2.0);
			float beside = max(Ground_Field(lpos, 0.0).b - formed, 0.0);
			float needles = clamp(Ice_Voronoi_Edge(fg * 0.06 + vec2(3.7, 8.2)) * 1.6, 0.0, 1.0);
			float late = clamp(0.65 * Wc_Noise(fg * 0.055 + vec2(14.3, 5.9)) + 0.35 * needles, 0.0, 1.0);
			float ahead = formed * 1.34 - 0.17 + beside * 1.1 - late;
			float closed = smoothstep(-0.15, 0.15, ahead);
#ifdef TERRAIN_SHEETS
			closed = max(closed, ice_left);
#endif
			float skin = 0.35 * min(formed * 6.0, 1.0) * smoothstep(-0.45, -0.10, ahead);	// The thin grey skin ahead of the white.
			rgb *= mix(vec3(0.18, 0.225, 0.25), vec3(1.0, 1.0, 1.0), max(closed, skin));
		}
	}
#endif
#ifdef TERRAIN_SHEETS
	// The sheets hold what the 8-bit art is given here from its own pixels; the slow tint, damp, dew, dust and Tiberium's sick tint stay.
	if (u_ground[1].w > 0.5 && sheet_x.y + sheet_x.z > 0.0 && u_terrainParams.w > 0.5 && abs(u_cellLight.w - 4.0) > 0.5) {
		int ci = 1;
#else
	if (u_ground[1].w > 0.5 && ((kind > 1.5 && kind < 17.5) || (shore_slope && lat_px)) && u_terrainParams.w > 0.5 && abs(u_cellLight.w - 4.0) > 0.5) {
		int ci = (shore_slope && lat_px) ? 1 : int(kind - 1.5);
#endif
		vec4 ca = u_gclassA[ci];
		vec4 cb = u_gclassB[ci];
		if (lat_px) {
			ca.x = lat_ca.x;
			ca.w = lat_ca.w;
			cb = lat_cb;
		}
		vec3 lw3 = vec3(0.299, 0.587, 0.114);
		vec2 gfrag = lfrag;
		vec2 gpx = gfrag + u_water[0].yz;
		vec2 gg = vec2(gpx.x, gpx.y * 2.0);
		float gt = u_ground[0].x;
		vec2 gwind = u_ground[0].yz;
		float gstorm = u_ground[0].w;
		bool ice = !shore_slope && kind > 15.5;
		bool field_on = u_ground[11].z > 0.5;
		vec4 gfield = vec4(0.0, 1.0, 1.0, (!shore_slope && kind > 16.5) ? 1.0 : 0.0);
		if (field_on) {
			gfield = Ground_Field(lpos, 0.0);
		}
		float ice_w = ice ? (field_on ? smoothstep(0.5, 1.0, gfield.b) : 1.0) : 0.0;
		float ice_crack = ice ? gfield.a : 0.0;
		float ice_line = 0.0;
		float g_rel = 0.0;
#ifdef TERRAIN_SHEETS
		float plain_fade = sheet_x.y;
		float wet = u_water[14].w * sheet_x.z;
		if (wet > 0.0) {
			float wl = dot(rgb, lw3);
			rgb = max(mix(vec3(wl, wl, wl), rgb, 1.0 + u_grass[3].y * wet), vec3(0.0, 0.0, 0.0)) * (1.0 - u_grass[3].x * wet);
		}
#else
		float plain_fade = (field_on ? smoothstep(0.5, 1.0, gfield.g) : 1.0) * lat_shore_dry;
		// Ice relief follows the bilinear crack share, so a cracked diamond has no edge against whole ice.
		float base_rel_k = (ice ? mix(u_gclassA[14].x, u_gclassA[15].x, ice_crack) : ca.x) * lat_shore_dry;
		float relief_k = hd_own ? (base_rel_k * 0.46 * (ice ? ice_w : plain_fade)) : base_rel_k;
		// The relief's taps, kept for the grass blades: slope toward the light, the pixel against its neighbours, the edge fade.
		float g_slope = 0.0;
		float g_rfade = 0.0;

		// 1. Relief: the art's luminance as height; its slope against a fixed light, never read
		// across the diamond's edge unless lat_moved draws a seamless plain tile (which wraps cleanly).
		if (relief_k > 0.0 && abs(u_cellLight.w - 5.0) > 0.5) {
			float lc = 0.0;
			float nin = 4.0;
			float gx = 0.0;
			float gy = 0.0;
			float lmean = 0.5;
			if (hd_own) {
				// Native 4x HD sub-texel relief taps (0.25 1x units = 1 native 4x HD texel -> crisp micro-relief & zero 1x pixel blocks).
				vec2 hsub_r = (lat_moved ? fsub : own_sub_init) + grass_delta;
				vec3 h_l = hd_unlit;
				vec3 h_r = hd_unlit;
				vec3 h_u = hd_unlit;
				vec3 h_d = hd_unlit;
				Hd_Sample(abase, hsub_r + vec2(-0.25, 0.0), h_l);
				Hd_Sample(abase, hsub_r + vec2(0.25, 0.0), h_r);
				Hd_Sample(abase, hsub_r + vec2(0.0, -0.25), h_u);
				Hd_Sample(abase, hsub_r + vec2(0.0, 0.25), h_d);
				lc = dot(hd_unlit, lw3);
				float ll = dot(h_l, lw3);
				float lr = dot(h_r, lw3);
				float lu = dot(h_u, lw3);
				float ld = dot(h_d, lw3);
				gx = 0.5 * (lr - ll);
				gy = 0.5 * (ld - lu);
				lmean = max(0.2 * (lc + ll + lr + lu + ld), 0.02);
			} else {
				vec2 t0c = Ground_Tap(abase, atexel, slot, g_row0, 0.0, lat_moved);
				lc = t0c.x;
				vec2 tl = Ground_Tap(abase, atexel + vec2(-1.0, 0.0), slot, g_row0, lc, lat_moved);
				vec2 tr = Ground_Tap(abase, atexel + vec2(1.0, 0.0), slot, g_row0, lc, lat_moved);
				vec2 tu = Ground_Tap(abase, atexel + vec2(0.0, -1.0), slot, g_row0, lc, lat_moved);
				vec2 td = Ground_Tap(abase, atexel + vec2(0.0, 1.0), slot, g_row0, lc, lat_moved);
				nin = tl.y + tr.y + tu.y + td.y;
				gx = 0.5 * (tr.x - tl.x);
				gy = 0.5 * (td.x - tu.x);
				lmean = max(0.2 * (lc + tl.x + tr.x + tu.x + td.x), 0.02);
			}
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

#endif

		// 4. Plain ground: large-scale tint, soil bleeding near water and Tiberium.
		float plain = abs(u_cellLight.w - 6.0) < 0.5 ? 0.0 : ca.w * plain_fade;
		if (plain > 0.0) {
			vec2 gcp = lpos * u_field.y;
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
				float mb = texture2DLod(s_waterField, WATER_FIELD_UV(lpos), 0.0).b;
				float damp = (1.0 - smoothstep(u_ground[10].y, u_ground[10].z, (1.0 - mb) * u_ground[12].w)) * plain;
				if (damp > 0.0) {
					float dl = dot(rgb, lw3);
					rgb = max(mix(vec3(dl, dl, dl), rgb, 1.0 + u_ground[10].w * damp), vec3(0.0, 0.0, 0.0)) * (1.0 - u_ground[10].x * damp);
				}
			}
#ifndef TERRAIN_SNOW
			// Dew and dust of the atmosphere options on open ground. Dew: darker and more saturated, like the damp beside
			// water; the grass blades take it in their own wet term (block 2), so it leaves out the pixels block 2 counts as
			// blades and keeps the bare soil between them. Dust: a share toward the dust's colour at the ground's brightness.
			// Both lie on flat ground and slopes only: a cliff face keeps its art, both the part in an extra image that is no
			// slope or ramp (as the context tint below) and the part a tile of no ground class (cliffs, rock) paints into
			// its own diamond, which blended ground otherwise gives its neighbour's plain share.
			bool film_own = (ci > 0) && (u_gclassA[ci].w > 0.0);
			float film_flat = ((is_extra < 0.5 || lat_slope || ramp > 0.5) && film_own) ? plain : 0.0;
			if (u_groundFilm[0].x > 0.0) {
				float fgw = grass_w;
				if (fgw > 0.0 && ca.z > 0.5) {
					float fgl = dot(rgb, lw3);
					fgw *= smoothstep(u_ground[6].x, u_ground[6].y, (rgb.g - max(rgb.r, rgb.b)) / max(fgl, 0.05));
				}
				float dw = u_groundFilm[0].x * film_flat * (1.0 - fgw);
				float dwl = dot(rgb, lw3);
				rgb = max(mix(vec3(dwl, dwl, dwl), rgb, 1.0 + u_groundFilm[0].z * dw), vec3(0.0, 0.0, 0.0)) * (1.0 - u_groundFilm[0].y * dw);
			}
			if (u_groundFilm[0].w > 0.0) {
				float fl = dot(rgb, lw3);
				rgb = mix(rgb, u_groundFilm[1].rgb * fl, u_groundFilm[0].w * u_groundFilm[1].w * film_flat);
			}
#endif
			if (tibf > 0.0) {
				float sk = tibf * plain;
				float sl = dot(rgb, lw3);
				rgb = mix(rgb, vec3(sl, sl, sl) * u_ground[12].xyz, u_ground[11].x * sk) * (1.0 - u_ground[11].y * sk);
			}
		}
#ifdef TERRAIN_SNOW
		// Accumulated snow dusting on flat/sloped open snow-theater ground (including GROUND_ROCK ci==9 dark rock/grey patches,
		// excluding ci==0 cliff base diamonds, extra-image cliff faces, ice sheets, roads, pavement, and bridge heads).
		bool snow_own = (ci > 0 && ci < 14) && (u_gclassA[ci].w > 0.0 || ci == 9);
		if (u_groundFilm[0].w > 0.0 && snow_own && (is_extra < 0.5 || lat_slope || ramp > 0.5)) {
			float open_share = 1.0;
			if (field_on) {
				float rock_grey = 0.0;
				if (u_latBlend[0].x > 0.5) {
					vec4 lw_cov = texture2DLod(s_latWide, clamp(lpos.xy, vec2(0.5, 0.5), u_field.zz) * u_field.y * vec2(1.0, 1.0 / 3.0), 0.0);
					rock_grey = lw_cov.r + lw_cov.b;
				} else if (ci == 9) {
					rock_grey = 1.0;
				}
				open_share = smoothstep(0.35, 0.85, clamp(gfield.g + rock_grey, 0.0, 1.0)) * (1.0 - smoothstep(0.25, 0.75, gfield.b));
			}
			float snow_flat = open_share * lat_shore_dry;
			float ill_lum = dot(snow_lit, lw3);
			if (snow_flat > 0.001 && ill_lum > 0.01) {
				float sl = dot(rgb, lw3);
				float est_albedo = clamp(sl / ill_lum, 0.0, 1.2);
				float dark_mask = 1.0 - smoothstep(0.50, 0.80, est_albedo);
				if (dark_mask > 0.001) {
					float sn_noise = 0.45 + 0.55 * (0.65 * Wc_Noise(gg * 0.022) + 0.35 * Wc_Noise(gg * 0.061 + vec2(5.3, 2.7)));
					float sw = clamp(u_groundFilm[0].w * u_groundFilm[1].w * snow_flat * sn_noise * dark_mask, 0.0, 0.62);
					vec3 snow_col = min(u_groundFilm[1].rgb * snow_lit * (0.65 + 0.35 * clamp(est_albedo * 2.0, 0.0, 1.0)), vec3(1.0, 1.0, 1.0));
					rgb = mix(rgb, snow_col, sw);
				}
			}
		}
#endif

#ifndef TERRAIN_SHEETS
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
				// Clumps: tufts fixed to the ground. Each leans out from its centre with a slant of its own and the wind's push
				// (in step across the clump, a little out of step with its neighbours); its side toward the light is lit, the
				// gaps between tufts are darker, some tufts are drier, and a low sun rims the tufts that lean away from it.
				if (u_grass[4].x > 0.5) {
					vec4 cl = Grass_Clump(gg, u_grass[4].x);
					float crv = Grass_Band(grass_ph + (cl.w - 0.5) * u_grass[5].z) * grass_env;
					float push = u_grass[4].w * (0.45 + 0.55 * crv) * (1.0 + u_grass[5].w * gstorm);
					vec2 lean = Grass_Lean(cl, gwind, push, u_grass[4].y, u_grass[4].z);
					vec2 gl2 = u_ground[2].zw;
					float crad = length(cl.xy);
					float dome = 1.0 - smoothstep(0.35, 0.75, crad);
					float tuft = dot(cl.xy, gl2) * 2.0 * dome + dot(lean, gl2);
					float gap = 1.0 - smoothstep(0.0, 0.22, cl.z);
					float cshade = clamp(tuft * u_grass[5].x, -u_grass[5].x, u_grass[5].x) - u_grass[5].y * gap;
					rgb *= 1.0 + cshade * gw * mix(1.0, 0.5, u_ground[1].x);
					float wilt = field_on ? u_grass[6].z * smoothstep(0.15, 0.9, gfield.r) : 0.0;
					float dry = Grass_Dry(cl, u_grass[6].x, wilt) * u_grass[6].y * gw;
					rgb *= vec3(1.0 + 0.55 * dry, 1.0 + 0.12 * dry, 1.0 - dry);
					float low = clamp(u_waterSky[2].z, 0.0, 1.0) * (1.0 - u_ground[1].x);
					if (low > 0.0 && u_grass[6].w > 0.0) {
						float away = clamp(-dot(cl.xy / max(crad, 0.001), gl2), 0.0, 1.0);
						float rim = smoothstep(0.22, 0.45, crad) * away * low * u_grass[6].w * gw;
						rgb *= 1.0 + rim * vec3(1.0, 0.78, 0.40);
					}
				}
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
			if ((ci == 10 || ci == 11) && u_ground[13].w > 0.0) {
				rgb = Crystal_Night(rgb, slot, pal_idx, gg, gt);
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
		// 6. Ground variation by class: the detail layer and the scatter decals (also on upper ramp halves).
		if (u_gvar[0].x > 0.5 && (is_extra < 0.5 || lat_slope || ramp > 0.5) && abs(u_cellLight.w - 7.0) > 0.5) {
			vec4 gva = u_gvarA[ci];
			vec2 vp = mpos + u_gvar[1].xy;
			// Detail layer read stochastically: no repeat period, not aligned to tiles.
			if (u_gvar[1].w > 0.5 && gva.w > 0.0) {
				vec4 gdw = u_gvarB[ci];
				vec4 gdt = Ground_Detail(vp * u_gvar[1].z);
				float gds = clamp(dot(gdt, gdw) / max(length(gdw), 0.001), -2.5, 2.5);
				rgb *= 1.0 + gds * gva.w * 0.5 * lat_shore_dry;
			}
			// Micro scatter: sparse hashed decals, a few per several cells, faded near roads, pavement, cliffs,
			// structures and other ground.
			vec4 gvc = u_gvarC[ci];
			int skind = int(gvc.y + 0.5);
			if (skind == 1 && u_gvar[3].y > 0.5) {
				skind = 4;
			}
			if (!hd_own && gvc.x > 0.0 && skind > 0) {
				vec2 sp = vp * u_gvar[2].x;
				vec2 sid = floor(sp);
				vec4 sh = vec4(Wc_Hash(sid + vec2(3.3, 8.9)), Wc_Hash(sid + vec2(61.7, 12.1)), Wc_Hash(sid + vec2(29.9, 77.3)), Wc_Hash(sid + vec2(5.1, 41.7)));
				float sgate = Wc_Hash(sid + vec2(97.1, 23.9));
				float sfade = lat_shore_dry;
				if (field_on) {
					sfade *= smoothstep(u_gvar[2].y, u_gvar[2].z, gfield.g) * (1.0 - smoothstep(0.3, 0.8, gfield.r));
				}
				if (u_matGround[0].w > 0.5) {
					vec4 sao4 = texture2DLod(s_aoField, lpos * u_field.y, 0.0);
					float sao = (u_matGround[0].w > 1.5) ? sao4.g : sao4.r;
					sfade *= 1.0 - smoothstep(0.0, u_gvar[2].w, sao);
				}
				if (sgate < gvc.x) {
					rgb *= mix(1.0, Scatter_Decal(skind, sp - sid, sh, u_gvar[3].x), sfade);
				}
			}
		}
		// Context tint on plain ground: wear beside roads and pavement (the plain share field falls toward any
		// other ground; water is left to the dampness above), and a damp, darker look at a cliff's foot.
		// Disabled on HD-owned ground tiles whose cliff/road aprons already bake 3D contact shading and match CLEAR at the diamond rim.
		if (!hd_own && u_gvar[0].x > 0.5 && (is_extra < 0.5 || lat_slope || ramp > 0.5) && ca.w > 0.0 && abs(u_cellLight.w - 7.0) > 0.5) {
			vec2 cvp = mpos + u_gvar[1].xy;
			float irreg = 0.35 + 1.3 * Wc_Noise(cvp * 1.9 + vec2(14.1, 6.3));
			if (field_on && u_gvar[4].x > 0.0) {
				float wear = clamp((1.0 - gfield.g) * 2.0, 0.0, 1.0) * clamp(irreg, 0.0, 1.0) * lat_shore_dry;
				if (u_ground[11].w > 0.5) {
					wear *= 1.0 - smoothstep(0.5, 0.8, texture2DLod(s_waterField, WATER_FIELD_UV(lpos), 0.0).b);
				}
				float wl = dot(rgb, lw3);
				rgb = mix(rgb, vec3(wl, wl, wl), u_gvar[4].y * wear) * (1.0 - u_gvar[4].x * wear);
			}
			bool foot_on = u_gvar[4].z > 0.0 && u_gvar[3].y < 0.5;
#ifdef TERRAIN_SNOW
			// On Snow, the cliff overhang (is_extra > 0.5) is bright white snow meeting the plateau across a 2:1 diamond
			// seam; darkening only the plateau edge (is_extra < 0.5) creates bright /\ /\ sawtooth crest triangles.
			bool lip_on = false;
#else
			bool lip_on = is_extra < 0.5 && ramp < 0.5 && !lat_slope && !water;
#endif
			if (u_cellLight.x > 0.5 && (foot_on || lip_on)) {
				vec2 fq = lpos - 0.5;
				vec2 fi = floor(fq);
				vec2 ff = fq - fi;
				float own_h = floor(texture2DLod(s_cellHeight, CELL_H_UV((floor(v_texcoord3.zw + 0.5) + 0.5) * u_cellLight.z), 0.0).r * 255.0 + 0.5);
				vec4 hn = vec4(
					texture2DLod(s_cellHeight, CELL_H_UV((fi + 0.5) * u_cellLight.z), 0.0).r,
					texture2DLod(s_cellHeight, CELL_H_UV((fi + vec2(1.5, 0.5)) * u_cellLight.z), 0.0).r,
					texture2DLod(s_cellHeight, CELL_H_UV((fi + vec2(0.5, 1.5)) * u_cellLight.z), 0.0).r,
					texture2DLod(s_cellHeight, CELL_H_UV((fi + 1.5) * u_cellLight.z), 0.0).r) * 255.0;
				if (foot_on) {
					vec4 up = step(own_h + 1.5, hn) * step(hn, vec4(254.5, 254.5, 254.5, 254.5));
					float foot = dot(up, vec4((1.0 - ff.x) * (1.0 - ff.y), ff.x * (1.0 - ff.y), (1.0 - ff.x) * ff.y, ff.x * ff.y));
					foot = smoothstep(0.0, u_gvar[5].x, foot) * clamp(irreg, 0.6, 1.0);
					float fl = dot(rgb, lw3);
					rgb = max(mix(vec3(fl, fl, fl), rgb, 1.0 + u_gvar[4].w * foot), vec3(0.0, 0.0, 0.0)) * (1.0 - u_gvar[4].z * foot);
				}
				if (lip_on && own_h < 254.5) {
					vec4 drop = step(hn + 1.5, vec4(own_h, own_h, own_h, own_h)) * step(vec4(0.0, 0.0, 0.0, 0.0), hn);
					float lip = dot(drop, vec4((1.0 - ff.x) * (1.0 - ff.y), ff.x * (1.0 - ff.y), (1.0 - ff.x) * ff.y, ff.x * ff.y));
					lip = smoothstep(0.04, 0.46, lip) * (0.45 + 0.55 * irreg);
					float l0 = dot(rgb, lw3);
					rgb = mix(rgb, vec3(l0, l0, l0), 0.10 * lip) * (1.0 - 0.085 * lip);
				}
			}
		}
#endif
		// 5. Ice: glacial subsurface tint, water seepage below, drifting sheen, and high-contrast fractures on cracked ice.
		// Runs for both atlas and terrain-sheet paths; scaled by ice_w so nothing ends abruptly at a diamond edge.
		if (ice_w > 0.0) {
			float il = dot(rgb, lw3);
			float crack_vis = smoothstep(0.08, 0.72, ice_crack);
			float thick = Wc_Noise(gg * u_ice[1].y + vec2(7.3, 2.9));
			float tint = clamp(u_ice[1].x * thick * mix(1.0, u_ice[2].z, crack_vis) * ice_w, 0.0, 0.85);
			rgb = mix(rgb, rgb * vec3(0.80, 0.93, 1.08), tint);
			float rn = Wc_Noise(gg * u_ice[1].w + vec2(gt * u_ice[0].z * 0.65, -gt * u_ice[0].z * 0.40));
			float ramp = u_ice[1].z * mix(1.0, u_ice[2].w, crack_vis) * (rn * 2.0 - 0.35);
			rgb = mix(rgb, rgb * vec3(0.56, 0.76, 0.92), clamp(ramp, 0.0, 0.55) * ice_w);
			float vis = smoothstep(u_ground[8].z, u_ground[8].w, il);
			float ph = dot(gg, gwind) * u_ice[0].y - gt * u_ice[0].z * 14.0
				+ (Wc_Noise(gg * 0.004 + vec2(11.7, 3.1)) - 0.5) * 6.0;
			float band = pow(max(0.5 + 0.5 * sin(ph), 0.0), 6.0);
			rgb += vec3(0.85, 0.95, 1.0) * (il * u_ice[0].x * (1.0 + u_ice[0].w * gstorm) * band * vis * ice_w);
			if (crack_vis > 0.001) {
				rgb = mix(rgb, rgb * vec3(0.64, 0.76, 0.84), 0.36 * crack_vis * ice_w);
				float art_crevice = clamp(-g_rel * 4.2, 0.0, 1.0) * ice_line;
				vec2 ice_warp = (vec2(Wc_Noise(gg * 0.032 + vec2(3.1, 7.4)), Wc_Noise(gg * 0.032 + vec2(11.7, 2.9))) - 0.5) * 0.45;
				float ve1 = Ice_Voronoi_Edge(gg * 0.045 + ice_warp);
				vec2 gg_r = vec2(gg.x * 0.80 - gg.y * 0.60, gg.x * 0.60 + gg.y * 0.80);
				float ve2 = Ice_Voronoi_Edge(gg_r * 0.095 - ice_warp * 0.7 + vec2(19.3, 4.7));
				float c_pri = 1.0 - smoothstep(0.012, 0.070, ve1);
				float c_sec = 1.0 - smoothstep(0.008, 0.052, ve2);
				float proc_crack = max(c_pri, c_sec * 0.76);
				float fissure = clamp(art_crevice * 1.20 + proc_crack * 0.94, 0.0, 1.0) * crack_vis * ice_w;
				rgb = mix(rgb, rgb * vec3(0.08, 0.20, 0.27), fissure * 0.92);
				float hp = Wc_Noise(gg * 0.006 + vec2(2.3, 8.1));
				float tw = 0.65 + 0.35 * sin(gt * 0.003 + hp * 6.2831853);
				float edge_rim = smoothstep(0.032, 0.088, ve1) * (1.0 - smoothstep(0.088, 0.165, ve1))
					+ 0.55 * smoothstep(0.022, 0.068, ve2) * (1.0 - smoothstep(0.068, 0.135, ve2));
				float rim = clamp(ice_line * (0.50 + 0.45 * smoothstep(0.0, 0.16, g_rel)) + edge_rim * 0.65 + proc_crack * 0.20, 0.0, 1.0);
				rgb += vec3(0.88, 0.96, 1.0) * (il * u_ice[2].x * rim * tw * vis * crack_vis * ice_w);
			}
			float ridge_w = u_ice[2].y * (1.0 - crack_vis) * ice_w;
			if (ridge_w > 0.001) {
				float ridge_e = Ice_Voronoi_Edge(gg * 0.038 + vec2(5.2, 1.3));
				rgb *= 1.0 - ridge_w * (1.0 - smoothstep(0.015, 0.068, ridge_e));
			}
		}
		rgb = clamp(rgb, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
#ifdef TERRAIN_SNOW
		if (u_water[7].w > 0.5) {
			rgb = Snow_Soft_Clip(rgb);
		}
#endif
	}

	// Pavement and paved roads, dry (kind 36) or wet (32): the art's relief as the ground's (section 1 above) goes to the
	// G-buffer normal only, so lamps, headlights and tower beams rake over slabs and cracks; the colour stays as painted.
	// Retain subtle concrete slab/joint normal relief when hd_own is true (e.g. buildable GAPAVE) instead of zeroing it.
	if (u_matGround[1].z > 0.0 && u_matGround[0].x > 0.5 && u_terrainParams.w > 0.5 && is_extra < 0.5
		&& (abs(kind - 36.0) < 0.5 || abs(kind - 32.0) < 0.5) && abs(u_cellLight.w - 5.0) > 0.5) {
		if (!hd_own) {
			vec2 p0 = Ground_Tap(abase, atexel, slot, g_row0, 0.0, false);
			vec2 pl = Ground_Tap(abase, atexel + vec2(-1.0, 0.0), slot, g_row0, p0.x, false);
			vec2 pr = Ground_Tap(abase, atexel + vec2(1.0, 0.0), slot, g_row0, p0.x, false);
			vec2 pu = Ground_Tap(abase, atexel + vec2(0.0, -1.0), slot, g_row0, p0.x, false);
			vec2 pd = Ground_Tap(abase, atexel + vec2(0.0, 1.0), slot, g_row0, p0.x, false);
			float pgx = 0.5 * (pr.x - pl.x);
			float pgy = 0.5 * (pd.x - pu.x);
			float pmean = max(0.2 * (p0.x + pl.x + pr.x + pu.x + pd.x), 0.02);
			float pfade = clamp((pl.y + pr.y + pu.y + pd.y - 2.0) * 0.5, 0.0, 1.0) * (1.0 - smoothstep(0.22, 0.5, length(vec2(pgx, pgy)) / pmean));
			relief_g = clamp(vec2(pgx, pgy * u_ground[3].x) / pmean, vec2(-1.0, -1.0), vec2(1.0, 1.0)) * (pfade * u_matGround[1].z);
		} else {
			vec3 plw = vec3(0.299, 0.587, 0.114);
			vec2 pmax = max(v_texcoord4.xy - 0.5, vec2(0.5, 0.5));
			float pl0 = dot(hd_unlit, plw);
			float pll = pl0;
			float plr = pl0;
			float plu = pl0;
			float pld = pl0;
			float pw = 1.0;
#ifdef TERRAIN_SHEETS
			if (sheet_hd && sheet_own.a > 0.05) {
				pl0 = dot(sheet_own.rgb, plw);
				vec4 sl = Sheet_Tile_Texel(v_texcoord0.zw, clamp(v_texcoord0.xy + vec2(-0.5, 0.0), vec2(0.5, 0.5), pmax));
				vec4 sr = Sheet_Tile_Texel(v_texcoord0.zw, clamp(v_texcoord0.xy + vec2(0.5, 0.0), vec2(0.5, 0.5), pmax));
				vec4 su = Sheet_Tile_Texel(v_texcoord0.zw, clamp(v_texcoord0.xy + vec2(0.0, -0.5), vec2(0.5, 0.5), pmax));
				vec4 sd = Sheet_Tile_Texel(v_texcoord0.zw, clamp(v_texcoord0.xy + vec2(0.0, 0.5), vec2(0.5, 0.5), pmax));
				pll = (sl.a > 0.25) ? dot(sl.rgb, plw) : pl0;
				plr = (sr.a > 0.25) ? dot(sr.rgb, plw) : pl0;
				plu = (su.a > 0.25) ? dot(su.rgb, plw) : pl0;
				pld = (sd.a > 0.25) ? dot(sd.rgb, plw) : pl0;
				pw = sheet_own.a;
			} else {
				pw = 0.0;
			}
#else
			vec3 hl = hd_unlit;
			vec3 hr = hd_unlit;
			vec3 hu = hd_unlit;
			vec3 hd = hd_unlit;
			Hd_Sample(abase, clamp(own_sub_init + vec2(-0.5, 0.0), vec2(0.5, 0.5), pmax), hl);
			Hd_Sample(abase, clamp(own_sub_init + vec2(0.5, 0.0), vec2(0.5, 0.5), pmax), hr);
			Hd_Sample(abase, clamp(own_sub_init + vec2(0.0, -0.5), vec2(0.5, 0.5), pmax), hu);
			Hd_Sample(abase, clamp(own_sub_init + vec2(0.0, 0.5), vec2(0.5, 0.5), pmax), hd);
			pll = dot(hl, plw);
			plr = dot(hr, plw);
			plu = dot(hu, plw);
			pld = dot(hd, plw);
#endif
			if (pw > 0.01) {
				float pgx = 0.5 * (plr - pll);
				float pgy = 0.5 * (pld - plu);
				float pmean = max(0.2 * (pl0 + pll + plr + plu + pld), 0.02);
				float pfade = 1.0 - smoothstep(0.28, 0.65, length(vec2(pgx, pgy)) / pmean);
				relief_g = clamp(vec2(pgx, pgy * u_ground[3].x) / pmean, vec2(-1.0, -1.0), vec2(1.0, 1.0)) * (pfade * pw * 0.55 * u_matGround[1].z);
			}
		}
	}

	// The macro drift (ground variation): a slow drift of brightness, saturation and hue fixed to the map, read from the
	// ground field between cell centres on every tile that is not water (cliffs, slopes, shores, roads and their extra
	// images too), so it never ends at a cell's edge. Multiplies the lit colour, so shroud and fog darkness stay.
	if (u_gvar[0].x > 0.5 && u_gvar[3].w > 0.0 && u_ground[1].w > 0.5 && u_terrainParams.w > 0.5 && (!water || shorew)
		&& abs(u_cellLight.w - 4.0) > 0.5 && abs(u_cellLight.w - 7.0) > 0.5) {
		vec3 mva = (Ground_Field(lpos, 1.0).rgb * 255.0 - 128.0) * (u_gvar[3].w * (1.0 / 127.0));
#ifndef TERRAIN_NO_WATER
		if (shorew) {
			// A shore tile's water takes none of it, as the water tiles beside it take none.
#ifdef TERRAIN_SHEETS
			mva *= 1.0 - sheet_ws;
#elif defined(TERRAIN_SNOW)
			mva *= 1.0 - ((u_water[7].w > 0.5) ? Snow_Water_At(slot, pal_idx)
				: smoothstep(u_waterFlow[2].z, u_waterFlow[2].w, (rgb.b - rgb.r) / max(rgb.r + rgb.g + rgb.b, 0.02)));
#else
			mva *= 1.0 - smoothstep(u_waterFlow[2].z, u_waterFlow[2].w, (rgb.b - rgb.r) / max(rgb.r + rgb.g + rgb.b, 0.02));
#endif
		}
#endif
		rgb *= 1.0 + mva.x;
		float mvl = dot(rgb, vec3(0.299, 0.587, 0.114));
		rgb = max(mix(vec3(mvl, mvl, mvl), rgb, 1.0 + mva.y), vec3(0.0, 0.0, 0.0));
		vec3 mhk = vec3(0.57735, 0.57735, 0.57735);
		rgb = rgb * cos(mva.z) + cross(mhk, rgb) * sin(mva.z) + mhk * (dot(mhk, rgb) * (1.0 - cos(mva.z)));
		rgb = clamp(rgb, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
#ifdef TERRAIN_SNOW
		if (u_water[7].w > 0.5) {
			rgb = Snow_Soft_Clip(rgb);
		}
#endif
	}

#ifndef TERRAIN_SHEETS
	// Crystal cliff (diamond and cliff face): its green crystal goo glows at night as the crystal ground beside it does.
	if (u_ground[1].w > 0.5 && kind > 33.5 && kind < 34.5 && u_terrainParams.w > 0.5 && u_ground[13].w > 0.0) {
		vec2 cfrag = lfrag;
		vec2 cpx = cfrag + u_water[0].yz;
		rgb = Crystal_Night(rgb, slot, pal_idx, vec2(cpx.x, cpx.y * 2.0), u_ground[0].x);
	}
#endif

	/*
	 * Ambient darkening in tight places (docs/gpu_material_maps.md 5a): the cell field, bilinear,
	 * on ground diamonds that are not water, before the wet pavement sheen. It multiplies the
	 * map's own lit colour (the ambient term); GPU lights are added later by the light pass.
	 */
	float ao_dark = 0.0;
	if (u_matGround[0].w > 0.5 && (!water || shorew) && is_extra < 0.5 && !(u_edgeFade.y > 4.5 && u_edgeFade.y < 5.5)) {
		float ao = texture2DLod(s_aoField, GROUND_AT * u_field.y, 0.0).r;
		// Contact field: a cliff's top edge takes none (the filter would bring the foot's value across the border).
		if (u_matGround[0].w > 1.5) {
			float own_kind = texture2DLod(s_aoField, (floor(GROUND_AT * 4.0) + 0.5) * (u_field.y * 0.25), 0.0).b;
			ao = (own_kind > 0.2 && own_kind < 0.5) ? 0.0 : ao;
		}
		ao_dark = u_matGround[1].x * smoothstep(0.0, u_matGround[1].y, ao) * shore_dry;
	}

	// Smooth directional sun/sky slope shading (multiplicative so shroud stays black).
	if (u_softTerrain.x > 0.5 && u_softTerrain.y > 0.0 && u_softTerrain.w > 0.0 && u_terrainParams.w > 0.5
		&& is_extra < 0.5 && (!water || shorew) && owner_inside > 0.5) {
		vec2 sg = Soft_Grad_Map(is_mesh ? v_texcoord3.xy : GROUND_AT);
		vec2 sdir = u_sunShadow[0].yz;
		float s_dot = clamp(-dot(sg, sdir), -1.5, 1.5);
		float s_eff = s_dot;
		if (ramp > 0.5) {
			// Ramp cells already carry 100% of their stock high-contrast art / lat_k;
			// apply only a subtle curvature residual at the lip so contrast is never washed out.
			vec4 frc = u_ramp[int(clamp(ramp, 0.0, 20.0))];
			vec2 ff = is_mesh ? fract(v_texcoord3.xy) : GROUND_IN_CELL;
			vec2 fg = vec2(mix(frc.y - frc.x, frc.z - frc.w, ff.y), mix(frc.w - frc.x, frc.z - frc.y, ff.x));
			float f_dot = clamp(-dot(fg, sdir), -1.5, 1.5);
			s_eff = 0.28 * (s_dot - f_dot);
		}
		float day_w = mix(1.0, 0.25, clamp(u_ground[1].x, 0.0, 1.0));
		float term = s_eff * u_softTerrain.y * day_w * shore_dry;
		vec3 sun_tint = mix(vec3(1.04, 1.01, 0.94), vec3(1.01, 1.01, 1.00), u_sunPage.z);
		vec3 sky_tint = mix(vec3(0.92, 0.96, 1.08), vec3(0.86, 0.94, 1.08), u_sunPage.z);
		vec3 mod_col = (term >= 0.0) ? (vec3(1.0, 1.0, 1.0) + sun_tint * term) : (vec3(1.0, 1.0, 1.0) + (vec3(2.0, 2.0, 2.0) - sky_tint) * term);
		rgb = clamp(rgb * mod_col, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	}

	/*
	 * Sun shadow of cliffs and ridges, cast from the ground heights at the hour's darkness and length (the stock cliff
	 * shadow shapes are not drawn while it is on). A diamond's pixel lies at its map position on its cell's ground (the
	 * ramp's corner heights included). The face of an HD cliff and its cap share Sun_Cliff_Point. Other raised art lies
	 * where its depth byte puts it: ground row = 32767 - depth, height = the rows it is drawn above that row. The extra
	 * image of a bridge head (kind 35, gputerrain.h BRIDGE_PIECE_CODE) is no cliff face. Water takes the shadow on its
	 * base colour, before its layers.
	 * Cells outside the playable map have no heights (the field reads them as a pit), so their tiles keep the art's own
	 * light. EdgeDebug 9 (bench) leaves them in, 4 switches the shadow off, 7 paints the cover alone.
	 */
	// Falling water on a water piece's upright image: its weight (Fall_Water), from the unlit table row, so true colour only.
	float fall_w = 0.0;
#ifndef TERRAIN_NO_WATER
	if (wpiece > 0.5 && is_extra > 0.5 && u_terrainParams.w > 0.5 && (sun_on || face_on)) {
#ifdef TERRAIN_SNOW
		float fmask = (u_sunPage.z > 0.5 && Fall_Mask_Code(texel, v_texcoord0.zw, v_texcoord4.xy) < 254.5) ? 1.0 : 0.0;
		fall_w = Fall_Water(texel, v_texcoord0.zw, v_texcoord4.xy, slot, u_sunPage.z, 0.0, fmask);
#else
		fall_w = Fall_Water(texel, v_texcoord0.zw, v_texcoord4.xy, slot, 0.0, 0.0, 0.0);
#endif
	}
#endif
	float sun_shade_ao = 0.0;
	if (sun_on) {
		float cover = 0.0;
		float shade = 0.0;
		float held = 0.0;		// The share of the ground's colour a shadow in the tile's own picture takes already.
		if (is_extra > 0.5 || sun_cliff) {
			if (peak_strip) {
				cover = 0.0;
				shade = 0.0;
			} else {
				// A face's own shade eases where the art is painted dark (sunshadow.h Turn_Weight): its crevices hold their painted shade already.
				// Falling water (fall_w) takes no turned/self-step darkening and only other cliffs' cast shadows lighter and softer (sunshadow.h Fall_Cover).
				vec2 fc = vec2(0.0, 0.0);
#ifndef TERRAIN_NO_WATER
				if (fall_w > 0.0) {
					float fall_clear = smoothstep(0.02, 0.15, fall_w);
					if (fall_clear < 1.0) {
						fc = Sun_Face_Cover(face_p, face_z, face_piece, face_n, face_low, face_high, face_up);
					}
					float fall_cast = Sun_Fall_Cast(face_p, face_z, face_n, face_low, face_high, face_up);
					fc.x = mix(fc.x, fall_cast, fall_clear) * mix(1.0, 0.55, fall_w);
					fc.y *= 1.0 - fall_clear;
				} else
#endif
				{
					fc = Sun_Face_Cover(face_p, face_z, face_piece, face_n, face_low, face_high, face_up);
				}
#ifdef TERRAIN_SHEETS
				if (sun_cliff) {
					// The rock already carries contact shading. Soften the part of the cast that falls
					// on the wall itself, keeping its direction and the shadow thrown on the ground.
					float wall = smoothstep(46.0, 170.0, face_high - face_low);
					float facing = smoothstep(-0.42, 0.64, -dot(face_n, u_sunShadow[0].yz));
					fc.x = mix(fc.x, 0.34 * fc.x + 0.22 * facing * face_up, wall);
					fc.y *= 0.78;
				}
#endif
				cover = max(fc.x, fc.y);
				float lum = dot(rgb, vec3(0.299, 0.587, 0.114));
				shade = max(fc.x, fc.y * (0.35 + 0.65 * smoothstep(0.06, 0.35, lum)));
			}
		}
		if (is_extra < 0.5 && cliff_weight < 1.0) {
			float cliff_cover = cover;
			float cliff_shade = shade;
			vec4 rc = u_ramp[int(clamp(ramp, 0.0, 20.0))];
			vec2 rf = GROUND_IN_CELL;
			float rise = mix(mix(rc.x, rc.y, rf.x), mix(rc.w, rc.z, rf.x), rf.y);
			float gz = is_mesh ? (mesh_h * 104.0) : ((lift_levels + rise) * 104.0);
			// Sun_Ground_Cover, with the slope kept for the water below.
			vec4 here = Sun_Here(GROUND_AT);
			float hit_d = 0.0;
			float slope = Sun_Horizon_Slope_Hit(GROUND_AT, gz, here, hit_d);
			float deck = Sun_Deck_Cover(GROUND_AT, gz, here.y);
			cover = max(Sun_Cast_Occlusion(GROUND_AT, slope, hit_d), deck);
#ifndef TERRAIN_NO_WATER
			// The churned pool at a fall's foot, and the water and foam painted on a water piece's diamond, take shadows as the falls do:
			// lighter, with a wider edge. The art is looked at only where the widest edge reaches; in the snow theatre only through the
			// piece's hand-made mask (watermask.h; by colour its snow and ice pass for foam pixel by pixel), and without one the churn
			// and the shore's blue count alone. The art's share fades in from an open end of the piece's run along its wall
			// (FALL_END_CELLS 0.5), where the next cell takes the full shadow.
			float pool = water ? wchurn : 0.0;
			if (wpiece > 0.5 && u_terrainParams.w > 0.5 && max(Sun_Occlusion_Wide(slope, 2.5), deck) > 0.0) {
#ifdef TERRAIN_SNOW
				float dmask = (u_sunPage.z > 0.5 && Fall_Mask_Code(texel, v_texcoord0.zw, vec2(48.0, 24.0)) < 254.5) ? 1.0 : 0.0;
				float wart = (u_sunPage.z < 0.5 || dmask > 0.5) ? Fall_Water(texel, v_texcoord0.zw, vec2(48.0, 24.0), slot, 0.0, 1.0, dmask) : 0.0;
#else
				float dmask = 0.0;
				float wart = Fall_Water(texel, v_texcoord0.zw, vec2(48.0, 24.0), slot, 0.0, 1.0, 0.0);
#endif
				if (shorew && dmask < 0.5) {
					wart = max(wart, smoothstep(u_waterFlow[2].z, u_waterFlow[2].w, (rgb.b - rgb.r) / max(rgb.r + rgb.g + rgb.b, 0.02)));
				}
				vec2 wcf = v_texcoord3.xy - v_texcoord3.zw;
				bool wy = mod(wends, 2.0) > 0.5;
				pool = max(pool, wart * Fall_End_Fade(wy ? 1.0 - wcf.y : wcf.x, wy ? wcf.y : 1.0 - wcf.x, wends, 0.5));
			}
			if (pool > 0.0) {
				float p_graze = (slope * u_sunShadow[1].x > 1.0 - 2.5 * u_sunShadow[2].w) ? Sun_Graze_Factor(v_texcoord3.xy, slope, hit_d) : 1.0;
				cover = max(Sun_Occlusion_Wide(slope, mix(1.0, 2.5, pool)) * p_graze, deck) * (1.0 - 0.45 * pool);
			}
#endif
			shade = cover;
			cover = mix(cover, cliff_cover, cliff_weight);
			shade = mix(shade, cliff_shade, cliff_weight);
#ifdef TERRAIN_SHEETS
			// A mountain's block holds the shadow of its rock on the ground, black over it and fading out towards the block's edge: the darker of the two counts, not both.
			if (mountain) {
				float solid = max(max(sheet_own.r, sheet_own.g), sheet_own.b) / max(sheet_own.a, 0.004);
				held = min(sheet_own.a, 0.9) * (1.0 - smoothstep(0.04, 0.12, solid));
			}
			// The same goes for the painted shade on the water below a deck, which is laid over the water further down, but not for its foam and piles.
			held = max(held, sheet_on_dark);
#endif
		}
		sun_shade_ao = clamp(shade, 0.0, 1.0);
		if (u_edgeFade.y > 6.5 && u_edgeFade.y < 7.5) {
			rgb = vec3(1.0 - cover, 1.0 - cover, 1.0 - cover);
		} else {
			// Snow theatre (u_sunPage.z): the shadow keeps the sky's blue (sunshadow.h SNOW_SHADE_R/G/B).
#ifdef TERRAIN_SNOW
			vec3 share = mix(vec3(1.0, 1.0, 1.0), vec3(1.06, 1.0, 0.84), u_sunPage.z);
			rgb *= min(clamp(vec3(1.0, 1.0, 1.0) - share * (u_sunShadow[1].z * shade), 0.35, 1.0) / max(1.0 - held, 0.01), vec3(1.0, 1.0, 1.0));
#ifdef TERRAIN_SHEETS
			sheet_on.rgb *= clamp(vec3(1.0, 1.0, 1.0) - share * (u_sunShadow[1].z * shade), 0.35, 1.0);
#endif
#else
			rgb *= min(clamp(1.0 - u_sunShadow[1].z * shade, 0.35, 1.0) / (1.0 - held), 1.0);
#ifdef TERRAIN_SHEETS
			sheet_on.rgb *= clamp(1.0 - u_sunShadow[1].z * shade, 0.35, 1.0);
#endif
#endif
		}
	}
	if (ao_dark > 0.0 && u_matGround[0].w > 1.5 && !(sun_on && u_edgeFade.y > 6.5 && u_edgeFade.y < 7.5)) {
		// Contact darkening: only what the sun shadow already there leaves (the darker of the two, not both).
		float sun_dark = sun_on ? clamp(u_sunShadow[1].z * sun_shade_ao, 0.0, 0.65) : 0.0;
#ifdef TERRAIN_SNOW
		float snow_ao = mix(1.0, 0.55, u_sunPage.z);
		vec3 ao_tint = mix(vec3(1.0, 1.0, 1.0), vec3(1.06, 1.0, 0.84), u_sunPage.z);
		rgb *= clamp(vec3(1.0, 1.0, 1.0) - ao_tint * max(ao_dark * snow_ao - sun_dark, 0.0), 0.35, 1.0);
#else
		rgb *= 1.0 - max(ao_dark - sun_dark, 0.0);
#endif
	} else if (ao_dark > 0.0 && !(sun_on && u_edgeFade.y > 6.5 && u_edgeFade.y < 7.5)) {
#ifdef TERRAIN_SNOW
		float snow_ao = mix(1.0, mix(0.65, 0.0, sun_shade_ao), u_sunPage.z);
		vec3 ao_tint = mix(vec3(1.0, 1.0, 1.0), vec3(1.06, 1.0, 0.84), u_sunPage.z);
		rgb *= clamp(vec3(1.0, 1.0, 1.0) - ao_tint * (ao_dark * snow_ao), 0.35, 1.0);
#else
		rgb *= 1.0 - ao_dark;
#endif
	}

	// Grounded 3D cliff-foot & rear-rim canyon contact occlusion + colluvium/scree transition.
	// Runs on both TERRAIN_SHEETS and atlas ground (gated on u_softTerrain.z == Options.Cliffs3D).
	if (u_softTerrain.z > 0.5 && u_terrainParams.w > 0.5 && is_extra < 0.5 && (!water || shorew) && cliff_weight < 0.5
		&& owner_inside > 0.5 && ramp < 0.5 && !(sun_on && u_edgeFade.y > 6.5 && u_edgeFade.y < 7.5)) {
		vec2 cg_p = GROUND_AT;
		float cg_z = is_mesh ? (mesh_h * 104.0) : (lift_levels * 104.0);
		vec2 cg_warp = 0.14 * vec2(
			Wc_Noise(cg_p * 2.3 + vec2(3.7, 11.9)) - 0.5,
			Wc_Noise(cg_p * 2.3 + vec2(17.1, 5.3)) - 0.5);
		vec2 cg_q = cg_p + cg_warp;
		float h_f0 = Sun_Fine(cg_q + vec2( 0.82,  0.0));
		float h_f1 = Sun_Fine(cg_q + vec2(-0.82,  0.0));
		float h_f2 = Sun_Fine(cg_q + vec2( 0.0,  0.82));
		float h_f3 = Sun_Fine(cg_q + vec2( 0.0, -0.82));
		float max_far = max(max(h_f0, h_f1), max(h_f2, h_f3));
		float min_far = min(min(h_f0, h_f1), min(h_f2, h_f3));
		float h_here = Sun_Fine(cg_p);
		if (max_far - cg_z > 105.0 || h_here - cg_z > 32.0 || (cg_z > 150.0 && cg_z - min_far > 110.0)) {
			float h_n0 = Sun_Fine(cg_q + vec2( 0.28,  0.0));
			float h_n1 = Sun_Fine(cg_q + vec2(-0.28,  0.0));
			float h_n2 = Sun_Fine(cg_q + vec2( 0.0,  0.28));
			float h_n3 = Sun_Fine(cg_q + vec2( 0.0, -0.28));
			float h_m0 = Sun_Fine(cg_q + vec2( 0.42,  0.42));
			float h_m1 = Sun_Fine(cg_q + vec2(-0.42,  0.42));
			float h_m2 = Sun_Fine(cg_q + vec2( 0.42, -0.42));
			float h_m3 = Sun_Fine(cg_q + vec2(-0.42, -0.42));
			float max_near = max(max(h_n0, h_n1), max(h_n2, h_n3));
			float max_mid = max(max(h_m0, h_m1), max(h_m2, h_m3));

			float here_r = smoothstep(32.0, 165.0, h_here - cg_z);
			float near_r = smoothstep(110.0, 255.0, max_near - cg_z);
			float mid_r  = smoothstep(125.0, 290.0, max_mid - cg_z);
			float far_r  = smoothstep(145.0, 330.0, max_far - cg_z);

			float irreg = 0.72 + 0.56 * Wc_Noise(cg_p * 3.1 + vec2(4.7, 13.2));
			float broad_n = 0.78 + 0.44 * Wc_Noise(cg_p * 1.6 + vec2(21.4, 7.8));
			float foot_tight = clamp(max(here_r, near_r) * irreg, 0.0, 1.0);
			float foot_broad = clamp((0.56 * mid_r + 0.44 * far_r) * broad_n, 0.0, 1.0);
			float foot_ao = clamp(0.40 * foot_tight + 0.20 * foot_broad, 0.0, 0.44) * shore_dry;
			// Damp gently inside existing sun shadows so deep canyons keep sculptural readability.
			foot_ao *= (1.0 - 0.55 * sun_shade_ao);
			float cg_lum = dot(rgb, vec3(0.299, 0.587, 0.114));

			if (foot_ao > 0.002) {
				float scree_n = 0.65 + 0.70 * Wc_Noise(cg_p * 4.8 + vec2(9.1, 31.6));
				float scree_w = clamp(max(foot_tight, 0.65 * mid_r) * scree_n, 0.0, 1.0) * shore_dry * (1.0 - u_sunPage.z);
				if (scree_w > 0.002) {
					float grit = (Wc_Noise(cg_p * 16.5 + vec2(6.3, 19.8)) - 0.5) * 0.22 * scree_w;
					rgb = mix(rgb, vec3(cg_lum, cg_lum, cg_lum), 0.30 * scree_w) * (1.0 + grit);
				}
#ifdef TERRAIN_SNOW
				vec3 cg_tint = mix(vec3(1.0, 1.0, 1.0), vec3(1.06, 1.0, 0.84), u_sunPage.z);
				float snow_k = mix(1.0, 0.55, u_sunPage.z);
				rgb *= clamp(vec3(1.0, 1.0, 1.0) - cg_tint * (foot_ao * snow_k), 0.35, 1.0);
#else
				rgb *= clamp(1.0 - foot_ao, 0.42, 1.0);
#endif
			} else if (cg_z > 150.0 && u_sunPage.z < 0.5) {
				float min_near = min(min(h_n0, h_n1), min(h_n2, h_n3));
				float min_mid = min(min(h_m0, h_m1), min(h_m2, h_m3));
				float drop_n = smoothstep(130.0, 290.0, cg_z - min_near);
				float drop_m = smoothstep(160.0, 340.0, cg_z - min_mid);
				float lip_w = clamp((0.65 * drop_n + 0.35 * drop_m) * (0.68 + 0.64 * Wc_Noise(cg_p * 3.4 + vec2(17.3, 5.1))), 0.0, 1.0) * shore_dry;
				rgb = mix(rgb, vec3(cg_lum, cg_lum, cg_lum), 0.14 * lip_w) * (1.0 - 0.11 * lip_w);
			}
		}
	}

	float out_a = 0.0;	// Only written while the water treatment is on (WRITE_A); 0 = no water.
#ifdef TERRAIN_SHEETS
	/*
	 * Still water in the tile's own picture (a bog, a pool in a dry river's bed, a puddle on a dirt road). The picture has its colour; what lies on it comes
	 * here: the sky with slow clouds and the rings of rain, no waves and no foam, for it lies out of the wind. Where the picture runs (a creek:
	 * motion kind 3) a third of the sky is left.
	 */
	bool still = false;
	BRANCH
	if (sheet_pool > 0.01 && u_still[1].z > 0.5) {
		bool runs = abs(mod(floor(v_texcoord4.w + 0.5), 8.0) - 3.0) < 0.5;
		vec2 pg = (lfrag + u_water[0].yz) * vec2(1.0, 2.0);
		vec3 lw = vec3(0.299, 0.587, 0.114);
		// The light on the place, by what it leaves of the picture's own colour: dark water alone would not tell.
		float lit = min(dot(rgb, lw) / max(dot(hd_unlit, lw), 0.02), 1.25);
		vec3 nrm = vec3(0.0, 0.0, 1.0);
		BRANCH
		if (u_water[1].z > 0.01) {
			nrm = Wc_Normal(Wc_Still_Rings(pg, u_water[0].x, u_water[5].z, u_water[4].z * u_water[1].z) * u_water[4].y);
		}
		vec2 cq = pg * u_still[0].z - u_water[1].xy * (u_water[0].x * u_still[0].w);
		float cloud = smoothstep(0.36, 0.74, Wc_Noise(cq + (Wc_Noise(cq * 0.6 + vec2(5.1, 1.7)) - 0.5) * 1.3));
		float flank = pow(clamp(dot(reflect(-Wc_View(), nrm), vec3(-0.449, -0.849, 0.280)), 0.0, 1.0), u_water[6].w);
		vec3 storm = mix(vec3(1.0, 1.0, 1.0), 0.55 + 0.45 * u_sea[7].xyz, u_sea[6].y * u_sea[6].z);
		// That sky is made for the dark sea, brighter than the day's: on a pool, bright by itself, it would glow in the storm's light. Its hue stays, its brightness turns round.
		storm /= pow(max(dot(storm, lw), 1.0), 2.0);
		vec3 sky = vec3(0.78, 0.88, 1.0) * u_waterSky[0].xyz * storm;
		sky *= 1.0 - 0.7 * u_water[1].w;	// Less of it at night: a lamp raises all of the water's colour, and this part of it is not the lamp's.
		// A ring's flanks, drawn so that an old ring's shallow ones still show and a drop's steep ones do not blaze.
		float tilt = dot(nrm.xy, vec2(-0.55, -0.83));
		rgb *= 1.0 + u_still[1].x * tilt / (abs(tilt) + u_still[1].w) * sheet_pool;
		rgb += sky * (lit * sheet_pool * (runs ? 0.333 : 1.0) * (u_still[0].x + u_still[0].y * cloud + u_still[1].y * flank));
		rgb = min(rgb, vec3(1.0, 1.0, 1.0));
		// The water mark, graded as on a shore (below); running water keeps the least and moves with the waves.
		if (sheet_pool >= 0.3) {
			still = !runs;
			out_a = (runs || sheet_pool < 0.55) ? 1.0 / 255.0 : ((sheet_pool < 0.8) ? 3.0 / 255.0 : u_water[5].w);
		}
	}
#endif
#ifndef TERRAIN_NO_WATER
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
		float wsb = 1.0;		// Water share of the layers: 1 on water tiles, the art's water coverage on a shore tile (Shore_Cover).
		float wsb_px = 1.0;		// The pixel's own water share: what its water mark follows.
		float shore_bank_pre = 0.0;
#ifdef TERRAIN_SHEETS
		// The share and the bank come from the ground map; the layers end under algae.
		wsb_px = sheet_ws;
		wsb = sheet_ws * (1.0 - sheet_mat);
		shore_bank_pre = clamp(1.0 - (1.0 - sheet_map.g) * 2.6, 0.0, 1.0);
		wshore *= wsb;
#else
		if (shorew || snow_open) {
			// A water tile's rock (kind 40) takes its share from the unlit colour, the same test as its rock mark in the G-buffer
			// below, so no pixel carries both marks (fs_waterfx.sc kind 5). Snow reads the unlit colour anyway.
#ifdef TERRAIN_SNOW
			wsb_px = (u_water[7].w > 0.5 || (water_rock && is_extra < 0.5))
				? ((hd_own && !water_rock && is_extra < 0.5) ? Snow_Water_Art(hd_unlit) : Shore_Extra_Water(slot, pal_idx))
				: smoothstep(u_waterFlow[2].z, u_waterFlow[2].w, (rgb.b - rgb.r) / max(rgb.r + rgb.g + rgb.b, 0.02));
#else
			wsb_px = (water_rock && is_extra < 0.5) ? Shore_Extra_Water(slot, pal_idx)
				: smoothstep(u_waterFlow[2].z, u_waterFlow[2].w, (rgb.b - rgb.r) / max(rgb.r + rgb.g + rgb.b, 0.02));
#endif
			wsb = wsb_px;
			// Shore pieces only: on the snow theatre's open water tiles the taps would be paid by every water pixel (their ice keeps
			// the art's own edge).
			if (shorew && is_extra < 0.5) {
#ifdef TERRAIN_SNOW
				if (hd_own && u_hdParams.w > 1.5) {
					vec2 stf = clamp(v_texcoord0.xy, vec2(0.5, 0.5), vec2(47.5, 22.5)) - 0.5;
					vec2 st0 = floor(stf);
					vec2 sfr = stf - st0;
					float sc00 = Shore_Cover(v_texcoord0.zw, st0, slot, wsb_px);
					float sc10 = Shore_Cover(v_texcoord0.zw, st0 + vec2(1.0, 0.0), slot, wsb_px);
					float sc01 = Shore_Cover(v_texcoord0.zw, st0 + vec2(0.0, 1.0), slot, wsb_px);
					float sc11 = Shore_Cover(v_texcoord0.zw, st0 + vec2(1.0, 1.0), slot, wsb_px);
					wsb = mix(mix(sc00, sc10, sfr.x), mix(sc01, sc11, sfr.x), sfr.y);
				} else {
					wsb = Shore_Cover(v_texcoord0.zw, texel, slot, wsb_px);
				}
#elif !defined(TERRAIN_NO_WATER)
				if (hd_own && u_hdParams.w > 1.5) {
					vec2 stf = clamp(v_texcoord0.xy, vec2(0.5, 0.5), vec2(47.5, 22.5)) - 0.5;
					vec2 st0 = floor(stf);
					vec2 sfr = stf - st0;
					float hs0 = Diamond_Half_Span(st0.y);
					float hs1 = Diamond_Half_Span(st0.y + 1.0);
					float x00 = clamp(st0.x, 24.0 - hs0, 23.0 + hs0);
					float x10 = clamp(st0.x + 1.0, 24.0 - hs0, 23.0 + hs0);
					float x01 = clamp(st0.x, 24.0 - hs1, 23.0 + hs1);
					float x11 = clamp(st0.x + 1.0, 24.0 - hs1, 23.0 + hs1);
					vec2 sp00 = texture2DLod(s_tileAtlas, (v_texcoord0.zw + vec2(x00, st0.y + 24.0) + 0.5) * u_lutParams.zw, 0.0).rg;
					vec2 sp10 = texture2DLod(s_tileAtlas, (v_texcoord0.zw + vec2(x10, st0.y + 24.0) + 0.5) * u_lutParams.zw, 0.0).rg;
					vec2 sp01 = texture2DLod(s_tileAtlas, (v_texcoord0.zw + vec2(x01, st0.y + 25.0) + 0.5) * u_lutParams.zw, 0.0).rg;
					vec2 sp11 = texture2DLod(s_tileAtlas, (v_texcoord0.zw + vec2(x11, st0.y + 25.0) + 0.5) * u_lutParams.zw, 0.0).rg;
					vec2 shore_pre = mix(mix(sp00, sp10, sfr.x), mix(sp01, sp11, sfr.x), sfr.y);
					wsb = shore_pre.g;
					shore_bank_pre = shore_pre.r;
				} else {
					vec2 shore_pre = texture2DLod(s_tileAtlas, (v_texcoord0.zw + vec2(texel.x, texel.y + 24.0) + 0.5) * u_lutParams.zw, 0.0).rg;
					wsb = shore_pre.g;
					shore_bank_pre = shore_pre.r;
				}
#endif
			}
			wshore *= wsb;
		}
#endif

#ifndef TERRAIN_SHEETS
		// 1. Depth tint: shallows lighter and greener, open water darker and bluer.
		float deep = smoothstep(u_water[8].y, u_water[8].z, wd);
		deep = max(deep, u_sea[4].x * wsea);
		vec3 tint = mix(u_water[9].xyz, u_water[10].xyz, deep);
		rgb *= mix(vec3(1.0, 1.0, 1.0), tint, u_water[8].x * wshore);
		/*
		 * The bed seen through shallow water (docs/gpu_water_stealth.md section 3.19): the fine depth, bilinear over four
		 * point taps of its atlas rows, fades the bed out within u_wdepth[0].y cells of the bank. Stirred water and rain hide it.
		 */
		if (u_wdepth[0].x > 0.5) {
			vec2 dq = wcp * 4.0 - 0.5;
			vec2 di = clamp(floor(dq), vec2(0.0, 0.0), u_field.xx * 4.0 - 2.0);
			vec2 dfr = clamp(dq - di, vec2(0.0, 0.0), vec2(1.0, 1.0));
			vec2 dtexel = CELL_H_UV(u_field.yy);
			vec2 duv = (di + vec2(0.5, u_field.x + 0.5)) * dtexel;
			float d00 = texture2DLod(s_cellHeight, duv, 0.0).r;
			float d10 = texture2DLod(s_cellHeight, duv + vec2(dtexel.x, 0.0), 0.0).r;
			float d01 = texture2DLod(s_cellHeight, duv + vec2(0.0, dtexel.y), 0.0).r;
			float d11 = texture2DLod(s_cellHeight, duv + dtexel, 0.0).r;
			float fdv = mix(mix(d00, d10, dfr.x), mix(d01, d11, dfr.x), dfr.y);
			float fdc = max(fdv * u_wdepth[0].w - 0.125, 0.0);
			float see = (1.0 - smoothstep(0.0, u_wdepth[0].y, fdc)) * u_wdepth[0].z;
			see *= (1.0 - u_sea[3].w * wsea) * (1.0 - u_wdepth[1].w) * wsb * wedge;
			see *= (1.0 - smoothstep(0.05, 0.55, wchurn)) * (1.0 - 0.55 * smoothstep(0.15, 0.85, wfs)) * 0.70;
			rgb = mix(rgb, u_wdepth[1].rgb * lit, see);
		}
#endif
		if (wsea > 0.002) {
			// Rough water: darker, greyer and less see-through (fewer caustics below).
			float dk = wsea * wshore;
			float grey = dot(rgb, vec3(0.299, 0.587, 0.114));
			rgb = mix(rgb, vec3(grey, grey, grey), u_sea[3].z * dk) * (1.0 - u_sea[3].y * dk);
		}

		// 3. Caustics: a shifting light net over the shallows, by day, carried by the waves; blocked by cliff and bridge shadows.
		float sun_vis = 1.0 - sun_shade_ao;
		float cdepth = (1.0 - smoothstep(0.5, u_water[12].x, wd)) * wshore * smoothstep(0.2, 0.8, day) * (1.0 - u_sea[3].w * wsea) * sun_vis;
		if (cdepth > 0.01) {
			vec2 cq = wg * u_water[11].y + wgrad * 6.0;
			float cs = t * u_water[11].z;
			float n1 = Wc_Noise(cq + vec2(cs, cs * 0.6));
			float n2 = Wc_Noise(cq * 1.37 + vec2(-cs * 0.8, cs * 0.5) + vec2(7.7, 3.1));
			float c = pow(max((1.0 - abs(2.0 * n1 - 1.0)) * (1.0 - abs(2.0 * n2 - 1.0)), 0.0), u_water[11].w);
			rgb *= 1.0 + u_water[11].x * c * cdepth;
		}

		// 2. Wave surface: macro swell plus shingled capillary wavelets for sunlit and moonlit light diffusion.
		// Specular visibility follows shroud/fog light_val rather than dark water albedo so deep water stays lustrous.
		float spec_vis = clamp(light_val, 0.0, 1.0) * smoothstep(0.008, 0.055, lum);
		vec2 cap_grad = vec2(0.0, 0.0);
		if (spec_vis > 0.004 && wshore > 0.004) {
			float cap_amp = mix(0.68, 1.0, smoothstep(0.0, 0.55, wcl)) * (1.0 - 0.35 * wsea)
				* mix(u_waterFlow[1].x, 1.0, smoothstep(0.5, u_waterFlow[1].y, wdb));
#ifdef TERRAIN_SNOW
			if (u_water[7].w > 0.5) {
				cap_amp = max(cap_amp, 0.78 * (1.0 - 0.35 * wsea));
			}
#endif
#ifdef TERRAIN_SHEETS
			cap_amp = max(cap_amp, 0.76 * (1.0 - 0.35 * wsea));
#endif
			if (wfs > 0.004) {
				vec2 c0 = Wc_Capillary(wg - wflow * (wph0 * u_water[14].z), t, u_water[1].xy, cap_amp);
				vec2 c1 = Wc_Capillary(wg - wflow * (wph1 * u_water[14].z), t, u_water[1].xy, cap_amp);
				cap_grad = mix(c1, c0, wfw);
			} else {
				cap_grad = Wc_Capillary(wg, t, u_water[1].xy, cap_amp);
			}
		}
		// Quiet water stays smooth; only wind and rain raise the waves to the full slope.
		vec3 nrm_swell = Wc_Normal(wgrad * mix(0.35, 0.60, wsea));
		vec3 nrm = Wc_Normal(wgrad * mix(0.55, 0.95, wsea) + cap_grad * mix(0.70, 1.0, wsea));
		vec2 vp = (wpx - u_water[0].yz + 0.5 - u_waterSky[6].xy) * u_waterSky[6].zw - 1.0;
		float vp_aspect = u_waterSky[6].w / max(u_waterSky[6].z, 1.0e-5);
		vec3 vdir = Wc_Iso_View(vp, u_waterSky[7].y, vp_aspect);
		float slope = clamp(dot(nrm.xy, vec2(-0.55, -0.83)) * 2.2, -1.0, 1.0);
		rgb *= 1.0 + u_water[6].x * slope * mix(0.30, 1.0, sun_vis) * wshore;
		float wface = dot(wdisp.xy, vec2(0.55, 0.83));
		wface *= 2.4 / (1.0 + 2.5 * abs(wface));		// Calmer displaced crest shading without harsh ridges.
		rgb *= 1.0 + u_waterDisp.z * clamp(wface, -1.0, 1.0) * wshore;

		float ndv = clamp(dot(nrm, vdir), 0.0, 1.0);
		float fres_p = 0.02 + 0.98 * pow(max(1.0 - ndv, 0.0), 5.0);
		float ndv_s = clamp(dot(nrm_swell, vdir), 0.0, 1.0);
		float fres_s = 0.02 + 0.98 * pow(max(1.0 - ndv_s, 0.0), 5.0);
		vec3 sky =
#ifdef TERRAIN_SNOW
			((u_water[7].w > 0.5) ? vec3(0.86, 0.90, 0.95) : vec3(0.70, 0.80, 0.98))
#else
			vec3(0.70, 0.80, 0.98)
#endif
			* u_waterSky[0].xyz;
		float ion_share = u_sea[6].y * u_sea[6].z;
		vec3 storm_tint = u_sea[7].xyz;
		if (wsea > 0.002) {
			// Under heavy cloud the sky in the water is grey, and the storm's own colour tints it.
			sky = mix(sky, vec3(0.62, 0.66, 0.72), min(u_sea[4].z * wsea * 2.0, 1.0));
			sky *= mix(vec3(1.0, 1.0, 1.0), 0.55 + 0.45 * storm_tint, ion_share);
		}
		float sky_day = mix(0.24, 1.0, day) * mix(0.55, 1.0, sun_vis);
		rgb += sky * (spec_vis * wshore * fres_p * u_water[6].y * 0.85 * sky_day * (1.0 - u_sea[4].z * wsea));
		// A displaced wave's face toward the light catches the sky, or it would not show on dark water.
		rgb += sky * (lit * wshore * u_waterDisp.z * 0.55 * max(wface, 0.0));

		// Realistic wave-facet Fresnel specular + crisp GLINT_SHARP sun/moon sparkles (replacing broad plastic glaze).
		// Cloud and rough water both dull the light; cliff and bridge shadows (sun_vis) extinguish direct sun glints cleanly.
		float clear_sky = min(u_waterSky[0].w, 1.0 - u_sea[4].y * wsea);
		float weather_broad = clear_sky * clear_sky * 0.85 + clear_sky * 0.15;
		float weather_sharp = clear_sky * clear_sky;
		float diff_gate = spec_vis * sun_vis * wshore * u_waterSky[7].x;
		float glint_sharp = max(u_water[7].y, 64.0);
		vec3 diff_add = vec3(0.0, 0.0, 0.0);
		float sun_up = u_waterSky[7].z;
		if (sun_up > 0.002 && diff_gate > 0.002) {
			vec3 ldir = normalize(u_waterSky[4].xyz);
			vec3 hdir = normalize(ldir + vdir);
			float ndh_s = clamp(dot(nrm_swell, hdir), 0.0, 1.0);
			float ndh_f = clamp(dot(nrm, hdir), 0.0, 1.0);
			float sun_slope = dot(nrm.xy, ldir.xy);
			float trough = mix(0.45, 1.0, smoothstep(-0.22, 0.14, sun_slope));
			float fres_h = 0.02 + 0.98 * pow(max(1.0 - clamp(dot(vdir, hdir), 0.0, 1.0), 0.0), 5.0);
			float fres_w = clamp(0.16 + fres_h * 1.15, 0.16, 1.0);
			float lobe_b_raw = Wc_Ggx(ndh_s, 0.30);
			float lobe_b = lobe_b_raw * trough * clamp(0.14 + fres_s * 1.10, 0.14, 1.0);
			float lobe_m = Wc_Ggx(ndh_f, 0.135) * trough * fres_w;
			float sparkle = pow(ndh_f, glint_sharp) * u_water[7].x * max(u_waterSky[3].w, 0.60) * (0.45 + 0.55 * fres_p);

			// Stay warm copper-amber through all of dawn and dusk (including 18:15..19:15 as LowSun eases off).
			float twilight_low = 1.0 - smoothstep(0.65, 0.96, day);
			float red_bias = clamp((u_waterSky[1].r - u_waterSky[1].b) * 1.15, 0.0, 0.55);
			float warm = clamp(max(max(u_waterSky[2].z, twilight_low), red_bias), 0.0, 1.0);
			// Warm the water base only inside the sunlit swath so outer water and rainy water stay cool slate-blue.
			// Snow-theatre water keeps an arctic rose-slate base; Pacific Northwest sheets keep cool coastal jade-bronze depth.
			float body_zone = smoothstep(0.18, 0.84, lobe_b_raw);
#ifdef TERRAIN_SNOW
			bool snow_t = (u_water[7].w > 0.5);
#else
			bool snow_t = false;
#endif
#ifdef TERRAIN_SHEETS
			bool sheet_t = true;
#else
			bool sheet_t = false;
#endif
			float body_scale = snow_t ? 0.14 : (sheet_t ? 0.22 : 0.48);
			float body_cap = snow_t ? 0.15 : (sheet_t ? 0.20 : 0.40);
			float warm_body = clamp(body_zone * warm * sun_up * diff_gate * weather_broad * body_scale, 0.0, body_cap);
			if (warm_body > 0.002) {
				float base_l = dot(rgb, vec3(0.299, 0.587, 0.114));
				vec3 bronze = snow_t
					? vec3(base_l * 1.15 + 0.042, base_l * 0.90 + 0.032, base_l * 0.96 + 0.045)
					: (sheet_t
						? vec3(base_l * 1.18 + 0.045, base_l * 0.88 + 0.032, base_l * 0.80 + 0.030)
						: vec3(base_l * 1.38 + 0.095, base_l * 0.74 + 0.036, base_l * 0.62 + 0.032));
				rgb = mix(rgb, bronze, warm_body);
			}
			vec3 warm_b = snow_t ? vec3(0.86, 0.64, 0.58) : (sheet_t ? vec3(0.92, 0.56, 0.42) : vec3(1.00, 0.36, 0.18));
			vec3 warm_m = snow_t ? vec3(0.98, 0.78, 0.62) : (sheet_t ? vec3(1.00, 0.72, 0.50) : vec3(1.00, 0.55, 0.30));
			vec3 warm_c = snow_t ? vec3(1.00, 0.94, 0.84) : (sheet_t ? vec3(1.00, 0.90, 0.72) : vec3(1.00, 0.82, 0.56));
			vec3 col_b = mix(vec3(0.58, 0.76, 0.98), warm_b, warm);
			vec3 col_m = mix(vec3(0.84, 0.91, 1.00), warm_m, warm);
			vec3 col_c = mix(vec3(1.00, 0.99, 0.96), warm_c, warm);
			vec3 sun_tint = mix(vec3(1.0, 1.0, 1.0), u_waterSky[1].xyz, 0.35);
			float wb = mix(0.025, snow_t ? 0.12 : (sheet_t ? 0.13 : 0.22), warm);
			float wm = mix(0.055, snow_t ? 0.24 : (sheet_t ? 0.22 : 0.28), warm);
			diff_add += (col_b * (lobe_b * wb * weather_broad) + col_m * (lobe_m * wm * weather_sharp)
				+ col_c * (sparkle * 1.10 * weather_sharp)) * (sun_tint * (sun_up * diff_gate));
		}
		float moon_str = u_waterSky[7].w;
		if (moon_str > 0.002 && diff_gate > 0.002) {
			vec3 ldir = normalize(u_waterSky[5].xyz);
			vec3 hdir = normalize(ldir + vdir);
			float ndh_s = clamp(dot(nrm_swell, hdir), 0.0, 1.0);
			float ndh_f = clamp(dot(nrm, hdir), 0.0, 1.0);
			float moon_slope = dot(nrm.xy, ldir.xy);
			float trough = mix(0.50, 1.0, smoothstep(-0.22, 0.14, moon_slope));
			float fres_h = 0.02 + 0.98 * pow(max(1.0 - clamp(dot(vdir, hdir), 0.0, 1.0), 0.0), 5.0);
			float fres_w = clamp(0.16 + fres_h * 1.15, 0.16, 1.0);
			float lobe_b = Wc_Ggx(ndh_s, 0.32) * trough * clamp(0.14 + fres_s * 1.10, 0.14, 1.0);
			float lobe_m = Wc_Ggx(ndh_f, 0.145) * trough * fres_w;
			float m_sparkle = pow(ndh_f, glint_sharp * 0.65) * u_water[7].x * (0.45 + 0.55 * fres_p);
			vec3 moon_tint = mix(vec3(1.0, 1.0, 1.0), u_waterSky[1].xyz, 0.35);
			diff_add += (vec3(0.32, 0.48, 0.88) * (lobe_b * 0.06 * weather_broad)
				+ vec3(0.62, 0.76, 1.00) * (lobe_m * 0.09 * weather_sharp)
				+ vec3(0.90, 0.95, 1.00) * (m_sparkle * 0.70 * weather_sharp)) * (moon_tint * (moon_str * diff_gate));
		}
		if (max(diff_add.r, max(diff_add.g, diff_add.b)) > 0.0005) {
			vec3 room = max(vec3(1.0, 1.0, 1.0) - rgb, vec3(0.01, 0.01, 0.01));
			rgb += room * (vec3(1.0, 1.0, 1.0) - exp(-diff_add / room));
		}

		// 4. Shore foam: two soft broken lines lapping in and out along the shore distance,
		// each stretch of coast on its own timing; and the churn below a waterfall.
		float lt = t * u_water[13].y + Wc_Noise(wg * 0.004) * 6.2832;
		float lap1 = 0.5 + 0.5 * sin(lt);
		float lap2 = 0.5 + 0.5 * sin(lt - 1.9);
		float reach_k = 1.0 + u_sea[5].y * wsea;
		float width_k = 1.0 + u_sea[5].z * wsea;
		float x1 = (wdb - (u_water[12].z + u_water[12].w * reach_k * lap1)) / (u_water[13].x * width_k);
		float x2 = (wdb - (u_water[12].z + u_water[13].w + u_water[12].w * reach_k * lap2)) / (u_water[13].x * width_k * 1.3);
		float lines = max(exp(-x1 * x1) * (0.55 + 0.45 * (1.0 - lap1)), exp(-x2 * x2) * u_water[13].z);
		if (
#ifdef TERRAIN_SNOW
			u_water[7].w > 0.5 ||
#endif
			shorew) {
			/*
			 * On a shore piece the lines follow the painted bank, not the shore distance (a value per cell, whose contours run
			 * along the tile rows): the lapping line runs in and out across how near the bank is, with a thin wash against it.
			 * The snow theatre draws no other lines (its water tiles end at the straight border of the ice and snow tiles; no
			 * ice cell is a shore).
			 */
			lines = 0.0;
			if (shorew && is_extra < 0.5 && wsb > 0.02) {
#if defined(TERRAIN_SNOW) && !defined(TERRAIN_SHEETS)
				float bank = 0.0;
				if (hd_own && u_hdParams.w > 1.5) {
					vec2 btf = clamp(v_texcoord0.xy, vec2(0.5, 0.5), vec2(47.5, 22.5)) - 0.5;
					vec2 bt0 = floor(btf);
					vec2 bfr = btf - bt0;
					float bk00 = Shore_Bank_Near(v_texcoord0.zw, bt0, slot);
					float bk10 = Shore_Bank_Near(v_texcoord0.zw, bt0 + vec2(1.0, 0.0), slot);
					float bk01 = Shore_Bank_Near(v_texcoord0.zw, bt0 + vec2(0.0, 1.0), slot);
					float bk11 = Shore_Bank_Near(v_texcoord0.zw, bt0 + vec2(1.0, 1.0), slot);
					bank = mix(mix(bk00, bk10, bfr.x), mix(bk01, bk11, bfr.x), bfr.y);
				} else {
					bank = Shore_Bank_Near(v_texcoord0.zw, texel, slot);
				}
#else
				float bank = shore_bank_pre;
#endif
				float lv1 = 0.18 + 0.5 * lap1;
				float lv2 = 0.10 + 0.4 * lap2;
				float b1 = (bank - lv1) / 0.16;
				float b2 = (bank - lv2) / 0.2;
				lines = max(max(exp(-b1 * b1) * (0.55 + 0.45 * (1.0 - lap1)), exp(-b2 * b2) * u_water[13].z), 0.6 * smoothstep(0.7, 1.0, bank))
					* smoothstep(0.04, 0.16, bank);
			}
		} else if (lines > 0.004 && u_water[15].y > 0.5) {
			/*
			 * A water tile: its lines run along land whose art ends at the tile's straight border. Beside a shore piece the piece
			 * draws them along its painted bank, so none run here. The field at about the land's centre, down the shore
			 * distance's slope, tells them apart: 0 on such land, SHORE_BAND on a shore piece (read between cell centres, so
			 * the change follows no tile border).
			 */
			vec2 lcp = shore_extra ? v_texcoord3.zw + 0.5 : v_texcoord3.xy;
			float l00 = texture2DLod(s_waterField, WATER_FIELD_UV(lcp + vec2(-0.35, -0.35)), 0.0).r;
			float l10 = texture2DLod(s_waterField, WATER_FIELD_UV(lcp + vec2(0.35, -0.35)), 0.0).r;
			float l01 = texture2DLod(s_waterField, WATER_FIELD_UV(lcp + vec2(-0.35, 0.35)), 0.0).r;
			float l11 = texture2DLod(s_waterField, WATER_FIELD_UV(lcp + vec2(0.35, 0.35)), 0.0).r;
			vec2 lslope = vec2(l10 + l11 - l00 - l01, l01 + l11 - l00 - l10);
			vec2 ldir = -lslope / max(length(lslope), 0.0001);
			float land_d = texture2DLod(s_waterField, WATER_FIELD_UV(lcp + ldir * clamp(wd - 0.1, 0.5, 1.2)), 0.0).r * u_water[8].w;
			lines *= 1.0 - smoothstep(0.3, 0.75, land_d);
		}
#ifdef TERRAIN_SHEETS
		float surf_foam = 0.0;
		if (surf.y > 0.004 && surf.x < u_surf[1].x + 0.4) {
			// Wide water: the surf in place of the small lines along the bank.
			float sw = Surf_Clock(sheet_q);
			float swell;
			surf_foam = Surf_Lines(sheet_q, surf.x, surf.y, surf.z, sw, swell) * (1.0 + 0.5 * wsea);
			if (surf.z > 0.02) {
				surf_foam = max(surf_foam, surf.z * Surf_Breaker(sheet_q, surf.x, sw));
			}
			surf_foam *= min(surf.y * 1.5, 1.0) * sheet_ws * (1.0 - 0.5 * sheet_mat);
			rgb *= 1.0 + swell * surf.y * wsb;
			lines *= 1.0 - surf.y;
		}
#endif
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
			/*
			 * Foam flecks carried by the current, thinning as it calms: round noise read where the current has carried it from,
			 * bent by slow noise so no edge runs straight. It is never turned to the current's heading: turned about the world
			 * origin, a slow change of heading sweeps the noise so fast that it draws rows of thin straight streaks.
			 */
			float sk = u_waterFlow[0].z;
			vec2 ga = wg - wflow * (wph0 * u_water[14].z);
			vec2 gb = wg - wflow * (wph1 * u_water[14].z);
			ga += (vec2(Wc_Noise(ga * 0.021 + vec2(3.7, 1.1)), Wc_Noise(ga * 0.021 + vec2(8.3, 6.9))) - 0.5) * 36.0;
			gb += (vec2(Wc_Noise(gb * 0.021 + vec2(3.7, 1.1)), Wc_Noise(gb * 0.021 + vec2(8.3, 6.9))) - 0.5) * 36.0;
			float na = 0.65 * Wc_Noise(ga * sk) + 0.35 * Wc_Noise(ga * (sk * 2.3) + vec2(5.1, 9.7));
			float nb = 0.65 * Wc_Noise(gb * sk) + 0.35 * Wc_Noise(gb * (sk * 2.3) + vec2(5.1, 9.7));
			float fleck = smoothstep(0.56, 0.80, mix(nb, na, wfw)) * smoothstep(0.3, 0.8, wfs) * u_waterFlow[0].y;
			foam = max(foam, fleck);
		}
		if (wsea > u_sea[2].z) {
			// Domain-warped whitecaps and 2-octave gust-modulated wind caps (~3.5:1), fading smoothly offshore.
			vec2 wdir = u_water[1].xy;
			vec2 wacr = vec2(-wdir.y, wdir.x);
			float tw = t + u_sea[0].x;
			vec2 wq = wg * 0.011 - wdir * (tw * 0.004);
			float warp_al = (Wc_Noise(wq + vec2(3.7, 9.1)) - 0.5) * 42.0 + (Wc_Noise(wq * 2.3 + vec2(12.4, 2.7)) - 0.5) * 16.0;
			float warp_ac = (Wc_Noise(wq + vec2(15.2, 5.8)) - 0.5) * 34.0 + (Wc_Noise(wq * 2.3 + vec2(7.1, 19.3)) - 0.5) * 12.0;
			float al = dot(wg, wdir) + warp_al;
			float ac = dot(wg, wacr) + warp_ac;
			float gust_q = 0.65 * Wc_Noise(wg * 0.0055 - wdir * (tw * 0.006) + vec2(6.1, 2.9))
				+ 0.35 * Wc_Noise(wg * 0.013 - wdir * (tw * 0.014) + vec2(17.4, 9.3));
			float gust = smoothstep(0.32, 0.72, gust_q);
			float capk = smoothstep(u_sea[2].z, u_sea[2].w, wsea) * u_sea[3].x;
			vec2 cq = vec2(al * u_sea[8].x - tw * u_sea[8].y, ac * u_sea[7].w);
			float cn = 0.65 * Wc_Noise(cq) + 0.35 * Wc_Noise(cq * 2.1 + vec2(3.3, 8.1));
			float crest = smoothstep(u_sea[5].w, u_sea[5].w + 0.22, length(wgrad));
			vec2 sq = vec2(al * u_sea[8].x * 0.45 - tw * u_sea[8].y * 0.45, ac * u_sea[7].w * 1.0);
			float sn = 0.65 * Wc_Noise(sq + vec2(21.3, 4.4)) + 0.35 * Wc_Noise(sq * 2.2 + vec2(5.1, 9.7));
			float crest_lo = 0.35 + 0.65 * smoothstep(0.15, 0.45, length(wgrad));
			capfoam = max(smoothstep(0.50, 0.72, cn) * crest, 0.45 * smoothstep(0.58, 0.80, sn) * crest_lo) * (0.45 + 0.55 * gust);
			foam = max(foam, capfoam * capk * smoothstep(0.65, 3.2, wdb));
			// Spray at a shore the wind blows onto: flecks just off the line, driven along the wind.
			if (u_sea[4].w > 0.0 && wsea > 0.3 && wd < 1.4 && u_water[15].y > 0.5) {
				vec2 cp = v_texcoord3.xy;
				float rx = texture2DLod(s_waterField, WATER_FIELD_UV(cp + vec2(0.5, 0.0)), 0.0).r - texture2DLod(s_waterField, WATER_FIELD_UV(cp - vec2(0.5, 0.0)), 0.0).r;
				float ry = texture2DLod(s_waterField, WATER_FIELD_UV(cp + vec2(0.0, 0.5)), 0.0).r - texture2DLod(s_waterField, WATER_FIELD_UV(cp - vec2(0.0, 0.5)), 0.0).r;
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
		if (wdisp.w > 0.01) {
			// Foam the displaced water left, torn into patches as it thins.
			float dn = 0.6 * Wc_Noise(wg * 0.085 + wdisp.xy * 5.0) + 0.4 * Wc_Noise(wg * 0.21 + vec2(4.7, 1.9) + wdisp.xy * 9.0);
			float dthr = mix(0.62, 0.08, min(wdisp.w, 1.0));
			foam = max(foam, smoothstep(dthr, dthr + 0.26, dn) * min(wdisp.w * 1.25, 0.65));
		}
		foam = min(foam, 0.85) * wsb * wedge;
#ifdef TERRAIN_SHEETS
		foam = max(foam, min(surf_foam, 0.9));
		surf_foam_px = min(surf_foam, 1.0);
		stirred_px = wdisp.w;
#endif
		/*
		 * The art takes the hour's tint through the colour table; this white is a constant, so it takes the same tint
		 * (u_waterSky[3]). Without it the churn below a waterfall read as a brown patch on the blue night water, once an
		 * environment's own night grade (the Tundra's amber) warmed the untinted white.
		 */
		vec3 foam_col = vec3(0.86, 0.90, 0.93) * u_waterSky[3].xyz
			* mix(vec3(1.0, 1.0, 1.0), 0.6 + 0.4 * u_sea[7].xyz, u_sea[6].y * u_sea[6].z);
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
			vec2 dfl = (texture2DLod(s_waterField, WATER_FLOW_UV(floor(dcp) + 0.5), 0.0).rg * 255.0 - 128.0) * (1.0 / 127.0);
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
		/*
		 * The water mark (2/255), on a shore diamond graded by the water's coverage round the pixel (3/255 most of it, 1/255 at the
		 * line itself; the reflections fade by it, fs_waterfx.sc); the ice mark (4/255, fs_waterfx.sc ICE_MARK) on a snow water
		 * tile's ice. Every reader takes 1 to 3 as water.
		 */
		float wmark = (wsb >= 0.8) ? u_water[5].w : ((wsb >= 0.55) ? 3.0 / 255.0 : 1.0 / 255.0);
		out_a = (wsb_px > 0.5) ? wmark : ((snow_open && is_extra < 0.5) ? 4.0 / 255.0 : 0.0);

	}
#ifdef TERRAIN_SHEETS
	rgb = rgb * (1.0 - sheet_on.a) + sheet_on.rgb;
#ifdef TERRAIN_SNOW
	if (u_water[7].w > 0.5 && !lat_extra && out_a < 0.5 / 255.0 && lake_ice > 0.5) {
		out_a = 4.0 / 255.0;
	}
#endif
	float sea_foam = 0.0;
	BRANCH
	if (u_growth[1].w > 0.0 && surf.y > 0.02 && sheet_ws > 0.004) {
		// The foam of the surf and what a hull or a hovering unit has stirred.
		sea_foam = min(surf_foam_px + smoothstep(0.02, 0.5, stirred_px), 1.0) * sheet_ws * surf.y * (1.0 - sheet_on.a);
	}
	float surf_bank = sheet_seen - sheet_ws;
	if (surf.y > 0.02 && surf.x > -1.2 && surf_bank > 0.004) {
		// The bank the surf runs up: wet and shining where waves have been, under a sheet of water where one is.
		float stones = 1.0 - sheet_map.a;
		float reach = mix(mix(u_surf[3].z, u_surf[3].x, dbg_lo.y), u_surf[3].y, stones) * (1.0 - surf.z) * surf.y;
		vec3 wash = Surf_Swash(sheet_q, max(-surf.x, 0.0), reach, Surf_Clock(sheet_q)) * (surf_bank * (1.0 - surf.z) * smoothstep(0.02, 0.4, surf.y));
		float blum = dot(rgb, vec3(0.299, 0.587, 0.114));
		float bright = min(blum / max(dot(hd_unlit, vec3(0.299, 0.587, 0.114)), 0.02), 1.1);		// The light on it.
		rgb = max(mix(vec3(blum, blum, blum), rgb, 1.0 + u_surf[5].y * wash.x), vec3(0.0, 0.0, 0.0)) * (1.0 - u_surf[5].x * wash.x);
		rgb += vec3(0.78, 0.88, 1.0) * u_waterSky[0].xyz * (blum * (u_surf[5].z * wash.x + u_surf[5].w * wash.y));
		rgb = min(mix(rgb, vec3(0.86, 0.90, 0.93) * u_waterSky[3].xyz * bright, wash.z), vec3(1.0, 1.0, 1.0));
		sea_foam = max(sea_foam, wash.z);
		if (max(wash.y, 0.8 * wash.x) > 0.5 && out_a < 0.5 / 255.0) {
			out_a = 1.0 / 255.0;		// As the water's own rim: what stands there is mirrored faintly.
		}
	}
	BRANCH
	if (sea_foam > 0.004 && u_growth[1].w > 0.0) {
		float bloom = max(smoothstep(SHEET_LOOK(5).z, SHEET_LOOK(5).w, sheet_noise.g) - sheet_thin.x, 0.0) * sheet_thin.y;
		rgb = Growth_Lit(rgb, Growth_Sea(sheet_p, sea_foam, bloom), u_growth[1].w * min(light_val, 1.0));
	}
#endif
	if (paved || bridge_paved) {
		/*
		 * Wet pavement: a little darker and more saturated, a cool sky sheen in slow puddle
		 * patches fixed to the map, a little stronger while rain is falling. Everything is
		 * scaled by the pavement's own lit brightness (the map's light level, fog and shroud
		 * darkness are already in rgb), so it never glows in the dark; lights reflect on it in
		 * the light pass, which finds it by the mark written here. Per-pixel pave_w excludes
		 * dirt/snow shoulders on PLAT and road transition tiles while preserving yellow paint.
		 */
		vec2 pslot = floor(v_texcoord1.zw + 0.5);
		float prow = (u_cellLight.y > 0.5) ? u_cellLight.y : 32.0;
		vec3 pbc = hd_own ? hd_unlit : texture2DLod(s_paletteLut, (pslot + vec2(pal_idx, prow) + 0.5) * u_lutParams.xy, 0.0).rgb;
		float dirt_warm = min(pbc.r - pbc.b, 3.2 * max(pbc.r - pbc.g, 0.0)) / max(max(pbc.r, max(pbc.g, pbc.b)), 0.04);
		float pave_w = 1.0 - smoothstep(0.10, 0.16, dirt_warm);
#ifdef TERRAIN_SHEETS
		pave_w = sheet_ground ? pave_w * sheet_own.a + sheet_x.w : pave_w;
#endif
#ifdef TERRAIN_SNOW
		if (u_water[7].w > 0.5) {
			pave_w *= 1.0 - smoothstep(0.62, 0.78, dot(pbc, vec3(0.299, 0.587, 0.114)));
		}
#endif
		float pw = u_pave[0].x * pave_w;
		vec2 pfrag = lfrag;
		vec2 ppx = pfrag + u_water[0].yz;
		float plum = dot(rgb, vec3(0.299, 0.587, 0.114));
		rgb = max(mix(vec3(plum, plum, plum), rgb, 1.0 + u_pave[1].y * pw), vec3(0.0, 0.0, 0.0)) * (1.0 - u_pave[1].x * pw);
		vec2 pq = ppx * u_pave[2].x;
		float puddle = 0.5 + 0.25 * (sin(pq.x + 1.7 * sin(pq.y * 0.7)) + sin(pq.y * 1.3 - 1.3 * sin(pq.x * 0.9)));
		float film = pw * mix(u_pave[1].w, 1.0, smoothstep(0.45, 0.75, puddle));
		// No moving fine pattern: light pools multiply this pixel, and one would show as dots sliding in the light.
		// On urban rain-soaked avenues (u_pave[2].z > 0), live raindrop rings add subtle specular glints gated by light_val.
		float ripple_glint = 0.0;
		if (u_pave[2].z > 0.001 && u_pave[0].y > 0.01) {
			vec2 rgrad = Wc_Still_Rings(vec2(ppx.x, ppx.y * 2.0), u_pave[0].z, 0.055, min(u_pave[0].y * 0.85, 1.0));
			ripple_glint = clamp(rgrad.y * 0.65 + length(rgrad) * 0.25, 0.0, 1.0) * u_pave[2].z * u_pave[0].y;
		}
		rgb += vec3(0.80, 0.88, 1.0) * (plum * film * (u_pave[1].z + u_pave[2].y * u_pave[0].y)
			+ max(plum, 0.08 * pw) * film * ripple_glint * min(light_val, 1.0));
		rgb = min(rgb, vec3(1.0, 1.0, 1.0));
		// A bridge head's pieces carry the mark as the road does (the reflections and the lamps find wet pavement by it); water keeps its own.
		if ((paved || (bridge_paved && out_a < 0.5 / 255.0)) && pave_w > 0.5) {
			out_a = u_pave[0].w;
		}
	}
#endif

	if (ghost_g > 0.5) {
		// Dark seams, then the dust the fall raises (powder in the snow theatre) coating the rock or crumbling clod edges.
		float dust_k = soil_ghost ? soil_edge_dust : (smoothstep(0.2, 0.6, ghost_t) * 0.55);
		float gl = dot(rgb, vec3(0.299, 0.587, 0.114));
#ifdef TERRAIN_SNOW
		vec3 dust = (u_water[7].w > 0.5) ? vec3(gl * 1.32, gl * 1.34, gl * 1.40) : vec3(gl * 1.24, gl * 1.14, gl * 0.98);
#else
		vec3 dust = soil_ghost ? vec3(gl * 1.18, gl * 1.08, gl * 0.92) : vec3(gl * 1.28, gl * 1.18, gl * 1.02);
#endif
		rgb = mix(rgb, min(dust, vec3(1.0, 1.0, 1.0)), dust_k);
		rgb *= 1.0 - (soil_ghost ? 0.52 : 0.60) * ghost_crack;
	}

	if (u_edgeFade.x > 0.0) {
		vec2 efrag = lfrag;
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
	if (u_cellLight.w > 9.5) {
		// Debug view 10: the map place the blend reads (a slow wave along map x and y; blue on a slope), dark where it reads none.
		rgb = dbg_q.x < 0.0 ? rgb * 0.2 : vec3(0.5 + 0.5 * sin(dbg_q.x * 2.1), 0.5 + 0.5 * sin(dbg_q.y * 2.1), lat_slope ? 0.6 : 0.0);
	}
#ifdef TERRAIN_SNOW
	if (!water && u_water[7].w > 0.5) {
		rgb = Snow_Soft_Clip(rgb);
	}
#endif
#ifdef TERRAIN_SHEETS
	BRANCH
	if (sheet_light.r + sheet_light.g + sheet_light.b > 0.0) {
		rgb = Growth_Lit(rgb, sheet_light, u_growth[0].x * min(light_val, 1.0));
	}
#endif
	// Only the dry wash carries fractional flags. Keep the bed visible through shallow water.
	float flood = (v_texcoord2.z - flags) * 4.0;
	BRANCH
	if (flood > 0.01 && !is_mesh) {
		vec2 wash = v_texcoord3.xy;
		float drift = u_water[0].x * 0.16;
		float ripple = sin(dot(wash, vec2(6.1, 4.3)) - drift + sin(wash.y * 3.5 + drift * 0.33));
		float foam = smoothstep(0.83, 1.0, ripple) * (0.5 + 0.5 * sin(wash.x * 11.0 + drift));
		vec3 current = mix(vec3(0.35, 0.64, 0.67), vec3(0.07, 0.32, 0.45), flood);
		current += vec3_splat(0.05 * ripple + 0.27 * foam);
		rgb = mix(rgb, current * clamp(light_val, 0.18, 1.35), 0.20 + 0.64 * flood);
	}
	gl_FragData[0] = vec4(rgb, out_a);

	/*
	 * G-buffer (gpumaterial.h): the ground normal from the cell's ramp (bilinear over the game's
	 * corner heights; v_texcoord3 holds the map position, its fraction the place in the cell)
	 * plus the art's relief, in ground axes (x screen right, y toward the viewer, z up). Extra
	 * images (the raised ridges, cliff faces, upright parts) carry the same ground id with the
	 * relief alone (no ramp), so the light pass still knows them for terrain, and where the fine
	 * height map puts the pixel on a cliff face, that face's slope; water: no data.
	 */
	vec4 geom = vec4(0.0, 0.0, 0.0, 0.0);
#ifdef TERRAIN_SHEETS
	if (u_matGround[0].x > 0.5 && sheet_ws < 0.5) {
#else
	if (u_matGround[0].x > 0.5 && (!water || shorew)) {
#endif
		vec4 c = u_ramp[int(clamp(ramp, 0.0, 20.0))];
		vec2 f = GROUND_IN_CELL;
		float hx = mix(c.y - c.x, c.z - c.w, f.y);		// d height / d map X (levels per cell).
		float hy = mix(c.w - c.x, c.z - c.y, f.x);		// d height / d map Y.
		if (u_softTerrain.x > 0.5 && u_softTerrain.w > 0.0 && is_extra < 0.5 && owner_inside > 0.5) {
			vec2 sg = Soft_Grad_Map(is_mesh ? v_texcoord3.xy : GROUND_AT);
			hx = sg.x;
			hy = sg.y;
		}
		float ramp_on = (is_extra < 0.5 || (ramp > 0.5 && ramp < 20.5 && !(face_on && face_up > 0.0))) ? 1.0 : 0.0;
		vec2 g = vec2(hx - hy, hx + hy) * (0.70710678 * u_matGround[0].z * ramp_on) + relief_g * u_matGround[0].y;
		if (face_on && face_up > 0.0) {
			// On a cliff face: the slope of the face itself, down the hill (map axes to ground axes as the ramp's). Falling water
			// keeps less of it (sunshadow.h FALL_FLAT), so lamps light the spray from every side.
			g -= vec2(face_n.x - face_n.y, face_n.x + face_n.y) * (0.70710678 * u_matGround[1].w * face_up * (1.0 - 0.6 * fall_w));
		}
#ifdef TERRAIN_SHEETS
		// The relief of the ground's own sheet, for the lamps alone: the sun's light on it is in the picture. A tile's own picture has no height.
		// On a slope a lamp or a blast grazes the ground, and the full relief would break its pool into dark patches.
		g += sheet_tilt * (sheet_seen * (1.0 - sheet_pool) * ((sheet_ramp > 0.5) ? 0.4 : 1.0));
#endif
		vec3 n = normalize(vec3(-g.x, -g.y, 1.0));
		float key_low = mod(floor(biased_depth + 0.125), 256.0);
		// A's low bits mark for the reflections (fs_waterfx.sc Refl_Kind) a bridge head's extra image (kind 35, 1), the rock of a water
		// tile (2), still water (3), water painted behind a face (4), flat-Z rock cliff face (8) and upper plateau lip probe (16); the light pass reads only the id.
		float geom_piece = (is_extra > 0.5 && kind > 34.5 && kind < 35.5) ? 1.0 : 0.0;
#ifndef TERRAIN_NO_WATER
#ifdef TERRAIN_SHEETS
		if (water_rock && is_extra < 0.5 && sheet_ws < 0.5) {
#else
		if (water_rock && is_extra < 0.5 && Shore_Extra_Water(slot, pal_idx) < 0.5) {
#endif
			geom_piece = 2.0;
		}
		if (shore_hole) {
			geom_piece += 4.0;
		}
#endif
#ifdef TERRAIN_SHEETS
		if (still) {
			geom_piece = 3.0;
		}
#endif
		if (is_extra < 0.5 && v_texcoord4.z > 0.5 && !water && !shore_hole) {
			geom_piece += (texel.y >= 11.5) ? 8.0 : 16.0;
		}
		geom = vec4((128.0 + 127.0 * n.x) / 255.0, (128.0 + 127.0 * n.y) / 255.0, key_low / 255.0, (32.0 + geom_piece) / 255.0);
	}
	gl_FragData[1] = geom;

	// ContactDebug (viewdiag.h) 1 to 4: the contact darkening's inputs in place of the colour.
	if (u_matGround[0].w > 2.5) {
		float dm = u_matGround[0].w - 2.0;
		vec4 dfa = texture2DLod(s_aoField, GROUND_AT * u_field.y, 0.0);
		bool dface = is_extra > 0.5 && face_up > 0.0;
		vec3 dc = rgb * 0.25;
		if (dm < 1.5) {
			// Height: blue low to yellow high, a dark line at every level; cliff faces at their own height, tinted magenta.
			float dh = dface ? face_z : dfa.r * (65535.0 / 16.0);
			float lv = dh / 104.0;
			float band = smoothstep(0.04, 0.0, abs(fract(lv + 0.5) - 0.5));
			dc = mix(vec3(0.05, 0.10, 0.45), vec3(1.0, 0.85, 0.30), clamp(lv / 10.0, 0.0, 1.0)) * (1.0 - 0.55 * band);
			if (dface) {
				dc = mix(dc, vec3(0.9, 0.2, 0.9), 0.30);
			} else if (is_extra > 0.5) {
				dc = vec3(0.3, 0.3, 0.3);
			}
		} else if (dm < 2.5) {
			// What casts over the field: structure bodies red, walls yellow, cliff top edges cyan, contact blue.
			float l0 = dot(rgb, vec3(0.299, 0.587, 0.114)) * 0.5;
			dc = vec3(l0, l0, l0);
			float dk = dfa.b * 3.0;
			if (dk > 2.5) {
				dc = vec3(0.95, 0.15, 0.10);
			} else if (dk > 1.5) {
				dc = vec3(1.0, 0.85, 0.10);
			} else if (dk > 0.5) {
				dc = vec3(0.10, 0.90, 0.90);
			}
			dc = mix(dc, vec3(0.1, 0.4, 1.0), clamp(dfa.r * 2.0, 0.0, 1.0) * (1.0 - is_extra));
		} else if (dm < 3.5) {
			// The field alone on ground diamonds (white none, black full); other pixels grey.
			dc = (is_extra > 0.5 || (water && !shorew)) ? vec3(0.5, 0.5, 0.55) : vec3(1.0 - dfa.r, 1.0 - dfa.r, 1.0 - dfa.r);
		} else {
			// The G-buffer normal (x red, y green, z blue), black where none is written.
			vec2 nxy = (geom.rg * 255.0 - 128.0) / 127.0;
			dc = (geom.a > 0.0) ? vec3(0.5 + 0.5 * nxy.x, 0.5 + 0.5 * nxy.y, sqrt(clamp(1.0 - dot(nxy, nxy), 0.0, 1.0))) : vec3(0.0, 0.0, 0.0);
		}
		gl_FragData[0] = vec4(dc, out_a);
	}
}
