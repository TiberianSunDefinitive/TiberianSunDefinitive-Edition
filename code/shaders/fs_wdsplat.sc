$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

/*
 * The sharp part of the displaced water close to what makes it, added to the drawn gradient (fs_wdresolve.sc) once a picture at
 * the object's own drawn place: the waves of the field are too coarse and a step too late for the crest against a hull.
 * v_texcoord0: the place in the shape's own axes, -1 .. 1; v_texcoord1: x the shape, y a phase or radius, z and w its x axis on
 * the ground (screen right, toward the viewer; unit). v_color0: x the slope's strength, y height, z foam.
 *   0  a ring at radius y (share of the quad)     1  a hull's collar: bow crest and the first arms of the wake
 *   2  a cushion: a steep skirt and fine ripples running out (phase y)
 */
void main()
{
	vec2 p = v_texcoord0;
	float r = length(p);
	float edge = 1.0 - smoothstep(0.80, 1.0, r);
	float shape = v_texcoord1.x;
	// The slope in the shape's axes, then turned to the ground's.
	vec2 s = vec2(0.0, 0.0);
	float h = 0.0;
	float f = 0.0;
	vec2 out_dir = p / max(r, 0.0001);
	if (shape < 0.5) {
		float x = (r - v_texcoord1.y) * 9.0;
		float e = exp(-x * x);
		s = out_dir * (-2.0 * x * e);
		h = e;
		f = e;
	} else if (shape < 1.5) {
		// A crest folded round the bow: an ellipse's rim, strong ahead, drawn out behind into two arms.
		vec2 q = vec2(p.x * 1.25 - 0.10, p.y * 1.9);
		float back = clamp(0.25 - p.x, 0.0, 1.2);
		float rr = length(vec2(max(q.x, 0.0), q.y)) - 0.52 - 0.42 * back;
		float x = rr * 7.5;
		float e = exp(-x * x) * (1.0 - smoothstep(0.35, 1.05, back));
		vec2 n = normalize(vec2(max(q.x, 0.0) + 0.42 * step(0.001, back), q.y * 1.4) + vec2(0.0001, 0.0));
		s = n * (-2.0 * x * e);
		h = e;
		f = e * smoothstep(-0.2, 0.5, p.x);
	} else {
		float x = (r - 0.55) * 7.0;
		float e = exp(-x * x);
		float rip = smoothstep(0.50, 0.62, r) * (1.0 - smoothstep(0.62, 1.0, r));
		float ph = r * 34.0 - v_texcoord1.y;
		s = out_dir * (-2.0 * x * e + 1.1 * cos(ph) * rip);
		h = e - 0.7 * (1.0 - smoothstep(0.0, 0.5, r));
		f = e * 0.7;
	}
	vec2 ax = v_texcoord1.zw;
	vec2 g = vec2(s.x * ax.x - s.y * ax.y, s.x * ax.y + s.y * ax.x);
	gl_FragColor = vec4(g * v_color0.x, h * v_color0.y, f * v_color0.z) * edge;
}
