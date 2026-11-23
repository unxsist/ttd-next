// Step 2a: the scripted player's commands and checks for the chain (WbChain.h, WbScript.h).
#include "WbChain.h"
#include "WbCamera.h"
#include "WbChainDraw.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbTools.h"
#include "WbTune.h"
#include "WbTrains.h"
#include "WbWarmup.h"

#include "Components/PrimitiveComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "EngineUtils.h"
#include "Materials/Material.h"
#include "ProceduralMeshComponent.h"

namespace
{
	/** A good in a script line: its id (logs, timber, coal, iron_ore, iron, passengers) or its index. */
	int32 ScriptGood(const FWbChain& Ch, const FString& S)
	{
		const int32 I = Ch.GoodIndex(FName(*S));
		return I >= 0 ? I : FCString::Atoi(*S);
	}
	bool Compare(int64 Have, const FString& Op, int64 Want)
	{
		if (Op == TEXT(">=")) { return Have >= Want; }
		if (Op == TEXT("<=")) { return Have <= Want; }
		if (Op == TEXT(">")) { return Have > Want; }
		if (Op == TEXT("<")) { return Have < Want; }
		return Have == Want;
	}
	const TCHAR* StateName(EWbNodeState S)
	{
		switch (S)
		{
		case EWbNodeState::Ready: return TEXT("ready");
		case EWbNodeState::Selected: return TEXT("selected");
		case EWbNodeState::Open: return TEXT("open");
		default: return TEXT("later");
		}
	}
}

bool FWbChain::ScriptTile(const FString& Tok, FVector2D& Out) const
{
	auto Nth = [this](EWbSiteKind K, int32 N, FVector2D& O)
	{
		int32 I = 0;
		for (const FWbSite& S : SitesV)
		{
			if (S.Kind != K) { continue; }
			if (I++ == N) { O = FVector2D((S.Tiles.Min.X + S.Tiles.Max.X) * 0.5, (S.Tiles.Min.Y + S.Tiles.Max.Y) * 0.5); return true; }
		}
		return false;
	};
	if (Tok.StartsWith(TEXT("camp:"))) { return Nth(EWbSiteKind::Camp, FCString::Atoi(*Tok.Mid(5)), Out); }
	if (Tok.StartsWith(TEXT("works:"))) { return Nth(EWbSiteKind::Works, FCString::Atoi(*Tok.Mid(6)), Out); }
	if (Tok.StartsWith(TEXT("plan:")))
	{
		// plan:<name> or plan:<name>+dx,dy (tiles)
		FString Name = Tok.Mid(5), Off;
		FVector2D D(0, 0);
		if (Name.Split(TEXT("+"), &Name, &Off))
		{
			FString Dx, Dy;
			if (Off.Split(TEXT(","), &Dx, &Dy)) { D = FVector2D(FCString::Atod(*Dx), FCString::Atod(*Dy)); }
		}
		const FVector2D* P = Plan.Find(Name);
		if (!P) { return false; }
		Out = *P + D;
		return true;
	}
	return false;
}

