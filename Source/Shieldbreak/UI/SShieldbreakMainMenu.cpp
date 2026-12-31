#include "UI/SShieldbreakMainMenu.h"

#include "Player/ShieldbreakPlayerController.h"
#include "Practice/ShieldbreakDrillCatalog.h"
#include "Practice/ShieldbreakDrillProgress.h"
#include "Game/ShieldbreakGameInstance.h"
#include "UI/SShieldbreakMenus.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "Misc/Paths.h"
#include "Widgets/Images/SImage.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace ShieldbreakMenuPrivate
{
	const FLinearColor Ink(0.025f, 0.035f, 0.05f);
	const FLinearColor Accent(0.2f, 0.85f, 0.92f);
	const FLinearColor Muted(0.5f, 0.59f, 0.65f);
	const TCHAR* Maps[] = { TEXT("Keel"), TEXT("Bastion"), TEXT("Sanctum"), TEXT("Creekbed"), TEXT("Spire") };
	const TCHAR* Modes[] = { TEXT("Slayer"), TEXT("CTF"), TEXT("KOTH"), TEXT("Oddball") };
	const TCHAR* ModeNames[] = { TEXT("Slayer"), TEXT("Capture the Flag"), TEXT("King of the Hill"), TEXT("Oddball") };
	FText Label(const FString& Value) { return FText::FromString(Value); }

	// Guided drill page: white and amber only.
	const FLinearColor DrillPageAmber(1.f, 0.72f, 0.25f);
	const FLinearColor DrillPageMuted(0.6f, 0.6f, 0.6f);

	/** A drill the player may start now: its rules exist and the one before it was passed or skipped. */
	bool CanStartDrill(FName DrillId)
	{
		return ShieldbreakDrillCatalog::IsLive(DrillId) && ShieldbreakDrillProgress::IsUnlocked(DrillId);
	}

	/** Filled and empty stars, e.g. two of three. */
	FString StarText(int32 Stars)
	{
		FString Result;
		for (int32 Index = 0; Index < 3; ++Index)
		{
			Result += Index < Stars ? TEXT("\u2605") : TEXT("\u2606");
		}
		return Result;
	}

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
	FSlateBrush Normal = *White;
	Normal.TintColor = FSlateColor(FLinearColor(0.045f, 0.065f, 0.085f));
	FSlateBrush Hover = *White;
	Hover.TintColor = FSlateColor(FLinearColor(0.07f, 0.19f, 0.23f));
	FSlateBrush Press = *White;
	Press.TintColor = FSlateColor(FLinearColor(0.08f, 0.28f, 0.32f));
	ButtonStyle.SetNormal(Normal).SetHovered(Hover).SetPressed(Press)
		.SetNormalPadding(FMargin(20.f, 13.f)).SetPressedPadding(FMargin(20.f, 13.f));
	// Browser rows use only explicit content padding, avoiding double style/content insets.
	BrowserButtonStyle = ButtonStyle;
	BrowserButtonStyle.SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));
	Normal.TintColor = FSlateColor(FLinearColor(0.06f, 0.06f, 0.06f));
	Hover.TintColor = FSlateColor(FLinearColor(0.2f, 0.145f, 0.05f));
	Press.TintColor = FSlateColor(FLinearColor(0.28f, 0.2f, 0.07f));
	DrillRowStyle = BrowserButtonStyle;
	DrillRowStyle.SetNormal(Normal).SetHovered(Hover).SetPressed(Press).SetDisabled(Normal);
	DrillButtonStyle = ButtonStyle;
	DrillButtonStyle.SetNormal(Normal).SetHovered(Hover).SetPressed(Press).SetDisabled(Normal);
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
					+ SVerticalBox::Slot().AutoHeight().Padding(96, 12, 96, 44)
					[SNew(STextBlock).Text(Label(TEXT("PRE-ALPHA                                     ESC  /  BACK")))
						.ColorAndOpacity(Muted).Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 10))]
				]
			]
		]
	];
	Home();
}

void SShieldbreakMainMenu::Heading(const FString& LabelText)
{
	Heading(LabelText, ShieldbreakMenuPrivate::Accent);
}

