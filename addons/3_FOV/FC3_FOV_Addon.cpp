// ============================================================================
// Far Cry 3 - Weapon FOV & Camera Shake Control (ReShade Add-on v1.3)
// Target: FC3_d3d11.dll (DX11 v1.06), ReShade 5.9+.
// Hooks: GetWeaponFovValues (+0x0130F780),
//        CPlayerCamera::UpdateOffsets (+0x01416580, +0x01416706).
// Config: bin\WeaponFovMod.ini, bin\WeaponFovPresets.ini.
// ============================================================================

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#define ImTextureID ImU64
#include <imgui.h>
#include <reshade.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

extern "C" {
__declspec(dllexport) const char *NAME = "FC3 Weather Mod: Weapon FOV & Camera Shake";
__declspec(dllexport) const char *DESCRIPTION =
    "Weapon FOV (Hipfire & ADS), World Camera FOV, and live Camera Shake / Firing Shake control for Far Cry 3.";
}

// ============================================================================
// Verified FC3_d3d11.dll (v1.06, ImageBase 0x10000000) RVAs & Struct Offsets
// ============================================================================
static constexpr uintptr_t kRvaGetWeaponFovValues   = 0x0130F780; // __usercall<eax=CWeapon*>(float* outHip, float* outAdsWorld, float* outAdsNear), ret 0x0C
static constexpr uintptr_t kRvaCallerNearFovUpdate  = 0x00333E21; // return addr where ESI = CCameraPawnComponent*
static constexpr uintptr_t kRvaCallerVehicleFov     = 0x003340DF; // return addr where EDI = CCameraPawnComponent*
static constexpr uintptr_t kRvaCallerAdsFovCalc     = 0x00330FAB; // return addr where [EDI+0x24] = CCameraPawnComponent*
static constexpr uintptr_t kRvaCamShakeMid          = 0x01416580; // 8B 4D 0C 8B 41 24 (6 bytes) - CPlayerCamera::UpdateOffsets after World/Rumble shake
static constexpr uintptr_t kRvaCamShakeEnd          = 0x01416706; // 8D 46 08 83 CA FF (6 bytes) - CPlayerCamera::UpdateOffsets after Pawn Weapon/Sway shake

static constexpr uintptr_t kRvaVideoSettingsPtr     = 0x02829F38; // -> +0x40 = native FOVScaleFactor (1.2375 = 90 deg)
static constexpr uintptr_t kOffFovScaleFactor       = 0x0040;     // float: degrees * 0.01375f (safe with ADS/scopes/cutscenes)
static constexpr uintptr_t kRvaGfxFovNearOverride   = 0x02845594; // float degrees (0.0f = off, live drag preview only)
static constexpr float     kDegToFovScale           = 0.01375f;   // 90 deg * 0.01375 = 1.2375 (exact FC3 GamerProfile scale)

// CWeaponProperties::CommonProperties offsets (verified in FC3_d3d11.dll v1.06)
static constexpr uintptr_t kOffPropLeftRecoil       = 0x00CC;     // fLeftRecoilPerShot
static constexpr uintptr_t kOffPropRightRecoil      = 0x00D0;     // fRightRecoilPerShot
static constexpr uintptr_t kOffPropVertRecoil       = 0x00D4;     // fVerticalRecoilPerShot
static constexpr uintptr_t kOffPropLeftRoll         = 0x00D8;     // fLeftRollPerShot
static constexpr uintptr_t kOffPropRightRoll        = 0x00DC;     // fRightRollPerShot
static constexpr uintptr_t kOffPropMaxYOffset       = 0x00E0;     // fMaxYOffset
static constexpr uintptr_t kOffPropYOffsetPerShot   = 0x00E4;     // fYOffsetPerShot
static constexpr uintptr_t kOffPropAdsMaxYOffset    = 0x00E8;     // fIronsightMaxYOffset
static constexpr uintptr_t kOffPropAdsYOffsetShot   = 0x00EC;     // fIronsightYOffsetPerShot
static constexpr uintptr_t kOffPropYawBlend         = 0x0154;     // fRecoilWeaponOffsetYawBlend
static constexpr uintptr_t kOffPropPitchBlend       = 0x0158;     // fRecoilWeaponOffsetPitchBlend
static constexpr uintptr_t kOffPropAdsNearFovDeg    = 0x028C;     // fIronsightNearFOVDegrees
static constexpr uintptr_t kOffPropDrivingFovDeg    = 0x0314;     // drivingAndShootingFOVDegrees
static constexpr uintptr_t kOffPropRumbleMult       = 0x06FC;     // fRumbleMultiplier
static constexpr uintptr_t kOffPropRumbleAdsMult    = 0x0700;     // fRumbleMultiplierIronsight
static constexpr uintptr_t kOffPropNearFovDeg       = 0x07CC;     // fNearFovDegrees
static constexpr uintptr_t kOffPropIsScopeAttached  = 0x07F4;     // bIsScopeAttached (uint8_t)

// CCameraPawnComponent live FOV & Shake offsets (radians / meters)
static constexpr uintptr_t kOffCamShakeRotX         = 0x00F8;     // float pitch shake offset (rad)
static constexpr uintptr_t kOffCamShakeRotY         = 0x00FC;     // float roll shake offset (rad)
static constexpr uintptr_t kOffCamShakeRotZ         = 0x0100;     // float yaw shake offset (rad)
static constexpr uintptr_t kOffCamShakePosX         = 0x0110;     // float pos X shake offset (m)
static constexpr uintptr_t kOffCamShakePosY         = 0x0114;     // float pos Y shake offset (m)
static constexpr uintptr_t kOffCamShakePosZ         = 0x0118;     // float pos Z shake offset (m)
static constexpr uintptr_t kOffCamIsHipNear         = 0x01BD;     // uint8_t: 1=Hipfire, 0=ADS
static constexpr uintptr_t kOffCamAdsNearSpeed      = 0x01C0;     // float (0.5f on hipfire restore)
static constexpr uintptr_t kOffCamAdsNearElapsed    = 0x01C4;     // float
static constexpr uintptr_t kOffCamAdsNearDuration   = 0x01C8;     // float
static constexpr uintptr_t kOffCamTargetNearRad     = 0x01CC;     // float (radians)
static constexpr uintptr_t kOffCamBlendActive       = 0x020D;     // uint8_t (1=active custom NearFOV)
static constexpr uintptr_t kOffCamCurNearRad        = 0x0210;     // float (radians)
static constexpr uintptr_t kOffCamNearElapsed       = 0x0214;     // float
static constexpr uintptr_t kOffCamNearDuration      = 0x0218;     // float
static constexpr uintptr_t kOffCamHipNearRad        = 0x021C;     // float (radians)
static constexpr uintptr_t kOffCamBaseNearRad       = 0x0234;     // float (radians)

static constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
static constexpr float kRadToDeg = 180.0f / 3.14159265358979323846f;

// ============================================================================
// Config & Presets
// ============================================================================
struct FovConfig
{
    bool  hipFovEnabled     = false;  // OFF by default so user's installed Edition (Vanilla or FOV 90) stays untouched until toggled ON
    float hipWeaponFov      = 90.0f;  // 55 - 120 deg

    bool  adsFovEnabled     = false;
    int   adsMode           = 0;      // 0 = Offset from each gun's default, 1 = Fixed degrees
    float adsFovOffset      = 10.0f;  // -20 to +45 deg
    float adsFixedFov       = 60.0f;  // 25 to 110 deg
    bool  skipSniperScopes  = true;   // Keep sniper scopes full-screen!

    bool  worldFovEnabled   = false;
    float worldFov          = 95.0f;  // 60 - 130 deg

    // Camera Shake & Weapon Firing Shake Control (live hooks + CWeaponProperties scaling)
    bool  shakeControlEnabled = false; // OFF by default so installed Edition stays untouched until enabled
    float worldShakeScale     = 1.00f; // 0.00 - 1.50 (explosions, sprint, hits, movement bob, shooting shake)
    float weaponCamShakeScale = 1.00f; // 0.00 - 1.50 (Jason camera sway, weapon jolt, hit punch, roll)
    float firingVisualScale   = 1.00f; // 0.00 - 1.50 (weapon roll, scope kickback, yaw/pitch offset blend, rumble)
    float firingRecoilScale   = 1.00f; // 0.00 - 1.50 (camera climb: fVertical/Left/RightRecoilPerShot)
};

struct BuiltinPreset
{
    const char *name;
    bool  hipOn;
    float hipFov;
    bool  adsOn;
    int   adsMode;
    float adsOff;
    float adsFix;
    bool  skipScopes;
};

static const BuiltinPreset kBuiltinPresets[] = {
    { "Mod Default (Keep Installed Edition)",   false,  90.0f, false, 0,  0.0f, 60.0f, true },
    { "Vanilla FC3 (65 deg Hip)",               true,   65.0f, false, 0,  0.0f, 55.0f, true },
    { "Classic Close (75 deg Hip)",             true,   75.0f, false, 0,  0.0f, 55.0f, true },
    { "Balanced Modern (85 deg Hip)",           true,   85.0f, false, 0,  0.0f, 58.0f, true },
    { "Mod Wide (90 deg Hip)",                  true,   90.0f, false, 0,  0.0f, 60.0f, true },
    { "Ultra Wide (100 deg Hip)",               true,  100.0f, false, 0,  0.0f, 65.0f, true },
    { "Modern Tactical (90 deg Hip / +10 ADS)", true,   90.0f, true,  0, 10.0f, 60.0f, true },
    { "Wide Pull-Back (98 deg Hip / +15 ADS)",  true,   98.0f, true,  0, 15.0f, 65.0f, true },
};
static constexpr int kNumBuiltinPresets = static_cast<int>(sizeof(kBuiltinPresets) / sizeof(kBuiltinPresets[0]));

