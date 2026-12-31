// Human player controller: adds the runtime input context, owns local UI state (scoreboard,
// help), receives hit/damage/respawn feedback from the server, and exposes bot console commands.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "Engine/EngineBaseTypes.h"
#include "ShieldbreakPlayerController.generated.h"

class AShieldbreakCharacter;

/** What a confirmed hit did, for the hit marker (bit flags in ClientHitConfirmed and ClientKeyHitConfirmed). */
namespace EShieldbreakHitFlags
{
	constexpr uint8 Kill = 1 << 0;
	/** A killing headshot. */
	constexpr uint8 Headshot = 1 << 1;
	/** The hit took shield (or overshield). */
	constexpr uint8 Shield = 1 << 2;
	/** The hit popped the shield. */
	constexpr uint8 ShieldBreak = 1 << 3;
}

UCLASS()
class SHIELDBREAK_API AShieldbreakPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AShieldbreakPlayerController();
	void ShowMainMenu();
	void CloseMainMenu();
	/** Join a validated direct host address while retaining it for a failed-connection retry. */
	void JoinMatch(const FString& Address);

	// ---- Local UI state ----
	bool IsScoreboardVisible() const { return bScoreboardVisible; }
	bool IsHelpVisible() const;

	// ---- Feedback (server -> owning client) ----
	/** A hit on an enemy (EShieldbreakHitFlags): the hit marker and its sound. */
	UFUNCTION(Client, Unreliable) void ClientHitConfirmed(uint8 Flags);
	/** The same for a hit that killed or popped a shield. Reliable: these change what the shooter does next. */
	UFUNCTION(Client, Reliable) void ClientKeyHitConfirmed(uint8 Flags);
	/** A medal for this player (EShieldbreakMedal); queued for the HUD. */
	UFUNCTION(Client, Reliable) void ClientMedal(uint8 Medal);
	UFUNCTION(Client, Unreliable) void ClientDamagedFrom(FVector_NetQuantize SourceLocation);
	UFUNCTION(Client, Reliable) void ClientSetRespawnTime(float ServerTimeOfRespawn);

	float GetLastHitConfirmTime() const { return LastHitConfirmTime; }
	bool WasLastHitKill() const { return bLastHitKill; }
	bool WasLastHitHeadshot() const { return bLastHitHeadshot; }
	bool WasLastHitShield() const { return (LastHitFlags & EShieldbreakHitFlags::Shield) != 0; }
	bool WasLastHitShieldBreak() const { return (LastHitFlags & EShieldbreakHitFlags::ShieldBreak) != 0; }
	/** Last time a hit popped an enemy's shield (the marker's burst outlives later hits for a moment). */
	float GetLastShieldBreakConfirmTime() const { return LastShieldBreakConfirmTime; }

	struct FMedalPopup
	{
		uint8 Medal = 0;
		float Time = 0.f;
	};
	/** Medals from the last few seconds, oldest first. */
	const TArray<FMedalPopup>& GetMedalPopups() const { return MedalPopups; }
	FVector GetLastDamageSource() const { return LastDamageSource; }
	float GetLastDamagedTime() const { return LastDamagedTime; }
	/** Server time of the pending respawn, or -1. */
	float GetRespawnServerTime() const { return RespawnServerTime; }

	// ---- Melee (owning client -> server) ----
	/** Swinger swung. It comes through the controller because a pawn that dies while the message is on its way loses its
	 *  owning connection, and with it every RPC still in flight. A living pawn swings as usual; one that has just died to a
	 *  melee gets the trade (sb.MeleeTradeMs). */
	UFUNCTION(Server, Reliable) void ServerMeleeSwing(AShieldbreakCharacter* Swinger);
	/** Server, as DeadPawn dies and before it is unpossessed: remembers where it stood if a melee killed it. */
	void NoteDeathForMeleeTrade(const AShieldbreakCharacter* DeadPawn, const AController* Killer);

	// ---- Console commands ----
	UFUNCTION(Exec) void SB_Bots(int32 Count);
	UFUNCTION(Exec) void SB_Skill(int32 Skill);
	/** Console: "SB_Map Keel" or "SB_Map Bastion KOTH". Maps: Keel, Bastion, Sanctum, Creekbed, Spire, Crucible. Modes: Slayer, CTF, KOTH, Oddball. */
	UFUNCTION(Exec) void SB_Map(const FString& Map, const FString& Mode);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupInputComponent() override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;

private:
	friend struct FShieldbreakConnectionTest;
	TSharedPtr<class SShieldbreakMainMenu> MainMenu;
	/** Esc in a match opens the same menu as the front end (Resume, Leave, Settings, Controls). */
	void OnEscape();
	UFUNCTION(Server, Reliable) void ServerSetBots(int32 Count);
	UFUNCTION(Server, Reliable) void ServerSetBotSkill(int32 Skill);
	UFUNCTION(Server, Reliable) void ServerChangeMap(const FString& Map, const FString& Mode);

	/** Server: this player's last death to a melee, kept until they respawn. */
	struct FMeleeDeathSnapshot
	{
		TWeakObjectPtr<const AShieldbreakCharacter> DeadPawn;
		TWeakObjectPtr<AShieldbreakCharacter> KillerPawn;
		FVector Location = FVector::ZeroVector;
		/** Flat aim direction, as a melee uses it. */
		FVector Forward = FVector::ForwardVector;
		/** World time. */
		double DeathTime = 0.0;
		bool bTradeUsed = false;
	};
	FMeleeDeathSnapshot MeleeDeath;
	/** Server: a swing from a dead pawn. Lands on the killer if it qualifies. */
	void TryMeleeTrade(AShieldbreakCharacter* Swinger);
	/** Owning client: shows a confirmed hit (both hit RPCs). */
	void ShowHitConfirm(uint8 Flags);

	/** Asks the server to show this name; it is cleaned and made unique there (AShieldbreakGameMode::ChangeName). */
	UFUNCTION(Server, Reliable) void ServerSetDisplayName(const FString& ChosenName);
	/** Owning machine: sends the name from the settings if it changed since the last send. */
	void SendDisplayName();
	FString LastSentDisplayName;

	bool AuthorizeMatchControl(const TCHAR* CommandName);
	void AddInputContext();
	void OnScoreboardStarted();
	void OnScoreboardCompleted();
	void OnToggleHelp();
	void OnPause();

	/** Play-test helper: -SBAutoShot=<seconds> saves screenshots to Saved/Screenshots/AutoShot; -SBAutoQuit exits after. */
	void SetupAutoShots();
	/** First standalone run on a machine: benchmark and apply scalability settings. */
	void AutoDetectScalability();
	void TakeAutoShot();

	int32 AutoShotIndex = 0;
	int32 AutoShotCount = 0;
	float AutoShotInterval = 4.f;
	FTimerHandle AutoShotTimerHandle;

	bool bScoreboardVisible = false;
	/** -1 = automatic (shown for the first seconds of play). */
	int32 HelpOverride = -1;
	float HelpAutoHideTime = 12.f;

	float LastHitConfirmTime = -100.f;
	bool bLastHitKill = false;
	bool bLastHitHeadshot = false;
	uint8 LastHitFlags = 0;
	float LastShieldBreakConfirmTime = -100.f;
	TArray<FMedalPopup> MedalPopups;
	FVector LastDamageSource = FVector::ZeroVector;
	float LastDamagedTime = -100.f;
	float RespawnServerTime = -1.f;
};
