#include "Game/ShieldbreakGameInstance.h"

#include "Shieldbreak.h"
#include "Engine/Engine.h"
#include "Engine/NetDriver.h"
#include "Engine/NetworkDelegates.h"
#include "Engine/PendingNetGame.h"
#include "Engine/World.h"
#include "Game/ShieldbreakGameMode.h"
#include "Game/ShieldbreakRejoin.h"
#include "Kismet/GameplayStatics.h"
#include "Online/ShieldbreakOnlineSession.h"
#include "Player/ShieldbreakPlayerController.h"
#include "Player/ShieldbreakSettings.h"
#include "UObject/UObjectGlobals.h"

// Visible only when Shieldbreak.Build.cs lists Sockets. Without it GetLanAddress() returns empty.
#if __has_include("SocketSubsystem.h") && __has_include("IPAddress.h")
	#define SHIELDBREAK_HAS_SOCKETS 1
	#include "IPAddress.h"
	#include "SocketSubsystem.h"
#else
	#define SHIELDBREAK_HAS_SOCKETS 0
#endif

namespace ShieldbreakGameInstancePrivate
{
	/** Another PC can't use loopback, unassigned or self-assigned addresses, and the Join box takes IPv4 only. */
	bool IsUsableLanAddress(const FString& Address)
	{
		return Address.Contains(TEXT(".")) && !Address.Contains(TEXT(":")) && !Address.StartsWith(TEXT("127."))
			&& !Address.StartsWith(TEXT("0.")) && !Address.StartsWith(TEXT("169.254."));
	}
}

void UShieldbreakGameInstance::Init()
{
	Super::Init();
	if (GEngine)
	{
		GEngine->OnNetworkFailure().AddUObject(this, &UShieldbreakGameInstance::HandleNetworkFailure);
		GEngine->OnTravelFailure().AddUObject(this, &UShieldbreakGameInstance::HandleTravelFailure);
	}
	FNetDelegates::OnPendingNetGameConnectionCreated.AddUObject(this, &UShieldbreakGameInstance::HandlePendingConnectionCreated);
	FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UShieldbreakGameInstance::HandlePostLoadMap);

	JoinCodeSession = MakeShared<FShieldbreakOnlineSession>(this);
	JoinCodeSession->OnHostReady.BindUObject(this, &UShieldbreakGameInstance::HandleOnlineHostReady);
	JoinCodeSession->OnJoinReady.BindUObject(this, &UShieldbreakGameInstance::HandleOnlineJoinReady);
	JoinCodeSession->OnFailed.BindUObject(this, &UShieldbreakGameInstance::HandleOnlineFailed);
}

void UShieldbreakGameInstance::Shutdown()
{
	if (GEngine)
	{
		GEngine->OnNetworkFailure().RemoveAll(this);
		GEngine->OnTravelFailure().RemoveAll(this);
	}
	FNetDelegates::OnPendingNetGameConnectionCreated.RemoveAll(this);
	FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);
	if (JoinCodeSession.IsValid())
	{
		JoinCodeSession->Leave();
		JoinCodeSession.Reset();
	}
	Super::Shutdown();
}

void UShieldbreakGameInstance::BeginJoin(const FString& Address)
{
	LastJoinAddress = Address.TrimStartAndEnd();
	ClearConnectionError();
	PendingJoinDriver.Reset();
	bJoinPending = true;
	bRelayJoin = false;
}

FString UShieldbreakGameInstance::GetLanAddress() const
{
#if SHIELDBREAK_HAS_SOCKETS
	using namespace ShieldbreakGameInstancePrivate;
	// The platform's own sockets by name: with EOS on, the default subsystem deals in EOS IDs, not IPs.
	ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!Sockets) { return FString(); }

	bool bCanBindAll = false;
	const FString Preferred = Sockets->GetLocalHostAddr(*GLog, bCanBindAll)->ToString(false);
	if (IsUsableLanAddress(Preferred)) { return Preferred; }

	TArray<TSharedPtr<FInternetAddr>> Adapters;
	if (Sockets->GetLocalAdapterAddresses(Adapters))
	{
		for (const TSharedPtr<FInternetAddr>& Adapter : Adapters)
		{
			const FString Address = Adapter.IsValid() ? Adapter->ToString(false) : FString();
			if (IsUsableLanAddress(Address)) { return Address; }
		}
	}
#endif
	return FString();
}

