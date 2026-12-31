#include "Practice/ShieldbreakDrillLogicMovement.h"

#include "AI/ShieldbreakBotController.h"
#include "Components/CapsuleComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "Game/ShieldbreakTeams.h"
#include "Player/ShieldbreakCharacter.h"
#include "Player/ShieldbreakMovementComponent.h"
#include "Player/ShieldbreakPlayerController.h"
#include "Player/ShieldbreakPlayerState.h"
#include "Practice/ShieldbreakDrillTarget.h"
#include "Weapons/ShieldbreakWeapon.h"

// ---- Motion probe ----

AShieldbreakDrillMotionProbe::AShieldbreakDrillMotionProbe()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
	SetCanBeDamaged(false);
}

void AShieldbreakDrillMotionProbe::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Stop();
	Super::EndPlay(EndPlayReason);
}

void AShieldbreakDrillMotionProbe::Stop()
{
	if (AShieldbreakCharacter* Old = Watched.Get())
	{
		Old->OnCharacterMovementUpdated.RemoveDynamic(this, &AShieldbreakDrillMotionProbe::HandleMoved);
	}
	Watched.Reset();
	Listener = nullptr;
}

void AShieldbreakDrillMotionProbe::Watch(AShieldbreakCharacter* Character)
{
	if (!Character || Character == Watched.Get())
	{
		return;
	}
	if (AShieldbreakCharacter* Old = Watched.Get())
	{
		Old->OnCharacterMovementUpdated.RemoveDynamic(this, &AShieldbreakDrillMotionProbe::HandleMoved);
	}
	Watched = Character;
	Character->OnCharacterMovementUpdated.AddUniqueDynamic(this, &AShieldbreakDrillMotionProbe::HandleMoved);
	Frame = FDrillMotionFrame();
	Sample(*Character);
	LastLocation = Character->GetActorLocation();
}

void AShieldbreakDrillMotionProbe::Sample(const AShieldbreakCharacter& Character)
{
	Frame.Who = &Character;
	Frame.Feet = Character.GetActorLocation() - FVector(0.0, 0.0, Character.GetSimpleCollisionHalfHeight());
	Frame.Velocity = Character.GetVelocity();
	Frame.bCrouched = Character.bIsCrouched;
	const UShieldbreakMovementComponent* Movement = Character.GetShieldbreakMovement();
	Frame.bSliding = Movement && Movement->IsSliding();
	Frame.bFalling = Movement && Movement->IsFalling();
	Frame.bCarrying = Movement && Movement->IsMomentumCarrying();
	Frame.PowerCharge = Movement ? Movement->GetPowerJumpCharge() : 0.f;
}

void AShieldbreakDrillMotionProbe::HandleMoved(float DeltaSeconds, FVector OldLocation, FVector OldVelocity)
{
	const AShieldbreakCharacter* Character = Watched.Get();
	if (!Character)
	{
		return;
	}
	Frame.DeltaSeconds = DeltaSeconds;
	Frame.LastFeet = Frame.Feet;
	Frame.bWasSliding = Frame.bSliding;
	Frame.bWasFalling = Frame.bFalling;
	Frame.bWasCarrying = Frame.bCarrying;
	Frame.bWasCrouched = Frame.bCrouched;
	Frame.LastPowerCharge = Frame.PowerCharge;
	const UShieldbreakMovementComponent* Movement = Character->GetShieldbreakMovement();
	Frame.bBelowSlideEntrySpeed = Movement && OldVelocity.Size2D() < Movement->SlideMinEntrySpeed;
	Sample(*Character);
	// Something other than movement put them where this frame began (the drill's own reset, a respawn).
	if (FVector::DistSquared(OldLocation, LastLocation) > FMath::Square(60.0))
	{
		Frame.LastFeet = Frame.Feet;
	}
	LastLocation = Character->GetActorLocation();
	if (Listener)
	{
		Listener(Frame);
	}
}

namespace ShieldbreakMovementDrillPrivate
{
	/** A point in a level frame that sits on Origin and faces Yaw: X ahead, Y to the right, Z up. */
	FVector ToFrame(const FVector& Origin, float Yaw, const FVector& Point)
	{
		return FRotator(0.f, Yaw, 0.f).UnrotateVector(Point - Origin);
	}

	FVector GetAhead(float Yaw)
	{
		return FRotator(0.f, Yaw, 0.f).Vector();
	}

	/** An upright opening to slide or fly through, judged by where the feet cross it. */
	struct FWindow
	{
		/** Middle of the bottom edge. */
		FVector Floor = FVector::ZeroVector;
		float Yaw = 0.f;
		double HalfWidth = 100.0;
		double Height = 200.0;

