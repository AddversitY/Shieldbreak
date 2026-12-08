// Scope optics v2 (2026-12-08, Vincent: "when we zoom in, I want the first person view of the optic to be changed to
// something really cool rather than the dullness that it currently is"). Two original instruments in the Shield Crown
// family (ivory and graphite plates, amber light, no red or blue):
//  - Marksman (Battle Rifle): an amber holographic reticle in an angular housing, a keystone plate under the lens with
//    the magnification and a row of slanted round cells.
//  - LongRange (Sniper): an etched black cross with an amber-lit centre, heavy side shrouds, a heading tape, a mil
//    ladder and an iris shutter that snaps between the two zoom levels.
// Shared: the lens drifts a little against your turning and bobs with your stride (the aim point never moves: only
// the housing does, with a dark eyebox crescent on the trailing side), glass glints and colour fringing on the rim, a
// boot-up when the optic comes up (reticle draws out, rings rotate in, a scan line sweeps, readouts flicker on) and
// red-orange brackets that close in while an enemy is under the reticle. Everything is batched Canvas triangles plus
// the procedural glow texture, like the crown. The camera adds a lens grade while scoped (sb.ScopeGrade).
// sb.ScopeClassic 1 brings back the flat 2026-11 overlays for an A/B; sb.ScopeDrift scales the lens drift.

#include "UI/ShieldbreakHUD.h"

#include "Camera/CameraComponent.h"
#include "CanvasItem.h"
#include "CanvasTypes.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "TextureResource.h"
#include "Player/ShieldbreakCharacter.h"
#include "Player/ShieldbreakSettings.h"
#include "Weapons/ShieldbreakWeapon.h"

namespace
{
	TAutoConsoleVariable<int32> CVarScopeClassic(TEXT("sb.ScopeClassic"), 0,
		TEXT("1: the flat 2026-11 scope overlays (A/B); 0: the 2026-12 optics (housing, glass, boot-up, lock brackets)."));
	TAutoConsoleVariable<float> CVarScopeDrift(TEXT("sb.ScopeDrift"), 1.f,
		TEXT("Scale of the scope housing's drift against turning and stride (0 = locked to the screen centre). The aim point never moves."));

	namespace Optic
	{
		const FLinearColor Ivory(0.93f, 0.95f, 0.96f, 1.f);
		const FLinearColor Amber(1.f, 0.66f, 0.2f, 1.f);
		const FLinearColor AmberHot(1.f, 0.78f, 0.38f, 1.f);
		const FLinearColor Hostile(1.f, 0.22f, 0.1f, 1.f);
		const FLinearColor Plate(0.018f, 0.02f, 0.024f, 1.f);
		const FLinearColor Graphite(0.075f, 0.08f, 0.088f, 1.f);
		const FLinearColor GraphiteHi(0.2f, 0.21f, 0.23f, 1.f);
		const FLinearColor Etch(0.02f, 0.02f, 0.022f, 1.f);

		FLinearColor A(const FLinearColor& C, float Alpha) { return FLinearColor(C.R, C.G, C.B, FMath::Clamp(Alpha, 0.f, 1.f)); }
		float Ease(float T) { T = FMath::Clamp(T, 0.f, 1.f); return 1.f - FMath::Pow(1.f - T, 3.f); }
		FVector2D Polar(float CX, float CY, float R, float Deg)
		{
			const float Rad = FMath::DegreesToRadians(Deg);
			return FVector2D(CX + R * FMath::Cos(Rad), CY + R * FMath::Sin(Rad));
		}
		/** How much light a bezel facet at this angle gets from a key light at the upper left (0..1). */
		float KeyLight(float Deg) { return 0.5f + 0.5f * FMath::Cos(FMath::DegreesToRadians(Deg - 225.f)); }
		float Magnification(const AShieldbreakCharacter* Character)
		{
			const UCameraComponent* Camera = Character->GetFirstPersonCamera();
			const float FOV = Camera ? Camera->FieldOfView : 78.f;
			return FMath::Tan(FMath::DegreesToRadians(ShieldbreakSettings::GetFieldOfView() * 0.5f)) / FMath::Tan(FMath::DegreesToRadians(FOV * 0.5f));
		}
		/** Readouts flicker on during the boot-up, then stay lit. */
		float Flicker(float Boot, float Start)
		{
			if (Boot >= Start + 0.3f) { return 1.f; }
			if (Boot < Start) { return 0.f; }
			return FMath::Frac(Boot * 23.f) > 0.35f ? 1.f : 0.25f;
		}
	}
}

bool AShieldbreakHUD::UseClassicScopes()
{
	return CVarScopeClassic.GetValueOnGameThread() != 0;
}

// ---- Primitives ----

void AShieldbreakHUD::Annulus(float CX, float CY, float R0, float R1, float A0, float A1, const FLinearColor& Color, int32 Segments)
{
	if (Color.A <= 0.003f || R1 <= R0 || Segments < 1)
	{
		return;
	}
	const float Step = (A1 - A0) / Segments;
	for (int32 I = 0; I < Segments; ++I)
	{
		const float B0 = A0 + Step * I;
		const float B1 = B0 + Step;
		const FVector2D P0 = Optic::Polar(CX, CY, R0, B0);
		const FVector2D P1 = Optic::Polar(CX, CY, R1, B0);
		const FVector2D P2 = Optic::Polar(CX, CY, R1, B1);
		const FVector2D P3 = Optic::Polar(CX, CY, R0, B1);
		AddTri(P0, P1, P2, Color);
		AddTri(P0, P2, P3, Color);
	}
}

