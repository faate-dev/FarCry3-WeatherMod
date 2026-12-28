// ============================================================================
// Far Cry 3 - Mouse Sensitivity & Raw Input Control (ReShade Add-on v1.1)
// Target: FC3_d3d11.dll (DX11 v1.06), ReShade 5.9+.
// Hooks: CFCXMouseFilter::ScaleMagnitude (+0x01A319FC, +0x01A31A66), CActionMapCurveFilter::Filter (+0x01A04C09, CActionMapMouseFilter only).
// Config: bin\MouseMod.ini, bin\MousePresets.ini.
// ============================================================================

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#define ImTextureID ImU64
#include <imgui.h>
#include <reshade.hpp>

#include <atomic>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

extern "C" {
__declspec(dllexport) const char *NAME = "FC3 Weather Mod: Mouse & Raw Input";
__declspec(dllexport) const char *DESCRIPTION =
    "Independent Mouse Sensitivity, Raw Input, ADS & Axis Scaling, and cm/360 calculator for Far Cry 3.";
}

// ============================================================================
// Verified FC3_d3d11.dll (v1.06, ImageBase 0x10000000) RVAs & Struct Offsets
// ============================================================================
static constexpr uintptr_t kRvaScaleMagPathA      = 0x01A319FC; // F3 0F 59 54 24 0C (6 bytes) - On-foot player mouse filter
static constexpr uintptr_t kRvaScaleMagPathB      = 0x01A31A66; // F3 0F 59 54 24 10 (6 bytes) - Vehicle/turret/free-cam mouse filter
static constexpr uintptr_t kRvaMouseFilterAxis    = 0x01A04C09; // F3 0F 59 46 10    (5 bytes) - CActionMapCurveFilter::Filter axis scaling
static constexpr uintptr_t kRvaMouseFilterVtbl    = 0x01FFEBD4; // CActionMapMouseFilter vtable (excludes base CActionMapCurveFilter such as pad:zoom)

// ProfileSpecificGameProfile struct offsets (verified in FC3_d3d11.dll v1.06)
static constexpr uintptr_t kOffProfSensX          = 0x0038;     // float Sensitivity_x
static constexpr uintptr_t kOffProfSensY          = 0x003C;     // float Sensitivity_y
static constexpr uintptr_t kOffProfSens           = 0x0040;     // float Sensitivity (shared in-game slider)
static constexpr uintptr_t kOffProfInvertX        = 0x0044;     // uint32_t Invert_x
static constexpr uintptr_t kOffProfInvertY        = 0x0048;     // uint32_t Invert_y
static constexpr uintptr_t kOffProfSmooth         = 0x0050;     // float Smoothness
static constexpr uintptr_t kOffProfSmoothAds      = 0x0054;     // float Smoothness_Ironsight
static constexpr uintptr_t kOffProfUseSmooth      = 0x00A0;     // uint32_t UseMouseSmooth

// Engine math constants (verified in CMouseDevice + CPlayerLookController + YawIntegration)
// 1 raw mouse count -> 0.001 / dt (CMouseDevice) -> * dt * 180.0 deg (YawIntegration) = 0.18 deg/count at 1.0x
static constexpr float     kFc3BaseDegPerCount    = 0.18f;
static constexpr float     kFc3BaseFovDeg         = 75.0f;
static constexpr float     kPi                    = 3.14159265358979323846f;
static constexpr float     kDegToRad              = kPi / 180.0f;

// ============================================================================
// Configuration & Presets
// ============================================================================
struct MouseConfig
{
    bool  customSensEnabled  = false; // OFF by default until toggled ON or slider/preset adjusted
    float mouseSens          = 0.120f;// Effective sensitivity (decoupled from in-game slider)
    float adsSensMult        = 1.00f; // 0.10 - 2.00x multiplier while aiming down sights
    float yAxisRatio         = 1.00f; // 0.25 - 2.00x vertical relative to horizontal
    bool  invertMouseX       = false; // Mouse-only invert horizontal
    bool  invertMouseY       = false; // Mouse-only invert vertical

    bool  forceRawInput      = true;  // Forces UseMouseSmooth=0, Smoothness=0, maxOutput=999
    bool  disableFovScaling  = true;  // Cancels FC3's (FOV / 75) hipfire sensitivity scaling

    // Advanced / Aimer Reference settings (collapsed by default)
    int   adsMode            = 0;     // 0 = Native FC3 Scaled, 1 = Uniform Focal-Length (0% MD), 2 = 1:1 cm/360
    int   mouseDpi           = 1600;  // Reference DPI for cm/360 calculator only (does not alter raw input)
};

struct BuiltinPreset
{
    const char *name;
    bool  customSensEnabled;
    float mouseSens;
    float adsSensMult;
    float yAxisRatio;
    bool  forceRawInput;
    bool  disableFovScaling;
    int   adsMode;
};

static const BuiltinPreset kBuiltinPresets[] = {
    { "Vanilla FC3 (Game Sensitivity)", false, 1.000f, 1.00f, 1.00f, true, false, 0 },
};
static constexpr int kNumBuiltinPresets = static_cast<int>(sizeof(kBuiltinPresets) / sizeof(kBuiltinPresets[0]));

struct CustomPreset
{
    std::string name;
    MouseConfig cfg;
};

// ============================================================================
// Runtime State & Snapshots (Lock-Free Double-Buffered Config + Atomics)
// ============================================================================
static MouseConfig      g_cfg;
static MouseConfig      g_rtBuf[2];
static std::atomic<int> g_rtIdx{0};

// Live snapshot populated inside CFCXMouseFilter::ScaleMagnitude (game thread)
static std::atomic<uintptr_t> g_snapProfile{0};
static std::atomic<float>     g_snapCurFovScale{1.20f};   // curFovDeg / 75.0 (default 90 deg)
static std::atomic<float>     g_snapHipFovScale{1.20f};   // last hipfire FOV / 75.0
static std::atomic<float>     g_snapHipWepScale{1.00f};   // [player+0x180+0xBC]
static std::atomic<float>     g_snapLerpedWepScale{1.00f};// lerp(hip, ads, adsBlend)
static std::atomic<float>     g_snapAdsBlend{0.00f};      // 0.0 = Hip, 1.0 = full ADS
static std::atomic<float>     g_snapPlayerLook{1.00f};    // [player+0x78]
static std::atomic<float>     g_snapGameProfSens{1.00f};  // Profile.Sensitivity (read-only display)
static std::atomic<float>     g_snapGameProfSensX{1.00f}; // Profile.Sensitivity_x
static std::atomic<bool>      g_seenMouseInput{false};

// Saved original profile smoothing values so toggling Force Raw Input OFF restores cleanly
static bool     g_origSmoothSaved   = false;
static uint32_t g_origUseSmooth     = 0;
static float    g_origSmooth        = 0.0f;
static float    g_origSmoothAds     = 0.2f;
static bool     g_wroteRawSmooth    = false;

// Hook bookkeeping
struct InlineHook
{
    uint8_t *target    = nullptr;
    uint8_t  orig[8]   = {};
    size_t   len       = 0;
    bool     installed = false;
};

static HMODULE    g_fc3Mod        = nullptr;
static bool       g_hookAttempted = false;
static bool       g_hooksActive   = false;
static void      *g_stubPage      = nullptr;
static InlineHook g_hookScaleA;
static InlineHook g_hookScaleB;
static InlineHook g_hookAxis;

