// Ambient life: the people of the village and the lanes.
#include "WbLife.h"
#include "WbLifeShared.h"
#include "WbCommon.h"

using namespace WbLife;

namespace
{
	// A villager's round (FAgent::Stage).
	enum : uint8 { AtHome = 0, ToDoor = 1, StepIn = 2, Indoors = 3, StepOut = 4, ToVisit = 5, GoHome = 6, Visiting = 7, ToStroll = 8, Beside = 9, Pausing = 10, Stranded = 11 };
}

// Whoever stands: now and then says something to whoever stands near.
void AWbLife::StepIdler(FAgent& A, int32 Index, double Dt)
{
	if (A.Role != ERole::Seated)
	{
		A.TalkLeft -= Dt;
		if (A.TalkLeft <= 0.0)
		{
			A.TalkLeft = Range(A.Rng, 4.0, 13.0);
			bool bCompany = false;
			for (const FAgent& B : Agents)
			{
				if (&B != &A && !B.Now.bHidden && B.Speed < 0.1 && FVector2D::DistSquared(A.Now.Pos, B.Now.Pos) < 2.6 * 2.6 && B.Role != ERole::Herd && B.Role != ERole::Duck) { bCompany = true; break; }
			}
			A.StandClip = (bCompany && Rand01(A.Rng) < 0.5f) ? EWbClip::Talk : EWbClip::Idle;
		}
	}
	Stand(A, Dt);
}

void AWbLife::StepWorker(FAgent& A, double Dt)
{
	const FWbLifeKind& K = Render.Kind(A.Kind);
	if (const FWbLifeClip* Work = K.Has(EWbClip::Work) ? K.Get(EWbClip::Work) : nullptr; Work && Work->StrideM > 0.0f)
	{
		// Work that moves him on (the mower): up a swath, round, and back beside it.
		A.MoveClip = EWbClip::Work;
		const FVector2D Target = A.Home + Heading(A.HomeYaw) * (A.Stage == 0 ? 8.0 : -8.0) + RightOf(A.HomeYaw) * (A.Stage == 0 ? 0.0 : 1.6);
		const FVector2D Delta = Target - A.Now.Pos;
		if (Delta.Size() < 0.7) { A.Stage ^= 1; return; }
		A.Now.Yaw = WrapPi(A.Now.Yaw + FMath::Clamp(WrapPi(YawOf(Delta) - A.Now.Yaw), -0.7 * Dt, 0.7 * Dt));
		A.Speed = Work->StrideM / Work->Seconds(K.Fps);
		const double Move = A.Speed * Dt;
		const FVector2D Next = A.Now.Pos + Heading(A.Now.Yaw) * Move;
		if (World.Free(Next.X, Next.Y)) { A.Now.Pos = Next; A.Now.Z = World.SurfaceZ(Next.X, Next.Y); } else { A.Stage ^= 1; }
		Stride(A, Move, Dt);
		return;
	}
	if (!Stand(A, Dt)) { return; }
	// A spell of work, a breather, and again.
	if (A.StandClip == EWbClip::Work) { StopAt(A, Range(A.Rng, 3.0, 9.0), EWbClip::Idle, true, A.HomeYaw); }
	else { StopAt(A, Range(A.Rng, 9.0, 28.0), EWbClip::Work, true, A.HomeYaw); }
}

int32 AWbLife::PickDoor(FAgent& A, bool bHomeOnly)
{
	// Somewhere it makes sense to go: the shops and the inn above all, a house, the church, the station forecourt.
	static const float Draw[8] = { 1.0f, 3.2f, 2.6f, 0.7f, 0.5f, 1.0f, 1.2f, 0.5f };
	float Total = 0.0f;
	TArray<TPair<int32, float>, TInlineAllocator<64>> Options;
	for (int32 I = 0; I < World.Doors.Num(); ++I)
	{
		const FWbLifeDoor& D = World.Doors[I];
		if (D.bPlatformSide || (bHomeOnly && D.Kind != 0)) { continue; }
		const double Dist = FVector2D::Distance(D.Out, A.Now.Pos);
		if (Dist > 170.0 || Dist < 5.0) { continue; }
		float W = Draw[FMath::Min<int32>(D.Kind, 7)] * float(1.0 / (1.0 + Dist / 60.0));
		if (A.bChild) { W *= D.Kind == 4 ? 4.0f : (D.Kind == 0 ? 1.0f : 0.3f); }
		Options.Emplace(I, W);
		Total += W;
	}
	if (Options.Num() == 0) { return -1; }
	float Pick = Rand01(A.Rng) * Total;
	for (const TPair<int32, float>& O : Options) { Pick -= O.Value; if (Pick <= 0.0f) { return O.Key; } }
	return Options.Last().Key;
}

