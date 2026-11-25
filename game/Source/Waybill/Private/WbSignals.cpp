#include "WbSignals.h"
#include "WbAssets.h"
#include "WbAudio.h"
#include "WbChain.h"     // step 4a: the age (colour lights from the third) and the turn's flick
#include "WbTrains.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbRail.h"
#include "WbStandIns.h"
#include "WbTools.h"
#include "WbTune.h"
#include "Ui/WbHud.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	// Piece lines inside a tile: the W, E, S, N edge middles; each piece from its first edge to its second.
	const FVector2D Mid[4] = { FVector2D(0.0, 0.5), FVector2D(1.0, 0.5), FVector2D(0.5, 0.0), FVector2D(0.5, 1.0) };
	const int32 From[6] = { 0, 2, 2, 2, 0, 1 };
	const int32 To[6] = { 1, 3, 0, 1, 3, 3 };

	const TCHAR* const PostNames[6] = { TEXT("sg_block_post"), TEXT("sg_entry_post"), TEXT("sg_exit_post"), TEXT("sg_combo_post"), TEXT("sg_path_post"), TEXT("sg_path_oneway_post") };
	const TCHAR* ArmName(uint8 Kind) { return Kind >= 4 ? TEXT("sg_path_arm") : TEXT("sg_block_arm"); }
	const FVector Spindle(-26.0, 260.0, 560.0);      // in the post's frame (cm)
	const FVector LampC(-24.0, 215.0, 560.0);        // the lamp glass's middle in the post's frame (cm)
	// step 4a (the notes of step 4a-third-age section 6, rule 26 "Signals of the third age"): from the third age every signal
	// is drawn as a colour light, the same kinds and aspects; the art's sig_light_<kind> stands where the post stood
	const TCHAR* const LightNames[6] = { TEXT("sig_light_block"), TEXT("sig_light_entry"), TEXT("sig_light_exit"), TEXT("sig_light_combo"), TEXT("sig_light_path"), TEXT("sig_light_path_oneway") };

	uint64 HeadKey(int32 X, int32 Y, uint8 Piece, uint8 Dir) { return ((uint64(uint32(X)) * 65536ull + uint64(uint32(Y))) * 8ull + Piece) * 2ull + Dir; }

	double SegDist(const FVector2D& P, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D D = B - A;
		const double T = FMath::Clamp(FVector2D::DotProduct(P - A, D) / FMath::Max(D.SizeSquared(), 1e-9), 0.0, 1.0);
		return FVector2D::Distance(P, A + D * T);
	}

	FName VehicleMesh(wbg::VehicleKind K)
	{
		switch (K)
		{
		case wbg::VehicleKind::TankEngine: return TEXT("veh_tank_engine");
		case wbg::VehicleKind::OpenWagon: return TEXT("veh_wagon_coal");
		case wbg::VehicleKind::Coach: return TEXT("veh_coach");
		case wbg::VehicleKind::TenderEngine: return TEXT("veh_tender_engine");
		default: return TEXT("veh_covered_van");
		}
	}

	/** A small hash for the wreck's tumble (drawing only). */
	float Hash01(uint32 A, uint32 B) { uint32 H = A * 2654435761u ^ (B + 0x9E3779B9u) * 2246822519u; H ^= H >> 15; H *= 2246822519u; H ^= H >> 13; return float(H & 0xFFFF) / 65535.0f; }


}

AWbSignals::AWbSignals()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

const TCHAR* AWbSignals::KindName(wbg::SignalKind K)
{
	switch (K)
	{
	case wbg::SignalKind::Block: return TEXT("Block signal");
	case wbg::SignalKind::Entry: return TEXT("Entry pre-signal");
	case wbg::SignalKind::Exit: return TEXT("Exit pre-signal");
	case wbg::SignalKind::Combo: return TEXT("Combo pre-signal");
	case wbg::SignalKind::Path: return TEXT("Path signal");
	default: return TEXT("One-way path signal");
	}
}

// ------------------------------------------------------------------------------------------------ meshes

UStaticMesh* AWbSignals::MeshFor(FName Name)
{
	FWbAssets& A = Game->Assets();
	UStaticMesh* Art = A.Mesh(Name);
	if (!A.IsStandIn(Name)) { return Art; }
	if (const TStrongObjectPtr<UStaticMesh>* Found = MyMeshes.Find(Name)) { return Found->Get(); }
	// Stand-ins by the art's contract (the notes of step 1c-assets): Blender axes (x along, y left, z up), metres; the post
	// stands on the right of its trains (y -2.6 m).
	const FString N = Name.ToString();
	const FColor Cream(205, 195, 170), DarkGreen(40, 62, 46), Red(160, 30, 26), White(232, 228, 214), Yellow(226, 178, 40), Blue(52, 92, 168), Black(26, 26, 28), Stone(128, 124, 116), Gilt(176, 140, 64);
	FWbKit K;
	UMaterialInterface* Mat = A.LitMaterial();
	if (N.EndsWith(TEXT("_post")))
	{
		const bool bPath = N.StartsWith(TEXT("sg_path"));
		const float Top = bPath ? 7.6f : 6.85f;
		K.Box(FVector3f(0, -2.6f, -0.24f), FVector3f(0.7f, 0.7f, 0.72f), Stone);
		K.Box(FVector3f(0, -2.6f, Top * 0.5f), FVector3f(bPath ? 0.34f : 0.24f, bPath ? 0.34f : 0.24f, Top), bPath ? DarkGreen : Cream);
		K.Box(FVector3f(0, -2.6f, Top + 0.06f), FVector3f(0.34f, 0.34f, 0.12f), bPath ? Gilt : Black);
		// the lamp's housing behind the glass, and its bracket towards the track
		K.Box(FVector3f(-0.1f, -2.15f, 5.6f), FVector3f(0.22f, 0.34f, 0.4f), Black);
		K.Box(FVector3f(-0.05f, -2.4f, 5.6f), FVector3f(0.1f, 0.4f, 0.08f), Black);
		if (bPath)
		{
			K.Box(FVector3f(0.05f, -2.6f, 5.0f), FVector3f(0.9f, 0.9f, 0.08f), DarkGreen);      // the lamp platform
			K.Box(FVector3f(0.25f, -2.6f, 2.5f), FVector3f(0.06f, 0.4f, 5.0f), DarkGreen);      // the ladder
		}
		if (N.Contains(TEXT("entry")) || N.Contains(TEXT("combo")))
		{
			K.Box(FVector3f(-0.16f, -2.6f, 4.55f), FVector3f(0.05f, 1.0f, 1.0f), Yellow);
			K.Box(FVector3f(0, -2.6f, 4.0f), FVector3f(0.28f, 0.28f, 0.25f), Yellow);
		}
		if (N.Contains(TEXT("exit")) || N.Contains(TEXT("combo")))
		{
			K.Box(FVector3f(-0.16f, -2.6f, 3.1f), FVector3f(0.05f, 0.9f, 0.9f), Blue);
			K.Box(FVector3f(0, -2.6f, 2.5f), FVector3f(0.28f, 0.28f, 0.25f), Blue);
		}
		if (N.Contains(TEXT("oneway")))
		{
			// a white arrow lying flat on top of the post, pointing +X: the way trains may pass
			K.Box(FVector3f(-0.2f, -2.6f, Top + 0.2f), FVector3f(1.0f, 0.22f, 0.06f), White);
			K.Tri(FVector3f(0.3f, -2.25f, Top + 0.235f), FVector3f(0.8f, -2.6f, Top + 0.235f), FVector3f(0.3f, -2.95f, Top + 0.235f), White);
			K.Tri(FVector3f(0.3f, -2.95f, Top + 0.165f), FVector3f(0.8f, -2.6f, Top + 0.165f), FVector3f(0.3f, -2.25f, Top + 0.165f), White);
			K.Box(FVector3f(-0.16f, -2.6f, 4.3f), FVector3f(0.05f, 0.7f, 0.35f), White);
		}
	}
	else if (N == TEXT("sg_block_arm") || N == TEXT("sg_path_arm"))
	{
		const bool bPath = N == TEXT("sg_path_arm");
		// the blade reaches outward (Blender -Y) from 0.15 m to 2.15 m off the spindle; the spectacle inward
		K.Box(FVector3f(0, -1.15f, 0.0f), FVector3f(0.06f, 2.0f, 0.34f), bPath ? White : Red);
		K.Box(FVector3f(-0.035f, -1.75f, 0.0f), FVector3f(0.01f, 0.2f, 0.34f), bPath ? Black : White);
		if (bPath) { K.Box(FVector3f(0, -2.2f, 0.0f), FVector3f(0.06f, 0.12f, 0.24f), White); }
		K.Box(FVector3f(0, 0.3f, -0.05f), FVector3f(0.05f, 0.5f, 0.5f), Black);
		K.Box(FVector3f(0.05f, 0, 0), FVector3f(0.12f, 0.12f, 0.12f), Black);     // the spindle
	}
	else if (N == TEXT("sg_lamp_red") || N == TEXT("sg_lamp_green"))
	{
		K.Box(FVector3f(-0.24f, -2.15f, 5.6f), FVector3f(0.12f, 0.24f, 0.24f), FColor::White);
		Mat = A.GhostMaterial();
	}
	else if (N == TEXT("sg_lamp_back"))
	{
		// a dark disc behind the glass, so the lamp stands off the grass at every zoom (ours, drawn with the lamp)
		K.Prism(FVector3f(-0.17f, -2.15f, 5.6f), 0.21f, 0.07f, 14, FColor(14, 14, 16), true);
	}
	else if (N == TEXT("sg_band"))
	{
		// the reserved path's soft band: one metre along, the ballast's width
		K.Box(FVector3f(0, 0, 0), FVector3f(1.0f, 2.7f, 0.03f), FColor::White);
		Mat = A.GhostMaterial();
	}
	else { return Art; }
	UStaticMesh* M = K.Build(GetTransientPackage(), Mat);
	MyMeshes.Add(Name, TStrongObjectPtr<UStaticMesh>(M));
	return M;
}