bool UShieldbreakGameInstance::IsJoinCodeAvailable() const
{
	return JoinCodeSession.IsValid() && JoinCodeSession->IsAvailable();
}

bool UShieldbreakGameInstance::HostWithJoinCode(const FString& Options)
{
	return JoinCodeSession.IsValid() && JoinCodeSession->BeginHost(Options);
}

bool UShieldbreakGameInstance::JoinByCode(const FString& Code)
{
	return JoinCodeSession.IsValid() && JoinCodeSession->BeginJoin(Code);
}

FString UShieldbreakGameInstance::GetActiveJoinCode() const
{
	return JoinCodeSession.IsValid() ? JoinCodeSession->GetActiveCode() : FString();
}

void UShieldbreakGameInstance::HandleOnlineHostReady(const FString& Options)
{
	// Same path as Host Match: the arena is built at runtime on the engine's Entry map.
	UGameplayStatics::OpenLevel(GetWorld(), TEXT("/Engine/Maps/Entry"), true, Options);
}

void UShieldbreakGameInstance::HandleOnlineJoinReady(const FString& ConnectString)
{
	APlayerController* LocalPC = GetFirstLocalPlayerController();
	if (!LocalPC)
	{
		JoinCodeSession->Leave();
		return;
	}
	// Not BeginJoin(), which would save the host's EOS ID as the last address.
	ClearConnectionError();
	PendingJoinDriver.Reset();
	bJoinPending = true;
	bRelayJoin = true;
	LocalPC->ClientTravel(ConnectString, TRAVEL_Absolute);
}

void UShieldbreakGameInstance::HandleOnlineFailed(const FString& Message)
{
	StoreConnectionError(Message);
	ShowErrorOnFrontEnd();
}

void UShieldbreakGameInstance::ShowErrorOnFrontEnd()
{
	const UWorld* CurrentWorld = GetWorld();
	const AShieldbreakGameMode* Rules = CurrentWorld ? CurrentWorld->GetAuthGameMode<AShieldbreakGameMode>() : nullptr;
	if (Rules && Rules->IsFrontEnd())
	{
		if (AShieldbreakPlayerController* LocalPC = Cast<AShieldbreakPlayerController>(GetFirstLocalPlayerController()))
		{
			LocalPC->ShowMainMenu();
		}
	}
}

void UShieldbreakGameInstance::ClearConnectionError()
{
	PendingConnectionError.Reset();
}

FString UShieldbreakGameInstance::ConsumeConnectionError()
{
	FString Message = MoveTemp(PendingConnectionError);
	PendingConnectionError.Reset();
	return Message;
}

void UShieldbreakGameInstance::HandlePendingConnectionCreated(UPendingNetGame* PendingGame)
{
	if (!GEngine || !PendingGame || !PendingGame->NetDriver) { return; }
	const FWorldContext* Context = GEngine->GetWorldContextFromPendingNetGame(PendingGame);
	if (!Context || Context->OwningGameInstance != this) { return; }

	// This also covers direct startup URLs and console joins. Cache ownership before
	// the engine's failure listener can cancel the pending game (whose World may be null).
	if (bRelayJoin || FShieldbreakOnlineSession::IsRelayAddress(PendingGame->URL.Host)
		|| PendingGame->URL.Protocol.Equals(TEXT("EOS"), ESearchCase::IgnoreCase))
	{
		ClearConnectionError();
		bJoinPending = true;
		bRelayJoin = true;
	}
	else
	{
		// Going to a direct address leaves any online match behind.
		if (JoinCodeSession.IsValid()) { JoinCodeSession->Leave(); }
		BeginJoin(FString::Printf(TEXT("%s:%d"), *PendingGame->URL.Host, PendingGame->URL.Port));
	}
	PendingJoinDriver = PendingGame->NetDriver;

	// The engine sends these options with the login, which it hasn't done yet. Every join passes through here
	// (menu, command line, console and join code), so a host can give a returning player their slot back.
	const FString Token = ShieldbreakSettings::GetRejoinToken();
	if (!Token.IsEmpty())
	{
		PendingGame->URL.AddOption(*FString::Printf(TEXT("%s=%s"), ShieldbreakRejoin::UrlOption, *Token));
	}
}

