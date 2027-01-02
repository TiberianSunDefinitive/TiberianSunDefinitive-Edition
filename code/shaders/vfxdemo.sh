SAMPLER3D(s_vfxField, 0);
uniform vec4 u_vfxFrame;
uniform vec4 u_vfxStrike;
uniform vec4 u_vfxSky[4];
#define skyCloud u_vfxSky[0].rgb
#define skyGlow u_vfxSky[1].rgb
#define skyBolt u_vfxSky[2].rgb
#define skyRing u_vfxSky[3].rgb
uniform vec4 u_vfxHits[8];
uniform vec4 u_vfxLow;
uniform vec4 u_vfxMid;
uniform vec4 u_vfxHigh;
#define t u_vfxFrame.x
#define wall u_vfxFrame.y
#define biome u_vfxFrame.z
#define flashScale u_vfxFrame.w
#define low u_vfxLow.rgb
#define mid u_vfxMid.rgb
#define high u_vfxHigh.rgb
#define count u_vfxLow.w
#define hits u_vfxHits

float sat(float x){return clamp(x,0.,1.);}
float sq(float x){return x*x;}
float bell(float x){return exp(-x*x);}
float Grain(vec2 p){vec3 p3=fract(vec3(p.xyx)*.1031);p3+=dot(p3,p3.yzx+33.33);return fract((p3.x+p3.y)*p3.z);}
float n(vec3 v){return texture3DLod(s_vfxField,v/16.,0.0).r*2.-1.;}
float cells(vec3 p){return texture3DLod(s_vfxField,p/16.,0.0).g-.47;}
float billow(vec3 p){
	return cells(p)*1.72+cells(p.zxy*2.43)*.67+cells(p.yzx*5.29)*.30;
}
float fb(vec3 v){return n(v)+.42*n(v.zxy*3.93+3.)+.15*n(v.yzx*13.1);}
vec3 ramp(float s){return mix(mix(low,mid,sat(s*2.)),high,sat(s*2.-1.));}
float Wall_Gap(vec2 p){return p.x+.54*(p.y-315.)-wall+37.*sin(p.y*.013+1.2)+19.*sin(p.y*.031+p.x*.009);}
float flash(float a){return flashScale*(1.7*exp(-a*12.)+.23*exp(-a*3.));}

float densityNoise(vec3 v){
	vec2 field=texture3DLod(s_vfxField,v/16.,0.).rg;
	return dot(field-vec2(.50,.47),vec2(.95,1.34));
}

// Per-pixel coverage, independent of colour, flash brightness and the storm timer.
// The relief texture and each incoming volume both use premultiplied alpha.
SAMPLER2D(s_vfxRelief, 3);
uniform vec4 u_vfxCover;
vec4 coveredUnit(vec4 volume, vec2 pixel)
{
	if (volume.a <= .40 || u_vfxCover.z <= 0.) return volume;
	vec2 uv=(pixel-u_vfxCover.xy)*u_vfxCover.zw;
	vec4 relief=texture2DLod(s_vfxRelief,uv,0.);
	float weight=smoothstep(.40,.78,volume.a);
	relief*=weight;
	return volume*(1.-relief.a)+relief;
}

#ifdef CHEM_FLUID_PASS

uniform vec4 u_chemGrid;       // (64, 64, 24, 1/768)
uniform vec4 u_chemAtlas;      // (6, 4, 1/256, domainSlot)
uniform vec4 u_chemStep;       // (dt, frac, simTime, modeFlag)
uniform vec4 u_chemShift;      // (shiftVx, shiftVy, shiftVz, resetFlag)
uniform vec4 u_chemWind;       // (windVx, windVy, windSpeed, windStorm)
uniform vec4 u_chemSun;        // (sunVx, sunVy, sunVz, nightDark)
uniform vec4 u_chemColor;      // (baseR, baseG, baseB, shadeLuma)
uniform vec4 u_chemShade;      // (shadeR, shadeG, shadeB, sourceCount)
uniform vec4 u_chemCam;        // (originCellX, originCellY, originLevelZ, tacPixelX)
uniform vec4 u_chemCam2;       // (tacPixelY, worldW, worldH, originBottomLeft)
uniform vec4 u_chemSrcPos[16];  // (vx, vy, vz, strength)
uniform vec4 u_chemSrcVel[16];  // (velX, velY, velZ, heat)
uniform vec4 u_chemSrcMeta[16]; // (ageSec, lifeLeft, updraft, seed)

#if CHEM_FLUID_PASS == 7
SAMPLER2D(s_vfxDepth, 1);
SAMPLER2D(s_chemTex2, 2);
SAMPLER2D(s_chemTex4, 4);
SAMPLER2D(s_chemTex5, 5);
#else
SAMPLER2D(s_chemTex0, 0);
SAMPLER2D(s_chemTex1, 1);
SAMPLER2D(s_chemTex2, 2);
SAMPLER2D(s_chemTex3, 3);
#endif

vec3 Chem_PixelToVox(vec2 atlasPx, float slot)
{
	float lx = clamp(atlasPx.x - slot * 384.0, 0.0, 383.999);
	float ly = clamp(atlasPx.y, 0.0, 255.999);
	float tx = clamp(floor(lx / 64.0), 0.0, 5.0);
	float ty = clamp(floor(ly / 64.0), 0.0, 3.0);
	float ix = clamp(floor(lx - tx * 64.0), 0.0, 63.0);
	float iy = clamp(floor(ly - ty * 64.0), 0.0, 63.0);
	float iz = clamp(ty * 6.0 + tx, 0.0, 23.0);
	return vec3(ix, iy, iz);
}

vec2 Chem_SliceUV(float slot, float iz, vec2 xy_pix)
{
	float ciz = clamp(floor(iz + 0.5), 0.0, 23.0);
	float ty = floor((ciz + 0.001) / 6.0);
	float tx = ciz - ty * 6.0;
	vec2 p = clamp(xy_pix, vec2(0.5, 0.5), vec2(63.5, 63.5));
	return vec2((slot * 384.0 + tx * 64.0 + p.x) * u_chemGrid.w,
	            (ty * 64.0 + p.y) * u_chemAtlas.z);
}

vec4 Chem_Load3D(sampler2D tex, float slot, vec3 ijk)
{
	float iz = clamp(floor(ijk.z + 0.5), 0.0, 23.0);
	vec2 xy = floor(ijk.xy) + vec2_splat(0.5);
	return texture2DLod(tex, Chem_SliceUV(slot, iz, xy), 0.0);
}

