#pragma once

#include "Types.hpp"

namespace CombatAITweaks {

void SafeWrite8(UInt32 addr, UInt8 data);
void SafeWrite32(UInt32 addr, UInt32 data);
void WriteRelJump(UInt32 jumpSrc, UInt32 jumpTgt);
void WriteRelCall(UInt32 callSrc, UInt32 callTgt);
UInt32 ReadRelCallTarget(UInt32 callSrc);
void InstallCallHook(UInt32 callSrc, UInt32 hook, UInt32* original, const char* feature);
void PatchNopRange(UInt32 begin, UInt32 end);

//plain comparison, for grouped checks that report one failure for the whole group
bool BytesMatch(UInt32 addr, const void* expected, UInt32 len);
void RecordPatchFailure(const char* feature);

//records a patch failure on mismatch so nothing stomps another mod's detour
bool ExpectBytes(UInt32 addr, const void* expected, UInt32 len, const char* feature);
//verify the original bytes, write the jump, nop the remainder of the replaced range
bool WriteRelJumpChecked(UInt32 src, UInt32 hook, const void* expected, UInt32 len, const char* feature);
void ReportPatchFailures();

}
