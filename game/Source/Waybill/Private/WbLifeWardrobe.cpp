// Ambient life: the clothes of the year. The map places people by what they are (person_man_a, person_traveller_b,
// person_child_a); the game dresses them for its year from the era sets the art has made, person_<year>_<pool>_<letter>
// (art/blender/life/wardrobe.py). A set covers the years nearer to it than to its neighbours; early in that span some
// people, never children, still wear the clothes of the set before (old people, and those who have not caught up).
// The choice is the person's own (its seed), so nobody changes clothes from one year to the next except when the
// era turns, and then only out of sight: indoors, aboard a train or far from the camera.
//
// Nothing here runs per frame: the year is looked at once a second, and people are dressed when they are cast.
#include "WbLife.h"
#include "WbLifeShared.h"
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbRailSim.h"
#include "WbTune.h"

using namespace WbLife;

namespace
{
	struct FEraSet { int32 Year = 0; TArray<FName> Ids, Rare; };   // Year 1905 with no ids: the map's own figures. Rare: letter p (a pram)
	struct FWardrobe
	{
		TMap<FName, TArray<FEraSet>> Pools;   // sets in order of year
		bool bAny = false;                   // any era set imported at all
	};

	// The pool a figure of the map's (or a recast's) belongs to, from its id without "person_".
	FName PoolOf(const FString& Rest)
	{
		if (Rest.StartsWith(TEXT("man_"))) { return FName(TEXT("man")); }
		if (Rest.StartsWith(TEXT("woman_"))) { return FName(TEXT("woman")); }
		static const TCHAR* Map[][2] =
		{
			{ TEXT("child_a"), TEXT("girl") }, { TEXT("child_b"), TEXT("boy") },
			{ TEXT("traveller_a"), TEXT("traveller_m") }, { TEXT("traveller_b"), TEXT("traveller_f") },
			{ TEXT("seated_a"), TEXT("seated_m") }, { TEXT("seated_b"), TEXT("seated_f") },
			{ TEXT("porter_a"), TEXT("porter") }, { TEXT("guard_a"), TEXT("guard") }, { TEXT("stationmaster_a"), TEXT("stationmaster") },
			{ TEXT("driver_a"), TEXT("driver") }, { TEXT("labourer_a"), TEXT("labourer") }, { TEXT("farmhand_a"), TEXT("farmhand") },
			{ TEXT("mower_a"), TEXT("mower") }, { TEXT("smith_a"), TEXT("smith") }, { TEXT("angler_a"), TEXT("angler") },
		};
		for (const auto& M : Map) { if (Rest == M[0]) { return FName(M[1]); } }
		return NAME_None;
	}

	// Work that belongs to the old days: once its own era is more than this far behind, nobody is cast in it.
	bool OldWork(FName Pool) { return Pool == FName(TEXT("smith")) || Pool == FName(TEXT("mower")) || Pool == FName(TEXT("driver")); }

	float Hash01(uint32 Seed, uint32 Salt)
	{
		uint32 H = Seed * 0x9E3779B9u + Salt * 0x85EBCA6Bu + 0x27D4EB2Fu;
		H ^= H >> 15; H *= 0x2C1B3C6Du; H ^= H >> 12; H *= 0x297A2D39u; H ^= H >> 15;
		return float(H & 0xFFFFFF) / float(0x1000000);
	}

