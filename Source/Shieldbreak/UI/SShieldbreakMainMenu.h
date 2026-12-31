#pragma once

#include "CoreMinimal.h"
#include "Input/NavigationReply.h"
#include "Widgets/SCompoundWidget.h"

class AShieldbreakPlayerController;
class UShieldbreakGameInstance;
class SVerticalBox;
class SEditableTextBox;
class STextBlock;
class SBox;

/** Front end and in-match menu. The local listen host can also open the match browser. */
class SShieldbreakMainMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SShieldbreakMainMenu) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AShieldbreakPlayerController>, Controller)
		SLATE_ARGUMENT(bool, InMatch)
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs);
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnFocusReceived(const FGeometry& Geometry, const FFocusEvent& Event) override;
	virtual FNavigationReply OnNavigation(const FGeometry&, const FNavigationEvent&) override { return FNavigationReply::Stop(); }
	virtual FReply OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent) override;
	static bool IsValidAddress(const FString& Address);
	void ShowConnectionError(const FString& Message, const FString& Address = FString());
	/** Inspect the current retry prompt without relying on rendered text scraping. */
	bool IsConnectionRetryVisible() const;
	FString GetJoinAddress() const;

private:
	enum class EPage { Home, Play, Browse, Host, Practice, Change, Join, Code, Leave };
	void Home();
	void Play();
	void Multiplayer(EPage Intent);
	void Join(bool bWithCode = false);
	void Connect();
	void StartMatch(bool bWithCode = false);
	void Back();
	bool IsListenHost() const;
	UShieldbreakGameInstance* Session() const;
	void Heading(EPage NewPage, const FString& Label);
	void FocusFirst(const TSharedRef<SWidget>& Control);
	TSharedRef<STextBlock> Action(const FText& Label, TFunction<void()> Callback);
	void Note(const FText& Label);
	TWeakObjectPtr<AShieldbreakPlayerController> Controller;
	TWeakPtr<SWidget> FirstControl;
	TSharedPtr<SVerticalBox> Actions;
	TSharedPtr<SEditableTextBox> AddressBox;
	TSharedPtr<SEditableTextBox> CodeBox;
	TSharedPtr<STextBlock> StatusText;
	TSharedPtr<SBox> ContentWidth;
	int32 MapIndex = 0;
	int32 ModeIndex = 0;
	int32 BotFill = 0;
	int32 BotSkill = 1;
	EPage Page = EPage::Home;
	bool bInMatch = false;
	bool bConnectionError = false;
};
