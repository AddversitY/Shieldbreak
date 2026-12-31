#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "ShieldbreakNetworkTest.generated.h"

class AActor;
class AController;
class AShieldbreakPlayerController;
class UDamageType;

/** Opt-in two-process regression probes; no timers or probes run in normal games. */
struct FShieldbreakNetworkTest
{
	static void Start(AShieldbreakPlayerController* TestController);
};

/** -SBLagHitsTest, server: logs every round from the remote player that really damaged the target. */
UCLASS(Transient)
class UShieldbreakLagHitRecorder : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION()
	void HandleDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser);
};