void AWbLife::EndVisit(FAgent& A)
{
	if (Agents.IsValidIndex(A.Target) && Agents[A.Target].Visitor >= 0)
	{
		FAgent& Host = Agents[A.Target];
		Host.Visitor = -1;
		Host.bFace = true;
		Host.FaceYaw = Host.HomeYaw;
		Host.StandClip = EWbClip::Idle;
	}
	A.Target = -1;
}

// Stands where the map put it, talks to its neighbours, and now and then goes somewhere and comes back:
// in at a door of the village and out again, over to somebody else for a word, a turn down the street.
void AWbLife::StepVillager(FAgent& A, int32 Index, double Dt)
{
	// Children run as often as they walk.
	const auto Pace = [&](bool bMayRun)
	{
		const FWbLifeKind& K = Render.Kind(A.Kind);
		A.MoveClip = (bMayRun && A.bChild && K.Has(EWbClip::Run) && Rand01(A.Rng) < 0.6f) ? EWbClip::Run : EWbClip::Walk;
		A.Cruise = FMath::Max(double(K.NaturalSpeed(A.MoveClip)), 0.3) * Range(A.Rng, 0.92, 1.08);
	};
	const auto Home = [&]()
	{
		Pace(true);
		A.Stage = GoTo(A, A.Home) ? uint8(GoHome) : uint8(Stranded);
		A.Patience = 240.0;
		if (A.Stage == Stranded) { StopAt(A, Range(A.Rng, 5.0, 12.0), EWbClip::Idle); }
	};
	switch (A.Stage)
	{
	case AtHome:
	{
		if (A.Visitor >= 0)
		{
			// Somebody is here, or on the way: stay, and turn to them once they stand.
			const FAgent& V = Agents[A.Visitor];
			if (V.Stage == Visiting)
			{
				A.bFace = true;
				A.FaceYaw = YawOf(V.Now.Pos - A.Now.Pos);
				A.TalkLeft -= Dt;
				if (A.TalkLeft <= 0.0) { A.TalkLeft = Range(A.Rng, 3.0, 8.0); A.StandClip = A.StandClip == EWbClip::Talk ? EWbClip::Idle : EWbClip::Talk; }
			}
			Stand(A, Dt);
			A.Timer = FMath::Max(A.Timer, 2.0);
			return;
		}
		A.TalkLeft -= Dt;
		if (A.TalkLeft <= 0.0)
		{
			A.TalkLeft = Range(A.Rng, 4.0, 12.0);
			bool bCompany = false;
			for (const int32 J : Villagers)
			{
				if (J != Index && Agents[J].Stage == AtHome && FVector2D::DistSquared(A.Now.Pos, Agents[J].Now.Pos) < 2.6 * 2.6) { bCompany = true; break; }
			}
			A.StandClip = (bCompany && Rand01(A.Rng) < 0.55f) ? EWbClip::Talk : EWbClip::Idle;
		}
		if (!Stand(A, Dt)) { return; }
		const float R = Rand01(A.Rng);
		const float DoorShare = A.bChild ? 0.15f : 0.45f, VisitShare = A.bChild ? 0.50f : 0.35f;
		A.Patience = 240.0;
		if (R < DoorShare)
		{
			const int32 Door = PickDoor(A, false);
			if (Door >= 0 && GoTo(A, World.Doors[Door].Out)) { Pace(false); A.Target = Door; A.Stage = ToDoor; return; }
		}
		else if (R < DoorShare + VisitShare && Villagers.Num() > 1)
		{
			for (int32 Try = 0; Try < 6; ++Try)
			{
				const int32 J = Villagers[FMath::Min(int32(Rand01(A.Rng) * Villagers.Num()), Villagers.Num() - 1)];
				FAgent& B = Agents[J];
				const double D = FVector2D::Distance(A.Home, B.Home);
				if (J == Index || B.Stage != AtHome || B.Visitor >= 0 || D < 4.0 || D > (A.bChild ? 40.0 : 110.0)) { continue; }
				const FVector2D Spot = B.Now.Pos + Heading(B.Now.Yaw) * 1.15;
				if (!World.Free(Spot.X, Spot.Y) || !World.Clear(B.Now.Pos, Spot)) { continue; }
				if (!GoTo(A, Spot)) { continue; }
				Pace(true);
				A.Target = J;
				B.Visitor = Index;
				A.Stage = ToVisit;
				return;
			}
		}
		else
		{
			for (int32 Try = 0; Try < 6; ++Try)
			{
				const double Ang = Range(A.Rng, 0.0, UE_DOUBLE_TWO_PI), Far = Range(A.Rng, 6.0, A.bChild ? 16.0 : 28.0);
				const FVector2D Spot = A.Home + Heading(Ang) * Far;
				if (!World.Free(Spot.X, Spot.Y) || (World.Flags(Spot.X, Spot.Y) & (FWbLifeWorld::Road | FWbLifeWorld::Deck)) == 0) { continue; }
				if (GoTo(A, Spot)) { Pace(true); A.Stage = ToStroll; return; }
			}
		}
		StopAt(A, Range(A.Rng, 4.0, 14.0), EWbClip::Idle, true, A.HomeYaw);      // nowhere to go just now
		return;
	}
	case ToDoor:
		if (Walk(A, Dt)) { GoStraight(A, World.Doors[A.Target].In); A.Stage = StepIn; }
		break;
	case StepIn:
		if (Walk(A, Dt))
		{
			A.Now.bHidden = true;
			A.Speed = 0.0;
			A.Timer = Range(A.Rng, 12.0, A.bChild ? 25.0 : 55.0);
			A.Stage = Indoors;
		}
		break;
	case Indoors:
		A.Timer -= Dt;
		if (A.Timer <= 0.0)
		{
			const FWbLifeDoor& D = World.Doors[A.Target];
			A.Now.bHidden = false;
			A.Now.Pos = D.In;
			A.Now.Yaw = D.YawOut;
			A.Now.Z = World.SurfaceZ(D.In.X, D.In.Y);
			A.bJumped = true;
			GoStraight(A, D.Out);
			A.Stage = StepOut;
		}
		return;
	case StepOut:
		if (Walk(A, Dt)) { Home(); }
		break;
	case ToVisit:
		if (Walk(A, Dt))
		{
			const FAgent& Host = Agents[A.Target];
			StopAt(A, Range(A.Rng, 10.0, 26.0), EWbClip::Talk, true, YawOf(Host.Now.Pos - A.Now.Pos));
			A.Stage = Visiting;
		}
		break;
	case Visiting:
		A.TalkLeft -= Dt;
		if (A.TalkLeft <= 0.0) { A.TalkLeft = Range(A.Rng, 3.0, 8.0); A.StandClip = A.StandClip == EWbClip::Talk ? EWbClip::Idle : EWbClip::Talk; }
		if (Stand(A, Dt)) { EndVisit(A); Home(); }
		return;
	case ToStroll:
		if (Walk(A, Dt)) { StopAt(A, Range(A.Rng, 3.0, 10.0), EWbClip::Idle); A.Stage = Pausing; }
		break;
	case Pausing:
		if (Stand(A, Dt)) { Home(); }
		return;
	case GoHome:
		if (Walk(A, Dt)) { StopAt(A, Range(A.Rng, A.bChild ? 3.0 : 12.0, A.bChild ? 14.0 : 55.0), EWbClip::Idle, true, A.HomeYaw); A.Stage = AtHome; }
		break;
	case Stranded:
		if (Stand(A, Dt)) { Home(); }
		return;
	default:
		A.Stage = AtHome;
		return;
	}
	// On the way somewhere: nobody walks for ever.
	A.Patience -= Dt;
	if (A.Patience <= 0.0 && A.LinkAt < 0 && !A.Now.bHidden)
	{
		if (A.Stage == ToVisit) { EndVisit(A); }
		if (A.Stage == GoHome) { StopAt(A, Range(A.Rng, 10.0, 30.0), EWbClip::Idle); A.Stage = Stranded; }
		else { Home(); }
	}
}

