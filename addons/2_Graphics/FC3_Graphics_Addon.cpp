// ============================================================================
// Far Cry 3 - Graphics & Performance Control (ReShade Add-on v1.4)
// Target: FC3_d3d11.dll (DX11 v1.06), ReShade 5.9+.
// Live memory control: CRenderConfig (+0x02829F38), CRenderPipeline (+0x02829D30),
// CRenderWorldSettings (+0x02829CA4), CRenderWorldEnvState (+0x0284A0E8/F4),
// FXAA, Alpha-to-Coverage, Ambient Occlusion (SSAO/HBAO/HDAO + Live Tuning),
// Cascaded Shadow Maps & Anti-Flicker LOD, World LOD Scaling, CPU Affinity,
// and Live 32-bit Engine Memory Monitor (VAS / Physical RAM / Commit / VRAM).
// Config: bin\GraphicsMod.ini, bin\GraphicsPresets.ini.
// ============================================================================

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>
#include <psapi.h>
#include <dxgi1_4.h>

#define ImTextureID ImU64
#include <imgui.h>
#include <reshade.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

extern "C" {
__declspec(dllexport) const char *NAME = "FC3 Weather Mod: Graphics & Performance";
__declspec(dllexport) const char *DESCRIPTION =
    "Live FXAA, Alpha-to-Coverage, Ambient Occlusion (SSAO/HBAO/HDAO), Cascaded Shadows, LOD scaling, and CPU Affinity for Far Cry 3.";
}

// ============================================================================
// Verified FC3_d3d11.dll (v1.06, ImageBase 0x10000000) RVAs & Offsets
// ============================================================================
static constexpr uintptr_t kRvaRenderConfigPtr       = 0x02829F38; // CRenderConfig* singleton (size 0x810)
static constexpr uintptr_t kRvaRenderPipelinePtr     = 0x02829D30; // CRenderPipeline* singleton ([rp+0x10]=renderer CRenderConfig*, [rp+0x14]=dirty, [rp+0x18]=CWorldRenderer*)
static constexpr uintptr_t kRvaRenderWorldPtr        = 0x02829CA4; // CRenderWorld* singleton ([rw+0x1E0]=CRenderWorldSettings*)
static constexpr uintptr_t kRvaRenderEnvPoolMgr      = 0x0284A0E8; // Active world env handle pool manager ([mgr+0x0C]=handle array header)
static constexpr uintptr_t kRvaRenderEnvStatePool    = 0x0284A0F4; // CRenderWorldEnvState* pointer table (*[pool] = array indexed by handle)
static constexpr uintptr_t kRvaRenderPipelineInit    = 0x015D0785; // test eax,eax; jz +10; push eax; call CRenderPipeline::ctor; mov [g_pRenderPipeline],eax
static constexpr uintptr_t kRvaRendererOnCfgChanged  = 0x015CDFB0; // CRenderer::OnRenderConfigChanged (mov byte [ecx+0x14], 1; ret)
static constexpr uintptr_t kRvaFxaaCheckSite         = 0x015C1987; // cmp dword [edi+0x390], 0; seta al
static constexpr uintptr_t kRvaShadowSizeSite        = 0x01570989; // mov eax, [edx+0x6b4]; lea eax, [eax+eax*2]
static constexpr uintptr_t kRvaObjDitherGetter       = 0x01547B30; // Object dithering getter signature site
static constexpr uintptr_t kRvaAoSyncSite            = 0x015BFE93; // mov eax,[ebx+0x10]; cmp dword [eax+0x38c],0; jz +8; mov ecx,[eax+0x794]
static constexpr uintptr_t kRvaHbaoParamSite         = 0x0158798A; // cmp dword [esi+0x2a8],3; movss xmm1,[eax+0xbc]
static constexpr uintptr_t kRvaA2cCheckSite          = 0x01534F2E; // cmp dword [eax+0x788], 1 (live per-frame AlphaToCoverage check)

// Direct per-frame global toggles
static constexpr uintptr_t kRvaGfxDisableDof         = 0x02829F10; // uint32_t (0 = Normal, 1 = Force DOF Off)
static constexpr uintptr_t kRvaGfxDisableMotionBlur  = 0x02829F14; // uint32_t (0 = Normal, 1 = Force Motion Blur Off)
static constexpr uintptr_t kRvaGfxDisableWaterRefl   = 0x02829F1C; // uint32_t (0 = Normal, 1 = Force Water Reflections Off)
static constexpr uintptr_t kRvaGfxEnableSsao         = 0x021878AC; // uint32_t (1 = Enabled, 0 = Force SSAO Off)
static constexpr uintptr_t kRvaGfxDisableObjDither   = 0x0284B9F0; // uint32_t (0 = Dithering On, 1 = Off)
static constexpr uintptr_t kRvaGfxDisableClsDither   = 0x0284B9D4; // uint32_t (0 = Dithering On, 1 = Off)
static constexpr uintptr_t kRvaGfxForceLastLodCsm    = 0x0284B394; // uint32_t gfx_ForceLastLODonLastCascade (0 = Off, 1 = Solid LOD on CSM2)
static constexpr uintptr_t kRvaGfxHighEndBlurShadow  = 0x0284A250; // uint32_t gfx_HighEndBlurShadow (0 = Off, 1 = On)
static constexpr uintptr_t kRvaGfxD3D11MtActive      = 0x0282A2C5; // uint8_t  g_bUseD3D11MultithreadedRendering (synced per frame from CRenderConfig+0x20)

// CRenderConfig top-level display/threading flags
static constexpr uintptr_t kOffD3D11MtRendering      = 0x0020; // uint32_t D3D11MultithreadedRendering (0=Off, 1=On; live per-frame)

// Native "-skipintro" command-line check sites in FC3_d3d11.dll (DX11 v1.06)
static constexpr uintptr_t kRvaSkipIntroSite1        = 0x00EE6633; // 85 C0 75 25       (test eax,eax; jne +0x25 -> jmp)
static constexpr uintptr_t kRvaSkipIntroSite2        = 0x00F692EC; // 85 C0 0F 95 C0    (test eax,eax; setne al  -> mov al,1; nop)
static constexpr uintptr_t kRvaSkipIntroSite3        = 0x00FA61DE; // 85 C0 74 14       (test eax,eax; je +0x14  -> nop; nop)
static constexpr uintptr_t kRvaSkipIntroSite4        = 0x01A645CF; // 85 C0 74 25       (test eax,eax; je +0x25  -> nop; nop)

// CRenderConfig -> CRenderPostFxConfig (+0x354)
static constexpr uintptr_t kOffPostFxLevel           = 0x0368; // uint32_t PostFXLevel (1=Low, 2=Med/High/VeryHigh/Ultra)
static constexpr uintptr_t kOffGameDof               = 0x0370; // uint32_t GameDepthOfField
static constexpr uintptr_t kOffCinDof                = 0x0374; // uint32_t CinematicDepthOfField
static constexpr uintptr_t kOffMotionBlur            = 0x037C; // uint32_t MotionBlur
static constexpr uintptr_t kOffDepthDownsample       = 0x0384; // uint32_t DepthDownsample (1=Low/Med half-res, 0=High/VeryHigh full-res)
static constexpr uintptr_t kOffSsao                  = 0x038C; // uint32_t SSAO
static constexpr uintptr_t kOffFxaaLevel             = 0x0390; // uint32_t FXAALevel (0=Off, 1=Standard, 2=High)
static constexpr uintptr_t kOffSsaoMaxDist           = 0x0394; // float    SSAOMaxDistance

// CRenderConfig -> CRenderTerrainConfig (+0x4EC)
static constexpr uintptr_t kOffTerrainLodScale       = 0x0500; // float    TerrainLodScale
static constexpr uintptr_t kOffTerrainDetailDist     = 0x0504; // float    TerrainDetailViewDistance

// CRenderConfig -> CRenderGeometryConfig (+0x528)
static constexpr uintptr_t kOffRealTreesLodScale     = 0x0558; // float    RealTreesLodScale
static constexpr uintptr_t kOffClustersLodScale      = 0x0570; // float    ClustersLodScale
static constexpr uintptr_t kOffLodScale              = 0x0578; // float    LodScale
static constexpr uintptr_t kOffKillLodScale          = 0x057C; // float    KillLodScale
static constexpr uintptr_t kOffTreeMinSizeShadow     = 0x05A4; // float    RealTreeMinSizeShadowScale
static constexpr uintptr_t kOffTreeLeafShadowDist    = 0x05A8; // float    RealTreeLeafShadowDistance
static constexpr uintptr_t kOffClusterMinSizeShadow  = 0x05B0; // float    ClusterObjectMinSizeShadowScale
static constexpr uintptr_t kOffSceneMinSizeShadow    = 0x05BC; // float    SceneObjectMinSizeShadowScale

// CRenderConfig -> CRenderShadowConfig (+0x678)
static constexpr uintptr_t kOffSunShadowFadeRange    = 0x0698; // float    SunShadowFadeRange
static constexpr uintptr_t kOffSunShadowRange0       = 0x069C; // float    SunShadowRange0 (Near CSM0)
static constexpr uintptr_t kOffSunShadowRange1       = 0x06A0; // float    SunShadowRange1 (Mid CSM1)
static constexpr uintptr_t kOffSunShadowRange2       = 0x06A4; // float    SunShadowRange2 (Far CSM2)
static constexpr uintptr_t kOffDisableShadowNight    = 0x06AC; // uint32_t DisableShadowNightRange (1 = always use CSM ranges)
static constexpr uintptr_t kOffCascadedShadowSize    = 0x06B4; // uint32_t CascadedShadowMapSize (1024..4096)
static constexpr uintptr_t kOffSoftShadows           = 0x06BC; // uint32_t SoftShadows (PCF filtering)
static constexpr uintptr_t kOffForceLeafSingleSlice  = 0x06D4; // uint32_t ForceLeafSingleSlice
static constexpr uintptr_t kOffDepthBiasCsm0         = 0x06D8; // float    DepthBiasCSM0
static constexpr uintptr_t kOffDepthBiasCsm0Pcss     = 0x06DC; // float    DepthBiasCSM0_PCSS
static constexpr uintptr_t kOffSlopeBiasCsm0         = 0x06E0; // float    SlopeScaleDepthBiasCSM0
static constexpr uintptr_t kOffDepthBiasCsm1         = 0x06E4; // float    DepthBiasCSM1
static constexpr uintptr_t kOffDepthBiasCsm1Pcss     = 0x06E8; // float    DepthBiasCSM1_PCSS
static constexpr uintptr_t kOffSlopeBiasCsm1         = 0x06EC; // float    SlopeScaleDepthBiasCSM1
static constexpr uintptr_t kOffDepthBiasCsm2         = 0x06F0; // float    DepthBiasCSM2
static constexpr uintptr_t kOffDepthBiasCsm2Pcss     = 0x06F4; // float    DepthBiasCSM2_PCSS
static constexpr uintptr_t kOffSlopeBiasCsm2         = 0x06F8; // float    SlopeScaleDepthBiasCSM2
static constexpr uintptr_t kOffEnablePcss            = 0x0708; // uint32_t EnablePCSS
static constexpr uintptr_t kOffLongRangeShadowBlend  = 0x0718; // float    LongRangeShadowBlendScale

// CRenderConfig top-level
static constexpr uintptr_t kOffMsaaLevel             = 0x0784; // uint32_t MSAALevel (0, 2, 4, 8 - read-only status)
static constexpr uintptr_t kOffAlphaToCoverage       = 0x0788; // uint32_t AlphaToCoverage (0=Off, 1=Standard, 2=Enhanced)
static constexpr uintptr_t kOffSdsm                  = 0x078C; // uint32_t SDSM (Sample Distribution Shadow Maps)
static constexpr uintptr_t kOffSsaoLevel             = 0x0794; // uint32_t SSAOLevel (0=Off, 1=SSAO, 2=HBAO PS, 3=HBAO CS, 4=HDAO PS, 5=HDAO CS, 6=HDAO CS Blur)

// CRenderWorldSettings ([g_pRenderWorld + 0x1E0], loaded from worldsettings.obj)
static constexpr uintptr_t kWsOffSsaoAttenDist       = 0x0034; // float SSAO.AttenuationDistance
static constexpr uintptr_t kWsOffSsaoStrength        = 0x0038; // float SSAO.Strength
static constexpr uintptr_t kWsOffHbaoRadius          = 0x003C; // float HBAO.Radius (shared by HBAO & HDAO)
static constexpr uintptr_t kWsOffHbaoMaxPixelRadius  = 0x0040; // float HBAO.MaxPixelRadius
static constexpr uintptr_t kWsOffHbaoAngleBias       = 0x0044; // float HBAO.AngleBias (degrees)
static constexpr uintptr_t kWsOffHbaoStrength        = 0x0048; // float HBAO.Strength

// CRenderWorldEnvState (live per-frame copy read by SetupSSAOParams / SetupHBAO_HDAOParams)
static constexpr uintptr_t kEnvOffSsaoAttenDist      = 0x00AC; // float SSAO.AttenuationDistance
static constexpr uintptr_t kEnvOffSsaoStrength       = 0x00B0; // float SSAO.Strength
static constexpr uintptr_t kEnvOffHbaoRadius         = 0x00B8; // float HBAO.Radius
static constexpr uintptr_t kEnvOffHbaoMaxPixelRadius = 0x00BC; // float HBAO.MaxPixelRadius
static constexpr uintptr_t kEnvOffHbaoAngleBias      = 0x00C0; // float HBAO.AngleBias (degrees)
static constexpr uintptr_t kEnvOffHbaoStrength       = 0x00C4; // float HBAO.Strength

// CRenderConfig listener list (+0x798: CRenderer registers a 20-byte CFunctor here)
static constexpr uintptr_t kOffListenerArrayPtr      = 0x079C; // CFunctor*
static constexpr uintptr_t kOffListenerArrayCount    = 0x07A0; // uint32_t

// ============================================================================
// Configuration & Presets
// ============================================================================
struct GraphicsConfig
{
    // Section 1: Anti-Aliasing & Post-FX
    bool  enablePostFx        = false;
    int   fxaaLevel           = 2;       // 0 = Off, 1 = Standard, 2 = High
    int   alphaToCoverageMode = -1;      // -1 = Keep In-Game, 0 = Off, 1 = Standard, 2 = Enhanced
    bool  disableGameDof      = true;
    bool  disableCinDof       = false;
    bool  disableMotionBlur   = true;
    bool  waterReflections    = true;

    // Section 2: Ambient Occlusion (SSAO / HBAO / HDAO)
    bool  enableAo            = false;
    int   aoMethod            = 3;       // 0=Off, 1=SSAO, 2=HBAO PS, 3=HBAO CS, 4=HDAO PS, 5=HDAO CS, 6=HDAO CS Blur
    float aoMaxDistance       = 100.0f;  // Max AO distance in meters (20..200)
    float hbaoRadius          = 6.00f;   // World radius (Vanilla 10.75, Clean 6.0, Subtle 4.5)
    float hbaoMaxPixelRadius  = 64.0f;   // Screen clamp in pixels (Vanilla 48, Clean 64)
    float hbaoAngleBias       = 2.75f;   // Horizon angle bias in degrees (Vanilla 3.0, Clean 2.75)
    float hbaoStrength        = 2.75f;   // Intensity scale (Vanilla 3.5, Clean 2.75, Subtle 2.0)
    float ssaoAttenDist       = 7.00f;   // SSAO attenuation distance (Vanilla 7.0)
    float ssaoStrength        = 8.00f;   // SSAO strength (Vanilla 8.0)

    // Section 3: Shadows & Anti-Flicker Quality
    bool  enableShadows          = false;
    int   shadowMapSize          = 3072;    // 1024, 1364, 2048, 3072, 4096
    float shadowRange0           = 12.0f;   // Near cascade (CSM0) in meters
    float shadowRange1           = 45.0f;   // Mid cascade  (CSM1) in meters
    float shadowRange2           = 150.0f;  // Far cascade  (CSM2) in meters
    float shadowFadeRange        = 40.0f;   // Fade range at CSM2 boundary
    bool  softShadows            = true;    // PCF soft shadow filtering
    bool  enablePcss             = false;   // PCSS soft shadows (off reduces foliage shimmer)
    bool  enableSdsm             = false;   // Sample Distribution Shadow Maps
    bool  highEndBlurShadow      = false;   // gfx_HighEndBlurShadow
    bool  forceLastLodFarCascade = true;    // gfx_ForceLastLODonLastCascade (solid tree LOD on CSM2)
    bool  forceLeafSingleSlice   = false;   // ForceLeafSingleSlice
    float treeLeafShadowDist     = 40.0f;   // RealTreeLeafShadowDistance in meters (0..300)
    float treeMinSizeShadow      = 1.50f;   // RealTreeMinSizeShadowScale (higher culls tiny twigs)
    float clusterMinSizeShadow   = 1.50f;   // ClusterObjectMinSizeShadowScale
    float sceneMinSizeShadow     = 1.00f;   // SceneObjectMinSizeShadowScale
    float depthBiasCsm0          = 0.0005f;
    float depthBiasCsm1          = 0.0005f;
    float depthBiasCsm2          = 0.0012f;
    float slopeBiasCsm0          = 4.0f;
    float slopeBiasCsm1          = 4.0f;
    float slopeBiasCsm2          = 5.0f;
    float longRangeShadowBlend   = 1.00f;

    // Section 3: LOD & Draw Distance
    bool  enableLod           = false;
    float lodScale            = 0.30f;   // Lower = further detail (Vanilla 1.0, Mod 0.30)
    float killLodScale        = 0.50f;   // Lower = later pop-in   (Vanilla 1.0, Mod 0.50)
    float realTreesLodScale   = 0.30f;   // Lower = better trees   (Vanilla 1.0, Mod 0.30)
    float clustersLodScale    = 0.30f;   // Lower = denser foliage (Vanilla 1.0, Mod 0.30)
    float terrainLodScale     = 0.35f;   // Lower = sharper terrain(Vanilla 1.0, Mod 0.35)
    float terrainDetailDist   = 1024.0f; // Meters                 (Vanilla 256, Mod 1024)
    bool  disableObjDither    = false;
    bool  disableClsDither    = false;

    // Section 4: CPU Affinity, Stability & Startup
    int      affinityMode     = 0;       // 0=Default, 1=PhysOnly, 2=PhysNoCore0, 3=4PhysNoCore0, 4=6PhysNoCore0, 5=Even, 6=Odd, 7=Custom, 8=4Phys
    uint32_t customMask       = 0xFFFFFFFFu;
    int      processPriority  = 0;       // 0=Normal, 1=AboveNormal, 2=High
    int      mtRenderingMode  = -1;      // -1=Keep GamerProfile.xml, 0=Off (Single-Threaded DX11), 1=On (Deferred Contexts)
    bool     skipIntro        = false;   // Native -skipintro startup video bypass

    // Section 5: Engine Memory Monitor (32-bit VAS / RAM / VRAM)
    bool     showMemHud       = false;   // Compact on-screen HUD inside ReShade OSD
    bool     showVramInHud    = true;    // Include DX11 process VRAM line in compact OSD
};

static constexpr int kShadowResValues[5] = { 1024, 1364, 2048, 3072, 4096 };
static constexpr int kNumShadowRes = 5;

static int snap_shadow_res(int v)
{
    int best = kShadowResValues[2];
    int bestDiff = 1000000;
    for (int i = 0; i < kNumShadowRes; ++i)
    {
        int d = abs(v - kShadowResValues[i]);
        if (d < bestDiff)
        {
            bestDiff = d;
            best = kShadowResValues[i];
        }
    }
    return best;
}

static int shadow_res_to_index(int v)
{
    int snapped = snap_shadow_res(v);
    for (int i = 0; i < kNumShadowRes; ++i)
    {
        if (kShadowResValues[i] == snapped) return i;
    }
    return 2;
}

struct BuiltinAoPreset
{
    const char *name;
    int   aoMethod;
    float aoMaxDistance;
    float hbaoRadius;
    float hbaoMaxPixelRadius;
    float hbaoAngleBias;
    float hbaoStrength;
    float ssaoAttenDist;
    float ssaoStrength;
};

static const BuiltinAoPreset kAoPresets[5] = {
    { "Off (No AO)",          0, 100.0f,  6.00f, 64.0f, 2.75f, 2.75f, 7.00f, 8.00f },
    { "HBAO Clean",           3, 100.0f,  6.00f, 64.0f, 2.75f, 2.75f, 7.00f, 8.00f },
    { "HBAO Subtle",          3, 100.0f,  4.50f, 64.0f, 2.75f, 2.00f, 7.00f, 8.00f },
    { "HDAO Clean (CS Blur)", 6, 100.0f,  5.00f, 48.0f, 3.00f, 2.25f, 7.00f, 8.00f },
    { "Vanilla HBAO",         3, 100.0f, 10.75f, 48.0f, 3.00f, 3.50f, 7.00f, 8.00f },
};

struct BuiltinShadowPreset
{
    const char *name;
    int   mapSize;
    float r0, r1, r2, fade;
    bool  softShadows;
    bool  pcss;
    bool  sdsm;
    bool  highEndBlur;
    bool  forceLastLod;
    bool  leafSingleSlice;
    float leafShadowDist;
    float treeMinSize;
    float clusterMinSize;
    float sceneMinSize;
    float db0, db1, db2;
    float sb0, sb1, sb2;
    float longRangeBlend;
};

static const BuiltinShadowPreset kShadowPresets[3] = {
    { "Balanced Anti-Flicker (3072)", 3072, 12.0f, 45.0f, 150.0f, 40.0f, true, false, false, false, true,  false,  40.0f, 1.50f, 1.50f, 1.00f, 0.0005f, 0.0005f, 0.0012f, 4.0f, 4.0f, 5.0f, 1.00f },
    { "Ultra Sharp (4096)",           4096, 15.0f, 55.0f, 180.0f, 45.0f, true, false, false, false, true,  false,  45.0f, 1.50f, 1.50f, 1.00f, 0.0005f, 0.0005f, 0.0012f, 4.0f, 4.0f, 5.0f, 1.00f },
    { "Vanilla Ultra (2048)",         2048, 10.0f, 35.0f, 150.0f, 40.0f, true, true,  false, false, false, false, 300.0f, 1.00f, 1.00f, 1.00f, 0.0005f, 0.0005f, 0.0005f, 4.0f, 4.0f, 4.0f, 1.00f },
};

struct BuiltinLodPreset
{
    const char *name;
    bool  enableLod;
    float lodScale;
    float killLodScale;
    float realTreesLodScale;
    float clustersLodScale;
    float terrainLodScale;
    float terrainDetailDist;
    bool  disableObjDither;
    bool  disableClsDither;
};

static const BuiltinLodPreset kBuiltinPresets[] = {
    { "Vanilla FC3 (Default)",     true, 1.00f, 1.00f, 1.00f, 1.00f, 1.00f,  256.0f, false, false },
    { "Mod Default (Extended LOD)",true, 0.30f, 0.50f, 0.30f, 0.30f, 0.35f, 1024.0f, false, false },
};
static constexpr int kNumBuiltinPresets = static_cast<int>(sizeof(kBuiltinPresets) / sizeof(kBuiltinPresets[0]));

struct CustomPreset
{
    std::string    name;
    GraphicsConfig cfg;
};

struct OrigPostFxSnapshot
{
    bool     valid            = false;
    uint32_t postFxLevel      = 1;
    uint32_t depthDownsample  = 1;
    uint32_t fxaaLevel        = 0;
    uint32_t alphaToCoverage  = 0;
    uint32_t gameDof          = 0;
    uint32_t cinDof           = 1;
    uint32_t motionBlur       = 0;
    uint32_t gDisableDof      = 0;
    uint32_t gDisableMBlur    = 0;
    uint32_t gDisableWater    = 0;
};

