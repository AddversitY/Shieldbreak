#include "Player/ShieldbreakCharacter.h"
#include "Player/ShieldbreakSettings.h"

#include "Audio/ShieldbreakCharacterAudio.h"
#include "Audio/ShieldbreakSFX.h"
#include "Visuals/ShieldbreakBodyAnimator.h"
#include "Visuals/ShieldbreakShieldVisual.h"
#include "Visuals/ShieldbreakArt.h"
#include "Game/ShieldbreakTeams.h"
#include "Game/ShieldbreakObjectives.h"
#include "Components/SkeletalMeshComponent.h"
#include "Shieldbreak.h"
#include "Camera/CameraComponent.h"
#include "Camera/CameraActor.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Game/ShieldbreakGameMode.h"
#include "GameFramework/PlayerController.h"
#include "InputActionValue.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "Player/ShieldbreakInputSet.h"
#include "Player/ShieldbreakMovementComponent.h"
#include "Player/ShieldbreakPlayerController.h"
#include "Player/ShieldbreakPlayerState.h"
#include "Shield/ShieldHealthComponent.h"
#include "Shield/ShieldTuningData.h"
#include "UObject/ConstructorHelpers.h"
#include "Weapons/ShieldbreakDamageTypes.h"
#include "Weapons/ShieldbreakGrenade.h"
#include "Weapons/ShieldbreakTracer.h"
#include "GameFramework/GameStateBase.h"
#include "Weapons/ShieldbreakWeapon.h"
#include "Weapons/ShieldbreakWeaponClasses.h"
#include "Weapons/ShieldbreakWeaponPickup.h"

namespace ShieldbreakCharacterPrivate
{
	TAutoConsoleVariable<float> CVarScopeGrade(TEXT("sb.ScopeGrade"), 1.f,
		TEXT("Strength (0-1) of the lens grade while looking through a scope: edge colour fringing, vignette and a little contrast. 0 = none."));
	const FLinearColor VisorColor(1.f, 0.65f, 0.08f);
	const FLinearColor AegisColor(0.2f, 0.75f, 1.f);
	const FLinearColor UndersuitColor(0.035f, 0.036f, 0.04f);
	/** For FPS A/B runs: 0 keeps the mannequin's own (team-tinted) material under the armor on new spawns. */
	TAutoConsoleVariable<int32> CVarArmorSuit(TEXT("sb.ArmorSuit"), 1, TEXT("1: armored soldiers wear the matte polymer suit (new spawns)."));
	constexpr float LungeSpeed = 1500.f;
	constexpr float MeleeConeDot = 0.7f;
	/** Added to MeleeLungeRange: how far from the swinger's centre a swing finds a body's capsule. */
	constexpr float MeleeReachSlack = 40.f;
	constexpr float ZoomInterpSpeed = 14.f;
	/** Death camera: pulled back behind the body and raised, looking down at it. */
	constexpr float DeathCameraBack = 280.f;
	constexpr float DeathCameraUp = 140.f;

	// Aim assist, Halo-style: friction slows the aim near an enemy, the stick view eases along with them, and the
	// weapons bend near misses onto the body (bullet magnetism, AShieldbreakWeapon::ApplyMagnetism).
	TAutoConsoleVariable<int32> CVarAimAssist(TEXT("sb.AimAssist"), 1, TEXT("1: players get aim assist (slowdown, tracking, bullet magnetism). 0: none."));
	/** Live tuning by feel: scales the slowdown, follow and pull (not bullet magnetism). */
	TAutoConsoleVariable<float> CVarAimAssistScale(TEXT("sb.AimAssistScale"), 1.f, TEXT("Scales aim slowdown, follow and pull. 1: default, 0.5: half, 1.5: maximum."));
	/** Assist cone half-width at the target (cm), either side of the body. */
	constexpr float AimAssistRadius = 135.f;
	/** The cone never gets narrower than this, so distant enemies still catch the crosshair. Halved when zoomed. */
	constexpr float AimAssistMinConeDegrees = 2.f;
	/** How fast the assist reaches full strength inside the cone: 1.4 = full over the inner 30%. */
	constexpr float AimAssistRamp = 1.4f;
	constexpr float AimAssistMaxRange = 8000.f;
	/** Stick speed multiplier with the crosshair dead on an enemy. */
	constexpr float AimAssistFriction = 0.36f;
	/** Mouse speed multiplier dead on an enemy. */
	constexpr float AimAssistMouseFriction = 0.6f;
	/** Pull toward the enemy, degrees per second at full strength. */
	constexpr float AimAssistPullDegreesPerSecond = 21.f;
	constexpr float AimAssistMousePullDegreesPerSecond = 15.f;
	/** Follow: the share of the enemy's movement across the view that the aim makes for the player. */
	constexpr float AimAssistFollow = 0.48f;
	constexpr float AimAssistMouseFollow = 0.4f;
	/** Pull and follow act only this long after look input (or while moving). */
	constexpr float AimAssistActiveTime = 0.2f;
	/** Look speed while scoped, at a weapon's first zoom. */
	constexpr float ZoomLookScale = 0.55f;
	/** Taking over from the mouse needs a deliberate push of the stick, so one resting just outside its dead zone never
	 *  does. In look input per second: UShieldbreakInputSet scales a full push to 120 sideways, 80 up and down. */
	constexpr float StickTakeoverRate = 12.f;

	// Movement feel: forgiving jump timing and a camera that rides over steps instead of snapping.
	/** A jump pressed this long before landing still goes off on touchdown. */
	constexpr float JumpBufferTime = 0.12f;
	/** Rise per cm of run allowed on top of the floor's own slope before the extra counts as a step (a little slack for
	 *  bumpy collision). */
	constexpr float StepSlopeSlack = 0.1f;
	/** Floors steeper than this (rise per run, ~60 degrees) are not walkable anyway; caps a bad normal. */
	constexpr float MaxFloorRisePerRun = 1.75f;
	/** How fast the eye catches up after a step (1/s): 30 cm closes to under 2 cm in 0.2 s. */
	constexpr float StepCameraSettleRate = 15.f;
	constexpr float MaxStepCameraOffset = 32.f;
	TAutoConsoleVariable<int32> CVarStepSmoothing(TEXT("sb.StepSmoothing"), 1,
		TEXT("1: the first-person camera eases over steps and curbs. 0: it snaps with the capsule."));
	TAutoConsoleVariable<float> CVarLandDip(TEXT("sb.LandDip"), 1.f,
		TEXT("First-person landing dip: the eye drops a few cm on touchdown, scaled by the fall, and comes back up (0 = off). Height only."));
	TAutoConsoleVariable<float> CVarMotionFOV(TEXT("sb.MotionFOV"), 1.f,
		TEXT("Scales the small hip-fire FOV widening while sprinting (+3 degrees) and sliding (+5); 0 = off. Never while scoped."));
	/** Time to the bottom of the landing dip (s); it is back up in about five times this. */
	constexpr float LandDipTime = 0.075f;
	constexpr float SprintFOVBoost = 3.f;
	constexpr float SlideFOVBoost = 5.f;
}

AShieldbreakCharacter::AShieldbreakCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UShieldbreakMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(40.f, 92.f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Weapon, ECR_Block);

	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;
	BaseEyeHeight = 64.f;
	CrouchedEyeHeight = 64.f;

	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera->SetRelativeLocation(FVector(0.f, 0.f, 64.f));
	FirstPersonCamera->bUsePawnControlRotation = true;
	FirstPersonCamera->SetFieldOfView(DefaultFOV);
	// First-person arms and guns render at the default FOV whatever the player's FOV or scope zoom, and scaled toward
	// the eye so they don't clip into walls (UShieldbreakBodyAnimator marks them FirstPerson primitives).
	FirstPersonCamera->bEnableFirstPersonFieldOfView = true;
	FirstPersonCamera->FirstPersonFieldOfView = ShieldbreakSettings::DefaultFieldOfView;
	FirstPersonCamera->bEnableFirstPersonScale = true;
	FirstPersonCamera->FirstPersonScale = 0.6f;
	// The lens grade while scoped (weight follows the scope blend in Tick, 0 at the hip): glass colour fringing toward
	// the rim, a darker edge and a touch more contrast, so the zoomed view reads as looking through real optics.
	{
		FPostProcessSettings& Lens = FirstPersonCamera->PostProcessSettings;
		Lens.bOverride_SceneFringeIntensity = true;
		Lens.SceneFringeIntensity = 1.6f;
		Lens.bOverride_ChromaticAberrationStartOffset = true;
		Lens.ChromaticAberrationStartOffset = 0.45f;
		Lens.bOverride_VignetteIntensity = true;
		Lens.VignetteIntensity = 0.55f;
		Lens.bOverride_ColorContrast = true;
		Lens.ColorContrast = FVector4(1.08f, 1.08f, 1.08f, 1.f);
		Lens.bOverride_ColorSaturation = true;
		Lens.ColorSaturation = FVector4(1.06f, 1.06f, 1.06f, 1.f);
		FirstPersonCamera->PostProcessBlendWeight = 0.f;
	}

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> MaterialFinder(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	UStaticMesh* CubeAsset = CubeFinder.Succeeded() ? CubeFinder.Object : nullptr;
	UStaticMesh* SphereAsset = SphereFinder.Succeeded() ? SphereFinder.Object : nullptr;
	UStaticMesh* CylinderAsset = CylinderFinder.Succeeded() ? CylinderFinder.Object : nullptr;
	UMaterialInterface* BaseMaterial = MaterialFinder.Succeeded() ? MaterialFinder.Object : nullptr;

	auto SetupMesh = [&](UStaticMeshComponent* Component, UStaticMesh* Asset)
	{
		Component->SetupAttachment(GetCapsuleComponent());
		if (Asset)
		{
			Component->SetStaticMesh(Asset);
		}
		if (BaseMaterial)
		{
			Component->SetMaterial(0, BaseMaterial);
		}
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetGenerateOverlapEvents(false);
		Component->SetCanEverAffectNavigation(false);
	};

	// Body: cylinder 80 wide, 150 tall, feet at the capsule bottom.
	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BodyMesh"));
	SetupMesh(BodyMesh, CylinderAsset);
	BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, -17.f));
	BodyMesh->SetRelativeScale3D(FVector(0.75f, 0.75f, 1.5f));
	BodyMesh->SetOwnerNoSee(true);

	// Head: the headshot hitbox. Only weapon traces see it.
	HeadMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeadMesh"));
	SetupMesh(HeadMesh, SphereAsset);
	HeadMesh->SetRelativeLocation(FVector(0.f, 0.f, 72.f));
	HeadMesh->SetRelativeScale3D(FVector(0.42f));
	HeadMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HeadMesh->SetCollisionObjectType(ECC_WorldDynamic);
	HeadMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	HeadMesh->SetCollisionResponseToChannel(ECC_Weapon, ECR_Block);
	HeadMesh->SetOwnerNoSee(true);

	VisorMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("VisorMesh"));
	SetupMesh(VisorMesh, CubeAsset);
	VisorMesh->SetRelativeLocation(FVector(16.f, 0.f, 74.f));
	VisorMesh->SetRelativeScale3D(FVector(0.08f, 0.3f, 0.12f));
	VisorMesh->SetOwnerNoSee(true);

	AegisMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AegisMesh"));
	SetupMesh(AegisMesh, CubeAsset);
	// 110 wide x 170 tall, covering head to shins from the front. Collision is only switched on while
	// raised, and then only blocks weapon traces (explosives, melee and movement pass through).
	AegisMesh->SetRelativeLocation(FVector(55.f, 0.f, 15.f));
	AegisMesh->SetRelativeScale3D(FVector(0.04f, 1.1f, 1.7f));
	AegisMesh->SetOwnerNoSee(true);
	AegisMesh->SetVisibility(false);
	AegisMesh->SetCastShadow(false);
	AegisMesh->SetCollisionObjectType(ECC_WorldDynamic);
	AegisMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	AegisMesh->SetCollisionResponseToChannel(ECC_Weapon, ECR_Block);

	ShieldHealth = CreateDefaultSubobject<UShieldHealthComponent>(TEXT("ShieldHealth"));
	CreateDefaultSubobject<UShieldbreakCharacterAudio>(TEXT("ShieldAudio"));
	BodyAnimator = CreateDefaultSubobject<UShieldbreakBodyAnimator>(TEXT("BodyAnimator"));
	ShieldVisual = CreateDefaultSubobject<UShieldbreakShieldVisual>(TEXT("ShieldVisual"));

	// Mannequin placement (the mesh asset itself is assigned at runtime by BodyAnimator): feet on the
	// capsule bottom, facing +X. Set here so ACharacter caches it as the crouch base offset.
	GetMesh()->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -92.f), FRotator(0.f, -90.f, 0.f));
	// Bullets must reach the head hitbox sphere, not stop on the visual mesh.
	GetMesh()->SetCollisionResponseToChannel(ECC_Weapon, ECR_Ignore);

	PrimaryWeaponClass = AWeapon_BattleRifle::StaticClass();
	SecondaryWeaponClass = AWeapon_Sidearm::StaticClass();
	GrenadeClass = AShieldbreakGrenade::StaticClass();
}

void AShieldbreakCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AShieldbreakCharacter, Inventory);
	DOREPLIFETIME(AShieldbreakCharacter, CurrentWeapon);
	DOREPLIFETIME_CONDITION(AShieldbreakCharacter, GrenadeCount, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AShieldbreakCharacter, Equipment, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AShieldbreakCharacter, AegisHealth, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AShieldbreakCharacter, AegisUptime, COND_OwnerOnly);
	DOREPLIFETIME(AShieldbreakCharacter, bAegisRaised);
	DOREPLIFETIME(AShieldbreakCharacter, CamoEndServerTime);
	DOREPLIFETIME(AShieldbreakCharacter, CarriedObjective);
}

void AShieldbreakCharacter::BeginPlay()
{
	Super::BeginPlay();

	// With the mannequin in place the greybox pieces are hidden; HeadMesh stays as the (invisible) headshot hitbox.
	if (BodyAnimator && BodyAnimator->HasBodyArt())
	{
		BodyMesh->SetVisibility(false);
		VisorMesh->SetVisibility(false);
		HeadMesh->SetVisibility(false);

		// A replicated weapon can be equipped before the body art existed; move it to the hand now.
		if (CurrentWeapon)
		{
			CurrentWeapon->OnEquipped();
		}
	}

	TintMesh(VisorMesh, ShieldbreakCharacterPrivate::VisorColor, VisorMID);
	TintMesh(AegisMesh, ShieldbreakCharacterPrivate::AegisColor, AegisMID);
	// The color may have been applied before the mannequin existed; force a re-apply now.
	AppliedColor = FLinearColor(-1.f, -1.f, -1.f, -1.f);
	ApplyPlayerColor();

	OnCharacterMovementUpdated.AddDynamic(this, &AShieldbreakCharacter::HandleMovementUpdated);

	if (ShieldHealth)
	{
		ShieldHealth->OnDeath.AddDynamic(this, &AShieldbreakCharacter::HandleDeath);
		ShieldHealth->OnShieldChanged.AddDynamic(this, &AShieldbreakCharacter::HandleShieldChanged);
		ShieldHealth->OnHealthChanged.AddDynamic(this, &AShieldbreakCharacter::HandleHealthChanged);
		ShieldHealth->OnShieldImpact.AddDynamic(this, &AShieldbreakCharacter::HandleShieldImpactForZoom);
		ShieldHealth->OnBreakPulse.AddDynamic(this, &AShieldbreakCharacter::HandleBreakPulse);
		// The component broadcast its starting values in its own BeginPlay, before these bindings: seed them, or the
		// first hit after a spawn only records the value and never descopes.
		LastShieldValue = ShieldHealth->GetShield();
		LastHealthValue = ShieldHealth->GetHealth();
	}

	if (HasAuthority())
	{
		GrenadeCount = FMath::Clamp(StartingGrenades, 0, MaxGrenades);
		SpawnDefaultInventory();
	}
}

void AShieldbreakCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (HasAuthority())
	{
		DestroyInventory();
	}
	if (DeathCamera)
	{
		DeathCamera->Destroy();
		DeathCamera = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void AShieldbreakCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	ApplyPlayerColor();
}

void AShieldbreakCharacter::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();

	// Viewmodel vs third-person attachment depends on who controls us, which can arrive after the weapon.
	if (CurrentWeapon)
	{
		CurrentWeapon->OnEquipped();
	}
}

bool AShieldbreakCharacter::ShouldTakeDamage(float Damage, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) const
{
	if (!Super::ShouldTakeDamage(Damage, DamageEvent, EventInstigator, DamageCauser))
	{
		return false;
	}

	// Friendly fire off: teammates can't hurt each other, but your own grenades still hurt you.
	const AActor* Source = EventInstigator ? static_cast<const AActor*>(EventInstigator) : DamageCauser;
	if (Source && EventInstigator != GetController() && ShieldbreakTeams::AreTeammates(Source, this))
	{
		const AShieldbreakGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AShieldbreakGameMode>() : nullptr;
		return GameMode && GameMode->IsFriendlyFireEnabled();
	}
	return true;
}

void AShieldbreakCharacter::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();
	ApplyPlayerColor();
	// IsPlayerControlled() needs the PlayerState, so the viewmodel choice can change once it arrives.
	if (CurrentWeapon)
	{
		CurrentWeapon->OnEquipped();
	}
}

UShieldbreakMovementComponent* AShieldbreakCharacter::GetShieldbreakMovement() const
{
	return Cast<UShieldbreakMovementComponent>(GetCharacterMovement());
}

// ---- Inventory ----

void AShieldbreakCharacter::SpawnDefaultInventory()
{
	if (PrimaryWeaponClass)
	{
		GiveWeapon(PrimaryWeaponClass);
	}
	if (SecondaryWeaponClass)
	{
		GiveWeapon(SecondaryWeaponClass);
	}
}

void AShieldbreakCharacter::DestroyInventory()
{
	for (AShieldbreakWeapon* Weapon : Inventory)
	{
		if (IsValid(Weapon))
		{
			Weapon->Destroy();
		}
	}
	Inventory.Reset();
	CurrentWeapon = nullptr;
}

void AShieldbreakCharacter::GiveWeapon(TSubclassOf<AShieldbreakWeapon> WeaponClass)
{
	UWorld* World = GetWorld();
	if (!HasAuthority() || !World || !WeaponClass)
	{
		return;
	}

	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.Instigator = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AShieldbreakWeapon* NewWeapon = World->SpawnActor<AShieldbreakWeapon>(WeaponClass, GetActorLocation(), GetActorRotation(), Params);
	if (!NewWeapon)
	{
		UE_LOG(LogShieldbreak, Warning, TEXT("Failed to spawn weapon %s."), *GetNameSafe(WeaponClass.Get()));
		return;
	}
	NewWeapon->SetOwningCharacter(this);

	Inventory.RemoveAll([](const TObjectPtr<AShieldbreakWeapon>& Entry) { return !IsValid(Entry.Get()); });

	if (Inventory.Num() < 2)
	{
		Inventory.Add(NewWeapon);
		if (!CurrentWeapon)
		{
			EquipWeapon(NewWeapon);
		}
		else
		{
			NewWeapon->OnUnequipped();
		}
		return;
	}

	// Full: the new weapon replaces the one in hand.
	const int32 Slot = Inventory.IndexOfByKey(CurrentWeapon);
	AShieldbreakWeapon* Replaced = CurrentWeapon;
	Inventory[Slot == INDEX_NONE ? 0 : Slot] = NewWeapon;
	CurrentWeapon = nullptr;
	EquipWeapon(NewWeapon);
	if (IsValid(Replaced))
	{
		Replaced->Destroy();
	}
}

void AShieldbreakCharacter::EquipWeapon(AShieldbreakWeapon* Weapon)
{
	if (!HasAuthority() || !Weapon || Weapon == CurrentWeapon)
	{
		return;
	}

	CurrentWeapon = Weapon;
	RefreshEquippedVisuals();
	SetZoomed(false);
}

void AShieldbreakCharacter::OnRep_CurrentWeapon()
{
	RefreshEquippedVisuals();
	SetZoomed(false);
}

void AShieldbreakCharacter::RefreshEquippedVisuals()
{
	AShieldbreakWeapon* Previous = VisualEquippedWeapon.Get();
	if (Previous && Previous != CurrentWeapon)
	{
		Previous->OnUnequipped();
	}

	// Hide anything else we carry that this machine may have shown.
	for (AShieldbreakWeapon* Carried : Inventory)
	{
		if (IsValid(Carried) && Carried != CurrentWeapon)
		{
			Carried->SetActorHiddenInGame(true);
		}
	}

	if (CurrentWeapon)
	{
		CurrentWeapon->OnEquipped();
		// Swapping (not the first weapon of a life) brings the new gun up.
		if (Previous && Previous != CurrentWeapon)
		{
			PlayActionAnimation(EShieldbreakAction::Equip);
		}
	}
	VisualEquippedWeapon = CurrentWeapon;
}

void AShieldbreakCharacter::PlayActionAnimation(EShieldbreakAction Action, float Duration)
{
	if (BodyAnimator && GetNetMode() != NM_DedicatedServer)
	{
		BodyAnimator->PlayAction(Action, Duration);
	}
}

