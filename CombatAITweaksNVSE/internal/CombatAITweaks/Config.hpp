#pragma once

namespace CombatAITweaks {

void RefreshIniPath();
float GetIniFloat(const char* section, const char* key, float defaultVal);
bool GetIniBool(const char* section, const char* key, bool defaultVal);

}