vec4 Chem_Sample3D(sampler2D tex, float slot, vec3 p_vox)
{
	float zc = clamp(p_vox.z - 0.5, 0.0, 23.0);
	float z0 = floor(zc);
	float z1 = min(z0 + 1.0, 23.0);
	float fz = zc - z0;
	vec4 s0 = texture2DLod(tex, Chem_SliceUV(slot, z0, p_vox.xy), 0.0);
	vec4 s1 = texture2DLod(tex, Chem_SliceUV(slot, z1, p_vox.xy), 0.0);
	return mix(s0, s1, fz);
}

bool Chem_InBounds(vec3 p_vox)
{
	return (p_vox.x >= 0.499 && p_vox.x <= 63.501 &&
	        p_vox.y >= 0.499 && p_vox.y <= 63.501 &&
	        p_vox.z >= 0.499 && p_vox.z <= 23.501);
}

bool Chem_SolidAt(sampler2D solidTex, float slot, vec3 ijk)
{
	if (ijk.z < 0.0) return true;
	if (ijk.x < 0.0 || ijk.x > 63.0 || ijk.y < 0.0 || ijk.y > 63.0 || ijk.z > 23.0) return false;
	return Chem_Load3D(solidTex, slot, ijk).r > 0.5;
}

vec3 Chem_BacktraceSafe(sampler2D solidTex, float slot, vec3 p_from, vec3 disp)
{
	vec3 p1 = p_from - disp * 0.5;
	if (Chem_SolidAt(solidTex, slot, floor(p1)))
	{
		return p_from;
	}
	vec3 p2 = p_from - disp;
	if (Chem_SolidAt(solidTex, slot, floor(p2)))
	{
		return p1;
	}
	return p2;
}

#endif

#ifdef VFX_RAIN_PASS

uniform vec4 u_rainParams;   // (precip, windSpeed, windStorm, timeSec)
uniform vec4 u_rainWind;     // (windE, windN, driftAlong, driftAcross)
uniform vec4 u_rainView;     // (worldX, worldY, invWorldW, invWorldH)
uniform vec4 u_rainCam;      // (tacPixelX, tacPixelY, zPixPerLep, depthBias)
uniform vec4 u_rainOcc;      // (invOccLepW, invOccLepH, occLepScale, occReady)
uniform vec4 u_rainGrid;     // (invDensity, originBottomLeft, seedFloat, nightDark)
uniform vec4 u_rainSeed;     // (s0, s1, s2, sceneH)
uniform vec4 u_rainColor;    // (baseR, baseG, baseB, sheetAlphaMax)
uniform vec4 u_rainFlash;    // (flashX, flashY, flashEnv, flashRadius)
uniform vec4 u_rainFlashCol; // (flashR, flashG, flashB, unitProtect)
uniform vec4 u_rainImp[8];   // (wx, wy, frontRadius, strength)

#if VFX_RAIN_PASS == 1
SAMPLER2D(s_vfxDepth, 1);
SAMPLER2D(s_vfxSurface, 2);
SAMPLER2D(s_rainOcc, 3);
SAMPLER2D(s_rainLight, 4);
#elif VFX_RAIN_PASS == 2
SAMPLER2D(s_vfxDepth, 1);
SAMPLER2D(s_rainLight, 4);
#endif

// Exact GLSL counterpart of VfxDemo::RainPhysics::Gust_Field.
// Returns vec3(speedMul, veerRad, curtainK).
vec3 Rain_GustField(vec2 worldLep)
{
	float dxl = u_rainWind.x;
	float dyl = -u_rainWind.y;
	float along = worldLep.x * dxl + worldLep.y * dyl - u_rainWind.z;
	float across = -worldLep.x * dyl + worldLep.y * dxl - u_rainWind.w;
	float timeS = u_rainParams.w;
	float p1 = along * 0.0026 + across * 0.0005 + timeS * 0.28 + u_rainSeed.x;
	float p2 = across * 0.0052 - along * 0.0011 + timeS * 0.19 + u_rainSeed.y;
	float p3 = along * 0.0068 + across * 0.0085 + timeS * 0.65 + u_rainSeed.z;
	float w1 = 0.5 + 0.5 * sin(p1);
	float w2 = 0.5 + 0.5 * sin(p2 + 0.6 * sin(p1 * 0.7));
	float w3 = 0.5 + 0.5 * sin(p3);
	float g = sat(0.50 * w1 + 0.32 * w2 + 0.18 * w3);
	float gust01 = g * g * (3.0 - 2.0 * g);
	float sk = sat(u_rainParams.z);
	float speedMul = 0.72 + (0.68 + 0.16 * sk) * gust01;
	float veerRad = (0.14 + 0.18 * sk) * (sin(p2) * 0.65 + sin(p3) * 0.35);
	float curtainK = 0.42 + 0.93 * gust01;
	return vec3(speedMul, veerRad, curtainK);
}

// Convert gl_FragCoord.xy to world-target UV [0, 1], handling SceneDensity and originBottomLeft.
vec2 Rain_WorldUV(vec2 fragCoord)
{
	float invD = max(u_rainGrid.x, 0.0001);
	vec2 fc = fragCoord;
	if (u_rainGrid.y > 0.5)
	{
		fc.y = u_rainSeed.w / invD - fc.y;
	}
	vec2 viewOff = mul(u_view, vec4(0.0, 0.0, 0.0, 1.0)).xy;
	vec2 fragPx = (fc - viewOff) * invD;
	return (fragPx - u_rainView.xy) * u_rainView.zw;
}

#endif

#ifdef VFX_WATER_PASS