		bool IsCrossedBy(const FDrillMotionFrame& Frame, bool bEitherWay) const
		{
			const FVector From = ToFrame(Floor, Yaw, Frame.LastFeet);
			const FVector To = ToFrame(Floor, Yaw, Frame.Feet);
			const bool bForward = From.X < 0.0 && To.X >= 0.0;
			const bool bBack = From.X > 0.0 && To.X <= 0.0;
			if (!bForward && !(bEitherWay && bBack))
			{
				return false;
			}
			const FVector At = From + (To - From) * (From.X / (From.X - To.X));
			// A little below the bottom edge still counts: feet sink slightly on slopes.
			return FMath::Abs(At.Y) <= HalfWidth && At.Z >= -15.0 && At.Z <= Height;
		}
	};

	/** How many of the first three gates or rings are in the mask. */
	int32 CountBits(uint32 Mask)
	{
		return static_cast<int32>((Mask & 1u) + ((Mask >> 1) & 1u) + ((Mask >> 2) & 1u));
	}

	FDrillResultLine SpeedNote(const TCHAR* Label, float Speed)
	{
		return FDrillResultLine(Label, FString::Printf(TEXT("%d"), FMath::RoundToInt(Speed)));
	}

	/** What the three drills share: the probe, and which step is current when a movement frame arrives. */
	class FMotionLogic : public FShieldbreakDrillLogic
	{
	public:
		virtual ~FMotionLogic() override
		{
			// The probe is the director's to destroy, but it must not call a dead listener until then.
			if (AShieldbreakDrillMotionProbe* Old = Probe.Get())
			{
				Old->Stop();
			}
		}

		virtual bool Build(AShieldbreakDrillDirector& InDirector) override
		{
			UWorld* const World = InDirector.GetWorld();
			if (!World)
			{
				return false;
			}
			FActorSpawnParameters Params;
			Params.Owner = &InDirector;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AShieldbreakDrillMotionProbe* const NewProbe = World->SpawnActor<AShieldbreakDrillMotionProbe>(
				AShieldbreakDrillMotionProbe::StaticClass(), FTransform::Identity, Params);
			if (!NewProbe)
			{
				return false;
			}
			InDirector.OwnActor(NewProbe);
			Probe = NewProbe;
			AShieldbreakDrillDirector* const Owner = &InDirector; // this object is a member of the director
			NewProbe->SetListener([this, Owner](const FDrillMotionFrame& Frame)
			{
				if (Owner->GetState() == EDrillState::Running)
				{
					OnFrame(*Owner, Frame);
				}
			});
			NewProbe->Watch(InDirector.GetTrainee());
			return Stage(InDirector);
		}

		virtual void BeginStep(const FDrillContext& Context) override
		{
			CheckId = Context.Step.CheckId;
			OnStep(Context);
		}

		virtual bool CheckStep(const FDrillContext& Context) override
		{
			if (AShieldbreakDrillMotionProbe* Current = Probe.Get())
			{
				Current->Watch(Context.Trainee); // a new pawn after a respawn
			}
			return IsStepDone(Context);
		}

	protected:
		virtual bool Stage(AShieldbreakDrillDirector& Director) = 0;
		/** Every movement frame while Running. */
		virtual void OnFrame(AShieldbreakDrillDirector& Director, const FDrillMotionFrame& Frame) = 0;
		virtual void OnStep(const FDrillContext& Context) = 0;
		virtual bool IsStepDone(const FDrillContext& Context) = 0;

		bool IsStep(const TCHAR* Id) const { return CheckId == FName(Id); }

		static void SetGate(const TWeakObjectPtr<AShieldbreakDrillGate>& Gate, EDrillGateState State)
		{
			if (AShieldbreakDrillGate* Placed = Gate.Get(); Placed && Placed->GetGateState() != State)
			{
				Placed->SetGateState(State);
			}
		}

		static void MarkGate(AShieldbreakDrillDirector& Director, const TWeakObjectPtr<AShieldbreakDrillGate>& Gate)
		{
			if (const AShieldbreakDrillGate* Placed = Gate.Get())
			{
				Director.SetMarker(Placed->GetMarkerLocation());
			}
		}

		/** The current step's CheckId. */
		FName CheckId;

	private:
		TWeakObjectPtr<AShieldbreakDrillMotionProbe> Probe;
	};

	// ---- D03 Slide ----

	constexpr int32 NumSlideGates = 3;
	constexpr int32 SlideGatesNeeded = 2;
	constexpr float SlideGateWidth = 200.f;
	constexpr float SlideGateHeight = 230.f;
	constexpr float SlideFinishWidth = 400.f;
	constexpr float PeakSpeedGoal = 1200.f;
	/** A slide that ends by itself is down to 380; faster than this it was let go. */
	constexpr float LetGoSpeed = 450.f;