bool AWbSignals::LightsNow() const
{
	// the third age (FWbChain::Age() 2) on, and only once the art's colour lights are imported (no stand-in lights; the
	// semaphores stay until then); signal.lights 1 forces them (stand-ins) for a test, 0 keeps the semaphores
	if (!Game || !Game->Chain().IsAge() || Game->Chain().IsSandbox()) { return false; }
	const FWbTurn& Tn = Game->Chain().Turn();
	const bool bAge3 = Game->Chain().Age() >= 2 || (Tn.bSignals && !Tn.bReal && Tn.Serial > 0);     // (a script's staged turn into the third age too)
	const float Force = FWbTune::Get().F(TEXT("signal.lights"), -1.0f);
	if (Force >= 0.0f) { return Force > 0.5f && bAge3; }
	return bAge3 && Game->Assets().HasArt(TEXT("sig_light_block"));
}

FVector AWbSignals::LightLampC() const
{
	// the lit lamp's middle in the colour light's frame (the art's contract, signal.light_lamp_cm; cm, the post's frame)
	const FLinearColor C = FWbTune::Get().C(TEXT("signal.light_lamp_cm"), FLinearColor(-24.0f, 215.0f, 470.0f));
	return FVector(C.R, C.G, C.B);
}

UMaterialInterface* AWbSignals::LampMaterial(bool bGreen)
{
	// Our own glow, not the art's: the art's glass (Glow 14) burnt out to white at a distance, showing neither red nor
	// green. An unlit colour of modest intensity keeps its hue through the tone mapping (signal.lamp_glow).
	return bGreen ? LampGreen.Get() : LampRed.Get();
}

UInstancedStaticMeshComponent* AWbSignals::Comp(FName Key, TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>>& Set, UMaterialInterface* Override, bool bShadow, int32 CustomFloats)
{
	if (TObjectPtr<UInstancedStaticMeshComponent>* Found = Set.Find(Key)) { return Found->Get(); }
	// the key is the mesh's name, or "<mesh>|<variant>" (the ghost's ok and red sets)
	const FString KeyS = Key.ToString();
	int32 Bar = INDEX_NONE;
	const FString MeshName = KeyS.FindChar(TEXT('|'), Bar) ? KeyS.Left(Bar) : KeyS;
	UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
	C->SetupAttachment(RootComponent);
	C->SetStaticMesh(MeshFor(FName(*MeshName)));
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(bShadow);
	C->SetMobility(EComponentMobility::Movable);
	C->NumCustomDataFloats = CustomFloats;
	if (Override) { const int32 N = FMath::Max(1, C->GetNumMaterials()); for (int32 i = 0; i < N; ++i) { C->SetMaterial(i, Override); } }
	C->RegisterComponent();
	Set.Add(Key, C);
	return C;
}

void AWbSignals::SetAll(UInstancedStaticMeshComponent* C, const TArray<FTransform>& Xf)
{
	if (!C) { return; }
	// fix-2a: with last frame's transforms, so a moving arm, a tumbling wreck or a rising puff has motion vectors
	MotionOf.FindOrAdd(C).Set(C, Xf);
}

void AWbSignals::Init(UWbGame* InGame)
{
	Game = InGame;
	if (UMaterialInterface* G = Game->Assets().GhostMaterial())
	{
		auto Make = [&](const FLinearColor& C, float Op) { UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(G, this); M->SetVectorParameterValue(TEXT("Color"), C); M->SetScalarParameterValue(TEXT("Opacity"), Op); return M; };
		const FWbTune& T = FWbTune::Get();
		GhostOk = Make(FLinearColor(0.8f, 0.96f, 1.0f), 0.6f);
		GhostRed = Make(FLinearColor(1.0f, 0.25f, 0.18f), 0.55f);
		BandMid = Make(T.C(TEXT("signal.band_color"), FLinearColor(1.0f, 0.86f, 0.5f)), T.F(TEXT("signal.band_alpha"), 0.42f));
		const float Glow = T.F(TEXT("signal.lamp_glow"), 1.5f);
		LampRed = Make(T.C(TEXT("signal.lamp_red"), FLinearColor(1.0f, 0.05f, 0.02f)) * Glow, 1.0f);
		LampGreen = Make(T.C(TEXT("signal.lamp_green"), FLinearColor(0.06f, 0.85f, 0.22f)) * Glow, 1.0f);
	}
	// fix-2a: the band is a ribbon of its own (DrawBand), no longer a mesh
	// crash smoke: the steam puff, dark (M_TileSteam: Tint, alpha in custom data 0)
	UStaticMesh* PuffMesh = Game->Assets().Mesh(TEXT("fx_steam_puff"));
	Smoke = NewObject<UInstancedStaticMeshComponent>(this);
	Smoke->SetupAttachment(RootComponent);
	Smoke->SetStaticMesh(PuffMesh);
	Smoke->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Smoke->SetCastShadow(true);
	Smoke->SetMobility(EComponentMobility::Movable);
	Smoke->NumCustomDataFloats = 1;
	if (PuffMesh && PuffMesh->GetMaterial(0))
	{
		SmokeMid = UMaterialInstanceDynamic::Create(PuffMesh->GetMaterial(0), this);
		SmokeMid->SetVectorParameterValue(TEXT("Tint"), FWbTune::Get().C(TEXT("crash.smoke_tint"), FLinearColor(0.16f, 0.15f, 0.14f)));
		Smoke->SetMaterial(0, SmokeMid);
	}
	Smoke->RegisterComponent();
	// the placing puff: the steam puff in the build animation's dust colour
	Dust = NewObject<UInstancedStaticMeshComponent>(this);
	Dust->SetupAttachment(RootComponent);
	Dust->SetStaticMesh(PuffMesh);
	Dust->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Dust->SetCastShadow(false);
	Dust->SetMobility(EComponentMobility::Movable);
	Dust->NumCustomDataFloats = 1;
	if (PuffMesh && PuffMesh->GetMaterial(0))
	{
		DustMid = UMaterialInstanceDynamic::Create(PuffMesh->GetMaterial(0), this);
		DustMid->SetVectorParameterValue(TEXT("Tint"), FWbTune::Get().C(TEXT("anim.dust_tint"), FLinearColor(0.62f, 0.55f, 0.44f)));
		Dust->SetMaterial(0, DustMid);
	}
	Dust->RegisterComponent();
}

