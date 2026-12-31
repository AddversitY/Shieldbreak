// The 2026-12 HUD style: the Shield Crown at the top, the weapon panel, the tracker disc, score plates and the kill
// feed. Everything is flat Canvas triangles (no textures except one tiny procedural glow), batched into a handful of
// draw calls a frame. sb.HUDClassic 1 brings back the old bars for an A/B. Palette: ivory and black plates with amber
// accents (the team colours are white vs black armour), hot orange only for alarms. Mockups: docs/HUD_CROWN.md.

#include "UI/ShieldbreakHUD.h"

#include "CanvasItem.h"
#include "CanvasTypes.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "TextureResource.h"
#include "Game/ShieldbreakGameState.h"
#include "Game/ShieldbreakTeams.h"
#include "Player/ShieldbreakCharacter.h"
#include "Player/ShieldbreakInputSet.h"
#include "Player/ShieldbreakPlayerState.h"
#include "Shield/ShieldHealthComponent.h"
#include "Shield/ShieldTuningData.h"
#include "Weapons/ShieldbreakWeapon.h"

namespace
{
	TAutoConsoleVariable<int32> CVarHUDClassic(TEXT("sb.HUDClassic"), 0,
		TEXT("1: the old flat HUD (segmented bar, boxy panels) for an A/B; 0: the Shield Crown HUD."));
	TAutoConsoleVariable<float> CVarCrownPreview(TEXT("sb.HUDCrownPreview"), -1.f,
		TEXT("Screenshots only: >= 0 draws the Shield Crown at this shield fraction (0-1) whatever the real shield is; -1 = off."));

	namespace Crown
	{
		const FLinearColor Ivory(0.93f, 0.95f, 0.96f, 1.f);
		const FLinearColor HiWhite(1.f, 1.f, 1.f, 1.f);
		const FLinearColor LoShade(0.62f, 0.66f, 0.70f, 1.f);
		const FLinearColor Amber(1.f, 0.66f, 0.2f, 1.f);
		const FLinearColor Hot(1.f, 0.36f, 0.1f, 1.f);
		const FLinearColor OverGold(1.f, 0.84f, 0.42f, 1.f);
		const FLinearColor Plate(0.015f, 0.018f, 0.022f, 1.f);
		const FLinearColor Socket(0.04f, 0.055f, 0.07f, 1.f);
		const FLinearColor Hostile(1.f, 0.3f, 0.14f, 1.f);

		FLinearColor A(const FLinearColor& C, float Alpha) { return FLinearColor(C.R, C.G, C.B, Alpha); }

		// Crown layout in 1080p pixels (scaled by S). Each wing has Cells cells; cell 0 sits against the core.
		constexpr int32 Cells = 12;
		constexpr float CellW = 22.f;
		constexpr float CellGap = 4.f;
		constexpr float Inner = 48.f;    // core centre to the first cell
		constexpr float H0 = 22.f;       // innermost cell height
		constexpr float H1 = 12.f;       // outermost cell height
		constexpr float Rise = 7.f;      // the wings sweep up toward the tips
		constexpr float Slant = 6.f;     // cell tops lean outward
		constexpr float Top = 30.f;      // core top
		constexpr float CoreW = 84.f;
		constexpr float CoreH = 32.f;
		constexpr float LowFraction = 0.25f;

		struct FCell { float X0, X1, Top, Bot, H; };
		FCell Cell(int32 I)
		{
			const float T = static_cast<float>(I) / (Cells - 1);
			const float H = FMath::Lerp(H0, H1, T);
			const float YC = Top + CoreH * 0.5f - Rise * T;
			const float X0 = Inner + I * (CellW + CellGap);
			return { X0, X0 + CellW, YC - H * 0.5f, YC + H * 0.5f, H };
		}

		FString TeamLabel(uint8 Team) { return Team == ShieldbreakTeams::White ? TEXT("WHITE") : TEXT("BLACK"); }
	}
}

bool AShieldbreakHUD::UseClassicHUD()
{
	return CVarHUDClassic.GetValueOnGameThread() != 0;
}

// ---- Triangle batching ----

void AShieldbreakHUD::AddTri(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FLinearColor& Color, bool bGlow)
{
	// The canvas's default texture is the engine's white square (GWhiteTexture would need RenderCore linked).
	const UTexture2D* Solid = nullptr;
	if (Canvas)
	{
		Solid = Canvas->DefaultTexture;
	}
	const FTexture* Tex = bGlow ? (GetGlowTexture() ? GetGlowTexture()->GetResource() : nullptr) : (Solid ? Solid->GetResource() : nullptr);
	const ESimpleElementBlendMode Blend = bGlow ? SE_BLEND_Additive : SE_BLEND_Translucent;
	if (!Tex)
	{
		return;
	}
	if (PendingTris.Num() > 0 && (Tex != PendingTexture || Blend != PendingBlend))
	{
		FlushTris();
	}
	PendingTexture = Tex;
	PendingBlend = Blend;
	FCanvasUVTri& Tri = PendingTris.AddDefaulted_GetRef();
	Tri.V0_Pos = A; Tri.V1_Pos = B; Tri.V2_Pos = C;
	Tri.V0_UV = FVector2D(0.5f, 0.5f); Tri.V1_UV = Tri.V0_UV; Tri.V2_UV = Tri.V0_UV;
	Tri.V0_Color = Color; Tri.V1_Color = Color; Tri.V2_Color = Color;
}

void AShieldbreakHUD::FlushTris()
{
	if (Canvas && PendingTris.Num() > 0 && PendingTexture)
	{
		FCanvasTriangleItem Item(PendingTris, PendingTexture);
		Item.BlendMode = PendingBlend;
		Canvas->DrawItem(Item);
	}
	PendingTris.Reset();
}

void AShieldbreakHUD::Poly(std::initializer_list<FVector2D> Points, const FLinearColor& Color)
{
	if (Color.A <= 0.003f || Points.size() < 3)
	{
		return;
	}
	const FVector2D* P = Points.begin();
	for (size_t Index = 1; Index + 1 < Points.size(); ++Index)
	{
		AddTri(P[0], P[Index], P[Index + 1], Color);
	}
}

void AShieldbreakHUD::PolyN(const FVector2D* P, int32 Num, const FLinearColor& Color)
{
	if (Color.A <= 0.003f || Num < 3)
	{
		return;
	}
	for (int32 Index = 1; Index + 1 < Num; ++Index)
	{
		AddTri(P[0], P[Index], P[Index + 1], Color);
	}
}

