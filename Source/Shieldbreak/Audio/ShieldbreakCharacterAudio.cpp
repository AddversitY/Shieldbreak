#include "Audio/ShieldbreakCharacterAudio.h"

#include "Audio/ShieldbreakSFX.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "Player/ShieldbreakMovementComponent.h"
#include "Shield/ShieldHealthComponent.h"
#include "Visuals/ShieldbreakBodyAnimator.h"

UShieldbreakCharacterAudio::UShieldbreakCharacterAudio()
{
	PrimaryComponentTick.bCanEverTick = true;
	// Every frame: footsteps are timed from distance travelled and must land on time.
	PrimaryComponentTick.TickInterval = 0.f;
}

void UShieldbreakCharacterAudio::BeginPlay()
{
	Super::BeginPlay();

	if (GetWorld() && GetWorld()->GetNetMode() == NM_DedicatedServer)
	{
		SetComponentTickEnabled(false);
		return;
	}

	// Load the imported combat banks once, before the first shot (cheap after the first character).
	FShieldbreakSFX::Preload();

	UShieldHealthComponent* ShieldComponent = GetOwner() ? GetOwner()->FindComponentByClass<UShieldHealthComponent>() : nullptr;
	if (!ShieldComponent)
	{
		return;
	}

	ObservedShield = ShieldComponent;
	LastShieldValue = ShieldComponent->GetShield();
	ShieldComponent->OnShieldChanged.AddUniqueDynamic(this, &UShieldbreakCharacterAudio::HandleShieldChanged);
	ShieldComponent->OnShieldBroken.AddUniqueDynamic(this, &UShieldbreakCharacterAudio::HandleShieldBroken);
	ShieldComponent->OnBreakPulse.AddUniqueDynamic(this, &UShieldbreakCharacterAudio::HandleBreakPulse);
	ShieldComponent->OnVentResult.AddUniqueDynamic(this, &UShieldbreakCharacterAudio::HandleVentResult);
	ShieldComponent->OnDeath.AddUniqueDynamic(this, &UShieldbreakCharacterAudio::HandleDeath);
}

void UShieldbreakCharacterAudio::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopRechargeWhine();

	if (UShieldHealthComponent* ShieldComponent = ObservedShield.Get())
	{
		ShieldComponent->OnShieldChanged.RemoveAll(this);
		ShieldComponent->OnShieldBroken.RemoveAll(this);
		ShieldComponent->OnBreakPulse.RemoveAll(this);
		ShieldComponent->OnVentResult.RemoveAll(this);
		ShieldComponent->OnDeath.RemoveAll(this);
	}

	Super::EndPlay(EndPlayReason);
}

void UShieldbreakCharacterAudio::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	TickFootsteps(DeltaTime);

	// Danger cue for the owning player: one alarm beep, repeated fast while the shield is low or gone. It stops as soon
	// as the shield starts recharging (the recharge whine takes over).
	const UShieldHealthComponent* ShieldComponent = ObservedShield.Get();
	const UWorld* World = GetWorld();
	if (!ShieldComponent || !World || ShieldComponent->IsDead() || !IsLocalPlayer())
	{
		return;
	}

	// A failed Vent can reset the timer without a false -> true recharge event.
	// Reconcile once after notifications, even when the result and drop arrive on different frames.
	const bool bRecharging = ShieldComponent->IsRecharging() && ShieldComponent->GetShield() < ShieldComponent->GetMaxShield();
	if (bRecharging)
	{
		// If the RPC arrived first, the old Vent window is still visible. Wait for
		// the replicated Vent consumption or the shield drop that stopped our sound.
		const bool bRestart = bPendingRechargeRestart && (!RechargeWhine || ShieldComponent->GetVentMarkerPosition() < 0.f);
		if (!bWasRecharging || bRestart)
		{
			StopRechargeWhine();
			RechargeWhine = FShieldbreakSFX::Play2D(this, EShieldbreakSound::ShieldRecharge, 0.7f);
			bRestartedThisRecharge = bRestart || ShieldComponent->GetVentMarkerPosition() < 0.f;
			bPendingRechargeRestart = false;
		}
		bWasRecharging = true;
		return; // A finished or culled one-shot must never re-enable the alarm.
	}
	if (bWasRecharging)
	{
		StopRechargeWhine();
		bWasRecharging = false;
		bPendingRechargeRestart = false;
		bRestartedThisRecharge = false;
	}

	const float Now = World->GetTimeSeconds();
	const float Fraction = ShieldComponent->GetShield() / FMath::Max(ShieldComponent->GetMaxShield(), 1.f);
	if (Fraction < LowShieldFraction && Now >= NextBeepTime)
	{
		NextBeepTime = Now + LowShieldBeepInterval;
		FShieldbreakSFX::Play2D(this, EShieldbreakSound::ShieldLowBeep, 0.55f);
	}
}

bool UShieldbreakCharacterAudio::IsLocalPlayer() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	return Pawn && Pawn->IsLocallyControlled() && Pawn->IsPlayerControlled();
}