void AShieldbreakCharacter::MulticastPlayAction_Implementation(uint8 Action)
{
	// The controlling machine (the owning client, or the server for bots and the host) already played it on input.
	if (IsLocallyControlled() || Action > static_cast<uint8>(EShieldbreakAction::Equip))
	{
		return;
	}
	const EShieldbreakAction Typed = static_cast<EShieldbreakAction>(Action);
	const float Duration = Typed == EShieldbreakAction::Reload && CurrentWeapon ? CurrentWeapon->GetStats().ReloadTime : 0.f;
	PlayActionAnimation(Typed, Duration);
}

AShieldbreakWeapon* AShieldbreakCharacter::GetHolsteredWeapon() const
{
	for (AShieldbreakWeapon* Carried : Inventory)
	{
		if (IsValid(Carried) && Carried != CurrentWeapon)
		{
			return Carried;
		}
	}
	return nullptr;
}

void AShieldbreakCharacter::AddGrenades(int32 Count)
{
	if (HasAuthority())
	{
		GrenadeCount = FMath::Clamp(GrenadeCount + Count, 0, MaxGrenades);
	}
}

// ---- Queries ----

bool AShieldbreakCharacter::IsAlive() const
{
	return ShieldHealth && !ShieldHealth->IsDead();
}

FVector AShieldbreakCharacter::GetAimOrigin() const
{
	return GetPawnViewLocation();
}

FRotator AShieldbreakCharacter::GetAimRotation() const
{
	if (IsLocallyControlled() && Controller)
	{
		return Controller->GetControlRotation();
	}
	return GetBaseAimRotation();
}

float AShieldbreakCharacter::GetSpreadMultiplier() const
{
	float Multiplier = 1.f;
	const UShieldbreakMovementComponent* Movement = GetShieldbreakMovement();
	if (Movement)
	{
		if (Movement->IsMomentumCarrying())
		{
			Multiplier *= 1.75f;
		}
		else if (Movement->IsFalling())
		{
			Multiplier *= 1.3f;
		}
	}
	if (bIsCrouched)
	{
		Multiplier *= 0.75f;
	}
	if (bZoomed)
	{
		Multiplier *= 0.5f;
	}
	return Multiplier;
}

FLinearColor AShieldbreakCharacter::GetPlayerColor() const
{
	if (const AShieldbreakPlayerState* SBState = GetPlayerState<AShieldbreakPlayerState>())
	{
		return SBState->GetPlayerColor();
	}
	return FLinearColor(0.6f, 0.6f, 0.6f);
}

// ---- Visuals ----

void AShieldbreakCharacter::TintMesh(UStaticMeshComponent* MeshComponent, const FLinearColor& Color, TObjectPtr<UMaterialInstanceDynamic>& OutMID)
{
	if (!MeshComponent)
	{
		return;
	}
	if (!OutMID)
	{
		OutMID = MeshComponent->CreateDynamicMaterialInstance(0);
	}
	if (OutMID)
	{
		OutMID->SetVectorParameterValue(TEXT("Color"), Color);
	}
}

void AShieldbreakCharacter::ApplyPlayerColor()
{
	// A dead body is unpossessed and loses its PlayerState: keep the team color it died in rather than going grey.
	const bool bArmoredNow = BodyAnimator && BodyAnimator->HasArmor();
	if (!GetPlayerState() && AppliedColor.A >= 0.f && bArmoredNow == bAppliedArmored)
	{
		return;
	}
	const FLinearColor Color = GetPlayerState() || AppliedColor.A < 0.f ? GetPlayerColor() : AppliedColor;
	if (Color.Equals(AppliedColor) && bArmoredNow == bAppliedArmored)
	{
		return;
	}
	AppliedColor = Color;
	bAppliedArmored = bArmoredNow;
	TintMesh(BodyMesh, Color, BodyMID);
	TintMesh(HeadMesh, Color * 0.8f, HeadMID);

	// Mannequin (M_Mannequin, both slots): TeamColor is the armor base, EmissiveColor* the glowing strips.
	const bool bArmored = BodyAnimator && BodyAnimator->HasArmor();
	if (bArmored)
	{
		BodyAnimator->SetArmorColor(Color);
	}
	USkeletalMeshComponent* Body = GetMesh();
	if (!Body || !Body->GetSkeletalMeshAsset())
	{
		return;
	}
	if (bArmored && ShieldbreakCharacterPrivate::CVarArmorSuit.GetValueOnGameThread() != 0)
	{
		// Under the armor the mannequin is a plain matte suit in our own polymer material. M_Mannequin's gloves stayed
		// white whatever its brightness, clear-coat and tint parameters were set to (desktop shots after3 and after4),
		// so it is swapped out rather than tuned. The first-person arms copy the body's materials, so they match.
		UMaterialInterface* Suit = ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Materials/MI_SBC_Polymer.MI_SBC_Polymer"));
		Suit = Suit ? Suit : ShieldbreakArt::Load<UMaterialInterface>(TEXT("/Game/Shieldbreak/Art/Materials/MI_SB_Polymer.MI_SB_Polymer"));
		if (Suit)
		{
			for (int32 Slot = 0; Slot < Body->GetNumMaterials(); ++Slot)
			{
				Body->SetMaterial(Slot, Suit);
			}
			return;
		}
	}
	static const FName GlowParameters[] = { TEXT("EmissiveColor"), TEXT("EmissiveColor2"), TEXT("EmissiveColor3") };
	for (int32 Slot = 0; Slot < Body->GetNumMaterials(); ++Slot)
	{
		if (UMaterialInstanceDynamic* MID = Body->CreateDynamicMaterialInstance(Slot))
		{
			MID->SetVectorParameterValue(TEXT("TeamColor"), bArmored ? ShieldbreakCharacterPrivate::UndersuitColor : Color);
			for (const FName& Parameter : GlowParameters)
			{
				MID->SetVectorParameterValue(Parameter, Color * 4.f);
			}
		}
	}
}

void AShieldbreakCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// The PlayerState color can replicate after the pawn; cheap to re-check.
	ApplyPlayerColor();

	// On a client, who controls this pawn, the body mesh and the weapon art can arrive in any order, and the owning
	// client could end up seeing the hand-attached gun through its own camera (sideways across the screen). Re-attach
	// whenever the right layout changes.
	if (CurrentWeapon && !CurrentWeapon->IsHidden() && CurrentWeapon->NeedsReattach())
	{
		CurrentWeapon->OnEquipped();
	}

	if (bDeathHandled)
	{
		UpdateDeathCamera(DeltaSeconds);
	}

	const bool bLocalPlayerView = Controller && Controller->IsLocalPlayerController();
	if (bLocalPlayerView)
	{
		UpdateAimAssist(DeltaSeconds);
		if (!bDeathHandled) { UpdateCrouchCamera(DeltaSeconds); }
	}
	if (!bLocalPlayerView && FirstPersonCamera && !bDeathHandled)
	{
		// Remote characters and bots: pitch the camera (and the weapon attached to it) to the aim.
		FRotator Relative = FirstPersonCamera->GetRelativeRotation();
		Relative.Pitch = FRotator::NormalizeAxis(GetBaseAimRotation().Pitch);
		Relative.Yaw = 0.f;
		Relative.Roll = 0.f;
		FirstPersonCamera->SetRelativeRotation(Relative);
	}

	// Aegis uptime drains on the server while raised; out of time or strength drops the barrier for good.
	if (HasAuthority() && bAegisRaised)
	{
		AegisUptime = FMath::Max(0.f, AegisUptime - DeltaSeconds);
		if (AegisUptime <= 0.f || AegisHealth <= 0.f || !IsAlive())
		{
			SetAegisRaisedInternal(false);
			if (AegisUptime <= 0.f || AegisHealth <= 0.f)
			{
				Equipment = EShieldbreakEquipment::None;
			}
		}
	}

	UpdateCamoVisuals();

	if (bLocalPlayerView && FirstPersonCamera)
	{
		const float ZoomFOV = (bZoomed && CurrentWeapon)
			? (ZoomLevel >= 2 && CurrentWeapon->GetStats().ZoomFOV2 > 0.f ? CurrentWeapon->GetStats().ZoomFOV2 : CurrentWeapon->GetStats().ZoomFOV) : 0.f;
		ScopeBlend = FMath::FInterpConstantTo(ScopeBlend, ZoomFOV > 0.f ? 1.f : 0.f, DeltaSeconds, 1.f / 0.12f);
		const bool bOptic = CurrentWeapon && CurrentWeapon->GetStats().Scope != EShieldbreakScope::None;
		FirstPersonCamera->PostProcessBlendWeight = bOptic && IsLocallyControlled()
			? ScopeBlend * FMath::Clamp(ShieldbreakCharacterPrivate::CVarScopeGrade.GetValueOnGameThread(), 0.f, 1.f) : 0.f;
		// Hip-fire FOV is the player's setting (DefaultFOV for bots' and spectators' views); scopes keep their zoom.
		// Sprinting and sliding widen the hip-fire view a little, for a sense of speed (the first-person gun keeps its own FOV).
		const UShieldbreakMovementComponent* Move = GetShieldbreakMovement();
		const float MotionTarget = ZoomFOV > 0.f || !Move || bDeathHandled ? 0.f
			: (Move->IsSliding() ? ShieldbreakCharacterPrivate::SlideFOVBoost : (Move->IsSprinting() ? ShieldbreakCharacterPrivate::SprintFOVBoost : 0.f))
				* FMath::Clamp(ShieldbreakCharacterPrivate::CVarMotionFOV.GetValueOnGameThread(), 0.f, 3.f);
		MotionFOV = FMath::FInterpTo(MotionFOV, MotionTarget, DeltaSeconds, MotionTarget > MotionFOV ? 5.f : 3.5f);
		const float TargetFOV = ZoomFOV > 0.f ? ZoomFOV : (IsLocallyControlled() ? ShieldbreakSettings::GetFieldOfView() : DefaultFOV) + MotionFOV;
		FirstPersonCamera->SetFieldOfView(FMath::FInterpTo(FirstPersonCamera->FieldOfView, TargetFOV, DeltaSeconds, ShieldbreakCharacterPrivate::ZoomInterpSpeed));
	}
}

// ---- Input ----

void AShieldbreakCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	bSkipStepCheck = true;
	if (IsLocallyControlled() && IsPlayerControlled())
	{
		CrouchCameraOffset += ScaledHalfHeightAdjust;
		UpdateCrouchCamera(0.f);
	}
}

void AShieldbreakCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	bSkipStepCheck = true;
	if (IsLocallyControlled() && IsPlayerControlled())
	{
		CrouchCameraOffset -= ScaledHalfHeightAdjust;
		UpdateCrouchCamera(0.f);
	}
}

