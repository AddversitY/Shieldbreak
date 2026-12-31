#include "UI/SShieldbreakMainMenu.h"

#include "Brushes/SlateDynamicImageBrush.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/ShieldbreakBuildInfo.h"
#include "Game/ShieldbreakGameInstance.h"
#include "Game/ShieldbreakGameMode.h"
#include "Game/ShieldbreakMatchRules.h"
#include "Game/ShieldbreakShaderWarmup.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/Paths.h"
#include "Online/ShieldbreakOnlineSession.h"
#include "Player/ShieldbreakPlayerController.h"
#include "Styling/CoreStyle.h"
#include "UI/ShieldbreakMenu.h"
#include "UI/SShieldbreakMenus.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace ShieldbreakMenuPrivate
{
	const FLinearColor Ink(0.025f, 0.024f, 0.023f);
	const FLinearColor Accent(1.f, 0.66f, 0.2f);
	const FLinearColor Muted(0.66f, 0.66f, 0.66f);
	struct FChoice
	{
		const TCHAR* Name;
		const TCHAR* Description;
	};
	constexpr FChoice Maps[] = {
		{ TEXT("Keel"), TEXT("Fight for rockets above the trench or flank through the galleries.") },
		{ TEXT("Bastion"), TEXT("Control long sightlines from the tower above the pit.") },
		{ TEXT("Sanctum"), TEXT("Cover the courtyard crossing from twin temple perches.") },
		{ TEXT("Creekbed"), TEXT("Push along the creek or ambush from the cave.") },
		{ TEXT("Spire"), TEXT("Ride the lifts to contest the crown and upper galleries.") }
	};
	// Same order as ShieldbreakMenu::GetModes() and EShieldbreakGameType.
	constexpr FChoice Modes[] = {
		{ TEXT("Slayer"), TEXT("Each enemy kill earns your team a point.") },
		{ TEXT("Capture the Flag"), TEXT("Bring their flag to your base while yours is home.") },
		{ TEXT("King of the Hill"), TEXT("Hold the moving hill uncontested to score each second.") },
		{ TEXT("Oddball"), TEXT("Carry the ball to score each second. Protect your carrier.") }
	};
	constexpr const TCHAR* Skills[] = { TEXT("Easy"), TEXT("Normal"), TEXT("Heroic"), TEXT("Legendary") };
	FText Label(const FString& Value) { return FText::FromString(Value); }

	/** Cracked-shield emblem staged as Content/Splash/Emblem.png. Null when the file is absent. */
	const FSlateBrush* EmblemBrush()
	{
		static TSharedPtr<FSlateDynamicImageBrush> Brush;
		static bool bTried = false;
		if (!bTried)
		{
			bTried = true;
			const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Splash/Emblem.png"));
			if (FPaths::FileExists(File))
			{
				Brush = MakeShared<FSlateDynamicImageBrush>(FName(*File), FVector2D(72.f, 72.f));
			}
		}
		return Brush.Get();
	}
}

void SShieldbreakMainMenu::Construct(const FArguments& InArgs)
{
	using namespace ShieldbreakMenuPrivate;
	Controller = InArgs._Controller;
	bInMatch = InArgs._InMatch;
	const FSlateBrush* White = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
	if (!bInMatch) { ShieldbreakShaderWarmup::Start(); }
	ChildSlot
	[
		SNew(SBorder).BorderImage(White).BorderBackgroundColor(Ink).Padding(0)
		[
			SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
			[
				SNew(SBox).WidthOverride(1280).HeightOverride(720)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(96, 64, 96, 8)
					[SNew(STextBlock).Text(Label(TEXT("4v4  /  ARENA COMBAT"))).ColorAndOpacity(Accent)
						.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 12))]
					+ SVerticalBox::Slot().AutoHeight().Padding(92, 0, 0, 28)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 16, 0)
						[
							SNew(SBox).WidthOverride(72).HeightOverride(72).Visibility(EmblemBrush() ? EVisibility::Visible : EVisibility::Collapsed)
							[SNew(SImage).Image(EmblemBrush())]
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[SNew(STextBlock).Text(Label(TEXT("SHIELDBREAK"))).ColorAndOpacity(FLinearColor::White)
							.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 54))]
					]
					+ SVerticalBox::Slot().FillHeight(1).Padding(96, 0, 0, 0)
					.HAlign(HAlign_Left)
					[SAssignNew(ContentWidth, SBox).WidthOverride(440)[SAssignNew(Actions, SVerticalBox)]]
					+ SVerticalBox::Slot().AutoHeight().Padding(96, 10, 96, 24)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1)
						[SNew(STextBlock).Text(Label(TEXT("Includes assets from Lyra Starter Game by Epic Games.\n"
							"Unreal Engine, Copyright 1998-2026, Epic Games, Inc. All rights reserved.")))
							.ColorAndOpacity(Muted).Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 10))]
						+ SHorizontalBox::Slot().AutoWidth()
						[SNew(STextBlock).Text(Label(FString::Printf(TEXT("PRE-ALPHA  /  %s\nESC  /  BACK"), *ShieldbreakBuildInfo::GetLabel())))
							.Justification(ETextJustify::Right).ColorAndOpacity(Muted).Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 10))]
					]
				]
			]
		]
	];
	Home();
}

