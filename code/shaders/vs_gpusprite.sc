$input a_position, a_texcoord0
$output v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

// xy = 1 / tactical size, z = 1 when the target's origin is bottom left.
uniform vec4 u_spriteParams;

// a_texcoord0: xy = position within the sprite's image (pixel edges), z = sprite index.
void main()
{
	gl_Position = mul(u_modelViewProj, vec4(a_position, 0.0, 1.0));

	vec2 light_uv = a_position * u_spriteParams.xy;
	if (u_spriteParams.z > 0.5) {
		light_uv.y = 1.0 - light_uv.y;
	}

	v_texcoord0 = a_texcoord0;
	v_texcoord1 = vec4(light_uv.x, light_uv.y, 0.0, 0.0);
}
