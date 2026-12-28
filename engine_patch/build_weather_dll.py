import struct, os, sys

if len(sys.argv) < 3:
    print("Usage: python build_weather_dll.py <input_vanilla_FC3_d3d11.dll> <output_FC3_d3d11.dll>")
    sys.exit(1)

BASE_DLL = sys.argv[1]
OUT_DLL  = sys.argv[2]

# Constants from PE inspection of FC3_d3d11.dll v1.06
WMOD_RVA = 0x02E18000
WMOD_RAW = 0x026F7C00  # Exact end of .reloc (aligned to 0x200)
WMOD_SZ  = 0x2000      # 8192 bytes (2 pages) for generous room

# Verified KERNEL32.dll IAT RVAs in FC3_d3d11.dll v1.06
IAT_GetTickCount       = 0x01BE10B8
IAT_GetModuleHandleA   = 0x01BE10D0
IAT_CloseHandle        = 0x01BE10E0
IAT_GetModuleFileNameA = 0x01BE10F8
IAT_GetProcAddress     = 0x01BE1108
IAT_CreateFileA        = 0x01BE1114
IAT_WriteFile          = 0x01BE11A8
# Verified FC3_d3d11.dll v1.06 ServiceRoot global RVA: *(uint8_t*)(*(void**)(base + RVA) + 0x6C) != 0 == world active (0 in Main Menu)
RVA_SERVICE_ROOT       = 0x02829BC4

# Hook sites in .text (raw = RVA - 0xC00)
RAW_UPDATE    = 0x013347F3  # RVA 0x013353F3 (orig: F3 0F 10 87 04 0A 00 00)
RAW_RESET     = 0x01336058  # RVA 0x01336C58 (orig: F3 0F 11 BB 04 0A 00 00)
RAW_CTOR      = 0x0133A8F1  # RVA 0x0133B4F1 (orig: F3 0F 11 93 0C 0A 00 00)
RAW_TIMESCALE = 0x0133C701  # RVA 0x0133D301 (orig: F3 0F 10 AB 58 07 00 00)
RAW_LIGHT_RNG = 0x01334830  # RVA 0x01335430 (orig: E8 EB B3 45 00 -> 15-bit rand(); patch to 30-bit RNG 0x01BE01D0!)
RVA_RNG30     = 0x01BE01D0
# Car Radio Rain Audio Fix: CVehicleSoundComponent::StartRadioMusic/StopRadioMusic
# Vanilla hardcodes g_SoundRegionsManager->m_MaxActiveRegions = 0 when car radio starts,
# evicting all active SoundRegions (killing rain, wind, and biome ambience).
# Patching the guard je -> jmp skips the region eviction while keeping car radio playback intact.
RAW_RADIO_START = 0x0135C99E  # RVA 0x0135D59E (orig: 74 14 -> EB 14)
RAW_RADIO_STOP  = 0x0135CA1E  # RVA 0x0135D61E (orig: 74 14 -> EB 14)

# Data strings & float constants inside .wmod at 0x1000..0x13FF
DATA_STRINGS = [
    ("sKernel32",       b"kernel32.dll\x00"),
    ("sGetProfInt",     b"GetPrivateProfileIntA\x00"),
    ("sGetLocalTime",   b"GetLocalTime\x00"),
    ("sSection",        b"Weather\x00"),
    ("sEnabled",        b"Enabled\x00"),
    ("sClearMin",       b"ClearMin\x00"),
    ("sClearMax",       b"ClearMax\x00"),
    ("sStormMin",       b"StormMin\x00"),
    ("sStormMax",       b"StormMax\x00"),
    ("sTransition",     b"Transition\x00"),
    ("sPersistent",     b"Persistent\x00"),
    ("sVariedWeather",  b"VariedWeather\x00"),
    ("sStartupRoll",    b"StartupRoll\x00"),
    ("sStartupChance",  b"StartupRainChance\x00"),
    ("sForceMode",      b"ForceMode\x00"),
    ("sCustomInt",      b"CustomIntensity\x00"),
    ("sInstantTrans",   b"InstantTransition\x00"),
    ("sCmdId",          b"CommandId\x00"),
    ("sCmdAction",      b"CommandAction\x00"),
    ("sDayCycleOn",     b"DayCycleEnabled\x00"),
    ("sDayDur",         b"DayDuration\x00"),
    ("sNightDur",       b"NightDuration\x00"),
    ("sFreezeTime",     b"FreezeTime\x00"),
    ("sAllowIdleTime",  b"AllowIdleTime\x00"),
    ("sSyncPcClock",    b"SyncPcClock\x00"),
    ("sPersistentTime", b"PersistentTime\x00"),
    ("sTimeCmdId",      b"TimeCommandId\x00"),
    ("sTargetTimeMin",  b"TargetTimeMinutes\x00"),
    ("sIniName",        b"WeatherMod.ini\x00"),
    ("sLiveName",       b"WeatherLive.dat\x00"),
]

OFF = {}
cur = 0x1000
for name, b in DATA_STRINGS:
    OFF[name] = cur
    cur += len(b)
cur = (cur + 3) & ~3

FLOATS = [
    ("fZero",        0.0),
    ("fTiny",        0.001),
    ("fPointZeroOne",0.01),
    ("fPointFour",   0.40),
    ("fOvercast",    0.45),
    ("fPointSix",    0.60),
    ("fRain",        0.75),
    ("fEighty",      0.80),
    ("fNinety",      0.90),
    ("fOne",         1.0),
    ("fThree",       3.0),
    ("fNegThree",   -3.0),
    ("fFour",        4.0),
    ("fSixty",       60.0),
    ("fHundred",     100.0),
    ("fSevenTwenty", 720.0),
    ("fDawnSec",     21600.0),  # 06:00
    ("fDuskSec",     64800.0),  # 18:00
]
for name, val in FLOATS:
    OFF[name] = cur
    cur += 4
assert cur <= 0x1400, f"Data strings/floats overflowed into 0x1400 (cur=0x{cur:X})"

# Runtime state & configuration variables at 0x1400..0x15FF
OFF.update({
    "initialized":      0x1400,
    "lastTick":         0x1404,
    "pGetProfInt":      0x1408,
    "pGetLocalTime":    0x140C,
    "lastCmdId":        0x1410,
    "lastTimeCmdId":    0x1414,
    "cfgEnabled":       0x1418,
    "cfgClearMin":      0x141C,
    "cfgClearMax":      0x1420,
    "cfgStormMin":      0x1424,
    "cfgStormMax":      0x1428,
    "cfgTransition":    0x142C,
    "cfgPersistent":    0x1430,
    "cfgForceMode":     0x1434,
    "cfgCustomInt":     0x1438,
    "cfgInstantTrans":  0x143C,
    "cfgCmdId":         0x1440,
    "cfgCmdAction":     0x1444,
    "cfgDayCycleOn":    0x1448,
    "cfgDayDur":        0x144C,
    "cfgNightDur":      0x1450,
    "cfgFreezeTime":    0x1454,
    "cfgAllowIdleTime": 0x1458,
    "cfgSyncPcClock":   0x145C,
    "cfgTimeCmdId":     0x1460,
    "cfgTargetTimeMin": 0x1464,
    "firstPollDone":    0x1468,
    "didPoll":          0x146C,
    "pcTimeSec":        0x1470,  # float (0.0..86399.0) from GetLocalTime
    "pcTimeValid":      0x1474,  # 1 once GetLocalTime succeeded
    "cfgVariedWeather": 0x1478,  # 1 = 50% Normal(80%), 30% Heavy(90%), 20% Storm(100%)
    "cfgStartupRoll":   0x147C,  # 1 = 25% rain on fresh save load + random clear elapsed
    "sysTime":          0x1480,  # 16-byte Win32 SYSTEMTIME struct
    "savedMagic":       0x1490,
    "savedA00":         0x1494,  # 16 bytes (+0xA00..+0xA0C)
    "saved664":         0x14A4,  # 20 bytes (+0x664..+0x674)
    "rngState":         0x14B8,  # 32-bit LCG state mixed with RDTSC
    "startupDone":      0x14BC,  # 1 once fresh-session startup roll completed (or skipped in cutscene)
    "liveBuf":          0x14C0,  # 72 bytes (18 dwords)
    "variedRolled":     0x1508,  # 1 once current storm's varied intensity has been rolled
    "cfgStartupChance":   0x150C,  # 0..100% chance of rain on fresh save load (default 25)
    "bytesWritten":       0x1510,
    "cfgPersistentTime":  0x1514,  # 1 = keep time of day on death / checkpoint reload (default 0)
    "savedTimeValid":     0x1518,  # 1 once an open-world timeOfDaySec has been saved
    "savedTimeSec":       0x151C,  # float copy of [edi + 0x758]
    "pendingRestoreTime": 0x1520,  # 1 set by Reset/Ctor; applied on first open-world frame after deserialize
    "iniPath":            0x1600,  # 512 bytes
    "livePath":         0x1800,  # 512 bytes
})

