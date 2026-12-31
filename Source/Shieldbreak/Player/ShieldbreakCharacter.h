// The Spartan-style player/bot pawn: greybox body, first-person camera, shield + health,
// two-weapon inventory, grenades, melee (with lunge and assassinations) and the input hooks
// for every mastery mechanic.

#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "GameFramework/Character.h"
#include "ShieldbreakCharacter.generated.h"

class AShieldbreakCarriable;
class AShieldbreakGrenade;
class AShieldbreakWeapon;
class UCameraComponent;
class UMaterialInstanceDynamic;
class UShieldHealthComponent;
class UShieldbreakBodyAnimator;
class UShieldbreakMovementComponent;
class UShieldbreakShieldVisual;
class UStaticMeshComponent;
struct FInputActionValue;
enum class EShieldbreakAction : uint8;

/** Map-pickup equipment, used with the Use Equipment input. */
UENUM(BlueprintType)
enum class EShieldbreakEquipment : uint8
{
	None,
	/** Frontal barrier that blocks bullets (not explosives or melee); no firing while raised. */
	Aegis
};

UCLASS(Config = Game)
class SHIELDBREAK_API AShieldbreakCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AShieldbreakCharacter(const FObjectInitializer& ObjectInitializer);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void NotifyControllerChanged() override;
	virtual bool ShouldTakeDamage(float Damage, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) const override;
	virtual void OnRep_PlayerState() override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	// ---- Accessors ----

	UCameraComponent* GetFirstPersonCamera() const { return FirstPersonCamera; }
	UShieldHealthComponent* GetShieldHealth() const { return ShieldHealth; }
	UShieldbreakMovementComponent* GetShieldbreakMovement() const;
	UStaticMeshComponent* GetHeadMesh() const { return HeadMesh; }
	UShieldbreakBodyAnimator* GetBodyAnimator() const { return BodyAnimator; }
	AShieldbreakWeapon* GetCurrentWeapon() const { return CurrentWeapon; }
	/** While a local player watches this body die: the camera that follows it. */
	class ACameraActor* GetDeathCamera() const { return DeathCamera; }
	AShieldbreakWeapon* GetHolsteredWeapon() const;
	int32 GetGrenadeCount() const { return GrenadeCount; }
	int32 GetMaxGrenades() const { return MaxGrenades; }
	bool IsAlive() const;
	bool IsZoomed() const { return bZoomed; }
	/** 0 = hip, 1 = first zoom, 2 = the second, longer zoom (weapons with a ZoomFOV2, the sniper). */
	int32 GetZoomLevel() const { return bZoomed ? ZoomLevel : 0; }
	/** 0..1: how far the scope view has come up (eases over about 0.12 s). The HUD fades the scope overlay with it
	 *  and the first-person gun and arms hide once it passes half. */
	float GetScopeBlend() const { return ScopeBlend; }
	FVector GetAimOrigin() const;
	FRotator GetAimRotation() const;
	float GetSpreadMultiplier() const;
	FLinearColor GetPlayerColor() const;

	// ---- Equipment and power-ups ----

	EShieldbreakEquipment GetEquipment() const { return Equipment; }
	bool IsAegisRaised() const { return bAegisRaised; }
	/** Owning client / server: remaining barrier strength and uptime, 0..1. */
	float GetAegisHealthFraction() const { return AegisMaxHealth > 0.f ? AegisHealth / AegisMaxHealth : 0.f; }
	float GetAegisUptimeFraction() const { return AegisMaxUptime > 0.f ? AegisUptime / AegisMaxUptime : 0.f; }
	UStaticMeshComponent* GetAegisMesh() const { return AegisMesh; }
	bool IsCamouflaged() const;
	/** Seconds of Active Camo left (server time based; 0 when none). */
	float GetCamoTimeRemaining() const;

	// ---- Objectives ----

	/** Flag or ball being carried, if any. Carriers move slower; flag carriers may only use the sidearm, ball carriers only melee. */
	AShieldbreakCarriable* GetCarriedObjective() const { return CarriedObjective; }
	/** Server, from AShieldbreakCarriable. */
	void SetCarriedObjective(AShieldbreakCarriable* NewObjective);
	/** Whether the current weapon may fire given what is being carried. */
	bool CanFireWhileCarrying() const;

	// ---- Actions (owning client input or server AI) ----

	void StartFire();
	void StopFire();
	void Melee();
	void ThrowGrenade();
	/** True from a throw's press until the arm has followed through (no firing; the gun is dipped out of the way). */
	bool IsThrowingGrenade() const;
	void ReloadOrVent();
	void SwapWeapon();
	void Interact();
	void SetSprinting(bool bSprint);
	/** Hold Use Equipment: raise / lower the Aegis barrier. */
	void SetUsingEquipment(bool bUse);
	void SetZoomed(bool bZoom);
	void ToggleZoom();
	void StartCrouchOrSlide();
	void StopCrouchOrSlide();
	/** The jump button went down (input, AI and the self-test). On the ground it jumps, or starts a Power Jump charge
	 *  when crouched. In the air it is remembered for JumpBufferTime, so a press just before landing still jumps. */
	void PressJump();
	void ReleaseJump();

	/** Local player's view: how far the camera trails the capsule after a step up (negative) or down (positive), in
	 *  cm. Stepping onto a curb moves the capsule up to 45 cm in one frame; the eye follows over about 0.2 s. */
	float GetStepCameraOffset() const { return StepCameraOffset; }
	/** Local player's view: the landing dip (cm, negative = down), a quick drop scaled by the fall that settles in
	 *  about 0.4 s. Height only; the aim never moves. */
	float GetLandCameraOffset() const { return LandCameraOffset; }
	/** Local player's view: degrees the hip-fire FOV is widened while sprinting or sliding (eased). */
	float GetMotionFOV() const { return MotionFOV; }

	/** Treats this player as using a controller for aim assist (input calls it; the self-test too). */
	void NotifyGamepadLook();
	/** The same for the mouse: records look input (the self-test calls it). */
	void NotifyMouseLook();
	/** 0..1: how close the crosshair is to an enemy (drives the slowdown). */
	float GetAimAssistStrength() const { return AimAssistStrength; }
	/** A human player with aim assist on (the Aim assist setting and sb.AimAssist). Bots never get it. */
	bool IsAimAssistEnabled() const;
	/** True when the right stick moved the view more recently than the mouse: full slowdown and tracking. Mouse players get
	 *  a lighter slowdown. */
	bool IsUsingGamepadLook() const;
	/** Look speed multiplier for the current zoom: 1 at the hip, 0.55 scoped, and lower again in a second zoom in
	 *  proportion to its narrower FOV (about 0.21 on the sniper). */
	float GetZoomLookScale() const;

	// ---- Action animations (cosmetic) ----

	/** This machine: plays a grenade throw, melee, reload or equip on the body and first-person arms. */
	void PlayActionAnimation(EShieldbreakAction Action, float Duration = 0.f);
	/** Server: shows an action to the machines that didn't start it (everyone but the controlling one). */
	UFUNCTION(NetMulticast, Unreliable) void MulticastPlayAction(uint8 Action);

	// ---- Server only ----

	void GiveWeapon(TSubclassOf<AShieldbreakWeapon> WeaponClass);
	void EquipWeapon(AShieldbreakWeapon* Weapon);
	void AddGrenades(int32 Count);
	/** False if already carrying that equipment (the pickup then stays). */
	bool GiveEquipment(EShieldbreakEquipment NewEquipment);
	/** A bullet hit the raised barrier: drain it instead of hurting the character. */
	void AbsorbWithAegis(float Damage, const FVector& ImpactPoint);
	void GrantCamo(float Duration);
	/** Swings now: picks the enemy in front, lunges and lands the hit. */
	void DoMelee();
	/** This player is dead, but their swing was already on its way: lands it on Target (their killer) as thrown From where
	 *  they died, facing Facing. A plain hit, never an assassination, and no lunge. Returns whether it connected. */
	bool LandMeleeTrade(AController* Attacker, AShieldbreakCharacter* Target, const FVector& From, const FVector& Facing);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual bool CanJumpInternal_Implementation() const override;
	virtual void OnJumped_Implementation() override;
	virtual void Landed(const FHitResult& Hit) override;
	virtual void OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode = 0) override;
	virtual void OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;

	// ---- Components ----

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shieldbreak")
	TObjectPtr<UCameraComponent> FirstPersonCamera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shieldbreak")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	/** Headshot hitbox. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shieldbreak")
	TObjectPtr<UStaticMeshComponent> HeadMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shieldbreak")
	TObjectPtr<UStaticMeshComponent> VisorMesh;

	/** Aegis barrier: visible to everyone else while raised, and the only thing bullets hit then. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shieldbreak")
	TObjectPtr<UStaticMeshComponent> AegisMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shieldbreak")
	TObjectPtr<UShieldHealthComponent> ShieldHealth;

	UPROPERTY(VisibleAnywhere, Category = "Shieldbreak")
	TObjectPtr<UShieldbreakShieldVisual> ShieldVisual;

	/** Imported mannequin body + locomotion (falls back to the greybox meshes when the art is missing). */
	UPROPERTY(VisibleAnywhere, Category = "Character")
	TObjectPtr<UShieldbreakBodyAnimator> BodyAnimator;

	// ---- Loadout ----

	UPROPERTY(EditDefaultsOnly, Category = "Shieldbreak|Loadout")
	TSubclassOf<AShieldbreakWeapon> PrimaryWeaponClass;

	UPROPERTY(EditDefaultsOnly, Category = "Shieldbreak|Loadout")
	TSubclassOf<AShieldbreakWeapon> SecondaryWeaponClass;

	UPROPERTY(EditDefaultsOnly, Category = "Shieldbreak|Loadout")
	TSubclassOf<AShieldbreakGrenade> GrenadeClass;

	UPROPERTY(EditDefaultsOnly, Category = "Shieldbreak|Loadout")
	int32 StartingGrenades = 2;

	UPROPERTY(EditDefaultsOnly, Category = "Shieldbreak|Loadout")
	int32 MaxGrenades = 4;

	// ---- Melee ----

	UPROPERTY(EditDefaultsOnly, Category = "Shieldbreak|Melee")
	float MeleeDamage = 70.f;

	UPROPERTY(EditDefaultsOnly, Category = "Shieldbreak|Melee")
	float MeleeRange = 190.f;

	UPROPERTY(EditDefaultsOnly, Category = "Shieldbreak|Melee")
	float MeleeLungeRange = 320.f;

	UPROPERTY(EditDefaultsOnly, Category = "Shieldbreak|Melee")
	float MeleeCooldown = 0.9f;

	UPROPERTY(EditDefaultsOnly, Category = "Shieldbreak|Melee")
	float AssassinationDamage = 999.f;

	/** Target forward · (attacker->target) above this counts as "from behind". */
	UPROPERTY(EditDefaultsOnly, Category = "Shieldbreak|Melee")
	float AssassinationDot = 0.6f;

	UPROPERTY(EditDefaultsOnly, Category = "Shieldbreak|Camera")
	float DefaultFOV = 78.f;

	// ---- Equipment ----

	/** Damage the barrier soaks per pickup. */
	UPROPERTY(EditDefaultsOnly, Category = "Shieldbreak|Equipment")
	float AegisMaxHealth = 200.f;

	/** Seconds the barrier can be held up per pickup. */
	UPROPERTY(EditDefaultsOnly, Category = "Shieldbreak|Equipment")
	float AegisMaxUptime = 6.f;

	/** Below this 2D speed a camouflaged player is (almost) invisible; above it they shimmer. */
	UPROPERTY(EditDefaultsOnly, Category = "Shieldbreak|Equipment")
	float CamoStillSpeed = 60.f;

