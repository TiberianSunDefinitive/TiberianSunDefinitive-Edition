$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>
#include "vfxdemo.sh"

#ifndef VFX_WATER_PASS

SAMPLER2D(s_vfxDepth, 1);
SAMPLER2D(s_vfxSurface, 2);

// Negative size selects a projected ground triangle. Its UVs address the
// world buffers directly, before zoom or interface compositing.
vec4 waveDust(vec2 offset, vec4 surface, vec4 info)
{
	float key=floor(texture2DLod(s_vfxDepth,surface.xy,0.).r*65535.+.125);
	float mark=texture2DLod(s_vfxSurface,surface.xy,0.).a*255.;
	float visible=1.-smoothstep(2.,5.,abs(key-info.x));
	if(visible<=0. || mark>5.5 || (mark>.5 && mark<3.5)) return vec4_splat(0.);
	float age=surface.z;
	float radius=info.z;
	float dist=length(offset);
	float width=8.+age*17.;
	if(abs(dist-radius)>width*5.+26.) return vec4_splat(0.);
	vec2 dir=offset/max(dist,1.);
	float wind=fb(vec3(dir*4.3,age*.36+radius*.001));
	float broken=densityNoise(vec3(offset*.033,age*.49));
	float rough=wind*8.+broken*6.;
	float delta=dist-radius-rough;
	float puff=bell((delta+.105*radius+wind*width*.55)/width);
	float scatter=smoothstep(-.64,.69,.32+wind*.63+broken*.8);
	float strength=sqrt(max(0.,info.w))*visible*(.28+.72*scatter);
	float dust=strength*puff*(mark>4.5?.14:.42);
	float crest=bell(delta/(3.8+age*4.));
	float trough=bell((delta+7.)/(6.+age*6.));
	vec3 tint=info.y==3. ? mix(skyCloud,skyGlow,.36) : ramp(sat(.64+broken*.24-.14*dir.x));
	vec3 edge=info.y==3. ? skyRing : high;
	vec3 rgb=tint*dust+edge*crest*strength*.085*flashScale;
	return vec4(rgb,dust+.067*trough*strength);
}

void main()
{
	vec2 p=v_texcoord0;
	vec4 h=v_texcoord1;
	if(h.w<0.){
		gl_FragColor=waveDust(p,h,v_color0);
		return;
	}
	if(h.w==0.){
		float gap=Wall_Gap(p);
		float shade=.43*(1.-smoothstep(15.,205.,gap+fb(vec3(p/132.,t*.22))*49.))*smoothstep(-730.,-160.,gap);
		if(biome==4.){
			float canopy=gap+96.*n(vec3(p*.004,t*.22));
			shade=.30*sat(u_vfxStrike.w)*(1.-smoothstep(-60.,380.,canopy))*smoothstep(-1550.,-400.,canopy);
		}
		gl_FragColor=vec4(0.,0.,0.,shade);
		return;
	}
	vec2 r=(p-h.xy)/h.w;
	float a=h.z;
	vec2 ground=r*vec2(1.,2.);
	float d=length(ground);
	bool charged=v_color0.y==3.;
	vec3 lightTint=charged?skyRing:vec3(1.,.78,.49);
	float life=exp(-a*.33)*smoothstep(0.,.18,a);
	vec3 glow=vec3_splat(0.);
	float transmission=1.;
	if(d<90.){
		float rough=fb(vec3(r*.17,4.))+Grain(p)*.5;
		float cr=d+rough*6.;
		float rim=bell((cr-33.)/5.5);
		transmission*=1.-.64*(1.-smoothstep(22.,44.,cr));
		transmission*=1.-.48*step(.92+cr*.00082,Grain(floor(p*.65)))*sat(1.8-d/68.);
		glow+=mid*rim*sat(.14-r.y*.013+.18*rough);
	}
	vec2 sr=(r-vec2(1.,.48)*(58.*(1.-exp(-a*3.))+24.*a))/vec2(72.+a*12.,47.+a*9.);
	if(length(sr)<2.5) transmission*=1.-life*.76*bell(max(0.,length(sr)+.32*fb(vec3(p*.027,t*.12))-.22));
	transmission*=1.-life*.45*bell(d/76.);
	glow+=lightTint*flash(a)*bell(length(r)/154.)*.38;

	gl_FragColor=vec4(glow,1.-transmission)*(1.-smoothstep(6.,12.,a));
}

#else

#if VFX_WATER_PASS == 1

// Exact 1:1 fullscreen copy from s_waterSrc (scene_target) into Water.SceneCopyFb.
void main()
{
	gl_FragColor = texture2DLod(s_waterSrc, v_texcoord0, 0.0);
}

#elif VFX_WATER_PASS == 2

// Tier-safe 4-tap soft-Hermite upsampling of 256x256 POINT fluid buffers (zero cliff/rock/tier bleed).
void Water_SampleSimTierSafe(vec2 simRel, float myTier, out vec4 outVf, out vec4 outVp, out vec2 outEtaGradG)
{
	outVf = vec4_splat(0.0);
	outVp = vec4_splat(0.0);
	outEtaGradG = vec2(0.0, 0.0);
	if (myTier < 0.5 || myTier >= 127.5) return;

	vec2 texPos = simRel * WSIM_N - 0.5;
	vec2 i = floor(texPos);
	vec2 f = clamp(texPos - i, vec2_splat(0.0), vec2_splat(1.0));
	vec2 fS = mix(f, f * f * (3.0 - 2.0 * f), 0.55);

	vec2 p00 = i + vec2(0.5, 0.5);
	vec2 p10 = i + vec2(1.5, 0.5);
	vec2 p01 = i + vec2(0.5, 1.5);
	vec2 p11 = i + vec2(1.5, 1.5);

	float k00 = Wsim_NeighborKind(u_wsimOrigin.xy + p00 * 0.25, myTier);
	float k10 = Wsim_NeighborKind(u_wsimOrigin.xy + p10 * 0.25, myTier);
	float k01 = Wsim_NeighborKind(u_wsimOrigin.xy + p01 * 0.25, myTier);
	float k11 = Wsim_NeighborKind(u_wsimOrigin.xy + p11 * 0.25, myTier);

	float m00 = (k00 > 0.5 && k00 < 1.5) ? 1.0 : 0.0;
	float m10 = (k10 > 0.5 && k10 < 1.5) ? 1.0 : 0.0;
	float m01 = (k01 > 0.5 && k01 < 1.5) ? 1.0 : 0.0;
	float m11 = (k11 > 0.5 && k11 < 1.5) ? 1.0 : 0.0;

	float w00 = m00 * (1.0 - fS.x) * (1.0 - fS.y);
	float w10 = m10 * fS.x * (1.0 - fS.y);
	float w01 = m01 * (1.0 - fS.x) * fS.y;
	float w11 = m11 * fS.x * fS.y;
	float wSum = w00 + w10 + w01 + w11;
	if (wSum > 1.0e-4)
	{
		vec2 u00 = clamp(p00 * WSIM_INV_N, vec2_splat(0.0), vec2_splat(1.0));
		vec2 u10 = clamp(p10 * WSIM_INV_N, vec2_splat(0.0), vec2_splat(1.0));
		vec2 u01 = clamp(p01 * WSIM_INV_N, vec2_splat(0.0), vec2_splat(1.0));
		vec2 u11 = clamp(p11 * WSIM_INV_N, vec2_splat(0.0), vec2_splat(1.0));
		outVf = (texture2DLod(s_waterSim, u00, 0.0) * w00
			+ texture2DLod(s_waterSim, u10, 0.0) * w10
			+ texture2DLod(s_waterSim, u01, 0.0) * w01
			+ texture2DLod(s_waterSim, u11, 0.0) * w11) / wSum;
		outVp = (texture2DLod(s_waterVort, u00, 0.0) * w00
			+ texture2DLod(s_waterVort, u10, 0.0) * w10
			+ texture2DLod(s_waterVort, u01, 0.0) * w01
			+ texture2DLod(s_waterVort, u11, 0.0) * w11) / wSum;
	}

	// Centered tier-safe eta gradient (eliminates +0.5 texel shift and shoreline dark/bright halos).
	vec2 tc = floor(simRel * WSIM_N) + 0.5;
	vec2 pL = tc + vec2(-1.0, 0.0);
	vec2 pR = tc + vec2( 1.0, 0.0);
	vec2 pD = tc + vec2( 0.0,-1.0);
	vec2 pU = tc + vec2( 0.0, 1.0);
	float eC = outVf.b;
	float eL = (Wsim_NeighborKind(u_wsimOrigin.xy + pL * 0.25, myTier) > 0.5) ? texture2DLod(s_waterSim, clamp(pL * WSIM_INV_N, vec2_splat(0.0), vec2_splat(1.0)), 0.0).b : eC;
	float eR = (Wsim_NeighborKind(u_wsimOrigin.xy + pR * 0.25, myTier) > 0.5) ? texture2DLod(s_waterSim, clamp(pR * WSIM_INV_N, vec2_splat(0.0), vec2_splat(1.0)), 0.0).b : eC;
	float eD = (Wsim_NeighborKind(u_wsimOrigin.xy + pD * 0.25, myTier) > 0.5) ? texture2DLod(s_waterSim, clamp(pD * WSIM_INV_N, vec2_splat(0.0), vec2_splat(1.0)), 0.0).b : eC;
	float eU = (Wsim_NeighborKind(u_wsimOrigin.xy + pU * 0.25, myTier) > 0.5) ? texture2DLod(s_waterSim, clamp(pU * WSIM_INV_N, vec2_splat(0.0), vec2_splat(1.0)), 0.0).b : eC;
	outEtaGradG = Wsim_CellToGround(vec2(eR - eL, eU - eD) * 0.5);
}

