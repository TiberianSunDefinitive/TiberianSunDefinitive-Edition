$input v_texcoord0, v_normal, v_texcoord1, v_texcoord2, v_texcoord3

#include <bgfx_shader.sh>
#include "gpumesh_common.sh"
#include "gpumesh_shadow.sh"

// The meshes in the 1x world: depth, colour, material G-buffer and the shadow on the ground.
SAMPLER2D(s_meshAlbedo, 0);
SAMPLER2D(s_meshMask,   1);
SAMPLER2D(s_meshDetail, 5);	// Only with u_meshParams[11].x.
SAMPLER2D(s_meshDrawn,  6);	// Modes 1 (reveal) and 13 read world depth, mode 2 battlefield colour, mode 6 terrain depth, mode 10 the pictures and mode 12 how near what they show is.
SAMPLER2D(s_meshNight,  7);	// Building night window emission map, only with u_meshParams[23].x; with u_meshParams[20].x in modes 0, 2 and 12 the models' own pictures.

// Shadow pass only: per part of the model, the shadow outline's main axis (cos, sin), then the middles and the half widths of its
// extent along that axis and the ones 45, 90 and 135 degrees from it (screen px from the draw point).
uniform vec4 u_meshNodes[72];

#include "gpumesh_world.sh"

// Octahedral 15x15 view-normal encoding matching voxtc.h VoxelTc::Normal_Code (1..225).
float Encode_View_Normal(vec3 n)
{
	float s = abs(n.x) + abs(n.y) + abs(n.z);
	if (s < 1.0e-5) {
		return 0.0;
	}
	vec2 o = n.xy / s;
	if (n.z < 0.0) {
		o = (vec2(1.0, 1.0) - abs(o.yx)) * vec2(o.x >= 0.0 ? 1.0 : -1.0, o.y >= 0.0 ? 1.0 : -1.0);
	}
	float ix = clamp(floor((o.x * 0.5 + 0.5) * 14.0 + 0.5), 0.0, 14.0);
	float iy = clamp(floor((o.y * 0.5 + 0.5) * 14.0 + 0.5), 0.0, 14.0);
	return 1.0 + iy * 15.0 + ix;
}

// The picture of the machine at a place, its colour times its cover. fs_gpumesh_zoom.sc reads it the same way.
vec4 Card_Tile(vec2 p)
{
	return texture2DLod(s_meshDrawn, p * u_meshParams[20].x + u_meshParams[20].yz, 0.0);
}

vec4 Card_One(vec2 p)
{
	float o = u_meshParams[19].w;
	vec4 c = 0.25 * (Card_Tile(p + vec2(-o, -o)) + Card_Tile(p + vec2(o, -o)) + Card_Tile(p + vec2(-o, o)) + Card_Tile(p + vec2(o, o)));
	float share = u_meshParams[19].x;
	if (share > 0.995) {
		return (c.a < 0.5) ? vec4(0.0, 0.0, 0.0, 0.0) : vec4(c.rgb / c.a, 1.0);
	}
	return c * share;
}

// Signed distance from the union of the parts' outlines: one even layer however many parts overlap.
float Shadow_Distance(vec2 p)
{
	float best = 1.0e4;
	for (int i = 0; i < 24; ++i) {
		if (float(i) < u_meshParams[10].z) {
			vec2 axis = u_meshNodes[i * 3].xy;
			float u = dot(p, axis);
			float v = dot(p, vec2(-axis.y, axis.x));
			vec4 along = vec4(u, (u + v) * 0.70710678, v, (v - u) * 0.70710678);
			vec4 d = abs(along - u_meshNodes[i * 3 + 1]) - u_meshNodes[i * 3 + 2];
			best = min(best, max(max(d.x, d.y), max(d.z, d.w)));
		}
	}
	return best;
}

// What the picture of the model alone (fs_gpumesh_tile.sc) has in this pixel: its colour times the share of the pixel it covers, and that share.
vec4 Own_Picture(vec2 tact_px)
{
	return texture2DLod(s_meshNight, tact_px * u_meshParams[20].x + u_meshParams[20].yz, 0.0);
}

/*
 * The model's colour from that. The picture took several samples of the pixel: a groove narrower than a pixel is a fine line there and no
 * row of dots. Where next to none of them lay on the model the pixels beside it tell.
 */
