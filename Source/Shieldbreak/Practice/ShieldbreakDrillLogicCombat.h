// D02 and D09-D13. The finale also uses these single-opponent slots and damage observations.
#pragma once

#include "CoreMinimal.h"
#include "Practice/ShieldbreakDrillTypes.h"
#include "UObject/Object.h"
#include "ShieldbreakDrillLogicCombat.generated.h"

class AActor;
class AController;
class AShieldbreakBotController;
class AShieldbreakCharacter;
class AShieldbreakDrillDirector;
class AShieldbreakGrenade;
class FShieldbreakDrillLogic;
class UDamageType;

TUniquePtr<FShieldbreakDrillLogic> MakeShieldbreakCombatDrillLogic(FName DrillId);

enum class EDrillHit : uint8 { Other, Rifle, Sidearm, Sniper, Rail, Rocket, Frag, Melee, Assassination };

/** One observer per watched body. Hitscan rounds can land twice between director ticks.
 *  Record the causer at impact, including on the shot that detaches the controller. */
UCLASS()
class SHIELDBREAK_API UShieldbreakDrillCombatEvents : public UObject
{
	GENERATED_BODY()

public:
	static UShieldbreakDrillCombatEvents* Watch(AShieldbreakCharacter& Body, AShieldbreakDrillDirector& Director);
	void Detach();
	bool BeginHit(AActor* Causer);
	void Swapped();
	void ObserveReload();
	void Released(AShieldbreakGrenade* Frag);

	TWeakObjectPtr<AShieldbreakCharacter> Watched;
	TWeakObjectPtr<AShieldbreakDrillDirector> Stage;
	EDrillHit Last = EDrillHit::Other;
	bool bTrainee = false;
	bool bPlayerKill = false;
	bool bRiflePop = false;
	bool bOvershieldKill = false;
	float ShieldAtKill = 0.f;
	float VitalsAtKill = 0.f;
	bool bCrouchedHit = false;
	bool bInZoneHit = false;
	bool bCheckZone = false;
	FVector Zone = FVector::ZeroVector;
	float FirstHit = -1.f;
	float LastHit = -1.f;
	float LastScopedHit = -1.f;
	float LastPop = -1.f;
	float SidearmAt = -1.f;
	int32 Hits = 0;
	int32 ZoomedHits = 0;
	int32 LastZoom = 0;
	int32 AmmoAtHit = 0;
	int32 Whiffs = 0;
	int32 Throws = 0;
	int32 Reloads = 0;
	int32 StationaryHits = 0;
	int32 ReloadHits = 0;
	int32 RechargeHits = 0;
	TArray<TWeakObjectPtr<AShieldbreakGrenade>> Frags;
	TArray<TWeakObjectPtr<AShieldbreakGrenade>> FragHits;

private:
	bool bReloadObserved = false;
	bool bWasStill = false;
	bool bWasReloading = false;
	bool bWasRecharging = false;
	bool bWasZoomed = false;
	UFUNCTION() void Damaged(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser);
	UFUNCTION() void Killed(AController* Killer);
	UFUNCTION() void Popped();
};

/** Reuse a living target, replace a corpse. The director owns the soldier and its AI. */
struct FShieldbreakDrillOpponent
{
	TWeakObjectPtr<AShieldbreakCharacter> Body;
	TWeakObjectPtr<AShieldbreakBotController> Brain;
	TWeakObjectPtr<UShieldbreakDrillCombatEvents> Events;
	bool Alive() const;
	bool Place(AShieldbreakDrillDirector& Director, const FDrillAnchorSet& Spot, int32 Skill = 0);
	void Order(EDrillBotOrder NewOrder, const FDrillOrderParams& Params = FDrillOrderParams());
	void Retire();
};
