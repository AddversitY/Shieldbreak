// Halo-style character movement plus sprint, crouch-slide and the Momentum Carry mechanic.
// Sprint is network-predicted through a custom saved move (FLAG_Custom_0).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ShieldbreakMovementComponent.generated.h"

enum ECustomMovementMode_Shieldbreak
{
	CMOVE_None = 0,
	CMOVE_Slide = 1,
};

UCLASS()
class SHIELDBREAK_API UShieldbreakMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UShieldbreakMovementComponent();

	// ---- Tuning ----

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shieldbreak|Sprint")
	float SprintSpeed = 1020.f;

	/** Seconds of crouched jump-hold for a full Power Jump. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shieldbreak|Power Jump")
	float PowerJumpChargeTime = 0.5f;

	/** Jump height multiplier at full charge (velocity scales with its square root). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shieldbreak|Power Jump")
	float PowerJumpMaxHeightScale = 1.5f;

	/** Movement speed while charging: slow and readable. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shieldbreak|Power Jump")
	float PowerJumpChargeSpeed = 140.f;

	/** Minimum 2D speed to start a slide from a sprint. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shieldbreak|Slide")
	float SlideMinEntrySpeed = 650.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shieldbreak|Slide")
	float SlideEntryBoost = 450.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shieldbreak|Slide")
	float SlideMaxSpeed = 1450.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shieldbreak|Slide")
	float SlideExitSpeed = 380.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shieldbreak|Slide")
	float SlideFriction = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shieldbreak|Slide")
	float SlideBraking = 530.f;

	/** Seconds after walking or sliding off a ledge in which a jump still takes off, so a press a frame late at an
	 *  edge isn't eaten (sb.CoyoteTime overrides it; 0 turns it off). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shieldbreak|Jump")
	float CoyoteTime = 0.12f;

	/** Lateral steering acceleration while sliding (uu/s^2). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shieldbreak|Slide")
	float SlideSteerAcceleration = 700.f;

	/** A slide rides up curbs and stair risers the walk could step up (MaxStepHeight), keeping its speed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shieldbreak|Slide")
	bool bSlideStepUp = true;

	// ---- Queries ----

	bool IsSliding() const;
	bool IsSprinting() const;
	bool IsMomentumCarrying() const { return bMomentumCarry; }
	/** 0..1 Power Jump charge (0 when not charging). */
	float GetPowerJumpCharge() const { return PowerJumpChargeTime > 0.f ? JumpCharge / PowerJumpChargeTime : 0.f; }
	bool IsChargingPowerJump() const { return Safe_bWantsPowerJump && JumpCharge > 0.f; }

	/** True while falling within CoyoteTime of leaving the ground without a jump: a jump still takes off. */
	bool HasCoyoteTime() const { return CoyoteTimeLeft > 0.f && IsFalling(); }
	/** The character's jump went off: no second, coyote, jump from the same fall. */
	void ConsumeCoyoteTime() { CoyoteTimeLeft = 0.f; }

	/** Called by the owning character from input or AI. */
	void SetSprinting(bool bSprint);
	/** Hold while crouched on the ground to charge, release to launch. */
	void SetChargingPowerJump(bool bCharge);

	// ---- UCharacterMovementComponent ----

	virtual float GetMaxSpeed() const override;
	virtual bool IsMovingOnGround() const override;
	virtual bool CanAttemptJump() const override;
	virtual void UpdateFromCompressedFlags(uint8 Flags) override;
	virtual class FNetworkPredictionData_Client* GetPredictionData_Client() const override;

	/** Replicated-by-saved-move intent. */
	bool Safe_bWantsToSprint = false;
	bool Safe_bWantsPowerJump = false;

	/** Seconds charged so far (saved per move so replays match the server). */
	float JumpCharge = 0.f;

	/** Seconds of coyote time left in this fall (saved per move like JumpCharge). */
	float CoyoteTimeLeft = 0.f;

	/** Self-test instrumentation: slides started on this component so far (one per EnterSlide; a predicting client replays count too). */
	int32 SlideEntryCount = 0;

	/** How far below the capsule a slide still has a floor: the walk's step-down reach (sb.SlideKeepsStepDown 1) or 30 cm. */
	float GetSlideFloorReach() const;

protected:
	virtual void UpdateCharacterStateBeforeMovement(float DeltaSeconds) override;
	virtual void PhysCustom(float deltaTime, int32 Iterations) override;
	virtual void OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode) override;

private:
	void EnterSlide();
	void ExitSlide(EMovementMode NewMode);
	void PhysSlide(float deltaTime, int32 Iterations);
	bool FindSlideSurface(FHitResult& OutHit) const;
	void LaunchPowerJump();

	bool bMomentumCarry = false;
};