vec3 Smooth_Colour(vec4 picture, vec2 tact_px, vec2 uv)
{
	vec4 c = picture;
	if (c.a < 0.1) {
		vec2 at = tact_px * u_meshParams[20].x + u_meshParams[20].yz;
		c = vec4(0.0, 0.0, 0.0, 0.0);
		for (int k = 0; k < 9; ++k) {
			float oy = floor(float(k) / 3.0 + 0.001);
			c += texture2DLod(s_meshNight, at + vec2(float(k) - oy * 3.0 - 1.0, oy - 1.0) * u_meshParams[20].w, 0.0);
		}
	}
	vec3 colour = c.rgb / max(c.a, 0.1);
	if (c.a < 0.1) {
		colour = Mesh_Paint(texture2DLod(s_meshAlbedo, uv, 2.0), texture2DLod(s_meshMask, uv, 2.0)) * u_meshParams[2].rgb;
	}
	return colour;
}

/*
 * Mode 11: what the water shows of a bridge. It is seen from below there: a face that looks down has its own paint, and where one would
 * see the back of a face that looks up there is concrete. Both lie in the shade.
 */
vec3 Water_Colour(vec3 colour, vec3 n, vec2 uv)
{
	vec3 paint = texture2DBias(s_meshAlbedo, uv, u_meshParams[9].w).rgb;
	float open = texture2DBias(s_meshMask, uv, u_meshParams[9].w).a;
	if (n.z > -0.5) {
		if (dot(n, vec3(0.6123724, -0.6123724, -0.5)) > -0.02) {
			return colour;
		}
		paint = vec3(0.43, 0.42, 0.40);
		open = 0.8;
	}
	return paint * u_meshParams[2].rgb * (0.8 * mix(0.5, 1.0, open));
}

/*
 * Whether the model's edge is left to its picture here: within the box in u_meshParams[19], outside which another model goes on. at:
 * tactical px from the draw point, z: mesh units above it.
 */
bool Edge_Drawn(vec2 at, float z)
{
	float sum = 0.70710678 * at.x;
	float off = 1.41421356 * (at.y + 0.86602540 * z);
	vec2 place = vec2(sum + off, sum - off);
	return all(greaterThan(vec4(place, u_meshParams[19].zw), vec4(u_meshParams[19].xy, place)));
}

// The depth of a pixel of it: the ground row in quarters, and in sixteenths of a quarter the level of its ground (fs_waterfx.sc Bridge_Copy).
float Water_Depth(float key)
{
	return clamp((floor(key * 4.0) + (u_meshParams[2].w + 0.5) / 16.0) / 262140.0, 0.0, 1.0);
}

// Project onto the four-level hill so the soil continues across the curved shoulders of the roof.
float Roof_Cover(vec2 at)
{
	float across = at.x * u_meshParams[28].w / 48.0;
	float row = (at.y + 48.0) / 24.0;
	vec2 p = vec2(row - across, row + across);
	if (p.y < -0.25) return 0.0;
	if (p.y > 0.45) return 1.0;
	float soil = 0.26 * (Mesh_Noise(p * 2.7 + vec2(3.7, 8.2)) - 0.5)
		+ 0.14 * (Mesh_Noise(p * 7.3) - 0.5) + 0.10 * (Mesh_Noise(p * 18.0) - 0.5);
	float edge = 0.06 + 0.10 * smoothstep(0.85, 1.65, abs(p.x)) + soil;
	return smoothstep(-0.25, 0.45, p.y) * 0.22 + 0.78 * smoothstep(max(-0.25, edge - 0.18), min(0.45, edge + 0.18), p.y);
}

// The upper band folds back into the hill. Dry talus also settles into the lower ground.
float Rock_Cover(float band, vec3 local, bool dry)
{
	float foot = dry ? local.z : 8.0;
	if (band >= 0.15 && foot >= 5.0) return 1.0;
	vec2 p = local.xy / 33.941125;
	float edge = 0.64 * Mesh_Noise(p * 4.5) + 0.36 * Mesh_Noise(p * 19.0);
	float soil = smoothstep(0.014, 0.115, band + (edge - 0.5) * 0.065);
	float toe = smoothstep(-0.5, 4.6, foot + (edge - 0.5) * 2.6);
	return soil * toe;
}

