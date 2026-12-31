// Drill orders: what a practice drill's opponent does instead of playing (AShieldbreakBotController::SetDrillOrder). The
// normal bot is untouched: its Tick only comes here while an order other than Duel is set.
//
// To add an order: give it a case in TickDrillOrder. Everything the match bot has (Perceive, UpdateAim, UpdateMovement,
// UpdateCombat) can be called from there.

#include "AI/ShieldbreakBotController.h"

#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Player/ShieldbreakCharacter.h"
#include "Shield/ShieldHealthComponent.h"
#include "UI/ShieldbreakHUD.h"
#include "Weapons/ShieldbreakWeapon.h"
#include "Weapons/ShieldbreakWeaponClasses.h"

namespace ShieldbreakBotDrillPrivate
{
	constexpr float PerceiveSeconds = 0.15f;
	/** A strafe leg, as in the match bot's fight. */
	constexpr float StrafeLegMin = 0.4f;
	constexpr float StrafeLegMax = 1.4f;
	/** Look this far to the side for a wall or a drop before stepping there: drills stand on narrow walkways. */
	constexpr double StrafeWallReach = 90.0;
	constexpr double StrafeEdgeReach = 130.0;
	constexpr double StrafeDropAllowed = 60.0;
	/** Added to the pause between shots, so a press never lands a moment before the gun is ready. */
	constexpr float ShotSlack = 0.05f;

	bool IsSideStepSafe(const AShieldbreakCharacter& Bot, const FVector& Direction)
	{
		const UWorld* const World = Bot.GetWorld();
		if (!World)
		{
			return false;
		}
		const FVector Center = Bot.GetActorLocation();
		FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldbreakBotDrillStrafe), false, &Bot);
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, Center, Center + Direction * StrafeWallReach, ECC_Visibility, Params))
		{
			return false;
		}
		const FVector Over = Center + Direction * StrafeEdgeReach;
		return World->LineTraceSingleByChannel(Hit, Over, Over - FVector(0.0, 0.0, Bot.GetSimpleCollisionHalfHeight() + StrafeDropAllowed),
			ECC_Visibility, Params);
	}
}

void AShieldbreakBotController::SetDrillOrder(EDrillBotOrder NewOrder, const FDrillOrderParams& NewParams)
{
	DrillOrderParams = NewParams;
	if (NewOrder == DrillOrder)
	{
		return;
	}
	DrillOrder = NewOrder;
	NextDrillShotTime = 0.f;
	DrillContactTime = -1.f;
	DrillStandStill();
	// Whatever it was chasing, aiming at or walking to belonged to the old order.
	ResetState();
}

AShieldbreakCharacter* AShieldbreakBotController::FindDrillTrainee() const
{
	// Drills are a local session, so the trainee is this machine's player.
	const UWorld* const World = GetWorld();
	const APlayerController* const PC = World ? World->GetFirstPlayerController() : nullptr;
	AShieldbreakCharacter* const Trainee = PC ? Cast<AShieldbreakCharacter>(PC->GetPawn()) : nullptr;
	return Trainee && Trainee->IsAlive() ? Trainee : nullptr;
}

