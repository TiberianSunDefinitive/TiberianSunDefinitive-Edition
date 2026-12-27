$input v_color0, v_texcoord0

#include <bgfx_shader.sh>

/*
 * One true-colour sprite at its file's own detail over the magnified battlefield (zoomdetail.cpp, drawn with vs_shroud
 * in the camera zoom's view). The sprite is already in the 1x scene, reduced, with everything that came after it: house
 * colour, cell light, lamps, dusk, weather, fog, smoke. This pass does not repeat any of that. Over the 3 x 3 scene
 * pixels around the screen pixel it fits
 *
 *     scene = gain * reduced art + rest
 *
 * per channel, and draws gain * full art + rest. A lit or shaded sprite gives the light as the gain; a veil over it
 * gives a smaller gain and the veil's colour as the rest.
 *
 * Which scene pixels show the sprite comes from the mask the sprite pass wrote (fs_gpusprite.sc, gl_FragData[1]): r the
 * share of the pixel that is full-detail art, g that art's number / 1024, times r, b the share that is an overlay.
 * Interface pixels are marked in the scene's alpha and are never read or written.
 *
 * An overlay is a structure's animation or lights (zoomdetail.cpp, ZoomDetail_Add). It may have no solid pixel to read the
 * light from, so it is drawn together with the structure under it as one picture: every pixel of the two serves the fit.
 * The mask tells where exactly the two are seen and nothing else. A sprite leaves the pixels of an overlay above it alone;
 * where neither can be drawn the enlarged 1x picture stays.
 *
 * v_texcoord0  position in the sprite's reduced image, in game pixels
 * u_zd[0]  reduced image: x, y in the TC32 page, width, height
 * u_zd[1]  full image: x, y in the detail page, width, height
 * u_zd[2]  reduced image's top left in the tactical view, texels per game pixel of the full image, the sprite's number
 * u_zd[3]  lit, shade row, band table, unlit level
 * u_zd[4]  first row in the TC32 light table, lamps dark, light pass on, 1 paints the pixels magenta
 * u_zd[5]  screen pixels per game pixel x, y; 1 / tactical size
 * u_zd[6]  the tactical view's top left in the scene, 1 / scene size
 * u_zd[7]  1 / TC32 page size, 1 / TC32 light table height, 1 / detail page width, height
 * u_zd[8]  1 / band table rows, 1 for an overlay, how far the sprite has turned into the frame of u_zd[17] in the scene, and in the full image
 * u_zd[9]  a second sprite over it in the same light: its reduced image x, y in the TC32 page, width (0 none), height
 * u_zd[10]  its full image x, y in the detail page, its top left in the first one's reduced image
 * u_zd[11]  the structure under an overlay: its reduced image x, y in the TC32 page, width (0 none), height
 * u_zd[12]  its full image x, y in the detail page, its top left in the overlay's reduced image
 * u_zd[13]  its lit, shade row, band table, unlit level
 * u_zd[14]  its first row in the TC32 light table, lamps dark, texels per game pixel, number
 * u_zd[15]  an animal's own light (gpusprite.h GpuSprite_Set_Glow): lift, code (0 none)
 * u_zd[16]  the same of the picture under an overlay
 * u_zd[17]  the frame the sprite turns into (gpusprite.h GpuSprite_Set_Frame_Mix), of the same size: its reduced image x, y in the TC32 page,
 *           its full image x, y in the detail page
 */
SAMPLER2D(s_tex,      0);
SAMPLER2D(s_zdMask,   1);
SAMPLER2D(s_tcAtlas,  2);
SAMPLER2D(s_tcAux,    3);
SAMPLER2D(s_zdArt,    4);
SAMPLER2D(s_zdAux,    5);
SAMPLER2D(s_tcLight,  6);
SAMPLER2D(s_lightRt,  7);
SAMPLER2D(s_bandRemap, 8);
uniform vec4 u_zd[18];

