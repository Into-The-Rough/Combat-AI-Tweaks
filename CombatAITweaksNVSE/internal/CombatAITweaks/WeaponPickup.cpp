#include "WeaponPickup.hpp"

#include "Config.hpp"
#include "Patching.hpp"

namespace CombatAITweaks::WeaponPickup {

constexpr UInt32 kAITimeStamp_GetElapsedTime = 0x435E00;
constexpr UInt32 kCombatItemSearch = 0x99F6D0;

static float g_UnderFireCooldown = 1.5f; //vanilla 0.0

typedef float (__thiscall *AITimeStamp_GetElapsedTime_t)(void*);
typedef void (__thiscall *CombatItemSearch_t)(void*);

static CombatItemSearch_t CombatItemSearch_Original = (CombatItemSearch_t)kCombatItemSearch;

void ReadSettings()
{
    g_UnderFireCooldown = GetIniFloat("WeaponPickup", "fUnderFireCooldown", 1.5f);
}

void __fastcall Hook_CombatItemSearchCall(void* combatState, void*)
{
    float elapsed = ((AITimeStamp_GetElapsedTime_t)kAITimeStamp_GetElapsedTime)((UInt8*)combatState + 0xA0);
    if (elapsed >= g_UnderFireCooldown)
        CombatItemSearch_Original(combatState);
}

void InitHooks()
{
    InstallCallHook(0x998D50, (UInt32)Hook_CombatItemSearchCall, (UInt32*)&CombatItemSearch_Original, "Weapon pickup under fire cooldown");
}

}