void main()
{
	vec2 uv = Water_WorldUV(gl_FragCoord.xy);
	if (uv.x < 0.0 || uv.y < 0.0 || uv.x >= 1.0 || uv.y >= 1.0)
	{
		discard;
	}
	vec2 worldSize = 1.0 / max(u_waterView.zw, vec2(1.0e-5, 1.0e-5));
	// Sub-pixel accurate at Zoom=2/3 (_DenseScene): eliminates 4x2 bridge-parapet sawtooth overdraw!
	vec2 at = uv * worldSize - 0.5;
	vec2 cell = floor(at + 0.5);
	vec2 depthUv = uv;

	vec4 under = texture2DLod(s_vfxSurface, depthUv, 0.0);
	float rawDepth = texture2DLod(s_vfxDepth, depthUv, 0.0).r;
	float maxUnder = max(under.r, max(under.g, under.b));
	if (under.a <= 0.5 / 255.0 || under.a >= 3.5 / 255.0 || rawDepth >= 0.9999995 || maxUnder < 0.002)
	{
		discard;
	}

	float key = floor(rawDepth * 65535.0 + 0.125);
	float keyRow = 32768.0 + u_waterCam.w - key;
	float groundRow = keyRow + (at.y - cell.y);
	float coordA = (groundRow + 0.5 + u_waterCam.y) * (256.0 / 12.0);
	float coordB = (at.x + 0.5 + u_waterCam.x) * (256.0 / 24.0);
	vec3 wp = vec3((coordA + coordB) * 0.5, (coordA - coordB) * 0.5, (groundRow - at.y) / max(u_waterCam.z, 1.0e-4));

	if (u_waterOcc.w > 0.5)
	{
		float occH = texture2DLod(s_waterOcc, wp.xy * u_waterOcc.xy, 0.0).r * u_waterOcc.z;
		if (wp.z - occH >= 24.0)
		{
			discard;
		}
	}

	vec4 gw = floor(texture2DLod(s_waterGeom, depthUv, 0.0) * 255.0 + 0.5);
	float gmid = floor(gw.a / 32.0);
	if (gmid > 0.5 && gmid < 1.5 && abs(mod(key, 256.0) - gw.b) > 0.5)
	{
		discard;
	}
	// Preserve HD sheet still pools (puddles/bogs) exactly as authored.
	if (abs(gw.a - 35.0) < 0.5)
	{
		discard;
	}
	float shoreMask = (under.a < 1.5 / 255.0) ? 0.55 : ((under.a > 2.5 / 255.0) ? 0.85 : 1.0);

	float tClock = u_waterTime.y;
	float tSec = tClock * (1.0 / 15.0);
	vec2 windRaw = u_waterEnv.xy;
	float windLen = length(windRaw);
	vec2 windDir = (windLen > 1.0e-4) ? (windRaw / windLen) : vec2(0.70710678, 0.70710678);
	float wind01 = sat(u_waterEnv.z);
	float seaState = clamp(u_waterEnv.w, 0.0, 1.5);
	float wet01 = sat(u_waterWx.x);
	float rain01 = sat(u_waterWx.y);
	float night01 = sat(u_waterWx.z);
	float ion01 = sat(u_waterWx.w);
	float flash01 = max(u_waterSky.w, 0.0);

	vec2 cp = wp.xy * (1.0 / 256.0);
	float wd = 2.0;
	float wchurn = 0.0;
	vec2 wflow = vec2(0.0, 0.0);
	float wfs = 0.0;
	float bodyClass = 0.5;
	float bodyShape = 0.0;
	float surfDist = 1.5;
	float surfWide = 0.0;
	vec2 churnGrad = vec2(0.0, 0.0);

	if (u_waterGrid.z > 0.5)
	{
		vec4 fld = texture2DLod(s_waterField, VFX_WATER_FIELD_UV(cp), 0.0);
		wd = fld.r * 6.0;
		wchurn = fld.g;

		vec4 fvw = texture2DLod(s_waterField, VFX_WATER_FLOW_UV(cp), 0.0);
		wflow = (fvw.rg * 255.0 - 128.0) * (1.0 / 127.0);
		wfs = length(wflow);
		bodyClass = fvw.b;
		bodyShape = fvw.a;

		vec4 sfv = texture2DLod(s_waterField, VFX_SURF_FIELD_UV(cp), 0.0);
		// Properly decode WaterSurf signed shore distance (UNORM [0,1] -> [-1.5, +5.0]).
		surfDist = sfv.r * 6.5 - 1.5;
		surfWide = sfv.g;

		if (wchurn > 0.01)
		{
			float cgx = texture2DLod(s_waterField, VFX_WATER_FIELD_UV(cp + vec2(0.5, 0.0)), 0.0).g
				- texture2DLod(s_waterField, VFX_WATER_FIELD_UV(cp - vec2(0.5, 0.0)), 0.0).g;
			float cgy = texture2DLod(s_waterField, VFX_WATER_FIELD_UV(cp + vec2(0.0, 0.5)), 0.0).g
				- texture2DLod(s_waterField, VFX_WATER_FIELD_UV(cp - vec2(0.0, 0.5)), 0.0).g;
			churnGrad = -vec2(cgx - cgy, cgx + cgy) * 6.0;
		}
	}

	vec4 h0 = texture2DLod(s_waterHydro, Water_Hydro0UV(cp), 0.0);
	vec4 h1 = texture2DLod(s_waterHydro, Water_Hydro1UV(cp), 0.0);
	float rapids = sat(h0.r * (1.0 + 0.35 * wet01));
	float obsWake = h0.g;
	float depthHydro = max(h0.b * 4.0, 0.04);
	float plunge = sat((h0.a - 0.5) * 2.0);
	float steep = (h0.a < 0.5) ? sat(h0.a * 2.0) : 1.0;
	float brink = h1.r;
	float plungeFlux = h1.a;
	vec2 jetRaw = (h1.gb * 255.0 - 128.0) * (1.0 / 127.0);
	vec2 jetDirG = Wsim_CellToGround(jetRaw);

	// 4x sub-cell fine bathymetry + waterShare from camera-centered FineDepthTex (eliminates tile-grid shoreline steps!).
	vec2 simRel = (cp - u_wsimOrigin.xy) * (1.0 / WSIM_CELLS);
	float winMask = smoothstep(0.0, 0.06, simRel.x) * smoothstep(1.0, 0.94, simRel.x)
		* smoothstep(0.0, 0.06, simRel.y) * smoothstep(1.0, 0.94, simRel.y);
	float dFine = depthHydro;
	float waterShare4x = 1.0;
	float bedSlope = 0.0;
	vec2 shoreNorm = vec2(0.0, 0.0);
	if (winMask > 0.002)
	{
		vec2 fuv = clamp(simRel, vec2_splat(0.0), vec2_splat(1.0));
		vec2 fdC = texture2DLod(s_waterFineDepth, fuv, 0.0).rg;
		dFine = mix(depthHydro, max(fdC.r * 4.0, 0.02), winMask);
		waterShare4x = mix(1.0, fdC.g, winMask);
		float dO = 2.0 * WSIM_INV_N; // 0.5 cell central difference
		float dR = texture2DLod(s_waterFineDepth, clamp(fuv + vec2( dO, 0.0), vec2_splat(0.0), vec2_splat(1.0)), 0.0).r * 4.0;
		float dL = texture2DLod(s_waterFineDepth, clamp(fuv + vec2(-dO, 0.0), vec2_splat(0.0), vec2_splat(1.0)), 0.0).r * 4.0;
		float dU = texture2DLod(s_waterFineDepth, clamp(fuv + vec2(0.0,  dO), vec2_splat(0.0), vec2_splat(1.0)), 0.0).r * 4.0;
		float dD = texture2DLod(s_waterFineDepth, clamp(fuv + vec2(0.0, -dO), vec2_splat(0.0), vec2_splat(1.0)), 0.0).r * 4.0;
		vec2 gradDG = Wsim_CellToGround(vec2(dR - dL, dU - dD)) * winMask;
		bedSlope = length(gradDG);
		shoreNorm = (bedSlope > 1.0e-4) ? (-gradDG / bedSlope) : vec2(0.0, 0.0);
	}
	else if (u_waterGrid.z > 0.5)
	{
		float dO = 0.5 * u_waterGrid.w;
		float dR = texture2DLod(s_waterHydro, Water_Hydro0UV(cp + vec2(0.5, 0.0)), 0.0).b * 4.0;
		float dL = texture2DLod(s_waterHydro, Water_Hydro0UV(cp - vec2(0.5, 0.0)), 0.0).b * 4.0;
		float dU = texture2DLod(s_waterHydro, Water_Hydro0UV(cp + vec2(0.0, 0.5)), 0.0).b * 4.0;
		float dD = texture2DLod(s_waterHydro, Water_Hydro0UV(cp - vec2(0.0, 0.5)), 0.0).b * 4.0;
		vec2 gradDG = Wsim_CellToGround(vec2(dR - dL, dU - dD));
		bedSlope = length(gradDG);
		shoreNorm = (bedSlope > 1.0e-4) ? (-gradDG / bedSlope) : vec2(0.0, 0.0);
	}

	// Tier-safe upsampling of live 2D GPU fluid solver (vel, eta, foam, curl, pressure, tke).
	float simMask = winMask * clamp(u_wsimOrigin.z, 0.0, 1.0);
	vec2 dummyJet;
	float myTier = Wsim_TierAt(cp, dummyJet);
	vec4 simS0 = vec4_splat(0.0);
	vec4 simVp = vec4_splat(0.0);
	vec2 simEtaGradG = vec2(0.0, 0.0);
	if (simMask > 0.002 && myTier >= 0.5 && myTier < 127.5)
	{
		Water_SampleSimTierSafe(simRel, myTier, simS0, simVp, simEtaGradG);
		vec2 simFlowG = Wsim_CellToGround(simS0.xy) * 0.30;
		wflow = mix(wflow, clamp(simFlowG, vec2_splat(-1.8), vec2_splat(1.8)), 0.78 * simMask);
		wfs = max(wfs, length(wflow));
	}
	else if (simMask > 0.002 && waterShare4x > 0.02)
	{
		vec2 djNb;
		float tNb = Wsim_TierAt(cp + vec2(0.25, 0.0), djNb);
		if (tNb < 0.5 || tNb >= 127.5) tNb = Wsim_TierAt(cp + vec2(-0.25, 0.0), djNb);
		if (tNb < 0.5 || tNb >= 127.5) tNb = Wsim_TierAt(cp + vec2(0.0, 0.25), djNb);
		if (tNb < 0.5 || tNb >= 127.5) tNb = Wsim_TierAt(cp + vec2(0.0, -0.25), djNb);
		if (tNb >= 0.5 && tNb < 127.5)
		{
			Water_SampleSimTierSafe(simRel, tNb, simS0, simVp, simEtaGradG);
			simS0.a *= smoothstep(0.04, 0.45, waterShare4x);
			vec2 simFlowG = Wsim_CellToGround(simS0.xy) * 0.30;
			wflow = mix(wflow, clamp(simFlowG, vec2_splat(-1.8), vec2_splat(1.8)), 0.78 * simMask);
			wfs = max(wfs, length(wflow));
		}
	}
	float simCurl = abs(simVp.r) * simMask;

	vec4 disp = vec4(0.0, 0.0, 0.0, 0.0);
	if (u_waterDisp.x > 0.0)
	{
		disp = texture2DLod(s_waterDisp, cp * u_waterDisp.y, 0.0) * vec4(u_waterDisp.xxx, u_waterDisp.w);
		disp.xy *= 1.0 / (1.0 + 0.6 * length(disp.xy));
	}

	vec2 g = vec2(at.x + u_waterCam.x, (at.y + u_waterCam.y) * 2.0);
	vec3 localLight = texture2DLod(s_waterLight, clamp(uv, vec2_splat(0.0), vec2_splat(1.0)), 0.0).rgb;

	// Fetch- & regime-scaled 6-band JONSWAP Gerstner spectrum with Eikonal refraction & wave-current steepening.
	vec2 grad = vec2_splat(0.0);
	float eta = 0.0;
	float jacobian = 1.0;
	float effDepthWave = max(dFine, brink * 1.15);
	Water_EvalGerstner(g, tSec, windDir, effDepthWave, bedSlope, shoreNorm, wflow, bodyClass, bodyShape, wind01, seaState, false, grad, eta, jacobian);
	// Suppress isotropic wave chop smoothly over the accelerating glassy waterfall rollover lip.
	grad *= mix(1.0, 0.25, smoothstep(0.25, 0.95, brink));
	grad += simEtaGradG * (1.10 * simMask);
	eta += simS0.b * (0.24 * simMask);

	// Origin-safe centered dual-phase advected river wavelets (ZERO dot(g, flowDir) moire in eddies!).
	vec2 vFlowG = ((simMask > 0.05) ? Wsim_CellToGround(simS0.xy) : (wflow * 2.6)) * 33.941125;
	float vLen = length(vFlowG);
	float flowMax = 125.0;
	if (vLen > flowMax) vFlowG *= flowMax / vLen;
	vec2 flowDir = (wfs > 0.004) ? (wflow / wfs) : vec2(0.70710678, 0.70710678);
	vec2 flowPerp = vec2(-flowDir.y, flowDir.x);

	float cycleSec = 1.45;
	float ft = u_waterTime.x / cycleSec;
	float ph0 = fract(ft);
	float ph1 = fract(ft + 0.5);
	float fw = 1.0 - abs(2.0 * ph0 - 1.0);
	vec2 g0 = g - vFlowG * ((ph0 - 0.5) * cycleSec);
	vec2 g1 = g - vFlowG * ((ph1 - 0.5) * cycleSec);

	float rapidFoam = 0.0;
	if (wfs > 0.04 || rapids > 0.02 || brink > 0.05)
	{
		float stretchPerp = mix(1.20, 1.95, brink);
		float stretchAlong = mix(0.45, 0.18, brink);
		vec2 p0 = g0 * 0.062 + vec2(13.7, 4.3);
		vec2 p1 = g1 * 0.062 + vec2(13.7, 4.3);
		vec3 rn0 = Water_Noised2(p0) * 0.65 + Water_Noised2(p0 * 1.92 + flowDir * 0.35 + vec2(5.1, 9.7)) * 0.35;
		vec3 rn1 = Water_Noised2(p1) * 0.65 + Water_Noised2(p1 * 1.92 + flowDir * 0.35 + vec2(5.1, 9.7)) * 0.35;
		vec3 rn = mix(rn1, rn0, fw);
		float gAlong = dot(rn.yz, flowDir);
		float gPerp = dot(rn.yz, flowPerp);
		vec2 rGrad = (flowDir * (gAlong * stretchAlong) + flowPerp * (gPerp * stretchPerp)) * 0.062;
		float flowBoost = clamp(wfs * 0.85 + rapids * 1.15 + brink * 1.10, 0.0, 1.65);
		grad += rGrad * (0.72 * flowBoost);

		// Anchored shallow-bar standing-wave hydraulic pillows for supercritical chutes (Froude > 0.42).
		float froude = sat((wfs * (1.0 + 0.85 * rapids)) / sqrt(max(dFine, 0.16)));
		if (rapids > 0.04 || froude > 0.42)
		{
			vec2 sp = g * 0.075 + vec2(sin(tSec * 2.1) * 0.18, cos(tSec * 1.7) * 0.18);
			vec3 sn = Water_Noised2(sp);
			float ridge = pow(sat(1.0 - abs(sn.x * 2.0 - 1.0)), 2.2);
			grad += flowDir * (sn.y * 0.18 * max(rapids, (froude - 0.42) * 1.4));
			float streak = mix(Water_Noise2(p1 * 1.55 + vec2(7.1, 2.3)), Water_Noise2(p0 * 1.55 + vec2(7.1, 2.3)), fw);
			rapidFoam = sat(rapids * (0.16 + 0.44 * ridge + 0.42 * smoothstep(0.46, 0.82, streak)));
		}
	}

	// Upstream Rouse M2 brink drawdown tilt -> bends Pass 2 normal smoothly into Pass 3 parabolic nappe (~38 deg).
	if (brink > 0.02)
	{
		vec2 bDirG = (dot(jetDirG, jetDirG) > 0.05) ? normalize(jetDirG) : flowDir;
		float b2 = brink * brink;
		float bRoll = 0.22 * brink * sqrt(max(brink, 0.0)) + 0.68 * b2 * b2;
		grad -= bDirG * bRoll;
	}

	// Capillary ripples, dispersive 2-ring raindrops, live vortex micro-swirl, displacement wakes, plunge ripples & impacts.
	float capAmp = (0.58 + 0.52 * wind01 + 0.42 * rain01 + 0.36 * rapids) * mix(1.0, 0.32, smoothstep(0.25, 0.95, brink));
	grad += Water_CapillaryGrad(g, tClock, windDir, capAmp);
	vec2 rainGrad = Water_RainRings(g, tClock, rain01, false) * (0.34 + 0.28 * night01);
	grad += rainGrad;
	grad += disp.xy * 0.65;

	float plungeStrength = max(plunge, wchurn * (1.0 - brink));
	if (plungeStrength > 0.02)
	{
		vec2 od = churnGrad + ((wfs > 0.004) ? flowDir * 0.08 : vec2(0.0, 0.0));
		vec2 odir = od / max(length(od), 1.0e-4);
		float rph = (1.0 - plungeStrength) * 19.2 - 6.2831853 * fract(2.0 * (u_waterTime.z * (1.0 / 40.0)));
		grad += odir * (0.20 * smoothstep(0.0, 1.0, plungeStrength) * cos(rph));
	}

	vec3 sunD = u_waterSun.xyz / max(length(u_waterSun.xyz), 1.0e-5);
	int impCount = int(u_waterStorm.w + 0.5);
	float impactFoam = 0.0;
	float impactBubble = 0.0;
	float impactSilt = 0.0;
	float impactShadow = 0.0;
	BRANCH if (impCount > 0)
	{
		vec2 sunCell = Wsim_GroundToCell(sunD.xy);
		float phiLoc = smoothstep(0.05, 0.65, dFine);
		float shoalK = 1.0 + 0.35 * (1.0 - phiLoc);
		float shoalAmp = 0.45 + 0.55 * phiLoc;
		LOOP for (int ii = 0; ii < 16; ++ii)
		{
			if (ii >= impCount) break;
			vec4 impP = u_waterImpPos[ii];
			vec4 impM = u_waterImpMeta[ii];
			float maxAge = max(impM.y, 0.01);
			float age = impP.w;
			if (age < 0.0 || age >= maxAge || impM.x <= 0.001) continue;
			float r0 = max(impM.w, 6.0);
			float c1 = max(impP.z, 35.0);
			float r1 = r0 + c1 * age;
			float w1 = max(16.0, 0.85 * r0) + 0.14 * c1 * age;
			float outerR = r1 + 2.6 * w1;
			vec2 dLep = wp.xy - impP.xy;
			float d2 = dot(dLep, dLep);
			if (d2 > outerR * outerR) continue;

			vec4 impK = u_waterImpKin[ii];
			float distLep = sqrt(max(d2, 1.0e-4));
			vec2 dirL = (distLep > 0.5) ? (dLep / distLep) : vec2(0.70710678, 0.70710678);
			vec2 dirG = Wsim_CellToGround(dirL);
			vec2 skewG = Wsim_CellToGround(impK.xy);
			float dirBias = clamp(1.0 + 0.42 * dot(dirG, skewG), 0.58, 1.42);
			float k1 = clamp(0.135 / (1.0 + r0 * 0.046), 0.042, 0.115) * shoalK;
			float k2 = clamp(k1 * 1.65, 0.070, 0.175);
			float age01 = age / maxAge;
			float lifeFade = (1.0 - age01) * exp(-age * (0.58 / maxAge));
			float cylSpread = rsqrt(1.0 + distLep / max(r0 * 2.6, 32.0));
			float baseAmp = impM.x * lifeFade * cylSpread * dirBias * shoalAmp;

			// Band 1: Fast long lead gravity precursor swell (phase rolls forward at 1.45*c1).
			float dr1 = distLep - r1;
			float u1 = dr1 / max(w1, 8.0);
			float env1 = exp(-0.5 * u1 * u1);
			float ph1 = k1 * (dr1 - 0.45 * c1 * age);
			float cph1 = cos(ph1);
			float slope1 = env1 * (-sin(ph1) * 0.84 - (u1 / max(w1 * k1, 0.5)) * cph1 * 0.30);
			float eta1 = env1 * cph1 * 0.25;

			// Band 2: Trailing shorter chirped gravity-capillary packet (longer ahead, shorter behind).
			float c2 = 0.58 * c1;
			float r2 = r0 + c2 * age;
			float w2 = max(14.0, 0.72 * r0) + 0.24 * c2 * age;
			float dr2 = distLep - r2;
			float u2 = dr2 / max(w2, 8.0);
			float env2 = exp(-0.5 * u2 * u2) * smoothstep(0.05, 0.22, age);
			float chirp = clamp(dr2 / max(2.2 * w2, 12.0), -1.0, 1.0);
			float ph2 = k2 * (dr2 - 0.275 * dr2 * chirp - 0.50 * c2 * age);
			float cph2 = cos(ph2);
			float slope2 = env2 * (-sin(ph2) * 0.72);
			float eta2 = env2 * cph2 * 0.16;

			// Band 3: Secondary Worthington collapse rebound wave (ordnance/heavy/bluff).
			float tCol = max(impM.z, 0.08);
			float tReb = age - (tCol + 0.26);
			float slope3 = 0.0;
			float eta3 = 0.0;
			float crest3 = 0.0;
			if (r0 >= 14.0 && tReb > 0.0)
			{
				float c3 = 0.76 * c1;
				float r3 = 0.50 * r0 + c3 * tReb;
				float w3 = max(14.0, 0.65 * r0) + 0.18 * c3 * tReb;
				float dr3 = distLep - r3;
				float u3 = dr3 / max(w3, 8.0);
				float env3 = exp(-0.5 * u3 * u3) * smoothstep(0.0, 0.14, tReb) * 0.82;
				float ph3 = (k1 * 1.25) * (dr3 - 0.40 * c3 * tReb);
				float cph3 = cos(ph3);
				slope3 = env3 * (-sin(ph3) * 0.74);
				eta3 = env3 * cph3 * 0.17;
				crest3 = env3 * smoothstep(0.18, 0.88, cph3) * 0.58;
			}

			float slopeTot = (slope1 + slope2 + slope3) * baseAmp;
			grad += dirG * clamp(slopeTot * 1.62, -1.85, 1.85);
			eta += (eta1 + eta2 + eta3) * baseAmp;
			float crestFoam = (env1 * smoothstep(0.12, 0.86, cph1) * 0.78 + env2 * smoothstep(0.22, 0.88, cph2) * 0.52 + crest3)
				* min(impM.x, 1.50) * lifeFade * dirBias;
			impactFoam = max(impactFoam, clamp(crestFoam, 0.0, 0.86));

			// Central cavity depression, buoyant subsurface bubble bloom, and shallow bed-silt cloud.
			float cavR = max(r0 * 1.45, 22.0);
			if (distLep < cavR * 2.6)
			{
				float cavAge = smoothstep(0.0, 0.04, age) * (1.0 - smoothstep(tCol * 0.65, tCol * 1.35, age));
				float rn = distLep / cavR;
				grad -= dirG * (rn * exp(-rn * rn * 1.6) * cavAge * min(impM.x, 1.4) * 0.48);
				impactFoam = max(impactFoam, exp(-sq((rn - 0.72) / 0.34)) * cavAge * min(impM.x, 1.3) * 0.62);

				float bubOn = smoothstep(tCol * 0.70, tCol + 0.22, age) * (1.0 - smoothstep(maxAge * 0.55, maxAge, age));
				float bubR = cavR * (0.95 + 0.85 * sqrt(sat(age01)));
				float bubD = exp(-sq(distLep / max(bubR, 12.0)) * 1.8) * bubOn * min(impM.x, 1.35);
				float siltK = sat(impK.z);
				impactBubble = max(impactBubble, bubD * (1.0 - 0.75 * siltK));
				impactSilt = max(impactSilt, exp(-sq(distLep / max(bubR * 1.25, 16.0)) * 1.5)
					* smoothstep(0.02, 0.16, age) * (1.0 - age01) * siltK * min(impM.x * 1.15, 1.1));
			}

			// Day-only sun-offset shadow footprint cast onto the water by tall crowns/columns.
			float hEff = impK.w;
			if (hEff > 18.0 && night01 < 0.85)
			{
				vec2 shVec = dLep + sunCell * (0.38 * hEff);
				float shR = max(r0 * 1.15 + 0.24 * hEff, 24.0);
				float shDot = dot(shVec, shVec) / (shR * shR);
				if (shDot < 2.2)
				{
					impactShadow = max(impactShadow, exp(-shDot * 1.85) * smoothstep(18.0, 120.0, hEff));
				}
			}
		}
	}

	// Curl-noise domain warp anchored to live flow & vorticity curl (pixel-sharp at Zoom=2/3!).
	vec3 nw0 = Water_Noised2(g0 * 0.052 + vec2(3.7, 11.1));
	vec3 nw1 = Water_Noised2(g1 * 0.052 + vec2(3.7, 11.1));
	vec2 cw0 = vec2(nw0.z, -nw0.y);
	vec2 cw1 = vec2(nw1.z, -nw1.y);
	if (simCurl > 0.05)
	{
		grad += mix(cw1, cw0, fw) * min(simCurl * 0.14, 0.35);
	}

	float bankCalm = mix(mix(0.45, 1.0, smoothstep(0.05, 0.55, dFine)), 1.0, brink);
	grad *= bankCalm * 1.05;
	vec3 N = normalize(vec3(-grad.x, -grad.y, 1.0));
	// True Tiberian Sun 48x24 isometric viewing angle (30 deg elevation).
	vec3 V = vec3(0.0, 0.866025, 0.500000);

	// -------------------------------------------------------------------------
	// STOCK-PRESERVING REFRACTION OF s_waterScene (authoritative base canvas!)
	// Preserves 100% of _DepthFine seabed, cliff/bridge cast shadows, 520 px
	// fs_waterfx reflections & girder soffits, Hover MLRS downwash, rock mirrors,
	// depth-sorted 3D bridge/unit mirrors, GPU_LIGHT_WORLD shadowed lights, god rays!
	// -------------------------------------------------------------------------
	float fMacroRaw = sat(simS0.a * simMask * 0.78);
	float refrAmp = min(dFine, 1.35) * 3.8 * (1.0 - 0.65 * brink) * (1.0 - 0.55 * fMacroRaw);
	vec2 refrPos = clamp(at + 0.5 + N.xy * refrAmp, vec2_splat(0.5), worldSize - 0.5);
	vec2 refrUv = refrPos * u_waterView.zw;
	vec4 refrCheck = texture2DLod(s_vfxSurface, refrUv, 0.0);
	float refrKey = floor(texture2DLod(s_vfxDepth, refrUv, 0.0).r * 65535.0 + 0.125);
	if (refrCheck.a <= 0.5 / 255.0 || refrCheck.a >= 3.5 / 255.0 || abs(refrKey - key) > 8.0)
	{
		refrPos = clamp(at + 0.5, vec2_splat(0.5), worldSize - 0.5);
		refrCheck = under;
	}
	vec3 sceneHere = texture2DLod(s_waterScene, Water_SceneUV(refrPos), 0.0).rgb;
	vec3 dynLight = max(sceneHere - refrCheck.rgb, vec3_splat(0.0));
	vec3 darkRefl = max(refrCheck.rgb - sceneHere, vec3_splat(0.0));

	// Analytical reference luminance (ZERO double-darkening by day, ZERO crushing at night!).
	float deepK = smoothstep(0.12, 1.80, dFine + 0.55 * wchurn);
	vec3 lumaW = vec3(0.299, 0.587, 0.114);
	float skyLuma = max(dot(u_waterSky.rgb, lumaW), 0.30);
	float snowK = u_waterTint0.w;
	float refDay = mix(0.285, 0.195, deepK) * (1.0 + 0.32 * snowK) * skyLuma;
	float refNight = 0.052 * (1.0 + 0.25 * snowK);
	float sea01 = sat(seaState);
	float refLuma = mix(refDay, refNight, night01) * (1.0 - 0.18 * sea01);
	// De-glint base luminance using both unrefracted and refracted _RtWorld samples.
	float uLuma = min(dot(min(under.rgb, vec3_splat(0.55)), lumaW),
		dot(min(refrCheck.rgb, vec3_splat(0.55)), lumaW) * 1.12);
	float rawRatio = uLuma / max(refLuma, 0.015);
	float sceneAmb = clamp(rawRatio, 0.0, 1.20);
	float sunVis = smoothstep(0.46, 0.86, rawRatio);
	float shroudVis = smoothstep(0.002, 0.018, maxUnder);

	// Base water starts from Stock's complete lit+shadowed+reflected pixel (zero regression!).
	vec3 waterCol = sceneHere;

	// Zero-mean 3D wave-slope relief shading (sharpens Gerstner + Navier-Stokes swells while preserving cast shadows!).
	vec3 keyDir = normalize(mix(vec3(sunD.xy, max(sunD.z, 0.35)), vec3(-0.35, -0.55, 0.78), night01 * 0.65));
	float swellShade = clamp((dot(N, keyDir) - 0.54) * 1.55, -0.28, 0.36) * (0.40 + 0.60 * sceneAmb);
	waterCol *= (1.0 + swellShade) * (1.0 - impactShadow * 0.22 * (1.0 - night01) * sunVis);

	// Subtle depth- & shadow-conserving Beer-Lambert clarity tint + aerated plunge-pool glacial-jade scattering.
	float darkKeep = 1.0 - smoothstep(0.02, 0.14, dot(darkRefl, lumaW));
	float tintMask = smoothstep(0.08, 0.85, dFine) * darkKeep * sceneAmb * 0.26 * (1.0 - brink * 0.6);
	vec3 volCol = Water_VolumeBase(deepK, sceneAmb, night01);
	waterCol = mix(waterCol, volCol, tintMask);

	float bubbleCloud = sat(plunge * 0.55 + smoothstep(0.45, 1.05, fMacroRaw) * 0.32 + impactBubble * 0.72) * (1.0 - brink);
	if (bubbleCloud > 0.01)
	{
		vec3 aeratedJade = mix(vec3(0.24, 0.48, 0.52), vec3(0.08, 0.16, 0.24), night01) * (0.20 + 0.80 * sceneAmb)
			+ dynLight * 0.45;
		waterCol = mix(waterCol, aeratedJade, bubbleCloud * mix(0.28, 0.14, night01));
	}
	if (impactSilt > 0.01)
	{
		vec3 siltCol = Water_SiltColor(sceneAmb, night01, flash01, ion01, dynLight * 0.55);
		waterCol = mix(waterCol, siltCol, sat(impactSilt * 0.55) * (1.0 - brink));
	}

	// Fast analytical chromatic caustics (strictly gated by sunVis in clear sunlit shallows; ZERO glow in shadows/brink!).
	float turbidity = 0.50 * sea01 + 0.45 * rapids + 0.60 * wchurn + 0.22 * rain01;
	float causticDepth = smoothstep(0.04, 0.18, dFine) * (1.0 - smoothstep(0.38, 1.38, dFine));
	float causticClear = (1.0 - sat(turbidity * 0.85)) * (1.0 - wchurn) * (1.0 - brink);
	float causticGate = causticDepth * causticClear * darkKeep;
	if (causticGate > 0.008)
	{
		vec3 cIrr = u_waterSunCol.rgb * (u_waterSun.w * sunVis * sq(1.0 - night01))
			+ max(localLight - vec3_splat(0.10), vec3_splat(0.0)) * 1.15;
		if (dot(cIrr, vec3_splat(1.0)) > 0.01)
		{
			vec2 pc = g * 0.032 + N.xy * (1.25 * dFine) - sunD.xy * (0.50 * dFine);
			vec2 cDisp = N.xy * (0.09 * dFine);
			float cG = Water_CausticField(pc, tSec);
			float cB = Water_CausticField(pc + cDisp, tSec);
			float cR = max(0.0, 1.85 * cG - 0.85 * cB);
			waterCol += vec3(cR * 0.88, cG, cB * 1.12) * cIrr * (causticGate * 0.24);
		}
	}

	// Emerald/teal crest SSS + liquid-glass waterfall brink-lip SSS (strictly shadow-gated!).
	float crestThin = smoothstep(0.015, 0.19, eta) * smoothstep(1.08, 0.42, jacobian);
	float backLit = 0.25 + 0.75 * sq(sat(0.55 + 0.45 * dot(N.xy, -sunD.xy)));
	float sssMask = max(crestThin * backLit * 1.15, smoothstep(0.70, 1.0, brink) * 0.14) * darkKeep;
	if (sssMask > 0.005)
	{
		vec3 sssIrr = u_waterSunCol.rgb * (u_waterSun.w * sunVis * (1.0 - night01 * 0.88))
			+ vec3(0.24, 0.40, 0.72) * (u_waterMoon.w * sceneAmb * 0.40)
			+ dynLight * 0.75;
		waterCol += Water_SssTint() * sssIrr * sssMask;
	}

	// Subtle physical Schlick Fresnel sky-dome sheen on wave backs (attenuated under shadows & dark bridge reflections!).
	float ndv = sat(dot(N, V));
	float c1 = 1.0 - ndv;
	float c2 = c1 * c1;
	float fresPhys = 0.0204 + 0.9796 * (c2 * c2 * c1);
	float skyVis = mix(0.25, 1.0, sunVis) * (1.0 - night01) + sceneAmb * night01;
	float fresSky = clamp(fresPhys * 0.85, 0.0, 0.36) * darkKeep * (0.30 + 0.70 * skyVis) * (1.0 - 0.55 * wchurn);
	vec3 skyCol = Water_SkyDome(reflect(-V, N));
	waterCol = mix(waterCol, skyCol, fresSky);

	// Pixel-sharp curl-warped cellular bubble-lace foam from live GPU fluid solver (ZERO 0.34 floor, ZERO blocky texels!).
	float warpAmp = 4.0 + 7.5 * sat(simCurl * 0.35 + fMacroRaw * 0.45);
	vec2 gw0 = g0 + cw0 * warpAmp;
	vec2 gw1 = g1 + cw1 * warpAmp;
	float med0 = 1.0 - abs(Water_Noise2(gw0 * 0.088 + vec2(4.1, 8.7)) * 2.0 - 1.0);
	float med1 = 1.0 - abs(Water_Noise2(gw1 * 0.088 + vec2(4.1, 8.7)) * 2.0 - 1.0);
	float fine0 = pow(sat(1.0 - abs(Water_Noise2(gw0 * 0.230 + vec2(17.3, 2.9)) * 2.0 - 1.0)), 1.5);
	float fine1 = pow(sat(1.0 - abs(Water_Noise2(gw1 * 0.230 + vec2(17.3, 2.9)) * 2.0 - 1.0)), 1.5);
	float lace = mix(0.52 * med1 + 0.48 * fine1, 0.52 * med0 + 0.48 * fine0, fw);

	float liveSimFoam = 0.0;
	if (fMacroRaw > 0.03)
	{
		float thresh = 1.0 - fMacroRaw * 0.80;
		float feather = mix(0.12, 0.22, 1.0 - fMacroRaw);
		float laceMask = smoothstep(thresh - feather, thresh + feather * 0.65, lace) * smoothstep(0.03, 0.14, fMacroRaw);
		float denseCore = smoothstep(0.68, 1.35, simS0.a * simMask) * (0.26 + 0.74 * lace);
		liveSimFoam = sat(max(laceMask, denseCore));
	}

	// Open-sea Jacobian whitecaps (strictly gated away from calm ponds and waterfall brink).
	float capBreak = smoothstep(0.84, 0.34, jacobian);
	float whitecap = capBreak * smoothstep(0.30, 0.72, lace) * smoothstep(0.12, 0.48, sea01 + wind01 * 0.45) * (1.0 - brink);

	// Keep static rock/plunge foam crisp alongside live GPU fluid spirals!
	float obsFoam = sat(obsWake * (0.35 + 0.65 * smoothstep(0.38, 0.80, lace))) * (1.0 - simMask * 0.35);
	float lipBoil = sat(smoothstep(0.68, 0.98, plunge) * (0.22 + 0.78 * lace) * 0.72) * (1.0 - brink);
	float brinkStreak = (brink > 0.06) ? (smoothstep(0.10, 0.92, brink) * smoothstep(0.50, 0.86, lace) * 0.36) : 0.0;

	// Multi-wave asymmetric shore swash using fine 4x bathymetry (ZERO cell-grid dashed fences, suppressed at brink!).
	float shoreFoam = 0.0;
	float swashGate = (1.0 - smoothstep(0.08, 0.32, max(max(wchurn, plunge), brink))) * (surfWide > 0.05 && surfDist < -0.15 ? 0.2 : 1.0);
	if (dFine < 1.35 && swashGate > 0.02 && (bodyClass > 0.18 || sea01 > 0.12))
	{
		float dWarp = dFine + 0.14 * (Water_Noise2(g * 0.014) - 0.5) + 0.05 * (Water_Noise2(g * 0.038 + vec2(11.2, 1.3)) - 0.5);
		float phiC = (1.25 + 0.55 * sea01 + 0.25 * wind01) * tSec + 2.8 * Water_Noise2(g * 0.0055 + vec2(3.1, 7.4));
		float pm0 = fract(phiC * 0.15915494);
		float pm1 = fract(pm0 + 0.5);
		float s0 = (pm0 < 0.35) ? (1.0 - sq(1.0 - pm0 / 0.35)) : (1.0 - pow(max((pm0 - 0.35) / 0.65, 0.0), 1.65));
		float s1 = (pm1 < 0.35) ? (1.0 - sq(1.0 - pm1 / 0.35)) : (1.0 - pow(max((pm1 - 0.35) / 0.65, 0.0), 1.65));
		float Rsw = (0.12 + 0.28 * sea01 + 0.12 * wind01) * (0.35 + 0.65 * bodyClass) * (1.0 - 0.62 * steep);
		float del0 = dWarp - (0.03 + Rsw * (1.0 - s0));
		float del1 = dWarp - (0.03 + Rsw * (1.0 - s1));
		float wLip = 0.038 + 0.028 * sea01;
		float f0 = smoothstep(0.0, 0.12, pm0) * (1.0 - 0.65 * smoothstep(0.45, 1.0, pm0))
			* (0.80 * exp(-sq(del0 / wLip)) + 0.36 * exp(-max(del0, 0.0) / 0.15) * smoothstep(-0.03, 0.02, del0));
		float f1 = smoothstep(0.0, 0.12, pm1) * (1.0 - 0.65 * smoothstep(0.45, 1.0, pm1))
			* (0.80 * exp(-sq(del1 / wLip)) + 0.36 * exp(-max(del1, 0.0) / 0.15) * smoothstep(-0.03, 0.02, del1));
		shoreFoam = sat(max(f0, f1) * smoothstep(0.28, 0.78, lace) * (0.28 + 0.52 * sea01 + 0.22 * wind01) * swashGate * 0.62);
	}

	float dispFoam = sat(disp.w * 1.10);
	float foam = 1.0 - (1.0 - whitecap) * (1.0 - rapidFoam * 0.85) * (1.0 - obsFoam)
		* (1.0 - shoreFoam) * (1.0 - lipBoil) * (1.0 - brinkStreak) * (1.0 - impactFoam) * (1.0 - dispFoam) * (1.0 - liveSimFoam);
	foam = clamp(foam, 0.0, 0.82) * (1.0 - brink * 0.18);

	// 2-lobe GGX sun/moon sparkle + glassy meniscus rollover lip highlight + raindrop-ring specular catch!
	float troughVis = smoothstep(-0.32, 0.14, eta) * (1.0 - 0.75 * foam);
	vec3 Hsun = normalize(sunD + V);
	float ndhS = max(dot(N, Hsun), 0.0);
	float roughA = mix(clamp(0.046 + 0.11 * sea01 + 0.065 * rain01, 0.040, 0.25), 0.035, smoothstep(0.55, 1.0, brink));
	float sunSpec = Water_Ggx(ndhS, roughA) * 0.85 + Water_Ggx(ndhS, roughA * 2.4) * 0.24;
	vec3 specAdd = u_waterSunCol.rgb * (u_waterSun.w * sunSpec * troughVis * sunVis * (1.0 - night01 * 0.92));

	vec3 moonD = u_waterMoon.xyz / max(length(u_waterMoon.xyz), 1.0e-5);
	vec3 Hmoon = normalize(moonD + V);
	float ndhM = max(dot(N, Hmoon), 0.0);
	float nightReflAmb = mix(sceneAmb, max(sceneAmb, 0.72), night01);
	float moonDrive = max(u_waterMoon.w, 0.46 * night01) * max(sceneAmb, 0.55 * night01);
	float moonSpec = Water_Ggx(ndhM, roughA * 1.15) * 0.75 + Water_Ggx(ndhM, roughA * 2.6) * 0.24;
	specAdd += vec3(0.58, 0.74, 0.98) * (moonDrive * moonSpec * troughVis);

	// Live dynamic light & Tiberium shimmer across wave normals + raindrop rings (shadow-exact from dynLight!).
	float rainCatch = 1.0 + 0.65 * sat(length(rainGrad) * 2.2) * rain01;
	vec3 localBounce = localLight * (0.30 + 1.10 * fresPhys + 0.80 * max(0.0, N.y)) * rainCatch * mix(0.30, 2.40, night01) * (1.0 - 0.42 * foam) * nightReflAmb;
	vec3 dynRipple = dynLight * (0.22 + 0.52 * max(0.0, N.y)) * rainCatch * mix(0.28, 1.45, night01) * (1.0 - 0.45 * foam);
	vec3 lightAdd = specAdd + localBounce + dynRipple;

	// Anisotropic rippled vertical light pillars with tight AABB early-out & asymptotic headroom compression.
	int lightCount = int(u_waterTint2.w + 0.5);
	float pillarBoost = mix(0.70, 2.85, night01) * nightReflAmb;
	for (int li = 0; li < 12; ++li)
	{
		if (li >= lightCount) break;
		vec4 lp = u_waterLightPos[li];
		vec4 lc = u_waterLightCol[li];
		float reach = max(lp.w, 1.0) * mix(1.0, 1.35, night01);
		float dxPx = at.x - lp.x;
		float dyPx = at.y - lp.y;
		if (abs(dxPx) > reach * 0.48 || dyPx < -reach * 0.32 || dyPx > reach * 1.65) continue;
		float ay = dyPx / reach;
		float vFall = (dyPx >= 0.0)
			? (exp(-sq(clamp(ay, 0.0, 1.6)) * 1.35) * clamp(1.0 - max(0.0, ay - 0.85) / 0.75, 0.0, 1.0))
			: exp(-sq((-dyPx) / max(reach * 0.25, 1.0e-3)) * 3.0);
		if (vFall > 1.0e-4)
		{
			float spread = max(0.0, min(ay, 1.5));
			float halfW = max(reach * (0.055 + 0.055 * sea01 + (0.085 + 0.05 * sea01) * spread), 1.8);
			float lx = (dxPx - (N.x * halfW * 1.65 + N.y * halfW * 0.35)) / halfW;
			float ripBreak = clamp(1.0 - 0.42 * min(1.0, abs(N.y) * 1.35 + abs(N.x) * 0.65), 0.35, 1.0);
			lightAdd += lc.rgb * (lc.w * pillarBoost * vFall * exp(-lx * lx * 1.25) * ripBreak * rainCatch * (1.0 - 0.50 * foam));
		}
	}

	// Asymptotic headroom compression prevents neon/lamp/sun blowout while keeping night highlights vivid.
	vec3 room = max(vec3_splat(1.0) - waterCol, vec3_splat(0.01));
	waterCol += room * (vec3_splat(1.0) - exp(-lightAdd / room));

	// Composite aerated foam using exact scene lighting (zero unshadowed white carpet in cliff/bridge shadows!).
	vec3 foamLit = Water_FoamColor(sceneAmb, night01, flash01, ion01, dynLight + localLight * 0.65);
	if (impactSilt > 0.02)
	{
		foamLit = mix(foamLit, Water_SiltColor(sceneAmb, night01, flash01, ion01, dynLight + localLight * 0.45), sat(impactSilt * 0.65));
	}
	waterCol = mix(waterCol, foamLit, foam * 0.76);

	waterCol *= shroudVis;
	float outA = shoreMask * smoothstep(0.0, 0.20, max(waterShare4x, brink));
	gl_FragColor = vec4(waterCol * outA, outA);
}

