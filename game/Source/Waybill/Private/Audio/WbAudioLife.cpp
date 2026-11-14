// sound: what the life tells the ear (AWbLife::GetSoundSources, declared in WbLife.h). Kept here, with
// the sound, so the life's own files stay as they are; it only reads.
#include "WbLife.h"
#include "WbAudioEvents.h"
#include "WbTerrain.h"

void AWbLife::GetSoundSources(const FVector2D& Around, double Radius, TArray<FWbLifeSound>& Out) const
{
	Out.Reset();
	if (bOff || !bBegun || bReview) { return; }
	const double R2 = Radius * Radius;
	for (int32 i = 0; i < Agents.Num(); ++i)
	{
		const FAgent& A = Agents[i];
		if (A.Now.bHidden || FVector2D::DistSquared(A.Now.Pos, Around) > R2) { continue; }
		FWbLifeSound S;
		S.Pos = FVector(A.Now.Pos.X, A.Now.Pos.Y, A.Now.Z);
		S.Speed = float(A.Speed);
		S.Key = uint32(i);
		const FString Asset = (A.Kind >= 0 && A.Kind < Render.NumKinds()) ? Render.Kind(A.Kind).Asset.ToString() : FString();
		switch (A.Role)
		{
		case ERole::Herd:
		{
			const uint8 Species = Herds.IsValidIndex(A.Group) ? Herds[A.Group].Species : 0;
			S.What = Species == 1 ? EWbLifeSound::Sheep : (Species == 2 ? EWbLifeSound::Horse : EWbLifeSound::Cattle);
			break;
		}
		case ERole::Tethered:
			if (!A.Placed.ToString().Contains(TEXT("dog")) && !Asset.Contains(TEXT("dog"))) { continue; }
			S.What = EWbLifeSound::Dog;
			break;
		case ERole::Duck: S.What = EWbLifeSound::Duck; break;
		case ERole::Hen: S.What = EWbLifeSound::Hen; break;
		case ERole::Draught: S.What = EWbLifeSound::Horse; break;
		case ERole::Bird: case ERole::Thing: continue;
		default:
			if (A.Do == EDo::Inside) { continue; }
			if (A.Do == EDo::Walk && A.Speed > 0.2) { S.What = EWbLifeSound::Walk; }
			else if (A.StandClip == EWbClip::Talk) { S.What = EWbLifeSound::Talk; }
			else if (A.StandClip == EWbClip::Work) { S.What = Asset.Contains(TEXT("smith")) ? EWbLifeSound::Smith : EWbLifeSound::Work; }
			else { S.What = EWbLifeSound::Stand; }
			break;
		}
		Out.Add(S);
	}
	for (int32 f = 0; f < Flocks.Num(); ++f)
	{
		const FFlock& F = Flocks[f];
		if (FVector2D::DistSquared(F.Centre, Around) > R2) { continue; }
		FWbLifeSound S;
		const double Ground = Terrain ? Terrain->HeightAt(F.Centre.X, F.Centre.Y) : 0.0;
		S.Pos = FVector(F.Centre.X, F.Centre.Y, Ground + (F.bPerched ? 8.0 : F.Height));
		S.What = EWbLifeSound::Flock;
		S.Scare = float(FMath::Clamp(F.Scare, 0.0, 1.0));
		S.Key = 0x40000000u + uint32(f);
		Out.Add(S);
	}
	for (int32 c = 0; c < Carts.Num(); ++c)
	{
		const FCart& C = Carts[c];
		if (FVector2D::DistSquared(C.Pos, Around) > R2) { continue; }
		FWbLifeSound S;
		S.Pos = FVector(C.Pos.X, C.Pos.Y, C.Z);
		S.What = EWbLifeSound::Cart;
		S.Rolled = C.Rolled;
		S.Key = 0x20000000u + uint32(c);
		Out.Add(S);
	}
}
