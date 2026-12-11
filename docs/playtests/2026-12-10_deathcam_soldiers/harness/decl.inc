	constexpr float DeathCameraBack = 280.f;
	constexpr float DeathCameraUp = 140.f;
	TAutoConsoleVariable<int32> CVarDeathCamClearSoldiers(TEXT("sb.DeathCamClearSoldiers"), 1,
		TEXT("1: the death camera never sits inside a living soldier (one who walks up to the body pushes it to a clear side, or over them). 0: old easing, which a passing soldier walks straight through."));
	/** How far outside a living soldier's capsule the death camera stays, and how far ahead of their move it looks. */
	constexpr float DeathCameraSoldierMargin = 25.f;
	constexpr float DeathCameraSoldierLookahead = 0.06f;
