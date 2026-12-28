// ============================================================================
// Far Cry 3 - Weather & Day/Night Control (ReShade Add-on v1.0)
// Target: FC3_d3d11.dll (.wmod), ReShade 5.9+.
// I/O: bin\WeatherMod.ini, bin\WeatherLive.dat, bin\WeatherPresets.ini.
// ============================================================================

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#define ImTextureID ImU64
#include <imgui.h>
#include <reshade.hpp>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <cstdint>
#include <vector>
#include <string>
#include <algorithm>

// ReShade Add-on Metadata
extern "C" {
__declspec(dllexport) const char *NAME = "FC3 Weather Mod: Time & Weather Control";
__declspec(dllexport) const char *DESCRIPTION =
    "Day/Night cycle and weather controller for Far Cry 3.";
}

// ============================================================================
// Data Structures
// ============================================================================
struct WeatherConfig
{
    // Day / Night Cycle
    bool  dayCycleEnabled   = true;
    int   dayDurationMin    = 36;      // 1..720 real minutes (06:00-18:00)
    int   nightDurationMin  = 36;      // 1..720 real minutes (18:00-06:00)
    bool  allowIdleTime     = true;    // Bypass vanilla idle clock freeze
    bool  syncPcClock       = false;   // Sync 1:1 with Windows PC clock
    bool  persistentTime    = true;    // Keep time of day on death/reload (ON by default)
    bool  freezeTime        = false;
    int   timeCommandId     = 0;
    int   targetTimeMinutes = 720;     // 0..1439 (12:00)
    bool  showOsdClock      = false;   // Optional mini corner clock HUD

    // Dynamic Weather
    bool  enabled           = true;
    float clearMinMin       = 1.0f;    // minutes
    float clearMaxMin       = 287.0f;  // minutes (avg 144m = 2 full days at 36/36)
    float stormMinMin       = 2.0f;    // minutes
    float stormMaxMin       = 10.0f;   // minutes
    float transitionMin     = 5.0f;    // minutes
    bool  persistent        = true;
    bool  variedWeather     = true;    // 50% Normal (80%), 30% Heavy (90%), 20% Tropical Storm (100%)
    bool  startupRoll       = true;    // Organic weather roll on fresh open-world load
    int   startupRainChance = 10;      // 0..100% chance to load directly into active rain

    // Debug / Live Force Controls
    int   forceMode         = 0;       // 0=Dynamic, 1=Clear, 2=Overcast, 3=Rain, 4=Heavy, 5=Custom
    int   customIntensity   = 75;      // 0..100
    int   instantTransSec   = 3;       // 1..60
    int   commandId         = 0;
    int   commandAction     = 0;       // 1=Clear, 2=Overcast, 3=Rain, 4=Heavy, 5=ResetTimer, 6=Custom, 7=TestLoadRoll
};

struct DayCyclePreset
{
    const char *name;
    int         dayMin;
    int         nightMin;
    bool        syncPc;
};

struct RainPreset
{
    const char *name;
    float       clearMin;
    float       clearMax;
    float       stormMin;
    float       stormMax;
    float       transMin;
    bool        matchCycle; // auto-scale ClearMax to ~1.5x current full in-game day
};

static constexpr DayCyclePreset kDayPresets[] = {
    // 4:1 Vanilla Ratio
    { "Default (24m / 6m - 4:1 Vanilla)",       24,   6, false }, // 0
    { "36m / 9m (4:1 Vanilla Ratio)",           36,   9, false }, // 1
    { "48m / 12m (4:1 Vanilla Ratio)",          48,  12, false }, // 2
    { "60m / 15m (4:1 Vanilla Ratio)",          60,  15, false }, // 3
    // 1:1 Balanced Ratio
    { "24m / 24m (1:1)",                        24,  24, false }, // 4
    { "Mod Default (36m / 36m - 1:1)",          36,  36, false }, // 5
    { "48m / 48m (1:1)",                        48,  48, false }, // 6
    { "60m / 60m (1:1 - 2h Full Day)",          60,  60, false }, // 7
    // Real Speed & Experimental
    { "1:1 Real Speed (720m / 720m)",          720, 720, false }, // 8
    { "Real Time - PC Clock (Experimental)",   720, 720, true  }, // 9
};
static constexpr int kNumDayPresets    = static_cast<int>(sizeof(kDayPresets) / sizeof(kDayPresets[0]));
static constexpr int kDefaultDayPreset = 5; // Mod Default (36m / 36m)

static constexpr RainPreset kRainPresets[] = {
    { "Monsoon (Very Frequent, avg 15m)",       1.0f,  29.0f, 3.0f, 12.0f,  3.0f, false }, // 0
    { "Frequent Tropical (avg 30m)",            1.0f,  59.0f, 3.0f, 10.0f,  4.0f, false }, // 1
    { "Balanced / Vanilla Avg (avg 45m)",       1.0f,  89.0f, 2.0f,  8.0f,  5.0f, false }, // 2
    { "Regular Tropical (avg 72m)",             1.0f, 143.0f, 2.0f, 10.0f,  5.0f, false }, // 3
    { "Occasional Rain (avg 108m)",             1.0f, 215.0f, 3.0f, 12.0f,  5.0f, false }, // 4
    { "Mod Default (avg 144m - 2 Days)",        1.0f, 287.0f, 2.0f, 10.0f,  5.0f, false }, // 5
    { "Rare Showers (avg 180m)",                1.0f, 359.0f, 4.0f, 18.0f,  6.0f, false }, // 6
    { "Long Tropical Storms (avg 144m, 5-20m)", 1.0f, 287.0f, 5.0f, 20.0f, 10.0f, false }, // 7
    { "Auto-Match Cycle (~2 In-Game Days)",     1.0f, 287.0f, 2.0f, 10.0f,  5.0f, true  }, // 8
};
static constexpr int kNumRainPresets    = static_cast<int>(sizeof(kRainPresets) / sizeof(kRainPresets[0]));
static constexpr int kDefaultRainPreset = 5; // Mod Default (avg 144m = 2 days at 36/36)

struct CustomDayPreset
{
    std::string name;
    bool  dayCycleEnabled  = true;
    int   dayDurationMin   = 24;
    int   nightDurationMin = 24;
    bool  allowIdleTime    = true;
    bool  syncPcClock      = false;
    bool  persistentTime   = false;
};

struct CustomRainPreset
{
    std::string name;
    bool  enabled           = true;
    float clearMinMin       = 1.0f;
    float clearMaxMin       = 143.0f;
    float stormMinMin       = 2.0f;
    float stormMaxMin       = 10.0f;
    float transitionMin     = 5.0f;
    bool  persistent        = true;
    bool  variedWeather     = true;
    bool  startupRoll       = true;
    int   startupRainChance = 25;
};

#pragma pack(push, 1)
struct LiveTelemetryRaw
{
    unsigned int magic;           // 0x4C334346 ("FC3L")
    unsigned int tickCount;       // +0x04
    float        timerSec;        // +0x08
    float        stormFactor;     // +0x0C
    float        interpFrom;      // +0x10
    float        interpTo;        // +0x14
    float        interpDuration;  // +0x18
    float        interpElapsed;   // +0x1C
    float        overrideBlend;   // +0x20
    float        tplClearMin;     // +0x24
    float        tplClearMax;     // +0x28
    float        tplStormMin;     // +0x2C
    float        tplStormMax;     // +0x30
    float        tplTransition;   // +0x34
    float        currentStorm;    // +0x38
    unsigned int statusFlags;     // +0x3C
    float        timeOfDaySec;    // +0x40 (0..86400)
    unsigned int dayStatus;       // +0x44
};
#pragma pack(pop)
static_assert(sizeof(LiveTelemetryRaw) == 72, "LiveTelemetryRaw must be 72 bytes");

// ============================================================================
// Global State
// ============================================================================
static char g_binDir[MAX_PATH]      = {};
static char g_iniPath[MAX_PATH]     = {};
static char g_livePath[MAX_PATH]    = {};
static char g_presetsPath[MAX_PATH] = {};

static WeatherConfig                 g_cfg;
static std::vector<CustomDayPreset>  g_customDayPresets;
static std::vector<CustomRainPreset> g_customRainPresets;
static int                           g_selectedDayPreset   = kDefaultDayPreset;
static int                           g_selectedRainPreset  = kDefaultRainPreset;
static char                          g_newDayPresetBuf[64]  = "";
static char                          g_newRainPresetBuf[64] = "";
static char                          g_statusMsg[160]       = "Ready.";
static bool                          g_autoApply            = true;
static bool                          g_initialized          = false;

static LiveTelemetryRaw            g_live              = {};
static bool                        g_liveValid         = false;
static bool                        g_liveOnline        = false;
static bool                        g_liveSeenSession   = false;
static DWORD                       g_addonStartTick    = 0;
static DWORD                       g_lastLivePoll      = 0;
static DWORD                       g_lastLiveTick      = 0;
static DWORD                       g_lastTickChange    = 0;

