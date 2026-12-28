// ============================================================================
// Far Cry 3 - Debug Trainer (ReShade Add-on v1.2)
// Target: FC3_d3d11.dll (DX11 v1.06), ReShade 5.9+.
//
// Uses Far Cry 3's own verified native engine flags, CVars & services:
//   - pCheats = *(*(*(void***)(base + 0x0282A408) + 0x1C) + 0x10)
//       +0x48 : GodMode (0=Off, 2=Full Invincible)
//       +0x54 : UnlimitedAmmo (Infinite Ammo, No Reload, Infinite Throwables)
//       +0x60 : IgnorePlayer (Ghost Mode / AI Ignores You)
//       +0x70 : MercsGodMode (Immortal Enemies for Aim Assist / Recoil testing)
//   - Direct Engine CVars:
//       +0x0285F170 : g_AddMoney (auto-resets to 0 after awarding cash)
//       +0x02853578 : g_OverrideMoneyMax (removes wallet cap)
//       +0x028573B0 : g_AddXP (auto-resets to 0 after awarding XP & skill pts)
//       +0x0285B278 : g_UnlockAllShopItems (unlocks all shop weapons/attachments)
//       +0x0285B1C8 : crafting_unlock_all (craft any gear without skins)
//       +0x0285BAB8 : g_ignoreSkillLocking (unlocks skill tree story locks)
//       +0x028544FC : disable_procedural_recoil (zero procedural gun recoil)
//   - Permanent Save Unlock & World Actions:
//       +0x017CF850 : SetAbilityUpgradable("SP_Wingsuit") (permanent save unlock)
//       +0x0106663B : CFCXOptionUI::PopulateGameplayOptions progression checks
//                     (+0x0106663D 34/34 outposts check & +0x01066645 story
//                     completion check patched to NOPs while preserving the
//                     null-pointer guards at +0x010665C5/+0x010665D2, unlocking
//                     Ubisoft's native Options -> Gameplay -> Reset Outposts
//                     button safely at any point in the campaign).
// ============================================================================

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#define ImTextureID ImU64
#include <imgui.h>
#include <reshade.hpp>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>

extern "C" {
__declspec(dllexport) const char *NAME = "FC3 Weather Mod: Debug Trainer";
__declspec(dllexport) const char *DESCRIPTION =
    "Debug trainer (God Mode, Unlimited Ammo, Ghost Mode, Immortal Enemies, Wingsuit Unlock, Reset Outposts Anytime, Cash, XP, Unlocks) for Far Cry 3.";
}

// ============================================================================
// Verified FC3_d3d11.dll (v1.06, ImageBase 0x10000000) RVAs
// ============================================================================
static constexpr uintptr_t kRvaCheatConfigRoot      = 0x0282A408; // -> +0x1C -> +0x10 = pCheats
static constexpr uintptr_t kOffGodMode              = 0x48;       // int32: 0=Off, 2=Full Invincible
static constexpr uintptr_t kOffUnlimitedAmmo        = 0x54;       // int32: 0/1
static constexpr uintptr_t kOffIgnorePlayer         = 0x60;       // int32: 0/1
static constexpr uintptr_t kOffMercsGodMode         = 0x70;       // int32: 0/1

static constexpr uintptr_t kRvaAddMoney             = 0x0285F170; // int32 one-shot (engine zeroes after adding)
static constexpr uintptr_t kRvaOverrideMoneyMax     = 0x02853578; // int32: 0/1
static constexpr uintptr_t kRvaAddXP                = 0x028573B0; // int32 one-shot (engine zeroes after adding)
static constexpr uintptr_t kRvaUnlockAllShopItems   = 0x0285B278; // int32: 0/1
static constexpr uintptr_t kRvaCraftingUnlockAll    = 0x0285B1C8; // int32: 0/1
static constexpr uintptr_t kRvaIgnoreSkillLocking   = 0x0285BAB8; // int32: 0/1
static constexpr uintptr_t kRvaDisableProcRecoil    = 0x028544FC; // int32: 0/1

// Verified CanDeployWingsuit (+0x013C10B0): checks bHasWingsuitBonus byte at [[arg0 + 0x24] + 0x998]
// Verified native Domino CAPI_Player.SetAbilityUpgradable(GetLocalPlayerId(), "SP_Wingsuit") chain:
//   +0x00C80190 : uint64_t* __cdecl GetLocalPlayerEntityId(uint64_t* outId) (returns {-1,-1} in menus)
//   +0x017CF850 : void SetAbilityUpgradable(eax=&entityId, [esp+4]=hash32) [ret 4]
//   CRC32("SP_Wingsuit") = 0x0EE2F4BA (AbilityService.xml: BinHex BAF4E20E)
static constexpr uintptr_t kRvaCanDeployWingsuit        = 0x013C10B0;
static constexpr uintptr_t kOffWingsuitBonus            = 0x998;
static constexpr uintptr_t kRvaGetLocalPlayerEntityId   = 0x00C80190;
static constexpr uintptr_t kRvaSetAbilityUpgradableApi  = 0x017CF850;
static constexpr uint32_t  kHashSpWingsuit              = 0x0EE2F4BAu;

