// Things a drill puts in the world for the player to reach: gates (an amber frame with an overlap volume). Spawned by the
// director on the server and not replicated: only the server scores, and drills run on the local host, which is also the
// machine that draws them. The HUD marker position travels in the director's HUD state instead.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ShieldbreakDrillTarget.generated.h"

class AShieldbreakCharacter;
class UBoxComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

enum class EDrillGateState : uint8
{
	/** Pooled or already passed. */
	Hidden,
	/** Visible in dim white; walking through it does nothing. */
	Upcoming,
	/** Amber, and the only state in which an entry counts. */
	Active
};

UCLASS(NotPlaceable, Transient)
class SHIELDBREAK_API AShieldbreakDrillGate : public AActor
{
	GENERATED_BODY()

public:
	AShieldbreakDrillGate();

	/** Stands the gate on Feet, facing Yaw. Width is across the way through, Depth along it. Leaves it Upcoming. */
	void Place(const FVector& Feet, float Yaw, float Width = 260.f, float Depth = 220.f, float Height = 260.f);
	/**
	 * The same four bars as an outline lying on the floor, for a landing zone or a ledge. Length is along the rotation's
	 * forward, and the rotation may tilt it onto a ramp. Leaves it Upcoming.
	 */
	void PlacePad(const FVector& Feet, const FRotator& Rotation, float Length, float Width);
	void SetGateState(EDrillGateState NewState);
	EDrillGateState GetGateState() const { return GateState; }

	/**
	 * True if Who has been in the gate since it became Active: standing in it now, or caught by the overlap between two
	 * director ticks. Their feet must be at gate height, so a gate on top of a block cannot be taken from the floor beside it.
	 */
	bool HasEntered(const AShieldbreakCharacter* Who) const;

	/** Where the HUD marker goes. */
	FVector GetMarkerLocation() const;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "Drill") TObjectPtr<UBoxComponent> Volume;
	/** Two posts, a crossbar and a floor strip. */
	UPROPERTY(VisibleAnywhere, Category = "Drill") TArray<TObjectPtr<UStaticMeshComponent>> Pieces;

private:
	UFUNCTION() void HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	bool AreFeetInside(const AShieldbreakCharacter* Who) const;

	/** Shared by all the pieces. */
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Tint;

	EDrillGateState GateState = EDrillGateState::Hidden;
	FVector HalfSize = FVector(110.0, 130.0, 130.0);
	TWeakObjectPtr<const AShieldbreakCharacter> LastEntrant;
};
