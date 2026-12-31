$input v_color0, v_texcoord0

#include <bgfx_shader.sh>

/*
 * SMAA 1x Pass 2: Self-contained analytic SMAA blending-weight calculation,
 * neighborhood resolve, and fused AMD FidelityFX CAS sharpening.
 * No external AreaTex / SearchTex files required.
 * Runs strictly before 2D HUD composition and respects s_tex.a UI masking.
 *
 * s_tex        slot 0: world color copy (alpha >= 0.5/255.0 => UI pixel, untouched)
 * s_edges      slot 1: SMAA edge texture from fs_aa_smaa_edge (R = left edge, G = top edge)
 * u_aaParams0  x,y = 1/width, 1/height; z = CAS sharpen strength (0..1); w = unused
 * u_aaParams1  x,y = min UV clamp; z,w = max UV clamp
 */
SAMPLER2D(s_tex, 0);
SAMPLER2D(s_edges, 1);
uniform vec4 u_aaParams0;
uniform vec4 u_aaParams1;

vec4 aaFetch(vec2 uv)
{
	vec2 cuv = clamp(uv, u_aaParams1.xy, u_aaParams1.zw);
	return texture2DLod(s_tex, cuv, 0.0);
}

vec3 aaColor(vec2 uv, vec3 fallbackRgb)
{
	vec4 s = aaFetch(uv);
	return mix(s.rgb, fallbackRgb, step(0.5 / 255.0, s.a));
}

vec2 edgeFetch(vec2 uv)
{
	if (uv.x < u_aaParams1.x || uv.x > u_aaParams1.z || uv.y < u_aaParams1.y || uv.y > u_aaParams1.w) {
		return vec2(0.0, 0.0);
	}
	return texture2DLod(s_edges, uv, 0.0).rg;
}

// Analytic subpixel coverage area on one side of a stair-step edge segment of length (d0 + d1 + 1).
// near0/near1: crossing edges pointing toward the side we are blending FROM (toward the neighbor).
// far0/far1:   crossing edges pointing toward the opposite side.
float smaaArea(float d0, float d1, bool near0, bool far0, bool near1, bool far1)
{
	// Any T-junction at either endpoint cancels crossing contribution so sharp corners stay crisp.
	if ((near0 && far0) || (near1 && far1)) {
		return 0.0;
	}

	bool c0Near = near0;
	bool c0Far  = far0;
	bool c1Near = near1;
	bool c1Far  = far1;

	float spanLen = d0 + d1 + 1.0;
	float pos0 = d0 + 0.5;
	float pos1 = d1 + 0.5;

	if (c0Near && c1Far) {
		// Z-shape sloping away from endpoint 0 toward endpoint 1.
		// Single-pixel 45-degree staircase (d0 == 0 && d1 == 0, spanLen == 1) sits on the
		// diagonal crossing where (0.5 - pos0/spanLen) collapses to 0; return 0.25 coverage
		// so 45-degree edges smooth symmetrically with L-junctions and 2-pixel spans.
		if (spanLen < 1.5) {
			return 0.25;
		}
		return clamp(0.5 - pos0 / spanLen, 0.0, 0.5);
	}
	if (c0Far && c1Near) {
		// Z-shape sloping away from endpoint 1 toward endpoint 0.
		if (spanLen < 1.5) {
			return 0.25;
		}
		return clamp(0.5 - pos1 / spanLen, 0.0, 0.5);
	}
	if (c0Near && c1Near) {
		// U-shape open toward the neighbor side.
		return clamp(0.5 - min(pos0, pos1) / spanLen, 0.0, 0.5);
	}
	if (c0Near && !c1Near && !c1Far) {
		// Single-ended L-shape at endpoint 0.
		return clamp(0.5 * (1.0 - pos0 / spanLen), 0.0, 0.5);
	}
	if (c1Near && !c0Near && !c0Far) {
		// Single-ended L-shape at endpoint 1.
		return clamp(0.5 * (1.0 - pos1 / spanLen), 0.0, 0.5);
	}
	return 0.0;
}