// Verified native Reset Outposts Menu Unlock (CFCXOptionUI +0x0106663B):
//   +0x02829BC4 : g_pServiceRoot (+0x6C = worldActive, passive 1-byte read)
//   +0x0106663B : 84 DB 0F 84 15 01 00 00  84 C0 0F 84 0D 01 00 00
//                 (test bl,bl; je skip [34/34 outposts]; test al,al; je skip [story end])
//                 Patching the two 6-byte JE jumps to NOPs unlocks the native
//                 ESC -> Options -> Gameplay -> Reset Outposts button anytime while
//                 keeping the safety null-checks (+0x010665C5 / +0x010665D2) intact.
//                 No engine entity functions are ever polled from on_present,
//                 ensuring 100% thread safety during outpost reset and world reload.
static constexpr uintptr_t kRvaServiceRoot              = 0x02829BC4;
static constexpr uintptr_t kRvaOptionUiResetChecks      = 0x0106663B;

static const uint8_t kOrigResetChecks[16] = {
    0x84, 0xDB, 0x0F, 0x84, 0x15, 0x01, 0x00, 0x00,
    0x84, 0xC0, 0x0F, 0x84, 0x0D, 0x01, 0x00, 0x00
};
static const uint8_t kPatchedResetChecks[16] = {
    0x84, 0xDB, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90,
    0x84, 0xC0, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90
};

// ============================================================================
// Runtime State (All temporary cheats start OFF on launch for safe normal play)
// ============================================================================
struct TrainerState
{
    bool godMode          = false; // Full Invincible (writes 2 to pCheats+0x48)
    bool unlimitedAmmo    = false;
    bool ghostMode        = false;
    bool immortalEnemies  = false;
    bool noProcRecoil     = false;

    bool noWalletCap         = false;
    bool unlockAllShop       = false;
    bool freeCrafting        = false;
    bool unlockSkillLocks    = false;
    bool unlockResetOutposts = false; // Unlocks native ESC -> Options -> Gameplay -> Reset Outposts anytime

    int  pendingAddMoney     = 0;
    int  pendingAddXP        = 0;
    bool pendingWingsuit     = false; // One-shot permanent save unlock (SP_Wingsuit)
};

static TrainerState      g_st;
static TrainerState      g_prev;
static bool              g_dirty         = false;
static bool              g_initialized   = false;
static HMODULE           g_fc3Mod        = nullptr;
static bool              g_hasCheats     = false;
static DWORD             g_lastSync      = 0;
static char              g_statusMsg[160] = "All cheats OFF (safe mode).";

// Native Wingsuit Save Unlock & Live State Detection
static bool              g_wingHookAttempted   = false;
static bool              g_wingHookInstalled   = false;
static bool              g_wingNativeApiReady  = false;
static uint8_t           g_origWingBytes[7]    = {};
static uint8_t          *g_wingStubMem         = nullptr;
static std::atomic<int>  g_inWingHook{ 0 };
static std::atomic<bool> g_wingsuitInSave{ false };
static bool              g_wingsuitUnlockedNow = false;
static bool              g_wasWorldActive      = false;

// Native Reset Outposts Menu Unlock State
static bool              g_resetUnlockSigOk    = false;
static bool              g_resetUnlockPatched  = false;

// ============================================================================
// Safe Memory Helpers
// ============================================================================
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

static bool write_i32_safe(uintptr_t addr, int32_t value)
{
    if (!is_writable(addr, sizeof(int32_t)))
        return false;
    *reinterpret_cast<int32_t *>(addr) = value;
    return true;
}

static bool check_bytes_masked(uintptr_t addr, const uint8_t *pat, const char *mask, size_t len)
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

static bool is_world_active_ptr(uintptr_t base)
{
    if (!is_readable(base + kRvaServiceRoot, sizeof(uintptr_t))) return false;
    uintptr_t root = *reinterpret_cast<const uintptr_t *>(base + kRvaServiceRoot);
    if (!root || !is_readable(root + 0x6C, 1)) return false;
    return (*reinterpret_cast<const uint8_t *>(root + 0x6C)) != 0;
}

