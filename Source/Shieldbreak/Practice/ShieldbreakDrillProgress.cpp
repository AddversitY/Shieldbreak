#include "Practice/ShieldbreakDrillProgress.h"

#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Practice/ShieldbreakDrillCatalog.h"

namespace ShieldbreakDrillProgressPrivate
{
	struct FState
	{
		TMap<FName, FDrillRecord> Records;
		FName LastDrill;
		bool bLoaded = false;
	};

	FString Key(FName DrillId, const TCHAR* Field)
	{
		return DrillId.ToString() + TEXT(".") + Field;
	}

	// Whole numbers go through strings: GetString / SetString are the calls the key bindings already use.
	int32 ReadInt(const TCHAR* Section, const FString& Name)
	{
		FString Value;
		return GConfig->GetString(Section, *Name, Value, GGameUserSettingsIni) ? FMath::Max(0, FCString::Atoi(*Value)) : 0;
	}

	void WriteInt(const TCHAR* Section, const FString& Name, int32 Value)
	{
		GConfig->SetString(Section, *Name, *FString::FromInt(Value), GGameUserSettingsIni);
	}

	FState& State()
	{
		static FState Cached;
		if (Cached.bLoaded || !GConfig)
		{
			return Cached;
		}
		Cached.bLoaded = true;
		Cached.Records.Reset();
		Cached.LastDrill = FName();

		const TCHAR* Section = ShieldbreakDrillProgress::GetSection();
		// No version, or one this build does not know: start fresh and leave the file alone until something is recorded.
		if (ReadInt(Section, TEXT("Version")) != ShieldbreakDrillProgress::SchemaVersion)
		{
			return Cached;
		}
		FString Last;
		if (GConfig->GetString(Section, TEXT("LastDrill"), Last, GGameUserSettingsIni) && ShieldbreakDrillCatalog::Find(FName(*Last)))
		{
			Cached.LastDrill = FName(*Last);
		}
		for (const FDrillDefinition& Drill : ShieldbreakDrillCatalog::All())
		{
			FDrillRecord Record;
			Record.BestScore = FMath::Min(ReadInt(Section, Key(Drill.Id, TEXT("BestScore"))), ShieldbreakDrillCatalog::MaxScore);
			Record.Stars = FMath::Min(ReadInt(Section, Key(Drill.Id, TEXT("Stars"))), 3);
			Record.Passes = ReadInt(Section, Key(Drill.Id, TEXT("Passes")));
			Record.Attempts = ReadInt(Section, Key(Drill.Id, TEXT("Attempts")));
			GConfig->GetFloat(Section, *Key(Drill.Id, TEXT("BestTime")), Record.BestTime, GGameUserSettingsIni);
			Record.BestTime = FMath::Max(0.f, Record.BestTime);
			GConfig->GetBool(Section, *Key(Drill.Id, TEXT("Skipped")), Record.bSkipped, GGameUserSettingsIni);
			if (Record.HasActivity())
			{
				Cached.Records.Add(Drill.Id, Record);
			}
		}
		return Cached;
	}