void AShieldbreakBotController::TickDrillOrder(float DeltaSeconds)
{
	AShieldbreakCharacter* const Trainee = FindDrillTrainee();
	switch (DrillOrder)
	{
	case EDrillBotOrder::Sentry:
		DrillSentry(Trainee, DeltaSeconds);
		break;

	case EDrillBotOrder::StrafeOnly:
		if (DrillOrderParams.bWalkToTarget)
		{
			if ((GetBot()->GetActorLocation() - DrillOrderParams.Target).Size2D() > 35.0)
			{
				MoveToward(DrillOrderParams.Target, DrillOrderParams.StrafeScale);
			}
			break;
		}
		PerceiveTimer -= DeltaSeconds;
		if (PerceiveTimer <= 0.f)
		{
			PerceiveTimer = ShieldbreakBotDrillPrivate::PerceiveSeconds;
			Perceive();
		}
		if (Target.IsValid())
		{
			UpdateAim(DeltaSeconds);
		}
		else if (Trainee)
		{
			DrillFace(Trainee->GetActorLocation(), DeltaSeconds); // turning toward them is what lets it see them
		}
		DrillStrafe(DeltaSeconds);
		DrillFire();
		break;

	case EDrillBotOrder::Hold:
	default: // orders without rules yet are harmless
		DrillStandStill();
		if (!DrillOrderParams.bFacePlayer)
		{
			SetControlRotation(FRotator(0.f, DrillOrderParams.FacingYaw, 0.f));
		}
		else if (Trainee)
		{
			DrillFace(Trainee->GetActorLocation() + FVector(0.0, 0.0, 20.0), DeltaSeconds);
		}
		break;
	}
}

/** Lets go of everything the bot may be holding down. */
void AShieldbreakBotController::DrillStandStill()
{
	AShieldbreakCharacter* const Bot = GetBot();
	if (!Bot || !Bot->IsAlive())
	{
		return;
	}
	if (AShieldbreakWeapon* const Weapon = Bot->GetCurrentWeapon(); Weapon && Weapon->IsFiring())
	{
		Weapon->CancelCharge(); // letting go of a charged gun would fire it
		Bot->StopFire();
	}
	bFiring = false;
	Bot->StopJumping();
	Bot->SetSprinting(false);
	if (Bot->bIsCrouched)
	{
		Bot->StopCrouchOrSlide();
	}
}

void AShieldbreakBotController::DrillFace(const FVector& Point, float DeltaSeconds)
{
	const AShieldbreakCharacter* const Bot = GetBot();
	if (!Bot)
	{
		return;
	}
	const FRotator Wanted = (Point - Bot->GetAimOrigin()).Rotation();
	FRotator NewRotation = FMath::RInterpConstantTo(GetControlRotation(), Wanted, DeltaSeconds, GetProfile().TurnSpeed);
	NewRotation.Pitch = FMath::ClampAngle(NewRotation.Pitch, -80.f, 80.f);
	NewRotation.Roll = 0.f;
	SetControlRotation(NewRotation);
}

/** Side to side across the target's view, like the match bot's strafe but without its hops, crouches and closing in. */
void AShieldbreakBotController::DrillStrafe(float DeltaSeconds)
{
	using namespace ShieldbreakBotDrillPrivate;

	AShieldbreakCharacter* const Bot = GetBot();
	const AShieldbreakCharacter* const Enemy = Target.Get();
	if (!Bot || !Enemy || !bTargetVisible)
	{
		return;
	}
	const FVector ToEnemy = (Enemy->GetActorLocation() - Bot->GetActorLocation()).GetSafeNormal2D();
	const FVector Side(-ToEnemy.Y, ToEnemy.X, 0.0);

	StrafeTimer -= DeltaSeconds;
	if (StrafeTimer <= 0.f)
	{
		StrafeTimer = FMath::FRandRange(StrafeLegMin, StrafeLegMax);
		StrafeDir = -StrafeDir;
	}
	if (!IsSideStepSafe(*Bot, Side * StrafeDir))
	{
		if (!IsSideStepSafe(*Bot, Side * -StrafeDir))
		{
			return;
		}
		StrafeTimer = FMath::FRandRange(StrafeLegMin, StrafeLegMax);
		StrafeDir = -StrafeDir;
	}
	Bot->AddMovementInput(Side * StrafeDir, DrillOrderParams.StrafeScale);
}

