// Guided practice D06-D08. The trainee keeps this observer alive only while the lesson is running.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "ShieldbreakDrillLogicShield.generated.h"

class AActor;
class AController;
class AShieldbreakCharacter;
class AShieldbreakDrillDirector;
class FShieldbreakDrillLogic;
class UDamageType;

TUniquePtr<FShieldbreakDrillLogic> MakeShieldbreakShieldDrillLogic(FName DrillId);

/** Capture inputs and their actual results on the local authority, between the director's 100 ms ticks. */
UCLASS()
class SHIELDBREAK_API UShieldbreakDrillShieldEvents : public UObject
{
	GENERATED_BODY()

public:
	void Attach(AShieldbreakDrillDirector& InDirector, AShieldbreakCharacter& InTrainee);
	void WatchPartner(AShieldbreakCharacter* NewPartner);
	void Detach();
	void OnVentPress(float Marker);
	void OnMeleePress();

	// D06. Times use the same world clock as GetLastShieldBreakLocalTime.
	float BreakAt = -1.f;
	float FullAt = -1.f;
	float KillAt = -1.f;
	float ExposedDamage = 0.f;
	bool bFullShieldKill = false;

	// D07. TryVent invalidates the marker before OnVentResult.
	bool bSweepStarted = false;
	float VentMarker = -1.f;
	bool bVentResolved = false;
	bool bVented = false;

	// D08. Keep the actual press that fired the pulse, even if another melee follows it.
	float PressAt = -1.f;
	float PulseDelay = -1.f;
	float LateDelay = -1.f;
	bool bPulseHit = false;
	bool bOutOfReach = false;
	bool bLateMeleeHit = false;

private:
	float Now() const;
	UFUNCTION() void ShieldBroke();
	UFUNCTION() void ShieldChanged(float NewValue, float MaxValue);
	UFUNCTION() void TraineeDamaged(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser);
	UFUNCTION() void PartnerDied(AController* Killer);
	UFUNCTION() void RechargeBegan();
	UFUNCTION() void VentResult(bool bSuccess);
	UFUNCTION() void PulseFired();
	UFUNCTION() void PartnerImpact(float AbsorbedDamage, bool bBroken, bool bOvershield);
	UFUNCTION() void PartnerDamaged(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser);

	TWeakObjectPtr<AShieldbreakDrillDirector> Director;
	TWeakObjectPtr<AShieldbreakCharacter> Trainee;
	TWeakObjectPtr<AShieldbreakCharacter> Partner;
	bool bPartnerImpact = false;
};
