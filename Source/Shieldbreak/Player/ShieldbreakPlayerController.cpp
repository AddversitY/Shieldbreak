#include "Player/ShieldbreakPlayerController.h"

#include "Audio/ShieldbreakMusic.h"
#include "Audio/ShieldbreakSFX.h"
#include "Player/ShieldbreakSettings.h"
#include "Game/ShieldbreakMedals.h"
#include "Shieldbreak.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Game/ShieldbreakGameMode.h"
#include "Game/ShieldbreakGameInstance.h"
#include "Game/ShieldbreakGameState.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerInput.h"
#include "Player/ShieldbreakCharacter.h"
#include "Player/ShieldbreakInputSet.h"
#include "Shield/ShieldHealthComponent.h"
#include "Weapons/ShieldbreakDamageTypes.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "TimerManager.h"
#include "UnrealClient.h"
#include "UI/SShieldbreakMainMenu.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "InputCoreTypes.h"
#include "Test/ShieldbreakNetworkTest.h"
#include "Test/ShieldbreakConnectionTest.h"

namespace ShieldbreakPlayerControllerPrivate
{
	constexpr float MaxMeleeTradeMs = 75.f;
	TAutoConsoleVariable<float> CVarMeleeTradeMs(TEXT("sb.MeleeTradeMs"), 60.f,
		TEXT("Server: a melee that arrives within this many ms of its player dying to a melee still hits the killer, so both land (a trade). 0 = off, at most 75."));
}

void AShieldbreakPlayerController::ShowMainMenu()
{
	if (!IsLocalController() || !GEngine || !GEngine->GameViewport) { return; }
	if (!MainMenu.IsValid())
	{
		const AShieldbreakGameMode* Rules = GetWorld()->GetAuthGameMode<AShieldbreakGameMode>();
		const bool bInMatch = !Rules || !Rules->IsFrontEnd();
		SAssignNew(MainMenu, SShieldbreakMainMenu).Controller(this).InMatch(bInMatch);
		GEngine->GameViewport->AddViewportWidgetContent(MainMenu.ToSharedRef(), 100);
		FInputModeUIOnly MenuInput;
		MenuInput.SetWidgetToFocus(MainMenu).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(MenuInput);
		SetShowMouseCursor(true);
		SetIgnoreMoveInput(true);
		SetIgnoreLookInput(true);
		FlushPressedKeys();
	}
	if (UShieldbreakGameInstance* Instance = Cast<UShieldbreakGameInstance>(GetGameInstance()))
	{
		const FString Message = Instance->ConsumeConnectionError();
		if (!Message.IsEmpty()) { MainMenu->ShowConnectionError(Message, Instance->GetLastJoinAddress()); }
	}
}

void AShieldbreakPlayerController::CloseMainMenu()
{
	if (!MainMenu.IsValid()) { return; }
	if (GEngine && GEngine->GameViewport) { GEngine->GameViewport->RemoveViewportWidgetContent(MainMenu.ToSharedRef()); }
	MainMenu.Reset();
	SetIgnoreMoveInput(false);
	SetIgnoreLookInput(false);
	SetInputMode(FInputModeGameOnly());
	SetShowMouseCursor(false);
	// The name may have been edited in the menu. EndPlay also closes the menu; nothing to send on the way out.
	const UWorld* World = GetWorld();
	if (World && !World->bIsTearingDown && !IsActorBeingDestroyed()) { SendDisplayName(); }
}

void AShieldbreakPlayerController::OnEscape()
{
	if (MainMenu.IsValid()) { CloseMainMenu(); }
	else { ShowMainMenu(); }
}

void AShieldbreakPlayerController::JoinMatch(const FString& Address)
{
	if (!IsLocalController()) { return; }
	if (UShieldbreakGameInstance* Instance = Cast<UShieldbreakGameInstance>(GetGameInstance()))
	{
		Instance->BeginJoin(Address);
	}
	ClientTravel(Address, TRAVEL_Absolute);
}

void AShieldbreakPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CloseMainMenu();
	Super::EndPlay(EndPlayReason);
}

AShieldbreakPlayerController::AShieldbreakPlayerController()
{
}

void AShieldbreakPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalController())
	{
		AddInputContext();
		SetInputMode(FInputModeGameOnly());
		SetShowMouseCursor(false);
		if (const UWorld* World = GetWorld())
		{
			HelpAutoHideTime = World->GetTimeSeconds() + 12.f;
		}
		SendDisplayName();
		SetupAutoShots();
		FShieldbreakNetworkTest::Start(this);
		ShieldbreakSettings::ApplyAudio();
		AutoDetectScalability();
		if (const AShieldbreakGameMode* Rules = GetWorld()->GetAuthGameMode<AShieldbreakGameMode>())
		{
			if (Rules->IsFrontEnd())
			{
				ShowMainMenu();
				ShieldbreakMusic::PlayMenuMusic(this);
			}
		}
		FShieldbreakConnectionTest::Start(this);
	}
}