private:
	// ---- Input handlers ----
	void Input_Move(const FInputActionValue& Value);
	void Input_Look(const FInputActionValue& Value);
	void Input_LookGamepad(const FInputActionValue& Value);
	/** Aim assist (local player only): slows the aim over an enemy and follows them (mouse and controller). */
	void UpdateAimAssist(float DeltaSeconds);
	void Input_JumpStarted();
	void Input_JumpCompleted();
	void Input_FireStarted();
	void Input_FireCompleted();
	void Input_Zoom();
	void Input_EquipmentStarted();
	void Input_EquipmentCompleted();
	void Input_Melee();
	void Input_Grenade();
	void Input_ReloadVent();
	void Input_Swap();
	void Input_Interact();
	void Input_SprintStarted();
	void Input_SprintCompleted();
	void Input_CrouchStarted();
	void Input_CrouchCompleted();

	// ---- Server RPCs ----
	// (Melee goes through AShieldbreakPlayerController::ServerMeleeSwing.)
	UFUNCTION(Server, Reliable) void ServerThrowGrenade();
	UFUNCTION(Server, Reliable) void ServerSwapWeapon();
	UFUNCTION(Server, Reliable) void ServerInteract();
	UFUNCTION(Server, Reliable) void ServerSetUsingEquipment(bool bUse);

	void SetAegisRaisedInternal(bool bRaise);
	void UpdateCamoVisuals();
	void UpdateCrouchCamera(float DeltaSeconds);
	/** Puts the camera at the eye height plus the crouch and step offsets. bInsideMovementScope: called from a crouch
	 *  callback, inside the capsule's deferred movement scope. */
	void ApplyCameraHeight(bool bInsideMovementScope);
	/** After every move: spots a step up or down (a height change steeper than any walkable slope) and lets the
	 *  camera trail it instead of snapping. */
	UFUNCTION() void HandleMovementUpdated(float DeltaSeconds, FVector OldLocation, FVector OldVelocity);
	UFUNCTION() void OnRep_AegisRaised();
	UFUNCTION() void OnRep_CamoEnd();

	UFUNCTION(NetMulticast, Unreliable) void MulticastMeleeFX(FVector_NetQuantize ImpactLocation, bool bAssassination);

	/** Whether a swing From there, facing Facing, can hit Candidate (alive, in the cone, in sight) and how good a target it
	 *  is. Reach is the caller's to check. */
	bool ScoreMeleeTarget(const AShieldbreakCharacter* Candidate, const FVector& From, const FVector& Facing, float& OutScore) const;
	void DoThrowGrenade();
	/** Server: the hand lets go (sb.GrenadeReleaseDelay after the press), so the grenade leaves where the arm is. */
	void ReleaseGrenade();
	void DoSwapWeapon();
	void DoInteract();

	UFUNCTION() void OnRep_CurrentWeapon();
	/** Equips visuals for CurrentWeapon on this machine, unequipping whatever was shown before. */
	void RefreshEquippedVisuals();

	UFUNCTION() void HandleDeath(AController* Killer);
	/** Local player only: moves the camera behind and above the body so they watch the ragdoll. */
	void StartDeathCamera();
	/** Every frame while a local player watches this body: follows the ragdoll from the clearest side, never inside it. */
	void UpdateDeathCamera(float DeltaSeconds);
	float DeathCameraYaw = 0.f;
	/** The local player's view while dead. A camera actor, not this body: the engine re-points a view whose pawn has
	 *  lost its PlayerState (as a dead body does) back to the controller, which sat at the eye inside the ragdoll. */
	UPROPERTY(Transient) TObjectPtr<class ACameraActor> DeathCamera;
	/** The local controller that watched this body die (it has no pawn until the respawn). */
	TWeakObjectPtr<class APlayerController> DeathViewer;
	int32 DeathCameraSide = -1;
	UFUNCTION() void HandleShieldChanged(float NewValue, float MaxValue);
	UFUNCTION() void HandleHealthChanged(float NewValue, float MaxValue);
	UFUNCTION() void HandleShieldImpactForZoom(float AbsorbedDamage, bool bBroken, bool bOvershield);
	UFUNCTION() void HandleBreakPulse();

	void SpawnDefaultInventory();
	void DestroyInventory();
	void ApplyPlayerColor();
	void TintMesh(UStaticMeshComponent* MeshComponent, const FLinearColor& Color, TObjectPtr<UMaterialInstanceDynamic>& OutMID);

	// ---- Replicated state ----

	UPROPERTY(Replicated)
	TArray<TObjectPtr<AShieldbreakWeapon>> Inventory;

	UPROPERTY(ReplicatedUsing = OnRep_CurrentWeapon)
	TObjectPtr<AShieldbreakWeapon> CurrentWeapon;

	UPROPERTY(Replicated)
	int32 GrenadeCount = 0;

	UPROPERTY(Replicated)
	EShieldbreakEquipment Equipment = EShieldbreakEquipment::None;

	UPROPERTY(Replicated)
	float AegisHealth = 0.f;

	UPROPERTY(Replicated)
	float AegisUptime = 0.f;

	UPROPERTY(ReplicatedUsing = OnRep_AegisRaised)
	bool bAegisRaised = false;

	UPROPERTY(Replicated)
	TObjectPtr<AShieldbreakCarriable> CarriedObjective;

	/** Server time Active Camo ends (-1 = none). */
	UPROPERTY(ReplicatedUsing = OnRep_CamoEnd)
	float CamoEndServerTime = -1.f;

	// ---- Local state ----

	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BodyMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> HeadMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> VisorMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> AegisMID;

	TWeakObjectPtr<AShieldbreakWeapon> VisualEquippedWeapon;
	FLinearColor AppliedColor = FLinearColor(-1.f, -1.f, -1.f, -1.f);
	/** The armor can attach after the first tint; the suit material is swapped in when it does. */
	bool bAppliedArmored = false;
	float LastLocalMeleeTime = -100.f;
	/** Last time the right stick moved the view. Newer than the mouse's = on a controller, where aim assist is stronger. */
	float LastGamepadLookTime = -100.f;
	/** Last time the mouse moved the view: aim assist follows a target only while the player is aiming or moving. */
	float LastMouseLookTime = -100.f;
	/** The enemy the aim assist held last frame, and the direction to them, to follow their movement. */
	TWeakObjectPtr<const AShieldbreakCharacter> AimAssistTarget;
	FRotator AimAssistTargetAim = FRotator::ZeroRotator;
	/** 0..1: how close the crosshair is to an enemy (aim assist friction). */
	float AimAssistStrength = 0.f;
	float LastServerMeleeTime = -100.f;
	/** Grenade throws: when this machine last started one (input), and when the server last accepted one. */
	float LastLocalThrowTime = -100.f;
	float LastServerThrowTime = -100.f;
	FTimerHandle GrenadeReleaseTimer;
	float LastShieldValue = -1.f;
	float LastHealthValue = -1.f;
	float CrouchCameraOffset = 0.f;
	float StepCameraOffset = 0.f;
	float LandCameraOffset = 0.f;
	float LandDipStart = -100.f;
	float LandDipDepth = 0.f;
	float MotionFOV = 0.f;
	bool bWasGroundedForStep = false;
	/** Rise per cm of run of the floor under the last move (tan of its slope), so a slope's own rise is never taken for a step. */
	float LastFloorRisePerRun = 0.f;
	/** A crouch change moved the capsule during this move: not a step. */
	bool bSkipStepCheck = false;
	/** World time until which a jump pressed in the air fires on landing (-1 = none). */
	float JumpBufferedUntil = -1.f;
	/** Landed() saw a buffered press in time; the jump is issued once the walking mode is set (the engine resets
	 *  jump input on that mode change, after Landed()). */
	bool bJumpOnLandPending = false;
	bool bZoomed = false;
	int32 ZoomLevel = 0;
	float ScopeBlend = 0.f;
	bool bDeathHandled = false;
	bool bCamoHidden = false;
	bool bWantsEquipment = false;
};
