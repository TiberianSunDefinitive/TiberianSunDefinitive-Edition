$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

void main()
{
	float dx = floor(v_texcoord0.x);
	float dy = floor(v_texcoord0.y);
	if (abs(dx) > 12.0 || abs(dy) > 6.0) {
		discard;
	}
	float nx = dx / 12.0;
	float ny = dy / 6.0;
	float d2 = nx * nx + ny * ny;
	if (d2 >= 1.0) {
		discard;
	}
	float t = 1.0 - d2;
	float k = floor(t * t * 256.0 + 0.5);
	float v = floor((k * v_texcoord1.x) / 256.0);
	if (v <= 0.0) {
		discard;
	}
	gl_FragColor = vec4(v_color0.rgb * v, 0.0);
}
