$input v_texcoord0, v_normal, v_texcoord1, v_texcoord2, v_texcoord3

#include <bgfx_shader.sh>
#include "gpumesh_common.sh"
#include "gpumesh_shadow.sh"

/*
 * The meshes over the magnified battlefield, at the screen's own resolution. Never writes gl_FragDepth, so the hardware
 * depth sorts the parts. The picture is the mean of a few samples at sub-pixel offsets, gathered in the view itself:
 *   mode 7  quad: the ground made good where the 1x picture holds the mesh's own pixels
 *   mode 9  quad: black (clears the target's alpha, then takes the covered share off the background)
 *   mode 5  each sample's cover, added in the target's alpha
 *   mode 4  each sample's colour / count, added
 *   mode 8  quad: the alpha the magnified scene had
 *   mode 10 quad: what a cloaked or digging machine's picture has more than the 1x picture shows of it, or less
 */
SAMPLER2D(s_meshAlbedo,     0);	// Mode 10: the pictures' texture.
SAMPLER2D(s_meshMask,       1);
SAMPLER2D(s_meshWorldDepth, 2);
SAMPLER2D(s_meshScene,      3);
SAMPLER2D(s_meshGeom,       4);
SAMPLER2D(s_meshDetail,     5);	// Only with u_meshParams[11].x.
SAMPLER2D(s_meshDrawn,      6);	// The 1x battlefield as its objects were drawn, before the lamps, the weather and the effects of light. Only with u_meshParams[10].x.
SAMPLER2D(s_meshNight,      7);	// Building night window emission map. Only with u_meshParams[23].x.
SAMPLER2D(s_meshTile,       9);	// Mode 4, with u_meshParams[20].x: the models' own pictures.

#include "gpumesh_sign.sh"

vec4 Scene_At(vec2 tact_px)
{
	return texture2DLod(s_meshScene, u_meshParams[5].zw + (floor(tact_px) + 0.5) * u_meshParams[6].xy, 0.0);
}

float Mark_At(vec2 tact_px)
{
	vec4 g = floor(texture2DLod(s_meshGeom, (floor(tact_px) + 0.5) * u_meshParams[5].xy, 0.0) * 255.0 + 0.5);
	return (abs(g.a - 31.0) < 0.5 && abs(g.g - 129.0) < 0.5) ? (MESH_MATERIAL + 2.0 * (g.r - 128.0)) : g.a;	// A Tiberium field's (fs_tibmodels.sc).
}

bool Drawn_At(vec2 tact_px)
{
	return Is_Mesh_Mark(Mark_At(tact_px));
}

/*
 * What came over the 1x picture after its objects lies on the sharp one too: lamps, headlights, weather and shroud as a factor taken
 * over the pixel and its neighbours, and whatever that does not explain (a beam, a blast's glow, smoke) added on top. Where a
 * sprite without a depth lay over the mesh among the objects themselves, a thin one (a contrail, haze) lies on the sharp picture as
 * a veil; under a dense one the 1x picture is shown as it is.
 *
 * That holds the tint a map's air gives the whole picture as well. The cell light carries the map's own ambient, often blue, and
 * the air's tint turns it back to the environment's: a model that took only the first would stand pink on an ochre ground.
 */
