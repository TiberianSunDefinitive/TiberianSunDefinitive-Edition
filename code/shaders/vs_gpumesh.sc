$input a_position, a_normal, a_texcoord0, a_texcoord1
$output v_texcoord0, v_normal, v_texcoord1, v_texcoord2, v_texcoord3

#include <bgfx_shader.sh>
#include "gpumesh_common.sh"
#include "treewind.sh"

// Up to 24 rigid/skinned bone matrices (3 rows = 3x4 affine matrix per node); shared with the shadow pass (fs_gpumesh.sc).
uniform vec4 u_meshNodes[72];
uniform vec4 u_meshLights[8];	// How brightly each of a building's own lights shines now (gpumesh.h Lights), four to a vector.

/*
 * What a plant's vertex does in its round besides moving, the whole part of a_texcoord1.w: 0 nothing, up to 399 its light swells and fades
 * (sixteenths of the round, then depth, width and whether it does so twice), 400 it is a stain on the ground, above that a corner of a mote
 * that lives for so many sixteenths of the round.
 */
float Plant_Shine(float code, float now)
{
	float kind = floor(code / 16.0) - 1.0;
	if (kind < 0.0) {
		return 1.0;
	}
	if (code > 399.5) {
		return (code < 400.5) ? -1.0 : 1.0;
	}
	float deep = 0.3 + 0.2 * (kind - 4.0 * floor(kind / 4.0));
	float step_of = floor(kind / 4.0);
	float wide = 0.21 + 0.145 * (step_of - 3.0 * floor(step_of / 3.0 + 0.01));
	float off = abs(fract((now - fract(code / 16.0)) * ((kind > 11.5) ? 2.0 : 1.0) + 0.5) - 0.5);
	return 1.0 - deep * (0.5 - 0.5 * cos(3.14159265 * min(off / wide, 1.0)));
}


// A mote is born where all its corners lie, grows, drifts along its way with a bend and shrinks away. corner: how far right and up, then the bend, px.
vec3 Plant_Mote(vec3 born, vec3 way, vec3 corner, float age)
{
	float size = (age < 1.0) ? smoothstep(0.0, 0.12, age) * (1.0 - smoothstep(0.55, 1.0, age)) : 0.0;
	vec2 path = vec2(1.41421356 * way.x, 0.86602540 * way.z);
	vec2 at = path * age + vec2(-path.y, path.x) / max(length(path), 0.01) * corner.z * 4.0 * age * (1.0 - age) + corner.xy * size;
	return born + vec3(vec2(0.70710678, 0.70710678) * at.x, 1.15470054 * at.y);
}


