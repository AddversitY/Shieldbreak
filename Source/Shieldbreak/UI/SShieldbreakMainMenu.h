#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Styling/SlateTypes.h"

class AShieldbreakPlayerController;
class SVerticalBox;
class SEditableTextBox;
class STextBlock;
class SBox;
class SWidget;
struct FDrillDefinition;

/** Asset-free front end. Match choices are shown only after selecting Play. */
class SShieldbreakMainMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SShieldbreakMainMenu) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AShieldbreakPlayerController>, Controller)
		SLATE_ARGUMENT(bool, InMatch)
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs);
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent) override;
	static bool IsValidAddress(const FString& Address);
	void ShowConnectionError(const FString& Message, const FString& Address = FString());
	/** Inspect the current retry prompt without relying on rendered text scraping. */
	bool IsConnectionRetryVisible() const;
	FString GetJoinAddress() const;

private:
	/** Self-test access to the pages (Test/ShieldbreakDrillTests.cpp). */
	friend struct FShieldbreakDrillMenuTest;
	void Home();
	void Play();
	/** 0: browse, 1: host, 2: practice. Selection is retained between screens. */
	void Multiplayer(int32 Intent);
	void Join();
	void Settings();
	void StartMatch(bool bListen);
	/** Guided practice drills, reached only from the practice browser (Multiplayer(2)). */
	void Drills();
	void ConfirmDrillReset();
	void StartDrill(FName DrillId);
	/** Practice browser: the way into the drills beside BACK, and the progress line under the maps. */
	void AddDrillEntry(SVerticalBox& MapColumn, SVerticalBox& GameTypeColumn);
	TSharedRef<SWidget> MakeDrillRow(const FDrillDefinition& Drill);
	TSharedRef<SWidget> MakeDrillButton(const FString& Label, const FLinearColor& Color, int32 FontSize, TFunction<void()> Callback);
	void Heading(const FString& Label);
	void Heading(const FString& Label, const FLinearColor& Color);
	TSharedRef<STextBlock> Action(const FText& Label, TFunction<void()> Callback);
	void Note(const FText& Label);
	TWeakObjectPtr<AShieldbreakPlayerController> Controller;
	TSharedPtr<SVerticalBox> Actions;
	TSharedPtr<SEditableTextBox> AddressBox;
	FButtonStyle ButtonStyle;
	FButtonStyle BrowserButtonStyle;
	/** The drill page's rows and buttons: neutral, with an amber hover. */
	FButtonStyle DrillRowStyle;
	FButtonStyle DrillButtonStyle;
	TSharedPtr<STextBlock> StatusText;
	TSharedPtr<SBox> ContentWidth;
	int32 MapIndex = 0;
	int32 ModeIndex = 0;
	/** Drill page selection; None = pick the drill to continue with. */
	FName SelectedDrill;
	/** 0 home, 1 play, 2 join, 4 leave match, 5 match browser, 6 guided drills, 7 reset drill progress. */
	int32 Page = 0;
	bool bInMatch = false;
	bool bConnectionError = false;
};
