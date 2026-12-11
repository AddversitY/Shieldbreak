	int32 SolveGripContact(const USkeletalMeshComponent* Mesh, const TArray<UPrimitiveComponent*, TInlineAllocator<2>>& Parts, bool bLeft,
		float* Curls, float MinCurl, const float* MaxCurls, float DeltaSeconds, float ThumbBaseEscapeMax = 0.f);
	TAutoConsoleVariable<float> CVarGripThumbBaseEscape(TEXT("sb.GripThumbBaseEscape"), 65.f,
		TEXT("Third-person right thumb only: when its base bone (thumb_01_r to thumb_02_r) crosses the gun, the escape may curl that joint up to this many degrees and ranks a bend by that bone first, then the rest of the thumb (whose own joints escape next). 0: the old escape (40 degrees, all thumb bones counted together)."));