class Asm:
    """Minimal, auditable x86-32 assembler with symbolic labels & rel32 fixups."""
    def __init__(self):
        self.buf = bytearray()
        self.labels = {}
        self.fixups = []

    def pos(self): return len(self.buf)
    def label(self, name):
        assert name not in self.labels, f"Duplicate label: {name}"
        self.labels[name] = len(self.buf)
    def emit(self, bs): self.buf.extend(bs)
    def u32(self, v): self.buf.extend(struct.pack("<I", v & 0xFFFFFFFF))
    def i32(self, v): self.buf.extend(struct.pack("<i", v))

    def mov_r_ebp(self, reg, disp):
        self.emit(bytes([0x8B, 0x85 | (reg << 3)])); self.i32(disp)
    def mov_ebp_r(self, disp, reg):
        self.emit(bytes([0x89, 0x85 | (reg << 3)])); self.i32(disp)
    def mov_ebp_imm(self, disp, imm):
        self.emit(b"\xC7\x85"); self.i32(disp); self.u32(imm)
    def cmp_ebp_imm(self, disp, imm):
        self.emit(b"\x81\xBD"); self.i32(disp); self.u32(imm)
    def cmp_r_ebp(self, reg, disp):
        self.emit(bytes([0x3B, 0x85 | (reg << 3)])); self.i32(disp)
    def lea_r_ebp(self, reg, disp):
        self.emit(bytes([0x8D, 0x85 | (reg << 3)])); self.i32(disp)
    def push_imm(self, imm):
        self.emit(b"\x68"); self.u32(imm)
    def call_ebp_ptr(self, disp):
        self.emit(b"\xFF\x95"); self.i32(disp)
    def call_iat(self, iat_rva):
        self.emit(b"\xFF\x95"); self.i32(iat_rva - WMOD_RVA)

    def jmp(self, lbl):
        self.emit(b"\xE9"); self.fixups.append((len(self.buf), lbl)); self.i32(0)
    def call(self, lbl):
        self.emit(b"\xE8"); self.fixups.append((len(self.buf), lbl)); self.i32(0)
    def jcc(self, op2, lbl):
        self.emit(bytes([0x0F, op2])); self.fixups.append((len(self.buf), lbl)); self.i32(0)

    def je(self, l):  self.jcc(0x84, l)
    def jne(self, l): self.jcc(0x85, l)
    def jl(self, l):  self.jcc(0x8C, l)
    def jge(self, l): self.jcc(0x8D, l)
    def jle(self, l): self.jcc(0x8E, l)
    def jg(self, l):  self.jcc(0x8F, l)
    def jb(self, l):  self.jcc(0x82, l)
    def jae(self, l): self.jcc(0x83, l)
    def ja(self, l):  self.jcc(0x87, l)

    def get_wmod_base_into_ebp(self):
        self.emit(b"\xE8\x00\x00\x00\x00")
        pop_off = self.pos()
        self.emit(b"\x5D")
        self.emit(b"\x81\xED"); self.u32(pop_off)

    def resolve(self):
        for pos, lbl in self.fixups:
            assert lbl in self.labels, f"Missing label: {lbl}"
            rel = self.labels[lbl] - (pos + 4)
            struct.pack_into("<i", self.buf, pos, rel)
        return bytes(self.buf)

a = Asm()

# ==============================================================================
# 1. WMOD_UpdateHook (called from raw 0x13347F3; EDI = CEnvironmentManager*)
# ==============================================================================
a.label("WMOD_UpdateHook")
a.emit(b"\x60")
a.emit(b"\x83\xEC\x40")
a.emit(b"\x0F\x11\x04\x24")
a.emit(b"\x0F\x11\x4C\x24\x10")
a.emit(b"\x0F\x11\x54\x24\x20")
a.emit(b"\x0F\x11\x5C\x24\x30")

a.get_wmod_base_into_ebp()
a.mov_ebp_imm(OFF["didPoll"], 0)

# --- Step A: One-time Init ---
a.cmp_ebp_imm(OFF["initialized"], 0)
a.jne("after_init")
a.mov_ebp_imm(OFF["initialized"], 1)

# Resolve GetPrivateProfileIntA & GetLocalTime from kernel32.dll
a.lea_r_ebp(0, OFF["sKernel32"])
a.emit(b"\x50")
a.call_iat(IAT_GetModuleHandleA)
a.emit(b"\x85\xC0")
a.je("init_paths")
a.emit(b"\x89\xC3")                     # mov ebx, eax (save HMODULE kernel32)
a.lea_r_ebp(1, OFF["sGetProfInt"])
a.emit(b"\x51\x53")                     # push sGetProfInt; push kernel32
a.call_iat(IAT_GetProcAddress)
a.mov_ebp_r(OFF["pGetProfInt"], 0)
a.lea_r_ebp(1, OFF["sGetLocalTime"])
a.emit(b"\x51\x53")                     # push sGetLocalTime; push kernel32
a.call_iat(IAT_GetProcAddress)
a.mov_ebp_r(OFF["pGetLocalTime"], 0)

a.label("init_paths")
a.push_imm(260)
a.lea_r_ebp(0, OFF["iniPath"])
a.emit(b"\x50")
a.lea_r_ebp(1, -WMOD_RVA)
a.emit(b"\x51")
a.call_iat(IAT_GetModuleFileNameA)
a.emit(b"\x85\xC0")
a.je("fallback_rel_paths")

a.lea_r_ebp(6, OFF["iniPath"])
a.emit(b"\x8D\x4C\x06\xFF")
a.label("find_slash")
a.emit(b"\x3B\xCE")
a.jb("fallback_rel_paths")
a.emit(b"\x80\x39\x5C")
a.je("found_slash")
a.emit(b"\x49")
a.jmp("find_slash")

a.label("found_slash")
a.emit(b"\x2B\xCE")
a.emit(b"\x41")
a.emit(b"\x89\xCA")
a.emit(b"\x57")
a.lea_r_ebp(7, OFF["livePath"])
a.emit(b"\xFC\xF3\xA4")
a.lea_r_ebp(6, OFF["sLiveName"])
a.push_imm(len(b"WeatherLive.dat\x00")); a.emit(b"\x59")
a.emit(b"\xF3\xA4")
a.lea_r_ebp(7, OFF["iniPath"])
a.emit(b"\x03\xFA")
a.lea_r_ebp(6, OFF["sIniName"])
a.push_imm(len(b"WeatherMod.ini\x00")); a.emit(b"\x59")
a.emit(b"\xF3\xA4")
a.emit(b"\x5F")
a.jmp("after_init")

