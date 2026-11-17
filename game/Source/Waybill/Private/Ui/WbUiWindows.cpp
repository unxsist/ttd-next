// The window manager and the contextual windows. Numbers are the prototype's (css/components.css,
// css/screens.css, js/windows.js); tools/ui/ue_rects.sh prints the boxes they were checked against.
#include "Ui/WbUi.h"
#include "Ui/WbUiLang.h"
#include "WbAudioEvents.h"   // sound
#include "WbCommon.h"

#include "Dom/JsonObject.h"
#include "Engine/Texture.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	/** Text whose 20 px line box (the body line height) is centred in a row. */
	float RowText(FWbDraw& D, float X, float RowY, float RowH, const FString& S, const FWbFont& F, const FWbCol& C, float LineH = 20.0f)
	{
		return D.Text(X, FWbDraw::Baseline(RowY + (RowH - LineH) * 0.5f, LineH, F.Size), S, F, C);
	}
	float RowTextRight(FWbDraw& D, float Right, float RowY, float RowH, const FString& S, const FWbFont& F, const FWbCol& C, float LineH = 20.0f)
	{
		return D.Text(Right, FWbDraw::Baseline(RowY + (RowH - LineH) * 0.5f, LineH, F.Size), S, F, C, 1.0f);
	}
	TArray<FString> Wrap(FWbDraw& D, const FString& Text, const FWbFont& F, float MaxW, float FirstIndent = 0.0f)
	{
		TArray<FString> Words, Out;
		WbT(Text).ParseIntoArray(Words, TEXT(" "), true);      // night 5: translated whole, then wrapped
		FString Line;
		float Limit = MaxW - FirstIndent;
		for (const FString& Word : Words)
		{
			const FString Try = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
			if (!Line.IsEmpty() && D.TextW(Try, F) > Limit)
			{
				Out.Add(Line);
				Line = Word;
				Limit = MaxW;
			}
			else
			{
				Line = Try;
			}
		}
		if (!Line.IsEmpty()) { Out.Add(Line); }
		return Out;
	}
}

// ------------------------------------------------------------------------------------------------ window manager

void FWbUi::RegisterWindows()
{
	{
		FWbWindowKind K;
		K.Width = 380.0f;
		// Direction J2: what the player clicked opens as the selection card, bottom left, its live view across the top.
		K.bLiveTop = true;
		K.DefaultAt = [](FWbUi& U, float Wd, float Ht) { return FVector2f(16.0f, U.H - Ht - 16.0f); };
		K.Build = [](FWbUi& U, FWbWindow& Win, float X, float Y, float Wd) { return U.BuildVehicle(Win, X, Y, Wd); };
		K.Head = [](FWbUi& U, FWbWindow& Win, FString& Title, FString& Icon, FString& LineId, bool& bCode, FString& Sub, bool& bWhy)
		{
			if (const FWbVmVehicle* V = U.Model.Vehicle(Win.Key)) { Title = V->Name; Icon = V->Kind; LineId = V->LineId; bWhy = true; }
		};
		Kinds.Add(TEXT("vehicle"), K);
	}
	{
		FWbWindowKind K;
		K.Width = 264.0f;
		K.bMulti = true;
		// Above the mini-map, on the right.
		K.DefaultAt = [](FWbUi& U, float Wd, float Ht) { return FVector2f(U.W - Wd - 16.0f, U.MiniRect.Y - Ht - 12.0f); };
		K.Build = [](FWbUi& U, FWbWindow& Win, float X, float Y, float Wd) { return U.BuildLiveOnly(Win, X, Y, Wd); };
		K.Head = [](FWbUi& U, FWbWindow& Win, FString& Title, FString& Icon, FString& LineId, bool& bCode, FString& Sub, bool& bWhy)
		{
			if (const FWbVmVehicle* V = U.Model.Vehicle(Win.Key)) { Title = V->Name; Icon = V->Kind; LineId = V->LineId; bCode = true; bWhy = true; }
		};
		Kinds.Add(TEXT("liveview"), K);
	}
	{
		FWbWindowKind K;
		K.Width = 560.0f;
		K.DefaultAt = [](FWbUi& U, float Wd, float Ht) { return FVector2f(16.0f, U.TopH + 8.0f); };
		K.Build = [](FWbUi& U, FWbWindow& Win, float X, float Y, float Wd) { return U.bDemo ? U.BuildLines(Win, X, Y, Wd) : U.BuildLinesReal(Win, X, Y, Wd); };
		K.Head = [](FWbUi& U, FWbWindow& Win, FString& Title, FString& Icon, FString& LineId, bool& bCode, FString& Sub, bool& bWhy)
		{
			Title = TEXT("Lines"); Icon = TEXT("lines"); Sub = U.Model.Company.Name;
		};
		Kinds.Add(TEXT("lines"), K);
	}
	{
		FWbWindowKind K;
		K.Width = 420.0f;
		K.DefaultAt = [](FWbUi& U, float Wd, float Ht) { return FVector2f(16.0f + 560.0f + 8.0f, U.TopH + 8.0f); };
		K.Build = [](FWbUi& U, FWbWindow& Win, float X, float Y, float Wd)
		{
			const FWbVmLine* L = U.Model.Line(Win.Key);
			return L && L->bReal ? U.BuildLineReal(Win, *L, X, Y, Wd) : U.BuildLine(Win, X, Y, Wd);
		};
		K.Head = [](FWbUi& U, FWbWindow& Win, FString& Title, FString& Icon, FString& LineId, bool& bCode, FString& Sub, bool& bWhy)
		{
			if (const FWbVmLine* L = U.Model.Line(Win.Key)) { Title = L->Name; Icon = TEXT("lines"); LineId = L->Id; bCode = true; }
		};
		Kinds.Add(TEXT("line"), K);
	}
	{
		FWbWindowKind K;
		K.Width = 380.0f;
		// The prototype opens it beside its label in the middle of the picture; the game keeps the middle free.
		K.DefaultAt = [](FWbUi& U, float Wd, float Ht) { return U.bFlatBackground ? FVector2f(FMath::RoundToFloat(U.W * 0.36f), FMath::RoundToFloat(U.H * 0.5f)) : FVector2f(16.0f, U.H - Ht - 16.0f); };
		K.Picture = [](FWbUi& U, FWbWindow& Win) -> UTexture*
		{
			// The station's kind: its card picture (an airport, a quay, a bus or lorry stop, else a railway station).
			const FWbVmStation* S = U.bDemo ? nullptr : U.Model.RealStation(Win.Key);
			int32 Rail = S ? S->Platforms : 1;
			FString Item = TEXT("station");
			if (S && Rail <= 0)
			{
				for (const TPair<uint8, int32>& Pt : S->Parts)
				{
					if (Pt.Key == 6) { Item = TEXT("air.airport"); } else if (Pt.Key == 5 && Item == TEXT("station")) { Item = TEXT("water.quay"); }
					else if ((Pt.Key == 1 || Pt.Key == 3) && Item == TEXT("station")) { Item = TEXT("road.stop"); } else if ((Pt.Key == 2 || Pt.Key == 4) && Item == TEXT("station")) { Item = TEXT("road.bay"); }
				}
			}
			return U.CardPicture(Item);
		};
		K.Build = [](FWbUi& U, FWbWindow& Win, float X, float Y, float Wd) { return U.BuildStation(Win, X, Y, Wd); };
		K.Head = [](FWbUi& U, FWbWindow& Win, FString& Title, FString& Icon, FString& LineId, bool& bCode, FString& Sub, bool& bWhy)
		{
			Icon = TEXT("station"); bWhy = true;
			if (const FWbVmStation* S = U.bDemo ? nullptr : U.Model.RealStation(Win.Key))
			{
				// The simulation's station: its name and how many tracks it has. It keeps no building year.
				Title = S->Name; Sub = FString::Printf(TEXT("station · %d %s"), S->Platforms, S->Platforms == 1 ? TEXT("track") : TEXT("tracks"));
				return;
			}
			Title = U.Model.Station.Name; Sub = FString::Printf(TEXT("station · %d platforms · built %d"), U.Model.Station.Platforms, U.Model.Station.Built);
		};
		Kinds.Add(TEXT("station"), K);
	}
	{
		// The town, as far as the simulation knows one (the prototype's town window needs an economy: population, wants, the council).
		FWbWindowKind K;
		K.Width = 320.0f;
		K.DefaultAt = [](FWbUi& U, float Wd, float Ht) { return FVector2f(16.0f, U.H - Ht - 16.0f); };
		K.Build = [](FWbUi& U, FWbWindow& Win, float X, float Y, float Wd) { return U.BuildTown(Win, X, Y, Wd); };
		K.Head = [](FWbUi& U, FWbWindow& Win, FString& Title, FString& Icon, FString& LineId, bool& bCode, FString& Sub, bool& bWhy)
		{
			Icon = TEXT("town");
			if (const FWbVmTown* T = U.Model.Town(Win.Key)) { Title = T->Name; Sub = T->bReal ? FString(TEXT("town")) : FString::Printf(TEXT("village · %d buildings"), T->Buildings); }
		};
		Kinds.Add(TEXT("town"), K);
	}
	{
		// The depot: what the roster offers, the train being put together, Buy (slice 1; the catalogue of the prototype is its design).
		FWbWindowKind K;
		K.Width = 640.0f;      // fleet's review: the duty chips on one line, the rows as columns
		K.DefaultAt = [](FWbUi& U, float Wd, float Ht) { return FVector2f(16.0f, U.TopH + 8.0f); };
		K.Build = [](FWbUi& U, FWbWindow& Win, float X, float Y, float Wd) { return U.BuildDepot(Win, X, Y, Wd); };
		K.Head = [](FWbUi& U, FWbWindow& Win, FString& Title, FString& Icon, FString& LineId, bool& bCode, FString& Sub, bool& bWhy)
		{
			Icon = TEXT("depot"); Sub = TEXT("buy a train");
			if (const FWbVmDepot* Depot = U.Model.Depot(Win.Key))
			{
				Title = Depot->Name;
				static const TCHAR* const Subs[4] = { TEXT("buy a train"), TEXT("buy a bus or a lorry"), TEXT("buy a ship"), TEXT("buy an aircraft") };
				static const TCHAR* const DepotIcons[4] = { TEXT("depot"), TEXT("road_depot"), TEXT("ship_depot"), TEXT("hangar") };
				Sub = Subs[FMath::Min<int32>(Depot->Mode, 3)]; Icon = DepotIcons[FMath::Min<int32>(Depot->Mode, 3)];
			}
		};
		Kinds.Add(TEXT("depot"), K);
	}
	{
		// An industry (slice 2): what it makes and takes, last month.
		FWbWindowKind K;
		K.Width = 380.0f;
		K.DefaultAt = [](FWbUi& U, float Wd, float Ht) { return FVector2f(16.0f, U.H - Ht - 16.0f); };
		K.Build = [](FWbUi& U, FWbWindow& Win, float X, float Y, float Wd) { return U.BuildIndustry(Win, X, Y, Wd); };
		K.Head = [](FWbUi& U, FWbWindow& Win, FString& Title, FString& Icon, FString& LineId, bool& bCode, FString& Sub, bool& bWhy)
		{
			Icon = TEXT("industry");
			if (const FWbVmIndustry* In = U.Model.Industry(Win.Key)) { Title = In->Name; Sub = In->TypeName.ToLower(); }
		};
		Kinds.Add(TEXT("industry"), K);
	}
	{
		// The books: this month and last, as the simulation keeps them.
		FWbWindowKind K;
		K.Width = 400.0f;
		K.DefaultAt = [](FWbUi& U, float Wd, float Ht) { return FVector2f(16.0f, U.TopH + 8.0f); };
		K.Build = [](FWbUi& U, FWbWindow& Win, float X, float Y, float Wd) { return U.BuildBooks(Win, X, Y, Wd); };
		K.Head = [](FWbUi& U, FWbWindow& Win, FString& Title, FString& Icon, FString& LineId, bool& bCode, FString& Sub, bool& bWhy)
		{
			Title = TEXT("Finances"); Icon = TEXT("finances"); Sub = U.Model.Company.Name;
		};
		Kinds.Add(TEXT("books"), K);
	}
	{
		FWbWindowKind K;
		K.Width = 760.0f;
		K.DefaultAt = [](FWbUi& U, float Wd, float Ht) { return FVector2f((U.W - Wd) * 0.5f, 120.0f); };
		K.Build = [](FWbUi& U, FWbWindow& Win, float X, float Y, float Wd) { return U.BuildCatalogue(Win, X, Y, Wd); };
		K.Head = [](FWbUi& U, FWbWindow& Win, FString& Title, FString& Icon, FString& LineId, bool& bCode, FString& Sub, bool& bWhy)
		{
			Title = TEXT("Buy a vehicle"); Icon = TEXT("vehicles"); Sub = U.Model.CatalogueTitle + (U.bDemo ? TEXT("") : TEXT(" · sample figures"));
		};
		Kinds.Add(TEXT("catalogue"), K);
	}
	{
		FWbWindowKind K;
		K.Width = 640.0f;
		K.DefaultAt = [](FWbUi& U, float Wd, float Ht) { return FVector2f((U.W - Wd) * 0.5f, 100.0f); };
		K.Build = [](FWbUi& U, FWbWindow& Win, float X, float Y, float Wd) { return U.BuildFinances(Win, X, Y, Wd); };
		K.Head = [](FWbUi& U, FWbWindow& Win, FString& Title, FString& Icon, FString& LineId, bool& bCode, FString& Sub, bool& bWhy)
		{
			Title = TEXT("Finances"); Icon = TEXT("finances"); Sub = U.Model.Company.Name + (U.bDemo ? TEXT("") : TEXT(" · sample figures"));
		};
		Kinds.Add(TEXT("finances"), K);
	}
}

FWbWindow* FWbUi::Open(const FString& Kind, const FString& Key, int32 Tab, bool bPinned, const FVector2f* At)
{
	const FWbWindowKind* Def = Kinds.Find(Kind);
	if (!Def) { return nullptr; }
	// Already open: bring it to the front and pulse its border once.
	for (FWbWindow& Win : Windows)
	{
		if (Win.Kind == Kind && Win.Key == Key && !Win.bClosing)
		{
			FocusWindow(Win);
			Win.NudgeAt = Now;
			if (Tab >= 0) { Win.Tab = Tab; }
			return &Win;
		}
	}
	// An unpinned window of the same kind is reused in place; its content cross-fades.
	if (!Def->bMulti)
	{
		for (FWbWindow& Win : Windows)
		{
			if (Win.Kind == Kind && !Win.bPinned && !Win.bClosing)
			{
				Win.Key = Key;
				Win.Id = MakeId(*(Kind + TEXT(":") + Key), 77);
				Win.SwapAt = Now;
				if (Tab >= 0) { Win.Tab = Tab; }
				FocusWindow(Win);
				return &Win;
			}
		}
	}
	int32 SameKind = 0;
	for (const FWbWindow& Win : Windows) { SameKind += (Win.Kind == Kind && !Win.bClosing) ? 1 : 0; }
	FWbWindow New;
	New.Kind = Kind; New.Key = Key; New.W = Def->Width; New.H = 300.0f;
	New.Id = MakeId(*(Kind + TEXT(":") + Key), 77);
	New.Tab = FMath::Max(Tab, 0);
	New.OpenedAt = Now;
	New.bFollow = bCapture && Kind == TEXT("vehicle");     // review captures show the prototype's state: following
	New.bPinned = bPinned || (SameKind == 0 && SavedPinned.FindRef(Kind));
	// The height is only known after the first build: place it then (X < -9000 marks "not placed").
	New.X = -10000.0f;
	if (At) { New.X = At->X; New.Y = At->Y; }
	else if (SameKind == 0 && SavedPos.Contains(Kind)) { const FVector2f Pos = SavedPos[Kind]; New.X = Pos.X; New.Y = Pos.Y; }
	else { New.Y = float(SameKind) * 24.0f; }
	New.Z = ++NextZ;
	Windows.Add(new FWbWindow(New));
	WbAudio::Ui(EWbSound::Open);   // sound
	return &Windows.Last();
}

void FWbUi::Close(FWbWindow& Win)
{
	if (Win.bClosing) { return; }
	Win.bClosing = true;
	Win.ClosedAt = Now;
	WbAudio::Ui(EWbSound::Close);   // sound
}

void FWbUi::Toggle(const FString& Kind, const FString& Key)
{
	for (FWbWindow& Win : Windows)
	{
		if (Win.Kind == Kind && (Key.IsEmpty() || Win.Key == Key) && !Win.bClosing) { Close(Win); return; }
	}
	Open(Kind, Key);
}

bool FWbUi::CloseTop()
{
	FWbWindow* Top = nullptr;
	for (FWbWindow& Win : Windows)
	{
		if (!Win.bPinned && !Win.bClosing && (!Top || Win.Z > Top->Z)) { Top = &Win; }
	}
	if (Top) { Close(*Top); }
	return Top != nullptr;
}

void FWbUi::CloseAll() { Windows.Reset(); }

void FWbUi::ResetTransient()
{
	Windows.Reset();
	Toasts.Reset();
	Snack.bOn = false;
	Menu.bOn = false;
	Why.bOn = false;
	bTipForced = false;
	bTipVisible = false;
	ToolCount = 0;
	SetTool(FString());
}

