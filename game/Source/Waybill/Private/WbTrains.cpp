#include "WbTrains.h"
#include "WbAssets.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbChainDraw.h"     // 2a
#include "WbStandIns.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbLife.h"
#include "WbRail.h"

#include "WbTune.h"
#include "WbAudio.h"     // step 3: the turn's whistles
#include "WbChain.h"
#include "WbFrameGrab.h"     // s3b-sharp

#include "Components/InstancedStaticMeshComponent.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "RenderTimer.h"
#include "RHI.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"

namespace
{
	// the notes of step 1a-assets and 1b-assets.md: the bodies carry no wheels; wheelsets sit on their axles at their radius
	// above the rail top and turn by distance / radius; the engines have two coupling rods on their crank pins.
	enum EMesh { Engine, Wagon, Coach, WheelEngine, WheelSmall, WheelCoach, Rod, Tender, Van, ConRod, Crosshead, WagonTarp, WagonTimber, WagonCrates, LogWagon, LoadLogs, LoadTimber, WagonEmpty,
		GoodsEngine, WheelGoods, GoodsRod, LoadCoal, LoadOre, LoadIron, LoadClay,
		ExpressEngine, ExpressTender, WheelExpress, ExpressRod, HeavyEngine, HeavyTender, WheelHeavy, HeavyRod,
		Wagtail, SwiftHalf, GodwitHalf, Bogie2, Bogie3, TankWagon, CementHopper, WheelDiesel, WheelDieselL, LoadOil, LoadCement, Coach3, NumMeshes };     // step 4a: the Swift's steel coach     // step 4a: the diesels (the twin units' halves), their bogies, the tank wagon, the cement hopper     // step 3: the Lapwing and the Heron with their tenders     // 2a: the chain's wagon and loads; 2b (game-age): the goods engine, coal, ore and iron as loads
	const TCHAR* const Names[NumMeshes] = { TEXT("veh_tank_engine"), TEXT("veh_wagon_coal"), TEXT("veh_coach"), TEXT("veh_wheelset_engine"),
		TEXT("veh_wheelset_small"), TEXT("veh_wheelset_coach"), TEXT("veh_tank_rod"), TEXT("veh_tender_engine"), TEXT("veh_covered_van"),
		TEXT("veh_con_rod"), TEXT("veh_crosshead"), TEXT("veh_wagon_tarp"), TEXT("veh_wagon_timber"), TEXT("veh_wagon_crates"),
		TEXT("veh_wagon_log"), TEXT("veh_load_logs"), TEXT("veh_load_timber"), TEXT("veh_wagon_empty"),
		TEXT("veh_goods_engine"), TEXT("veh_wheelset_goods"), TEXT("veh_goods_rod"), TEXT("veh_load_coal"), TEXT("veh_load_ore"), TEXT("veh_load_iron"), TEXT("veh_load_clay") /* step 3 */,
		TEXT("veh_express_engine"), TEXT("veh_express_tender"), TEXT("veh_wheelset_express"), TEXT("veh_express_rod"),
		TEXT("veh_heavy_engine"), TEXT("veh_heavy_tender"), TEXT("veh_wheelset_heavy"), TEXT("veh_heavy_rod"),
		TEXT("veh_wagtail"), TEXT("veh_swift_half"), TEXT("veh_godwit_half"), TEXT("veh_bogie_2axle"), TEXT("veh_bogie_3axle"), TEXT("veh_tank_wagon"), TEXT("veh_cement_hopper"),
		TEXT("veh_wheelset_diesel"), TEXT("veh_wheelset_diesel_l"), TEXT("veh_load_oil"), TEXT("veh_load_cement"), TEXT("veh_coach3") };

	static_assert(NumMeshes == 45, "AWbTrains::Xf (WbTrains.h) holds NumMeshes * MaxLiveries: change both together");

	// Liveries (1a-assets.md "Liveries", 1b-assets.md van_paint): livery 0 is the mesh's own colours; the others swap
	// painted slots for MI_<slot>__<livery>. Up to two slots a livery.
	constexpr int32 MaxLiveries = 4;
	struct FLivery { const TCHAR* Slot[2]; const TCHAR* Mat[2]; };
	const FLivery EngineLiveries[] = { { { nullptr, nullptr }, { nullptr, nullptr } },
		{ { TEXT("eng_paint"), nullptr }, { TEXT("eng_paint__black"), nullptr } },
		{ { TEXT("eng_paint"), nullptr }, { TEXT("eng_paint__maroon"), nullptr } },
		{ { TEXT("eng_paint"), nullptr }, { TEXT("eng_paint__blue"), nullptr } } };
	const FLivery CoachLiveries[] = { { { nullptr, nullptr }, { nullptr, nullptr } },
		{ { TEXT("coach_lower"), TEXT("coach_upper") }, { TEXT("coach_lower__teak"), TEXT("coach_upper__teak") } },
		{ { TEXT("coach_lower"), nullptr }, { TEXT("coach_lower__green"), nullptr } } };
	const FLivery WagonLiveries[] = { { { nullptr, nullptr }, { nullptr, nullptr } },
		{ { TEXT("wagon_paint"), nullptr }, { TEXT("wagon_paint__red"), nullptr } },
		{ { TEXT("wagon_paint"), nullptr }, { TEXT("wagon_paint__brown"), nullptr } } };
	const FLivery VanLiveries[] = { { { nullptr, nullptr }, { nullptr, nullptr } },
		{ { TEXT("van_paint"), nullptr }, { TEXT("van_paint__grey"), nullptr } },
		{ { TEXT("van_paint"), nullptr }, { TEXT("van_paint__brown"), nullptr } } };

	const FLivery* LiveriesOf(int32 Mesh, int32& Count)
	{
		switch (Mesh)
		{
		case Engine: case Tender: case GoodsEngine: case ExpressEngine: case ExpressTender: case HeavyEngine: case HeavyTender: case SwiftHalf: case GodwitHalf: Count = UE_ARRAY_COUNT(EngineLiveries); return EngineLiveries;
		case Coach: Count = UE_ARRAY_COUNT(CoachLiveries); return CoachLiveries;
		case Wagon: case WagonTarp: case WagonTimber: case WagonCrates: case WagonEmpty: case LogWagon: Count = UE_ARRAY_COUNT(WagonLiveries); return WagonLiveries;
		case Van: Count = UE_ARRAY_COUNT(VanLiveries); return VanLiveries;
		default: Count = 1; return nullptr;
		}
	}