a.label("fallback_rel_paths")
a.emit(b"\x57")
a.lea_r_ebp(6, OFF["sIniName"]); a.lea_r_ebp(7, OFF["iniPath"])
a.push_imm(len(b"WeatherMod.ini\x00")); a.emit(b"\x59"); a.emit(b"\xFC\xF3\xA4")
a.lea_r_ebp(6, OFF["sLiveName"]); a.lea_r_ebp(7, OFF["livePath"])
a.push_imm(len(b"WeatherLive.dat\x00")); a.emit(b"\x59"); a.emit(b"\xF3\xA4")
a.emit(b"\x5F")

# --- Step B: Periodic 250ms INI Poll & PC Clock Sample ---
a.label("after_init")
a.call_iat(IAT_GetTickCount)
a.cmp_ebp_imm(OFF["firstPollDone"], 0)
a.je("do_poll")
a.mov_r_ebp(1, OFF["lastTick"])
a.emit(b"\x89\xC2")
a.emit(b"\x2B\xD1")
a.emit(b"\x81\xFA"); a.u32(250)
a.jb("after_poll")

a.label("do_poll")
a.mov_ebp_r(OFF["lastTick"], 0)
a.mov_ebp_imm(OFF["didPoll"], 1)
a.cmp_ebp_imm(OFF["pGetProfInt"], 0)
a.je("poll_pc_clock")

for key, dst, default in [
    ("sEnabled",       "cfgEnabled",       1),
    ("sClearMin",      "cfgClearMin",      60),
    ("sClearMax",      "cfgClearMax",      17220),
    ("sStormMin",      "cfgStormMin",      120),
    ("sStormMax",      "cfgStormMax",      600),
    ("sTransition",    "cfgTransition",    300),
    ("sPersistent",    "cfgPersistent",    1),
    ("sVariedWeather", "cfgVariedWeather", 1),
    ("sStartupRoll",   "cfgStartupRoll",   1),
    ("sStartupChance", "cfgStartupChance", 10),
    ("sForceMode",     "cfgForceMode",     0),
    ("sCustomInt",     "cfgCustomInt",     75),
    ("sInstantTrans",  "cfgInstantTrans",  3),
    ("sCmdId",         "cfgCmdId",         0),
    ("sCmdAction",     "cfgCmdAction",     0),
    ("sDayCycleOn",    "cfgDayCycleOn",    1),
    ("sDayDur",        "cfgDayDur",        36),
    ("sNightDur",      "cfgNightDur",      36),
    ("sFreezeTime",     "cfgFreezeTime",     0),
    ("sAllowIdleTime",  "cfgAllowIdleTime",  1),
    ("sSyncPcClock",    "cfgSyncPcClock",    0),
    ("sPersistentTime", "cfgPersistentTime", 1),
    ("sTimeCmdId",      "cfgTimeCmdId",      0),
    ("sTargetTimeMin", "cfgTargetTimeMin", 720),
]:
    a.lea_r_ebp(0, OFF[key])
    a.emit(b"\xBA"); a.i32(default)
    a.call("ReadIniInt")
    a.mov_ebp_r(OFF[dst], 0)

# Safety clamps
for field in ("cfgClearMin", "cfgStormMin", "cfgTransition", "cfgInstantTrans", "cfgDayDur", "cfgNightDur"):
    a.cmp_ebp_imm(OFF[field], 1)
    a.jge(f"ok_{field}")
    a.mov_ebp_imm(OFF[field], 1)
    a.label(f"ok_{field}")

for field, hi in (("cfgDayDur", 720), ("cfgNightDur", 720), ("cfgCustomInt", 100), ("cfgStartupChance", 100), ("cfgTargetTimeMin", 1439)):
    a.cmp_ebp_imm(OFF[field], hi)
    a.jle(f"okhi_{field}")
    a.mov_ebp_imm(OFF[field], hi)
    a.label(f"okhi_{field}")

for field in ("cfgCustomInt", "cfgStartupChance", "cfgTargetTimeMin"):
    a.cmp_ebp_imm(OFF[field], 0)
    a.jge(f"oklo_{field}")
    a.mov_ebp_imm(OFF[field], 0)
    a.label(f"oklo_{field}")

a.mov_r_ebp(0, OFF["cfgClearMin"])
a.cmp_r_ebp(0, OFF["cfgClearMax"])
a.jle("ok_cmax")
a.mov_ebp_r(OFF["cfgClearMax"], 0)
a.label("ok_cmax")

a.mov_r_ebp(0, OFF["cfgStormMin"])
a.cmp_r_ebp(0, OFF["cfgStormMax"])
a.jle("poll_pc_clock")
a.mov_ebp_r(OFF["cfgStormMax"], 0)

# Sample real PC local clock if SyncPcClock != 0 (used by WMOD_TimeScaleHook!)
a.label("poll_pc_clock")
a.cmp_ebp_imm(OFF["cfgSyncPcClock"], 0)
a.je("sync_first_poll")
a.cmp_ebp_imm(OFF["pGetLocalTime"], 0)
a.je("sync_first_poll")
a.lea_r_ebp(0, OFF["sysTime"])
a.emit(b"\x50")
a.call_ebp_ptr(OFF["pGetLocalTime"])    # GetLocalTime(&sysTime)
# Compute pcSeconds = wHour*3600 + wMinute*60 + wSecond (offsets +8, +10, +12 in SYSTEMTIME)
a.emit(b"\x0F\xB7\x85"); a.i32(OFF["sysTime"] + 8)   # movzx eax, word [ebp + sysTime + 8] (wHour)
a.emit(b"\x69\xC0"); a.i32(3600)                     # imul eax, eax, 3600
a.emit(b"\x0F\xB7\x8D"); a.i32(OFF["sysTime"] + 10)  # movzx ecx, word [ebp + sysTime + 10] (wMinute)
a.emit(b"\x6B\xC9\x3C")                              # imul ecx, ecx, 60
a.emit(b"\x01\xC8")                                  # add eax, ecx
a.emit(b"\x0F\xB7\x8D"); a.i32(OFF["sysTime"] + 12)  # movzx ecx, word [ebp + sysTime + 12] (wSecond)
a.emit(b"\x01\xC8")                                  # add eax, ecx
a.emit(b"\xF3\x0F\x2A\xC0")                          # cvtsi2ss xmm0, eax
a.emit(b"\xF3\x0F\x11\x85"); a.i32(OFF["pcTimeSec"]) # movss [ebp + pcTimeSec], xmm0
a.mov_ebp_imm(OFF["pcTimeValid"], 1)

# On VERY FIRST poll after startup, sync lastCmdId & lastTimeCmdId so stale one-shots never fire!
a.label("sync_first_poll")
a.cmp_ebp_imm(OFF["firstPollDone"], 0)
a.jne("after_poll")
a.mov_ebp_imm(OFF["firstPollDone"], 1)
a.mov_r_ebp(0, OFF["cfgCmdId"])
a.mov_ebp_r(OFF["lastCmdId"], 0)
a.mov_r_ebp(0, OFF["cfgTimeCmdId"])
a.mov_ebp_r(OFF["lastTimeCmdId"], 0)

# --- Step C: Per-frame Weather Application (ONLY when gameplay world is active & open world!) ---
a.label("after_poll")
# Guard against Main Menu / pre-load background CEnvironmentManager ticks:
# ServiceRoot = *(void**)(base + 0x02829BC4); *(uint8_t*)(ServiceRoot + 0x6C) == 0 in Main Menu!
a.mov_r_ebp(0, RVA_SERVICE_ROOT - WMOD_RVA) # mov eax, [base + 0x02829BC4]
a.emit(b"\x85\xC0")                         # test eax, eax
a.je("done_update")
a.emit(b"\x80\x78\x6C\x00")                 # cmp byte ptr [eax + 0x6C], 0
a.je("done_update")

