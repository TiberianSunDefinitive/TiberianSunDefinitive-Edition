// ============================================================================
// Open Tiberian Sun (OpenTS) - Unified Isometric Voxel (.VXL/.HVA), Terrain
// (.TMP/ZDATA.MP), and Clustered 2.5D Deferred Lighting Shader (HLSL SM 6.0)
// ============================================================================
// Compiles to Vulkan SPIR-V, DirectX 12 DXIL, and Metal MSL via SDL_shadercross:
//   https://github.com/libsdl-org/SDL_shadercross
//
// Technical Specifications Grounded in Shader Logic:
// - Unified Isometric & Voxel Depth: https://modenc.renegadeprojects.com/TMPTiles
// - Elevation Step (104 leptons/level, 416 leptons/bridge): https://modenc.renegadeprojects.com/DamageAirConsiderBridges
// - Voxel Normals (TS mode 2 = 36, RA2 mode 4 = 245; see OpenTS code/voxlib.cpp)
// - VPL 32-Slice Blinn-Phong Lookup: https://modenc.renegadeprojects.com/VPL
// - House Remap (Indices 16..31) & Glow (240..254): https://modenc.renegadeprojects.com/Remap
// - AlphaImage Grayscale Lightmaps (#127 neutral): https://modenc.renegadeprojects.com/AlphaImage
// - Clustered 2.5D Deferred Shading: https://www.cse.chalmers.se/~uffe/clustered_shading_preprint.pdf
// ============================================================================

// ----------------------------------------------------------------------------
// 1. Constant Buffers & Global Uniforms
// ----------------------------------------------------------------------------
cbuffer IsoFrameUniforms : register(b0, space0)
{
    float4x4 u_OrthoViewProj;       // Pure 2:1 dimetric orthographic matrix (zero perspective foreshortening)
    float2   u_CameraWorldOrigin;   // Camera top-left in world leptons
    float2   u_ViewportPixels;      // Render target resolution (e.g. 3840x2160)
    float    u_ZNormScale;          // Maps isometric lepton depth -> Reversed-Z [1.0 = near, 0.0 = far]
    float    u_ZNormBias;
    uint3    u_ClusterGridDim;      // 2.5D cluster dimensions, e.g. (240, 135, 16) at 4K or (120, 68, 16) at 1080p
    uint     u_RenderVisualMode;    // 0 = Classic 1999 (.VPL + 8-bit PAL), 1 = Modern HD PBR
    float3   u_SunDirection;        // Default TS/RA2 VoxelLightSource: normalize(float3(0.201, -0.907, -0.362))
    float    u_MapAmbient;          // [Lighting] -> Ambient (or IonAmbient during Ion Storm)
    float3   u_MapTintRGB;          // [Lighting] -> Red, Green, Blue (or IonRed/Green/Blue)
    float    u_MapLevelStep;        // [Lighting] -> Level (intensity gain per cliff elevation step)
    float    u_MapGroundOffset;     // [Lighting] -> Ground baseline modifier
    float    u_PaletteQuantize;     // 0.0 = smooth 16-bit HDR, 1.0 = authentic 1999 LUT banding
    float2   u_Padding0;
};

cbuffer VxlLimbDrawUniforms : register(b1, space0)
{
    float4x4 u_LimbWorldMatrix;     // Combines Chassis/Turret/Barrel rotation + HVA 3x4 + Voxel Bounds scale
    float4x4 u_LimbInvTranspose;    // Inverse-transpose for transforming TS/RA2 normal vectors
    float3   u_LimbMinBounds;       // .VXL tailer MinBounds (for OBB DDA Ray-Marching)
    uint     u_NormalsMode;         // 2 = Tiberian Sun (36 normals), 4 = Red Alert 2 (245 normals)
    float3   u_LimbMaxBounds;       // .VXL tailer MaxBounds
    uint     u_HouseColorId;        // Owning HouseClass color scheme index
    uint3    u_VxlGridDim;          // (xsize, ysize, zsize)
    float    u_SubterraneanClipZ;   // World Z in leptons of underlying cell (clips burrowing Devil's Tongue/SAPC)
    uint     u_IsSubterranean;      // 1 if emerging/burrowing on SubterraneanActorLayer
    float3   u_Padding1;
};

// Normal lookup tables, uploaded from OpenTS VoxelNormalTables[] (code/voxlib.cpp).
// Entry counts per normals_mode: 1 = 16, 2 = 36 (Tiberian Sun), 3 = 64, 4 = 245 (Red Alert 2).
cbuffer WestwoodNormalTables : register(b2, space0)
{
    float4 u_TsNormals36[36];       // normals_mode == 2 (all stock Tiberian Sun voxels)
    float4 u_Ra2Normals245[245];    // normals_mode == 4 (RA2-format voxels used by mods)
};

// Clustered 2.5D Light Culling Dispatch Uniforms
cbuffer ClusterBuildUniforms : register(b3, space0)
{
    uint u_ActivePointLightCount;   // Active count in g_PointLights
    uint u_MaxLightsPerCluster;     // Per-cluster light index cap (<= 64)
    uint u_MaxTotalClusterIndices;  // Total element capacity of g_RWClusterLightIndices
    uint u_ClusterBuildFlags;       // Bit 0: 1 = deterministic fixed stride (clusterIdx * u_MaxLightsPerCluster), 0 = compact atomic pool
};