void SShieldbreakMainMenu::Heading(const FString& LabelText, const FLinearColor& Color)
{
	Actions->ClearChildren();
	StatusText.Reset(); AddressBox.Reset();
	bConnectionError = false;
	ContentWidth->SetWidthOverride(440);
	Actions->AddSlot().AutoHeight().Padding(0, 0, 0, 12)
	[SNew(STextBlock).Text(ShieldbreakMenuPrivate::Label(LabelText)).ColorAndOpacity(Color)
		.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 12))];
}

TSharedRef<STextBlock> SShieldbreakMainMenu::Action(const FText& LabelText, TFunction<void()> Callback)
{
	const TSharedRef<STextBlock> ButtonText = SNew(STextBlock).Text(LabelText).ColorAndOpacity(FLinearColor::White)
		.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 18));
	Actions->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
	[SNew(SButton).ButtonStyle(&ButtonStyle).HAlign(HAlign_Left)
		.OnClicked_Lambda([Callback]() { Callback(); return FReply::Handled(); })[ButtonText]];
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
	Page = 0;
	Heading(bInMatch ? TEXT("MATCH") : TEXT("MAIN MENU"));
	if (bInMatch)
	{
		Action(Label(TEXT("RESUME")), [this]() { if (Controller.IsValid()) { Controller->CloseMainMenu(); } });
		Action(Label(TEXT("LEAVE MATCH")), [this]() {
			Page = 4; Heading(TEXT("LEAVE MATCH?"));
			Note(Label(TEXT("Leaving a hosted match disconnects its players.")));
			Action(Label(TEXT("LEAVE")), [this]() { UGameplayStatics::OpenLevel(Controller.Get(), TEXT("/Engine/Maps/Entry"), true, TEXT("Menu=1")); });
			Action(Label(TEXT("BACK")), [this]() { Home(); });
		});
	}
	else
	{
		Action(Label(TEXT("PLAY")), [this]() { Play(); });
		Action(Label(TEXT("JOIN")), [this]() { Join(); });
	}
	Action(Label(TEXT("SETTINGS")), [this]() { Settings(); });
	Action(Label(TEXT("CONTROLS")), [this]() { SShieldbreakControlsMenu::Open(AsShared()); });
	Action(Label(TEXT("EXIT")), [this]() { UKismetSystemLibrary::QuitGame(Controller.Get(), Controller.Get(), EQuitPreference::Quit, false); });
}

void SShieldbreakMainMenu::Play()
{
	using namespace ShieldbreakMenuPrivate;
	Page = 1; Heading(TEXT("PLAY  /  4v4"));
	Action(Label(TEXT("MULTIPLAYER")), [this]() { Multiplayer(0); });
	Action(Label(TEXT("HOST MATCH")), [this]() { Multiplayer(1); });
	Action(Label(TEXT("PRACTICE")), [this]() { Multiplayer(2); });
	Action(Label(TEXT("BACK")), [this]() { Home(); });
}