a.emit(b"\x83\xBF\x60\x06\x00\x00\x00")
a.je("in_open_world")
# Launched directly into cutscene / New Game intro / cave -> mark startupDone so we never slam rain after intro!
a.mov_ebp_imm(OFF["startupDone"], 1)
a.mov_ebp_imm(OFF["pendingRestoreTime"], 0)
a.jmp("maybe_write_live")

a.label("in_open_world")
# C0. Restore persistent Time of Day on first open-world frame after death / checkpoint reload
a.cmp_ebp_imm(OFF["pendingRestoreTime"], 0)
a.je("after_restore_time")
a.mov_ebp_imm(OFF["pendingRestoreTime"], 0)
a.cmp_ebp_imm(OFF["cfgPersistentTime"], 0)
a.je("after_restore_time")
a.cmp_ebp_imm(OFF["savedTimeValid"], 0)
a.je("after_restore_time")
a.cmp_ebp_imm(OFF["cfgSyncPcClock"], 0)
a.jne("after_restore_time")
a.mov_r_ebp(0, OFF["savedTimeSec"])
a.emit(b"\x89\x87\x58\x07\x00\x00")         # mov [edi + 0x758], eax
a.label("after_restore_time")

# C1. Apply INI timers to CEnvironmentWeather* ([edi+0x748]) if Enabled != 0
a.cmp_ebp_imm(OFF["cfgEnabled"], 0)
a.je("check_startup_roll")
a.emit(b"\x8B\x8F\x48\x07\x00\x00")
a.emit(b"\x85\xC9")
a.je("check_startup_roll")
for field, woff in [
    ("cfgClearMin",   0x04),
    ("cfgClearMax",   0x08),
    ("cfgStormMin",   0x0C),
    ("cfgStormMax",   0x10),
    ("cfgTransition", 0x14),
]:
    a.mov_r_ebp(0, OFF[field])
    a.emit(b"\xF3\x0F\x2A\xC0")
    a.emit(bytes([0xF3, 0x0F, 0x11, 0x41, woff]))

# C1b. Organic Startup Weather Roll (runs ONCE per launch on a fresh open-world save!)
#      Uses configurable StartupRainChance (0..100%, default 25%) for active rain (80/90/100%);
#      otherwise loads sunny with randomized elapsed Clear timer (0..60% of ClearMax).
a.label("check_startup_roll")
a.cmp_ebp_imm(OFF["startupDone"], 0)
a.jne("check_varied")
a.mov_ebp_imm(OFF["startupDone"], 1)
a.cmp_ebp_imm(OFF["cfgStartupRoll"], 0)
a.je("check_varied")
a.cmp_ebp_imm(OFF["savedMagic"], 0)
a.jne("check_varied")
a.cmp_ebp_imm(OFF["cfgForceMode"], 0)
a.jne("check_varied")
a.emit(b"\x83\xBF\x74\x06\x00\x00\x00")     # currentStorm == 0.0f?
a.jne("check_varied")
a.emit(b"\x83\xBF\x68\x06\x00\x00\x00")     # interpTo == 0.0f?
a.jne("check_varied")
a.call("RunStartupRoll")

# C1c. Varied Rain Intensity on natural StartStorm (50% Normal 80%, 30% Heavy 90%, 20% Tropical Storm 100%)
a.label("check_varied")
a.emit(b"\x83\xBF\x68\x06\x00\x00\x00")     # interpTo == 0.0f (Clear)?
a.jne("varied_maybe_roll")
a.mov_ebp_imm(OFF["variedRolled"], 0)       # Reset guard for the next rain event
a.jmp("check_cmd")

a.label("varied_maybe_roll")
a.cmp_ebp_imm(OFF["cfgVariedWeather"], 0)
a.je("check_cmd")
a.cmp_ebp_imm(OFF["cfgForceMode"], 0)
a.jne("check_cmd")
a.cmp_ebp_imm(OFF["variedRolled"], 0)
a.jne("check_cmd")
a.emit(b"\x81\xBF\x68\x06\x00\x00"); a.u32(0x3F800000) # interpTo == 1.0f?
a.jne("check_cmd")
a.emit(b"\x83\xBF\x70\x06\x00\x00\x00")     # interpElapsed == 0.0f?
a.jne("check_cmd")
a.emit(b"\xF3\x0F\x10\x87\x64\x06\x00\x00") # interpFrom < 0.01f?
a.emit(b"\x0F\x2F\x85"); a.i32(OFF["fPointZeroOne"])
a.jae("check_cmd")
a.mov_ebp_imm(OFF["variedRolled"], 1)
a.call("PickRainIntensity")                 # eax = 0.80f / 0.90f / 1.00f
a.emit(b"\x89\x87\x68\x06\x00\x00")         # overwrite interpTo!

# C2. Check one-shot CommandId / CommandAction
a.label("check_cmd")
a.mov_r_ebp(0, OFF["cfgCmdId"])
a.emit(b"\x85\xC0")
a.je("check_force")
a.cmp_r_ebp(0, OFF["lastCmdId"])
a.je("check_force")
a.mov_ebp_r(OFF["lastCmdId"], 0)

a.mov_r_ebp(0, OFF["cfgCmdAction"])
a.emit(b"\x83\xF8\x01"); a.je("cmd_clear")
a.emit(b"\x83\xF8\x02"); a.je("cmd_overcast")
a.emit(b"\x83\xF8\x03"); a.je("cmd_rain")
a.emit(b"\x83\xF8\x04"); a.je("cmd_heavy")
a.emit(b"\x83\xF8\x05"); a.je("cmd_reset_timer")
a.emit(b"\x83\xF8\x06"); a.je("cmd_custom")
a.emit(b"\x83\xF8\x07"); a.je("cmd_test_load_roll")
a.jmp("check_force")

a.label("cmd_clear")
a.mov_r_ebp(0, OFF["fZero"]); a.emit(b"\x31\xD2")
a.call("StartCustomTransition")
a.jmp("check_force")

a.label("cmd_overcast")
a.mov_r_ebp(0, OFF["fOvercast"]); a.emit(b"\x31\xD2")
a.call("StartCustomTransition")
a.jmp("check_force")

a.label("cmd_rain")
a.mov_r_ebp(0, OFF["fRain"]); a.emit(b"\x31\xD2")
a.call("StartCustomTransition")
a.jmp("check_force")

a.label("cmd_heavy")
a.mov_r_ebp(0, OFF["fOne"]); a.emit(b"\xBA"); a.i32(1)
a.call("StartCustomTransition")
a.jmp("check_force")

a.label("cmd_reset_timer")
a.emit(b"\xC7\x87\x00\x0A\x00\x00\x00\x00\x00\x00")
a.jmp("check_force")

a.label("cmd_custom")
a.call("GetCustomIntensityFloat")
a.call("StartCustomTransition")
a.jmp("check_force")

a.label("cmd_test_load_roll")
# Simulate a fresh save load live using the exact same RunStartupRoll helper!
a.call("RunStartupRoll")
a.jmp("check_force")

# C3. Continuous ForceMode Lock
a.label("check_force")
a.mov_r_ebp(0, OFF["cfgForceMode"])
a.emit(b"\x85\xC0")
a.je("check_unfreeze_tod")

a.emit(b"\xC7\x87\x00\x0A\x00\x00\x00\x00\x00\x00")
a.emit(b"\x83\xF8\x01"); a.je("force_clear")
a.emit(b"\x83\xF8\x02"); a.je("force_overcast")
a.emit(b"\x83\xF8\x03"); a.je("force_rain")
a.emit(b"\x83\xF8\x04"); a.je("force_heavy")
a.emit(b"\x83\xF8\x05"); a.je("force_custom")
a.jmp("check_unfreeze_tod")