void AWbSignals::DrawDust(float Dt)
{
	TArray<FTransform> X;
	TArray<float> A;
	for (int32 i = DustPuffs.Num() - 1; i >= 0; --i)
	{
		FPuff& P = DustPuffs[i];
		P.Age += Dt;
		if (P.Age >= P.Life) { DustPuffs.RemoveAtSwap(i, 1, EAllowShrinking::No); continue; }
		P.V *= FMath::Exp(-5.0f * Dt);
		P.P += P.V * Dt;
	}
	for (const FPuff& P : DustPuffs)
	{
		const float T = P.Age / P.Life;
		const float S = P.Size / 100.0f * (0.7f + 0.8f * FMath::Sqrt(T));
		X.Add(FTransform(FRotator(0, P.Size, 0), P.P, FVector(S, S, S * 0.6f)));
		A.Add(0.9f * FMath::SmoothStep(0.0f, 0.08f, T) * FMath::Pow(1.0f - T, 1.2f));
	}
	SetAll(Dust, X);
	for (int32 i = 0; i < A.Num(); ++i) { Dust->SetCustomDataValue(i, 0, A[i], i == A.Num() - 1); }
}

void AWbSignals::Reset()
{
	Heads.Reset();
	Puffs.Reset();
	DustPuffs.Reset();
	bNoSignalHintDone = bNoSignalHintShown = false;
	// stations already served when a game is loaded (the demo railway) are no news
	Arrived.Reset();
	if (Game) { for (const wbg::Station& St : Game->Core().stations()) { Arrived.Add(St.id); } }
	bCardsDirty = true;
	SeenWrecks.Reset();
	News.Reset();
	Dismissed.Reset();
	CardBorn.Reset();
	bFirst = true;
	SeenRevision = SeenTick = ~0ull;
	ClearGhost();
}

// ------------------------------------------------------------------------------------------------ placing

bool AWbSignals::PostXf(const wbg::Core& C, int32 X, int32 Y, uint8 Piece, uint8 Dir, FTransform& Out)
{
	if (Piece >= 6 || X < 0 || Y < 0 || X >= C.width() || Y >= C.height()) { return false; }
	const FVector2D A = Mid[From[Piece]], B = Mid[To[Piece]];
	const FVector2D M = FVector2D(X, Y) + (A + B) * 0.5;
	FVector2D D = (B - A).GetSafeNormal();
	if (Dir) { D = -D; }
	// the formation's height there: the track part nearest the chord's middle
	thread_local std::vector<wbg::Part> Parts;
	Parts.clear();
	C.tile_parts(X, Y, Parts);
	double Z = 0.0, Best = 1e9;
	bool bAny = false;
	for (const wbg::Part& P : Parts)
	{
		if (P.piece != Piece) { continue; }
		const double Ya = FMath::DegreesToRadians(double(P.yaw_deg));
		const FVector2D S(P.x, P.y), E = S + FVector2D(FMath::Cos(Ya), FMath::Sin(Ya)) * P.length;
		const FVector2D Dd = E - S;
		const double T = FMath::Clamp(FVector2D::DotProduct(M - S, Dd) / FMath::Max(Dd.SizeSquared(), 1e-9), 0.0, 1.0);
		const double Dist = FVector2D::Distance(M, S + Dd * T);
		if (Dist < Best) { Best = Dist; Z = FMath::Lerp(double(P.z0), double(P.z1), T); bAny = true; }
	}
	if (!bAny)
	{
		// no part (a refused ghost): the ground's middle
		Z = (C.point(X, Y) + C.point(X + 1, Y) + C.point(X, Y + 1) + C.point(X + 1, Y + 1)) * 0.25;
	}
	const double MapDeg = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
	Out = FTransform(FRotator(0.0, Wb::YawFromMapDeg(MapDeg), 0.0), Wb::ToUE(M.X, M.Y, Z));
	return true;
}

FTransform AWbSignals::ViewXf(const wbg::SignalView& V)
{
	// The core gives the post's foot on the right of its trains and the face's yaw (towards them). The art's pivot is on
	// the track's centre line: the foot moved onto the piece's chord, the trains' way of travel as +X.
	const FVector2D A = Mid[From[V.piece % 6]], B = Mid[To[V.piece % 6]];
	const FVector2D O = FVector2D(V.x, V.y) + A, Dd = (B - A).GetSafeNormal();
	const FVector2D Foot(V.px, V.py);
	const FVector2D Pivot = O + Dd * FVector2D::DotProduct(Foot - O, Dd);
	const double Travel = double(V.yaw_deg) + 180.0;
	return FTransform(FRotator(0.0, Wb::YawFromMapDeg(Travel), 0.0), Wb::ToUE(Pivot.X, Pivot.Y, V.pz));
}

void AWbSignals::AddFake(int32 X, int32 Y, uint8 Piece, uint8 Kind, bool bBackward, bool bGreen)
{
	FTransform P;
	if (!PostXf(Game->Core(), X, Y, Piece, bBackward ? 1 : 0, P)) { return; }
	wbg::SignalView V;
	V.x = X; V.y = Y; V.piece = Piece; V.kind = wbg::SignalKind(Kind % 6); V.backward = bBackward; V.green = bGreen;
	const FVector M = Wb::ToMap(P.GetLocation());
	V.px = M.X; V.py = M.Y; V.pz = M.Z;
	V.yaw_deg = float(-P.Rotator().Yaw + 180.0);
	Fake.Add(V);
	bFakeDirty = true;
}

bool AWbSignals::PieceAndDir(const wbg::Core& C, int32 X, int32 Y, double Fx, double Fy, uint8& OutPiece, uint8& OutDir)
{
	const uint8 Mask = C.tile(X, Y).pieces;
	double Best = 1e9;
	OutPiece = 0xFF;
	for (uint8 p = 0; p < 6; ++p)
	{
		if (!(Mask & (1 << p))) { continue; }
		const double D = SegDist(FVector2D(Fx, Fy), Mid[From[p]], Mid[To[p]]);
		if (D < Best) { Best = D; OutPiece = p; }
	}
	if (OutPiece == 0xFF) { return false; }
	// the pointer's side: on the right of the piece's direction, the signal is for trains running along it
	const FVector2D A = Mid[From[OutPiece]], B = Mid[To[OutPiece]], P(Fx, Fy);
	const double Cross = (B.X - A.X) * (P.Y - A.Y) - (B.Y - A.Y) * (P.X - A.X);
	OutDir = Cross < 0.0 ? 0 : 1;
	return true;
}