bool FWbChain::PlanLayout(FString& OutWhy, const FString& Prefix)
{
	// A second plan (`chain plan 2`: names 2a0, 2works, ...) takes a camp no station serves yet, clear of the first line.
	// A small line beside a camp, found on the map as it is (every part asked of the core with test()): station A
	// (one track, four long, W-E) within reach of the camp, track east to station B, a sawmill beside B, a depot beside
	// the line, and a free row for a bridge of four tiles head to head. Deterministic: camps in id order, the first layout that fits.
	if (Prefix.IsEmpty()) { Plan.Reset(); }
	const wbg::Core& C = Game->Core();
	auto Ok = [&C](const wbg::Cmd& X) { return C.test(X).ok; };
	auto Free = [&C](int32 X, int32 Y)
	{
		if (X < 1 || Y < 1 || X >= C.width() - 1 || Y >= C.height() - 1) { return false; }
		const wbg::Tile T = C.tile(X, Y);
		return !T.water && !T.taken() && !T.pieces && !T.station && !T.depot && !T.bridge_head && !T.tunnel_mouth;
	};
	auto FreeRect = [&](int32 X0, int32 Y0, int32 X1, int32 Y1) { for (int32 Y = Y0; Y <= Y1; ++Y) { for (int32 X = X0; X <= X1; ++X) { if (!Free(X, Y)) { return false; } } } return true; };
	const bool bChain = !bStandIn;
	for (const FWbSite& Camp : SitesV)
	{
		if (Camp.Kind != EWbSiteKind::Camp || (!Prefix.IsEmpty() && Camp.bServed)) { continue; }
		const FIntRect Cf = Camp.Tiles;
		for (int32 Side = 0; Side < 4; ++Side)
		{
			// the line's row: below or above the camp, beside it or one row further out
			const int32 Y = Side < 2 ? Cf.Min.Y - 1 - Side : Cf.Max.Y + (Side - 2);
			for (int32 Xa : { Cf.Min.X - 1, Cf.Min.X - 2, Cf.Min.X })
			{
				for (int32 L : { 9, 11, 13 })
				{
					const int32 Xb = Xa + 4 + L;
					if (!FreeRect(Xa, Y, Xb + 3, Y)) { continue; }
					wbg::Cmd Sa; Sa.kind = wbg::CmdKind::BuildStation; Sa.x = Xa; Sa.y = Y; Sa.x1 = Xa + 3; Sa.y1 = Y; Sa.dir = 0;
					wbg::Cmd Sb = Sa; Sb.x = Xb; Sb.x1 = Xb + 3;
					wbg::Cmd Tr; Tr.kind = wbg::CmdKind::BuildTrack; Tr.x = Xa + 4; Tr.y = Y; Tr.x1 = Xb - 1; Tr.y1 = Y; Tr.piece = wbg::PieceWE;
					if (!Ok(Sa) || !Ok(Sb) || !Ok(Tr)) { continue; }
					// the sawmill beside B on the side away from the camp's row, the depot on the other side
					for (int32 Ws = 0; Ws < 2; ++Ws)
					{
						const int32 Wy0 = Ws == 0 ? Y + 1 : Y - 2;
						if (!FreeRect(Xb, Wy0, Xb + 2, Wy0 + 1)) { continue; }
						if (Cf.Intersect(FIntRect(Xb, Wy0, Xb + 3, Wy0 + 2))) { continue; }
						if (bChain)
						{
							wbg::Cmd W; W.kind = wbg::CmdKind::PlaceWorks; W.x = Xb; W.y = Wy0; W.dir = 0; W.target = 1;     /* the core's sawmill */
							if (!Ok(W)) { continue; }
						}
						const int32 Dy = Ws == 0 ? Y - 1 : Y + 1;
						int32 Dx = -1;
						for (int32 X = Xa + 5; X <= Xb - 3 && Dx < 0; ++X)
						{
							if (!Free(X, Dy) || Cf.Contains(FIntPoint(X, Dy))) { continue; }
							wbg::Cmd D; D.kind = wbg::CmdKind::BuildDepot; D.x = X; D.y = Dy; D.dir = uint8(Ws == 0 ? 3 : 2);
							if (Ok(D)) { Dx = X; }
						}
						if (Dx < 0) { continue; }
						// a bridge of four tiles in a free row further out on the depot's side
						FIntPoint Br(-1, -1);
						for (int32 Ry : { Dy + (Ws == 0 ? -2 : 2), Dy + (Ws == 0 ? -3 : 3) })
						{
							for (int32 X = Xa; X <= Xb && Br.X < 0; ++X)
							{
								if (!FreeRect(X, Ry, X + 3, Ry) || Cf.Intersect(FIntRect(X, Ry, X + 4, Ry + 1))) { continue; }
								wbg::Cmd Bc; Bc.kind = wbg::CmdKind::BuildBridge; Bc.x = X; Bc.y = Ry; Bc.x1 = X + 3; Bc.y1 = Ry;     // four tiles head to head: open from the start
								const wbg::Result Rb = C.test(Bc);
								if (Rb.ok || !Rb.missing.empty()) { Br = FIntPoint(X, Ry); }
							}
							if (Br.X >= 0) { break; }
						}
						Plan.Add(Prefix + TEXT("camp"), FVector2D((Cf.Min.X + Cf.Max.X) * 0.5, (Cf.Min.Y + Cf.Max.Y) * 0.5));
						Plan.Add(Prefix + TEXT("a0"), FVector2D(Xa + 0.5, Y + 0.5));
						Plan.Add(Prefix + TEXT("a1"), FVector2D(Xa + 3.5, Y + 0.5));
						Plan.Add(Prefix + TEXT("line0"), FVector2D(Xa + 4.5, Y + 0.5));
						Plan.Add(Prefix + TEXT("line1"), FVector2D(Xb - 0.5, Y + 0.5));
						Plan.Add(Prefix + TEXT("b0"), FVector2D(Xb + 0.5, Y + 0.5));
						Plan.Add(Prefix + TEXT("b1"), FVector2D(Xb + 3.5, Y + 0.5));
						// the pointer for the sawmill: the tile the Works tool centres a 3 x 2 on (min + (1, 0))
						Plan.Add(Prefix + TEXT("works"), FVector2D(Xb + 1.5, Wy0 + 0.5));
						// the depot: inside its tile, nearer the line (its doors face the nearest track)
						Plan.Add(Prefix + TEXT("depot"), FVector2D(Dx + 0.5, Dy + (Ws == 0 ? 0.8 : 0.2)));
						Plan.Add(Prefix + TEXT("mid"), FVector2D((Xa + Xb + 4) * 0.5, Y + 0.5));
						if (Br.X >= 0) { Plan.Add(Prefix + TEXT("bridge0"), FVector2D(Br.X + 0.5, Br.Y + 0.5)); Plan.Add(Prefix + TEXT("bridge1"), FVector2D(Br.X + 3.5, Br.Y + 0.5)); }
						UE_LOG(LogWb, Display, TEXT("LogWb: chain plan: camp %u at %d,%d; stations %d..%d and %d..%d on row %d; sawmill at %d,%d; depot %d,%d; bridge %d,%d"),
							Camp.Id, Cf.Min.X, Cf.Min.Y, Xa, Xa + 3, Xb, Xb + 3, Y, Xb, Wy0, Dx, Dy, Br.X, Br.Y);
						return true;
					}
				}
			}
		}
	}
	OutWhy = TEXT("no camp with room for the line");
	return false;
}

