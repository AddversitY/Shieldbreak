#include "Online/ShieldbreakOnlineSession.h"

#include "Shieldbreak.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "Game/ShieldbreakMatchRules.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Guid.h"

// The headers are only visible when Shieldbreak.Build.cs lists OnlineSubsystem and OnlineSubsystemUtils.
// Without those modules this file still builds, and join codes report themselves unavailable.
#if __has_include("OnlineSubsystem.h") && __has_include("OnlineSubsystemUtils.h")
	#define SHIELDBREAK_HAS_ONLINE_SUBSYSTEM 1
	#include "Interfaces/OnlineIdentityInterface.h"
	#include "Interfaces/OnlineSessionInterface.h"
	#include "OnlineSessionSettings.h"
	#include "OnlineSubsystem.h"
	#include "OnlineSubsystemUtils.h"
	#if __has_include("Online/OnlineSessionNames.h")
		#include "Online/OnlineSessionNames.h"
	#endif
#else
	#define SHIELDBREAK_HAS_ONLINE_SUBSYSTEM 0
#endif

namespace ShieldbreakOnlineSessionPrivate
{
	// No I, L, O, 0 or 1: codes get read aloud and typed by hand.
	const TCHAR* const CodeAlphabet = TEXT("ABCDEFGHJKMNPQRSTUVWXYZ23456789");
	constexpr int32 CodeAlphabetSize = 31;
	constexpr int32 CodeLength = 6;

	// A first login may wait for the player in a browser or the Epic overlay.
	constexpr float LoginTimeout = 120.f;
	constexpr float ServiceTimeout = 30.f;

	FString MakeCode()
	{
		// A and D are fully random in a version 4 GUID; B and C hold its fixed version bits.
		const FGuid Guid = FGuid::NewGuid();
		uint64 Bits = (static_cast<uint64>(Guid.A) << 32) | Guid.D;
		FString Code;
		for (int32 Index = 0; Index < CodeLength; ++Index)
		{
			Code.AppendChar(CodeAlphabet[Bits % CodeAlphabetSize]);
			Bits /= CodeAlphabetSize;
		}
		return Code;
	}

	/** Reads config only, so a build without EOS never loads or queries an online subsystem from here. */
	bool IsEosConfigured()
	{
		FString Service;
		if (!GConfig || !GEngine
			|| !GConfig->GetString(TEXT("OnlineSubsystem"), TEXT("DefaultPlatformService"), Service, GEngineIni)
			|| !Service.Equals(TEXT("EOS"), ESearchCase::IgnoreCase))
		{
			return false;
		}
		// With the plain IP driver a lobby would advertise a peer-to-peer address nobody listens on.
		for (const FNetDriverDefinition& Definition : GEngine->NetDriverDefinitions)
		{
			if (Definition.DefName == NAME_GameNetDriver)
			{
				return Definition.DriverClassName.ToString().Contains(TEXT("NetDriverEOS"));
			}
		}
		return false;
	}

#if SHIELDBREAK_HAS_ONLINE_SUBSYSTEM
	// The engine's own game session name, so AGameSession registers joining players with this lobby.
	const FName LobbyName(TEXT("GameSession"));
	const FName CodeAttribute(TEXT("SBJOINCODE"));

	#ifdef SEARCH_LOBBIES
	const FName LobbySearchKey(SEARCH_LOBBIES);
	#else
	const FName LobbySearchKey(TEXT("LOBBYSEARCH"));
	#endif
#endif
}

FShieldbreakOnlineSession::FShieldbreakOnlineSession(UGameInstance* InOwner)
	: Owner(InOwner)
{
}

FString FShieldbreakOnlineSession::NormalizeCode(const FString& Code)
{
	using namespace ShieldbreakOnlineSessionPrivate;
	FString Clean;
	for (const TCHAR Raw : Code)
	{
		if (FChar::IsWhitespace(Raw) || Raw == TEXT('-')) { continue; }
		const TCHAR Ch = FChar::ToUpper(Raw);
		if (Clean.Len() == CodeLength || !FCString::Strchr(CodeAlphabet, Ch)) { return FString(); }
		Clean.AppendChar(Ch);
	}
	return Clean.Len() == CodeLength ? Clean : FString();
}

bool FShieldbreakOnlineSession::IsRelayAddress(const FString& Address)
{
	return Address.StartsWith(TEXT("EOS:"), ESearchCase::IgnoreCase);
}