void FWbUi::FocusWindow(FWbWindow& Win) { Win.Z = ++NextZ; }

FWbWindow* FWbUi::Focused()
{
	FWbWindow* Top = nullptr;
	for (FWbWindow& Win : Windows) { if (!Win.bClosing && (!Top || Win.Z > Top->Z)) { Top = &Win; } }
	return Top;
}

void FWbUi::PlaceWindow(FWbWindow& Win, float X, float Y)
{
	// A window never leaves the screen entirely and never goes under the top bar.
	Win.X = FMath::RoundToFloat(FMath::Clamp(X, -(Win.W - 96.0f), W - 96.0f));
	Win.Y = FMath::RoundToFloat(FMath::Clamp(Y, 40.0f, H - 32.0f));
}

void FWbUi::DragWindow(FWbWindow& Win, const FWbRect& Title)
{
	if (DragWin == 0 && Active == 0 && Hover(Title) && In.Pressed[0])
	{
		DragWin = Win.Id;
		DragStartMouse = In.Mouse;
		DragStartPos = FVector2f(Win.X, Win.Y);
		bDragMoved = false;
	}
	if (DragWin != Win.Id) { return; }
	Cursor = EWbCursor::Move;
	if (In.Down[0])
	{
		const FVector2f Delta = In.Mouse - DragStartMouse;
		if (!bDragMoved && FMath::Abs(Delta.X) + FMath::Abs(Delta.Y) < 3.0f) { return; }
		bDragMoved = true;
		float X = DragStartPos.X + Delta.X, Y = DragStartPos.Y + Delta.Y;
		if (!In.bAlt)
		{
			// Snap within 8 px to the screen margins and to the edges of other windows with a 4 px gap.
			TArray<float, TInlineAllocator<32>> Xs, Ys;
			Xs.Add(8.0f); Xs.Add(W - Win.W - 8.0f); Ys.Add(TopH + 6.0f); Ys.Add(H - Win.H - 16.0f);
			for (const FWbWindow& O : Windows)
			{
				if (&O == &Win || O.bClosing) { continue; }
				Xs.Add(O.X); Xs.Add(O.X + O.W + 4.0f); Xs.Add(O.X - Win.W - 4.0f); Xs.Add(O.X + O.W - Win.W);
				Ys.Add(O.Y); Ys.Add(O.Y + O.H + 4.0f); Ys.Add(O.Y - Win.H - 4.0f); Ys.Add(O.Y + O.H - Win.H);
			}
			for (float V : Xs) { if (FMath::Abs(V - X) < 8.0f) { X = V; break; } }
			for (float V : Ys) { if (FMath::Abs(V - Y) < 8.0f) { Y = V; break; } }
		}
		PlaceWindow(Win, X, Y);
	}
	else
	{
		DragWin = 0;
		if (bDragMoved)
		{
			SavedPos.Add(Win.Kind, FVector2f(Win.X, Win.Y));
			SaveLayout();
		}
	}
}

void FWbUi::DrawWindows()
{
	for (int32 i = Windows.Num() - 1; i >= 0; --i)
	{
		if (Windows[i].bClosing && (bCapture || (Now - Windows[i].ClosedAt) * 1000.0 >= Theme.Ms(TEXT("t-close"), 100.0f)))
		{
			if (DragWin == Windows[i].Id) { DragWin = 0; }
			Windows.RemoveAt(i);
		}
	}
	// A click anywhere on a window brings it to the front.
	if (In.Pressed[0] || In.Pressed[1])
	{
		for (FWbWindow& Win : Windows) { if (Win.Id == HotSurface && !Win.bClosing) { FocusWindow(Win); break; } }
	}
	TArray<int32> Order;
	for (int32 i = 0; i < Windows.Num(); ++i) { Order.Add(i); }
	Order.Sort([this](int32 A, int32 B) { return Windows[A].Z < Windows[B].Z; });
	for (int32 i : Order) { DrawWindow(Windows[i]); }
}

void FWbUi::DrawWindow(FWbWindow& Win)
{
	const FWbWindowKind& Def = Kinds[Win.Kind];
	FWbWindow* Front = Focused();
	const bool bFocus = Front == &Win;
	float Alpha = 1.0f, OffY = 0.0f, Sc = 1.0f;
	if (!bCapture)
	{
		const float T = float((Now - Win.OpenedAt) * 1000.0 / Theme.Ms(TEXT("t-open"), 140.0f));
		if (T < 1.0f)
		{
			const float E = Theme.Ease(TEXT("ease-out"), T);
			Alpha = E; OffY = 6.0f * (1.0f - E); Sc = 0.985f + 0.015f * E;
		}
		if (Win.bClosing)
		{
			const float E = Theme.Ease(TEXT("ease-in"), float((Now - Win.ClosedAt) * 1000.0 / Theme.Ms(TEXT("t-close"), 100.0f)));
			Alpha *= 1.0f - E; OffY += 4.0f * E; Sc *= 1.0f - 0.01f * E;
		}
	}
	const bool bPlaced = Win.X > -9000.0f;
	const bool bMotion = Alpha < 1.0f || OffY != 0.0f || !bPlaced;
	if (bMotion) { D.PushXf(FVector2f(0.0f, OffY), Sc, FVector2f(Win.X + Win.W * 0.5f, Win.Y), bPlaced ? Alpha : 0.0f); }
	BeginSurface(Win.Id, FWbRect(Win.X, Win.Y, Win.W, Win.H));
	const int32 Hole = D.Hole(12);
	const float X = Win.X + 1.0f, Y = Win.Y + 1.0f, Wd = Win.W - 2.0f;

	// ---- the head (direction J2): a wide picture across the top when the kind has one, then the title in a clear
	// hierarchy (the name, its kind small and grey under it) and three quiet icon buttons; no rule under it ----
	FString Title, Icon, LineId, Sub;
	bool bCode = false, bWhy = false;
	Def.Head(*this, Win, Title, Icon, LineId, bCode, Sub, bWhy);
	UTexture* Pic = Def.Picture ? Def.Picture(*this, Win) : nullptr;
	const FWbVmVehicle* LiveV = Def.bLiveTop ? Model.Vehicle(Win.Key) : nullptr;
	const float PicH = LiveV ? FMath::RoundToFloat((Wd - 10.0f) * 0.42f) : Pic ? FMath::RoundToFloat(FMath::Min(108.0f, (Wd - 10.0f) * 0.27f)) : 0.0f;
	const float PicTop = (Pic || LiveV) ? PicH + 6.0f : 0.0f;
	const float HeadH = PicTop + (Sub.IsEmpty() ? 36.0f : 46.0f);
	const FWbRect TitleRect(X, Y, Wd, HeadH);
	if (LiveV) { LiveView(Win, *LiveV, FWbRect(X + 5.0f, Y + 5.0f, Wd - 10.0f, PicH), true, true); }
	else if (Pic) { D.Image(Pic, FWbRect(X + 5.0f, Y + 5.0f, Wd - 10.0f, PicH), FWbCol(1, 1, 1, 1), FBox2f(FVector2f(0, 0), FVector2f(1, 1)), FVector4f(7, 7, 7, 7), true); }
	const float Ty = Y + PicTop;
	float Tx = X + 12.0f;
	if (!Icon.IsEmpty() && !Pic && !LiveV) { Ico(Icon, Tx, Ty + 10.0f, 16.0f, P->Text2); Tx += 16.0f + 7.0f; }
	Tx += D.Text(Tx, Ty + 23.0f, Title, FWbFont::W(600, 15.0f), bFocus ? P->Text : P->Text.MulA(0.82f)) + 8.0f;
	if (const FWbVmLine* L = Model.Line(LineId))
	{
		if (bCode) { Code(Tx, Ty + 11.5f, *L); Tx += 18.0f + 6.0f; }
		else
		{
			if (Pill(MakeId(Win.Id, 9001), Tx, Ty + 10.5f, *L, true)) { Open(TEXT("line"), L->Id); }
			Tx += PillWidth(L->Name) + 6.0f;
		}
	}
	if (!Sub.IsEmpty()) { D.Text(X + 12.0f + (!Icon.IsEmpty() && !Pic && !LiveV ? 23.0f : 0.0f), Ty + 39.0f, Sub, FWbFont::W(400, 11.5f), P->Text3); }
	float Bx = X + Wd - 6.0f - 22.0f;
	const float By = Ty + 7.0f;
	const FWbTip CloseTip{ TEXT("Close"), TEXT("Esc") };
	if (IconBtn(MakeId(Win.Id, 9002), FWbRect(Bx, By, 22.0f, 22.0f), TEXT("close"), false, &CloseTip)) { Close(Win); }
	Bx -= 23.0f;
	const FWbTip PinTip = Win.bPinned ? FWbTip{ TEXT("Unpin"), FString(), TEXT("Let this window be replaced by the next thing you look at.") } : FWbTip{ TEXT("Pin"), FString(), TEXT("A pinned window stays open when you look at something else.") };
	if (IconBtn(MakeId(Win.Id, 9003), FWbRect(Bx, By, 22.0f, 22.0f), Win.bPinned ? TEXT("unpin") : TEXT("pin"), Win.bPinned, &PinTip))
	{
		Win.bPinned = !Win.bPinned;
		SavedPinned.Add(Win.Kind, Win.bPinned);
		SaveLayout();
	}
	if (bWhy)
	{
		Bx -= 23.0f;
		const FWbTip WhyTip{ TEXT("Why?"), FString(), TEXT("Explain what is going on here.") };
		const FWbRect R(Bx, By, 22.0f, 22.0f);
		if (IconBtn(MakeId(Win.Id, 9004), R, TEXT("why"), false, &WhyTip)) { ShowWhy(Win.Kind == TEXT("station") ? (bDemo ? FString(TEXT("station")) : TEXT("station:") + Win.Key) : TEXT("vehicle:") + Win.Key, &R); }
	}
	// A pinned window: a short gold line in its top edge.
	if (Win.bPinned) { D.Fill(FWbRect(X + 14.0f, Y - 1.0f, 28.0f, 2.0f), P->Accent, 1.0f); }
	if (Hover(TitleRect))
	{
		if (Active == 0 && Cursor == EWbCursor::Arrow) { Cursor = EWbCursor::Move; }
		if (In.Pressed[1] && Active == 0) { Close(Win); }
	}
	DragWindow(Win, TitleRect);

	// ---- content ----
	float SwapAlpha = 1.0f;
	if (!bCapture) { SwapAlpha = FMath::Clamp(float((Now - Win.SwapAt) * 1000.0 / 120.0), 0.0f, 1.0f); }
	if (SwapAlpha < 1.0f) { D.PushXf(FVector2f::ZeroVector, 1.0f, FVector2f::ZeroVector, SwapAlpha); }
	// A window is as tall as its content up to the screen height minus 100; beyond that the body scrolls.
	// Night 5 (the train panel ran under the dock): a window ends above the dock's stack and the mini-map;
	// what does not fit scrolls.
	const float Floor = bPlaced ? WindowFloor(Win.X, Wd) : H - 12.0f;
	const float MaxBody = FMath::Max(120.0f, FMath::Min(MaxWindowH > 0.0f ? MaxWindowH : H - TopH - 70.0f, Floor - (TopH + 6.0f))) - HeadH - 2.0f;
	const bool bScroll = Win.ContentH > MaxBody + 0.5f;
	const FWbRect Body(X, Y + HeadH, Wd, MaxBody);
	if (bScroll)
	{
		Win.Scroll = FMath::Clamp(Win.Scroll, 0.0f, Win.ContentH - MaxBody);
		D.PushClip(Body);
		bHitClip = true;
		HitClip = Body;
	}
	else { Win.Scroll = 0.0f; }
	const float ContentH = Def.Build(*this, Win, X, Y + HeadH - Win.Scroll, Wd) + 6.0f;      // a little air under the last row
	if (bScroll)
	{
		D.PopClip();
		bHitClip = false;
		Win.Scroll = ScrollBar(MakeId(Win.Id, 9200), Body, ContentH, Win.Scroll);
	}
	if (SwapAlpha < 1.0f) { D.PopXf(); }
	Win.ContentH = ContentH;
	Win.H = 2.0f + HeadH + FMath::Min(ContentH, MaxBody);
	if (!bPlaced)
	{
		// First build: now the height is known, take the default place (cascaded by 24 px per window of the kind).
		const float Cascade = Win.Y;
		const FVector2f At = Def.DefaultAt ? Def.DefaultAt(*this, Win.W, Win.H) : FVector2f(400.0f, 80.0f);
		Win.X = FMath::Min(At.X + Cascade, W - Win.W - 8.0f);
		Win.Y = FMath::Max(TopH + 6.0f, FMath::Min(At.Y + Cascade, H - Win.H - 16.0f));
		if (!bFlatBackground)
		{
			// A new window does not open on top of another: it goes below the one in its way, or beside it when there is no room below.
			for (int32 Try = 0; Try < 8; ++Try)
			{
				const FWbWindow* InWay = nullptr;
				for (const FWbWindow& O : Windows)
				{
					if (&O == &Win || O.bClosing || O.X < -9000.0f) { continue; }
					if (Win.X < O.X + O.W && O.X < Win.X + Win.W && Win.Y < O.Y + O.H && O.Y < Win.Y + Win.H) { InWay = &O; break; }
				}
				if (!InWay) { break; }
				if (InWay->Y + InWay->H + 4.0f + Win.H <= H - 64.0f) { Win.Y = InWay->Y + InWay->H + 4.0f; }
				else if (InWay->X + InWay->W + 8.0f + Win.W <= W - 16.0f) { Win.X = InWay->X + InWay->W + 8.0f; }
				else { break; }
			}
		}
		// Direction J2: a window that stands over the dock's columns ends above the dock and its cards (night 5: above the
		// whole bottom stack and the mini-map, see WindowFloor).
		const float NewFloor = WindowFloor(Win.X, Win.W);
		if (Win.Y + Win.H > NewFloor) { Win.Y = FMath::Max(TopH + 6.0f, NewFloor - Win.H); }
		Win.OpenedAt = Now;
	}
	else
	{
		PlaceWindow(Win, Win.X, Win.Y);
		// Night 5: every frame, not only when it opens: a window never runs under the dock, the strip or off the screen.
		const float NowFloor = WindowFloor(Win.X, Win.W);
		if (Win.Y + Win.H > NowFloor && DragWin != Win.Id) { Win.Y = FMath::RoundToFloat(FMath::Max(TopH + 6.0f, NowFloor - Win.H)); }
	}

	D.FillHole(Hole);
	const FWbRect R(Win.X, Win.Y, Win.W, Win.H);
	Pane(R, false, 10.0f, DragWin == Win.Id && bDragMoved);
	if (!bCapture)
	{
		// Asked to open while already open: the border pulses once (260 ms, peak at 30 %).
		const float T = float((Now - Win.NudgeAt) * 1000.0 / 260.0);
		if (T >= 0.0f && T < 1.0f)
		{
			const float K = T < 0.3f ? T / 0.3f : 1.0f - (T - 0.3f) / 0.7f;
			D.Stroke(R.Inset(-3.0f), P->Accent.MulA(K), 13.0f, 2.0f, false);
		}
	}
	D.EndHole();
	EndSurface();
	if (bMotion) { D.PopXf(); }
}

void FWbUi::LoadLayout()
{
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectSavedDir() / TEXT("Ui") / TEXT("layout.json")))) { return; }
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) { return; }
	const TSharedPtr<FJsonObject>* Pos = nullptr;
	if (Root->TryGetObjectField(TEXT("pos"), Pos))
	{
		for (const auto& KV : (*Pos)->Values)
		{
			const TArray<TSharedPtr<FJsonValue>>& A = KV.Value->AsArray();
			if (A.Num() == 2) { SavedPos.Add(FString(*KV.Key), FVector2f(float(A[0]->AsNumber()), float(A[1]->AsNumber()))); }
		}
	}
	const TSharedPtr<FJsonObject>* Pinned = nullptr;
	if (Root->TryGetObjectField(TEXT("pinned"), Pinned))
	{
		for (const auto& KV : (*Pinned)->Values) { SavedPinned.Add(FString(*KV.Key), KV.Value->AsBool()); }
	}
	FString ThemeName;
	if (Root->TryGetStringField(TEXT("theme"), ThemeName)) { Theme.SetTheme(ThemeName); }
	double ScalePct = 100.0;
	if (Root->TryGetNumberField(TEXT("scale"), ScalePct)) { SetUserScale(float(ScalePct)); }
	double Mode = 0.0;
	if (Root->TryGetNumberField(TEXT("mapMode"), Mode)) { MapMode = int32(Mode); }
	Root->TryGetBoolField(TEXT("blur"), bBlur);
}

void FWbUi::SaveLayout()
{
	if (bCapture) { return; }
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	TSharedRef<FJsonObject> Pos = MakeShared<FJsonObject>();
	for (const auto& KV : SavedPos)
	{
		TArray<TSharedPtr<FJsonValue>> A;
		A.Add(MakeShared<FJsonValueNumber>(KV.Value.X)); A.Add(MakeShared<FJsonValueNumber>(KV.Value.Y));
		Pos->SetArrayField(KV.Key, A);
	}
	Root->SetObjectField(TEXT("pos"), Pos);
	TSharedRef<FJsonObject> Pinned = MakeShared<FJsonObject>();
	for (const auto& KV : SavedPinned) { Pinned->SetBoolField(KV.Key, KV.Value); }
	Root->SetObjectField(TEXT("pinned"), Pinned);
	Root->SetStringField(TEXT("theme"), Theme.GetThemeName());
	Root->SetNumberField(TEXT("scale"), FMath::RoundToInt(UserScale * 100.0f));
	Root->SetNumberField(TEXT("mapMode"), MapMode);
	Root->SetBoolField(TEXT("blur"), bBlur);
	FString Json;
	FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&Json));
	FFileHelper::SaveStringToFile(Json, *(FPaths::ProjectSavedDir() / TEXT("Ui") / TEXT("layout.json")));
}