void AShieldbreakHUD::Seg(float X0, float Y0, float X1, float Y1, const FLinearColor& Color, float Thickness)
{
	Seg(FVector2D(X0, Y0), FVector2D(X1, Y1), Color, Thickness);
}

void AShieldbreakHUD::Seg(const FVector2D& A, const FVector2D& B, const FLinearColor& Color, float Thickness)
{
	const FVector2D D = B - A;
	const double Len = D.Size();
	if (Len < 0.01 || Color.A <= 0.003f)
	{
		return;
	}
	const FVector2D N = FVector2D(-D.Y, D.X) / Len * (Thickness * 0.5f);
	AddTri(A + N, B + N, B - N, Color);
	AddTri(A + N, B - N, A - N, Color);
}

void AShieldbreakHUD::Outline(const FVector2D* P, int32 Num, const FLinearColor& Color, float Thickness)
{
	for (int32 Index = 0; Index < Num; ++Index)
	{
		const FVector2D& A = P[Index];
		const FVector2D& B = P[(Index + 1) % Num];
		Seg(A, B, Color, Thickness);
	}
}

void AShieldbreakHUD::Glow(float X, float Y, float W, float H, const FLinearColor& Color)
{
	if (W <= 0.f || H <= 0.f || Color.A <= 0.003f)
	{
		return;
	}
	// The glow texture is a soft rounded rectangle; additive, so its colour is pre-multiplied by the alpha here.
	const FLinearColor C(Color.R * Color.A, Color.G * Color.A, Color.B * Color.A, 1.f);
	FCanvasUVTri T0;
	FCanvasUVTri T1;
	T0.V0_Pos = FVector2D(X, Y); T0.V1_Pos = FVector2D(X + W, Y); T0.V2_Pos = FVector2D(X + W, Y + H);
	T0.V0_UV = FVector2D(0, 0); T0.V1_UV = FVector2D(1, 0); T0.V2_UV = FVector2D(1, 1);
	T1.V0_Pos = FVector2D(X, Y); T1.V1_Pos = FVector2D(X + W, Y + H); T1.V2_Pos = FVector2D(X, Y + H);
	T1.V0_UV = FVector2D(0, 0); T1.V1_UV = FVector2D(1, 1); T1.V2_UV = FVector2D(0, 1);
	T0.V0_Color = T0.V1_Color = T0.V2_Color = C;
	T1.V0_Color = T1.V1_Color = T1.V2_Color = C;
	UTexture2D* Tex = GetGlowTexture();
	if (!Tex || !Tex->GetResource())
	{
		return;
	}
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

UTexture2D* AShieldbreakHUD::GetGlowTexture()
{
	if (GlowTexture)
	{
		return GlowTexture;
	}
	constexpr int32 SizeX = 64;
	constexpr int32 SizeY = 32;
	GlowTexture = UTexture2D::CreateTransient(SizeX, SizeY, PF_B8G8R8A8);
	if (!GlowTexture)
	{
		return nullptr;
	}
	GlowTexture->SRGB = false;
	GlowTexture->Filter = TF_Bilinear;
	GlowTexture->AddressX = TA_Clamp;
	GlowTexture->AddressY = TA_Clamp;
	FTexture2DMipMap& Mip = GlowTexture->GetPlatformData()->Mips[0];
	FColor* Pixels = static_cast<FColor*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
	for (int32 Y = 0; Y < SizeY; ++Y)
	{
		for (int32 X = 0; X < SizeX; ++X)
		{
			// Soft rounded rectangle: flat in the middle, smooth falloff over the outer 40% each way.
			const float U = FMath::Abs((X + 0.5f) / SizeX * 2.f - 1.f);
			const float V = FMath::Abs((Y + 0.5f) / SizeY * 2.f - 1.f);
			const float FU = 1.f - FMath::SmoothStep(0.6f, 1.f, U);
			const float FV = 1.f - FMath::SmoothStep(0.2f, 1.f, V);
			const uint8 L = static_cast<uint8>(FMath::Clamp(FU * FV, 0.f, 1.f) * 255.f + 0.5f);
			Pixels[Y * SizeX + X] = FColor(L, L, L, 255);
		}
	}
	Mip.BulkData.Unlock();
	GlowTexture->UpdateResource();
	return GlowTexture;
}

// ---- Shield Crown ----
// A swept crown of 24 bevelled cells either side of a faceted keystone core. It drains from the tips toward the core;
// lost shield leaves an amber afterimage that holds, then bleeds away; recharge runs a white sweep out along the
// cells; under a quarter the cells turn amber and the frame pulses; empty, the frame pulses hot orange; a pop throws
// shards off the core. Overshield rides on top as a thin gold row; health is a V of pips under the core.

void AShieldbreakHUD::DrawShieldCrown(const UShieldHealthComponent* Shield, float Now)
{
	using namespace Crown;
	const UShieldTuningData* Tuning = Shield->GetTuningData();
	const float CX = Canvas->ClipX * 0.5f;
	const float CY = (Top + CoreH * 0.5f) * S;
	const float Preview = CVarCrownPreview.GetValueOnGameThread();
	const float Fraction = Preview >= 0.f ? FMath::Clamp(Preview, 0.f, 1.f)
		: (Shield->GetMaxShield() > 0.f ? FMath::Clamp(Shield->GetShield() / Shield->GetMaxShield(), 0.f, 1.f) : 0.f);
	const bool bEmpty = Fraction <= 0.f;
	const bool bLow = !bEmpty && Fraction < LowFraction;
	const bool bRecharging = Shield->IsRecharging();

	// Damage afterimage: holds 0.45 s after the last drop, then bleeds down at 0.9 of the bar a second.
	const float Dt = FMath::Clamp(Now - CrownLastTime, 0.f, 0.1f);
	CrownLastTime = Now;
	if (Fraction < CrownLastFraction - 0.001f)
	{
		CrownGhostHoldUntil = Now + 0.45f;
	}
	CrownLastFraction = Fraction;
	if (Fraction >= CrownGhost)
	{
		CrownGhost = Fraction;
	}
	else if (Now > CrownGhostHoldUntil)
	{
		CrownGhost = FMath::Max(Fraction, CrownGhost - 0.9f * Dt);
	}

	const float Pulse = 0.5f + 0.5f * FMath::Sin(Now * 2.f * PI * 2.2f);
	const FLinearColor FrameColor = bEmpty ? FMath::Lerp(Hot, HiWhite, 0.15f * Pulse) : (bLow ? Amber : Ivory);
	const float FrameAlpha = bEmpty ? 0.55f + 0.4f * Pulse : (bLow ? 0.45f + 0.25f * Pulse : 0.32f);
	const float OuterEnd = Inner + Cells * (CellW + CellGap) + Slant + 10.f;
	const float TipY = (Top + CoreH * 0.5f - Rise) * S;

	auto P = [&](float Side, float LX, float Y) { return FVector2D(CX + Side * LX * S, Y); };
	auto CellSpan = [&](float Side, int32 I, float A0, float A1, float V0, float V1, FVector2D Out[4])
	{
		const FCell C = Cell(I);
		const float XA = C.X0 + (C.X1 - C.X0) * A0;
		const float XB = C.X0 + (C.X1 - C.X0) * A1;
		const float Y0 = C.Top + C.H * V0;
		const float Y1 = C.Top + C.H * V1;
		const float S0 = Slant * (1.f - V0);
		const float S1 = Slant * (1.f - V1);
		Out[0] = P(Side, XA + S0, Y0 * S);
		Out[1] = P(Side, XB + S0, Y0 * S);
		Out[2] = P(Side, XB + S1, Y1 * S);
		Out[3] = P(Side, XA + S1, Y1 * S);
	};

	// Backplate: a long swept crown with pointed tips.
	for (const float Side : { -1.f, 1.f })
	{
		const FVector2D Shape[7] = {
			P(Side, 0.f, (Top - 7.f) * S),
			P(Side, 34.f, (Top - 7.f) * S),
			P(Side, OuterEnd - 8.f, TipY - (H1 * 0.5f + 7.f) * S),
			P(Side, OuterEnd + 12.f, TipY + 1.f * S),
			P(Side, OuterEnd - 14.f, TipY + (H1 * 0.5f + 7.f) * S),
			P(Side, 42.f, (Top + CoreH + 7.f) * S),
			P(Side, 0.f, (Top + CoreH + 7.f) * S) };
		PolyN(Shape, 7, A(Plate, 0.94f));
	}
	for (const float Side : { -1.f, 1.f })
	{
		const FVector2D E0 = P(Side, 34.f, (Top - 7.f) * S);
		const FVector2D E1 = P(Side, OuterEnd - 8.f, TipY - (H1 * 0.5f + 7.f) * S);
		const FVector2D E2 = P(Side, OuterEnd + 12.f, TipY + 1.f * S);
		const FVector2D E3 = P(Side, OuterEnd - 14.f, TipY + (H1 * 0.5f + 7.f) * S);
		const FVector2D E4 = P(Side, 42.f, (Top + CoreH + 7.f) * S);
		const FLinearColor Edge = A(FrameColor, FrameAlpha);
		Seg(E0, E1, Edge, 1.2f * S);
		Seg(E1, E2, Edge, 1.2f * S);
		Seg(E2, E3, Edge, 1.2f * S);
		Seg(E3, E4, A(FrameColor, FrameAlpha * 0.7f), 1.f * S);
		// Amber cap on each tip.
		Seg(E1 - FVector2D(0.f, 3.f * S), E2 + FVector2D(Side * 2.f * S, -1.f * S), A(Amber, 0.9f), 2.f * S);

		// Brow line over cells 1-7 with a 45 degree step down at its end.
		const FCell BA = Cell(1);
		const FCell BB = Cell(7);
		const FVector2D B0 = P(Side, BA.X0 + Slant, (BA.Top - 12.f) * S);
		const FVector2D B1 = P(Side, BB.X1 + Slant, (BB.Top - 12.f) * S);
		const FVector2D B2 = P(Side, BB.X1 + Slant + 5.f, (BB.Top - 7.f) * S);
		Seg(B0, B1, A(Ivory, 0.28f), 1.f * S);
		Seg(B1, B2, A(Ivory, 0.28f), 1.f * S);

		// Hatching beyond the last cell, and a notch either side of the core.
		const FCell Last = Cell(Cells - 1);
		for (int32 K = 0; K < 4; ++K)
		{
			const FVector2D H0P = P(Side, Last.X1 + Slant + 16.f + K * 5.f, TipY - 4.f * S);
			const FVector2D H1P = P(Side, Last.X1 + Slant + 20.f + K * 5.f, TipY + 4.f * S);
			Seg(H0P, H1P, A(Ivory, 0.25f), 1.f * S);
		}
		Poly({ P(Side, 46.f, CY - 4.f * S), P(Side, 52.f, CY), P(Side, 46.f, CY + 4.f * S) }, A(FrameColor, FMath::Min(1.f, FrameAlpha + 0.3f)));

		// Ticks under the band: amber at each quarter, fine white per cell.
		for (int32 I = 0; I < Cells; ++I)
		{
			const FCell C = Cell(I);
			const bool bQuarter = I == 2 || I == 5 || I == 8;
			const FVector2D T0 = P(Side, C.X0 + CellW * 0.5f, (C.Bot + 4.f) * S);
			Seg(T0, T0 + FVector2D(0.f, (bQuarter ? 5.f : 2.f) * S), bQuarter ? A(Amber, 0.85f) : A(Ivory, 0.3f), (bQuarter ? 1.6f : 1.f) * S);
		}

		// Fill rail: a hairline under the cells that tracks the shield.
		if (Fraction > 0.f)
		{
			const FCell CI = Cell(0);
			const FCell CO = Cell(Cells - 1);
			const float Span = CO.X1 - CI.X0;
			const FVector2D R0 = P(Side, CI.X0, (CI.Bot + 2.f) * S);
			const FVector2D R1 = P(Side, CI.X0 + Span * Fraction, FMath::Lerp(CI.Bot, CO.Bot, Fraction) * S + 2.f * S);
			Seg(R0, R1, A(bLow ? Amber : Ivory, 0.55f), 1.2f * S);
		}
	}

	// Cells.
	const float Filled = Fraction * Cells;
	const float Ghost = CrownGhost * Cells;
	const float GhostFade = FMath::Clamp((CrownGhostHoldUntil + 0.6f - Now) / 0.6f, 0.35f, 1.f);
	const FLinearColor FillColor = bLow ? Amber : Ivory;
	const float Sweep = FMath::Fmod(Now * 1.6f, 1.f) * Cells;
	FVector2D Q[4];
	for (const float Side : { -1.f, 1.f })
	{
		for (int32 I = 0; I < Cells; ++I)
		{
			CellSpan(Side, I, 0.f, 1.f, 0.f, 1.f, Q);
			PolyN(Q, 4, bEmpty ? A(Hot, 0.1f + 0.12f * Pulse) : A(Socket, 0.92f));
			Outline(Q, 4, bEmpty ? A(Hot, 0.35f + 0.3f * Pulse) : A(Ivory, 0.16f), 1.f * S);

			const float CellFill = FMath::Clamp(Filled - I, 0.f, 1.f);
			const float CellGhost = FMath::Clamp(Ghost - I, 0.f, 1.f);
			if (CellGhost > CellFill)
			{
				CellSpan(Side, I, CellFill, CellGhost, 0.f, 1.f, Q);
				PolyN(Q, 4, A(Amber, 0.55f * GhostFade));
			}
			if (CellFill > 0.f)
			{
				FLinearColor C = FillColor;
				if (bRecharging)
				{
					C = FMath::Lerp(C, HiWhite, FMath::Max(0.f, 1.f - FMath::Abs(I - Sweep) / 1.5f));
				}
				CellSpan(Side, I, 0.f, CellFill, 0.f, 1.f, Q);
				PolyN(Q, 4, A(C, 0.95f));
				CellSpan(Side, I, 0.f, CellFill, 0.f, 0.28f, Q);
				PolyN(Q, 4, A(HiWhite, 0.85f));
				CellSpan(Side, I, 0.f, CellFill, 0.78f, 1.f, Q);
				PolyN(Q, 4, A(bLow ? FLinearColor(0.75f, 0.45f, 0.12f) : LoShade, 0.9f));
				if (bRecharging && CellFill < 1.f)
				{
					CellSpan(Side, I, FMath::Max(0.f, CellFill - 0.25f), CellFill, 0.f, 1.f, Q);
					PolyN(Q, 4, A(HiWhite, 0.6f + 0.4f * Pulse));
				}
			}
		}
	}

	// Glow behind the lit wings (drawn after the cells: additive, so it brightens them and the air around them).
	if (Fraction > 0.f)
	{
		const float Len = (Filled * (CellW + CellGap)) * S;
		const FLinearColor G = A(bLow ? Amber : Ivory, bRecharging ? 0.14f : 0.07f);
		Glow(CX + Inner * S - 8.f * S, CY - 16.f * S, Len + 16.f * S, 30.f * S, G);
		Glow(CX - Inner * S - Len - 8.f * S, CY - 16.f * S, Len + 16.f * S, 30.f * S, G);
	}

	// Overshield: thin gold cells riding on top of the band.
	if (Shield->GetOvershield() > 0.f && Shield->GetMaxOvershield() > 0.f)
	{
		const float Over = FMath::Clamp(Shield->GetOvershield() / Shield->GetMaxOvershield(), 0.f, 1.f) * Cells;
		for (const float Side : { -1.f, 1.f })
		{
			for (int32 I = 0; I < Cells; ++I)
			{
				const float F = FMath::Clamp(Over - I, 0.f, 1.f);
				if (F <= 0.f)
				{
					continue;
				}
				const FCell C = Cell(I);
				const float XB = C.X0 + (C.X1 - C.X0) * F;
				Poly({ P(Side, C.X0 + Slant + 1.f, (C.Top - 7.f) * S), P(Side, XB + Slant + 1.f, (C.Top - 7.f) * S),
					P(Side, XB + Slant, (C.Top - 3.f) * S), P(Side, C.X0 + Slant, (C.Top - 3.f) * S) }, A(OverGold, 0.95f));
			}
		}
		const float OverLen = (Over * (CellW + CellGap) + Inner) * S;
		Glow(CX - OverLen, (Top - 14.f) * S, OverLen * 2.f, 10.f * S, A(OverGold, 0.25f));
	}

	// Core: a faceted keystone with a twin-chevron crest.
	{
		const float HW = CoreW * 0.5f * S;
		const float HH = CoreH * 0.5f * S;
		const FVector2D Core[6] = { { CX - HW, CY }, { CX - HW + 12.f * S, CY - HH }, { CX + HW - 12.f * S, CY - HH },
			{ CX + HW, CY }, { CX + HW - 12.f * S, CY + HH }, { CX - HW + 12.f * S, CY + HH } };
		PolyN(Core, 6, FLinearColor(0.016f, 0.024f, 0.03f, 0.9f));
		Outline(Core, 6, A(FrameColor, FMath::Min(1.f, FrameAlpha + 0.3f)), 1.5f * S);
		const FVector2D CoreIn[6] = { { CX - HW + 8.f * S, CY }, { CX - HW + 16.f * S, CY - HH + 5.f * S }, { CX + HW - 16.f * S, CY - HH + 5.f * S },
			{ CX + HW - 8.f * S, CY }, { CX + HW - 16.f * S, CY + HH - 5.f * S }, { CX - HW + 16.f * S, CY + HH - 5.f * S } };
		Outline(CoreIn, 6, A(Ivory, 0.18f), 1.f * S);

		const FLinearColor Crest = bEmpty ? A(Hot, 0.5f + 0.5f * Pulse) : (bLow ? Amber : A(HiWhite, 0.95f));
		auto Chevron = [&](float HalfW, float Y, float Drop, float Thick, const FLinearColor& Color)
		{
			Poly({ { CX - HalfW * S, Y * S + CY }, { CX, (Y + Drop) * S + CY }, { CX, (Y + Drop + Thick) * S + CY }, { CX - HalfW * S, (Y + Thick) * S + CY } }, Color);
			Poly({ { CX, (Y + Drop) * S + CY }, { CX + HalfW * S, Y * S + CY }, { CX + HalfW * S, (Y + Thick) * S + CY }, { CX, (Y + Drop + Thick) * S + CY } }, Color);
		};
		Chevron(15.f, -7.f, 11.f, 5.f, Crest);
		Chevron(7.f, -9.f, 5.f, 3.f, bEmpty ? A(Hot, 0.3f) : A(Amber, 0.95f));
	}

	// Health: a V of pips under the core, Halo style only once hurt or the shield is down.
	const bool bShowHealth = bEmpty || Shield->GetHealth() < Shield->GetMaxHealth();
	if (bShowHealth)
	{
		constexpr int32 Pips = 8;
		const float Health = Shield->GetMaxHealth() > 0.f ? Shield->GetHealth() / Shield->GetMaxHealth() : 0.f;
		const float PipW = 13.f;
		const float PipGap = 4.f;
		const float Total = Pips * PipW + (Pips - 1) * PipGap;
		const float Y = Top + CoreH + 16.f;
		const FLinearColor HealthColor = Health < 0.35f ? Hot : Ivory;
		const float HW = (Total * 0.5f + 7.f) * S;
		Poly({ { CX - HW, (Y - 8.f) * S }, { CX + HW, (Y - 8.f) * S },
			{ CX + HW - 5.f * S, (Y + 9.f) * S }, { CX - HW + 5.f * S, (Y + 9.f) * S } }, A(Plate, 0.94f));
		for (int32 K = 0; K < Pips; ++K)
		{
			const float X = -Total * 0.5f + K * (PipW + PipGap);
			const float Off = -FMath::Abs(K - (Pips - 1) * 0.5f) * 1.3f;
			const bool bFull = Health > (K + 0.01f) / Pips;
			Poly({ { CX + (X + 3.f) * S, (Y + Off) * S }, { CX + (X + PipW + 3.f) * S, (Y + Off) * S },
				{ CX + (X + PipW) * S, (Y + Off + 6.f) * S }, { CX + X * S, (Y + Off + 6.f) * S } },
				bFull ? A(HealthColor, 0.95f) : FLinearColor(0.16f, 0.16f, 0.16f, 0.6f));
		}
	}

	// Overcharge Vent: a rail under the crown with the sweet spot and the sweeping marker.
	const float Marker = Shield->GetVentMarkerPosition();
	if (Marker >= 0.f && Tuning)
	{
		const float L = CX - OuterEnd * S;
		const float R = CX + OuterEnd * S;
		// Leave room for the health pips when recharging after a break.
		const float Y = (Top + CoreH + (bShowHealth ? 38.f : 20.f)) * S;
		Seg(L, Y, R, Y, A(Plate, 0.94f), 18.f * S);
		Seg(L, Y, R, Y, A(Ivory, 0.55f), 1.5f * S);
		const float SX = L + (R - L) * Tuning->VentSweetSpotStart;
		const float SW = (R - L) * Tuning->VentSweetSpotWidth;
		Poly({ { SX, Y - 5.f * S }, { SX + SW, Y - 5.f * S }, { SX + SW, Y + 5.f * S }, { SX, Y + 5.f * S } }, A(Amber, 0.9f));
		const float MX = L + (R - L) * Marker;
		Seg(MX, Y - 9.f * S, MX, Y + 9.f * S, Plate, 6.f * S);
		Poly({ { MX - 1.5f * S, Y - 9.f * S }, { MX + 1.5f * S, Y - 9.f * S }, { MX + 1.5f * S, Y + 9.f * S }, { MX - 1.5f * S, Y + 9.f * S } }, HiWhite);
		const float PromptX = SX + SW * 0.5f;
		Seg(PromptX - 80.f * S, Y + 21.f * S, PromptX + 80.f * S, Y + 21.f * S, A(Plate, 0.94f), 24.f * S);
		Text(FString::Printf(TEXT("[%s]  VENT"), *UShieldbreakInputSet::Get()->GetKeyName(TEXT("ReloadVent"), bGamepadLabels)),
			PromptX, Y + 13.f * S, Amber, GEngine->GetSmallFont(), S, true, false, 144.f * S);
	}
	if (Now - VentResultTime < 1.f)
	{
		Text(bVentSucceeded ? TEXT("VENT!") : TEXT("VENT FAILED"), CX, (Top + CoreH + 40.f) * S, bVentSucceeded ? OverGold : Hot, GEngine->GetMediumFont(), S, true);
	}

	// Shield pop: shards thrown off the core and a flash along the band (0.45 s).
	const float BreakTime = Shield->GetLastShieldBreakLocalTime();
	const float BreakAge = Now - BreakTime;
	if (BreakTime >= 0.f && BreakAge >= 0.f && BreakAge < 0.45f)
	{
		const float T = BreakAge / 0.45f;
		for (int32 K = 0; K < 16; ++K)
		{
			const float Side = (K % 2) ? 1.f : -1.f;
			const float R0 = FMath::Frac(FMath::Abs(FMath::Sin(K * 91.7f)) * 7.f);
			const float R1 = FMath::Frac(FMath::Abs(FMath::Sin((K + 3) * 91.7f)) * 7.f);
			const float R2 = FMath::Frac(FMath::Abs(FMath::Sin((K + 7) * 91.7f)) * 7.f);
			const float D = 40.f + T * (160.f + R0 * 260.f);
			const float X = CX + Side * D * S;
			const float Y = CY + ((R1 - 0.5f) * 18.f + T * T * 40.f) * S;
			const float Size = (4.f + R2 * 5.f) * S;
			Poly({ { X, Y - Size }, { X + Size * 0.8f, Y + Size * 0.6f }, { X - Size * 0.6f, Y + Size * 0.4f } }, A(Ivory, 0.9f * (1.f - T)));
		}
		Glow(CX - 380.f * S, CY - 8.f * S, 760.f * S, 16.f * S, A(HiWhite, 0.6f * (1.f - T)));
	}
	FlushTris();
}

// ---- Weapon panel ----

void AShieldbreakHUD::DrawWeaponPanel(AShieldbreakCharacter* Character)
{
	using namespace Crown;
	const float R = Canvas->ClipX - 44.f * S;
	const float B = Canvas->ClipY - 40.f * S;
	const float L = R - 356.f * S;
	const float T = B - 140.f * S;
	const FVector2D Shape[6] = { { L + 22.f * S, T }, { R, T }, { R, B - 18.f * S }, { R - 18.f * S, B }, { L, B }, { L, T + 22.f * S } };
	PolyN(Shape, 6, A(Plate, 0.9f));
	Outline(Shape, 6, A(Ivory, 0.22f), 1.f * S);
	Seg(L + 22.f * S, T, L + 110.f * S, T, A(Amber, 0.9f), 2.f * S);
	Seg(R - 1.f * S, B - 60.f * S, R - 1.f * S, B - 20.f * S, A(Amber, 0.9f), 2.f * S);

	UFont* Big = GEngine->GetLargeFont();
	UFont* Medium = GEngine->GetMediumFont();
	UFont* Small = GEngine->GetSmallFont();

	// Grenades: amber diamonds, hollow when spent.
	for (int32 K = 0; K < Character->GetMaxGrenades(); ++K)
	{
		const float X = L + (34.f + K * 20.f) * S;
		const float Y = B - 23.f * S;
		const FVector2D D[4] = { { X, Y - 7.f * S }, { X + 7.f * S, Y }, { X, Y + 7.f * S }, { X - 7.f * S, Y } };
		if (K < Character->GetGrenadeCount())
		{
			PolyN(D, 4, A(Amber, 0.95f));
		}
		else
		{
			Outline(D, 4, A(Amber, 0.4f), 1.f * S);
		}
	}

	const AShieldbreakWeapon* Weapon = Character->GetCurrentWeapon();
	if (Weapon)
	{
		const FShieldbreakWeaponStats& Stats = Weapon->GetStats();
		if (Stats.bUsesHeat)
		{
			// Heat: twelve slanted cells that warm from ivory to hot orange.
			const float Heat = FMath::Clamp(Weapon->GetHeat(), 0.f, 1.f);
			for (int32 K = 0; K < 12; ++K)
			{
				const float X = L + (26.f + K * 13.f) * S;
				const float Y = T + 44.f * S;
				const bool bLit = Heat > (K + 0.5f) / 12.f;
				const FLinearColor C = Weapon->IsOverheated() ? Hot : FMath::Lerp(Ivory, Hot, static_cast<float>(K) / 11.f);
				Poly({ { X + 4.f * S, Y }, { X + 15.f * S, Y }, { X + 11.f * S, Y + 16.f * S }, { X, Y + 16.f * S } }, bLit ? A(C, 0.95f) : FLinearColor(1.f, 1.f, 1.f, 0.1f));
			}
		}
		else
		{
			// One tick per round, spent ones hollow; two rows past 18.
			const int32 MagSize = FMath::Clamp(Stats.MagazineSize, 1, 60);
			const int32 PerRow = MagSize > 18 ? FMath::DivideAndRoundUp(MagSize, 2) : MagSize;
			const float TickStep = FMath::Min(7.f, 150.f / PerRow);
			const float TickW = TickStep * 0.55f;
			for (int32 K = 0; K < MagSize; ++K)
			{
				const int32 Row = K / PerRow;
				const float X = L + (26.f + (K % PerRow) * TickStep + Row * 3.f) * S;
				const float Y = T + (40.f + Row * 14.f) * S;
				const bool bLive = K < Weapon->GetAmmoInMagazine();
				Poly({ { X + 2.f * S, Y }, { X + (TickW + 2.f) * S, Y }, { X + TickW * S, Y + 10.f * S }, { X, Y + 10.f * S } },
					bLive ? A(Ivory, 0.9f) : FLinearColor(1.f, 1.f, 1.f, 0.12f));
			}
		}
		const float Reload = Weapon->GetReloadProgress();
		if (Reload >= 0.f)
		{
			Poly({ { L + 26.f * S, T + 72.f * S }, { L + (26.f + 150.f * Reload) * S, T + 72.f * S },
				{ L + (26.f + 150.f * Reload) * S, T + 75.f * S }, { L + 26.f * S, T + 75.f * S } }, A(Amber, 0.95f));
		}
		// Keep the divider inside the ammo row, clear of the swap label below.
		if (!Stats.bUsesHeat)
		{
			Seg(R - 98.f * S, T + 78.f * S, R - 82.f * S, T + 42.f * S, A(Ivory, 0.5f), 1.5f * S);
		}
		FlushTris();

		Text(Stats.DisplayName.ToString().ToUpper(), L + 26.f * S, T + 14.f * S, A(Ivory, 0.85f), Small, S * 1.05f);
		if (Stats.bUsesHeat)
		{
			Text(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Weapon->GetHeat() * 100.f)), R - 18.f * S, T + 30.f * S,
				Weapon->IsOverheated() ? Hot : HiWhite, Big, S * 2.4f, false, true, 138.f * S);
			if (Weapon->IsOverheated())
			{
				Text(TEXT("OVERHEATED"), Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f + 40.f * S, Hot, Small, S, true);
			}
		}
		else
		{
			const int32 Mag = Weapon->GetAmmoInMagazine();
			Text(FString::Printf(TEXT("%02d"), Mag), R - 110.f * S, T + 30.f * S, Mag == 0 ? Hot : HiWhite, Big, S * 2.8f, false, true, 58.f * S);
			Text(FString::FromInt(Weapon->GetReserveAmmo()), R - 18.f * S, T + 52.f * S, A(Ivory, 0.85f), Medium, S * 1.6f, false, true, 56.f * S);
		}
		if (Reload >= 0.f)
		{
			Text(TEXT("RELOADING"), Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f + 40.f * S, Amber, Small, S, true);
		}
		else if (!Stats.bUsesHeat && Weapon->GetAmmoInMagazine() == 0)
		{
			Text(Weapon->GetReserveAmmo() > 0 ? FString::Printf(TEXT("RELOAD [%s]"), *UShieldbreakInputSet::Get()->GetKeyName(TEXT("ReloadVent"), bGamepadLabels)) : FString(TEXT("NO AMMO")),
				Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f + 40.f * S, Hot, Small, S, true);
		}
	}
	FlushTris();

	if (const AShieldbreakWeapon* Holstered = Character->GetHolsteredWeapon())
	{
		const float SwapLeft = L + (34.f + Character->GetMaxGrenades() * 20.f) * S;
		const float SwapRight = R - 18.f * S;
		Text(FString::Printf(TEXT("[%s]  %s"), *UShieldbreakInputSet::Get()->GetKeyName(TEXT("SwapWeapon"), bGamepadLabels), *Holstered->GetStats().DisplayName.ToString().ToUpper()),
			SwapRight, B - 31.f * S, A(Ivory, 0.9f), Small, S, false, true, SwapRight - SwapLeft);
	}
}