static void apply_reset_outposts_unlock_patch(uintptr_t base, bool enable)
{
    if (!g_resetUnlockSigOk || base == 0)
        return;
    if (enable == g_resetUnlockPatched)
        return;

    uint8_t *target = reinterpret_cast<uint8_t *>(base + kRvaOptionUiResetChecks);
    DWORD oldProt = 0, dummy = 0;
    if (!VirtualProtect(target, sizeof(kOrigResetChecks), PAGE_EXECUTE_READWRITE, &oldProt))
        return;

    memcpy(target, enable ? kPatchedResetChecks : kOrigResetChecks, sizeof(kOrigResetChecks));
    VirtualProtect(target, sizeof(kOrigResetChecks), oldProt, &dummy);
    FlushInstructionCache(GetCurrentProcess(), target, sizeof(kOrigResetChecks));
    g_resetUnlockPatched = enable;
}

static uintptr_t resolve_cheats_struct(uintptr_t base)
{
    if (!is_readable(base + kRvaCheatConfigRoot, sizeof(uintptr_t)))
        return 0;
    uintptr_t root = *reinterpret_cast<const uintptr_t *>(base + kRvaCheatConfigRoot);
    if (!root || !is_readable(root + 0x1C, sizeof(uintptr_t)))
        return 0;
    uintptr_t ptr1 = *reinterpret_cast<const uintptr_t *>(root + 0x1C);
    if (!ptr1 || !is_readable(ptr1 + 0x10, sizeof(uintptr_t)))
        return 0;
    uintptr_t pCheats = *reinterpret_cast<const uintptr_t *>(ptr1 + 0x10);
    if (!pCheats || !is_writable(pCheats + kOffGodMode, 0x30))
        return 0;
    return pCheats;
}

static void __stdcall on_wingsuit_check(uintptr_t player)
{
    g_inWingHook.fetch_add(1, std::memory_order_acq_rel);

    if (player >= 0x10000u && is_readable(player + 0x24, sizeof(uintptr_t)))
    {
        uintptr_t comp = *reinterpret_cast<const uintptr_t *>(player + 0x24);
        if (comp >= 0x10000u && is_readable(comp + kOffWingsuitBonus, 1))
        {
            uint8_t hasBonus = *reinterpret_cast<const volatile uint8_t *>(comp + kOffWingsuitBonus);
            g_wingsuitInSave.store(hasBonus != 0u, std::memory_order_release);
        }
    }

    g_inWingHook.fetch_sub(1, std::memory_order_acq_rel);
}

static uint64_t query_local_player_id(uintptr_t base)
{
    if (!g_wingNativeApiReady)
        return 0xFFFFFFFFFFFFFFFFull;
    using fn_get_id_t = uint64_t *(__cdecl *)(uint64_t *);
    auto fnGetId = reinterpret_cast<fn_get_id_t>(base + kRvaGetLocalPlayerEntityId);
    uint64_t entityId = 0xFFFFFFFFFFFFFFFFull;
    fnGetId(&entityId);
    return entityId;
}

static void invoke_set_ability_upgradable(uintptr_t base, uint64_t entityId, uint32_t abilityHash)
{
    uintptr_t fnSetAbil = base + kRvaSetAbilityUpgradableApi;
    uint64_t *pEntityId = &entityId;
    __asm__ __volatile__(
        "pushl %2\n\t"
        "movl %1, %%eax\n\t"
        "call *%0\n\t"
        :
        : "m"(fnSetAbil), "m"(pEntityId), "m"(abilityHash)
        : "eax", "ecx", "edx", "cc", "memory"
    );
}