bool FWbChain::ScriptRun(const TArray<FString>& A, FString& OutError)
{
	if (A.Num() == 0) { return false; }
	const FString& C = A[0];
	const FString Arg = A.Num() > 1 ? A[1] : FString();
	if (C == TEXT("sandbox")) { Game->Action(Arg == TEXT("off") ? FName(TEXT("sandbox_off")) : FName(TEXT("sandbox_on"))); return true; }
	if (C == TEXT("action") && A.Num() > 1) { Game->Action(FName(*Arg)); return true; }
	if (C == TEXT("works") && Arg == TEXT("kind") && A.Num() > 2) { Game->Action(FName(*(TEXT("works_kind_") + A[2]))); return true; }
	if (C == TEXT("research") && A.Num() > 1)
	{
		if (Arg == TEXT("select") && A.Num() > 2) { Game->Action(FName(*(TEXT("research_select_") + A[2]))); }
		else if (Arg == TEXT("open")) { bResearchOpen = true; }
		else if (Arg == TEXT("close")) { bResearchOpen = false; }
		return true;
	}
	if (C == TEXT("fullload") && A.Num() > 3)
	{
		wbg::Cmd X; X.kind = wbg::CmdKind::SetFullLoad; X.id = uint32(FCString::Atoi(*A[1])); X.index = FCString::Atoi(*A[2]); X.flag = A[3] != TEXT("off");
		const wbg::Result R = Game->Exec(X);
		Game->Tools().LastExec = R; Game->Tools().bLastExecOk = R.ok;
		return true;
	}
	if (C == TEXT("newmap_player") && Game->GetWarmup())
	{
		// the player's New map (the title's and the Esc menu's): the loading screen, the map, the first view as the player gets
		// it. newmap_player [SEED] (none: a seed from the clock, as the menu does)
		const uint64 Seed = A.Num() > 1 ? FCString::Strtoui64(*A[1], nullptr, 10) : uint64(FDateTime::UtcNow().GetTicks() % 1000000007ull);
		UE_LOG(LogWb, Display, TEXT("LogWb: script: the player's New map, seed %llu"), (unsigned long long)Seed);
		Game->GetWarmup()->Begin(Seed, true);
		return true;
	}
	if (C == TEXT("chain") && Arg == TEXT("plan"))
	{
		FString Why;
		if (!PlanLayout(Why, A.Num() > 2 ? A[2] : FString())) { OutError = Why; }
		return true;
	}
	if (C == TEXT("chain") && Arg == TEXT("cam") && A.Num() > 2 && Game->GetRig())
	{
		// chain cam <place> [yaw] [tiles]: the camera over a camp:, works: or plan: place
		FVector2D P;
		FVector E;
		if (A[2].StartsWith(TEXT("train:")) && Game->GetTrains() && Game->GetTrains()->EnginePos(uint32(FCString::Atoi(*A[2].Mid(6))), E)) { const FVector M = Wb::ToMap(E); P = FVector2D(M.X, M.Y); }
		else if (!ScriptTile(A[2], P)) { OutError = TEXT("no such place"); return true; }
		Game->GetRig()->Place(P, A.Num() > 3 ? FCString::Atod(*A[3]) : -40.0, A.Num() > 4 ? FCString::Atod(*A[4]) : 24.0);
		return true;
	}
	return false;
}