	const FWardrobe& Wardrobe()
	{
		// Built once: the imported assets do not change while the game runs. Only figures with clips count.
		static FWardrobe W;
		static bool bBuilt = false;
		if (bBuilt) { return W; }
		bBuilt = true;
		for (const TPair<FName, FWbAssetInfo>& Pair : FWbAssets::Get().All())
		{
			const FString Id = Pair.Key.ToString();
			if (!Id.StartsWith(TEXT("person_")) || Id.Len() < 14) { continue; }
			const FString Rest = Id.Mid(7);
			if (!(FChar::IsDigit(Rest[0]) && FChar::IsDigit(Rest[1]) && FChar::IsDigit(Rest[2]) && FChar::IsDigit(Rest[3]) && Rest[4] == TEXT('_'))) { continue; }
			const TSharedPtr<FJsonObject>& Side = Pair.Value.Sidecar;
			if (!Side.IsValid() || !Side->HasField(TEXT("vat"))) { continue; }
			const int32 Year = FCString::Atoi(*Rest.Left(4));
			FString PoolName = Rest.Mid(5);
			int32 Under = INDEX_NONE;
			if (!PoolName.FindLastChar(TEXT('_'), Under)) { continue; }
			PoolName.LeftInline(Under);                 // man_a -> man, traveller_f_a -> traveller_f
			TArray<FEraSet>& Sets = W.Pools.FindOrAdd(FName(*PoolName));
			FEraSet* Set = Sets.FindByPredicate([Year](const FEraSet& S) { return S.Year == Year; });
			if (!Set) { Set = &Sets.AddDefaulted_GetRef(); Set->Year = Year; }
			(Id.EndsWith(TEXT("_p")) ? Set->Rare : Set->Ids).Add(Pair.Key);
			W.bAny = true;
		}
		for (TPair<FName, TArray<FEraSet>>& P : W.Pools)
		{
			// the map's own figures are the 1905 set of every pool
			if (!P.Value.ContainsByPredicate([](const FEraSet& S) { return S.Year == 1905; })) { P.Value.AddDefaulted_GetRef().Year = 1905; }
			P.Value.Sort([](const FEraSet& A, const FEraSet& B) { return A.Year < B.Year; });
			for (FEraSet& S : P.Value)
			{
				S.Ids.Sort([](const FName& A, const FName& B) { return A.LexicalLess(B); });
				S.Rare.Sort([](const FName& A, const FName& B) { return A.LexicalLess(B); });
			}
			FString Years;
			for (const FEraSet& S : P.Value) { Years += FString::Printf(TEXT(" %d(%d%s)"), S.Year, S.Ids.Num(), S.Rare.Num() ? TEXT("+pram") : TEXT("")); }
			UE_LOG(LogWb, Display, TEXT("LogWb: life: wardrobe %s:%s"), *P.Key.ToString(), *Years);
		}
		return W;
	}
}

int32 AWbLife::WardrobeYear() const
{
	const int32 Forced = FMath::RoundToInt32(FWbTune::Get().F(TEXT("decade.year"), FWbTune::Get().F(TEXT("life.year"), 0.0f)));
	if (Forced > 0) { return Forced; }
	if (Rail)
	{
		if (const std::shared_ptr<const wb::Snapshot> Snap = Rail->Snapshot()) { return int32(Snap->year); }
	}
	return DressedYear > 0 ? DressedYear : 1905;
}

FName AWbLife::Dress(FName Cast, uint32 Seed, bool bChild) const
{
	const FString Id = Cast.ToString();
	if (!Id.StartsWith(TEXT("person_")) || Id.Len() < 9) { return Cast; }
	const FString Rest = Id.Mid(7);
	if (FChar::IsDigit(Rest[0])) { return Cast; }          // already dressed for an era
	const FWardrobe& W = Wardrobe();
	const FName Pool = PoolOf(Rest);
	const TArray<FEraSet>* Sets = Pool.IsNone() ? nullptr : W.Pools.Find(Pool);
	const int32 Year = WardrobeYear();
	if (!Sets || Sets->Num() == 0)
	{
		return (OldWork(Pool) && Year >= 1940) ? NAME_None : Cast;
	}
	// The set whose span holds the year: from half way after the one before to half way before the next.
	const auto Start = [Sets](int32 I) { return I <= 0 ? -100000.0 : 0.5 * double((*Sets)[I - 1].Year + (*Sets)[I].Year); };
	int32 Cur = 0;
	for (int32 I = 1; I < Sets->Num(); ++I) { if (double(Year) >= Start(I)) { Cur = I; } }
	const double From = Cur > 0 ? Start(Cur) : double((*Sets)[0].Year) - 25.0;
	const double To = Cur + 1 < Sets->Num() ? Start(Cur + 1) : From + 30.0;
	const double T = FMath::Clamp((double(Year) - From) / FMath::Max(To - From, 1.0), 0.0, 1.0);
	// Early in an era more people still wear the last one's clothes; some always do (the old). Children never.
	const double Behind = bChild ? 0.0 : 0.08 + 0.30 * (1.0 - T);
	int32 Pick = Cur;
	if (Cur > 0 && Hash01(Seed, 0x51u) < Behind) { --Pick; }
	const FEraSet& Set = (*Sets)[Pick];
	if (OldWork(Pool) && Year - Set.Year > 35) { return NAME_None; }
	// a few adults push a pram (letter p): about one in sixteen of the era's own, never somebody in last era's clothes
	if (!bChild && Pick == Cur && Set.Rare.Num() > 0 && Hash01(Seed, 0x99u) < FWbTune::Get().F(TEXT("life.pram_share"), 0.06f))
	{
		return Set.Rare[FMath::Min(int32(Hash01(Seed, 0x5Au) * Set.Rare.Num()), Set.Rare.Num() - 1)];
	}
	if (Set.Ids.Num() == 0) { return Cast; }             // the map's own figure
	return Set.Ids[FMath::Min(int32(Hash01(Seed, 0x77u) * Set.Ids.Num()), Set.Ids.Num() - 1)];
}