// ------------------------------------------------------------------------------------------------ the ghost

void AWbSignals::ShowGhost(const TArray<wbg::SignalView>& Add, const TArray<wbg::SignalView>& Remove, bool bOk)
{
	ClearGhost();
	TMap<FName, TArray<FTransform>> Ok, Bad;
	auto Put = [&](const wbg::SignalView& S, TMap<FName, TArray<FTransform>>& Into)
	{
		const FTransform P = ViewXf(S);
		if (LightsNow()) { Into.FindOrAdd(LightNames[uint8(S.kind) % 6]).Add(P); return; }     // step 4a
		Into.FindOrAdd(PostNames[uint8(S.kind) % 6]).Add(P);
		Into.FindOrAdd(ArmName(uint8(S.kind))).Add(FTransform(FRotator(0, 0, 0), Spindle) * P);
	};
	for (const wbg::SignalView& S : Add) { Put(S, bOk ? Ok : Bad); }
	for (const wbg::SignalView& S : Remove) { Put(S, Bad); }
	for (auto& KV : Ok) { SetAll(Comp(FName(*(KV.Key.ToString() + TEXT("|ok"))), Ghosts, GhostOk.Get(), false), KV.Value); }
	for (auto& KV : Bad) { SetAll(Comp(FName(*(KV.Key.ToString() + TEXT("|red"))), Ghosts, GhostRed.Get(), false), KV.Value); }
}

TArray<wbg::SignalView> AWbSignals::ViewsOf(const wbg::Core& C, const std::vector<wbg::SignalAt>& Which)
{
	TArray<wbg::SignalView> Out;
	if (Which.empty()) { return Out; }
	for (const wbg::SignalView& V : C.signal_views())
	{
		for (const wbg::SignalAt& W : Which) { if (W.x == V.x && W.y == V.y && W.piece == V.piece) { Out.Add(V); break; } }
	}
	return Out;
}

void AWbSignals::ClearGhost()
{
	for (auto& KV : Ghosts) { if (KV.Value) { KV.Value->ClearInstances(); } }
	Reasons.Reset();
	SuggestArea.Reset();
}

// ------------------------------------------------------------------------------------------------ every frame

void AWbSignals::Refresh(bool bAnimateNew)
{
	const wbg::Core& C = Game->Core();
	TSet<uint64> Live;
	DrawnSignals = 0;
	std::vector<wbg::SignalView> Views = C.signal_views();
	for (const wbg::SignalView& F : Fake) { Views.push_back(F); }
	for (const wbg::SignalView& S : Views)
	{
		++DrawnSignals;
		const uint64 K = HeadKey(S.x, S.y, S.piece, S.backward ? 1 : 0);
		Live.Add(K);
		FHead* H = Heads.Find(K);
		if (!H)
		{
			H = &Heads.Add(K);
			H->bGreen = S.green;
			H->Arm = H->bGreen ? 1.0f : 0.0f;
			if (bAnimateNew)
			{
				H->Born = 0.0f;
				// a small puff of dust at the post's foot, as everything the player builds
				const FTransform Foot = ViewXf(S);
				const FVector At = Foot.TransformPosition(FVector(0, 260, 0));
				for (int32 k = 0; k < 6 && DustPuffs.Num() < 400; ++k)
				{
					FPuff P;
					const float Ang = Rng.FRandRange(0.0f, 2.0f * PI);
					P.P = At + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0.0f) * Rng.FRandRange(30.0f, 120.0f) + FVector(0, 0, 30.0f);
					P.V = FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0.0f) * Rng.FRandRange(120.0f, 260.0f) + FVector(0, 0, Rng.FRandRange(40.0f, 120.0f));
					P.Life = Rng.FRandRange(0.5f, 0.8f);
					P.Size = Rng.FRandRange(160.0f, 240.0f);
					DustPuffs.Add(P);
				}
			}
		}
		H->Post = ViewXf(S);
		H->Kind = uint8(S.kind);
		if (H->bGreen != S.green)
		{
			H->bGreen = S.green;
			if (!bFirst && !LightsNow()) { UWbAudio::OnSignalArm(H->Post.TransformPosition(Spindle), S.green); }     // (step 4a: a colour light has no arm to clank)     // sound-2 (the notes of step 1c-sound)
		}
	}
	for (auto It = Heads.CreateIterator(); It; ++It) { if (!Live.Contains(It.Key())) { It.RemoveCurrent(); } }
}

