#include "WbSteps.h"
#include "WbCommon.h"
#include "WbGame.h"

namespace
{
	// piece -> its two edges (0 W, 1 E, 2 S, 3 N); an edge's neighbour and the neighbour's facing edge
	const int32 From[6] = { 0, 2, 2, 2, 0, 1 };
	const int32 To[6] = { 1, 3, 0, 1, 3, 3 };
	const int32 Dx[4] = { -1, 1, 0, 0 }, Dy[4] = { 0, 0, -1, 1 };
	const int32 Opp[4] = { 1, 0, 3, 2 };
	uint8 EdgeMask(uint8 Pieces) { uint8 M = 0; for (int32 p = 0; p < 6; ++p) { if (Pieces & (1 << p)) { M |= uint8((1 << From[p]) | (1 << To[p])); } } return M; }
}

const TCHAR* FWbSteps::Text(int32 Step)
{
	switch (Step)
	{
	case 0: return TEXT("Build a station beside a town.");
	case 1: return TEXT("Build a second station and join the two with track.");
	case 2: return TEXT("Build a depot on the line.");
	case 3: return TEXT("Buy an engine and a few coaches or wagons in the depot.");
	case 4: return TEXT("Give the train both stations as orders and start it. It is done when it reaches the far station.");
	case 5: return TEXT("Run a second train on the same line: build a passing loop and let Suggest signals (U) signal it.");
	default: return TEXT("Cross a river or a lake with a bridge, or dig a tunnel, and run a train over or through it.");
	}
}

const TCHAR* FWbSteps::Page(int32 Step)
{
	static const TCHAR* const P[Count] = { TEXT("stations"), TEXT("track"), TEXT("stations"), TEXT("trains"), TEXT("trains"), TEXT("which"), TEXT("track") };
	return P[FMath::Clamp(Step, 0, Count - 1)];
}

void FWbSteps::Reset()
{
	Done = 0;
	LineComp = 0;
	CrashBase = -1;
	Visited.Reset();
	CompRevision = ~0ull;
	FinishedAt = -1.0;
	bMenu = false;
}

void FWbSteps::Components(const wbg::Core& C)
{
	if (C.revision() == CompRevision && Comp.Num()) { return; }
	CompRevision = C.revision();
	W = C.width(); H = C.height();
	Comp.Init(0, W * H);
	TArray<uint8> Edges;
	Edges.Init(0, W * H);
	for (int32 y = 0; y < H; ++y) { for (int32 x = 0; x < W; ++x) { Edges[y * W + x] = EdgeMask(C.tile(x, y).pieces); } }
	// bridges and tunnels join their two ends; a depot joins the tile outside its doors
	TMultiMap<int32, int32> Extra;
	for (const wbg::Bridge& B : C.bridges()) { Extra.Add(B.ay * W + B.ax, B.by * W + B.bx); Extra.Add(B.by * W + B.bx, B.ay * W + B.ax); }
	for (const wbg::Tunnel& T : C.tunnels()) { Extra.Add(T.ay * W + T.ax, T.by * W + T.bx); Extra.Add(T.by * W + T.bx, T.ay * W + T.ax); }
	for (const wbg::DepotView& D : C.depots())
	{
		const int32 Nx = D.x + Dx[D.exit & 3], Ny = D.y + Dy[D.exit & 3];
		if (Nx < 0 || Ny < 0 || Nx >= W || Ny >= H) { continue; }
		Extra.Add(D.y * W + D.x, Ny * W + Nx); Extra.Add(Ny * W + Nx, D.y * W + D.x);
	}
	int32 Next = 0;
	TArray<int32> Stack;
	for (int32 i = 0; i < W * H; ++i)
	{
		if (Comp[i] || (!Edges[i] && !Extra.Contains(i))) { continue; }
		Comp[i] = ++Next;
		Stack.Reset();
		Stack.Add(i);
		while (Stack.Num())
		{
			const int32 At = Stack.Pop(EAllowShrinking::No);
			const int32 X = At % W, Y = At / W;
			for (int32 e = 0; e < 4; ++e)
			{
				if (!(Edges[At] & (1 << e))) { continue; }
				const int32 Nx = X + Dx[e], Ny = Y + Dy[e];
				if (Nx < 0 || Ny < 0 || Nx >= W || Ny >= H) { continue; }
				const int32 N = Ny * W + Nx;
				if (Comp[N] || !(Edges[N] & (1 << Opp[e]))) { continue; }
				Comp[N] = Next; Stack.Add(N);
			}
			TArray<int32> Links;
			Extra.MultiFind(At, Links);
			for (int32 N : Links) { if (!Comp[N]) { Comp[N] = Next; Stack.Add(N); } }
		}
	}
}