// ----------------------------------------------------------------------------
// 2. Bindless / Descriptor Textures, SRVs & Compute UAVs
// ----------------------------------------------------------------------------
struct GpuVoxelInstance
{
    uint PackedXYZColor;            // bits 0..7: X, 8..15: Y, 16..23: Z, 24..31: color_idx
    uint PackedNormalMaskAoFlags;   // bits 0..7: normal_idx, 8..13: face_mask, 16..23: AO, 24..31: flags
};

struct ClusteredPointLight
{
    float3 WorldLeptons;
    float  RadiusLeptons;
    float3 ColorRGB;
    float  Intensity;               // Supports negative LightIntensity for Stealth/Darkness generators
};

StructuredBuffer<GpuVoxelInstance>    g_VoxelInstances         : register(t0, space0);
Texture3D<uint2>                      g_VxlVolumeTex           : register(t1, space0); // R8G8_UINT (color_idx, normal_idx)
Texture2D<float4>                     g_UnitPaletteLUT         : register(t2, space0); // 256x1 RGBA8 converted from 6-bit VGA
Texture2D<uint>                       g_VplLookupTable         : register(t3, space0); // 256x32 R8_UINT (voxels.vpl)
Texture2D<uint>                       g_HouseRemapLUT          : register(t4, space0); // 16xN_Houses remap indices for 16..31
StructuredBuffer<ClusteredPointLight> g_PointLights            : register(t5, space0);
StructuredBuffer<uint2>               g_ClusterLightGrid       : register(t6, space0); // (offset, count) per 16x16x16 cluster
StructuredBuffer<uint>                g_ClusterLightIndices    : register(t7, space0);

// Fullscreen Deferred Resolve G-Buffer & AlphaImage Lightmap SRVs
Texture2D<float4>                     g_GBufferRT0_AlbedoSpec  : register(t8, space0);  // RGB = Albedo * AO, A = Specular
Texture2D<float4>                     g_GBufferRT1_NormalMode  : register(t9, space0);  // RGB = Encoded World Normal, A = Shading Mode
Texture2D<float4>                     g_GBufferRT2_EmissiveMask: register(t10, space0); // RGB = Emissive, A = AO
Texture2D<uint>                       g_GBufferRT3_WorldZLepton: register(t11, space0); // R16_UINT biased Z_w + 512 leptons
Texture2D<float>                      g_AlphaImageLightmap     : register(t12, space0); // R8_UNORM grayscale AlphaImage (#127/255 = neutral)

// Compute Light Cluster Binning UAVs
RWStructuredBuffer<uint2>             g_RWClusterLightGrid     : register(u0, space0);
RWStructuredBuffer<uint>              g_RWClusterLightIndices  : register(u1, space0);
RWStructuredBuffer<uint>              g_RWClusterIndexCounter  : register(u2, space0);

// ----------------------------------------------------------------------------
// 3. Helper Functions: Reversed-Z Isometric Depth & Normal Lookup
//    Ref: https://modenc.renegadeprojects.com/TMPTiles
//    Ref: https://github.com/OpenRA/OpenRA/issues/13246
// ----------------------------------------------------------------------------
float ComputeUnifiedReversedIsoDepth(float3 worldLeptons, float zRampOffset, float tmpZDataOffset)
{
    // In Tiberian Sun, 1 cell = 256x256 leptons (48x24 px), 1 height level = 104 leptons (12 px).
    // Iso depth increases toward the bottom of the screen (X_w + Y_w) and with vertical elevation Z_w.
    const float kElevationToIsoDepth = 256.0f / 104.0f; // 2.46153846f
    float isoDepth = (worldLeptons.x + worldLeptons.y) + (worldLeptons.z * kElevationToIsoDepth);
    isoDepth += zRampOffset - tmpZDataOffset;

    // Map into Reversed-Z [1.0 = near clip, 0.0 = far clip] for D32_FLOAT precision
    return saturate(1.0f - (isoDepth * u_ZNormScale + u_ZNormBias));
}

float3 FetchWestwoodVoxelNormal(uint normalIndex, uint normalsMode)
{
    if (normalsMode == 4u)
    {
        uint idx = min(normalIndex, 244u);
        return u_Ra2Normals245[idx].xyz;
    }
    else
    {
        uint idx = min(normalIndex, 35u);
        return u_TsNormals36[idx].xyz;
    }
}

uint ApplyHouseColorRemap(uint baseColorIndex, uint houseId)
{
    // Palette indices 16..31 remap to the owning player's house color gradient
    // Ref: https://modenc.renegadeprojects.com/Remap
    if (baseColorIndex >= 16u && baseColorIndex <= 31u)
    {
        return g_HouseRemapLUT.Load(int3(baseColorIndex - 16u, houseId, 0));
    }
    return baseColorIndex;
}