FString FWbUi::DescribeLayout() const
{
	FString Out;
	for (const FWbWindow& Win : Windows) { Out += FString::Printf(TEXT("%s:%s %.0f %.0f %.0f %.0f%s\n"), *Win.Kind, *Win.Key, Win.X, Win.Y, Win.W, Win.H, Win.bPinned ? TEXT(" pinned") : TEXT("")); }
	return Out;
}

// ------------------------------------------------------------------------------------------------ live view

void FWbUi::LiveView(FWbWindow& Win, const FWbVmVehicle& V, const FWbRect& R, bool bPinnable, bool bRoundBottom)
{
	const FVector4f Radii = bRoundBottom ? FVector4f(7.0f, 7.0f, 7.0f, 7.0f) : FVector4f(0.0f, 0.0f, 0.0f, 0.0f);
	D.FillR(R, FWbCol::Hex(0x0C0F14), Radii);
	FWbLiveRequest Req;
	Req.VehicleId = V.Id; Req.W = FMath::RoundToInt(R.W * Scale); Req.H = FMath::RoundToInt(R.H * Scale);
	LiveRequests.Add(Req);
	if (!bFlatBackground && LiveTexture)
	{
		if (UTexture* Tex = LiveTexture(V.Id, Req.W, Req.H)) { D.Image(Tex, R, FWbCol(1, 1, 1, 1), FBox2f(FVector2f(0, 0), FVector2f(1, 1)), Radii, true); }
	}
	// Follow and pin: shown while the pointer is over the view, or while following.
	const bool bOver = Hover(R);
	const float Show = FMath::Max(Win.bFollow ? 1.0f : 0.0f, Anim(MakeId(Win.Id, 9100), bOver ? 1.0f : 0.0f, Theme.Ms(TEXT("t-open"), 140.0f)));
	if (Show > 0.0f || bCapture)
	{
		float Bx = R.R() - 4.0f - 22.0f;
		if (bPinnable)
		{
			const FWbTip T{ TEXT("Pin this view"), FString(), TEXT("Open the live view as its own small window that stays on screen.") };
			if (IconBtn(MakeId(Win.Id, 9101), FWbRect(Bx, R.Y + 4.0f, 22.0f, 22.0f), TEXT("expand"), false, &T, true)) { Open(TEXT("liveview"), V.Id, -1, true); }
			Bx -= 24.0f;
		}
		const FWbTip T{ TEXT("Follow"), TEXT("C"), TEXT("Keep the main camera on this vehicle.") };
		if (IconBtn(MakeId(Win.Id, 9102), FWbRect(Bx, R.Y + 4.0f, 22.0f, 22.0f), TEXT("follow"), Win.bFollow, &T, true))
		{
			const bool bOn = !Win.bFollow;
			for (FWbWindow& Other : Windows) { Other.bFollow = false; }       // the camera follows one thing
			Win.bFollow = bOn;
			if (OnFollow) { OnFollow(V.Id, bOn); }
		}
	}
	// State and speed chips, bottom left.
	const FWbFont F = FWbFont::W(600, 11.0f);
	float Cx = R.X + 6.0f;
	const float Cy = R.B() - 6.0f - 20.0f;
	{
		const float Wd = FMath::Min(14.0f + 14.0f + 5.0f + D.TextW(V.StateText, F), R.W - 12.0f - 70.0f);      // room for the speed chip
		D.Fill(FWbRect(Cx, Cy, Wd, 20.0f), P->OnImage, 6.0f);
		const FWbCol Ink = StateColour(V.State, true);
		Ico(StateIcon(V.State), Cx + 7.0f, Cy + 3.0f, 14.0f, Ink);
		D.PushClip(FWbRect(Cx, Cy, Wd - 6.0f, 20.0f));
		D.Text(Cx + 7.0f + 19.0f, Cy + 14.0f, V.StateText, F, Ink);
		D.PopClip();
		Cx += Wd + 4.0f;
	}
	if (V.Speed > 0)
	{
		const FString S = FString::Printf(TEXT("%d %s"), V.Speed, *Model.SpeedUnit);
		const float Wd = 14.0f + D.TextW(S, F);
		D.Fill(FWbRect(Cx, Cy, Wd, 20.0f), P->OnImage, 3.0f);
		D.Text(Cx + 7.0f, Cy + 14.0f, S, F, P->OnImageText);
	}
}

float FWbUi::BuildLiveOnly(FWbWindow& Win, float X, float Y, float Wd)
{
	const FWbVmVehicle* V = Model.Vehicle(Win.Key);
	if (!V) { return 20.0f; }
	LiveView(Win, *V, FWbRect(X, Y, Wd, 146.0f), false, true);
	return 146.0f;
}

// ------------------------------------------------------------------------------------------------ vehicle

