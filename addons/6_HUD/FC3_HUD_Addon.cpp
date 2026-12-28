// ============================================================================
// Far Cry 3 - HUD, Holster, Flashlight & Effects Control (ReShade Add-on v1.7)
// Target: FC3_d3d11.dll (DX11 v1.06), ReShade 5.9+.
// Features:
//   1. Native Sub-Element Gameplay HUD Toggle (Alt+H, optional Controller bind):
//      Hooks CHudElement::Update (+0x01052960) and masks individual MainHud.feu
//      sub-elements using an unused upper-32 bit in CHudElement+0x88[0..20] so
//      Pause Menu, World Map, Shop, Crafting, AND Weapon & Syringe Wheel (LB / 1-0)
//      open natively on the first press while all gameplay HUD stays hidden.
//   2. Unified Interactive Capture Boxes for BOTH Keyboard (any key + Ctrl/Alt/Shift)
//      and Controller (any of the 16 inputs or multi-button combo; right-click or
//      Backspace clears to None, clicking again cancels).
//   3. Built-in Zero-Overhead D3D11 Pixel Shader Filter (ReShade 5.9+ API) for
//      all 13 visual and HUD shader layers.
//   4. Native Camera Tagging Toggles (CFCXTaggingComponent):
//      - Camera Wallhack (Tag Outlines): live 2-byte patch on UpdateHighlight
//        (+0x01ABD014) and TurnHighlightOn (+0x01ABCEC4) to remove through-wall
//        enemy silhouettes while preserving XP, radar, and overhead icons.
//      - Camera Tag Icons (Overhead): native g_disableTagIcon CVar (+0x02858F64).
//   5. Manual Player Flashlight Control (CPlayerHeadlightComponent::Update +0x010E0EDD):
//      - Toggle Jason's native headlight spotlight & original click ON/OFF audio
//        anywhere outdoors or in caves (Auto / Force ON / Force OFF + Manual-Only),
//        with full Keyboard (default Alt+F) & Controller Tap/Hold bindings.
//   6. Native Weapon Holster Lock (No Hands) via CWeaponController (+0x0131BAC0 /
//      +0x01319390 & comp+0x0C90 NoWeaponMode lock, executed strictly on the
//      game's main thread inside CPlayerHeadlightComponent::Update):
//      - Smoothly holsters Jason's weapon and locks empty hands (blocking auto-draw
//        while walking, sprinting, climbing, looting, or exiting vehicles, while
//        still allowing the Camera) until toggled OFF (default: H).
// Config: bin\HudMod.ini.
// ============================================================================

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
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
#include <unordered_map>

extern "C" {
__declspec(dllexport) const char *NAME = "FC3 Weather Mod: HUD, Holster, Flashlight & Effects";
__declspec(dllexport) const char *DESCRIPTION =
    "Native gameplay HUD toggle (Keyboard + Controller, menus remain usable), "
    "native weapon holster lock (empty hands), manual player flashlight toggle, "
    "camera wallhack/tag outline toggle, and live D3D11 visual effect toggles for Far Cry 3.";
}

// ============================================================================
// Standard Win32 XInput ABI Definitions (Zero xinput*.lib dependency, read-only)
// ============================================================================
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

using PFN_XInputGetState = DWORD (WINAPI *)(DWORD dwUserIndex, FC3_XINPUT_STATE *pState);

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

// ============================================================================
// Verified FC3_d3d11.dll (v1.06, ImageBase 0x10000000) RVAs
// ============================================================================
static constexpr uintptr_t kRvaGameClock         = 0x02829BC0; // *(uint8_t*)(clock + 0x58) == IsGamePaused
static constexpr uintptr_t kRvaServiceRoot       = 0x02829BC4; // *(uint8_t*)(root + 0x6C) != 0 == world active
static constexpr uintptr_t kRvaHudUpdate         = 0x01052960; // CHudElement::Update (5-byte prologue, ecx = CHudElement*)
static constexpr uintptr_t kRvaHudElemSetVis     = 0x01050B00; // CHudElement::SetVisible (21 sub-elements @ +0x88)
static constexpr uintptr_t kRvaHudSyncSubElems   = 0x0105246F; // CHudService::SyncElementVisibility sub-element loop check
static constexpr uintptr_t kRvaKeepHudHidden     = 0x0285B70C; // uint32_t g_keepHUDHidden (kept 0 so menus/wheel never break)
static constexpr uintptr_t kRvaTagUpdateHl       = 0x01ABD010; // CFCXTaggingComponent::UpdateHighlight (+4: 74->EB forces highlight off)
static constexpr uintptr_t kRvaTagTurnOnHl       = 0x01ABCEC0; // CFCXTaggingComponent::TurnHighlightOn (+4: 75->EB blocks direct on)
static constexpr uintptr_t kRvaTagUpdateIcon     = 0x01ABD480; // CFCXTaggingComponent::UpdateTagIcon (+14: ptr to g_disableTagIcon)
static constexpr uintptr_t kRvaHeadlightEval     = 0x010E0EDD; // CPlayerHeadlightComponent::Update: 8A 47 34 84 C0 0F 85 A6 00 00 00
static constexpr uintptr_t kRvaGetPawnTypeInfo   = 0x002535C0; // CPawnComponent TypeInfo singleton (+0x14 = typeId)
static constexpr uintptr_t kRvaEntityGetComp     = 0x01706640; // CEntity::GetComponent(eax=entity, [esp+4]=typeId) [ret 4]
static constexpr uintptr_t kRvaWpnHolster        = 0x0131BAC0; // void __stdcall CWeaponController::Holster(wpn, immediate) [fallback]
static constexpr uintptr_t kRvaWpnDraw           = 0x01319390; // void __stdcall CWeaponController::Draw(wpn) [fallback]
static constexpr uintptr_t kRvaWpnSmoothDraw     = 0x013181F0; // bool CWeaponController::PrepareSmoothDraw(esi=wpn)
static constexpr uintptr_t kRvaSendGosmSignal    = 0x01620930; // void __stdcall SendGosmSignal(void* gosm, uint32_t hash)
static constexpr uint32_t  kGosmSigHolsterSmooth = 0xC64DABBFu;// Official SafeZone/SetWeaponVisibility smooth holster animation
static constexpr uint32_t  kGosmSigDrawSmooth    = 0x2A47E3A3u;// Official SafeZone/SetWeaponVisibility smooth draw animation

// CHudElement sub-element table (+0x88, 21 x 16-byte slots: { u32 maskLo, u32 maskHi, u8 dirty })
static constexpr uint32_t  kHudSubElemOffset     = 0x88;
static constexpr uint32_t  kHudSubElemStride     = 0x10;
static constexpr uint32_t  kHudSubElemCount      = 21;
static constexpr uint32_t  kHudSubIdxReticule    = 3;          // "reticule"  = Center dot / weapon crosshair
static constexpr uint32_t  kHudSubIdxInventory   = 9;          // "inventory" = Weapon & Syringe Radial Wheel (LB / 1-0)
static constexpr uint32_t  kModHideBitHi         = 0x80000000u;// Upper-32 bit unused by engine, honored by SyncElementVisibility

// ============================================================================
// D3D11 Pixel Shader Filter Definitions (Bitmask 0..13, IEEE 802.3 CRC-32)
// ============================================================================
enum FxBit : uint32_t
{
    kFxBodyShimmer      = 0,  // Flashing corpse / loot / plant shimmer
    kFxCrosshairPrompts = 1,  // Crosshair, minimap & button prompts (also affects menu UI layer)
    kFxScreenBlood      = 2,  // Low-health / damage blood vignette
    kFxScreenWater      = 3,  // Water droplets on camera lens
    kFxBulletTracers    = 4,  // White bullet tracer streaks
    kFxArrowTrails      = 5,  // Arrow & throwable flight trails
    kFxLensDistortion   = 6,  // Sliding / sprint screen edge distortion
    kFxBloom            = 7,  // Post-process bloom glow
    kFxDofAds           = 8,  // ADS depth of field blur
    kFxLensFlares       = 9,  // Sun / light lens flares
    kFxSunShaftsOff     = 10, // Disable sun shafts completely
    kFxAmbientOcclusion = 11, // Post ambient occlusion pass
    kFxAntiAliasing     = 12, // Post anti-aliasing pass
    kFxShaderCount      = 13, // Bits 0..12 are D3D11 pixel-shader filters
    kFxTagWallhack      = 13, // Native CFCXTaggingComponent wallhack outline suppression
    kFxTagIcons         = 14, // Native g_disableTagIcon overhead tag icon suppression
    kFxCount            = 15
};

struct ShaderRule
{
    uint32_t crc32;
    uint32_t bit;
};

static constexpr ShaderRule kPixelShaderRules[] = {
    { 0x3E52418Cu, kFxBodyShimmer      },

    { 0x3EFB9018u, kFxCrosshairPrompts },

    { 0xC03CBA19u, kFxScreenBlood      },
    { 0xBA886956u, kFxScreenBlood      },
    { 0xE976E21Bu, kFxScreenBlood      },
    { 0x0BFBC3A9u, kFxScreenBlood      },

    { 0x1CA344D0u, kFxScreenWater      },
    { 0x9B9787CAu, kFxScreenWater      },

    { 0x690680D7u, kFxBulletTracers    },

    { 0x48EBC864u, kFxArrowTrails      },
    { 0x96303A54u, kFxArrowTrails      },

    { 0x06AC2C1Du, kFxLensDistortion   },

    { 0x2A01E9D2u, kFxBloom            },

    { 0xA3F537D2u, kFxDofAds           },
    { 0xC69EBB3Du, kFxDofAds           },

    { 0xFFCE4A9Au, kFxLensFlares       },

    { 0x061A8AB3u, kFxSunShaftsOff     },
    { 0xC212C4A5u, kFxSunShaftsOff     },
    { 0xE2584C84u, kFxSunShaftsOff     },

    { 0x697D534Bu, kFxAmbientOcclusion },

    { 0x06AC2C1Du, kFxAntiAliasing     },
    { 0x0EB89E17u, kFxAntiAliasing     },
};

struct FxMeta
{
    uint32_t    bit;
    const char *label;
    const char *iniKey;
    const char *tip;
    bool        isPostFx;
};

static constexpr FxMeta kFxMeta[kFxCount] = {
    { kFxBodyShimmer,      "Body / Object Shimmer",             "BodyShimmer",      "Removes the blinking white highlight on dead bodies, loot chests, plants, and pickups.", false },
    { kFxCrosshairPrompts, "Crosshair / Minimap / Prompts",     "CrosshairPrompts", "Hides crosshair, minimap, and prompts shader layer (note: also hides part of pause/map UI while active).", false },
    { kFxScreenBlood,      "Screen FX (Blood)",                 "ScreenBlood",      "Removes red blood vignette on screen when taking damage.", false },
    { kFxScreenWater,      "Screen FX (Water)",                 "ScreenWater",      "Removes water droplets overlay when exiting water.", false },
    { kFxBulletTracers,    "Bullet Tracers",                    "BulletTracers",    "Removes bright white bullet tracer lines.", false },
    { kFxArrowTrails,      "Arrow / Throwables Trails",         "ArrowTrails",      "Removes bright white flight trails behind arrows and thrown items.", false },
    { kFxLensDistortion,   "Lens Distortion (Sliding)",         "LensDistortion",   "Removes radial screen edge warp when sliding or sprinting.", false },
    { kFxBloom,            "Bloom",                             "Bloom",            "Disables post-process bloom glow.", true },
    { kFxDofAds,           "ADS Depth of Field (DOF)",          "DofAds",           "Disables background/weapon blur while aiming down sights.", true },
    { kFxLensFlares,       "Lens Flares",                       "LensFlares",       "Disables sun and bright light lens flare sprites.", true },
    { kFxSunShaftsOff,     "Sun Shafts (Off)",                  "SunShaftsOff",     "Disables volumetric sun god-rays completely.", true },
    { kFxAmbientOcclusion, "Ambient Occlusion",                 "AmbientOcclusion", "Disables the screen-space ambient occlusion shader pass.", true },
    { kFxAntiAliasing,     "Post Anti-Aliasing",                "AntiAliasing",     "Disables post-process anti-aliasing pass.", true },
    { kFxTagWallhack,      "Camera Wallhack (Tag Outlines)",    "TagWallhack",      "Removes the glowing wallhack silhouette on camera-tagged enemies so they cannot be seen through walls (keeps tagging XP, minimap radar, and overhead icons).", false },
    { kFxTagIcons,         "Camera Tag Icons (Overhead)",       "TagIcons",         "Hides the floating icons above camera-tagged enemies and animals using Far Cry 3's native g_disableTagIcon flag.", false },
};

static uint32_t g_crc32Table[256] = {};

static void init_crc32_table()
{
    for (uint32_t i = 0; i < 256; ++i)
    {
        uint32_t c = i;
        for (int j = 0; j < 8; ++j)
            c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        g_crc32Table[i] = c;
    }
}

static uint32_t calc_crc32(const void *data, size_t len)
{
    const uint8_t *p = static_cast<const uint8_t *>(data);
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i)
        crc = g_crc32Table[(crc ^ p[i]) & 0xFFu] ^ (crc >> 8);
    return ~crc;
}

static uint32_t lookup_ps_group_mask(uint32_t crc)
{
    uint32_t mask = 0;
    for (const ShaderRule &r : kPixelShaderRules)
    {
        if (r.crc32 == crc)
            mask |= (1u << r.bit);
    }
    return mask;
}

// Tracked D3D11 pipelines (SRWLOCK) + zero-vcall per-command-list cache
static SRWLOCK                                g_pipeLock = SRWLOCK_INIT;
static std::unordered_map<uint64_t, uint32_t> g_trackedPipelines;
static std::atomic<uint32_t>                  g_trackedCount{ 0 };
static std::atomic<uint32_t>                  g_activeBlockMask{ 0 };

struct CmdSlot
{
    std::atomic<uintptr_t> cmdPtr{ 0 };
    std::atomic<uint32_t>  psMask{ 0 };
};

static constexpr int kMaxCmdSlots = 32;
static CmdSlot       g_cmdSlots[kMaxCmdSlots];

static void set_cmd_ps_mask(uintptr_t cmdKey, uint32_t mask)
{
    int freeIdx = -1;
    for (int i = 0; i < kMaxCmdSlots; ++i)
    {
        uintptr_t cur = g_cmdSlots[i].cmdPtr.load(std::memory_order_acquire);
        if (cur == cmdKey)
        {
            g_cmdSlots[i].psMask.store(mask, std::memory_order_relaxed);
            return;
        }
        if (cur == 0 && freeIdx < 0)
            freeIdx = i;
    }
    if (mask == 0) return;
    if (freeIdx >= 0)
    {
        uintptr_t expected = 0;
        if (g_cmdSlots[freeIdx].cmdPtr.compare_exchange_strong(expected, cmdKey, std::memory_order_acq_rel))
            g_cmdSlots[freeIdx].psMask.store(mask, std::memory_order_relaxed);
    }
}

static uint32_t get_cmd_ps_mask(uintptr_t cmdKey)
{
    for (int i = 0; i < kMaxCmdSlots; ++i)
    {
        if (g_cmdSlots[i].cmdPtr.load(std::memory_order_acquire) == cmdKey)
            return g_cmdSlots[i].psMask.load(std::memory_order_relaxed);
    }
    return 0;
}

