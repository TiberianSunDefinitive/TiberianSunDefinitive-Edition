$input a_position, a_normal, a_texcoord0, a_texcoord1

#include <bgfx_shader.sh>
#include "gpumesh_common.sh"

uniform vec4 u_meshNodes[72];

void main()
{
	vec4 r0;
	vec4 r1;
	vec4 r2;
	vec4 lp = vec4(a_position, 1.0);
	if (u_meshParams[12].z < -0.5) {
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
		float phase = mix(u_meshParams[12].y, u_meshParams[12].x, a_texcoord1.w);
		lp.xyz += a_texcoord1.xyz * phase;
	}
	vec3 wpos = vec3(dot(r0, lp), dot(r1, lp), dot(r2, lp));

	float base_h = u_meshParams[11].w;
	vec3 wp_iso = vec3(
		u_meshParams[0].x + 0.70710678 * (wpos.x + wpos.y),
		2.0 * (u_meshParams[0].y + 0.86602540 * base_h) + 0.70710678 * (wpos.x - wpos.y),
		wpos.z + base_h
	);
	vec4 hp = vec4(wp_iso, 1.0);
	float su = dot(u_meshShadow[0], hp);
	float sv = dot(u_meshShadow[1], hp);
	float sd = dot(u_meshShadow[2], hp);
	gl_Position = mul(u_modelViewProj, vec4(su, sv, sd, 1.0));
}
