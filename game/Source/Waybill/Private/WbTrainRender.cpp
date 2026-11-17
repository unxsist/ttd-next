#include "WbTrainRender.h"
#include "WbAssets.h"
#include "WbWeather.h"
#include "WbTune.h"   // rail (the decades): the contact wire's height for the pantographs

#include "WbCommon.h"

#include "Async/ParallelFor.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/Material.h"
#include "Engine/Texture.h"
#include "WbRailSim.h"
#include "wb/track.h"

namespace
{
	FVector V3(const wb::present::Vec3& V) { return FVector(V.x, V.y, V.z); }
}

FName FWbTrainRender::AssetOfVehicle(const wb::VehicleType& Type)
{
	// The roster's ids and the art's ids differ for three vehicles (reported: the roster should carry `asset` lines).
	static const TMap<FName, FName> Alias = {
		{ TEXT("tender_express_a"), TEXT("tender_a") },
		{ TEXT("coach_bogie_a"), TEXT("coach_a") },
		{ TEXT("wagon_brake_a"), TEXT("wagon_van_a") },
	};
	const FName Asset(UTF8_TO_TCHAR(Type.asset.empty() ? Type.id.c_str() : Type.asset.c_str()));
	// rail (the decades): the roster lends the era trains an older body (its asset line) until their art exists: once the
	// vehicle's own art is imported, that is drawn.
	const FName Own(UTF8_TO_TCHAR(Type.id.c_str()));
	if (Own != Asset && FWbAssets::Get().Find(Own)) { return Own; }
	if (const FName* Found = Alias.Find(Asset)) { return *Found; }
	return Asset;
}

// ---- trains (night 5): bodies bent along the track ----------------------------------------------------------------

double FWbTrainRender::BendTheta(const FBend& B, double Ahead)
{
	if (B.Half <= 0.0) { return 0.0; }
	const double F = Ahead / (B.Half * 0.25) + 4.0;
	const int32 I = FMath::Clamp(FMath::FloorToInt32(F), 0, 7);
	return B.Theta[I] + (B.Theta[I + 1] - B.Theta[I]) * (F - double(I));
}

FWbRailFrame FWbTrainRender::BentAt(const FWbRailFrame& Body, const FBend& B, double Ahead)
{
	if (B.Half <= 0.0) { return Body.Child(FVector(0.0, -Ahead, 0.0)); }
	// The vertex shader's sum (car_materials.CAR_BEND) and the core's (wb::present::bent_frame): eight steps.
	const double H = Ahead / 8.0;
	double Px = 0.0, Py = 0.0;
	for (int32 k = 0; k < 8; ++k)
	{
		const double A = BendTheta(B, (k + 0.5) * H);
		Px += FMath::Cos(A) * H;
		Py += FMath::Sin(A) * H;
	}
	const double A = BendTheta(B, Ahead);
	const double C = FMath::Cos(A), S = FMath::Sin(A);
	FWbRailFrame F = Body;
	F.O = Body.O - Body.Y * Px + Body.X * Py;   // ahead is the asset's -Y, left its +X
	F.X = Body.X * C + Body.Y * S;
	F.Y = Body.Y * C - Body.X * S;
	return F;
}

FWbRailFrame FWbTrainRender::BentParent(const FWbRailFrame& Body, const FBend& B, double AtY)
{
	if (B.Half <= 0.0) { return Body; }
	FWbRailFrame F = BentAt(Body, B, -AtY);
	F.O -= F.Y * AtY;
	return F;
}

namespace
{
	/** Every scalar, vector and texture parameter Src has (its own or its parents'), set on Dst. */
	void CopyAllParameters(UMaterialInstanceDynamic* Dst, UMaterialInterface* Src)
	{
		if (!Dst || !Src) { return; }
		TArray<FMaterialParameterInfo> Infos;
		TArray<FGuid> Ids;
		Src->GetAllScalarParameterInfo(Infos, Ids);
		for (const FMaterialParameterInfo& I : Infos) { float V = 0.0f; if (Src->GetScalarParameterValue(FHashedMaterialParameterInfo(I), V)) { Dst->SetScalarParameterValueByInfo(I, V); } }
		Infos.Reset(); Ids.Reset();
		Src->GetAllVectorParameterInfo(Infos, Ids);
		for (const FMaterialParameterInfo& I : Infos) { FLinearColor V; if (Src->GetVectorParameterValue(FHashedMaterialParameterInfo(I), V)) { Dst->SetVectorParameterValueByInfo(I, V); } }
		Infos.Reset(); Ids.Reset();
		Src->GetAllTextureParameterInfo(Infos, Ids);
		for (const FMaterialParameterInfo& I : Infos) { UTexture* V = nullptr; if (Src->GetTextureParameterValue(FHashedMaterialParameterInfo(I), V) && V) { Dst->SetTextureParameterValueByInfo(I, V); } }
	}
}

UMaterialInterface* FWbTrainRender::CarMaster(UMaterialInterface* M)
{
	const UMaterial* Base = M ? M->GetBaseMaterial() : nullptr;
	if (!Base) { return nullptr; }
	const FName Own = Base->GetFName();
	if (const TObjectPtr<UMaterialInterface>* Found = CarMasters.Find(Own)) { return Found->Get(); }
	static const TMap<FName, FString> Car = {
		{ TEXT("M_Asset"), TEXT("M_AssetCar") },
		{ TEXT("M_AssetNoSnow"), TEXT("M_AssetCarNoSnow") },
		{ TEXT("M_Glass"), TEXT("M_GlassCar") },
		{ TEXT("M_Emit"), TEXT("M_EmitCar") },
	};
	UMaterialInterface* Master = nullptr;
	if (const FString* Name = Car.Find(Own))
	{
		Master = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Generated/Materials/%s.%s"), **Name, **Name));
		// Not a UObject: nothing else tells the garbage collector (the packaged game collects it; see FadeBase).
		if (Master) { Master->AddToRoot(); }
		else { UE_LOG(LogWb, Display, TEXT("LogWb: rail: %s is not built (Tools/Editor/car_materials.py): rolling stock is drawn rigid"), **Name); }
	}
	CarMasters.Add(Own, Master);
	return Master;
}

UMaterialInterface* FWbTrainRender::DoorMaster(UMaterialInterface* M)
{
	const UMaterial* Base = M ? M->GetBaseMaterial() : nullptr;
	const FString Own = Base ? Base->GetName() : FString();
	const TCHAR* Name = Own.Contains(TEXT("Glass")) ? TEXT("M_GlassFade") : Own.Contains(TEXT("Emit")) ? TEXT("M_EmitFade") : nullptr;
	if (!Name) { return FadeBase; }
	const FName Key(Name);
	if (const TObjectPtr<UMaterialInterface>* Found = CarMasters.Find(Key)) { return Found->Get() ? Found->Get() : FadeBase.Get(); }
	UMaterialInterface* Master = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Generated/Materials/%s.%s"), Name, Name));
	if (Master) { Master->AddToRoot(); }
	CarMasters.Add(Key, Master);
	return Master ? Master : FadeBase.Get();
}

bool FWbTrainRender::BendMaterials(UInstancedStaticMeshComponent* C)
{
	UStaticMesh* M = C ? C->GetStaticMesh() : nullptr;
	if (!M || !Owner || FWbTune::Get().F(TEXT("rail.bend_cars"), 1.0f) < 0.5f) { return false; }
	const int32 N = M->GetStaticMaterials().Num();
	TArray<UMaterialInterface*> Masters;
	for (int32 i = 0; i < N; ++i)
	{
		UMaterialInterface* Master = CarMaster(C->GetMaterial(i));
		if (!Master) { return false; }   // every slot or none: a part of the body left rigid would stand off it
		Masters.Add(Master);
	}
	for (int32 i = 0; i < N; ++i)
	{
		UMaterialInterface* Was = C->GetMaterial(i);
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Masters[i], Owner);
		CopyAllParameters(Mid, Was);
		C->SetMaterial(i, Mid);
	}
	return true;
}