void AShieldbreakHUD::GlowQuad(const FVector2D& QA, const FVector2D& QB, const FVector2D& QC, const FVector2D& QD, const FLinearColor& Color)
{
	if (Color.A <= 0.003f)
	{
		return;
	}
	UTexture2D* Tex = GetGlowTexture();
	if (!Tex || !Tex->GetResource())
	{
		return;
	}
	const FLinearColor C(Color.R * Color.A, Color.G * Color.A, Color.B * Color.A, 1.f);
	FCanvasUVTri T0;
	FCanvasUVTri T1;
	T0.V0_Pos = QA; T0.V1_Pos = QB; T0.V2_Pos = QC;
	T0.V0_UV = FVector2D(0, 0); T0.V1_UV = FVector2D(1, 0); T0.V2_UV = FVector2D(1, 1);
	T1.V0_Pos = QA; T1.V1_Pos = QC; T1.V2_Pos = QD;
	T1.V0_UV = FVector2D(0, 0); T1.V1_UV = FVector2D(1, 1); T1.V2_UV = FVector2D(0, 1);
	T0.V0_Color = T0.V1_Color = T0.V2_Color = C;
	T1.V0_Color = T1.V1_Color = T1.V2_Color = C;
	const FTexture* Resource = Tex->GetResource();
	if (PendingTris.Num() > 0 && (Resource != PendingTexture || PendingBlend != SE_BLEND_Additive))
	{
		FlushTris();
	}
	PendingTexture = Resource;
	PendingBlend = SE_BLEND_Additive;
	PendingTris.Add(T0);
	PendingTris.Add(T1);
}

// ---- State ----

void AShieldbreakHUD::UpdateScopeState(AShieldbreakCharacter* Character, bool bOnEnemy, float Blend)
{
	const float Now = LocalTime();
	FVector ViewLocation;
	FRotator ViewRotation;
	PlayerOwner->GetPlayerViewPoint(ViewLocation, ViewRotation);
	const int32 Level = Character->GetZoomLevel();

	// A fresh scope-in (nothing drawn for a moment): start the boot-up and centre the lens.
	if (ScopeLastTime < 0.f || Now - ScopeLastTime > 0.25f || Now < ScopeLastTime)
	{
		ScopeOpenTime = Now;
		ScopeDrift = FVector2D::ZeroVector;
		ScopeDriftVelocity = FVector2D::ZeroVector;
		ScopeLastViewRotation = ViewRotation;
		ScopeLastZoomLevel = Level;
		ScopeZoomChangeTime = -100.f;
		ScopeLock = 0.f;
		ScopeLastTime = Now;
		return;
	}
	const float Dt = FMath::Clamp(Now - ScopeLastTime, 0.f, 0.05f);
	ScopeLastTime = Now;
	if (Level != ScopeLastZoomLevel && Level > 0 && ScopeLastZoomLevel > 0)
	{
		ScopeZoomChangeTime = Now;
	}
	ScopeLastZoomLevel = Level;
	ScopeLock = FMath::FInterpTo(ScopeLock, bOnEnemy ? 1.f : 0.f, Dt, bOnEnemy ? 16.f : 9.f);
	if (Dt <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	// The housing lags the turn (it is a heavy instrument in front of the eye) and bobs with the stride. Pixels.
	const float Strength = FMath::Clamp(CVarScopeDrift.GetValueOnGameThread(), 0.f, 3.f);
	const float YawRate = FRotator::NormalizeAxis(ViewRotation.Yaw - ScopeLastViewRotation.Yaw) / Dt;
	const float PitchRate = FRotator::NormalizeAxis(ViewRotation.Pitch - ScopeLastViewRotation.Pitch) / Dt;
	ScopeLastViewRotation = ViewRotation;
	const FVector Velocity = Character->GetVelocity();
	const float Stride = FMath::Clamp(static_cast<float>(Velocity.Size2D()) / 600.f, 0.f, 1.5f);
	FVector2D Target(-YawRate * 0.11f, PitchRate * 0.11f);
	Target += FVector2D(FMath::Sin(Now * 7.2f) * 6.f, FMath::Abs(FMath::Cos(Now * 7.2f)) * 5.f - 2.5f) * Stride;
	Target.Y += FMath::Clamp(static_cast<float>(-Velocity.Z) * 0.01f, -10.f, 10.f);
	Target = Target.ClampAxes(-30.f, 30.f) * (S * Strength);
	// Critically damped spring, sub-stepped so long frames stay stable.
	constexpr float Omega = 15.f;
	float Remaining = Dt;
	while (Remaining > 0.f)
	{
		const float Step = FMath::Min(Remaining, 1.f / 120.f);
		const FVector2D Accel = (Target - ScopeDrift) * (Omega * Omega) - ScopeDriftVelocity * (2.f * Omega);
		ScopeDriftVelocity += Accel * Step;
		ScopeDrift += ScopeDriftVelocity * Step;
		Remaining -= Step;
	}
	(void)Blend;
}

// ---- Shared housing and glass ----

void AShieldbreakHUD::DrawOpticHousing(float LX, float LY, float R, const FLinearColor& Housing, float Alpha)
{
	DrawLensMask(LX, LY, R, Housing);
	// Eyebox shadow: when the housing drifts off the eye, a dark crescent creeps in from the trailing side.
	const double DriftLen = ScopeDrift.Size();
	if (DriftLen > 0.5)
	{
		const float Amount = FMath::Clamp(static_cast<float>(DriftLen) / (24.f * S), 0.f, 1.f);
		const float Angle = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(-ScopeDrift.Y, -ScopeDrift.X)));
		for (int32 Layer = 0; Layer < 4; ++Layer)
		{
			const float Inner = R * (1.f - (0.05f + 0.035f * Layer) * Amount);
			Annulus(LX, LY, Inner, R + 1.f, Angle - 80.f + Layer * 8.f, Angle + 80.f - Layer * 8.f, Optic::A(Housing, 0.22f * Amount * Alpha), 24);
		}
	}
}