struct OrigAoSnapshot
{
    bool     rcValid          = false;
    uint32_t ssao             = 1;
    uint32_t ssaoLevel        = 1;
    float    ssaoMaxDist      = 100.0f;
    uint32_t gEnableSsao      = 1;

    bool     envValid         = false;
    float    ssaoAttenDist    = 7.0f;
    float    ssaoStrength     = 8.0f;
    float    hbaoRadius       = 10.75f;
    float    hbaoMaxPx        = 48.0f;
    float    hbaoAngleBias    = 3.0f;
    float    hbaoStrength     = 3.5f;
};

struct OrigLodSnapshot
{
    bool     valid            = false;
    float    lodScale         = 1.0f;
    float    killLodScale     = 1.0f;
    float    realTreesLod     = 1.0f;
    float    clustersLod      = 1.0f;
    float    terrainLod       = 1.0f;
    float    terrainDist      = 256.0f;
    uint32_t disableObjDither = 0;
    uint32_t disableClsDither = 0;
};

struct OrigShadowSnapshot
{
    bool     valid                = false;
    uint32_t shadowMapSize        = 2048;
    float    range0               = 10.0f;
    float    range1               = 35.0f;
    float    range2               = 150.0f;
    float    fadeRange            = 40.0f;
    uint32_t disableShadowNight   = 1;
    uint32_t softShadows          = 1;
    uint32_t enablePcss           = 1;
    uint32_t sdsm                 = 0;
    uint32_t forceLeafSingleSlice = 0;
    float    treeLeafShadowDist   = 1000.0f;
    float    treeMinSizeShadow    = 1.0f;
    float    clusterMinSizeShadow = 1.0f;
    float    sceneMinSizeShadow   = 1.0f;
    float    depthBiasCsm0        = 0.0005f;
    float    depthBiasCsm0Pcss    = 0.0005f;
    float    slopeBiasCsm0        = 4.0f;
    float    depthBiasCsm1        = 0.0005f;
    float    depthBiasCsm1Pcss    = 0.0005f;
    float    slopeBiasCsm1        = 4.0f;
    float    depthBiasCsm2        = 0.0005f;
    float    depthBiasCsm2Pcss    = 0.0005f;
    float    slopeBiasCsm2        = 4.0f;
    float    longRangeShadowBlend = 1.0f;
    uint32_t gForceLastLodCsm     = 0;
    uint32_t gHighEndBlurShadow   = 0;
};

struct CpuCoreInfo
{
    uint32_t mask            = 0;
    int      primaryThread   = 0;
    uint8_t  efficiencyClass = 0;
    bool     hasSmt          = false;
};

// ============================================================================
// Runtime State
// ============================================================================
static GraphicsConfig     g_cfg;
static OrigPostFxSnapshot g_origPostFx;
static OrigAoSnapshot     g_origAo;
static OrigShadowSnapshot g_origShadow;
static OrigLodSnapshot    g_origLod;

static bool      g_initialized       = false;
static bool      g_dllCheckAttempted = false;
static bool      g_dllVerified       = false;
static HMODULE   g_fc3Mod            = nullptr;
static uintptr_t g_fc3Base           = 0;

static bool      g_postFxWasEnabled  = false;
static bool      g_aoWasEnabled      = false;
static bool      g_shadowsWasEnabled = false;
static bool      g_lodWasEnabled     = false;
static bool      g_origMtValid       = false;
static uint32_t  g_origMtRendering   = 0;
static bool      g_mtWasOverridden   = false;

// Live readouts for UI display (read from CRenderPipeline's live CRenderConfig copy)
static uint32_t  g_liveFxaaLevel     = 0;
static uint32_t  g_livePostFxTier    = 1;
static uint32_t  g_liveMsaaLevel     = 0;
static uint32_t  g_liveA2cLevel      = 0;
static uint32_t  g_liveAoEffective   = 0;
static bool      g_liveWorldEnvFound = false;
static bool      g_liveFxaaGpuActive = false;
static bool      g_livePipelineFound = false;
static bool      g_liveMtActive      = false;
static uint32_t  g_liveShadowSize    = 2048;
static float     g_liveShadowRange2  = 150.0f;
static float     g_liveLodScale      = 1.0f;
static float     g_liveKillLodScale  = 1.0f;

// CPU topology & Win32 process state
static std::vector<CpuCoreInfo> g_physCores;
static uint32_t g_sysAffinityMask    = 0;
static uint32_t g_origAffinityMask   = 0;
static DWORD    g_origPriorityClass  = NORMAL_PRIORITY_CLASS;
static int      g_logicalThreadCount = 0;
static int      g_physCoreCount      = 0;
static int      g_pCoreCount         = 0;
static bool     g_isHybridCpu        = false;
static bool     g_laaActive          = false;
static bool     g_affinityCaptured   = false;

// Paths & UI state
static std::string               g_iniPath;
static std::string               g_presetsPath;
static std::vector<CustomPreset> g_customPresets;
static int                       g_selectedPreset = -1;
static char                      g_newPresetName[64] = "";
static bool                      g_autoApply = true;
static char                      g_statusMsg[192] = "Ready";

// ============================================================================
// Engine Memory Monitor State (32-bit VAS / Physical RAM / Private Commit / VRAM)
// ============================================================================
struct EngineMemStats
{
    bool     valid            = false;
    float    vasTotalMB       = 2048.0f;
    float    vasUsedMB        = 0.0f;
    float    vasFreeMB        = 0.0f;
    float    vasPeakMB        = 0.0f;
    float    vasPct           = 0.0f;

    bool     procValid        = false;
    float    workingSetMB     = 0.0f;
    float    workingPeakMB    = 0.0f;
    float    osWorkingPeakMB  = 0.0f;
    float    privateCommitMB  = 0.0f;
    float    privatePeakMB    = 0.0f;

    bool     fragValid        = false;
    float    largestFreeMB    = 0.0f;

    bool     vramValid        = false;
    float    vramUsedMB       = 0.0f;
    float    vramBudgetMB     = 0.0f;
    float    vramPeakMB       = 0.0f;
    float    vramPct          = 0.0f;
    char     gpuName[128]     = "";

    DWORD    lastSampleTick   = 0;
    DWORD    lastFragTick     = 0;
};

static EngineMemStats  g_mem;
static bool            g_memHudRegistered   = false;
static bool            g_dxgiInitAttempted  = false;
static HMODULE         g_sysDxgiMod         = nullptr;
static IDXGIAdapter3  *g_dxgiAdapter3       = nullptr;

using GetProcMemInfoFn = BOOL(WINAPI *)(HANDLE, PPROCESS_MEMORY_COUNTERS, DWORD);
static GetProcMemInfoFn g_fnGetProcMemInfo  = nullptr;
static bool             g_procMemResolved   = false;

static const GUID kIidIdxgiFactory1 = {
    0x770aae78, 0xf26f, 0x4dba, { 0xa8, 0x29, 0x25, 0x3c, 0x83, 0xd1, 0xb3, 0x87 }
};
static const GUID kIidIdxgiAdapter3 = {
    0x645967a4, 0x1392, 0x4310, { 0xa7, 0x98, 0x80, 0x53, 0xce, 0x3e, 0x93, 0xfd }
};

static void init_proc_mem_fn()
{
    if (g_procMemResolved) return;
    g_procMemResolved = true;

    HMODULE k32 = GetModuleHandleA("kernel32.dll");
    if (k32)
    {
        g_fnGetProcMemInfo = reinterpret_cast<GetProcMemInfoFn>(
            reinterpret_cast<void *>(GetProcAddress(k32, "K32GetProcessMemoryInfo")));
    }
    if (!g_fnGetProcMemInfo)
    {
        HMODULE psapi = GetModuleHandleA("psapi.dll");
        if (!psapi) psapi = LoadLibraryA("psapi.dll");
        if (psapi)
        {
            g_fnGetProcMemInfo = reinterpret_cast<GetProcMemInfoFn>(
                reinterpret_cast<void *>(GetProcAddress(psapi, "GetProcessMemoryInfo")));
        }
    }
}

static void init_dxgi_vram_monitor()
{
    if (g_dxgiInitAttempted) return;
    g_dxgiInitAttempted = true;

    char sysDir[MAX_PATH] = {};
    UINT len = GetSystemDirectoryA(sysDir, MAX_PATH);
    if (len == 0 || len + 12 >= MAX_PATH) return;

    std::string dxgiPath(sysDir, len);
    dxgiPath += "\\dxgi.dll";

    // Load the genuine system dxgi.dll (WOW64 -> SysWOW64\dxgi.dll) rather than ReShade's bin\dxgi.dll
    g_sysDxgiMod = LoadLibraryA(dxgiPath.c_str());
    if (!g_sysDxgiMod) return;

    using CreateDxgiFactory1Fn = HRESULT(WINAPI *)(REFIID, void **);
    auto fnCreate = reinterpret_cast<CreateDxgiFactory1Fn>(
        reinterpret_cast<void *>(GetProcAddress(g_sysDxgiMod, "CreateDXGIFactory1")));
    if (!fnCreate) return;

    IDXGIFactory1 *factory = nullptr;
    if (FAILED(fnCreate(kIidIdxgiFactory1, reinterpret_cast<void **>(&factory))) || !factory)
        return;

    IDXGIAdapter3 *bestAdapter = nullptr;
    uint64_t bestUsage = 0;
    uint64_t bestDedicated = 0;
    char bestName[128] = "";

    for (UINT i = 0; i < 8; ++i)
    {
        IDXGIAdapter1 *adapter1 = nullptr;
        if (factory->EnumAdapters1(i, &adapter1) == DXGI_ERROR_NOT_FOUND)
            break;
        if (!adapter1) continue;

        DXGI_ADAPTER_DESC1 desc{};
        bool isSoftware = false;
        uint64_t dedicatedMem = 0;
        if (SUCCEEDED(adapter1->GetDesc1(&desc)))
        {
            isSoftware   = (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0;
            dedicatedMem = static_cast<uint64_t>(desc.DedicatedVideoMemory);
        }

        if (!isSoftware)
        {
            IDXGIAdapter3 *adapter3 = nullptr;
            if (SUCCEEDED(adapter1->QueryInterface(kIidIdxgiAdapter3, reinterpret_cast<void **>(&adapter3))) && adapter3)
            {
                DXGI_QUERY_VIDEO_MEMORY_INFO vmi{};
                if (SUCCEEDED(adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &vmi)))
                {
                    uint64_t usage = static_cast<uint64_t>(vmi.CurrentUsage);
                    bool better = (!bestAdapter) ||
                                  (usage > bestUsage) ||
                                  (usage == bestUsage && dedicatedMem > bestDedicated);
                    if (better)
                    {
                        if (bestAdapter) bestAdapter->Release();
                        bestAdapter   = adapter3;
                        adapter3      = nullptr;
                        bestUsage     = usage;
                        bestDedicated = dedicatedMem;
                        bestName[0]   = '\0';
                        WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1,
                                            bestName, sizeof(bestName), nullptr, nullptr);
                    }
                }
                if (adapter3) adapter3->Release();
            }
        }
        adapter1->Release();
    }

    factory->Release();

    if (bestAdapter)
    {
        g_dxgiAdapter3 = bestAdapter;
        snprintf(g_mem.gpuName, sizeof(g_mem.gpuName), "%s", bestName);
    }
}

static void reset_memory_peaks()
{
    g_mem.vasPeakMB     = g_mem.vasUsedMB;
    g_mem.workingPeakMB = g_mem.workingSetMB;
    g_mem.privatePeakMB = g_mem.privateCommitMB;
    g_mem.vramPeakMB    = g_mem.vramUsedMB;
}

static void update_memory_stats(DWORD sampleIntervalMs, bool scanFragmentation)
{
    constexpr double kInvMB = 1.0 / (1024.0 * 1024.0);
    DWORD now = GetTickCount();

    if (!g_mem.valid || (now - g_mem.lastSampleTick) >= sampleIntervalMs)
    {
        g_mem.lastSampleTick = now;

        // 1. 32-bit Virtual Address Space (true OOM crash ceiling: 2048 MB vs 4096 MB LAA)
        MEMORYSTATUSEX ms{};
        ms.dwLength = sizeof(ms);
        if (GlobalMemoryStatusEx(&ms) && ms.ullTotalVirtual > 0)
        {
            uint64_t totalV = static_cast<uint64_t>(ms.ullTotalVirtual);
            uint64_t availV = static_cast<uint64_t>(ms.ullAvailVirtual);
            uint64_t usedV  = (totalV >= availV) ? (totalV - availV) : 0ull;

            g_mem.vasTotalMB = static_cast<float>(static_cast<double>(totalV) * kInvMB);
            g_mem.vasFreeMB  = static_cast<float>(static_cast<double>(availV) * kInvMB);
            g_mem.vasUsedMB  = static_cast<float>(static_cast<double>(usedV) * kInvMB);
            g_mem.vasPct     = (g_mem.vasTotalMB > 0.0f)
                               ? (100.0f * g_mem.vasUsedMB / g_mem.vasTotalMB) : 0.0f;
            if (g_mem.vasUsedMB > g_mem.vasPeakMB)
                g_mem.vasPeakMB = g_mem.vasUsedMB;
            g_mem.valid = true;
        }

        // 2. Physical RAM (Working Set) & Private Commit
        init_proc_mem_fn();
        if (g_fnGetProcMemInfo)
        {
            PROCESS_MEMORY_COUNTERS_EX pmc{};
            pmc.cb = sizeof(pmc);
            if (g_fnGetProcMemInfo(GetCurrentProcess(),
                                   reinterpret_cast<PPROCESS_MEMORY_COUNTERS>(&pmc),
                                   sizeof(pmc)))
            {
                g_mem.workingSetMB    = static_cast<float>(static_cast<double>(pmc.WorkingSetSize) * kInvMB);
                g_mem.osWorkingPeakMB = static_cast<float>(static_cast<double>(pmc.PeakWorkingSetSize) * kInvMB);
                g_mem.privateCommitMB = static_cast<float>(static_cast<double>(pmc.PrivateUsage) * kInvMB);
                if (g_mem.workingSetMB > g_mem.workingPeakMB)
                    g_mem.workingPeakMB = g_mem.workingSetMB;
                if (g_mem.privateCommitMB > g_mem.privatePeakMB)
                    g_mem.privatePeakMB = g_mem.privateCommitMB;
                g_mem.procValid = true;
            }
        }

        // 3. DX11 Local GPU VRAM (Windows 10/11 DXGI 1.4)
        init_dxgi_vram_monitor();
        if (g_dxgiAdapter3)
        {
            DXGI_QUERY_VIDEO_MEMORY_INFO vmi{};
            if (SUCCEEDED(g_dxgiAdapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &vmi)))
            {
                g_mem.vramUsedMB   = static_cast<float>(static_cast<double>(vmi.CurrentUsage) * kInvMB);
                g_mem.vramBudgetMB = static_cast<float>(static_cast<double>(vmi.Budget) * kInvMB);
                g_mem.vramPct      = (g_mem.vramBudgetMB > 0.0f)
                                     ? (100.0f * g_mem.vramUsedMB / g_mem.vramBudgetMB) : 0.0f;
                if (g_mem.vramUsedMB > g_mem.vramPeakMB)
                    g_mem.vramPeakMB = g_mem.vramUsedMB;
                g_mem.vramValid = true;
            }
        }
    }

    // 4. Largest Contiguous Free VAS Block (detects 32-bit heap fragmentation, polled every 2 s when visible)
    if (scanFragmentation && (!g_mem.fragValid || (now - g_mem.lastFragTick) >= 2000u))
    {
        g_mem.lastFragTick = now;
        SYSTEM_INFO si{};
        GetSystemInfo(&si);
        uintptr_t addr    = reinterpret_cast<uintptr_t>(si.lpMinimumApplicationAddress);
        uintptr_t maxAddr = reinterpret_cast<uintptr_t>(si.lpMaximumApplicationAddress);
        size_t largestFree = 0;

        for (int iter = 0; iter < 16384 && addr < maxAddr; ++iter)
        {
            MEMORY_BASIC_INFORMATION mbi{};
            if (VirtualQuery(reinterpret_cast<LPCVOID>(addr), &mbi, sizeof(mbi)) == 0)
                break;
            if (mbi.RegionSize == 0)
                break;
            if (mbi.State == MEM_FREE && mbi.RegionSize > largestFree)
                largestFree = mbi.RegionSize;
            uintptr_t next = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
            if (next <= addr)
                break;
            addr = next;
        }
        g_mem.largestFreeMB = static_cast<float>(static_cast<double>(largestFree) * kInvMB);
        g_mem.fragValid     = true;
    }
}

static ImVec4 get_mem_risk_color(float vasPct, bool fragValid, float largestFreeMB, const char **outLabel)
{
    if (vasPct >= 90.0f || (fragValid && largestFreeMB < 96.0f))
    {
        if (outLabel) *outLabel = "CRITICAL (OOM Crash Imminent)";
        return ImVec4(0.95f, 0.28f, 0.28f, 1.0f);
    }
    if (vasPct >= 80.0f || (fragValid && largestFreeMB < 192.0f))
    {
        if (outLabel) *outLabel = "High (Near 32-bit Limit)";
        return ImVec4(0.96f, 0.56f, 0.14f, 1.0f);
    }
    if (vasPct >= 70.0f)
    {
        if (outLabel) *outLabel = "Moderate";
        return ImVec4(0.95f, 0.80f, 0.22f, 1.0f);
    }
    if (outLabel) *outLabel = "Safe";
    return ImVec4(0.24f, 0.82f, 0.48f, 1.0f);
}

static void on_draw_mem_osd(reshade::api::effect_runtime *);

static void sync_mem_hud_overlay()
{
    if (!g_initialized) return;
    if (g_cfg.showMemHud && !g_memHudRegistered)
    {
        reshade::register_overlay("OSD", on_draw_mem_osd);
        g_memHudRegistered = true;
    }
    else if (!g_cfg.showMemHud && g_memHudRegistered)
    {
        reshade::unregister_overlay("OSD", on_draw_mem_osd);
        g_memHudRegistered = false;
    }
}

// ============================================================================
// Utilities
// ============================================================================
static inline float clamp_flt(float v, float lo, float hi)
{
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static inline int clamp_int(int v, int lo, int hi)
{
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static int popcount32(uint32_t x)
{
    int c = 0;
    while (x != 0)
    {
        x &= (x - 1u);
        ++c;
    }
    return c;
}

static int lowest_set_bit(uint32_t x)
{
    if (x == 0) return -1;
    int idx = 0;
    while ((x & 1u) == 0u)
    {
        x >>= 1;
        ++idx;
    }
    return idx;
}

static bool is_valid_read_ptr(uintptr_t addr, size_t size)
{
    if (addr < 0x10000u || addr > 0xFFF00000u) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(reinterpret_cast<LPCVOID>(addr), &mbi, sizeof(mbi)) == 0)
        return false;
    if (mbi.State != MEM_COMMIT) return false;
    DWORD prot = mbi.Protect & 0xFFu;
    if (prot == PAGE_NOACCESS || (mbi.Protect & PAGE_GUARD)) return false;
    uintptr_t regionEnd = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
    return (addr + size) <= regionEnd;
}

static bool is_valid_write_ptr(uintptr_t addr, size_t size)
{
    if (addr < 0x10000u || addr > 0xFFF00000u) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(reinterpret_cast<LPCVOID>(addr), &mbi, sizeof(mbi)) == 0)
        return false;
    if (mbi.State != MEM_COMMIT) return false;
    if (mbi.Protect & PAGE_GUARD) return false;
    DWORD prot = mbi.Protect & 0xFFu;
    bool writable = (prot == PAGE_READWRITE || prot == PAGE_WRITECOPY ||
                     prot == PAGE_EXECUTE_READWRITE || prot == PAGE_EXECUTE_WRITECOPY);
    if (!writable) return false;
    uintptr_t regionEnd = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
    return (addr + size) <= regionEnd;
}

static void item_tip(const char *text)
{
    if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.0f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

// ============================================================================
// 4GB / Large Address Aware Detection & CPU Topology + Affinity
// ============================================================================
static bool detect_laa_flag()
{
    HMODULE exeMod = GetModuleHandleA(nullptr);
    if (!exeMod) return false;
    auto base = reinterpret_cast<uintptr_t>(exeMod);
    if (!is_valid_read_ptr(base, sizeof(IMAGE_DOS_HEADER))) return false;
    auto *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    uintptr_t ntAddr = base + static_cast<uintptr_t>(dos->e_lfanew);
    if (!is_valid_read_ptr(ntAddr, sizeof(IMAGE_NT_HEADERS32))) return false;
    auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS32 *>(ntAddr);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
    return (nt->FileHeader.Characteristics & IMAGE_FILE_LARGE_ADDRESS_AWARE) != 0;
}

static void detect_cpu_topology()
{
    g_laaActive = detect_laa_flag();

    DWORD_PTR procMask = 0;
    DWORD_PTR sysMask  = 0;
    if (GetProcessAffinityMask(GetCurrentProcess(), &procMask, &sysMask))
    {
        g_origAffinityMask = static_cast<uint32_t>(procMask);
        g_sysAffinityMask  = static_cast<uint32_t>(sysMask);
        g_affinityCaptured = true;
    }
    else
    {
        g_origAffinityMask = 0xFFFFFFFFu;
        g_sysAffinityMask  = 0xFFFFFFFFu;
    }

    g_origPriorityClass = GetPriorityClass(GetCurrentProcess());
    if (g_origPriorityClass == 0)
        g_origPriorityClass = NORMAL_PRIORITY_CLASS;

    g_logicalThreadCount = popcount32(g_sysAffinityMask);
    g_physCores.clear();
    g_isHybridCpu = false;
    g_pCoreCount  = 0;

    // Query real physical core topology (SMT siblings + Intel P/E EfficiencyClass)
    using GetLpiExFn = BOOL(WINAPI *)(LOGICAL_PROCESSOR_RELATIONSHIP, PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX, PDWORD);
    HMODULE k32 = GetModuleHandleA("kernel32.dll");
    auto fnGetLpiEx = k32 ? reinterpret_cast<GetLpiExFn>(
        reinterpret_cast<void *>(GetProcAddress(k32, "GetLogicalProcessorInformationEx"))) : nullptr;

    if (fnGetLpiEx)
    {
        DWORD bufLen = 0;
        fnGetLpiEx(RelationProcessorCore, nullptr, &bufLen);
        if (bufLen > 0 && bufLen < 1024 * 1024)
        {
            std::vector<uint8_t> buf(bufLen);
            if (fnGetLpiEx(RelationProcessorCore,
                           reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buf.data()),
                           &bufLen))
            {
                DWORD offset = 0;
                while (offset + sizeof(DWORD) * 2 <= bufLen)
                {
                    auto *info = reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buf.data() + offset);
                    if (info->Size == 0 || offset + info->Size > bufLen) break;
                    if (info->Relationship == RelationProcessorCore && info->Processor.GroupCount > 0)
                    {
                        if (info->Processor.GroupMask[0].Group == 0)
                        {
                            uint32_t cmask = static_cast<uint32_t>(info->Processor.GroupMask[0].Mask) & g_sysAffinityMask;
                            if (cmask != 0)
                            {
                                CpuCoreInfo ci;
                                ci.mask            = cmask;
                                ci.primaryThread   = lowest_set_bit(cmask);
                                // PROCESSOR_RELATIONSHIP byte +1 is EfficiencyClass on Win10+ (Reserved[0] on older headers)
                                ci.efficiencyClass = *(reinterpret_cast<const uint8_t *>(&info->Processor) + 1);
                                ci.hasSmt          = (popcount32(cmask) > 1);
                                g_physCores.push_back(ci);
                            }
                        }
                    }
                    offset += info->Size;
                }
            }
        }
    }

    // Fallback if topology API unavailable: treat each thread bit as its own core
    if (g_physCores.empty())
    {
        for (int b = 0; b < 32; ++b)
        {
            uint32_t bit = 1u << b;
            if (g_sysAffinityMask & bit)
            {
                CpuCoreInfo ci;
                ci.mask            = bit;
                ci.primaryThread   = b;
                ci.efficiencyClass = 0;
                ci.hasSmt          = false;
                g_physCores.push_back(ci);
            }
        }
    }

    // Sort physical cores by primary thread index for deterministic Core 0..N ordering
    std::sort(g_physCores.begin(), g_physCores.end(),
              [](const CpuCoreInfo &a, const CpuCoreInfo &b) {
                  return a.primaryThread < b.primaryThread;
              });

    g_physCoreCount = static_cast<int>(g_physCores.size());

    uint8_t minEff = 255, maxEff = 0;
    for (const auto &c : g_physCores)
    {
        if (c.efficiencyClass < minEff) minEff = c.efficiencyClass;
        if (c.efficiencyClass > maxEff) maxEff = c.efficiencyClass;
    }
    if (maxEff > minEff)
    {
        g_isHybridCpu = true;
        for (const auto &c : g_physCores)
        {
            if (c.efficiencyClass == maxEff)
                ++g_pCoreCount;
        }
    }
    else
    {
        g_pCoreCount = g_physCoreCount;
    }
}

