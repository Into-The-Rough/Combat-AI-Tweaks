#include "EvpCombatFix.hpp"

#include "Config.hpp"
#include "Patching.hpp"

namespace CombatAITweaks::EvpCombatFix {

static bool g_FixEvpCombatInterrupt = true;
static float g_ResetRepeatWindow = 2.0f;

void ReadSettings()
{
    g_FixEvpCombatInterrupt = GetIniBool("CombatState", "bFixEvpCombatInterrupt", true);
    g_ResetRepeatWindow = GetIniFloat("CombatState", "fEvpResetRepeatWindow", 2.0f);
}

typedef int (__thiscall *ResetAI_t)(void*, char, char);
static ResetAI_t ResetAI_Original = (ResetAI_t)0x8A6CE0;

struct ResetStamp
{
    UInt32 refID;
    float time;
};
static ResetStamp g_stamps[64];
static UInt32 g_stampCount = 0;

void ClearState()
{
    g_stampCount = 0;
}

//evp (cmd 0x5C95A0, resetData 0) and resetai (cmd 0x5C9530, resetData 1) both
//buffer through actor+0x145/0x146 and apply here from actor::process
//0x8A6CE0 calls actor::stopcombat (vtbl+0x434) on any in-combat actor BEFORE it
//branches on resetData, so both values stop combat, the follow package then
//holsters and combat re-acquires and redraws, which is the loop a script evping
//a companion every tick produces
//rate limit per actor rather than skipping outright, quest scripts use evp as
//"break off on cue" and dropping it strands escort npcs mid-scene
//returning without calling leaves +0x145 set so actor::process retries next
//frame and the request always lands within the window
int __fastcall Hook_DeferredResetAI(void* actor, void*, char immediate, char resetData)
{
    if (g_FixEvpCombatInterrupt && *((UInt8*)actor + 0x104)) //actor::incombat
    {
        UInt32 refID = *(UInt32*)((UInt8*)actor + 0xC); //tesform::refid
        float now = *(float*)0x11F1BF0; //ai clock in seconds, AITimeStamp base
        ResetStamp* slot = nullptr;
        ResetStamp* oldest = g_stamps;
        for (UInt32 i = 0; i < g_stampCount; i++)
        {
            ResetStamp& e = g_stamps[i];
            if (e.refID == refID)
            {
                float dt = now - e.time;
                if (dt >= 0.0f && dt < g_ResetRepeatWindow)
                    return 0;
                slot = &e;
                break;
            }
            if (e.time < oldest->time)
                oldest = &e;
            if (!slot && (now - e.time >= g_ResetRepeatWindow || now < e.time))
                slot = &e;
        }
        if (!slot)
            slot = (g_stampCount < 64) ? &g_stamps[g_stampCount++] : oldest;
        slot->refID = refID;
        slot->time = now;
    }
    return ResetAI_Original(actor, immediate, resetData);
}

void InitHooks()
{
    InstallCallHook(0x886696, (UInt32)Hook_DeferredResetAI, (UInt32*)&ResetAI_Original, "Combat AI reset rate limit");
}

}
