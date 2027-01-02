// Free-For-All Slayer rules: arena bootstrap, spawning, bots, scoring, kill feed and the
// post-match reset. Exists on the server only.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Controller.h"
#include "GameFramework/GameModeBase.h"
#include "TimerManager.h"
#include "Game/ShieldbreakObjectives.h"
#include "Game/ShieldbreakRejoin.h"
#include "ShieldbreakGameMode.generated.h"

class AShieldbreakArena;
class AShieldbreakBotController;
class AShieldbreakCharacter;
class AShieldbreakPlayerState;
class APlayerController;
class APlayerState;

/** A controller waiting to respawn. */
struct FShieldbreakPendingRespawn
{
	TWeakObjectPtr<AController> Who;
	float RespawnServerTime = 0.f;
};

UCLASS(Config = Game)
class SHIELDBREAK_API AShieldbreakGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AShieldbreakGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void InitGameState() override;
	virtual void StartPlay() override;
	/** Rejoin (docs/REJOIN.md): a returning player frees their own dead connection first, and newcomers are
	 *  turned away from slots still held for others. */
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
	virtual APlayerController* Login(UPlayer* NewPlayer, ENetRole InRemoteRole, const FString& Portal, const FString& Options,
		const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;
	virtual void RestartPlayer(AController* NewPlayer) override;
	/** Every human name goes through here, including the engine's own login and ServerChangeName calls: cleaned, unique,
	 *  and "Player N" when empty. At login (bNameChange false) NewName is the online nickname, by default the player's
	 *  computer name, so it is never used. */
	virtual void ChangeName(AController* Other, const FString& NewName, bool bNameChange) override;
	virtual void Tick(float DeltaSeconds) override;

	/** Spawns the greybox arena at the origin if the world has none. Safe to call any time. */
	AShieldbreakArena* EnsureArena();

	/** Called by AShieldbreakCharacter on the server when it dies. Killer may be null or equal Victim (suicide). */
	void NotifyKilled(AController* Killer, AController* Victim, AShieldbreakCharacter* VictimPawn);

	/** Adds or removes bots live (removal destroys the bot's pawn and controller). */
	void SetBotCount(int32 NewCount);

	/** 0 Easy, 1 Normal, 2 Heroic, 3 Legendary. Applies to existing bots immediately. */
	void SetBotSkill(int32 NewSkill);

	bool IsMatchOver() const { return bMatchOver; }
	bool IsFrontEnd() const { return bFrontEnd; }

	/** Limits for ?Bots= and ?Skill= (the menu's choosers use them too). */
	static int32 GetMaxBots();
	static int32 GetMaxBotSkill();

	int32 GetBotCount() const { return NumBots; }
	int32 GetBotSkill() const { return BotSkill; }
	int32 GetScoreLimit() const { return ScoreLimit; }
	float GetRespawnDelay() const { return RespawnDelay; }
	bool IsTeamGame() const { return bTeamGame; }
	EShieldbreakGameType GetGameType() const { return GameType; }
	FName GetMapId() const { return MapId; }

	/** Restart on another map and/or mode (keeps bot count and skill). Empty arguments keep the current one. */
	void ChangeMap(const FString& NewMap, const FString& NewMode);

	// ---- Objective modes (called by the objective actors) ----

	/** A carrier brought the enemy flag home to their own (at-home) flag. */
	void ScoreFlagCapture(AShieldbreakCharacter* Scorer, uint8 ScoringTeam);
	/** Kill-feed style event line, e.g. "Player 1 took the flag". Who may be null (system event). */
	void AnnounceObjective(AShieldbreakCharacter* Who, const FString& Action, uint8 Team);
	bool IsFriendlyFireEnabled() const { return bFriendlyFire; }

protected:
	/** Arena spawn farthest from living enemies, picked at random among the best few. */
	virtual FTransform ChooseSpawnTransform(AController* ForController);

	/** Bots kept in the match. URL option ?Bots=N. */
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "Shieldbreak|Bots", meta = (ClampMin = "0", ClampMax = "16"))
	int32 NumBots = 7;

	/** 0 Easy, 1 Normal, 2 Heroic, 3 Legendary. URL option ?Skill=N. */
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "Shieldbreak|Bots", meta = (ClampMin = "0", ClampMax = "3"))
	int32 BotSkill = 1;

	UPROPERTY(EditDefaultsOnly, Category = "Shieldbreak|Bots")
	TSubclassOf<AShieldbreakBotController> BotControllerClass;

	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "Shieldbreak|Match", meta = (ClampMin = "0"))
	float RespawnDelay = 3.f;

	/** Kills to win. URL option ?ScoreLimit=N. */
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "Shieldbreak|Match", meta = (ClampMin = "1"))
	int32 ScoreLimit = 25;

	/** Map to build: Keel, Bastion, Sanctum, Creekbed, Spire or Crucible (the test arena). URL option ?Map=Name. */
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "Shieldbreak|Match")
	FName MapId;

	/** Slayer, CaptureTheFlag, KingOfTheHill or Oddball. URL option ?Mode=Slayer|CTF|KOTH|Oddball. Objective modes are team games. */
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "Shieldbreak|Match")
	EShieldbreakGameType GameType = EShieldbreakGameType::Slayer;

	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "Shieldbreak|Match", meta = (ClampMin = "1"))
	int32 CaptureLimit = 3;

	/** Seconds of hill control to win King of the Hill. */
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "Shieldbreak|Match", meta = (ClampMin = "1"))
	int32 HillScoreLimit = 100;

	/** Seconds of ball possession to win Oddball. */
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "Shieldbreak|Match", meta = (ClampMin = "1"))
	int32 BallScoreLimit = 100;

	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "Shieldbreak|Match", meta = (ClampMin = "5"))
	float HillMoveInterval = 60.f;

	/** Team Slayer (white vs black) instead of free-for-all. URL option ?Teams=0/1. */
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "Shieldbreak|Match")
	bool bTeamGame = true;

	/** Even out the humans per team between matches. URL option ?Balance=0 turns it off. */
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "Shieldbreak|Match")
	bool bAutoBalanceTeams = true;

	/** Team kills to win in Team Slayer. */
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "Shieldbreak|Match", meta = (ClampMin = "1"))
	int32 TeamScoreLimit = 50;

	/** Teammates can damage each other (betrayals cost a point). URL option ?FriendlyFire=1. */
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "Shieldbreak|Match")
	bool bFriendlyFire = false;

	/** A dropped player's team and stats are held for them. URL option ?Rejoin=0 turns it off. */
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "Shieldbreak|Match")
	bool bAllowRejoin = true;

	/** Seconds a dropped player's slot is held. URL option ?RejoinWindow=N. */
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "Shieldbreak|Match", meta = (ClampMin = "0", ClampMax = "300"))
	float RejoinWindow = ShieldbreakRejoin::DefaultWindowSeconds;

	/** Seconds the match-over banner shows before stats reset and everyone respawns. */
	UPROPERTY(EditDefaultsOnly, Config, BlueprintReadOnly, Category = "Shieldbreak|Match", meta = (ClampMin = "0"))
	float MatchOverDuration = 8.f;

	/** Free-for-all tints for players and bots, first unused slot first. White, black, amber and greys only. */
	UPROPERTY(EditDefaultsOnly, Category = "Shieldbreak|Players")
	TArray<FLinearColor> PlayerColors;