/** One trigger pull at a time, FireIntervalScale apart. The same reaction, aim and range rules as the match bot. */
void AShieldbreakBotController::DrillFire()
{
	AShieldbreakCharacter* const Bot = GetBot();
	AShieldbreakWeapon* const Weapon = Bot ? Bot->GetCurrentWeapon() : nullptr;
	if (!Weapon)
	{
		return;
	}
	if (bFiring)
	{
		// The press was last tick. A burst finishes by itself.
		Bot->StopFire();
		bFiring = false;
	}
	const AShieldbreakCharacter* const Enemy = Target.Get();
	const FShieldbreakWeaponStats& Stats = Weapon->GetStats();
	if (!DrillOrderParams.bFire || !Enemy || !bTargetVisible || Now() < NextDrillShotTime || Weapon->IsReloading()
		|| Stats.FireMode == EShieldbreakFireMode::Charge)
	{
		return;
	}
	const FSkillProfile Profile = GetProfile();
	const float Distance = static_cast<float>(FVector::Dist(Bot->GetActorLocation(), Enemy->GetActorLocation()));
	const FVector ToAim = (TargetAimPoint - Bot->GetAimOrigin()).GetSafeNormal();
	const float AngleOff = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(ToAim, GetControlRotation().Vector())), -1.f, 1.f)));
	const float Allowed = Weapon->GetCurrentSpreadDegrees() + Profile.FireMargin + 1200.f / FMath::Max(Distance, 300.f);
	if (Now() - TargetAcquiredTime < Profile.Reaction || AngleOff > Allowed || Distance > Stats.Range)
	{
		return;
	}
	Bot->StartFire();
	bFiring = true;
	const float Pause = Stats.TimeBetweenShots + Stats.BurstInterval * FMath::Max(0, Stats.BurstCount - 1);
	NextDrillShotTime = Now() + Pause * FMath::Max(1.f, DrillOrderParams.FireIntervalScale) + ShieldbreakBotDrillPrivate::ShotSlack;
}

// A tracker blip is perceived even through cover. A shot additionally needs LOS,
// a settled Heroic aim and enough shield to absorb an entire Sidearm round.
void AShieldbreakBotController::DrillSentry(AShieldbreakCharacter* Trainee, float DeltaSeconds)
{
	AShieldbreakCharacter* Soldier = GetBot();
	if (!Soldier) { return; }
	APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
	const AShieldbreakHUD* Tracker = Viewer ? Cast<AShieldbreakHUD>(Viewer->GetHUD()) : nullptr;
	if (!Tracker) { Tracker = GetDefault<AShieldbreakHUD>(); }
	bool bDetected = false;
	if (Trainee)
	{
		const FVector Offset = Trainee->GetActorLocation() - Soldier->GetActorLocation();
		const FVector Velocity = Trainee->GetVelocity();
		const float CamoRange = Velocity.Size2D() < 60.0 ? 450.f : 1800.f;
		bDetected = Offset.Size2D() <= Tracker->MotionTrackerRange && Tracker->ShowsTrackerMotion(Velocity)
			&& (!Trainee->IsCamouflaged() || Offset.Size() <= CamoRange);
		if (bDetected)
		{
			DrillContactTime = Now();
			DrillContactSpeed = static_cast<float>(Velocity.Size2D());
		}
	}
	const AWeapon_Sidearm* Sidearm = Cast<AWeapon_Sidearm>(Soldier->GetCurrentWeapon());
	if (!bDetected || !Sidearm || !CanSee(Trainee, TargetAimPoint)
		|| Trainee->GetShieldHealth()->GetShield() < Sidearm->GetStats().Damage)
	{
		DrillStandStill();
		Target.Reset();
		bTargetVisible = false;
		TrackingTime = 0.f;
		const float Yaw = DrillOrderParams.FacingYaw + 35.f * FMath::Sin(Now() * 0.6f);
		SetControlRotation(FMath::RInterpConstantTo(GetControlRotation(), FRotator(0, Yaw, 0), DeltaSeconds, 25.f));
		return;
	}
	if (!bTargetVisible) { TargetAcquiredTime = Now(); }
	Target = Trainee;
	bTargetVisible = true;
	UpdateAim(DeltaSeconds);
	DrillFire();
}