void UShieldbreakCharacterAudio::PlayMovementSound(EShieldbreakSound Sound, float Volume)
{
	if (Sound == EShieldbreakSound::Footstep) { ++FootstepCount; }
	if (IsLocalPlayer())
	{
		FShieldbreakSFX::Play2D(this, Sound, Volume * 0.45f);
	}
	else if (const ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		const float HalfHeight = Character->GetSimpleCollisionHalfHeight();
		FShieldbreakSFX::PlayAt(this, Sound, Character->GetActorLocation() - FVector(0.f, 0.f, HalfHeight), Volume);
	}
}

UAudioComponent* UShieldbreakCharacterAudio::PlayMovementSoundTracked(EShieldbreakSound Sound, float Volume)
{
	if (IsLocalPlayer())
	{
		return FShieldbreakSFX::Play2D(this, Sound, Volume * 0.45f);
	}
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	return Character ? FShieldbreakSFX::PlayAttached(Character->GetRootComponent(), Sound, Volume) : nullptr;
}

void UShieldbreakCharacterAudio::StopSlideSound()
{
	if (SlideSound && SlideSound->IsPlaying())
	{
		SlideSound->FadeOut(0.18f, 0.f);
	}
	SlideSound = nullptr;
}

void UShieldbreakCharacterAudio::TickFootsteps(float DeltaTime)
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	const UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	const UShieldHealthComponent* ShieldComponent = ObservedShield.Get();
	if (!Movement || (ShieldComponent && ShieldComponent->IsDead()))
	{
		StopSlideSound();
		bWasSliding = false;
		return;
	}

	// The slide scrapes for as long as it lasts (the sound is a 1.5 s scrape that eases off; a short slide fades it).
	const UShieldbreakMovementComponent* SlideMovement = Cast<UShieldbreakMovementComponent>(Movement);
	const bool bSliding = SlideMovement && SlideMovement->IsSliding();
	const float Speed = Movement->Velocity.Size2D();
	if (bSliding)
	{
		const float Target = FMath::Clamp((Speed - 600.f) / 850.f, 0.f, 1.f);
		if (!bWasSliding)
		{
			StopSlideSound();
			SlideSpeedAlpha = Target;
			const float Volume = FMath::Lerp(0.5f, 0.9f, Target);
			SlideSound = PlayMovementSoundTracked(EShieldbreakSound::Slide, Volume);
			++SlideSoundCount;
			if (SlideSound)
			{
				// Preserve the owner mix and per-play bank jitter through every update.
				SlideVolumeScale = SlideSound->VolumeMultiplier / Volume;
				SlideBasePitch = SlideSound->PitchMultiplier;
			}
		}
		if (SlideSound && SlideSound->IsPlaying() && (!bWasSliding || SlideSpeedAlpha != Target))
		{
			SlideSpeedAlpha = FMath::FInterpTo(SlideSpeedAlpha, Target, DeltaTime, 14.f);
			SlideSound->SetVolumeMultiplier(SlideVolumeScale * FMath::Lerp(0.5f, 0.9f, SlideSpeedAlpha));
			SlideSound->SetPitchMultiplier(SlideBasePitch * FMath::Lerp(0.88f, 1.f, SlideSpeedAlpha));
		}
	}
	else if (bWasSliding)
	{
		StopSlideSound();
	}
	bWasSliding = bSliding;

	if (Movement->IsFalling())
	{
		// Leaving the ground upward fast is a jump (walking off a ledge starts at about zero): a soft push-off rattle.
		if (!bWasFalling && Movement->Velocity.Z > 250.f)
		{
			PlayMovementSound(EShieldbreakSound::Jump, 0.7f);
			++JumpSoundCount;
		}
		bWasFalling = true;
		FallSpeed = FMath::Max(FallSpeed, -Movement->Velocity.Z);
		StrideDistance = 0.f;
		return;
	}

	if (bWasFalling)
	{
		bWasFalling = false;
		// Landing weight scales with how fast you came down; tiny hops just get a step.
		if (FallSpeed > 350.f)
		{
			PlayMovementSound(EShieldbreakSound::Land, FMath::GetMappedRangeValueClamped(FVector2D(350.f, 1400.f), FVector2D(0.45f, 1.f), FallSpeed));
		}
		else if (FallSpeed > 100.f)
		{
			PlayMovementSound(EShieldbreakSound::Footstep, 0.6f);
		}
		FallSpeed = 0.f;
		StrideDistance = 0.f;
		return;
	}
	FallSpeed = 0.f;

	if (!Movement->IsMovingOnGround() || Speed < 120.f || bSliding)
	{
		// Standing still resets the cadence so the first step after moving lands quickly.
		StrideDistance = FMath::Min(StrideDistance, StrideWalk * 0.6f);
		return;
	}

	// The local player hears each step on the first-person gun's footfall (the bottom of its bob), so the sound and
	// the dip land together. The bob's cadence uses the same stride lengths (UShieldbreakBodyAnimator::StrideFor).
	const UShieldbreakBodyAnimator* Animator = IsLocalPlayer() ? Character->FindComponentByClass<UShieldbreakBodyAnimator>() : nullptr;
	if (Animator && Animator->HasFirstPersonArms())
	{
		const int32 Footfalls = Animator->GetFootfallCount();
		if (SeenFootfalls >= 0 && Footfalls != SeenFootfalls)
		{
			const float Volume = Character->bIsCrouched ? 0.3f : FMath::GetMappedRangeValueClamped(FVector2D(300.f, 1000.f), FVector2D(0.55f, 0.9f), Speed);
			PlayMovementSound(EShieldbreakSound::Footstep, Volume);
		}
		SeenFootfalls = Footfalls;
		return;
	}
	// Everyone else, while their body is drawn: each step lands on the foot plant you see.
	const UShieldbreakBodyAnimator* BodyAnimator = Animator ? nullptr : Character->FindComponentByClass<UShieldbreakBodyAnimator>();
	if (BodyAnimator && BodyAnimator->AreTPFootfallsLive())
	{
		const int32 Plants = BodyAnimator->GetTPFootfallCount();
		if (SeenTPFootfalls >= 0 && Plants != SeenTPFootfalls)
		{
			++PlantFootstepCount;
			const float Volume = Character->bIsCrouched ? 0.3f : FMath::GetMappedRangeValueClamped(FVector2D(300.f, 1000.f), FVector2D(0.55f, 0.9f), Speed);
			PlayMovementSound(EShieldbreakSound::Footstep, Volume);
		}
		SeenTPFootfalls = Plants;
		SeenFootfalls = -1;
		StrideDistance = 0.f;
		return;
	}
	SeenTPFootfalls = BodyAnimator ? BodyAnimator->GetTPFootfallCount() : -1;
	SeenFootfalls = -1;

	StrideDistance += Speed * DeltaTime;
	const float Stride = FMath::GetMappedRangeValueClamped(FVector2D(300.f, 1000.f), FVector2D(StrideWalk, StrideSprint), Speed);
	if (StrideDistance >= Stride)
	{
		StrideDistance -= Stride;
		const float Volume = Character->bIsCrouched ? 0.3f : FMath::GetMappedRangeValueClamped(FVector2D(300.f, 1000.f), FVector2D(0.55f, 0.9f), Speed);
		PlayMovementSound(EShieldbreakSound::Footstep, Volume);
	}
}