uniform vec4 u_waterTime;        // (gameSec, waterClock, flowClock, seaOffset)
uniform vec4 u_waterEnv;         // (windX, windY, wind01, seaState)
uniform vec4 u_waterWx;          // (wet01, rain01, night01, ion01)
uniform vec4 u_waterView;        // (worldX, worldY, invWorldW, invWorldH)
uniform vec4 u_waterCam;         // (tacPixelX, tacPixelY, zPixPerLep, depthBias)
uniform vec4 u_waterSceneMap;    // (scaleX, scaleY, offsetX, offsetY)
uniform vec4 u_waterGrid;        // (invDensity, originBottomLeft, fieldSide, invFieldSide)
uniform vec4 u_waterOcc;         // (invOccLepW, invOccLepH, occLepScale, occReady)
uniform vec4 u_waterDisp;        // (dispStrength, dispSidePerCell, dispShade, dispFoam)
uniform vec4 u_waterSky;         // (skyR, skyG, skyB, flash01)
uniform vec4 u_waterSun;         // (sunDirX, sunDirY, sunDirZ, sunUp)
uniform vec4 u_waterSunCol;      // (sunR, sunG, sunB, lowSun)
uniform vec4 u_waterMoon;        // (moonDirX, moonDirY, moonDirZ, moonStr)
uniform vec4 u_waterTint0;       // (shallowR, shallowG, shallowB, snowFlag)
uniform vec4 u_waterTint1;       // (deepR, deepG, deepB, sceneH)
uniform vec4 u_waterTint2;       // (bedR, bedG, bedB, lightCount)
uniform vec4 u_waterStorm;       // (stormR, stormG, stormB, impactCount)
uniform vec4 u_waterLightPos[12]; // (screenX, screenY, liftPx, reachPx)
uniform vec4 u_waterLightCol[12]; // (r, g, b, strength)
uniform vec4 u_waterImpPos[16];   // (wxLep, wyLep, c1EffLepS, ageSec)
uniform vec4 u_waterImpMeta[16];  // (strength, maxAgeSec, tCollapseSec, r0Lep)
uniform vec4 u_waterImpKin[16];   // (skewCellX, skewCellY, siltK, hEffLep)
uniform vec4 u_wsimOrigin;        // (originCellX, originCellY, shiftTexX_or_simActive, shiftTexY)
uniform vec4 u_wsimStep;          // (dt, resetFlag, wet01, seaState)

#define WSIM_N     256.0
#define WSIM_INV_N (1.0 / 256.0)
#define WSIM_TPC   4.0
#define WSIM_CELLS 64.0

#if VFX_WATER_PASS == 1
SAMPLER2D(s_waterSrc, 1);
#elif VFX_WATER_PASS == 2
SAMPLER2D(s_vfxDepth, 1);
SAMPLER2D(s_vfxSurface, 2);
SAMPLER2D(s_waterScene, 3);
SAMPLER2D(s_waterField, 4);
SAMPLER2D(s_waterHydro, 5);
SAMPLER2D(s_waterGeom, 6);
SAMPLER2D(s_waterOcc, 7);
SAMPLER2D(s_waterTier, 8);
SAMPLER2D(s_waterDisp, 9);
SAMPLER2D(s_waterLight, 10);
SAMPLER2D(s_waterSim, 11);
SAMPLER2D(s_waterVort, 12);
SAMPLER2D(s_waterFineDepth, 13);
#elif VFX_WATER_PASS == 3
SAMPLER2D(s_vfxDepth, 1);
SAMPLER2D(s_vfxSurface, 2);
SAMPLER2D(s_waterScene, 3);
SAMPLER2D(s_waterLight, 4);
SAMPLER2D(s_waterHydro, 5);
SAMPLER2D(s_waterSim, 11);
#elif VFX_WATER_PASS >= 4
SAMPLER2D(s_wsim0, 1);
SAMPLER2D(s_wsim1, 2);
SAMPLER2D(s_waterField, 4);
SAMPLER2D(s_waterHydro, 5);
SAMPLER2D(s_waterTier, 6);
SAMPLER2D(s_waterDisp, 9);
#endif

#define VFX_WATER_FIELD_UV(cp) ((cp) * vec2(0.5 * u_waterGrid.w, (1.0 / 3.0) * u_waterGrid.w))
#define VFX_WATER_FLOW_UV(cp)  ((cp) * vec2(0.5 * u_waterGrid.w, (1.0 / 3.0) * u_waterGrid.w) + vec2(0.5, 0.0))
#define VFX_SURF_FIELD_UV(cp)  ((cp) * vec2(u_waterGrid.w, (2.0 / 3.0) * u_waterGrid.w) + vec2(0.0, 1.0 / 3.0))

// Bleed-free dual-band HydroTex (N x 2N): clamp cp inside [0.5, N-0.5] so band 0 and band 1 never mix.
vec2 Water_Hydro0UV(vec2 cp)
{
	vec2 c = clamp(cp, vec2_splat(0.5), vec2_splat(max(u_waterGrid.z - 0.5, 0.5)));
	return vec2(c.x * u_waterGrid.w, c.y * (0.5 * u_waterGrid.w));
}

vec2 Water_Hydro1UV(vec2 cp)
{
	vec2 c = clamp(cp, vec2_splat(0.5), vec2_splat(max(u_waterGrid.z - 0.5, 0.5)));
	return vec2(c.x * u_waterGrid.w, 0.5 + c.y * (0.5 * u_waterGrid.w));
}

vec2 Water_SceneUV(vec2 tactPx)
{
	return tactPx * u_waterSceneMap.xy + u_waterSceneMap.zw;
}

vec3 Water_SssTint()
{
	return (u_waterTint0.w > 0.5) ? vec3(0.07, 0.24, 0.34) : vec3(0.05, 0.22, 0.25);
}

vec3 Water_VolumeBase(float deepK, float sceneAmb, float night01)
{
	vec3 daySh = vec3(0.075, 0.215, 0.285) * u_waterTint0.rgb * u_waterSky.rgb;
	vec3 dayDp = vec3(0.032, 0.092, 0.168) * u_waterTint1.rgb * u_waterSky.rgb;
	vec3 ngtSh = vec3(0.022, 0.052, 0.118) * u_waterTint0.rgb;
	vec3 ngtDp = vec3(0.012, 0.030, 0.082) * u_waterTint1.rgb;
	float volGain = mix(0.22 + 0.78 * sceneAmb, 0.26 + 0.74 * sceneAmb, night01);
	return mix(mix(daySh, ngtSh, night01), mix(dayDp, ngtDp, night01), deepK) * volGain;
}

vec3 Water_FoamColor(float sceneAmb, float night01, float flash01, float ion01, vec3 dynLight)
{
	vec3 albedo = mix(vec3(0.76, 0.83, 0.88), vec3(0.11, 0.17, 0.27), night01);
	float ambK = mix(0.18 + 0.82 * sceneAmb, 0.22 + 0.78 * sceneAmb, night01);
	return albedo * ambK
		+ u_waterSunCol.rgb * (u_waterSun.w * 0.16 * sceneAmb * (1.0 - night01 * 0.85))
		+ dynLight * mix(0.90, 1.75, night01)
		+ u_waterStorm.rgb * (flash01 * 0.45 + ion01 * 0.14);
}