UShieldbreakGameInstance* SShieldbreakMainMenu::Session() const
{
	return Controller.IsValid() ? Controller->GetGameInstance<UShieldbreakGameInstance>() : nullptr;
}

bool SShieldbreakMainMenu::IsListenHost() const
{
	return bInMatch && Controller.IsValid() && Controller->IsLocalController() && Controller->HasAuthority()
		&& Controller->GetNetMode() == NM_ListenServer;
}

FReply SShieldbreakMainMenu::OnFocusReceived(const FGeometry& Geometry, const FFocusEvent& Event)
{
	// The controller initially focuses the root, as do overlays when they close.
	if (TSharedPtr<SWidget> Control = FirstControl.Pin())
	{
		return FReply::Handled().SetUserFocus(Control.ToSharedRef(), EFocusCause::Navigation);
	}
	return FReply::Handled();
}

void SShieldbreakMainMenu::FocusFirst(const TSharedRef<SWidget>& Control)
{
	if (FirstControl.IsValid()) { return; }
	FirstControl = Control;
	// Construct runs before the controller attaches us to the viewport.
	if (GetParentWidget().IsValid())
	{
		FSlateApplication::Get().SetAllUserFocus(Control, EFocusCause::Navigation);
	}
}

void SShieldbreakMainMenu::Heading(EPage NewPage, const FString& LabelText)
{
	Page = NewPage;
	FirstControl.Reset();
	Actions->ClearChildren();
	StatusText.Reset();
	AddressBox.Reset();
	CodeBox.Reset();
	bConnectionError = false;
	ContentWidth->SetWidthOverride(440);
	Actions->AddSlot().AutoHeight().Padding(0, 0, 0, 12)
	[SNew(STextBlock).Text(ShieldbreakMenuPrivate::Label(LabelText)).ColorAndOpacity(ShieldbreakMenuPrivate::Accent)
		.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 12))];
}

TSharedRef<STextBlock> SShieldbreakMainMenu::Action(const FText& LabelText, TFunction<void()> Callback)
{
	const TSharedRef<STextBlock> ButtonText = SNew(STextBlock).Text(LabelText).ColorAndOpacity(FLinearColor::White)
		.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 18));
	const TSharedRef<SButton> Button = SNew(SButton).ButtonStyle(&ShieldbreakMenuStyle::Button())
		.ContentPadding(FMargin(20, 10)).HAlign(HAlign_Left)
		.OnClicked_Lambda([Callback]() { Callback(); return FReply::Handled(); })[ButtonText];
	Actions->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Button];
	FocusFirst(Button);
	return ButtonText;
}

void SShieldbreakMainMenu::Note(const FText& LabelText)
{
	Actions->AddSlot().AutoHeight().Padding(0, 8)
	[SNew(STextBlock).Text(LabelText).AutoWrapText(true).ColorAndOpacity(ShieldbreakMenuPrivate::Muted)
		.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 12))];
}