void AShieldbreakPlayerController::AddInputContext()
{
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		UShieldbreakInputSet* Inputs = UShieldbreakInputSet::Get();
		if (Inputs && Inputs->Context && !Subsystem->HasMappingContext(Inputs->Context))
		{
			Subsystem->AddMappingContext(Inputs->Context, 0);
		}
	}
}

void AShieldbreakPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	// Development builds come with the engine's debug hotkeys (BaseInput.ini DebugExecBindings): F1 "viewmode
	// wireframe", F2 unlit, F4/F5 lighting and shader-complexity views and more. F1 is our controls help, so pressing it
	// in a playtest also turned the whole game to wireframe (2026-11-03). Drop them all; DefaultInput.ini clears them
	// too, this keeps them gone whatever the config says. Shipping builds never had them.
	if (PlayerInput)
	{
		PlayerInput->DebugExecBindings.Reset();
	}
	InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &AShieldbreakPlayerController::OnEscape);

	UShieldbreakInputSet* Inputs = UShieldbreakInputSet::Get();
	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(InputComponent))
	{
		EnhancedInput->BindAction(Inputs->Scoreboard, ETriggerEvent::Started, this, &AShieldbreakPlayerController::OnScoreboardStarted);
		EnhancedInput->BindAction(Inputs->Scoreboard, ETriggerEvent::Completed, this, &AShieldbreakPlayerController::OnScoreboardCompleted);
		EnhancedInput->BindAction(Inputs->ToggleHelp, ETriggerEvent::Started, this, &AShieldbreakPlayerController::OnToggleHelp);
		EnhancedInput->BindAction(Inputs->Pause, ETriggerEvent::Started, this, &AShieldbreakPlayerController::OnPause);
	}
	else
	{
		UE_LOG(LogShieldbreak, Error, TEXT("InputComponent is not an EnhancedInputComponent; check Config/DefaultInput.ini."));
	}
}

void AShieldbreakPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	RespawnServerTime = -1.f;
	MeleeDeath = FMeleeDeathSnapshot();
}

void AShieldbreakPlayerController::OnUnPossess()
{
	APawn* PreviousPawn = GetPawn();
	Super::OnUnPossess();

	// Keep watching the body until the respawn, unless its death camera already has the view.
	if (IsValid(PreviousPawn) && (GetViewTarget() == this || GetViewTarget() == PreviousPawn))
	{
		SetViewTarget(PreviousPawn);
	}
}

bool AShieldbreakPlayerController::IsHelpVisible() const
{
	if (HelpOverride >= 0)
	{
		return HelpOverride == 1;
	}
	// -SBNoHelp: keep the F1 controls overlay off (clean first-person captures); F1 still toggles it.
	static const bool bNoHelp = FParse::Param(FCommandLine::Get(), TEXT("SBNoHelp"));
	if (bNoHelp)
	{
		return false;
	}
	const UWorld* World = GetWorld();
	return World && World->GetTimeSeconds() < HelpAutoHideTime;
}

void AShieldbreakPlayerController::OnScoreboardStarted()
{
	bScoreboardVisible = true;
}

void AShieldbreakPlayerController::OnScoreboardCompleted()
{
	bScoreboardVisible = false;
}

void AShieldbreakPlayerController::OnToggleHelp()
{
	HelpOverride = IsHelpVisible() ? 0 : 1;
}

void AShieldbreakPlayerController::OnPause()
{
	// Keyboard Escape toggles through BindKey. This action is only the controller menu button,
	// and it only opens: the focused menu handles backing out, so a second delivery cannot reopen it.
	if (!MainMenu.IsValid())
	{
		ShowMainMenu();
	}
}

// ---- Feedback ----

void AShieldbreakPlayerController::ClientHitConfirmed_Implementation(uint8 Flags)
{
	ShowHitConfirm(Flags);
}

void AShieldbreakPlayerController::ClientKeyHitConfirmed_Implementation(uint8 Flags)
{
	ShowHitConfirm(Flags);
}

void AShieldbreakPlayerController::ShowHitConfirm(uint8 Flags)
{
	const bool bKill = (Flags & EShieldbreakHitFlags::Kill) != 0;
	const bool bShieldBreak = (Flags & EShieldbreakHitFlags::ShieldBreak) != 0;
	if (const UWorld* World = GetWorld())
	{
		LastHitConfirmTime = World->GetTimeSeconds();
		if (bShieldBreak)
		{
			LastShieldBreakConfirmTime = LastHitConfirmTime;
		}
	}
	LastHitFlags = Flags;
	bLastHitKill = bKill;
	bLastHitHeadshot = (Flags & EShieldbreakHitFlags::Headshot) != 0;
	// The kill sound wins; a shield pop gets its own bright crack so the shooter knows the head is open.
	FShieldbreakSFX::Play2D(this, bKill ? EShieldbreakSound::KillMarker
		: bShieldBreak ? EShieldbreakSound::ShieldBreakMarker
		: (Flags & EShieldbreakHitFlags::Shield) ? EShieldbreakSound::ShieldHitMarker : EShieldbreakSound::HitMarker);
}

