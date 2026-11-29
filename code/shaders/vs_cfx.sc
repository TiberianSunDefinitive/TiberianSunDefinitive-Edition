$input a_position, a_texcoord0, a_texcoord1, a_texcoord2, a_color0
$output v_color0, v_texcoord0, v_texcoord1, v_texcoord2

#include <bgfx_shader.sh>

/*
 * GPU world view combat effects (gpucfx.cpp, docs/gpu_combat_effects.md). One quad per effect.
 * a_texcoord2.x is the effect's depth offset at this corner in the world pass's z units: the
 * effect's depth at a pixel is 0x8000 - (its row in the world target) + offset, the convention
 * of the CPU's depth lines (laser.cpp) moved into the terrain pass's domain. An offset below
 * -60000 means "no depth test" (depth 0, always nearer). v_texcoord2.x carries the clip depth
 * (0..1) for the shader test of the LIGHT list; the hardware test of the GROUND and WORLD lists
 * gets the same value as gl_Position.z.
 * u_cfxView: xy = the world target's top left in this view's pixels, w = 1 for a [-1, 1] depth.
 */
uniform vec4 u_cfxView;

void main()
{
	gl_Position = mul(u_viewProj, vec4(a_position.xy, 0.0, 1.0));
	float row = a_position.y - u_cfxView.y;
	float z = 0.0;
	if (a_texcoord2.x > -60000.0) {
		z = clamp((32768.0 - row + a_texcoord2.x + 0.25) / 65535.0, 0.0, 1.0);
	}
	float zc = (u_cfxView.w > 0.5) ? z * 2.0 - 1.0 : z;
	gl_Position.z = zc * gl_Position.w;
	v_texcoord0 = a_texcoord0;
	v_texcoord1 = a_texcoord1;
	v_texcoord2 = vec4(z, a_texcoord2.yzw);
	v_color0 = a_color0;
}