static uint32_t build_n_phys_core_mask(int targetCount, bool skipCore0)
{
    if (g_physCores.empty()) return g_sysAffinityMask;

    // Build candidate list: highest EfficiencyClass first (P-cores before E-cores on hybrid CPUs)
    std::vector<int> indices;
    indices.reserve(g_physCores.size());
    for (int i = 0; i < static_cast<int>(g_physCores.size()); ++i)
        indices.push_back(i);

    std::stable_sort(indices.begin(), indices.end(), [](int a, int b) {
        return g_physCores[a].efficiencyClass > g_physCores[b].efficiencyClass;
    });

    // Only skip physical Core 0 (index 0) if we still have enough cores left
    bool doSkip0 = skipCore0 && (static_cast<int>(indices.size()) > targetCount);

    uint32_t mask = 0;
    int picked = 0;
    for (int idx : indices)
    {
        if (doSkip0 && idx == 0) continue;
        mask |= (1u << g_physCores[idx].primaryThread);
        ++picked;
        if (picked >= targetCount) break;
    }
    mask &= g_sysAffinityMask;
    return (mask != 0) ? mask : g_sysAffinityMask;
}

static uint32_t compute_target_affinity_mask(const GraphicsConfig &cfg)
{
    uint32_t sys = g_sysAffinityMask ? g_sysAffinityMask : 0xFFFFFFFFu;
    uint32_t mask = sys;

    switch (cfg.affinityMode)
    {
    case 0: // Default (All Threads)
        mask = g_origAffinityMask ? g_origAffinityMask : sys;
        break;

    case 1: // Physical Cores Only (Disable SMT)
        mask = 0;
        for (const auto &c : g_physCores)
            mask |= (1u << c.primaryThread);
        break;

    case 2: // Physical Cores (Skip Core 0)
        mask = 0;
        for (size_t i = 0; i < g_physCores.size(); ++i)
        {
            if (i == 0 && g_physCores.size() > 1) continue;
            mask |= (1u << g_physCores[i].primaryThread);
        }
        break;

    case 3: // 4 Physical Cores (Skip Core 0)
        mask = build_n_phys_core_mask(4, true);
        break;

    case 8: // 4 Physical Cores
        mask = build_n_phys_core_mask(4, false);
        break;

    case 4: // 6 Physical Cores (Skip Core 0)
        mask = build_n_phys_core_mask(6, true);
        break;

    case 5: // Even Threads (0, 2, 4...)
        mask = sys & 0x55555555u;
        break;

    case 6: // Odd Threads (1, 3, 5...)
        mask = sys & 0xAAAAAAAAu;
        break;

    case 7: // Custom Mask
        mask = cfg.customMask & sys;
        break;

    default:
        mask = sys;
        break;
    }

    mask &= sys;
    if (mask == 0) mask = sys;
    return mask;
}

static bool apply_cpu_affinity_and_priority(const GraphicsConfig &cfg)
{
    bool ok = true;
    uint32_t targetMask = compute_target_affinity_mask(cfg);
    if (targetMask != 0)
    {
        if (!SetProcessAffinityMask(GetCurrentProcess(), static_cast<DWORD_PTR>(targetMask)))
            ok = false;
    }

    DWORD targetPrio = NORMAL_PRIORITY_CLASS;
    if (cfg.processPriority == 1)      targetPrio = ABOVE_NORMAL_PRIORITY_CLASS;
    else if (cfg.processPriority == 2) targetPrio = HIGH_PRIORITY_CLASS;
    else if (cfg.processPriority == 0) targetPrio = g_origPriorityClass;

    if (!SetPriorityClass(GetCurrentProcess(), targetPrio))
        ok = false;

    return ok;
}

static void restore_cpu_affinity_and_priority()
{
    if (g_affinityCaptured && g_origAffinityMask != 0)
        SetProcessAffinityMask(GetCurrentProcess(), static_cast<DWORD_PTR>(g_origAffinityMask));
    if (g_origPriorityClass != 0)
        SetPriorityClass(GetCurrentProcess(), g_origPriorityClass);
}

// ============================================================================
// Native Skip Intro (-skipintro) Startup Patch
// ============================================================================
static bool g_skipIntroPatched = false;
static bool g_skipIntroVerified = false;

static bool patch_code_bytes_safe(uintptr_t addr, const uint8_t *expectedOrig, const uint8_t *patchedBytes, size_t len, bool enable)
{
    uint8_t *p = reinterpret_cast<uint8_t *>(addr);
    const uint8_t *target = enable ? patchedBytes : expectedOrig;
    const uint8_t *other  = enable ? expectedOrig : patchedBytes;
    if (memcmp(p, target, len) == 0) return true;
    if (memcmp(p, other, len) != 0)  return false;

    DWORD oldProt = 0;
    if (!VirtualProtect(p, len, PAGE_EXECUTE_READWRITE, &oldProt))
        return false;
    memcpy(p, target, len);
    VirtualProtect(p, len, oldProt, &oldProt);
    FlushInstructionCache(GetCurrentProcess(), p, len);
    return true;
}

static bool apply_skip_intro_patch(bool enable)
{
    HMODULE mod = g_fc3Mod ? g_fc3Mod : GetModuleHandleA("FC3_d3d11.dll");
    if (!mod) return false;
    uintptr_t base = reinterpret_cast<uintptr_t>(mod);

    static const uint8_t kOrig1[4]  = { 0x85, 0xC0, 0x75, 0x25 };
    static const uint8_t kPatch1[4] = { 0x85, 0xC0, 0xEB, 0x25 };

    static const uint8_t kOrig2[5]  = { 0x85, 0xC0, 0x0F, 0x95, 0xC0 };
    static const uint8_t kPatch2[5] = { 0x85, 0xC0, 0xB0, 0x01, 0x90 };

    static const uint8_t kOrig3[4]  = { 0x85, 0xC0, 0x74, 0x14 };
    static const uint8_t kPatch3[4] = { 0x85, 0xC0, 0x90, 0x90 };

    static const uint8_t kOrig4[4]  = { 0x85, 0xC0, 0x74, 0x25 };
    static const uint8_t kPatch4[4] = { 0x85, 0xC0, 0x90, 0x90 };

    // Verify all 4 sites match either original or patched state before modifying any
    auto matches_either = [](uintptr_t a, const uint8_t *o, const uint8_t *p, size_t n) {
        const uint8_t *m = reinterpret_cast<const uint8_t *>(a);
        return memcmp(m, o, n) == 0 || memcmp(m, p, n) == 0;
    };
    if (!matches_either(base + kRvaSkipIntroSite1, kOrig1, kPatch1, sizeof(kOrig1)) ||
        !matches_either(base + kRvaSkipIntroSite2, kOrig2, kPatch2, sizeof(kOrig2)) ||
        !matches_either(base + kRvaSkipIntroSite3, kOrig3, kPatch3, sizeof(kOrig3)) ||
        !matches_either(base + kRvaSkipIntroSite4, kOrig4, kPatch4, sizeof(kOrig4)))
    {
        return false;
    }

    g_skipIntroVerified = true;
    bool ok = patch_code_bytes_safe(base + kRvaSkipIntroSite1, kOrig1, kPatch1, sizeof(kOrig1), enable) &&
              patch_code_bytes_safe(base + kRvaSkipIntroSite2, kOrig2, kPatch2, sizeof(kOrig2), enable) &&
              patch_code_bytes_safe(base + kRvaSkipIntroSite3, kOrig3, kPatch3, sizeof(kOrig3), enable) &&
              patch_code_bytes_safe(base + kRvaSkipIntroSite4, kOrig4, kPatch4, sizeof(kOrig4), enable);
    if (ok) g_skipIntroPatched = enable;
    return ok;
}

// ============================================================================
// FC3_d3d11.dll Verification, CRenderConfig Sync & Live Apply
// ============================================================================
static bool verify_fc3_dll()
{
    if (g_dllVerified) return true;
    if (g_dllCheckAttempted) return false;

    g_fc3Mod = GetModuleHandleA("FC3_d3d11.dll");
    if (!g_fc3Mod) return false;
    g_dllCheckAttempted = true;
    g_fc3Base = reinterpret_cast<uintptr_t>(g_fc3Mod);

    // Verify 8 independent relocation-free code signatures in FC3_d3d11.dll (v1.06 DX11)
    static const uint8_t kSigFxaa[10]   = { 0x83, 0xBF, 0x90, 0x03, 0x00, 0x00, 0x00, 0x0F, 0x97, 0xC0 };
    static const uint8_t kSigSync[5]    = { 0xC6, 0x41, 0x14, 0x01, 0xC3 };
    static const uint8_t kSigRp[11]     = { 0x85, 0xC0, 0x74, 0x10, 0x50, 0xE8, 0xA1, 0xF5, 0xFF, 0xFF, 0xA3 };
    static const uint8_t kSigShadow[9]  = { 0x8B, 0x82, 0xB4, 0x06, 0x00, 0x00, 0x8D, 0x04, 0x40 };
    static const uint8_t kSigAoSync[14] = { 0x8B, 0x43, 0x10, 0x83, 0xB8, 0x8C, 0x03, 0x00, 0x00, 0x00, 0x74, 0x08, 0x8B, 0x88 };
    static const uint8_t kSigHbao[15]   = { 0x83, 0xBE, 0xA8, 0x02, 0x00, 0x00, 0x03, 0xF3, 0x0F, 0x10, 0x88, 0xBC, 0x00, 0x00, 0x00 };
    static const uint8_t kSigA2c[7]     = { 0x83, 0xB8, 0x88, 0x07, 0x00, 0x00, 0x01 };

    uintptr_t aFxaa   = g_fc3Base + kRvaFxaaCheckSite;
    uintptr_t aSync   = g_fc3Base + kRvaRendererOnCfgChanged;
    uintptr_t aRp     = g_fc3Base + kRvaRenderPipelineInit;
    uintptr_t aShadow = g_fc3Base + kRvaShadowSizeSite;
    uintptr_t aDither = g_fc3Base + kRvaObjDitherGetter;
    uintptr_t aAoSync = g_fc3Base + kRvaAoSyncSite;
    uintptr_t aHbao   = g_fc3Base + kRvaHbaoParamSite;
    uintptr_t aA2c    = g_fc3Base + kRvaA2cCheckSite;

    if (!is_valid_read_ptr(aFxaa, sizeof(kSigFxaa)) ||
        !is_valid_read_ptr(aSync, sizeof(kSigSync)) ||
        !is_valid_read_ptr(aRp, sizeof(kSigRp)) ||
        !is_valid_read_ptr(aShadow, sizeof(kSigShadow)) ||
        !is_valid_read_ptr(aDither, 14) ||
        !is_valid_read_ptr(aAoSync, sizeof(kSigAoSync)) ||
        !is_valid_read_ptr(aHbao, sizeof(kSigHbao)) ||
        !is_valid_read_ptr(aA2c, sizeof(kSigA2c)))
    {
        snprintf(g_statusMsg, sizeof(g_statusMsg), "FC3_d3d11.dll memory unreadable");
        return false;
    }

    const uint8_t *pDither = reinterpret_cast<const uint8_t *>(aDither);
    bool sigOk = (memcmp(reinterpret_cast<const void *>(aFxaa),   kSigFxaa,   sizeof(kSigFxaa))   == 0) &&
                 (memcmp(reinterpret_cast<const void *>(aSync),   kSigSync,   sizeof(kSigSync))   == 0) &&
                 (memcmp(reinterpret_cast<const void *>(aRp),     kSigRp,     sizeof(kSigRp))     == 0) &&
                 (memcmp(reinterpret_cast<const void *>(aShadow), kSigShadow, sizeof(kSigShadow)) == 0) &&
                 (memcmp(reinterpret_cast<const void *>(aAoSync), kSigAoSync, sizeof(kSigAoSync)) == 0) &&
                 (memcmp(reinterpret_cast<const void *>(aHbao),   kSigHbao,   sizeof(kSigHbao))   == 0) &&
                 (memcmp(reinterpret_cast<const void *>(aA2c),    kSigA2c,    sizeof(kSigA2c))    == 0) &&
                 (pDither[0] == 0x80 && pDither[1] == 0x3D && pDither[7] == 0x74 && pDither[8] == 0x1D);

    if (!sigOk)
    {
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Unsupported FC3_d3d11.dll version (CPU Affinity still active)");
        return false;
    }

    g_dllVerified = true;
    return true;
}

static uintptr_t get_render_config()
{
    if (!g_dllVerified || g_fc3Base == 0) return 0;
    uintptr_t ptrAddr = g_fc3Base + kRvaRenderConfigPtr;
    if (!is_valid_read_ptr(ptrAddr, sizeof(uintptr_t))) return 0;
    uintptr_t rc = *reinterpret_cast<const uintptr_t *>(ptrAddr);
    if (rc == 0 || !is_valid_write_ptr(rc, 0x810)) return 0;
    return rc;
}

static uintptr_t get_render_pipeline()
{
    if (!g_dllVerified || g_fc3Base == 0) return 0;
    uintptr_t ptrAddr = g_fc3Base + kRvaRenderPipelinePtr;
    if (!is_valid_read_ptr(ptrAddr, sizeof(uintptr_t))) return 0;
    uintptr_t rp = *reinterpret_cast<const uintptr_t *>(ptrAddr);
    if (rp == 0 || !is_valid_write_ptr(rp, 0x20)) return 0;
    return rp;
}

static uintptr_t get_renderer_config_copy(uintptr_t rp)
{
    if (rp == 0) return 0;
    uintptr_t rrc = *reinterpret_cast<const uintptr_t *>(rp + 0x10);
    if (rrc == 0 || !is_valid_write_ptr(rrc, 0x810)) return 0;
    return rrc;
}

static uintptr_t get_render_world_settings()
{
    if (!g_dllVerified || g_fc3Base == 0) return 0;
    uintptr_t rwPtrAddr = g_fc3Base + kRvaRenderWorldPtr;
    if (!is_valid_read_ptr(rwPtrAddr, sizeof(uintptr_t))) return 0;
    uintptr_t rw = *reinterpret_cast<const uintptr_t *>(rwPtrAddr);
    if (rw == 0 || !is_valid_read_ptr(rw + 0x1E0, sizeof(uintptr_t))) return 0;
    uintptr_t ws = *reinterpret_cast<const uintptr_t *>(rw + 0x1E0);
    if (ws == 0 || !is_valid_write_ptr(ws, 0x50)) return 0;
    return ws;
}

static uintptr_t get_render_world_env_state()
{
    if (!g_dllVerified || g_fc3Base == 0) return 0;
    uintptr_t poolMgr = g_fc3Base + kRvaRenderEnvPoolMgr;
    if (!is_valid_read_ptr(poolMgr + 0x0C, sizeof(uintptr_t))) return 0;
    uintptr_t arrHdr = *reinterpret_cast<const uintptr_t *>(poolMgr + 0x0C);
    if (arrHdr == 0 || !is_valid_read_ptr(arrHdr, 0x10)) return 0;

    uintptr_t arrData  = *reinterpret_cast<const uintptr_t *>(arrHdr + 0x00);
    uint32_t  arrCount = *reinterpret_cast<const uint32_t *>(arrHdr + 0x04);
    if (arrData == 0 || arrCount == 0 || arrCount > 4096) return 0;
    if (!is_valid_read_ptr(arrData, static_cast<size_t>(arrCount) * 4u)) return 0;

    const auto *slots = reinterpret_cast<const uint32_t *>(arrData);
    uint32_t activeIdx = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < arrCount; ++i)
    {
        if (slots[i] != 0)
        {
            activeIdx = i;
            break;
        }
    }
    if (activeIdx == 0xFFFFFFFFu || activeIdx >= 0xFFFFFFu) return 0;

    uintptr_t envPoolPtrAddr = g_fc3Base + kRvaRenderEnvStatePool;
    if (!is_valid_read_ptr(envPoolPtrAddr, sizeof(uintptr_t))) return 0;
    uintptr_t envPool = *reinterpret_cast<const uintptr_t *>(envPoolPtrAddr);
    if (envPool == 0 || !is_valid_read_ptr(envPool, sizeof(uintptr_t))) return 0;
    uintptr_t envArr = *reinterpret_cast<const uintptr_t *>(envPool);
    if (envArr == 0 || !is_valid_read_ptr(envArr, static_cast<size_t>(activeIdx + 1u) * 4u)) return 0;

    uintptr_t envState = *reinterpret_cast<const uintptr_t *>(envArr + static_cast<uintptr_t>(activeIdx) * 4u);
    if (envState == 0 || !is_valid_write_ptr(envState, 0xCC)) return 0;
    return envState;
}

static bool is_fxaa_gpu_pass_initialized(uintptr_t rp)
{
    if (rp == 0) return false;
    uintptr_t wr = *reinterpret_cast<const uintptr_t *>(rp + 0x18); // CWorldRenderer*
    if (wr == 0 || !is_valid_read_ptr(wr + 0x278, sizeof(uintptr_t))) return false;
    uintptr_t rtMgr = *reinterpret_cast<const uintptr_t *>(wr + 0x278);
    if (rtMgr == 0 || !is_valid_read_ptr(rtMgr + 0x68, sizeof(uintptr_t))) return false;
    uintptr_t fxaaPass = *reinterpret_cast<const uintptr_t *>(rtMgr + 0x68);
    if (fxaaPass == 0 || !is_valid_read_ptr(fxaaPass, sizeof(uintptr_t))) return false;
    return (*reinterpret_cast<const uintptr_t *>(fxaaPass) != 0);
}

// Signals CRenderPipeline::m_configDirty (BYTE [rp + 0x14] = 1) directly via the
// g_pRenderPipeline singleton (+0x02829D30), with fallback to the listener array.
static void notify_renderer_config_dirty(uintptr_t rc, uintptr_t rp)
{
    if (rp != 0 && is_valid_write_ptr(rp + 0x14, 1))
    {
        *reinterpret_cast<uint8_t *>(rp + 0x14) = 1;
        return;
    }

    if (rc == 0 || g_fc3Base == 0) return;
    uintptr_t arrPtr = *reinterpret_cast<const uintptr_t *>(rc + kOffListenerArrayPtr);
    uint32_t  count  = *reinterpret_cast<const uint32_t *>(rc + kOffListenerArrayCount);
    if (arrPtr == 0 || count == 0 || count > 64) return;
    if (!is_valid_read_ptr(arrPtr, static_cast<size_t>(count) * 20u)) return;

    const uintptr_t targetFn = g_fc3Base + kRvaRendererOnCfgChanged;
    for (uint32_t i = 0; i < count; ++i)
    {
        uintptr_t entry  = arrPtr + static_cast<uintptr_t>(i) * 20u;
        uintptr_t objPtr = *reinterpret_cast<const uintptr_t *>(entry + 0x04);
        uintptr_t fnPtr  = *reinterpret_cast<const uintptr_t *>(entry + 0x08);
        if (fnPtr == targetFn && objPtr != 0 && is_valid_write_ptr(objPtr + 0x14, 1))
        {
            *reinterpret_cast<uint8_t *>(objPtr + 0x14) = 1;
            return;
        }
    }
}

static void snapshot_postfx_baseline(uintptr_t rc)
{
    g_origPostFx.postFxLevel     = *reinterpret_cast<const uint32_t *>(rc + kOffPostFxLevel);
    g_origPostFx.depthDownsample = *reinterpret_cast<const uint32_t *>(rc + kOffDepthDownsample);
    g_origPostFx.fxaaLevel       = *reinterpret_cast<const uint32_t *>(rc + kOffFxaaLevel);
    g_origPostFx.alphaToCoverage = *reinterpret_cast<const uint32_t *>(rc + kOffAlphaToCoverage);
    g_origPostFx.gameDof         = *reinterpret_cast<const uint32_t *>(rc + kOffGameDof);
    g_origPostFx.cinDof          = *reinterpret_cast<const uint32_t *>(rc + kOffCinDof);
    g_origPostFx.motionBlur      = *reinterpret_cast<const uint32_t *>(rc + kOffMotionBlur);

    if (is_valid_read_ptr(g_fc3Base + kRvaGfxDisableDof, 4))
        g_origPostFx.gDisableDof = *reinterpret_cast<const uint32_t *>(g_fc3Base + kRvaGfxDisableDof);
    if (is_valid_read_ptr(g_fc3Base + kRvaGfxDisableMotionBlur, 4))
        g_origPostFx.gDisableMBlur = *reinterpret_cast<const uint32_t *>(g_fc3Base + kRvaGfxDisableMotionBlur);
    if (is_valid_read_ptr(g_fc3Base + kRvaGfxDisableWaterRefl, 4))
        g_origPostFx.gDisableWater = *reinterpret_cast<const uint32_t *>(g_fc3Base + kRvaGfxDisableWaterRefl);

    g_origPostFx.valid = true;
}

static void snapshot_ao_rc_baseline(uintptr_t rc)
{
    g_origAo.ssao        = *reinterpret_cast<const uint32_t *>(rc + kOffSsao);
    g_origAo.ssaoLevel   = *reinterpret_cast<const uint32_t *>(rc + kOffSsaoLevel);
    g_origAo.ssaoMaxDist = *reinterpret_cast<const float *>(rc + kOffSsaoMaxDist);
    if (is_valid_read_ptr(g_fc3Base + kRvaGfxEnableSsao, 4))
        g_origAo.gEnableSsao = *reinterpret_cast<const uint32_t *>(g_fc3Base + kRvaGfxEnableSsao);
    g_origAo.rcValid = true;
}

