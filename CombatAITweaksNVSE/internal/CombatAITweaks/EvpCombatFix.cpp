#include "EvpCombatFix.hpp"

#include "Config.hpp"
#include "Patching.hpp"

namespace CombatAITweaks::EvpCombatFix {

static bool g_FixEvpCombatInterrupt = true;

void ReadSettings()
{
    g_FixEvpCombatInterrupt = GetIniBool("CombatState", "bFixEvpCombatInterrupt", true);
}

typedef int (__thiscall *ResetAI_t)(void*, char, char);
static ResetAI_t ResetAI_Original = (ResetAI_t)0x8A6CE0;

//scripted evp/resetai queue a reset that the engine applies via this call site,
//actor::resetai stopcombats any in-combat actor which then instantly re-aggros,
//holstering and redrawing every script tick,
//skipping leaves the queued flag set so the reset applies once combat ends
int __fastcall Hook_DeferredResetAI(void* actor, void*, char immediate, char resetData)
{
    if (g_FixEvpCombatInterrupt && *((UInt8*)actor + 0x104)) //actor::incombat
    {
        return 0;
    }
    return ResetAI_Original(actor, immediate, resetData);
}

void InitHooks()
{
    InstallCallHook(0x886696, (UInt32)Hook_DeferredResetAI, (UInt32*)&ResetAI_Original);
}

}