private:
	bool bFrontEnd = false;
	// ---- Bots ----
	void SpawnInitialBots();
	void ReconcileBots();
	bool AddBot();
	void RemoveLastBot();
	FString MakeBotName() const;

	// ---- Players ----
	/** Requested, cleaned and made unique ("Name (2)"), or the first free "Player N" if nothing usable is left. */
	FString MakeHumanName(const APlayerState* ForState, const FString& Requested, bool bRestoreSavedName = false) const;
	void EnsurePlayerColor(AController* ForController);
	/** Team Slayer: puts the controller on the smaller team and tints it in the team color. */
	void AssignTeam(AController* ForController);
	/** Sets the team and its color together, whatever team the player was on. */
	void SetTeamAndColor(AShieldbreakPlayerState* ForState, uint8 Team);
	/** Match reset only, while nobody has a pawn: as long as one team has two or more extra humans, its newest one
	 *  trades places with a bot from the other team. */
	void BalanceTeams();

	// ---- Rejoin ----
	/** The token in these login options; empty with rejoin off. */
	FString GetRejoinKey(const FString& Options) const;
	/** Whether all player slots are occupied or held for other people. */
	bool IsPlayerRosterFull(const FString& Key);
	/** Removes a connected player with this token whose connection has gone silent, which holds their slot. */
	void DropStaleConnection(const FString& Key);
	/** Whether a connected player other than ForState already has this token. */
	bool IsRejoinKeyInUse(const FString& Key, const APlayerState* ForState) const;
	void ReserveRejoinSlot(AController* Exiting);
	/** Gives back name, id, stats and (free-for-all) color. The team is set by the caller. */
	void RestoreRejoinedPlayer(AShieldbreakPlayerState* ForState, const FShieldbreakRejoinRecord& Record);
	/** The team a human arrival must take because of a rejoin or held slots; NoTeam to keep the normal rule. */
	uint8 PickArrivalTeam(const APlayerState* ForState, const FShieldbreakRejoinRecord* Returning) const;
	/** Removes bots so an arriving human fits, from Team first unless it is NoTeam. */
	void MakeRoomForArrival(const APlayerState* ForState, uint8 Team);
	bool RemoveBotOnTeam(uint8 Team);
	void RemoveBotAt(int32 Index);

	FShieldbreakRejoinSlots RejoinSlots;

	/** Players and bots with a non-spectator PlayerState that are ready to spawn. */
	bool CanParticipate(AController* Candidate);

	// ---- Respawning ----
	void ScheduleRespawn(AController* Who, float Delay);
	void RemovePendingRespawn(const AController* Who);
	bool IsRespawnPending(const AController* Who) const;
	void ProcessPendingRespawns();
	void RespawnNow(AController* Who);

	/** Safety net: anyone left without a living pawn and no respawn queued gets one. */
	void RescueStrandedControllers();

	/** Re-seats a spawn point on the floor below it, so arena points may be at feet or capsule height. */
	FVector SnapToFloor(const FVector& SpawnLocation, AController* ForController, float TraceUp, float TraceDown);

	// ---- Match flow ----
	void FinishMatch(const FString& Winner);
	void PerformMatchReset();

	float GetServerTimeSeconds() const;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AShieldbreakBotController>> Bots;

	UPROPERTY(Transient)
	TObjectPtr<AShieldbreakArena> CachedArena;

	TArray<FShieldbreakPendingRespawn> PendingRespawns;

	FTimerHandle InitialBotsTimerHandle;
	FTimerHandle MatchResetTimerHandle;

	float StrandedCheckCountdown = 1.f;
	// Objective modes.
	void SpawnObjectives();
	void ResetObjectives();
	void TickObjectives(float DeltaSeconds);
	int32 GetModeScoreLimit() const;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AShieldbreakCarriable>> Carriables;

	UPROPERTY(Transient)
	TObjectPtr<AShieldbreakHill> Hill;

	int32 HillIndex = 0;
	float HillMoveTimer = 0.f;
	float ObjectiveSecondAccumulator = 0.f;

	float MatchRestartServerTime = -1.f;
	bool bMatchOver = false;
	/** First Blood is given once per match. */
	bool bFirstBloodAwarded = false;
	/** Medals for an enemy kill (ShieldbreakMedals.h). VictimSpree is the victim's kill streak before this death. */
	void AwardKillMedals(AController* Killer, class AShieldbreakPlayerState* KillerState, class AShieldbreakPlayerState* VictimState,
		const AShieldbreakCharacter* VictimPawn, int32 VictimSpree);
	void AwardMedal(AController* Player, class AShieldbreakPlayerState* State, uint8 Medal);
	bool bBotsStarted = false;
};