a.label("force_clear")
a.mov_r_ebp(0, OFF["fZero"]); a.emit(b"\x31\xD2")
a.jmp("force_apply")

a.label("force_overcast")
a.mov_r_ebp(0, OFF["fOvercast"]); a.emit(b"\x31\xD2")
a.jmp("force_apply")

a.label("force_rain")
a.mov_r_ebp(0, OFF["fRain"]); a.emit(b"\x31\xD2")
a.jmp("force_apply")

a.label("force_heavy")
a.mov_r_ebp(0, OFF["fOne"]); a.emit(b"\xBA"); a.i32(1)
a.jmp("force_apply")

a.label("force_custom")
a.call("GetCustomIntensityFloat")

a.label("force_apply")
a.emit(b"\x39\x87\x68\x06\x00\x00")
a.je("check_unfreeze_tod")
a.call("StartCustomTransition")

# C4. Bypass Ubisoft's idle/standing-still Time-of-Day freeze ([edi+0x89C] < [edi+0x8A0])
#     when AllowIdleTime != 0, SyncPcClock != 0, OR a manual Time Jump is pending!
a.label("check_unfreeze_tod")
a.cmp_ebp_imm(OFF["cfgAllowIdleTime"], 0)
a.jne("unfreeze_idle_tod")
a.cmp_ebp_imm(OFF["cfgSyncPcClock"], 0)
a.jne("unfreeze_idle_tod")
a.mov_r_ebp(0, OFF["cfgTimeCmdId"])
a.emit(b"\x85\xC0")
a.je("save_persist")
a.cmp_r_ebp(0, OFF["lastTimeCmdId"])
a.je("save_persist")
a.label("unfreeze_idle_tod")
a.emit(b"\xF3\x0F\x10\x87\xA0\x08\x00\x00") # movss xmm0, [edi + 0x8A0]
a.emit(b"\xF3\x0F\x58\x85"); a.i32(OFF["fOne"]) # addss xmm0, 1.0f
a.emit(b"\xF3\x0F\x11\x87\x9C\x08\x00\x00") # movss [edi + 0x89C], xmm0

# C5. Save persistent weather & time state
a.label("save_persist")
a.mov_ebp_imm(OFF["savedMagic"], 0x52485457)
a.emit(b"\x8B\x87\x58\x07\x00\x00")         # mov eax, [edi + 0x758] (timeOfDaySec)
a.mov_ebp_r(OFF["savedTimeSec"], 0)
a.mov_ebp_imm(OFF["savedTimeValid"], 1)
a.emit(b"\x57")
a.emit(b"\x89\xFA")
a.emit(b"\xFC")
a.emit(b"\x8D\xB2\x00\x0A\x00\x00")
a.lea_r_ebp(7, OFF["savedA00"])
a.emit(b"\x6A\x04\x59\xF3\xA5")
a.emit(b"\x8D\xB2\x64\x06\x00\x00")
a.lea_r_ebp(7, OFF["saved664"])
a.emit(b"\x6A\x05\x59\xF3\xA5")
a.emit(b"\x5F")

# --- Step D: Export 72-byte live telemetry ---
a.label("maybe_write_live")
a.cmp_ebp_imm(OFF["didPoll"], 0)
a.je("done_update")

a.mov_ebp_imm(OFF["liveBuf"] + 0x00, 0x4C334346)  # "FC3L"
a.mov_r_ebp(0, OFF["lastTick"]);       a.mov_ebp_r(OFF["liveBuf"] + 0x04, 0)
a.emit(b"\x8B\x87\x00\x0A\x00\x00");   a.mov_ebp_r(OFF["liveBuf"] + 0x08, 0)
a.emit(b"\x8B\x87\x04\x0A\x00\x00");   a.mov_ebp_r(OFF["liveBuf"] + 0x0C, 0)
a.emit(b"\x8B\x87\x64\x06\x00\x00");   a.mov_ebp_r(OFF["liveBuf"] + 0x10, 0)
a.emit(b"\x8B\x87\x68\x06\x00\x00");   a.mov_ebp_r(OFF["liveBuf"] + 0x14, 0)
a.emit(b"\x8B\x87\x6C\x06\x00\x00");   a.mov_ebp_r(OFF["liveBuf"] + 0x18, 0)
a.emit(b"\x8B\x87\x70\x06\x00\x00");   a.mov_ebp_r(OFF["liveBuf"] + 0x1C, 0)
a.emit(b"\x8B\x87\x60\x06\x00\x00");   a.mov_ebp_r(OFF["liveBuf"] + 0x20, 0)

a.emit(b"\x8B\x8F\x48\x07\x00\x00")
a.emit(b"\x85\xC9")
a.je("zero_tpl_live")
for idx, woff in enumerate([0x04, 0x08, 0x0C, 0x10, 0x14]):
    a.emit(bytes([0x8B, 0x41, woff]))
    a.mov_ebp_r(OFF["liveBuf"] + 0x24 + idx * 4, 0)
a.jmp("live_extra")
a.label("zero_tpl_live")
for idx in range(5):
    a.mov_ebp_imm(OFF["liveBuf"] + 0x24 + idx * 4, 0)

a.label("live_extra")
a.emit(b"\x8B\x87\x74\x06\x00\x00");   a.mov_ebp_r(OFF["liveBuf"] + 0x38, 0)
a.mov_r_ebp(0, OFF["cfgEnabled"])
a.emit(b"\x83\xE0\x01")
a.mov_r_ebp(1, OFF["cfgPersistent"])
a.emit(b"\x83\xE1\x01\xD1\xE1\x09\xC8")
a.mov_r_ebp(1, OFF["cfgForceMode"])
a.emit(b"\x83\xE1\x0F\xC1\xE1\x04\x09\xC8")
a.mov_r_ebp(1, OFF["cfgCustomInt"])
a.emit(b"\x81\xE1"); a.u32(0xFF)
a.emit(b"\xC1\xE1\x08\x09\xC8")
a.mov_ebp_r(OFF["liveBuf"] + 0x3C, 0)

a.emit(b"\x8B\x87\x58\x07\x00\x00");   a.mov_ebp_r(OFF["liveBuf"] + 0x40, 0)
# +0x44: dayStatus = (dayOn&1) | ((freeze&1)<<1) | ((allowIdle&1)<<2) | ((syncPc&1)<<3) | ((dayDur&0xFFF)<<4) | ((nightDur&0xFFF)<<16)
a.mov_r_ebp(0, OFF["cfgDayCycleOn"])
a.emit(b"\x83\xE0\x01")
a.mov_r_ebp(1, OFF["cfgFreezeTime"])
a.emit(b"\x83\xE1\x01\xD1\xE1\x09\xC8")
a.mov_r_ebp(1, OFF["cfgAllowIdleTime"])
a.emit(b"\x83\xE1\x01\xC1\xE1\x02\x09\xC8")
a.mov_r_ebp(1, OFF["cfgSyncPcClock"])
a.emit(b"\x83\xE1\x01\xC1\xE1\x03\x09\xC8")
a.mov_r_ebp(1, OFF["cfgDayDur"])
a.emit(b"\x81\xE1"); a.u32(0xFFF)
a.emit(b"\xC1\xE1\x04\x09\xC8")
a.mov_r_ebp(1, OFF["cfgNightDur"])
a.emit(b"\x81\xE1"); a.u32(0xFFF)
a.emit(b"\xC1\xE1\x10\x09\xC8")
a.mov_ebp_r(OFF["liveBuf"] + 0x44, 0)