void SShieldbreakMainMenu::Multiplayer(int32 Intent)
{
	using namespace ShieldbreakMenuPrivate;
	Page = 5;
	Heading(Intent == 1 ? TEXT("MULTIPLAYER  /  HOST MATCH") : Intent == 2 ? TEXT("MULTIPLAYER  /  PRACTICE") : TEXT("MULTIPLAYER"));
	ContentWidth->SetWidthOverride(1088);
	TSharedPtr<SVerticalBox> MapList;
	TSharedPtr<SVerticalBox> GameTypes;
	Actions->AddSlot().AutoHeight()
	[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 32, 0)[SAssignNew(MapList, SVerticalBox)]
		+ SHorizontalBox::Slot().FillWidth(1)[SAssignNew(GameTypes, SVerticalBox)]];
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Maps); ++Index)
	{
		MapList->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
		[SNew(SButton).ButtonStyle(&BrowserButtonStyle).ContentPadding(FMargin(16, 8)).HAlign(HAlign_Left)
			.OnClicked_Lambda([this, Index, Intent]() { MapIndex = Index; Multiplayer(Intent); return FReply::Handled(); })
			[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[SNew(STextBlock).Text(Label(Maps[Index])).ColorAndOpacity(Index == MapIndex ? Accent : FLinearColor::White)
					.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 18))]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 0)
				[SNew(STextBlock).Text(Label(TEXT("Slayer  /  CTF  /  KOTH  /  Oddball"))).ColorAndOpacity(Muted)
					.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 10))]]];
	}
	GameTypes->AddSlot().AutoHeight().Padding(0, 0, 0, 8)
	[SNew(STextBlock).Text(Label(FString(Maps[MapIndex]).ToUpper())).ColorAndOpacity(FLinearColor::White)
		.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 22))];
	GameTypes->AddSlot().AutoHeight().Padding(0, 0, 0, 12)
	[SNew(STextBlock).Text(Label(TEXT("GAME TYPE  /  4v4"))).ColorAndOpacity(Muted)
		.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 11))];
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Modes); ++Index)
	{
		GameTypes->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
		[SNew(SButton).ButtonStyle(&BrowserButtonStyle).ContentPadding(FMargin(16, 10)).HAlign(HAlign_Left)
			.OnClicked_Lambda([this, Index, Intent]() { ModeIndex = Index; Multiplayer(Intent); return FReply::Handled(); })
			[SNew(STextBlock).Text(Label(ModeNames[Index])).ColorAndOpacity(Index == ModeIndex ? Accent : FLinearColor::White)
				.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 16))]];
	}
	const FString ContinueLabel = Intent == 1 ? TEXT("HOST MATCH") : Intent == 2 ? TEXT("START PRACTICE") : TEXT("DONE");
	GameTypes->AddSlot().AutoHeight().Padding(0, 12, 0, 6)
	[SNew(SButton).ButtonStyle(&ButtonStyle).HAlign(HAlign_Left)
		.OnClicked_Lambda([this, Intent]() {
			if (Intent == 0) { Play(); } else { StartMatch(Intent == 1); }
			return FReply::Handled();
		})
		[SNew(STextBlock).Text(Label(ContinueLabel)).ColorAndOpacity(Accent)
			.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 18))]];
	if (Intent == 2)
	{
		AddDrillEntry(*MapList, *GameTypes);
		return;
	}
	GameTypes->AddSlot().AutoHeight()
	[SNew(SButton).ButtonStyle(&ButtonStyle).HAlign(HAlign_Left)
		.OnClicked_Lambda([this]() { Play(); return FReply::Handled(); })
		[SNew(STextBlock).Text(Label(TEXT("BACK"))).ColorAndOpacity(FLinearColor::White)
			.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 18))]];
}

void SShieldbreakMainMenu::StartMatch(bool bListen)
{
	using namespace ShieldbreakMenuPrivate;
	if (!Controller.IsValid()) { return; }
	const FString Options = FString::Printf(TEXT("Map=%s?Mode=%s?Teams=1?Bots=%d%s"), Maps[MapIndex], Modes[ModeIndex], bListen ? 0 : 7, bListen ? TEXT("?listen") : TEXT(""));
	UGameplayStatics::OpenLevel(Controller.Get(), TEXT("/Engine/Maps/Entry"), true, Options);
}

// ---- Guided practice drills ----

void SShieldbreakMainMenu::AddDrillEntry(SVerticalBox& MapColumn, SVerticalBox& GameTypeColumn)
{
	using namespace ShieldbreakMenuPrivate;
	// Beside BACK: a row of its own would push this column past the bottom of the 720-high page.
	GameTypeColumn.AddSlot().AutoHeight()
	[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 6, 0)
		[SNew(SButton).ButtonStyle(&DrillButtonStyle).HAlign(HAlign_Left)
			.OnClicked_Lambda([this]() { SelectedDrill = NAME_None; Drills(); return FReply::Handled(); })
			[SNew(STextBlock).Text(Label(TEXT("GUIDED DRILLS"))).ColorAndOpacity(FLinearColor::White)
				.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 18))]]
		+ SHorizontalBox::Slot().AutoWidth()
		[SNew(SButton).ButtonStyle(&ButtonStyle).HAlign(HAlign_Left)
			.OnClicked_Lambda([this]() { Play(); return FReply::Handled(); })
			[SNew(STextBlock).Text(Label(TEXT("BACK"))).ColorAndOpacity(FLinearColor::White)
				.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 18))]]];

	if (ShieldbreakDrillProgress::HasAnyProgress())
	{
		MapColumn.AddSlot().AutoHeight().Padding(0, 8, 0, 0)
		[SNew(STextBlock).Text(Label(FString::Printf(TEXT("GUIDED DRILLS  -  %d / %d PASSED  -  %d \u2605"), ShieldbreakDrillProgress::GetPassedCount(),
				ShieldbreakDrillCatalog::All().Num(), ShieldbreakDrillProgress::GetTotalStars())))
			.ColorAndOpacity(DrillPageMuted).Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 12))];
	}
}