// ----------------------------------------------------------------------------
// 4. Primary Voxel Vertex Shader (8-Byte Instanced Cube/Face Rasterization)
// ----------------------------------------------------------------------------
struct VSInput
{
    float3 CubeVertexPos : POSITION;  // Unit cube [0..1]^3 vertex
    uint   FaceIndex     : TEXCOORD0; // 0..5 (+X, -X, +Y, -Y, +Z, -Z)
    uint   InstanceId    : SV_InstanceID;
};

struct VoxelPSInput
{
    float4 ClipPos       : SV_Position;
    float3 WorldLeptons  : TEXCOORD0;
    float3 WorldNormal   : TEXCOORD1;
    nointerpolation uint ColorIndex   : TEXCOORD2;
    nointerpolation uint AmbientOcc   : TEXCOORD3;
    nointerpolation uint MaterialFlag : TEXCOORD4;
    float  ClipDistance0 : SV_ClipDistance0; // Hardware clip plane for subterranean emergence
};

VoxelPSInput VSMain_InstancedVoxel(VSInput input)
{
    VoxelPSInput output;
    GpuVoxelInstance inst = g_VoxelInstances[input.InstanceId];

    uint3 voxelGridCoord = uint3(
        inst.PackedXYZColor & 0xFFu,
        (inst.PackedXYZColor >> 8u) & 0xFFu,
        (inst.PackedXYZColor >> 16u) & 0xFFu);
    uint colorIdx    = (inst.PackedXYZColor >> 24u) & 0xFFu;
    uint normalIdx   = inst.PackedNormalMaskAoFlags & 0xFFu;
    uint faceMask    = (inst.PackedNormalMaskAoFlags >> 8u) & 0x3Fu;
    uint ambientOcc  = (inst.PackedNormalMaskAoFlags >> 16u) & 0xFFu;
    uint matFlags    = (inst.PackedNormalMaskAoFlags >> 24u) & 0xFFu;

    // Cull interior hidden faces via degenerating the vertex
    if ((faceMask & (1u << input.FaceIndex)) == 0u || colorIdx == 0u)
    {
        output.ClipPos       = float4(0.0f, 0.0f, 0.0f, 0.0f);
        output.WorldLeptons  = float3(0.0f, 0.0f, 0.0f);
        output.WorldNormal   = float3(0.0f, 0.0f, 1.0f);
        output.ColorIndex    = 0u;
        output.AmbientOcc    = 255u;
        output.MaterialFlag  = 0u;
        output.ClipDistance0 = -1.0f;
        return output;
    }

    float3 localVoxelPos = float3(voxelGridCoord) + input.CubeVertexPos;
    float4 worldPos4     = mul(u_LimbWorldMatrix, float4(localVoxelPos, 1.0f));
    float3 localNormal   = FetchWestwoodVoxelNormal(normalIdx, u_NormalsMode);
    float3 worldNormal   = normalize(mul((float3x3)u_LimbInvTranspose, localNormal));

    output.ClipPos       = mul(u_OrthoViewProj, worldPos4);
    output.WorldLeptons  = worldPos4.xyz;
    output.WorldNormal   = worldNormal;
    output.ColorIndex    = ApplyHouseColorRemap(colorIdx, u_HouseColorId);
    output.AmbientOcc    = ambientOcc;
    output.MaterialFlag  = matFlags;

    // Subterranean clip plane: discard any voxel below the cell's ground elevation Z_cell
    output.ClipDistance0 = (u_IsSubterranean != 0u)
                               ? (worldPos4.z - u_SubterraneanClipZ)
                               : 1.0f;
    return output;
}

// ----------------------------------------------------------------------------
// 5. G-Buffer Output Structure (Matches 4 MRTs + Reversed-Z in SDL_GPURenderPass)
// ----------------------------------------------------------------------------
struct GBufferOutput
{
    float4 RT0_AlbedoSpec   : SV_Target0; // RGB = Resolved Albedo, A = Specular/Metallic
    float4 RT1_NormalMode   : SV_Target1; // RGB = Octahedral/World Normal, A = Shading Mode (2 = Voxel)
    float4 RT2_EmissiveMask : SV_Target2; // RGB = Emissive (Indices 240..254 or Tiberium), A = AO
    uint   RT3_WorldZLepton : SV_Target3; // R16_UINT explicit elevation Z_w in leptons
    float  FragDepth        : SV_Depth;   // Unified Reversed-Z isometric depth
};

