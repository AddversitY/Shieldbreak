// Keel's artifacts (-SBTestFilter=artifacts on ?Map=Keel): every imported one is placed as listed, has no collision, shadow,
// navigation or light, and hangs over the head of a player jumping off whatever stands below it in the map as built.
// With -SBNoKeelArtifacts the check is that none was built. Art that is not imported yet is an INFO line, not a failure.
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
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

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
			// Jump height 258 cm (900 cm/s at 1.6 g) plus a 184 cm soldier. Tools/check_keel_artifacts.py holds floors to
			// the higher Power Jump; here anything solid counts, low cover included.
			constexpr double Reach = 442.0;
			const FTransform ToWorld = Arena->GetActorTransform() * FTransform(FVector(0.0, 0.0, Arena->GetLayout().FloorZ));
			const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
			const FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakKeelArtifacts), false);
			TArray<UInstancedStaticMeshComponent*> Sets;
			Arena->GetComponents(Sets);
			TArray<FString> Missing, Wrong, Low;
			int32 Found = 0;
			double Least = TNumericLimits<double>::Max();
			for (const ShieldbreakKeelArtifacts::FPiece& Piece : ShieldbreakKeelArtifacts::Pieces())
			{
				const FString MeshName = FString::Printf(TEXT("SM_SB_Kit_KeelArtifact_%s"), Piece.Name);
				UInstancedStaticMeshComponent* const* Match = Sets.FindByPredicate([&MeshName](const UInstancedStaticMeshComponent* Set)
				{
					return Set && Set->GetStaticMesh() && Set->GetStaticMesh()->GetName() == MeshName;
				});
				if (!Match)
				{
					Missing.Add(Piece.Name);
					continue;
				}
				++Found;
				const UInstancedStaticMeshComponent* Set = *Match;
				if (Set->GetInstanceCount() != Piece.At.Num() || Set->GetCollisionEnabled() != ECollisionEnabled::NoCollision
					|| Set->CastShadow || Set->CanEverAffectNavigation() || Set->bAffectDistanceFieldLighting)
				{
					Wrong.Add(Piece.Name);
				}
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
			if (!ShieldbreakKeelArtifacts::IsOn(Arena->GetMapId()))
			{
				Check(TEXT("Keel artifacts are left out when turned off"), Found == 0, FString::Printf(TEXT("%d kinds found"), Found));
				return true;
			}
			if (Missing.Num() > 0)
			{
				Lines.Add(FString::Printf(TEXT("INFO  Keel artifacts not imported: %s (run Tools\\ImportKeelArtifacts.bat)"), *FString::Join(Missing, TEXT(", "))));
			}
			if (Found > 0)
			{
				Check(TEXT("Keel artifacts are placed as listed, with no collision, shadow or navigation"), Wrong.Num() == 0,
					FString::Printf(TEXT("%d kinds; wrong: %s"), Found, Wrong.Num() > 0 ? *FString::Join(Wrong, TEXT(", ")) : TEXT("none")));
				Check(TEXT("Keel artifacts hang over a jumping player's head"), Low.Num() == 0,
					FString::Printf(TEXT("least drop %.0f cm, needs %.0f%s%s"), Least, Reach, Low.Num() > 0 ? TEXT("; ") : TEXT(""), *FString::Join(Low, TEXT("; "))));
			}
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
