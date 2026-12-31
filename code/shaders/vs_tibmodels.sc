$input a_position, a_normal, a_texcoord0, i_data0, i_data1, i_data2, i_data3
$output v_texcoord0, v_normal, v_texcoord1, v_texcoord2, v_texcoord3, v_texcoord4, v_texcoord5

#include <bgfx_shader.sh>
#include "gpumesh_common.sh"
#include "veins3d.sh"

/*
 * The cells of a Tiberium field (tibmodels.h), one instance each. The projection and the depth of the zoom pass are those of
 * vs_gpumesh.sc; the ground under a cell, the turn and the growth those of tibmodelsmath.h.
 *
 * a_texcoord0: uv, the growth stage the piece begins to show at, the highest point of all pieces of that stage.
 * i_data0: draw point (tactical px), depth offset of the cell's draw, the stage shown (between two while it changes)
 * i_data1: the ground's height at the cell's top, right, bottom and left corner over the draw point
 * i_data2: quarter turns, the cell's own share of the glow, what moves the weather's grain
 * i_data3: the light of the ground there as a share of noon's; only for the veins
 */

// The ground's height under a place of the cell (mesh axes); past its edge that of the edge.
float Ground(vec4 corner, vec2 at)
{
	vec2 uv = clamp(vec2(0.5, 0.5) + vec2(at.x, -at.y) / 33.94112550, vec2(0.0, 0.0), vec2(1.0, 1.0));
	return mix(mix(corner.x, corner.y, uv.x), mix(corner.w, corner.z, uv.x), uv.y);
}

vec2 Turned(vec2 v, float k)
{
	vec2 cs = (k < 0.5) ? vec2(1.0, 0.0) : ((k < 1.5) ? vec2(0.0, 1.0) : ((k < 2.5) ? vec2(-1.0, 0.0) : vec2(0.0, -1.0)));
	return vec2(cs.x * v.x - cs.y * v.y, cs.y * v.x + cs.x * v.y);
}

void main()
{
	float pass_mode = u_meshParams[1].z;
	// A piece whose stage is not reached lies under the ground, all of it; on the way there it rises out of it or goes down.
	float stands = clamp(i_data0.w - a_texcoord0.z + 1.0, 0.0, 1.0);
	float up = a_position.z - (1.0 - stands) * (max(a_texcoord0.w, 0.0) + 0.5);
	vec2 at = Turned(a_position.xy, i_data2.x);
	vec3 vein_tint = vec3_splat(1.0);
	vec2 strand = vec2(0.0, 1.0);
	vec3 wnorm = normalize(vec3(Turned(a_normal.xy, i_data2.x), a_normal.z));
	bool vein = u_meshParams[14].w > 0.5;
	float own_glow = i_data2.y;
	if (vein) {
		at = a_position.xy;
		wnorm = a_normal;
		up = a_position.z;
		stands = 1.0;
		vec4 look = i_data2;
		own_glow = 2.0 * fract(abs(look.x));
		look.x = sign(look.x) * floor(abs(look.x));
		Vein_Pose(i_data0, i_data1, look, own_glow, a_texcoord0, at, up, wnorm, vein_tint, strand);
	}
	float height = up;
	if (pass_mode > 5.5) {
		// Pressed flat onto the ground along the sun.
		at += u_meshParams[15].xy * max(up, 0.0);
		height = 0.0;
	}
	vec3 wpos = vec3(at, Ground(i_data1, at) + height);

	// Exact match to Get_Isometric_View_Matrix() = Rotate_X(-60 deg) * Rotate_Z(-45 deg), Y flipped to screen down.
	float rx = 0.70710678 * (wpos.x + wpos.y);
	float ry = 0.70710678 * (-wpos.x + wpos.y);
	float vx = rx;
	float vy = 0.5 * ry + 0.86602540 * wpos.z;
	float vz = -0.86602540 * ry + 0.5 * wpos.z;
	float nrx = 0.70710678 * (wnorm.x + wnorm.y);
	float nry = 0.70710678 * (-wnorm.x + wnorm.y);
	vec3 vnorm = normalize(vec3(
		nrx,
		0.5 * nry + 0.86602540 * wnorm.z,
		-0.86602540 * nry + 0.5 * wnorm.z
	));

	vec2 tact_px = vec2(i_data0.x + vx, i_data0.y - vy);
	vec2 out_px = tact_px;
	float ndc_z = 0.5;
	if (pass_mode > 2.5 && pass_mode < 5.5) {
		out_px = u_meshParams[4].zw + (tact_px - u_meshParams[4].xy) * u_meshParams[0].zw + u_meshParams[6].zw;
		// u_meshParams[15].x is the key of a draw point at row 0 with no offset, from the middle of the keys in view.
		float key = u_meshParams[15].x + i_data0.z - i_data0.y - 0.57735027 * vz;
		ndc_z = clamp(0.5 + key * u_meshParams[15].y, 0.02, 0.98) * u_meshParams[8].x + u_meshParams[8].y;
	}
	vec4 clip_pos = mul(u_modelViewProj, vec4(out_px, 0.0, 1.0));
	gl_Position = vec4(clip_pos.xy, ndc_z * clip_pos.w, clip_pos.w);
	if (stands <= 0.0) {
		gl_Position = vec4(2.0, 2.0, 0.5, 1.0);	// All corners of the piece in one place, beside the view.
	}

	vec2 paint = vein ? (floor(a_texcoord0.xy * 256.0) + 0.5) / 256.0 : a_texcoord0.xy;
	v_texcoord0 = vec4(paint, i_data0.z, own_glow);
	v_normal = wnorm;
	v_texcoord1 = vec4(tact_px.x, tact_px.y, wpos.z, vz);
	v_texcoord2 = vec4(vnorm.x, vnorm.y, vnorm.z, up);
	v_texcoord4 = strand;
	v_texcoord5 = i_data3.xyz;
	v_texcoord3 = vein ? vein_tint : vec3(at.x + 7.0 * i_data2.z, at.y + 3.0 * i_data2.z, up);
}