a.push_imm(0)
a.push_imm(0x80)
a.push_imm(2)
a.push_imm(0)
a.push_imm(3)
a.push_imm(0x40000000)
a.lea_r_ebp(0, OFF["livePath"]); a.emit(b"\x50")
a.call_iat(IAT_CreateFileA)
a.emit(b"\x83\xF8\xFF")
a.je("done_update")
a.emit(b"\x89\xC3")
a.push_imm(0)
a.lea_r_ebp(0, OFF["bytesWritten"]); a.emit(b"\x50")
a.push_imm(72)
a.lea_r_ebp(0, OFF["liveBuf"]); a.emit(b"\x50")
a.emit(b"\x53")
a.call_iat(IAT_WriteFile)
a.emit(b"\x53")
a.call_iat(IAT_CloseHandle)

a.label("done_update")
a.emit(b"\x0F\x10\x04\x24")
a.emit(b"\x0F\x10\x4C\x24\x10")
a.emit(b"\x0F\x10\x54\x24\x20")
a.emit(b"\x0F\x10\x5C\x24\x30")
a.emit(b"\x83\xC4\x40")
a.emit(b"\x61")
a.emit(b"\xF3\x0F\x10\x87\x04\x0A\x00\x00")
a.emit(b"\xC3")

# ==============================================================================
# Helper: ReadIniInt(eax=key_ptr, edx=default_val) -> eax
# ==============================================================================
a.label("ReadIniInt")
a.lea_r_ebp(1, OFF["iniPath"])
a.emit(b"\x51\x52\x50")
a.lea_r_ebp(1, OFF["sSection"])
a.emit(b"\x51")
a.call_ebp_ptr(OFF["pGetProfInt"])
a.emit(b"\xC3")

# ==============================================================================
# Helper: GetCustomIntensityFloat() -> eax=float bits, edx=(1 if 100 else 0)
# ==============================================================================
a.label("GetCustomIntensityFloat")
a.mov_r_ebp(0, OFF["cfgCustomInt"])
a.emit(b"\x31\xD2")
a.emit(b"\x83\xF8\x64")
a.jl("cint_conv")
a.mov_r_ebp(0, OFF["fOne"])
a.emit(b"\xBA"); a.i32(1)
a.emit(b"\xC3")
a.label("cint_conv")
a.emit(b"\xF3\x0F\x2A\xC0")
a.emit(b"\xF3\x0F\x5E\x85"); a.i32(OFF["fHundred"])
a.emit(b"\x66\x0F\x7E\xC0")
a.emit(b"\xC3")

# ==============================================================================
# Helper: RollPercent() -> eax in 0..99 (clobbers eax, ecx, edx)
# ==============================================================================
a.label("RollPercent")
a.emit(b"\x0F\x31")                         # rdtsc
a.emit(b"\x33\x85"); a.i32(OFF["rngState"]) # xor eax, [ebp + rngState]
a.emit(b"\x69\xC0"); a.u32(1664525)         # imul eax, eax, 1664525
a.emit(b"\x05");     a.u32(1013904223)      # add eax, 1013904223
a.mov_ebp_r(OFF["rngState"], 0)
a.emit(b"\xC1\xE8\x08")                     # shr eax, 8
a.emit(b"\x31\xD2")                         # xor edx, edx
a.emit(b"\xB9");     a.u32(100)             # mov ecx, 100
a.emit(b"\xF7\xF1")                         # div ecx -> edx = 0..99
a.emit(b"\x89\xD0")                         # mov eax, edx
a.emit(b"\xC3")

# ==============================================================================
# Helper: PickRainIntensity() -> eax = float bits (0.80f / 0.90f / 1.00f)
#   Weighted: 50% Normal Rain (80%), 30% Heavy Rain (90%), 20% Tropical Storm (100%)
# ==============================================================================
a.label("PickRainIntensity")
a.cmp_ebp_imm(OFF["cfgVariedWeather"], 0)
a.je("pick_100")
a.call("RollPercent")
a.emit(b"\x83\xF8\x32")                     # < 50 -> 50% chance
a.jb("pick_80")
a.emit(b"\x83\xF8\x50")                     # < 80 -> 30% chance
a.jb("pick_90")
a.label("pick_100")
a.mov_r_ebp(0, OFF["fOne"])
a.emit(b"\xC3")
a.label("pick_80")
a.mov_r_ebp(0, OFF["fEighty"])
a.emit(b"\xC3")
a.label("pick_90")
a.mov_r_ebp(0, OFF["fNinety"])
a.emit(b"\xC3")

# ==============================================================================
# Helper: RunStartupRoll(edi=CEnvMgr*) -> rolls active rain (cfgStartupChance%) or sunny
#   Used by BOTH real fresh-session save load (C1b) AND Debug "Test Load Roll" (Action=7)!
# ==============================================================================
a.label("RunStartupRoll")
a.emit(b"\x8B\x8F\x48\x07\x00\x00")         # CEnvironmentWeather* != NULL?
a.emit(b"\x85\xC9")
a.je("sroll_done")
a.call("RollPercent")                       # eax = 0..99
a.cmp_r_ebp(0, OFF["cfgStartupChance"])     # cmp eax, [ebp + cfgStartupChance]
a.jae("sroll_sunny")

# Active rain on load (80% / 90% / 100%) starting cleanly at timerSec = 0.0f!
a.call("PickRainIntensity")                 # eax = 0.80f / 0.90f / 1.00f
a.emit(b"\x89\x87\x64\x06\x00\x00")         # interpFrom
a.emit(b"\x89\x87\x68\x06\x00\x00")         # interpTo
a.emit(b"\x89\x87\x74\x06\x00\x00")         # currentStorm
a.emit(b"\x89\x87\x04\x0A\x00\x00")         # stormFactor
a.mov_r_ebp(0, OFF["fOne"])
a.emit(b"\x89\x87\x6C\x06\x00\x00")         # interpDuration = 1.0f
a.emit(b"\x89\x87\x70\x06\x00\x00")         # interpElapsed  = 1.0f
a.emit(b"\x89\x87\x0C\x0A\x00\x00")         # lightningMultiplier = 1.0f (normal lighting, NEVER 0.0f!)
a.mov_r_ebp(0, OFF["fOne"])
a.emit(b"\x89\x87\x08\x0A\x00\x00")         # lightningTimer = 1.0f (exp(-12)=0 -> no silent flash, AND waits >=3s after load before first thunder!)
a.mov_ebp_imm(OFF["variedRolled"], 1)
a.emit(b"\xC7\x87\x00\x0A\x00\x00\x00\x00\x00\x00") # timerSec = 0.0f (full natural rain duration!)
a.emit(b"\xC3")

a.label("sroll_sunny")
# Clean sunny sky with timerSec = 0.0f (respects configured Clear Min/Max honestly!)
a.emit(b"\xC7\x87\x64\x06\x00\x00\x00\x00\x00\x00") # interpFrom = 0
a.emit(b"\xC7\x87\x68\x06\x00\x00\x00\x00\x00\x00") # interpTo = 0
a.emit(b"\xC7\x87\x74\x06\x00\x00\x00\x00\x00\x00") # currentStorm = 0
a.emit(b"\xC7\x87\x04\x0A\x00\x00\x00\x00\x00\x00") # stormFactor = 0
a.mov_r_ebp(0, OFF["fOne"])
a.emit(b"\x89\x87\x6C\x06\x00\x00")                 # interpDuration = 1.0f
a.emit(b"\x89\x87\x70\x06\x00\x00")                 # interpElapsed = 1.0f
a.emit(b"\x89\x87\x0C\x0A\x00\x00")                 # lightningMultiplier = 1.0f (CRITICAL: normal sunny sky lighting!)
a.mov_r_ebp(0, OFF["fFour"])
a.emit(b"\x89\x87\x08\x0A\x00\x00")                 # lightningTimer = 4.0f (no flash)
a.mov_ebp_imm(OFF["variedRolled"], 0)
a.emit(b"\xC7\x87\x00\x0A\x00\x00\x00\x00\x00\x00") # timerSec = 0.0f (honest clear countdown!)
a.label("sroll_done")
a.emit(b"\xC3")

