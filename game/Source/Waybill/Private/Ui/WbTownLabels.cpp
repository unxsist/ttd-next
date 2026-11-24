// world-game (the notes of step night-world section 6): a calm label over each town, anchored to the world, larger than a
// station's sign and the same in every language (names). It stays out of the way: it fades while a tool points into
// its town or at the label, while a drag is going, and is not drawn under a pane. Station signs are drawn over it.
#include "Ui/WbHud.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbTools.h"
#include "WbTune.h"
#include "WbWorld.h"

void FWbHud::TownLabels()
{
	AWbCameraRig* Rig = Game->GetRig();
	AWbWorld* World = Game->GetScenery();
	if (!Rig || !World) { return; }
	const FWbTools& T = Game->Tools();
	const bool bTool = T.GetTool() != EWbTool::None;
	const float Lift = FWbTune::Get().F(TEXT("town.label_lift_m"), 26.0f) * 100.0f;
	for (const FWbTownLabel& L : World->TownLabels())
	{
		FVector2f P;
		if (!Rig->Project(L.World + FVector(0, 0, Lift), P)) { continue; }
		P /= Scale;
		// hamlet, village, small town: 14, 16.5, 20 px; capitals, a little letter spacing
		const float Size = L.Size >= 2 ? 20.0f : L.Size == 1 ? 16.5f : 14.0f;
		const FWbFont Ft = GWbTicket ? FWbFont::Tight(Size, 0.06f, 600) : FWbFont::W(L.Size >= 2 ? 700 : 600, Size, 0.08f);     // spacing in ems; ticket: condensed
		const FString Name = L.Name.ToUpper();
		const float Tw = D.TextW(Name, Ft);
		const FWbRect R(P.X - Tw * 0.5f - 10.0f, P.Y - Size * 0.75f - 4.0f, Tw + 20.0f, Size * (GWbTicket ? 1.35f : 1.5f) + 8.0f);
		if (R.R() < 0 || R.X > W || R.B() < BarBottom || R.Y > H) { continue; }
		bool bUnder = false;
		for (const FWbRect& Pn : PrevPanes) { if (R.X < Pn.R() && R.R() > Pn.X && R.Y < Pn.B() && R.B() > Pn.Y) { bUnder = true; break; } }
		if (bUnder) { continue; }
		// out of the tool's way: faint while the pointer is in its town (with a margin) or on the label, or a drag is going
		float Alpha = 1.0f;
		if (bTool)
		{
			const FIntPoint Ht = T.HoverTile;
			const bool bInTown = T.bHover && Ht.X >= L.Lo.X - 2 && Ht.X <= L.Hi.X + 2 && Ht.Y >= L.Lo.Y - 2 && Ht.Y <= L.Hi.Y + 2;
			if (bInTown || T.IsDragging()) { Alpha = 0.22f; }
		}
		if (R.Inset(-24.0f).Contains(MouseRef)) { Alpha = FMath::Min(Alpha, 0.22f); }
		if (GWbTicket)
		{
			// ticket: the town's name printed in cream on a small plate of dark green-black card with a cream rule (the
			// painting's LINDACH): reads over grass, roofs and water alike
			const FWbCol Cream = FWbCol::Hex(0xF3EAD6);
			D.Shadow(R, FWbShadowLayer{ 0.0f, 1.5f, 5.0f, FWbCol(0.06f, 0.05f, 0.03f, 0.35f * Alpha) }, 2.0f);
			D.Tag(R, FWbCol::Hex(0x22302A, 0.94f), FWbCol::Hex(0x111A15, 0.7f), Alpha, &Cream);
			D.TextBox(R.X, R.Y, R.H, Name, Ft, Cream.WithA(0.97f * Alpha), R.W, 0.5f);
			continue;
		}
		// a soft dark cloud behind light lettering: reads over grass, roofs and water alike
		D.Shadow(R, FWbShadowLayer{ 0.0f, 0.0f, 16.0f, FWbCol(0.02f, 0.03f, 0.02f, 0.30f * Alpha) }, R.H * 0.5f);
		D.TextBox(R.X + 1.0f, R.Y + 1.5f, R.H, Name, Ft, FWbCol(0.0f, 0.0f, 0.0f, 0.45f * Alpha), R.W, 0.5f);
		D.TextBox(R.X, R.Y, R.H, Name, Ft, FWbCol::Hex(0xFBF7EE, 0.96f * Alpha), R.W, 0.5f);
	}
}