void FWbTrainRender::Init(AActor* InOwner, FWbRailSim* InSim)
{
	Owner = InOwner;
	Sim = InSim;
}

int32 FWbTrainRender::BatchOf(FName Mesh, const TArray<TPair<FName, FLinearColor>>& Tints, int32 Look)
{
	const FName Key = Look > 0 ? FName(*FString::Printf(TEXT("%s#look%d"), *Mesh.ToString(), Look)) : Mesh;
	if (const int32* Found = BatchIndex.Find(Key)) { return *Found; }
	FBatch Batch;
	Batch.Mesh = Mesh;
	Batch.Tints = Tints;
	const int32 Index = Batches.Add(MoveTemp(Batch));
	BatchIndex.Add(Key, Index);
	return Index;
}

void FWbTrainRender::BuildKinds(const wb::Content& Content)
{
	Kinds.SetNum(int32(Content.vehicles.size()));
	for (int32 i = 0; i < Kinds.Num(); ++i)
	{
		FKind& Kind = Kinds[i];
		Kind.Asset = AssetOfVehicle(Content.vehicles[size_t(i)]);
		Kind.Parts.Reset();
		Kind.BodyBatch = BatchOf(Kind.Asset);
		// vehicles-engine (quality pass): body variants (private owners' wagons, numbered coaches): full exports of their own
		// with the same parts, one picked per vehicle (BodyBatchFor). Only those imported count.
		Kind.BodyBatches.Reset();
		TArray<FName> BodyIds = { Kind.Asset };
		// Colour variants ("variants": [{"slot": ..., "colors": ["#rrggbb", ...]}]): combination k paints every listed slot
		// in its k-th colour (modulo its list), so a type has as many looks as its longest list.
		TArray<TArray<TPair<FName, FLinearColor>>> Combos;
		if (const FWbAssetInfo* Info = FWbAssets::Get().Find(Kind.Asset); Info && Info->Sidecar.IsValid())
		{
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if (Info->Sidecar->TryGetArrayField(TEXT("body_variants"), List) && List)
			{
				for (const TSharedPtr<FJsonValue>& V : *List)
				{
					const FName Id(*V->AsString());
					if (Id != Kind.Asset && !Id.IsNone() && WbRail::FindMesh(Id)) { BodyIds.Add(Id); }
				}
			}
			const TArray<TSharedPtr<FJsonValue>>* Vars = nullptr;
			if (Info->Sidecar->TryGetArrayField(TEXT("variants"), Vars) && Vars)
			{
				int32 Most = 0;
				TArray<TPair<FName, TArray<FLinearColor>>> Slots;
				for (const TSharedPtr<FJsonValue>& V : *Vars)
				{
					const TSharedPtr<FJsonObject> O = V.IsValid() ? V->AsObject() : nullptr;
					FString Slot;
					const TArray<TSharedPtr<FJsonValue>>* Colours = nullptr;
					if (!O.IsValid() || !O->TryGetStringField(TEXT("slot"), Slot) || !O->TryGetArrayField(TEXT("colors"), Colours)) { continue; }
					TPair<FName, TArray<FLinearColor>>& S = Slots.AddDefaulted_GetRef();
					S.Key = FName(*Slot);
					for (const TSharedPtr<FJsonValue>& C : *Colours) { S.Value.Add(FLinearColor::FromSRGBColor(FColor::FromHex(C->AsString()))); }
					Most = FMath::Max(Most, S.Value.Num());
				}
				for (int32 k = 0; k < FMath::Min(Most, 12); ++k)
				{
					TArray<TPair<FName, FLinearColor>>& C = Combos.AddDefaulted_GetRef();
					for (const TPair<FName, TArray<FLinearColor>>& S : Slots) { if (S.Value.Num() > 0) { C.Emplace(S.Key, S.Value[k % S.Value.Num()]); } }
				}
			}
		}
		for (const FName& BodyId : BodyIds)
		{
			if (Combos.Num() == 0) { Kind.BodyBatches.Add(BodyId == Kind.Asset ? Kind.BodyBatch : BatchOf(BodyId)); continue; }
			for (int32 k = 0; k < Combos.Num(); ++k) { Kind.BodyBatches.Add(BatchOf(BodyId, Combos[k], k + 1)); }
		}
		Batches[Kind.BodyBatch].bBody = true;
		for (const int32 B : Kind.BodyBatches) { Batches[B].bBody = true; }
		const FWbRailAssetDef& Def = WbRail::Asset(Kind.Asset);
		int32 Bogies = 0;
		double Driver = 0.0, AnyWheel = 0.0;
		for (const FWbRailPartDef& P : Def.Parts)
		{
			FPart Part;
			Part.Batch = BatchOf(P.Mesh);
			Part.Kind = P.Kind;
			Part.At = P.At;
			Part.Radius = P.Radius;
			Part.Crank = P.CrankRadius;
			Part.Phase = P.PhaseRad;
			Part.Rod = P.RodLength;
			if (P.Kind == EWbRailPart::Cargo)
			{
				const FWbAssetInfo* LoadInfo = FWbAssets::Get().Find(P.Mesh);
				Part.Height = LoadInfo && LoadInfo->BoundsM.IsValid ? FMath::Max(LoadInfo->BoundsM.Max.Z - FMath::Max(LoadInfo->BoundsM.Min.Z, 0.0), 0.1) : 1.0;
			}
			if (P.Kind == EWbRailPart::Wheelset)
			{
				if (P.CrankRadius > 0.0 && Driver <= 0.0) { Driver = P.Radius; }
				if (AnyWheel <= 0.0) { AnyWheel = P.Radius; }
			}
			if (P.Kind == EWbRailPart::Pantograph)
			{
				// rail (the decades): the stated motion (sidecar notes, eras_kit.pose_pantograph): a two-link arm from the
				// hinge to a head that stays level and head_dy ahead of it. The rear one (+Y: trailing when the vehicle
				// leads with its front) is raised to the contact wire, the others folded; a lone one is raised.
				int32 Pantos = 0;
				for (const FWbRailPartDef& Q : Def.Parts) { Pantos += Q.Kind == EWbRailPart::Pantograph ? 1 : 0; }
				// vehicles-engine (quality pass): solved both ways, raised and folded; which one shows is chosen per vehicle
				// as it runs (the trailing one up: PoseVehicle), a lone one always up.
				const double WireZ = FWbTune::Get().F(TEXT("rail.contact_wire_m"), 5.5f);
				const double D0 = P.PantoHeadDy, L1 = FMath::Max(P.PantoL1, 0.1), L2 = FMath::Max(P.PantoL2, 0.1);
				double T1s[2], Bs[2], Hs[2];
				FVector Knees[2];
				for (int32 Up = 0; Up < 2; ++Up)
				{
					const double H = FMath::Max(Up ? WireZ - P.At.Z - P.PantoHeadTopDz : P.PantoRestH, 0.05);
					const double Dist = FMath::Clamp(FMath::Sqrt(D0 * D0 + H * H), 0.01, L1 + L2 - 0.001);
					const double Alpha = FMath::Atan2(H, D0);
					const double Gamma = FMath::Acos(FMath::Clamp((L1 * L1 + Dist * Dist - L2 * L2) / (2.0 * L1 * Dist), -1.0, 1.0));
					T1s[Up] = Alpha - Gamma;
					Knees[Up] = FVector(0.0, L1 * FMath::Cos(T1s[Up]), L1 * FMath::Sin(T1s[Up]));
					Bs[Up] = FMath::Atan2(H - Knees[Up].Z, Knees[Up].Y - D0);
					Hs[Up] = H;
				}
				const int8 End = Pantos <= 1 ? 0 : (P.At.Y > 0.0 ? 1 : -1);   // 0: always up; else the end of the vehicle it stands at
				Part.bFlip = P.bPantoFlip;
				Part.PantoEnd = End;
				Part.AngleX = T1s[1]; Part.AngleXDown = T1s[0];
				Kind.Parts.Add(Part);
				for (const FWbRailPartDef& C : P.Children)
				{
					FPart Child;
					Child.Batch = BatchOf(C.Mesh);
					Child.Kind = EWbRailPart::Pantograph;
					Child.At = P.At;
					Child.bFlip = P.bPantoFlip;
					Child.PantoEnd = End;
					if (C.Kind == EWbRailPart::PantographUpper) { Child.Offset = Knees[1]; Child.AngleX = -Bs[1]; Child.OffsetDown = Knees[0]; Child.AngleXDown = -Bs[0]; }
					else { Child.Offset = FVector(0.0, D0, Hs[1]); Child.OffsetDown = FVector(0.0, D0, Hs[0]); }
					Kind.Parts.Add(Child);
				}
				continue;
			}
			if (P.Kind == EWbRailPart::Bogie)
			{
				Part.bIsBogie = true;
				Part.Bogie = Bogies;
				Kind.Parts.Add(Part);
				for (const FWbRailPartDef& C : P.Children)
				{
					FPart Child;
					Child.Batch = BatchOf(C.Mesh);
					Child.Kind = C.Kind;
					Child.Bogie = Bogies;
					Child.At = C.At;
					Child.Radius = C.Radius;
					Kind.Parts.Add(Child);
				}
				++Bogies;
			}
			else
			{
				Kind.Parts.Add(Part);
			}
		}
		Kind.DriverRadius = Driver > 0.0 ? Driver : (AnyWheel > 0.0 ? AnyWheel : 0.5);
		Kind.Capacity = double(Content.vehicles[size_t(i)].capacity);
	}
	bKindsBuilt = true;
}

