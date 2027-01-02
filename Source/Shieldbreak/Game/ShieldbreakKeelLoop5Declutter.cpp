#include "Game/ShieldbreakKeelLoop5Declutter.h"

#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

bool ShieldbreakKeelLoop5Declutter::IsOn(FName MapId)
{
	if (MapId != FName(TEXT("Keel")))
	{
		return false;
	}
	for (const TCHAR* Off : { TEXT("SBNoKeelLoop5Declutter"), TEXT("SBNoMapArt"), TEXT("SBNoKeelDepth"), TEXT("SBNoKeelShell"), TEXT("SBNoKeelAlienSlice") })
	{
		if (FParse::Param(FCommandLine::Get(), Off))
		{
			return false;
		}
	}
	return true;
}

TConstArrayView<double> ShieldbreakKeelLoop5Declutter::TrussX(bool bDeclutter)
{
	// Tools/check_keel_loop5_declutter.py reads these two rows.
	// Bays: clear of the deck pillars (|x| 1726 to 2474 with their dressing), and far enough from the bulkheads to leave the
	// Figurehead and the painted numbers in view from the decks.
	static const double Bays[] = { -3200.0, -1600.0, 1600.0, 3200.0 };
	static const double Loop4[] = { -3500.0, -1800.0, -1000.0, 1000.0, 1800.0, 3500.0 };
	return bDeclutter ? TConstArrayView<double>(Bays) : TConstArrayView<double>(Loop4);
}

bool ShieldbreakKeelLoop5Declutter::KeepsTornRib(double X)
{
	// The outer pair crowds the Breach columns. The middle one carries the Tourniquet.
	return FMath::Abs(X) < 2000.0;
}

bool ShieldbreakKeelLoop5Declutter::KeepsArtifact(const TCHAR* Name, const FTransform& Where)
{
	// Winches belong over the Breach's loading docks. The Galleries have the reactor crown and the Choir.
	return FCString::Strcmp(Name, TEXT("MooringWinch")) != 0 || Where.GetLocation().Y > 0.0;
}

bool ShieldbreakKeelLoop5Declutter::KeepsLoop3Piece(const TCHAR* Name, const FTransform& Where)
{
	if (FCString::Strcmp(Name, TEXT("SoundingLine")) == 0 || FCString::Strcmp(Name, TEXT("Loom")) == 0)
	{
		return false;
	}
	// One pair beside each Figurehead. The flank doors already have their portals.
	return FCString::Strcmp(Name, TEXT("Fairlead")) != 0 || FMath::Abs(Where.GetLocation().X) > 3000.0;
}

bool ShieldbreakKeelLoop5Declutter::HidesLampPanel(const FVector& At, bool bArtifacts)
{
	const double X = FMath::Abs(At.X);
	if (X < 400.0 && FMath::Abs(At.Y + 2400.0) < 350.0)
	{
		return true;   // inside the reactor crown's ring
	}
	return bArtifacts && ((X < 350.0 && FMath::Abs(At.Y) < 350.0)                          // the Keelstone's eye
		|| (FMath::Abs(X - 2080.0) < 250.0 && FMath::Abs(At.Y) < 350.0)                     // over each Semaphore
		|| (FMath::Abs(At.X + 240.0) < 300.0 && FMath::Abs(At.Y - 2400.0) < 350.0));        // beside the Tourniquet's hinge
}