#elif VFX_WATER_PASS == 3

// Interpolation-safe: K0 (v_texcoord1.x) is pure continuous per-vertex depthKey.
// Kind is constant per quad: floor(v_texcoord1.w + 0.0001).
//   0 = Continuous parabolic waterfall nappe strip (with upstream rollover apron tau in [-0.28, 1.08])
//   1 = Curved plunge boil crown (live s_waterSim surge)
//   2 = Ballistic rebounding spray droplet
//   3 = Combat water-impact steam puff (waterfall mist is handled solely by Stock FallMist!)
void main()
{
	float code = v_texcoord1.x;
	float kind = floor(v_texcoord1.w + 0.0001);
	float param = clamp(fract(v_texcoord1.w) * 2.0, 0.0, 1.0);

	vec2 uv = Water_WorldUV(gl_FragCoord.xy);
	if (uv.x < 0.0 || uv.y < 0.0 || uv.x >= 1.0 || uv.y >= 1.0)
	{
		discard;
	}
	float rawDepth = texture2DLod(s_vfxDepth, uv, 0.0).r;
	float sceneKey = floor(rawDepth * 65535.0 + 0.125);
	float occ = (rawDepth >= 0.9999995) ? 1.0 : smoothstep(-2.0, 4.0, sceneKey - code);
	if (occ <= 0.004)
	{
		discard;
	}
	vec4 surfC = texture2DLod(s_vfxSurface, uv, 0.0);
	float maxSurf = max(surfC.r, max(surfC.g, surfC.b));
	float shroudKeep = smoothstep(0.002, 0.020, maxSurf);
	if (shroudKeep <= 0.004)
	{
		discard;
	}

	float night01 = sat(u_waterWx.z);
	float ion01 = sat(u_waterWx.w);
	float flash01 = max(u_waterSky.w, 0.0);
	float tSec = u_waterTime.y * (1.0 / 15.0);
	vec3 localLight = texture2DLod(s_waterLight, uv, 0.0).rgb;
	vec3 sunD = u_waterSun.xyz / max(length(u_waterSun.xyz), 1.0e-5);
	vec3 V = vec3(0.0, 0.866025, 0.500000);
	vec2 worldSize = 1.0 / max(u_waterView.zw, vec2(1.0e-5, 1.0e-5));
	vec2 at = uv * worldSize - 0.5;
	float sceneAmb = mix(clamp(dot(surfC.rgb, vec3(0.299, 0.587, 0.114)) / 0.24, 0.18, 1.15),
		clamp(dot(surfC.rgb, vec3(0.299, 0.587, 0.114)) / 0.055, 0.28, 1.15), night01);

	vec2 pv = v_texcoord0;
	float alpha = 0.0;
	vec3 col = vec3_splat(0.0);

	BRANCH if (kind < 3.5)
	{
		BRANCH if (kind < 1.5)
		{
			BRANCH if (kind < 0.5)
			{
				// Kind 0: continuous parabolic nappe strip (U = U_world cells, V = tau free-fall time, K1 = chainInvTf, K2 = dropFactor).
				float uWorld = pv.x;
				float tau = pv.y;
				float chainInvTf = max(v_texcoord1.y, 0.25);
				float dropFactor = max(v_texcoord1.z, 0.25);
				float vigor = 0.5 + 1.5 * param;
				float edgeMask = v_color0.b;
				float hasUp = v_color0.a;
				vec2 dirG = normalize(v_color0.rg + vec2(1.0e-5, 0.0));

				// Mass-conservation sheet thinning: delta(tau)/delta_0 = 1 / sqrt(1 + dropFactor * max(tau, 0)^2).
				float tauPos = max(tau, 0.0);
				float thinRatio = rsqrt(1.0 + dropFactor * tauPos * tauPos);

				// Exact Lagrangian scroll (no dual-phase pulsing/ghosting!).
				float scroll = mod(tSec * chainInvTf, 256.0);
				vec2 stA = vec2(uWorld * 4.4, tau * 2.1 - scroll * 2.1);
				float warp = (Water_Noise2(vec2(uWorld * 2.1, tau * 1.4 - scroll * 1.4)) - 0.5) * 0.26 * (0.35 + 0.65 * tauPos);
				vec3 nA = Water_Noised2(stA + vec2(warp, 0.0));
				vec3 nB = Water_Noised2(vec2(uWorld * 9.8 + 3.7, tau * 4.2 - scroll * 4.2) + vec2(warp * 1.6, 0.0));
				float braid = nA.x * 0.62 + nB.x * 0.38;

				// Curved 3D parabolic sheet normal perturbed by filament slope.
				float theta = (tau < 0.0) ? mix(0.05, 0.32, smoothstep(-0.28, 0.0, tau)) : atan(sqrt(dropFactor) * tauPos);
				vec3 N0 = normalize(vec3(dirG * sin(theta), cos(theta)));
				vec2 perpG = vec2(-dirG.y, dirG.x);
				vec3 N = normalize(N0 + vec3(perpG * (nA.y * 0.28 + nB.y * 0.16), 0.0));

				// Rayleigh-Taylor / Kelvin-Helmholtz aeration ramp: translucent liquid lip -> whitewater filaments.
				float instab = smoothstep(0.04, 0.78, tauPos) * (0.72 + 0.32 * vigor);
				float aer = clamp(instab * (0.30 + 0.85 * smoothstep(0.28, 0.76, braid)) + 0.18 * (1.0 - thinRatio) * nB.x, 0.0, 0.94);
				float lipCrest = exp(-sq((tau + 0.04) / 0.22)) * (0.35 + 0.65 * smoothstep(0.32, 0.78, braid));
				aer = clamp(max(aer, lipCrest * 0.52), 0.0, 0.90);

				// Refract background cliff/water through the translucent liquid sheet without darkening Stock's bright curtain.
				vec2 bgPos = clamp(at + 0.5 + N.xy * (3.6 * thinRatio), vec2_splat(0.5), worldSize - 0.5);
				vec3 bg = texture2DLod(s_waterScene, Water_SceneUV(bgPos), 0.0).rgb;
				float dSheet = 0.52 * thinRatio;
				vec3 T = exp(-vec3(1.85, 0.72, 0.36) * dSheet);
				vec3 liquidCol = mix(bg, bg * mix(vec3_splat(1.0), T, 0.32) + Water_VolumeBase(0.28, sceneAmb, night01) * 0.28, 0.55);

				// Fresnel sky reflection + meniscus GGX specular + backlit thin-sheet SSS.
				float ndv = sat(dot(N, V));
				float fres = clamp(0.02 + 0.65 * pow(max(1.0 - ndv, 1.0e-5), 4.0), 0.02, 0.55) * (1.0 - 0.65 * aer);
				liquidCol = mix(liquidCol, Water_SkyDome(reflect(-V, N)), fres * (0.35 + 0.65 * sceneAmb));
				vec3 Hsun = normalize(sunD + V);
				float roughA = mix(0.040, 0.18, aer);
				float gSpec = Water_Ggx(max(dot(N, Hsun), 0.0), roughA) * (1.0 - night01 * 0.88) * sceneAmb;
				float backLit = 0.30 + 0.70 * sq(max(dot(V, -sunD), 0.0));
				liquidCol += Water_SssTint() * (u_waterSunCol.rgb * u_waterSun.w * (1.0 - night01 * 0.85) + localLight * 1.15)
					* (0.25 + 0.75 * thinRatio) * backLit * sceneAmb * 0.65;
				liquidCol += u_waterSunCol.rgb * u_waterSun.w * gSpec * 0.55;

				// Volumetric self-shadowing across aerated filaments + wrap-lit directional shading.
				float selfAO = mix(0.62, 1.0, smoothstep(0.16, 0.76, braid)) * mix(1.0, 0.82, smoothstep(0.76, 1.06, tau));
				float wrapLit = 0.40 + 0.60 * max(dot(N, sunD), 0.0);
				vec3 foamCol = Water_FoamColor(sceneAmb, night01, flash01, ion01, localLight * mix(0.60, 1.85, night01)) * selfAO * wrapLit;
				col = mix(liquidCol, foamCol, aer) + localLight * (0.25 + 0.45 * aer) * mix(0.60, 1.85, night01);

				// Organic flank breakup (NO seam between interior nodes!), smooth rollover apron feather, plunge skirt fade.
				float sideFade = smoothstep(0.0, 0.30, edgeMask + (braid - 0.5) * 0.22);
				float topFeather = (hasUp > 0.5) ? smoothstep(-0.56, -0.08, tau) : smoothstep(0.0, 0.14, tau);
				float botFeather = 1.0 - smoothstep(0.95, 1.12, tau);
				alpha = occ * shroudKeep * sideFade * topFeather * botFeather * mix(0.24, 0.76, aer);
			}
			else
			{
				// Kind 1: continuous curved plunge boil crown (modulated by cellular foam & local light).
				float seed = v_texcoord1.z;
				float rad = length(pv);
				if (rad >= 1.0) discard;
				float ang = atan2(pv.y, pv.x);
				float nBoil = Water_Noise2(vec2(ang * 2.4 + seed * 4.1, rad * 5.2 - tSec * 2.8));
				float nCell = 1.0 - abs(Water_Noise2(pv * 6.2 + vec2(tSec * 1.4, -tSec * 1.6) + seed * 7.3) * 2.0 - 1.0);
				float ring = exp(-sq((rad - 0.48) / 0.28));
				float core = exp(-rad * rad * 3.8);
				float body = smoothstep(1.0, 0.20, rad) * (0.34 * core + 0.58 * ring) * smoothstep(0.24, 0.78, nBoil * 0.46 + nCell * 0.54);
				alpha = v_color0.a * occ * shroudKeep * clamp(body, 0.0, 0.70);
				col = Water_FoamColor(sceneAmb, night01, flash01, ion01, localLight * mix(0.60, 1.85, night01)) * (0.72 + 0.34 * nCell);
			}
		}
		else
		{
			BRANCH if (kind < 2.5)
			{
				// Kind 2: slender shutter-blurred ballistic droplet bead (rounded teardrop, crisp white-silver GGX glint, warm mud only in shallows).
				float vy = (pv.y - 0.34) / ((pv.y < 0.34) ? 0.34 : 0.66);
				float widthAt = mix(0.76, 0.36, smoothstep(0.26, 0.98, pv.y));
				float ux = pv.x / max(widthAt, 0.24);
				float r2 = ux * ux * 1.35 + vy * vy * 1.05;
				if (r2 >= 1.0) discard;
				float elong = smoothstep(5.5, 13.0, v_texcoord1.z);
				float bead = mix(1.0, 0.82 + 0.18 * sin(pv.y * 12.566 + param * 25.13), elong * smoothstep(0.28, 0.90, pv.y));
				float drop = exp(-r2 * 2.4) * (1.0 - r2) * bead;
				vec3 Nd = normalize(vec3(clamp(ux, -1.0, 1.0) * 0.82, clamp(vy, -1.0, 1.0) * 0.82, sqrt(max(1.0 - r2, 0.10))));
				vec3 Hsun = normalize(sunD + V);
				vec3 moonD = u_waterMoon.xyz / max(length(u_waterMoon.xyz), 1.0e-5);
				vec3 Hmoon = normalize(moonD + V);
				float ambDrop = mix(sceneAmb, mix(0.96, 0.72, night01), 0.60);
				float sGgx = Water_Ggx(max(dot(Nd, Hsun), 0.0), 0.085) * u_waterSun.w * (1.0 - night01 * 0.90) * ambDrop;
				float mGgx = Water_Ggx(max(dot(Nd, Hmoon), 0.0), 0.10) * max(u_waterMoon.w, 0.48 * night01) * max(ambDrop, 0.60 * night01);

				// Sample dynamic lamp/Tiberium/flash irradiance at both fragment uv and the droplet's water-plane base!
				float baseRow = 32768.0 + u_waterCam.w - code;
				float baseUvY = clamp((baseRow + 0.5) * u_waterView.w, uv.y, min(uv.y + 0.28, 1.0));
				vec3 baseLight = texture2DLod(s_waterLight, vec2(uv.x, baseUvY), 0.0).rgb;
				vec3 baseScene = texture2DLod(s_waterScene, Water_SceneUV(vec2(clamp(at.x + 0.5, 0.5, worldSize.x - 0.5), clamp(baseRow + 0.5, 0.5, worldSize.y - 0.5))), 0.0).rgb;
				vec3 baseSurf = texture2DLod(s_vfxSurface, vec2(uv.x, baseUvY), 0.0).rgb;
				vec3 baseFlash = max(baseScene - baseSurf, vec3_splat(0.0));
				vec3 dropLight = max(localLight, baseLight * 0.90) + baseFlash * 0.72;

				// Detect warm mud droplets from vertex color (R > B) without ever tinting clear water droplets green!
				float dropMud = smoothstep(0.04, 0.22, v_color0.r - v_color0.b);
				vec3 clearDrop = Water_SplashFoamColor(ambDrop, night01, flash01, ion01)
					+ dropLight * mix(0.85, 2.05, night01);
				vec3 mudDrop = Water_SiltColor(ambDrop, night01, flash01, ion01, dropLight * 0.95);
				vec3 baseDrop = mix(clearDrop, mudDrop, dropMud * 0.85);
				vec3 sunGlintCol = mix(vec3(0.95, 0.98, 1.0), u_waterSunCol.rgb, 0.20);
				vec3 rawCol = baseDrop * (0.86 + 0.24 * smoothstep(0.0, 0.45, drop))
					+ sunGlintCol * min(sGgx * 0.72, 1.15) * (1.0 - 0.55 * dropMud)
					+ vec3(0.68, 0.82, 1.0) * min(mGgx * 0.55, 0.70);
				col = Water_SplashTonemap(rawCol, night01);
				alpha = clamp(v_color0.a * 1.15, 0.0, 0.96) * occ * shroudKeep * drop;
			}
			else
			{
				// Kind 3: combat/debris water-impact spray mist & shallow silt veil (waterfall mist stays Stock FallMist!).
				float age01 = sat(v_texcoord1.y);
				float seed = v_texcoord1.z;
				float siltK = smoothstep(0.12, 0.85, param);
				float rad = length(pv);
				if (rad >= 1.0) discard;
				float env = smoothstep(1.0, 0.22, rad) * smoothstep(0.0, 0.14, age01) * (1.0 - smoothstep(0.55, 1.0, age01));
				vec3 fCoord = vec3(pv * 0.24 + vec2(seed * 2.7, tSec * 0.03), seed * 1.3 + age01 * 0.22);
				vec2 f0 = texture3DLod(s_vfxField, fCoord, 0.0).rg;
				float billowN = smoothstep(0.28, 0.82, dot(f0, vec2(0.55, 0.45)));
				float softDepth = (rawDepth >= 0.9999995) ? 1.0 : smoothstep(-4.0, 14.0, sceneKey - code);

				float baseRow = 32768.0 + u_waterCam.w - code;
				float baseUvY = clamp((baseRow + 0.5) * u_waterView.w, uv.y, min(uv.y + 0.28, 1.0));
				vec3 baseLight = texture2DLod(s_waterLight, vec2(uv.x, baseUvY), 0.0).rgb;
				vec3 baseScene = texture2DLod(s_waterScene, Water_SceneUV(vec2(clamp(at.x + 0.5, 0.5, worldSize.x - 0.5), clamp(baseRow + 0.5, 0.5, worldSize.y - 0.5))), 0.0).rgb;
				vec3 baseSurf = texture2DLod(s_vfxSurface, vec2(uv.x, baseUvY), 0.0).rgb;
				vec3 mistLight = max(localLight, baseLight * 0.90) + max(baseScene - baseSurf, vec3_splat(0.0)) * 0.72;

				float litBoost = smoothstep(0.04, 0.35, max(mistLight.r, max(mistLight.g, mistLight.b)));
				float maxA = mix(0.45, mix(0.14, 0.24, litBoost), night01);
				alpha = min(v_color0.a * env * (0.30 + 0.70 * billowN), maxA) * occ * shroudKeep * softDepth;
				float ambMist = mix(sceneAmb, mix(0.92, 0.65, night01), 0.50);
				vec3 mistFoam = Water_SplashFoamColor(ambMist, night01, flash01, ion01) + mistLight * mix(0.75, 1.80, night01);
				vec3 mistSilt = Water_SiltColor(ambMist, night01, flash01, ion01, mistLight * 0.95);
				col = Water_SplashTonemap(mix(mistFoam, mistSilt, siltK * 0.88) * (0.82 + 0.22 * billowN), night01);
			}
		}
	}
	else
	{
		BRANCH if (kind < 4.5)
		{
			// Kind 4: 3D organic Edgerton milk-crown / chaotic turbulent spray curtain (zero uniform lotus petals, zero pistachio tint).
			float age01 = sat(v_texcoord1.y);
			float seed = v_texcoord1.z;
			float siltK = smoothstep(0.12, 0.85, param);
			float facing = sat(v_color0.b);
			vec2 outG = normalize(v_color0.rg + vec2(1.0e-5, 0.0));
			vec2 perpG = vec2(-outG.y, outG.x);

			// Multi-scale domain warp & 3D billowing turbulence -> chaotic organic rim & feathery mist wisps!
			float thetaU = pv.x * 0.15915494;
			float irregA = Water_Noise2(vec2(thetaU * 0.78 + seed * 2.3, age01 * 0.85 + seed));
			float irregB = Water_Noise2(vec2(thetaU * 1.95 - seed * 4.1, pv.y * 1.9 - age01 * 2.4));
			float warpU = (irregB - 0.5) * 1.40 + (irregA - 0.5) * 0.90;
			float ang1 = pv.x + warpU + seed * 3.7;
			float ang2 = pv.x * 1.618 + warpU * 1.35 + seed * 9.1;
			float waveCusp = 0.50 * (0.5 + 0.5 * cos(ang1)) + 0.28 * (0.5 + 0.5 * cos(ang2)) + 0.22 * irregA;

			vec2 st = vec2(pv.x * 0.22 + warpU * 0.26 + seed * 2.1, pv.y * 3.4 - age01 * 3.5);
			vec3 nA = Water_Noised2(st);
			vec3 nB = Water_Noised2(st * vec2(2.4, 2.1) + vec2(4.7, -age01 * 2.2));
			vec2 f3 = texture3DLod(s_vfxField, vec3(thetaU * 0.44 + seed * 0.7, pv.y * 0.56 - age01 * 0.45, seed * 0.31 + age01 * 0.18), 0.0).rg;
			float foamCloud = dot(f3, vec2(0.55, 0.45));
			float lig = nA.x * 0.42 + nB.x * 0.28 + foamCloud * 0.30;

			// Organic ragged rim + soft billowing spray feather + detached fine spray wisps above rimH.
			float rimH = clamp(0.48 + 0.32 * waveCusp + 0.24 * (foamCloud - 0.36) + 0.16 * (nB.x - 0.5) - 0.10 * age01, 0.28, 0.99);
			float overRim = pv.y - rimH;
			float topMask = 1.0 - smoothstep(-0.26, 0.06, overRim - (nB.x - 0.5) * 0.14);
			float wispBead = smoothstep(0.56, 0.85, nB.x * foamCloud * 1.48) * exp(-sq(max(overRim, 0.0) / 0.14)) * (1.0 - smoothstep(0.86, 1.0, pv.y));
			float envTop = sat(max(topMask, wispBead * 0.82));
			if (envTop <= 0.008) discard;

			// Late-life liquid film fenestration (preserves churning foam ribs).
			float crestFoamBand = exp(-sq(max(rimH - pv.y, 0.0) / 0.22)) * (0.45 + 0.55 * foamCloud);
			float holeGate = smoothstep(0.46, 0.94, age01) * smoothstep(0.14, 0.34, pv.y) * (1.0 - 0.78 * crestFoamBand);
			float sheetKeep = smoothstep(holeGate * 0.60 - 0.08, holeGate * 0.60 + 0.18, lig);
			if (sheetKeep <= 0.01) discard;

			// Base-to-plume dynamic lighting: capture GALITE lamps, Tiberium glow, and surface explosion flashes!
			float baseRow = 32768.0 + u_waterCam.w - code;
			float baseUvY = clamp((baseRow + 0.5) * u_waterView.w, uv.y, min(uv.y + 0.28, 1.0));
			vec3 baseLight = texture2DLod(s_waterLight, vec2(uv.x, baseUvY), 0.0).rgb;
			vec3 baseScene = texture2DLod(s_waterScene, Water_SceneUV(vec2(clamp(at.x + 0.5, 0.5, worldSize.x - 0.5), clamp(baseRow + 0.5, 0.5, worldSize.y - 0.5))), 0.0).rgb;
			vec3 baseSurf = texture2DLod(s_vfxSurface, vec2(uv.x, baseUvY), 0.0).rgb;
			vec3 baseFlash = max(baseScene - baseSurf, vec3_splat(0.0));
			vec3 splashLight = max(localLight, baseLight * (1.0 - 0.24 * pv.y)) + baseFlash * (0.95 - 0.30 * pv.y);

			float tilt = mix(0.32, 0.62, pv.y);
			vec3 N0 = normalize(vec3(outG * cos(tilt), sin(tilt)));
			vec3 N = normalize(N0 + vec3(perpG * (nA.y * 0.26 + nB.y * 0.16), (nA.z - 0.5) * 0.14));
			float ambEff = mix(sceneAmb, mix(0.98, 0.72, night01), 0.55 * pv.y + 0.25);
			float aer = clamp(0.48 + 0.36 * smoothstep(0.20, 0.74, lig) + 0.44 * crestFoamBand + 0.14 * age01, 0.0, 0.97);

			// Shroud-safe background refraction desaturated cool-blue so teal river water never turns bright white spray green!
			float thin = 1.0 - 0.55 * aer;
			vec2 bgPos = clamp(at + 0.5 + N.xy * (3.6 * thin), vec2_splat(0.5), worldSize - 0.5);
			vec3 bg = texture2DLod(s_waterScene, Water_SceneUV(bgPos), 0.0).rgb;
			if (max(bg.r, max(bg.g, bg.b)) < 0.004)
			{
				bg = texture2DLod(s_waterScene, Water_SceneUV(clamp(at + 0.5, vec2_splat(0.5), worldSize - 0.5)), 0.0).rgb;
			}
			float bgL = dot(bg, vec3(0.299, 0.587, 0.114));
			vec3 bgClean = mix(bg, vec3(bgL * 0.88, bgL * 0.95, bgL * 1.08), 0.52 * (1.0 - siltK));
			vec3 volBase = mix(
				mix(vec3(0.16, 0.30, 0.45), vec3(0.08, 0.15, 0.28), night01) * (0.60 + 0.40 * ambEff),
				Water_SiltColor(ambEff, night01, flash01, ion01, vec3_splat(0.0)),
				siltK * 0.88);
			vec3 liquidCol = mix(bgClean, volBase, mix(0.32, 0.65, siltK));

			float ndv = sat(abs(dot(N, V)));
			float fres = clamp(0.04 + 0.68 * pow(max(1.0 - ndv, 1.0e-5), 3.6), 0.04, 0.56) * (1.0 - 0.52 * aer) * (1.0 - 0.58 * siltK);
			liquidCol = mix(liquidCol, Water_SkyDome(reflect(-V, N)), fres * (0.45 + 0.55 * ambEff));
			vec3 Hsun = normalize(sunD + V);
			float gSpec = Water_Ggx(max(dot(N, Hsun), 0.0), mix(0.048, 0.15, aer)) * u_waterSun.w * (1.0 - night01 * 0.88) * ambEff;
			float backLit = 0.30 + 0.70 * sq(sat((dot(V, -sunD) + 0.40) / 1.40));
			float rimThin = (0.35 + 0.65 * (1.0 - ndv)) * smoothstep(0.14, 0.88, pv.y);
			// Cool sky-aqua rim SSS (B > G > R, zero green bias) or earthy ochre in shallow mud!
			vec3 sssTint = mix(vec3(0.06, 0.18, 0.30), vec3(0.45, 0.32, 0.16), siltK * 0.85);
			vec3 neutralSun = mix(vec3(0.92, 0.96, 1.0), u_waterSunCol.rgb, 0.20);
			vec3 sssIrr = neutralSun * (u_waterSun.w * ambEff * (1.0 - night01 * 0.88))
				+ vec3(0.28, 0.42, 0.66) * (max(u_waterMoon.w, 0.38 * night01) * night01 * 0.35);

			// Sculpted sunlit whitewater folds (cool slate-blue shadows B > G > R) + dynamic light outside wrapLit!
			float baseAO = mix(0.76, 1.0, smoothstep(0.0, 0.24, pv.y));
			float bowlAO = mix(0.84, 1.0, facing);
			float selfAO = mix(0.64, 1.0, smoothstep(0.14, 0.78, lig)) * baseAO * bowlAO;
			float wrapLit = 0.56 + 0.44 * sat((dot(N, sunD) + 0.35) / 1.35);
			vec3 shadowTint = mix(vec3(0.68, 0.79, 0.95), vec3(0.84, 0.74, 0.60), siltK);
			vec3 foamAmb = mix(
				Water_SplashFoamColor(ambEff, night01, flash01, ion01),
				Water_SiltColor(ambEff, night01, flash01, ion01, vec3_splat(0.0)),
				siltK * 0.88);
			vec3 foamCol = foamAmb * selfAO * mix(shadowTint, vec3_splat(1.0), wrapLit);
			vec3 dynAlbedo = mix(vec3(0.86, 0.89, 0.94), vec3(0.78, 0.62, 0.40), siltK * 0.75);
			vec3 rawCol = mix(liquidCol * mix(0.88, 1.0, baseAO * bowlAO), foamCol, aer)
				+ sssTint * sssIrr * (backLit * rimThin * 0.55)
				+ neutralSun * min(gSpec * 0.52, 0.90) * (1.0 - 0.55 * siltK)
				+ splashLight * dynAlbedo * mix(0.85, 2.20, night01) * (0.80 + 0.20 * selfAO);
			col = Water_SplashTonemap(rawCol, night01);

			float baseFeather = smoothstep(0.0, 0.12, pv.y);
			float tipSoft = mix(1.0, 0.58 + 0.42 * foamCloud, smoothstep(0.68, 0.98, pv.y));
			alpha = v_color0.a * occ * shroudKeep * baseFeather * envTop * sheetKeep * tipSoft * mix(0.68, 0.95, max(aer, crestFoamBand));
		}
		else
		{
			BRANCH if (kind < 5.5)
			{
				// Kind 5: Worthington central jet spire / towering turbulent hydrodynamic water column (crisp sunlit white-blue, zero green).
				float age01 = sat(v_texcoord1.y);
				float seed = v_texcoord1.z;
				float siltK = smoothstep(0.12, 0.85, param);
				float colStyle = sat(v_color0.r);
				float collapseK = sat(v_color0.g);
				float backBoost = sat(v_color0.b);

				// Vertical flow-advected internal water filaments + 3D billowing turbulent foam folds.
				float flowScroll = -age01 * 5.2 + collapseK * collapseK * 6.4;
				float freqX = mix(2.6, 5.2, colStyle);
				float freqY = mix(3.4, 5.8, colStyle);
				vec2 fUV = vec2(pv.x * freqX + seed * 3.1, pv.y * freqY + flowScroll);
				vec3 n1 = Water_Noised2(fUV);
				vec3 n2 = Water_Noised2(fUV * vec2(2.1, 1.9) + vec2(7.3, flowScroll * 0.45));
				vec2 f3 = texture3DLod(s_vfxField, vec3(pv.x * 0.42 + seed * 0.8, pv.y * 0.65 + flowScroll * 0.12, seed * 0.47 + age01 * 0.22), 0.0).rg;
				float billow = dot(f3, vec2(0.55, 0.45));
				float filament = n1.x * 0.46 + n2.x * 0.28 + billow * 0.26;

				// Apical Taylor-Culick pinch-off necking on sleek Worthington spires + organic turbulent edge erosion.
				float pinch = (1.0 - smoothstep(0.25, 0.80, colStyle)) * (1.0 - 0.65 * collapseK);
				float neck = 1.0 - 0.22 * pinch * exp(-sq((pv.y - 0.78) / 0.08)) + 0.18 * pinch * exp(-sq((pv.y - 0.91) / 0.07));
				float edgeR = neck * (0.86 + 0.26 * (filament - 0.44) * (0.48 + 0.52 * colStyle + 0.45 * collapseK));
				float ax = abs(pv.x) / max(edgeR, 0.12);
				float topRound = smoothstep(1.0, 0.84, pv.y + 0.14 * ax * ax - (billow - 0.5) * 0.08);
				if (ax >= 1.06 || topRound <= 0.005) discard;

				float frayCut = smoothstep(0.38, 0.95, collapseK) * (0.44 + 0.28 * smoothstep(0.15, 0.85, pv.y));
				float bodyMask = smoothstep(1.05, 0.44, ax) * topRound * smoothstep(frayCut * 0.60 - 0.10, frayCut * 0.60 + 0.22, filament);
				if (bodyMask <= 0.008) discard;

				// Base-to-plume dynamic lighting: capture GALITE lamps, Tiberium glow, and surface explosion flashes!
				float baseRow = 32768.0 + u_waterCam.w - code;
				float baseUvY = clamp((baseRow + 0.5) * u_waterView.w, uv.y, min(uv.y + 0.28, 1.0));
				vec3 baseLight = texture2DLod(s_waterLight, vec2(uv.x, baseUvY), 0.0).rgb;
				vec3 baseScene = texture2DLod(s_waterScene, Water_SceneUV(vec2(clamp(at.x + 0.5, 0.5, worldSize.x - 0.5), clamp(baseRow + 0.5, 0.5, worldSize.y - 0.5))), 0.0).rgb;
				vec3 baseSurf = texture2DLod(s_vfxSurface, vec2(uv.x, baseUvY), 0.0).rgb;
				vec3 baseFlash = max(baseScene - baseSurf, vec3_splat(0.0));
				vec3 splashLight = max(localLight, baseLight * (1.0 - 0.24 * pv.y)) + baseFlash * (0.95 - 0.30 * pv.y);

				float cx = clamp(pv.x / max(edgeR, 0.15), -1.0, 1.0);
				float cylZ = sqrt(max(1.0 - cx * cx, 0.06));
				vec3 N = normalize(vec3(cx * 0.82 + (n1.y * 0.28 + n2.y * 0.18), -0.32 + (n1.z * 0.18), cylZ));
				float ambEff = mix(sceneAmb, mix(0.98, 0.72, night01), 0.55 * pv.y + 0.25);
				float aer = clamp(mix(0.62, 0.90, colStyle) + 0.28 * smoothstep(0.18, 0.74, filament) + 0.12 * collapseK, 0.0, 0.98);

				float thin = 1.0 - 0.55 * aer;
				vec2 bgPos = clamp(at + 0.5 + N.xy * (3.6 * thin), vec2_splat(0.5), worldSize - 0.5);
				vec3 bg = texture2DLod(s_waterScene, Water_SceneUV(bgPos), 0.0).rgb;
				if (max(bg.r, max(bg.g, bg.b)) < 0.004)
				{
					bg = texture2DLod(s_waterScene, Water_SceneUV(clamp(at + 0.5, vec2_splat(0.5), worldSize - 0.5)), 0.0).rgb;
				}
				float bgL = dot(bg, vec3(0.299, 0.587, 0.114));
				vec3 bgClean = mix(bg, vec3(bgL * 0.88, bgL * 0.95, bgL * 1.08), 0.52 * (1.0 - siltK));
				vec3 volCol = mix(
					mix(vec3(0.18, 0.32, 0.48), vec3(0.10, 0.18, 0.32), night01) * (0.60 + 0.40 * ambEff),
					Water_SiltColor(ambEff, night01, flash01, ion01, vec3_splat(0.0)),
					siltK * 0.88);
				vec3 liquidCol = mix(bgClean, volCol, mix(0.38, 0.68, siltK));

				float baseAO = mix(0.74, 1.0, smoothstep(0.0, 0.24, pv.y));
				float selfAO = mix(0.62, 1.0, smoothstep(0.14, 0.78, filament)) * baseAO;
				float wrapLit = 0.54 + 0.46 * sat((dot(N, sunD) + 0.35) / 1.35);
				vec3 shadowTint = mix(vec3(0.66, 0.78, 0.95), vec3(0.84, 0.74, 0.60), siltK);
				vec3 foamBase = mix(
					Water_SplashFoamColor(ambEff, night01, flash01, ion01),
					Water_SiltColor(ambEff, night01, flash01, ion01, vec3_splat(0.0)),
					siltK * 0.88);
				vec3 foamCol = foamBase * selfAO * mix(shadowTint, vec3_splat(1.0), wrapLit);

				// Crisp sunlit outer spray ribs + cool sky-aqua backlit rim SSS + dynamic lamp/flash light!
				float ndv = sat(dot(N, V));
				float backLit = 0.30 + 0.70 * sq(sat((dot(V, -sunD) + 0.40) / 1.40));
				float rimSss = (0.38 + 0.62 * (1.0 - ndv)) * (0.50 + 0.50 * backBoost);
				vec3 sssTint = mix(vec3(0.06, 0.18, 0.30), vec3(0.45, 0.32, 0.16), siltK * 0.85);
				vec3 neutralSun = mix(vec3(0.92, 0.96, 1.0), u_waterSunCol.rgb, 0.20);
				vec3 sssIrr = neutralSun * (u_waterSun.w * ambEff * (1.0 - night01 * 0.88))
					+ vec3(0.28, 0.42, 0.66) * (max(u_waterMoon.w, 0.38 * night01) * night01 * 0.35);
				vec3 Hsun = normalize(sunD + V);
				float gSpec = Water_Ggx(max(dot(N, Hsun), 0.0), mix(0.055, 0.16, aer)) * u_waterSun.w * (1.0 - night01 * 0.88) * ambEff;
				float ribCatch = smoothstep(0.50, 0.90, filament) * u_waterSun.w * (1.0 - night01 * 0.88) * ambEff;
				vec3 dynAlbedo = mix(vec3(0.86, 0.89, 0.94), vec3(0.78, 0.62, 0.40), siltK * 0.75);

				vec3 rawCol = mix(liquidCol * mix(0.86, 1.0, baseAO), foamCol, aer)
					+ sssTint * sssIrr * (backLit * rimSss * 0.55)
					+ neutralSun * (min(gSpec * 0.46, 0.85) + ribCatch * 0.22 * (1.0 - 0.65 * siltK))
					+ splashLight * dynAlbedo * mix(0.85, 2.25, night01) * (0.80 + 0.20 * selfAO);
				col = Water_SplashTonemap(rawCol, night01);

				float baseFeather = smoothstep(0.0, 0.10, pv.y);
				alpha = v_color0.a * occ * shroudKeep * baseFeather * bodyMask * mix(0.80, 0.96, aer);
			}
			else
			{
				// Kind 6: Subsurface buoyant bubble plume & boiling foam collar (strictly gated to water pixels!).
				if (surfC.a <= 0.5 / 255.0 || surfC.a >= 3.5 / 255.0) discard;
				float age01 = sat(v_texcoord1.y);
				float seed = v_texcoord1.z;
				float siltK = smoothstep(0.12, 0.85, param);
				float coll01 = sat(v_color0.r);
				vec2 q = pv - v_color0.gb * (0.14 * smoothstep(0.0, 0.5, age01));
				float rad = length(q);
				if (rad >= 1.0) discard;
				float ang = atan2(q.y, q.x);
				float nRad = Water_Noise2(vec2(ang * 2.5 + seed * 3.9, rad * 4.8 - age01 * 4.2));
				float nCell = 1.0 - abs(Water_Noise2(q * 6.4 + vec2(seed * 6.1, -age01 * 2.4)) * 2.0 - 1.0);
				float nFine = pow(max(sat(1.0 - abs(Water_Noise2(q * 13.5 + vec2(-seed * 4.3, age01 * 3.1)) * 2.0 - 1.0)), 1.0e-5), 1.4);
				float lace = nCell * 0.56 + nFine * 0.44;

				vec3 baseScene = texture2DLod(s_waterScene, Water_SceneUV(clamp(at + 0.5, vec2_splat(0.5), worldSize - 0.5)), 0.0).rgb;
				vec3 collarLight = localLight + max(baseScene - surfC.rgb, vec3_splat(0.0)) * 0.90;
				float ambCollar = mix(sceneAmb, mix(0.95, 0.68, night01), 0.42);

				float edgeClip = smoothstep(1.0, 0.22, rad);
				float cavDark = (1.0 - coll01) * exp(-rad * rad * 6.5) * 0.42;
				float ringMask = exp(-sq((rad - mix(0.52, 0.62, coll01)) / 0.26)) * smoothstep(0.18, 0.74, nRad * 0.45 + lace * 0.55);
				float bubDome = coll01 * exp(-rad * rad * 2.4) * (0.58 + 0.42 * nRad);
				float boilFoam = coll01 * exp(-rad * rad * 3.0) * smoothstep(0.22, 0.72, lace);

				float foamW = clamp(ringMask * 0.88 + boilFoam * 0.94, 0.0, 0.96) * edgeClip;
				float subW = clamp(bubDome * 0.72, 0.0, 0.70) * edgeClip;
				float darkW = clamp(cavDark, 0.0, 0.38) * edgeClip;

				vec3 cavCol = Water_VolumeBase(0.85, ambCollar, night01) * 0.55;
				vec3 subCol = mix(
					mix(vec3(0.22, 0.46, 0.62), vec3(0.12, 0.24, 0.40), night01) * (0.48 + 0.52 * ambCollar)
						+ collarLight * mix(0.55, 1.35, night01),
					Water_SiltColor(ambCollar, night01, flash01, ion01, collarLight * 0.90),
					siltK * 0.90);
				vec3 dynAlbedo = mix(vec3(0.86, 0.89, 0.94), vec3(0.78, 0.62, 0.40), siltK * 0.75);
				vec3 foamCol = mix(
					Water_SplashFoamColor(ambCollar, night01, flash01, ion01),
					Water_SiltColor(ambCollar, night01, flash01, ion01, vec3_splat(0.0)),
					siltK * 0.84) * (0.82 + 0.24 * lace)
					+ collarLight * dynAlbedo * mix(0.80, 1.95, night01);
				float totW = max(darkW + subW + foamW, 1.0e-4);
				vec3 rawCol = (cavCol * darkW + subCol * subW + foamCol * foamW) / totW;
				col = Water_SplashTonemap(rawCol, night01);
				alpha = v_color0.a * occ * shroudKeep * clamp(max(foamW, max(subW * 0.86, darkW * 0.72)), 0.0, 0.92);
			}
		}
	}

	if (alpha <= 0.002)
	{
		discard;
	}
	gl_FragColor = vec4(col * alpha, alpha);
}