float FWbUi::BuildVehicle(FWbWindow& Win, float X, float Y0, float Wd)
{
	FWbVmVehicle* V = Model.Vehicle(Win.Key);
	if (!V) { return 20.0f; }
	const FWbVmLine* Line = Model.Line(V->LineId);
	float Y = Y0;
	// .live: 178 high with a hairline under it, unless the card's head already shows it (direction J2)
	const FWbWindowKind* Kd = Kinds.Find(Win.Kind);
	if (!Kd || !Kd->bLiveTop)
	{
		LiveView(Win, *V, FWbRect(X, Y, Wd, 177.0f), true, false);
		HLine(X, Y + 177.0f, Wd, P->Line);
		Y += 178.0f;
	}
	static const TArray<FString> TabNames = { TEXT("Overview"), TEXT("Orders"), TEXT("Cargo"), TEXT("History") };
	Win.Tab = Tabs(MakeId(Win.Id, 100), X, Y, Wd, TabNames, Win.Tab);
	Y += 28.0f;
	const float L = X + 10.0f, Inner = Wd - 20.0f, Rr = L + Inner;
	const FWbFont Body = FWbFont::W(400, 13.0f), Small = FWbFont::W(400, 12.0f), Label = FWbFont::W(500, 11.0f);

	if (Win.Tab == 0)
	{
		// ---- status, consist, load ----
		Y += 8.0f;
		Ico(StateIcon(V->State), L, Y + 4.0f, 16.0f, StateColour(V->State));
		const bool bLost = V->State == TEXT("lost");
		float StateExtra = 0.0f;
		if (bLost)
		{
			// Night 4: a lost train says so in red, with the way to the gap.
			const FString GapLabel = WbT(TEXT("Show the gap"));
			const float Bw = BtnWidth(GapLabel, TEXT("why"));
			// Night 5 ("...kan de volgende halte niet bereiken: het" ran out of the panel): the sentence wraps.
			const TArray<FString> StateLines = Wrap(D, V->StateText, FWbFont::W(600, 13.0f), Inner - 24.0f - Bw - 8.0f);
			for (int32 k = 0; k < StateLines.Num(); ++k) { RowText(D, L + 24.0f, Y + 18.0f * k, 24.0f, StateLines[k], FWbFont::W(600, 13.0f), P->Neg); }
			StateExtra = 18.0f * FMath::Max(0, StateLines.Num() - 1);
			const FWbTip Tg{ TEXT("Show the gap"), FString(), TEXT("Takes the camera to where the track between this train and its next stop breaks.") };
			Mark(TEXT("showgap"), FWbRect(Rr - Bw, Y, Bw, 24.0f));
			if (Btn(MakeId(Win.Id, 140), FWbRect(Rr - Bw, Y, Bw, 24.0f), GapLabel, TEXT("why"), EWbBtn::Primary, &Tg))
			{
				FWbUiAction A;
				A.Type = EWbAct::ShowGap; A.A = V->Id;
				Act(A);
			}
		}
		else
		{
			const float EtaW = V->Eta.IsEmpty() ? 0.0f : D.TextW(V->Eta, Small) + 10.0f;
			const TArray<FString> StateLines = Wrap(D, V->StateText, FWbFont::W(600, 13.0f), Rr - EtaW - L - 24.0f);
			for (int32 k = 0; k < StateLines.Num(); ++k) { RowText(D, L + 24.0f, Y + 18.0f * k, 24.0f, StateLines[k], FWbFont::W(600, 13.0f), P->Text); }
			StateExtra = 18.0f * FMath::Max(0, StateLines.Num() - 1);
			RowTextRight(D, Rr, Y, 24.0f, V->Eta, Small, P->Text2);
		}
		Y += 24.0f + 6.0f + StateExtra;
		{
			int32 Cars = 0;
			float Fixed = 0.0f;
			for (const FWbVmConsist& C : V->Consist) { if (C.Type == TEXT("car")) { ++Cars; } else { Fixed += C.Width; } }
			const float Gaps = 2.0f * float(FMath::Max(0, V->Consist.Num() - 1));
			const float CarW = Cars > 0 ? FMath::Min(46.0f, (Inner - Fixed - Gaps) / float(Cars)) : 0.0f;
			float Cx = L;
			for (int32 i = 0; i < V->Consist.Num(); ++i)
			{
				const FWbVmConsist& C = V->Consist[i];
				if (C.Type == TEXT("loco"))
				{
					D.FillR(FWbRect(Cx, Y + 2.0f, C.Width, 14.0f), P->Text2, i > 0 ? FVector4f(2, 5, 2, 2) : FVector4f(5, 2, 2, 2));
					Cx += C.Width + 2.0f;
				}
				else if (C.Type == TEXT("tender"))
				{
					D.Fill(FWbRect(Cx, Y + 5.0f, C.Width, 11.0f), P->Text2, 2.0f);
					Cx += C.Width + 2.0f;
				}
				else
				{
					const FWbRect R(Cx, Y + 5.0f, CarW, 11.0f);
					D.Fill(R, P->Well, 2.0f);
					if (C.Cap > 0 && C.Load > 0) { D.FillR(FWbRect(Cx, Y + 5.0f, CarW * float(C.Load) / float(C.Cap), 11.0f), P->Text2.MulA(0.8f), FVector4f(2, 0, 0, 2)); }
					const bool bHover = Hover(R);
					D.Stroke(R, bHover ? P->Accent : P->LineStrong, 2.0f);
					if (bHover) { Tip(R, FWbTip{ C.Name, FString(), V->bReal ? (C.Cap > 0 ? FString::Printf(TEXT("%d of %d aboard"), C.Load, C.Cap) : FString()) : FString::Printf(TEXT("%d of %d %s"), C.Load, C.Cap, *V->Unit) }); }
					Cx += CarW + 2.0f;
				}
			}
		}
		Y += 16.0f + 4.0f;      // the consist's 2 px bottom margin and the row's 4 px top margin collapse to 4
		if (V->bReal && V->Cap <= 0)
		{
			// A train without seats: what it has room for is on the Cargo tab.
			const float Tx = L + D.Text(L, FWbDraw::Baseline(Y + 2.0f, 16.0f, 11.0f), TEXT("Load"), Label, P->Text2) + 8.0f;
			RowText(D, Tx, Y, 20.0f, V->MailCap > 0 ? FString::Printf(TEXT("%d / %d mail bags"), V->Mail, V->MailCap) : FString(TEXT("no seats")), FWbFont::W(500, 13.0f), V->MailCap > 0 ? P->Text : P->Text3);
		}
		else
		{
			float Tx = L + D.Text(L, FWbDraw::Baseline(Y + 2.0f, 16.0f, 11.0f), TEXT("Load"), Label, P->Text2) + 8.0f;
			const FString Amount = WbFmt::Int(V->Load) + TEXT(" / ") + WbFmt::Int(V->Cap);
			const float Aw = D.TextW(Amount, FWbFont::W(600, 13.0f)), Uw = D.TextW(V->Unit, Body);
			const float BarW = Rr - Uw - 8.0f - Aw - 8.0f - Tx;
			Bar(FWbRect(Tx, Y + 7.0f, BarW, 6.0f), V->Cap > 0 ? 100.0f * float(V->Load) / float(V->Cap) : 0.0f, 0, true);
			RowText(D, Tx + BarW + 8.0f, Y, 20.0f, Amount, FWbFont::W(600, 13.0f), P->Text);
			RowText(D, Rr - Uw, Y, 20.0f, V->Unit, Body, P->Text2);
		}
		Y += 20.0f + 8.0f;
		// ---- key and value rows (.kv.two) ----
		int32 NumRows = 4;
		HLine(X, Y, Wd, P->Line);
		Y += 1.0f + 8.0f;
		{
			struct FRow { FString K1, V1; FWbCol C1; FString K2, V2; FWbCol C2; };
			const FString Su = TEXT(" ") + Model.SpeedUnit;
			// A train of the running game: what it earned and cost by month, as the simulation keeps it (it keeps
			// no reliability and no age yet, so those rows are not shown).
			// The fourth row's right half: mail, or a goods train's second cargo.
			const bool bSecond = V->MailCap <= 0 && V->Cargo.Num() > 1 && V->Unit != TEXT("passengers");
			const FString K4 = bSecond ? V->Cargo[1].Name : FString(TEXT("Mail"));
			const FString V4 = bSecond ? FString::Printf(TEXT("%d / %d%s"), V->Cargo[1].Amount, V->Cargo[1].Cap, V->Cargo[1].Unit == TEXT("tonne") ? TEXT(" t") : TEXT("")) : V->MailCap > 0 ? FString::Printf(TEXT("%d / %d"), V->Mail, V->MailCap) : FString(TEXT("\u2014"));
			// Ageing (the decades): its years of its life, how reliable it is now; past its life it costs more to run.
			const int32 PastLife = FMath::Max(0, V->AgeYears - V->LifeYears);
			const FString AgeText = PastLife > 0 ? FString::Printf(TEXT("%d of %d yrs, +%d%% to run"), V->AgeYears, V->LifeYears, FMath::Min(100, 3 * PastLife)) : FString::Printf(TEXT("%d of %d years"), V->AgeYears, V->LifeYears);
			const FRow RealRows[5] = {
				{ TEXT("Speed"), FString::FromInt(V->Speed) + Su, P->Text, TEXT("Top speed"), FString::FromInt(V->MaxSpeed) + Su, P->Text },
				{ TEXT("Earned this month"), WbFmt::Money(V->Income, V->Income > 0), V->Income > 0 ? P->Pos : P->Text3, TEXT("Cost to run"), V->Costs > 0 ? WbFmt::Money(-V->Costs) : WbFmt::Money(0), V->Costs > 0 ? P->Text : P->Text3 },
				{ TEXT("Last month"), WbFmt::Money(V->IncomeLast, V->IncomeLast > 0), V->IncomeLast > 0 ? P->Pos : P->Text3, TEXT("Earned in all"), WbFmt::Money(V->IncomeTotal), V->IncomeTotal > 0 ? P->Text : P->Text3 },
				{ TEXT("Engine"), V->Model, P->Text, K4, V4, (V->MailCap > 0 || bSecond) ? P->Text : P->Text3 },
				{ TEXT("Age"), AgeText, PastLife > 0 ? P->Warn : P->Text, TEXT("Reliability"), WbFmt::Pct(V->ReliabilityPm / 10.0f), V->ReliabilityPm < 600 ? P->Warn : P->Text },
			};
			const FRow ProtoRows[4] = {
				{ TEXT("Speed"), FString::FromInt(V->Speed) + Su, P->Text, TEXT("Top speed"), FString::FromInt(V->MaxSpeed) + Su, P->Text },
				{ TEXT("Income this year"), WbFmt::Money(V->Income, true), P->Pos, TEXT("Running costs"), WbFmt::Money(-V->Costs), P->Text },
				{ TEXT("Profit last year"), WbFmt::Money(V->ProfitLast, true), V->ProfitLast > 0 ? P->Pos : V->ProfitLast < 0 ? P->Neg : P->Text, TEXT("Reliability"), WbFmt::Pct(float(V->Reliability)), P->Text },
				{ TEXT("Model"), V->Model, P->Text, TEXT("Age"), FString::Printf(TEXT("%d of %d years"), V->Age, V->Life), P->Text },
			};
			const FRow* Rows = V->bReal ? RealRows : ProtoRows;
			NumRows = V->bReal ? 5 : 4;
			float K1 = 0.0f, K2 = 0.0f;
			for (int32 i = 0; i < NumRows; ++i) { K1 = FMath::Max(K1, D.TextW(Rows[i].K1, Body)); K2 = FMath::Max(K2, D.TextW(Rows[i].K2, Body)); }
			K2 += 13.0f;   // 12 padding and the hairline at its left
			const float Fr = (Inner - 24.0f - K1 - K2) * 0.5f;
			const float V1x = L + K1 + 8.0f, K2x = V1x + Fr + 8.0f, V2x = K2x + K2 + 8.0f;
			const FWbFont Val = FWbFont::W(500, 13.0f);
			for (int32 i = 0; i < NumRows; ++i)
			{
				const float Ry = Y + 22.0f * i;
				const float Base = FWbDraw::Baseline(Ry, 22.0f, 13.0f);
				// A value longer than its column (a long engine name, a longer language) starts after its own label and is
				// cut at the column's edge instead of running over the label.
				auto Value = [&](float KeyX, const FString& K, float RightX, const FString& V, const FWbCol& C)
				{
					const float From = KeyX + D.TextW(K, Body) + 8.0f;
					if (RightX - D.TextW(V, Val) >= From) { D.Text(RightX, Base, V, Val, C, 1.0f); return; }
					// Night 5 ("Harrier power ca", "£11,2" were cut): a smaller face first, then the end of the words as "…".
					const FWbFont Smaller = FWbFont::W(500, 11.0f);
					if (RightX - D.TextW(V, Smaller) >= From) { D.Text(RightX, Base - 1.0f, V, Smaller, C, 1.0f); return; }
					FString Cut = WbT(V);
					while (Cut.Len() > 2 && D.TextW(Cut + TEXT("\u2026"), Smaller) > RightX - From) { Cut.LeftChopInline(1); }
					D.Text(From, Base - 1.0f, Cut.TrimEnd() + TEXT("\u2026"), Smaller, C);
				};
				D.Text(L, Base, Rows[i].K1, Body, P->Text2);
				Value(L, Rows[i].K1, V1x + Fr, Rows[i].V1, Rows[i].C1);
				VLine(K2x, Ry, 22.0f, P->Line);
				D.Text(K2x + 13.0f, Base, Rows[i].K2, Body, P->Text2);
				Value(K2x + 13.0f, Rows[i].K2, V2x + Fr, Rows[i].V2, Rows[i].C2);
			}
		}
		Y += 22.0f * NumRows + 8.0f;
		if (V->bReal && V->ReplaceType >= 0 && !V->LineId.IsEmpty())
		{
			// A newer engine that runs on the track its line has: one plain action, never a nag.
			HLine(X, Y, Wd, P->Line);
			Y += 1.0f;
			const FString ReplaceLabel = TEXT("Replace with ") + V->ReplaceWith;
			const float Bw = BtnWidth(ReplaceLabel, TEXT("replace"));
			// Two lines: why, then the action (a long engine name never runs under the sentence).
			RowText(D, L, Y + 4.0f, 20.0f, V->AgeYears > V->LifeYears ? FString(TEXT("Past its life, and a newer engine runs on this line's track.")) : FString(TEXT("A newer engine runs on this line's track.")), FWbFont::W(400, 12.0f), P->Text2);
			const FWbRect Br(L, Y + 26.0f, FMath::Min(Bw, Wd - 20.0f), 26.0f);
			const FWbTip Tr{ ReplaceLabel, FString(), TEXT("Puts the same train with the new engine together in the depot for this line. Buy it, then send this one to the depot and sell it.") };
			if (Btn(MakeId(Win.Id, 140), Br, ReplaceLabel, TEXT("replace"), EWbBtn::Default, &Tr) && Model.Depots.Num() > 0)
			{
				// The line's train design with its engine (and a tender it brought) swapped for the new one.
				const FWbVmLine* ItsLine = Model.Line(V->LineId);
				TArray<int32> NewDraft;
				const FWbVmStock* NewEngine = Model.StockOf(V->ReplaceType);
				NewDraft.Add(V->ReplaceType);
				if (NewEngine && NewEngine->bNeedsTender)
				{
					// fleet: the engine's own tender, else the first on sale
					const FWbVmStock* Own = nullptr;
					for (const FWbVmStock& T : Model.Stock) { if (T.bTender && !NewEngine->TenderId.IsEmpty() && T.Id == NewEngine->TenderId) { Own = &T; break; } }
					if (!Own) { for (const FWbVmStock& T : Model.Stock) { if (T.bTender && T.OnSale(Model.Clock.Year)) { Own = &T; break; } } }
					if (Own) { NewDraft.Add(Own->Type); }
				}
				if (ItsLine)
				{
					for (int32 Type : ItsLine->Consist)
					{
						const FWbVmStock* St = Model.StockOf(Type);
						if (St && (St->Role == TEXT("engine") || St->bTender)) { continue; }
						NewDraft.Add(Type);
					}
				}
				Draft = NewDraft;
				DraftLine = V->LineId;
				Open(TEXT("depot"), V->DepotId.IsEmpty() ? Model.Depots[0].Id : V->DepotId);
			}
			Y += 60.0f;
		}
		// ---- route ----
		HLine(X, Y, Wd, P->Line);
		Y += 1.0f + 8.0f;
		D.Text(L, Y + 14.0f, TEXT("Route"), FWbFont::W(600, 11.0f, 0.01f), P->Text2);
		if (Line)
		{
			if (Line->Headway > 0) { RowTextRight(D, Rr, Y, 20.0f, FString::Printf(TEXT("every %d days"), Line->Headway), FWbFont::W(500, 11.0f, 0.01f), P->Text3); }
			Y += 22.0f;
			const float Rx = L + 4.0f, Rw = Inner - 8.0f;
			const FWbCol Lc = Theme.Line(Line->Colour);
			D.Fill(FWbRect(Rx, Y + 6.0f, Rw, 2.0f), Lc.MulA(0.9f), 1.0f);
			// A line with one stop is a circle: the train leaves the station and comes back to it.
			TArray<FString> RouteStops = Line->Stops;
			if (RouteStops.Num() == 1) { const FString Same = RouteStops[0]; RouteStops.Add(Same); }
			const int32 N = FMath::Max(1, RouteStops.Num() - 1);
			for (int32 i = 0; i < RouteStops.Num(); ++i)
			{
				const float Sx = Rx + Rw * float(i) / float(N);
				D.Fill(FWbRect(Sx - 4.0f, Y + 3.0f, 8.0f, 8.0f), P->PaneFlat, 4.0f);
				D.Stroke(FWbRect(Sx - 4.0f, Y + 3.0f, 8.0f, 8.0f), Lc, 4.0f, 2.0f, false);
			}
			// Night 5: from the last stop the train runs back to the first; the dot slides back along the
			// bar instead of running on past its end.
			const int32 FromI = FMath::Clamp(V->Leg, 0, RouteStops.Num() - 1);
			const int32 NextI = FromI + 1 < RouteStops.Num() ? FromI + 1 : 0;
			if (V->bLegKnown)
			{
				const float Pos = Rx + Rw * FMath::Clamp(FMath::Lerp(float(FromI), float(NextI), V->LegPos) / float(N), 0.0f, 1.0f);
				D.Fill(FWbRect(Pos - 9.0f, Y - 2.0f, 18.0f, 18.0f), Lc, 9.0f);
				D.Fill(FWbRect(Pos - 8.0f, Y - 1.0f, 16.0f, 16.0f), P->PaneFlat, 8.0f);
				D.Fill(FWbRect(Pos - 6.0f, Y + 1.0f, 12.0f, 12.0f), P->Text, 6.0f);
			}
			Y += 14.0f + 2.0f;
			for (int32 i = 0; i < RouteStops.Num(); ++i)
			{
				const bool bNext = i == NextI;
				const FWbFont F = FWbFont::W(bNext ? 600 : 400, 11.0f);
				// justify-content: space-between
				float Total = 0.0f;
				for (int32 j = 0; j < RouteStops.Num(); ++j) { Total += D.TextW(RouteStops[j], FWbFont::W(j == NextI ? 600 : 400, 11.0f)); }
				float Before = 0.0f;
				for (int32 j = 0; j < i; ++j) { Before += D.TextW(RouteStops[j], FWbFont::W(j == NextI ? 600 : 400, 11.0f)); }
				const float Gap = RouteStops.Num() > 1 ? (Rw - Total) / float(RouteStops.Num() - 1) : 0.0f;
				D.Text(Rx + Before + Gap * i, Y + 1.0f + 11.0f, RouteStops[i], F, bNext ? P->Text : P->Text2);
			}
			Y += 16.0f;
		}
		Y += 8.0f;
	}
	else if (Win.Tab == 1)
	{
		// ---- "This train follows <line>. Change the line and every train on it follows." ----
		Y += 8.0f;
		const FWbFont F = Small;
		float Tx = L + D.Text(L, FWbDraw::Baseline(Y, 17.0f, 12.0f), TEXT("This train follows "), F, P->Text2);
		// A trailing space is not laid out by a shaper; the browser keeps it.
		Tx = L + D.TextW(TEXT("This train follows"), F) + D.TextW(TEXT("a a"), F) - 2.0f * D.TextW(TEXT("a"), F);
		if (Line)
		{
			if (Pill(MakeId(Win.Id, 110), Tx, Y + 1.0f, *Line, true)) { Open(TEXT("line"), Line->Id); }
			Tx += PillWidth(Line->Name);
		}
		const TArray<FString> Lines2 = Wrap(D, TEXT(". Change the line and every train on it follows."), F, Inner, Tx - L);
		for (int32 i = 0; i < Lines2.Num(); ++i)
		{
			D.Text(i == 0 ? Tx : L, FWbDraw::Baseline(Y + 17.0f * i, 17.0f, 12.0f), Lines2[i], F, P->Text2);
		}
		Y += 17.0f * FMath::Max(1, Lines2.Num()) + 8.0f;
		// ---- .list.orders ----
		if (Line)
		{
			const FWbCol Lc = Theme.Line(Line->Colour);
			for (int32 i = 0; i < Line->Stops.Num(); ++i)
			{
				const bool bOn = i == (V->Leg + 1 < Line->Stops.Num() ? V->Leg + 1 : 0);
				const float Top = i > 0 ? 1.0f : 0.0f;
				if (bOn)
				{
					D.Fill(FWbRect(X, Y, Wd, 28.0f), P->Select);
					D.Fill(FWbRect(X, Y, 2.0f, 28.0f), P->Accent);
				}
				if (i > 0) { HLine(X, Y, Wd, P->Line); }
				const float Cy = Y + Top, Ch = 28.0f - Top;
				D.Fill(FWbRect(L, Cy + (Ch - 16.0f) * 0.5f, 16.0f, 16.0f), Lc, 8.0f);
				const FString Num = FString::FromInt(i + 1);
				const FWbFont Nf = FWbFont::Tight(10.0f);
				D.Text(L + 8.0f, FWbDraw::Baseline(Cy + (Ch - 10.0f) * 0.5f, 10.0f, 10.0f), Num, Nf, FWbCol(1, 1, 1, 1), 0.5f);
				RowText(D, L + 24.0f, Cy, Ch, Line->Stops[i], FWbFont::W(500, 13.0f), P->Text);
				RowTextRight(D, Rr, Cy, Ch, Line->StopNotes.IsValidIndex(i) ? *Line->StopNotes[i] : i == 0 ? TEXT("Wait until full, at most 10 days") : TEXT("Load what is there and go"), FWbFont::W(400, 11.0f), P->Text2);
				Y += 28.0f;
			}
		}
		HLine(X, Y, Wd, P->Line);
		Y += 1.0f + 8.0f;
		Check(MakeId(Win.Id, 111), L, Y + 3.0f, false);
		const float Tw = RowText(D, L + 22.0f, Y, 20.0f, TEXT("Give this train its own orders"), Body, P->Text);
		Badge(L + 22.0f + Tw + 8.0f, Y + 3.0f, TEXT("Expert"), 4);
		Y += 20.0f + 8.0f;
		Y -= 1.0f;
	}
	else if (V->bReal && Win.Tab == 3)
	{
		// History: what the simulation keeps of a train's money (by month; it keeps no years yet).
		Y += 8.0f;
		struct FKv { const TCHAR* K; FString V1; FWbCol C; };
		const FKv Kv[4] = {
			{ TEXT("Earned this month"), WbFmt::Money(V->Income, V->Income > 0), V->Income > 0 ? P->Pos : P->Text3 },
			{ TEXT("Earned last month"), WbFmt::Money(V->IncomeLast, V->IncomeLast > 0), V->IncomeLast > 0 ? P->Pos : P->Text3 },
			{ TEXT("Cost to run, this month and last"), WbFmt::Money(-V->Costs) + TEXT(" \u00B7 ") + WbFmt::Money(-V->CostLast), P->Text },
			{ TEXT("Earned since it was bought"), WbFmt::Money(V->IncomeTotal), P->Text } };
		for (const FKv& Row : Kv)
		{
			D.Text(L, FWbDraw::Baseline(Y, 22.0f, 13.0f), Row.K, Body, P->Text2);
			RowTextRight(D, Rr, Y, 22.0f, Row.V1, FWbFont::W(500, 13.0f), Row.C, 22.0f);
			Y += 22.0f;
		}
		Y += 8.0f;
	}
	else if (Win.Tab == 2)
	{
		Y += 8.0f;
		D.Text(L, Y + 14.0f, TEXT("On board"), FWbFont::W(600, 11.0f, 0.01f), P->Text2);
		RowTextRight(D, Rr, Y, 20.0f, WbFmt::Int(V->Load) + TEXT(" of ") + WbFmt::Int(V->Cap) + TEXT(" ") + V->Unit, FWbFont::W(500, 11.0f, 0.01f), P->Text3);
		Y += 22.0f;
		for (int32 i = 0; i < V->Cargo.Num(); ++i)
		{
			const FWbVmCargoOnBoard& C = V->Cargo[i];
			if (i > 0) { HLine(L, Y, Inner, P->Line); }
			const float Top = i > 0 ? 1.0f : 0.0f, Cy = Y + Top, Ch = 24.0f - Top;
			Ico(C.Cargo, L, Cy + (Ch - 16.0f) * 0.5f, 16.0f, P->Text2);
			float Tx = L + 24.0f;
			Tx += RowText(D, Tx, Cy, Ch, WbFmt::Int(C.Amount), FWbFont::W(500, 13.0f), P->Text) + 8.0f;
			// Goods (the running game): how much of what, of the room there is; the prototype's: who it is for.
			const FString What = C.To.IsEmpty() ? FString::Printf(TEXT("of %d%s %s"), C.Cap, C.Unit == TEXT("tonne") ? TEXT(" t") : TEXT(""), *C.Name.ToLower()) : TEXT("for ") + C.To;
			Tx += RowText(D, Tx, Cy, Ch, What, Small, P->Text2) + 8.0f;
			const float BarW = (Rr - Tx - 8.0f) * 0.5f;
			const int32 Room = C.Cap > 0 ? C.Cap : V->Cap;
			Bar(FWbRect(Rr - BarW, Cy + (Ch - 4.0f) * 0.5f, BarW, 4.0f), Room > 0 ? 100.0f * float(C.Amount) / float(Room) : 0.0f);
			Y += 24.0f;
		}
		Y += 8.0f;
		HLine(X, Y, Wd, P->Line);
		Y += 1.0f + 8.0f;
		D.Text(L, Y + 14.0f, TEXT("By vehicle"), FWbFont::W(600, 11.0f, 0.01f), P->Text2);
		Y += 22.0f;
		for (const FWbVmConsist& C : V->Consist)
		{
			if (C.Type != TEXT("car") && C.Load <= 0) { continue; }
			if (V->bReal && C.Cap <= 0) { continue; }
			const int32 Cap = C.Cap > 0 ? C.Cap : 95;
			RowText(D, L, Y, 22.0f, C.Name, Small, P->Text2);
			const float NameW = V->bReal ? 164.0f : 118.0f;      // the roster's names are longer than the prototype's
			Bar(FWbRect(L + NameW, Y + 9.0f, Inner - NameW - 60.0f, 4.0f), 100.0f * float(C.Load) / float(Cap));
			RowTextRight(D, Rr, Y, 22.0f, FString::Printf(TEXT("%d / %d"), C.Load, Cap), Small, P->Text);
			Y += 22.0f;
		}
		Y += 8.0f;
	}
	else
	{
		Y += 8.0f;
		D.Text(L, Y + 14.0f, TEXT("Profit by year"), FWbFont::W(600, 11.0f, 0.01f), P->Text2);
		Y += 22.0f;
		{
			int64 Max = 1;
			for (const FWbVmYear& Yr : V->History) { Max = FMath::Max(Max, FMath::Abs(Yr.Profit)); }
			const int32 N = FMath::Max(1, V->History.Num());
			const float ColW = (Inner - 6.0f * float(N - 1)) / float(N);
			const float Bottom = Y + 74.0f;
			for (int32 i = 0; i < V->History.Num(); ++i)
			{
				const FWbVmYear& Yr = V->History[i];
				const float Cx = L + (ColW + 6.0f) * i;
				const FString Cap = FString::FromInt(Yr.Year) + (Yr.bPartial ? TEXT(" so far") : TEXT(""));
				const FWbFont F = FWbFont::W(400, 11.0f), Fb = FWbFont::W(600, 11.0f);
				D.Text(Cx + ColW * 0.5f, FWbDraw::Baseline(Bottom - 14.0f, 14.0f, 11.0f), Cap, F, P->Text2, 0.5f);
				const float Bh = FMath::Max(2.0f, 32.0f * float(FMath::Abs(Yr.Profit)) / float(Max));
				const float Bw = FMath::Min(ColW, 44.0f);
				const float BarBottom = Bottom - 14.0f - 2.0f;
				D.FillR(FWbRect(Cx + (ColW - Bw) * 0.5f, BarBottom - Bh, Bw, Bh), (Yr.Profit < 0 ? P->Neg : P->Pos).MulA(Yr.bPartial ? 0.45f : 0.85f), FVector4f(2, 2, 0, 0));
				const FString Val = WbFmt::Compact(Yr.Profit, true);
				D.Text(Cx + ColW * 0.5f, FWbDraw::Baseline(BarBottom - Bh - 2.0f - 14.0f, 14.0f, 11.0f), Val, Fb, P->Text, 0.5f);
			}
		}
		Y += 74.0f + 8.0f;
		for (int32 i = 0; i < V->Log.Num(); ++i)
		{
			if (i > 0) { HLine(X, Y, Wd, P->Line); }
			const float Top = i > 0 ? 1.0f : 0.0f, Cy = Y + Top, Ch = 24.0f - Top;
			RowText(D, L, Cy, Ch, V->Log[i].Key, Small, P->Text3);
			RowText(D, L + 60.0f, Cy, Ch, V->Log[i].Value, Small, P->Text);
			Y += 24.0f;
		}
	}
	if (V->bReal)
	{
		// ---- .win-foot of a train of the running game: to the depot and back, sell, replace; its line ----
		HLine(X, Y, Wd, P->Line);
		float Bx = X + 8.0f;
		const float By = Y + 8.0f;
		FWbUiAction A;
		A.A = V->Id;
		if (V->Fix == 1 || V->Fix == 2)
		{
			// Stuck with other trains, each waiting for the next: the one move that frees them, first.
			const bool bBack = V->Fix == 1;
			const TCHAR* FixLabel = bBack ? TEXT("Send back") : TEXT("Recall to the depot");
			const float W0 = BtnWidth(FixLabel, bBack ? TEXT("replace") : TEXT("depot"));
			const FWbTip T0{ FixLabel, FString(), bBack ? TEXT("It turns round and runs back to an earlier stop; the trains it held can go on.") : TEXT("It is lifted off the track into the nearest depot at once, and the others can go on. On harder tiers this costs a share of its value.") };
			if (Btn(MakeId(Win.Id, 134), FWbRect(Bx, By, W0, 26.0f), FixLabel, bBack ? TEXT("replace") : TEXT("depot"), EWbBtn::Primary, &T0)) { A.Type = bBack ? EWbAct::SendBack : EWbAct::Recall; }
			Bx += W0 + 6.0f;
		}
		if (V->bStopped)
		{
			// Standing in the depot it was sent to: sold for what it is worth, or sent out again.
			const bool bArmed = SellArm == V->Id && Now - SellArmAt < 4.0;
			const FString Sell = bArmed ? TEXT("Sell for ") + WbFmt::Money(V->Value) : TEXT("Sell");
			const float W1 = BtnWidth(Sell, TEXT("trash"));
			Mark(TEXT("sell"), FWbRect(Bx, By, W1, 26.0f));
			const FWbTip T1{ TEXT("Sell"), FString(), FString::Printf(TEXT("It fetches %s: what it cost if it never left the depot, less as it ages."), *WbFmt::Money(V->Value)) };
			if (Btn(MakeId(Win.Id, 130), FWbRect(Bx, By, W1, 26.0f), Sell, TEXT("trash"), bArmed ? EWbBtn::Danger : EWbBtn::Default, &T1, nullptr, 1, bArmed))
			{
				if (!bArmed) { SellArm = V->Id; SellArmAt = Now; }
				else { SellArm.Reset(); A.Type = EWbAct::SellTrain; }
			}
			Bx += W1 + 6.0f;
			const float W2 = BtnWidth(TEXT("Send out"), TEXT("play"));
			const FWbTip T2{ TEXT("Send out"), FString(), TEXT("Back to work on its line.") };
			if (Btn(MakeId(Win.Id, 131), FWbRect(Bx, By, W2, 26.0f), TEXT("Send out"), TEXT("play"), EWbBtn::Default, &T2, nullptr, 1, false, V->LineId.IsEmpty())) { A.Type = EWbAct::TrainSetLine; A.B = V->LineId; }
		}
		else if (!V->DepotTarget.IsEmpty())
		{
			const float W1 = BtnWidth(TEXT("Back to its line"), TEXT("lines"));
			const FWbTip T1{ TEXT("Back to its line"), FString(), TEXT("Calls off the trip to the depot.") };
			if (Btn(MakeId(Win.Id, 132), FWbRect(Bx, By, W1, 26.0f), TEXT("Back to its line"), TEXT("lines"), EWbBtn::Default, &T1, nullptr, 1, false, V->LineId.IsEmpty())) { A.Type = EWbAct::TrainSetLine; A.B = V->LineId; }
			Bx += W1 + 6.0f;
		}
		else if (V->Fix == 0)
		{
			const float W1 = BtnWidth(TEXT("Send to depot"), TEXT("depot"));
			const FWbTip T1{ TEXT("Send to depot"), FString(), TEXT("It runs to the nearest depot and stops there: no running costs. Sell it there, or send it out again.") };
			if (Btn(MakeId(Win.Id, 120), FWbRect(Bx, By, W1, 26.0f), TEXT("Send to depot"), TEXT("depot"), EWbBtn::Default, &T1, nullptr, 1, false, V->bInDepot)) { A.Type = EWbAct::SendToDepot; }
			Bx += W1 + 6.0f;
			const float W2 = BtnWidth(TEXT("Replace"), TEXT("replace"));
			const FWbTip T2{ TEXT("Replace"), FString(), TEXT("Puts a train for its line together in the depot. Buy it, then send this one to the depot and sell it.") };
			if (Btn(MakeId(Win.Id, 121), FWbRect(Bx, By, W2, 26.0f), TEXT("Replace"), TEXT("replace"), EWbBtn::Default, &T2, nullptr, 1, false, Model.Depots.Num() == 0))
			{
				const FWbVmLine* ItsLine = Model.Line(V->LineId);
				DraftLine = V->LineId;
				if (ItsLine && ItsLine->Consist.Num() > 0) { Draft = ItsLine->Consist; }
				Open(TEXT("depot"), V->DepotId.IsEmpty() ? Model.Depots[0].Id : V->DepotId);
			}
			Bx += W2 + 6.0f;
			// Night 5 (track): turn it round, as in the old games: it brakes, changes ends and runs the other way.
			if (!V->bInDepot)
			{
				const FWbTip T3{ TEXT("Turn around"), FString(), TEXT("It brakes to a stand, changes ends and runs the other way: to its next stop if the track leads there that way, else to the first stop of its line it can reach.") };
				if (IconBtn(MakeId(Win.Id, 135), FWbRect(Bx, By - 1.0f, 28.0f, 28.0f), TEXT("replace"), false, &T3)) { A.Type = EWbAct::TurnTrain; }
				Bx += 28.0f + 6.0f;
			}
		}
		// Its line: another one at any time (a stopped train goes out on it).
		float LineRowExtra = 0.0f;
		TArray<FString> Names;
		int32 At = INDEX_NONE;
		for (int32 i = 0; i < Model.Lines.Num(); ++i) { Names.Add(Model.Lines[i].Name); if (Model.Lines[i].Id == V->LineId) { At = i; } }
		if (Names.Num() > 0)
		{
			float Lw = 0.0f;
			for (const FString& N : Names) { Lw = FMath::Max(Lw, D.TextW(N, FWbFont::W(500, 12.0f))); }
			// Night 5 ("Lynport - Star" was cut): when the line's name does not fit beside the buttons, it gets its own row.
			const float Need = FMath::RoundToFloat(FMath::Min(Lw + 9.0f + 8.0f + 12.0f + 9.0f, 240.0f));
			const bool bOwnRow = Need > X + Wd - 8.0f - Bx;
			Lw = bOwnRow ? Wd - 16.0f : Need;
			const FWbRect Sr(bOwnRow ? X + 8.0f : X + Wd - 8.0f - Lw, bOwnRow ? By + 32.0f : By, Lw, 26.0f);
			if (bOwnRow) { LineRowExtra = 32.0f; }
			if (At == INDEX_NONE) { Names.Insert(TEXT("No line"), 0); At = 0; }
			int32 Pick = At;
			if (Select(MakeId(Win.Id, 133), Sr, Names, Pick) && Pick != At)
			{
				const FString Chosen = Names[Pick];
				for (const FWbVmLine& Other : Model.Lines) { if (Other.Name == Chosen) { A.Type = EWbAct::TrainSetLine; A.B = Other.Id; } }
			}
			if (Hover(Sr)) { Tip(Sr, FWbTip{ TEXT("Its line"), FString(), TEXT("Move it to another line: it heads for that line's next stop.") }); }
		}
		if (A.Type != EWbAct::None) { Act(A); }
		Y += 41.0f + LineRowExtra;
		return Y - Y0;
	}
	// ---- .win-foot ----
	HLine(X, Y, Wd, P->Line);
	{
		float Bx = X + 8.0f;
		const float W1 = BtnWidth(TEXT("Send to depot"), TEXT("depot"));
		const FWbTip T1{ TEXT("Send to depot"), TEXT("D"), TEXT("It finishes its run, then goes for service. Sell or replace it there.") };
		if (Btn(MakeId(Win.Id, 120), FWbRect(Bx, Y + 8.0f, W1, 26.0f), TEXT("Send to depot"), TEXT("depot"), EWbBtn::Default, &T1))
		{
			if (V->bReal) { ShowSnack(TEXT("depot"), 0, TEXT("There is no depot on this railway yet"), FString(), FString(), FString(), 3.0f); }
			else { ShowSnack(TEXT("depot"), 0, V->Name + TEXT(" will go to Millford depot"), FString(), TEXT("Undo"), TEXT("Ctrl+Z")); }
		}
		Bx += W1 + 6.0f;
		const float W2 = BtnWidth(TEXT("Replace"), TEXT("replace"));
		const FWbTip T2{ TEXT("Replace"), FString(), TEXT("Swap for a newer model next time it is serviced.") };
		if (Btn(MakeId(Win.Id, 121), FWbRect(Bx, Y + 8.0f, W2, 26.0f), TEXT("Replace"), TEXT("replace"), EWbBtn::Default, &T2)) { Open(TEXT("catalogue")); }
		const FWbTip T3{ TEXT("More") };
		const FWbRect More(X + Wd - 8.0f - 28.0f, Y + 7.0f, 28.0f, 28.0f);
		if (IconBtn(MakeId(Win.Id, 122), More, TEXT("more"), false, &T3))
		{
			OpenMenu({ TEXT("clone|Buy another like this|Ctrl+D"), TEXT("edit|Rename|F2"), TEXT("replace|Turn around|"), TEXT("-"), TEXT("trash|Sell|!") }, More);
		}
	}
	Y += 41.0f;
	return Y - Y0;
}