bool FWbChain::ScriptExpect(const TArray<FString>& A, bool& bOk, FString& Found) const
{
	const FString W = A.Num() > 1 ? A[1] : FString();
	auto S = [&](int32 k) { return A.Num() > k ? A[k] : FString(); };
	auto I = [&](int32 k) { return A.Num() > k ? FCString::Atoi(*A[k]) : 0; };
	if (W == TEXT("stock"))     // expect stock GOOD OP N
	{
		const int64 V = StockOf(ScriptGood(*this, S(2)));
		bOk = Compare(V, S(3), I(4)); Found = FString::Printf(TEXT("%lld"), (long long)V);
		return true;
	}
	if (W == TEXT("camps_min") || W == TEXT("works") || W == TEXT("works_min"))
	{
		int32 N = 0;
		for (const FWbSite& X : SitesV) { N += X.Kind == (W == TEXT("camps_min") ? EWbSiteKind::Camp : EWbSiteKind::Works) ? 1 : 0; }
		bOk = W == TEXT("works") ? N == I(2) : N >= I(2); Found = FString::FromInt(N);
		return true;
	}
	if (W == TEXT("waiting"))     // expect waiting camp|works|station ID-or-index GOOD OP N (camp/works: the n-th; station: its id)
	{
		const EWbSiteKind K = S(2) == TEXT("camp") ? EWbSiteKind::Camp : S(2) == TEXT("works") ? EWbSiteKind::Works : EWbSiteKind::Station;
		const FWbSite* Site = nullptr;
		if (K == EWbSiteKind::Station) { Site = this->Site(K, uint32(I(3))); }
		else { int32 n = 0; for (const FWbSite& X : SitesV) { if (X.Kind == K && n++ == I(3)) { Site = &X; break; } } }
		int32 V = 0;
		if (Site) { for (const FWbGoodCount& G : Site->Waiting) { if (G.Good == ScriptGood(*this, S(4))) { V = G.Count; } } }
		bOk = Site && Compare(V, S(5), I(6)); Found = Site ? FString::FromInt(V) : TEXT("no such place");
		return true;
	}
	if (W == TEXT("load"))     // expect load TRAIN GOOD OP N: aboard the whole train
	{
		const FWbTrainCargo T = TrainCargo(uint32(I(2)));
		int32 V = 0;
		for (const FWbGoodCount& G : T.Totals) { if (G.Good == ScriptGood(*this, S(3))) { V = G.Count; } }
		bOk = T.Train && Compare(V, S(4), I(5)); Found = FString::FromInt(V);
		return true;
	}
	if (W == TEXT("cost"))     // expect cost free | expect cost GOOD OP N: the preview's cost
	{
		const FWbCost& P = PreviewCostV;
		if (S(2) == TEXT("free")) { bOk = P.bValid && P.bFree; Found = P.bValid ? (P.bFree ? TEXT("free") : TEXT("costs")) : TEXT("no preview"); return true; }
		int32 V = 0;
		for (const FWbGoodCount& G : P.Needs) { if (G.Good == ScriptGood(*this, S(2))) { V = G.Count; } }
		bOk = P.bValid && Compare(V, S(3), I(4)); Found = P.bValid ? FString::FromInt(V) : TEXT("no preview");
		return true;
	}
	if (W == TEXT("missing"))     // expect missing GOOD: the preview is short of that good
	{
		bool bHas = false; int32 V = 0;
		for (const FWbGoodCount& G : PreviewCostV.Missing) { if (G.Good == ScriptGood(*this, S(2))) { bHas = true; V = G.Count; } }
		bOk = bHas; Found = bHas ? FString::Printf(TEXT("%d short"), V) : TEXT("not short");
		return true;
	}
	if (W == TEXT("locked") || W == TEXT("unlocked"))     // expect locked ACTION_ID
	{
		const FWbLock L = Lock(FName(*S(2)));
		bOk = W == TEXT("locked") ? L.bLocked : !L.bLocked; Found = L.bLocked ? FString::Printf(TEXT("locked by %s"), *L.Node.ToString()) : TEXT("open");
		return true;
	}
	if (W == TEXT("node"))     // expect node N ready|selected|open|later
	{
		const FWbNode* N = NodesV.IsValidIndex(I(2)) ? &NodesV[I(2)] : nullptr;
		bOk = N && S(3) == StateName(N->State); Found = N ? StateName(N->State) : TEXT("no such node");
		return true;
	}
	if (W == TEXT("selected")) { bOk = SelectedV == I(2); Found = FString::FromInt(SelectedV); return true; }
	if (W == TEXT("deed"))     // expect deed NODE INDEX OP N: its progress
	{
		const FWbNode* N = NodesV.IsValidIndex(I(2)) ? &NodesV[I(2)] : nullptr;
		const FWbDeed* D = N && N->Deeds.IsValidIndex(I(3)) ? &N->Deeds[I(3)] : nullptr;
		bOk = D && Compare(D->Have, S(4), I(5)); Found = D ? FString::Printf(TEXT("%d of %d"), D->Have, D->Need) : TEXT("no such deed");
		return true;
	}
	if (W == TEXT("sandbox")) { bOk = bSandbox == (S(2) != TEXT("off")); Found = bSandbox ? TEXT("on") : TEXT("off"); return true; }
	if (W == TEXT("news_min")) { bOk = NewsV.Num() >= I(2); Found = FString::FromInt(NewsV.Num()); return true; }
	if (W == TEXT("news"))     // expect news arrival|node|crash|wait|depot|made
	{
		static const TCHAR* Names[] = { TEXT("arrival"), TEXT("node"), TEXT("crash"), TEXT("wait"), TEXT("depot"), TEXT("made") };
		bOk = false;
		for (const FWbNews& N : NewsV) { if (S(2) == Names[FMath::Clamp(int32(N.Kind), 0, 5)]) { bOk = true; } }
		Found = FString::Printf(TEXT("%d news"), NewsV.Num());
		return true;
	}
	if (W == TEXT("fullload")) { const FWbOrderFlags F = OrderFlags(uint32(I(2)), I(3)); bOk = F.bFullLoad == (I(4) != 0); Found = F.bFullLoad ? TEXT("1") : TEXT("0"); return true; }
	if (W == TEXT("landings_min")) { const int32 N = Game->GetChainDraw() ? Game->GetChainDraw()->Landings : 0; bOk = N >= I(2); Found = FString::FromInt(N); return true; }
	if (W == TEXT("node_events_min")) { const int32 N = Game->GetChainDraw() ? Game->GetChainDraw()->NodeEvents : 0; bOk = N >= I(2); Found = FString::FromInt(N); return true; }
	if (W == TEXT("plan")) { bOk = Plan.Contains(S(2) + TEXT("works")); Found = bOk ? TEXT("planned") : TEXT("no plan"); return true; }
	if (W == TEXT("standin")) { bOk = bStandIn == (S(2) != TEXT("off")); Found = bStandIn ? TEXT("stand-in") : TEXT("the core's chain"); return true; }
	if (W == TEXT("lit_min")) { int32 N = 0; for (const FWbSite& X : SitesV) { N += X.bLit ? 1 : 0; } bOk = N >= I(2); Found = FString::FromInt(N); return true; }
	if (W == TEXT("camp_in_view"))
	{
		// a camp's middle on the screen, inside the view's middle 90 percent
		bOk = false;
		for (const FWbSite& X : SitesV)
		{
			if (X.Kind != EWbSiteKind::Camp || !Game->GetRig()) { continue; }
			FVector2f Px;
			if (Game->GetRig()->Project(X.Anchor, Px) && Px.X > Game->ViewSize.X * 0.05f && Px.X < Game->ViewSize.X * 0.95f && Px.Y > Game->ViewSize.Y * 0.05f && Px.Y < Game->ViewSize.Y * 0.95f) { bOk = true; }
		}
		Found = bOk ? TEXT("a camp in view") : TEXT("no camp in view");
		return true;
	}
	if (W == TEXT("reach")) { const bool b = Game->GetChainDraw() && Game->GetChainDraw()->IsReachShown(); bOk = b == (S(2) != TEXT("off")); Found = b ? TEXT("shown") : TEXT("hidden"); return true; }
	if (W == TEXT("default_materials_max"))
	{
		// expect default_materials_max N: drawn things whose material is missing or falls back to the engine's default
		// (the grey checker): at most N. Each is logged with its owner and mesh.
		int32 Bad = 0;
		const UMaterial* Def = UMaterial::GetDefaultMaterial(MD_Surface);
		for (TActorIterator<AActor> It(Game->GetWorld()); It; ++It)
		{
			TInlineComponentArray<UPrimitiveComponent*> Prims(*It);
			for (UPrimitiveComponent* P : Prims)
			{
				if (!P || !P->IsRegistered() || !P->IsVisible()) { continue; }
				if (const UInstancedStaticMeshComponent* Ism = Cast<UInstancedStaticMeshComponent>(P)) { if (Ism->GetInstanceCount() == 0) { continue; } }
				else if (const UProceduralMeshComponent* Pm = Cast<UProceduralMeshComponent>(P)) { if (Pm->GetNumSections() == 0) { continue; } }
				else if (!Cast<UStaticMeshComponent>(P)) { continue; }
				const UProceduralMeshComponent* Pm = Cast<UProceduralMeshComponent>(P);
				for (int32 i = 0; i < P->GetNumMaterials(); ++i)
				{
					// a procedural mesh's empty or hidden section draws nothing, whatever its material
					if (Pm) { const FProcMeshSection* Sec = const_cast<UProceduralMeshComponent*>(Pm)->GetProcMeshSection(i); if (!Sec || !Sec->bSectionVisible || Sec->ProcVertexBuffer.Num() == 0) { continue; } }
					const UMaterialInterface* M = P->GetMaterial(i);
					if (M && M->GetMaterial() != Def) { continue; }
					++Bad;
					const UStaticMeshComponent* Sm = Cast<UStaticMeshComponent>(P);
					UE_LOG(LogWb, Warning, TEXT("LogWb: default material drawn: %s / %s slot %d (%s)"), *It->GetName(), *P->GetName(), i, Sm && Sm->GetStaticMesh() ? *Sm->GetStaticMesh()->GetName() : TEXT("-"));
				}
			}
		}
		bOk = Bad <= I(2); Found = FString::FromInt(Bad);
		return true;
	}
	if (W == TEXT("pulse")) { bOk = PulseV == FName(*S(2)); Found = PulseV.ToString(); return true; }
	return false;
}