#elif VFX_WATER_PASS == 4

// Upgraded Tier-Isolated 2D Shallow-Water & Vorticity/Foam Advection (12-tap clamped Catmull-Rom RK2).
void main()
{
	vec2 texXY = v_texcoord0 * WSIM_N;
	vec2 cellPos = u_wsimOrigin.xy + texXY * (1.0 / WSIM_TPC);
	vec2 baseFlowCell;
	float rapids;
	float obsWake;
	float depthC;
	float plunge;
	float brink;
	float plungeFlux;
	float myTier;
	vec2 plungeJetDir;
	if (Wsim_SampleTerrain(cellPos, baseFlowCell, rapids, obsWake, depthC, plunge, brink, plungeFlux, myTier, plungeJetDir))
	{
		gl_FragColor = vec4_splat(0.0);
		return;
	}

	float dt = clamp(u_wsimStep.x, 0.0, 0.05);
	float seaState = clamp(u_wsimStep.w, 0.0, 1.5);
	float wet01 = sat(u_wsimStep.z);
	if (u_wsimStep.y > 0.5)
	{
		float speedScale0 = 2.6 + 2.0 * rapids + 0.65 * seaState;
		vec2 v0 = baseFlowCell * speedScale0;
		float v0Len = length(v0);
		if (v0Len > 7.5) v0 *= 7.5 / max(v0Len, 1.0e-5);
		float foam0 = clamp(plunge * 0.72 + rapids * 0.28 + obsWake * 0.18, 0.0, 1.2);
		gl_FragColor = vec4(v0, plunge * 0.25, foam0);
		return;
	}

	vec2 sh = u_wsimOrigin.zw;
	vec2 prevOrigin = u_wsimOrigin.xy + sh * (1.0 / WSIM_TPC);
	vec2 curPos = texXY + sh;
	bool curIn;
	vec4 cur0 = Wsim_SamplePointSafe(s_wsim0, curPos, curIn);
	if (curIn)
	{
		float kPrev = Wsim_NeighborKind(prevOrigin + (floor(curPos) + 0.5) * 0.25, myTier);
		if (kPrev < 0.5 || kPrev > 1.5)
		{
			cur0 = vec4(baseFlowCell * (2.6 + 2.0 * rapids), 0.0, 0.0);
			curIn = false;
		}
	}

	// Sub-stepped tier-safe RK2 backtrace (max step <= 0.75 texels per half-step, zero tunneling!).
	vec2 v0 = clamp(cur0.xy, vec2_splat(-7.5), vec2_splat(7.5));
	vec2 pMid = texXY - v0 * (0.5 * dt * WSIM_TPC);
	float kMid = Wsim_NeighborKind(u_wsimOrigin.xy + pMid * 0.25, myTier);
	vec2 vMid = v0;
	if (kMid > 0.5 && kMid < 1.5)
	{
		bool midIn;
		vec4 sm = Wsim_SamplePointSafe(s_wsim0, pMid + sh, midIn);
		if (midIn) vMid = clamp(sm.xy, vec2_splat(-7.5), vec2_splat(7.5));
	}
	vec2 disp = vMid * (dt * WSIM_TPC);
	vec2 pHalf = texXY - 0.5 * disp;
	vec2 pFull = texXY - disp;
	vec2 backPos = texXY;
	float kHalf = Wsim_NeighborKind(u_wsimOrigin.xy + pHalf * 0.25, myTier);
	if (kHalf > 0.5 && kHalf < 1.5)
	{
		float kFull = Wsim_NeighborKind(u_wsimOrigin.xy + pFull * 0.25, myTier);
		backPos = (kFull > 0.5 && kFull < 1.5) ? pFull : pHalf;
	}

	vec2 backPrev = backPos + sh;
	bool backIn = (backPrev.x >= 0.49 && backPrev.y >= 0.49 && backPrev.x <= WSIM_N - 0.49 && backPrev.y <= WSIM_N - 0.49);
	vec2 v;
	float eta;
	float foam;
	if (backIn)
	{
		vec4 adv = Wsim_SampleCubicTierSafe(s_wsim0, backPrev, prevOrigin, myTier, cur0);
		v = clamp(adv.xy, vec2_splat(-7.5), vec2_splat(7.5));
		eta = clamp(adv.z, -2.5, 2.5);
		foam = clamp(adv.w, 0.0, 1.5);
	}
	else
	{
		v = baseFlowCell * (2.6 + 2.0 * rapids + 0.65 * seaState);
		eta = plunge * 0.25;
		foam = clamp(plunge * 0.65 + rapids * 0.25, 0.0, 1.2);
	}

	float kL = Wsim_NeighborKind(cellPos + vec2(-0.25, 0.0), myTier);
	float kR = Wsim_NeighborKind(cellPos + vec2( 0.25, 0.0), myTier);
	float kD = Wsim_NeighborKind(cellPos + vec2( 0.0,-0.25), myTier);
	float kU = Wsim_NeighborKind(cellPos + vec2( 0.0, 0.25), myTier);
	bool anySolid = (kL < 0.5 || kR < 0.5 || kD < 0.5 || kU < 0.5);

	if (curIn)
	{
		// Fedkiw vorticity confinement (gated so calm lakes stay glassy).
		bool dOk;
		float wC = Wsim_SamplePointSafe(s_wsim1, curPos, dOk).r;
		float wL = (kL > 0.5 && kL < 1.5) ? Wsim_SamplePointSafe(s_wsim1, curPos + vec2(-1.0, 0.0), dOk).r : 0.0;
		float wR = (kR > 0.5 && kR < 1.5) ? Wsim_SamplePointSafe(s_wsim1, curPos + vec2( 1.0, 0.0), dOk).r : 0.0;
		float wD = (kD > 0.5 && kD < 1.5) ? Wsim_SamplePointSafe(s_wsim1, curPos + vec2( 0.0,-1.0), dOk).r : 0.0;
		float wU = (kU > 0.5 && kU < 1.5) ? Wsim_SamplePointSafe(s_wsim1, curPos + vec2( 0.0, 1.0), dOk).r : 0.0;
		vec2 etaV = vec2(abs(wR) - abs(wL), abs(wU) - abs(wD)) * 0.5;
		float etaLen = length(etaV);
		if (etaLen > 1.0e-4)
		{
			vec2 nV = etaV / etaLen;
			float vortGate = smoothstep(0.05, 0.22, abs(wC));
			float epsVort = (anySolid ? 0.55 : 2.50) * vortGate;
			v += clamp(epsVort * vec2(nV.y * wC, -nV.x * wC) * dt, vec2_splat(-1.2), vec2_splat(1.2));
		}

		// SWE surface-slope force (Neumann at walls, depressed Dirichlet eta = -0.18 at waterfall brink!).
		float eL = (kL > 1.5) ? -0.18 : ((kL > 0.5) ? Wsim_SamplePointSafe(s_wsim0, curPos + vec2(-1.0, 0.0), dOk).z : cur0.z);
		float eR = (kR > 1.5) ? -0.18 : ((kR > 0.5) ? Wsim_SamplePointSafe(s_wsim0, curPos + vec2( 1.0, 0.0), dOk).z : cur0.z);
		float eD = (kD > 1.5) ? -0.18 : ((kD > 0.5) ? Wsim_SamplePointSafe(s_wsim0, curPos + vec2( 0.0,-1.0), dOk).z : cur0.z);
		float eU = (kU > 1.5) ? -0.18 : ((kU > 0.5) ? Wsim_SamplePointSafe(s_wsim0, curPos + vec2( 0.0, 1.0), dOk).z : cur0.z);
		v -= vec2(eR - eL, eU - eD) * (0.925 * dt);
	}

	// Anisotropic river forcing (low cross-stream damping lets eddies & von Karman vortex streets thrive!).
	float flowLen = length(baseFlowCell);
	float speedScale = 2.6 + 2.2 * rapids + 0.65 * seaState + 0.45 * wet01;
	if (flowLen > 0.04)
	{
		vec2 fDir = baseFlowCell / flowLen;
		vec2 fPerp = vec2(-fDir.y, fDir.x);
		float vAlong = dot(v, fDir);
		float vPerp = dot(v, fPerp);
		float targetSpd = flowLen * speedScale * (1.0 + 0.65 * brink);
		float wakeFree = sat(max(obsWake * 1.35, max(plunge * 1.4, plungeFlux)));
		float kAlong = mix(0.95, 0.18, wakeFree);
		float kPerp = mix(0.22, 0.06, wakeFree);
		vAlong += (targetSpd - vAlong) * clamp(kAlong * dt, 0.0, 0.45);
		vPerp *= exp(-kPerp * dt);
		v = fDir * vAlong + fPerp * vPerp;
	}

	// Chézy-like shallow-margin bed drag (creates authentic shear profile & bank vorticity).
	float bedDrag = 0.12 + 0.24 / clamp(depthC, 0.28, 2.5);
	v *= exp(-bedDrag * dt);

	// Upper-tier waterfall brink M2 drawdown acceleration & free-surface depression.
	if (brink > 0.02)
	{
		eta -= 0.35 * brink * dt;
	}

	// Directed lower-tier waterfall plunge jet + cross-stream turbulent flutter (NEVER backward into cliffs!).
	if ((plunge > 0.02 || plungeFlux > 0.12) && dot(plungeJetDir, plungeJetDir) > 0.25)
	{
		vec2 jetPerp = vec2(-plungeJetDir.y, plungeJetDir.x);
		float flutter = (Water_Noise2(cellPos * 1.35 + vec2(u_waterTime.x * 1.7, -u_waterTime.x * 1.3)) - 0.5) * 0.55;
		vec2 jetVec = normalize(plungeJetDir + jetPerp * flutter);
		float coreP = smoothstep(0.12, 0.95, plunge);
		v += jetVec * ((coreP * 8.5 + plungeFlux * 2.2) * dt);
		float wavePulse = 0.55 + 0.65 * sin(u_waterTime.x * 6.8 + cellPos.x * 3.1 - cellPos.y * 2.7);
		eta += (coreP * (0.42 + 0.25 * wavePulse) - eta * 0.45) * (dt * 2.6);
		float boilPulse = 0.28 + 0.95 * Water_Noise2(cellPos * 2.4 - jetVec * (u_waterTime.x * 2.2));
		foam += smoothstep(0.24, 0.92, plunge) * boilPulse * (1.15 * dt);
	}

	// Rate-based rapids aeration (NO sin*cos checkerboard!).
	if (rapids > 0.20)
	{
		float rNoise = Water_Noise2(cellPos * 1.8 - baseFlowCell * (u_waterTime.x * 1.5));
		foam += smoothstep(0.20, 0.85, rapids) * (0.35 + 0.95 * rNoise) * (0.40 * dt);
	}

	// Obstacle Kelvin bow/V-wake foam & heave.
	if (obsWake > 0.14)
	{
		float wN = Water_Noise2(cellPos * 2.2 - baseFlowCell * (u_waterTime.x * 1.8));
		foam += smoothstep(0.14, 0.85, obsWake) * (0.35 + 0.85 * wN) * (0.85 * dt);
		eta += smoothstep(0.25, 0.90, obsWake) * (0.18 * (wN - 0.4)) * dt;
	}

	// Live WaterDisp wake coupling.
	if (u_waterDisp.x > 0.0)
	{
		vec4 wd = texture2DLod(s_waterDisp, cellPos * u_waterDisp.y, 0.0);
		vec2 wdXY = wd.xy * (1.0 / (1.0 + 0.6 * length(wd.xy)));
		v += Wsim_GroundToCell(wdXY) * (u_waterDisp.x * 3.2 * dt);
		eta += wd.z * 0.36 * dt;
		foam = max(foam, wd.w * u_waterDisp.w * 1.25);
	}

	// Live multiphase splash & blast fluid solver coupling (16 slots, tier-isolated & Nyquist-safe).
	int impCount = int(u_waterStorm.w + 0.5);
	BRANCH if (impCount > 0)
	{
		vec2 wpLep = cellPos * 256.0;
		LOOP for (int ii = 0; ii < 16; ++ii)
		{
			if (ii >= impCount) break;
			vec4 impP = u_waterImpPos[ii];
			vec4 impM = u_waterImpMeta[ii];
			float age = impP.w;
			float maxAge = max(impM.y, 0.01);
			float tCol = max(impM.z, 0.08);
			float activeEnd = min(tCol + 1.35, maxAge);
			if (age < 0.0 || age >= activeEnd || impM.x <= 0.001) continue;
			float rCore = max(impM.w, 48.0);
			float c1 = max(impP.z, 35.0);
			float rRim = rCore + 0.45 * c1 * min(age, max(tCol, 0.22));
			float bw = max(56.0, 0.72 * rCore);
			float maxR = rRim + 2.4 * bw;
			vec2 dLep = wpLep - impP.xy;
			float d2 = dot(dLep, dLep);
			if (d2 > maxR * maxR) continue;

			vec4 impK = u_waterImpKin[ii];
			float distLep = sqrt(max(d2, 1.0e-4));
			vec2 dirCell = (distLep > 1.0) ? (dLep / distLep) : vec2(0.70710678, 0.70710678);
			float dirBias = clamp(1.0 + 0.42 * dot(dirCell, impK.xy), 0.58, 1.42);
			float str = min(impM.x, 2.0);
			float etaDepthMul = mix(1.0, 0.55, sat(impK.z));

			// Stage 1: Early cavity expansion dipole (eta < 0 inside crater, eta > 0 & radial+forward push on rim).
			float tPush = max(tCol, 0.16);
			if (age < tPush)
			{
				float pushFade = 1.0 - age / tPush;
				float cavIn = exp(-sq(distLep / max(0.70 * rCore, 28.0))) * pushFade;
				float rimRel = (distLep - rRim) / bw;
				float rimEnv = exp(-rimRel * rimRel) * pushFade * dirBias;
				v += (dirCell * (11.5 * rimEnv) + impK.xy * (5.5 * rimEnv)) * (str * dt);
				eta += (1.35 * rimEnv - 1.15 * cavIn) * str * etaDepthMul * dt;
				float entryN = 0.45 + 0.85 * Water_Noise2(cellPos * 2.4 + vec2(float(ii) * 3.1, -age * 2.5));
				foam += rimEnv * entryN * (0.48 * str * dt);
			}

			// Stage 2: Delayed cavity-collapse central rebound heave, buoyant cellular foam & oblique curl dipole.
			if (age >= tCol * 0.85 && age < activeEnd)
			{
				float collT = clamp((age - tCol * 0.85) / max(activeEnd - tCol * 0.85, 0.10), 0.0, 1.0);
				float collEnv = smoothstep(0.0, 0.18, collT) * (1.0 - smoothstep(0.45, 1.0, collT));
				float rBoil = max(rCore * (1.15 + 0.55 * collT), 56.0);
				float boilSpot = exp(-sq(distLep / rBoil)) * collEnv;
				float cellN = 0.35 + 0.95 * Water_Noise2(cellPos * 2.6 - dirCell * (age * 1.4) + vec2(float(ii) * 5.7, 2.3));
				eta += boilSpot * (1.35 * str * etaDepthMul * dt);
				foam += boilSpot * cellN * (1.85 * str * dt);
				vec2 tang = vec2(-dirCell.y, dirCell.x);
				float skewProj = dot(tang, impK.xy);
				float swirlSign = (abs(skewProj) > 0.05) ? skewProj : (sin(float(ii) * 2.3 + distLep * 0.025) * 0.35);
				v += tang * (boilSpot * swirlSign * 3.2 * str * dt);
			}
		}
	}

	// Biphasic foam decay: dense boil core degasses fast (0.62/s); lacy micro-bubble rafts persist 10-15 cells (0.20/s)!
	float vLen = length(v);
	float flowRate = mix(0.36, 0.25, smoothstep(0.4, 2.2, vLen));
	float foamDecay = mix(flowRate, 1.45, smoothstep(0.50, 1.00, foam));
	eta *= exp(-dt * 0.90);
	foam *= exp(-dt * foamDecay);

	if (vLen > 7.5) v *= 7.5 / max(vLen, 1.0e-5);
	eta = clamp(eta, -2.5, 2.5);
	foam = clamp(foam, 0.0, 1.5);
	gl_FragColor = vec4(v, eta, foam);
}

