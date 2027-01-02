// Canvas-only HUD: shield bar with the vent sweep, health pips, mastery prompts, crosshair and
// hit markers, damage direction, weapon/ammo, momentum readout, kill feed, scores and overlays.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "BatchedElements.h"
#include "Engine/Canvas.h"
#include <initializer_list>
#include "ShieldbreakHUD.generated.h"

class AShieldbreakCharacter;
class AShieldbreakGameState;
class AShieldbreakPlayerController;
class UFont;
class UShieldHealthComponent;

UCLASS()
class SHIELDBREAK_API AShieldbreakHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

	/** Motion tracker radius in world units (25 m). */
	UPROPERTY(EditAnywhere, Category = "Motion Tracker")
	float MotionTrackerRange = 2500.f;

	/** Enemies moving slower than this (crouch-walking or standing still) stay off the tracker. */
	UPROPERTY(EditAnywhere, Category = "Motion Tracker")
	float MotionTrackerSpeedThreshold = 300.f;

	// The words on the F1 card and the new-player tips, with one device's current bindings. Static so the
	// self-test can read them.
	static constexpr int32 TipCount = 6;
	static TArray<FString> MakeHelpLines(bool bGamepad);
	/** Empty outside 0..TipCount-1. */
	static FString MakeTip(int32 Index, bool bGamepad);