static void clear_cmd_slot(uintptr_t cmdKey)
{
    for (int i = 0; i < kMaxCmdSlots; ++i)
    {
        if (g_cmdSlots[i].cmdPtr.load(std::memory_order_acquire) == cmdKey)
        {
            g_cmdSlots[i].psMask.store(0, std::memory_order_relaxed);
            g_cmdSlots[i].cmdPtr.store(0, std::memory_order_release);
            return;
        }
    }
}

// ============================================================================
// Configuration & ReShade-Style KeyBind Structure
// ============================================================================
struct KeyBind
{
    int  vk    = 0;     // 0 = unbound (None)
    bool ctrl  = false;
    bool alt   = false;
    bool shift = false;
};

// Unified 16-Input Controller Table (Matches FC3_WeatherMod_Controller.addon identically)
struct PadInputInfo
{
    const char *name;
    WORD        xinputMask; // 0 for analog triggers LT (idx 6) / RT (idx 7)
};

static constexpr int kNumPadInputs = 16;
static constexpr PadInputInfo kPadInputs[kNumPadInputs] = {
    { "A",           kXPadA             }, // bit 0
    { "B",           kXPadB             }, // bit 1
    { "X",           kXPadX             }, // bit 2
    { "Y",           kXPadY             }, // bit 3
    { "LB",          kXPadLeftShoulder  }, // bit 4
    { "RB",          kXPadRightShoulder }, // bit 5
    { "LT",          0                  }, // bit 6  (analog bLeftTrigger > 120)
    { "RT",          0                  }, // bit 7  (analog bRightTrigger > 120)
    { "LS (L3)",     kXPadLeftThumb     }, // bit 8
    { "RS (R3)",     kXPadRightThumb    }, // bit 9
    { "D-Pad Up",    kXPadDpadUp        }, // bit 10
    { "D-Pad Down",  kXPadDpadDown      }, // bit 11
    { "D-Pad Left",  kXPadDpadLeft      }, // bit 12
    { "D-Pad Right", kXPadDpadRight     }, // bit 13
    { "Back",        kXPadBack          }, // bit 14
    { "Start",       kXPadStart         }, // bit 15
};

static constexpr uint32_t kPadBitMaskAll = (1u << kNumPadInputs) - 1u;

struct HudConfig
{
    bool     hudHidden           = false;
    bool     hideHudOnStartup    = false;
    bool     keepMenusVisible    = true; // Keep Pause, Map, Shop & Crafting menus visible while HUD is hidden
    bool     keepWeaponWheel     = true; // Keep Weapon & Syringe Wheel (LB / 1-0) natively usable while HUD is hidden

    KeyBind  hudKey              = { 'H', false, true, false }; // Default: Alt + H
    float    hudKeyHoldSec       = 0.0f;                        // 0.00 = instant tap; >0 = required hold seconds
    uint32_t padMask             = 0;                           // Default: 0 (None — keeps D-Pad Down free for quick syringe)
    float    padHoldSec          = 0.0f;                        // 0.00 = instant tap; >0 = required hold seconds

    // Manual Flashlight Control (CPlayerHeadlightComponent::Update)
    bool     flManualOnly        = false;                       // Disable automatic activation inside dark caves
    bool     flResetOnLoad       = true;                        // Reset Manual ON/OFF back to Auto on save load
    KeyBind  flKey               = { 'F', false, true, false }; // Default: Alt + F (avoids FC3's F Interact/Rock key)
    float    flKeyHoldSec        = 0.0f;
    uint32_t flPadMask           = 0;                           // Default: None
    float    flPadHoldSec        = 0.0f;

    // Native Weapon Holster Lock (No Hands — CWeaponController + comp+0x0C90)
    bool     holsterResetOnLoad  = true;                        // Unlock empty hands back to armed on save load
    bool     holsterHideReticle  = true;                        // Hide center dot ("reticule") while weapon is holstered
    KeyBind  holsterKey          = { 'H', false, false, false };// Default: H (unused in vanilla FC3; HUD is Alt+H)
    float    holsterKeyHoldSec   = 0.0f;
    uint32_t holsterPadMask      = 0;                           // Default: None
    float    holsterPadHoldSec   = 0.0f;

    bool     fxDisabled[kFxCount]   = {};
    KeyBind  fxKeys[kFxCount]       = {}; // Optional keyboard shortcut per effect (default: None)
    float    fxKeyHoldSec[kFxCount] = {}; // Required keyboard hold seconds per effect (0 = tap)
    uint32_t fxPadMasks[kFxCount]   = {}; // Optional controller button/combo per effect (default: None)
    float    fxPadHoldSec[kFxCount] = {}; // Required controller hold seconds per effect (0 = tap)
};

static HudConfig g_cfg;
static bool      g_autoApply         = true;
static int       g_rebindingSlot     = -1; // -1=none, 0=Master HUD KB, 1..13=fx[i] KB, 100=Master HUD Pad, 101..113=fx[i] Pad
static uint32_t  g_padCapInitial     = 0;  // Buttons already held when capture started
static uint32_t  g_padCapAccum       = 0;  // Accumulated single button or multi-button combo during live capture
static bool      g_initialized       = false;
static char      g_iniPath[MAX_PATH] = {};
static char      g_statusMsg[160]    = "Ready";

// Engine & Hook State
static HMODULE           g_fc3Mod            = nullptr;
static uintptr_t         g_fc3Base           = 0;
static bool              g_initAttempted     = false;
static bool              g_sigHudUpdateOk    = false;
static bool              g_sigSubElemsOk     = false;
static bool              g_sigTagWallhackOk  = false;
static bool              g_tagWallhackPatched= false;
static bool              g_sigTagIconOk      = false;
static uintptr_t         g_addrDisableTagIcon= 0;
static bool              g_tagIconApplied    = false;

// Native Flashlight Hook State (CPlayerHeadlightComponent::Update +0x010E0EDD)
static bool              g_sigHeadlightOk    = false;
static bool              g_flHookInstalled   = false;
static uint8_t           g_origFlBytes[5]    = {};
static uint8_t          *g_flStubMem         = nullptr;
static std::atomic<int>  g_inFlHookCount{ 0 };
static std::atomic<int>  g_flOverrideMode{ 0 };      // 0=Auto, 1=Force ON, 2=Force OFF
static std::atomic<bool> g_flWantManualOnly{ false };
static std::atomic<bool> g_flVanillaDarkZone{ false };
static std::atomic<bool> g_flActualOn{ false };
static bool              g_flPrevVanillaDark = false;

// Native Weapon Holster Lock State (executed strictly on game's main thread inside on_headlight_eval)
static bool              g_sigHolsterOk        = false;
static std::atomic<bool> g_holsterWantLocked{ false };
static std::atomic<bool> g_holsterWantHideRet{ true };
static std::atomic<bool> g_holsterHideRetNow{ false };
static std::atomic<bool> g_holsterInSafeZone{ false };
static std::atomic<bool> g_holsterIsEmpty{ false };
static bool              g_holsterAppliedByMod = false;
static DWORD             g_holsterLastActMs    = 0;

static bool              g_hudHookInstalled  = false;
static uint8_t           g_origHudUpdate[5]  = {};
static uint8_t          *g_hudStubMem        = nullptr;
static std::atomic<int>  g_inHookCount{ 0 };
static std::atomic<bool> g_wantHudHidden{ false };
static std::atomic<bool> g_wantKeepWheel{ true };

struct TrackedHudElem
{
    uintptr_t elem          = 0;
    uintptr_t movie         = 0;
    uint8_t   prevVis41     = 0;
    bool      prevHidden    = false;
    bool      prevKeepWheel = true;
    bool      prevHideRet   = false;
};

static constexpr int  kMaxTrackedHudElems = 8;
static TrackedHudElem g_trackedElems[kMaxTrackedHudElems];

// Gameplay & Hotkey Hold/Edge Tracking
struct HoldTracker
{
    bool  prevDown      = false;
    bool  holdTriggered = false;
    DWORD holdStartMs   = 0;

    void reset()
    {
        prevDown      = false;
        holdTriggered = false;
        holdStartMs   = 0;
    }

    bool poll(bool down, float holdSec, DWORD nowMs)
    {
        bool fired = false;
        DWORD reqMs = (holdSec > 0.005f)
            ? static_cast<DWORD>(std::lround(std::min(holdSec, 10.0f) * 1000.0f))
            : 0u;
        if (reqMs == 0u)
        {
            if (down && !prevDown)
                fired = true;
            holdTriggered = false;
        }
        else
        {
            if (down)
            {
                if (!prevDown)
                {
                    holdStartMs   = nowMs;
                    holdTriggered = false;
                }
                else if (!holdTriggered && (nowMs - holdStartMs) >= reqMs)
                {
                    fired         = true;
                    holdTriggered = true;
                }
            }
            else
            {
                holdTriggered = false;
            }
        }
        prevDown = down;
        return fired;
    }
};

static bool               g_wasInGameplay         = false;
static HoldTracker        g_hudKbHold;
static HoldTracker        g_hudPadHold;
static HoldTracker        g_flKbHold;
static HoldTracker        g_flPadHold;
static HoldTracker        g_holKbHold;
static HoldTracker        g_holPadHold;
static HoldTracker        g_fxKbHold[kFxCount];
static HoldTracker        g_fxPadHold[kFxCount];
static PFN_XInputGetState g_xinputGetState        = nullptr;
static bool               g_xinputResolved        = false;
static bool               g_overlayOpen           = false;
static DWORD              g_lastOverlayDrawMs     = 0;

static float clamp_hold_sec(float v)
{
    if (!std::isfinite(v) || v < 0.005f) return 0.0f;
    return std::min(v, 10.0f);
}

// ============================================================================
// Safe Memory Helpers
// ============================================================================
static bool is_readable(uintptr_t addr, size_t len)
{
    if (addr < 0x10000) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQuery(reinterpret_cast<LPCVOID>(addr), &mbi, sizeof(mbi)))
        return false;
    if (mbi.State != MEM_COMMIT) return false;
    if (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return false;
    uintptr_t end = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
    return (addr + len) <= end;
}

static bool is_writable(uintptr_t addr, size_t len)
{
    if (addr < 0x10000) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQuery(reinterpret_cast<LPCVOID>(addr), &mbi, sizeof(mbi)))
        return false;
    if (mbi.State != MEM_COMMIT) return false;
    constexpr DWORD kWritable =
        PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    if ((mbi.Protect & kWritable) == 0 || (mbi.Protect & PAGE_GUARD))
        return false;
    uintptr_t end = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
    return (addr + len) <= end;
}

static bool write_u32_safe(uintptr_t addr, uint32_t val)
{
    if (!is_writable(addr, sizeof(uint32_t))) return false;
    *reinterpret_cast<volatile uint32_t *>(addr) = val;
    return true;
}

static bool is_world_active()
{
    if (!g_fc3Base) return false;
    if (!is_readable(g_fc3Base + kRvaServiceRoot, sizeof(uintptr_t))) return false;
    uintptr_t root = *reinterpret_cast<const uintptr_t *>(g_fc3Base + kRvaServiceRoot);
    if (!root || !is_readable(root + 0x6C, 1)) return false;
    return (*reinterpret_cast<const uint8_t *>(root + 0x6C)) != 0;
}

static bool is_game_paused()
{
    if (!g_fc3Base) return false;
    if (!is_readable(g_fc3Base + kRvaGameClock, sizeof(uintptr_t))) return false;
    uintptr_t clk = *reinterpret_cast<const uintptr_t *>(g_fc3Base + kRvaGameClock);
    if (!clk || !is_readable(clk + 0x58, 1)) return false;
    return (*reinterpret_cast<const uint8_t *>(clk + 0x58)) != 0;
}

static bool is_fc3_foreground()
{
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId();
}

static bool patch_code_byte(uintptr_t addr, uint8_t value)
{
    if (!is_readable(addr, 1)) return false;
    uint8_t *p = reinterpret_cast<uint8_t *>(addr);
    if (*p == value) return true;
    DWORD oldProt = 0, dummy = 0;
    if (!VirtualProtect(p, 1, PAGE_EXECUTE_READWRITE, &oldProt))
        return false;
    *p = value;
    VirtualProtect(p, 1, oldProt, &dummy);
    FlushInstructionCache(GetCurrentProcess(), p, 1);
    return true;
}

static void apply_native_tag_patches(bool forceRestore = false)
{
    if (!g_fc3Base) return;

    if (g_sigTagWallhackOk)
    {
        bool wantNoWallhack = !forceRestore && g_cfg.fxDisabled[kFxTagWallhack];
        if (wantNoWallhack != g_tagWallhackPatched || forceRestore)
        {
            // CFCXTaggingComponent::UpdateHighlight (+0x01ABD014): 74 (je) <-> EB (jmp -> TurnHighlightOff)
            // CFCXTaggingComponent::TurnHighlightOn (+0x01ABCEC4): 75 (jne) <-> EB (jmp -> early return)
            bool ok1 = patch_code_byte(g_fc3Base + kRvaTagUpdateHl + 4, wantNoWallhack ? 0xEBu : 0x74u);
            bool ok2 = patch_code_byte(g_fc3Base + kRvaTagTurnOnHl + 4, wantNoWallhack ? 0xEBu : 0x75u);
            if (ok1 && ok2)
                g_tagWallhackPatched = wantNoWallhack;
        }
    }

    if (g_sigTagIconOk && g_addrDisableTagIcon != 0)
    {
        bool wantNoIcons = !forceRestore && g_cfg.fxDisabled[kFxTagIcons];
        if (wantNoIcons || g_tagIconApplied || forceRestore)
        {
            if (write_u32_safe(g_addrDisableTagIcon, wantNoIcons ? 1u : 0u))
                g_tagIconApplied = wantNoIcons;
        }
    }
}

static void publish_fx_mask()
{
    uint32_t mask = 0;
    for (uint32_t i = 0; i < kFxShaderCount; ++i)
    {
        if (g_cfg.fxDisabled[i])
            mask |= (1u << i);
    }
    // When HUD is hidden and "Keep Menus Visible" is unchecked, also hide the UI/Menu shader layer
    // while in-world (never hides the Main Menu if the player quits back to title screen).
    if (g_cfg.hudHidden && !g_cfg.keepMenusVisible && is_world_active())
        mask |= (1u << kFxCrosshairPrompts);
    g_activeBlockMask.store(mask, std::memory_order_release);
    apply_native_tag_patches(false);
}