void AShieldbreakCharacter::UpdateCrouchCamera(float DeltaSeconds)
{
	if (!FirstPersonCamera || !GetWorld() || bDeathHandled) { return; }
	// Compensate the capsule's immediate height change, then settle visually.
	// Movement/collision and saved-move prediction still take effect immediately.
	const float Dt = FMath::Max(0.f, DeltaSeconds);
	CrouchCameraOffset *= FMath::Exp(-18.f * Dt);
	if (FMath::Abs(CrouchCameraOffset) < 0.01f) { CrouchCameraOffset = 0.f; }
	StepCameraOffset *= FMath::Exp(-ShieldbreakCharacterPrivate::StepCameraSettleRate * Dt);
	if (FMath::Abs(StepCameraOffset) < 0.01f) { StepCameraOffset = 0.f; }
	// Landing dip: drops to LandDipDepth at LandDipTime and eases back up ((t/T) e^(1 - t/T)).
	LandCameraOffset = 0.f;
	if (LandDipDepth > 0.f)
	{
		const float Since = GetWorld()->GetTimeSeconds() - LandDipStart;
		const float X = Since / ShieldbreakCharacterPrivate::LandDipTime;
		if (Since >= 0.f && X < 9.f) { LandCameraOffset = -LandDipDepth * X * FMath::Exp(1.f - X); }
		else if (X >= 9.f) { LandDipDepth = 0.f; }
	}
	// Crouch callbacks execute inside the capsule's deferred movement scope.
	// A normal MoveComponent-based setter converts against its old transform
	// and loses this compensation. Match ACharacter's mesh-offset handling;
	// the enclosing movement scope updates the attached camera afterward.
	ApplyCameraHeight(DeltaSeconds <= 0.f);
}

void AShieldbreakCharacter::ApplyCameraHeight(bool bInsideMovementScope)
{
	if (!FirstPersonCamera || !GetWorld()) { return; }
	const float Offset = CrouchCameraOffset + StepCameraOffset + LandCameraOffset;
	FVector Relative = FirstPersonCamera->GetRelativeLocation();
	Relative.Z = BaseEyeHeight + Offset;
	if (!FMath::IsNearlyZero(Offset))
	{
		const FVector Start = GetActorLocation() + FVector(0.f, 0.f, BaseEyeHeight);
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakCrouchCamera), false, this);
		if (GetWorld()->SweepSingleByObjectType(Hit, Start, Start + FVector(0.f, 0.f, Offset), FQuat::Identity,
			FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(6.f), Params))
		{
			Relative.Z = Hit.bStartPenetrating ? BaseEyeHeight : Hit.Location.Z - GetActorLocation().Z;
		}
	}
	if (bInsideMovementScope)
	{
		FirstPersonCamera->GetRelativeLocation_DirectMutable() = Relative;
	}
	else { FirstPersonCamera->SetRelativeLocation(Relative); }
}

void AShieldbreakCharacter::HandleMovementUpdated(float DeltaSeconds, FVector OldLocation, FVector OldVelocity)
{
	using namespace ShieldbreakCharacterPrivate;
	const UCharacterMovementComponent* Movement = GetCharacterMovement();
	// Replayed moves after a server correction re-run old steps; the eye already rode over those.
	if (!Movement || bClientUpdating)
	{
		return;
	}
	const bool bGrounded = Movement->IsMovingOnGround();
	const bool bCheck = bGrounded && bWasGroundedForStep && !bSkipStepCheck;
	bWasGroundedForStep = bGrounded;
	bSkipStepCheck = false;
	// The slope of the floor actually under the feet (the surface's own normal, not the capsule's contact normal, which
	// tilts while the capsule rides a curb's edge).
	float FloorRisePerRun = 0.f;
	if (bGrounded && Movement->CurrentFloor.bBlockingHit)
	{
		const float Nz = static_cast<float>(FMath::Clamp(Movement->CurrentFloor.HitResult.ImpactNormal.Z, 0.f, 1.f));
		FloorRisePerRun = Nz > KINDA_SMALL_NUMBER ? FMath::Min(FMath::Sqrt(FMath::Max(0.f, 1.f - Nz * Nz)) / Nz, MaxFloorRisePerRun)
			: MaxFloorRisePerRun;
	}
	const float SlopeRisePerRun = FMath::Max(FloorRisePerRun, LastFloorRisePerRun);
	LastFloorRisePerRun = FloorRisePerRun;
	if (!bCheck || bDeathHandled || !IsLocallyControlled() || !IsPlayerControlled() || CVarStepSmoothing.GetValueOnGameThread() == 0)
	{
		return;
	}

	const FVector NewLocation = GetActorLocation();
	const float Rise = static_cast<float>(NewLocation.Z - OldLocation.Z);
	const float Across = static_cast<float>(FVector::Dist2D(NewLocation, OldLocation));
	// A slope accounts for at most Across x its own rise per run; whatever the capsule rose or dropped beyond that was a
	// step. This used to be one fixed slope for every floor (rise > 1.05 x run), which was frame-rate dependent: at
	// 30-60 FPS a frame runs 15-20 cm, so a 19 cm step-up frame passed as a "slope" and the eye snapped; at 144 FPS the
	// capsule rides up the curb's edge over several short frames and most of them passed as well (eye trail 8 cm of 30).
	// Judged against the real floor, every frame of a step-up counts and only the slope's own rise is left to the capsule.
	// Rises over the step height are teleports, respawns or corrections and are never smoothed.
	const float SlopeRise = Across * (SlopeRisePerRun + StepSlopeSlack) + 0.5f;
	if (FMath::Abs(Rise) > SlopeRise && FMath::Abs(Rise) <= Movement->MaxStepHeight + 5.f)
	{
		const float StepPart = Rise - FMath::Sign(Rise) * SlopeRise;
		StepCameraOffset = FMath::Clamp(StepCameraOffset - StepPart, -MaxStepCameraOffset, MaxStepCameraOffset);
		ApplyCameraHeight(false);
	}
}

void AShieldbreakCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	UShieldbreakInputSet* Inputs = UShieldbreakInputSet::Get();
	if (!EnhancedInput || !Inputs)
	{
		UE_LOG(LogShieldbreak, Error, TEXT("Character input setup failed: no EnhancedInputComponent."));
		return;
	}

	EnhancedInput->BindAction(Inputs->Move, ETriggerEvent::Triggered, this, &AShieldbreakCharacter::Input_Move);
	EnhancedInput->BindAction(Inputs->Look, ETriggerEvent::Triggered, this, &AShieldbreakCharacter::Input_Look);
	EnhancedInput->BindAction(Inputs->LookGamepad, ETriggerEvent::Triggered, this, &AShieldbreakCharacter::Input_LookGamepad);
	EnhancedInput->BindAction(Inputs->Jump, ETriggerEvent::Started, this, &AShieldbreakCharacter::Input_JumpStarted);
	EnhancedInput->BindAction(Inputs->Jump, ETriggerEvent::Completed, this, &AShieldbreakCharacter::Input_JumpCompleted);
	EnhancedInput->BindAction(Inputs->Fire, ETriggerEvent::Started, this, &AShieldbreakCharacter::Input_FireStarted);
	EnhancedInput->BindAction(Inputs->Fire, ETriggerEvent::Completed, this, &AShieldbreakCharacter::Input_FireCompleted);
	EnhancedInput->BindAction(Inputs->Zoom, ETriggerEvent::Started, this, &AShieldbreakCharacter::Input_Zoom);
	EnhancedInput->BindAction(Inputs->Equipment, ETriggerEvent::Started, this, &AShieldbreakCharacter::Input_EquipmentStarted);
	EnhancedInput->BindAction(Inputs->Equipment, ETriggerEvent::Completed, this, &AShieldbreakCharacter::Input_EquipmentCompleted);
	EnhancedInput->BindAction(Inputs->Melee, ETriggerEvent::Started, this, &AShieldbreakCharacter::Input_Melee);
	EnhancedInput->BindAction(Inputs->Grenade, ETriggerEvent::Started, this, &AShieldbreakCharacter::Input_Grenade);
	EnhancedInput->BindAction(Inputs->ReloadVent, ETriggerEvent::Started, this, &AShieldbreakCharacter::Input_ReloadVent);
	EnhancedInput->BindAction(Inputs->SwapWeapon, ETriggerEvent::Started, this, &AShieldbreakCharacter::Input_Swap);
	EnhancedInput->BindAction(Inputs->Interact, ETriggerEvent::Started, this, &AShieldbreakCharacter::Input_Interact);
	EnhancedInput->BindAction(Inputs->Sprint, ETriggerEvent::Started, this, &AShieldbreakCharacter::Input_SprintStarted);
	EnhancedInput->BindAction(Inputs->Sprint, ETriggerEvent::Completed, this, &AShieldbreakCharacter::Input_SprintCompleted);
	EnhancedInput->BindAction(Inputs->CrouchSlide, ETriggerEvent::Started, this, &AShieldbreakCharacter::Input_CrouchStarted);
	EnhancedInput->BindAction(Inputs->CrouchSlide, ETriggerEvent::Completed, this, &AShieldbreakCharacter::Input_CrouchCompleted);
}

void AShieldbreakCharacter::Input_Move(const FInputActionValue& Value)
{
	if (!IsAlive() || !Controller)
	{
		return;
	}
	const FVector2D Axis = Value.Get<FVector2D>();
	const FRotator YawRotation(0.f, Controller->GetControlRotation().Yaw, 0.f);
	AddMovementInput(FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X), Axis.Y);
	AddMovementInput(FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y), Axis.X);
}

void AShieldbreakCharacter::Input_Look(const FInputActionValue& Value)
{
	if (!Value.Get<FVector2D>().IsNearlyZero())
	{
		NotifyMouseLook();
	}
	// Aim assist slowdown, lighter than on a controller: the mouse drags while the crosshair is on an enemy.
	const FVector2D Axis = Value.Get<FVector2D>() * FMath::Lerp(1.f, ShieldbreakCharacterPrivate::AimAssistMouseFriction, AimAssistStrength);
	// Zoomed aim is slower so the scope stays usable.
	const float Scale = GetZoomLookScale() * ShieldbreakSettings::GetSensitivity();
	AddControllerYawInput(Axis.X * Scale);
	AddControllerPitchInput((ShieldbreakSettings::GetInvertLook() ? Axis.Y : -Axis.Y) * Scale);
}

void AShieldbreakCharacter::Input_LookGamepad(const FInputActionValue& Value)
{
	// The value arrives with the dead zone taken out and scaled by frame time. Once the stick has the view any movement
	// counts; taking it from the mouse needs a real push.
	const FVector2D Stick = Value.Get<FVector2D>();
	const double FrameTime = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.0;
	if (!Stick.IsNearlyZero() && (IsUsingGamepadLook() || Stick.Size() >= ShieldbreakCharacterPrivate::StickTakeoverRate * FrameTime))
	{
		NotifyGamepadLook();
	}
	// Aim assist friction: the stick turns slower while the crosshair is on or near an enemy.
	const FVector2D Axis = Stick * FMath::Lerp(1.f, ShieldbreakCharacterPrivate::AimAssistFriction, AimAssistStrength);
	const float Scale = GetZoomLookScale() * ShieldbreakSettings::GetSensitivity();
	AddControllerYawInput(Axis.X * Scale);
	AddControllerPitchInput((ShieldbreakSettings::GetInvertLook() ? Axis.Y : -Axis.Y) * Scale);
}