void AShieldbreakHUD::DrawOpticGlass(float LX, float LY, float R, const FLinearColor& Coat, float Alpha)
{
	using namespace Optic;
	// Coating: a faint tint over the glass, strongest toward the rim.
	GlowQuad(FVector2D(LX - R, LY - R), FVector2D(LX + R, LY - R), FVector2D(LX + R, LY + R), FVector2D(LX - R, LY + R), A(Coat, Coat.A * Alpha));
	// Colour fringe just inside the rim: warm one way, cool-white the other, like a real objective's edge.
	Annulus(LX + 1.5f * S, LY + 0.5f * S, R - 6.f * S, R - 1.f * S, 0.f, 360.f, A(Amber, 0.2f * Alpha), 72);
	Annulus(LX - 1.5f * S, LY - 0.5f * S, R - 4.f * S, R - 1.5f * S, 0.f, 360.f, A(Ivory, 0.1f * Alpha), 72);
	// Inner lip: lit along the upper left, in shade at the lower right.
	constexpr int32 Facets = 48;
	for (int32 I = 0; I < Facets; ++I)
	{
		const float A0 = 360.f * I / Facets;
		const float A1 = A0 + 360.f / Facets;
		const float Light = KeyLight((A0 + A1) * 0.5f);
		Annulus(LX, LY, R - 1.f * S, R + 3.f * S, A0, A1, A(FMath::Lerp(Plate, GraphiteHi, Light * 0.7f), Alpha), 1);
		Annulus(LX, LY, R + 3.f * S, R + 4.5f * S, A0, A1, A(Ivory, (0.05f + 0.55f * FMath::Square(Light)) * Alpha), 1);
		Annulus(LX, LY, R + 4.5f * S, R + 19.f * S, A0, A1, A(FMath::Lerp(Plate, Graphite, 0.4f + 0.6f * Light), Alpha), 1);
		Annulus(LX, LY, R + 19.f * S, R + 21.f * S, A0, A1, A(Ivory, (0.04f + 0.3f * Light) * Alpha), 1);
	}
	// Knurled bezel.
	constexpr int32 Knurls = 120;
	for (int32 I = 0; I < Knurls; ++I)
	{
		const float Deg = 360.f * I / Knurls;
		const float Light = KeyLight(Deg);
		Seg(Polar(LX, LY, R + 8.f * S, Deg), Polar(LX, LY, R + 16.f * S, Deg), A(I % 2 ? Plate : GraphiteHi, (0.35f + 0.5f * Light) * Alpha), 1.5f * S);
	}
	// Hood: two heavier arcs outside the bezel at the top and bottom with chamfered ends, angled panel seams running
	// out into the housing, and four amber indicator lights on the diagonals.
	for (const float Center : { 270.f, 90.f })
	{
		const float Light = KeyLight(Center);
		Annulus(LX, LY, R + 21.f * S, R + 40.f * S, Center - 26.f, Center + 26.f, A(FMath::Lerp(Plate, Graphite, 0.5f + 0.5f * Light), Alpha), 16);
		Annulus(LX, LY, R + 38.f * S, R + 40.f * S, Center - 24.f, Center + 24.f, A(Ivory, (0.1f + 0.35f * Light) * Alpha), 16);
		for (const float End : { -1.f, 1.f })
		{
			const float Deg = Center + End * 26.f;
			Poly({ Polar(LX, LY, R + 21.f * S, Deg), Polar(LX, LY, R + 40.f * S, Deg), Polar(LX, LY, R + 21.f * S, Deg + End * 5.f) },
				A(FMath::Lerp(Plate, Graphite, 0.5f + 0.5f * Light), Alpha));
		}
	}
	for (const float Deg : { 200.f, 160.f, 340.f, 20.f, 235.f, 305.f })
	{
		Seg(Polar(LX, LY, R + 44.f * S, Deg), Polar(LX, LY, R + 900.f * S, Deg), A(Graphite, 0.5f * Alpha), 2.f * S);
		Seg(Polar(LX, LY, R + 44.f * S, Deg + 0.4f), Polar(LX, LY, R + 900.f * S, Deg + 0.4f), A(Ivory, 0.04f * Alpha), 1.f * S);
	}
	for (const float Deg : { 45.f, 135.f, 225.f, 315.f })
	{
		const FVector2D P = Polar(LX, LY, R + 12.f * S, Deg);
		Poly({ P + FVector2D(0.f, -3.f * S), P + FVector2D(3.f * S, 0.f), P + FVector2D(0.f, 3.f * S), P + FVector2D(-3.f * S, 0.f) }, A(Amber, 0.9f * Alpha));
		GlowQuad(P + FVector2D(-10.f * S, -10.f * S), P + FVector2D(10.f * S, -10.f * S), P + FVector2D(10.f * S, 10.f * S), P + FVector2D(-10.f * S, 10.f * S),
			A(Amber, 0.5f * Alpha));
	}
	// Glints: two soft streaks on the upper left of the glass and a small one at the lower right; they slide a little
	// as the housing drifts, so the glass reads as a surface in front of the view.
	const float Slide = static_cast<float>(ScopeDrift.X - ScopeDrift.Y) * 0.25f / FMath::Max(S, 0.1f);
	struct FGlint { float Radius, Center, Span, Width, Strength; };
	for (const FGlint G : { FGlint{ 0.8f, 222.f, 30.f, 7.f, 0.09f }, FGlint{ 0.66f, 236.f, 16.f, 4.f, 0.06f }, FGlint{ 0.86f, 48.f, 12.f, 4.f, 0.05f } })
	{
		constexpr int32 Pieces = 5;
		const float Start = G.Center + Slide - G.Span * 0.5f;
		for (int32 P = 0; P < Pieces; ++P)
		{
			const float B0 = Start + G.Span * P / Pieces;
			const float B1 = B0 + G.Span / Pieces;
			const float Taper = FMath::Sin(PI * (P + 0.5f) / Pieces);
			const float W = G.Width * S * Taper;
			GlowQuad(Polar(LX, LY, R * G.Radius - W, B0), Polar(LX, LY, R * G.Radius - W, B1), Polar(LX, LY, R * G.Radius + W, B1),
				Polar(LX, LY, R * G.Radius + W, B0), A(Ivory, G.Strength * Taper * Alpha));
		}
	}
}

