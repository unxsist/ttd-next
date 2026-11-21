// The engine's steam as a Niagara system, built by code (art helper, step 1a): the lightweight (stateless) fountain
// template duplicated into /Game/Tiles/Fx/NS_Steam and its modules set by reflection, so the asset is made from text.
// Editor only:  wb.steamfx dump   (what the template holds)   wb.steamfx make   (writes NS_Steam)
#include "CoreMinimal.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "HAL/IConsoleManager.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/UObjectHash.h"

namespace
{
	const TCHAR* TemplatePath = TEXT("/Niagara/DefaultAssets/Templates/Systems/FountainLightweight.FountainLightweight");

	FString Describe(UObject* O, int32 Depth)
	{
		FString Out;
		for (TFieldIterator<FProperty> It(O->GetClass()); It; ++It)
		{
			FProperty* P = *It;
			if (P->GetOwnerClass() && P->GetOwnerClass()->GetName().StartsWith(TEXT("Object"))) { continue; }
			FString V;
			P->ExportTextItem_Direct(V, P->ContainerPtrToValuePtr<void>(O), nullptr, O, PPF_None);
			Out += FString::Printf(TEXT("%s   %s.%s = %s\n"), *FString::ChrN(Depth * 2, TEXT(' ')), *P->GetOwnerClass()->GetName(), *P->GetName(), *V.Left(3000));
		}
		return Out;
	}

	void Dump(UObject* Root)
	{
		TArray<UObject*> Objs;
		GetObjectsWithOuter(Root, Objs, true);
		UE_LOG(LogTemp, Display, TEXT("STEAMFX root %s: %d inner objects"), *Root->GetPathName(), Objs.Num());
		for (UObject* O : Objs)
		{
			UE_LOG(LogTemp, Display, TEXT("STEAMFX obj %s (%s)\n%s"), *O->GetPathName(), *O->GetClass()->GetName(), *Describe(O, 1));
		}
	}

	// Sets "Prop.Sub=Value" style edits on every inner object of the given class name (ImportText).
	int32 Set(UObject* Root, const TCHAR* ClassName, const TCHAR* Prop, const TCHAR* Value)
	{
		int32 N = 0;
		TArray<UObject*> Objs;
		GetObjectsWithOuter(Root, Objs, true);
		for (UObject* O : Objs)
		{
			if (O->GetClass()->GetName() != ClassName) { continue; }
			FProperty* P = O->GetClass()->FindPropertyByName(FName(Prop));
			if (!P) { UE_LOG(LogTemp, Warning, TEXT("STEAMFX no property %s on %s"), Prop, ClassName); continue; }
			O->Modify();
			if (P->ImportText_Direct(Value, P->ContainerPtrToValuePtr<void>(O), O, PPF_None)) { ++N; }
			else { UE_LOG(LogTemp, Warning, TEXT("STEAMFX could not set %s.%s = %s"), ClassName, Prop, Value); }
#if WITH_EDITOR
			FPropertyChangedEvent Ev(P);
			O->PostEditChangeProperty(Ev);
#endif
		}
		return N;
	}

	void Make(const TArray<FString>& Edits)
	{
		UObject* Template = LoadObject<UObject>(nullptr, TemplatePath);
		if (!Template) { UE_LOG(LogTemp, Error, TEXT("STEAMFX template missing")); return; }
		const FString PackagePath = TEXT("/Game/Tiles/Fx/NS_Steam");
		UPackage* Pkg = CreatePackage(*PackagePath);
		Pkg->FullyLoad();
		// a run before left NS_Steam: move it out of the way (a partly loaded package cannot be saved over)
		if (UObject* Old = StaticFindObject(UObject::StaticClass(), Pkg, TEXT("NS_Steam")))
		{
			Old->Rename(*MakeUniqueObjectName(GetTransientPackage(), Old->GetClass(), TEXT("NS_Steam_Old")).ToString(), GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
			Old->ClearFlags(RF_Public | RF_Standalone);
		}
		UObject* Sys = StaticDuplicateObject(Template, Pkg, TEXT("NS_Steam"), RF_Public | RF_Standalone);
		// edits: "Class|Property|Value"
		for (const FString& E : Edits)
		{
			TArray<FString> Parts;
			E.ParseIntoArray(Parts, TEXT("|"));
			if (Parts.Num() == 3) { UE_LOG(LogTemp, Display, TEXT("STEAMFX set %s.%s: %d"), *Parts[0], *Parts[1], Set(Sys, *Parts[0], *Parts[1], *Parts[2])); }
		}
		Sys->PostEditChange();
		FAssetRegistryModule::AssetCreated(Sys);
		Pkg->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		const FString File = FPackageName::LongPackageNameToFilename(PackagePath, FPackageName::GetAssetPackageExtension());
		const bool bOk = UPackage::SavePackage(Pkg, Sys, *File, Args);
		UE_LOG(LogTemp, Display, TEXT("STEAMFX saved %s: %s"), *File, bOk ? TEXT("ok") : TEXT("FAILED"));
		Dump(Sys);
	}

	FAutoConsoleCommand SteamFxCmd(TEXT("wb.steamfx"), TEXT("wb.steamfx dump | make [Class|Prop|Value ...]"), FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		if (Args.Num() == 0 || Args[0] == TEXT("dump"))
		{
			if (UObject* T = LoadObject<UObject>(nullptr, TemplatePath)) { Dump(T); }
			return;
		}
		TArray<FString> Edits(Args);
		Edits.RemoveAt(0);
		Make(Edits);
	}));
}
#endif
