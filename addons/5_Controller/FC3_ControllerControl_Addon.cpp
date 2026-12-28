// ============================================================================
// Far Cry 3 - Controller & Aim Assist Control (ReShade Add-on v1.2)
// Target: FC3_d3d11.dll (DX11 v1.06), ReShade 5.9+.
// Hooks: XINPUT1_3.dll IAT, CPadLookFilter::Filter (+0x0111C733),
//        CInputManager::UpdateActiveDevice (+0x016611A9),
//        CFCXPlayerParamsService.
// Config: bin\ControllerMod.ini, bin\ControllerPresets.ini.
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
__declspec(dllexport) const char *NAME = "FC3 Weather Mod: Controller & Aim Assist";
__declspec(dllexport) const char *DESCRIPTION =
    "Simultaneous KBM & Controller unlock, Aim Assist, independent Controller Sensitivity, XInput remapping, deadzones, and rumble for Far Cry 3.";
}

// ============================================================================
// Standard Win32 XInput ABI Definitions (Zero xinput*.lib dependency)
// ============================================================================
#ifndef ERROR_SUCCESS
#define ERROR_SUCCESS 0L
#endif

static constexpr WORD kXPadDpadUp        = 0x0001;
static constexpr WORD kXPadDpadDown      = 0x0002;
static constexpr WORD kXPadDpadLeft      = 0x0004;
static constexpr WORD kXPadDpadRight     = 0x0008;
static constexpr WORD kXPadStart         = 0x0010;
static constexpr WORD kXPadBack          = 0x0020;
static constexpr WORD kXPadLeftThumb     = 0x0040;
static constexpr WORD kXPadRightThumb    = 0x0080;
static constexpr WORD kXPadLeftShoulder  = 0x0100;
static constexpr WORD kXPadRightShoulder = 0x0200;
static constexpr WORD kXPadA             = 0x1000;
static constexpr WORD kXPadB             = 0x2000;
static constexpr WORD kXPadX             = 0x4000;
static constexpr WORD kXPadY             = 0x8000;

struct FC3_XINPUT_GAMEPAD
{
    WORD  wButtons;
    BYTE  bLeftTrigger;
    BYTE  bRightTrigger;
    SHORT sThumbLX;
    SHORT sThumbLY;
    SHORT sThumbRX;
    SHORT sThumbRY;
};

struct FC3_XINPUT_STATE
{
    DWORD              dwPacketNumber;
    FC3_XINPUT_GAMEPAD Gamepad;
};

struct FC3_XINPUT_VIBRATION
{
    WORD wLeftMotorSpeed;
    WORD wRightMotorSpeed;
};

using PFN_XInputGetState = DWORD (WINAPI *)(DWORD dwUserIndex, FC3_XINPUT_STATE *pState);
using PFN_XInputSetState = DWORD (WINAPI *)(DWORD dwUserIndex, FC3_XINPUT_VIBRATION *pVibration);

// ============================================================================
// Verified FC3_d3d11.dll (v1.06) RVAs & Engine Struct Layouts
// ============================================================================
static constexpr uintptr_t kRvaGameClock          = 0x02829BC0; // *(uint8_t*)(clock + 0x58) == IsGamePaused
static constexpr uintptr_t kRvaServiceRoot        = 0x02829BC4; // *(uint8_t*)(root + 0x6C) != 0 -> svcMgr = *(void**)(root + 0x68)
static constexpr uintptr_t kRvaInputManagerPtr    = 0x02829B48; // CInputManager* (+0x30 active, +0x31 want, +0x32 dirty)
static constexpr uintptr_t kRvaProfileManagerPtr  = 0x0282A408; // CProfileManager* ([pm+0x1C]->[+0x14] = ProfileSpecificGameProfile*, +0xD0 UseGamePad)
static constexpr uintptr_t kRvaIsGamepadActive    = 0x02845640; // uint32_t global active device flag (0=KBM, 1=Gamepad)
static constexpr uintptr_t kRvaPlayerParamsVtbl   = 0x01FEFDD8; // CFCXPlayerParamsService vtable
static constexpr uintptr_t kRvaDifficultyIdx      = 0x0219F7D0; // Cached index of DifficultyService in svcMgr
static constexpr uintptr_t kRvaPadLookFilterOut   = 0x0111C733; // F3 0F 10 44 24 14 (6 bytes) - CPadLookFilter::Filter output
static constexpr uintptr_t kRvaDeviceListCopy     = 0x016611A9; // 8D 4C 24 14 3B C1 (6 bytes) - CInputManager allowed devices vector copy
static constexpr uintptr_t kRvaInputMgrDirtySig   = 0x0166110A; // 38 5F 32 75 08 3A CB (7 bytes) - CInputManager dirty flag check
static constexpr uintptr_t kRvaApplyUsePadSig     = 0x01329A40; // 8A 88 D0 00 00 00 (6 bytes) - Profile UseGamePad sync
static constexpr uint32_t  kCrcDeviceKb           = 0x646CA0E7u;// CRC32("kb")
static constexpr uint32_t  kCrcDeviceMouse        = 0xAF35B6EDu;// CRC32("mouse")
static constexpr uint32_t  kCrcDevicePad          = 0x9D894EE5u;// CRC32("pad")
static constexpr uint32_t  kCrcNameRightThumb     = 0xEDDD4ADBu;// CRC32("right_thumb")
static constexpr uint32_t  kCrcCurveLookLR        = 0xF340510Eu;// CRC32_lower("weapons:aimcurves/pad_lookleftright")
static constexpr uint32_t  kCrcCurveLookMounted   = 0x5EEFDADBu;// CRC32_lower("weapons:aimcurves/pad_lookleftright_mountedweapon")
static constexpr uint32_t  kCrcCurveLookLRPs3     = 0x04753C8Cu;// CRC32_lower("weapons:aimcurves/pad_lookleftright_ps3")
static constexpr uint32_t  kCrcCurveLookMntPs3    = 0x7967FE35u;// CRC32_lower("weapons:aimcurves/pad_lookleftright_mountedweapon_ps3")
static constexpr uintptr_t kOffEnemyAimingHelpers = 0x050;      // SEnemyAimingHelper[4] (0x64 each)
static constexpr uintptr_t kOffFollowHelpers      = 0x1E0;      // SFollowHelper[4]      (0x5C each)
static constexpr uintptr_t kOffMoveInputs         = 0x3F0;      // SMoveInputs[2]        (0x24 each)

#pragma pack(push, 4)
struct SEnemyAimingHelper
{
    float fCylinderRadius;                              // +0x00
    float fCylinderRadiusFactor;                        // +0x04
    float fCylinderHeight;                              // +0x08
    float fCylinderHeightFactor;                        // +0x0C
    float fMinDistanceForProximityOverride;             // +0x10
    float fMinDistanceForAnimalProximityOverride;       // +0x14
    float fCoverCylinderRadiusMultiplier;               // +0x18
    float fCoverCylinderHeightMultiplier;               // +0x1C
    float fAnimalCylinderRadiusMultiplier;              // +0x20
    float fAnimalCylinderHeightMultiplier;              // +0x24
    float fLockOnFollowTime;                            // +0x28
    float fLockOnFadeOutTime;                           // +0x2C
    float fLockOnStickRemovalBlendTime;                 // +0x30
    float fLockOnMinDistanceBelowHead;                  // +0x34
    float fLockOnMinDistanceAboveTorso;                 // +0x38
    float fLockOnMaxVariation;                          // +0x3C
    float fLockOnRadiusFactor;                          // +0x40
    float fLockOnHeightFactor;                          // +0x44
    float fCoverMaxVariationMultiplier;                 // +0x48
    float fCoverInaccuracyDistanceMultiplier;           // +0x4C
    float fLockOnHeadRadius;                            // +0x50
    float fShootCorrectionHelperStrengthMultiplier;     // +0x54
    float fShootCorrectionHelperCylinderMultiplier;     // +0x58
    float fShootCorrectionHelperAnimalVerticalStrength; // +0x5C
    float fShootCorrectionHelperPawnVerticalStrength;   // +0x60
};
static_assert(sizeof(SEnemyAimingHelper) == 0x64, "SEnemyAimingHelper must be 0x64 bytes");

struct SFollowHelper
{
    float    fInnerBillboardX;            // +0x00
    float    fInnerBillboardYAbove;       // +0x04
    float    fInnerBillboardYBelow;       // +0x08
    float    fOuterBillboardX;            // +0x0C
    float    fOuterBillboardYAbove;       // +0x10
    float    fOuterBillboardYBelow;       // +0x14
    float    fMinDistForInfluence;        // +0x18
    float    fMinDistForMaxInfluence;     // +0x1C
    float    fMaxDistForMaxInfluence;     // +0x20
    float    fMaxDistForInfluence;        // +0x24
    float    fDistanceFactorDamping;      // +0x28
    float    fMaxYawIntensity;            // +0x2C
    float    fMaxPitchIntensity;          // +0x30
    float    fInfluenceDamping;           // +0x34
    uint32_t bUseRightStickAssist;        // +0x38 (bool in low byte)
    float    fMaxDistForRightStickAssist; // +0x3C
    float    fYawRightStickAssist;        // +0x40
    float    fPitchRightStickAssist;      // +0x44
    float    fCamRotMod;                  // +0x48
    float    fCamRotModOuter;             // +0x4C
    float    fTowardCentreMod;            // +0x50
    float    fCamRotBlendRate;            // +0x54
    float    fSprintFactor;               // +0x58
};
static_assert(sizeof(SFollowHelper) == 0x5C, "SFollowHelper must be 0x5C bytes");

struct SMoveInputs
{
    float    fStickXAxisAccelFactor;          // +0x00
    float    fStickYAxisAccelFactor;          // +0x04
    float    fStickXAxisDecelFactor;          // +0x08
    float    fStickYAxisDecelFactor;          // +0x0C
    float    fStickXAxisAccelFactorIronSight; // +0x10
    float    fStickYAxisAccelFactorIronSight; // +0x14
    float    fStickXAxisDecelFactorIronSight; // +0x18
    float    fStickYAxisDecelFactorIronSight; // +0x1C
    uint32_t bEnableIronsightAccel;           // +0x20
};
static_assert(sizeof(SMoveInputs) == 0x24, "SMoveInputs must be 0x24 bytes");
#pragma pack(pop)

// ============================================================================
// Controller Input Table (16 physical/virtual inputs + Disabled = -1)
// ============================================================================
static constexpr int kNumInputs = 16;
static constexpr int kInputLT   = 6;
static constexpr int kInputRT   = 7;
static constexpr int kInputDpadDown = 11;

struct PadInputDesc
{
    const char *shortName;
    const char *fc3Action;
    const char *iniKey;
    WORD        mask; // 0 for analog triggers LT/RT
};

static constexpr PadInputDesc kInputs[kNumInputs] = {
    { "A",           "Jump / Climb",           "Map_A",          kXPadA             }, // 0
    { "B",           "Crouch / Slide",         "Map_B",          kXPadB             }, // 1
    { "X",           "Reload / Interact",      "Map_X",          kXPadX             }, // 2
    { "Y",           "Swap Weapon / Heal",     "Map_Y",          kXPadY             }, // 3
    { "LB",          "Weapon Wheel",           "Map_LB",         kXPadLeftShoulder  }, // 4
    { "RB",          "Throw Equipment",        "Map_RB",         kXPadRightShoulder }, // 5
    { "LT",          "Aim (ADS)",              "Map_LT",         0                  }, // 6
    { "RT",          "Fire (Shoot)",           "Map_RT",         0                  }, // 7
    { "LS (L3)",     "Sprint",                 "Map_LS",         kXPadLeftThumb     }, // 8
    { "RS (R3)",     "Melee / Takedown",       "Map_RS",         kXPadRightThumb    }, // 9
    { "D-Pad Up",    "Camera",                 "Map_DpadUp",     kXPadDpadUp        }, // 10
    { "D-Pad Down",  "Quick Syringe",          "Map_DpadDown",   kXPadDpadDown      }, // 11
    { "D-Pad Left",  "Cycle Throwables",       "Map_DpadLeft",   kXPadDpadLeft      }, // 12
    { "D-Pad Right", "Throw Rock",             "Map_DpadRight",  kXPadDpadRight     }, // 13
    { "Back",        "Map / Skills / Craft",   "Map_Back",       kXPadBack          }, // 14
    { "Start",       "Pause Menu",             "Map_Start",      kXPadStart         }, // 15
};

// ============================================================================
// Configuration Structs
// ============================================================================
struct ControllerConfig
{
    // --- Input Device Lock (KBM / Controller) ---
    int   inputSwitchMode    = 1;      // 0=Vanilla (Exclusive Lock), 1=Unlock Both (KBM + Controller Together, Manual UI)

    // --- Aim Assist ---
    bool  aimEnabled         = false;  // false = 100% untouched Vanilla
    bool  aimApplyAllDiff    = true;   // Apply across all 4 difficulties (Casual..Master)
    bool  snapEnabled        = true;   // LT Snap-to-Target
    float snapStrength       = 1.00f;  // 0.00..2.00 (1.00 = Normal baseline)
    float snapZoneScale      = 1.00f;  // 0.00..2.00 (1.00 = Normal baseline)
    float snapFollowTime     = 0.00f;  // 0.00..1.50s (Normal=0.0, Casual=1.0)
    float snapFadeOutTime    = 0.20f;  // 0.00..1.50s (Normal=0.2, Casual=1.0)

    bool  followEnabled      = true;   // Sticky / Tracking aim
    float followStrength     = 1.00f;  // 0.00..2.00 (1.00 = Normal 0.60 yaw/pitch)
    bool  rightStickSlowdown = true;   // Friction slowdown on target
    float slowdownStrength   = 1.00f;  // 0.00..2.00 (1.00 = Normal 0.60)
    float assistMaxRange     = 30.0f;  // 5..60 meters (Vanilla = 30m)

    // --- Stick Acceleration (Engine MoveInputs) ---
    bool  overrideStickAccel = false;  // false = Vanilla (6.5 / 17.0 / 4.0 / 7.0)
    float stickAccel         = 6.5f;   // 1.0..20.0
    float stickDecel         = 17.0f;  // 5.0..35.0
    float adsStickAccel      = 4.0f;   // 1.0..15.0
    float adsStickDecel      = 7.0f;   // 2.0..25.0
    bool  enableAdsAccel     = false;

    // --- Controller Remapping (XInput Hook) ---
    bool  remapEnabled       = true;   // Master toggle for button remapping
    bool  bypassInMenus      = true;   // Auto-bypass remap while IsGamePaused == 1
    int   remap[kNumInputs]  = { 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15 };

    // --- Controller Look Sensitivity (Independent from Mouse) ---
    bool  lookSensEnabled    = false;  // false = untouched Vanilla game sensitivity
    float lookSensMult       = 1.00f;  // 0.15..3.00x (controller right-stick only)
    float lookVertRatio      = 1.00f;  // 0.25..2.00x vertical relative to horizontal
    float lookAdsMult        = 1.00f;  // 0.20..2.00x multiplier while aiming down sights

    // --- Sticks, Triggers & Rumble ---
    bool  stickTuningEnabled = false;  // false = raw pass-through sticks/triggers
    float leftDeadzonePct    = 10.0f;  // 0..40%
    float rightDeadzonePct   = 10.0f;  // 0..40%
    float rightCurveExp      = 1.00f;  // 0.60..2.50 (1.0 = linear)
    bool  swapSticks         = false;
    bool  hairTriggers       = false;
    int   triggerThreshold   = 30;     // 5..200 (default 30)
    int   rumbleIntensityPct = 100;    // 0..100%
};

// Lock-free double-buffered POD snapshot read by Hook_XInputGetState / SetState / PadLook hook
struct RuntimePadConfig
{
    bool  remapEnabled;
    bool  bypassInMenus;
    int   remap[kNumInputs];
    bool  lookSensEnabled;
    float lookSensMult;
    float lookVertRatio;
    float lookAdsMult;
    bool  stickTuningEnabled;
    float leftDeadzone;
    float rightDeadzone;
    float rightCurveExp;
    bool  swapSticks;
    bool  hairTriggers;
    int   triggerThreshold;
    int   rumbleIntensityPct;
};

struct CustomAimPreset
{
    std::string name;
    bool  aimEnabled         = true;
    bool  aimApplyAllDiff    = true;
    bool  snapEnabled        = true;
    float snapStrength       = 1.00f;
    float snapZoneScale      = 1.00f;
    float snapFollowTime     = 0.00f;
    float snapFadeOutTime    = 0.20f;
    bool  followEnabled      = true;
    float followStrength     = 1.00f;
    bool  rightStickSlowdown = true;
    float slowdownStrength   = 1.00f;
    float assistMaxRange     = 30.0f;
};

struct CustomLayoutPreset
{
    std::string name;
    bool remapEnabled  = true;
    bool bypassInMenus = true;
    int  remap[kNumInputs] = { 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15 };
};

static constexpr int kNumBuiltInAimPresets    = 6;
static constexpr int kNumBuiltInLayoutPresets = 6;

// ============================================================================
// Global State
// ============================================================================
static char g_binDir[MAX_PATH]      = {};
static char g_iniPath[MAX_PATH]     = {};
static char g_presetsPath[MAX_PATH] = {};