void SShieldbreakMainMenu::Home()
{
	using namespace ShieldbreakMenuPrivate;
	Heading(EPage::Home, bInMatch ? TEXT("MATCH") : TEXT("MAIN MENU"));
	if (bInMatch)
	{
		Action(Label(TEXT("RESUME")), [this]() { if (Controller.IsValid()) { Controller->CloseMainMenu(); } });
		if (IsListenHost())
		{
			Action(Label(TEXT("CHANGE MATCH")), [this]() { Multiplayer(EPage::Change); });
		}
		Action(Label(TEXT("LEAVE MATCH")), [this]() {
			Heading(EPage::Leave, TEXT("LEAVE MATCH?"));
			Note(Label(TEXT("Leaving a hosted match disconnects its players.")));
			Action(Label(TEXT("LEAVE")), [this]() { ShieldbreakMenu::ReturnToMainMenu(Controller.Get()); });
			Action(Label(TEXT("BACK")), [this]() { Home(); });
		});
	}
	else
	{
		// Keep Play focusable while the shaders load so Accept never falls through to Join.
		const TSharedRef<STextBlock> PlayText = Action(Label(TEXT("PLAY")), [this]() {
			if (ShieldbreakShaderWarmup::IsReady()) { Play(); }
		});
		if (!ShieldbreakShaderWarmup::IsReady())
		{
			PlayText->SetText(Label(TEXT("PLAY    /    PREPARING SHADERS")));
			PlayText->SetColorAndOpacity(FSlateColor(Accent));
			RegisterActiveTimer(0.1f, FWidgetActiveTimerDelegate::CreateLambda(
				[WeakText = TWeakPtr<STextBlock>(PlayText), LastPercent = -1](double, float) mutable
			{
				const TSharedPtr<STextBlock> LiveText = WeakText.Pin();
				if (!LiveText) { return EActiveTimerReturnType::Stop; }
				if (ShieldbreakShaderWarmup::IsReady())
				{
					LiveText->SetText(Label(TEXT("PLAY")));
					LiveText->SetColorAndOpacity(FSlateColor(FLinearColor::White));
					return EActiveTimerReturnType::Stop;
				}
				const int32 Percent = FMath::FloorToInt(ShieldbreakShaderWarmup::GetProgress() * 100.f);
				if (Percent != LastPercent)
				{
					LastPercent = Percent;
					LiveText->SetText(Label(FString::Printf(TEXT("PLAY    /    SHADERS  %d%%"), Percent)));
				}
				return EActiveTimerReturnType::Continue;
			}));
		}
		Action(Label(TEXT("JOIN")), [this]() { Join(); });
	}
	Action(Label(TEXT("SETTINGS")), [this]() { SShieldbreakSettingsMenu::Open(AsShared()); });
	Action(Label(TEXT("CONTROLS")), [this]() { SShieldbreakControlsMenu::Open(AsShared()); });
	Action(Label(TEXT("EXIT")), [this]() { UKismetSystemLibrary::QuitGame(Controller.Get(), Controller.Get(), EQuitPreference::Quit, false); });
	if (IsListenHost())
	{
		const UShieldbreakGameInstance* Instance = Session();
		const FString Address = Instance ? Instance->GetLanAddress() : FString();
		const FString Code = Instance && Instance->IsJoinCodeAvailable() ? Instance->GetActiveJoinCode() : FString();
		FString Info = TEXT("LAN IP   ") + (Address.IsEmpty() ? FString(TEXT("Unavailable")) : Address);
		if (!Code.IsEmpty()) { Info += TEXT("      JOIN CODE   ") + Code; }
		Note(Label(Info));
	}
}

void SShieldbreakMainMenu::Play()
{
	using namespace ShieldbreakMenuPrivate;
	Heading(EPage::Play, TEXT("PLAY  /  4v4"));
	Action(Label(TEXT("MULTIPLAYER")), [this]() { Multiplayer(EPage::Browse); });
	Action(Label(TEXT("HOST MATCH")), [this]() { Multiplayer(EPage::Host); });
	Action(Label(TEXT("PRACTICE")), [this]() { Multiplayer(EPage::Practice); });
	Action(Label(TEXT("BACK")), [this]() { Home(); });
}

