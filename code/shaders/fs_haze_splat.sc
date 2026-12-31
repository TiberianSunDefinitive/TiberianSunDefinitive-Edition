$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

// One Tiberium source's bell (gpupost.cpp, tibglow.h TibGlow::Bell): offset from the source in samples (v_texcoord0), weight, half
// sizes and normalized terrain lift (v_texcoord1), species one-hot (v_color0). Smooth to zero at its rim, so no cell or diamond edge can show.
void main()
{
	vec2 n = v_texcoord0.xy / max(v_texcoord1.yz, vec2(1.0, 1.0));
	float d2 = dot(n, n);
	if (d2 >= 1.0) {
		discard;
	}
	float t = 1.0 - d2;
	float v = t * t * t * v_texcoord1.x;
	gl_FragColor = vec4(v_color0.rgb * v, v_texcoord1.w * v);
}
