#include "CombatAITweaks.hpp"

#include "ColdLoadAmmoFix.hpp"
#include "Config.hpp"
#include "EvpCombatFix.hpp"
#include "ExplosiveMinRange.hpp"
#include "Melee.hpp"
#include "Patching.hpp"
#include "Targeting.hpp"
#include "Timers.hpp"
#include "WeaponPickup.hpp"

#include <stdlib.h>

namespace CombatAITweaks {

void ReadSettings()
{
    RefreshIniPath();
    Timers::ReadSettings();
    Melee::ReadSettings();
    WeaponPickup::ReadSettings();
    Targeting::ReadSettings();
    ExplosiveMinRange::ReadSettings();
    ColdLoadAmmoFix::ReadSettings();
    EvpCombatFix::ReadSettings();
}

void MessageHandler(NVSEMessagingInterface::Message* msg)
{
    switch (msg->type)
    {
    case NVSEMessagingInterface::kMessage_ReloadConfig:
        ReadSettings();
        break;
    case NVSEMessagingInterface::kMessage_PostLoadGame:
    case NVSEMessagingInterface::kMessage_NewGame:
        ColdLoadAmmoFix::ResetTimer();
        ExplosiveMinRange::ResetState();
        EvpCombatFix::ClearState();
        break;
    }
}

void InitHooks(const NVSEInterface* nvse)
{
    srand(GetTickCount());
    ReadSettings();

    ColdLoadAmmoFix::InitHooks();
    Timers::InitHooks();
    WeaponPickup::InitHooks();
    Targeting::InitHooks();
    Melee::InitHooks();
    ExplosiveMinRange::InitHooks();
    EvpCombatFix::InitHooks();

    FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
    ReportPatchFailures();

    auto msgIntfc = (NVSEMessagingInterface*)nvse->QueryInterface(kInterface_Messaging);
    if (msgIntfc)
    {
        msgIntfc->RegisterListener(nvse->GetPluginHandle(), "NVSE", MessageHandler);
    }
}

}