vec3 Later_Light(vec3 lit, vec3 broad, vec2 tact_px)
{
	if (u_meshParams[10].x < 0.5) {
		return lit;
	}
	vec3 done = vec3(0.02, 0.02, 0.02);
	vec3 drawn = done;
	vec3 done_here = done;
	vec3 drawn_here = done;
	vec3 drawn_most = vec3(0.0, 0.0, 0.0);
	float taps = 0.02;
	float covered = 0.0;
	bool own = false;
	for (int k = 0; k < 5; ++k) {
		vec2 e = (k == 0) ? vec2(0.0, 0.0) : ((k == 1) ? vec2(1.0, 0.0) : ((k == 2) ? vec2(-1.0, 0.0) : ((k == 3) ? vec2(0.0, 1.0) : vec2(0.0, -1.0))));
		vec2 q = tact_px + e;
		vec4 sc = Scene_At(q);
		vec3 dr = texture2DLod(s_meshDrawn, (floor(q) + 0.5) * u_meshParams[5].xy, 0.0).rgb;
		if (sc.a < 0.5 / 255.0) {
			done += sc.rgb;
			drawn += dr;
			drawn_most = max(drawn_most, dr);
			taps += 1.0;
		}
		float mark = Mark_At(q);
		if (k == 0) {
			done_here = sc.rgb;
			drawn_here = dr;
			own = Is_Mesh_Mark(mark);
			covered = Mesh_Covered(mark);
		} else if (!own) {
			covered = max(covered, Mesh_Covered(mark));	// The outline: the 1x pixel may hold the ground.
		}
	}
	if (covered > 0.0) {
		// What the mesh shows on average around this place in the 1x picture, weighted without a step from pixel to pixel, against what it would show.
		vec4 sum = vec4(0.0, 0.0, 0.0, 0.0);
		for (int j = 0; j < 9; ++j) {
			float oy = floor(float(j) / 3.0 + 0.001);
			vec2 at = floor(tact_px) + vec2(float(j) - oy * 3.0 - 1.0, oy - 1.0) + 0.5;
			if (Drawn_At(at)) {
				vec2 d = abs(at - tact_px);
				vec2 near = 0.75 - d * d;
				vec2 far = 0.5 * (1.5 - min(d, vec2(1.5, 1.5))) * (1.5 - min(d, vec2(1.5, 1.5)));
				sum += vec4(texture2DLod(s_meshDrawn, at * u_meshParams[5].xy, 0.0).rgb, 1.0) * ((d.x < 0.5) ? near.x : far.x) * ((d.y < 0.5) ? near.y : far.y);
			}
		}
		if (sum.a > 0.02) {
			vec3 seen = sum.rgb / sum.a;
			vec3 veil = max((seen - broad) / max(vec3(1.0, 1.0, 1.0) - broad, vec3(0.25, 0.25, 0.25)), (broad - seen) / max(broad, vec3(0.25, 0.25, 0.25)));
			float dense = clamp(max(veil.r, max(veil.g, veil.b)), 0.0, 1.0);
			lit = mix(lit, clamp(lit * (1.0 - dense) + seen - broad * (1.0 - dense), vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0)), covered);
			covered *= smoothstep(0.5, 0.8, dense);
		}
	}
	// Light brighter than this is a glow over the mesh: as a factor it would bring out a single colour of a dark or coloured part.
	vec3 factor = clamp(done / drawn, vec3(0.0, 0.0, 0.0), vec3(1.15, 1.15, 1.15));
	vec3 base = min(drawn_here * factor, vec3(0.99, 0.99, 0.99));
	/*
	 * Added are the light the whole neighbourhood has more, and what is brighter than any pixel of it could be (a spark). Heat haze has
	 * only moved the 1x picture's pixels about; taken pixel by pixel they would lie on the sharp one as dark and light squares.
	 */
	vec3 broad_more = max((done - drawn * factor) / taps, vec3(0.0, 0.0, 0.0));
	vec3 more = broad_more + max(done_here - max(base, drawn_most * factor) - broad_more, vec3(0.0, 0.0, 0.0));
	vec3 sharp = clamp(lit * factor + more, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	// Near white a glow has nothing left to add to the bright colours, only to the others: there it covers the mesh.
	vec3 white = (done_here - base) / (vec3(1.0, 1.0, 1.0) - base);
	return mix(sharp, done_here, max(covered, clamp(min(white.r, min(white.g, white.b)), 0.0, 1.0)));
}

// The machine's picture at a place, and what the 1x battlefield holds of it in the pixel with this middle (fs_gpumesh.sc has the same).
vec4 Card_Tile(vec2 p)
{
	return Mesh_Clipped(p) ? vec4(0.0, 0.0, 0.0, 0.0) : texture2DLod(s_meshAlbedo, p * u_meshParams[20].x + u_meshParams[20].yz, 0.0);
}

