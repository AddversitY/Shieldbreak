#include "Game/ShieldbreakGameMode.h"

#include "Shieldbreak.h"
#include "AI/ShieldbreakBotController.h"
#include "Game/ShieldbreakTeams.h"
#include "Game/ShieldbreakMaps.h"
#include "Game/ShieldbreakMatchRules.h"
#include "Game/ShieldbreakMedals.h"
#include "GameFramework/GameSession.h"
#include "Shield/ShieldHealthComponent.h"
#include "UI/ShieldbreakMenu.h"
#include "Weapons/ShieldbreakDamageTypes.h"
#include "Misc/CommandLine.h"
#include "Components/CapsuleComponent.h"
#include "Engine/NetConnection.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/ShieldbreakArena.h"
#include "Game/ShieldbreakGameState.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/PlayerState.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Player/ShieldbreakCharacter.h"
#include "Player/ShieldbreakPlayerController.h"
#include "Player/ShieldbreakPlayerState.h"
#include "Player/ShieldbreakSettings.h"
#include "Test/ShieldbreakSelfTest.h"
#include "UI/ShieldbreakHUD.h"

// Named (not anonymous) so unity builds cannot collide with other files' helpers.
namespace ShieldbreakGameModePrivate
{
	static const TCHAR* const BotNames[] =
	{
		TEXT("Kestrel"), TEXT("Vanta"), TEXT("Ion"), TEXT("Sable"),
		TEXT("Talon"), TEXT("Ember"), TEXT("Rook"), TEXT("Nyx"),
		TEXT("Cobalt"), TEXT("Vesper"), TEXT("Juno"), TEXT("Quill"),
		TEXT("Argent"), TEXT("Lark"), TEXT("Brine"), TEXT("Zephyr")
	};

	constexpr int32 MaxBots = static_cast<int32>(UE_ARRAY_COUNT(BotNames));
	constexpr int32 MaxBotSkill = 3;
	constexpr int32 SpawnChoicePool = 3;
	constexpr float InitialBotDelay = 0.5f;
	constexpr float StrandedCheckInterval = 1.f;
	constexpr float DefaultCapsuleHalfHeight = 92.f;
	constexpr float FloorTraceUp = 100.f;
	constexpr float FloorTraceDown = 500.f;
	constexpr float FallbackTraceRange = 5000.f;
	/** Spawn line-of-sight check: eye height above the spawn's feet, how far an enemy counts as seeing it (beyond
	 *  the Battle Rifle's 40 m precision range), and how much a seen spawn's rating drops. */
	constexpr double SpawnEyeHeight = 160.0;
	constexpr double SpawnSightRange = 6000.0;
	constexpr double SeenSpawnPenalty = 0.01;
	/** Longest human name, including a " (2)" suffix. */
	constexpr int32 MaxHumanNameLength = 20;
	/** Extra humans one team may have before the match reset evens them out. */
	constexpr int32 MaxHumanLead = 1;

	bool IsSpectatorOnly(const FString& Options)
	{
		// Match the spectator flag used by AGameModeBase::InitNewPlayer.
		return UGameplayStatics::ParseOption(Options, TEXT("SpectatorOnly")) == TEXT("1");
	}

	struct FSpawnCandidate
	{
		int32 Index = 0;
		double Rating = 0.0;
		bool bSeen = false;
	};
}

AShieldbreakGameMode::AShieldbreakGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	DefaultPawnClass = AShieldbreakCharacter::StaticClass();
	PlayerControllerClass = AShieldbreakPlayerController::StaticClass();
	PlayerStateClass = AShieldbreakPlayerState::StaticClass();
	GameStateClass = AShieldbreakGameState::StaticClass();
	HUDClass = AShieldbreakHUD::StaticClass();
	BotControllerClass = AShieldbreakBotController::StaticClass();

	PlayerColors =
	{
		// One per player slot (eight). The first two are the team armours, which the soldier's materials are tuned for.
		ShieldbreakTeams::GetTeamColor(ShieldbreakTeams::White),
		ShieldbreakTeams::GetTeamColor(ShieldbreakTeams::Black),
		FLinearColor(1.00f, 0.66f, 0.20f), // Amber
		FLinearColor(0.50f, 0.50f, 0.50f), // Grey
		FLinearColor(0.55f, 0.30f, 0.06f), // Dark amber
		FLinearColor(0.25f, 0.25f, 0.25f), // Dark grey
		FLinearColor(1.00f, 0.85f, 0.58f), // Pale amber
		FLinearColor(0.12f, 0.12f, 0.12f)  // Charcoal
	};
}

int32 AShieldbreakGameMode::GetMaxBots()
{
	return ShieldbreakGameModePrivate::MaxBots;
}

int32 AShieldbreakGameMode::GetMaxBotSkill()
{
	return ShieldbreakGameModePrivate::MaxBotSkill;
}

// ---- Game flow ----

void AShieldbreakGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	// Keep the 4v4 contract even when a launch URL supplies a larger MaxPlayers value.
	if (GameSession) { GameSession->MaxPlayers = ShieldbreakMatchRules::MaxPlayers; }
	// Same predicate the self-test checks: bare launch and ?Menu open the front end;
	// map, mode, listen, dedicated servers, self-test and autoshot go straight to a match.
	bFrontEnd = ShieldbreakMenu::ShouldShowMainMenu(Options, FCommandLine::Get());
	if (bFrontEnd)
	{
		// The front end has no match simulation; do not dispatch a match tick every frame.
		PrimaryActorTick.bStartWithTickEnabled = false;
		SetActorTickEnabled(false);
		DefaultPawnClass = nullptr;
		HUDClass = nullptr;
		return;
	}

	using namespace ShieldbreakGameModePrivate;
	NumBots = FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("Bots"), NumBots), 0, MaxBots);
	BotSkill = FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("Skill"), BotSkill), 0, MaxBotSkill);
	ScoreLimit = FMath::Max(1, UGameplayStatics::GetIntOption(Options, TEXT("ScoreLimit"), ScoreLimit));
	bTeamGame = UGameplayStatics::GetIntOption(Options, TEXT("Teams"), bTeamGame ? 1 : 0) != 0;

	// Map: ?Map=Name, else the configured one, else the default launch map. The self-test runs on Crucible,
	// whose layout its checks were written against.
	const FString MapOption = UGameplayStatics::ParseOption(Options, TEXT("Map"));
	if (!MapOption.IsEmpty())
	{
		MapId = FName(*MapOption);
	}
	else if (AShieldbreakSelfTest::IsRequested())
	{
		MapId = FName(TEXT("Crucible"));
	}
	if (MapId.IsNone() || !ShieldbreakMaps::GetMapIds().Contains(MapId))
	{
		if (!MapId.IsNone())
		{
			UE_LOG(LogShieldbreak, Warning, TEXT("Unknown map '%s'; using %s."), *MapId.ToString(), *ShieldbreakMaps::GetDefaultMapId().ToString());
		}
		MapId = ShieldbreakMaps::GetDefaultMapId();
	}

	const FString ModeOption = UGameplayStatics::ParseOption(Options, TEXT("Mode"));
	if (ModeOption.Equals(TEXT("CTF"), ESearchCase::IgnoreCase))
	{
		GameType = EShieldbreakGameType::CaptureTheFlag;
	}
	else if (ModeOption.Equals(TEXT("KOTH"), ESearchCase::IgnoreCase))
	{
		GameType = EShieldbreakGameType::KingOfTheHill;
	}
	else if (ModeOption.Equals(TEXT("Oddball"), ESearchCase::IgnoreCase))
	{
		GameType = EShieldbreakGameType::Oddball;
	}
	else if (ModeOption.Equals(TEXT("Slayer"), ESearchCase::IgnoreCase))
	{
		GameType = EShieldbreakGameType::Slayer;
	}
	// Objective modes are always white vs black.
	if (GameType != EShieldbreakGameType::Slayer)
	{
		bTeamGame = true;
	}
	bAutoBalanceTeams = UGameplayStatics::GetIntOption(Options, TEXT("Balance"), bAutoBalanceTeams ? 1 : 0) != 0;
	bFriendlyFire = UGameplayStatics::GetIntOption(Options, TEXT("FriendlyFire"), bFriendlyFire ? 1 : 0) != 0;
	bAllowRejoin = UGameplayStatics::GetIntOption(Options, TEXT("Rejoin"), bAllowRejoin ? 1 : 0) != 0;
	RejoinWindow = static_cast<float>(FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("RejoinWindow"),
		FMath::RoundToInt(RejoinWindow)), 0, ShieldbreakRejoin::MaxWindowSeconds));
	if (bTeamGame)
	{
		TeamScoreLimit = FMath::Max(1, UGameplayStatics::GetIntOption(Options, TEXT("ScoreLimit"), TeamScoreLimit));
	}

	// Local players log in before BeginPlay, so the spawn points must exist this early.
	EnsureArena();
}