static int clamp_int(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static float clamp_flt(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// ============================================================================
// Live Engine CCloudDome Control & Telemetry (FC3_d3d11.dll DX11 v1.06)
// ============================================================================
// Verified RVAs (ImageBase 0x10000000):
//   CDynamicEnvironmentManager::Update -> call CCloudDome::Update (+0x0133D6B3)
//   CCloudDome::Update (__stdcall, ret 0x10)                      +0x0186E740
//   SkyRenderState double-buffer write-array slot                 +0x02848588
//   debug_renderSkyClouds (uint32_t 0/1)                          +0x0284B99C
//   SetCloudTexture (__cdecl, int idx)                            +0x01AAC000
//   SetStormTexture (__cdecl, int idx)                            +0x01AABEF0
//   RandomizeCloudTexture (__cdecl, void)                         +0x01AABF90
static constexpr uintptr_t kRvaCloudHookSig    = 0x0133D6A7;
static constexpr uintptr_t kRvaCloudCallOp     = 0x0133D6B3;
static constexpr uintptr_t kRvaCloudCallRel    = 0x0133D6B4;
static constexpr int32_t   kVanillaCloudRel    = 0x00531088;
static constexpr uintptr_t kRvaCloudOrigFn     = 0x0186E740;
static constexpr uintptr_t kRvaSkyWritePool    = 0x02848588;
static constexpr uintptr_t kRvaRenderSkyClouds = 0x0284B99C;
static constexpr uintptr_t kRvaSetCloudTexFn   = 0x01AAC000;
static constexpr uintptr_t kRvaSetCloudTexSig  = 0x01AAC04E;
static constexpr uintptr_t kRvaSetStormTexFn   = 0x01AABEF0;
static constexpr uintptr_t kRvaSetStormTexSig  = 0x01AABF3E;

// Offsets inside CCloudManager (cloudMgr = envMgr + 0x760)
static constexpr uintptr_t kOffCmHandle         = 0x00; // uint32_t skyState handle (& 0xFFFFFF)
static constexpr uintptr_t kOffCmCloudTexArr    = 0x04; // CResourceHandle* (8 bytes each)
static constexpr uintptr_t kOffCmCloudTexCount  = 0x08; // uint32_t
static constexpr uintptr_t kOffCmStormTexArr    = 0x10; // CResourceHandle* (8 bytes each)
static constexpr uintptr_t kOffCmStormTexCount  = 0x14; // uint32_t
static constexpr uintptr_t kOffCmActiveCloudTex = 0x1C; // CResourceHandle { ptr, loaded }
static constexpr uintptr_t kOffCmActiveStormTex = 0x24; // CResourceHandle { ptr, loaded }
static constexpr uintptr_t kOffCmWindSpeed      = 0xA4; // float (multiplied by 0.1 * 0.0003 * dt)

// Offsets inside SkyRenderState (write buffer returned by SkyPoolLookup)
static constexpr uintptr_t kOffSkyBlend         = 0x0B8; // float: 0=Cloud 100%, 0.5=Invisible 0%, 1=Storm 100%
static constexpr uintptr_t kOffSkyCloudTexObj   = 0x0BC; // texture obj ptr ([res+0x30])
static constexpr uintptr_t kOffSkyStormTexObj   = 0x0C0; // texture obj ptr ([res+0x30])
static constexpr uintptr_t kOffSkyCloudAngle    = 0x218; // float radians [0, 2*pi)
static constexpr uintptr_t kOffSkyMaskScale     = 0x2A4; // float CloudMaskScale
static constexpr uintptr_t kOffSkyMaskOffset    = 0x2A8; // float CloudMaskOffset
static constexpr uintptr_t kOffSkyCloudSettingZ = 0x374; // float CloudSettings.z
static constexpr uintptr_t kOffSkyCloudSettingW = 0x378; // float CloudSettings.w

static constexpr float kPiF    = 3.14159265358979323846f;
static constexpr float kTwoPiF = 6.28318530717958647692f;

using CloudDomeUpdateFn = void(__stdcall *)(void *cloudMgr, float dt, float *pTimeOfDay, float stormFactor);
using SetIndexTexFn     = void(__cdecl *)(int idx);

struct CloudDomeControls
{
    bool  smoothFadeOnSwap = true;
    float fadeDurationSec  = 2.0f;  // 0.4..10.0s total (half fade-out, swap at 0.5, half fade-in)
    bool  overrideDrift    = false;
    float driftMult        = 1.0f;  // 0.0..50.0x
    bool  overrideAngle    = false;
    float manualAngleDeg   = 0.0f;  // 0..360 deg
    bool  overrideBlend    = false;
    float blendValue       = 0.0f;  // 0.0..1.0
    bool  overrideShader   = false;
    float maskScale        = 1.0f;
    float maskOffset       = 0.0f;
    float cloudSettingZ    = 0.0f;
    float cloudSettingW    = 0.0f;
};

struct CloudDomeTelemetry
{
    DWORD     lastHookTick    = 0;
    uint32_t  hookCalls       = 0;
    uint32_t  cloudTexCount   = 0;
    uint32_t  stormTexCount   = 0;
    int       activeCloudIdx  = -1;
    int       activeStormIdx  = -1;
    uint32_t  pinnedCloudCnt  = 0;
    uint32_t  pinnedStormCnt  = 0;
    uint32_t  renderCloudsVal = 1;
    float     vanillaStormArg = 0.0f;
    float     appliedBlend    = 0.0f;
    float     vanillaWind     = 0.0f;
    float     liveAngleRad    = 0.0f;
    uintptr_t cloudTexObj     = 0;
    uintptr_t stormTexObj     = 0;
    float     liveMaskScale   = 1.0f;
    float     liveMaskOffset  = 0.0f;
    float     liveSettingZ    = 0.0f;
    float     liveSettingW    = 0.0f;
    bool      vanillaShaderOk = false;
    float     origMaskScale   = 1.0f;
    float     origMaskOffset  = 0.0f;
    float     origSettingZ    = 0.0f;
    float     origSettingW    = 0.0f;
    int       fadePhase       = 0;   // 0=idle, 1=fading out, 2=fading in
    int       fadeTargetIdx   = -1;
    float     fadeProgress    = 0.0f;
};

// Atomic UI -> Main-Thread commands
static volatile LONG      g_reqCloudTexIdx      = -1;
static volatile LONG      g_reqStormTexIdx      = -1;
static volatile LONG      g_reqRandomizeCloud   = 0;
static volatile LONG      g_reqRenderClouds     = -1; // -1=none, 0=OFF, 1=ON
static volatile LONG      g_reqResetCloudDebug  = 0;

static volatile LONG      g_cloudHookAttempted  = 0;
static volatile LONG      g_cloudHookInstalled  = 0;
static volatile LONG      g_cloudHookActive     = 0;
static HMODULE            g_fc3Mod              = nullptr;
static uintptr_t          g_fc3Base             = 0;
static CloudDomeUpdateFn  g_origCloudUpdate     = nullptr;

static CloudDomeControls  g_cloudCtrl;
static CloudDomeTelemetry g_cloudTelem;

// Main-thread-only internal state (touched exclusively inside hook_cloud_update)
static uintptr_t          g_mtLastCloudMgr      = 0;
static uintptr_t          g_mtLastCloudArr      = 0;
static int                g_mtFadePhase         = 0;
static int                g_mtFadeTargetIdx     = -1;
static float              g_mtFadeTimer         = 0.0f;
static float              g_mtFadeHalfDur       = 1.0f;
static float              g_mtFadeStartBlend    = 0.0f;
static bool               g_mtShaderOverridden  = false;
static int                g_mtShaderRestoreLeft = 0;
static uint32_t           g_mtRngStep           = 0;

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

static inline bool is_plausible_ptr(uintptr_t p)
{
    return (p >= 0x10000u && p < 0xFFF00000u);
}

// Pin every CResourceHandle in CloudTextures[] or StormTextures[] on the main thread.
// Keeping loaded=1 in the array ensures SetCloudTexture's CResourceHandle::Copy never drops
// the previously-active texture's load refcount to 0 while the render thread / GPU still holds
// skyState_READ->cloudTexObj, eliminating D3D11 use-after-free crashes and swap hitching.
// On map unload, CCloudManager::Cleanup (0x1186C003 / 0x1186C075) automatically calls Unload()
// for every array slot with loaded==1, so zero VRAM leaks occur.
static uint32_t pin_tex_array_main_thread(uintptr_t arrPtr, uint32_t count)
{
    if (!is_plausible_ptr(arrPtr) || count == 0 || count > 32) return 0;
    uint32_t loadedNow = 0;
    for (uint32_t i = 0; i < count; ++i)
    {
        uintptr_t entryAddr = arrPtr + i * 8;
        uintptr_t resPtr    = *reinterpret_cast<const uintptr_t *>(entryAddr);
        uint8_t  *pLoaded   = reinterpret_cast<uint8_t *>(entryAddr + 4);
        if (is_plausible_ptr(resPtr))
        {
            if (*pLoaded == 0)
            {
                uintptr_t vtbl = *reinterpret_cast<const uintptr_t *>(resPtr);
                if (is_plausible_ptr(vtbl))
                {
                    using LoadFn = void(__thiscall *)(void *);
                    auto loadFn = *reinterpret_cast<const LoadFn *>(vtbl + 0x08);
                    if (is_plausible_ptr(reinterpret_cast<uintptr_t>(loadFn)))
                    {
                        *pLoaded = 1;
                        loadFn(reinterpret_cast<void *>(resPtr));
                    }
                }
            }
            if (*pLoaded != 0) ++loadedNow;
        }
    }
    return loadedNow;
}

static uint32_t count_pinned_array(uintptr_t arrPtr, uint32_t count)
{
    if (!is_plausible_ptr(arrPtr) || count == 0 || count > 32) return 0;
    uint32_t n = 0;
    for (uint32_t i = 0; i < count; ++i)
    {
        uintptr_t entryAddr = arrPtr + i * 8;
        uintptr_t resPtr    = *reinterpret_cast<const uintptr_t *>(entryAddr);
        uint8_t   loaded    = *reinterpret_cast<const uint8_t *>(entryAddr + 4);
        if (is_plausible_ptr(resPtr) && loaded != 0) ++n;
    }
    return n;
}

static int find_active_tex_index(uintptr_t arrPtr, uint32_t count, uintptr_t activePtr)
{
    if (!is_plausible_ptr(arrPtr) || !is_plausible_ptr(activePtr) || count == 0 || count > 32)
        return -1;
    for (uint32_t i = 0; i < count; ++i)
    {
        uintptr_t entryPtr = *reinterpret_cast<const uintptr_t *>(arrPtr + i * 8);
        if (entryPtr == activePtr) return static_cast<int>(i);
    }
    return -1;
}

static uintptr_t resolve_sky_write_state(void *cloudMgr)
{
    if (!cloudMgr || !g_fc3Base) return 0;
    uint32_t handle = (*reinterpret_cast<const uint32_t *>(cloudMgr)) & 0x00FFFFFFu;
    if (handle == 0x00FFFFFFu || handle > 4096u) return 0;
    uintptr_t pVec = *reinterpret_cast<const uintptr_t *>(g_fc3Base + kRvaSkyWritePool);
    if (!is_plausible_ptr(pVec)) return 0;
    uintptr_t arr  = *reinterpret_cast<const uintptr_t *>(pVec);
    if (!is_plausible_ptr(arr)) return 0;
    uintptr_t state = *reinterpret_cast<const uintptr_t *>(arr + handle * 4);
    return is_plausible_ptr(state) ? state : 0;
}

struct ScopedHookCounter
{
    ScopedHookCounter()  { InterlockedIncrement(&g_cloudHookActive); }
    ~ScopedHookCounter() { InterlockedDecrement(&g_cloudHookActive); }
};

static __attribute__((force_align_arg_pointer)) void __stdcall hook_cloud_update(
    void *cloudMgr, float dt, float *pTimeOfDay, float stormFactor)
{
    ScopedHookCounter guard;

    if (!cloudMgr || !g_origCloudUpdate || !g_fc3Base)
    {
        if (g_origCloudUpdate) g_origCloudUpdate(cloudMgr, dt, pTimeOfDay, stormFactor);
        return;
    }

    uintptr_t cm = reinterpret_cast<uintptr_t>(cloudMgr);
    uintptr_t cloudArr   = *reinterpret_cast<const uintptr_t *>(cm + kOffCmCloudTexArr);
    uint32_t  cloudCount = *reinterpret_cast<const uint32_t  *>(cm + kOffCmCloudTexCount);
    uintptr_t stormArr   = *reinterpret_cast<const uintptr_t *>(cm + kOffCmStormTexArr);
    uint32_t  stormCount = *reinterpret_cast<const uint32_t  *>(cm + kOffCmStormTexCount);
    if (cloudCount > 32) cloudCount = 0;
    if (stormCount > 32) stormCount = 0;

    // Detect map/session reload and clear transient fade / shader baseline
    if (cm != g_mtLastCloudMgr || cloudArr != g_mtLastCloudArr)
    {
        g_mtLastCloudMgr      = cm;
        g_mtLastCloudArr      = cloudArr;
        g_mtFadePhase         = 0;
        g_mtFadeTargetIdx     = -1;
        g_mtFadeTimer         = 0.0f;
        g_mtShaderOverridden  = false;
        g_mtShaderRestoreLeft = 0;
        g_cloudTelem.vanillaShaderOk = false;
    }

    // Handle full reset request on main thread
    if (InterlockedExchange(&g_reqResetCloudDebug, 0) != 0)
    {
        g_mtFadePhase     = 0;
        g_mtFadeTargetIdx = -1;
        *reinterpret_cast<uint32_t *>(g_fc3Base + kRvaRenderSkyClouds) = 1u;
        if (g_mtShaderOverridden)
        {
            g_mtShaderOverridden  = false;
            g_mtShaderRestoreLeft = 3;
        }
    }

    // Apply debug_renderSkyClouds toggle on main thread
    LONG reqRender = InterlockedExchange(&g_reqRenderClouds, -1);
    if (reqRender == 0 || reqRender == 1)
    {
        *reinterpret_cast<uint32_t *>(g_fc3Base + kRvaRenderSkyClouds) = static_cast<uint32_t>(reqRender);
    }

    uintptr_t activeCloudPtr = *reinterpret_cast<const uintptr_t *>(cm + kOffCmActiveCloudTex);
    uintptr_t activeStormPtr = *reinterpret_cast<const uintptr_t *>(cm + kOffCmActiveStormTex);
    int curCloudIdx = find_active_tex_index(cloudArr, cloudCount, activeCloudPtr);
    int curStormIdx = find_active_tex_index(stormArr, stormCount, activeStormPtr);

    // Handle StormTexture switch request (main thread + pinned array)
    LONG reqStorm = InterlockedExchange(&g_reqStormTexIdx, -1);
    if (reqStorm >= 0 && static_cast<uint32_t>(reqStorm) < stormCount && reqStorm != curStormIdx)
    {
        pin_tex_array_main_thread(stormArr, stormCount);
        auto setStormFn = reinterpret_cast<SetIndexTexFn>(g_fc3Base + kRvaSetStormTexFn);
        setStormFn(static_cast<int>(reqStorm));
    }

    // Handle Randomize / CloudTexture switch request (main thread + pinned array)
    LONG reqCloud = InterlockedExchange(&g_reqCloudTexIdx, -1);
    if (InterlockedExchange(&g_reqRandomizeCloud, 0) != 0 && cloudCount > 1)
    {
        uint32_t r = (GetTickCount() ^ (++g_mtRngStep * 2654435761u));
        int pick = static_cast<int>(r % (cloudCount - 1));
        if (curCloudIdx >= 0 && pick >= curCloudIdx) ++pick;
        reqCloud = pick;
    }

    if (reqCloud >= 0 && static_cast<uint32_t>(reqCloud) < cloudCount)
    {
        // Pin all CloudTextures before swapping so old D3D11 SRV stays alive for in-flight GPU frames
        // and the new texture starts streaming immediately during any fade-out.
        pin_tex_array_main_thread(cloudArr, cloudCount);

        bool canSmooth = g_cloudCtrl.smoothFadeOnSwap &&
                         !g_cloudCtrl.overrideBlend &&
                         stormFactor <= 0.45f &&
                         g_cloudCtrl.fadeDurationSec >= 0.4f;
        if (reqCloud != curCloudIdx)
        {
            if (canSmooth)
            {
                g_mtFadePhase      = 1;
                g_mtFadeTargetIdx  = static_cast<int>(reqCloud);
                g_mtFadeTimer      = 0.0f;
                g_mtFadeHalfDur    = std::max(0.2f, g_cloudCtrl.fadeDurationSec * 0.5f);
                g_mtFadeStartBlend = clamp_flt(stormFactor, 0.0f, 0.49f);
            }
            else
            {
                g_mtFadePhase     = 0;
                g_mtFadeTargetIdx = -1;
                auto setCloudFn = reinterpret_cast<SetIndexTexFn>(g_fc3Base + kRvaSetCloudTexFn);
                setCloudFn(static_cast<int>(reqCloud));
            }
        }
    }

    // Compute effective stormFactor (blend arg) for CCloudDome::Update
    float effectiveStorm = stormFactor;
    float fadeProg       = 0.0f;
    if (g_cloudCtrl.overrideBlend)
    {
        g_mtFadePhase     = 0;
        g_mtFadeTargetIdx = -1;
        effectiveStorm    = clamp_flt(g_cloudCtrl.blendValue, 0.0f, 1.0f);
    }
    else if (g_mtFadePhase != 0)
    {
        float stepDt = std::isfinite(dt) ? clamp_flt(dt, 0.0f, 0.25f) : 0.016f;
        g_mtFadeTimer += stepDt;
        float t = clamp_flt(g_mtFadeTimer / g_mtFadeHalfDur, 0.0f, 1.0f);
        float s = t * t * (3.0f - 2.0f * t);

        if (g_mtFadePhase == 1)
        {
            effectiveStorm = g_mtFadeStartBlend + (0.50f - g_mtFadeStartBlend) * s;
            fadeProg       = t * 0.5f;
            if (t >= 1.0f)
            {
                if (g_mtFadeTargetIdx >= 0 && static_cast<uint32_t>(g_mtFadeTargetIdx) < cloudCount)
                {
                    auto setCloudFn = reinterpret_cast<SetIndexTexFn>(g_fc3Base + kRvaSetCloudTexFn);
                    setCloudFn(g_mtFadeTargetIdx);
                }
                g_mtFadePhase  = 2;
                g_mtFadeTimer  = 0.0f;
                effectiveStorm = 0.50f;
                fadeProg       = 0.5f;
            }
        }
        else // g_mtFadePhase == 2
        {
            float targetEnd = clamp_flt(stormFactor, 0.0f, 1.0f);
            effectiveStorm  = 0.50f + (targetEnd - 0.50f) * s;
            fadeProg        = 0.5f + t * 0.5f;
            if (t >= 1.0f)
            {
                g_mtFadePhase     = 0;
                g_mtFadeTargetIdx = -1;
                effectiveStorm    = targetEnd;
                fadeProg          = 1.0f;
            }
        }
    }

    // Temporarily scale cloudMgr->windSpeed (+0xA4) around orig call when Drift Override is ON
    float *pWindSpeed    = reinterpret_cast<float *>(cm + kOffCmWindSpeed);
    float  savedWind     = *pWindSpeed;
    bool   modifiedWind  = false;
    if (g_cloudCtrl.overrideDrift && std::isfinite(savedWind))
    {
        float baseW  = (std::fabs(savedWind) > 0.001f) ? savedWind : 10.0f;
        *pWindSpeed  = baseW * clamp_flt(g_cloudCtrl.driftMult, 0.0f, 100.0f);
        modifiedWind = true;
    }

    // Call original engine CCloudDome::Update (updates skyState + calls SyncCloudTextures)
    g_origCloudUpdate(cloudMgr, dt, pTimeOfDay, effectiveStorm);

    if (modifiedWind)
        *pWindSpeed = savedWind;

    // Re-read active pointers after any swap + resolve frame's SkyRenderState write buffer
    activeCloudPtr = *reinterpret_cast<const uintptr_t *>(cm + kOffCmActiveCloudTex);
    activeStormPtr = *reinterpret_cast<const uintptr_t *>(cm + kOffCmActiveStormTex);
    uintptr_t skyState = resolve_sky_write_state(cloudMgr);

    if (skyState)
    {
        float curMaskScale  = *reinterpret_cast<const float *>(skyState + kOffSkyMaskScale);
        float curMaskOffset = *reinterpret_cast<const float *>(skyState + kOffSkyMaskOffset);
        float curSettingZ   = *reinterpret_cast<const float *>(skyState + kOffSkyCloudSettingZ);
        float curSettingW   = *reinterpret_cast<const float *>(skyState + kOffSkyCloudSettingW);

        if (!g_cloudTelem.vanillaShaderOk &&
            std::isfinite(curMaskScale) && std::isfinite(curMaskOffset) &&
            std::isfinite(curSettingZ)  && std::isfinite(curSettingW))
        {
            g_cloudTelem.origMaskScale   = curMaskScale;
            g_cloudTelem.origMaskOffset  = curMaskOffset;
            g_cloudTelem.origSettingZ    = curSettingZ;
            g_cloudTelem.origSettingW    = curSettingW;
            g_cloudTelem.vanillaShaderOk = true;
        }

        // Manual sky rotation angle (0..360 deg -> 0..2*pi rad)
        if (g_cloudCtrl.overrideAngle)
        {
            float rad = clamp_flt(g_cloudCtrl.manualAngleDeg, 0.0f, 360.0f) * (kPiF / 180.0f);
            if (rad >= kTwoPiF) rad = 0.0f;
            *reinterpret_cast<float *>(skyState + kOffSkyCloudAngle) = rad;
        }

        // Advanced CloudDome shader constants (with 3-frame double-buffer restore on disable)
        if (g_cloudCtrl.overrideShader && g_cloudTelem.vanillaShaderOk)
        {
            g_mtShaderOverridden  = true;
            g_mtShaderRestoreLeft = 0;
            *reinterpret_cast<float *>(skyState + kOffSkyMaskScale)     = g_cloudCtrl.maskScale;
            *reinterpret_cast<float *>(skyState + kOffSkyMaskOffset)    = g_cloudCtrl.maskOffset;
            *reinterpret_cast<float *>(skyState + kOffSkyCloudSettingZ) = g_cloudCtrl.cloudSettingZ;
            *reinterpret_cast<float *>(skyState + kOffSkyCloudSettingW) = g_cloudCtrl.cloudSettingW;
        }
        else if (g_mtShaderOverridden)
        {
            g_mtShaderOverridden  = false;
            g_mtShaderRestoreLeft = 3;
        }

        if (g_mtShaderRestoreLeft > 0 && g_cloudTelem.vanillaShaderOk)
        {
            *reinterpret_cast<float *>(skyState + kOffSkyMaskScale)     = g_cloudTelem.origMaskScale;
            *reinterpret_cast<float *>(skyState + kOffSkyMaskOffset)    = g_cloudTelem.origMaskOffset;
            *reinterpret_cast<float *>(skyState + kOffSkyCloudSettingZ) = g_cloudTelem.origSettingZ;
            *reinterpret_cast<float *>(skyState + kOffSkyCloudSettingW) = g_cloudTelem.origSettingW;
            --g_mtShaderRestoreLeft;
        }

        // Publish live telemetry for UI thread
        g_cloudTelem.appliedBlend   = *reinterpret_cast<const float *>(skyState + kOffSkyBlend);
        g_cloudTelem.liveAngleRad   = *reinterpret_cast<const float *>(skyState + kOffSkyCloudAngle);
        g_cloudTelem.cloudTexObj    = *reinterpret_cast<const uintptr_t *>(skyState + kOffSkyCloudTexObj);
        g_cloudTelem.stormTexObj    = *reinterpret_cast<const uintptr_t *>(skyState + kOffSkyStormTexObj);
        g_cloudTelem.liveMaskScale  = *reinterpret_cast<const float *>(skyState + kOffSkyMaskScale);
        g_cloudTelem.liveMaskOffset = *reinterpret_cast<const float *>(skyState + kOffSkyMaskOffset);
        g_cloudTelem.liveSettingZ   = *reinterpret_cast<const float *>(skyState + kOffSkyCloudSettingZ);
        g_cloudTelem.liveSettingW   = *reinterpret_cast<const float *>(skyState + kOffSkyCloudSettingW);
    }

    g_cloudTelem.cloudTexCount   = cloudCount;
    g_cloudTelem.stormTexCount   = stormCount;
    g_cloudTelem.activeCloudIdx  = find_active_tex_index(cloudArr, cloudCount, activeCloudPtr);
    g_cloudTelem.activeStormIdx  = find_active_tex_index(stormArr, stormCount, activeStormPtr);
    g_cloudTelem.pinnedCloudCnt  = count_pinned_array(cloudArr, cloudCount);
    g_cloudTelem.pinnedStormCnt  = count_pinned_array(stormArr, stormCount);
    g_cloudTelem.renderCloudsVal = *reinterpret_cast<const uint32_t *>(g_fc3Base + kRvaRenderSkyClouds);
    g_cloudTelem.vanillaStormArg = stormFactor;
    g_cloudTelem.vanillaWind     = savedWind;
    g_cloudTelem.fadePhase       = g_mtFadePhase;
    g_cloudTelem.fadeTargetIdx   = g_mtFadeTargetIdx;
    g_cloudTelem.fadeProgress    = fadeProg;
    g_cloudTelem.hookCalls++;
    g_cloudTelem.lastHookTick    = GetTickCount();
}

static bool install_cloud_hook()
{
    if (g_cloudHookInstalled) return true;
    if (InterlockedCompareExchange(&g_cloudHookAttempted, 1, 0) != 0)
        return g_cloudHookInstalled != 0;

    g_fc3Mod = GetModuleHandleA("FC3_d3d11.dll");
    if (!g_fc3Mod)
    {
        InterlockedExchange(&g_cloudHookAttempted, 0); // retry later if not yet loaded
        return false;
    }
    g_fc3Base = reinterpret_cast<uintptr_t>(g_fc3Mod);

    // Relocation-free signatures from FC3_d3d11.dll DX11 v1.06
    static const uint8_t kSigHookSite[17] = {
        0x8D, 0x83, 0x60, 0x07, 0x00, 0x00,
        0xF3, 0x0F, 0x11, 0x04, 0x24,
        0x50,
        0xE8, 0x88, 0x10, 0x53, 0x00
    };
    static const uint8_t kSigOrigFn[12] = {
        0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF0, 0x81, 0xEC, 0xF4, 0x00, 0x00, 0x00
    };
    static const uint8_t kSigSetCloud[17] = {
        0x8B, 0x4D, 0x08,
        0x3B, 0x88, 0x68, 0x07, 0x00, 0x00,
        0x73, 0x27,
        0x8B, 0x90, 0x64, 0x07, 0x00, 0x00
    };
    static const uint8_t kSigSetStorm[17] = {
        0x8B, 0x4D, 0x08,
        0x3B, 0x88, 0x74, 0x07, 0x00, 0x00,
        0x73, 0x27,
        0x8B, 0x90, 0x70, 0x07, 0x00, 0x00
    };

    uintptr_t aSite  = g_fc3Base + kRvaCloudHookSig;
    uintptr_t aOrig  = g_fc3Base + kRvaCloudOrigFn;
    uintptr_t aCloud = g_fc3Base + kRvaSetCloudTexSig;
    uintptr_t aStorm = g_fc3Base + kRvaSetStormTexSig;

    if (!is_valid_read_ptr(aSite,  sizeof(kSigHookSite)) ||
        !is_valid_read_ptr(aOrig,  sizeof(kSigOrigFn))   ||
        !is_valid_read_ptr(aCloud, sizeof(kSigSetCloud)) ||
        !is_valid_read_ptr(aStorm, sizeof(kSigSetStorm)) ||
        !is_valid_read_ptr(g_fc3Base + kRvaSkyWritePool, 4) ||
        !is_valid_read_ptr(g_fc3Base + kRvaRenderSkyClouds, 4))
    {
        return false;
    }

    if (memcmp(reinterpret_cast<const void *>(aSite),  kSigHookSite, sizeof(kSigHookSite)) != 0 ||
        memcmp(reinterpret_cast<const void *>(aOrig),  kSigOrigFn,   sizeof(kSigOrigFn))   != 0 ||
        memcmp(reinterpret_cast<const void *>(aCloud), kSigSetCloud, sizeof(kSigSetCloud)) != 0 ||
        memcmp(reinterpret_cast<const void *>(aStorm), kSigSetStorm, sizeof(kSigSetStorm)) != 0)
    {
        return false;
    }

    g_origCloudUpdate = reinterpret_cast<CloudDomeUpdateFn>(aOrig);

    uintptr_t callOpAddr  = g_fc3Base + kRvaCloudCallOp;
    uintptr_t callRelAddr = g_fc3Base + kRvaCloudCallRel;
    uintptr_t hookAddr    = reinterpret_cast<uintptr_t>(&hook_cloud_update);
    int32_t   newRel      = static_cast<int32_t>(hookAddr - (callOpAddr + 5u));

    DWORD oldProt = 0;
    if (!VirtualProtect(reinterpret_cast<LPVOID>(callRelAddr), 4, PAGE_EXECUTE_READWRITE, &oldProt))
        return false;

    InterlockedExchange(reinterpret_cast<volatile LONG *>(callRelAddr), static_cast<LONG>(newRel));
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<LPCVOID>(callOpAddr), 5);

    DWORD tmpProt = 0;
    VirtualProtect(reinterpret_cast<LPVOID>(callRelAddr), 4, oldProt, &tmpProt);

    InterlockedExchange(&g_cloudHookInstalled, 1);
    return true;
}

static void uninstall_cloud_hook(bool processTerminating)
{
    if (!g_cloudHookInstalled || processTerminating) return;

    // Restore debug_renderSkyClouds to ON before unhooking
    if (g_fc3Base && is_valid_read_ptr(g_fc3Base + kRvaRenderSkyClouds, 4))
        *reinterpret_cast<uint32_t *>(g_fc3Base + kRvaRenderSkyClouds) = 1u;

    uintptr_t callOpAddr  = g_fc3Base + kRvaCloudCallOp;
    uintptr_t callRelAddr = g_fc3Base + kRvaCloudCallRel;
    DWORD oldProt = 0;
    if (VirtualProtect(reinterpret_cast<LPVOID>(callRelAddr), 4, PAGE_EXECUTE_READWRITE, &oldProt))
    {
        InterlockedExchange(reinterpret_cast<volatile LONG *>(callRelAddr), static_cast<LONG>(kVanillaCloudRel));
        FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<LPCVOID>(callOpAddr), 5);
        DWORD tmpProt = 0;
        VirtualProtect(reinterpret_cast<LPVOID>(callRelAddr), 4, oldProt, &tmpProt);
    }

    InterlockedExchange(&g_cloudHookInstalled, 0);
    for (int i = 0; i < 200 && InterlockedCompareExchange(&g_cloudHookActive, 0, 0) > 0; ++i)
        Sleep(1);
}