	uint32 Mix(uint32 A, uint32 B)
	{
		uint32 H = A * 0x9E3779B1u ^ (B + 0x7F4A7C15u) * 0x85EBCA77u;
		H ^= H >> 16; H *= 0x7FEB352Du; H ^= H >> 15; H *= 0x846CA68Bu; H ^= H >> 16;
		return H;
	}

	/** A vehicle's livery: one per train for the engine and the coaches (a train in one company's colours), one per
	 *  wagon for goods wagons and vans (mixed, the default colour about half of them). Drawing only. */
	int32 LiveryOf(int32 Mesh, uint32 TrainId, int32 Index)
	{
		int32 N = 1;
		LiveriesOf(Mesh, N);
		if (N <= 1) { return 0; }
		// step 3 (s3-art's contract): the Lapwing in crimson lake (maroon), the Heron in black, engine and tender alike
		if (Mesh == ExpressEngine || Mesh == ExpressTender) { return FMath::Min(N - 1, 2); }
		if (Mesh == HeavyEngine || Mesh == HeavyTender) { return FMath::Min(N - 1, 1); }
		// step 4a (s4a-art-a2): the diesels carry their own colours (no eng_paint slot): livery 0
		if (Mesh == SwiftHalf || Mesh == GodwitHalf) { return 0; }
		// hero-3 (train.livery_spread 1): trains take the liveries in turn, so a busy line always shows several (with the
		// hash two trains of a test could both be maroon and the deep green never show): green, maroon, blue, green,
		// black, maroon, green, blue for the engines, each with a coach livery that sits well with it
		if ((Mesh == Engine || Mesh == Tender || Mesh == GoodsEngine || Mesh == Coach) && FWbTune::Get().F(TEXT("train.livery_spread"), 1.0f) > 0.5f)
		{
			static const int32 EngineTurn[8] = { 0, 2, 3, 0, 1, 2, 0, 3 };
			static const int32 CoachTurn[8] = { 0, 0, 1, 1, 2, 0, 1, 1 };
			const int32 Slot = int32((TrainId + 7u) % 8u);
			return FMath::Min(N - 1, Mesh == Coach ? CoachTurn[Slot] : EngineTurn[Slot]);
		}
		if (Mesh == Engine || Mesh == Tender || Mesh == GoodsEngine || Mesh == Coach) { return int32(Mix(TrainId, Mesh == Coach ? 7u : 3u) % uint32(N)); }
		const uint32 V = Mix(TrainId * 64u + uint32(Index), 11u) % 4u;
		return V < 2u ? 0 : int32(V) - 1;
	}
}

AWbTrains::AWbTrains()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AWbTrains::Init(UWbGame* InGame)
{
	Game = InGame;
	Kinds.SetNum(NumMeshes * MaxLiveries);   // made when first drawn (Comp)
	Puffs = NewObject<UInstancedStaticMeshComponent>(this);
	Puffs->SetupAttachment(RootComponent);
	Puffs->SetStaticMesh(Game->Assets().Mesh(TEXT("fx_steam_puff")));
	Puffs->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Puffs->SetCastShadow(true);
	Puffs->SetMobility(EComponentMobility::Movable);
	Puffs->NumCustomDataFloats = 1;
	Puffs->RegisterComponent();
	if (FWbTune::Get().F(TEXT("steam.niagara"), 1.0f) > 0.5f)
	{
		SteamSystem = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Tiles/Fx/NS_Steam.NS_Steam"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: steam drawn with %s"), SteamSystem ? TEXT("Niagara (NS_Steam)") : TEXT("puffs"));
}