void main()
{
	gl_FragData[1] = vec4(0.0, 0.0, 0.0, 0.0);
	vec2 tact_px = v_texcoord1.xy;
	if (u_meshParams[1].z > 12.5) {
		// Mode 13: snapshot terrain-only world depth (R32F, 1:1 with _RtWorldDepth) after VIEW_WORLD.
		vec2 td_uv = tact_px * u_meshParams[5].xy;
		if (u_meshParams[5].z > 0.5) {
			td_uv.y = 1.0 - td_uv.y;
		}
		float d = texture2DLod(s_meshDrawn, td_uv, 0.0).r;
		gl_FragDepth = 0.5;
		gl_FragData[0] = vec4(d, 0.0, 0.0, 1.0);
		return;
	}
	bool in_water = abs(u_meshParams[1].z - 11.0) < 0.5;
	if (in_water ? (v_texcoord1.z < 0.0) : Mesh_Clipped(tact_px)) {
		discard;
	}
	float pass_mode = in_water ? 0.0 : u_meshParams[1].z;
	// The leaf cutout must agree across colour and depth, including the zoom redraw.
	if (pass_mode < 5.5 && u_meshParams[12].z > 0.0 && Plant_Cut(texture2DBias(s_meshAlbedo, v_texcoord0, u_meshParams[9].w).a, v_texcoord3.w, tact_px - u_meshParams[0].xy)) {
		discard;
	}
	if (pass_mode < 5.5 && Mesh_Lod_Dither_Clip(gl_FragCoord.xy, u_meshParams[16].w)) {
		discard;
	}
	bool reveal_buried = pass_mode > 0.5 && pass_mode < 1.5 && u_meshParams[21].y > 0.5;
	if (pass_mode < 5.5 && (Mesh_Sunk(v_texcoord1.z) || (!reveal_buried && Mesh_Buried(tact_px - u_meshParams[0].xy, v_texcoord1.z, v_texcoord0)))) {
		discard;
	}

	// Only what an animal has under the water it swims in: the water shows through, more the deeper it hangs. gpumesh.cpp Submit_Under_Water.
	float under = 1.0;
	if (pass_mode < 5.5 && u_meshParams[12].w < -3.5) {
		if (v_texcoord1.z >= 0.0) {
			discard;
		}
		under = (-4.0 - u_meshParams[12].w) * 0.80 * exp(v_texcoord1.z / 5.43);
	}

	// Exact match to gpu_voxels.md section 10: ground row key less 4/3 of screen height lift.
	float lift_units = 1.15470054 * v_texcoord1.z;
	float own_key = u_meshParams[1].x - (in_water ? tact_px.y - 0.5 : floor(tact_px.y)) - Mesh_Key_Lift(v_texcoord1.z) - u_meshParams[1].w;
	if (pass_mode < 5.5) {
		own_key -= Mesh_Stacked(tact_px.y - u_meshParams[0].y, v_texcoord1.w) + Mesh_Stacked_Clear(tact_px.y - u_meshParams[0].y) + v_texcoord2.w;
	}
	float colour_key = (u_meshParams[8].z > 0.5) ? own_key : min(u_meshParams[1].y, own_key);

	if (pass_mode > 11.5) {
		/*
		 * Mode 12: a model's outline from its picture, in each pixel as much of it as it covers there. It goes over what lies behind the
		 * model and leaves no depth, half a row nearer than it is, for the height is the mean of what the pixel shows of it. One that others
		 * go on from (u_meshParams[19].x) is no nearer than it is: its end would cover the road of the next. The colour
		 * draw that follows leaves these pixels out, except where another model goes on (gpumesh.h, Ends). Where the model fills the
		 * pixel it is drawn too: the colour draw goes over it, but for a crack between two faces.
		 */
		// The colour pass needs the unpainted ground behind the blend.
		if (u_meshParams[28].w != 0.0 && Roof_Cover(tact_px - u_meshParams[0].xy) < 1.0) discard;
		vec4 picture = Own_Picture(tact_px);
		if (picture.a < 0.02) {
			discard;
		}
		float lift = texture2DLod(s_meshDrawn, tact_px * u_meshParams[20].x + u_meshParams[20].yz, 0.0).r / picture.a;
		float key = u_meshParams[1].x - floor(tact_px.y) - lift - u_meshParams[1].w - u_meshParams[19].x;
		gl_FragDepth = clamp((((u_meshParams[8].z > 0.5) ? key : min(u_meshParams[1].y, key)) + 0.25) / 65535.0, 0.0, 1.0);
		gl_FragData[0] = picture;
		gl_FragData[1] = vec4(0.0, 0.0, 0.0, picture.a);
	} else if (pass_mode > 9.5) {
		// Mode 10: a cloaked or digging machine's picture, laid into the world by its rows.
		vec4 c = Card_One(tact_px);
		if (c.a < 0.5 / 255.0) {
			discard;
		}
		gl_FragDepth = clamp((Card_Key(tact_px.y - 0.5) + 0.25) / 65535.0, 0.0, 1.0);
		gl_FragData[0] = c;
		gl_FragData[1] = vec4(0.0, 0.0, 0.0, c.a);
	} else if (pass_mode > 5.5) {
		// Mode 6: the shadow uses the ground row and the caster-specific bias, draped per-pixel
		// onto the terrain-only depth snapshot (VIEW_TERRAIN_DEPTH) across slopes while preserving
		// vertical foreground cliff occlusion and elevated bridge decks (meshshadow.h Drape_Depth), or laid on
		// the ground's own faces (shadowground.h), which come without that snapshot.
		// The shadow map is right at any height: read from it, it lies on whatever ground is seen here.
		bool mapped = u_meshParams[23].w > 0.5 && u_meshShadow[3].x > 0.5;
		vec2 p = tact_px - u_meshParams[0].xy;
		float flat_key = u_meshParams[1].x - floor(tact_px.y);
		float near_bias = u_meshParams[1].w;
		float over = 0.0;
		bool has_td = false;
		bool draped = false;
		if (u_meshParams[5].w > 0.5) {
			vec2 td_uv = tact_px * u_meshParams[5].xy;
			if (u_meshParams[5].z > 0.5) {
				td_uv.y = 1.0 - td_uv.y;
			}
			float td_raw = texture2DLod(s_meshDrawn, td_uv, 0.0).r;
			if (td_raw < 0.999) {
				has_td = true;
				float terrain_key = td_raw * 65535.0 - 0.25;
				float delta_h = flat_key - terrain_key;
				float ax = abs(p.x);
				float max_climb = min(
					5.0 + 0.58 * ax + 1.08 * max(p.y, 0.0) + 0.55 * max(-p.y, 0.0),
					max(u_meshParams[15].w, 16.0));
				float max_drop = min(6.0 + 0.58 * ax + 1.08 * max(-p.y, 0.0) + 0.55 * max(p.y, 0.0), 30.0);
				if (mapped || (delta_h >= -max_drop && delta_h <= max_climb)) {
					draped = true;
					own_key = terrain_key - near_bias;
					over = delta_h * 1.15470054;
				}
			}
		}
		if (u_meshParams[5].w > 1.5 && !draped) {
			discard;		// What stands on the road of a model throws its own on bare ground alone.
		}
		if (!has_td) {
			vec3 n = u_meshParams[15].xyz;
			if (n.z > 0.0) {
				// Fallback when terrain depth is unavailable: slope plane through the draw point, clamped.
				over = clamp(-(0.70710678 * p.x * (n.x + n.y) + 1.41421356 * p.y * (n.x - n.y)) / max(n.z + 1.22474487 * (n.x - n.y), 0.2), -24.0, 24.0);
				own_key -= max(0.86602540 * over, 1.15470054 * over);
			} else {
				// On the ground's own faces, keyed as the ground there: the outline lies level, and has what falls here farther along the light (shadowground.h).
				over = v_texcoord1.z;
				own_key += 0.28867513 * over;
				p += n.xy * over;
			}
		}
		float cover = 0.0;
		if (mapped) {
			cover = Mesh_Ground_Shadow(tact_px, over);
			if (cover <= 0.004) {
				discard;
			}
		} else {
			cover = clamp(0.5 - Shadow_Distance(p) / max(u_meshParams[10].y, 0.01), 0.0, 1.0);
			if (cover <= 0.0) {
				discard;
			}
		}
		gl_FragDepth = clamp((own_key + 0.25) / 65535.0, 0.0, 1.0);
		gl_FragData[0] = vec4(0.0, 0.0, 0.0, u_meshParams[10].x * cover);
	} else if (pass_mode > 0.5 && pass_mode < 1.5 && u_meshParams[19].w < -50.0) {
		// A selected unit's flat shape for the line round it (GpuMesh_Submit_Select): its colour and its place in the order.
		float place = -u_meshParams[19].w - 100.0;
		gl_FragDepth = 1.0 - place / 256.0;
		gl_FragData[0] = vec4(u_meshParams[19].xyz, place / 255.0);
	} else if (pass_mode > 0.5 && pass_mode < 1.5) {
		// Mode 1: World depth-only prepass (exact VoxDepth DepthPass semantics). With an outline from the picture it marks the pixels as well.
		gl_FragDepth = clamp((own_key + 0.25) / 65535.0, 0.0, 1.0);
		gl_FragData[0] = vec4(0.0, 0.0, 0.0, u_meshParams[2].w);
		if (u_meshParams[23].w > 0.5 && u_meshParams[18].y > 0.5) {
			// A hole in the ground (GpuMesh_Submit_Openings): what of the building lies in it takes the ground's depth away.
			if (v_texcoord1.z > -0.05) {
				discard;
			}
			gl_FragDepth = 1.0;
		}
		if (u_meshParams[5].w > 0.5) {
			vec4 look = u_meshParams[20];
			float fade = 1.0;
			if (u_meshParams[21].x < 0.5) {
				vec2 reveal_uv = tact_px * u_meshParams[5].xy;
				if (u_meshParams[5].z > 0.5) reveal_uv.y = 1.0 - reveal_uv.y;
				float scene_key = texture2DLod(s_meshDrawn, reveal_uv, 0.0).r * 65535.0;
				// By the key the colour was tested with: the far half shows through what only its own key lies behind.
				fade = smoothstep(look.x, look.x + look.y, colour_key + 0.25 - scene_key);
				if (u_meshParams[21].y > 0.5) {
					float plane_dist = dot(u_meshParams[17].xyz, vec3(tact_px - u_meshParams[0].xy, v_texcoord1.z)) + u_meshParams[17].w;
					fade = max(fade, smoothstep(0.0, 4.0, -plane_dist));
				}
			}
			vec3 normal_view = normalize(v_texcoord2.xyz);
			float rim = 1.0 - smoothstep(0.05, 0.55, abs(normal_view.z));
			float relief = clamp(0.48 + 0.65 * dot(normal_view, vec3(-0.42, 0.58, 0.70)), 0.28, 1.12);
			float alpha = fade * u_meshParams[19].w * mix(look.z, look.w, rim);
			if (alpha < 0.5 / 255.0) {
				discard;
			}
			vec3 tint = u_meshParams[19].rgb * relief + vec3_splat(0.22 * rim);
			gl_FragData[0] = vec4(min(tint, vec3_splat(1.0)) * alpha, alpha);
		}
	} else if (pass_mode > 1.5) {
		// Mode 2: Material G-buffer pass (VIEW_MATERIAL, fs_gpusprite.sc vehicle encoding).
		vec3 vnorm_i = normalize(v_texcoord2.xyz);
		float side = Mesh_Side(vec3(v_texcoord1.x, -v_texcoord1.y, v_texcoord1.w), vnorm_i);
		vec3 wnorm_i = normalize(v_normal) * side;
		vnorm_i *= side;
		float vcode = Encode_View_Normal(vnorm_i);
		float enc = clamp(floor(lift_units * 64.0 + 32768.0 + 0.5), 0.0, 65535.0);
		float hi = floor(enc / 256.0);
		float lo = enc - hi * 256.0;
		vec4 msk = vec4(0.0, 0.0, 0.5, 1.0);
		vec3 bumped_w = wnorm_i;
		float metal = 0.0;
		float weight = 0.0;
		if (u_meshParams[10].x > 0.5 || u_meshParams[23].w > 0.5) {
			msk = Mesh_Open(texture2DBias(s_meshMask, v_texcoord0, u_meshParams[9].w));
			if (u_meshParams[11].x > 0.5) {
				vec4 detail = texture2DBias(s_meshDetail, v_texcoord0, u_meshParams[9].w);
				weight = Mesh_Detail_Weight(v_texcoord0);
				bumped_w = Mesh_Detail_Normal(wnorm_i, vnorm_i, vec3(v_texcoord1.x, -v_texcoord1.y, v_texcoord1.w), v_texcoord0, detail.rg, weight);
				metal = detail.b;
			}
		}
		bool inside = Mesh_Inside(side);
		if (inside) {
			msk = MESH_INSIDE_MASK;
			metal = 0.0;
		}
		float over = 0.0;
		if (u_meshParams[10].x > 0.5) {
			// Anything drawn over the mesh since, in what the picture holds instead of the mesh's own colour.
			vec3 own;
			if (u_meshParams[20].x > 0.0) {
				own = Smooth_Colour(Own_Picture(tact_px), tact_px, v_texcoord0);
			} else {
				vec4 alb = texture2DBias(s_meshAlbedo, v_texcoord0, u_meshParams[9].w);
				if (inside) {
					alb.rgb = MESH_INSIDE_PAINT;
				}
				own = World_Colour_Lit(v_texcoord0, wnorm_i, bumped_w, alb, msk, metal, weight, v_texcoord1, v_texcoord3);
			}
			vec3 off = abs(texture2DLod(s_meshDrawn, tact_px * u_meshParams[5].xy, 0.0).rgb - own);
			over = floor(15.0 * smoothstep(0.012, 0.10, max(off.r, max(off.g, off.b))) + 0.5);
		}
		gl_FragDepth = clamp((colour_key + 0.25) / 65535.0, 0.0, 1.0);
		if (u_meshParams[23].w > 1.5) {
			// A large crystal in a Tiberium field has the field's mark (fs_tibmodels.sc): by night the lamps and the haze spare what shines by itself. w is 2 + how far it is night.
			float spared = (u_meshParams[23].w - 2.0) * Crystal_Share(msk.g) * (1.0 - over / 15.0);
			gl_FragData[0] = vec4((128.0 + over) / 255.0, 129.0 / 255.0, spared, 31.0 / 255.0);
		} else if (u_meshParams[23].w > 0.5) {
			vec3 vn = World_To_View_Normal(bumped_w);
			vn.z = max(vn.z, 0.02);
			vn = normalize(vn);
			float nx = clamp(floor(vn.x * 127.0 + 128.0 + 0.5), 0.0, 255.0);
			float ny = clamp(floor(vn.y * 127.0 + 128.0 + 0.5), 0.0, 255.0);
			float ao_v = clamp(msk.a * Mesh_Contact_AO(bumped_w, v_texcoord1.z), 0.0, 1.0);
			float rough = clamp(msk.b, 0.08, 0.95);
			float spec_v = clamp((1.0 - rough) * mix(0.60, 1.0, metal), 0.0, 1.0);
			if (u_meshParams[24].x > 0.005) {
				float up_wet = smoothstep(0.35, 0.85, bumped_w.z) * mix(0.25, 1.0, smoothstep(0.35, 0.95, msk.a));
				spec_v = max(spec_v, 0.45 * u_meshParams[24].x * up_wet);
			}
			float ao_q = clamp(floor(ao_v * 15.0 + 0.5), 0.0, 15.0);
			float spec_q = clamp(floor(spec_v * 15.0 + 0.5), 0.0, 15.0);
			float gb_b = ao_q * 16.0 + spec_q;
			float mark = MESH_MATERIAL + ((u_meshParams[19].w > 0.5) ? 2.0 * min(over, 14.0) + 1.0 : 2.0 * over);
			gl_FragData[0] = vec4(nx / 255.0, ny / 255.0, gb_b / 255.0, mark / 255.0);
		} else {
			gl_FragData[0] = vec4(vcode / 255.0, hi / 255.0, lo / 255.0, (MESH_MATERIAL + 2.0 * over) / 255.0);
		}
	} else {
		gl_FragDepth = clamp((colour_key + 0.25) / 65535.0, 0.0, 1.0);
		vec3 colour;
		if (u_meshParams[20].x > 0.0) {
			vec4 picture = Own_Picture(tact_px);
			if (picture.a >= 0.02 && picture.a < MESH_WHOLE && Edge_Drawn(tact_px - u_meshParams[0].xy, v_texcoord1.z)) {
				discard;	// Mode 12 has drawn it.
			}
			colour = Smooth_Colour(picture, tact_px, v_texcoord0);
		} else {
			colour = World_Colour(v_texcoord0, normalize(v_normal), normalize(v_texcoord2.xyz), v_texcoord1, v_texcoord3);
		}
		float alpha = (u_meshParams[12].w < -3.5) ? under : u_meshParams[2].w;
		if (u_meshParams[28].w > 1.5) {
			alpha = Rock_Cover(v_texcoord0.y, v_texcoord3.xyz, u_meshParams[28].w < 2.5);
		} else if (u_meshParams[28].w != 0.0) {
			alpha = Roof_Cover(tact_px - u_meshParams[0].xy);
		}
		gl_FragData[0] = vec4(colour, alpha);
		gl_FragData[1] = vec4(0.0, 0.0, 0.0, under);
		if (in_water) {
			gl_FragDepth = Water_Depth(own_key);
			gl_FragData[0] = vec4(Water_Colour(colour, normalize(v_normal), v_texcoord0), MESH_MIRROR_ALPHA);
		}
	}
}
