// Hitscan weapon base. The owning machine runs fire timing, spread and cosmetics; the server
// validates every shot, traces ECC_Weapon and applies damage through UGameplayStatics.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "Audio/ShieldbreakSFX.h"
#include "UObject/SoftObjectPath.h"
#include "ShieldbreakWeapon.generated.h"

class AShieldbreakCharacter;
class UAudioComponent;
class UDamageType;
class UMaterialInstanceDynamic;
class UStaticMesh;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EShieldbreakFireMode : uint8
{
	SemiAuto,
	Burst,
	FullAuto,
	/** Hold to charge, release to fire; only a full charge does full damage (Rail Lance). */
	Charge
};

UENUM(BlueprintType)
enum class EShieldbreakScope : uint8
{
	/** Zoom without an overlay (the hip reticle stays). */
	None,
	/** Mid-range optic: a wide lens with a chevron reticle (Battle Rifle). */
	Marksman,
	/** Long-range optic: a full-height lens with a fine cross and range ladder (Sniper). */
	LongRange,
};

USTRUCT(BlueprintType)
struct SHIELDBREAK_API FShieldbreakWeaponStats
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") EShieldbreakFireMode FireMode = EShieldbreakFireMode::SemiAuto;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float Damage = 10.f;
	/** Spent casing size thrown per shot (1 = a rifle round; 0 = none: energy and rocket weapons). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float CasingSize = 0.f;
	/** How hard the case is thrown (1 = a rifle; a pistol about 0.65). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float CasingThrow = 1.f;
	/** Where the port sits along the gun from the trigger, as a fraction of the trigger-to-muzzle distance. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float CasingPortForward = 0.2f;
	/** Headshots on unshielded targets multiply damage. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") bool bPrecision = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float HeadshotMultiplier = 1.f;
	/** Sniper rule: headshots get the multiplier even through shields. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") bool bHeadshotIgnoresShields = false;
	/** When set, each shot spawns this projectile (it owns the damage) instead of a hitscan trace. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") TSubclassOf<AActor> ProjectileClass;
	/** Charge weapons: seconds to a full charge. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float ChargeTime = 0.8f;
	/** Charge weapons: damage fraction of a shot released before full charge. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float MinChargeDamageFraction = 0.33f;
	/** Between shots (auto/semi) or between bursts (burst). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float TimeBetweenShots = 0.2f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") int32 BurstCount = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float BurstInterval = 0.06f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float BaseSpreadDegrees = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float SpreadPerShot = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float MaxSpreadDegrees = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float SpreadRecoveryPerSecond = 6.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float Range = 10000.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") int32 MagazineSize = 30;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") int32 MaxReserveAmmo = 90;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float ReloadTime = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") bool bUsesHeat = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float HeatPerShot = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float HeatCooldownPerSecond = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float OverheatLockout = 2.f;
	/** 0 = no zoom. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float ZoomFOV = 0.f;
	/** 0 = one zoom level. Otherwise a second press of zoom goes to this narrower FOV, a third zooms out. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float ZoomFOV2 = 0.f;
	/** Which scope overlay the HUD draws while zoomed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") EShieldbreakScope Scope = EShieldbreakScope::None;
	/** Cosmetic only: how hard the gun model jumps in the hands on each shot. Shots never move the aim (no recoil). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float RecoilPitch = 0.2f;
	/** Bullet magnetism (Halo-style aim assist, player shots only): a shot that would pass within this many degrees
	 *  of an enemy's body bends onto it. 0 = none. Full strength out to half of MagnetismRange, fading to 0 at it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Aim Assist") float MagnetismDegrees = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Aim Assist") float MagnetismRange = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") FLinearColor Color = FLinearColor(0.2f, 0.2f, 0.2f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") FLinearColor TracerColor = FLinearColor(1.f, 0.85f, 0.4f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") TSubclassOf<UDamageType> DamageType;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") FVector MeshScale = FVector(0.6f, 0.1f, 0.12f);

	// ---- Imported art (optional; anything missing falls back to the greybox / synthesized sound) ----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Art") FSoftObjectPath ArtMesh;
	/** Tried when ArtMesh is missing (e.g. our own model before it is imported): the stand-in Lyra gun. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Art") FSoftObjectPath ArtMeshFallback;
	/** First-person length (cm) the art mesh is scaled to along its barrel. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Art") float ArtViewLength = 55.f;
	/** One-handed: the mannequin uses Lyra's pistol idle and actions instead of the rifle ones. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Art") bool bPistolAnimations = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Art") FSoftObjectPath FireSound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Art") FSoftObjectPath MuzzleFlash;
};

UCLASS(Abstract)
class SHIELDBREAK_API AShieldbreakWeapon : public AActor
{
	GENERATED_BODY()

public:
	AShieldbreakWeapon();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;
	/** Attachment is cosmetic and decided per machine in OnEquipped (viewmodel for the local player, hand socket for
	 * everyone else), so the server's attachment (to the hand socket of a pawn it sees as remote) must not override it. */
	virtual void OnRep_AttachmentReplication() override {}

	const FShieldbreakWeaponStats& GetStats() const { return Stats; }
	/** The weapon's art mesh (ArtMesh, else ArtMeshFallback), or null for the greybox. */
	static UStaticMesh* LoadArtMesh(const FShieldbreakWeaponStats& WeaponStats);
	/** A round that passes close to the local player's head (and doesn't hit them) cracks past their ear. Returns
	 *  whether it played. Called on every machine that draws someone else's shot. */
	static bool PlayNearMiss(UWorld* World, const AActor* Shooter, const FVector& Start, const FVector& End);
	/** Self-test: near misses heard so far. */
	static int32 GetNearMissCount();

	AShieldbreakCharacter* GetOwningCharacter() const;
	/** Server: sets Owner and Instigator. */
	void SetOwningCharacter(AShieldbreakCharacter* NewOwner);

	/** Every machine: attach to the owner's camera and show / hide. */
	void OnEquipped();
	void OnUnequipped();
	/** True when the attachment OnEquipped would pick now (hand vs camera viewmodel, art or not) differs from the last one. */
	bool NeedsReattach() const;
	/** Vertical component of the shared hand fit, so the fingers close on the grip under the
	 *  receiver and the index finger reaches the trigger (from the art's Trigger socket; plus sb.FPGunLift). */
	float GetFirstPersonLift() const;
	/** Socket-space offset of the gun in the hand (weapon_r): the measured trigger-hand fit once the animator has
	 *  made it (SetFittedHandOffset), else the older fixed clearance. */
	FVector GetHandGripOffset() const;
	/** The animator's measured fit (UShieldbreakBodyAnimator::FitTriggerHand): socket-space offset that puts the
	 *  gun's pistol grip in the palm. Applied at once while the gun is in a hand. */
	void SetFittedHandOffset(const FVector& Offset, const FQuat& Rotation = FQuat::Identity);
	/** Rotation of the gun in weapon_r from the fit (identity until fitted, and in first person). */
	const FQuat& GetHandGripRotation() const { return FittedHandRotation; }
	bool HasFittedHandOffset() const { return bHasFittedHandOffset; }
	const FVector& GetFittedHandOffset() const { return FittedHandOffset; }
	/** The console's extra hand-fit offset (sb.HandGunRight / sb.HandGunForward / sb.FPGunLift), added on top of a fit. */
	FVector GetHandGripExtras() const;
	/** The gun's mesh (sockets Muzzle, Trigger, SupportHand, Magazine). */
	UStaticMeshComponent* GetWeaponMesh() const { return WeaponMesh; }
	UStaticMeshComponent* GetMagazineMesh() const { return MagazineMesh; }
	/** First person with split art (SM_SB_<Gun>_NoMag + SM_SB_<Gun>_Mag): the separate magazine the reload moves,
	 *  seated in the gun's Magazine socket. Null otherwise (the gun mesh then carries its own magazine). */
	UStaticMeshComponent* GetFirstPersonMagazine() const;

	// ---- Local (owning client or server AI) ----
	void StartFire();
	void StopFire();
	void StartReload();
	bool CanReload() const;
	bool IsReloading() const { return bReloading; }
	/** 0..1 while reloading on the owning machine, else -1. */
	float GetReloadProgress() const;
	bool IsFiring() const { return bWantsToFire || BurstShotsRemaining > 0 || bCharging; }

	/** Charge weapons: charging now (every machine; drives the glow and sound tell). */
	bool IsCharging() const { return bCharging; }
	/** Charge weapons: 0..1 progress of the current charge on this machine. */
	float GetChargeFraction() const;
	/** Charge weapons: drop the charge without firing. */
	void CancelCharge();

	int32 GetAmmoInMagazine() const { return AmmoInMagazine; }
	int32 GetReserveAmmo() const { return ReserveAmmo; }
	float GetHeat() const { return Heat; }
	bool IsOverheated() const { return bOverheated; }
	bool HasAmmo() const;
	float GetCurrentSpreadDegrees() const;

	/** Bullet magnetism: Direction bent onto the enemy body it narrowly misses from Origin (unchanged when the shot
	 *  already hits a character, nothing is close enough, or aim assist is off). Owning machine, before the server RPC. */
	FVector ApplyMagnetism(const FVector& Origin, const FVector& Direction) const;

	/** Server. */
	void AddReserveAmmo(int32 Amount);