void AWbSignals::DrawHeads(float Dt)
{
	const FWbTune& T = FWbTune::Get();
	const float K = T.F(TEXT("signal.arm_spring"), 140.0f), Damp = T.F(TEXT("signal.arm_damp"), 13.0f);
	const float ClearDeg = T.F(TEXT("signal.arm_clear_deg"), 45.0f);
	// the lamp keeps a least size on screen so the aspect reads from far (40 tiles across: a few pixels of red or green)
	// and the whole signal grows a little as the view widens (smoothly, never a jump), so the arm still reads at 40 tiles
	float LampScale = 1.0f, Grow = 1.0f;
	if (const AWbCameraRig* Rig = Game->GetRig())
	{
		// 1 up to 16 tiles across, signal.grow_40 at 40, signal.grow_70 at 70 and beyond, linear between
		const float Tiles = float(Rig->TilesAcross());
		const float G40 = T.F(TEXT("signal.grow_40"), 1.8f), G70 = T.F(TEXT("signal.grow_70"), 2.4f);
		Grow = Tiles <= 40.0f ? FMath::GetMappedRangeValueClamped(FVector2f(16.0f, 40.0f), FVector2f(1.0f, G40), Tiles) : FMath::GetMappedRangeValueClamped(FVector2f(40.0f, 70.0f), FVector2f(G40, G70), Tiles);
		const double PxPerCm = Game->ViewSize.X / FMath::Max(1.0, Rig->TilesAcross() * Wb::TileUU) * Grow;
		LampScale = FMath::Clamp(float(T.F(TEXT("signal.lamp_px"), 16.0f) / (24.0 * PxPerCm)), 1.0f, T.F(TEXT("signal.lamp_max"), 9.0f));
	}
	TMap<FName, TArray<FTransform>> Xf;
	TArray<FTransform> Red, Green, Back;
	// step 4a: colour lights in the third age; at the turn into it the signals in view flick one after another, nearest
	// the view's middle first, each with a tiny green blink and a relay's click (FWbTurn::bSignals, B.SignalsAt..End)
	const bool bLights = LightsNow();
	const FWbTurn& Tn = Game->Chain().Turn();
	const bool bFlick = bLights && Tn.bOn && !Tn.bSkipped && Tn.bSignals && Tn.B.SignalsAt >= 0.0f;
	if (Tn.Serial != FlickSerial)
	{
		FlickSerial = Tn.Serial;
		FlickAt.Reset(); FlickHeard.Reset();
		if (bFlick && Game->GetRig())
		{
			const FVector Focus = Game->GetRig()->GetView().Focus;
			const double Near = Game->GetRig()->TilesAcross() * Wb::TileUU * 0.7;
			TArray<TPair<double, uint64>> Order;
			for (const auto& KV : Heads) { Order.Add({ FVector::Dist2D(KV.Value.Post.GetLocation(), Focus), KV.Key }); }
			Order.Sort([](const TPair<double, uint64>& A, const TPair<double, uint64>& B) { return A.Key < B.Key; });
			int32 InView = 0;
			for (const auto& O : Order) { InView += O.Key < Near ? 1 : 0; }
			const float S0 = Tn.B.SignalsAt, S1 = FMath::Max(Tn.B.SignalsAt, Tn.B.SignalsEnd);
			for (int32 i = 0; i < Order.Num(); ++i)
			{
				const bool bIn = Order[i].Key < Near;
				FlickAt.Add(Order[i].Value, bIn && InView > 1 ? S0 + (S1 - S0) * float(i) / float(InView - 1) : bIn ? S0 : S1);
				if (!bIn) { FlickHeard.Add(Order[i].Value); }     // (out of view: no click)
			}
		}
	}
	for (auto& KV : Heads)
	{
		FHead& H = KV.Value;
		bool bLight = bLights;
		float Blink = 0.0f;
		if (bFlick)
		{
			const float* At = FlickAt.Find(KV.Key);
			const float Fa = At ? *At : Tn.B.SignalsAt;
			bLight = Tn.T >= Fa;
			if (bLight)
			{
				Blink = FMath::Clamp(1.0f - (Tn.T - Fa) / 0.3f, 0.0f, 1.0f);
				if (!FlickHeard.Contains(KV.Key)) { FlickHeard.Add(KV.Key); UWbAudio::Cue(TEXT("age3/signal_click"), H.Post.TransformPosition(LampC), 0.5f, uint32(KV.Key)); }
			}
		}
		// the arm: a spring towards its aspect (a real arm bounces on its counterweight)
		const float Target = H.bGreen ? 1.0f : 0.0f;
		const float Sub = 1.0f / 120.0f;
		for (float Left = Dt; Left > 0.0f; Left -= Sub)
		{
			const float S = FMath::Min(Sub, Left);
			H.ArmV += ((Target - H.Arm) * K - H.ArmV * Damp) * S;
			H.Arm += H.ArmV * S;
		}
		// the build animation: drops in and settles (about 0.15 s)
		FTransform Post = FTransform(FRotator::ZeroRotator, FVector::ZeroVector, FVector(Grow)) * H.Post;
		if (H.Born >= 0.0f)
		{
			H.Born += Dt;
			const float U = FMath::Clamp(H.Born / 0.18f, 0.0f, 1.0f);
			const float Drop = (1.0f - U) * (1.0f - U) * 90.0f - FMath::Sin(U * PI) * 12.0f;
			Post.AddToTranslation(FVector(0, 0, Drop));
			if (U >= 1.0f) { H.Born = -1.0f; }
		}
		if (bLight)
		{
			// the colour light (s4a-art's contract): its post and head, no arm; the aspect's own lit lamp mesh
			// (sig_light_lamp_red / _green) at the post's frame, grown about its lens face as the view widens so it reads
			// from far, as the semaphores' lamp; the flick's blink a moment of green a little larger
			const bool bG = H.bGreen || Blink > 0.0f;
			const FVector Lc = bG ? FVector(-24.0, 215.0, 445.0) : FVector(-24.0, 215.0, 495.0);
			Xf.FindOrAdd(LightNames[H.Kind % 6]).Add(Post);
			const float Ls = FMath::Max(1.0f, LampScale * FWbTune::Get().F(TEXT("signal.light_lamp_k"), 0.6f)) * (1.0f + 0.6f * Blink);
			Xf.FindOrAdd(bG ? TEXT("sig_light_lamp_green") : TEXT("sig_light_lamp_red")).Add(FTransform(-Lc) * FTransform(FRotator::ZeroRotator, Lc, FVector(Ls)) * Post);
			continue;
		}
		Xf.FindOrAdd(PostNames[H.Kind % 6]).Add(Post);
		Xf.FindOrAdd(ArmName(H.Kind)).Add(FTransform(FRotator(0, 0, -ClearDeg * H.Arm), Spindle) * Post);
		const FTransform Lamp = FTransform(-LampC) * FTransform(FRotator::ZeroRotator, LampC, FVector(LampScale)) * Post;
		(H.bGreen ? Green : Red).Add(Lamp);
		Back.Add(FTransform(-LampC) * FTransform(FRotator::ZeroRotator, LampC, FVector(LampScale * 1.12f)) * Post);
	}
	for (const TCHAR* N : PostNames) { Xf.FindOrAdd(N); }
	if (bLights) { for (const TCHAR* N : LightNames) { Xf.FindOrAdd(N); } Xf.FindOrAdd(TEXT("sig_light_lamp_red")); Xf.FindOrAdd(TEXT("sig_light_lamp_green")); }
	Xf.FindOrAdd(TEXT("sg_block_arm"));
	Xf.FindOrAdd(TEXT("sg_path_arm"));
	for (auto& KV : Xf) { SetAll(Comp(KV.Key, Main, nullptr, true), KV.Value); }
	SetAll(Comp(TEXT("sg_lamp_red"), Main, LampMaterial(false), false), Red);
	SetAll(Comp(TEXT("sg_lamp_green"), Main, LampMaterial(true), false), Green);
	SetAll(Comp(TEXT("sg_lamp_back"), Main, nullptr, false), Back);
}