GBufferOutput EncodeVoxelHitToGBuffer(
    uint   remappedColorIndex,
    float3 worldNormal,
    float3 worldLeptons,
    float  aoFactor)
{
    GBufferOutput outGBuf;
    float3 N = normalize(worldNormal);
    float3 L = normalize(-u_SunDirection);

    // Palette indices 240..254 are unlit self-illuminating glow colors
    // Ref: https://ppmforums.com/topic-63816/ra2yr-palette-chart/
    bool isSelfIllum = (remappedColorIndex >= 240u && remappedColorIndex <= 254u);

    float4 resolvedColor;
    float  specularIntensity = 0.35f;

    if (u_RenderVisualMode == 0u)
    {
        // Classic 1999 Mode: Use voxels.vpl Blinn-Phong lookup table (first 16 slices in TS)
        // Ref: https://modenc.renegadeprojects.com/VPL
        float ndotl = saturate(dot(N, L) * 0.5f + 0.5f);
        uint  vplSlice = isSelfIllum ? 15u : (uint)clamp(ndotl * 15.0f, 0.0f, 15.0f);
        uint  shadedPalIdx = g_VplLookupTable.Load(int3(remappedColorIndex, vplSlice, 0));
        resolvedColor = g_UnitPaletteLUT.Load(int3(shadedPalIdx, 0, 0));
        specularIntensity = 0.0f; // Specular already baked into voxels.vpl slice
    }
    else
    {
        // Modernized HD PBR Mode: Fetch unlit mid-tone albedo and derive metallic/specular from VPL slope
        uint midPalIdx  = g_VplLookupTable.Load(int3(remappedColorIndex, 8, 0));
        uint peakPalIdx = g_VplLookupTable.Load(int3(remappedColorIndex, 31, 0));
        resolvedColor   = g_UnitPaletteLUT.Load(int3(midPalIdx, 0, 0));
        float4 peakCol  = g_UnitPaletteLUT.Load(int3(peakPalIdx, 0, 0));
        specularIntensity = saturate(length(peakCol.rgb - resolvedColor.rgb) * 1.5f);
    }

    outGBuf.RT0_AlbedoSpec   = float4(resolvedColor.rgb * aoFactor, specularIntensity);
    outGBuf.RT1_NormalMode   = float4(N * 0.5f + 0.5f, 2.0f / 3.0f); // Mode 2 = 3D Voxel
    outGBuf.RT2_EmissiveMask = float4(isSelfIllum ? resolvedColor.rgb : float3(0.0f, 0.0f, 0.0f), aoFactor);
    outGBuf.RT3_WorldZLepton = (uint)max(0.0f, worldLeptons.z + 512.0f);
    outGBuf.FragDepth        = ComputeUnifiedReversedIsoDepth(worldLeptons, 0.0f, 0.0f);
    return outGBuf;
}

GBufferOutput PSMain_InstancedVoxel(VoxelPSInput input)
{
    float aoFactor = (float)input.AmbientOcc / 255.0f;
    return EncodeVoxelHitToGBuffer(input.ColorIndex, input.WorldNormal, input.WorldLeptons, aoFactor);
}

// ----------------------------------------------------------------------------
// 6. High-DPI 4K Zoom Alternative: OBB Backface Amanatides & Woo DDA Ray-Marcher
//    Water-tight at any zoom factor regardless of Voxel Bounds shrinkage (< 1.0).
//    Ref: https://modenc.renegadeprojects.com/Voxel_Bounds
// ----------------------------------------------------------------------------
bool RayMarchVoxelObbDDA(
    float3 rayOriginGrid,
    float3 rayDirGrid,
    out uint3 hitVoxel,
    out uint  hitColorIdx,
    out uint  hitNormalIdx,
    out float hitT)
{
    hitVoxel     = uint3(0u, 0u, 0u);
    hitColorIdx  = 0u;
    hitNormalIdx = 0u;
    hitT         = 0.0f;

    float3 gridDimF = float3(u_VxlGridDim);
    float3 safeDir  = select(abs(rayDirGrid) < 1e-5f,
                             select(rayDirGrid < 0.0f, float3(-1e-5f, -1e-5f, -1e-5f), float3(1e-5f, 1e-5f, 1e-5f)),
                             rayDirGrid);
    float3 invDir   = 1.0f / safeDir;
    float3 t0       = (float3(0.0f, 0.0f, 0.0f) - rayOriginGrid) * invDir;
    float3 t1       = (gridDimF - rayOriginGrid) * invDir;
    float3 tMin3    = min(t0, t1);
    float3 tMax3    = max(t0, t1);

    float tEnter = max(0.0f, max(tMin3.x, max(tMin3.y, tMin3.z)));
    float tExit  = min(tMax3.x, min(tMax3.y, tMax3.z));
    if (tEnter >= tExit)
    {
        return false;
    }

    float3 startPos = clamp(rayOriginGrid + safeDir * (tEnter + 1e-3f), 0.0f, max(gridDimF - 1e-3f, 0.0f));
    int3   mapPos   = int3(floor(startPos));
    int3   stepDir  = select(safeDir < 0.0f, int3(-1, -1, -1), int3(1, 1, 1));
    float3 stepSign = float3(stepDir);
    float3 deltaDist = abs(invDir);
    float3 sideDist  = (stepSign * (float3(mapPos) - startPos) + (stepSign * 0.5f) + 0.5f) * deltaDist;

    [loop]
    for (int step = 0; step < 128; ++step)
    {
        if (any(mapPos < int3(0, 0, 0)) || any(mapPos >= int3(u_VxlGridDim)))
        {
            break;
        }

        uint2 vxlSample = g_VxlVolumeTex.Load(int4(mapPos, 0));
        if (vxlSample.x != 0u)
        {
            hitVoxel     = uint3(mapPos);
            hitColorIdx  = vxlSample.x;
            hitNormalIdx = vxlSample.y;
            hitT         = tEnter;
            return true;
        }

        bool3 mask = sideDist.xyz <= min(sideDist.yzx, sideDist.zxy);
        tEnter     = dot(sideDist, float3(mask));
        sideDist  += float3(mask) * deltaDist;
        mapPos    += int3(mask) * stepDir;
    }
    return false;
}

