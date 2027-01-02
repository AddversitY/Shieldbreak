// Keel's artifacts (-SBTestFilter=artifacts on ?Map=Keel): require each mesh and its visual-only instance set,
// then check clearance over a jumping player. With -SBNoKeelArtifacts require zero artifact components.
// -SBArtifactShots adds one screenshot per camera in ShieldbreakKeelArtifacts::Cameras. The same cameras run with
// -SBNoKeelArtifacts for the "before" set (-SBShotTag=<name> names the files, -SBCleanShots hides the HUD).

#include "Test/ShieldbreakSelfTest.h"

#include "Camera/CameraActor.h"
#include "CollisionQueryParams.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/ShieldbreakArena.h"
#include "Game/ShieldbreakKeelArtifacts.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Math/BoxSphereBounds.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Visuals/ShieldbreakArt.h"

void AShieldbreakSelfTest::BuildKeelArtifactSteps(const AShieldbreakArena* Arena)
{
	if (!Arena || Arena->GetMapId() != FName(TEXT("Keel")))
	{
		return;
	}
	Steps.Add({ TEXT("Keel artifacts: visual only and out of reach"),
		nullptr,
		[this, Arena](float Elapsed)
		{
			if (Elapsed < 0.5f)
			{
				return false;
			}

			TArray<UStaticMeshComponent*> Components;
			Arena->GetComponents(Components);
			// The component name still identifies an artifact when it has a fallback mesh or no mesh.
			Components.RemoveAll([](const UStaticMeshComponent* Component)
			{
				const UStaticMesh* Mesh = Component->GetStaticMesh();
				return !Component->GetName().StartsWith(TEXT("KeelArtifact_"))
					&& !(Mesh && Mesh->GetName().StartsWith(TEXT("SM_SB_Kit_KeelArtifact_")));
			});
			if (FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelArtifacts")))
			{
				Check(TEXT("Keel artifacts are left out when turned off"), Components.IsEmpty(),
					FString::Printf(TEXT("%d artifact components found"), Components.Num()));
				return true;
			}

			const TArray<ShieldbreakKeelArtifacts::FPiece>& Pieces = ShieldbreakKeelArtifacts::Pieces();
			const auto HasNonzeroBounds = [](const FBoxSphereBounds& Bounds)
			{
				return !Bounds.ContainsNaN() && Bounds.BoxExtent.GetMin() > 0.0 && Bounds.SphereRadius > 0.0;
			};
			TArray<FString> Problems;
			for (const ShieldbreakKeelArtifacts::FPiece& Piece : Pieces)
			{
				const FString MeshName = FString::Printf(TEXT("SM_SB_Kit_KeelArtifact_%s"), Piece.Name);
				const FString MeshPath = FString::Printf(TEXT("/Game/Shieldbreak/Art/MapKit/%s.%s"), *MeshName, *MeshName);
				UStaticMesh* Mesh = ShieldbreakArt::Load<UStaticMesh>(*MeshPath);
				if (!Mesh || Mesh->GetPathName() != MeshPath)
				{
					Problems.Add(FString::Printf(TEXT("could not load %s"), *MeshPath));
					continue;
				}
				if (Mesh->GetNumLODs() <= 0 || Mesh->GetNumTriangles(0) <= 0 || !HasNonzeroBounds(Mesh->GetBounds()))
				{
					Problems.Add(FString::Printf(TEXT("%s has empty mesh geometry or bounds"), Piece.Name));
					continue;
				}

				const FName ComponentName(*FString::Printf(TEXT("KeelArtifact_%s"), Piece.Name));
				UStaticMeshComponent* const* Match = Components.FindByPredicate([ComponentName](const UStaticMeshComponent* Component)
				{
					return Component->GetFName() == ComponentName;
				});
				const UInstancedStaticMeshComponent* Set = Match ? Cast<UInstancedStaticMeshComponent>(*Match) : nullptr;
				if (!Set || !Set->IsRegistered() || Set->GetStaticMesh() != Mesh)
				{
					Problems.Add(FString::Printf(TEXT("%s has no registered instance set using its mesh"), Piece.Name));
					continue;
				}
				if (Set->GetInstanceCount() != Piece.At.Num() || !HasNonzeroBounds(Set->Bounds)
					|| Set->GetCollisionEnabled() != ECollisionEnabled::NoCollision || Set->CastShadow
					|| Set->CanEverAffectNavigation() || Set->bAffectDistanceFieldLighting)
				{
					Problems.Add(FString::Printf(TEXT("%s has wrong instance count, bounds or visual-only settings"), Piece.Name));
				}
			}
			Check(TEXT("Keel artifacts have their expected meshes and visual-only instance sets"),
				Problems.IsEmpty() && Components.Num() == Pieces.Num(),
				FString::Printf(TEXT("%d/%d artifact components%s%s"), Components.Num(), Pieces.Num(),
					Problems.IsEmpty() ? TEXT("") : TEXT("; "), *FString::Join(Problems, TEXT("; "))));

			// Jump height 258 cm (900 cm/s at 1.6 g) plus a 184 cm soldier. Tools/check_keel_artifacts.py holds floors to
			// the higher Power Jump; here anything solid counts, low cover included.
			constexpr double Reach = 442.0;
			const FTransform ToWorld = Arena->GetActorTransform() * FTransform(FVector(0.0, 0.0, Arena->GetLayout().FloorZ));
			const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
			const FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakKeelArtifacts), false);
			TArray<FString> Low;
			double Least = TNumericLimits<double>::Max();
			for (const ShieldbreakKeelArtifacts::FPiece& Piece : Pieces)
			{
				for (const FTransform& Where : Piece.At)
				{
					for (const FBox& Volume : Piece.Volumes)
					{
						// Straight down from the underside, every 60 cm or less.
						const FVector Size = Volume.GetSize();
						const int32 CountX = FMath::CeilToInt32(Size.X / 60.0), CountY = FMath::CeilToInt32(Size.Y / 60.0);
						for (int32 IX = 0; IX <= CountX; ++IX)
						{
							for (int32 IY = 0; IY <= CountY; ++IY)
							{
								const FVector Local(Volume.Min.X + Size.X * IX / CountX, Volume.Min.Y + Size.Y * IY / CountY, Volume.Min.Z);
								const FVector From = (Where * ToWorld).TransformPosition(Local);
								FHitResult Hit;
								if (!GetWorld()->LineTraceSingleByObjectType(Hit, From, From - FVector(0.0, 0.0, 2000.0), Solid, Params) || Hit.bStartPenetrating)
								{
									continue;   // over nothing, or a corner sunk into the pillar or wall it is mounted on
								}
								Least = FMath::Min(Least, From.Z - Hit.ImpactPoint.Z);
								if (From.Z - Hit.ImpactPoint.Z < Reach)
								{
									Low.AddUnique(FString::Printf(TEXT("%s at (%.0f, %.0f): %.0f cm"), Piece.Name, From.X, From.Y, From.Z - Hit.ImpactPoint.Z));
								}
							}
						}
					}
				}
			}
			Check(TEXT("Keel artifact placements clear a jumping player's head"), Low.IsEmpty(),
				FString::Printf(TEXT("least drop %.0f cm, needs %.0f%s%s"), Least, Reach,
					Low.IsEmpty() ? TEXT("") : TEXT("; "), *FString::Join(Low, TEXT("; "))));
			return true;
		}, 10.f });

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