static void install_wingsuit_hook(uintptr_t base)
{
    if (g_wingHookAttempted) return;
    g_wingHookAttempted = true;

    // Verify native Domino CAPI_Player.SetAbilityUpgradable + GetLocalPlayerEntityId signatures
    static const uint8_t kSigGetId[8]  = { 0x55, 0x8B, 0xEC, 0x51, 0xA1, 0x74, 0x94, 0x82 };
    static const uint8_t kSigSetAb[8]  = { 0x55, 0x8B, 0xEC, 0x51, 0x8B, 0x08, 0x8B, 0x40 };
    const uint8_t *pGetId = reinterpret_cast<const uint8_t *>(base + kRvaGetLocalPlayerEntityId);
    const uint8_t *pSetAb = reinterpret_cast<const uint8_t *>(base + kRvaSetAbilityUpgradableApi);
    if (is_readable(reinterpret_cast<uintptr_t>(pGetId), sizeof(kSigGetId)) &&
        is_readable(reinterpret_cast<uintptr_t>(pSetAb), sizeof(kSigSetAb)) &&
        memcmp(pGetId, kSigGetId, sizeof(kSigGetId)) == 0 &&
        memcmp(pSetAb, kSigSetAb, sizeof(kSigSetAb)) == 0)
    {
        g_wingNativeApiReady = true;
    }

    // Verify OptionUI progression checks (+0x0106663B)
    if (check_bytes_masked(base + kRvaOptionUiResetChecks, kOrigResetChecks, "xxxxxxxxxxxxxxxx", sizeof(kOrigResetChecks)))
    {
        g_resetUnlockSigOk   = true;
        g_resetUnlockPatched = false;
    }
    else if (check_bytes_masked(base + kRvaOptionUiResetChecks, kPatchedResetChecks, "xxxxxxxxxxxxxxxx", sizeof(kPatchedResetChecks)))
    {
        g_resetUnlockSigOk   = true;
        g_resetUnlockPatched = true;
    }

    static const uint8_t kSig[17] = {
        0x55, 0x8B, 0xEC, 0x53, 0x8B, 0x5D, 0x08, 0x8B, 0x43, 0x24,
        0x80, 0xB8, 0x98, 0x09, 0x00, 0x00, 0x00
    };
    uint8_t *target = reinterpret_cast<uint8_t *>(base + kRvaCanDeployWingsuit);
    if (!is_readable(reinterpret_cast<uintptr_t>(target), sizeof(kSig)))
        return;
    if (memcmp(target, kSig, sizeof(kSig)) != 0)
        return;

    memcpy(g_origWingBytes, target, 7);

    uint8_t *mem = reinterpret_cast<uint8_t *>(
        VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!mem) return;

    uint8_t *p = mem;
    *p++ = 0x60; // pushad (esp -= 0x20)
    *p++ = 0x9C; // pushfd (esp -= 0x04)
    // arg0 was [esp+0x04] at function entry -> now at [esp+0x28]
    *p++ = 0x8B; *p++ = 0x44; *p++ = 0x24; *p++ = 0x28; // mov eax, [esp+0x28]
    *p++ = 0x50; // push eax
    *p++ = 0xE8; // call on_wingsuit_check (__stdcall)
    int32_t relCall = static_cast<int32_t>(
        reinterpret_cast<uintptr_t>(&on_wingsuit_check) -
        (reinterpret_cast<uintptr_t>(p) + 4));
    memcpy(p, &relCall, 4); p += 4;
    *p++ = 0x9D; // popfd
    *p++ = 0x61; // popad
    memcpy(p, g_origWingBytes, 7); p += 7;
    *p++ = 0xE9; // jmp target + 7
    int32_t relBack = static_cast<int32_t>(
        (reinterpret_cast<uintptr_t>(target) + 7) -
        (reinterpret_cast<uintptr_t>(p) + 4));
    memcpy(p, &relBack, 4); p += 4;

    FlushInstructionCache(GetCurrentProcess(), mem, 64);

    DWORD oldProt = 0, dummy = 0;
    if (!VirtualProtect(target, 7, PAGE_EXECUTE_READWRITE, &oldProt))
    {
        VirtualFree(mem, 0, MEM_RELEASE);
        return;
    }

    uint8_t patch[7] = { 0xE9, 0, 0, 0, 0, 0x90, 0x90 };
    int32_t relStub = static_cast<int32_t>(
        reinterpret_cast<uintptr_t>(mem) - (reinterpret_cast<uintptr_t>(target) + 5));
    memcpy(patch + 1, &relStub, 4);
    memcpy(target, patch, 7);

    VirtualProtect(target, 7, oldProt, &dummy);
    FlushInstructionCache(GetCurrentProcess(), target, 7);

    g_wingStubMem       = mem;
    g_wingHookInstalled = true;
}

static void uninstall_wingsuit_hook()
{
    if (g_wingHookInstalled && g_fc3Mod)
    {
        uint8_t *target = reinterpret_cast<uint8_t *>(reinterpret_cast<uintptr_t>(g_fc3Mod) + kRvaCanDeployWingsuit);
        DWORD oldProt = 0, dummy = 0;
        if (VirtualProtect(target, 7, PAGE_EXECUTE_READWRITE, &oldProt))
        {
            memcpy(target, g_origWingBytes, 7);
            VirtualProtect(target, 7, oldProt, &dummy);
            FlushInstructionCache(GetCurrentProcess(), target, 7);
        }
        g_wingHookInstalled = false;
        for (int i = 0; i < 50 && g_inWingHook.load(std::memory_order_acquire) > 0; ++i)
            Sleep(1);
        Sleep(10);
    }
    if (g_wingStubMem)
    {
        VirtualFree(g_wingStubMem, 0, MEM_RELEASE);
        g_wingStubMem = nullptr;
    }
}

