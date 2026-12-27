$input a_position, a_normal, a_texcoord0, a_texcoord1
$output v_texcoord0, v_normal, v_texcoord1, v_texcoord2, v_texcoord3

#include <bgfx_shader.sh>
#include "gpumesh_common.sh"

// Up to 16 rigid articulated nodes, 3 rows (3x4 world-space affine matrix) per node; the array is as long as the shadow's (fs_gpumesh.sc).
uniform vec4 u_meshNodes[72];

void main()
{
	float pass_mode = u_meshParams[1].z;

	// Modes from 6 are flat quads: a_position is already a place in the view.
	if (pass_mode > 5.5) {
		vec2 tact = a_position.xy;
		if (pass_mode > 6.5) {
			tact = u_meshParams[4].xy + (a_position.xy - u_meshParams[4].zw) / u_meshParams[0].zw;
		}
		vec4 quad_pos = mul(u_modelViewProj, vec4(a_position.xy, 0.0, 1.0));
		gl_Position = vec4(quad_pos.xy, 0.5 * quad_pos.w, quad_pos.w);
		v_texcoord0 = vec2(0.0, 0.0);
		v_normal = vec3(0.0, 0.0, 1.0);
		v_texcoord1 = vec4(tact, 0.0, 0.0);
		v_texcoord2 = vec4(0.0, 0.0, 1.0, 0.0);
		v_texcoord3 = vec3(0.0, 0.0, 0.0);
	} else {
		int base = int(a_texcoord0.z + 0.5) * 3;
		vec4 r0 = u_meshNodes[base + 0];
		vec4 r1 = u_meshNodes[base + 1];
		vec4 r2 = u_meshNodes[base + 2];

		// A belt's links are all the same share of the way to the next one's place (gpumesh.cpp); nothing else has a way.
		float phase = mix(u_meshParams[12].y, u_meshParams[12].x, a_texcoord1.w);
		vec4 lp = vec4(a_position + a_texcoord1.xyz * phase, 1.0);
		vec3 wpos = vec3(dot(r0, lp), dot(r1, lp), dot(r2, lp));
		vec3 wnorm = normalize(vec3(
			dot(r0.xyz, a_normal),
			dot(r1.xyz, a_normal),
			dot(r2.xyz, a_normal)
		));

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

		// Tactical 1x pixel coordinates.
		vec2 tact_px = vec2(u_meshParams[0].x + vx, u_meshParams[0].y - vy);

		// Target coordinates: tactical pixels in the world passes, magnified and moved by the sample's offset in VIEW_ZOOM; in a picture of its own likewise.
		vec2 out_px = tact_px;
		if (pass_mode > 2.5) {
			out_px = u_meshParams[4].zw + (tact_px - u_meshParams[4].xy) * u_meshParams[0].zw + u_meshParams[6].zw;
		}

		// Hardware depth in VIEW_ZOOM: the depth key of the world passes (smaller = nearer), so that machines sort against each
		// other as they do there, kept to this sample's slab of the range. The world passes write gl_FragDepth.
		float ndc_z = 0.5;
		if (pass_mode > 2.5) {
			float key = u_meshParams[15].x - 0.57735027 * vz - Mesh_Stacked(-vy, vz);
			ndc_z = clamp(0.5 + key * u_meshParams[15].y, 0.02, 0.98) * u_meshParams[8].x + u_meshParams[8].y;
		}
		vec4 clip_pos = mul(u_modelViewProj, vec4(out_px, 0.0, 1.0));
		gl_Position = vec4(clip_pos.xy, ndc_z * clip_pos.w, clip_pos.w);

		v_texcoord0 = a_texcoord0.xy;
		v_normal = wnorm;
		v_texcoord1 = vec4(tact_px.x, tact_px.y, wpos.z, vz);
		v_texcoord2 = vec4(vnorm.x, vnorm.y, vnorm.z, 0.0);
		// The place on the part itself, which a wreck's soot keeps to; each part has its own.
		v_texcoord3 = a_position + vec3(17.3, 9.1, 0.0) * floor(a_texcoord0.z + 0.5);
	}
}