static ControllerConfig                g_cfg;
static std::vector<CustomAimPreset>    g_customAimPresets;
static std::vector<CustomLayoutPreset> g_customLayoutPresets;
static int                             g_selectedAimPreset     = 0;
static int                             g_selectedLayoutPreset  = 0;
static char                            g_newAimPresetBuf[64]    = "";
static char                            g_newLayoutPresetBuf[64] = "";
static char                            g_statusMsg[160]        = "Ready.";
static bool                     g_autoApply             = true;
static bool                     g_initialized           = false;

// Lock-free double-buffer for XInput hook thread
static RuntimePadConfig         g_padBuf[2]  = {};
static std::atomic<int>         g_padBufIdx  { 0 };

// Live telemetry updated by XInput hook (atomic reads by ImGui)
static std::atomic<bool>        g_padConnected    { false };
static std::atomic<DWORD>       g_activeUserIndex { 0 };
static std::atomic<DWORD>       g_padLastTick     { 0 };
static std::atomic<WORD>        g_rawButtons     { 0 };
static std::atomic<BYTE>        g_rawLT          { 0 };
static std::atomic<BYTE>        g_rawRT          { 0 };
static std::atomic<SHORT>       g_rawLX          { 0 };
static std::atomic<SHORT>       g_rawLY          { 0 };
static std::atomic<SHORT>       g_rawRX          { 0 };
static std::atomic<SHORT>       g_rawRY          { 0 };
static std::atomic<bool>        g_livePaused     { false };
static std::atomic<const uint8_t *> g_pPausedByte { nullptr };

// IAT hook state
static bool                     g_iatHookAttempted = false;
static bool                     g_iatHookedGet     = false;
static bool                     g_iatHookedSet     = false;
static PFN_XInputGetState      *g_iatSlotGet       = nullptr;
static PFN_XInputSetState      *g_iatSlotSet       = nullptr;
static PFN_XInputGetState       g_origXInputGet    = nullptr;
static PFN_XInputSetState       g_origXInputSet    = nullptr;
static HMODULE                  g_fc3Module        = nullptr;
static bool                     g_isDx11Module     = false;

// Independent Controller Look Sensitivity inline hook (CPadLookFilter::Filter +0x0111C733)
static bool                     g_padLookAttempted = false;
static bool                     g_padLookInstalled = false;
static uint8_t                 *g_padLookTarget    = nullptr;
static uint8_t                  g_padLookOrig[6]   = {};
static void                    *g_padLookStubMem   = nullptr;

// Simultaneous Input Unlock hook (CInputManager::UpdateActiveDevice +0x016611A9)
struct DuniaCrcVec3
{
    const uint32_t *data;
    uint32_t        count;
    uint32_t        cap;
};
static const uint32_t           kAllDeviceCrcs[3]  = { kCrcDeviceKb, kCrcDeviceMouse, kCrcDevicePad };
static const DuniaCrcVec3       g_allDevicesVec    = { kAllDeviceCrcs, 3u, 3u };
static volatile uint8_t         g_unlockBothByte   = 0;

static bool                     g_inputUnlockAttempted = false;
static bool                     g_devListHookInstalled = false;
static uint8_t                 *g_devListTarget        = nullptr;
static uint8_t                  g_devListOrig[6]       = {};
static void                    *g_devListStubMem       = nullptr;

static int                      g_liveActiveDevice     = -1; // -1=Unknown, 0=KBM, 1=Controller
static bool                     g_inputDirtyRequested  = false;

// Live CFCXPlayerParamsService state
static uintptr_t                g_playerParamsPtr  = 0;
static bool                     g_vanillaCaptured  = false;
static SEnemyAimingHelper       g_vanillaAim[4]    = {};
static SFollowHelper            g_vanillaFollow[4] = {};
static SMoveInputs              g_vanillaMove[2]   = {};
static bool                     g_aimDirty         = true;
static int                      g_liveDifficulty   = -1; // 0..3 or -1 unknown
static DWORD                    g_lastServicePoll  = 0;

// Interactive "Press Button to Bind" capture state
static int                      g_captureTargetIdx = -1;
static WORD                     g_capturePrevBtns  = 0;
static BYTE                     g_capturePrevLT    = 0;
static BYTE                     g_capturePrevRT    = 0;

// ============================================================================
// Utility Helpers
// ============================================================================
static int   clamp_int(int v, int lo, int hi)     { return v < lo ? lo : (v > hi ? hi : v); }
static float clamp_flt(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static bool is_readable(uintptr_t addr, size_t size)
{
    if (addr < 0x10000u) return false;
    MEMORY_BASIC_INFORMATION mbi = {};
    if (VirtualQuery(reinterpret_cast<LPCVOID>(addr), &mbi, sizeof(mbi)) == 0)
        return false;
    if (mbi.State != MEM_COMMIT)
        return false;
    DWORD prot = mbi.Protect & 0xFFu;
    if (prot == PAGE_NOACCESS || (mbi.Protect & PAGE_GUARD))
        return false;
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
    snprintf(g_iniPath,     MAX_PATH, "%sControllerMod.ini",     g_binDir);
    snprintf(g_presetsPath, MAX_PATH, "%sControllerPresets.ini", g_binDir);
}

static void publish_runtime_pad_config()
{
    int next = 1 - g_padBufIdx.load(std::memory_order_relaxed);
    RuntimePadConfig &dst = g_padBuf[next];
    dst.remapEnabled       = g_cfg.remapEnabled;
    dst.bypassInMenus      = g_cfg.bypassInMenus;
    for (int i = 0; i < kNumInputs; ++i)
        dst.remap[i] = clamp_int(g_cfg.remap[i], -1, kNumInputs - 1);
    dst.lookSensEnabled    = g_cfg.lookSensEnabled;
    dst.lookSensMult       = clamp_flt(g_cfg.lookSensMult,  0.15f, 3.00f);
    dst.lookVertRatio      = clamp_flt(g_cfg.lookVertRatio, 0.25f, 2.00f);
    dst.lookAdsMult        = clamp_flt(g_cfg.lookAdsMult,   0.20f, 2.00f);
    dst.stickTuningEnabled = g_cfg.stickTuningEnabled;
    dst.leftDeadzone       = clamp_flt(g_cfg.leftDeadzonePct * 0.01f, 0.0f, 0.45f);
    dst.rightDeadzone      = clamp_flt(g_cfg.rightDeadzonePct * 0.01f, 0.0f, 0.45f);
    dst.rightCurveExp      = clamp_flt(g_cfg.rightCurveExp, 0.50f, 2.50f);
    dst.swapSticks         = g_cfg.swapSticks;
    dst.hairTriggers       = g_cfg.hairTriggers;
    dst.triggerThreshold   = clamp_int(g_cfg.triggerThreshold, 5, 220);
    dst.rumbleIntensityPct = clamp_int(g_cfg.rumbleIntensityPct, 0, 100);
    g_padBufIdx.store(next, std::memory_order_release);

    uint8_t wantUnlock = (g_cfg.inputSwitchMode != 0) ? 1u : 0u;
    if (g_unlockBothByte != wantUnlock)
    {
        g_unlockBothByte = wantUnlock;
        g_inputDirtyRequested = true;
    }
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
            if (ok && written == text.size())
                return true;
        }
        Sleep(10);
    }
    return false;
}

// ============================================================================
// XInput Hooks (Zero Allocation, Lock-Free, < 100 ns)
// ============================================================================
static void process_stick(SHORT rawX, SHORT rawY, float dz, float curveExp, SHORT &outX, SHORT &outY)
{
    float nx = clamp_flt(static_cast<float>(rawX) / 32767.0f, -1.0f, 1.0f);
    float ny = clamp_flt(static_cast<float>(rawY) / 32767.0f, -1.0f, 1.0f);
    float mag = std::sqrt(nx * nx + ny * ny);
    if (mag <= dz || mag < 1e-6f)
    {
        outX = 0;
        outY = 0;
        return;
    }
    float normMag = clamp_flt((mag - dz) / (1.0f - dz), 0.0f, 1.0f);
    if (std::fabs(curveExp - 1.0f) > 0.005f)
        normMag = std::pow(normMag, curveExp);
    float scale = normMag / mag;
    float fx = clamp_flt(nx * scale, -1.0f, 1.0f);
    float fy = clamp_flt(ny * scale, -1.0f, 1.0f);
    outX = static_cast<SHORT>(fx * 32767.0f);
    outY = static_cast<SHORT>(fy * 32767.0f);
}

static DWORD WINAPI Hook_XInputGetState(DWORD dwUserIndex, FC3_XINPUT_STATE *pState)
{
    PFN_XInputGetState orig = g_origXInputGet;
    if (!orig) return 1167u; // ERROR_DEVICE_NOT_CONNECTED

    DWORD res = orig(dwUserIndex, pState);
    DWORD activePort = g_activeUserIndex.load(std::memory_order_relaxed);
    if (res != ERROR_SUCCESS || !pState)
    {
        if (dwUserIndex == activePort && (GetTickCount() - g_padLastTick.load(std::memory_order_relaxed)) > 1500)
            g_padConnected.store(false, std::memory_order_relaxed);
        return res;
    }

    const FC3_XINPUT_GAMEPAD raw = pState->Gamepad;
    bool padAlive = g_padConnected.load(std::memory_order_relaxed);
    if (dwUserIndex == activePort || !padAlive)
    {
        if (dwUserIndex != activePort)
        {
            activePort = dwUserIndex;
            g_activeUserIndex.store(dwUserIndex, std::memory_order_relaxed);
        }
        g_padConnected.store(true, std::memory_order_relaxed);
        g_padLastTick.store(GetTickCount(), std::memory_order_relaxed);
        g_rawButtons.store(raw.wButtons, std::memory_order_relaxed);
        g_rawLT.store(raw.bLeftTrigger, std::memory_order_relaxed);
        g_rawRT.store(raw.bRightTrigger, std::memory_order_relaxed);
        g_rawLX.store(raw.sThumbLX, std::memory_order_relaxed);
        g_rawLY.store(raw.sThumbLY, std::memory_order_relaxed);
        g_rawRX.store(raw.sThumbRX, std::memory_order_relaxed);
        g_rawRY.store(raw.sThumbRY, std::memory_order_relaxed);
    }

    const RuntimePadConfig &rc = g_padBuf[g_padBufIdx.load(std::memory_order_acquire)];

    // Instant 1-cycle Pause/Menu check (pointer validated every frame on render thread)
    const uint8_t *pPaused = g_pPausedByte.load(std::memory_order_acquire);
    bool isPaused = (pPaused != nullptr && *pPaused != 0);
    if (dwUserIndex == activePort)
        g_livePaused.store(isPaused, std::memory_order_relaxed);

    // 1. Button & Trigger Remapping
    bool applyRemap = rc.remapEnabled && !(rc.bypassInMenus && isPaused);
    if (applyRemap)
    {
        WORD outButtons = 0;
        BYTE outLT = 0;
        BYTE outRT = 0;
        const int thresh = rc.triggerThreshold;

        for (int src = 0; src < kNumInputs; ++src)
        {
            int dst = rc.remap[src];
            if (dst < 0 || dst >= kNumInputs)
                continue;

            bool isSrcTrigger = (src == kInputLT || src == kInputRT);
            BYTE srcAnalog    = (src == kInputLT) ? raw.bLeftTrigger : ((src == kInputRT) ? raw.bRightTrigger : 0);
            bool srcPressed   = isSrcTrigger ? (srcAnalog >= thresh) : ((raw.wButtons & kInputs[src].mask) != 0);

            if (dst == kInputLT || dst == kInputRT)
            {
                BYTE val = 0;
                if (isSrcTrigger)
                {
                    if (rc.stickTuningEnabled && rc.hairTriggers)
                        val = (srcAnalog >= thresh) ? 255 : 0;
                    else
                        val = srcAnalog;
                }
                else
                {
                    val = srcPressed ? 255 : 0;
                }
                if (dst == kInputLT) { if (val > outLT) outLT = val; }
                else                 { if (val > outRT) outRT = val; }
            }
            else
            {
                if (srcPressed)
                    outButtons |= kInputs[dst].mask;
            }
        }

        pState->Gamepad.wButtons      = outButtons;
        pState->Gamepad.bLeftTrigger  = outLT;
        pState->Gamepad.bRightTrigger = outRT;
    }
    else if (rc.stickTuningEnabled && rc.hairTriggers)
    {
        pState->Gamepad.bLeftTrigger  = (raw.bLeftTrigger  >= rc.triggerThreshold) ? 255 : 0;
        pState->Gamepad.bRightTrigger = (raw.bRightTrigger >= rc.triggerThreshold) ? 255 : 0;
    }

    // 2. Stick Deadzones, Response Curve & Stick Swap
    if (rc.stickTuningEnabled)
    {
        SHORT lx = raw.sThumbLX, ly = raw.sThumbLY;
        SHORT rx = raw.sThumbRX, ry = raw.sThumbRY;
        if (rc.swapSticks && !(rc.bypassInMenus && isPaused))
        {
            std::swap(lx, rx);
            std::swap(ly, ry);
        }
        process_stick(lx, ly, rc.leftDeadzone,  1.0f,             pState->Gamepad.sThumbLX, pState->Gamepad.sThumbLY);
        process_stick(rx, ry, rc.rightDeadzone, rc.rightCurveExp, pState->Gamepad.sThumbRX, pState->Gamepad.sThumbRY);
    }

    return res;
}

static DWORD WINAPI Hook_XInputSetState(DWORD dwUserIndex, FC3_XINPUT_VIBRATION *pVibration)
{
    PFN_XInputSetState orig = g_origXInputSet;
    if (!orig) return 1167u;
    if (!pVibration) return orig(dwUserIndex, pVibration);

    const RuntimePadConfig &rc = g_padBuf[g_padBufIdx.load(std::memory_order_acquire)];
    if (rc.rumbleIntensityPct >= 100)
        return orig(dwUserIndex, pVibration);

    FC3_XINPUT_VIBRATION scaled;
    if (rc.rumbleIntensityPct <= 0)
    {
        scaled.wLeftMotorSpeed  = 0;
        scaled.wRightMotorSpeed = 0;
    }
    else
    {
        float f = static_cast<float>(rc.rumbleIntensityPct) * 0.01f;
        scaled.wLeftMotorSpeed  = static_cast<WORD>(clamp_flt(pVibration->wLeftMotorSpeed  * f, 0.0f, 65535.0f));
        scaled.wRightMotorSpeed = static_cast<WORD>(clamp_flt(pVibration->wRightMotorSpeed * f, 0.0f, 65535.0f));
    }
    return orig(dwUserIndex, &scaled);
}

// ============================================================================
// Safe PE Import Table Hooking (XINPUT1_3.dll Ordinal #2 & #3)
// ============================================================================
static bool patch_iat_slot(void **slot, void *newFn, void **outOrig)
{
    DWORD oldProt = 0;
    if (!VirtualProtect(slot, sizeof(void *), PAGE_READWRITE, &oldProt))
        return false;
    void *prev = InterlockedExchangePointer(slot, newFn);
    if (outOrig) *outOrig = prev;
    DWORD dummy = 0;
    VirtualProtect(slot, sizeof(void *), oldProt, &dummy);
    return true;
}

static void install_xinput_iat_hooks()
{
    if (g_iatHookAttempted) return;

    HMODULE hMod = GetModuleHandleA("FC3_d3d11.dll");
    bool isDx11 = (hMod != nullptr);
    if (!hMod) hMod = GetModuleHandleA("FC3.dll");
    if (!hMod) return; // Engine DLL not loaded yet; retry next frame

    g_fc3Module    = hMod;
    g_isDx11Module = isDx11;
    g_iatHookAttempted = true;

    auto *base = reinterpret_cast<uint8_t *>(hMod);
    auto *dos  = reinterpret_cast<IMAGE_DOS_HEADER *>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return;
    auto *nt = reinterpret_cast<IMAGE_NT_HEADERS32 *>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return;

    const IMAGE_DATA_DIRECTORY &impDir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (impDir.VirtualAddress == 0) return;

    auto *impDesc = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR *>(base + impDir.VirtualAddress);
    for (; impDesc->Name != 0; ++impDesc)
    {
        const char *dllName = reinterpret_cast<const char *>(base + impDesc->Name);
        if (_strnicmp(dllName, "xinput", 6) != 0)
            continue;

        auto *origThunk  = reinterpret_cast<IMAGE_THUNK_DATA32 *>(base + (impDesc->OriginalFirstThunk ? impDesc->OriginalFirstThunk : impDesc->FirstThunk));
        auto *firstThunk = reinterpret_cast<IMAGE_THUNK_DATA32 *>(base + impDesc->FirstThunk);

        for (; origThunk->u1.AddressOfData != 0; ++origThunk, ++firstThunk)
        {
            bool isGet = false, isSet = false;
            if (IMAGE_SNAP_BY_ORDINAL32(origThunk->u1.Ordinal))
            {
                WORD ord = IMAGE_ORDINAL32(origThunk->u1.Ordinal);
                if (ord == 2) isGet = true;
                else if (ord == 3) isSet = true;
            }
            else
            {
                auto *ibn = reinterpret_cast<IMAGE_IMPORT_BY_NAME *>(base + origThunk->u1.AddressOfData);
                if (strcmp(reinterpret_cast<const char *>(ibn->Name), "XInputGetState") == 0) isGet = true;
                else if (strcmp(reinterpret_cast<const char *>(ibn->Name), "XInputSetState") == 0) isSet = true;
            }

            if (isGet && !g_iatHookedGet)
            {
                void *origPtr = nullptr;
                if (patch_iat_slot(reinterpret_cast<void **>(&firstThunk->u1.Function),
                                   reinterpret_cast<void *>(&Hook_XInputGetState), &origPtr))
                {
                    g_origXInputGet = reinterpret_cast<PFN_XInputGetState>(origPtr);
                    g_iatSlotGet    = reinterpret_cast<PFN_XInputGetState *>(&firstThunk->u1.Function);
                    g_iatHookedGet  = true;
                }
            }
            else if (isSet && !g_iatHookedSet)
            {
                void *origPtr = nullptr;
                if (patch_iat_slot(reinterpret_cast<void **>(&firstThunk->u1.Function),
                                   reinterpret_cast<void *>(&Hook_XInputSetState), &origPtr))
                {
                    g_origXInputSet = reinterpret_cast<PFN_XInputSetState>(origPtr);
                    g_iatSlotSet    = reinterpret_cast<PFN_XInputSetState *>(&firstThunk->u1.Function);
                    g_iatHookedSet  = true;
                }
            }
        }
    }
}