void AShieldbreakGameMode::InitGameState()
{
	Super::InitGameState();
	if (bFrontEnd) { return; }

	if (AShieldbreakGameState* SBGameState = GetGameState<AShieldbreakGameState>())
	{
		SBGameState->SetTeamGame(bTeamGame);
		SBGameState->SetGameType(GameType);
		SBGameState->SetMapId(MapId);
		SBGameState->SetScoreLimit(GetModeScoreLimit());
	}
}

void AShieldbreakGameMode::StartPlay()
{
	if (bFrontEnd) { Super::StartPlay(); return; }
	EnsureArena();

	Super::StartPlay();

	SpawnObjectives();

	if (AShieldbreakSelfTest::IsRequested())
	{
		// Scripted test run: no bots until the test asks for them, humans stay spectators.
		NumBots = 0;
		FActorSpawnParameters SelfTestParams;
		SelfTestParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		GetWorld()->SpawnActor<AShieldbreakSelfTest>(AShieldbreakSelfTest::StaticClass(), FTransform::Identity, SelfTestParams);
	}

	GetWorldTimerManager().SetTimer(InitialBotsTimerHandle, this, &AShieldbreakGameMode::SpawnInitialBots,
		ShieldbreakGameModePrivate::InitialBotDelay, false);
}

void AShieldbreakGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	// Before Super, whose capacity check would otherwise still count the dead connection.
	const FString Key = GetRejoinKey(Options);
	DropStaleConnection(Key);
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	if (ErrorMessage.IsEmpty() && !ShieldbreakGameModePrivate::IsSpectatorOnly(Options) && IsPlayerRosterFull(Key))
	{
		ErrorMessage = TEXT("Server full.");
	}
}

APlayerController* AShieldbreakGameMode::Login(UPlayer* NewPlayer, ENetRole InRemoteRole, const FString& Portal, const FString& Options,
	const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	// Checked again: the client loads the map between PreLogin and here.
	const FString Key = GetRejoinKey(Options);
	DropStaleConnection(Key);
	if (!ShieldbreakGameModePrivate::IsSpectatorOnly(Options) && IsPlayerRosterFull(Key))
	{
		ErrorMessage = TEXT("Server full.");
		return nullptr;
	}
	APlayerController* NewController = Super::Login(NewPlayer, InRemoteRole, Portal, Options, UniqueId, ErrorMessage);
	AShieldbreakPlayerState* NewState = NewController ? NewController->GetPlayerState<AShieldbreakPlayerState>() : nullptr;
	// Two players with one token (two games sharing a settings file): only the first can rejoin.
	if (NewState && !NewState->IsOnlyASpectator() && !IsRejoinKeyInUse(Key, NewState))
	{
		NewState->SetRejoinKey(Key);
	}
	return NewController;
}

void AShieldbreakGameMode::PostLogin(APlayerController* NewPlayer)
{
	if (bFrontEnd) { Super::PostLogin(NewPlayer); return; }

	AShieldbreakPlayerState* NewState = NewPlayer ? NewPlayer->GetPlayerState<AShieldbreakPlayerState>() : nullptr;
	if (NewState && NewState->IsOnlyASpectator())
	{
		ChangeName(NewPlayer, FString(), false);
		Super::PostLogin(NewPlayer);
		return;
	}
	FShieldbreakRejoinRecord Record;
	const bool bRejoined = NewState && RejoinSlots.Claim(NewState->GetRejoinKey(), FPlatformTime::Seconds(), Record);
	const uint8 Team = PickArrivalTeam(NewState, bRejoined ? &Record : nullptr);
	// Human arrivals replace practice bots before team assignment, preserving four slots per side.
	MakeRoomForArrival(NewState, Team);
	// Name and tint before Super, which spawns the pawn (and the pawn reads the tint on possession).
	if (NewPlayer)
	{
		// "Player N" until the player's own machine sends the chosen name (ServerSetDisplayName).
		ChangeName(NewPlayer, FString(), false);
		if (NewState && Team != ShieldbreakTeams::NoTeam)
		{
			SetTeamAndColor(NewState, Team);
		}
		if (bRejoined)
		{
			RestoreRejoinedPlayer(NewState, Record);
		}
		EnsurePlayerColor(NewPlayer);
	}

	Super::PostLogin(NewPlayer);
}

void AShieldbreakGameMode::Logout(AController* Exiting)
{
	if (!bFrontEnd)
	{
		ReserveRejoinSlot(Exiting);
	}
	RemovePendingRespawn(Exiting);
	Bots.RemoveAll([Exiting](const TObjectPtr<AShieldbreakBotController>& Bot)
	{
		return !IsValid(Bot.Get()) || Bot.Get() == Exiting;
	});

	Super::Logout(Exiting);
}

// ---- Rejoin ----

FString AShieldbreakGameMode::GetRejoinKey(const FString& Options) const
{
	return bAllowRejoin && RejoinWindow > 0.f && !bFrontEnd
		&& !ShieldbreakGameModePrivate::IsSpectatorOnly(Options)
		? ShieldbreakRejoin::SanitizeKey(UGameplayStatics::ParseOption(Options, ShieldbreakRejoin::UrlOption))
		: FString();
}

bool AShieldbreakGameMode::IsPlayerRosterFull(const FString& Key)
{
	if (bFrontEnd)
	{
		return false;
	}
	const int32 Players = GetNumPlayers();
	const double Now = FPlatformTime::Seconds();
	return Players >= ShieldbreakMatchRules::MaxPlayers
		|| (Players + RejoinSlots.Num(Now) >= ShieldbreakMatchRules::MaxPlayers && !RejoinSlots.Has(Key, Now));
}

void AShieldbreakGameMode::DropStaleConnection(const FString& Key)
{
	UWorld* const CurrentWorld = GetWorld();
	if (Key.IsEmpty() || !CurrentWorld || !GameSession)
	{
		return;
	}
	for (FConstPlayerControllerIterator It = CurrentWorld->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* Other = It->Get();
		const AShieldbreakPlayerState* State = Other ? Other->GetPlayerState<AShieldbreakPlayerState>() : nullptr;
		const UNetConnection* Connection = Other ? Other->GetNetConnection() : nullptr;
		if (State && Connection && State->GetRejoinKey().Equals(Key, ESearchCase::CaseSensitive)
			&& FPlatformTime::Seconds() - Connection->LastReceiveRealtime > ShieldbreakRejoin::StaleConnectionSeconds)
		{
			UE_LOG(LogShieldbreak, Log, TEXT("Rejoin: %s is reconnecting; dropping their silent connection."), *State->GetPlayerName());
			// Destroys the controller at once, so Logout has reserved the slot when this returns.
			GameSession->KickPlayer(Other, FText::FromString(TEXT("Reconnected from elsewhere.")));
			return;
		}
	}
}

bool AShieldbreakGameMode::IsRejoinKeyInUse(const FString& Key, const APlayerState* ForState) const
{
	if (Key.IsEmpty() || !GameState)
	{
		return false;
	}
	for (const APlayerState* Other : GameState->PlayerArray)
	{
		const AShieldbreakPlayerState* OtherState = Cast<AShieldbreakPlayerState>(Other);
		if (IsValid(OtherState) && OtherState != ForState && OtherState->GetRejoinKey().Equals(Key, ESearchCase::CaseSensitive))
		{
			return true;
		}
	}
	return false;
}

