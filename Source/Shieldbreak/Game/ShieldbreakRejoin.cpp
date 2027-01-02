#include "Game/ShieldbreakRejoin.h"

FString ShieldbreakRejoin::SanitizeKey(const FString& Key)
{
	if (Key.Len() < MinKeyLength || Key.Len() > MaxKeyLength)
	{
		return FString();
	}
	for (const TCHAR C : Key)
	{
		if (!((C >= 'A' && C <= 'Z') || (C >= 'a' && C <= 'z') || (C >= '0' && C <= '9') || C == '-' || C == '_'))
		{
			return FString();
		}
	}
	return Key;
}

uint8 ShieldbreakRejoin::PickTeam(uint8 Preferred, const int32 (&Humans)[2], const int32 (&Bots)[2],
	const int32 (&Held)[2], int32 PerTeam)
{
	if (Preferred < 2)
	{
		return Humans[Preferred] < PerTeam ? Preferred : static_cast<uint8>(1 - Preferred);
	}

	const int32 Taken[2] = { Humans[0] + Held[0], Humans[1] + Held[1] };
	const bool bOpen[2] = { Taken[0] < PerTeam, Taken[1] < PerTeam };
	if (bOpen[0] != bOpen[1])
	{
		return static_cast<uint8>(bOpen[0] ? 0 : 1);
	}
	if (Taken[0] != Taken[1])
	{
		return static_cast<uint8>(Taken[0] < Taken[1] ? 0 : 1);
	}
	return static_cast<uint8>(Humans[1] + Bots[1] < Humans[0] + Bots[0] ? 1 : 0);
}

void FShieldbreakRejoinSlots::Reserve(FShieldbreakRejoinRecord Record, double Now, double WindowSeconds)
{
	Records.RemoveAll([&Record, Now](const FShieldbreakRejoinRecord& Old)
	{
		return Old.ExpiresAt <= Now || Old.Key.Equals(Record.Key, ESearchCase::CaseSensitive);
	});
	if (Record.Key.IsEmpty() || WindowSeconds <= 0.0)
	{
		return;
	}
	Record.ExpiresAt = Now + WindowSeconds;
	Records.Add(MoveTemp(Record));
}

bool FShieldbreakRejoinSlots::Claim(const FString& Key, double Now, FShieldbreakRejoinRecord& Out)
{
	const FShieldbreakRejoinRecord* Found = Find(Key, Now);
	if (!Found)
	{
		return false;
	}
	Out = *Found;
	Records.RemoveAll([&Out](const FShieldbreakRejoinRecord& Record) { return Record.Key.Equals(Out.Key, ESearchCase::CaseSensitive); });
	return true;
}

bool FShieldbreakRejoinSlots::Has(const FString& Key, double Now) const
{
	return Find(Key, Now) != nullptr;
}

const FShieldbreakRejoinRecord* FShieldbreakRejoinSlots::Find(const FString& Key, double Now) const
{
	return Records.FindByPredicate([&Key, Now](const FShieldbreakRejoinRecord& Record)
	{
		return Record.ExpiresAt > Now && Record.Key.Equals(Key, ESearchCase::CaseSensitive);
	});
}

int32 FShieldbreakRejoinSlots::Num(double Now) const
{
	int32 Count = 0;
	for (const FShieldbreakRejoinRecord& Record : Records)
	{
		Count += Record.ExpiresAt > Now ? 1 : 0;
	}
	return Count;
}

int32 FShieldbreakRejoinSlots::NumOnTeam(uint8 Team, double Now) const
{
	int32 Count = 0;
	for (const FShieldbreakRejoinRecord& Record : Records)
	{
		Count += Record.ExpiresAt > Now && Record.Team == Team ? 1 : 0;
	}
	return Count;
}

void FShieldbreakRejoinSlots::ResetStats()
{
	for (FShieldbreakRejoinRecord& Record : Records)
	{
		Record.Kills = 0;
		Record.Deaths = 0;
		Record.Medals = 0;
	}
}