struct VoxelObbVSInput
{
    float3 CubeVertexPos : POSITION; // Unit cube [0..1]^3 vertex (rasterize OBB backfaces)
};

struct VoxelObbPSInput
{
    float4 ClipPos      : SV_Position;
    float3 LocalGridPos : TEXCOORD0; // Interpolated OBB point in [0 .. u_VxlGridDim]
    float3 WorldLeptons : TEXCOORD1;
};

VoxelObbPSInput VSMain_VoxelObbDDA(VoxelObbVSInput input)
{
    VoxelObbPSInput output;
    float3 localGridPos = input.CubeVertexPos * float3(u_VxlGridDim);
    float4 worldPos4    = mul(u_LimbWorldMatrix, float4(localGridPos, 1.0f));

    output.ClipPos      = mul(u_OrthoViewProj, worldPos4);
    output.LocalGridPos = localGridPos;
    output.WorldLeptons = worldPos4.xyz;
    return output;
}

float ComputeVolumeVoxelNeighborhoodAO(int3 hitCoord)
{
    static const int3 kOffsets[6] =
    {
        int3( 1,  0,  0),
        int3(-1,  0,  0),
        int3( 0,  1,  0),
        int3( 0, -1,  0),
        int3( 0,  0,  1),
        int3( 0,  0, -1)
    };

    int3 gridLimit = int3(u_VxlGridDim);
    uint occludedCount = 0u;

    [unroll]
    for (uint i = 0u; i < 6u; ++i)
    {
        int3 nb = hitCoord + kOffsets[i];
        if (all(nb >= int3(0, 0, 0)) && all(nb < gridLimit))
        {
            if (g_VxlVolumeTex.Load(int4(nb, 0)).x != 0u)
            {
                ++occludedCount;
            }
        }
    }

    // At least 1 neighbor is empty along the incident ray; max 5 occupied -> [0.625 .. 1.0]
    return saturate(1.0f - (float)occludedCount * 0.075f);
}

GBufferOutput PSMain_VoxelObbDDA(VoxelObbPSInput input)
{
    // Derive orthographic view ray direction in world space (near z=1 -> far z=0 in Reversed-Z)
    float3 orthoAxisCross = cross(u_OrthoViewProj[0].xyz, u_OrthoViewProj[1].xyz);
    float  crossLenSq     = dot(orthoAxisCross, orthoAxisCross);
    float3 rayDirWorld    = (crossLenSq > 1e-12f)
                                ? (orthoAxisCross * rsqrt(crossLenSq))
                                : normalize(float3(-1.0f, -1.0f, -1.7320508f));

    if (dot(u_OrthoViewProj[2].xyz, rayDirWorld) > 0.0f)
    {
        rayDirWorld = -rayDirWorld;
    }

    // Transform world ray direction into Voxel Grid Space via M^-1 = transpose((M^-1)^T)
    float3x3 worldToGridLinear = transpose((float3x3)u_LimbInvTranspose);
    float3   rawRayDirGrid     = mul(worldToGridLinear, rayDirWorld);
    float    gridDirLenSq      = dot(rawRayDirGrid, rawRayDirGrid);
    float3   rayDirGrid        = (gridDirLenSq > 1e-12f)
                                     ? (rawRayDirGrid * rsqrt(gridDirLenSq))
                                     : float3(0.0f, 0.0f, -1.0f);

    // Pull ray origin back outside the OBB frontface along -rayDirGrid so backface fragments
    // march cleanly from the OBB entry slab to the OBB exit slab.
    float  pullbackDist  = length(float3(u_VxlGridDim)) + 4.0f;
    float3 rayOriginGrid = input.LocalGridPos - rayDirGrid * pullbackDist;

    uint3 hitVoxel;
    uint  hitColorIdx;
    uint  hitNormalIdx;
    float hitT;
    if (!RayMarchVoxelObbDDA(rayOriginGrid, rayDirGrid, hitVoxel, hitColorIdx, hitNormalIdx, hitT))
    {
        discard;
    }

    float3 hitGridPos      = clamp(rayOriginGrid + rayDirGrid * hitT, float3(0.0f, 0.0f, 0.0f), float3(u_VxlGridDim));
    float3 hitWorldLeptons = mul(u_LimbWorldMatrix, float4(hitGridPos, 1.0f)).xyz;

    // Per-voxel subterranean emergence clip (prevents 30-deg backface parallax clipping artifacts)
    if (u_IsSubterranean != 0u && hitWorldLeptons.z < u_SubterraneanClipZ)
    {
        discard;
    }

    uint   remappedColor = ApplyHouseColorRemap(hitColorIdx, u_HouseColorId);
    float3 localNormal   = FetchWestwoodVoxelNormal(hitNormalIdx, u_NormalsMode);
    float3 worldNormal   = normalize(mul((float3x3)u_LimbInvTranspose, localNormal));
    float  aoFactor      = ComputeVolumeVoxelNeighborhoodAO(int3(hitVoxel));

    return EncodeVoxelHitToGBuffer(remappedColor, worldNormal, hitWorldLeptons, aoFactor);
}