// The art's colour in the house's colour and the cell's light, as the sprite pass makes it (fs_gpusprite.sc, TcShade).
// row is the first row in the light table and lamps dark, glow as u_zd[15].
vec3 Shade(vec3 rgb, vec2 aux, vec4 s, vec2 row, vec4 glow)
{
	vec3 base = rgb;
	if (aux.r > 0.0) {
		float luma = floor(dot(rgb, vec3(0.299, 0.587, 0.114)) * 255.0 + 0.01);
		vec3 ramp = texture2DLod(s_tcLight, vec2((luma + 0.5) / 256.0, (row.x + 0.5) * u_zd[7].y), 0.0).rgb;
		base = mix(base, ramp, aux.r);
	}
	if (glow.w > 0.5) {
		float em = aux.g * (glow.w - 1.0 - 4.0 * floor((glow.w - 1.0) * 0.25));
		vec3 held = max(mix(s.rgb, vec3(s.a, s.a, s.a), min(em, 1.0)), vec3(em, em, em));
		return min(base * held + glow.rgb * em, vec3(1.0, 1.0, 1.0));
	}
	vec3 sc = mix(s.rgb, vec3(s.a, s.a, s.a), aux.g);
	if (row.y > 0.5) {
		sc = s.rgb * mix(1.0, 0.45, aux.g);
	} else if (u_zd[4].z > 0.5) {
		sc = max(sc, vec3(aux.g, aux.g, aux.g));
	}
	return min(base * sc, vec3(1.0, 1.0, 1.0));
}

// The cell light at a pixel of the tactical view. l as u_zd[3], row the first row in the light table.
vec4 Cell_Light(vec4 l, float row, vec2 tact_uv)
{
	float band = l.w;
	if (l.x > 0.5) {
		float a = clamp(texture2DLod(s_lightRt, tact_uv, 0.0).r * 127.0, 0.0, 255.0);
		float a0 = floor(a);
		float vrow = (l.z * 256.0 + l.y + 0.5) * u_zd[8].x;
		float b0 = texture2DLod(s_bandRemap, vec2((a0 + 0.5) / 256.0, vrow), 0.0).r;
		float b1 = texture2DLod(s_bandRemap, vec2((min(a0 + 1.0, 255.0) + 0.5) / 256.0, vrow), 0.0).r;
		band = mix(b0, b1, a - a0);
	}
	float r0 = floor(band);
	float vscale = (row + 1.5) * u_zd[7].y;
	return mix(texture2DLod(s_tcLight, vec2((r0 + 0.5) / 256.0, vscale), 0.0),
		texture2DLod(s_tcLight, vec2((min(r0 + 1.0, 255.0) + 0.5) / 256.0, vscale), 0.0), band - r0);
}

// Two taps that together weigh the texels under a box lo .. lo + width (up to 3 texels) by what each has in the box.
// xy the taps' positions, zw their weights.
vec4 Box_Taps(float lo, float width)
{
	float hi = lo + width;
	float i0 = floor(lo + 0.001);
	float a0 = max(min(hi, i0 + 1.0) - lo, 0.0);
	float a1 = clamp(hi - (i0 + 1.0), 0.0, 1.0) * 0.5;
	float a2 = clamp(hi - (i0 + 2.0), 0.0, 1.0);
	float w0 = a0 + a1;
	float w1 = a1 + a2;
	return vec4(i0 + 0.5 + a1 / max(w0, 1.0e-4), i0 + 1.5 + a2 / max(w1, 1.0e-4), w0, w1) / vec4(1.0, 1.0, width, width);
}

// A texel of the reduced picture, straight alpha, mixed with the next frame as the sprite pass does it (fs_gpusprite.sc).
vec4 Low_Texel(vec2 q, out vec2 aux)
{
	vec2 uv = (u_zd[0].xy + q + 0.5) * u_zd[7].x;
	vec4 lo = texture2DLod(s_tcAtlas, uv, 0.0);
	aux = texture2DLod(s_tcAux, uv, 0.0).rg;
	if (u_zd[8].z > 0.0) {
		uv = (u_zd[17].xy + q + 0.5) * u_zd[7].x;
		vec4 to = texture2DLod(s_tcAtlas, uv, 0.0);
		float a = mix(lo.a, to.a, u_zd[8].z);
		float part = (a > 0.0) ? clamp(u_zd[8].z * to.a / a, 0.0, 1.0) : 0.0;
		lo = vec4(mix(lo.rgb, to.rgb, part), a);
		aux = mix(aux, texture2DLod(s_tcAux, uv, 0.0).rg, part);
	}
	return lo;
}

