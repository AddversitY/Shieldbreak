#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/GameInstance.h"
#include "ShieldbreakGameInstance.generated.h"

class FShieldbreakOnlineSession;
class UNetDriver;
class UPendingNetGame;

/** Local connection feedback survives the engine's disconnect travel and controller replacement. */
UCLASS()
class SHIELDBREAK_API UShieldbreakGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	virtual void Init() override;
	virtual void Shutdown() override;

	/** Called after the menu has validated a direct host address. */
	void BeginJoin(const FString& Address);
	const FString& GetLastJoinAddress() const { return LastJoinAddress; }
	void ClearConnectionError();
	FString ConsumeConnectionError();

	/** This PC's IPv4 address on the local network, without a port; empty if there isn't one.
	 *  Queries the OS, so call it when a page opens rather than every frame. */
	FString GetLanAddress() const;

	/** False unless EOS is configured and running (docs/EOS_SETUP.md); hide join-code UI then. Cheap to poll. */
	bool IsJoinCodeAvailable() const;
	/** Creates an online match and opens it with these URL options. Returns false if nothing started (unavailable
	 *  or already busy). Later failures come back through the connection error, like a failed direct join. */
	bool HostWithJoinCode(const FString& Options);
	/** Finds the match and travels to it. Returns false if nothing started: malformed code, already in that match,
	 *  busy or unavailable. */
	bool JoinByCode(const FString& Code);
	/** Code of the online match this player is hosting or in; empty otherwise. */
	FString GetActiveJoinCode() const;

private:
	void HandlePendingConnectionCreated(UPendingNetGame* PendingGame);
	void HandlePostLoadMap(UWorld* LoadedWorld);
	void HandleNetworkFailure(UWorld* FailedWorld, UNetDriver* FailedDriver,
		ENetworkFailure::Type FailureType, const FString& ErrorString);
	void HandleTravelFailure(UWorld* FailedWorld, ETravelFailure::Type FailureType, const FString& ErrorString);
	void StoreConnectionError(const FString& Message);
	/** Shows the stored error now, for failures where no map load will bring the front end back up. */
	void ShowErrorOnFrontEnd();

	void HandleOnlineHostReady(const FString& Options);
	void HandleOnlineJoinReady(const FString& ConnectString);
	void HandleOnlineFailed(const FString& Message);

	TSharedPtr<FShieldbreakOnlineSession> JoinCodeSession;
	FString LastJoinAddress;
	FString PendingConnectionError;
	TWeakObjectPtr<UNetDriver> PendingJoinDriver;
	bool bJoinPending = false;
	/** The pending join came from a code: its address is the host's EOS ID, which is never saved or shown. */
	bool bRelayJoin = false;
};