static bool save_cloud_debug_snapshot()
{
    char path[MAX_PATH];
    snprintf(path, sizeof(path), "%sCloudDebugLog.txt", g_binDir);

    const auto &t = g_cloudTelem;
    const auto &c = g_cloudCtrl;
    float angleDeg = std::isfinite(t.liveAngleRad) ? (t.liveAngleRad * (180.0f / kPiF)) : 0.0f;

    char buf[2048];
    snprintf(buf, sizeof(buf),
        "=== FC3 CCloudDome Live Debug Snapshot ===\r\n"
        "HookCalls=%u | RenderSkyClouds=%u\r\n"
        "CloudTextures: count=%u active=#%d pinned=%u | cloudTexObj=0x%08X\r\n"
        "StormTextures: count=%u active=#%d pinned=%u | stormTexObj=0x%08X\r\n"
        "VanillaStormArg=%.4f | AppliedBlend=%.4f | WeatherModStorm=%.4f\r\n"
        "VanillaWindSpeed=%.4f | SkyAngle=%.4f rad (%.2f deg)\r\n"
        "\r\n"
        "[Vanilla SkyRenderState Shader Params (valid=%d)]\r\n"
        "MaskScale (+0x2A4)=%.4f | MaskOffset (+0x2A8)=%.4f\r\n"
        "CloudSettingZ (+0x374)=%.4f | CloudSettingW (+0x378)=%.4f\r\n"
        "\r\n"
        "[Live SkyRenderState Shader Params]\r\n"
        "MaskScale (+0x2A4)=%.4f | MaskOffset (+0x2A8)=%.4f\r\n"
        "CloudSettingZ (+0x374)=%.4f | CloudSettingW (+0x378)=%.4f\r\n"
        "\r\n"
        "[Active Debug Controls]\r\n"
        "SmoothFade=%d (%.1fs) | OverrideBlend=%d (%.3f)\r\n"
        "OverrideDrift=%d (%.2fx) | OverrideAngle=%d (%.1f deg)\r\n"
        "OverrideShader=%d (Scale=%.3f Offset=%.3f Z=%.3f W=%.3f)\r\n",
        t.hookCalls, t.renderCloudsVal,
        t.cloudTexCount, t.activeCloudIdx, t.pinnedCloudCnt, static_cast<unsigned>(t.cloudTexObj),
        t.stormTexCount, t.activeStormIdx, t.pinnedStormCnt, static_cast<unsigned>(t.stormTexObj),
        t.vanillaStormArg, t.appliedBlend, g_liveValid ? g_live.currentStorm : -1.0f,
        t.vanillaWind, t.liveAngleRad, angleDeg,
        t.vanillaShaderOk ? 1 : 0,
        t.origMaskScale, t.origMaskOffset, t.origSettingZ, t.origSettingW,
        t.liveMaskScale, t.liveMaskOffset, t.liveSettingZ, t.liveSettingW,
        c.smoothFadeOnSwap ? 1 : 0, c.fadeDurationSec,
        c.overrideBlend ? 1 : 0, c.blendValue,
        c.overrideDrift ? 1 : 0, c.driftMult,
        c.overrideAngle ? 1 : 0, c.manualAngleDeg,
        c.overrideShader ? 1 : 0, c.maskScale, c.maskOffset, c.cloudSettingZ, c.cloudSettingW);

    HANDLE h = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD wr = 0;
    BOOL ok = WriteFile(h, buf, static_cast<DWORD>(strlen(buf)), &wr, nullptr);
    CloseHandle(h);
    return ok != FALSE;
}