// ------------------------------------------------------------------------------------------------ lines (the table)

float FWbUi::BuildLines(FWbWindow& Win, float X, float Y0, float Wd)
{
	float Y = Y0;
	// ---- .winbar: search field, All / Rail / Road, New line ----
	{
		// The row is as high as its tallest control, the segmented control (28); the field and the button (26) centre in it.
		const float By = Y + 7.0f;
		float SegW = 0.0f;
		const float NewW = BtnWidth(TEXT("New line"), TEXT("plus"));
		static const TArray<FString> Modes = { TEXT("All"), TEXT("Rail"), TEXT("Road"), TEXT("Water"), TEXT("Air") };
		const float SegX = X + Wd - 8.0f - NewW - 6.0f;
		// The segmented control is measured first (it sits right of the field).
		float Probe = 6.0f + 2.0f;
		for (int32 i = 0; i < Modes.Num(); ++i) { Probe += FMath::Max(26.0f, 12.0f + D.TextW(Modes[i], FWbFont::W(i == LinesMode ? 600 : 500, 12.0f))); }
		const FWbRect Field(X + 8.0f, By, SegX - Probe - 6.0f - (X + 8.0f), 26.0f);
		D.Fill(Field, P->Well, 4.0f);
		if (Hover(Field)) { D.Fill(Field, P->Hover.MulA(0.5f), 6.0f); }
		Ico(TEXT("why"), Field.X + 7.0f, Field.Y + 6.0f, 14.0f, P->Text3);
		RowText(D, Field.X + 27.0f, Field.Y, 26.0f, TEXT("Find a line"), FWbFont::W(400, 12.0f), P->Text3);
		LinesMode = Seg(MakeId(Win.Id, 200), SegX - Probe, By - 1.0f, Modes, TArray<FString>(), LinesMode, true, &SegW);
		const FWbTip T{ TEXT("New line"), TEXT("Ctrl+L"), TEXT("Click the stops in order on the map. Vehicles are added afterwards.") };
		if (Btn(MakeId(Win.Id, 201), FWbRect(X + Wd - 8.0f - NewW, By, NewW, 26.0f), TEXT("New line"), TEXT("plus"), EWbBtn::Primary, &T))
		{
			if (Model.Line(TEXT("valley"))) { Open(TEXT("line"), TEXT("valley")); }
			else { ShowSnack(TEXT("lines"), 0, TEXT("Lines cannot be drawn in this build yet"), FString(), FString(), FString(), 3.0f); }
		}
		HLine(X, Y + 40.0f, Wd, P->Line);
		Y += 41.0f;
	}
	// ---- .table: Line, Vehicles 58, Load 72, Profit 74, 12 months 72, flag 28 ----
	TArray<const FWbVmLine*> Rows;
	for (const FWbVmLine& L : Model.Lines)
	{
		static const TCHAR* const ModeIds[5] = { TEXT(""), TEXT("rail"), TEXT("road"), TEXT("water"), TEXT("air") };
		if (LinesMode <= 0 || LinesMode > 4 || L.Mode == ModeIds[LinesMode]) { Rows.Add(&L); }
	}
	const int32 SortCol = LinesSortCol;
	const bool bAsc = bLinesSortAsc;
	Rows.Sort([SortCol, bAsc](const FWbVmLine& A, const FWbVmLine& B)
	{
		const bool bLess = SortCol == 0 ? A.Name < B.Name : SortCol == 1 ? A.Vehicles < B.Vehicles : SortCol == 2 ? A.Load < B.Load : A.Profit < B.Profit;
		const bool bMore = SortCol == 0 ? A.Name > B.Name : SortCol == 1 ? A.Vehicles > B.Vehicles : SortCol == 2 ? A.Load > B.Load : A.Profit > B.Profit;
		return bAsc ? bLess : bMore;
	});
	const float ColW[6] = { Wd - 58.0f - 72.0f - 74.0f - 72.0f - 28.0f, 58.0f, 72.0f, 74.0f, 72.0f, 28.0f };
	float ColX[7];
	ColX[0] = X;
	for (int32 i = 0; i < 6; ++i) { ColX[i + 1] = ColX[i] + ColW[i]; }
	// header: 22 high on the well, sortable
	{
		D.Fill(FWbRect(X, Y, Wd, 22.0f), P->Well);
		HLine(X, Y + 21.0f, Wd, P->Line);
		static const TCHAR* Heads[6] = { TEXT("Line"), TEXT("Vehicles"), TEXT("Load"), TEXT("Profit"), TEXT("12 months"), TEXT("") };
		for (int32 i = 0; i < 5; ++i)
		{
			const bool bSortable = i < 4, bSorted = bSortable && i == LinesSortCol;
			const FWbRect R(ColX[i], Y, ColW[i], 21.0f);
			bool bHover = false, bHeld = false;
			if (bSortable && Click(MakeId(Win.Id, 210 + i), R, &bHover, &bHeld))
			{
				if (bSorted) { bLinesSortAsc = !bLinesSortAsc; } else { LinesSortCol = i; bLinesSortAsc = i == 0; }
			}
			if (bHover && i == 2) { Tip(R, FWbTip{ TEXT("Load"), FString(), TEXT("How full the vehicles are on average when they leave a stop.") }); }
			if (bHover && i == 3) { Tip(R, FWbTip{ TEXT("Profit"), FString(), TEXT("Income minus running costs, this year so far.") }); }
			const FWbFont F = FWbFont::W(bSorted ? 600 : 500, 11.0f);
			const FWbCol Ink = bHeld ? P->AccentText : (bSorted || bHover) ? P->Text : P->Text2;
			const float PadL = i == 0 ? 10.0f : 6.0f, PadR = 6.0f;
			const float Tw = D.TextW(Heads[i], F);
			const float Chev = bSortable ? 14.0f : 0.0f;    // the chevron keeps its room in every sortable header
			// Right-aligned; a header wider than its column starts at the column's left padding (as the table cell does).
			const float Tx = i == 0 ? R.X + PadL : FMath::Max(R.X + PadL, R.R() - PadR - Chev - Tw);
			RowText(D, Tx, Y, 21.0f, Heads[i], F, Ink);
			if (bSorted) { Ico(bLinesSortAsc ? TEXT("chevron_down") : TEXT("chevron_down"), Tx + Tw + 2.0f, Y + 5.0f, 12.0f, P->AccentText); }
		}
		Y += 22.0f;
	}
	int64 SumProfit = 0;
	int32 SumVehicles = 0;
	float SumLoad = 0.0f;
	bool bAllKnown = true;
	const FString Dash = TEXT("\u2014");
	for (int32 r = 0; r < Rows.Num(); ++r)
	{
		const FWbVmLine& L = *Rows[r];
		SumProfit += L.Profit; SumVehicles += L.Vehicles; SumLoad += L.Load;
		bAllKnown &= L.bFiguresKnown;
		const FWbRect R(X, Y, Wd, 24.0f);
		bool bHover = false, bHeld = false;
		if (Click(MakeId(Win.Id, 300 + r), R, &bHover, &bHeld)) { Open(TEXT("line"), L.Id); }
		bool bOpen = false;
		for (const FWbWindow& O : Windows) { bOpen |= O.Kind == TEXT("line") && O.Key == L.Id && !O.bClosing; }
		if (bOpen) { D.Fill(R, P->Select); D.Fill(FWbRect(X, Y, 2.0f, 24.0f), P->Accent); }
		else if (bHover) { D.Fill(R, bHeld ? P->Hover : P->Raise); }
		if (r + 1 < Rows.Num()) { HLine(X, Y + 23.0f, Wd, P->Line); }
		const float Rh = 23.0f;
		Code(X + 10.0f, Y + (Rh - 14.0f) * 0.5f, L);
		RowText(D, X + 10.0f + 18.0f + 7.0f, Y, Rh, L.Name, FWbFont::W(500, 13.0f), P->Text);
		if (!L.Cargo.IsEmpty()) { Ico(L.Cargo, ColX[1] - 6.0f - 14.0f, Y + (Rh - 14.0f) * 0.5f, 14.0f, P->Text3); }
		const FWbFont Cell = FWbFont::W(400, 12.0f);
		RowTextRight(D, ColX[2] - 6.0f, Y, Rh, FString::FromInt(L.Vehicles), Cell, P->Text);
		if (L.bFiguresKnown)
		{
			RowTextRight(D, ColX[3] - 6.0f, Y, Rh, WbFmt::Pct(L.Load), Cell, P->Text);
			// The cell is 60 wide for a 26 px bar, a 6 px gap and a 30 px figure: the bar keeps its place at the cell's left.
			Bar(FWbRect(ColX[2] + 6.0f, Y + (Rh - 4.0f) * 0.5f, 26.0f, 4.0f), L.Load, L.Load < 50.0f ? 4 : 0);
			RowTextRight(D, ColX[4] - 6.0f, Y, Rh, WbFmt::Compact(L.Profit, true), Cell, L.Profit > 0 ? P->Pos : L.Profit < 0 ? P->Neg : P->Text);
			Spark(ColX[5] - 6.0f - 56.0f, Y + (Rh - 16.0f) * 0.5f, L.Trend, L.Profit < 0 ? 2 : 0, true);
		}
		else
		{
			// The simulation keeps no loads or accounts yet: a dash, never a made-up figure.
			RowTextRight(D, ColX[3] - 6.0f, Y, Rh, Dash, Cell, P->Text3);
			RowTextRight(D, ColX[4] - 6.0f, Y, Rh, Dash, Cell, P->Text3);
			RowTextRight(D, ColX[5] - 6.0f, Y, Rh, Dash, Cell, P->Text3);
		}
		if (!L.Issue.IsEmpty())
		{
			const FWbRect Flag(ColX[5] + 3.0f, Y + (Rh - 14.0f) * 0.5f, 14.0f, 14.0f);
			Ico(TEXT("warning"), Flag.X, Flag.Y, 14.0f, P->Warn);
			if (Hover(Flag.Inset(-4.0f))) { Tip(Flag, FWbTip{ TEXT("Needs attention"), FString(), L.Issue }); }
		}
		Y += 24.0f;
	}
	// footer: totals
	{
		D.Fill(FWbRect(X, Y, Wd, 24.0f), P->Well);
		HLine(X, Y, Wd, P->LineStrong);
		const FWbFont F = FWbFont::W(600, 12.0f);
		RowText(D, X + 10.0f, Y + 1.0f, 23.0f, FString::Printf(TEXT("%d lines"), Rows.Num()), F, P->Text);
		RowTextRight(D, ColX[2] - 6.0f, Y + 1.0f, 23.0f, WbFmt::Int(SumVehicles), F, P->Text);
		RowTextRight(D, ColX[3] - 6.0f, Y + 1.0f, 23.0f, bAllKnown ? WbFmt::Pct(Rows.Num() > 0 ? SumLoad / Rows.Num() : 0.0f) : Dash, F, bAllKnown ? P->Text : P->Text3);
		RowTextRight(D, ColX[4] - 6.0f, Y + 1.0f, 23.0f, bAllKnown ? WbFmt::Compact(SumProfit, true) : Dash, F, bAllKnown ? P->Pos : P->Text3);
		Y += 24.0f;
	}
	return Y - Y0;
}