void AWbTrains::Steam(float Dt, const TMap<uint32, FTransform>& Chimneys, const TMap<uint32, float>& Speeds)
{
	// look-b: steam as sunlit puffs left behind in the world, trailing downwind, with soft shadows (WbLife.cpp)
	AWbLife* AirLife = AWbLife::Get(GetWorld());
	if (AirLife && AirLife->Steam(Dt, Chimneys, Speeds, [this](double X, double Y) { return Game->GetLand()->SurfaceLevel(X / Wb::TileUU, -Y / Wb::TileUU) * Wb::LevelUU; }, &SteamBodies)) { return; }
	if (SteamSystem)
	{
		for (const TPair<uint32, FTransform>& C : Chimneys)
		{
			TObjectPtr<UNiagaraComponent>& Fx = SteamFx.FindOrAdd(C.Key);
			if (!Fx)
			{
				Fx = NewObject<UNiagaraComponent>(this);
				Fx->SetupAttachment(RootComponent);
				Fx->SetAsset(SteamSystem);
				Fx->RegisterComponent();
				Fx->Activate(true);
			}
			Fx->SetWorldLocation(C.Value.GetLocation());
		}
		for (auto It = SteamFx.CreateIterator(); It; ++It)
		{
			if (!Chimneys.Contains(It.Key())) { if (It.Value()) { It.Value()->DestroyComponent(); } It.RemoveCurrent(); }
		}
		return;
	}
	const FWbTune& T = FWbTune::Get();
	const float Rate0 = T.F(TEXT("steam.rate_idle"), 2.5f), Rate1 = T.F(TEXT("steam.rate_run"), 9.0f);
	const float Life = T.F(TEXT("steam.life"), 3.2f), Rise = T.F(TEXT("steam.rise_cm"), 320.0f), Size = T.F(TEXT("steam.size_cm"), 38.0f);
	const float Grow = T.F(TEXT("steam.grow"), 3.4f), Alpha = T.F(TEXT("steam.alpha"), 0.85f);
	const FLinearColor Wind = T.C(TEXT("steam.wind_cm"), FLinearColor(60.0f, 25.0f, 0.0f));
	// age, move, drop the spent ones
	for (int32 i = PuffList.Num() - 1; i >= 0; --i)
	{
		FWbPuff& F = PuffList[i];
		F.Age += Dt;
		if (F.Age >= F.Life) { PuffList.RemoveAtSwap(i, 1, EAllowShrinking::No); continue; }
		F.V *= FMath::Exp(-1.1f * Dt);
		F.P += (F.V + FVector(Wind.R, Wind.G, Wind.B) * FMath::Min(1.0f, F.Age)) * Dt;
	}
	// new puffs: a beat while running, a gentle simmer standing still
	for (const TPair<uint32, FTransform>& C : Chimneys)
	{
		const float Speed = Speeds.FindRef(C.Key);
		const float Rate = FMath::Lerp(Rate0, Rate1, FMath::Clamp(Speed / 1500.0f, 0.0f, 1.0f));
		float& Debt = EmitDebt.FindOrAdd(C.Key);
		Debt += Rate * Dt;
		while (Debt >= 1.0f && PuffList.Num() < 1200)
		{
			Debt -= 1.0f;
			FWbPuff F;
			F.P = C.Value.GetLocation() + FVector(Rng.FRandRange(-6.f, 6.f), Rng.FRandRange(-6.f, 6.f), 0.0f);
			F.V = FVector(Rng.FRandRange(-25.f, 25.f), Rng.FRandRange(-25.f, 25.f), Rise * Rng.FRandRange(0.8f, 1.15f));
			F.Life = Life * Rng.FRandRange(0.75f, 1.2f);
			F.Size = Size * Rng.FRandRange(0.8f, 1.2f);
			PuffList.Add(F);
		}
	}
	for (auto It = EmitDebt.CreateIterator(); It; ++It) { if (!Chimneys.Contains(It.Key())) { It.RemoveCurrent(); } }
	TArray<FTransform> X;
	X.Reserve(PuffList.Num());
	for (const FWbPuff& F : PuffList)
	{
		const float t = F.Age / F.Life;
		const float S = F.Size * (0.45f + Grow * FMath::Sqrt(t)) / 100.0f;
		X.Add(FTransform(FRotator(0.0f, F.Size * 7.0f, 0.0f), F.P, FVector(S)));
	}
	PuffMotion.Set(Puffs, X);     // fix-2a: motion vectors (by index: a puff's place in the list shifts only when one is spent)
	for (int32 i = 0; i < PuffList.Num(); ++i)
	{
		const float t = PuffList[i].Age / PuffList[i].Life;
		const float A = Alpha * FMath::SmoothStep(0.0f, 0.08f, t) * FMath::Pow(1.0f - t, 1.6f);
		Puffs->SetCustomDataValue(i, 0, A, i == PuffList.Num() - 1);
	}
}

UInstancedStaticMeshComponent* AWbTrains::Comp(int32 Index)
{
	TObjectPtr<UInstancedStaticMeshComponent>& C = Kinds[Index];
	if (C) { return C; }
	const int32 Mesh = Index / MaxLiveries, Livery = Index % MaxLiveries;
	C = NewObject<UInstancedStaticMeshComponent>(this);
	C->SetupAttachment(RootComponent);
	C->SetStaticMesh((Mesh >= LogWagon && Mesh <= LoadTimber) || Mesh >= GoodsEngine ? AWbChainDraw::PartMesh(Game, Names[Mesh]) : WbStandIns::Mesh(Game, Names[Mesh]));     // 2a, 2b: the chain's stand-ins until the art
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(true);
	C->SetMobility(EComponentMobility::Movable);
	int32 N = 1;
	if (const FLivery* L = LiveriesOf(Mesh, N); L && Livery > 0 && Livery < N)
	{
		for (int32 k = 0; k < 2; ++k)
		{
			if (!L[Livery].Slot[k]) { continue; }
			if (UMaterialInterface* M = Game->Assets().ArtMaterial(L[Livery].Mat[k])) { C->SetMaterialByName(L[Livery].Slot[k], M); }
		}
	}
	C->RegisterComponent();
	return C;
}

void AWbTrains::KeyParts(uint64 VehicleKey)
{
	// fix-2a: every instance added since the last call belongs to this vehicle; its key is the vehicle's and its part's
	// number within the vehicle on that component
	for (int32 k = 0; k < XfKeys.Num(); ++k)
	{
		const int32 First = XfKeys[k].Num();
		for (int32 i = First; i < Xf[k].Num(); ++i) { XfKeys[k].Add(VehicleKey * 256ull + uint64(i - First)); }
	}
}

