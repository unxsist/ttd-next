#include "WbAssets.h"
#include "WbCommon.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Modules/ModuleManager.h"
#include "UObject/Package.h"

// ------------------------------------------------------------------------------------------------ the kit builder

void FWbKit::Tri(const FVector3f& A, const FVector3f& B, const FVector3f& C, const FColor& Col)
{
	// The face's normal in Blender axes (counter-clockwise front), turned into Unreal's; the corners are then ordered
	// so that (b - a) x (c - a) points against that normal in Unreal's axes: that is what Unreal draws as the front
	// (checked on the first stills: the other order was culled).
	const FVector3f Nb = FVector3f::CrossProduct(B - A, C - A).GetSafeNormal();
	const FVector3f N(Nb.X, -Nb.Y, Nb.Z);
	FVector3f Ua = U(A), Ub = U(B), Uc = U(C);
	if (FVector3f::DotProduct(FVector3f::CrossProduct(Ub - Ua, Uc - Ua), N) > 0.0f) { Swap(Ub, Uc); }
	const uint32 Base = V.Num();
	for (const FVector3f& P : { Ua, Ub, Uc })
	{
		FWbMeshVertex X;
		X.Position = P; X.Normal = N; X.UV = FVector2f(P.X / 100.0f, P.Y / 100.0f);
		// The colours here are written as seen (sRGB); the shader reads the bytes as linear values (seen on the first stills:
		// the trees came out washed white), so the linear value is stored.
		X.Color = FLinearColor::FromSRGBColor(Col).ToFColor(false);
		V.Add(X);
	}
	I.Append({ Base, Base + 1, Base + 2 });
}

void FWbKit::Quad(const FVector3f& A, const FVector3f& B, const FVector3f& C, const FVector3f& D, const FColor& Col)
{
	Tri(A, B, C, Col);
	Tri(A, C, D, Col);
}

void FWbKit::BoxOn(const FVector3f& O, const FVector3f& F, const FVector3f& L, const FVector3f& Off, const FVector3f& S, const FColor& Col)
{
	const FVector3f Up(0, 0, 1);
	const FVector3f C = O + F * Off.X + L * Off.Y + Up * Off.Z;
	const FVector3f Fx = F * (S.X * 0.5f), Ly = L * (S.Y * 0.5f), Uz = Up * (S.Z * 0.5f);
	auto P = [&](float a, float b, float c) { return C + Fx * a + Ly * b + Uz * c; };
	Quad(P(-1, -1, 1), P(1, -1, 1), P(1, 1, 1), P(-1, 1, 1), Col);        // top
	Quad(P(-1, 1, -1), P(1, 1, -1), P(1, -1, -1), P(-1, -1, -1), Col);    // bottom
	Quad(P(1, -1, -1), P(1, 1, -1), P(1, 1, 1), P(1, -1, 1), Col);        // front
	Quad(P(-1, 1, -1), P(-1, -1, -1), P(-1, -1, 1), P(-1, 1, 1), Col);    // back
	Quad(P(-1, 1, -1), P(-1, 1, 1), P(1, 1, 1), P(1, 1, -1), Col);        // left
	Quad(P(-1, -1, -1), P(1, -1, -1), P(1, -1, 1), P(-1, -1, 1), Col);    // right
}

void FWbKit::Box(const FVector3f& Centre, const FVector3f& Size, const FColor& Col, float YawDeg)
{
	const float Y = FMath::DegreesToRadians(YawDeg);
	BoxOn(Centre, FVector3f(FMath::Cos(Y), FMath::Sin(Y), 0), FVector3f(-FMath::Sin(Y), FMath::Cos(Y), 0), FVector3f::ZeroVector, Size, Col);
}

void FWbKit::Prism(const FVector3f& Base, float R, float H, int32 Sides, const FColor& Col, bool bAlongX)
{
	auto P = [&](int32 k, float t)
	{
		const float A = 2.0f * PI * k / Sides;
		const float c = FMath::Cos(A) * R, s = FMath::Sin(A) * R;
		return bAlongX ? Base + FVector3f(t, c, s) : Base + FVector3f(c, s, t);
	};
	for (int32 k = 0; k < Sides; ++k)
	{
		Quad(P(k, 0), P(k + 1, 0), P(k + 1, H), P(k, H), Col);
		Tri(bAlongX ? Base + FVector3f(H, 0, 0) : Base + FVector3f(0, 0, H), P(k, H), P(k + 1, H), Col);
		Tri(Base, P(k + 1, 0), P(k, 0), Col);
	}
}