static void snapshot_ao_env_baseline(uintptr_t envState, uintptr_t ws)
{
    float atten = 0.0f, sStr = 0.0f, rad = 0.0f, maxPx = 0.0f, bias = 0.0f, hStr = 0.0f;
    if (envState != 0)
    {
        atten = *reinterpret_cast<const float *>(envState + kEnvOffSsaoAttenDist);
        sStr  = *reinterpret_cast<const float *>(envState + kEnvOffSsaoStrength);
        rad   = *reinterpret_cast<const float *>(envState + kEnvOffHbaoRadius);
        maxPx = *reinterpret_cast<const float *>(envState + kEnvOffHbaoMaxPixelRadius);
        bias  = *reinterpret_cast<const float *>(envState + kEnvOffHbaoAngleBias);
        hStr  = *reinterpret_cast<const float *>(envState + kEnvOffHbaoStrength);
    }
    else if (ws != 0)
    {
        atten = *reinterpret_cast<const float *>(ws + kWsOffSsaoAttenDist);
        sStr  = *reinterpret_cast<const float *>(ws + kWsOffSsaoStrength);
        rad   = *reinterpret_cast<const float *>(ws + kWsOffHbaoRadius);
        maxPx = *reinterpret_cast<const float *>(ws + kWsOffHbaoMaxPixelRadius);
        bias  = *reinterpret_cast<const float *>(ws + kWsOffHbaoAngleBias);
        hStr  = *reinterpret_cast<const float *>(ws + kWsOffHbaoStrength);
    }
    else
    {
        return;
    }

    if (std::isfinite(atten) && std::isfinite(sStr) && std::isfinite(rad) &&
        std::isfinite(maxPx) && std::isfinite(bias) && std::isfinite(hStr) &&
        rad > 0.05f && rad < 100.0f && maxPx >= 1.0f && maxPx <= 512.0f)
    {
        g_origAo.ssaoAttenDist = atten;
        g_origAo.ssaoStrength  = sStr;
        g_origAo.hbaoRadius    = rad;
        g_origAo.hbaoMaxPx     = maxPx;
        g_origAo.hbaoAngleBias = bias;
        g_origAo.hbaoStrength  = hStr;
        g_origAo.envValid      = true;
    }
}

static void snapshot_shadow_baseline(uintptr_t rc)
{
    g_origShadow.shadowMapSize        = *reinterpret_cast<const uint32_t *>(rc + kOffCascadedShadowSize);
    g_origShadow.range0               = *reinterpret_cast<const float *>(rc + kOffSunShadowRange0);
    g_origShadow.range1               = *reinterpret_cast<const float *>(rc + kOffSunShadowRange1);
    g_origShadow.range2               = *reinterpret_cast<const float *>(rc + kOffSunShadowRange2);
    g_origShadow.fadeRange            = *reinterpret_cast<const float *>(rc + kOffSunShadowFadeRange);
    g_origShadow.disableShadowNight   = *reinterpret_cast<const uint32_t *>(rc + kOffDisableShadowNight);
    g_origShadow.softShadows          = *reinterpret_cast<const uint32_t *>(rc + kOffSoftShadows);
    g_origShadow.enablePcss           = *reinterpret_cast<const uint32_t *>(rc + kOffEnablePcss);
    g_origShadow.sdsm                 = *reinterpret_cast<const uint32_t *>(rc + kOffSdsm);
    g_origShadow.forceLeafSingleSlice = *reinterpret_cast<const uint32_t *>(rc + kOffForceLeafSingleSlice);
    g_origShadow.treeLeafShadowDist   = *reinterpret_cast<const float *>(rc + kOffTreeLeafShadowDist);
    g_origShadow.treeMinSizeShadow    = *reinterpret_cast<const float *>(rc + kOffTreeMinSizeShadow);
    g_origShadow.clusterMinSizeShadow = *reinterpret_cast<const float *>(rc + kOffClusterMinSizeShadow);
    g_origShadow.sceneMinSizeShadow   = *reinterpret_cast<const float *>(rc + kOffSceneMinSizeShadow);
    g_origShadow.depthBiasCsm0        = *reinterpret_cast<const float *>(rc + kOffDepthBiasCsm0);
    g_origShadow.depthBiasCsm0Pcss    = *reinterpret_cast<const float *>(rc + kOffDepthBiasCsm0Pcss);
    g_origShadow.slopeBiasCsm0        = *reinterpret_cast<const float *>(rc + kOffSlopeBiasCsm0);
    g_origShadow.depthBiasCsm1        = *reinterpret_cast<const float *>(rc + kOffDepthBiasCsm1);
    g_origShadow.depthBiasCsm1Pcss    = *reinterpret_cast<const float *>(rc + kOffDepthBiasCsm1Pcss);
    g_origShadow.slopeBiasCsm1        = *reinterpret_cast<const float *>(rc + kOffSlopeBiasCsm1);
    g_origShadow.depthBiasCsm2        = *reinterpret_cast<const float *>(rc + kOffDepthBiasCsm2);
    g_origShadow.depthBiasCsm2Pcss    = *reinterpret_cast<const float *>(rc + kOffDepthBiasCsm2Pcss);
    g_origShadow.slopeBiasCsm2        = *reinterpret_cast<const float *>(rc + kOffSlopeBiasCsm2);
    g_origShadow.longRangeShadowBlend = *reinterpret_cast<const float *>(rc + kOffLongRangeShadowBlend);

    if (is_valid_read_ptr(g_fc3Base + kRvaGfxForceLastLodCsm, 4))
        g_origShadow.gForceLastLodCsm = *reinterpret_cast<const uint32_t *>(g_fc3Base + kRvaGfxForceLastLodCsm);
    if (is_valid_read_ptr(g_fc3Base + kRvaGfxHighEndBlurShadow, 4))
        g_origShadow.gHighEndBlurShadow = *reinterpret_cast<const uint32_t *>(g_fc3Base + kRvaGfxHighEndBlurShadow);

    g_origShadow.valid = true;
}

static void snapshot_lod_baseline(uintptr_t rc)
{
    g_origLod.lodScale       = *reinterpret_cast<const float *>(rc + kOffLodScale);
    g_origLod.killLodScale   = *reinterpret_cast<const float *>(rc + kOffKillLodScale);
    g_origLod.realTreesLod   = *reinterpret_cast<const float *>(rc + kOffRealTreesLodScale);
    g_origLod.clustersLod    = *reinterpret_cast<const float *>(rc + kOffClustersLodScale);
    g_origLod.terrainLod     = *reinterpret_cast<const float *>(rc + kOffTerrainLodScale);
    g_origLod.terrainDist    = *reinterpret_cast<const float *>(rc + kOffTerrainDetailDist);

    if (is_valid_read_ptr(g_fc3Base + kRvaGfxDisableObjDither, 4))
        g_origLod.disableObjDither = *reinterpret_cast<const uint32_t *>(g_fc3Base + kRvaGfxDisableObjDither);
    if (is_valid_read_ptr(g_fc3Base + kRvaGfxDisableClsDither, 4))
        g_origLod.disableClsDither = *reinterpret_cast<const uint32_t *>(g_fc3Base + kRvaGfxDisableClsDither);

    g_origLod.valid = true;
}

static bool write_u32_if_changed(uintptr_t addr, uint32_t val)
{
    if (!is_valid_write_ptr(addr, 4)) return false;
    auto *p = reinterpret_cast<uint32_t *>(addr);
    if (*p != val)
    {
        *p = val;
        return true;
    }
    return false;
}

static bool write_f32_if_changed(uintptr_t addr, float val)
{
    if (!is_valid_write_ptr(addr, 4)) return false;
    auto *p = reinterpret_cast<float *>(addr);
    if (fabsf(*p - val) > 1e-5f)
    {
        *p = val;
        return true;
    }
    return false;
}

static bool write_u32_both(uintptr_t rc, uintptr_t rrc, uintptr_t off, uint32_t val)
{
    bool ch = write_u32_if_changed(rc + off, val);
    if (rrc != 0 && rrc != rc)
        ch |= write_u32_if_changed(rrc + off, val);
    return ch;
}

static bool write_f32_both(uintptr_t rc, uintptr_t rrc, uintptr_t off, float val)
{
    bool ch = write_f32_if_changed(rc + off, val);
    if (rrc != 0 && rrc != rc)
        ch |= write_f32_if_changed(rrc + off, val);
    return ch;
}

static void restore_postfx_baseline(uintptr_t rc, uintptr_t rp, uintptr_t rrc)
{
    if (!g_origPostFx.valid || rc == 0) return;
    bool changed = false;
    changed |= write_u32_both(rc, rrc, kOffPostFxLevel,     g_origPostFx.postFxLevel);
    changed |= write_u32_both(rc, rrc, kOffDepthDownsample, g_origPostFx.depthDownsample);
    changed |= write_u32_both(rc, rrc, kOffFxaaLevel,       g_origPostFx.fxaaLevel);
    changed |= write_u32_both(rc, rrc, kOffAlphaToCoverage, g_origPostFx.alphaToCoverage);
    changed |= write_u32_both(rc, rrc, kOffGameDof,         g_origPostFx.gameDof);
    changed |= write_u32_both(rc, rrc, kOffCinDof,          g_origPostFx.cinDof);
    changed |= write_u32_both(rc, rrc, kOffMotionBlur,      g_origPostFx.motionBlur);

    write_u32_if_changed(g_fc3Base + kRvaGfxDisableDof,        g_origPostFx.gDisableDof);
    write_u32_if_changed(g_fc3Base + kRvaGfxDisableMotionBlur, g_origPostFx.gDisableMBlur);
    write_u32_if_changed(g_fc3Base + kRvaGfxDisableWaterRefl,  g_origPostFx.gDisableWater);

    if (changed)
        notify_renderer_config_dirty(rc, rp);
}

static void restore_ao_baseline(uintptr_t rc, uintptr_t rp, uintptr_t rrc)
{
    bool changed = false;
    if (g_origAo.rcValid && rc != 0)
    {
        changed |= write_u32_both(rc, rrc, kOffSsao,        g_origAo.ssao);
        changed |= write_u32_both(rc, rrc, kOffSsaoLevel,   g_origAo.ssaoLevel);
        changed |= write_f32_both(rc, rrc, kOffSsaoMaxDist, g_origAo.ssaoMaxDist);
        write_u32_if_changed(g_fc3Base + kRvaGfxEnableSsao, g_origAo.gEnableSsao);
    }

    if (g_origAo.envValid)
    {
        uintptr_t envState = get_render_world_env_state();
        uintptr_t ws       = get_render_world_settings();
        if (envState != 0)
        {
            write_f32_if_changed(envState + kEnvOffSsaoAttenDist,      g_origAo.ssaoAttenDist);
            write_f32_if_changed(envState + kEnvOffSsaoStrength,       g_origAo.ssaoStrength);
            write_f32_if_changed(envState + kEnvOffHbaoRadius,         g_origAo.hbaoRadius);
            write_f32_if_changed(envState + kEnvOffHbaoMaxPixelRadius, g_origAo.hbaoMaxPx);
            write_f32_if_changed(envState + kEnvOffHbaoAngleBias,      g_origAo.hbaoAngleBias);
            write_f32_if_changed(envState + kEnvOffHbaoStrength,       g_origAo.hbaoStrength);
        }
        if (ws != 0)
        {
            write_f32_if_changed(ws + kWsOffSsaoAttenDist,      g_origAo.ssaoAttenDist);
            write_f32_if_changed(ws + kWsOffSsaoStrength,       g_origAo.ssaoStrength);
            write_f32_if_changed(ws + kWsOffHbaoRadius,         g_origAo.hbaoRadius);
            write_f32_if_changed(ws + kWsOffHbaoMaxPixelRadius, g_origAo.hbaoMaxPx);
            write_f32_if_changed(ws + kWsOffHbaoAngleBias,      g_origAo.hbaoAngleBias);
            write_f32_if_changed(ws + kWsOffHbaoStrength,       g_origAo.hbaoStrength);
        }
    }

    if (changed && rc != 0)
        notify_renderer_config_dirty(rc, rp);
}

static void restore_shadow_baseline(uintptr_t rc, uintptr_t rp, uintptr_t rrc)
{
    if (!g_origShadow.valid || rc == 0) return;
    bool changed = false;
    changed |= write_u32_both(rc, rrc, kOffCascadedShadowSize,   g_origShadow.shadowMapSize);
    changed |= write_f32_both(rc, rrc, kOffSunShadowRange0,      g_origShadow.range0);
    changed |= write_f32_both(rc, rrc, kOffSunShadowRange1,      g_origShadow.range1);
    changed |= write_f32_both(rc, rrc, kOffSunShadowRange2,      g_origShadow.range2);
    changed |= write_f32_both(rc, rrc, kOffSunShadowFadeRange,   g_origShadow.fadeRange);
    changed |= write_u32_both(rc, rrc, kOffDisableShadowNight,   g_origShadow.disableShadowNight);
    changed |= write_u32_both(rc, rrc, kOffSoftShadows,          g_origShadow.softShadows);
    changed |= write_u32_both(rc, rrc, kOffEnablePcss,           g_origShadow.enablePcss);
    changed |= write_u32_both(rc, rrc, kOffSdsm,                 g_origShadow.sdsm);
    changed |= write_u32_both(rc, rrc, kOffForceLeafSingleSlice, g_origShadow.forceLeafSingleSlice);
    changed |= write_f32_both(rc, rrc, kOffTreeLeafShadowDist,   g_origShadow.treeLeafShadowDist);
    changed |= write_f32_both(rc, rrc, kOffTreeMinSizeShadow,    g_origShadow.treeMinSizeShadow);
    changed |= write_f32_both(rc, rrc, kOffClusterMinSizeShadow, g_origShadow.clusterMinSizeShadow);
    changed |= write_f32_both(rc, rrc, kOffSceneMinSizeShadow,   g_origShadow.sceneMinSizeShadow);
    changed |= write_f32_both(rc, rrc, kOffDepthBiasCsm0,        g_origShadow.depthBiasCsm0);
    changed |= write_f32_both(rc, rrc, kOffDepthBiasCsm0Pcss,    g_origShadow.depthBiasCsm0Pcss);
    changed |= write_f32_both(rc, rrc, kOffSlopeBiasCsm0,        g_origShadow.slopeBiasCsm0);
    changed |= write_f32_both(rc, rrc, kOffDepthBiasCsm1,        g_origShadow.depthBiasCsm1);
    changed |= write_f32_both(rc, rrc, kOffDepthBiasCsm1Pcss,    g_origShadow.depthBiasCsm1Pcss);
    changed |= write_f32_both(rc, rrc, kOffSlopeBiasCsm1,        g_origShadow.slopeBiasCsm1);
    changed |= write_f32_both(rc, rrc, kOffDepthBiasCsm2,        g_origShadow.depthBiasCsm2);
    changed |= write_f32_both(rc, rrc, kOffDepthBiasCsm2Pcss,    g_origShadow.depthBiasCsm2Pcss);
    changed |= write_f32_both(rc, rrc, kOffSlopeBiasCsm2,        g_origShadow.slopeBiasCsm2);
    changed |= write_f32_both(rc, rrc, kOffLongRangeShadowBlend, g_origShadow.longRangeShadowBlend);

    write_u32_if_changed(g_fc3Base + kRvaGfxForceLastLodCsm,   g_origShadow.gForceLastLodCsm);
    write_u32_if_changed(g_fc3Base + kRvaGfxHighEndBlurShadow, g_origShadow.gHighEndBlurShadow);

    if (changed)
        notify_renderer_config_dirty(rc, rp);
}

static void restore_lod_baseline(uintptr_t rc, uintptr_t rp, uintptr_t rrc)
{
    if (!g_origLod.valid || rc == 0) return;
    bool changed = false;
    changed |= write_f32_both(rc, rrc, kOffLodScale,          g_origLod.lodScale);
    changed |= write_f32_both(rc, rrc, kOffKillLodScale,      g_origLod.killLodScale);
    changed |= write_f32_both(rc, rrc, kOffRealTreesLodScale, g_origLod.realTreesLod);
    changed |= write_f32_both(rc, rrc, kOffClustersLodScale,  g_origLod.clustersLod);
    changed |= write_f32_both(rc, rrc, kOffTerrainLodScale,   g_origLod.terrainLod);
    changed |= write_f32_both(rc, rrc, kOffTerrainDetailDist, g_origLod.terrainDist);

    write_u32_if_changed(g_fc3Base + kRvaGfxDisableObjDither, g_origLod.disableObjDither);
    write_u32_if_changed(g_fc3Base + kRvaGfxDisableClsDither, g_origLod.disableClsDither);

    if (changed)
        notify_renderer_config_dirty(rc, rp);
}