// A texel of the reduced picture in its light, straight alpha; q a whole position in the reduced image.
vec4 Reduced(vec2 q, vec4 light)
{
	if (q.x < 0.0 || q.y < 0.0 || q.x >= u_zd[0].z || q.y >= u_zd[0].w) {
		return vec4(0.0, 0.0, 0.0, 0.0);
	}
	vec2 uv;
	vec2 lo_aux;
	vec4 lo = Low_Texel(q, lo_aux);
	if (lo.a > 0.5 / 255.0) {
		lo.rgb = Shade(lo.rgb, lo_aux, light, u_zd[4].xy, u_zd[15]);
	} else {
		lo.rgb = vec3(0.0, 0.0, 0.0);
	}
	vec2 o = q - u_zd[10].zw;
	if (o.x >= 0.0 && o.y >= 0.0 && o.x < u_zd[9].z && o.y < u_zd[9].w) {
		uv = (u_zd[9].xy + o + 0.5) * u_zd[7].x;
		vec4 over = texture2DLod(s_tcAtlas, uv, 0.0);
		if (over.a > 0.5 / 255.0) {
			lo.rgb = mix(lo.rgb, Shade(over.rgb, texture2DLod(s_tcAux, uv, 0.0).rg, light, u_zd[4].xy, u_zd[15]), over.a);
		}
	}
	return lo;
}

// The same of the structure under an overlay; q in the overlay's reduced image.
vec4 Reduced_Under(vec2 q, vec4 light)
{
	vec2 o = q - u_zd[12].zw;
	if (o.x < 0.0 || o.y < 0.0 || o.x >= u_zd[11].z || o.y >= u_zd[11].w) {
		return vec4(0.0, 0.0, 0.0, 0.0);
	}
	vec2 uv = (u_zd[11].xy + o + 0.5) * u_zd[7].x;
	vec4 lo = texture2DLod(s_tcAtlas, uv, 0.0);
	if (lo.a < 0.5 / 255.0) {
		return vec4(0.0, 0.0, 0.0, 0.0);
	}
	return vec4(Shade(lo.rgb, texture2DLod(s_tcAux, uv, 0.0).rg, light, u_zd[14].xy, u_zd[16]), lo.a);
}

// The overlay's reduced texel over the structure's, straight alpha.
vec4 Over_Under(vec4 top, vec4 under)
{
	float a = top.a + under.a * (1.0 - top.a);
	return vec4((top.rgb * top.a + under.rgb * under.a * (1.0 - top.a)) / max(a, 1.0e-4), a);
}

// Is the sprite alone, or the overlay (share top) with the structure under it (share under), all that the mask holds at a
// pixel? What covers the art without a number scales the three channels alike; the last term is their rounding.
bool Owns(vec4 mk, float top, float under)
{
	float slack = 0.0006 / mk.r;
	float part = (u_zd[8].y > 0.5) ? top / max(top + under * (1.0 - top), 1.0e-4) : 0.0;
	float want = (u_zd[8].y > 0.5 && u_zd[11].z > 0.5) ? mix(u_zd[14].w, u_zd[2].w, part) : u_zd[2].w;
	return abs(mk.b / mk.r - part) < 0.02 + slack && abs(mk.g / mk.r * 1024.0 - want) < 0.04 + 40.0 * slack;
}

// The full art of one image under the screen pixel, weighed by area, in its light; premultiplied. p a position in its
// reduced image, place its place in the detail page, size its full size, level its texels per game pixel. next is the place of
// the frame it turns into and how far it has.
vec4 Full(vec2 p, vec2 place, vec2 size, float level, vec4 light, vec2 row, vec4 glow, vec3 next)
{
	vec2 width = level / u_zd[5].xy;
	vec4 tx = Box_Taps(p.x * level - 0.5 * width.x, width.x);
	vec4 ty = Box_Taps(p.y * level - 0.5 * width.y, width.y);
	tx.xy = clamp(tx.xy, vec2(-0.5, -0.5), vec2(size.x + 0.5, size.x + 0.5));
	ty.xy = clamp(ty.xy, vec2(-0.5, -0.5), vec2(size.y + 0.5, size.y + 0.5));
	vec4 art = vec4(0.0, 0.0, 0.0, 0.0);
	vec2 aux = vec2(0.0, 0.0);
	for (int j = 0; j < 4; ++j) {
		bool right = (j == 1 || j == 3);
		bool low = (j > 1);
		float w = (right ? tx.w : tx.z) * (low ? ty.w : ty.z);
		vec2 at = vec2(right ? tx.y : tx.x, low ? ty.y : ty.x);
		vec2 uv = (place + at) * u_zd[7].zw;
		vec4 tap = texture2DLod(s_zdArt, uv, 0.0);
		vec2 tap_aux = texture2DLod(s_zdAux, uv, 0.0).rg;
		if (next.z > 0.0) {
			uv = (next.xy + at) * u_zd[7].zw;
			tap = mix(tap, texture2DLod(s_zdArt, uv, 0.0), next.z);
			tap_aux = mix(tap_aux, texture2DLod(s_zdAux, uv, 0.0).rg, next.z);
		}
		art += w * tap;
		aux += w * tap_aux;
	}
	if (art.a < 0.5 / 255.0) {
		return vec4(0.0, 0.0, 0.0, 0.0);
	}
	return vec4(Shade(art.rgb / art.a, aux / art.a, light, row, glow) * art.a, art.a);
}