#elif VFX_WATER_PASS == 5

// Finite-Volume Face-Flux Divergence, Partial-Slip Curl, TKE & Tier-Safe Warm-Start Pressure.
void main()
{
	vec2 texXY = v_texcoord0 * WSIM_N;
	vec2 cellPos = u_wsimOrigin.xy + texXY * (1.0 / WSIM_TPC);
	vec2 dummyJet;
	float myTier = Wsim_TierAt(cellPos, dummyJet);
	if (myTier < 0.5 || myTier >= 127.5)
	{
		gl_FragColor = vec4_splat(0.0);
		return;
	}

	float kL = Wsim_NeighborKind(cellPos + vec2(-0.25, 0.0), myTier);
	float kR = Wsim_NeighborKind(cellPos + vec2( 0.25, 0.0), myTier);
	float kD = Wsim_NeighborKind(cellPos + vec2( 0.0,-0.25), myTier);
	float kU = Wsim_NeighborKind(cellPos + vec2( 0.0, 0.25), myTier);

	bool ok;
	vec2 vC = Wsim_SamplePointSafe(s_wsim0, texXY, ok).xy;
	bool inL, inR, inD, inU;
	vec2 sL = Wsim_SamplePointSafe(s_wsim0, texXY + vec2(-1.0, 0.0), inL).xy;
	vec2 sR = Wsim_SamplePointSafe(s_wsim0, texXY + vec2( 1.0, 0.0), inR).xy;
	vec2 sD = Wsim_SamplePointSafe(s_wsim0, texXY + vec2( 0.0,-1.0), inD).xy;
	vec2 sU = Wsim_SamplePointSafe(s_wsim0, texXY + vec2( 0.0, 1.0), inU).xy;

	vec2 vL = (kL > 0.5 && kL < 1.5) ? (inL ? sL : vC) : ((kL > 1.5) ? vC : vec2_splat(0.0));
	vec2 vR = (kR > 0.5 && kR < 1.5) ? (inR ? sR : vC) : ((kR > 1.5) ? vC : vec2_splat(0.0));
	vec2 vD = (kD > 0.5 && kD < 1.5) ? (inD ? sD : vC) : ((kD > 1.5) ? vC : vec2_splat(0.0));
	vec2 vU = (kU > 0.5 && kU < 1.5) ? (inU ? sU : vC) : ((kU > 1.5) ? vC : vec2_splat(0.0));

	float u_e = (kR > 0.5 && kR < 1.5) ? 0.5 * (vC.x + vR.x) : ((kR > 1.5) ? max(vC.x, 0.0) : 0.0);
	float u_w = (kL > 0.5 && kL < 1.5) ? 0.5 * (vL.x + vC.x) : ((kL > 1.5) ? min(vC.x, 0.0) : 0.0);
	float v_n = (kU > 0.5 && kU < 1.5) ? 0.5 * (vC.y + vU.y) : ((kU > 1.5) ? max(vC.y, 0.0) : 0.0);
	float v_s = (kD > 0.5 && kD < 1.5) ? 0.5 * (vD.y + vC.y) : ((kD > 1.5) ? min(vC.y, 0.0) : 0.0);
	float div = clamp((u_e - u_w) + (v_n - v_s), -12.0, 12.0);

	vec2 vLc = (kL < 0.5) ? (0.25 * vC) : vL;
	vec2 vRc = (kR < 0.5) ? (0.25 * vC) : vR;
	vec2 vDc = (kD < 0.5) ? (0.25 * vC) : vD;
	vec2 vUc = (kU < 0.5) ? (0.25 * vC) : vU;
	float curl = clamp(0.5 * ((vRc.y - vLc.y) - (vUc.x - vDc.x)), -12.0, 12.0);
	float shear = 0.5 * ((vRc.y - vLc.y) + (vUc.x - vDc.x));
	float tke = clamp(sqrt(curl * curl + shear * shear) * 0.45, 0.0, 4.0);

	float prevPres = 0.0;
	if (u_wsimStep.y <= 0.5)
	{
		vec2 pPrev = texXY + u_wsimOrigin.zw;
		vec2 prevOrigin = u_wsimOrigin.xy + u_wsimOrigin.zw * (1.0 / WSIM_TPC);
		bool pIn;
		float pv = Wsim_SamplePointSafe(s_wsim1, pPrev, pIn).b;
		if (pIn)
		{
			float kP = Wsim_NeighborKind(prevOrigin + (floor(pPrev) + 0.5) * 0.25, myTier);
			if (kP > 0.5 && kP < 1.5) prevPres = pv;
		}
	}
	gl_FragColor = vec4(curl, div, clamp(prevPres * 0.62, -6.0, 6.0), tke);
}