void AShieldbreakCharacter::NotifyGamepadLook()
{
	if (const UWorld* World = GetWorld())
	{
		LastGamepadLookTime = World->GetTimeSeconds();
	}
}

void AShieldbreakCharacter::NotifyMouseLook()
{
	if (const UWorld* World = GetWorld())
	{
		LastMouseLookTime = World->GetTimeSeconds();
	}
}

bool AShieldbreakCharacter::IsAimAssistEnabled() const
{
	return IsPlayerControlled() && ShieldbreakCharacterPrivate::CVarAimAssist.GetValueOnGameThread() != 0 && ShieldbreakSettings::GetAimAssist();
}

bool AShieldbreakCharacter::IsUsingGamepadLook() const
{
	// Whichever moved the view last, however long ago: picking up the mouse switches at once, and holding the stick still
	// to line up a shot doesn't.
	return LastGamepadLookTime > LastMouseLookTime;
}

float AShieldbreakCharacter::GetZoomLookScale() const
{
	if (!bZoomed)
	{
		return 1.f;
	}
	float Scale = ShieldbreakCharacterPrivate::ZoomLookScale;
	if (ZoomLevel >= 2 && CurrentWeapon && CurrentWeapon->GetStats().ZoomFOV > 0.f && CurrentWeapon->GetStats().ZoomFOV2 > 0.f)
	{
		// The same hand movement crosses the same share of the screen in both zooms.
		Scale *= CurrentWeapon->GetStats().ZoomFOV2 / CurrentWeapon->GetStats().ZoomFOV;
	}
	return Scale;
}

void AShieldbreakCharacter::UpdateAimAssist(float DeltaSeconds)
{
	using namespace ShieldbreakCharacterPrivate;
	AimAssistStrength = 0.f;
	const TWeakObjectPtr<const AShieldbreakCharacter> LastTarget = AimAssistTarget;
	AimAssistTarget = nullptr;
	UWorld* World = GetWorld();
	if (!World || !Controller || !IsAlive() || !IsAimAssistEnabled())
	{
		return;
	}

	// The enemy closest to the crosshair, measured as an angle against a cone about a body's width wide at their range.
	const FVector Eye = GetAimOrigin();
	const FRotator View = Controller->GetControlRotation();
	const FVector Forward = View.Vector();
	const float MaxRange = CurrentWeapon ? FMath::Min(CurrentWeapon->GetStats().Range, AimAssistMaxRange) : AimAssistMaxRange;
	const AShieldbreakCharacter* Best = nullptr;
	FVector BestPoint = FVector::ZeroVector;
	float BestScore = 1.f;
	for (TActorIterator<AShieldbreakCharacter> It(World); It; ++It)
	{
		const AShieldbreakCharacter* Other = *It;
		if (Other == this || !Other->IsAlive() || Other->IsHidden() || ShieldbreakTeams::AreTeammates(this, Other))
		{
			continue;
		}
		// The point on the body (hips to head) nearest the crosshair, so the assist helps side to side without
		// dragging a headshot down to the chest.
		const FVector Center = Other->GetActorLocation();
		const FVector Hips = Center - FVector(0.f, 0.f, 30.f);
		const FVector Head = Other->GetHeadMesh() ? Other->GetHeadMesh()->GetComponentLocation() : Center + FVector(0.f, 0.f, 72.f);
		FVector OnRay, Chest;
		FMath::SegmentDistToSegmentSafe(Eye, Eye + Forward * MaxRange, Hips, Head, OnRay, Chest);
		const FVector ToTarget = Chest - Eye;
		const float Distance = static_cast<float>(ToTarget.Size());
		if (Distance < 1.f || Distance > MaxRange)
		{
			continue;
		}
		const float Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(ToTarget / Distance, Forward)), -1.f, 1.f)));
		const float Cone = FMath::Max(FMath::RadiansToDegrees(FMath::Atan2(AimAssistRadius, Distance)), AimAssistMinConeDegrees * (bZoomed ? 0.5f : 1.f));
		const float Score = Angle / Cone; // < 1 inside the cone
		if (Score >= BestScore)
		{
			continue;
		}
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakAimAssist), false, this);
		Params.AddIgnoredActor(Other);
		if (World->LineTraceSingleByChannel(Hit, Eye, Chest, ECC_Visibility, Params))
		{
			continue;
		}
		Best = Other;
		BestPoint = Chest;
		BestScore = Score;
	}
	if (!Best)
	{
		return;
	}
	const float Tuning = FMath::Clamp(CVarAimAssistScale.GetValueOnGameThread(), 0.f, 1.5f);
	AimAssistStrength = FMath::Clamp((1.f - BestScore) * AimAssistRamp * Tuning, 0.f, 1.f);

	// How far the enemy moved across the view since last frame (their movement and the player's own strafing).
	const FRotator CenterAim = (Best->GetActorLocation() - Eye).Rotation();
	const FRotator Moved = LastTarget.Get() == Best ? (CenterAim - AimAssistTargetAim).GetNormalized() : FRotator::ZeroRotator;
	AimAssistTarget = Best;
	AimAssistTargetAim = CenterAim;

	// Follow and pull, mouse and controller alike (lighter on the mouse), but only while the player is aiming or
	// moving: the view never moves for a player who isn't touching the controls.
	const bool bGamepad = IsUsingGamepadLook();
	const float LastLook = FMath::Max(LastGamepadLookTime, LastMouseLookTime);
	const bool bActive = GetLastMovementInputVector().SizeSquared() > 0.01f || World->GetTimeSeconds() - LastLook < AimAssistActiveTime;
	if (bActive)
	{
		FRotator NewView = View;
		// A jump of several degrees in one frame is a teleport or a hitch, not a strafe.
		if (FMath::Abs(Moved.Yaw) < 8.f && FMath::Abs(Moved.Pitch) < 8.f)
		{
			const float Follow = FMath::Min((bGamepad ? AimAssistFollow : AimAssistMouseFollow) * AimAssistStrength * FMath::Max(1.f, Tuning), 1.f);
			NewView.Yaw += Moved.Yaw * Follow;
			NewView.Pitch += Moved.Pitch * Follow;
		}
		const FRotator Delta = ((BestPoint - Eye).Rotation() - NewView).GetNormalized();
		const float Step = (bGamepad ? AimAssistPullDegreesPerSecond : AimAssistMousePullDegreesPerSecond) * AimAssistStrength * FMath::Max(1.f, Tuning) * DeltaSeconds;
		NewView.Yaw += FMath::Clamp(Delta.Yaw, -Step, Step);
		NewView.Pitch += FMath::Clamp(Delta.Pitch, -Step, Step);
		Controller->SetControlRotation(NewView);
	}
}

void AShieldbreakCharacter::Input_JumpStarted() { PressJump(); }
void AShieldbreakCharacter::Input_JumpCompleted() { ReleaseJump(); }

void AShieldbreakCharacter::PressJump()
{
	// Crouched on the ground: start charging a Power Jump (launches on release). Otherwise jump instantly.
	UShieldbreakMovementComponent* Movement = GetShieldbreakMovement();
	if (Movement && bIsCrouched && Movement->MovementMode == MOVE_Walking && !Movement->IsSliding())
	{
		Movement->SetChargingPowerJump(true);
		return;
	}
	// In the air (and past the coyote window) the press can't jump now; keep it for the landing.
	JumpBufferedUntil = (Movement && Movement->IsFalling() && !Movement->HasCoyoteTime() && GetWorld())
		? GetWorld()->GetTimeSeconds() + ShieldbreakCharacterPrivate::JumpBufferTime : -1.f;
	Jump();
}

void AShieldbreakCharacter::ReleaseJump()
{
	if (UShieldbreakMovementComponent* Movement = GetShieldbreakMovement())
	{
		Movement->SetChargingPowerJump(false);
	}
	StopJumping();
}

void AShieldbreakCharacter::OnJumped_Implementation()
{
	Super::OnJumped_Implementation();
	if (UShieldbreakMovementComponent* Movement = GetShieldbreakMovement())
	{
		Movement->ConsumeCoyoteTime();
	}
}

void AShieldbreakCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	// The local player's eye dips with the landing (Landed runs before the velocity is zeroed). Replays skip it.
	if (IsLocallyControlled() && IsPlayerControlled() && !bClientUpdating && GetWorld())
	{
		const float Fall = static_cast<float>(-GetVelocity().Z);
		if (Fall > 350.f)
		{
			LandDipStart = GetWorld()->GetTimeSeconds();
			LandDipDepth = FMath::Clamp((Fall - 250.f) * 0.006f, 0.f, 7.f) * FMath::Clamp(ShieldbreakCharacterPrivate::CVarLandDip.GetValueOnGameThread(), 0.f, 3.f);
		}
	}
	// A jump pressed just before touchdown goes off on landing. The engine calls Landed() before it switches to
	// walking, and that switch (ACharacter::OnMovementModeChanged) resets jump input, so the Jump() itself waits for
	// OnMovementModeChanged below. Physics clears jump input before it moves, so the press then carries into the next
	// move and is predicted and replicated like any other jump.
	const UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (JumpBufferedUntil >= 0.f && GetWorld() && Movement && !bClientUpdating)
	{
		bJumpOnLandPending = GetWorld()->GetTimeSeconds() <= JumpBufferedUntil && IsAlive();
		JumpBufferedUntil = -1.f;
	}
}

void AShieldbreakCharacter::OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode)
{
	Super::OnMovementModeChanged(PrevMovementMode, PreviousCustomMode);
	if (bJumpOnLandPending)
	{
		const UCharacterMovementComponent* Movement = GetCharacterMovement();
		if (Movement && Movement->IsMovingOnGround())
		{
			bJumpOnLandPending = false;
			Jump();
		}
		else if (!Movement || !Movement->IsFalling())
		{
			bJumpOnLandPending = false;
		}
	}
}

bool AShieldbreakCharacter::CanJumpInternal_Implementation() const
{
	// Unlike the default, jumping is allowed while crouched (and so out of a slide). A ledge just walked off still
	// counts as ground for UShieldbreakMovementComponent::CoyoteTime (the engine has already counted that fall as
	// this jump, so JumpCurrentCount is 1 here).
	if (!IsAlive())
	{
		return false;
	}
	if (JumpIsAllowedInternal())
	{
		return true;
	}
	const UShieldbreakMovementComponent* Movement = GetShieldbreakMovement();
	return Movement && Movement->HasCoyoteTime() && Movement->IsJumpAllowed() && JumpCurrentCount <= 1 && !bWasJumping;
}