// ============================================================================
// ReShade D3D11 Pipeline & Draw Callbacks (Zero Virtual Calls, Lock-Free Draw)
// ============================================================================
static void on_init_pipeline(reshade::api::device *, reshade::api::pipeline_layout,
                             uint32_t subobject_count,
                             const reshade::api::pipeline_subobject *subobjects,
                             reshade::api::pipeline pipeline)
{
    if (pipeline.handle == 0 || !subobjects || subobject_count == 0)
        return;

    uint32_t combinedMask = 0;
    for (uint32_t i = 0; i < subobject_count; ++i)
    {
        if (subobjects[i].type == reshade::api::pipeline_subobject_type::pixel_shader &&
            subobjects[i].data != nullptr && subobjects[i].count > 0)
        {
            const auto *desc = static_cast<const reshade::api::shader_desc *>(subobjects[i].data);
            if (desc->code != nullptr && desc->code_size > 0)
            {
                uint32_t crc = calc_crc32(desc->code, desc->code_size);
                combinedMask |= lookup_ps_group_mask(crc);
            }
        }
    }

    if (combinedMask != 0)
    {
        AcquireSRWLockExclusive(&g_pipeLock);
        g_trackedPipelines[pipeline.handle] = combinedMask;
        g_trackedCount.store(static_cast<uint32_t>(g_trackedPipelines.size()), std::memory_order_release);
        ReleaseSRWLockExclusive(&g_pipeLock);
    }
}

static void on_destroy_pipeline(reshade::api::device *, reshade::api::pipeline pipeline)
{
    if (pipeline.handle == 0 || g_trackedCount.load(std::memory_order_acquire) == 0)
        return;

    AcquireSRWLockExclusive(&g_pipeLock);
    if (g_trackedPipelines.erase(pipeline.handle) > 0)
        g_trackedCount.store(static_cast<uint32_t>(g_trackedPipelines.size()), std::memory_order_release);
    ReleaseSRWLockExclusive(&g_pipeLock);
}

static void on_bind_pipeline(reshade::api::command_list *cmd_list,
                             reshade::api::pipeline_stage stages,
                             reshade::api::pipeline pipeline)
{
    if (!cmd_list) return;
    if ((static_cast<uint32_t>(stages) &
         static_cast<uint32_t>(reshade::api::pipeline_stage::pixel_shader)) == 0)
        return;

    uint32_t mask = 0;
    if (pipeline.handle != 0 && g_trackedCount.load(std::memory_order_acquire) > 0)
    {
        AcquireSRWLockShared(&g_pipeLock);
        auto it = g_trackedPipelines.find(pipeline.handle);
        if (it != g_trackedPipelines.end())
            mask = it->second;
        ReleaseSRWLockShared(&g_pipeLock);
    }
    set_cmd_ps_mask(reinterpret_cast<uintptr_t>(cmd_list), mask);
}

static bool on_draw(reshade::api::command_list *cmd_list,
                    uint32_t, uint32_t, uint32_t, uint32_t)
{
    uint32_t active = g_activeBlockMask.load(std::memory_order_relaxed);
    if (active == 0 || !cmd_list) return false;
    return (get_cmd_ps_mask(reinterpret_cast<uintptr_t>(cmd_list)) & active) != 0;
}

static bool on_draw_indexed(reshade::api::command_list *cmd_list,
                            uint32_t, uint32_t, uint32_t, int32_t, uint32_t)
{
    uint32_t active = g_activeBlockMask.load(std::memory_order_relaxed);
    if (active == 0 || !cmd_list) return false;
    return (get_cmd_ps_mask(reinterpret_cast<uintptr_t>(cmd_list)) & active) != 0;
}

static void on_reset_command_list(reshade::api::command_list *cmd_list)
{
    if (cmd_list)
        set_cmd_ps_mask(reinterpret_cast<uintptr_t>(cmd_list), 0);
}

static void on_destroy_command_list(reshade::api::command_list *cmd_list)
{
    if (cmd_list)
        clear_cmd_slot(reinterpret_cast<uintptr_t>(cmd_list));
}

// ============================================================================
// Main-Thread Sub-Element Mask Hook on CHudElement::Update (+0x01052960)
// Keeps MainHud.feu alive (+0x41 == 1) and hides individual sub-elements via
// upper-32 bit kModHideBitHi in [elem + 0x88 + idx*0x10 + 4], leaving index 9
// ("inventory" = Weapon & Syringe Radial Wheel) natively openable on 1st press.
// ============================================================================
static void publish_hud_state()
{
    g_wantHudHidden.store(g_cfg.hudHidden, std::memory_order_release);
    g_wantKeepWheel.store(g_cfg.keepWeaponWheel && g_cfg.keepMenusVisible, std::memory_order_release);
    g_flWantManualOnly.store(g_cfg.flManualOnly, std::memory_order_release);
    g_holsterWantHideRet.store(g_cfg.holsterHideReticle, std::memory_order_release);
    if (!g_cfg.holsterHideReticle)
        g_holsterHideRetNow.store(false, std::memory_order_release);
    else if (g_holsterWantLocked.load(std::memory_order_acquire))
        g_holsterHideRetNow.store(true, std::memory_order_release);
    publish_fx_mask();
}

static void toggle_flashlight_smart(const char *source)
{
    bool curOn         = g_flActualOn.load(std::memory_order_acquire);
    bool inDarkZone    = g_flVanillaDarkZone.load(std::memory_order_acquire);
    int  curMode       = g_flOverrideMode.load(std::memory_order_acquire);
    bool effectivelyOn = curOn || (curMode == 1);

    int newMode = 0;
    if (!effectivelyOn)
        newMode = 1;
    else
        newMode = (inDarkZone && !g_cfg.flManualOnly) ? 2 : 0;

    g_flOverrideMode.store(newMode, std::memory_order_release);
    if (newMode == 1)
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Flashlight ON (%s)", source);
    else if (newMode == 2)
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Flashlight OFF - Cave Override (%s)", source);
    else
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Flashlight OFF (%s)", source);
}

static void toggle_holster_lock(const char *source)
{
    bool next = !g_holsterWantLocked.load(std::memory_order_acquire);
    g_holsterWantLocked.store(next, std::memory_order_release);
    g_holsterHideRetNow.store(next && g_cfg.holsterHideReticle, std::memory_order_release);
    if (next)
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Weapon Holstered - Locked (%s)", source);
    else
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Weapon Drawn - Unlocked (%s)", source);
}

static uintptr_t invoke_entity_get_component(uintptr_t fnAddr, uintptr_t entity, uintptr_t typeIdPtr)
{
    uintptr_t result = entity;
    __asm__ __volatile__(
        "pushl %%edx\n\t"
        "call *%%ecx\n\t"
        : "+a"(result), "+c"(fnAddr), "+d"(typeIdPtr)
        :
        : "cc", "memory"
    );
    return result;
}

static uintptr_t get_pawn_gosm(uintptr_t pawnComp)
{
    if (!is_readable(pawnComp, sizeof(uintptr_t)))
        return 0;
    uintptr_t vtbl = *reinterpret_cast<const uintptr_t *>(pawnComp);
    if (!is_readable(vtbl + 0x78, sizeof(uintptr_t)))
        return 0;
    uintptr_t fnGetGosm = *reinterpret_cast<const uintptr_t *>(vtbl + 0x78);
    if (fnGetGosm < 0x10000u)
        return 0;
    using fn_this_t = uintptr_t (__thiscall *)(uintptr_t);
    return reinterpret_cast<fn_this_t>(fnGetGosm)(pawnComp);
}

static bool invoke_wpn_smooth_draw(uintptr_t fnAddr, uintptr_t wpn)
{
    uint8_t ok = 0;
    __asm__ __volatile__(
        "call *%%ecx\n\t"
        : "=a"(ok), "+c"(fnAddr)
        : "S"(wpn)
        : "edx", "cc", "memory"
    );
    return ok != 0;
}

static void update_holster_on_main_thread(uintptr_t headlightComp)
{
    if (!g_sigHolsterOk || g_fc3Base == 0)
        return;
    if (!is_world_active() || is_game_paused())
        return;

    // [headlightComp + 0x04] = CComponent::m_pOwnerEntityRef (Jason's CEntity*; +0x14 is the SpotLight child entity!)
    if (!is_readable(headlightComp + 0x04, sizeof(uintptr_t)))
        return;
    uintptr_t entRef = *reinterpret_cast<const uintptr_t *>(headlightComp + 0x04);
    if (!is_readable(entRef + 0x0C, sizeof(uintptr_t)))
        return;
    uintptr_t playerEnt = *reinterpret_cast<const uintptr_t *>(entRef + 0x0C);
    if (playerEnt < 0x10000u)
        return;

    using fn_get_type_t = uintptr_t (__cdecl *)();
    auto fnGetPawnType = reinterpret_cast<fn_get_type_t>(g_fc3Base + kRvaGetPawnTypeInfo);
    uintptr_t typeInfo = fnGetPawnType();
    if (typeInfo < 0x10000u)
        return;

    uintptr_t pawnComp = invoke_entity_get_component(
        g_fc3Base + kRvaEntityGetComp, playerEnt, typeInfo + 0x14);
    if (!is_readable(pawnComp + 0x24, sizeof(uintptr_t)))
        return;

    uintptr_t pawnData = *reinterpret_cast<const uintptr_t *>(pawnComp + 0x24);
    if (!is_readable(pawnData + 0x0400, sizeof(int32_t)) ||
        !is_writable(pawnData + 0x0BE4, 0xB0))
        return;

    uintptr_t wpn = pawnData + 0x0BE4;
    volatile uint8_t *pAllLock = reinterpret_cast<volatile uint8_t *>(pawnData + 0x0C8F);
    volatile uint8_t *pWpnLock = reinterpret_cast<volatile uint8_t *>(pawnData + 0x0C90);
    int32_t wpnState = *reinterpret_cast<const volatile int32_t *>(wpn + 0x40);
    int32_t safeZone = *reinterpret_cast<const volatile int32_t *>(pawnData + 0x0400);

    g_holsterInSafeZone.store(safeZone == 2, std::memory_order_release);
    g_holsterIsEmpty.store(wpnState == 0, std::memory_order_release);

    using fn_holster_t   = void (__stdcall *)(uintptr_t, int);
    using fn_draw_t      = void (__stdcall *)(uintptr_t);
    using fn_send_gosm_t = void (__stdcall *)(uintptr_t, uint32_t);
    auto fnHolster  = reinterpret_cast<fn_holster_t>(g_fc3Base + kRvaWpnHolster);
    auto fnDraw     = reinterpret_cast<fn_draw_t>(g_fc3Base + kRvaWpnDraw);
    auto fnSendGosm = reinterpret_cast<fn_send_gosm_t>(g_fc3Base + kRvaSendGosmSignal);

    bool wantLock = g_holsterWantLocked.load(std::memory_order_acquire);
    g_holsterHideRetNow.store(
        wantLock && g_holsterWantHideRet.load(std::memory_order_acquire) && (wpnState != 2),
        std::memory_order_release);
    if (wantLock)
    {
        bool freshLock = !g_holsterAppliedByMod;
        g_holsterAppliedByMod = true;
        if (*pAllLock == 0u)
        {
            if (wpnState == 1)
            {
                DWORD now = GetTickCount();
                if (freshLock || (now - g_holsterLastActMs) >= 1500u)
                {
                    g_holsterLastActMs = now;
                    uintptr_t gosm = get_pawn_gosm(pawnComp);
                    if (gosm >= 0x10000u)
                    {
                        fnSendGosm(gosm, kGosmSigHolsterSmooth);
                    }
                    else
                    {
                        *pWpnLock = 0u;
                        fnHolster(wpn, 0);
                    }
                }
            }
            *pWpnLock = 1u;
        }
    }
    else if (g_holsterAppliedByMod)
    {
        g_holsterAppliedByMod = false;
        if (safeZone != 2)
        {
            *pWpnLock = 0u;
            if (*pAllLock == 0u && wpnState == 0)
            {
                g_holsterLastActMs = GetTickCount();
                invoke_wpn_smooth_draw(g_fc3Base + kRvaWpnSmoothDraw, wpn);
                *reinterpret_cast<volatile int32_t *>(wpn + 0x44) = 1;
                uintptr_t gosm = get_pawn_gosm(pawnComp);
                if (gosm >= 0x10000u)
                    fnSendGosm(gosm, kGosmSigDrawSmooth);
                else
                    fnDraw(wpn);
            }
        }
    }
}

static uint32_t __stdcall on_headlight_eval(uintptr_t comp, uintptr_t paramsSvc)
{
    g_inFlHookCount.fetch_add(1, std::memory_order_acq_rel);

    update_holster_on_main_thread(comp);

    uint8_t vanillaOn = *reinterpret_cast<const volatile uint8_t *>(comp + 0x34);
    bool darkNow      = (vanillaOn != 0u);
    g_flVanillaDarkZone.store(darkNow, std::memory_order_release);

    uint8_t desired = vanillaOn;
    if (paramsSvc != 0u)
    {
        int  mode       = g_flOverrideMode.load(std::memory_order_acquire);
        bool manualOnly = g_flWantManualOnly.load(std::memory_order_acquire);

        if (mode == 2 && !manualOnly && g_flPrevVanillaDark && !darkNow)
        {
            g_flOverrideMode.compare_exchange_strong(mode, 0, std::memory_order_acq_rel);
            mode = 0;
        }

        if (mode == 1)
            desired = 1u;
        else if (mode == 2)
            desired = 0u;
        else if (manualOnly)
            desired = 0u;

        if (desired != vanillaOn)
            *reinterpret_cast<volatile uint8_t *>(comp + 0x34) = desired;
    }

    g_flPrevVanillaDark = darkNow;
    g_flActualOn.store(desired != 0u, std::memory_order_release);
    g_inFlHookCount.fetch_sub(1, std::memory_order_acq_rel);
    return static_cast<uint32_t>(desired);
}

static void install_flashlight_hook(uintptr_t base)
{
    if (!g_sigHeadlightOk || g_flHookInstalled)
        return;

    uint8_t *target = reinterpret_cast<uint8_t *>(base + kRvaHeadlightEval);
    memcpy(g_origFlBytes, target, 5);

    uint8_t *mem = reinterpret_cast<uint8_t *>(
        VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!mem) return;

    uint8_t *p = mem;
    *p++ = 0x51; // push ecx
    *p++ = 0x52; // push edx
    *p++ = 0x56; // push esi (arg1: CFCXPlayerParamsService*)
    *p++ = 0x57; // push edi (arg0: CPlayerHeadlightComponent*)
    *p++ = 0xE8; // call on_headlight_eval
    int32_t relCall = static_cast<int32_t>(
        reinterpret_cast<uintptr_t>(&on_headlight_eval) -
        (reinterpret_cast<uintptr_t>(p) + 4));
    memcpy(p, &relCall, 4); p += 4;
    *p++ = 0x5A; // pop edx
    *p++ = 0x59; // pop ecx
    *p++ = 0x84; *p++ = 0xC0; // test al, al
    *p++ = 0xE9; // jmp target+5
    int32_t relBack = static_cast<int32_t>(
        (reinterpret_cast<uintptr_t>(target) + 5) -
        (reinterpret_cast<uintptr_t>(p) + 4));
    memcpy(p, &relBack, 4); p += 4;

    FlushInstructionCache(GetCurrentProcess(), mem, 64);

    DWORD oldProt = 0, dummy = 0;
    if (!VirtualProtect(target, 5, PAGE_EXECUTE_READWRITE, &oldProt))
    {
        VirtualFree(mem, 0, MEM_RELEASE);
        return;
    }

    uint8_t jmpPatch[5] = { 0xE9, 0, 0, 0, 0 };
    int32_t relStub = static_cast<int32_t>(
        reinterpret_cast<uintptr_t>(mem) - (reinterpret_cast<uintptr_t>(target) + 5));
    memcpy(jmpPatch + 1, &relStub, 4);
    memcpy(target, jmpPatch, 5);

    VirtualProtect(target, 5, oldProt, &dummy);
    FlushInstructionCache(GetCurrentProcess(), target, 5);

    g_flStubMem       = mem;
    g_flHookInstalled = true;
}