protected:
	virtual void BeginPlay() override;

	UPROPERTY(EditDefaultsOnly, Category = "Weapon")
	FShieldbreakWeaponStats Stats;

	UPROPERTY(VisibleAnywhere, Category = "Weapon")
	TObjectPtr<UStaticMeshComponent> WeaponMesh;

	UPROPERTY(VisibleAnywhere, Category = "Weapon")
	TObjectPtr<UStaticMeshComponent> BarrelMesh;

	/** Charge weapons: glowing orb at the muzzle that grows while charging (visible to everyone). */
	UPROPERTY(VisibleAnywhere, Category = "Weapon")
	TObjectPtr<UStaticMeshComponent> ChargeGlowMesh;

	/** First person only: the magazine as its own part, so the reload can take it out (see GetFirstPersonMagazine). */
	UPROPERTY(VisibleAnywhere, Category = "Weapon")
	TObjectPtr<UStaticMeshComponent> MagazineMesh;
	/** Layered shot, tail, reload, dry-fire and mechanism sounds (set per weapon class). */
	FShieldbreakWeaponSounds Sounds;

private:
	void StopWeaponAudio(TWeakObjectPtr<UAudioComponent>& Audio);
	void PlayReloadSound(bool bLocalView);

	bool CanFireShotLocal() const;
	void FireShotLocal();
	FVector GetMuzzleLocation() const;
	FVector GetBarrelDirection() const;
	void ApplyArt();
	void PlayShotEffects(bool bLocalView);
	void SpawnImpactFX(const FHitResult& Hit) const;
	void PlayDryFire();

	/** Direction: where the round goes, after spread and magnetism. ClientAim: where the player was aiming when it left,
	 *  before either, so the server judges the shot by the aim it belongs to. */
	UFUNCTION(Server, Reliable) void ServerFireShot(FVector_NetQuantize Origin, FVector_NetQuantizeNormal Direction, FVector_NetQuantizeNormal ClientAim);
	/** Server: logs "NetShot reject reason=<rate|reload|ammo|origin|direction>" for a remote player's shot. The lag test
	 *  parses it; Detail (starting with a space) goes at the end. */
	void LogShotReject(const TCHAR* Reason, const FString& Detail = FString()) const;
	UFUNCTION(Server, Reliable) void ServerStartReload();
	UFUNCTION(Server, Reliable) void ServerSetCharging(bool bNewCharging);
	UFUNCTION() void OnRep_Charging();
	void ReleaseCharge();
	void UpdateChargeGlow();
	UFUNCTION(NetMulticast, Unreliable) void MulticastShotFX(FVector_NetQuantize End);

	void BeginReload();
	void FinishReload();
	float GetServerTime() const;

	UFUNCTION() void OnRep_Reloading();

	UPROPERTY(Replicated) int32 AmmoInMagazine = 0;
	UPROPERTY(Replicated) int32 ReserveAmmo = 0;
	UPROPERTY(Replicated) float Heat = 0.f;
	UPROPERTY(Replicated) bool bOverheated = false;
	UPROPERTY(ReplicatedUsing = OnRep_Reloading) bool bReloading = false;
	/** Skips the owner, who predicts it locally. */
	UPROPERTY(ReplicatedUsing = OnRep_Charging) bool bCharging = false;

	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BodyMID;

	enum class EEquippedLayout : uint8 { None, Hand, FirstPersonHand, CameraArt, CameraPlain };
	EEquippedLayout GetDesiredLayout() const;
	/** What OnEquipped last attached as. */
	EEquippedLayout EquippedLayout = EEquippedLayout::None;
	FVector FittedHandOffset = FVector::ZeroVector;
	FQuat FittedHandRotation = FQuat::Identity;
	bool bHasFittedHandOffset = false;

	// Imported art layout, derived from the mesh in ApplyArt().
	bool bHasArt = false;
	FName MuzzleSocket = NAME_None;
	FVector ArtCenterLocal = FVector::ZeroVector;
	FVector ArtBarrelLocal = FVector::ForwardVector;
	float ArtHalfLength = 30.f;
	float ArtViewScale = 1.f;
	FRotator ArtAlign = FRotator::ZeroRotator;
	/** The whole gun (third person, pickups) and, when imported, the first-person split: gun without magazine + magazine. */
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> FullArtMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> NoMagazineArtMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> MagazineArtMesh;
	/** Shows the split art in first person (or the whole gun everywhere else). */
	void ApplyMagazineLayout(bool bFirstPerson);

	// Local fire loop.
	bool bWantsToFire = false;
	bool bSemiAutoLatched = false;
	int32 BurstShotsRemaining = 0;
	float NextShotLocalTime = 0.f;
	float CurrentSpread = 0.f;
	float LastShotLocalTime = -100.f;
	float ReloadStartLocalTime = -1.f;
	float OverheatEndLocalTime = -1.f;
	float ChargeStartLocalTime = -1.f;

	/** Shots this machine fired from this gun, and shots the server received for it: the same number for the same shot,
	 *  so a client's "NetShot client hit" line can be matched to the server's reject line. */
	int32 LocalShotNumber = 0;
	int32 ServerShotNumber = 0;

	// Server validation.
	float ServerShotTokens = 0.f;
	float LastServerTokenTime = -1.f;
	float LastServerShotTime = -100.f;
	float ServerOverheatEndTime = -1.f;
	float ServerChargeStartTime = -1.f;
	FTimerHandle ReloadTimerHandle;

	// Sounds that must stop early (swap cancels a reload, releasing the trigger ends the charge whine).
	TWeakObjectPtr<UAudioComponent> ReloadAudio;
	TWeakObjectPtr<UAudioComponent> ChargeAudio;
	float LastDryFireTime = -100.f;
};