void AShieldbreakCharacter::Input_FireStarted() { StartFire(); }
void AShieldbreakCharacter::Input_FireCompleted() { StopFire(); }
void AShieldbreakCharacter::Input_Zoom() { ToggleZoom(); }
void AShieldbreakCharacter::Input_EquipmentStarted() { SetUsingEquipment(true); }
void AShieldbreakCharacter::Input_EquipmentCompleted() { SetUsingEquipment(false); }
void AShieldbreakCharacter::Input_Melee() { Melee(); }
void AShieldbreakCharacter::Input_Grenade() { ThrowGrenade(); }
void AShieldbreakCharacter::Input_ReloadVent() { ReloadOrVent(); }
void AShieldbreakCharacter::Input_Swap() { SwapWeapon(); }
void AShieldbreakCharacter::Input_Interact() { Interact(); }
void AShieldbreakCharacter::Input_SprintStarted() { SetSprinting(true); }
void AShieldbreakCharacter::Input_SprintCompleted() { SetSprinting(false); }
void AShieldbreakCharacter::Input_CrouchStarted() { StartCrouchOrSlide(); }
void AShieldbreakCharacter::Input_CrouchCompleted() { StopCrouchOrSlide(); }

// ---- Actions ----

void AShieldbreakCharacter::StartFire()
{
	if (!IsAlive() || !CurrentWeapon || bAegisRaised || !CanFireWhileCarrying() || IsThrowingGrenade())
	{
		return;
	}
	SetSprinting(false);
	CurrentWeapon->StartFire();
}

void AShieldbreakCharacter::StopFire()
{
	if (CurrentWeapon)
	{
		CurrentWeapon->StopFire();
	}
}

void AShieldbreakCharacter::SetSprinting(bool bSprint)
{
	if (UShieldbreakMovementComponent* Movement = GetShieldbreakMovement())
	{
		Movement->SetSprinting(bSprint && IsAlive());
	}
}

void AShieldbreakCharacter::SetUsingEquipment(bool bUse)
{
	if (bUse && (!IsAlive() || Equipment == EShieldbreakEquipment::None))
	{
		return;
	}
	if (bUse)
	{
		// Raising the barrier means you stop shooting.
		StopFire();
		SetSprinting(false);
	}
	ServerSetUsingEquipment(bUse);
}

void AShieldbreakCharacter::ServerSetUsingEquipment_Implementation(bool bUse)
{
	if (Equipment == EShieldbreakEquipment::Aegis)
	{
		SetAegisRaisedInternal(bUse && IsAlive() && AegisHealth > 0.f && AegisUptime > 0.f);
	}
}

void AShieldbreakCharacter::SetZoomed(bool bZoom)
{
	bZoomed = bZoom && IsAlive() && CurrentWeapon && CurrentWeapon->GetStats().ZoomFOV > 0.f;
	ZoomLevel = bZoomed ? FMath::Max(ZoomLevel, 1) : 0;
}

void AShieldbreakCharacter::ToggleZoom()
{
	// Hip -> zoom -> (second zoom, on weapons that have one) -> hip.
	if (bZoomed && ZoomLevel == 1 && CurrentWeapon && CurrentWeapon->GetStats().ZoomFOV2 > 0.f)
	{
		ZoomLevel = 2;
		return;
	}
	SetZoomed(!bZoomed);
}

void AShieldbreakCharacter::StartCrouchOrSlide()
{
	if (IsAlive())
	{
		Crouch();
	}
}

void AShieldbreakCharacter::StopCrouchOrSlide()
{
	UnCrouch();
}

void AShieldbreakCharacter::ReloadOrVent()
{
	if (!IsAlive())
	{
		return;
	}
	if (ShieldHealth && ShieldHealth->GetVentMarkerPosition() >= 0.f)
	{
		ShieldHealth->TryVent();
		return;
	}
	if (CurrentWeapon)
	{
		CurrentWeapon->StartReload();
	}
}

void AShieldbreakCharacter::Melee()
{
	if (!IsAlive())
	{
		return;
	}

	// Break Pulse is checked on every melee press, even during the melee cooldown.
	if (ShieldHealth)
	{
		ShieldHealth->TryBreakPulse();
	}

	const UWorld* World = GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.f;
	if (Now - LastLocalMeleeTime < MeleeCooldown)
	{
		return;
	}
	LastLocalMeleeTime = Now;
	SetSprinting(false);
	PlayActionAnimation(EShieldbreakAction::Melee);
	if (IsPlayerControlled())
	{
		FShieldbreakSFX::Play2D(this, EShieldbreakSound::Melee, 0.8f);
	}

	if (HasAuthority())
	{
		DoMelee();
	}
	else if (AShieldbreakPlayerController* SwingerPC = Cast<AShieldbreakPlayerController>(GetController()))
	{
		SwingerPC->ServerMeleeSwing(this);
	}
}

bool AShieldbreakCharacter::ScoreMeleeTarget(const AShieldbreakCharacter* Candidate, const FVector& From, const FVector& Facing, float& OutScore) const
{
	const UWorld* World = GetWorld();
	if (!World || !Candidate || Candidate == this || !Candidate->IsAlive())
	{
		return false;
	}

	const FVector ToTarget = Candidate->GetActorLocation() - From;
	const float Dot = FVector::DotProduct(ToTarget.GetSafeNormal2D(), Facing);
	if (Dot < ShieldbreakCharacterPrivate::MeleeConeDot)
	{
		return false;
	}

	// Line of sight at chest height.
	FHitResult Block;
	FCollisionQueryParams LosParams(SCENE_QUERY_STAT(ShieldbreakMeleeLOS), false, this);
	LosParams.AddIgnoredActor(Candidate);
	if (World->LineTraceSingleByChannel(Block, From, Candidate->GetActorLocation(), ECC_Visibility, LosParams))
	{
		return false;
	}

	OutScore = Dot - static_cast<float>(ToTarget.Size()) / (MeleeLungeRange * 4.f);
	return true;
}

bool AShieldbreakCharacter::LandMeleeTrade(AController* Attacker, AShieldbreakCharacter* Target, const FVector& From, const FVector& Facing)
{
	using namespace ShieldbreakCharacterPrivate;

	const UWorld* World = GetWorld();
	if (!HasAuthority() || !World || !Attacker || !Target)
	{
		return false;
	}
	// Someone whose last swing already counted has no second one to trade.
	const float Now = World->GetTimeSeconds();
	if (Now - LastServerMeleeTime < MeleeCooldown * 0.8f)
	{
		return false;
	}
	LastServerMeleeTime = Now;

	const float Gap = static_cast<float>(FVector::Dist(Target->GetActorLocation(), From)) - Target->GetCapsuleComponent()->GetScaledCapsuleRadius();
	float Score = 0.f;
	if (Gap > MeleeLungeRange + MeleeReachSlack || !ScoreMeleeTarget(Target, From, Facing, Score))
	{
		return false;
	}

	UGameplayStatics::ApplyDamage(Target, MeleeDamage, Attacker, this, UDamageType_Melee::StaticClass());
	if (AShieldbreakPlayerController* TargetPC = Cast<AShieldbreakPlayerController>(Target->GetController()))
	{
		TargetPC->ClientDamagedFrom(FVector_NetQuantize(From));
	}
	MulticastMeleeFX(Target->GetActorLocation(), false);
	return true;
}

void AShieldbreakCharacter::DoMelee()
{
	using namespace ShieldbreakCharacterPrivate;

	UWorld* World = GetWorld();
	if (!World || !IsAlive())
	{
		return;
	}

	const float Now = World->GetTimeSeconds();
	if (Now - LastServerMeleeTime < MeleeCooldown * 0.8f)
	{
		return;
	}
	LastServerMeleeTime = Now;
	MulticastPlayAction(static_cast<uint8>(EShieldbreakAction::Melee));

	const FVector Origin = GetActorLocation();
	const FVector AimForward = FRotator(0.f, GetAimRotation().Yaw, 0.f).Vector();

	TArray<FOverlapResult> Overlaps;
	FCollisionObjectQueryParams ObjectParams(ECC_Pawn);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakMelee), false, this);
	World->OverlapMultiByObjectType(Overlaps, Origin, FQuat::Identity, ObjectParams, FCollisionShape::MakeSphere(MeleeLungeRange + MeleeReachSlack), Params);

	AShieldbreakCharacter* Best = nullptr;
	float BestScore = -1.f;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AShieldbreakCharacter* Candidate = Cast<AShieldbreakCharacter>(Overlap.GetActor());
		float Score = 0.f;
		if (ScoreMeleeTarget(Candidate, Origin, AimForward, Score) && Score > BestScore)
		{
			BestScore = Score;
			Best = Candidate;
		}
	}

	if (!Best)
	{
		// A miss shows nothing: a puff in the air filled the swinger's view (the white sphere in the first-person shots).
		return;
	}

	const FVector ToBest = Best->GetActorLocation() - Origin;
	const float Distance = static_cast<float>(ToBest.Size2D()) - Best->GetCapsuleComponent()->GetScaledCapsuleRadius();
	if (Distance > MeleeRange)
	{
		// Lunge: close the gap. The hit still lands this swing (Halo-style magnetism).
		LaunchCharacter(ToBest.GetSafeNormal2D() * LungeSpeed, true, false);
	}

	// Assassination from behind.
	const FVector AttackDir = ToBest.GetSafeNormal2D();
	const FVector TargetForward = Best->GetActorForwardVector().GetSafeNormal2D();
	const bool bAssassination = FVector::DotProduct(TargetForward, AttackDir) > AssassinationDot;
	const float DamageAmount = bAssassination ? AssassinationDamage : MeleeDamage;

	const bool bWasAlive = Best->IsAlive();
	UGameplayStatics::ApplyDamage(Best, DamageAmount, GetController(), this, UDamageType_Melee::StaticClass());

	if (bWasAlive)
	{
		// The hit marker comes from the victim's shield component.
		if (AShieldbreakPlayerController* VictimPC = Cast<AShieldbreakPlayerController>(Best->GetController()))
		{
			VictimPC->ClientDamagedFrom(FVector_NetQuantize(GetActorLocation()));
		}
	}

	MulticastMeleeFX(Best->GetActorLocation(), bAssassination);
}

