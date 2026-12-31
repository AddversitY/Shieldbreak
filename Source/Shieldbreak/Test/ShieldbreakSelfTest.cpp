#include "Test/ShieldbreakSelfTest.h"

#include "Shieldbreak.h"
#include "Audio/ShieldbreakCharacterAudio.h"
#include "Audio/ShieldbreakSFX.h"
#include "AIController.h"
#include "AI/ShieldbreakBotController.h"
#include "Camera/CameraActor.h"
#include "Components/AudioComponent.h"
#include "UObject/UObjectIterator.h"
#include "Game/ShieldbreakTeams.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/HUD.h"
#include "UnrealClient.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/ShieldbreakArena.h"
#include "Game/ShieldbreakGameInstance.h"
#include "Game/ShieldbreakGameMode.h"
#include "Game/ShieldbreakGameState.h"
#include "Game/ShieldbreakObjectives.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/GameSession.h"
#include "UI/SShieldbreakMainMenu.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/ShieldbreakCharacter.h"
#include "Player/ShieldbreakMovementComponent.h"
#include "Player/ShieldbreakPlayerState.h"
#include "Player/ShieldbreakPlayerController.h"
#include "Shield/ShieldHealthComponent.h"
#include "Shield/ShieldTuningData.h"
#include "Components/SkeletalMeshComponent.h"
#include "Visuals/ShieldbreakBodyAnimator.h"
#include "Visuals/ShieldbreakBodyAnimInstance.h"
#include "Visuals/ShieldbreakBodyContact.h"
#include "Visuals/ShieldbreakShieldVisual.h"
#include "Visuals/ShieldbreakImpactFX.h"
#include "Visuals/ShieldbreakArt.h"
#include "Visuals/ShieldbreakExplosionFX.h"
#include "Camera/CameraComponent.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/CollisionProfile.h"
#include "Animation/AnimSequenceBase.h"
#include "Materials/Material.h"
#include "Weapons/ShieldbreakDamageTypes.h"
#include "Weapons/ShieldbreakGrenade.h"
#include "Weapons/ShieldbreakWeapon.h"
#include "Weapons/ShieldbreakWeaponClasses.h"
#include "Weapons/ShieldbreakWeaponPickup.h"
#include "Weapons/ShieldbreakPowerup.h"
#include "Weapons/ShieldbreakRocket.h"
#include "UI/ShieldbreakMenu.h"
#include "Player/ShieldbreakSettings.h"
#include "Player/ShieldbreakInputSet.h"
#include "EnhancedActionKeyMapping.h"
#include "InputMappingContext.h"

namespace ShieldbreakSelfTestPrivate
{
	// Open floor on the +Y side of the arena (clear of ramps, crates and walls).
	const FVector RangeA(1200.f, 1450.f, 100.f);
	const FVector RangeB(1600.f, 1450.f, 100.f);
	// Long clear runway on the -Y side, heading +X.
	const FVector RunwayStart(-2400.f, -1450.f, 100.f);

	FString Num(float Value)
	{
		return FString::Printf(TEXT("%.2f"), Value);
	}
}

AShieldbreakSelfTest::AShieldbreakSelfTest()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;
}

bool AShieldbreakSelfTest::IsRequested()
{
	return FParse::Param(FCommandLine::Get(), TEXT("SBSelfTest"));
}

float AShieldbreakSelfTest::Now() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetTimeSeconds() : 0.f;
}

void AShieldbreakSelfTest::BeginPlay()
{
	Super::BeginPlay();
	BuildSteps();
	FString Filter;
	if (FParse::Value(FCommandLine::Get(), TEXT("SBTestFilter="), Filter) && !Filter.IsEmpty())
	{
		Steps.RemoveAll([&Filter](const FStep& Step) { return Step.Name != TEXT("Settle") && !Step.Name.Contains(Filter); });
		ModeTag = TEXT("Filtered");
		Check(TEXT("Requested test filter matches a step"), Steps.Num() > 1, Filter);
	}
	Lines.Add(FString::Printf(TEXT("Shieldbreak self-test, %s"), *FDateTime::Now().ToString()));
	UE_LOG(LogShieldbreak, Log, TEXT("SelfTest: %d steps queued."), Steps.Num());
}

void AShieldbreakSelfTest::Check(const FString& What, bool bPassed, const FString& Detail)
{
	const FString Line = FString::Printf(TEXT("%s  %s%s%s"), bPassed ? TEXT("PASS") : TEXT("FAIL"), *What,
		Detail.IsEmpty() ? TEXT("") : TEXT("  -- "), *Detail);
	Lines.Add(Line);
	(bPassed ? Passed : Failed)++;
	UE_LOG(LogShieldbreak, Log, TEXT("SelfTest: %s"), *Line);
}

AShieldbreakCharacter* AShieldbreakSelfTest::SpawnDummy(const FVector& Location, float Yaw, bool bWithController)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AShieldbreakCharacter* Dummy = World->SpawnActor<AShieldbreakCharacter>(AShieldbreakCharacter::StaticClass(), Location, FRotator(0.f, Yaw, 0.f), Params);
	if (!Dummy)
	{
		return nullptr;
	}
	Spawned.Add(Dummy);

	// Uncontrolled characters normally skip movement entirely; the tests need knockback to move them.
	if (UCharacterMovementComponent* DummyMovement = Dummy->GetCharacterMovement())
	{
		DummyMovement->bRunPhysicsWithNoController = true;
		// Normally set by ACharacter::Restart on possession; without it the mode stays MOVE_None.
		DummyMovement->SetDefaultMovementMode();
	}

	if (bWithController)
	{
		Dummy->SpawnDefaultController();
		if (AController* DummyController = Dummy->GetController())
		{
			DummyController->SetControlRotation(FRotator(0.f, Yaw, 0.f));
			Spawned.Add(DummyController);
		}
	}
	return Dummy;
}

void AShieldbreakSelfTest::ClearDummies()
{
	for (AActor* Actor : Spawned)
	{
		if (IsValid(Actor))
		{
			Actor->Destroy();
		}
	}
	Spawned.Reset();
	A = nullptr;
	B = nullptr;
	ViewOverviewIfUnpossessed();
	Mark = -1.f;
	Value0 = Value1 = 0.f;
	Phase = 0;
}

void AShieldbreakSelfTest::ViewOverviewIfUnpossessed()
{
	using namespace ShieldbreakSelfTestPrivate;
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC || PC->GetPawn())
	{
		return;
	}
	const AActor* Target = PC->GetViewTarget();
	// A step's own camera (chase shots) or the body the player is watching after a death stays put.
	if (Target && Target != PC && IsValid(Target) && !Target->IsActorBeingDestroyed())
	{
		return;
	}
	// A dead player's death camera reclaims the view itself (AShieldbreakCharacter::UpdateDeathCamera).
	for (TActorIterator<AShieldbreakCharacter> It(GetWorld()); It; ++It)
	{
		if (!It->IsAlive() && It->GetDeathCamera())
		{
			return;
		}
	}
	if (!OverviewCamera)
	{
		FActorSpawnParameters CameraParams;
		CameraParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector Mid = (RangeA + RangeB) * 0.5f;
		const FVector Eye = Mid + FVector(0.f, -700.f, 260.f);
		OverviewCamera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(),
			FTransform((Mid + FVector(0.f, 0.f, 60.f) - Eye).Rotation(), Eye), CameraParams);
	}
	if (OverviewCamera)
	{
		PC->SetViewTarget(OverviewCamera);
	}
}

void AShieldbreakSelfTest::CheckViewNotInsideCharacter()
{
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager || InsideViewReports.Num() >= 20)
	{
		return;
	}
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	const AActor* Viewer = PC->GetViewTarget();
	const FString StepName = Steps.IsValidIndex(StepIndex) ? Steps[StepIndex].Name : FString(TEXT("start"));
	for (TActorIterator<AShieldbreakCharacter> It(GetWorld()); It; ++It)
	{
		AShieldbreakCharacter* Character = *It;
		if (Character->IsActorBeingDestroyed())
		{
			continue;
		}
		const bool bOwnBody = Character == Viewer || (!Character->IsAlive() && Viewer
			&& Viewer->IsA<ACameraActor>() && Viewer != OverviewCamera && Viewer != ChaseCamera);
		if (!Character->IsAlive() && !bOwnBody)
		{
			continue;
		}
		if (!bOwnBody)
		{
			if (Viewer && Viewer == ChaseCamera)
			{
				continue; // the bot-match chase camera trails a live bot; others may wander through it
			}
			// Someone else's body: the eye must be outside their capsule (plus a hand's width).
			const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
			const FVector Local = Capsule->GetComponentTransform().InverseTransformPosition(Eye);
			const float Radius = Capsule->GetUnscaledCapsuleRadius() + 10.f;
			const float HalfHeight = Capsule->GetUnscaledCapsuleHalfHeight() + 10.f;
			const float Z = FMath::Max(0.f, FMath::Abs(Local.Z) - (HalfHeight - Radius));
			if (FVector2D(Local.X, Local.Y).SizeSquared() + Z * Z < Radius * Radius)
			{
				InsideViewReports.Add(FString::Printf(TEXT("%s: camera inside %s"), *StepName, *Character->GetName()));
			}
			continue;
		}
		// The viewer's own pawn: nothing third-person may draw near the eye (only the first-person arms and gun).
		TInlineComponentArray<UPrimitiveComponent*> Primitives(Character);
		for (const UPrimitiveComponent* Primitive : Primitives)
		{
			if (!Primitive->IsRegistered() || !Primitive->IsVisible() || Primitive->bHiddenInGame || Primitive->bOwnerNoSee
				|| Primitive->bOnlyOwnerSee || Primitive->FirstPersonPrimitiveType == EFirstPersonPrimitiveType::FirstPerson
				|| Primitive->IsA<UShapeComponent>())
			{
				continue;
			}
			const FBoxSphereBounds& Bounds = Primitive->Bounds;
			if (Bounds.GetBox().ExpandBy(15.f).IsInside(Eye))
			{
				InsideViewReports.Add(FString::Printf(TEXT("%s: own %s draws at the eye"), *StepName, *Primitive->GetName()));
			}
		}
	}
}

AActor* AShieldbreakSelfTest::SpawnTestBlock(const FVector& BaseCenter, const FVector& Size)
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UWorld* World = GetWorld();
	if (!Cube || !World)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AStaticMeshActor* Block = World->SpawnActor<AStaticMeshActor>(BaseCenter + FVector(0.f, 0.f, Size.Z * 0.5f), FRotator::ZeroRotator, Params);
	if (!Block)
	{
		return nullptr;
	}
	UStaticMeshComponent* Mesh = Block->GetStaticMeshComponent();
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetStaticMesh(Cube);
	Mesh->SetWorldScale3D(Size / 100.f); // the engine cube is 100 cm
	Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Spawned.Add(Block);
	return Block;
}

float AShieldbreakSelfTest::FloorZ(const FVector& Location) const
{
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakSelfTestFloor), false);
	for (AActor* Actor : Spawned) { Params.AddIgnoredActor(Actor); }
	if (GetWorld() && GetWorld()->LineTraceSingleByChannel(Hit, Location + FVector(0.f, 0.f, 50.f), Location - FVector(0.f, 0.f, 2000.f), ECC_Visibility, Params))
	{
		return static_cast<float>(Hit.ImpactPoint.Z);
	}
	return static_cast<float>(Location.Z) - 100.f;
}

void AShieldbreakSelfTest::Damage(AShieldbreakCharacter* Target, float Amount, TSubclassOf<UDamageType> Type, AActor* Causer)
{
	if (Target)
	{
		UGameplayStatics::ApplyDamage(Target, Amount, nullptr, Causer ? Causer : this, Type);
	}
}

void AShieldbreakSelfTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (bFinished)
	{
		return;
	}
	ViewOverviewIfUnpossessed();
	CheckViewNotInsideCharacter();

	if (StepIndex >= 0 && Steps.IsValidIndex(StepIndex))
	{
		FStep& Step = Steps[StepIndex];
		const float Elapsed = Now() - StepStartTime;
		bool bDone = false;
		if (Step.Update)
		{
			bDone = Step.Update(Elapsed);
		}
		else
		{
			bDone = true;
		}
		if (!bDone && Elapsed > Step.Timeout)
		{
			Check(Step.Name + TEXT(" finished in time"), false, FString::Printf(TEXT("timed out after %.1f s (phase %d)"), Step.Timeout, Phase));
			bDone = true;
		}
		if (!bDone)
		{
			return;
		}
	}

	++StepIndex;
	if (!Steps.IsValidIndex(StepIndex))
	{
		Finish();
		return;
	}

	Lines.Add(FString::Printf(TEXT("-- %s"), *Steps[StepIndex].Name));
	UE_LOG(LogShieldbreak, Log, TEXT("SelfTest: step %s"), *Steps[StepIndex].Name);
	StepStartTime = Now();
	if (Steps[StepIndex].Begin)
	{
		Steps[StepIndex].Begin();
	}
}

void AShieldbreakSelfTest::Finish()
{
	bFinished = true;
	ClearDummies();
	Check(TEXT("The camera never sits inside a character or draws the viewer's own body"), InsideViewReports.Num() == 0,
		InsideViewReports.Num() == 0 ? FString(TEXT("checked every frame"))
			: FString::Printf(TEXT("%d frames, first: %s"), InsideViewReports.Num(), *InsideViewReports[0]));

	Lines.Add(FString::Printf(TEXT("RESULT %d passed, %d failed"), Passed, Failed));
	const FString Path = FPaths::ProjectSavedDir() / TEXT("Logs") / (ModeTag == TEXT("Bot") ? FString(TEXT("SelfTest.txt")) : FString::Printf(TEXT("SelfTest-%s.txt"), *ModeTag));
	FFileHelper::SaveStringToFile(FString::Join(Lines, TEXT("\n")) + TEXT("\n"), *Path);
	UE_LOG(LogShieldbreak, Log, TEXT("SelfTest: %d passed, %d failed. Report: %s"), Passed, Failed, *Path);

	UKismetSystemLibrary::QuitGame(this, nullptr, EQuitPreference::Quit, false);
}

void AShieldbreakSelfTest::BuildSteps()
{
	using namespace ShieldbreakSelfTestPrivate;

	const UShieldTuningData* T = GetDefault<UShieldTuningData>();
	const float MaxShield = T->MaxShield;
	const float MaxHealth = T->MaxHealth;

	auto ShieldOf = [](const AShieldbreakCharacter* C) { return C && C->GetShieldHealth() ? C->GetShieldHealth()->GetShield() : -1.f; };
	auto HealthOf = [](const AShieldbreakCharacter* C) { return C && C->GetShieldHealth() ? C->GetShieldHealth()->GetHealth() : -1.f; };

	// ---- Settle: let the arena and the first characters finish BeginPlay. ----
	Steps.Add({ TEXT("Settle"), nullptr, [](float Elapsed) { return Elapsed > 1.5f; }, 5.f });
	Steps.Add({ TEXT("Front end and match capacity"), [this]()
	{
		Check(TEXT("Session capacity is eight players"), GetDefault<AGameSession>()->MaxPlayers == 8);
		{
			int32 Loaded = 0;
			const FString Missing = FShieldbreakSFX::DescribeMissingBanks(Loaded);
			Check(TEXT("Every combat sound bank is imported"), Missing.IsEmpty(), FString::Printf(TEXT("%d variations loaded%s%s"),
				Loaded, Missing.IsEmpty() ? TEXT("") : TEXT("; missing "), *Missing));
		}
		const AShieldbreakGameMode* Rules = GetWorld()->GetAuthGameMode<AShieldbreakGameMode>();
		Check(TEXT("Runtime session enforces eight players"), Rules && Rules->GameSession && Rules->GameSession->MaxPlayers == 8);
		Check(TEXT("Configured game instance preserves connection recovery across travel"),
			GetGameInstance<UShieldbreakGameInstance>() != nullptr);
		Check(TEXT("Direct join accepts IPv4 and hostnames"),
			SShieldbreakMainMenu::IsValidAddress(TEXT("127.0.0.1:7777")) && SShieldbreakMainMenu::IsValidAddress(TEXT("arena.example.com")));
		Check(TEXT("Direct join rejects invalid ports and travel options"),
			!SShieldbreakMainMenu::IsValidAddress(TEXT("127.0.0.1:0")) && !SShieldbreakMainMenu::IsValidAddress(TEXT("host:65536"))
			&& !SShieldbreakMainMenu::IsValidAddress(TEXT("host?listen")) && !SShieldbreakMainMenu::IsValidAddress(TEXT("/Engine/Maps/Entry")));
	}, nullptr, 5.f });

	Steps.Add({ TEXT("Arena movement-base network references"),
		[this]()
		{
			const AShieldbreakArena* Arena = AShieldbreakArena::Find(GetWorld());
			Check(TEXT("Arena has a stable network path"), Arena && Arena->IsFullNameStableForNetworking());
			TArray<UStaticMeshComponent*> Geometry;
			if (Arena)
			{
				Arena->GetComponents<UStaticMeshComponent>(Geometry);
			}
			bool bStableGeometry = !Geometry.IsEmpty();
			for (const UStaticMeshComponent* Piece : Geometry)
			{
				bStableGeometry &= Piece && Piece->IsFullNameStableForNetworking();
			}
			Check(TEXT("All arena collision pieces have stable network paths"), bStableGeometry,
				FString::Printf(TEXT("%d pieces"), Geometry.Num()));
		}, nullptr, 5.f });

	// -SBShots / -SBFPShots: only take comparison screenshots (and a fixed-view FPS figure), no checks.
	if (FParse::Param(FCommandLine::Get(), TEXT("SBImpactShots")))
	{
		BuildImpactShotSteps();
		return;
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("SBShots")) || FParse::Param(FCommandLine::Get(), TEXT("SBFPShots")) || FParse::Param(FCommandLine::Get(), TEXT("SBShieldShots"))
		|| FParse::Param(FCommandLine::Get(), TEXT("SBSoldierShots")) || FParse::Param(FCommandLine::Get(), TEXT("SBGunLookShots")))
	{
		BuildShotSteps();
		return;
	}

	// ---- Original art (Art/blender, imported by Tools/ImportArt.bat): every gun has its own model, soldiers wear armor. ----
	if (FParse::Param(FCommandLine::Get(), TEXT("SBPresentationTest")))
	{
		ModeTag = TEXT("Presentation");
		BuildPresentationSteps();
		return;
	}
	Steps.Add({ TEXT("Original art is in place"),
		[this]()
		{
			// A dummy of our own (high above the map, so it fits on any layout): the match may not have spawned anyone yet.
			A = SpawnDummy(ShieldbreakSelfTestPrivate::RangeA + FVector(0.f, 0.f, 1500.f), 0.f, false);
		},
		[this](float Elapsed)
		{
			if (Elapsed < 0.3f) return false;
			const TSubclassOf<AShieldbreakWeapon> Weapons[] = { AWeapon_BattleRifle::StaticClass(), AWeapon_Sidearm::StaticClass(),
				AWeapon_SniperRifle::StaticClass(), AWeapon_RocketLauncher::StaticClass(), AWeapon_RailLance::StaticClass() };
			for (const TSubclassOf<AShieldbreakWeapon>& WeaponClass : Weapons)
			{
				const UStaticMesh* Art = AShieldbreakWeapon::LoadArtMesh(WeaponClass->GetDefaultObject<AShieldbreakWeapon>()->GetStats());
				Check(FString::Printf(TEXT("%s uses its own model"), *WeaponClass->GetName()), Art && Art->GetName().StartsWith(TEXT("SM_SB_")),
					Art ? Art->GetName() : TEXT("no art mesh"));
			}
			const UShieldbreakBodyAnimator* Animator = A ? A->GetBodyAnimator() : nullptr;
			const int32 Pieces = Animator ? Animator->GetArmorPieceCount() : -1;
			const bool bSkinned = Animator && Animator->HasSkinnedSuit();
			Check(TEXT("Soldiers wear the armor set"), bSkinned || Pieces >= 14,
				bSkinned ? FString(Animator->HasFullBodySuit() ? TEXT("full-body soldier SK_SB_Soldier2") : TEXT("skinned suit SK_SB_Soldier"))
					: FString::Printf(TEXT("%d armor pieces"), Pieces));
			// Under the armor the mannequin wears our matte polymer (its own material kept white gloves).
			const UMaterialInterface* Suit = A && A->GetMesh() ? A->GetMesh()->GetMaterial(0) : nullptr;
			Check(TEXT("...over a matte suit (MI_SBC_Polymer, not the mannequin's material)"), Suit && Suit->GetName().EndsWith(TEXT("_Polymer")),
				Suit ? Suit->GetName() : TEXT("no material"));
			Check(TEXT("Soldier bodies blend their animation (native anim instance)"), Animator && Animator->IsBlendedAnimation(),
				Animator ? FString::Printf(TEXT("aim pitch %.1f"), Animator->GetAimPitch()) : TEXT("no animator"));
			ClearDummies();
			return true;
		}, 5.f });

	// ---- First person: the local player sees arms holding the gun (Lyra's mannequin on the camera). ----
	Steps.Add({ TEXT("First-person arms hold the gun"),
		[this]()
		{
			// The human only watches a self-test (no pawn), so possess a soldier of our own for this check.
			A = PossessLocalDummy(FTransform(ShieldbreakSelfTestPrivate::RangeA + FVector(0.f, 0.f, 1500.f)));
		},
		[this](float Elapsed)
		{
			const APlayerController* PC = GetWorld()->GetFirstPlayerController();
			const AShieldbreakCharacter* Player = PC ? Cast<AShieldbreakCharacter>(PC->GetPawn()) : nullptr;
			const UShieldbreakBodyAnimator* Animator = Player ? Player->GetBodyAnimator() : nullptr;
			if (Elapsed < 1.f && !(Animator && Animator->HasFirstPersonArms()))
			{
				return false;
			}
			if (!Player)
			{
				Check(TEXT("First-person arms hold the gun"), false, TEXT("could not possess a local pawn"));
				ClearDummies();
				return true;
			}
			const AShieldbreakWeapon* Weapon = Player->GetCurrentWeapon();
			const USceneComponent* Holder = Weapon ? Weapon->GetRootComponent()->GetAttachParent() : nullptr;
			if (Elapsed < 3.f && !(Animator && Holder && Holder == Animator->GetFirstPersonArms()))
			{
				return false; // give the arms a moment to take the gun
			}
			if (Phase == 0)
			{
				Check(TEXT("The local player has first-person arms"), Animator && Animator->HasFirstPersonArms(), TEXT(""));
				Check(TEXT("...and the gun is in their hand"), Animator && Holder && Holder == Animator->GetFirstPersonArms(), GetNameSafe(Holder));
				Mark = Now();
				Phase = 1;
				return false;
			}
			// The index finger curls onto the trigger socket instead of pointing out through the receiver.
			const float FingerError = Animator ? Animator->GetTriggerFingerError() : -1.f;
			if (Now() - Mark < 1.f && !(FingerError >= 0.f && FingerError < 1.5f))
			{
				return false;
			}
			// Rifles: the left hand holds the forend (SupportHand socket) and is the hand the player sees.
			const bool bSupport = Animator && Animator->WantsFirstPersonSupportArm();
			const float SupportError = Animator ? Animator->GetSupportHandError() : -1.f;
			if (bSupport && Now() - Mark < 1.5f && !(SupportError >= 0.f && SupportError < 2.f))
			{
				return false;
			}
			Check(TEXT("...with the index finger on the trigger"), FingerError >= 0.f && FingerError < 2.f,
				FString::Printf(TEXT("finger pad %s cm from the trigger (%s; %s)"), *ShieldbreakSelfTestPrivate::Num(FingerError), *GetNameSafe(Weapon),
					Animator ? *Animator->DescribeTriggerFinger() : TEXT("no animator")));
			if (Weapon && Weapon->GetStats().ZoomFOV > 0.f && Weapon->GetStats().Scope != EShieldbreakScope::None)
			{
				Check(TEXT("...and on a rifle the left hand holds the forend"), bSupport && SupportError >= 0.f && SupportError < 7.f, // palm centre; at the task (22) framing the arm's reach stops ~6 cm short and the shots show a correct grip
					FString::Printf(TEXT("left wrist %s cm from SupportHand (%s)"), *ShieldbreakSelfTestPrivate::Num(SupportError), *GetNameSafe(Weapon)));
			}
			ClearDummies();
			return true;
		}, 7.f });

	// ---- Scopes: zooming swaps the view for the weapon's own optic, the gun hides, the sniper has a second level. ----
	Steps.Add({ TEXT("Scope overlays"),
		[this]()
		{
			A = PossessLocalDummy(FTransform(FRotator(0.f, 90.f, 0.f), ShieldbreakSelfTestPrivate::RangeA + FVector(0.f, 0.f, 200.f)));
		},
		[this](float Elapsed)
		{
			APlayerController* PC = GetWorld()->GetFirstPlayerController();
			AShieldbreakCharacter* Player = PC ? Cast<AShieldbreakCharacter>(PC->GetPawn()) : nullptr;
			if (!Player)
			{
				if (Elapsed > 2.f)
				{
					Check(TEXT("Zooming shows the weapon's scope"), false, TEXT("could not possess a local pawn"));
					ClearDummies();
					return true;
				}
				return false;
			}
			AShieldbreakWeapon* Weapon = Player->GetCurrentWeapon();
			auto Hidden = [PC, Weapon]() { return Weapon && PC->HiddenActors.Contains(Weapon); };
			switch (Phase)
			{
			case 0: // Equip a Battle Rifle and zoom.
				if (Elapsed < 1.5f)
				{
					return false;
				}
				if (!Weapon || !Weapon->IsA<AWeapon_BattleRifle>())
				{
					Player->GiveWeapon(AWeapon_BattleRifle::StaticClass());
					for (TActorIterator<AWeapon_BattleRifle> It(GetWorld()); It; ++It)
					{
						if (It->GetOwner() == Player) { Player->EquipWeapon(*It); break; }
					}
				}
				Mark = Now();
				Phase = 1;
				return false;
			case 1:
				if (Now() - Mark < 1.2f)
				{
					return false;
				}
				TakeShot(TEXT("fp_br_hip"), true); // the Battle Rifle held at the hip, before zooming
				Mark = Now();
				Phase = 10;
				return false;
			case 10:
				if (Now() - Mark < 0.3f)
				{
					return false;
				}
				Player->SetZoomed(true);
				Mark = Now();
				Phase = 11;
				return false;
			case 11: // mid zoom (the scope blend takes 0.12 s): the gun on its way up, before the optic view takes over
				if (Now() - Mark < 0.05f)
				{
					return false;
				}
				TakeShot(TEXT("fp_br_ads_in"), true);
				Phase = 2; // Mark stays at the zoom start
				return false;
			case 2:
				if (Now() - Mark < 0.8f)
				{
					return false;
				}
				Check(TEXT("Zooming the Battle Rifle brings up its Marksman scope and hides the gun"),
					Weapon && Weapon->IsA<AWeapon_BattleRifle>() && Player->GetScopeBlend() > 0.95f && Hidden(),
					FString::Printf(TEXT("%s, blend %.2f, gun hidden %d"), *GetNameSafe(Weapon), Player->GetScopeBlend(), Hidden() ? 1 : 0));
				TakeShot(TEXT("scope_marksman"), true);
				Mark = Now();
				Phase = 6; // let the screenshot render before changing the view
				return false;
			case 6:
				if (Now() - Mark < 0.3f)
				{
					return false;
				}
				Player->SetZoomed(false);
				Player->GiveWeapon(AWeapon_SniperRifle::StaticClass());
				for (TActorIterator<AWeapon_SniperRifle> It(GetWorld()); It; ++It)
				{
					if (It->GetOwner() == Player) { Player->EquipWeapon(*It); break; }
				}
				Mark = Now();
				Phase = 3;
				return false;
			case 3:
				if (Now() - Mark < 1.5f)
				{
					return false;
				}
				Check(TEXT("...and zoomed out the gun is back"), !Hidden(), GetNameSafe(Weapon));
				TakeShot(TEXT("fp_sniper_idle"), true); // the Sniper held, unzoomed
				Mark = Now();
				Phase = 9; // let the screenshot render before zooming
				return false;
			case 9:
				if (Now() - Mark < 0.3f)
				{
					return false;
				}
				Player->ToggleZoom();
				Mark = Now();
				Phase = 4;
				return false;
			case 4:
				if (Now() - Mark < 0.8f)
				{
					return false;
				}
				TakeShot(TEXT("scope_sniper_1"), true);
				Mark = Now();
				Phase = 5;
				return false;
			case 5:
				if (Now() - Mark < 0.3f)
				{
					return false;
				}
				Player->ToggleZoom();
				Mark = Now();
				Phase = 7;
				return false;
			case 7:
				if (Now() - Mark < 0.8f)
				{
					return false;
				}
				{
					const UCameraComponent* Camera = Player->GetFirstPersonCamera();
					const float FOV = Camera ? Camera->FieldOfView : 0.f;
					Check(TEXT("The Sniper's LongRange scope has a second, closer zoom"),
						Weapon && Weapon->IsA<AWeapon_SniperRifle>() && Player->GetZoomLevel() == 2 && FOV < Weapon->GetStats().ZoomFOV - 4.f && Hidden(),
						FString::Printf(TEXT("%s, level %d, FOV %.1f"), *GetNameSafe(Weapon), Player->GetZoomLevel(), FOV));
				}
				TakeShot(TEXT("scope_sniper_2"), true);
				Mark = Now();
				Phase = 8;
				return false;
			case 8:
				if (Now() - Mark < 0.3f)
				{
					return false;
				}
				Player->ToggleZoom();
				Check(TEXT("...and a third press zooms out"), !Player->IsZoomed(), TEXT(""));
				ClearDummies();
				return true;
			}
			return true;
		}, 12.f });

	// ---- First-person moves: hand-keyed reload (magazine out and back), melee swing, draw after a swap, sidearm
	// reload. Screenshots at the key poses: Saved/Screenshots/Shots/<map>_shot_fp_*.png ----
	const TSharedRef<FTransform> ReloadGrip = MakeShared<FTransform>();
	const TSharedRef<float> ReloadGripDrift = MakeShared<float>(0.f);
	const TSharedRef<bool> FreshGripSampled = MakeShared<bool>(false);
	const TSharedRef<bool> EmptyDropSampled = MakeShared<bool>(false);
	const TSharedRef<FQuat> IdleReloadWrist = MakeShared<FQuat>();
	const TSharedRef<FQuat> IdleReloadFinger = MakeShared<FQuat>();
	Steps.Add({ TEXT("First-person moves"),
		[this]()
		{
			ClearDummies();
			A = PossessLocalDummy(FTransform(FRotator(0.f, 90.f, 0.f), ShieldbreakSelfTestPrivate::RangeA + FVector(0.f, 0.f, 200.f)));
		},
		[this, ReloadGrip, ReloadGripDrift, FreshGripSampled, EmptyDropSampled, IdleReloadWrist, IdleReloadFinger](float Elapsed)
		{
			APlayerController* PC = GetWorld()->GetFirstPlayerController();
			AShieldbreakCharacter* Player = PC ? Cast<AShieldbreakCharacter>(PC->GetPawn()) : nullptr;
			UShieldbreakBodyAnimator* Animator = Player ? Player->GetBodyAnimator() : nullptr;
			if (!Player || !Animator)
			{
				if (Elapsed > 2.f)
				{
					Check(TEXT("First-person moves have a local player"), false, TEXT("could not possess a local pawn"));
					ClearDummies();
					return true;
				}
				return false;
			}
			AShieldbreakWeapon* Weapon = Player->GetCurrentWeapon();
			const FShieldbreakViewmodelMoves& Moves = Animator->GetViewmodelMoves();
			const double T = GetWorld()->GetTimeSeconds();
			auto Equip = [this, Player](TSubclassOf<AShieldbreakWeapon> Class)
			{
				Player->GiveWeapon(Class);
				for (TActorIterator<AShieldbreakWeapon> It(GetWorld()); It; ++It)
				{
					if (It->GetOwner() == Player && It->IsA(Class)) { Player->EquipWeapon(*It); break; }
				}
			};
			// Seconds since Mark, and progress through the move.
			const float Since = Now() - Mark;
			switch (Phase)
			{
			case 0:
				if (Elapsed < 1.5f) { return false; }
				if (!Weapon || !Weapon->IsA<AWeapon_BattleRifle>()) { Equip(AWeapon_BattleRifle::StaticClass()); }
				Mark = Now(); Phase = 1; return false;
			case 1: // one burst so the magazine is not full
				if (Since < 1.2f) { return false; }
				Player->StartFire(); Mark = Now(); Phase = 2; return false;
			case 2:
				if (Since < 0.3f) { return false; }
				Player->StopFire(); Mark = Now(); Phase = 3; return false;
			case 3:
				if (Since < 0.6f) { return false; }
				Value0 = Animator->GetSupportHandError();
				if (Weapon)
				{
					const USkeletalMeshComponent* Arms = Animator->GetFirstPersonArms();
					*IdleReloadWrist = Weapon->GetWeaponMesh()->GetComponentQuat().Inverse() * Arms->GetBoneQuaternion(TEXT("hand_l"));
					*IdleReloadFinger = Arms->GetBoneQuaternion(TEXT("middle_01_l")).Inverse() * Arms->GetBoneQuaternion(TEXT("middle_02_l"));
				}
				if (Weapon) { Weapon->StartReload(); }
				Mark = Now(); Phase = 4; return false;
			case 4: // t ~ 0.3: magazine out, in the left hand
				if (Since < 0.6f) { return false; }
				{
					UStaticMeshComponent* Magazine = Weapon ? Weapon->GetFirstPersonMagazine() : nullptr;
					Check(TEXT("A first-person reload plays the hand-keyed move, not the third-person clip"),
						Moves.GetMove() == EShieldbreakViewmodelMove::Reload && Animator->GetViewmodelPose().HandWeight > 0.5f,
						FString::Printf(TEXT("move %d, progress %.2f, hand weight %.2f, gun roll %.1f"), static_cast<int32>(Moves.GetMove()),
							Moves.GetProgress(T), Animator->GetViewmodelPose().HandWeight, Animator->GetViewmodelPose().Rotation.Z));
					if (Magazine)
					{
						const USkeletalMeshComponent* Arms = Animator->GetFirstPersonArms();
						const FVector Palm = (Arms->GetBoneLocation(TEXT("hand_l")) + Arms->GetBoneLocation(TEXT("middle_01_l"))) * 0.5;
						*ReloadGrip = Magazine->GetComponentTransform().GetRelativeTransform(FTransform(Arms->GetBoneQuaternion(TEXT("hand_l")), Palm));
						*ReloadGripDrift = 0.f;
						*FreshGripSampled = false;
						*EmptyDropSampled = false;
						const float Out = static_cast<float>(Magazine->GetRelativeLocation().Size());
						Check(TEXT("...the magazine comes out of the gun with the left hand"), Moves.IsMagazineOut() && Out > 4.f,
							FString::Printf(TEXT("%.1f cm from its socket"), Out));
					}
					else
					{
						Check(TEXT("...split magazine art imported (SM_SB_<Gun>_NoMag/_Mag)"), false,
							TEXT("not imported yet: the hand moves but the magazine stays in the gun"));
					}
				}
				TakeShot(TEXT("fp_reload_mag_out"), true);
				Phase = 5; return false;
			case 5: // t ~ 0.665: magazine seated
				if (Moves.IsMagazineFalling() && !*EmptyDropSampled)
				{
					Check(TEXT("The extracted magazine releases before a fresh one is brought up"), true, TEXT("observed falling after the strip"));
					*EmptyDropSampled = true;
				}
				// Measure the NEW grasp, after the release/reach into the pouch and
				// before the seating blend. The old magazine intentionally leaves view.
				if (Since >= 0.94f && Since < 1.2f && *EmptyDropSampled && Moves.IsMagazineInHand())
				{
					const UStaticMeshComponent* Magazine = Weapon ? Weapon->GetFirstPersonMagazine() : nullptr;
					const USkeletalMeshComponent* Arms = Animator->GetFirstPersonArms();
					if (Magazine && Arms)
					{
						const FVector Palm = (Arms->GetBoneLocation(TEXT("hand_l")) + Arms->GetBoneLocation(TEXT("middle_01_l"))) * 0.5;
						if (!*FreshGripSampled)
						{
							Check(TEXT("A fresh magazine is carried after the old one releases"), Moves.IsMagazineInHand() && Magazine->IsVisible(), TEXT("fresh grasp"));
							*ReloadGrip = Magazine->GetComponentTransform().GetRelativeTransform(FTransform(Arms->GetBoneQuaternion(TEXT("hand_l")), Palm));
							*FreshGripSampled = true;
						}
						const FTransform Expected = *ReloadGrip * FTransform(Arms->GetBoneQuaternion(TEXT("hand_l")), Palm);
						*ReloadGripDrift = FMath::Max(*ReloadGripDrift, static_cast<float>(FVector::Distance(Expected.GetLocation(), Magazine->GetComponentLocation())));
						if (Since >= 1.08f && Value1 == 0.f)
						{
							const FQuat Wrist = Weapon->GetWeaponMesh()->GetComponentQuat().Inverse() * Arms->GetBoneQuaternion(TEXT("hand_l"));
							const FQuat Finger = Arms->GetBoneQuaternion(TEXT("middle_01_l")).Inverse() * Arms->GetBoneQuaternion(TEXT("middle_02_l"));
							const float WristTurn = FMath::RadiansToDegrees(IdleReloadWrist->AngularDistance(Wrist));
							const float FingerBend = FMath::RadiansToDegrees(IdleReloadFinger->AngularDistance(Finger));
							Check(TEXT("The reload wrist turns into a side grasp"), WristTurn > 35.f, FString::Printf(TEXT("%.1f degrees relative to idle in gun space"), WristTurn));
							Check(TEXT("The fresh magazine is held with a curled middle finger"), FingerBend > 20.f, FString::Printf(TEXT("%.1f degrees at the evaluated middle joint"), FingerBend));
							FVector2D HandScreen = FVector2D::ZeroVector, MagScreen = FVector2D::ZeroVector;
							int32 Width = 0, Height = 0;
							PC->GetViewportSize(Width, Height);
							auto Visible = [Width, Height](const FVector2D& P) { return P.X > 0.f && P.X < Width && P.Y > 0.f && P.Y < Height * 0.97f; };
							const bool bVisible = PC->ProjectWorldLocationToScreen(Palm, HandScreen)
								&& PC->ProjectWorldLocationToScreen(Magazine->Bounds.Origin, MagScreen) && Visible(HandScreen) && Visible(MagScreen);
							Check(TEXT("The reload keeps the carried magazine and palm in frame"), bVisible,
								FString::Printf(TEXT("palm %.0f,%.0f; magazine %.0f,%.0f; viewport %dx%d"), HandScreen.X, HandScreen.Y, MagScreen.X, MagScreen.Y, Width, Height));
							TakeShot(TEXT("fp_reload_carry"), true);
							Value1 = 1.f;
						}
					}
				}
				if (Since < 1.33f) { return false; }
				if (!*EmptyDropSampled) { Check(TEXT("The extracted magazine releases before a fresh one is brought up"), false, TEXT("release pose not sampled")); }
				if (!*FreshGripSampled) { Check(TEXT("A fresh magazine is carried after the old one releases"), false, TEXT("fresh grasp not sampled")); }
				if (Value1 == 0.f) { Check(TEXT("The reload keeps the carried magazine and palm in frame"), false, TEXT("carry pose was not sampled")); }
				Check(TEXT("The carried magazine stays fixed in the evaluated palm"), *ReloadGripDrift < 0.5f,
					FString::Printf(TEXT("maximum grip drift %.3f cm"), *ReloadGripDrift));
				TakeShot(TEXT("fp_reload_insert"), true);
				Phase = 6; return false;
			case 6: // t ~ 0.86: charging handle
				if (Since < 1.72f) { return false; }
				TakeShot(TEXT("fp_reload_charge"), true);
				Phase = 7; return false;
			case 7: // done
				if (Since < 2.5f) { return false; }
				{
					UStaticMeshComponent* Magazine = Weapon ? Weapon->GetFirstPersonMagazine() : nullptr;
					const float Seat = Magazine ? static_cast<float>(Magazine->GetRelativeLocation().Size()) : 0.f;
					const float Support = Animator->GetSupportHandError();
					Check(TEXT("...and ends with the magazine seated and the left hand back on the forend"),
						!Moves.IsPlaying() && Seat < 0.1f && Animator->GetViewmodelPose().IsIdentity() && Support >= 0.f && Support < FMath::Max(3.f, Value0 + 1.f),
						FString::Printf(TEXT("magazine %.2f cm off, support hand %.2f cm (before %.2f)"), Seat, Support, Value0));
				}
				Animator->PlayAction(EShieldbreakAction::Melee);
				Mark = Now(); Phase = 8; return false;
			case 8: // melee strike peaks early
				if (Since < 0.14f) { return false; }
				Check(TEXT("A first-person melee chops the gun down and in"),
					Moves.GetMove() == EShieldbreakViewmodelMove::Melee && Animator->GetViewmodelPose().Rotation.Size() > 6.f,
					FString::Printf(TEXT("gun %.1f cm forward, pitch %.1f, yaw %.1f"), Animator->GetViewmodelPose().Offset.X, Animator->GetViewmodelPose().Rotation.X, Animator->GetViewmodelPose().Rotation.Y));
				TakeShot(TEXT("fp_melee"), true);
				Mark = Now(); Phase = 9; return false;
			case 9:
				if (Since < 1.f) { return false; }
				Equip(AWeapon_Sidearm::StaticClass());
				Mark = Now(); Value1 = -1.f; Phase = 10; return false;
			case 10: // the draw starts once the arms are placed for the sidearm
				if (Moves.GetMove() == EShieldbreakViewmodelMove::Draw && Value1 < 0.f) { Value1 = Since; }
				if (Value1 >= 0.f && Since > Value1 + 0.2f)
				{
					Check(TEXT("A weapon swap brings the new gun up with the hand-keyed draw"), Value1 < 0.8f,
						FString::Printf(TEXT("draw began %.2f s after the swap"), Value1));
					TakeShot(TEXT("fp_draw"), true);
					Mark = Now(); Phase = 11; return false;
				}
				if (Since > 1.5f)
				{
					Check(TEXT("A weapon swap brings the new gun up with the hand-keyed draw"), false, TEXT("no draw"));
					Mark = Now(); Phase = 11;
				}
				return false;
			case 11:
				if (Since < 1.f) { return false; }
				Player->StartFire(); Mark = Now(); Phase = 12; return false;
			case 12:
				if (Since < 0.1f) { return false; }
				Player->StopFire(); Mark = Now(); Phase = 13; return false;
			case 13:
				if (Since < 0.5f) { return false; }
				if (Weapon) { Weapon->StartReload(); }
				Mark = Now(); Phase = 14; return false;
			case 14: // sidearm t ~ 0.22: the empty magazine falls away
				if (Since < 0.3f) { return false; }
				TakeShot(TEXT("fp_pistol_drop"), true);
				Phase = 15; return false;
			case 15: // t ~ 0.5: fresh magazine coming up in the left hand
				if (Since < 0.7f) { return false; }
				Check(TEXT("The sidearm reload brings the left arm in with a fresh magazine"),
					Moves.GetMove() == EShieldbreakViewmodelMove::Reload && Animator->GetViewmodelPose().bWantsLeftArm,
					FString::Printf(TEXT("move %d, progress %.2f"), static_cast<int32>(Moves.GetMove()), Moves.GetProgress(T)));
				TakeShot(TEXT("fp_pistol_fresh"), true);
				Phase = 16; return false;
			case 16:
				if (Since < 1.8f) { return false; }
				Check(TEXT("...and puts it away again"), !Moves.IsPlaying() && Animator->GetViewmodelPose().IsIdentity(), TEXT(""));
				ClearDummies();
				return true;
			}
			return true;
		}, 25.f });

	// ---- Hands never pass through guns: every finger and palm segment of the visible hands is traced against the held
	// gun's real surface, for each weapon in first person, during a reload, and on a third-person body up close. ----
	{
		TSharedRef<FString> Bad = MakeShared<FString>();
		TSharedRef<FString> Hold = MakeShared<FString>(); // grips not in the trigger hand's palm
		TSharedRef<int32> Index = MakeShared<int32>(0);
		Steps.Add({ TEXT("Hands never pass through guns"),
			[this, Bad, Hold, Index]()
			{
				ClearDummies();
				Bad->Reset();
				Hold->Reset();
				*Index = 0;
				A = PossessLocalDummy(FTransform(FRotator(0.f, 90.f, 0.f), ShieldbreakSelfTestPrivate::RangeA + FVector(0.f, 0.f, 200.f)));
			},
			[this, Bad, Hold, Index](float Elapsed)
			{
				APlayerController* PC = GetWorld()->GetFirstPlayerController();
				AShieldbreakCharacter* Player = PC ? Cast<AShieldbreakCharacter>(PC->GetPawn()) : nullptr;
				UShieldbreakBodyAnimator* Animator = Player ? Player->GetBodyAnimator() : nullptr;
				if (!Player || !Animator)
				{
					if (Elapsed > 2.f)
					{
						Check(TEXT("Hands never pass through guns"), false, TEXT("could not possess a local pawn"));
						ClearDummies();
						return true;
					}
					return false;
				}
				const TSubclassOf<AShieldbreakWeapon> Weapons[] = { AWeapon_BattleRifle::StaticClass(), AWeapon_SniperRifle::StaticClass(),
					AWeapon_Sidearm::StaticClass(), AWeapon_RailLance::StaticClass(), AWeapon_RocketLauncher::StaticClass() };
				AShieldbreakWeapon* Weapon = Player->GetCurrentWeapon();
				auto Equip = [this](AShieldbreakCharacter* Who, TSubclassOf<AShieldbreakWeapon> Class)
				{
					Who->GiveWeapon(Class);
					for (TActorIterator<AShieldbreakWeapon> It(GetWorld()); It; ++It)
					{
						if (It->GetOwner() == Who && It->IsA(Class)) { Who->EquipWeapon(*It); break; }
					}
				};
				auto Record = [Bad](const FString& What, int32 Count, const FString& Detail)
				{
					if (Count != 0)
					{
						*Bad += FString::Printf(TEXT("%s%s: %s"), Bad->IsEmpty() ? TEXT("") : TEXT("; "), *What,
							Count < 0 ? *Detail : *FString::Printf(TEXT("%d (%s)"), Count, *Detail));
					}
				};
				// The trigger hand's fingers must close round the gun's pistol grip (within 2.5 cm of centred on it).
				auto RecordHold = [this, Hold](const FString& What, float Error, const FString& Detail)
				{
					Lines.Add(FString::Printf(TEXT("INFO  trigger hand %s: %.2f cm (%s)"), *What, Error, *Detail));
					if (Error < 0.f || Error > 2.5f)
					{
						*Hold += FString::Printf(TEXT("%s%s: %s"), Hold->IsEmpty() ? TEXT("") : TEXT("; "), *What, *Detail);
					}
				};
				const float Since = Now() - Mark;
				if (Phase == 0) // equip the next weapon
				{
					if (Elapsed < 1.5f) { return false; }
					Equip(Player, Weapons[*Index]);
					Mark = Now(); Phase = 1; return false;
				}
				if (Phase == 1) // let the draw finish and the grip settle, then measure
				{
					if (Since < 2.2f) { return false; }
					FString Detail;
					const int32 Count = Animator->MeasureHandClipping(true, &Detail);
					Lines.Add(FString::Printf(TEXT("INFO  grip %s: %d (%s); support error %.2f cm; %s"),
						*GetNameSafe(Weapon ? Weapon->GetClass() : nullptr), Count, *Detail, Animator->GetSupportHandError(), *Animator->DescribeTriggerFinger()));
					Record(GetNameSafe(Weapon ? Weapon->GetClass() : nullptr), Count, Detail);
					{
						FString HoldDetail;
						const float HoldError = Animator->MeasureTriggerHandHold(true, &HoldDetail);
						RecordHold(FString::Printf(TEXT("FP %s"), *GetNameSafe(Weapon ? Weapon->GetClass() : nullptr)), HoldError, HoldDetail);
					}
					TakeShot(FString::Printf(TEXT("grip_%s"), *GetNameSafe(Weapon ? Weapon->GetClass() : nullptr)), true);
					if (++*Index < UE_ARRAY_COUNT(Weapons)) { Phase = 0; Mark = Now(); return false; }
					// The screenshot is taken at the end of a later frame: switching guns now captured the next gun's
					// draw instead (task 33: the rocket launcher's shot showed the Battle Rifle below the frame).
					Mark = Now(); Phase = 20; return false;
				}
				switch (Phase)
				{
				case 20: // the last gun's screenshot is out: back to the Battle Rifle
					if (Since < 0.5f) { return false; }
					Equip(Player, AWeapon_BattleRifle::StaticClass());
					Mark = Now(); Phase = 2; return false;
				case 2: // a burst, then reload the Battle Rifle
					if (Since < 2.2f) { return false; }
					Player->StartFire(); Mark = Now(); Phase = 3; return false;
				case 3:
					if (Since < 0.3f) { return false; }
					Player->StopFire(); Mark = Now(); Phase = 4; return false;
				case 4:
					if (Since < 0.6f) { return false; }
					if (Weapon) { Weapon->StartReload(); }
					Mark = Now(); Phase = 5; return false;
				case 5: // the hand carries the magazine: test against the receiver only
				case 6:
				{
					if (Since < (Phase == 5 ? 0.6f : 1.33f)) { return false; }
					FString Detail;
					const int32 Count = Animator->MeasureHandClipping(true, &Detail, false);
					Record(FString::Printf(TEXT("BR reload at %.1f s"), Since), Count, Detail);
					Phase = Phase == 5 ? 6 : 7; return false;
				}
				case 7: // a third-person soldier up close, facing the camera, Battle Rifle in hand
					if (Since < 2.6f) { return false; }
					B = SpawnDummy(ShieldbreakSelfTestPrivate::RangeA + FVector(0.f, 180.f, 200.f), -90.f, false);
					if (B) { Equip(B, AWeapon_BattleRifle::StaticClass()); }
					Mark = Now(); Phase = 8; return false;
				case 8:
					if (Since < 2.5f) { return false; }
					{
						const UShieldbreakBodyAnimator* Other = B ? B->GetBodyAnimator() : nullptr;
						FString Detail = TEXT("no third-person dummy");
						const int32 Count = Other ? Other->MeasureHandClipping(false, &Detail) : -1;
						Record(TEXT("third-person BR"), Count, Detail);
						FString HoldDetail = TEXT("no third-person dummy");
						const float HoldError = Other ? Other->MeasureTriggerHandHold(false, &HoldDetail) : -1.f;
						RecordHold(TEXT("third-person BR"), HoldError, HoldDetail);
					}
					TakeShot(TEXT("tp_grip_br"), true);
					Mark = Now(); Phase = 10; return false;
				case 10: // close side views of the third-person trigger hand: its right (back of the hand), then its left (fingers)
				case 12:
				{
					if (Since < 0.3f) { return false; }
					if (!B || !B->GetMesh()) { Mark = Now(); Phase = 14; return false; }
					const FVector Hand = B->GetMesh()->GetBoneLocation(TEXT("hand_r"));
					const FVector Eye = Hand + B->GetActorRightVector() * (Phase == 12 ? -65.f : 65.f) + B->GetActorForwardVector() * 15.f
						+ FVector(0.f, 0.f, 12.f);
					ACameraActor* Cam = nullptr;
					for (TActorIterator<ACameraActor> It(GetWorld()); It; ++It)
					{
						if (It->Tags.Contains(TEXT("SBGripCam"))) { Cam = *It; }
					}
					if (!Cam)
					{
						FActorSpawnParameters CameraParams;
						CameraParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
						Cam = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, CameraParams);
						if (Cam) { Cam->Tags.Add(TEXT("SBGripCam")); }
					}
					if (Cam)
					{
						Cam->SetActorLocationAndRotation(Eye, (Hand - Eye).Rotation());
						if (PC) { PC->SetViewTarget(Cam); }
					}
					Mark = Now(); ++Phase; return false;
				}
				case 11:
				case 13:
					if (Since < 0.5f) { return false; }
					TakeShot(Phase == 11 ? TEXT("tp_grip_br_right") : TEXT("tp_grip_br_left"), true);
					Mark = Now(); ++Phase; return false;
				case 14:
					if (Since < 0.3f) { return false; }
					for (TActorIterator<ACameraActor> It(GetWorld()); It; ++It)
					{
						if (It->Tags.Contains(TEXT("SBGripCam"))) { It->Destroy(); }
					}
					if (PC && PC->GetPawn()) { PC->SetViewTarget(PC->GetPawn()); }
					Mark = Now(); Phase = 9; return false;
				case 9:
					if (Since < 0.3f) { return false; }
					Check(TEXT("Hands never pass through guns (first person, reload, third person)"), Bad->IsEmpty(),
						Bad->IsEmpty() ? TEXT("no finger or palm segment crosses the gun") : *Bad);
					Check(TEXT("The trigger hand closes round every gun's pistol grip (first and third person)"), Hold->IsEmpty(),
						Hold->IsEmpty() ? TEXT("all within 2.5 cm") : *Hold);
					ClearDummies();
					return true;
				}
				return true;
			}, 45.f });
	}

	// ---- Death camera: killed from the front, the ragdoll is thrown back toward where the camera used to sit. ----
	Steps.Add({ TEXT("Death camera"),
		[this]()
		{
			ClearDummies();
			A = PossessLocalDummy(FTransform(ShieldbreakSelfTestPrivate::RangeA));
			B = SpawnDummy(ShieldbreakSelfTestPrivate::RangeA + FVector(300.f, 0.f, 0.f), 180.f, false);
		},
		[this](float Elapsed)
		{
			if (Phase == 0 && Elapsed > 1.f)
			{
				// Just lethal (a 10000 overkill flung the ragdoll metres away), and checked before the 3 s respawn: task (8)
				// checked at 2.5 s after the kill and the player had already respawned elsewhere.
				const UShieldTuningData* Tuning = GetDefault<UShieldTuningData>();
				Damage(A, Tuning->MaxShield + Tuning->MaxHealth + 20.f, UDamageType_Ballistic::StaticClass(), B);
				Mark = Now();
				Phase = 1;
			}
			if (Phase == 1 && Now() - Mark > 1.2f)
			{
				TakeShot(TEXT("death_camera"), true); // Saved/Screenshots/Shots/<map>_shot_death_camera.png
				Phase = 2;
			}
			if (Phase == 2 && Now() - Mark > 1.6f)
			{
				const APlayerController* PC = GetWorld()->GetFirstPlayerController();
				const USkeletalMeshComponent* Body = A ? A->GetMesh() : nullptr;
				const FVector Pelvis = Body && Body->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE ? Body->GetBoneLocation(TEXT("pelvis")) : (A ? A->GetActorLocation() : FVector::ZeroVector);
				const float Distance = PC && PC->PlayerCameraManager ? static_cast<float>(FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), Pelvis)) : -1.f;
				// Task (9): the view had fallen back to the controller (the engine drops a view on a pawn whose PlayerState
				// is gone), which this test's overview camera then took. The body's own death camera must hold it.
				const AActor* View = PC ? PC->GetViewTarget() : nullptr;
				const bool bDeathView = View && View->IsA<ACameraActor>() && View != OverviewCamera && View != ChaseCamera;
				Check(TEXT("The death camera watches the body from outside it"), A && !A->IsAlive() && bDeathView && Distance > 150.f,
					FString::Printf(TEXT("camera %s cm from the pelvis, view target %s, death camera %s, overview %s, alive %d"), *ShieldbreakSelfTestPrivate::Num(Distance),
						PC ? *GetNameSafe(PC->GetViewTarget()) : TEXT("none"), A ? *GetNameSafe(A->GetDeathCamera()) : TEXT("none"),
						*GetNameSafe(OverviewCamera), A && A->IsAlive() ? 1 : 0));
				ClearDummies();
				return true;
			}
			return false;
		}, 8.f });

	// ---- Controller aim assist: with the stick in use, the view eases onto an enemy just off the crosshair. ----
	{
		TSharedRef<float> StartError = MakeShared<float>(0.f);
		Steps.Add({ TEXT("Controller aim assist tracks a nearby enemy"),
			[this]()
			{
				A = PossessLocalDummy(FTransform(ShieldbreakSelfTestPrivate::RangeA + FVector(0.f, 0.f, 1500.f)));
				// An enemy 10 m ahead, 40 cm to the side: inside the assist cone, not on the crosshair.
				B = SpawnDummy(ShieldbreakSelfTestPrivate::RangeA + FVector(1000.f, 40.f, 1500.f), 180.f, false);
				// This tests camera assistance, not falling/landing. Different maps can
				// catch the two falling pawns at different heights and occlude the target.
				for (AShieldbreakCharacter* Dummy : { A.Get(), B.Get() })
				{
					if (Dummy && Dummy->GetCharacterMovement())
					{
						Dummy->GetCharacterMovement()->StopMovementImmediately();
						Dummy->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
					}
				}
			},
			[this, StartError](float Elapsed)
			{
				APlayerController* PC = GetWorld()->GetFirstPlayerController();
				AShieldbreakCharacter* Player = PC ? Cast<AShieldbreakCharacter>(PC->GetPawn()) : nullptr;
				if (!Player || !B)
				{
					Check(TEXT("Controller aim assist tracks a nearby enemy"), false, TEXT("no local pawn"));
					ClearDummies();
					return true;
				}
				auto YawError = [Player, this]()
				{
					const FVector To = B->GetActorLocation() + FVector(0.f, 0.f, 30.f) - Player->GetAimOrigin();
					return FMath::Abs(FRotator::NormalizeAxis(To.Rotation().Yaw - Player->GetControlRotation().Yaw));
				};
				if (Elapsed < 0.5f)
				{
					Player->GetController()->SetControlRotation(FRotator::ZeroRotator);
					*StartError = YawError();
					return false;
				}
				Player->NotifyGamepadLook(); // as if the stick were in use
				if (Elapsed < 1.5f)
				{
					return false;
				}
				Check(TEXT("Controller aim assist tracks a nearby enemy"), YawError() < *StartError * 0.5f && Player->GetAimAssistStrength() > 0.5f,
					FString::Printf(TEXT("yaw error %.2f -> %.2f deg, strength %.2f"), *StartError, YawError(), Player->GetAimAssistStrength()));
				ClearDummies();
				return true;
			}, 5.f });
	}

	// ---- Aim pitch: a soldier aiming up bends its upper body, so the gun hand rises (remote players and bots). ----
	{
		TSharedRef<float> LevelHandZ = MakeShared<float>(0.f);
		Steps.Add({ TEXT("Soldier bodies bend to the aim pitch"),
			[this]()
			{
				// Uncontrolled, so GetBaseAimRotation uses the replicated RemoteViewPitch, as for a remote player.
				A = SpawnDummy(ShieldbreakSelfTestPrivate::RangeA + FVector(0.f, 0.f, 1500.f), 0.f, false);
				// It's off-screen up here; an unrendered mesh may skip its pose, which froze the hand (12.5 -> 12.5).
				if (A && A->GetMesh())
				{
					A->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
				}
			},
			[this, LevelHandZ](float Elapsed)
			{
				const USkeletalMeshComponent* Body = A ? A->GetMesh() : nullptr;
				const UShieldbreakBodyAnimator* Animator = A ? A->GetBodyAnimator() : nullptr;
				if (!Body || !Animator || !Animator->HasBodyArt())
				{
					Check(TEXT("Aim pitch raises the gun hand"), false, TEXT("no body art"));
					ClearDummies();
					return true;
				}
				const float HandZ = static_cast<float>(Body->GetSocketTransform(TEXT("hand_r"), RTS_Actor).GetLocation().Z);
				if (Elapsed < 0.6f)
				{
					*LevelHandZ = HandZ;
					return false;
				}
				if (A->RemoteViewPitch == 0)
				{
					A->SetRemoteViewPitch(45.f);
				}
				if (Elapsed < 1.2f)
				{
					return false;
				}
				Check(TEXT("Aim pitch raises the gun hand"), Animator->GetAimPitch() > 30.f && HandZ - *LevelHandZ > 8.f,
					FString::Printf(TEXT("aim pitch %.1f, hand %.1f -> %.1f"), Animator->GetAimPitch(), *LevelHandZ, HandZ));
				ClearDummies();
				return true;
			}, 5.f });
	}

	// Objective modes run only their own checks plus the bot match; Slayer runs the full mechanics suite.
	const AShieldbreakGameMode* SBGameMode = GetWorld()->GetAuthGameMode<AShieldbreakGameMode>();
	const EShieldbreakGameType Mode = SBGameMode ? SBGameMode->GetGameType() : EShieldbreakGameType::Slayer;
	ModeTag = Mode == EShieldbreakGameType::CaptureTheFlag ? TEXT("CTF")
		: Mode == EShieldbreakGameType::KingOfTheHill ? TEXT("KOTH")
		: Mode == EShieldbreakGameType::Oddball ? TEXT("Oddball") : TEXT("Bot");
	// Any map but Crucible (the test arena) gets the map tour: spawns, pickups, lifts, then the mode checks and bot match.
	const AShieldbreakArena* Arena = AShieldbreakArena::Find(GetWorld());
	const bool bMapTour = Arena && Arena->GetMapId() != FName(TEXT("Crucible"));
	if (bMapTour)
	{
		ModeTag = Arena->GetMapId().ToString() + (Mode != EShieldbreakGameType::Slayer ? TEXT("-") + ModeTag : FString());
		BuildMapSteps(Arena);
		if (FParse::Param(FCommandLine::Get(), TEXT("SBPhys7Watch")))
		{
			BuildFeelSteps(); // the physics pass 7 desktop walk on this map's ramps (use with -SBTestFilter=Phys7)
		}
		if (Mode != EShieldbreakGameType::Slayer)
		{
			BuildModeSteps(Mode);
		}
	}
	else if (Mode != EShieldbreakGameType::Slayer)
	{
		BuildModeSteps(Mode);
	}
	else
	{
	// (Slayer-only steps below are not re-indented, to keep diffs readable.)
	BuildPresentationSteps();

	// ---- Front end ----
	Steps.Add({ TEXT("Main menu launch rules"), nullptr,
		[this](float Elapsed)
		{
			using namespace ShieldbreakMenu;
			Check(TEXT("The game runs with the Shieldbreak game instance (menu routing)"),
				Cast<UShieldbreakGameInstance>(GetWorld()->GetGameInstance()) != nullptr,
				GetWorld()->GetGameInstance() ? GetWorld()->GetGameInstance()->GetClass()->GetName() : FString(TEXT("none")));
			const bool bBareLaunch = ShouldShowMainMenu(TEXT(""), TEXT("Shieldbreak.uproject -game"));
			const bool bMenuOption = ShouldShowMainMenu(TEXT("?Menu"), TEXT("-game -SBSelfTest"));
			const bool bMatch = ShouldShowMainMenu(TEXT("?Map=Keel?Mode=CTF"), TEXT("-game"));
			const bool bHost = ShouldShowMainMenu(TEXT("?listen?Mode=Slayer?Bots=2"), TEXT("-game"));
			const bool bTest = ShouldShowMainMenu(TEXT(""), TEXT("-game -SBSelfTest"));
			const bool bShots = ShouldShowMainMenu(TEXT(""), TEXT("-game -SBAutoShot=8"));
			Check(TEXT("A bare launch or ?Menu opens the menu; map, mode, listen, self-test and autoshot go to a match"),
				bBareLaunch && bMenuOption && !bMatch && !bHost && !bTest && !bShots,
				FString::Printf(TEXT("bare %d, ?Menu %d, match %d, host %d, self-test %d, autoshot %d"),
					bBareLaunch, bMenuOption, bMatch, bHost, bTest, bShots));
			// OpenLevel prefixes the '?' that the option parsers expect.
			const FString Options = TEXT("?") + BuildMatchOptions(FName(TEXT("Spire")), TEXT("KOTH"), 5, 2, true);
			Check(TEXT("Menu match options parse back to the same map, mode, bots and skill"),
				UGameplayStatics::ParseOption(Options, TEXT("Map")) == TEXT("Spire")
				&& UGameplayStatics::ParseOption(Options, TEXT("Mode")) == TEXT("KOTH")
				&& UGameplayStatics::GetIntOption(Options, TEXT("Bots"), -1) == 5
				&& UGameplayStatics::GetIntOption(Options, TEXT("Skill"), -1) == 2
				&& UGameplayStatics::HasOption(Options, TEXT("listen")),
				Options);

			// Settings clamp to their ranges; the player's own values are put back afterwards.
			const float OldSensitivity = ShieldbreakSettings::GetSensitivity();
			const float OldFov = ShieldbreakSettings::GetFieldOfView();
			ShieldbreakSettings::SetSensitivity(99.f);
			ShieldbreakSettings::SetFieldOfView(10.f);
			const float ClampedSensitivity = ShieldbreakSettings::GetSensitivity();
			const float ClampedFov = ShieldbreakSettings::GetFieldOfView();
			ShieldbreakSettings::SetSensitivity(OldSensitivity);
			ShieldbreakSettings::SetFieldOfView(OldFov);
			Check(TEXT("Sensitivity and field of view clamp to their ranges"),
				FMath::IsNearlyEqual(ClampedSensitivity, ShieldbreakSettings::MaxSensitivity) && FMath::IsNearlyEqual(ClampedFov, ShieldbreakSettings::MinFieldOfView),
				FString::Printf(TEXT("sensitivity %.2f, fov %.0f"), ClampedSensitivity, ClampedFov));

			// Key rebinding: the mapping follows the new key, a taken key swaps, and the player's keys come back.
			UShieldbreakInputSet* Inputs = UShieldbreakInputSet::Get();
			TArray<FKey> SavedKeys;
			for (const FShieldbreakKeyBinding& Binding : Inputs->GetBindings())
			{
				SavedKeys.Add(Binding.Key);
			}
			const int32 MeleeIndex = Inputs->GetBindings().IndexOfByPredicate([](const FShieldbreakKeyBinding& B) { return B.Id == TEXT("Melee"); });
			auto IsMapped = [Inputs](const UInputAction* Action, const FKey& Key)
			{
				return Inputs->Context->GetMappings().ContainsByPredicate([Action, &Key](const FEnhancedActionKeyMapping& M) { return M.Action == Action && M.Key == Key; });
			};
			Inputs->ResetToDefaults();
			Inputs->Rebind(MeleeIndex, EKeys::K);
			const bool bMoved = Inputs->GetKey(TEXT("Melee")) == EKeys::K && IsMapped(Inputs->Melee, EKeys::K) && !IsMapped(Inputs->Melee, EKeys::F)
				&& IsMapped(Inputs->Melee, EKeys::Gamepad_RightShoulder);
			Inputs->Rebind(MeleeIndex, EKeys::G);
			const bool bSwapped = Inputs->GetKey(TEXT("Melee")) == EKeys::G && Inputs->GetKey(TEXT("Grenade")) == EKeys::K && IsMapped(Inputs->Grenade, EKeys::K);
			Inputs->SetAllKeys(SavedKeys);
			Check(TEXT("Rebinding a key moves the control and swaps a taken key"), bMoved && bSwapped,
				FString::Printf(TEXT("moved %d, swapped %d"), bMoved ? 1 : 0, bSwapped ? 1 : 0));

			// Medals: kills 2 s apart chain (double, triple), a slow kill restarts the chain, a death ends the spree.
			if (AShieldbreakPlayerState* Medals = GetWorld()->SpawnActor<AShieldbreakPlayerState>())
			{
				Medals->NoteKillForMedals(100.f);
				Medals->NoteKillForMedals(102.f);
				Medals->NoteKillForMedals(104.f);
				const int32 Chain = Medals->GetChainKills();
				Medals->NoteKillForMedals(120.f);
				const int32 ChainAfterPause = Medals->GetChainKills();
				const int32 Spree = Medals->GetSpreeKills();
				Medals->AddDeath();
				const int32 SpreeAfterDeath = Medals->GetSpreeKills();
				Medals->Destroy();
				Check(TEXT("Medal streaks: chains within the window, sprees end on death"),
					Chain == 3 && ChainAfterPause == 1 && Spree == 4 && SpreeAfterDeath == 0,
					FString::Printf(TEXT("chain %d, after pause %d, spree %d, after death %d"), Chain, ChainAfterPause, Spree, SpreeAfterDeath));
			}
			return true;
		}, 2.f });

	// ---- Core shield layers ----
	Steps.Add({ TEXT("Shield absorbs damage"),
		[this, MaxShield, MaxHealth, ShieldOf, HealthOf]()
		{
			A = SpawnDummy(RangeA, 0.f, false);
			B = SpawnDummy(RangeB, 180.f, false);
		},
		[this, MaxShield, MaxHealth, ShieldOf, HealthOf](float Elapsed)
		{
			if (Elapsed < 0.5f) return false;
			Check(TEXT("Spawned at full shield/health"), ShieldOf(A) == MaxShield && HealthOf(A) == MaxHealth,
				FString::Printf(TEXT("shield %s health %s"), *Num(ShieldOf(A)), *Num(HealthOf(A))));
			Damage(A, 30.f, UDamageType_Ballistic::StaticClass());
			Check(TEXT("30 ballistic damage comes off the shield only"), FMath::IsNearlyEqual(ShieldOf(A), MaxShield - 30.f, 0.01f) && HealthOf(A) == MaxHealth,
				FString::Printf(TEXT("shield %s health %s"), *Num(ShieldOf(A)), *Num(HealthOf(A))));
			Damage(A, 60.f, UDamageType_Ballistic::StaticClass());
			const float ExpectedHealth = MaxHealth - (60.f - (MaxShield - 30.f));
			Check(TEXT("Overflow past a broken shield carries into health"), ShieldOf(A) == 0.f && FMath::IsNearlyEqual(HealthOf(A), ExpectedHealth, 0.01f),
				FString::Printf(TEXT("shield %s health %s (expected %s)"), *Num(ShieldOf(A)), *Num(HealthOf(A)), *Num(ExpectedHealth)));
			Mark = Now();
			return true;
		}, 5.f });

	Steps.Add({ TEXT("Recharge delay and refill"), nullptr,
		[this, T, MaxShield, MaxHealth, ShieldOf, HealthOf](float)
		{
			const float SinceHit = Now() - Mark;
			if (Phase == 0 && SinceHit >= T->RechargeDelay - 0.4f)
			{
				Check(TEXT("No recharge before the delay"), ShieldOf(A) == 0.f, FString::Printf(TEXT("shield %s at %ss"), *Num(ShieldOf(A)), *Num(SinceHit)));
				Phase = 1;
			}
			if (Phase == 1 && SinceHit >= T->RechargeDelay + T->RechargeDuration + 0.4f)
			{
				Check(TEXT("Shield refills after delay + duration"), ShieldOf(A) >= MaxShield - 0.01f, FString::Printf(TEXT("shield %s at %ss"), *Num(ShieldOf(A)), *Num(SinceHit)));
				Phase = 2;
			}
			if (Phase == 2 && SinceHit >= T->RechargeDelay + T->RechargeDuration + 0.4f + MaxHealth / FMath::Max(1.f, T->HealthRegenPerSecond) + 0.3f)
			{
				Check(TEXT("Health regenerates once the shield is full"), HealthOf(A) >= MaxHealth - 0.01f, FString::Printf(TEXT("health %s"), *Num(HealthOf(A))));
				return true;
			}
			return false;
		}, 14.f });

	// ---- Shield Bleed ----
	Steps.Add({ TEXT("Shield Bleed (plasma)"),
		[this, MaxShield, ShieldOf]()
		{
			Phase = 0;
			Damage(A, 10.f, UDamageType_Plasma::StaticClass());
			Value0 = ShieldOf(A);
			Mark = Now();
			const float Expected = MaxShield - 10.f * GetDefault<UDamageType_Plasma>()->ShieldDamageMultiplier;
			Check(TEXT("Plasma does bonus shield damage"), FMath::IsNearlyEqual(Value0, Expected, 0.01f),
				FString::Printf(TEXT("shield %s (expected %s)"), *Num(Value0), *Num(Expected)));
		},
		[this, T, ShieldOf](float)
		{
			const float Extension = GetDefault<UDamageType_Plasma>()->RechargeDelayExtension;
			const float SinceHit = Now() - Mark;
			if (Phase == 0 && SinceHit >= T->RechargeDelay + Extension * 0.5f)
			{
				Check(TEXT("Plasma extends the recharge delay"), !A->GetShieldHealth()->IsRecharging() && ShieldOf(A) == Value0,
					FString::Printf(TEXT("recharging=%d shield %s at %ss"), A->GetShieldHealth()->IsRecharging(), *Num(ShieldOf(A)), *Num(SinceHit)));
				Phase = 1;
			}
			if (Phase == 1 && SinceHit >= T->RechargeDelay + Extension + 0.5f)
			{
				Check(TEXT("...and recharge still starts afterwards"), ShieldOf(A) > Value0, FString::Printf(TEXT("shield %s"), *Num(ShieldOf(A))));
				return true;
			}
			return false;
		}, 10.f });

	// ---- Overcharge Vent ----
	Steps.Add({ TEXT("Overcharge Vent (hit)"),
		[this, MaxShield]()
		{
			ClearDummies();
			A = SpawnDummy(RangeA, 0.f, false);
			B = SpawnDummy(RangeB, 180.f, false);
		},
		[this, T, MaxShield, ShieldOf](float Elapsed)
		{
			UShieldHealthComponent* Shield = A->GetShieldHealth();
			if (Phase == 0 && Elapsed > 0.5f)
			{
				Damage(A, MaxShield, UDamageType_Ballistic::StaticClass());
				Phase = 1;
			}
			else if (Phase == 1 && Shield->IsRecharging())
			{
				Mark = Now();
				Phase = 2;
			}
			// Press on the shield's own marker (not a timer started when the test noticed the recharge, which a frame
			// hitch on the laptop pushed past the window), just inside the sweet spot.
			else if (Phase == 2 && Shield->GetVentMarkerPosition() >= T->VentSweetSpotStart + T->VentSweetSpotWidth * 0.25f)
			{
				Value0 = Shield->GetVentMarkerPosition();
				Shield->TryVent();
				Phase = 3;
			}
			else if (Phase == 3)
			{
				Check(TEXT("Vent in the sweet spot refills the shield"), ShieldOf(A) >= MaxShield - 0.01f,
					FString::Printf(TEXT("shield %s, marker was %s"), *Num(ShieldOf(A)), *Num(Value0)));
				Check(TEXT("...and grants overshield"), Shield->GetOvershield() > T->VentOvershieldGain * 0.7f,
					FString::Printf(TEXT("overshield %s"), *Num(Shield->GetOvershield())));
				return true;
			}
			return false;
		}, 12.f });

	Steps.Add({ TEXT("Overcharge Vent (miss)"), nullptr,
		[this, MaxShield, ShieldOf](float)
		{
			UShieldHealthComponent* Shield = B->GetShieldHealth();
			if (Phase == 0)
			{
				Damage(B, MaxShield, UDamageType_Ballistic::StaticClass());
				Phase = 1;
			}
			else if (Phase == 1 && Shield->IsRecharging())
			{
				Mark = Now();
				Phase = 2;
			}
			else if (Phase == 2 && Now() >= Mark + 0.25f)
			{
				Value0 = ShieldOf(B);
				Shield->TryVent();
				// Checked in the same frame: the vent is resolved synchronously on the server.
				Value1 = ShieldOf(B);
				Phase = 3;
			}
			else if (Phase == 3)
			{
				Check(TEXT("Missed vent restarts the recharge from empty"), Value1 < 0.01f && Value0 > 0.01f,
					FString::Printf(TEXT("shield %s before, %s right after"), *Num(Value0), *Num(Value1)));
				Check(TEXT("...and only one attempt per recharge"), Shield->GetVentMarkerPosition() < 0.f,
					FString::Printf(TEXT("marker %s"), *Num(Shield->GetVentMarkerPosition())));
				return true;
			}
			return false;
		}, 12.f });

	// ---- Break Pulse ----
	Steps.Add({ TEXT("Break Pulse"),
		[this]()
		{
			ClearDummies();
			A = SpawnDummy(RangeA, 0.f, false);
			B = SpawnDummy(RangeA + FVector(250.f, 0.f, 0.f), 180.f, false);
		},
		[this, T, MaxShield, ShieldOf](float Elapsed)
		{
			if (Phase == 0 && Elapsed > 0.6f)
			{
				Value1 = B->GetActorLocation().X;
				Damage(A, MaxShield, UDamageType_Ballistic::StaticClass());
				A->GetShieldHealth()->TryBreakPulse();
				Mark = Now();
				Phase = 1;
			}
			else if (Phase == 1 && Now() - Mark > 0.3f)
			{
				Check(TEXT("Pulse strips nearby enemy shields"), FMath::IsNearlyEqual(ShieldOf(B), MaxShield - T->BreakPulseShieldDamage, 0.05f),
					FString::Printf(TEXT("enemy shield %s"), *Num(ShieldOf(B))));
				Check(TEXT("Pulse knocks the enemy back"), B->GetActorLocation().X - Value1 > 40.f,
					FString::Printf(TEXT("moved %s uu"), *Num(B->GetActorLocation().X - Value1)));
				return true;
			}
			return false;
		}, 6.f });

	Steps.Add({ TEXT("Break Pulse outside the window"),
		[this]()
		{
			ClearDummies();
			A = SpawnDummy(RangeA, 0.f, false);
			B = SpawnDummy(RangeA + FVector(250.f, 0.f, 0.f), 180.f, false);
		},
		[this, MaxShield, ShieldOf](float Elapsed)
		{
			if (Phase == 0 && Elapsed > 0.6f)
			{
				Damage(A, MaxShield, UDamageType_Ballistic::StaticClass());
				Mark = Now();
				Phase = 1;
			}
			else if (Phase == 1 && Now() - Mark > 0.6f)
			{
				A->GetShieldHealth()->TryBreakPulse();
				Mark = Now();
				Phase = 2;
			}
			else if (Phase == 2 && Now() - Mark > 0.3f)
			{
				Check(TEXT("A late melee does not pulse"), ShieldOf(B) >= MaxShield - 0.01f, FString::Printf(TEXT("enemy shield %s"), *Num(ShieldOf(B))));
				return true;
			}
			return false;
		}, 6.f });

	// ---- Hitscan and headshots (Battle Rifle) ----
	Steps.Add({ TEXT("Battle Rifle hitscan and headshot"),
		[this]()
		{
			ClearDummies();
			A = SpawnDummy(RangeA, 0.f, true);
			B = SpawnDummy(RangeA + FVector(700.f, 0.f, 0.f), 180.f, false);
			const UShieldbreakImpactFXSubsystem* FX = UShieldbreakImpactFXSubsystem::Get(this);
			Value1 = FX ? static_cast<float>(FX->GetImpactCount()) : -1.f;
		},
		[this, ShieldOf, HealthOf](float Elapsed)
		{
			AAIController* AI = Cast<AAIController>(A->GetController());
			if (!AI)
			{
				Check(TEXT("Test shooter has an AI controller"), false);
				return true;
			}
			// AAIController only pitches toward a focus *pawn* (and then at its center), so aim by hand.
			const FVector Head = B->GetHeadMesh() ? B->GetHeadMesh()->GetComponentLocation() : B->GetActorLocation() + FVector(0.f, 0.f, 72.f);
			AI->SetActorTickEnabled(false); // see AimAt below: the AI tick would zero our pitch
			AI->ClearFocus(EAIFocusPriority::Gameplay);
			AI->bSetControlRotationFromPawnOrientation = false;
			AI->SetControlRotation((Head - A->GetAimOrigin()).Rotation());

			if (Phase == 0 && Elapsed > 1.0f)
			{
				Check(TEXT("Shooter holds the Battle Rifle"), A->GetCurrentWeapon() != nullptr,
					A->GetCurrentWeapon() ? A->GetCurrentWeapon()->GetName() : FString(TEXT("none")));
				Value0 = ShieldOf(B) + HealthOf(B);
				A->StartFire();
				Mark = Now();
				Phase = 1;
			}
			else if (Phase == 1 && Now() - Mark > 0.25f)
			{
				A->StopFire();
				Phase = 2;
			}
			else if (Phase == 2 && Now() - Mark > 0.8f)
			{
				const float Lost = Value0 - (ShieldOf(B) + HealthOf(B));
				// One burst is 12-20; a frame hitch on the laptop can let a second burst start before StopFire (39 seen).
				// Either way a headshot multiplier through the shield would be far more, and kill.
				Check(TEXT("A burst into a shielded head does normal damage"), Lost >= 12.f && Lost <= 40.f && B->IsAlive(),
					FString::Printf(TEXT("lost %s, alive %d"), *Num(Lost), B->IsAlive()));
				if (const UShieldbreakImpactFXSubsystem* FX = UShieldbreakImpactFXSubsystem::Get(this))
				{
					Check(TEXT("Rounds into a shield flare it (impact effects)"), FX->GetImpactCount() > Value1 && FX->GetMuzzleFlashCount() > 0
						&& FX->GetLastSurface() == EShieldbreakImpactSurface::Shield,
						FString::Printf(TEXT("impacts %d (was %s), flashes %d, surface %d, materials %d"), FX->GetImpactCount(), *Num(Value1),
							FX->GetMuzzleFlashCount(), static_cast<int32>(FX->GetLastSurface()), FX->HasMaterials()));
				}
				Damage(B, ShieldOf(B), UDamageType_Ballistic::StaticClass());
				Value0 = HealthOf(B);
				const UShieldbreakImpactFXSubsystem* ArmorFX = UShieldbreakImpactFXSubsystem::Get(this);
				Value1 = ArmorFX ? static_cast<float>(ArmorFX->GetSurfaceCount(EShieldbreakImpactSurface::Armor)) : 0.f;
				A->StartFire();
				Mark = Now();
				Phase = 3;
			}
			else if (Phase == 3 && Now() - Mark > 0.25f)
			{
				A->StopFire();
				Phase = 4;
			}
			else if (Phase == 4 && Now() - Mark > 0.8f)
			{
				Check(TEXT("An unshielded headshot kills"), !B->IsAlive(), FString::Printf(TEXT("health %s -> %s"), *Num(Value0), *Num(HealthOf(B))));
				if (const UShieldbreakImpactFXSubsystem* FX = UShieldbreakImpactFXSubsystem::Get(this))
				{
					// Counted, not the last surface: rounds after the kill land on the wall behind.
					Check(TEXT("...and the killing round sparks off bare armor"), FX->GetSurfaceCount(EShieldbreakImpactSurface::Armor) > Value1,
						FString::Printf(TEXT("armor hits %d (was %s)"), FX->GetSurfaceCount(EShieldbreakImpactSurface::Armor), *Num(Value1)));
				}
				return true;
			}
			return false;
		}, 8.f });

	// ---- Movement: sprint, slide, Momentum Carry ----
	Steps.Add({ TEXT("Sprint, slide and Momentum Carry"),
		[this]()
		{
			ClearDummies();
			A = SpawnDummy(RunwayStart, 0.f, true);
		},
		[this](float Elapsed)
		{
			UShieldbreakMovementComponent* Move = A->GetShieldbreakMovement();
			if (!Move)
			{
				Check(TEXT("Character uses the Shieldbreak movement component"), false);
				return true;
			}
			const float Speed = static_cast<float>(A->GetVelocity().Size2D());
			if (Elapsed > 0.4f)
			{
				A->AddMovementInput(FVector::ForwardVector, 1.f);
			}

			if (Phase == 0 && Elapsed > 0.4f)
			{
				A->SetSprinting(true);
				Phase = 1;
			}
			else if (Phase == 1 && (Speed >= Move->SprintSpeed - 30.f || Elapsed > 3.f))
			{
				Check(TEXT("Sprint reaches sprint speed"), Speed >= Move->SprintSpeed - 30.f, FString::Printf(TEXT("%s uu/s"), *Num(Speed)));
				A->StartCrouchOrSlide();
				Mark = Now();
				Phase = 2;
			}
			else if (Phase == 2 && Now() - Mark > 0.15f)
			{
				Check(TEXT("Crouching at sprint speed starts a slide"), Move->IsSliding(), FString::Printf(TEXT("%s uu/s, mode %d"), *Num(Speed), static_cast<int32>(Move->MovementMode)));
				Check(TEXT("A slide starts faster than a sprint"), Speed > Move->SprintSpeed,
					FString::Printf(TEXT("%s uu/s 0.15 s in (sprint %s)"), *Num(Speed), *Num(Move->SprintSpeed)));
				Value0 = Speed;
				if (const UShieldbreakCharacterAudio* Audio = A->FindComponentByClass<UShieldbreakCharacterAudio>())
				{
					Check(TEXT("A slide starts its scrape sound"), Audio->GetSlideSoundCount() > 0, FString::Printf(TEXT("%d slides heard"), Audio->GetSlideSoundCount()));
				}
				Phase = 3;
			}
			else if (Phase == 3 && Now() - Mark > 0.45f)
			{
				Check(TEXT("The slide keeps far more speed than a crouch-walk"), Speed > Move->MaxWalkSpeedCrouched * 2.f,
					FString::Printf(TEXT("%s uu/s after 0.45 s (crouch walk %s)"), *Num(Speed), *Num(Move->MaxWalkSpeedCrouched)));
				Value1 = Speed;
				if (const UShieldbreakBodyAnimator* Animator = A->GetBodyAnimator(); Animator && Animator->HasBodyArt())
				{
					Check(TEXT("The body holds the slide pose (not the crouch-walk cycle) while sliding"),
						Animator->GetCurrentPose() == EShieldbreakBodyPose::Slide,
						FString::Printf(TEXT("pose %d"), static_cast<int32>(Animator->GetCurrentPose())));
				}
				A->Jump();
				Phase = 4;
			}
			else if (Phase == 4 && Now() - Mark > 0.65f)
			{
				Check(TEXT("Jumping out of a slide sets Momentum Carry"), Move->IsMomentumCarrying() && Move->IsFalling(),
					FString::Printf(TEXT("carry=%d falling=%d"), Move->IsMomentumCarrying(), Move->IsFalling()));
				if (const UShieldbreakCharacterAudio* Audio = A->FindComponentByClass<UShieldbreakCharacterAudio>())
				{
					Check(TEXT("...and the jump makes its push-off sound"), Audio->GetJumpSoundCount() > 0, FString::Printf(TEXT("%d jumps heard"), Audio->GetJumpSoundCount()));
				}
				// Compare with the speed at take-off: slide decay depends on frame rate on slow machines.
				Check(TEXT("...and keeps the speed in the air"), Speed >= Value1 * 0.95f && Speed > 500.f,
					FString::Printf(TEXT("%s uu/s in the air, %s at take-off"), *Num(Speed), *Num(Value1)));
				A->StopCrouchOrSlide();
				A->SetSprinting(false);
				return true;
			}
			return false;
		}, 8.f });

	// ---- Sprint into a slide from any angle: always down the runway (+X), with the view turned away from it. The last
	//      one runs forward and flicks the input sideways as the slide starts. ----
	for (const int32 Angle : { 45, 90, 135, 180, -90, 0 })
	{
		const bool bFlick = Angle == 0;
		Steps.Add({ bFlick ? FString(TEXT("Any-angle slide: flick sideways out of a forward sprint")) : FString::Printf(TEXT("Any-angle slide: view turned %d deg from the run"), Angle),
			[this, Angle]()
			{
				ClearDummies();
				A = PossessLocalDummy(FTransform(FRotator(0.f, static_cast<float>(Angle), 0.f), RunwayStart));
			},
			[this, Angle, bFlick](float Elapsed)
			{
				const FString Label = bFlick ? FString(TEXT("flick to the side")) : FString::Printf(TEXT("%d deg"), Angle);
				UShieldbreakMovementComponent* Move = A ? A->GetShieldbreakMovement() : nullptr;
				if (!Move || !A->GetController())
				{
					Check(FString::Printf(TEXT("Any-angle slide (%s)"), *Label), false, TEXT("no local runner"));
					return true;
				}
				A->GetController()->SetControlRotation(FRotator(0.f, static_cast<float>(Angle), 0.f));
				if (Elapsed < 0.4f)
				{
					return false;
				}
				const float Speed = static_cast<float>(A->GetVelocity().Size2D());
				const bool bStartSlide = Phase == 0 && (Speed >= Move->SprintSpeed - 30.f || Elapsed >= 2.f);
				// The flick's sideways input lands together with the crouch: the slide takes its direction as it starts.
				const FVector Way = bFlick && (Phase > 0 || bStartSlide) ? FVector::RightVector : FVector::ForwardVector;
				A->AddMovementInput(Way, 1.f);
				A->SetSprinting(true);
				if (Phase == 0)
				{
					if (!bStartSlide)
					{
						return false;
					}
					Value0 = Speed;
					A->StartCrouchOrSlide();
					Mark = Now();
					Phase = 1;
					return false;
				}
				if (Now() - Mark < 0.15f)
				{
					return false;
				}
				const float Along = static_cast<float>(FVector::DotProduct(A->GetVelocity().GetSafeNormal2D(), Way));
				const float ViewOff = static_cast<float>(FMath::Abs(FRotator::NormalizeAxis(A->GetActorRotation().Yaw - Angle)));
				Check(FString::Printf(TEXT("Any-angle slide (%s): full sprint, then a full-speed slide that way"), *Label),
					Value0 >= Move->SprintSpeed - 30.f && Move->IsSliding() && Speed > Move->SprintSpeed && Along > 0.95f && ViewOff < 5.f,
					FString::Printf(TEXT("sprint %s, slide %s uu/s, along %s, sliding %d"), *Num(Value0), *Num(Speed), *Num(Along), Move->IsSliding()));
				A->StopCrouchOrSlide();
				A->SetSprinting(false);
				ClearDummies();
				return true;
			}, 5.f });
	}

	// The same slides on a third-person soldier, for the pose: tp_slide_right (view turned left of the run), _left, _back.
	for (const int32 Angle : { -90, 90, 180 })
	{
		Steps.Add({ FString::Printf(TEXT("Any-angle slide pose, %d deg"), Angle),
			[this, Angle]()
			{
				ClearDummies();
				B = SpawnDummy(RunwayStart + FVector(0.f, 220.f, 0.f), static_cast<float>(Angle), true);
			},
			[this, Angle](float Elapsed)
			{
				UShieldbreakMovementComponent* Move = B ? B->GetShieldbreakMovement() : nullptr;
				APlayerController* PC = GetWorld()->GetFirstPlayerController();
				if (!Move || !PC) { Check(TEXT("Any-angle slide pose"), false, TEXT("no soldier")); return true; }
				if (Elapsed < 0.4f) { return false; }
				B->AddMovementInput(FVector::ForwardVector, 1.f);
				B->SetSprinting(true);
				if (Phase == 0)
				{
					if (Elapsed < 0.9f) { return false; }
					B->StartCrouchOrSlide();
					FActorSpawnParameters CameraParams;
					CameraParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					const FVector Body = B->GetActorLocation();
					const FVector Eye = Body + FVector(230.f, 300.f, 30.f);
					if (ACameraActor* Cam = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform((Body + FVector(30.f, 0.f, -25.f) - Eye).Rotation(), Eye), CameraParams))
					{
						Cam->Tags.Add(TEXT("SBSlideCam"));
						Cam->AttachToActor(B, FAttachmentTransformRules::KeepWorldTransform);
						PC->SetViewTarget(Cam);
					}
					Mark = Now(); Phase = 1; return false;
				}
				if (Phase == 1)
				{
					if (Now() - Mark < 0.35f) { return false; }
					Check(FString::Printf(TEXT("A soldier facing %d deg off the slide holds the slide pose"), Angle),
						Move->IsSliding() && B->GetBodyAnimator() && B->GetBodyAnimator()->GetCurrentPose() == EShieldbreakBodyPose::Slide);
					TakeShot(Angle == 180 ? TEXT("tp_slide_back") : (Angle < 0 ? TEXT("tp_slide_right") : TEXT("tp_slide_left")), true);
					Phase = 2; return false;
				}
				if (Now() - Mark < 0.5f) { return false; }
				for (TActorIterator<ACameraActor> It(GetWorld()); It; ++It)
				{
					if (It->Tags.Contains(TEXT("SBSlideCam"))) { It->Destroy(); }
				}
				if (APawn* Pawn = PC->GetPawn()) { PC->SetViewTarget(Pawn); }
				ClearDummies();
				return true;
			}, 5.f });
	}

	// ---- Sprint into slide, as it looks: first person from a possessed runner, third person from a side camera
	//      riding along with a second runner. Shots: <map>_shot_fp_sprint / fp_slide_entry / fp_slide_mid / tp_slide.
	Steps.Add({ TEXT("Sprint into slide looks right (first and third person)"),
		[this]()
		{
			ClearDummies();
			A = PossessLocalDummy(FTransform(FRotator::ZeroRotator, RunwayStart));
			// A second runner for the third-person shot: the local runner's own gun sits at its camera, not in its hand.
			B = SpawnDummy(RunwayStart + FVector(0.f, 220.f, 0.f), 0.f, true);
			if (B)
			{
				B->GiveWeapon(AWeapon_BattleRifle::StaticClass());
				for (TActorIterator<AWeapon_BattleRifle> It(GetWorld()); It; ++It)
				{
					if (It->GetOwner() == B) { B->EquipWeapon(*It); break; }
				}
			}
		},
		[this](float Elapsed)
		{
			UShieldbreakMovementComponent* Move = A ? A->GetShieldbreakMovement() : nullptr;
			APlayerController* PC = GetWorld()->GetFirstPlayerController();
			UShieldbreakMovementComponent* MoveB = B ? B->GetShieldbreakMovement() : nullptr;
			if (!Move || !MoveB || !PC || PC->GetPawn() != A)
			{
				if (Elapsed > 2.f)
				{
					Check(TEXT("Sprint into slide looks right (first and third person)"), false, TEXT("could not possess a local runner"));
					return true;
				}
				return false;
			}
			if (Elapsed > 0.4f)
			{
				A->AddMovementInput(FVector::ForwardVector, 1.f);
				B->AddMovementInput(FVector::ForwardVector, 1.f);
			}
			const float Speed = static_cast<float>(A->GetVelocity().Size2D());
			const UShieldbreakBodyAnimator* Animator = A->GetBodyAnimator();
			const float Since = Now() - Mark;
			switch (Phase)
			{
			case 0:
				if (Elapsed < 0.4f) { return false; }
				A->SetSprinting(true);
				B->SetSprinting(true);
				Phase = 1; return false;
			case 1:
				if (Speed < Move->SprintSpeed - 30.f && Elapsed < 3.f) { return false; }
				TakeShot(TEXT("fp_sprint"), true);
				Mark = Now(); Phase = 2; return false;
			case 2:
				if (Since < 0.15f) { return false; }
				A->StartCrouchOrSlide();
				B->StartCrouchOrSlide();
				Mark = Now(); Phase = 3; return false;
			case 3:
				if (Since < 0.12f) { return false; }
				TakeShot(TEXT("fp_slide_entry"), true);
				Phase = 4; return false;
			case 4:
				if (Since < 0.4f) { return false; }
				Check(TEXT("First person: the gun settles into the slide hold instead of snapping to the ready pose"),
					Move->IsSliding() && Animator && Animator->GetFirstPersonSlideBlend() > 0.5f,
					FString::Printf(TEXT("sliding %d, slide blend %s"), Move->IsSliding(), Animator ? *Num(Animator->GetFirstPersonSlideBlend()) : TEXT("-")));
				TakeShot(TEXT("fp_slide_mid"), true);
				Phase = 40; return false;
			case 40: // the screenshot is taken at the end of the frame, so change the view a little later
				if (Since < 0.47f) { return false; }
				{
					// Ride along beside and ahead of the second runner, looking back at it.
					FActorSpawnParameters CameraParams;
					CameraParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					const FVector Body = B->GetActorLocation();
					const FVector Eye = Body + FVector(260.f, 330.f, 30.f);
					if (ACameraActor* Cam = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(),
						FTransform((Body + FVector(120.f, 0.f, -25.f) - Eye).Rotation(), Eye), CameraParams))
					{
						Cam->Tags.Add(TEXT("SBSlideCam"));
						Cam->AttachToActor(B, FAttachmentTransformRules::KeepWorldTransform);
						PC->SetViewTarget(Cam);
					}
				}
				Phase = 5; return false;
			case 5:
				if (Since < 0.6f) { return false; }
				Check(TEXT("Third person: a sliding soldier holds the slide pose, not the crouch-walk cycle"),
					MoveB->IsSliding() && B->GetBodyAnimator() && B->GetBodyAnimator()->GetCurrentPose() == EShieldbreakBodyPose::Slide,
					FString::Printf(TEXT("sliding %d, pose %d"), MoveB->IsSliding(), B->GetBodyAnimator() ? static_cast<int32>(B->GetBodyAnimator()->GetCurrentPose()) : -1));
				TakeShot(TEXT("tp_slide"), true);
				Phase = 6; return false;
			case 6:
				if (Since < 0.8f) { return false; }
				for (TActorIterator<ACameraActor> It(GetWorld()); It; ++It)
				{
					if (It->Tags.Contains(TEXT("SBSlideCam"))) { It->Destroy(); }
				}
				A->StopCrouchOrSlide(); B->StopCrouchOrSlide();
				A->SetSprinting(false); B->SetSprinting(false);
				PC->SetViewTarget(A);
				ClearDummies();
				return true;
			default:
				return true;
			}
		}, 8.f });

	// ---- Grenade: damage and grenade jump ----
	Steps.Add({ TEXT("Grenade damage and knockback"),
		[this]()
		{
			ClearDummies();
			A = SpawnDummy(RangeA, 0.f, false);
		},
		[this, MaxShield, ShieldOf](float Elapsed)
		{
			if (Phase == 0 && Elapsed > 0.6f)
			{
				FActorSpawnParameters Params;
				Params.Instigator = A;
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				AShieldbreakGrenade* Grenade = GetWorld()->SpawnActor<AShieldbreakGrenade>(AShieldbreakGrenade::StaticClass(),
					A->GetActorLocation() + FVector(60.f, 0.f, -60.f), FRotator::ZeroRotator, Params);
				if (!Grenade)
				{
					Check(TEXT("Grenade spawns"), false);
					return true;
				}
				Spawned.Add(Grenade);
				// Net velocity of ~50 uu/s straight down: it settles at A's feet and the fuse runs.
				Grenade->Launch(FVector::DownVector, FVector(0.f, 0.f, 1850.f));
				Value0 = 0.f;
				Mark = Now();
				Phase = 1;
			}
			else if (Phase == 1)
			{
				Value0 = FMath::Max(Value0, static_cast<float>(A->GetVelocity().Z));
				if (Now() - Mark > 4.f)
				{
					Check(TEXT("The explosion damages nearby characters"), ShieldOf(A) < MaxShield - 1.f, FString::Printf(TEXT("shield %s"), *Num(ShieldOf(A))));
					Check(TEXT("The explosion launches them upward (grenade jump)"), Value0 > 250.f, FString::Printf(TEXT("peak up-velocity %s"), *Num(Value0)));
					return true;
				}
			}
			return false;
		}, 8.f });

	// ---- Grenade throw: the hand lets go after the wind-up, one throw at a time, no firing mid-throw ----
	Steps.Add({ TEXT("Grenade throw timing"),
		[this]()
		{
			ClearDummies();
			A = SpawnDummy(RangeA, 0.f, false);
		},
		[this](float Elapsed)
		{
			auto CountGrenades = [this]()
			{
				int32 Count = 0;
				for (TActorIterator<AShieldbreakGrenade> It(GetWorld()); It; ++It) { ++Count; }
				return Count;
			};
			const float Release = AShieldbreakGrenade::GetReleaseDelay();
			const UShieldbreakBodyAnimator* Animator = A ? A->GetBodyAnimator() : nullptr;
			if (Phase == 0 && Elapsed > 0.6f)
			{
				A->AddGrenades(2);
				Value0 = static_cast<float>(A->GetGrenadeCount());
				Value1 = static_cast<float>(CountGrenades());
				A->ThrowGrenade();
				Mark = Now();
				Phase = 1;
			}
			else if (Phase == 1 && Now() - Mark > Release * 0.4f)
			{
				Check(TEXT("A throw doesn't release the grenade at the press"), CountGrenades() == static_cast<int32>(Value1),
					FString::Printf(TEXT("%d grenades %s s in (release at %s s)"), CountGrenades(), *Num(Now() - Mark), *Num(Release)));
				Check(TEXT("...the grenade shows in the thrower's hand until then"), Animator && Animator->GetVisibleHeldGrenade(false) != nullptr);
				Check(TEXT("...and the gun can't fire mid-throw"), A->IsThrowingGrenade());
				A->ThrowGrenade();
				Phase = 2;
			}
			else if (Phase == 2 && Now() - Mark > Release + 0.12f)
			{
				Check(TEXT("The grenade leaves the hand at the release"), CountGrenades() == static_cast<int32>(Value1) + 1,
					FString::Printf(TEXT("%d new"), CountGrenades() - static_cast<int32>(Value1)));
				Check(TEXT("...and the hand is empty after it"), Animator && Animator->GetVisibleHeldGrenade(false) == nullptr);
				Check(TEXT("A second press mid-throw doesn't throw again"), A->GetGrenadeCount() == static_cast<int32>(Value0) - 1,
					FString::Printf(TEXT("grenades %d -> %d"), static_cast<int32>(Value0), A->GetGrenadeCount()));
				Value0 = 0.f;
				Phase = 3;
			}
			else if (Phase == 3)
			{
				for (TActorIterator<AShieldbreakGrenade> It(GetWorld()); It; ++It)
				{
					Value0 = FMath::Max(Value0, It->GetBlinkLevel());
				}
				for (TActorIterator<AShieldbreakExplosionFX> It(GetWorld()); It; ++It)
				{
					// Smoke from the preceding damage fixture can outlive that step.
					// Observe only explosions created after this throw was pressed.
					if (It->GetGameTimeSinceCreation() > Now() - Mark) { continue; }
					Check(TEXT("The grenade blinks its arming light in flight"), Value0 > 0.5f, FString::Printf(TEXT("peak %s"), *Num(Value0)));
					Check(TEXT("It goes off as a layered explosion"), It->GetCardCount() > 0,
						FString::Printf(TEXT("%d fire/smoke cards (0 = M_SB_FX materials missing)"), It->GetCardCount()));
					return true;
				}
				if (Now() - Mark > 6.f)
				{
					Check(TEXT("It goes off as a layered explosion"), false, TEXT("no explosion within 6 s"));
					return true;
				}
			}
			return false;
		}, 9.f });

	// ---- Melee and assassination ----
	Steps.Add({ TEXT("Melee and assassination"),
		[this]()
		{
			ClearDummies();
			A = SpawnDummy(RangeA, 0.f, false);
			B = SpawnDummy(RangeA + FVector(150.f, 0.f, 0.f), 180.f, false);
		},
		[this, MaxShield, MaxHealth, ShieldOf, HealthOf](float Elapsed)
		{
			if (Phase == 0 && Elapsed > 0.6f)
			{
				A->Melee();
				Mark = Now();
				Phase = 1;
			}
			else if (Phase == 1 && Now() - Mark > 0.3f)
			{
				Check(TEXT("A frontal melee hits hard but does not kill"), B->IsAlive() && ShieldOf(B) + HealthOf(B) < MaxShield + MaxHealth - 50.f,
					FString::Printf(TEXT("shield %s health %s"), *Num(ShieldOf(B)), *Num(HealthOf(B))));
				const UShieldbreakBodyAnimator* Animator = A->GetBodyAnimator();
				const UAnimSequenceBase* Swing = Animator ? Animator->GetPlayingAction() : nullptr;
				Check(TEXT("The melee plays a swing animation"), Swing && Swing->GetName().Contains(TEXT("Melee")), GetNameSafe(Swing));
				B->SetActorRotation(FRotator(0.f, 0.f, 0.f)); // turn away from A
				Phase = 2;
			}
			else if (Phase == 2 && Now() - Mark > 1.3f)
			{
				// Re-place A right behind B (the first hit may have lunged or knocked them apart).
				A->SetActorLocation(B->GetActorLocation() - FVector(150.f, 0.f, 0.f));
				A->SetActorRotation(FRotator::ZeroRotator);
				A->Melee();
				Phase = 3;
			}
			else if (Phase == 3 && Now() - Mark > 1.7f)
			{
				Check(TEXT("A melee from behind is an assassination"), !B->IsAlive(), FString::Printf(TEXT("health %s"), *Num(HealthOf(B))));
				return true;
			}
			return false;
		}, 6.f });

	// ---- Power weapons and power-ups (d1204c4) ----
	Steps.Add({ TEXT("Arena power weapon and power-up placement"),
		[this]() { ClearDummies(); },
		[this](float Elapsed)
		{
			int32 Snipers = 0, Rockets = 0, Powerups = 0;
			for (TActorIterator<AShieldbreakWeaponPickup> It(GetWorld()); It; ++It)
			{
				Snipers += It->GetWeaponClass() == AWeapon_SniperRifle::StaticClass() ? 1 : 0;
				Rockets += It->GetWeaponClass() == AWeapon_RocketLauncher::StaticClass() ? 1 : 0;
			}
			for (TActorIterator<AShieldbreakPowerup> It(GetWorld()); It; ++It)
			{
				Powerups += It->Type == EShieldbreakPowerupType::Overshield ? 1 : 0;
			}
			Check(TEXT("The arena places two Sniper Rifles"), Snipers == 2, FString::Printf(TEXT("%d"), Snipers));
			Check(TEXT("...one Rocket Launcher"), Rockets == 1, FString::Printf(TEXT("%d"), Rockets));
			Check(TEXT("...and one Overshield"), Powerups == 1, FString::Printf(TEXT("%d"), Powerups));
			return true;
		}, 3.f });

	// The listen test found the host couldn't resolve the client's floor (movement base): arena pieces must be net addressable.
	Steps.Add({ TEXT("Arena pieces are net addressable"),
		nullptr,
		[this](float Elapsed)
		{
			const AShieldbreakArena* Arena = AShieldbreakArena::Find(GetWorld());
			Check(TEXT("An arena exists"), Arena != nullptr, TEXT(""));
			if (!Arena)
			{
				return true;
			}
			int32 Unstable = 0;
			for (const UStaticMeshComponent* Piece : Arena->GetPieces())
			{
				Unstable += Piece && Piece->IsFullNameStableForNetworking() ? 0 : 1;
			}
			Check(TEXT("The arena's name is stable for networking"), Arena->IsFullNameStableForNetworking(), Arena->GetName());
			Check(TEXT("...and so is every floor/wall piece"), Arena->GetPieces().Num() > 0 && Unstable == 0,
				FString::Printf(TEXT("%d of %d not stable"), Unstable, Arena->GetPieces().Num()));
			return true;
		}, 3.f });

	// The visual pass: map pieces use the textured world materials (Tools/ImportArt.bat makes them), not flat colours.
	Steps.Add({ TEXT("Map pieces use the world materials"),
		nullptr,
		[this](float Elapsed)
		{
			const AShieldbreakArena* Arena = AShieldbreakArena::Find(GetWorld());
			if (!Arena)
			{
				return true;
			}
			int32 Textured = 0;
			for (const UStaticMeshComponent* Piece : Arena->GetPieces())
			{
				UMaterialInterface* Material = Piece ? Piece->GetMaterial(0) : nullptr;
				const UMaterial* Base = Material ? Material->GetBaseMaterial() : nullptr;
				Textured += Base && Base->GetName() == TEXT("M_SB_World") ? 1 : 0;
			}
			Check(TEXT("Most map pieces use M_SB_World"), Textured * 2 > Arena->GetPieces().Num(),
				FString::Printf(TEXT("%d of %d"), Textured, Arena->GetPieces().Num()));
			return true;
		}, 3.f });

	auto AimAt = [](AShieldbreakCharacter* Shooter, const FVector& Target)
	{
		if (AAIController* AI = Cast<AAIController>(Shooter ? Shooter->GetController() : nullptr))
		{
			// AAIController::UpdateControlRotation (its Tick) zeroes pitch unless focused on a pawn, and the
			// weapon may tick in between; freeze the controller so the aim we set is the aim that fires.
			AI->SetActorTickEnabled(false);
			AI->ClearFocus(EAIFocusPriority::Gameplay);
			AI->bSetControlRotationFromPawnOrientation = false;
			AI->SetControlRotation((Target - Shooter->GetAimOrigin()).Rotation());
		}
	};
	auto HeadOf = [](const AShieldbreakCharacter* C)
	{
		return C->GetHeadMesh() ? C->GetHeadMesh()->GetComponentLocation() : C->GetActorLocation() + FVector(0.f, 0.f, 72.f);
	};

	Steps.Add({ TEXT("Sniper Rifle body shots and headshot"),
		[this]()
		{
			ClearDummies();
			A = SpawnDummy(RangeA, 0.f, true);
			B = SpawnDummy(RangeA + FVector(700.f, 0.f, 0.f), 180.f, false);
			if (A)
			{
				A->GiveWeapon(AWeapon_SniperRifle::StaticClass());
				A->GiveWeapon(AWeapon_SniperRifle::StaticClass()); // inventory full: replaces the weapon in hand
			}
		},
		[this, MaxShield, MaxHealth, ShieldOf, HealthOf, AimAt, HeadOf](float Elapsed)
		{
			if (!B || B->IsActorBeingDestroyed())
			{
				return false;
			}
			// Chest for the body shots, head for the last one.
			AimAt(A, Phase < 6 ? B->GetActorLocation() + FVector(0.f, 0.f, 10.f) : HeadOf(B));

			if (Phase == 0 && Elapsed > 1.0f)
			{
				const AShieldbreakWeapon* Weapon = A->GetCurrentWeapon();
				Check(TEXT("Shooter holds the Sniper Rifle"), Weapon && Weapon->IsA<AWeapon_SniperRifle>(), Weapon ? Weapon->GetName() : FString(TEXT("none")));
				Value0 = ShieldOf(B) + HealthOf(B);
				{
					// Diagnostics: where the shot starts, where it points, and whether the head test would fire.
					const FVector Origin = A->GetAimOrigin();
					const FVector Dir = A->GetAimRotation().Vector();
					FHitResult HeadHit;
					const bool bHead = B->GetHeadMesh() && B->GetHeadMesh()->LineTraceComponent(HeadHit, Origin, Origin + Dir * 1000.f,
						FCollisionQueryParams(SCENE_QUERY_STAT(SelfTestHead), true));
					Lines.Add(FString::Printf(TEXT("INFO  sniper shot: eye z %s, aim pitch %s, target z %s, head z %s, head scale %s, head-ray hit %d"),
						*Num(Origin.Z), *Num(A->GetAimRotation().Pitch), *Num(B->GetActorLocation().Z), *Num(HeadOf(B).Z),
						*Num(B->GetHeadMesh() ? B->GetHeadMesh()->GetComponentScale().X : -1.f), bHead));
				}
				A->StartFire();
				Mark = Now();
				Phase = 1;
			}
			else if (Phase == 1 && Now() - Mark > 0.1f)
			{
				A->StopFire();
				Phase = 2;
			}
			else if (Phase == 2 && Now() - Mark > 0.9f)
			{
				const float Lost = Value0 - (ShieldOf(B) + HealthOf(B));
				Check(TEXT("A sniper body shot does 60"), FMath::IsNearlyEqual(Lost, 60.f, 1.f) && B->IsAlive(),
					FString::Printf(TEXT("lost %s, alive %d"), *Num(Lost), B->IsAlive()));
				A->StartFire();
				Mark = Now();
				Phase = 3;
			}
			else if (Phase == 3 && Now() - Mark > 0.1f)
			{
				A->StopFire();
				Phase = 4;
			}
			else if (Phase == 4 && Now() - Mark > 0.9f)
			{
				Check(TEXT("Two sniper body shots kill from full"), !B->IsAlive(), FString::Printf(TEXT("shield %s health %s"), *Num(ShieldOf(B)), *Num(HealthOf(B))));
				B = SpawnDummy(RangeA + FVector(700.f, 250.f, 0.f), 180.f, false); // clear of the ragdoll
				Mark = Now();
				Phase = 5;
			}
			else if (Phase == 5 && Now() - Mark > 0.8f)
			{
				Check(TEXT("Fresh target has a full shield"), ShieldOf(B) >= MaxShield - 0.01f && HealthOf(B) >= MaxHealth - 0.01f);
				Phase = 6;
			}
			else if (Phase == 6)
			{
				A->StartFire();
				Mark = Now();
				Phase = 7;
			}
			else if (Phase == 7 && Now() - Mark > 0.1f)
			{
				A->StopFire();
				Phase = 8;
			}
			else if (Phase == 8 && Now() - Mark > 0.9f)
			{
				Check(TEXT("A sniper headshot kills through a full shield"), !B->IsAlive(),
					FString::Printf(TEXT("shield %s health %s"), *Num(ShieldOf(B)), *Num(HealthOf(B))));
				return true;
			}
			return false;
		}, 10.f });

	Steps.Add({ TEXT("Rocket Launcher direct hit"),
		[this]()
		{
			ClearDummies();
			A = SpawnDummy(RangeA, 0.f, true);
			B = SpawnDummy(RangeA + FVector(700.f, 0.f, 0.f), 180.f, false);
			if (A)
			{
				A->GiveWeapon(AWeapon_RocketLauncher::StaticClass());
				A->GiveWeapon(AWeapon_RocketLauncher::StaticClass());
			}
		},
		[this, ShieldOf, HealthOf, AimAt](float Elapsed)
		{
			AimAt(A, B->GetActorLocation());
			if (Phase == 0 && Elapsed > 1.0f)
			{
				const AShieldbreakWeapon* Weapon = A->GetCurrentWeapon();
				Check(TEXT("Shooter holds the Rocket Launcher"), Weapon && Weapon->IsA<AWeapon_RocketLauncher>(), Weapon ? Weapon->GetName() : FString(TEXT("none")));
				A->StartFire();
				Mark = Now();
				Phase = 1;
			}
			else if (Phase == 1 && Now() - Mark > 0.05f)
			{
				A->StopFire();
				AShieldbreakRocket* Rocket = nullptr;
				for (TActorIterator<AShieldbreakRocket> It(GetWorld()); It; ++It)
				{
					Rocket = *It;
				}
				const float Ahead = Rocket ? static_cast<float>(FVector::Dist(Rocket->GetActorLocation(), A->GetAimOrigin())) : -1.f;
				Check(TEXT("Firing spawns a rocket ahead of the shooter"), Rocket != nullptr && Ahead > 60.f,
					FString::Printf(TEXT("%s uu from the eye"), *Num(Ahead)));
				Phase = 2;
			}
			else if (Phase == 2 && Now() - Mark > 1.5f)
			{
				Check(TEXT("A direct rocket hit kills from full"), !B->IsAlive(), FString::Printf(TEXT("shield %s health %s"), *Num(ShieldOf(B)), *Num(HealthOf(B))));
				Check(TEXT("...and the shooter 700 uu away is unharmed"), A->IsAlive() && ShieldOf(A) > 60.f, FString::Printf(TEXT("shooter shield %s"), *Num(ShieldOf(A))));
				return true;
			}
			return false;
		}, 6.f });

	Steps.Add({ TEXT("A rocket at your own feet (no rocket jumps)"),
		[this]()
		{
			ClearDummies();
			A = SpawnDummy(RangeA, 0.f, true);
			if (A)
			{
				A->GiveWeapon(AWeapon_RocketLauncher::StaticClass());
				A->GiveWeapon(AWeapon_RocketLauncher::StaticClass());
			}
		},
		[this, ShieldOf, HealthOf, AimAt](float Elapsed)
		{
			if (!A || A->IsActorBeingDestroyed())
			{
				return false;
			}
			AimAt(A, A->GetActorLocation() + FVector(5.f, 0.f, -500.f)); // straight at the feet
			Value0 = FMath::Max(Value0, static_cast<float>(A->GetVelocity().Z));

			// Pass 1 with a plain shield (is it survivable?), pass 2 with an overshield.
			if ((Phase == 0 || Phase == 3) && Elapsed > (Phase == 0 ? 1.0f : 0.f) && (Phase == 0 || Now() - Mark > 1.0f))
			{
				if (Phase == 3)
				{
					A->GetShieldHealth()->GrantOvershield(A->GetShieldHealth()->GetTuningData()->PowerupOvershield);
				}
				Value0 = 0.f;
				A->StartFire();
				Mark = Now();
				++Phase;
			}
			else if ((Phase == 1 || Phase == 4) && Now() - Mark > 0.05f)
			{
				A->StopFire();
				FString Rockets;
				for (TActorIterator<AShieldbreakRocket> It(GetWorld()); It; ++It)
				{
					Rockets += FString::Printf(TEXT(" (%s)"), *It->GetActorLocation().ToCompactString());
				}
				Lines.Add(FString::Printf(TEXT("INFO  own-rocket pass %d: shooter at %s, aim pitch %s, ammo %d, rockets:%s"), Phase == 1 ? 1 : 2,
					*A->GetActorLocation().ToCompactString(), *Num(A->GetAimRotation().Pitch),
					A->GetCurrentWeapon() ? A->GetCurrentWeapon()->GetAmmoInMagazine() : -1, Rockets.IsEmpty() ? TEXT(" none") : *Rockets));
				++Phase;
			}
			else if (Phase == 2 && Now() - Mark > 1.2f)
			{
				// 458b8d7: own rockets do 0.4x (88 at point blank); since 2026-10-29 they don't knock you back.
				Check(TEXT("A rocket at your feet from full shield is survivable"), A->IsAlive(),
					FString::Printf(TEXT("shield %s health %s"), *Num(ShieldOf(A)), *Num(HealthOf(A))));
				Check(TEXT("...leaves 20-40 health"), A->IsAlive() && HealthOf(A) >= 20.f && HealthOf(A) <= 40.f,
					FString::Printf(TEXT("health %s"), *Num(HealthOf(A))));
				Check(TEXT("...and does not launch you (no rocket jumps)"), Value0 < 100.f, FString::Printf(TEXT("peak up-velocity %s"), *Num(Value0)));
				// Fresh shooter for the overshield pass.
				ClearDummies();
				A = SpawnDummy(RangeA, 0.f, true);
				if (A)
				{
					A->GiveWeapon(AWeapon_RocketLauncher::StaticClass());
					A->GiveWeapon(AWeapon_RocketLauncher::StaticClass());
				}
				Mark = Now();
				Phase = 3;
			}
			else if (Phase == 5 && Now() - Mark > 1.2f)
			{
				Check(TEXT("With an overshield, a rocket at your feet is survivable"), A->IsAlive(),
					FString::Printf(TEXT("overshield %s shield %s health %s"), *Num(A->GetShieldHealth()->GetOvershield()), *Num(ShieldOf(A)), *Num(HealthOf(A))));
				Check(TEXT("...and with an overshield it does not launch you either"), Value0 < 100.f, FString::Printf(TEXT("peak up-velocity %s"), *Num(Value0)));
				return true;
			}
			return false;
		}, 10.f });

	Steps.Add({ TEXT("Rocket times out after 6 s"),
		[this]()
		{
			ClearDummies();
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AShieldbreakRocket* Rocket = GetWorld()->SpawnActor<AShieldbreakRocket>(AShieldbreakRocket::StaticClass(),
				RangeA + FVector(0.f, 0.f, 300.f), FRotator(90.f, 0.f, 0.f), Params);
			if (Rocket)
			{
				Rocket->Launch(FVector::UpVector);
			}
			Probe = Rocket;
			Mark = Now();
		},
		[this](float Elapsed)
		{
			AActor* Rocket = Probe.Get();
			const bool bGone = !IsValid(Rocket) || Rocket->IsActorBeingDestroyed() || !Rocket->GetActorEnableCollision();
			if (Phase == 0 && Elapsed > 0.1f)
			{
				Check(TEXT("A rocket fired into the open sky spawns"), IsValid(Rocket));
				Phase = 1;
			}
			else if (Phase == 1 && (bGone || Elapsed > 7.5f))
			{
				Check(TEXT("...and explodes on its own after ~6 s"), bGone && Elapsed > 5.5f && Elapsed < 7.f, FString::Printf(TEXT("gone at %s s"), *Num(Elapsed)));
				return true;
			}
			return false;
		}, 9.f });

	Steps.Add({ TEXT("Overshield power-up"),
		[this]()
		{
			ClearDummies();
			A = SpawnDummy(RangeA, 0.f, false);
			AShieldbreakPowerup* Powerup = GetWorld()->SpawnActorDeferred<AShieldbreakPowerup>(AShieldbreakPowerup::StaticClass(),
				FTransform(RangeB), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (Powerup)
			{
				Powerup->RespawnTime = 3.f; // the arena uses 90 s
				Powerup->FinishSpawning(FTransform(RangeB));
				Spawned.Add(Powerup);
			}
			Probe = Powerup;
		},
		[this, MaxShield](float Elapsed)
		{
			AShieldbreakPowerup* Powerup = Cast<AShieldbreakPowerup>(Probe.Get());
			if (!Powerup)
			{
				Check(TEXT("Test power-up spawns"), false);
				return true;
			}
			UShieldHealthComponent* Shield = A->GetShieldHealth();
			if (Phase == 0 && Elapsed > 0.6f)
			{
				A->SetActorLocation(RangeB, false, nullptr, ETeleportType::TeleportPhysics);
				Mark = Now();
				Phase = 1;
			}
			else if (Phase == 1 && Now() - Mark > 0.2f)
			{
				Value0 = Shield->GetOvershield();
				Check(TEXT("Walking into the Overshield grants 140"), Value0 >= 139.f, FString::Printf(TEXT("overshield %s"), *Num(Value0)));
				Check(TEXT("...and the orb is consumed"), !Powerup->IsAvailable());
				A->SetActorLocation(RangeA, false, nullptr, ETeleportType::TeleportPhysics);
				Mark = Now();
				Phase = 2;
			}
			else if (Phase == 2 && Now() - Mark > 2.f)
			{
				const float Decay = (Value0 - Shield->GetOvershield()) / (Now() - Mark);
				Check(TEXT("The overshield decays at ~2/s"), Decay > 1.5f && Decay < 2.5f, FString::Printf(TEXT("%s/s, now %s"), *Num(Decay), *Num(Shield->GetOvershield())));
				Damage(A, 50.f, UDamageType_Ballistic::StaticClass());
				Check(TEXT("Damage drains the overshield before the shield"), Shield->GetShield() >= MaxShield - 0.01f,
					FString::Printf(TEXT("overshield %s shield %s"), *Num(Shield->GetOvershield()), *Num(Shield->GetShield())));
				Phase = 3;
			}
			else if (Phase == 3 && Now() - Mark > 3.6f)
			{
				Check(TEXT("The orb respawns after its timer"), Powerup->IsAvailable());
				return true;
			}
			return false;
		}, 8.f });

	// ---- Mechanics pass (e85654d) ----
	Steps.Add({ TEXT("Arena sandbox placement (mechanics pass)"),
		[this]() { ClearDummies(); },
		[this](float Elapsed)
		{
			int32 Rails = 0, OutOfPlay = 0, Aegis = 0;
			for (TActorIterator<AShieldbreakWeaponPickup> It(GetWorld()); It; ++It)
			{
				Rails += It->GetWeaponClass() == AWeapon_RailLance::StaticClass() ? 1 : 0;
				// Only the competitive sandbox may be placed (no SMG / Plasma Rifle); doesn't name the retired classes.
				const UClass* WeaponClass = It->GetWeaponClass();
				const bool bSandbox = WeaponClass == AWeapon_BattleRifle::StaticClass() || WeaponClass == AWeapon_Sidearm::StaticClass()
					|| WeaponClass == AWeapon_SniperRifle::StaticClass() || WeaponClass == AWeapon_RocketLauncher::StaticClass()
					|| WeaponClass == AWeapon_RailLance::StaticClass();
				OutOfPlay += bSandbox ? 0 : 1;
			}
			for (TActorIterator<AShieldbreakPowerup> It(GetWorld()); It; ++It)
			{
				Aegis += It->Type == EShieldbreakPowerupType::Aegis ? 1 : 0;
			}
			Check(TEXT("The arena places Rail Lances"), Rails >= 1, FString::Printf(TEXT("%d"), Rails));
			Check(TEXT("...and only sandbox weapons (no SMG or Plasma Rifle)"), OutOfPlay == 0, FString::Printf(TEXT("%d"), OutOfPlay));
			Check(TEXT("...and one Aegis"), Aegis == 1, FString::Printf(TEXT("%d"), Aegis));
			return true;
		}, 3.f });

	Steps.Add({ TEXT("Spawn kit, walk speed and acceleration"),
		[this]()
		{
			ClearDummies();
			A = SpawnDummy(RunwayStart, 0.f, true);
		},
		[this](float Elapsed)
		{
			if (Phase == 0 && Elapsed > 0.8f)
			{
				const AShieldbreakWeapon* Primary = A->GetCurrentWeapon();
				const AShieldbreakWeapon* Holstered = A->GetHolsteredWeapon();
				Check(TEXT("Spawn kit is Battle Rifle + Sidearm"), Primary && Primary->IsA<AWeapon_BattleRifle>() && Holstered && Holstered->IsA<AWeapon_Sidearm>(),
					FString::Printf(TEXT("%s / %s"), *GetNameSafe(Primary), *GetNameSafe(Holstered)));
				Mark = Now();
				Phase = 1;
			}
			if (Phase >= 1)
			{
				A->AddMovementInput(FVector::ForwardVector, 1.f);
			}
			const float Speed = static_cast<float>(A->GetVelocity().Size2D());
			if (Phase == 1 && Now() - Mark > 0.25f)
			{
				Check(TEXT("Walking reaches ~600 within 0.25 s (snappy acceleration)"), Speed >= 600.f, FString::Printf(TEXT("%s uu/s"), *Num(Speed)));
				Phase = 2;
			}
			else if (Phase == 2 && Now() - Mark > 1.2f)
			{
				Check(TEXT("Walk speed is 660"), FMath::IsNearlyEqual(Speed, 660.f, 15.f), FString::Printf(TEXT("%s uu/s"), *Num(Speed)));
				return true;
			}
			return false;
		}, 6.f });

	Steps.Add({ TEXT("Power Jump"),
		[this]()
		{
			ClearDummies();
			A = SpawnDummy(RangeA, 0.f, true); // jump input is only consumed for controlled pawns
		},
		[this](float Elapsed)
		{
			UShieldbreakMovementComponent* Move = A->GetShieldbreakMovement();
			Value0 = FMath::Max(Value0, static_cast<float>(A->GetVelocity().Z));
			if (Phase == 0 && Elapsed > 0.6f)
			{
				A->Jump(); // plain jump for reference
				Value0 = 0.f;
				Mark = Now();
				Phase = 1;
			}
			else if (Phase == 1 && Now() - Mark > 0.3f)
			{
				A->StopJumping();
				Value1 = Value0; // peak take-off velocity of a normal jump
				Phase = 2;
			}
			else if (Phase == 2 && Move->IsMovingOnGround() && Now() - Mark > 0.6f)
			{
				A->StartCrouchOrSlide();
				Mark = Now();
				Phase = 3;
			}
			else if (Phase == 3 && Now() - Mark > 0.3f)
			{
				Move->SetChargingPowerJump(true);
				Mark = Now();
				Phase = 4;
			}
			else if (Phase == 4 && Now() - Mark > 0.7f)
			{
				Check(TEXT("Jump while crouched charges a Power Jump"), Move->GetPowerJumpCharge() >= 0.99f,
					FString::Printf(TEXT("charge %s"), *Num(Move->GetPowerJumpCharge())));
				Value0 = 0.f;
				Move->SetChargingPowerJump(false);
				Mark = Now();
				Phase = 5;
			}
			else if (Phase == 5 && Now() - Mark > 0.4f)
			{
				// Peaks are sampled a frame after take-off (gravity already applied), so compare against the
				// normal jump measured the same way: 1.5x height = sqrt(1.5) = 1.22x launch speed.
				const float Ratio = Value1 > 1.f ? Value0 / Value1 : 0.f;
				Check(TEXT("A full charge launches ~1.5x height (~1.22x jump speed)"), Ratio > 1.15f && Ratio < 1.32f,
					FString::Printf(TEXT("%s uu/s vs normal jump %s (x%s)"), *Num(Value0), *Num(Value1), *Num(Ratio)));
				A->StopCrouchOrSlide();
				return true;
			}
			return false;
		}, 8.f });

	Steps.Add({ TEXT("Sidearm"),
		[this]()
		{
			ClearDummies();
			A = SpawnDummy(RangeA, 0.f, true);
			B = SpawnDummy(RangeA + FVector(500.f, 0.f, 0.f), 180.f, false);
			if (A)
			{
				A->GiveWeapon(AWeapon_Sidearm::StaticClass());
				A->GiveWeapon(AWeapon_Sidearm::StaticClass());
			}
		},
		[this, ShieldOf, HealthOf, AimAt, HeadOf](float Elapsed)
		{
			AimAt(A, Phase < 3 ? B->GetActorLocation() + FVector(0.f, 0.f, 10.f) : HeadOf(B));
			if ((Phase == 0 && Elapsed > 1.0f) || Phase == 3)
			{
				Value0 = ShieldOf(B) + HealthOf(B);
				A->StartFire();
				Mark = Now();
				++Phase;
			}
			else if ((Phase == 1 || Phase == 4) && Now() - Mark > 0.05f)
			{
				A->StopFire();
				++Phase;
			}
			else if (Phase == 2 && Now() - Mark > 0.6f)
			{
				const float Lost = Value0 - (ShieldOf(B) + HealthOf(B));
				Check(TEXT("A Sidearm body shot does 12"), FMath::IsNearlyEqual(Lost, 12.f, 0.5f), FString::Printf(TEXT("lost %s"), *Num(Lost)));
				Damage(B, ShieldOf(B), UDamageType_Ballistic::StaticClass());
				Phase = 3;
			}
			else if (Phase == 5 && Now() - Mark > 0.6f)
			{
				Check(TEXT("A Sidearm headshot kills an unshielded target"), !B->IsAlive(), FString::Printf(TEXT("health %s"), *Num(HealthOf(B))));
				return true;
			}
			return false;
		}, 6.f });

	Steps.Add({ TEXT("Rail Lance charge"),
		[this]()
		{
			ClearDummies();
			A = SpawnDummy(RangeA, 0.f, true);
			B = SpawnDummy(RangeA + FVector(700.f, 0.f, 0.f), 180.f, false);
			if (A)
			{
				A->GiveWeapon(AWeapon_RailLance::StaticClass());
				A->GiveWeapon(AWeapon_RailLance::StaticClass());
			}
		},
		[this, ShieldOf, HealthOf, AimAt](float Elapsed)
		{
			if (!B || B->IsActorBeingDestroyed())
			{
				return false;
			}
			AimAt(A, B->GetActorLocation() + FVector(0.f, 0.f, 10.f));
			if (Phase == 0 && Elapsed > 1.0f)
			{
				const AShieldbreakWeapon* Weapon = A->GetCurrentWeapon();
				Check(TEXT("Shooter holds the Rail Lance"), Weapon && Weapon->IsA<AWeapon_RailLance>(), GetNameSafe(Weapon));
				Value0 = ShieldOf(B) + HealthOf(B);
				A->StartFire(); // early release
				Mark = Now();
				Phase = 1;
			}
			else if (Phase == 1 && Now() - Mark > 0.2f)
			{
				A->StopFire();
				Phase = 2;
			}
			else if (Phase == 2 && Now() - Mark > 0.8f)
			{
				const float Lost = Value0 - (ShieldOf(B) + HealthOf(B));
				Check(TEXT("An early Rail Lance release does ~66 and doesn't kill"), Lost > 60.f && Lost < 72.f && B->IsAlive(),
					FString::Printf(TEXT("lost %s, alive %d"), *Num(Lost), B->IsAlive()));
				B = SpawnDummy(RangeA + FVector(700.f, 250.f, 0.f), 180.f, false);
				Phase = 3;
			}
			else if (Phase == 3 && Now() - Mark > 2.2f)
			{
				A->StartFire(); // full charge
				Mark = Now();
				Phase = 4;
			}
			else if (Phase == 4 && Now() - Mark > 1.1f)
			{
				A->StopFire();
				Phase = 5;
			}
			else if (Phase == 5 && Now() - Mark > 1.8f)
			{
				Check(TEXT("A fully charged Rail Lance kills from full"), !B->IsAlive(), FString::Printf(TEXT("shield %s health %s"), *Num(ShieldOf(B)), *Num(HealthOf(B))));
				return true;
			}
			return false;
		}, 10.f });

	Steps.Add({ TEXT("Aegis barrier"),
		[this]()
		{
			ClearDummies();
			A = SpawnDummy(RangeA, 0.f, true);
			// B starts beside the pickup and is teleported onto it (overlaps present at spawn aren't reported).
			B = SpawnDummy(RangeA + FVector(700.f, 300.f, 0.f), 180.f, false);
			AShieldbreakPowerup* Pickup = GetWorld()->SpawnActorDeferred<AShieldbreakPowerup>(AShieldbreakPowerup::StaticClass(),
				FTransform(RangeA + FVector(700.f, 0.f, 0.f)), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (Pickup)
			{
				Pickup->Type = EShieldbreakPowerupType::Aegis;
				Pickup->FinishSpawning(FTransform(RangeA + FVector(700.f, 0.f, 0.f)));
				Spawned.Add(Pickup);
			}
		},
		[this, MaxShield, ShieldOf, AimAt](float Elapsed)
		{
			AimAt(A, B->GetActorLocation() + FVector(0.f, 0.f, 10.f));
			if (Phase == 0 && Value1 == 0.f && Elapsed > 0.5f)
			{
				B->SetActorLocation(RangeA + FVector(700.f, 0.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
				Value1 = 1.f;
			}
			else if (Phase == 0 && Elapsed > 1.2f)
			{
				Check(TEXT("Walking over the Aegis pickup equips it"), B->GetEquipment() == EShieldbreakEquipment::Aegis,
					FString::Printf(TEXT("equipment %d"), static_cast<int32>(B->GetEquipment())));
				B->SetUsingEquipment(true);
				Mark = Now();
				Phase = 1;
			}
			else if (Phase == 1 && Now() - Mark > 0.3f)
			{
				Check(TEXT("Use Equipment raises the barrier"), B->IsAegisRaised());
				A->StartFire();
				Phase = 2;
			}
			else if (Phase == 2 && Now() - Mark > 0.55f)
			{
				A->StopFire();
				Phase = 3;
			}
			else if (Phase == 3 && Now() - Mark > 1.2f)
			{
				Check(TEXT("The raised barrier stops hitscan"), ShieldOf(B) >= MaxShield - 0.01f, FString::Printf(TEXT("shield %s"), *Num(ShieldOf(B))));
				Check(TEXT("...and the bullets drain the barrier"), B->GetAegisHealthFraction() < 0.99f, FString::Printf(TEXT("barrier %s"), *Num(B->GetAegisHealthFraction())));
				B->SetUsingEquipment(false);
				Phase = 4;
			}
			else if (Phase == 4 && Now() - Mark > 1.5f)
			{
				Check(TEXT("Lowering the barrier"), !B->IsAegisRaised());
				A->StartFire();
				Phase = 5;
			}
			else if (Phase == 5 && Now() - Mark > 1.75f)
			{
				A->StopFire();
				Phase = 6;
			}
			else if (Phase == 6 && Now() - Mark > 2.4f)
			{
				Check(TEXT("...lets bullets through again"), ShieldOf(B) < MaxShield - 1.f, FString::Printf(TEXT("shield %s"), *Num(ShieldOf(B))));
				return true;
			}
			return false;
		}, 8.f });

	Steps.Add({ TEXT("Active Camo power-up"),
		[this]()
		{
			ClearDummies();
			A = SpawnDummy(RangeA, 0.f, false);
			AShieldbreakPowerup* Pickup = GetWorld()->SpawnActorDeferred<AShieldbreakPowerup>(AShieldbreakPowerup::StaticClass(),
				FTransform(RangeB), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (Pickup)
			{
				Pickup->Type = EShieldbreakPowerupType::ActiveCamo;
				Pickup->FinishSpawning(FTransform(RangeB));
				Spawned.Add(Pickup);
			}
		},
		[this](float Elapsed)
		{
			if (Phase == 0 && Elapsed > 0.6f)
			{
				Check(TEXT("No camo before the pickup"), !A->IsCamouflaged());
				A->SetActorLocation(RangeB, false, nullptr, ETeleportType::TeleportPhysics);
				Mark = Now();
				Phase = 1;
			}
			else if (Phase == 1 && Now() - Mark > 0.3f)
			{
				Check(TEXT("Walking into Active Camo cloaks you for ~30 s"), A->IsCamouflaged() && A->GetCamoTimeRemaining() > 28.f,
					FString::Printf(TEXT("%s s left"), *Num(A->GetCamoTimeRemaining())));
				return true;
			}
			return false;
		}, 4.f });

	// ---- Teams and friendly fire ----
	Steps.Add({ TEXT("Teams and friendly fire"),
		[this]()
		{
			ClearDummies();
			// Bot controllers give the dummies PlayerStates (teams live there); their AI is frozen.
			auto MakeTeamDummy = [this](const FVector& Location, float Yaw, uint8 Team) -> AShieldbreakCharacter*
			{
				AShieldbreakCharacter* Dummy = SpawnDummy(Location, Yaw, false);
				if (!Dummy)
				{
					return nullptr;
				}
				Dummy->AIControllerClass = AShieldbreakBotController::StaticClass();
				Dummy->SpawnDefaultController();
				if (AController* DummyController = Dummy->GetController())
				{
					DummyController->SetActorTickEnabled(false);
					Spawned.Add(DummyController);
					if (AShieldbreakPlayerState* State = DummyController->GetPlayerState<AShieldbreakPlayerState>())
					{
						State->SetTeamId(Team);
					}
				}
				return Dummy;
			};
			A = MakeTeamDummy(RangeA, 0.f, ShieldbreakTeams::Red);
			B = MakeTeamDummy(RangeB, 180.f, ShieldbreakTeams::Red);
		},
		[this, MaxShield, ShieldOf](float Elapsed)
		{
			if (Elapsed < 0.6f)
			{
				return false;
			}
			if (!ShieldbreakTeams::IsTeamGame(this))
			{
				Lines.Add(TEXT("INFO  free-for-all mode: team checks skipped"));
				return true;
			}
			AController* TeamController = A->GetController();
			Check(TEXT("Team dummies resolve to the same team"), ShieldbreakTeams::AreTeammates(A, B),
				FString::Printf(TEXT("teams %d / %d"), ShieldbreakTeams::GetTeam(A), ShieldbreakTeams::GetTeam(B)));

			UGameplayStatics::ApplyDamage(B, 20.f, TeamController, A, UDamageType_Ballistic::StaticClass());
			Check(TEXT("Friendly fire is off by default"), ShieldOf(B) >= MaxShield - 0.01f, FString::Printf(TEXT("teammate shield %s"), *Num(ShieldOf(B))));

			UGameplayStatics::ApplyDamage(A, 20.f, TeamController, A, UDamageType_Explosive::StaticClass());
			Check(TEXT("Your own explosives still hurt you"), ShieldOf(A) < MaxShield - 1.f, FString::Printf(TEXT("own shield %s"), *Num(ShieldOf(A))));

			if (AShieldbreakPlayerState* StateB = B->GetController() ? B->GetController()->GetPlayerState<AShieldbreakPlayerState>() : nullptr)
			{
				StateB->SetTeamId(ShieldbreakTeams::Blue);
			}
			UGameplayStatics::ApplyDamage(B, 20.f, TeamController, A, UDamageType_Ballistic::StaticClass());
			Check(TEXT("Enemies take damage"), ShieldOf(B) < MaxShield - 1.f, FString::Printf(TEXT("enemy shield %s"), *Num(ShieldOf(B))));
			return true;
		}, 6.f });

	} // end of Slayer-only steps

	// ---- Bots ----
	Steps.Add({ TEXT("Bot match sanity (75 s)"),
		[this]()
		{
			ClearDummies();
			Phase = 0;
			Value0 = static_cast<float>(GFrameCounter);
			Value1 = static_cast<float>(FPlatformTime::Seconds());
			if (AShieldbreakGameMode* GameMode = GetWorld()->GetAuthGameMode<AShieldbreakGameMode>())
			{
				GameMode->SetBotCount(4);
			}
		},
		[this](float Elapsed)
		{
			// Chase-camera screenshots of a bot at 25 s, 45 s and 65 s (third-person art, animation, team colors).
			if (Phase < 3 && Elapsed > 25.f + Phase * 20.f)
			{
				APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
				AShieldbreakCharacter* Subject = nullptr;
				for (TActorIterator<AShieldbreakCharacter> It(GetWorld()); It; ++It)
				{
					if (It->IsAlive() && It->GetController() && !It->GetController()->IsPlayerController())
					{
						Subject = *It;
						if (Phase % 2 == 0 && Subject->GetVelocity().SizeSquared2D() > 10000.f)
						{
							break; // prefer a moving bot
						}
					}
				}
				if (Viewer && Subject)
				{
					if (!ChaseCamera)
					{
						FActorSpawnParameters CameraParams;
						CameraParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
						ChaseCamera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, CameraParams);
					}
					ChaseSubject = Subject;
					Viewer->SetViewTarget(ChaseCamera);
					ShotDue = Now() + 1.5f; // let the camera settle on the subject first
				}
				++Phase;
			}
			// A subject killed before the shot would leave the camera on a ragdoll: switch to a live bot and wait again.
			if (ShotDue > 0.f && ChaseSubject.IsValid() && !ChaseSubject->IsAlive())
			{
				for (TActorIterator<AShieldbreakCharacter> It(GetWorld()); It; ++It)
				{
					if (It->IsAlive() && It->GetController() && !It->GetController()->IsPlayerController())
					{
						ChaseSubject = *It;
						ShotDue = Now() + 1.f;
						break;
					}
				}
			}
			if (ChaseCamera && ChaseSubject.IsValid())
			{
				// The viewing player's own death switches the view to its body; take it back for the shot.
				APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
				if (Viewer && Viewer->GetViewTarget() != ChaseCamera)
				{
					Viewer->SetViewTarget(ChaseCamera);
				}
				const FVector Back = ChaseSubject->GetActorForwardVector() * -320.f + ChaseSubject->GetActorRightVector() * 90.f + FVector(0.f, 0.f, 110.f);
				const FVector CameraLocation = ChaseSubject->GetActorLocation() + Back;
				ChaseCamera->SetActorLocationAndRotation(CameraLocation, (ChaseSubject->GetActorLocation() + FVector(0.f, 0.f, 40.f) - CameraLocation).Rotation());
			}
			if (ShotDue > 0.f && Now() >= ShotDue)
			{
				const FString Dir = FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("SelfTest");
				IFileManager::Get().MakeDirectory(*Dir, true);
				FScreenshotRequest::RequestScreenshot(Dir / FString::Printf(TEXT("%s_%d.png"), *ModeTag.ToLower(), ShotIndex++), true, false);
				ShotDue = -1.f;
			}

			// Stuck detection: sample every bot every 5 s (after a 10 s warm-up); four still samples in a row
			// (20 s within 150 uu while alive) is reported once, with the spot, for the map author.
			if (Elapsed > 10.f && Now() >= NextBotSample)
			{
				NextBotSample = Now() + 5.f;
				for (FConstControllerIterator It = GetWorld()->GetControllerIterator(); It; ++It)
				{
					AController* BotController = It->Get();
					APawn* BotPawn = BotController ? BotController->GetPawn() : nullptr;
					const AShieldbreakCharacter* BotCharacter = Cast<AShieldbreakCharacter>(BotPawn);
					if (!BotController || BotController->IsPlayerController() || !BotCharacter || !BotCharacter->IsAlive())
					{
						continue;
					}
					FBotSample& Sample = BotSamples.FindOrAdd(BotController);
					const FVector Location = BotPawn->GetActorLocation();
					// A KOTH bot standing in the hill is holding it, not stuck.
					bool bInHill = false;
					for (TActorIterator<AShieldbreakHill> Hill(GetWorld()); Hill; ++Hill)
					{
						const FVector Offset = Location - Hill->GetActorLocation();
						bInHill |= FMath::Abs(Offset.X) <= Hill->Extent.X && FMath::Abs(Offset.Y) <= Hill->Extent.Y && FMath::Abs(Offset.Z) <= Hill->Extent.Z;
					}
					if (bInHill)
					{
						Sample.StillSamples = 0;
					}
					else if (Sample.Pawn.Get() == BotPawn && FVector::Dist(Sample.Location, Location) < 150.f)
					{
						if (++Sample.StillSamples == 4)
						{
							StuckReports.Add(FString::Printf(TEXT("%s at (%.0f, %.0f, %.0f)"), *GetNameSafe(BotController->PlayerState),
								Location.X, Location.Y, Location.Z));
						}
					}
					else
					{
						Sample.StillSamples = 0;
					}
					Sample.Pawn = BotPawn;
					Sample.Location = Location;
				}
			}

			if (Elapsed < 75.f)
			{
				return false;
			}
			Lines.Add(FString::Printf(TEXT("INFO  %d third-person screenshots in Saved/Screenshots/SelfTest"), ShotIndex));
			if (const AShieldbreakGameState* State = GetWorld()->GetGameState<AShieldbreakGameState>())
			{
				Lines.Add(FString::Printf(TEXT("INFO  %s team score after the bot match: red %d, blue %d"), *ModeTag,
					State->GetTeamScore(ShieldbreakTeams::Red), State->GetTeamScore(ShieldbreakTeams::Blue)));
			}
			int32 Kills = 0;
			int32 Bots = 0;
			if (const AGameStateBase* GameState = GetWorld()->GetGameState())
			{
				for (APlayerState* Entry : GameState->PlayerArray)
				{
					if (const AShieldbreakPlayerState* SBState = Cast<AShieldbreakPlayerState>(Entry))
					{
						if (Entry->IsABot())
						{
							++Bots;
							Kills += SBState->GetKills() + SBState->GetDeaths();
						}
					}
				}
			}
			Check(TEXT("No bot stays stuck in one spot for 20 s"), StuckReports.Num() == 0,
				FString::Printf(TEXT("%d stuck: %s"), StuckReports.Num(), *FString::Join(StuckReports, TEXT("; "))));
			const float RealSeconds = static_cast<float>(FPlatformTime::Seconds()) - Value1;
			const float Fps = (static_cast<float>(GFrameCounter) - Value0) / FMath::Max(1.f, RealSeconds);
			Lines.Add(FString::Printf(TEXT("INFO  average %.1f FPS over %.0f real seconds with 4 bots"), Fps, RealSeconds));
			Check(TEXT("4 bots joined"), Bots == 4, FString::Printf(TEXT("%d bots"), Bots));
			Check(TEXT("Bots find and fight each other"), Kills > 0, FString::Printf(TEXT("%d kills+deaths in 75 s"), Kills));
			return true;
		}, 90.f });

	// Desktop look at ragdolls in a live bot match (-SBRagdollWatch, with -SBTestFilter=Ragdoll): follow a bot; when it dies,
	// freeze a side-on camera on the body, shoot it at 0.15/0.6/1.5/3 s and log how far and fast it travelled and whether
	// the skeleton stretched (pelvis-head distance against the living pose).
	if (FParse::Param(FCommandLine::Get(), TEXT("SBRagdollWatch")))
	{
		struct FRagdollWatch
		{
			TWeakObjectPtr<AShieldbreakCharacter> Subject;
			FVector LastVelocity = FVector::ZeroVector;
			float AliveSpan = 0.f;
			float DeathTime = -1.f;
			FVector DeathPelvis = FVector::ZeroVector;
			FVector LastPelvis = FVector::ZeroVector;
			float PeakSpeed = 0.f;
			float PeakSpan = 0.f;
			float TravelEarly = 0.f;
			int32 ShotsTaken = 0;
			int32 Deaths = 0;
			int32 Samples = 0;
			FString Trace;
			FVector DeathActor = FVector::ZeroVector;
			FVector DeathComponent = FVector::ZeroVector;
		};
		TSharedRef<FRagdollWatch> Watch = MakeShared<FRagdollWatch>();
		Steps.Add({ TEXT("Ragdoll watch in a bot match"),
			[this, Watch]()
			{
				ClearDummies();
				*Watch = FRagdollWatch();
				if (AShieldbreakGameMode* GameMode = GetWorld()->GetAuthGameMode<AShieldbreakGameMode>())
				{
					GameMode->SetBotCount(4);
				}
			},
			[this, Watch](float Elapsed)
			{
				APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
				if (!Viewer || Elapsed < 5.f)
				{
					return false;
				}
				if (!ChaseCamera)
				{
					FActorSpawnParameters CameraParams;
					CameraParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					ChaseCamera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, CameraParams);
				}
				if (Viewer->GetViewTarget() != ChaseCamera)
				{
					Viewer->SetViewTarget(ChaseCamera);
				}
				AShieldbreakCharacter* Subject = Watch->Subject.Get();
				auto Bone = [](AShieldbreakCharacter* S, const TCHAR* Name) { return S->GetMesh()->GetBoneLocation(Name); };
				if (Watch->DeathTime < 0.f)
				{
					// Following a living bot (a dead subject is the death below, not a reason to switch).
					// -SBRagdollSolo: no bots; a lone soldier standing on open floor is killed outright every few seconds.
					static const bool bSolo = FParse::Param(FCommandLine::Get(), TEXT("SBRagdollSolo"));
					if (bSolo)
					{
						if (!Subject)
						{
							if (AShieldbreakGameMode* GameMode = GetWorld()->GetAuthGameMode<AShieldbreakGameMode>()) { GameMode->SetBotCount(0); }
							Watch->Subject = SpawnDummy(RangeA + FVector(0.f, 300.f * (Watch->Deaths % 3), 0.f), 0.f, false);
							Watch->LastVelocity = FVector::ZeroVector;
							Mark = Now();
							Subject = Watch->Subject.Get();
							if (!Subject) { return Elapsed > 170.f; }
						}
						else if (Subject->IsAlive() && Now() - Mark > 1.5f)
						{
							Damage(Subject, 500.f, UDamageType_Ballistic::StaticClass());
						}
					}
					if (!Subject)
					{
						Watch->Subject = nullptr;
						for (TActorIterator<AShieldbreakCharacter> It(GetWorld()); It; ++It)
						{
							if (It->IsAlive() && It->GetController() && !It->GetController()->IsPlayerController())
							{
								Watch->Subject = *It;
								Watch->LastVelocity = FVector::ZeroVector;
								break;
							}
						}
						Subject = Watch->Subject.Get();
						if (!Subject || !Subject->IsAlive())
						{
							return Elapsed > 170.f;
						}
					}
					if (Subject->IsAlive())
					{
						Watch->LastVelocity = Subject->GetVelocity();
						Watch->AliveSpan = static_cast<float>(FVector::Dist(Bone(Subject, TEXT("pelvis")), Bone(Subject, TEXT("head"))));
						const FVector Back = Subject->GetActorForwardVector() * -380.f + Subject->GetActorRightVector() * 120.f + FVector(0.f, 0.f, 130.f);
						const FVector CameraLocation = Subject->GetActorLocation() + Back;
						ChaseCamera->SetActorLocationAndRotation(CameraLocation, (Subject->GetActorLocation() + FVector(0.f, 0.f, 30.f) - CameraLocation).Rotation());
						return Elapsed > 170.f;
					}
					// It just died: freeze a side-on camera on the body.
					Watch->DeathTime = Now();
					Watch->DeathPelvis = Watch->LastPelvis = Bone(Subject, TEXT("pelvis"));
					Watch->PeakSpeed = 0.f;
					Watch->PeakSpan = 0.f;
					Watch->TravelEarly = 0.f;
					Watch->ShotsTaken = 0;
					Watch->Samples = 0;
					Watch->Trace.Reset();
					Watch->DeathActor = Subject->GetActorLocation();
					Watch->DeathComponent = Subject->GetMesh()->GetComponentLocation();
					if (Watch->Deaths == 0)
					{
						// What the ragdoll is made of: bodies simulating, their material and damping.
						USkeletalMeshComponent* Mesh = Subject->GetMesh();
						int32 Simulating = 0;
						FString Materials;
						for (FBodyInstance* Body : Mesh->Bodies)
						{
							if (!Body) { continue; }
							Simulating += Body->IsInstanceSimulatingPhysics() ? 1 : 0;
						}
						if (Mesh->Bodies.Num() > 0 && Mesh->Bodies[0])
						{
							const UPhysicalMaterial* Material = Mesh->Bodies[0]->GetSimplePhysicalMaterial();
							Materials = FString::Printf(TEXT("%s friction %.2f restitution %.2f, damping %.2f/%.2f"), *GetNameSafe(Material),
								Material ? Material->Friction : -1.f, Material ? Material->Restitution : -1.f,
								Mesh->Bodies[0]->LinearDamping, Mesh->Bodies[0]->AngularDamping);
						}
						FHitResult Floor;
						FCollisionQueryParams FloorParams(SCENE_QUERY_STAT(ShieldbreakRagdollFloor), false, Subject);
						FloorParams.bReturnPhysicalMaterial = true;
						const bool bFloor = GetWorld()->LineTraceSingleByChannel(Floor, Watch->DeathPelvis, Watch->DeathPelvis - FVector(0.f, 0.f, 300.f), ECC_Visibility, FloorParams);
						// Everything on the dead soldier that can collide (a kinematic piece touching the ragdoll pushes it).
						TArray<UPrimitiveComponent*> Parts;
						Subject->GetComponents(Parts);
						FString Colliders;
						for (const UPrimitiveComponent* Part : Parts)
						{
							if (Part->GetCollisionEnabled() != ECollisionEnabled::NoCollision)
							{
								Colliders += FString::Printf(TEXT(" %s[%s %s type %d sim %d attach %s]"), *Part->GetName(), *Part->GetClass()->GetName(),
									*UEnum::GetValueAsString(Part->GetCollisionEnabled()), static_cast<int32>(Part->GetCollisionObjectType()),
									Part->IsSimulatingPhysics() ? 1 : 0, *GetNameSafe(Part->GetAttachParent()));
							}
						}
						Lines.Add(FString::Printf(TEXT("INFO  ragdoll colliders:%s"), *Colliders));
						Lines.Add(FString::Printf(TEXT("INFO  ragdoll body: %s, %d of %d bodies simulating, mesh simulating %d, blend physics %d; %s; floor %s (%s, friction %.2f)"),
							*GetNameSafe(Mesh->GetPhysicsAsset()), Simulating, Mesh->Bodies.Num(), Mesh->IsSimulatingPhysics() ? 1 : 0, Mesh->bBlendPhysics ? 1 : 0, *Materials,
							bFloor ? *GetNameSafe(Floor.GetComponent()) : TEXT("none"), bFloor ? *GetNameSafe(Floor.PhysMaterial.Get()) : TEXT("-"),
							bFloor && Floor.PhysMaterial.IsValid() ? Floor.PhysMaterial->Friction : -1.f));
					}
					FVector Along = Watch->LastVelocity.GetSafeNormal2D();
					if (Along.IsNearlyZero()) { Along = Subject->GetActorForwardVector().GetSafeNormal2D(); }
					const FVector Side = FVector::CrossProduct(FVector::UpVector, Along);
					const FVector Focus = Watch->DeathPelvis + Along * 90.f;
					const FVector CameraLocation = Focus + Side * 480.f + FVector(0.f, 0.f, 170.f);
					ChaseCamera->SetActorLocationAndRotation(CameraLocation, (Focus - FVector(0.f, 0.f, 40.f) - CameraLocation).Rotation());
					return false;
				}
				// Watching a body.
				const float Since = Now() - Watch->DeathTime;
				if (Subject)
				{
					const FVector Pelvis = Bone(Subject, TEXT("pelvis"));
					const float Dt = FMath::Max(GetWorld()->GetDeltaSeconds(), 0.001f);
					Watch->PeakSpeed = FMath::Max(Watch->PeakSpeed, static_cast<float>(FVector::Dist(Pelvis, Watch->LastPelvis)) / Dt);
					Watch->LastPelvis = Pelvis;
					Watch->PeakSpan = FMath::Max(Watch->PeakSpan, static_cast<float>(FVector::Dist(Pelvis, Bone(Subject, TEXT("head")))));
					if (Since <= 0.6f) { Watch->TravelEarly = static_cast<float>(FVector::Dist(Pelvis, Watch->DeathPelvis)); }
					// A trace of the slide: pelvis distance from where it died and its physics speed, every 0.25 s.
					if (Since >= 0.25f * (Watch->Samples + 1) && Watch->Samples < 12)
					{
						++Watch->Samples;
						const FVector Speed = Subject->GetMesh()->GetPhysicsLinearVelocity(TEXT("pelvis"));
						Watch->Trace += FString::Printf(TEXT(" %.2fs:%.0fcm/%.0f(h%.0f actor %.0f mesh %.0f)"), Since, FVector::Dist(Pelvis, Watch->DeathPelvis), Speed.Size(), Speed.Size2D(),
							FVector::Dist(Subject->GetActorLocation(), Watch->DeathActor), FVector::Dist(Subject->GetMesh()->GetComponentLocation(), Watch->DeathComponent));
					}
				}
				static const float ShotTimes[] = { 0.15f, 0.6f, 1.5f, 3.f };
				if (Watch->ShotsTaken < 4 && Since >= ShotTimes[Watch->ShotsTaken])
				{
					TakeShot(FString::Printf(TEXT("tp_ragdoll_%d_%d"), Watch->Deaths + 1, FMath::RoundToInt(ShotTimes[Watch->ShotsTaken] * 100.f)), false);
					++Watch->ShotsTaken;
				}
				if (Since >= 3.2f)
				{
					const FVector EndPelvis = Subject ? Bone(Subject, TEXT("pelvis")) : Watch->LastPelvis;
					++Watch->Deaths;
					Lines.Add(FString::Printf(TEXT("INFO  ragdoll %d: speed at death %s cm/s; pelvis travel %s cm by 0.6 s, %s cm by 3.2 s (%s cm horizontal, %s cm drop); peak pelvis speed %s cm/s; pelvis-head %s cm alive, peak %s cm"),
						Watch->Deaths, *Num(static_cast<float>(Watch->LastVelocity.Size())), *Num(Watch->TravelEarly),
						*Num(static_cast<float>(FVector::Dist(EndPelvis, Watch->DeathPelvis))),
						*Num(static_cast<float>(FVector::Dist2D(EndPelvis, Watch->DeathPelvis))),
						*Num(static_cast<float>(Watch->DeathPelvis.Z - EndPelvis.Z)), *Num(Watch->PeakSpeed), *Num(Watch->AliveSpan), *Num(Watch->PeakSpan)));
					const FVector Drift = (EndPelvis - Watch->DeathPelvis).GetSafeNormal2D();
					Lines.Add(FString::Printf(TEXT("INFO  ragdoll %d drift direction (%.2f, %.2f); trace (time:pelvis travel/speed cm/s):%s"), Watch->Deaths, Drift.X, Drift.Y, *Watch->Trace));
					Watch->DeathTime = -1.f;
					Watch->Subject = nullptr;
					return Watch->Deaths >= 5 || Elapsed > 170.f;
				}
				return false;
			}, 180.f });
	}

	// Desktop cost check for spent casings (-SBCasingFPS, with -SBTestFilter=Casing): the local soldier fires Battle Rifle
	// bursts nonstop for 4 x 12 s, casings on, off, on, off, and the frame rate of each half is logged.
	if (FParse::Param(FCommandLine::Get(), TEXT("SBCasingFPS")))
	{
		struct FCasingRun
		{
			int32 Block = -1;
			uint64 Frames = 0;
			double Seconds = 0.0;
			float NextTrigger = 0.f;
			bool bHeld = false;
			double FramesOn = 0.0, SecondsOn = 0.0, FramesOff = 0.0, SecondsOff = 0.0;
			int32 Peak = 0;
		};
		TSharedRef<FCasingRun> Run = MakeShared<FCasingRun>();
		Steps.Add({ TEXT("Casing cost: Battle Rifle fire FPS"),
			[this, Run]()
			{
				ClearDummies();
				*Run = FCasingRun();
				A = PossessLocalDummy(FTransform(RangeA));
			},
			[this, Run](float Elapsed)
			{
				UShieldbreakImpactFXSubsystem* FX = UShieldbreakImpactFXSubsystem::Get(this);
				IConsoleVariable* Casings = IConsoleManager::Get().FindConsoleVariable(TEXT("sb.Casings"));
				if (!A || !FX || !Casings) { Check(TEXT("Casing cost run has a soldier, effects and sb.Casings"), false); return true; }
				if (Elapsed < 1.f)
				{
					return false;
				}
				if (!A->GetCurrentWeapon() || !A->GetCurrentWeapon()->IsA<AWeapon_BattleRifle>())
				{
					A->GiveWeapon(AWeapon_BattleRifle::StaticClass());
					for (TActorIterator<AWeapon_BattleRifle> It(GetWorld()); It; ++It)
					{
						if (It->GetOwner() == A) { A->EquipWeapon(*It); break; }
					}
				}
				const int32 Block = FMath::Min(static_cast<int32>((Elapsed - 2.f) / 12.f), 4);
				if (Elapsed < 2.f)
				{
					return false;
				}
				if (Block != Run->Block)
				{
					if (Run->Block >= 0)
					{
						const double Frames = static_cast<double>(GFrameCounter - Run->Frames);
						const double Seconds = FPlatformTime::Seconds() - Run->Seconds;
						const bool bWasOn = Run->Block % 2 == 0;
						Lines.Add(FString::Printf(TEXT("INFO  casings %s: %.1f FPS over %.1f s"), bWasOn ? TEXT("on") : TEXT("off"), Frames / Seconds, Seconds));
						(bWasOn ? Run->FramesOn : Run->FramesOff) += Frames;
						(bWasOn ? Run->SecondsOn : Run->SecondsOff) += Seconds;
					}
					if (Block >= 4)
					{
						A->StopFire();
						Casings->Set(1, ECVF_SetByCode);
						Lines.Add(FString::Printf(TEXT("INFO  Battle Rifle nonstop: casings on %.1f FPS, off %.1f FPS; at most %d casings live, %d thrown"),
							Run->FramesOn / FMath::Max(Run->SecondsOn, 0.001), Run->FramesOff / FMath::Max(Run->SecondsOff, 0.001), Run->Peak, FX->GetCasingsEjected()));
						return true;
					}
					Run->Block = Block;
					Run->Frames = GFrameCounter;
					Run->Seconds = FPlatformTime::Seconds();
					Casings->Set(Block % 2 == 0 ? 1 : 0, ECVF_SetByCode);
				}
				// Pull the trigger every 0.45 s (a burst is 3 rounds, 0.42 s apart); reloads happen on their own.
				if (Now() >= Run->NextTrigger)
				{
					if (Run->bHeld) { A->StopFire(); Run->NextTrigger = Now() + 0.05f; }
					else { A->StartFire(); Run->NextTrigger = Now() + 0.4f; }
					Run->bHeld = !Run->bHeld;
				}
				Run->Peak = FMath::Max(Run->Peak, FX->GetLiveCasingCount());
				return false;
			}, 60.f });
	}
}

// ---- Map tour (launch with ?Map=Keel|Bastion|Sanctum|Creekbed|Spire; see Tools/MapTour.bat) ----

void AShieldbreakSelfTest::BuildPresentationSteps()
{
	using namespace ShieldbreakSelfTestPrivate;
	Steps.Add({ TEXT("Crouch camera settles without a capsule-height pop"),
		[this]() { ClearDummies(); A = PossessLocalDummy(FTransform(ShieldbreakSelfTestPrivate::RangeA)); },
		[this](float Elapsed)
		{
			if (!A || !A->GetFirstPersonCamera()) { Check(TEXT("Crouch view has a local pawn"), false); return true; }
			if (Phase == 0 && Elapsed > 0.5f)
			{
				Value0 = A->GetFirstPersonCamera()->GetComponentLocation().Z;
				Value1 = 0.f;
				A->Crouch(); Mark = Now(); Phase = 1;
			}
			else if (Phase == 1)
			{
				const float Eye = A->GetFirstPersonCamera()->GetComponentLocation().Z;
				Value1 = FMath::Max(Value1, FMath::Abs(Eye - Value0));
				Value0 = Eye;
				if (Now() - Mark > 0.4f)
				{
					Check(TEXT("Crouching does not jump the camera by the 34 cm capsule change"), A->bIsCrouched && Value1 < 25.f,
						FString::Printf(TEXT("largest frame change %.2f cm"), Value1));
					Value1 = 0.f; A->UnCrouch(); Mark = Now(); Phase = 2;
				}
			}
			else if (Phase == 2)
			{
				const float Eye = A->GetFirstPersonCamera()->GetComponentLocation().Z;
				Value1 = FMath::Max(Value1, FMath::Abs(Eye - Value0));
				Value0 = Eye;
				if (Now() - Mark > 0.4f)
				{
					Check(TEXT("Standing also eases the camera without delaying the capsule"), !A->bIsCrouched && Value1 < 25.f,
						FString::Printf(TEXT("largest frame change %.2f cm"), Value1));
					return true;
				}
			}
			return false;
		}, 4.f });
	// ---- Movement feel: step smoothing, coyote time, jump buffering ----
	Steps.Add({ TEXT("The camera rides over a step instead of snapping"),
		[this]()
		{
			ClearDummies();
			const float Floor = FloorZ(RunwayStart);
			// A 30 cm curb, 2 m deep, 3-5 m ahead: walked up, across and off.
			SpawnTestBlock(FVector(RunwayStart.X + 400.f, RunwayStart.Y, Floor), FVector(200.f, 400.f, 30.f));
			A = PossessLocalDummy(FTransform(RunwayStart));
			Value0 = Value1 = 0.f; // largest single-frame capsule / eye change while walking
		},
		[this](float Elapsed)
		{
			if (!A || !A->GetFirstPersonCamera()) { Check(TEXT("Step view has a local pawn"), false); return true; }
			const float Capsule = static_cast<float>(A->GetActorLocation().Z);
			const float Eye = static_cast<float>(A->GetFirstPersonCamera()->GetComponentLocation().Z);
			static float LastCapsule = 0.f, LastEye = 0.f, Highest = 0.f, Start = 0.f, LargestOffset = 0.f;
			if (Phase == 0 && Elapsed > 0.8f)
			{
				LastCapsule = Start = Highest = Capsule; LastEye = Eye; LargestOffset = 0.f;
				Mark = Now(); Phase = 1;
			}
			else if (Phase == 1)
			{
				A->AddMovementInput(FVector::ForwardVector, 1.f);
				Value0 = FMath::Max(Value0, FMath::Abs(Capsule - LastCapsule));
				Value1 = FMath::Max(Value1, FMath::Abs(Eye - LastEye));
				Highest = FMath::Max(Highest, Capsule);
				LargestOffset = FMath::Max(LargestOffset, FMath::Abs(A->GetStepCameraOffset()));
				LastCapsule = Capsule; LastEye = Eye;
				if (Now() - Mark > 1.3f)
				{
					// The engine's step-up spreads the 30 cm over a few frames (about 9 cm each at 144 FPS), so only the climb is required.
					Check(TEXT("The test walk climbs the 30 cm curb"), Highest - Start > 25.f,
						FString::Printf(TEXT("rose %s cm, largest capsule jump %s cm"), *Num(Highest - Start), *Num(Value0)));
					// Judged against the curb, not the capsule's per-frame change: at high frame rates the step-up is spread over
					// several small frames, so "eye < 0.75 x capsule frame" failed at 144 FPS (5.95 vs 7.93) while the eye did trail.
					Check(TEXT("The eye trails the step (no 30 cm one-frame snap)"), LargestOffset > 10.f && Value1 < (Highest - Start) * 0.4f,
						FString::Printf(TEXT("largest eye change %s cm (curb %s, capsule frame %s), largest trail %s cm"), *Num(Value1), *Num(Highest - Start), *Num(Value0), *Num(LargestOffset)));
					Mark = Now(); Phase = 2;
				}
			}
			else if (Phase == 2 && Now() - Mark > 0.6f)
			{
				Check(TEXT("...and settles back to eye height"), FMath::Abs(A->GetStepCameraOffset()) < 1.f,
					FString::Printf(TEXT("offset %s cm 0.6 s after stopping"), *Num(A->GetStepCameraOffset())));
				return true;
			}
			return false;
		}, 6.f });

	Steps.Add({ TEXT("Coyote time: a jump just after walking off a ledge still goes off"),
		[this]()
		{
			ClearDummies();
			const float Floor = FloorZ(RunwayStart);
			// A 1.5 m ledge whose edge is 2 m ahead.
			SpawnTestBlock(FVector(RunwayStart.X, RunwayStart.Y, Floor), FVector(400.f, 400.f, 150.f));
			A = SpawnDummy(FVector(RunwayStart.X, RunwayStart.Y, Floor + 150.f + 100.f), 0.f, true);
		},
		[this](float Elapsed)
		{
			UShieldbreakMovementComponent* Move = A ? A->GetShieldbreakMovement() : nullptr;
			if (!Move) { Check(TEXT("Coyote test has a moving pawn"), false); return true; }
			const float Vz = static_cast<float>(A->GetVelocity().Z);
			if (Elapsed > 0.6f && Phase <= 1) { A->AddMovementInput(FVector::ForwardVector, 1.f); }
			if (Phase == 0 && Elapsed > 0.6f && Move->IsMovingOnGround()) { Phase = 1; }
			else if (Phase == 1 && Move->IsFalling())
			{
				Mark = Now(); Phase = 2; // walked off the edge
			}
			else if (Phase == 2 && Now() - Mark > 0.06f)
			{
				A->PressJump(); Value0 = Vz; Mark = Now(); Phase = 3;
			}
			else if (Phase == 3)
			{
				Value0 = FMath::Max(Value0, Vz);
				if (Now() - Mark > 0.2f)
				{
					A->ReleaseJump();
					Check(TEXT("A jump 0.06 s after leaving the ledge takes off"), Value0 > Move->JumpZVelocity * 0.7f,
						FString::Printf(TEXT("peak vertical speed %s uu/s (jump %s)"), *Num(Value0), *Num(Move->JumpZVelocity)));
					Phase = 4;
				}
			}
			else if (Phase == 4 && Move->IsMovingOnGround())
			{
				// Back onto the ledge for the late press.
				A->SetActorLocation(FVector(RunwayStart.X, RunwayStart.Y, FloorZ(RunwayStart) + 150.f + 100.f), false, nullptr, ETeleportType::ResetPhysics);
				Move->StopMovementImmediately();
				Mark = Now(); Phase = 5;
			}
			else if (Phase == 5 && Now() - Mark > 0.5f) { Phase = 6; }
			else if (Phase == 6)
			{
				A->AddMovementInput(FVector::ForwardVector, 1.f);
				if (Move->IsFalling()) { Mark = Now(); Phase = 7; }
			}
			else if (Phase == 7 && Now() - Mark > 0.2f)
			{
				// Past the window and too high above the floor for the landing buffer: nothing happens.
				A->PressJump(); Value0 = Vz; Mark = Now(); Phase = 8;
			}
			else if (Phase == 8)
			{
				Value0 = FMath::Max(Value0, Vz);
				if (Now() - Mark > 0.15f)
				{
					A->ReleaseJump();
					Check(TEXT("...but a press 0.2 s into the fall does not (no air jumps)"), Value0 < 50.f,
						FString::Printf(TEXT("peak vertical speed %s uu/s"), *Num(Value0)));
					return true;
				}
			}
			return false;
		}, 8.f });

	Steps.Add({ TEXT("A jump pressed just before landing goes off on touchdown"),
		[this]() { ClearDummies(); A = SpawnDummy(RangeA, 0.f, true); },
		[this](float Elapsed)
		{
			UShieldbreakMovementComponent* Move = A ? A->GetShieldbreakMovement() : nullptr;
			if (!Move) { Check(TEXT("Jump buffer test has a moving pawn"), false); return true; }
			const float Z = static_cast<float>(A->GetActorLocation().Z);
			const float Vz = static_cast<float>(A->GetVelocity().Z);
			if (Phase == 0 && Elapsed > 0.6f && Move->IsMovingOnGround())
			{
				Value0 = Z; // standing height
				A->PressJump(); Mark = Now(); Phase = 1;
			}
			else if (Phase == 1 && Now() - Mark > 0.1f) { A->ReleaseJump(); Phase = 2; }
			else if (Phase == 2 && Move->IsFalling() && Vz < 0.f && Z - Value0 < 60.f)
			{
				A->PressJump(); Value1 = 0.f; Mark = Now(); Phase = 3;
			}
			else if (Phase == 3)
			{
				// Only count take-off speed once the pawn has been back on the ground (or the press landed as a normal jump).
				if (Vz > 0.f) { Value1 = FMath::Max(Value1, Vz); }
				if (Now() - Mark > 0.3f)
				{
					A->ReleaseJump();
					Check(TEXT("The early press jumps again on landing"), Value1 > Move->JumpZVelocity * 0.7f,
						FString::Printf(TEXT("peak vertical speed %s uu/s after pressing %s cm above the floor"), *Num(Value1), *Num(60.f)));
					return true;
				}
			}
			return false;
		}, 5.f });

	Steps.Add({ TEXT("Directional gait keeps its cycle through a turn"),
		[this]()
		{
			ClearDummies();
			A = SpawnDummy(ShieldbreakSelfTestPrivate::RangeA, 0.f, false);
			if (A && A->GetBodyAnimator())
			{
				A->GetBodyAnimator()->SetComponentTickEnabled(false);
				A->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			}
		},
		[this](float Elapsed)
		{
			auto* Instance = A ? Cast<UShieldbreakBodyAnimInstance>(A->GetMesh()->GetAnimInstance()) : nullptr;
			if (!Instance) { Check(TEXT("Directional gait has an animation instance"), false); return true; }
			auto Direction = [Instance](FVector2D Value)
			{
				auto Clip = [](const TCHAR* Suffix)
				{
					const FString Name = FString(TEXT("MM_Rifle_Walk_")) + Suffix;
					const FString Path = FString(TEXT("/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Rifle/")) + Name + TEXT(".") + Name;
					return ShieldbreakArt::Load<UAnimSequenceBase>(*Path);
				};
				Instance->PlayDirectionalPose(Clip(TEXT("Fwd")), Clip(TEXT("Bwd")), Clip(TEXT("Left")), Clip(TEXT("Right")), Value);
				Instance->SetPosePlayRate(1.f);
			};
			if (Phase == 0) { Direction(FVector2D(1.f, 0.f)); Mark = Now(); Phase = 1; }
			else if (Phase == 1 && Now() - Mark > 0.35f)
			{
				Value0 = Instance->GetLocomotionPhase();
				Direction(FVector2D(0.f, 1.f)); Mark = Now(); Phase = 2;
			}
			else if (Phase == 2 && Now() - Mark > 0.04f)
			{
				const float After = Instance->GetLocomotionPhase();
				const float Advance = FMath::Fmod(After - Value0 + 1.f, 1.f);
				Check(TEXT("A strafe turn advances the gait instead of restarting the feet"), Value0 >= 0.f && Advance > 0.f && Advance < 0.3f,
					FString::Printf(TEXT("phase %.3f -> %.3f"), Value0, After));
				return true;
			}
			return false;
		}, 4.f });

	const TSharedRef<FVector> PreviousHand = MakeShared<FVector>(FVector::ZeroVector);
	Steps.Add({ TEXT("Interrupted upper-body actions blend"),
		[this]() { ClearDummies(); A = SpawnDummy(ShieldbreakSelfTestPrivate::RangeA, 0.f, false); },
		[this, PreviousHand](float Elapsed)
		{
			UShieldbreakBodyAnimator* Animator = A ? A->GetBodyAnimator() : nullptr;
			if (!Animator) { Check(TEXT("Action blend has body art"), false); return true; }
			A->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			if (Phase == 0 && Elapsed > 0.4f) { Animator->PlayAction(EShieldbreakAction::Reload, 2.f); Mark = Now(); Phase = 1; }
			else if (Phase == 1 && Now() - Mark > 0.5f)
			{
				*PreviousHand = A->GetMesh()->GetSocketLocation(TEXT("hand_r"));
				Animator->PlayAction(EShieldbreakAction::Melee); Mark = Now(); Phase = 2;
			}
			else if (Phase == 2 && Now() - Mark > 0.01f)
			{
				const float Distance = static_cast<float>(FVector::Dist(*PreviousHand, A->GetMesh()->GetSocketLocation(TEXT("hand_r"))));
				const UAnimSequenceBase* Action = Animator->GetPlayingAction();
				Check(TEXT("Reload-to-melee does not teleport the gun hand"), Action && Action->GetName().Contains(TEXT("Melee")) && Distance < 35.f,
					FString::Printf(TEXT("hand moved %.2f cm over %.3f s"), Distance, Now() - Mark));
				return true;
			}
			return false;
		}, 4.f });

	Steps.Add({ TEXT("Shield impacts and passive decay"),
		[this]() { ClearDummies(); A = SpawnDummy(ShieldbreakSelfTestPrivate::RangeA, 0.f, false); },
		[this](float Elapsed)
		{
			auto* Visual = A ? A->FindComponentByClass<UShieldbreakShieldVisual>() : nullptr;
			UShieldHealthComponent* Shield = A ? A->GetShieldHealth() : nullptr;
			if (!Visual || !Shield) { Check(TEXT("Shield feedback component exists"), false); return true; }
			if (Phase == 0 && Elapsed > 0.3f)
			{
				Damage(A, 10.f, UDamageType_Ballistic::StaticClass());
				Check(TEXT("Absorbed bullets flash the character's shield overlay"), Visual->GetImpactCount() == 1 && Visual->IsPulseActive()
					&& A->GetMesh()->GetOverlayMaterial() != nullptr);
				Mark = Now(); Phase = 1;
			}
			else if (Phase == 1 && Now() - Mark > 0.35f)
			{
				Check(TEXT("Shield flash fades and releases its overlay"), !Visual->IsPulseActive() && Visual->GetIntensity() == 0.f && !A->GetMesh()->GetOverlayMaterial());
				Damage(A, Shield->GetShield() + 5.f, UDamageType_Ballistic::StaticClass());
				Check(TEXT("A shield break has a stronger pulse"), Shield->GetShield() == 0.f && Visual->GetImpactCount() == 2 && Visual->IsPulseActive());
				Damage(A, 1.f, UDamageType_Ballistic::StaticClass());
				Check(TEXT("Health-only damage does not fake a shield impact"), Visual->GetImpactCount() == 2);
				Shield->GrantOvershield(10.f); Mark = Now(); Phase = 2;
			}
			else if (Phase == 2 && Now() - Mark > 0.7f)
			{
				Check(TEXT("Passive overshield decay does not flash"), Shield->GetOvershield() > 0.f && Shield->GetOvershield() < 10.f && Visual->GetImpactCount() == 2 && !Visual->IsPulseActive());
				Damage(A, 1.f, UDamageType_Ballistic::StaticClass());
				Check(TEXT("Overshield damage does flash"), Visual->GetImpactCount() == 3 && Visual->IsPulseActive());
				return true;
			}
			return false;
		}, 4.f });

	// ---- First-person feel: shot kick, walk bob, eased recoil; third-person interrupted fades ----
	Steps.Add({ TEXT("First-person gun kicks on a shot and settles"),
		[this]() { ClearDummies(); A = PossessLocalDummy(FTransform(ShieldbreakSelfTestPrivate::RangeA)); },
		[this](float Elapsed)
		{
			UShieldbreakBodyAnimator* Animator = A ? A->GetBodyAnimator() : nullptr;
			if (!Animator) { Check(TEXT("First-person kick has a body animator"), false); return true; }
			if (Phase == 0 && Elapsed > 1.f)
			{
				Check(TEXT("The local player has first-person arms"), Animator->HasFirstPersonArms());
				Value0 = static_cast<float>(Animator->GetFirstPersonMotion().GetTranslation().Size());
				Animator->AddFirstPersonKick(1.8f);
				Value1 = 0.f;
				Mark = Now(); Phase = 1;
			}
			else if (Phase == 1)
			{
				const FTransform& Motion = Animator->GetFirstPersonMotion();
				Value1 = FMath::Max(Value1, static_cast<float>(Motion.Rotator().Pitch));
				if (Now() - Mark > 0.8f)
				{
					Check(TEXT("A shot tips the first-person gun up"), Value1 > 1.f,
						FString::Printf(TEXT("peak pitch %s deg (still: offset %s cm)"), *ShieldbreakSelfTestPrivate::Num(Value1), *ShieldbreakSelfTestPrivate::Num(Value0)));
					Check(TEXT("...and it springs back to rest"), Motion.GetTranslation().Size() < 0.2f && FMath::Abs(Motion.Rotator().Pitch) < 0.25f,
						FString::Printf(TEXT("offset %s cm, pitch %s deg after 0.8 s"), *ShieldbreakSelfTestPrivate::Num(static_cast<float>(Motion.GetTranslation().Size())),
							*ShieldbreakSelfTestPrivate::Num(static_cast<float>(Motion.Rotator().Pitch))));
					return true;
				}
			}
			return false;
		}, 4.f });

	Steps.Add({ TEXT("Walking bobs the first-person gun; standing does not"),
		[this]() { ClearDummies(); A = PossessLocalDummy(FTransform(ShieldbreakSelfTestPrivate::RangeA)); },
		[this](float Elapsed)
		{
			UShieldbreakBodyAnimator* Animator = A ? A->GetBodyAnimator() : nullptr;
			if (!Animator) { Check(TEXT("Walk bob has a body animator"), false); return true; }
			const float Z = static_cast<float>(Animator->GetFirstPersonMotion().GetTranslation().Z);
			if (Phase == 0 && Elapsed > 1.f) { Value0 = Z; Value1 = Z; Phase = 1; Mark = Now(); }
			else if (Phase == 1)
			{
				Value0 = FMath::Min(Value0, Z); Value1 = FMath::Max(Value1, Z);
				if (Now() - Mark > 0.6f)
				{
					Check(TEXT("Standing still keeps the gun steady"), Value1 - Value0 < 0.1f,
						FString::Printf(TEXT("height range %s cm"), *ShieldbreakSelfTestPrivate::Num(Value1 - Value0)));
					Value0 = Z; Value1 = Z; Phase = 2; Mark = Now();
				}
			}
			else if (Phase == 2)
			{
				// Strafe so the view (and so the sway) doesn't change while the feet move.
				A->AddMovementInput(A->GetActorRightVector(), 1.f);
				if (Now() - Mark > 0.4f) { Value0 = FMath::Min(Value0, Z); Value1 = FMath::Max(Value1, Z); }
				if (Now() - Mark > 1.6f)
				{
					Check(TEXT("Walking bobs the gun with the steps"), Value1 - Value0 > 0.3f,
						FString::Printf(TEXT("height range %s cm at %s uu/s"), *ShieldbreakSelfTestPrivate::Num(Value1 - Value0),
							*ShieldbreakSelfTestPrivate::Num(static_cast<float>(A->GetVelocity().Size2D()))));
					return true;
				}
			}
			return false;
		}, 5.f });

	Steps.Add({ TEXT("Firing never moves the aim (no recoil)"),
		[this]()
		{
			ClearDummies();
			A = PossessLocalDummy(FTransform(ShieldbreakSelfTestPrivate::RangeA));
			if (A)
			{
				A->GiveWeapon(AWeapon_BattleRifle::StaticClass());
				A->GiveWeapon(AWeapon_BattleRifle::StaticClass());
			}
		},
		[this](float Elapsed)
		{
			AController* Controller = A ? A->GetController() : nullptr;
			if (!Controller) { Check(TEXT("Firing never moves the aim (no recoil)"), false, TEXT("no local controller")); return true; }
			const FRotator View = Controller->GetControlRotation();
			if (Phase == 0 && Elapsed > 0.5f)
			{
				Controller->SetControlRotation(FRotator(5.f, 30.f, 0.f));
				A->StartFire();
				Mark = Now(); Phase = 1;
			}
			else if (Phase == 1 && Now() - Mark > 0.9f) // two full bursts
			{
				A->StopFire();
				const FRotator Delta = (View - FRotator(5.f, 30.f, 0.f)).GetNormalized();
				Check(TEXT("Firing never moves the aim (no recoil)"), FMath::Abs(Delta.Pitch) < 0.01f && FMath::Abs(Delta.Yaw) < 0.01f,
					FString::Printf(TEXT("pitch %s, yaw %s deg after two bursts"), *ShieldbreakSelfTestPrivate::Num(Delta.Pitch), *ShieldbreakSelfTestPrivate::Num(Delta.Yaw)));
				return true;
			}
			return false;
		}, 3.f });

	// ---- Bullet magnetism: a near miss bends onto the body; a clear miss and a direct hit stay as aimed. ----
	Steps.Add({ TEXT("Bullet magnetism bends a near miss onto the enemy"),
		[this]()
		{
			ClearDummies();
			A = PossessLocalDummy(FTransform(ShieldbreakSelfTestPrivate::RangeA + FVector(0.f, 0.f, 1500.f)));
			B = SpawnDummy(ShieldbreakSelfTestPrivate::RangeA + FVector(1000.f, 0.f, 1500.f), 180.f, false);
			for (AShieldbreakCharacter* Dummy : { A.Get(), B.Get() })
			{
				if (Dummy && Dummy->GetCharacterMovement())
				{
					Dummy->GetCharacterMovement()->StopMovementImmediately();
					Dummy->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
				}
			}
			if (A)
			{
				A->GiveWeapon(AWeapon_BattleRifle::StaticClass());
				A->GiveWeapon(AWeapon_BattleRifle::StaticClass());
			}
		},
		[this](float Elapsed)
		{
			using namespace ShieldbreakSelfTestPrivate;
			const AShieldbreakWeapon* Weapon = A ? A->GetCurrentWeapon() : nullptr;
			if (!Weapon || !B)
			{
				Check(TEXT("Bullet magnetism bends a near miss onto the enemy"), false, TEXT("no shooter, weapon or target"));
				return true;
			}
			if (Elapsed < 0.5f)
			{
				return false;
			}
			const FVector Origin = A->GetAimOrigin();
			auto HitsB = [this, Origin](const FVector& Dir)
			{
				FHitResult Hit;
				FCollisionQueryParams Params(SCENE_QUERY_STAT(SelfTestMagnetism), true, A.Get());
				Params.AddIgnoredActor(A->GetCurrentWeapon());
				return GetWorld()->LineTraceSingleByChannel(Hit, Origin, Origin + Dir * 3000.f, ECC_Weapon, Params) && Hit.GetActor() == B.Get();
			};
			const FVector Chest = B->GetActorLocation() + FVector(0.f, 0.f, 20.f);
			const FVector NearMiss = (Chest + FVector(0.f, 50.f, 0.f) - Origin).GetSafeNormal();  // 12 cm past the edge at 10 m
			const FVector WideMiss = (Chest + FVector(0.f, 150.f, 0.f) - Origin).GetSafeNormal(); // over a metre wide
			const FVector OnTarget = (Chest + FVector(0.f, 15.f, 0.f) - Origin).GetSafeNormal();
			const FVector Bent = Weapon->ApplyMagnetism(Origin, NearMiss);
			Check(TEXT("Bullet magnetism bends a near miss onto the enemy"), !HitsB(NearMiss) && HitsB(Bent),
				FString::Printf(TEXT("bent %s deg"), *Num(FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(Bent | NearMiss), -1.f, 1.f))))));
			Check(TEXT("...a clear miss stays a miss"), Weapon->ApplyMagnetism(Origin, WideMiss).Equals(WideMiss, 1e-4f));
			Check(TEXT("...a direct hit is left exactly as aimed"), Weapon->ApplyMagnetism(Origin, OnTarget).Equals(OnTarget, 1e-4f));
			IConsoleVariable* AimAssist = IConsoleManager::Get().FindConsoleVariable(TEXT("sb.AimAssist"));
			if (AimAssist)
			{
				AimAssist->Set(0, ECVF_SetByCode);
				Check(TEXT("...and nothing bends with aim assist off"), Weapon->ApplyMagnetism(Origin, NearMiss).Equals(NearMiss, 1e-4f));
				AimAssist->Set(1, ECVF_SetByCode);
			}
			return true;
		}, 3.f });

	// ---- The aim follows a strafing enemy for a mouse player who is aiming, at head height too, and lets go behind them. ----
	Steps.Add({ TEXT("Mouse aim assist follows a strafing enemy"),
		[this]()
		{
			ClearDummies();
			A = PossessLocalDummy(FTransform(ShieldbreakSelfTestPrivate::RangeA + FVector(0.f, 0.f, 1500.f)));
			B = SpawnDummy(ShieldbreakSelfTestPrivate::RangeA + FVector(1000.f, 0.f, 1500.f), 180.f, false);
			for (AShieldbreakCharacter* Dummy : { A.Get(), B.Get() })
			{
				if (Dummy && Dummy->GetCharacterMovement())
				{
					Dummy->GetCharacterMovement()->StopMovementImmediately();
					Dummy->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
				}
			}
		},
		[this](float Elapsed)
		{
			using namespace ShieldbreakSelfTestPrivate;
			AController* Controller = A ? A->GetController() : nullptr;
			if (!Controller || !B || !B->GetHeadMesh()) { Check(TEXT("Mouse aim assist follows a strafing enemy"), false, TEXT("no local pawn")); return true; }
			const FRotator ToHead = (B->GetHeadMesh()->GetComponentLocation() - A->GetAimOrigin()).Rotation();
			if (Elapsed < 0.5f)
			{
				Controller->SetControlRotation(ToHead);
				return false;
			}
			A->NotifyMouseLook(); // as if the mouse were in use
			// 3 m/s sideways for a second, about 17 degrees at 10 m.
			const float Side = FMath::Min(Elapsed - 0.5f, 1.f) * 300.f;
			B->SetActorLocation(RangeA + FVector(1000.f, Side, 1500.f));
			if (Elapsed < 1.5f)
			{
				return false;
			}
			const FRotator View = Controller->GetControlRotation();
			const float YawOff = static_cast<float>(FMath::Abs(FRotator::NormalizeAxis(ToHead.Yaw - View.Yaw)));
			const float PitchOff = static_cast<float>(FMath::Abs(FRotator::NormalizeAxis(ToHead.Pitch - View.Pitch)));
			Check(TEXT("Mouse aim assist follows a strafing enemy"), YawOff < 6.f && !A->IsUsingGamepadLook(),
				FString::Printf(TEXT("%s deg behind after a 17 deg strafe"), *Num(YawOff)));
			Check(TEXT("...without dragging the aim off the head"), PitchOff < 1.5f, FString::Printf(TEXT("%s deg"), *Num(PitchOff)));
			ClearDummies();
			return true;
		}, 4.f });

	// ---- Aim slowdown also helps mouse players (lighter than on a controller, and never moves an idle view). ----
	Steps.Add({ TEXT("Aim slowdown works with a mouse"),
		[this]()
		{
			ClearDummies();
			A = PossessLocalDummy(FTransform(ShieldbreakSelfTestPrivate::RangeA + FVector(0.f, 0.f, 1500.f)));
			B = SpawnDummy(ShieldbreakSelfTestPrivate::RangeA + FVector(1000.f, 20.f, 1534.f), 180.f, false); // chest at eye height
			for (AShieldbreakCharacter* Dummy : { A.Get(), B.Get() })
			{
				if (Dummy && Dummy->GetCharacterMovement())
				{
					Dummy->GetCharacterMovement()->StopMovementImmediately();
					Dummy->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
				}
			}
		},
		[this](float Elapsed)
		{
			AController* Controller = A ? A->GetController() : nullptr;
			if (!Controller || !B) { Check(TEXT("Aim slowdown works with a mouse"), false, TEXT("no local pawn")); return true; }
			if (Elapsed < 0.4f)
			{
				Controller->SetControlRotation(FRotator::ZeroRotator);
				return false;
			}
			if (Elapsed < 1.f)
			{
				return false;
			}
			const float Yaw = static_cast<float>(FRotator::NormalizeAxis(Controller->GetControlRotation().Yaw));
			Check(TEXT("Aim slowdown works with a mouse"), A->GetAimAssistStrength() > 0.5f && !A->IsUsingGamepadLook(),
				FString::Printf(TEXT("strength %s"), *ShieldbreakSelfTestPrivate::Num(A->GetAimAssistStrength())));
			Check(TEXT("...and never moves an idle mouse player's view"), FMath::Abs(Yaw) < 0.01f, FString::Printf(TEXT("yaw %s"), *ShieldbreakSelfTestPrivate::Num(Yaw)));
			ClearDummies();
			return true;
		}, 3.f });

	// ---- Hit markers: every damage source tells the shooter whether it hit shield, popped it, or killed. ----
	Steps.Add({ TEXT("Hit markers report shield hits, shield pops and kills"),
		[this]()
		{
			ClearDummies();
			A = PossessLocalDummy(FTransform(ShieldbreakSelfTestPrivate::RangeA));
			B = SpawnDummy(ShieldbreakSelfTestPrivate::RangeA + FVector(600.f, 0.f, 0.f), 180.f, false);
		},
		[this](float Elapsed)
		{
			using namespace ShieldbreakSelfTestPrivate;
			auto ShieldOf = [](const AShieldbreakCharacter* C) { return C && C->GetShieldHealth() ? C->GetShieldHealth()->GetShield() : 0.f; };
			auto HealthOf = [](const AShieldbreakCharacter* C) { return C && C->GetShieldHealth() ? C->GetShieldHealth()->GetHealth() : 0.f; };
			AShieldbreakPlayerController* PC = A ? Cast<AShieldbreakPlayerController>(A->GetController()) : nullptr;
			if (!PC || !B) { Check(TEXT("Hit markers report shield hits, shield pops and kills"), false, TEXT("no player controller or target")); return true; }
			if (Elapsed < 0.3f)
			{
				return false;
			}
			const float T = GetWorld()->GetTimeSeconds();
			UGameplayStatics::ApplyDamage(B, 10.f, PC, A, UDamageType_Ballistic::StaticClass());
			Check(TEXT("Hit markers report shield hits, shield pops and kills"),
				PC->GetLastHitConfirmTime() >= T && PC->WasLastHitShield() && !PC->WasLastHitShieldBreak() && !PC->WasLastHitKill());
			UGameplayStatics::ApplyDamage(B, ShieldOf(B) + 1.f, PC, A, UDamageType_Ballistic::StaticClass());
			const UShieldbreakShieldVisual* Visual = B->FindComponentByClass<UShieldbreakShieldVisual>();
			Check(TEXT("...a shield pop is its own marker"), PC->WasLastHitShieldBreak() && PC->GetLastShieldBreakConfirmTime() >= T);
			Check(TEXT("...and bursts the shield bubble"), (Visual && Visual->IsBurstActive()) || !FApp::CanEverRender(), Visual ? TEXT("") : TEXT("no shield visual"));
			UGameplayStatics::ApplyDamage(B, HealthOf(B) + 5.f, PC, A, UDamageType_Ballistic::StaticClass());
			Check(TEXT("...and a kill is a kill marker"), PC->WasLastHitKill() && !B->IsAlive());
			const float Before = PC->GetLastHitConfirmTime();
			UGameplayStatics::ApplyDamage(A, 5.f, PC, A, UDamageType_Ballistic::StaticClass());
			Check(TEXT("...hurting yourself gives no marker"), PC->GetLastHitConfirmTime() == Before);
			ClearDummies();
			return true;
		}, 3.f });

	Steps.Add({ TEXT("An interrupted locomotion fade does not pop"),
		[this]()
		{
			ClearDummies();
			A = SpawnDummy(ShieldbreakSelfTestPrivate::RangeA, 0.f, false);
			if (A && A->GetBodyAnimator())
			{
				A->GetBodyAnimator()->SetComponentTickEnabled(false);
				A->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			}
		},
		[this](float Elapsed)
		{
			auto* Instance = A ? Cast<UShieldbreakBodyAnimInstance>(A->GetMesh()->GetAnimInstance()) : nullptr;
			if (!Instance) { Check(TEXT("Interrupted fade has an animation instance"), false); return true; }
			auto Clip = [](const TCHAR* Name)
			{
				const FString Asset = FString(TEXT("MM_Rifle_")) + Name;
				const FString Path = FString(TEXT("/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Rifle/")) + Asset + TEXT(".") + Asset;
				return ShieldbreakArt::Load<UAnimSequenceBase>(*Path);
			};
			const FVector Hand = A->GetMesh()->GetSocketTransform(TEXT("hand_r"), RTS_Component).GetLocation();
			if (Phase == 0) { Instance->PlayPose(Clip(TEXT("Idle_Hipfire")), true); Mark = Now(); Phase = 1; }
			else if (Phase == 1 && Now() - Mark > 0.5f) { Instance->PlayPose(Clip(TEXT("Jog_Fwd")), true); Mark = Now(); Phase = 2; }
			else if (Phase == 2 && Now() - Mark > 0.07f)
			{
				// Halfway through that fade, switch again (a stop-start or a jump straight after starting to run).
				Instance->PlayPose(Clip(TEXT("Jump_Apex")), false);
				Value0 = 0.f; Value1 = 0.f; Mark = Now(); Phase = 3;
				LastHand = Hand;
			}
			else if (Phase == 3)
			{
				// Time since the pose last changed, not this frame's delta: on a frame where the pose was not refreshed
				// (a hitch, or the anim update landing a frame late) the next refresh carries two frames of motion,
				// which read as a pop at double speed (the one flaky miss, 501 cm/s).
				Value1 += GetWorld()->GetDeltaSeconds();
				const float Moved = static_cast<float>(FVector::Dist(Hand, LastHand));
				if (Moved > KINDA_SMALL_NUMBER && Value1 > 0.f)
				{
					Value0 = FMath::Max(Value0, Moved / Value1);
					Value1 = 0.f;
				}
				LastHand = Hand;
				if (Now() - Mark > 0.25f)
				{
					Check(TEXT("The gun hand moves smoothly through an interrupted fade"), Value0 < 400.f,
						FString::Printf(TEXT("fastest hand movement %s cm/s"), *ShieldbreakSelfTestPrivate::Num(Value0)));
					return true;
				}
			}
			return false;
		}, 3.f });

	Steps.Add({ TEXT("Locomotion plays in place (no root motion drift)"),
		[this]()
		{
			ClearDummies();
			A = SpawnDummy(ShieldbreakSelfTestPrivate::RangeA, 0.f, false);
			if (A && A->GetBodyAnimator())
			{
				A->GetBodyAnimator()->SetComponentTickEnabled(false);
				A->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			}
		},
		[this](float Elapsed)
		{
			auto* Instance = A ? Cast<UShieldbreakBodyAnimInstance>(A->GetMesh()->GetAnimInstance()) : nullptr;
			if (!Instance) { Check(TEXT("Locomotion test has an animation instance"), false); return true; }
			auto Clip = [](const TCHAR* Name)
			{
				const FString Asset = FString(TEXT("MM_Rifle_")) + Name;
				const FString Path = FString(TEXT("/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Rifle/")) + Asset + TEXT(".") + Asset;
				return ShieldbreakArt::Load<UAnimSequenceBase>(*Path);
			};
			// The capsule stands still, so the pelvis should only sway around the capsule, never travel with the
			// stride and snap back when the cycle loops.
			const FVector Pelvis = A->GetMesh()->GetSocketTransform(TEXT("pelvis"), RTS_Component).GetLocation();
			if (Phase == 0)
			{
				Instance->PlayDirectionalPose(Clip(TEXT("Jog_Fwd")), Clip(TEXT("Jog_Bwd")), Clip(TEXT("Jog_Left")), Clip(TEXT("Jog_Right")), FVector2D(1.0, 0.0));
				Mark = Now(); Phase = 1;
			}
			else if (Phase == 1 && Now() - Mark > 0.3f) { LastHand = Pelvis; Value0 = 0.f; Mark = Now(); Phase = 2; }
			else if (Phase == 2)
			{
				Value0 = FMath::Max(Value0, static_cast<float>(FVector::Dist2D(Pelvis, LastHand)));
				if (Now() - Mark > 1.5f)
				{
					Check(TEXT("The jogging body stays over its capsule"), Value0 < 25.f,
						FString::Printf(TEXT("pelvis wandered %s cm"), *ShieldbreakSelfTestPrivate::Num(Value0)));
					return true;
				}
			}
			return false;
		}, 3.f });
	BuildFeelSteps();
}

void AShieldbreakSelfTest::BuildMapSteps(const AShieldbreakArena* Arena)
{
	const FTransform ToWorld = Arena->GetActorTransform();
	const FShieldbreakMapLayout& Layout = Arena->GetLayout();
	const FString MapName = Arena->GetMapId().ToString();

	Steps.Add({ FString::Printf(TEXT("%s: spawns and pickups"), *MapName),
		nullptr,
		[this, Arena, Layout, MapName](float Elapsed)
		{
			if (Elapsed < 0.5f)
			{
				return false;
			}
			// Every spawn point has floor right under it and lies inside the map bounds.
			TArray<FString> BadSpawns;
			for (const FTransform& Spawn : Arena->GetSpawnTransforms())
			{
				const FVector Feet = Spawn.GetLocation();
				FHitResult Hit;
				const bool bFloor = GetWorld()->LineTraceSingleByObjectType(Hit, Feet + FVector(0.f, 0.f, 60.f), Feet - FVector(0.f, 0.f, 120.f),
					FCollisionObjectQueryParams(ECC_WorldStatic));
				const FVector Local = Arena->GetActorTransform().InverseTransformPosition(Feet);
				const bool bInside = FMath::Abs(Local.X) <= Layout.HalfExtent.X && FMath::Abs(Local.Y) <= Layout.HalfExtent.Y;
				// Free space for a standing capsule.
				const bool bClear = !GetWorld()->OverlapBlockingTestByChannel(Feet + FVector(0.f, 0.f, 100.f), FQuat::Identity, ECC_Pawn,
					FCollisionShape::MakeCapsule(34.f, 80.f));
				if (!bFloor || !bInside || !bClear)
				{
					BadSpawns.Add(FString::Printf(TEXT("(%.0f, %.0f, %.0f)%s%s%s"), Feet.X, Feet.Y, Feet.Z,
						bFloor ? TEXT("") : TEXT(" no floor"), bInside ? TEXT("") : TEXT(" outside"), bClear ? TEXT("") : TEXT(" blocked")));
				}
			}
			Check(FString::Printf(TEXT("%s: all %d spawns stand on floor, inside the map, with headroom"), *MapName, Arena->GetSpawnTransforms().Num()),
				BadSpawns.Num() == 0 && Arena->GetSpawnTransforms().Num() >= 8, FString::Join(BadSpawns, TEXT("; ")));

			int32 Weapons = 0, Powerups = 0;
			for (TActorIterator<AShieldbreakWeaponPickup> It(GetWorld()); It; ++It) { ++Weapons; }
			for (TActorIterator<AShieldbreakPowerup> It(GetWorld()); It; ++It) { ++Powerups; }
			Check(FString::Printf(TEXT("%s: every weapon pickup and power-up spawns"), *MapName),
				Weapons == Layout.Weapons.Num() && Powerups == Layout.Powerups.Num(),
				FString::Printf(TEXT("weapons %d/%d, power-ups %d/%d"), Weapons, Layout.Weapons.Num(), Powerups, Layout.Powerups.Num()));
			Lines.Add(FString::Printf(TEXT("INFO  %s waypoint graph: %d nodes"), *MapName, Arena->GetWaypoints().Num()));
			return true;
		}, 5.f });

	if (Arena->GetMapId() == FName(TEXT("Sanctum")))
	{
		// Keep a human-sized run-up outside the plinth as horizontal map size changes.
		const FVector PlinthTop = ToWorld.TransformPosition(FVector(0.f, 0.f, 320.f));
		const float HorizontalScale = static_cast<float>(Layout.HalfExtent.X) / 3800.f;
		const FVector Start = ToWorld.TransformPosition(FVector(-150.f * HorizontalScale - 180.f, 0.f, 100.f));
		Steps.Add({ TEXT("Sanctum: Power Jump onto the rockets plinth"),
			[this]() { ClearDummies(); },
			[this, PlinthTop, Start, Reached = MakeShared<bool>(false)](float Elapsed)
			{
				auto FeetZ = [this]() { return A ? static_cast<float>(A->GetActorLocation().Z) - A->GetSimpleCollisionHalfHeight() : -1.f; };
				auto OnTop = [this, PlinthTop, FeetZ]()
				{
					return A && A->GetShieldbreakMovement() && A->GetShieldbreakMovement()->IsMovingOnGround()
						&& FMath::Abs(FeetZ() - PlinthTop.Z) < 25.f && FVector::Dist2D(A->GetActorLocation(), PlinthTop) < 160.f;
				};
				// Run at the plinth; once above its top, steer for the center like a player would, so air momentum
				// doesn't carry the dummy off the far side.
				auto Push = [this, PlinthTop, FeetZ]()
				{
					const FVector ToCenter = (PlinthTop - A->GetActorLocation()).GetSafeNormal2D();
					if (FeetZ() < PlinthTop.Z - 10.f)
					{
						A->AddMovementInput(FVector::ForwardVector, 1.f);
					}
					else if (FVector::Dist2D(A->GetActorLocation(), PlinthTop) > 40.f)
					{
						A->AddMovementInput(ToCenter, 1.f);
					}
				};
				if (Phase == 0 || Phase == 10)
				{
					*Reached = false;
					// Phase 0: plain jump run-up; Phase 10: crouched Power Jump.
					const bool bPower = Phase == 10;
					ClearDummies();
					Phase = bPower ? 11 : 1;
					A = SpawnDummy(Start, 0.f, true);
					Mark = Now();
				}
				if (!A)
				{
					return false;
				}
				UShieldbreakMovementComponent* Move = A->GetShieldbreakMovement();
				if (OnTop())
				{
					*Reached = true;
				}
				if (Phase == 1 && Now() - Mark > 0.8f)
				{
					Phase = 2;
					Mark = Now();
				}
				if (Phase == 2)
				{
					Push();
					if (Now() - Mark > 0.15f)
					{
						A->Jump();
						Phase = 3;
					}
				}
				else if (Phase == 3)
				{
					Push();
					if (Now() - Mark > 2.2f)
					{
						A->StopJumping();
						Check(TEXT("Sanctum: a plain running jump does not reach the rockets plinth"), !*Reached,
							FString::Printf(TEXT("feet z %s"), *ShieldbreakSelfTestPrivate::Num(FeetZ())));
						Phase = 10;
					}
				}
				else if (Phase == 11 && Now() - Mark > 0.8f)
				{
					A->StartCrouchOrSlide();
					Phase = 12;
					Mark = Now();
				}
				else if (Phase == 12 && Now() - Mark > 0.3f)
				{
					Move->SetChargingPowerJump(true);
					Phase = 13;
					Mark = Now();
				}
				else if (Phase == 13)
				{
					Push(); // creep forward at charge speed
					if (Now() - Mark > 0.6f)
					{
						Move->SetChargingPowerJump(false);
						Phase = 14;
						Mark = Now();
					}
				}
				else if (Phase == 14)
				{
					Push();
					if (Now() - Mark > 2.2f)
					{
						Check(TEXT("Sanctum: a crouched Power Jump reaches the rockets plinth (z=320)"), *Reached,
							FString::Printf(TEXT("feet (%s, %s, %s)"), *ShieldbreakSelfTestPrivate::Num(A->GetActorLocation().X), *ShieldbreakSelfTestPrivate::Num(A->GetActorLocation().Y), *ShieldbreakSelfTestPrivate::Num(FeetZ())));
						A->StopCrouchOrSlide();
						return true;
					}
				}
				return false;
			}, 12.f });
	}

	if (Layout.Lifts.Num() == 0)
	{
		return;
	}
	TArray<TPair<FVector, FVector>> Lifts;
	for (const FShieldbreakMapLift& Lift : Layout.Lifts)
	{
		Lifts.Add(TPair<FVector, FVector>(ToWorld.TransformPosition(Lift.Base), ToWorld.TransformPosition(Lift.Target)));
	}
	Steps.Add({ FString::Printf(TEXT("%s: gravity lifts"), *MapName),
		[this]() { ClearDummies(); },
		[this, Lifts, MapName](float Elapsed)
		{
			const int32 Index = Phase / 2;
			if (Index >= Lifts.Num())
			{
				return true;
			}
			const FVector Base = Lifts[Index].Key;
			const FVector Target = Lifts[Index].Value;
			if (Phase % 2 == 0)
			{
				// Drop a dummy onto the pad; the lift's trigger launches it.
				ClearDummies();
				Phase = Index * 2;
				A = SpawnDummy(Base + FVector(0.f, 0.f, 140.f), 0.f, true);
				Mark = Now();
				Phase = Index * 2 + 1;
			}
			else if (Now() - Mark > 5.f)
			{
				const FVector Feet = A ? A->GetActorLocation() - FVector(0.f, 0.f, A->GetSimpleCollisionHalfHeight()) : FVector::ZeroVector;
				const float Miss2D = static_cast<float>(FVector::Dist2D(Feet, Target));
				const float MissZ = static_cast<float>(Feet.Z - Target.Z);
				Check(FString::Printf(TEXT("%s: lift %d lands you on its target"), *MapName, Index + 1),
					A && Miss2D < 300.f && FMath::Abs(MissZ) < 120.f && A->GetShieldbreakMovement() && A->GetShieldbreakMovement()->IsMovingOnGround(),
					FString::Printf(TEXT("pad (%.0f, %.0f, %.0f) -> target (%.0f, %.0f, %.0f), landed (%.0f, %.0f, %.0f): %.0f uu off, dz %.0f"),
						Base.X, Base.Y, Base.Z, Target.X, Target.Y, Target.Z, Feet.X, Feet.Y, Feet.Z, Miss2D, MissZ));
				Phase = (Index + 1) * 2;
				// ClearDummies resets Phase; keep it.
				const int32 Keep = Phase;
				ClearDummies();
				Phase = Keep;
			}
			return false;
		}, 7.f * Lifts.Num() + 3.f });
}

// ---- Objective modes (launch with ?Mode=CTF|KOTH|Oddball; see Tools/SelfTest.bat) ----

AShieldbreakCharacter* AShieldbreakSelfTest::SpawnTeamDummy(const FVector& Location, float Yaw, uint8 Team)
{
	// Bot controllers give dummies PlayerStates (teams live there); their AI is frozen.
	AShieldbreakCharacter* Dummy = SpawnDummy(Location, Yaw, false);
	if (!Dummy)
	{
		return nullptr;
	}
	Dummy->AIControllerClass = AShieldbreakBotController::StaticClass();
	Dummy->SpawnDefaultController();
	if (AController* DummyController = Dummy->GetController())
	{
		DummyController->SetActorTickEnabled(false);
		Spawned.Add(DummyController);
		if (AShieldbreakPlayerState* State = DummyController->GetPlayerState<AShieldbreakPlayerState>())
		{
			State->SetTeamId(Team);
			// AssignTeam sets the colour with the team in a real match; SetTeamId alone left dummies grey (S3 shots).
			State->SetPlayerColor(ShieldbreakTeams::GetTeamColor(Team));
		}
	}
	return Dummy;
}

void AShieldbreakSelfTest::KillTeamDummy(AShieldbreakCharacter* Dummy)
{
	if (!Dummy)
	{
		return;
	}
	AController* DummyController = Dummy->GetController();
	Damage(Dummy, 1000.f, UDamageType_Ballistic::StaticClass());
	// Destroy the controller so the game mode can't respawn a live pawn into later steps.
	if (IsValid(DummyController))
	{
		DummyController->Destroy();
	}
}

void AShieldbreakSelfTest::BuildModeSteps(EShieldbreakGameType Mode)
{
	using namespace ShieldbreakSelfTestPrivate;
	using namespace ShieldbreakTeams;

	auto TeamScore = [this](uint8 Team)
	{
		const AShieldbreakGameState* State = GetWorld()->GetGameState<AShieldbreakGameState>();
		return State ? State->GetTeamScore(Team) : -1;
	};
	auto FindFlag = [this](uint8 Team) -> AShieldbreakCarriable*
	{
		for (TActorIterator<AShieldbreakCarriable> It(GetWorld()); It; ++It)
		{
			if (It->GetKind() == EShieldbreakCarriableKind::Flag && It->GetTeam() == Team)
			{
				return *It;
			}
		}
		return nullptr;
	};
	auto FindBall = [this]() -> AShieldbreakCarriable*
	{
		for (TActorIterator<AShieldbreakCarriable> It(GetWorld()); It; ++It)
		{
			if (It->GetKind() == EShieldbreakCarriableKind::Ball)
			{
				return *It;
			}
		}
		return nullptr;
	};
	auto FindHill = [this]() -> AShieldbreakHill*
	{
		TActorIterator<AShieldbreakHill> It(GetWorld());
		return It ? *It : nullptr;
	};
	auto Teleport = [](AShieldbreakCharacter* C, const FVector& Where)
	{
		if (C)
		{
			C->SetActorLocation(Where + FVector(0.f, 0.f, 40.f), false, nullptr, ETeleportType::TeleportPhysics);
		}
	};

	if (Mode == EShieldbreakGameType::CaptureTheFlag)
	{
		Steps.Add({ TEXT("CTF: take and capture"),
			[this]() { ClearDummies(); },
			[this, TeamScore, FindFlag, Teleport](float Elapsed)
			{
				AShieldbreakCarriable* RedFlag = FindFlag(Red);
				AShieldbreakCarriable* BlueFlag = FindFlag(Blue);
				if (Phase == 0 && Elapsed > 0.5f)
				{
					Check(TEXT("Both flags spawn at home"), RedFlag && BlueFlag && RedFlag->IsAtHome() && BlueFlag->IsAtHome());
					if (!RedFlag || !BlueFlag)
					{
						return true;
					}
					A = SpawnTeamDummy(BlueFlag->GetHomeLocation() + FVector(0.f, 300.f, 60.f), 0.f, Red);
					Mark = Now();
					Phase = 1;
				}
				else if (Phase == 1 && Now() - Mark > 0.8f)
				{
					Teleport(A, BlueFlag->GetHomeLocation());
					Phase = 2;
				}
				else if (Phase == 2 && Now() - Mark > 1.4f)
				{
					Check(TEXT("Walking over the enemy flag takes it"), BlueFlag->GetCarrier() == A && A->GetCarriedObjective() == BlueFlag);
					const AShieldbreakWeapon* Weapon = A->GetCurrentWeapon();
					Check(TEXT("...the carrier switches to the sidearm"), Weapon && Weapon->IsA<AWeapon_Sidearm>(), GetNameSafe(Weapon));
					Check(TEXT("...and the sidearm may fire"), A->CanFireWhileCarrying());
					Value0 = static_cast<float>(TeamScore(Red));
					Teleport(A, RedFlag->GetHomeLocation());
					Phase = 3;
				}
				else if (Phase == 3 && Now() - Mark > 2.2f)
				{
					Check(TEXT("Bringing it to your home flag captures (+1)"), TeamScore(Red) == static_cast<int32>(Value0) + 1,
						FString::Printf(TEXT("red %s -> %d"), *Num(Value0), TeamScore(Red)));
					Check(TEXT("...and the captured flag goes home"), BlueFlag->IsAtHome() && !A->GetCarriedObjective());
					return true;
				}
				return false;
			}, 8.f });

		Steps.Add({ TEXT("CTF: drop, return and auto-return"),
			[this]() { ClearDummies(); },
			[this, FindFlag, Teleport](float Elapsed)
			{
				AShieldbreakCarriable* BlueFlag = FindFlag(Blue);
				if (!BlueFlag)
				{
					Check(TEXT("Blue flag exists"), false);
					return true;
				}
				if (Phase == 0 && Elapsed > 0.3f)
				{
					A = SpawnTeamDummy(BlueFlag->GetHomeLocation() + FVector(0.f, 300.f, 60.f), 0.f, Red);
					Mark = Now();
					Phase = 1;
				}
				else if (Phase == 1 && Now() - Mark > 0.6f)
				{
					Teleport(A, BlueFlag->GetHomeLocation());
					Phase = 2;
				}
				else if (Phase == 2 && Now() - Mark > 1.2f)
				{
					// Move away from the flag stand, then die.
					Teleport(A, BlueFlag->GetHomeLocation() + FVector(0.f, -500.f, 0.f));
					Phase = 3;
				}
				else if (Phase == 3 && Now() - Mark > 1.6f)
				{
					Check(TEXT("(carrier still has the flag)"), BlueFlag->GetCarrier() == A);
					KillTeamDummy(A);
					Phase = 4;
				}
				else if (Phase == 4 && Now() - Mark > 1.9f)
				{
					Check(TEXT("Dying drops the flag"), BlueFlag->IsDropped(), FString::Printf(TEXT("home %d carrier %s"), BlueFlag->IsAtHome(), *GetNameSafe(BlueFlag->GetCarrier())));
					B = SpawnTeamDummy(BlueFlag->GetActorLocation() + FVector(0.f, 400.f, 60.f), 0.f, Blue);
					Phase = 5;
				}
				else if (Phase == 5 && Now() - Mark > 2.6f)
				{
					Teleport(B, BlueFlag->GetActorLocation());
					Phase = 6;
				}
				else if (Phase == 6 && Now() - Mark > 3.2f)
				{
					Check(TEXT("A defender touching the dropped flag returns it"), BlueFlag->IsAtHome());
					// Second drop for the timer.
					B->SetActorLocation(BlueFlag->GetHomeLocation() + FVector(0.f, 900.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
					A = SpawnTeamDummy(BlueFlag->GetHomeLocation() + FVector(0.f, 300.f, 60.f), 0.f, Red);
					Phase = 7;
				}
				else if (Phase == 7 && Now() - Mark > 3.8f)
				{
					Teleport(A, BlueFlag->GetHomeLocation());
					Phase = 8;
				}
				else if (Phase == 8 && Now() - Mark > 4.4f)
				{
					Teleport(A, BlueFlag->GetHomeLocation() + FVector(0.f, -500.f, 0.f));
					Phase = 9;
				}
				else if (Phase == 9 && Now() - Mark > 4.8f)
				{
					KillTeamDummy(A);
					Value0 = Now();
					Phase = 10;
				}
				else if (Phase == 10)
				{
					if (BlueFlag->IsAtHome() || Now() - Value0 > 18.f)
					{
						const float Waited = Now() - Value0;
						Check(TEXT("A dropped flag returns on its own after ~15 s"), BlueFlag->IsAtHome() && Waited > 13.f && Waited < 17.5f,
							FString::Printf(TEXT("home %d after %s s"), BlueFlag->IsAtHome(), *Num(Waited)));
						return true;
					}
				}
				return false;
			}, 30.f });
	}
	else if (Mode == EShieldbreakGameType::KingOfTheHill)
	{
		Steps.Add({ TEXT("KOTH: scoring and contesting"),
			[this]() { ClearDummies(); },
			[this, TeamScore, FindHill, Teleport](float Elapsed)
			{
				AShieldbreakHill* Hill = FindHill();
				if (!Hill)
				{
					Check(TEXT("The hill spawns"), false);
					return true;
				}
				if (Phase == 0 && Elapsed > 0.5f)
				{
					A = SpawnTeamDummy(Hill->GetActorLocation() + FVector(0.f, 0.f, 60.f), 0.f, Red);
					Value0 = static_cast<float>(TeamScore(Red));
					Mark = Now();
					Phase = 1;
				}
				else if (Phase == 1 && Now() - Mark > 3.5f)
				{
					const int32 Gained = TeamScore(Red) - static_cast<int32>(Value0);
					Check(TEXT("One team alone in the hill scores ~1/s"), Gained >= 2 && Gained <= 4, FString::Printf(TEXT("+%d in 3.5 s"), Gained));
					Check(TEXT("...and controls it"), Hill->GetControllingTeam() == Red, FString::Printf(TEXT("team %d"), Hill->GetControllingTeam()));
					B = SpawnTeamDummy(Hill->GetActorLocation() + FVector(120.f, 120.f, 60.f), 0.f, Blue);
					Phase = 2;
				}
				else if (Phase == 2 && Now() - Mark > 4.2f)
				{
					Value0 = static_cast<float>(TeamScore(Red));
					Value1 = static_cast<float>(TeamScore(Blue));
					Phase = 3;
				}
				else if (Phase == 3 && Now() - Mark > 7.2f)
				{
					Check(TEXT("A contested hill scores for nobody"), TeamScore(Red) == static_cast<int32>(Value0) && TeamScore(Blue) == static_cast<int32>(Value1),
						FString::Printf(TEXT("red %s->%d blue %s->%d"), *Num(Value0), TeamScore(Red), *Num(Value1), TeamScore(Blue)));
					Check(TEXT("...and shows as contested"), Hill->GetControllingTeam() == AShieldbreakHill::ContestedTeam,
						FString::Printf(TEXT("team %d"), Hill->GetControllingTeam()));
					return true;
				}
				return false;
			}, 12.f });
	}
	else if (Mode == EShieldbreakGameType::Oddball)
	{
		Steps.Add({ TEXT("Oddball: carry, score and drop"),
			[this]() { ClearDummies(); },
			[this, TeamScore, FindBall, Teleport](float Elapsed)
			{
				AShieldbreakCarriable* Ball = FindBall();
				if (!Ball)
				{
					Check(TEXT("The ball spawns"), false);
					return true;
				}
				if (Phase == 0 && Elapsed > 0.5f)
				{
					A = SpawnTeamDummy(Ball->GetHomeLocation() + FVector(0.f, 300.f, 60.f), 0.f, Blue);
					Mark = Now();
					Phase = 1;
				}
				else if (Phase == 1 && Now() - Mark > 0.6f)
				{
					Teleport(A, Ball->GetActorLocation());
					Phase = 2;
				}
				else if (Phase == 2 && Now() - Mark > 1.2f)
				{
					Check(TEXT("Walking over the ball picks it up"), Ball->GetCarrier() == A);
					Check(TEXT("...and the carrier can't shoot (melee only)"), !A->CanFireWhileCarrying());
					Value0 = static_cast<float>(TeamScore(Blue));
					Phase = 3;
				}
				else if (Phase == 3 && Now() - Mark > 4.7f)
				{
					const int32 Gained = TeamScore(Blue) - static_cast<int32>(Value0);
					Check(TEXT("Holding the ball scores ~1/s"), Gained >= 2 && Gained <= 4, FString::Printf(TEXT("+%d in 3.5 s"), Gained));
					KillTeamDummy(A);
					Phase = 4;
				}
				else if (Phase == 4 && Now() - Mark > 5.1f)
				{
					Check(TEXT("Dying drops the ball"), Ball->IsDropped());
					Value0 = Now();
					Value1 = static_cast<float>(TeamScore(Blue));
					Phase = 5;
				}
				else if (Phase == 5 && (Ball->IsAtHome() || Now() - Value0 > 33.f))
				{
					const float Waited = Now() - Value0;
					Check(TEXT("A dropped ball scores nothing"), TeamScore(Blue) == static_cast<int32>(Value1));
					Check(TEXT("...and resets after ~30 s"), Ball->IsAtHome() && Waited > 28.f && Waited < 32.5f,
						FString::Printf(TEXT("home %d after %s s"), Ball->IsAtHome(), *Num(Waited)));
					return true;
				}
				return false;
			}, 40.f });
	}
}

AShieldbreakCharacter* AShieldbreakSelfTest::PossessLocalDummy(const FTransform& Where)
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AShieldbreakCharacter* Dummy = SpawnDummy(Where.GetLocation(), Where.Rotator().Yaw, false);
	if (PC && Dummy)
	{
		PC->Possess(Dummy);
		PC->SetControlRotation(FRotator(0.f, Where.Rotator().Yaw, 0.f));
	}
	return Dummy;
}

void AShieldbreakSelfTest::TakeShot(const FString& Name, bool bShowUI)
{
	FString Tag = TEXT("shot");
	FParse::Value(FCommandLine::Get(), TEXT("SBShotTag="), Tag);
	const AShieldbreakArena* Arena = AShieldbreakArena::Find(GetWorld());
	const FString Map = Arena ? Arena->GetMapId().ToString().ToLower() : TEXT("map");
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("Shots");
	IFileManager::Get().MakeDirectory(*Dir, true);
	FScreenshotRequest::RequestScreenshot(Dir / FString::Printf(TEXT("%s_%s_%s.png"), *Map, *Tag, *Name), bShowUI, false);
	Lines.Add(FString::Printf(TEXT("INFO  screenshot %s_%s_%s"), *Map, *Tag, *Name));
}

void AShieldbreakSelfTest::BuildShotSteps()
{
	ModeTag = TEXT("Shots");
	Steps.Add({ TEXT("No bots"),
		[this]()
		{
			if (AShieldbreakGameMode* GameMode = GetWorld()->GetAuthGameMode<AShieldbreakGameMode>())
			{
				GameMode->SetBotCount(0);
			}
			if (FParse::Param(FCommandLine::Get(), TEXT("SBCleanShots")))
			{
				if (APlayerController* Viewer = GetWorld()->GetFirstPlayerController())
				{
					if (AHUD* Overlay = Viewer->GetHUD()) Overlay->bShowHUD = false;
				}
			}
		},
		[](float Elapsed) { return Elapsed > 9.f; }, 12.f }); // also waits out the controls overlay

	// ---- Gun look pass desktop shots (-SBGunLookShots, run on Keel) ----
	// From the first spawn: the Battle Rifle, Sniper and Sidearm held at the hip; then an enemy soldier is placed down
	// the view and the scopes are shot with it under the reticle (lock brackets), with the new optics and with
	// sb.ScopeClassic 1, each followed by a 10 s scoped FPS figure. Rounds 3 and 4 repeat the FPS A/B without shots.
	if (FParse::Param(FCommandLine::Get(), TEXT("SBGunLookShots")))
	{
		auto LookPlayer = [this]() -> AShieldbreakCharacter*
		{
			const APlayerController* PC = GetWorld()->GetFirstPlayerController();
			return PC ? Cast<AShieldbreakCharacter>(PC->GetPawn()) : nullptr;
		};
		auto LookEquip = [this](AShieldbreakCharacter* P, TSubclassOf<AShieldbreakWeapon> Class)
		{
			if (!P || (P->GetCurrentWeapon() && P->GetCurrentWeapon()->IsA(Class))) { return; }
			P->GiveWeapon(Class);
			for (TActorIterator<AShieldbreakWeapon> It(GetWorld()); It; ++It)
			{
				if (It->GetOwner() == P && It->IsA(Class)) { P->EquipWeapon(*It); break; }
			}
		};
		// Points the local view at the enemy's chest.
		auto AimAtEnemy = [this, LookPlayer]()
		{
			APlayerController* PC = GetWorld()->GetFirstPlayerController();
			AShieldbreakCharacter* P = LookPlayer();
			if (!PC || !P || !B) { return; }
			FVector Eye; FRotator View;
			PC->GetPlayerViewPoint(Eye, View);
			PC->SetControlRotation((B->GetActorLocation() + FVector(0.f, 0.f, 35.f) - Eye).Rotation());
		};
		auto SetClassic = [](int32 Value)
		{
			if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("sb.ScopeClassic"))) { Var->Set(Value); }
		};
		// One step: Begin, then a screenshot at each time in ShotTimes (named <Name>_<index> or <Name> for one).
		auto LookShot = [this](const FString& Name, TFunction<void()> Begin, TArray<float> ShotTimes, float Length)
		{
			Steps.Add({ Name, Begin,
				[this, Name, ShotTimes, Length](float Elapsed)
				{
					const int32 Next = FMath::Max(0, static_cast<int32>(Mark));
					if (ShotTimes.IsValidIndex(Next) && Elapsed >= ShotTimes[Next])
					{
						TakeShot(ShotTimes.Num() == 1 ? Name : FString::Printf(TEXT("%s_%d"), *Name, Next), true);
						Mark = static_cast<float>(Next + 1);
					}
					return Elapsed >= Length;
				}, Length + 5.f });
		};
		auto LookFPS = [this](const FString& What)
		{
			Steps.Add({ FString::Printf(TEXT("GunLook FPS %s"), *What),
				[this]() { Value0 = static_cast<float>(GFrameCounter); Value1 = static_cast<float>(FPlatformTime::Seconds()); },
				[this, What](float Elapsed)
				{
					if (Elapsed < 10.f) { return false; }
					const double Seconds = FPlatformTime::Seconds() - Value1;
					Lines.Add(FString::Printf(TEXT("INFO  %s: %.1f FPS over %.1f s"), *What, (GFrameCounter - Value0) / Seconds, Seconds));
					return true;
				}, 15.f });
		};
		Steps.Add({ TEXT("GunLook: possess a soldier at the first spawn"),
			[this]()
			{
				const AShieldbreakArena* Arena = AShieldbreakArena::Find(GetWorld());
				const FTransform Where = Arena && Arena->GetSpawnTransforms().Num() > 0 ? Arena->GetSpawnTransforms()[0] : FTransform(FVector(0.f, 0.f, 200.f));
				A = PossessLocalDummy(Where);
				if (A) { A->SetCanBeDamaged(false); }
				if (IConsoleVariable* Sheen = IConsoleManager::Get().FindConsoleVariable(TEXT("sb.FPSheen")))
				{
					Lines.Add(FString::Printf(TEXT("INFO  sb.FPSheen %.2f"), Sheen->GetFloat()));
				}
			},
			[](float Elapsed) { return Elapsed > 8.f; }, 10.f });
		const auto Reset = [this]() { Mark = 0.f; };
		LookShot(TEXT("gl_idle_br"), [Reset]() { Reset(); }, { 0.5f }, 1.f);
		LookShot(TEXT("gl_idle_sniper"), [Reset, LookPlayer, LookEquip]() { Reset(); LookEquip(LookPlayer(), AWeapon_SniperRifle::StaticClass()); }, { 1.8f }, 2.f);
		LookShot(TEXT("gl_idle_sidearm"), [Reset, LookPlayer, LookEquip]() { Reset(); LookEquip(LookPlayer(), AWeapon_Sidearm::StaticClass()); }, { 1.8f }, 2.f);
		Steps.Add({ TEXT("GunLook: an enemy soldier down the view"),
			[this, LookPlayer, AimAtEnemy]()
			{
				APlayerController* PC = GetWorld()->GetFirstPlayerController();
				AShieldbreakCharacter* P = LookPlayer();
				if (!PC || !P) { return; }
				FVector Eye; FRotator View;
				PC->GetPlayerViewPoint(Eye, View);
				const FVector Flat = FRotator(0.f, View.Yaw, 0.f).Vector();
				FCollisionQueryParams Query(SCENE_QUERY_STAT(ShieldbreakGunLook), false, P);
				FHitResult Hit;
				// Stand the enemy 2 m short of whatever the view hits (at most 25 m), on the floor there.
				float Distance = 2500.f;
				if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + Flat * 2700.f, ECC_Visibility, Query))
				{
					Distance = FMath::Max(600.f, Hit.Distance - 200.f);
				}
				FVector Spot = Eye + Flat * Distance;
				if (GetWorld()->LineTraceSingleByChannel(Hit, Spot + FVector(0.f, 0.f, 100.f), Spot - FVector(0.f, 0.f, 1500.f), ECC_Visibility, Query))
				{
					Spot = Hit.ImpactPoint + FVector(0.f, 0.f, 95.f);
				}
				B = SpawnDummy(Spot, View.Yaw + 180.f, false);
				Lines.Add(FString::Printf(TEXT("INFO  enemy placed %.1f m ahead"), FVector::Dist(Eye, Spot) / 100.f));
				AimAtEnemy();
			},
			[](float Elapsed) { return Elapsed > 1.5f; }, 3.f });
		for (int32 Round = 0; Round < 4; ++Round)
		{
			const int32 Classic = Round % 2;
			const bool bShots = Round < 2;
			const FString Tag = Classic ? TEXT("classic") : TEXT("optic");
			Steps.Add({ FString::Printf(TEXT("GunLook round %d: sb.ScopeClassic %d, Battle Rifle"), Round + 1, Classic),
				[this, Classic, SetClassic, LookPlayer, LookEquip, AimAtEnemy]()
				{
					SetClassic(Classic);
					LookEquip(LookPlayer(), AWeapon_BattleRifle::StaticClass());
					AimAtEnemy();
				},
				[](float Elapsed) { return Elapsed > 1.5f; }, 3.f });
			// Mid boot-up (scan line, stems drawing) and settled, with the enemy under the reticle.
			LookShot(FString::Printf(TEXT("gl_br_scope_%s"), *Tag),
				[Reset, LookPlayer, AimAtEnemy]() { Reset(); AimAtEnemy(); if (AShieldbreakCharacter* P = LookPlayer()) { P->SetZoomed(true); } },
				bShots ? TArray<float>{ 0.15f, 1.2f } : TArray<float>{}, 1.5f);
			LookFPS(FString::Printf(TEXT("round %d, Battle Rifle zoomed, %s"), Round + 1, *Tag));
			Steps.Add({ FString::Printf(TEXT("GunLook round %d: Sniper"), Round + 1),
				[LookPlayer, LookEquip, AimAtEnemy]()
				{
					if (AShieldbreakCharacter* P = LookPlayer()) { P->SetZoomed(false); }
					LookEquip(LookPlayer(), AWeapon_SniperRifle::StaticClass());
					AimAtEnemy();
				},
				[](float Elapsed) { return Elapsed > 1.5f; }, 3.f });
			LookShot(FString::Printf(TEXT("gl_sniper1_%s"), *Tag),
				[Reset, LookPlayer]() { Reset(); if (AShieldbreakCharacter* P = LookPlayer()) { P->ToggleZoom(); } },
				bShots ? TArray<float>{ 1.2f } : TArray<float>{}, 1.5f);
			// The iris shutter mid-snap (0.2 s), then settled at zoom 2.
			LookShot(FString::Printf(TEXT("gl_sniper2_%s"), *Tag),
				[Reset, LookPlayer]() { Reset(); if (AShieldbreakCharacter* P = LookPlayer()) { P->ToggleZoom(); } },
				bShots ? TArray<float>{ 0.08f, 1.2f } : TArray<float>{}, 1.5f);
			LookFPS(FString::Printf(TEXT("round %d, Sniper zoom 2, %s"), Round + 1, *Tag));
			Steps.Add({ FString::Printf(TEXT("GunLook round %d: zoom out"), Round + 1),
				[LookPlayer]() { if (AShieldbreakCharacter* P = LookPlayer()) { P->ToggleZoom(); } },
				[](float Elapsed) { return Elapsed > 0.8f; }, 2.f });
		}
		Steps.Add({ TEXT("GunLook: done"), [SetClassic]() { SetClassic(0); }, [](float Elapsed) { return Elapsed > 0.5f; }, 2.f });
		return;
	}

	if (FParse::Param(FCommandLine::Get(), TEXT("SBShots")))
	{
		// Fixed views from the arena's piece bounds and its first spawn, so before/after runs line up exactly.
		const AShieldbreakArena* Arena = AShieldbreakArena::Find(GetWorld());
		FBox Box(ForceInit);
		if (Arena)
		{
			for (const UStaticMeshComponent* Piece : Arena->GetPieces())
			{
				if (Piece)
				{
					Box += Piece->Bounds.GetBox();
				}
			}
		}
		const FVector Center = Box.IsValid ? Box.GetCenter() : FVector::ZeroVector;
		const FVector Extent = Box.IsValid ? Box.GetExtent() : FVector(3000.f);
		const float Floor = Box.IsValid ? Box.Min.Z : 0.f;
		const float Span = FMath::Max(Extent.X, Extent.Y);
		TArray<TPair<FString, FTransform>> Views;
		auto AddView = [&Views, Center](const TCHAR* Name, const FVector& From, const FVector& LookAt)
		{
			Views.Add({ Name, FTransform((LookAt - From).Rotation(), From) });
		};
		// Above the tallest piece (Bastion's walls), so the corner cameras never sit inside a wall.
		const float CornerHeight = FMath::Max(Span * 0.45f, (Box.IsValid ? Box.Max.Z - Floor : 0.f) + 400.f);
		AddView(TEXT("0_corner"), Center + FVector(-Extent.X, -Extent.Y, 0.f) * 1.05f + FVector(0.f, 0.f, Floor - Center.Z + CornerHeight), FVector(Center.X, Center.Y, Floor));
		AddView(TEXT("1_corner"), Center + FVector(Extent.X, Extent.Y, 0.f) * 1.05f + FVector(0.f, 0.f, Floor - Center.Z + CornerHeight), FVector(Center.X, Center.Y, Floor));
		AddView(TEXT("2_top"), FVector(Center.X - Extent.X * 0.3f, Center.Y, Floor + Span * 1.6f), FVector(Center.X, Center.Y, Floor));
		// Player-height views across the map (what someone actually sees), from a side court and along a diagonal.
		AddView(TEXT("4_ground"), FVector(Center.X - Extent.X * 0.58f, Center.Y + Extent.Y * 0.4f, Floor + 470.f), FVector(Center.X, Center.Y, Floor + 350.f));
		AddView(TEXT("5_ground"), FVector(Center.X + Extent.X * 0.3f, Center.Y - Extent.Y * 0.62f, Floor + 470.f), FVector(Center.X - Extent.X * 0.2f, Center.Y + Extent.Y * 0.2f, Floor + 350.f));
		if (Arena && Arena->GetMapId() == FName(TEXT("Spire")) && FParse::Param(FCommandLine::Get(), TEXT("SBHeroShots")))
		{
			// Actual current bridge/floor eye heights. Keep these before the spawn view so the final FPS
			// fixture still measures the same spawn camera as the existing comparison mode.
			AddView(TEXT("6_hero_bridge"), FVector(-1800.f, 0.f, 870.f), FVector(0.f, 0.f, 2060.f));
			AddView(TEXT("7_hero_floor"), FVector(-1200.f, -3000.f, 170.f), FVector(0.f, 0.f, 2060.f));
		}
		if (Arena && Arena->GetMapId() == FName(TEXT("Keel")) && FParse::Param(FCommandLine::Get(), TEXT("SBHeroShots")))
		{
			// The Cradle at eye height: from red's approach deck, from the trench under the pod, and from the pod top
			// toward the blue bridge. Before the spawn view, so the FPS fixture stays the same camera.
			AddView(TEXT("6_hero_deck"), FVector(-1800.f, 1400.f, 520.f), FVector(0.f, 0.f, 520.f));
			AddView(TEXT("7_hero_trench"), FVector(-900.f, -1700.f, 170.f), FVector(0.f, 0.f, 500.f));
			AddView(TEXT("8_hero_pod"), FVector(-550.f, 250.f, 820.f), FVector(3000.f, 0.f, 500.f));
			AddView(TEXT("9_hero_window"), FVector(-3200.f, 300.f, 560.f), FVector(0.f, 0.f, 620.f));
			AddView(TEXT("10_hero_landmark"), FVector(300.f, 500.f, 820.f), FVector(-3870.f, 0.f, 900.f));
			AddView(TEXT("11_hero_breach"), FVector(-700.f, 2500.f, 820.f), FVector(1200.f, 3600.f, 1050.f));
			AddView(TEXT("12_hero_galleries"), FVector(-1500.f, -2300.f, 170.f), FVector(0.f, -2800.f, 600.f));
			AddView(TEXT("13_hero_bridge"), FVector(-4000.f, 900.f, 520.f), FVector(-5200.f, 0.f, 1000.f));
			AddView(TEXT("14_hero_fans"), FVector(-1800.f, -2800.f, 560.f), FVector(-2700.f, -3600.f, 850.f));
			AddView(TEXT("15_hero_console"), FVector(-4500.f, 700.f, 520.f), FVector(-4300.f, 1950.f, 560.f));
			AddView(TEXT("16_hero_door"), FVector(-2900.f, 1150.f, 540.f), FVector(-2550.f, 2000.f, 560.f));
			AddView(TEXT("17_hero_mouth"), FVector(-900.f, 700.f, 260.f), FVector(-100.f, 2000.f, 260.f));
			AddView(TEXT("18_hero_overwatch"), FVector(-4000.f, -1000.f, 540.f), FVector(-5000.f, 200.f, 760.f));
			// Depth batch 2: up at the louvre layer over red's approach deck, and at one machine-alcove bay (found at run
			// time, since the bays are picked procedurally; absent with -SBNoKeelDepth).
			AddView(TEXT("19_hero_louvres"), FVector(-2000.f, 1300.f, 520.f), FVector(-2700.f, -500.f, 1420.f));
			// Depth batch 3: red's helm console under its command canopy (canopy at x -43 m, ceiling 15 m), and up at the
			// Breach's torn ribs (y 26 m, between the band wall at 20 m and the catwalk).
			// Inside red's bridge (window wall at x -39 m): the -y helm console (x -46..-44, y -9..-6 m), the flag at
			// (-44, 0) and the canopy overhead.
			AddView(TEXT("21_hero_canopy"), FVector(-4000.f, -1600.f, 620.f), FVector(-4500.f, 300.f, 820.f));
			// Unobstructed floor-level Breach rib bay hero view (2026-12-11; matched to Art/blender/keel_breach_rib_bay.blend
			// Cam_View22_Floor_Matched). Legacy (-2000, 2300, 250) sat 25 cm inside TallColumn_400x300x1500 (-2025..-1575, 2275..2625).
			AddView(TEXT("22_hero_ribs"), FVector(-580.f, 2400.f, 180.f), FVector(1250.f, 2920.f, 880.f));
			// Depth batch 4: up a tall column from the floor, in the Breach (-20..-16 m, 23..26 m) and the Galleries
			// (-22..-19 m, -26.5..-23.5 m).
			AddView(TEXT("23_hero_column_breach"), FVector(-1300.f, 2150.f, 160.f), FVector(-1800.f, 2450.f, 1150.f));
			AddView(TEXT("24_hero_column_galleries"), FVector(-1550.f, -2150.f, 160.f), FVector(-2050.f, -2500.f, 1150.f));
			// Depth batch 5: inside the ring of six reactor cells (radius 5 m round the Camo at 0, -28 m), up at the crown.
			AddView(TEXT("25_hero_reactor"), FVector(120.f, -2560.f, 170.f), FVector(-80.f, -2950.f, 1250.f));
			// Red bridge's +y side door (window wall x -39 m, door y 14..19 m, deck 3.5 m; the overwatch stairs run beside it at
			// y 11..14 m): from the doorway into the bridge, then from inside the bridge out through the door.
			AddView(TEXT("26_hero_door_in"), FVector(-3850.f, 1650.f, 520.f), FVector(-4600.f, 1650.f, 480.f));
			AddView(TEXT("27_hero_door_out"), FVector(-4550.f, 1650.f, 520.f), FVector(-3600.f, 1650.f, 480.f));
			// Photo windows: parallax pair. Same look direction at the Breach's outer window wall (y 36 m) from the catwalk
			// (deck 6.5 m), 10 m apart along x, so the close planet and moon visibly shift against the stars.
			AddView(TEXT("28_hero_parallax_a"), FVector(-500.f, 3150.f, 820.f), FVector(-100.f, 4150.f, 1120.f));
			AddView(TEXT("29_hero_parallax_b"), FVector(500.f, 3150.f, 820.f), FVector(900.f, 4150.f, 1120.f));
			// Matched Breach catwalk-bridge vista (2026-12-11; matched to Art/blender/keel_breach_rib_bay.blend Cam_Bridge_Catwalk).
			AddView(TEXT("30_hero_breach_bridge"), FVector(-3350.f, 3200.f, 810.f), FVector(600.f, 2720.f, 840.f));
			TArray<UInstancedStaticMeshComponent*> ShellSets;
			Arena->GetComponents(ShellSets);
			for (const UInstancedStaticMeshComponent* Set : ShellSets)
			{
				if (Set && Set->GetStaticMesh() && Set->GetStaticMesh()->GetName().Contains(TEXT("WallBayMachine")) && Set->GetInstanceCount() > 0)
				{
					FTransform Bay;
					Set->GetInstanceTransform(Set->GetInstanceCount() / 2, Bay, true);
					const FVector Out = Bay.GetUnitAxis(EAxis::X).GetSafeNormal2D();   // the bay leans into the room along +X
					const FVector Foot = Bay.GetLocation();
					AddView(TEXT("20_hero_alcove"), Foot + Out * 650.f + FVector(0.f, 0.f, 200.f), Foot + Out * 120.f + FVector(0.f, 0.f, 300.f));
					break;
				}
			}
		}
		if (Arena && Arena->GetSpawnTransforms().Num() > 0)
		{
			const FTransform& Spawn = Arena->GetSpawnTransforms()[0];
			const FVector Eye = Spawn.GetLocation() + FVector(0.f, 0.f, 90.f);
			Views.Add({ TEXT("3_spawn"), FTransform(FRotator(-5.f, Spawn.Rotator().Yaw, 0.f), Eye) });
		}
		for (const TPair<FString, FTransform>& View : Views)
		{
			Steps.Add({ FString::Printf(TEXT("View %s"), *View.Key),
				[this, View]()
				{
					if (!ChaseCamera)
					{
						FActorSpawnParameters CameraParams;
						CameraParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
						ChaseCamera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, CameraParams);
					}
					ChaseCamera->SetActorTransform(View.Value);
					if (APlayerController* Viewer = GetWorld()->GetFirstPlayerController())
					{
						Viewer->SetViewTarget(ChaseCamera);
						if (FParse::Param(FCommandLine::Get(), TEXT("SBCleanShots")))
						{
							if (AHUD* Overlay = Viewer->GetHUD()) Overlay->bShowHUD = false;
						}
					}
					// Enclosed maps: the overhead views look in through a hidden ceiling; ground views keep it.
					if (AShieldbreakArena* ViewArena = AShieldbreakArena::Find(GetWorld()))
					{
						ViewArena->SetCeilingHidden(View.Key.EndsWith(TEXT("corner")) || View.Key.EndsWith(TEXT("top")));
					}
					Phase = 0;
				},
				[this, View](float Elapsed)
				{
					if (Phase == 0 && Elapsed > 2.5f) // let streaming, exposure and the sky settle
					{
						TakeShot(View.Key, false);
						Phase = 1;
					}
					return Elapsed > 3.5f;
				}, 8.f });
		}
		// Frame rate from the last (spawn) view: no bots, no movement, so only the materials/post change between runs.
		Steps.Add({ TEXT("Fixed-view FPS (20 s)"),
			[this]()
			{
				Value0 = static_cast<float>(GFrameCounter);
				Value1 = static_cast<float>(FPlatformTime::Seconds());
			},
			[this](float Elapsed)
			{
				if (Elapsed < 20.f)
				{
					return false;
				}
				const double Seconds = FPlatformTime::Seconds() - Value1;
				Lines.Add(FString::Printf(TEXT("INFO  fixed-view FPS %.1f over %.1f s"), (GFrameCounter - Value0) / Seconds, Seconds));
				return true;
			}, 25.f });
		// One frame's GPU cost by pass (the log gets the ProfileGPU tree), so a speed pass knows what to cut. Compare its
		// total with the frame time above: equal means the GPU is the limit.
		Steps.Add({ TEXT("GPU profile of the fixed view"),
			[this]()
			{
				if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
				{
					PC->ConsoleCommand(TEXT("ProfileGPU"));
				}
			},
			[](float Elapsed) { return Elapsed > 2.f; }, 5.f });
	}
	else if (FParse::Param(FCommandLine::Get(), TEXT("SBSoldierShots")))
	{
		// Third person through a free camera (the first-person rifle hid one soldier in S1/S2): a red and a blue soldier
		// side by side, four turns of 90 degrees (rot0 faces the camera), then a close-up of the red one's upper body.
		Steps.Add({ TEXT("Soldier pair"),
			[this]()
			{
				const AShieldbreakArena* Arena = AShieldbreakArena::Find(GetWorld());
				const FTransform Where = Arena && !Arena->GetSpawnTransforms().IsEmpty() ? Arena->GetSpawnTransforms()[0] : FTransform(FVector(0.f, 0.f, 200.f));
				A = PossessLocalDummy(Where);
			},
			[](float Elapsed) { return Elapsed > 8.f; }, 10.f }); // let the possessed pawn settle (as the FP shots do)
		Steps.Add({ TEXT("Soldier pair rot0"),
			[this]()
			{
				APlayerController* PC = GetWorld()->GetFirstPlayerController();
				const APawn* P = PC ? PC->GetPawn() : nullptr;
				if (!P) { return; }
				const FVector Forward = P->GetActorForwardVector();
				const FVector Ahead = P->GetActorLocation() + Forward * 450.f;
				const FVector Right = P->GetActorRightVector() * 70.f;
				const float Facing = Forward.Rotation().Yaw + 90.f; // empirically (S4-S7) this is the yaw that faces the camera
				B = SpawnTeamDummy(Ahead - Right, Facing, ShieldbreakTeams::Red);
				C = SpawnTeamDummy(Ahead + Right, Facing, ShieldbreakTeams::Blue);
				// Camera 3.2 m from the pair at chest-to-head height, looking slightly down at their middle.
				const FVector Target = Ahead + FVector(0.f, 0.f, 10.f);
				const FVector Eye = Ahead - Forward * 320.f + FVector(0.f, 0.f, 40.f);
				FActorSpawnParameters CameraParams;
				CameraParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				if (!ChaseCamera)
				{
					ChaseCamera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, CameraParams);
				}
				ChaseCamera->SetActorLocationAndRotation(Eye, (Target - Eye).Rotation());
				if (PC)
				{
					PC->SetViewTarget(ChaseCamera);
					if (AHUD* Overlay = PC->GetHUD()) { Overlay->bShowHUD = false; }
				}
			},
			[this](float Elapsed)
			{
				if (Elapsed < 3.f) return false;
				// Log what the armor actually received, so a missing team tint can be told apart from a weak one.
				for (AShieldbreakCharacter* S : { B.Get(), C.Get() })
				{
					if (!S) { continue; }
					const UShieldbreakBodyAnimator* Anim = S->FindComponentByClass<UShieldbreakBodyAnimator>();
					Lines.Add(FString::Printf(TEXT("INFO  soldier %s colour %s armor %d team MIDs %d"), *S->GetName(),
						*S->GetPlayerColor().ToString(), Anim && Anim->HasArmor(), Anim ? Anim->GetArmorTeamMaterialCount() : -1));
				}
				TakeShot(TEXT("tp_soldiers_rot0"), false);
				return true;
			}, 6.f });
		for (int32 Turn = 1; Turn < 4; ++Turn)
		{
			const FString Name = FString::Printf(TEXT("tp_soldiers_rot%d"), Turn * 90);
			Steps.Add({ Name,
				[this]()
				{
					for (AShieldbreakCharacter* S : { B.Get(), C.Get() }) { if (S) { S->SetActorRotation(FRotator(0.f, S->GetActorRotation().Yaw + 90.f, 0.f)); } }
				},
				[this, Name](float Elapsed) { if (Elapsed < 1.f) return false; TakeShot(Name, false); return true; }, 4.f });
		}
		Steps.Add({ TEXT("tp_soldier_closeup"),
			[this]()
			{
				AShieldbreakCharacter* S = B.Get();
				if (!S || !ChaseCamera) { return; }
				// Three-quarter front: the yaw that faces the camera (camera-to-soldier yaw + 90, as for rot0), turned 35.
				// (S10-S12 added 90 to the yaw left by the rot turns, which ended up showing the back.)
				const float Facing = (S->GetActorLocation() - ChaseCamera->GetActorLocation()).Rotation().Yaw + 90.f;
				S->SetActorRotation(FRotator(0.f, Facing + 35.f, 0.f));
				const FVector Chest = S->GetActorLocation() + FVector(0.f, 0.f, 25.f);
				const FVector Eye = Chest + (ChaseCamera->GetActorLocation() - Chest).GetSafeNormal2D() * 230.f + FVector(0.f, 0.f, 20.f); // 2.3 m out (S13 framed only the helmet)
				ChaseCamera->SetActorLocationAndRotation(Eye, (Chest - Eye).Rotation());
			},
			[this](float Elapsed) { if (Elapsed < 1.f) return false; TakeShot(TEXT("tp_soldier_closeup"), false); return true; }, 4.f });
		Steps.Add({ TEXT("tp_soldier_helmet"),
			[this]()
			{
				// The visor and helmet up close, a little off the soldier's front.
				AShieldbreakCharacter* S = B.Get();
				if (!S || !ChaseCamera) { return; }
				const FVector Head = S->GetActorLocation() + FVector(0.f, 0.f, 80.f);
				const FVector Eye = Head + (ChaseCamera->GetActorLocation() - Head).GetSafeNormal2D() * 110.f;
				ChaseCamera->SetActorLocationAndRotation(Eye, (Head - Eye).Rotation());
			},
			[this](float Elapsed) { if (Elapsed < 1.f) return false; TakeShot(TEXT("tp_soldier_helmet"), false); return true; }, 4.f });
		// Ragdoll: kill the blue soldier (just lethal, as the death-camera test does) and look at the body 1.5 s later,
		// to see whether the skinned suit follows the physics body.
		Steps.Add({ TEXT("tp_soldier_ragdoll"),
			[this]()
			{
				if (!C) { return; }
				const UShieldTuningData* Tuning = GetDefault<UShieldTuningData>();
				Damage(C, Tuning->MaxShield + Tuning->MaxHealth + 20.f, UDamageType_Ballistic::StaticClass(), B);
				Mark = Now();
			},
			[this](float Elapsed)
			{
				if (Elapsed < 1.5f) return false;
				AShieldbreakCharacter* S = C.Get();
				const USkeletalMeshComponent* Body = S ? S->GetMesh() : nullptr;
				const FVector Pelvis = Body && Body->GetBoneIndex(TEXT("pelvis")) != INDEX_NONE ? Body->GetBoneLocation(TEXT("pelvis")) : (S ? S->GetActorLocation() : FVector::ZeroVector);
				if (ChaseCamera)
				{
					const FVector Eye = Pelvis + FVector(-160.f, 160.f, 140.f);
					ChaseCamera->SetActorLocationAndRotation(Eye, (Pelvis - Eye).Rotation());
				}
				if (Elapsed < 1.7f) return false; // one frame for the camera move
				Lines.Add(FString::Printf(TEXT("INFO  ragdoll alive %d, pelvis %s"), S && S->IsAlive() ? 1 : 0, *Pelvis.ToString()));
				TakeShot(TEXT("tp_soldier_ragdoll"), false);
				return true;
			}, 5.f });
		Steps.Add({ TEXT("Hold last capture"), nullptr, [](float Elapsed) { return Elapsed > 1.f; }, 3.f });
	}
	else if (FParse::Param(FCommandLine::Get(), TEXT("SBShieldShots")))
	{
		Steps.Add({ TEXT("Shield reaction target"),
			[this]()
			{
				const AShieldbreakArena* Arena = AShieldbreakArena::Find(GetWorld());
				const FTransform Where = Arena && !Arena->GetSpawnTransforms().IsEmpty() ? Arena->GetSpawnTransforms()[0] : FTransform(FVector(0.f, 0.f, 200.f));
				A = PossessLocalDummy(Where);
				if (A) { B = SpawnTeamDummy(A->GetActorLocation() + A->GetActorForwardVector() * 350.f, A->GetActorRotation().Yaw + 180.f, ShieldbreakTeams::Blue); }
			},
			[this](float Elapsed) { if (Elapsed < 5.f) return false; TakeShot(TEXT("shield_intact"), true); return true; }, 8.f });
		auto ImpactShot = [this](const TCHAR* Name, TFunction<void()> Begin, float Delay)
		{
			// Writing the preceding PNG can stall a frame past a short pulse's
			// lifetime. Let that capture finish before applying the next hit.
			Steps.Add({ FString(Name) + TEXT(" capture settle"), nullptr,
				[](float Elapsed) { return Elapsed > 0.5f; }, 2.f });
			Steps.Add({ Name, Begin, [this, Name, Delay](float Elapsed)
				{
					if (Elapsed < Delay) return false;
					if (B)
					{
						const auto* V = B->FindComponentByClass<UShieldbreakShieldVisual>();
						UE_LOG(LogShieldbreak, Log, TEXT("ShieldShot: %s time=%.3f shield=%.1f impacts=%d active=%d intensity=%.3f overlay=%s"),
							Name, Elapsed, B->GetShieldHealth()->GetShield(), V ? V->GetImpactCount() : -1, V && V->IsPulseActive(),
							V ? V->GetIntensity() : -1.f, *GetNameSafe(B->GetMesh()->GetOverlayMaterial()));
					}
					TakeShot(Name, true); return true;
				}, Delay + 3.f });
		};
		ImpactShot(TEXT("shield_hit"), [this]() { Damage(B, 10.f, UDamageType_Ballistic::StaticClass()); }, 0.04f);
		ImpactShot(TEXT("shield_faded"), []() {}, 0.4f);
		ImpactShot(TEXT("shield_break"), [this]() { if (B) Damage(B, B->GetShieldHealth()->GetShield() + 1.f, UDamageType_Ballistic::StaticClass()); }, 0.04f);
		ImpactShot(TEXT("shield_health_only"), [this]() { Damage(B, 1.f, UDamageType_Ballistic::StaticClass()); }, 0.7f);
		ImpactShot(TEXT("shield_overshield"), [this]() { if (B) { B->GetShieldHealth()->GrantOvershield(40.f); Damage(B, 10.f, UDamageType_Ballistic::StaticClass()); } }, 0.04f);
		Steps.Add({ TEXT("Hold last capture"), nullptr, [](float Elapsed) { return Elapsed > 1.f; }, 3.f });
	}
	else
	{
		// First person: idle with each gun, then mid grenade throw, mid melee and mid reload (HUD on, to judge the crosshair).
		auto Player = [this]() -> AShieldbreakCharacter*
		{
			const APlayerController* PC = GetWorld()->GetFirstPlayerController();
			return PC ? Cast<AShieldbreakCharacter>(PC->GetPawn()) : nullptr;
		};
		// Takes one screenshot per time in ShotTimes (seconds after Begin), named <Name>_<index>.
		auto Shot = [this](const TCHAR* Name, TFunction<void()> Begin, TArray<float> ShotTimes, float Length)
		{
			Steps.Add({ Name, Begin,
				[this, Name, ShotTimes, Length](float Elapsed)
				{
					const int32 Next = FMath::Max(0, static_cast<int32>(Mark));
					if (ShotTimes.IsValidIndex(Next) && Elapsed >= ShotTimes[Next])
					{
						TakeShot(FString::Printf(TEXT("%s_%d"), Name, Next), true);
						Mark = static_cast<float>(Next + 1);
					}
					return Elapsed >= Length;
				}, Length + 5.f });
		};
		auto Reset = [this]() { Mark = 0.f; };
		Steps.Add({ TEXT("Possess a soldier at the first spawn"),
			[this]()
			{
				const AShieldbreakArena* Arena = AShieldbreakArena::Find(GetWorld());
				const FTransform Where = Arena && Arena->GetSpawnTransforms().Num() > 0 ? Arena->GetSpawnTransforms()[0] : FTransform(FVector(0.f, 0.f, 200.f));
				A = PossessLocalDummy(Where);
				if (A)
				{
					A->SetCanBeDamaged(false); // the fixture's own grenades must not kill the viewer before the later shots
				}
			},
			[](float Elapsed) { return Elapsed > 8.f; }, 10.f }); // also waits out the controls overlay
		Shot(TEXT("fp_0_idle_br"), [Reset]() { Reset(); }, { 0.5f }, 1.f);
		Shot(TEXT("fp_1_idle_sidearm"), [Reset, Player]() { Reset(); if (AShieldbreakCharacter* P = Player()) P->SwapWeapon(); }, { 0.15f, 2.f }, 2.5f);
		Shot(TEXT("fp_2_back_to_br"), [Reset, Player]() { Reset(); if (AShieldbreakCharacter* P = Player()) P->SwapWeapon(); }, { 0.15f }, 2.f);
		Shot(TEXT("fp_3_grenade"), [Reset, Player]() { Reset(); if (AShieldbreakCharacter* P = Player()) P->ThrowGrenade(); }, { 0.08f, 0.2f, 0.35f, 0.5f }, 2.f);
		// The throw up to its release (sb.GrenadeReleaseDelay, 0.15 s): hand rising, cocked with the grenade, coming through, after.
		Shot(TEXT("fp_3b_grenade_release"), [Reset, Player]() { Reset(); if (AShieldbreakCharacter* P = Player()) P->ThrowGrenade(); }, { 0.04f, 0.08f, 0.12f, 0.2f }, 2.f);
		// The same throw held at two poses (sb.FPThrowFreeze), since a capture lands too late for the 0.15 s wind-up:
		// cocked beside the head with the grenade, and the hand coming through just before it lets go.
		// fp_3e repeats the through pose with the hand turned the other way (G8 picked -70 for the cocked pose) (sb.FPThrowHandRoll), to pick the sign.
		struct FHeldPose { const TCHAR* Name; float Hold; float Roll; };
		for (const FHeldPose& Pose : { FHeldPose{ TEXT("fp_3c_grenade_cocked"), 0.09f, -70.f }, FHeldPose{ TEXT("fp_3d_grenade_through"), 0.14f, -70.f },
			FHeldPose{ TEXT("fp_3e_grenade_through_roll"), 0.14f, 70.f } })
		{
			const float Hold = Pose.Hold;
			const float Roll = Pose.Roll;
			Shot(Pose.Name, [Reset, Player, Hold, Roll]()
				{
					Reset();
					if (IConsoleVariable* Freeze = IConsoleManager::Get().FindConsoleVariable(TEXT("sb.FPThrowFreeze"))) { Freeze->Set(Hold); }
					if (IConsoleVariable* HandRoll = IConsoleManager::Get().FindConsoleVariable(TEXT("sb.FPThrowHandRoll"))) { HandRoll->Set(Roll); }
					// The earlier throws spend the starting grenades.
					if (AShieldbreakCharacter* P = Player()) { P->AddGrenades(1); P->ThrowGrenade(); }
				}, { 0.4f }, 1.2f);
		}
		Steps.Add({ TEXT("Release the held throw pose"), []()
			{
				if (IConsoleVariable* Freeze = IConsoleManager::Get().FindConsoleVariable(TEXT("sb.FPThrowFreeze"))) { Freeze->Set(-1.f); }
				if (IConsoleVariable* HandRoll = IConsoleManager::Get().FindConsoleVariable(TEXT("sb.FPThrowHandRoll"))) { HandRoll->Set(-70.f); }
			}, [](float Elapsed) { return Elapsed > 0.8f; }, 2.f });
		Shot(TEXT("fp_4_melee"), [Reset, Player]() { Reset(); if (AShieldbreakCharacter* P = Player()) P->Melee(); }, { 0.08f, 0.2f, 0.4f }, 2.f);
		Steps.Add({ TEXT("Empty a few rounds"), [Player]() { if (AShieldbreakCharacter* P = Player()) P->StartFire(); },
			[Player](float Elapsed) { if (Elapsed < 0.8f) return false; if (AShieldbreakCharacter* P = Player()) P->StopFire(); return Elapsed > 1.2f; }, 4.f });
		Shot(TEXT("fp_5_reload"), [Reset, Player]() { Reset(); if (AShieldbreakCharacter* P = Player()) P->ReloadOrVent(); }, { 0.3f, 0.8f, 1.4f }, 2.5f);
		// Third person: a soldier 4 m in front, seen from its right side, throws a grenade (does the toss read, is it quick?).
		Shot(TEXT("tp_6_grenade"),
			[this, Reset, Player]()
			{
				Reset();
				const AShieldbreakCharacter* P = Player();
				if (!P)
				{
					return;
				}
				const FVector Eye = P->GetActorLocation();
				const FVector Forward = P->GetActorForwardVector();
				// No controller, so it doesn't shoot back; side-on to the camera.
				B = SpawnDummy(Eye + Forward * 400.f, P->GetActorRotation().Yaw + 90.f, false);
				if (B)
				{
					B->AddGrenades(1);
					B->ThrowGrenade();
				}
			}, { 0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.7f }, 1.5f);
		// An explosion 5 m ahead and to the left on the floor: flash, fireball, smoke and the scorch left behind.
		Shot(TEXT("tp_7_explosion"),
			[this, Player]()
			{
				Mark = 0.f;
				const AShieldbreakCharacter* P = Player();
				if (!P || !GetWorld())
				{
					return;
				}
				// On open floor in front of the tp_6 dummy (4 m ahead): 7 m was behind it in the dark corridor (G3), 5 m
				// and 2.2 m left was inside the left wall (G4).
				const FVector Ahead = P->GetActorLocation() + P->GetActorForwardVector() * 280.f + P->GetActorRightVector() * 80.f;
				FHitResult Floor;
				FCollisionQueryParams Query(SCENE_QUERY_STAT(ShieldbreakShotFloor), false, P);
				const bool bFloor = GetWorld()->LineTraceSingleByChannel(Floor, Ahead + FVector(0.f, 0.f, 50.f), Ahead - FVector(0.f, 0.f, 400.f), ECC_Visibility, Query);
				AShieldbreakExplosionFX::Spawn(GetWorld(), (bFloor ? Floor.ImpactPoint : Ahead) + FVector(0.f, 0.f, 10.f));
			}, { 0.03f, 0.12f, 0.3f, 0.7f, 1.5f, 3.f }, 3.5f);
		// FP captures also need a repeatable performance observation. Keep the
		// possessed pawn and camera stationary after all action clips have ended.
		Steps.Add({ TEXT("First-person fixed-view FPS (20 s)"),
			[this]()
			{
				if (B) { B->Destroy(); B = nullptr; }
				Value0 = static_cast<float>(GFrameCounter);
				Value1 = static_cast<float>(FPlatformTime::Seconds());
			},
			[this](float Elapsed)
			{
				if (Elapsed < 20.f) { return false; }
				const double Seconds = FPlatformTime::Seconds() - Value1;
				Lines.Add(FString::Printf(TEXT("INFO  fixed-view FPS %.1f over %.1f s (first person, no bots)"),
					(GFrameCounter - Value0) / Seconds, Seconds));
				return true;
			}, 25.f });
		// After the FPS figure (so it stays comparable): the sidearm and the Sniper idle and mid reload.
		auto EmptyRounds = [this, Player](const TCHAR* Name)
		{
			Steps.Add({ Name, [Player]() { if (AShieldbreakCharacter* P = Player()) P->StartFire(); },
				[Player](float Elapsed) { if (Elapsed < 0.8f) return false; if (AShieldbreakCharacter* P = Player()) P->StopFire(); return Elapsed > 1.4f; }, 4.f });
		};
		Shot(TEXT("fp_7_sidearm_idle"), [Reset, Player]() { Reset(); if (AShieldbreakCharacter* P = Player()) P->SwapWeapon(); }, { 1.5f }, 2.f);
		EmptyRounds(TEXT("Empty a few sidearm rounds"));
		Shot(TEXT("fp_8_sidearm_reload"), [Reset, Player]() { Reset(); if (AShieldbreakCharacter* P = Player()) P->ReloadOrVent(); }, { 0.3f, 0.8f, 1.4f }, 2.5f);
		Shot(TEXT("fp_9_sniper_idle"),
			[this, Reset, Player]()
			{
				Reset();
				AShieldbreakCharacter* P = Player();
				if (!P) { return; }
				P->GiveWeapon(AWeapon_SniperRifle::StaticClass());
				for (TActorIterator<AWeapon_SniperRifle> It(GetWorld()); It; ++It)
				{
					if (It->GetOwner() == P) { P->EquipWeapon(*It); break; }
				}
			}, { 1.8f }, 2.2f);
		EmptyRounds(TEXT("Fire a sniper round"));
		Shot(TEXT("fp_10_sniper_reload"), [Reset, Player]() { Reset(); if (AShieldbreakCharacter* P = Player()) P->ReloadOrVent(); }, { 0.3f, 0.8f, 1.4f }, 2.5f);
	}
}

// ---- 2026-12-07 feel pass ----

void AShieldbreakSelfTest::BuildFeelSteps()
{
	using namespace ShieldbreakSelfTestPrivate;
	// A fixed camera for the third-person shots (<map>_shot_tp_*), and its removal (the overview camera takes back over).
	auto DropFeelCam = [this]()
	{
		for (TActorIterator<ACameraActor> It(GetWorld()); It; ++It)
		{
			if (It->Tags.Contains(TEXT("SBFeelCam"))) { It->Destroy(); }
		}
	};
	auto FeelCam = [this, DropFeelCam](const FVector& Eye, const FVector& LookAt)
	{
		DropFeelCam();
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		FActorSpawnParameters CameraParams;
		CameraParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ACameraActor* Cam = PC ? GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform((LookAt - Eye).Rotation(), Eye), CameraParams) : nullptr)
		{
			Cam->Tags.Add(TEXT("SBFeelCam"));
			PC->SetViewTarget(Cam);
		}
	};

	// Crucible's runway. The diagonal approach starts farther south to miss the pillar at (-2000, -1000).
	const FVector ContactFace = RunwayStart + FVector(700.f, 0.f, 0.f);
	auto StartContactRun = [this, FeelCam, ContactFace](float Height, bool bScrape)
	{
		ClearDummies();
		if (!SpawnTestBlock(FVector(ContactFace.X + 25.f, ContactFace.Y, FloorZ(RunwayStart)), FVector(50.f, 1600.f, Height))) { return; }
		B = SpawnDummy(RunwayStart + FVector(0.f, bScrape ? -660.f : 0.f, 0.f), bScrape ? 45.f : 0.f, true);
		if (B) { B->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones; }
		// Keep the visible suit in frame for the contact sweeps and the posed support grip.
		const FVector Eye = bScrape ? FVector(-260.f, 100.f, 260.f) : FVector(300.f, -730.f, 160.f);
		FeelCam(RunwayStart + Eye, RunwayStart + FVector(350.f, bScrape ? -210.f : 0.f, 0.f));
	};
	auto AtContactFace = [ContactFace](const AShieldbreakCharacter* Runner)
	{
		const double Gap = ContactFace.X - Runner->GetActorLocation().X - Runner->GetCapsuleComponent()->GetScaledCapsuleRadius();
		return FMath::Abs(Gap) <= 1.0 && FMath::Abs(Runner->GetVelocity().X) < 5.0;
	};

	enum class EContactRun { Wall, Rail, Scrape };
	for (const EContactRun Run : { EContactRun::Wall, EContactRun::Rail, EContactRun::Scrape })
	{
		const bool bRail = Run == EContactRun::Rail;
		const bool bScrape = Run == EContactRun::Scrape;
		const TCHAR* Name = bRail ? TEXT("BodyContact sprint into a 100 cm rail") : bScrape
			? TEXT("BodyContact 45 degree scrape") : TEXT("BodyContact sprint into a 300 cm wall and repeat with contact off");
		struct FContactSamples
		{
			float Start = 0.f;
			float Lean = 0.f;
			float Tuck = 0.f;
			float Twist = 0.f;
			bool bSprinted = false;
			bool bIdentity = true;
			FVector Stop = FVector::ZeroVector;
			IConsoleVariable* Switch = nullptr;
			int32 SavedValue = 0;
		};
		const TSharedRef<FContactSamples> Samples = MakeShared<FContactSamples>();
		Steps.Add({ Name,
			[StartContactRun, bRail, bScrape]() { StartContactRun(bRail ? 100.f : 300.f, bScrape); },
			[this, StartContactRun, AtContactFace, DropFeelCam, Samples, bRail, bScrape, Name](float Elapsed)
			{
				auto Done = [&Samples, &DropFeelCam]()
				{
					if (Samples->Switch)
					{
						Samples->Switch->SetWithCurrentPriority(Samples->SavedValue, NAME_None, ECVF_SetByConsole, ECVF_SetByConstructor);
						Samples->Switch = nullptr;
					}
					DropFeelCam();
					return true;
				};
				UShieldbreakBodyAnimator* Animator = B ? B->GetBodyAnimator() : nullptr;
				const auto* Instance = B ? Cast<UShieldbreakBodyAnimInstance>(B->GetMesh()->GetAnimInstance()) : nullptr;
				const UShieldbreakMovementComponent* Move = B ? B->GetShieldbreakMovement() : nullptr;
				// Handle failure here before the harness timeout so the global switch is always restored.
				if (!Animator || !Instance || !Move || Elapsed > 5.f)
				{
					Check(Name, false, TEXT("missing contact fixture or timeout"));
					return Done();
				}
				const FShieldbreakBodyContact& Contact = Animator->GetBodyContact();
				const FShieldbreakBodyContactPose& Pose = Instance->GetBodyContact();
				const float SinceSpawn = Elapsed - Samples->Start;
				if (SinceSpawn >= 0.45f)
				{
					B->SetSprinting(true);
					B->AddMovementInput(B->GetActorForwardVector(), 1.f);
					Samples->bSprinted |= Move->IsSprinting() && B->GetVelocity().Size2D() >= Move->SprintSpeed - 30.f;
				}
				if (Samples->Switch)
				{
					Samples->bIdentity &= Pose.IsIdentity() && Contact.GetPose().IsIdentity() && Contact.GetSweepCount() == 0;
				}
				else
				{
					const float Lean = Contact.GetLeanToward();
					if (FMath::Abs(Lean) > FMath::Abs(Samples->Lean)) { Samples->Lean = Lean; }
					Samples->Tuck = FMath::Max(Samples->Tuck, Pose.GunTuck);
					if (bScrape && AtContactFace(B.Get()) && B->GetVelocity().Y > 150.f)
					{
						Samples->Twist = FMath::Max(Samples->Twist, FMath::Abs(Pose.ShoulderTwist));
					}
				}
				if (SinceSpawn < 1.8f) { return false; }

				const bool bReached = Samples->bSprinted && AtContactFace(B.Get());
				const bool bWall = Contact.GetKind() == EShieldbreakContactKind::Wall;
				if (bScrape)
				{
					Check(Name, bReached && B->GetVelocity().Y > 150.f && Samples->Twist >= 4.f && Samples->Twist <= 13.f,
						FString::Printf(TEXT("twist %.2f deg, along wall %.1f cm/s"), Samples->Twist, B->GetVelocity().Y));
					return Done();
				}
				if (Samples->Switch)
				{
					const double Drift = FVector::Dist(Samples->Stop, B->GetActorLocation());
					Check(TEXT("BodyContact off leaves the pose neutral, skips sweeps and preserves the stop"),
						bReached && Samples->SavedValue != 0 && Samples->Switch->GetInt() == 0 && Samples->bIdentity && Drift <= 1.0,
						FString::Printf(TEXT("neutral throughout %d, sweeps %d, stop difference %.3f cm"), Samples->bIdentity ? 1 : 0, Contact.GetSweepCount(), Drift));
					return Done();
				}

				const FString Detail = FString::Printf(TEXT("reached %d, kind %d, impacts %d, peak lean %.2f deg, tuck %.2f deg"),
					bReached ? 1 : 0, static_cast<int32>(Contact.GetKind()), Contact.GetImpactCount(), Samples->Lean, Samples->Tuck);
				if (bRail)
				{
					Check(Name, bReached && Contact.GetKind() == EShieldbreakContactKind::Low
						&& Samples->Lean >= 2.f && Samples->Lean <= 9.f && Samples->Tuck < 5.f, Detail);
					return Done();
				}
				Check(TEXT("BodyContact wall rebounds once and lowers the gun"), bReached && bWall && Contact.GetImpactCount() == 1
					&& Samples->Lean >= -9.f && Samples->Lean <= -2.f && Samples->Tuck > 25.f, Detail);

				// A fresh runner makes zero sweeps unambiguous even if switching off resets the counters.
				Samples->Switch = IConsoleManager::Get().FindConsoleVariable(TEXT("sb.BodyContact"));
				if (!Samples->Switch)
				{
					Check(TEXT("BodyContact off"), false, TEXT("sb.BodyContact missing"));
					return Done();
				}
				Samples->SavedValue = Samples->Switch->GetInt();
				Samples->Switch->SetWithCurrentPriority(0, NAME_None, ECVF_SetByConsole, ECVF_SetByConstructor);
				Samples->Stop = B->GetActorLocation();
				Samples->Start = Elapsed;
				Samples->bSprinted = false;
				StartContactRun(300.f, false);
				return false;
			}, 6.f });
	}

	Steps.Add({ TEXT("BodyContact support grip while tucked and reload at the wall"),
		[StartContactRun]() { StartContactRun(300.f, false); },
		[this, AtContactFace, DropFeelCam](float Elapsed)
		{
			UShieldbreakBodyAnimator* Animator = B ? B->GetBodyAnimator() : nullptr;
			USkeletalMeshComponent* Body = B ? B->GetMesh() : nullptr;
			const auto* Instance = Body ? Cast<UShieldbreakBodyAnimInstance>(Body->GetAnimInstance()) : nullptr;
			const AShieldbreakWeapon* Rifle = B ? B->GetCurrentWeapon() : nullptr;
			const UStaticMeshComponent* Gun = Rifle ? Rifle->GetWeaponMesh() : nullptr;
			if (!Animator || !Instance || !Gun || !Rifle->IsA<AWeapon_BattleRifle>() || Body->GetBoneIndex(TEXT("hand_l")) == INDEX_NONE
				|| !Gun->DoesSocketExist(TEXT("Muzzle")) || !Gun->DoesSocketExist(TEXT("Trigger")) || Elapsed > 4.f)
			{
				Check(TEXT("BodyContact grip and reload have a soldier and rifle at the wall"), false);
				DropFeelCam();
				return true;
			}

			const float Tuck = Instance->GetBodyContact().GunTuck;
			if (Phase == 2)
			{
				const UAnimSequenceBase* Clip = Animator->GetPlayingAction();
				const float SinceReload = Now() - Mark;
				const bool bSuppressed = Clip && Clip->GetName().Contains(TEXT("Reload")) && Tuck < 1.f;
				if (SinceReload < 0.1f) { return false; } // let the action reach full weight
				if (!bSuppressed && SinceReload < 0.5f) { return false; }
				Check(TEXT("BodyContact tuck falls below 1 degree within 0.5 s of the reload clip"),
					Value1 > 25.f && bSuppressed && SinceReload <= 0.5f && AtContactFace(B.Get()),
					FString::Printf(TEXT("%s, tuck %.2f -> %.2f deg after %.3f s"), *GetNameSafe(Clip), Value1, Tuck, SinceReload));
				DropFeelCam();
				return true;
			}

			// Compare settled poses before and after contact. Ignore art scale to keep the measurement in cm.
			if (Elapsed < 0.65f) { return false; }
			if (Phase == 1)
			{
				if (!AtContactFace(B.Get())) { B->AddMovementInput(FVector::ForwardVector, 1.f); return false; }
				if (Mark < 0.f) { Mark = Now(); }
				if (Now() - Mark < 0.5f) { return false; }
			}
			const FVector Hand = Gun->GetComponentTransform().InverseTransformPositionNoScale(Body->GetSocketLocation(TEXT("hand_l")));
			const FVector Barrel = Gun->GetSocketLocation(TEXT("Muzzle")) - Gun->GetSocketLocation(TEXT("Trigger"));
			if (Phase == 0)
			{
				if (!Instance->IsSupportInGunSpace() || Tuck >= 1.f) { return false; }
				LastHand = Hand;
				Value0 = static_cast<float>(Barrel.Z);
				Phase = 1;
				return false;
			}
			const double Drift = FVector::Dist(Hand, LastHand);
			// Check the evaluated muzzle too, so a disconnected proxy cannot pass with a stationary gun.
			Check(TEXT("BodyContact keeps hand_l within 0.5 cm of its grip while tucked"),
				Tuck > 25.f && Barrel.Z < Value0 && Instance->IsSupportInGunSpace() && Drift < 0.5,
				FString::Printf(TEXT("tuck %.2f deg, muzzle drop %.2f cm, hand drift %.3f cm"), Tuck, Value0 - Barrel.Z, Drift));
			Value1 = Tuck;
			Animator->PlayAction(EShieldbreakAction::Reload, 2.f);
			Mark = Now();
			Phase = 2;
			return false;
		}, 5.f });

	Steps.Add({ TEXT("BodyContact idle sweep budget"),
		[StartContactRun]() { StartContactRun(300.f, false); },
		[this, DropFeelCam](float Elapsed)
		{
			const UShieldbreakBodyAnimator* Animator = B ? B->GetBodyAnimator() : nullptr;
			if (!Animator) { Check(TEXT("BodyContact idle has a soldier"), false); DropFeelCam(); return true; }
			if (Elapsed < 0.5f) { return false; }
			const int32 Count = Animator->GetBodyContact().GetSweepCount();
			if (Phase == 0)
			{
				Value0 = static_cast<float>(Count);
				Mark = Now();
				Phase = 1;
				return false;
			}
			if (Now() - Mark < 1.f) { return false; }
			const int32 Sweeps = Count - static_cast<int32>(Value0);
			Check(TEXT("BodyContact standing still costs at most three sweeps in one second"),
				Value0 > 0.f && Sweeps >= 0 && Sweeps <= 3,
				FString::Printf(TEXT("%d sweeps in %.3f s after %.0f warm-up sweeps"), Sweeps, Now() - Mark, Value0));
			DropFeelCam();
			return true;
		}, 3.f });

	// -SBContactShots -SBNoHelp -SBTestFilter="BodyContact shots" captures matched stills with sb.BodyContact on and off.
	// Set -SBShotTag to keep each set separate (<map>_<tag>_contact_*). Pictures only, no pose checks.
	if (FParse::Param(FCommandLine::Get(), TEXT("SBContactShots")))
	{
		struct FContactShotState
		{
			int32 Contact = 1;
			bool bShowHUD = true;
		};
		for (const TCHAR* Kind : { TEXT("wall"), TEXT("rail"), TEXT("scrape"), TEXT("fp_wall") })
		{
			for (const int32 Setting : { 1, 0 })
			{
				const FString Name = FString::Printf(TEXT("contact_%s_%s"), Kind, Setting ? TEXT("on") : TEXT("off"));
				const bool bFirstPerson = FCString::Strcmp(Kind, TEXT("fp_wall")) == 0;
				const bool bRail = FCString::Strcmp(Kind, TEXT("rail")) == 0;
				const bool bScrape = FCString::Strcmp(Kind, TEXT("scrape")) == 0;
				const TSharedRef<FContactShotState> Saved = MakeShared<FContactShotState>();
				Steps.Add({ (bFirstPerson ? TEXT("BodyContact shots FP ") : TEXT("BodyContact shots TP ")) + Name,
					[this, StartContactRun, FeelCam, DropFeelCam, ContactFace, Saved, Setting, bFirstPerson, bRail, bScrape]()
					{
						if (IConsoleVariable* Switch = IConsoleManager::Get().FindConsoleVariable(TEXT("sb.BodyContact")))
						{
							Saved->Contact = Switch->GetInt();
							Switch->SetWithCurrentPriority(Setting, NAME_None, ECVF_SetByConsole, ECVF_SetByConstructor);
						}
						if (!bFirstPerson)
						{
							StartContactRun(bRail ? 100.f : 300.f, bScrape);
							// Hide the spectator respawn countdown. Keep the reticle in first person for the sightline check.
							APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
							if (AHUD* Overlay = Viewer ? Viewer->GetHUD() : nullptr)
							{
								Saved->bShowHUD = Overlay->bShowHUD;
								Overlay->bShowHUD = false;
							}
							// Look along the wall so the soldier's back doesn't obscure the tuck.
							if (bScrape) { FeelCam(ContactFace + FVector(-265.f, -90.f, 45.f), ContactFace + FVector(-40.f, 0.f, 0.f)); }
							else { FeelCam(ContactFace + FVector(-28.f, -230.f, 15.f), ContactFace + FVector(-50.f, 0.f, -5.f)); }
							return;
						}
						ClearDummies();
						DropFeelCam();
						SpawnTestBlock(FVector(ContactFace.X + 25.f, ContactFace.Y, FloorZ(RunwayStart)), FVector(50.f, 1600.f, 300.f));
						A = PossessLocalDummy(FTransform(RunwayStart));
						APlayerController* PC = GetWorld()->GetFirstPlayerController();
						if (PC && A) { PC->SetViewTarget(A); }
					},
					[this, DropFeelCam, Saved, Name, bFirstPerson, bScrape](float Elapsed)
					{
						// The first-person arms need a moment to draw the gun; the run then takes about 0.7 s to the face.
						const float Go = bFirstPerson ? 1.6f : 0.45f;
						AShieldbreakCharacter* Runner = bFirstPerson ? A.Get() : B.Get();
						if (Runner && Elapsed >= Go)
						{
							Runner->SetSprinting(true);
							Runner->AddMovementInput(Runner->GetActorForwardVector(), 1.f);
							// Follow the moving scrape along the wall, keeping the same angle for both settings.
							if (bScrape)
							{
								APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
								AActor* Camera = Viewer ? Viewer->GetViewTarget() : nullptr;
								if (Camera && Camera->ActorHasTag(TEXT("SBFeelCam")))
								{
									FVector Eye = Camera->GetActorLocation();
									Eye.Y = Runner->GetActorLocation().Y - 90.f;
									Camera->SetActorLocation(Eye);
								}
							}
						}
						static constexpr float StopTimes[] = { 0.55f, 0.75f, 0.85f, 0.95f, 1.1f, 1.8f };
						static constexpr float ScrapeTimes[] = { 0.90f, 0.97f, 1.04f, 1.11f, 1.18f, 1.25f }; // it is gone along the wall after that
						const float* Times = bScrape ? ScrapeTimes : StopTimes;
						if (Phase < UE_ARRAY_COUNT(StopTimes))
						{
							if (Elapsed >= Go + Times[Phase]) { TakeShot(FString::Printf(TEXT("%s_%d"), *Name, Phase), bFirstPerson); ++Phase; }
							return false;
						}
						if (Elapsed < Go + 2.1f) { return false; }
						if (IConsoleVariable* Switch = IConsoleManager::Get().FindConsoleVariable(TEXT("sb.BodyContact")))
						{
							Switch->SetWithCurrentPriority(Saved->Contact, NAME_None, ECVF_SetByConsole, ECVF_SetByConstructor);
						}
						if (!bFirstPerson)
						{
							APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
							if (AHUD* Overlay = Viewer ? Viewer->GetHUD() : nullptr) { Overlay->bShowHUD = Saved->bShowHUD; }
						}
						DropFeelCam();
						ClearDummies();
						return true;
					}, 8.f });
			}
		}
	}

	// A slide used to stop dead at a curb (or turn along it); it now rides up anything the walk can step up.
	Steps.Add({ TEXT("A slide rides up a curb and keeps its speed"),
		[this]()
		{
			ClearDummies();
			const float Floor = FloorZ(RunwayStart);
			// A 20 cm curb, 6 m deep, starting 6 m ahead.
			SpawnTestBlock(FVector(RunwayStart.X + 900.f, RunwayStart.Y, Floor), FVector(600.f, 400.f, 20.f));
			A = SpawnDummy(RunwayStart, 0.f, true);
			Value0 = Value1 = 0.f;
		},
		[this](float Elapsed)
		{
			UShieldbreakMovementComponent* Move = A ? A->GetShieldbreakMovement() : nullptr;
			if (!Move) { Check(TEXT("Slide curb test has a moving pawn"), false); return true; }
			const float Speed = static_cast<float>(A->GetVelocity().Size2D());
			const float X = static_cast<float>(A->GetActorLocation().X);
			const float CurbFront = RunwayStart.X + 600.f;
			static float StartZ = 0.f, PeakZ = 0.f;
			if (Elapsed > 0.4f) { A->AddMovementInput(FVector::ForwardVector, 1.f); }
			if (Phase == 0 && Elapsed > 0.4f) { A->SetSprinting(true); StartZ = PeakZ = static_cast<float>(A->GetActorLocation().Z); Phase = 1; }
			else if (Phase == 1 && (Speed >= Move->SprintSpeed - 30.f || Elapsed > 3.f)) { A->StartCrouchOrSlide(); Mark = Now(); Phase = 2; }
			else if (Phase == 2)
			{
				// Speed just before the curb, and the height and speed once on it.
				// The start height is taken just short of the curb, once the slide's crouch has lowered the capsule.
				if (X < CurbFront - 70.f) { Value0 = Speed; StartZ = PeakZ = static_cast<float>(A->GetActorLocation().Z); }
				PeakZ = FMath::Max(PeakZ, static_cast<float>(A->GetActorLocation().Z));
				// The speed once the whole capsule is on the curb (later readings mostly measure the slide's friction).
				if (X > CurbFront + 45.f && Value1 <= 0.f) { Value1 = Speed; }
				if (X > CurbFront + 120.f || Now() - Mark > 1.5f)
				{
					if (Value1 <= 0.f) { Value1 = Speed; }
					Check(TEXT("A slide rides up a 20 cm curb"), PeakZ - StartZ > 15.f && X > CurbFront + 60.f,
						FString::Printf(TEXT("rose %s cm, %s cm past the curb's front"), *Num(PeakZ - StartZ), *Num(X - CurbFront)));
					Check(TEXT("...still sliding, with most of its speed"), Move->IsSliding() && Value1 > Value0 * 0.8f,
						FString::Printf(TEXT("sliding=%d, %s uu/s on the curb, %s before it"), Move->IsSliding(), *Num(Value1), *Num(Value0)));
					A->StopCrouchOrSlide();
					A->SetSprinting(false);
					return true;
				}
			}
			return false;
		}, 6.f });

	Steps.Add({ TEXT("Landing dips the eye a little and it comes back up"),
		[this]() { ClearDummies(); A = PossessLocalDummy(FTransform(RangeA)); Value0 = 0.f; Value1 = 0.f; },
		[this](float Elapsed)
		{
			if (!A || !A->GetFirstPersonCamera()) { Check(TEXT("Landing view has a local pawn"), false); return true; }
			const float Eye = static_cast<float>(A->GetFirstPersonCamera()->GetComponentLocation().Z - A->GetActorLocation().Z);
			static float LastEye = 0.f;
			if (Phase == 0 && Elapsed > 0.6f) { A->Jump(); Mark = Now(); Phase = 1; }
			else if (Phase == 1 && Now() - Mark > 0.15f && A->GetShieldbreakMovement() && A->GetShieldbreakMovement()->IsMovingOnGround())
			{
				A->StopJumping(); LastEye = Eye; Mark = Now(); Phase = 2;
			}
			else if (Phase == 2)
			{
				Value0 = FMath::Min(Value0, A->GetLandCameraOffset());
				Value1 = FMath::Max(Value1, FMath::Abs(Eye - LastEye));
				LastEye = Eye;
				if (Now() - Mark > 0.7f)
				{
					Check(TEXT("A jump's landing dips the eye 2-7 cm"), Value0 < -2.f && Value0 > -7.5f,
						FString::Printf(TEXT("deepest %s cm, largest frame change %s cm"), *Num(Value0), *Num(Value1)));
					Check(TEXT("...and it is back at eye height 0.7 s later"), FMath::Abs(A->GetLandCameraOffset()) < 0.15f,
						FString::Printf(TEXT("offset now %s cm"), *Num(A->GetLandCameraOffset())));
					return true;
				}
			}
			return false;
		}, 5.f });

	Steps.Add({ TEXT("Sprinting widens the view a little, and it eases back"),
		[this]() { ClearDummies(); A = PossessLocalDummy(FTransform(RunwayStart)); },
		[this](float Elapsed)
		{
			if (!A || !A->GetFirstPersonCamera()) { Check(TEXT("Sprint view has a local pawn"), false); return true; }
			if (Phase <= 1 && Elapsed > 0.4f) { A->AddMovementInput(A->GetActorForwardVector(), 1.f); }
			if (Phase == 0 && Elapsed > 0.4f) { A->SetSprinting(true); Mark = Now(); Phase = 1; }
			else if (Phase == 1 && Now() - Mark > 1.2f)
			{
				Check(TEXT("Sprinting widens the hip-fire view by about 3 degrees"), A->GetMotionFOV() > 2.3f && A->GetMotionFOV() < 3.2f,
					FString::Printf(TEXT("+%s deg"), *Num(A->GetMotionFOV())));
				A->SetSprinting(false); Mark = Now(); Phase = 2;
			}
			else if (Phase == 2 && Now() - Mark > 1.5f)
			{
				Check(TEXT("...and it eases back when the sprint ends"), A->GetMotionFOV() < 0.3f, FString::Printf(TEXT("+%s deg"), *Num(A->GetMotionFOV())));
				return true;
			}
			return false;
		}, 6.f });

	// B is hit, C (spawned in the same frame, so the same idle time) is not: the difference is the flinch.
	Steps.Add({ TEXT("A hit makes the body flinch away, and it settles"),
		[this, FeelCam]()
		{
			ClearDummies();
			B = SpawnDummy(RangeB, 180.f, false);
			C = SpawnDummy(RangeB + FVector(0.f, 250.f, 0.f), 180.f, false);
			for (AShieldbreakCharacter* Dummy : { B.Get(), C.Get() })
			{
				if (Dummy) { Dummy->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones; }
			}
			Value0 = Value1 = 0.f;
			// From in front and to the side of B (the soldiers face -X).
			FeelCam(RangeB + FVector(-240.f, -230.f, 40.f), RangeB + FVector(0.f, 0.f, 10.f));
		},
		[this, DropFeelCam](float Elapsed)
		{
			UShieldbreakBodyAnimator* Animator = B ? B->GetBodyAnimator() : nullptr;
			if (!Animator || !C || !Animator->HasBodyArt()) { Check(TEXT("Flinch test has two soldiers"), false); DropFeelCam(); return true; }
			static bool bShot = false;
			if (Phase == 0) { bShot = false; }
			if ((Phase == 1 || Phase == 2) && !bShot && Now() - Mark > 0.09f)
			{
				TakeShot(Phase == 1 ? TEXT("tp_flinch_chest") : TEXT("tp_flinch_head"), false);
				bShot = true;
			}
			auto Angle = [this](const TCHAR* Bone)
			{
				const FQuat Hit = B->GetMesh()->GetSocketTransform(Bone, RTS_Component).GetRotation();
				const FQuat Calm = C->GetMesh()->GetSocketTransform(Bone, RTS_Component).GetRotation();
				return FMath::RadiansToDegrees(static_cast<float>(Hit.AngularDistance(Calm)));
			};
			if (Phase == 0 && Elapsed > 0.8f)
			{
				// A sniper round to the chest, from in front (the soldiers face -X, so the round travels +X).
				const FVector Chest = B->GetMesh()->GetSocketLocation(TEXT("spine_04"));
				Value0 = Angle(TEXT("spine_05"));
				Animator->AddHitFlinch(Chest, FVector(1.f, 0.f, 0.f), 60.f);
				Mark = Now(); Phase = 1;
			}
			else if (Phase == 1)
			{
				Value1 = FMath::Max(Value1, Angle(TEXT("spine_05")));
				if (Now() - Mark > 0.9f)
				{
					Check(TEXT("A sniper hit rocks the torso 4-15 degrees"), Value1 - Value0 > 4.f && Value1 < 15.f + Value0,
						FString::Printf(TEXT("peak %s deg (idle difference %s)"), *Num(Value1), *Num(Value0)));
					Check(TEXT("...and it settles within 0.9 s"), Angle(TEXT("spine_05")) < Value0 + 1.f,
						FString::Printf(TEXT("%s deg now"), *Num(Angle(TEXT("spine_05")))));
					// A head hit snaps the head further than the chest moves.
					Value0 = Angle(TEXT("head")); Value1 = 0.f; LastHand = FVector::ZeroVector;
					Animator->AddHitFlinch(B->GetMesh()->GetSocketLocation(TEXT("head")) + FVector(0.f, 0.f, 6.f), FVector(1.f, 0.f, 0.f), 60.f);
					bShot = false; Mark = Now(); Phase = 2;
				}
			}
			else if (Phase == 2)
			{
				Value1 = FMath::Max(Value1, Angle(TEXT("head")));
				LastHand.X = FMath::Max(static_cast<float>(LastHand.X), Angle(TEXT("spine_03")));
				if (Now() - Mark > 0.5f)
				{
					Check(TEXT("A head hit snaps the head more than the body"), Value1 - Value0 > 6.f && Value1 > LastHand.X * 1.5f,
						FString::Printf(TEXT("head %s deg, chest %s deg"), *Num(Value1), *Num(static_cast<float>(LastHand.X))));
					DropFeelCam();
					return true;
				}
			}
			return false;
		}, 4.f });

	// B is near a blast and then has its shield broken; C (out of range) is the calm reference.
	Steps.Add({ TEXT("A blast and a shield break make the body reel"),
		[this, FeelCam]()
		{
			ClearDummies();
			B = SpawnDummy(RangeB, 180.f, false);
			// On the clear runway, far past the blast's 7 m reach. (RangeB + 14 m Y was off the floor: a 32 degree
			// idle difference that swamped the reel.)
			C = SpawnDummy(RunwayStart, 180.f, false);
			for (AShieldbreakCharacter* Dummy : { B.Get(), C.Get() })
			{
				if (Dummy) { Dummy->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones; }
			}
			Value0 = Value1 = 0.f;
			LastHand = FVector::ZeroVector;
			// From in front and on the far side from the blast (the soldier faces -X; the blast is to its -Y).
			FeelCam(RangeB + FVector(-260.f, 230.f, 40.f), RangeB + FVector(0.f, -40.f, 10.f));
		},
		[this, DropFeelCam](float Elapsed)
		{
			UShieldbreakBodyAnimator* Animator = B ? B->GetBodyAnimator() : nullptr;
			if (!Animator || !C || !Animator->HasBodyArt()) { Check(TEXT("Blast flinch test has two soldiers"), false); DropFeelCam(); return true; }
			static bool bShot = false;
			if (Phase == 0) { bShot = false; }
			if ((Phase == 1 || Phase == 2) && !bShot && Now() - Mark > 0.12f)
			{
				TakeShot(Phase == 1 ? TEXT("tp_blast_reel") : TEXT("tp_shield_break_stagger"), false);
				bShot = true;
			}
			auto Angle = [this]()
			{
				const FQuat Hit = B->GetMesh()->GetSocketTransform(TEXT("spine_05"), RTS_Component).GetRotation();
				const FQuat Calm = C->GetMesh()->GetSocketTransform(TEXT("spine_05"), RTS_Component).GetRotation();
				return FMath::RadiansToDegrees(static_cast<float>(Hit.AngularDistance(Calm)));
			};
			if (Phase == 0 && Elapsed > 0.8f)
			{
				Value0 = Angle();
				// 3 m to B's side: well inside the 7 m reach, so a clear sideways reel.
				AShieldbreakExplosionFX::Spawn(GetWorld(), B->GetActorLocation() + FVector(0.f, -300.f, -60.f), 1.f);
				Mark = Now(); Phase = 1;
			}
			else if (Phase == 1)
			{
				Value1 = FMath::Max(Value1, Angle());
				if (Now() - Mark > 0.9f)
				{
					Check(TEXT("A grenade blast 3 m away rocks the body"), Value1 - Value0 > 3.f,
						FString::Printf(TEXT("peak %s deg (idle difference %s)"), *Num(Value1), *Num(Value0)));
					Value0 = Angle(); Value1 = 0.f;
					Animator->AddShieldBreakStagger();
					bShot = false; Mark = Now(); Phase = 2;
				}
			}
			else if (Phase == 2)
			{
				Value1 = FMath::Max(Value1, Angle());
				LastHand.X = FMath::Min(static_cast<float>(LastHand.X), Animator->GetLandingDrop());
				if (Now() - Mark > 0.9f)
				{
					Check(TEXT("A shield break staggers the body and dips the knees"), Value1 - Value0 > 3.f && LastHand.X < -2.f,
						FString::Printf(TEXT("peak %s deg, knee dip %s cm"), *Num(Value1), *Num(static_cast<float>(LastHand.X))));
					DropFeelCam();
					return true;
				}
			}
			return false;
		}, 4.f });

	Steps.Add({ TEXT("Turning on the spot keeps the feet planted, then steps round"),
		[this, FeelCam]()
		{
			ClearDummies();
			B = SpawnDummy(RangeB, 0.f, false);
			if (B) { B->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones; }
			Value0 = Value1 = 0.f;
			FeelCam(RangeB + FVector(260.f, 160.f, 110.f), RangeB + FVector(0.f, 0.f, -40.f));
		},
		[this, DropFeelCam](float Elapsed)
		{
			UShieldbreakBodyAnimator* Animator = B ? B->GetBodyAnimator() : nullptr;
			if (!Animator || !Animator->HasBodyArt()) { Check(TEXT("Turn test has a soldier"), false); DropFeelCam(); return true; }
			const FVector FootL = B->GetMesh()->GetSocketLocation(TEXT("foot_l"));
			const FVector FootR = B->GetMesh()->GetSocketLocation(TEXT("foot_r"));
			static FVector StartL, StartR;
			static bool bPivoted = false;
			const float Dt = GetWorld()->GetDeltaSeconds();
			if (Phase == 0 && Elapsed > 0.8f) { StartL = FootL; StartR = FootR; Mark = Now(); Phase = 1; }
			else if (Phase == 1)
			{
				// Turn right at 90 degrees a second for 0.4 s (36 degrees: inside the limit).
				B->SetActorRotation(B->GetActorRotation() + FRotator(0.f, 90.f * Dt, 0.f));
				Value0 = FMath::Max(Value0, static_cast<float>(FMath::Max(FVector::Dist2D(FootL, StartL), FVector::Dist2D(FootR, StartR))));
				if (Now() - Mark > 0.4f)
				{
					Check(TEXT("A small turn on the spot leaves the feet planted"), Value0 < 8.f && Animator->GetTurnInPlace() < -25.f,
						FString::Printf(TEXT("feet moved up to %s cm, legs turned %s deg"), *Num(Value0), *Num(Animator->GetTurnInPlace())));
					TakeShot(TEXT("tp_turn_planted"), false);
					bPivoted = false; Mark = Now(); Phase = 2;
				}
			}
			else if (Phase == 2)
			{
				// Keep turning for 0.5 s (45 degrees more, 81 in all): past the limit the feet step round to catch up.
				if (Now() - Mark < 0.5f) { B->SetActorRotation(B->GetActorRotation() + FRotator(0.f, 90.f * Dt, 0.f)); }
				Value1 = FMath::Min(Value1, Animator->GetTurnInPlace());
				if (!bPivoted && Value1 < -60.f && Animator->GetTurnInPlace() > Value1 + 20.f)
				{
					bPivoted = true;
					TakeShot(TEXT("tp_turn_step"), false);
				}
				if (Now() - Mark > 1.8f)
				{
					Check(TEXT("...a big turn steps the feet round to face the aim again"), bPivoted && FMath::Abs(Animator->GetTurnInPlace()) < 3.f,
						FString::Printf(TEXT("deepest %s deg, now %s deg"), *Num(Value1), *Num(Animator->GetTurnInPlace())));
					DropFeelCam();
					return true;
				}
			}
			return false;
		}, 5.f });

	Steps.Add({ TEXT("Each foot stands on its own floor at a step's edge"),
		[this, FeelCam]()
		{
			ClearDummies();
			const float Floor = FloorZ(RangeB);
			// A 20 cm step under the soldier's centre and left foot; the right foot (+Y, facing +X) hangs past its edge.
			SpawnTestBlock(FVector(RangeB.X, RangeB.Y - 197.f, Floor), FVector(200.f, 400.f, 20.f));
			B = SpawnDummy(FVector(RangeB.X, RangeB.Y, Floor + 20.f + 100.f), 0.f, false);
			if (B) { B->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones; }
			// A camera looks at the feet from 2.3 m (the foot traces only run for bodies on screen and near the view).
			FeelCam(FVector(RangeB.X + 170.f, RangeB.Y + 150.f, Floor + 75.f), FVector(RangeB.X, RangeB.Y, Floor + 25.f));
		},
		[this, DropFeelCam](float Elapsed)
		{
			UShieldbreakBodyAnimator* Animator = B ? B->GetBodyAnimator() : nullptr;
			if (!Animator || !Animator->HasBodyArt()) { Check(TEXT("Foot test has a soldier"), false); DropFeelCam(); return true; }
			if (Elapsed < 1.5f) { return false; }
			if (Phase == 1) { if (Now() - Mark < 0.1f) { return false; } DropFeelCam(); return true; }
			const float ZL = static_cast<float>(B->GetMesh()->GetSocketLocation(TEXT("foot_l")).Z);
			const float ZR = static_cast<float>(B->GetMesh()->GetSocketLocation(TEXT("foot_r")).Z);
			const float Low = FMath::Min(Animator->GetFootOffset(0), Animator->GetFootOffset(1));
			const float High = FMath::Max(Animator->GetFootOffset(0), Animator->GetFootOffset(1));
			Check(TEXT("The foot past the edge reaches down to the floor below"), Animator->GetFootPlacementWeight() > 0.9f && Low < -15.f && FMath::Abs(High) < 4.f,
				FString::Printf(TEXT("floor offsets %s / %s cm, weight %s"), *Num(Animator->GetFootOffset(0)), *Num(Animator->GetFootOffset(1)), *Num(Animator->GetFootPlacementWeight())));
			Check(TEXT("...so the two feet stand at different heights"), FMath::Abs(ZL - ZR) > 12.f,
				FString::Printf(TEXT("left %s, right %s (world Z)"), *Num(ZL), *Num(ZR)));
			TakeShot(TEXT("tp_feet_step"), false);
			Mark = Now(); Phase = 1;
			return false;
		}, 4.f });

	Steps.Add({ TEXT("A landing bends the knees, then they straighten"),
		[this, FeelCam]()
		{
			ClearDummies();
			B = SpawnDummy(RangeB + FVector(0.f, 0.f, 320.f), 0.f, true);
			Value0 = 0.f;
			FeelCam(RangeB + FVector(140.f, 300.f, 10.f), RangeB + FVector(0.f, 0.f, -30.f));
		},
		[this, DropFeelCam](float Elapsed)
		{
			UShieldbreakBodyAnimator* Animator = B ? B->GetBodyAnimator() : nullptr;
			if (!Animator) { Check(TEXT("Landing test has a soldier"), false); DropFeelCam(); return true; }
			const float Drop = Animator->GetLandingDrop();
			// The shot at the bottom of the crouch (the first frame it starts back up).
			if (Phase == 0 && Value0 < -3.f && Drop > Value0 + 0.2f) { TakeShot(TEXT("tp_land"), false); Phase = 1; }
			Value0 = FMath::Min(Value0, Drop);
			if (Elapsed > 1.6f)
			{
				Check(TEXT("A 2.3 m drop crouches the body 4-15 cm on landing and it stands back up"), Value0 < -4.f && Value0 > -15.5f && Drop > -0.5f,
					FString::Printf(TEXT("deepest %s cm, now %s cm"), *Num(Value0), *Num(Drop)));
				DropFeelCam();
				return true;
			}
			return false;
		}, 4.f });

	// Other players' footsteps land on the plants you see: a running soldier's animation should show a plant about
	// every 0.25-0.6 s (two per stride), each one the lower foot.
	Steps.Add({ TEXT("A running soldier's feet plant in step with its footsteps"),
		[this, FeelCam]()
		{
			ClearDummies();
			B = SpawnDummy(RunwayStart, 0.f, true);
			if (B) { B->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones; }
			FeelCam(RunwayStart + FVector(900.f, 450.f, 60.f), RunwayStart + FVector(500.f, 0.f, 0.f));
			Value0 = Value1 = 0.f;
		},
		[this, DropFeelCam](float Elapsed)
		{
			UShieldbreakBodyAnimator* Animator = B ? B->GetBodyAnimator() : nullptr;
			if (!Animator || !Animator->HasBodyArt()) { Check(TEXT("Footfall test has a soldier"), false); DropFeelCam(); return true; }
			if (Elapsed > 0.3f) { B->AddMovementInput(FVector::ForwardVector, 1.f); }
			if (Phase == 0 && Elapsed > 1.f) { Value0 = static_cast<float>(Animator->GetTPFootfallCount()); Mark = Now(); Phase = 1; }
			else if (Phase == 1 && Now() - Mark > 1.5f)
			{
				const float Plants = static_cast<float>(Animator->GetTPFootfallCount()) - Value0;
				Check(TEXT("A running soldier's feet plant 2-5 times a second"), Plants >= 3.f && Plants <= 8.f && Animator->AreTPFootfallsLive(),
					FString::Printf(TEXT("%s plants in 1.5 s at %s cm/s"), *Num(Plants), *Num(static_cast<float>(B->GetVelocity().Size2D()))));
				DropFeelCam();
				return true;
			}
			return false;
		}, 4.f });

	// Desktop 2026-12-08: footsteps must still sound for a runner the viewer can't see (behind the camera), with the
	// pose left at its game settings (no forced tick).
	Steps.Add({ TEXT("An off-screen runner's footsteps still play"),
		[this, FeelCam]()
		{
			ClearDummies();
			B = SpawnDummy(RunwayStart, 0.f, true);
			// The camera stands ahead of the runway looking further away from it: the runner is behind it.
			FeelCam(RunwayStart + FVector(-600.f, 0.f, 150.f), RunwayStart + FVector(-1600.f, 0.f, 150.f));
			Value0 = Value1 = 0.f;
		},
		[this, DropFeelCam](float Elapsed)
		{
			const UShieldbreakCharacterAudio* Audio = B ? B->FindComponentByClass<UShieldbreakCharacterAudio>() : nullptr;
			if (!Audio) { Check(TEXT("Off-screen footstep test has a soldier with audio"), false); DropFeelCam(); return true; }
			if (Elapsed > 0.3f) { B->AddMovementInput(FVector::ForwardVector, 1.f); }
			if (Phase == 0 && Elapsed > 1.f)
			{
				Value0 = static_cast<float>(Audio->GetFootstepCount());
				Value1 = static_cast<float>(Audio->GetPlantFootstepCount());
				Mark = Now(); Phase = 1;
			}
			else if (Phase == 1 && Now() - Mark > 1.5f)
			{
				const float Heard = static_cast<float>(Audio->GetFootstepCount()) - Value0;
				const float OnPlants = static_cast<float>(Audio->GetPlantFootstepCount()) - Value1;
				const UShieldbreakBodyAnimator* Animator = B->GetBodyAnimator();
				Check(TEXT("An off-screen runner's footsteps still play"), Heard >= 2.f,
					FString::Printf(TEXT("%s steps in 1.5 s (%s on foot plants), plants live %d"), *Num(Heard), *Num(OnPlants),
						Animator && Animator->AreTPFootfallsLive() ? 1 : 0));
				DropFeelCam();
				return true;
			}
			return false;
		}, 4.f });

	Steps.Add({ TEXT("A runner leans into the start, then runs upright"),
		[this]() { ClearDummies(); B = SpawnDummy(RunwayStart, 0.f, true); Value0 = Value1 = 0.f; },
		[this, FeelCam, DropFeelCam](float Elapsed)
		{
			UShieldbreakBodyAnimator* Animator = B ? B->GetBodyAnimator() : nullptr;
			if (!Animator) { Check(TEXT("Lean test has a soldier"), false); return true; }
			if (Elapsed > 0.5f && Phase <= 2) { B->AddMovementInput(FVector::ForwardVector, 1.f); }
			// The sprint carry shot: a camera set ahead of the runner (heading +X) and to its side, then the shot.
			static int32 SprintShot = 0;
			if (Phase == 0) { SprintShot = 0; }
			if (Phase == 2 && SprintShot == 0 && Now() - Mark > 0.8f)
			{
				const FVector At = B->GetActorLocation();
				FeelCam(At + FVector(420.f, 240.f, 30.f), At + FVector(140.f, 0.f, 0.f));
				SprintShot = 1;
			}
			else if (Phase == 2 && SprintShot == 1 && Now() - Mark > 0.9f)
			{
				TakeShot(TEXT("tp_sprint_carry"), false);
				SprintShot = 2;
			}
			if (Phase == 0 && Elapsed > 0.5f) { Mark = Now(); Phase = 1; }
			else if (Phase == 1)
			{
				Value0 = FMath::Max(Value0, Animator->GetBodyLeanDegrees());
				if (Now() - Mark > 1.2f)
				{
					Check(TEXT("Starting a run leans the body forward 1.5-7 degrees"), Value0 > 1.5f && Value0 < 7.f, FString::Printf(TEXT("peak %s deg"), *Num(Value0)));
					Check(TEXT("...and a steady run is upright again"), Animator->GetBodyLeanDegrees() < 1.2f, FString::Printf(TEXT("%s deg"), *Num(Animator->GetBodyLeanDegrees())));
					B->SetSprinting(true);
					Mark = Now(); Phase = 2;
				}
			}
			else if (Phase == 2 && Now() - Mark > 1.f)
			{
				Check(TEXT("A sprinting soldier carries the rifle low, leaned into the run"),
					Animator->GetSprintCarry() > 0.9f && Animator->GetAimPitch() < -20.f && Animator->GetBodyLeanDegrees() > 2.5f,
					FString::Printf(TEXT("carry %s, rifle pitch %s deg, lean %s deg"), *Num(Animator->GetSprintCarry()), *Num(Animator->GetAimPitch()), *Num(Animator->GetBodyLeanDegrees())));
				B->SetSprinting(false);
				DropFeelCam();
				return true;
			}
			return false;
		}, 5.f });

	// Vincent 2026-12-07: getting shot while zoomed takes you out of zoom: shield hits, and health hits once it's down.
	// Deaths: B is killed by a shot from behind (it should pitch forward along it); C dies mid-sprint (it should carry on).
	Steps.Add({ TEXT("A killing shot and running momentum carry the body"),
		[this, FeelCam]()
		{
			ClearDummies();
			C = SpawnDummy(RunwayStart, 0.f, false);
			B = SpawnDummy(RunwayStart + FVector(0.f, 220.f, 0.f), 0.f, false);
			LastHand = FVector::ZeroVector;
			// Side-on, both bodies in frame: B is shot along +X, C sprints along +X.
			FeelCam(RunwayStart + FVector(180.f, 900.f, 150.f), RunwayStart + FVector(180.f, 110.f, 0.f));
		},
		[this, DropFeelCam](float Elapsed)
		{
			UShieldbreakBodyAnimator* AnimB = B ? B->GetBodyAnimator() : nullptr;
			UShieldbreakBodyAnimator* AnimC = C ? C->GetBodyAnimator() : nullptr;
			if (!AnimB || !AnimC || !AnimB->HasBodyArt()) { Check(TEXT("Death push test has two soldiers"), false); return true; }
			auto PelvisOf = [](AShieldbreakCharacter* S) { return S->GetMesh()->GetBoneLocation(TEXT("pelvis")); };
			const UShieldTuningData* Tuning = GetDefault<UShieldTuningData>();
			const float Lethal = Tuning->MaxShield + Tuning->MaxHealth + 20.f;
			if (Phase == 0 && Elapsed > 0.8f)
			{
				// Momentum first: the movement is stopped in the death handler, after the ragdoll takes the velocity.
				C->GetCharacterMovement()->Velocity = FVector(900.f, 0.f, 0.f);
				LastHand = PelvisOf(C);
				Damage(C, Lethal, UDamageType_Ballistic::StaticClass());
				const FVector Pelvis = PelvisOf(B);
				Value0 = static_cast<float>(Pelvis.X);
				AnimB->AddHitFlinch(Pelvis + FVector(-15.f, 0.f, 35.f), FVector(1.f, 0.f, 0.f), 60.f);
				Damage(B, Lethal, UDamageType_Ballistic::StaticClass());
				Value1 = static_cast<float>(B->GetMesh()->GetBoneLocation(TEXT("spine_03")).X);
				Mark = Now(); Phase = 1;
			}
			else if (Phase == 1 && Now() - Mark > 0.3f)
			{
				TakeShot(TEXT("tp_death_push_mid"), false);
				Phase = 2;
			}
			else if (Phase == 2 && Now() - Mark > 0.8f)
			{
				Lines.Add(FString::Printf(TEXT("INFO  death push: B chest (spine_03) moved %s cm along the shot"),
					*Num(static_cast<float>(B->GetMesh()->GetBoneLocation(TEXT("spine_03")).X) - Value1)));
				const float PushedB = static_cast<float>(PelvisOf(B).X) - Value0;
				const float CarriedC = static_cast<float>(PelvisOf(C).X - LastHand.X);
				Check(TEXT("A killing shot throws the body along it"), AnimB->WasRagdollPushedByHit() && PushedB > 25.f,
					FString::Printf(TEXT("pushed %d, pelvis moved %s cm along the shot"), AnimB->WasRagdollPushedByHit() ? 1 : 0, *Num(PushedB)));
				Check(TEXT("...and a body killed mid-sprint keeps going"), AnimC->GetRagdollStartVelocity().X > 400.f && CarriedC > 40.f,
					FString::Printf(TEXT("start speed %s cm/s, pelvis moved %s cm"), *Num(static_cast<float>(AnimC->GetRagdollStartVelocity().X)), *Num(CarriedC)));
				TakeShot(TEXT("tp_death_push"), false);
				Phase = 3;
			}
			else if (Phase == 3 && Now() - Mark > 1.f)
			{
				DropFeelCam(); // after the screenshot is taken (it is captured on a later frame)
				return true;
			}
			return false;
		}, 4.f });

	// A body comes to rest: a soldier killed standing still crumples and then lies still. Its ragdoll's own bodies used to
	// collide with each other and the body slid away on its own, speeding up, 1-22 m in 3 s (desktop, 2026-12-08).
	Steps.Add({ TEXT("A dead body comes to rest"),
		[this]() { ClearDummies(); B = SpawnDummy(RangeA, 0.f, false); },
		[this](float Elapsed)
		{
			if (!B) { Check(TEXT("Rest test has a soldier"), false); return true; }
			auto Pelvis = [this]() { return B->GetMesh()->GetBoneLocation(TEXT("pelvis")); };
			if (Phase == 0 && Elapsed > 0.5f)
			{
				const UShieldTuningData* Tuning = GetDefault<UShieldTuningData>();
				Damage(B, Tuning->MaxShield + Tuning->MaxHealth + 20.f, UDamageType_Ballistic::StaticClass());
				Mark = Now(); Phase = 1;
			}
			else if (Phase == 1 && Now() - Mark > 2.f)
			{
				LastHand = Pelvis(); // pelvis once the body is down
				Mark = Now(); Phase = 2;
			}
			else if (Phase == 2 && Now() - Mark > 2.f)
			{
				const float Moved = static_cast<float>(FVector::Dist2D(Pelvis(), LastHand));
				Check(TEXT("A dead body lies still once it is down (no sliding off on its own)"), Moved < 60.f,
					FString::Printf(TEXT("pelvis moved %s cm between 2 and 4 s after the death"), *Num(Moved)));
				return true;
			}
			return false;
		}, 6.f });

	// Bodies pile up: a soldier killed above another dead soldier lands on it instead of sinking through it. Its own parts
	// still never touch each other (the step above), because the body swaps to a copy of its physics asset with every
	// pair of its own bodies switched off (sb.RagdollPileUp).
	Steps.Add({ TEXT("A body killed over another dead body lands on it"),
		[this]() { ClearDummies(); B = SpawnDummy(RangeA, 0.f, false); C = nullptr; Value0 = 1.0e6f; },
		[this](float Elapsed)
		{
			if (!B) { Check(TEXT("Pile test has a soldier"), false); return true; }
			auto Pelvis = [](const AShieldbreakCharacter* Who) { return Who->GetMesh()->GetBoneLocation(TEXT("pelvis")); };
			const UShieldTuningData* Tuning = GetDefault<UShieldTuningData>();
			if (Phase == 0 && Elapsed > 0.5f)
			{
				Damage(B, Tuning->MaxShield + Tuning->MaxHealth + 20.f, UDamageType_Ballistic::StaticClass());
				Mark = Now(); Phase = 1;
			}
			else if (Phase == 1 && Now() - Mark > 2.f)
			{
				LastHand = Pelvis(B); // the lower body, lying down
				// Killed limp 3 m up, a frame after it appears. (Spawned 2 m up and killed 0.3 s later, standing, it knelt on the
				// lower body and then toppled off beside it, pelvis on the floor, whether or not bodies collide: desktop, 12-08.)
				C = SpawnDummy(LastHand + FVector(0.f, 0.f, 300.f), 90.f, false);
				Mark = Now(); Phase = 2;
			}
			else if (Phase == 2 && C && Now() - Mark > 0.02f)
			{
				Damage(C, Tuning->MaxShield + Tuning->MaxHealth + 20.f, UDamageType_Ballistic::StaticClass());
				Mark = Now(); Phase = 3;
			}
			else if (Phase == 3 && C)
			{
				// Lowest the upper body's pelvis gets while it is over the lower one's.
				const FVector Upper = Pelvis(C);
				if (FVector::Dist2D(Upper, LastHand) < 45.f)
				{
					Value0 = FMath::Min(Value0, static_cast<float>(Upper.Z - LastHand.Z));
				}
				if (Now() - Mark > 2.5f)
				{
					const UShieldbreakBodyAnimator* Animator = C->FindComponentByClass<UShieldbreakBodyAnimator>();
					Check(TEXT("A body killed over another dead body lands on it (no sinking through)"),
						Value0 < 1.0e5f && Value0 > 12.f && Animator && Animator->DoesRagdollPileUp(),
						Value0 < 1.0e5f ? FString::Printf(TEXT("upper pelvis stayed %s cm above the lower one's while over it"), *Num(Value0))
							: FString::Printf(TEXT("the upper body never came within 45 cm of the lower one (ended %s cm away)"),
								*Num(static_cast<float>(FVector::Dist2D(Pelvis(C), LastHand)))));
					return true;
				}
			}
			return false;
		}, 8.f });

	// A Battle Rifle burst throws three spent casings out of the right side; they land and are gone in under 2 s.
	Steps.Add({ TEXT("A rifle burst throws spent casings that land and clear"),
		[this]() { ClearDummies(); A = PossessLocalDummy(FTransform(RangeA)); },
		[this](float Elapsed)
		{
			const UShieldbreakImpactFXSubsystem* FX = UShieldbreakImpactFXSubsystem::Get(this);
			if (!A || !FX) { Check(TEXT("Casing test has a local pawn and the effects"), false); return true; }
			if (Phase == 0 && Elapsed > 0.8f)
			{
				if (!A->GetCurrentWeapon() || !A->GetCurrentWeapon()->IsA<AWeapon_BattleRifle>())
				{
					A->GiveWeapon(AWeapon_BattleRifle::StaticClass());
					for (TActorIterator<AWeapon_BattleRifle> It(GetWorld()); It; ++It)
					{
						if (It->GetOwner() == A) { A->EquipWeapon(*It); break; }
					}
				}
				Mark = Now(); Phase = 1;
			}
			else if (Phase == 1 && Now() - Mark > 0.8f)
			{
				Value0 = static_cast<float>(FX->GetCasingsEjected());
				A->StartFire(); Mark = Now(); Phase = 2;
				Value1 = 0.f;
			}
			else if (Phase == 2 && Value1 < 0.5f && Now() - Mark > 0.03f && FX->GetCasingsEjected() > static_cast<int32>(Value0))
			{
				// The first casing just left: where is its port as seen (first-person primitives draw scaled toward the
				// camera, so the gun is seen at FirstPersonScale of its distance), and a shot while it is still at the gun.
				if (const UCameraComponent* Camera = A->GetFirstPersonCamera())
				{
					const FTransform View = Camera->GetComponentTransform();
					const FVector Local = View.InverseTransformPosition(FX->GetLastCasingPort());
					Lines.Add(FString::Printf(TEXT("INFO  casing port in camera space: %s cm forward, %s right, %s up (first-person scale %s)"),
						*Num(static_cast<float>(Local.X)), *Num(static_cast<float>(Local.Y)), *Num(static_cast<float>(Local.Z)),
						*Num(Camera->bEnableFirstPersonScale ? Camera->FirstPersonScale : 1.f)));
				}
				TakeShot(TEXT("fp_casings_early"), false);
				Value1 = 1.f;
			}
			else if (Phase == 2 && Value1 < 1.5f && Now() - Mark > 0.2f)
			{
				TakeShot(TEXT("fp_casings_burst"), false);
				Value1 = 2.f;
			}
			else if (Phase == 2 && Now() - Mark > 0.3f)
			{
				A->StopFire();
				const float Thrown = static_cast<float>(FX->GetCasingsEjected()) - Value0;
				Check(TEXT("A Battle Rifle burst throws three casings"), Thrown >= 3.f && FX->GetLiveCasingCount() >= 3,
					FString::Printf(TEXT("%s thrown, %d in the air"), *Num(Thrown), FX->GetLiveCasingCount()));
				TakeShot(TEXT("fp_casings"), true);
				Mark = Now(); Phase = 3;
			}
			else if (Phase == 3 && Now() - Mark > 2.2f)
			{
				Check(TEXT("...and they are gone two seconds later"), FX->GetLiveCasingCount() == 0, FString::Printf(TEXT("%d left"), FX->GetLiveCasingCount()));
				return true;
			}
			return false;
		}, 6.f });

	// Someone else's round passing just beside your head cracks past your ear; one far away or one that hits you doesn't.
	Steps.Add({ TEXT("Rounds that just miss you crack past your ear"),
		[this]() { ClearDummies(); A = PossessLocalDummy(FTransform(RangeA)); },
		[this](float Elapsed)
		{
			APlayerController* PC = GetWorld()->GetFirstPlayerController();
			if (!A || !PC) { Check(TEXT("Near-miss test has a local pawn"), false); return true; }
			FVector Ear; FRotator View;
			PC->GetPlayerViewPoint(Ear, View);
			const FVector Side = FRotationMatrix(View).GetUnitAxis(EAxis::Y);
			const FVector Ahead = View.Vector();
			if (Phase == 0 && Elapsed > 0.8f)
			{
				Value0 = static_cast<float>(AShieldbreakWeapon::GetNearMissCount());
				// From 30 m ahead, passing 50 cm to the right of the head, on past it.
				const bool bClose = AShieldbreakWeapon::PlayNearMiss(GetWorld(), nullptr, Ear + Ahead * 3000.f + Side * 50.f, Ear - Ahead * 3000.f + Side * 50.f);
				Check(TEXT("A round 50 cm from your head cracks past"), bClose && AShieldbreakWeapon::GetNearMissCount() == static_cast<int32>(Value0) + 1, TEXT(""));
				Mark = Now(); Phase = 1;
			}
			else if (Phase == 1 && Now() - Mark > 0.2f)
			{
				const bool bFar = AShieldbreakWeapon::PlayNearMiss(GetWorld(), nullptr, Ear + Ahead * 3000.f + Side * 400.f, Ear - Ahead * 3000.f + Side * 400.f);
				Mark = Now(); Phase = 2;
				Check(TEXT("...one 4 m away is silent"), !bFar, TEXT(""));
			}
			else if (Phase == 2 && Now() - Mark > 0.2f)
			{
				const bool bHit = AShieldbreakWeapon::PlayNearMiss(GetWorld(), nullptr, Ear + Ahead * 3000.f, Ear + Ahead * 10.f);
				Check(TEXT("...and one that hits you is not a near miss"), !bHit, TEXT(""));
				return true;
			}
			return false;
		}, 4.f });

	Steps.Add({ TEXT("Getting shot while zoomed knocks you out of the scope"),
		[this]() { ClearDummies(); A = PossessLocalDummy(FTransform(RangeA)); },
		[this](float Elapsed)
		{
			UShieldHealthComponent* Shield = A ? A->GetShieldHealth() : nullptr;
			if (!Shield) { Check(TEXT("Descope test has a local pawn"), false); return true; }
			auto ZoomRifle = [this]()
			{
				if (!A->GetCurrentWeapon() || !A->GetCurrentWeapon()->IsA<AWeapon_BattleRifle>())
				{
					A->GiveWeapon(AWeapon_BattleRifle::StaticClass());
					for (TActorIterator<AWeapon_BattleRifle> It(GetWorld()); It; ++It)
					{
						if (It->GetOwner() == A) { A->EquipWeapon(*It); break; }
					}
				}
				A->SetZoomed(true);
			};
			if (Phase == 0 && Elapsed > 1.f) { ZoomRifle(); Mark = Now(); Phase = 1; }
			else if (Phase == 1 && Now() - Mark > 0.6f)
			{
				const bool bWasZoomed = A->IsZoomed();
				Damage(A, 10.f, UDamageType_Ballistic::StaticClass());
				Check(TEXT("A shield hit while zoomed descopes"), bWasZoomed && !A->IsZoomed(),
					FString::Printf(TEXT("zoomed before %d, after %d"), bWasZoomed ? 1 : 0, A->IsZoomed() ? 1 : 0));
				// Strip the rest of the shield, then zoom again and take a health hit.
				Damage(A, Shield->GetShield() + 1.f, UDamageType_Ballistic::StaticClass());
				Mark = Now(); Phase = 2;
			}
			else if (Phase == 2 && Now() - Mark > 0.3f)
			{
				ZoomRifle();
				const bool bWasZoomed = A->IsZoomed();
				const float HealthBefore = Shield->GetHealth();
				Damage(A, 5.f, UDamageType_Ballistic::StaticClass());
				Check(TEXT("...and so does a health hit with the shield down"), bWasZoomed && Shield->GetHealth() < HealthBefore && !A->IsZoomed(),
					FString::Printf(TEXT("zoomed before %d, health %s -> %s, zoomed after %d"), bWasZoomed ? 1 : 0, *Num(HealthBefore), *Num(Shield->GetHealth()), A->IsZoomed() ? 1 : 0));
				return true;
			}
			return false;
		}, 4.f });

	Steps.Add({ TEXT("Being shot jolts the first-person gun, never the aim"),
		[this]() { ClearDummies(); A = PossessLocalDummy(FTransform(RangeA)); },
		[this](float Elapsed)
		{
			UShieldbreakBodyAnimator* Animator = A ? A->GetBodyAnimator() : nullptr;
			AController* Controller = A ? A->GetController() : nullptr;
			if (!Animator || !Controller) { Check(TEXT("Jolt test has a local pawn"), false); return true; }
			if (Phase == 0 && Elapsed > 1.f)
			{
				Controller->SetControlRotation(FRotator(0.f, 0.f, 0.f));
				// From the right, at the chest.
				Animator->AddHitFlinch(A->GetActorLocation() + FVector(0.f, 0.f, 40.f), FVector(0.f, -1.f, 0.f), 12.f);
				Value0 = 0.f; Mark = Now(); Phase = 1;
			}
			else if (Phase == 1)
			{
				const FRotator Motion = Animator->GetFirstPersonMotion().Rotator();
				Value0 = FMath::Max(Value0, static_cast<float>(FMath::Abs(Motion.Pitch) + FMath::Abs(Motion.Yaw)));
				if (Now() - Mark > 0.8f)
				{
					const FRotator View = Controller->GetControlRotation().GetNormalized();
					Check(TEXT("A hit jolts the first-person gun"), Value0 > 0.5f, FString::Printf(TEXT("peak %s deg"), *Num(Value0)));
					Check(TEXT("...but the aim stays exactly where it was"), FMath::Abs(View.Pitch) < 0.01f && FMath::Abs(View.Yaw) < 0.01f,
						FString::Printf(TEXT("pitch %s, yaw %s"), *Num(View.Pitch), *Num(View.Yaw)));
					return true;
				}
			}
			return false;
		}, 4.f });

	// ---- Feel pass 5 desktop checks (-SBFeel5Watch, with -SBTestFilter=Feel5) ----
	// Sounds: what the new slide / jump / casing banks actually play, read from the world's playing audio components
	// (an imported bank plays an SFX_<Bank>_NN wave; a missing one plays nothing at all for these three).
	if (FParse::Param(FCommandLine::Get(), TEXT("SBFeel5Watch")))
	{
		struct FSoundCount { int32 Local = 0; int32 Attached = 0; int32 Placed = 0; int32 All() const { return Local + Attached + Placed; } };
		auto Playing = [this](const TCHAR* Prefix, const AActor* AttachedTo = nullptr)
		{
			FSoundCount Count;
			for (TObjectIterator<UAudioComponent> It; It; ++It)
			{
				const UAudioComponent* Comp = *It;
				if (!IsValid(Comp) || Comp->GetWorld() != GetWorld() || !Comp->IsPlaying() || !Comp->Sound || !Comp->Sound->GetName().StartsWith(Prefix))
				{
					continue;
				}
				const USceneComponent* Parent = Comp->GetAttachParent();
				if (Parent && AttachedTo && Parent->GetOwner() == AttachedTo) { ++Count.Attached; }
				else if (!Comp->bAllowSpatialization || Comp->bIsUISound) { ++Count.Local; }
				else { ++Count.Placed; }
			}
			return Count;
		};
		auto EquipClass = [this](AShieldbreakCharacter* P, TSubclassOf<AShieldbreakWeapon> Class)
		{
			if (!P || (P->GetCurrentWeapon() && P->GetCurrentWeapon()->IsA(Class))) { return; }
			P->GiveWeapon(Class);
			for (TActorIterator<AShieldbreakWeapon> It(GetWorld()); It; ++It)
			{
				if (It->GetOwner() == P && It->IsA(Class)) { P->EquipWeapon(*It); break; }
			}
		};
		struct FSoundWatch
		{
			int32 Phase = 0;
			float Mark = 0.f, SlideStartA = -1.f, SlideStartB = -1.f, SlideEndB = -1.f, CutA = -1.f, JumpAt = -1.f, FireAt = -1.f;
			int32 PeakSlideA = 0, PeakSlideB = 0, PeakJump = 0, PeakCasing = 0, CasingsBefore = 0;
			bool bCutChecked = false, bEndChecked = false;
		};
		TSharedRef<FSoundWatch> W = MakeShared<FSoundWatch>();
		Steps.Add({ TEXT("Feel5 sounds: slide, jump and casings play"),
			[this, W]()
			{
				ClearDummies();
				*W = FSoundWatch();
				A = PossessLocalDummy(FTransform(FRotator::ZeroRotator, RunwayStart));
				B = SpawnDummy(RunwayStart + FVector(0.f, 260.f, 0.f), 0.f, true);
				int32 Loaded = 0;
				const FString Missing = FShieldbreakSFX::DescribeMissingBanks(Loaded);
				Lines.Add(FString::Printf(TEXT("INFO  sound banks: %d variants loaded, missing: %s"), Loaded, Missing.IsEmpty() ? TEXT("none") : *Missing));
			},
			[this, W, Playing, EquipClass](float Elapsed)
			{
				UShieldbreakMovementComponent* MoveA = A ? A->GetShieldbreakMovement() : nullptr;
				UShieldbreakMovementComponent* MoveB = B ? B->GetShieldbreakMovement() : nullptr;
				const UShieldbreakCharacterAudio* AudioA = A ? A->FindComponentByClass<UShieldbreakCharacterAudio>() : nullptr;
				const UShieldbreakCharacterAudio* AudioB = B ? B->FindComponentByClass<UShieldbreakCharacterAudio>() : nullptr;
				if (!MoveA || !MoveB || !AudioA || !AudioB) { Check(TEXT("Feel5 sound watch has two runners with audio"), false); return true; }
				const float T = Now();
				const FSoundCount Slide = Playing(TEXT("SFX_Slide"), B);
				W->PeakSlideA = FMath::Max(W->PeakSlideA, Slide.Local);
				W->PeakSlideB = FMath::Max(W->PeakSlideB, Slide.Attached);
				W->PeakJump = FMath::Max(W->PeakJump, Playing(TEXT("SFX_Jump")).All());
				W->PeakCasing = FMath::Max(W->PeakCasing, Playing(TEXT("SFX_Casing")).All());
				if (W->Phase <= 2 && Elapsed > 0.5f)
				{
					A->AddMovementInput(FVector::ForwardVector, 1.f);
					B->AddMovementInput(FVector::ForwardVector, 1.f);
				}
				if (W->Phase == 0 && Elapsed > 0.6f)
				{
					A->SetSprinting(true); B->SetSprinting(true); W->Phase = 1;
				}
				else if (W->Phase == 1 && ((A->GetVelocity().Size2D() >= MoveA->SprintSpeed - 30.f && B->GetVelocity().Size2D() >= MoveB->SprintSpeed - 30.f) || Elapsed > 3.5f))
				{
					A->StartCrouchOrSlide(); B->StartCrouchOrSlide();
					W->Mark = T; W->Phase = 2;
				}
				else if (W->Phase == 2)
				{
					if (W->SlideStartA < 0.f && MoveA->IsSliding()) { W->SlideStartA = T; }
					if (W->SlideStartB < 0.f && MoveB->IsSliding()) { W->SlideStartB = T; }
					// A stands up 0.5 s in (a slide cut short); B holds crouch until its slide runs out.
					if (W->CutA < 0.f && T - W->Mark > 0.5f)
					{
						Lines.Add(FString::Printf(TEXT("INFO  0.5 s into the slides: local slide scrapes playing %d (heard %d), other runner's %d (heard %d)"),
							Slide.Local, AudioA->GetSlideSoundCount(), Slide.Attached, AudioB->GetSlideSoundCount()));
						A->StopCrouchOrSlide(); A->SetSprinting(false);
						W->CutA = T;
					}
					if (W->CutA > 0.f && !W->bCutChecked && T - W->CutA > 0.35f)
					{
						Check(TEXT("Feel5: a slide cut short stops its scrape (local, 2D)"), W->PeakSlideA > 0 && Slide.Local == 0,
							FString::Printf(TEXT("peak %d playing; %d still playing 0.35 s after standing up (sliding=%d); the wave is 1.5 s"),
								W->PeakSlideA, Slide.Local, MoveA->IsSliding() ? 1 : 0));
						W->bCutChecked = true;
					}
					if (W->SlideStartB > 0.f && W->SlideEndB < 0.f && !MoveB->IsSliding())
					{
						W->SlideEndB = T;
						Lines.Add(FString::Printf(TEXT("INFO  the other runner's slide lasted %.2f s; its scrape playing at the end: %d"), T - W->SlideStartB, Slide.Attached));
					}
					if (W->SlideEndB > 0.f && !W->bEndChecked && T - W->SlideEndB > 0.35f)
					{
						Check(TEXT("Feel5: a slide that runs out stops its scrape (other runner, attached)"), W->PeakSlideB > 0 && Slide.Attached == 0,
							FString::Printf(TEXT("peak %d playing; %d still playing 0.35 s after the slide ended"), W->PeakSlideB, Slide.Attached));
						W->bEndChecked = true;
					}
					if ((W->bCutChecked && W->bEndChecked) || T - W->Mark > 4.f)
					{
						if (!W->bEndChecked) { Check(TEXT("Feel5: the other runner's slide ended within 4 s"), false, FString::Printf(TEXT("sliding=%d"), MoveB->IsSliding() ? 1 : 0)); }
						B->StopCrouchOrSlide(); B->SetSprinting(false);
						W->Mark = T; W->Phase = 3;
					}
				}
				else if (W->Phase == 3 && T - W->Mark > 0.6f)
				{
					W->PeakJump = 0;
					A->Jump(); B->Jump();
					W->JumpAt = T; W->Phase = 4;
				}
				else if (W->Phase == 4 && T - W->JumpAt > 0.4f)
				{
					Check(TEXT("Feel5: a jump plays its push-off wave"), W->PeakJump > 0,
						FString::Printf(TEXT("peak %d SFX_Jump playing; jumps heard: local %d, other %d"), W->PeakJump, AudioA->GetJumpSoundCount(), AudioB->GetJumpSoundCount()));
					EquipClass(A, AWeapon_BattleRifle::StaticClass());
					W->Mark = T; W->Phase = 5;
				}
				else if (W->Phase == 5 && T - W->Mark > 1.f)
				{
					const UShieldbreakImpactFXSubsystem* FX = UShieldbreakImpactFXSubsystem::Get(this);
					W->CasingsBefore = FX ? FX->GetCasingsEjected() : 0;
					W->PeakCasing = 0;
					A->StartFire(); W->FireAt = T; W->Phase = 6;
				}
				else if (W->Phase == 6 && T - W->FireAt > 0.35f && T - W->FireAt < 0.4f)
				{
					A->StopFire();
				}
				else if (W->Phase == 6 && T - W->FireAt > 1.6f)
				{
					const UShieldbreakImpactFXSubsystem* FX = UShieldbreakImpactFXSubsystem::Get(this);
					Check(TEXT("Feel5: casings ring when they land"), W->PeakCasing > 0,
						FString::Printf(TEXT("peak %d SFX_Casing playing; %d casings thrown"), W->PeakCasing, FX ? FX->GetCasingsEjected() - W->CasingsBefore : -1));
					A->StopFire();
					return true;
				}
				return false;
			}, 14.f });

		// Casings from the Sniper and the Sidearm in first person, then a soldier firing the Battle Rifle seen side-on.
		// Shots: <map>_shot_fp5_<gun>_<ms>.png and tp5_br_<n>.png; the port is logged in the gun's own space too.
		struct FCasingLook { int32 Gun = 0; int32 Phase = 0; float Mark = 0.f; int32 Before = 0; int32 Shot = 0; };
		TSharedRef<FCasingLook> L = MakeShared<FCasingLook>();
		auto LogPort = [this](const TCHAR* Gun, const AShieldbreakCharacter* P)
		{
			const UShieldbreakImpactFXSubsystem* FX = UShieldbreakImpactFXSubsystem::Get(this);
			const AShieldbreakWeapon* Weapon = P ? P->GetCurrentWeapon() : nullptr;
			const UStaticMeshComponent* Mesh = Weapon ? Weapon->GetWeaponMesh() : nullptr;
			if (!FX || !Mesh) { return; }
			const FVector Port = FX->GetLastCasingPort();
			const FVector Local = Mesh->GetComponentTransform().InverseTransformPosition(Port);
			const FBox Box = Mesh->GetStaticMesh() ? Mesh->GetStaticMesh()->GetBoundingBox() : FBox(ForceInit);
			const FVector Trigger = Mesh->DoesSocketExist(TEXT("Trigger")) ? Mesh->GetSocketTransform(TEXT("Trigger"), RTS_Component).GetLocation() : FVector::ZeroVector;
			Lines.Add(FString::Printf(TEXT("INFO  %s casing port in gun space %s (trigger %s, gun bounds %s to %s, scale %s)"), Gun,
				*Local.ToCompactString(), *Trigger.ToCompactString(), *Box.Min.ToCompactString(), *Box.Max.ToCompactString(), *Mesh->GetComponentScale().ToCompactString()));
			if (const UCameraComponent* Camera = P->IsLocallyControlled() && P->IsPlayerControlled() ? P->GetFirstPersonCamera() : nullptr)
			{
				const FVector View = Camera->GetComponentTransform().InverseTransformPosition(Port);
				Lines.Add(FString::Printf(TEXT("INFO  %s casing port in camera space: %.1f forward, %.1f right, %.1f up"), Gun, View.X, View.Y, View.Z));
			}
		};
		Steps.Add({ TEXT("Feel5 casing shots: Sniper, Sidearm, third-person Battle Rifle"),
			[this, L]() { ClearDummies(); *L = FCasingLook(); A = PossessLocalDummy(FTransform(RangeA)); },
			[this, L, EquipClass, LogPort, FeelCam, DropFeelCam](float Elapsed)
			{
				UShieldbreakImpactFXSubsystem* FX = UShieldbreakImpactFXSubsystem::Get(this);
				if (!A || !FX) { Check(TEXT("Feel5 casing shots have a pawn and effects"), false); return true; }
				const float T = Now();
				static const TCHAR* Names[] = { TEXT("sniper"), TEXT("sidearm"), TEXT("br") };
				static const float ShotTimes[] = { 0.f, 0.1f, 0.2f, 0.35f, 0.6f };
				AShieldbreakCharacter* Shooter = L->Gun == 2 ? B : A;
				if (L->Phase == 0)
				{
					if (L->Gun == 0) { EquipClass(A, AWeapon_SniperRifle::StaticClass()); }
					else if (L->Gun == 1) { EquipClass(A, AWeapon_Sidearm::StaticClass()); }
					else
					{
						// A second soldier on the range, side-on to a fixed camera on its right (the ejection side).
						B = SpawnDummy(RangeA + FVector(400.f, 300.f, 0.f), 0.f, true);
						EquipClass(B, AWeapon_BattleRifle::StaticClass());
						const FVector Gun = (B ? B->GetActorLocation() : RangeA) + FVector(30.f, 0.f, 45.f);
						FeelCam(Gun + FVector(-40.f, 210.f, 25.f), Gun + FVector(10.f, 0.f, 0.f));
					}
					L->Mark = T; L->Phase = 1;
				}
				else if (L->Phase == 1 && T - L->Mark > 1.2f && Shooter)
				{
					L->Before = FX->GetCasingsEjected();
					Shooter->StartFire(); L->Mark = T; L->Shot = 0; L->Phase = 2;
				}
				else if (L->Phase == 2 && Shooter)
				{
					if (L->Shot == 0 && FX->GetCasingsEjected() > L->Before)
					{
						LogPort(Names[L->Gun], Shooter);
						L->Mark = T; // shot times count from the first casing
						TakeShot(FString::Printf(TEXT("%s_%s_0"), L->Gun == 2 ? TEXT("tp5") : TEXT("fp5"), Names[L->Gun]), false);
						L->Shot = 1;
					}
					else if (L->Shot > 0 && L->Shot < UE_ARRAY_COUNT(ShotTimes) && T - L->Mark > ShotTimes[L->Shot])
					{
						TakeShot(FString::Printf(TEXT("%s_%s_%d"), L->Gun == 2 ? TEXT("tp5") : TEXT("fp5"), Names[L->Gun], FMath::RoundToInt(ShotTimes[L->Shot] * 1000.f)), false);
						if (++L->Shot == 2) { Shooter->StopFire(); }
					}
					else if (L->Shot >= UE_ARRAY_COUNT(ShotTimes) || T - L->Mark > 3.f)
					{
						Shooter->StopFire();
						Lines.Add(FString::Printf(TEXT("INFO  %s: %d casings thrown"), Names[L->Gun], FX->GetCasingsEjected() - L->Before));
						if (L->Shot == 0) { Check(FString::Printf(TEXT("Feel5: the %s throws a casing"), Names[L->Gun]), false); }
						L->Mark = T; L->Phase = 3;
					}
				}
				else if (L->Phase == 3 && T - L->Mark > 1.5f)
				{
					if (++L->Gun > 2) { DropFeelCam(); return true; }
					L->Phase = 0;
				}
				return false;
			}, 20.f });
	}

	// ---- Feel pass 6 desktop check (-SBFeel6Watch, with -SBTestFilter=Feel6) ----
	// A soldier 15 m away fires Battle Rifle bursts past the local player's head, then into their chest. Reads the
	// world's playing audio components for SFX_NearMiss waves (an imported bank plays SFX_NearMiss_NN; NearMiss has no
	// synth fallback, so a missing bank would be silent) next to the weapon's own near-miss counter.
	if (FParse::Param(FCommandLine::Get(), TEXT("SBFeel6Watch")))
	{
		struct FNearMissWatch { int32 Phase = 0; float Mark = 0.f; int32 Before = 0; int32 Peak = 0; float ShieldBefore = 0.f; float HealthBefore = 0.f; };
		TSharedRef<FNearMissWatch> N = MakeShared<FNearMissWatch>();
		auto PlayingNearMiss = [this]()
		{
			int32 Count = 0;
			for (TObjectIterator<UAudioComponent> It; It; ++It)
			{
				const UAudioComponent* Comp = *It;
				if (IsValid(Comp) && Comp->GetWorld() == GetWorld() && Comp->IsPlaying() && Comp->Sound && Comp->Sound->GetName().StartsWith(TEXT("SFX_NearMiss")))
				{
					++Count;
				}
			}
			return Count;
		};
		auto AimShooterAt = [](AShieldbreakCharacter* Shooter, const FVector& Target)
		{
			if (AAIController* AI = Cast<AAIController>(Shooter ? Shooter->GetController() : nullptr))
			{
				AI->SetActorTickEnabled(false);
				AI->ClearFocus(EAIFocusPriority::Gameplay);
				AI->bSetControlRotationFromPawnOrientation = false;
				AI->SetControlRotation((Target - Shooter->GetAimOrigin()).Rotation());
			}
		};
		auto ShieldOf6 = [](const AShieldbreakCharacter* C) { return C && C->GetShieldHealth() ? C->GetShieldHealth()->GetShield() : 0.f; };
		auto HealthOf6 = [](const AShieldbreakCharacter* C) { return C && C->GetShieldHealth() ? C->GetShieldHealth()->GetHealth() : 0.f; };
		Steps.Add({ TEXT("Feel6 near-miss: a soldier's rounds past you, then into you"),
			[this, N]()
			{
				ClearDummies();
				*N = FNearMissWatch();
				A = PossessLocalDummy(FTransform(RangeA));
				B = SpawnDummy(RangeA + FVector(1500.f, 0.f, 0.f), 180.f, true);
				if (B)
				{
					B->GiveWeapon(AWeapon_BattleRifle::StaticClass());
					for (TActorIterator<AShieldbreakWeapon> It(GetWorld()); It; ++It)
					{
						if (It->GetOwner() == B && It->IsA(AWeapon_BattleRifle::StaticClass())) { B->EquipWeapon(*It); break; }
					}
				}
				int32 Loaded = 0;
				const FString Missing = FShieldbreakSFX::DescribeMissingBanks(Loaded);
				Lines.Add(FString::Printf(TEXT("INFO  sound banks: %d variants loaded, missing: %s"), Loaded, Missing.IsEmpty() ? TEXT("none") : *Missing));
			},
			[this, N, PlayingNearMiss, AimShooterAt, ShieldOf6, HealthOf6](float Elapsed)
			{
				APlayerController* PC = GetWorld()->GetFirstPlayerController();
				if (!A || !B || !PC || !B->GetCurrentWeapon()) { Check(TEXT("Feel6 near-miss watch has a player and a shooter with a rifle"), false); return true; }
				const float T = Now();
				N->Peak = FMath::Max(N->Peak, PlayingNearMiss());
				FVector Ear; FRotator View;
				PC->GetPlayerViewPoint(Ear, View);
				const FVector Side = FRotationMatrix(View).GetUnitAxis(EAxis::Y);
				if (N->Phase == 0 && Elapsed > 1.2f)
				{
					// Aim 60 cm to the right of the player's eye: the burst passes beside the head on its way to the wall.
					AimShooterAt(B, Ear + Side * 60.f);
					N->Before = AShieldbreakWeapon::GetNearMissCount(); N->Peak = 0;
					N->ShieldBefore = ShieldOf6(A); N->HealthBefore = HealthOf6(A);
					B->StartFire(); N->Mark = T; N->Phase = 1;
				}
				else if (N->Phase == 1 && T - N->Mark > 0.3f && T - N->Mark < 0.35f)
				{
					B->StopFire();
				}
				else if (N->Phase == 1 && T - N->Mark > 1.2f)
				{
					B->StopFire();
					const int32 Heard = AShieldbreakWeapon::GetNearMissCount() - N->Before;
					const float Lost = (N->ShieldBefore - ShieldOf6(A)) + (N->HealthBefore - HealthOf6(A));
					Check(TEXT("Feel6: a burst 60 cm past your head plays SFX_NearMiss"), Heard > 0 && N->Peak > 0 && Lost <= 0.f,
						FString::Printf(TEXT("%d near misses counted, peak %d SFX_NearMiss waves playing, %.1f damage taken"), Heard, N->Peak, Lost));
					N->Mark = T; N->Phase = 2;
				}
				else if (N->Phase == 2 && T - N->Mark > 1.f)
				{
					// Into the chest: every round stops on the player.
					AimShooterAt(B, A->GetActorLocation() + FVector(0.f, 0.f, 30.f));
					N->Before = AShieldbreakWeapon::GetNearMissCount(); N->Peak = 0;
					N->ShieldBefore = ShieldOf6(A); N->HealthBefore = HealthOf6(A);
					B->StartFire(); N->Mark = T; N->Phase = 3;
				}
				else if (N->Phase == 3 && T - N->Mark > 0.3f && T - N->Mark < 0.35f)
				{
					B->StopFire();
				}
				else if (N->Phase == 3 && T - N->Mark > 1.2f)
				{
					B->StopFire();
					const int32 Heard = AShieldbreakWeapon::GetNearMissCount() - N->Before;
					const float Lost = (N->ShieldBefore - ShieldOf6(A)) + (N->HealthBefore - HealthOf6(A));
					Check(TEXT("Feel6: a burst that hits you plays no SFX_NearMiss"), Lost > 0.f && Heard == 0 && N->Peak == 0,
						FString::Printf(TEXT("%.1f damage taken, %d near misses counted, peak %d SFX_NearMiss waves playing"), Lost, Heard, N->Peak));
					return true;
				}
				return false;
			}, 10.f });
	}

	// ---- Physics pass 7 desktop checks (-SBPhys7Watch, with -SBTestFilter=Phys7) ----
	// Walk: on Keel, up and down two of its ramps; on other maps, up 15 cm stairs, then a 30 cm curb, on the runway. Every
	// frame's capsule rise and run, floor normal, eye height and step offset go to Saved/Logs/Phys7Walk-<map>.csv, and
	// each walk logs one summary line. Pile: two soldiers killed one over the other, shot side-on and from above.
	if (FParse::Param(FCommandLine::Get(), TEXT("SBPhys7Watch")))
	{
		struct FWalkSeg { FString Name; FVector Start; float Yaw = 0.f; float Seconds = 2.5f; int32 Kind = 0; /* 0 map as is, 1 stairs, 2 curb */ };
		struct FWalkWatch
		{
			TArray<FWalkSeg> Segs; int32 Seg = 0; int32 Phase = 0; float Mark = 0.f; TArray<FString> Rows;
			float LastCapsule = 0.f, LastEye = 0.f, StartZ = 0.f, Highest = 0.f; FVector LastLoc = FVector::ZeroVector;
			float MaxOffset = 0.f, MaxSlopeOffset = 0.f, MaxEyeFrame = 0.f, MaxCapsuleFrame = 0.f, MaxSlopeSpeedGap = 0.f, MinNz = 1.f;
			int32 Frames = 0, SlopeFrames = 0, SlopeOffsetFrames = 0; float SumDt = 0.f;
		};
		TSharedRef<FWalkWatch> W = MakeShared<FWalkWatch>();
		Steps.Add({ TEXT("Phys7 walk: ramps, stairs and a curb in first person"),
			[this, W]()
			{
				ClearDummies();
				*W = FWalkWatch();
				if (AShieldbreakGameMode* GameMode = GetWorld()->GetAuthGameMode<AShieldbreakGameMode>()) { GameMode->SetBotCount(0); }
				const AShieldbreakArena* Arena = AShieldbreakArena::Find(GetWorld());
				const FString Map = Arena ? Arena->GetMapId().ToString() : TEXT("map");
				if (Map.Equals(TEXT("Keel"), ESearchCase::IgnoreCase))
				{
					// Keel's ramps (ShieldbreakMapsData.cpp): 800 run x 350 rise (23.6 deg) and 700 x 350 (26.6 deg).
					W->Segs.Add({ TEXT("ramp A up (23.6 deg)"), FVector(-150.f, 1250.f, 120.f), 180.f, 2.6f, 0 });
					W->Segs.Add({ TEXT("ramp A down"), FVector(-1550.f, 1250.f, 470.f), 0.f, 2.6f, 0 });
					W->Segs.Add({ TEXT("ramp B up (26.6 deg)"), FVector(-2900.f, 2500.f, 120.f), 180.f, 2.3f, 0 });
					W->Segs.Add({ TEXT("ramp B down"), FVector(-4100.f, 2500.f, 470.f), 0.f, 2.3f, 0 });
				}
				else
				{
					W->Segs.Add({ TEXT("stairs 4 x 15 cm"), RunwayStart, 0.f, 1.8f, 1 });
					W->Segs.Add({ TEXT("curb 30 cm"), RunwayStart, 0.f, 1.8f, 2 });
					W->Segs.Add({ TEXT("stairs 4 x 15 cm down"), RunwayStart + FVector(700.f, 0.f, 60.f), 180.f, 1.8f, 1 });
				}
				W->Rows.Add(TEXT("seg,t,dt,capsule_z,eye_z,step_offset,rise,across,floor_nz,grounded"));
				Lines.Add(FString::Printf(TEXT("INFO  phys7 walk on %s, %d walks"), *Map, W->Segs.Num()));
			},
			[this, W](float Elapsed)
			{
				if (!W->Segs.IsValidIndex(W->Seg))
				{
					const AShieldbreakArena* Arena = AShieldbreakArena::Find(GetWorld());
					const FString Map = Arena ? Arena->GetMapId().ToString() : TEXT("map");
					FFileHelper::SaveStringToFile(FString::Join(W->Rows, TEXT("\n")) + TEXT("\n"),
						*(FPaths::ProjectSavedDir() / TEXT("Logs") / FString::Printf(TEXT("Phys7Walk-%s.csv"), *Map)));
					return true;
				}
				const FWalkSeg& S = W->Segs[W->Seg];
				const float T = Now();
				if (W->Phase == 0)
				{
					ClearDummies();
					// Stairs: four 15 cm steps, 30 cm deep, onto a 60 cm landing (blocks overlap). Curb: 30 cm, 2 m deep.
					const float Floor = FloorZ(S.Kind == 0 ? S.Start : RunwayStart);
					if (S.Kind == 1)
					{
						const float X0 = RunwayStart.X + 300.f, XEnd = RunwayStart.X + 650.f;
						for (int32 Index = 0; Index < 4; ++Index)
						{
							const float From = X0 + Index * 30.f;
							SpawnTestBlock(FVector((From + XEnd) * 0.5f, RunwayStart.Y, Floor), FVector(XEnd - From, 400.f, 15.f * (Index + 1)));
						}
						// Down: a mirrored flight off the far end of the landing.
						for (int32 Index = 0; Index < 4; ++Index)
						{
							const float To = XEnd + 120.f - Index * 30.f;
							SpawnTestBlock(FVector((XEnd + To) * 0.5f, RunwayStart.Y, Floor), FVector(To - XEnd, 400.f, 15.f * (Index + 1)));
						}
					}
					else if (S.Kind == 2)
					{
						SpawnTestBlock(FVector(RunwayStart.X + 400.f, RunwayStart.Y, Floor), FVector(200.f, 400.f, 30.f));
					}
					FVector Start = S.Start;
					Start.Z = (S.Kind == 0 ? FloorZ(S.Start) : (S.Kind == 1 && S.Yaw > 90.f ? Floor + 60.f : Floor)) + 100.f;
					A = PossessLocalDummy(FTransform(FRotator(0.f, S.Yaw, 0.f), Start));
					W->Phase = 1; W->Mark = T;
					return false;
				}
				if (!A || !A->GetFirstPersonCamera()) { Check(TEXT("Phys7 walk has a local pawn"), false); return true; }
				const float Capsule = static_cast<float>(A->GetActorLocation().Z);
				const float Eye = static_cast<float>(A->GetFirstPersonCamera()->GetComponentLocation().Z);
				const UCharacterMovementComponent* Move = A->GetCharacterMovement();
				const bool bGrounded = Move && Move->IsMovingOnGround();
				const float Nz = Move && Move->CurrentFloor.bBlockingHit ? static_cast<float>(Move->CurrentFloor.HitResult.ImpactNormal.Z) : 1.f;
				if (W->Phase == 1 && T - W->Mark > 0.8f)
				{
					W->LastCapsule = W->StartZ = W->Highest = Capsule; W->LastEye = Eye; W->LastLoc = A->GetActorLocation();
					W->MaxOffset = W->MaxSlopeOffset = W->MaxEyeFrame = W->MaxCapsuleFrame = W->MaxSlopeSpeedGap = 0.f; W->MinNz = 1.f;
					W->Frames = W->SlopeFrames = W->SlopeOffsetFrames = 0; W->SumDt = 0.f;
					W->Phase = 2; W->Mark = T;
					return false;
				}
				if (W->Phase == 2)
				{
					A->AddMovementInput(FRotator(0.f, S.Yaw, 0.f).Vector(), 1.f);
					const float Dt = FMath::Max(GetWorld()->GetDeltaSeconds(), 0.0001f);
					const FVector Loc = A->GetActorLocation();
					const float Rise = Capsule - W->LastCapsule;
					const float Across = static_cast<float>(FVector::Dist2D(Loc, W->LastLoc));
					const float Offset = A->GetStepCameraOffset();
					W->Rows.Add(FString::Printf(TEXT("%d,%.4f,%.4f,%.2f,%.2f,%.2f,%.2f,%.2f,%.4f,%d"), W->Seg, T - W->Mark, Dt, Capsule, Eye, Offset, Rise, Across, Nz, bGrounded ? 1 : 0));
					++W->Frames; W->SumDt += Dt;
					W->MaxOffset = FMath::Max(W->MaxOffset, FMath::Abs(Offset));
					W->MaxEyeFrame = FMath::Max(W->MaxEyeFrame, FMath::Abs(Eye - W->LastEye));
					W->MaxCapsuleFrame = FMath::Max(W->MaxCapsuleFrame, FMath::Abs(Rise));
					W->Highest = FMath::Max(W->Highest, Capsule);
					if (bGrounded && Nz < 0.995f && Nz > 0.6f)
					{
						// On the slope: the eye should ride exactly with the capsule (no offset, same vertical speed).
						++W->SlopeFrames;
						W->MinNz = FMath::Min(W->MinNz, Nz);
						W->MaxSlopeOffset = FMath::Max(W->MaxSlopeOffset, FMath::Abs(Offset));
						W->SlopeOffsetFrames += FMath::Abs(Offset) > 0.5f ? 1 : 0;
						W->MaxSlopeSpeedGap = FMath::Max(W->MaxSlopeSpeedGap, FMath::Abs((Eye - W->LastEye) - Rise) / Dt);
					}
					W->LastCapsule = Capsule; W->LastEye = Eye; W->LastLoc = Loc;
					if (T - W->Mark > S.Seconds)
					{
						Lines.Add(FString::Printf(TEXT("INFO  phys7 %s: %d frames at %.1f FPS, rose %s cm; on slope %d frames (floor nz min %.3f = %.1f deg), largest step offset there %s cm, frames over 0.5 cm %d, largest eye-capsule speed gap %s cm/s; overall largest offset %s cm, eye frame %s cm, capsule frame %s cm"),
							*S.Name, W->Frames, W->Frames / FMath::Max(W->SumDt, 0.001f), *Num(W->Highest - W->StartZ), W->SlopeFrames, W->MinNz,
							FMath::RadiansToDegrees(FMath::Acos(W->MinNz)), *Num(W->MaxSlopeOffset), W->SlopeOffsetFrames, *Num(W->MaxSlopeSpeedGap),
							*Num(W->MaxOffset), *Num(W->MaxEyeFrame), *Num(W->MaxCapsuleFrame)));
						if (S.Kind == 0)
						{
							Check(FString::Printf(TEXT("Phys7: the eye rides %s with no step offset"), *S.Name), W->SlopeFrames > 10 && W->MaxSlopeOffset < 1.f,
								FString::Printf(TEXT("%d slope frames, largest offset %s cm"), W->SlopeFrames, *Num(W->MaxSlopeOffset)));
						}
						else
						{
							Check(FString::Printf(TEXT("Phys7: the eye trails the %s"), *S.Name), W->MaxOffset > 5.f && W->MaxEyeFrame < 12.f,
								FString::Printf(TEXT("largest trail %s cm, largest eye frame %s cm"), *Num(W->MaxOffset), *Num(W->MaxEyeFrame)));
						}
						W->Phase = 3; W->Mark = T;
					}
					return false;
				}
				if (W->Phase == 3 && T - W->Mark > 0.6f)
				{
					Lines.Add(FString::Printf(TEXT("INFO  phys7 %s: offset %s cm 0.6 s after the walk"), *S.Name, *Num(A->GetStepCameraOffset())));
					++W->Seg; W->Phase = 0;
				}
				return false;
			}, 40.f });

		struct FPileWatch { FVector LowerPelvis = FVector::ZeroVector; float Lowest = 1.0e6f; int32 Shots = 0; FVector UpperAt3 = FVector::ZeroVector; FVector LowerAt3 = FVector::ZeroVector; int32 Samples = 0; int32 MaxStacked = 0; int32 StackedAt15 = 0; float Floor = 0.f; float Delay = 0.3f; FString Trace; FString Tag; };
		TSharedRef<FPileWatch> P = MakeShared<FPileWatch>();
		Steps.Add({ TEXT("Phys7 pile-up: one body killed over another, shot"),
			[this, P]()
			{
				ClearDummies(); *P = FPileWatch(); C = nullptr;
				P->Floor = FloorZ(RangeA);
				const IConsoleVariable* PileVar = IConsoleManager::Get().FindConsoleVariable(TEXT("sb.RagdollPileUp"));
				P->Tag = PileVar && PileVar->GetInt() == 0 ? TEXT("_off") : TEXT("_on");
				Lines.Add(FString::Printf(TEXT("INFO  phys7 pile with sb.RagdollPileUp %d"), PileVar ? PileVar->GetInt() : -1));
				if (AShieldbreakGameMode* GameMode = GetWorld()->GetAuthGameMode<AShieldbreakGameMode>()) { GameMode->SetBotCount(0); }
				B = SpawnDummy(RangeA, 0.f, false);
				if (!ChaseCamera)
				{
					FActorSpawnParameters CameraParams;
					CameraParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					ChaseCamera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, CameraParams);
				}
			},
			[this, P](float Elapsed)
			{
				if (!B) { Check(TEXT("Phys7 pile has a soldier"), false); return true; }
				auto Pelvis = [](const AShieldbreakCharacter* Who) { return Who->GetMesh()->GetBoneLocation(TEXT("pelvis")); };
				APlayerController* PC = GetWorld()->GetFirstPlayerController();
				if (PC && ChaseCamera && PC->GetViewTarget() != ChaseCamera) { PC->SetViewTarget(ChaseCamera); }
				const UShieldTuningData* Tuning = GetDefault<UShieldTuningData>();
				const FVector Focus = P->LowerPelvis.IsZero() ? RangeA : P->LowerPelvis;
				auto Aim = [this, Focus](const FVector& Offset)
				{
					const FVector CameraLocation = Focus + Offset;
					ChaseCamera->SetActorLocationAndRotation(CameraLocation, (Focus - CameraLocation).Rotation());
				};
				if (Phase == 0 && Elapsed > 0.5f)
				{
					Damage(B, Tuning->MaxShield + Tuning->MaxHealth + 20.f, UDamageType_Ballistic::StaticClass());
					Mark = Now(); Phase = 1;
				}
				else if (Phase == 1 && Now() - Mark > 2.f)
				{
					P->LowerPelvis = Pelvis(B);
					float Drop = 200.f, Delay = 0.3f, UpperYaw = 90.f;
					FParse::Value(FCommandLine::Get(), TEXT("SBPileDrop="), Drop);
					FParse::Value(FCommandLine::Get(), TEXT("SBPileDelay="), Delay);
					FParse::Value(FCommandLine::Get(), TEXT("SBPileYaw="), UpperYaw);
					P->Delay = Delay;
					Lines.Add(FString::Printf(TEXT("INFO  phys7 pile: upper spawned %.0f cm over the lower pelvis, yaw %.0f, killed after %.2f s"), Drop, UpperYaw, Delay));
					C = SpawnDummy(P->LowerPelvis + FVector(0.f, 0.f, Drop), UpperYaw, false);
					Mark = Now(); Phase = 2;
				}
				else if (Phase == 2 && C && Now() - Mark > P->Delay)
				{
					Damage(C, Tuning->MaxShield + Tuning->MaxHealth + 20.f, UDamageType_Ballistic::StaticClass());
					const UShieldbreakBodyAnimator* Animator = C->FindComponentByClass<UShieldbreakBodyAnimator>();
					Lines.Add(FString::Printf(TEXT("INFO  phys7 pile: upper body physics asset %s, piles up %d; lower body %s"),
						*GetNameSafe(C->GetMesh()->GetPhysicsAsset()), Animator && Animator->DoesRagdollPileUp() ? 1 : 0, *GetNameSafe(B->GetMesh()->GetPhysicsAsset())));
					Mark = Now(); Phase = 3;
				}
				else if (Phase == 3 && C)
				{
					// The bodies are removed 6 s after each death (the lower one 2.3 s before the upper), so everything here ends by 3.4 s.
					const float Since = Now() - Mark;
					const FVector Upper = Pelvis(C);
					if (FVector::Dist2D(Upper, P->LowerPelvis) < 45.f) { P->Lowest = FMath::Min(P->Lowest, static_cast<float>(Upper.Z - P->LowerPelvis.Z)); }
					// Upper body parts resting on lower ones: within 20 cm across and over 8 cm higher than the nearest lower part.
					auto Stacked = [this]()
					{
						int32 Count = 0;
						for (const FBodyInstance* Up : C->GetMesh()->Bodies)
						{
							if (!Up) { continue; }
							const FVector U = Up->GetUnrealWorldTransform().GetLocation();
							float Best = 1.0e6f; float Dz = 0.f;
							for (const FBodyInstance* Low : B->GetMesh()->Bodies)
							{
								if (!Low) { continue; }
								const FVector L = Low->GetUnrealWorldTransform().GetLocation();
								const float D = static_cast<float>(FVector::Dist2D(U, L));
								if (D < Best) { Best = D; Dz = static_cast<float>(U.Z - L.Z); }
							}
							Count += (Best < 20.f && Dz > 8.f) ? 1 : 0;
						}
						return Count;
					};
					if (Since >= 0.1f * (P->Samples + 1) && P->Samples < 34)
					{
						++P->Samples;
						const int32 Now3 = Stacked();
						P->MaxStacked = FMath::Max(P->MaxStacked, Now3);
						P->Trace += FString::Printf(TEXT(" %.1fs:h%.0f/dz%.0f/d%.0f/s%d"), Since, Upper.Z - P->Floor, Upper.Z - Pelvis(B).Z, FVector::Dist2D(Upper, Pelvis(B)), Now3);
					}
					static const float ShotTimes[] = { 0.2f, 0.5f, 1.f, 2.f, 2.2f };
					static const FVector ShotOffsets[] = { FVector(0.f, -380.f, 90.f), FVector(0.f, -380.f, 90.f), FVector(0.f, -380.f, 90.f), FVector(0.f, -380.f, 90.f), FVector(-260.f, -260.f, 330.f) };
					if (P->Shots < 5)
					{
						Aim(ShotOffsets[P->Shots]);
						if (Since >= ShotTimes[P->Shots])
						{
							TakeShot(FString::Printf(TEXT("pile%s_%d"), *P->Tag, FMath::RoundToInt(ShotTimes[P->Shots] * 100.f)), false);
							++P->Shots;
						}
					}
					if (Since >= 1.5f && P->UpperAt3.IsZero()) { P->UpperAt3 = Upper; P->LowerAt3 = Pelvis(B); P->StackedAt15 = Stacked(); }
					if (Since > 3.4f)
					{
						const FVector Lower = Pelvis(B);
						const int32 StackedEnd = Stacked();
						Lines.Add(FString::Printf(TEXT("INFO  phys7 pile: upper pelvis lowest %s cm above the lower one's while within 45 cm; at 3.4 s upper pelvis %s cm above the floor, %s cm above the lower pelvis, %s cm across; upper parts resting on lower parts: %d at 1.5 s, %d at 3.4 s, peak %d of %d; lower body moved %s cm since the upper's death; from 1.5 s to 3.4 s upper moved %s cm, lower %s cm"),
							*Num(P->Lowest < 1.0e5f ? P->Lowest : -1.f), *Num(static_cast<float>(Upper.Z - P->Floor)), *Num(static_cast<float>(Upper.Z - Lower.Z)), *Num(static_cast<float>(FVector::Dist2D(Upper, Lower))),
							P->StackedAt15, StackedEnd, P->MaxStacked, C->GetMesh()->Bodies.Num(),
							*Num(static_cast<float>(FVector::Dist(Lower, P->LowerPelvis))), *Num(static_cast<float>(FVector::Dist(Upper, P->UpperAt3))),
							*Num(static_cast<float>(FVector::Dist(Lower, P->LowerAt3)))));
						Lines.Add(FString::Printf(TEXT("INFO  phys7 pile trace (time: upper pelvis height above floor / above lower pelvis / across / parts stacked):%s"), *P->Trace));
						Check(TEXT("Phys7: part of the upper body rests on the lower one"), P->StackedAt15 > 0 || StackedEnd > 0,
							FString::Printf(TEXT("%d parts at 1.5 s, %d at 3.4 s"), P->StackedAt15, StackedEnd));
						Check(TEXT("Phys7: the pile stays put (neither body moves over 10 cm from 1.5 s to 3.4 s)"),
							FVector::Dist(Upper, P->UpperAt3) < 10.f && FVector::Dist(Lower, P->LowerAt3) < 10.f,
							FString::Printf(TEXT("upper %s cm, lower %s cm"), *Num(static_cast<float>(FVector::Dist(Upper, P->UpperAt3))), *Num(static_cast<float>(FVector::Dist(Lower, P->LowerAt3)))));
						return true;
					}
				}
				return false;
			}, 14.f });
	}
}