// ---- Motion tracker ----

void AShieldbreakHUD::DrawTrackerDisc(AShieldbreakCharacter* Character)
{
	using namespace Crown;
	const float Radius = 96.f * S;
	const float CX = 44.f * S + Radius;
	const float CY = Canvas->ClipY - 44.f * S - Radius;
	constexpr int32 Segments = 48;

	// Disc: one triangle fan (the old disc was ~400 thick lines).
	for (int32 K = 0; K < Segments; ++K)
	{
		const float A0 = 2.f * PI * K / Segments;
		const float A1 = 2.f * PI * (K + 1) / Segments;
		AddTri(FVector2D(CX, CY), FVector2D(CX + Radius * FMath::Cos(A0), CY + Radius * FMath::Sin(A0)),
			FVector2D(CX + Radius * FMath::Cos(A1), CY + Radius * FMath::Sin(A1)), A(Plate, 0.55f));
	}
	auto Ring = [&](float RR, float FromDeg, float ToDeg, const FLinearColor& C, float Thick, int32 N)
	{
		for (int32 K = 0; K < N; ++K)
		{
			const float A0 = FMath::DegreesToRadians(FMath::Lerp(FromDeg, ToDeg, static_cast<float>(K) / N));
			const float A1 = FMath::DegreesToRadians(FMath::Lerp(FromDeg, ToDeg, static_cast<float>(K + 1) / N));
			Seg(CX + RR * FMath::Cos(A0), CY + RR * FMath::Sin(A0), CX + RR * FMath::Cos(A1), CY + RR * FMath::Sin(A1), C, Thick);
		}
	};
	Ring(Radius, 0.f, 360.f, A(Ivory, 0.45f), 1.5f * S, 48);
	Ring(Radius * 0.5f, 0.f, 360.f, A(Ivory, 0.14f), 1.f * S, 32);
	Ring(Radius + 6.f * S, -90.f - 28.f, -90.f + 28.f, A(Ivory, 0.3f), 1.f * S, 8);
	Ring(Radius + 6.f * S, 90.f - 14.f, 90.f + 14.f, A(Ivory, 0.3f), 1.f * S, 4);
	for (int32 K = 0; K < 36; ++K)
	{
		const float Ang = 2.f * PI * K / 36.f;
		const bool bMajor = K % 9 == 0;
		const float Len = (bMajor ? 8.f : 3.f) * S;
		Seg(CX + FMath::Cos(Ang) * (Radius - Len), CY + FMath::Sin(Ang) * (Radius - Len), CX + FMath::Cos(Ang) * Radius, CY + FMath::Sin(Ang) * Radius,
			A(Ivory, bMajor ? 0.5f : 0.2f), 1.f * S);
	}
	Poly({ { CX, CY - Radius - 2.f * S }, { CX - 6.f * S, CY - Radius - 10.f * S }, { CX + 6.f * S, CY - Radius - 10.f * S } }, A(Amber, 0.95f));

	const float PulseT = FMath::Fmod(LocalTime(), 1.5f) / 1.5f;
	Ring(Radius * PulseT, 0.f, 360.f, A(Ivory, 0.3f * (1.f - PulseT)), 2.f * S, 40);
	Poly({ { CX, CY - 8.f * S }, { CX + 6.f * S, CY + 6.f * S }, { CX, CY + 2.f * S }, { CX - 6.f * S, CY + 6.f * S } }, A(HiWhite, 0.95f));

	const float ViewYaw = PlayerOwner ? PlayerOwner->GetControlRotation().Yaw : Character->GetActorRotation().Yaw;
	const FRotator ToView(0.f, -ViewYaw, 0.f);
	const FVector MyLocation = Character->GetActorLocation();
	for (TActorIterator<AShieldbreakCharacter> It(GetWorld()); It; ++It)
	{
		const AShieldbreakCharacter* Other = *It;
		if (Other == Character || !Other->IsAlive())
		{
			continue;
		}
		const FVector Delta = Other->GetActorLocation() - MyLocation;
		if (Delta.Size2D() > MotionTrackerRange)
		{
			continue;
		}
		const bool bAlly = ShieldbreakTeams::AreTeammates(Other, Character);
		const FVector OtherVelocity = Other->GetVelocity();
		if (!bAlly && OtherVelocity.Size2D() < MotionTrackerSpeedThreshold && FMath::Abs(OtherVelocity.Z) < 150.f)
		{
			continue;
		}
		const FVector Local = ToView.RotateVector(FVector(Delta.X, Delta.Y, 0.f));
		const float PX = CX + static_cast<float>(Local.Y) / MotionTrackerRange * Radius;
		const float PY = CY - static_cast<float>(Local.X) / MotionTrackerRange * Radius;
		const float Size = (FMath::Abs(Delta.Z) > 250.f ? 4.f : 6.f) * S;
		const FLinearColor C = bAlly ? Amber : Hostile;
		Glow(PX - Size * 1.6f, PY - Size * 1.6f, Size * 3.2f, Size * 3.2f, A(C, 0.6f));
		Poly({ { PX, PY - Size }, { PX + Size, PY }, { PX, PY + Size }, { PX - Size, PY } }, C);
	}
	FlushTris();
	Text(TEXT("25M"), CX + Radius - 6.f * S, CY + Radius - 12.f * S, A(Ivory, 0.45f), GEngine->GetSmallFont(), S * 0.8f, false, true);
}