// ============================================================================
// Helpers & File I/O
// ============================================================================

static void init_paths(HMODULE hMod)
{
    char modPath[MAX_PATH] = {};
    if (GetModuleFileNameA(hMod, modPath, MAX_PATH) > 0)
    {
        char *slash = strrchr(modPath, '\\');
        if (slash) *(slash + 1) = '\0';
        strncpy(g_binDir, modPath, MAX_PATH - 1);
    }
    else
    {
        strcpy(g_binDir, ".\\");
    }
    snprintf(g_iniPath,     MAX_PATH, "%sWeatherMod.ini",     g_binDir);
    snprintf(g_livePath,    MAX_PATH, "%sWeatherLive.dat",    g_binDir);
    snprintf(g_presetsPath, MAX_PATH, "%sWeatherPresets.ini", g_binDir);
}

static bool write_text_safe(const char *path, const std::string &text)
{
    for (int attempt = 0; attempt < 5; ++attempt)
    {
        HANDLE h = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h != INVALID_HANDLE_VALUE)
        {
            DWORD written = 0;
            BOOL ok = WriteFile(h, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
            CloseHandle(h);
            return ok && written == text.size();
        }
        Sleep(15);
    }
    return false;
}

static void load_config_from_ini()
{
    WeatherConfig c;
    if (GetFileAttributesA(g_iniPath) != INVALID_FILE_ATTRIBUTES)
    {
        c.enabled           = GetPrivateProfileIntA("Weather", "Enabled", 1, g_iniPath) != 0;
        c.clearMinMin       = clamp_flt(GetPrivateProfileIntA("Weather", "ClearMin", 60, g_iniPath) / 60.0f, 0.5f, 720.0f);
        c.clearMaxMin       = clamp_flt(GetPrivateProfileIntA("Weather", "ClearMax", 8580, g_iniPath) / 60.0f, c.clearMinMin, 720.0f);
        c.stormMinMin       = clamp_flt(GetPrivateProfileIntA("Weather", "StormMin", 120, g_iniPath) / 60.0f, 0.5f, 180.0f);
        c.stormMaxMin       = clamp_flt(GetPrivateProfileIntA("Weather", "StormMax", 600, g_iniPath) / 60.0f, c.stormMinMin, 180.0f);
        c.transitionMin     = clamp_flt(GetPrivateProfileIntA("Weather", "Transition", 300, g_iniPath) / 60.0f, 0.2f, 60.0f);
        c.persistent        = GetPrivateProfileIntA("Weather", "Persistent", 1, g_iniPath) != 0;
        c.variedWeather     = GetPrivateProfileIntA("Weather", "VariedWeather", 1, g_iniPath) != 0;
        c.startupRoll       = GetPrivateProfileIntA("Weather", "StartupRoll", 1, g_iniPath) != 0;
        c.startupRainChance = clamp_int(GetPrivateProfileIntA("Weather", "StartupRainChance", 25, g_iniPath), 0, 100);
        c.forceMode         = clamp_int(GetPrivateProfileIntA("Weather", "ForceMode", 0, g_iniPath), 0, 5);
        c.customIntensity   = clamp_int(GetPrivateProfileIntA("Weather", "CustomIntensity", 75, g_iniPath), 0, 100);
        c.instantTransSec   = clamp_int(GetPrivateProfileIntA("Weather", "InstantTransition", 3, g_iniPath), 1, 60);
        c.commandId         = std::max(0, static_cast<int>(GetPrivateProfileIntA("Weather", "CommandId", 0, g_iniPath)));
        c.commandAction     = clamp_int(GetPrivateProfileIntA("Weather", "CommandAction", 0, g_iniPath), 0, 7);

        c.dayCycleEnabled   = GetPrivateProfileIntA("Weather", "DayCycleEnabled", 1, g_iniPath) != 0;
        c.dayDurationMin    = clamp_int(GetPrivateProfileIntA("Weather", "DayDuration", 24, g_iniPath), 1, 720);
        c.nightDurationMin  = clamp_int(GetPrivateProfileIntA("Weather", "NightDuration", 24, g_iniPath), 1, 720);
        c.freezeTime        = GetPrivateProfileIntA("Weather", "FreezeTime", 0, g_iniPath) != 0;
        c.allowIdleTime     = GetPrivateProfileIntA("Weather", "AllowIdleTime", 1, g_iniPath) != 0;
        c.syncPcClock       = GetPrivateProfileIntA("Weather", "SyncPcClock", 0, g_iniPath) != 0;
        c.persistentTime    = GetPrivateProfileIntA("Weather", "PersistentTime", 0, g_iniPath) != 0;
        c.timeCommandId     = std::max(0, static_cast<int>(GetPrivateProfileIntA("Weather", "TimeCommandId", 0, g_iniPath)));
        c.targetTimeMinutes = clamp_int(GetPrivateProfileIntA("Weather", "TargetTimeMinutes", 720, g_iniPath), 0, 1439);
        c.showOsdClock      = GetPrivateProfileIntA("Weather", "ShowOsdClock", 0, g_iniPath) != 0;
    }
    g_cfg = c;
}

static void save_config_to_ini(const char *statusText = nullptr)
{
    if (g_cfg.clearMaxMin < g_cfg.clearMinMin) g_cfg.clearMaxMin = g_cfg.clearMinMin;
    if (g_cfg.stormMaxMin < g_cfg.stormMinMin) g_cfg.stormMaxMin = g_cfg.stormMinMin;
    g_cfg.dayDurationMin    = clamp_int(g_cfg.dayDurationMin, 1, 720);
    g_cfg.nightDurationMin  = clamp_int(g_cfg.nightDurationMin, 1, 720);
    g_cfg.customIntensity   = clamp_int(g_cfg.customIntensity, 0, 100);
    g_cfg.startupRainChance = clamp_int(g_cfg.startupRainChance, 0, 100);
    g_cfg.instantTransSec   = clamp_int(g_cfg.instantTransSec, 1, 60);
    g_cfg.targetTimeMinutes = clamp_int(g_cfg.targetTimeMinutes, 0, 1439);

    int cMinSec = std::max(5, static_cast<int>(std::lround(g_cfg.clearMinMin * 60.0f)));
    int cMaxSec = std::max(cMinSec, static_cast<int>(std::lround(g_cfg.clearMaxMin * 60.0f)));
    int sMinSec = std::max(5, static_cast<int>(std::lround(g_cfg.stormMinMin * 60.0f)));
    int sMaxSec = std::max(sMinSec, static_cast<int>(std::lround(g_cfg.stormMaxMin * 60.0f)));
    int trSec   = std::max(1, static_cast<int>(std::lround(g_cfg.transitionMin * 60.0f)));

    char buf[2048];
    snprintf(buf, sizeof(buf),
        "; Far Cry 3 - Weather & Day/Night Configuration (v1.0)\r\n"
        "; Hot-reloaded live in-game by FC3_d3d11.dll.\r\n"
        "; Weather timers are in SECONDS; DayDuration & NightDuration are in MINUTES (1-720).\r\n"
        "\r\n"
        "[Weather]\r\n"
        "Enabled=%d\r\n"
        "ClearMin=%d\r\n"
        "ClearMax=%d\r\n"
        "StormMin=%d\r\n"
        "StormMax=%d\r\n"
        "Transition=%d\r\n"
        "Persistent=%d\r\n"
        "VariedWeather=%d\r\n"
        "StartupRoll=%d\r\n"
        "StartupRainChance=%d\r\n"
        "ForceMode=%d\r\n"
        "CustomIntensity=%d\r\n"
        "InstantTransition=%d\r\n"
        "CommandId=%d\r\n"
        "CommandAction=%d\r\n"
        "DayCycleEnabled=%d\r\n"
        "DayDuration=%d\r\n"
        "NightDuration=%d\r\n"
        "FreezeTime=%d\r\n"
        "AllowIdleTime=%d\r\n"
        "SyncPcClock=%d\r\n"
        "PersistentTime=%d\r\n"
        "TimeCommandId=%d\r\n"
        "TargetTimeMinutes=%d\r\n"
        "ShowOsdClock=%d\r\n",
        g_cfg.enabled ? 1 : 0,
        cMinSec, cMaxSec, sMinSec, sMaxSec, trSec,
        g_cfg.persistent ? 1 : 0,
        g_cfg.variedWeather ? 1 : 0,
        g_cfg.startupRoll ? 1 : 0,
        g_cfg.startupRainChance,
        g_cfg.forceMode,
        g_cfg.customIntensity,
        g_cfg.instantTransSec,
        g_cfg.commandId,
        g_cfg.commandAction,
        g_cfg.dayCycleEnabled ? 1 : 0,
        g_cfg.dayDurationMin,
        g_cfg.nightDurationMin,
        g_cfg.freezeTime ? 1 : 0,
        g_cfg.allowIdleTime ? 1 : 0,
        g_cfg.syncPcClock ? 1 : 0,
        g_cfg.persistentTime ? 1 : 0,
        g_cfg.timeCommandId,
        g_cfg.targetTimeMinutes,
        g_cfg.showOsdClock ? 1 : 0);

    if (write_text_safe(g_iniPath, buf))
        snprintf(g_statusMsg, sizeof(g_statusMsg), "%s", statusText ? statusText : "Saved to bin\\WeatherMod.ini");
    else
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Error writing bin\\WeatherMod.ini");
}

