#pragma once

#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "Templates/SharedPointer.h"

class FOnlineSessionSearch;
class IOnlineSubsystem;
class UGameInstance;
class UWorld;

DECLARE_DELEGATE_OneParam(FShieldbreakOnlineTextDelegate, const FString& /*Text*/);

/**
 * Join codes over Epic Online Services: log in, advertise a lobby carrying a short code, or find one and
 * resolve it to an EOS connect string. Owned by UShieldbreakGameInstance, which does the actual travel.
 *
 * Inert unless the engine config selects EOS (docs/EOS_SETUP.md): without it no online subsystem is
 * touched and direct-address play is unchanged. Never tested against live EOS.
 */
class FShieldbreakOnlineSession : public TSharedFromThis<FShieldbreakOnlineSession>
{
public:
	explicit FShieldbreakOnlineSession(UGameInstance* InOwner);

	/** The code is live: open the match with these options (always includes "listen"). */
	FShieldbreakOnlineTextDelegate OnHostReady;
	/** The lobby is joined: travel to this EOS connect string. It contains the host's EOS ID, so don't show or save it. */
	FShieldbreakOnlineTextDelegate OnJoinReady;
	/** A flow that had started failed; the text is safe to show the player. */
	FShieldbreakOnlineTextDelegate OnFailed;

	bool IsAvailable() const;
	/** True if the flow started; the outcome arrives through the delegates (possibly before this returns). */
	bool BeginHost(const FString& Options);
	bool BeginJoin(const FString& Code);
	const FString& GetActiveCode() const { return ActiveCode; }

	/** Stops any running flow and leaves the lobby (closing it for a host). Safe to call at any time. */
	void Leave();
	/** Drops the lobby when the loaded map is no longer the match it belongs to. */
	void NotifyMapLoaded(const UWorld& World);

	/** Upper-cases and strips spaces and dashes. Returns empty if the result can't be a join code. */
	static FString NormalizeCode(const FString& Code);
	/** True for the peer-to-peer addresses EOS resolves to, e.g. "EOS:<id>:<socket>:<channel>". */
	static bool IsRelayAddress(const FString& Address);

private:
	enum class EStep : uint8 { Idle, LoggingIn, Finding, ClearingOldSession, Creating, Joining };

	IOnlineSubsystem* GetOnline() const;

	void Start(bool bHost);
	void HandleLoggedIn(bool bSuccess);
	void FindByCode();
	void HandleFound(bool bSuccess);
	void ClearOldSession();
	void HandleOldSessionCleared(bool bSuccess);
	void CreateLobby();
	void HandleCreated(bool bSuccess);
	void JoinFoundLobby();
	void HandleJoined(bool bSuccess, bool bFull);

	void EnterStep(EStep NewStep, float TimeoutSeconds);
	/** Unhooks every callback and the watchdog, and returns to Idle. */
	void EndFlow();
	void Fail(const FString& Message);
	void DestroyLobby();

	TWeakObjectPtr<UGameInstance> Owner;
	TSharedPtr<FOnlineSessionSearch> Search;
	int32 FoundIndex = INDEX_NONE;

	EStep Step = EStep::Idle;
	bool bHostFlow = false;
	FString PendingOptions;
	FString PendingCode;

	/** Set once a lobby is fully created or joined. */
	bool bInLobby = false;
	bool bHosting = false;
	FString ActiveCode;

	/** Latched so a menu polling IsAvailable() can't make the engine retry a failed EOS start every frame. */
	mutable bool bOnlineUnavailable = false;

	FTSTicker::FDelegateHandle Watchdog;
	FDelegateHandle LoginHandle;
	FDelegateHandle FindHandle;
	FDelegateHandle DestroyHandle;
	FDelegateHandle CreateHandle;
	FDelegateHandle JoinHandle;
};