// ---- Scores and kill feed ----

void AShieldbreakHUD::DrawScorePlates(AShieldbreakGameState* GameState)
{
	using namespace Crown;
	UFont* Font = GEngine->GetSmallFont();
	const float R = Canvas->ClipX - 30.f * S;
	float Y = 28.f * S;
	const APlayerState* Mine = PlayerOwner ? PlayerOwner->PlayerState.Get() : nullptr;

	const TCHAR* ModeName = TEXT("SLAYER");
	switch (GameState->GetGameType())
	{
	case EShieldbreakGameType::CaptureTheFlag: ModeName = TEXT("CAPTURE THE FLAG"); break;
	case EShieldbreakGameType::KingOfTheHill: ModeName = TEXT("KING OF THE HILL"); break;
	case EShieldbreakGameType::Oddball: ModeName = TEXT("ODDBALL"); break;
	default: if (GameState->IsTeamGame()) { ModeName = TEXT("TEAM SLAYER"); } break;
	}
	Text(FString::Printf(TEXT("%s   %s   %d"), *GameState->GetMapId().ToString().ToUpper(), ModeName, GameState->GetScoreLimit()), R, Y, A(Ivory, 0.6f), Font, S * 0.9f, false, true);
	Y += 24.f * S;

	const float BW = 250.f * S;
	const float BH = 24.f * S;
	const float L = R - BW;
	auto DrawPlate = [&](float Fill, const FLinearColor& Tint, bool bMe, const FString& Label, int32 Score)
	{
		const FVector2D Shape[4] = { { L + 10.f * S, Y }, { R, Y }, { R - 10.f * S, Y + BH }, { L, Y + BH } };
		PolyN(Shape, 4, A(Plate, 0.94f));
		const float FW = (BW - 10.f * S) * FMath::Clamp(Fill, 0.f, 1.f);
		// A low rail keeps the text on a consistent background at every score.
		Poly({ { L + 1.f * S, Y + BH - 3.f * S }, { L + 1.f * S + FW, Y + BH - 3.f * S },
			{ L + FW, Y + BH }, { L, Y + BH } }, Tint);
		Outline(Shape, 4, bMe ? A(Amber, 0.9f) : A(Ivory, 0.25f), (bMe ? 1.5f : 1.f) * S);
		FlushTris();
		Text(Label, L + 18.f * S, Y + 3.f * S, Tint, Font, S, false, false, BW - 80.f * S);
		Text(FString::FromInt(Score), R - 16.f * S, Y + 3.f * S, HiWhite, Font, S, false, true);
		Y += 30.f * S;
	};

	if (GameState->IsTeamGame())
	{
		const uint8 MyTeam = ShieldbreakTeams::GetTeam(Mine);
		const uint8 First = MyTeam == ShieldbreakTeams::Black ? ShieldbreakTeams::Black : ShieldbreakTeams::White;
		const uint8 Second = First == ShieldbreakTeams::White ? ShieldbreakTeams::Black : ShieldbreakTeams::White;
		for (const uint8 Team : { First, Second })
		{
			const float Fill = static_cast<float>(GameState->GetTeamScore(Team)) / FMath::Max(1, GameState->GetScoreLimit());
			DrawPlate(Fill, ShieldbreakTeams::GetTeamUIColor(Team), Team == MyTeam, TeamLabel(Team), GameState->GetTeamScore(Team));
		}
		return;
	}

	// Free for all: the leader and you (or the runner-up when you lead).
	const TArray<APlayerState*> Sorted = GameState->GetSortedPlayers();
	int32 MyRank = INDEX_NONE;
	for (int32 Index = 0; Index < Sorted.Num(); ++Index)
	{
		if (Sorted[Index] == Mine)
		{
			MyRank = Index;
		}
	}
	TArray<int32, TInlineAllocator<2>> Rows;
	Rows.Add(0);
	Rows.Add(MyRank > 0 ? MyRank : 1);
	for (const int32 Index : Rows)
	{
		const AShieldbreakPlayerState* Entry = Sorted.IsValidIndex(Index) ? Cast<AShieldbreakPlayerState>(Sorted[Index]) : nullptr;
		if (!Entry)
		{
			continue;
		}
		const float Fill = static_cast<float>(Entry->GetKills()) / FMath::Max(1, GameState->GetScoreLimit());
		DrawPlate(Fill, Entry == Mine ? Ivory : LoShade, Entry == Mine, FString::Printf(TEXT("%d  %s"), Index + 1, *Entry->GetPlayerName().ToUpper()), Entry->GetKills());
	}
}

