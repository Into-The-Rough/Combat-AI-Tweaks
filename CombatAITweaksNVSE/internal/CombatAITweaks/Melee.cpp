#include "Melee.hpp"

#include "Config.hpp"
#include "Patching.hpp"

#include <stdlib.h>

namespace CombatAITweaks::Melee {

static float g_LungeMultMin = 1.25f; //vanilla 1.25
static float g_LungeMultMax = 1.75f; //vanilla 1.25
static double g_EngagementDistMult = 2.25;

void ReadSettings()
{
    g_LungeMultMin = GetIniFloat("Melee", "fLungeMultMin", 1.25f);
    g_LungeMultMax = GetIniFloat("Melee", "fLungeMultMax", 1.75f);
    g_EngagementDistMult = GetIniFloat("Melee", "fEngagementDistanceMult", 2.25f);
}

float GetRandomLungeMultiplier()
{
    float range = g_LungeMultMax - g_LungeMultMin;
    float random = (float)rand() / (float)RAND_MAX;
    return g_LungeMultMin + (random * range);
}

//main thread only
static float s_lungeMultiplier;

__declspec(naked) void Hook_LungeMultiplier()
{
    __asm
    {
        pushad
        call    GetRandomLungeMultiplier
        fstp    s_lungeMultiplier
        popad

        fld     dword ptr [ebp + 0x08]
        fld     dword ptr [ebp + 0x0C]
        fmul    s_lungeMultiplier
        fcompp
        fnstsw  ax
        test    ah, 5
        jp      noLunge

        mov     dword ptr [ebp - 0x84], 1
        mov     eax, 0x9CEC7A
        jmp     eax

    noLunge:
        mov     eax, 0x9CEC7C
        jmp     eax
    }
}

void InitHooks()
{
    WriteRelJumpChecked(0x9CEC5B, (UInt32)Hook_LungeMultiplier,
        "\xD9\x45\x08\xD9\x45\x0C\xDC\x0D\x98\x17\x02\x01\xDE\xD9\xDF\xE0\xF6\xC4\x05\x7A\x0C\xC7\x85\x7C\xFF\xFF\xFF\x01\x00\x00\x00", 31, "Melee lunge distance");

    //opcode-only checks so another mod redirecting the same operand is a clean last-write-wins
    if (ExpectBytes(0x9CC41E, "\xDC\x0D", 2, "Melee engagement distance"))
        SafeWrite32(0x9CC41E + 2, (UInt32)&g_EngagementDistMult); //fmul m64 2.25 in attackmelee::update
    if (ExpectBytes(0x98CDFD, "\xDC\x35", 2, "Melee engagement distance"))
        SafeWrite32(0x98CDFD + 2, (UInt32)&g_EngagementDistMult); //fdiv m64 2.25 in combatgroup::98cd50
}

}