float World_Key(vec2 middle)
{
	return texture2DLod(s_meshWorldDepth, middle * u_meshParams[5].xy, 0.0).r * 65535.0;
}

vec4 Card_One(vec2 p)
{
	if (Mesh_Clipped(p) || World_Key(p) + 0.75 < Card_Key(p.y - 0.5)) {
		return vec4(0.0, 0.0, 0.0, 0.0);
	}
	float o = u_meshParams[19].w;
	vec4 c = 0.25 * (Card_Tile(p + vec2(-o, -o)) + Card_Tile(p + vec2(o, -o)) + Card_Tile(p + vec2(-o, o)) + Card_Tile(p + vec2(o, o)));
	float share = u_meshParams[19].x;
	if (share > 0.995) {
		return (c.a < 0.5) ? vec4(0.0, 0.0, 0.0, 0.0) : vec4(c.rgb / c.a, 1.0);
	}
	return c * share;
}

/*
 * How dense that lies on a whole picture which was drawn over it later (dirt, smoke), around the screen's pixel at q and without a step
 * from pixel to pixel. Only the pixels that hold the machine tell; those beside its edge take their word.
 */
float Card_Veil(vec2 q)
{
	vec4 seen = vec4(0.0, 0.0, 0.0, 0.0);
	vec3 own = vec3(0.0, 0.0, 0.0);
	for (int j = 0; j < 9; ++j) {
		float oy = floor(float(j) / 3.0 + 0.001);
		vec2 at = floor(q) + vec2(float(j) - oy * 3.0 - 1.0, oy - 1.0) + 0.5;
		vec4 one = Card_One(at);
		vec2 near = max(1.5 - abs(at - q), vec2(0.0, 0.0));
		float weight = one.a * near.x * near.y;
		seen += vec4(texture2DLod(s_meshDrawn, at * u_meshParams[5].xy, 0.0).rgb, 1.0) * weight;
		own += one.rgb * weight;
	}
	if (seen.a < 1.0e-4) {
		return 0.0;
	}
	seen.rgb /= seen.a;
	own /= seen.a;
	vec3 veil = max((seen.rgb - own) / max(vec3(1.0, 1.0, 1.0) - own, vec3(0.25, 0.25, 0.25)), (own - seen.rgb) / max(own, vec3(0.25, 0.25, 0.25)));
	return clamp(max(veil.r, max(veil.g, veil.b)), 0.0, 1.0);
}

/*
 * What the screen's pixel at q shows of the picture less what its 1x pixel does, with the ground made good where the two differ in
 * cover. Before the ground or a thing in front the depth is taken between the 1x pixels, so the line it cuts the machine along has no
 * steps. The denser that is which was drawn over the machine later, the more the 1x picture stays.
 */