// Dedicated airborne splash whitewater color: crisp sunlit neutral-cool white (B >= G >= R) by day,
// bold silvery-blue moonlit spray by night (never pistachio-green, never black smudge, never neon).
vec3 Water_SplashFoamColor(float ambEff, float night01, float flash01, float ion01)
{
	vec3 dayAlbedo = vec3(0.95, 0.97, 1.00);
	vec3 ngtAlbedo = vec3(0.36, 0.47, 0.62);
	float dayGain = 0.72 + 0.30 * clamp(ambEff, 0.30, 1.15);
	float ngtGain = 0.56 + 0.44 * clamp(ambEff, 0.35, 1.15);
	vec3 base = mix(dayAlbedo * dayGain, ngtAlbedo * ngtGain, night01);
	vec3 neutralSun = mix(vec3_splat(1.0), u_waterSunCol.rgb, 0.22);
	base += neutralSun * (u_waterSun.w * 0.26 * clamp(ambEff, 0.35, 1.15) * (1.0 - night01 * 0.90));
	base += vec3(0.38, 0.50, 0.68) * (max(u_waterMoon.w, 0.40 * night01) * 0.16 * night01);
	base += u_waterStorm.rgb * (flash01 * 0.42 + ion01 * 0.12);
	return base;
}

// Shallow bed-sediment / mud spray tint (distinct earthy ochre-brown R > G > B in temperate; slush in snow).
vec3 Water_SiltColor(float sceneAmb, float night01, float flash01, float ion01, vec3 dynLight)
{
	float bedL = max(dot(u_waterTint2.rgb, vec3(0.333, 0.333, 0.333)), 0.12);
	vec3 bedNorm = u_waterTint2.rgb / bedL;
	vec3 mudDay = vec3(0.64, 0.48, 0.27) * (0.55 + 0.45 * clamp(bedNorm, vec3_splat(0.65), vec3_splat(1.35)));
	vec3 bedDay = mix(mudDay, vec3(0.62, 0.68, 0.74), u_waterTint0.w * 0.68);
	vec3 bedNgt = bedDay * vec3(0.42, 0.42, 0.46);
	vec3 albedo = mix(bedDay, bedNgt, night01);
	float ambK = mix(0.55 + 0.45 * sceneAmb, 0.52 + 0.48 * sceneAmb, night01);
	return albedo * ambK
		+ mix(vec3_splat(1.0), u_waterSunCol.rgb, 0.45) * (u_waterSun.w * 0.16 * sceneAmb * (1.0 - night01 * 0.88)) * (bedDay + vec3_splat(0.10))
		+ dynLight * (bedDay + vec3_splat(0.12)) * mix(0.75, 1.35, night01)
		+ u_waterStorm.rgb * (flash01 * 0.30 + ion01 * 0.08);
}

// Hue-preserving asymptotic headroom tonemap for splash primitives (strict anti-neon night clamp).
vec3 Water_SplashTonemap(vec3 c, float night01)
{
	vec3 cm = max(c, vec3_splat(0.0));
	float peak = max(cm.r, max(cm.g, cm.b));
	float lim = mix(1.08, 0.92, night01);
	return (peak > 1.0e-5) ? (cm * (lim * (1.0 - exp(-peak / lim)) / peak)) : vec3_splat(0.0);
}

vec2 Wsim_GroundToCell(vec2 fg)
{
	return vec2(fg.x + fg.y, fg.y - fg.x) * 0.70710678;
}

vec2 Wsim_CellToGround(vec2 fc)
{
	return vec2(fc.x - fc.y, fc.x + fc.y) * 0.70710678;
}

#if VFX_WATER_PASS == 2 || VFX_WATER_PASS >= 4
// POINT-sampled elevation tier & 4x4 sub-cell fluid mask (R: 0=solid, 1..127=fluid tier H+1, 128..255=active fall brink H_top+129).
float Wsim_TierAt(vec2 cellPos, out vec2 plungeJetDir)
{
	plungeJetDir = vec2(0.0, 0.0);
	if (u_waterGrid.z < 1.5 || cellPos.x < 1.0 || cellPos.y < 1.0
		|| cellPos.x >= u_waterGrid.z - 1.0 || cellPos.y >= u_waterGrid.z - 1.0)
	{
		return 0.0;
	}
	vec2 ci = floor(cellPos);
	vec4 tr = texture2DLod(s_waterTier, (ci + 0.5) * u_waterGrid.w, 0.0);
	float tb = floor(tr.r * 255.0 + 0.5);
	if (tb < 0.5) return 0.0;
	if (tb >= 127.5) return tb;
	vec2 sub = clamp(floor((cellPos - ci) * 4.0), vec2_splat(0.0), vec2_splat(3.0));
	float bitIdx = sub.y * 4.0 + sub.x;
	float mByte = (bitIdx < 7.5) ? floor(tr.g * 255.0 + 0.5) : floor(tr.b * 255.0 + 0.5);
	float lBit = (bitIdx < 7.5) ? bitIdx : (bitIdx - 8.0);
	if (floor(mod(floor(mByte / exp2(lBit) + 1.0e-4), 2.0)) < 0.5) return 0.0;
	float jByte = floor(tr.a * 255.0 + 0.5);
	if (jByte > 0.5)
	{
		float ang = (jByte - 1.0) * (6.2831853 / 254.0);
		plungeJetDir = vec2(cos(ang), sin(ang));
	}
	return tb;
}

// 0.0 = solid/different tier, 1.0 = same-tier open fluid, 2.0 = active waterfall brink outflow.
float Wsim_NeighborKind(vec2 cellPos, float myTier)
{
	vec2 dummy;
	float nb = Wsim_TierAt(cellPos, dummy);
	if (abs(nb - myTier) < 0.5) return 1.0;
	if (abs(nb - (myTier + 128.0)) < 0.5) return 2.0;
	return 0.0;
}
#endif