	class FSlideDrill final : public FMotionLogic
	{
	protected:
		virtual bool Stage(AShieldbreakDrillDirector& Director) override
		{
			for (const TCHAR* GateName : { TEXT("D03.Gate1"), TEXT("D03.Gate2"), TEXT("D03.Gate3") })
			{
				FDrillAnchorSet Anchor;
				AShieldbreakDrillGate* Gate = Director.ResolveAnchor(FName(GateName), Anchor) ? Director.PlaceGate(Anchor) : nullptr;
				if (!Gate)
				{
					return false;
				}
				Gate->Place(Anchor.Location, Anchor.Yaw, SlideGateWidth, 60.f, SlideGateHeight);
				Gates.Add(Gate);
				Windows.Add({ Anchor.Location, Anchor.Yaw, SlideGateWidth * 0.5, SlideGateHeight });
			}
			FDrillAnchorSet End;
			Finish = Director.ResolveAnchor(TEXT("D03.Finish"), End) ? Director.PlaceGate(End) : nullptr;
			if (!Finish.IsValid())
			{
				return false;
			}
			Finish->Place(End.Location, End.Yaw, SlideFinishWidth);
			SetGate(Gates[0], EDrillGateState::Active);
			MarkGate(Director, Gates[0]);
			return true;
		}

		virtual void OnStep(const FDrillContext& Context) override
		{
			if (IsStep(TEXT("SlideFinish")))
			{
				SetGate(Finish, EDrillGateState::Active);
				MarkGate(Context.Director, Finish);
			}
			else
			{
				MarkGate(Context.Director, Gates[0]);
			}
			ShowGates();
		}

		virtual void OnFrame(AShieldbreakDrillDirector& Director, const FDrillMotionFrame& Frame) override
		{
			if (Frame.HasStartedSlide())
			{
				++Slides;
				bInSlide = true; // false for a slide that was already going when the clock started
				SlideGates = 0;
			}
			if (bInSlide && Frame.bSliding)
			{
				PeakSpeed = FMath::Max(PeakSpeed, Frame.GetSpeed());
				for (int32 Index = 0; Index < Windows.Num(); ++Index)
				{
					SlideGates |= Windows[Index].IsCrossedBy(Frame, true) ? 1u << Index : 0u;
				}
				if (CountBits(SlideGates) > CountBits(BestGates))
				{
					BestGates = SlideGates;
				}
			}
			if (Frame.HasEndedSlide())
			{
				if (bInSlide && !Frame.bFalling && IsStep(TEXT("SlideGates")) && Frame.GetSpeed() > LetGoSpeed
					&& CountBits(BestGates) < SlideGatesNeeded)
				{
					Director.ReportMiss(EDrillReason::SlideExitedEarly);
				}
				bInSlide = false;
			}

			// Crouched on the ground and no slide came of it. A slide starts in the same movement update as the crouch.
			const bool bCrouchedOnFoot = Frame.bCrouched && !Frame.bWasCrouched && !Frame.bSliding && !Frame.bWasSliding
				&& !Frame.bFalling && !Frame.bWasFalling;
			if (bCrouchedOnFoot && Frame.bBelowSlideEntrySpeed && !IsStep(TEXT("SlideFinish")))
			{
				Director.ReportMiss(EDrillReason::SlideSlow);
				Director.AddPenalty(TEXT("SlideSlow"));
			}
		}

		virtual bool IsStepDone(const FDrillContext& Context) override
		{
			ShowGates();
			if (IsStep(TEXT("SprintSpeed")))
			{
				const UShieldbreakMovementComponent* Movement = Context.Trainee->GetShieldbreakMovement();
				return Slides > 0 || (Movement && Movement->IsSprinting() && Context.Trainee->GetVelocity().Size2D() >= Movement->SlideMinEntrySpeed);
			}
			if (IsStep(TEXT("SlideStart")))
			{
				return Slides > 0;
			}
			if (IsStep(TEXT("SlideGates")))
			{
				return CountBits(BestGates) >= SlideGatesNeeded;
			}
			return IsStep(TEXT("SlideFinish")) && Finish.IsValid() && Finish->HasEntered(Context.Trainee);
		}

	public:
		virtual void Score(FDrillScoreSheet& Sheet) override
		{
			const TCHAR* const Lines[NumSlideGates] = { TEXT("Gate1"), TEXT("Gate2"), TEXT("Gate3") };
			for (int32 Index = 0; Index < NumSlideGates; ++Index)
			{
				Sheet.Award(FName(Lines[Index]), (BestGates & (1u << Index)) != 0 ? 100 : 0);
			}
			Sheet.Award(TEXT("PeakSpeed"), PeakSpeed >= PeakSpeedGoal ? 100 : 0);
			if (Slides > 0)
			{
				Sheet.Notes.Add(SpeedNote(TEXT("Top slide speed"), PeakSpeed));
				Sheet.Notes.Add(FDrillResultLine(TEXT("Slides used"), FString::Printf(TEXT("%d"), Slides)));
			}
		}

