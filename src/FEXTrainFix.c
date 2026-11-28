/*
 * FEXTrainFix.asi - GTA San Andreas 1.0 US
 *
 * Fixes an infinite loop (black screen, e.g. at the end of the intro cutscene)
 * in the train track-segment search when the game runs under an x87 emulator
 * that does not honor the FPU precision-control setting, such as FEX-Emu with
 * X87ReducedPrecision enabled (the Proton ARM64 default).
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

static void apply(void) {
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