void AWbTrains::Draw(float Alpha)
{
	for (TArray<FTransform>& X : Xf) { X.Reset(); }
	XfKeys.SetNum(UE_ARRAY_COUNT(Xf));
	Motion.SetNum(UE_ARRAY_COUNT(Xf));
	for (TArray<uint64>& K : XfKeys) { K.Reset(); }
	uint64 PendingKey = 0;
	Engines.Reset();
	SteamEngines.Reset();
	DoorVeh.Reset();
	SteamBodies.Reset();
	const double Rail = AWbRail::RailTopUU();
	TSet<uint32> Seen;
	TraceP.Reset();
	const uint32 TraceId = uint32(FMath::Max(0.0f, FWbTune::Get().F(TEXT("train.trace"), 0.0f)));
	TMap<uint32, FTransform> Chimneys;
	TMap<uint32, float> Speeds;
	const float Dt = FMath::Clamp(float(FApp::GetDeltaTime()), 0.0f, 0.1f);
	// hero-3 (steam.game_time 1): the steam lives in game time, so on Fast (4x) a puff ages, rises and drifts four
	// times as fast and the plume is as long on the land as at Normal (not a ribbon along the whole curve); paused,
	// it keeps the real clock so a standing engine still breathes
	const float DtSteam = Dt * (FWbTune::Get().F(TEXT("steam.game_time"), 1.0f) > 0.5f ? float(FMath::Max(1, Game->GetSpeed())) : 1.0f);
	// A vehicle driving into or out of a depot shows while any of it is outside, and while it is in the shed between
	// its doorway and the back wall (seen through the doors, under the roof): it goes out of sight only when its middle
	// is this far behind the tile's centre (metres along the exit; the shed's back wall is at -7.1 m).
	const double HideM = FWbTune::Get().F(TEXT("depot.hide_m"), -2.8f);
	const wbg::Core& Core = Game->Core();
	// 2a: in a game (not a sandbox) the wagons show what they really carry (FWbChain's cargo, the core's train_cargo)
	const bool bCargo = !Core.sandbox() || FWbTune::Get().F(TEXT("train.cargo_in_sandbox"), 0.0f) > 0.5f;
	for (const wbg::Train& T : Core.trains(Alpha))
	{
		Seen.Add(T.id);
		const wbg::TrainLoad Cargo = bCargo ? Core.train_cargo(T.id) : wbg::TrainLoad();     // 2a
		FVector2D DepotC(0, 0), DepotOut(1, 0);
		if (T.depot)
		{
			const wbg::DepotView Dv = Core.depot_view(T.depot);
			DepotC = FVector2D(Dv.x + 0.5, Dv.y + 0.5);
			DepotOut = FVector2D(FMath::Cos(FMath::DegreesToRadians(Dv.yaw_deg)), FMath::Sin(FMath::DegreesToRadians(Dv.yaw_deg)));
		}
		for (int32 i = 0; i < int32(T.vehicles.size()); ++i)
		{
			// fix-2a: the instances added since the last vehicle began were that vehicle's
			KeyParts(PendingKey);
			PendingKey = uint64(T.id) * 4096ull + uint64(i);
			const wbg::Vehicle& V = T.vehicles[i];
			const FVector P = Wb::ToUE(V.x, V.y, V.z) + FVector(0, 0, Rail);
			if (i == 0) { Engines.Add(T.id, P); }
			if (T.id == TraceId) { TraceP.Add(P); }     // n5-sharp
			if (V.in_depot)
			{
				const double Along = FVector2D::DotProduct(FVector2D(V.x, V.y) - DepotC, DepotOut) * (Wb::TileUU / Wb::CmPerM);
				if (!T.depot || Along < HideM) { continue; }   // behind the depot's doors
			}
			// step 4a: the rear half of a Swift or a Godwit faces backwards: its cab at the train's tail (rule 26)
			const bool bRearHalf = wbg::is_rear_half(V.kind);
			const FTransform Body = bRearHalf ? FTransform(FRotator(-V.pitch_deg, Wb::YawFromMapDeg(V.yaw_deg) + 180.0, 0.0), P) : FTransform(FRotator(V.pitch_deg, Wb::YawFromMapDeg(V.yaw_deg), 0.0), P);
			DoorVeh.Add(FVector(V.x, V.y, V.yaw_deg));
			// 2b (game-age): the coal and the ore wagon are the open wagon with their load, the flat wagon is the bolster
			// wagon with iron (the notes of step 2b-assets section 4); the goods engine is its own
			const bool bOpenKind = V.kind == wbg::VehicleKind::OpenWagon || V.kind == wbg::VehicleKind::CoalWagon || V.kind == wbg::VehicleKind::OreWagon || V.kind == wbg::VehicleKind::ClayWagon;     // step 3: the clay wagon is the open wagon with its clay
			const bool bBolster = V.kind == wbg::VehicleKind::LogWagon || V.kind == wbg::VehicleKind::FlatWagon;
			const int32 K = V.kind == wbg::VehicleKind::TankEngine ? Engine : bOpenKind ? Wagon : V.kind == wbg::VehicleKind::TenderEngine ? Tender
				: V.kind == wbg::VehicleKind::GoodsEngine ? GoodsEngine : V.kind == wbg::VehicleKind::CoveredVan ? Van : bBolster ? LogWagon /* 2a */
				: V.kind == wbg::VehicleKind::ExpressEngine ? ExpressEngine : V.kind == wbg::VehicleKind::ExpressTender ? ExpressTender     // step 3
				: V.kind == wbg::VehicleKind::HeavyEngine ? HeavyEngine : V.kind == wbg::VehicleKind::HeavyTender ? HeavyTender
				// step 4a: the diesels; a twin unit's rear half is its front half's mesh turned round (below)
				: V.kind == wbg::VehicleKind::Wagtail ? Wagtail : (V.kind == wbg::VehicleKind::Swift || V.kind == wbg::VehicleKind::SwiftRear) ? SwiftHalf
				: (V.kind == wbg::VehicleKind::Godwit || V.kind == wbg::VehicleKind::GodwitRear) ? GodwitHalf
				: V.kind == wbg::VehicleKind::TankWagon ? TankWagon : V.kind == wbg::VehicleKind::CementHopper ? CementHopper : Coach;
			const bool bSteamer = K == Engine || K == Tender || K == GoodsEngine || K == ExpressEngine || K == HeavyEngine;     // has a chimney
			// hero-3 (train.wagon_loads): an open wagon shows one of four loads, by the wagon (half of them coal); for show
			// only, there is no cargo yet. A load whose art is not imported falls back to the coal wagon
			int32 BodyMesh = K;
			if (V.kind == wbg::VehicleKind::OpenWagon && !bCargo && FWbTune::Get().F(TEXT("train.wagon_loads"), 1.0f) > 0.5f)
			{
				const uint32 L = Mix(T.id * 64u + uint32(i), 23u) % 20u;
				const int32 Want = L < 10u ? Wagon : L < 14u ? WagonTarp : L < 17u ? WagonTimber : WagonCrates;
				if (Want != Wagon && Game->Assets().Mesh(FName(Names[Want])) && !Game->Assets().IsStandIn(FName(Names[Want]))) { BodyMesh = Want; }
			}
			// 2a: the chain's wagons: empty open wagons, the log wagon, and their loads when they carry something
			const int32 Amount = i < int32(Cargo.vehicles.size()) && Cargo.vehicles[i].carries ? Cargo.vehicles[i].amount : 0;
			if (bCargo && K == Wagon) { BodyMesh = WagonEmpty; }
			if (K == Wagon || K == LogWagon)
			{
				// 2b: the load by the good aboard (in a sandbox, where nothing is carried, by the wagon's kind, for show)
				static const int32 ByGood[9] = { LoadLogs, LoadTimber, LoadCoal, LoadOre, LoadIron, -1, LoadClay, -1, -1 };     // step 3: clay (bricks ride in the closed van)
				int32 Load = -1;
				if (Amount > 0) { const uint8 G = Cargo.vehicles[i].good; Load = G < 9 ? ByGood[G] : -1; }
				else if (!bCargo && V.kind == wbg::VehicleKind::OreWagon) { BodyMesh = WagonEmpty; Load = LoadOre; }
				else if (!bCargo && V.kind == wbg::VehicleKind::FlatWagon) { Load = LoadIron; }
				else if (!bCargo && V.kind == wbg::VehicleKind::LogWagon) { Load = LoadLogs; }
				if (Load >= 0) { Xf[Load * MaxLiveries].Add(Body); }
			}
			// step 4a: a Swift's coaches are the steel coaches in its blue and cream (once the art has them)
			if (K == Coach && !T.vehicles.empty() && T.vehicles[0].kind == wbg::VehicleKind::Swift && Game->Assets().HasArt(FName(Names[Coach3]))) { BodyMesh = Coach3; }
			if ((K == TankWagon || K == CementHopper) && Amount > 0) { Xf[(K == TankWagon ? LoadOil : LoadCement) * MaxLiveries].Add(Body); }     // step 4a: its load mark while loaded
			Xf[BodyMesh * MaxLiveries + LiveryOf(BodyMesh, T.id, i)].Add(Body);
			// hero-3: the body as the steam's clear view sees it: its middle at half height, half its length along it
			SteamBodies.Add(Body.TransformPosition(FVector(0.0, 0.0, 190.0)));
			SteamBodies.Add(Body.GetRotation().GetForwardVector() * (bSteamer ? 430.0 : 380.0));
			if (bSteamer)
			{
				// the chimney top: veh_tank_engine 2.72 m ahead of the middle, 3.92 m above the rail top; veh_tender_engine 3.0 m, 3.96 m;
				// veh_goods_engine 3.05 m, 3.98 m (the notes of step 2b-assets section 5); step 3: the Lapwing 2.98, the Heron 3.05, 3.98
				Chimneys.Add(T.id, FTransform(K == Engine ? FVector(272.0, 0.0, 392.0) : K == Tender ? FVector(300.0, 0.0, 396.0) : K == ExpressEngine ? FVector(298.0, 0.0, 398.0) : FVector(305.0, 0.0, 398.0)) * Body);
				if (const FVector* Last = LastEngine.Find(T.id)) { Speeds.Add(T.id, DtSteam > 0.0f ? float((P - *Last).Size() / DtSteam) : 0.0f); }
				SteamEngines.Add(T.id);
				LastEngine.Add(T.id, P);
			}
			// The distance run, from the core (tiles, the same for every vehicle of the train): turns the wheels.
			const double Run = double(V.travelled) * Wb::TileUU;
			auto Wheels = [&](int32 Mesh, double RadiusCm, std::initializer_list<double> Axles)
			{
				const double Turn = FMath::RadiansToDegrees(Run / RadiusCm);
				for (double Ax : Axles) { Xf[Mesh * MaxLiveries].Add(FTransform(FRotator(-Turn, 0.0, 0.0), FVector(Ax * 100.0, 0.0, RadiusCm)) * Body); }
			};
			auto Rods = [&](double MiddleAxleCm)
			{
				const double T0 = Run / 65.0, R = 28.0, Rr = 65.0;
				Xf[Rod * MaxLiveries].Add(FTransform(FRotator::ZeroRotator, FVector(MiddleAxleCm + R * FMath::Sin(HALF_PI + T0), -100.0, Rr + R * FMath::Cos(HALF_PI + T0))) * Body);
				Xf[Rod * MaxLiveries].Add(FTransform(FRotator(0.0, 180.0, 0.0), FVector(MiddleAxleCm + R * FMath::Sin(T0), 100.0, Rr + R * FMath::Cos(T0))) * Body);
			};
			if (K == Engine)
			{
				Wheels(WheelEngine, 65.0, { -1.55, 0.0, 1.55 });
				Rods(0.0);
				// art-rail: the connecting rods from the middle crank pins to the crossheads, which slide in their bars
				// and push the piston rods (veh_con_rod 170 cm, the cylinders' axis 82 cm above the rail top)
				if (FWbTune::Get().F(TEXT("train.con_rods"), 1.0f) > 0.5f)
				{
					const double T0 = Run / 65.0, R = 28.0, Rr = 65.0, L = 170.0, Zc = 82.0;
					for (int32 Side = 0; Side < 2; ++Side)
					{
						const double A = Side == 0 ? HALF_PI + T0 : T0, Y = Side == 0 ? -112.0 : 112.0;
						const double Px = R * FMath::Sin(A), Pz = Rr + R * FMath::Cos(A);
						const double Xc = Px + FMath::Sqrt(FMath::Max(0.0, L * L - (Zc - Pz) * (Zc - Pz)));
						const double Pitch = FMath::RadiansToDegrees(FMath::Atan2(Zc - Pz, Xc - Px));
						Xf[ConRod * MaxLiveries].Add(FTransform(FRotator(Pitch, 0.0, 0.0), FVector(Px, Y, Pz)) * Body);
						Xf[Crosshead * MaxLiveries].Add(FTransform(FRotator::ZeroRotator, FVector(Xc, Y * 0.985, Zc)) * Body);
					}
				}
			}
			else if (K == Tender)
			{
				// veh_tender_engine's sidecar: coupled wheels at 2.25, 0.70, -0.85, tender wheels at -2.2, -3.25; its rods
				// are the tank engine's moved forward to the middle coupled axle (0.70 m).
				Wheels(WheelEngine, 65.0, { 2.25, 0.70, -0.85 });
				Wheels(WheelSmall, 46.0, { -2.2, -3.25 });
				Rods(70.0);
			}
			else if (K == GoodsEngine)
			{
				// 2b: veh_goods_engine: four coupled axles of radius 0.56 m at 2.66, 1.44, 0.22, -1.00, the tender's at -2.30,
				// -3.30; one rod a side over the four pins, its origin on the third axle's pin, crank radius 0.28 m; inside
				// cylinders, so no connecting rod or crosshead
				Wheels(WheelGoods, 56.0, { 2.66, 1.44, 0.22, -1.00 });
				Wheels(WheelSmall, 46.0, { -2.30, -3.30 });
				const double T0 = Run / 56.0, R = 28.0, Rr = 56.0;
				Xf[GoodsRod * MaxLiveries].Add(FTransform(FRotator::ZeroRotator, FVector(22.0 + R * FMath::Sin(HALF_PI + T0), -100.0, Rr + R * FMath::Cos(HALF_PI + T0))) * Body);
				Xf[GoodsRod * MaxLiveries].Add(FTransform(FRotator(0.0, 180.0, 0.0), FVector(22.0 + R * FMath::Sin(T0), 100.0, Rr + R * FMath::Cos(T0))) * Body);
			}
			else if (K == ExpressEngine || K == HeavyEngine)
			{
				// step 3 (the notes of step 3, "The engines and tenders"): the Lapwing's two drivers (r 0.95) and its
				// leading bogie, one rod a side from the leading driver's pin, inside cylinders; the Heron's four coupled
				// axles (r 0.58) and its pony axle, the rod from the main (second) axle's pin, outside cylinders with the
				// tank engine's connecting rods and crossheads
				const bool bEx = K == ExpressEngine;
				if (bEx) { Wheels(WheelExpress, 95.0, { 0.15, -1.95 }); Wheels(WheelSmall, 46.0, { 3.02, 2.02 }); }
				else { Wheels(WheelHeavy, 58.0, { 2.1, 0.88, -0.34, -1.56 }); Wheels(WheelSmall, 46.0, { 3.25 }); }
				const double Px0 = bEx ? 15.0 : 88.0, Rr = bEx ? 95.0 : 58.0, R = 28.0, T0 = Run / Rr;
				const int32 RodMesh = bEx ? ExpressRod : HeavyRod;
				Xf[RodMesh * MaxLiveries].Add(FTransform(FRotator::ZeroRotator, FVector(Px0 + R * FMath::Sin(HALF_PI + T0), -100.0, Rr + R * FMath::Cos(HALF_PI + T0))) * Body);
				Xf[RodMesh * MaxLiveries].Add(FTransform(FRotator(0.0, 180.0, 0.0), FVector(Px0 + R * FMath::Sin(T0), 100.0, Rr + R * FMath::Cos(T0))) * Body);
				if (!bEx && FWbTune::Get().F(TEXT("train.con_rods"), 1.0f) > 0.5f)
				{
					const double L = 170.0, Zc = 82.0;
					for (int32 Side = 0; Side < 2; ++Side)
					{
						const double A = Side == 0 ? HALF_PI + T0 : T0, Y = Side == 0 ? -108.0 : 108.0;
						const double Px = Px0 + R * FMath::Sin(A), Pz = Rr + R * FMath::Cos(A);
						const double Xc = Px + FMath::Sqrt(FMath::Max(0.0, L * L - (Zc - Pz) * (Zc - Pz)));
						const double Pitch = FMath::RadiansToDegrees(FMath::Atan2(Zc - Pz, Xc - Px));
						Xf[ConRod * MaxLiveries].Add(FTransform(FRotator(Pitch, 0.0, 0.0), FVector(Px, Y, Pz)) * Body);
						Xf[Crosshead * MaxLiveries].Add(FTransform(FRotator::ZeroRotator, FVector(Xc, Y * 0.985, Zc)) * Body);
					}
				}
			}
			else if (K == Wagtail || K == SwiftHalf || K == GodwitHalf)
			{
				// step 4a (s4a-art's contract, the notes of step 4a): the bogies turn about Z with the track under them,
				// each yawed toward the neighbour on its side by how far out it sits (the track's turn there); its
				// wheelsets turn by distance inside it. The Wagtail: two-axle bogies at +-2.05 m, wheels r 0.50 at +-1.0;
				// a twin unit's half: one three-axle bogie under its cab end at +0.9 m, wheels at 0, +-1.65 (Swift, r 0.50)
				// or +-1.7 (Godwit, r 0.56). The rear half's frame is turned round, so its +X looks to the train's tail
				const int32 BogieMesh = K == Wagtail ? Bogie2 : Bogie3;
				const int32 WheelMesh = K == GodwitHalf ? WheelDieselL : WheelDiesel;
				const double R = K == GodwitHalf ? 56.0 : 50.0;
				const TArray<double> At = K == Wagtail ? TArray<double>{ 2.05, -2.05 } : TArray<double>{ 0.9 };
				const TArray<double> Ax = K == Wagtail ? TArray<double>{ -1.0, 1.0 } : K == GodwitHalf ? TArray<double>{ -1.7, 0.0, 1.7 } : TArray<double>{ -1.65, 0.0, 1.65 };
				const double Spin = FMath::RadiansToDegrees(Run / R);
				for (const double Bx : At)
				{
					const bool bAhead = (Bx > 0.0) != bRearHalf;     // toward the train's front
					const int32 Ni = bAhead ? i - 1 : i + 1;
					double Turn = 0.0;
					if (Ni >= 0 && Ni < int32(T.vehicles.size())) { Turn = FMath::FindDeltaAngleDegrees(double(V.yaw_deg), double(T.vehicles[Ni].yaw_deg)) * (FMath::Abs(Bx) / 8.0); }
					const FTransform Bogie = FTransform(FRotator(0.0, -Turn, 0.0), FVector(Bx * 100.0, 0.0, 0.0)) * Body;
					Xf[BogieMesh * MaxLiveries].Add(Bogie);
					for (const double Wx : Ax) { Xf[WheelMesh * MaxLiveries].Add(FTransform(FRotator(-Spin, 0.0, 0.0), FVector(Wx * 100.0, 0.0, R)) * Bogie); }
				}
			}
			else if (K == TankWagon || K == CementHopper) { Wheels(WheelSmall, 46.0, { -1.9, 1.9 }); }     // step 4a: two-axle wagons
			else if (K == ExpressTender) { Wheels(WheelSmall, 46.0, { 2.45, 0.0, -2.45 }); }     // step 3: six wheels
			else if (K == HeavyTender) { Wheels(WheelSmall, 46.0, { 2.95, 1.95, -1.95, -2.95 }); }     // step 3: two bogies
			else if (K == Wagon || K == Van || K == LogWagon) { Wheels(WheelSmall, 46.0, { -1.9, 1.9 }); }     // 2a: the log wagon
			else { Wheels(WheelCoach, 47.5, { -2.2, 2.2 }); }
		}
	}
	KeyParts(PendingKey);
	for (auto It = LastEngine.CreateIterator(); It; ++It) { if (!Seen.Contains(It.Key())) { It.RemoveCurrent(); } }
	// hero-3: for captures, `wb.Set train.cam_follow <train id>` keeps the camera's focus on that engine (0: off), the
	// engine train.cam_ahead_m behind the middle of the view, so the train fills it, train.cam_tiles across
	if (const int32 Follow = int32(FWbTune::Get().F(TEXT("train.cam_follow"), 0.0f)); Follow > 0 && Game->GetRig())
	{
		if (const FTransform* C = Chimneys.Find(uint32(Follow)))
		{
			const FVector P = C->GetLocation() - C->GetRotation().GetForwardVector() * (FWbTune::Get().F(TEXT("train.cam_ahead_m"), 12.0f) * 100.0f);
			AWbCameraRig* R = Game->GetRig();
			R->Place(FVector2D(P.X / Wb::TileUU, -P.Y / Wb::TileUU), R->GetView().Yaw, FWbTune::Get().F(TEXT("train.cam_tiles"), 12.0f));
		}
	}
	// 2b (game-age): a train out of coal crawls with thin steam (told apart at a glance): the steam is told which
	// step 3: the turn of an age: every engine in view gives one whistle and a burst of steam, one after another between
	// turn.whistle_at_s and turn.whistle_end_s (each engine its own moment, by its id)
	{
		const FWbTurn& Tn = Game->Chain().Turn();
		if (Tn.Serial != TurnSerialSeen) { TurnSerialSeen = Tn.Serial; TurnWhistled.Reset(); }
		if (Tn.bOn && !Tn.bSkipped && Game->GetRig())
		{
			const float W0 = Tn.B.WhistleAt, W1 = Tn.B.WhistleEnd;     // step 4a: the turn's own moments
			const FVector Focus = Game->GetRig()->GetView().Focus;
			const double Near = Game->GetRig()->TilesAcross() * Wb::TileUU * 0.6;
			for (const auto& E : Engines)
			{
				if (TurnWhistled.Contains(E.Key) || !SteamEngines.Contains(E.Key) || FVector::Dist2D(E.Value, Focus) > Near) { continue; }     // step 4a: the steam engines greet the new age (a diesel has no whistle)
				const float At = W0 + (W1 - W0 - 0.4f) * float((E.Key * 2654435761u) % 1000u) / 1000.0f;
				if (Tn.T < At) { continue; }
				TurnWhistled.Add(E.Key);
				UWbAudio::Cue(TEXT("train/steam_whistle"), E.Value, 0.8f, E.Key);
				UWbAudio::Cue(TEXT("age2/steam_burst"), E.Value, 0.7f, E.Key);
				AWbLife::Burst.Add(E.Key, FPlatformTime::Seconds() + 0.8);
			}
		}
	}
	AWbLife::ThinSteam.Reset();
	for (const wbg::TrainInfo& Ti : Core.train_infos()) { if (Ti.crawling) { AWbLife::ThinSteam.Add(Ti.id); } }
	Steam(DtSteam, Chimneys, Speeds);
	Doors(Dt);
	Drawn = 0;
	for (int32 k = 0; k < NumMeshes * MaxLiveries; ++k)
	{
		const int32 Mesh = k / MaxLiveries;
		if (Mesh <= Coach || Mesh == Tender || Mesh == Van || (Mesh >= WagonTarp && Mesh != WheelGoods && Mesh != GoodsRod && Mesh != Bogie2 && Mesh != Bogie3 && Mesh != WheelDiesel && Mesh != WheelDieselL && Mesh != LoadOil && Mesh != LoadCement)) { Drawn += Xf[k].Num(); }
		if (!Kinds[k] && Xf[k].Num() == 0) { continue; }
		// fix-2a: with last frame's transforms, by each part's key, so the upscaler sees them move (no smear)
		Motion[k].Set(Comp(k), Xf[k], &XfKeys[k]);
	}
}