void FWbTrainRender::Rebuild(const wb::Snapshot& Snapshot)
{
	for (FBatch& Batch : Batches) { Batch.Count = 0; Batch.Custom.Reset(); Batch.Lamps.Reset(); Batch.Car.Reset(); }
	Layouts.SetNum(int32(Snapshot.trains.size()));
	Trains.SetNum(int32(Snapshot.trains.size()));
	int32 Vehicles = 0;
	for (int32 t = 0; t < Layouts.Num(); ++t)
	{
		const wb::present::TrainView& View = Snapshot.trains[size_t(t)];
		FLayout& Layout = Layouts[t];
		Layout.Slots.Reset();
		Layout.SlotBatch.Reset();
		FWbTrainState& State = Trains[t];
		State = FWbTrainState();
		State.Id = View.id;
		State.FirstVehicle = Vehicles;
		for (const wb::u16 Type : View.vehicles)
		{
			if (!Kinds.IsValidIndex(Type)) { continue; }
			const FKind& Kind = Kinds[Type];
			if (State.NumVehicles == 0) { State.LocoAsset = Kind.Asset; State.DriverRadius = Kind.DriverRadius; }
			// How this vehicle has weathered: its kind's age (the express is the best kept, the goods wagons the
			// worst), varied per vehicle; body and parts share it, so a wheel is as dirty as its wagon. The hook
			// for the simulation: WbWeather::ForVehicle takes the distance run since cleaning and the years since
			// paint; write the result here again when they change.
			float Data[WbWeather::NumFloats];
			const FWbAssetInfo* Info = FWbAssets::Get().Find(Kind.Asset);
			const uint32 Key = View.id * 131u + uint32(State.NumVehicles) * 7919u + 17u;
			WbWeather::Fill(Data, 0.5f, 1.0f, Info ? WbWeather::ForVehicle(*Info, Key) : FWbWeatherInstance());
			auto Take = [&](int32 BatchIndex)
			{
				FBatch& B = Batches[BatchIndex];
				B.Custom.SetNumZeroed((B.Count + 1) * WbWeather::NumFloats);
				FMemory::Memcpy(&B.Custom[B.Count * WbWeather::NumFloats], Data, sizeof(Data));
				Layout.Slots.Add(B.Count++);
				Layout.SlotBatch.Add(BatchIndex);
			};
			// Lamps (M_Emit, custom floats 12 and 13; slots emit_head and emit_tail): the white head lamps at the leading end
			// of the first vehicle only, the red tail lamps at the trailing end of the last only (the art's Y of that end:
			// -1 its front, +1 its back; 0 off). The consist counts from the front of the way it runs.
			{
				const int32 V = State.NumVehicles, N = int32(View.vehicles.size());
				const bool bBack = V < int32(View.vehicle_flags.size()) && (View.vehicle_flags[size_t(V)] & 1) != 0;
				FBatch& B = Batches[BodyBatchFor(Kind, View, V)];
				B.Lamps.Add(B.Count, FVector2f(V == 0 ? (bBack ? 1.0f : -1.0f) : 0.0f, V == N - 1 ? (bBack ? -1.0f : 1.0f) : 0.0f));
			}
			Take(BodyBatchFor(Kind, View, State.NumVehicles));
			for (const FPart& Part : Kind.Parts) { Take(Part.Batch); }
			++State.NumVehicles;
			++Vehicles;
		}
	}
	Bodies.SetNum(Vehicles);
	VehicleLength.Init(12.0, Vehicles);
	VehicleOut.Init(1, Vehicles);
	VehicleBend.Init(FBend(), Vehicles);
	Stats.Trains = Layouts.Num();
	Stats.Vehicles = Vehicles;
	Stats.Instances = 0;
	Stats.Components = 0;
	for (FBatch& Batch : Batches)
	{
		Batch.Transforms.SetNum(Batch.Count);
		for (FTransform& Xf : Batch.Transforms) { Xf = FTransform(FQuat::Identity, FVector(0, 0, -100000.0), FVector::OneVector); }
		if (Batch.Count > 0 && !Batch.Component.IsValid())
		{
			// + the lamps' two; a body: + its bend (trains, night 5)
			Batch.Component = WbRail::MakeInstances(Owner, Batch.Mesh, Batch.bBody ? CarFloats : WbWeather::NumFloats + 2, true);
			// Without the previous transform of every instance the temporal anti-aliasing smears whatever moves:
			// the rods and spokes came out as ghosts in the first captures.
			if (UInstancedStaticMeshComponent* New = Batch.Component.Get())
			{
				New->SetHasPerInstancePrevTransforms(true);
				SetLampRoles(New);
				// a colour variant: its slots tinted (the art's paint slots carry dirt and detail; the colour is the look's)
				if (UStaticMesh* M = New->GetStaticMesh())
				{
					const TArray<FStaticMaterial>& Slots = M->GetStaticMaterials();
					for (const TPair<FName, FLinearColor>& T : Batch.Tints)
					{
						for (int32 i = 0; i < Slots.Num(); ++i)
						{
							if (Slots[i].MaterialSlotName != T.Key && Slots[i].ImportedMaterialSlotName != T.Key) { continue; }
							if (UMaterialInterface* Base = New->GetMaterial(i))
							{
								UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, Owner);
								Mid->SetVectorParameterValue(TEXT("Tint"), T.Value);
								New->SetMaterial(i, Mid);
							}
						}
					}
				}
				// trains (night 5): a body is drawn bent along the track (its slots in the car masters, when they are built)
				Batch.bBent = Batch.bBody && New->NumCustomDataFloats >= CarFloats && BendMaterials(New);
			}
		}
		Batch.Previous.Reset();
		if (UInstancedStaticMeshComponent* C = Batch.Component.Get())
		{
			C->ClearInstances();
			if (Batch.Count > 0)
			{
				C->AddInstances(Batch.Transforms, false, true);
				for (int32 i = 0; i < Batch.Count && (i + 1) * WbWeather::NumFloats <= Batch.Custom.Num(); ++i)
				{
					C->SetCustomData(i, MakeArrayView(&Batch.Custom[i * WbWeather::NumFloats], WbWeather::NumFloats), false);
				}
				for (int32 i = 0; i < Batch.Count && C->NumCustomDataFloats >= WbWeather::NumFloats + 2; ++i)
				{
					const FVector2f* L = Batch.Lamps.Find(i);
					C->SetCustomDataValue(i, WbWeather::NumFloats, L ? L->X : 0.0f, false);
					C->SetCustomDataValue(i, WbWeather::NumFloats + 1, L ? L->Y : 0.0f, false);
				}
				if (Batch.bBent)   // the whole record, the bend (written by PoseOne every frame) unbent until then
				{
					Batch.Car.SetNumZeroed(Batch.Count * CarFloats);
					for (int32 i = 0; i < Batch.Count; ++i)
					{
						if ((i + 1) * WbWeather::NumFloats <= Batch.Custom.Num()) { FMemory::Memcpy(&Batch.Car[i * CarFloats], &Batch.Custom[i * WbWeather::NumFloats], WbWeather::NumFloats * sizeof(float)); }
						const FVector2f* L = Batch.Lamps.Find(i);
						Batch.Car[i * CarFloats + WbWeather::NumFloats] = L ? L->X : 0.0f;
						Batch.Car[i * CarFloats + WbWeather::NumFloats + 1] = L ? L->Y : 0.0f;
					}
				}
				C->MarkRenderStateDirty();
			}
			Stats.Instances += Batch.Count;
			++Stats.Components;
		}
	}
}