bool FWbSteps::Check(int32 Step, UWbGame* Game, int32 CrashesSeen)
{
	const wbg::Core& C = Game->Core();
	switch (Step)
	{
	case 0:
	{
		// a station beside a town (any station on a map without towns)
		const std::vector<wbg::Town> Towns = C.towns();
		for (const wbg::StationView& S : C.station_views())
		{
			if (Towns.empty()) { return true; }
			for (const wbg::Town& T : Towns)
			{
				if (S.hi_x >= T.lo_x - 4 && S.lo_x <= T.hi_x + 4 && S.hi_y >= T.lo_y - 4 && S.lo_y <= T.hi_y + 4) { return true; }
			}
		}
		return false;
	}
	case 1:
	{
		// two stations on one network
		Components(C);
		TMap<int32, TSet<uint32>> ByComp;
		for (const wbg::StationView& S : C.station_views())
		{
			for (const wbg::PlatformView& P : S.tiles) { if (const int32 K = CompOf(P.x, P.y)) { ByComp.FindOrAdd(K).Add(S.id); } }
		}
		for (const auto& KV : ByComp) { if (KV.Value.Num() >= 2) { LineComp = KV.Key; return true; } }
		return false;
	}
	case 2:
	{
		Components(C);
		for (const wbg::DepotView& D : C.depots()) { if (LineComp && CompOf(D.x, D.y) == LineComp) { return true; } }
		// the line may have been rebuilt since: any depot on a network with two stations
		LineComp = 0;
		Check(1, Game, CrashesSeen);
		for (const wbg::DepotView& D : C.depots()) { if (LineComp && CompOf(D.x, D.y) == LineComp) { return true; } }
		return false;
	}
	case 3:
		for (const wbg::TrainInfo& T : C.train_infos()) { if (T.has_engine && T.vehicles.size() >= 2) { return true; } }
		return false;
	case 4:
	{
		for (const wbg::TrainInfo& T : C.train_infos())
		{
			if (!T.has_engine) { continue; }
			TSet<uint32> Ordered;
			for (const wbg::Order& O : C.orders(T.id)) { if (O.kind == wbg::OrderKind::Station) { Ordered.Add(O.target); } }
			const TSet<uint32>* V = Visited.Find(T.id);
			if (Ordered.Num() >= 2 && V && V->Num() >= 2) { return true; }
		}
		return false;
	}
	case 5:
	{
		if (CrashBase < 0) { CrashBase = CrashesSeen; }
		if (CrashesSeen > CrashBase) { CrashBase = CrashesSeen; Visited.Reset(); return false; }     // after a crash: again, signalled
		TArray<uint32> Good;
		for (const auto& KV : Visited) { if (KV.Value.Num() >= 2 && C.train(KV.Key).id) { Good.Add(KV.Key); } }
		for (int32 i = 0; i < Good.Num(); ++i)
		{
			for (int32 j = i + 1; j < Good.Num(); ++j) { if (Visited[Good[i]].Intersect(Visited[Good[j]]).Num() > 0) { return true; } }
		}
		return false;
	}
	default:
	{
		// a train's head on a bridge or in a tunnel (between its two ends)
		const std::vector<wbg::Bridge> Bs = C.bridges();
		const std::vector<wbg::Tunnel> Ts = C.tunnels();
		if (Bs.empty() && Ts.empty()) { return false; }
		for (const wbg::Train& T : C.trains(0.0f))
		{
			auto On = [&](int32 Ax, int32 Ay, int32 Bx, int32 By) { return T.head_x >= FMath::Min(Ax, Bx) && T.head_x <= FMath::Max(Ax, Bx) && T.head_y >= FMath::Min(Ay, By) && T.head_y <= FMath::Max(Ay, By); };
			for (const wbg::Bridge& B : Bs) { if (On(B.ax, B.ay, B.bx, B.by)) { return true; } }
			for (const wbg::Tunnel& U : Ts) { if (On(U.ax, U.ay, U.bx, U.by)) { return true; } }
		}
		return false;
	}
	}
}

void FWbSteps::Tick(UWbGame* Game, int32 CrashesSeen)
{
	if (Game->GetSeed() == 0) { return; }     // a loaded game (the demo railway): no steps
	for (const wbg::TrainInfo& T : Game->Core().train_infos())
	{
		if (T.status == wbg::TrainStatus::Standing && T.status_station) { Visited.FindOrAdd(T.id).Add(T.status_station); }
	}
	while (Done < Count && Check(Done, Game, CrashesSeen))
	{
		UE_LOG(LogWb, Display, TEXT("LogWb: first steps: step %d done"), Done + 1);
		++Done;
		bMenu = false;
		if (Done >= Count) { FinishedAt = FPlatformTime::Seconds(); }
	}
}