private:
	// Sections.
	void DrawShieldAndHealth(AShieldbreakCharacter* Character);
	void DrawCrosshair(AShieldbreakCharacter* Character, AShieldbreakPlayerController* PC);
	void DrawDamageDirection(AShieldbreakCharacter* Character, AShieldbreakPlayerController* PC);
	void DrawWeaponInfo(AShieldbreakCharacter* Character);
	void DrawMomentum(AShieldbreakCharacter* Character);
	void DrawMotionTracker(AShieldbreakCharacter* Character);
	void DrawTeammateNames(AShieldbreakCharacter* Character);
	void DrawEquipmentStatus(AShieldbreakCharacter* Character);
	void DrawObjectives(AShieldbreakCharacter* Character);
	void DrawObjectiveMarker(const FVector& WorldLocation, const FString& Label, const FLinearColor& Color);
	void DrawKillFeed(AShieldbreakGameState* GameState);
	void DrawTopScores(AShieldbreakGameState* GameState);
	void DrawScoreboard(AShieldbreakGameState* GameState);
	void DrawMatchOver(AShieldbreakGameState* GameState);
	void DrawRespawn(AShieldbreakPlayerController* PC, AShieldbreakGameState* GameState);
	void DrawHelp();
	/** Medal popups (ShieldbreakMedals.h) stacked above the weapon area, newest at the bottom. */
	void DrawMedals(const class AShieldbreakPlayerController* PC);
	/** A few new-player tips, one every few seconds, in the first match of each launch (ShieldbreakSettings). */
	void DrawTips(const class AShieldbreakCharacter* Character);

	// Shield Crown HUD (ShieldbreakHUDCrown.cpp; sb.HUDClassic 1 = the old flat bars).
	static bool UseClassicHUD();
	static FLinearColor FeedTint(const FLinearColor& PlayerColor);
	void DrawShieldCrown(const UShieldHealthComponent* Shield, float Now);
	void DrawWeaponPanel(AShieldbreakCharacter* Character);
	void DrawTrackerDisc(AShieldbreakCharacter* Character);
	void DrawScorePlates(AShieldbreakGameState* GameState);
	void DrawKillFeedPlates(AShieldbreakGameState* GameState);

	// Filled-triangle primitives, batched into one draw per texture/blend run (flushed before any Box/Line/Text).
	void AddTri(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FLinearColor& Color, bool bGlow = false);
	void FlushTris();
	void Poly(std::initializer_list<FVector2D> Points, const FLinearColor& Color);
	void PolyN(const FVector2D* Points, int32 Num, const FLinearColor& Color);
	void Seg(float X0, float Y0, float X1, float Y1, const FLinearColor& Color, float Thickness);
	void Seg(const FVector2D& A, const FVector2D& B, const FLinearColor& Color, float Thickness);
	void Outline(const FVector2D* Points, int32 Num, const FLinearColor& Color, float Thickness);
	/** Additive soft glow over a rectangle (Color.A scales the strength). */
	void Glow(float X, float Y, float W, float H, const FLinearColor& Color);
	class UTexture2D* GetGlowTexture();

	// Primitives (all coordinates in pixels).
	/** Scope overlay while zoomed (EShieldbreakScope): lens mask, housing, reticle and readouts. True when one was
	 *  drawn, so the hip reticle steps aside. */
	bool DrawScope(class AShieldbreakCharacter* Character, bool bOnEnemy);
	void DrawMarksmanScope(class AShieldbreakCharacter* Character, float CX, float CY, float R, float Alpha, bool bOnEnemy, float RangeMeters);
	void DrawLongRangeScope(class AShieldbreakCharacter* Character, float CX, float CY, float R, float Alpha, bool bOnEnemy, float RangeMeters);
	/** A soft-edged round lens mask: clear inside, Color outside, with a vignette toward the rim. */
	void DrawLensMask(float CX, float CY, float R, const FLinearColor& Color);
	class UTexture2D* GetLensMaskTexture();

	// Scope optics v2 (ShieldbreakHUDScopes.cpp; sb.ScopeClassic 1 = the flat 2026-11 overlays above).
	static bool UseClassicScopes();
	/** Updates the optic's drift, boot, lock and iris state for this frame (once per frame, before drawing). */
	void UpdateScopeState(class AShieldbreakCharacter* Character, bool bOnEnemy, float Blend);
	void DrawMarksmanOptic(class AShieldbreakCharacter* Character, float CX, float CY, float R, float Alpha, bool bOnEnemy, float RangeMeters);
	void DrawLongRangeOptic(class AShieldbreakCharacter* Character, float CX, float CY, float R, float Alpha, bool bOnEnemy, float RangeMeters);
	/** Housing around a lens centred at (LX, LY): solid outside, soft mask inside, the trailing-side eyebox shadow. */
	void DrawOpticHousing(float LX, float LY, float R, const FLinearColor& Housing, float Alpha);
	/** Bezel ring, glass fringe, coating and the two sliding glints. */
	void DrawOpticGlass(float LX, float LY, float R, const FLinearColor& Coat, float Alpha);
	/** Filled ring between radii R0 and R1 from angle A0 to A1 (degrees, 0 = right, clockwise). */
	void Annulus(float CX, float CY, float R0, float R1, float A0, float A1, const FLinearColor& Color, int32 Segments = 48);
	/** Additive soft glow on an arbitrary quad (corners in order). */
	void GlowQuad(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D, const FLinearColor& Color);
	void Text(const FString& Str, float X, float Y, const FLinearColor& Color, UFont* Font, float TextScale = 1.f, bool bCenter = false, bool bRight = false, float MaxWidth = 0.f);
	void Box(float X, float Y, float W, float H, const FLinearColor& Color);
	void Line(float X0, float Y0, float X1, float Y1, const FLinearColor& Color, float Thickness = 1.f);
	void Circle(float CX, float CY, float Radius, const FLinearColor& Color, float Thickness = 1.f, int32 Segments = 32);
	void Arc(float CX, float CY, float Radius, float CenterAngleDeg, float SpanDeg, const FLinearColor& Color, float Thickness);

	float LocalTime() const;
	float ServerTime() const;
	void BindShieldEvents(UShieldHealthComponent* Shield);

	UFUNCTION() void HandleVentResult(bool bSuccess);

	TWeakObjectPtr<UShieldHealthComponent> BoundShield;
	float VentResultTime = -100.f;
	bool bVentSucceeded = false;

	/** Resolve once per frame for all prompts, including while waiting to respawn. */
	bool bGamepadLabels = false;
	/** Pixel scale relative to 1080p. */
	float S = 1.f;
	UPROPERTY(Transient)
	TObjectPtr<class UTexture2D> LensMask;
	/** Distance under the crosshair from this frame's reticle trace (cm, 0 = nothing hit). */
	float AimDistance = 0.f;
	TArray<FCanvasUVTri> PendingTris;
	const class FTexture* PendingTexture = nullptr;
	ESimpleElementBlendMode PendingBlend = SE_BLEND_Translucent;
	UPROPERTY(Transient)
	TObjectPtr<class UTexture2D> GlowTexture;
	/** Shield Crown damage afterimage (fraction), when it may start to bleed, and last frame's values. */
	float CrownGhost = 1.f;
	float CrownGhostHoldUntil = -1.f;
	float CrownLastFraction = 1.f;
	float CrownLastTime = 0.f;
	/** Scope optic state: lens drift in pixels (spring), last view rotation, when the optic came up, the zoom level
	 *  last frame and when it changed (sniper iris), and how far the enemy lock brackets have closed. */
	FVector2D ScopeDrift = FVector2D::ZeroVector;
	FVector2D ScopeDriftVelocity = FVector2D::ZeroVector;
	FRotator ScopeLastViewRotation = FRotator::ZeroRotator;
	float ScopeLastTime = -1.f;
	float ScopeOpenTime = -100.f;
	int32 ScopeLastZoomLevel = 0;
	float ScopeZoomChangeTime = -100.f;
	float ScopeLock = 0.f;
	/** World time the tips started, or a negative value before the first spawn. */
	float TipsStartTime = -1.f;
};