	void Save()
	{
		if (!GConfig)
		{
			return;
		}
		const FState& Current = State();
		const TCHAR* Section = ShieldbreakDrillProgress::GetSection();
		// Rewritten whole, so keys left by another schema version do not linger.
		GConfig->EmptySection(Section, GGameUserSettingsIni);
		WriteInt(Section, TEXT("Version"), ShieldbreakDrillProgress::SchemaVersion);
		GConfig->SetString(Section, TEXT("LastDrill"), *Current.LastDrill.ToString(), GGameUserSettingsIni);
		WriteInt(Section, TEXT("TotalStars"), ShieldbreakDrillProgress::GetTotalStars());
		for (const FDrillDefinition& Drill : ShieldbreakDrillCatalog::All())
		{
			const FDrillRecord* Record = Current.Records.Find(Drill.Id);
			if (!Record || !Record->HasActivity())
			{
				continue;
			}
			WriteInt(Section, Key(Drill.Id, TEXT("BestScore")), Record->BestScore);
			GConfig->SetFloat(Section, *Key(Drill.Id, TEXT("BestTime")), Record->BestTime, GGameUserSettingsIni);
			WriteInt(Section, Key(Drill.Id, TEXT("Stars")), Record->Stars);
			WriteInt(Section, Key(Drill.Id, TEXT("Passes")), Record->Passes);
			WriteInt(Section, Key(Drill.Id, TEXT("Attempts")), Record->Attempts);
			GConfig->SetBool(Section, *Key(Drill.Id, TEXT("Skipped")), Record->bSkipped, GGameUserSettingsIni);
		}
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

const TCHAR* ShieldbreakDrillProgress::GetSection()
{
	static const bool bSelfTest = FParse::Param(FCommandLine::Get(), TEXT("SBSelfTest"));
	return bSelfTest ? TEXT("Shieldbreak.DrillsSelfTest") : TEXT("Shieldbreak.Drills");
}

FDrillRecord ShieldbreakDrillProgress::Get(FName DrillId)
{
	const FDrillRecord* Record = ShieldbreakDrillProgressPrivate::State().Records.Find(DrillId);
	return Record ? *Record : FDrillRecord();
}

FDrillRecordOutcome ShieldbreakDrillProgress::RecordResult(FName DrillId, const FDrillRunResult& Result)
{
	FDrillRecordOutcome Outcome;
	if (!ShieldbreakDrillCatalog::Find(DrillId))
	{
		return Outcome;
	}
	ShieldbreakDrillProgressPrivate::FState& Current = ShieldbreakDrillProgressPrivate::State();
	FDrillRecord& Record = Current.Records.FindOrAdd(DrillId);
	Outcome.bHadPreviousBest = Record.Attempts > 0;
	Outcome.PreviousBestScore = Record.BestScore;

	if (Result.bSkipped)
	{
		Record.bSkipped = true;
	}
	else
	{
		++Record.Attempts;
		Record.BestScore = FMath::Max(Record.BestScore, Result.Score);
		if (Result.bPassed)
		{
			++Record.Passes;
			Record.Stars = FMath::Max(Record.Stars, FMath::Clamp(Result.Stars, 0, 3));
			Record.BestTime = Record.BestTime > 0.f ? FMath::Min(Record.BestTime, Result.TimeSeconds) : Result.TimeSeconds;
		}
	}
	Current.LastDrill = DrillId;
	Outcome.BestScore = Record.BestScore;
	ShieldbreakDrillProgressPrivate::Save();
	return Outcome;
}

bool ShieldbreakDrillProgress::IsUnlocked(FName DrillId)
{
	const FDrillDefinition* Drill = ShieldbreakDrillCatalog::Find(DrillId);
	if (!Drill)
	{
		return false;
	}
	if (Drill->Prerequisite.IsNone())
	{
		return true;
	}
	const FDrillRecord Previous = Get(Drill->Prerequisite);
	return Previous.Passes > 0 || Previous.bSkipped;
}

int32 ShieldbreakDrillProgress::GetPassedCount()
{
	int32 Count = 0;
	for (const TPair<FName, FDrillRecord>& Entry : ShieldbreakDrillProgressPrivate::State().Records)
	{
		Count += Entry.Value.Passes > 0 ? 1 : 0;
	}
	return Count;
}

int32 ShieldbreakDrillProgress::GetTotalStars()
{
	int32 Total = 0;
	for (const TPair<FName, FDrillRecord>& Entry : ShieldbreakDrillProgressPrivate::State().Records)
	{
		Total += Entry.Value.Stars;
	}
	return Total;
}

bool ShieldbreakDrillProgress::HasAnyProgress()
{
	for (const TPair<FName, FDrillRecord>& Entry : ShieldbreakDrillProgressPrivate::State().Records)
	{
		if (Entry.Value.HasActivity())
		{
			return true;
		}
	}
	return false;
}

FName ShieldbreakDrillProgress::GetLastDrill()
{
	return ShieldbreakDrillProgressPrivate::State().LastDrill;
}

FName ShieldbreakDrillProgress::GetContinueDrill()
{
	const TArray<FDrillDefinition>& Drills = ShieldbreakDrillCatalog::All();
	for (const FDrillDefinition& Drill : Drills)
	{
		if (Drill.bLive && IsUnlocked(Drill.Id) && Get(Drill.Id).Passes == 0)
		{
			return Drill.Id;
		}
	}
	const FName Last = GetLastDrill();
	return !Last.IsNone() || Drills.Num() == 0 ? Last : Drills[0].Id;
}

void ShieldbreakDrillProgress::Reset()
{
	ShieldbreakDrillProgressPrivate::FState& Current = ShieldbreakDrillProgressPrivate::State();
	Current.Records.Reset();
	Current.LastDrill = FName();
	if (GConfig)
	{
		GConfig->EmptySection(GetSection(), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

void ShieldbreakDrillProgress::Reload()
{
	ShieldbreakDrillProgressPrivate::State().bLoaded = false;
}