struct CustomPreset
{
    std::string name;
    FovConfig   cfg;
};

// ============================================================================
// Cached Original Weapon Properties & Runtime State
// ============================================================================
struct WeaponPropCache
{
    uintptr_t props             = 0;
    float     origNearFov       = 90.0f;
    float     origDrivingFov    = 90.0f;
    float     origAdsNearFov    = 50.0f;
    uint8_t   isScope           = 0;
    bool      recoilValid       = false;
    float     origLeftRecoil    = 0.0f;
    float     origRightRecoil   = 0.0f;
    float     origVertRecoil    = 0.0f;
    float     origLeftRoll      = 0.0f;
    float     origRightRoll     = 0.0f;
    float     origMaxYOffset    = 0.0f;
    float     origYOffsetShot   = 0.0f;
    float     origAdsMaxYOffset = 0.0f;
    float     origAdsYOffsetShot= 0.0f;
    float     origYawBlend      = 0.0f;
    float     origPitchBlend    = 0.0f;
    float     origRumbleMult    = 1.0f;
    float     origRumbleAdsMult = 1.0f;
};

static constexpr int kMaxCachedWeapons = 96;

static FovConfig        g_cfg;
static FovConfig        g_rtBuf[2];
static std::atomic<int> g_rtIdx{0};

static CRITICAL_SECTION g_lock;
static bool             g_lockInit = false;
static WeaponPropCache  g_cache[kMaxCachedWeapons];
static int              g_cacheCount = 0;

static std::atomic<uintptr_t> g_lastCamPawn{0};
static std::atomic<bool>      g_seenWeapon{false};
static std::atomic<float>     g_liveOrigHip{0.0f};
static std::atomic<float>     g_liveAppliedHip{0.0f};
static std::atomic<float>     g_liveOrigAds{0.0f};
static std::atomic<float>     g_liveAppliedAds{0.0f};
static std::atomic<bool>      g_liveIsScope{false};
static std::atomic<bool>      g_liveInAds{false};
static std::atomic<float>     g_liveWorldShakeDeg{0.0f};
static std::atomic<float>     g_liveWeaponShakeDeg{0.0f};
static std::atomic<bool>      g_shakeHookSeen{false};

// Game-thread state shared strictly between kRvaCamShakeMid and kRvaCamShakeEnd in same UpdateOffsets call
static uintptr_t g_midShakeCam    = 0;
static float     g_midShakeRot[3] = {};
static float     g_midShakePos[3] = {};

static HMODULE          g_fc3Mod       = nullptr;
static bool             g_hookAttempted = false;
static bool             g_hookInstalled = false;
static uint8_t          g_origBytes[9]  = {};
static void            *g_stubMem       = nullptr;
static bool             g_shakeHooksInstalled = false;
static uint8_t          g_origShakeMid[6]     = {};
static uint8_t          g_origShakeEnd[6]     = {};
static void            *g_shakeStubMem        = nullptr;
static bool             g_initialized   = false;
static bool             g_autoApply     = true;
static bool             g_dirtyApply    = false;
static bool             g_wroteWorldFov = false;
static bool             g_origWorldScaleSaved = false;
static float            g_origWorldScale      = 1.2375f;
static bool             g_previewNearActive   = false;

static char             g_iniPath[MAX_PATH]     = {};
static char             g_presetsPath[MAX_PATH] = {};
static char             g_statusMsg[160]        = "Loaded.";
static int              g_selectedPreset        = 0;
static char             g_newPresetBuf[48]      = {};
static std::vector<CustomPreset> g_customPresets;