	private:
		/** The first gate leads to the slide; then all three are wanted, dimming as one slide takes them. */
		void ShowGates()
		{
			const bool bSteering = IsStep(TEXT("SlideGates"));
			const bool bLeaving = IsStep(TEXT("SlideFinish"));
			for (int32 Index = 0; Index < Gates.Num(); ++Index)
			{
				const uint32 Bit = 1u << Index;
				SetGate(Gates[Index],
					bLeaving ? ((BestGates & Bit) != 0 ? EDrillGateState::Hidden : EDrillGateState::Active)
					: bSteering ? ((SlideGates & Bit) != 0 && bInSlide ? EDrillGateState::Upcoming : EDrillGateState::Active)
					: Index == 0 ? EDrillGateState::Active : EDrillGateState::Upcoming);
			}
		}

		TArray<TWeakObjectPtr<AShieldbreakDrillGate>> Gates;
		TArray<FWindow> Windows;
		TWeakObjectPtr<AShieldbreakDrillGate> Finish;
		int32 Slides = 0;
		bool bInSlide = false;
		/** Gates taken in the current slide, and in the best one so far (one bit each). */
		uint32 SlideGates = 0;
		uint32 BestGates = 0;
		float PeakSpeed = 0.f;
	};

	// ---- D04 Momentum Carry ----

	/**
	 * The rings hang over the trench past the foot of the ramp, measured along the way the ramp points. Heights are from the
	 * trench floor. Placed from an offline estimate of slide-jumps that leave the ramp's lower two thirds, not from play.
	 */
	struct FRingSpot
	{
		double Ahead;
		double Bottom;
		double Height;
	};
	constexpr FRingSpot RingSpots[] = { { 200.0, 200.0, 380.0 }, { 600.0, 180.0, 360.0 } };
	constexpr uint32 BothRings = 3u;
	constexpr float RingWidth = 280.f;
	/** The frame reaches above the feet window, because the body is what the player sees go through it. */
	constexpr double RingHeadroom = 40.0;
	/** Middle of the landing zone, on the ramp up the other side. */
	constexpr double LandingAhead = 1140.0;
	constexpr float LandingLength = 400.f;
	constexpr float LandingWidth = 360.f;
	constexpr float InnerLength = 200.f;
	constexpr float InnerWidth = 220.f;
	constexpr float ChainWindow = 0.5f;
	/** After the chained carry lands, how long on foot may pass before the finish. */
	constexpr float ChainWalkSeconds = 1.5f;

	class FCarryDrill final : public FMotionLogic
	{
	protected:
		virtual bool Stage(AShieldbreakDrillDirector& Director) override
		{
			FDrillAnchorSet Top;
			FDrillAnchorSet Foot;
			FDrillAnchorSet End;
			if (!Director.ResolveAnchor(TEXT("D04.RampTop"), Top) || !Director.ResolveAnchor(TEXT("D04.RampFoot"), Foot)
				|| !Director.ResolveAnchor(TEXT("D04.Finish"), End))
			{
				return false;
			}
			const FVector Along = (Foot.Location - Top.Location).GetSafeNormal2D();
			LaneOrigin = Foot.Location;
			LaneYaw = static_cast<float>(Along.Rotation().Yaw);

			for (const FRingSpot& Spot : RingSpots)
			{
				FWindow Window;
				Window.Floor = LaneOrigin + Along * Spot.Ahead + FVector(0.0, 0.0, Spot.Bottom);
				Window.Yaw = LaneYaw;
				Window.HalfWidth = RingWidth * 0.5;
				Window.Height = Spot.Height - RingHeadroom;
				AShieldbreakDrillGate* const Ring = Director.PlaceGate({ FName(), Window.Floor, LaneYaw });
				if (!Ring)
				{
					return false;
				}
				Ring->Place(Window.Floor, LaneYaw, RingWidth, 40.f, static_cast<float>(Spot.Height));
				Rings.Add(Ring);
				Windows.Add(Window);
			}

			// The zone lies on a slope, so its height and tilt come from the floor under it.
			const FVector Over = LaneOrigin + Along * LandingAhead;
			FHitResult Floor;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakDrillLanding), false);
			if (!Director.GetWorld()->LineTraceSingleByChannel(Floor, Over + FVector(0.0, 0.0, 400.0), Over - FVector(0.0, 0.0, 200.0), ECC_Visibility, Params))
			{
				return false;
			}
			Landing = Floor.ImpactPoint;
			const FVector Uphill = FVector::VectorPlaneProject(Along, Floor.ImpactNormal).GetSafeNormal();
			const FRotator Tilt = FRotationMatrix::MakeFromXZ(Uphill, Floor.ImpactNormal).Rotator();
			for (const FVector2D& Size : { FVector2D(LandingLength, LandingWidth), FVector2D(InnerLength, InnerWidth) })
			{
				AShieldbreakDrillGate* const Pad = Director.PlaceGate({ FName(), Landing, LaneYaw });
				if (!Pad)
				{
					return false;
				}
				Pad->PlacePad(Landing, Tilt, static_cast<float>(Size.X), static_cast<float>(Size.Y));
				Pads.Add(Pad);
			}

