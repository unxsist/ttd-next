#include "WbTune.h"
#include "WbCommon.h"

#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY(LogWb);

namespace Wb
{
	const FString& OutDir()
	{
		static FString Dir;
		if (Dir.IsEmpty())
		{
			if (!FParse::Value(FCommandLine::Get(), TEXT("wbout="), Dir) || Dir.IsEmpty())
			{
				Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Run"));
			}
			IFileManager::Get().MakeDirectory(*Dir, true);
		}
		return Dir;
	}

	FString& ShotListOverride()
	{
		static FString Path;
		return Path;
	}

	FString DataDir()
	{
		return FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Data"));
	}
}

FWbTune& FWbTune::Get()
{
	static FWbTune* Instance = nullptr;
	if (!Instance)
	{
		Instance = new FWbTune();
		Instance->LoadFile(Wb::DataDir() / TEXT("tune.txt"));
		// A map of another year brings that year's look (the same sun through other air): tune_2050.txt for <name>_2050.
		FString MapName;
		if (FParse::Value(FCommandLine::Get(), TEXT("map="), MapName) && MapName.EndsWith(TEXT("_2050")))
		{
			Instance->LoadFile(Wb::DataDir() / TEXT("tune_2050.txt"));
		}
		FString Path;
		if (FParse::Value(FCommandLine::Get(), TEXT("tune="), Path))
		{
			Instance->LoadFile(Path);
		}
	}
	return *Instance;
}

float FWbTune::F(const TCHAR* Key, float Default) const
{
	const FName Name(Key);
	float Result = Default;
	{
		FReadScopeLock Read(ValuesLock);
		if (const FVector4f* V = Values.Find(Name)) { Result = V->X; }
	}
	FScopeLock Lock(&SeenLock);
	Seen.Add(Name, FVector4f(Result, 0, 0, -1.0f));
	return Result;
}

FLinearColor FWbTune::C(const TCHAR* Key, const FLinearColor& Default) const
{
	const FName Name(Key);
	FLinearColor Result = Default;
	{
		FReadScopeLock Read(ValuesLock);
		if (const FVector4f* V = Values.Find(Name)) { Result = FLinearColor(V->X, V->Y, V->Z, V->W); }
	}
	FScopeLock Lock(&SeenLock);
	Seen.Add(Name, FVector4f(Result.R, Result.G, Result.B, Result.A));
	return Result;
}

void FWbTune::ForEachPrefixedText(const TCHAR* Prefix, TFunctionRef<void(const FString& Name, const FString& Text)> Fn) const
{
	TArray<TPair<FString, FString>> Found;
	{
		FReadScopeLock Read(ValuesLock);
		for (const auto& Pair : Texts)
		{
			const FString Key = Pair.Key.ToString();
			if (Key.StartsWith(Prefix)) { Found.Emplace(Key.RightChop(FCString::Strlen(Prefix)), Pair.Value); }
		}
	}
	for (const TPair<FString, FString>& F : Found) { Fn(F.Key, F.Value); }
}

bool FWbTune::Text(const TCHAR* Key, FString& Out) const
{
	FReadScopeLock Read(ValuesLock);
	if (const FString* T = Texts.Find(FName(Key))) { Out = *T; return true; }
	return false;
}

void FWbTune::ForEachPrefixed(const TCHAR* Prefix, TFunctionRef<void(const FString&, float)> Fn) const
{
	// Gathered under the lock, handed out after it: a callback may set a value.
	TArray<TPair<FString, float>> Found;
	{
		FReadScopeLock Read(ValuesLock);
		for (const auto& Pair : Values)
		{
			const FString Key = Pair.Key.ToString();
			if (Key.StartsWith(Prefix)) { Found.Emplace(Key.RightChop(FCString::Strlen(Prefix)), Pair.Value.X); }
		}
	}
	for (const TPair<FString, float>& F : Found) { Fn(F.Key, F.Value); }
}

void FWbTune::Set(const FString& Key, const FString& Value)
{
	TArray<FString> Parts;
	Value.Replace(TEXT(","), TEXT(" ")).ParseIntoArrayWS(Parts);
	if (Key.IsEmpty() || Parts.Num() == 0)
	{
		return;
	}
	FVector4f V(0, 0, 0, 1);
	V.X = FCString::Atof(*Parts[0]);
	if (Parts.Num() >= 3)
	{
		V.Y = FCString::Atof(*Parts[1]);
		V.Z = FCString::Atof(*Parts[2]);
		V.W = Parts.Num() >= 4 ? FCString::Atof(*Parts[3]) : 1.0f;
	}
	{
		FWriteScopeLock Write(ValuesLock);
		Values.Add(FName(*Key), V);
		Texts.Add(FName(*Key), Parts[0]);
	}
	++Revision;
}

void FWbTune::LoadFile(const FString& Path)
{
	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *Path))
	{
		return;
	}
	int32 Count = 0;
	for (FString Line : Lines)
	{
		int32 Hash;
		if (Line.FindChar(TEXT('#'), Hash))
		{
			Line.LeftInline(Hash);
		}
		FString Key, Value;
		if (Line.Split(TEXT("="), &Key, &Value))
		{
			Set(Key.TrimStartAndEnd(), Value.TrimStartAndEnd());
			++Count;
		}
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: tune %s: %d override(s)"), *Path, Count);
}

FString FWbTune::Dump() const
{
	TArray<FName> Keys;
	Seen.GetKeys(Keys);
	Keys.Sort([](const FName& A, const FName& B) { return A.LexicalLess(B); });
	FString Out;
	for (const FName& Key : Keys)
	{
		const FVector4f V = Seen[Key];
		Out += V.W < 0.0f ? FString::Printf(TEXT("%s = %g\n"), *Key.ToString(), V.X)
		                  : FString::Printf(TEXT("%s = %g, %g, %g\n"), *Key.ToString(), V.X, V.Y, V.Z);
	}
	return Out;
}

static FAutoConsoleCommand GWbSetCommand(
	TEXT("wb.Set"), TEXT("wb.Set <key> <value...>: override a look-tuning value live."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		if (Args.Num() >= 2)
		{
			FString Value;
			for (int32 i = 1; i < Args.Num(); ++i) { Value += Args[i] + TEXT(" "); }
			FWbTune::Get().Set(Args[0], Value);
		}
	}));