// Weight to blend across a horizontal edge (stored in G of `baseUv`).
// blendTowardTop == true  => pixel is below the edge (blending toward top neighbor).
// blendTowardTop == false => pixel is above the edge (blending toward bottom neighbor).
float smaaHorizWeight(vec2 baseUv, vec2 rcp, bool blendTowardTop)
{
	float dL = 0.0;
	for (int i = 1; i <= 12; ++i) {
		vec2 e = edgeFetch(baseUv + vec2(-float(i) * rcp.x, 0.0));
		if (e.y < 0.5) {
			break;
		}
		dL = float(i);
	}

	float dR = 0.0;
	for (int j = 1; j <= 12; ++j) {
		vec2 e = edgeFetch(baseUv + vec2(float(j) * rcp.x, 0.0));
		if (e.y < 0.5) {
			break;
		}
		dR = float(j);
	}

	vec2 leftEndUv  = baseUv + vec2(-dL * rcp.x, 0.0);
	vec2 rightEndUv = baseUv + vec2((dR + 1.0) * rcp.x, 0.0);

	bool eLDown = (edgeFetch(leftEndUv).x > 0.5);
	bool eLUp   = (edgeFetch(leftEndUv + vec2(0.0, -rcp.y)).x > 0.5);
	bool eRDown = (edgeFetch(rightEndUv).x > 0.5);
	bool eRUp   = (edgeFetch(rightEndUv + vec2(0.0, -rcp.y)).x > 0.5);

	if (blendTowardTop) {
		return smaaArea(dL, dR, eLUp, eLDown, eRUp, eRDown);
	}
	return smaaArea(dL, dR, eLDown, eLUp, eRDown, eRUp);
}

// Weight to blend across a vertical edge (stored in R of `baseUv`).
// blendTowardLeft == true  => pixel is right of the edge (blending toward left neighbor).
// blendTowardLeft == false => pixel is left of the edge (blending toward right neighbor).
float smaaVertWeight(vec2 baseUv, vec2 rcp, bool blendTowardLeft)
{
	float dU = 0.0;
	for (int i = 1; i <= 12; ++i) {
		vec2 e = edgeFetch(baseUv + vec2(0.0, -float(i) * rcp.y));
		if (e.x < 0.5) {
			break;
		}
		dU = float(i);
	}

	float dD = 0.0;
	for (int j = 1; j <= 12; ++j) {
		vec2 e = edgeFetch(baseUv + vec2(0.0, float(j) * rcp.y));
		if (e.x < 0.5) {
			break;
		}
		dD = float(j);
	}

	vec2 upEndUv   = baseUv + vec2(0.0, -dU * rcp.y);
	vec2 downEndUv = baseUv + vec2(0.0, (dD + 1.0) * rcp.y);

	bool eURight = (edgeFetch(upEndUv).y > 0.5);
	bool eULeft  = (edgeFetch(upEndUv + vec2(-rcp.x, 0.0)).y > 0.5);
	bool eDRight = (edgeFetch(downEndUv).y > 0.5);
	bool eDLeft  = (edgeFetch(downEndUv + vec2(-rcp.x, 0.0)).y > 0.5);

	if (blendTowardLeft) {
		return smaaArea(dU, dD, eULeft, eURight, eDLeft, eDRight);
	}
	return smaaArea(dU, dD, eURight, eULeft, eDRight, eDLeft);
}