bool FWbChain::ScriptUntil(const FString& What, uint32 A, int32 N, bool& bMet) const
{
	if (What == TEXT("stock")) { bMet = StockOf(int32(A)) >= N; return true; }
	if (What == TEXT("load"))
	{
		const FWbTrainCargo T = TrainCargo(A);
		int32 V = 0;
		for (const FWbGoodCount& G : T.Totals) { V += G.Count; }
		bMet = V >= N;
		return true;
	}
	if (What == TEXT("unload"))     // until unload TRAIN 0 SEC: the train carries nothing
	{
		const FWbTrainCargo T = TrainCargo(A);
		int32 V = 0;
		for (const FWbGoodCount& G : T.Totals) { V += G.Count; }
		bMet = T.Train && V == 0;
		return true;
	}
	if (What == TEXT("waiting"))
	{
		const FWbSite* S = Site(EWbSiteKind::Station, A);
		int32 V = 0;
		if (S) { for (const FWbGoodCount& G : S->Waiting) { V += G.Count; } }
		bMet = V >= N;
		return true;
	}
	if (What == TEXT("node")) { bMet = NodesV.IsValidIndex(int32(A)) && NodesV[A].State == EWbNodeState::Open; return true; }
	if (What == TEXT("camplogs"))     // until camplogs N_TH COUNT SEC: the n-th camp's pile
	{
		int32 n = 0;
		bMet = false;
		for (const FWbSite& S : SitesV) { if (S.Kind == EWbSiteKind::Camp && n++ == int32(A)) { bMet = S.Waiting.Num() && S.Waiting[0].Count >= N; } }
		return true;
	}
	return false;
}

