#include "Practice/ShieldbreakDrillTarget.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Player/ShieldbreakCharacter.h"
#include "UObject/ConstructorHelpers.h"

namespace ShieldbreakDrillGatePrivate
{
	const FLinearColor ActiveAmber(1.f, 0.72f, 0.25f);
	const FLinearColor UpcomingWhite(0.3f, 0.3f, 0.3f);
	constexpr int32 NumPieces = 4;
	/** Thickness of the frame (cm; the engine cube is 100). */
	constexpr float Bar = 10.f;
	/** How far below the gate's floor the feet may be and still count (uneven floor, a ramp foot). */
	constexpr double FeetSlack = 15.0;
}

AShieldbreakDrillGate::AShieldbreakDrillGate()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
	SetCanBeDamaged(false);

	Volume = CreateDefaultSubobject<UBoxComponent>(TEXT("Volume"));
	Volume->SetBoxExtent(HalfSize);
	Volume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Volume->SetCollisionResponseToAllChannels(ECR_Ignore);
	Volume->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Volume->SetGenerateOverlapEvents(true);
	RootComponent = Volume;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> MaterialFinder(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	const TCHAR* const PieceNames[ShieldbreakDrillGatePrivate::NumPieces] = { TEXT("PostLeft"), TEXT("PostRight"), TEXT("Crossbar"), TEXT("FloorStrip") };
	for (const TCHAR* PieceName : PieceNames)
	{
		UStaticMeshComponent* Piece = CreateDefaultSubobject<UStaticMeshComponent>(PieceName);
		Piece->SetupAttachment(Volume);
		Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Piece->SetCastShadow(false);
		if (CubeFinder.Succeeded())
		{
			Piece->SetStaticMesh(CubeFinder.Object);
		}
		if (MaterialFinder.Succeeded())
		{
			Piece->SetMaterial(0, MaterialFinder.Object);
		}
		Pieces.Add(Piece);
	}
}

void AShieldbreakDrillGate::BeginPlay()
{
	Super::BeginPlay();

	Tint = Pieces.Num() > 0 && Pieces[0] ? Pieces[0]->CreateDynamicMaterialInstance(0) : nullptr;
	if (Tint)
	{
		for (UStaticMeshComponent* Piece : Pieces)
		{
			Piece->SetMaterial(0, Tint);
		}
	}
	Volume->OnComponentBeginOverlap.AddDynamic(this, &AShieldbreakDrillGate::HandleOverlap);
	SetGateState(EDrillGateState::Hidden);
}

void AShieldbreakDrillGate::Place(const FVector& Feet, float Yaw, float Width, float Depth, float Height)
{
	using namespace ShieldbreakDrillGatePrivate;

	SetGateState(EDrillGateState::Hidden);
	HalfSize = FVector(Depth * 0.5f, Width * 0.5f, Height * 0.5f);
	SetActorLocationAndRotation(Feet + FVector(0.0, 0.0, HalfSize.Z), FRotator(0.f, Yaw, 0.f));
	Volume->SetBoxExtent(HalfSize);

	const FVector Locations[NumPieces] =
	{
		FVector(0.0, -HalfSize.Y, 0.0),
		FVector(0.0, HalfSize.Y, 0.0),
		FVector(0.0, 0.0, HalfSize.Z),
		FVector(0.0, 0.0, 2.0 - HalfSize.Z)
	};
	const FVector Scales[NumPieces] =
	{
		FVector(Bar, Bar, Height) / 100.0,
		FVector(Bar, Bar, Height) / 100.0,
		FVector(Bar, Width + Bar, Bar) / 100.0,
		FVector(Bar * 2.f, Width, 3.f) / 100.0
	};
	for (int32 Index = 0; Index < Pieces.Num() && Index < NumPieces; ++Index)
	{
		Pieces[Index]->SetRelativeLocation(Locations[Index]);
		Pieces[Index]->SetRelativeScale3D(Scales[Index]);
	}
	SetGateState(EDrillGateState::Upcoming);
}

void AShieldbreakDrillGate::SetGateState(EDrillGateState NewState)
{
	GateState = NewState;
	LastEntrant.Reset();
	SetActorHiddenInGame(NewState == EDrillGateState::Hidden);
	if (Tint)
	{
		Tint->SetVectorParameterValue(TEXT("Color"), NewState == EDrillGateState::Active
			? ShieldbreakDrillGatePrivate::ActiveAmber : ShieldbreakDrillGatePrivate::UpcomingWhite);
	}
}

bool AShieldbreakDrillGate::AreFeetInside(const AShieldbreakCharacter* Who) const
{
	if (!IsValid(Who) || !Who->IsAlive())
	{
		return false;
	}
	const FVector Feet = Who->GetActorLocation() - FVector(0.0, 0.0, Who->GetSimpleCollisionHalfHeight());
	const FVector Local = GetActorTransform().InverseTransformPosition(Feet);
	const double Reach = Who->GetSimpleCollisionRadius();
	return FMath::Abs(Local.X) <= HalfSize.X + Reach && FMath::Abs(Local.Y) <= HalfSize.Y
		&& Local.Z >= -HalfSize.Z - ShieldbreakDrillGatePrivate::FeetSlack && Local.Z <= HalfSize.Z;
}

bool AShieldbreakDrillGate::HasEntered(const AShieldbreakCharacter* Who) const
{
	return GateState == EDrillGateState::Active && Who && (LastEntrant.Get() == Who || AreFeetInside(Who));
}

FVector AShieldbreakDrillGate::GetMarkerLocation() const
{
	return GetActorLocation() + FVector(0.0, 0.0, HalfSize.Z + 40.0);
}

void AShieldbreakDrillGate::HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	const AShieldbreakCharacter* Who = Cast<AShieldbreakCharacter>(OtherActor);
	if (GateState == EDrillGateState::Active && AreFeetInside(Who))
	{
		LastEntrant = Who;
	}
}

void AShieldbreakDrillGate::PlacePad(const FVector& Feet, const FRotator& Rotation, float Length, float Width)
{
	using namespace ShieldbreakDrillGatePrivate;

	constexpr double PadHeight = 120.0;
	SetGateState(EDrillGateState::Hidden);
	HalfSize = FVector(Length * 0.5f, Width * 0.5f, PadHeight * 0.5);
	SetActorLocationAndRotation(Feet + Rotation.RotateVector(FVector(0.0, 0.0, HalfSize.Z)), Rotation);
	Volume->SetBoxExtent(HalfSize);

	const double Floor = 2.0 - HalfSize.Z;
	const FVector Locations[NumPieces] =
	{
		FVector(0.0, -HalfSize.Y, Floor),
		FVector(0.0, HalfSize.Y, Floor),
		FVector(HalfSize.X, 0.0, Floor),
		FVector(-HalfSize.X, 0.0, Floor)
	};
	const FVector Scales[NumPieces] =
	{
		FVector(Length + Bar, Bar, 3.f) / 100.0,
		FVector(Length + Bar, Bar, 3.f) / 100.0,
		FVector(Bar, Width + Bar, 3.f) / 100.0,
		FVector(Bar, Width + Bar, 3.f) / 100.0
	};
	for (int32 Index = 0; Index < Pieces.Num() && Index < NumPieces; ++Index)
	{
		Pieces[Index]->SetRelativeLocation(Locations[Index]);
		Pieces[Index]->SetRelativeScale3D(Scales[Index]);
	}
	SetGateState(EDrillGateState::Upcoming);
}