void FWbKit::Cone(const FVector3f& Base, float R, float H, int32 Sides, const FColor& Col)
{
	for (int32 k = 0; k < Sides; ++k)
	{
		const float A0 = 2.0f * PI * k / Sides, A1 = 2.0f * PI * (k + 1) / Sides;
		const FVector3f P0 = Base + FVector3f(FMath::Cos(A0) * R, FMath::Sin(A0) * R, 0), P1 = Base + FVector3f(FMath::Cos(A1) * R, FMath::Sin(A1) * R, 0);
		Tri(P0, P1, Base + FVector3f(0, 0, H), Col);
		Tri(Base, P1, P0, Col);
	}
}

void FWbKit::Blob(const FVector3f& C, const FVector3f& Rd, const FColor& Col)
{
	const int32 Seg = 9, Rings = 6;
	auto P = [&](int32 i, int32 j)
	{
		const float Th = PI * j / Rings, Ph = 2.0f * PI * i / Seg + (j % 2) * 0.35f;
		return C + FVector3f(FMath::Sin(Th) * FMath::Cos(Ph) * Rd.X, FMath::Sin(Th) * FMath::Sin(Ph) * Rd.Y, FMath::Cos(Th) * Rd.Z);
	};
	for (int32 j = 0; j < Rings; ++j)
	{
		for (int32 i = 0; i < Seg; ++i)
		{
			// Counter-clockwise seen from outside: rings run from the top down.
			const FVector3f A = P(i, j), B = P(i, j + 1), Cc = P(i + 1, j + 1), D = P(i + 1, j);
			if (j > 0) { Tri(A, B, D, Col); }
			if (j < Rings - 1) { Tri(D, B, Cc, Col); }
		}
	}
}

UStaticMesh* FWbKit::Build(UObject* InOuter, UMaterialInterface* Material) const
{
	return WbMesh::Build(InOuter, V, I, Material, false, false);
}

// ------------------------------------------------------------------------------------------------ stand-ins

namespace
{
	const FColor Ballast(112, 104, 94), Sleeper(74, 54, 40), Rail(96, 96, 102), Steel(70, 76, 82), Stone(150, 140, 124), Earth(120, 108, 84);
	const FColor Dark(18, 18, 20);

	/** A piece of track along an arc: length L metres turning by Turn degrees (left positive), rising Rise metres along
	 *  the line (sections stay level, as the art kit's ramp parts), Blender axes. Rail top 0.535 m, as the art kit. */
	void Track(FWbKit& K, float L, float TurnDeg, float Z0 = 0.0f, float Rise = 0.0f)
	{
		const float T = FMath::DegreesToRadians(TurnDeg);
		const int32 N = FMath::Max(1, FMath::CeilToInt(FMath::Abs(TurnDeg) / 4.5f));
		auto At = [&](float s, FVector3f& P, FVector3f& F, FVector3f& Lf)
		{
			const float Z = Z0 + Rise * (s / FMath::Max(L, 1e-3f));
			if (FMath::Abs(T) < 1e-4f) { P = FVector3f(s, 0, Z); F = FVector3f(1, 0, 0); }
			else
			{
				const float R = L / T, Th = s / R;
				P = FVector3f(R * FMath::Sin(Th), R * (1.0f - FMath::Cos(Th)), Z);
				F = FVector3f(FMath::Cos(Th), FMath::Sin(Th), 0);
			}
			Lf = FVector3f(-F.Y, F.X, 0);
		};
		// The ballast bed and the two rails, swept along the line.
		struct FProf { TArray<FVector2f> Pts; FColor Col; };
		const FProf Profiles[] = {
			{ { FVector2f(-2.12f, -0.06f), FVector2f(-1.5f, 0.28f), FVector2f(1.5f, 0.28f), FVector2f(2.12f, -0.06f) }, Ballast },
			{ { FVector2f(-0.87f, 0.40f), FVector2f(-0.87f, 0.535f), FVector2f(-0.80f, 0.535f), FVector2f(-0.80f, 0.40f) }, Rail },
			{ { FVector2f(0.80f, 0.40f), FVector2f(0.80f, 0.535f), FVector2f(0.87f, 0.535f), FVector2f(0.87f, 0.40f) }, Rail },
		};
		for (const FProf& Pr : Profiles)
		{
			for (int32 k = 0; k < N; ++k)
			{
				FVector3f P0, F0, L0, P1, F1, L1;
				At(L * k / N, P0, F0, L0);
				At(L * (k + 1) / N, P1, F1, L1);
				for (int32 j = 0; j + 1 < Pr.Pts.Num(); ++j)
				{
					const FVector2f A = Pr.Pts[j], B = Pr.Pts[j + 1];
					K.Quad(P0 + L0 * A.X + FVector3f(0, 0, A.Y), P1 + L1 * A.X + FVector3f(0, 0, A.Y), P1 + L1 * B.X + FVector3f(0, 0, B.Y), P0 + L0 * B.X + FVector3f(0, 0, B.Y), Pr.Col);
				}
			}
		}
		// Sleepers every 0.65 m (half a gap from each end, so joints line up).
		const int32 Count = FMath::Max(1, FMath::RoundToInt(L / 0.65f));
		for (int32 k = 0; k < Count; ++k)
		{
			FVector3f P, F, Lf;
			At(L * (k + 0.5f) / Count, P, F, Lf);
			K.BoxOn(P, F, Lf, FVector3f(0, 0, 0.34f), FVector3f(0.24f, 2.6f, 0.12f), Sleeper);
		}
	}
}