void AShieldbreakPlayerController::ClientMedal_Implementation(uint8 Medal)
{
	const UWorld* World = GetWorld();
	if (!World || Medal >= static_cast<uint8>(EShieldbreakMedal::Count))
	{
		return;
	}
	const float Now = World->GetTimeSeconds();
	MedalPopups.RemoveAll([Now](const FMedalPopup& Popup) { return Now - Popup.Time > 3.f; });
	if (MedalPopups.Num() >= 4)
	{
		MedalPopups.RemoveAt(0);
	}
	MedalPopups.Add({ Medal, Now });
	const bool bBig = ShieldbreakMedals::IsBig(static_cast<EShieldbreakMedal>(Medal));
	FShieldbreakSFX::Play2D(this, EShieldbreakSound::VentSuccess, bBig ? 0.9f : 0.6f, bBig ? 1.25f : 1.5f);
}

void AShieldbreakPlayerController::ClientDamagedFrom_Implementation(FVector_NetQuantize SourceLocation)
{
	if (const UWorld* World = GetWorld())
	{
		LastDamagedTime = World->GetTimeSeconds();
	}
	LastDamageSource = SourceLocation;
}

void AShieldbreakPlayerController::ClientSetRespawnTime_Implementation(float ServerTimeOfRespawn)
{
	RespawnServerTime = ServerTimeOfRespawn;
}

// ---- Display name ----

void AShieldbreakPlayerController::SendDisplayName()
{
	const FString ChosenName = ShieldbreakSettings::GetPlayerName();
	if (!IsLocalController() || ChosenName.Equals(LastSentDisplayName, ESearchCase::CaseSensitive))
	{
		return;
	}
	LastSentDisplayName = ChosenName;
	ServerSetDisplayName(ChosenName);
}

void AShieldbreakPlayerController::ServerSetDisplayName_Implementation(const FString& ChosenName)
{
	if (AShieldbreakGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AShieldbreakGameMode>() : nullptr)
	{
		GameMode->ChangeName(this, ChosenName, true);
	}
}

// ---- Melee trades ----

void AShieldbreakPlayerController::ServerMeleeSwing_Implementation(AShieldbreakCharacter* Swinger)
{
	if (!Swinger)
	{
		return;
	}
	if (Swinger == GetPawn())
	{
		Swinger->DoMelee();
		return;
	}
	TryMeleeTrade(Swinger);
}

void AShieldbreakPlayerController::NoteDeathForMeleeTrade(const AShieldbreakCharacter* DeadPawn, const AController* Killer)
{
	MeleeDeath = FMeleeDeathSnapshot();
	const UWorld* World = GetWorld();
	const UShieldHealthComponent* Shield = DeadPawn ? DeadPawn->GetShieldHealth() : nullptr;
	const UDamageType* KillingBlow = Shield ? Shield->GetKillingDamageType() : nullptr;
	if (!HasAuthority() || !World || !Killer || Killer == this || !KillingBlow || !KillingBlow->IsA<UDamageType_Melee>())
	{
		return;
	}
	MeleeDeath.DeadPawn = DeadPawn;
	// Null when the killing blow was itself a trade, so trades never chain.
	MeleeDeath.KillerPawn = Cast<AShieldbreakCharacter>(Killer->GetPawn());
	MeleeDeath.Location = DeadPawn->GetActorLocation();
	MeleeDeath.Forward = FRotator(0.f, DeadPawn->GetAimRotation().Yaw, 0.f).Vector();
	MeleeDeath.DeathTime = World->GetTimeSeconds();
}

void AShieldbreakPlayerController::TryMeleeTrade(AShieldbreakCharacter* Swinger)
{
	using namespace ShieldbreakPlayerControllerPrivate;
	const UWorld* World = GetWorld();
	const AShieldbreakGameState* Match = World ? World->GetGameState<AShieldbreakGameState>() : nullptr;
	const float WindowMs = FMath::Clamp(CVarMeleeTradeMs.GetValueOnGameThread(), 0.f, MaxMeleeTradeMs);
	if (WindowMs <= 0.f || MeleeDeath.bTradeUsed || MeleeDeath.DeadPawn.Get() != Swinger || !Match || Match->IsMatchOver())
	{
		return;
	}
	const double LateMs = (World->GetTimeSeconds() - MeleeDeath.DeathTime) * 1000.0;
	if (LateMs > WindowMs)
	{
		return;
	}
	// One swing per death, whether or not it connects.
	MeleeDeath.bTradeUsed = true;
	AShieldbreakCharacter* KillerPawn = MeleeDeath.KillerPawn.Get();
	const bool bLanded = Swinger->LandMeleeTrade(this, KillerPawn, MeleeDeath.Location, MeleeDeath.Forward);
	UE_LOG(LogShieldbreak, Log, TEXT("MeleeTrade %s swinger=%s killer=%s late=%.0fms"), bLanded ? TEXT("landed") : TEXT("missed"),
		*Swinger->GetName(), *GetNameSafe(KillerPawn), LateMs);
}