void AShieldbreakCharacter::MulticastMeleeFX_Implementation(FVector_NetQuantize ImpactLocation, bool bAssassination)
{
	AShieldbreakTracer::SpawnBurst(GetWorld(), ImpactLocation, 8.f, bAssassination ? 70.f : 35.f, 0.15f,
		bAssassination ? FLinearColor(1.f, 0.1f, 0.05f) : FLinearColor(0.9f, 0.9f, 0.9f));
	// The one struck (at ImpactLocation, its actor location on the server) reels from the blow.
	if (GetNetMode() != NM_DedicatedServer && GetWorld())
	{
		AShieldbreakCharacter* Victim = nullptr;
		float BestDistance = 80.f;
		for (TActorIterator<AShieldbreakCharacter> It(GetWorld()); It; ++It)
		{
			const float Distance = static_cast<float>(FVector::Dist(It->GetActorLocation(), FVector(ImpactLocation)));
			if (*It != this && Distance < BestDistance) { Victim = *It; BestDistance = Distance; }
		}
		if (UShieldbreakBodyAnimator* Animator = Victim ? Victim->GetBodyAnimator() : nullptr)
		{
			const FVector Push = (Victim->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
			Animator->AddHitFlinch(Victim->GetActorLocation() + FVector(0.f, 0.f, 45.f) - Push * 20.f, Push, MeleeDamage);
		}
	}
}

void AShieldbreakCharacter::ThrowGrenade()
{
	const UWorld* World = GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.f;
	if (!IsAlive() || GrenadeCount <= 0 || Now - LastLocalThrowTime < AShieldbreakGrenade::GetThrowDuration())
	{
		return;
	}
	LastLocalThrowTime = Now;
	// Halo: the gun dips out of the way while the other hand throws, so nothing fires mid-throw.
	StopFire();
	SetSprinting(false);
	PlayActionAnimation(EShieldbreakAction::GrenadeThrow);

	if (HasAuthority())
	{
		DoThrowGrenade();
	}
	else
	{
		ServerThrowGrenade();
	}
}

bool AShieldbreakCharacter::IsThrowingGrenade() const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimeSeconds() - LastLocalThrowTime < AShieldbreakGrenade::GetThrowDuration();
}

void AShieldbreakCharacter::ServerThrowGrenade_Implementation()
{
	DoThrowGrenade();
}

void AShieldbreakCharacter::DoThrowGrenade()
{
	UWorld* World = GetWorld();
	if (!World || !IsAlive() || GrenadeCount <= 0 || !GrenadeClass)
	{
		return;
	}
	// A little slack under the client's own limit for network jitter.
	const float Now = World->GetTimeSeconds();
	if (Now - LastServerThrowTime < AShieldbreakGrenade::GetThrowDuration() * 0.8f)
	{
		return;
	}
	LastServerThrowTime = Now;
	// Spent at the press, so a second press during the wind-up can't throw a grenade we no longer have.
	--GrenadeCount;
	MulticastPlayAction(static_cast<uint8>(EShieldbreakAction::GrenadeThrow));

	// The grenade leaves when the throwing hand comes forward, not at the press (both the first-person arm and the
	// third-person toss are timed to this delay).
	const float Delay = AShieldbreakGrenade::GetReleaseDelay();
	if (Delay > 0.f)
	{
		World->GetTimerManager().SetTimer(GrenadeReleaseTimer, this, &AShieldbreakCharacter::ReleaseGrenade, Delay, false);
	}
	else
	{
		ReleaseGrenade();
	}
}

void AShieldbreakCharacter::ReleaseGrenade()
{
	UWorld* World = GetWorld();
	if (!World || !IsAlive() || !GrenadeClass)
	{
		// Killed during the wind-up: the grenade is lost with the player.
		return;
	}

	// Aimed at release, like Halo, so the throw goes where you look when the hand comes through.
	const FVector AimDir = GetAimRotation().Vector();
	// Slight upward bias so throws arc like Halo frags.
	const FVector ThrowDir = (AimDir + FVector(0.f, 0.f, 0.12f)).GetSafeNormal();
	// Leaves from in front of the eye, a little to the left (the throwing hand) and below the crosshair. Pulled back
	// toward the eye if that spot is inside a wall, so a throw pressed against cover never starts on the far side.
	const FRotator Aim = GetAimRotation();
	const FVector Origin = GetAimOrigin();
	FVector SpawnLocation = Origin + Aim.RotateVector(FVector(55.f, -12.f, -8.f));
	FHitResult Blocked;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(ShieldbreakGrenadeRelease), false, this);
	if (World->SweepSingleByChannel(Blocked, Origin, SpawnLocation, FQuat::Identity, ECC_WorldStatic, FCollisionShape::MakeSphere(10.f), Query))
	{
		SpawnLocation = Blocked.Location;
	}

	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.Instigator = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AShieldbreakGrenade* Grenade = World->SpawnActor<AShieldbreakGrenade>(GrenadeClass, SpawnLocation, AimDir.Rotation(), Params))
	{
		Grenade->Launch(ThrowDir, GetVelocity());
	}
}

void AShieldbreakCharacter::SwapWeapon()
{
	if (!IsAlive() || !GetHolsteredWeapon())
	{
		return;
	}
	StopFire();
	SetZoomed(false);

	if (HasAuthority())
	{
		DoSwapWeapon();
	}
	else
	{
		ServerSwapWeapon();
	}
}

void AShieldbreakCharacter::ServerSwapWeapon_Implementation()
{
	DoSwapWeapon();
}

void AShieldbreakCharacter::DoSwapWeapon()
{
	if (AShieldbreakWeapon* Other = GetHolsteredWeapon())
	{
		if (CurrentWeapon)
		{
			CurrentWeapon->StopFire();
		}
		EquipWeapon(Other);
	}
}

void AShieldbreakCharacter::Interact()
{
	if (!IsAlive())
	{
		return;
	}
	if (HasAuthority())
	{
		DoInteract();
	}
	else
	{
		ServerInteract();
	}
}

void AShieldbreakCharacter::ServerInteract_Implementation()
{
	DoInteract();
}

void AShieldbreakCharacter::DoInteract()
{
	TArray<AActor*> Overlapping;
	GetOverlappingActors(Overlapping, AShieldbreakWeaponPickup::StaticClass());
	for (AActor* Candidate : Overlapping)
	{
		if (AShieldbreakWeaponPickup* Pickup = Cast<AShieldbreakWeaponPickup>(Candidate))
		{
			if (Pickup->TryGiveTo(this))
			{
				return;
			}
		}
	}
}

// ---- Events ----

void AShieldbreakCharacter::HandleShieldChanged(float NewValue, float MaxValue)
{
	// Taking shield damage knocks you out of zoom (Halo descope).
	if (LastShieldValue >= 0.f && NewValue < LastShieldValue && IsLocallyControlled())
	{
		SetZoomed(false);
	}
	LastShieldValue = NewValue;
}

void AShieldbreakCharacter::HandleHealthChanged(float NewValue, float MaxValue)
{
	// Damage to health (shield already down) descopes too: any hit while zoomed throws you out of the scope.
	if (LastHealthValue >= 0.f && NewValue < LastHealthValue && IsLocallyControlled())
	{
		SetZoomed(false);
	}
	LastHealthValue = NewValue;
}

void AShieldbreakCharacter::HandleShieldImpactForZoom(float AbsorbedDamage, bool bBroken, bool bOvershield)
{
	// Hits soaked by the overshield don't change the shield value, so they descope here.
	if (bOvershield && AbsorbedDamage > 0.f && IsLocallyControlled())
	{
		SetZoomed(false);
	}
}

void AShieldbreakCharacter::HandleBreakPulse()
{
	float Radius = 400.f;
	if (ShieldHealth)
	{
		if (const UShieldTuningData* Tuning = ShieldHealth->GetTuningData())
		{
			Radius = Tuning->BreakPulseRadius;
		}
	}
	AShieldbreakTracer::SpawnBurst(GetWorld(), GetActorLocation(), 40.f, Radius, 0.35f, FLinearColor(0.3f, 0.6f, 1.f));
}

void AShieldbreakCharacter::StartDeathCamera()
{
	if (!FirstPersonCamera)
	{
		return;
	}
	DeathCameraYaw = GetControlRotation().Yaw;
	DeathCameraSide = -1;
	if (!DeathCamera && GetWorld())
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;
		DeathCamera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FirstPersonCamera->GetComponentTransform(), Params);
		if (DeathCamera && DeathCamera->GetCameraComponent())
		{
			DeathCamera->GetCameraComponent()->SetFieldOfView(FirstPersonCamera->FieldOfView);
			DeathCamera->GetCameraComponent()->bConstrainAspectRatio = false;
		}
	}
	UpdateDeathCamera(0.f);
}

void AShieldbreakCharacter::UpdateDeathCamera(float DeltaSeconds)
{
	// The camera used to be placed once, 2.8 m behind the head. Shots from the front throw the ragdoll backwards
	// onto it, and a wall behind stopped the sweep at the head, so the player watched the respawn timer from inside
	// their own helmet (Vincent, 2026-11-06). Now it follows the ragdoll every frame from whichever side is clear.
	using namespace ShieldbreakCharacterPrivate;
	APlayerController* PC = DeathViewer.Get();
	if (!DeathCamera || !PC)
	{
		return;
	}
	if (PC->GetViewTarget() != DeathCamera)
	{
		// Until the respawn gives the controller a pawn again, nothing else may take the view: something reset it to
		// the controller itself (task 10, cause unknown), whose camera sits at the eye inside the ragdoll.
		AActor* Taken = PC->GetViewTarget();
		if (PC->GetPawn() || (Taken != PC && Taken != this))
		{
			return;
		}
		UE_LOG(LogShieldbreak, Warning, TEXT("%s: death camera took the view back from %s."), *GetName(), *GetNameSafe(Taken));
		PC->SetViewTarget(DeathCamera);
	}
	FVector Subject = GetActorLocation();
	const USkeletalMeshComponent* Body = GetMesh();
	if (Body && Body->GetSkeletalMeshAsset() && Body->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE)
	{
		Subject = Body->GetBoneLocation(TEXT("pelvis"));
	}
	const FVector Pivot = Subject + FVector(0.f, 0.f, 40.f);

	// Behind, the two back diagonals, the sides, in front, then straight overhead.
	static const float SideYaws[] = { 180.f, 135.f, -135.f, 90.f, -90.f, 0.f };
	constexpr int32 NumSides = UE_ARRAY_COUNT(SideYaws);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakDeathCamera), false, this);
	const FCollisionShape Sphere = FCollisionShape::MakeSphere(20.f);
	auto Candidate = [&](int32 Side)
	{
		if (Side >= NumSides)
		{
			return Pivot + FVector(0.f, 0.f, DeathCameraBack);
		}
		return Pivot + FRotator(0.f, DeathCameraYaw + SideYaws[Side], 0.f).Vector() * DeathCameraBack + FVector(0.f, 0.f, DeathCameraUp - 40.f);
	};
	auto Clearance = [&](int32 Side, FVector& OutLocation)
	{
		const FVector Wanted = Candidate(Side);
		FHitResult Hit;
		if (GetWorld()->SweepSingleByChannel(Hit, Pivot, Wanted, FQuat::Identity, ECC_Camera, Sphere, Params))
		{
			OutLocation = Hit.Location;
			return static_cast<float>(FVector::Dist(Pivot, Hit.Location));
		}
		OutLocation = Wanted;
		return static_cast<float>(FVector::Dist(Pivot, Wanted));
	};

	// Falls back to the first side if every side is blocked (Clearance only fills it in for a clearer side).
	FVector Desired = Candidate(0);
	const float Full = FVector::Dist(Pivot, Desired);
	// Keep the current side while it stays mostly clear, so the camera doesn't hop between sides as the body rolls.
	float Best = DeathCameraSide >= 0 ? Clearance(DeathCameraSide, Desired) : -1.f;
	if (Best < Full * 0.8f)
	{
		Best = -1.f;
		for (int32 Side = 0; Side <= NumSides; ++Side)
		{
			FVector Location;
			const float Clear = Clearance(Side, Location);
			if (Clear > Best + 1.f)
			{
				Best = Clear;
				Desired = Location;
				DeathCameraSide = Side;
			}
			if (Clear >= Full * 0.95f)
			{
				break;
			}
		}
	}

	const FVector Current = DeathCamera->GetActorLocation();
	// Snap on the first frame (and if the camera ended up within arm's reach of the body); ease after that.
	const bool bSnap = DeltaSeconds <= 0.f || FVector::DistSquared(Current, Pivot) < FMath::Square(90.f);
	const FVector Location = bSnap ? Desired : FMath::VInterpTo(Current, Desired, DeltaSeconds, 5.f);
	DeathCamera->SetActorLocationAndRotation(Location, (Pivot - Location).Rotation());
}