vec3 Card_Detail(vec2 q)
{
	vec2 c = floor(q) + 0.5;
	float share = u_meshParams[19].x;
	vec4 one = Card_One(c);
	vec2 i = floor(q - 0.5) + 0.5;
	vec2 f = q - i;
	float world = mix(mix(World_Key(i), World_Key(i + vec2(1.0, 0.0)), f.x), mix(World_Key(i + vec2(0.0, 1.0)), World_Key(i + vec2(1.0, 1.0)), f.x), f.y);
	vec4 fine = Card_Tile(q) * share;
	if (world + 0.75 < Card_Key(q.y - 0.5)) {
		fine = vec4(0.0, 0.0, 0.0, 0.0);
	}
	float more = fine.a - one.a;
	vec3 drawn = texture2DLod(s_meshDrawn, c * u_meshParams[5].xy, 0.0).rgb;
	vec3 under = drawn;
	float over = 0.0;
	if (share < 0.995) {
		under = (drawn - one.rgb) / (1.0 - one.a);
		over = smoothstep(0.03, 0.25, max(max(under.r, max(under.g, under.b)) - 1.0, -min(under.r, min(under.g, under.b))));
		under = clamp(under, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	} else if (fine.a > 0.0 || one.a > 0.5) {
		over = Card_Veil(q);
		if (one.a > 0.5 && more < -0.004) {
			vec4 sum = vec4(0.0, 0.0, 0.0, 0.0);
			for (int k = 0; k < 49; ++k) {
				float oy = floor(float(k) / 7.0 + 0.001);
				vec2 e = vec2(float(k) - oy * 7.0 - 3.0, oy - 3.0);
				if (Card_One(c + e).a < 0.5) {
					vec2 d = c + e - q;
					sum += vec4(texture2DLod(s_meshDrawn, (c + e) * u_meshParams[5].xy, 0.0).rgb, 1.0) * exp(-1.2 * dot(d, d));
				}
			}
			under = (sum.a > 1.0e-6) ? sum.rgb / sum.a : one.rgb;
		}
	}
	return (fine.rgb - one.rgb - more * under) * (1.0 - over);
}

// The same with the cloak's bending, which the scene pass has given the 1x picture (fs_worldfx_scene.sc, kind 3).
vec3 Card_Bent(vec2 q)
{
	vec3 here = Card_Detail(q);
	float strength = u_meshParams[21].y;
	if (strength <= 0.0) {
		return here;
	}
	vec2 at = floor(q);
	vec2 c = at + 0.5;
	float c0 = step(0.25, Card_Tile(c).a);
	float cl = step(0.25, Card_Tile(c + vec2(-2.0, 0.0)).a);
	float cr = step(0.25, Card_Tile(c + vec2(2.0, 0.0)).a);
	float cu = step(0.25, Card_Tile(c + vec2(0.0, -2.0)).a);
	float cd = step(0.25, Card_Tile(c + vec2(0.0, 2.0)).a);
	float field = (2.0 * c0 + cl + cr + cu + cd) / 6.0;
	vec2 grad = vec2(cr - cl, cd - cu) * 0.5;
	float k = u_meshParams[22].z;
	float sp = u_meshParams[21].x * u_meshParams[22].w;
	vec2 ripple = vec2(
		sin(at.y * k + sp) * cos(at.x * k * 0.37 - sp * 0.5),
		cos(at.x * k + sp * 0.8) * sin(at.y * k * 0.41 + sp * 0.6));
	vec2 disp = floor((ripple * u_meshParams[22].x + grad * u_meshParams[22].y) * strength * field + 0.5);
	return mix(here, Card_Detail(q + disp), u_meshParams[21].z * field);
}

// 1 / count of v without a loss in 8 bits: over the samples j = 0 .. count - 1 the parts add up to v.
vec4 Sample_Part(vec4 v)
{
	float n = max(u_meshParams[8].w, 1.0);
	return floor((floor(v * 255.0 + 0.5) + u_meshParams[8].z) / n + 0.001) / 255.0;
}

// Clamped silhouette alpha of a sensed underground enemy's 3D tile (mode 14).
float Sensor_Alpha(vec2 p)
{
	vec2 uv = p * u_meshParams[20].x + u_meshParams[20].yz;
	vec4 b = u_meshParams[22];
	if (uv.x < b.x || uv.y < b.y || uv.x > b.z || uv.y > b.w) {
		return 0.0;
	}
	return texture2DLod(s_meshAlbedo, uv, 0.0).a;
}

void main()
{
	gl_FragData[1] = vec4(0.0, 0.0, 0.0, 0.0);
	float pass_mode = u_meshParams[1].z;
	// The leaf cutout must agree across colour and depth, including the zoom redraw.
	if (pass_mode < 5.5 && u_meshParams[12].z > 0.0 && Plant_Cut(texture2DBias(s_meshAlbedo, v_texcoord0, u_meshParams[9].w).a, v_texcoord3.w, v_texcoord1.xy - u_meshParams[0].xy)) {
		discard;
	}
	if (pass_mode < 5.5 && Mesh_Lod_Dither_Clip(gl_FragCoord.xy, u_meshParams[16].w)) {
		discard;
	}

	if (pass_mode > 13.5 && pass_mode < 14.5) {
		// Mode 14: sensed underground enemy silhouette outline with thin dark outer contrast edge.
		vec2 p = v_texcoord1.xy;
		if (Mesh_Clipped(p)) {
			discard;
		}
		// Stay hidden behind buildings (2D structure/building anims and closer 3D buildings/vehicles) while remaining visible on pavement, roads, and bridges.
		if (u_meshParams[10].x > 0.5) {
			float mark = Mark_At(p);
			float mat_id = floor(mark / 32.0);
			if (abs(mat_id - 2.0) < 0.5 || abs(mat_id - 6.0) < 0.5) {
				discard;
			}
			if (u_meshParams[10].y > 0.5 && Is_Mesh_Mark(mark)) {
				float world_z = texture2DLod(s_meshWorldDepth, (floor(p) + 0.5) * u_meshParams[5].xy, 0.0).r * 65535.0;
				if (world_z + 4.0 < u_meshParams[1].y) {
					discard;
				}
			}
		}
		float fade = u_meshParams[19].w;
		float pulse = u_meshParams[21].x;
		float dim = u_meshParams[21].y;
		float zoom = max(u_meshParams[0].z, 1.0);
		float zt = clamp((zoom - 1.0) * 0.5, 0.0, 1.0);
		float rim_r = mix(1.65, 2.50, zt) / zoom;
		float dark_r = mix(1.40, 1.95, zt) / zoom;
		float c0 = Sensor_Alpha(p);

		// 8-direction erosion for the continuous inner outline and dilation for the thin dark outer edge.
		float d_diag = 0.70710678;
		float min_in = 1.0;
		float max_out = 0.0;
		vec2 dirs[8];
		dirs[0] = vec2( 1.0,  0.0);
		dirs[1] = vec2(-1.0,  0.0);
		dirs[2] = vec2( 0.0,  1.0);
		dirs[3] = vec2( 0.0, -1.0);
		dirs[4] = vec2( d_diag,  d_diag);
		dirs[5] = vec2(-d_diag,  d_diag);
		dirs[6] = vec2( d_diag, -d_diag);
		dirs[7] = vec2(-d_diag, -d_diag);
		for (int k = 0; k < 8; ++k) {
			vec2 in_tap = p + dirs[k] * rim_r;
			if (!Mesh_Clipped(in_tap)) {
				min_in = min(min_in, Sensor_Alpha(in_tap));
			}
			max_out = max(max_out, Sensor_Alpha(p + dirs[k] * dark_r));
		}
		for (int j = 0; j < 4; ++j) {
			max_out = max(max_out, Sensor_Alpha(p + dirs[j] * (dark_r * 0.55)));
		}

		float rim = c0 * (1.0 - min_in);
		float rim_k = smoothstep(0.06, 0.80, rim);
		float fill_k = c0 * (1.0 - rim_k) * 0.11;
		float dark_k = smoothstep(0.04, 0.70, max_out) * (1.0 - smoothstep(0.18, 0.78, c0));

		float pulse01 = clamp((pulse - 0.62) / 0.38, 0.0, 1.0);
		vec3 hcol = clamp(u_meshParams[19].rgb * (0.90 + 0.16 * pulse01), vec3_splat(0.0), vec3_splat(1.0));
		float col_a = clamp(fade * pulse * (rim_k * 0.96 + fill_k), 0.0, 1.0);
		float dark_a = clamp(fade * (0.85 + 0.13 * pulse01) * dark_k, 0.0, 1.0);

		vec3 out_rgb = (hcol * col_a + vec3(0.02, 0.02, 0.03) * dark_a * (1.0 - col_a)) * dim;
		float out_a = col_a + dark_a * (1.0 - col_a);
		if (out_a < 0.5 / 255.0) {
			discard;
		}
		gl_FragData[0] = vec4(out_rgb, out_a);
	} else if (pass_mode > 9.5) {
		vec2 p = v_texcoord1.xy;
		if (Mesh_Clipped(p) || Scene_At(p).a > 0.5 / 255.0) {
			discard;
		}
		// The lamps, the weather and the air that came over the 1x picture later, as a factor over the pixel and its neighbours.
		vec3 done = vec3(0.02, 0.02, 0.02);
		vec3 drawn = done;
		for (int k = 0; k < 5; ++k) {
			vec2 q = p + ((k == 0) ? vec2(0.0, 0.0) : ((k == 1) ? vec2(1.0, 0.0) : ((k == 2) ? vec2(-1.0, 0.0) : ((k == 3) ? vec2(0.0, 1.0) : vec2(0.0, -1.0)))));
			vec4 sc = Scene_At(q);
			if (sc.a < 0.5 / 255.0) {
				done += sc.rgb;
				drawn += texture2DLod(s_meshDrawn, (floor(q) + 0.5) * u_meshParams[5].xy, 0.0).rgb;
			}
		}
		vec3 more = Card_Bent(p) * clamp(done / drawn, vec3(0.0, 0.0, 0.0), vec3(1.15, 1.15, 1.15)) * u_meshParams[21].w;
		gl_FragData[0] = vec4(max(more, vec3(0.0, 0.0, 0.0)), 0.0);
	} else if (pass_mode > 8.5) {
		gl_FragData[0] = vec4(0.0, 0.0, 0.0, 0.0);
	} else if (pass_mode > 7.5) {
		gl_FragData[0] = vec4(0.0, 0.0, 0.0, Scene_At(v_texcoord1.xy).a);
	} else if (pass_mode > 6.5) {
		vec2 p = v_texcoord1.xy;
		vec2 e = 0.6 / u_meshParams[0].zw;
		bool drawn = Drawn_At(p) || Drawn_At(p + e) || Drawn_At(p - e) || Drawn_At(p + vec2(e.x, -e.y)) || Drawn_At(p + vec2(-e.x, e.y));
		if (!drawn || Scene_At(p).a > 0.5 / 255.0) {
			discard;
		}
		// Fill only the exposed fringe with its nearest uncovered texel.
		float nearest = 5.0;
		vec3 background = vec3_splat(0.0);
		for (int k = 0; k < 9; ++k) {
			float oy = floor(float(k) / 3.0 + 0.001);
			vec2 q = floor(p) + vec2(float(k) - oy * 3.0 - 1.0, oy - 1.0) + 0.5;
			float d2 = dot(q - p, q - p);
			if (d2 < nearest && !Drawn_At(q)) {
				vec4 sc = Scene_At(q);
				if (sc.a < 0.5 / 255.0) {
					nearest = d2;
					background = sc.rgb;
				}
			}
		}
		if (nearest >= 5.0) discard;
		gl_FragData[0] = vec4(background, 0.0);
	} else {
		// The screen pixel's own middle decides about the interface and the world in front, the same for every sample.
		vec2 tact_px = v_texcoord1.xy + u_meshParams[6].zw / u_meshParams[0].zw;
		if (Mesh_Clipped(tact_px) || Mesh_Sunk(v_texcoord1.z) || Mesh_Buried(v_texcoord1.xy - u_meshParams[0].xy, v_texcoord1.z, v_texcoord0) || Scene_At(tact_px).a > 0.5 / 255.0) {
			discard;
		}
		float own_key = u_meshParams[1].x - v_texcoord1.y - Mesh_Key_Lift(v_texcoord1.z) - u_meshParams[1].w
			- Mesh_Stacked(v_texcoord1.y - u_meshParams[0].y, v_texcoord1.w) - Mesh_Stacked_Clear(v_texcoord1.y - u_meshParams[0].y) - v_texcoord2.w;
		float world_z_key = texture2DLod(s_meshWorldDepth, (floor(tact_px) + 0.5) * u_meshParams[5].xy, 0.0).r * 65535.0;
		// Where a mesh is in front, this view's own depth decides, for all of them are drawn in it. The 1x depth would cut the part
		// behind along whole pixels of the 1x picture, and leave steps along the edge of the part in front.
		float test_key = (u_meshParams[23].w > 0.5) ? own_key : min(u_meshParams[1].y, own_key);
		if (world_z_key + 5.0 < test_key && !Drawn_At(tact_px)) {
			discard;
		}
		float whole = 1.0 - clamp(u_meshParams[16].z, 0.0, 1.0);	// A dissolving wreck shows the ground through it.
		if (pass_mode > 4.5) {
			gl_FragData[0] = Sample_Part(vec4(0.0, 0.0, 0.0, whole));
		} else {
			vec4 alb = texture2DBias(s_meshAlbedo, v_texcoord0, u_meshParams[9].w);
			vec4 msk = Mesh_Open(texture2DBias(s_meshMask, v_texcoord0, u_meshParams[9].w));
			Mesh_Shine(v_texcoord3.w, alb, msk);
			vec3 vpos = vec3(v_texcoord1.x, -v_texcoord1.y, v_texcoord1.w);
			vec3 vnorm_i = normalize(v_texcoord2.xyz);
			float side = Mesh_Side(vpos, vnorm_i);
			bool inside = Mesh_Inside(side);
			if (inside) {
				alb.rgb = MESH_INSIDE_PAINT;
				msk = MESH_INSIDE_MASK;
			}
			vec3 wnorm_i = normalize(v_normal) * side;
			vec4 lens;
			vec4 glass;
			vec3 shine;
			vec3 wash;
			Mesh_Lamps(v_texcoord1, wnorm_i, msk.r, lens, glass, shine, wash);
			vec2 place = v_texcoord1.xy - u_meshParams[0].xy;
			vec4 face;
			vec4 calm;
			float given;
			Mesh_Signs(place, face, calm, given, wash);
			vec3 glow = Mesh_Lamp_Paint(lens, glass, shine, alb, msk);
			float shadow_vis = Mesh_Shadow_Vis(v_texcoord1.xy, v_texcoord1.z, wnorm_i);
			vec3 bumped = wnorm_i;
			float metal = 0.0;
			vec3 lit;
			if (u_meshParams[11].x > 0.5) {
				vec4 detail = texture2DBias(s_meshDetail, v_texcoord0, u_meshParams[9].w);
				float weight = Mesh_Detail_Weight(v_texcoord0);
				bumped = Mesh_Detail_Normal(wnorm_i, vnorm_i * side, vpos, v_texcoord0, detail.rg, weight);
				metal = inside ? 0.0 : detail.b;
				lit = Mesh_Lit_Detail(bumped, alb, msk, metal, weight, v_texcoord1.z, shadow_vis);
			} else {
				lit = Mesh_Lit(wnorm_i, alb, msk, v_texcoord1.z, shadow_vis);
			}
			// The same surface without its fine texture, over about two pixels of the 1x picture.
			float blur = u_meshParams[9].w + log2(u_meshParams[0].z) + 1.0;
			vec4 broad_alb = texture2DBias(s_meshAlbedo, v_texcoord0, blur);
			vec4 broad_msk = Mesh_Open(texture2DBias(s_meshMask, v_texcoord0, blur));
			Mesh_Shine(v_texcoord3.w, broad_alb, broad_msk);
			if (inside) {
				broad_alb.rgb = MESH_INSIDE_PAINT;
				broad_msk = MESH_INSIDE_MASK;
			}
			vec3 bglow = Mesh_Lamp_Paint(lens, glass, shine, broad_alb, broad_msk);
			vec3 extra = Mesh_Paint(alb, msk) * wash;
			lit = max(min(lit + extra, vec3(1.0, 1.0, 1.0)), glow);
			vec3 fine = max(min(Mesh_Lit(wnorm_i, alb, msk, v_texcoord1.z, shadow_vis) + extra, vec3(1.0, 1.0, 1.0)), glow);
			vec3 broad = max(min(Mesh_Lit(wnorm_i, broad_alb, broad_msk, v_texcoord1.z, shadow_vis) + Mesh_Paint(broad_alb, broad_msk) * wash, vec3(1.0, 1.0, 1.0)), bglow);
			float nw = 0.0;
			float bnw = 0.0;
			vec3 emis_keep = (u_meshParams[16].x <= 0.0) ? max(Mesh_Paint(alb, msk) * (msk.g * 1.15 * u_meshParams[23].z), glow) : vec3(0.0, 0.0, 0.0);
			vec3 bemis_keep = (u_meshParams[16].x <= 0.0) ? max(Mesh_Paint(broad_alb, broad_msk) * (broad_msk.g * 1.15 * u_meshParams[23].z), bglow) : vec3(0.0, 0.0, 0.0);
			float unlit = 1.0 - max(lens.a, glass.a);
			if (u_meshParams[23].x > 0.5 && u_meshParams[23].y > 0.0 && u_meshParams[16].x <= 0.0) {
				vec3 ng = texture2DBias(s_meshNight, v_texcoord0, u_meshParams[9].w).rgb * unlit;
				nw = smoothstep(0.15, 0.60, max(ng.r, max(ng.g, ng.b))) * u_meshParams[23].y;
				vec3 night_lit = ng * nw;
				lit = max(lit, night_lit);
				fine = max(fine, night_lit);
				emis_keep = max(emis_keep, night_lit);
				vec3 bng = texture2DBias(s_meshNight, v_texcoord0, blur).rgb * unlit;
				bnw = smoothstep(0.15, 0.60, max(bng.r, max(bng.g, bng.b))) * u_meshParams[23].y;
				vec3 bnight_lit = bng * bnw;
				broad = max(broad, bnight_lit);
				bemis_keep = max(bemis_keep, bnight_lit);
			}
			if (u_meshSign[0].x > 0.5) {
				vec4 bface;
				float bgiven;
				Mesh_Signs_Broad(place, log2(max(u_meshParams[0].z, 1.0)) + 1.0, bface, bgiven);
				vec3 keep = emis_keep;
				float kept = nw;
				Mesh_Sign_Lay(calm, given, fine, keep, kept);
				Mesh_Sign_Lay(face, given, lit, emis_keep, nw);
				Mesh_Sign_Lay(bface, bgiven, broad, bemis_keep, bnw);
			}
			lit = Mesh_Burnt(lit, msk.r, v_texcoord3.xyz);
			fine = Mesh_Burnt(fine, msk.r, v_texcoord3.xyz);
			broad = Mesh_Burnt(broad, broad_msk.r, v_texcoord3.xyz);
			if (u_meshParams[16].x <= 0.0) {
				lit = Mesh_Shown(max(Mesh_Weather(lit, bumped, msk, metal, nw, place, v_texcoord3.xyz), emis_keep), emis_keep, msk.g);
				fine = Mesh_Shown(max(Mesh_Weather(fine, wnorm_i, msk, metal, nw, place, v_texcoord3.xyz), emis_keep), emis_keep, msk.g);
				broad = Mesh_Shown(max(Mesh_Weather(broad, wnorm_i, broad_msk, metal, bnw, place, v_texcoord3.xyz), bemis_keep), bemis_keep, broad_msk.g);
			}
			lit = Mesh_Overlay(lit, place, v_texcoord1.z);
			fine = Mesh_Overlay(fine, place, v_texcoord1.z);
			broad = Mesh_Overlay(broad, place, v_texcoord1.z);
			vec3 wide = clamp(lit + broad - fine, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
			if (u_meshParams[20].x > 0.0) {
				// As the world shows it at rest: the picture of the model alone holds the lines whole that are finer than a pixel.
				vec4 picture = texture2DLod(s_meshTile, v_texcoord1.xy * u_meshParams[20].x + u_meshParams[20].yz, 0.0);
				if (picture.a > 0.1) {
					lit = mix(lit, picture.rgb / picture.a, u_meshParams[20].w);
				}
			}
			lit = Later_Light(lit, wide, tact_px);
			gl_FragData[0] = Sample_Part(vec4(lit * whole, 0.0));
		}
	}
}