#elif VFX_WATER_PASS == 6

// Unrolled 2-Stage Weighted Helmholtz-Jacobi (13-tap diamond stencil = 2 iterations per view -> 8/frame!).
// Algebraic Neumann at solid/cliff walls, exact Dirichlet p=0 at active waterfall brinks.
float Wsim_JacobiAt(vec2 idxXY, float myTier, float omega)
{
	vec2 cPos = u_wsimOrigin.xy + (idxXY + 0.5) * 0.25;
	if (Wsim_NeighborKind(cPos, myTier) < 0.5 || Wsim_NeighborKind(cPos, myTier) > 1.5) return 0.0;
	bool inC;
	vec4 c = Wsim_SamplePointSafe(s_wsim1, idxXY + 0.5, inC);
	if (!inC) return 0.0;

	float rhs = -c.g;
	float denom = 0.025;
	bool inNb;

	float kL = Wsim_NeighborKind(cPos + vec2(-0.25, 0.0), myTier);
	if (kL > 0.5 && kL < 1.5) { float p = Wsim_SamplePointSafe(s_wsim1, idxXY + vec2(-0.5, 0.5), inNb).b; if (inNb) { rhs += p; denom += 1.0; } }
	else if (kL > 1.5) { denom += 1.0; }

	float kR = Wsim_NeighborKind(cPos + vec2(0.25, 0.0), myTier);
	if (kR > 0.5 && kR < 1.5) { float p = Wsim_SamplePointSafe(s_wsim1, idxXY + vec2(1.5, 0.5), inNb).b; if (inNb) { rhs += p; denom += 1.0; } }
	else if (kR > 1.5) { denom += 1.0; }

	float kD = Wsim_NeighborKind(cPos + vec2(0.0, -0.25), myTier);
	if (kD > 0.5 && kD < 1.5) { float p = Wsim_SamplePointSafe(s_wsim1, idxXY + vec2(0.5, -0.5), inNb).b; if (inNb) { rhs += p; denom += 1.0; } }
	else if (kD > 1.5) { denom += 1.0; }

	float kU = Wsim_NeighborKind(cPos + vec2(0.0, 0.25), myTier);
	if (kU > 0.5 && kU < 1.5) { float p = Wsim_SamplePointSafe(s_wsim1, idxXY + vec2(0.5, 1.5), inNb).b; if (inNb) { rhs += p; denom += 1.0; } }
	else if (kU > 1.5) { denom += 1.0; }

	float pGs = rhs / denom;
	return clamp(mix(c.b, pGs, omega), -6.0, 6.0);
}