UStaticMesh* FWbAssets::BuildStandIn(FName Name)
{
	FWbKit K;
	const FString N = Name.ToString().ToLower();
	const float Tile = 16.0f;
	// Track kit (section 3 and 9, the notes of step 1a-assets): cores, half joints, their ramp variants, buffer.
	FString Base = N;
	float Rise = 0.0f;
	if (Base.EndsWith(TEXT("_up"))) { Base.LeftChopInline(3); Rise = 1.0f; }
	else if (Base.EndsWith(TEXT("_dn"))) { Base.LeftChopInline(3); Rise = -1.0f; }
	if (Base == TEXT("track_core_straight")) { Track(K, 8.0f, 0.0f, 0.0f, Rise * 2.5f); }
	else if (Base == TEXT("track_core_diag")) { Track(K, 3.314f, 0.0f); }
	else if (Base == TEXT("track_h0")) { Track(K, 4.0f, 0.0f, 0.0f, Rise * 1.25f); }
	else if (Base == TEXT("track_h45_l")) { Track(K, 9.657f * FMath::DegreesToRadians(22.5f), 22.5f, 0.0f, Rise * 1.25f); }
	else if (Base == TEXT("track_h45_r")) { Track(K, 9.657f * FMath::DegreesToRadians(22.5f), -22.5f, 0.0f, Rise * 1.25f); }
	else if (Base == TEXT("track_h90_l")) { Track(K, 4.0f * FMath::DegreesToRadians(45.0f), 45.0f); }
	else if (Base == TEXT("track_h90_r")) { Track(K, 4.0f * FMath::DegreesToRadians(45.0f), -45.0f); }
	else if (Base == TEXT("track_buffer"))
	{
		// Placed with the transform of the track_h0 it caps (pivot at the core's end); the stop stands near the edge.
		K.Box(FVector3f(3.3f, 0, 0.9f), FVector3f(0.4f, 2.4f, 0.5f), FColor(120, 40, 30));
		K.Box(FVector3f(2.8f, 0, 0.5f), FVector3f(1.2f, 2.2f, 0.4f), Sleeper);
	}
	// Girder bridge kit: pivots on the formation, +X along the bridge (towards the span for a head).
	else if (N == TEXT("bridge_deck"))
	{
		K.Box(FVector3f(Tile * 0.5f, 0, -0.15f), FVector3f(Tile, 4.4f, 0.5f), Steel);
		for (float S : { -1.0f, 1.0f }) { K.Box(FVector3f(Tile * 0.5f, S * 2.35f, 0.5f), FVector3f(Tile, 0.25f, 1.9f), Steel); }
		Track(K, Tile, 0.0f, 0.0f);
	}
	else if (N == TEXT("bridge_pier")) { K.Box(FVector3f(0, 0, 1.5f), FVector3f(1.8f, 5.6f, 7.0f), Stone); }       // foot at 0, 2 m buried
	else if (N == TEXT("bridge_pier_top")) { K.Box(FVector3f(0, 0, 2.275f), FVector3f(2.0f, 5.8f, 4.55f), Stone); }
	else if (N == TEXT("bridge_head_ramp") || N == TEXT("bridge_head_level"))
	{
		// The ramp head rises 5 m over the tile to the abutment; the level head stands level on a slope falling to the
		// span: walls and fill from the formation down, then the abutment at the span edge.
		const bool bRamp = N == TEXT("bridge_head_ramp");
		const float H = 5.0f;
		for (float S : { -1.0f, 1.0f })
		{
			const float Y = S * 2.6f;
			if (bRamp)
			{
				if (S < 0) { K.Tri(FVector3f(0, Y, 0), FVector3f(Tile, Y, 0), FVector3f(Tile, Y, H), Stone); }
				else { K.Tri(FVector3f(0, Y, 0), FVector3f(Tile, Y, H), FVector3f(Tile, Y, 0), Stone); }
			}
		}
		if (bRamp) { K.Quad(FVector3f(0, -2.6f, -0.05f), FVector3f(Tile, -2.6f, H - 0.05f), FVector3f(Tile, 2.6f, H - 0.05f), FVector3f(0, 2.6f, -0.05f), Earth); }
		else { K.Box(FVector3f(Tile * 0.5f, 0, -2.6f), FVector3f(Tile, 5.2f, 5.2f), Stone); }
		K.Box(FVector3f(Tile + 0.3f, 0, (bRamp ? H : 0.0f) - 2.6f), FVector3f(0.7f, 6.4f, 5.2f), Stone);
	}
	else if (N == TEXT("tunnel_portal"))
	{
		// The whole mouth tile: pivot at the low edge middle on the formation, +X into the hill. Grass floor at the
		// track's height, cutting walls, the portal at the high edge with a dark bore.
		const FColor Grass(92, 122, 58);
		K.Quad(FVector3f(0, -8, -0.02f), FVector3f(Tile, -8, -0.02f), FVector3f(Tile, 8, -0.02f), FVector3f(0, 8, -0.02f), Grass);
		for (float S : { -1.0f, 1.0f }) { K.Box(FVector3f(Tile * 0.6f, S * 4.2f, 2.5f), FVector3f(Tile * 0.8f, 0.8f, 5.0f), Stone); }
		K.Box(FVector3f(Tile - 0.4f, -3.0f, 3.1f), FVector3f(0.8f, 1.6f, 6.2f), Stone);
		K.Box(FVector3f(Tile - 0.4f, 3.0f, 3.1f), FVector3f(0.8f, 1.6f, 6.2f), Stone);
		K.Box(FVector3f(Tile - 0.4f, 0, 5.6f), FVector3f(0.8f, 4.4f, 1.2f), Stone);
		K.Box(FVector3f(Tile + 1.0f, 0, 2.5f), FVector3f(2.0f, 4.4f, 5.0f), Dark);
	}
	// Rolling stock, 8 m over buffers, origin at the centre on the rail tops, +x forward. The art's bodies carry no
	// wheels (separate wheelsets); the stand-ins draw theirs as boxes, and their wheelsets are thin discs.
	else if (N.StartsWith(TEXT("veh_wheelset")))
	{
		const float R = N.EndsWith(TEXT("engine")) ? 0.65f : N.EndsWith(TEXT("coach")) ? 0.475f : 0.46f;
		for (float S : { -1.0f, 1.0f }) { K.Box(FVector3f(0, S * 0.72f, 0), FVector3f(R * 1.8f, 0.08f, R * 1.8f), FColor(30, 30, 32)); }
	}
	else if (N == TEXT("veh_tank_rod")) { K.Box(FVector3f(0, 0, 0), FVector3f(3.3f, 0.06f, 0.1f), FColor(140, 140, 145)); }
	else if (N == TEXT("veh_tank_engine"))
	{
		const FColor Body(34, 66, 44), Black(24, 24, 26), Brass(170, 130, 60);
		K.Box(FVector3f(0, 0, 0.75f), FVector3f(7.2f, 2.3f, 0.5f), Black);
		for (float X : { -2.0f, 0.0f, 2.0f }) { for (float S : { -1.0f, 1.0f }) { K.Box(FVector3f(X, S * 0.85f, 0.55f), FVector3f(1.3f, 0.12f, 1.1f), Black); } }
		K.Prism(FVector3f(-3.3f, 0, 1.95f), 0.72f, 4.6f, 10, Body, true);
		K.Box(FVector3f(-0.9f, 0, 1.6f), FVector3f(3.6f, 2.5f, 1.2f), Body);
		K.Box(FVector3f(2.6f, 0, 2.25f), FVector3f(2.0f, 2.6f, 2.5f), Body);
		K.Box(FVector3f(2.6f, 0, 3.6f), FVector3f(2.3f, 2.8f, 0.2f), Black);
		K.Prism(FVector3f(-2.7f, 0, 2.5f), 0.24f, 1.25f, 8, Black);
		K.Prism(FVector3f(-0.9f, 0, 2.55f), 0.3f, 0.55f, 8, Brass);
		for (float X : { -3.75f, 3.75f }) { K.Box(FVector3f(X, 0, 0.85f), FVector3f(0.3f, 2.4f, 0.35f), FColor(130, 30, 26)); }
	}
	else if (N == TEXT("veh_wagon_coal") || N == TEXT("veh_open_wagon"))
	{
		const FColor Body(110, 58, 38), Black(24, 24, 26);
		K.Box(FVector3f(0, 0, 0.7f), FVector3f(7.0f, 2.2f, 0.4f), Black);
		for (float X : { -2.2f, 2.2f }) { for (float S : { -1.0f, 1.0f }) { K.Box(FVector3f(X, S * 0.85f, 0.5f), FVector3f(1.0f, 0.12f, 1.0f), Black); } }
		K.Box(FVector3f(0, 0, 1.55f), FVector3f(6.8f, 2.6f, 1.3f), Body);
		K.Blob(FVector3f(0, 0, 2.2f), FVector3f(3.1f, 1.1f, 0.35f), FColor(30, 30, 32));
		for (float X : { -3.7f, 3.7f }) { K.Box(FVector3f(X, 0, 0.85f), FVector3f(0.3f, 2.4f, 0.35f), Black); }
	}
	else if (N == TEXT("veh_coach"))
	{
		const FColor Body(96, 30, 30), Cream(214, 200, 168), Black(24, 24, 26), Roof(70, 70, 74);
		K.Box(FVector3f(0, 0, 0.7f), FVector3f(7.0f, 2.2f, 0.4f), Black);
		for (float X : { -2.2f, 2.2f }) { for (float S : { -1.0f, 1.0f }) { K.Box(FVector3f(X, S * 0.85f, 0.5f), FVector3f(1.0f, 0.12f, 1.0f), Black); } }
		K.Box(FVector3f(0, 0, 1.6f), FVector3f(7.4f, 2.7f, 1.4f), Body);
		K.Box(FVector3f(0, 0, 2.65f), FVector3f(7.4f, 2.72f, 0.7f), Cream);
		K.Box(FVector3f(0, 0, 3.15f), FVector3f(7.6f, 2.8f, 0.3f), Roof);
		for (float X : { -3.8f, 3.8f }) { K.Box(FVector3f(X, 0, 0.85f), FVector3f(0.2f, 2.4f, 0.35f), Black); }
	}
	// Trees: three broadleaf kinds and a conifer, small and large.
	else if (N.StartsWith(TEXT("tree_")))
	{
		const bool bLarge = N.EndsWith(TEXT("_l"));
		const float S = bLarge ? 0.8f : 0.5f;
		const FColor Bark(88, 70, 54);
		if (N.Contains(TEXT("conifer")) || N.Contains(TEXT("spruce")))
		{
			K.Prism(FVector3f(0, 0, 0), 0.22f * S, 2.0f * S, 6, Bark);
			K.Cone(FVector3f(0, 0, 1.5f * S), 2.3f * S, 9.5f * S, 8, FColor(46, 74, 48));
		}
		else
		{
			const FColor Leaf = N.Contains(TEXT("oak")) ? FColor(84, 116, 58) : N.Contains(TEXT("lime")) ? FColor(70, 104, 56) : FColor(104, 124, 62);
			K.Prism(FVector3f(0, 0, 0), 0.25f * S, 4.0f * S, 6, Bark);
			K.Blob(FVector3f(0, 0, 6.6f * S), FVector3f(3.3f, 3.1f, 3.6f) * S, Leaf);
		}
	}
	else
	{
		UE_LOG(LogWb, Warning, TEXT("LogWb: no stand-in for %s; a marker box is drawn"), *N);
		K.Box(FVector3f(0, 0, 1), FVector3f(2, 2, 2), FColor(255, 0, 255));
	}
	return K.Build(Outer.Get(), Lit.Get());
}