static void apply_graphics_live(bool forceSync = false)
{
    if (!verify_fc3_dll()) return;
    uintptr_t rc = get_render_config();
    if (rc == 0) return;

    uintptr_t rp  = get_render_pipeline();
    uintptr_t rrc = get_renderer_config_copy(rp);
    g_livePipelineFound = (rrc != 0);

    bool rcChanged = false;

    // --- Section 1: Anti-Aliasing & Post-FX ---
    if (g_cfg.enablePostFx)
    {
        if (!g_origPostFx.valid)
            snapshot_postfx_baseline(rc);

        uint32_t wantFxaa     = static_cast<uint32_t>(clamp_int(g_cfg.fxaaLevel, 0, 2));
        uint32_t wantPostTier = (wantFxaa > 0) ? 2u : g_origPostFx.postFxLevel;
        uint32_t wantDepthDs  = (wantFxaa > 0) ? 0u : g_origPostFx.depthDownsample;
        uint32_t wantA2c      = (g_cfg.alphaToCoverageMode >= 0)
            ? static_cast<uint32_t>(clamp_int(g_cfg.alphaToCoverageMode, 0, 2))
            : g_origPostFx.alphaToCoverage;
        uint32_t wantGameDof  = g_cfg.disableGameDof ? 0u : 1u;
        uint32_t wantCinDof   = g_cfg.disableCinDof  ? 0u : 1u;
        uint32_t wantMBlur    = g_cfg.disableMotionBlur ? 0u : 1u;

        rcChanged |= write_u32_both(rc, rrc, kOffPostFxLevel,     wantPostTier);
        rcChanged |= write_u32_both(rc, rrc, kOffDepthDownsample, wantDepthDs);
        rcChanged |= write_u32_both(rc, rrc, kOffFxaaLevel,       wantFxaa);
        rcChanged |= write_u32_both(rc, rrc, kOffAlphaToCoverage, wantA2c);
        rcChanged |= write_u32_both(rc, rrc, kOffGameDof,         wantGameDof);
        rcChanged |= write_u32_both(rc, rrc, kOffCinDof,          wantCinDof);
        rcChanged |= write_u32_both(rc, rrc, kOffMotionBlur,      wantMBlur);

        // Global kill-switches: only set gfx_disable_dof=1 when BOTH DOF toggles are disabled
        // so Gameplay DOF and Cinematic DOF remain independently controllable.
        uint32_t globalKillDof   = (g_cfg.disableGameDof && g_cfg.disableCinDof) ? 1u : 0u;
        uint32_t globalKillMBlur = g_cfg.disableMotionBlur ? 1u : 0u;
        uint32_t globalKillWater = g_cfg.waterReflections  ? 0u : 1u;

        write_u32_if_changed(g_fc3Base + kRvaGfxDisableDof,        globalKillDof);
        write_u32_if_changed(g_fc3Base + kRvaGfxDisableMotionBlur, globalKillMBlur);
        write_u32_if_changed(g_fc3Base + kRvaGfxDisableWaterRefl,  globalKillWater);

        g_postFxWasEnabled = true;
    }
    else
    {
        if (g_postFxWasEnabled)
        {
            restore_postfx_baseline(rc, rp, rrc);
            g_postFxWasEnabled = false;
        }
        else
        {
            // Keep baseline fresh if user changes in-game Video settings while overrides are OFF
            snapshot_postfx_baseline(rc);
        }
    }

    // --- Section 2: Ambient Occlusion (SSAO / HBAO / HDAO) ---
    uintptr_t envState = get_render_world_env_state();
    uintptr_t ws       = get_render_world_settings();
    g_liveWorldEnvFound = (envState != 0 || ws != 0);

    if (g_cfg.enableAo)
    {
        if (!g_origAo.rcValid)
            snapshot_ao_rc_baseline(rc);
        if (!g_origAo.envValid && g_liveWorldEnvFound)
            snapshot_ao_env_baseline(envState, ws);

        uint32_t wantMethod = static_cast<uint32_t>(clamp_int(g_cfg.aoMethod, 0, 6));
        uint32_t wantOn     = (wantMethod > 0) ? 1u : 0u;
        float    wantDist   = clamp_flt(g_cfg.aoMaxDistance, 20.0f, 200.0f);

        rcChanged |= write_u32_both(rc, rrc, kOffSsao,        wantOn);
        rcChanged |= write_u32_both(rc, rrc, kOffSsaoLevel,   wantMethod);
        rcChanged |= write_f32_both(rc, rrc, kOffSsaoMaxDist, wantDist);
        write_u32_if_changed(g_fc3Base + kRvaGfxEnableSsao, wantOn);

        float wantHbaoRad   = clamp_flt(g_cfg.hbaoRadius, 0.5f, 15.0f);
        float wantHbaoMaxPx = clamp_flt(g_cfg.hbaoMaxPixelRadius, 8.0f, 128.0f);
        float wantHbaoBias  = clamp_flt(g_cfg.hbaoAngleBias, 0.0f, 45.0f);
        float wantHbaoStr   = clamp_flt(g_cfg.hbaoStrength, 0.0f, 6.0f);
        float wantSsaoAtten = clamp_flt(g_cfg.ssaoAttenDist, 1.0f, 20.0f);
        float wantSsaoStr   = clamp_flt(g_cfg.ssaoStrength, 0.0f, 15.0f);

        if (envState != 0)
        {
            write_f32_if_changed(envState + kEnvOffSsaoAttenDist,      wantSsaoAtten);
            write_f32_if_changed(envState + kEnvOffSsaoStrength,       wantSsaoStr);
            write_f32_if_changed(envState + kEnvOffHbaoRadius,         wantHbaoRad);
            write_f32_if_changed(envState + kEnvOffHbaoMaxPixelRadius, wantHbaoMaxPx);
            write_f32_if_changed(envState + kEnvOffHbaoAngleBias,      wantHbaoBias);
            write_f32_if_changed(envState + kEnvOffHbaoStrength,       wantHbaoStr);
        }
        if (ws != 0)
        {
            write_f32_if_changed(ws + kWsOffSsaoAttenDist,      wantSsaoAtten);
            write_f32_if_changed(ws + kWsOffSsaoStrength,       wantSsaoStr);
            write_f32_if_changed(ws + kWsOffHbaoRadius,         wantHbaoRad);
            write_f32_if_changed(ws + kWsOffHbaoMaxPixelRadius, wantHbaoMaxPx);
            write_f32_if_changed(ws + kWsOffHbaoAngleBias,      wantHbaoBias);
            write_f32_if_changed(ws + kWsOffHbaoStrength,       wantHbaoStr);
        }

        g_aoWasEnabled = true;
    }
    else
    {
        if (g_aoWasEnabled)
        {
            restore_ao_baseline(rc, rp, rrc);
            g_aoWasEnabled = false;
        }
        else
        {
            snapshot_ao_rc_baseline(rc);
            if (g_liveWorldEnvFound)
                snapshot_ao_env_baseline(envState, ws);
        }
    }

    // --- Section 2: Shadows & Anti-Flicker Quality ---
    if (g_cfg.enableShadows)
    {
        if (!g_origShadow.valid)
            snapshot_shadow_baseline(rc);

        uint32_t wantSize = static_cast<uint32_t>(snap_shadow_res(g_cfg.shadowMapSize));
        float r0   = clamp_flt(g_cfg.shadowRange0, 4.0f, 40.0f);
        float r1   = clamp_flt(g_cfg.shadowRange1, r0 + 4.0f, 120.0f);
        float r2   = clamp_flt(g_cfg.shadowRange2, r1 + 10.0f, 300.0f);
        float fade = clamp_flt(g_cfg.shadowFadeRange, 5.0f, std::min(120.0f, r2 * 0.6f));

        float db0 = clamp_flt(g_cfg.depthBiasCsm0, 0.0001f, 0.0050f);
        float db1 = clamp_flt(g_cfg.depthBiasCsm1, 0.0001f, 0.0050f);
        float db2 = clamp_flt(g_cfg.depthBiasCsm2, 0.0001f, 0.0050f);
        float sb0 = clamp_flt(g_cfg.slopeBiasCsm0, 1.0f, 12.0f);
        float sb1 = clamp_flt(g_cfg.slopeBiasCsm1, 1.0f, 12.0f);
        float sb2 = clamp_flt(g_cfg.slopeBiasCsm2, 1.0f, 12.0f);

        rcChanged |= write_u32_both(rc, rrc, kOffCascadedShadowSize,   wantSize);
        rcChanged |= write_f32_both(rc, rrc, kOffSunShadowRange0,      r0);
        rcChanged |= write_f32_both(rc, rrc, kOffSunShadowRange1,      r1);
        rcChanged |= write_f32_both(rc, rrc, kOffSunShadowRange2,      r2);
        rcChanged |= write_f32_both(rc, rrc, kOffSunShadowFadeRange,   fade);
        rcChanged |= write_u32_both(rc, rrc, kOffDisableShadowNight,   1u);
        rcChanged |= write_u32_both(rc, rrc, kOffSoftShadows,          g_cfg.softShadows ? 1u : 0u);
        rcChanged |= write_u32_both(rc, rrc, kOffEnablePcss,           g_cfg.enablePcss ? 1u : 0u);
        rcChanged |= write_u32_both(rc, rrc, kOffSdsm,                 g_cfg.enableSdsm ? 1u : 0u);
        rcChanged |= write_u32_both(rc, rrc, kOffForceLeafSingleSlice, g_cfg.forceLeafSingleSlice ? 1u : 0u);
        rcChanged |= write_f32_both(rc, rrc, kOffTreeLeafShadowDist,   clamp_flt(g_cfg.treeLeafShadowDist, 0.0f, 1000.0f));
        rcChanged |= write_f32_both(rc, rrc, kOffTreeMinSizeShadow,    clamp_flt(g_cfg.treeMinSizeShadow, 0.25f, 5.0f));
        rcChanged |= write_f32_both(rc, rrc, kOffClusterMinSizeShadow, clamp_flt(g_cfg.clusterMinSizeShadow, 0.25f, 5.0f));
        rcChanged |= write_f32_both(rc, rrc, kOffSceneMinSizeShadow,   clamp_flt(g_cfg.sceneMinSizeShadow, 0.25f, 5.0f));
        rcChanged |= write_f32_both(rc, rrc, kOffDepthBiasCsm0,        db0);
        rcChanged |= write_f32_both(rc, rrc, kOffDepthBiasCsm0Pcss,    db0);
        rcChanged |= write_f32_both(rc, rrc, kOffSlopeBiasCsm0,        sb0);
        rcChanged |= write_f32_both(rc, rrc, kOffDepthBiasCsm1,        db1);
        rcChanged |= write_f32_both(rc, rrc, kOffDepthBiasCsm1Pcss,    db1);
        rcChanged |= write_f32_both(rc, rrc, kOffSlopeBiasCsm1,        sb1);
        rcChanged |= write_f32_both(rc, rrc, kOffDepthBiasCsm2,        db2);
        rcChanged |= write_f32_both(rc, rrc, kOffDepthBiasCsm2Pcss,    db2);
        rcChanged |= write_f32_both(rc, rrc, kOffSlopeBiasCsm2,        sb2);
        rcChanged |= write_f32_both(rc, rrc, kOffLongRangeShadowBlend, clamp_flt(g_cfg.longRangeShadowBlend, 0.0f, 1.5f));

        write_u32_if_changed(g_fc3Base + kRvaGfxForceLastLodCsm,   g_cfg.forceLastLodFarCascade ? 1u : 0u);
        write_u32_if_changed(g_fc3Base + kRvaGfxHighEndBlurShadow, g_cfg.highEndBlurShadow ? 1u : 0u);

        g_shadowsWasEnabled = true;
    }
    else
    {
        if (g_shadowsWasEnabled)
        {
            restore_shadow_baseline(rc, rp, rrc);
            g_shadowsWasEnabled = false;
        }
        else
        {
            snapshot_shadow_baseline(rc);
        }
    }

    // --- Section 3: LOD & Draw Distance ---
    if (g_cfg.enableLod)
    {
        if (!g_origLod.valid)
            snapshot_lod_baseline(rc);

        rcChanged |= write_f32_both(rc, rrc, kOffLodScale,          clamp_flt(g_cfg.lodScale, 0.10f, 2.00f));
        rcChanged |= write_f32_both(rc, rrc, kOffKillLodScale,      clamp_flt(g_cfg.killLodScale, 0.10f, 2.00f));
        rcChanged |= write_f32_both(rc, rrc, kOffRealTreesLodScale, clamp_flt(g_cfg.realTreesLodScale, 0.10f, 2.00f));
        rcChanged |= write_f32_both(rc, rrc, kOffClustersLodScale,  clamp_flt(g_cfg.clustersLodScale, 0.10f, 2.00f));
        rcChanged |= write_f32_both(rc, rrc, kOffTerrainLodScale,   clamp_flt(g_cfg.terrainLodScale, 0.10f, 2.00f));
        rcChanged |= write_f32_both(rc, rrc, kOffTerrainDetailDist, clamp_flt(g_cfg.terrainDetailDist, 100.0f, 1500.0f));

        write_u32_if_changed(g_fc3Base + kRvaGfxDisableObjDither, g_cfg.disableObjDither ? 1u : 0u);
        write_u32_if_changed(g_fc3Base + kRvaGfxDisableClsDither, g_cfg.disableClsDither ? 1u : 0u);

        g_lodWasEnabled = true;
    }
    else
    {
        if (g_lodWasEnabled)
        {
            restore_lod_baseline(rc, rp, rrc);
            g_lodWasEnabled = false;
        }
        else
        {
            snapshot_lod_baseline(rc);
        }
    }

    // --- Section 4: D3D11 Multithreaded Rendering (live per-frame) ---
    if (!g_origMtValid && is_valid_read_ptr(rc + kOffD3D11MtRendering, 4))
    {
        g_origMtRendering = *reinterpret_cast<const uint32_t *>(rc + kOffD3D11MtRendering);
        g_origMtValid     = true;
    }
    if (g_cfg.mtRenderingMode >= 0)
    {
        uint32_t wantMt = (g_cfg.mtRenderingMode != 0) ? 1u : 0u;
        rcChanged |= write_u32_both(rc, rrc, kOffD3D11MtRendering, wantMt);
        g_mtWasOverridden = true;
    }
    else if (g_mtWasOverridden && g_origMtValid)
    {
        rcChanged |= write_u32_both(rc, rrc, kOffD3D11MtRendering, g_origMtRendering);
        g_mtWasOverridden = false;
    }

    if (rcChanged || forceSync)
        notify_renderer_config_dirty(rc, rp);

    // Update live readouts from the renderer's active config copy when available
    uintptr_t srcCfg    = (rrc != 0) ? rrc : rc;
    uint32_t mtCfgVal   = is_valid_read_ptr(rc + kOffD3D11MtRendering, 4)
        ? *reinterpret_cast<const uint32_t *>(rc + kOffD3D11MtRendering) : 0u;
    g_liveMtActive      = is_valid_read_ptr(g_fc3Base + kRvaGfxD3D11MtActive, 1)
        ? (*reinterpret_cast<const uint8_t *>(g_fc3Base + kRvaGfxD3D11MtActive) != 0)
        : (mtCfgVal != 0);
    g_livePostFxTier    = *reinterpret_cast<const uint32_t *>(srcCfg + kOffPostFxLevel);
    g_liveFxaaLevel     = *reinterpret_cast<const uint32_t *>(srcCfg + kOffFxaaLevel);
    g_liveMsaaLevel     = *reinterpret_cast<const uint32_t *>(rc + kOffMsaaLevel);
    g_liveA2cLevel      = *reinterpret_cast<const uint32_t *>(rc + kOffAlphaToCoverage);
    uint32_t gEnSsao    = is_valid_read_ptr(g_fc3Base + kRvaGfxEnableSsao, 4)
        ? *reinterpret_cast<const uint32_t *>(g_fc3Base + kRvaGfxEnableSsao) : 1u;
    uint32_t postSsao   = *reinterpret_cast<const uint32_t *>(srcCfg + kOffSsao);
    g_liveAoEffective   = (gEnSsao != 0 && postSsao != 0)
        ? *reinterpret_cast<const uint32_t *>(srcCfg + kOffSsaoLevel) : 0u;
    g_liveShadowSize    = *reinterpret_cast<const uint32_t *>(srcCfg + kOffCascadedShadowSize);
    g_liveShadowRange2  = *reinterpret_cast<const float *>(srcCfg + kOffSunShadowRange2);
    g_liveLodScale      = *reinterpret_cast<const float *>(srcCfg + kOffLodScale);
    g_liveKillLodScale  = *reinterpret_cast<const float *>(srcCfg + kOffKillLodScale);
    g_liveFxaaGpuActive = (g_liveFxaaLevel > 0) && is_fxaa_gpu_pass_initialized(rp);
}

static void on_present(reshade::api::command_queue *, reshade::api::swapchain *,
                       const reshade::api::rect *, const reshade::api::rect *,
                       uint32_t, const reshade::api::rect *)
{
    apply_graphics_live(false);
    sync_mem_hud_overlay();
    update_memory_stats(1000u, false);
}

// ============================================================================
// INI Persistence (bin\GraphicsMod.ini & bin\GraphicsPresets.ini)
// ============================================================================
static void init_paths(HMODULE hMod)
{
    char buf[MAX_PATH] = {};
    DWORD len = GetModuleFileNameA(hMod, buf, MAX_PATH);
    std::string dir;
    if (len > 0 && len < MAX_PATH)
    {
        std::string full(buf, len);
        size_t pos = full.find_last_of("\\/");
        if (pos != std::string::npos)
            dir = full.substr(0, pos + 1);
    }
    g_iniPath     = dir + "GraphicsMod.ini";
    g_presetsPath = dir + "GraphicsPresets.ini";
}

static bool parse_bool(const char *val, bool def)
{
    if (!val || !*val) return def;
    if (_stricmp(val, "1") == 0 || _stricmp(val, "true") == 0 || _stricmp(val, "yes") == 0) return true;
    if (_stricmp(val, "0") == 0 || _stricmp(val, "false") == 0 || _stricmp(val, "no") == 0) return false;
    return def;
}

static float parse_float(const char *val, float def)
{
    if (!val || !*val) return def;
    char *end = nullptr;
    float f = strtof(val, &end);
    return (end != val && std::isfinite(f)) ? f : def;
}

static int parse_int(const char *val, int def)
{
    if (!val || !*val) return def;
    char *end = nullptr;
    long v = strtol(val, &end, 10);
    return (end != val) ? static_cast<int>(v) : def;
}

static uint32_t parse_hex_u32(const char *val, uint32_t def)
{
    if (!val || !*val) return def;
    char *end = nullptr;
    unsigned long v = strtoul(val, &end, 0);
    return (end != val) ? static_cast<uint32_t>(v) : def;
}

static void trim_inplace(std::string &s)
{
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) { s.clear(); return; }
    size_t b = s.find_last_not_of(" \t\r\n");
    s = s.substr(a, b - a + 1);
}

static void apply_kv_to_config(GraphicsConfig &c, const std::string &k, const std::string &v)
{
    if (k == "EnablePostFxOverrides")        c.enablePostFx        = parse_bool(v.c_str(), c.enablePostFx);
    else if (k == "FXAALevel")               c.fxaaLevel           = clamp_int(parse_int(v.c_str(), c.fxaaLevel), 0, 2);
    else if (k == "AlphaToCoverage")         c.alphaToCoverageMode = clamp_int(parse_int(v.c_str(), c.alphaToCoverageMode), -1, 2);
    else if (k == "DisableGameDOF")          c.disableGameDof      = parse_bool(v.c_str(), c.disableGameDof);
    else if (k == "DisableCinematicDOF")     c.disableCinDof       = parse_bool(v.c_str(), c.disableCinDof);
    else if (k == "DisableMotionBlur")       c.disableMotionBlur   = parse_bool(v.c_str(), c.disableMotionBlur);
    else if (k == "WaterReflections")        c.waterReflections    = parse_bool(v.c_str(), c.waterReflections);

    else if (k == "EnableAoOverrides")       c.enableAo            = parse_bool(v.c_str(), c.enableAo);
    else if (k == "AOMethod")                c.aoMethod            = clamp_int(parse_int(v.c_str(), c.aoMethod), 0, 6);
    else if (k == "AOMaxDistance")           c.aoMaxDistance       = clamp_flt(parse_float(v.c_str(), c.aoMaxDistance), 20.0f, 200.0f);
    else if (k == "HBAORadius")              c.hbaoRadius          = clamp_flt(parse_float(v.c_str(), c.hbaoRadius), 0.5f, 15.0f);
    else if (k == "HBAOMaxPixelRadius")      c.hbaoMaxPixelRadius  = clamp_flt(parse_float(v.c_str(), c.hbaoMaxPixelRadius), 8.0f, 128.0f);
    else if (k == "HBAOAngleBias")           c.hbaoAngleBias       = clamp_flt(parse_float(v.c_str(), c.hbaoAngleBias), 0.0f, 45.0f);
    else if (k == "HBAOStrength")            c.hbaoStrength        = clamp_flt(parse_float(v.c_str(), c.hbaoStrength), 0.0f, 6.0f);
    else if (k == "SSAOAttenuationDist")     c.ssaoAttenDist       = clamp_flt(parse_float(v.c_str(), c.ssaoAttenDist), 1.0f, 20.0f);
    else if (k == "SSAOStrength")            c.ssaoStrength        = clamp_flt(parse_float(v.c_str(), c.ssaoStrength), 0.0f, 15.0f);
    // Legacy v1.1/v1.2 key compatibility
    else if (k == "SSAO") { if (!parse_bool(v.c_str(), true)) c.aoMethod = 0; }
    else if (k == "SSAOMaxDistance")         c.aoMaxDistance       = clamp_flt(parse_float(v.c_str(), c.aoMaxDistance), 20.0f, 200.0f);

    else if (k == "EnableShadowOverrides")   c.enableShadows          = parse_bool(v.c_str(), c.enableShadows);
    else if (k == "ShadowMapSize")           c.shadowMapSize          = snap_shadow_res(parse_int(v.c_str(), c.shadowMapSize));
    else if (k == "ShadowRange0")            c.shadowRange0           = clamp_flt(parse_float(v.c_str(), c.shadowRange0), 4.0f, 40.0f);
    else if (k == "ShadowRange1")            c.shadowRange1           = clamp_flt(parse_float(v.c_str(), c.shadowRange1), 12.0f, 120.0f);
    else if (k == "ShadowRange2")            c.shadowRange2           = clamp_flt(parse_float(v.c_str(), c.shadowRange2), 30.0f, 300.0f);
    else if (k == "ShadowFadeRange")         c.shadowFadeRange        = clamp_flt(parse_float(v.c_str(), c.shadowFadeRange), 5.0f, 120.0f);
    else if (k == "SoftShadows")             c.softShadows            = parse_bool(v.c_str(), c.softShadows);
    else if (k == "EnablePCSS")              c.enablePcss             = parse_bool(v.c_str(), c.enablePcss);
    else if (k == "EnableSDSM")              c.enableSdsm             = parse_bool(v.c_str(), c.enableSdsm);
    else if (k == "HighEndBlurShadow")       c.highEndBlurShadow      = parse_bool(v.c_str(), c.highEndBlurShadow);
    else if (k == "ForceLastLodFarCascade")  c.forceLastLodFarCascade = parse_bool(v.c_str(), c.forceLastLodFarCascade);
    else if (k == "ForceLeafSingleSlice")    c.forceLeafSingleSlice   = parse_bool(v.c_str(), c.forceLeafSingleSlice);
    else if (k == "TreeLeafShadowDist")      c.treeLeafShadowDist     = clamp_flt(parse_float(v.c_str(), c.treeLeafShadowDist), 0.0f, 1000.0f);
    else if (k == "TreeMinSizeShadow")       c.treeMinSizeShadow      = clamp_flt(parse_float(v.c_str(), c.treeMinSizeShadow), 0.25f, 5.0f);
    else if (k == "ClusterMinSizeShadow")    c.clusterMinSizeShadow   = clamp_flt(parse_float(v.c_str(), c.clusterMinSizeShadow), 0.25f, 5.0f);
    else if (k == "SceneMinSizeShadow")      c.sceneMinSizeShadow     = clamp_flt(parse_float(v.c_str(), c.sceneMinSizeShadow), 0.25f, 5.0f);
    else if (k == "DepthBiasCSM0")           c.depthBiasCsm0          = clamp_flt(parse_float(v.c_str(), c.depthBiasCsm0), 0.0001f, 0.0050f);
    else if (k == "DepthBiasCSM1")           c.depthBiasCsm1          = clamp_flt(parse_float(v.c_str(), c.depthBiasCsm1), 0.0001f, 0.0050f);
    else if (k == "DepthBiasCSM2")           c.depthBiasCsm2          = clamp_flt(parse_float(v.c_str(), c.depthBiasCsm2), 0.0001f, 0.0050f);
    else if (k == "SlopeBiasCSM0")           c.slopeBiasCsm0          = clamp_flt(parse_float(v.c_str(), c.slopeBiasCsm0), 1.0f, 12.0f);
    else if (k == "SlopeBiasCSM1")           c.slopeBiasCsm1          = clamp_flt(parse_float(v.c_str(), c.slopeBiasCsm1), 1.0f, 12.0f);
    else if (k == "SlopeBiasCSM2")           c.slopeBiasCsm2          = clamp_flt(parse_float(v.c_str(), c.slopeBiasCsm2), 1.0f, 12.0f);
    else if (k == "LongRangeShadowBlend")    c.longRangeShadowBlend   = clamp_flt(parse_float(v.c_str(), c.longRangeShadowBlend), 0.0f, 1.5f);

    else if (k == "EnableLodOverrides") c.enableLod         = parse_bool(v.c_str(), c.enableLod);
    else if (k == "LodScale")           c.lodScale          = clamp_flt(parse_float(v.c_str(), c.lodScale), 0.10f, 2.00f);
    else if (k == "KillLodScale")       c.killLodScale      = clamp_flt(parse_float(v.c_str(), c.killLodScale), 0.10f, 2.00f);
    else if (k == "RealTreesLodScale")  c.realTreesLodScale = clamp_flt(parse_float(v.c_str(), c.realTreesLodScale), 0.10f, 2.00f);
    else if (k == "ClustersLodScale")   c.clustersLodScale  = clamp_flt(parse_float(v.c_str(), c.clustersLodScale), 0.10f, 2.00f);
    else if (k == "TerrainLodScale")    c.terrainLodScale   = clamp_flt(parse_float(v.c_str(), c.terrainLodScale), 0.10f, 2.00f);
    else if (k == "TerrainDetailDist")  c.terrainDetailDist = clamp_flt(parse_float(v.c_str(), c.terrainDetailDist), 100.0f, 1500.0f);
    else if (k == "DisableObjDither")   c.disableObjDither  = parse_bool(v.c_str(), c.disableObjDither);
    else if (k == "DisableClsDither")   c.disableClsDither  = parse_bool(v.c_str(), c.disableClsDither);

    else if (k == "AffinityMode")                c.affinityMode      = clamp_int(parse_int(v.c_str(), c.affinityMode), 0, 8);
    else if (k == "CustomAffinityMask")          c.customMask        = parse_hex_u32(v.c_str(), c.customMask);
    else if (k == "ProcessPriority")             c.processPriority   = clamp_int(parse_int(v.c_str(), c.processPriority), 0, 2);
    else if (k == "D3D11MultithreadedRendering") c.mtRenderingMode   = clamp_int(parse_int(v.c_str(), c.mtRenderingMode), -1, 1);
    else if (k == "SkipIntro")                   c.skipIntro         = parse_bool(v.c_str(), c.skipIntro);

    else if (k == "ShowMemoryHud")               c.showMemHud        = parse_bool(v.c_str(), c.showMemHud);
    else if (k == "ShowVramInHud")               c.showVramInHud     = parse_bool(v.c_str(), c.showVramInHud);
}

static void load_config_from_ini()
{
    FILE *f = fopen(g_iniPath.c_str(), "r");
    if (!f) return;

    char line[512];
    while (fgets(line, sizeof(line), f))
    {
        std::string s(line);
        trim_inplace(s);
        if (s.empty() || s[0] == ';' || s[0] == '#' || s[0] == '[') continue;
        size_t eq = s.find('=');
        if (eq == std::string::npos) continue;
        std::string k = s.substr(0, eq);
        std::string v = s.substr(eq + 1);
        trim_inplace(k);
        trim_inplace(v);
        if (k == "AutoApply")
            g_autoApply = parse_bool(v.c_str(), g_autoApply);
        else
            apply_kv_to_config(g_cfg, k, v);
    }
    fclose(f);
}