void FWbTrainRender::SetLampRoles(UInstancedStaticMeshComponent* C) const
{
	// M_Emit's LampRole: 1 a head lamp, 2 a tail lamp (lit by the instance's custom floats 12 and 13); 0, the default, always lit.
	UStaticMesh* M = C ? C->GetStaticMesh() : nullptr;
	if (!M || !Owner) { return; }
	const TArray<FStaticMaterial>& Slots = M->GetStaticMaterials();
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		const FString Name = (Slots[i].ImportedMaterialSlotName.IsNone() ? Slots[i].MaterialSlotName : Slots[i].ImportedMaterialSlotName).ToString();
		const float Role = Name.StartsWith(TEXT("emit_head")) ? 1.0f : Name.StartsWith(TEXT("emit_tail")) ? 2.0f : 0.0f;
		if (Role <= 0.0f) { continue; }
		if (UMaterialInterface* Base = C->GetMaterial(i))
		{
			UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, Owner);
			Mid->SetScalarParameterValue(TEXT("LampRole"), Role);
			C->SetMaterial(i, Mid);
		}
	}
}

void FWbTrainRender::PoseOne(const wb::Snapshot& Snapshot, int32 TrainIndex, double Alpha)
{
	const wb::present::TrainView& View = Snapshot.trains[size_t(TrainIndex)];
	FWbTrainState& State = Trains[TrainIndex];
	const FLayout& Layout = Layouts[TrainIndex];
	int32 Slot = 0;
	int32 BodyIndex = State.FirstVehicle;
	// A vehicle that is not on the map (its train waits in a depot, or it has not come out of the depot yet) keeps
	// its instances, far below the land: nothing is added or removed while a train leaves its depot.
	static const FTransform Away(FQuat::Identity, FVector(0.0, 0.0, -1.0e7));
	const auto PutAway = [&](wb::u16 Type)
	{
		if (!Kinds.IsValidIndex(Type)) { return; }
		const FKind& Kind = Kinds[Type];
		if (Slot + 1 + Kind.Parts.Num() > Layout.Slots.Num()) { return; }
		Batches[BodyBatchFor(Kind, View, BodyIndex - State.FirstVehicle)].Transforms[Layout.Slots[Slot++]] = Away;
		Bodies[BodyIndex++] = FWbRailFrame::Facing(FVector(0.0, 0.0, -1.0e5), FVector(0.0, 1.0, 0.0), FVector::UpVector);
		for (const FPart& Part : Kind.Parts) { Batches[Part.Batch].Transforms[Layout.Slots[Slot++]] = Away; }
	};
	State.State = View.state;
	if constexpr (requires { View.wreck_left; }) { State.WreckLeft = uint32(View.wreck_left); }
	State.bInShed = false;   // rail (depot doors): UpdateDoors says otherwise
	if (wb::TrainState(View.state) == wb::TrainState::InDepot || View.path.empty())
	{
		State.Speed = 0.0;
		for (const wb::u16 Type : View.vehicles) { PutAway(Type); }
		return;
	}
	wb::present::TrainPose Pose;
	Sim->PoseTrain(Snapshot.map->map, View, Alpha, Pose);
	State.Speed = Pose.speed_m_s;
	State.Rolled = Pose.rolled_m;
	const wb::Content& Content = Sim->Content();
	for (const wb::present::VehiclePose& Vp : Pose.vehicles)
	{
		if (!Kinds.IsValidIndex(Vp.type)) { continue; }
		// Still in its depot (the simulation lets a train out vehicle by vehicle): without the door layer it is not
		// drawn; with it, it is posed where it stands in the shed and dissolves in as it passes the door.
		if (!Vp.visible && !FadeBase) { PutAway(Vp.type); continue; }
		if (VehicleLength.IsValidIndex(BodyIndex))
		{
			VehicleLength[BodyIndex] = Vp.type < Content.vehicles.size() ? Content.vehicles[Vp.type].length_mm / 1000.0 : 12.0;
			VehicleOut[BodyIndex] = Vp.visible ? 1 : 0;
		}
		const FKind& Kind = Kinds[Vp.type];
		if (Slot + 1 + Kind.Parts.Num() > Layout.Slots.Num()) { break; }
		const int32 VehicleNo = BodyIndex - State.FirstVehicle;
		// trains (night 5): bent along the track under it when its batch draws bent bodies (a wreck stays rigid): its
		// frame is the track's at its mid, and the vertex shader turns the rest of it with the track's heading.
		const int32 BodyBatchNo = BodyBatchFor(Kind, View, VehicleNo);
		FBatch& BodyB = Batches[BodyBatchNo];
		const bool bBend = BodyB.bBent && View.state != 10;
		FBend Bend;
		if (bBend)
		{
			Bend.Half = 0.5 * (Vp.type < Content.vehicles.size() ? Content.vehicles[Vp.type].length_mm / 1000.0 : 12.0);
			for (int32 k = 0; k < 9; ++k) { Bend.Theta[k] = Vp.bend[k]; }
		}
		const int32 BodySlot = Layout.Slots[Slot];
		if (BodyB.bBent && BodyB.Car.IsValidIndex((BodySlot + 1) * CarFloats - 1))
		{
			float* C = &BodyB.Car[BodySlot * CarFloats + BendFirst];
			C[0] = float(Bend.Half);
			for (int32 k = 0; k < 9; ++k) { if (k != 4) { C[1 + (k < 4 ? k : k - 1)] = float(Bend.Theta[k]); } }
		}
		if (VehicleBend.IsValidIndex(BodyIndex)) { VehicleBend[BodyIndex] = Bend; }
		FWbRailFrame Body = bBend ? FWbRailFrame::Facing(V3(Vp.mid.pos), V3(Vp.mid.forward), V3(Vp.mid.up))
			: FWbRailFrame::Facing(V3(Vp.body.pos), V3(Vp.body.forward), V3(Vp.body.up));
		if (View.state == 10)   // wb::TrainState::Crashed
		{
			// vehicles-engine (night 4): a wreck (docs/mechanics/20-train-crashes.md). The cars jack-knife off the rails, the
			// front ones worst: each turned out of line, pushed aside and rolled over on its side a little, the same for that
			// car every frame (by the train and its place); the trucks stay under the body.
			const uint32 H = HashCombine(GetTypeHash(View.id), GetTypeHash(uint32(VehicleNo) * 2654435761u));
			const double Worst = FMath::Clamp(1.0 - 0.18 * double(VehicleNo), 0.25, 1.0);
			const double Side = (VehicleNo % 2 == 0) ? 1.0 : -1.0;
			const double Yaw = FMath::DegreesToRadians(Side * Worst * (16.0 + double(H % 22)));      // (the first round, 8-25 degrees, read as two trains quietly stopped)
			const double Roll = FMath::DegreesToRadians(Side * Worst * (12.0 + double((H >> 8) % 26)));
			FWbRailFrame W = Body.AboutZ(Yaw);
			const FVector Across = W.X;
			W = FWbRailFrame::Facing(FVector::ZeroVector, -W.Y, W.Z);   // (re-normalised frame)
			W.O = Body.O + Across * (Side * Worst * 2.4) + FVector(0, 0, 1.4 * FMath::Abs(FMath::Sin(Roll)));
			FWbRailFrame R = W;
			const double C = FMath::Cos(Roll), S = FMath::Sin(Roll);
			R.X = W.X * C + W.Z * S; R.Z = W.Z * C - W.X * S;   // roll about the car's own length
			Body = R;
		}
		Bodies[BodyIndex++] = Body;
		const int32 BodyBatch = BodyBatchNo;
		if (View.state == 10)
		{
			wb::present::VehiclePose Off = Vp;
			Off.bogies.clear();   // the trucks with the body, not on the track
			PoseVehicle(Kind, Off, Body, Pose.rolled_m, [&](int32 Batch, const FTransform& Xf) { Batches[Batch].Transforms[Layout.Slots[Slot++]] = Xf; }, BodyBatch);
		}
		else
		{
			PoseVehicle(Kind, Vp, Body, Pose.rolled_m, [&](int32 Batch, const FTransform& Xf) { Batches[Batch].Transforms[Layout.Slots[Slot++]] = Xf; }, BodyBatch, bBend ? &Bend : nullptr);
		}
	}
}