# ==============================================================================
# Helper: StartCustomTransition(edi=CEnvMgr*, eax=target_float_bits, edx=enable_lightning)
# ==============================================================================
a.label("StartCustomTransition")
a.mov_ebp_imm(OFF["variedRolled"], 1)
a.emit(b"\xC7\x87\x00\x0A\x00\x00\x00\x00\x00\x00")
a.emit(b"\x8B\x8F\x74\x06\x00\x00")
a.emit(b"\x89\x8F\x64\x06\x00\x00")
a.emit(b"\x89\x87\x68\x06\x00\x00")
a.emit(b"\xC7\x87\x70\x06\x00\x00\x00\x00\x00\x00")
a.mov_r_ebp(1, OFF["cfgInstantTrans"])
a.emit(b"\xF3\x0F\x2A\xC1")
a.emit(b"\xF3\x0F\x11\x87\x6C\x06\x00\x00")
a.emit(b"\x85\xD2")
a.je("tr_done")
# Prime lightningTimer to 4.0f and lightningMultiplier to 1.0f (normal lighting, zero silent flash!)
# so ONLY real TriggerLightning() fires flashes WITH real thunder audio (001a4a01.spk) at 100%!
a.mov_r_ebp(0, OFF["fFour"])
a.emit(b"\x89\x87\x08\x0A\x00\x00")
a.mov_r_ebp(0, OFF["fOne"])
a.emit(b"\x89\x87\x0C\x0A\x00\x00")
a.label("tr_done")
a.emit(b"\xC3")

# ==============================================================================
# 2. WMOD_ResetHook & 3. WMOD_CtorHook
# ==============================================================================
a.label("WMOD_ResetHook")
a.emit(b"\xF3\x0F\x11\xBB\x04\x0A\x00\x00")
a.jmp("WMOD_RestoreCommon")

a.label("WMOD_CtorHook")
a.emit(b"\xF3\x0F\x11\x93\x0C\x0A\x00\x00")

a.label("WMOD_RestoreCommon")
a.emit(b"\x51\x55\x56\x57")
a.get_wmod_base_into_ebp()
a.cmp_ebp_imm(OFF["cfgPersistent"], 0)
a.je("check_restore_time")
a.cmp_ebp_imm(OFF["savedMagic"], 0x52485457)
a.jne("check_restore_time")
a.emit(b"\xFC")
a.lea_r_ebp(6, OFF["savedA00"])
a.emit(b"\x8D\xBB\x00\x0A\x00\x00")
a.emit(b"\x6A\x04\x59\xF3\xA5")
a.lea_r_ebp(6, OFF["saved664"])
a.emit(b"\x8D\xBB\x64\x06\x00\x00")
a.emit(b"\x6A\x05\x59\xF3\xA5")
a.label("check_restore_time")
a.cmp_ebp_imm(OFF["cfgPersistentTime"], 0)
a.je("restore_done")
a.cmp_ebp_imm(OFF["savedTimeValid"], 0)
a.je("restore_done")
a.mov_ebp_imm(OFF["pendingRestoreTime"], 1)
a.mov_r_ebp(1, OFF["savedTimeSec"])         # mov ecx, [ebp + savedTimeSec] (ecx saved/restored)
a.emit(b"\x89\x8B\x58\x07\x00\x00")         # mov [ebx + 0x758], ecx
a.label("restore_done")
a.emit(b"\x5F\x5E\x5D\x59")
a.emit(b"\xC3")

# ==============================================================================
# 4. WMOD_TimeScaleHook (called from raw 0x133C701; EBX = CEnvironmentManager*)
#    Original 8B instruction: movss xmm5, [ebx + 0x758]
#    Output: XMM4 = dayCycleScale; preserves ALL GPRs and XMM0..3,6,7!
# ==============================================================================
a.label("WMOD_TimeScaleHook")
a.emit(b"\x50\x55")                      # push eax; push ebp
a.get_wmod_base_into_ebp()

a.cmp_ebp_imm(OFF["firstPollDone"], 0)
a.je("time_done")
a.emit(b"\x83\xBB\x60\x06\x00\x00\x00")  # cmp dword [ebx + 0x660], 0 (overrideBlend)
a.jne("time_done")

# 4a. Check one-shot TimeCommandId (Jump Time of Day)
a.mov_r_ebp(0, OFF["cfgTimeCmdId"])
a.emit(b"\x85\xC0")
a.je("time_check_freeze")
a.cmp_r_ebp(0, OFF["lastTimeCmdId"])
a.je("time_check_freeze")
a.mov_ebp_r(OFF["lastTimeCmdId"], 0)
a.mov_r_ebp(0, OFF["cfgTargetTimeMin"])
a.emit(b"\xF3\x0F\x2A\xE8")              # cvtsi2ss xmm5, eax
a.emit(b"\xF3\x0F\x59\xAD"); a.i32(OFF["fSixty"])
a.emit(b"\xF3\x0F\x11\xAB\x58\x07\x00\x00")
a.emit(b"\xF3\x0F\x10\xA5"); a.i32(OFF["fTiny"])
a.jmp("time_done")

# 4b. Freeze Time of Day?
a.label("time_check_freeze")
a.cmp_ebp_imm(OFF["cfgFreezeTime"], 0)
a.je("time_check_pc_sync")
a.emit(b"\x0F\x57\xE4")                  # xorps xmm4, xmm4 (0.0f)
a.jmp("time_done")

# 4c. Sync with PC Local Clock (Real-World Time, smooth 1:1 with >3s drift resync!)
a.label("time_check_pc_sync")
a.cmp_ebp_imm(OFF["cfgSyncPcClock"], 0)
a.je("time_check_cycle")
a.cmp_ebp_imm(OFF["pcTimeValid"], 0)
a.je("time_check_cycle")
a.emit(b"\xF3\x0F\x10\xAB\x58\x07\x00\x00") # xmm5 = currentGameSec
a.emit(b"\xF3\x0F\x5C\xAD"); a.i32(OFF["pcTimeSec"]) # subss xmm5, [ebp + pcTimeSec]
a.emit(b"\x0F\x2F\xAD"); a.i32(OFF["fThree"])        # comiss xmm5, 3.0f
a.ja("time_pc_snap")
a.emit(b"\x0F\x2F\xAD"); a.i32(OFF["fNegThree"])     # comiss xmm5, -3.0f
a.jae("time_pc_smooth")
a.label("time_pc_snap")
a.mov_r_ebp(0, OFF["pcTimeSec"])
a.emit(b"\x89\x83\x58\x07\x00\x00")      # [ebx + 0x758] = pcTimeSec
a.label("time_pc_smooth")
a.emit(b"\xF3\x0F\x10\xA5"); a.i32(OFF["fOne"])      # movss xmm4, 1.0f (exact 1:1!)
a.jmp("time_done")

# 4d. Custom Day / Night Duration (720.0 / minutes)
a.label("time_check_cycle")
a.cmp_ebp_imm(OFF["cfgDayCycleOn"], 0)
a.je("time_done")
a.emit(b"\xF3\x0F\x10\xAB\x58\x07\x00\x00")
a.emit(b"\x0F\x2F\xAD"); a.i32(OFF["fDawnSec"])
a.jb("time_is_night")
a.emit(b"\x0F\x2F\xAD"); a.i32(OFF["fDuskSec"])
a.jae("time_is_night")
a.mov_r_ebp(0, OFF["cfgDayDur"])
a.jmp("time_calc_scale")
a.label("time_is_night")
a.mov_r_ebp(0, OFF["cfgNightDur"])
a.label("time_calc_scale")
a.emit(b"\xF3\x0F\x2A\xE8")
a.emit(b"\xF3\x0F\x10\xA5"); a.i32(OFF["fSevenTwenty"])
a.emit(b"\xF3\x0F\x5E\xE5")