// Apply active cheats continuously (and write 0 once when toggled OFF so cutscenes stay untouched!)
static void sync_trainer_to_engine(bool forceAll = false)
{
    if (!g_fc3Mod)
        g_fc3Mod = GetModuleHandleA("FC3_d3d11.dll");
    if (!g_fc3Mod)
    {
        g_hasCheats = false;
        return;
    }

    uintptr_t base    = reinterpret_cast<uintptr_t>(g_fc3Mod);
    if (!g_wingHookAttempted)
        install_wingsuit_hook(base);

    uintptr_t pCheats = resolve_cheats_struct(base);
    g_hasCheats       = (pCheats != 0);

    // Passive world-active tracking (1-byte read, zero engine calls from on_present)
    bool inWorld = is_world_active_ptr(base);
    if (inWorld != g_wasWorldActive)
    {
        g_wasWorldActive      = inWorld;
        g_wingsuitUnlockedNow = false;
        g_wingsuitInSave.store(false, std::memory_order_release);
    }

    // Permanent Wingsuit unlock in save (identical to Domino EnableAbilityUpgrade("SP_Wingsuit"))
    // Invoked strictly on-demand when the user clicks the checkbox while in active gameplay.
    if (g_st.pendingWingsuit)
    {
        g_st.pendingWingsuit = false;
        if (inWorld && g_hasCheats && g_wingNativeApiReady)
        {
            uint64_t playerId = query_local_player_id(base);
            if (playerId != 0xFFFFFFFFFFFFFFFFull)
            {
                invoke_set_ability_upgradable(base, playerId, kHashSpWingsuit);
                g_wingsuitUnlockedNow = true;
                g_wingsuitInSave.store(true, std::memory_order_release);
                snprintf(g_statusMsg, sizeof(g_statusMsg), "Wingsuit permanently unlocked (save game to keep).");
            }
            else
            {
                snprintf(g_statusMsg, sizeof(g_statusMsg), "Load into gameplay first to unlock Wingsuit.");
            }
        }
        else
        {
            snprintf(g_statusMsg, sizeof(g_statusMsg), "Load into gameplay first to unlock Wingsuit.");
        }
    }

    // Pause Menu "Reset Outposts" anytime unlock patch (pure code-byte toggle, zero background calls)
    if (g_st.unlockResetOutposts || g_prev.unlockResetOutposts || forceAll)
        apply_reset_outposts_unlock_patch(base, g_st.unlockResetOutposts);

    // 1. Live pCheats struct flags
    if (pCheats != 0)
    {
        if (g_st.godMode || g_prev.godMode || forceAll)
            write_i32_safe(pCheats + kOffGodMode, g_st.godMode ? 2 : 0);

        if (g_st.unlimitedAmmo || g_prev.unlimitedAmmo || forceAll)
            write_i32_safe(pCheats + kOffUnlimitedAmmo, g_st.unlimitedAmmo ? 1 : 0);

        if (g_st.ghostMode || g_prev.ghostMode || forceAll)
            write_i32_safe(pCheats + kOffIgnorePlayer, g_st.ghostMode ? 1 : 0);

        if (g_st.immortalEnemies || g_prev.immortalEnemies || forceAll)
            write_i32_safe(pCheats + kOffMercsGodMode, g_st.immortalEnemies ? 1 : 0);
    }

    // 2. Direct static engine CVars
    if (g_st.noProcRecoil || g_prev.noProcRecoil || forceAll)
        write_i32_safe(base + kRvaDisableProcRecoil, g_st.noProcRecoil ? 1 : 0);

    if (g_st.noWalletCap || g_prev.noWalletCap || forceAll)
        write_i32_safe(base + kRvaOverrideMoneyMax, g_st.noWalletCap ? 1 : 0);

    if (g_st.unlockAllShop || g_prev.unlockAllShop || forceAll)
        write_i32_safe(base + kRvaUnlockAllShopItems, g_st.unlockAllShop ? 1 : 0);

    if (g_st.freeCrafting || g_prev.freeCrafting || forceAll)
        write_i32_safe(base + kRvaCraftingUnlockAll, g_st.freeCrafting ? 1 : 0);

    if (g_st.unlockSkillLocks || g_prev.unlockSkillLocks || forceAll)
        write_i32_safe(base + kRvaIgnoreSkillLocking, g_st.unlockSkillLocks ? 1 : 0);

    // 3. One-shot commands (engine auto-zeroes both after awarding cash/XP!)
    if (g_st.pendingAddMoney > 0)
    {
        if (write_i32_safe(base + kRvaAddMoney, g_st.pendingAddMoney))
            g_st.pendingAddMoney = 0;
    }
    if (g_st.pendingAddXP > 0)
    {
        if (write_i32_safe(base + kRvaAddXP, g_st.pendingAddXP))
            g_st.pendingAddXP = 0;
    }

    g_prev  = g_st;
    g_dirty = false;
}