void AShieldbreakCharacter::HandleDeath(AController* Killer)
{
	if (bDeathHandled)
	{
		return;
	}
	bDeathHandled = true;

	bZoomed = false;
	ZoomLevel = 0;
	StopFire();
	SetSprinting(false);

	// Visuals on every machine: the mannequin ragdolls, or the greybox body collapses into physics debris.
	AegisMesh->SetVisibility(false);
	AegisMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (HasAuthority())
	{
		if (CarriedObjective)
		{
			CarriedObjective->Drop();
		}
		bAegisRaised = false;
		Equipment = EShieldbreakEquipment::None;
		CamoEndServerTime = -1.f;
	}
	const bool bRagdoll = BodyAnimator && BodyAnimator->HasBodyArt();
	if (bRagdoll)
	{
		BodyAnimator->StartRagdoll(FVector(FMath::FRandRange(-150.f, 150.f), FMath::FRandRange(-150.f, 150.f), 150.f));
		HeadMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	for (UStaticMeshComponent* Piece : { BodyMesh.Get(), HeadMesh.Get(), VisorMesh.Get() })
	{
		if (bRagdoll)
		{
			break;
		}
		if (!Piece)
		{
			continue;
		}
		Piece->SetOwnerNoSee(false);
		Piece->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Piece->SetCollisionObjectType(ECC_PhysicsBody);
		Piece->SetCollisionResponseToAllChannels(ECR_Block);
		Piece->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		Piece->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		Piece->SetCollisionResponseToChannel(ECC_Weapon, ECR_Ignore);
		Piece->SetSimulatePhysics(true);
		Piece->AddImpulse(FVector(FMath::FRandRange(-150.f, 150.f), FMath::FRandRange(-150.f, 150.f), 200.f), NAME_None, true);
	}

	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
		Movement->DisableMovement();
	}

	// A local player keeps watching their body, from a camera pulled back behind and above it (the first-person view
	// from the corpse's head stared at the floor, with the dropped gun filling the screen).
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (PC->IsLocalController())
		{
			StartDeathCamera();
			if (DeathCamera)
			{
				DeathViewer = PC;
				PC->SetViewTarget(DeathCamera);
			}
		}
	}

	if (!HasAuthority())
	{
		return;
	}

	AController* VictimController = GetController();
	// A swing this player sent before they knew they were dead can still trade; remember where they stood for it. Must come
	// before the detach below, which takes away the controller the aim is read from.
	if (AShieldbreakPlayerController* VictimPC = Cast<AShieldbreakPlayerController>(VictimController))
	{
		VictimPC->NoteDeathForMeleeTrade(this, Killer);
	}
	if (UWorld* World = GetWorld())
	{
		if (AShieldbreakGameMode* GameMode = World->GetAuthGameMode<AShieldbreakGameMode>())
		{
			GameMode->NotifyKilled(Killer, VictimController, this);
		}
	}

	DetachFromControllerPendingDestroy();
	SetLifeSpan(6.f);
	DestroyInventory();
}

// ---- Equipment and power-ups ----

bool AShieldbreakCharacter::GiveEquipment(EShieldbreakEquipment NewEquipment)
{
	if (!HasAuthority() || !IsAlive() || NewEquipment == EShieldbreakEquipment::None
		|| (Equipment == NewEquipment && AegisHealth >= AegisMaxHealth && AegisUptime >= AegisMaxUptime))
	{
		return false;
	}
	SetAegisRaisedInternal(false);
	Equipment = NewEquipment;
	AegisHealth = AegisMaxHealth;
	AegisUptime = AegisMaxUptime;
	ForceNetUpdate();
	return true;
}

void AShieldbreakCharacter::SetAegisRaisedInternal(bool bRaise)
{
	if (bAegisRaised == bRaise)
	{
		return;
	}
	bAegisRaised = bRaise;
	if (bRaise)
	{
		StopFire();
	}
	OnRep_AegisRaised();
	ForceNetUpdate();
}

void AShieldbreakCharacter::OnRep_AegisRaised()
{
	if (AegisMesh)
	{
		AegisMesh->SetVisibility(bAegisRaised && IsAlive());
		AegisMesh->SetCollisionEnabled(bAegisRaised ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	}
	if (bAegisRaised)
	{
		if (IsLocallyControlled() && IsPlayerControlled())
		{
			FShieldbreakSFX::Play2D(this, EShieldbreakSound::AegisRaise, 0.7f);
		}
		else
		{
			FShieldbreakSFX::PlayAt(this, EShieldbreakSound::AegisRaise, GetActorLocation(), 0.9f);
		}
	}
}

void AShieldbreakCharacter::AbsorbWithAegis(float Damage, const FVector& ImpactPoint)
{
	if (!HasAuthority() || !bAegisRaised)
	{
		return;
	}
	AegisHealth = FMath::Max(0.f, AegisHealth - Damage);
	FShieldbreakSFX::PlayAt(this, EShieldbreakSound::AegisHit, ImpactPoint, 0.8f);
	if (AegisHealth <= 0.f)
	{
		SetAegisRaisedInternal(false);
		Equipment = EShieldbreakEquipment::None;
		AShieldbreakTracer::SpawnBurst(GetWorld(), ImpactPoint, 20.f, 120.f, 0.25f, ShieldbreakCharacterPrivate::AegisColor);
	}
	ForceNetUpdate();
}

void AShieldbreakCharacter::GrantCamo(float Duration)
{
	if (!HasAuthority() || !IsAlive())
	{
		return;
	}
	const AGameStateBase* GameState = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	const float Now = GameState ? static_cast<float>(GameState->GetServerWorldTimeSeconds()) : 0.f;
	CamoEndServerTime = Now + Duration;
	OnRep_CamoEnd();
	ForceNetUpdate();
}

void AShieldbreakCharacter::OnRep_CamoEnd()
{
	if (IsCamouflaged())
	{
		FShieldbreakSFX::PlayAt(this, EShieldbreakSound::CamoOn, GetActorLocation(), 0.8f);
	}
}

float AShieldbreakCharacter::GetCamoTimeRemaining() const
{
	const AGameStateBase* GameState = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	if (!GameState || CamoEndServerTime < 0.f)
	{
		return 0.f;
	}
	return FMath::Max(0.f, CamoEndServerTime - static_cast<float>(GameState->GetServerWorldTimeSeconds()));
}

bool AShieldbreakCharacter::IsCamouflaged() const
{
	return IsAlive() && GetCamoTimeRemaining() > 0.f;
}

void AShieldbreakCharacter::UpdateCamoVisuals()
{
	// Camo is cosmetic on every machine except the owner, who keeps seeing their own viewmodel.
	const bool bLocalView = IsLocallyControlled() && IsPlayerControlled();
	bool bHide = false;
	if (!bLocalView && IsCamouflaged() && GetWorld())
	{
		// Still: invisible. Moving or shooting: a broken shimmer that flickers in and out.
		const bool bShooting = CurrentWeapon && CurrentWeapon->IsFiring();
		const bool bMoving = GetVelocity().Size2D() > CamoStillSpeed;
		const float Time = GetWorld()->GetTimeSeconds() * 23.f + static_cast<float>(GetUniqueID() % 97);
		const float Noise = 0.5f + 0.5f * FMath::Sin(Time) * FMath::Sin(Time * 0.37f + 1.3f);
		bHide = bShooting ? Noise < 0.25f : (bMoving ? Noise < 0.7f : true);
		if (ShieldVisual && ShieldVisual->IsPulseActive()) { bHide = false; }
	}

	if (bHide == bCamoHidden)
	{
		return;
	}
	bCamoHidden = bHide;

	if (USkeletalMeshComponent* Body = GetMesh())
	{
		Body->SetHiddenInGame(bHide);
	}
	if (BodyAnimator)
	{
		BodyAnimator->SetArmorHidden(bHide);
	}
	if (BodyAnimator && !BodyAnimator->HasBodyArt())
	{
		BodyMesh->SetHiddenInGame(bHide);
		VisorMesh->SetHiddenInGame(bHide);
	}
	if (CurrentWeapon && !bLocalView)
	{
		CurrentWeapon->SetActorHiddenInGame(bHide);
	}
}

// ---- Objectives ----

void AShieldbreakCharacter::SetCarriedObjective(AShieldbreakCarriable* NewObjective)
{
	if (!HasAuthority())
	{
		return;
	}
	CarriedObjective = NewObjective;
	if (NewObjective)
	{
		SetZoomed(false);
		// Grabbing the flag puts the sidearm in hand if you're carrying one.
		AShieldbreakWeapon* Holstered = GetHolsteredWeapon();
		if (NewObjective->GetKind() == EShieldbreakCarriableKind::Flag && CurrentWeapon && !CurrentWeapon->IsA<AWeapon_Sidearm>()
			&& Holstered && Holstered->IsA<AWeapon_Sidearm>())
		{
			EquipWeapon(Holstered);
		}
		if (!CanFireWhileCarrying())
		{
			StopFire();
		}
	}
	ForceNetUpdate();
}

bool AShieldbreakCharacter::CanFireWhileCarrying() const
{
	if (!CarriedObjective)
	{
		return true;
	}
	// Flag carriers keep a sidearm (Halo-style one-handed); ball carriers fight with melee only.
	return CarriedObjective->GetKind() == EShieldbreakCarriableKind::Flag && CurrentWeapon && CurrentWeapon->IsA<AWeapon_Sidearm>();
}