void AWbSignals::DrawBand()
{
	// The reserved paths, a soft tint on the ballast: while the signal tool is in hand (all of them), or for the
	// train whose panel is open (its own).
	// fix-2a (play note 2026-11-22): it was a white box a metre long per
	// track part, drawn as an engine stand-in (sg_band): a pale strip over the sleepers with gaps and double-bright
	// overlaps at every bend and junction. Now one ribbon along the reserved pieces' centre lines, mitred where two
	// parts meet (continuous through bends and junctions), lying on the ballast under the sleepers' tops so the
	// sleepers and rails stand over it, with a soft edge: nested ribbons, each faint, the middle the strongest.
	const FWbTools& Tools = Game->Tools();
	const bool bAll = Tools.GetTool() == EWbTool::Signal;
	const uint32 Only = Game->Panel == EWbPanel::Train ? Game->PanelId : 0;
	const FWbTune& T = FWbTune::Get();
	const wbg::Core& C = Game->Core();
	// The band's own material (M_WbBand, wb_materials.py): the scene times a warm colour, so the ballast keeps its own
	// light and stones and nothing glows; without it, the ghost material in faint nested layers.
	if (!bBandTried)
	{
		bBandTried = true;
		if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Wb/M_WbBand.M_WbBand"), nullptr, LOAD_NoWarn | LOAD_Quiet)) { BandTint = UMaterialInstanceDynamic::Create(M, this); }
		UE_LOG(LogWb, Display, TEXT("LogWb: reserved-path band drawn with %s"), BandTint ? TEXT("M_WbBand (a tint)") : TEXT("the ghost material (M_WbBand missing: run wb_materials.py)"));
	}
	if (BandTint)
	{
		const FLinearColor Col = T.C(TEXT("signal.band_tint"), FLinearColor(1.35f, 1.12f, 0.62f));
		const float Op = T.F(TEXT("signal.band_strength"), 0.85f);
		if (!Col.Equals(BandCol) || Op != BandOp) { BandCol = Col; BandOp = Op; BandTint->SetVectorParameterValue(TEXT("Color"), Col); BandTint->SetScalarParameterValue(TEXT("Strength"), Op); }
	}
	else if (BandMid)
	{
		const FLinearColor Col = T.C(TEXT("signal.band_color"), FLinearColor(1.0f, 0.78f, 0.36f));
		const float Op = T.F(TEXT("signal.band_alpha"), 0.16f);
		if (!Col.Equals(BandCol) || Op != BandOp) { BandCol = Col; BandOp = Op; BandMid->SetVectorParameterValue(TEXT("Color"), Col); BandMid->SetScalarParameterValue(TEXT("Opacity"), Op); }
	}
	// rebuilt only when the reserved pieces (or the band's tune) change
	std::vector<wbg::ReservedPiece> Res;
	if (bAll || Only) { for (const wbg::ReservedPiece& R : C.reserved()) { if (bAll || R.train == Only) { Res.push_back(R); } } }
	const float Z = T.F(TEXT("signal.band_z_m"), 0.33f), W0 = T.F(TEXT("signal.band_width_m"), 2.9f);
	const int32 NumLayers = BandTint ? 1 : FMath::Clamp(int32(T.F(TEXT("signal.band_layers"), 3.0f)), 1, 6);
	const float Inner = FMath::Clamp(T.F(TEXT("signal.band_inner"), 0.55f), 0.05f, 0.95f);     // the full-strength middle, of the width
	uint32 H = HashCombine(GetTypeHash(Z), HashCombine(GetTypeHash(W0), GetTypeHash(NumLayers * 1000 + int32(Inner * 100.0f))));
	for (const wbg::ReservedPiece& R : Res) { H = HashCombine(H, HashCombine(GetTypeHash(R.x * 4096 + R.y), GetTypeHash(uint32(R.piece) * 65536u + R.train))); }
	if (!BandMesh)
	{
		BandMesh = NewObject<UProceduralMeshComponent>(this);
		BandMesh->SetupAttachment(RootComponent);
		BandMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BandMesh->SetCastShadow(false);
		BandMesh->bUseAsyncCooking = true;
		BandMesh->SetTranslucentSortPriority(5);
		BandMesh->RegisterComponent();
		BandHash = ~H;
	}
	if (H == BandHash) { return; }
	BandHash = H;
	BandMesh->ClearAllMeshSections();
	if (Res.empty()) { return; }
	// the parts' centre lines, on the ballast
	struct FSeg { FVector A, B; };
	TArray<FSeg> Segs;
	const double Lift = Z * Wb::CmPerM;
	std::vector<wbg::Part> Parts;
	for (const wbg::ReservedPiece& R : Res)
	{
		Parts.clear();
		C.tile_parts(R.x, R.y, Parts);
		for (const wbg::Part& P : Parts)
		{
			if (P.piece != R.piece || P.length <= 0.0f) { continue; }
			const double Ya = FMath::DegreesToRadians(double(P.yaw_deg));
			const FVector2D S(P.x, P.y), E = S + FVector2D(FMath::Cos(Ya), FMath::Sin(Ya)) * P.length;
			Segs.Add({ Wb::ToUE(S.X, S.Y, P.z0) + FVector(0, 0, Lift), Wb::ToUE(E.X, E.Y, P.z1) + FVector(0, 0, Lift) });
		}
	}
	// where two segment ends meet (and only two): a mitre; elsewhere a square end
	auto KeyOf = [](const FVector& P) { return (int64(FMath::RoundToInt64(P.X / 10.0)) << 32) ^ int64(FMath::RoundToInt64(P.Y / 10.0) & 0xffffffff); };
	TMap<int64, TArray<int32, TInlineAllocator<4>>> Ends;     // end id: segment * 2 + (0 at A, 1 at B)
	for (int32 i = 0; i < Segs.Num(); ++i) { Ends.FindOrAdd(KeyOf(Segs[i].A)).Add(i * 2); Ends.FindOrAdd(KeyOf(Segs[i].B)).Add(i * 2 + 1); }
	auto Dir2 = [](const FVector& P0, const FVector& P1) { return FVector2D(P1.X - P0.X, P1.Y - P0.Y).GetSafeNormal(); };
	// the cross direction at an end, pointing to the segment's left (A to B), scaled so the ribbon keeps its width
	auto Cross = [&](int32 i, bool bAtB) -> FVector2D
	{
		const FSeg& S = Segs[i];
		const FVector2D D = Dir2(S.A, S.B);
		const FVector2D Left(-D.Y, D.X);
		const TArray<int32, TInlineAllocator<4>>& Here = Ends.FindChecked(KeyOf(bAtB ? S.B : S.A));
		if (Here.Num() != 2) { return Left; }
		const int32 Other = Here[0] == i * 2 + (bAtB ? 1 : 0) ? Here[1] : Here[0];
		const FSeg& O = Segs[Other / 2];
		const FVector E = bAtB ? S.B : S.A;
		const FVector2D Away = Dir2(E, (Other & 1) ? O.A : O.B);     // the other segment, leaving this point
		const FVector2D In = bAtB ? D : -D;                           // this segment, arriving at this point
		const FVector2D Tan = (In + Away).GetSafeNormal();
		if (Tan.IsNearlyZero() || FVector2D::DotProduct(In, Away) < -0.2) { return Left; }     // a sharp turn back: square
		FVector2D Cx(-Tan.Y, Tan.X);
		const double Dot = FVector2D::DotProduct(Cx, Left);
		if (Dot < 0.0) { Cx = -Cx; }
		return Cx / FMath::Max(0.6, FMath::Abs(Dot));
	};
	TArray<FVector> V; TArray<int32> I; TArray<FVector> N; TArray<FVector2D> Uv; TArray<FLinearColor> Col;
	// rows across the ribbon, from its left edge to its right: where each lies (of the half width) and its strength (R)
	struct FRow { double At; float R; };
	TArray<FRow> Rows;
	if (BandTint) { Rows = { { 1.0, 0.0f }, { Inner, 1.0f }, { -Inner, 1.0f }, { -1.0, 0.0f } }; }
	else { Rows = { { 1.0, 1.0f }, { -1.0, 1.0f } }; }
	V.Reserve(Segs.Num() * Rows.Num() * 2 * NumLayers);
	for (int32 l = 0; l < NumLayers; ++l)
	{
		// the ghost's fallback: the outer layer full width, each inner one narrower (a soft edge from faint layers)
		const double Half = W0 * Wb::CmPerM * 0.5 * (1.0 - 0.55 * double(l) / FMath::Max(1, NumLayers));
		const FVector Up(0, 0, 0.4 * l);     // no fighting between the layers
		for (int32 i = 0; i < Segs.Num(); ++i)
		{
			const FVector2D Ca = Cross(i, false) * Half, Cb = Cross(i, true) * Half;
			const int32 B0 = V.Num();
			for (const FRow& Rw : Rows)
			{
				V.Add(Segs[i].A + FVector(Ca.X, Ca.Y, 0) * Rw.At + Up); Col.Add(FLinearColor(Rw.R, Rw.R, Rw.R, 1.0f));
				V.Add(Segs[i].B + FVector(Cb.X, Cb.Y, 0) * Rw.At + Up); Col.Add(FLinearColor(Rw.R, Rw.R, Rw.R, 1.0f));
			}
			for (int32 r = 0; r + 1 < Rows.Num(); ++r)
			{
				const int32 A0 = B0 + r * 2, A1 = A0 + 1, C0 = A0 + 2, C1 = A0 + 3;
				// both windings: seen from above whatever the segment's direction
				I.Append({ A0, A1, C0, C0, A1, C1, A0, C0, A1, C0, C1, A1 });
			}
		}
	}
	N.Init(FVector::UpVector, V.Num());
	Uv.Init(FVector2D::ZeroVector, V.Num());
	BandMesh->CreateMeshSection_LinearColor(0, V, I, N, Uv, Col, TArray<FProcMeshTangent>(), false);
	if (BandTint || BandMid) { BandMesh->SetMaterial(0, BandTint ? BandTint.Get() : BandMid.Get()); }
}