static void uninstall_flashlight_hook()
{
    g_flOverrideMode.store(0, std::memory_order_release);
    g_flWantManualOnly.store(false, std::memory_order_release);
    g_holsterWantLocked.store(false, std::memory_order_release);
    g_holsterHideRetNow.store(false, std::memory_order_release);
    g_holsterAppliedByMod = false;

    if (g_flHookInstalled && g_fc3Base != 0)
    {
        uint8_t *target = reinterpret_cast<uint8_t *>(g_fc3Base + kRvaHeadlightEval);
        DWORD oldProt = 0, dummy = 0;
        if (VirtualProtect(target, 5, PAGE_EXECUTE_READWRITE, &oldProt))
        {
            memcpy(target, g_origFlBytes, 5);
            VirtualProtect(target, 5, oldProt, &dummy);
            FlushInstructionCache(GetCurrentProcess(), target, 5);
        }
        g_flHookInstalled = false;
        for (int i = 0; i < 50 && g_inFlHookCount.load(std::memory_order_acquire) > 0; ++i)
            Sleep(1);
        Sleep(10);
    }

    if (g_flStubMem)
    {
        VirtualFree(g_flStubMem, 0, MEM_RELEASE);
        g_flStubMem = nullptr;
    }
}

static void __stdcall on_hud_update_tick(uintptr_t elem)
{
    g_inHookCount.fetch_add(1, std::memory_order_acq_rel);

    if (elem >= 0x10000 &&
        is_readable(elem, kHudSubElemOffset + kHudSubElemCount * kHudSubElemStride) &&
        is_writable(elem + kHudSubElemOffset, kHudSubElemCount * kHudSubElemStride))
    {
        uintptr_t movie  = *reinterpret_cast<const uintptr_t *>(elem + 0x08);
        uint8_t   loaded = *reinterpret_cast<const uint8_t *>(elem + 0x40);
        uint8_t   vis41  = *reinterpret_cast<const uint8_t *>(elem + 0x41);

        if (movie != 0 && loaded != 0)
        {
            bool wantHidden = g_wantHudHidden.load(std::memory_order_acquire);
            bool keepWheel  = g_wantKeepWheel.load(std::memory_order_acquire);
            bool hideRet    = g_holsterHideRetNow.load(std::memory_order_acquire);

            TrackedHudElem *slot = nullptr;
            for (int i = 0; i < kMaxTrackedHudElems; ++i)
            {
                if (g_trackedElems[i].elem == elem) { slot = &g_trackedElems[i]; break; }
            }
            bool isNew = false;
            if (!slot)
            {
                for (int i = 0; i < kMaxTrackedHudElems; ++i)
                {
                    if (g_trackedElems[i].elem == 0) { slot = &g_trackedElems[i]; isNew = true; break; }
                }
                if (!slot) { slot = &g_trackedElems[0]; isNew = true; }
                slot->elem = elem;
            }

            bool forceDirty = isNew ||
                              (slot->movie != movie) ||
                              (vis41 != 0 && slot->prevVis41 == 0) ||
                              (slot->prevHidden != wantHidden) ||
                              (slot->prevKeepWheel != keepWheel) ||
                              (slot->prevHideRet != hideRet);

            slot->movie         = movie;
            slot->prevVis41     = vis41;
            slot->prevHidden    = wantHidden;
            slot->prevKeepWheel = keepWheel;
            slot->prevHideRet   = hideRet;

            for (uint32_t idx = 0; idx < kHudSubElemCount; ++idx)
            {
                // Slots 0, 5, 19 have empty string names in FC3's table (+0x021855A8)
                if (idx == 0 || idx == 5 || idx == 19)
                    continue;

                bool hideThis = (wantHidden && !(keepWheel && idx == kHudSubIdxInventory)) ||
                                (hideRet && idx == kHudSubIdxReticule);
                uintptr_t entry = elem + kHudSubElemOffset + idx * kHudSubElemStride;
                volatile uint32_t *pHi    = reinterpret_cast<volatile uint32_t *>(entry + 4);
                volatile uint8_t  *pDirty = reinterpret_cast<volatile uint8_t *>(entry + 8);

                uint32_t hi    = *pHi;
                uint32_t newHi = hideThis ? (hi | kModHideBitHi) : (hi & ~kModHideBitHi);

                if (newHi != hi)
                {
                    *pHi    = newHi;
                    *pDirty = 1;
                }
                else if (forceDirty && hideThis && vis41 != 0)
                {
                    *pDirty = 1;
                }
            }
        }
    }

    g_inHookCount.fetch_sub(1, std::memory_order_acq_rel);
}

static void install_hud_hook(uintptr_t base)
{
    if (!g_sigHudUpdateOk || !g_sigSubElemsOk || g_hudHookInstalled)
        return;

    uint8_t *target = reinterpret_cast<uint8_t *>(base + kRvaHudUpdate);
    memcpy(g_origHudUpdate, target, 5);

    uint8_t *mem = reinterpret_cast<uint8_t *>(
        VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!mem) return;

    uint8_t *p = mem;
    *p++ = 0x60; // pushad
    *p++ = 0x9C; // pushfd
    *p++ = 0x51; // push ecx (CHudElement* this, cleaned by __stdcall)
    *p++ = 0xE8; // call on_hud_update_tick
    int32_t relCall = static_cast<int32_t>(
        reinterpret_cast<uintptr_t>(&on_hud_update_tick) -
        (reinterpret_cast<uintptr_t>(p) + 4));
    memcpy(p, &relCall, 4); p += 4;
    *p++ = 0x9D; // popfd
    *p++ = 0x61; // popad
    memcpy(p, g_origHudUpdate, 5); p += 5;
    *p++ = 0xE9; // jmp target+5
    int32_t relBack = static_cast<int32_t>(
        (reinterpret_cast<uintptr_t>(target) + 5) -
        (reinterpret_cast<uintptr_t>(p) + 4));
    memcpy(p, &relBack, 4); p += 4;

    FlushInstructionCache(GetCurrentProcess(), mem, 64);

    DWORD oldProt = 0, dummy = 0;
    if (!VirtualProtect(target, 5, PAGE_EXECUTE_READWRITE, &oldProt))
    {
        VirtualFree(mem, 0, MEM_RELEASE);
        return;
    }

    uint8_t jmpPatch[5] = { 0xE9, 0, 0, 0, 0 };
    int32_t relStub = static_cast<int32_t>(
        reinterpret_cast<uintptr_t>(mem) - (reinterpret_cast<uintptr_t>(target) + 5));
    memcpy(jmpPatch + 1, &relStub, 4);
    memcpy(target, jmpPatch, 5);

    VirtualProtect(target, 5, oldProt, &dummy);
    FlushInstructionCache(GetCurrentProcess(), target, 5);

    g_hudStubMem       = mem;
    g_hudHookInstalled = true;
}

static void uninstall_hud_hook()
{
    g_wantHudHidden.store(false, std::memory_order_release);
    apply_native_tag_patches(true);
    uninstall_flashlight_hook();

    if (g_hudHookInstalled && g_fc3Base != 0)
    {
        uint8_t *target = reinterpret_cast<uint8_t *>(g_fc3Base + kRvaHudUpdate);
        DWORD oldProt = 0, dummy = 0;
        if (VirtualProtect(target, 5, PAGE_EXECUTE_READWRITE, &oldProt))
        {
            memcpy(target, g_origHudUpdate, 5);
            VirtualProtect(target, 5, oldProt, &dummy);
            FlushInstructionCache(GetCurrentProcess(), target, 5);
        }
        g_hudHookInstalled = false;
        for (int i = 0; i < 50 && g_inHookCount.load(std::memory_order_acquire) > 0; ++i)
            Sleep(1);
        Sleep(10);
    }

    // Clear our upper-32 mask bit from any tracked CHudElement before unloading
    for (int i = 0; i < kMaxTrackedHudElems; ++i)
    {
        uintptr_t elem = g_trackedElems[i].elem;
        if (elem >= 0x10000 && is_writable(elem + kHudSubElemOffset, kHudSubElemCount * kHudSubElemStride))
        {
            for (uint32_t idx = 0; idx < kHudSubElemCount; ++idx)
            {
                uintptr_t entry = elem + kHudSubElemOffset + idx * kHudSubElemStride;
                volatile uint32_t *pHi    = reinterpret_cast<volatile uint32_t *>(entry + 4);
                volatile uint8_t  *pDirty = reinterpret_cast<volatile uint8_t *>(entry + 8);
                if ((*pHi & kModHideBitHi) != 0)
                {
                    *pHi &= ~kModHideBitHi;
                    *pDirty = 1;
                }
            }
        }
        g_trackedElems[i] = TrackedHudElem{};
    }

    if (g_hudStubMem)
    {
        VirtualFree(g_hudStubMem, 0, MEM_RELEASE);
        g_hudStubMem = nullptr;
    }
}

// ============================================================================
// Engine Verification & XInput Discovery
// ============================================================================
static bool check_bytes(uintptr_t addr, const uint8_t *pat, const char *mask, size_t len)
{
    if (!is_readable(addr, len)) return false;
    const uint8_t *p = reinterpret_cast<const uint8_t *>(addr);
    for (size_t i = 0; i < len; ++i)
    {
        if (mask[i] == 'x' && p[i] != pat[i])
            return false;
    }
    return true;
}

static void resolve_xinput()
{
    if (g_xinputResolved) return;
    static const char *const kDlls[] = { "xinput1_3.dll", "xinput1_4.dll", "xinput9_1_0.dll" };
    for (const char *name : kDlls)
    {
        HMODULE m = GetModuleHandleA(name);
        if (m)
        {
            auto fn = reinterpret_cast<PFN_XInputGetState>(
                reinterpret_cast<void *>(GetProcAddress(m, "XInputGetState")));
            if (fn)
            {
                g_xinputGetState = fn;
                g_xinputResolved = true;
                return;
            }
        }
    }
}

static void init_engine_hooks()
{
    if (g_initAttempted) return;
    g_fc3Mod = GetModuleHandleA("FC3_d3d11.dll");
    if (!g_fc3Mod) return;
    g_initAttempted = true;
    g_fc3Base = reinterpret_cast<uintptr_t>(g_fc3Mod);

    // 1. CHudElement::Update (+0x01052960)
    static const uint8_t patUpd[] = { 0x55, 0x8B, 0xEC, 0x56, 0x57, 0x8B, 0xF9, 0x80, 0x7F, 0x40, 0x00 };
    g_sigHudUpdateOk = check_bytes(g_fc3Base + kRvaHudUpdate, patUpd, "xxxxxxxxxxx", sizeof(patUpd));

    // 2. CHudElement::SetVisible (+0x01050B00) & SyncElementVisibility (+0x0105246F) confirming 21 sub-elements @ +0x88
    static const uint8_t patElemVis[] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x08, 0x80, 0x7D, 0x08, 0x00, 0x53, 0x56, 0x57 };
    static const uint8_t patSync[]    = { 0xC7, 0x44, 0x24, 0x20, 0, 0, 0, 0, 0xBB, 0x88, 0x00, 0x00, 0x00 };
    g_sigSubElemsOk = check_bytes(g_fc3Base + kRvaHudElemSetVis, patElemVis, "xxxxxxxxxxxxx", sizeof(patElemVis)) &&
                      check_bytes(g_fc3Base + kRvaHudSyncSubElems, patSync, "xxxx????xxxxx", sizeof(patSync));

    // 3. CFCXTaggingComponent::UpdateHighlight (+0x01ABD010) & TurnHighlightOn (+0x01ABCEC0)
    static const uint8_t patTagUpdHl[] = { 0x80, 0x7E, 0x21, 0x00, 0x74, 0x0D, 0x80, 0x7E, 0x24, 0x00, 0x75, 0x07 };
    static const uint8_t patTagOnHl[]  = { 0x80, 0x78, 0x18, 0x00, 0x75, 0x40, 0xC6, 0x40, 0x18, 0x01 };
    g_sigTagWallhackOk = check_bytes(g_fc3Base + kRvaTagUpdateHl, patTagUpdHl, "xxxxxxxxxxxx", sizeof(patTagUpdHl)) &&
                         check_bytes(g_fc3Base + kRvaTagTurnOnHl, patTagOnHl, "xxxxxxxxxx", sizeof(patTagOnHl));

    // 4. CFCXTaggingComponent::UpdateTagIcon (+0x01ABD480) -> extract relocated g_disableTagIcon pointer
    static const uint8_t patTagIcon[] = {
        0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF0, 0x81, 0xEC, 0xE4, 0x00, 0x00, 0x00,
        0x83, 0x3D, 0, 0, 0, 0, 0x00
    };
    if (check_bytes(g_fc3Base + kRvaTagUpdateIcon, patTagIcon, "xxxxxxxxxxxxxx????x", sizeof(patTagIcon)))
    {
        uintptr_t cvarAddr = *reinterpret_cast<const uintptr_t *>(g_fc3Base + kRvaTagUpdateIcon + 14);
        if (is_writable(cvarAddr, sizeof(uint32_t)))
        {
            g_addrDisableTagIcon = cvarAddr;
            g_sigTagIconOk       = true;
        }
    }

    // 5. CPlayerHeadlightComponent::Update (+0x010E0EDD) for Manual Flashlight & Main-Thread Holster Control
    static const uint8_t patHeadlight[11] = {
        0x8A, 0x47, 0x34, 0x84, 0xC0, 0x0F, 0x85, 0xA6, 0x00, 0x00, 0x00
    };
    g_sigHeadlightOk = check_bytes(g_fc3Base + kRvaHeadlightEval, patHeadlight, "xxxxxxxxxxx", sizeof(patHeadlight));

    // 6. Native Weapon Holster Lock APIs (GetPawnTypeInfo, CEntity::GetComponent, Holster, Draw)
    static const uint8_t patPawnType[13] = {
        0xB8, 0x01, 0x00, 0x00, 0x00, 0x84, 0x05, 0, 0, 0, 0, 0x75, 0x1E
    };
    static const uint8_t patGetComp[15] = {
        0x55, 0x8B, 0xEC, 0x51, 0x56, 0x57, 0x8B, 0xF8,
        0xF7, 0x47, 0x60, 0x00, 0x00, 0x20, 0x00
    };
    static const uint8_t patHolster[17] = {
        0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8, 0xA1, 0, 0, 0, 0,
        0x81, 0xEC, 0x8C, 0x00, 0x00, 0x00
    };
    static const uint8_t patDraw[19] = {
        0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8, 0x83, 0xEC, 0x1C, 0x53,
        0x8B, 0x5D, 0x08, 0x8B, 0x83, 0xBC, 0x00, 0x00, 0x00
    };
    static const uint8_t patSmoothDraw[15] = {
        0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x08, 0x80, 0xBE,
        0xAB, 0x00, 0x00, 0x00, 0x00, 0x53, 0x57
    };
    static const uint8_t patSendGosm[15] = {
        0x55, 0x8B, 0xEC, 0x8B, 0x4D, 0x08, 0x83, 0xEC,
        0x1C, 0x80, 0x39, 0x00, 0x53, 0x56, 0x57
    };
    g_sigHolsterOk = g_sigHeadlightOk &&
                     check_bytes(g_fc3Base + kRvaGetPawnTypeInfo, patPawnType,   "xxxxxxx????xx", sizeof(patPawnType)) &&
                     check_bytes(g_fc3Base + kRvaEntityGetComp,   patGetComp,    "xxxxxxxxxxxxxxx", sizeof(patGetComp)) &&
                     check_bytes(g_fc3Base + kRvaWpnHolster,      patHolster,    "xxxxxxx????xxxxxx", sizeof(patHolster)) &&
                     check_bytes(g_fc3Base + kRvaWpnDraw,         patDraw,       "xxxxxxxxxxxxxxxxxxx", sizeof(patDraw)) &&
                     check_bytes(g_fc3Base + kRvaWpnSmoothDraw,   patSmoothDraw, "xxxxxxxxxxxxxxx", sizeof(patSmoothDraw)) &&
                     check_bytes(g_fc3Base + kRvaSendGosmSignal,  patSendGosm,   "xxxxxxxxxxxxxxx", sizeof(patSendGosm));

    // Ensure engine global g_keepHUDHidden stays 0 so MainHud.feu & Weapon Wheel stay active
    write_u32_safe(g_fc3Base + kRvaKeepHudHidden, 0u);

    publish_hud_state();
    install_hud_hook(g_fc3Base);
    install_flashlight_hook(g_fc3Base);

    if (g_hudHookInstalled)
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Active (FC3 DX11 v1.06)");
    else
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Shader filter active");
}

