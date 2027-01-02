// Keel's artifacts (-SBTestFilter=artifacts on ?Map=Keel): require each mesh and its visual-only instance set,
// then check clearance over a jumping player. The same again for the loop 3 set. With -SBNoKeelArtifacts require zero
// components of either set, with -SBNoKeelLoop3Artifacts zero of the loop 3 set.
// -SBArtifactShots adds one screenshot per camera in ShieldbreakKeelArtifacts::Cameras. The same cameras run with
// -SBNoKeelArtifacts for the "before" set (-SBShotTag=<name> names the files, -SBCleanShots hides the HUD).

#include "Test/ShieldbreakSelfTest.h"

#include "Camera/CameraActor.h"
#include "CollisionQueryParams.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/ShieldbreakArena.h"
#include "Game/ShieldbreakGameMode.h"
#include "Game/ShieldbreakKeelArtifacts.h"
#include "Game/ShieldbreakKeelLoop3Artifacts.h"
#include "Game/ShieldbreakObjectives.h"
#include "Game/ShieldbreakTeams.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Math/BoxSphereBounds.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Player/ShieldbreakCharacter.h"
#include "Player/ShieldbreakPlayerState.h"
#include "Visuals/ShieldbreakArt.h"

namespace ShieldbreakKeelArtifactStepsPrivate
{
	/** One instanced component the map should have built. */
	struct FExpected
	{
		FString Component;
		FString Mesh;
		TArray<FTransform> At;
		TArray<FBox> Volumes;
	};

	TArray<FExpected> Loop2()
	{
		TArray<FExpected> Out;
		for (const ShieldbreakKeelArtifacts::FPiece& Piece : ShieldbreakKeelArtifacts::Pieces())
		{
			Out.Add({ FString::Printf(TEXT("KeelArtifact_%s"), Piece.Name), FString::Printf(TEXT("SM_SB_Kit_KeelArtifact_%s"), Piece.Name),
				Piece.At, Piece.Volumes });
		}
		return Out;
	}

	/** The team pieces have one component per half of the map. */
	TArray<FExpected> Loop3(uint32 LayoutFlags)
	{
		TArray<FExpected> Out;
		for (const ShieldbreakKeelLoop3Artifacts::FPiece& Piece : ShieldbreakKeelLoop3Artifacts::Pieces())
		{
			for (int32 Team = 0; Team < (Piece.bTeam ? 2 : 1); ++Team)
			{
				const TCHAR* Half = !Piece.bTeam ? TEXT("") : Team == 0 ? TEXT("_White") : TEXT("_Black");
				FExpected Set{ FString::Printf(TEXT("KeelLoop3_%s%s"), Piece.Name, Half), FString::Printf(TEXT("SM_SB_Kit_KeelLoop3_%s"), Piece.Name),
					{}, Piece.Volumes };
				for (const FTransform& Where : Piece.At)
				{
					if ((!Piece.bTeam || (Where.GetLocation().X < 0.0) == (Team == 0)) && ShieldbreakKeelLoop3Artifacts::IsPlaced(Where, LayoutFlags))
					{
						Set.At.Add(Where);
					}
				}
				Out.Add(MoveTemp(Set));
			}
		}
		return Out;
	}

	bool HasNonzeroBounds(const FBoxSphereBounds& Bounds)
	{
		return !Bounds.ContainsNaN() && Bounds.BoxExtent.GetMin() > 0.0 && Bounds.SphereRadius > 0.0;
	}
}