static void uninstall_xinput_iat_hooks()
{
    if (g_iatHookedGet && g_iatSlotGet && g_origXInputGet &&
        is_readable(reinterpret_cast<uintptr_t>(g_iatSlotGet), sizeof(void *)))
    {
        patch_iat_slot(reinterpret_cast<void **>(g_iatSlotGet),
                       reinterpret_cast<void *>(g_origXInputGet), nullptr);
    }
    if (g_iatHookedSet && g_iatSlotSet && g_origXInputSet &&
        is_readable(reinterpret_cast<uintptr_t>(g_iatSlotSet), sizeof(void *)))
    {
        patch_iat_slot(reinterpret_cast<void **>(g_iatSlotSet),
                       reinterpret_cast<void *>(g_origXInputSet), nullptr);
    }
    g_iatHookedGet = false;
    g_iatHookedSet = false;
}

// ============================================================================
// Independent Controller Look Sensitivity Hook (CPadLookFilter::Filter)
// Scales ONLY Right-Stick camera look (Pad_LookLeftRight) — zero effect on
// Left-Stick movement, menus, map cursor, or Mouse!
// ============================================================================
#pragma pack(push, 1)
struct PadLookFrame
{
    float    xmm[8][4];  // +0x00 .. +0x7F : saved xmm0..xmm7
    uint32_t origEsp;    // +0x80 : original ESP at RVA 0x0111C733
    uint32_t regEbx;     // +0x84 : CPadFilter*
    uint32_t reserved1;  // +0x88
    uint32_t reserved2;  // +0x8C
};
#pragma pack(pop)

static void __cdecl on_pad_look_filter(PadLookFrame *f)
{
    if (!f) return;

    const RuntimePadConfig &cfg = g_padBuf[g_padBufIdx.load(std::memory_order_acquire)];
    if (!cfg.lookSensEnabled)
        return;

    uintptr_t padFilter = static_cast<uintptr_t>(f->regEbx);
    if (!is_readable(padFilter, 0x64))
        return;

    // Verify this PadFilter is specifically Right-Stick Camera Look (never Left-Stick movement or menus)
    uint32_t devCrc   = *reinterpret_cast<const uint32_t *>(padFilter + 0x10);
    uint32_t nameCrc  = *reinterpret_cast<const uint32_t *>(padFilter + 0x14);
    uint32_t curveCrc = *reinterpret_cast<const uint32_t *>(padFilter + 0x38);
    if (devCrc != kCrcDevicePad || nameCrc != kCrcNameRightThumb)
        return;
    if (curveCrc != kCrcCurveLookLR && curveCrc != kCrcCurveLookMounted &&
        curveCrc != kCrcCurveLookLRPs3 && curveCrc != kCrcCurveLookMntPs3)
        return;

    uintptr_t origEsp = static_cast<uintptr_t>(f->origEsp);
    if (!is_writable(origEsp + 0x14, 12))
        return;

    // Check live weapon ironsight (ADS) state from CPlayerEntity* at [origEsp + 0x1C]
    bool isAds = false;
    uintptr_t ent = *reinterpret_cast<const uintptr_t *>(origEsp + 0x1C);
    if (ent != 0 && is_readable(ent + 0x24, 4))
    {
        uintptr_t pawn = *reinterpret_cast<const uintptr_t *>(ent + 0x24);
        if (pawn != 0 && is_readable(pawn + 0x25D, 1))
            isAds = (*reinterpret_cast<const uint8_t *>(pawn + 0x25D) != 0);
    }

    float baseMult = cfg.lookSensMult * (isAds ? cfg.lookAdsMult : 1.0f);
    float xMult    = baseMult;
    float yMult    = baseMult * cfg.lookVertRatio;

    float *pOutX = reinterpret_cast<float *>(origEsp + 0x14);
    float *pOutY = reinterpret_cast<float *>(origEsp + 0x18);
    if (std::isfinite(*pOutX) && std::isfinite(xMult))
        *pOutX *= xMult;
    if (std::isfinite(*pOutY) && std::isfinite(yMult))
        *pOutY *= yMult;
}

static void install_pad_look_hook()
{
    if (g_padLookAttempted || !g_fc3Module || !g_isDx11Module)
        return;
    g_padLookAttempted = true;

    uintptr_t base   = reinterpret_cast<uintptr_t>(g_fc3Module);
    uint8_t  *target = reinterpret_cast<uint8_t *>(base + kRvaPadLookFilterOut);
    if (!is_readable(reinterpret_cast<uintptr_t>(target), 8))
        return;

    // Verify exact v1.06 DX11 signature: F3 0F 10 44 24 14 (movss xmm0, [esp+0x14])
    static const uint8_t kSig[6] = { 0xF3, 0x0F, 0x10, 0x44, 0x24, 0x14 };
    if (memcmp(target, kSig, 6) != 0)
        return;

    uint8_t *mem = reinterpret_cast<uint8_t *>(
        VirtualAlloc(nullptr, 256, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!mem)
        return;

    uint8_t *p = mem;
    *p++ = 0x9C; // pushfd
    *p++ = 0x60; // pushad (esp -= 0x24)
    // lea eax, [esp+0x24] (original ESP)
    *p++ = 0x8D; *p++ = 0x44; *p++ = 0x24; *p++ = 0x24;
    // sub esp, 0x90
    *p++ = 0x81; *p++ = 0xEC; *p++ = 0x90; *p++ = 0x00; *p++ = 0x00; *p++ = 0x00;

    // Save xmm0..xmm7
    *p++ = 0xF3; *p++ = 0x0F; *p++ = 0x7F; *p++ = 0x04; *p++ = 0x24;
    for (uint8_t i = 1; i < 8; ++i)
    {
        *p++ = 0xF3; *p++ = 0x0F; *p++ = 0x7F;
        *p++ = static_cast<uint8_t>(0x44 | (i << 3));
        *p++ = 0x24;
        *p++ = static_cast<uint8_t>(i * 0x10);
    }

    // mov [esp+0x80], eax (origEsp)
    *p++ = 0x89; *p++ = 0x84; *p++ = 0x24; *p++ = 0x80; *p++ = 0x00; *p++ = 0x00; *p++ = 0x00;
    // mov [esp+0x84], ebx (CPadFilter*)
    *p++ = 0x89; *p++ = 0x9C; *p++ = 0x24; *p++ = 0x84; *p++ = 0x00; *p++ = 0x00; *p++ = 0x00;

    // 16-byte aligned cdecl call on_pad_look_filter(PadLookFrame*)
    *p++ = 0x89; *p++ = 0xE0;                   // mov eax, esp
    *p++ = 0x89; *p++ = 0xE5;                   // mov ebp, esp
    *p++ = 0x83; *p++ = 0xE4; *p++ = 0xF0;      // and esp, -16
    *p++ = 0x83; *p++ = 0xEC; *p++ = 0x0C;      // sub esp, 12
    *p++ = 0x50;                                // push eax
    *p++ = 0xE8;                                // call on_pad_look_filter
    int32_t relCall = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&on_pad_look_filter) -
                                           (reinterpret_cast<uintptr_t>(p) + 4));
    memcpy(p, &relCall, 4); p += 4;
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

    // add esp, 0x90; popad; popfd
    *p++ = 0x81; *p++ = 0xC4; *p++ = 0x90; *p++ = 0x00; *p++ = 0x00; *p++ = 0x00;
    *p++ = 0x61;
    *p++ = 0x9D;

    // Original 6 bytes (movss xmm0, [esp+0x14]) + jmp target+6
    memcpy(p, kSig, 6); p += 6;
    *p++ = 0xE9;
    int32_t relBack = static_cast<int32_t>((reinterpret_cast<uintptr_t>(target) + 6) -
                                           (reinterpret_cast<uintptr_t>(p) + 4));
    memcpy(p, &relBack, 4); p += 4;

    FlushInstructionCache(GetCurrentProcess(), mem, 256);

    DWORD oldProt = 0;
    if (!VirtualProtect(target, 6, PAGE_EXECUTE_READWRITE, &oldProt))
    {
        VirtualFree(mem, 0, MEM_RELEASE);
        return;
    }

    memcpy(g_padLookOrig, target, 6);
    uint8_t patch[6] = { 0xE9, 0, 0, 0, 0, 0x90 };
    int32_t relHook = static_cast<int32_t>(reinterpret_cast<uintptr_t>(mem) -
                                           (reinterpret_cast<uintptr_t>(target) + 5));
    memcpy(patch + 1, &relHook, 4);
    memcpy(target, patch, 6);

    DWORD dummy = 0;
    VirtualProtect(target, 6, oldProt, &dummy);
    FlushInstructionCache(GetCurrentProcess(), target, 6);

    g_padLookTarget    = target;
    g_padLookStubMem   = mem;
    g_padLookInstalled = true;
}

static void uninstall_pad_look_hook()
{
    if (g_padLookInstalled && g_padLookTarget)
    {
        DWORD oldProt = 0;
        if (VirtualProtect(g_padLookTarget, 6, PAGE_EXECUTE_READWRITE, &oldProt))
        {
            memcpy(g_padLookTarget, g_padLookOrig, 6);
            DWORD dummy = 0;
            VirtualProtect(g_padLookTarget, 6, oldProt, &dummy);
            FlushInstructionCache(GetCurrentProcess(), g_padLookTarget, 6);
        }
        g_padLookInstalled = false;
    }
    if (g_padLookStubMem)
    {
        VirtualFree(g_padLookStubMem, 0, MEM_RELEASE);
        g_padLookStubMem = nullptr;
    }
}

// ============================================================================
// Input Device Lock Removal (+0x016611A9) & Manual UI Switching
// ============================================================================
static uintptr_t get_input_manager()
{
    if (!g_fc3Module || !g_isDx11Module) return 0;
    uintptr_t ptrAddr = reinterpret_cast<uintptr_t>(g_fc3Module) + kRvaInputManagerPtr;
    if (!is_readable(ptrAddr, 4)) return 0;
    uintptr_t im = *reinterpret_cast<const uintptr_t *>(ptrAddr);
    if (!im || !is_writable(im + 0x30, 4)) return 0;
    return im;
}

static uintptr_t get_profile_specific()
{
    if (!g_fc3Module || !g_isDx11Module) return 0;
    uintptr_t pmPtrAddr = reinterpret_cast<uintptr_t>(g_fc3Module) + kRvaProfileManagerPtr;
    if (!is_readable(pmPtrAddr, 4)) return 0;
    uintptr_t pm = *reinterpret_cast<const uintptr_t *>(pmPtrAddr);
    if (!pm || !is_readable(pm + 0x1C, 4)) return 0;
    uintptr_t active = *reinterpret_cast<const uintptr_t *>(pm + 0x1C);
    if (!active || !is_readable(active + 0x14, 4)) return 0;
    uintptr_t prof = *reinterpret_cast<const uintptr_t *>(active + 0x14);
    if (!prof || !is_writable(prof + 0xD0, 2)) return 0;
    return prof;
}

static void mark_input_device_dirty()
{
    uintptr_t im = get_input_manager();
    if (im != 0)
        *reinterpret_cast<uint8_t *>(im + 0x32) = 1;
}

static bool set_game_input_device(bool useGamepad)
{
    uintptr_t im = get_input_manager();
    if (im == 0) return false;

    uint8_t val = useGamepad ? 1u : 0u;
    uintptr_t prof = get_profile_specific();
    if (prof != 0)
    {
        *reinterpret_cast<uint8_t *>(prof + 0xD0) = val; // UseGamePad
        *reinterpret_cast<uint8_t *>(prof + 0xD1) = 1u;  // GamepadAnswered
    }
    *reinterpret_cast<uint8_t *>(im + 0x31) = val;       // m_wantUseGamepad
    *reinterpret_cast<uint8_t *>(im + 0x32) = 1u;        // m_deviceDirty -> triggers UpdateActiveDevice next frame
    return true;
}

static int read_live_input_device()
{
    uintptr_t im = get_input_manager();
    if (im != 0)
        return (*reinterpret_cast<const uint8_t *>(im + 0x30) != 0) ? 1 : 0;
    if (!g_fc3Module || !g_isDx11Module) return -1;
    uintptr_t gAddr = reinterpret_cast<uintptr_t>(g_fc3Module) + kRvaIsGamepadActive;
    if (!is_readable(gAddr, 4)) return -1;
    return (*reinterpret_cast<const uint32_t *>(gAddr) != 0) ? 1 : 0;
}

static void install_input_unlock_hooks()
{
    if (g_inputUnlockAttempted || !g_fc3Module || !g_isDx11Module)
        return;
    g_inputUnlockAttempted = true;

    uintptr_t base = reinterpret_cast<uintptr_t>(g_fc3Module);

    // Verify 3 relocation-free DX11 v1.06 code signatures before patching
    static const uint8_t kSigDevList[6]  = { 0x8D, 0x4C, 0x24, 0x14, 0x3B, 0xC1 };
    static const uint8_t kSigDirty[7]    = { 0x38, 0x5F, 0x32, 0x75, 0x08, 0x3A, 0xCB };
    static const uint8_t kSigApplyPad[6] = { 0x8A, 0x88, 0xD0, 0x00, 0x00, 0x00 };

    uint8_t *tDevList = reinterpret_cast<uint8_t *>(base + kRvaDeviceListCopy);
    uint8_t *tDirty   = reinterpret_cast<uint8_t *>(base + kRvaInputMgrDirtySig);
    uint8_t *tApply   = reinterpret_cast<uint8_t *>(base + kRvaApplyUsePadSig);

    if (!is_readable(reinterpret_cast<uintptr_t>(tDevList), 6) ||
        !is_readable(reinterpret_cast<uintptr_t>(tDirty),   7) ||
        !is_readable(reinterpret_cast<uintptr_t>(tApply),   6))
        return;

    if (memcmp(tDevList, kSigDevList,  6) != 0 ||
        memcmp(tDirty,   kSigDirty,    7) != 0 ||
        memcmp(tApply,   kSigApplyPad, 6) != 0)
        return;

    // Hook: CInputManager::UpdateActiveDevice (+0x016611A9, 6 bytes)
    // Replaces [kb, pad] or [kb, mouse] with [kb, mouse, pad] when g_unlockBothByte != 0.
    {
        uint8_t *mem = reinterpret_cast<uint8_t *>(
            VirtualAlloc(nullptr, 128, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        if (mem)
        {
            uint8_t *p = mem;
            uint32_t flagAddr = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_unlockBothByte));
            uint32_t vecAddr  = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&g_allDevicesVec));

            // cmp byte ptr [g_unlockBothByte], 0
            *p++ = 0x80; *p++ = 0x3D;
            memcpy(p, &flagAddr, 4); p += 4;
            *p++ = 0x00;

            // je .vanilla
            *p++ = 0x74;
            uint8_t *jVanilla = p++;

            // mov ecx, &g_allDevicesVec
            *p++ = 0xB9;
            memcpy(p, &vecAddr, 4); p += 4;

            // jmp .do_cmp
            *p++ = 0xEB;
            uint8_t *jDoCmp = p++;

            // .vanilla: lea ecx, [esp+0x14]
            uint8_t *lblVanilla = p;
            *jVanilla = static_cast<uint8_t>(lblVanilla - (jVanilla + 1));
            *p++ = 0x8D; *p++ = 0x4C; *p++ = 0x24; *p++ = 0x14;

            // .do_cmp: cmp eax, ecx; jmp target + 6
            uint8_t *lblDoCmp = p;
            *jDoCmp = static_cast<uint8_t>(lblDoCmp - (jDoCmp + 1));
            *p++ = 0x3B; *p++ = 0xC1;
            *p++ = 0xE9;
            int32_t relBack = static_cast<int32_t>((reinterpret_cast<uintptr_t>(tDevList) + 6) -
                                                   (reinterpret_cast<uintptr_t>(p) + 4));
            memcpy(p, &relBack, 4); p += 4;

            FlushInstructionCache(GetCurrentProcess(), mem, 128);

            DWORD oldProt = 0;
            if (VirtualProtect(tDevList, 6, PAGE_EXECUTE_READWRITE, &oldProt))
            {
                memcpy(g_devListOrig, tDevList, 6);
                uint8_t patch[6] = { 0xE9, 0, 0, 0, 0, 0x90 };
                int32_t relHook = static_cast<int32_t>(reinterpret_cast<uintptr_t>(mem) -
                                                       (reinterpret_cast<uintptr_t>(tDevList) + 5));
                memcpy(patch + 1, &relHook, 4);
                memcpy(tDevList, patch, 6);
                DWORD dummy = 0;
                VirtualProtect(tDevList, 6, oldProt, &dummy);
                FlushInstructionCache(GetCurrentProcess(), tDevList, 6);

                g_devListTarget        = tDevList;
                g_devListStubMem       = mem;
                g_devListHookInstalled = true;
                g_inputDirtyRequested  = true;
            }
            else
            {
                VirtualFree(mem, 0, MEM_RELEASE);
            }
        }
    }
}