// ============================================================================
// KeyBind Formatting, Serialization & ReShade-Native Polling
// ============================================================================
static bool is_modifier_vk(int vk)
{
    return vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU ||
           vk == VK_LSHIFT || vk == VK_RSHIFT ||
           vk == VK_LCONTROL || vk == VK_RCONTROL ||
           vk == VK_LMENU || vk == VK_RMENU ||
           vk == VK_LWIN || vk == VK_RWIN;
}

static const char *vk_to_label(int vk, char *buf, size_t bufSz)
{
    if (vk >= 'A' && vk <= 'Z')       { snprintf(buf, bufSz, "%c", static_cast<char>(vk)); return buf; }
    if (vk >= '0' && vk <= '9')       { snprintf(buf, bufSz, "%c", static_cast<char>(vk)); return buf; }
    if (vk >= VK_F1 && vk <= VK_F12)  { snprintf(buf, bufSz, "F%d", (vk - VK_F1) + 1); return buf; }
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) { snprintf(buf, bufSz, "Num %d", vk - VK_NUMPAD0); return buf; }
    switch (vk)
    {
    case VK_TAB:        return "Tab";
    case VK_SPACE:      return "Space";
    case VK_RETURN:     return "Enter";
    case VK_INSERT:     return "Insert";
    case VK_DELETE:     return "Delete";
    case VK_HOME:       return "Home";
    case VK_END:        return "End";
    case VK_PRIOR:      return "PageUp";
    case VK_NEXT:       return "PageDown";
    case VK_UP:         return "Up";
    case VK_DOWN:       return "Down";
    case VK_LEFT:       return "Left";
    case VK_RIGHT:      return "Right";
    case VK_MULTIPLY:   return "Num *";
    case VK_ADD:        return "Num +";
    case VK_SUBTRACT:   return "Num -";
    case VK_DECIMAL:    return "Num .";
    case VK_DIVIDE:     return "Num /";
    case VK_OEM_3:      return "`";
    case VK_OEM_MINUS:  return "-";
    case VK_OEM_PLUS:   return "=";
    case VK_OEM_4:      return "[";
    case VK_OEM_6:      return "]";
    case VK_OEM_5:      return "\\";
    case VK_OEM_1:      return ";";
    case VK_OEM_7:      return "'";
    case VK_OEM_COMMA:  return ",";
    case VK_OEM_PERIOD: return ".";
    case VK_OEM_2:      return "/";
    default:            snprintf(buf, bufSz, "Key 0x%02X", vk); return buf;
    }
}

static void format_keybind(const KeyBind &kb, char *out, size_t outSz)
{
    if (kb.vk == 0)
    {
        snprintf(out, outSz, "None");
        return;
    }
    char kbuf[32];
    const char *kname = vk_to_label(kb.vk, kbuf, sizeof(kbuf));
    snprintf(out, outSz, "%s%s%s%s",
             kb.ctrl  ? "Ctrl + "  : "",
             kb.alt   ? "Alt + "   : "",
             kb.shift ? "Shift + " : "",
             kname);
}

static bool is_keybind_triggered(reshade::api::effect_runtime *runtime, const KeyBind &kb)
{
    if (!runtime || kb.vk <= 0 || kb.vk >= 256)
        return false;
    if (!runtime->is_key_pressed(static_cast<uint32_t>(kb.vk)))
        return false;
    bool ctrlDown  = runtime->is_key_down(VK_CONTROL);
    bool altDown   = runtime->is_key_down(VK_MENU);
    bool shiftDown = runtime->is_key_down(VK_SHIFT);
    return (ctrlDown == kb.ctrl) && (altDown == kb.alt) && (shiftDown == kb.shift);
}

static bool is_keybind_down(reshade::api::effect_runtime *runtime, const KeyBind &kb)
{
    if (!runtime || kb.vk <= 0 || kb.vk >= 256)
        return false;
    if (!runtime->is_key_down(static_cast<uint32_t>(kb.vk)))
        return false;
    bool ctrlDown  = runtime->is_key_down(VK_CONTROL);
    bool altDown   = runtime->is_key_down(VK_MENU);
    bool shiftDown = runtime->is_key_down(VK_SHIFT);
    return (ctrlDown == kb.ctrl) && (altDown == kb.alt) && (shiftDown == kb.shift);
}

static bool poll_keybind_with_hold(reshade::api::effect_runtime *runtime, const KeyBind &kb,
                                   float holdSec, HoldTracker &tracker, DWORD nowMs)
{
    if (!runtime || kb.vk <= 0 || kb.vk >= 256)
    {
        tracker.reset();
        return false;
    }
    if (holdSec <= 0.005f)
    {
        tracker.reset();
        return is_keybind_triggered(runtime, kb);
    }
    return tracker.poll(is_keybind_down(runtime, kb), holdSec, nowMs);
}

static void write_keybind_ini(const char *sec, const char *key, const KeyBind &kb)
{
    char buf[64];
    snprintf(buf, sizeof(buf), "%d,%d,%d,%d",
             kb.vk, kb.ctrl ? 1 : 0, kb.alt ? 1 : 0, kb.shift ? 1 : 0);
    WritePrivateProfileStringA(sec, key, buf, g_iniPath);
}

static KeyBind read_keybind_ini(const char *sec, const char *key, const KeyBind &defVal)
{
    char buf[64] = {};
    if (GetPrivateProfileStringA(sec, key, "", buf, sizeof(buf), g_iniPath) > 0)
    {
        int vk = 0, c = 0, a = 0, s = 0;
        if (sscanf(buf, "%d,%d,%d,%d", &vk, &c, &a, &s) == 4)
        {
            KeyBind kb;
            kb.vk    = (vk >= 0 && vk <= 254) ? vk : 0;
            kb.ctrl  = (c != 0);
            kb.alt   = (a != 0);
            kb.shift = (s != 0);
            return kb;
        }
    }
    return defVal;
}

// ============================================================================
// INI Serialization (bin\HudMod.ini)
// ============================================================================
static void init_paths(HMODULE hMod)
{
    char modPath[MAX_PATH] = {};
    GetModuleFileNameA(hMod, modPath, MAX_PATH);
    char *slash = strrchr(modPath, '\\');
    if (!slash) slash = strrchr(modPath, '/');
    if (slash) *(slash + 1) = '\0';
    else modPath[0] = '\0';
    snprintf(g_iniPath, sizeof(g_iniPath), "%sHudMod.ini", modPath);
}

static void save_config_to_ini(const char *msg)
{
    auto wrInt = [](const char *sec, const char *key, int val) {
        char buf[32];
        snprintf(buf, sizeof(buf), "%d", val);
        WritePrivateProfileStringA(sec, key, buf, g_iniPath);
    };
    auto wrFlt = [](const char *sec, const char *key, float val) {
        char buf[32];
        snprintf(buf, sizeof(buf), "%.2f", clamp_hold_sec(val));
        WritePrivateProfileStringA(sec, key, buf, g_iniPath);
    };

    wrInt("HUD", "HideHudOnStartup", g_cfg.hideHudOnStartup ? 1 : 0);
    wrInt("HUD", "KeepMenusVisible", g_cfg.keepMenusVisible ? 1 : 0);
    wrInt("HUD", "KeepWeaponWheel",  g_cfg.keepWeaponWheel ? 1 : 0);
    wrInt("Flashlight", "ManualOnly",  g_cfg.flManualOnly ? 1 : 0);
    wrInt("Flashlight", "ResetOnLoad", g_cfg.flResetOnLoad ? 1 : 0);
    wrInt("Holster",    "ResetOnLoad", g_cfg.holsterResetOnLoad ? 1 : 0);
    wrInt("Holster",    "HideReticle", g_cfg.holsterHideReticle ? 1 : 0);
    write_keybind_ini("Hotkeys", "MasterHudKey", g_cfg.hudKey);
    wrFlt("Hotkeys", "MasterHudKeyHoldSec", g_cfg.hudKeyHoldSec);
    wrInt("Hotkeys", "PadMask",             static_cast<int>(g_cfg.padMask & kPadBitMaskAll));
    wrFlt("Hotkeys", "PadHoldSec",          g_cfg.padHoldSec);
    wrInt("Hotkeys", "PadRequireHold",      (g_cfg.padHoldSec > 0.005f) ? 1 : 0);
    write_keybind_ini("Hotkeys", "FlashlightKey", g_cfg.flKey);
    wrFlt("Hotkeys", "FlashlightKeyHoldSec", g_cfg.flKeyHoldSec);
    wrInt("Hotkeys", "FlashlightPadMask",    static_cast<int>(g_cfg.flPadMask & kPadBitMaskAll));
    wrFlt("Hotkeys", "FlashlightPadHoldSec", g_cfg.flPadHoldSec);
    write_keybind_ini("Hotkeys", "HolsterKey", g_cfg.holsterKey);
    wrFlt("Hotkeys", "HolsterKeyHoldSec",    g_cfg.holsterKeyHoldSec);
    wrInt("Hotkeys", "HolsterPadMask",       static_cast<int>(g_cfg.holsterPadMask & kPadBitMaskAll));
    wrFlt("Hotkeys", "HolsterPadHoldSec",    g_cfg.holsterPadHoldSec);

    for (uint32_t i = 0; i < kFxCount; ++i)
    {
        wrInt("Effects", kFxMeta[i].iniKey, g_cfg.fxDisabled[i] ? 1 : 0);
        char kname[64];
        snprintf(kname, sizeof(kname), "Key_%s", kFxMeta[i].iniKey);
        write_keybind_ini("Hotkeys", kname, g_cfg.fxKeys[i]);
        snprintf(kname, sizeof(kname), "KeyHold_%s", kFxMeta[i].iniKey);
        wrFlt("Hotkeys", kname, g_cfg.fxKeyHoldSec[i]);
        snprintf(kname, sizeof(kname), "Pad_%s", kFxMeta[i].iniKey);
        wrInt("Hotkeys", kname, static_cast<int>(g_cfg.fxPadMasks[i] & kPadBitMaskAll));
        snprintf(kname, sizeof(kname), "PadHold_%s", kFxMeta[i].iniKey);
        wrFlt("Hotkeys", kname, g_cfg.fxPadHoldSec[i]);
    }

    wrInt("General", "AutoApply", g_autoApply ? 1 : 0);

    if (msg && msg[0])
        snprintf(g_statusMsg, sizeof(g_statusMsg), "%s", msg);
}

static uint32_t legacy_pad_mode_to_mask(int pm)
{
    switch (pm)
    {
    case 1:  return (1u << 11);               // D-Pad Down
    case 2:  return (1u << 10);               // D-Pad Up
    case 3:  return (1u << 12);               // D-Pad Left
    case 4:  return (1u << 13);               // D-Pad Right
    case 5:  return (1u << 4) | (1u << 5);    // LB + RB
    case 6:  return (1u << 14);               // Back
    case 7:  return (1u << 15);               // Start
    case 8:  return (1u << 0);                // A
    case 9:  return (1u << 1);                // B
    case 10: return (1u << 2);                // X
    case 11: return (1u << 3);                // Y
    case 12: return (1u << 4);                // LB
    case 13: return (1u << 5);                // RB
    case 14: return (1u << 6);                // LT
    case 15: return (1u << 7);                // RT
    case 16: return (1u << 8);                // LS (L3)
    case 17: return (1u << 9);                // RS (R3)
    case 18: return (1u << 8) | (1u << 9);    // LS + RS
    case 19: return (1u << 4) | (1u << 11);   // LB + D-Pad Down
    case 20: return (1u << 14) | (1u << 11);  // Back + D-Pad Down
    default: return 0u;
    }
}

