// Per-player name, view and aim settings. Stored in
// GameUserSettings.ini [Shieldbreak.Settings]; graphics quality is the engine's own scalability level. Edited from the main menu and the Esc menu.

#pragma once

#include "CoreMinimal.h"

namespace ShieldbreakSettings
{
	constexpr float MinSensitivity = 0.2f;
	constexpr float MaxSensitivity = 3.f;
	constexpr float MinFieldOfView = 70.f;
	constexpr float MaxFieldOfView = 110.f;
	constexpr float DefaultFieldOfView = 78.f;

	/** Same 16-character rule at the menu, ini and server RPC boundaries. Does not read or write settings. */
	SHIELDBREAK_API FString SanitizePlayerName(const FString& Name);
	/** Empty until chosen. Up to 16 ASCII letters, digits, spaces, hyphens or underscores. */
	SHIELDBREAK_API FString GetPlayerName();
	SHIELDBREAK_API void SetPlayerName(const FString& Name);
	/** Random token that lets a host give this player their slot back after a dropout (docs/REJOIN.md). Made and
	 *  saved on first use. -SBRejoinToken=<8-64 letters/digits> overrides it without saving. */
	SHIELDBREAK_API FString GetRejoinToken();

	/** Multiplier on look input; 1 is the tuned default. */
	SHIELDBREAK_API float GetSensitivity();
	SHIELDBREAK_API void SetSensitivity(float Value);
	/** Horizontal field of view (hip fire; scopes keep their own zoom). */
	SHIELDBREAK_API float GetFieldOfView();
	SHIELDBREAK_API void SetFieldOfView(float Value);
	SHIELDBREAK_API bool GetInvertLook();
	SHIELDBREAK_API void SetInvertLook(bool bInvert);
	/** Halo-style aim assist (on by default): slowdown over enemies, stick tracking and bullet magnetism. */
	SHIELDBREAK_API bool GetAimAssist();
	SHIELDBREAK_API void SetAimAssist(bool bEnabled);
	/** New-player tips at the start of the first match of each launch (on by default). */
	SHIELDBREAK_API bool GetShowTips();
	SHIELDBREAK_API void SetShowTips(bool bShow);
	/** Music volume, 0 to 1 (default 0.6). */
	SHIELDBREAK_API float GetMusicVolume();
	SHIELDBREAK_API void SetMusicVolume(float Volume);

	/** Overall engine scalability, 0 (Low) to 3 (Epic); -1 when individual groups were set by hand. Stored by
	 *  UGameUserSettings (GameUserSettings.ini [ScalabilityGroups]), applied at once. */
	SHIELDBREAK_API int32 GetGraphicsQuality();
	SHIELDBREAK_API void SetGraphicsQuality(int32 Level);
	SHIELDBREAK_API FText GetGraphicsQualityName(int32 Level);
	/** First run on a machine (standalone only): Unreal's hardware benchmark picks the levels, then they are evened
	 *  out to one overall level (the benchmark can mix them, which reads as "Custom") at 100% resolution. Called by the
	 *  main menu and by match player controllers; does nothing once a benchmark result is saved. */
	SHIELDBREAK_API void AutoDetectGraphics();

	/** 3D render resolution in percent of the window (UI stays sharp). The laptop is GPU bound: 50% nearly doubles FPS. */
	constexpr float MinResolutionScale = 50.f;
	constexpr float MaxResolutionScale = 100.f;
	SHIELDBREAK_API float GetResolutionScale();
	SHIELDBREAK_API void SetResolutionScale(float Percent);

	/** 0 fullscreen, 1 borderless window, 2 window. Ignored in the editor. */
	SHIELDBREAK_API int32 GetWindowMode();
	SHIELDBREAK_API void SetWindowMode(int32 Mode);
	SHIELDBREAK_API FText GetWindowModeName(int32 Mode);
	SHIELDBREAK_API bool GetVSync();
	SHIELDBREAK_API void SetVSync(bool bEnabled);
	/** Frame rate cap in FPS, 0 for none. */
	SHIELDBREAK_API float GetFrameRateLimit();
	SHIELDBREAK_API void SetFrameRateLimit(float Fps);

	/** Overall volume, 0 to 1 (default 1). Stored with the other settings, applied to the audio device. */
	SHIELDBREAK_API float GetMasterVolume();
	SHIELDBREAK_API void SetMasterVolume(float Volume);
	/** Pushes the saved master volume to the audio device; the menu and match controllers call it on BeginPlay. */
	SHIELDBREAK_API void ApplyAudio();
}