static void save_config_to_ini(const char *msg = nullptr)
{
    FILE *f = fopen(g_iniPath.c_str(), "w");
    if (!f)
    {
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Failed to write GraphicsMod.ini");
        return;
    }

    fprintf(f, "; Far Cry 3 - Graphics & Performance Control (ReShade Add-on)\n");
    fprintf(f, "; Saved automatically when Auto-Apply is checked or Save is clicked.\n\n");

    fprintf(f, "[PostFX]\n");
    fprintf(f, "EnablePostFxOverrides=%d\n", g_cfg.enablePostFx ? 1 : 0);
    fprintf(f, "FXAALevel=%d\n",             g_cfg.fxaaLevel);
    fprintf(f, "AlphaToCoverage=%d\n",       g_cfg.alphaToCoverageMode);
    fprintf(f, "DisableGameDOF=%d\n",        g_cfg.disableGameDof ? 1 : 0);
    fprintf(f, "DisableCinematicDOF=%d\n",   g_cfg.disableCinDof ? 1 : 0);
    fprintf(f, "DisableMotionBlur=%d\n",     g_cfg.disableMotionBlur ? 1 : 0);
    fprintf(f, "WaterReflections=%d\n\n",    g_cfg.waterReflections ? 1 : 0);

    fprintf(f, "[AmbientOcclusion]\n");
    fprintf(f, "EnableAoOverrides=%d\n",     g_cfg.enableAo ? 1 : 0);
    fprintf(f, "AOMethod=%d\n",              g_cfg.aoMethod);
    fprintf(f, "AOMaxDistance=%.1f\n",       g_cfg.aoMaxDistance);
    fprintf(f, "HBAORadius=%.2f\n",          g_cfg.hbaoRadius);
    fprintf(f, "HBAOMaxPixelRadius=%.0f\n",  g_cfg.hbaoMaxPixelRadius);
    fprintf(f, "HBAOAngleBias=%.2f\n",       g_cfg.hbaoAngleBias);
    fprintf(f, "HBAOStrength=%.2f\n",        g_cfg.hbaoStrength);
    fprintf(f, "SSAOAttenuationDist=%.2f\n", g_cfg.ssaoAttenDist);
    fprintf(f, "SSAOStrength=%.2f\n\n",      g_cfg.ssaoStrength);

    fprintf(f, "[Shadows]\n");
    fprintf(f, "EnableShadowOverrides=%d\n",  g_cfg.enableShadows ? 1 : 0);
    fprintf(f, "ShadowMapSize=%d\n",          snap_shadow_res(g_cfg.shadowMapSize));
    fprintf(f, "ShadowRange0=%.0f\n",         g_cfg.shadowRange0);
    fprintf(f, "ShadowRange1=%.0f\n",         g_cfg.shadowRange1);
    fprintf(f, "ShadowRange2=%.0f\n",         g_cfg.shadowRange2);
    fprintf(f, "ShadowFadeRange=%.0f\n",      g_cfg.shadowFadeRange);
    fprintf(f, "SoftShadows=%d\n",            g_cfg.softShadows ? 1 : 0);
    fprintf(f, "EnablePCSS=%d\n",             g_cfg.enablePcss ? 1 : 0);
    fprintf(f, "EnableSDSM=%d\n",             g_cfg.enableSdsm ? 1 : 0);
    fprintf(f, "HighEndBlurShadow=%d\n",      g_cfg.highEndBlurShadow ? 1 : 0);
    fprintf(f, "ForceLastLodFarCascade=%d\n", g_cfg.forceLastLodFarCascade ? 1 : 0);
    fprintf(f, "ForceLeafSingleSlice=%d\n",   g_cfg.forceLeafSingleSlice ? 1 : 0);
    fprintf(f, "TreeLeafShadowDist=%.0f\n",   g_cfg.treeLeafShadowDist);
    fprintf(f, "TreeMinSizeShadow=%.2f\n",    g_cfg.treeMinSizeShadow);
    fprintf(f, "ClusterMinSizeShadow=%.2f\n", g_cfg.clusterMinSizeShadow);
    fprintf(f, "SceneMinSizeShadow=%.2f\n",   g_cfg.sceneMinSizeShadow);
    fprintf(f, "DepthBiasCSM0=%.4f\n",        g_cfg.depthBiasCsm0);
    fprintf(f, "DepthBiasCSM1=%.4f\n",        g_cfg.depthBiasCsm1);
    fprintf(f, "DepthBiasCSM2=%.4f\n",        g_cfg.depthBiasCsm2);
    fprintf(f, "SlopeBiasCSM0=%.1f\n",        g_cfg.slopeBiasCsm0);
    fprintf(f, "SlopeBiasCSM1=%.1f\n",        g_cfg.slopeBiasCsm1);
    fprintf(f, "SlopeBiasCSM2=%.1f\n",        g_cfg.slopeBiasCsm2);
    fprintf(f, "LongRangeShadowBlend=%.2f\n\n", g_cfg.longRangeShadowBlend);

    fprintf(f, "[LOD]\n");
    fprintf(f, "EnableLodOverrides=%d\n",    g_cfg.enableLod ? 1 : 0);
    fprintf(f, "LodScale=%.2f\n",            g_cfg.lodScale);
    fprintf(f, "KillLodScale=%.2f\n",        g_cfg.killLodScale);
    fprintf(f, "RealTreesLodScale=%.2f\n",   g_cfg.realTreesLodScale);
    fprintf(f, "ClustersLodScale=%.2f\n",    g_cfg.clustersLodScale);
    fprintf(f, "TerrainLodScale=%.2f\n",     g_cfg.terrainLodScale);
    fprintf(f, "TerrainDetailDist=%.0f\n",   g_cfg.terrainDetailDist);
    fprintf(f, "DisableObjDither=%d\n",      g_cfg.disableObjDither ? 1 : 0);
    fprintf(f, "DisableClsDither=%d\n\n",    g_cfg.disableClsDither ? 1 : 0);

    fprintf(f, "[CPU]\n");
    fprintf(f, "AffinityMode=%d\n",                 g_cfg.affinityMode);
    fprintf(f, "CustomAffinityMask=0x%08X\n",       g_cfg.customMask);
    fprintf(f, "ProcessPriority=%d\n",              g_cfg.processPriority);
    fprintf(f, "D3D11MultithreadedRendering=%d\n",  g_cfg.mtRenderingMode);
    fprintf(f, "SkipIntro=%d\n\n",                  g_cfg.skipIntro ? 1 : 0);

    fprintf(f, "[MemoryMonitor]\n");
    fprintf(f, "ShowMemoryHud=%d\n",                g_cfg.showMemHud ? 1 : 0);
    fprintf(f, "ShowVramInHud=%d\n\n",              g_cfg.showVramInHud ? 1 : 0);

    fprintf(f, "[UI]\n");
    fprintf(f, "AutoApply=%d\n",             g_autoApply ? 1 : 0);

    fclose(f);
    if (msg)
        snprintf(g_statusMsg, sizeof(g_statusMsg), "%s", msg);
}

static void load_custom_presets()
{
    g_customPresets.clear();
    FILE *f = fopen(g_presetsPath.c_str(), "r");
    if (!f) return;

    CustomPreset *cur = nullptr;
    char line[512];
    while (fgets(line, sizeof(line), f))
    {
        std::string s(line);
        trim_inplace(s);
        if (s.empty() || s[0] == ';' || s[0] == '#') continue;
        if (s.front() == '[' && s.back() == ']' && s.size() > 2)
        {
            CustomPreset p;
            p.name = s.substr(1, s.size() - 2);
            trim_inplace(p.name);
            if (!p.name.empty())
            {
                g_customPresets.push_back(p);
                cur = &g_customPresets.back();
            }
            continue;
        }
        if (!cur) continue;
        size_t eq = s.find('=');
        if (eq == std::string::npos) continue;
        std::string k = s.substr(0, eq);
        std::string v = s.substr(eq + 1);
        trim_inplace(k);
        trim_inplace(v);
        apply_kv_to_config(cur->cfg, k, v);
    }
    fclose(f);
}

static void save_custom_presets()
{
    FILE *f = fopen(g_presetsPath.c_str(), "w");
    if (!f) return;
    fprintf(f, "; Custom Graphics & Performance Profiles\n\n");
    for (const auto &p : g_customPresets)
    {
        fprintf(f, "[%s]\n", p.name.c_str());
        fprintf(f, "EnablePostFxOverrides=%d\n", p.cfg.enablePostFx ? 1 : 0);
        fprintf(f, "FXAALevel=%d\n",             p.cfg.fxaaLevel);
        fprintf(f, "AlphaToCoverage=%d\n",       p.cfg.alphaToCoverageMode);
        fprintf(f, "DisableGameDOF=%d\n",        p.cfg.disableGameDof ? 1 : 0);
        fprintf(f, "DisableCinematicDOF=%d\n",   p.cfg.disableCinDof ? 1 : 0);
        fprintf(f, "DisableMotionBlur=%d\n",     p.cfg.disableMotionBlur ? 1 : 0);
        fprintf(f, "WaterReflections=%d\n",      p.cfg.waterReflections ? 1 : 0);
        fprintf(f, "EnableAoOverrides=%d\n",     p.cfg.enableAo ? 1 : 0);
        fprintf(f, "AOMethod=%d\n",              p.cfg.aoMethod);
        fprintf(f, "AOMaxDistance=%.1f\n",       p.cfg.aoMaxDistance);
        fprintf(f, "HBAORadius=%.2f\n",          p.cfg.hbaoRadius);
        fprintf(f, "HBAOMaxPixelRadius=%.0f\n",  p.cfg.hbaoMaxPixelRadius);
        fprintf(f, "HBAOAngleBias=%.2f\n",       p.cfg.hbaoAngleBias);
        fprintf(f, "HBAOStrength=%.2f\n",        p.cfg.hbaoStrength);
        fprintf(f, "SSAOAttenuationDist=%.2f\n", p.cfg.ssaoAttenDist);
        fprintf(f, "SSAOStrength=%.2f\n",        p.cfg.ssaoStrength);
        fprintf(f, "EnableShadowOverrides=%d\n",  p.cfg.enableShadows ? 1 : 0);
        fprintf(f, "ShadowMapSize=%d\n",          snap_shadow_res(p.cfg.shadowMapSize));
        fprintf(f, "ShadowRange0=%.0f\n",         p.cfg.shadowRange0);
        fprintf(f, "ShadowRange1=%.0f\n",         p.cfg.shadowRange1);
        fprintf(f, "ShadowRange2=%.0f\n",         p.cfg.shadowRange2);
        fprintf(f, "ShadowFadeRange=%.0f\n",      p.cfg.shadowFadeRange);
        fprintf(f, "SoftShadows=%d\n",            p.cfg.softShadows ? 1 : 0);
        fprintf(f, "EnablePCSS=%d\n",             p.cfg.enablePcss ? 1 : 0);
        fprintf(f, "EnableSDSM=%d\n",             p.cfg.enableSdsm ? 1 : 0);
        fprintf(f, "HighEndBlurShadow=%d\n",      p.cfg.highEndBlurShadow ? 1 : 0);
        fprintf(f, "ForceLastLodFarCascade=%d\n", p.cfg.forceLastLodFarCascade ? 1 : 0);
        fprintf(f, "ForceLeafSingleSlice=%d\n",   p.cfg.forceLeafSingleSlice ? 1 : 0);
        fprintf(f, "TreeLeafShadowDist=%.0f\n",   p.cfg.treeLeafShadowDist);
        fprintf(f, "TreeMinSizeShadow=%.2f\n",    p.cfg.treeMinSizeShadow);
        fprintf(f, "ClusterMinSizeShadow=%.2f\n", p.cfg.clusterMinSizeShadow);
        fprintf(f, "SceneMinSizeShadow=%.2f\n",   p.cfg.sceneMinSizeShadow);
        fprintf(f, "DepthBiasCSM0=%.4f\n",        p.cfg.depthBiasCsm0);
        fprintf(f, "DepthBiasCSM1=%.4f\n",        p.cfg.depthBiasCsm1);
        fprintf(f, "DepthBiasCSM2=%.4f\n",        p.cfg.depthBiasCsm2);
        fprintf(f, "SlopeBiasCSM0=%.1f\n",        p.cfg.slopeBiasCsm0);
        fprintf(f, "SlopeBiasCSM1=%.1f\n",        p.cfg.slopeBiasCsm1);
        fprintf(f, "SlopeBiasCSM2=%.1f\n",        p.cfg.slopeBiasCsm2);
        fprintf(f, "LongRangeShadowBlend=%.2f\n", p.cfg.longRangeShadowBlend);
        fprintf(f, "EnableLodOverrides=%d\n",     p.cfg.enableLod ? 1 : 0);
        fprintf(f, "LodScale=%.2f\n",            p.cfg.lodScale);
        fprintf(f, "KillLodScale=%.2f\n",        p.cfg.killLodScale);
        fprintf(f, "RealTreesLodScale=%.2f\n",   p.cfg.realTreesLodScale);
        fprintf(f, "ClustersLodScale=%.2f\n",    p.cfg.clustersLodScale);
        fprintf(f, "TerrainLodScale=%.2f\n",     p.cfg.terrainLodScale);
        fprintf(f, "TerrainDetailDist=%.0f\n",   p.cfg.terrainDetailDist);
        fprintf(f, "DisableObjDither=%d\n",      p.cfg.disableObjDither ? 1 : 0);
        fprintf(f, "DisableClsDither=%d\n",      p.cfg.disableClsDither ? 1 : 0);
        fprintf(f, "AffinityMode=%d\n",                 p.cfg.affinityMode);
        fprintf(f, "CustomAffinityMask=0x%08X\n",       p.cfg.customMask);
        fprintf(f, "ProcessPriority=%d\n",              p.cfg.processPriority);
        fprintf(f, "D3D11MultithreadedRendering=%d\n",  p.cfg.mtRenderingMode);
        fprintf(f, "SkipIntro=%d\n\n",                  p.cfg.skipIntro ? 1 : 0);
    }
    fclose(f);
}

static void apply_builtin_ao_preset(int idx)
{
    if (idx < 0 || idx >= 5) return;
    const auto &p = kAoPresets[idx];
    g_cfg.enableAo           = true;
    g_cfg.aoMethod           = p.aoMethod;
    g_cfg.aoMaxDistance      = p.aoMaxDistance;
    g_cfg.hbaoRadius         = p.hbaoRadius;
    g_cfg.hbaoMaxPixelRadius = p.hbaoMaxPixelRadius;
    g_cfg.hbaoAngleBias      = p.hbaoAngleBias;
    g_cfg.hbaoStrength       = p.hbaoStrength;
    g_cfg.ssaoAttenDist      = p.ssaoAttenDist;
    g_cfg.ssaoStrength       = p.ssaoStrength;
    snprintf(g_statusMsg, sizeof(g_statusMsg), "Loaded AO preset: %s", p.name);
}

static void apply_builtin_shadow_preset(int idx)
{
    if (idx < 0 || idx >= 3) return;
    const auto &p = kShadowPresets[idx];
    g_cfg.enableShadows          = true;
    g_cfg.shadowMapSize          = p.mapSize;
    g_cfg.shadowRange0           = p.r0;
    g_cfg.shadowRange1           = p.r1;
    g_cfg.shadowRange2           = p.r2;
    g_cfg.shadowFadeRange        = p.fade;
    g_cfg.softShadows            = p.softShadows;
    g_cfg.enablePcss             = p.pcss;
    g_cfg.enableSdsm             = p.sdsm;
    g_cfg.highEndBlurShadow      = p.highEndBlur;
    g_cfg.forceLastLodFarCascade = p.forceLastLod;
    g_cfg.forceLeafSingleSlice   = p.leafSingleSlice;
    g_cfg.treeLeafShadowDist     = p.leafShadowDist;
    g_cfg.treeMinSizeShadow      = p.treeMinSize;
    g_cfg.clusterMinSizeShadow   = p.clusterMinSize;
    g_cfg.sceneMinSizeShadow     = p.sceneMinSize;
    g_cfg.depthBiasCsm0          = p.db0;
    g_cfg.depthBiasCsm1          = p.db1;
    g_cfg.depthBiasCsm2          = p.db2;
    g_cfg.slopeBiasCsm0          = p.sb0;
    g_cfg.slopeBiasCsm1          = p.sb1;
    g_cfg.slopeBiasCsm2          = p.sb2;
    g_cfg.longRangeShadowBlend   = p.longRangeBlend;
    snprintf(g_statusMsg, sizeof(g_statusMsg), "Loaded shadow preset: %s", p.name);
}

static void apply_builtin_lod_preset(int idx)
{
    if (idx < 0 || idx >= kNumBuiltinPresets) return;
    const auto &p = kBuiltinPresets[idx];
    g_cfg.enableLod         = p.enableLod;
    g_cfg.lodScale          = p.lodScale;
    g_cfg.killLodScale      = p.killLodScale;
    g_cfg.realTreesLodScale = p.realTreesLodScale;
    g_cfg.clustersLodScale  = p.clustersLodScale;
    g_cfg.terrainLodScale   = p.terrainLodScale;
    g_cfg.terrainDetailDist = p.terrainDetailDist;
    g_cfg.disableObjDither  = p.disableObjDither;
    g_cfg.disableClsDither  = p.disableClsDither;
    snprintf(g_statusMsg, sizeof(g_statusMsg), "Loaded LOD preset: %s", p.name);
}