// ============================================================================
// Safe Memory Helpers
// ============================================================================
static float clamp_flt(float v, float lo, float hi)
{
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static bool is_readable(uintptr_t addr, size_t size)
{
    if (addr < 0x10000u) return false;
    MEMORY_BASIC_INFORMATION mbi = {};
    if (VirtualQuery(reinterpret_cast<LPCVOID>(addr), &mbi, sizeof(mbi)) == 0)
        return false;
    if (mbi.State != MEM_COMMIT || (mbi.Protect & PAGE_GUARD))
        return false;
    DWORD prot = mbi.Protect & 0xFFu;
    if (prot == PAGE_NOACCESS) return false;
    uintptr_t regionEnd = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
    return (addr + size) <= regionEnd;
}

static bool is_writable(uintptr_t addr, size_t size)
{
    if (addr < 0x10000u) return false;
    MEMORY_BASIC_INFORMATION mbi = {};
    if (VirtualQuery(reinterpret_cast<LPCVOID>(addr), &mbi, sizeof(mbi)) == 0)
        return false;
    if (mbi.State != MEM_COMMIT || (mbi.Protect & PAGE_GUARD))
        return false;
    DWORD prot = mbi.Protect & 0xFFu;
    bool w = (prot == PAGE_READWRITE || prot == PAGE_WRITECOPY ||
              prot == PAGE_EXECUTE_READWRITE || prot == PAGE_EXECUTE_WRITECOPY);
    if (!w) return false;
    uintptr_t regionEnd = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
    return (addr + size) <= regionEnd;
}

static bool is_valid_cam_pawn(uintptr_t cam)
{
    if (!is_writable(cam, 0x240)) return false;
    uint8_t hipFlag   = *reinterpret_cast<const uint8_t *>(cam + kOffCamIsHipNear);
    uint8_t blendFlag = *reinterpret_cast<const uint8_t *>(cam + kOffCamBlendActive);
    if (hipFlag > 1 || blendFlag > 1) return false;
    float hipRad = *reinterpret_cast<const float *>(cam + kOffCamHipNearRad);
    if (!std::isfinite(hipRad) || hipRad < 0.0f || hipRad > 2.80f) return false;
    return true;
}

static void publish_runtime_config()
{
    int next = 1 - g_rtIdx.load(std::memory_order_relaxed);
    g_rtBuf[next] = g_cfg;
    g_rtIdx.store(next, std::memory_order_release);
}

// ============================================================================
// Weapon Properties Cache & Hook Callback (Called on Game Thread)
// ============================================================================
static bool is_sane_recoil_flt(float v, float maxAbs)
{
    return std::isfinite(v) && std::fabs(v) <= maxAbs;
}

static void apply_weapon_recoil_to_props(const WeaponPropCache &e, const FovConfig &cfg)
{
    if (!e.recoilValid || !is_writable(e.props, 0x800))
        return;

    float vis = cfg.shakeControlEnabled ? clamp_flt(cfg.firingVisualScale, 0.0f, 1.5f) : 1.0f;
    float rec = cfg.shakeControlEnabled ? clamp_flt(cfg.firingRecoilScale, 0.0f, 1.5f) : 1.0f;
    float rmb = cfg.shakeControlEnabled ? clamp_flt(cfg.firingVisualScale * cfg.worldShakeScale, 0.0f, 1.5f) : 1.0f;

    *reinterpret_cast<float *>(e.props + kOffPropLeftRecoil)     = e.origLeftRecoil    * rec;
    *reinterpret_cast<float *>(e.props + kOffPropRightRecoil)    = e.origRightRecoil   * rec;
    *reinterpret_cast<float *>(e.props + kOffPropVertRecoil)     = e.origVertRecoil    * rec;

    *reinterpret_cast<float *>(e.props + kOffPropLeftRoll)       = e.origLeftRoll      * vis;
    *reinterpret_cast<float *>(e.props + kOffPropRightRoll)      = e.origRightRoll     * vis;
    *reinterpret_cast<float *>(e.props + kOffPropMaxYOffset)     = e.origMaxYOffset    * vis;
    *reinterpret_cast<float *>(e.props + kOffPropYOffsetPerShot) = e.origYOffsetShot   * vis;
    *reinterpret_cast<float *>(e.props + kOffPropAdsMaxYOffset)  = e.origAdsMaxYOffset * vis;
    *reinterpret_cast<float *>(e.props + kOffPropAdsYOffsetShot) = e.origAdsYOffsetShot* vis;
    *reinterpret_cast<float *>(e.props + kOffPropYawBlend)       = e.origYawBlend      * vis;
    *reinterpret_cast<float *>(e.props + kOffPropPitchBlend)     = e.origPitchBlend    * vis;

    *reinterpret_cast<float *>(e.props + kOffPropRumbleMult)     = e.origRumbleMult    * rmb;
    *reinterpret_cast<float *>(e.props + kOffPropRumbleAdsMult)  = e.origRumbleAdsMult * rmb;
}

static WeaponPropCache *find_or_add_weapon_cache_locked(uintptr_t props)
{
    for (int i = 0; i < g_cacheCount; ++i)
    {
        if (g_cache[i].props == props)
            return &g_cache[i];
    }
    if (g_cacheCount >= kMaxCachedWeapons)
        return nullptr;

    WeaponPropCache &e = g_cache[g_cacheCount++];
    e.props          = props;
    e.origNearFov    = *reinterpret_cast<const float *>(props + kOffPropNearFovDeg);
    e.origDrivingFov = *reinterpret_cast<const float *>(props + kOffPropDrivingFovDeg);
    e.origAdsNearFov = *reinterpret_cast<const float *>(props + kOffPropAdsNearFovDeg);
    e.isScope        = *reinterpret_cast<const uint8_t *>(props + kOffPropIsScopeAttached);

    float lRec = *reinterpret_cast<const float *>(props + kOffPropLeftRecoil);
    float rRec = *reinterpret_cast<const float *>(props + kOffPropRightRecoil);
    float vRec = *reinterpret_cast<const float *>(props + kOffPropVertRecoil);
    float lRol = *reinterpret_cast<const float *>(props + kOffPropLeftRoll);
    float rRol = *reinterpret_cast<const float *>(props + kOffPropRightRoll);
    float mY   = *reinterpret_cast<const float *>(props + kOffPropMaxYOffset);
    float yS   = *reinterpret_cast<const float *>(props + kOffPropYOffsetPerShot);
    float amY  = *reinterpret_cast<const float *>(props + kOffPropAdsMaxYOffset);
    float ayS  = *reinterpret_cast<const float *>(props + kOffPropAdsYOffsetShot);
    float yBld = *reinterpret_cast<const float *>(props + kOffPropYawBlend);
    float pBld = *reinterpret_cast<const float *>(props + kOffPropPitchBlend);
    float rmb  = *reinterpret_cast<const float *>(props + kOffPropRumbleMult);
    float rmbA = *reinterpret_cast<const float *>(props + kOffPropRumbleAdsMult);

    if (is_sane_recoil_flt(lRec, 60.0f) && is_sane_recoil_flt(rRec, 60.0f) &&
        is_sane_recoil_flt(vRec, 60.0f) && is_sane_recoil_flt(lRol, 60.0f) &&
        is_sane_recoil_flt(rRol, 60.0f) && is_sane_recoil_flt(mY, 5.0f) &&
        is_sane_recoil_flt(yS, 5.0f)    && is_sane_recoil_flt(amY, 5.0f) &&
        is_sane_recoil_flt(ayS, 5.0f)   && is_sane_recoil_flt(yBld, 100.0f) &&
        is_sane_recoil_flt(pBld, 100.0f)&& is_sane_recoil_flt(rmb, 20.0f) &&
        is_sane_recoil_flt(rmbA, 20.0f))
    {
        e.recoilValid        = true;
        e.origLeftRecoil     = lRec;
        e.origRightRecoil    = rRec;
        e.origVertRecoil     = vRec;
        e.origLeftRoll       = lRol;
        e.origRightRoll      = rRol;
        e.origMaxYOffset     = mY;
        e.origYOffsetShot    = yS;
        e.origAdsMaxYOffset  = amY;
        e.origAdsYOffsetShot = ayS;
        e.origYawBlend       = yBld;
        e.origPitchBlend     = pBld;
        e.origRumbleMult     = rmb;
        e.origRumbleAdsMult  = rmbA;
    }
    return &e;
}

static void __stdcall post_get_weapon_fov(void *weapon, float *outHipNear, float *outAdsWorld, float *outAdsNear,
                                          uintptr_t retAddr, uintptr_t regEsi, uintptr_t regEdi)
{
    (void)outAdsWorld;
    if (!weapon || !outHipNear || !outAdsNear) return;

    const FovConfig &cfg = g_rtBuf[g_rtIdx.load(std::memory_order_acquire)];
    uintptr_t base = reinterpret_cast<uintptr_t>(g_fc3Mod);

    // Opportunistically capture live CCameraPawnComponent* from verified callers
    if (base != 0)
    {
        uintptr_t candCam = 0;
        if (retAddr == base + kRvaCallerNearFovUpdate)
            candCam = regEsi;
        else if (retAddr == base + kRvaCallerVehicleFov)
            candCam = regEdi;
        else if (retAddr == base + kRvaCallerAdsFovCalc && is_readable(regEdi + 0x24, 4))
            candCam = *reinterpret_cast<const uintptr_t *>(regEdi + 0x24);

        if (candCam != 0 && is_valid_cam_pawn(candCam))
            g_lastCamPawn.store(candCam, std::memory_order_release);
    }

    uintptr_t wAddr = reinterpret_cast<uintptr_t>(weapon);
    if (!is_readable(wAddr + 0x48, 4)) return;
    uintptr_t holder = *reinterpret_cast<const uintptr_t *>(wAddr + 0x48);
    if (!is_readable(holder + 0x64, 4)) return;
    uintptr_t props = *reinterpret_cast<const uintptr_t *>(holder + 0x64);
    if (!is_writable(props, 0x800)) return;

    float origHip     = *outHipNear;
    float origAdsNear = *outAdsNear;
    uint8_t isScopeFlag = *reinterpret_cast<const uint8_t *>(props + kOffPropIsScopeAttached);

    if (g_lockInit)
    {
        EnterCriticalSection(&g_lock);
        WeaponPropCache *entry = find_or_add_weapon_cache_locked(props);
        if (entry)
        {
            origHip = entry->origNearFov;
            if (cfg.hipFovEnabled)
            {
                *reinterpret_cast<float *>(props + kOffPropNearFovDeg)    = cfg.hipWeaponFov;
                *reinterpret_cast<float *>(props + kOffPropDrivingFovDeg) = cfg.hipWeaponFov;
            }
            else
            {
                *reinterpret_cast<float *>(props + kOffPropNearFovDeg)    = entry->origNearFov;
                *reinterpret_cast<float *>(props + kOffPropDrivingFovDeg) = entry->origDrivingFov;
            }
            apply_weapon_recoil_to_props(*entry, cfg);
        }
        LeaveCriticalSection(&g_lock);
    }

    bool isHighZoomScope = (isScopeFlag != 0) || (origAdsNear < 20.0f);

    float appliedHip = *outHipNear;
    if (cfg.hipFovEnabled)
    {
        appliedHip  = clamp_flt(cfg.hipWeaponFov, 55.0f, 120.0f);
        *outHipNear = appliedHip;
    }

    float appliedAds = origAdsNear;
    if (cfg.adsFovEnabled && !(cfg.skipSniperScopes && isHighZoomScope))
    {
        if (cfg.adsMode == 0)
            appliedAds = clamp_flt(origAdsNear + cfg.adsFovOffset, 15.0f, 115.0f);
        else
            appliedAds = clamp_flt(cfg.adsFixedFov, 15.0f, 115.0f);
        *outAdsNear = appliedAds;
    }

    g_liveOrigHip.store(origHip, std::memory_order_relaxed);
    g_liveAppliedHip.store(appliedHip, std::memory_order_relaxed);
    g_liveOrigAds.store(origAdsNear, std::memory_order_relaxed);
    g_liveAppliedAds.store(appliedAds, std::memory_order_relaxed);
    g_liveIsScope.store(isHighZoomScope, std::memory_order_relaxed);
    g_seenWeapon.store(true, std::memory_order_release);
}

// ============================================================================
// Apply Live Changes Immediately to Cached Weapons & Active CCameraPawnComponent
// ============================================================================
static void apply_live_fov_now()
{
    if (!g_fc3Mod) return;
    uintptr_t base = reinterpret_cast<uintptr_t>(g_fc3Mod);

    // 1. Update all cached weapon properties in memory
    if (g_lockInit)
    {
        EnterCriticalSection(&g_lock);
        for (int i = 0; i < g_cacheCount; ++i)
        {
            uintptr_t p = g_cache[i].props;
            if (!is_writable(p, 0x800)) continue;
            if (g_cfg.hipFovEnabled)
            {
                *reinterpret_cast<float *>(p + kOffPropNearFovDeg)    = g_cfg.hipWeaponFov;
                *reinterpret_cast<float *>(p + kOffPropDrivingFovDeg) = g_cfg.hipWeaponFov;
            }
            else
            {
                *reinterpret_cast<float *>(p + kOffPropNearFovDeg)    = g_cache[i].origNearFov;
                *reinterpret_cast<float *>(p + kOffPropDrivingFovDeg) = g_cache[i].origDrivingFov;
            }
            apply_weapon_recoil_to_props(g_cache[i], g_cfg);
        }
        LeaveCriticalSection(&g_lock);
    }

    // 2. Push live Hipfire / ADS NearFOV immediately into active CCameraPawnComponent
    uintptr_t cam = g_lastCamPawn.load(std::memory_order_acquire);
    if (cam != 0 && is_valid_cam_pawn(cam))
    {
        uint8_t isHip = *reinterpret_cast<const uint8_t *>(cam + kOffCamIsHipNear);
        g_liveInAds.store(isHip == 0, std::memory_order_relaxed);

        if (isHip == 1)
        {
            float targetDeg = g_cfg.hipFovEnabled ? g_cfg.hipWeaponFov : g_liveOrigHip.load(std::memory_order_relaxed);
            if (targetDeg >= 40.0f && targetDeg <= 130.0f)
            {
                float rad = targetDeg * kDegToRad;
                // Exact sequence used by FC3_d3d11.dll WeaponFOV_Func1 (0x102F40D8) & 0x10C0FE60:
                *reinterpret_cast<float *>(cam + kOffCamHipNearRad)      = rad;
                *reinterpret_cast<float *>(cam + kOffCamNearDuration)    = 1.0f;
                *reinterpret_cast<float *>(cam + kOffCamNearElapsed)     = 1.0f;
                *reinterpret_cast<uint8_t *>(cam + kOffCamBlendActive)   = 1;
                *reinterpret_cast<float *>(cam + kOffCamBaseNearRad)     = rad;
                *reinterpret_cast<float *>(cam + kOffCamTargetNearRad)   = rad;
                *reinterpret_cast<uint8_t *>(cam + kOffCamIsHipNear)     = 1;
                *reinterpret_cast<float *>(cam + kOffCamAdsNearElapsed)  = 0.0f;
                *reinterpret_cast<float *>(cam + kOffCamAdsNearDuration) = 0.0f;
                *reinterpret_cast<float *>(cam + kOffCamAdsNearSpeed)    = 0.5f;
                g_liveAppliedHip.store(targetDeg, std::memory_order_relaxed);
            }
        }
        else
        {
            bool  isScope = g_liveIsScope.load(std::memory_order_relaxed);
            float origAds = g_liveOrigAds.load(std::memory_order_relaxed);
            if (origAds >= 5.0f && origAds <= 120.0f)
            {
                float targetAds = origAds;
                if (g_cfg.adsFovEnabled && !(g_cfg.skipSniperScopes && isScope))
                {
                    targetAds = (g_cfg.adsMode == 0)
                        ? clamp_flt(origAds + g_cfg.adsFovOffset, 15.0f, 115.0f)
                        : clamp_flt(g_cfg.adsFixedFov, 15.0f, 115.0f);
                }
                float rad = targetAds * kDegToRad;
                *reinterpret_cast<float *>(cam + kOffCamTargetNearRad)  = rad;
                *reinterpret_cast<float *>(cam + kOffCamAdsNearElapsed) = 1.0f;
                *reinterpret_cast<float *>(cam + kOffCamAdsNearDuration)= 1.0f;
                g_liveAppliedAds.store(targetAds, std::memory_order_relaxed);
            }
        }
    }

    // 3. Native Game World Camera FOV (FOVScaleFactor — preserves ADS zoom, scopes, camera & cutscenes!)
    if (is_readable(base + kRvaVideoSettingsPtr, 4))
    {
        uintptr_t pSettings = *reinterpret_cast<const uintptr_t *>(base + kRvaVideoSettingsPtr);
        if (pSettings != 0 && is_writable(pSettings + kOffFovScaleFactor, 4))
        {
            float *pScale = reinterpret_cast<float *>(pSettings + kOffFovScaleFactor);
            if (!g_origWorldScaleSaved && std::isfinite(*pScale) && *pScale >= 0.4f && *pScale <= 2.5f)
            {
                g_origWorldScale      = *pScale;
                g_origWorldScaleSaved = true;
            }
            if (g_cfg.worldFovEnabled)
            {
                *pScale = clamp_flt(g_cfg.worldFov, 55.0f, 130.0f) * kDegToFovScale;
                g_wroteWorldFov = true;
            }
            else if (g_wroteWorldFov && g_origWorldScaleSaved)
            {
                *pScale = g_origWorldScale;
                g_wroteWorldFov = false;
            }
        }
    }

    g_dirtyApply = false;
}

static void set_near_preview_override(float degOrZero)
{
    if (!g_fc3Mod) return;
    uintptr_t addr = reinterpret_cast<uintptr_t>(g_fc3Mod) + kRvaGfxFovNearOverride;
    if (!is_writable(addr, 4)) return;
    if (degOrZero > 0.0f)
    {
        *reinterpret_cast<float *>(addr) = clamp_flt(degOrZero, 40.0f, 130.0f);
        g_previewNearActive = true;
    }
    else if (g_previewNearActive)
    {
        *reinterpret_cast<float *>(addr) = 0.0f;
        g_previewNearActive = false;
    }
}

// ============================================================================
// Live Camera Shake & Jason Tremor Hooks (CPlayerCamera::UpdateOffsets)
//   +0x01416580: World/Sprint/Explosion/Hit/Shooting Rumble Camera Shake
//   +0x01416706: Pawn Weapon/Sway/Hit/Roll Camera Offsets (+0x5BC..+0x5F8)
// ============================================================================
static void __cdecl on_cam_shake_mid(uintptr_t cam)
{
    if (cam < 0x10000u || !is_writable(cam + kOffCamShakeRotX, 0x28))
    {
        g_midShakeCam = 0;
        return;
    }

    float *pRot = reinterpret_cast<float *>(cam + kOffCamShakeRotX);
    float *pPos = reinterpret_cast<float *>(cam + kOffCamShakePosX);

    float rx = pRot[0], ry = pRot[1], rz = pRot[2];
    float px = pPos[0], py = pPos[1], pz = pPos[2];
    if (!std::isfinite(rx) || !std::isfinite(ry) || !std::isfinite(rz) ||
        !std::isfinite(px) || !std::isfinite(py) || !std::isfinite(pz))
    {
        g_midShakeCam = 0;
        return;
    }

    const FovConfig &cfg = g_rtBuf[g_rtIdx.load(std::memory_order_acquire)];
    if (cfg.shakeControlEnabled)
    {
        float s = clamp_flt(cfg.worldShakeScale, 0.0f, 1.5f);
        rx *= s; ry *= s; rz *= s;
        px *= s; py *= s; pz *= s;
        pRot[0] = rx; pRot[1] = ry; pRot[2] = rz;
        pPos[0] = px; pPos[1] = py; pPos[2] = pz;
    }

    g_midShakeCam    = cam;
    g_midShakeRot[0] = rx; g_midShakeRot[1] = ry; g_midShakeRot[2] = rz;
    g_midShakePos[0] = px; g_midShakePos[1] = py; g_midShakePos[2] = pz;

    float deg = std::sqrt(rx * rx + ry * ry + rz * rz) * kRadToDeg;
    float prev = g_liveWorldShakeDeg.load(std::memory_order_relaxed);
    float decayed = prev * 0.92f;
    g_liveWorldShakeDeg.store((deg > decayed) ? deg : decayed, std::memory_order_relaxed);
    g_shakeHookSeen.store(true, std::memory_order_relaxed);
}

static void __cdecl on_cam_shake_end(uintptr_t cam)
{
    if (cam == 0 || cam != g_midShakeCam || !is_writable(cam + kOffCamShakeRotX, 0x28))
        return;

    float *pRot = reinterpret_cast<float *>(cam + kOffCamShakeRotX);
    float *pPos = reinterpret_cast<float *>(cam + kOffCamShakePosX);

    float drx = pRot[0] - g_midShakeRot[0];
    float dry = pRot[1] - g_midShakeRot[1];
    float drz = pRot[2] - g_midShakeRot[2];
    float dpx = pPos[0] - g_midShakePos[0];
    float dpy = pPos[1] - g_midShakePos[1];
    float dpz = pPos[2] - g_midShakePos[2];

    if (!std::isfinite(drx) || !std::isfinite(dry) || !std::isfinite(drz) ||
        !std::isfinite(dpx) || !std::isfinite(dpy) || !std::isfinite(dpz))
        return;

    const FovConfig &cfg = g_rtBuf[g_rtIdx.load(std::memory_order_acquire)];
    if (cfg.shakeControlEnabled)
    {
        float s = clamp_flt(cfg.weaponCamShakeScale, 0.0f, 1.5f);
        drx *= s; dry *= s; drz *= s;
        dpx *= s; dpy *= s; dpz *= s;
        pRot[0] = g_midShakeRot[0] + drx;
        pRot[1] = g_midShakeRot[1] + dry;
        pRot[2] = g_midShakeRot[2] + drz;
        pPos[0] = g_midShakePos[0] + dpx;
        pPos[1] = g_midShakePos[1] + dpy;
        pPos[2] = g_midShakePos[2] + dpz;
    }

    float deg = std::sqrt(drx * drx + dry * dry + drz * drz) * kRadToDeg;
    float prev = g_liveWeaponShakeDeg.load(std::memory_order_relaxed);
    float decayed = prev * 0.92f;
    g_liveWeaponShakeDeg.store((deg > decayed) ? deg : decayed, std::memory_order_relaxed);
    g_midShakeCam = 0;
}

static uint8_t *build_cam_shake_stub(uint8_t *stub, uint8_t *target, const uint8_t *orig6, void (__cdecl *cb)(uintptr_t))
{
    uint8_t *p = stub;
    *p++ = 0x9C; // pushfd
    *p++ = 0x60; // pushad
    // sub esp, 0x80
    *p++ = 0x81; *p++ = 0xEC; *p++ = 0x80; *p++ = 0x00; *p++ = 0x00; *p++ = 0x00;
    // Save xmm0..xmm7
    *p++ = 0xF3; *p++ = 0x0F; *p++ = 0x7F; *p++ = 0x04; *p++ = 0x24;
    for (uint8_t i = 1; i < 8; ++i)
    {
        *p++ = 0xF3; *p++ = 0x0F; *p++ = 0x7F;
        *p++ = static_cast<uint8_t>(0x44 | (i << 3));
        *p++ = 0x24;
        *p++ = static_cast<uint8_t>(i * 0x10);
    }
    // 16-byte aligned cdecl call cb(edi)
    *p++ = 0x89; *p++ = 0xE5;                   // mov ebp, esp
    *p++ = 0x83; *p++ = 0xE4; *p++ = 0xF0;      // and esp, -16
    *p++ = 0x83; *p++ = 0xEC; *p++ = 0x0C;      // sub esp, 12
    *p++ = 0x57;                                // push edi (CCameraPawnComponent*)
    *p++ = 0xE8;                                // call cb
    int32_t relCb = static_cast<int32_t>(reinterpret_cast<uintptr_t>(cb) -
                                         (reinterpret_cast<uintptr_t>(p) + 4));
    memcpy(p, &relCb, 4); p += 4;
    *p++ = 0x89; *p++ = 0xEC;                   // mov esp, ebp
    // Restore xmm0..xmm7
    *p++ = 0xF3; *p++ = 0x0F; *p++ = 0x6F; *p++ = 0x04; *p++ = 0x24;
    for (uint8_t i = 1; i < 8; ++i)
    {
        *p++ = 0xF3; *p++ = 0x0F; *p++ = 0x6F;
        *p++ = static_cast<uint8_t>(0x44 | (i << 3));
        *p++ = 0x24;
        *p++ = static_cast<uint8_t>(i * 0x10);
    }
    // add esp, 0x80; popad; popfd
    *p++ = 0x81; *p++ = 0xC4; *p++ = 0x80; *p++ = 0x00; *p++ = 0x00; *p++ = 0x00;
    *p++ = 0x61;
    *p++ = 0x9D;
    // Execute original 6 bytes + jmp target + 6
    memcpy(p, orig6, 6); p += 6;
    *p++ = 0xE9;
    int32_t relBack = static_cast<int32_t>((reinterpret_cast<uintptr_t>(target) + 6) -
                                           (reinterpret_cast<uintptr_t>(p) + 4));
    memcpy(p, &relBack, 4); p += 4;
    return p;
}

static void install_shake_hooks(uintptr_t base)
{
    uint8_t *tMid = reinterpret_cast<uint8_t *>(base + kRvaCamShakeMid);
    uint8_t *tEnd = reinterpret_cast<uint8_t *>(base + kRvaCamShakeEnd);
    if (!is_readable(reinterpret_cast<uintptr_t>(tMid), 6) ||
        !is_readable(reinterpret_cast<uintptr_t>(tEnd), 6))
        return;

    static const uint8_t kSigMid[6] = { 0x8B, 0x4D, 0x0C, 0x8B, 0x41, 0x24 };
    static const uint8_t kSigEnd[6] = { 0x8D, 0x46, 0x08, 0x83, 0xCA, 0xFF };
    if (memcmp(tMid, kSigMid, 6) != 0 || memcmp(tEnd, kSigEnd, 6) != 0)
        return;

    uint8_t *mem = reinterpret_cast<uint8_t *>(
        VirtualAlloc(nullptr, 512, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!mem) return;

    uint8_t *stubMid = mem + 0x000;
    uint8_t *stubEnd = mem + 0x100;
    build_cam_shake_stub(stubMid, tMid, kSigMid, &on_cam_shake_mid);
    build_cam_shake_stub(stubEnd, tEnd, kSigEnd, &on_cam_shake_end);
    FlushInstructionCache(GetCurrentProcess(), mem, 512);

    memcpy(g_origShakeMid, tMid, 6);
    memcpy(g_origShakeEnd, tEnd, 6);

    DWORD oldProt1 = 0, oldProt2 = 0, dummy = 0;
    if (!VirtualProtect(tMid, 6, PAGE_EXECUTE_READWRITE, &oldProt1))
    {
        VirtualFree(mem, 0, MEM_RELEASE);
        return;
    }
    if (!VirtualProtect(tEnd, 6, PAGE_EXECUTE_READWRITE, &oldProt2))
    {
        VirtualProtect(tMid, 6, oldProt1, &dummy);
        VirtualFree(mem, 0, MEM_RELEASE);
        return;
    }

    uint8_t patchMid[6] = { 0xE9, 0, 0, 0, 0, 0x90 };
    int32_t relMid = static_cast<int32_t>(reinterpret_cast<uintptr_t>(stubMid) -
                                          (reinterpret_cast<uintptr_t>(tMid) + 5));
    memcpy(patchMid + 1, &relMid, 4);
    memcpy(tMid, patchMid, 6);

    uint8_t patchEnd[6] = { 0xE9, 0, 0, 0, 0, 0x90 };
    int32_t relEnd = static_cast<int32_t>(reinterpret_cast<uintptr_t>(stubEnd) -
                                          (reinterpret_cast<uintptr_t>(tEnd) + 5));
    memcpy(patchEnd + 1, &relEnd, 4);
    memcpy(tEnd, patchEnd, 6);

    VirtualProtect(tMid, 6, oldProt1, &dummy);
    VirtualProtect(tEnd, 6, oldProt2, &dummy);
    FlushInstructionCache(GetCurrentProcess(), tMid, 6);
    FlushInstructionCache(GetCurrentProcess(), tEnd, 6);

    g_shakeStubMem        = mem;
    g_shakeHooksInstalled = true;
}

static void uninstall_shake_hooks(uintptr_t base)
{
    if (g_shakeHooksInstalled && base != 0)
    {
        uint8_t *tMid = reinterpret_cast<uint8_t *>(base + kRvaCamShakeMid);
        uint8_t *tEnd = reinterpret_cast<uint8_t *>(base + kRvaCamShakeEnd);
        DWORD oldProt = 0, dummy = 0;
        if (VirtualProtect(tMid, 6, PAGE_EXECUTE_READWRITE, &oldProt))
        {
            memcpy(tMid, g_origShakeMid, 6);
            VirtualProtect(tMid, 6, oldProt, &dummy);
            FlushInstructionCache(GetCurrentProcess(), tMid, 6);
        }
        if (VirtualProtect(tEnd, 6, PAGE_EXECUTE_READWRITE, &oldProt))
        {
            memcpy(tEnd, g_origShakeEnd, 6);
            VirtualProtect(tEnd, 6, oldProt, &dummy);
            FlushInstructionCache(GetCurrentProcess(), tEnd, 6);
        }
        g_shakeHooksInstalled = false;
        Sleep(20);
    }
    if (g_shakeStubMem)
    {
        VirtualFree(g_shakeStubMem, 0, MEM_RELEASE);
        g_shakeStubMem = nullptr;
    }
}

// ============================================================================
// Safe 9-Byte Trampoline Hook on GetWeaponFovValues (FC3_d3d11.dll + 0x0130F780)
// ============================================================================
static void install_fov_hook()
{
    if (g_hookAttempted) return;
    g_fc3Mod = GetModuleHandleA("FC3_d3d11.dll");
    if (!g_fc3Mod) return; // Wait until engine DLL loads
    g_hookAttempted = true;

    uintptr_t base   = reinterpret_cast<uintptr_t>(g_fc3Mod);
    uint8_t  *target = reinterpret_cast<uint8_t *>(base + kRvaGetWeaponFovValues);

    if (!is_readable(reinterpret_cast<uintptr_t>(target), 16))
        return;

    // Verify exact v1.06 prologue: 55 8B EC 8B 15 [addr32]
    if (target[0] != 0x55 || target[1] != 0x8B || target[2] != 0xEC ||
        target[3] != 0x8B || target[4] != 0x15)
    {
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Unsupported FC3_d3d11.dll version (v1.06 DX11 required).");
        return;
    }

    memcpy(g_origBytes, target, 9);

    uint8_t *mem = reinterpret_cast<uint8_t *>(
        VirtualAlloc(nullptr, 128, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!mem) return;

    // Layout inside mem (128 bytes):
    //   [0x00 .. 0x0D] : origTrampoline (9 original bytes + E9 rel32 -> target+9)
    //   [0x20 .. 0x48] : hookStub
    uint8_t *tramp = mem + 0x00;
    memcpy(tramp, g_origBytes, 9);
    tramp[9] = 0xE9;
    int32_t relBack = static_cast<int32_t>((reinterpret_cast<uintptr_t>(target) + 9) -
                                           (reinterpret_cast<uintptr_t>(tramp) + 14));
    memcpy(tramp + 10, &relBack, 4);

    uint8_t *stub = mem + 0x20;
    uint8_t *p = stub;
    // push eax
    *p++ = 0x50;
    // push [esp+16] (x3) -> outAdsNear, outAdsWorld, outHip
    for (int i = 0; i < 3; ++i)
    {
        *p++ = 0xFF; *p++ = 0x74; *p++ = 0x24; *p++ = 0x10;
    }
    // call origTrampoline
    *p++ = 0xE8;
    int32_t relTramp = static_cast<int32_t>(reinterpret_cast<uintptr_t>(tramp) -
                                            (reinterpret_cast<uintptr_t>(p) + 4));
    memcpy(p, &relTramp, 4); p += 4;
    // pop eax (weapon)
    *p++ = 0x58;
    // push edi (arg7)
    *p++ = 0x57;
    // push esi (arg6)
    *p++ = 0x56;
    // push [esp+8] (arg5 = retAddr)
    *p++ = 0xFF; *p++ = 0x74; *p++ = 0x24; *p++ = 0x08;
    // push [esp+24] (x3) -> arg4=outAdsNear, arg3=outAdsWorld, arg2=outHip
    for (int i = 0; i < 3; ++i)
    {
        *p++ = 0xFF; *p++ = 0x74; *p++ = 0x24; *p++ = 0x18;
    }
    // push eax (arg1 = weapon)
    *p++ = 0x50;
    // call post_get_weapon_fov (__stdcall, ret 0x1C)
    *p++ = 0xE8;
    int32_t relPost = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&post_get_weapon_fov) -
                                           (reinterpret_cast<uintptr_t>(p) + 4));
    memcpy(p, &relPost, 4); p += 4;
    // ret 0x0C
    *p++ = 0xC2; *p++ = 0x0C; *p++ = 0x00;

    FlushInstructionCache(GetCurrentProcess(), mem, 128);

    DWORD oldProt = 0;
    if (!VirtualProtect(target, 9, PAGE_EXECUTE_READWRITE, &oldProt))
    {
        VirtualFree(mem, 0, MEM_RELEASE);
        return;
    }

    uint8_t patch[9] = { 0xE9, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90 };
    int32_t relHook = static_cast<int32_t>(reinterpret_cast<uintptr_t>(stub) -
                                           (reinterpret_cast<uintptr_t>(target) + 5));
    memcpy(patch + 1, &relHook, 4);
    memcpy(target, patch, 9);

    DWORD dummy = 0;
    VirtualProtect(target, 9, oldProt, &dummy);
    FlushInstructionCache(GetCurrentProcess(), target, 9);

    g_stubMem       = mem;
    g_hookInstalled = true;
    install_shake_hooks(base);
}

static void uninstall_fov_hook()
{
    set_near_preview_override(0.0f);

    if (g_fc3Mod)
    {
        uintptr_t base = reinterpret_cast<uintptr_t>(g_fc3Mod);
        // Restore native World FOVScaleFactor if modified
        if (g_wroteWorldFov && g_origWorldScaleSaved && is_readable(base + kRvaVideoSettingsPtr, 4))
        {
            uintptr_t pSettings = *reinterpret_cast<const uintptr_t *>(base + kRvaVideoSettingsPtr);
            if (pSettings != 0 && is_writable(pSettings + kOffFovScaleFactor, 4))
                *reinterpret_cast<float *>(pSettings + kOffFovScaleFactor) = g_origWorldScale;
            g_wroteWorldFov = false;
        }
        // Restore all cached weapon properties (FOV + Recoil/Shake)
        if (g_lockInit)
        {
            FovConfig vanillaCfg;
            vanillaCfg.shakeControlEnabled = false;
            EnterCriticalSection(&g_lock);
            for (int i = 0; i < g_cacheCount; ++i)
            {
                uintptr_t p = g_cache[i].props;
                if (is_writable(p, 0x800))
                {
                    *reinterpret_cast<float *>(p + kOffPropNearFovDeg)    = g_cache[i].origNearFov;
                    *reinterpret_cast<float *>(p + kOffPropDrivingFovDeg) = g_cache[i].origDrivingFov;
                    apply_weapon_recoil_to_props(g_cache[i], vanillaCfg);
                }
            }
            LeaveCriticalSection(&g_lock);
        }
        uninstall_shake_hooks(base);
        // Restore original 9 bytes at GetWeaponFovValues
        if (g_hookInstalled)
        {
            uint8_t *target = reinterpret_cast<uint8_t *>(base + kRvaGetWeaponFovValues);
            DWORD oldProt = 0;
            if (VirtualProtect(target, 9, PAGE_EXECUTE_READWRITE, &oldProt))
            {
                memcpy(target, g_origBytes, 9);
                DWORD dummy = 0;
                VirtualProtect(target, 9, oldProt, &dummy);
                FlushInstructionCache(GetCurrentProcess(), target, 9);
            }
            g_hookInstalled = false;
            Sleep(20);
        }
    }

    if (g_stubMem)
    {
        VirtualFree(g_stubMem, 0, MEM_RELEASE);
        g_stubMem = nullptr;
    }
}

// ============================================================================
// INI Serialization (bin\WeaponFovMod.ini + bin\WeaponFovPresets.ini)
// ============================================================================
static void init_paths(HMODULE hMod)
{
    char modPath[MAX_PATH] = {};
    GetModuleFileNameA(hMod, modPath, MAX_PATH);
    char *slash = strrchr(modPath, '\\');
    if (!slash) slash = strrchr(modPath, '/');
    if (slash) *(slash + 1) = '\0';
    else modPath[0] = '\0';
    snprintf(g_iniPath,     sizeof(g_iniPath),     "%sWeaponFovMod.ini",     modPath);
    snprintf(g_presetsPath, sizeof(g_presetsPath), "%sWeaponFovPresets.ini", modPath);
}

static float read_ini_flt(const char *path, const char *sec, const char *key, float defVal)
{
    char buf[64] = {};
    if (GetPrivateProfileStringA(sec, key, "", buf, sizeof(buf), path) > 0)
    {
        char *end = nullptr;
        float v = strtof(buf, &end);
        if (end && end != buf && std::isfinite(v))
            return v;
    }
    return defVal;
}

static void read_fov_section(const char *path, const char *sec, FovConfig &c)
{
    c.hipFovEnabled       = GetPrivateProfileIntA(sec, "HipFovEnabled",       c.hipFovEnabled ? 1 : 0, path) != 0;
    c.hipWeaponFov        = clamp_flt(read_ini_flt(path, sec, "HipWeaponFov", c.hipWeaponFov), 55.0f, 120.0f);
    c.adsFovEnabled       = GetPrivateProfileIntA(sec, "AdsFovEnabled",       c.adsFovEnabled ? 1 : 0, path) != 0;
    c.adsMode             = std::max(0, std::min(1, static_cast<int>(GetPrivateProfileIntA(sec, "AdsMode", c.adsMode, path))));
    c.adsFovOffset        = clamp_flt(read_ini_flt(path, sec, "AdsFovOffset", c.adsFovOffset), -20.0f, 45.0f);
    c.adsFixedFov         = clamp_flt(read_ini_flt(path, sec, "AdsFixedFov",  c.adsFixedFov),  25.0f, 110.0f);
    c.skipSniperScopes    = GetPrivateProfileIntA(sec, "SkipSniperScopes",    c.skipSniperScopes ? 1 : 0, path) != 0;
    c.worldFovEnabled     = GetPrivateProfileIntA(sec, "WorldFovEnabled",     c.worldFovEnabled ? 1 : 0, path) != 0;
    c.worldFov            = clamp_flt(read_ini_flt(path, sec, "WorldFov",     c.worldFov), 55.0f, 130.0f);
    c.shakeControlEnabled = GetPrivateProfileIntA(sec, "ShakeControlEnabled", c.shakeControlEnabled ? 1 : 0, path) != 0;
    c.worldShakeScale     = clamp_flt(read_ini_flt(path, sec, "WorldShakeScale",     c.worldShakeScale),     0.0f, 1.5f);
    c.weaponCamShakeScale = clamp_flt(read_ini_flt(path, sec, "WeaponCamShakeScale", c.weaponCamShakeScale), 0.0f, 1.5f);
    c.firingVisualScale   = clamp_flt(read_ini_flt(path, sec, "FiringVisualScale",   c.firingVisualScale),   0.0f, 1.5f);
    c.firingRecoilScale   = clamp_flt(read_ini_flt(path, sec, "FiringRecoilScale",   c.firingRecoilScale),   0.0f, 1.5f);
}

static std::string serialize_fov_body(const FovConfig &c)
{
    char buf[768];
    snprintf(buf, sizeof(buf),
        "HipFovEnabled=%d\r\n"
        "HipWeaponFov=%.1f\r\n"
        "AdsFovEnabled=%d\r\n"
        "AdsMode=%d\r\n"
        "AdsFovOffset=%.1f\r\n"
        "AdsFixedFov=%.1f\r\n"
        "SkipSniperScopes=%d\r\n"
        "WorldFovEnabled=%d\r\n"
        "WorldFov=%.1f\r\n"
        "ShakeControlEnabled=%d\r\n"
        "WorldShakeScale=%.2f\r\n"
        "WeaponCamShakeScale=%.2f\r\n"
        "FiringVisualScale=%.2f\r\n"
        "FiringRecoilScale=%.2f\r\n",
        c.hipFovEnabled ? 1 : 0, c.hipWeaponFov,
        c.adsFovEnabled ? 1 : 0, c.adsMode, c.adsFovOffset, c.adsFixedFov,
        c.skipSniperScopes ? 1 : 0,
        c.worldFovEnabled ? 1 : 0, c.worldFov,
        c.shakeControlEnabled ? 1 : 0,
        c.worldShakeScale, c.weaponCamShakeScale,
        c.firingVisualScale, c.firingRecoilScale);
    return std::string(buf);
}

static void save_config_to_ini(const char *msg = nullptr)
{
    FILE *f = fopen(g_iniPath, "wb");
    if (!f) return;
    std::string hdr =
        "; Far Cry 3 - Weapon FOV & Camera Shake Control (v1.3)\r\n"
        "; Auto-saved by FC3_WeatherMod_FOV.addon\r\n"
        "[WeaponFOV]\r\n";
    std::string body = serialize_fov_body(g_cfg);
    fwrite(hdr.data(), 1, hdr.size(), f);
    fwrite(body.data(), 1, body.size(), f);
    fclose(f);
    if (msg) snprintf(g_statusMsg, sizeof(g_statusMsg), "%s", msg);
}

static void sync_preset_dropdown()
{
    for (int i = 0; i < kNumBuiltinPresets; ++i)
    {
        const auto &p = kBuiltinPresets[i];
        if (g_cfg.hipFovEnabled == p.hipOn &&
            (!p.hipOn || std::fabs(g_cfg.hipWeaponFov - p.hipFov) < 0.25f) &&
            g_cfg.adsFovEnabled == p.adsOn &&
            (!p.adsOn || (g_cfg.adsMode == p.adsMode &&
                          std::fabs(g_cfg.adsFovOffset - p.adsOff) < 0.25f &&
                          std::fabs(g_cfg.adsFixedFov - p.adsFix) < 0.25f)))
        {
            g_selectedPreset = i;
            return;
        }
    }
    for (size_t i = 0; i < g_customPresets.size(); ++i)
    {
        const auto &c = g_customPresets[i].cfg;
        if (g_cfg.hipFovEnabled == c.hipFovEnabled &&
            std::fabs(g_cfg.hipWeaponFov - c.hipWeaponFov) < 0.25f &&
            g_cfg.adsFovEnabled == c.adsFovEnabled &&
            g_cfg.adsMode == c.adsMode &&
            std::fabs(g_cfg.adsFovOffset - c.adsFovOffset) < 0.25f &&
            std::fabs(g_cfg.adsFixedFov - c.adsFixedFov) < 0.25f)
        {
            g_selectedPreset = kNumBuiltinPresets + static_cast<int>(i);
            return;
        }
    }
    g_selectedPreset = -1;
}

static void save_custom_presets_to_ini()
{
    FILE *f = fopen(g_presetsPath, "wb");
    if (!f) return;
    const char *hdr =
        "; Far Cry 3 - Custom Weapon FOV Presets (v1.0)\r\n"
        "; Managed automatically by FC3_WeatherMod_FOV.addon\r\n\r\n";
    fwrite(hdr, 1, strlen(hdr), f);
    for (const auto &p : g_customPresets)
    {
        std::string sec = "[" + p.name + "]\r\n" + serialize_fov_body(p.cfg) + "\r\n";
        fwrite(sec.data(), 1, sec.size(), f);
    }
    fclose(f);
}

static void load_custom_presets()
{
    g_customPresets.clear();
    if (GetFileAttributesA(g_presetsPath) == INVALID_FILE_ATTRIBUTES)
    {
        sync_preset_dropdown();
        return;
    }
    char names[4096] = {};
    DWORD n = GetPrivateProfileSectionNamesA(names, sizeof(names), g_presetsPath);
    for (const char *p = names; p < names + n && *p; p += strlen(p) + 1)
    {
        CustomPreset cp;
        cp.name = p;
        read_fov_section(g_presetsPath, p, cp.cfg);
        g_customPresets.push_back(cp);
    }
    sync_preset_dropdown();
}

static void save_current_as_preset(const char *rawName)
{
    std::string nm;
    for (const char *p = rawName; *p; ++p)
    {
        char ch = *p;
        if (ch == '[' || ch == ']' || ch == '\r' || ch == '\n') continue;
        nm.push_back(ch);
    }
    while (!nm.empty() && nm.front() == ' ') nm.erase(nm.begin());
    while (!nm.empty() && nm.back() == ' ')  nm.pop_back();
    if (nm.empty())
    {
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Enter a preset name first.");
        return;
    }
    for (size_t i = 0; i < g_customPresets.size(); ++i)
    {
        if (_stricmp(g_customPresets[i].name.c_str(), nm.c_str()) == 0)
        {
            g_customPresets[i].cfg = g_cfg;
            save_custom_presets_to_ini();
            g_selectedPreset = kNumBuiltinPresets + static_cast<int>(i);
            g_newPresetBuf[0] = '\0';
            snprintf(g_statusMsg, sizeof(g_statusMsg), "Updated preset: %s", nm.c_str());
            return;
        }
    }
    CustomPreset cp;
    cp.name = nm;
    cp.cfg  = g_cfg;
    g_customPresets.push_back(cp);
    save_custom_presets_to_ini();
    g_selectedPreset = kNumBuiltinPresets + static_cast<int>(g_customPresets.size()) - 1;
    g_newPresetBuf[0] = '\0';
    snprintf(g_statusMsg, sizeof(g_statusMsg), "Saved preset: %s", nm.c_str());
}

static void load_config_from_ini()
{
    if (GetFileAttributesA(g_iniPath) != INVALID_FILE_ATTRIBUTES)
    {
        read_fov_section(g_iniPath, "WeaponFOV", g_cfg);
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Loaded bin\\WeaponFovMod.ini");
    }
    else
    {
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Using installed default FOV.");
    }
    publish_runtime_config();
    g_dirtyApply = true;
}

// ============================================================================
// ReShade Per-Frame Callback
// ============================================================================
static void on_present(reshade::api::command_queue *, reshade::api::swapchain *,
                       const reshade::api::rect *, const reshade::api::rect *,
                       uint32_t, const reshade::api::rect *)
{
    if (!g_hookAttempted)
        install_fov_hook();

    if (g_dirtyApply && g_fc3Mod)
        apply_live_fov_now();
}

// ============================================================================
// Clean Unified ImGui Panel (Zero struct-returning ImGui calls!)
// ============================================================================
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

static void draw_panel_contents()
{
    const ImVec4 colTeal  (0.18f, 0.83f, 0.75f, 1.0f);
    const ImVec4 colGreen (0.29f, 0.87f, 0.50f, 1.0f);
    const ImVec4 colAmber (0.96f, 0.62f, 0.05f, 1.0f);
    const ImVec4 colMuted (0.62f, 0.68f, 0.76f, 1.0f);

    const float fs      = ImGui::GetFontSize();
    const float uiScale = std::max(1.0f, fs / 13.0f);
    const float winW    = ImGui::GetWindowWidth();
    const float availW  = (winW > 120.0f) ? std::max(280.0f, winW - fs * 2.4f) : (520.0f * uiScale);
    const float sliderW = std::min(240.0f * uiScale, availW * 0.48f);
    const float presetW = std::min(320.0f * uiScale, availW * 0.65f);

    bool dirty = false;
    bool draggingHipSlider = false;

    // ------------------------------------------------------------------------
    // COMPACT UNIFIED STATUS BAR
    // ------------------------------------------------------------------------
    ImGui::TextColored(colMuted, "Status:");
    ImGui::SameLine();
    if (!g_fc3Mod)
        ImGui::TextColored(colAmber, "Waiting for FC3_d3d11.dll (DX11 v1.06)");
    else if (!g_hookInstalled)
        ImGui::TextColored(colAmber, "Hook Inactive");
    else if (!g_seenWeapon.load(std::memory_order_relaxed))
        ImGui::TextColored(colGreen, "Ready (Equip or Aim a Weapon)");
    else
    {
        ImGui::TextColored(colGreen, "Live");
        ImGui::SameLine();
        ImGui::TextColored(colMuted, "| Hip:");
        ImGui::SameLine();
        ImGui::TextColored(colTeal, "%.0f deg", g_liveAppliedHip.load(std::memory_order_relaxed));
        ImGui::SameLine();
        ImGui::TextColored(colMuted, "| ADS:");
        ImGui::SameLine();
        bool sc = g_liveIsScope.load(std::memory_order_relaxed);
        if (sc && g_cfg.skipSniperScopes)
            ImGui::TextColored(colMuted, "%.1f deg (Scope)", g_liveOrigAds.load(std::memory_order_relaxed));
        else
            ImGui::TextColored(colTeal, "%.0f deg", g_liveAppliedAds.load(std::memory_order_relaxed));
    }
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(colMuted, "Tip: Ctrl+Click any slider to type an exact value.");
    ImGui::PopTextWrapPos();
    ImGui::Separator();

    // ------------------------------------------------------------------------
    // WEAPON FOV (HIPFIRE & ADS)
    // ------------------------------------------------------------------------
    if (ImGui::CollapsingHeader("Weapon FOV (Hipfire & ADS)", ImGuiTreeNodeFlags_DefaultOpen))
    {
        const char *preview = "Custom";
        if (g_selectedPreset >= 0 && g_selectedPreset < kNumBuiltinPresets)
            preview = kBuiltinPresets[g_selectedPreset].name;
        else if (g_selectedPreset >= kNumBuiltinPresets &&
                 g_selectedPreset < kNumBuiltinPresets + static_cast<int>(g_customPresets.size()))
            preview = g_customPresets[g_selectedPreset - kNumBuiltinPresets].name.c_str();

        ImGui::SetNextItemWidth(presetW);
        if (ImGui::BeginCombo("FOV Preset", preview))
        {
            for (int i = 0; i < kNumBuiltinPresets; ++i)
            {
                bool sel = (g_selectedPreset == i);
                if (ImGui::Selectable(kBuiltinPresets[i].name, sel))
                {
                    const auto &p = kBuiltinPresets[i];
                    g_cfg.hipFovEnabled    = p.hipOn;
                    g_cfg.hipWeaponFov     = p.hipFov;
                    g_cfg.adsFovEnabled    = p.adsOn;
                    g_cfg.adsMode          = p.adsMode;
                    g_cfg.adsFovOffset     = p.adsOff;
                    g_cfg.adsFixedFov      = p.adsFix;
                    g_cfg.skipSniperScopes = p.skipScopes;
                    g_selectedPreset = i;
                    dirty = true;
                    snprintf(g_statusMsg, sizeof(g_statusMsg), "Preset: %s", p.name);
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
                    std::string lbl = "[Custom] " + g_customPresets[i].name;
                    if (ImGui::Selectable(lbl.c_str(), sel))
                    {
                        g_cfg = g_customPresets[i].cfg;
                        g_selectedPreset = idx;
                        dirty = true;
                        snprintf(g_statusMsg, sizeof(g_statusMsg), "Loaded: %s", g_customPresets[i].name.c_str());
                    }
                    if (sel) ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }
        item_tip("Select a built-in or custom preset.");

        if (g_selectedPreset >= kNumBuiltinPresets &&
            g_selectedPreset < kNumBuiltinPresets + static_cast<int>(g_customPresets.size()))
        {
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.68f, 0.22f, 0.20f, 1.0f));
            if (ImGui::Button("Delete"))
            {
                int ci = g_selectedPreset - kNumBuiltinPresets;
                std::string delName = g_customPresets[ci].name;
                g_customPresets.erase(g_customPresets.begin() + ci);
                save_custom_presets_to_ini();
                sync_preset_dropdown();
                snprintf(g_statusMsg, sizeof(g_statusMsg), "Deleted preset: %s", delName.c_str());
            }
            ImGui::PopStyleColor();
            item_tip("Delete selected custom preset.");
        }

        ImGui::Spacing();
        if (ImGui::Checkbox("Custom Hipfire & Driving Weapon FOV", &g_cfg.hipFovEnabled))
            dirty = true;
        item_tip("Overrides first-person weapon model FOV in hipfire and vehicles. In vanilla Far Cry 3, the weapon model stays zoomed in near ~60 deg even when you raise World FOV.");

        if (g_cfg.hipFovEnabled)
        {
            ImGui::SetNextItemWidth(sliderW);
            if (ImGui::SliderFloat("Hipfire Weapon FOV", &g_cfg.hipWeaponFov, 55.0f, 120.0f, "%.0f deg"))
                dirty = true;
            if (ImGui::IsItemActive())
                draggingHipSlider = true;
            item_tip("Weapon model FOV in degrees (55 - 120 deg; Vanilla ~60 deg).");
        }

        ImGui::Spacing();
        if (ImGui::Checkbox("Custom ADS Weapon FOV (Aim Down Sights)", &g_cfg.adsFovEnabled))
            dirty = true;
        item_tip("Overrides weapon model FOV while aiming down sights without altering actual optic zoom. Vanilla Far Cry 3 pulls the gun model close to the camera during ADS.");

        if (g_cfg.adsFovEnabled)
        {
            static const char *kAdsModes[] = {
                "Offset from Gun Default (Recommended)",
                "Fixed ADS Weapon FOV (Non-Scope)"
            };
            ImGui::SetNextItemWidth(std::min(325.0f * uiScale, availW * 0.72f));
            if (ImGui::Combo("ADS Mode", &g_cfg.adsMode, kAdsModes, 2))
                dirty = true;
            item_tip("Offset: adds degrees to each weapon's default ADS FOV.\nFixed: sets one ADS model FOV across non-scope sights.");

            if (g_cfg.adsMode == 0)
            {
                ImGui::SetNextItemWidth(sliderW);
                if (ImGui::SliderFloat("ADS Weapon FOV Offset", &g_cfg.adsFovOffset, -20.0f, 45.0f, "%+.0f deg"))
                    dirty = true;
                item_tip("Degree offset relative to weapon default (-20 to +45). Applies on next ADS.");
            }
            else
            {
                ImGui::SetNextItemWidth(sliderW);
                if (ImGui::SliderFloat("Fixed ADS Weapon FOV", &g_cfg.adsFixedFov, 25.0f, 110.0f, "%.0f deg"))
                    dirty = true;
                item_tip("Fixed weapon model FOV while aiming (25-110 deg).");
            }

            if (ImGui::Checkbox("Skip High-Zoom Sniper Scopes", &g_cfg.skipSniperScopes))
                dirty = true;
            item_tip("Leaves high-zoom sniper scopes at their vanilla FOV so scope reticles and magnification stay accurate.");
        }

        ImGui::Spacing();
        ImGui::SetNextItemWidth(sliderW);
        bool enterPreset = ImGui::InputTextWithHint("##new_fov_preset", "Save custom FOV as...", g_newPresetBuf, sizeof(g_newPresetBuf), ImGuiInputTextFlags_EnterReturnsTrue);
        item_tip("Name for custom preset.");
        ImGui::SameLine();
        if (ImGui::Button("Save Preset") || enterPreset)
            save_current_as_preset(g_newPresetBuf);
        item_tip("Save to bin\\WeaponFovPresets.ini.");
    }

    // ------------------------------------------------------------------------
    // WORLD CAMERA FOV (Native In-Game FOVScaleFactor)
    // ------------------------------------------------------------------------
    ImGui::Spacing();
    if (ImGui::CollapsingHeader("World Camera FOV (Native Game FOV)", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (ImGui::Checkbox("Live World Camera FOV (55 - 130 deg)", &g_cfg.worldFovEnabled))
            dirty = true;
        item_tip("Overrides horizontal camera FOV live in-game up to 130 deg. Vanilla Far Cry 3 defaults to 73 deg and caps the in-game Options menu slider at 110 deg.");
        if (g_cfg.worldFovEnabled)
        {
            ImGui::SetNextItemWidth(sliderW);
            if (ImGui::SliderFloat("World Camera FOV", &g_cfg.worldFov, 55.0f, 130.0f, "%.0f deg"))
                dirty = true;
            item_tip("Horizontal camera FOV in degrees (Vanilla = 73 deg, In-Game Menu Max = 110 deg).");
        }
    }

    // ------------------------------------------------------------------------
    // CAMERA SHAKE & WEAPON FIRING SHAKE (Live Hooks + Weapon Properties)
    // ------------------------------------------------------------------------
    ImGui::Spacing();
    if (ImGui::CollapsingHeader("Camera Shake & Weapon Firing Shake", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (ImGui::Checkbox("Enable Camera & Firing Shake Control", &g_cfg.shakeControlEnabled))
            dirty = true;
        item_tip("Scales live camera shake, movement tremor, sway jolt, and weapon firing recoil/shake (all fixed at 100% in vanilla Far Cry 3).\nChanges apply immediately without restarting.");

        ImGui::TextColored(colMuted, "Shake Hook:");
        ImGui::SameLine();
        ImGui::TextColored(g_shakeHooksInstalled ? colGreen : colAmber,
                           g_shakeHooksInstalled ? "Active" : "Inactive");
        if (availW >= 480.0f * uiScale) ImGui::SameLine();
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(colMuted, "%sLive Shake: World %.2f deg | Weapon/Sway %.2f deg",
                           (availW >= 480.0f * uiScale) ? "| " : "",
                           g_liveWorldShakeDeg.load(std::memory_order_relaxed),
                           g_liveWeaponShakeDeg.load(std::memory_order_relaxed));
        ImGui::PopTextWrapPos();

        if (ImGui::Button("Zero Shake (0%)"))
        {
            g_cfg.shakeControlEnabled = true;
            g_cfg.worldShakeScale     = 0.0f;
            g_cfg.weaponCamShakeScale = 0.0f;
            g_cfg.firingVisualScale   = 0.0f;
            dirty = true;
            snprintf(g_statusMsg, sizeof(g_statusMsg), "Camera & Visual Firing Shake set to 0%%");
        }
        item_tip("Sets Camera Shake, Weapon Camera Sway/Jolt, and Visual Firing Shake to 0%% (keeps Firing Recoil Climb unchanged).");
        ImGui::SameLine();
        if (ImGui::Button("Subtle (30%)"))
        {
            g_cfg.shakeControlEnabled = true;
            g_cfg.worldShakeScale     = 0.30f;
            g_cfg.weaponCamShakeScale = 0.30f;
            g_cfg.firingVisualScale   = 0.30f;
            dirty = true;
            snprintf(g_statusMsg, sizeof(g_statusMsg), "Camera & Visual Firing Shake set to 30%%");
        }
        item_tip("Reduces camera shake and firing visual shake to 30%%.");
        ImGui::SameLine();
        if (ImGui::Button("Vanilla (100%)"))
        {
            g_cfg.worldShakeScale     = 1.0f;
            g_cfg.weaponCamShakeScale = 1.0f;
            g_cfg.firingVisualScale   = 1.0f;
            g_cfg.firingRecoilScale   = 1.0f;
            dirty = true;
            snprintf(g_statusMsg, sizeof(g_statusMsg), "Shake sliders restored to 100%%");
        }
        item_tip("Restores all four shake and recoil sliders to 100%%.");

        float worldPct = g_cfg.worldShakeScale * 100.0f;
        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("World Camera Shake", &worldPct, 0.0f, 150.0f, "%.0f%%"))
        {
            g_cfg.worldShakeScale     = clamp_flt(worldPct * 0.01f, 0.0f, 1.5f);
            g_cfg.shakeControlEnabled = true;
            dirty = true;
        }
        item_tip("Scales world camera shake (explosions, hits, sprint shake, vehicle bumps, movement bob, shooting rumble shake).");

        float wepCamPct = g_cfg.weaponCamShakeScale * 100.0f;
        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("Weapon Camera Sway", &wepCamPct, 0.0f, 150.0f, "%.0f%%"))
        {
            g_cfg.weaponCamShakeScale = clamp_flt(wepCamPct * 0.01f, 0.0f, 1.5f);
            g_cfg.shakeControlEnabled = true;
            dirty = true;
        }
        item_tip("Scales Jason's first-person weapon camera sway, ADS jolt, roll, and hit-reaction punch.");

        float fireVisPct = g_cfg.firingVisualScale * 100.0f;
        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("Firing Visual Shake", &fireVisPct, 0.0f, 150.0f, "%.0f%%"))
        {
            g_cfg.firingVisualScale   = clamp_flt(fireVisPct * 0.01f, 0.0f, 1.5f);
            g_cfg.shakeControlEnabled = true;
            dirty = true;
        }
        item_tip("Scales per-shot roll shake, scope/weapon kickback into screen, yaw/pitch offset blend, and firing rumble.");

        float fireRecPct = g_cfg.firingRecoilScale * 100.0f;
        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("Firing Recoil Climb", &fireRecPct, 0.0f, 150.0f, "%.0f%%"))
        {
            g_cfg.firingRecoilScale   = clamp_flt(fireRecPct * 0.01f, 0.0f, 1.5f);
            g_cfg.shakeControlEnabled = true;
            dirty = true;
        }
        item_tip("Scales actual per-shot camera climb (vertical and horizontal recoil per shot). Set lower if zoom optics jump too much when firing.");
    }

    // Live slider preview while dragging Hipfire slider (even before first weapon switch!)
    if (draggingHipSlider && g_cfg.hipFovEnabled && !g_liveInAds.load(std::memory_order_relaxed))
        set_near_preview_override(g_cfg.hipWeaponFov);
    else if (g_previewNearActive)
        set_near_preview_override(0.0f);

    if (dirty)
    {
        sync_preset_dropdown();
        publish_runtime_config();
        g_dirtyApply = true;
        if (g_autoApply)
            save_config_to_ini();
    }

    // ------------------------------------------------------------------------
    // FOOTER (Unified across all FC3 Weather Mod add-ons)
    // ------------------------------------------------------------------------
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.08f, 0.58f, 0.52f, 1.0f));
    if (ImGui::Button("Save"))
    {
        publish_runtime_config();
        g_dirtyApply = true;
        save_config_to_ini("Saved to bin\\WeaponFovMod.ini");
    }
    ImGui::PopStyleColor();
    item_tip("Save to bin\\WeaponFovMod.ini.");
    ImGui::SameLine();
    if (ImGui::Button("Reset Default"))
    {
        g_cfg = FovConfig{};
        g_selectedPreset = 0;
        publish_runtime_config();
        g_dirtyApply = true;
        save_config_to_ini("Reset to installed defaults");
    }
    item_tip("Disable all overrides and restore defaults.");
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
BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID)
{
    switch (fdwReason)
    {
    case DLL_PROCESS_ATTACH:
        DisableThreadLibraryCalls(hinstDLL);
        if (!reshade::register_addon(hinstDLL))
            return FALSE;
        InitializeCriticalSection(&g_lock);
        g_lockInit = true;
        init_paths(hinstDLL);
        load_config_from_ini();
        load_custom_presets();
        g_initialized = true;
        register_present_event(true);
        reshade::register_overlay(nullptr, on_draw_settings);
        break;

    case DLL_PROCESS_DETACH:
        if (g_initialized)
        {
            reshade::unregister_overlay(nullptr, on_draw_settings);
            register_present_event(false);
            uninstall_fov_hook();
            reshade::unregister_addon(hinstDLL);
            if (g_lockInit)
            {
                DeleteCriticalSection(&g_lock);
                g_lockInit = false;
            }
            g_initialized = false;
        }
        break;
    }
    return TRUE;
}
