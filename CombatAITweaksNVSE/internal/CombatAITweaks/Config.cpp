#include "Config.hpp"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

namespace CombatAITweaks {

static char g_IniPath[MAX_PATH];

void RefreshIniPath()
{
    GetModuleFileNameA(nullptr, g_IniPath, MAX_PATH);
    char* s = strrchr(g_IniPath, '\\');
    if (s) strcpy_s(s + 1, MAX_PATH - (s + 1 - g_IniPath), "Data\\config\\CombatAITweaksNVSE.ini");
}

float GetIniFloat(const char* section, const char* key, float defaultVal)
{
    char buffer[64];
    char defaultStr[64];
    sprintf_s(defaultStr, "%.6f", defaultVal);
    GetPrivateProfileStringA(section, key, defaultStr, buffer, sizeof(buffer), g_IniPath);
    return (float)atof(buffer);
}

bool GetIniBool(const char* section, const char* key, bool defaultVal)
{
    return GetPrivateProfileIntA(section, key, defaultVal ? 1 : 0, g_IniPath) != 0;
}

}