int32 FWbTrainRender::BodyBatchFor(const FKind& Kind, const wb::present::TrainView& View, int32 V) const
{
	if (Kind.BodyBatches.Num() <= 1) { return Kind.BodyBatch; }
	// By the train and the vehicle's place counted from the nearer end, and which way it faces against that end: the same
	// wagon keeps its livery when its train turns round (the core then counts the consist from the other end).
	const int32 N = int32(View.vehicles.size());
	const int32 Near = FMath::Min(V, N - 1 - V);
	const bool bBack = V >= 0 && V < int32(View.vehicle_flags.size()) && (View.vehicle_flags[size_t(V)] & 1) != 0;
	const uint32 Side = uint32((V < N - 1 - V) != bBack);
	const uint32 H = HashCombine(GetTypeHash(View.id * 2654435761u), GetTypeHash(uint32(Near) * 2u + Side));
	return Kind.BodyBatches[int32(H % uint32(Kind.BodyBatches.Num()))];
}

void FWbTrainRender::PoseVehicle(const FKind& Kind, const wb::present::VehiclePose& Vp, const FWbRailFrame& Body, double RolledM, TFunctionRef<void(int32 Batch, const FTransform& Xf)> Out, int32 BodyBatch, const FBend* Bend) const
{
	Out(BodyBatch >= 0 ? BodyBatch : Kind.BodyBatch, Body.ToUE());
		// One angle for everything on the driving axles, so rods and wheels can never drift apart.
		const double Drive = RolledM / Kind.DriverRadius;
		FWbRailFrame BogieFrame = Body;
		for (const FPart& Part : Kind.Parts)
		{
			FWbRailFrame F = Body;
			// trains (night 5): on a bent body, a part it carries sits where the bent body has its anchor
			const FWbRailFrame Carrier = Bend ? BentParent(Body, *Bend, Part.At.Y) : Body;
			if (Part.bIsBogie)
			{
				if (Part.Bogie < int32(Vp.bogies.size()))
				{
					const wb::present::Xform& B = Vp.bogies[size_t(Part.Bogie)];
					// The pivot stays where the body carries it; the truck turns to the track under it.
					BogieFrame = FWbRailFrame::Facing(Carrier.Point(Part.At), V3(B.forward), V3(B.up));
				}
				else
				{
					BogieFrame = Carrier.Child(Part.At);
				}
				F = BogieFrame;
			}
			else
			{
				const FWbRailFrame& Parent = Part.Bogie >= 0 ? BogieFrame : Carrier;
				switch (Part.Kind)
				{
				case EWbRailPart::Wheelset:
					F = Parent.Child(Part.At).AboutX(RolledM / Part.Radius);
					break;
				case EWbRailPart::CouplingRod:
				{
					// Stays level; its pin end travels the crank circle. Origin: the pin when it is straight down.
					const double A = Drive + Part.Phase;
					F = Parent.Child(Part.At + FVector(0.0, Part.Crank * FMath::Sin(A), Part.Crank - Part.Crank * FMath::Cos(A)));
					break;
				}
				case EWbRailPart::Crosshead:
				case EWbRailPart::ConnectingRod:
				{
					// Exact slider-crank: the big end stays on the crank pin at every angle.
					const double A = Drive + Part.Phase;
					const double R = Part.Crank, L = FMath::Max(Part.Rod, R + 0.01);
					const double Lift = -R * FMath::Cos(A);
					const double Slide = R * FMath::Sin(A) + L - FMath::Sqrt(L * L - Lift * Lift);
					F = Parent.Child(Part.At + FVector(0.0, Slide, 0.0));
					if (Part.Kind == EWbRailPart::ConnectingRod) { F = F.AboutX(FMath::Asin(Lift / L)); }
					break;
				}
				case EWbRailPart::Cargo:
				{
					// The load shows only while the wagon carries some, and sinks into it as it empties (by its own height
					// times the share missing; the wagon's sides hide what has sunk). An empty wagon on its way back is empty.
					const double Fill = Kind.Capacity > 0.0 ? FMath::Clamp(double(Vp.load) / Kind.Capacity, 0.0, 1.0) : (Vp.load > 0 ? 1.0 : 0.0);
					if (Vp.load == 0) { Out(Part.Batch, FTransform(FQuat::Identity, FVector(0.0, 0.0, -1.0e7))); continue; }
					F = Parent.Child(Part.At - FVector(0.0, 0.0, (1.0 - FMath::Lerp(0.25, 1.0, Fill)) * Part.Height));
					break;
				}
				case EWbRailPart::Pantograph:
				{
					// rail (the decades): from the hinge (turned half round for one that reaches the other way).
					FWbRailFrame Hinge = Parent.Child(Part.At);
					if (Part.bFlip) { Hinge = Hinge.AboutZ(UE_DOUBLE_PI); }
					// the trailing one is up: the vehicle's back (+Y) trails unless it runs reversed
					const bool bUp = Part.PantoEnd == 0 || Part.PantoEnd == (Vp.reversed ? -1 : 1);
					F = bUp ? Hinge.Child(Part.Offset).AboutX(Part.AngleX) : Hinge.Child(Part.OffsetDown).AboutX(Part.AngleXDown);
					break;
				}
				default:
					F = Parent.Child(Part.At);
					break;
				}
			}
			Out(Part.Batch, F.ToUE());
		}
}