// ============================================================================
// ReShade Overlay UI (MinGW32 ABI-safe: zero struct-returning ImGui calls)
// ============================================================================
static void draw_panel_contents()
{
    apply_graphics_live(false);

    const ImVec4 colOk     (0.29f, 0.87f, 0.50f, 1.0f);
    const ImVec4 colWarn   (0.96f, 0.62f, 0.05f, 1.0f);
    const ImVec4 colMuted  (0.62f, 0.68f, 0.76f, 1.0f);
    const ImVec4 colAccent (0.18f, 0.83f, 0.75f, 1.0f);

    const float fs      = ImGui::GetFontSize();
    const float uiScale = std::max(1.0f, fs / 13.0f);
    const float winW    = ImGui::GetWindowWidth();
    const float availW  = (winW > 120.0f) ? std::max(280.0f, winW - fs * 2.4f) : (520.0f * uiScale);
    const float sliderW = std::min(240.0f * uiScale, availW * 0.48f);
    const float presetW = std::min(290.0f * uiScale, availW * 0.65f);
    const float col2X   = std::max(275.0f, ImGui::GetFrameHeight() + fs * 18.5f + 28.0f);
    const bool  twoCol  = (availW >= col2X + fs * 15.0f);
    const bool  wideRow = (availW >= 540.0f * uiScale);

    bool dirty    = false;
    bool cpuDirty = false;

    // ------------------------------------------------------------------------
    // Compact Unified Status Bar
    // ------------------------------------------------------------------------
    ImGui::TextColored(colMuted, "Status:");
    ImGui::SameLine();
    if (g_dllVerified)
    {
        uintptr_t rc = get_render_config();
        if (rc != 0)
        {
            static const char *const kFxaaShort[3] = { "Off", "Standard", "High" };
            static const char *const kAoShort[7]   = { "Off", "SSAO", "HBAO PS", "HBAO CS", "HDAO PS", "HDAO CS", "HDAO Blur" };
            const char *fxaaStr = kFxaaShort[clamp_int(static_cast<int>(g_liveFxaaLevel), 0, 2)];
            const char *aoStr   = kAoShort[clamp_int(static_cast<int>(g_liveAoEffective), 0, 6)];
            const char *gpuTag  = (g_liveFxaaLevel > 0)
                ? (g_liveFxaaGpuActive ? " (GPU)" : " (Pending)")
                : "";
            ImGui::TextColored(colOk, g_livePipelineFound ? "Renderer Connected" : "Config Connected");
            if (wideRow) ImGui::SameLine();
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextColored(colMuted, "%sFXAA: %s%s | AO: %s | Shadows: %u (%.0fm) | LOD: %.2f / %.2f",
                               wideRow ? "| " : "", fxaaStr, gpuTag, aoStr, g_liveShadowSize, g_liveShadowRange2, g_liveLodScale, g_liveKillLodScale);
            ImGui::PopTextWrapPos();
        }
        else
        {
            ImGui::TextColored(colWarn, "Waiting for CRenderConfig...");
        }
    }
    else
    {
        ImGui::TextColored(colWarn, "FC3_d3d11.dll (v1.06) not detected");
    }
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(colMuted, "Tip: Ctrl+Click any slider to type an exact value.");
    ImGui::PopTextWrapPos();
    ImGui::Separator();

    // ------------------------------------------------------------------------
    // Profile Bar (Built-in LOD Presets + Custom Saved Profiles)
    // ------------------------------------------------------------------------
    const char *previewName = "Custom / Active";
    if (g_selectedPreset >= 0 && g_selectedPreset < kNumBuiltinPresets)
        previewName = kBuiltinPresets[g_selectedPreset].name;
    else if (g_selectedPreset >= kNumBuiltinPresets &&
             (g_selectedPreset - kNumBuiltinPresets) < static_cast<int>(g_customPresets.size()))
        previewName = g_customPresets[g_selectedPreset - kNumBuiltinPresets].name.c_str();

    ImGui::SetNextItemWidth(presetW);
    if (ImGui::BeginCombo("Profile##gfx_profile_combo", previewName))
    {
        for (int i = 0; i < kNumBuiltinPresets; ++i)
        {
            bool sel = (g_selectedPreset == i);
            if (ImGui::Selectable(kBuiltinPresets[i].name, sel))
            {
                g_selectedPreset = i;
                apply_builtin_lod_preset(i);
                dirty = true;
            }
            if (sel) ImGui::SetItemDefaultFocus();
        }
        if (!g_customPresets.empty())
        {
            ImGui::Separator();
            for (size_t i = 0; i < g_customPresets.size(); ++i)
            {
                int idx = kNumBuiltinPresets + static_cast<int>(i);
                bool sel = (g_selectedPreset == idx);
                char label[128];
                snprintf(label, sizeof(label), "[Custom] %s##cust_gfx_%u", g_customPresets[i].name.c_str(), static_cast<unsigned>(i));
                if (ImGui::Selectable(label, sel))
                {
                    bool keepHud  = g_cfg.showMemHud;
                    bool keepVram = g_cfg.showVramInHud;
                    g_selectedPreset = idx;
                    g_cfg = g_customPresets[i].cfg;
                    g_cfg.showMemHud    = keepHud;
                    g_cfg.showVramInHud = keepVram;
                    apply_skip_intro_patch(g_cfg.skipIntro);
                    dirty = true;
                    cpuDirty = true;
                    snprintf(g_statusMsg, sizeof(g_statusMsg), "Loaded profile: %s", g_customPresets[i].name.c_str());
                }
                if (sel) ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }
    item_tip("Load a built-in LOD preset or a saved custom profile from bin\\GraphicsPresets.ini.");

    if (g_selectedPreset >= kNumBuiltinPresets)
    {
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.68f, 0.22f, 0.20f, 1.0f));
        if (ImGui::Button("Delete##gfx_del_profile"))
        {
            int ci = g_selectedPreset - kNumBuiltinPresets;
            if (ci >= 0 && ci < static_cast<int>(g_customPresets.size()))
            {
                std::string removed = g_customPresets[ci].name;
                g_customPresets.erase(g_customPresets.begin() + ci);
                g_selectedPreset = -1;
                save_custom_presets();
                snprintf(g_statusMsg, sizeof(g_statusMsg), "Deleted profile: %s", removed.c_str());
            }
        }
        ImGui::PopStyleColor();
        item_tip("Delete selected custom profile.");
    }

    ImGui::SetNextItemWidth(sliderW);
    bool enterGfxProf = ImGui::InputTextWithHint("##gfx_new_profile_name", "Save custom profile as...", g_newPresetName, sizeof(g_newPresetName), ImGuiInputTextFlags_EnterReturnsTrue);
    item_tip("Name for custom graphics profile.");
    ImGui::SameLine();
    if (ImGui::Button("Save Profile##gfx_confirm_save") || enterGfxProf)
    {
        std::string pname(g_newPresetName);
        trim_inplace(pname);
        if (!pname.empty())
        {
            bool replaced = false;
            for (size_t i = 0; i < g_customPresets.size(); ++i)
            {
                if (_stricmp(g_customPresets[i].name.c_str(), pname.c_str()) == 0)
                {
                    g_customPresets[i].cfg = g_cfg;
                    g_selectedPreset = kNumBuiltinPresets + static_cast<int>(i);
                    replaced = true;
                    break;
                }
            }
            if (!replaced)
            {
                CustomPreset cp;
                cp.name = pname;
                cp.cfg  = g_cfg;
                g_customPresets.push_back(cp);
                g_selectedPreset = kNumBuiltinPresets + static_cast<int>(g_customPresets.size()) - 1;
            }
            save_custom_presets();
            snprintf(g_statusMsg, sizeof(g_statusMsg), "Saved profile: %s", pname.c_str());
            g_newPresetName[0] = '\0';
        }
    }
    item_tip("Save current settings to bin\\GraphicsPresets.ini.");

    ImGui::Spacing();

    // ------------------------------------------------------------------------
    // Section 1: CPU Affinity & Stability
    // ------------------------------------------------------------------------
    if (ImGui::CollapsingHeader("CPU Affinity & Stability", ImGuiTreeNodeFlags_DefaultOpen))
    {
        DWORD_PTR curProcMask = 0, curSysMask = 0;
        uint32_t activeMask = g_sysAffinityMask;
        if (GetProcessAffinityMask(GetCurrentProcess(), &curProcMask, &curSysMask))
            activeMask = static_cast<uint32_t>(curProcMask);

        if (g_isHybridCpu)
        {
            ImGui::TextColored(colAccent, "CPU: %d Physical Cores (%d P-Cores) / %d Threads",
                               g_physCoreCount, g_pCoreCount, g_logicalThreadCount);
        }
        else
        {
            ImGui::TextColored(colAccent, "CPU: %d Physical Cores / %d Threads",
                               g_physCoreCount, g_logicalThreadCount);
        }

        ImGui::TextColored(colMuted, "Active Affinity: %d / %d threads (0x%08X)",
                           popcount32(activeMask), g_logicalThreadCount, activeMask);

        ImGui::SameLine();
        if (g_laaActive)
            ImGui::TextColored(colOk, "| 4GB LAA: Active");
        else
            ImGui::TextColored(colWarn, "| 4GB LAA: Inactive (2 GB limit)");
        item_tip("Shows whether farcry3_d3d11.exe has the Large Address Aware (4 GB) flag patched in its PE header.");

        static const int kAffOrder[9] = { 0, 8, 3, 1, 2, 4, 5, 6, 7 };
        static const char *const kAffinityModes[9] = {
            "Default (All Threads)",
            "4 Physical Cores (Recommended)",
            "4 Physical Cores (Skip Core 0)",
            "Physical Cores Only",
            "Physical Cores (Skip Core 0)",
            "6 Physical Cores (Skip Core 0)",
            "Even Threads (0, 2, 4...)",
            "Odd Threads (1, 3, 5...)",
            "Custom Thread Mask"
        };
        int affComboIdx = 0;
        for (int i = 0; i < 9; ++i)
        {
            if (kAffOrder[i] == g_cfg.affinityMode) { affComboIdx = i; break; }
        }
        ImGui::SetNextItemWidth(std::min(325.0f * uiScale, availW * 0.68f));
        if (ImGui::Combo("CPU Affinity Mode##cpu_affinity_mode", &affComboIdx, kAffinityModes, 9))
        {
            g_cfg.affinityMode = kAffOrder[affComboIdx];
            if (g_cfg.affinityMode == 7 && (g_cfg.customMask & g_sysAffinityMask) == 0)
                g_cfg.customMask = activeMask;
            cpuDirty = true;
            dirty = true;
        }
        item_tip("Sets Windows process CPU affinity natively on launch and live in-game. In vanilla Far Cry 3, running the Dunia engine across many threads or SMT/Hyper-Threading on modern CPUs can cause micro-stutter.\n"
                 "4 Physical Cores (Recommended): pins FC3 to the first 4 physical cores (0-3) for the most consistent Dunia engine frame pacing. 4 Physical Cores (Skip Core 0) leaves Core 0 free for Windows interrupts. On Intel hybrid CPUs, 4/6 Core modes prioritize P-Cores.\n"
                 "Physical Cores Only: disables SMT/Hyper-Threading while keeping all physical cores active.");

        if (g_cfg.affinityMode == 7)
        {
            ImGui::Spacing();
            if (ImGui::Button("All##mask_all"))
            {
                g_cfg.customMask = g_sysAffinityMask;
                cpuDirty = true; dirty = true;
            }
            ImGui::SameLine();
            if (ImGui::Button("Phys Only##mask_phys"))
            {
                uint32_t m = 0;
                for (const auto &c : g_physCores) m |= (1u << c.primaryThread);
                g_cfg.customMask = m ? m : g_sysAffinityMask;
                cpuDirty = true; dirty = true;
            }
            ImGui::SameLine();
            if (ImGui::Button("Even##mask_even"))
            {
                uint32_t m = g_sysAffinityMask & 0x55555555u;
                g_cfg.customMask = m ? m : g_sysAffinityMask;
                cpuDirty = true; dirty = true;
            }
            ImGui::SameLine();
            if (ImGui::Button("Odd##mask_odd"))
            {
                uint32_t m = g_sysAffinityMask & 0xAAAAAAAAu;
                g_cfg.customMask = m ? m : g_sysAffinityMask;
                cpuDirty = true; dirty = true;
            }

            int shown = 0;
            for (int b = 0; b < 32; ++b)
            {
                uint32_t bit = 1u << b;
                if ((g_sysAffinityMask & bit) == 0) continue;
                if (shown > 0 && (shown % 8) != 0)
                    ImGui::SameLine();

                bool enabled = (g_cfg.customMask & bit) != 0;
                char lbl[24];
                snprintf(lbl, sizeof(lbl), "T%d##cpu_t_%d", b, b);
                if (ImGui::Checkbox(lbl, &enabled))
                {
                    uint32_t nextMask = enabled ? (g_cfg.customMask | bit) : (g_cfg.customMask & ~bit);
                    if ((nextMask & g_sysAffinityMask) != 0)
                    {
                        g_cfg.customMask = nextMask;
                        cpuDirty = true;
                        dirty = true;
                    }
                }
                ++shown;
            }
            ImGui::Spacing();
        }

        static const char *const kPriorities[3] = {
            "Normal",
            "Above Normal",
            "High"
        };
        ImGui::SetNextItemWidth(220.0f * uiScale);
        if (ImGui::Combo("Process Priority##proc_priority", &g_cfg.processPriority, kPriorities, 3))
        {
            cpuDirty = true;
            dirty = true;
        }
        item_tip("Sets Windows CPU scheduling priority for farcry3_d3d11.exe (Above Normal is recommended if background apps cause stutter).");

        bool mtChecked = (g_cfg.mtRenderingMode >= 0) ? (g_cfg.mtRenderingMode != 0) : g_liveMtActive;
        if (ImGui::Checkbox("D3D11 Multithreaded Rendering##dx11_mt_render", &mtChecked))
        {
            g_cfg.mtRenderingMode = mtChecked ? 1 : 0;
            dirty = true;
            snprintf(g_statusMsg, sizeof(g_statusMsg),
                     mtChecked ? "D3D11 Multithreaded Rendering ON (Live)"
                               : "D3D11 Multithreaded Rendering OFF (Single-Threaded DX11)");
        }
        item_tip("Toggles Far Cry 3's D3D11 Multithreaded Rendering (deferred contexts) live without restarting.\n"
                 "In vanilla Far Cry 3, GamerProfile.xml defaults to D3D11MultithreadedRendering=0 (Off). Enabling it offloads DX11 command recording across CPU threads, which can boost CPU-bound FPS or introduce stutter/instability depending on your CPU and GPU driver.");
        ImGui::SameLine();
        ImGui::TextColored(g_liveMtActive ? colOk : colMuted,
                           "| Live: %s%s",
                           g_liveMtActive ? "ON" : "OFF",
                           (g_cfg.mtRenderingMode < 0) ? " (GamerProfile)" : "");

        if (ImGui::Checkbox("Skip Intro Videos (-skipintro)##skip_intro_videos", &g_cfg.skipIntro))
        {
            apply_skip_intro_patch(g_cfg.skipIntro);
            dirty = true;
            snprintf(g_statusMsg, sizeof(g_statusMsg),
                     g_cfg.skipIntro ? "Skip Intro ON (active on launch)"
                                     : "Skip Intro OFF (vanilla intro videos)");
        }
        item_tip("Bypasses the Ubisoft / AMD / Havok startup logos and boots straight to the Main Menu (same as launching with -skipintro). Applied automatically at game startup when saved to bin\\GraphicsMod.ini.");
        ImGui::SameLine();
        ImGui::TextColored(g_skipIntroPatched ? colOk : colMuted,
                           "| %s",
                           g_skipIntroPatched ? "Active on Launch" : "Off");
    }

    // ------------------------------------------------------------------------
    // Section 1B: Engine Memory Monitor (32-bit RAM / VAS / VRAM)
    // ------------------------------------------------------------------------
    if (ImGui::CollapsingHeader("Engine Memory Monitor (32-bit RAM / VAS / VRAM)", ImGuiTreeNodeFlags_DefaultOpen))
    {
        update_memory_stats(500u, true);

        if (g_mem.valid)
        {
            const char *riskLabel = "Safe";
            ImVec4 riskCol = get_mem_risk_color(g_mem.vasPct, g_mem.fragValid, g_mem.largestFreeMB, &riskLabel);

            ImGui::TextColored(g_laaActive ? colOk : colWarn,
                               "32-bit Ceiling: %.0f MB (%s)",
                               g_mem.vasTotalMB,
                               g_laaActive ? "4GB LAA OK" : "2GB Limit - Run 4GB LAA Patcher");
            if (wideRow) ImGui::SameLine();
            ImGui::TextColored(riskCol, "%sRisk: %s", wideRow ? "| " : "", riskLabel);

            float vasFrac = clamp_flt(g_mem.vasPct * 0.01f, 0.0f, 1.0f);
            char vasOverlay[128];
            snprintf(vasOverlay, sizeof(vasOverlay),
                     "VAS (32-bit): %.0f / %.0f MB (%.1f%%) | Peak: %.0f MB",
                     g_mem.vasUsedMB, g_mem.vasTotalMB, g_mem.vasPct, g_mem.vasPeakMB);

            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, riskCol);
            ImGui::ProgressBar(vasFrac, ImVec2(-1.0f, 0.0f), vasOverlay);
            ImGui::PopStyleColor();
            item_tip("Virtual Address Space (VAS) used by farcry3_d3d11.exe.\n"
                     "Because Far Cry 3 is a 32-bit engine, VAS is the REAL crash ceiling when raising LOD, draw distance, or 4096 shadows — even if your PC has 32+ GB of system RAM.\n"
                     "With 4GB LAA enabled, staying under ~3300-3500 MB (80-85%) leaves safe headroom against Out-Of-Memory crashes.");

            if (g_mem.procValid)
            {
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextColored(colMuted,
                                   "Physical RAM (Working Set): %.0f MB (Peak: %.0f MB) | Private Commit: %.0f MB (Peak: %.0f MB)",
                                   g_mem.workingSetMB, g_mem.workingPeakMB,
                                   g_mem.privateCommitMB, g_mem.privatePeakMB);
                ImGui::PopTextWrapPos();
                item_tip("Working Set = physical RAM currently resident for Far Cry 3.\n"
                         "Private Commit = private heap/engine memory reserved by the process.\n"
                         "Note: VAS is usually higher than Working Set because it also counts DLLs, DX11 driver mappings, and reserved address blocks.");
            }

            ImVec4 fragCol = colMuted;
            if (g_mem.fragValid)
            {
                if (g_mem.largestFreeMB < 96.0f)       fragCol = ImVec4(0.95f, 0.28f, 0.28f, 1.0f);
                else if (g_mem.largestFreeMB < 192.0f) fragCol = colWarn;
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextColored(fragCol,
                                   "Free VAS: %.0f MB | Largest Contiguous Free Block: %.0f MB",
                                   g_mem.vasFreeMB, g_mem.largestFreeMB);
                ImGui::PopTextWrapPos();
                item_tip("Shows total unallocated 32-bit address space and the largest single contiguous free block.\n"
                         "If the largest free block drops below ~128-192 MB due to fragmentation, large streaming allocations can crash even when total Free VAS still looks healthy.");
            }

            if (g_mem.vramValid && g_mem.vramBudgetMB > 0.0f)
            {
                float vramFrac = clamp_flt(g_mem.vramPct * 0.01f, 0.0f, 1.0f);
                ImVec4 vramCol = (g_mem.vramPct >= 90.0f) ? ImVec4(0.95f, 0.28f, 0.28f, 1.0f)
                               : (g_mem.vramPct >= 75.0f) ? colWarn : colAccent;
                char vramOverlay[128];
                snprintf(vramOverlay, sizeof(vramOverlay),
                         "GPU VRAM (FC3): %.0f / %.0f MB (%.1f%%) | Peak: %.0f MB",
                         g_mem.vramUsedMB, g_mem.vramBudgetMB, g_mem.vramPct, g_mem.vramPeakMB);
                ImGui::PushStyleColor(ImGuiCol_PlotHistogram, vramCol);
                ImGui::ProgressBar(vramFrac, ImVec2(-1.0f, 0.0f), vramOverlay);
                ImGui::PopStyleColor();
                if (g_mem.gpuName[0] != '\0')
                {
                    char vramTip[256];
                    snprintf(vramTip, sizeof(vramTip),
                             "DX11 local GPU video memory used by Far Cry 3 vs OS budget on %s.",
                             g_mem.gpuName);
                    item_tip(vramTip);
                }
            }
        }
        else
        {
            ImGui::TextColored(colMuted, "Reading process memory telemetry...");
        }

        if (ImGui::Checkbox("Show On-Screen Memory HUD (OSD)##show_mem_hud", &g_cfg.showMemHud))
        {
            dirty = true;
            snprintf(g_statusMsg, sizeof(g_statusMsg),
                     g_cfg.showMemHud ? "On-Screen Memory HUD enabled (ReShade OSD)"
                                      : "On-Screen Memory HUD disabled");
        }
        item_tip("Shows a compact live VAS / RAM / VRAM bar in ReShade's corner OSD while playing (even with the ReShade menu closed), so you can watch memory usage while exploring with high LOD or Shadows.\n"
                 "Corner position and scale follow ReShade Settings -> Overlay (FPS Position / Font Scale).");

        if (availW >= 470.0f * uiScale) ImGui::SameLine();
        if (ImGui::Checkbox("Include VRAM in OSD##show_vram_hud", &g_cfg.showVramInHud))
            dirty = true;
        item_tip("Also show the DX11 GPU VRAM readout line in the compact on-screen HUD.");

        ImGui::SameLine();
        if (ImGui::Button("Reset Peaks##btn_reset_mem_peaks"))
        {
            reset_memory_peaks();
            snprintf(g_statusMsg, sizeof(g_statusMsg), "Memory session peaks reset");
        }
        item_tip("Resets Peak VAS, Peak RAM, Peak Commit, and Peak VRAM to current readings — ideal for A/B testing different LOD or Shadow Map values.");
    }

    // ------------------------------------------------------------------------
    // Section 2: Anti-Aliasing & Post-FX
    // ------------------------------------------------------------------------
    if (ImGui::CollapsingHeader("Anti-Aliasing & Post-FX", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (ImGui::Checkbox("Enable Post-FX Overrides##enable_postfx", &g_cfg.enablePostFx))
            dirty = true;
        item_tip("Overrides FXAA, Alpha-to-Coverage, and Post-FX features live without changing your in-game PostFX tier. Uncheck to restore original in-game values.");

        static const char *const kA2cShort[3] = { "Off", "Standard", "Enhanced" };
        ImGui::SameLine();
        ImGui::TextColored(colMuted, "| MSAA: %ux | A2C: %s",
                           g_liveMsaaLevel, kA2cShort[clamp_int(static_cast<int>(g_liveA2cLevel), 0, 2)]);

        static const char *const kFxaaItems[3] = {
            "Off (0)",
            "Standard (1)",
            "High (2)"
        };
        ImGui::SetNextItemWidth(220.0f * uiScale);
        if (ImGui::Combo("FXAA Level##fxaa_level", &g_cfg.fxaaLevel, kFxaaItems, 3))
        {
            g_cfg.enablePostFx = true;
            dirty = true;
        }
        item_tip("Forces native engine FXAA independently of in-game PostFX quality (works on PostFX = Low by enabling PostFXLevel=2 and full-res DepthDownsample=0 while keeping DOF and Motion Blur separately controlled). Can be stacked on top of MSAA/DLDSR to smooth specular and foliage shimmer.");

        static const char *const kA2cItems[4] = {
            "In-Game Default",
            "Off (0)",
            "Standard (1)",
            "Enhanced (2)"
        };
        int a2cIdx = clamp_int(g_cfg.alphaToCoverageMode + 1, 0, 3);
        ImGui::SetNextItemWidth(220.0f * uiScale);
        if (ImGui::Combo("Alpha-to-Coverage (MSAA)##a2c_mode", &a2cIdx, kA2cItems, 4))
        {
            g_cfg.alphaToCoverageMode = a2cIdx - 1;
            g_cfg.enablePostFx = true;
            dirty = true;
        }
        item_tip("Controls foliage transparency coverage sampling when MSAA is enabled (read live per frame). Enhanced (2) dithers leaf edges across MSAA samples; switching to Standard (1) or Off (0) can reduce swaying leaf stipple shimmer at high resolutions.");

        if (ImGui::Checkbox("Disable Gameplay DOF##disable_game_dof", &g_cfg.disableGameDof))
        {
            g_cfg.enablePostFx = true;
            dirty = true;
        }
        item_tip("Disables Depth of Field blur during gameplay and aiming down sights.");

        if (twoCol) ImGui::SameLine(col2X);
        if (ImGui::Checkbox("Disable Cinematic DOF##disable_cin_dof", &g_cfg.disableCinDof))
        {
            g_cfg.enablePostFx = true;
            dirty = true;
        }
        item_tip("Disables Depth of Field blur during cutscenes and scripted moments.");

        if (ImGui::Checkbox("Disable Motion Blur##disable_mblur", &g_cfg.disableMotionBlur))
        {
            g_cfg.enablePostFx = true;
            dirty = true;
        }
        item_tip("Disables camera and object motion blur.");

        if (twoCol) ImGui::SameLine(col2X);
        if (ImGui::Checkbox("Water Reflections##water_refl", &g_cfg.waterReflections))
        {
            g_cfg.enablePostFx = true;
            dirty = true;
        }
        item_tip("Toggles real-time planar reflections on water surfaces (disabling can improve FPS near water).");
    }

    // ------------------------------------------------------------------------
    // Section 3: LOD & Draw Distance
    // ------------------------------------------------------------------------
    if (ImGui::CollapsingHeader("LOD & Draw Distance", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (ImGui::Checkbox("Enable LOD Overrides##enable_lod", &g_cfg.enableLod))
            dirty = true;
        item_tip("Overrides engine LOD scales live in-game. Uncheck to restore the values loaded from your installed edition's defaultrenderconfig.xml.");

        ImGui::SameLine();
        if (ImGui::Button("Vanilla LOD##btn_vanilla_lod"))
        {
            g_selectedPreset = 0;
            apply_builtin_lod_preset(0);
            dirty = true;
        }
        item_tip("Sets all LOD scales to Vanilla Far Cry 3 values (1.00, 256 m terrain detail).");

        ImGui::SameLine();
        if (ImGui::Button("Mod Default LOD##btn_mod_lod"))
        {
            g_selectedPreset = 1;
            apply_builtin_lod_preset(1);
            dirty = true;
        }
        item_tip("Sets all LOD scales to this modpack's extended draw distance values (0.30 / 0.50 / 0.35, 1024 m terrain detail).");

        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(colMuted, "Lower scale = higher detail at distance (less pop-in, more CPU/GPU load).");
        ImGui::PopTextWrapPos();

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("Object Detail (LOD)##lod_scale", &g_cfg.lodScale, 0.10f, 2.00f, "%.2f"))
        {
            g_cfg.enableLod = true;
            g_selectedPreset = -1;
            dirty = true;
        }
        item_tip("Controls mesh LOD switching distance for world objects, buildings, and props (LodScale, Vanilla: 1.00, Mod: 0.30).");

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("Object Draw Distance##kill_lod_scale", &g_cfg.killLodScale, 0.10f, 2.00f, "%.2f"))
        {
            g_cfg.enableLod = true;
            g_selectedPreset = -1;
            dirty = true;
        }
        item_tip("Controls culling/disappearance distance for small objects and props (KillLodScale, Vanilla: 1.00, Mod: 0.50).");

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("Tree Detail (LOD)##trees_lod_scale", &g_cfg.realTreesLodScale, 0.10f, 2.00f, "%.2f"))
        {
            g_cfg.enableLod = true;
            g_selectedPreset = -1;
            dirty = true;
        }
        item_tip("Controls distance at which 3D trees degrade into lower-detail meshes and billboards (RealTreesLodScale, Vanilla: 1.00, Mod: 0.30).");

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("Vegetation Detail (LOD)##clusters_lod_scale", &g_cfg.clustersLodScale, 0.10f, 2.00f, "%.2f"))
        {
            g_cfg.enableLod = true;
            g_selectedPreset = -1;
            dirty = true;
        }
        item_tip("Controls LOD and density fade distance for bushes, grass, and foliage clusters (ClustersLodScale, Vanilla: 1.00, Mod: 0.30).");

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("Terrain Detail (LOD)##terrain_lod_scale", &g_cfg.terrainLodScale, 0.10f, 2.00f, "%.2f"))
        {
            g_cfg.enableLod = true;
            g_selectedPreset = -1;
            dirty = true;
        }
        item_tip("Controls terrain mesh tessellation distance (Vanilla High: 1.00, Mod High: 0.35).");

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("Terrain Detail Distance##terrain_view_dist", &g_cfg.terrainDetailDist, 100.0f, 1500.0f, "%.0f m"))
        {
            g_cfg.enableLod = true;
            g_selectedPreset = -1;
            dirty = true;
        }
        item_tip("View distance in meters for high-resolution terrain detail textures (Vanilla: 256 m, Mod: 1024 m).");

        if (ImGui::Checkbox("Disable Object Dithering##disable_obj_dither", &g_cfg.disableObjDither))
        {
            g_cfg.enableLod = true;
            dirty = true;
        }
        item_tip("Disables screen-door dithered fade transitions when objects switch LODs.");

        if (twoCol) ImGui::SameLine(col2X);
        if (ImGui::Checkbox("Disable Vegetation Dithering##disable_cls_dither", &g_cfg.disableClsDither))
        {
            g_cfg.enableLod = true;
            dirty = true;
        }
        item_tip("Disables screen-door dithered fade transitions on grass and foliage clusters.");
    }

    // ------------------------------------------------------------------------
    // Section 4: Shadows & Quality
    // ------------------------------------------------------------------------
    if (ImGui::CollapsingHeader("Shadows & Quality", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (ImGui::Checkbox("Enable Shadow Overrides##enable_shadows", &g_cfg.enableShadows))
            dirty = true;
        item_tip("Overrides Cascaded Shadow Map resolution, distances, filtering, and distant foliage shadow LOD live. Uncheck to restore in-game shadow settings.");

        ImGui::SameLine();
        if (ImGui::Button("Balanced (3072)##btn_sh_bal"))
        {
            apply_builtin_shadow_preset(0);
            dirty = true;
        }
        item_tip("3072 shadow maps (2.25x Ultra pixels), PCF filtering (PCSS off), solid far-cascade tree LOD, 40 m leaf shadow cutoff, and anti-acne CSM2 bias.");

        ImGui::SameLine();
        if (ImGui::Button("Ultra Sharp (4096)##btn_sh_ultra"))
        {
            apply_builtin_shadow_preset(1);
            dirty = true;
        }
        item_tip("4096 shadow maps (4x Ultra pixels), extended 15/55/180 m cascades, PCF filtering, and distant foliage anti-flicker LOD.");

        ImGui::SameLine();
        if (ImGui::Button("Vanilla Ultra##btn_sh_van"))
        {
            apply_builtin_shadow_preset(2);
            dirty = true;
        }
        item_tip("Restores Vanilla FC3 Ultra shadow parameters (2048 maps, 10/35/150 m, PCSS on, full leaf shadows).");

        static const char *const kShadowResLabels[kNumShadowRes] = {
            "1024 (Medium)",
            "1364 (High)",
            "2048 (Ultra Default)",
            "3072 (High-Res 2.25x)",
            "4096 (Ultra Sharp 4x)"
        };
        int resIdx = shadow_res_to_index(g_cfg.shadowMapSize);
        ImGui::SetNextItemWidth(std::min(250.0f * uiScale, availW * 0.54f));
        if (ImGui::Combo("Shadow Map Resolution##sh_map_res", &resIdx, kShadowResLabels, kNumShadowRes))
        {
            g_cfg.shadowMapSize = kShadowResValues[clamp_int(resIdx, 0, kNumShadowRes - 1)];
            g_cfg.enableShadows = true;
            dirty = true;
        }
        item_tip("Resolution per cascade (3 sun cascades total). Raising from 2048 to 3072 or 4096 shrinks shadow texels and strongly reduces distant shadow shimmering on moving foliage and sun rotation.");

        if (ImGui::Checkbox("Soft Shadows (PCF)##sh_soft", &g_cfg.softShadows))
        {
            g_cfg.enableShadows = true;
            dirty = true;
        }
        item_tip("Enables percentage-closer soft shadow edge filtering.");

        if (twoCol) ImGui::SameLine(col2X);
        if (ImGui::Checkbox("PCSS Soft Shadows##sh_pcss", &g_cfg.enablePcss))
        {
            g_cfg.enableShadows = true;
            dirty = true;
        }
        item_tip("Variable-penumbra soft shadows (Ultra default). Disabling keeps smooth PCF filtering with noticeably less shimmering on swaying distant trees.");

        if (ImGui::Checkbox("Dynamic Cascade Fit (SDSM)##sh_sdsm", &g_cfg.enableSdsm))
        {
            g_cfg.enableShadows = true;
            dirty = true;
        }
        item_tip("Sample Distribution Shadow Maps. Dynamically fits cascade splits to the visible scene depth each frame.");

        if (twoCol) ImGui::SameLine(col2X);
        if (ImGui::Checkbox("High-End Shadow Blur##sh_highend_blur", &g_cfg.highEndBlurShadow))
        {
            g_cfg.enableShadows = true;
            dirty = true;
        }
        item_tip("Toggles higher-quality deferred shadow blur pass (gfx_HighEndBlurShadow).");

        ImGui::Separator();
        ImGui::TextColored(colAccent, "Distant Foliage Anti-Flicker");

        if (ImGui::Checkbox("Solid LOD on Far Cascade (CSM2)##sh_force_last_lod", &g_cfg.forceLastLodFarCascade))
        {
            g_cfg.enableShadows = true;
            dirty = true;
        }
        item_tip("Enables gfx_ForceLastLODonLastCascade. Renders simplified solid tree canopies in the far cascade instead of sub-pixel swaying leaves that flicker in coarse shadow texels.");

        if (twoCol) ImGui::SameLine(col2X);
        if (ImGui::Checkbox("Leaf Single Slice##sh_leaf_single", &g_cfg.forceLeafSingleSlice))
        {
            g_cfg.enableShadows = true;
            dirty = true;
        }
        item_tip("Restricts tree leaf shadow casting to a single cascade slice (ForceLeafSingleSlice).");

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("Tree Leaf Shadow Distance##sh_leaf_dist", &g_cfg.treeLeafShadowDist, 0.0f, 300.0f, "%.0f m"))
        {
            g_cfg.enableShadows = true;
            dirty = true;
        }
        item_tip("Max distance for individual swaying tree leaves to cast shadows (Vanilla: 1000 m). Values around 35-55 m keep full leaf shadows nearby while preventing distant leaf boil in CSM2. Tree trunks still cast full-range shadows.");

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("Tree Shadow Min Size##sh_tree_min", &g_cfg.treeMinSizeShadow, 0.25f, 4.00f, "%.2f"))
        {
            g_cfg.enableShadows = true;
            dirty = true;
        }
        item_tip("RealTreeMinSizeShadowScale (Mod XML: 0.50, Vanilla High: 1.00). Higher values (1.50-2.50) stop tiny sub-texel branches and twigs from flickering in distant cascades.");

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("Foliage Shadow Min Size##sh_cls_min", &g_cfg.clusterMinSizeShadow, 0.25f, 4.00f, "%.2f"))
        {
            g_cfg.enableShadows = true;
            dirty = true;
        }
        item_tip("ClusterObjectMinSizeShadowScale (Mod XML: 0.50, Vanilla High: 1.25). Higher values filter noisy small bush shadows at distance.");

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("Object Shadow Min Size##sh_obj_min", &g_cfg.sceneMinSizeShadow, 0.25f, 4.00f, "%.2f"))
        {
            g_cfg.enableShadows = true;
            dirty = true;
        }
        item_tip("SceneObjectMinSizeShadowScale (Mod XML: 0.50, Vanilla High: 1.25). Controls minimum prop size required to cast shadows.");

        ImGui::Separator();
        ImGui::TextColored(colAccent, "Shadow Cascade Distances (LOD)");

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("Near Cascade (CSM0)##sh_r0", &g_cfg.shadowRange0, 4.0f, 40.0f, "%.0f m"))
        {
            if (g_cfg.shadowRange1 < g_cfg.shadowRange0 + 4.0f)
                g_cfg.shadowRange1 = clamp_flt(g_cfg.shadowRange0 + 4.0f, 12.0f, 120.0f);
            if (g_cfg.shadowRange2 < g_cfg.shadowRange1 + 10.0f)
                g_cfg.shadowRange2 = clamp_flt(g_cfg.shadowRange1 + 10.0f, 30.0f, 300.0f);
            g_cfg.enableShadows = true;
            dirty = true;
        }
        item_tip("Highest-detail close shadow cascade radius (Vanilla Ultra: 10 m). Larger range keeps nearby shadows crisp further out (best paired with 3072/4096 maps).");

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("Mid Cascade (CSM1)##sh_r1", &g_cfg.shadowRange1, 12.0f, 120.0f, "%.0f m"))
        {
            if (g_cfg.shadowRange1 < g_cfg.shadowRange0 + 4.0f)
                g_cfg.shadowRange1 = g_cfg.shadowRange0 + 4.0f;
            if (g_cfg.shadowRange2 < g_cfg.shadowRange1 + 10.0f)
                g_cfg.shadowRange2 = clamp_flt(g_cfg.shadowRange1 + 10.0f, 30.0f, 300.0f);
            g_cfg.enableShadows = true;
            dirty = true;
        }
        item_tip("Medium-distance shadow cascade radius (Vanilla Ultra: 35 m). Extending to 45-60 m keeps mid-range trees and bridges out of the coarser far cascade.");

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("Far Cascade (CSM2)##sh_r2", &g_cfg.shadowRange2, 30.0f, 300.0f, "%.0f m"))
        {
            if (g_cfg.shadowRange2 < g_cfg.shadowRange1 + 10.0f)
                g_cfg.shadowRange2 = g_cfg.shadowRange1 + 10.0f;
            g_cfg.enableShadows = true;
            dirty = true;
        }
        item_tip("Maximum dynamic sun shadow draw distance (Vanilla High: 40 m, Ultra: 150 m). Lower range packs higher texel density; higher range draws shadows further (recommended with 4096 maps).");

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("Shadow Fade Range##sh_fade", &g_cfg.shadowFadeRange, 5.0f, 100.0f, "%.0f m"))
        {
            g_cfg.enableShadows = true;
            dirty = true;
        }
        item_tip("Soft fade-out distance at the far edge of CSM2 (Vanilla Ultra: 40 m).");

        if (ImGui::TreeNode("Advanced: Cascade Depth Bias & Long-Range##sh_adv_bias"))
        {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextColored(colMuted, "Higher CSM2 bias reduces distant shadow acne / Z-fighting; too high detaches shadows.");
            ImGui::PopTextWrapPos();

            ImGui::SetNextItemWidth(220.0f * uiScale);
            if (ImGui::SliderFloat("CSM0 Depth Bias##sh_db0", &g_cfg.depthBiasCsm0, 0.0001f, 0.0050f, "%.4f"))
            {
                g_cfg.enableShadows = true;
                dirty = true;
            }
            ImGui::SetNextItemWidth(220.0f * uiScale);
            if (ImGui::SliderFloat("CSM1 Depth Bias##sh_db1", &g_cfg.depthBiasCsm1, 0.0001f, 0.0050f, "%.4f"))
            {
                g_cfg.enableShadows = true;
                dirty = true;
            }
            ImGui::SetNextItemWidth(220.0f * uiScale);
            if (ImGui::SliderFloat("CSM2 Depth Bias##sh_db2", &g_cfg.depthBiasCsm2, 0.0001f, 0.0050f, "%.4f"))
            {
                g_cfg.enableShadows = true;
                dirty = true;
            }
            item_tip("Constant depth bias for far cascade CSM2 (Vanilla: 0.0005, Anti-Flicker: 0.0012).");

            ImGui::SetNextItemWidth(220.0f * uiScale);
            if (ImGui::SliderFloat("CSM0 Slope Bias##sh_sb0", &g_cfg.slopeBiasCsm0, 1.0f, 12.0f, "%.1f"))
            {
                g_cfg.enableShadows = true;
                dirty = true;
            }
            ImGui::SetNextItemWidth(220.0f * uiScale);
            if (ImGui::SliderFloat("CSM1 Slope Bias##sh_sb1", &g_cfg.slopeBiasCsm1, 1.0f, 12.0f, "%.1f"))
            {
                g_cfg.enableShadows = true;
                dirty = true;
            }
            ImGui::SetNextItemWidth(220.0f * uiScale);
            if (ImGui::SliderFloat("CSM2 Slope Bias##sh_sb2", &g_cfg.slopeBiasCsm2, 1.0f, 12.0f, "%.1f"))
            {
                g_cfg.enableShadows = true;
                dirty = true;
            }
            item_tip("Slope-scaled depth bias for far cascade CSM2 (Vanilla: 4.0, Anti-Flicker: 5.0).");

            ImGui::SetNextItemWidth(220.0f * uiScale);
            if (ImGui::SliderFloat("Long-Range Shadow Blend##sh_lr_blend", &g_cfg.longRangeShadowBlend, 0.0f, 1.5f, "%.2f"))
            {
                g_cfg.enableShadows = true;
                dirty = true;
            }
            item_tip("Intensity scale for horizon terrain/sector shadows beyond CSM2 (Vanilla: 1.00).");

            ImGui::TreePop();
        }
    }

    // ------------------------------------------------------------------------
    // Section 5: Ambient Occlusion (SSAO / HBAO / HDAO)
    // ------------------------------------------------------------------------
    if (ImGui::CollapsingHeader("Ambient Occlusion (SSAO / HBAO / HDAO)", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (ImGui::Checkbox("Enable AO Overrides##enable_ao", &g_cfg.enableAo))
            dirty = true;
        item_tip("Overrides AO algorithm (Off/SSAO/HBAO/HDAO), max distance, and live worldsettings AO parameters (low-halo HBAO/HDAO presets and custom sliders). Uncheck to restore in-game AO.");

        ImGui::SameLine();
        if (g_liveWorldEnvFound)
            ImGui::TextColored(colOk, "| World Env: Connected");
        else
            ImGui::TextColored(colMuted, "| World Env: Load a save for HBAO/SSAO sliders");

        if (ImGui::Button("Off##btn_ao_off"))
        {
            apply_builtin_ao_preset(0);
            dirty = true;
        }
        item_tip("Completely disables all Ambient Occlusion passes (zero AO haloing or foliage AO noise, slight FPS gain).");

        ImGui::SameLine();
        if (ImGui::Button("HBAO Clean##btn_ao_hbao_clean"))
        {
            apply_builtin_ao_preset(1);
            dirty = true;
        }
        item_tip("HBAO Compute Shader with tightened contact shading (Radius 6.0, MaxPixelRadius 64, AngleBias 2.75 deg, Strength 2.75). Strongly reduces Vanilla HBAO black halos (Vanilla Radius 10.75, Strength 3.5).");

        ImGui::SameLine();
        if (ImGui::Button("HBAO Subtle##btn_ao_hbao_subtle"))
        {
            apply_builtin_ao_preset(2);
            dirty = true;
        }
        item_tip("HBAO Compute Shader with lighter, understated contact shading (Radius 4.5, MaxPixelRadius 64, AngleBias 2.75 deg, Strength 2.0).");

        if (availW >= 460.0f * uiScale) ImGui::SameLine();
        if (ImGui::Button("HDAO Clean##btn_ao_hdao"))
        {
            apply_builtin_ao_preset(3);
            dirty = true;
        }
        item_tip("HDAO Compute Shader + Blur (mode 6) with tuned Radius 5.0 / Strength 2.25 for crisp, low-halo foliage shading.");

        ImGui::SameLine();
        if (ImGui::Button("Vanilla HBAO##btn_ao_van_hbao"))
        {
            apply_builtin_ao_preset(4);
            dirty = true;
        }
        item_tip("Restores Vanilla FC3 HBAO CS parameters (Radius 10.75, MaxPixelRadius 48, AngleBias 3.0 deg, Strength 3.5).");

        static const char *const kAoMethodItems[7] = {
            "Off (0)",
            "SSAO (1 - Basic)",
            "HBAO Pixel Shader (2)",
            "HBAO Compute Shader (3 - Default HBAO)",
            "HDAO Pixel Shader (4)",
            "HDAO Compute Shader (5)",
            "HDAO Compute + Blur (6 - Default HDAO)"
        };
        ImGui::SetNextItemWidth(std::min(330.0f * uiScale, availW * 0.72f));
        if (ImGui::Combo("AO Method##ao_method", &g_cfg.aoMethod, kAoMethodItems, 7))
        {
            g_cfg.enableAo = true;
            dirty = true;
        }
        item_tip("Switches the active DX11 ambient occlusion shader pass live. Basic SSAO (1) is fast but grainy on vegetation; HBAO CS (3) and HDAO CS Blur (6) are much cleaner when paired with reduced radius.");

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("AO Max Distance##ao_max_dist", &g_cfg.aoMaxDistance, 20.0f, 200.0f, "%.0f m"))
        {
            g_cfg.enableAo = true;
            dirty = true;
        }
        item_tip("Maximum render distance in meters for ambient occlusion shading (Vanilla Low/Med: 50 m, High/Ultra: 100 m).");

        ImGui::Separator();
        ImGui::TextColored(colAccent, "HBAO / HDAO Live Parameters (Modes 2-6)");

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("HBAO/HDAO Radius##ao_hbao_radius", &g_cfg.hbaoRadius, 0.50f, 15.00f, "%.2f"))
        {
            g_cfg.enableAo = true;
            dirty = true;
        }
        item_tip("World-space occlusion sampling radius (Vanilla: 10.75, Clean: 6.00, Subtle: 4.50). Lower values tighten contact shadows and eliminate dark outlines around trees and weapons.");

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("HBAO/HDAO Strength##ao_hbao_strength", &g_cfg.hbaoStrength, 0.00f, 6.00f, "%.2f"))
        {
            g_cfg.enableAo = true;
            dirty = true;
        }
        item_tip("Ambient occlusion darkening multiplier (Vanilla: 3.50, Clean: 2.75, Subtle: 2.00).");

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("HBAO/HDAO Max Radius##ao_hbao_maxpx", &g_cfg.hbaoMaxPixelRadius, 8.0f, 128.0f, "%.0f px"))
        {
            g_cfg.enableAo = true;
            dirty = true;
        }
        item_tip("Maximum screen-space sampling radius in pixels (Vanilla: 48 px, Clean: 64 px).");

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("HBAO/HDAO Angle Bias##ao_hbao_bias", &g_cfg.hbaoAngleBias, 0.00f, 30.00f, "%.2f deg"))
        {
            g_cfg.enableAo = true;
            dirty = true;
        }
        item_tip("Minimum horizon angle in degrees before occlusion begins (Vanilla: 3.00 deg, Clean: 2.75 deg). Higher values suppress self-occlusion shimmer on shallow slopes and foliage.");

        if (ImGui::TreeNode("SSAO Live Parameters (Mode 1 Only)##ao_ssao_params"))
        {
            ImGui::SetNextItemWidth(sliderW);
            if (ImGui::SliderFloat("SSAO Attenuation Distance##ao_ssao_atten", &g_cfg.ssaoAttenDist, 1.00f, 20.00f, "%.2f"))
            {
                g_cfg.enableAo = true;
                dirty = true;
            }
            item_tip("Depth falloff range for basic SSAO mode (Vanilla: 7.00).");

            ImGui::SetNextItemWidth(sliderW);
            if (ImGui::SliderFloat("SSAO Strength##ao_ssao_strength", &g_cfg.ssaoStrength, 0.00f, 15.00f, "%.2f"))
            {
                g_cfg.enableAo = true;
                dirty = true;
            }
            item_tip("Darkening intensity for basic SSAO mode (Vanilla: 8.00). Lower values reduce grain and flicker on grass.");

            ImGui::TreePop();
        }
    }

    if (cpuDirty)
    {
        if (apply_cpu_affinity_and_priority(g_cfg))
        {
            uint32_t m = compute_target_affinity_mask(g_cfg);
            snprintf(g_statusMsg, sizeof(g_statusMsg), "Affinity applied: %d threads (0x%08X)", popcount32(m), m);
        }
        else
        {
            snprintf(g_statusMsg, sizeof(g_statusMsg), "Failed to apply CPU affinity/priority");
        }
    }

    if (dirty)
    {
        apply_graphics_live(true);
        if (g_autoApply)
            save_config_to_ini();
    }

    // ------------------------------------------------------------------------
    // Footer (Unified with all FC3 Weather Mod Add-ons)
    // ------------------------------------------------------------------------
    ImGui::Spacing();
    ImGui::Separator();

    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.08f, 0.58f, 0.52f, 1.0f));
    if (ImGui::Button("Save##gfx_save"))
        save_config_to_ini("Saved to bin\\GraphicsMod.ini");
    ImGui::PopStyleColor();
    item_tip("Save settings to bin\\GraphicsMod.ini.");

    ImGui::SameLine();
    if (ImGui::Button("Reset Default##gfx_reset"))
    {
        g_cfg = GraphicsConfig{};
        g_selectedPreset = -1;
        apply_skip_intro_patch(false);
        apply_graphics_live(true);
        restore_cpu_affinity_and_priority();
        save_config_to_ini("Reset to defaults");
    }
    item_tip("Disable all overrides and restore original in-game settings and CPU affinity.");

    ImGui::SameLine();
    ImGui::Checkbox("Auto-Apply##gfx_auto_apply", &g_autoApply);
    item_tip("Save changes to bin\\GraphicsMod.ini automatically.");

    if (availW >= 490.0f * uiScale) ImGui::SameLine();
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(colMuted, "%s%s", (availW >= 490.0f * uiScale) ? "| " : "", g_statusMsg);
    ImGui::PopTextWrapPos();
}