void AShieldbreakGameMode::ReserveRejoinSlot(AController* Exiting)
{
	const AShieldbreakPlayerState* State = Cast<APlayerController>(Exiting) ? Exiting->GetPlayerState<AShieldbreakPlayerState>() : nullptr;
	if (!bAllowRejoin || !State || State->IsOnlyASpectator() || State->GetRejoinKey().IsEmpty())
	{
		return;
	}

	FShieldbreakRejoinRecord Record;
	Record.Key = State->GetRejoinKey();
	Record.Name = State->GetPlayerName();
	Record.Team = State->GetTeamId();
	Record.PlayerId = State->GetPlayerId();
	Record.Kills = State->GetKills();
	Record.Deaths = State->GetDeaths();
	Record.Medals = State->GetMedalCount();
	Record.ColorIndex = State->GetColorIndex();
	RejoinSlots.Reserve(Record, FPlatformTime::Seconds(), RejoinWindow);
	UE_LOG(LogShieldbreak, Log, TEXT("Rejoin: holding %s's slot for %.0f s (team %d, %d kills, %d deaths)."),
		*Record.Name, RejoinWindow, static_cast<int32>(Record.Team), Record.Kills, Record.Deaths);
}

void AShieldbreakGameMode::RestoreRejoinedPlayer(AShieldbreakPlayerState* ForState, const FShieldbreakRejoinRecord& Record)
{
	ForState->SetPlayerName(MakeHumanName(ForState, Record.Name, true));
	// Keeps their seniority for the team balance, which moves the newest human.
	ForState->SetPlayerId(Record.PlayerId);
	ForState->RestoreStats(Record.Kills, Record.Deaths, Record.Medals);

	// Free-for-all: the old color if nobody took it, else EnsurePlayerColor picks one.
	if (!bTeamGame && PlayerColors.IsValidIndex(Record.ColorIndex) && GameState)
	{
		const bool bTaken = GameState->PlayerArray.ContainsByPredicate([ForState, &Record](const APlayerState* Other)
		{
			const AShieldbreakPlayerState* OtherState = Cast<AShieldbreakPlayerState>(Other);
			return OtherState && OtherState != ForState && OtherState->GetColorIndex() == Record.ColorIndex;
		});
		if (!bTaken)
		{
			ForState->SetPlayerColor(PlayerColors[Record.ColorIndex], Record.ColorIndex);
		}
	}
	UE_LOG(LogShieldbreak, Log, TEXT("Rejoin: %s is back (team %d, %d kills, %d deaths)."),
		*ForState->GetPlayerName(), static_cast<int32>(ForState->GetTeamId()), Record.Kills, Record.Deaths);
}

uint8 AShieldbreakGameMode::PickArrivalTeam(const APlayerState* ForState, const FShieldbreakRejoinRecord* Returning) const
{
	const double Now = FPlatformTime::Seconds();
	if (!bTeamGame || !GameState || !ForState || (!Returning && RejoinSlots.Num(Now) == 0))
	{
		return ShieldbreakTeams::NoTeam;
	}

	int32 Humans[ShieldbreakTeams::NumTeams] = { 0, 0 };
	int32 BotCounts[ShieldbreakTeams::NumTeams] = { 0, 0 };
	for (const APlayerState* Other : GameState->PlayerArray)
	{
		const AShieldbreakPlayerState* OtherState = Cast<AShieldbreakPlayerState>(Other);
		if (IsValid(OtherState) && OtherState != ForState && !OtherState->IsOnlyASpectator()
			&& OtherState->GetTeamId() < ShieldbreakTeams::NumTeams)
		{
			++(OtherState->IsABot() ? BotCounts : Humans)[OtherState->GetTeamId()];
		}
	}
	const int32 Held[ShieldbreakTeams::NumTeams] = { RejoinSlots.NumOnTeam(0, Now), RejoinSlots.NumOnTeam(1, Now) };
	return ShieldbreakRejoin::PickTeam(Returning ? Returning->Team : ShieldbreakTeams::NoTeam, Humans, BotCounts, Held,
		ShieldbreakMatchRules::PlayersPerTeam);
}

void AShieldbreakGameMode::MakeRoomForArrival(const APlayerState* ForState, uint8 Team)
{
	if (Team != ShieldbreakTeams::NoTeam && GameState)
	{
		auto OnTeam = [this, ForState, Team]()
		{
			int32 Count = 0;
			for (const APlayerState* Other : GameState->PlayerArray)
			{
				const AShieldbreakPlayerState* OtherState = Cast<AShieldbreakPlayerState>(Other);
				Count += IsValid(OtherState) && OtherState != ForState && !OtherState->IsOnlyASpectator()
					&& OtherState->GetTeamId() == Team ? 1 : 0;
			}
			return Count;
		};
		while (OnTeam() >= ShieldbreakMatchRules::PlayersPerTeam && RemoveBotOnTeam(Team))
		{
		}
	}
	while (Bots.Num() > FMath::Max(0, ShieldbreakMatchRules::MaxPlayers - GetNumPlayers()))
	{
		if (!RemoveBotOnTeam(Team))
		{
			RemoveLastBot();
		}
	}
}

void AShieldbreakGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bFrontEnd) { return; }

	// During the banner nobody spawns; the reset brings everyone back at once.
	if (bMatchOver)
	{
		return;
	}

	ProcessPendingRespawns();
	TickObjectives(DeltaSeconds);

	StrandedCheckCountdown -= DeltaSeconds;
	if (StrandedCheckCountdown <= 0.f)
	{
		StrandedCheckCountdown = ShieldbreakGameModePrivate::StrandedCheckInterval;
		if (bBotsStarted)
		{
			ReconcileBots();
		}
		RescueStrandedControllers();
	}
}

AShieldbreakArena* AShieldbreakGameMode::EnsureArena()
{
	if (IsValid(CachedArena.Get()) && CachedArena->GetMapId() == MapId)
	{
		return CachedArena.Get();
	}

	CachedArena = AShieldbreakArena::EnsureLocal(GetWorld(), MapId);
	if (!CachedArena)
	{
		UE_LOG(LogShieldbreak, Error, TEXT("Failed to spawn AShieldbreakArena."));
	}
	return CachedArena.Get();
}

// ---- Spawning ----

void AShieldbreakGameMode::RestartPlayer(AController* NewPlayer)
{
	if (bFrontEnd) { return; }
	if (!IsValid(NewPlayer) || NewPlayer->IsPendingKillPending())
	{
		return;
	}

	// Nobody spawns during the match-over banner; PerformMatchReset clears bMatchOver first.
	if (bMatchOver)
	{
		return;
	}

	// During a self-test run the human only watches.
	if (AShieldbreakSelfTest::IsRequested() && Cast<APlayerController>(NewPlayer))
	{
		return;
	}

	EnsureArena();
	EnsurePlayerColor(NewPlayer);
	RemovePendingRespawn(NewPlayer);

	// RestartPlayerAtTransform reuses an existing pawn, so never hand it a corpse.
	if (const AShieldbreakCharacter* ExistingCharacter = Cast<AShieldbreakCharacter>(NewPlayer->GetPawn()))
	{
		if (!ExistingCharacter->IsAlive())
		{
			NewPlayer->UnPossess();
		}
	}

	RestartPlayerAtTransform(NewPlayer, ChooseSpawnTransform(NewPlayer));
}