void SShieldbreakMainMenu::Multiplayer(EPage Intent)
{
	using namespace ShieldbreakMenuPrivate;
	const TCHAR* Title = TEXT("MULTIPLAYER");
	const TCHAR* Primary = TEXT("DONE");
	if (Intent == EPage::Host)
	{
		Title = TEXT("MULTIPLAYER  /  HOST MATCH");
		Primary = TEXT("HOST MATCH");
	}
	else if (Intent == EPage::Practice)
	{
		Title = TEXT("MULTIPLAYER  /  PRACTICE");
		Primary = TEXT("START PRACTICE");
	}
	else if (Intent == EPage::Change)
	{
		if (!IsListenHost()) { return; }
		Title = TEXT("CHANGE MATCH  /  4v4");
		Primary = TEXT("CHANGE MATCH");
		const AShieldbreakGameMode* Rules = Controller->GetWorld()->GetAuthGameMode<AShieldbreakGameMode>();
		if (Rules)
		{
			for (int32 Index = 0; Index < UE_ARRAY_COUNT(Maps); ++Index)
			{
				if (Rules->GetMapId() == FName(Maps[Index].Name)) { MapIndex = Index; }
			}
			const int32 CurrentMode = static_cast<int32>(Rules->GetGameType());
			if (ShieldbreakMenu::GetModes().IsValidIndex(CurrentMode)) { ModeIndex = CurrentMode; }
		}
	}
	Heading(Intent, Title);
	ContentWidth->SetWidthOverride(1088);
	TSharedPtr<SVerticalBox> MapList;
	TSharedPtr<SVerticalBox> GameTypes;
	Actions->AddSlot().AutoHeight()
	[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 24, 0)[SAssignNew(MapList, SVerticalBox)]
		+ SHorizontalBox::Slot().FillWidth(1)[SAssignNew(GameTypes, SVerticalBox)]];
	MapList->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
	[SNew(STextBlock).Text(Label(TEXT("MAP"))).ColorAndOpacity(Muted)
		.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 10))];
	GameTypes->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
	[SNew(STextBlock).Text(Label(TEXT("GAME TYPE  /  4v4"))).ColorAndOpacity(Muted)
		.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 10))];

	// Keep the widgets alive across selection changes so the D-pad stays on the chosen row.
	auto AddChoice = [this](SVerticalBox& Column, const FChoice& Choice, int32 Index, bool bMap)
	{
		const TSharedRef<SButton> Row = SNew(SButton).ButtonStyle(&ShieldbreakMenuStyle::Button())
			.ContentPadding(FMargin(16, 4)).HAlign(HAlign_Left)
			.OnClicked_Lambda([this, Index, bMap]() {
				(bMap ? MapIndex : ModeIndex) = Index;
				return FReply::Handled();
			})
			[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[SNew(STextBlock).Text(Label(Choice.Name)).Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 14))
					.ColorAndOpacity_Lambda([this, Index, bMap]() {
						return FSlateColor(Index == (bMap ? MapIndex : ModeIndex) ? Accent : FLinearColor::White);
					})]
				+ SVerticalBox::Slot().AutoHeight()
				[SNew(STextBlock).Text(Label(Choice.Description)).ColorAndOpacity(Muted)
					.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 10))]];
		Column.AddSlot().AutoHeight().Padding(0, 0, 0, 5)[SNew(SBox).HeightOverride(50)[Row]];
		if (bMap && Index == MapIndex) { FocusFirst(Row); }
	};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Maps); ++Index) { AddChoice(*MapList, Maps[Index], Index, true); }
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Modes); ++Index) { AddChoice(*GameTypes, Modes[Index], Index, false); }

	// The fifth map has no corresponding mode. Use that row for both host settings.
	if (Intent == EPage::Host)
	{
		GameTypes->AddSlot().AutoHeight()
		[SNew(SBox).HeightOverride(50).VAlign(VAlign_Center)
			[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1)
				[ShieldbreakMenuStyle::MakeChooser(Label(TEXT("Bot fill")),
					[this]() { return BotFill == 0 ? Label(TEXT("Off")) : FText::AsNumber(BotFill); },
					[this](int32 Delta) {
						constexpr int32 Slots = ShieldbreakMatchRules::MaxPlayers;
						BotFill = (BotFill + Delta + Slots) % Slots; // The host occupies one slot.
					}, 78, 58, true)]
				+ SHorizontalBox::Slot().AutoWidth()
				[ShieldbreakMenuStyle::MakeChooser(Label(TEXT("Bot skill")),
					[this]() { return Label(Skills[BotSkill]); },
					[this](int32 Delta) {
						const int32 Count = FMath::Min<int32>(UE_ARRAY_COUNT(Skills), AShieldbreakGameMode::GetMaxBotSkill() + 1);
						BotSkill = (BotSkill + Delta + Count) % Count;
					}, 80, 108, true)]]];
	}

	TSharedPtr<SHorizontalBox> Commands;
	Actions->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[SAssignNew(Commands, SHorizontalBox)];
	auto AddCommand = [&Commands](const TCHAR* Caption, TFunction<void()> Execute, const FLinearColor& Color)
	{
		Commands->AddSlot().FillWidth(1).Padding(0, 0, 6, 0)
		[SNew(SButton).ButtonStyle(&ShieldbreakMenuStyle::Button()).ContentPadding(FMargin(16, 10))
			.HAlign(HAlign_Center).OnClicked_Lambda([Execute]() { Execute(); return FReply::Handled(); })
			[SNew(STextBlock).Text(Label(Caption)).ColorAndOpacity(Color)
				.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 15))]];
	};
	AddCommand(TEXT("BACK"), [this]() { Back(); }, FLinearColor::White);
	const UShieldbreakGameInstance* Instance = Session();
	if (Intent == EPage::Host && Instance && Instance->IsJoinCodeAvailable())
	{
		AddCommand(TEXT("HOST WITH CODE"), [this]() { StartMatch(true); }, Accent);
	}
	AddCommand(Primary, [this]() { StartMatch(); }, Accent);
	Actions->AddSlot().AutoHeight().Padding(0, 8, 0, 0)
	[SAssignNew(StatusText, STextBlock).ColorAndOpacity(Muted).Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 11))];
	if (Intent == EPage::Change) { StatusText->SetText(Label(TEXT("Restarts the match for everyone. Bot settings stay the same."))); }
	else if (Intent == EPage::Host) { StatusText->SetText(Label(TEXT("Players take priority over bots as they join."))); }
}