void UShieldbreakCharacterAudio::StopRechargeWhine()
{
	if (RechargeWhine)
	{
		RechargeWhine->Stop();
		RechargeWhine = nullptr;
	}
}

void UShieldbreakCharacterAudio::HandleShieldChanged(float NewValue, float MaxValue)
{
	// Any hit interrupts the recharge; reaching full ends it.
	if (NewValue < LastShieldValue || NewValue >= MaxValue)
	{
		StopRechargeWhine();
		bPendingRechargeRestart = NewValue < MaxValue && (bWasRecharging || bPendingRechargeRestart);
	}

	LastShieldValue = NewValue;
}

void UShieldbreakCharacterAudio::HandleShieldBroken()
{
	if (IsLocalPlayer())
	{
		FShieldbreakSFX::Play2D(this, EShieldbreakSound::ShieldPop, 0.9f);
		// The first warning beep follows the pop rather than overlapping it.
		if (const UWorld* World = GetWorld())
		{
			NextBeepTime = World->GetTimeSeconds() + 0.35f;
		}
	}
	else if (GetOwner())
	{
		FShieldbreakSFX::PlayAt(this, EShieldbreakSound::ShieldPop, GetOwner()->GetActorLocation(), 0.8f);
	}
}

void UShieldbreakCharacterAudio::HandleBreakPulse()
{
	if (GetOwner())
	{
		FShieldbreakSFX::PlayAt(this, EShieldbreakSound::BreakPulse, GetOwner()->GetActorLocation());
	}
}

void UShieldbreakCharacterAudio::HandleVentResult(bool bSuccess)
{
	if (IsLocalPlayer())
	{
		// A late result must not replay a whine already restarted by the shield drop.
		bPendingRechargeRestart = !bSuccess && !bRestartedThisRecharge;
		FShieldbreakSFX::Play2D(this, bSuccess ? EShieldbreakSound::VentSuccess : EShieldbreakSound::VentFail, 0.8f);
	}
}

void UShieldbreakCharacterAudio::HandleDeath(AController* Killer)
{
	StopRechargeWhine();
	bWasRecharging = false;
	bPendingRechargeRestart = false;
	bRestartedThisRecharge = false;
	StopSlideSound();
	if (GetOwner())
	{
		FShieldbreakSFX::PlayAt(this, EShieldbreakSound::Death, GetOwner()->GetActorLocation(), 0.8f);
	}
}