FTransform AShieldbreakGameMode::ChooseSpawnTransform(AController* ForController)
{
	using namespace ShieldbreakGameModePrivate;

	UWorld* const CurrentWorld = GetWorld();
	const AShieldbreakArena* Arena = EnsureArena();
	if (!CurrentWorld || !Arena || Arena->GetSpawnTransforms().Num() == 0)
	{
		// FindPlayerStart falls back to the WorldSettings (origin) when the map has no PlayerStarts.
		if (const APlayerStart* Start = Cast<APlayerStart>(FindPlayerStart(ForController, FString())))
		{
			return FTransform(FRotator(0.0, Start->GetActorRotation().Yaw, 0.0), Start->GetActorLocation());
		}

		UE_LOG(LogShieldbreak, Warning, TEXT("No arena spawn points; spawning on the topmost surface at the origin."));
		return FTransform(FRotator::ZeroRotator, SnapToFloor(FVector::ZeroVector, ForController, FallbackTraceRange, FallbackTraceRange));
	}

	const TArray<FTransform>& Spawns = Arena->GetSpawnTransforms();

	// Every other living character is an enemy, except teammates in Team Slayer.
	const uint8 SpawnTeam = ShieldbreakTeams::GetTeam(ForController);
	TArray<FVector> EnemyLocations;
	TArray<FVector> EnemyEyes;
	for (TActorIterator<AShieldbreakCharacter> It(CurrentWorld); It; ++It)
	{
		const AShieldbreakCharacter* Other = *It;
		if (IsValid(Other) && Other->IsAlive() && Other->GetController() != ForController
			&& !ShieldbreakTeams::AreTeammates(Other, ForController))
		{
			EnemyLocations.Add(Other->GetActorLocation());
			EnemyEyes.Add(Other->GetPawnViewLocation());
		}
	}
	// Map geometry only (players never block the check): world static is what the arena is built from.
	FCollisionQueryParams SightParams(SCENE_QUERY_STAT(ShieldbreakSpawnSight), false);
	const FCollisionObjectQueryParams SightObjects(ECC_WorldStatic);

	TArray<FSpawnCandidate> Candidates;
	Candidates.Reserve(Spawns.Num());
	for (int32 SpawnIndex = 0; SpawnIndex < Spawns.Num(); ++SpawnIndex)
	{
		FSpawnCandidate Candidate;
		Candidate.Index = SpawnIndex;

		if (EnemyLocations.Num() == 0)
		{
			Candidate.Rating = FMath::FRand();
		}
		else
		{
			const FVector SpawnLocation = Spawns[SpawnIndex].GetLocation();
			Candidate.Rating = TNumericLimits<double>::Max();
			for (const FVector& EnemyLocation : EnemyLocations)
			{
				Candidate.Rating = FMath::Min(Candidate.Rating, FVector::DistSquared(SpawnLocation, EnemyLocation));
			}
			// A spawn an enemy can already see (within rifle range) is a spawn trap: rate it far below any hidden
			// spawn, so it is used only when every spawn is seen. One trace per enemy, a few hundred per respawn at most.
			const FVector SpawnEye = SpawnLocation + FVector(0.0, 0.0, SpawnEyeHeight);
			for (const FVector& Eye : EnemyEyes)
			{
				if (FVector::DistSquared(SpawnEye, Eye) < FMath::Square(SpawnSightRange)
					&& !CurrentWorld->LineTraceTestByObjectType(Eye, SpawnEye, SightObjects, SightParams))
				{
					Candidate.Rating *= SeenSpawnPenalty;
					Candidate.bSeen = true;
					break;
				}
			}
		}

		// Teams start from their own half of the (X-symmetric) arena: red at -X, blue at +X.
		if (SpawnTeam != ShieldbreakTeams::NoTeam)
		{
			const bool bOwnHalf = (SpawnTeam == ShieldbreakTeams::Red) == (Spawns[SpawnIndex].GetLocation().X < 0.0);
			if (bOwnHalf)
			{
				Candidate.Rating *= 2.0;
			}
		}

		Candidates.Add(Candidate);
	}

	Candidates.Sort([](const FSpawnCandidate& A, const FSpawnCandidate& B)
	{
		return A.bSeen != B.bSeen ? !A.bSeen : A.Rating > B.Rating;
	});

	// Pick among the best few, but never a seen spawn while a hidden one is left.
	int32 Hidden = 0;
	for (const FSpawnCandidate& Candidate : Candidates)
	{
		Hidden += Candidate.bSeen ? 0 : 1;
	}
	const int32 PoolSize = FMath::Min(SpawnChoicePool, Hidden > 0 ? Hidden : Candidates.Num());
	const FTransform& Picked = Spawns[Candidates[FMath::RandRange(0, PoolSize - 1)].Index];

	return FTransform(FRotator(0.0, Picked.Rotator().Yaw, 0.0),
		SnapToFloor(Picked.GetLocation(), ForController, FloorTraceUp, FloorTraceDown));
}

FVector AShieldbreakGameMode::SnapToFloor(const FVector& SpawnLocation, AController* ForController, float TraceUp, float TraceDown)
{
	UWorld* const CurrentWorld = GetWorld();
	if (!CurrentWorld)
	{
		return SpawnLocation;
	}

	float HalfHeight = ShieldbreakGameModePrivate::DefaultCapsuleHalfHeight;
	if (UClass* SpawnPawnClass = GetDefaultPawnClassForController(ForController))
	{
		if (const ACharacter* CharacterDefaults = Cast<ACharacter>(SpawnPawnClass->GetDefaultObject()))
		{
			if (const UCapsuleComponent* Capsule = CharacterDefaults->GetCapsuleComponent())
			{
				HalfHeight = Capsule->GetUnscaledCapsuleHalfHeight();
			}
		}
	}

	// Works whether the arena's spawn points sit at the feet or at capsule center.
	FHitResult Hit;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ShieldbreakSpawnFloor), false);
	const FVector TraceStart = SpawnLocation + FVector(0.f, 0.f, TraceUp);
	const FVector TraceEnd = SpawnLocation - FVector(0.f, 0.f, TraceDown);
	if (CurrentWorld->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_Visibility, QueryParams))
	{
		return FVector(SpawnLocation.X, SpawnLocation.Y, Hit.ImpactPoint.Z + HalfHeight + 5.0);
	}
	return SpawnLocation;
}

// ---- Kills ----

void AShieldbreakGameMode::NotifyKilled(AController* Killer, AController* Victim, AShieldbreakCharacter* VictimPawn)
{
	AController* VictimController = Victim ? Victim : (VictimPawn ? VictimPawn->GetController() : nullptr);

	// Nothing scores during the banner; the reset respawns everyone.
	if (bMatchOver)
	{
		if (AShieldbreakPlayerController* VictimPC = Cast<AShieldbreakPlayerController>(VictimController))
		{
			VictimPC->ClientSetRespawnTime(MatchRestartServerTime);
		}
		return;
	}

	AShieldbreakPlayerState* VictimState = VictimController ? VictimController->GetPlayerState<AShieldbreakPlayerState>() : nullptr;
	if (!VictimState && VictimPawn)
	{
		VictimState = VictimPawn->GetPlayerState<AShieldbreakPlayerState>();
	}
	AShieldbreakPlayerState* KillerState = Killer ? Killer->GetPlayerState<AShieldbreakPlayerState>() : nullptr;

	const bool bSuicide = !Killer || Killer == VictimController || (KillerState && KillerState == VictimState);
	const int32 VictimSpree = VictimState ? VictimState->GetSpreeKills() : 0;

	if (VictimState)
	{
		VictimState->AddDeath();
		if (bSuicide)
		{
			VictimState->RemoveKill();
		}
	}
	if (!bSuicide && KillerState)
	{
		KillerState->AddKill();
		const bool bBetrayal = bTeamGame && VictimState && KillerState->GetTeamId() == VictimState->GetTeamId();
		if (!bBetrayal)
		{
			AwardKillMedals(Killer, KillerState, VictimState, VictimPawn, VictimSpree);
		}
	}

	const FString VictimName = VictimState ? VictimState->GetPlayerName() : FString(TEXT("Unknown"));
	const FLinearColor VictimColor = VictimState ? VictimState->GetPlayerColor() : FLinearColor::White;
	FString KillerName = VictimName;
	FLinearColor KillerColor = VictimColor;
	if (!bSuicide)
	{
		KillerName = KillerState ? KillerState->GetPlayerName() : FString(TEXT("Unknown"));
		KillerColor = KillerState ? KillerState->GetPlayerColor() : FLinearColor::White;
	}

	if (AShieldbreakGameState* SBGameState = GetGameState<AShieldbreakGameState>())
	{
		SBGameState->AddKillFeedEntry(KillerName, VictimName, KillerColor, VictimColor);
	}

	UE_LOG(LogShieldbreak, Log, TEXT("%s killed %s%s"), *KillerName, *VictimName, bSuicide ? TEXT(" (suicide)") : TEXT(""));

	if (VictimController)
	{
		ScheduleRespawn(VictimController, RespawnDelay);
	}

	if (bTeamGame && GameType == EShieldbreakGameType::Slayer)
	{
		AShieldbreakGameState* SBGameState = GetGameState<AShieldbreakGameState>();
		const uint8 VictimTeam = VictimState ? VictimState->GetTeamId() : ShieldbreakTeams::NoTeam;
		const uint8 KillerTeam = KillerState ? KillerState->GetTeamId() : ShieldbreakTeams::NoTeam;
		if (SBGameState)
		{
			if (bSuicide)
			{
				SBGameState->AddTeamScore(VictimTeam, -1);
			}
			else if (KillerState && KillerTeam == VictimTeam)
			{
				// Betrayal: undo the kill AddKill() just credited and take one more, and the team loses a point.
				KillerState->RemoveKill();
				KillerState->RemoveKill();
				SBGameState->AddTeamScore(KillerTeam, -1);
			}
			else
			{
				SBGameState->AddTeamScore(KillerTeam, 1);
				if (SBGameState->GetTeamScore(KillerTeam) >= TeamScoreLimit)
				{
					FinishMatch(ShieldbreakTeams::GetTeamName(KillerTeam));
				}
			}
		}
	}
	else if (!bTeamGame && !bSuicide && KillerState && KillerState->GetKills() >= ScoreLimit)
	{
		FinishMatch(KillerState->GetPlayerName());
	}
}