TSharedRef<SWidget> SShieldbreakMainMenu::MakeDrillRow(const FDrillDefinition& Drill)
{
	using namespace ShieldbreakMenuPrivate;
	const FDrillRecord Record = ShieldbreakDrillProgress::Get(Drill.Id);
	FString Status = TEXT("READY");
	if (!ShieldbreakDrillProgress::IsUnlocked(Drill.Id))
	{
		const FDrillDefinition* Previous = ShieldbreakDrillCatalog::Find(Drill.Prerequisite);
		Status = FString::Printf(TEXT("PASS %s TO UNLOCK"), Previous ? *Previous->Name.ToString().ToUpper() : TEXT("THE LAST DRILL"));
	}
	else if (Record.Passes > 0)
	{
		Status = FString::Printf(TEXT("BEST %d"), Record.BestScore);
	}
	else if (Record.bSkipped)
	{
		Status = TEXT("SKIPPED");
	}
	const bool bEnabled = CanStartDrill(Drill.Id);
	const FName DrillId = Drill.Id;
	return SNew(SBox).HeightOverride(37)
	[SNew(SButton).ButtonStyle(&DrillRowStyle).ContentPadding(FMargin(12, 0)).HAlign(HAlign_Fill).VAlign(VAlign_Center).IsEnabled(bEnabled)
		.OnClicked_Lambda([this, DrillId]() { SelectedDrill = DrillId; Drills(); return FReply::Handled(); })
		[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[SNew(STextBlock).Text(Drill.Name)
					.ColorAndOpacity(!bEnabled ? DrillPageMuted : DrillId == SelectedDrill ? DrillPageAmber : FLinearColor::White)
					.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 12))]
				+ SVerticalBox::Slot().AutoHeight()
				[SNew(STextBlock).Text(Label(Status)).ColorAndOpacity(DrillPageMuted)
					.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 10))]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[SNew(STextBlock).Text(Label(Record.Passes > 0 ? StarText(Record.Stars) : FString(TEXT("-"))))
				.ColorAndOpacity(Record.Passes > 0 ? DrillPageAmber : DrillPageMuted)
				.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 12))]]];
}

TSharedRef<SWidget> SShieldbreakMainMenu::MakeDrillButton(const FString& LabelText, const FLinearColor& Color, int32 FontSize, TFunction<void()> Callback)
{
	return SNew(SButton).ButtonStyle(FontSize < 14 ? &DrillRowStyle : &DrillButtonStyle).HAlign(HAlign_Left)
		.ContentPadding(FontSize < 14 ? FMargin(12, 5) : FMargin(4, 2))
		.OnClicked_Lambda([Callback]() { Callback(); return FReply::Handled(); })
		[SNew(STextBlock).Text(ShieldbreakMenuPrivate::Label(LabelText)).ColorAndOpacity(Color)
			.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), FontSize))];
}