static void uninstall_input_unlock_hooks()
{
    g_unlockBothByte = 0;
    if (g_devListHookInstalled && g_devListTarget)
    {
        DWORD oldProt = 0;
        if (VirtualProtect(g_devListTarget, 6, PAGE_EXECUTE_READWRITE, &oldProt))
        {
            memcpy(g_devListTarget, g_devListOrig, 6);
            DWORD dummy = 0;
            VirtualProtect(g_devListTarget, 6, oldProt, &dummy);
            FlushInstructionCache(GetCurrentProcess(), g_devListTarget, 6);
        }
        g_devListHookInstalled = false;
        mark_input_device_dirty();
    }
    if (g_devListStubMem)
    {
        VirtualFree(g_devListStubMem, 0, MEM_RELEASE);
        g_devListStubMem = nullptr;
    }
}

static void sync_input_device_state()
{
    uint8_t wantUnlock = (g_cfg.inputSwitchMode != 0) ? 1u : 0u;
    if (g_unlockBothByte != wantUnlock)
    {
        g_unlockBothByte = wantUnlock;
        g_inputDirtyRequested = true;
    }

    if (g_inputDirtyRequested)
    {
        if (get_input_manager() != 0)
        {
            mark_input_device_dirty();
            g_inputDirtyRequested = false;
        }
    }

    g_liveActiveDevice = read_live_input_device();
}

// ============================================================================
// Live CFCXPlayerParamsService & Pause/Difficulty Resolution (DX11 v1.06)
// ============================================================================
static void update_pause_pointer()
{
    if (!g_fc3Module || !g_isDx11Module)
    {
        g_pPausedByte.store(nullptr, std::memory_order_release);
        return;
    }
    uintptr_t base = reinterpret_cast<uintptr_t>(g_fc3Module);
    uintptr_t clockPtrAddr = base + kRvaGameClock;
    if (!is_readable(clockPtrAddr, 4))
    {
        g_pPausedByte.store(nullptr, std::memory_order_release);
        return;
    }
    uintptr_t clockObj = *reinterpret_cast<const uintptr_t *>(clockPtrAddr);
    if (clockObj && is_readable(clockObj + 0x58, 1))
        g_pPausedByte.store(reinterpret_cast<const uint8_t *>(clockObj + 0x58), std::memory_order_release);
    else
        g_pPausedByte.store(nullptr, std::memory_order_release);
}

static uintptr_t find_player_params_service(int &outDifficulty)
{
    outDifficulty = -1;
    if (!g_fc3Module || !g_isDx11Module) return 0;

    uintptr_t base = reinterpret_cast<uintptr_t>(g_fc3Module);
    if (!is_readable(base + kRvaServiceRoot, 4)) return 0;
    uintptr_t root = *reinterpret_cast<const uintptr_t *>(base + kRvaServiceRoot);
    if (!root || !is_readable(root + 0x68, 8)) return 0;
    if (*reinterpret_cast<const uint8_t *>(root + 0x6C) == 0) return 0;

    uintptr_t svcMgr = *reinterpret_cast<const uintptr_t *>(root + 0x68);
    if (!svcMgr || !is_readable(svcMgr + 0x08, 8)) return 0;

    uintptr_t arrPtr = *reinterpret_cast<const uintptr_t *>(svcMgr + 0x08);
    uint32_t  count  = *reinterpret_cast<const uint32_t *>(svcMgr + 0x0C);
    if (!arrPtr || count == 0 || count > 4096) return 0;
    if (!is_readable(arrPtr, count * sizeof(uintptr_t))) return 0;

    const auto *arr = reinterpret_cast<const uintptr_t *>(arrPtr);

    // Read active difficulty (0=Adventurer/Easy, 1=Survivor/Normal, 2=Warrior, 3=Master)
    if (is_readable(base + kRvaDifficultyIdx, 4))
    {
        uint32_t diffIdx = *reinterpret_cast<const uint32_t *>(base + kRvaDifficultyIdx);
        if (diffIdx < count && arr[diffIdx] != 0 && is_readable(arr[diffIdx] + 0x50, 8))
        {
            int32_t ov  = *reinterpret_cast<const int32_t *>(arr[diffIdx] + 0x54);
            int32_t raw = *reinterpret_cast<const int32_t *>(arr[diffIdx] + 0x50);
            int32_t d   = (ov >= 0) ? ov : raw;
            if (d >= 0 && d <= 3) outDifficulty = d;
        }
    }

    // Locate CFCXPlayerParamsService by exact vtable match
    const uintptr_t expectedVtbl = base + kRvaPlayerParamsVtbl;
    for (uint32_t i = 0; i < count; ++i)
    {
        uintptr_t svc = arr[i];
        if (!svc || !is_readable(svc, 0x438)) continue;
        if (*reinterpret_cast<const uintptr_t *>(svc) == expectedVtbl)
        {
            // Sanity-verify key floats before trusting pointer
            const auto *aim = reinterpret_cast<const SEnemyAimingHelper *>(svc + kOffEnemyAimingHelpers);
            const auto *fol = reinterpret_cast<const SFollowHelper *>(svc + kOffFollowHelpers);
            if (std::isfinite(aim[0].fCylinderRadius) && aim[0].fCylinderRadius >= 0.0f && aim[0].fCylinderRadius <= 25.0f &&
                std::isfinite(fol[0].fMaxDistForInfluence) && fol[0].fMaxDistForInfluence >= 0.0f && fol[0].fMaxDistForInfluence <= 1000.0f)
            {
                return svc;
            }
        }
    }
    return 0;
}

static void apply_aim_assist_to_memory(uintptr_t svc)
{
    if (!svc || !g_vanillaCaptured || !is_writable(svc + kOffEnemyAimingHelpers, 0x3E8))
        return;

    auto *aimArr  = reinterpret_cast<SEnemyAimingHelper *>(svc + kOffEnemyAimingHelpers);
    auto *folArr  = reinterpret_cast<SFollowHelper *>(svc + kOffFollowHelpers);
    auto *moveArr = reinterpret_cast<SMoveInputs *>(svc + kOffMoveInputs);

    if (!g_cfg.aimEnabled)
    {
        memcpy(aimArr, g_vanillaAim,    sizeof(g_vanillaAim));
        memcpy(folArr, g_vanillaFollow, sizeof(g_vanillaFollow));
    }
    else
    {
        for (int d = 0; d < 4; ++d)
        {
            // Baseline: Normal (index 1) when unified across all difficulties, or each difficulty's own vanilla baseline
            const SEnemyAimingHelper &baseAim = g_cfg.aimApplyAllDiff ? g_vanillaAim[1]    : g_vanillaAim[d];
            const SFollowHelper      &baseFol = g_cfg.aimApplyAllDiff ? g_vanillaFollow[1] : g_vanillaFollow[d];

            SEnemyAimingHelper a = baseAim;
            if (!g_cfg.snapEnabled || g_cfg.snapStrength <= 0.001f)
            {
                a.fCylinderRadius                              = 0.0f;
                a.fCylinderRadiusFactor                        = 0.0f;
                a.fCylinderHeight                              = 0.0f;
                a.fCylinderHeightFactor                        = 0.0f;
                a.fCoverCylinderRadiusMultiplier               = 0.0f;
                a.fCoverCylinderHeightMultiplier               = 0.0f;
                a.fAnimalCylinderRadiusMultiplier              = 0.0f;
                a.fAnimalCylinderHeightMultiplier              = 0.0f;
                a.fLockOnFollowTime                            = 0.0f;
                a.fLockOnFadeOutTime                           = 0.0f;
                a.fLockOnHeadRadius                            = 0.0f;
                a.fLockOnRadiusFactor                          = 0.0f;
                a.fLockOnHeightFactor                          = 0.0f;
                a.fShootCorrectionHelperStrengthMultiplier     = 0.0f;
                a.fShootCorrectionHelperCylinderMultiplier     = 0.0f;
                a.fShootCorrectionHelperAnimalVerticalStrength = 0.0f;
                a.fShootCorrectionHelperPawnVerticalStrength   = 0.0f;
            }
            else
            {
                float z = clamp_flt(g_cfg.snapZoneScale, 0.0f, 2.5f);
                float s = clamp_flt(g_cfg.snapStrength,  0.0f, 2.5f);
                a.fCylinderRadius                              = baseAim.fCylinderRadius * z;
                a.fCylinderRadiusFactor                        = baseAim.fCylinderRadiusFactor * z;
                a.fCylinderHeight                              = baseAim.fCylinderHeight * z;
                a.fCylinderHeightFactor                        = baseAim.fCylinderHeightFactor * z;
                a.fLockOnRadiusFactor                          = baseAim.fLockOnRadiusFactor * z;
                a.fLockOnHeightFactor                          = baseAim.fLockOnHeightFactor * z;
                a.fLockOnFollowTime                            = clamp_flt(g_cfg.snapFollowTime, 0.0f, 2.0f);
                a.fLockOnFadeOutTime                           = clamp_flt(g_cfg.snapFadeOutTime, 0.0f, 2.0f);
                float strBase = (baseAim.fShootCorrectionHelperStrengthMultiplier > 0.01f)
                                ? baseAim.fShootCorrectionHelperStrengthMultiplier : 1.0f;
                float vBase   = (baseAim.fShootCorrectionHelperPawnVerticalStrength > 0.001f)
                                ? baseAim.fShootCorrectionHelperPawnVerticalStrength : 0.01f;
                a.fShootCorrectionHelperStrengthMultiplier     = strBase * s;
                a.fShootCorrectionHelperCylinderMultiplier     = baseAim.fShootCorrectionHelperCylinderMultiplier * z;
                a.fShootCorrectionHelperPawnVerticalStrength   = vBase * s;
                a.fShootCorrectionHelperAnimalVerticalStrength = vBase * s;
            }
            aimArr[d] = a;

            SFollowHelper f = baseFol;
            bool hasTracking = (g_cfg.followStrength > 0.001f);
            bool hasSlowdown = (g_cfg.rightStickSlowdown && g_cfg.slowdownStrength > 0.001f);
            if (!g_cfg.followEnabled || (!hasTracking && !hasSlowdown))
            {
                f.fMaxYawIntensity            = 0.0f;
                f.fMaxPitchIntensity          = 0.0f;
                f.bUseRightStickAssist        = 0u;
                f.fYawRightStickAssist        = 0.0f;
                f.fPitchRightStickAssist      = 0.0f;
                f.fMaxDistForInfluence        = 0.0f;
                f.fMaxDistForMaxInfluence     = 0.0f;
                f.fMaxDistForRightStickAssist = 0.0f;
            }
            else
            {
                float fs   = hasTracking ? clamp_flt(g_cfg.followStrength, 0.0f, 2.5f) : 0.0f;
                float sls  = hasSlowdown ? clamp_flt(g_cfg.slowdownStrength, 0.0f, 2.5f) : 0.0f;
                float rng  = clamp_flt(g_cfg.assistMaxRange, 5.0f, 300.0f);
                f.fMaxYawIntensity            = baseFol.fMaxYawIntensity   * fs;
                f.fMaxPitchIntensity          = baseFol.fMaxPitchIntensity * fs;
                f.bUseRightStickAssist        = hasSlowdown ? 1u : 0u;
                f.fYawRightStickAssist        = hasSlowdown ? (baseFol.fYawRightStickAssist   * sls) : 0.0f;
                f.fPitchRightStickAssist      = hasSlowdown ? (baseFol.fPitchRightStickAssist * sls) : 0.0f;
                f.fMaxDistForInfluence        = rng;
                f.fMaxDistForMaxInfluence     = rng * 0.67f;
                f.fMaxDistForRightStickAssist = rng * 0.85f;
            }
            folArr[d] = f;
        }
    }

    if (!g_cfg.overrideStickAccel)
    {
        memcpy(moveArr, g_vanillaMove, sizeof(g_vanillaMove));
    }
    else
    {
        for (int p = 0; p < 2; ++p)
        {
            moveArr[p].fStickXAxisAccelFactor          = g_cfg.stickAccel;
            moveArr[p].fStickYAxisAccelFactor          = g_cfg.stickAccel;
            moveArr[p].fStickXAxisDecelFactor          = g_cfg.stickDecel;
            moveArr[p].fStickYAxisDecelFactor          = g_cfg.stickDecel;
            moveArr[p].fStickXAxisAccelFactorIronSight = g_cfg.adsStickAccel;
            moveArr[p].fStickYAxisAccelFactorIronSight = g_cfg.adsStickAccel;
            moveArr[p].fStickXAxisDecelFactorIronSight = g_cfg.adsStickDecel;
            moveArr[p].fStickYAxisDecelFactorIronSight = g_cfg.adsStickDecel;
            moveArr[p].bEnableIronsightAccel           = g_cfg.enableAdsAccel ? 1u : 0u;
        }
    }

    g_aimDirty = false;
}

static void restore_vanilla_memory_on_exit()
{
    if (!g_playerParamsPtr || !g_vanillaCaptured) return;
    if (!is_writable(g_playerParamsPtr + kOffEnemyAimingHelpers, 0x3E8)) return;
    memcpy(reinterpret_cast<void *>(g_playerParamsPtr + kOffEnemyAimingHelpers), g_vanillaAim,    sizeof(g_vanillaAim));
    memcpy(reinterpret_cast<void *>(g_playerParamsPtr + kOffFollowHelpers),      g_vanillaFollow, sizeof(g_vanillaFollow));
    memcpy(reinterpret_cast<void *>(g_playerParamsPtr + kOffMoveInputs),         g_vanillaMove,   sizeof(g_vanillaMove));
}