void AShieldbreakGameMode::AwardKillMedals(AController* Killer, AShieldbreakPlayerState* KillerState, AShieldbreakPlayerState* VictimState,
	const AShieldbreakCharacter* VictimPawn, int32 VictimSpree)
{
	auto Award = [this, Killer, KillerState](EShieldbreakMedal Medal) { AwardMedal(Killer, KillerState, static_cast<uint8>(Medal)); };

	if (!bFirstBloodAwarded)
	{
		bFirstBloodAwarded = true;
		Award(EShieldbreakMedal::FirstBlood);
	}

	KillerState->NoteKillForMedals(GetServerTimeSeconds());
	switch (FMath::Min(KillerState->GetChainKills(), 5))
	{
	case 2: Award(EShieldbreakMedal::DoubleKill); break;
	case 3: Award(EShieldbreakMedal::TripleKill); break;
	case 4: Award(EShieldbreakMedal::QuadKill); break;
	case 5: Award(EShieldbreakMedal::Rampage); break;
	default: break;
	}
	switch (KillerState->GetSpreeKills())
	{
	case 5: Award(EShieldbreakMedal::KillingSpree); break;
	case 10: Award(EShieldbreakMedal::Unstoppable); break;
	case 15: Award(EShieldbreakMedal::Untouchable); break;
	default: break;
	}

	const UShieldHealthComponent* VictimShield = VictimPawn ? VictimPawn->GetShieldHealth() : nullptr;
	const UDamageType* KillingBlow = VictimShield ? VictimShield->GetKillingDamageType() : nullptr;
	if (VictimShield && VictimShield->WasKilledByHeadshot())
	{
		Award(EShieldbreakMedal::Headshot);
	}
	else if (KillingBlow && KillingBlow->IsA<UDamageType_Melee>())
	{
		Award(EShieldbreakMedal::Knockout);
	}
	else if (KillingBlow && KillingBlow->IsA<UDamageType_Explosive>())
	{
		Award(EShieldbreakMedal::Blast);
	}

	if (VictimState && KillerState->GetLastKilledBy() == VictimState)
	{
		Award(EShieldbreakMedal::Revenge);
		KillerState->SetLastKilledBy(nullptr);
	}
	if (VictimSpree >= 5)
	{
		Award(EShieldbreakMedal::SpreeBreaker);
	}
	if (VictimState)
	{
		VictimState->SetLastKilledBy(KillerState);
	}
}

void AShieldbreakGameMode::AwardMedal(AController* Player, AShieldbreakPlayerState* State, uint8 Medal)
{
	if (State)
	{
		State->AddMedal();
	}
	if (AShieldbreakPlayerController* PC = Cast<AShieldbreakPlayerController>(Player))
	{
		PC->ClientMedal(Medal);
	}
	UE_LOG(LogShieldbreak, Verbose, TEXT("Medal %s for %s"), ShieldbreakMedals::GetName(static_cast<EShieldbreakMedal>(Medal)),
		State ? *State->GetPlayerName() : TEXT("?"));
}

// ---- Bots ----

void AShieldbreakGameMode::SetBotCount(int32 NewCount)
{
	NumBots = FMath::Clamp(NewCount, 0, ShieldbreakGameModePrivate::MaxBots);

	GetWorldTimerManager().ClearTimer(InitialBotsTimerHandle);
	bBotsStarted = true;
	ReconcileBots();

	UE_LOG(LogShieldbreak, Log, TEXT("Bot count set to %d."), NumBots);
}

void AShieldbreakGameMode::SetBotSkill(int32 NewSkill)
{
	BotSkill = FMath::Clamp(NewSkill, 0, ShieldbreakGameModePrivate::MaxBotSkill);

	for (AShieldbreakBotController* Bot : Bots)
	{
		if (IsValid(Bot))
		{
			Bot->SetSkill(BotSkill);
		}
	}

	UE_LOG(LogShieldbreak, Log, TEXT("Bot skill set to %d."), BotSkill);
}

void AShieldbreakGameMode::SpawnInitialBots()
{
	bBotsStarted = true;
	ReconcileBots();
}

void AShieldbreakGameMode::ReconcileBots()
{
	Bots.RemoveAll([](const TObjectPtr<AShieldbreakBotController>& Bot)
	{
		return !IsValid(Bot.Get()) || Bot->IsPendingKillPending();
	});

	const int32 TargetBots = FMath::Min(NumBots, FMath::Max(0, ShieldbreakMatchRules::MaxPlayers - GetNumPlayers()));
	while (Bots.Num() < TargetBots && AddBot())
	{
	}

	while (Bots.Num() > TargetBots)
	{
		RemoveLastBot();
	}
}

