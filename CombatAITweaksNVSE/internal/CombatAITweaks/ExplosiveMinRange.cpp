#include "ExplosiveMinRange.hpp"

#include "Config.hpp"
#include "Patching.hpp"

namespace CombatAITweaks::ExplosiveMinRange {

constexpr UInt32 kAITimer_Reset = 0x8D7F40;
constexpr UInt32 kTESObjectWEAP_GetProjectile = 0x525A90;
constexpr UInt32 kBGSExplosion_GetRadius = 0x477900;
constexpr UInt32 kActor_GetBestWeapon = 0x891C80;
constexpr UInt32 kCombatManager_CheckExplosionAttack = 0x992720;

constexpr UInt32 kVtbl_Actor = 0x1084254;
constexpr UInt32 kVtbl_Character = 0x1086A6C;
constexpr UInt32 kVtbl_Creature = 0x10870AC;
constexpr UInt32 kVtbl_PlayerCharacter = 0x108AA3C;
constexpr UInt32 kGetBestWeaponSlot = 0x3BC;

static bool g_FixExplosiveMinRange = true;
static float g_WeaponSwitchCooldown = 3.0f;
static float g_HolsterGracePeriod = 2.0f;
static float g_ExplosiveCautionMult = 1.0f;

static bool g_minRangeDemotionOccurred = false;

static const char* const kFeature = "Explosive minimum range";

struct ActorCombatStamp {
    UInt32 refID;
    DWORD time;
    float distSqr;
    float thresholdSqr;        //engine min-range threshold from the last completed eval
    float pendingThresholdSqr; //accumulating during the current eval
};

static constexpr int kCombatStampMax = 256;
static ActorCombatStamp g_CombatStamps[kCombatStampMax];
static int g_CombatStampCount = 0;

void ReadSettings()
{
    g_FixExplosiveMinRange = GetIniBool("Ranged", "bFixExplosiveMinRange", true);
    g_WeaponSwitchCooldown = GetIniFloat("Ranged", "fWeaponSwitchCooldown", 3.0f);
    g_HolsterGracePeriod = GetIniFloat("Ranged", "fHolsterGracePeriod", 2.0f);
    g_ExplosiveCautionMult = GetIniFloat("Ranged", "fExplosiveCautionMult", 1.0f);
    if (g_ExplosiveCautionMult < 0.0f) g_ExplosiveCautionMult = 0.0f;
}

static UInt32 GetActorRefID(void* actor)
{
    if (!actor) return 0;
    return *(UInt32*)((UInt8*)actor + 0x0C); //tesform::refid
}

void ResetState()
{
    g_CombatStampCount = 0;
    g_minRangeDemotionOccurred = false;
}

static ActorCombatStamp* StampFor(UInt32 refID)
{
    for (int i = 0; i < g_CombatStampCount; i++)
        if (g_CombatStamps[i].refID == refID)
            return &g_CombatStamps[i];

    ActorCombatStamp* slot;
    if (g_CombatStampCount < kCombatStampMax)
    {
        slot = &g_CombatStamps[g_CombatStampCount++];
    }
    else
    {
        int oldest = 0;
        for (int i = 1; i < kCombatStampMax; i++)
            if ((int)(g_CombatStamps[i].time - g_CombatStamps[oldest].time) < 0)
                oldest = i;
        slot = &g_CombatStamps[oldest];
    }
    slot->refID = refID;
    slot->time = GetTickCount();
    slot->distSqr = -1.0f;
    slot->thresholdSqr = 0.0f;
    slot->pendingThresholdSqr = 0.0f;
    return slot;
}

void CombatStamp_NoteThreshold(void* actor, float thresholdSqr)
{
    UInt32 refID = GetActorRefID(actor);
    if (!refID) return;
    ActorCombatStamp* stamp = StampFor(refID);
    if (stamp->pendingThresholdSqr < thresholdSqr)
        stamp->pendingThresholdSqr = thresholdSqr;
}

void CombatStamp_Update(void* actor, float distSqr)
{
    UInt32 refID = GetActorRefID(actor);
    if (!refID) return;
    ActorCombatStamp* stamp = StampFor(refID);
    stamp->time = GetTickCount();
    stamp->distSqr = distSqr;
    stamp->thresholdSqr = stamp->pendingThresholdSqr;
    stamp->pendingThresholdSqr = 0.0f;
}

float CombatStamp_GetThresholdSqr(void* actor)
{
    UInt32 refID = GetActorRefID(actor);
    if (!refID) return 0.0f;
    for (int i = 0; i < g_CombatStampCount; i++)
        if (g_CombatStamps[i].refID == refID)
            return g_CombatStamps[i].thresholdSqr;
    return 0.0f;
}

float CombatStamp_GetDistSqr(void* actor)
{
    UInt32 refID = GetActorRefID(actor);
    if (!refID) return -1.0f;
    for (int i = 0; i < g_CombatStampCount; i++)
        if (g_CombatStamps[i].refID == refID)
            return g_CombatStamps[i].distSqr;
    return -1.0f;
}

bool __cdecl CombatStamp_IsRecent(void* actor)
{
    UInt32 refID = GetActorRefID(actor);
    if (!refID) return false;
    DWORD now = GetTickCount();
    float timeout = g_HolsterGracePeriod > g_WeaponSwitchCooldown ? g_HolsterGracePeriod : g_WeaponSwitchCooldown;
    timeout += 1.0f;
    for (int i = 0; i < g_CombatStampCount; i++)
    {
        if (g_CombatStamps[i].refID == refID)
            return (now - g_CombatStamps[i].time) < (DWORD)(timeout * 1000.0f);
    }
    return false;
}

bool __cdecl ShouldDemoteForBlastRadius(void* weapon, void* actor, float distSqr, float engineMinRange)
{
    if (!g_FixExplosiveMinRange) return false;
    if (g_ExplosiveCautionMult <= 0.0f) return false;
    if (!weapon) return false;
    typedef void* (__thiscall *GetProjectile)(void*, void*);
    void* proj = ((GetProjectile)kTESObjectWEAP_GetProjectile)(weapon, actor);
    if (!proj) return false;
    void* explosion = *(void**)((UInt8*)proj + 0x84);
    if (!explosion) return false;
    typedef float (__thiscall *GetRadius)(void*);
    float radius = ((GetRadius)kBGSExplosion_GetRadius)(explosion);
    if (radius <= 0) return false;
    float threshold = engineMinRange > radius ? engineMinRange : radius;
    threshold *= g_ExplosiveCautionMult;
    CombatStamp_NoteThreshold(actor, threshold * threshold); //keeps the re-check paths on the engine's threshold
    bool demote = distSqr < (threshold * threshold);
    return demote;
}

void __cdecl DemoteTooCloseWeaponData(void* weaponData)
{
    if (!weaponData) return;
    *(UInt8*)((UInt8*)weaponData + 0x10) = 0;
    *(float*)((UInt8*)weaponData + 0x8) = -1000000.0f;
    g_minRangeDemotionOccurred = true;
}

void __cdecl InventoryPostEval(void* combatState, void* actor, float distSqr)
{
    CombatStamp_Update(actor, distSqr);
    bool demoted = g_minRangeDemotionOccurred;
    g_minRangeDemotionOccurred = false;

    if (!demoted) return;

    //extend the inventory re-eval timer so the npc commits to the fallback weapon
    if (g_WeaponSwitchCooldown > 0.0f)
    {
        float* timerTarget = (float*)((UInt8*)combatState + 0x21C + 4); //aitimer target
        if (*timerTarget < g_WeaponSwitchCooldown)
            *timerTarget = g_WeaponSwitchCooldown;
    }
}

__declspec(naked) void Hook_UpdateInventory_PostEval()
{
    __asm
    {
        mov     eax, kAITimer_Reset
        call    eax

        pushad
        push    [ebp - 0x38]
        push    [ebp - 0x28]
        push    [ebp - 0x134]
        call    InventoryPostEval
        add     esp, 12
        popad

        mov     eax, 0x99A252
        jmp     eax
    }
}

__declspec(naked) void Hook_UpdateInventory_GrenadeTypeCheck()
{
    __asm
    {
        jz      doRangeCheck
        cmp     dword ptr [ebp - 0xC4], 3 //grenade?
        je      doRangeCheck
        mov     eax, 0x999E04
        jmp     eax
    doRangeCheck:
        mov     eax, 0x999CFD
        jmp     eax
    }
}

__declspec(naked) void Hook_UpdateInventory_MinRangeCheck()
{
    __asm
    {
        push    [ebp - 0x108]
        push    [ebp - 0x38]
        push    [ebp - 0x28]
        push    [ebp - 0xCC]
        call    ShouldDemoteForBlastRadius
        add     esp, 16
        test    al, al
        jnz     tooClose

        mov     ecx, [ebp - 0xD0]
        mov     eax, 0x999DE3
        jmp     eax

    tooClose:
        push    [ebp - 0xD0]
        call    DemoteTooCloseWeaponData
        add     esp, 4
        mov     eax, 0x999E04
        jmp     eax
    }
}

bool WeaponFailsMinRange(void* weapon, void* actor)
{
    if (!g_FixExplosiveMinRange) return false;
    if (g_ExplosiveCautionMult <= 0.0f) return false;
    if (!weapon) return false;
    if (!CombatStamp_IsRecent(actor)) return false;

    float distSqr = CombatStamp_GetDistSqr(actor);
    if (distSqr < 0) return false;

    typedef void* (__thiscall *GetProjectile)(void*, void*);
    void* proj = ((GetProjectile)kTESObjectWEAP_GetProjectile)(weapon, actor);
    if (!proj) return false;

    void* explosion = *(void**)((UInt8*)proj + 0x84);
    if (!explosion) return false;

    typedef float (__thiscall *GetRadius)(void*);
    float radius = ((GetRadius)kBGSExplosion_GetRadius)(explosion);
    if (radius <= 0) return false;

    //match the demotion threshold, which is max(engine min range, radius) - the engine
    //value is stamped during updateinventory, radius alone under-blocks when the
    //authored min range exceeds the blast radius
    float threshold = radius * g_ExplosiveCautionMult;
    float thresholdSqr = threshold * threshold;
    float stampedSqr = CombatStamp_GetThresholdSqr(actor);
    if (thresholdSqr < stampedSqr)
        thresholdSqr = stampedSqr;
    return distSqr < thresholdSqr;
}

typedef void* (__thiscall *GetEquippedWeapon_t)(void*);
static GetEquippedWeapon_t GetEquippedWeapon_Original;

//combatactionattackhandtohand::getcost makes fists unplannable for teammates
//holding any weapon, report no weapon when the equipped weapon is a demoted
//too-close explosive so fists become a valid plan
void* __fastcall Hook_HandToHandCost_GetEquippedWeapon(void* actor, void*)
{
    void* weapon = GetEquippedWeapon_Original(actor);
    if (weapon && WeaponFailsMinRange(weapon, actor))
    {
        return nullptr;
    }
    return weapon;
}

typedef bool (__thiscall *CheckExplosionAttack_t)(void*, void*, void*, void*, float);
static CheckExplosionAttack_t CheckExplosionAttack_Original_UpdateHigh = (CheckExplosionAttack_t)kCombatManager_CheckExplosionAttack;
static CheckExplosionAttack_t CheckExplosionAttack_Original_UpdateInventory = (CheckExplosionAttack_t)kCombatManager_CheckExplosionAttack;
static CheckExplosionAttack_t CheckExplosionAttack_Original_GrenadeLocationSearch1 = (CheckExplosionAttack_t)kCombatManager_CheckExplosionAttack;
static CheckExplosionAttack_t CheckExplosionAttack_Original_GrenadeLocationSearch2 = (CheckExplosionAttack_t)kCombatManager_CheckExplosionAttack;
static CheckExplosionAttack_t CheckExplosionAttack_Original_AttackGrenade = (CheckExplosionAttack_t)kCombatManager_CheckExplosionAttack;
static CheckExplosionAttack_t CheckExplosionAttack_Original_AttackRanged = (CheckExplosionAttack_t)kCombatManager_CheckExplosionAttack;

bool CheckExplosionAttackHook(CheckExplosionAttack_t original, void* combatMgr, void* actor,
                              void* explosion, void* targetPos, float time)
{
    //only bypass the engine self and ally damage gate when the feature is off,
    //a caution mult below 1 means a smaller danger zone, not a licence to
    //ignore friendly fire
    if (g_FixExplosiveMinRange && g_ExplosiveCautionMult <= 0.0f)
        return true;
    return original(combatMgr, actor, explosion, targetPos, time);
}

bool __fastcall Hook_CheckExplosionAttack_UpdateHigh(void* combatMgr, void*, void* actor, void* explosion, void* targetPos, float time)
{
    return CheckExplosionAttackHook(CheckExplosionAttack_Original_UpdateHigh, combatMgr, actor, explosion, targetPos, time);
}

bool __fastcall Hook_CheckExplosionAttack_UpdateInventory(void* combatMgr, void*, void* actor, void* explosion, void* targetPos, float time)
{
    return CheckExplosionAttackHook(CheckExplosionAttack_Original_UpdateInventory, combatMgr, actor, explosion, targetPos, time);
}

bool __fastcall Hook_CheckExplosionAttack_GrenadeLocationSearch1(void* combatMgr, void*, void* actor, void* explosion, void* targetPos, float time)
{
    return CheckExplosionAttackHook(CheckExplosionAttack_Original_GrenadeLocationSearch1, combatMgr, actor, explosion, targetPos, time);
}

bool __fastcall Hook_CheckExplosionAttack_GrenadeLocationSearch2(void* combatMgr, void*, void* actor, void* explosion, void* targetPos, float time)
{
    return CheckExplosionAttackHook(CheckExplosionAttack_Original_GrenadeLocationSearch2, combatMgr, actor, explosion, targetPos, time);
}

bool __fastcall Hook_CheckExplosionAttack_AttackGrenade(void* combatMgr, void*, void* actor, void* explosion, void* targetPos, float time)
{
    return CheckExplosionAttackHook(CheckExplosionAttack_Original_AttackGrenade, combatMgr, actor, explosion, targetPos, time);
}

bool __fastcall Hook_CheckExplosionAttack_AttackRanged(void* combatMgr, void*, void* actor, void* explosion, void* targetPos, float time)
{
    return CheckExplosionAttackHook(CheckExplosionAttack_Original_AttackRanged, combatMgr, actor, explosion, targetPos, time);
}

typedef void* (__thiscall *GetBestWeapon_t)(void*, UInt32);
static GetBestWeapon_t GetBestWeapon_Original_Actor = (GetBestWeapon_t)kActor_GetBestWeapon;
static GetBestWeapon_t GetBestWeapon_Original_Character = (GetBestWeapon_t)kActor_GetBestWeapon;
static GetBestWeapon_t GetBestWeapon_Original_Creature = (GetBestWeapon_t)kActor_GetBestWeapon;
static GetBestWeapon_t GetBestWeapon_Original_PlayerCharacter = (GetBestWeapon_t)kActor_GetBestWeapon;

GetBestWeapon_t GetBestWeaponOriginalForActor(void* actor)
{
    if (!actor) return GetBestWeapon_Original_Actor;

    switch (*(UInt32*)actor)
    {
    case kVtbl_Actor:
        return GetBestWeapon_Original_Actor;
    case kVtbl_Character:
        return GetBestWeapon_Original_Character;
    case kVtbl_Creature:
        return GetBestWeapon_Original_Creature;
    case kVtbl_PlayerCharacter:
        return GetBestWeapon_Original_PlayerCharacter;
    default:
        return GetBestWeapon_Original_Actor;
    }
}

void* __fastcall Hook_GetBestWeapon(void* actor, void*, UInt32 weaponType)
{
    void* result = GetBestWeaponOriginalForActor(actor)(actor, weaponType);
    if (result)
    {
        void* weaponForm = *(void**)((UInt8*)result + 8);
        if (WeaponFailsMinRange(weaponForm, actor))
            return nullptr;
    }
    return result;
}

void InstallGetBestWeaponHook(UInt32 slotAddr, GetBestWeapon_t* original)
{
    *original = *(GetBestWeapon_t*)slotAddr;
    SafeWrite32(slotAddr, (UInt32)Hook_GetBestWeapon);
}

void InitHooks()
{
    if (!g_FixExplosiveMinRange) return;

    //the updateinventory patches stand or fall together, partial installs are worse than none
    if (!BytesMatch(0x999CE1, "\x0F\x84\x1D\x01\x00\x00", 6)
        || !BytesMatch(0x999CF7, "\x0F\x85\x07\x01\x00\x00", 6)
        || !BytesMatch(0x999DDD, "\x8B\x8D\x30\xFF\xFF\xFF", 6)
        || !BytesMatch(0x99A24D, "\xE8\xEE\xDC\xF3\xFF", 5))
    {
        RecordPatchFailure(kFeature);
        return;
    }

    InstallCallHook(0x998CF2, (UInt32)Hook_CheckExplosionAttack_UpdateHigh, (UInt32*)&CheckExplosionAttack_Original_UpdateHigh, kFeature);
    InstallCallHook(0x99A213, (UInt32)Hook_CheckExplosionAttack_UpdateInventory, (UInt32*)&CheckExplosionAttack_Original_UpdateInventory, kFeature);
    InstallCallHook(0x99B780, (UInt32)Hook_CheckExplosionAttack_GrenadeLocationSearch1, (UInt32*)&CheckExplosionAttack_Original_GrenadeLocationSearch1, kFeature);
    InstallCallHook(0x99B87A, (UInt32)Hook_CheckExplosionAttack_GrenadeLocationSearch2, (UInt32*)&CheckExplosionAttack_Original_GrenadeLocationSearch2, kFeature);
    InstallCallHook(0x9CB3BE, (UInt32)Hook_CheckExplosionAttack_AttackGrenade, (UInt32*)&CheckExplosionAttack_Original_AttackGrenade, kFeature);
    InstallCallHook(0x9D1835, (UInt32)Hook_CheckExplosionAttack_AttackRanged, (UInt32*)&CheckExplosionAttack_Original_AttackRanged, kFeature);

    PatchNopRange(0x999CE1, 0x999CE7);
    WriteRelJump(0x999CF7, (UInt32)Hook_UpdateInventory_GrenadeTypeCheck);
    SafeWrite8(0x999CF7 + 5, 0x90);
    WriteRelJump(0x999DDD, (UInt32)Hook_UpdateInventory_MinRangeCheck);
    SafeWrite8(0x999DDD + 5, 0x90);
    WriteRelJump(0x99A24D, (UInt32)Hook_UpdateInventory_PostEval);

    InstallGetBestWeaponHook(kVtbl_Actor + kGetBestWeaponSlot, &GetBestWeapon_Original_Actor);
    InstallGetBestWeaponHook(kVtbl_Character + kGetBestWeaponSlot, &GetBestWeapon_Original_Character);
    InstallGetBestWeaponHook(kVtbl_Creature + kGetBestWeaponSlot, &GetBestWeapon_Original_Creature);
    InstallGetBestWeaponHook(kVtbl_PlayerCharacter + kGetBestWeaponSlot, &GetBestWeapon_Original_PlayerCharacter);

    InstallCallHook(0x97B5D5, (UInt32)Hook_HandToHandCost_GetEquippedWeapon, (UInt32*)&GetEquippedWeapon_Original, kFeature); //teammate fists gate in handtohand getcost
}

}