void FWbTrainRender::Update(const wb::Snapshot& Snapshot, double Alpha, double DeltaSeconds)
{
	if (!Owner || !Sim || !Snapshot.map) { return; }
	if (!bKindsBuilt) { BuildKinds(Sim->Content()); }
	// The instance layout only changes when trains or consists do.
	uint64 Sig = Snapshot.trains.size();
	TMap<uint32, uint64> NewTrainSigs;
	NewTrainSigs.Reserve(int32(Snapshot.trains.size()));
	for (const wb::present::TrainView& View : Snapshot.trains)
	{
		uint64 T = 1469598103934665603ull;
		for (const wb::u16 Type : View.vehicles) { T = T * 1099511628211ull + Type; }
		for (const wb::u8 Flag : View.vehicle_flags) { T = T * 1099511628211ull + Flag; }   // which way each faces: its lamps
		NewTrainSigs.Add(View.id, T);
		Sig = (Sig * 1099511628211ull + View.id) * 1099511628211ull + T;
	}
	bool bRebuilt = false;
	// vehicles-engine (night 4): a rebuild (any train's consist changed: every turn-round) used to give every train one frame
	// without motion (its previous place = its new place), and the upscaler smeared the moving ones. A train whose own consist
	// is unchanged keeps last frame's transforms as its previous ones.
	TMap<uint32, TArray<FTransform>> KeepPrev;
	if (Sig != Signature)
	{
		for (int32 t = 0; t < Layouts.Num() && t < Trains.Num(); ++t)
		{
			const FLayout& L = Layouts[t];
			const uint64* Old = TrainSigs.Find(Trains[t].Id);
			const uint64* Now = NewTrainSigs.Find(Trains[t].Id);
			if (!Old || !Now || *Old != *Now || L.SlotBatch.Num() != L.Slots.Num()) { continue; }
			TArray<FTransform>& K = KeepPrev.Add(Trains[t].Id);
			K.Reserve(L.Slots.Num());
			for (int32 i = 0; i < L.Slots.Num(); ++i) { K.Add(Batches[L.SlotBatch[i]].Transforms.IsValidIndex(L.Slots[i]) ? Batches[L.SlotBatch[i]].Transforms[L.Slots[i]] : FTransform::Identity); }
		}
		Signature = Sig;
		Rebuild(Snapshot);
		bRebuilt = true;
	}
	TrainSigs = MoveTemp(NewTrainSigs);
	const double T0 = FPlatformTime::Seconds();
	// Every slot is written afresh each frame, so last frame's array simply becomes the previous one.
	for (FBatch& Batch : Batches)
	{
		if (Batch.Previous.Num() == Batch.Transforms.Num()) { Swap(Batch.Previous, Batch.Transforms); }
		else { Batch.Previous = Batch.Transforms; }
		// A part the door layer drew last frame was moved away from its own slot: its previous place is where it was.
		for (const TPair<int32, FTransform>& H : Batch.Hidden) { if (Batch.Previous.IsValidIndex(H.Key)) { Batch.Previous[H.Key] = H.Value; } }
		Batch.Hidden.Reset();
	}
	bool bFirst = bRebuilt;   // nothing has a previous place on the frame it appears
	ParallelFor(Layouts.Num(), [&](int32 TrainIndex) { PoseOne(Snapshot, TrainIndex, Alpha); });
	if (bRebuilt && KeepPrev.Num() > 0)
	{
		for (FBatch& Batch : Batches) { Batch.Previous = Batch.Transforms; }
		for (int32 t = 0; t < Layouts.Num() && t < Trains.Num(); ++t)
		{
			const TArray<FTransform>* K = KeepPrev.Find(Trains[t].Id);
			const FLayout& L = Layouts[t];
			if (!K || K->Num() != L.Slots.Num()) { continue; }
			for (int32 i = 0; i < L.Slots.Num(); ++i) { Batches[L.SlotBatch[i]].Previous[L.Slots[i]] = (*K)[i]; }
		}
		bFirst = false;
	}
	for (FWbTrainState& State : Trains)
	{
		double& Last = LastSpeed.FindOrAdd(State.Id, State.Speed);
		// The simulation's speed changes once a tick, so its raw derivative is a row of spikes: smooth it.
		double& Smooth = SmoothAccel.FindOrAdd(State.Id, 0.0);
		if (DeltaSeconds > 1e-5)
		{
			const double Raw = FMath::Clamp((State.Speed - Last) / DeltaSeconds, -3.0, 3.0);
			Smooth += (Raw - Smooth) * (1.0 - FMath::Exp(-DeltaSeconds * 2.5));
		}
		State.Accel = Smooth;
		Last = State.Speed;
	}
	// vehicles-engine (night 4): debug.motion_log 1: how evenly the first moving train is drawn. Each frame's step of its
	// front vehicle against speed x frame time: a stall (under half) or a jump (over 1.5x) is the jitter the player saw.
	if (FWbTune::Get().F(TEXT("debug.motion_log"), 0.0f) > 0.5f && Trains.Num() > 0 && Bodies.Num() > 0)
	{
		int32 Pick = -1;
		for (int32 t = 0; t < Trains.Num() && Pick < 0; ++t) { if (Trains[t].Speed > 2.0 && Bodies.IsValidIndex(Trains[t].FirstVehicle)) { Pick = t; } }
		if (Pick >= 0)
		{
			const FVector At = Bodies[Trains[Pick].FirstVehicle].O;
			if (MotionId == Trains[Pick].Id && DeltaSeconds > 1e-4)
			{
				const double Want = Trains[Pick].Speed * DeltaSeconds, Got = FVector::Dist(At, MotionLast);
				if (Want > 0.02 && Got < 50.0)
				{
					const double R = Got / Want;
					++MotionFrames; MotionStalls += R < 0.5 ? 1 : 0; MotionJumps += R > 1.5 ? 1 : 0; MotionDev += FMath::Abs(R - 1.0);
				}
			}
			MotionId = Trains[Pick].Id;
			MotionLast = At;
		}
		MotionClock += FMath::Max(DeltaSeconds, 0.0);
		if (MotionClock > 10.0 && MotionFrames > 0)
		{
			UE_LOG(LogWb, Display, TEXT("LogWb: motion: train %u: %d frames, %d stalls, %d jumps, mean |step/expected - 1| %.3f (alpha %.2f)"),
				MotionId, MotionFrames, MotionStalls, MotionJumps, MotionDev / MotionFrames, Alpha);
			MotionClock = 0.0; MotionFrames = MotionStalls = MotionJumps = 0; MotionDev = 0.0;
		}
	}
	UpdateDoors(Snapshot, Alpha, DeltaSeconds);   // rail (depot doors)
	const double T1 = FPlatformTime::Seconds();
	for (FBatch& Batch : Batches)
	{
		if (UInstancedStaticMeshComponent* C = Batch.Component.Get(); C && Batch.Count > 0)
		{
			if (Batch.bBent && Batch.Car.Num() >= Batch.Count * CarFloats && C->NumCustomDataFloats >= CarFloats)   // trains (night 5): the bend
			{
				for (int32 i = 0; i < Batch.Count; ++i) { C->SetCustomData(i, MakeArrayView(&Batch.Car[i * CarFloats], CarFloats), false); }
			}
			const bool bHavePrevious = !bFirst && Batch.Previous.Num() == Batch.Transforms.Num();
			C->BatchUpdateInstancesTransforms(0, Batch.Transforms, bHavePrevious ? Batch.Previous : Batch.Transforms, true, true, false);
		}
	}
	const double T2 = FPlatformTime::Seconds();
	Stats.PoseMs = (T1 - T0) * 1000.0;
	Stats.PushMs = (T2 - T1) * 1000.0;
}

const FWbTrainState* FWbTrainRender::FindTrain(uint32 Id) const
{
	for (const FWbTrainState& State : Trains) { if (State.Id == Id) { return &State; } }
	return nullptr;
}

// ---- rail (depot doors) ---------------------------------------------------------------------------

const FWbTrainRender::FDoor* FWbTrainRender::DoorAt(const FVector& Centre, double Length, uint32 DepotId) const
{
	// The shed (the goods shed for now) is 15 m long, centred on the depot's tile: a vehicle whose middle is anywhere
	// from half its length outside the door to the back of the shed and beyond is at that door.
	if (DepotId == wb::kNoId) { return nullptr; }
	for (const FDoor& D : Doors)
	{
		if (D.Id != DepotId) { continue; }
		const FVector2D R(Centre.X - D.At.X, Centre.Y - D.At.Y);
		const double Inside = FVector2D::DotProduct(R, D.In);
		const double Aside = FMath::Abs(R.X * D.In.Y - R.Y * D.In.X);
		if (Aside > 2.5 || FMath::Abs(Centre.Z - D.Z) > 4.0 || Inside < -(Length * 0.5 + 0.5) || Inside > 15.0 + Length) { continue; }
		return &D;
	}
	return nullptr;
}

