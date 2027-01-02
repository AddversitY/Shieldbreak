// Self-test checks for the roadmap's Wave 1 features: white and black teams, the build label, player names and the
// melee trade window, the controller labels, graphics quality and rejoin. Run only these with -SBSelfTest -SBTestFilter=Roadmap.

#include "Test/ShieldbreakSelfTest.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Game/ShieldbreakBuildInfo.h"
#include "Game/ShieldbreakMapArt.h"
#include "Game/ShieldbreakMaps.h"
#include "Game/ShieldbreakRejoin.h"
#include "Game/ShieldbreakTeams.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProperties.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/NetworkVersion.h"
#include "Player/ShieldbreakCharacter.h"
#include "Player/ShieldbreakInputSet.h"
#include "Player/ShieldbreakPlayerController.h"
#include "Player/ShieldbreakSettings.h"
#include "Shield/ShieldHealthComponent.h"
#include "UI/ShieldbreakHUD.h"
#include "Weapons/ShieldbreakDamageTypes.h"

namespace ShieldbreakRoadmapStepsPrivate
{
	const TCHAR* const TradeCVarName = TEXT("sb.MeleeTradeMs");
	constexpr float MaxTradeMs = 75.f;
	/** Open floor on Crucible, the same spot the other melee-range checks use. */
	const FVector VictimSpot(1200.f, 1450.f, 100.f);
	constexpr float KillerGap = 150.f;

	struct FTradeCase
	{
		const TCHAR* Name;
		float WindowMs;
		/** Seconds between the death and the late swing. */
		float SwingDelay;
		bool bShouldLand;
	};

	bool IsNeutral(const FLinearColor& Color)
	{
		return FMath::IsNearlyEqual(Color.R, Color.G, 0.01f) && FMath::IsNearlyEqual(Color.G, Color.B, 0.01f);
	}

	float TotalHealth(const AShieldbreakCharacter* Character)
	{
		const UShieldHealthComponent* Shield = Character ? Character->GetShieldHealth() : nullptr;
		return Shield ? Shield->GetShield() + Shield->GetOvershield() + Shield->GetHealth() : -1.f;
	}
}