// ---- Marksman (Battle Rifle) ----

void AShieldbreakHUD::DrawMarksmanOptic(AShieldbreakCharacter* Character, float CX, float CY, float R, float Alpha, bool bOnEnemy, float RangeMeters)
{
	using namespace Optic;
	const float Now = LocalTime();
	const float Boot = Now - ScopeOpenTime;
	const float Draw = Ease(Boot / 0.32f);
	const float LX = CX + static_cast<float>(ScopeDrift.X);
	const float LY = CY + static_cast<float>(ScopeDrift.Y);
	UFont* Small = GEngine->GetSmallFont();
	UFont* Medium = GEngine->GetMediumFont();
	const float Lock = ScopeLock;
	const FLinearColor Holo = FMath::Lerp(Amber, Hostile, Lock);
	const FLinearColor HoloHi = FMath::Lerp(AmberHot, Hostile, Lock);

	DrawOpticHousing(LX, LY, R, FLinearColor(0.006f, 0.007f, 0.009f, Alpha), Alpha);
	DrawOpticGlass(LX, LY, R, FLinearColor(1.f, 0.7f, 0.3f, 0.03f), Alpha);

	// Housing plates: angular shoulders either side of the bezel and a keystone under it (the crown's language).
	const float Out = R + 21.f * S;
	for (const float Side : { -1.f, 1.f })
	{
		const float X0 = LX + Side * (Out - 2.f * S);
		const float X1 = LX + Side * (Out + 46.f * S);
		const float X2 = LX + Side * (Out + 64.f * S);
		const FVector2D Shoulder[] = {
			FVector2D(X0, LY - R * 0.62f), FVector2D(X1, LY - R * 0.5f), FVector2D(X2, LY - R * 0.3f),
			FVector2D(X2, LY + R * 0.3f), FVector2D(X1, LY + R * 0.5f), FVector2D(X0, LY + R * 0.62f) };
		PolyN(Shoulder, 6, A(Graphite, Alpha));
		Outline(Shoulder, 6, A(Plate, Alpha), 2.f * S);
		Seg(Shoulder[0], Shoulder[1], A(Ivory, 0.5f * Alpha), 1.5f * S);
		Seg(Shoulder[1], Shoulder[2], A(Ivory, 0.35f * Alpha), 1.5f * S);
		// An ivory armour sliver on the outer face, and an amber light strip that pulses slowly.
		const FVector2D Sliver[] = { FVector2D(X1 + Side * 4.f * S, LY - R * 0.4f), FVector2D(X2 - Side * 3.f * S, LY - R * 0.24f),
			FVector2D(X2 - Side * 3.f * S, LY - R * 0.06f), FVector2D(X1 + Side * 4.f * S, LY - R * 0.14f) };
		PolyN(Sliver, 4, A(Ivory, 0.82f * Alpha));
		const float Pulse = 0.55f + 0.25f * FMath::Sin(Now * 2.2f + Side);
		const float SX = X1 + Side * 10.f * S;
		Seg(SX, LY + R * 0.04f, SX, LY + R * 0.34f, A(Amber, Pulse * Alpha * Draw), 2.f * S);
		GlowQuad(FVector2D(SX - 7.f * S, LY + R * 0.02f), FVector2D(SX + 7.f * S, LY + R * 0.02f), FVector2D(SX + 7.f * S, LY + R * 0.36f),
			FVector2D(SX - 7.f * S, LY + R * 0.36f), A(Amber, 0.35f * Pulse * Alpha * Draw));
	}
	const FVector2D Keystone[] = { FVector2D(LX - R * 0.42f, LY + Out - 6.f * S), FVector2D(LX + R * 0.42f, LY + Out - 6.f * S),
		FVector2D(LX + R * 0.3f, LY + Out + 44.f * S), FVector2D(LX - R * 0.3f, LY + Out + 44.f * S) };
	PolyN(Keystone, 4, A(Graphite, Alpha));
	Outline(Keystone, 4, A(Plate, Alpha), 2.f * S);
	Seg(Keystone[0], Keystone[1], A(Ivory, 0.4f * Alpha), 1.5f * S);

	// Boot-up scan line sweeping down the glass.
	if (Boot < 0.4f)
	{
		const float T = Boot / 0.4f;
		const float Y = LY - R + 2.f * R * Ease(T);
		const float Half = FMath::Sqrt(FMath::Max(0.f, R * R - FMath::Square(Y - LY)));
		GlowQuad(FVector2D(LX - Half, Y - 8.f * S), FVector2D(LX + Half, Y - 8.f * S), FVector2D(LX + Half, Y + 8.f * S),
			FVector2D(LX - Half, Y + 8.f * S), A(Amber, 0.35f * (1.f - T) * Alpha));
	}

	// Outer scale inside the rim, every 5 degrees, a bright index at the top.
	for (int32 I = 0; I < 72; ++I)
	{
		const float Deg = I * 5.f - 90.f;
		const bool bMajor = I % 6 == 0;
		const float Len = (bMajor ? 12.f : 5.f) * S * Draw;
		Seg(Polar(LX, LY, R - 6.f * S, Deg), Polar(LX, LY, R - 6.f * S - Len, Deg), A(Holo, (I == 0 ? 0.9f : bMajor ? 0.5f : 0.22f) * Alpha),
			(bMajor ? 2.f : 1.f) * S);
	}

	// Reticle (always at the true aim point, the screen centre). Each stroke gets a soft holographic bloom.
	auto HoloSeg = [&](const FVector2D& P0, const FVector2D& P1, float Thick, const FLinearColor& C)
	{
		const FVector2D D = (P1 - P0).GetSafeNormal();
		const FVector2D N(-D.Y, D.X);
		const float W = Thick * 3.f;
		GlowQuad(P0 - D * W - N * W, P1 + D * W - N * W, P1 + D * W + N * W, P0 - D * W + N * W, A(C, 0.22f * C.A));
		Seg(P0, P1, A(Plate, 0.45f * C.A), Thick + 2.f * S); // dark backing so the stroke holds on bright scenery
		Seg(P0, P1, C, Thick);
	};
	const FLinearColor Stroke = A(Holo, 0.95f * Alpha);
	const float Gap = 20.f * S;
	const float Mid = R * 0.44f * Draw;
	for (const FVector2D D : { FVector2D(-1.f, 0.f), FVector2D(1.f, 0.f), FVector2D(0.f, 1.f) })
	{
		if (Mid > Gap)
		{
			HoloSeg(FVector2D(CX, CY) + D * Gap, FVector2D(CX, CY) + D * Mid, 2.5f * S, Stroke);
		}
		// Tapered posts in from the rim: dark fill, amber edge.
		const FVector2D N(-D.Y, D.X);
		const float P0 = R * FMath::Lerp(1.f, 0.7f, Draw);
		const float P1 = R - 4.f * S;
		const FVector2D Post[] = { FVector2D(CX, CY) + D * P0 + N * 1.5f * S, FVector2D(CX, CY) + D * P1 + N * 5.f * S,
			FVector2D(CX, CY) + D * P1 - N * 5.f * S, FVector2D(CX, CY) + D * P0 - N * 1.5f * S };
		PolyN(Post, 4, A(Plate, 0.92f * Alpha));
		Outline(Post, 4, A(Holo, 0.7f * Alpha), 1.2f * S);
	}
	// Top: only a short thin index at the rim, so targets above the centre stay clear.
	HoloSeg(FVector2D(CX, CY - R + 6.f * S), FVector2D(CX, CY - R + 6.f * S + R * 0.12f * Draw), 1.5f * S, A(Holo, 0.6f * Alpha));
	// Centre: a lit dot over a small crown chevron.
	Poly({ FVector2D(CX, CY - 3.f * S), FVector2D(CX + 3.f * S, CY), FVector2D(CX, CY + 3.f * S), FVector2D(CX - 3.f * S, CY) }, A(Ivory, Alpha));
	GlowQuad(FVector2D(CX - 9.f * S, CY - 9.f * S), FVector2D(CX + 9.f * S, CY - 9.f * S), FVector2D(CX + 9.f * S, CY + 9.f * S),
		FVector2D(CX - 9.f * S, CY + 9.f * S), A(HoloHi, 0.5f * Alpha));
	HoloSeg(FVector2D(CX - 8.f * S, CY + 7.f * S), FVector2D(CX, CY + 13.f * S), 2.f * S, Stroke);
	HoloSeg(FVector2D(CX, CY + 13.f * S), FVector2D(CX + 8.f * S, CY + 7.f * S), 2.f * S, Stroke);
	// Holdover bars down the lower stem.
	for (int32 I = 1; I <= 3; ++I)
	{
		const float Y = CY + Gap + I * R * 0.085f;
		if (Y < CY + Mid)
		{
			const float W = (15.f - I * 3.f) * S;
			HoloSeg(FVector2D(CX - W, Y), FVector2D(CX + W, Y), 1.5f * S, A(Holo, 0.8f * Alpha));
		}
	}
	// Chevron brackets either side of the centre.
	for (const float Side : { -1.f, 1.f })
	{
		const float X = CX + Side * (Gap + 28.f * S);
		HoloSeg(FVector2D(X, CY - 9.f * S), FVector2D(X + Side * 9.f * S, CY), 2.f * S, Stroke);
		HoloSeg(FVector2D(X + Side * 9.f * S, CY), FVector2D(X, CY + 9.f * S), 2.f * S, Stroke);
	}
	// Ring of four arcs that rotate into place during the boot-up.
	const float Spin = (1.f - Draw) * 70.f;
	for (int32 Q = 0; Q < 4; ++Q)
	{
		const float Center = 45.f + 90.f * Q + Spin;
		Annulus(CX, CY, R * 0.3f - 1.f * S, R * 0.3f + 1.f * S, Center - 28.f, Center + 28.f, A(Holo, 0.45f * Alpha), 12);
	}

	// Lock brackets close in while an enemy is under the reticle.
	if (Lock > 0.02f)
	{
		const float B = R * FMath::Lerp(0.32f, 0.13f, Ease(Lock));
		const float L = B * 0.4f;
		const float Turn = (1.f - Ease(Lock)) * 45.f;
		for (int32 Q = 0; Q < 4; ++Q)
		{
			const float Deg = 45.f + 90.f * Q + Turn;
			const FVector2D Corner = Polar(CX, CY, B * 1.41f, Deg);
			const FVector2D Arm1 = Polar(0.f, 0.f, L, Deg + 135.f);
			const FVector2D Arm2 = Polar(0.f, 0.f, L, Deg - 135.f);
			HoloSeg(Corner, Corner + Arm1, 2.5f * S, A(Hostile, Lock * Alpha));
			HoloSeg(Corner, Corner + Arm2, 2.5f * S, A(Hostile, Lock * Alpha));
		}
	}

	// Readouts: model and magnification upper left, range upper right, both inside the glass.
	const float Read = Flicker(Boot, 0.18f) * Alpha;
	Text(TEXT("MKS-4 VANGUARD"), LX - R * 0.5f, LY - R * 0.66f, A(Ivory, 0.45f * Read), Small, 1.f * S, true);
	Text(FString::Printf(TEXT("%.1fx"), Magnification(Character)), LX - R * 0.5f, LY - R * 0.66f + 16.f * S, A(HoloHi, 0.9f * Read), Medium, 1.f * S, true);
	const int32 Meters = FMath::RoundToInt(RangeMeters);
	Text(RangeMeters > 0.f ? FString::Printf(TEXT("%03d"), FMath::Min(Meters, 999)) : FString(TEXT("---")), LX + R * 0.5f, LY - R * 0.66f + 8.f * S,
		A(HoloHi, 0.9f * Read), Medium, 1.f * S, true);
	Text(TEXT("RNG M"), LX + R * 0.5f, LY - R * 0.66f - 8.f * S, A(Ivory, 0.45f * Read), Small, 1.f * S, true);
	// Range bar: ten slanted cells filling out to the weapon's range.
	if (const AShieldbreakWeapon* Weapon = Character->GetCurrentWeapon())
	{
		const float Fill = Weapon->GetStats().Range > 0.f && RangeMeters > 0.f ? FMath::Clamp(RangeMeters * 100.f / Weapon->GetStats().Range, 0.f, 1.f) : 0.f;
		for (int32 I = 0; I < 10; ++I)
		{
			const float X = LX + R * 0.5f - 45.f * S + I * 9.f * S;
			const float Y = LY - R * 0.66f + 34.f * S;
			Poly({ FVector2D(X + 2.f * S, Y), FVector2D(X + 8.f * S, Y), FVector2D(X + 6.f * S, Y + 6.f * S), FVector2D(X, Y + 6.f * S) },
				A(I < FMath::RoundToInt(Fill * 10.f) ? Holo : Ivory, (I < FMath::RoundToInt(Fill * 10.f) ? 0.85f : 0.12f) * Read));
		}

		// Round cells across the keystone, slanted like the crown's, spent ones dark.
		const int32 Max = FMath::Clamp(Weapon->GetStats().MagazineSize, 1, 48);
		const int32 Left = FMath::Clamp(Weapon->GetAmmoInMagazine(), 0, Max);
		const float CellW = FMath::Min(7.f * S, (R * 0.56f) / Max - 1.5f * S);
		const float Pitch = CellW + 1.5f * S;
		const float X0 = LX - Pitch * Max * 0.5f;
		const float Y0 = LY + Out + 8.f * S;
		for (int32 I = 0; I < Max; ++I)
		{
			const float X = X0 + I * Pitch;
			const bool bLive = I < Left;
			Poly({ FVector2D(X + 2.f * S, Y0), FVector2D(X + CellW + 2.f * S, Y0), FVector2D(X + CellW, Y0 + 10.f * S), FVector2D(X, Y0 + 10.f * S) },
				A(bLive ? Ivory : Plate, (bLive ? 0.9f : 0.8f) * Alpha));
		}
		Text(FString::Printf(TEXT("%d"), Left), LX, Y0 + 13.f * S, A(Left * 4 <= Max ? Hostile : Amber, Read), Small, 1.1f * S, true);
	}
}