namespace
{
	double DoorCutM() { return FWbTune::Get().F(TEXT("rail.door_cut_m"), 2.5f); }   // the cut: this far inside the door
}

void FWbTrainRender::PastCut(const FDoor& D, const FVector& Front, const FVector& Rear, double& Near, double& Far)
{
	const double Cut = DoorCutM();
	const double A = FVector2D::DotProduct(FVector2D(Front.X - D.At.X, Front.Y - D.At.Y), D.In) - Cut;
	const double B = FVector2D::DotProduct(FVector2D(Rear.X - D.At.X, Rear.Y - D.At.Y), D.In) - Cut;
	Near = FMath::Min(A, B);
	Far = FMath::Max(A, B);
}

void FWbTrainRender::UpdateDoors(const wb::Snapshot& Snapshot, double Alpha, double DeltaSeconds)
{
	if (!bFadeLooked)
	{
		bFadeLooked = true;
		FadeBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/Materials/M_AssetFade.M_AssetFade"));
		// >>> integration: FWbTrainRender is not a UObject, so nothing told the garbage collector about this material.
		// The editor keeps every loaded asset alive anyway; a packaged game collected it and the first train at a depot
		// door crashed in UMaterialInstanceDynamic::Create (14 Nov, v0.2.1 test package). Keep it for the game's life.
		if (FadeBase) { FadeBase->AddToRoot(); }
		// <<< integration
		if (!FadeBase) { UE_LOG(LogWb, Display, TEXT("LogWb: rail: M_AssetFade is not built (Tools/Editor/build_materials.py): trains appear and vanish at depot doors")); }
	}
	if (!FadeBase || !Snapshot.map) { return; }
	// The doors: each depot's shed opens 7.5 m from its tile's middle, on the side its track leaves by. Everything
	// here is in rail space, as the bodies are.
	Doors.Reset();
	for (const wb::DepotView& D : Snapshot.map->depots)
	{
		const FVector2D Centre((D.x + 0.5) * 8.0, (D.y + 0.5) * 8.0);
		const FVector2D Edge(D.x * 8.0 + wb::kEdgeHx[D.entry & 3] * 4.0, D.y * 8.0 + wb::kEdgeHy[D.entry & 3] * 4.0);
		FDoor Door;
		Door.In = (Centre - Edge).GetSafeNormal();
		Door.At = Centre - Door.In * 7.5;
		Door.Z = double(D.level) * wb::kLevelMm / 1000.0;
		Door.Id = D.id;
		Doors.Add(Door);
	}
	DoorBatches.SetNum(Batches.Num());
	for (FDoorBatch& D : DoorBatches) { D.Xf.Reset(); D.Prev.Reset(); D.Custom.Reset(); D.Keys.Reset(); }
	static const FTransform Away(FQuat::Identity, FVector(0.0, 0.0, -1.0e7));
	const double Cut = DoorCutM();
	// The door's cut in world centimetres (Unreal = (x, -y, z) * 100 of rail space): kept where dot(P.xy, N) <= D.
	const auto CutPlane = [&](const FDoor* D, float* Out)
	{
		if (!D) { Out[0] = 0.0f; Out[1] = 0.0f; Out[2] = 1.0e9f; return; }
		Out[0] = float(D->In.X);
		Out[1] = float(-D->In.Y);
		const FVector O = WbRail::Origin();   // rail space is drawn at WbRail::ToUE: shifted by the rail origin
		Out[2] = float(100.0 * (FVector2D::DotProduct(D->At + FVector2D(O.X, O.Y), D->In) + Cut));
	};
	// Data: the instance's own record (Count floats: the weathering, for a body also the lamps and the bend).
	const auto Put = [&](int32 BatchAt, uint64 Key, const FTransform& Xf, const FTransform* Prev, const float* Data, int32 Count, const FDoor* D)
	{
		FDoorBatch& DB = DoorBatches[BatchAt];
		DB.Xf.Add(Xf);
		const FTransform* Last = DB.LastXf.Find(Key);
		DB.Prev.Add(Prev ? *Prev : (Last ? *Last : Xf));
		DB.Keys.Add(Key);
		const int32 At = DB.Custom.AddZeroed(DoorFloats);
		if (Data) { FMemory::Memcpy(&DB.Custom[At], Data, FMath::Min(Count, int32(CarFloats)) * sizeof(float)); }
		CutPlane(D, &DB.Custom[At + ClipFirst]);
	};
	// The ends of a body, bent or not, in rail space.
	const auto Ends = [&](const FWbRailFrame& Body, const FBend& B, double Length, FVector& Front, FVector& Rear)
	{
		Front = BentAt(Body, B, 0.5 * Length).O;
		Rear = BentAt(Body, B, -0.5 * Length).O;
	};

	// Trains on the map: a vehicle that reaches past a door's cut leaves its own slots for the door layer.
	const double Dt = FMath::Clamp(DeltaSeconds, 0.0, 0.5);
	TMap<uint32, FGhost> Near;
	TSet<uint32> OnMap;
	for (int32 t = 0; t < Layouts.Num() && Doors.Num() > 0; ++t)
	{
		FWbTrainState& State = Trains[t];
		const FLayout& Layout = Layouts[t];
		const wb::present::TrainView& View = Snapshot.trains[size_t(t)];
		if (wb::TrainState(View.state) == wb::TrainState::InDepot || View.path.empty()) { continue; }
		OnMap.Add(View.id);
		const uint32 DepotId = View.depot != wb::kNoId ? View.depot : View.depot_target;   // in or leaving, else bound for
		bool bNear = false;
		int32 Slot = 0;
		for (int32 v = 0; v < int32(View.vehicles.size()) && Slot < Layout.Slots.Num(); ++v)
		{
			const wb::u16 Type = View.vehicles[size_t(v)];
			if (!Kinds.IsValidIndex(Type)) { continue; }
			const FKind& Kind = Kinds[Type];
			const int32 Count = 1 + Kind.Parts.Num();
			const int32 BodyIndex = State.FirstVehicle + v;
			if (!Bodies.IsValidIndex(BodyIndex) || Bodies[BodyIndex].O.Z < -1.0e4) { Slot += Count; continue; }
			const FVector Centre = Bodies[BodyIndex].O;
			for (const FDoor& D : Doors) { bNear = bNear || (D.Id == DepotId && FVector2D::Distance(FVector2D(Centre.X, Centre.Y), D.At) < 40.0); }
			const double Length = VehicleLength[BodyIndex];
			const FDoor* Door = DoorAt(Centre, Length, DepotId);
			// Drawn as it is (whole, by its own slots), cut at the door (the door layer), or not at all (wholly inside).
			int32 How = VehicleOut[BodyIndex] ? 0 : 2;   // a vehicle the simulation has not let out yet, away from any door: not seen
			if (Door)
			{
				FVector Front, Rear;
				Ends(Bodies[BodyIndex], VehicleBend[BodyIndex], Length, Front, Rear);
				double NearCut = 0.0, FarCut = 0.0;
				PastCut(*Door, Front, Rear, NearCut, FarCut);
				How = FarCut <= 0.0 ? 0 : (NearCut >= 0.0 ? 2 : 1);
				// its steam would rise through the shed's roof: the engine's chimney (near its front) is inside
				if (v == 0) { State.bInShed = FVector2D::DotProduct(FVector2D(Front.X - Door->At.X, Front.Y - Door->At.Y), Door->In) > 2.0; }
			}
			else if (v == 0) { State.bInShed = false; }
			if (How == 0) { Slot += Count; continue; }
			for (int32 k = 0; k < Count; ++k, ++Slot)
			{
				const int32 BatchAt = k == 0 ? BodyBatchFor(Kind, View, v) : Kind.Parts[k - 1].Batch;
				FBatch& B = Batches[BatchAt];
				const int32 Index = Layout.Slots[Slot];
				const FTransform Real = B.Transforms[Index];
				if (How == 1)
				{
					const bool bCar = B.bBent && B.Car.IsValidIndex((Index + 1) * CarFloats - 1);
					const float* Data = bCar ? &B.Car[Index * CarFloats]
						: B.Custom.IsValidIndex((Index + 1) * WbWeather::NumFloats - 1) ? &B.Custom[Index * WbWeather::NumFloats] : nullptr;
					const FTransform* Prev = B.Previous.IsValidIndex(Index) && B.Previous[Index].GetLocation().Z > -1.0e6 ? &B.Previous[Index] : nullptr;
					Put(BatchAt, (uint64(View.id) << 24) | (uint64(v) << 10) | uint64(k), Real, Prev, Data, bCar ? CarFloats : WbWeather::NumFloats, Door);
				}
				B.Hidden.Add({ Index, Real });
				B.Transforms[Index] = Away;
			}
		}
		if (bNear)
		{
			FGhost G;
			if (const FGhost* Was = NearDoor.Find(View.id))
			{
				const double Seen = Dt > 1e-4 ? FMath::Max(0.0, (State.Rolled - Was->Rolled) / Dt) : Was->Speed;
				G.Speed = Was->Speed + (Seen - Was->Speed) * FMath::Min(1.0, Dt * 4.0);
			}
			G.View = View;
			G.Map = Snapshot.map;
			G.Alpha = Alpha;
			G.Rolled = State.Rolled;
			Near.Add(View.id, MoveTemp(G));
		}
	}

	// A train the simulation has just taken in (its head at the back of the shed, the rest of it still outside): it runs
	// on along its last path at the speed it came in with, and every vehicle drives in behind the door, cut off inside.
	for (const wb::present::TrainView& View : Snapshot.trains)
	{
		if (OnMap.Contains(View.id) || Ghosts.Contains(View.id)) { continue; }
		if (const FGhost* Was = NearDoor.Find(View.id))
		{
			FGhost G = *Was;
			// Last frame it was drawn (1 - alpha) of its last tick's move short of the state it holds.
			G.Ahead = -(1.0 - G.Alpha) * G.View.last_move_q / 65536.0 / 1000.0;
			G.Speed = FMath::Clamp(G.Speed, 2.0, 12.0);
			Ghosts.Add(View.id, MoveTemp(G));
		}
	}
	NearDoor = MoveTemp(Near);
	const wb::Content& Content = Sim->Content();
	for (auto It = Ghosts.CreateIterator(); It; ++It)
	{
		FGhost& G = It.Value();
		G.Age += Dt;
		G.Ahead += G.Speed * Dt;
		wb::present::TrainView V = G.View;
		V.head_off += int32(G.Ahead * 1000.0);
		V.last_move_q = 0;
		V.emerged_mm = -1;
		wb::present::TrainPose Pose;
		Sim->PoseTrain(G.Map->map, V, 1.0, Pose);
		bool bAny = false;
		int32 VehicleIndex = -1;
		const uint32 DepotId = G.View.depot != wb::kNoId ? G.View.depot : G.View.depot_target;
		for (const wb::present::VehiclePose& Vp : Pose.vehicles)
		{
			++VehicleIndex;
			if (!Kinds.IsValidIndex(Vp.type)) { continue; }
			const FKind& Kind = Kinds[Vp.type];
			const double Length = Vp.type < Content.vehicles.size() ? Content.vehicles[Vp.type].length_mm / 1000.0 : 12.0;
			const int32 BodyBatch = BodyBatchFor(Kind, G.View, VehicleIndex);
			const bool bBend = Batches[BodyBatch].bBent;
			FBend Bend;
			if (bBend)
			{
				Bend.Half = 0.5 * Length;
				for (int32 k = 0; k < 9; ++k) { Bend.Theta[k] = Vp.bend[k]; }
			}
			const FWbRailFrame Body = bBend ? FWbRailFrame::Facing(V3(Vp.mid.pos), V3(Vp.mid.forward), V3(Vp.mid.up))
				: FWbRailFrame::Facing(V3(Vp.body.pos), V3(Vp.body.forward), V3(Vp.body.up));
			const FDoor* Door = DoorAt(Body.O, Length, DepotId);
			if (Door)
			{
				FVector Front, Rear;
				Ends(Body, Bend, Length, Front, Rear);
				double NearCut = 0.0, FarCut = 0.0;
				PastCut(*Door, Front, Rear, NearCut, FarCut);
				if (NearCut >= 0.0) { continue; }   // wholly inside
			}
			bAny = true;
			float Data[CarFloats] = {};
			const FWbAssetInfo* Info = FWbAssets::Get().Find(Kind.Asset);
			WbWeather::Fill(Data, 0.5f, 1.0f, Info ? WbWeather::ForVehicle(*Info, G.View.id * 131u + uint32(VehicleIndex) * 7919u + 17u) : FWbWeatherInstance());
			float Plain[CarFloats];
			FMemory::Memcpy(Plain, Data, sizeof(Plain));
			if (bBend)
			{
				Data[BendFirst] = float(Bend.Half);
				for (int32 k = 0; k < 9; ++k) { if (k != 4) { Data[BendFirst + 1 + (k < 4 ? k : k - 1)] = float(Bend.Theta[k]); } }
			}
			int32 k = 0;
			PoseVehicle(Kind, Vp, Body, Pose.rolled_m + G.Ahead, [&](int32 Batch, const FTransform& Xf)
			{
				// the body bends; its parts are posed on it rigid
				Put(Batch, (uint64(G.View.id) << 24) | (uint64(VehicleIndex) << 10) | uint64(k), Xf, nullptr, k == 0 ? Data : Plain, CarFloats, Door);
				++k;
			}, BodyBatch, bBend ? &Bend : nullptr);
		}
		if (!bAny || G.Age > 90.0 || OnMap.Contains(It.Key())) { It.RemoveCurrent(); }
	}

	// The door layer: one component per mesh, made when first needed, with the dithered master in every slot.
	for (int32 b = 0; b < DoorBatches.Num(); ++b)
	{
		FDoorBatch& D = DoorBatches[b];
		UInstancedStaticMeshComponent* C = D.Component.Get();
		if (!C && D.Xf.Num() == 0) { continue; }
		if (!C)
		{
			C = WbRail::MakeInstances(Owner, Batches[b].Mesh, DoorFloats, true);
			if (!C) { continue; }
			C->SetHasPerInstancePrevTransforms(true);
			if (UStaticMesh* Mesh = C->GetStaticMesh())
			{
				for (int32 m = 0; m < Mesh->GetStaticMaterials().Num(); ++m)
				{
					// the batch's own look (its slot's parameters, through every parent: a colour variant's tint and its textures),
					// in the door master of its kind (glass stays glass, a lamp a lamp)
					UInstancedStaticMeshComponent* Own = Batches[b].Component.Get();
					UMaterialInterface* Look = Own ? Own->GetMaterial(m) : C->GetMaterial(m);
					UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(DoorMaster(Look), Owner);
					CopyAllParameters(Mid, Look);
					C->SetMaterial(m, Mid);
				}
			}
			D.Component = C;
		}
		const int32 N = D.Xf.Num();
		const int32 Have = C->GetInstanceCount();
		if (Have == 0 && N == 0) { continue; }
		if (Have > N)
		{
			TArray<int32> Drop;
			for (int32 i = Have - 1; i >= N; --i) { Drop.Add(i); }
			C->RemoveInstances(Drop, true);
		}
		else if (Have < N)
		{
			C->AddInstances(TArray<FTransform>(D.Xf.GetData() + Have, N - Have), false, true);
		}
		if (N > 0)
		{
			C->BatchUpdateInstancesTransforms(0, D.Xf, D.Prev, true, false, false);
			for (int32 i = 0; i < N; ++i) { C->SetCustomData(i, MakeArrayView(&D.Custom[i * DoorFloats], DoorFloats), false); }
		}
		C->MarkRenderStateDirty();
		D.LastXf.Reset();
		for (int32 i = 0; i < N; ++i) { D.LastXf.Add(D.Keys[i], D.Xf[i]); }
	}
}