static void load_config_from_ini()
{
    auto rdBool = [](const char *sec, const char *key, bool defVal) -> bool {
        return GetPrivateProfileIntA(sec, key, defVal ? 1 : 0, g_iniPath) != 0;
    };
    auto rdFlt = [](const char *sec, const char *key, float defVal) -> float {
        char buf[64] = {};
        if (GetPrivateProfileStringA(sec, key, "", buf, sizeof(buf), g_iniPath) > 0)
        {
            char *end = nullptr;
            float v = strtof(buf, &end);
            if (end && end != buf && std::isfinite(v))
                return clamp_hold_sec(v);
        }
        return clamp_hold_sec(defVal);
    };

    g_cfg.hideHudOnStartup = rdBool("HUD", "HideHudOnStartup", false);
    g_cfg.keepMenusVisible = rdBool("HUD", "KeepMenusVisible", true);
    char wheelBuf[16] = {};
    if (GetPrivateProfileStringA("HUD", "KeepWeaponWheel", "", wheelBuf, sizeof(wheelBuf), g_iniPath) > 0)
        g_cfg.keepWeaponWheel = rdBool("HUD", "KeepWeaponWheel", true);
    else
        g_cfg.keepWeaponWheel = rdBool("HUD", "AutoShowWeaponWheel", true);
    g_cfg.hudHidden = g_cfg.hideHudOnStartup;

    // Read unified ReShade-style keybind (with legacy fallback from v1.0/v1.1)
    KeyBind defHud = { 'H', false, true, false };
    char testBuf[64] = {};
    if (GetPrivateProfileStringA("Hotkeys", "MasterHudKey", "", testBuf, sizeof(testBuf), g_iniPath) > 0)
    {
        g_cfg.hudKey = read_keybind_ini("Hotkeys", "MasterHudKey", defHud);
    }
    else if (GetPrivateProfileStringA("Hotkeys", "KbVirtualKey", "", testBuf, sizeof(testBuf), g_iniPath) > 0)
    {
        bool en = rdBool("Hotkeys", "KbHotkeyEnabled", true);
        int vk  = static_cast<int>(GetPrivateProfileIntA("Hotkeys", "KbVirtualKey", 'H', g_iniPath));
        g_cfg.hudKey.vk    = en ? vk : 0;
        g_cfg.hudKey.alt   = rdBool("Hotkeys", "KbAlt", true);
        g_cfg.hudKey.ctrl  = rdBool("Hotkeys", "KbCtrl", false);
        g_cfg.hudKey.shift = rdBool("Hotkeys", "KbShift", false);
    }
    else
    {
        g_cfg.hudKey = defHud;
    }
    g_cfg.hudKeyHoldSec = rdFlt("Hotkeys", "MasterHudKeyHoldSec", 0.0f);

    char padBuf[32] = {};
    if (GetPrivateProfileStringA("Hotkeys", "PadMask", "", padBuf, sizeof(padBuf), g_iniPath) > 0)
    {
        g_cfg.padMask = static_cast<uint32_t>(GetPrivateProfileIntA("Hotkeys", "PadMask", 0, g_iniPath)) & kPadBitMaskAll;
    }
    else
    {
        int pm = static_cast<int>(GetPrivateProfileIntA("Hotkeys", "PadBindMode", 0, g_iniPath));
        g_cfg.padMask = legacy_pad_mode_to_mask(pm);
    }
    char holdBuf[32] = {};
    if (GetPrivateProfileStringA("Hotkeys", "PadHoldSec", "", holdBuf, sizeof(holdBuf), g_iniPath) > 0)
        g_cfg.padHoldSec = rdFlt("Hotkeys", "PadHoldSec", 0.0f);
    else
        g_cfg.padHoldSec = rdBool("Hotkeys", "PadRequireHold", false) ? 0.35f : 0.0f;

    g_cfg.flManualOnly  = rdBool("Flashlight", "ManualOnly",  false);
    g_cfg.flResetOnLoad = rdBool("Flashlight", "ResetOnLoad", true);
    KeyBind defFl       = { 'F', false, true, false };
    g_cfg.flKey         = read_keybind_ini("Hotkeys", "FlashlightKey", defFl);
    g_cfg.flKeyHoldSec  = rdFlt("Hotkeys", "FlashlightKeyHoldSec", 0.0f);
    g_cfg.flPadMask     = static_cast<uint32_t>(GetPrivateProfileIntA("Hotkeys", "FlashlightPadMask", 0, g_iniPath)) & kPadBitMaskAll;
    g_cfg.flPadHoldSec  = rdFlt("Hotkeys", "FlashlightPadHoldSec", 0.0f);

    g_cfg.holsterResetOnLoad = rdBool("Holster", "ResetOnLoad", true);
    g_cfg.holsterHideReticle = rdBool("Holster", "HideReticle", true);
    KeyBind defHol           = { 'H', false, false, false };
    g_cfg.holsterKey         = read_keybind_ini("Hotkeys", "HolsterKey", defHol);
    g_cfg.holsterKeyHoldSec  = rdFlt("Hotkeys", "HolsterKeyHoldSec", 0.0f);
    g_cfg.holsterPadMask     = static_cast<uint32_t>(GetPrivateProfileIntA("Hotkeys", "HolsterPadMask", 0, g_iniPath)) & kPadBitMaskAll;
    g_cfg.holsterPadHoldSec  = rdFlt("Hotkeys", "HolsterPadHoldSec", 0.0f);

    for (uint32_t i = 0; i < kFxCount; ++i)
    {
        g_cfg.fxDisabled[i] = rdBool("Effects", kFxMeta[i].iniKey, false);
        char kname[64];
        snprintf(kname, sizeof(kname), "Key_%s", kFxMeta[i].iniKey);
        g_cfg.fxKeys[i] = read_keybind_ini("Hotkeys", kname, KeyBind{});
        snprintf(kname, sizeof(kname), "KeyHold_%s", kFxMeta[i].iniKey);
        g_cfg.fxKeyHoldSec[i] = rdFlt("Hotkeys", kname, 0.0f);
        snprintf(kname, sizeof(kname), "Pad_%s", kFxMeta[i].iniKey);
        g_cfg.fxPadMasks[i] = static_cast<uint32_t>(GetPrivateProfileIntA("Hotkeys", kname, 0, g_iniPath)) & kPadBitMaskAll;
        snprintf(kname, sizeof(kname), "PadHold_%s", kFxMeta[i].iniKey);
        g_cfg.fxPadHoldSec[i] = rdFlt("Hotkeys", kname, 0.0f);
    }

    g_autoApply = rdBool("General", "AutoApply", true);
    publish_fx_mask();
    publish_hud_state();
}

// ============================================================================
// Controller Poll, Bitmask Formatting & ReShade Per-Frame Callback
// ============================================================================
static uint32_t read_pad_bitmask()
{
    resolve_xinput();
    if (!g_xinputGetState) return 0u;
    for (DWORD i = 0; i < 4; ++i)
    {
        FC3_XINPUT_STATE st{};
        if (g_xinputGetState(i, &st) == ERROR_SUCCESS)
        {
            uint32_t mask = 0u;
            const WORD b = st.Gamepad.wButtons;
            for (int k = 0; k < kNumPadInputs; ++k)
            {
                if (k == 6)      { if (st.Gamepad.bLeftTrigger  > 120) mask |= (1u << 6); }
                else if (k == 7) { if (st.Gamepad.bRightTrigger > 120) mask |= (1u << 7); }
                else if (b & kPadInputs[k].xinputMask)                 mask |= (1u << k);
            }
            return mask;
        }
    }
    return 0u;
}

static void format_pad_mask(uint32_t mask, char *out, size_t outSz)
{
    mask &= kPadBitMaskAll;
    if (mask == 0u)
    {
        snprintf(out, outSz, "None");
        return;
    }
    out[0] = '\0';
    size_t pos = 0;
    for (int k = 0; k < kNumPadInputs; ++k)
    {
        if (mask & (1u << k))
        {
            int n = snprintf(out + pos, (pos < outSz) ? (outSz - pos) : 0,
                             "%s%s", pos > 0 ? " + " : "", kPadInputs[k].name);
            if (n > 0) pos += static_cast<size_t>(n);
        }
    }
}

static void on_reshade_present(reshade::api::effect_runtime *runtime)
{
    if (!g_initAttempted)
        init_engine_hooks();
    if (!g_fc3Base)
        return;

    bool inWorld = is_world_active();
    bool paused  = is_game_paused();

    if (inWorld != g_wasInGameplay)
    {
        if (inWorld && g_cfg.hideHudOnStartup)
            g_cfg.hudHidden = true;
        if (!inWorld || g_cfg.flResetOnLoad)
        {
            g_flOverrideMode.store(0, std::memory_order_release);
            g_flActualOn.store(false, std::memory_order_release);
            g_flVanillaDarkZone.store(false, std::memory_order_release);
            g_flPrevVanillaDark = false;
        }
        if (!inWorld || g_cfg.holsterResetOnLoad)
        {
            g_holsterWantLocked.store(false, std::memory_order_release);
            g_holsterHideRetNow.store(false, std::memory_order_release);
            g_holsterInSafeZone.store(false, std::memory_order_release);
            g_holsterIsEmpty.store(false, std::memory_order_release);
            g_holsterAppliedByMod = false;
            g_holsterLastActMs    = 0;
        }
        g_wasInGameplay = inWorld;
        publish_hud_state();
    }

    // Keep native g_disableTagIcon synced in case save load resets engine CVars
    if (g_sigTagIconOk && g_addrDisableTagIcon != 0 && g_cfg.fxDisabled[kFxTagIcons])
    {
        if (*reinterpret_cast<const volatile uint32_t *>(g_addrDisableTagIcon) == 0u)
            write_u32_safe(g_addrDisableTagIcon, 1u);
    }

    DWORD nowMs = GetTickCount();
    g_overlayOpen = (nowMs - g_lastOverlayDrawMs) < 250u;

    // Allow the Master HUD hotkey while paused ONLY if menus are currently hidden so the player can always restore them
    bool allowMasterWhilePaused = paused && g_cfg.hudHidden && !g_cfg.keepMenusVisible;
    bool canPoll = inWorld && (!paused || allowMasterWhilePaused) && g_rebindingSlot < 0 && !g_overlayOpen && is_fc3_foreground();

    if (canPoll)
    {
        // Read XInput state once per frame only if at least one controller shortcut is assigned
        bool anyPadBound = (g_cfg.padMask != 0u) ||
                           (!paused && (g_cfg.flPadMask != 0u || g_cfg.holsterPadMask != 0u));
        if (!anyPadBound && !paused)
        {
            for (uint32_t i = 0; i < kFxCount; ++i)
            {
                if (g_cfg.fxPadMasks[i] != 0u) { anyPadBound = true; break; }
            }
        }
        uint32_t curPad = anyPadBound ? read_pad_bitmask() : 0u;

        // 1. Master HUD Toggle (Keyboard + optional Controller button/combo, each with configurable hold time)
        bool hudToggled = poll_keybind_with_hold(runtime, g_cfg.hudKey, g_cfg.hudKeyHoldSec, g_hudKbHold, nowMs);

        if (g_cfg.padMask != 0u)
        {
            bool padDown = (curPad & g_cfg.padMask) == g_cfg.padMask;
            if (g_hudPadHold.poll(padDown, g_cfg.padHoldSec, nowMs))
                hudToggled = true;
        }
        else
        {
            g_hudPadHold.reset();
        }

        if (hudToggled && g_hudHookInstalled)
        {
            g_cfg.hudHidden = !g_cfg.hudHidden;
            publish_hud_state();
            snprintf(g_statusMsg, sizeof(g_statusMsg),
                     g_cfg.hudHidden ? "HUD Hidden (hotkey)" : "HUD Visible (hotkey)");
        }

        // 2. Manual Flashlight & Individual Effect Hotkeys (gameplay only — never fire while paused)
        if (!paused)
        {
            if (g_flHookInstalled)
            {
                bool flTrig = poll_keybind_with_hold(runtime, g_cfg.flKey, g_cfg.flKeyHoldSec, g_flKbHold, nowMs);
                if (g_cfg.flPadMask != 0u)
                {
                    bool flPadDown = (curPad & g_cfg.flPadMask) == g_cfg.flPadMask;
                    if (g_flPadHold.poll(flPadDown, g_cfg.flPadHoldSec, nowMs))
                        flTrig = true;
                }
                else
                {
                    g_flPadHold.reset();
                }
                if (flTrig)
                    toggle_flashlight_smart("hotkey");
            }

            if (g_flHookInstalled && g_sigHolsterOk)
            {
                bool holTrig = poll_keybind_with_hold(runtime, g_cfg.holsterKey, g_cfg.holsterKeyHoldSec, g_holKbHold, nowMs);
                if (g_cfg.holsterPadMask != 0u)
                {
                    bool holPadDown = (curPad & g_cfg.holsterPadMask) == g_cfg.holsterPadMask;
                    if (g_holPadHold.poll(holPadDown, g_cfg.holsterPadHoldSec, nowMs))
                        holTrig = true;
                }
                else
                {
                    g_holPadHold.reset();
                }
                if (holTrig)
                    toggle_holster_lock("hotkey");
            }

            bool anyFxToggled = false;
            for (uint32_t i = 0; i < kFxCount; ++i)
            {
                bool trig = poll_keybind_with_hold(runtime, g_cfg.fxKeys[i], g_cfg.fxKeyHoldSec[i], g_fxKbHold[i], nowMs);
                if (g_cfg.fxPadMasks[i] != 0u)
                {
                    bool fxPadDown = (curPad & g_cfg.fxPadMasks[i]) == g_cfg.fxPadMasks[i];
                    if (g_fxPadHold[i].poll(fxPadDown, g_cfg.fxPadHoldSec[i], nowMs))
                        trig = true;
                }
                else
                {
                    g_fxPadHold[i].reset();
                }

                if (trig)
                {
                    g_cfg.fxDisabled[i] = !g_cfg.fxDisabled[i];
                    anyFxToggled = true;
                    snprintf(g_statusMsg, sizeof(g_statusMsg), "%s: %s",
                             kFxMeta[i].label, g_cfg.fxDisabled[i] ? "OFF" : "ON");
                }
            }
            if (anyFxToggled)
                publish_fx_mask();
        }
        else
        {
            g_flKbHold.reset();
            g_flPadHold.reset();
            g_holKbHold.reset();
            g_holPadHold.reset();
            for (uint32_t i = 0; i < kFxCount; ++i)
            {
                g_fxKbHold[i].reset();
                g_fxPadHold[i].reset();
            }
        }
    }
    else
    {
        g_hudKbHold.reset();
        g_hudPadHold.reset();
        g_flKbHold.reset();
        g_flPadHold.reset();
        g_holKbHold.reset();
        g_holPadHold.reset();
        for (uint32_t i = 0; i < kFxCount; ++i)
        {
            g_fxKbHold[i].reset();
            g_fxPadHold[i].reset();
        }
    }
}

// ============================================================================
// Unified ImGui Overlay UI (Matches ALL 7 FC3 Weather Mod Add-ons)
// ============================================================================
static void item_tip(const char *txt)
{
    if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.0f);
        ImGui::TextUnformatted(txt);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

// Unified Interactive Capture Box - Keyboard (any key + Ctrl/Alt/Shift; right-click or Backspace clears)
static bool draw_keybind_box(reshade::api::effect_runtime *runtime, int slotId,
                             KeyBind &kb, float width)
{
    bool changed = false;
    bool isListening = (g_rebindingSlot == slotId);

    char label[96];
    if (isListening)
    {
        snprintf(label, sizeof(label), "Press key...##kb_%d", slotId);

        if (runtime)
        {
            if (runtime->is_key_pressed(VK_BACK) && !runtime->is_key_down(VK_CONTROL) &&
                !runtime->is_key_down(VK_MENU) && !runtime->is_key_down(VK_SHIFT))
            {
                kb = KeyBind{};
                g_rebindingSlot = -1;
                changed = true;
            }
            else if (runtime->is_key_pressed(VK_ESCAPE))
            {
                g_rebindingSlot = -1;
            }
            else
            {
                for (uint32_t uvk = 0x08; uvk < 0xFF; ++uvk)
                {
                    int vk = static_cast<int>(uvk);
                    if (is_modifier_vk(vk) || vk == VK_ESCAPE ||
                        vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON)
                        continue;
                    if (runtime->is_key_pressed(uvk))
                    {
                        kb.vk    = vk;
                        kb.ctrl  = runtime->is_key_down(VK_CONTROL);
                        kb.alt   = runtime->is_key_down(VK_MENU);
                        kb.shift = runtime->is_key_down(VK_SHIFT);
                        g_rebindingSlot = -1;
                        changed = true;
                        break;
                    }
                }
            }
        }
    }
    else
    {
        char fmt[64];
        format_keybind(kb, fmt, sizeof(fmt));
        snprintf(label, sizeof(label), "%s##kb_%d", fmt, slotId);
    }

    if (isListening)
    {
        ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.62f, 0.44f, 0.10f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.72f, 0.52f, 0.14f, 1.0f));
    }
    else if (kb.vk == 0)
    {
        ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.16f, 0.18f, 0.21f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.27f, 0.31f, 1.0f));
    }
    else
    {
        ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.12f, 0.32f, 0.34f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.16f, 0.42f, 0.44f, 1.0f));
    }

    if (ImGui::Button(label, ImVec2(width, 0.0f)))
        g_rebindingSlot = isListening ? -1 : slotId;

    if (ImGui::IsItemClicked(1))
    {
        kb = KeyBind{};
        g_rebindingSlot = -1;
        changed = true;
    }

    ImGui::PopStyleColor(2);
    item_tip("Click to assign any key or Ctrl/Alt/Shift combo (e.g. Alt + H, Alt + 1).\nRight-click or press Backspace to clear to None. Click again to cancel.");
    return changed;
}