// ---- Console ----

void AShieldbreakPlayerController::SB_Bots(int32 Count)
{
	ServerSetBots(Count);
}

void AShieldbreakPlayerController::SB_Skill(int32 Skill)
{
	ServerSetBotSkill(Skill);
}

bool AShieldbreakPlayerController::AuthorizeMatchControl(const TCHAR* CommandName)
{
	// Evaluate locality on the authority, never on the owning client that sent the RPC.
	if (HasAuthority() && IsLocalController()) { return true; }
	UE_LOG(LogShieldbreak, Warning, TEXT("Rejected remote match control: %s"), CommandName);
	ClientMessage(TEXT("Only the host can change match settings."));
	return false;
}

void AShieldbreakPlayerController::ServerSetBots_Implementation(int32 Count)
{
	if (!AuthorizeMatchControl(TEXT("SB_Bots"))) { return; }
	if (AShieldbreakGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AShieldbreakGameMode>() : nullptr)
	{
		GameMode->SetBotCount(Count);
	}
}

void AShieldbreakPlayerController::ServerSetBotSkill_Implementation(int32 Skill)
{
	if (!AuthorizeMatchControl(TEXT("SB_Skill"))) { return; }
	if (AShieldbreakGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AShieldbreakGameMode>() : nullptr)
	{
		GameMode->SetBotSkill(Skill);
	}
}

// ---- Play-test screenshots ----

void AShieldbreakPlayerController::SetupAutoShots()
{
	float FirstDelay = 0.f;
	if (!FParse::Value(FCommandLine::Get(), TEXT("SBAutoShot="), FirstDelay) || FirstDelay <= 0.f)
	{
		return;
	}
	FParse::Value(FCommandLine::Get(), TEXT("SBAutoShotCount="), AutoShotCount);
	FParse::Value(FCommandLine::Get(), TEXT("SBAutoShotInterval="), AutoShotInterval);
	AutoShotCount = FMath::Clamp(AutoShotCount, 1, 30);
	AutoShotInterval = FMath::Max(0.5f, AutoShotInterval);

	GetWorldTimerManager().SetTimer(AutoShotTimerHandle, this, &AShieldbreakPlayerController::TakeAutoShot, AutoShotInterval, true, FirstDelay);
	UE_LOG(LogShieldbreak, Log, TEXT("AutoShot: %d shots, first at %.1fs, every %.1fs."), AutoShotCount, FirstDelay, AutoShotInterval);
}

void AShieldbreakPlayerController::TakeAutoShot()
{
	if (AutoShotIndex >= AutoShotCount)
	{
		GetWorldTimerManager().ClearTimer(AutoShotTimerHandle);
		if (FParse::Param(FCommandLine::Get(), TEXT("SBAutoQuit")))
		{
			UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
		}
		return;
	}

	const FString Dir = FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("AutoShot");
	IFileManager::Get().MakeDirectory(*Dir, true);
	// -SBAutoShotPrefix=name keeps two instances (listen server + client) from overwriting each other.
	FString Prefix = TEXT("shot");
	FParse::Value(FCommandLine::Get(), TEXT("SBAutoShotPrefix="), Prefix);
	const FString File = Dir / FString::Printf(TEXT("%s_%02d.png"), *Prefix, AutoShotIndex);
	FScreenshotRequest::RequestScreenshot(File, true, false);
	UE_LOG(LogShieldbreak, Log, TEXT("AutoShot: requested %s"), *File);
	++AutoShotIndex;
}

// ---- First-run graphics settings ----

void AShieldbreakPlayerController::AutoDetectScalability()
{
	ShieldbreakSettings::AutoDetectGraphics();
}

void AShieldbreakPlayerController::SB_Map(const FString& Map, const FString& Mode)
{
	ServerChangeMap(Map, Mode);
}

void AShieldbreakPlayerController::ServerChangeMap_Implementation(const FString& Map, const FString& Mode)
{
	if (!AuthorizeMatchControl(TEXT("SB_Map"))) { return; }
	if (AShieldbreakGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AShieldbreakGameMode>() : nullptr)
	{
		GameMode->ChangeMap(Map, Mode);
	}
}