// ------------------------------------------------------------------------------------------------ line editor (summary)

float FWbUi::BuildLine(FWbWindow& Win, float X, float Y0, float Wd)
{
	const FWbVmLine* L = Model.Line(Win.Key);
	if (!L) { return 20.0f; }
	float Y = Y0 + 8.0f;
	const float Lx = X + 10.0f, Rr = X + Wd - 10.0f;
	D.Text(Lx, Y + 14.0f, TEXT("Stops"), FWbFont::W(600, 11.0f, 0.01f), P->Text2);
	if (L->Headway > 0) { RowTextRight(D, Rr, Y, 20.0f, FString::Printf(TEXT("every %d days"), L->Headway), FWbFont::W(500, 11.0f, 0.01f), P->Text3); }
	Y += 22.0f;
	const FWbCol Lc = Theme.Line(L->Colour);
	for (int32 i = 0; i < L->Stops.Num(); ++i)
	{
		if (i > 0) { HLine(Lx, Y, Wd - 20.0f, P->Line); }
		D.Fill(FWbRect(Lx + 2.0f, Y + 7.0f, 16.0f, 16.0f), Lc, 8.0f);
		const FString Num = FString::FromInt(i + 1);
		D.Text(Lx + 2.0f + (16.0f - D.TextW(Num, FWbFont::Tight(10.0f))) * 0.5f, Y + 7.0f + 12.0f, Num, FWbFont::Tight(10.0f), FWbCol(1, 1, 1, 1));
		RowText(D, Lx + 26.0f, Y, 30.0f, L->Stops[i], FWbFont::W(500, 13.0f), P->Text);
		RowTextRight(D, Rr, Y, 30.0f, L->StopNotes.IsValidIndex(i) ? *L->StopNotes[i] : i == 0 ? TEXT("Wait until full, at most 10 days") : TEXT("Load what is there and go"), FWbFont::W(400, 11.0f), P->Text2);
		Y += 30.0f;
	}
	Y += 8.0f;
	HLine(X, Y, Wd, P->Line);
	Y += 9.0f;
	{
		struct FKv { const TCHAR* K; FString V; FWbCol C; };
		const FString Dash = TEXT("\u2014");
		const FKv Rows[3] = { { TEXT("Vehicles"), FString::FromInt(L->Vehicles), P->Text }, { TEXT("Load"), L->bFiguresKnown ? WbFmt::Pct(L->Load) : Dash, L->bFiguresKnown ? P->Text : P->Text3 },
			{ TEXT("Profit this year"), L->bFiguresKnown ? WbFmt::Money(L->Profit, true) : Dash, !L->bFiguresKnown ? P->Text3 : L->Profit < 0 ? P->Neg : P->Pos } };
		for (const FKv& R : Rows)
		{
			D.Text(Lx, FWbDraw::Baseline(Y, 22.0f, 13.0f), R.K, FWbFont::W(400, 13.0f), P->Text2);
			RowTextRight(D, Rr, Y, 22.0f, R.V, FWbFont::W(500, 13.0f), R.C, 22.0f);
			Y += 22.0f;
		}
	}
	if (!L->Issue.IsEmpty())
	{
		Y += 8.0f;
		D.Fill(FWbRect(X, Y, Wd, 30.0f), P->Warn.Wash(0.13f));
		D.Fill(FWbRect(X, Y, 2.0f, 30.0f), P->Warn);
		Ico(TEXT("warning"), X + 10.0f, Y + 7.0f, 16.0f, P->Warn);
		RowText(D, X + 34.0f, Y, 30.0f, L->Issue, FWbFont::W(400, 12.0f), P->Text);
		Y += 30.0f;
	}
	else { Y += 8.0f; }
	HLine(X, Y, Wd, P->Line);
	const float W1 = BtnWidth(TEXT("Add a vehicle"), TEXT("plus"));
	if (Btn(MakeId(Win.Id, 400), FWbRect(X + Wd - 8.0f - W1, Y + 7.0f, W1, 26.0f), TEXT("Add a vehicle"), TEXT("plus"), EWbBtn::Primary)) { Open(TEXT("catalogue")); }
	Y += 39.0f;
	return Y - Y0;
}

// ------------------------------------------------------------------------------------------------ station

float FWbUi::BuildStationReal(FWbWindow& Win, const FWbVmStation& S, float X, float Y0, float Wd)
{
	// What the simulation knows of a station: which trains stand at it now and which lines call. It keeps no
	// waiting cargo and no ratings yet, so the window shows none (the prototype's are in the showcase).
	float Y = Y0 + 8.0f;
	const float L = X + 10.0f, Inner = Wd - 20.0f, Rr = L + Inner;
	const FWbFont Head = FWbFont::W(600, 11.0f, 0.01f), Small = FWbFont::W(400, 12.0f);
	if (S.Parts.Num() > 0)
	{
		// ---- night 3: what the station is made of, a chip each kind (platforms, stops, bays, quays, the airport) ----
		D.Text(L, Y + 14.0f, TEXT("Made of"), Head, P->Text2);
		Y += 22.0f;
		struct FPartName { uint8 Kind; const TCHAR* Icon; const TCHAR* One; const TCHAR* Many; const TCHAR* Desc; };
		static const FPartName Names[] = {
			{ 0, TEXT("station"), TEXT("platform"), TEXT("platforms"), TEXT("Trains stop here. The houses within 12 tiles use the station.") },
			{ 1, TEXT("bus_stop_b"), TEXT("bus stop"), TEXT("bus stops"), TEXT("Buses stop on the road here, for passengers and mail. Its reach is 8 tiles.") },
			{ 2, TEXT("lorry_bay_b"), TEXT("lorry stop"), TEXT("lorry stops"), TEXT("Lorries stop on the road here for freight and mail. Its reach is 8 tiles.") },
			{ 3, TEXT("bus_stop_b"), TEXT("bus bay"), TEXT("bus bays"), TEXT("Buses pull in off the road here. Its reach is 8 tiles.") },
			{ 4, TEXT("lorry_bay_b"), TEXT("lorry bay"), TEXT("lorry bays"), TEXT("Lorries load off the road here. Its reach is 8 tiles.") },
			{ 5, TEXT("dock"), TEXT("quay"), TEXT("quays"), TEXT("Ships load and unload here. Its reach is 8 tiles.") },
			{ 6, TEXT("airport"), TEXT("airport"), TEXT("airports"), TEXT("Aircraft land, load and take off here.") } };
		float Cx = L;
		auto Chip = [&](const FPartName& Pn, int32 Count, int32 Idx)
		{
			const FString Text = FString::Printf(TEXT("%d %s"), Count, Count == 1 ? Pn.One : Pn.Many);
			const float Cw = 8.0f + 16.0f + 6.0f + D.TextW(Text, Small) + 10.0f;
			if (Cx + Cw > Rr) { Cx = L; Y += 28.0f; }
			const FWbRect C(Cx, Y, Cw, 24.0f);
			D.Fill(C, P->Raise, 12.0f);

			Ico(IconOr(Pn.Icon, TEXT("station")), C.X + 8.0f, C.Y + 4.0f, 16.0f, P->Text2);
			RowText(D, C.X + 30.0f, C.Y, 24.0f, Text, Small, P->Text);
			if (Hover(C)) { Tip(C, FWbTip{ Text, FString(), Pn.Desc, FString(), 1 }); }
			Mark(FString::Printf(TEXT("part:%d"), Idx), C);
			Cx += Cw + 6.0f;
		};
		if (S.Platforms > 0) { Chip(Names[0], S.Platforms, 0); }
		for (const TPair<uint8, int32>& Pt : S.Parts) { if (Pt.Key < UE_ARRAY_COUNT(Names)) { Chip(Names[Pt.Key], Pt.Value, Pt.Key); } }
		Y += 24.0f + 10.0f;
		HLine(X, Y, Wd, P->Line);
		Y += 1.0f + 8.0f;
	}
	if (S.Cargo.Num() > 0)
	{
		// ---- what waits here, how the service is rated, what last month brought ----
		D.Text(L, Y + 14.0f, TEXT("Waiting, and how the service is rated"), Head, P->Text2);
		D.Text(Rr, Y + 14.0f, TEXT("rating"), FWbFont::W(500, 11.0f, 0.01f), P->Text3, 1.0f);
		Y += 22.0f;
		for (int32 i = 0; i < S.Cargo.Num(); ++i)
		{
			const FWbVmStationCargo& C = S.Cargo[i];
			if (i > 0) { HLine(L, Y, Inner, P->Line); Y += 1.0f; }
			Y += 3.0f;
			const FWbCol Ink = C.bActive ? P->Text : P->Text3;
			Ico(C.Cargo, L, Y + 3.0f, 20.0f, C.bActive ? P->Text2 : P->Text3);
			float Tx = L + 28.0f + RowText(D, L + 28.0f, Y, 26.0f, C.Name, FWbFont::W(600, 13.0f), Ink) + 10.0f;
			if (C.bActive)
			{
				Tx += RowText(D, Tx, Y, 26.0f, WbFmt::Int(C.Waiting) + (C.Unit == TEXT("tonne") ? TEXT(" t") : TEXT("")), FWbFont::W(500, 13.0f), P->Text) + 5.0f;
				RowText(D, Tx, Y, 26.0f, TEXT("waiting"), FWbFont::W(400, 11.0f), P->Text3);
				const float PctR = Rr, BarX = PctR - 34.0f - 8.0f - 64.0f;
				Bar(FWbRect(BarX, Y + 11.0f, 64.0f, 4.0f), float(C.Rating), C.Rating < 50 ? 3 : C.Rating < 70 ? 4 : 2);
				RowTextRight(D, PctR, Y, 26.0f, WbFmt::Pct(float(C.Rating)), FWbFont::W(600, 13.0f), P->Text);
				if (Hover(FWbRect(BarX, Y, Rr - BarX, 26.0f))) { Tip(FWbRect(BarX, Y, Rr - BarX, 26.0f), FWbTip{ TEXT("Rating"), FString(), TEXT("Rises when trains call often, leave room on the platform and are quick. A better rating brings more people to the station.") }); }
			}
			else { RowTextRight(D, Rr, Y, 26.0f, TEXT("no train calls for this yet"), FWbFont::W(400, 11.0f), P->Text3); }
			Y += 26.0f;
			// second line: is it accepted here, and last month's traffic
			// Goods are taken where an industry or enough shops stand near; passengers and mail by the houses.
			const bool bGoods = C.Cargo != TEXT("passengers") && C.Cargo != TEXT("mail");
			const FString Accept = C.bAccepted ? FString(TEXT("Deliveries here are paid")) : bGoods ? FString::Printf(TEXT("Not taken here: nothing near uses it (%d of 100)"), C.AcceptPoints) : FString::Printf(TEXT("Not accepted here: too few buildings near (%d of 100)"), C.AcceptPoints);
			RowText(D, L + 28.0f, Y - 4.0f, 18.0f, Accept, FWbFont::W(400, 11.0f), C.bAccepted ? P->Text2 : P->Warn);
			if (C.LoadedLast + C.DeliveredLast + C.LostLast > 0)
			{
				RowTextRight(D, Rr, Y - 4.0f, 18.0f, FString::Printf(TEXT("last month: %d out, %d in%s"), C.LoadedLast, C.DeliveredLast, C.LostLast > 0 ? *FString::Printf(TEXT(", %d gave up"), C.LostLast) : TEXT("")), FWbFont::W(400, 11.0f), P->Text3);
			}
			Y += 16.0f + 3.0f;
			// Night 3: where it is going and where it next gets off, the largest groups first; the sentence on hover.
			for (int32 g = 0; g < C.Groups.Num(); ++g)
			{
				const FWbVmWaitGroup& Gv = C.Groups[g];
				const FWbRect Gr(L + 24.0f, Y - 2.0f, Inner - 24.0f, 18.0f);
				Ico(Gv.bStuck ? TEXT("warning") : IconOr(TEXT("next_hop"), TEXT("arrow_right")), L + 28.0f, Y, 14.0f, Gv.bStuck ? P->Warn : P->Text3);
				const float GTx = L + 48.0f + RowText(D, L + 48.0f, Y - 2.0f, 18.0f, FString::Printf(TEXT("%s for %s"), *WbFmt::Int(Gv.Amount), Gv.To.IsEmpty() ? TEXT("anywhere") : *Gv.To), FWbFont::W(500, 11.0f), Gv.bStuck ? P->Warn : P->Text);
				const FString Via = Gv.bStuck ? FString(TEXT("cannot get there")) : Gv.Next.IsEmpty() || Gv.Next == Gv.To ? FString() : TEXT("change at ") + Gv.Next;
				if (!Via.IsEmpty()) { RowText(D, GTx + 8.0f, Y - 2.0f, 18.0f, Via, FWbFont::W(400, 11.0f), Gv.bStuck ? P->Warn : P->Text2); }
				if (Hover(Gr) && !Gv.Why.IsEmpty()) { Tip(Gr, FWbTip{ Gv.bStuck ? TEXT("Why can't they get there?") : TEXT("Where they go"), FString(), Gv.Why, FString(), 1 }); }
				Mark(FString::Printf(TEXT("group:%s:%d"), *C.Cargo, g), Gr);
				Y += 18.0f;
			}
			if (C.TransferredLast > 0) { RowText(D, L + 28.0f, Y - 2.0f, 18.0f, FString::Printf(TEXT("%s changed trains here last month"), *WbFmt::Int(C.TransferredLast)), FWbFont::W(400, 11.0f), P->Text3); Y += 18.0f; }
			if (C.Groups.Num() > 0 || C.TransferredLast > 0) { Y += 3.0f; }
		}
		Y += 6.0f;
		HLine(X, Y, Wd, P->Line);
		Y += 1.0f + 8.0f;
	}
	D.Text(L, Y + 14.0f, TEXT("At the platforms now"), Head, P->Text2);
	Y += 22.0f;
	int32 Row = 0;
	for (const FString& Id : S.AtPlatform)
	{
		const FWbVmVehicle* V = Model.Vehicle(Id);
		if (!V) { continue; }
		const FWbRect R(X, Y, Wd, 26.0f);
		bool bHover = false, bHeld = false;
		if (Click(MakeId(Win.Id, 600 + Row), R, &bHover, &bHeld)) { Open(TEXT("vehicle"), V->Id); }
		if (bHover) { D.Fill(R, bHeld ? P->Hover : P->Raise); }
		Ico(StateIcon(V->State), L, Y + 5.0f, 16.0f, StateColour(V->State));
		float Tx = L + 24.0f;
		Tx += RowText(D, Tx, Y, 26.0f, V->Name, FWbFont::W(500, 13.0f), P->Text) + 8.0f;
		if (const FWbVmLine* Ln = Model.Line(V->LineId)) { Pill(MakeId(Win.Id, 620 + Row), Tx, Y + 5.0f, *Ln, false); }
		RowTextRight(D, Rr, Y, 26.0f, V->Model, Small, P->Text2);
		Y += 26.0f;
		++Row;
	}
	if (Row == 0)
	{
		RowText(D, L, Y, 24.0f, TEXT("No train is standing here."), Small, P->Text3);
		Y += 24.0f;
	}
	Y += 8.0f;
	HLine(X, Y, Wd, P->Line);
	Y += 1.0f + 8.0f;
	D.Text(L, Y + 14.0f, TEXT("Lines that call here"), Head, P->Text2);
	Y += 22.0f;
	{
		float Px = L;
		int32 Count = 0;
		for (const FString& Id : S.Lines)
		{
			if (const FWbVmLine* Ln = Model.Line(Id))
			{
				if (Pill(MakeId(Win.Id, 520 + Count++), Px, Y, *Ln, true)) { Open(TEXT("line"), Id); }
				Px += PillWidth(Ln->Name) + 4.0f;
			}
		}
		if (Count == 0) { RowText(D, L, Y - 2.0f, 20.0f, TEXT("No line calls here."), Small, P->Text3); }
	}
	Y += 16.0f + 10.0f;
	return Y - Y0;
}