IOnlineSubsystem* FShieldbreakOnlineSession::GetOnline() const
{
#if SHIELDBREAK_HAS_ONLINE_SUBSYSTEM
	if (bOnlineUnavailable || !Owner.IsValid()) { return nullptr; }
	if (IsRunningDedicatedServer() || !ShieldbreakOnlineSessionPrivate::IsEosConfigured())
	{
		bOnlineUnavailable = true;
		return nullptr;
	}
	IOnlineSubsystem* Eos = Online::GetSubsystem(Owner->GetWorld(), FName(TEXT("EOS")));
	if (!Eos || !Eos->GetSessionInterface().IsValid() || !Eos->GetIdentityInterface().IsValid())
	{
		bOnlineUnavailable = true;
		UE_LOG(LogShieldbreak, Warning, TEXT("Join codes: EOS is configured but did not start. See docs/EOS_SETUP.md."));
		return nullptr;
	}
	return Eos;
#else
	return nullptr;
#endif
}

bool FShieldbreakOnlineSession::IsAvailable() const
{
	return GetOnline() != nullptr;
}

bool FShieldbreakOnlineSession::BeginHost(const FString& Options)
{
	if (Step != EStep::Idle || !IsAvailable()) { return false; }
	PendingOptions = Options;
	PendingOptions.RemoveFromStart(TEXT("?"));
	if (!UGameplayStatics::HasOption(TEXT("?") + PendingOptions, TEXT("listen")))
	{
		PendingOptions += PendingOptions.IsEmpty() ? TEXT("listen") : TEXT("?listen");
	}
	PendingCode = ShieldbreakOnlineSessionPrivate::MakeCode();
	Start(true);
	return true;
}

bool FShieldbreakOnlineSession::BeginJoin(const FString& Code)
{
	const FString Clean = NormalizeCode(Code);
	// Joining the match we are already in would tear it down first.
	if (Step != EStep::Idle || Clean.IsEmpty() || Clean == ActiveCode || !IsAvailable()) { return false; }
	PendingCode = Clean;
	Start(false);
	return true;
}

void FShieldbreakOnlineSession::EnterStep(EStep NewStep, float TimeoutSeconds)
{
	if (Watchdog.IsValid()) { FTSTicker::RemoveTicker(Watchdog); }
	Step = NewStep;
	Watchdog = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateSPLambda(this, [this](float)
	{
		Watchdog.Reset();
		Fail(TEXT("The online service did not respond. Check your internet connection and try again."));
		return false;
	}), TimeoutSeconds);
}

void FShieldbreakOnlineSession::Fail(const FString& Message)
{
	EndFlow();
	// A join that failed before leaving the old lobby keeps it; anything half-made is removed.
	if (!bInLobby) { DestroyLobby(); }
	OnFailed.ExecuteIfBound(Message);
}

void FShieldbreakOnlineSession::Leave()
{
	const bool bHadWork = Step != EStep::Idle || bInLobby;
	EndFlow();
	bInLobby = false;
	bHosting = false;
	ActiveCode.Reset();
	if (bHadWork) { DestroyLobby(); }
}

void FShieldbreakOnlineSession::NotifyMapLoaded(const UWorld& World)
{
	// Flows finish before they travel, so a map that loads during one means the player went elsewhere.
	if (Step != EStep::Idle)
	{
		EndFlow();
		if (!bInLobby) { DestroyLobby(); }
	}
	if (!bInLobby) { return; }

	bool bStillInMatch = World.GetNetMode() == NM_Client;
	if (bHosting)
	{
		// The engine can fall back to the IP driver, which a code can't reach.
		const UNetDriver* Driver = World.GetNetDriver();
		bStillInMatch = World.GetNetMode() == NM_ListenServer && Driver
			&& Driver->GetClass()->GetName().Contains(TEXT("NetDriverEOS"));
	}
	if (!bStillInMatch)
	{
		UE_LOG(LogShieldbreak, Log, TEXT("Join codes: this map is not an online match, closing the lobby."));
		Leave();
	}
}

#if SHIELDBREAK_HAS_ONLINE_SUBSYSTEM

// Callbacks below are one-line lambdas on purpose. The handler unhooks its own delegate, which destroys
// the lambda and its captured "this", so nothing may run in the lambda after the call.