a.label("time_done")
a.emit(b"\x5D\x58")
a.emit(b"\xF3\x0F\x10\xAB\x58\x07\x00\x00")
a.emit(b"\xC3")

code = a.resolve()
print(f"Assembled .wmod code size: {len(code)} bytes (limit 0x1000 = 4096 bytes)")
assert len(code) <= 0x1000, f"Code overflow: {len(code)} > 0x1000!"
print(f"  WMOD_UpdateHook    = +0x{a.labels['WMOD_UpdateHook']:03X} (RVA 0x{WMOD_RVA+a.labels['WMOD_UpdateHook']:08X})")
print(f"  WMOD_ResetHook     = +0x{a.labels['WMOD_ResetHook']:03X} (RVA 0x{WMOD_RVA+a.labels['WMOD_ResetHook']:08X})")
print(f"  WMOD_CtorHook      = +0x{a.labels['WMOD_CtorHook']:03X} (RVA 0x{WMOD_RVA+a.labels['WMOD_CtorHook']:08X})")
print(f"  WMOD_TimeScaleHook = +0x{a.labels['WMOD_TimeScaleHook']:03X} (RVA 0x{WMOD_RVA+a.labels['WMOD_TimeScaleHook']:08X})")

wmod = bytearray(WMOD_SZ)
wmod[0:len(code)] = code
for name, bs in DATA_STRINGS:
    wmod[OFF[name]:OFF[name]+len(bs)] = bs
for name, fv in FLOATS:
    struct.pack_into("<f", wmod, OFF[name], fv)

struct.pack_into("<i", wmod, OFF["cfgEnabled"],       0)
struct.pack_into("<i", wmod, OFF["cfgClearMin"],      60)
struct.pack_into("<i", wmod, OFF["cfgClearMax"],      8580)
struct.pack_into("<i", wmod, OFF["cfgStormMin"],      120)
struct.pack_into("<i", wmod, OFF["cfgStormMax"],      600)
struct.pack_into("<i", wmod, OFF["cfgTransition"],    300)
struct.pack_into("<i", wmod, OFF["cfgPersistent"],    1)
struct.pack_into("<i", wmod, OFF["cfgVariedWeather"], 1)
struct.pack_into("<i", wmod, OFF["cfgStartupRoll"],   1)
struct.pack_into("<i", wmod, OFF["cfgStartupChance"], 25)
struct.pack_into("<i", wmod, OFF["cfgForceMode"],     0)
struct.pack_into("<i", wmod, OFF["cfgCustomInt"],     75)
struct.pack_into("<i", wmod, OFF["cfgInstantTrans"],  3)
struct.pack_into("<i", wmod, OFF["cfgDayCycleOn"],    0)
struct.pack_into("<i", wmod, OFF["cfgDayDur"],        24)
struct.pack_into("<i", wmod, OFF["cfgNightDur"],      24)
struct.pack_into("<i", wmod, OFF["cfgFreezeTime"],    0)
struct.pack_into("<i", wmod, OFF["cfgAllowIdleTime"], 0)
struct.pack_into("<i", wmod, OFF["cfgSyncPcClock"],    0)
struct.pack_into("<i", wmod, OFF["cfgPersistentTime"], 0)
struct.pack_into("<i", wmod, OFF["cfgTargetTimeMin"],  720)

with open(BASE_DLL, "rb") as f:
    dll = bytearray(f.read()[:WMOD_RAW])

assert dll[RAW_UPDATE:RAW_UPDATE+8]       == bytes.fromhex("F30F1087040A0000"), "Unexpected UpdateWeather bytes!"
assert dll[RAW_RESET:RAW_RESET+8]         == bytes.fromhex("F30F11BB040A0000"), "Unexpected Reset bytes!"
assert dll[RAW_CTOR:RAW_CTOR+8]           == bytes.fromhex("F30F11930C0A0000"), "Unexpected Ctor bytes!"
assert dll[RAW_TIMESCALE:RAW_TIMESCALE+8] == bytes.fromhex("F30F10AB58070000"), "Unexpected TimeScale bytes!"
assert dll[RAW_LIGHT_RNG:RAW_LIGHT_RNG+5] == bytes.fromhex("E8EBB34500"),       "Unexpected Lightning RNG bytes!"
assert dll[RAW_RADIO_START:RAW_RADIO_START+22] == bytes.fromhex("741450C680A01B000000C6809800000001E86CEF3E00"), "Unexpected StartRadioMusic bytes!"
assert dll[RAW_RADIO_STOP:RAW_RADIO_STOP+22]   == bytes.fromhex("741450C680A01B000003C6809800000000E8ECEE3E00"), "Unexpected StopRadioMusic bytes!"

def patch_call(raw_site, target_rva):
    site_rva = raw_site + 0xC00
    rel = target_rva - (site_rva + 5)
    dll[raw_site:raw_site+8] = b"\xE8" + struct.pack("<i", rel) + b"\x90\x90\x90"

patch_call(RAW_UPDATE,    WMOD_RVA + a.labels["WMOD_UpdateHook"])
patch_call(RAW_RESET,     WMOD_RVA + a.labels["WMOD_ResetHook"])
patch_call(RAW_CTOR,      WMOD_RVA + a.labels["WMOD_CtorHook"])
patch_call(RAW_TIMESCALE, WMOD_RVA + a.labels["WMOD_TimeScaleHook"])
# Patch 15-bit lightning RNG call (0x01335430) -> 30-bit RNG (0x01BE01D0)
light_rel = RVA_RNG30 - ((RAW_LIGHT_RNG + 0xC00) + 5)
dll[RAW_LIGHT_RNG:RAW_LIGHT_RNG+5] = b"\xE8" + struct.pack("<i", light_rel)
# Patch StartRadioMusic / StopRadioMusic to stop evicting SoundRegions (preserves rain & wind with car radio on)
dll[RAW_RADIO_START] = 0xEB
dll[RAW_RADIO_STOP]  = 0xEB

pe = struct.unpack_from("<I", dll, 0x3C)[0]
opt = pe + 24
nsec = struct.unpack_from("<H", dll, pe + 6)[0]
optsz = struct.unpack_from("<H", dll, pe + 20)[0]
assert nsec == 5
struct.pack_into("<H", dll, pe + 6, 6)
struct.pack_into("<I", dll, opt + 56, WMOD_RVA + WMOD_SZ)
struct.pack_into("<II", dll, opt + 128, 0, 0)
struct.pack_into("<I", dll, opt + 64, 0)

sec_hdr_off = opt + optsz + 5 * 40
assert dll[sec_hdr_off:sec_hdr_off+40] == b"\x00" * 40
sec_hdr = struct.pack(
    "<8sIIIIIIHHI",
    b".wmod\x00\x00\x00",
    WMOD_SZ, WMOD_RVA, WMOD_SZ, WMOD_RAW,
    0, 0, 0, 0,
    0xE0000060
)
dll[sec_hdr_off:sec_hdr_off+40] = sec_hdr
dll.extend(wmod)

csum = 0
for i in range(0, len(dll), 2):
    w = dll[i] | ((dll[i+1] << 8) if i + 1 < len(dll) else 0)
    csum += w
    csum = (csum & 0xFFFF) + (csum >> 16)
csum = ((csum & 0xFFFF) + (csum >> 16)) + len(dll)
struct.pack_into("<I", dll, opt + 64, csum & 0xFFFFFFFF)

with open(OUT_DLL, "wb") as f:
    f.write(dll)
print(f"Wrote patched DLL: {OUT_DLL} ({len(dll):,} bytes, CheckSum=0x{csum & 0xFFFFFFFF:08X})")
