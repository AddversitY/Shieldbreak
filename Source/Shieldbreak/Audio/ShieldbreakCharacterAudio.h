// Shield, life and movement sounds for one character, driven by its UShieldHealthComponent events and its movement.
// The recharge whine, vent results and the shields-down beep are heard only by the player who owns the character;
// the shield break, armoured footsteps and landings are heard by everyone (the owner hears them quieter, in 2D).

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Audio/ShieldbreakSFX.h"
#include "ShieldbreakCharacterAudio.generated.h"

class AController;
class UAudioComponent;
class UShieldHealthComponent;

UCLASS(ClassGroup = (Shieldbreak), meta = (BlueprintSpawnableComponent))
class SHIELDBREAK_API UShieldbreakCharacterAudio : public UActorComponent
{
	GENERATED_BODY()

public:
	UShieldbreakCharacterAudio();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Seconds between beeps while the local player's shield is empty. */
	UPROPERTY(EditAnywhere, Category = "Audio")
	float LowShieldBeepInterval = 0.2f;

	/** Below this shield fraction (and at zero) the owner hears the repeating alarm beep. */
	UPROPERTY(EditAnywhere, Category = "Audio")
	float LowShieldFraction = 0.25f;

	/** Ground distance (cm) per footstep at walking speed and at full sprint. */
	UPROPERTY(EditAnywhere, Category = "Audio")
	float StrideWalk = 170.f;
	UPROPERTY(EditAnywhere, Category = "Audio")
	float StrideSprint = 270.f;

	/** Self-test: footstep sounds played so far, and how many of them landed on a seen third-person foot plant. */
	int32 GetFootstepCount() const { return FootstepCount; }
	/** Self-test: slides and jumps heard so far. */
	int32 GetSlideSoundCount() const { return SlideSoundCount; }
	int32 GetJumpSoundCount() const { return JumpSoundCount; }
	int32 GetPlantFootstepCount() const { return PlantFootstepCount; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	bool IsLocalPlayer() const;
	void StopRechargeWhine();
	void TickFootsteps(float DeltaTime);
	void PlayMovementSound(EShieldbreakSound Sound, float Volume);

	UFUNCTION() void HandleShieldChanged(float NewValue, float MaxValue);
	UFUNCTION() void HandleShieldBroken();
	UFUNCTION() void HandleBreakPulse();
	UFUNCTION() void HandleVentResult(bool bSuccess);
	UFUNCTION() void HandleDeath(AController* Killer);

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> RechargeWhine;
	/** The slide scrape in progress (faded out when the slide ends). */
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> SlideSound;
	float SlideSpeedAlpha = 0.f;
	float SlideVolumeScale = 1.f;
	float SlideBasePitch = 1.f;
	bool bWasSliding = false;
	int32 SlideSoundCount = 0;
	int32 JumpSoundCount = 0;
	/** Plays a movement sound and returns it (2D for the local player, following the body for everyone else). */
	UAudioComponent* PlayMovementSoundTracked(EShieldbreakSound Sound, float Volume);
	void StopSlideSound();

	TWeakObjectPtr<UShieldHealthComponent> ObservedShield;
	bool bWasRecharging = false;
	bool bPendingRechargeRestart = false;
	bool bRestartedThisRecharge = false;
	float LastShieldValue = -1.f;
	float NextBeepTime = 0.f;
	float StrideDistance = 0.f;
	/** Local player: the first-person footfall count last heard (steps play on the gun bob's footfalls). */
	int32 SeenFootfalls = -1;
	/** Other players: the third-person foot-plant count last heard (UShieldbreakBodyAnimator::GetTPFootfallCount). */
	int32 SeenTPFootfalls = -1;
	int32 FootstepCount = 0;
	int32 PlantFootstepCount = 0;
	float FallSpeed = 0.f;
	bool bWasFalling = false;
};
