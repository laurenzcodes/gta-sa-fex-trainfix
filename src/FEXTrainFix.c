/*
 * FEXTrainFix.asi - GTA San Andreas 1.0 US
 *
 * Fixes hangs when the game runs under an x87 emulator that does not honor the
 * FPU precision-control setting, such as FEX-Emu with X87ReducedPrecision
 * enabled (the Proton ARM64 default):
 *   1. an infinite loop in the train track-segment search (black screen at the
 *      end of the intro cutscene), described below;
 *   2. the script audio bank lookup loading the wrong sound bank (barber shop
 *      haircut never finishes), see patch_audio().
 *
 * The game runs with the x87 FPU in single precision (set by Direct3D 9), so on
 * real hardware every segment boundary (node_distance * 1/3) is rounded to float.
 * Without that rounding, the same boundary is compared once as a double and once
 * as a float, and the train's front position can fall into the gap between them;
 * the search then wraps around the track forever.
 *
 * This plugin redirects the 17 boundary multiplications in the train code
 * (0x6F5000-0x6FA000) to a helper that rounds the result to float, which is
 * exactly what real hardware does. On a real PC nothing changes.
 *
 * It only patches if all 17 sites contain the original bytes; otherwise it does
 * nothing. Build: see build.sh (clang + lld, no SDK needed).
 */
typedef unsigned long DWORD; typedef int BOOL; typedef void *HANDLE; typedef unsigned char BYTE;
#define WINAPI __attribute__((stdcall))

static BOOL (WINAPI *pVirtualProtect)(void *, DWORD, DWORD, DWORD *);
static HANDLE (WINAPI *pGetCurrentProcess)(void);
static BOOL (WINAPI *pFlushInstructionCache)(HANDLE, const void *, DWORD);

static const DWORD sites[17] = {
    0x6F54BD, 0x6F5A19, 0x6F5A37, 0x6F6F9D, 0x6F6FA7, 0x6F7540, 0x6F75E0, 0x6F900E, 0x6F902E,
    0x6F9088, 0x6F9092, 0x6F918C, 0x6F91F7, 0x6F922F, 0x6F927E, 0x6F9288, 0x6F95F7,
};
/* fmul dword ptr [0x859040]   (0x859040 holds 0.33333334f) */
static const BYTE orig[6] = { 0xD8, 0x0D, 0x40, 0x90, 0x85, 0x00 };

/* Replacement for the fmul: multiply, then round ST(0) to float through memory.
 * Preserves EFLAGS and all integer registers (the call sites rely on that). */
__attribute__((naked)) static void MulThirdRoundToFloat(void) {
    __asm__ volatile(
        "fmuls 0x859040\n\t"
        "leal -4(%esp), %esp\n\t"
        "fstps (%esp)\n\t"
        "flds (%esp)\n\t"
        "leal 4(%esp), %esp\n\t"
        "ret\n\t");
}

static int streq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }

/* Find kernel32 through the PEB and resolve a few exports, so no import library is needed. */
static int resolve(void) {
    BYTE *peb; __asm__ volatile("movl %%fs:0x30, %0" : "=r"(peb));
    BYTE *ldr = *(BYTE **)(peb + 0x0C);
    BYTE *head = ldr + 0x14, *e = *(BYTE **)head, *k32 = 0;
    for (; e != head; e = *(BYTE **)e) {
        unsigned short *nm = *(unsigned short **)(e + 0x28); /* BaseDllName.Buffer */
        char n[16]; int i = 0;
        for (; i < 15 && nm && nm[i]; i++) { char c = (char)nm[i]; if (c >= 'A' && c <= 'Z') c += 32; n[i] = c; }
        n[i] = 0;
        if (streq(n, "kernel32.dll")) { k32 = *(BYTE **)(e + 0x10); break; }
    }
    if (!k32) return 0;
    BYTE *ex = k32 + *(DWORD *)(k32 + *(DWORD *)(k32 + 0x3C) + 0x78);
    DWORD *fn = (DWORD *)(k32 + *(DWORD *)(ex + 0x1C)), *nms = (DWORD *)(k32 + *(DWORD *)(ex + 0x20));
    unsigned short *ord = (unsigned short *)(k32 + *(DWORD *)(ex + 0x24));
    for (DWORD i = 0; i < *(DWORD *)(ex + 0x18); i++) {
        const char *s = (const char *)k32 + nms[i]; void *f = k32 + fn[ord[i]];
        if (streq(s, "VirtualProtect")) *(void **)&pVirtualProtect = f;
        else if (streq(s, "GetCurrentProcess")) *(void **)&pGetCurrentProcess = f;
        else if (streq(s, "FlushInstructionCache")) *(void **)&pFlushInstructionCache = f;
    }
    return pVirtualProtect && pGetCurrentProcess && pFlushInstructionCache;
}