void main()
{
	vec2 texXY = v_texcoord0 * WSIM_N;
	vec2 idxC = floor(texXY);
	vec2 cellPos = u_wsimOrigin.xy + (idxC + 0.5) * 0.25;
	vec2 dummyJet;
	float myTier = Wsim_TierAt(cellPos, dummyJet);
	if (myTier < 0.5 || myTier >= 127.5)
	{
		gl_FragColor = vec4_splat(0.0);
		return;
	}

	bool inC;
	vec4 c = Wsim_SamplePointSafe(s_wsim1, idxC + 0.5, inC);
	float p1C = Wsim_JacobiAt(idxC, myTier, 0.667);

	float rhs = -c.g;
	float denom = 0.025;
	float kL = Wsim_NeighborKind(cellPos + vec2(-0.25, 0.0), myTier);
	if (kL > 0.5 && kL < 1.5 && idxC.x >= 1.0) { rhs += Wsim_JacobiAt(idxC + vec2(-1.0, 0.0), myTier, 0.667); denom += 1.0; }
	else if (kL > 1.5) { denom += 1.0; }

	float kR = Wsim_NeighborKind(cellPos + vec2(0.25, 0.0), myTier);
	if (kR > 0.5 && kR < 1.5 && idxC.x <= WSIM_N - 2.0) { rhs += Wsim_JacobiAt(idxC + vec2(1.0, 0.0), myTier, 0.667); denom += 1.0; }
	else if (kR > 1.5) { denom += 1.0; }

	float kD = Wsim_NeighborKind(cellPos + vec2(0.0, -0.25), myTier);
	if (kD > 0.5 && kD < 1.5 && idxC.y >= 1.0) { rhs += Wsim_JacobiAt(idxC + vec2(0.0, -1.0), myTier, 0.667); denom += 1.0; }
	else if (kD > 1.5) { denom += 1.0; }

	float kU = Wsim_NeighborKind(cellPos + vec2(0.0, 0.25), myTier);
	if (kU > 0.5 && kU < 1.5 && idxC.y <= WSIM_N - 2.0) { rhs += Wsim_JacobiAt(idxC + vec2(0.0, 1.0), myTier, 0.667); denom += 1.0; }
	else if (kU > 1.5) { denom += 1.0; }

	float pNew = clamp(mix(p1C, rhs / denom, 1.15), -6.0, 6.0);
	gl_FragColor = vec4(c.r, c.g, pNew, c.a);
}