// ---- LongRange (Sniper) ----

void AShieldbreakHUD::DrawLongRangeOptic(AShieldbreakCharacter* Character, float CX, float CY, float R, float Alpha, bool bOnEnemy, float RangeMeters)
{
	using namespace Optic;
	const float Now = LocalTime();
	const float Boot = Now - ScopeOpenTime;
	const float Draw = Ease(Boot / 0.36f);
	const float LX = CX + static_cast<float>(ScopeDrift.X);
	const float LY = CY + static_cast<float>(ScopeDrift.Y);
	UFont* Small = GEngine->GetSmallFont();
	UFont* Medium = GEngine->GetMediumFont();
	const int32 Level = Character->GetZoomLevel();
	const float Lock = ScopeLock;
	const FLinearColor Lit = FMath::Lerp(Amber, Hostile, Lock);
	const FLinearColor EtchC = A(Etch, 0.95f * Alpha);

	DrawOpticHousing(LX, LY, R, FLinearColor(0.004f, 0.004f, 0.005f, Alpha), Alpha);
	DrawOpticGlass(LX, LY, R, FLinearColor(0.85f, 0.9f, 1.f, 0.02f), Alpha);

	// Heavy side shrouds: stacked angular plates with an ivory face and amber strip lights.
	const float Out = R + 21.f * S;
	for (const float Side : { -1.f, 1.f })
	{
		const float X0 = LX + Side * (Out - 4.f * S);
		const float X1 = LX + Side * (Out + 70.f * S);
		const float X2 = LX + Side * (Out + 120.f * S);
		const FVector2D Shroud[] = { FVector2D(X0, LY - R * 0.78f), FVector2D(X1, LY - R * 0.66f), FVector2D(X2, LY - R * 0.36f),
			FVector2D(X2, LY + R * 0.36f), FVector2D(X1, LY + R * 0.66f), FVector2D(X0, LY + R * 0.78f) };
		PolyN(Shroud, 6, A(Graphite, Alpha));
		Outline(Shroud, 6, A(Plate, Alpha), 2.f * S);
		Seg(Shroud[0], Shroud[1], A(Ivory, 0.45f * Alpha), 1.5f * S);
		Seg(Shroud[1], Shroud[2], A(Ivory, 0.3f * Alpha), 1.5f * S);
		const FVector2D Face[] = { FVector2D(X1 - Side * 6.f * S, LY - R * 0.5f), FVector2D(X2 - Side * 8.f * S, LY - R * 0.3f),
			FVector2D(X2 - Side * 8.f * S, LY - R * 0.12f), FVector2D(X1 - Side * 6.f * S, LY - R * 0.26f) };
		PolyN(Face, 4, A(Ivory, 0.8f * Alpha));
		for (int32 Strip = 0; Strip < 3; ++Strip)
		{
			const float SX = X1 + Side * (8.f + Strip * 12.f) * S;
			const float On = Strip < Level + 1 ? 1.f : 0.2f;
			Seg(SX, LY + R * 0.02f, SX, LY + R * 0.3f, A(Amber, 0.75f * On * Alpha * Draw), 2.f * S);
			GlowQuad(FVector2D(SX - 6.f * S, LY), FVector2D(SX + 6.f * S, LY), FVector2D(SX + 6.f * S, LY + R * 0.32f),
				FVector2D(SX - 6.f * S, LY + R * 0.32f), A(Amber, 0.25f * On * Alpha * Draw));
		}
	}

	// Iris: between the two zoom levels the blades snap closed and open again.
	const float IrisAge = Now - ScopeZoomChangeTime;
	if (IrisAge >= 0.f && IrisAge < 0.2f)
	{
		const float Close = FMath::Sin(PI * IrisAge / 0.2f);
		const float Inner = R * (1.f - 0.72f * Close);
		constexpr int32 Blades = 8;
		const float Step = 360.f / Blades;
		const float Twist = Close * 25.f;
		for (int32 B = 0; B < Blades; ++B)
		{
			// Each blade fills from a straight inner edge (so the aperture is an octagon) out to the rim.
			const float A0 = Step * B + Twist;
			const float A1 = A0 + Step;
			const FLinearColor Fill = A(FMath::Lerp(Plate, Graphite, 0.35f + 0.65f * KeyLight(A0 + Step * 0.5f)), Alpha);
			const FVector2D I0 = Polar(LX, LY, Inner, A0);
			const FVector2D I1 = Polar(LX, LY, Inner, A1);
			FVector2D Shape[7] = { I0, Polar(LX, LY, R + 2.f * S, A0), FVector2D(), FVector2D(), FVector2D(), Polar(LX, LY, R + 2.f * S, A1), I1 };
			for (int32 K = 1; K <= 3; ++K)
			{
				Shape[1 + K] = Polar(LX, LY, R + 2.f * S, A0 + Step * K / 4.f);
			}
			PolyN(Shape, 7, Fill);
			// The blade's leading edge sweeps out to the rim, overlapping the next blade.
			Seg(I0, Polar(LX, LY, R, A0 - 38.f), A(Plate, 0.8f * Alpha), 3.f * S);
			Seg(I0, Polar(LX, LY, R, A0 - 38.f), A(Ivory, 0.25f * Alpha), 1.f * S);
			Seg(I0, I1, A(Ivory, 0.4f * Alpha), 1.5f * S);
		}
	}

	// Fine etched cross through the glass, drawn out from the centre during the boot-up; heavy posts from the rim.
	const float Reach = R * Draw;
	const float PostStart = R * 0.6f;
	for (const FVector2D D : { FVector2D(-1.f, 0.f), FVector2D(1.f, 0.f), FVector2D(0.f, -1.f), FVector2D(0.f, 1.f) })
	{
		const FVector2D N(-D.Y, D.X);
		Seg(FVector2D(CX, CY) + D * 5.f * S, FVector2D(CX, CY) + D * FMath::Min(Reach, PostStart), EtchC, 1.6f * S);
		if (Reach > PostStart)
		{
			const FVector2D Post[] = { FVector2D(CX, CY) + D * PostStart + N * 2.f * S, FVector2D(CX, CY) + D * Reach + N * 6.f * S,
				FVector2D(CX, CY) + D * Reach - N * 6.f * S, FVector2D(CX, CY) + D * PostStart - N * 2.f * S };
			PolyN(Post, 4, EtchC);
			Outline(Post, 4, A(Lit, 0.55f * Alpha), 1.f * S);
		}
	}
	// Mil ladder: small diamonds along the horizontal and the lower vertical, a long bar every fifth.
	const float Mil = R * 0.05f;
	for (int32 I = 1; I <= 11; ++I)
	{
		if (I * Mil > Reach)
		{
			break;
		}
		const float D = (I % 5 == 0 ? 4.f : 2.5f) * S;
		for (const FVector2D P : { FVector2D(CX - I * Mil, CY), FVector2D(CX + I * Mil, CY), FVector2D(CX, CY + I * Mil) })
		{
			Poly({ FVector2D(P.X, P.Y - D), FVector2D(P.X + D, P.Y), FVector2D(P.X, P.Y + D), FVector2D(P.X - D, P.Y) }, EtchC);
		}
		if (I % 5 == 0)
		{
			Seg(CX - 10.f * S, CY + I * Mil, CX + 10.f * S, CY + I * Mil, EtchC, 1.6f * S);
		}
	}
	// Lit centre: an amber open diamond around a bright dot.
	const float Dm = 7.f * S;
	const FVector2D Diamond[] = { FVector2D(CX, CY - Dm), FVector2D(CX + Dm, CY), FVector2D(CX, CY + Dm), FVector2D(CX - Dm, CY) };
	Outline(Diamond, 4, A(Lit, 0.95f * Alpha), 1.5f * S);
	Poly({ FVector2D(CX - 1.5f * S, CY - 1.5f * S), FVector2D(CX + 1.5f * S, CY - 1.5f * S), FVector2D(CX + 1.5f * S, CY + 1.5f * S),
		FVector2D(CX - 1.5f * S, CY + 1.5f * S) }, A(AmberHot, Alpha));
	GlowQuad(FVector2D(CX - 12.f * S, CY - 12.f * S), FVector2D(CX + 12.f * S, CY - 12.f * S), FVector2D(CX + 12.f * S, CY + 12.f * S),
		FVector2D(CX - 12.f * S, CY + 12.f * S), A(Lit, 0.45f * Alpha));
	// Second zoom: rangefinder corners around the centre.
	if (Level >= 2)
	{
		const float B = R * 0.15f;
		const float L = B * 0.35f;
		for (const FVector2D C : { FVector2D(-1.f, -1.f), FVector2D(1.f, -1.f), FVector2D(-1.f, 1.f), FVector2D(1.f, 1.f) })
		{
			Seg(CX + C.X * B, CY + C.Y * B, CX + C.X * (B - L), CY + C.Y * B, A(Lit, 0.8f * Alpha), 2.f * S);
			Seg(CX + C.X * B, CY + C.Y * B, CX + C.X * B, CY + C.Y * (B - L), A(Lit, 0.8f * Alpha), 2.f * S);
		}
	}
	// Lock brackets: a tighter set, rotating in.
	if (Lock > 0.02f)
	{
		const float B = R * FMath::Lerp(0.2f, 0.07f, Ease(Lock));
		const float Turn = (1.f - Ease(Lock)) * 45.f;
		for (int32 Q = 0; Q < 4; ++Q)
		{
			const float Deg = 45.f + 90.f * Q + Turn;
			const FVector2D Corner = Polar(CX, CY, B * 1.41f, Deg);
			Seg(Corner, Corner + Polar(0.f, 0.f, B * 0.45f, Deg + 135.f), A(Hostile, Lock * Alpha), 2.5f * S);
			Seg(Corner, Corner + Polar(0.f, 0.f, B * 0.45f, Deg - 135.f), A(Hostile, Lock * Alpha), 2.5f * S);
		}
	}

	// Heading tape across the top of the glass.
	FVector ViewLocation;
	FRotator ViewRotation;
	PlayerOwner->GetPlayerViewPoint(ViewLocation, ViewRotation);
	const float Read = Flicker(Boot, 0.2f) * Alpha;
	const float Yaw = FRotator::ClampAxis(ViewRotation.Yaw);
	const float TapeY = LY - R * 0.8f;
	const float PxPerDeg = R * 0.55f / 30.f;
	for (int32 Deg = FMath::FloorToInt(Yaw / 5.f) * 5 - 30; Deg <= Yaw + 30.f; Deg += 5)
	{
		const float X = LX + (Deg - Yaw) * PxPerDeg;
		const bool bMajor = ((Deg % 15) + 15) % 15 == 0;
		const float Fade = 1.f - FMath::Abs(Deg - Yaw) / 32.f;
		Seg(X, TapeY, X, TapeY + (bMajor ? 10.f : 5.f) * S, A(Amber, 0.6f * Fade * Read), 1.5f * S);
		if (bMajor)
		{
			Text(FString::Printf(TEXT("%03d"), ((Deg % 360) + 360) % 360), X, TapeY - 18.f * S, A(Amber, 0.6f * Fade * Read), Small, 1.f * S, true);
		}
	}
	Poly({ FVector2D(LX, TapeY + 12.f * S), FVector2D(LX + 6.f * S, TapeY + 21.f * S), FVector2D(LX - 6.f * S, TapeY + 21.f * S) }, A(AmberHot, Read));

	// Lower readouts in the glass: range left, magnification and zoom pips right, rounds centre.
	const float RowY = LY + R * 0.66f;
	Text(TEXT("RANGE"), LX - R * 0.42f, RowY - 16.f * S, A(Ivory, 0.45f * Read), Small, 1.f * S, true);
	Text(RangeMeters > 0.f ? FString::Printf(TEXT("%d M"), FMath::RoundToInt(RangeMeters)) : FString(TEXT("--- M")), LX - R * 0.42f, RowY,
		A(AmberHot, 0.95f * Read), Medium, 1.f * S, true);
	Text(TEXT("ZOOM"), LX + R * 0.42f, RowY - 16.f * S, A(Ivory, 0.45f * Read), Small, 1.f * S, true);
	Text(FString::Printf(TEXT("%.1fx"), Magnification(Character)), LX + R * 0.42f, RowY, A(AmberHot, 0.95f * Read), Medium, 1.f * S, true);
	for (int32 I = 0; I < 2; ++I)
	{
		const float PX = LX + R * 0.42f - 12.f * S + I * 24.f * S;
		const float PY = RowY + 28.f * S;
		Poly({ FVector2D(PX - 8.f * S, PY), FVector2D(PX, PY + 6.f * S), FVector2D(PX + 8.f * S, PY), FVector2D(PX, PY + 2.f * S) },
			A(I < Level ? Amber : Ivory, (I < Level ? 0.95f : 0.18f) * Read));
	}
	if (const AShieldbreakWeapon* Weapon = Character->GetCurrentWeapon())
	{
		const int32 Max = FMath::Clamp(Weapon->GetStats().MagazineSize, 1, 12);
		const int32 Left = FMath::Clamp(Weapon->GetAmmoInMagazine(), 0, Max);
		for (int32 I = 0; I < Max; ++I)
		{
			const float X = LX - (Max * 16.f * S) * 0.5f + I * 16.f * S;
			const float Y = LY + R * 0.8f;
			Poly({ FVector2D(X + 3.f * S, Y), FVector2D(X + 13.f * S, Y), FVector2D(X + 10.f * S, Y + 14.f * S), FVector2D(X, Y + 14.f * S) },
				A(I < Left ? Ivory : Plate, (I < Left ? 0.9f : 0.85f) * Read));
		}
		Text(FString::Printf(TEXT("%d"), Weapon->GetReserveAmmo()), LX + (Max * 16.f * S) * 0.5f + 16.f * S, LY + R * 0.8f - 1.f * S,
			A(Ivory, 0.5f * Read), Small, 1.1f * S, true);
	}
}