static bool       g_initialized   = false;
static bool       g_autoApply     = true;
static char       g_iniPath[MAX_PATH]     = {};
static char       g_presetsPath[MAX_PATH] = {};
static char       g_statusMsg[160]        = "Loaded.";
static int        g_selectedPreset        = 0;
static char       g_newPresetBuf[48]      = {};
static float      g_targetCm360           = 35.0f;
static std::vector<CustomPreset> g_customPresets;

// ============================================================================
// Safe Memory & Math Helpers
// ============================================================================
static float clamp_flt(float v, float lo, float hi)
{
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static int clamp_int(int v, int lo, int hi)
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

static void publish_runtime_config()
{
    int next = 1 - g_rtIdx.load(std::memory_order_relaxed);
    g_rtBuf[next] = g_cfg;
    g_rtIdx.store(next, std::memory_order_release);
}

static void apply_raw_smoothing_to_profile(uintptr_t prof, bool forceRaw)
{
    if (!prof || !is_writable(prof, 0xB0))
        return;

    uint32_t *pUseSmooth = reinterpret_cast<uint32_t *>(prof + kOffProfUseSmooth);
    float    *pSmooth    = reinterpret_cast<float *>(prof + kOffProfSmooth);
    float    *pSmoothAds = reinterpret_cast<float *>(prof + kOffProfSmoothAds);

    if (forceRaw)
    {
        if (!g_origSmoothSaved)
        {
            g_origUseSmooth   = *pUseSmooth;
            g_origSmooth      = *pSmooth;
            g_origSmoothAds   = *pSmoothAds;
            g_origSmoothSaved = true;
        }
        if (*pUseSmooth != 0)   *pUseSmooth = 0;
        if (*pSmooth    != 0.0f) *pSmooth   = 0.0f;
        if (*pSmoothAds != 0.0f) *pSmoothAds = 0.0f;
        g_wroteRawSmooth = true;
    }
    else if (g_wroteRawSmooth && g_origSmoothSaved)
    {
        *pUseSmooth      = g_origUseSmooth;
        *pSmooth         = g_origSmooth;
        *pSmoothAds      = g_origSmoothAds;
        g_wroteRawSmooth = false;
    }
}

// ============================================================================
// Hook Callback Frames (Exact Layout Matching Emitted Machine-Code Stubs)
// ============================================================================
#pragma pack(push, 1)
struct ScaleMagFrame
{
    float    xmm[8][4];  // +0x00 .. +0x7F : saved xmm0..xmm7
    float    fovScale;   // +0x80 : orig [esp+0x10] = curFovDeg / 75.0f
    uint32_t regEbx;     // +0x84 : ProfileSpecificGameProfile*
    uint32_t regEdi;     // +0x88 : CPlayerEntity* (Path A only)
    uint32_t reserved;   // +0x8C
};

struct AxisHookFrame
{
    float    xmm[8][4];  // +0x00 .. +0x7F : saved xmm0..xmm7 (xmm0=vel, xmm1=maxOutput)
    uint32_t regEax;     // +0x80 : axis index (0 = Horizontal X, 1 = Vertical Y)
    uint32_t regEsi;     // +0x84 : CMouseFilter*
    uint32_t reserved1;  // +0x88
    uint32_t reserved2;  // +0x8C
};
#pragma pack(pop)

// Called at RVA 0x01A319FC (On-foot player path inside CFCXMouseFilter::ScaleMagnitude)
static void __cdecl on_scale_mag_player(ScaleMagFrame *f)
{
    if (!f) return;

    const MouseConfig &cfg = g_rtBuf[g_rtIdx.load(std::memory_order_acquire)];

    float fovScale  = f->fovScale;
    float hipWep    = f->xmm[0][0];
    float adsBlend  = f->xmm[1][0];
    float lerpedWep = f->xmm[2][0];

    if (!std::isfinite(fovScale) || fovScale < 0.05f || fovScale > 3.5f)
        fovScale = 1.0f;
    if (!std::isfinite(hipWep) || hipWep < 0.05f || hipWep > 5.0f)
        hipWep = 1.0f;
    if (!std::isfinite(lerpedWep) || lerpedWep < 0.05f || lerpedWep > 5.0f)
        lerpedWep = 1.0f;
    if (!std::isfinite(adsBlend))
        adsBlend = 0.0f;
    adsBlend = clamp_flt(adsBlend, 0.0f, 1.0f);

    g_snapCurFovScale.store(fovScale, std::memory_order_relaxed);
    if (adsBlend < 0.02f)
        g_snapHipFovScale.store(fovScale, std::memory_order_relaxed);
    g_snapHipWepScale.store(hipWep, std::memory_order_relaxed);
    g_snapLerpedWepScale.store(lerpedWep, std::memory_order_relaxed);
    g_snapAdsBlend.store(adsBlend, std::memory_order_relaxed);

    // Read live [player+0x78] turn-speed factor if readable
    float playerLook = 1.0f;
    uintptr_t ent = static_cast<uintptr_t>(f->regEdi);
    if (ent != 0 && is_readable(ent + 0x24, 4))
    {
        uintptr_t pawn = *reinterpret_cast<const uintptr_t *>(ent + 0x24);
        if (pawn != 0 && is_readable(pawn + 0x78, 4))
        {
            float v = *reinterpret_cast<const float *>(pawn + 0x78);
            if (std::isfinite(v) && v > 0.01f && v < 10.0f)
                playerLook = v;
        }
    }
    g_snapPlayerLook.store(playerLook, std::memory_order_relaxed);

    uintptr_t prof = static_cast<uintptr_t>(f->regEbx);
    if (prof != 0 && is_readable(prof, 0xB0))
    {
        g_snapProfile.store(prof, std::memory_order_release);
        float s  = *reinterpret_cast<const float *>(prof + kOffProfSens);
        float sx = *reinterpret_cast<const float *>(prof + kOffProfSensX);
        if (std::isfinite(s) && s > 0.0001f && s < 100.0f)
            g_snapGameProfSens.store(s, std::memory_order_relaxed);
        if (std::isfinite(sx) && sx > 0.0001f && sx < 100.0f)
            g_snapGameProfSensX.store(sx, std::memory_order_relaxed);
        apply_raw_smoothing_to_profile(prof, cfg.forceRawInput);
    }

    g_seenMouseInput.store(true, std::memory_order_release);
}

// Called at RVA 0x01A31A66 (Vehicle / Turret / Free-cam path inside CFCXMouseFilter::ScaleMagnitude)
static void __cdecl on_scale_mag_generic(ScaleMagFrame *f)
{
    if (!f) return;

    const MouseConfig &cfg = g_rtBuf[g_rtIdx.load(std::memory_order_acquire)];

    float fovScale = f->fovScale;
    if (!std::isfinite(fovScale) || fovScale < 0.05f || fovScale > 3.5f)
        fovScale = 1.0f;

    g_snapCurFovScale.store(fovScale, std::memory_order_relaxed);
    g_snapHipFovScale.store(fovScale, std::memory_order_relaxed);
    g_snapHipWepScale.store(1.0f, std::memory_order_relaxed);
    g_snapLerpedWepScale.store(1.0f, std::memory_order_relaxed);
    g_snapAdsBlend.store(0.0f, std::memory_order_relaxed);
    g_snapPlayerLook.store(1.0f, std::memory_order_relaxed);

    uintptr_t prof = static_cast<uintptr_t>(f->regEbx);
    if (prof != 0 && is_readable(prof, 0xB0))
    {
        g_snapProfile.store(prof, std::memory_order_release);
        float s  = *reinterpret_cast<const float *>(prof + kOffProfSens);
        float sx = *reinterpret_cast<const float *>(prof + kOffProfSensX);
        if (std::isfinite(s) && s > 0.0001f && s < 100.0f)
            g_snapGameProfSens.store(s, std::memory_order_relaxed);
        if (std::isfinite(sx) && sx > 0.0001f && sx < 100.0f)
            g_snapGameProfSensX.store(sx, std::memory_order_relaxed);
        apply_raw_smoothing_to_profile(prof, cfg.forceRawInput);
    }

    g_seenMouseInput.store(true, std::memory_order_release);
}

// Called at RVA 0x01A04C09 (CActionMapCurveFilter::Filter per-axis output, BEFORE maxOutput clamp)
static void __cdecl on_mouse_filter_axis(AxisHookFrame *f)
{
    if (!f) return;

    // Only affect CActionMapMouseFilter (<MouseFilter>), never base CActionMapCurveFilter
    // (<CurveFilter>, e.g. pad:zoom on the Photo Camera / Binoculars).
    uintptr_t filterObj = static_cast<uintptr_t>(f->regEsi);
    uintptr_t base      = reinterpret_cast<uintptr_t>(g_fc3Mod);
    if (filterObj == 0 || base == 0 || !is_readable(filterObj, 4))
        return;
    if (*reinterpret_cast<const uintptr_t *>(filterObj) != (base + kRvaMouseFilterVtbl))
        return;

    int axis = static_cast<int>(f->regEax);
    if (axis < 0 || axis > 1) return;

    const MouseConfig &cfg = g_rtBuf[g_rtIdx.load(std::memory_order_acquire)];

    // Lift vanilla's maxOutput=10 negative acceleration clamp to 999 whenever Raw Input or Custom Sens is ON
    if (cfg.forceRawInput || cfg.customSensEnabled)
    {
        if (f->xmm[1][0] < 999.0f)
            f->xmm[1][0] = 999.0f;
    }

    if (!cfg.customSensEnabled)
        return;

    // 1. Cancel FC3's shared Profile.Sensitivity * Sensitivity_x/y and shared Invert_x/y
    //    so the in-game Controls menu affects Controller ONLY
    float profSens = 1.0f;
    float profAxis = 1.0f;
    bool  gameInv  = false;
    uintptr_t prof = g_snapProfile.load(std::memory_order_acquire);
    if (prof != 0 && is_readable(prof, 0x50))
    {
        float s  = *reinterpret_cast<const float *>(prof + kOffProfSens);
        float sa = *reinterpret_cast<const float *>(prof + (axis == 0 ? kOffProfSensX : kOffProfSensY));
        uint32_t inv = *reinterpret_cast<const uint32_t *>(prof + (axis == 0 ? kOffProfInvertX : kOffProfInvertY));
        if (std::isfinite(s) && fabsf(s) > 0.0005f)  profSens = s;
        if (std::isfinite(sa) && fabsf(sa) > 0.0005f) profAxis = sa;
        gameInv = (inv != 0);
    }

    float denom = profSens * profAxis;
    if (!std::isfinite(denom) || fabsf(denom) < 0.001f)
        denom = (denom < 0.0f) ? -0.001f : 0.001f;

    float mult = cfg.mouseSens / denom;

    // 2. Vertical ratio & Mouse-only invert (independent from in-game Invert X/Y)
    if (axis == 1)
        mult *= cfg.yAxisRatio;
    bool wantInv = (axis == 0) ? cfg.invertMouseX : cfg.invertMouseY;
    if (wantInv != gameInv)
        mult = -mult;

    // 3. FOV consistency & ADS scaling mode
    float curFovScale = clamp_flt(g_snapCurFovScale.load(std::memory_order_relaxed), 0.05f, 3.5f);
    float hipFovScale = clamp_flt(g_snapHipFovScale.load(std::memory_order_relaxed), 0.25f, 3.5f);
    float hipWep      = clamp_flt(g_snapHipWepScale.load(std::memory_order_relaxed), 0.05f, 5.0f);
    float lerpedWep   = clamp_flt(g_snapLerpedWepScale.load(std::memory_order_relaxed), 0.05f, 5.0f);
    float adsBlend    = clamp_flt(g_snapAdsBlend.load(std::memory_order_relaxed), 0.0f, 1.0f);

    // Cancel FC3's (hipFOV / 75) hipfire scaling when "Keep Sensitivity Consistent Across FOV" is ON
    float hipBaseFactor = cfg.disableFovScaling ? (1.0f / hipFovScale) : 1.0f;
    float adsFactor     = 1.0f;

    if (adsBlend > 0.001f)
    {
        float userAdsMult = 1.0f + (cfg.adsSensMult - 1.0f) * adsBlend;

        if (cfg.adsMode == 0)
        {
            // Native FC3 zoom slowdown * user ADS multiplier
            adsFactor = userAdsMult;
        }
        else if (cfg.adsMode == 1)
        {
            // Uniform / Focal-Length (0% Monitor Distance): tan(curFov/2) / tan(hipFov/2)
            float curFovDeg = clamp_flt(curFovScale * kFc3BaseFovDeg, 5.0f, 165.0f);
            float hipFovDeg = clamp_flt(hipFovScale * kFc3BaseFovDeg, 20.0f, 165.0f);
            float tanCur    = tanf(0.5f * curFovDeg * kDegToRad);
            float tanHip    = tanf(0.5f * hipFovDeg * kDegToRad);
            float focal     = (tanHip > 1e-4f) ? (tanCur / tanHip) : 1.0f;

            // FC3 already multiplied by (curFovScale / hipFovScale) * (lerpedWep / hipWep) relative to hipfire
            float fc3ZoomRatio = (curFovScale / hipFovScale) * (lerpedWep / hipWep);
            float corr         = (fc3ZoomRatio > 0.01f) ? (focal / fc3ZoomRatio) : 1.0f;
            adsFactor          = (1.0f + (corr - 1.0f) * adsBlend) * userAdsMult;
        }
        else
        {
            // 1:1 Same cm/360 as Hipfire (scaled by user ADS multiplier)
            float fc3ZoomRatio = (curFovScale / hipFovScale) * (lerpedWep / hipWep);
            float corr         = (fc3ZoomRatio > 0.01f) ? (1.0f / fc3ZoomRatio) : 1.0f;
            adsFactor          = (1.0f + (corr - 1.0f) * adsBlend) * userAdsMult;
        }
    }

    float finalScale = mult * hipBaseFactor * adsFactor;
    if (std::isfinite(finalScale))
        f->xmm[0][0] *= finalScale;
}

// ============================================================================
// x86-32 Machine-Code Stub Builder (Saves ALL GPRs, Flags, and XMM0..XMM7)
// ============================================================================
static void emit_save_xmm0_7(uint8_t *&p)
{
    // movdqu [esp+0x00], xmm0
    *p++ = 0xF3; *p++ = 0x0F; *p++ = 0x7F; *p++ = 0x04; *p++ = 0x24;
    // movdqu [esp+i*0x10], xmm_i  (i = 1..7)
    for (uint8_t i = 1; i < 8; ++i)
    {
        *p++ = 0xF3; *p++ = 0x0F; *p++ = 0x7F;
        *p++ = static_cast<uint8_t>(0x44 | (i << 3));
        *p++ = 0x24;
        *p++ = static_cast<uint8_t>(i * 0x10);
    }
}

static void emit_load_xmm0_7(uint8_t *&p)
{
    // movdqu xmm0, [esp+0x00]
    *p++ = 0xF3; *p++ = 0x0F; *p++ = 0x6F; *p++ = 0x04; *p++ = 0x24;
    // movdqu xmm_i, [esp+i*0x10]  (i = 1..7)
    for (uint8_t i = 1; i < 8; ++i)
    {
        *p++ = 0xF3; *p++ = 0x0F; *p++ = 0x6F;
        *p++ = static_cast<uint8_t>(0x44 | (i << 3));
        *p++ = 0x24;
        *p++ = static_cast<uint8_t>(i * 0x10);
    }
}

static void emit_aligned_call_cdecl(uint8_t *&p, uintptr_t fnAddr)
{
    // mov eax, esp       ; arg0 = Frame*
    *p++ = 0x89; *p++ = 0xE0;
    // mov ebp, esp       ; preserve exact unaligned esp (ebp already saved by pushad)
    *p++ = 0x89; *p++ = 0xE5;
    // and esp, -16       ; 16-byte align stack for GCC SSE code
    *p++ = 0x83; *p++ = 0xE4; *p++ = 0xF0;
    // sub esp, 12        ; keep 16-byte alignment after pushing 4-byte arg
    *p++ = 0x83; *p++ = 0xEC; *p++ = 0x0C;
    // push eax
    *p++ = 0x50;
    // call fnAddr
    *p++ = 0xE8;
    int32_t rel = static_cast<int32_t>(fnAddr - (reinterpret_cast<uintptr_t>(p) + 4));
    memcpy(p, &rel, 4); p += 4;
    // mov esp, ebp
    *p++ = 0x89; *p++ = 0xEC;
}

static uint8_t *build_scale_mag_stub(uint8_t *stubMem, uint8_t *target, size_t origLen,
                                     const uint8_t *origBytes, uintptr_t callbackAddr)
{
    uint8_t *p = stubMem;
    *p++ = 0x9C; // pushfd
    *p++ = 0x60; // pushad (esp -= 0x24; orig [esp+0x10] is now at [esp+0x34])
    // mov eax, [esp+0x34] (fovScale)
    *p++ = 0x8B; *p++ = 0x44; *p++ = 0x24; *p++ = 0x34;
    // sub esp, 0x90
    *p++ = 0x81; *p++ = 0xEC; *p++ = 0x90; *p++ = 0x00; *p++ = 0x00; *p++ = 0x00;

    emit_save_xmm0_7(p);

    // mov [esp+0x80], eax (fovScale)
    *p++ = 0x89; *p++ = 0x84; *p++ = 0x24; *p++ = 0x80; *p++ = 0x00; *p++ = 0x00; *p++ = 0x00;
    // mov [esp+0x84], ebx (profile*)
    *p++ = 0x89; *p++ = 0x9C; *p++ = 0x24; *p++ = 0x84; *p++ = 0x00; *p++ = 0x00; *p++ = 0x00;
    // mov [esp+0x88], edi (playerEnt*)
    *p++ = 0x89; *p++ = 0xBC; *p++ = 0x24; *p++ = 0x88; *p++ = 0x00; *p++ = 0x00; *p++ = 0x00;

    emit_aligned_call_cdecl(p, callbackAddr);
    emit_load_xmm0_7(p);

    // add esp, 0x90
    *p++ = 0x81; *p++ = 0xC4; *p++ = 0x90; *p++ = 0x00; *p++ = 0x00; *p++ = 0x00;
    *p++ = 0x61; // popad
    *p++ = 0x9D; // popfd

    // Original instruction bytes (no relocations)
    memcpy(p, origBytes, origLen); p += origLen;

    // jmp target + origLen
    *p++ = 0xE9;
    int32_t relBack = static_cast<int32_t>((reinterpret_cast<uintptr_t>(target) + origLen) -
                                           (reinterpret_cast<uintptr_t>(p) + 4));
    memcpy(p, &relBack, 4); p += 4;
    return p;
}

static uint8_t *build_axis_hook_stub(uint8_t *stubMem, uint8_t *target, size_t origLen,
                                     const uint8_t *origBytes, uintptr_t callbackAddr)
{
    uint8_t *p = stubMem;
    // Execute original mulss xmm0, [esi+0x10] FIRST
    memcpy(p, origBytes, origLen); p += origLen;

    *p++ = 0x9C; // pushfd
    *p++ = 0x60; // pushad
    // sub esp, 0x90
    *p++ = 0x81; *p++ = 0xEC; *p++ = 0x90; *p++ = 0x00; *p++ = 0x00; *p++ = 0x00;

    emit_save_xmm0_7(p);

    // mov [esp+0x80], eax (axis index 0 or 1)
    *p++ = 0x89; *p++ = 0x84; *p++ = 0x24; *p++ = 0x80; *p++ = 0x00; *p++ = 0x00; *p++ = 0x00;
    // mov [esp+0x84], esi (CMouseFilter*)
    *p++ = 0x89; *p++ = 0xB4; *p++ = 0x24; *p++ = 0x84; *p++ = 0x00; *p++ = 0x00; *p++ = 0x00;

    emit_aligned_call_cdecl(p, callbackAddr);
    emit_load_xmm0_7(p); // picks up modified xmm0 (velocity) and xmm1 (maxOutput)

    // add esp, 0x90
    *p++ = 0x81; *p++ = 0xC4; *p++ = 0x90; *p++ = 0x00; *p++ = 0x00; *p++ = 0x00;
    *p++ = 0x61; // popad
    *p++ = 0x9D; // popfd

    // jmp target + origLen
    *p++ = 0xE9;
    int32_t relBack = static_cast<int32_t>((reinterpret_cast<uintptr_t>(target) + origLen) -
                                           (reinterpret_cast<uintptr_t>(p) + 4));
    memcpy(p, &relBack, 4); p += 4;
    return p;
}

static bool patch_jmp(InlineHook &hk, uint8_t *target, size_t len, uint8_t *stubAddr)
{
    DWORD oldProt = 0;
    if (!VirtualProtect(target, len, PAGE_EXECUTE_READWRITE, &oldProt))
        return false;

    memcpy(hk.orig, target, len);
    hk.target = target;
    hk.len    = len;

    uint8_t patch[8];
    memset(patch, 0x90, sizeof(patch));
    patch[0] = 0xE9;
    int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(stubAddr) -
                                       (reinterpret_cast<uintptr_t>(target) + 5));
    memcpy(patch + 1, &rel, 4);
    memcpy(target, patch, len);

    DWORD dummy = 0;
    VirtualProtect(target, len, oldProt, &dummy);
    FlushInstructionCache(GetCurrentProcess(), target, len);
    hk.installed = true;
    return true;
}