static void poll_live_telemetry()
{
    DWORD now = GetTickCount();
    if (now - g_lastLivePoll < 150) return;
    g_lastLivePoll = now;

    HANDLE h = CreateFileA(g_livePath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
    {
        g_liveValid = false;
        g_liveOnline = false;
        return;
    }

    LiveTelemetryRaw tmp = {};
    DWORD rd = 0;
    BOOL ok = ReadFile(h, &tmp, sizeof(tmp), &rd, nullptr);
    CloseHandle(h);

    if (ok && rd >= 64 && tmp.magic == 0x4C334346u)
    {
        if (rd < 72) { tmp.timeOfDaySec = -1.0f; tmp.dayStatus = 0; }
        g_live = tmp;
        g_liveValid = true;
        if (tmp.tickCount != g_lastLiveTick)
        {
            if (g_lastLiveTick != 0 || tmp.tickCount >= g_addonStartTick)
                g_liveSeenSession = true;
            g_lastLiveTick = tmp.tickCount;
            g_lastTickChange = now;
        }
        g_liveOnline = g_liveSeenSession && ((now - g_lastTickChange) < 3500);
    }
}

static std::string sanitize_preset_name(const char *raw, const char *stripPrefix)
{
    std::string nm(raw ? raw : "");
    nm.erase(std::remove(nm.begin(), nm.end(), '['), nm.end());
    nm.erase(std::remove(nm.begin(), nm.end(), ']'), nm.end());
    while (!nm.empty() && nm.front() == ' ') nm.erase(nm.begin());
    while (!nm.empty() && nm.back()  == ' ') nm.pop_back();
    if (stripPrefix)
    {
        size_t plen = strlen(stripPrefix);
        if (nm.size() > plen && _strnicmp(nm.c_str(), stripPrefix, plen) == 0)
        {
            nm.erase(0, plen);
            while (!nm.empty() && nm.front() == ' ') nm.erase(nm.begin());
        }
    }
    return nm;
}

static void sync_preset_selections_from_cfg()
{
    g_selectedDayPreset = kDefaultDayPreset;
    bool matchedDay = false;
    for (int i = 0; i < kNumDayPresets; ++i)
    {
        if (kDayPresets[i].syncPc == g_cfg.syncPcClock &&
            (kDayPresets[i].syncPc || (kDayPresets[i].dayMin == g_cfg.dayDurationMin && kDayPresets[i].nightMin == g_cfg.nightDurationMin)))
        {
            g_selectedDayPreset = i;
            matchedDay = true;
            break;
        }
    }
    if (!matchedDay)
    {
        for (int i = 0; i < static_cast<int>(g_customDayPresets.size()); ++i)
        {
            const auto &cd = g_customDayPresets[i];
            if (cd.syncPcClock == g_cfg.syncPcClock &&
                (cd.syncPcClock || (cd.dayDurationMin == g_cfg.dayDurationMin && cd.nightDurationMin == g_cfg.nightDurationMin)))
            {
                g_selectedDayPreset = kNumDayPresets + i;
                break;
            }
        }
    }

    g_selectedRainPreset = kDefaultRainPreset;
    bool matchedRain = false;
    for (int i = 0; i < kNumRainPresets; ++i)
    {
        if (kRainPresets[i].matchCycle) continue;
        if (std::fabs(kRainPresets[i].clearMin - g_cfg.clearMinMin) < 0.3f &&
            std::fabs(kRainPresets[i].clearMax - g_cfg.clearMaxMin) < 0.8f &&
            std::fabs(kRainPresets[i].stormMin - g_cfg.stormMinMin) < 0.3f &&
            std::fabs(kRainPresets[i].stormMax - g_cfg.stormMaxMin) < 0.5f)
        {
            g_selectedRainPreset = i;
            matchedRain = true;
            break;
        }
    }
    if (!matchedRain)
    {
        for (int i = 0; i < static_cast<int>(g_customRainPresets.size()); ++i)
        {
            const auto &cr = g_customRainPresets[i];
            if (std::fabs(cr.clearMinMin - g_cfg.clearMinMin) < 0.3f &&
                std::fabs(cr.clearMaxMin - g_cfg.clearMaxMin) < 0.8f &&
                std::fabs(cr.stormMinMin - g_cfg.stormMinMin) < 0.3f &&
                std::fabs(cr.stormMaxMin - g_cfg.stormMaxMin) < 0.5f)
            {
                g_selectedRainPreset = kNumRainPresets + i;
                break;
            }
        }
    }
}

static void apply_day_preset(int idx)
{
    int total = kNumDayPresets + static_cast<int>(g_customDayPresets.size());
    if (idx < 0 || idx >= total) return;
    g_selectedDayPreset = idx;
    char msg[160];
    if (idx < kNumDayPresets)
    {
        const auto &dp        = kDayPresets[idx];
        g_cfg.dayCycleEnabled = true;
        g_cfg.dayDurationMin  = dp.dayMin;
        g_cfg.nightDurationMin= dp.nightMin;
        g_cfg.syncPcClock     = dp.syncPc;
        g_cfg.freezeTime      = false;
        if (dp.syncPc) g_cfg.allowIdleTime = true;
        snprintf(msg, sizeof(msg), "Cycle preset: %s", dp.name);
    }
    else
    {
        const auto &cd        = g_customDayPresets[idx - kNumDayPresets];
        g_cfg.dayCycleEnabled = cd.dayCycleEnabled;
        g_cfg.dayDurationMin  = cd.dayDurationMin;
        g_cfg.nightDurationMin= cd.nightDurationMin;
        g_cfg.allowIdleTime   = cd.allowIdleTime;
        g_cfg.syncPcClock     = cd.syncPcClock;
        g_cfg.persistentTime  = cd.persistentTime;
        g_cfg.freezeTime      = false;
        snprintf(msg, sizeof(msg), "Custom cycle: %s (%dm/%dm)", cd.name.c_str(), cd.dayDurationMin, cd.nightDurationMin);
    }
    save_config_to_ini(msg);
}

static void apply_rain_preset(int idx)
{
    int total = kNumRainPresets + static_cast<int>(g_customRainPresets.size());
    if (idx < 0 || idx >= total) return;
    g_selectedRainPreset = idx;
    char msg[160];
    if (idx < kNumRainPresets)
    {
        const auto &rp  = kRainPresets[idx];
        g_cfg.enabled   = true;
        g_cfg.forceMode = 0;
        if (rp.matchCycle)
        {
            float fullDay = static_cast<float>(g_cfg.dayDurationMin + g_cfg.nightDurationMin);
            float avgMin  = (g_cfg.syncPcClock || fullDay > 300.0f) ? 144.0f : clamp_flt(fullDay * 2.0f, 5.0f, 360.0f);
            g_cfg.clearMinMin   = 1.0f;
            g_cfg.clearMaxMin   = clamp_flt(std::round(avgMin * 2.0f - 1.0f), 2.0f, 720.0f);
            g_cfg.stormMinMin   = (fullDay >= 96.0f) ? 3.0f : 2.0f;
            g_cfg.stormMaxMin   = (fullDay >= 120.0f) ? 16.0f : ((fullDay >= 72.0f) ? 12.0f : 10.0f);
            g_cfg.transitionMin = 5.0f;
        }
        else
        {
            g_cfg.clearMinMin   = rp.clearMin;
            g_cfg.clearMaxMin   = rp.clearMax;
            g_cfg.stormMinMin   = rp.stormMin;
            g_cfg.stormMaxMin   = rp.stormMax;
            g_cfg.transitionMin = rp.transMin;
        }
        snprintf(msg, sizeof(msg), "Rain preset: %s", rp.name);
    }
    else
    {
        const auto &cr          = g_customRainPresets[idx - kNumRainPresets];
        g_cfg.enabled           = cr.enabled;
        g_cfg.forceMode         = 0;
        g_cfg.clearMinMin       = cr.clearMinMin;
        g_cfg.clearMaxMin       = cr.clearMaxMin;
        g_cfg.stormMinMin       = cr.stormMinMin;
        g_cfg.stormMaxMin       = cr.stormMaxMin;
        g_cfg.transitionMin     = cr.transitionMin;
        g_cfg.persistent        = cr.persistent;
        g_cfg.variedWeather     = cr.variedWeather;
        g_cfg.startupRoll       = cr.startupRoll;
        g_cfg.startupRainChance = cr.startupRainChance;
        snprintf(msg, sizeof(msg), "Custom rain: %s (%.0f-%.0fm)", cr.name.c_str(), cr.clearMinMin, cr.clearMaxMin);
    }
    save_config_to_ini(msg);
}

static void reload_profiles()
{
    g_customDayPresets.clear();
    g_customRainPresets.clear();
    if (GetFileAttributesA(g_presetsPath) != INVALID_FILE_ATTRIBUTES)
    {
        char secBuf[32768] = {};
        DWORD len = GetPrivateProfileSectionNamesA(secBuf, sizeof(secBuf), g_presetsPath);
        const char *p = secBuf;
        while (len > 0 && *p)
        {
            std::string sec(p);
            bool isCycle  = (_strnicmp(p, "Cycle:", 6) == 0);
            bool isRain   = (_strnicmp(p, "Rain:", 5) == 0);
            bool isLegacy = (!isCycle && !isRain);

            if (isCycle || isLegacy)
            {
                CustomDayPreset cd;
                cd.name             = isCycle ? sec.substr(6) : sec;
                cd.dayCycleEnabled  = GetPrivateProfileIntA(p, "DayCycleEnabled", 1, g_presetsPath) != 0;
                cd.dayDurationMin   = clamp_int(GetPrivateProfileIntA(p, "DayDuration", 24, g_presetsPath), 1, 720);
                cd.nightDurationMin = clamp_int(GetPrivateProfileIntA(p, "NightDuration", 24, g_presetsPath), 1, 720);
                cd.allowIdleTime    = GetPrivateProfileIntA(p, "AllowIdleTime", 1, g_presetsPath) != 0;
                cd.syncPcClock      = GetPrivateProfileIntA(p, "SyncPcClock", 0, g_presetsPath) != 0;
                cd.persistentTime   = GetPrivateProfileIntA(p, "PersistentTime", 0, g_presetsPath) != 0;
                if (!cd.name.empty()) g_customDayPresets.push_back(cd);
            }
            if (isRain || isLegacy)
            {
                CustomRainPreset cr;
                cr.name              = isRain ? sec.substr(5) : sec;
                cr.enabled           = GetPrivateProfileIntA(p, "Enabled", 1, g_presetsPath) != 0;
                cr.clearMinMin       = clamp_flt(GetPrivateProfileIntA(p, "ClearMin", 60, g_presetsPath) / 60.0f, 0.5f, 720.0f);
                cr.clearMaxMin       = clamp_flt(GetPrivateProfileIntA(p, "ClearMax", 8580, g_presetsPath) / 60.0f, cr.clearMinMin, 720.0f);
                cr.stormMinMin       = clamp_flt(GetPrivateProfileIntA(p, "StormMin", 120, g_presetsPath) / 60.0f, 0.5f, 180.0f);
                cr.stormMaxMin       = clamp_flt(GetPrivateProfileIntA(p, "StormMax", 600, g_presetsPath) / 60.0f, cr.stormMinMin, 180.0f);
                cr.transitionMin     = clamp_flt(GetPrivateProfileIntA(p, "Transition", 300, g_presetsPath) / 60.0f, 0.2f, 60.0f);
                cr.persistent        = GetPrivateProfileIntA(p, "Persistent", 1, g_presetsPath) != 0;
                cr.variedWeather     = GetPrivateProfileIntA(p, "VariedWeather", 1, g_presetsPath) != 0;
                cr.startupRoll       = GetPrivateProfileIntA(p, "StartupRoll", 1, g_presetsPath) != 0;
                cr.startupRainChance = clamp_int(GetPrivateProfileIntA(p, "StartupRainChance", 25, g_presetsPath), 0, 100);
                if (!cr.name.empty()) g_customRainPresets.push_back(cr);
            }
            p += sec.size() + 1;
        }
    }
    sync_preset_selections_from_cfg();
}

static void save_custom_presets_file()
{
    std::string out = "; Independent Custom Cycle & Rain Presets (FC3_WeatherControl.addon)\r\n\r\n";
    char block[1024];
    for (const auto &cd : g_customDayPresets)
    {
        snprintf(block, sizeof(block),
            "[Cycle:%s]\r\n"
            "DayCycleEnabled=%d\r\n"
            "DayDuration=%d\r\n"
            "NightDuration=%d\r\n"
            "AllowIdleTime=%d\r\n"
            "SyncPcClock=%d\r\n"
            "PersistentTime=%d\r\n\r\n",
            cd.name.c_str(),
            cd.dayCycleEnabled ? 1 : 0,
            cd.dayDurationMin,
            cd.nightDurationMin,
            cd.allowIdleTime ? 1 : 0,
            cd.syncPcClock ? 1 : 0,
            cd.persistentTime ? 1 : 0);
        out += block;
    }
    for (const auto &cr : g_customRainPresets)
    {
        snprintf(block, sizeof(block),
            "[Rain:%s]\r\n"
            "Enabled=%d\r\n"
            "ClearMin=%d\r\n"
            "ClearMax=%d\r\n"
            "StormMin=%d\r\n"
            "StormMax=%d\r\n"
            "Transition=%d\r\n"
            "Persistent=%d\r\n"
            "VariedWeather=%d\r\n"
            "StartupRoll=%d\r\n"
            "StartupRainChance=%d\r\n\r\n",
            cr.name.c_str(),
            cr.enabled ? 1 : 0,
            std::max(5, static_cast<int>(std::lround(cr.clearMinMin * 60.0f))),
            std::max(5, static_cast<int>(std::lround(cr.clearMaxMin * 60.0f))),
            std::max(5, static_cast<int>(std::lround(cr.stormMinMin * 60.0f))),
            std::max(5, static_cast<int>(std::lround(cr.stormMaxMin * 60.0f))),
            std::max(1, static_cast<int>(std::lround(cr.transitionMin * 60.0f))),
            cr.persistent ? 1 : 0,
            cr.variedWeather ? 1 : 0,
            cr.startupRoll ? 1 : 0,
            cr.startupRainChance);
        out += block;
    }
    write_text_safe(g_presetsPath, out);
}

static void save_current_day_preset(const char *rawName)
{
    std::string nm = sanitize_preset_name(rawName, "Cycle:");
    if (nm.empty()) return;
    CustomDayPreset cd;
    cd.name             = nm;
    cd.dayCycleEnabled  = g_cfg.dayCycleEnabled;
    cd.dayDurationMin   = g_cfg.dayDurationMin;
    cd.nightDurationMin = g_cfg.nightDurationMin;
    cd.allowIdleTime    = g_cfg.allowIdleTime;
    cd.syncPcClock      = g_cfg.syncPcClock;
    cd.persistentTime   = g_cfg.persistentTime;

    int found = -1;
    for (int i = 0; i < static_cast<int>(g_customDayPresets.size()); ++i)
    {
        if (_stricmp(g_customDayPresets[i].name.c_str(), nm.c_str()) == 0)
        {
            g_customDayPresets[i] = cd;
            found = i;
            break;
        }
    }
    if (found < 0)
    {
        g_customDayPresets.push_back(cd);
        found = static_cast<int>(g_customDayPresets.size()) - 1;
    }
    g_selectedDayPreset = kNumDayPresets + found;
    save_custom_presets_file();
    g_newDayPresetBuf[0] = '\0';
    snprintf(g_statusMsg, sizeof(g_statusMsg), "Saved cycle preset '%s' (%dm/%dm)", nm.c_str(), cd.dayDurationMin, cd.nightDurationMin);
}

static void save_current_rain_preset(const char *rawName)
{
    std::string nm = sanitize_preset_name(rawName, "Rain:");
    if (nm.empty()) return;
    CustomRainPreset cr;
    cr.name              = nm;
    cr.enabled           = g_cfg.enabled;
    cr.clearMinMin       = g_cfg.clearMinMin;
    cr.clearMaxMin       = g_cfg.clearMaxMin;
    cr.stormMinMin       = g_cfg.stormMinMin;
    cr.stormMaxMin       = g_cfg.stormMaxMin;
    cr.transitionMin     = g_cfg.transitionMin;
    cr.persistent        = g_cfg.persistent;
    cr.variedWeather     = g_cfg.variedWeather;
    cr.startupRoll       = g_cfg.startupRoll;
    cr.startupRainChance = g_cfg.startupRainChance;

    int found = -1;
    for (int i = 0; i < static_cast<int>(g_customRainPresets.size()); ++i)
    {
        if (_stricmp(g_customRainPresets[i].name.c_str(), nm.c_str()) == 0)
        {
            g_customRainPresets[i] = cr;
            found = i;
            break;
        }
    }
    if (found < 0)
    {
        g_customRainPresets.push_back(cr);
        found = static_cast<int>(g_customRainPresets.size()) - 1;
    }
    g_selectedRainPreset = kNumRainPresets + found;
    save_custom_presets_file();
    g_newRainPresetBuf[0] = '\0';
    snprintf(g_statusMsg, sizeof(g_statusMsg), "Saved rain preset '%s' (Clear %.0f-%.0fm)", nm.c_str(), cr.clearMinMin, cr.clearMaxMin);
}

// ============================================================================
// Command Helpers
// ============================================================================
static void trigger_weather_oneshot(int action, const char *label)
{
    if (action != 5 && g_cfg.forceMode != 0)
        g_cfg.forceMode = 0;
    g_cfg.commandId++;
    g_cfg.commandAction = action;
    char msg[128];
    snprintf(msg, sizeof(msg), "Triggered: %s", label);
    save_config_to_ini(msg);
}

static void apply_force_mode(int newMode)
{
    g_cfg.forceMode = clamp_int(newMode, 0, 5);
    if (g_cfg.forceMode > 0)
    {
        static const int kMap[6] = { 0, 1, 2, 3, 4, 6 };
        g_cfg.commandId++;
        g_cfg.commandAction = kMap[g_cfg.forceMode];
    }
    save_config_to_ini(g_cfg.forceMode == 0 ? "Weather Lock: Off (Dynamic)" : "Weather Lock applied");
}

static void jump_time_of_day(int targetMinutes, const char *label = nullptr)
{
    g_cfg.syncPcClock = false;
    g_cfg.targetTimeMinutes = clamp_int(targetMinutes, 0, 1439);
    g_cfg.timeCommandId++;
    char msg[128];
    if (label)
        snprintf(msg, sizeof(msg), "Time set to %s (%02d:%02d)", label, g_cfg.targetTimeMinutes / 60, g_cfg.targetTimeMinutes % 60);
    else
        snprintf(msg, sizeof(msg), "Time set to %02d:%02d", g_cfg.targetTimeMinutes / 60, g_cfg.targetTimeMinutes % 60);
    save_config_to_ini(msg);
}

static const char *describe_storm(float v)
{
    if (v <= 0.02f) return "Clear Sky";
    if (v <= 0.50f) return "Overcast";
    if (v <= 0.85f) return "Normal Rain";
    if (v <  0.99f) return "Heavy Rain";
    return "Tropical Storm";
}

static void item_tip(const char *tip)
{
    if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.0f);
        ImGui::TextUnformatted(tip);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

// ============================================================================
// Clean, Unified ImGui Panel
// Order: Status -> Day/Night Cycle -> Rain & Weather -> Debug
// ============================================================================
static void draw_panel_contents()
{
    poll_live_telemetry();

    const ImVec4 colTeal  (0.18f, 0.83f, 0.75f, 1.0f);
    const ImVec4 colGreen (0.29f, 0.87f, 0.50f, 1.0f);
    const ImVec4 colAmber (0.96f, 0.62f, 0.05f, 1.0f);
    const ImVec4 colBlue  (0.38f, 0.65f, 0.98f, 1.0f);
    const ImVec4 colMuted (0.62f, 0.68f, 0.76f, 1.0f);

    // Dynamic DPI / 4K scaling using pure float GetFontSize/GetFrameHeight
    // (avoids MSVC vs MinGW x86-32 ImVec2 struct-return ABI mismatch in CalcTextSize!)
    const float fs      = ImGui::GetFontSize();
    const float uiScale = std::max(1.0f, fs / 13.0f);
    const float winW    = ImGui::GetWindowWidth();
    const float availW  = (winW > 120.0f) ? std::max(280.0f, winW - fs * 2.4f) : (520.0f * uiScale);
    const float sliderW = std::min(240.0f * uiScale, availW * 0.48f);
    const float presetW = std::min(315.0f * uiScale, availW * 0.62f);
    const float col2X   = std::max(260.0f, ImGui::GetFrameHeight() + fs * 16.5f + 28.0f);
    const bool  twoCol  = (availW >= col2X + fs * 19.5f);
    const bool  wideRow = (availW >= 500.0f * uiScale);

    bool dirty = false;

    // ------------------------------------------------------------------------
    // COMPACT UNIFIED STATUS BAR
    // ------------------------------------------------------------------------
    const bool hasLive = (g_liveValid && g_liveSeenSession);
    ImGui::TextColored(colMuted, "Status:");
    ImGui::SameLine();
    if (!hasLive)
    {
        ImGui::TextColored(colAmber, "Waiting for Open World (FC3 DX11 v1.06)");
    }
    else
    {
        bool inCutscene = g_live.overrideBlend > 0.001f;
        if (!g_liveOnline)
            ImGui::TextColored(colAmber, "Paused");
        else if (inCutscene)
            ImGui::TextColored(colAmber, "Cutscene / Dream");
        else
            ImGui::TextColored(colGreen, "Open World");
    }
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(colMuted, "Tip: Ctrl+Click any slider to type an exact value.");
    ImGui::PopTextWrapPos();
    ImGui::Separator();

    // ------------------------------------------------------------------------
    // DAY / NIGHT CYCLE (Live Clock + Cycle Presets + Sliders + Toggles)
    // ------------------------------------------------------------------------
    if (ImGui::CollapsingHeader("Day / Night Cycle", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (hasLive && g_live.timeOfDaySec >= 0.0f)
        {
            int totalSec = static_cast<int>(g_live.timeOfDaySec) % 86400;
            if (totalSec < 0) totalSec += 86400;
            int hh = totalSec / 3600, mm = (totalSec % 3600) / 60, ss = totalSec % 60;
            bool isDay    = (g_live.timeOfDaySec >= 21600.0f && g_live.timeOfDaySec < 64800.0f);
            bool isFrozen = ((g_live.dayStatus & 2u) != 0);
            bool isPcSync = ((g_live.dayStatus & 8u) != 0);
            int  dDur     = static_cast<int>((g_live.dayStatus >> 4) & 0xFFFu);
            int  nDur     = static_cast<int>((g_live.dayStatus >> 16) & 0xFFFu);
            bool dOn      = ((g_live.dayStatus & 1u) != 0);
            float spd     = isFrozen ? 0.0f : (isPcSync ? 1.0f : (dOn ? (720.0f / static_cast<float>(std::max(1, isDay ? dDur : nDur))) : 30.0f));

            ImGui::TextColored(colMuted, "Clock:");
            ImGui::SameLine();
            ImGui::TextColored(isDay ? colAmber : colBlue, "%02d:%02d:%02d (%s)  |  %.1fx%s%s",
                hh, mm, ss, isDay ? "Day" : "Night", spd,
                isFrozen ? " [FROZEN]" : "",
                (!isFrozen && isPcSync) ? " [PC]" : "");
        }
        else
        {
            ImGui::TextColored(colMuted, "Clock: --:--:-- (Idle)");
        }
        ImGui::Spacing();

        int totalDay = kNumDayPresets + static_cast<int>(g_customDayPresets.size());
        if (g_selectedDayPreset < 0 || g_selectedDayPreset >= totalDay) g_selectedDayPreset = kDefaultDayPreset;
        char dayPreview[128];
        if (g_selectedDayPreset < kNumDayPresets)
            snprintf(dayPreview, sizeof(dayPreview), "%s", kDayPresets[g_selectedDayPreset].name);
        else
        {
            const auto &cd = g_customDayPresets[g_selectedDayPreset - kNumDayPresets];
            if (cd.syncPcClock)
                snprintf(dayPreview, sizeof(dayPreview), "[Custom] %s (PC Clock)", cd.name.c_str());
            else
                snprintf(dayPreview, sizeof(dayPreview), "[Custom] %s (%dm/%dm)", cd.name.c_str(), cd.dayDurationMin, cd.nightDurationMin);
        }

        ImGui::SetNextItemWidth(presetW);
        if (ImGui::BeginCombo("Cycle Preset", dayPreview))
        {
            for (int i = 0; i < kNumDayPresets; ++i)
            {
                if (i == 4 || i == 8) ImGui::Separator();
                bool isSel = (i == g_selectedDayPreset);
                if (ImGui::Selectable(kDayPresets[i].name, isSel))
                {
                    g_selectedDayPreset = i;
                    if (g_autoApply) apply_day_preset(i);
                }
                if (isSel) ImGui::SetItemDefaultFocus();
            }
            if (!g_customDayPresets.empty())
            {
                ImGui::Separator();
                for (int i = 0; i < static_cast<int>(g_customDayPresets.size()); ++i)
                {
                    const auto &cd = g_customDayPresets[i];
                    char lbl[128];
                    if (cd.syncPcClock)
                        snprintf(lbl, sizeof(lbl), "[Custom] %s (PC Clock)##cday_%d", cd.name.c_str(), i);
                    else
                        snprintf(lbl, sizeof(lbl), "[Custom] %s (%dm/%dm)##cday_%d", cd.name.c_str(), cd.dayDurationMin, cd.nightDurationMin, i);
                    bool isSel = (g_selectedDayPreset == kNumDayPresets + i);
                    if (ImGui::Selectable(lbl, isSel))
                    {
                        g_selectedDayPreset = kNumDayPresets + i;
                        if (g_autoApply) apply_day_preset(g_selectedDayPreset);
                    }
                    if (isSel) ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }
        item_tip("Select Day/Night cycle preset (does not change weather timers).");
        if (wideRow) ImGui::SameLine();
        if (ImGui::Button("Apply##day_preset"))
            apply_day_preset(g_selectedDayPreset);
        item_tip("Apply selected Day/Night preset.");
        if (g_selectedDayPreset >= kNumDayPresets)
        {
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.68f, 0.22f, 0.20f, 1.0f));
            if (ImGui::Button("Delete##day_preset"))
            {
                int ci = g_selectedDayPreset - kNumDayPresets;
                std::string delName = g_customDayPresets[ci].name;
                g_customDayPresets.erase(g_customDayPresets.begin() + ci);
                g_selectedDayPreset = kDefaultDayPreset;
                save_custom_presets_file();
                snprintf(g_statusMsg, sizeof(g_statusMsg), "Deleted cycle preset '%s'", delName.c_str());
            }
            ImGui::PopStyleColor();
            item_tip("Delete selected custom preset.");
        }

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderInt("Day Duration (min)", &g_cfg.dayDurationMin, 1, 720, "%d min", ImGuiSliderFlags_Logarithmic))
        {
            g_cfg.dayDurationMin = clamp_int(g_cfg.dayDurationMin, 1, 720);
            g_cfg.syncPcClock = false;
            dirty = true;
        }
        item_tip("Real minutes for daytime (06:00-18:00). Vanilla = 24 min, 720 = real-time.");

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderInt("Night Duration (min)", &g_cfg.nightDurationMin, 1, 720, "%d min", ImGuiSliderFlags_Logarithmic))
        {
            g_cfg.nightDurationMin = clamp_int(g_cfg.nightDurationMin, 1, 720);
            g_cfg.syncPcClock = false;
            dirty = true;
        }
        item_tip("Real minutes for nighttime (18:00-06:00). Vanilla = 6 min, 720 = real-time.");

        if (ImGui::Checkbox("Enable Custom Cycle", &g_cfg.dayCycleEnabled)) dirty = true;
        item_tip("Overrides the game's Day/Night cycle speed with your custom durations above. Vanilla Far Cry 3 uses a 4:1 ratio (24 min day / 6 min night).");
        if (twoCol) ImGui::SameLine(col2X);
        if (ImGui::Checkbox("Pass Time While Idle", &g_cfg.allowIdleTime)) dirty = true;
        item_tip("Keeps the sun and clock advancing even while standing completely still. In vanilla Far Cry 3, time freezes whenever you stop moving.");

        if (ImGui::Checkbox("Persistent Time", &g_cfg.persistentTime)) dirty = true;
        item_tip("Preserves your current time of day when you die, reload a checkpoint, or load a save. In vanilla Far Cry 3, the clock resets on death or checkpoint reload.");
        if (twoCol) ImGui::SameLine(col2X);
        if (ImGui::Checkbox("Sync PC Clock (Experimental)", &g_cfg.syncPcClock))
        {
            if (g_cfg.syncPcClock) { g_cfg.freezeTime = false; g_cfg.allowIdleTime = true; g_cfg.dayCycleEnabled = true; g_cfg.dayDurationMin = 720; g_cfg.nightDurationMin = 720; }
            dirty = true;
        }
        item_tip("Syncs the in-game clock to your Windows local time (1:1 real speed). Experimental: mission time skips and fast travel can briefly desync it.");

        if (ImGui::Checkbox("Mini Clock HUD", &g_cfg.showOsdClock)) dirty = true;
        item_tip("Displays a compact clock and weather overlay on screen while the ReShade menu is closed.");

        ImGui::Spacing();
        ImGui::SetNextItemWidth(sliderW);
        bool enterDay = ImGui::InputTextWithHint("##new_day_preset", "Save custom cycle as...", g_newDayPresetBuf, sizeof(g_newDayPresetBuf), ImGuiInputTextFlags_EnterReturnsTrue);
        item_tip("Name for custom Day/Night preset.");
        ImGui::SameLine();
        if (ImGui::Button("Save Cycle") || enterDay)
            save_current_day_preset(g_newDayPresetBuf);
        item_tip("Save Day/Night preset to bin\\WeatherPresets.ini.");
    }

    // ------------------------------------------------------------------------
    // RAIN & WEATHER (Live Rain Bar & Phase Timer + Rain Presets + Sliders)
    // ------------------------------------------------------------------------
    ImGui::Spacing();
    if (ImGui::CollapsingHeader("Rain & Weather", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (hasLive)
        {
            float storm = clamp_flt(g_live.currentStorm, 0.0f, 1.0f);
            bool transitioning = g_live.interpDuration > 0.01f &&
                                 g_live.interpElapsed < g_live.interpDuration - 0.05f &&
                                 std::fabs(g_live.interpTo - storm) > 0.01f;
            char barLabel[96];
            if (transitioning)
            {
                int rem = std::max(0, static_cast<int>(std::lround(g_live.interpDuration - g_live.interpElapsed)));
                snprintf(barLabel, sizeof(barLabel), "%.0f%% %s -> %s (%02d:%02d)",
                         storm * 100.0f, describe_storm(storm), describe_storm(g_live.interpTo), rem / 60, rem % 60);
            }
            else
            {
                snprintf(barLabel, sizeof(barLabel), "%.0f%% %s", storm * 100.0f, describe_storm(storm));
            }

            ImVec4 barCol = storm >= 0.99f ? colAmber : (storm > 0.50f ? colBlue : colTeal);
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, barCol);
            ImGui::ProgressBar(storm, ImVec2(-1.0f, 0.0f), barLabel);
            ImGui::PopStyleColor();

            int tSec = std::max(0, static_cast<int>(std::lround(g_live.timerSec)));
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextColored(colMuted, "Phase Timer: %02d:%02d  |  Clear: %.0f-%.0fm  |  Rain: %.0f-%.0fm",
                tSec / 60, tSec % 60,
                g_live.tplClearMin / 60.0f, g_live.tplClearMax / 60.0f,
                g_live.tplStormMin / 60.0f, g_live.tplStormMax / 60.0f);
            ImGui::PopTextWrapPos();
        }
        else
        {
            ImGui::ProgressBar(0.0f, ImVec2(-1.0f, 0.0f), "Rain: Idle");
        }
        ImGui::Spacing();

        int totalRain = kNumRainPresets + static_cast<int>(g_customRainPresets.size());
        if (g_selectedRainPreset < 0 || g_selectedRainPreset >= totalRain) g_selectedRainPreset = kDefaultRainPreset;
        char rainPreview[128];
        if (g_selectedRainPreset < kNumRainPresets)
            snprintf(rainPreview, sizeof(rainPreview), "%s", kRainPresets[g_selectedRainPreset].name);
        else
        {
            const auto &cr = g_customRainPresets[g_selectedRainPreset - kNumRainPresets];
            snprintf(rainPreview, sizeof(rainPreview), "[Custom] %s (%.0f-%.0fm)", cr.name.c_str(), cr.clearMinMin, cr.clearMaxMin);
        }

        ImGui::SetNextItemWidth(presetW);
        if (ImGui::BeginCombo("Rain Preset", rainPreview))
        {
            for (int i = 0; i < kNumRainPresets; ++i)
            {
                if (i == 7) ImGui::Separator();
                bool isSel = (i == g_selectedRainPreset);
                if (ImGui::Selectable(kRainPresets[i].name, isSel))
                {
                    g_selectedRainPreset = i;
                    if (g_autoApply) apply_rain_preset(i);
                }
                if (isSel) ImGui::SetItemDefaultFocus();
            }
            if (!g_customRainPresets.empty())
            {
                ImGui::Separator();
                for (int i = 0; i < static_cast<int>(g_customRainPresets.size()); ++i)
                {
                    const auto &cr = g_customRainPresets[i];
                    char lbl[128];
                    snprintf(lbl, sizeof(lbl), "[Custom] %s (%.0f-%.0fm)##crain_%d", cr.name.c_str(), cr.clearMinMin, cr.clearMaxMin, i);
                    bool isSel = (g_selectedRainPreset == kNumRainPresets + i);
                    if (ImGui::Selectable(lbl, isSel))
                    {
                        g_selectedRainPreset = kNumRainPresets + i;
                        if (g_autoApply) apply_rain_preset(g_selectedRainPreset);
                    }
                    if (isSel) ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }
        item_tip("Select rain preset (does not change Day/Night cycle).");
        if (wideRow) ImGui::SameLine();
        if (ImGui::Button("Apply##rain_preset"))
            apply_rain_preset(g_selectedRainPreset);
        item_tip("Apply selected rain preset.");
        if (g_selectedRainPreset >= kNumRainPresets)
        {
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.68f, 0.22f, 0.20f, 1.0f));
            if (ImGui::Button("Delete##rain_preset"))
            {
                int ci = g_selectedRainPreset - kNumRainPresets;
                std::string delName = g_customRainPresets[ci].name;
                g_customRainPresets.erase(g_customRainPresets.begin() + ci);
                g_selectedRainPreset = kDefaultRainPreset;
                save_custom_presets_file();
                snprintf(g_statusMsg, sizeof(g_statusMsg), "Deleted rain preset '%s'", delName.c_str());
            }
            ImGui::PopStyleColor();
            item_tip("Delete selected custom preset.");
        }

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("Clear Min (min)", &g_cfg.clearMinMin, 0.5f, 720.0f, "%.1f min", ImGuiSliderFlags_Logarithmic))
        {
            g_cfg.clearMinMin = clamp_flt(g_cfg.clearMinMin, 0.5f, 720.0f);
            if (g_cfg.clearMaxMin < g_cfg.clearMinMin) g_cfg.clearMaxMin = g_cfg.clearMinMin;
            dirty = true;
        }
        item_tip("Minimum real minutes of clear weather before rain can begin.");

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("Clear Max (min)", &g_cfg.clearMaxMin, 1.0f, 720.0f, "%.0f min", ImGuiSliderFlags_Logarithmic))
        {
            g_cfg.clearMaxMin = clamp_flt(g_cfg.clearMaxMin, 1.0f, 720.0f);
            if (g_cfg.clearMaxMin < g_cfg.clearMinMin) g_cfg.clearMaxMin = g_cfg.clearMinMin;
            dirty = true;
        }
        item_tip("Maximum real minutes of clear weather before rain starts.");

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("Rain Min (min)", &g_cfg.stormMinMin, 0.5f, 180.0f, "%.1f min", ImGuiSliderFlags_Logarithmic))
        {
            g_cfg.stormMinMin = clamp_flt(g_cfg.stormMinMin, 0.5f, 180.0f);
            if (g_cfg.stormMaxMin < g_cfg.stormMinMin) g_cfg.stormMaxMin = g_cfg.stormMinMin;
            dirty = true;
        }
        item_tip("Minimum real minutes of active rain.");

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("Rain Max (min)", &g_cfg.stormMaxMin, 0.5f, 180.0f, "%.1f min", ImGuiSliderFlags_Logarithmic))
        {
            g_cfg.stormMaxMin = clamp_flt(g_cfg.stormMaxMin, 0.5f, 180.0f);
            if (g_cfg.stormMaxMin < g_cfg.stormMinMin) g_cfg.stormMaxMin = g_cfg.stormMinMin;
            dirty = true;
        }
        item_tip("Maximum real minutes of active rain.");

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("Transition (min)", &g_cfg.transitionMin, 0.2f, 60.0f, "%.1f min", ImGuiSliderFlags_Logarithmic))
        {
            g_cfg.transitionMin = clamp_flt(g_cfg.transitionMin, 0.2f, 60.0f);
            dirty = true;
        }
        item_tip("Weather transition duration in real minutes.");

        float avgClear = (g_cfg.clearMinMin + g_cfg.clearMaxMin) * 0.5f;
        float fullDay  = static_cast<float>(g_cfg.dayDurationMin + g_cfg.nightDurationMin);
        if (fullDay > 0.0f && fullDay <= 300.0f)
            ImGui::TextColored(colMuted, "Avg Clear: %.0f min (~%.1f in-game days)", avgClear, avgClear / fullDay);
        else
            ImGui::TextColored(colMuted, "Avg Clear: %.0f min", avgClear);

        if (ImGui::Checkbox("Enable Custom Weather", &g_cfg.enabled)) dirty = true;
        item_tip("Overrides vanilla rain frequency and duration timers. Vanilla Far Cry 3 triggers rain very rarely and keeps it brief.");
        if (twoCol) ImGui::SameLine(col2X);
        if (ImGui::Checkbox("Persistent Weather", &g_cfg.persistent)) dirty = true;
        item_tip("Preserves active rain and weather timers when you die, reload a checkpoint, or load a save. In vanilla Far Cry 3, rain resets and stops whenever you die or reload.");

        if (ImGui::Checkbox("Varied Rain (80/90/100%)", &g_cfg.variedWeather)) dirty = true;
        item_tip("Randomizes rain between 3 fixed levels instead of always being a 100% thunderstorm like in vanilla Far Cry 3: 50% at 80% (rain), 30% at 90% (heavy rain), and 20% at 100% (tropical storm with thunder).");
        if (twoCol) ImGui::SameLine(col2X);
        if (ImGui::Checkbox("Random Rain on Load", &g_cfg.startupRoll)) dirty = true;
        item_tip("Rolls a random chance to start with active rain whenever you load a save. This feature does not exist in vanilla Far Cry 3.");

        if (g_cfg.startupRoll)
        {
            ImGui::SetNextItemWidth(sliderW);
            if (ImGui::SliderInt("Load Rain Chance", &g_cfg.startupRainChance, 0, 100, "%d%%"))
            {
                g_cfg.startupRainChance = clamp_int(g_cfg.startupRainChance, 0, 100);
                dirty = true;
            }
            item_tip("Probability (0-100%) that loading a save starts directly in rain. Vanilla Far Cry 3 does not have random rain on load.");
        }

        ImGui::Spacing();
        ImGui::SetNextItemWidth(sliderW);
        bool enterRain = ImGui::InputTextWithHint("##new_rain_preset", "Save custom rain as...", g_newRainPresetBuf, sizeof(g_newRainPresetBuf), ImGuiInputTextFlags_EnterReturnsTrue);
        item_tip("Name for custom rain preset.");
        ImGui::SameLine();
        if (ImGui::Button("Save Rain") || enterRain)
            save_current_rain_preset(g_newRainPresetBuf);
        item_tip("Save rain preset to bin\\WeatherPresets.ini.");
    }

    // ------------------------------------------------------------------------
    // DEBUG / LIVE CONTROLS (Collapsed by default)
    // ------------------------------------------------------------------------
    ImGui::Spacing();
    if (ImGui::CollapsingHeader("Debug / Live Controls"))
    {
        ImGui::TextColored(colMuted, "Force Weather:");
        if (ImGui::Button("Clear"))       trigger_weather_oneshot(1, "Clear Sky");
        item_tip("Transition to 0% weather intensity.");
        ImGui::SameLine();
        if (ImGui::Button("Overcast"))    trigger_weather_oneshot(2, "Overcast");
        item_tip("Transition to 45% weather intensity.");
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.42f, 0.82f, 1.0f));
        if (ImGui::Button("Rain"))        trigger_weather_oneshot(3, "Rain");
        ImGui::PopStyleColor();
        item_tip("Transition to 75% weather intensity.");
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.80f, 0.44f, 0.04f, 1.0f));
        if (ImGui::Button("Heavy Storm")) trigger_weather_oneshot(4, "Heavy Storm");
        ImGui::PopStyleColor();
        item_tip("Transition to 100% storm intensity.");

        if (ImGui::Button("Reset Timer")) trigger_weather_oneshot(5, "Reset Timer");
        item_tip("Resets active weather phase timer.");
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.10f, 0.50f, 0.46f, 1.0f));
        if (ImGui::Button("Test Load Roll")) trigger_weather_oneshot(7, "Test Load Roll");
        ImGui::PopStyleColor();
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Simulates a fresh save-load rain roll right now using your Load Rain Chance (%d%%).", g_cfg.startupRainChance);

        static const char *kForceModes[] = {
            "Off (Dynamic)",
            "Lock Clear (0%)",
            "Lock Overcast (45%)",
            "Lock Rain (75%)",
            "Lock Heavy Storm (100%)",
            "Lock Custom %"
        };
        int fm = g_cfg.forceMode;
        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::Combo("Weather Lock", &fm, kForceModes, 6))
            apply_force_mode(fm);
        item_tip("Locks weather intensity to a fixed state.");

        ImGui::SetNextItemWidth(170.0f * uiScale);
        if (ImGui::SliderInt("##custom_int", &g_cfg.customIntensity, 0, 100, "%d%%"))
        {
            if (g_cfg.forceMode == 5 && g_autoApply) apply_force_mode(5);
            else dirty = true;
        }
        item_tip("Custom weather intensity percentage (0% Clear -> 45% Overcast -> 80% Rain -> 100% Storm).");
        ImGui::SameLine();
        if (ImGui::Button("Trigger %"))
        {
            char lbl[48];
            snprintf(lbl, sizeof(lbl), "Custom %d%%", g_cfg.customIntensity);
            trigger_weather_oneshot(6, lbl);
        }
        item_tip("Trigger transition to custom intensity.");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(90.0f * uiScale);
        if (ImGui::SliderInt("Fade", &g_cfg.instantTransSec, 1, 60, "%ds")) dirty = true;
        item_tip("Fade duration in seconds for Force Weather.");

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextColored(colMuted, "Force Time:");

        char timeFmt[16];
        snprintf(timeFmt, sizeof(timeFmt), "%02d:%02d", g_cfg.targetTimeMinutes / 60, g_cfg.targetTimeMinutes % 60);
        ImGui::SetNextItemWidth(190.0f * uiScale);
        if (ImGui::SliderInt("##jump_time", &g_cfg.targetTimeMinutes, 0, 1439, timeFmt))
        {
            if (g_autoApply) jump_time_of_day(g_cfg.targetTimeMinutes);
        }
        item_tip("Target time of day (00:00 - 23:59).");
        ImGui::SameLine();
        if (ImGui::Button("Set Time")) jump_time_of_day(g_cfg.targetTimeMinutes);
        item_tip("Jump to selected time.");
        ImGui::SameLine();
        if (ImGui::Checkbox("Freeze", &g_cfg.freezeTime)) dirty = true;
        item_tip("Freezes in-game clock.");

        if (ImGui::SmallButton("06:00")) jump_time_of_day(360,  "Dawn");
        ImGui::SameLine();
        if (ImGui::SmallButton("09:00")) jump_time_of_day(540,  "Morning");
        ImGui::SameLine();
        if (ImGui::SmallButton("12:00")) jump_time_of_day(720,  "Noon");
        ImGui::SameLine();
        if (ImGui::SmallButton("18:00")) jump_time_of_day(1080, "Sunset");
        ImGui::SameLine();
        if (ImGui::SmallButton("22:00")) jump_time_of_day(1320, "Night");
        ImGui::SameLine();
        if (ImGui::SmallButton("00:00")) jump_time_of_day(0,    "Midnight");

        // --------------------------------------------------------------------
        // Live CCloudDome Control (Main-Thread Hook / Calibration)
        // --------------------------------------------------------------------
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextColored(colTeal, "CloudDome Control (Live Debug - Main Thread):");

        if (!g_cloudHookInstalled) install_cloud_hook();

        const DWORD nowTick   = GetTickCount();
        const bool  hookAlive = (g_cloudHookInstalled != 0) &&
                                (g_cloudTelem.hookCalls > 0) &&
                                ((nowTick - g_cloudTelem.lastHookTick) < 3000u);

        if (!g_cloudHookInstalled)
        {
            ImGui::TextColored(colAmber, "CloudDome hook unavailable (FC3_d3d11.dll DX11 v1.06 not detected).");
        }
        else if (!hookAlive)
        {
            ImGui::TextColored(colMuted, "Hook armed (main thread). Load into Open World to inspect and control sky clouds.");
        }
        else
        {
            const auto &t = g_cloudTelem;
            float angleDeg = std::isfinite(t.liveAngleRad) ? (t.liveAngleRad * (180.0f / kPiF)) : 0.0f;
            if (angleDeg < 0.0f) angleDeg += 360.0f;
            const char *blendDesc = (t.appliedBlend < 0.45f) ? "Cloud" :
                                    ((t.appliedBlend <= 0.55f) ? "Clear/Hidden" : "Storm");

            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextColored(colMuted,
                "CloudTex: #%d/%u | StormTex: #%d/%u | Blend: %.2f (%s) | Angle: %.1f deg | Wind: %.2f",
                t.activeCloudIdx, t.cloudTexCount,
                t.activeStormIdx, t.stormTexCount,
                t.appliedBlend, blendDesc, angleDeg, t.vanillaWind);
            if (t.fadePhase != 0)
            {
                ImGui::TextColored(colTeal, "Smooth Fade -> Cloud #%d (%.0f%%)",
                                   t.fadeTargetIdx, t.fadeProgress * 100.0f);
            }
            ImGui::PopTextWrapPos();

            // Master sky cloud visibility toggle (debug_renderSkyClouds)
            bool renderClouds = (t.renderCloudsVal != 0);
            if (ImGui::Checkbox("Render Sky Clouds##cld_render_en", &renderClouds))
            {
                InterlockedExchange(&g_reqRenderClouds, renderClouds ? 1 : 0);
                snprintf(g_statusMsg, sizeof(g_statusMsg),
                         renderClouds ? "Sky Clouds: ON (debug_renderSkyClouds=1)"
                                      : "Sky Clouds: OFF (debug_renderSkyClouds=0)");
            }
            item_tip("Toggles the engine's CCloudDome renderer on/off (debug_renderSkyClouds). Unchecking removes all sky dome clouds instantly.");

            if (twoCol) ImGui::SameLine(col2X);
            ImGui::Checkbox("Smooth Fade on Swap##cld_smooth_fade", &g_cloudCtrl.smoothFadeOnSwap);
            item_tip("Fades clouds smoothly to 0% (Blend 0.50), swaps the CloudDome texture while invisible, then fades back in. Uncheck for instant A/B comparison.");

            if (g_cloudCtrl.smoothFadeOnSwap)
            {
                ImGui::SetNextItemWidth(sliderW);
                ImGui::SliderFloat("Swap Fade (sec)##cld_fade_sec", &g_cloudCtrl.fadeDurationSec, 0.4f, 10.0f, "%.1f s");
                item_tip("Total duration of the smooth fade-out + swap + fade-in transition.");
            }

            // CloudTextures switcher (executed 100% on main thread with pinned VRAM handles)
            if (t.cloudTexCount > 0 && t.cloudTexCount <= 32)
            {
                ImGui::TextColored(colMuted, "Sky Cloud Textures (%u loaded, %u pinned):",
                                   t.cloudTexCount, t.pinnedCloudCnt);
                for (uint32_t i = 0; i < t.cloudTexCount; ++i)
                {
                    if (i > 0 && (i % 6u) != 0u) ImGui::SameLine();
                    bool isAct = (static_cast<int>(i) == t.activeCloudIdx);
                    if (isAct) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.08f, 0.58f, 0.52f, 1.0f));
                    char btn[32];
                    snprintf(btn, sizeof(btn), "Cloud #%u##cld_c_%u", i, i);
                    if (ImGui::SmallButton(btn))
                    {
                        InterlockedExchange(&g_reqCloudTexIdx, static_cast<LONG>(i));
                        snprintf(g_statusMsg, sizeof(g_statusMsg), "Switching CloudDome to Cloud #%u", i);
                    }
                    if (isAct) ImGui::PopStyleColor();
                }
                if (t.cloudTexCount > 1)
                {
                    ImGui::SameLine();
                    if (ImGui::SmallButton("Random##cld_rand"))
                    {
                        InterlockedExchange(&g_reqRandomizeCloud, 1);
                        snprintf(g_statusMsg, sizeof(g_statusMsg), "Randomizing CloudDome texture...");
                    }
                    item_tip("Picks a different random CloudDome texture (main thread).");
                }
            }

            // StormTextures switcher (visible when Blend > 0.50 or during Rain/Storm)
            if (t.stormTexCount > 0 && t.stormTexCount <= 32)
            {
                ImGui::TextColored(colMuted, "Storm Cloud Textures (%u loaded - visible when Blend > 0.50):",
                                   t.stormTexCount);
                for (uint32_t i = 0; i < t.stormTexCount; ++i)
                {
                    if (i > 0 && (i % 6u) != 0u) ImGui::SameLine();
                    bool isAct = (static_cast<int>(i) == t.activeStormIdx);
                    if (isAct) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.42f, 0.82f, 1.0f));
                    char btn[32];
                    snprintf(btn, sizeof(btn), "Storm #%u##cld_s_%u", i, i);
                    if (ImGui::SmallButton(btn))
                    {
                        InterlockedExchange(&g_reqStormTexIdx, static_cast<LONG>(i));
                        snprintf(g_statusMsg, sizeof(g_statusMsg), "Switching Storm CloudDome to Storm #%u", i);
                    }
                    if (isAct) ImGui::PopStyleColor();
                }
            }

            ImGui::Spacing();

            // Cloud/Storm Blend Override (0.0=Cloud 100%, 0.5=Invisible 0%, 1.0=Storm 100%)
            if (ImGui::Checkbox("Override Cloud/Storm Blend##cld_blend_en", &g_cloudCtrl.overrideBlend))
            {
                if (g_cloudCtrl.overrideBlend)
                    g_cloudCtrl.blendValue = clamp_flt(t.appliedBlend, 0.0f, 1.0f);
            }
            item_tip("Controls CCloudDome blend directly without changing rain or fog: 0.00 = 100% Cloud texture, 0.50 = 0% invisible (Clear Blue Sky), 1.00 = 100% Storm texture.");

            ImGui::SetNextItemWidth(sliderW);
            if (ImGui::SliderFloat("Cloud/Storm Blend##cld_blend_val", &g_cloudCtrl.blendValue, 0.0f, 1.0f, "%.2f"))
                g_cloudCtrl.overrideBlend = true;
            item_tip("0.00 = Full Cloud texture | 0.25 = 50% Soft Clouds | 0.50 = Clear Sky (0%) | 1.00 = Full Storm texture.");

            if (ImGui::SmallButton("Cloud 100% (0.00)##cld_b0"))
            {
                g_cloudCtrl.blendValue    = 0.0f;
                g_cloudCtrl.overrideBlend = true;
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Soft 50% (0.25)##cld_b25"))
            {
                g_cloudCtrl.blendValue    = 0.25f;
                g_cloudCtrl.overrideBlend = true;
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Clear Sky (0.50)##cld_b50"))
            {
                g_cloudCtrl.blendValue    = 0.50f;
                g_cloudCtrl.overrideBlend = true;
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Storm 100% (1.00)##cld_b100"))
            {
                g_cloudCtrl.blendValue    = 1.0f;
                g_cloudCtrl.overrideBlend = true;
            }

            // Drift Speed & Sky Rotation Angle
            ImGui::Spacing();
            ImGui::Checkbox("Override Drift Speed##cld_drift_en", &g_cloudCtrl.overrideDrift);
            item_tip("Multiplies CloudDome rotation speed (0.0x = frozen clouds, 1.0x = vanilla, 10x-50x = fast timelapse drift).");
            ImGui::SetNextItemWidth(sliderW);
            if (ImGui::SliderFloat("Drift Speed Mult##cld_drift_val", &g_cloudCtrl.driftMult, 0.0f, 50.0f, "%.1fx"))
                g_cloudCtrl.overrideDrift = true;

            if (ImGui::Checkbox("Manual Sky Angle##cld_ang_en", &g_cloudCtrl.overrideAngle))
            {
                if (g_cloudCtrl.overrideAngle)
                    g_cloudCtrl.manualAngleDeg = clamp_flt(angleDeg, 0.0f, 360.0f);
            }
            item_tip("Manually rotates the entire sky cloud dome (0 - 360 degrees).");
            ImGui::SetNextItemWidth(sliderW);
            if (ImGui::SliderFloat("Sky Angle (deg)##cld_ang_val", &g_cloudCtrl.manualAngleDeg, 0.0f, 360.0f, "%.1f deg"))
                g_cloudCtrl.overrideAngle = true;

            // Advanced SkyRenderState shader parameters
            if (ImGui::TreeNode("Advanced CloudDome Shader Params##cld_shader_adv"))
            {
                if (!t.vanillaShaderOk)
                {
                    ImGui::TextColored(colMuted, "Waiting for SkyRenderState baseline...");
                }
                else
                {
                    ImGui::TextColored(colMuted, "Vanilla: Scale=%.3f Offset=%.3f Z=%.3f W=%.3f",
                                       t.origMaskScale, t.origMaskOffset, t.origSettingZ, t.origSettingW);
                    if (ImGui::Checkbox("Override Shader Params##cld_shd_en", &g_cloudCtrl.overrideShader))
                    {
                        if (g_cloudCtrl.overrideShader)
                        {
                            g_cloudCtrl.maskScale     = t.origMaskScale;
                            g_cloudCtrl.maskOffset    = t.origMaskOffset;
                            g_cloudCtrl.cloudSettingZ = t.origSettingZ;
                            g_cloudCtrl.cloudSettingW = t.origSettingW;
                        }
                    }
                    item_tip("Live-overrides SkyRenderState CloudMaskScale (+0x2A4), CloudMaskOffset (+0x2A8), and CloudSettings Z/W (+0x374/+0x378). Unchecking restores exact vanilla values.");

                    ImGui::SetNextItemWidth(sliderW);
                    if (ImGui::SliderFloat("CloudMask Scale##cld_mscale", &g_cloudCtrl.maskScale, 0.01f, 5.0f, "%.3f"))
                        g_cloudCtrl.overrideShader = true;
                    ImGui::SetNextItemWidth(sliderW);
                    if (ImGui::SliderFloat("CloudMask Offset##cld_moff", &g_cloudCtrl.maskOffset, -2.0f, 2.0f, "%.3f"))
                        g_cloudCtrl.overrideShader = true;
                    ImGui::SetNextItemWidth(sliderW);
                    if (ImGui::SliderFloat("CloudSettings Z##cld_sz", &g_cloudCtrl.cloudSettingZ, -2.0f, 5.0f, "%.3f"))
                        g_cloudCtrl.overrideShader = true;
                    ImGui::SetNextItemWidth(sliderW);
                    if (ImGui::SliderFloat("CloudSettings W##cld_sw", &g_cloudCtrl.cloudSettingW, -2.0f, 5.0f, "%.3f"))
                        g_cloudCtrl.overrideShader = true;
                }
                ImGui::TreePop();
            }

            // Reset + Snapshot buttons
            ImGui::Spacing();
            if (ImGui::Button("Reset Cloud Debug##cld_reset"))
            {
                g_cloudCtrl.overrideBlend  = false;
                g_cloudCtrl.overrideDrift  = false;
                g_cloudCtrl.driftMult      = 1.0f;
                g_cloudCtrl.overrideAngle  = false;
                g_cloudCtrl.overrideShader = false;
                InterlockedExchange(&g_reqResetCloudDebug, 1);
                snprintf(g_statusMsg, sizeof(g_statusMsg), "CloudDome debug reset to Vanilla");
            }
            item_tip("Disables all CloudDome overrides and re-enables Render Sky Clouds.");
            ImGui::SameLine();
            if (ImGui::Button("Save Snapshot##cld_dump"))
            {
                if (save_cloud_debug_snapshot())
                    snprintf(g_statusMsg, sizeof(g_statusMsg), "Saved bin\\CloudDebugLog.txt");
                else
                    snprintf(g_statusMsg, sizeof(g_statusMsg), "Failed writing bin\\CloudDebugLog.txt");
            }
            item_tip("Writes live CCloudDome telemetry and shader values to bin\\CloudDebugLog.txt.");
        }
    }

    if (dirty && g_autoApply)
        save_config_to_ini();

    // ------------------------------------------------------------------------
    // FOOTER
    // ------------------------------------------------------------------------
    ImGui::Spacing();
    ImGui::Separator();

    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.08f, 0.58f, 0.52f, 1.0f));
    if (ImGui::Button("Save"))
        save_config_to_ini("Saved to bin\\WeatherMod.ini");
    ImGui::PopStyleColor();
    item_tip("Save to bin\\WeatherMod.ini.");
    ImGui::SameLine();
    if (ImGui::Button("Reset Default"))
    {
        int keepCmd     = g_cfg.commandId;
        int keepTimeCmd = g_cfg.timeCommandId;
        bool keepOsd    = g_cfg.showOsdClock;
        g_cfg = WeatherConfig{};
        g_cfg.commandId     = keepCmd;
        g_cfg.timeCommandId = keepTimeCmd;
        g_cfg.showOsdClock  = keepOsd;
        g_selectedDayPreset  = kDefaultDayPreset;
        g_selectedRainPreset = kDefaultRainPreset;
        save_config_to_ini("Reset to Mod Default (36m/36m, Clear 1-287m, 10% Load)");
    }
    item_tip("Restore defaults (36m/36m cycle, Clear 1-287m avg 2 days, Rain 2-10m, 10% load chance).");
    ImGui::SameLine();
    ImGui::Checkbox("Auto-Apply", &g_autoApply);
    item_tip("Save changes automatically.");
    if (availW >= 490.0f * uiScale) ImGui::SameLine();
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(colMuted, "%s%s", (availW >= 490.0f * uiScale) ? "| " : "", g_statusMsg);
    ImGui::PopTextWrapPos();
}