void main()
{
	vec2 p = v_texcoord0;
	vec2 ip = floor(p);
	if (ip.x < 0.0 || ip.y < 0.0 || ip.x >= u_zd[0].z || ip.y >= u_zd[0].w) {
		discard;
	}
	vec2 tact = u_zd[2].xy + ip;
	vec2 tact_uv = (tact + 0.5) * u_zd[5].zw;
	vec4 m = texture2DLod(s_zdMask, tact_uv, 0.0);
	if (m.r < 0.15) {
		discard;
	}
	if (texture2DLod(s_tex, (u_zd[6].xy + tact + 0.5) * u_zd[6].zw, 0.0).a > 0.5 / 255.0) {
		discard;
	}
	float self = u_zd[2].w;
	vec2 cover_aux;
	float cover = Low_Texel(ip, cover_aux).a;
	float owner = m.g / m.r * 1024.0;
	bool overlay = u_zd[8].y > 0.5;
	bool has_under = overlay && u_zd[11].z > 0.5;
	if (!overlay) {
		// Hidden behind a sprite drawn before it, or under an overlay, which draws this sprite with itself.
		if ((cover > 0.95 && owner < self - 0.5) || m.b > 0.02 * m.r) {
			discard;
		}
	} else if (cover < 0.5 / 255.0) {
		discard;
	}

	// The cell light, once for the pixel.
	vec4 light = Cell_Light(u_zd[3], u_zd[4].x, tact_uv);
	vec4 light_under = vec4(0.0, 0.0, 0.0, 0.0);
	if (has_under) {
		light_under = Cell_Light(u_zd[13], u_zd[14].x, tact_uv);
	}
	if (overlay) {
		float under_a = has_under ? Reduced_Under(ip, light_under).a : 0.0;
		if (!Owns(m, cover, under_a)) {
			discard;	// Hidden, or something else lies between or over them.
		}
		cover = cover + under_a * (1.0 - cover);
	}

	vec4 art = Full(p, u_zd[1].xy, u_zd[1].zw, u_zd[2].z, light, u_zd[4].xy, u_zd[15], vec3(u_zd[17].zw, u_zd[8].w));
	vec2 op = p - u_zd[10].zw;
	if (op.x > -1.0 && op.y > -1.0 && op.x < u_zd[9].z + 1.0 && op.y < u_zd[9].w + 1.0 && u_zd[9].z > 0.5) {
		vec4 over = Full(op, u_zd[10].xy, u_zd[9].zw * u_zd[2].z, u_zd[2].z, light, u_zd[4].xy, u_zd[15], vec3(0.0, 0.0, 0.0));
		art.rgb = over.rgb * art.a + art.rgb * (1.0 - over.a);
	}
	if (has_under) {
		vec2 bp = p - u_zd[12].zw;
		if (bp.x > -1.0 && bp.y > -1.0 && bp.x < u_zd[11].z + 1.0 && bp.y < u_zd[11].w + 1.0) {
			art += Full(bp, u_zd[12].xy, u_zd[11].zw * u_zd[14].z, u_zd[14].z, light_under, u_zd[14].xy, u_zd[16], vec3(0.0, 0.0, 0.0)) * (1.0 - art.a);
		}
	}
	if (cover < 0.5 / 255.0 && art.a < 0.5 / 255.0) {
		discard;
	}

	// The fit. Weights: a quadratic B-spline about the pixel for gain and mean, the bilinear pair for what is left.
	vec2 f = p - (ip + 0.5);
	float sw = 0.0;
	float bw = 0.0;
	float gw = 0.0;
	float ga = 0.0;
	vec3 ma = vec3(0.0, 0.0, 0.0);
	vec3 ms = vec3(0.0, 0.0, 0.0);
	vec3 aa = vec3(0.0, 0.0, 0.0);
	vec3 as = vec3(0.0, 0.0, 0.0);
	vec3 ba = vec3(0.0, 0.0, 0.0);
	vec3 bs = vec3(0.0, 0.0, 0.0);
	vec3 gs = vec3(0.0, 0.0, 0.0);
	vec3 gl = vec3(0.0, 0.0, 0.0);
	for (int k = 0; k < 9; ++k) {
		float oy = floor(float(k) / 3.0 + 0.01) - 1.0;
		float ox = float(k) - 3.0 * (oy + 1.0) - 1.0;
		vec2 o = vec2(ox, oy);
		vec2 q = ip + o;
		vec4 scene = texture2DLod(s_tex, (u_zd[6].xy + tact + o + 0.5) * u_zd[6].zw, 0.0);
		if (scene.a > 0.5 / 255.0) {
			continue;
		}
		vec2 d = abs(o - f);
		vec2 near_w = vec2(0.75, 0.75) - d * d;
		vec2 far_w = 0.5 * (vec2(1.5, 1.5) - d) * (vec2(1.5, 1.5) - d);
		float w = (d.x < 0.5 ? near_w.x : far_w.x) * (d.y < 0.5 ? near_w.y : far_w.y);
		vec4 lo = Reduced(q, light);
		float top = lo.a;
		float under = 0.0;
		if (has_under) {
			vec4 below = Reduced_Under(q, light_under);
			under = below.a;
			lo = Over_Under(lo, below);
		}
		vec3 c = lo.rgb;
		if (lo.a > 0.95) {
			vec4 mk = texture2DLod(s_zdMask, (tact + o + 0.5) * u_zd[5].zw, 0.0);
			if (mk.r > 0.15) {
				if (Owns(mk, top, under)) {
					w *= mk.r;
					sw += w;
					ma += w * c;
					ms += w * scene.rgb;
					aa += w * c * c;
					as += w * c * scene.rgb;
					float b = max(1.0 - d.x, 0.0) * max(1.0 - d.y, 0.0) + 1.0e-4;
					bw += b;
					ba += b * c;
					bs += b * scene.rgb;
				}
			}
		} else {
			// What lies behind the sprite's edge, with the sprite's own share taken out below.
			float u = 1.0 - lo.a;
			gw += w * u * u;
			gs += w * u * scene.rgb;
			gl += w * u * lo.a * c;
			ga += w * u * lo.a;
		}
	}
	if (sw < 0.02) {
		discard;	// Nothing solid near by to read the light from: a thread of the art keeps its 1x look.
	}
	ma /= sw;
	ms /= sw;
	vec3 var = max(aa / sw - ma * ma, vec3(0.0, 0.0, 0.0));
	vec3 cov = as / sw - ma * ms;
	vec3 plain = min(ms / max(ma, vec3(1.0, 1.0, 1.0) * (2.0 / 255.0)), vec3(4.0, 4.0, 4.0));
	float prior = (3.0 / 255.0) * (3.0 / 255.0);
	vec3 gain = clamp((cov + prior * plain) / (var + prior), vec3(0.0, 0.0, 0.0), plain * 1.25);
	vec3 rest = (bs - gain * ba) / bw;

	float alpha = art.a;
	vec3 color = vec3(0.0, 0.0, 0.0);
	if (alpha > 0.5 / 255.0) {
		color = clamp(gain * (art.rgb / alpha) + rest, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
	}
	// An edge over plain ground: the 1x picture has the sprite mixed into it there, so the ground is made good from the
	// pixels around. Over another full-detail sprite (the mask stays whole) that sprite is already drawn beneath.
	if (cover > 0.5 / 255.0 && gw > 1.0e-3 && (cover > 0.95 || m.r < cover + 0.5 * (1.0 - cover))) {
		vec3 ground = clamp((gs - gain * gl - rest * ga) / gw, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
		color = mix(ground, color, alpha);
		alpha = 1.0;
	} else if (cover > 0.95 && gw <= 1.0e-3) {
		alpha = 1.0;
	}
	// Fade out where little of the sprite is left in the picture.
	alpha *= smoothstep(0.15, 0.4, m.r / max(cover, m.r));
	if (u_zd[4].w > 0.5) {
		color = vec3(1.0, 0.0, 1.0);
	}
	gl_FragColor = vec4(color * alpha, alpha);
}