static void on_draw_mem_osd(reshade::api::effect_runtime *)
{
    if (!g_cfg.showMemHud) return;
    update_memory_stats(500u, true);
    if (!g_mem.valid) return;

    const float fs   = ImGui::GetFontSize();
    const float barW = std::max(210.0f, fs * 15.5f);

    const char *riskLabel = "Safe";
    ImVec4 riskCol = get_mem_risk_color(g_mem.vasPct, g_mem.fragValid, g_mem.largestFreeMB, &riskLabel);

    char vasTxt[96];
    snprintf(vasTxt, sizeof(vasTxt), "VAS %.0f/%.0f MB (%.0f%%)",
             g_mem.vasUsedMB, g_mem.vasTotalMB, g_mem.vasPct);

    ImGui::PushStyleColor(ImGuiCol_FrameBg,       ImVec4(0.06f, 0.07f, 0.09f, 0.80f));
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, riskCol);
    ImGui::PushStyleColor(ImGuiCol_Text,          ImVec4(1.00f, 1.00f, 1.00f, 1.00f));
    ImGui::ProgressBar(clamp_flt(g_mem.vasPct * 0.01f, 0.0f, 1.0f), ImVec2(barW, 0.0f), vasTxt);
    ImGui::PopStyleColor(3);

    if (g_mem.procValid)
    {
        ImGui::TextColored(ImVec4(0.92f, 0.95f, 1.00f, 1.00f),
                           "RAM %.0f MB | VAS Peak %.0f MB",
                           g_mem.workingSetMB, g_mem.vasPeakMB);
    }
    if (g_cfg.showVramInHud && g_mem.vramValid && g_mem.vramBudgetMB > 0.0f)
    {
        ImGui::TextColored(ImVec4(0.68f, 0.92f, 0.96f, 1.00f),
                           "VRAM %.0f / %.0f MB",
                           g_mem.vramUsedMB, g_mem.vramBudgetMB);
    }
    if (g_mem.vasPct >= 80.0f || (g_mem.fragValid && g_mem.largestFreeMB < 192.0f))
    {
        ImGui::TextColored(riskCol,
                           "OOM RISK | FreeBlk %.0f MB",
                           g_mem.fragValid ? g_mem.largestFreeMB : g_mem.vasFreeMB);
    }
}

static void on_draw_settings(reshade::api::effect_runtime *)
{
    draw_panel_contents();
}

static void register_present_event(bool enable)
{
    HMODULE rs = reshade::internal::get_reshade_module_handle();
    if (!rs) return;
    using fn_t = void (*)(reshade::addon_event, void *);
    auto func = reinterpret_cast<fn_t>(reinterpret_cast<void *>(
        GetProcAddress(rs, enable ? "ReShadeRegisterEvent" : "ReShadeUnregisterEvent")));
    if (func != nullptr)
        func(reshade::addon_event::present, reinterpret_cast<void *>(&on_present));
}

// ============================================================================
// DLL Entry Point
// ============================================================================
BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved)
{
    switch (fdwReason)
    {
    case DLL_PROCESS_ATTACH:
        DisableThreadLibraryCalls(hinstDLL);
        if (!reshade::register_addon(hinstDLL))
            return FALSE;
        init_paths(hinstDLL);
        detect_cpu_topology();
        load_config_from_ini();
        load_custom_presets();
        if (g_cfg.skipIntro)
            apply_skip_intro_patch(true);
        if (g_cfg.affinityMode != 0 || g_cfg.processPriority != 0)
            apply_cpu_affinity_and_priority(g_cfg);
        g_initialized = true;
        register_present_event(true);
        reshade::register_overlay(nullptr, on_draw_settings);
        sync_mem_hud_overlay();
        break;

    case DLL_PROCESS_DETACH:
        if (g_initialized)
        {
            if (g_memHudRegistered)
            {
                reshade::unregister_overlay("OSD", on_draw_mem_osd);
                g_memHudRegistered = false;
            }
            reshade::unregister_overlay(nullptr, on_draw_settings);
            register_present_event(false);
            if (lpvReserved == nullptr)
            {
                if (g_dxgiAdapter3)
                {
                    g_dxgiAdapter3->Release();
                    g_dxgiAdapter3 = nullptr;
                }
                if (g_sysDxgiMod)
                {
                    FreeLibrary(g_sysDxgiMod);
                    g_sysDxgiMod = nullptr;
                }
            }
            if (g_dllVerified)
            {
                uintptr_t rc  = get_render_config();
                uintptr_t rp  = get_render_pipeline();
                uintptr_t rrc = get_renderer_config_copy(rp);
                if (rc != 0)
                {
                    if (g_postFxWasEnabled)  restore_postfx_baseline(rc, rp, rrc);
                    if (g_aoWasEnabled)      restore_ao_baseline(rc, rp, rrc);
                    if (g_shadowsWasEnabled) restore_shadow_baseline(rc, rp, rrc);
                    if (g_lodWasEnabled)     restore_lod_baseline(rc, rp, rrc);
                    if (g_mtWasOverridden && g_origMtValid)
                        write_u32_both(rc, rrc, kOffD3D11MtRendering, g_origMtRendering);
                }
            }
            if (g_skipIntroPatched)
                apply_skip_intro_patch(false);
            restore_cpu_affinity_and_priority();
            reshade::unregister_addon(hinstDLL);
            g_initialized = false;
        }
        break;
    }
    return TRUE;
}