void SShieldbreakMainMenu::Drills()
{
	using namespace ShieldbreakMenuPrivate;
	Page = 6;
	Heading(TEXT("PRACTICE  /  GUIDED DRILLS  -  KEEL"), DrillPageAmber);
	ContentWidth->SetWidthOverride(1088);
	if (!CanStartDrill(SelectedDrill))
	{
		SelectedDrill = ShieldbreakDrillProgress::GetContinueDrill();
	}

	const TArray<FDrillDefinition>& All = ShieldbreakDrillCatalog::All();
	TSharedPtr<SVerticalBox> Lists[2];
	TSharedPtr<SVerticalBox> Detail;
	Actions->AddSlot().AutoHeight()
	[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 14, 0)[SNew(SBox).WidthOverride(340)[SAssignNew(Lists[0], SVerticalBox)]]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 26, 0)[SNew(SBox).WidthOverride(340)[SAssignNew(Lists[1], SVerticalBox)]]
		+ SHorizontalBox::Slot().FillWidth(1)[SAssignNew(Detail, SVerticalBox)]];
	const int32 PerColumn = FMath::DivideAndRoundUp(All.Num(), 2);
	for (int32 Index = 0; Index < All.Num(); ++Index)
	{
		Lists[Index < PerColumn ? 0 : 1]->AddSlot().AutoHeight().Padding(0, 0, 0, 3)[MakeDrillRow(All[Index])];
	}

	const FDrillDefinition* Drill = ShieldbreakDrillCatalog::Find(SelectedDrill);
	if (Drill)
	{
		auto AddLine = [&Detail](const FString& Value, const FLinearColor& Color, int32 FontSize, const TCHAR* Face, float Below)
		{
			Detail->AddSlot().AutoHeight().Padding(0, 0, 0, Below)
			[SNew(STextBlock).Text(Label(Value)).AutoWrapText(true).ColorAndOpacity(Color).Font(FCoreStyle::GetDefaultFontStyle(FName(Face), FontSize))];
		};
		const FDrillRecord Record = ShieldbreakDrillProgress::Get(Drill->Id);
		AddLine(Drill->Name.ToString().ToUpper(), FLinearColor::White, 20, TEXT("Bold"), 6.f);
		AddLine(Drill->Goal.ToString(), FLinearColor::White, 12, TEXT("Regular"), 8.f);
		AddLine(TEXT("TEACHES: ") + Drill->Teaches.ToString(), DrillPageMuted, 11, TEXT("Regular"), 8.f);
		AddLine(Record.Passes > 0
				? FString::Printf(TEXT("BEST %d  -  %.1f s  -  %s"), Record.BestScore, Record.BestTime, *StarText(Record.Stars))
				: Record.Attempts > 0 ? FString::Printf(TEXT("BEST %d  -  NOT PASSED YET"), Record.BestScore) : FString(TEXT("NOT PLAYED YET")),
			Record.Passes > 0 ? DrillPageAmber : DrillPageMuted, 12, TEXT("Regular"), 2.f);
		AddLine(FString::Printf(TEXT("PAR %.0f s"), Drill->Par), DrillPageMuted, 12, TEXT("Regular"), 10.f);
		AddLine(TEXT("Drills run on Keel. Free Practice (START PRACTICE) still offers every map."), DrillPageMuted, 10, TEXT("Regular"), 12.f);
		const FName DrillId = Drill->Id;
		Detail->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
		[MakeDrillButton(TEXT("START DRILL"), DrillPageAmber, 18, [this, DrillId]() { StartDrill(DrillId); })];
	}
	Detail->AddSlot().AutoHeight().Padding(0, 0, 0, 10)
	[MakeDrillButton(TEXT("BACK"), FLinearColor::White, 18, [this]() { Multiplayer(2); })];
	if (ShieldbreakDrillProgress::HasAnyProgress())
	{
		Detail->AddSlot().AutoHeight().HAlign(HAlign_Left)
		[MakeDrillButton(TEXT("RESET PROGRESS"), DrillPageMuted, 10, [this]() { ConfirmDrillReset(); })];
	}
}

void SShieldbreakMainMenu::ConfirmDrillReset()
{
	using namespace ShieldbreakMenuPrivate;
	Page = 7;
	Heading(TEXT("RESET DRILL PROGRESS?"), DrillPageAmber);
	Actions->AddSlot().AutoHeight().Padding(0, 8)
	[SNew(STextBlock).Text(Label(TEXT("Clears every drill's best score, time and stars on this PC, and locks the drills again.")))
		.AutoWrapText(true).ColorAndOpacity(DrillPageMuted).Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 12))];
	Actions->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
	[MakeDrillButton(TEXT("RESET"), FLinearColor::White, 18, [this]() {
		ShieldbreakDrillProgress::Reset();
		SelectedDrill = NAME_None;
		Drills();
	})];
	Actions->AddSlot().AutoHeight()
	[MakeDrillButton(TEXT("BACK"), FLinearColor::White, 18, [this]() { Drills(); })];
}