// Two on a walk: one leads from place to place along the lanes, the other keeps beside.
void AWbLife::StepWalker(FAgent& A, int32 Index, double Dt)
{
	const FWbLifeKind& K = Render.Kind(A.Kind);
	if (A.Stage == Beside && Agents.IsValidIndex(A.Partner))
	{
		const FAgent& L = Agents[A.Partner];
		const FVector2D Fwd = Heading(L.Now.Yaw);
		// (A carter walks at his horse's head, a little further off.)
		FVector2D Slot = L.Now.Pos + RightOf(L.Now.Yaw) * (L.Role == ERole::Draught ? 1.35 : 0.78) - Fwd * 0.12;
		if (!World.Free(Slot.X, Slot.Y) || L.LinkAt >= 0) { Slot = L.Now.Pos - Fwd * 0.95; }       // no room abreast: fall in behind
		const FVector2D Delta = Slot - A.Now.Pos;
		const double Dist = Delta.Size();
		if (L.Speed < 0.08 && Dist < 0.45)
		{
			// They have stopped: turn to each other.
			A.Do = EDo::Stand;
			A.bFace = true;
			A.FaceYaw = YawOf(L.Now.Pos - A.Now.Pos);
			A.StandClip = L.StandClip == EWbClip::Talk ? EWbClip::Idle : EWbClip::Talk;
			A.Timer = 1.0;
			Stand(A, Dt);
			return;
		}
		const double Want = Dist > 0.35 ? YawOf(Delta) : L.Now.Yaw;
		const double Err = WrapPi(Want - A.Now.Yaw);
		A.Now.Yaw = WrapPi(A.Now.Yaw + FMath::Clamp(Err, -3.6 * Dt, 3.6 * Dt));
		const double Ahead = FVector2D::DotProduct(Delta, Heading(A.Now.Yaw));
		const double Wish = FMath::Clamp(L.Speed + (Ahead - 0.05) * 1.8, 0.0, A.Cruise * 1.35) * (FMath::Abs(Err) > 1.2 ? 0.3 : 1.0);
		A.Speed += FMath::Clamp(Wish - A.Speed, -3.0 * Dt, 2.2 * Dt);
		const double Move = A.Speed * Dt;
		if (Move > 1e-5)
		{
			const FVector2D Next = A.Now.Pos + Heading(A.Now.Yaw) * Move;
			if (World.Free(Next.X, Next.Y) || !World.Free(A.Now.Pos.X, A.Now.Pos.Y)) { A.Now.Pos = Next; }
			else { A.Speed = 0.0; }
			A.Now.Z = World.SurfaceZ(A.Now.Pos.X, A.Now.Pos.Y);
			Stride(A, Move, Dt);
		}
		else
		{
			PlayClip(A, EWbClip::Idle);
			A.Now.Anim.Advance(Dt * K.Fps, Dt * K.Fps, Dt);
		}
		return;
	}
	if (A.Do == EDo::Walk)
	{
		A.Patience -= Dt;
		if (Walk(A, Dt) || A.Patience <= 0.0)
		{
			StopAt(A, Range(A.Rng, 4.0, 16.0), Rand01(A.Rng) < 0.6f ? EWbClip::Talk : EWbClip::Idle);
		}
		return;
	}
	if (!Stand(A, Dt)) { return; }
	// Where next: a door some way off (never to go in: a walk has no errand), or back where they began.
	for (int32 Try = 0; Try < 5; ++Try)
	{
		FVector2D To = A.Home;
		if (World.Doors.Num() > 0 && Rand01(A.Rng) < 0.85f)
		{
			const FWbLifeDoor& D = World.Doors[FMath::Min(int32(Rand01(A.Rng) * World.Doors.Num()), World.Doors.Num() - 1)];
			if (D.bPlatformSide) { continue; }
			To = D.Out + Heading(D.YawOut) * 1.5;
		}
		const double Far = FVector2D::Distance(To, A.Now.Pos);
		if (Far < 40.0 || Far > 280.0) { continue; }
		if (GoTo(A, To)) { A.Patience = 400.0; return; }
	}
	StopAt(A, Range(A.Rng, 3.0, 8.0), EWbClip::Idle);
}