void FShieldbreakOnlineSession::Start(bool bHost)
{
	bHostFlow = bHost;
	IOnlineSubsystem* Online = GetOnline();
	if (!Online) { Fail(TEXT("Join codes are not available right now.")); return; }

	const IOnlineIdentityPtr Identity = Online->GetIdentityInterface();
	EnterStep(EStep::LoggingIn, ShieldbreakOnlineSessionPrivate::LoginTimeout);
	if (Identity->GetLoginStatus(0) == ELoginStatus::LoggedIn) { HandleLoggedIn(true); return; }

	LoginHandle = Identity->AddOnLoginCompleteDelegate_Handle(0, FOnLoginCompleteDelegate::CreateSPLambda(this,
		[this](int32, bool bSuccess, const FUniqueNetId&, const FString&) { HandleLoggedIn(bSuccess); }));

	// Which login type suits a product is an account decision, so it lives in config (docs/EOS_SETUP.md).
	FString LoginType;
	GConfig->GetString(TEXT("Shieldbreak.JoinCodes"), TEXT("LoginType"), LoginType, GEngineIni);
	const bool bStarted = LoginType.IsEmpty() ? Identity->AutoLogin(0)
		: Identity->Login(0, FOnlineAccountCredentials(LoginType, FString(), FString()));
	// The callback may already have run and moved the flow on.
	if (!bStarted && Step == EStep::LoggingIn) { HandleLoggedIn(false); }
}

void FShieldbreakOnlineSession::HandleLoggedIn(bool bSuccess)
{
	if (Step != EStep::LoggingIn) { return; }
	IOnlineSubsystem* Online = GetOnline();
	if (Online && LoginHandle.IsValid())
	{
		Online->GetIdentityInterface()->ClearOnLoginCompleteDelegate_Handle(0, LoginHandle);
	}
	if (!Online || !bSuccess) { Fail(TEXT("Could not sign in to the online service. Try again.")); return; }
	if (bHostFlow) { ClearOldSession(); }
	else { FindByCode(); }
}

void FShieldbreakOnlineSession::FindByCode()
{
	using namespace ShieldbreakOnlineSessionPrivate;
	IOnlineSubsystem* Online = GetOnline();
	if (!Online) { Fail(TEXT("Join codes are not available right now.")); return; }

	const TSharedRef<FOnlineSessionSearch> NewSearch = MakeShared<FOnlineSessionSearch>();
	NewSearch->bIsLanQuery = false;
	NewSearch->MaxSearchResults = 5;
	NewSearch->QuerySettings.Set(LobbySearchKey, true, EOnlineComparisonOp::Equals);
	NewSearch->QuerySettings.Set(CodeAttribute, PendingCode, EOnlineComparisonOp::Equals);
	Search = NewSearch;

	EnterStep(EStep::Finding, ServiceTimeout);
	const IOnlineSessionPtr Sessions = Online->GetSessionInterface();
	FindHandle = Sessions->AddOnFindSessionsCompleteDelegate_Handle(FOnFindSessionsCompleteDelegate::CreateSPLambda(this,
		[this](bool bSuccess) { HandleFound(bSuccess); }));
	if (!Sessions->FindSessions(0, NewSearch) && Step == EStep::Finding) { HandleFound(false); }
}

void FShieldbreakOnlineSession::HandleFound(bool bSuccess)
{
	using namespace ShieldbreakOnlineSessionPrivate;
	if (Step != EStep::Finding) { return; }
	if (IOnlineSubsystem* Online = GetOnline())
	{
		Online->GetSessionInterface()->ClearOnFindSessionsCompleteDelegate_Handle(FindHandle);
	}
	if (!bSuccess || !Search.IsValid()) { Fail(TEXT("Could not search for that match. Try again.")); return; }

	// Check the code again here instead of trusting the service's filter.
	int32 Matches = 0;
	for (int32 Index = 0; Index < Search->SearchResults.Num(); ++Index)
	{
		const FOnlineSessionSearchResult& Result = Search->SearchResults[Index];
		FString FoundCode;
		if (Result.IsValid() && Result.Session.SessionSettings.Get(CodeAttribute, FoundCode) && FoundCode == PendingCode)
		{
			FoundIndex = Index;
			++Matches;
		}
	}
	if (Matches == 0) { Fail(TEXT("No match found with that code. Check the code and try again.")); return; }
	// Two lobbies on one code means a collision or a copycat: never guess which host was meant.
	if (Matches > 1) { Fail(TEXT("That code is not unique. Ask the host to start a new match.")); return; }
	ClearOldSession();
}

