$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>
#include "viewgrid.sh"

void main()
{
	float grid = Grid_Density();
	vec2 off = Grid_Snap(v_texcoord0.xy - 0.5, grid);
	float dx = off.x;
	float dy = abs(off.y);
	float kx = v_texcoord1.x;
	float ky = v_texcoord1.y;
	float rx = v_texcoord1.z;
	float ry = v_texcoord1.w;

	if (dy > ry) {
		discard;
	}
	float row_norm = (dy * dy) / (ry * ry);
	if (row_norm >= 1.0) {
		discard;
	}
	float half_span = floor(rx * sqrt(max(0.0, 1.0 - row_norm)) * grid) / grid;
	if (half_span <= 0.0 || abs(dx) > half_span) {
		discard;
	}

	float d2 = floor((dy * dy * ky + dx * dx * kx) / 65536.0);
	if (d2 >= 256.0) {
		discard;
	}

	float t = 256.0 - d2;
	float w = floor((t * t) / 256.0);
	vec3 a = floor((v_color0.rgb * w) / 256.0);
	if (dot(a, vec3(1.0, 1.0, 1.0)) <= 0.0) {
		discard;
	}

	gl_FragColor = vec4(a / 255.0, 1.0);
}