float FWbUi::BuildTown(FWbWindow& Win, float X, float Y0, float Wd)
{
	// What the simulation knows of a town: the map's name and the buildings that stand in the village.
	// It keeps no people, no growth and no council yet, so none are shown.
	const FWbVmTown* T = Model.Town(Win.Key);
	if (!T) { return 20.0f; }
	float Y = Y0 + 8.0f;
	const float L = X + 10.0f, Inner = Wd - 20.0f, Rr = L + Inner;
	const FWbFont Head = FWbFont::W(600, 11.0f, 0.01f), Body = FWbFont::W(400, 13.0f);
	if (T->bReal)
	{
		// A town of the simulation: its people, and how much of what they offered the railway carried.
		D.Text(L, FWbDraw::Baseline(Y, 16.0f, 11.0f), TEXT("Population"), FWbFont::W(500, 11.0f), P->Text2);
		D.Text(L, FWbDraw::Baseline(Y + 16.0f, 30.0f, 24.0f), WbFmt::Int(T->Population), FWbFont::W(600, 24.0f), P->Text);
		RowTextRight(D, Rr, Y + 20.0f, 20.0f, FString::Printf(TEXT("%d houses"), T->Houses), FWbFont::W(400, 12.0f), P->Text2);
		Y += 46.0f + 8.0f;
		HLine(X, Y, Wd, P->Line);
		Y += 1.0f + 8.0f;
		D.Text(L, Y + 14.0f, TEXT("Carried by the railway"), Head, P->Text2);
		RowTextRight(D, Rr, Y, 20.0f, TEXT("last month"), FWbFont::W(500, 11.0f, 0.01f), P->Text3);
		Y += 22.0f;
		struct FRow { const TCHAR* Icon; const TCHAR* Name; int32 Carried, Offered, CarriedNow, OfferedNow; };
		const FRow Rows[2] = { { TEXT("passengers"), TEXT("Passengers"), T->PaxCarriedLast, T->PaxOfferedLast, T->PaxCarried, T->PaxOffered }, { TEXT("mail"), TEXT("Mail"), T->MailCarriedLast, T->MailOfferedLast, T->MailCarried, T->MailOffered } };
		for (int32 i = 0; i < 2; ++i)
		{
			const FRow& R = Rows[i];
			if (i > 0) { HLine(L, Y, Inner, P->Line); }
			Ico(R.Icon, L, Y + 5.0f, 16.0f, P->Text2);
			RowText(D, L + 24.0f, Y, 26.0f, R.Name, FWbFont::W(500, 13.0f), P->Text);
			// last month when there was one, else this month so far
			const bool bLast = R.Offered > 0;
			const int32 Carried = bLast ? R.Carried : R.CarriedNow, Offered = bLast ? R.Offered : R.OfferedNow;
			const float Share = Offered > 0 ? 100.0f * float(Carried) / float(Offered) : 0.0f;
			Bar(FWbRect(Rr - 150.0f, Y + 11.0f, 60.0f, 4.0f), Share, Share < 30.0f ? 4 : 2);
			RowTextRight(D, Rr, Y, 26.0f, Offered > 0 ? FString::Printf(TEXT("%s of %s%s"), *WbFmt::Int(Carried), *WbFmt::Int(Offered), bLast ? TEXT("") : TEXT(" so far")) : FString(TEXT("\u2014")), FWbFont::W(400, 12.0f), Offered > 0 ? P->Text : P->Text3);
			Y += 26.0f;
		}
		if (!T->bVisited)
		{
			Y += 2.0f;
			RowText(D, L, Y, 20.0f, TEXT("No train has called here yet."), FWbFont::W(400, 12.0f), P->Text3);
			Y += 20.0f;
		}
		{
			// Where its people want to go (night 3, docs/core/api.md 19.3 TownStatus::destinations): the top places by how
			// many would travel, and how many your lines carried; the dot is the demand overlay's colour for it.
			if (Now - FlowsAt > 2.0) { RefreshDemandStandIn(); FlowsAt = Now; }
			TArray<const FWbVmFlow*> Mine;
			for (const FWbVmFlow& F : Flows) { if (F.From == T->Id && F.Cargo == TEXT("passengers")) { Mine.Add(&F); } }
			Mine.Sort([](const FWbVmFlow& A, const FWbVmFlow& B) { return A.Potential > B.Potential; });
			if (Mine.Num() > 0)
			{
				Y += 8.0f;
				HLine(X, Y, Wd, P->Line);
				Y += 1.0f + 8.0f;
				D.Text(L, Y + 14.0f, TEXT("Where people want to go"), Head, P->Text2);
				RowTextRight(D, Rr, Y, 20.0f, TEXT("a month · carried"), FWbFont::W(500, 11.0f, 0.01f), P->Text3);
				Y += 22.0f;
				for (int32 i = 0; i < Mine.Num() && i < 6; ++i)
				{
					const FWbVmFlow& F = *Mine[i];
					const FWbRect R(X, Y, Wd, 26.0f);
					bool bHover = false, bHeld = false;
					if (Click(MakeId(Win.Id, 800 + i), R, &bHover, &bHeld)) { Open(TEXT("town"), F.To); }
					if (bHover) { D.Fill(R, bHeld ? P->Hover : P->Raise); Tip(R, FWbTip{ F.FromName + TEXT(" \u2192 ") + F.ToName, FString(), F.Why + TEXT(" Click to open ") + F.ToName + TEXT("."), FString(), 1 }); }
					const FWbCol Dot = F.State == 2 ? P->Warn : F.State == 1 ? P->Accent : P->Text3;
					D.Fill(FWbRect(L + 4.0f, Y + 10.0f, 7.0f, 7.0f), Dot, 3.5f);
					RowText(D, L + 20.0f, Y, 26.0f, F.ToName, FWbFont::W(500, 13.0f), P->Text);
					const FString Fig = FString::Printf(TEXT("%s · %s"), *WbFmt::Int(F.Potential), F.State == 1 ? *WbFmt::Int(F.CarriedLast) : TEXT("none"));
					RowTextRight(D, Rr, Y, 26.0f, Fig, FWbFont::W(400, 12.0f), F.State == 1 ? P->Text : P->Text2);
					Y += 26.0f;
				}
			}
		}
		if (T->Stations.Num() > 0)
		{
			Y += 8.0f;
			HLine(X, Y, Wd, P->Line);
			Y += 1.0f + 8.0f;
			D.Text(L, Y + 14.0f, T->Stations.Num() == 1 ? TEXT("Station") : TEXT("Stations"), Head, P->Text2);
			Y += 22.0f;
			for (int32 i = 0; i < T->Stations.Num(); ++i)
			{
				const FWbVmStation* S = Model.RealStation(T->Stations[i]);
				if (!S) { continue; }
				const FWbRect R(X, Y, Wd, 26.0f);
				bool bHover = false, bHeld = false;
				if (Click(MakeId(Win.Id, 700 + i), R, &bHover, &bHeld)) { Open(TEXT("station"), S->Id); }
				if (bHover) { D.Fill(R, bHeld ? P->Hover : P->Raise); }
				Ico(TEXT("station"), L, Y + 5.0f, 16.0f, P->Text2);
				RowText(D, L + 24.0f, Y, 26.0f, S->Name, FWbFont::W(500, 13.0f), P->Text);
				RowTextRight(D, Rr, Y, 26.0f, FString::Printf(TEXT("%d %s"), S->Lines.Num(), S->Lines.Num() == 1 ? TEXT("line") : TEXT("lines")), FWbFont::W(400, 12.0f), P->Text2);
				Y += 26.0f;
			}
		}
		Y += 8.0f;
		return Y - Y0;
	}
	D.Text(L, Y + 14.0f, TEXT("Buildings"), Head, P->Text2);
	RowTextRight(D, Rr, Y, 20.0f, WbFmt::Int(T->Buildings), FWbFont::W(500, 11.0f, 0.01f), P->Text3);
	Y += 22.0f;
	for (int32 i = 0; i < T->Kinds.Num(); ++i)
	{
		if (i > 0) { HLine(L, Y, Inner, P->Line); }
		const float Top = i > 0 ? 1.0f : 0.0f;
		RowText(D, L, Y + Top, 24.0f - Top, T->Kinds[i].Key, Body, P->Text);
		RowTextRight(D, Rr, Y + Top, 24.0f - Top, WbFmt::Int(T->Kinds[i].Value), FWbFont::W(500, 13.0f), P->Text);
		Y += 24.0f;
	}
	if (const FWbVmStation* S = Model.RealStation(T->StationId))
	{
		Y += 8.0f;
		HLine(X, Y, Wd, P->Line);
		Y += 1.0f + 8.0f;
		D.Text(L, Y + 14.0f, TEXT("Station"), Head, P->Text2);
		Y += 22.0f;
		const FWbRect R(X, Y, Wd, 26.0f);
		bool bHover = false, bHeld = false;
		if (Click(MakeId(Win.Id, 700), R, &bHover, &bHeld)) { Open(TEXT("station"), S->Id); }
		if (bHover) { D.Fill(R, bHeld ? P->Hover : P->Raise); }
		Ico(TEXT("station"), L, Y + 5.0f, 16.0f, P->Text2);
		RowText(D, L + 24.0f, Y, 26.0f, S->Name, FWbFont::W(500, 13.0f), P->Text);
		RowTextRight(D, Rr, Y, 26.0f, FString::Printf(TEXT("%d %s"), S->Lines.Num(), S->Lines.Num() == 1 ? TEXT("line") : TEXT("lines")), FWbFont::W(400, 12.0f), P->Text2);
		Y += 26.0f;
	}
	Y += 8.0f;
	return Y - Y0;
}

