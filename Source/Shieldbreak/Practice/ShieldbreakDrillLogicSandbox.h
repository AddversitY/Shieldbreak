// Guided practice D14-D17. The controller and input observer exist only in a sandbox attempt.
#pragma once

#include "CoreMinimal.h"
#include "AI/ShieldbreakBotController.h"
#include "Practice/ShieldbreakDrillTypes.h"
#include "UObject/Object.h"
#include "ShieldbreakDrillLogicSandbox.generated.h"

class AShieldbreakDrillDirector;
class FShieldbreakDrillLogic;
class UDamageType;

bool IsShieldbreakSandboxDrill(FName DrillId);
TUniquePtr<FShieldbreakDrillLogic> MakeShieldbreakSandboxDrillLogic(FName DrillId);

/** Movement input needs to be sustained between the director's 100 ms samples. This controller is only
 *  spawned by the sandbox. Duel falls through to the full game AI, including skill and perception. */
UCLASS(NotPlaceable, Transient)
class SHIELDBREAK_API AShieldbreakDrillSandboxBot : public AShieldbreakBotController
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaSeconds) override;
	void StageOrder(EDrillBotOrder NewOrder, const FVector& Goal, bool bWalkIn = false);
	bool Spots(const AShieldbreakCharacter* Trainee);

private:
	FVector Across = FVector::ZeroVector;
	bool bClosing = false;
};

/** The character holds this object while observed. Capture inputs before the weapon clears charge
 *  or the barrier rejects a shot, and correlate the killing controller with the real damage causer. */
UCLASS()
class SHIELDBREAK_API UShieldbreakDrillSandboxEvents : public UObject
{
	GENERATED_BODY()

public:
	void Attach(AShieldbreakDrillDirector& InDirector, AShieldbreakCharacter& Player);
	void Watch(AShieldbreakCharacter* Opponent);
	void Detach();
	void FireWhileRaised();

	float ReleaseFraction = -1.f;
	bool bRaisedAtDeath = false;
	bool bTankedRocket = false;
	int32 CloseSelfHits = 0;
	bool bPlayerKill = false;
	bool bKillWithOvershield = false;
	bool bTookOvershield = false;
	bool bSpentInCombat = false;
	bool bRocketHit = false;
	bool bFullBolt = false;
	bool bMelee = false;
	bool bAssassination = false;

private:
	UFUNCTION() void TraineeHit(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser);
	UFUNCTION() void OpponentHit(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser);
	UFUNCTION() void OpponentDied(AController* Killer);
	UFUNCTION() void OvershieldChanged(float NewValue, float MaxValue);
	UFUNCTION() void ShieldImpact(float AbsorbedDamage, bool bBroken, bool bOvershield);

	TWeakObjectPtr<AShieldbreakDrillDirector> Director;
	TWeakObjectPtr<AShieldbreakCharacter> Trainee;
	TWeakObjectPtr<AShieldbreakCharacter> Watched;
};