void AShieldbreakHUD::DrawKillFeedPlates(AShieldbreakGameState* GameState)
{
	using namespace Crown;
	const float Now = ServerTime();
	float Y = 28.f * S;
	UFont* Font = GEngine->GetSmallFont();
	const float X = 30.f * S;
	for (const FShieldbreakKillFeedEntry& Entry : GameState->GetKillFeed())
	{
		const float Age = Now - Entry.ServerTime;
		if (Age > 6.f)
		{
			continue;
		}
		const float Fade = FMath::Clamp((6.f - Age) / 0.6f, 0.f, 1.f);
		const float SlideIn = FMath::Clamp(Age / 0.15f, 0.f, 1.f);
		const bool bSuicide = Entry.KillerName == Entry.VictimName;
		FString Left;
		FString Right;
		if (Entry.bEvent)
		{
			Left = Entry.KillerName;
			Right = Entry.VictimName;
		}
		else if (bSuicide)
		{
			Right = Entry.VictimName + TEXT("  died");
		}
		else
		{
			Left = Entry.KillerName;
			Right = Entry.VictimName;
		}
		float LW = 0.f;
		float RW = 0.f;
		float H = 0.f;
		if (!Left.IsEmpty())
		{
			Canvas->TextSize(Font, Left, LW, H, S, S);
		}
		Canvas->TextSize(Font, Right, RW, H, S, S);
		const float Arrow = (!Left.IsEmpty() && !Entry.bEvent) ? 26.f * S : (Left.IsEmpty() ? 0.f : 8.f * S);
		const float W = 24.f * S + LW + Arrow + RW;
		const float X0 = X - (1.f - SlideIn) * 30.f * S;
		Poly({ { X0, Y }, { X0 + W + 8.f * S, Y }, { X0 + W, Y + 22.f * S }, { X0, Y + 22.f * S } }, A(Plate, 0.92f * Fade));
		Seg(X0 + 1.f * S, Y, X0 + 1.f * S, Y + 22.f * S, A(Amber, 0.9f * Fade), 2.f * S);
		if (!Left.IsEmpty() && !Entry.bEvent)
		{
			const float AX = X0 + 12.f * S + LW + 9.f * S;
			Poly({ { AX, Y + 7.f * S }, { AX + 7.f * S, Y + 11.f * S }, { AX, Y + 15.f * S } }, A(Amber, 0.9f * Fade));
		}
		FlushTris();
		if (!Left.IsEmpty())
		{
			Text(Left, X0 + 12.f * S, Y + 3.f * S, A(FeedTint(Entry.KillerColor), Fade), Font, S);
		}
		const FLinearColor RightColor = Entry.bEvent && !Left.IsEmpty() ? A(Ivory, 0.7f * Fade) : A(FeedTint(Entry.bEvent ? Entry.KillerColor : Entry.VictimColor), 0.95f * Fade);
		Text(Right, X0 + 12.f * S + LW + Arrow, Y + 3.f * S, RightColor, Font, S);
		Y += 27.f * S;
	}
}