void AShieldbreakSelfTest::BuildRoadmapSteps()
{
	using namespace ShieldbreakRoadmapStepsPrivate;

	Steps.Add({ TEXT("Roadmap: graphics quality"), [this]()
	{
		UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr;
		Check(TEXT("The game has engine graphics settings"), Settings != nullptr);
		if (!Settings) { return; }

		// Use the cached groups only. Applying them would change the renderer and write to the player's ini.
		const Scalability::FQualityLevels Original = Settings->ScalabilityQuality;
		for (int32 Level = 0; Level <= 3; ++Level)
		{
			Settings->SetOverallScalabilityLevel(Level);
			Settings->ScalabilityQuality.ResolutionQuality = 70.f;
			Check(TEXT("The graphics preset remains identifiable at 70% render scale"), ShieldbreakSettings::GetGraphicsQuality() == Level,
				ShieldbreakSettings::GetGraphicsQualityName(Level).ToString());
		}
		Settings->ScalabilityQuality.LandscapeQuality = 0;
		Check(TEXT("Mixed graphics groups report Custom"), ShieldbreakSettings::GetGraphicsQuality() == -1);
		Settings->ScalabilityQuality = Original;

		if (!GIsEditor && Original.ViewDistanceQuality <= 1)
		{
			IConsoleManager& Console = IConsoleManager::Get();
			const IConsoleVariable* ViewDistance = Console.FindConsoleVariable(TEXT("r.ViewDistanceScale"));
			const IConsoleVariable* SkeletalBias = Console.FindConsoleVariable(TEXT("r.SkeletalMeshLODBias"));
			Check(TEXT("Low and Medium apply the view distance and skeletal LOD limits"),
				ViewDistance && FMath::IsNearlyEqual(ViewDistance->GetFloat(), 0.8f) && SkeletalBias && SkeletalBias->GetInt() == 1);
		}
	}, nullptr, 5.f });

	Steps.Add({ TEXT("Roadmap: teams are white and black"), [this]()
	{
		using namespace ShieldbreakTeams;
		const FString WhiteName = GetTeamName(White);
		const FString BlackName = GetTeamName(Black);
		Check(TEXT("The teams are named White Team and Black Team"),
			WhiteName.Equals(TEXT("White Team"), ESearchCase::CaseSensitive) && BlackName.Equals(TEXT("Black Team"), ESearchCase::CaseSensitive),
			FString::Printf(TEXT("'%s' and '%s'"), *WhiteName, *BlackName));
		Check(TEXT("...and a player without a team is on neither"), GetTeamName(NoTeam).Equals(TEXT("No Team"), ESearchCase::CaseSensitive), GetTeamName(NoTeam));
		Check(TEXT("The older Red and Blue ids still mean White and Black"), Red == White && Blue == Black && White != Black);
		Check(TEXT("Team armour and HUD colours have no hue (no red or blue)"),
			IsNeutral(GetTeamColor(White)) && IsNeutral(GetTeamColor(Black)) && IsNeutral(GetTeamUIColor(White)) && IsNeutral(GetTeamUIColor(Black)),
			FString::Printf(TEXT("armour %s / %s, HUD %s / %s"), *GetTeamColor(White).ToString(), *GetTeamColor(Black).ToString(),
				*GetTeamUIColor(White).ToString(), *GetTeamUIColor(Black).ToString()));
		Check(TEXT("...and White is the lighter of the two"), GetTeamColor(White).R > GetTeamColor(Black).R && GetTeamUIColor(White).R > GetTeamUIColor(Black).R);
	}, nullptr, 5.f });

	Steps.Add({ TEXT("Roadmap: Sanctum team sigils are white and black"), [this]()
	{
		// Planning the scenery is pure data, so Sanctum need not be the loaded map.
		FShieldbreakMapLayout Layout;
		const FName MapId = ShieldbreakMaps::Build(FName(TEXT("Sanctum")), Layout);
		int32 WhiteEnd = 0, BlackEnd = 0;
		int32 Total = 0;
		FLinearColor WhiteTint = FLinearColor::Transparent;
		FLinearColor BlackTint = FLinearColor::Transparent;
		for (const FShieldbreakArtGroup& Group : ShieldbreakMapArt::Plan(MapId, Layout))
		{
			if (Group.Piece != FName(TEXT("Sigil"))) { continue; }
			for (const FTransform& At : Group.Instances)
			{
				++Total;
				if (At.GetLocation().X < 0.0)
				{
					++WhiteEnd;
					WhiteTint = Group.TeamTint;
				}
				else if (At.GetLocation().X > 0.0)
				{
					++BlackEnd;
					BlackTint = Group.TeamTint;
				}
			}
		}
		Check(TEXT("Sanctum has one team sigil at each end"), WhiteEnd == 1 && BlackEnd == 1 && Total == 2,
			FString::Printf(TEXT("%d at -X, %d at +X, %d total"), WhiteEnd, BlackEnd, Total));
		Check(TEXT("Sanctum team sigils are white and black"),
			WhiteTint.Equals(FLinearColor(0.6f, 0.6f, 0.6f), 0.01f)
			&& BlackTint.Equals(ShieldbreakTeams::GetTeamColor(ShieldbreakTeams::Black), 0.01f),
			FString::Printf(TEXT("%s at -X, %s at +X"), *WhiteTint.ToString(), *BlackTint.ToString()));
	}, nullptr, 5.f });

	Steps.Add({ TEXT("Roadmap: build label"), [this]()
	{
		const FString Label = ShieldbreakBuildInfo::GetLabel();
		Check(TEXT("The build label is one clean line of text"),
			!Label.IsEmpty() && Label.TrimStartAndEnd().Len() == Label.Len() && !Label.Contains(TEXT("\n")) && !Label.Contains(TEXT("\r")),
			FString::Printf(TEXT("'%s'"), *Label));
		if (!FPlatformProperties::RequiresCookedData())
		{
			// A stamp left by the last packaging run must not leak into editor builds.
			Check(TEXT("An uncooked build is labelled dev"), Label.Equals(TEXT("dev"), ESearchCase::CaseSensitive), Label);
		}
		const uint32 Expected = ShieldbreakBuildInfo::GetNetworkVersion();
		const uint32 InUse = FNetworkVersion::GetLocalNetworkVersion(true);
		Check(TEXT("The network version comes from the build label"), InUse == Expected, FString::Printf(TEXT("%u in use, %u expected"), InUse, Expected));
	}, nullptr, 5.f });

	Steps.Add({ TEXT("Roadmap: player names are cleaned"), [this]()
	{
		struct FNameCase
		{
			const TCHAR* Typed;
			const TCHAR* Kept;
		};
		const FNameCase Cases[] =
		{
			{ TEXT("Nova_01-A"), TEXT("Nova_01-A") },
			{ TEXT("  Two   Words  "), TEXT("Two Words") },
			{ TEXT("<b>Nova</b>?listen"), TEXT("bNovablisten") },
			{ TEXT("\tNo\r\nva"), TEXT("Nova") },
			{ TEXT("ABCDEFGHIJKLMNOPQRST"), TEXT("ABCDEFGHIJKLMNOP") }, // 16 at most
			{ TEXT("ABCDEFGHIJKLMNO PQ"), TEXT("ABCDEFGHIJKLMNO") },    // the 16th is a space, which is trimmed
			{ TEXT("?!/=%"), TEXT("") },
			{ TEXT("   "), TEXT("") },
		};
		// Exercise the shared client/server filter without writing test names to GameUserSettings.ini.
		const FString Original = ShieldbreakSettings::GetPlayerName();
		FString Wrong;
		for (const FNameCase& Case : Cases)
		{
			const FString Got = ShieldbreakSettings::SanitizePlayerName(Case.Typed);
			if (!Got.Equals(Case.Kept, ESearchCase::CaseSensitive))
			{
				Wrong += FString::Printf(TEXT("[%s] gave [%s], expected [%s]; "), Case.Typed, *Got, Case.Kept);
			}
		}
		Check(TEXT("Player names keep 16 plain characters and drop markup, URL options and stray spaces"), Wrong.IsEmpty(),
			Wrong.IsEmpty() ? FString::Printf(TEXT("%d names"), static_cast<int32>(UE_ARRAY_COUNT(Cases))) : Wrong);
		Check(TEXT("...and the player's own name is unchanged and valid"),
			ShieldbreakSettings::GetPlayerName().Equals(Original, ESearchCase::CaseSensitive)
			&& ShieldbreakSettings::SanitizePlayerName(Original).Equals(Original, ESearchCase::CaseSensitive));
	}, nullptr, 5.f });

	Steps.Add({ TEXT("Roadmap: rejoin reservations"), [this]()
	{
		FShieldbreakRejoinSlots Slots;
		FShieldbreakRejoinRecord Record;
		Record.Key = TEXT("player-one-token");
		Record.Team = 1;
		Record.Kills = 7;
		Record.Deaths = 3;
		Slots.Reserve(Record, 100.0, 90.0);
		Check(TEXT("A dropped player's slot is held on their team"),
			Slots.Num(101.0) == 1 && Slots.NumOnTeam(1, 101.0) == 1 && Slots.NumOnTeam(0, 101.0) == 0 && Slots.Has(Record.Key, 189.0));
		Check(TEXT("...and let go when the window ends"), Slots.Num(190.0) == 0 && !Slots.Has(Record.Key, 190.0));
		FShieldbreakRejoinRecord Out;
		Check(TEXT("Only the same token can claim it"), !Slots.Claim(TEXT("player-two-token"), 101.0, Out)
			&& !Slots.Claim(TEXT("PLAYER-ONE-TOKEN"), 101.0, Out) && !Slots.Claim(FString(), 101.0, Out) && Slots.Num(101.0) == 1);
		Check(TEXT("A claim returns the stats, once"), Slots.Claim(Record.Key, 101.0, Out) && Out.Team == 1 && Out.Kills == 7
			&& Out.Deaths == 3 && !Slots.Claim(Record.Key, 101.0, Out) && Slots.Num(101.0) == 0);
		Slots.Reserve(Record, 100.0, 90.0);
		Slots.Reserve(Record, 150.0, 90.0);
		Slots.ResetStats();
		Check(TEXT("Leaving twice holds one slot, and a new round clears its stats but keeps it"),
			Slots.Num(200.0) == 1 && Slots.Claim(Record.Key, 200.0, Out) && Out.Kills == 0 && Out.Deaths == 0 && Out.Team == 1);
		Slots.Reserve(Record, 100.0, 0.0);
		Check(TEXT("A zero window holds nothing"), Slots.Num(100.0) == 0);

		Check(TEXT("Tokens are 8 to 64 plain characters"),
			ShieldbreakRejoin::SanitizeKey(TEXT("abcDEF12-_")) == TEXT("abcDEF12-_")
			&& ShieldbreakRejoin::SanitizeKey(TEXT("short")).IsEmpty() && ShieldbreakRejoin::SanitizeKey(TEXT("has space 123")).IsEmpty()
			&& ShieldbreakRejoin::SanitizeKey(TEXT("token?listen=1")).IsEmpty()
			&& ShieldbreakRejoin::SanitizeKey(FString::ChrN(65, TEXT('a'))).IsEmpty());

		// Counts are { White, Black }.
		const int32 Empty[2] = { 0, 0 };
		const int32 Four[2] = { 4, 3 };
		const int32 Three[2] = { 3, 3 };
		const int32 HeldWhite[2] = { 1, 0 };
		Check(TEXT("A returning player goes back to their team, unless four people are on it"),
			ShieldbreakRejoin::PickTeam(1, Three, Empty, Empty, 4) == 1 && ShieldbreakRejoin::PickTeam(0, Three, Empty, Empty, 4) == 0
			&& ShieldbreakRejoin::PickTeam(0, Four, Empty, Empty, 4) == 1);
		Check(TEXT("A newcomer doesn't take the last slot on a team that is holding it"),
			ShieldbreakRejoin::PickTeam(255, Three, Empty, HeldWhite, 4) == 1);
		const int32 MixedHumans[2] = { 4, 2 };
		const int32 HeldBlack[2] = { 0, 1 };
		const int32 BlackBots[2] = { 0, 2 };
		Check(TEXT("A returning player can replace a bot even when another seat on the same team is held"),
			ShieldbreakRejoin::PickTeam(1, MixedHumans, BlackBots, HeldBlack, 4) == 1);
	}, nullptr, 5.f });

	Steps.Add({ TEXT("Roadmap: controller labels"), [this]()
	{
		UShieldbreakInputSet* Inputs = UShieldbreakInputSet::Get();
		// Exercise temporary mappings without writing the player's key settings to disk.
		TArray<FKey> SavedKeys;
		for (const FShieldbreakKeyBinding& Binding : Inputs->GetBindings())
		{
			SavedKeys.Add(Binding.Key);
		}
		Inputs->ResetToDefaults(false);

		FString Unnamed;
		for (const FShieldbreakKeyBinding& Binding : Inputs->GetBindings())
		{
			const FString Pad = Inputs->GetKeyName(Binding.Id, true);
			if (Pad == TEXT("?") || Pad == TEXT("-"))
			{
				Unnamed += Binding.Id.ToString() + TEXT(" ");
			}
		}
		Check(TEXT("Every control has a controller label"), Unnamed.IsEmpty(), Unnamed);

		auto Card = [](bool bGamepad) { return FString::Join(AShieldbreakHUD::MakeHelpLines(bGamepad), TEXT(" | ")); };
		auto Tips = [](bool bGamepad)
		{
			FString All;
			for (int32 Index = 0; Index < AShieldbreakHUD::TipCount; ++Index)
			{
				All += AShieldbreakHUD::MakeTip(Index, bGamepad) + TEXT(" | ");
			}
			return All;
		};
		const FString PadCard = Card(true);
		const FString KeyCard = Card(false);
		Check(TEXT("The controller F1 card shows controller buttons and no keyboard ones"),
			PadCard.Contains(TEXT("GAMEPAD")) && PadCard.Contains(TEXT("[Left stick] move")) && PadCard.Contains(TEXT("[RT] fire"))
			&& PadCard.Contains(TEXT("[RB] melee")) && !PadCard.Contains(TEXT("[LMB]")) && !PadCard.Contains(TEXT("[F1]"))
			&& !PadCard.Contains(TEXT("SB_Bots")) && !PadCard.Contains(TEXT("[?]")), PadCard);
		Check(TEXT("The keyboard F1 card shows keys"),
			KeyCard.Contains(TEXT("KEYBOARD + MOUSE")) && KeyCard.Contains(TEXT("[LMB] fire")) && KeyCard.Contains(TEXT("[F] melee"))
			&& !KeyCard.Contains(TEXT("[RT]")) && !KeyCard.Contains(TEXT("[?]")), KeyCard);
		const FString PadTips = Tips(true);
		Check(TEXT("Controller tips name controller buttons"),
			PadTips.Contains(TEXT("[RB]")) && PadTips.Contains(TEXT("[D-pad down]")) && PadTips.Contains(TEXT("[Menu]"))
			&& !PadTips.Contains(TEXT("[F1]")) && !PadTips.Contains(TEXT("[Esc]")) && !PadTips.Contains(TEXT("[?]")), PadTips);
		Check(TEXT("There is no tip past the last one"), AShieldbreakHUD::MakeTip(AShieldbreakHUD::TipCount, false).IsEmpty());

		const int32 MeleeIndex = Inputs->GetBindings().IndexOfByPredicate([](const FShieldbreakKeyBinding& Binding) { return Binding.Id == TEXT("Melee"); });
		Inputs->Rebind(MeleeIndex, EKeys::K, false);
		Check(TEXT("A rebound key shows on the card and in the tips, and the controller button stays"),
			Card(false).Contains(TEXT("[K] melee")) && Tips(false).Contains(TEXT("melee [K]")) && Card(true).Contains(TEXT("[RB] melee")));
		Inputs->SetAllKeys(SavedKeys, false);
	}, nullptr, 5.f });

	Steps.Add({ TEXT("Roadmap: Break Pulse hit marker"),
		[this]()
		{
			ClearDummies();
			A = PossessLocalDummy(FTransform(VictimSpot));
			const uint8 Team = ShieldbreakTeams::GetTeam(GetWorld()->GetFirstPlayerController());
			B = SpawnTeamDummy(VictimSpot + FVector(250.f, 0.f, 0.f), 180.f,
				Team == ShieldbreakTeams::White ? ShieldbreakTeams::Black : ShieldbreakTeams::White);
		},
		[this](float Elapsed)
		{
			if (Elapsed < 0.5f) { return false; }
			AShieldbreakPlayerController* PC = Cast<AShieldbreakPlayerController>(GetWorld()->GetFirstPlayerController());
			bool bConfirmed = false;
			if (PC && A && B && PC->GetPawn() == A.Get() && A->GetShieldHealth() && B->GetShieldHealth())
			{
				A->SetInstigator(nullptr);
				Damage(A, A->GetShieldHealth()->GetMaxShield(), UDamageType_Ballistic::StaticClass());
				const float Before = B->GetShieldHealth()->GetShield();
				const float LastMarker = PC->GetLastHitConfirmTime();
				A->GetShieldHealth()->TryBreakPulse();
				bConfirmed = B->GetShieldHealth()->GetShield() < Before
					&& PC->GetLastHitConfirmTime() > LastMarker && PC->WasLastHitShield();
			}
			Check(TEXT("Break Pulse confirms shield damage to the controlling player without a spawn instigator"), bConfirmed);
			ClearDummies();
			return true;
		}, 5.f });

	Steps.Add({ TEXT("Roadmap: melee trade setting"), [this]()
	{
		const IConsoleVariable* Window = IConsoleManager::Get().FindConsoleVariable(TradeCVarName);
		const float Value = Window ? Window->GetFloat() : -1.f;
		Check(TEXT("sb.MeleeTradeMs is between 0 and 75"), Window && Value >= 0.f && Value <= MaxTradeMs, FString::Printf(TEXT("%.1f ms"), Value));
	}, nullptr, 5.f });

	// The variable itself takes any number; the server clamps it when a swing arrives. So the bounds are tested by what a
	// late swing does. The first case proves a trade can land here at all, without which the other three would mean nothing.
	static const FTradeCase TradeCases[] =
	{
		{ TEXT("a swing in time lands"), 10000.f, 0.f, true },
		{ TEXT("a huge window still ends at 75 ms"), 10000.f, 0.1f, false },
		{ TEXT("0 turns trades off"), 0.f, 0.f, false },
		{ TEXT("a negative window counts as off"), -50.f, 0.f, false },
	};
	for (const FTradeCase& Case : TradeCases)
	{
		Steps.Add({ FString::Printf(TEXT("Roadmap: melee trade, %s"), Case.Name),
			[this]()
			{
				ClearDummies();
				A = PossessLocalDummy(FTransform(VictimSpot));
				const uint8 VictimTeam = ShieldbreakTeams::GetTeam(GetWorld()->GetFirstPlayerController());
				B = SpawnTeamDummy(VictimSpot + FVector(KillerGap, 0.f, 0.f), 180.f,
					VictimTeam == ShieldbreakTeams::White ? ShieldbreakTeams::Black : ShieldbreakTeams::White);
			},
			[this, Case](float Elapsed)
			{
				AShieldbreakPlayerController* PC = Cast<AShieldbreakPlayerController>(GetWorld()->GetFirstPlayerController());
				IConsoleVariable* Window = IConsoleManager::Get().FindConsoleVariable(TradeCVarName);
				const FString What = FString::Printf(TEXT("Melee trade: %s"), Case.Name);
				if (!PC || !Window || !A || !B || !B->GetController())
				{
					Check(What, false, TEXT("the two fighters or sb.MeleeTradeMs are missing"));
					ClearDummies();
					return true;
				}
				if (Phase == 0)
				{
					if (Elapsed < 0.5f) { return false; } // both land on the floor first
					UGameplayStatics::ApplyDamage(A, 1000.f, B->GetController(), B, UDamageType_Melee::StaticClass());
					if (A->IsAlive() || PC->GetPawn() == A.Get())
					{
						Check(What, false, TEXT("the melee did not kill the local player"));
						ClearDummies();
						return true;
					}
					Mark = Now();
					Phase = 1;
				}
				const float Late = Now() - Mark;
				if (Late < Case.SwingDelay) { return false; }

				const float Before = TotalHealth(B);
				const float Original = Window->GetFloat();
				Window->Set(Case.WindowMs, ECVF_SetByConsole);
				const float Applied = Window->GetFloat();
				PC->ServerMeleeSwing(A);
				Window->Set(Original, ECVF_SetByConsole);
				const float Lost = Before - TotalHealth(B);
				Check(What, FMath::IsNearlyEqual(Applied, Case.WindowMs) && (Lost > 1.f) == Case.bShouldLand,
					FString::Printf(TEXT("window set to %.0f ms, swing %.0f ms after the death, killer lost %.1f"), Applied, Late * 1000.f, Lost));
				ClearDummies();
				return true;
			}, 5.f });
	}
}