void AShieldbreakSelfTest::BuildKeelArtifactSteps(const AShieldbreakArena* Arena)
{
	using namespace ShieldbreakKeelArtifactStepsPrivate;
	if (!Arena || Arena->GetMapId() != FName(TEXT("Keel")))
	{
		return;
	}
	// Prefix also marks the meshes (SM_SB_Kit_<Prefix>), so a component that lost its mesh or its name still counts.
	auto AddSetStep = [this, Arena](const FString& Label, const FString& Prefix, const TArray<FExpected>& Expected, bool bOff)
	{
		Steps.Add({ Label + TEXT(": visual only and out of reach"),
			nullptr,
			[this, Arena, Label, Prefix, Expected, bOff](float Elapsed)
			{
				if (Elapsed < 0.5f)
				{
					return false;
				}

				TArray<UStaticMeshComponent*> Components;
				Arena->GetComponents(Components);
				Components.RemoveAll([&Prefix](const UStaticMeshComponent* Component)
				{
					const UStaticMesh* Mesh = Component->GetStaticMesh();
					return !Component->GetName().StartsWith(Prefix) && !(Mesh && Mesh->GetName().StartsWith(TEXT("SM_SB_Kit_") + Prefix));
				});
				if (bOff)
				{
					Check(Label + TEXT(" are left out when turned off"), Components.IsEmpty(),
						FString::Printf(TEXT("%d artifact components found"), Components.Num()));
					return true;
				}

				TArray<FString> Problems;
				for (const FExpected& Item : Expected)
				{
					const FString MeshPath = FString::Printf(TEXT("/Game/Shieldbreak/Art/MapKit/%s.%s"), *Item.Mesh, *Item.Mesh);
					UStaticMesh* Mesh = ShieldbreakArt::Load<UStaticMesh>(*MeshPath);
					if (!Mesh || Mesh->GetPathName() != MeshPath)
					{
						Problems.AddUnique(FString::Printf(TEXT("could not load %s"), *MeshPath));
						continue;
					}
					if (Mesh->GetNumLODs() <= 0 || Mesh->GetNumTriangles(0) <= 0 || !HasNonzeroBounds(Mesh->GetBounds()))
					{
						Problems.AddUnique(FString::Printf(TEXT("%s has empty mesh geometry or bounds"), *Item.Mesh));
						continue;
					}

					const FName ComponentName(*Item.Component);
					UStaticMeshComponent* const* Match = Components.FindByPredicate([ComponentName](const UStaticMeshComponent* Component)
					{
						return Component->GetFName() == ComponentName;
					});
					const UInstancedStaticMeshComponent* Set = Match ? Cast<UInstancedStaticMeshComponent>(*Match) : nullptr;
					if (!Set || !Set->IsRegistered() || Set->GetStaticMesh() != Mesh)
					{
						Problems.Add(FString::Printf(TEXT("%s has no registered instance set using its mesh"), *Item.Component));
						continue;
					}
					if (Set->GetInstanceCount() != Item.At.Num() || !HasNonzeroBounds(Set->Bounds)
						|| Set->GetCollisionEnabled() != ECollisionEnabled::NoCollision || Set->CastShadow
						|| Set->CanEverAffectNavigation() || Set->bAffectDistanceFieldLighting)
					{
						Problems.Add(FString::Printf(TEXT("%s has wrong instance count, bounds or visual-only settings"), *Item.Component));
					}
				}
				Check(Label + TEXT(" have their expected meshes and visual-only instance sets"),
					Problems.IsEmpty() && Components.Num() == Expected.Num(),
					FString::Printf(TEXT("%d/%d artifact components%s%s"), Components.Num(), Expected.Num(),
						Problems.IsEmpty() ? TEXT("") : TEXT("; "), *FString::Join(Problems, TEXT("; "))));

				// Jump height 258 cm (900 cm/s at 1.6 g) plus a 184 cm soldier. Tools/check_keel_artifacts.py and
				// check_keel_loop3_artifacts.py hold floors to the higher Power Jump; here anything solid counts, low cover included.
				constexpr double Reach = 442.0;
				// Just inside the volume: a wall piece's back lies exactly on its wall, and a trace down that plane could go either way.
				constexpr double Inset = 2.0;
				const FTransform ToWorld = Arena->GetActorTransform() * FTransform(FVector(0.0, 0.0, Arena->GetLayout().FloorZ));
				const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
				const FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakKeelArtifacts), false);
				TArray<FString> Low;
				double Least = TNumericLimits<double>::Max();
				for (const FExpected& Item : Expected)
				{
					for (const FTransform& Where : Item.At)
					{
						for (const FBox& Volume : Item.Volumes)
						{
							// Straight down from the underside, every 60 cm or less.
							const FVector Size = Volume.GetSize() - FVector(2.0 * Inset, 2.0 * Inset, 0.0);
							const int32 CountX = FMath::CeilToInt32(Size.X / 60.0), CountY = FMath::CeilToInt32(Size.Y / 60.0);
							for (int32 IX = 0; IX <= CountX; ++IX)
							{
								for (int32 IY = 0; IY <= CountY; ++IY)
								{
									const FVector Local(Volume.Min.X + Inset + Size.X * IX / CountX, Volume.Min.Y + Inset + Size.Y * IY / CountY, Volume.Min.Z);
									const FVector From = (Where * ToWorld).TransformPosition(Local);
									FHitResult Hit;
									if (!GetWorld()->LineTraceSingleByObjectType(Hit, From, From - FVector(0.0, 0.0, 2000.0), Solid, Params) || Hit.bStartPenetrating)
									{
										continue;   // over nothing, or a corner sunk into the pillar or wall it is mounted on
									}
									const double Drop = From.Z - Hit.ImpactPoint.Z;
									Least = FMath::Min(Least, Drop);
									if (Drop < Reach)
									{
										Low.AddUnique(FString::Printf(TEXT("%s at (%.0f, %.0f): %.0f cm"), *Item.Component, From.X, From.Y, Drop));
									}
								}
							}
						}
					}
				}
				Check(Label + TEXT(" clear a jumping player's head"), Low.IsEmpty() && Least < 2000.0,
					FString::Printf(TEXT("least drop %.0f cm, needs %.0f%s%s"), Least, Reach,
						Low.IsEmpty() ? TEXT("") : TEXT("; "), *FString::Join(Low, TEXT("; "))));
				return true;
			}, 10.f });
	};
	// The loop 3 set is built with the loop 2 set, so turning that off removes both.
	const bool bAllOff = FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelArtifacts"));
	AddSetStep(TEXT("Keel artifacts"), TEXT("KeelArtifact_"), Loop2(), bAllOff);
	AddSetStep(TEXT("Keel loop 3 artifacts"), TEXT("KeelLoop3_"), Loop3(Arena->GetKeelLayoutFlags()),
		bAllOff || FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelLoop3Artifacts")));

	// The generic -SBShots path bypasses the map steps. These cameras keep a living local pawn
	// for DrawObjectives and use -SBNoHelp to keep the HUD visible without the controls overlay.
	if (FParse::Param(FCommandLine::Get(), TEXT("SBKeelModeShots")))
	{
		using namespace ShieldbreakTeams;
		const AShieldbreakGameMode* GameMode = GetWorld()->GetAuthGameMode<AShieldbreakGameMode>();
		auto AddModeShot = [this, Arena](const TCHAR* ShotName, bool bHill, uint8 Team)
		{
			Steps.Add({ FString::Printf(TEXT("KeelModeShot: %s"), ShotName),
				[this, Arena, bHill, Team]()
				{
					ClearDummies();
					APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
					if (!Viewer || Arena->GetSpawnTransforms().IsEmpty())
					{
						return;
					}
					A = PossessLocalDummy(Arena->GetSpawnTransforms()[0]);
					if (AShieldbreakPlayerState* State = Viewer->GetPlayerState<AShieldbreakPlayerState>())
					{
						State->SetTeamId(Red);
						State->SetPlayerColor(GetTeamColor(Red));
					}
					if (!ChaseCamera)
					{
						FActorSpawnParameters Params;
						Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
						ChaseCamera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, Params);
					}
					if (!A || !ChaseCamera)
					{
						return;
					}

					FVector Eye, Target;
					if (bHill)
					{
						TActorIterator<AShieldbreakHill> Hill(GetWorld());
						if (!Hill)
						{
							return;
						}
						const FVector Center = Hill->GetActorLocation();
						Target = Center - FVector(0, 0, 140);
						Eye = Center + FVector(0, -760, 420);
						if (Team < NumTeams)
						{
							B = SpawnTeamDummy(Center + FVector(0, 0, 60), -90.f, Team);
						}
					}
					else
					{
						TActorIterator<AShieldbreakCarriable> Flag(GetWorld());
						for (; Flag; ++Flag)
						{
							if (Flag->GetKind() == EShieldbreakCarriableKind::Flag && Flag->GetTeam() == Team && Flag->IsAtHome())
							{
								break;
							}
						}
						if (!Flag)
						{
							return;
						}
						const FVector Home = Flag->GetActorLocation();
						Target = Home + FVector(0, 25, 45);
						Eye = Home + FVector(Team == Red ? 380 : -380, -200, 200);
					}
					ChaseCamera->SetActorLocationAndRotation(Eye, (Target - Eye).Rotation());
					Viewer->SetViewTarget(ChaseCamera);
					Phase = 1;
				},
				[this, Name = FString(ShotName), bHill, Team](float Elapsed)
				{
					if (Phase < 2 && Elapsed > 3.f)
					{
						const APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
						const AHUD* HUD = Viewer ? Viewer->GetHUD() : nullptr;
						bool bReady = Phase == 1 && A && A->IsAlive() && HUD && HUD->bShowHUD
							&& Viewer->GetPawn() == A && Viewer->GetViewTarget() == ChaseCamera;
						if (bHill)
						{
							TActorIterator<AShieldbreakHill> Hill(GetWorld());
							bReady &= Hill && Hill->GetControllingTeam() == Team;
						}
						Check(TEXT("Keel mode shot has its expected objective state, camera and HUD: ") + Name, bReady);
						if (bReady)
						{
							TakeShot(Name, true);
						}
						Phase = 2;
					}
					return Elapsed > 4.f;
				}, 10.f });
		};
		if (GameMode && GameMode->GetGameType() == EShieldbreakGameType::KingOfTheHill)
		{
			AddModeShot(TEXT("hill_amber"), true, NoTeam);
			AddModeShot(TEXT("hill_white"), true, Red);
			AddModeShot(TEXT("hill_black"), true, Blue);
		}
		else if (GameMode && GameMode->GetGameType() == EShieldbreakGameType::CaptureTheFlag)
		{
			AddModeShot(TEXT("flag_white"), false, Red);
			AddModeShot(TEXT("flag_black"), false, Blue);
		}
	}

	if (!FParse::Param(FCommandLine::Get(), TEXT("SBArtifactShots")))
	{
		return;
	}
	for (const ShieldbreakKeelArtifacts::FCamera& View : ShieldbreakKeelArtifacts::Cameras())
	{
		const FTransform Camera((View.LookAt - View.From).Rotation(), View.From + FVector(0.0, 0.0, Arena->GetLayout().FloorZ));
		Steps.Add({ FString::Printf(TEXT("Keel artifacts view %s"), View.Name),
			[this, Arena, Camera]()
			{
				ClearDummies();
				if (!ChaseCamera)
				{
					FActorSpawnParameters CameraParams;
					CameraParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					ChaseCamera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, CameraParams);
				}
				APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
				if (ChaseCamera && Viewer)
				{
					ChaseCamera->SetActorTransform(Camera * Arena->GetActorTransform());
					Viewer->SetViewTarget(ChaseCamera);
					if (AHUD* Overlay = FParse::Param(FCommandLine::Get(), TEXT("SBCleanShots")) ? Viewer->GetHUD() : nullptr) { Overlay->bShowHUD = false; }
				}
			},
			[this, Name = FString(View.Name)](float Elapsed)
			{
				if (Phase == 0 && Elapsed > 2.5f)   // let streaming and exposure settle
				{
					TakeShot(Name, false);
					Phase = 1;
				}
				return Elapsed > 3.5f;
			}, 8.f });
	}
}