// ----------------------------------------------------------------------------
// 7. Clustered 2.5D Light Binning Compute Shader (16x16 Screen Tiles x 16 Z-Slices)
// ----------------------------------------------------------------------------
#define CLUSTER_BATCH_SIZE 64u
#define MAX_CLUSTER_LOCAL_LIGHTS 64u

groupshared ClusteredPointLight gs_LightBatch[CLUSTER_BATCH_SIZE];

bool DoesLightOverlapCluster25D(
    ClusteredPointLight light,
    float2              tileMinPx,
    float2              tileMaxPx,
    float               sliceZMin,
    float               sliceZMax)
{
    if (light.RadiusLeptons <= 0.0f || light.Intensity == 0.0f)
    {
        return false;
    }

    // Intersect light sphere's vertical span [Cz - R, Cz + R] with slice elevation [sliceZMin, sliceZMax]
    float zLo = max(sliceZMin, light.WorldLeptons.z - light.RadiusLeptons);
    float zHi = min(sliceZMax, light.WorldLeptons.z + light.RadiusLeptons);
    if (zLo >= zHi)
    {
        return false;
    }

    float dz     = clamp(light.WorldLeptons.z, zLo, zHi) - light.WorldLeptons.z;
    float rHoriz = sqrt(max(0.0f, light.RadiusLeptons * light.RadiusLeptons - dz * dz));
    float zMid   = 0.5f * (zLo + zHi);
    float zHalf  = 0.5f * (zHi - zLo);

    // Project slice-restricted sphere center and Cauchy-Schwarz bounds to screen pixels
    float4 clipMid = mul(u_OrthoViewProj, float4(light.WorldLeptons.x, light.WorldLeptons.y, zMid, 1.0f));
    float2 midPx   = float2(clipMid.x * 0.5f + 0.5f, -clipMid.y * 0.5f + 0.5f) * u_ViewportPixels;

    float extNdcX = rHoriz * length(u_OrthoViewProj[0].xy) + zHalf * abs(u_OrthoViewProj[0].z);
    float extNdcY = rHoriz * length(u_OrthoViewProj[1].xy) + zHalf * abs(u_OrthoViewProj[1].z);
    float2 extPx  = float2(extNdcX, extNdcY) * 0.5f * u_ViewportPixels;

    return all((midPx + extPx) >= tileMinPx) && all((midPx - extPx) <= tileMaxPx);
}

[numthreads(4, 4, 4)]
void CSMain_BuildLightClusters(
    uint3 dispatchThreadId : SV_DispatchThreadID,
    uint  groupIndex       : SV_GroupIndex)
{
    bool isValidCluster = all(dispatchThreadId < u_ClusterGridDim);

    float2 tileMinPx = float2(dispatchThreadId.xy) * 16.0f;
    float2 tileMaxPx = min(tileMinPx + 16.0f, u_ViewportPixels);

    // Match sliceK mapping in EvaluateClustered25DLighting:
    //   sliceK = clamp((uint)((worldZ + 208.0) / 104.0), 0, u_ClusterGridDim.z - 1)
    uint  maxSliceIdx = (u_ClusterGridDim.z > 0u) ? (u_ClusterGridDim.z - 1u) : 0u;
    float sliceZMin   = (dispatchThreadId.z == 0u)
                            ? -1.0e7f
                            : ((float)dispatchThreadId.z * 104.0f - 208.0f);
    float sliceZMax   = (dispatchThreadId.z >= maxSliceIdx)
                            ? 1.0e7f
                            : ((float)(dispatchThreadId.z + 1u) * 104.0f - 208.0f);

    uint maxPerCluster = min(u_MaxLightsPerCluster, MAX_CLUSTER_LOCAL_LIGHTS);
    uint matchedLightIndices[MAX_CLUSTER_LOCAL_LIGHTS];
    uint localCount = 0u;

    [loop]
    for (uint batchBase = 0u; batchBase < u_ActivePointLightCount; batchBase += CLUSTER_BATCH_SIZE)
    {
        uint loadIdx = batchBase + groupIndex;
        if (loadIdx < u_ActivePointLightCount)
        {
            gs_LightBatch[groupIndex] = g_PointLights[loadIdx];
        }
        else
        {
            ClusteredPointLight emptyLight = (ClusteredPointLight)0;
            gs_LightBatch[groupIndex] = emptyLight;
        }

        GroupMemoryBarrierWithGroupSync();

        if (isValidCluster && localCount < maxPerCluster)
        {
            uint batchCount = min(CLUSTER_BATCH_SIZE, u_ActivePointLightCount - batchBase);
            [loop]
            for (uint i = 0u; i < batchCount; ++i)
            {
                if (localCount < maxPerCluster &&
                    DoesLightOverlapCluster25D(gs_LightBatch[i], tileMinPx, tileMaxPx, sliceZMin, sliceZMax))
                {
                    matchedLightIndices[localCount] = batchBase + i;
                    ++localCount;
                }
            }
        }

        GroupMemoryBarrierWithGroupSync();
    }

    if (!isValidCluster)
    {
        return;
    }

    uint clusterIdx = dispatchThreadId.x
                    + dispatchThreadId.y * u_ClusterGridDim.x
                    + dispatchThreadId.z * (u_ClusterGridDim.x * u_ClusterGridDim.y);

    uint baseOffset = 0u;
    uint writeCount = 0u;

    if (localCount > 0u)
    {
        if ((u_ClusterBuildFlags & 1u) != 0u)
        {
            // Deterministic fixed-stride layout (zero atomic contention)
            baseOffset = clusterIdx * u_MaxLightsPerCluster;
        }
        else
        {
            // Compact global index pool via single per-cluster atomic add
            InterlockedAdd(g_RWClusterIndexCounter[0], localCount, baseOffset);
        }

        if (baseOffset < u_MaxTotalClusterIndices)
        {
            writeCount = min(localCount, u_MaxTotalClusterIndices - baseOffset);
            [loop]
            for (uint i = 0u; i < writeCount; ++i)
            {
                g_RWClusterLightIndices[baseOffset + i] = matchedLightIndices[i];
            }
        }
        else
        {
            baseOffset = 0u;
        }
    }

    g_RWClusterLightGrid[clusterIdx] = uint2(baseOffset, writeCount);
}