			Finish = Director.PlaceGate(End);
			if (!Finish.IsValid())
			{
				return false;
			}
			Finish->Place(End.Location, End.Yaw, 400.f, 300.f, 300.f);
			ShowStage();
			Director.SetMarker(Top.Location + FVector(0.0, 0.0, 150.0));
			return true;
		}

		virtual void OnStep(const FDrillContext& Context) override
		{
			ShowStage();
			if (IsStep(TEXT("CarryChain")))
			{
				MarkGate(Context.Director, Finish);
			}
			else if (IsStep(TEXT("CarryRings")) || IsStep(TEXT("CarryStart")))
			{
				MarkGate(Context.Director, Rings[0]);
			}
		}

		virtual void OnFrame(AShieldbreakDrillDirector& Director, const FDrillMotionFrame& Frame) override
		{
			if (Frame.HasTakenOff())
			{
				// Only a slide off the most recent two-ring landing can start the second carry.
				bChained = Frame.bCarrying && bSlideIsChained;
				bSlideIsChained = false;
				SecondsSinceLanding = ChainWindow + 1.f;
				CarryRings = 0;
				if (Frame.bCarrying)
				{
					++Carries;
					bInCarry = true;
					if (bChained)
					{
						SecondsOnFoot = 0.f;
						// Clear any earlier entry recorded while the finish was visible.
						if (Finish.IsValid()) { Finish->SetGateState(EDrillGateState::Active); }
					}
				}
				else if (IsPlainJumpInLane(Frame))
				{
					Director.ReportMiss(EDrillReason::NoSlideBeforeJump);
					Director.AddPenalty(TEXT("CarryLanded"));
				}
			}

			if (bInCarry)
			{
				const AShieldbreakWeapon* const Weapon = Frame.Who->GetCurrentWeapon();
				bFiredInCarry |= Frame.bFalling && Weapon && Weapon->IsFiring();
				// Includes the landing frame: its last stretch was still flown.
				for (int32 Index = 0; Index < Windows.Num(); ++Index)
				{
					CarryRings |= Windows[Index].IsCrossedBy(Frame, false) ? 1u << Index : 0u;
				}
				BestRings = CountBits(CarryRings) > CountBits(BestRings) ? CarryRings : BestRings;
				TopSpeed = FMath::Max(TopSpeed, Frame.GetSpeed());
			}

			SecondsSinceLanding += Frame.DeltaSeconds;
			if (Frame.HasLanded())
			{
				if (bInCarry)
				{
					SecondsSinceLanding = 0.f;
					const FVector Spot = ToFrame(Landing, LaneYaw, Frame.Feet);
					bInnerRing |= CarryRings == BothRings && FMath::Abs(Spot.X) <= InnerLength * 0.5 && FMath::Abs(Spot.Y) <= InnerWidth * 0.5;
					if (BestRings != BothRings)
					{
						Director.ReportMiss(EDrillReason::CarryLanded);
					}
				}
				bInCarry = false;
			}
			if (Frame.HasStartedSlide())
			{
				++Slides;
				bSlideIsChained = CarryRings == BothRings && SecondsSinceLanding <= ChainWindow;
			}
			if (bChained && !Frame.bFalling && !Frame.bSliding)
			{
				SecondsOnFoot += Frame.DeltaSeconds;
				bChained = SecondsOnFoot <= ChainWalkSeconds;
			}
		}

		virtual bool OnTraineeDied(AShieldbreakDrillDirector& Director) override
		{
			bInCarry = false;
			bSlideIsChained = false;
			bChained = false;
			CarryRings = 0;
			return false;
		}

		virtual bool IsStepDone(const FDrillContext& Context) override
		{
			ShowStage();
			if (IsStep(TEXT("SlideStart")))
			{
				return Slides > 0;
			}
			if (IsStep(TEXT("CarryStart")))
			{
				return Carries > 0;
			}
			if (IsStep(TEXT("CarryRings")))
			{
				// Moves on in the air, so the prompt to slide again is up before the landing it is about.
				return BestRings == BothRings;
			}
			bFinished = IsStep(TEXT("CarryChain")) && bChained && Finish.IsValid() && Finish->HasEntered(Context.Trainee);
			return bFinished;
		}

	public:
		virtual void Score(FDrillScoreSheet& Sheet) override
		{
			Sheet.Award(TEXT("Ring1"), (BestRings & 1u) != 0 ? 100 : 0);
			Sheet.Award(TEXT("Ring2"), (BestRings & 2u) != 0 ? 100 : 0);
			Sheet.Award(TEXT("Chain"), bFinished ? 150 : 0);
			Sheet.Award(TEXT("InnerRing"), bInnerRing ? 50 : 0);
			if (Carries > 0)
			{
				Sheet.Notes.Add(SpeedNote(TEXT("Top carry speed"), TopSpeed));
			}
			if (bFinished && bFiredInCarry)
			{
				// A tip, not a penalty: carry to reposition, land to shoot.
				Sheet.Notes.Add(FDrillResultLine(TEXT("Tip: shots while carrying"), TEXT("75% wider")));
			}
		}

	private:
		/** Running at the rings and jumping. Not a jump on the way back up for another try. */
		bool IsPlainJumpInLane(const FDrillMotionFrame& Frame) const
		{
			const FVector Spot = ToFrame(LaneOrigin, LaneYaw, Frame.LastFeet);
			return Spot.X > -2000.0 && Spot.X < 1700.0 && FMath::Abs(Spot.Y) <= 300.0
				&& FVector::DotProduct(Frame.Velocity, GetAhead(LaneYaw)) > 300.0;
		}

		void ShowStage()
		{
			const bool bChainStep = IsStep(TEXT("CarryChain"));
			const bool bFlying = IsStep(TEXT("CarryStart")) || IsStep(TEXT("CarryRings"));
			for (int32 Index = 0; Index < Rings.Num(); ++Index)
			{
				const bool bTaken = bInCarry && (CarryRings & (1u << Index)) != 0;
				SetGate(Rings[Index], bFlying && !bTaken ? EDrillGateState::Active : EDrillGateState::Upcoming);
			}
			for (const TWeakObjectPtr<AShieldbreakDrillGate>& Pad : Pads)
			{
				SetGate(Pad, bFlying || bChainStep ? EDrillGateState::Active : EDrillGateState::Upcoming);
			}
			SetGate(Finish, bChainStep ? EDrillGateState::Active : EDrillGateState::Upcoming);
		}

		/** Foot of the ramp, facing the way it runs down. */
		FVector LaneOrigin = FVector::ZeroVector;
		float LaneYaw = 0.f;
		FVector Landing = FVector::ZeroVector;
		TArray<TWeakObjectPtr<AShieldbreakDrillGate>> Rings;
		TArray<FWindow> Windows;
		TArray<TWeakObjectPtr<AShieldbreakDrillGate>> Pads;
		TWeakObjectPtr<AShieldbreakDrillGate> Finish;

		int32 Slides = 0;
		int32 Carries = 0;
		bool bInCarry = false;
		/** Rings flown through in the current carry, and in the best one so far (one bit each). */
		uint32 CarryRings = 0;
		uint32 BestRings = 0;
		float SecondsSinceLanding = 1000.f;
		/** The current slide began soon enough after a carry that a jump out of it is a chained one. */
		bool bSlideIsChained = false;
		bool bChained = false;
		float SecondsOnFoot = 0.f;
		bool bInnerRing = false;
		bool bFiredInCarry = false;
		bool bFinished = false;
		float TopSpeed = 0.f;
	};

	// ---- D05 High Ledges ----

	/** One ledge: where to jump from, and the pad on top. */
	struct FLedge
	{
		FDrillAnchorSet Start;
		FDrillAnchorSet Top;
		/** How far from Start a jump still counts as a try. */
		double TryRadius = 400.0;
		/** The part of the top that counts, around Top: along the way up and across it. */
		double HalfDepth = 100.0;
		double HalfWidth = 100.0;

		bool IsOnTop(const FVector& Feet) const
		{
			const FVector Spot = ToFrame(Top.Location, Top.Yaw, Feet);
			return FMath::Abs(Spot.X) <= HalfDepth && FMath::Abs(Spot.Y) <= HalfWidth && FMath::Abs(Spot.Z) <= 100.0;
		}

		/** Took off from the floor in front of it, and not away from it. */
		bool IsTry(const FDrillMotionFrame& Frame) const
		{
			return Frame.LastFeet.Z < Top.Location.Z - 150.0 && FVector::Dist2D(Frame.LastFeet, Start.Location) <= TryRadius
				&& FVector::DotProduct(Frame.Velocity, GetAhead(Top.Yaw)) > -50.0;
		}
	};

	constexpr float FullCharge = 0.9f;
	constexpr float FairCharge = 0.7f;
	/** Tries at which the "few attempts" line is worth nothing. Two (one per ledge) is worth all of it. */
	constexpr int32 AttemptsForNothing = 6;

	class FLedgeDrill final : public FMotionLogic
	{
	protected:
		virtual bool Stage(AShieldbreakDrillDirector& Director) override
		{
			if (!Director.ResolveAnchor(TEXT("D05.Start"), LedgeA.Start) || !Director.ResolveAnchor(TEXT("D05.LedgeA"), LedgeA.Top)
				|| !Director.ResolveAnchor(TEXT("D05.StartB"), LedgeB.Start) || !Director.ResolveAnchor(TEXT("D05.LedgeB"), LedgeB.Top))
			{
				return false;
			}
			// A is the side of the base ramp, so it is only the right height for a short stretch.
			LedgeA.TryRadius = 550.0;
			LedgeA.HalfDepth = 140.0;
			LedgeA.HalfWidth = 85.0;
			LedgeB.TryRadius = 400.0;
			LedgeB.HalfDepth = 180.0;
			LedgeB.HalfWidth = 250.0;

			PadA = PlaceLedgePad(Director, LedgeA.Top, 150.f, 150.f);
			PadStartB = PlaceLedgePad(Director, LedgeB.Start, 160.f, 160.f);
			PadB = PlaceLedgePad(Director, LedgeB.Top, 200.f, 360.f);
			if (!PadA.IsValid() || !PadStartB.IsValid() || !PadB.IsValid())
			{
				return false;
			}
			SetGate(PadA, EDrillGateState::Active);
			MarkGate(Director, PadA);
			SpawnWitness(Director, LedgeA.Top, 160.0);
			SpawnWitness(Director, LedgeB.Top, 190.0);
			return true;
		}

		virtual void OnStep(const FDrillContext& Context) override
		{
			const bool bPartB = IsStep(TEXT("PowerCharge")) || IsStep(TEXT("ReachLedgeB"));
			if (IsStep(TEXT("PowerCharge")))
			{
				Context.Director.SetCheckpoint(LedgeB.Start);
			}
			const bool bCharging = IsStep(TEXT("PowerCharge"));
			SetGate(PadA, bPartB ? EDrillGateState::Hidden : EDrillGateState::Active);
			SetGate(PadStartB, bCharging ? EDrillGateState::Active : EDrillGateState::Upcoming);
			SetGate(PadB, bPartB && !bCharging ? EDrillGateState::Active : EDrillGateState::Upcoming);
			MarkGate(Context.Director, !bPartB ? PadA : bCharging ? PadStartB : PadB);
		}

		virtual void OnFrame(AShieldbreakDrillDirector& Director, const FDrillMotionFrame& Frame) override
		{
			const FLedge& Ledge = bReachedA ? LedgeB : LedgeA;
			if (Frame.HasTakenOff())
			{
				bTrying = Ledge.IsTry(Frame);
				bTucked = false;
				bPowered = Frame.LastPowerCharge > 0.f;
				Charge = Frame.LastPowerCharge;
				if (bTrying)
				{
					++(bReachedA ? TriesB : TriesA);
				}
			}
			bTucked |= bTrying && !bPowered && Frame.bFalling && !Frame.bWasCrouched && Frame.bCrouched;
			bFullyCharged |= bReachedA && !Frame.bFalling && Frame.PowerCharge >= FullCharge
				&& FVector::Dist2D(Frame.Feet, LedgeB.Start.Location) <= LedgeB.TryRadius;
			if (!Frame.HasLanded() || !bTrying)
			{
				return;
			}
			bTrying = false;
			const bool bOnTop = Ledge.IsOnTop(Frame.Feet);
			if (!bReachedA)
			{
				if (bOnTop && bTucked)
				{
					bReachedA = true;
				}
				else if (TriesA == 1 && !bTucked && !bPowered)
				{
					// The step before the crouch prompt asks for a plain jump, so a first one that falls short is free.
					bFreeTry = true;
				}
				else if (!bTucked)
				{
					Director.ReportMiss(EDrillReason::JumpedFlat);
				}
				return;
			}
			if (bOnTop && bPowered)
			{
				bReachedB = true;
				ChargeAtB = Charge;
			}
			if (!bPowered)
			{
				Director.ReportMiss(EDrillReason::PowerNotCrouched);
			}
			else if (Charge < FullCharge)
			{
				if (bOnTop)
				{
					Director.NoteReason(EDrillReason::PowerReleasedEarly);
				}
				else
				{
					Director.ReportMiss(EDrillReason::PowerReleasedEarly);
				}
			}
		}

		virtual bool IsStepDone(const FDrillContext& Context) override
		{
			if (IsStep(TEXT("JumpAtLedge")))
			{
				return TriesA > 0;
			}
			if (IsStep(TEXT("ReachLedgeA")))
			{
				return bReachedA;
			}
			if (IsStep(TEXT("PowerCharge")))
			{
				return bFullyCharged || bReachedB;
			}
			return IsStep(TEXT("ReachLedgeB")) && bReachedB;
		}

	public:
		virtual void Score(FDrillScoreSheet& Sheet) override
		{
			const int32 CountedA = TriesA - (bFreeTry ? 1 : 0);
			const int32 Tries = CountedA + TriesB;
			Sheet.Award(TEXT("PartA"), bReachedA && CountedA <= 1 ? 150 : 0);
			Sheet.Award(TEXT("Charge"), !bReachedB ? 0 : ChargeAtB >= FullCharge ? 150 : ChargeAtB >= FairCharge ? 75 : 0);
			Sheet.Award(TEXT("Attempts"), bReachedB ? FMath::Clamp(100 * (AttemptsForNothing - Tries) / (AttemptsForNothing - 2), 0, 100) : 0);
			if (Tries > 0)
			{
				Sheet.Notes.Add(FDrillResultLine(TEXT("Attempts"), FString::Printf(TEXT("%d"), Tries)));
			}
			if (bReachedB)
			{
				Sheet.Notes.Add(FDrillResultLine(TEXT("Charge at launch"), FString::Printf(TEXT("%d%%"), FMath::RoundToInt(ChargeAtB * 100.f))));
			}
		}

	private:
		/** An outline lying on the floor under the anchor, tilted with it. */
		static AShieldbreakDrillGate* PlaceLedgePad(AShieldbreakDrillDirector& Director, const FDrillAnchorSet& Anchor, float Length, float Width)
		{
			AShieldbreakDrillGate* const Pad = Director.PlaceGate(Anchor);
			if (!Pad)
			{
				return nullptr;
			}
			FHitResult Floor;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakDrillLedgePad), false);
			Params.AddIgnoredActor(Director.GetTrainee());
			FVector Spot = Anchor.Location;
			FVector Normal = FVector::UpVector;
			if (Director.GetWorld()->LineTraceSingleByChannel(Floor, Spot + FVector(0.0, 0.0, 50.0), Spot - FVector(0.0, 0.0, 50.0), ECC_Visibility, Params))
			{
				Spot = Floor.ImpactPoint;
				Normal = Floor.ImpactNormal;
			}
			const FVector Ahead = FVector::VectorPlaneProject(GetAhead(Anchor.Yaw), Normal).GetSafeNormal();
			Pad->PlacePad(Spot, FRotationMatrix::MakeFromXZ(Ahead, Normal).Rotator(), Length, Width);
			return Pad;
		}

		/** A harmless opponent standing past the pad: something to look up at. Only decoration, so failing to spawn is fine. */
		static void SpawnWitness(AShieldbreakDrillDirector& Director, const FDrillAnchorSet& Top, double Behind)
		{
			UWorld* const World = Director.GetWorld();
			const FVector Feet = Top.Location + GetAhead(Top.Yaw) * Behind;
			const float HalfHeight = GetDefault<AShieldbreakCharacter>()->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AShieldbreakCharacter* const Witness = World->SpawnActor<AShieldbreakCharacter>(AShieldbreakCharacter::StaticClass(),
				Feet + FVector(0.0, 0.0, HalfHeight + 10.0), FRotator(0.f, Top.Yaw + 180.f, 0.f), Params);
			if (!Witness)
			{
				return;
			}
			Director.OwnActor(Witness);
			Witness->AIControllerClass = AShieldbreakBotController::StaticClass();
			Witness->SpawnDefaultController();
			AShieldbreakBotController* const Bot = Cast<AShieldbreakBotController>(Witness->GetController());
			if (!Bot)
			{
				return;
			}
			Director.OwnActor(Bot);
			Bot->SetDrillOrder(EDrillBotOrder::Hold, FDrillOrderParams());
			if (AShieldbreakPlayerState* const State = Bot->GetPlayerState<AShieldbreakPlayerState>())
			{
				const uint8 Team = ShieldbreakTeams::GetTeam(Director.GetTraineeController()) == ShieldbreakTeams::Blue
					? ShieldbreakTeams::Red : ShieldbreakTeams::Blue;
				State->SetPlayerName(TEXT("Target"));
				State->SetTeamId(Team);
				State->SetPlayerColor(ShieldbreakTeams::GetTeamColor(Team), Team);
			}
		}

		FLedge LedgeA;
		FLedge LedgeB;
		TWeakObjectPtr<AShieldbreakDrillGate> PadA;
		TWeakObjectPtr<AShieldbreakDrillGate> PadStartB;
		TWeakObjectPtr<AShieldbreakDrillGate> PadB;

		int32 TriesA = 0;
		int32 TriesB = 0;
		/** The very first jump fell short; it was the plain one the drill asked for. */
		bool bFreeTry = false;
		bool bReachedA = false;
		bool bFullyCharged = false;
		bool bReachedB = false;
		float ChargeAtB = 0.f;
		/** The jump in the air right now. */
		bool bTrying = false;
		bool bTucked = false;
		bool bPowered = false;
		float Charge = 0.f;
	};
}

TUniquePtr<FShieldbreakDrillLogic> MakeShieldbreakMovementDrillLogic(FName DrillId)
{
	using namespace ShieldbreakMovementDrillPrivate;
	if (DrillId == FName(TEXT("D03")))
	{
		return MakeUnique<FSlideDrill>();
	}
	if (DrillId == FName(TEXT("D04")))
	{
		return MakeUnique<FCarryDrill>();
	}
	if (DrillId == FName(TEXT("D05")))
	{
		return MakeUnique<FLedgeDrill>();
	}
	return nullptr;
}