#if VFX_WATER_PASS >= 4
bool Wsim_SampleTerrain(vec2 cellPos, out vec2 baseFlowCell, out float rapids,
	out float obsWake, out float depthC, out float plunge, out float brink, out float plungeFlux,
	out float myTier, out vec2 plungeJetDir)
{
	baseFlowCell = vec2(0.0, 0.0);
	rapids = 0.0;
	obsWake = 0.0;
	depthC = 0.0;
	plunge = 0.0;
	brink = 0.0;
	plungeFlux = 0.0;
	myTier = Wsim_TierAt(cellPos, plungeJetDir);
	if (myTier < 0.5 || myTier >= 127.5)
	{
		return true;
	}
	vec4 fvw = texture2DLod(s_waterField, VFX_WATER_FLOW_UV(cellPos), 0.0);
	vec4 h0 = texture2DLod(s_waterHydro, Water_Hydro0UV(cellPos), 0.0);
	vec4 h1 = texture2DLod(s_waterHydro, Water_Hydro1UV(cellPos), 0.0);
	baseFlowCell = Wsim_GroundToCell((fvw.rg * 255.0 - 128.0) * (1.0 / 127.0));
	rapids = sat(h0.r * (1.0 + 0.35 * sat(u_wsimStep.z)));
	obsWake = h0.g;
	depthC = max(h0.b * 4.0, 0.05);
	plunge = sat((h0.a - 0.5) * 2.0);
	brink = h1.r;
	plungeFlux = h1.a;
	if (dot(plungeJetDir, plungeJetDir) < 0.25 && plungeFlux > 0.05)
	{
		vec2 jraw = (h1.gb * 255.0 - 128.0) * (1.0 / 127.0);
		float jl = length(jraw);
		if (jl > 0.15) plungeJetDir = jraw / jl;
	}
	return false;
}

vec4 Wsim_SamplePointSafe(sampler2D s, vec2 texXY, out bool inBounds)
{
	if (texXY.x < 0.49 || texXY.y < 0.49 || texXY.x > (WSIM_N - 0.49) || texXY.y > (WSIM_N - 0.49))
	{
		inBounds = false;
		return vec4_splat(0.0);
	}
	inBounds = true;
	vec2 tc = floor(texXY) + 0.5;
	return texture2DLod(s, tc * WSIM_INV_N, 0.0);
}

vec4 Wsim_FetchTierTex(sampler2D s, vec2 idxXY, vec2 originCell, float myTier, vec4 fallback)
{
	if (idxXY.x < 0.0 || idxXY.y < 0.0 || idxXY.x > (WSIM_N - 1.0) || idxXY.y > (WSIM_N - 1.0))
	{
		return fallback;
	}
	vec2 cPos = originCell + (idxXY + 0.5) * (1.0 / WSIM_TPC);
	if (Wsim_NeighborKind(cPos, myTier) < 0.5 || Wsim_NeighborKind(cPos, myTier) > 1.5)
	{
		return fallback;
	}
	return texture2DLod(s, (idxXY + 0.5) * WSIM_INV_N, 0.0);
}

vec4 Wsim_CatmullRom(vec4 p0, vec4 p1, vec4 p2, vec4 p3, float f)
{
	float f2 = f * f;
	float f3 = f2 * f;
	return 0.5 * (
		(2.0 * p1) +
		(-p0 + p2) * f +
		(2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3) * f2 +
		(-p0 + 3.0 * p1 - 3.0 * p2 + p3) * f3
	);
}

// 12-tap tier-safe clamped Catmull-Rom cubic advection (strictly TVD, zero wall/tier bleed).
vec4 Wsim_SampleCubicTierSafe(sampler2D s, vec2 texXYPrev, vec2 prevOriginCell, float myTier, vec4 selfVal)
{
	vec2 p = texXYPrev - 0.5;
	vec2 i = floor(p);
	vec2 f = clamp(p - i, vec2_splat(0.0), vec2_splat(1.0));

	bool ok00 = (Wsim_NeighborKind(prevOriginCell + (i + vec2(0.5, 0.5)) * 0.25, myTier) > 0.5 && Wsim_NeighborKind(prevOriginCell + (i + vec2(0.5, 0.5)) * 0.25, myTier) < 1.5);
	bool ok10 = (Wsim_NeighborKind(prevOriginCell + (i + vec2(1.5, 0.5)) * 0.25, myTier) > 0.5 && Wsim_NeighborKind(prevOriginCell + (i + vec2(1.5, 0.5)) * 0.25, myTier) < 1.5);
	bool ok01 = (Wsim_NeighborKind(prevOriginCell + (i + vec2(0.5, 1.5)) * 0.25, myTier) > 0.5 && Wsim_NeighborKind(prevOriginCell + (i + vec2(0.5, 1.5)) * 0.25, myTier) < 1.5);
	bool ok11 = (Wsim_NeighborKind(prevOriginCell + (i + vec2(1.5, 1.5)) * 0.25, myTier) > 0.5 && Wsim_NeighborKind(prevOriginCell + (i + vec2(1.5, 1.5)) * 0.25, myTier) < 1.5);

	vec4 result = selfVal;
	if (!(ok00 && ok10 && ok01 && ok11))
	{
		float w00 = ok00 ? (1.0 - f.x) * (1.0 - f.y) : 0.0;
		float w10 = ok10 ? f.x * (1.0 - f.y) : 0.0;
		float w01 = ok01 ? (1.0 - f.x) * f.y : 0.0;
		float w11 = ok11 ? f.x * f.y : 0.0;
		float wsum = w00 + w10 + w01 + w11;
		if (wsum >= 1.0e-4)
		{
			vec4 acc = vec4_splat(0.0);
			if (ok00) acc += Wsim_FetchTierTex(s, i + vec2(0.0, 0.0), prevOriginCell, myTier, selfVal) * w00;
			if (ok10) acc += Wsim_FetchTierTex(s, i + vec2(1.0, 0.0), prevOriginCell, myTier, selfVal) * w10;
			if (ok01) acc += Wsim_FetchTierTex(s, i + vec2(0.0, 1.0), prevOriginCell, myTier, selfVal) * w01;
			if (ok11) acc += Wsim_FetchTierTex(s, i + vec2(1.0, 1.0), prevOriginCell, myTier, selfVal) * w11;
			result = acc / wsum;
		}
	}
	else
	{
		vec4 c00 = texture2DLod(s, (i + vec2(0.5, 0.5)) * WSIM_INV_N, 0.0);
		vec4 c10 = texture2DLod(s, (i + vec2(1.5, 0.5)) * WSIM_INV_N, 0.0);
		vec4 c01 = texture2DLod(s, (i + vec2(0.5, 1.5)) * WSIM_INV_N, 0.0);
		vec4 c11 = texture2DLod(s, (i + vec2(1.5, 1.5)) * WSIM_INV_N, 0.0);

		vec4 l0 = Wsim_FetchTierTex(s, i + vec2(-1.0, 0.0), prevOriginCell, myTier, c00);
		vec4 r0 = Wsim_FetchTierTex(s, i + vec2( 2.0, 0.0), prevOriginCell, myTier, c10);
		vec4 l1 = Wsim_FetchTierTex(s, i + vec2(-1.0, 1.0), prevOriginCell, myTier, c01);
		vec4 r1 = Wsim_FetchTierTex(s, i + vec2( 2.0, 1.0), prevOriginCell, myTier, c11);
		vec4 t0 = Wsim_FetchTierTex(s, i + vec2( 0.0,-1.0), prevOriginCell, myTier, c00);
		vec4 t1 = Wsim_FetchTierTex(s, i + vec2( 1.0,-1.0), prevOriginCell, myTier, c10);
		vec4 b0 = Wsim_FetchTierTex(s, i + vec2( 0.0, 2.0), prevOriginCell, myTier, c01);
		vec4 b1 = Wsim_FetchTierTex(s, i + vec2( 1.0, 2.0), prevOriginCell, myTier, c11);

		vec4 rowM1 = Wsim_CatmullRom(c00, t0, t1, c10, f.x);
		vec4 row0  = Wsim_CatmullRom(l0, c00, c10, r0, f.x);
		vec4 row1  = Wsim_CatmullRom(l1, c01, c11, r1, f.x);
		vec4 row2  = Wsim_CatmullRom(c01, b0, b1, c11, f.x);
		vec4 val   = Wsim_CatmullRom(rowM1, row0, row1, row2, f.y);

		vec4 cMin = min(min(c00, c10), min(c01, c11));
		vec4 cMax = max(max(c00, c10), max(c01, c11));
		result = clamp(val, cMin, cMax);
	}
	return result;
}
#endif