float FWbUi::BuildStation(FWbWindow& Win, float X, float Y0, float Wd)
{
	if (!bDemo)
	{
		if (const FWbVmStation* Real = Model.RealStation(Win.Key)) { return BuildStationReal(Win, *Real, X, Y0, Wd); }
	}
	const FWbVmStation& S = Model.Station;
	float Y = Y0;
	const float L = X + 10.0f, Inner = Wd - 20.0f, Rr = L + Inner;
	const FWbFont Head = FWbFont::W(600, 11.0f, 0.01f);
	// ---- .notice: the thing in this window needs attention ----
	{
		const FString Text = TEXT("Passengers are waiting too long: the rating fell from 78% to 64% this year.");
		const float Bw = BtnWidth(TEXT("Why?"), TEXT("why"), nullptr, 0);
		const FWbFont F = FWbFont::W(400, 12.0f);
		const TArray<FString> Lines2 = Wrap(D, Text, F, Wd - 10.0f - 16.0f - 8.0f - 8.0f - Bw - 8.0f);
		const float Ht = FMath::Max(30.0f, 16.0f * Lines2.Num() + 8.0f) + 1.0f;
		D.Fill(FWbRect(X, Y, Wd, Ht - 1.0f), P->Warn.Wash(0.13f));
		D.Fill(FWbRect(X, Y, 2.0f, Ht - 1.0f), P->Warn);
		HLine(X, Y + Ht - 1.0f, Wd, P->Line);
		Ico(TEXT("warning"), L, Y + (Ht - 1.0f - 16.0f) * 0.5f, 16.0f, P->Warn);
		for (int32 i = 0; i < Lines2.Num(); ++i) { D.Text(L + 24.0f, FWbDraw::Baseline(Y + 4.0f + 16.0f * i, 16.0f, 12.0f), Lines2[i], F, P->Text); }
		const FWbRect B(X + Wd - 8.0f - Bw, Y + (Ht - 1.0f - 22.0f) * 0.5f, Bw, 22.0f);
		if (Btn(MakeId(Win.Id, 500), B, TEXT("Why?"), TEXT("why"), EWbBtn::Default, nullptr, nullptr, 0)) { ShowWhy(TEXT("station"), &B); }
		Y += Ht;
	}
	// ---- waiting cargo and ratings ----
	Y += 8.0f;
	D.Text(L, Y + 14.0f, TEXT("Waiting cargo and how people rate the service"), Head, P->Text2);
	{
		const FWbFont F = FWbFont::W(500, 11.0f, 0.01f);
		D.Text(Rr, Y + 14.0f, TEXT("rating"), F, P->Text3, 1.0f);
	}
	Y += 22.0f;
	for (int32 i = 0; i < S.Cargo.Num(); ++i)
	{
		const FWbVmStationCargo& C = S.Cargo[i];
		const bool bOff = C.Rating < 0;
		if (i > 0) { HLine(L, Y, Inner, P->Line); Y += 1.0f; }
		Y += 3.0f;
		// One flex row: icon 20, name 86, amount 74, "waiting", (grow), bar 64, rating 34, trend 16; gaps of 8.
		// What does not fit is taken from the name, the amount and the rating in proportion (flex-shrink).
		const float WaitW = bOff ? 0.0f : D.TextW(TEXT("waiting"), FWbFont::W(400, 11.0f));
		const float Fixed = 20.0f + 8.0f + 86.0f + 8.0f + 74.0f + 8.0f + WaitW + 8.0f + 8.0f + (bOff ? 0.0f : 64.0f + 8.0f + 34.0f + 8.0f + 16.0f);
		const float Shrink = (!bOff && Fixed > Inner) ? (Fixed - Inner) / (86.0f + 74.0f + 34.0f) : 0.0f;
		const float NameW = 86.0f * (1.0f - Shrink), NumW = 74.0f * (1.0f - Shrink), PctW = 34.0f * (1.0f - Shrink);
		const FWbCol Ink = bOff ? P->Text3 : P->Text;
		Ico(C.Cargo, L, Y + 3.0f, 20.0f, bOff ? P->Text3 : P->Text2);
		RowText(D, L + 28.0f, Y, 26.0f, C.Name, FWbFont::W(600, 13.0f), Ink);
		const float NumR = L + 28.0f + NameW + 8.0f + NumW;
		RowTextRight(D, NumR, Y, 26.0f, bOff ? FString(TEXT("none")) : WbFmt::Int(C.Waiting) + (C.Unit.IsEmpty() ? FString() : TEXT(" ") + C.Unit), FWbFont::W(400, 13.0f), Ink);
		if (bOff)
		{
			const FWbFont F = FWbFont::W(400, 11.0f);
			D.Text(Rr, FWbDraw::Baseline(Y + 5.0f, 16.0f, 11.0f), TEXT("No line carries this yet"), F, P->Text3, 1.0f);
		}
		else
		{
			RowText(D, NumR + 8.0f, Y, 26.0f, TEXT("waiting"), FWbFont::W(400, 11.0f), P->Text3);
			const float IconX = Rr - 16.0f, PctR = IconX - 8.0f, BarX = PctR - PctW - 8.0f - 64.0f;
			const FWbRect BarR(BarX, Y + 11.0f, 64.0f, 4.0f);
			Bar(BarR, float(C.Rating), C.Rating < 50 ? 3 : C.Rating < 70 ? 4 : 2);
			if (C.Was >= 0) { D.Fill(FWbRect(BarX + 64.0f * float(C.Was) / 100.0f, Y + 10.0f, 1.0f, 6.0f), P->Text.MulA(0.6f)); }
			RowTextRight(D, PctR, Y, 26.0f, WbFmt::Pct(float(C.Rating)), FWbFont::W(600, 13.0f), P->Text);
			const bool bDown = C.Was >= 0 && C.Rating < C.Was;
			Ico(bDown ? TEXT("rating_down") : TEXT("rating_up"), IconX, Y + 5.0f, 16.0f, bDown ? P->Neg : P->Pos);
		}
		Y += 26.0f;
		if (C.Causes.Num() > 0)
		{
			// .fold: "What moves this rating", open for the first cargo
			const uint32 FoldId = MakeId(Win.Id, 540 + i);
			const FWbRect FoldR(X, Y, Wd, 22.0f);
			bool bHover = false, bHeld = false;
			float* State = Anims.Find(FoldId);
			if (!State) { State = &Anims.Add(FoldId, i == 0 ? 1.0f : 0.0f); }
			if (Click(MakeId(FoldId, 7), FoldR, &bHover, &bHeld)) { *State = *State > 0.5f ? 0.0f : 1.0f; }
			const bool bOpen = *State > 0.5f;
			if (bHover) { D.Fill(FoldR, bHeld ? P->Hover : P->Raise); }
			Ico(bOpen ? TEXT("chevron_down") : TEXT("chevron_right"), L + 26.0f, Y + 4.0f, 14.0f, bHover ? P->Text : P->Text2);
			D.Text(L + 46.0f, Y + 15.0f, TEXT("What moves this rating"), FWbFont::W(500, 11.0f), bHover ? P->Text : P->Text2);
			Y += 22.0f;
			if (bOpen)
			{
				for (const TPair<FString, int32>& Cause : C.Causes)
				{
					const FString Pts = FString(Cause.Value > 0 ? TEXT("+") : TEXT("−")) + FString::FromInt(FMath::Abs(Cause.Value)) + TEXT("%");
					const FWbFont F = FWbFont::W(600, 12.0f);
					D.Text(L + 26.0f + 36.0f, Y + 15.0f, Pts, F, Cause.Value > 0 ? P->Pos : P->Neg, 1.0f);
					D.Text(L + 26.0f + 44.0f, Y + 15.0f, Cause.Key, FWbFont::W(400, 12.0f), P->Text2);
					Y += 19.0f;
				}
				Y += 6.0f;
			}
		}
		Y += 3.0f;
	}
	Y += 8.0f;
	// ---- takes in ----
	HLine(X, Y, Wd, P->Line);
	Y += 1.0f + 8.0f;
	D.Text(L, Y + 14.0f, TEXT("Takes in"), Head, P->Text2);
	Y += 22.0f;
	{
		float Tx = L;
		for (const FString& A : S.Accepts)
		{
			const FString Name = A.Left(1).ToUpper() + A.Mid(1).Replace(TEXT("_"), TEXT(" "));
			const FWbFont F = FWbFont::W(400, 12.0f);
			const float Tw = 5.0f + 14.0f + 5.0f + D.TextW(Name, F) + 7.0f;
			const FWbRect Tag(Tx, Y, Tw, 20.0f);
			D.Fill(Tag, P->Raise, 3.0f);
			D.Stroke(Tag, P->Line, 3.0f);
			Ico(A, Tx + 5.0f, Y + 3.0f, 14.0f, P->Text2);
			RowText(D, Tx + 24.0f, Y, 20.0f, Name, F, P->Text);
			Tx += Tw + 4.0f;
		}
	}
	Y += 20.0f + 8.0f;
	// ---- lines that call here ----
	HLine(X, Y, Wd, P->Line);
	Y += 1.0f + 8.0f;
	D.Text(L, Y + 14.0f, TEXT("Lines that call here"), Head, P->Text2);
	Y += 22.0f;
	{
		float Px = L;
		int32 Count = 0;
		for (const FString& Id : S.Lines)
		{
			if (const FWbVmLine* Ln = Model.Line(Id))
			{
				if (Pill(MakeId(Win.Id, 520 + Count++), Px, Y, *Ln, true)) { Open(TEXT("line"), Id); }
				Px += PillWidth(Ln->Name) + 4.0f;
			}
		}
	}
	Y += 16.0f + 8.0f;
	// ---- .win-foot ----
	HLine(X, Y, Wd, P->Line);
	{
		float Bx = X + 8.0f;
		const float W1 = BtnWidth(TEXT("Rename"), TEXT("edit"), TEXT("F2"));
		Btn(MakeId(Win.Id, 560), FWbRect(Bx, Y + 7.0f, W1, 26.0f), TEXT("Rename"), TEXT("edit"), EWbBtn::Ghost, nullptr, TEXT("F2"));
		Bx += W1 + 6.0f;
		const float W2 = BtnWidth(TEXT("Show catchment"), TEXT("eye"));
		const FWbTip T2{ TEXT("Show catchment"), FString(), TEXT("Highlight the houses and industries this station serves.") };
		Btn(MakeId(Win.Id, 561), FWbRect(Bx, Y + 7.0f, W2, 26.0f), TEXT("Show catchment"), TEXT("eye"), EWbBtn::Ghost, &T2);
		const float W3 = BtnWidth(TEXT("Go there"), TEXT("follow"), TEXT("Z"));
		Btn(MakeId(Win.Id, 562), FWbRect(X + Wd - 8.0f - W3, Y + 7.0f, W3, 26.0f), TEXT("Go there"), TEXT("follow"), EWbBtn::Ghost, nullptr, TEXT("Z"));
	}
	Y += 39.0f;
	return Y - Y0;
}

// ------------------------------------------------------------------------------------------------ catalogue

float FWbUi::BuildCatalogue(FWbWindow& Win, float X, float Y0, float Wd)
{
	float Y = Y0;
	const int32 N = Model.Catalogue.Num();
	if (N == 0) { return 40.0f; }
	const float First = 150.0f, ColW = (Wd - First) / float(N);
	// heads: name, role, badge
	for (int32 i = 0; i < N; ++i)
	{
		const FWbVmCatalogueItem& It = Model.Catalogue[i];
		const float Cx = X + First + ColW * i;
		const bool bOn = Win.Tab == i;
		const FWbRect Head(Cx, Y, ColW, 66.0f);
		bool bHover = false;
		if (Click(MakeId(Win.Id, 600 + i), Head, &bHover)) { Win.Tab = i; }
		if (bOn) { D.Fill(FWbRect(Cx, Y, ColW, 66.0f + 24.0f * 7.0f), P->Select); D.Fill(FWbRect(Cx, Y, ColW, 2.0f), P->Accent); }
		else if (bHover) { D.Fill(Head, P->Raise); }
		VLine(Cx, Y, 66.0f + 24.0f * 7.0f + 42.0f, P->Line);
		D.Text(Cx + 8.0f, FWbDraw::Baseline(Y + 8.0f, 20.0f, 13.0f), It.Name, FWbFont::W(600, 13.0f), P->Text);
		if (It.bNew) { Badge(Cx + 8.0f + D.TextW(It.Name, FWbFont::W(600, 13.0f)) + 6.0f, Y + 11.0f, TEXT("New"), 0); }
		D.Text(Cx + 8.0f, FWbDraw::Baseline(Y + 29.0f, 15.0f, 11.0f), It.Role, FWbFont::W(400, 11.0f), P->Text3);
		D.Text(Cx + 8.0f, FWbDraw::Baseline(Y + 46.0f, 15.0f, 11.0f), FString::Printf(TEXT("You own %d · on sale since %d"), It.Owned, It.Since), FWbFont::W(400, 11.0f), P->Text3);
	}
	HLine(X, Y + 65.0f, Wd, P->Line);
	Y += 66.0f;
	struct FRow { const TCHAR* Label; TFunction<int64(const FWbVmCatalogueItem&)> Get; TFunction<FString(const FWbVmCatalogueItem&)> Text; bool bLowBest; };
	const FString Su = TEXT(" ") + Model.SpeedUnit, Pu = TEXT(" ") + Model.PowerUnit, Tu = TEXT(" ") + Model.PullUnit;
	const FRow Rows[7] = {
		{ TEXT("Price"), [](const FWbVmCatalogueItem& I) { return I.Price; }, [](const FWbVmCatalogueItem& I) { return WbFmt::Compact(I.Price); }, true },
		{ TEXT("Top speed"), [](const FWbVmCatalogueItem& I) { return int64(I.Speed); }, [Su](const FWbVmCatalogueItem& I) { return FString::FromInt(I.Speed) + Su; }, false },
		{ TEXT("Power"), [](const FWbVmCatalogueItem& I) { return int64(I.Power); }, [Pu](const FWbVmCatalogueItem& I) { return WbFmt::Int(I.Power) + Pu; }, false },
		{ TEXT("Pulls"), [](const FWbVmCatalogueItem& I) { return int64(I.Pull); }, [Tu](const FWbVmCatalogueItem& I) { return FString::FromInt(I.Pull) + Tu; }, false },
		{ TEXT("Running cost a year"), [](const FWbVmCatalogueItem& I) { return I.Running; }, [](const FWbVmCatalogueItem& I) { return WbFmt::Compact(I.Running); }, true },
		{ TEXT("Reliability"), [](const FWbVmCatalogueItem& I) { return int64(I.Reliability); }, [](const FWbVmCatalogueItem& I) { return WbFmt::Pct(float(I.Reliability)); }, false },
		{ TEXT("Service life"), [](const FWbVmCatalogueItem& I) { return int64(I.Life); }, [](const FWbVmCatalogueItem& I) { return FString::Printf(TEXT("%d years"), I.Life); }, false },
	};
	for (const FRow& R : Rows)
	{
		int64 Max = 1, Best = R.Get(Model.Catalogue[0]);
		for (const FWbVmCatalogueItem& It : Model.Catalogue) { Max = FMath::Max(Max, R.Get(It)); Best = R.bLowBest ? FMath::Min(Best, R.Get(It)) : FMath::Max(Best, R.Get(It)); }
		RowText(D, X + 10.0f, Y, 23.0f, R.Label, FWbFont::W(400, 12.0f), P->Text2);
		for (int32 i = 0; i < N; ++i)
		{
			const FWbVmCatalogueItem& It = Model.Catalogue[i];
			const float Cx = X + First + ColW * i;
			const bool bBest = R.Get(It) == Best;
			D.Fill(FWbRect(Cx + 8.0f, Y + 9.0f, FMath::Max(2.0f, (ColW - 120.0f) * float(R.Get(It)) / float(Max)), 6.0f), (bBest ? P->Pos.MulA(0.7f) : P->Text3.MulA(0.55f)), 3.0f);
			const float Tw = RowTextRight(D, Cx + ColW - 8.0f, Y, 23.0f, R.Text(It), FWbFont::W(bBest ? 600 : 400, 13.0f), P->Text);
			if (bBest) { D.Fill(FWbRect(Cx + ColW - 8.0f - Tw - 11.0f, Y + 9.5f, 5.0f, 5.0f), P->Pos, 2.5f); }
		}
		HLine(X, Y + 23.0f, Wd, P->Line);
		Y += 24.0f;
	}
	for (int32 i = 0; i < N; ++i)
	{
		const FWbVmCatalogueItem& It = Model.Catalogue[i];
		const float Cx = X + First + ColW * i;
		const FString Label = TEXT("Buy for ") + WbFmt::Compact(It.Price);
		if (Btn(MakeId(Win.Id, 650 + i), FWbRect(Cx + 8.0f, Y + 8.0f, ColW - 16.0f, 26.0f), Label, nullptr, Win.Tab == i ? EWbBtn::Primary : EWbBtn::Default))
		{
			ShowSnack(TEXT("check"), 2, It.Name + TEXT(" bought"), WbFmt::Money(-It.Price), TEXT("Undo"), TEXT("Ctrl+Z"));
		}
	}
	Y += 42.0f;
	return Y - Y0;
}

// ------------------------------------------------------------------------------------------------ finances

float FWbUi::BuildFinances(FWbWindow& Win, float X, float Y0, float Wd)
{
	const FWbVmFinance& F = Model.Finance;
	float Y = Y0 + 8.0f;
	const float L = X + 10.0f, Inner = Wd - 20.0f;
	// key figures
	{
		const int32 Last = F.Years.Num() - 1;
		int64 Income = 0, Spent = 0;
		for (const FWbVmFinanceRow& R : F.Rows) { if (R.Amounts.IsValidIndex(Last)) { (R.bIncome ? Income : Spent) += R.Amounts[Last]; } }
		struct FFig { const TCHAR* Label; FString Value, Sub; FWbCol C; };
		const FFig Figs[4] = {
			{ TEXT("Balance"), WbFmt::Money(Model.Company.Balance), WbFmt::Money(Model.Company.YearChange, true) + TEXT(" this year"), Model.Company.YearChange < 0 ? P->Neg : P->Pos },
			{ TEXT("Profit this year"), WbFmt::Money(Income + Spent, true), TEXT("so far"), P->Text3 },
			{ TEXT("Loan"), WbFmt::Money(F.Loan), FString::Printf(TEXT("of %s at %d%%"), *WbFmt::Money(F.MaxLoan), F.Interest), P->Text3 },
			{ TEXT("Company value"), WbFmt::Money(F.Value), TEXT(""), P->Text3 },
		};
		const float Cw = (Inner - 36.0f) / 4.0f;
		for (int32 i = 0; i < 4; ++i)
		{
			const float Cx = L + (Cw + 12.0f) * i;
			if (i > 0) { VLine(Cx - 1.0f, Y, 56.0f, P->Line); }
			const float Tx = Cx + (i > 0 ? 12.0f : 0.0f);
			D.Text(Tx, FWbDraw::Baseline(Y, 16.0f, 11.0f), Figs[i].Label, FWbFont::W(500, 11.0f), P->Text2);
			D.Text(Tx, FWbDraw::Baseline(Y + 16.0f, 24.0f, 20.0f), Figs[i].Value, FWbFont::W(600, 20.0f, -0.005f), P->Text);
			D.Text(Tx, FWbDraw::Baseline(Y + 40.0f, 16.0f, 12.0f), Figs[i].Sub, FWbFont::W(400, 12.0f), Figs[i].C);
		}
		Y += 56.0f + 8.0f;
	}
	HLine(X, Y, Wd, P->Line);
	Y += 1.0f;
	// the year table
	const int32 N = F.Years.Num();
	const float First = 160.0f, ColW = N > 0 ? (Wd - First) / float(N) : 0.0f;
	D.Fill(FWbRect(X, Y, Wd, 22.0f), P->Well);
	if (N > 0) { D.Fill(FWbRect(X + First + ColW * (N - 1), Y, ColW, 22.0f + 24.0f * F.Rows.Num() + 26.0f), P->Select); }
	HLine(X, Y + 21.0f, Wd, P->Line);
	for (int32 i = 0; i < N; ++i)
	{
		RowTextRight(D, X + First + ColW * (i + 1) - (i == N - 1 ? 10.0f : 6.0f), Y, 21.0f, FString::FromInt(F.Years[i]), FWbFont::W(500, 11.0f), i == N - 1 ? P->Text : P->Text2);
	}
	Y += 22.0f;
	TArray<int64> Totals;
	Totals.SetNumZeroed(N);
	for (const FWbVmFinanceRow& R : F.Rows)
	{
		RowText(D, L, Y, 23.0f, R.Label, FWbFont::W(400, 12.0f), P->Text2);
		for (int32 i = 0; i < N && i < R.Amounts.Num(); ++i)
		{
			Totals[i] += R.Amounts[i];
			const FString S = R.Amounts[i] == 0 ? FString(TEXT("–")) : WbFmt::Compact(R.Amounts[i]);
			RowTextRight(D, X + First + ColW * (i + 1) - (i == N - 1 ? 10.0f : 6.0f), Y, 23.0f, S, FWbFont::W(400, 12.0f), P->Text);
		}
		HLine(X, Y + 23.0f, Wd, P->Line);
		Y += 24.0f;
	}
	HLine(X, Y, Wd, P->LineStrong);
	RowText(D, L, Y + 1.0f, 24.0f, TEXT("Profit"), FWbFont::W(700, 13.0f), P->Text);
	for (int32 i = 0; i < N; ++i)
	{
		RowTextRight(D, X + First + ColW * (i + 1) - (i == N - 1 ? 10.0f : 6.0f), Y + 1.0f, 24.0f, WbFmt::Compact(Totals[i], true), FWbFont::W(700, 13.0f), Totals[i] < 0 ? P->Neg : P->Pos);
	}
	Y += 26.0f;
	return Y - Y0;
}
