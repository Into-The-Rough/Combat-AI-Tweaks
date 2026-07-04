#include "Patching.hpp"

#include <stdio.h>
#include <string.h>

namespace CombatAITweaks {

static UInt32 g_FailedPatches[24];
static int g_FailedPatchCount;

static void RecordPatchFailure(UInt32 addr)
{
    for (int i = 0; i < g_FailedPatchCount; i++)
        if (g_FailedPatches[i] == addr) return;
    if (g_FailedPatchCount < 24)
        g_FailedPatches[g_FailedPatchCount++] = addr;
}

void SafeWrite8(UInt32 addr, UInt8 data)
{
    DWORD oldProtect;
    VirtualProtect((void*)addr, 1, PAGE_EXECUTE_READWRITE, &oldProtect);
    *(UInt8*)addr = data;
    VirtualProtect((void*)addr, 1, oldProtect, &oldProtect);
}

void SafeWrite32(UInt32 addr, UInt32 data)
{
    DWORD oldProtect;
    VirtualProtect((void*)addr, 4, PAGE_EXECUTE_READWRITE, &oldProtect);
    *(UInt32*)addr = data;
    VirtualProtect((void*)addr, 4, oldProtect, &oldProtect);
}

void WriteRelJump(UInt32 jumpSrc, UInt32 jumpTgt)
{
    DWORD oldProtect;
    VirtualProtect((void*)jumpSrc, 5, PAGE_EXECUTE_READWRITE, &oldProtect);
    *(UInt8*)jumpSrc = 0xE9;
    *(UInt32*)(jumpSrc + 1) = jumpTgt - jumpSrc - 5;
    VirtualProtect((void*)jumpSrc, 5, oldProtect, &oldProtect);
}

void WriteRelCall(UInt32 callSrc, UInt32 callTgt)
{
    DWORD oldProtect;
    VirtualProtect((void*)callSrc, 5, PAGE_EXECUTE_READWRITE, &oldProtect);
    *(UInt8*)callSrc = 0xE8;
    *(UInt32*)(callSrc + 1) = callTgt - callSrc - 5;
    VirtualProtect((void*)callSrc, 5, oldProtect, &oldProtect);
}

UInt32 ReadRelCallTarget(UInt32 callSrc)
{
    return callSrc + 5 + *(SInt32*)(callSrc + 1);
}

void InstallCallHook(UInt32 callSrc, UInt32 hook, UInt32* original)
{
    if (*(UInt8*)callSrc != 0xE8)
    {
        RecordPatchFailure(callSrc);
        return;
    }
    if (original)
        *original = ReadRelCallTarget(callSrc);
    WriteRelCall(callSrc, hook);
}

void PatchNopRange(UInt32 begin, UInt32 end)
{
    for (UInt32 addr = begin; addr < end; addr++)
        SafeWrite8(addr, 0x90);
}

bool ExpectBytes(UInt32 addr, const void* expected, UInt32 len)
{
    if (memcmp((const void*)addr, expected, len) == 0)
        return true;
    RecordPatchFailure(addr);
    return false;
}

bool WriteRelJumpChecked(UInt32 src, UInt32 hook, const void* expected, UInt32 len)
{
    if (!ExpectBytes(src, expected, len))
        return false;
    WriteRelJump(src, hook);
    if (len > 5)
        PatchNopRange(src + 5, src + len);
    return true;
}

void ReportPatchFailures()
{
    if (!g_FailedPatchCount) return;

    char msg[768];
    int n = sprintf_s(msg,
        "Some hooks were not installed because the game code at these addresses\n"
        "has already been modified, most likely by another mod. The affected\n"
        "features are disabled for this session, everything else works normally:\n\n");
    for (int i = 0; i < g_FailedPatchCount && n > 0; i++)
        n += sprintf_s(msg + n, sizeof(msg) - n, "  0x%08X\n", g_FailedPatches[i]);
    MessageBoxA(nullptr, msg, "Combat AI Tweaks", MB_OK | MB_ICONWARNING);
}

}