vec3 applyCas(vec2 uv, vec3 centerRgb, vec2 rcp, float strength)
{
	vec3 a = aaColor(uv + vec2(-rcp.x, -rcp.y), centerRgb);
	vec3 b = aaColor(uv + vec2( 0.0,   -rcp.y), centerRgb);
	vec3 c = aaColor(uv + vec2( rcp.x, -rcp.y), centerRgb);
	vec3 d = aaColor(uv + vec2(-rcp.x,  0.0  ), centerRgb);
	vec3 f = aaColor(uv + vec2( rcp.x,  0.0  ), centerRgb);
	vec3 g = aaColor(uv + vec2(-rcp.x,  rcp.y), centerRgb);
	vec3 h = aaColor(uv + vec2( 0.0,    rcp.y), centerRgb);
	vec3 i = aaColor(uv + vec2( rcp.x,  rcp.y), centerRgb);

	vec3 mn = min(min(min(d, centerRgb), min(f, b)), h);
	vec3 mn2 = min(mn, min(min(a, c), min(g, i)));
	mn += mn2;

	vec3 mx = max(max(max(d, centerRgb), max(f, b)), h);
	vec3 mx2 = max(mx, max(max(a, c), max(g, i)));
	mx += mx2;

	vec3 amp = clamp(min(mn, vec3_splat(2.0) - mx) / max(mx, vec3_splat(1.0e-5)), vec3_splat(0.0), vec3_splat(1.0));
	amp = sqrt(amp);

	float peak = -1.0 / mix(8.0, 5.0, clamp(strength, 0.0, 1.0));
	vec3 w = amp * peak;
	vec3 rcpW = vec3_splat(1.0) / (vec3_splat(1.0) + 4.0 * w);
	return clamp((b * w + d * w + f * w + h * w + centerRgb) * rcpW, vec3_splat(0.0), vec3_splat(1.0));
}

void main()
{
	vec4 cM = aaFetch(v_texcoord0);
	if (cM.a >= 0.5 / 255.0) {
		gl_FragColor = vec4(cM.rgb, 1.0);
		return;
	}

	vec2 rcp = u_aaParams0.xy;
	vec2 eM = edgeFetch(v_texcoord0);
	vec2 eR = edgeFetch(v_texcoord0 + vec2(rcp.x, 0.0));
	vec2 eB = edgeFetch(v_texcoord0 + vec2(0.0, rcp.y));

	vec3 res = cM.rgb;
	if (eM.x + eM.y + eR.x + eB.y > 0.5) {
		float wT = (eM.y > 0.5) ? smaaHorizWeight(v_texcoord0, rcp, true) : 0.0;
		float wB = (eB.y > 0.5) ? smaaHorizWeight(v_texcoord0 + vec2(0.0, rcp.y), rcp, false) : 0.0;
		float wL = (eM.x > 0.5) ? smaaVertWeight(v_texcoord0, rcp, true) : 0.0;
		float wR = (eR.x > 0.5) ? smaaVertWeight(v_texcoord0 + vec2(rcp.x, 0.0), rcp, false) : 0.0;

		float hMax = max(wL, wR);
		float vMax = max(wT, wB);

		if (hMax + vMax > 1.0e-4) {
			if (hMax >= vMax) {
				vec3 cL = aaColor(v_texcoord0 + vec2(-rcp.x, 0.0), cM.rgb);
				vec3 cR = aaColor(v_texcoord0 + vec2( rcp.x, 0.0), cM.rgb);
				float sum = wL + wR;
				res = (sum > 1.0)
					? ((wL * cL + wR * cR) / sum)
					: (wL * cL + wR * cR + (1.0 - sum) * cM.rgb);
			} else {
				vec3 cT = aaColor(v_texcoord0 + vec2(0.0, -rcp.y), cM.rgb);
				vec3 cB = aaColor(v_texcoord0 + vec2(0.0,  rcp.y), cM.rgb);
				float sum = wT + wB;
				res = (sum > 1.0)
					? ((wT * cT + wB * cB) / sum)
					: (wT * cT + wB * cB + (1.0 - sum) * cM.rgb);
			}
		}
	}

	if (u_aaParams0.z > 0.001) {
		res = applyCas(v_texcoord0, res, rcp, u_aaParams0.z);
	}

	gl_FragColor = vec4(res, 1.0);
}
