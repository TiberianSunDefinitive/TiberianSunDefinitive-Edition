$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

/*
 * What pushes the displaced water, added to the field after a step (blend one, one). v_texcoord0: the place in the shape's own
 * axes, -1 .. 1 over its quad (x ahead). v_texcoord1: x the shape, y and z shape parameters. v_color0: x height into the fast
 * layer, y into the slow one (ground pixels), z foam (0 .. 1), w the share of the push that is given to the height a step
 * before too: 1 a still bump, less a push with speed upward.
 *   0  a hollow with a rim (a blast, a splash, a cushion's pressure): no water gained or lost
 *   1  a hull: a crest at the bow, a trough at the stern; y its bluntness across
 *   2  a wall of water across x, running ahead: y the share of a width it moves a step
 *   3  a chop of humps across the quad (a torrent's boil), y the pattern's turn
 */
void main()
{
	vec2 p = v_texcoord0;
	float shape = v_texcoord1.x;
	float r2 = dot(p, p);
	float edge = 1.0 - smoothstep(0.72, 1.0, max(abs(p.x), abs(p.y)));
	float now = 0.0;
	float before = 0.0;
	float foam = 0.0;
	if (shape < 0.5) {
		float q = r2 * 5.0;
		now = -(1.0 - q) * exp(-q);
		before = now;
		foam = exp(-q * 0.8);
	} else if (shape < 1.5) {
		float u = p.x * 1.55;
		float v = p.y * 1.55 * v_texcoord1.y;
		float bow = exp(-((u - 0.62) * (u - 0.62) * 7.0 + v * v * 2.4));
		float stern = exp(-((u + 0.55) * (u + 0.55) * 7.0 + v * v * 2.4));
		now = bow - stern;
		before = now;
		foam = stern + 0.6 * bow;
	} else if (shape < 2.5) {
		float across = 1.0 - smoothstep(0.55, 1.0, abs(p.y));
		float a = p.x * 2.4;
		float b = (p.x + v_texcoord1.y) * 2.4;
		now = exp(-a * a) * across;
		before = exp(-b * b) * across;
		foam = now;
	} else {
		float t = v_texcoord1.y;
		now = sin(p.x * 7.3 + t) * sin(p.y * 6.1 - t * 1.3) * exp(-r2 * 2.0);
		before = now;
		foam = exp(-r2 * 2.5) * (0.55 + 0.45 * sin(p.x * 11.0 - t * 1.7) * sin(p.y * 9.0 + t));
	}
	float w = v_color0.w;
	vec2 add = v_color0.xy * edge;
	gl_FragData[0] = vec4(add.x * now, add.x * before * w, add.y * now, add.y * before * w);
	gl_FragData[1] = vec4(v_color0.z * foam * edge, 0.0, 0.0, 0.0);
}