void AWbSignals::DrawWrecks(float Dt)
{
	const wbg::Core& C = Game->Core();
	const std::vector<wbg::Wreck> Ws = C.wrecks();
	TMap<FName, TArray<FTransform>> Xf;
	const double RailTop = AWbRail::RailTopUU();
	TSet<uint32> Live;
	for (const wbg::Wreck& W : Ws)
	{
		Live.Add(W.id);
		if (!SeenWrecks.Contains(W.id))
		{
			SeenWrecks.Add(W.id);
			// the news line: where, which trains
			FNews Nw;
			Nw.Wreck = W.id;
			Nw.Text = UTF8_TO_TCHAR(W.text.c_str());
			Nw.At = Wb::ToUE(W.x + 0.5, W.y + 0.5, C.point(W.x, W.y));
			Nw.Born = Clock;
			News.Insert(Nw, 0);
			UWbAudio::OnCrash(Nw.At);
			UE_LOG(LogWb, Display, TEXT("LogWb: crash %u at %d,%d: %s"), W.id, W.x, W.y, *Nw.Text);
		}
		// the vehicles where they lie, knocked a little off the rails (drawing only); they sink and fade at the end
		const float Left = FMath::Clamp(float(W.clear_in) / FWbTune::Get().F(TEXT("crash.wreck_ticks"), 4400.0f), 0.0f, 1.0f);
		const float Sink = FMath::Clamp((0.12f - Left) / 0.12f, 0.0f, 1.0f);
		for (int32 i = 0; i < int32(W.vehicles.size()); ++i)
		{
			const wbg::Vehicle& V = W.vehicles[i];
			const float H1 = Hash01(W.id, i), H2 = Hash01(W.id * 7 + 3, i), Side = (i % 2 ? 1.0f : -1.0f) * (H1 > 0.3f ? 1.0f : -1.0f);
			// the core poses them off the rails (wreck_poses); a game-side tumble only when it gives none
			const bool bPosed = V.roll_deg != 0.0f;
			const FRotator Rot(-V.pitch_deg + (H2 - 0.5f) * 6.0f, Wb::YawFromMapDeg(V.yaw_deg) + (bPosed ? 0.0f : Side * (8.0f + 22.0f * H2)), bPosed ? V.roll_deg : Side * (6.0f + 16.0f * H1));
			FVector P = Wb::ToUE(V.x, V.y, V.z) + FVector(0, 0, RailTop - 20.0 - Sink * 400.0);
			if (!bPosed) { P += Rot.RotateVector(FVector(0, Side * (60.0f + 90.0f * H1), 0)); }
			Xf.FindOrAdd(VehicleMesh(V.kind)).Add(FTransform(Rot, P));
		}
		// smoke while it is fresh
		float& Debt = SmokeDebt.FindOrAdd(W.id);
		const float Rate = Left > 0.35f ? FWbTune::Get().F(TEXT("crash.smoke_rate"), 7.0f) : 0.0f;
		Debt += Rate * Dt;
		const FVector Centre = Wb::ToUE(W.x + 0.5, W.y + 0.5, C.point(W.x, W.y)) + FVector(0, 0, 300.0);
		while (Debt >= 1.0f && Puffs.Num() < 600)
		{
			Debt -= 1.0f;
			FPuff P;
			P.P = Centre + FVector(Rng.FRandRange(-500, 500), Rng.FRandRange(-500, 500), Rng.FRandRange(0, 200));
			P.V = FVector(Rng.FRandRange(-40, 40) + 60.0f, Rng.FRandRange(-40, 40), Rng.FRandRange(160, 260));
			P.Life = Rng.FRandRange(3.5f, 5.5f);
			P.Size = Rng.FRandRange(260, 420);
			Puffs.Add(P);
		}
	}
	for (auto It = SmokeDebt.CreateIterator(); It; ++It) { if (!Live.Contains(It.Key())) { It.RemoveCurrent(); } }
	for (const TCHAR* N : { TEXT("veh_tank_engine"), TEXT("veh_wagon_coal"), TEXT("veh_coach"), TEXT("veh_tender_engine"), TEXT("veh_covered_van") }) { Xf.FindOrAdd(N); }
	for (auto& KV : Xf)
	{
		if (!Wrecks.Contains(KV.Key) && KV.Value.Num() == 0) { continue; }
		if (!Wrecks.Contains(KV.Key))
		{
			UInstancedStaticMeshComponent* Cp = NewObject<UInstancedStaticMeshComponent>(this);
			Cp->SetupAttachment(RootComponent);
			Cp->SetStaticMesh(WbStandIns::Mesh(Game, KV.Key));
			Cp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Cp->SetMobility(EComponentMobility::Movable);
			Cp->RegisterComponent();
			Wrecks.Add(KV.Key, Cp);
		}
		SetAll(Wrecks[KV.Key], KV.Value);
	}
	// the smoke: dark puffs that rise, grow, drift with the wind and thin out
	TArray<FTransform> PX;
	TArray<float> PA;
	for (int32 i = Puffs.Num() - 1; i >= 0; --i)
	{
		FPuff& P = Puffs[i];
		P.Age += Dt;
		if (P.Age >= P.Life) { Puffs.RemoveAtSwap(i, 1, EAllowShrinking::No); continue; }
		P.V.Z *= FMath::Exp(-0.25f * Dt);
		P.P += P.V * Dt;
	}
	for (const FPuff& P : Puffs)
	{
		const float T = P.Age / P.Life;
		PX.Add(FTransform(FRotator(0, P.Size, 0), P.P, FVector(P.Size / 100.0f * (0.6f + 1.4f * FMath::Sqrt(T)))));
		PA.Add(0.75f * FMath::SmoothStep(0.0f, 0.1f, T) * FMath::Pow(1.0f - T, 1.4f));
	}
	SetAll(Smoke, PX);
	for (int32 i = 0; i < PA.Num(); ++i) { Smoke->SetCustomDataValue(i, 0, PA[i], i == PA.Num() - 1); }
}