void FShieldbreakOnlineSession::ClearOldSession()
{
	using namespace ShieldbreakOnlineSessionPrivate;
	IOnlineSubsystem* Online = GetOnline();
	if (!Online) { Fail(TEXT("Join codes are not available right now.")); return; }

	bInLobby = false;
	bHosting = false;
	ActiveCode.Reset();
	EnterStep(EStep::ClearingOldSession, ServiceTimeout);
	const IOnlineSessionPtr Sessions = Online->GetSessionInterface();
	const FNamedOnlineSession* Old = Sessions->GetNamedSession(LobbyName);
	if (!Old) { HandleOldSessionCleared(true); return; }

	// Leave() doesn't wait for its own destroy, so one may still be on its way.
	const bool bAlreadyClosing = Old->SessionState == EOnlineSessionState::Destroying;
	DestroyHandle = Sessions->AddOnDestroySessionCompleteDelegate_Handle(FOnDestroySessionCompleteDelegate::CreateSPLambda(this,
		[this](FName Name, bool bSuccess) { if (Name == ShieldbreakOnlineSessionPrivate::LobbyName) { HandleOldSessionCleared(bSuccess); } }));
	if (!bAlreadyClosing && !Sessions->DestroySession(LobbyName) && Step == EStep::ClearingOldSession)
	{
		HandleOldSessionCleared(false);
	}
}

void FShieldbreakOnlineSession::HandleOldSessionCleared(bool bSuccess)
{
	if (Step != EStep::ClearingOldSession) { return; }
	IOnlineSubsystem* Online = GetOnline();
	if (Online && DestroyHandle.IsValid())
	{
		Online->GetSessionInterface()->ClearOnDestroySessionCompleteDelegate_Handle(DestroyHandle);
	}
	if (!Online || !bSuccess) { Fail(TEXT("Could not leave the previous online match. Try again.")); return; }
	if (bHostFlow) { CreateLobby(); }
	else { JoinFoundLobby(); }
}

void FShieldbreakOnlineSession::CreateLobby()
{
	using namespace ShieldbreakOnlineSessionPrivate;
	IOnlineSubsystem* Online = GetOnline();
	if (!Online) { Fail(TEXT("Join codes are not available right now.")); return; }

	FOnlineSessionSettings Settings;
	Settings.NumPublicConnections = ShieldbreakMatchRules::MaxPlayers;
	Settings.NumPrivateConnections = 0;
	Settings.bIsLANMatch = false;
	Settings.bIsDedicated = false;
	// "Advertised" is what makes the lobby searchable by code. Nothing about the player is attached.
	Settings.bShouldAdvertise = true;
	Settings.bAllowJoinInProgress = true;
	Settings.bAllowInvites = false;
	Settings.bUsesPresence = false;
	Settings.bAllowJoinViaPresence = false;
	Settings.bUseLobbiesIfAvailable = true;
	Settings.bUseLobbiesVoiceChatIfAvailable = false;
	Settings.Set(CodeAttribute, PendingCode, EOnlineDataAdvertisementType::ViaOnlineService);

	EnterStep(EStep::Creating, ServiceTimeout);
	const IOnlineSessionPtr Sessions = Online->GetSessionInterface();
	CreateHandle = Sessions->AddOnCreateSessionCompleteDelegate_Handle(FOnCreateSessionCompleteDelegate::CreateSPLambda(this,
		[this](FName Name, bool bSuccess) { if (Name == ShieldbreakOnlineSessionPrivate::LobbyName) { HandleCreated(bSuccess); } }));
	if (!Sessions->CreateSession(0, LobbyName, Settings) && Step == EStep::Creating) { HandleCreated(false); }
}

void FShieldbreakOnlineSession::HandleCreated(bool bSuccess)
{
	if (Step != EStep::Creating) { return; }
	if (!bSuccess) { Fail(TEXT("Could not create an online match. Try again.")); return; }
	EndFlow();
	bInLobby = true;
	bHosting = true;
	ActiveCode = PendingCode;
	UE_LOG(LogShieldbreak, Log, TEXT("Join codes: lobby created, opening the match."));
	OnHostReady.ExecuteIfBound(PendingOptions);
}

void FShieldbreakOnlineSession::JoinFoundLobby()
{
	using namespace ShieldbreakOnlineSessionPrivate;
	IOnlineSubsystem* Online = GetOnline();
	if (!Online || !Search.IsValid() || !Search->SearchResults.IsValidIndex(FoundIndex))
	{
		Fail(TEXT("Could not join that match. Try again."));
		return;
	}

	EnterStep(EStep::Joining, ServiceTimeout);
	const IOnlineSessionPtr Sessions = Online->GetSessionInterface();
	JoinHandle = Sessions->AddOnJoinSessionCompleteDelegate_Handle(FOnJoinSessionCompleteDelegate::CreateSPLambda(this,
		[this](FName Name, EOnJoinSessionCompleteResult::Type Result)
		{
			if (Name == ShieldbreakOnlineSessionPrivate::LobbyName)
			{
				HandleJoined(Result == EOnJoinSessionCompleteResult::Success, Result == EOnJoinSessionCompleteResult::SessionIsFull);
			}
		}));
	// Copied: the interface keeps its own version, and Search is released when the flow ends.
	const FOnlineSessionSearchResult Found = Search->SearchResults[FoundIndex];
	if (!Sessions->JoinSession(0, LobbyName, Found) && Step == EStep::Joining) { HandleJoined(false, false); }
}