bool AShieldbreakGameMode::AddBot()
{
	UWorld* const CurrentWorld = GetWorld();
	UClass* const ClassToSpawn = BotControllerClass ? BotControllerClass.Get() : AShieldbreakBotController::StaticClass();
	if (!CurrentWorld || !ClassToSpawn)
	{
		return false;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParams.ObjectFlags |= RF_Transient;

	// The bot's PlayerState is created during spawn (bWantsPlayerState, PostInitializeComponents).
	AShieldbreakBotController* Bot = CurrentWorld->SpawnActor<AShieldbreakBotController>(ClassToSpawn, FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
	if (!Bot)
	{
		UE_LOG(LogShieldbreak, Warning, TEXT("Failed to spawn a bot controller."));
		return false;
	}

	Bots.Add(Bot);

	if (APlayerState* BotState = Bot->GetPlayerState<APlayerState>())
	{
		BotState->SetPlayerName(MakeBotName());
	}
	else
	{
		UE_LOG(LogShieldbreak, Warning, TEXT("Bot %s has no PlayerState (bWantsPlayerState?)."), *Bot->GetName());
	}

	EnsurePlayerColor(Bot);
	Bot->SetSkill(BotSkill);
	RestartPlayer(Bot);
	return true;
}

void AShieldbreakGameMode::RemoveLastBot()
{
	RemoveBotAt(Bots.Num() - 1);
}

bool AShieldbreakGameMode::RemoveBotOnTeam(uint8 Team)
{
	if (Team == ShieldbreakTeams::NoTeam)
	{
		return false;
	}
	for (int32 Index = Bots.Num() - 1; Index >= 0; --Index)
	{
		const AShieldbreakPlayerState* State = IsValid(Bots[Index].Get()) ? Bots[Index]->GetPlayerState<AShieldbreakPlayerState>() : nullptr;
		if (State && State->GetTeamId() == Team)
		{
			RemoveBotAt(Index);
			return true;
		}
	}
	return false;
}

void AShieldbreakGameMode::RemoveBotAt(int32 Index)
{
	if (!Bots.IsValidIndex(Index))
	{
		return;
	}

	AShieldbreakBotController* Bot = Bots[Index].Get();
	Bots.RemoveAt(Index);
	if (!IsValid(Bot))
	{
		return;
	}

	RemovePendingRespawn(Bot);
	if (APawn* BotPawn = Bot->GetPawn())
	{
		BotPawn->Destroy();
	}
	Bot->Destroy();
}

FString AShieldbreakGameMode::MakeBotName() const
{
	TSet<FString> Taken;
	if (GameState)
	{
		for (const APlayerState* Other : GameState->PlayerArray)
		{
			if (Other)
			{
				Taken.Add(Other->GetPlayerName());
			}
		}
	}

	for (const TCHAR* BaseName : ShieldbreakGameModePrivate::BotNames)
	{
		FString Candidate = FString::Printf(TEXT("Bot %s"), BaseName);
		if (!Taken.Contains(Candidate))
		{
			return Candidate;
		}
	}
	return FString::Printf(TEXT("Bot %d"), Taken.Num() + 1);
}

// ---- Players ----

void AShieldbreakGameMode::ChangeName(AController* Other, const FString& NewName, bool bNameChange)
{
	const APlayerState* OtherState = Other ? Other->GetPlayerState<APlayerState>() : nullptr;
	if (!OtherState)
	{
		return;
	}
	if (!Cast<APlayerController>(Other))
	{
		Super::ChangeName(Other, NewName, bNameChange);
		return;
	}
	Super::ChangeName(Other, MakeHumanName(OtherState, bNameChange ? NewName : FString()), bNameChange);
}

FString AShieldbreakGameMode::MakeHumanName(const APlayerState* ForState, const FString& Requested, bool bRestoreSavedName) const
{
	using namespace ShieldbreakGameModePrivate;

	TSet<FString> Taken;
	if (GameState)
	{
		for (const APlayerState* Other : GameState->PlayerArray)
		{
			if (Other && Other != ForState)
			{
				Taken.Add(Other->GetPlayerName());
			}
		}
	}

	// FString compares ignore case, so "vince" and "Vince" count as the same name.
	if (bRestoreSavedName && !Requested.IsEmpty() && !Taken.Contains(Requested))
	{
		// The server already assigned this name, including any duplicate-name suffix.
		return Requested;
	}
	const FString Chosen = ShieldbreakSettings::SanitizePlayerName(Requested);
	if (!Chosen.IsEmpty())
	{
		FString Candidate = Chosen;
		for (int32 Copy = 2; Taken.Contains(Candidate); ++Copy)
		{
			const FString Suffix = FString::Printf(TEXT(" (%d)"), Copy);
			Candidate = Chosen.Left(MaxHumanNameLength - Suffix.Len()).TrimEnd() + Suffix;
		}
		return Candidate;
	}

	for (int32 Number = 1; Number <= 64; ++Number)
	{
		FString Candidate = FString::Printf(TEXT("Player %d"), Number);
		if (!Taken.Contains(Candidate))
		{
			return Candidate;
		}
	}
	return FString(TEXT("Player"));
}

void AShieldbreakGameMode::EnsurePlayerColor(AController* ForController)
{
	if (bTeamGame)
	{
		AssignTeam(ForController);
		return;
	}

	AShieldbreakPlayerState* ForState = ForController ? ForController->GetPlayerState<AShieldbreakPlayerState>() : nullptr;
	if (!ForState || ForState->GetColorIndex() != INDEX_NONE || PlayerColors.Num() == 0)
	{
		return;
	}

	TArray<bool> Used;
	Used.Init(false, PlayerColors.Num());
	int32 OtherCount = 0;

	if (GameState)
	{
		for (const APlayerState* Other : GameState->PlayerArray)
		{
			const AShieldbreakPlayerState* OtherState = Cast<AShieldbreakPlayerState>(Other);
			if (!OtherState || OtherState == ForState)
			{
				continue;
			}

			++OtherCount;
			if (Used.IsValidIndex(OtherState->GetColorIndex()))
			{
				Used[OtherState->GetColorIndex()] = true;
			}
		}
	}

	int32 Slot = Used.Find(false);
	if (Slot == INDEX_NONE)
	{
		Slot = OtherCount % PlayerColors.Num();
	}
	ForState->SetPlayerColor(PlayerColors[Slot], Slot);
}

void AShieldbreakGameMode::AssignTeam(AController* ForController)
{
	AShieldbreakPlayerState* ForState = ForController ? ForController->GetPlayerState<AShieldbreakPlayerState>() : nullptr;
	if (!ForState)
	{
		return;
	}

	uint8 Team = ForState->GetTeamId();
	if (Team == ShieldbreakTeams::NoTeam)
	{
		int32 Counts[ShieldbreakTeams::NumTeams] = { 0, 0 };
		if (GameState)
		{
			for (const APlayerState* Other : GameState->PlayerArray)
			{
				const AShieldbreakPlayerState* OtherState = Cast<AShieldbreakPlayerState>(Other);
				if (OtherState && OtherState != ForState && !OtherState->IsOnlyASpectator()
					&& OtherState->GetTeamId() < ShieldbreakTeams::NumTeams)
				{
					++Counts[OtherState->GetTeamId()];
				}
			}
		}
		Team = Counts[ShieldbreakTeams::Blue] < Counts[ShieldbreakTeams::Red] ? ShieldbreakTeams::Blue : ShieldbreakTeams::Red;
	}
	SetTeamAndColor(ForState, Team);
}

void AShieldbreakGameMode::SetTeamAndColor(AShieldbreakPlayerState* ForState, uint8 Team)
{
	ForState->SetTeamId(Team);
	ForState->SetPlayerColor(ShieldbreakTeams::GetTeamColor(Team), Team);
}

void AShieldbreakGameMode::BalanceTeams()
{
	UWorld* const CurrentWorld = GetWorld();
	if (!bTeamGame || !bAutoBalanceTeams || !CurrentWorld)
	{
		return;
	}

	TArray<AShieldbreakPlayerState*> TeamHumans[ShieldbreakTeams::NumTeams];
	TArray<AShieldbreakPlayerState*> TeamBots[ShieldbreakTeams::NumTeams];
	for (FConstControllerIterator It = CurrentWorld->GetControllerIterator(); It; ++It)
	{
		AController* Candidate = It->Get();
		if (!IsValid(Candidate) || Candidate->IsPendingKillPending())
		{
			continue;
		}
		// Humans still loading in count too: they already hold a slot.
		AShieldbreakPlayerState* State = Candidate->GetPlayerState<AShieldbreakPlayerState>();
		if (!State || State->IsOnlyASpectator() || State->GetTeamId() >= ShieldbreakTeams::NumTeams)
		{
			continue;
		}
		if (Cast<APlayerController>(Candidate))
		{
			TeamHumans[State->GetTeamId()].Add(State);
		}
		else if (Cast<AShieldbreakBotController>(Candidate))
		{
			TeamBots[State->GetTeamId()].Add(State);
		}
	}

	const bool bWhiteHasMore = TeamHumans[ShieldbreakTeams::White].Num() > TeamHumans[ShieldbreakTeams::Black].Num();
	const uint8 From = bWhiteHasMore ? ShieldbreakTeams::White : ShieldbreakTeams::Black;
	const uint8 To = bWhiteHasMore ? ShieldbreakTeams::Black : ShieldbreakTeams::White;
	const int32 ToHeld = RejoinSlots.NumOnTeam(To, FPlatformTime::Seconds());
	while (TeamHumans[From].Num() - TeamHumans[To].Num() > ShieldbreakGameModePrivate::MaxHumanLead
		&& TeamHumans[To].Num() + ToHeld < ShieldbreakMatchRules::PlayersPerTeam)
	{
		// Player ids count up as humans join, so the highest is the newest.
		int32 Newest = 0;
		for (int32 Index = 1; Index < TeamHumans[From].Num(); ++Index)
		{
			if (TeamHumans[From][Index]->GetPlayerId() > TeamHumans[From][Newest]->GetPlayerId())
			{
				Newest = Index;
			}
		}
		AShieldbreakPlayerState* const Mover = TeamHumans[From][Newest];
		TeamHumans[From].RemoveAt(Newest);
		TeamHumans[To].Add(Mover);
		SetTeamAndColor(Mover, To);

		// A bot goes back the other way, unless the team sizes work out without it (matches with few or no bots).
		const int32 FromSize = TeamHumans[From].Num() + TeamBots[From].Num();
		const int32 ToSize = TeamHumans[To].Num() + TeamBots[To].Num();
		if (ToSize > FromSize && TeamBots[To].Num() > 0)
		{
			AShieldbreakPlayerState* const SwappedBot = TeamBots[To].Pop();
			TeamBots[From].Add(SwappedBot);
			SetTeamAndColor(SwappedBot, From);
		}

		const FString Notice = FString::Printf(TEXT("%s moved to %s"), *Mover->GetPlayerName(), *ShieldbreakTeams::GetTeamName(To));
		AnnounceObjective(nullptr, Notice, To);
		UE_LOG(LogShieldbreak, Log, TEXT("Team balance: %s."), *Notice);
	}
}

bool AShieldbreakGameMode::CanParticipate(AController* Candidate)
{
	if (!IsValid(Candidate) || Candidate->IsPendingKillPending())
	{
		return false;
	}

	const APlayerState* CandidateState = Candidate->GetPlayerState<APlayerState>();
	if (!CandidateState || CandidateState->IsOnlyASpectator())
	{
		return false;
	}

	if (APlayerController* CandidatePC = Cast<APlayerController>(Candidate))
	{
		return PlayerCanRestart(CandidatePC);
	}
	return Cast<AShieldbreakBotController>(Candidate) != nullptr;
}

// ---- Respawning ----

void AShieldbreakGameMode::ScheduleRespawn(AController* Who, float Delay)
{
	if (!IsValid(Who))
	{
		return;
	}

	RemovePendingRespawn(Who);

	FShieldbreakPendingRespawn& Pending = PendingRespawns.AddDefaulted_GetRef();
	Pending.Who = Who;
	Pending.RespawnServerTime = GetServerTimeSeconds() + FMath::Max(0.f, Delay);

	if (AShieldbreakPlayerController* WhoPC = Cast<AShieldbreakPlayerController>(Who))
	{
		WhoPC->ClientSetRespawnTime(Pending.RespawnServerTime);
	}
}

void AShieldbreakGameMode::RemovePendingRespawn(const AController* Who)
{
	PendingRespawns.RemoveAll([Who](const FShieldbreakPendingRespawn& Pending)
	{
		return Pending.Who.Get() == Who;
	});
}

bool AShieldbreakGameMode::IsRespawnPending(const AController* Who) const
{
	return PendingRespawns.ContainsByPredicate([Who](const FShieldbreakPendingRespawn& Pending)
	{
		return Pending.Who.Get() == Who;
	});
}

void AShieldbreakGameMode::ProcessPendingRespawns()
{
	if (PendingRespawns.Num() == 0)
	{
		return;
	}

	const float Now = GetServerTimeSeconds();
	TArray<AController*> Due;

	for (int32 PendingIndex = PendingRespawns.Num() - 1; PendingIndex >= 0; --PendingIndex)
	{
		AController* Who = PendingRespawns[PendingIndex].Who.Get();
		if (!IsValid(Who))
		{
			PendingRespawns.RemoveAt(PendingIndex);
		}
		else if (Now >= PendingRespawns[PendingIndex].RespawnServerTime)
		{
			Due.Add(Who);
			PendingRespawns.RemoveAt(PendingIndex);
		}
	}

	// RestartPlayer edits PendingRespawns, so spawn only after the scan.
	for (AController* Who : Due)
	{
		RespawnNow(Who);
	}
}

void AShieldbreakGameMode::RespawnNow(AController* Who)
{
	if (!CanParticipate(Who))
	{
		return;
	}

	RestartPlayer(Who);

	// A failed spawn keeps the old countdown; RescueStrandedControllers will queue a retry.
	if (Who->GetPawn())
	{
		if (AShieldbreakPlayerController* WhoPC = Cast<AShieldbreakPlayerController>(Who))
		{
			WhoPC->ClientSetRespawnTime(-1.f);
		}
	}
}

void AShieldbreakGameMode::RescueStrandedControllers()
{
	UWorld* const CurrentWorld = GetWorld();
	if (!CurrentWorld)
	{
		return;
	}

	// Catches pawns destroyed without dying (e.g. fell out of the world) and failed spawns.
	TArray<AController*> Stranded;
	for (FConstControllerIterator It = CurrentWorld->GetControllerIterator(); It; ++It)
	{
		AController* Candidate = It->Get();
		if (!Candidate || IsRespawnPending(Candidate))
		{
			continue;
		}

		const AShieldbreakCharacter* CandidateCharacter = Cast<AShieldbreakCharacter>(Candidate->GetPawn());
		const bool bNeedsPawn = !Candidate->GetPawn() || (CandidateCharacter && !CandidateCharacter->IsAlive());
		if (bNeedsPawn && CanParticipate(Candidate))
		{
			Stranded.Add(Candidate);
		}
	}

	for (AController* Candidate : Stranded)
	{
		ScheduleRespawn(Candidate, RespawnDelay);
	}
}

// ---- Match flow ----

void AShieldbreakGameMode::FinishMatch(const FString& Winner)
{
	if (bMatchOver)
	{
		return;
	}

	bMatchOver = true;
	MatchRestartServerTime = GetServerTimeSeconds() + MatchOverDuration;

	if (AShieldbreakGameState* SBGameState = GetGameState<AShieldbreakGameState>())
	{
		SBGameState->SetMatchOver(Winner, MatchRestartServerTime);
	}

	// Anyone waiting to respawn now comes back with the reset instead.
	for (const FShieldbreakPendingRespawn& Pending : PendingRespawns)
	{
		if (AShieldbreakPlayerController* PendingPC = Cast<AShieldbreakPlayerController>(Pending.Who.Get()))
		{
			PendingPC->ClientSetRespawnTime(MatchRestartServerTime);
		}
	}
	PendingRespawns.Reset();

	// Freeze damage for the banner so the final score stands. Fresh pawns after the reset take damage again.
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		It->SetCanBeDamaged(false);
	}

	GetWorldTimerManager().SetTimer(MatchResetTimerHandle, this, &AShieldbreakGameMode::PerformMatchReset,
		FMath::Max(MatchOverDuration, 0.01f), false);

	UE_LOG(LogShieldbreak, Log, TEXT("Match over: %s wins. Restarting in %.0f s."), *Winner, MatchOverDuration);
}

void AShieldbreakGameMode::PerformMatchReset()
{
	UWorld* const CurrentWorld = GetWorld();
	if (!CurrentWorld)
	{
		return;
	}

	GetWorldTimerManager().ClearTimer(MatchResetTimerHandle);
	bMatchOver = false;
	bFirstBloodAwarded = false;
	MatchRestartServerTime = -1.f;
	PendingRespawns.Reset();
	StrandedCheckCountdown = ShieldbreakGameModePrivate::StrandedCheckInterval;

	ResetObjectives();

	// Clears the kill feed and banner and zeroes every PlayerState's stats.
	if (AShieldbreakGameState* SBGameState = GetGameState<AShieldbreakGameState>())
	{
		SBGameState->ResetMatch();
	}
	RejoinSlots.ResetStats();

	TArray<AShieldbreakCharacter*> OldPawns;
	for (TActorIterator<AShieldbreakCharacter> It(CurrentWorld); It; ++It)
	{
		OldPawns.Add(*It);
	}
	for (AShieldbreakCharacter* OldPawn : OldPawns)
	{
		if (IsValid(OldPawn))
		{
			OldPawn->Destroy();
		}
	}

	// Nobody has a pawn at this point, so a team change cannot leave a body in the old colors.
	BalanceTeams();

	TArray<AController*> Participants;
	for (FConstControllerIterator It = CurrentWorld->GetControllerIterator(); It; ++It)
	{
		AController* Candidate = It->Get();
		if (CanParticipate(Candidate))
		{
			Participants.Add(Candidate);
		}
	}
	for (AController* Participant : Participants)
	{
		RespawnNow(Participant);
	}

	UE_LOG(LogShieldbreak, Log, TEXT("Match reset: %d participants respawned."), Participants.Num());
}

float AShieldbreakGameMode::GetServerTimeSeconds() const
{
	if (GameState)
	{
		return static_cast<float>(GameState->GetServerWorldTimeSeconds());
	}

	const UWorld* CurrentWorld = GetWorld();
	return CurrentWorld ? static_cast<float>(CurrentWorld->GetTimeSeconds()) : 0.f;
}

// ---- Objective modes ----

int32 AShieldbreakGameMode::GetModeScoreLimit() const
{
	switch (GameType)
	{
	case EShieldbreakGameType::CaptureTheFlag: return CaptureLimit;
	case EShieldbreakGameType::KingOfTheHill: return HillScoreLimit;
	case EShieldbreakGameType::Oddball: return BallScoreLimit;
	default: return bTeamGame ? TeamScoreLimit : ScoreLimit;
	}
}

void AShieldbreakGameMode::SpawnObjectives()
{
	UWorld* const CurrentWorld = GetWorld();
	const AShieldbreakArena* Arena = EnsureArena();
	if (!CurrentWorld || !Arena || GameType == EShieldbreakGameType::Slayer)
	{
		return;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	if (GameType == EShieldbreakGameType::CaptureTheFlag)
	{
		for (uint8 Team = 0; Team < ShieldbreakTeams::NumTeams; ++Team)
		{
			const FVector Home = Arena->GetFlagLocation(Team);
			if (AShieldbreakCarriable* Flag = CurrentWorld->SpawnActor<AShieldbreakCarriable>(AShieldbreakCarriable::StaticClass(), Home, FRotator::ZeroRotator, Params))
			{
				Flag->Setup(EShieldbreakCarriableKind::Flag, Team, Home);
				Carriables.Add(Flag);
			}
		}
	}
	else if (GameType == EShieldbreakGameType::Oddball)
	{
		const FVector Home = Arena->GetBallLocation();
		if (AShieldbreakCarriable* Ball = CurrentWorld->SpawnActor<AShieldbreakCarriable>(AShieldbreakCarriable::StaticClass(), Home, FRotator::ZeroRotator, Params))
		{
			Ball->Setup(EShieldbreakCarriableKind::Ball, ShieldbreakTeams::NoTeam, Home);
			Carriables.Add(Ball);
		}
	}
	else if (GameType == EShieldbreakGameType::KingOfTheHill && Arena->GetHillLocations().Num() > 0)
	{
		HillIndex = 0;
		HillMoveTimer = HillMoveInterval;
		Hill = CurrentWorld->SpawnActor<AShieldbreakHill>(AShieldbreakHill::StaticClass(), Arena->GetHillLocations()[0], FRotator::ZeroRotator, Params);
	}
}

void AShieldbreakGameMode::ResetObjectives()
{
	for (AShieldbreakCarriable* Carriable : Carriables)
	{
		if (IsValid(Carriable))
		{
			Carriable->ReturnHome();
		}
	}
	const AShieldbreakArena* Arena = EnsureArena();
	if (Hill && Arena && Arena->GetHillLocations().Num() > 0)
	{
		HillIndex = 0;
		HillMoveTimer = HillMoveInterval;
		Hill->MoveTo(Arena->GetHillLocations()[0]);
	}
	ObjectiveSecondAccumulator = 0.f;
}

void AShieldbreakGameMode::TickObjectives(float DeltaSeconds)
{
	AShieldbreakGameState* SBGameState = GetGameState<AShieldbreakGameState>();
	if (!SBGameState || (GameType != EShieldbreakGameType::KingOfTheHill && GameType != EShieldbreakGameType::Oddball))
	{
		return;
	}

	// The hill relocates on a fixed cadence.
	if (GameType == EShieldbreakGameType::KingOfTheHill && Hill)
	{
		HillMoveTimer -= DeltaSeconds;
		const AShieldbreakArena* Arena = EnsureArena();
		if (HillMoveTimer <= 0.f && Arena && Arena->GetHillLocations().Num() > 1)
		{
			HillIndex = (HillIndex + 1) % Arena->GetHillLocations().Num();
			HillMoveTimer = HillMoveInterval;
			Hill->MoveTo(Arena->GetHillLocations()[HillIndex]);
			AnnounceObjective(nullptr, TEXT("Hill moved"), ShieldbreakTeams::NoTeam);
		}
	}

	// Score whole seconds of control / possession.
	ObjectiveSecondAccumulator += DeltaSeconds;
	while (ObjectiveSecondAccumulator >= 1.f)
	{
		ObjectiveSecondAccumulator -= 1.f;

		uint8 ScoringTeam = ShieldbreakTeams::NoTeam;
		if (GameType == EShieldbreakGameType::KingOfTheHill && Hill)
		{
			ScoringTeam = Hill->EvaluateControl();
		}
		else if (GameType == EShieldbreakGameType::Oddball)
		{
			for (const AShieldbreakCarriable* Carriable : Carriables)
			{
				if (IsValid(Carriable) && Carriable->GetCarrier())
				{
					ScoringTeam = ShieldbreakTeams::GetTeam(Carriable->GetCarrier());
				}
			}
		}

		if (ScoringTeam < ShieldbreakTeams::NumTeams)
		{
			SBGameState->AddTeamScore(ScoringTeam, 1);
			if (SBGameState->GetTeamScore(ScoringTeam) >= GetModeScoreLimit())
			{
				FinishMatch(ShieldbreakTeams::GetTeamName(ScoringTeam));
				return;
			}
		}
	}

	// Keep the hill's color live between whole-second ticks.
	if (Hill)
	{
		Hill->EvaluateControl();
	}
}

void AShieldbreakGameMode::ScoreFlagCapture(AShieldbreakCharacter* Scorer, uint8 ScoringTeam)
{
	AShieldbreakGameState* SBGameState = GetGameState<AShieldbreakGameState>();
	if (!SBGameState || bMatchOver)
	{
		return;
	}
	SBGameState->AddTeamScore(ScoringTeam, 1);
	AnnounceObjective(Scorer, TEXT("captured the flag!"), ScoringTeam);
	if (SBGameState->GetTeamScore(ScoringTeam) >= GetModeScoreLimit())
	{
		FinishMatch(ShieldbreakTeams::GetTeamName(ScoringTeam));
	}
}

void AShieldbreakGameMode::AnnounceObjective(AShieldbreakCharacter* Who, const FString& Action, uint8 Team)
{
	AShieldbreakGameState* SBGameState = GetGameState<AShieldbreakGameState>();
	if (!SBGameState)
	{
		return;
	}
	const APlayerState* WhoState = Who ? Who->GetPlayerState() : nullptr;
	FShieldbreakKillFeedEntry Entry;
	Entry.bEvent = true;
	Entry.KillerName = WhoState ? WhoState->GetPlayerName() : FString();
	Entry.KillerColor = Team < ShieldbreakTeams::NumTeams ? ShieldbreakTeams::GetTeamColor(Team) : FLinearColor::White;
	Entry.VictimName = Action;
	Entry.VictimColor = FLinearColor::White;
	SBGameState->AddKillFeedEntry(Entry);
}

void AShieldbreakGameMode::ChangeMap(const FString& NewMap, const FString& NewMode)
{
	UWorld* const CurrentWorld = GetWorld();
	if (!CurrentWorld)
	{
		return;
	}

	FString ModeName;
	switch (GameType)
	{
	case EShieldbreakGameType::CaptureTheFlag: ModeName = TEXT("CTF"); break;
	case EShieldbreakGameType::KingOfTheHill: ModeName = TEXT("KOTH"); break;
	case EShieldbreakGameType::Oddball: ModeName = TEXT("Oddball"); break;
	default: ModeName = TEXT("Slayer"); break;
	}

	const FString TravelMap = NewMap.IsEmpty() ? MapId.ToString() : NewMap;
	const FString TravelMode = NewMode.IsEmpty() ? ModeName : NewMode;
	// Same engine level (the map is built from code), new options.
	FString URL = FString::Printf(TEXT("%s?Map=%s?Mode=%s?Bots=%d?Skill=%d?Teams=%d"), *UWorld::RemovePIEPrefix(CurrentWorld->GetOutermost()->GetName()),
		*TravelMap, *TravelMode, NumBots, BotSkill, bTeamGame ? 1 : 0);
	if (!bAutoBalanceTeams)
	{
		URL += TEXT("?Balance=0");
	}
	// Relative travel keeps the launch URL's other options (?ScoreLimit, ?FriendlyFire). ?listen is spelled out so a
	// host always reopens for its clients, however the match was started.
	if (GetNetMode() == NM_ListenServer)
	{
		URL += TEXT("?listen");
	}
	UE_LOG(LogShieldbreak, Log, TEXT("Changing map: %s"), *URL);
	CurrentWorld->ServerTravel(URL);
}