// Unified Interactive Capture Box - Controller (any of the 16 inputs or multi-button combo; right-click or Backspace clears)
static bool draw_padbind_box(reshade::api::effect_runtime *runtime, int slotId,
                             uint32_t &padMask, float width, bool isMasterHud = false)
{
    bool changed = false;
    bool isListening = (g_rebindingSlot == slotId);

    char label[96];
    if (isListening)
    {
        uint32_t cur = read_pad_bitmask();
        // Drop any button from g_padCapInitial once released so it can be pressed freshly
        g_padCapInitial &= cur;
        uint32_t fresh = cur & ~g_padCapInitial;

        if (fresh != 0u)
            g_padCapAccum |= fresh;

        if (runtime && runtime->is_key_pressed(VK_BACK))
        {
            padMask         = 0u;
            g_rebindingSlot = -1;
            g_padCapAccum   = 0u;
            changed         = true;
        }
        else if (runtime && runtime->is_key_pressed(VK_ESCAPE))
        {
            g_rebindingSlot = -1;
            g_padCapAccum   = 0u;
        }
        else if (g_padCapAccum != 0u && ((cur & g_padCapAccum) != g_padCapAccum))
        {
            // Commit the single button or multi-button combo as soon as the first button is released
            padMask         = g_padCapAccum & kPadBitMaskAll;
            g_rebindingSlot = -1;
            g_padCapAccum   = 0u;
            changed         = true;
        }

        if (g_padCapAccum != 0u)
        {
            char held[64];
            format_pad_mask(g_padCapAccum, held, sizeof(held));
            snprintf(label, sizeof(label), "%s + ...##pb_%d", held, slotId);
        }
        else
        {
            snprintf(label, sizeof(label), "Press button...##pb_%d", slotId);
        }
    }
    else
    {
        char fmt[64];
        format_pad_mask(padMask, fmt, sizeof(fmt));
        snprintf(label, sizeof(label), "%s##pb_%d", fmt, slotId);
    }

    if (isListening)
    {
        ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.62f, 0.44f, 0.10f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.72f, 0.52f, 0.14f, 1.0f));
    }
    else if (padMask == 0u)
    {
        ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.16f, 0.18f, 0.21f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.27f, 0.31f, 1.0f));
    }
    else
    {
        ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.12f, 0.32f, 0.34f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.16f, 0.42f, 0.44f, 1.0f));
    }

    if (ImGui::Button(label, ImVec2(width, 0.0f)))
    {
        if (isListening)
        {
            g_rebindingSlot = -1;
            g_padCapAccum   = 0u;
        }
        else
        {
            g_rebindingSlot = slotId;
            g_padCapInitial = read_pad_bitmask();
            g_padCapAccum   = 0u;
        }
    }

    if (ImGui::IsItemClicked(1))
    {
        padMask         = 0u;
        g_rebindingSlot = -1;
        g_padCapAccum   = 0u;
        changed         = true;
    }

    ImGui::PopStyleColor(2);
    if (isMasterHud)
        item_tip("Click and press any controller button or combo (e.g. A, D-Pad Down, LB + RB, LS + RS).\nDefault is None so D-Pad Down stays free for quick syringe. Right-click or Backspace clears. Click again to cancel.");
    else
        item_tip("Click and press any controller button or combo to toggle this effect (e.g. A, D-Pad Left, LB + RB).\nRight-click or Backspace clears to None. Click again to cancel.");
    return changed;
}

static bool draw_hold_slider(const char *id, float &holdSec, float width, const char *tip)
{
    const char *fmt = (holdSec < 0.005f) ? "Tap (0.00 s)" : "%.2f s";
    ImGui::SetNextItemWidth(width);
    bool chg = ImGui::SliderFloat(id, &holdSec, 0.0f, 5.0f, fmt);
    if (chg)
        holdSec = clamp_hold_sec(holdSec);
    item_tip(tip);
    return chg;
}

