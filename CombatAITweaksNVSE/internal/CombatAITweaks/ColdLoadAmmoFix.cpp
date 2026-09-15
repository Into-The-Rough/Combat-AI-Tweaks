#include "ColdLoadAmmoFix.hpp"

#include "Config.hpp"
#include "Patching.hpp"

namespace CombatAITweaks::ColdLoadAmmoFix {

typedef bool (__thiscall *StartAttack_t)(void*, UInt32);
typedef void* (__thiscall *GetEquippedAmmo_t)(void*, void*);
typedef bool (__thiscall *ActorReload_t)(void*, void*, UInt32, bool);
typedef bool (__thiscall *HasWeaponMod_t)(void*, UInt32);

static StartAttack_t StartAttack_Original_AttackRanged = (StartAttack_t)0x8935F0;
static bool g_FixColdLoadCurrentAmmo = true;
static float g_ColdLoadCurrentAmmoFixDelay = 0.5f;
static float g_ColdLoadCurrentAmmoFixWindow = 10.0f;
static DWORD g_ColdLoadAmmoFixLoadTime = 0;

void ReadSettings()
{
    g_FixColdLoadCurrentAmmo = GetIniBool("Ranged", "bFixColdLoadCurrentAmmo", true);
    g_ColdLoadCurrentAmmoFixDelay = GetIniFloat("Ranged", "fColdLoadCurrentAmmoFixDelay", 0.5f);
    if (g_ColdLoadCurrentAmmoFixDelay < 0.0f) g_ColdLoadCurrentAmmoFixDelay = 0.0f;
    if (g_ColdLoadCurrentAmmoFixDelay > 5.0f) g_ColdLoadCurrentAmmoFixDelay = 5.0f;
    g_ColdLoadCurrentAmmoFixWindow = GetIniFloat("Ranged", "fColdLoadCurrentAmmoFixWindow", 10.0f);
    if (g_ColdLoadCurrentAmmoFixWindow < 0.0f) g_ColdLoadCurrentAmmoFixWindow = 0.0f;
}

void ResetTimer()
{
    g_ColdLoadAmmoFixLoadTime = GetTickCount();
}

//the broken ammo state this repairs is baked into the save, so the repair only
//needs to be live for the first few seconds of a session, leaving it armed turns
//every ordinary dry fire into a forced reload inside the combat procedure update
bool WithinRepairWindow()
{
    if (!g_FixColdLoadCurrentAmmo) return false;
    if (!g_ColdLoadAmmoFixLoadTime) return false;

    DWORD elapsed = GetTickCount() - g_ColdLoadAmmoFixLoadTime;
    if (elapsed < (DWORD)(g_ColdLoadCurrentAmmoFixDelay * 1000.0f)) return false;
    if (g_ColdLoadCurrentAmmoFixWindow <= 0.0f) return true; //0 = never expires
    return elapsed < (DWORD)(g_ColdLoadCurrentAmmoFixWindow * 1000.0f);
}

void* GetProcess(void* actor)
{
    return actor ? *(void**)((UInt8*)actor + 0x68) : nullptr;
}

void* GetEntryForm(void* entry)
{
    return entry ? *(void**)((UInt8*)entry + 8) : nullptr;
}

void* GetProcessWeaponInfo(void* process)
{
    if (!process) return nullptr;
    auto fn = (void* (__thiscall*)(void*))(*(UInt32**)process)[0x52]; //baseprocess::getweaponinfo
    return fn(process);
}

void* GetProcessAmmoInfo(void* process)
{
    if (!process) return nullptr;
    auto fn = (void* (__thiscall*)(void*))(*(UInt32**)process)[0x53]; //baseprocess::getammoinfo
    return fn(process);
}

bool __fastcall Hook_StartAttack_AttackRanged(void* actor, void*, UInt32 attackAnim)
{
    void* process = GetProcess(actor);
    void* weaponEntry = GetProcessWeaponInfo(process);
    void* weapon = GetEntryForm(weaponEntry);
    void* ammoEntry = GetProcessAmmoInfo(process);
    void* equippedAmmo = weapon ? ((GetEquippedAmmo_t)0x525980)(weapon, actor) : nullptr;

    if (actor && weapon && equippedAmmo)
    {
        UInt32 ammoCount = ammoEntry ? *(UInt32*)((UInt8*)ammoEntry + 4) : 0;
        if ((!ammoEntry || !ammoCount) && WithinRepairWindow())
        {
            bool hasExtendedClip = weaponEntry && ((HasWeaponMod_t)0x4BDA70)(weaponEntry, 2);
            ((ActorReload_t)0x8A8420)(actor, weapon, 0, hasExtendedClip);
        }
    }
    return StartAttack_Original_AttackRanged(actor, attackAnim);
}

void InitHooks()
{
    InstallCallHook(0x9D19B2, (UInt32)Hook_StartAttack_AttackRanged, (UInt32*)&StartAttack_Original_AttackRanged, "Cold load ammo repair");
}

}
