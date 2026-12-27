$input a_position, a_normal, a_texcoord0, a_texcoord1

#include <bgfx_shader.sh>
#include "gpumesh_common.sh"

uniform vec4 u_meshNodes[72];

void main()
{
	int base = int(a_texcoord0.z + 0.5) * 3;
	vec4 r0 = u_meshNodes[base + 0];
	vec4 r1 = u_meshNodes[base + 1];
	vec4 r2 = u_meshNodes[base + 2];

	float phase = mix(u_meshParams[12].y, u_meshParams[12].x, a_texcoord1.w);
	vec4 lp = vec4(a_position + a_texcoord1.xyz * phase, 1.0);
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