// ============================================================================
// INI Serialization (ControllerMod.ini + ControllerPresets.ini)
// ============================================================================
static std::string serialize_config_body(const ControllerConfig &c)
{
    char buf[2048];
    int n = snprintf(buf, sizeof(buf),
        "InputSwitchMode=%d\r\n"
        "AimEnabled=%d\r\n"
        "AimApplyAllDiff=%d\r\n"
        "SnapEnabled=%d\r\n"
        "SnapStrength=%.3f\r\n"
        "SnapZoneScale=%.3f\r\n"
        "SnapFollowTime=%.3f\r\n"
        "SnapFadeOutTime=%.3f\r\n"
        "FollowEnabled=%d\r\n"
        "FollowStrength=%.3f\r\n"
        "RightStickSlowdown=%d\r\n"
        "SlowdownStrength=%.3f\r\n"
        "AssistMaxRange=%.1f\r\n"
        "OverrideStickAccel=%d\r\n"
        "StickAccel=%.2f\r\n"
        "StickDecel=%.2f\r\n"
        "AdsStickAccel=%.2f\r\n"
        "AdsStickDecel=%.2f\r\n"
        "EnableAdsAccel=%d\r\n"
        "RemapEnabled=%d\r\n"
        "BypassInMenus=%d\r\n"
        "LookSensEnabled=%d\r\n"
        "LookSensMult=%.2f\r\n"
        "LookVertRatio=%.2f\r\n"
        "LookAdsMult=%.2f\r\n"
        "StickTuningEnabled=%d\r\n"
        "LeftDeadzonePct=%.1f\r\n"
        "RightDeadzonePct=%.1f\r\n"
        "RightCurveExp=%.2f\r\n"
        "SwapSticks=%d\r\n"
        "HairTriggers=%d\r\n"
        "TriggerThreshold=%d\r\n"
        "RumbleIntensityPct=%d\r\n",
        c.inputSwitchMode,
        c.aimEnabled ? 1 : 0,
        c.aimApplyAllDiff ? 1 : 0,
        c.snapEnabled ? 1 : 0,
        c.snapStrength, c.snapZoneScale, c.snapFollowTime, c.snapFadeOutTime,
        c.followEnabled ? 1 : 0,
        c.followStrength,
        c.rightStickSlowdown ? 1 : 0,
        c.slowdownStrength, c.assistMaxRange,
        c.overrideStickAccel ? 1 : 0,
        c.stickAccel, c.stickDecel, c.adsStickAccel, c.adsStickDecel,
        c.enableAdsAccel ? 1 : 0,
        c.remapEnabled ? 1 : 0,
        c.bypassInMenus ? 1 : 0,
        c.lookSensEnabled ? 1 : 0,
        c.lookSensMult, c.lookVertRatio, c.lookAdsMult,
        c.stickTuningEnabled ? 1 : 0,
        c.leftDeadzonePct, c.rightDeadzonePct, c.rightCurveExp,
        c.swapSticks ? 1 : 0,
        c.hairTriggers ? 1 : 0,
        c.triggerThreshold,
        c.rumbleIntensityPct);

    std::string out(buf, n > 0 ? n : 0);
    for (int i = 0; i < kNumInputs; ++i)
    {
        char line[64];
        snprintf(line, sizeof(line), "%s=%d\r\n", kInputs[i].iniKey, c.remap[i]);
        out += line;
    }
    return out;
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

static void read_config_section(const char *path, const char *sec, ControllerConfig &c)
{
    int rawInputMode     = static_cast<int>(GetPrivateProfileIntA(sec, "InputSwitchMode", c.inputSwitchMode, path));
    c.inputSwitchMode    = (rawInputMode != 0) ? 1 : 0;
    c.aimEnabled         = GetPrivateProfileIntA(sec, "AimEnabled",         c.aimEnabled ? 1 : 0, path) != 0;
    c.aimApplyAllDiff    = GetPrivateProfileIntA(sec, "AimApplyAllDiff",    c.aimApplyAllDiff ? 1 : 0, path) != 0;
    c.snapEnabled        = GetPrivateProfileIntA(sec, "SnapEnabled",        c.snapEnabled ? 1 : 0, path) != 0;
    c.snapStrength       = clamp_flt(read_ini_flt(path, sec, "SnapStrength",    c.snapStrength),    0.0f, 2.0f);
    c.snapZoneScale      = clamp_flt(read_ini_flt(path, sec, "SnapZoneScale",   c.snapZoneScale),   0.0f, 2.0f);
    c.snapFollowTime     = clamp_flt(read_ini_flt(path, sec, "SnapFollowTime",  c.snapFollowTime),  0.0f, 1.5f);
    c.snapFadeOutTime    = clamp_flt(read_ini_flt(path, sec, "SnapFadeOutTime", c.snapFadeOutTime), 0.0f, 1.5f);

    c.followEnabled      = GetPrivateProfileIntA(sec, "FollowEnabled",      c.followEnabled ? 1 : 0, path) != 0;
    c.followStrength     = clamp_flt(read_ini_flt(path, sec, "FollowStrength",   c.followStrength),   0.0f, 2.0f);
    c.rightStickSlowdown = GetPrivateProfileIntA(sec, "RightStickSlowdown", c.rightStickSlowdown ? 1 : 0, path) != 0;
    c.slowdownStrength   = clamp_flt(read_ini_flt(path, sec, "SlowdownStrength", c.slowdownStrength), 0.0f, 2.0f);
    c.assistMaxRange     = clamp_flt(read_ini_flt(path, sec, "AssistMaxRange",   c.assistMaxRange),   5.0f, 300.0f);

    c.overrideStickAccel = GetPrivateProfileIntA(sec, "OverrideStickAccel", c.overrideStickAccel ? 1 : 0, path) != 0;
    c.stickAccel         = clamp_flt(read_ini_flt(path, sec, "StickAccel",    c.stickAccel),    1.0f, 20.0f);
    c.stickDecel         = clamp_flt(read_ini_flt(path, sec, "StickDecel",    c.stickDecel),    5.0f, 35.0f);
    c.adsStickAccel      = clamp_flt(read_ini_flt(path, sec, "AdsStickAccel", c.adsStickAccel), 1.0f, 15.0f);
    c.adsStickDecel      = clamp_flt(read_ini_flt(path, sec, "AdsStickDecel", c.adsStickDecel), 2.0f, 25.0f);
    c.enableAdsAccel     = GetPrivateProfileIntA(sec, "EnableAdsAccel", c.enableAdsAccel ? 1 : 0, path) != 0;

    c.remapEnabled       = GetPrivateProfileIntA(sec, "RemapEnabled",  c.remapEnabled ? 1 : 0, path) != 0;
    c.bypassInMenus      = GetPrivateProfileIntA(sec, "BypassInMenus", c.bypassInMenus ? 1 : 0, path) != 0;
    bool legacyBlkDpad   = GetPrivateProfileIntA(sec, "BlockDpadDown", 0, path) != 0;

    c.lookSensEnabled    = GetPrivateProfileIntA(sec, "LookSensEnabled", c.lookSensEnabled ? 1 : 0, path) != 0;
    c.lookSensMult       = clamp_flt(read_ini_flt(path, sec, "LookSensMult",  c.lookSensMult),  0.15f, 3.00f);
    c.lookVertRatio      = clamp_flt(read_ini_flt(path, sec, "LookVertRatio", c.lookVertRatio), 0.25f, 2.00f);
    c.lookAdsMult        = clamp_flt(read_ini_flt(path, sec, "LookAdsMult",   c.lookAdsMult),   0.20f, 2.00f);

    c.stickTuningEnabled = GetPrivateProfileIntA(sec, "StickTuningEnabled", c.stickTuningEnabled ? 1 : 0, path) != 0;
    c.leftDeadzonePct    = clamp_flt(read_ini_flt(path, sec, "LeftDeadzonePct",  c.leftDeadzonePct),  0.0f, 40.0f);
    c.rightDeadzonePct   = clamp_flt(read_ini_flt(path, sec, "RightDeadzonePct", c.rightDeadzonePct), 0.0f, 40.0f);
    c.rightCurveExp      = clamp_flt(read_ini_flt(path, sec, "RightCurveExp",    c.rightCurveExp),    0.6f, 2.5f);
    c.swapSticks         = GetPrivateProfileIntA(sec, "SwapSticks",       c.swapSticks ? 1 : 0, path) != 0;
    c.hairTriggers       = GetPrivateProfileIntA(sec, "HairTriggers",     c.hairTriggers ? 1 : 0, path) != 0;
    c.triggerThreshold   = clamp_int(static_cast<int>(GetPrivateProfileIntA(sec, "TriggerThreshold",   c.triggerThreshold,   path)), 5, 220);
    c.rumbleIntensityPct = clamp_int(static_cast<int>(GetPrivateProfileIntA(sec, "RumbleIntensityPct", c.rumbleIntensityPct, path)), 0, 100);

    for (int i = 0; i < kNumInputs; ++i)
    {
        int defMap = i;
        int val = static_cast<int>(GetPrivateProfileIntA(sec, kInputs[i].iniKey, defMap, path));
        c.remap[i] = clamp_int(val, -1, kNumInputs - 1);
    }
    if (legacyBlkDpad && c.remap[kInputDpadDown] == kInputDpadDown)
        c.remap[kInputDpadDown] = -1;
}

static void save_config_to_ini(const char *msg = nullptr)
{
    std::string text =
        "; Far Cry 3 - Controller & Aim Assist Control (v1.2)\r\n"
        "; Auto-saved by FC3_WeatherMod_Controller.addon\r\n"
        "[Controller]\r\n" +
        serialize_config_body(g_cfg);

    if (write_text_safe(g_iniPath, text))
    {
        if (msg) snprintf(g_statusMsg, sizeof(g_statusMsg), "%s", msg);
    }
    else
    {
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Warning: could not write ControllerMod.ini");
    }
}

static void load_config_from_ini()
{
    g_cfg = ControllerConfig{};
    if (GetFileAttributesA(g_iniPath) != INVALID_FILE_ATTRIBUTES)
        read_config_section(g_iniPath, "Controller", g_cfg);
    publish_runtime_pad_config();
    g_aimDirty = true;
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

static void load_custom_profiles()
{
    g_customAimPresets.clear();
    g_customLayoutPresets.clear();
    if (GetFileAttributesA(g_presetsPath) != INVALID_FILE_ATTRIBUTES)
    {
        std::vector<char> secBuf(32768, 0);
        DWORD len = GetPrivateProfileSectionNamesA(secBuf.data(), static_cast<DWORD>(secBuf.size()), g_presetsPath);
        const char *p = secBuf.data();
        while (len > 0 && *p)
        {
            std::string sec(p);
            bool isAim    = (_strnicmp(p, "Aim:", 4) == 0);
            bool isLayout = (_strnicmp(p, "Layout:", 7) == 0);
            bool isLegacy = (!isAim && !isLayout);

            if (isAim || isLegacy)
            {
                CustomAimPreset ca;
                ca.name               = isAim ? sec.substr(4) : sec;
                ca.aimEnabled         = GetPrivateProfileIntA(p, "AimEnabled",         1, g_presetsPath) != 0;
                ca.aimApplyAllDiff    = GetPrivateProfileIntA(p, "AimApplyAllDiff",    1, g_presetsPath) != 0;
                ca.snapEnabled        = GetPrivateProfileIntA(p, "SnapEnabled",        1, g_presetsPath) != 0;
                ca.snapStrength       = clamp_flt(read_ini_flt(g_presetsPath, p, "SnapStrength",    1.00f), 0.0f, 2.0f);
                ca.snapZoneScale      = clamp_flt(read_ini_flt(g_presetsPath, p, "SnapZoneScale",   1.00f), 0.0f, 2.0f);
                ca.snapFollowTime     = clamp_flt(read_ini_flt(g_presetsPath, p, "SnapFollowTime",  0.00f), 0.0f, 1.5f);
                ca.snapFadeOutTime    = clamp_flt(read_ini_flt(g_presetsPath, p, "SnapFadeOutTime", 0.20f), 0.0f, 1.5f);
                ca.followEnabled      = GetPrivateProfileIntA(p, "FollowEnabled",      1, g_presetsPath) != 0;
                ca.followStrength     = clamp_flt(read_ini_flt(g_presetsPath, p, "FollowStrength",   1.00f), 0.0f, 2.0f);
                ca.rightStickSlowdown = GetPrivateProfileIntA(p, "RightStickSlowdown", 1, g_presetsPath) != 0;
                ca.slowdownStrength   = clamp_flt(read_ini_flt(g_presetsPath, p, "SlowdownStrength", 1.00f), 0.0f, 2.0f);
                ca.assistMaxRange     = clamp_flt(read_ini_flt(g_presetsPath, p, "AssistMaxRange",   30.0f), 5.0f, 300.0f);
                if (!ca.name.empty()) g_customAimPresets.push_back(ca);
            }
            if (isLayout || isLegacy)
            {
                CustomLayoutPreset cl;
                cl.name          = isLayout ? sec.substr(7) : sec;
                cl.remapEnabled  = GetPrivateProfileIntA(p, "RemapEnabled",  1, g_presetsPath) != 0;
                cl.bypassInMenus = GetPrivateProfileIntA(p, "BypassInMenus", 1, g_presetsPath) != 0;
                bool legacyBlk   = GetPrivateProfileIntA(p, "BlockDpadDown", 0, g_presetsPath) != 0;
                for (int i = 0; i < kNumInputs; ++i)
                {
                    int val = static_cast<int>(GetPrivateProfileIntA(p, kInputs[i].iniKey, i, g_presetsPath));
                    cl.remap[i] = clamp_int(val, -1, kNumInputs - 1);
                }
                if (legacyBlk && cl.remap[kInputDpadDown] == kInputDpadDown)
                    cl.remap[kInputDpadDown] = -1;
                if (!cl.name.empty()) g_customLayoutPresets.push_back(cl);
            }
            p += sec.size() + 1;
        }
    }

    // Sync dropdown selections to match currently loaded ControllerMod.ini
    g_selectedAimPreset = 0;
    if (g_cfg.aimEnabled)
    {
        bool matched = false;
        if (!g_cfg.snapEnabled && !g_cfg.followEnabled) { g_selectedAimPreset = 1; matched = true; }
        else if (!g_cfg.snapEnabled && g_cfg.followEnabled && std::fabs(g_cfg.followStrength - 1.0f) < 0.02f && g_cfg.rightStickSlowdown) { g_selectedAimPreset = 2; matched = true; }
        else if (g_cfg.snapEnabled && std::fabs(g_cfg.snapStrength - 0.50f) < 0.02f && std::fabs(g_cfg.followStrength - 0.65f) < 0.02f) { g_selectedAimPreset = 3; matched = true; }
        else if (g_cfg.snapEnabled && std::fabs(g_cfg.snapStrength - 1.00f) < 0.02f && std::fabs(g_cfg.snapZoneScale - 1.00f) < 0.02f && std::fabs(g_cfg.followStrength - 1.00f) < 0.02f) { g_selectedAimPreset = 4; matched = true; }
        else if (g_cfg.snapEnabled && std::fabs(g_cfg.snapStrength - 1.25f) < 0.02f && std::fabs(g_cfg.snapZoneScale - 1.50f) < 0.02f) { g_selectedAimPreset = 5; matched = true; }

        if (!matched)
        {
            for (int i = 0; i < static_cast<int>(g_customAimPresets.size()); ++i)
            {
                const auto &ca = g_customAimPresets[i];
                if (ca.aimEnabled == g_cfg.aimEnabled &&
                    ca.snapEnabled == g_cfg.snapEnabled &&
                    std::fabs(ca.snapStrength - g_cfg.snapStrength) < 0.02f &&
                    std::fabs(ca.snapZoneScale - g_cfg.snapZoneScale) < 0.02f &&
                    ca.followEnabled == g_cfg.followEnabled &&
                    std::fabs(ca.followStrength - g_cfg.followStrength) < 0.02f &&
                    ca.rightStickSlowdown == g_cfg.rightStickSlowdown &&
                    std::fabs(ca.slowdownStrength - g_cfg.slowdownStrength) < 0.02f &&
                    std::fabs(ca.assistMaxRange - g_cfg.assistMaxRange) < 0.5f)
                {
                    g_selectedAimPreset = kNumBuiltInAimPresets + i;
                    break;
                }
            }
        }
    }

    auto matches_map = [](const int a[kNumInputs], const int b[kNumInputs]) {
        for (int i = 0; i < kNumInputs; ++i)
            if (a[i] != b[i]) return false;
        return true;
    };
    const int kMapDef[kNumInputs]    = { 0,1,2,3,4,5,6,7,8,9,10, 11,12,13,14,15 };
    const int kMapDefBlk[kNumInputs] = { 0,1,2,3,4,5,6,7,8,9,10, -1,12,13,14,15 };
    const int kMapTac[kNumInputs]    = { 0,9,2,3,4,5,6,7,8,1,10, 11,12,13,14,15 };
    const int kMapTacBlk[kNumInputs] = { 0,9,2,3,4,5,6,7,8,1,10, -1,12,13,14,15 };
    const int kMapCls[kNumInputs]    = { 0,1,2,3,6,7,4,5,8,9,10, 11,12,13,14,15 };
    const int kMapBmp[kNumInputs]    = { 4,1,2,3,0,5,6,7,8,9,10, 11,12,13,14,15 };
    g_selectedLayoutPreset = 0;
    if (matches_map(g_cfg.remap, kMapDef))         g_selectedLayoutPreset = 0;
    else if (matches_map(g_cfg.remap, kMapDefBlk)) g_selectedLayoutPreset = 1;
    else if (matches_map(g_cfg.remap, kMapTac))    g_selectedLayoutPreset = 2;
    else if (matches_map(g_cfg.remap, kMapTacBlk)) g_selectedLayoutPreset = 3;
    else if (matches_map(g_cfg.remap, kMapCls))    g_selectedLayoutPreset = 4;
    else if (matches_map(g_cfg.remap, kMapBmp))    g_selectedLayoutPreset = 5;
    else
    {
        for (int i = 0; i < static_cast<int>(g_customLayoutPresets.size()); ++i)
        {
            const auto &cl = g_customLayoutPresets[i];
            if (matches_map(cl.remap, g_cfg.remap))
            {
                g_selectedLayoutPreset = kNumBuiltInLayoutPresets + i;
                break;
            }
        }
    }
}

static void save_custom_profiles()
{
    std::string out = "; Independent Custom Aim & Layout Presets (FC3_WeatherMod_Controller.addon)\r\n\r\n";
    char buf[1024];
    for (const auto &ca : g_customAimPresets)
    {
        snprintf(buf, sizeof(buf),
            "[Aim:%s]\r\n"
            "AimEnabled=%d\r\n"
            "AimApplyAllDiff=%d\r\n"
            "SnapEnabled=%d\r\n"
            "SnapStrength=%.3f\r\n"
            "SnapZoneScale=%.3f\r\n"
            "SnapFollowTime=%.3f\r\n"
            "SnapFadeOutTime=%.3f\r\n"
            "FollowEnabled=%d\r\n"
            "FollowStrength=%.3f\r\n"
            "RightStickSlowdown=%d\r\n"
            "SlowdownStrength=%.3f\r\n"
            "AssistMaxRange=%.1f\r\n\r\n",
            ca.name.c_str(),
            ca.aimEnabled ? 1 : 0,
            ca.aimApplyAllDiff ? 1 : 0,
            ca.snapEnabled ? 1 : 0,
            ca.snapStrength, ca.snapZoneScale, ca.snapFollowTime, ca.snapFadeOutTime,
            ca.followEnabled ? 1 : 0,
            ca.followStrength,
            ca.rightStickSlowdown ? 1 : 0,
            ca.slowdownStrength, ca.assistMaxRange);
        out += buf;
    }
    for (const auto &cl : g_customLayoutPresets)
    {
        snprintf(buf, sizeof(buf),
            "[Layout:%s]\r\n"
            "RemapEnabled=%d\r\n"
            "BypassInMenus=%d\r\n",
            cl.name.c_str(),
            cl.remapEnabled ? 1 : 0,
            cl.bypassInMenus ? 1 : 0);
        out += buf;
        for (int i = 0; i < kNumInputs; ++i)
        {
            char line[64];
            snprintf(line, sizeof(line), "%s=%d\r\n", kInputs[i].iniKey, cl.remap[i]);
            out += line;
        }
        out += "\r\n";
    }
    write_text_safe(g_presetsPath, out);
}

static void save_current_aim_preset(const char *rawName)
{
    std::string nm = sanitize_preset_name(rawName, "Aim:");
    if (nm.empty()) return;
    CustomAimPreset ca;
    ca.name               = nm;
    ca.aimEnabled         = g_cfg.aimEnabled;
    ca.aimApplyAllDiff    = g_cfg.aimApplyAllDiff;
    ca.snapEnabled        = g_cfg.snapEnabled;
    ca.snapStrength       = g_cfg.snapStrength;
    ca.snapZoneScale      = g_cfg.snapZoneScale;
    ca.snapFollowTime     = g_cfg.snapFollowTime;
    ca.snapFadeOutTime    = g_cfg.snapFadeOutTime;
    ca.followEnabled      = g_cfg.followEnabled;
    ca.followStrength     = g_cfg.followStrength;
    ca.rightStickSlowdown = g_cfg.rightStickSlowdown;
    ca.slowdownStrength   = g_cfg.slowdownStrength;
    ca.assistMaxRange     = g_cfg.assistMaxRange;

    int found = -1;
    for (int i = 0; i < static_cast<int>(g_customAimPresets.size()); ++i)
    {
        if (_stricmp(g_customAimPresets[i].name.c_str(), nm.c_str()) == 0)
        {
            g_customAimPresets[i] = ca;
            found = i;
            break;
        }
    }
    if (found < 0)
    {
        g_customAimPresets.push_back(ca);
        found = static_cast<int>(g_customAimPresets.size()) - 1;
    }
    g_selectedAimPreset = kNumBuiltInAimPresets + found;
    save_custom_profiles();
    g_newAimPresetBuf[0] = '\0';
    snprintf(g_statusMsg, sizeof(g_statusMsg), "Saved aim preset '%s'", nm.c_str());
}

static void save_current_layout_preset(const char *rawName)
{
    std::string nm = sanitize_preset_name(rawName, "Layout:");
    if (nm.empty()) return;
    CustomLayoutPreset cl;
    cl.name          = nm;
    cl.remapEnabled  = g_cfg.remapEnabled;
    cl.bypassInMenus = g_cfg.bypassInMenus;
    for (int i = 0; i < kNumInputs; ++i)
        cl.remap[i] = g_cfg.remap[i];

    int found = -1;
    for (int i = 0; i < static_cast<int>(g_customLayoutPresets.size()); ++i)
    {
        if (_stricmp(g_customLayoutPresets[i].name.c_str(), nm.c_str()) == 0)
        {
            g_customLayoutPresets[i] = cl;
            found = i;
            break;
        }
    }
    if (found < 0)
    {
        g_customLayoutPresets.push_back(cl);
        found = static_cast<int>(g_customLayoutPresets.size()) - 1;
    }
    g_selectedLayoutPreset = kNumBuiltInLayoutPresets + found;
    save_custom_profiles();
    g_newLayoutPresetBuf[0] = '\0';
    snprintf(g_statusMsg, sizeof(g_statusMsg), "Saved layout preset '%s'", nm.c_str());
}

// ============================================================================
// Built-in & Custom Presets (Aim Assist + Button Layouts — 100% Independent)
// ============================================================================
static void apply_aim_preset(int idx)
{
    if (idx >= kNumBuiltInAimPresets)
    {
        int ci = idx - kNumBuiltInAimPresets;
        if (ci < 0 || ci >= static_cast<int>(g_customAimPresets.size())) return;
        const auto &ca           = g_customAimPresets[ci];
        g_cfg.aimEnabled         = ca.aimEnabled;
        g_cfg.aimApplyAllDiff    = ca.aimApplyAllDiff;
        g_cfg.snapEnabled        = ca.snapEnabled;
        g_cfg.snapStrength       = ca.snapStrength;
        g_cfg.snapZoneScale      = ca.snapZoneScale;
        g_cfg.snapFollowTime     = ca.snapFollowTime;
        g_cfg.snapFadeOutTime    = ca.snapFadeOutTime;
        g_cfg.followEnabled      = ca.followEnabled;
        g_cfg.followStrength     = ca.followStrength;
        g_cfg.rightStickSlowdown = ca.rightStickSlowdown;
        g_cfg.slowdownStrength   = ca.slowdownStrength;
        g_cfg.assistMaxRange     = ca.assistMaxRange;
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Custom Aim: %s", ca.name.c_str());
        g_aimDirty = true;
        return;
    }

    switch (idx)
    {
    case 0: // Vanilla (Per Difficulty)
        g_cfg.aimEnabled         = false;
        g_cfg.aimApplyAllDiff    = true;
        g_cfg.snapEnabled        = true;
        g_cfg.snapStrength       = 1.00f;
        g_cfg.snapZoneScale      = 1.00f;
        g_cfg.snapFollowTime     = 0.00f;
        g_cfg.snapFadeOutTime    = 0.20f;
        g_cfg.followEnabled      = true;
        g_cfg.followStrength     = 1.00f;
        g_cfg.rightStickSlowdown = true;
        g_cfg.slowdownStrength   = 1.00f;
        g_cfg.assistMaxRange     = 30.0f;
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Aim Assist: Vanilla (Game Default)");
        break;
    case 1: // Off (Raw Aim)
        g_cfg.aimEnabled         = true;
        g_cfg.aimApplyAllDiff    = true;
        g_cfg.snapEnabled        = false;
        g_cfg.snapStrength       = 0.00f;
        g_cfg.snapZoneScale      = 0.00f;
        g_cfg.snapFollowTime     = 0.00f;
        g_cfg.snapFadeOutTime    = 0.00f;
        g_cfg.followEnabled      = false;
        g_cfg.followStrength     = 0.00f;
        g_cfg.rightStickSlowdown = false;
        g_cfg.slowdownStrength   = 0.00f;
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Aim Assist: OFF (100%% Raw Aim)");
        break;
    case 2: // Modern FPS (Sticky Only, No LT Snap)
        g_cfg.aimEnabled         = true;
        g_cfg.aimApplyAllDiff    = true;
        g_cfg.snapEnabled        = false;
        g_cfg.snapStrength       = 0.00f;
        g_cfg.snapZoneScale      = 0.00f;
        g_cfg.snapFollowTime     = 0.00f;
        g_cfg.snapFadeOutTime    = 0.00f;
        g_cfg.followEnabled      = true;
        g_cfg.followStrength     = 1.00f;
        g_cfg.rightStickSlowdown = true;
        g_cfg.slowdownStrength   = 1.00f;
        g_cfg.assistMaxRange     = 32.0f;
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Aim Assist: Modern FPS (Sticky Only, No Snap)");
        break;
    case 3: // Subtle (50% Normal)
        g_cfg.aimEnabled         = true;
        g_cfg.aimApplyAllDiff    = true;
        g_cfg.snapEnabled        = true;
        g_cfg.snapStrength       = 0.50f;
        g_cfg.snapZoneScale      = 0.70f;
        g_cfg.snapFollowTime     = 0.00f;
        g_cfg.snapFadeOutTime    = 0.15f;
        g_cfg.followEnabled      = true;
        g_cfg.followStrength     = 0.65f;
        g_cfg.rightStickSlowdown = true;
        g_cfg.slowdownStrength   = 0.75f;
        g_cfg.assistMaxRange     = 28.0f;
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Aim Assist: Subtle (Balanced)");
        break;
    case 4: // Normal Unified (All Difficulties)
        g_cfg.aimEnabled         = true;
        g_cfg.aimApplyAllDiff    = true;
        g_cfg.snapEnabled        = true;
        g_cfg.snapStrength       = 1.00f;
        g_cfg.snapZoneScale      = 1.00f;
        g_cfg.snapFollowTime     = 0.00f;
        g_cfg.snapFadeOutTime    = 0.20f;
        g_cfg.followEnabled      = true;
        g_cfg.followStrength     = 1.00f;
        g_cfg.rightStickSlowdown = true;
        g_cfg.slowdownStrength   = 1.00f;
        g_cfg.assistMaxRange     = 30.0f;
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Aim Assist: Normal Unified (Works on Warrior/Master)");
        break;
    case 5: // Casual / Strong (Unified)
        g_cfg.aimEnabled         = true;
        g_cfg.aimApplyAllDiff    = true;
        g_cfg.snapEnabled        = true;
        g_cfg.snapStrength       = 1.25f;
        g_cfg.snapZoneScale      = 1.50f;
        g_cfg.snapFollowTime     = 1.00f;
        g_cfg.snapFadeOutTime    = 1.00f;
        g_cfg.followEnabled      = true;
        g_cfg.followStrength     = 1.20f;
        g_cfg.rightStickSlowdown = true;
        g_cfg.slowdownStrength   = 1.15f;
        g_cfg.assistMaxRange     = 35.0f;
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Aim Assist: Strong (Casual Unified)");
        break;
    }
    g_aimDirty = true;
}

static void reset_default_remap()
{
    for (int i = 0; i < kNumInputs; ++i)
        g_cfg.remap[i] = i;
}

static void apply_layout_preset(int idx)
{
    if (idx >= kNumBuiltInLayoutPresets)
    {
        int ci = idx - kNumBuiltInLayoutPresets;
        if (ci < 0 || ci >= static_cast<int>(g_customLayoutPresets.size())) return;
        const auto &cl      = g_customLayoutPresets[ci];
        g_cfg.remapEnabled  = cl.remapEnabled;
        g_cfg.bypassInMenus = cl.bypassInMenus;
        for (int i = 0; i < kNumInputs; ++i)
            g_cfg.remap[i] = cl.remap[i];
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Custom Layout: %s", cl.name.c_str());
        publish_runtime_pad_config();
        return;
    }

    reset_default_remap();
    g_cfg.remapEnabled = true;

    switch (idx)
    {
    case 0: // Default (Vanilla)
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Layout: Default (Vanilla)");
        break;
    case 1: // HUD Friendly (Block D-Pad Down)
        g_cfg.remap[kInputDpadDown] = -1;
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Layout: Block D-Pad Down");
        break;
    case 2: // Tactical (B <-> RS)
        g_cfg.remap[1] = 9; // B -> RS (Melee)
        g_cfg.remap[9] = 1; // RS -> B (Crouch/Slide)
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Layout: Tactical (RS=Crouch, B=Melee)");
        break;
    case 3: // Tactical + Block D-Pad Down
        g_cfg.remap[1] = 9;
        g_cfg.remap[9] = 1;
        g_cfg.remap[kInputDpadDown] = -1;
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Layout: Tactical + Block D-Pad Down");
        break;
    case 4: // Classic Triggers (LB/RB <-> LT/RT)
        g_cfg.remap[4] = 6; // LB -> LT (Aim)
        g_cfg.remap[6] = 4; // LT -> LB (Wheel)
        g_cfg.remap[5] = 7; // RB -> RT (Fire)
        g_cfg.remap[7] = 5; // RT -> RB (Throw)
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Layout: Classic (LB/RB Aim & Shoot)");
        break;
    case 5: // Bumper Jumper (A <-> LB)
        g_cfg.remap[4] = 0; // LB -> A (Jump)
        g_cfg.remap[0] = 4; // A  -> LB (Wheel)
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Layout: Bumper Jumper (LB=Jump, A=Wheel)");
        break;
    }
    publish_runtime_pad_config();
}

// ============================================================================
// ReShade Per-Frame Callback (Hooks IAT & Keeps Aim Assist Synced Live)
// ============================================================================
static void on_present(reshade::api::command_queue *, reshade::api::swapchain *,
                       const reshade::api::rect *, const reshade::api::rect *,
                       uint32_t, const reshade::api::rect *)
{
    if (!g_iatHookAttempted)
        install_xinput_iat_hooks();
    if (!g_padLookAttempted && g_fc3Module && g_isDx11Module)
        install_pad_look_hook();
    if (!g_inputUnlockAttempted && g_fc3Module && g_isDx11Module)
        install_input_unlock_hooks();

    update_pause_pointer();
    sync_input_device_state();

    DWORD now = GetTickCount();
    if (g_aimDirty || (now - g_lastServicePoll) >= 250)
    {
        g_lastServicePoll = now;
        int diff = -1;
        uintptr_t svc = find_player_params_service(diff);
        g_liveDifficulty = diff;

        if (svc != 0)
        {
            if (svc != g_playerParamsPtr)
            {
                // Fresh world/session instance: snapshot pristine Vanilla values first!
                memcpy(g_vanillaAim,    reinterpret_cast<const void *>(svc + kOffEnemyAimingHelpers), sizeof(g_vanillaAim));
                memcpy(g_vanillaFollow, reinterpret_cast<const void *>(svc + kOffFollowHelpers),      sizeof(g_vanillaFollow));
                memcpy(g_vanillaMove,   reinterpret_cast<const void *>(svc + kOffMoveInputs),         sizeof(g_vanillaMove));
                g_vanillaCaptured = true;
                g_playerParamsPtr = svc;
                g_aimDirty        = true;
            }
            if (g_aimDirty)
                apply_aim_assist_to_memory(svc);
        }
        else
        {
            g_playerParamsPtr = 0;
        }
    }
}

// ============================================================================
// ImGui Overlay UI (Inside ReShade "Add-ons" Tab)
// ============================================================================
static const char *difficulty_name(int d)
{
    switch (d)
    {
    case 0: return "Adventurer (Easy)";
    case 1: return "Survivor (Normal)";
    case 2: return "Warrior (Hard)";
    case 3: return "Master";
    default: return "Waiting for world...";
    }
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

static void draw_panel_contents(reshade::api::effect_runtime *runtime)
{
    // Unified FC3 Weather Mod Suite Palette (Identical across all 7 add-ons)
    const ImVec4 colTeal  (0.18f, 0.83f, 0.75f, 1.0f);
    const ImVec4 colGreen (0.29f, 0.87f, 0.50f, 1.0f);
    const ImVec4 colAmber (0.96f, 0.62f, 0.05f, 1.0f);
    const ImVec4 colBlue  (0.38f, 0.65f, 0.98f, 1.0f);
    const ImVec4 colMuted (0.62f, 0.68f, 0.76f, 1.0f);

    // Dynamic DPI / 4K scaling using pure float GetFontSize/GetFrameHeight
    // (avoids MSVC vs MinGW x86-32 ImVec2 struct-return ABI mismatch in CalcTextSize!)
    const float fs       = ImGui::GetFontSize();
    const float uiScale  = std::max(1.0f, fs / 13.0f);
    const float winW     = ImGui::GetWindowWidth();
    const float availW   = (winW > 120.0f) ? std::max(280.0f, winW - fs * 2.4f) : (520.0f * uiScale);
    const float sliderW  = std::min(240.0f * uiScale, availW * 0.48f);
    const float presetW  = std::min(315.0f * uiScale, availW * 0.62f);
    const float col2X    = std::max(260.0f, ImGui::GetFrameHeight() + fs * 17.5f + 28.0f);
    const bool  twoCol   = (availW >= col2X + fs * 15.0f);
    const bool  wideRow  = (availW >= 500.0f * uiScale);
    const float bindBoxW = std::min(245.0f * uiScale, availW * 0.54f);

    bool dirtyPad = false;
    bool dirtyAim = false;

    // ------------------------------------------------------------------------
    // COMPACT UNIFIED STATUS BAR
    // ------------------------------------------------------------------------
    bool padOk  = g_padConnected.load(std::memory_order_relaxed);
    bool paused = g_livePaused.load(std::memory_order_relaxed);

    ImGui::TextColored(colMuted, "Status:");
    ImGui::SameLine();
    ImGui::TextColored(padOk ? colGreen : colMuted, padOk ? "Controller Connected" : "No Controller");
    ImGui::SameLine();
    ImGui::TextColored(colMuted, "|");
    ImGui::SameLine();
    ImGui::TextColored(paused ? colAmber : colGreen, paused ? "Paused / Menu" : "Gameplay");
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("XInput Hook: %s\nInput Unlock Hook: %s\nAim Assist Service: %s",
                          g_iatHookedGet ? "Active" : "Waiting",
                          g_devListHookInstalled ? "Active" : "Waiting",
                          g_playerParamsPtr ? "Live" : "Main Menu");
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(colMuted, "Tip: Ctrl+Click any slider to type an exact value.");
    ImGui::PopTextWrapPos();
    ImGui::Separator();

    // ------------------------------------------------------------------------
    // INPUT DEVICE (REMOVE KBM / CONTROLLER LOCK & MANUAL UI SWITCH)
    // ------------------------------------------------------------------------
    if (ImGui::CollapsingHeader("Input Device (KBM / Controller Lock)", ImGuiTreeNodeFlags_DefaultOpen))
    {
        int liveDev = g_liveActiveDevice;
        bool unlockedNow = (g_devListHookInstalled && g_unlockBothByte != 0);

        ImGui::TextColored(colMuted, "Active UI:");
        ImGui::SameLine();
        if (liveDev == 1)
            ImGui::TextColored(colBlue, "Controller");
        else if (liveDev == 0)
            ImGui::TextColored(colTeal, "Keyboard & Mouse");
        else
            ImGui::TextColored(colMuted, "Waiting...");

        ImGui::SameLine();
        ImGui::TextColored(colMuted, "| Device Lock:");
        ImGui::SameLine();
        if (unlockedNow)
            ImGui::TextColored(colGreen, "Unlocked (KBM + Controller Together)");
        else
            ImGui::TextColored(colAmber, "Exclusive (Vanilla)");

        static const char *const kInputModes[2] = {
            "Vanilla (Exclusive Lock)",
            "Unlock Both (KBM + Controller Together)"
        };
        ImGui::SetNextItemWidth(std::min(330.0f * uiScale, availW * 0.68f));
        if (ImGui::Combo("Input Mode##input_dev_mode", &g_cfg.inputSwitchMode, kInputModes, 2))
        {
            dirtyPad = true;
            g_inputDirtyRequested = true;
            snprintf(g_statusMsg, sizeof(g_statusMsg), "Input Mode: %s", kInputModes[clamp_int(g_cfg.inputSwitchMode, 0, 1)]);
        }
        item_tip("In vanilla Far Cry 3, enabling a controller locks out Keyboard & Mouse (and vice versa).\n"
                 "Unlock Both: Mouse, Keyboard, and Controller all work simultaneously while keeping the HUD button prompts you pick below.\n"
                 "Vanilla: Restores the game's original exclusive device lock.");

        if (ImGui::Button("Keyboard Lock / HUD##btn_force_kbm"))
        {
            if (set_game_input_device(false))
                snprintf(g_statusMsg, sizeof(g_statusMsg), "Switched input lock & HUD prompts to Keyboard & Mouse");
            else
                snprintf(g_statusMsg, sizeof(g_statusMsg), "Waiting for InputManager...");
        }
        item_tip("Switches the game's input lock and on-screen button prompts (HUD) to Keyboard & Mouse immediately. When Input Mode is Unlock Both, all devices stay active while the HUD keeps Keyboard & Mouse icons.");

        ImGui::SameLine();
        if (ImGui::Button("Controller Lock / HUD##btn_force_pad"))
        {
            if (!padOk)
                snprintf(g_statusMsg, sizeof(g_statusMsg), "No controller detected (staying in KBM)");
            else if (set_game_input_device(true))
                snprintf(g_statusMsg, sizeof(g_statusMsg), "Switched input lock & HUD prompts to Controller");
            else
                snprintf(g_statusMsg, sizeof(g_statusMsg), "Waiting for InputManager...");
        }
        item_tip("Switches the game's input lock and on-screen button prompts (HUD) to Controller immediately (requires a connected XInput controller). When Input Mode is Unlock Both, all devices stay active while the HUD keeps Controller icons.");
    }

    // ------------------------------------------------------------------------
    // AIM ASSIST (Live Difficulty + Aim Preset + Sliders)
    // ------------------------------------------------------------------------
    ImGui::Spacing();
    if (ImGui::CollapsingHeader("Aim Assist", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::TextColored(colMuted, "Difficulty:");
        ImGui::SameLine();
        ImGui::TextColored(g_playerParamsPtr ? colBlue : colMuted, "%s", difficulty_name(g_liveDifficulty));
        ImGui::SameLine();
        ImGui::TextColored(colMuted, "|");
        ImGui::SameLine();
        ImGui::TextColored(g_playerParamsPtr ? colGreen : colMuted, g_playerParamsPtr ? "Live" : "Main Menu");
        ImGui::Spacing();

        static const char *kAimPresetNames[kNumBuiltInAimPresets] = {
            "Vanilla (Game Default per Difficulty)",
            "Off (100% Raw Manual Aim)",
            "Modern FPS (Sticky Only, No LT Snap)",
            "Subtle (50% Balanced Assist)",
            "Normal Unified (All Difficulties)",
            "Casual / Strong (All Difficulties)"
        };
        int totalAim = kNumBuiltInAimPresets + static_cast<int>(g_customAimPresets.size());
        if (g_selectedAimPreset < 0 || g_selectedAimPreset >= totalAim) g_selectedAimPreset = 0;
        char aimPreview[128];
        if (g_selectedAimPreset < kNumBuiltInAimPresets)
            snprintf(aimPreview, sizeof(aimPreview), "%s", kAimPresetNames[g_selectedAimPreset]);
        else
            snprintf(aimPreview, sizeof(aimPreview), "[Custom] %s", g_customAimPresets[g_selectedAimPreset - kNumBuiltInAimPresets].name.c_str());

        ImGui::SetNextItemWidth(presetW);
        if (ImGui::BeginCombo("Aim Preset", aimPreview))
        {
            for (int i = 0; i < kNumBuiltInAimPresets; ++i)
            {
                bool isSel = (i == g_selectedAimPreset);
                if (ImGui::Selectable(kAimPresetNames[i], isSel))
                {
                    g_selectedAimPreset = i;
                    if (g_autoApply) { apply_aim_preset(i); dirtyAim = true; }
                }
                if (isSel) ImGui::SetItemDefaultFocus();
            }
            if (!g_customAimPresets.empty())
            {
                ImGui::Separator();
                for (int i = 0; i < static_cast<int>(g_customAimPresets.size()); ++i)
                {
                    char lbl[128];
                    snprintf(lbl, sizeof(lbl), "[Custom] %s##caim_%d", g_customAimPresets[i].name.c_str(), i);
                    bool isSel = (g_selectedAimPreset == kNumBuiltInAimPresets + i);
                    if (ImGui::Selectable(lbl, isSel))
                    {
                        g_selectedAimPreset = kNumBuiltInAimPresets + i;
                        if (g_autoApply) { apply_aim_preset(g_selectedAimPreset); dirtyAim = true; }
                    }
                    if (isSel) ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }
        item_tip("Select Aim Assist preset (does not change button mappings).");
        if (wideRow) ImGui::SameLine();
        if (ImGui::Button("Apply##aim_preset"))
        {
            apply_aim_preset(g_selectedAimPreset);
            dirtyAim = true;
        }
        item_tip("Apply selected Aim Assist preset.");
        if (g_selectedAimPreset >= kNumBuiltInAimPresets)
        {
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.68f, 0.22f, 0.20f, 1.0f));
            if (ImGui::Button("Delete##aim_preset"))
            {
                int ci = g_selectedAimPreset - kNumBuiltInAimPresets;
                std::string delName = g_customAimPresets[ci].name;
                g_customAimPresets.erase(g_customAimPresets.begin() + ci);
                g_selectedAimPreset = 0;
                save_custom_profiles();
                snprintf(g_statusMsg, sizeof(g_statusMsg), "Deleted aim preset '%s'", delName.c_str());
            }
            ImGui::PopStyleColor();
            item_tip("Delete selected custom preset.");
        }

        if (ImGui::Checkbox("Enable Custom Aim Assist", &g_cfg.aimEnabled))
        {
            dirtyAim = true;
            snprintf(g_statusMsg, sizeof(g_statusMsg), g_cfg.aimEnabled ? "Custom Aim Assist Enabled" : "Restored Vanilla Aim Assist");
        }
        item_tip("Enables Aim Assist overrides. Uncheck to restore vanilla values.");
        if (twoCol) ImGui::SameLine(col2X);
        if (ImGui::Checkbox("Apply to All Difficulties", &g_cfg.aimApplyAllDiff))
            dirtyAim = true;
        item_tip("Forces the exact same Aim Assist settings across all 4 difficulties (Adventurer, Survivor, Warrior, and Master). In vanilla Far Cry 3, Aim Assist strength changes per difficulty and is reduced or turned off on harder modes.");

        if (g_cfg.aimEnabled)
        {
            ImGui::Spacing();
            ImGui::TextColored(colTeal, "Snap Aim (LT Lock-On)");
            if (ImGui::Checkbox("Enable Snap Aim (LT Pull)", &g_cfg.snapEnabled)) dirtyAim = true;
            item_tip("Auto-snap to nearby targets on ADS.");
            if (g_cfg.snapEnabled)
            {
                ImGui::SetNextItemWidth(sliderW);
                float snapPct = g_cfg.snapStrength * 100.0f;
                if (ImGui::SliderFloat("Snap Strength", &snapPct, 0.0f, 200.0f, "%.0f%%"))
                { g_cfg.snapStrength = snapPct * 0.01f; dirtyAim = true; }
                item_tip("Snap pull strength (100% = Vanilla Normal, 0% = Off).");

                ImGui::SetNextItemWidth(sliderW);
                float zonePct = g_cfg.snapZoneScale * 100.0f;
                if (ImGui::SliderFloat("Snap Detection Zone", &zonePct, 0.0f, 200.0f, "%.0f%%"))
                { g_cfg.snapZoneScale = zonePct * 0.01f; dirtyAim = true; }
                item_tip("Target detection cylinder scale for LT snap.");

                ImGui::SetNextItemWidth(sliderW);
                if (ImGui::SliderFloat("Lock-On Follow Time", &g_cfg.snapFollowTime, 0.0f, 1.5f, "%.2fs"))
                    dirtyAim = true;
                item_tip("Duration of post-snap target tracking in seconds.");
                ImGui::SetNextItemWidth(sliderW);
                if (ImGui::SliderFloat("Lock-On Fade-Out", &g_cfg.snapFadeOutTime, 0.0f, 1.5f, "%.2fs"))
                    dirtyAim = true;
                item_tip("Snap lock-on fade-out time in seconds.");
            }

            ImGui::Spacing();
            ImGui::TextColored(colTeal, "Sticky / Tracking Assist");
            if (ImGui::Checkbox("Enable Sticky Tracking", &g_cfg.followEnabled)) dirtyAim = true;
            item_tip("Enables sticky tracking and right-stick slowdown.");
            if (g_cfg.followEnabled)
            {
                ImGui::SetNextItemWidth(sliderW);
                float folPct = g_cfg.followStrength * 100.0f;
                if (ImGui::SliderFloat("Tracking Strength", &folPct, 0.0f, 200.0f, "%.0f%%"))
                { g_cfg.followStrength = folPct * 0.01f; dirtyAim = true; }
                item_tip("Tracking pull strength (0% = slowdown only, no pull).");

                if (ImGui::Checkbox("Right-Stick Slowdown on Target", &g_cfg.rightStickSlowdown))
                    dirtyAim = true;
                item_tip("Reduces right-stick speed over targets.");
                if (g_cfg.rightStickSlowdown)
                {
                    ImGui::SetNextItemWidth(sliderW);
                    float slowPct = g_cfg.slowdownStrength * 100.0f;
                    if (ImGui::SliderFloat("Slowdown Strength", &slowPct, 0.0f, 200.0f, "%.0f%%"))
                    { g_cfg.slowdownStrength = slowPct * 0.01f; dirtyAim = true; }
                    item_tip("Slowdown strength over targets (100% = Vanilla Normal).");
                }
                ImGui::SetNextItemWidth(sliderW);
                if (ImGui::SliderFloat("Assist Max Range", &g_cfg.assistMaxRange, 5.0f, 300.0f, "%.0fm", ImGuiSliderFlags_Logarithmic))
                    dirtyAim = true;
                item_tip("Max range in meters for tracking and slowdown (Vanilla = 30 m).");
            }
        }
        else
        {
            ImGui::TextColored(colMuted, "Using vanilla Aim Assist values.");
        }

        ImGui::Spacing();
        ImGui::SetNextItemWidth(sliderW);
        bool enterAim = ImGui::InputTextWithHint("##new_aim_preset", "Save custom aim as...", g_newAimPresetBuf, sizeof(g_newAimPresetBuf), ImGuiInputTextFlags_EnterReturnsTrue);
        item_tip("Name for custom Aim Assist preset.");
        ImGui::SameLine();
        if (ImGui::Button("Save Aim") || enterAim)
            save_current_aim_preset(g_newAimPresetBuf);
        item_tip("Save Aim Assist preset to bin\\ControllerPresets.ini.");
    }

    // ------------------------------------------------------------------------
    // BUTTON REBINDING (Live Input + Layout Preset + Per-Button Table)
    // ------------------------------------------------------------------------
    ImGui::Spacing();
    if (ImGui::CollapsingHeader("Button Rebinding", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (padOk)
        {
            WORD rb  = g_rawButtons.load(std::memory_order_relaxed);
            BYTE rlt = g_rawLT.load(std::memory_order_relaxed);
            BYTE rrt = g_rawRT.load(std::memory_order_relaxed);

            if (g_captureTargetIdx >= 0 && g_captureTargetIdx < kNumInputs)
            {
                int detected = -1;
                WORD newlyPressed = rb & ~g_capturePrevBtns;
                for (int i = 0; i < kNumInputs; ++i)
                {
                    if (kInputs[i].mask != 0 && (newlyPressed & kInputs[i].mask))
                    {
                        detected = i;
                        break;
                    }
                }
                if (detected < 0 && rlt >= 120 && g_capturePrevLT < 120) detected = kInputLT;
                if (detected < 0 && rrt >= 120 && g_capturePrevRT < 120) detected = kInputRT;

                g_capturePrevBtns = rb;
                g_capturePrevLT   = rlt;
                g_capturePrevRT   = rrt;

                if (detected >= 0)
                {
                    g_cfg.remap[g_captureTargetIdx] = detected;
                    if (detected != g_captureTargetIdx) g_cfg.remapEnabled = true;
                    snprintf(g_statusMsg, sizeof(g_statusMsg), "Bound %s -> %s (%s)",
                             kInputs[g_captureTargetIdx].shortName,
                             kInputs[detected].shortName,
                             kInputs[detected].fc3Action);
                    g_captureTargetIdx = -1;
                    dirtyPad = true;
                }
            }

            std::string pressed;
            for (int i = 0; i < kNumInputs; ++i)
            {
                if (kInputs[i].mask != 0 && (rb & kInputs[i].mask))
                {
                    if (!pressed.empty()) pressed += " + ";
                    pressed += kInputs[i].shortName;
                }
            }
            if (rlt >= 25) { if (!pressed.empty()) pressed += " + "; char t[24]; snprintf(t, sizeof(t), "LT(%u)", rlt); pressed += t; }
            if (rrt >= 25) { if (!pressed.empty()) pressed += " + "; char t[24]; snprintf(t, sizeof(t), "RT(%u)", rrt); pressed += t; }

            ImGui::TextColored(colMuted, "Live Input:");
            ImGui::SameLine();
            ImGui::TextColored(pressed.empty() ? colMuted : colTeal, "%s", pressed.empty() ? "Idle" : pressed.c_str());
        }
        else
        {
            ImGui::TextColored(colMuted, "Live Input: No controller detected");
        }
        ImGui::Spacing();

        static const char *kLayoutPresetNames[kNumBuiltInLayoutPresets] = {
            "Default (Vanilla)",
            "Block D-Pad Down",
            "Tactical (RS = Crouch, B = Melee)",
            "Tactical + Block D-Pad Down",
            "Classic Triggers (LB/RB Aim & Fire)",
            "Bumper Jumper (LB = Jump, A = Wheel)"
        };
        int totalLayout = kNumBuiltInLayoutPresets + static_cast<int>(g_customLayoutPresets.size());
        if (g_selectedLayoutPreset < 0 || g_selectedLayoutPreset >= totalLayout) g_selectedLayoutPreset = 0;
        char layoutPreview[128];
        if (g_selectedLayoutPreset < kNumBuiltInLayoutPresets)
            snprintf(layoutPreview, sizeof(layoutPreview), "%s", kLayoutPresetNames[g_selectedLayoutPreset]);
        else
            snprintf(layoutPreview, sizeof(layoutPreview), "[Custom] %s", g_customLayoutPresets[g_selectedLayoutPreset - kNumBuiltInLayoutPresets].name.c_str());

        ImGui::SetNextItemWidth(presetW);
        if (ImGui::BeginCombo("Layout Preset", layoutPreview))
        {
            for (int i = 0; i < kNumBuiltInLayoutPresets; ++i)
            {
                bool isSel = (i == g_selectedLayoutPreset);
                if (ImGui::Selectable(kLayoutPresetNames[i], isSel))
                {
                    g_selectedLayoutPreset = i;
                    if (g_autoApply) { apply_layout_preset(i); dirtyPad = true; }
                }
                if (isSel) ImGui::SetItemDefaultFocus();
            }
            if (!g_customLayoutPresets.empty())
            {
                ImGui::Separator();
                for (int i = 0; i < static_cast<int>(g_customLayoutPresets.size()); ++i)
                {
                    char lbl[128];
                    snprintf(lbl, sizeof(lbl), "[Custom] %s##clay_%d", g_customLayoutPresets[i].name.c_str(), i);
                    bool isSel = (g_selectedLayoutPreset == kNumBuiltInLayoutPresets + i);
                    if (ImGui::Selectable(lbl, isSel))
                    {
                        g_selectedLayoutPreset = kNumBuiltInLayoutPresets + i;
                        if (g_autoApply) { apply_layout_preset(g_selectedLayoutPreset); dirtyPad = true; }
                    }
                    if (isSel) ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }
        item_tip("Select button layout preset (does not change Aim Assist).");
        if (wideRow) ImGui::SameLine();
        if (ImGui::Button("Apply##layout_preset"))
        {
            apply_layout_preset(g_selectedLayoutPreset);
            dirtyPad = true;
        }
        item_tip("Apply selected layout preset.");
        if (g_selectedLayoutPreset >= kNumBuiltInLayoutPresets)
        {
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.68f, 0.22f, 0.20f, 1.0f));
            if (ImGui::Button("Delete##layout_preset"))
            {
                int ci = g_selectedLayoutPreset - kNumBuiltInLayoutPresets;
                std::string delName = g_customLayoutPresets[ci].name;
                g_customLayoutPresets.erase(g_customLayoutPresets.begin() + ci);
                g_selectedLayoutPreset = 0;
                save_custom_profiles();
                snprintf(g_statusMsg, sizeof(g_statusMsg), "Deleted layout preset '%s'", delName.c_str());
            }
            ImGui::PopStyleColor();
            item_tip("Delete selected custom layout.");
        }

        if (ImGui::Checkbox("Enable Button Remapping", &g_cfg.remapEnabled)) dirtyPad = true;
        item_tip("Enables custom XInput button remapping during gameplay. Uncheck to restore vanilla buttons without losing your custom layout.");
        if (twoCol) ImGui::SameLine(col2X);
        if (ImGui::Checkbox("Bypass in Pause / Menus", &g_cfg.bypassInMenus)) dirtyPad = true;
        item_tip("Automatically restores the game's original default controls while inside Pause, Map, Shop, and Crafting menus so your custom remaps never conflict with or complicate menu navigation.");

        if (g_captureTargetIdx >= 0 && runtime)
        {
            if (runtime->is_key_pressed(VK_BACK))
            {
                g_cfg.remap[g_captureTargetIdx] = -1;
                g_cfg.remapEnabled = true;
                snprintf(g_statusMsg, sizeof(g_statusMsg), "Blocked %s from game",
                         kInputs[g_captureTargetIdx].shortName);
                g_captureTargetIdx = -1;
                dirtyPad = true;
            }
            else if (runtime->is_key_pressed(VK_ESCAPE))
            {
                g_captureTargetIdx = -1;
            }
        }

        if (ImGui::TreeNode("Custom Button Mapping (All 16 Inputs)"))
        {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextColored(colMuted, "Click any box and press a controller button to remap. Right-click resets to Vanilla. Backspace (or '...' picker) blocks an input from the game so it can be dedicated to HUD or effect shortcuts.");
            ImGui::PopTextWrapPos();
            ImGui::Separator();

            if (ImGui::BeginTable("PadRemapTbl", 2, ImGuiTableFlags_SizingStretchProp))
            {
                ImGui::TableSetupColumn("Physical", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableSetupColumn("Action",   ImGuiTableColumnFlags_WidthFixed, bindBoxW + 36.0f * uiScale);

                for (int i = 0; i < kNumInputs; ++i)
                {
                    ImGui::TableNextRow();
                    ImGui::PushID(i);

                    bool isBlocked      = (g_cfg.remap[i] < 0);
                    bool isModified     = isBlocked || (g_cfg.remap[i] != i);
                    bool isListening    = (g_captureTargetIdx == i);

                    ImGui::TableSetColumnIndex(0);
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextColored(isBlocked ? colAmber : (isModified ? colTeal : ImVec4(0.92f, 0.92f, 0.92f, 1.0f)),
                                       "%s", kInputs[i].shortName);

                    ImGui::TableSetColumnIndex(1);

                    // Unified Interactive Capture Box (matches FC3_WeatherMod_HUD.addon identically)
                    char boxLabel[96];
                    if (isListening)
                        snprintf(boxLabel, sizeof(boxLabel), "Press button...##rb_%d", i);
                    else if (isBlocked)
                        snprintf(boxLabel, sizeof(boxLabel), "Blocked (None)##rb_%d", i);
                    else
                        snprintf(boxLabel, sizeof(boxLabel), "%s (%s)##rb_%d",
                                 kInputs[g_cfg.remap[i]].shortName, kInputs[g_cfg.remap[i]].fc3Action, i);

                    if (isListening)
                    {
                        ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.62f, 0.44f, 0.10f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.72f, 0.52f, 0.14f, 1.0f));
                    }
                    else if (isBlocked)
                    {
                        ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.42f, 0.16f, 0.16f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.54f, 0.22f, 0.22f, 1.0f));
                    }
                    else if (isModified)
                    {
                        ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.12f, 0.32f, 0.34f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.16f, 0.42f, 0.44f, 1.0f));
                    }
                    else
                    {
                        ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.16f, 0.18f, 0.21f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.27f, 0.31f, 1.0f));
                    }

                    if (ImGui::Button(boxLabel, ImVec2(bindBoxW, 0.0f)))
                    {
                        if (isListening)
                        {
                            g_captureTargetIdx = -1;
                        }
                        else
                        {
                            g_captureTargetIdx = i;
                            g_capturePrevBtns  = g_rawButtons.load(std::memory_order_relaxed);
                            g_capturePrevLT    = g_rawLT.load(std::memory_order_relaxed);
                            g_capturePrevRT    = g_rawRT.load(std::memory_order_relaxed);
                        }
                    }

                    if (ImGui::IsItemClicked(1))
                    {
                        g_cfg.remap[i] = i;
                        if (isListening) g_captureTargetIdx = -1;
                        dirtyPad = true;
                        snprintf(g_statusMsg, sizeof(g_statusMsg), "Reset %s to Vanilla", kInputs[i].shortName);
                    }
                    ImGui::PopStyleColor(2);
                    item_tip("Click and press any controller button to remap.\nRight-click resets to Vanilla default. Press Backspace while listening to block from the game. Click again to cancel.");

                    // Compact optional mouse picker popup (works even when controller is unplugged)
                    ImGui::SameLine(0.0f, 4.0f);
                    if (ImGui::Button("...##pick"))
                        ImGui::OpenPopup("pick_action");
                    item_tip("Pick target action or Blocked from list.");

                    if (ImGui::BeginPopup("pick_action"))
                    {
                        if (ImGui::Selectable("Blocked (None)", g_cfg.remap[i] == -1))
                        {
                            g_cfg.remap[i] = -1;
                            g_cfg.remapEnabled = true;
                            dirtyPad = true;
                        }
                        ImGui::Separator();
                        for (int dst = 0; dst < kNumInputs; ++dst)
                        {
                            char item[80];
                            snprintf(item, sizeof(item), "%s (%s)", kInputs[dst].shortName, kInputs[dst].fc3Action);
                            if (ImGui::Selectable(item, g_cfg.remap[i] == dst))
                            {
                                g_cfg.remap[i] = dst;
                                if (dst != i) g_cfg.remapEnabled = true;
                                dirtyPad = true;
                            }
                        }
                        ImGui::EndPopup();
                    }

                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            ImGui::TreePop();
        }

        ImGui::Spacing();
        ImGui::SetNextItemWidth(sliderW);
        bool enterLayout = ImGui::InputTextWithHint("##new_layout_preset", "Save custom layout as...", g_newLayoutPresetBuf, sizeof(g_newLayoutPresetBuf), ImGuiInputTextFlags_EnterReturnsTrue);
        item_tip("Name for custom button layout.");
        ImGui::SameLine();
        if (ImGui::Button("Save Layout") || enterLayout)
            save_current_layout_preset(g_newLayoutPresetBuf);
        item_tip("Save layout to bin\\ControllerPresets.ini.");
    }
    else
    {
        g_captureTargetIdx = -1;
    }

    // ------------------------------------------------------------------------
    // STICKS, TRIGGERS & RUMBLE (Collapsed by default)
    // ------------------------------------------------------------------------
    ImGui::Spacing();
    if (ImGui::CollapsingHeader("Sticks, Triggers & Rumble"))
    {
        if (padOk)
        {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextColored(colMuted, "Live Sticks: LS (%.2f, %.2f)  |  RS (%.2f, %.2f)  |  LT %u  RT %u",
                g_rawLX.load(std::memory_order_relaxed) / 32767.0f,
                g_rawLY.load(std::memory_order_relaxed) / 32767.0f,
                g_rawRX.load(std::memory_order_relaxed) / 32767.0f,
                g_rawRY.load(std::memory_order_relaxed) / 32767.0f,
                static_cast<unsigned>(g_rawLT.load(std::memory_order_relaxed)),
                static_cast<unsigned>(g_rawRT.load(std::memory_order_relaxed)));
            ImGui::PopTextWrapPos();
            ImGui::Spacing();
        }

        ImGui::SetNextItemWidth(sliderW);
        if (ImGui::SliderInt("Rumble Intensity", &g_cfg.rumbleIntensityPct, 0, 100, "%d%%"))
            dirtyPad = true;
        item_tip("Controller vibration scale (0-100%).");

        ImGui::Spacing();
        if (ImGui::Checkbox("Custom Controller Look Sensitivity (Independent from Mouse)", &g_cfg.lookSensEnabled))
            dirtyPad = true;
        item_tip("Scales Right-Stick camera speed independently from Mouse. In vanilla Far Cry 3, Mouse and Controller share a single Look Sensitivity slider. Does not affect Mouse, Left Stick, or menus.");
        if (g_cfg.lookSensEnabled)
        {
            if (!g_padLookInstalled)
            {
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextColored(colAmber, "Controller sensitivity hook requires FC3_d3d11.dll (DX11 v1.06).");
                ImGui::PopTextWrapPos();
            }
            ImGui::SetNextItemWidth(sliderW);
            if (ImGui::SliderFloat("Controller Sensitivity", &g_cfg.lookSensMult, 0.15f, 3.00f, "%.2fx")) dirtyPad = true;
            item_tip("Right-Stick look multiplier (0.15x - 3.00x).");
            ImGui::SetNextItemWidth(sliderW);
            if (ImGui::SliderFloat("Vertical (Y-Axis) Ratio", &g_cfg.lookVertRatio, 0.25f, 2.00f, "%.2fx")) dirtyPad = true;
            item_tip("Vertical look ratio relative to horizontal (1.00x = default).");
            ImGui::SetNextItemWidth(sliderW);
            if (ImGui::SliderFloat("ADS (Aiming) Multiplier", &g_cfg.lookAdsMult, 0.20f, 2.00f, "%.2fx")) dirtyPad = true;
            item_tip("Right-Stick sensitivity multiplier while aiming down sights.");
        }

        ImGui::Spacing();
        ImGui::Separator();
        if (ImGui::Checkbox("Custom Deadzones, Curve & Hair-Triggers", &g_cfg.stickTuningEnabled))
            dirtyPad = true;
        item_tip("Enables custom deadzones, curve, stick swap, and hair-triggers.");

        if (g_cfg.stickTuningEnabled)
        {
            ImGui::SetNextItemWidth(sliderW);
            if (ImGui::SliderFloat("Left Stick Deadzone",  &g_cfg.leftDeadzonePct,  0.0f, 40.0f, "%.0f%%")) dirtyPad = true;
            item_tip("Left-stick inner circular deadzone (0-40%).");
            ImGui::SetNextItemWidth(sliderW);
            if (ImGui::SliderFloat("Right Stick Deadzone", &g_cfg.rightDeadzonePct, 0.0f, 40.0f, "%.0f%%")) dirtyPad = true;
            item_tip("Right-stick inner circular deadzone (0-40%).");
            ImGui::SetNextItemWidth(sliderW);
            if (ImGui::SliderFloat("Right Stick Curve",    &g_cfg.rightCurveExp,    0.60f, 2.50f, "%.2f")) dirtyPad = true;
            item_tip("Right-stick response curve exponent (1.00 = linear, >1.00 = exponential).");
            if (ImGui::Checkbox("Swap Sticks (Southpaw)", &g_cfg.swapSticks)) dirtyPad = true;
            item_tip("Swaps Left and Right sticks during gameplay.");
            if (twoCol) ImGui::SameLine(col2X);
            if (ImGui::Checkbox("Hair-Trigger (Instant LT/RT)", &g_cfg.hairTriggers)) dirtyPad = true;
            item_tip("Snaps LT/RT to 100% once past threshold.");
            if (g_cfg.hairTriggers)
            {
                ImGui::SetNextItemWidth(sliderW);
                if (ImGui::SliderInt("Hair-Trigger Threshold", &g_cfg.triggerThreshold, 5, 200, "%d / 255")) dirtyPad = true;
                item_tip("LT/RT threshold for 100% snap (5-200 / 255).");
            }
        }

        ImGui::Spacing();
        ImGui::Separator();
        if (ImGui::Checkbox("Override Engine Stick Acceleration", &g_cfg.overrideStickAccel))
            dirtyAim = true;
        item_tip("Overrides Far Cry 3's built-in right-stick turn acceleration and deceleration curves (which cause sluggish initial camera turns in vanilla).");
        if (g_cfg.overrideStickAccel)
        {
            ImGui::SetNextItemWidth(sliderW);
            if (ImGui::SliderFloat("Hip Stick Accel",  &g_cfg.stickAccel,    1.0f, 20.0f, "%.1f")) dirtyAim = true;
            item_tip("Hipfire turn acceleration (Vanilla = 6.5).");
            ImGui::SetNextItemWidth(sliderW);
            if (ImGui::SliderFloat("Hip Stick Decel",  &g_cfg.stickDecel,    5.0f, 35.0f, "%.1f")) dirtyAim = true;
            item_tip("Hipfire turn deceleration (Vanilla = 17.0).");
            ImGui::SetNextItemWidth(sliderW);
            if (ImGui::SliderFloat("ADS Stick Accel",  &g_cfg.adsStickAccel, 1.0f, 15.0f, "%.1f")) dirtyAim = true;
            item_tip("ADS turn acceleration (Vanilla = 4.0).");
            ImGui::SetNextItemWidth(sliderW);
            if (ImGui::SliderFloat("ADS Stick Decel",  &g_cfg.adsStickDecel, 2.0f, 25.0f, "%.1f")) dirtyAim = true;
            item_tip("ADS turn deceleration (Vanilla = 7.0).");
            if (ImGui::Checkbox("Enable Iron-Sight Accel", &g_cfg.enableAdsAccel)) dirtyAim = true;
            item_tip("Enables turn acceleration during ADS (Vanilla = OFF).");
        }
    }

    // Apply live changes immediately
    if (dirtyPad) publish_runtime_pad_config();
    if (dirtyAim) g_aimDirty = true;
    if ((dirtyPad || dirtyAim) && g_autoApply)
        save_config_to_ini();

    // ------------------------------------------------------------------------
    // FOOTER (Identical to FC3_WeatherControl.addon)
    // ------------------------------------------------------------------------
    ImGui::Spacing();
    ImGui::Separator();

    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.08f, 0.58f, 0.52f, 1.0f));
    if (ImGui::Button("Save"))
        save_config_to_ini("Saved to bin\\ControllerMod.ini");
    ImGui::PopStyleColor();
    item_tip("Save to bin\\ControllerMod.ini.");
    ImGui::SameLine();
    if (ImGui::Button("Reset Default"))
    {
        g_cfg = ControllerConfig{};
        g_cfg.inputSwitchMode  = 0;
        g_selectedAimPreset    = 0;
        g_selectedLayoutPreset = 0;
        publish_runtime_pad_config();
        g_inputDirtyRequested = true;
        g_aimDirty = true;
        save_config_to_ini("Reset to Vanilla defaults");
    }
    item_tip("Restore vanilla defaults.");
    ImGui::SameLine();
    ImGui::Checkbox("Auto-Apply", &g_autoApply);
    item_tip("Save changes automatically.");
    if (availW >= 490.0f * uiScale) ImGui::SameLine();
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(colMuted, "%s%s", (availW >= 490.0f * uiScale) ? "| " : "", g_statusMsg);
    ImGui::PopTextWrapPos();
}

static void on_draw_settings(reshade::api::effect_runtime *runtime)
{
    draw_panel_contents(runtime);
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
        load_custom_profiles();
        g_initialized = true;
        register_present_event(true);
        reshade::register_overlay(nullptr, on_draw_settings);
        break;

    case DLL_PROCESS_DETACH:
        if (g_initialized)
        {
            reshade::unregister_overlay(nullptr, on_draw_settings);
            register_present_event(false);
            uninstall_input_unlock_hooks();
            uninstall_pad_look_hook();
            uninstall_xinput_iat_hooks();
            restore_vanilla_memory_on_exit();
            reshade::unregister_addon(hinstDLL);
            g_initialized = false;
        }
        break;
    }
    return TRUE;
}