void AWbTrains::TraceFrame(float Dt, float Alpha)
{
	// n5-sharp: one line a frame while train.trace names a train; written out every 120 lines (and appended)
	FWbFrameGrab* Grab = FWbFrameGrab::IfAny();     // s3b-sharp: the real-time grab hands its finished frames on
	if (Grab) { Grab->TickGame(); }
	if (TraceP.Num() == 0 || !Game->GetRig()) { return; }
	const AWbCameraRig* R = Game->GetRig();
	const FVector Eye = R->GetActorLocation();
	const float GameMs = FPlatformTime::ToMilliseconds(GGameThreadTime), RenderMs = FPlatformTime::ToMilliseconds(GRenderThreadTime), GpuMs = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
	// a slow frame is named in the log, so it lines up with what else the log says happened then
	if (Dt > 0.03f) { UE_LOG(LogWb, Display, TEXT("LogWb: trace: slow frame %.1f ms (game %.1f, render %.1f, gpu %.1f)"), Dt * 1000.0f, GameMs, RenderMs, GpuMs); }
	FString L = FString::Printf(TEXT("%d,%.6f,%.3f,%.4f,%d,%.2f,%.2f,%.2f"), int32(FWbTune::Get().F(TEXT("train.trace_part"), 0.0f)), FPlatformTime::Seconds(), Dt * 1000.0f, Alpha, Game->GetSpeed(), Eye.X, Eye.Y, Eye.Z);
	L += FString::Printf(TEXT(",%.2f,%.2f,%.2f"), GameMs, RenderMs, GpuMs);
	for (const FVector& P : TraceP)
	{
		FVector2f Px(-1.0f, -1.0f);
		R->Project(P + FVector(0.0, 0.0, 150.0), Px);
		L += FString::Printf(TEXT(",%.3f,%.3f"), Px.X, Px.Y);
	}
	// s3b-sharp: the grab's crop follows train.grab_vehicle of the traced train (its middle at 1.5 m above the rail)
	if (Grab && Grab->IsBusy())
	{
		const int32 Gv = FMath::Clamp(int32(FWbTune::Get().F(TEXT("train.grab_vehicle"), 1.0f)), 0, TraceP.Num() - 1);
		FVector2f Px(-1.0f, -1.0f);
		if (FWbTune::Get().F(TEXT("train.grab_still"), 0.0f) < 0.5f && R->Project(TraceP[Gv] + FVector(0.0, 0.0, 150.0), Px)) { Grab->SetCentre(Px, L); }
		else { Grab->SetCentre(FVector2f(-2.0f, -2.0f), L); }
	}
	TraceText += L + TEXT("\n");
	if (++TraceLines % 120 == 0)
	{
		FFileHelper::SaveStringToFile(TraceText, *(Wb::OutDir() / TEXT("trace.csv")), FFileHelper::EEncodingOptions::AutoDetect, &IFileManager::Get(), FILEWRITE_Append);
		TraceText.Reset();
	}
}