// ----------------------------------------------------------------------------
// 8. Clustered 2.5D Deferred Lighting Evaluation & AlphaImage Lightmap Pass
//    Evaluates Map [Lighting], Elevation Level boost, Negative Lights, and Tiberium Glow.
//    Ref: https://modenc.renegadeprojects.com/Lighting
//    Ref: https://modenc.renegadeprojects.com/LightIntensity
//    Ref: https://modenc.renegadeprojects.com/AlphaImage
// ----------------------------------------------------------------------------
float3 EvaluateClustered25DLighting(
    float2 screenPixel,
    float3 worldLeptons,
    float3 worldNormal,
    float3 baseAlbedo,
    float  specularMask,
    float  alphaImageSampleByte) // 0..255 from AlphaImage .SHP (#127 = neutral)
{
    // 1. Base Scenario [Lighting] + Cliff Elevation Step (104 leptons per level)
    float elevationLevels = max(0.0f, worldLeptons.z / 104.0f);
    float baseIntensity   = max(0.0f, u_MapAmbient + (elevationLevels * u_MapLevelStep) - u_MapGroundOffset);
    float3 totalLight     = baseIntensity * u_MapTintRGB;

    // 2. Directional Sun Diffuse & Cook-Torrance / Blinn-Phong Specular (in Modern HD Mode)
    if (u_RenderVisualMode != 0u)
    {
        float3 L     = normalize(-u_SunDirection);
        float3 V     = normalize(float3(-1.0f, -1.0f, 1.73205f)); // 30-deg isometric view ray
        float3 H     = normalize(L + V);
        float  ndotl = saturate(dot(worldNormal, L));
        float  ndoth = saturate(dot(worldNormal, H));
        float  spec  = pow(ndoth, 32.0f) * specularMask;
        totalLight  += (ndotl * 0.45f + spec) * u_MapTintRGB;
    }

    // 3. Clustered 2.5D Point Lights (Tiberium crystals, Ion Storm bolts, Stealth dark-lights)
    uint2 tileIJ   = uint2(screenPixel / 16.0f);
    uint  sliceK   = clamp((uint)((worldLeptons.z + 208.0f) / 104.0f), 0u, u_ClusterGridDim.z - 1u);
    uint  clusterIdx = tileIJ.x + tileIJ.y * u_ClusterGridDim.x + sliceK * (u_ClusterGridDim.x * u_ClusterGridDim.y);

    uint2 lightMeta = g_ClusterLightGrid[clusterIdx];
    uint  offset    = lightMeta.x;
    uint  count     = lightMeta.y;

    [loop]
    for (uint i = 0u; i < count; ++i)
    {
        ClusteredPointLight light = g_PointLights[g_ClusterLightIndices[offset + i]];
        float3 toLight = light.WorldLeptons - worldLeptons;
        float  dist    = length(toLight);
        if (dist < light.RadiusLeptons)
        {
            float atten = 1.0f - saturate(dist / light.RadiusLeptons);
            atten *= atten;
            float dirFactor = (u_RenderVisualMode != 0u)
                                  ? saturate(dot(worldNormal, toLight / max(dist, 1.0f)) * 0.5f + 0.5f)
                                  : 1.0f;
            // Supports both positive lights and negative LightIntensity (darkness/stealth generators)
            totalLight += light.ColorRGB * (light.Intensity * atten * dirFactor);
        }
    }

    // 4. Tiberian Sun AlphaImage Grayscale Lightmap Modulation
    //    #127 = neutral (0.0 delta), #128..#255 = additive brighten, #0..#126 = subtractive darken
    //    Ref: https://modenc.renegadeprojects.com/AlphaImage
    float alphaDelta = (alphaImageSampleByte - 127.0f) / 128.0f;
    totalLight = max(float3(0.0f, 0.0f, 0.0f), totalLight + alphaDelta);

    // 5. Optional RGB565 Quantization for Authentic 1999 Software Banding
    float3 litColor = baseAlbedo * totalLight;
    if (u_PaletteQuantize > 0.0f)
    {
        float3 quantized565 = floor(saturate(litColor) * float3(31.0f, 63.0f, 31.0f) + 0.5f) / float3(31.0f, 63.0f, 31.0f);
        litColor = lerp(litColor, quantized565, u_PaletteQuantize);
    }

    return litColor;
}