static void draw_panel_contents(reshade::api::effect_runtime *runtime)
{
    g_lastOverlayDrawMs = GetTickCount();

    if (!g_initAttempted)
        init_engine_hooks();

    // Unified FC3 Weather Mod Suite Palette (Identical across all 7 add-ons)
    const ImVec4 colTeal  (0.18f, 0.83f, 0.75f, 1.0f);
    const ImVec4 colGreen (0.29f, 0.87f, 0.50f, 1.0f);
    const ImVec4 colAmber (0.96f, 0.62f, 0.05f, 1.0f);
    const ImVec4 colMuted (0.62f, 0.68f, 0.76f, 1.0f);

    const float fs      = ImGui::GetFontSize();
    const float uiScale = std::max(1.0f, fs / 13.0f);
    const float winW    = ImGui::GetWindowWidth();
    const float availW  = (winW > 120.0f) ? std::max(280.0f, winW - fs * 2.4f) : (520.0f * uiScale);
    const float col2X   = std::max(240.0f, ImGui::GetFrameHeight() + fs * 16.5f + 28.0f);
    const bool  twoCol  = (availW >= col2X + fs * 19.0f);
    const bool  wideRow = (availW >= 540.0f * uiScale);
    const float tblBindW  = std::min(145.0f * uiScale, availW * 0.27f);
    const float tblHoldW  = std::min(125.0f * uiScale, availW * 0.23f);

    bool inWorld     = is_world_active();
    uint32_t tracked = g_trackedCount.load(std::memory_order_relaxed);

    // Compact Unified Status Bar (wraps cleanly on 720p / 1366x768)
    ImGui::TextColored(colMuted, "Status:");
    ImGui::SameLine();
    if (inWorld)
    {
        ImGui::TextColored(g_cfg.hudHidden ? colAmber : colGreen,
                           g_cfg.hudHidden ? "HUD Hidden" : "HUD Visible");
    }
    else
    {
        ImGui::TextColored(colAmber, "Main Menu (Load a save)");
    }

    char kbStr[64], padStr[64];
    format_keybind(g_cfg.hudKey, kbStr, sizeof(kbStr));
    format_pad_mask(g_cfg.padMask, padStr, sizeof(padStr));
    if (wideRow) ImGui::SameLine();
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(colMuted, "%sBind: %s / %s | Shaders: %u",
                       wideRow ? "| " : "", kbStr, padStr, tracked);
    ImGui::TextColored(colMuted, "Tip: Ctrl+Click any slider to type an exact value.");
    ImGui::PopTextWrapPos();

    ImGui::Separator();

    bool dirty = false;

    // ------------------------------------------------------------------------
    // QUICK PRESETS (4-in-a-row on 1080p/4K, crisp 2x2 grid on 720p/1366x768)
    // ------------------------------------------------------------------------
    ImGui::TextColored(colTeal, "Quick Presets");
    if (ImGui::Button("Vanilla (All On)"))
    {
        g_cfg.hudHidden = false;
        for (uint32_t i = 0; i < kFxCount; ++i) g_cfg.fxDisabled[i] = false;
        publish_fx_mask();
        publish_hud_state();
        dirty = true;
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Preset: Vanilla (All On)");
    }
    item_tip("Restore full vanilla HUD and all visual effects.");

    ImGui::SameLine();
    if (ImGui::Button("Clean World (No Shimmer)"))
    {
        g_cfg.hudHidden = false;
        for (uint32_t i = 0; i < kFxCount; ++i) g_cfg.fxDisabled[i] = false;
        g_cfg.fxDisabled[kFxBodyShimmer] = true;
        publish_fx_mask();
        publish_hud_state();
        dirty = true;
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Preset: Clean World");
    }
    item_tip("Keep HUD visible while removing blinking body and loot shimmer.");

    if (wideRow) ImGui::SameLine();
    if (ImGui::Button("Realistic Combat"))
    {
        g_cfg.hudHidden = false;
        for (uint32_t i = 0; i < kFxCount; ++i) g_cfg.fxDisabled[i] = false;
        g_cfg.fxDisabled[kFxBodyShimmer]      = true;
        g_cfg.fxDisabled[kFxTagWallhack]      = true;
        g_cfg.fxDisabled[kFxBulletTracers]    = true;
        g_cfg.fxDisabled[kFxArrowTrails]      = true;
        g_cfg.fxDisabled[kFxLensDistortion]   = true;
        publish_fx_mask();
        publish_hud_state();
        dirty = true;
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Preset: Realistic Combat");
    }
    item_tip("Disable blinking shimmer, camera wallhack outlines, bullet tracers, arrow trails, and slide distortion (menus stay untouched).");

    ImGui::SameLine();
    if (ImGui::Button("Zero-HUD Cinematic"))
    {
        g_cfg.hudHidden = true;
        for (uint32_t i = 0; i < kFxCount; ++i) g_cfg.fxDisabled[i] = false;
        g_cfg.fxDisabled[kFxBodyShimmer] = true;
        g_cfg.fxDisabled[kFxScreenBlood] = true;
        g_cfg.fxDisabled[kFxScreenWater] = true;
        publish_fx_mask();
        publish_hud_state();
        dirty = true;
        snprintf(g_statusMsg, sizeof(g_statusMsg), "Preset: Zero-HUD Cinematic");
    }
    item_tip("Hide gameplay HUD natively (Pause, Map, Shop, and Weapon Wheel stay usable) plus shimmer, blood, and water FX.");

    // ------------------------------------------------------------------------
    // MASTER GAMEPLAY HUD CONTROLS (Always visible above Keyboard / Controller tabs)
    // ------------------------------------------------------------------------
    ImGui::Spacing();
    if (ImGui::CollapsingHeader("Master Gameplay HUD", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::PushStyleColor(ImGuiCol_Button, g_cfg.hudHidden ? ImVec4(0.68f, 0.22f, 0.20f, 1.0f)
                                                               : ImVec4(0.08f, 0.58f, 0.52f, 1.0f));
        if (ImGui::Button(g_cfg.hudHidden ? "Show Gameplay HUD" : "Hide Gameplay HUD"))
        {
            g_cfg.hudHidden = !g_cfg.hudHidden;
            publish_hud_state();
            snprintf(g_statusMsg, sizeof(g_statusMsg),
                     g_cfg.hudHidden ? "Gameplay HUD hidden" : "Gameplay HUD restored");
        }
        ImGui::PopStyleColor();
        item_tip("Toggles the gameplay HUD on or off.");

        if (ImGui::Checkbox("Hide HUD on Startup", &g_cfg.hideHudOnStartup))
            dirty = true;
        item_tip("Automatically hide gameplay HUD when loading a save.");

        if (twoCol) ImGui::SameLine(col2X);
        if (ImGui::Checkbox("Keep Menus Visible (Pause / Map / Shop)", &g_cfg.keepMenusVisible))
        {
            publish_hud_state();
            dirty = true;
        }
        item_tip("Enabled by default: keeps Pause, World Map, Shop, and Crafting menus visible while the gameplay HUD is hidden.\n"
                 "Uncheck to hide menus as well for pure zero-UI screenshots/cinematics (your HUD hotkey still works while paused to restore them).");

        if (ImGui::Checkbox("Keep Weapon Wheel Visible (LB / 1-0)", &g_cfg.keepWeaponWheel))
        {
            publish_hud_state();
            dirty = true;
        }
        item_tip("Keeps the Weapon & Syringe Wheel (LB on controller, hold 1-0 on keyboard) openable on the first press while gameplay HUD is hidden (requires Keep Menus Visible).");
    }

    // ------------------------------------------------------------------------
    // MANUAL FLASHLIGHT CONTROL (Native Player Headlight Toggle)
    // ------------------------------------------------------------------------
    ImGui::Spacing();
    if (ImGui::CollapsingHeader("Manual Flashlight Control", ImGuiTreeNodeFlags_DefaultOpen))
    {
        bool flOn   = g_flActualOn.load(std::memory_order_acquire);
        bool flDark = g_flVanillaDarkZone.load(std::memory_order_acquire);
        int  flMode = g_flOverrideMode.load(std::memory_order_acquire);
        bool flBtnOff = flOn || (flMode == 1);

        ImGui::PushStyleColor(ImGuiCol_Button, flBtnOff ? ImVec4(0.76f, 0.46f, 0.08f, 1.0f)
                                                        : ImVec4(0.08f, 0.58f, 0.52f, 1.0f));
        if (ImGui::Button(flBtnOff ? "Turn Flashlight OFF" : "Turn Flashlight ON"))
            toggle_flashlight_smart("manual");
        ImGui::PopStyleColor();
        item_tip("Toggles Far Cry 3's native player headlight on or off immediately (plays the original flashlight click sound in-game).");

        ImGui::SameLine();
        static const char *kFlModes[] = {
            "Auto (Vanilla)",
            "Force ON (Anywhere)",
            "Force OFF (Even in Caves)"
        };
        int uiFlMode = flMode;
        ImGui::SetNextItemWidth(std::min(200.0f * uiScale, availW * 0.44f));
        if (ImGui::Combo("Mode##fl_mode", &uiFlMode, kFlModes, 3))
        {
            g_flOverrideMode.store(uiFlMode, std::memory_order_release);
            snprintf(g_statusMsg, sizeof(g_statusMsg), "Flashlight Mode: %s", kFlModes[uiFlMode]);
        }
        item_tip("Auto: vanilla dark-cave detection (or OFF if Manual-Only Mode is checked).\nForce ON: turns Jason's headlight ON outdoors, at night, or indoors.\nForce OFF: keeps headlight OFF even inside dark caves.");

        if (wideRow) ImGui::SameLine();
        if (!g_flHookInstalled)
            ImGui::TextColored(colAmber, "%sDX11 v1.06 required", wideRow ? "| " : "");
        else if (!inWorld)
            ImGui::TextColored(colMuted, "%sMain Menu", wideRow ? "| " : "");
        else
            ImGui::TextColored(flOn ? colGreen : colMuted, "%s%s (%s)",
                               wideRow ? "| " : "",
                               flOn ? "ON" : "OFF",
                               flDark ? "Dark Area" : "Outdoors");

        if (ImGui::Checkbox("Manual-Only Mode", &g_cfg.flManualOnly))
        {
            publish_hud_state();
            dirty = true;
        }
        item_tip("Disables Far Cry 3's automatic flashlight activation inside dark caves and interiors so the flashlight only turns on when you toggle it manually.");

        if (twoCol) ImGui::SameLine(col2X);
        if (ImGui::Checkbox("Reset to Auto on Save Load", &g_cfg.flResetOnLoad))
            dirty = true;
        item_tip("Automatically resets Manual ON/OFF back to Auto whenever you load a save or return to the main menu.");
    }

    // ------------------------------------------------------------------------
    // WEAPON HOLSTER CONTROL (Native Locked Empty-Hands Mode)
    // ------------------------------------------------------------------------
    ImGui::Spacing();
    if (ImGui::CollapsingHeader("Weapon Holster Control (No Hands)", ImGuiTreeNodeFlags_DefaultOpen))
    {
        bool holReady    = g_flHookInstalled && g_sigHolsterOk;
        bool holLocked   = g_holsterWantLocked.load(std::memory_order_acquire);
        bool holSafeZone = g_holsterInSafeZone.load(std::memory_order_acquire);

        if (!holReady) ImGui::BeginDisabled();
        ImGui::PushStyleColor(ImGuiCol_Button, holLocked ? ImVec4(0.76f, 0.46f, 0.08f, 1.0f)
                                                         : ImVec4(0.08f, 0.58f, 0.52f, 1.0f));
        if (ImGui::Button(holLocked ? "Draw Weapon (Unlock Hands)" : "Holster Weapon (Lock Empty Hands)"))
            toggle_holster_lock("manual");
        ImGui::PopStyleColor();
        if (!holReady) ImGui::EndDisabled();
        item_tip("Smoothly holsters Jason's weapon using Far Cry 3's native No-Weapon lock so hands stay empty while walking, sprinting, climbing, looting, or exiting vehicles (Camera still works). Press again to draw your weapon back.");

        if (wideRow) ImGui::SameLine();
        if (!holReady)
            ImGui::TextColored(colAmber, "%sDX11 v1.06 required", wideRow ? "| " : "");
        else if (!inWorld)
            ImGui::TextColored(colMuted, "%sMain Menu", wideRow ? "| " : "");
        else if (holLocked)
            ImGui::TextColored(colGreen, "%sLocked (Empty Hands)", wideRow ? "| " : "");
        else if (holSafeZone)
            ImGui::TextColored(colMuted, "%sHolstered (Safe Zone)", wideRow ? "| " : "");
        else
            ImGui::TextColored(colMuted, "%sArmed (Normal)", wideRow ? "| " : "");

        if (ImGui::Checkbox("Hide Center Dot While Holstered", &g_cfg.holsterHideReticle))
        {
            publish_hud_state();
            dirty = true;
        }
        item_tip("Hides the center reticle dot automatically while your weapon is holstered (matches Safe Zones cleanly without affecting stealth takedowns, prompts, or Camera).");

        if (twoCol) ImGui::SameLine(col2X);
        if (ImGui::Checkbox("Reset Holster on Save Load", &g_cfg.holsterResetOnLoad))
            dirty = true;
        item_tip("Automatically unlocks empty hands back to normal armed mode whenever you load a save or return to the main menu.");
    }

    // ------------------------------------------------------------------------
    // SEPARATE KEYBOARD & CONTROLLER TABS (Every item has Bind + Tap/Hold Slider)
    // ------------------------------------------------------------------------
    auto draw_device_tab = [&](bool isController) {
        const char *bindColHdr = isController ? "Button / Combo" : "Keybind";
        const char *tag        = isController ? "pad" : "kb";

        // 1. Master Gameplay HUD shortcut row (aligned with the effect tables below)
        char masterTblId[32];
        snprintf(masterTblId, sizeof(masterTblId), "MasterHudTbl_%s", tag);
        if (ImGui::BeginTable(masterTblId, 3, ImGuiTableFlags_SizingStretchProp))
        {
            ImGui::TableSetupColumn("Master Toggle", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn(bindColHdr,      ImGuiTableColumnFlags_WidthFixed, tblBindW + fs * 0.4f);
            ImGui::TableSetupColumn("Tap / Hold",    ImGuiTableColumnFlags_WidthFixed, tblHoldW + fs * 0.4f);
            ImGui::TableHeadersRow();

            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(colTeal, "Toggle Gameplay HUD");
            item_tip(isController
                ? "Controller button or combo to toggle the gameplay HUD on/off."
                : "Keyboard key or Ctrl/Alt/Shift combo to toggle the gameplay HUD on/off.");

            ImGui::TableSetColumnIndex(1);
            if (isController)
            {
                if (draw_padbind_box(runtime, 100, g_cfg.padMask, tblBindW, true))
                    dirty = true;
            }
            else
            {
                if (draw_keybind_box(runtime, 0, g_cfg.hudKey, tblBindW))
                    dirty = true;
            }

            ImGui::TableSetColumnIndex(2);
            if (isController)
            {
                if (draw_hold_slider("##hud_pad_hold", g_cfg.padHoldSec, tblHoldW,
                                     "Required hold duration for the Controller HUD shortcut.\n0.00 s = instant tap. Set any time (e.g. 0.35 s or 3.00 s) so holding a button like A toggles HUD without interrupting normal taps."))
                    dirty = true;
            }
            else
            {
                if (draw_hold_slider("##hud_kb_hold", g_cfg.hudKeyHoldSec, tblHoldW,
                                     "Required hold duration for the Keyboard HUD shortcut.\n0.00 s = instant tap. Raise (e.g. 0.50 s - 3.00 s) so accidental taps never toggle the HUD."))
                    dirty = true;
            }

            // Row 2: Manual Flashlight shortcut (same Keyboard / Controller Tap/Hold system)
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(colTeal, "Toggle Flashlight");
            item_tip(isController
                ? "Controller button or combo to toggle Jason's native flashlight on/off anywhere in the world."
                : "Keyboard key or Ctrl/Alt/Shift combo to toggle Jason's native flashlight on/off anywhere in the world (default: Alt + F).");

            ImGui::TableSetColumnIndex(1);
            if (isController)
            {
                if (draw_padbind_box(runtime, 150, g_cfg.flPadMask, tblBindW, false))
                    dirty = true;
            }
            else
            {
                if (draw_keybind_box(runtime, 50, g_cfg.flKey, tblBindW))
                    dirty = true;
            }

            ImGui::TableSetColumnIndex(2);
            if (isController)
            {
                if (draw_hold_slider("##fl_pad_hold", g_cfg.flPadHoldSec, tblHoldW,
                                     "Required hold duration for the Controller Flashlight shortcut.\n0.00 s = instant tap. Set e.g. 0.35 s so holding a button toggles the flashlight without interrupting quick taps."))
                    dirty = true;
            }
            else
            {
                if (draw_hold_slider("##fl_kb_hold", g_cfg.flKeyHoldSec, tblHoldW,
                                     "Required hold duration for the Keyboard Flashlight shortcut.\n0.00 s = instant tap. Raise (e.g. 0.35 s - 1.50 s) to require holding the key."))
                    dirty = true;
            }

            // Row 3: Weapon Holster Lock (No Hands) shortcut
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(colTeal, "Holster Weapon (No Hands)");
            item_tip(isController
                ? "Controller button or combo to lock/unlock empty hands (holster weapon until pressed again)."
                : "Keyboard key or Ctrl/Alt/Shift combo to lock/unlock empty hands (default: H).");

            ImGui::TableSetColumnIndex(1);
            if (isController)
            {
                if (draw_padbind_box(runtime, 151, g_cfg.holsterPadMask, tblBindW, false))
                    dirty = true;
            }
            else
            {
                if (draw_keybind_box(runtime, 51, g_cfg.holsterKey, tblBindW))
                    dirty = true;
            }

            ImGui::TableSetColumnIndex(2);
            if (isController)
            {
                if (draw_hold_slider("##hol_pad_hold", g_cfg.holsterPadHoldSec, tblHoldW,
                                     "Required hold duration for the Controller Holster shortcut.\n0.00 s = instant tap. Set e.g. 0.35 s so holding a button holsters/draws without interrupting quick taps."))
                    dirty = true;
            }
            else
            {
                if (draw_hold_slider("##hol_kb_hold", g_cfg.holsterKeyHoldSec, tblHoldW,
                                     "Required hold duration for the Keyboard Holster shortcut.\n0.00 s = instant tap. Raise (e.g. 0.35 s - 1.50 s) to require holding the key."))
                    dirty = true;
            }
            ImGui::EndTable();
        }

        auto draw_fx_table = [&](const char *tblPrefix, bool wantPostFx) {
            char tblId[48];
            snprintf(tblId, sizeof(tblId), "%s_%s", tblPrefix, tag);
            if (ImGui::BeginTable(tblId, 3, ImGuiTableFlags_SizingStretchProp))
            {
                ImGui::TableSetupColumn("Effect",     ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableSetupColumn(bindColHdr,   ImGuiTableColumnFlags_WidthFixed, tblBindW + fs * 0.4f);
                ImGui::TableSetupColumn("Tap / Hold", ImGuiTableColumnFlags_WidthFixed, tblHoldW + fs * 0.4f);
                ImGui::TableHeadersRow();
                for (uint32_t i = 0; i < kFxCount; ++i)
                {
                    if (kFxMeta[i].isPostFx != wantPostFx) continue;
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    char chkLbl[96];
                    snprintf(chkLbl, sizeof(chkLbl), "%s##fx_%s_%u", kFxMeta[i].label, tag, i);
                    if (ImGui::Checkbox(chkLbl, &g_cfg.fxDisabled[i]))
                    {
                        publish_fx_mask();
                        dirty = true;
                    }
                    item_tip(kFxMeta[i].tip);

                    ImGui::TableSetColumnIndex(1);
                    if (isController)
                    {
                        if (draw_padbind_box(runtime, 101 + static_cast<int>(i), g_cfg.fxPadMasks[i], tblBindW, false))
                            dirty = true;
                    }
                    else
                    {
                        if (draw_keybind_box(runtime, static_cast<int>(i) + 1, g_cfg.fxKeys[i], tblBindW))
                            dirty = true;
                    }

                    ImGui::TableSetColumnIndex(2);
                    char sid[32];
                    snprintf(sid, sizeof(sid), "##fx_h_%s_%u", tag, i);
                    if (isController)
                    {
                        if (draw_hold_slider(sid, g_cfg.fxPadHoldSec[i], tblHoldW,
                                             "Required hold duration for this effect's Controller shortcut.\n0.00 s = instant tap. Drag up to 5.00 s (or Ctrl+Click for up to 10.00 s)."))
                            dirty = true;
                    }
                    else
                    {
                        if (draw_hold_slider(sid, g_cfg.fxKeyHoldSec[i], tblHoldW,
                                             "Required hold duration for this effect's Keyboard shortcut.\n0.00 s = instant tap. Drag up to 5.00 s (or Ctrl+Click for up to 10.00 s)."))
                            dirty = true;
                    }
                }
                ImGui::EndTable();
            }
        };

        ImGui::Spacing();
        char hdrWorld[80], hdrPost[80];
        snprintf(hdrWorld, sizeof(hdrWorld), "World & Combat Immersion (Disable Effects)##w_%s", tag);
        snprintf(hdrPost,  sizeof(hdrPost),  "Post-Processing Shaders (Disable Effects)##p_%s", tag);

        if (ImGui::CollapsingHeader(hdrWorld, ImGuiTreeNodeFlags_DefaultOpen))
            draw_fx_table("WorldFxTbl", false);

        ImGui::Spacing();
        if (ImGui::CollapsingHeader(hdrPost))
            draw_fx_table("PostFxTbl", true);
    };

    ImGui::Spacing();
    static int s_lastHudTab = 0;
    if (ImGui::BeginTabBar("HudInputDeviceTabs"))
    {
        if (ImGui::BeginTabItem("Keyboard"))
        {
            if (s_lastHudTab != 0)
            {
                g_rebindingSlot = -1;
                g_padCapAccum   = 0u;
                s_lastHudTab    = 0;
            }
            draw_device_tab(false);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Controller"))
        {
            if (s_lastHudTab != 1)
            {
                g_rebindingSlot = -1;
                g_padCapAccum   = 0u;
                s_lastHudTab    = 1;
            }
            draw_device_tab(true);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }

    if (dirty && g_autoApply)
        save_config_to_ini("Saved to bin\\HudMod.ini");

    // ------------------------------------------------------------------------
    // FOOTER (Unified across all FC3 Weather Mod add-ons)
    // ------------------------------------------------------------------------
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.08f, 0.58f, 0.52f, 1.0f));
    if (ImGui::Button("Save"))
        save_config_to_ini("Saved to bin\\HudMod.ini");
    ImGui::PopStyleColor();
    item_tip("Save to bin\\HudMod.ini.");

    ImGui::SameLine();
    if (ImGui::Button("Reset Default"))
    {
        g_cfg = HudConfig{};
        g_flOverrideMode.store(0, std::memory_order_release);
        g_holsterWantLocked.store(false, std::memory_order_release);
        g_holsterHideRetNow.store(false, std::memory_order_release);
        g_rebindingSlot = -1;
        g_padCapAccum   = 0u;
        publish_fx_mask();
        publish_hud_state();
        save_config_to_ini("Reset to installed defaults");
    }
    item_tip("Restore default hotkeys and re-enable all HUD and visual effects.");

    ImGui::SameLine();
    if (ImGui::Checkbox("Auto-Apply", &g_autoApply))
        save_config_to_ini(nullptr);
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

static void register_all_events(bool enable)
{
    HMODULE rs = reshade::internal::get_reshade_module_handle();
    if (!rs) return;
    using fn_t = void (*)(reshade::addon_event, void *);
    auto func = reinterpret_cast<fn_t>(reinterpret_cast<void *>(
        GetProcAddress(rs, enable ? "ReShadeRegisterEvent" : "ReShadeUnregisterEvent")));
    if (!func) return;

    func(reshade::addon_event::reshade_present,      reinterpret_cast<void *>(&on_reshade_present));
    func(reshade::addon_event::init_pipeline,        reinterpret_cast<void *>(&on_init_pipeline));
    func(reshade::addon_event::destroy_pipeline,     reinterpret_cast<void *>(&on_destroy_pipeline));
    func(reshade::addon_event::bind_pipeline,        reinterpret_cast<void *>(&on_bind_pipeline));
    func(reshade::addon_event::draw,                 reinterpret_cast<void *>(&on_draw));
    func(reshade::addon_event::draw_indexed,         reinterpret_cast<void *>(&on_draw_indexed));
    func(reshade::addon_event::reset_command_list,   reinterpret_cast<void *>(&on_reset_command_list));
    func(reshade::addon_event::destroy_command_list, reinterpret_cast<void *>(&on_destroy_command_list));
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
        init_crc32_table();
        init_paths(hinstDLL);
        load_config_from_ini();
        g_initialized = true;
        register_all_events(true);
        reshade::register_overlay(nullptr, on_draw_settings);
        break;

    case DLL_PROCESS_DETACH:
        if (g_initialized)
        {
            reshade::unregister_overlay(nullptr, on_draw_settings);
            register_all_events(false);
            g_activeBlockMask.store(0, std::memory_order_release);
            uninstall_hud_hook();
            reshade::unregister_addon(hinstDLL);
            g_initialized = false;
        }
        break;
    }
    return TRUE;
}