void FShieldbreakOnlineSession::HandleJoined(bool bSuccess, bool bFull)
{
	if (Step != EStep::Joining) { return; }
	if (bFull) { Fail(TEXT("That match is full.")); return; }

	FString ConnectString;
	IOnlineSubsystem* Online = GetOnline();
	const bool bResolved = bSuccess && Online
		&& Online->GetSessionInterface()->GetResolvedConnectString(ShieldbreakOnlineSessionPrivate::LobbyName, ConnectString);
	// The address comes from another player's lobby: accept only a bare EOS address, never travel options or a path.
	int32 Unused = INDEX_NONE;
	if (!bResolved || !IsRelayAddress(ConnectString) || ConnectString.FindChar(TEXT('?'), Unused)
		|| ConnectString.FindChar(TEXT('/'), Unused) || ConnectString.FindChar(TEXT('#'), Unused))
	{
		Fail(TEXT("Could not join that match. The host may be full or unavailable. Try again."));
		return;
	}
	EndFlow();
	bInLobby = true;
	bHosting = false;
	ActiveCode = PendingCode;
	UE_LOG(LogShieldbreak, Log, TEXT("Join codes: lobby joined, connecting to the host."));
	OnJoinReady.ExecuteIfBound(ConnectString);
}

void FShieldbreakOnlineSession::EndFlow()
{
	if (Watchdog.IsValid())
	{
		FTSTicker::RemoveTicker(Watchdog);
		Watchdog.Reset();
	}
	Step = EStep::Idle;
	Search.Reset();
	FoundIndex = INDEX_NONE;

	const bool bHooked = LoginHandle.IsValid() || FindHandle.IsValid() || DestroyHandle.IsValid()
		|| CreateHandle.IsValid() || JoinHandle.IsValid();
	IOnlineSubsystem* Online = bHooked ? GetOnline() : nullptr;
	if (!Online) { return; }
	const IOnlineSessionPtr Sessions = Online->GetSessionInterface();
	if (LoginHandle.IsValid()) { Online->GetIdentityInterface()->ClearOnLoginCompleteDelegate_Handle(0, LoginHandle); }
	if (FindHandle.IsValid()) { Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindHandle); }
	if (DestroyHandle.IsValid()) { Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroyHandle); }
	if (CreateHandle.IsValid()) { Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateHandle); }
	if (JoinHandle.IsValid()) { Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinHandle); }
}

void FShieldbreakOnlineSession::DestroyLobby()
{
	using namespace ShieldbreakOnlineSessionPrivate;
	IOnlineSubsystem* Online = GetOnline();
	if (!Online) { return; }
	const IOnlineSessionPtr Sessions = Online->GetSessionInterface();
	const FNamedOnlineSession* Lobby = Sessions->GetNamedSession(LobbyName);
	if (Lobby && Lobby->SessionState != EOnlineSessionState::Destroying) { Sessions->DestroySession(LobbyName); }
}

#else

// Unreachable while IsAvailable() is false; kept so the class links without the online modules.
void FShieldbreakOnlineSession::Start(bool) {}
void FShieldbreakOnlineSession::HandleLoggedIn(bool) {}
void FShieldbreakOnlineSession::FindByCode() {}
void FShieldbreakOnlineSession::HandleFound(bool) {}
void FShieldbreakOnlineSession::ClearOldSession() {}
void FShieldbreakOnlineSession::HandleOldSessionCleared(bool) {}
void FShieldbreakOnlineSession::CreateLobby() {}
void FShieldbreakOnlineSession::HandleCreated(bool) {}
void FShieldbreakOnlineSession::JoinFoundLobby() {}
void FShieldbreakOnlineSession::HandleJoined(bool, bool) {}
void FShieldbreakOnlineSession::EndFlow() {}
void FShieldbreakOnlineSession::DestroyLobby() {}

#endif

#undef SHIELDBREAK_HAS_ONLINE_SUBSYSTEM