static void on_draw_settings(reshade::api::effect_runtime *)
{
    draw_panel_contents();
}

static void on_draw_osd(reshade::api::effect_runtime *)
{
    if (!g_cfg.showOsdClock) return;
    poll_live_telemetry();
    if (!g_liveValid || !g_liveSeenSession || g_live.timeOfDaySec < 0.0f) return;

    int totalSec = static_cast<int>(g_live.timeOfDaySec) % 86400;
    if (totalSec < 0) totalSec += 86400;
    int hh = totalSec / 3600, mm = (totalSec % 3600) / 60, ss = totalSec % 60;
    bool isDay    = (g_live.timeOfDaySec >= 21600.0f && g_live.timeOfDaySec < 64800.0f);
    bool isFrozen = ((g_live.dayStatus & 2u) != 0);
    bool isPcSync = ((g_live.dayStatus & 8u) != 0);
    float storm   = clamp_flt(g_live.currentStorm, 0.0f, 1.0f);

    const ImVec4 colDay   (1.00f, 0.84f, 0.35f, 1.0f);
    const ImVec4 colNight (0.55f, 0.78f, 1.00f, 1.0f);
    ImGui::TextColored(isDay ? colDay : colNight, "%02d:%02d:%02d (%s)%s%s  |  %s (%.0f%%)",
        hh, mm, ss,
        isDay ? "Day" : "Night",
        isFrozen ? " [FROZEN]" : "",
        (!isFrozen && isPcSync) ? " [PC]" : "",
        describe_storm(storm),
        storm * 100.0f);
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
        g_addonStartTick = GetTickCount();
        init_paths(hinstDLL);
        load_config_from_ini();
        reload_profiles();
        g_initialized = true;
        install_cloud_hook();
        reshade::register_overlay(nullptr, on_draw_settings);
        reshade::register_overlay("OSD", on_draw_osd);
        break;

    case DLL_PROCESS_DETACH:
        if (g_initialized)
        {
            reshade::unregister_overlay("OSD", on_draw_osd);
            reshade::unregister_overlay(nullptr, on_draw_settings);
            uninstall_cloud_hook(lpvReserved != nullptr);
            reshade::unregister_addon(hinstDLL);
            g_initialized = false;
        }
        break;
    }
    return TRUE;
}