// ------------------------------------------------------------------------------------------------ lookup

void FWbAssets::Init()
{
	Outer.Reset(NewObject<UPackage>(nullptr, TEXT("/Temp/WbStandIns"), RF_Transient));
	auto LoadMat = [](const TCHAR* Path) -> UMaterialInterface*
	{
		UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!M) { UE_LOG(LogWb, Warning, TEXT("LogWb: material %s is missing (run game/Tools/Editor/wb_materials.py); the default material is drawn"), Path); }
		return M ? M : UMaterial::GetDefaultMaterial(MD_Surface);
	};
	Land.Reset(LoadMat(TEXT("/Game/Wb/M_WbLand.M_WbLand")));
	Water.Reset(LoadMat(TEXT("/Game/Wb/M_WbWater.M_WbWater")));
	Lit.Reset(LoadMat(TEXT("/Game/Wb/M_WbLit.M_WbLit")));
	Ghost.Reset(LoadMat(TEXT("/Game/Wb/M_WbGhost.M_WbGhost")));

	// What the art helper has imported under /Game/Tiles, by name.
	IAssetRegistry& Reg = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	if (!FPlatformProperties::RequiresCookedData()) { Reg.ScanPathsSynchronous({ TEXT("/Game/Tiles") }, false); }
	TArray<FAssetData> Found;
	Reg.GetAssetsByPath(FName(TEXT("/Game/Tiles")), Found, true);
	for (const FAssetData& A : Found)
	{
		FString Key = A.AssetName.ToString().ToLower();
		const FString Class = A.AssetClassPath.GetAssetName().ToString();
		if (Class == TEXT("StaticMesh"))
		{
			Key.RemoveFromStart(TEXT("sm_"));
			ArtMeshes.Add(FName(*Key), A.GetSoftObjectPath());
		}
		else if (Class.StartsWith(TEXT("Material")))
		{
			Key.RemoveFromStart(TEXT("mi_"));
			Key.RemoveFromStart(TEXT("m_"));
			ArtMaterials.Add(FName(*Key), A.GetSoftObjectPath());
		}
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: art under /Game/Tiles: %d meshes, %d materials"), ArtMeshes.Num(), ArtMaterials.Num());
}

UStaticMesh* FWbAssets::FindArt(FName Name) const
{
	const FSoftObjectPath* P = ArtMeshes.Find(FName(*Name.ToString().ToLower()));
	return P ? Cast<UStaticMesh>(P->TryLoad()) : nullptr;
}

UMaterialInterface* FWbAssets::ArtMaterial(FName Name) const
{
	const FSoftObjectPath* P = ArtMaterials.Find(FName(*Name.ToString().ToLower()));
	return P ? Cast<UMaterialInterface>(P->TryLoad()) : nullptr;
}

UStaticMesh* FWbAssets::Mesh(FName Name)
{
	if (TStrongObjectPtr<UStaticMesh>* M = Meshes.Find(Name)) { return M->Get(); }
	UStaticMesh* Mesh = FindArt(Name);
	if (!Mesh)
	{
		Mesh = BuildStandIn(Name);
		StandIns.Add(Name);
		UE_LOG(LogWb, Display, TEXT("LogWb: stand-in drawn for %s (no /Game/Tiles asset yet)"), *Name.ToString());
	}
	Meshes.Add(Name, TStrongObjectPtr<UStaticMesh>(Mesh));
	return Mesh;
}
