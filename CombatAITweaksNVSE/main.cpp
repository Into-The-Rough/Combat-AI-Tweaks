#include "internal/CombatAITweaks/CombatAITweaks.hpp"

extern "C"
{
    __declspec(dllexport) bool NVSEPlugin_Query(const NVSEInterface* nvse, PluginInfo* info)
    {
        info->infoVersion = PluginInfo::kInfoVersion;
        info->name = "CombatAITweaksNVSE";
        info->version = 102; //1.0.2
        return !nvse->isEditor;
    }

    __declspec(dllexport) bool NVSEPlugin_Load(const NVSEInterface* nvse)
    {
        CombatAITweaks::InitHooks(nvse);
        return true;
    }
}
