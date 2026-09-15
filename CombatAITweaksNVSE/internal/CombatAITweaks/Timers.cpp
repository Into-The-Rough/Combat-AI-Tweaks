#include "Timers.hpp"

#include "Config.hpp"
#include "Patching.hpp"

namespace CombatAITweaks::Timers {

static float g_InitialPlanTimer = 0.1f;        //vanilla 0.1
static float g_PlanChangeTimer = 0.5f;         //vanilla 1.0
static float g_SuppressiveFireTimer = 1.0f;    //vanilla 2.0
static float g_TargetUnreachableTimer = 1.0f;  //vanilla 2.0

void ReadSettings()
{
    g_InitialPlanTimer = GetIniFloat("Timers", "fInitialPlanTimer", 0.1f);
    g_PlanChangeTimer = GetIniFloat("Timers", "fPlanChangeTimer", 0.5f);
    g_SuppressiveFireTimer = GetIniFloat("Timers", "fSuppressiveFireTimer", 1.0f);
    g_TargetUnreachableTimer = GetIniFloat("Timers", "fTargetUnreachableTimer", 1.0f);
}

//vanilla loads 1.0 via fld1, no operand to redirect so the two instructions
//get replaced, the timer reset call at 0x97E037 stays untouched for
//johnnyguitar 5.28+ which detours it for fCombatPlanChangeTimer and wins
__declspec(naked) void Hook_Update_PlanChangeTimer()
{
    __asm
    {
        fld     g_PlanChangeTimer
        fstp    dword ptr [esp]
        mov     eax, 0x97E02B
        jmp     eax
    }
}

void InitHooks()
{
    //displacement patches, johnnyguitar 5.28+ redirects the suppressive fire
    //operands the same way and loads after us, so its settings win cleanly
    if (ExpectBytes(0x97D53C, "\xD9\x05", 2, "Initial plan timer"))
        SafeWrite32(0x97D53C + 2, (UInt32)&g_InitialPlanTimer);     //fld m32 0.1 in combatcontroller ctor
    if (ExpectBytes(0x9D1019, "\xD9\x05", 2, "Suppressive fire timer"))
        SafeWrite32(0x9D1019 + 2, (UInt32)&g_SuppressiveFireTimer); //fld m32 2.0 in attackranged case 2
    if (ExpectBytes(0x9D1068, "\xD9\x05", 2, "Suppressive fire timer"))
        SafeWrite32(0x9D1068 + 2, (UInt32)&g_SuppressiveFireTimer); //fld m32 2.0 in attackranged case 3
    if (ExpectBytes(0x9CC2EB, "\xD9\x05", 2, "Target unreachable timer"))
        SafeWrite32(0x9CC2EB + 2, (UInt32)&g_TargetUnreachableTimer); //fld m32 2.0 in attackmelee unreachable

    WriteRelJumpChecked(0x97E026, (UInt32)Hook_Update_PlanChangeTimer, "\xD9\xE8\xD9\x1C\x24", 5, "Plan change timer");
}

}