void SShieldbreakMainMenu::StartDrill(FName DrillId)
{
	if (!Controller.IsValid() || !ShieldbreakMenuPrivate::CanStartDrill(DrillId)) { return; }
	UGameplayStatics::OpenLevel(Controller.Get(), TEXT("/Engine/Maps/Entry"), true, ShieldbreakDrillCatalog::BuildTravelOptions(DrillId));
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

void SShieldbreakMainMenu::Join()
{
	using namespace ShieldbreakMenuPrivate;
	Page = 2; Heading(TEXT("JOIN MATCH"));
	const UShieldbreakGameInstance* Session = Controller.IsValid()
		? Controller->GetGameInstance<UShieldbreakGameInstance>() : nullptr;
	Actions->AddSlot().AutoHeight().Padding(0, 0, 0, 12)
	[SAssignNew(AddressBox, SEditableTextBox).HintText(Label(TEXT("Host address   /   192.168.1.10:7777")))
		.Text(Session ? FText::FromString(Session->GetLastJoinAddress()) : FText::GetEmpty())
		.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 16)).Padding(FMargin(14))];
	Action(Label(TEXT("CONNECT")), [this]() {
		const FString Address = AddressBox->GetText().ToString().TrimStartAndEnd();
		if (!IsValidAddress(Address)) { ShowConnectionError(TEXT("Enter a host address and optional port.")); return; }
		bConnectionError = false;
		if (StatusText.IsValid()) { StatusText->SetText(Label(TEXT("Connecting..."))); }
		if (Controller.IsValid()) { Controller->JoinMatch(Address); }
	});
	Action(Label(TEXT("BACK")), [this]() { Home(); });
	Actions->AddSlot().AutoHeight().Padding(0, 8)
	[SAssignNew(StatusText, STextBlock).AutoWrapText(true).ColorAndOpacity(Muted)
		.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 12))];
	Note(Label(TEXT("Direct connection. Internet hosts require a reachable UDP port (default 7777).")));
}

void SShieldbreakMainMenu::ShowConnectionError(const FString& Message, const FString& Address)
{
	// The old controller/menu may have been replaced by engine disconnect travel.
	// Always create a usable retry screen, even when this menu started on Home.
	if (Page != 2 || !StatusText.IsValid()) { Join(); }
	if (!Address.IsEmpty() && AddressBox.IsValid()) { AddressBox->SetText(FText::FromString(Address)); }
	bConnectionError = !Message.IsEmpty();
	if (StatusText.IsValid()) { StatusText->SetText(FText::FromString(Message)); }
}

bool SShieldbreakMainMenu::IsConnectionRetryVisible() const
{
	return Page == 2 && bConnectionError && StatusText.IsValid() && !StatusText->GetText().IsEmpty()
		&& AddressBox.IsValid();
}

FString SShieldbreakMainMenu::GetJoinAddress() const
{
	return AddressBox.IsValid() ? AddressBox->GetText().ToString() : FString();
}

void SShieldbreakMainMenu::Settings()
{
	SShieldbreakSettingsMenu::Open(AsShared());
}

FReply SShieldbreakMainMenu::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent)
{
	const FKey Key = KeyEvent.GetKey();
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_Special_Right || Key == EKeys::Gamepad_FaceButton_Right)
	{
		if (Page == 5) { Play(); }
		else if (Page == 6) { Multiplayer(2); }
		else if (Page == 7) { Drills(); }
		else if (Page != 0) { Home(); }
		else if (bInMatch && Controller.IsValid()) { Controller->CloseMainMenu(); }
		return FReply::Handled();
	}
	return SCompoundWidget::OnKeyDown(Geometry, KeyEvent);
}