static void disable_all_cheats(const char *msg = "All cheats disabled.")
{
    g_st = TrainerState{};
    g_dirty = true;
    sync_trainer_to_engine(true);
    if (msg) snprintf(g_statusMsg, sizeof(g_statusMsg), "%s", msg);
}

static int count_active_cheats()
{
    int n = 0;
    if (g_st.godMode)          ++n;
    if (g_st.unlimitedAmmo)    ++n;
    if (g_st.ghostMode)        ++n;
    if (g_st.immortalEnemies)  ++n;
    if (g_st.noProcRecoil)     ++n;
    if (g_st.noWalletCap)      ++n;
    if (g_st.unlockAllShop)    ++n;
    if (g_st.freeCrafting)        ++n;
    if (g_st.unlockSkillLocks)    ++n;
    if (g_st.unlockResetOutposts) ++n;
    return n;
}

// ============================================================================
// ReShade Per-Frame Callback
// ============================================================================
static void on_present(reshade::api::command_queue *, reshade::api::swapchain *,
                       const reshade::api::rect *, const reshade::api::rect *,
                       uint32_t, const reshade::api::rect *)
{
    DWORD now = GetTickCount();
    if (g_dirty || (now - g_lastSync) >= 120)
    {
        g_lastSync = now;
        sync_trainer_to_engine(false);
    }
}