void SShieldbreakMainMenu::StartMatch(bool bWithCode)
{
	using namespace ShieldbreakMenuPrivate;
	if (!Controller.IsValid()) { return; }
	if (Page == EPage::Browse) { Play(); return; }
	const FString& Mode = ShieldbreakMenu::GetModes()[ModeIndex];
	if (Page == EPage::Change)
	{
		if (IsListenHost())
		{
			Controller->SB_Map(Maps[MapIndex].Name, Mode);
			Controller->CloseMainMenu();
		}
		return;
	}
	const bool bHost = Page == EPage::Host;
	const FString Options = ShieldbreakMenu::BuildMatchOptions(FName(Maps[MapIndex].Name), Mode,
		bHost ? BotFill : ShieldbreakMatchRules::MaxPlayers - 1, bHost ? BotSkill : 1, bHost) + TEXT("?Teams=1");
	if (bHost && bWithCode)
	{
		UShieldbreakGameInstance* Instance = Session();
		// The service can also report a failure synchronously via ShowConnectionError.
		StatusText->SetText(Label(TEXT("Creating match...")));
		if (!Instance || !Instance->IsJoinCodeAvailable() || !Instance->HostWithJoinCode(Options))
		{
			StatusText->SetText(Label(TEXT("Could not start a coded match. Try again shortly.")));
		}
		return;
	}
	UGameplayStatics::OpenLevel(Controller.Get(), TEXT("/Engine/Maps/Entry"), true, Options);
}

bool SShieldbreakMainMenu::IsValidAddress(const FString& Address)
{
	// Direct host[:port] only: reject travel options, paths and command text.
	if (Address.IsEmpty() || Address.Len() > 253) { return false; }
	FString HostPart, PortPart;
	if (Address.Split(TEXT(":"), &HostPart, &PortPart))
	{
		if (!PortPart.IsNumeric() || PortPart.Len() > 5 || FCString::Atoi(*PortPart) < 1 || FCString::Atoi(*PortPart) > 65535) { return false; }
	}
	else { HostPart = Address; }
	if (HostPart.IsEmpty() || HostPart.StartsWith(TEXT(".")) || HostPart.EndsWith(TEXT("."))) { return false; }
	for (TCHAR Ch : HostPart)
	{
		if (!(FChar::IsAlnum(Ch) || Ch == TEXT('.') || Ch == TEXT('-'))) { return false; }
	}
	return true;
}

