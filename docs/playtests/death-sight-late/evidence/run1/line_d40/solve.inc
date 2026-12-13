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
	// Bot matches showed 6-20 frames with the camera inside a living soldier who walked up to or past the body (the
	// sweep below stops in front of them, but the camera eased there over ~0.2 s while they walked through it). A spot
	// counts as inside a soldier within DeathCameraSoldierMargin of their upright capsule, now or where their velocity
	// takes them over the next few frames, since they may move after this tick. OutTop: just above that soldier.
	const bool bClearSoldiers = CVarDeathCamClearSoldiers.GetValueOnGameThread() != 0;
	// Point within Margin of an upright capsule centred at Centre.
	auto InCapsule = [](const FVector& Point, const FVector& Centre, const UCapsuleComponent* Capsule, float Margin)
	{
		const float Radius = Capsule->GetScaledCapsuleRadius() + Margin;
		const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight() + Margin;
		const FVector Offset = Point - Centre;
		const float Z = FMath::Max(0.f, FMath::Abs(static_cast<float>(Offset.Z)) - (HalfHeight - Radius));
		return FVector2D(Offset.X, Offset.Y).SizeSquared() + Z * Z < Radius * Radius;
	};
	auto LiveSoldierCapsule = [this](const AShieldbreakCharacter* Other) -> const UCapsuleComponent*
	{
		return Other != this && Other->IsAlive() && !Other->IsActorBeingDestroyed() ? Other->GetCapsuleComponent() : nullptr;
	};
	auto InsideSoldier = [&](const FVector& Point, float& OutTop)
	{
		if (!bClearSoldiers)
		{
			return false;
		}
		for (TActorIterator<AShieldbreakCharacter> It(GetWorld()); It; ++It)
		{
			const UCapsuleComponent* Capsule = LiveSoldierCapsule(*It);
			if (!Capsule)
			{
				continue;
			}
			const FVector Lead = It->GetVelocity() * DeathCameraSoldierLookahead;
			for (const float Ahead : { 0.f, 0.5f, 1.f })
			{
				const FVector Centre = Capsule->GetComponentLocation() + Lead * Ahead;
				if (InCapsule(Point, Centre, Capsule, DeathCameraSoldierMargin))
				{
					OutTop = static_cast<float>(Centre.Z) + Capsule->GetScaledCapsuleHalfHeight() + DeathCameraSoldierMargin + 1.f;
					return true;
				}
			}
		}
		return false;
	};
	if (bClearSoldiers)
	{
		// Someone standing over the body: every sweep started inside them and stopped at the pivot, so the camera sat
		// inside them for as long as they stood there. Sweep past them instead; InsideSoldier still keeps the spot clear.
		for (TActorIterator<AShieldbreakCharacter> It(GetWorld()); It; ++It)
		{
			const UCapsuleComponent* Capsule = LiveSoldierCapsule(*It);
			if (Capsule && InCapsule(Pivot, Capsule->GetComponentLocation(), Capsule, Sphere.GetSphereRadius()))
			{
				Params.AddIgnoredActor(*It);
			}
		}
	}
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
		}
		else
		{
			OutLocation = Wanted;
		}
		// A side whose spot is inside a living soldier is no use, however far it reaches.
		float Top = 0.f;
		return InsideSoldier(OutLocation, Top) ? 0.f : static_cast<float>(FVector::Dist(Pivot, OutLocation));
	};

	// Falls back to the first side if every side is blocked (Clearance only fills it in for a clearer side).
	FVector Desired = Candidate(0);
	const float Full = FVector::Dist(Pivot, Desired);
	// Keep the current side while it stays mostly clear, so the camera doesn't hop between sides as the body rolls.
	const int32 PreviousSide = DeathCameraSide;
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
	FVector Location = bSnap ? Desired : FMath::VInterpTo(Current, Desired, DeltaSeconds, 5.f);
	if (!bSnap && bClearSoldiers && PreviousSide >= 0 && DeathCameraSide != PreviousSide)
	{
		// Both spots are swept clear from the pivot, but the straight ease between them is not: round a pillar it
		// carried the eye through the pillar for ~0.25 s. Sweep that path once, on the frame the side changes, and
		// cut to the new spot if anything solid is in the way. Soldiers are left to InsideSoldier below. Any side
		// change counts, not just one a soldier forced: a ragdoll sliding past a wall drives the same turn.
		// The pillar that cost us the old side can also sit inside the turn without touching the path, and then hides
		// the body for the first frames of the ease. If the path is clear, sweep once more from the pivot a quarter of
		// the way along it (about where the first frames of the ease look from) and cut on a hit too.
		FCollisionQueryParams PathParams = Params;
		for (TActorIterator<AShieldbreakCharacter> It(GetWorld()); It; ++It)
		{
			if (LiveSoldierCapsule(*It))
			{
				PathParams.AddIgnoredActor(*It);
			}
		}
		FHitResult PathHit;
		if (GetWorld()->SweepSingleByChannel(PathHit, Current, Desired, FQuat::Identity, ECC_Camera, Sphere, PathParams)
			|| [&] { const int32 N = int32(FVector::Dist(Current, Desired) / (2.f * Sphere.GetSphereRadius())) + 1; for (int32 I = 1; I < N; ++I) { if (GetWorld()->SweepSingleByChannel(PathHit, Pivot, Current + (Desired - Current) * (float(I) / N), FQuat::Identity, ECC_Camera, FCollisionShape(), PathParams)) { return true; } } return false; }())
		{
			Location = Desired;
		}
	}
	float SoldierTop = 0.f;
	if (InsideSoldier(Location, SoldierTop))
	{
		// Easing would hold the eye inside them for several frames: cut to the clear spot instead.
		Location = Desired;
		if (InsideSoldier(Location, SoldierTop))
		{
			// Nowhere round the body is clear (someone standing over it): look down from just above their head.
			Location.Z = SoldierTop;
		}
	}
	DeathCamera->SetActorLocationAndRotation(Location, (Pivot - Location).Rotation());
}