static void unpatch_jmp(InlineHook &hk)
{
    if (!hk.installed || !hk.target || hk.len == 0) return;
    DWORD oldProt = 0;
    if (VirtualProtect(hk.target, hk.len, PAGE_EXECUTE_READWRITE, &oldProt))
    {
        memcpy(hk.target, hk.orig, hk.len);
        DWORD dummy = 0;
        VirtualProtect(hk.target, hk.len, oldProt, &dummy);
        FlushInstructionCache(GetCurrentProcess(), hk.target, hk.len);
    }
    hk.installed = false;
}

// ============================================================================
// Install / Uninstall Hooks on FC3_d3d11.dll (v1.06 DX11)
// ============================================================================
static void install_mouse_hooks()
{
    if (g_hookAttempted) return;
    g_fc3Mod = GetModuleHandleA("FC3_d3d11.dll");
    if (!g_fc3Mod) return;
    g_hookAttempted = true;

    uintptr_t base   = reinterpret_cast<uintptr_t>(g_fc3Mod);
    uint8_t  *tPathA = reinterpret_cast<uint8_t *>(base + kRvaScaleMagPathA);
    uint8_t  *tPathB = reinterpret_cast<uint8_t *>(base + kRvaScaleMagPathB);
    uint8_t  *tAxis  = reinterpret_cast<uint8_t *>(base + kRvaMouseFilterAxis);

    if (!is_readable(reinterpret_cast<uintptr_t>(tPathA), 8) ||
        !is_readable(reinterpret_cast<uintptr_t>(tPathB), 8) ||
        !is_readable(reinterpret_cast<uintptr_t>(tAxis),  8))
        return;

    // Verify exact v1.06 DX11 instruction signatures before patching
    static const uint8_t kSigA[6]    = { 0xF3, 0x0F, 0x59, 0x54, 0x24, 0x0C };
    static const uint8_t kSigB[6]    = { 0xF3, 0x0F, 0x59, 0x54, 0x24, 0x10 };
    static const uint8_t kSigAxis[5] = { 0xF3, 0x0F, 0x59, 0x46, 0x10 };

    if (memcmp(tPathA, kSigA, 6) != 0 ||
        memcmp(tPathB, kSigB, 6) != 0 ||
        memcmp(tAxis,  kSigAxis, 5) != 0)
    {
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Unsupported FC3_d3d11.dll version (v1.06 DX11 required).");
        return;
    }

    uint8_t *mem = reinterpret_cast<uint8_t *>(
        VirtualAlloc(nullptr, 1024, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!mem) return;

    uint8_t *stubA    = mem + 0x000;
    uint8_t *stubB    = mem + 0x100;
    uint8_t *stubAxis = mem + 0x200;

    build_scale_mag_stub(stubA,    tPathA, 6, kSigA,    reinterpret_cast<uintptr_t>(&on_scale_mag_player));
    build_scale_mag_stub(stubB,    tPathB, 6, kSigB,    reinterpret_cast<uintptr_t>(&on_scale_mag_generic));
    build_axis_hook_stub(stubAxis, tAxis,  5, kSigAxis, reinterpret_cast<uintptr_t>(&on_mouse_filter_axis));

    FlushInstructionCache(GetCurrentProcess(), mem, 1024);

    bool okA    = patch_jmp(g_hookScaleA, tPathA, 6, stubA);
    bool okB    = patch_jmp(g_hookScaleB, tPathB, 6, stubB);
    bool okAxis = patch_jmp(g_hookAxis,   tAxis,  5, stubAxis);

    if (!(okA && okB && okAxis))
    {
        unpatch_jmp(g_hookAxis);
        unpatch_jmp(g_hookScaleB);
        unpatch_jmp(g_hookScaleA);
        VirtualFree(mem, 0, MEM_RELEASE);
        return;
    }

    g_stubPage    = mem;
    g_hooksActive = true;
}

static void uninstall_mouse_hooks()
{
    uintptr_t prof = g_snapProfile.load(std::memory_order_acquire);
    if (prof != 0 && g_wroteRawSmooth && g_origSmoothSaved)
        apply_raw_smoothing_to_profile(prof, false);

    unpatch_jmp(g_hookAxis);
    unpatch_jmp(g_hookScaleB);
    unpatch_jmp(g_hookScaleA);
    g_hooksActive = false;

    if (g_stubPage)
    {
        VirtualFree(g_stubPage, 0, MEM_RELEASE);
        g_stubPage = nullptr;
    }
}

// ============================================================================
// cm/360 & Sensitivity Reference Math (Exact FC3 Engine Formula)
// ============================================================================
static float compute_hip_deg_per_count(const MouseConfig &cfg)
{
    float hipFovScale = clamp_flt(g_snapHipFovScale.load(std::memory_order_relaxed), 0.25f, 3.5f);
    float hipWep      = clamp_flt(g_snapHipWepScale.load(std::memory_order_relaxed), 0.05f, 5.0f);
    float playerLook  = clamp_flt(g_snapPlayerLook.load(std::memory_order_relaxed), 0.05f, 5.0f);

    if (cfg.customSensEnabled)
    {
        float fovMult = cfg.disableFovScaling ? 1.0f : hipFovScale;
        return kFc3BaseDegPerCount * fovMult * hipWep * playerLook * cfg.mouseSens;
    }
    else
    {
        float s  = clamp_flt(g_snapGameProfSens.load(std::memory_order_relaxed), 0.001f, 50.0f);
        float sx = clamp_flt(g_snapGameProfSensX.load(std::memory_order_relaxed), 0.001f, 50.0f);
        return kFc3BaseDegPerCount * hipFovScale * hipWep * playerLook * s * sx;
    }
}

static float compute_cm_per_360(float degPerCount, int dpi)
{
    if (degPerCount <= 1e-6f || dpi <= 0) return 0.0f;
    return (360.0f / (degPerCount * static_cast<float>(dpi))) * 2.54f;
}

static float compute_sens_for_target_cm360(float targetCm, const MouseConfig &cfg)
{
    if (targetCm <= 0.1f || cfg.mouseDpi <= 0) return cfg.mouseSens;
    float targetDegPerCount = (360.0f * 2.54f) / (targetCm * static_cast<float>(cfg.mouseDpi));
    float hipFovScale = clamp_flt(g_snapHipFovScale.load(std::memory_order_relaxed), 0.25f, 3.5f);
    float hipWep      = clamp_flt(g_snapHipWepScale.load(std::memory_order_relaxed), 0.05f, 5.0f);
    float playerLook  = clamp_flt(g_snapPlayerLook.load(std::memory_order_relaxed), 0.05f, 5.0f);
    float fovMult     = cfg.disableFovScaling ? 1.0f : hipFovScale;
    float base        = kFc3BaseDegPerCount * fovMult * hipWep * playerLook;
    if (base <= 1e-6f) return cfg.mouseSens;
    return clamp_flt(targetDegPerCount / base, 0.005f, 5.000f);
}

// ============================================================================
// INI Persistence (bin\MouseMod.ini & bin\MousePresets.ini)
// ============================================================================
static void init_paths(HMODULE hMod)
{
    char modPath[MAX_PATH] = {};
    GetModuleFileNameA(hMod, modPath, MAX_PATH);
    char *slash = strrchr(modPath, '\\');
    if (slash) *(slash + 1) = '\0';
    else modPath[0] = '\0';

    snprintf(g_iniPath,     sizeof(g_iniPath),     "%sMouseMod.ini",     modPath);
    snprintf(g_presetsPath, sizeof(g_presetsPath), "%sMousePresets.ini", modPath);
}

static float ini_read_float(const char *file, const char *sec, const char *key, float def)
{
    char buf[64] = {};
    char defStr[64] = {};
    snprintf(defStr, sizeof(defStr), "%.4f", def);
    GetPrivateProfileStringA(sec, key, defStr, buf, sizeof(buf), file);
    return static_cast<float>(atof(buf));
}

static void ini_write_float(const char *file, const char *sec, const char *key, float val)
{
    char buf[64] = {};
    snprintf(buf, sizeof(buf), "%.4f", val);
    WritePrivateProfileStringA(sec, key, buf, file);
}

static void ini_write_int(const char *file, const char *sec, const char *key, int val)
{
    char buf[32] = {};
    snprintf(buf, sizeof(buf), "%d", val);
    WritePrivateProfileStringA(sec, key, buf, file);
}

static void load_config_from_section(const char *file, const char *sec, MouseConfig &c)
{
    c.customSensEnabled = GetPrivateProfileIntA(sec, "CustomSensEnabled", c.customSensEnabled ? 1 : 0, file) != 0;
    c.mouseSens         = clamp_flt(ini_read_float(file, sec, "MouseSensitivity", c.mouseSens), 0.005f, 5.000f);
    c.adsSensMult       = clamp_flt(ini_read_float(file, sec, "ADSSensitivity",   c.adsSensMult), 0.10f, 2.00f);
    c.yAxisRatio        = clamp_flt(ini_read_float(file, sec, "VerticalRatio",    c.yAxisRatio), 0.25f, 2.00f);
    c.invertMouseX      = GetPrivateProfileIntA(sec, "InvertMouseX", c.invertMouseX ? 1 : 0, file) != 0;
    c.invertMouseY      = GetPrivateProfileIntA(sec, "InvertMouseY", c.invertMouseY ? 1 : 0, file) != 0;
    c.forceRawInput     = GetPrivateProfileIntA(sec, "ForceRawInput", c.forceRawInput ? 1 : 0, file) != 0;
    c.disableFovScaling = GetPrivateProfileIntA(sec, "DisableFovScaling", c.disableFovScaling ? 1 : 0, file) != 0;
    c.adsMode           = clamp_int(GetPrivateProfileIntA(sec, "ADSScalingMode", c.adsMode, file), 0, 2);
    c.mouseDpi          = clamp_int(GetPrivateProfileIntA(sec, "ReferenceDPI", c.mouseDpi, file), 100, 25600);
}

static void save_config_to_section(const char *file, const char *sec, const MouseConfig &c)
{
    ini_write_int  (file, sec, "CustomSensEnabled", c.customSensEnabled ? 1 : 0);
    ini_write_float(file, sec, "MouseSensitivity",  c.mouseSens);
    ini_write_float(file, sec, "ADSSensitivity",    c.adsSensMult);
    ini_write_float(file, sec, "VerticalRatio",     c.yAxisRatio);
    ini_write_int  (file, sec, "InvertMouseX",      c.invertMouseX ? 1 : 0);
    ini_write_int  (file, sec, "InvertMouseY",      c.invertMouseY ? 1 : 0);
    ini_write_int  (file, sec, "ForceRawInput",     c.forceRawInput ? 1 : 0);
    ini_write_int  (file, sec, "DisableFovScaling", c.disableFovScaling ? 1 : 0);
    ini_write_int  (file, sec, "ADSScalingMode",    c.adsMode);
    ini_write_int  (file, sec, "ReferenceDPI",      c.mouseDpi);
}

static void save_config_to_ini(const char *msg = nullptr)
{
    save_config_to_section(g_iniPath, "MouseControl", g_cfg);
    ini_write_int(g_iniPath, "MouseControl", "AutoApply", g_autoApply ? 1 : 0);
    if (msg)
        snprintf(g_statusMsg, sizeof(g_statusMsg), "%s", msg);
}

static void load_config_from_ini()
{
    g_cfg = MouseConfig{};
    load_config_from_section(g_iniPath, "MouseControl", g_cfg);
    g_autoApply = GetPrivateProfileIntA("MouseControl", "AutoApply", 1, g_iniPath) != 0;
    publish_runtime_config();
}

static void load_custom_presets()
{
    g_customPresets.clear();
    char namesBuf[4096] = {};
    DWORD len = GetPrivateProfileSectionNamesA(namesBuf, sizeof(namesBuf), g_presetsPath);
    if (len == 0) return;

    const char *p = namesBuf;
    while (*p)
    {
        CustomPreset cp;
        cp.name = p;
        cp.cfg  = MouseConfig{};
        load_config_from_section(g_presetsPath, p, cp.cfg);
        g_customPresets.push_back(cp);
        p += strlen(p) + 1;
    }
}

static void save_custom_preset(const char *rawName)
{
    char clean[48] = {};
    size_t j = 0;
    for (size_t i = 0; rawName[i] != '\0' && j + 1 < sizeof(clean); ++i)
    {
        char c = rawName[i];
        if (c == '[' || c == ']' || c == '\r' || c == '\n') continue;
        clean[j++] = c;
    }
    while (j > 0 && clean[j - 1] == ' ') clean[--j] = '\0';
    const char *start = clean;
    while (*start == ' ') ++start;
    if (*start == '\0')
    {
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Enter a profile name first.");
        return;
    }

    save_config_to_section(g_presetsPath, start, g_cfg);
    load_custom_presets();
    for (size_t i = 0; i < g_customPresets.size(); ++i)
    {
        if (g_customPresets[i].name == start)
        {
            g_selectedPreset = kNumBuiltinPresets + static_cast<int>(i);
            break;
        }
    }
    snprintf(g_statusMsg, sizeof(g_statusMsg), "Saved profile '%s'", start);
}

static void delete_selected_custom_preset()
{
    int idx = g_selectedPreset - kNumBuiltinPresets;
    if (idx < 0 || idx >= static_cast<int>(g_customPresets.size())) return;
    std::string delName = g_customPresets[idx].name;
    WritePrivateProfileStringA(delName.c_str(), nullptr, nullptr, g_presetsPath);
    load_custom_presets();
    g_selectedPreset = 0;
    snprintf(g_statusMsg, sizeof(g_statusMsg), "Deleted profile '%s'", delName.c_str());
}

static void apply_preset_index(int idx)
{
    if (idx >= 0 && idx < kNumBuiltinPresets)
    {
        const BuiltinPreset &bp = kBuiltinPresets[idx];
        g_cfg.customSensEnabled = bp.customSensEnabled;
        g_cfg.mouseSens         = bp.mouseSens;
        g_cfg.adsSensMult       = bp.adsSensMult;
        g_cfg.yAxisRatio        = bp.yAxisRatio;
        g_cfg.forceRawInput     = bp.forceRawInput;
        g_cfg.disableFovScaling = bp.disableFovScaling;
        g_cfg.adsMode           = bp.adsMode;
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Applied '%s'", bp.name);
    }
    else
    {
        int ci = idx - kNumBuiltinPresets;
        if (ci >= 0 && ci < static_cast<int>(g_customPresets.size()))
        {
            g_cfg = g_customPresets[ci].cfg;
            snprintf(g_statusMsg, sizeof(g_statusMsg), "Loaded profile '%s'", g_customPresets[ci].name.c_str());
        }
    }
    publish_runtime_config();
    uintptr_t prof = g_snapProfile.load(std::memory_order_acquire);
    if (prof != 0)
        apply_raw_smoothing_to_profile(prof, g_cfg.forceRawInput);
    if (g_autoApply)
        save_config_to_ini();
}

// ============================================================================
// ReShade Present Event (Hooks Engine DLL Safely Once Loaded)
// ============================================================================
static void on_present(reshade::api::command_queue *, reshade::api::swapchain *,
                       const reshade::api::rect *, const reshade::api::rect *,
                       uint32_t, const reshade::api::rect *)
{
    if (!g_hookAttempted)
        install_mouse_hooks();

    // Enforce or restore Raw Input smoothing immediately when toggled in overlay
    uintptr_t prof = g_snapProfile.load(std::memory_order_acquire);
    if (prof != 0)
        apply_raw_smoothing_to_profile(prof, g_cfg.forceRawInput);
}

// ============================================================================
// ReShade ImGui Overlay UI (100% ABI-Safe: Zero Struct-Returning ImGui Calls)
// ============================================================================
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

static void draw_panel_contents()
{
    const ImVec4 colAccent(0.18f, 0.83f, 0.75f, 1.0f);
    const ImVec4 colGreen (0.29f, 0.87f, 0.50f, 1.0f);
    const ImVec4 colWarn  (0.96f, 0.62f, 0.05f, 1.0f);
    const ImVec4 colMuted (0.62f, 0.68f, 0.76f, 1.0f);

    const float fs      = ImGui::GetFontSize();
    const float uiScale = std::max(1.0f, fs / 13.0f);
    const float winW    = ImGui::GetWindowWidth();
    const float availW  = (winW > 120.0f) ? std::max(280.0f, winW - fs * 2.4f) : (520.0f * uiScale);
    const float sliderW = std::min(240.0f * uiScale, availW * 0.48f);
    const float presetW = std::min(290.0f * uiScale, availW * 0.65f);
    const float col2X   = std::max(250.0f, ImGui::GetFrameHeight() + fs * 16.5f + 28.0f);
    const bool  twoCol  = (availW >= col2X + fs * 13.0f);

    if (!g_hooksActive)
    {
        ImGui::TextColored(colMuted, "Status:");
        ImGui::SameLine();
        if (!g_fc3Mod)
            ImGui::TextColored(colWarn, "Waiting for Far Cry 3 engine (FC3_d3d11.dll)...");
        else
            ImGui::TextColored(colWarn, "Hook inactive: %s", g_statusMsg);
        return;
    }

    // Compact Unified Status Bar
    ImGui::TextColored(colMuted, "Status:");
    ImGui::SameLine();
    if (g_cfg.customSensEnabled)
    {
        ImGui::TextColored(colGreen, "Decoupled ON");
        ImGui::SameLine();
        ImGui::TextColored(colMuted, "| Sens:");
        ImGui::SameLine();
        ImGui::TextColored(colAccent, "%.3f", g_cfg.mouseSens);
        ImGui::SameLine();
        ImGui::TextColored(colMuted, "| Raw Input: %s", g_cfg.forceRawInput ? "ON" : "OFF");
    }
    else
    {
        ImGui::TextColored(colGreen, "Game Sensitivity");
        ImGui::SameLine();
        ImGui::TextColored(colMuted, "| Raw Input: %s", g_cfg.forceRawInput ? "ON" : "OFF");
    }
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(colMuted, "Tip: Ctrl+Click any slider to type an exact value.");
    ImGui::PopTextWrapPos();
    ImGui::Separator();

    bool dirty = false;

    // ------------------------------------------------------------------------
    // Quick Presets & Custom Profiles
    // ------------------------------------------------------------------------
    const char *curPresetLabel = "Vanilla FC3 (Game Sensitivity)";
    if (g_selectedPreset >= 0 && g_selectedPreset < kNumBuiltinPresets)
        curPresetLabel = kBuiltinPresets[g_selectedPreset].name;
    else
    {
        int ci = g_selectedPreset - kNumBuiltinPresets;
        if (ci >= 0 && ci < static_cast<int>(g_customPresets.size()))
            curPresetLabel = g_customPresets[ci].name.c_str();
    }

    ImGui::SetNextItemWidth(presetW);
    if (ImGui::BeginCombo("Profile", curPresetLabel))
    {
        for (int i = 0; i < kNumBuiltinPresets; ++i)
        {
            bool sel = (g_selectedPreset == i);
            if (ImGui::Selectable(kBuiltinPresets[i].name, sel))
            {
                g_selectedPreset = i;
                apply_preset_index(i);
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
                if (ImGui::Selectable(g_customPresets[i].name.c_str(), sel))
                {
                    g_selectedPreset = idx;
                    apply_preset_index(idx);
                }
                if (sel) ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }
    item_tip("Select Vanilla or one of your saved profiles.");

    if (g_selectedPreset >= kNumBuiltinPresets)
    {
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.68f, 0.22f, 0.20f, 1.0f));
        if (ImGui::Button("Delete"))
            delete_selected_custom_preset();
        ImGui::PopStyleColor();
        item_tip("Delete selected custom profile.");
    }

    ImGui::SetNextItemWidth(sliderW);
    bool enterProfile = ImGui::InputTextWithHint("##NewMouseProfile", "Save custom profile as...", g_newPresetBuf, sizeof(g_newPresetBuf), ImGuiInputTextFlags_EnterReturnsTrue);
    item_tip("Name for custom profile.");
    ImGui::SameLine();
    if (ImGui::Button("Save Profile") || enterProfile)
    {
        save_custom_preset(g_newPresetBuf);
        g_newPresetBuf[0] = '\0';
    }

    ImGui::Spacing();

    // ------------------------------------------------------------------------
    // Section 1: Main Mouse Sensitivity (Usability-First)
    // ------------------------------------------------------------------------
    if (ImGui::CollapsingHeader("Mouse Sensitivity", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (ImGui::Checkbox("Enable Custom Mouse Sensitivity (Decouple from Controller)", &g_cfg.customSensEnabled))
            dirty = true;
        item_tip("Decouples mouse look speed from the in-game Look Sensitivity slider. In vanilla Far Cry 3, Mouse and Controller share a single Look Sensitivity setting.\nMenu and map cursors are unaffected.");

        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(colMuted, "In-game Look Sensitivity affects Controller only. Menu & map cursors unchanged.");
        ImGui::PopTextWrapPos();

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("Mouse Sensitivity##mouse_sens_slider", &g_cfg.mouseSens, 0.010f, 2.000f, "%.3f", ImGuiSliderFlags_Logarithmic))
        {
            g_cfg.mouseSens = clamp_flt(g_cfg.mouseSens, 0.005f, 5.000f);
            g_cfg.customSensEnabled = true;
            dirty = true;
        }
        item_tip("Logarithmic sensitivity scale (0.010 - 2.000; extended range 0.005 - 5.000 via Ctrl+Click).");

        if (g_seenMouseInput.load(std::memory_order_acquire))
        {
            ImGui::SameLine();
            if (ImGui::Button("Sync from Game"))
            {
                float s  = g_snapGameProfSens.load(std::memory_order_relaxed);
                float sx = g_snapGameProfSensX.load(std::memory_order_relaxed);
                g_cfg.mouseSens = clamp_flt(s * sx, 0.005f, 5.000f);
                g_cfg.customSensEnabled = true;
                dirty = true;
                snprintf(g_statusMsg, sizeof(g_statusMsg), "Synced starting value (%.3f) from game", g_cfg.mouseSens);
            }
            item_tip("Copies current in-game Look Sensitivity value.");
        }

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("ADS (Aiming) Sensitivity", &g_cfg.adsSensMult, 0.10f, 2.00f, "%.2fx"))
        {
            g_cfg.customSensEnabled = true;
            dirty = true;
        }
        item_tip("Sensitivity multiplier while aiming down sights (1.00x = default).");

        static const char *kAdsModes[] = {
            "Default (Native FC3)",
            "Uniform (Matches Zoom)",
            "No Zoom Slowdown (Same cm/360)"
        };
        ImGui::SetNextItemWidth(presetW);
        if (ImGui::Combo("ADS Sensitivity Mode", &g_cfg.adsMode, kAdsModes, 3))
        {
            g_cfg.customSensEnabled = true;
            dirty = true;
        }
        item_tip("Default (Native FC3): standard game zoom reduction * your ADS multiplier.\n"
                 "Uniform (Matches Zoom): scales smoothly with optic zoom (tan(adsFOV/2) / tan(hipFOV/2)) for consistent visual speed.\n"
                 "No Zoom Slowdown (Same cm/360): keeps identical mousepad distance per 360 deg in Hipfire and ADS.");

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderFloat("Vertical (Y-Axis) Ratio", &g_cfg.yAxisRatio, 0.25f, 2.00f, "%.2fx"))
        {
            g_cfg.customSensEnabled = true;
            dirty = true;
        }
        item_tip("Vertical sensitivity relative to horizontal (1.00x = 1:1).");

        if (ImGui::Checkbox("Invert Mouse X", &g_cfg.invertMouseX))
        {
            g_cfg.customSensEnabled = true;
            dirty = true;
        }
        item_tip("Inverts horizontal mouse look only.");
        if (twoCol) ImGui::SameLine(col2X);
        if (ImGui::Checkbox("Invert Mouse Y", &g_cfg.invertMouseY))
        {
            g_cfg.customSensEnabled = true;
            dirty = true;
        }
        item_tip("Inverts vertical mouse look only.");
    }

    // ------------------------------------------------------------------------
    // Section 2: Raw Input & Consistency
    // ------------------------------------------------------------------------
    if (ImGui::CollapsingHeader("Raw Input & Consistency", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (ImGui::Checkbox("Force Raw Input (No Smoothing / No Speed Cap)", &g_cfg.forceRawInput))
            dirty = true;
        item_tip("Removes mouse smoothing (UseMouseSmooth=0, Smoothness=0) and raises Far Cry 3's built-in turn-speed cap to 999. In vanilla Far Cry 3, fast mouse flicks are damped and capped by the engine.");

        if (ImGui::Checkbox("Keep Sensitivity Consistent Across FOV", &g_cfg.disableFovScaling))
            dirty = true;
        item_tip("Cancels Far Cry 3's native (FOV / 75) hipfire sensitivity scaling so raising World FOV does not change your mouse turn distance.");
    }

    // ------------------------------------------------------------------------
    // Section 3: Advanced (cm/360 only, CLOSED by Default)
    // ------------------------------------------------------------------------
    if (ImGui::CollapsingHeader("Advanced"))
    {
        ImGui::TextColored(colMuted, "cm/360 calculator");
        ImGui::Spacing();

        ImGui::SetNextItemWidth(145.0f * uiScale);
        if (ImGui::InputInt("Mouse DPI", &g_cfg.mouseDpi, 100, 400))
        {
            g_cfg.mouseDpi = clamp_int(g_cfg.mouseDpi, 100, 25600);
            dirty = true;
        }
        item_tip("Mouse DPI used for cm/360 calculation.");

        ImGui::SameLine();
        if (ImGui::Button("400"))  { g_cfg.mouseDpi = 400;  dirty = true; }
        ImGui::SameLine();
        if (ImGui::Button("800"))  { g_cfg.mouseDpi = 800;  dirty = true; }
        ImGui::SameLine();
        if (ImGui::Button("1600")) { g_cfg.mouseDpi = 1600; dirty = true; }
        ImGui::SameLine();
        if (ImGui::Button("3200")) { g_cfg.mouseDpi = 3200; dirty = true; }

        float hipDegPerCount = compute_hip_deg_per_count(g_cfg);
        float hipCm          = compute_cm_per_360(hipDegPerCount, g_cfg.mouseDpi);
        float hipIn          = hipCm / 2.54f;
        float liveHipFov     = clamp_flt(g_snapHipFovScale.load(std::memory_order_relaxed) * kFc3BaseFovDeg, 20.0f, 165.0f);
        float liveCurFov     = clamp_flt(g_snapCurFovScale.load(std::memory_order_relaxed) * kFc3BaseFovDeg, 5.0f, 165.0f);
        float liveAdsBlend   = g_snapAdsBlend.load(std::memory_order_relaxed);

        ImGui::Spacing();
        ImGui::TextColored(colAccent, "Hipfire: %.2f cm/360  (%.2f in/360)", hipCm, hipIn);

        if (liveAdsBlend > 0.05f && g_cfg.customSensEnabled)
        {
            // Live ADS cm/360 while aiming down sights
            float adsRatio = 1.0f;
            if (g_cfg.adsMode == 0)
            {
                float hipWep = clamp_flt(g_snapHipWepScale.load(std::memory_order_relaxed), 0.05f, 5.0f);
                float curWep = clamp_flt(g_snapLerpedWepScale.load(std::memory_order_relaxed), 0.05f, 5.0f);
                adsRatio = (liveCurFov / liveHipFov) * (curWep / hipWep) * g_cfg.adsSensMult;
            }
            else if (g_cfg.adsMode == 1)
            {
                float tanCur = tanf(0.5f * liveCurFov * kDegToRad);
                float tanHip = tanf(0.5f * liveHipFov * kDegToRad);
                adsRatio = ((tanHip > 1e-4f) ? (tanCur / tanHip) : 1.0f) * g_cfg.adsSensMult;
            }
            else
            {
                adsRatio = g_cfg.adsSensMult;
            }
            float adsCm = compute_cm_per_360(hipDegPerCount * clamp_flt(adsRatio, 0.01f, 10.0f), g_cfg.mouseDpi);
            ImGui::TextColored(colAccent, "ADS (Live): %.2f cm/360  (%.2f in/360)", adsCm, adsCm / 2.54f);
        }
        else if (g_cfg.customSensEnabled && g_cfg.adsMode == 2)
        {
            float adsCm = compute_cm_per_360(hipDegPerCount * g_cfg.adsSensMult, g_cfg.mouseDpi);
            ImGui::TextColored(colMuted, "ADS (1:1 Mode): %.2f cm/360  (%.2f in/360)", adsCm, adsCm / 2.54f);
        }

        ImGui::TextColored(colMuted, "Yaw: %.4f deg/count  |  World FOV: %.1f deg%s",
                           hipDegPerCount, liveHipFov,
                           g_seenMouseInput.load(std::memory_order_acquire) ? "" : " (move mouse in-game to update)");

        ImGui::Spacing();
        ImGui::SetNextItemWidth(145.0f * uiScale);
        ImGui::InputFloat("Target cm/360", &g_targetCm360, 1.0f, 5.0f, "%.1f cm");
        g_targetCm360 = clamp_flt(g_targetCm360, 3.0f, 200.0f);
        item_tip("Target distance for a 360-degree turn.");
        ImGui::SameLine();
        if (ImGui::Button("Apply cm/360"))
        {
            g_cfg.customSensEnabled = true;
            g_cfg.mouseSens = compute_sens_for_target_cm360(g_targetCm360, g_cfg);
            dirty = true;
            snprintf(g_statusMsg, sizeof(g_statusMsg), "Set to %.1f cm/360 @ %d DPI (Sens %.3f)",
                     g_targetCm360, g_cfg.mouseDpi, g_cfg.mouseSens);
        }
    }

    if (dirty)
    {
        publish_runtime_config();
        uintptr_t prof = g_snapProfile.load(std::memory_order_acquire);
        if (prof != 0)
            apply_raw_smoothing_to_profile(prof, g_cfg.forceRawInput);
        if (g_autoApply)
            save_config_to_ini();
    }

    // ------------------------------------------------------------------------
    // Footer (Unified with all FC3 Weather Mod Add-ons)
    // ------------------------------------------------------------------------
    ImGui::Spacing();
    ImGui::Separator();

    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.08f, 0.58f, 0.52f, 1.0f));
    if (ImGui::Button("Save"))
        save_config_to_ini("Saved to bin\\MouseMod.ini");
    ImGui::PopStyleColor();
    item_tip("Save to bin\\MouseMod.ini.");
    ImGui::SameLine();
    if (ImGui::Button("Reset Default"))
    {
        g_cfg = MouseConfig{};
        g_selectedPreset = 0;
        publish_runtime_config();
        uintptr_t prof = g_snapProfile.load(std::memory_order_acquire);
        if (prof != 0)
            apply_raw_smoothing_to_profile(prof, g_cfg.forceRawInput);
        save_config_to_ini("Reset to defaults");
    }
    item_tip("Restore defaults (Custom Mouse OFF, Raw Input ON).");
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
            uninstall_mouse_hooks();
            reshade::unregister_addon(hinstDLL);
            g_initialized = false;
        }
        break;
    }
    return TRUE;
}
