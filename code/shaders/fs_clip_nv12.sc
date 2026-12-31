$input v_color0, v_texcoord0

#include <bgfx_shader.sh>

/*
 * Video clip capture (bgfxbackend.cpp Submit_Clip_Encode): downscales the finished SDR frame
 * (with interface, identical in SDR and HDR10) into a packed RGBA8 NV12 target of size
 * (enc_w / 4) x (enc_h * 3 / 2). Top enc_h rows pack 4 BT.709 limited-range luma bytes per
 * RGBA8 texel; bottom enc_h / 2 rows pack 2 interleaved (U, V) chroma pairs per RGBA8 texel.
 *
 * u_clipDst  x: enc_w, y: enc_h, z: enc_h * 3 / 2, w: flip_out (1 if originBottomLeft)
 * u_clipFit  x: fit_x, y: fit_y, z: 1 / fit_w, w: 1 / fit_h
 * u_clipSrc  x: flip_src (1 if source RT is originBottomLeft), y: 1 / src_w, z: 1 / src_h, w: 0
 */
SAMPLER2D(s_tex, 0);
uniform vec4 u_clipDst;
uniform vec4 u_clipFit;
uniform vec4 u_clipSrc;

vec3 sample_rgb(float dst_x, float dst_y)
{
	float u = (dst_x - u_clipFit.x) * u_clipFit.z;
	float v = (dst_y - u_clipFit.y) * u_clipFit.w;
	if (u < 0.0 || u > 1.0 || v < 0.0 || v > 1.0) {
		return vec3(0.0, 0.0, 0.0);
	}
	float sv = (u_clipSrc.x > 0.5) ? (1.0 - v) : v;
	return clamp(texture2DLod(s_tex, vec2(u, sv), 0.0).rgb, 0.0, 1.0);
}

float rgb_to_y(vec3 c)
{
	return clamp(dot(c, vec3(0.182586, 0.614231, 0.062007)) + (16.0 / 255.0), 16.0 / 255.0, 235.0 / 255.0);
}

float rgb_to_u(vec3 c)
{
	return clamp(dot(c, vec3(-0.100644, -0.338572, 0.439216)) + (128.0 / 255.0), 16.0 / 255.0, 240.0 / 255.0);
}

float rgb_to_v(vec3 c)
{
	return clamp(dot(c, vec3(0.439216, -0.398942, -0.040274)) + (128.0 / 255.0), 16.0 / 255.0, 240.0 / 255.0);
}

void main()
{
	float gx = floor(v_texcoord0.x);
	float gy = floor(v_texcoord0.y);
	float py = (u_clipDst.w > 0.5) ? (u_clipDst.z - 1.0 - gy) : gy;
	float base_x = gx * 4.0;

	if (py < u_clipDst.y) {
		float y0 = rgb_to_y(sample_rgb(base_x + 0.5, py + 0.5));
		float y1 = rgb_to_y(sample_rgb(base_x + 1.5, py + 0.5));
		float y2 = rgb_to_y(sample_rgb(base_x + 2.5, py + 0.5));
		float y3 = rgb_to_y(sample_rgb(base_x + 3.5, py + 0.5));
		gl_FragColor = vec4(y0, y1, y2, y3);
	} else {
		float uv_y = (py - u_clipDst.y) * 2.0 + 1.0;
		vec3 p0 = sample_rgb(base_x + 1.0, uv_y);
		vec3 p1 = sample_rgb(base_x + 3.0, uv_y);
		gl_FragColor = vec4(rgb_to_u(p0), rgb_to_v(p0), rgb_to_u(p1), rgb_to_v(p1));
	}
}