#elif VFX_WATER_PASS == 7

// Consistent Face-Pressure Projection, Wall No-Penetration, Brink No-Backflow, Signed Pressure-Head/Vortex-Dimple Eta & Shear Aeration.
void main()
{
	vec2 texXY = v_texcoord0 * WSIM_N;
	vec2 cellPos = u_wsimOrigin.xy + texXY * (1.0 / WSIM_TPC);
	vec2 baseFlowCell;
	float rapids;
	float obsWake;
	float depthC;
	float plunge;
	float brink;
	float plungeFlux;
	float myTier;
	vec2 plungeJetDir;
	if (Wsim_SampleTerrain(cellPos, baseFlowCell, rapids, obsWake, depthC, plunge, brink, plungeFlux, myTier, plungeJetDir))
	{
		gl_FragColor = vec4_splat(0.0);
		return;
	}

	bool ok;
	vec4 vf = Wsim_SamplePointSafe(s_wsim0, texXY, ok);
	vec4 vpC = Wsim_SamplePointSafe(s_wsim1, texXY, ok);
	float pC = vpC.b;

	float kL = Wsim_NeighborKind(cellPos + vec2(-0.25, 0.0), myTier);
	float kR = Wsim_NeighborKind(cellPos + vec2( 0.25, 0.0), myTier);
	float kD = Wsim_NeighborKind(cellPos + vec2( 0.0,-0.25), myTier);
	float kU = Wsim_NeighborKind(cellPos + vec2( 0.0, 0.25), myTier);

	bool inL, inR, inD, inU;
	float pL = (kL > 0.5 && kL < 1.5) ? (Wsim_SamplePointSafe(s_wsim1, texXY + vec2(-1.0, 0.0), inL).b) : ((kL > 1.5) ? 0.0 : pC);
	float pR = (kR > 0.5 && kR < 1.5) ? (Wsim_SamplePointSafe(s_wsim1, texXY + vec2( 1.0, 0.0), inR).b) : ((kR > 1.5) ? 0.0 : pC);
	float pD = (kD > 0.5 && kD < 1.5) ? (Wsim_SamplePointSafe(s_wsim1, texXY + vec2( 0.0,-1.0), inD).b) : ((kD > 1.5) ? 0.0 : pC);
	float pU = (kU > 0.5 && kU < 1.5) ? (Wsim_SamplePointSafe(s_wsim1, texXY + vec2( 0.0, 1.0), inU).b) : ((kU > 1.5) ? 0.0 : pC);

	float p_e = (kR > 0.5 && kR < 1.5) ? 0.5 * (pC + pR) : ((kR > 1.5) ? 0.0 : pC);
	float p_w = (kL > 0.5 && kL < 1.5) ? 0.5 * (pL + pC) : ((kL > 1.5) ? 0.0 : pC);
	float p_n = (kU > 0.5 && kU < 1.5) ? 0.5 * (pC + pU) : ((kU > 1.5) ? 0.0 : pC);
	float p_s = (kD > 0.5 && kD < 1.5) ? 0.5 * (pD + pC) : ((kD > 1.5) ? 0.0 : pC);

	vec2 v = vf.xy - vec2(p_e - p_w, p_n - p_s);
	// Kinematic wall no-penetration & waterfall brink no-backflow clamps.
	if (kL < 0.5 && v.x < 0.0) v.x = 0.0;
	if (kR < 0.5 && v.x > 0.0) v.x = 0.0;
	if (kD < 0.5 && v.y < 0.0) v.y = 0.0;
	if (kU < 0.5 && v.y > 0.0) v.y = 0.0;
	if (kL > 1.5 && v.x > 0.0) v.x = 0.0;
	if (kR > 1.5 && v.x < 0.0) v.x = 0.0;
	if (kD > 1.5 && v.y > 0.0) v.y = 0.0;
	if (kU > 1.5 && v.y < 0.0) v.y = 0.0;

	float vLen = length(v);
	if (vLen > 7.5) v *= 7.5 / max(vLen, 1.0e-5);

	float dt = clamp(u_wsimStep.x, 0.0, 0.05);
	// Signed pressure-head bow cushion (+pC) AND visible vortex-core dimple (-curl^2)!
	float etaTarget = clamp(0.24 * pC - 0.022 * vpC.r * vpC.r, -1.8, 1.8);
	float eta = clamp(vf.z + (etaTarget - vf.z) * (1.0 - exp(-dt * 4.5)), -2.5, 2.5);
	float foam = clamp(vf.w + dt * (0.14 * vpC.a + 0.09 * max(0.0, pC)) * (0.20 + 0.80 * max(rapids, max(obsWake, max(plunge, plungeFlux)))), 0.0, 1.5);
	gl_FragColor = vec4(v, eta, foam);
}

#endif

#endif