bool AWbTrains::EnginePos(uint32 Id, FVector& Out) const
{
	if (const FVector* P = Engines.Find(Id)) { Out = *P; return true; }
	return false;
}

void AWbTrains::Doors(float Dt)
{
	// art-rail (day 2026-11-22): the depot's two door leaves (depot_door_l, _r from art/blender/tiles/station.py
	// depot_door, origin on the hinge) stand shut and swing open while a vehicle on the depot's road is near
	// its doorway, heading along it; a train parked inside (not drawn) keeps them shut. Drawing only.
	const FWbTune& T = FWbTune::Get();
	if (T.F(TEXT("depot.doors"), 1.0f) < 0.5f) { return; }
	const double ReachT = T.F(TEXT("depot.door_reach_t"), 1.6f), Swing = T.F(TEXT("depot.door_s"), 1.4f), Hold = T.F(TEXT("depot.door_hold_s"), 1.2f);
	const double OpenDeg = T.F(TEXT("depot.door_open_deg"), 135.0f);
	if (!DoorComp[0])
	{
		for (int32 k = 0; k < 2; ++k)
		{
			UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
			C->SetupAttachment(RootComponent);
			C->SetStaticMesh(WbStandIns::Mesh(Game, k == 0 ? TEXT("depot_door_l") : TEXT("depot_door_r")));
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(true);
			C->SetMobility(EComponentMobility::Movable);
			C->RegisterComponent();
			DoorComp[k] = C;
		}
	}
	TArray<FTransform> X[2];
	TSet<uint32> Live;
	for (const wbg::DepotView& Dv : Game->Core().depots())
	{
		Live.Add(Dv.id);
		const FVector2D C(Dv.x + 0.5, Dv.y + 0.5);
		const FVector2D Out(FMath::Cos(FMath::DegreesToRadians(Dv.yaw_deg)), FMath::Sin(FMath::DegreesToRadians(Dv.yaw_deg)));
		bool bNear = false;
		for (const FVector& V : DoorVeh)
		{
			const FVector2D D = FVector2D(V.X, V.Y) - C;
			const double Along = FVector2D::DotProduct(D, Out), Across = FMath::Abs(D.X * Out.Y - D.Y * Out.X);
			const double Align = FMath::Abs(FMath::Cos(FMath::DegreesToRadians(V.Z - Dv.yaw_deg)));
			if (Along > -0.5 && Along < ReachT && Across < 0.35 && Align > 0.6) { bNear = true; break; }
		}
		FWbDoor& St = DoorState.FindOrAdd(Dv.id);
		St.Since = bNear ? 0.0f : St.Since + Dt;
		const float Target = (bNear || St.Since < Hold) && St.Seen ? 1.0f : 0.0f;
		St.Open = FMath::FInterpConstantTo(St.Open, Target, Dt, 1.0f / FMath::Max(0.1f, float(Swing)));
		St.Grow = St.Seen ? FMath::Min(1.0f, St.Grow + Dt / 0.5f) : 0.0f;     // a new depot's doors grow in with it, no pop
		St.Seen = true;
		// eased in and out
		const float E = FMath::InterpEaseInOut(0.0f, 1.0f, St.Open, 2.0f);
		const FTransform Shed(FRotator(0.0, Wb::YawFromMapDeg(Dv.yaw_deg), 0.0), Wb::ToUE(Dv.x + 0.5, Dv.y + 0.5, Dv.z));
		const float G = FMath::InterpEaseOut(0.0f, 1.0f, St.Grow, 2.0f);
		for (int32 k = 0; k < 2; ++k)
		{
			const double S = k == 0 ? 1.0 : -1.0;     // _l stands at Blender +Y (Unreal -Y) and opens to yaw -135
			const FTransform Leaf(FRotator(0.0, -S * OpenDeg * E, 0.0), FVector(612.0, -S * 200.0, 0.0), FVector(1.0, 1.0, FMath::Max(0.01f, G)));
			X[k].Add(Leaf * Shed);
		}
	}
	for (auto It = DoorState.CreateIterator(); It; ++It) { if (!Live.Contains(It.Key())) { It.RemoveCurrent(); } }
	for (int32 k = 0; k < 2; ++k)
	{
		DoorMotion[k].Set(DoorComp[k], X[k]);     // fix-2a: motion vectors for the swinging leaves
	}
}