// ----------------------------------------------------------------------------
// 9. Fullscreen Deferred Lighting Resolve Pass (4 G-Buffer MRTs + AlphaImage)
// ----------------------------------------------------------------------------
struct DeferredResolvePSInput
{
    float4 ClipPos  : SV_Position;
    float2 TexCoord : TEXCOORD0;
};

DeferredResolvePSInput VSMain_DeferredLightingResolve(uint vertexId : SV_VertexID)
{
    DeferredResolvePSInput output;
    output.TexCoord = float2((vertexId << 1u) & 2u, vertexId & 2u);
    output.ClipPos  = float4(output.TexCoord * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f), 0.0f, 1.0f);
    return output;
}

float3 ReconstructWorldLeptonsFromGBuffer(float2 screenPixel, float worldZLeptons)
{
    // Exact 2x2 Cramer's rule inversion of u_OrthoViewProj XY rows at known elevation Z_w
    float2 safeViewport = max(u_ViewportPixels, float2(1.0f, 1.0f));
    float2 ndcXY = float2(
         (screenPixel.x / safeViewport.x) * 2.0f - 1.0f,
        1.0f - (screenPixel.y / safeViewport.y) * 2.0f);

    float m00 = u_OrthoViewProj[0][0];
    float m01 = u_OrthoViewProj[0][1];
    float m10 = u_OrthoViewProj[1][0];
    float m11 = u_OrthoViewProj[1][1];
    float det = m00 * m11 - m01 * m10;

    if (abs(det) > 1e-12f)
    {
        float rhsX = ndcXY.x - u_OrthoViewProj[0][2] * worldZLeptons - u_OrthoViewProj[0][3];
        float rhsY = ndcXY.y - u_OrthoViewProj[1][2] * worldZLeptons - u_OrthoViewProj[1][3];
        float invDet = 1.0f / det;
        float worldX = ( m11 * rhsX - m01 * rhsY) * invDet;
        float worldY = (-m10 * rhsX + m00 * rhsY) * invDet;
        return float3(worldX, worldY, worldZLeptons);
    }

    // Fallback canonical Tiberian Sun 2:1 dimetric mapping (48x24 px = 256x256 leptons, 12 px = 104 leptons)
    float isoPxX = screenPixel.x;
    float isoPxY = screenPixel.y + worldZLeptons * (12.0f / 104.0f);
    float worldX = u_CameraWorldOrigin.x + (isoPxX / 24.0f + isoPxY / 12.0f) * 128.0f;
    float worldY = u_CameraWorldOrigin.y + (isoPxY / 12.0f - isoPxX / 24.0f) * 128.0f;
    return float3(worldX, worldY, worldZLeptons);
}

float4 PSMain_DeferredLightingResolve(DeferredResolvePSInput input) : SV_Target0
{
    int3   loadCoord   = int3(int2(input.ClipPos.xy), 0);
    float2 screenPixel = input.ClipPos.xy;

    float4 rt0AlbedoSpec   = g_GBufferRT0_AlbedoSpec.Load(loadCoord);
    float4 rt1NormalMode   = g_GBufferRT1_NormalMode.Load(loadCoord);
    float4 rt2EmissiveMask = g_GBufferRT2_EmissiveMask.Load(loadCoord);
    uint   rt3BiasedWorldZ = g_GBufferRT3_WorldZLepton.Load(loadCoord);
    float  alphaImageByte  = g_AlphaImageLightmap.Load(loadCoord) * 255.0f;

    // Empty / shroud background pixel (no G-Buffer geometry written)
    if (rt1NormalMode.a <= 0.001f)
    {
        return float4(rt2EmissiveMask.rgb, 0.0f);
    }

    float3 rawNormal   = rt1NormalMode.xyz * 2.0f - 1.0f;
    float  normalLenSq = dot(rawNormal, rawNormal);
    float3 worldNormal = (normalLenSq > 1e-6f)
                             ? (rawNormal * rsqrt(normalLenSq))
                             : float3(0.0f, 0.0f, 1.0f);

    float  worldZLeptons = (float)rt3BiasedWorldZ - 512.0f;
    float3 worldLeptons  = ReconstructWorldLeptonsFromGBuffer(screenPixel, worldZLeptons);

    float3 litColor = EvaluateClustered25DLighting(
        screenPixel,
        worldLeptons,
        worldNormal,
        rt0AlbedoSpec.rgb,
        rt0AlbedoSpec.a,
        alphaImageByte);

    // Compose unlit self-illuminating glow (palette 240..254) and Tiberium/plasma emissive radiance
    float3 emissiveRGB = rt2EmissiveMask.rgb;
    float3 resolvedRGB = (u_RenderVisualMode == 0u)
                             ? max(litColor, emissiveRGB)
                             : (litColor + emissiveRGB);

    return float4(resolvedRGB, 1.0f);
}