bool FWbChain::FrameCamp(const UWbGame* Game, const FVector2D& Near, FVector2D& InOutBest, double* InOutYawDeg)
{
	// 2a: a newcomer finds a camp without being told what one is: the first view holds one (and its chip), with the
	// town beside it when both fit the view (about 40 tiles across)
	if (!Game) { return false; }
	const wbg::Core& C = Game->Core();
	double BestD = 1e18;
	FVector2D Camp(0, 0);
	for (const wbg::WorksInfo& W : C.works())
	{
		if (W.kind != 0) { continue; }
		const FVector2D P(W.x + W.w * 0.5, W.y + W.h * 0.5);
		// a camp near the map's edge would put the edge in the first view: those only when there is no other
		const double Edge = FMath::Min(FMath::Min(P.X, C.width() - P.X), FMath::Min(P.Y, C.height() - P.Y));
		const double D = FVector2D::DistSquared(P, Near) + (Edge < 16.0 ? 1e6 : 0.0);
		if (D < BestD) { BestD = D; Camp = P; }
	}
	if (BestD > 1e17) { return false; }
	const FVector2D D = Camp - Near;
	const double Share = FWbTune::Get().F(TEXT("first.camp_share_tiles"), 24.0f);
	InOutBest = D.Size() <= Share ? Near + D * 0.5 : Camp - D.GetSafeNormal() * FMath::Min(6.0, D.Size() * 0.25);
	// both in view: the camera turned so the camp and the town lie across the screen (the wide way), the turn nearest
	// the one it had
	if (InOutYawDeg && D.Size() <= Share && D.Size() > 2.0)
	{
		double BestYaw = *InOutYawDeg, BestDiff = 1e9;
		for (const FVector2D Dir : { FVector2D(-D.Y, D.X), FVector2D(D.Y, -D.X) })
		{
			const double Yaw = FMath::RoundToDouble(FMath::RadiansToDegrees(FMath::Atan2(-Dir.Y, Dir.X)) / 15.0) * 15.0;
			const double Diff = FMath::Abs(FMath::FindDeltaAngleDegrees(*InOutYawDeg, Yaw));
			if (Diff < BestDiff) { BestDiff = Diff; BestYaw = Yaw; }
		}
		*InOutYawDeg = BestYaw;
	}
	InOutBest.X = FMath::Clamp(InOutBest.X, 16.0, C.width() - 16.0);
	InOutBest.Y = FMath::Clamp(InOutBest.Y, 16.0, C.height() - 16.0);
	UE_LOG(LogWb, Display, TEXT("LogWb: first view: the camp at %.0f,%.0f, %.0f tiles from the town"), Camp.X, Camp.Y, D.Size());
	return true;
}