void UShieldbreakGameInstance::HandlePostLoadMap(UWorld* LoadedWorld)
{
	if (!LoadedWorld || LoadedWorld->GetGameInstance() != this) { return; }
	if (JoinCodeSession.IsValid()) { JoinCodeSession->NotifyMapLoaded(*LoadedWorld); }
	const AShieldbreakGameMode* Rules = LoadedWorld->GetAuthGameMode<AShieldbreakGameMode>();
	if (LoadedWorld->GetNetMode() == NM_Client || (Rules && !Rules->IsFrontEnd()))
	{
		// A successful join, host or practice launch must not replay an earlier error.
		ClearConnectionError();
		PendingJoinDriver.Reset();
		bJoinPending = false;
		bRelayJoin = false;
	}
}

void UShieldbreakGameInstance::StoreConnectionError(const FString& Message)
{
	// Never display raw server/driver text: it can contain paths or untrusted content.
	PendingConnectionError = Message;
	bJoinPending = false;
	PendingJoinDriver.Reset();
	if (bRelayJoin)
	{
		// The lobby was joined but the match wasn't: give the slot back.
		bRelayJoin = false;
		if (JoinCodeSession.IsValid()) { JoinCodeSession->Leave(); }
	}
	UE_LOG(LogShieldbreak, Warning, TEXT("Connection recovery: %s"), *Message);
}

void UShieldbreakGameInstance::HandleNetworkFailure(UWorld* FailedWorld, UNetDriver* FailedDriver,
	ENetworkFailure::Type FailureType, const FString& ErrorString)
{
	if (FailedDriver && FailedDriver->NetDriverName != NAME_GameNetDriver
		&& FailedDriver->NetDriverName != NAME_PendingNetDriver) { return; }
	const bool bOwnWorld = FailedWorld && FailedWorld->GetGameInstance() == this;
	if (FailedWorld && !bOwnWorld) { return; }
	const bool bOwnPendingDriver = FailedDriver && PendingJoinDriver.HasSameIndexAndSerialNumber(TWeakObjectPtr<UNetDriver>(FailedDriver));
	const UWorld* DriverWorld = FailedDriver ? FailedDriver->GetWorld() : nullptr;
	const bool bOwnClientDriver = FailedDriver && DriverWorld && DriverWorld->GetGameInstance() == this
		&& FailedDriver->GetNetMode() == NM_Client;
	const bool bOwnFailedClientWorld = bOwnWorld && FailedDriver && FailedDriver->GetNetMode() == NM_Client;
	const bool bOwnDriverCreationFailure = !FailedDriver && bJoinPending && (!FailedWorld || bOwnWorld);
	if (!bOwnPendingDriver && !bOwnClientDriver && !bOwnFailedClientWorld && !bOwnDriverCreationFailure) { return; }

	const bool bWasJoining = bJoinPending || bOwnPendingDriver;
	FString Message;
	switch (FailureType)
	{
	case ENetworkFailure::ConnectionLost:
		Message = TEXT("Connection to the host was lost. You can reconnect or join another match.");
		break;
	case ENetworkFailure::ConnectionTimeout:
		Message = bRelayJoin ? TEXT("Connection timed out. Check the code with the host and try again.")
			: bWasJoining ? TEXT("Connection timed out. Check the host address and try again.")
			: TEXT("Connection to the host timed out. You can reconnect or join another match.");
		break;
	case ENetworkFailure::OutdatedClient:
	case ENetworkFailure::OutdatedServer:
		Message = TEXT("The host uses a different game version. Update both games and try again.");
		break;
	default:
		Message = bWasJoining ? TEXT("Could not join the match. The host may be full or unavailable. Try again.")
			: TEXT("The connection to the match ended. You can reconnect or join another match.");
		break;
	}
	StoreConnectionError(Message);

	// Normally the engine schedules its default-map recovery. A driver-creation
	// failure has no driver to disconnect and can leave the existing front end alive.
	if (!FailedDriver)
	{
		ShowErrorOnFrontEnd();
	}
}

void UShieldbreakGameInstance::HandleTravelFailure(UWorld* FailedWorld, ETravelFailure::Type FailureType, const FString& ErrorString)
{
	if (!FailedWorld || FailedWorld->GetGameInstance() != this) { return; }
	// Listen hosts must not receive client-connection recovery feedback.
	if (!bJoinPending && FailedWorld->GetNetMode() != NM_Client) { return; }
	StoreConnectionError(TEXT("Could not load the match. Check that you and the host have the same game version, then try again."));
}

#undef SHIELDBREAK_HAS_SOCKETS
