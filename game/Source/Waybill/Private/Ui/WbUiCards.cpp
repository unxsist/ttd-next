// The build cards' pictures and the top strip's emblem (direction J2, docs/ui/design-system.md 3.2).
//
// game/Content/Data/ui/cards.json is written by the logo and card-picture work; this file only reads it:
//   { "emblem": "/Game/Generated/UI/T_Emblem",
//     "cards": [ { "id": "station", "year_from": 1850, "texture": "/Game/Generated/UI/T_Card_Station_1850" }, ... ] }
// "id" is the build item as the build bar names it (Model.Tools[].Id: track, station, road.stop ...). An item may have a
// picture per era: the entry with the latest year_from not after the game year is shown (the earliest before that).
// Also read: a bare array of entries, "entries" or "items" for "cards", "item" for "id", "from" for "year_from", "path"
// for "texture". A missing file, entry or texture is no error: the card shows the item's icon and the strip the logo icon.
#include "Ui/WbUi.h"

#include "Dom/JsonObject.h"
#include "Engine/Texture.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	double GCardsTriedAt = -100.0;

	FString Field(const TSharedPtr<FJsonObject>& O, std::initializer_list<const TCHAR*> Names)
	{
		for (const TCHAR* N : Names) { FString V; if (O->TryGetStringField(N, V)) { return V; } }
		return FString();
	}
}

UTexture* FWbUi::CardTexture(const FString& Path)
{
	if (Path.IsEmpty() || Cards.Missing.Contains(Path)) { return nullptr; }
	if (const TStrongObjectPtr<UTexture>* Have = Cards.Tex.Find(Path)) { return Have->Get(); }
	// "/Game/Generated/UI/T_X" names the package; the object inside has the same name.
	FString Obj = Path;
	if (!Obj.Contains(TEXT("."))) { Obj += TEXT(".") + FPaths::GetBaseFilename(Path); }
	UTexture* Tex = LoadObject<UTexture>(nullptr, *Obj, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Tex) { Cards.Missing.Add(Path); UE_LOG(LogTemp, Log, TEXT("LogWb: interface: card picture %s is not in this build"), *Path); return nullptr; }
	Cards.Tex.Add(Path, TStrongObjectPtr<UTexture>(Tex));      // held: a packaged game collects what nothing holds
	return Tex;
}

static void WbReadCards(FWbUi::FCardSet& Set, double Now)
{
	if (Set.bRead || Now - GCardsTriedAt < 10.0) { return; }
	GCardsTriedAt = Now;
	FString Text;
	const FString File = FPaths::ProjectContentDir() / TEXT("Data/ui/cards.json");
	if (!FFileHelper::LoadFileToString(Text, *File)) { return; }
	TSharedPtr<FJsonValue> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) { UE_LOG(LogTemp, Warning, TEXT("LogWb: interface: %s is not JSON"), *File); Set.bRead = true; return; }
	Set.bRead = true;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (Root->Type == EJson::Array) { List = &Root->AsArray(); }
	else if (const TSharedPtr<FJsonObject> O = Root->AsObject())
	{
		Set.Emblem = Field(O, { TEXT("emblem") });
		if (Set.Emblem.IsEmpty())
		{
			const TSharedPtr<FJsonObject>* E = nullptr;
			if (O->TryGetObjectField(TEXT("emblem"), E)) { Set.Emblem = Field(*E, { TEXT("texture"), TEXT("path") }); }
		}
		for (const TCHAR* Name : { TEXT("cards"), TEXT("entries"), TEXT("items") }) { if (!List && O->TryGetArrayField(Name, List)) { break; } }
	}
	if (List)
	{
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const TSharedPtr<FJsonObject> O = V.IsValid() ? V->AsObject() : nullptr;
			if (!O.IsValid()) { continue; }
			FWbUi::FCardEntry E;
			E.Id = Field(O, { TEXT("id"), TEXT("item") });
			E.Path = Field(O, { TEXT("texture"), TEXT("path") });
			double Y = 0.0;
			if (O->TryGetNumberField(TEXT("year_from"), Y) || O->TryGetNumberField(TEXT("from"), Y)) { E.YearFrom = int32(Y); }
			if (!E.Id.IsEmpty() && !E.Path.IsEmpty()) { Set.Entries.Add(E); }
		}
	}
	UE_LOG(LogTemp, Log, TEXT("LogWb: interface: %d card pictures listed, emblem %s"), Set.Entries.Num(), Set.Emblem.IsEmpty() ? TEXT("none") : *Set.Emblem);
}

UTexture* FWbUi::CardPicture(const FString& ItemId)
{
	WbReadCards(Cards, Now);
	const FCardEntry* Best = nullptr;
	const FCardEntry* Earliest = nullptr;
	for (const FCardEntry& E : Cards.Entries)
	{
		if (E.Id != ItemId) { continue; }
		if (!Earliest || E.YearFrom < Earliest->YearFrom) { Earliest = &E; }
		if (E.YearFrom <= Model.Clock.Year && (!Best || E.YearFrom > Best->YearFrom)) { Best = &E; }
	}
	if (!Best) { Best = Earliest; }
	return Best ? CardTexture(Best->Path) : nullptr;
}

UTexture* FWbUi::EmblemPicture()
{
	WbReadCards(Cards, Now);
	return CardTexture(Cards.Emblem);
}
