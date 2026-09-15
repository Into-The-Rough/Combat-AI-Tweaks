#include "Targeting.hpp"

#include "Config.hpp"
#include "Patching.hpp"

namespace CombatAITweaks::Targeting {

constexpr UInt32 kActor_GetHealthPercentage = 0x893590;

static float g_FinishOffThreshold = 0.25f;
static float g_FinishOffBonus = 75.0f;

static double g_TargetLostTime = 30.0;
static float g_LOSBufferBonus = 500.0f;
static float g_UnreachableCheckDist_f = 256.0f;
static float g_CombatGroupUpdateTimer = 1.0f;
static float g_CoverAttackActionCost = 0.75f;
static double g_LOSFraction = 0.5;
static double g_MaxDistSqr_d = 4194304.0;
static float g_MaxDistSqr_f = 4194304.0f;

typedef char (__cdecl* SetCombatActionCost_t)(const char* name, float cost);

void SetCoverAttackActionCost(float cost)
{
    auto SetCombatActionCost = (SetCombatActionCost_t)0x97ABD0;
    SetCombatActionCost("COMBAT_ACTION_ATTACK_RANGED_FROM_COVER", cost);
    SetCombatActionCost("COMBAT_ACTION_ATTACK_RANGED_EXPLOSIVE_FROM_COVER", cost);
    SetCombatActionCost("COMBAT_ACTION_ATTACK_GRENADE_FROM_COVER", cost);
}

void ReadSettings()
{
    g_FinishOffThreshold = GetIniFloat("Targeting", "fFinishOffThreshold", 25.0f) / 100.0f;
    g_FinishOffBonus = GetIniFloat("Targeting", "fFinishOffBonus", 75.0f);

    *(float*)0x11A4D78 = GetIniFloat("Targeting", "fLOSBonus", 1000.0f);
    *(float*)0x11A4D74 = GetIniFloat("Targeting", "fDetectedBonus", 100.0f);
    *(float*)0x11A4D70 = GetIniFloat("Targeting", "fCurrentTargetBonus", 50.0f); //vanilla 100
    *(float*)0x11A4D6C = GetIniFloat("Targeting", "fLOSBufferTime", 2.0f);
    *(float*)0x11A4D68 = GetIniFloat("Targeting", "fSameWeaponBonus", 100.0f);
    *(float*)0x11A4D60 = GetIniFloat("Targeting", "fProximityWeight", 1000.0f);
    *(float*)0x11A4D5C = GetIniFloat("Targeting", "fUnreachablePenalty", 2000.0f);
    *(float*)0x11A4D58 = GetIniFloat("Targeting", "fNoNavmeshPenalty", 2500.0f);
    *(float*)0x11A4D54 = GetIniFloat("Targeting", "fDeadKOPenalty", 500.0f);
    *(float*)0x11A4D50 = GetIniFloat("Targeting", "fFleeingPenalty", 500.0f);

    float maxTargetDist = GetIniFloat("Targeting", "fMaxTargetDistance", 2048.0f);
    if (maxTargetDist < 1.0f) maxTargetDist = 1.0f;
    *(float*)0x11A4D64 = maxTargetDist;
    g_MaxDistSqr_f = maxTargetDist * maxTargetDist;
    g_MaxDistSqr_d = (double)maxTargetDist * (double)maxTargetDist;

    g_TargetLostTime = GetIniFloat("Targeting", "fTargetLostTime", 30.0f);
    g_LOSBufferBonus = GetIniFloat("Targeting", "fLOSBufferBonus", 500.0f);
    g_UnreachableCheckDist_f = GetIniFloat("Targeting", "fUnreachableCheckDist", 256.0f);
    g_CombatGroupUpdateTimer = GetIniFloat("Targeting", "fCombatGroupUpdateTimer", 1.0f);
    if (g_CombatGroupUpdateTimer < 0.5f) g_CombatGroupUpdateTimer = 0.5f;
    g_CoverAttackActionCost = GetIniFloat("Targeting", "fCoverAttackActionCost", 0.75f);
    if (g_CoverAttackActionCost < 0.0f) g_CoverAttackActionCost = 0.0f;
    SetCoverAttackActionCost(g_CoverAttackActionCost);
    g_LOSFraction = GetIniFloat("Ranged", "fSuppressiveFireLOSFraction", 0.5f);
}

//replaces 6 bytes at 0x9870F1
__declspec(naked) void Hook_FinishOffBonus()
{
    __asm
    {
        push    eax
        push    ecx
        push    edx
        mov     ecx, [ebp - 0x58]
        test    ecx, ecx
        jz      skipHealthCheck
        mov     eax, kActor_GetHealthPercentage
        call    eax
        fld     g_FinishOffThreshold
        fcompp
        fnstsw  ax
        test    ah, 0x41
        jnz     skipHealthCheck
        fld     dword ptr [ebp - 0x68]
        fadd    g_FinishOffBonus
        fstp    dword ptr [ebp - 0x68]
    skipHealthCheck:
        pop     edx
        pop     ecx
        pop     eax
        fld     dword ptr [ebp - 0x68]
        fld     dword ptr [ebp - 0x34]
        push    0x9870F7
        ret
    }
}

void InitHooks()
{
    WriteRelJumpChecked(0x9870F1, (UInt32)Hook_FinishOffBonus, "\xD9\x45\x98\xD9\x45\xCC", 6, "Finish off wounded targets");

    //opcode-only checks so another mod redirecting the same operand is a clean last-write-wins
    if (ExpectBytes(0x987119, "\xDC\x25", 2, "Target lost time"))
        SafeWrite32(0x987119 + 2, (UInt32)&g_TargetLostTime);         //fsub m64 30.0 in evaluecombattargets
    if (ExpectBytes(0x986F2C, "\xD8\x05", 2, "LOS buffer bonus"))
        SafeWrite32(0x986F2C + 2, (UInt32)&g_LOSBufferBonus);         //fadd m32 los buffer bonus in evaluecombattargets
    if (ExpectBytes(0x987042, "\xD9\x05", 2, "Unreachable check distance"))
        SafeWrite32(0x987042 + 2, (UInt32)&g_UnreachableCheckDist_f); //fld m32 256.0 in evaluecombattargets
    if (ExpectBytes(0x9D1674, "\xDC\x1D", 2, "Suppressive fire LOS fraction"))
        SafeWrite32(0x9D1674 + 2, (UInt32)&g_LOSFraction);            //fcomp m64 0.5 in attackranged::update
    if (ExpectBytes(0x986FEB, "\xDC\x35", 2, "Max target distance"))
        SafeWrite32(0x986FEB + 2, (UInt32)&g_MaxDistSqr_d);           //fdiv m64 4194304.0 in evaluecombattargets
    if (ExpectBytes(0x986FD4, "\xD9\x05", 2, "Max target distance"))
        SafeWrite32(0x986FD4 + 2, (UInt32)&g_MaxDistSqr_f);           //fld m32 4194304.0 in evaluecombattargets
    if (ExpectBytes(0x986187, "\xD9\x05", 2, "Combat group update timer"))
        SafeWrite32(0x986187 + 2, (UInt32)&g_CombatGroupUpdateTimer); //fld m32 2.0 in combatgroup::update
}

}