void AWbSignals::UpdateCards()
{
	TArray<FWbCard>& Cards = Game->Hud().Cards;
	Cards.Reset();
	auto Born = [&](const FString& Key) { if (double* B = CardBorn.Find(Key)) { return *B; } CardBorn.Add(Key, Clock); return Clock; };
	// news of crashes, newest first; each stays half a minute or until closed
	for (int32 i = News.Num() - 1; i >= 0; --i) { if (Clock - News[i].Born > (News[i].bArrival ? 12.0 : 30.0)) { News.RemoveAt(i); } }
	for (const FNews& N : News)
	{
		const FString Key = N.bArrival ? N.Key : FString::Printf(TEXT("crash_%u"), N.Wreck);
		if (Dismissed.Contains(Key)) { continue; }
		FWbCard C;
		C.Key = Key; C.Icon = N.bArrival ? FName(TEXT("station")) : FName(TEXT("warning")); C.Title = N.bArrival ? TEXT("First arrival") : TEXT("Crash"); C.Text = N.Text; C.bWarn = !N.bArrival;
		C.bHasWorld = true; C.World = N.At; C.Born = Born(Key);
		C.Buttons.Add({ FName(*(TEXT("card_show_") + Key)), TEXT("Show") });
		if (!N.bArrival) { C.Buttons.Add({ FName(*(TEXT("card_book_") + Key)), TEXT("Handbook") }); }
		Cards.Add(C);
	}
	const wbg::Core& Core = Game->Core();
	// The one hint at the right moment: two or more trains out on track and not one signal anywhere. Once per game;
	// never again once a signal has been placed (or the card closed).
	if (!bNoSignalHintDone)
	{
		if (!Core.signals().empty()) { bNoSignalHintDone = true; }
		else
		{
			int32 Out = 0;
			uint32 First = 0;
			for (const wbg::TrainInfo& T : Core.train_infos()) { if (T.has_engine && !T.depot && !Core.train_wrecked(T.id)) { ++Out; if (!First) { First = T.id; } } }
			if (Out >= 2 || bNoSignalHintShown)
			{
				const FString Key = TEXT("nosignals");
				if (Dismissed.Contains(Key)) { bNoSignalHintDone = true; }
				else
				{
					if (!bNoSignalHintShown) { bNoSignalHintShown = true; UWbAudio::OnHint(); }
					FWbCard Cd;
					Cd.Key = Key; Cd.Icon = TEXT("signals"); Cd.Title = TEXT("Trains share this track");
					Cd.Text = TEXT("Trains crash where they meet without signals. Suggest signals (U) places them for you.");
					FVector At;
					if (First && Game->GetTrains() && Game->GetTrains()->EnginePos(First, At)) { Cd.bHasWorld = true; Cd.World = At; }
					Cd.Born = Born(Key);
					if (Cd.bHasWorld) { Cd.Buttons.Add({ FName(TEXT("card_show_nosignals")), TEXT("Show") }); }
					Cd.Buttons.Add({ FName(TEXT("card_which_nosignals")), TEXT("Handbook") });
					Cards.Add(Cd);
				}
			}
		}
	}
	// hints when trains block each other: as long as the core says so
	TSet<FString> Live;
	for (const wbg::Hint& H : Core.hints())
	{
		const FString Key = FString::Printf(TEXT("hint_%u"), H.id);
		Live.Add(Key);
		if (H.kind == 4) { continue; }     // a crash: its news card says it already
		if (!HintsSeen.Contains(H.id)) { HintsSeen.Add(H.id); UWbAudio::OnHint(); }
		if (Dismissed.Contains(Key)) { continue; }
		FWbCard C;
		C.Key = Key; C.Icon = TEXT("hint");
		static const TCHAR* Titles[] = { TEXT("Trains wait for each other"), TEXT("A train waits long"), TEXT("A train cannot find its way"), TEXT("No safe place to stop"), TEXT("Crash"), TEXT("A train cannot leave its depot") };
		C.Title = Titles[FMath::Min<int32>(H.kind, 5)];
		C.Text = UTF8_TO_TCHAR(H.text.c_str());
		C.bHasWorld = true; C.World = Wb::ToUE(H.x + 0.5, H.y + 0.5, Core.point(H.x, H.y)); C.Born = Born(Key);
		C.Buttons.Add({ FName(*(TEXT("card_show_") + Key)), TEXT("Show") });
		if (H.has_fix) { C.Buttons.Add({ FName(*(TEXT("card_fix_") + Key)), TEXT("Place them") }); }
		Cards.Add(C);
	}
	for (auto It = CardBorn.CreateIterator(); It; ++It) { if (It.Key().StartsWith(TEXT("hint_")) && !Live.Contains(It.Key())) { It.RemoveCurrent(); } }
}

void AWbSignals::TickSignals(float Dt)
{
	Clock += Dt;
	const wbg::Core& C = Game->Core();
	if (C.revision() != SeenRevision || C.tick() != SeenTick || bFakeDirty)
	{
		bFakeDirty = false;
		Refresh(!bFirst && C.revision() != SeenRevision);
		// a train that waited at a signal and moves again gives a short whistle (sound-2)
		for (const wbg::TrainInfo& T : C.train_infos())
		{
			if (!T.has_engine) { continue; }
			const bool bWait = !C.wait_text(T.id).empty();
			bool& Was = Waiting.FindOrAdd(T.id);
			if (Was && !bWait && !bFirst)
			{
				FVector At;
				if (Game->GetTrains() && Game->GetTrains()->EnginePos(T.id, At)) { UWbAudio::OnTrainStart(T.id, At); }
			}
			Was = bWait;
			// the first arrival at a station is news (as in TTD): a card, the chime, a puff over the platform
			if (T.status == wbg::TrainStatus::Standing && T.status_station && !Arrived.Contains(T.status_station) && !bFirst)
			{
				Arrived.Add(T.status_station);
				const wbg::StationView V = C.station_view(T.status_station);
				FNews Nw;
				Nw.Key = FString::Printf(TEXT("arrive_%u"), T.status_station);
				Nw.bArrival = true;
				Nw.Text = FString::Printf(TEXT("The first train arrives at %s."), UTF8_TO_TCHAR(V.name.c_str()));
				Nw.At = Wb::ToUE(V.sign_x, V.sign_y, V.sign_z);
				Nw.Born = Clock;
				News.Insert(Nw, 0);
				UWbAudio::OnHint();
				for (int32 k = 0; k < 10 && DustPuffs.Num() < 400; ++k)
				{
					FPuff P;
					const float Ang = Rng.FRandRange(0.0f, 2.0f * PI);
					P.P = Nw.At + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0.0f) * Rng.FRandRange(100.0f, 500.0f) + FVector(0, 0, 150.0f);
					P.V = FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0.0f) * Rng.FRandRange(150.0f, 300.0f) + FVector(0, 0, Rng.FRandRange(100.0f, 220.0f));
					P.Life = Rng.FRandRange(0.6f, 1.0f);
					P.Size = Rng.FRandRange(220.0f, 320.0f);
					DustPuffs.Add(P);
				}
				UE_LOG(LogWb, Display, TEXT("LogWb: %s"), *Nw.Text);
			}
		}
		SeenRevision = C.revision();
		SeenTick = C.tick();
		bFirst = false;
	}
	DrawHeads(Dt);
	DrawBand();
	DrawWrecks(Dt);
	DrawDust(Dt);
	// the cards: hints are worked out by the core when asked, so once a tick (or after a card's button), not every frame
	if (C.tick() != CardsTick || C.revision() != CardsRevision || bCardsDirty || News.Num())
	{
		CardsTick = C.tick(); CardsRevision = C.revision(); bCardsDirty = false;
		UpdateCards();
	}
}

FString AWbSignals::WaitText(uint32 Train) const
{
	return UTF8_TO_TCHAR(Game->Core().wait_text(Train).c_str());
}

// ------------------------------------------------------------------------------------------------ controls

bool AWbSignals::Action(const FString& Id)
{
	const wbg::Core& C = Game->Core();
	auto KeyOf = [&](const TCHAR* Prefix) { return Id.RightChop(FCString::Strlen(Prefix)); };
	auto Where = [&](const FString& Key, FVector& Out) -> bool
	{
		for (const FWbCard& Cd : Game->Hud().Cards) { if (Cd.Key == Key && Cd.bHasWorld) { Out = Cd.World; return true; } }
		return false;
	};
	if (Id.StartsWith(TEXT("card_close_"))) { Dismissed.Add(KeyOf(TEXT("card_close_"))); bCardsDirty = true; return true; }
	if (Id.StartsWith(TEXT("card_show_")))
	{
		FVector At;
		if (Where(KeyOf(TEXT("card_show_")), At) && Game->GetRig()) { Game->GetRig()->Target().Focus.X = At.X; Game->GetRig()->Target().Focus.Y = At.Y; Game->bFollow = false; }
		return true;
	}
	if (Id.StartsWith(TEXT("card_fix_")))
	{
		const FString Key = KeyOf(TEXT("card_fix_"));
		for (const wbg::Hint& H : C.hints())
		{
			if (FString::Printf(TEXT("hint_%u"), H.id) != Key || !H.has_fix) { continue; }
			wbg::Cmd Cmd; Cmd.kind = wbg::CmdKind::PlaceSuggested; Cmd.x = H.fix_x; Cmd.y = H.fix_y;
			const wbg::Result R = Game->PanelExec(Cmd);
			if (R.ok) { Game->Hud().Toast(TEXT("Signals placed"), 2.0f); }
		}
		return true;
	}
	return Game->Tools().SignalAction(Id);
}
