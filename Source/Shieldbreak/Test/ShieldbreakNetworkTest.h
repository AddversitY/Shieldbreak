#pragma once

class AShieldbreakPlayerController;
class AShieldbreakArena;

/** Opt-in two-process regression probes; no timers or probes run in normal games. */
struct FShieldbreakNetworkTest
{
	static void Start(AShieldbreakPlayerController* TestController);
	/** Samples each Keel build in the opt-in two-process collision parity test. */
	static void CheckKeelLayout(const AShieldbreakArena& Arena);

private:
	static void StartLagCompProbe(AShieldbreakPlayerController* TestController);
};