bool AWbLife::Wear(FAgent& A, FName Asset)
{
	const int32 Kind = Render.KindOf(Asset);
	if (Kind < 0 || !Render.Kind(Kind).bVat || Kind == A.Kind) { return false; }
	const FWbLifeKind& Old = Render.Kind(A.Kind);
	const FName Playing = Old.bVat && Old.Clips.IsValidIndex(A.Now.Anim.Clip) ? Old.Clips[A.Now.Anim.Clip].Name : NAME_None;
	const double Frame = A.Now.Anim.Frame;
	Render.Release(A.Kind, A.Slot);
	A.Kind = Kind;
	A.Slot = Render.Add(Kind, A.Seed);
	const FWbLifeKind& K = Render.Kind(Kind);
	// the same clip where the new figure has it, else what stands in for it
	int32 Clip = K.Clips.IndexOfByPredicate([Playing](const FWbLifeClip& C) { return C.Name == Playing; });
	if (Clip < 0) { Clip = K.Resolve(Playing == FName(TEXT("walk")) ? EWbClip::Walk : EWbClip::Idle); }
	A.Now.Anim = FWbLifeAnim();
	A.Now.Anim.Play(Clip, 0.0);
	if (K.Clips.IsValidIndex(Clip)) { A.Now.Anim.Frame = FMath::Fmod(FMath::Max(Frame, 0.0), double(FMath::Max(K.Clips[Clip].Frames, 1))); }
	A.Was.Anim = A.Now.Anim;
	return true;
}

void AWbLife::Redress(bool bNow)
{
	const double T0 = FPlatformTime::Seconds();
	DressedYear = WardrobeYear();
	Undressed = 0;
	if (!Wardrobe().bAny) { return; }
	int32 Changed = 0;
	for (FAgent& A : Agents)
	{
		A.bRedress = false;
		if (A.Role == ERole::Thing || A.Role == ERole::Rider) { continue; }
		const FName Cast = A.Cast.IsNone() ? A.Placed : A.Cast;
		if (!Cast.ToString().StartsWith(TEXT("person_"))) { continue; }
		FName Want = Dress(Cast, A.Seed, A.bChild);
		if (Want.IsNone()) { Want = Dress(A.Placed, A.Seed, A.bChild); }      // his trade has gone: he is one of the town's people
		if (Want.IsNone() || Render.KindOf(Want) == A.Kind) { continue; }
		const int32 K = Render.KindOf(Want);
		if (K < 0 || !Render.Kind(K).bVat) { continue; }
		if (bNow) { Changed += Wear(A, Want) ? 1 : 0; }
		else { A.bRedress = true; ++Undressed; }
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: life: dressed for %d: %d changed now, %d to change out of sight; %.1f ms"), DressedYear, Changed, Undressed,
		(FPlatformTime::Seconds() - T0) * 1000.0);
}

void AWbLife::StepWardrobe(double RealDt)
{
	WardrobeCheck -= RealDt;
	if (WardrobeCheck > 0.0) { return; }
	WardrobeCheck = 1.0;
	if (WardrobeYear() != DressedYear) { Redress(false); }
	if (Undressed <= 0) { return; }
	const double Away = FWbTune::Get().F(TEXT("life.redress_far_m"), 350.0f);
	for (FAgent& A : Agents)
	{
		if (!A.bRedress) { continue; }
		if (!A.Now.bHidden && bHaveEye && FVector2D::DistSquared(A.Now.Pos, EyeXY) < Away * Away) { continue; }
		A.bRedress = false;
		--Undressed;
		const FName Cast = A.Cast.IsNone() ? A.Placed : A.Cast;
		FName Want = Dress(Cast, A.Seed, A.bChild);
		if (Want.IsNone()) { Want = Dress(A.Placed, A.Seed, A.bChild); }
		if (!Want.IsNone()) { Wear(A, Want); }
	}
}