float Water_Hash2(vec2 p)
{
	precise vec3 p3 = fract(vec3(p.xyx) * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	precise float hv = fract((p3.x + p3.y) * p3.z);
	return hv;
}

vec3 Water_Noised2(vec2 p)
{
	vec2 ix = floor(p);
	vec2 fv = p - ix;
	vec2 uv = fv * fv * fv * (fv * (fv * 6.0 - 15.0) + 10.0);
	vec2 du = 30.0 * fv * fv * (fv * (fv - 2.0) + 1.0);
	precise vec2 ib = ix + vec2(1.0, 0.0);
	precise vec2 ic = ix + vec2(0.0, 1.0);
	precise vec2 id = ix + vec2(1.0, 1.0);
	float ha = Water_Hash2(ix);
	float hb = Water_Hash2(ib);
	float hc = Water_Hash2(ic);
	float hd = Water_Hash2(id);
	float k1 = hb - ha;
	float k2 = hc - ha;
	float k4 = ha - hb - hc + hd;
	return vec3(ha + k1 * uv.x + k2 * uv.y + k4 * uv.x * uv.y,
		du * vec2(k1 + k4 * uv.y, k2 + k4 * uv.x));
}

float Water_Noise2(vec2 p)
{
	return Water_Noised2(p).x;
}

vec2 Water_WorldUV(vec2 fragCoord)
{
	float invD = max(u_waterGrid.x, 0.0001);
	vec2 fc = fragCoord;
	if (u_waterGrid.y > 0.5)
	{
		fc.y = u_waterTint1.w / invD - fc.y;
	}
	vec2 viewOff = mul(u_view, vec4(0.0, 0.0, 0.0, 1.0)).xy;
	vec2 fragPx = (fc - viewOff) * invD;
	return (fragPx - u_waterView.xy) * u_waterView.zw;
}

float Water_TanhPade(float x)
{
	float cx = min(max(x, 0.0), 2.8);
	float x2 = cx * cx;
	return (x >= 2.8) ? 1.0 : clamp(cx * (27.0 + x2) / (27.0 + 9.0 * x2), 0.0, 1.0);
}

// Helper for 1 Gerstner band with JONSWAP weighting, Eikonal bathymetric refraction, and Doppler current steepening.
// Zero mutable local arrays (avoids DX11 FXC temp-array spills).
void Water_AccumBand(
	vec2 gs, float tSec, vec2 wd, vec2 rotCS,
	float k0, float omg, float a0, float sh0, float ph0,
	float kp, float gammaEff, float baseAmp, float steepTarget,
	float dFine, float dWarp, float bedSlope, vec2 shoreNorm, vec2 uPhys, bool allowRefr,
	inout vec2 grad, inout float eta, inout float jxx, inout float jyy, inout float jxy)
{
	vec2 dvec = vec2(wd.x * rotCS.x - wd.y * rotCS.y, wd.x * rotCS.y + wd.y * rotCS.x);
	float r = kp / k0;
	float dk = k0 - kp;
	float sigma = 0.38 * kp;
	float jGain = sqrt(max(exp(-0.625 * r * r) * (1.0 + gammaEff * exp(-(dk * dk) / max(2.0 * sigma * sigma, 1.0e-4))), 0.0));

	// Bretherton-Garrett wind-against-current Doppler steepening.
	float c0 = omg / k0;
	float uPar = dot(uPhys, dvec);
	float mu = clamp(-uPar / max(c0, 0.1), -0.45, 0.62);
	float mAmp = rsqrt(max(1.0 - 0.85 * mu, 0.34));
	float mSteep = 1.0 / max(1.0 - 0.92 * mu, 0.38);

	// Explicit Fenton (1988) finite-depth dispersion ratio c(D)/c0.
	float D = max(dFine, 0.04) * 2.2;
	float ni = clamp(pow(max(Water_TanhPade(pow(max(k0 * D, 1.0e-4), 0.75)), 0.02), 0.6666667), 0.35, 1.0);
	float shoreDamp = smoothstep(0.0, 0.35, dFine);
	float ks = mix(0.15, min(pow(ni, -0.45), 1.35), shoreDamp);

	float amp = baseAmp * a0 * jGain * mAmp * ks;
	float stp = min(0.24, steepTarget * sh0 * jGain * mSteep * ks);

	float thDeep = k0 * dot(dvec, gs) - omg * tSec + ph0;
	float sD = sin(thDeep);
	float cD = cos(thDeep);

	float wRefr = 0.0;
	if (allowRefr)
	{
		wRefr = sat((1.0 - ni) * 1.65) * smoothstep(0.15, 0.68, bedSlope) * smoothstep(-0.40, 0.25, dot(dvec, shoreNorm));
	}
	if (wRefr > 0.005)
	{
		float Lc = 2.206;
		float dw = max(dFine + dWarp, 0.01);
		float psi = k0 * Lc * (dw + 0.55 * log(1.0 + dw / 0.35));
		float dpsi = k0 * Lc * (1.0 + 0.55 / (0.35 + dFine));
		float thSh = -psi + 0.26 * k0 * dot(dvec, gs) - omg * tSec + ph0;
		vec2 kEff = shoreNorm * (dpsi * bedSlope / Lc) + dvec * (0.26 * k0);
		float kEffLen = max(length(kEff), 1.0e-4);
		vec2 dSh = kEff / kEffLen;
		float sS = sin(thSh);
		float cS = cos(thSh);
		float cd = sqrt(max(1.0 - wRefr * wRefr, 0.0));
		float cs = wRefr;
		eta += amp * (cd * sD + cs * sS);
		grad += (dvec * (k0 * cd * cD) + kEff * (cs * cS)) * (amp * 3.05);
		float ds = stp * (cd * sD + cs * sS);
		vec2 dm = normalize(dvec * cd + dSh * cs + vec2(1.0e-5, 0.0));
		jxx -= ds * dm.x * dm.x;
		jyy -= ds * dm.y * dm.y;
		jxy -= ds * dm.x * dm.y;
	}
	else
	{
		eta += amp * sD;
		grad += dvec * (amp * k0 * cD * 3.05);
		float dsk = stp * sD;
		jxx -= dsk * dvec.x * dvec.x;
		jyy -= dsk * dvec.y * dvec.y;
		jxy -= dsk * dvec.x * dvec.y;
	}
}

void Water_EvalGerstner(vec2 g, float tSec, vec2 windDir, float dFine, float bedSlope, vec2 shoreNorm,
	vec2 flowG, float bodyClass, float bodyShape, float wind01, float seaState, bool isStill,
	out vec2 grad, out float eta, out float jacobian)
{
	float wl = length(windDir);
	vec2 wd = (wl > 1.0e-4) ? (windDir / wl) : vec2(0.70710678, 0.70710678);

	float fetch01 = smoothstep(0.04, 0.92, bodyClass) * (1.0 - 0.45 * clamp(bodyShape, 0.0, 1.0));
	float seaEff = clamp(seaState, 0.0, 1.5) * mix(0.32, 1.0, smoothstep(0.15, 0.95, bodyClass)) * (isStill ? 0.0 : 1.0);
	float sea01 = min(seaEff, 1.0);
	float seaDrive = sat(0.55 * fetch01 + 0.45 * sea01) * sat(0.22 + 0.78 * fetch01);
	float kp = mix(2.05, 0.46, seaDrive);
	float gammaEff = 0.35 + 1.35 * min(seaEff, 1.2) * fetch01;

	// Leeward coastal shelter when wind blows offshore.
	float offShore = smoothstep(-0.15, -0.65, dot(wd, shoreNorm)) * smoothstep(0.15, 0.60, bedSlope);
	float shelter = mix(1.0, mix(0.45, 1.0, smoothstep(0.2, 1.8, dFine)), offShore);

	float famp = isStill ? 0.03 : clamp(0.32 + 1.28 * (0.20 + 0.80 * fetch01) * (0.34 + 0.33 * wind01 + 0.33 * sea01), 0.28, 1.65);
	float baseAmp = 0.34 * famp * (0.60 + 0.40 * sea01 + 0.18 * max(seaEff - 1.0, 0.0)) * shelter;
	float steepTarget = min(0.86, (0.38 + 0.42 * sea01) * clamp(famp, 0.25, 1.35) * shelter);

	vec2 gs = g * 0.065;
	vec2 uPhys = flowG * 2.4;
	float dWarp = 0.12 * (Water_Noise2(g * 0.010) - 0.5);

	eta = 0.0;
	grad = vec2(0.0, 0.0);
	float jxx = 1.0, jyy = 1.0, jxy = 0.0;

	// Precomputed cos/sin of band angles {0.00, 0.31, -0.44, 0.78, -0.92, 1.35}.
	Water_AccumBand(gs, tSec, wd, vec2(1.0000,  0.0000), 0.42, 2.02983, 0.40, 0.30, 0.00, kp, gammaEff, baseAmp, steepTarget, dFine, dWarp, bedSlope, shoreNorm, uPhys, true,  grad, eta, jxx, jyy, jxy);
	Water_AccumBand(gs, tSec, wd, vec2(0.9523,  0.3051), 0.67, 2.56373, 0.24, 0.22, 1.70, kp, gammaEff, baseAmp, steepTarget, dFine, dWarp, bedSlope, shoreNorm, uPhys, true,  grad, eta, jxx, jyy, jxy);
	Water_AccumBand(gs, tSec, wd, vec2(0.9048, -0.4259), 1.03, 3.17873, 0.16, 0.17, 3.10, kp, gammaEff, baseAmp, steepTarget, dFine, dWarp, bedSlope, shoreNorm, uPhys, true,  grad, eta, jxx, jyy, jxy);
	Water_AccumBand(gs, tSec, wd, vec2(0.7109,  0.7033), 1.58, 3.93698, 0.10, 0.13, 4.60, kp, gammaEff, baseAmp, steepTarget, dFine, dWarp, bedSlope, shoreNorm, uPhys, false, grad, eta, jxx, jyy, jxy);
	Water_AccumBand(gs, tSec, wd, vec2(0.6058, -0.7956), 2.41, 4.86231, 0.06, 0.10, 2.30, kp, gammaEff, baseAmp, steepTarget, dFine, dWarp, bedSlope, shoreNorm, uPhys, false, grad, eta, jxx, jyy, jxy);
	Water_AccumBand(gs, tSec, wd, vec2(0.2190,  0.9757), 3.65, 5.98385, 0.04, 0.08, 5.20, kp, gammaEff, baseAmp, steepTarget, dFine, dWarp, bedSlope, shoreNorm, uPhys, false, grad, eta, jxx, jyy, jxy);
	jacobian = jxx * jyy - jxy * jxy;
}

vec2 Water_CapillaryGrad(vec2 g, float tClock, vec2 windDir, float amp)
{
	vec2 d1 = normalize(mix(windDir, vec2(0.14, 0.99), 0.68));
	vec2 d2 = vec2(d1.x * 0.82 - d1.y * 0.57, d1.x * 0.57 + d1.y * 0.82);
	vec2 a1 = vec2(-d1.y, d1.x);
	vec2 a2 = vec2(-d2.y, d2.x);
	float k1a = 0.155;
	float k1c = 0.042;
	vec2 q1 = vec2(dot(g, d1) * k1a, dot(g, a1) * k1c) - vec2(tClock * 0.022, 0.0) + vec2(63.1, 19.7);
	vec3 n1 = Water_Noised2(q1);
	vec3 n1b = Water_Noised2(q1 * 1.97 + vec2(tClock * 0.016, tClock * 0.010) + vec2(11.3, 4.7));
	vec2 dq1 = n1.yz + 0.42 * 1.97 * n1b.yz;
	vec2 g1 = (d1 * (dq1.x * k1a) + a1 * (dq1.y * k1c)) * 0.58;

	float k2a = 0.225;
	float k2c = 0.078;
	vec2 q2 = vec2(dot(g, d2) * k2a, dot(g, a2) * k2c) - vec2(tClock * 0.028, 0.0) + vec2(27.4, 83.2);
	vec3 n2 = Water_Noised2(q2);
	vec2 g2 = (d2 * (n2.y * k2a) + a2 * (n2.z * k2c)) * 0.30;
	return (g1 + g2) * amp;
}

// Dispersive 2-ring gravity-capillary raindrop packets (same 2x2 neighborhood, cylindrical decay).
vec2 Water_RainRings(vec2 g, float tClock, float rain01, bool isStill)
{
	if (rain01 <= 0.01) return vec2(0.0, 0.0);
	float cellSz = isStill ? 18.0 : 25.0;
	float radius = 9.5;
	float rate = 0.046;
	float dens = 0.58 * rain01;
	vec2 grad = vec2(0.0, 0.0);
	vec2 baseCell = floor(g / cellSz - 0.5);
	for (int jy = 0; jy < 2; ++jy)
	{
		for (int ix = 0; ix < 2; ++ix)
		{
			precise vec2 cc = baseCell + vec2(float(ix), float(jy));
			float h0 = Water_Hash2(cc + vec2(3.7, 1.9));
			float life = tClock * rate + h0;
			float gen = floor(life);
			float ph = life - gen;
			float on = step(Water_Hash2(cc + vec2(gen * 0.137, gen * 0.071)), dens);
			vec2 atPt = (cc + 0.2 + 0.6 * vec2(Water_Hash2(cc + vec2(gen, 7.0)), Water_Hash2(cc + vec2(11.0, gen)))) * cellSz;
			vec2 dv = g - atPt;
			float rv = length(dv);
			float x1 = (rv - ph * radius) / 1.35;
			float x2 = (rv - (ph * radius - 2.35)) / 1.10;
			float env = on * sq(1.0 - ph) * rsqrt(1.0 + 0.12 * rv);
			float cap2 = smoothstep(0.12, 0.30, ph) * 0.58;
			float slope = -2.0 * env * (x1 * exp(-x1 * x1) * (1.0 / 1.35) + cap2 * x2 * exp(-x2 * x2) * (1.0 / 1.10));
			grad += (rv > 0.001) ? (dv / rv) * slope : vec2(0.0, 0.0);
		}
	}
	return grad;
}

// Fast analytical optical caustic interference (3.6x faster than 2x9-tap Voronoi loops).
float Water_CausticField(vec2 p, float tSec)
{
	float a = sin(dot(p, vec2(1.00, 0.37)) + tSec * 1.15)
		+ sin(dot(p, vec2(-0.54, 0.91)) - tSec * 0.92 + 1.7);
	vec2 p2 = p * 1.27 + vec2(a * 0.42, -a * 0.36);
	float b = sin(dot(p2, vec2(0.79, -0.68)) + tSec * 1.31 + 2.4)
		+ sin(dot(p2, vec2(0.28, 1.12)) - tSec * 1.07 + 4.1);
	float f1 = exp(-a * a * 1.85);
	float f2 = exp(-b * b * 1.85);
	return sat(f1 * f2 * 1.65 + 0.28 * (f1 + f2) * f1 * f2);
}

vec3 Water_SkyDome(vec3 R)
{
	float rz = max(R.z, 0.0);
	float night01 = u_waterWx.z;
	float ion01 = u_waterWx.w;
	float flash01 = u_waterSky.w;

	vec3 dayZen = vec3(0.12, 0.30, 0.56) * u_waterSky.rgb;
	vec3 dayHor = vec3(0.48, 0.62, 0.74) * u_waterSky.rgb;
	vec3 nightZen = vec3(0.016, 0.036, 0.095);
	vec3 nightHor = vec3(0.048, 0.088, 0.175);
	vec3 skyCol = mix(mix(dayHor, nightHor, night01), mix(dayZen, nightZen, night01), pow(max(rz, 1.0e-5), 0.55));

	vec3 sunD = u_waterSun.xyz / max(length(u_waterSun.xyz), 1.0e-5);
	float sd = max(dot(R, sunD), 0.0);
	skyCol += u_waterSunCol.rgb * u_waterSun.w * (pow(sd, 6.0) * 0.20 + pow(sd, 48.0) * 0.52) * (1.0 - night01 * 0.85);

	vec3 moonD = u_waterMoon.xyz / max(length(u_waterMoon.xyz), 1.0e-5);
	float md = max(dot(R, moonD), 0.0);
	skyCol += vec3(0.55, 0.68, 0.90) * u_waterMoon.w * (pow(md, 8.0) * 0.18 + pow(md, 56.0) * 0.48);

	vec2 cloudUV = R.xy / (rz + 0.24);
	float tSec = u_waterTime.y * (1.0 / 15.0);
	vec2 cf = texture3DLod(s_vfxField, vec3(cloudUV * 0.14 + vec2(tSec * 0.006, tSec * 0.003), tSec * 0.0025), 0.0).rg;
	float cDens = smoothstep(0.46, 0.78, dot(cf, vec2(0.55, 0.45)));
	vec3 cLit = mix(vec3(0.76, 0.82, 0.88) * u_waterSky.rgb, vec3(0.055, 0.080, 0.135), night01)
		+ u_waterSunCol.rgb * u_waterSun.w * pow(sd, 4.0) * 0.24 * (1.0 - night01 * 0.8);
	skyCol = mix(skyCol, cLit, cDens * 0.36 * smoothstep(0.02, 0.25, rz));

	skyCol = mix(skyCol, skyCol * 0.72 + u_waterStorm.rgb * mix(0.26, 0.08, night01), ion01 * 0.52);
	skyCol += u_waterStorm.rgb * flash01 * (0.20 + 0.30 * (1.0 - rz));
	return max(skyCol, vec3(0.0, 0.0, 0.0));
}

float Water_Ggx(float ndh, float alpha)
{
	float a2 = alpha * alpha;
	float dv = ndh * ndh * (a2 - 1.0) + 1.0;
	float rv = a2 / max(dv, 1.0e-5);
	return rv * rv;
}

#endif


