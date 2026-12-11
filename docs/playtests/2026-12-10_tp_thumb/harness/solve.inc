	/** One servo step of every grip joint of one hand (see CVarGripContact). Curls are degrees toward the palm,
	 *  kept within [MinCurl, MaxCurls[i]]. Returns how many fingers were crossing the gun this frame.
	 *  ThumbBaseEscapeMax > 0 (right hand only, see sb.GripThumbBaseEscape): a crossing thumb base escapes up to that
	 *  curl, ranking bends by its own bone first. Counting the whole thumb let a bend that cleared the base but moved
	 *  the tip onto the receiver tie with no bend, so the base never moved. */
	int32 SolveGripContact(const USkeletalMeshComponent* Mesh, const TArray<UPrimitiveComponent*, TInlineAllocator<2>>& Parts, bool bLeft,
		float* Curls, float MinCurl, const float* MaxCurls, float DeltaSeconds, float ThumbBaseEscapeMax)
	{
		const FVector Normal = PalmNormal(Mesh, bLeft);
		if (Normal.IsNearlyZero() || Parts.Num() == 0)
		{
			return 0;
		}
		const float Skin = FMath::Max(0.f, CVarGripSkin.GetValueOnGameThread());
		const float Step = FMath::Clamp(DeltaSeconds * 300.f, 1.f, 8.f);
		const TCHAR* const* Bones = bLeft ? ShieldbreakGrip::LeftBones : ShieldbreakGrip::RightBones;
		int32 Crossing = 0;
		for (int32 Finger = 0; Finger < 5; ++Finger)
		{
			FVector P[4];
			if ((!bLeft && Finger == 0) || !FingerPoints(Mesh, Bones, Finger, P))
			{
				continue;
			}
			bool bFingerCrossing = false;
			for (int32 J = 0; J < 3; ++J)
			{
				float& Curl = Curls[Finger * 3 + J];
				bool bNow = false;
				for (int32 K = J; K < 3 && !bNow; ++K)
				{
					bNow = SegmentHits(Parts, P[K], P[K + 1], Skin);
				}
				if (bNow)
				{
					bool bPenetrating = false;
					for (int32 K = J; K < 3 && !bPenetrating; ++K)
					{
						bPenetrating = SegmentHits(Parts, P[K], P[K + 1], 0.f);
					}
					// A skin-radius touch is a resting contact. Only a crossing needs
					// the escape search; repeatedly searching at rest wastes frame time.
					if (!bPenetrating) { continue; }
					bFingerCrossing = true;
					// Opening is not always the escape direction (a wrapped thumb or
					// middle finger can open back through the receiver). Look both ways
					// for a less obstructed bend, then approach it at the servo speed.
					const FVector Along = J == 2 ? P[2] - P[1] : P[J + 1] - P[J];
					const FVector Axis = FVector::CrossProduct(Along.GetSafeNormal(), Normal).GetSafeNormal();
					// The right thumb's base (see ThumbBaseEscapeMax): its own bone outranks the rest (score 4 per
					// crossing beats the at most 3 the whole thumb can add).
					const bool bThumbBase = !bLeft && Finger == 4 && J == 0 && ThumbBaseEscapeMax > 0.f;
					auto Score = [&](const FVector (&Q)[4])
					{
						int32 Crossings = 0;
						for (int32 K = J; K < 3; ++K) { Crossings += SegmentHits(Parts, Q[K], Q[K + 1], 0.f) ? ((bThumbBase && K == J) ? 4 : 1) : 0; }
						return Crossings;
					};
					// Escape centre-line crossings with cheap triangle rays. The normal
					// closing prediction still uses skin-radius sweeps for resting contact.
					int32 BestScore = Score(P);
					float BestCurl = Curl;
					const float MaxCurl = bThumbBase ? FMath::Max(MaxCurls[Finger * 3 + J], ThumbBaseEscapeMax) : MaxCurls[Finger * 3 + J];
					const int32 Samples = FMath::CeilToInt(FMath::Max(Curl - MinCurl, MaxCurl - Curl) / 8.f);
					for (int32 Sample = 1; Sample <= Samples && BestScore > 0 && !Axis.IsNearlyZero(); ++Sample)
					{
						for (const float Sign : { -1.f, 1.f })
						{
							const float Candidate = FMath::Clamp(Curl + Sign * Sample * 8.f, MinCurl, MaxCurl);
							const FQuat Turn(Axis, FMath::DegreesToRadians(Candidate - Curl));
							FVector Q[4] = { P[0], P[1], P[2], P[3] };
							for (int32 K = J + 1; K < 4; ++K) { Q[K] = P[J] + Turn.RotateVector(P[K] - P[J]); }
							const int32 CandidateScore = Score(Q);
							if (CandidateScore < BestScore) { BestScore = CandidateScore; BestCurl = Candidate; }
							if (BestScore == 0) { break; }
						}
					}
					const float Change = FMath::Clamp(BestCurl - Curl, -Step * 1.5f, Step * 1.5f);
					Curl += Change;
					const FQuat Turn(Axis, FMath::DegreesToRadians(Change));
					for (int32 K = J + 1; K < 4; ++K) { P[K] = P[J] + Turn.RotateVector(P[K] - P[J]); }
					continue;
				}
				if (Curl >= MaxCurls[Finger * 3 + J])
				{
					continue;
				}
				// Would one more step toward the palm still be clear?
				const FVector Along = J == 2 ? P[2] - P[1] : P[J + 1] - P[J];
				const FVector Axis = FVector::CrossProduct(Along.GetSafeNormal(), Normal).GetSafeNormal();
				if (Axis.IsNearlyZero())
				{
					continue;
				}
				const FQuat Turn(Axis, FMath::DegreesToRadians(Step));
				FVector Q[4] = { P[0], P[1], P[2], P[3] };
				for (int32 K = J + 1; K < 4; ++K)
				{
					Q[K] = P[J] + Turn.RotateVector(P[K] - P[J]);
				}
				bool bBlocked = false;
				for (int32 K = J; K < 3 && !bBlocked; ++K)
				{
					bBlocked = SegmentHits(Parts, Q[K], Q[K + 1], Skin);
				}
				if (!bBlocked)
				{
					Curl = FMath::Min(MaxCurls[Finger * 3 + J], Curl + Step);
					for (int32 K = J + 1; K < 4; ++K) { P[K] = Q[K]; }
				}
			}
			Crossing += bFingerCrossing ? 1 : 0;
		}
		return Crossing;
	}