/*
 * Fix 2: script audio bank lookup (CAEAudioUtility::GetBankAndSoundFromScriptSlotAudioEvent).
 * The game computes bank = floor((id - 2000) * 0.005f) + 147. With the FPU in single
 * precision the product rounds to an exact integer; without that rounding, e.g. id 4400
 * gives floor(11.99999973) = 11 and the wrong bank is loaded (barber shop hang: a looping
 * sound from the neighbouring bank never finishes). Replace the float math with the
 * integer division it stands for: eax = (id - 2000) / 200 (id >= 2000 here, so it equals floor).
 */
#define AUDIO_SITE 0x4D9D41
static const BYTE audio_orig[29] = {
    0xDB, 0x44, 0x24, 0x08, 0x83, 0xEC, 0x08, 0xD8, 0x0D, 0x4C, 0x8B, 0x85, 0x00, 0xDD, 0x1C,
    0x24, 0xE8, 0x9A, 0x7C, 0x34, 0x00, 0x83, 0xC4, 0x08, 0xE8, 0xE2, 0x7D, 0x34, 0x00,
};
static const BYTE audio_new[8] = { 0x99, 0xB9, 0xC8, 0x00, 0x00, 0x00, 0xF7, 0xF9 }; /* cdq; mov ecx,200; idiv ecx */

static void patch_audio(void) {
    BYTE *p = (BYTE *)AUDIO_SITE; DWORD old;
    for (int b = 0; b < 29; b++)
        if (p[b] != audio_orig[b]) return;
    pVirtualProtect(p, 29, 0x40, &old);
    for (int b = 0; b < 29; b++) p[b] = b < 8 ? audio_new[b] : 0x90;
    pVirtualProtect(p, 29, old, &old);
    pFlushInstructionCache(pGetCurrentProcess(), p, 29);
}

static void apply(void) {
    patch_audio();
    for (int i = 0; i < 17; i++)
        for (int b = 0; b < 6; b++)
            if (((BYTE *)sites[i])[b] != orig[b]) return; /* not 1.0 US, or already patched: do nothing */
    for (int i = 0; i < 17; i++) {
        BYTE *p = (BYTE *)sites[i]; DWORD old;
        pVirtualProtect(p, 6, 0x40 /* PAGE_EXECUTE_READWRITE */, &old);
        DWORD rel = (DWORD)MulThirdRoundToFloat - (DWORD)(p + 5);
        p[0] = 0xE8; p[1] = (BYTE)rel; p[2] = (BYTE)(rel >> 8); p[3] = (BYTE)(rel >> 16); p[4] = (BYTE)(rel >> 24);
        p[5] = 0x90;
        pVirtualProtect(p, 6, old, &old);
        pFlushInstructionCache(pGetCurrentProcess(), p, 6);
    }
}

BOOL WINAPI DllMain(HANDLE inst, DWORD reason, void *reserved) {
    (void)inst; (void)reserved;
    if (reason == 1 /* DLL_PROCESS_ATTACH */ && resolve()) apply();
    return 1;
}