void main()
{
	float pass_mode = u_meshParams[1].z;
	bool in_water = abs(pass_mode - 11.0) < 0.5;
	if (in_water) {
		pass_mode = 0.0;
	}

	// Modes from 6 are flat: a_position is already a place in the view, and with mode 6 the height of the ground there (fs_gpumesh.sc).
	if (pass_mode > 5.5) {
		vec2 tact = a_position.xy;
		if (pass_mode > 6.5) {
			tact = u_meshParams[4].xy + (a_position.xy - u_meshParams[4].zw) / u_meshParams[0].zw;
		}
		vec4 quad_pos = mul(u_modelViewProj, vec4(a_position.xy, 0.0, 1.0));
		gl_Position = vec4(quad_pos.xy, 0.5 * quad_pos.w, quad_pos.w);
		v_texcoord0 = vec2(0.0, 0.0);
		v_normal = vec3(0.0, 0.0, 1.0);
		v_texcoord1 = vec4(tact, a_position.z, 0.0);
		v_texcoord2 = vec4(0.0, 0.0, 1.0, 0.0);
		v_texcoord3 = vec4(0.0, 0.0, 0.0, 1.0);
	} else {
		vec4 r0;
		vec4 r1;
		vec4 r2;
		vec4 lp = vec4(a_position, 1.0);
		vec3 ln = a_normal;
		float tie_bias = 0.0;
		float shine = 1.0;
		bool skinned = u_meshParams[12].z < -0.5;
		if (skinned) {
			// 4-bone linear blend skinning: dominant bone in a_texcoord0.z, weight w0 in a_texcoord1.w,
			// secondary bones + weights packed as floor(c) + fract(c) in a_texcoord1.xyz (w1..w3 <= 0.5).
			int b0 = int(a_texcoord0.z + 0.5) * 3;
			float f1 = floor(a_texcoord1.x + 1.0e-5);
			float f2 = floor(a_texcoord1.y + 1.0e-5);
			float f3 = floor(a_texcoord1.z + 1.0e-5);
			int b1 = int(f1) * 3;
			int b2 = int(f2) * 3;
			int b3 = int(f3) * 3;
			float w0 = a_texcoord1.w;
			float w1 = max(a_texcoord1.x - f1, 0.0);
			float w2 = max(a_texcoord1.y - f2, 0.0);
			float w3 = max(a_texcoord1.z - f3, 0.0);
			r0 = u_meshNodes[b0 + 0] * w0 + u_meshNodes[b1 + 0] * w1 + u_meshNodes[b2 + 0] * w2 + u_meshNodes[b3 + 0] * w3;
			r1 = u_meshNodes[b0 + 1] * w0 + u_meshNodes[b1 + 1] * w1 + u_meshNodes[b2 + 1] * w2 + u_meshNodes[b3 + 1] * w3;
			r2 = u_meshNodes[b0 + 2] * w0 + u_meshNodes[b1 + 2] * w1 + u_meshNodes[b2 + 2] * w2 + u_meshNodes[b3 + 2] * w3;
		} else {
			int base = int(a_texcoord0.z + 0.5) * 3;
			r0 = u_meshNodes[base + 0];
			r1 = u_meshNodes[base + 1];
			r2 = u_meshNodes[base + 2];

			// Buildings have no track belts; a_texcoord1.w is the number of the vertex's light, 0 none, and the coplanar depth tie-breaker (key units).
			if (u_meshParams[23].w > 0.5 && u_meshParams[12].z <= 0.0) {
				tie_bias = fract(a_texcoord1.w);
				float light = floor(a_texcoord1.w) - 1.0;
				if (light > -0.5) {
					float row = floor(light * 0.25);
					vec4 four = u_meshLights[int(row)];
					float at = light - 4.0 * row;
					shine = (at < 0.5) ? four.x : ((at < 1.5) ? four.y : ((at < 2.5) ? four.z : four.w));
				}
			}
			if (u_meshParams[12].z > 0.0) {
				// A living plant's round (gpumesh.cpp, Prepare_Mesh); all 0 for any other.
				tie_bias = 0.0;
				float code = floor(a_texcoord1.w);
				shine = Plant_Shine(code, u_meshParams[10].w);
				if (code > 400.5) {
					lp.xyz = Plant_Mote(lp.xyz, a_texcoord1.xyz, a_normal, fract(u_meshParams[10].w - a_texcoord1.w) * 16.0 / (code - 400.0));
					ln = vec3(0.61237244, -0.61237244, 0.5);
				} else {
					lp.xyz += a_texcoord1.xyz * sin(6.2831853 * fract(u_meshParams[10].w + a_texcoord1.w));
				}
				lp.xyz = Tree_Wind(lp.xyz, u_meshParams[12]);
			} else if (u_meshParams[23].w > 0.5) {
				// Buildings reuse the belt pair for a signed cloth node (one-based) and wave phase.
				float cloth = u_meshParams[12].x;
				if (abs(abs(cloth) - (a_texcoord0.z + 1.0)) < 0.5) {
					float along = clamp((lp.x - 0.85) / 23.5, 0.0, 1.0);
					if (cloth < 0.0) {
						along = clamp((a_texcoord0.y - 0.503) / 0.494, 0.0, 1.0);
					}
					float angle = u_meshParams[12].y - 7.5 * along + 0.08 * lp.z;
					float wave = sin(angle) + 0.26 * sin(2.0 * angle + 0.8);
					lp.y += (cloth < 0.0 ? 0.65 : 1.45) * along * wave;
					lp.z += 0.24 * along * cos(angle);
				}
			} else {
				float phase = mix(u_meshParams[12].y, u_meshParams[12].x, a_texcoord1.w);
				lp.xyz += a_texcoord1.xyz * phase;
				if (u_meshParams[12].w < -0.5) {
					shine = 1.0 + a_texcoord1.w;	// How far an animal's skin has parted here (Mesh_Shine).
				}
			}
		}
		vec3 wpos = vec3(dot(r0, lp), dot(r1, lp), dot(r2, lp));
		vec3 wnorm_raw = vec3(
			dot(r0.xyz, ln),
			dot(r1.xyz, ln),
			dot(r2.xyz, ln)
		);
		float wn_len = length(wnorm_raw);
		vec3 wnorm = (wn_len > 1.0e-5) ? (wnorm_raw / wn_len) : vec3(0.0, 0.0, 1.0);

		// Exact match to Get_Isometric_View_Matrix() = Rotate_X(-60 deg) * Rotate_Z(-45 deg), Y flipped to screen down.
		float rx = 0.70710678 * (wpos.x + wpos.y);
		float ry = 0.70710678 * (-wpos.x + wpos.y);
		float vx = rx;
		float vy = 0.5 * ry + 0.86602540 * wpos.z;
		float vz = -0.86602540 * ry + 0.5 * wpos.z;

		// View-space normal (x right, y up, z toward camera) matching VoxelTc::Normal_Code.
		float nrx = 0.70710678 * (wnorm.x + wnorm.y);
		float nry = 0.70710678 * (-wnorm.x + wnorm.y);
		vec3 vnorm = normalize(vec3(
			nrx,
			0.5 * nry + 0.86602540 * wnorm.z,
			-0.86602540 * nry + 0.5 * wnorm.z
		));

		if (u_meshParams[23].w > 0.5 && u_meshParams[16].x > 0.0 && vnorm.z < 0.0) {
			tie_bias -= 0.3;	// A falling building shows both sides of its walls: the back of one lies behind the front of another in its place.
		}

		// Tactical 1x pixel coordinates.
		vec2 tact_px = vec2(u_meshParams[0].x + vx, u_meshParams[0].y - vy);

		// Target coordinates: tactical pixels in the world passes, magnified and moved by the sample's offset in VIEW_ZOOM; in a picture of its own likewise.
		vec2 out_px = tact_px;
		if (pass_mode > 2.5) {
			out_px = u_meshParams[4].zw + (tact_px - u_meshParams[4].xy) * u_meshParams[0].zw + u_meshParams[6].zw;
		}
		if (in_water) {
			out_px.y = u_meshParams[0].y - 0.5 * ry + 0.86602540 * wpos.z;	// As far below its ground as it stands above it.
		}

		// Hardware depth in VIEW_ZOOM: the depth key of the world passes (smaller = nearer), so that machines sort against each
		// other as they do there, kept to this sample's slab of the range. The world passes write gl_FragDepth.
		float ndc_z = 0.5;
		if (pass_mode > 2.5) {
			float key = u_meshParams[15].x - 0.57735027 * vz - Mesh_Stacked(-vy, vz) - tie_bias;
			if (u_meshParams[12].w > 0.5 && u_meshParams[12].z == 0.0) {
				// Upright (gpumesh.h): as Mesh_Key_Lift has it, from the row of the ground straight under it.
				key = u_meshParams[15].x + 0.5 * ry + 0.86602540 * wpos.z - Mesh_Key_Lift(wpos.z) - tie_bias;
			}
			ndc_z = clamp(0.5 + key * u_meshParams[15].y, 0.02, 0.98) * u_meshParams[8].x + u_meshParams[8].y;
		}
		vec4 clip_pos = mul(u_modelViewProj, vec4(out_px, 0.0, 1.0));
		gl_Position = vec4(clip_pos.xy, ndc_z * clip_pos.w, clip_pos.w);

		v_texcoord0 = a_texcoord0.xy;
		v_normal = wnorm;
		v_texcoord1 = vec4(tact_px.x, tact_px.y, wpos.z, vz);
		v_texcoord2 = vec4(vnorm.x, vnorm.y, vnorm.z, tie_bias);
		// The place on the part itself, which a wreck's soot keeps to; each part has its own. Then how brightly a plant's or a building's light shines there now.
		v_texcoord3 = vec4(skinned ? a_position : (a_position + vec3(17.3, 9.1, 0.0) * floor(a_texcoord0.z + 0.5)), shine);
	}
}
