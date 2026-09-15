#include "Patching.hpp"

#include <stdio.h>
#include <string.h>

namespace CombatAITweaks {

static const char* g_FailedPatches[24];
static int g_FailedPatchCount;

void RecordPatchFailure(const char* feature)
{
    if (!feature) return;
    for (int i = 0; i < g_FailedPatchCount; i++)
        if (!strcmp(g_FailedPatches[i], feature)) return;
    if (g_FailedPatchCount < 24)
        g_FailedPatches[g_FailedPatchCount++] = feature;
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

void InstallCallHook(UInt32 callSrc, UInt32 hook, UInt32* original, const char* feature)
{
    if (*(UInt8*)callSrc != 0xE8)
    {
        RecordPatchFailure(feature);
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

bool BytesMatch(UInt32 addr, const void* expected, UInt32 len)
{
    return memcmp((const void*)addr, expected, len) == 0;
}

bool ExpectBytes(UInt32 addr, const void* expected, UInt32 len, const char* feature)
{
    if (BytesMatch(addr, expected, len))
        return true;
    RecordPatchFailure(feature);
    return false;
}

bool WriteRelJumpChecked(UInt32 src, UInt32 hook, const void* expected, UInt32 len, const char* feature)
{
    if (!ExpectBytes(src, expected, len, feature))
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
        "These features were left off because another mod has already changed the\n"
        "same game code. Everything else works normally:\n\n");
    if (n < 0) return;
    for (int i = 0; i < g_FailedPatchCount; i++)
    {
        int written = sprintf_s(msg + n, sizeof(msg) - n, "  - %s\n", g_FailedPatches[i]);
        if (written < 0) break;
        n += written;
    }
    MessageBoxA(nullptr, msg, "Combat AI Tweaks", MB_OK | MB_ICONWARNING);
}

}