void SShieldbreakMainMenu::Join(bool bWithCode)
{
	using namespace ShieldbreakMenuPrivate;
	const UShieldbreakGameInstance* Instance = Session();
	const bool bCodes = Instance && Instance->IsJoinCodeAvailable();
	bWithCode = bWithCode && bCodes;
	Heading(bWithCode ? EPage::Code : EPage::Join, bWithCode ? TEXT("ENTER JOIN CODE") : TEXT("JOIN MATCH"));

	TSharedPtr<SEditableTextBox>& Input = bWithCode ? CodeBox : AddressBox;
	Actions->AddSlot().AutoHeight().Padding(0, 0, 0, 12)
	[SAssignNew(Input, SEditableTextBox).Style(&ShieldbreakMenuStyle::TextBox())
		.HintText(Label(bWithCode ? TEXT("Six-character code") : TEXT("Host address   /   192.168.1.10:7777")))
		.Text(!bWithCode && Instance ? Label(Instance->GetLastJoinAddress()) : FText::GetEmpty())
		.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 16)).Padding(FMargin(14))
		.ClearKeyboardFocusOnCommit(false)
		.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type Commit) {
			if (Commit == ETextCommit::OnEnter) { Connect(); }
		})];
	FocusFirst(Input.ToSharedRef());
	Action(Label(TEXT("CONNECT")), [this]() { Connect(); });
	if (!bWithCode && bCodes)
	{
		Action(Label(TEXT("ENTER JOIN CODE")), [this]() { Join(true); });
	}
	Action(Label(TEXT("BACK")), [this]() { Back(); });
	Actions->AddSlot().AutoHeight().Padding(0, 8)
	[SAssignNew(StatusText, STextBlock).AutoWrapText(true).ColorAndOpacity(Muted)
		.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 12))];
	Note(Label(bWithCode ? TEXT("The host can find the code in the match menu.")
		: TEXT("Direct connection. Internet hosts require a reachable UDP port (default 7777).")));
}

void SShieldbreakMainMenu::Connect()
{
	using namespace ShieldbreakMenuPrivate;
	if (Page == EPage::Code)
	{
		const FString Code = FShieldbreakOnlineSession::NormalizeCode(CodeBox->GetText().ToString());
		if (Code.IsEmpty())
		{
			StatusText->SetText(Label(TEXT("Check the six-character code and try again.")));
			return;
		}
		UShieldbreakGameInstance* Instance = Session();
		StatusText->SetText(Label(TEXT("Finding match...")));
		if (!Instance || !Instance->IsJoinCodeAvailable() || !Instance->JoinByCode(Code))
		{
			StatusText->SetText(Label(TEXT("Could not start a search. Try again shortly.")));
		}
		return;
	}
	if (Page != EPage::Join) { return; }
	const FString Address = GetJoinAddress().TrimStartAndEnd();
	if (!IsValidAddress(Address)) { ShowConnectionError(TEXT("Enter a host address and optional port.")); return; }
	bConnectionError = false;
	StatusText->SetText(Label(TEXT("Connecting...")));
	if (Controller.IsValid()) { Controller->JoinMatch(Address); }
}

void SShieldbreakMainMenu::ShowConnectionError(const FString& Message, const FString& Address)
{
	// Keep service errors on their originating page. A new controller after disconnect
	// still gets the usual direct-address retry prompt.
	if ((Page == EPage::Code || Page == EPage::Host) && StatusText.IsValid())
	{
		StatusText->SetText(FText::FromString(Message));
		return;
	}
	if (Page != EPage::Join || !StatusText.IsValid()) { Join(); }
	if (!Address.IsEmpty() && AddressBox.IsValid()) { AddressBox->SetText(FText::FromString(Address)); }
	bConnectionError = !Message.IsEmpty();
	if (StatusText.IsValid()) { StatusText->SetText(FText::FromString(Message)); }
}

bool SShieldbreakMainMenu::IsConnectionRetryVisible() const
{
	return Page == EPage::Join && bConnectionError && StatusText.IsValid() && !StatusText->GetText().IsEmpty()
		&& AddressBox.IsValid();
}

FString SShieldbreakMainMenu::GetJoinAddress() const
{
	return AddressBox.IsValid() ? AddressBox->GetText().ToString() : FString();
}

void SShieldbreakMainMenu::Back()
{
	switch (Page)
	{
	case EPage::Browse:
	case EPage::Host:
	case EPage::Practice: Play(); break;
	case EPage::Code: Join(); break;
	case EPage::Home:
		if (bInMatch && Controller.IsValid()) { Controller->CloseMainMenu(); }
		break;
	default: Home(); break;
	}
}

FReply SShieldbreakMainMenu::OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent)
{
	const FKey Key = KeyEvent.GetKey();
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_Special_Right || Key == EKeys::Gamepad_FaceButton_Right)
	{
		Back();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}