// ============================================================================
// Clean, Unified ImGui Panel (Matches Weather & Controller Add-ons)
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

    // Dynamic DPI / 4K scaling using pure float GetFontSize/GetFrameHeight
    // (avoids MSVC vs MinGW x86-32 ImVec2 struct-return ABI mismatch in CalcTextSize!)
    const float fs       = ImGui::GetFontSize();
    const float uiScale  = std::max(1.0f, fs / 13.0f);
    const float winW     = ImGui::GetWindowWidth();
    const float availW   = (winW > 120.0f) ? std::max(280.0f, winW - fs * 2.4f) : (520.0f * uiScale);
    const float col2X    = std::max(265.0f, ImGui::GetFrameHeight() + fs * 17.5f + 28.0f);
    const bool  twoCol   = (availW >= col2X + fs * 14.5f);
    const float cashBtnX = std::max(95.0f,  fs * 6.5f);

    // ------------------------------------------------------------------------
    // COMPACT UNIFIED STATUS BAR
    // ------------------------------------------------------------------------
    int active = count_active_cheats();
    ImGui::TextColored(colMuted, "Status:");
    ImGui::SameLine();
    if (!g_fc3Mod)
        ImGui::TextColored(colAmber, "Waiting for FC3_d3d11.dll (DX11 v1.06)");
    else if (!g_hasCheats)
        ImGui::TextColored(colAmber, "Main Menu (Load a save)");
    else
        ImGui::TextColored(colGreen, "Live");
    ImGui::SameLine();
    ImGui::TextColored(colMuted, "|");
    ImGui::SameLine();
    if (active == 0)
        ImGui::TextColored(colMuted, "0 Active Cheats");
    else
        ImGui::TextColored(colTeal, "%d Active Cheat%s", active, active == 1 ? "" : "s");
    ImGui::Separator();

    // ------------------------------------------------------------------------
    // COMBAT & TESTING
    // ------------------------------------------------------------------------
    if (ImGui::CollapsingHeader("Combat & Testing", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.08f, 0.58f, 0.52f, 1.0f));
        if (ImGui::Button("Test Mode"))
        {
            g_st.godMode         = true;
            g_st.unlimitedAmmo   = true;
            g_st.immortalEnemies = true;
            g_dirty = true;
            snprintf(g_statusMsg, sizeof(g_statusMsg), "Test Mode ON (God Mode + Unlimited Ammo + Immortal Enemies)");
        }
        ImGui::PopStyleColor();
        item_tip("Quick debug preset: enables God Mode, Unlimited Ammo, and Immortal Enemies for testing weapons, recoil, or Aim Assist.");
        ImGui::SameLine();
        if (ImGui::Button("Disable All Cheats"))
            disable_all_cheats("All cheats turned OFF.");
        item_tip("Disables all active cheats immediately (all cheats also reset to OFF automatically on game launch).");

        ImGui::Spacing();
        if (ImGui::Checkbox("God Mode", &g_st.godMode))
        {
            g_dirty = true;
            snprintf(g_statusMsg, sizeof(g_statusMsg), g_st.godMode ? "God Mode ON (Invincible)" : "God Mode OFF");
        }
        item_tip("Full invincibility against all damage.");
        if (twoCol) ImGui::SameLine(col2X);
        if (ImGui::Checkbox("Unlimited Ammo & Items", &g_st.unlimitedAmmo))
        {
            g_dirty = true;
            snprintf(g_statusMsg, sizeof(g_statusMsg), g_st.unlimitedAmmo ? "Unlimited Ammo ON" : "Unlimited Ammo OFF");
        }
        item_tip("Infinite ammo, no reload, infinite throwables and syringes.");

        if (ImGui::Checkbox("Immortal Enemies", &g_st.immortalEnemies))
        {
            g_dirty = true;
            snprintf(g_statusMsg, sizeof(g_statusMsg), g_st.immortalEnemies ? "Immortal Enemies ON (Target Practice)" : "Immortal Enemies OFF");
        }
        item_tip("Enemies still react to hits but cannot die (useful for testing Aim Assist, recoil, and weapon damage).");
        if (twoCol) ImGui::SameLine(col2X);
        if (ImGui::Checkbox("Ghost Mode (AI Ignores You)", &g_st.ghostMode))
        {
            g_dirty = true;
            snprintf(g_statusMsg, sizeof(g_statusMsg), g_st.ghostMode ? "Ghost Mode ON (Invisible to AI)" : "Ghost Mode OFF");
        }
        item_tip("Enemies and wildlife completely ignore the player until turned off.");

        if (ImGui::Checkbox("No Procedural Recoil", &g_st.noProcRecoil))
        {
            g_dirty = true;
            snprintf(g_statusMsg, sizeof(g_statusMsg), g_st.noProcRecoil ? "No Procedural Recoil ON" : "Normal Recoil Restored");
        }
        item_tip("Disables engine procedural weapon kick and camera recoil while firing.");
    }

    // ------------------------------------------------------------------------
    // ECONOMY, GEAR & PROGRESSION
    // ------------------------------------------------------------------------
    ImGui::Spacing();
    if (ImGui::CollapsingHeader("Economy, Gear & Progression", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::TextColored(colMuted, "Add Cash:");
        ImGui::SameLine(cashBtnX);
        if (ImGui::Button("+$1,000"))
        {
            g_st.pendingAddMoney += 1000;
            g_dirty = true;
            snprintf(g_statusMsg, sizeof(g_statusMsg), "Added $1,000");
        }
        item_tip("Adds $1,000 to wallet.");
        ImGui::SameLine();
        if (ImGui::Button("+$10,000"))
        {
            g_st.pendingAddMoney += 10000;
            g_dirty = true;
            snprintf(g_statusMsg, sizeof(g_statusMsg), "Added $10,000");
        }
        item_tip("Adds $10,000 to wallet.");
        ImGui::SameLine();
        if (ImGui::Button("+$50,000"))
        {
            g_st.pendingAddMoney += 50000;
            g_dirty = true;
            snprintf(g_statusMsg, sizeof(g_statusMsg), "Added $50,000");
        }
        item_tip("Adds $50,000 to wallet.");

        ImGui::TextColored(colMuted, "Add XP:");
        ImGui::SameLine(cashBtnX);
        if (ImGui::Button("+1,000 XP"))
        {
            g_st.pendingAddXP += 1000;
            g_dirty = true;
            snprintf(g_statusMsg, sizeof(g_statusMsg), "Added 1,000 XP");
        }
        item_tip("Adds 1,000 XP.");
        ImGui::SameLine();
        if (ImGui::Button("+5,000 XP"))
        {
            g_st.pendingAddXP += 5000;
            g_dirty = true;
            snprintf(g_statusMsg, sizeof(g_statusMsg), "Added 5,000 XP");
        }
        item_tip("Adds 5,000 XP.");
        ImGui::SameLine();
        if (ImGui::Button("+25,000 XP"))
        {
            g_st.pendingAddXP += 25000;
            g_dirty = true;
            snprintf(g_statusMsg, sizeof(g_statusMsg), "Added 25,000 XP");
        }
        item_tip("Adds 25,000 XP.");

        ImGui::Spacing();
        if (ImGui::Checkbox("No Wallet Cap", &g_st.noWalletCap))
        {
            g_dirty = true;
            snprintf(g_statusMsg, sizeof(g_statusMsg), g_st.noWalletCap ? "Wallet Cap Removed" : "Normal Wallet Cap Restored");
        }
        item_tip("Removes the vanilla Far Cry 3 wallet capacity cap (normally limited by your crafted Wallet tier).");
        if (twoCol) ImGui::SameLine(col2X);
        if (ImGui::Checkbox("Unlock All Shop Items", &g_st.unlockAllShop))
        {
            g_dirty = true;
            snprintf(g_statusMsg, sizeof(g_statusMsg), g_st.unlockAllShop ? "All Shop Items Unlocked" : "Normal Shop Locks Restored");
        }
        item_tip("Temporarily unlocks all weapons, signatures, and attachments in the shop regardless of Radio Tower or story progress.");

        if (ImGui::Checkbox("Free Crafting (No Skins)", &g_st.freeCrafting))
        {
            g_dirty = true;
            snprintf(g_statusMsg, sizeof(g_statusMsg), g_st.freeCrafting ? "Free Crafting ON" : "Normal Crafting Restored");
        }
        item_tip("Allows crafting any pouch, holster, wallet, or syringe without animal skins or leaves.");
        if (twoCol) ImGui::SameLine(col2X);
        if (ImGui::Checkbox("Unlock Skill Tree Locks", &g_st.unlockSkillLocks))
        {
            g_dirty = true;
            snprintf(g_statusMsg, sizeof(g_statusMsg), g_st.unlockSkillLocks ? "Skill Tree Story Locks Ignored" : "Normal Skill Locks Restored");
        }
        item_tip("Removes story-mission locks in the Skills menu so any skill can be unlocked with skill points.");

        bool wingChecked = g_wingsuitUnlockedNow ||
                           g_wingsuitInSave.load(std::memory_order_acquire) ||
                           g_st.pendingWingsuit;
        if (ImGui::Checkbox("Unlock Wingsuit (Permanent in Save)", &wingChecked))
        {
            if (g_wingsuitUnlockedNow || g_wingsuitInSave.load(std::memory_order_acquire))
            {
                snprintf(g_statusMsg, sizeof(g_statusMsg), "Wingsuit is already permanently unlocked in this save.");
            }
            else if (wingChecked)
            {
                g_st.pendingWingsuit = true;
                g_dirty = true;
                snprintf(g_statusMsg, sizeof(g_statusMsg), "Unlocking Wingsuit in save...");
            }
        }
        item_tip("Permanently unlocks the Wingsuit (SP_Wingsuit) in your current save, identical to reaching South Island. Save your game to keep it permanently after restarting (jump off high ground and press Shift / L3).");

        // --------------------------------------------------------------------
        // RESET OUTPOSTS ANYTIME (Unlocks native Pause -> Options -> Gameplay)
        // --------------------------------------------------------------------
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextColored(colTeal, "Outposts Control");
        ImGui::SameLine();
        if (!g_resetUnlockSigOk)
        {
            ImGui::TextColored(colMuted, "(DX11 v1.06 required)");
        }
        else if (g_st.unlockResetOutposts)
        {
            ImGui::TextColored(colGreen, "(Pause Menu Unlocked)");
        }
        else if (!g_wasWorldActive)
        {
            ImGui::TextColored(colMuted, "(Load a save)");
        }
        else
        {
            ImGui::TextColored(colMuted, "(Ready)");
        }

        if (!g_resetUnlockSigOk) ImGui::BeginDisabled();
        if (ImGui::Checkbox("Unlock \"Reset Outposts\" in Pause Menu", &g_st.unlockResetOutposts))
        {
            g_dirty = true;
            snprintf(g_statusMsg, sizeof(g_statusMsg),
                     g_st.unlockResetOutposts
                         ? "Reset Outposts unlocked: ESC -> Options -> Gameplay"
                         : "Vanilla Reset Outposts locks restored");
        }
        if (!g_resetUnlockSigOk) ImGui::EndDisabled();
        item_tip("Removes the vanilla 34/34 outposts and story-completion locks so the game's native ESC -> Options -> Gameplay -> Reset Outposts button works anytime safely (uses Far Cry 3's own confirmation dialog, save, and reload).");

        if (g_st.unlockResetOutposts)
        {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextColored(colGreen, "Active: open ESC -> Options -> Gameplay -> Reset Outposts anytime.");
            ImGui::PopTextWrapPos();
        }
    }

    // ------------------------------------------------------------------------
    // FOOTER
    // ------------------------------------------------------------------------
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.68f, 0.22f, 0.20f, 1.0f));
    if (ImGui::Button("Reset All Off"))
        disable_all_cheats("All cheats reset to OFF.");
    ImGui::PopStyleColor();
    item_tip("Disables all active toggles.");
    if (availW >= 420.0f * uiScale) ImGui::SameLine();
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(colMuted, "%s%s", (availW >= 420.0f * uiScale) ? "| " : "", g_statusMsg);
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
        g_initialized = true;
        register_present_event(true);
        reshade::register_overlay(nullptr, on_draw_settings);
        break;

    case DLL_PROCESS_DETACH:
        if (g_initialized)
        {
            reshade::unregister_overlay(nullptr, on_draw_settings);
            register_present_event(false);
            disable_all_cheats(nullptr);
            uninstall_wingsuit_hook();
            reshade::unregister_addon(hinstDLL);
            g_initialized = false;
        }
        break;
    }
    return TRUE;
}
