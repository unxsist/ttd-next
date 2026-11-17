// Playing (slice 1, "Lay, run, earn"): the windows and strips a player needs to go from an empty county to
// a train that earns: the depot where a train is put together and bought, a line drawn by clicking its
// stations, the lines table, and the company's books. Everything here reads the simulation
// (UWbUiSubsystem::ApplyReal) and asks for changes through FWbUi::Act; nothing is sample data.
#include "Ui/WbUi.h"
#include "Ui/WbUiLang.h"
#include "WbCommon.h"

namespace
{
	float RowText(FWbDraw& D, float X, float RowY, float RowH, const FString& S, const FWbFont& F, const FWbCol& C, float LineH = 20.0f)
	{
		return D.Text(X, FWbDraw::Baseline(RowY + (RowH - LineH) * 0.5f, LineH, F.Size), S, F, C);
	}
	float RowTextRight(FWbDraw& D, float Right, float RowY, float RowH, const FString& S, const FWbFont& F, const FWbCol& C, float LineH = 20.0f)
	{
		return D.Text(Right, FWbDraw::Baseline(RowY + (RowH - LineH) * 0.5f, LineH, F.Size), S, F, C, 1.0f);
	}
	/** An amount that leaves the company: shown with a minus, and plain when it is nothing. */
	FString Out(int64 Amount) { return Amount == 0 ? WbFmt::Money(0) : WbFmt::Money(-Amount, Amount < 0); }
}

bool FWbUi::Act(const FWbUiAction& Action)
{
	FString Problem;
	if (OnAction && OnAction(Action, Problem)) { return true; }
	// The game said no: its reason, in its own sentence, where the player is looking.
	if (MenuUp()) { ScreenNote = Problem.IsEmpty() ? FString(TEXT("The game cannot do this yet.")) : Problem; ScreenNoteAt = Now; return false; }
	ShowSnack(TEXT("warning"), 0, Problem.IsEmpty() ? FString(TEXT("The game cannot do this yet.")) : Problem, FString(), FString(), FString(), 5.0f);
	return false;
}

// ------------------------------------------------------------------------------------------------ a line, drawn by clicking stations

void FWbUi::BeginLineEdit(const FString& LineId)
{
	LineEdit = LineId;
	SetTool(FString());
	bWhyMode = false;
}

void FWbUi::EndLineEdit() { LineEdit.Reset(); }

void FWbUi::DrawLineEdit()
{
	const FWbVmLine* L = Model.Line(LineEdit);
	if (!L) { LineEdit.Reset(); return; }
	// The strip where the tool options stand: what is being drawn, what it has so far, and how to finish.
	const FWbFont F = FWbFont::W(600, 12.0f), Fd = FWbFont::W(400, 12.0f);
	FString Stops;
	for (int32 i = 0; i < L->Stops.Num(); ++i) { Stops += (i > 0 ? TEXT("  →  ") : TEXT("")) + L->Stops[i]; }
	const FString Hint = L->Stops.Num() == 0 ? TEXT("Click the first station it calls at") : L->Stops.Num() == 1 ? TEXT("Now click the next station") : TEXT("Click another station, or finish");
	const float BtnW = BtnWidth(TEXT("Done"), nullptr, TEXT("Enter"), 0);
	const float Wd = 1.0f + 8.0f + 18.0f + 8.0f + D.TextW(L->Name, F) + 10.0f + (Stops.IsEmpty() ? 0.0f : D.TextW(Stops, Fd) + 14.0f) + D.TextW(Hint, Fd) + 12.0f + BtnW + 6.0f + 1.0f;
	const FWbRect R(FMath::RoundToFloat((W - Wd) * 0.5f), StripTop, Wd, 38.0f);
	StripH = 38.0f; StripRect = R;
	BeginSurface(MakeId(TEXT("lineedit")), R);
	Pane(R);
	D.Fill(FWbRect(R.X + 1.0f, R.Y + 1.0f, R.W - 2.0f, 2.0f), Theme.Line(L->Colour));
	float X = R.X + 9.0f;
	Code(X, R.Y + 12.0f, *L);
	X += 18.0f + 8.0f;
	X += RowText(D, X, R.Y + 9.0f, 20.0f, L->Name, F, P->Text) + 10.0f;
	if (!Stops.IsEmpty()) { X += RowText(D, X, R.Y + 9.0f, 20.0f, Stops, Fd, P->Text) + 14.0f; }
	X += RowText(D, X, R.Y + 9.0f, 20.0f, Hint, Fd, P->Text2) + 12.0f;
	if (Btn(MakeId(TEXT("lineedit.done")), FWbRect(X, R.Y + 8.0f, BtnW, 22.0f), TEXT("Done"), nullptr, L->Stops.Num() >= 2 ? EWbBtn::Primary : EWbBtn::Default, nullptr, TEXT("Enter"), 0))
	{
		EndLineEdit();
	}
	EndSurface();
}

// ------------------------------------------------------------------------------------------------ a one-line text field

bool FWbUi::TextField(uint32 Id, const FWbRect& R, FString& Value, const TCHAR* Placeholder)
{
	bool bHover = false;
	const bool bClicked = Click(Id, R, &bHover);
	if (bClicked && TextId != Id)
	{
		TextId = Id; TextBuf = Value; bTextFocus = true; bTextCommit = false;
	}
	const bool bFocus = TextId == Id;
	if (bFocus) { bTextSeen = true; }
	bool bChanged = false;
	// Enter commits; so does a click anywhere else. Escape (OnKey) puts the old name back.
	if (bFocus && (bTextCommit || ((In.Pressed[0] || In.Pressed[1]) && !R.Contains(In.Mouse))))
	{
		const FString New = TextBuf.TrimStartAndEnd();
		if (!New.IsEmpty() && New != Value) { Value = New; bChanged = true; }
		TextId = 0; bTextFocus = false; bTextCommit = false;
	}
	const bool bOn = TextId == Id;
	D.Fill(R, bOn ? P->Well : bHover ? P->Raise : FWbCol(), 4.0f);
	if (bOn) { D.Stroke(R, P->Accent, 6.0f, 1.5f, false); }
	const FWbFont F = FWbFont::W(600, 13.0f);
	const FString& Shown = bOn ? TextBuf : Value;
	const float Tw = RowText(D, R.X + 6.0f, R.Y, R.H, Shown.IsEmpty() ? FString(Placeholder) : Shown, F, Shown.IsEmpty() ? P->Text3 : P->Text);
	if (bOn && FMath::Fmod(Now, 1.0) < 0.55) { D.Fill(FWbRect(R.X + 6.0f + (TextBuf.IsEmpty() ? 0.0f : Tw) + 1.0f, R.Y + 5.0f, 1.0f, R.H - 10.0f), P->Text); }
	if (bHover && !bOn) { Tip(R, FWbTip{ TEXT("Rename"), FString(), TEXT("Click, type a name, Enter.") }); }
	return bChanged;
}

// ------------------------------------------------------------------------------------------------ a train as a row of blocks

void FWbUi::DrawConsist(uint32 Id, float X, float Y, float Wd, const TArray<int32>& Types, TArray<int32>* Editable)
{
	int32 Cars = 0;
	float Fixed = 0.0f;
	for (int32 Type : Types)
	{
		const FWbVmStock* St = Model.StockOf(Type);
		if (St && St->Role == TEXT("engine")) { Fixed += 34.0f; } else if (St && St->bTender) { Fixed += 20.0f; } else { ++Cars; }
	}
	const float Gaps = 2.0f * float(FMath::Max(0, Types.Num() - 1));
	const float CarW = Cars > 0 ? FMath::Min(46.0f, (Wd - Fixed - Gaps) / float(Cars)) : 0.0f;
	float Cx = X;
	int32 Remove = INDEX_NONE;
	for (int32 i = 0; i < Types.Num(); ++i)
	{
		const FWbVmStock* St = Model.StockOf(Types[i]);
		const bool bEngine = St && St->Role == TEXT("engine"), bTender = St && St->bTender;
		const float Bw = bEngine ? 34.0f : bTender ? 20.0f : CarW;
		const FWbRect R(Cx, Y + (bEngine ? 2.0f : 5.0f), Bw, bEngine ? 14.0f : 11.0f);
		const FWbRect Hit(Cx, Y, Bw, 18.0f);
		bool bHover = false;
		if (Editable) { if (Click(MakeId(Id, uint32(i + 1)), Hit, &bHover)) { Remove = i; } }
		else { bHover = Hover(Hit); }
		if (bEngine) { D.FillR(R, bHover && Editable ? P->Neg : P->Text2, FVector4f(5, 2, 2, 2)); }
		else if (bTender) { D.Fill(R, bHover && Editable ? P->Neg : P->Text2, 2.0f); }
		else
		{
			D.Fill(R, P->Well, 2.0f);
			// A mail van carries a bar across its middle: told apart from a coach at a glance.
			if (St && St->Role == TEXT("van")) { D.Fill(FWbRect(R.X + 3.0f, R.Y + 4.0f, R.W - 6.0f, 3.0f), P->Text3, 1.0f); }
			D.Stroke(R, bHover ? (Editable ? P->Neg : P->Accent) : P->LineStrong, 2.0f);
		}
		if (bHover && St)
		{
			const FString What = St->Capacity > 0 ? FString::Printf(TEXT("%d %s. "), St->Capacity, *(St->Unit + TEXT("s"))) : FString();
			Tip(Hit, FWbTip{ St->Name, FString(), What + (Editable ? TEXT("Click to take it off the train.") : TEXT("")) });
		}
		Cx += Bw + 2.0f;
	}
	if (Editable && Remove != INDEX_NONE)
	{
		// A tender goes with its engine.
		const FWbVmStock* St = Model.StockOf((*Editable)[Remove]);
		const bool bEngine = St && St->Role == TEXT("engine");
		Editable->RemoveAt(Remove);
		if (bEngine && Editable->IsValidIndex(Remove)) { const FWbVmStock* Next = Model.StockOf((*Editable)[Remove]); if (Next && Next->bTender) { Editable->RemoveAt(Remove); } }
	}
}

// ------------------------------------------------------------------------------------------------ the depot: put a train together, buy it

float FWbUi::BuildDepot(FWbWindow& Win, float X, float Y0, float Wd)
{
	const FWbVmDepot* Depot = Model.Depot(Win.Key);
	if (!Depot) { return 20.0f; }
	float Y = Y0 + 8.0f;
	const float L = X + 10.0f, Inner = Wd - 20.0f, Rr = L + Inner;
	const FWbFont Head = FWbFont::W(600, 11.0f, 0.01f), Small = FWbFont::W(400, 12.0f), Name = FWbFont::W(500, 13.0f);
	// ---- what the roster offers ----
	D.Text(L, Y + 14.0f, TEXT("On offer"), Head, P->Text2);
	RowTextRight(D, Rr, Y, 20.0f, FString::FromInt(Model.Clock.Year), FWbFont::W(500, 11.0f, 0.01f), P->Text3);
	Y += 22.0f;
	// Quality pass (fleet, docs/design/fleet.md 7): three times the models, so the window is a quick choice. A row of
	// chips says what it is for (the duties on sale here) and, for goods, what it carries; one row per model; sorted best
	// first (the newest on sale for the job, then the fastest) or by what the player picks; "new" for two years after it
	// goes on sale, "leaving" from a year before it is withdrawn; a few words of character from its rank among the rows
	// shown ("fast, dear"); what is coming and what is no longer sold only when asked for.
	const int32 Year = Model.Clock.Year;
	const bool bRail = Depot->Mode == 0;
	auto DutyOf = [](const FWbVmStock& St) -> FString
	{
		if (!St.Duty.IsEmpty()) { return St.Duty; }
		if (St.Role == TEXT("engine")) { return TEXT("engine"); }
		return St.Role == TEXT("coach") ? FString(TEXT("coach")) : St.Role == TEXT("van") ? FString(TEXT("mail")) : FString(TEXT("wagon"));
	};
	auto DutyName = [](const FString& Du) -> FString
	{
		static const TCHAR* const Map[][2] = { { TEXT("express"), TEXT("Express") }, { TEXT("local"), TEXT("Local") }, { TEXT("suburban"), TEXT("Suburban") },
			{ TEXT("mixed"), TEXT("Mixed traffic") }, { TEXT("freight"), TEXT("Freight") }, { TEXT("trip"), TEXT("Shunting") }, { TEXT("high_speed"), TEXT("High speed") },
			{ TEXT("maglev"), TEXT("Maglev") }, { TEXT("coach"), TEXT("Coaches") }, { TEXT("wagon"), TEXT("Wagons") }, { TEXT("mail"), TEXT("Mail") },
			{ TEXT("town_bus"), TEXT("Town bus") }, { TEXT("coach_road"), TEXT("Coach") }, { TEXT("lorry"), TEXT("Lorries") }, { TEXT("passenger"), TEXT("Passengers") },
			{ TEXT("freight_water"), TEXT("Cargo") }, { TEXT("airliner"), TEXT("Airliners") }, { TEXT("engine"), TEXT("Engines") } };
		for (const auto& M2 : Map) { if (Du == M2[0]) { return M2[1]; } }
		return Du;
	};
	// One row per model: the variants that differ only in what they carry ("... (coal)") are one model.
	auto ModelName = [](const FString& N) { int32 At = INDEX_NONE; if (N.EndsWith(TEXT(")")) && N.FindLastChar(TEXT('('), At) && At > 0) { return N.Left(At).TrimEnd(); } return N; };
	auto Carries = [](const FWbVmStock& St) { return !St.Cargo.IsEmpty() && St.Cargo != TEXT("passengers") && St.Cargo != TEXT("mail"); };
	// fleet: a multiple unit is several rows (emu_1970_a_cab, _mid, _cab_rear; hst_..._power, _trailer, _power_rear) and one
	// model: its row is its name's first word ("Kittiwake"), and a click puts the whole unit together (ends and middles).
	auto UnitStem = [](const FString& Id) -> FString
	{
		static const TCHAR* const Ends[] = { TEXT("_cab_rear"), TEXT("_power_rear"), TEXT("_cab"), TEXT("_mid"), TEXT("_power"), TEXT("_trailer") };
		for (const TCHAR* E : Ends) { if (Id.EndsWith(E)) { return Id.LeftChop(FCString::Strlen(E)); } }
		return FString();
	};
	auto StockById = [this](const FString& Id) -> const FWbVmStock* { for (const FWbVmStock& X2 : Model.Stock) { if (X2.Id == Id) { return &X2; } } return nullptr; };
	auto UnitParts = [&](const FString& Stem, TArray<const FWbVmStock*>& Out)
	{
		Out.Reset();
		const FWbVmStock* Front = StockById(Stem + TEXT("_cab")); const FWbVmStock* Mid = StockById(Stem + TEXT("_mid")); const FWbVmStock* Rear = StockById(Stem + TEXT("_cab_rear"));
		if (!Front) { Front = StockById(Stem + TEXT("_power")); Mid = StockById(Stem + TEXT("_trailer")); Rear = StockById(Stem + TEXT("_power_rear")); }
		if (!Front) { return false; }
		Out.Add(Front);
		if (Mid) { Out.Add(Mid); if (Front->Id.EndsWith(TEXT("_power"))) { Out.Add(Mid); Out.Add(Mid); } }      // a power car pair takes four trailers; a unit one middle car
		if (Mid && Front->Id.EndsWith(TEXT("_power"))) { Out.Add(Mid); }
		if (Rear) { Out.Add(Rear); }
		return true;
	};
	auto UnitName = [](const FString& N) { int32 Sp = INDEX_NONE; return N.FindChar(TEXT(' '), Sp) ? N.Left(Sp) : N; };
	// ---- the chips: what it is for (duties on sale here, engines first), then the toggles
	TArray<FString> Duties;
	TMap<FString, int32> DutyCount;      // models on sale in each duty (a unit or a model with cargo variants counts once)
	TMap<FString, int32> DutyFirst;      // a duty with nothing on sale yet: the year its first model comes
	{
		TSet<FString> Counted;
		for (const FWbVmStock& St : Model.Stock)
		{
			if (St.bTender || St.Mode != Depot->Mode) { continue; }
			const FString Du = DutyOf(St);
			if (St.OnSale(Year))
			{
				if (!Duties.Contains(Du)) { Duties.Add(Du); }
				const FString Stem = UnitStem(St.Id);
				const FString Key = Du + TEXT("/") + (!Stem.IsEmpty() ? Stem : ModelName(St.Name));
				if (!Counted.Contains(Key)) { Counted.Add(Key); DutyCount.FindOrAdd(Du) += 1; }
			}
			else if (St.YearFrom > Year) { int32& First = DutyFirst.FindOrAdd(Du, St.YearFrom); First = FMath::Min(First, St.YearFrom); }
		}
		// fleet: a job with nothing on sale but something coming is a greyed chip ("Express · from 1976")
		for (const auto& Fi : DutyFirst) { if (!DutyCount.Contains(Fi.Key) && !Duties.Contains(Fi.Key)) { Duties.Add(Fi.Key); } }
	}
	static const TCHAR* const DutyOrder[] = { TEXT("express"), TEXT("high_speed"), TEXT("maglev"), TEXT("local"), TEXT("suburban"), TEXT("mixed"), TEXT("freight"), TEXT("trip"), TEXT("engine"),
		TEXT("coach"), TEXT("mail"), TEXT("wagon"), TEXT("town_bus"), TEXT("coach_road"), TEXT("lorry"), TEXT("passenger"), TEXT("freight_water"), TEXT("airliner") };
	Duties.Sort([](const FString& A2, const FString& B2)
	{
		int32 Ia = 99, Ib = 99;
		for (int32 k = 0; k < UE_ARRAY_COUNT(DutyOrder); ++k) { if (A2 == DutyOrder[k]) { Ia = k; } if (B2 == DutyOrder[k]) { Ib = k; } }
		return Ia != Ib ? Ia < Ib : A2 < B2;
	});
	// The default: an engine's job first; once the train has an engine, what it pulls (coaches for a passenger engine,
	// wagons for a goods engine); a road, water or air depot its first duty.
	bool bHasEngine = false; FString EngineDuty;
	for (int32 Ty : Draft) { if (const FWbVmStock* Have = Model.StockOf(Ty)) { if (Have->Role == TEXT("engine")) { bHasEngine = true; EngineDuty = DutyOf(*Have); } } }
	if (RosterDuty.IsEmpty() || !Duties.Contains(RosterDuty) || RosterDutyFor != Win.Key || RosterDutyEngine != bHasEngine)
	{
		const bool bGoodsEngine = EngineDuty == TEXT("freight") || EngineDuty == TEXT("trip");
		// fleet: open on the line's job (a goods line on Freight, a passenger line, or no line, on Mixed traffic), never on an
		// empty chip: then the first with models in the order Mixed, Express, Local, Suburban, Freight, Shunting.
		FString Want;
		if (!bRail) { Want = Duties.Num() > 0 ? Duties[0] : FString(); }
		else if (bHasEngine) { Want = bGoodsEngine ? TEXT("wagon") : TEXT("coach"); }
		else
		{
			const FWbVmLine* For = DraftLine.IsEmpty() ? nullptr : Model.Lines.FindByPredicate([this](const FWbVmLine& Ln) { return Ln.Id == DraftLine; });
			const bool bGoodsLine = For && !For->Cargo.IsEmpty() && For->Cargo != TEXT("passengers") && For->Cargo != TEXT("mail");
			Want = bGoodsLine ? TEXT("freight") : TEXT("mixed");
			static const TCHAR* const Fallback[] = { TEXT("mixed"), TEXT("express"), TEXT("local"), TEXT("suburban"), TEXT("freight"), TEXT("trip") };
			for (const TCHAR* Fb : Fallback) { if (Duties.Contains(Want)) { break; } Want = Fb; }
		}
		if ((!Duties.Contains(Want) || !DutyCount.Contains(Want)) && Duties.Num() > 0) { Want = Duties[0]; for (const FString& Du : Duties) { if (DutyCount.Contains(Du)) { Want = Du; break; } } }
		if (RosterDutyFor != Win.Key || RosterDutyEngine != bHasEngine || RosterDuty.IsEmpty() || !Duties.Contains(RosterDuty)) { RosterDuty = Want; }
		RosterDutyFor = Win.Key; RosterDutyEngine = bHasEngine;
	}
	bool bDutyOnSale = DutyCount.Contains(RosterDuty);
	{
		const FWbFont Fc = FWbFont::W(500, 12.0f);
		float Cx = L;
		const FWbFont Fn = FWbFont::W(500, 11.0f);
		auto RosterChip = [&](uint32 Cid, const FString& Label, bool bOn, const FString& Count, bool bGrey) -> bool
		{
			const float Nw = Count.IsEmpty() ? 0.0f : D.TextW(Count, Fn) + 6.0f;
			const float Cw = 10.0f + D.TextW(Label, Fc) + Nw + 10.0f;
			if (Cx + Cw > Rr) { Cx = L; Y += 26.0f; }
			const FWbRect C(Cx, Y, Cw, 22.0f);
			bool bCHover = false;
			const bool bClicked = Click(Cid, C, &bCHover);
			Mark(TEXT("roster:") + Label, C);
			D.Fill(C, bOn ? P->Select : bCHover ? P->Hover : bGrey ? FWbCol() : P->Raise, 4.0f);

			const FWbCol Ink = bOn ? P->AccentText : bGrey ? P->Text3 : P->Text2;
			const float Lw = RowText(D, C.X + 10.0f, C.Y, 22.0f, Label, Fc, Ink);
			if (!Count.IsEmpty()) { RowText(D, C.X + 10.0f + Lw + 6.0f, C.Y, 22.0f, Count, Fn, bOn ? P->AccentText.MulA(0.75f) : P->Text3); }
			Cx += Cw + 4.0f;
			return bClicked;
		};
		// fleet: each job with its count of models ("Freight 3"); a job with nothing on sale yet greyed with its year
		for (int32 k = 0; k < Duties.Num(); ++k)
		{
			const int32* Cnt = DutyCount.Find(Duties[k]);
			const int32* First = DutyFirst.Find(Duties[k]);
			const FString Count = Cnt ? FString::FromInt(*Cnt) : First ? FString::Printf(TEXT("from %d"), *First) : FString();
			if (RosterChip(MakeId(Win.Id, 900 + k), DutyName(Duties[k]), Duties[k] == RosterDuty, Count, !Cnt)) { RosterDuty = Duties[k]; }
		}
		Y += 28.0f;
		bDutyOnSale = DutyCount.Contains(RosterDuty);
		// What it carries, for goods: the cargoes of this duty (on sale, or coming when the duty has nothing on sale yet).
		TArray<TPair<FString, FString>> Kinds2;
		for (const FWbVmStock& St : Model.Stock)
		{
			if (St.bTender || St.Mode != Depot->Mode || (bDutyOnSale && !St.OnSale(Year)) || DutyOf(St) != RosterDuty || !Carries(St)) { continue; }
			if (!Kinds2.ContainsByPredicate([&](const TPair<FString, FString>& K2) { return K2.Key == St.Cargo; })) { Kinds2.Add(TPair<FString, FString>(St.Cargo, St.CargoName)); }
		}
		if (Kinds2.Num() > 1)
		{
			// fleet: a compact "Carries" list opening on the line's cargo (a coal line on Coal), not three lines of chips
			const FWbVmLine* For = DraftLine.IsEmpty() ? nullptr : Model.Line(DraftLine);
			const bool bLineCargo = For && Kinds2.ContainsByPredicate([&](const TPair<FString, FString>& K2) { return K2.Key == For->Cargo; });
			if (RosterCargoFor != DraftLine + TEXT("/") + RosterDuty) { RosterCargoFor = DraftLine + TEXT("/") + RosterDuty; if (bLineCargo) { RosterCargo = For->Cargo; } }
			if (RosterCargo.IsEmpty() || !Kinds2.ContainsByPredicate([&](const TPair<FString, FString>& K2) { return K2.Key == RosterCargo; })) { RosterCargo = Kinds2[0].Key; }
			TArray<FString> Names;
			int32 At = 0;
			for (int32 k = 0; k < Kinds2.Num(); ++k) { Names.Add(Kinds2[k].Value); if (Kinds2[k].Key == RosterCargo) { At = k; } }
			RowText(D, L, Y, 24.0f, TEXT("Carries"), FWbFont::W(500, 12.0f), P->Text2);
			const FWbRect Cr(L + 60.0f, Y, 170.0f, 24.0f);
			Mark(TEXT("roster:cargo"), Cr);
			if (Select(MakeId(Win.Id, 600), Cr, Names, At)) { RosterCargo = Kinds2[FMath::Clamp(At, 0, Kinds2.Num() - 1)].Key; }
			Y += 30.0f;
		}
		else if (Kinds2.Num() == 1) { RosterCargo = Kinds2[0].Key; }
	}
	// ---- the sort, and the two toggles for what is not on sale
	{
		bool bH1 = false, bH2 = false;
		const FWbFont Ft = FWbFont::W(500, 11.0f);
		const FWbRect T1(L, Y + 2.0f, 16.0f + D.TextW(TEXT("Coming"), Ft) + 8.0f, 20.0f);
		if (Click(MakeId(Win.Id, 951), T1, &bH1)) { bRosterComing = !bRosterComing; }
		D.Fill(FWbRect(T1.X, T1.Y + 3.0f, 14.0f, 14.0f), bRosterComing ? P->Accent : P->Well, 3.0f);
		if (!bRosterComing) { D.Stroke(FWbRect(T1.X, T1.Y + 3.0f, 14.0f, 14.0f), P->LineStrong, 3.0f); }
		if (bRosterComing) { Ico(TEXT("check"), T1.X + 1.0f, T1.Y + 4.0f, 12.0f, P->TextOnAccent); }
		RowText(D, T1.X + 20.0f, T1.Y, 20.0f, TEXT("Coming"), Ft, bH1 ? P->Text : P->Text2);
		const FWbRect T2(T1.R() + 12.0f, Y + 2.0f, 16.0f + D.TextW(TEXT("No longer sold"), Ft) + 8.0f, 20.0f);
		if (Click(MakeId(Win.Id, 952), T2, &bH2)) { bRosterGone = !bRosterGone; }
		D.Fill(FWbRect(T2.X, T2.Y + 3.0f, 14.0f, 14.0f), bRosterGone ? P->Accent : P->Well, 3.0f);
		if (!bRosterGone) { D.Stroke(FWbRect(T2.X, T2.Y + 3.0f, 14.0f, 14.0f), P->LineStrong, 3.0f); }
		if (bRosterGone) { Ico(TEXT("check"), T2.X + 1.0f, T2.Y + 4.0f, 12.0f, P->TextOnAccent); }
		RowText(D, T2.X + 20.0f, T2.Y, 20.0f, TEXT("No longer sold"), Ft, bH2 ? P->Text : P->Text2);
		Y += 30.0f;
	}
	static const TCHAR* NeedsText[] = { TEXT(""), TEXT("needs wires"), TEXT("needs high-speed track"), TEXT("needs a guideway") };
	auto Years = [](const FWbVmStock& St)
	{
		if (St.YearFrom == 0 && St.YearTo == 0) { return FString(); }
		if (St.YearTo == 0) { return FString::Printf(TEXT("since %d"), St.YearFrom); }
		return FString::Printf(TEXT("%d to %d"), St.YearFrom > 0 ? St.YearFrom : 1850, St.YearTo);
	};
	// ---- the rows: one per model in the duty (and cargo), on sale or asked for
	struct FRow { int32 i = 0; bool bOnSale = true; };
	TArray<FRow> RosterRows;
	TSet<FString> SeenModels;
	for (int32 i = 0; i < Model.Stock.Num(); ++i)
	{
		const FWbVmStock& St = Model.Stock[i];
		if (St.bTender || St.Mode != Depot->Mode || DutyOf(St) != RosterDuty) { continue; }
		const bool bOn = St.OnSale(Year), bComing = St.YearFrom > Year, bGone = St.YearTo > 0 && St.YearTo < Year;
		if (!bOn && !(bComing && (bRosterComing || !bDutyOnSale)) && !(bGone && bRosterGone)) { continue; }
		if (Carries(St) && !RosterCargo.IsEmpty() && St.Cargo != RosterCargo) { continue; }
		const FString Stem = UnitStem(St.Id);
		const FString Key = !Stem.IsEmpty() ? TEXT("unit:") + Stem : ModelName(St.Name) + TEXT("|") + St.Cargo;
		if (SeenModels.Contains(Key)) { continue; }
		SeenModels.Add(Key);
		RosterRows.Add({ i, bOn });
	}
	auto PullOf = [](const FWbVmStock& St) { return St.Role == TEXT("engine") ? St.PowerKw : St.Capacity; };
	RosterRows.Sort([&](const FRow& A2, const FRow& B2)
	{
		const FWbVmStock& A3 = Model.Stock[A2.i];
		const FWbVmStock& B3 = Model.Stock[B2.i];
		if (A2.bOnSale != B2.bOnSale) { return A2.bOnSale; }
		// guide (night 4): under Coaches the passenger coaches come first (a newcomer bought a mail-only train)
		const bool bAp = A3.Cargo == TEXT("passengers"), bBp = B3.Cargo == TEXT("passengers");
		if (RosterDuty == TEXT("coach") && bAp != bBp) { return bAp; }
		switch (RosterSort)
		{
		case 1: return A3.TopSpeed > B3.TopSpeed;
		case 2: return PullOf(A3) > PullOf(B3);
		case 3: return A3.Price < B3.Price;
		case 4: return A3.Running < B3.Running;
		case 5: return A3.Reliability > B3.Reliability;
		case 6: return A3.YearFrom > B3.YearFrom;
		default: return A3.YearFrom != B3.YearFrom ? A3.YearFrom > B3.YearFrom : A3.TopSpeed > B3.TopSpeed;      // best first: the newest, then the fastest
		}
	});
	// Character: where a model stands among the rows shown (top or bottom third), at most two words.
	TArray<int32> Speeds, Prices, Runs;
	for (const FRow& Rw : RosterRows) { if (Rw.bOnSale) { Speeds.Add(Model.Stock[Rw.i].TopSpeed); Prices.Add(int32(Model.Stock[Rw.i].Price)); Runs.Add(int32(Model.Stock[Rw.i].Running)); } }
	Speeds.Sort(); Prices.Sort(); Runs.Sort();
	auto ThirdOf = [](const TArray<int32>& Sorted, int32 V) -> int32 { if (Sorted.Num() < 3) { return 0; } const int32 Lo = Sorted[Sorted.Num() / 3], Hi = Sorted[Sorted.Num() * 2 / 3]; return V < Lo ? -1 : V > Hi ? 1 : 0; };
	// ---- compare: two or three models pinned side by side, a bar each for what matters
	RosterCompare.RemoveAll([this](const FString& Id) { return !Model.Stock.ContainsByPredicate([&](const FWbVmStock& X2) { return X2.Id == Id; }); });
	if (RosterCompare.Num() >= 2)
	{
		TArray<const FWbVmStock*> Cmp;
		for (const FString& Id : RosterCompare) { if (const FWbVmStock* X2 = StockById(Id)) { Cmp.Add(X2); } }
		const float ColW = FMath::FloorToFloat((Inner - 110.0f) / Cmp.Num());
		const FWbFont Fl = FWbFont::W(400, 11.0f), Fv = FWbFont::W(500, 11.0f), Fn = FWbFont::W(600, 12.0f);
		D.Fill(FWbRect(L - 4.0f, Y - 2.0f, Inner + 8.0f, 8.0f + 20.0f + 5 * 20.0f + 8.0f), P->Well, 4.0f);
		Y += 4.0f;
		for (int32 c = 0; c < Cmp.Num(); ++c)
		{
			const float Cx = L + 110.0f + c * ColW;
			D.PushClip(FWbRect(Cx, Y, ColW - 26.0f, 20.0f));
			RowText(D, Cx, Y, 20.0f, ModelName(Cmp[c]->Name), Fn, P->Text);
			D.PopClip();
			const FWbRect Xb(Cx + ColW - 24.0f, Y + 2.0f, 16.0f, 16.0f);
			bool bXh = false;
			if (Click(MakeId(Win.Id, 960 + c), Xb, &bXh)) { RosterCompare.Remove(Cmp[c]->Id); }
			Ico(TEXT("close"), Xb.X + 2.0f, Xb.Y + 2.0f, 12.0f, bXh ? P->Text : P->Text3);
		}
		Y += 20.0f;
		struct FMetric { const TCHAR* Name; TFunction<double(const FWbVmStock&)> Get; TFunction<FString(const FWbVmStock&)> Say; bool bLowWins; };
		const FMetric Metrics[] = {
			{ TEXT("Top speed"), [](const FWbVmStock& X2) { return double(X2.TopSpeed); }, [this](const FWbVmStock& X2) { return FString::Printf(TEXT("%d %s"), X2.TopSpeed, *Model.SpeedUnit); }, false },
			{ TEXT("Power / carries"), [](const FWbVmStock& X2) { return double(X2.Role == TEXT("engine") ? X2.PowerKw : X2.Capacity); }, [](const FWbVmStock& X2) { return X2.Role == TEXT("engine") ? FString::Printf(TEXT("%d kW"), X2.PowerKw) : FString::Printf(TEXT("%d %ss"), X2.Capacity, *X2.Unit); }, false },
			{ TEXT("Price"), [](const FWbVmStock& X2) { return double(X2.Price); }, [](const FWbVmStock& X2) { return WbFmt::Money(X2.Price); }, true },
			{ TEXT("To run a year"), [](const FWbVmStock& X2) { return double(X2.Running); }, [](const FWbVmStock& X2) { return WbFmt::Money(X2.Running); }, true },
			{ TEXT("Reliability"), [](const FWbVmStock& X2) { return double(X2.Reliability); }, [](const FWbVmStock& X2) { return FString::Printf(TEXT("%d%%"), X2.Reliability / 10); }, false } };
		for (const FMetric& Mt : Metrics)
		{
			double Most = 0.0, Best = Mt.bLowWins ? 1e18 : -1e18;
			for (const FWbVmStock* X2 : Cmp) { const double V2 = Mt.Get(*X2); Most = FMath::Max(Most, V2); Best = Mt.bLowWins ? FMath::Min(Best, V2) : FMath::Max(Best, V2); }
			RowText(D, L, Y, 20.0f, Mt.Name, Fl, P->Text2);
			for (int32 c = 0; c < Cmp.Num(); ++c)
			{
				const float Cx = L + 110.0f + c * ColW;
				const double V2 = Mt.Get(*Cmp[c]);
				const float Bw = ColW - 90.0f;
				D.Fill(FWbRect(Cx, Y + 8.0f, Bw, 4.0f), P->Line, 2.0f);
				D.Fill(FWbRect(Cx, Y + 8.0f, Bw * float(Most > 0.0 ? V2 / Most : 0.0), 4.0f), V2 == Best ? P->Accent : P->Text3, 2.0f);
				RowText(D, Cx + Bw + 8.0f, Y, 20.0f, Mt.Say(*Cmp[c]), Fv, V2 == Best ? P->Text : P->Text2);
			}
			Y += 20.0f;
		}
		Y += 12.0f;
	}
	else if (RosterCompare.Num() == 1)
	{
		RowText(D, L, Y, 18.0f, TEXT("Pin another to compare them side by side."), FWbFont::W(400, 11.0f), P->Text3);
		Y += 20.0f;
	}
	if (RosterRows.Num() == 0)
	{
		RowText(D, L, Y, 22.0f, TEXT("Nothing of this kind is on sale this year."), Small, P->Text3);
		Y += 26.0f;
	}
	// fleet's review: the numbers in columns, right-aligned, the header sorts (again: back to best first).
	// Columns from the right: the pin (28), reliability, a year to run, price, carries (or power), top speed.
	const float CRel = Rr - 30.0f, CRun = CRel - 80.0f, CPrice = CRun - 66.0f, CCarry = CPrice - 80.0f, CSpeed = CCarry - 74.0f;      // room for the Dutch headers
	const float NameR = CSpeed - 62.0f - 8.0f;
	if (RosterRows.Num() > 0)
	{
		struct FCol { const TCHAR* Name; float Right; float Wd; int32 Sort; const TCHAR* Tip; };
		const FCol Cols[] = {
			{ TEXT("Speed"), CSpeed, 62.0f, 1, TEXT("Top speed. Click to sort, fastest first.") },
			{ TEXT("Carries"), CCarry, 74.0f, 2, TEXT("What it carries, or an engine's power. Click to sort, most first.") },
			{ TEXT("Price"), CPrice, 70.0f, 3, TEXT("To buy, and under it the price per seat or tonne. Click to sort, cheapest first.") },
			{ TEXT("A year"), CRun, 62.0f, 4, TEXT("What it costs to run a year. Click to sort, cheapest first.") },
			{ TEXT("Reliable"), CRel, 76.0f, 5, TEXT("How rarely it breaks down. Click to sort, most reliable first.") } };
		const FWbFont Fh = FWbFont::W(600, 10.0f, 0.02f);
		RowText(D, L + 24.0f, Y, 18.0f, RosterSort == 0 ? FString(TEXT("Best first")) : FString(TEXT("Model")), Fh, P->Text3);
		for (int32 c = 0; c < UE_ARRAY_COUNT(Cols); ++c)
		{
			const FCol& Cl = Cols[c];
			const FWbRect Hr(Cl.Right - Cl.Wd, Y, Cl.Wd, 18.0f);
			bool bHh = false;
			Mark(FString(TEXT("roster:sort:")) + Cl.Name, Hr);
			if (Click(MakeId(Win.Id, 940 + c), Hr, &bHh)) { RosterSort = RosterSort == Cl.Sort ? 0 : Cl.Sort; }
			const bool bOnCol = RosterSort == Cl.Sort;
			RowTextRight(D, Cl.Right - (bOnCol ? 12.0f : 0.0f), Y, 18.0f, Cl.Name, Fh, bOnCol ? P->Text : bHh ? P->Text2 : P->Text3);
			if (bOnCol) { Ico(TEXT("chevron_down"), Cl.Right - 11.0f, Y + 4.0f, 10.0f, P->Text); }
			if (bHh) { Tip(Hr, FWbTip{ Cl.Name, FString(), Cl.Tip }); }
		}
		Y += 20.0f;
	}
	for (int32 r = 0; r < RosterRows.Num(); ++r)
	{
		const int32 i = RosterRows[r].i;
		const FWbVmStock& St = Model.Stock[i];
		const bool bOnSale = RosterRows[r].bOnSale;
		const FWbRect R(X, Y, Wd - 30.0f, 40.0f);
		bool bHover = false, bHeld = false;
		Mark(TEXT("stock:") + St.Id, R);
		{
			// pin to compare
			const FWbRect Pin(X + Wd - 28.0f, Y + 10.0f, 20.0f, 20.0f);
			bool bPh = false;
			const bool bPinned = RosterCompare.Contains(St.Id);
			if (Click(MakeId(Win.Id, 1700 + i), Pin, &bPh)) { if (bPinned) { RosterCompare.Remove(St.Id); } else { if (RosterCompare.Num() >= 3) { RosterCompare.RemoveAt(0); } RosterCompare.Add(St.Id); } }
			if (bPh) { Tip(Pin, FWbTip{ bPinned ? TEXT("Take out of the comparison") : TEXT("Compare"), FString(), TEXT("Pin two or three to see them side by side."), FString() }); }
			D.Fill(Pin, bPinned ? P->Select : bPh ? P->Hover : FWbCol(), 4.0f);
			Ico(TEXT("layers"), Pin.X + 3.0f, Pin.Y + 3.0f, 14.0f, bPinned ? P->AccentText : bPh ? P->Text : P->Text3);
		}
		const bool bAdd = Click(MakeId(Win.Id, 700 + i), R, &bHover, &bHeld) && bOnSale;
		if (bHover && bOnSale) { D.Fill(R, bHeld ? P->Hover : P->Raise); }
		if (r > 0) { HLine(L, Y, Inner, P->Line); }
		// An engine that cannot run backwards (a cab at one end) needs its tender: the two are bought together.
		const FWbVmStock* Tender = nullptr;
		if (St.bNeedsTender && !St.TenderId.IsEmpty()) { for (const FWbVmStock& T : Model.Stock) { if (T.bTender && T.Id == St.TenderId) { Tender = &T; break; } } }   // fleet: its own
		if (St.bNeedsTender && !Tender) { for (const FWbVmStock& T : Model.Stock) { if (T.bTender && T.OnSale(Year)) { Tender = &T; break; } } }
		if (St.bNeedsTender && !Tender) { for (const FWbVmStock& T : Model.Stock) { if (T.bTender) { Tender = &T; break; } } }
		TArray<const FWbVmStock*> Unit;
		const FString Stem = UnitStem(St.Id);
		const bool bUnit = !Stem.IsEmpty() && UnitParts(Stem, Unit);
		int64 Price = St.Price + (Tender ? Tender->Price : 0);
		int64 Running = St.Running + (Tender ? Tender->Running : 0);
		int32 UnitSeats = 0, UnitMm = 0;
		if (bUnit) { Price = 0; Running = 0; for (const FWbVmStock* U : Unit) { Price += U->Price; Running += U->Running; UnitMm += U->LengthMm; if (U->Cargo == TEXT("passengers")) { UnitSeats += U->Capacity; } } }
		const FWbCol Ink = bOnSale ? P->Text : P->Text3, Ink2 = bOnSale ? P->Text2 : P->Text3;
		// The icon says what it carries: an engine by what drives it, passengers, mail, or the goods of a wagon.
		const FString Icon = St.Role == TEXT("engine") ? (St.Traction == TEXT("electric") ? FString(TEXT("electric")) : St.Traction == TEXT("diesel") ? FString(TEXT("diesel")) : St.Traction == TEXT("maglev") ? FString(TEXT("maglev")) : FString(TEXT("steam")))
			: St.Role == TEXT("van") ? FString(TEXT("mail")) : St.Role == TEXT("wagon") ? St.Cargo : FString(TEXT("passengers"));
		Ico(Icon, L, Y + 6.0f, 16.0f, Ink2);
		// ---- the name and its marks, then the second line (character, years, what it needs, the maker)
		D.PushClip(FWbRect(L + 24.0f, Y, NameR - L - 24.0f, 40.0f));
		float Tx = L + 24.0f;
		Tx += RowText(D, Tx, Y + 1.0f, 20.0f, bUnit ? UnitName(St.Name) : ModelName(St.Name), Name, Ink) + 8.0f;
		// The marks: new for two years after it goes on sale, leaving from a year before its last; coming with its year.
		if (bOnSale && St.YearFrom > 0 && Year - St.YearFrom < 2) { Badge(Tx, Y + 4.0f, TEXT("new"), 0); Tx += BadgeWidth(TEXT("new")) + 6.0f; }
		const bool bLeaving = bOnSale && St.YearTo > 0 && St.YearTo - Year <= 1;
		if (bLeaving) { Badge(Tx, Y + 4.0f, TEXT("leaving"), 3); Tx += BadgeWidth(TEXT("leaving")) + 6.0f; }
		if (!bOnSale) { const FString B2 = St.YearFrom > Year ? FString::Printf(TEXT("from %d"), St.YearFrom) : FString(TEXT("no longer sold")); Badge(Tx, Y + 4.0f, B2, 4); Tx += BadgeWidth(B2) + 6.0f; }
		TArray<FString> Bits;
		if (bOnSale)
		{
			// fleet: every row a character, at most a few words, from where it stands among the rows shown
			const int32 Sp = ThirdOf(Speeds, St.TopSpeed), Pr = ThirdOf(Prices, int32(St.Price)), Rn = ThirdOf(Runs, int32(St.Running));
			FString Ch;
			if (Pr < 0 && Rn < 0) { Ch = Sp > 0 ? TEXT("fast and cheap all round") : TEXT("cheap all round"); }
			else
			{
				TArray<FString> Words;
				if (Sp > 0) { Words.Add(TEXT("fast")); } else if (Sp < 0) { Words.Add(TEXT("slow")); }
				if (Pr > 0) { Words.Add(TEXT("dear")); } else if (Pr < 0) { Words.Add(TEXT("cheap to buy")); }
				if (Words.Num() < 2 && Rn < 0) { Words.Add(TEXT("cheap to run")); } else if (Words.Num() < 2 && Rn > 0) { Words.Add(TEXT("dear to run")); }
				Ch = Words.Num() > 0 ? FString::Join(Words, TEXT(", ")) : FString(TEXT("all-rounder"));
			}
			Bits.Add(Ch);
		}
		if (bLeaving && !St.Successor.IsEmpty())
		{
			if (const FWbVmStock* Next = StockById(St.Successor)) { Bits.Add(FString::Printf(TEXT("Replaced by %s (%d)"), *(UnitStem(Next->Id).IsEmpty() ? ModelName(Next->Name) : UnitName(Next->Name)), Next->YearFrom)); }
		}
		else
		{
			const FString Yrs = Years(St);
			if (!Yrs.IsEmpty()) { Bits.Add(Yrs); }
		}
		if (bUnit)
		{
			Bits.Add(Set.Units == 1 ? FString::Printf(TEXT("%d cars, %d yd"), Unit.Num(), FMath::RoundToInt(UnitMm / 914.4f)) : FString::Printf(TEXT("%d cars, %d m"), Unit.Num(), FMath::RoundToInt(UnitMm / 1000.0f)));
			Bits.Add(TEXT("add middle cars in the train below"));
		}
		if (St.Needs > 0 && St.Needs < 4) { Bits.Add(NeedsText[St.Needs]); }
		if (!St.NeedsText.IsEmpty()) { Bits.Add(St.NeedsText); }
		if (Tender) { Bits.Add(TEXT("with its tender")); }
		if (!St.Maker.IsEmpty()) { Bits.Add(St.Maker); }
		for (FString& Bit : Bits) { Bit = WbT(Bit); }      // each piece in the language in use (the joined line is in no table)
		D.TextBox(L + 24.0f, Y + 21.0f, 15.0f, FString::Join(Bits, TEXT(" · ")), FWbFont::W(400, 11.0f), P->Text3);
		D.PopClip();
		// ---- the columns
		const int32 Cap = bUnit ? UnitSeats : St.Capacity;
		const FString Per = bUnit || St.Cargo == TEXT("passengers") ? FString(TEXT("seat")) : St.Unit == TEXT("tonne") ? FString(TEXT("t")) : St.Unit;
		FString Carry;
		if (St.Role == TEXT("engine") && !bUnit) { Carry = FString::Printf(TEXT("%d kW"), St.PowerKw); }
		else if (Per == TEXT("t")) { Carry = FString::Printf(TEXT("%d t"), Cap); }
		else if (Per == TEXT("seat")) { Carry = FString::Printf(TEXT("%d seats"), Cap); }
		else { Carry = FString::Printf(TEXT("%d %ss"), Cap, *Per); }
		const int32 Speed = bUnit ? Unit[0]->TopSpeed : St.TopSpeed;
		const FWbFont Num = FWbFont::W(500, 12.0f);
		RowTextRight(D, CSpeed, Y + 1.0f, 20.0f, Speed > 0 ? FString::Printf(TEXT("%d %s"), Speed, *Model.SpeedUnit) : FString(TEXT("—")), Num, RosterSort == 1 ? Ink : Ink2);
		RowTextRight(D, CCarry, Y + 1.0f, 20.0f, Carry, Num, RosterSort == 2 ? Ink : Ink2);
		RowTextRight(D, CPrice, Y + 1.0f, 20.0f, WbFmt::Money(Price), Name, Ink);
		if (Cap > 0 && !(St.Role == TEXT("engine") && !bUnit)) { RowTextRight(D, CPrice, Y + 21.0f, 15.0f, WbFmt::Money(Price / FMath::Max(1, Cap)) + TEXT(" / ") + Per, FWbFont::W(400, 11.0f), P->Text3); }
		RowTextRight(D, CRun, Y + 1.0f, 20.0f, WbFmt::Money(Running), Num, RosterSort == 4 ? Ink : Ink2);
		RowTextRight(D, CRel, Y + 1.0f, 20.0f, FString::Printf(TEXT("%d%%"), St.Reliability / 10), Num, RosterSort == 5 ? Ink : Ink2);
		if (bHover) { Tip(R, FWbTip{ St.Name, FString(), bOnSale ? (bUnit ? TEXT("Click to take this unit: the whole train.") : TEXT("Click to add it to the train.")) : TEXT("Not on sale this year."), FString::Printf(TEXT("Lasts|%d years"), St.LifeYears) }); }
		if (bAdd)
		{
			// Night 3: a bus, a lorry, a ship or an aircraft is the whole vehicle: choosing one replaces the choice.
			if (Depot->Mode != 0) { Draft.Reset(); Draft.Add(St.Type); }
			else if (bUnit) { Draft.Reset(); for (const FWbVmStock* U : Unit) { Draft.Add(U->Type); } }      // a unit is the whole train
			else if (St.Role == TEXT("engine"))
			{
				// Engines lead: in front of everything that is not an engine.
				int32 At = 0;
				while (At < Draft.Num()) { const FWbVmStock* Have = Model.StockOf(Draft[At]); if (!Have || (Have->Role != TEXT("engine") && !Have->bTender)) { break; } ++At; }
				Draft.Insert(St.Type, At);
				if (Tender) { Draft.Insert(Tender->Type, At + 1); }
			}
			else { Draft.Add(St.Type); }
		}
		Y += 40.0f;
	}
	// ---- the train ----
	Y += 8.0f;
	HLine(X, Y, Wd, P->Line);
	Y += 1.0f + 8.0f;
	int64 Price = 0, Running = 0;
	int32 Seats = 0, Bags = 0, LengthMm = 0, Top = 0;
	TMap<FString, int32> Goods;     // tonnes of each goods cargo
	FString NotSold;                // the decades: a vehicle of the design that is no longer (or not yet) on sale
	bool bEngine = false;
	for (int32 Type : Draft)
	{
		const FWbVmStock* St = Model.StockOf(Type);
		if (!St) { continue; }
		Price += St->Price; Running += St->Running; LengthMm += St->LengthMm;
		if (St->Cargo == TEXT("passengers")) { Seats += St->Capacity; } else if (St->Cargo == TEXT("mail")) { Bags += St->Capacity; }
		else if (St->Capacity > 0) { Goods.FindOrAdd(St->CargoName.ToLower()) += St->Capacity; }
		if (St->Role == TEXT("engine")) { bEngine = true; Top = Top == 0 ? St->TopSpeed : FMath::Min(Top, St->TopSpeed); }
		if (!St->OnSale(Model.Clock.Year) && NotSold.IsEmpty()) { NotSold = St->Name; }
		if (Depot->Mode != 0) { bEngine = true; Top = St->TopSpeed; }      // night 3: it drives, sails or flies itself
	}
	static const TCHAR* const WhatIs[4] = { TEXT("The train"), TEXT("The bus or lorry"), TEXT("The ship"), TEXT("The aircraft") };
	if (Draft.Num() == 0)
	{
		// fleet: nothing picked yet: one line, not an empty section
		static const TCHAR* const Pick[4] = { TEXT("Click an engine or a unit above to start the train."), TEXT("Click a bus or a lorry above."), TEXT("Click a ship above."), TEXT("Click an aircraft above.") };
		RowText(D, L, Y, 22.0f, Pick[FMath::Min<int32>(Depot->Mode, 3)], Small, P->Text3);
		Y += 22.0f;
	}
	else
	{
		D.Text(L, Y + 14.0f, WhatIs[FMath::Min<int32>(Depot->Mode, 3)], Head, P->Text2);
		RowTextRight(D, Rr, Y, 20.0f, (Set.Units == 1 ? FString::Printf(TEXT("%d yd long"), FMath::RoundToInt(LengthMm / 914.4f)) : FString::Printf(TEXT("%d m long"), FMath::RoundToInt(LengthMm / 1000.0f))), FWbFont::W(500, 11.0f, 0.01f), P->Text3);
		Y += 22.0f;
		DrawConsist(MakeId(Win.Id, 800), L, Y, Inner, Draft, &Draft);
		Y += 18.0f + 6.0f;
		TArray<FString> Parts;
		if (Seats > 0) { Parts.Add(FString::Printf(TEXT("%d seats"), Seats)); }
		if (Bags > 0) { Parts.Add(FString::Printf(TEXT("%d mail bags"), Bags)); }
		for (const auto& G : Goods) { Parts.Add(FString::Printf(TEXT("%d t of %s"), G.Value, *G.Key)); }
		FString Sum = Parts.Num() > 0 ? FString::Join(Parts, TEXT(" \u00B7 ")) : FString(TEXT("nothing to carry"));
		if (Top > 0) { Sum += FString::Printf(TEXT(" · %d %s"), Top, *Model.SpeedUnit); }
		RowText(D, L, Y, 20.0f, Sum, Small, P->Text);
		RowTextRight(D, Rr, Y, 20.0f, TEXT("runs for ") + WbFmt::Money(Running) + TEXT(" a year"), Small, P->Text2);
		Y += 20.0f;
		if (!NotSold.IsEmpty())
		{
			Ico(TEXT("warning"), L, Y + 3.0f, 14.0f, P->Warn);
			RowText(D, L + 20.0f, Y, 20.0f, NotSold + TEXT(" is no longer sold."), Small, P->Warn);
			if (Hover(FWbRect(L, Y, Inner, 20.0f))) { Tip(FWbRect(L, Y, Inner, 20.0f), FWbTip{ TEXT("Not on sale"), FString(), TEXT("Click it in the train above to take it off, and pick what is on sale instead.") }); }
			Y += 20.0f;
		}
		else if (!bEngine)
		{
			Ico(TEXT("warning"), L, Y + 3.0f, 14.0f, P->Warn);
			RowText(D, L + 20.0f, Y, 20.0f, TEXT("It has no engine yet."), Small, P->Warn);
			Y += 20.0f;
		}
		else if (Seats + Bags == 0 && Goods.Num() == 0)
		{
			Ico(TEXT("warning"), L, Y + 3.0f, 14.0f, P->Warn);
			RowText(D, L + 20.0f, Y, 20.0f, TEXT("It carries nothing yet: add a coach, a van or a wagon."), Small, P->Warn);
			Y += 20.0f;
		}
	}
	// ---- which line it is for, and the button ----
	Y += 8.0f;
	HLine(X, Y, Wd, P->Line);
	{
		const FWbVmLine* Line = Model.Line(DraftLine);
		if (!Line) { DraftLine.Reset(); }
		float Tx = L + RowText(D, L, Y + 1.0f, 40.0f, TEXT("For"), Small, P->Text2) + 6.0f;
		const FString Label = Line ? Line->Name : FString(TEXT("a new line"));
		const float Lw = BtnWidth(Label, nullptr, nullptr, 0);
		const FWbTip Tl{ TEXT("Which line"), FString(), Model.Lines.Num() > 0 ? TEXT("Click to choose one of your lines, or a new one. A train bought for a line is built to that line's design.") : TEXT("The train starts a new line: after buying, click the stations it should call at.") };
		if (Btn(MakeId(Win.Id, 810), FWbRect(Tx, Y + 10.0f, Lw, 22.0f), Label, nullptr, EWbBtn::Default, &Tl, nullptr, 0) && Model.Lines.Num() > 0)
		{
			// New line, then each line in turn.
			int32 At = Model.Lines.IndexOfByPredicate([&](const FWbVmLine& X2) { return X2.Id == DraftLine; });
			At = At == INDEX_NONE ? 0 : At + 1;
			if (Model.Lines.IsValidIndex(At)) { DraftLine = Model.Lines[At].Id; if (Model.Lines[At].Consist.Num() > 0) { Draft = Model.Lines[At].Consist; } }
			else { DraftLine.Reset(); }
		}
		const bool bCan = Draft.Num() > 0 && bEngine && (!Model.Company.bMoneyKnown || Price <= Model.Company.Balance);
		const FString Buy = Draft.Num() > 0 ? TEXT("Buy for ") + WbFmt::Money(Price) : FString(TEXT("Buy"));
		const float Bw = BtnWidth(Buy, TEXT("vehicles"));
		const FWbTip Tb{ TEXT("Buy this train"), FString(), Model.Company.bMoneyKnown && Price > Model.Company.Balance ? TEXT("The company cannot pay for it.") : DraftLine.IsEmpty() ? TEXT("Next you click the two stations it runs between; then it is built here and paid for.") : TEXT("It is built in this depot and comes out when the way is clear.") };
		Mark(TEXT("buy"), FWbRect(X + Wd - 8.0f - Bw, Y + 8.0f, Bw, 26.0f));
		if (Btn(MakeId(Win.Id, 811), FWbRect(X + Wd - 8.0f - Bw, Y + 8.0f, Bw, 26.0f), Buy, TEXT("vehicles"), bCan ? EWbBtn::Primary : EWbBtn::Default, &Tb))
		{
			FWbUiAction A;
			A.Type = EWbAct::BuyTrain; A.A = Depot->Id; A.B = DraftLine; A.List = Draft;
			if (Act(A) && !DraftLine.IsEmpty()) { ShowSnack(TEXT("check"), 2, TEXT("Train bought"), TEXT("−") + WbFmt::Money(Price), FString(), FString(), 4.0f); }
		}
	}
	Y += 41.0f;
	// ---- trains waiting inside ----
	if (Depot->Trains.Num() > 0)
	{
		HLine(X, Y, Wd, P->Line);
		Y += 1.0f + 8.0f;
		D.Text(L, Y + 14.0f, TEXT("In the depot"), Head, P->Text2);
		Y += 22.0f;
		for (int32 i = 0; i < Depot->Trains.Num(); ++i)
		{
			const FWbVmVehicle* V = Model.Vehicle(Depot->Trains[i]);
			if (!V) { continue; }
			const FWbRect R(X, Y, Wd, 26.0f);
			bool bHover = false, bHeld = false;
			if (Click(MakeId(Win.Id, 850 + i), R, &bHover, &bHeld)) { Open(TEXT("vehicle"), V->Id); }
			if (bHover) { D.Fill(R, bHeld ? P->Hover : P->Raise); }
			Ico(StateIcon(V->State), L, Y + 5.0f, 16.0f, StateColour(V->State));
			const float Tx = L + 24.0f + RowText(D, L + 24.0f, Y, 26.0f, V->Name, Name, P->Text) + 8.0f;
			RowText(D, Tx, Y, 26.0f, V->Reason.IsEmpty() ? FString(TEXT("Waiting for the way out to be clear")) : V->Reason, Small, P->Text2);
			Y += 26.0f;
		}
		Y += 8.0f;
	}
	return Y - Y0;
}

// ------------------------------------------------------------------------------------------------ the books

float FWbUi::BuildBooks(FWbWindow& Win, float X, float Y0, float Wd)
{
	const FWbVmCompany& C = Model.Company;
	float Y = Y0;
	const float L = X + 10.0f, Rr = X + Wd - 10.0f;
	const float Col2 = Rr, Col1 = Rr - 104.0f;
	const FWbFont Cell = FWbFont::W(400, 13.0f), Strong = FWbFont::W(600, 13.0f), Hf = FWbFont::W(500, 11.0f);
	// header on the well
	D.Fill(FWbRect(X, Y, Wd, 22.0f), P->Well);
	HLine(X, Y + 21.0f, Wd, P->Line);
	RowTextRight(D, Col1, Y, 21.0f, TEXT("This month"), Hf, P->Text);
	RowTextRight(D, Col2, Y, 21.0f, TEXT("Last month"), Hf, P->Text2);
	Y += 22.0f;
	struct FRow { const TCHAR* Label; int64 Now, Last; bool bIncome; const TCHAR* Tip; };
	const FRow Rows[5] = {
		{ TEXT("Fares and mail"), C.Month.Income, C.LastMonth.Income, true, TEXT("What passengers and the post paid on arrival.") },
		{ TEXT("Building"), C.Month.Construction, C.LastMonth.Construction, false, TEXT("Track, earthworks, bridges, tunnels, stations and depots. Taking track up gives a fifth back.") },
		{ TEXT("Trains bought"), C.Month.Vehicles, C.LastMonth.Vehicles, false, TEXT("Engines, coaches and vans.") },
		{ TEXT("Running the trains"), C.Month.Running, C.LastMonth.Running, false, TEXT("Charged at the start of each month for every train in service.") },
		{ TEXT("Upkeep"), C.Month.Upkeep, C.LastMonth.Upkeep, false, TEXT("Track, stations and depots, charged at the start of each month.") },
	};
	for (int32 i = 0; i < 5; ++i)
	{
		const FRow& R = Rows[i];
		const FWbRect Rect(X, Y, Wd, 24.0f);
		if (i > 0) { HLine(L, Y, Wd - 20.0f, P->Line); }
		if (Hover(Rect)) { D.Fill(Rect, P->Raise); Tip(Rect, FWbTip{ R.Label, FString(), R.Tip, FString(), 2 }); }
		RowText(D, L, Y, 24.0f, R.Label, Cell, P->Text);
		auto Amount = [&](int64 V, bool bNow)
		{
			const FWbCol Ink = V == 0 ? P->Text3 : R.bIncome ? P->Pos : (V < 0 ? P->Pos : (bNow ? P->Text : P->Text2));
			return TPair<FString, FWbCol>(R.bIncome ? WbFmt::Money(V, V > 0) : Out(V), Ink);
		};
		const TPair<FString, FWbCol> A = Amount(R.Now, true), B = Amount(R.Last, false);
		RowTextRight(D, Col1, Y, 24.0f, A.Key, FWbFont::W(500, 13.0f), A.Value);
		RowTextRight(D, Col2, Y, 24.0f, B.Key, Cell, B.Value);
		Y += 24.0f;
	}
	// the result
	D.Fill(FWbRect(X, Y, Wd, 26.0f), P->Well);
	HLine(X, Y, Wd, P->LineStrong);
	RowText(D, L, Y + 1.0f, 25.0f, TEXT("Result"), Strong, P->Text);
	const int64 R1 = C.Month.Result(), R2 = C.LastMonth.Result();
	RowTextRight(D, Col1, Y + 1.0f, 25.0f, WbFmt::Money(R1, true), Strong, R1 > 0 ? P->Pos : R1 < 0 ? P->Neg : P->Text);
	RowTextRight(D, Col2, Y + 1.0f, 25.0f, WbFmt::Money(R2, true), Strong, R2 > 0 ? P->Pos : R2 < 0 ? P->Neg : P->Text2);
	Y += 26.0f;
	HLine(X, Y, Wd, P->Line);
	Y += 1.0f + 8.0f;
	// the balance, and how far the month has run
	RowText(D, L, Y, 22.0f, TEXT("In the bank"), Cell, P->Text2);
	RowTextRight(D, Rr, Y, 22.0f, C.bMoneyKnown ? WbFmt::Money(C.Balance) : FString(TEXT("no limit (sandbox)")), FWbFont::W(600, 14.0f), P->Text);
	Y += 22.0f;
	RowText(D, L, Y, 22.0f, FString::Printf(TEXT("Month %d"), C.EconomyMonth + 1), Cell, P->Text2);
	Bar(FWbRect(Rr - 120.0f, Y + 9.0f, 120.0f, 4.0f), 100.0f * C.MonthFrac, 1);
	Y += 22.0f;
	RowText(D, L, Y, 22.0f, TEXT("Since the start"), Cell, P->Text2);
	RowTextRight(D, Rr, Y, 22.0f, TEXT("earned ") + WbFmt::Money(C.Total.Income) + TEXT(" · spent ") + WbFmt::Money(C.Total.Expenses()), FWbFont::W(400, 12.0f), P->Text2);
	Y += 22.0f + 8.0f;
	return Y - Y0;
}

// ------------------------------------------------------------------------------------------------ lines

float FWbUi::BuildLinesReal(FWbWindow& Win, float X, float Y0, float Wd)
{
	float Y = Y0;
	// ---- .winbar: how many, New line ----
	{
		const float By = Y + 7.0f;
		const float NewW = BtnWidth(TEXT("New line"), TEXT("plus"));
		RowText(D, X + 10.0f, Y, 40.0f, Model.Lines.Num() == 0 ? FString(TEXT("No lines yet")) : FString::Printf(TEXT("%d %s"), Model.Lines.Num(), Model.Lines.Num() == 1 ? TEXT("line") : TEXT("lines")), FWbFont::W(400, 12.0f), P->Text2);
		const FWbTip T{ TEXT("New line"), FString(), TEXT("Then click the stations it should call at, in order. Trains are added afterwards.") };
		if (Btn(MakeId(Win.Id, 201), FWbRect(X + Wd - 8.0f - NewW, By, NewW, 26.0f), TEXT("New line"), TEXT("plus"), EWbBtn::Primary, &T))
		{
			FWbUiAction A;
			A.Type = EWbAct::CreateLine;
			Act(A);
		}
		HLine(X, Y + 40.0f, Wd, P->Line);
		Y += 41.0f;
	}
	if (Model.Lines.Num() == 0)
	{
		const FWbFont F = FWbFont::W(400, 12.0f);
		Y += 8.0f;
		RowText(D, X + 10.0f, Y, 20.0f, TEXT("A line is a row of stations that trains run between, round and round."), F, P->Text2);
		Y += 20.0f;
		RowText(D, X + 10.0f, Y, 20.0f, TEXT("Buy a train in a depot, or make a line here first."), F, P->Text3);
		Y += 20.0f + 8.0f;
		return Y - Y0;
	}
	// ---- .table: Line, Trains 58, Load 72, This month 84, Last month 84 ----
	const float ColW[5] = { Wd - 52.0f - 92.0f - 80.0f - 80.0f, 52.0f, 92.0f, 80.0f, 80.0f };
	float ColX[6];
	ColX[0] = X;
	for (int32 i = 0; i < 5; ++i) { ColX[i + 1] = ColX[i] + ColW[i]; }
	{
		D.Fill(FWbRect(X, Y, Wd, 22.0f), P->Well);
		HLine(X, Y + 21.0f, Wd, P->Line);
		static const TCHAR* Heads[5] = { TEXT("Line"), TEXT("Trains"), TEXT("Load"), TEXT("This month"), TEXT("Last month") };
		static const TCHAR* Tips[5] = { TEXT(""), TEXT(""), TEXT("How full its trains are right now: passengers aboard of the seats they have."), TEXT("Earned minus running cost, this month so far."), TEXT("Earned minus running cost, the month before.") };
		const FWbFont F = FWbFont::W(500, 11.0f);
		for (int32 i = 0; i < 5; ++i)
		{
			const FWbRect R(ColX[i], Y, ColW[i], 21.0f);
			if (i >= 2 && Hover(R)) { Tip(R, FWbTip{ Heads[i], FString(), Tips[i] }); }
			if (i == 0) { RowText(D, R.X + 10.0f, Y, 21.0f, Heads[i], F, P->Text2); }
			else { RowTextRight(D, R.R() - 6.0f - (i == 4 ? 4.0f : 0.0f), Y, 21.0f, Heads[i], F, P->Text2); }
		}
		Y += 22.0f;
	}
	int64 SumNow = 0, SumLast = 0;
	int32 SumTrains = 0;
	for (int32 r = 0; r < Model.Lines.Num(); ++r)
	{
		const FWbVmLine& L = Model.Lines[r];
		SumNow += L.Income - L.Cost; SumLast += L.IncomeLast - L.CostLast; SumTrains += L.Vehicles;
		const FWbRect R(X, Y, Wd, 24.0f);
		bool bHover = false, bHeld = false;
		if (Click(MakeId(Win.Id, 300 + r), R, &bHover, &bHeld)) { Open(TEXT("line"), L.Id); }
		bool bOpen = false;
		for (const FWbWindow& O : Windows) { bOpen |= O.Kind == TEXT("line") && O.Key == L.Id && !O.bClosing; }
		if (bOpen) { D.Fill(R, P->Select); D.Fill(FWbRect(X, Y, 2.0f, 24.0f), P->Accent); }
		else if (bHover) { D.Fill(R, bHeld ? P->Hover : P->Raise); }
		if (r + 1 < Model.Lines.Num()) { HLine(X, Y + 23.0f, Wd, P->Line); }
		const float Rh = 23.0f;
		Code(X + 10.0f, Y + (Rh - 14.0f) * 0.5f, L);
		D.PushClip(FWbRect(X, Y, ColX[1] - X - 8.0f, Rh));      // a long name stops short of the next column
		float Tx = X + 35.0f + RowText(D, X + 35.0f, Y, Rh, L.Name, FWbFont::W(500, 13.0f), P->Text) + 8.0f;
		if (L.Stops.Num() < 2) { RowText(D, Tx, Y, Rh, L.Stops.Num() == 0 ? TEXT("no stops yet") : TEXT("needs a second stop"), FWbFont::W(400, 11.0f), P->Warn); }
		D.PopClip();
		const FWbFont Cell = FWbFont::W(400, 12.0f);
		RowTextRight(D, ColX[2] - 6.0f, Y, Rh, FString::FromInt(L.Vehicles), Cell, L.Vehicles > 0 ? P->Text : P->Text3);
		if (L.Seats > 0)
		{
			RowTextRight(D, ColX[3] - 6.0f, Y, Rh, WbFmt::Pct(L.Load), Cell, P->Text);
			Bar(FWbRect(ColX[2] + 6.0f, Y + (Rh - 4.0f) * 0.5f, 26.0f, 4.0f), L.Load, 0);
		}
		else { RowTextRight(D, ColX[3] - 6.0f, Y, Rh, TEXT("—"), Cell, P->Text3); }
		const int64 NowR = L.Income - L.Cost, LastR = L.IncomeLast - L.CostLast;
		RowTextRight(D, ColX[4] - 6.0f, Y, Rh, WbFmt::Money(NowR, true), Cell, NowR > 0 ? P->Pos : NowR < 0 ? P->Neg : P->Text3);
		RowTextRight(D, ColX[5] - 10.0f, Y, Rh, WbFmt::Money(LastR, true), Cell, LastR > 0 ? P->Pos : LastR < 0 ? P->Neg : P->Text3);
		Y += 24.0f;
		// Night 4: a train of the line that cannot reach its next stop: said under the line, with the way to the gap.
		const FWbVmVehicle* Lost = Model.Vehicles.FindByPredicate([&](const FWbVmVehicle& V) { return V.LineId == L.Id && V.State == TEXT("lost"); });
		if (Lost)
		{
			const FWbRect Lr(X, Y, Wd, 24.0f);
			D.Fill(Lr, P->Neg.MulA(0.08f));
			Ico(TEXT("warning"), X + 12.0f, Y + 4.0f, 14.0f, P->Neg);
			const FWbTip Tg{ TEXT("Show the gap"), FString(), TEXT("Takes the camera to where the track breaks.") };
			const float Bw = BtnWidth(TEXT("Show the gap"), nullptr, nullptr, 0);
			D.PushClip(FWbRect(X + 35.0f, Y, Wd - 35.0f - Bw - 16.0f, 24.0f));
			RowText(D, X + 35.0f, Y, 23.0f, WbT(Lost->Name) + TEXT(" · ") + WbT(Lost->StateText), FWbFont::W(500, 12.0f), P->Neg);
			D.PopClip();
			if (Btn(MakeId(Win.Id, 500 + r), FWbRect(X + Wd - 8.0f - Bw, Y + 1.0f, Bw, 22.0f), TEXT("Show the gap"), nullptr, EWbBtn::Default, &Tg, nullptr, 0))
			{
				FWbUiAction A;
				A.Type = EWbAct::ShowGap; A.A = Lost->Id;
				Act(A);
			}
			HLine(X, Y + 23.0f, Wd, P->Line);
			Y += 24.0f;
		}
	}
	{
		D.Fill(FWbRect(X, Y, Wd, 24.0f), P->Well);
		HLine(X, Y, Wd, P->LineStrong);
		const FWbFont F = FWbFont::W(600, 12.0f);
		RowText(D, X + 10.0f, Y + 1.0f, 23.0f, TEXT("All lines"), F, P->Text);
		RowTextRight(D, ColX[2] - 6.0f, Y + 1.0f, 23.0f, WbFmt::Int(SumTrains), F, P->Text);
		RowTextRight(D, ColX[4] - 6.0f, Y + 1.0f, 23.0f, WbFmt::Money(SumNow, true), F, SumNow > 0 ? P->Pos : SumNow < 0 ? P->Neg : P->Text);
		RowTextRight(D, ColX[5] - 10.0f, Y + 1.0f, 23.0f, WbFmt::Money(SumLast, true), F, SumLast > 0 ? P->Pos : SumLast < 0 ? P->Neg : P->Text2);
		Y += 24.0f;
	}
	return Y - Y0;
}

float FWbUi::BuildLineReal(FWbWindow& Win, const FWbVmLine& L, float X, float Y0, float Wd)
{
	float Y = Y0 + 8.0f;
	const float Lx = X + 10.0f, Rr = X + Wd - 10.0f, Inner = Wd - 20.0f;
	const FWbFont Head = FWbFont::W(600, 11.0f, 0.01f), Small = FWbFont::W(400, 12.0f);
	const bool bEditing = LineEdit == L.Id;
	// ---- its name and its colour ----
	{
		FString Name = L.Name;
		Mark(TEXT("line name"), FWbRect(Lx - 6.0f, Y, 200.0f, 26.0f));
		if (TextField(MakeId(Win.Id, 900), FWbRect(Lx - 6.0f, Y, 200.0f, 26.0f), Name, TEXT("Name of the line")))
		{
			FWbUiAction A;
			A.Type = EWbAct::Rename; A.A = TEXT("line"); A.B = L.Id; A.Text = Name;
			Act(A);
		}
		// eight of the design system's line colours
		static const int32 Colours[8] = { 1, 5, 9, 13, 3, 7, 11, 15 };
		for (int32 i = 0; i < 8; ++i)
		{
			const FWbRect Sw(Rr - 8.0f * 20.0f + 20.0f * i + 2.0f, Y + 5.0f, 16.0f, 16.0f);
			bool bHover = false;
			if (Click(MakeId(Win.Id, 910 + i), Sw, &bHover) && Colours[i] != L.Colour)
			{
				FWbUiAction A;
				A.Type = EWbAct::LineColour; A.A = L.Id; A.List.Add(Colours[i]);
				Act(A);
			}
			D.Fill(Sw, Theme.Line(Colours[i]), 8.0f);
			if (Colours[i] == L.Colour) { D.Stroke(Sw.Inset(-2.0f), P->Text, 10.0f, 1.5f, false); }
			else if (bHover) { D.Stroke(Sw.Inset(-2.0f), P->Text3, 10.0f, 1.0f, false); }
		}
		Y += 26.0f + 8.0f;
	}
	HLine(X, Y, Wd, P->Line);
	Y += 1.0f + 8.0f;
	// ---- stops ----
	D.Text(Lx, Y + 14.0f, TEXT("Stops"), Head, P->Text2);
	{
		const TCHAR* Label = bEditing ? TEXT("Done") : L.Stops.Num() == 0 ? TEXT("Choose stops") : TEXT("Add stops");
		const float Bw = BtnWidth(Label, nullptr, nullptr, 0);
		const FWbTip T{ TEXT("Stops"), FString(), TEXT("Click the stations in the world, in the order the trains should call at them.") };
		if (Btn(MakeId(Win.Id, 920), FWbRect(Rr - Bw, Y - 1.0f, Bw, 22.0f), Label, nullptr, bEditing || L.Stops.Num() < 2 ? EWbBtn::Primary : EWbBtn::Default, &T, nullptr, 0))
		{
			if (bEditing) { EndLineEdit(); } else { BeginLineEdit(L.Id); }
		}
		if (L.Stops.Num() > 0 && !bEditing)
		{
			const float Cw = BtnWidth(TEXT("Clear"), nullptr, nullptr, 0);
			if (Btn(MakeId(Win.Id, 921), FWbRect(Rr - Bw - 6.0f - Cw, Y - 1.0f, Cw, 22.0f), TEXT("Clear"), nullptr, EWbBtn::Ghost, nullptr, nullptr, 0))
			{
				FWbUiAction A;
				A.Type = EWbAct::LineClearStops; A.A = L.Id;
				Act(A);
			}
		}
	}
	Y += 24.0f;
	const FWbCol Lc = Theme.Line(L.Colour);
	for (int32 i = 0; i < L.Stops.Num(); ++i)
	{
		if (i > 0) { HLine(Lx, Y, Inner, P->Line); }
		const FWbRect R(X, Y, Wd, 28.0f);
		bool bHover = false;
		if (L.StopIds.IsValidIndex(i) && Click(MakeId(Win.Id, 930 + i), R, &bHover)) { Open(TEXT("station"), L.StopIds[i]); }
		if (bHover) { D.Fill(R, P->Raise); }
		D.Fill(FWbRect(Lx + 2.0f, Y + 6.0f, 16.0f, 16.0f), Lc, 8.0f);
		const FString Num = FString::FromInt(i + 1);
		D.Text(Lx + 10.0f, Y + 6.0f + 12.0f, Num, FWbFont::Tight(10.0f), Theme.DarkInk(L.Colour) ? FWbCol::Hex(0x14181E) : FWbCol(1, 1, 1, 1), 0.5f);
		RowText(D, Lx + 26.0f, Y, 28.0f, L.Stops[i], FWbFont::W(500, 13.0f), P->Text);
		if (L.StopNotes.IsValidIndex(i)) { RowTextRight(D, Rr, Y, 28.0f, L.StopNotes[i], FWbFont::W(400, 11.0f), P->Text2); }
		Y += 28.0f;
	}
	if (L.Stops.Num() < 2)
	{
		// guide (night 4): while its stops are being clicked this is the instruction, calm, not a warning that reads as an error
		if (LineEdit == L.Id) { RowText(D, Lx, Y, 22.0f, L.Stops.Num() == 0 ? TEXT("Click the stations it calls at, in order.") : TEXT("Now click the next station it calls at."), Small, P->Text2); }
		else { RowText(D, Lx, Y, 22.0f, L.Stops.Num() == 0 ? TEXT("No stops yet: a line needs two stations.") : TEXT("One more: a line needs two stations."), Small, P->Warn); }
		Y += 22.0f;
	}
	Y += 8.0f;
	HLine(X, Y, Wd, P->Line);
	Y += 1.0f + 8.0f;
	// ---- its trains ----
	D.Text(Lx, Y + 14.0f, TEXT("Trains"), Head, P->Text2);
	RowTextRight(D, Rr, Y, 20.0f, FString::FromInt(L.Vehicles), FWbFont::W(500, 11.0f, 0.01f), P->Text3);
	Y += 22.0f;
	int32 Row = 0;
	for (const FWbVmVehicle& V : Model.Vehicles)
	{
		if (V.LineId != L.Id) { continue; }
		// Its age beside what it earns: amber once it is past its design life (it costs more to run from then on).
		const FString Age = FString::Printf(TEXT("%d yr"), V.AgeYears);
		const float AgeW = D.TextW(Age, Small);
		const float MoneyW = D.TextW(WbFmt::Money(V.Income, true), Small);
		// Night 5 (the state ran out of the panel): the state wraps in its own column.
		const float NameW = D.TextW(V.Name, FWbFont::W(500, 13.0f));
		const float StateX = Lx + 24.0f + NameW + 8.0f, StateW = FMath::Max(80.0f, Rr - MoneyW - 12.0f - AgeW - 12.0f - StateX);
		TArray<FString> StateLines;
		{
			TArray<FString> Words;
			WbT(V.StateText).ParseIntoArray(Words, TEXT(" "), true);
			FString Ln;
			for (const FString& Wo : Words)
			{
				const FString Try = Ln.IsEmpty() ? Wo : Ln + TEXT(" ") + Wo;
				if (!Ln.IsEmpty() && D.TextW(Try, Small) > StateW) { StateLines.Add(Ln); Ln = Wo; } else { Ln = Try; }
			}
			if (!Ln.IsEmpty()) { StateLines.Add(Ln); }
		}
		const float RowH = 26.0f + 16.0f * FMath::Max(0, StateLines.Num() - 1);
		const FWbRect R(X, Y, Wd, RowH);
		bool bHover = false, bHeld = false;
		if (Click(MakeId(Win.Id, 960 + Row), R, &bHover, &bHeld)) { Open(TEXT("vehicle"), V.Id); }
		if (bHover) { D.Fill(R, bHeld ? P->Hover : P->Raise); }
		Ico(StateIcon(V.State), Lx, Y + 5.0f, 16.0f, StateColour(V.State));
		const float Tx = Lx + 24.0f + RowText(D, Lx + 24.0f, Y, 26.0f, V.Name, FWbFont::W(500, 13.0f), P->Text) + 8.0f;
		for (int32 k = 0; k < StateLines.Num(); ++k) { RowText(D, Tx, Y + 16.0f * k, 26.0f, StateLines[k], Small, P->Text2); }
		RowTextRight(D, Rr, Y, 26.0f, WbFmt::Money(V.Income, true), Small, V.Income > 0 ? P->Pos : P->Text3);
		RowTextRight(D, Rr - MoneyW - 12.0f, Y, 26.0f, Age, Small, V.AgeYears > V.LifeYears ? P->Warn : P->Text3);
		if (Hover(FWbRect(Rr - MoneyW - 12.0f - AgeW, Y, AgeW, 26.0f))) { Tip(FWbRect(Rr - MoneyW - 12.0f - AgeW, Y, AgeW, 26.0f), FWbTip{ TEXT("Age"), FString(), FString::Printf(TEXT("%d of %d years. Past its life it costs 3%% more to run every year."), V.AgeYears, V.LifeYears) }); }
		Y += RowH;
		++Row;
	}
	if (Row == 0)
	{
		RowText(D, Lx, Y, 22.0f, TEXT("No train runs on it yet."), Small, P->Text3);
		Y += 22.0f;
	}
	if (L.Consist.Num() > 0)
	{
		Y += 4.0f;
		RowText(D, Lx, Y, 18.0f, TEXT("Each train is"), FWbFont::W(400, 11.0f), P->Text3);
		Y += 18.0f;
		DrawConsist(MakeId(Win.Id, 990), Lx, Y, Inner, L.Consist, nullptr);
		Y += 18.0f;
	}
	Y += 8.0f;
	HLine(X, Y, Wd, P->Line);
	Y += 1.0f + 8.0f;
	// ---- what it earns ----
	{
		struct FKv { const TCHAR* K; FString V; FWbCol C; };
		const int64 NowR = L.Income - L.Cost, LastR = L.IncomeLast - L.CostLast;
		const FKv Rows[3] = {
			{ TEXT("This month"), WbFmt::Money(L.Income, true) + TEXT(" earned, ") + Out(L.Cost) + TEXT(" to run"), NowR < 0 ? P->Neg : P->Text },
			{ TEXT("Last month"), WbFmt::Money(L.IncomeLast, true) + TEXT(" earned, ") + Out(L.CostLast) + TEXT(" to run"), LastR < 0 ? P->Neg : P->Text },
			{ TEXT("Passengers carried last month"), WbFmt::Int(L.CarriedLast), P->Text } };
		for (const FKv& R : Rows)
		{
			if (FCString::Strcmp(R.K, TEXT("Passengers carried last month")) == 0 && L.CarriedLast == 0 && L.Freight.Num() > 0) { continue; }
			D.Text(Lx, FWbDraw::Baseline(Y, 22.0f, 13.0f), R.K, FWbFont::W(400, 13.0f), P->Text2);
			RowTextRight(D, Rr, Y, 22.0f, R.V, FWbFont::W(500, 13.0f), R.C, 22.0f);
			Y += 22.0f;
		}
		// Goods aboard its trains now, by cargo (slice 2).
		for (const FWbVmCargoOnBoard& F : L.Freight)
		{
			Ico(F.Cargo, Lx, Y + 3.0f, 16.0f, P->Text2);
			D.Text(Lx + 22.0f, FWbDraw::Baseline(Y, 22.0f, 13.0f), F.Name + TEXT(" aboard"), FWbFont::W(400, 13.0f), P->Text2);
			const FString Amount = FString::Printf(TEXT("%d / %d%s"), F.Amount, F.Cap, F.Unit == TEXT("tonne") ? TEXT(" t") : TEXT(""));
			const float Aw = D.TextW(Amount, FWbFont::W(500, 13.0f));
			Bar(FWbRect(Rr - Aw - 8.0f - 64.0f, Y + 9.0f, 64.0f, 4.0f), F.Cap > 0 ? 100.0f * float(F.Amount) / float(F.Cap) : 0.0f);
			RowTextRight(D, Rr, Y, 22.0f, Amount, FWbFont::W(500, 13.0f), P->Text, 22.0f);
			Y += 22.0f;
		}
	}
	Y += 8.0f;
	HLine(X, Y, Wd, P->Line);
	// ---- foot ----
	{
		const float W1 = BtnWidth(TEXT("Add a train"), TEXT("plus"));
		const FWbTip T1{ TEXT("Add a train"), FString(), TEXT("Opens a depot with this line's train design, ready to buy.") };
		if (Btn(MakeId(Win.Id, 400), FWbRect(X + Wd - 8.0f - W1, Y + 7.0f, W1, 26.0f), TEXT("Add a train"), TEXT("plus"), L.Vehicles == 0 && L.Stops.Num() >= 2 ? EWbBtn::Primary : EWbBtn::Default, &T1))
		{
			if (Model.Depots.Num() == 0) { ShowSnack(TEXT("depot"), 0, TEXT("Build a depot beside the track first"), FString(), FString(), TEXT("3"), 5.0f); }
			else
			{
				DraftLine = L.Id;
				if (L.Consist.Num() > 0) { Draft = L.Consist; }
				Open(TEXT("depot"), Model.Depots[0].Id);
			}
		}
		if (L.Vehicles == 0)
		{
			const float W2 = BtnWidth(TEXT("Delete line"), TEXT("trash"));
			if (Btn(MakeId(Win.Id, 401), FWbRect(X + 8.0f, Y + 7.0f, W2, 26.0f), TEXT("Delete line"), TEXT("trash"), EWbBtn::Ghost))
			{
				FWbUiAction A;
				A.Type = EWbAct::DeleteLine; A.A = L.Id;
				if (Act(A)) { if (bEditing) { EndLineEdit(); } Close(Win); }
			}
		}
	}
	Y += 39.0f;
	return Y - Y0;
}

// ------------------------------------------------------------------------------------------------ an industry (slice 2)

float FWbUi::BuildIndustry(FWbWindow& Win, float X, float Y0, float Wd)
{
	// What it makes and takes, last month, as the simulation keeps it: how much a station took away, what came in.
	const FWbVmIndustry* Ind = Model.Industry(Win.Key);
	float Y = Y0 + 8.0f;
	const float L = X + 10.0f, Inner = Wd - 20.0f, Rr = L + Inner;
	const FWbFont Head = FWbFont::W(600, 11.0f, 0.01f), Small = FWbFont::W(400, 11.0f), Body = FWbFont::W(400, 13.0f);
	if (!Ind) { RowText(D, L, Y, 22.0f, TEXT("This industry is gone."), Body, P->Text3); return 38.0f; }
	auto Tonnes = [](int32 N, const FString& Unit) { return Unit == TEXT("tonne") ? FString::Printf(TEXT("%s t"), *WbFmt::Int(N)) : WbFmt::Int(N); };
	bool bAny = false;
	for (const FWbVmIndustry::FFlow& F : Ind->Flows)
	{
		if (!F.bMakes) { continue; }
		if (!bAny) { D.Text(L, Y + 14.0f, TEXT("Makes"), Head, P->Text2); D.Text(Rr, Y + 14.0f, TEXT("last month"), FWbFont::W(500, 11.0f, 0.01f), P->Text3, 1.0f); Y += 22.0f; bAny = true; }
		Ico(F.Cargo, L, Y + 3.0f, 20.0f, P->Text2);
		float Tx = L + 28.0f + RowText(D, L + 28.0f, Y, 26.0f, F.Name, FWbFont::W(600, 13.0f), P->Text) + 8.0f;
		RowText(D, Tx, Y, 26.0f, Tonnes(F.Base, F.Unit) + (Ind->Kind == 1 ? TEXT(" a month at most") : TEXT(" a month")), Small, P->Text3);
		RowTextRight(D, Rr, Y, 26.0f, Tonnes(F.Produced, F.Unit) + TEXT(" made"), FWbFont::W(500, 13.0f), F.Produced > 0 ? P->Text : P->Text3);
		Y += 26.0f;
		// How much of it a station took: the share is the station's rating at work.
		const float Pct = F.Produced > 0 ? 100.0f * float(F.Transported) / float(F.Produced) : 0.0f;
		Bar(FWbRect(L + 28.0f, Y + 6.0f, Inner - 28.0f - 150.0f, 4.0f), Pct, Pct > 0.0f ? 2 : 0);
		RowTextRight(D, Rr, Y - 2.0f, 18.0f, F.Transported > 0 ? FString::Printf(TEXT("%s taken away, %s"), *Tonnes(F.Transported, F.Unit), *WbFmt::Pct(Pct)) : FString(TEXT("no station takes it away")), Small, F.Transported > 0 ? P->Text2 : P->Warn);
		Y += 18.0f + 4.0f;
	}
	bool bTakes = false;
	for (const FWbVmIndustry::FFlow& F : Ind->Flows)
	{
		if (!F.bTakes) { continue; }
		if (!bTakes)
		{
			if (bAny) { Y += 4.0f; HLine(X, Y, Wd, P->Line); Y += 1.0f + 8.0f; }
			D.Text(L, Y + 14.0f, TEXT("Takes"), Head, P->Text2); D.Text(Rr, Y + 14.0f, TEXT("last month"), FWbFont::W(500, 11.0f, 0.01f), P->Text3, 1.0f); Y += 22.0f; bTakes = true;
		}
		Ico(F.Cargo, L, Y + 3.0f, 20.0f, P->Text2);
		float Tx = L + 28.0f + RowText(D, L + 28.0f, Y, 26.0f, F.Name, FWbFont::W(600, 13.0f), P->Text) + 8.0f;
		if (Ind->Kind == 1) { RowText(D, Tx, Y, 26.0f, Tonnes(F.Stock, F.Unit) + TEXT(" in the yard"), Small, P->Text3); }
		RowTextRight(D, Rr, Y, 26.0f, F.Received > 0 ? Tonnes(F.Received, F.Unit) + TEXT(" came in") : FString(TEXT("none came in")), FWbFont::W(500, 13.0f), F.Received > 0 ? P->Text : P->Text3);
		Y += 26.0f;
	}
	if (!Ind->Recipe.IsEmpty())
	{
		Y += 4.0f;
		HLine(X, Y, Wd, P->Line);
		Y += 1.0f + 6.0f;
		const FString Recipe = Ind->Recipe.Left(1).ToUpper() + Ind->Recipe.Mid(1) + TEXT(".");
		RowText(D, L, Y, 20.0f, Recipe, Small, P->Text2);
		Y += 20.0f;
	}
	Y += 4.0f;
	HLine(X, Y, Wd, P->Line);
	Y += 1.0f + 6.0f;
	// How freight reaches it: the one rule the player needs.
	{
		// Wrapped to the window (in the language in use): Inter runs wider than the face this was first set in.
		TArray<FString> Words, Lines;
		WbT(TEXT("A station within 12 tiles collects and delivers, once a train for that cargo calls.")).ParseIntoArray(Words, TEXT(" "), true);
		FString Ln;
		for (const FString& Wo : Words)
		{
			const FString Try = Ln.IsEmpty() ? Wo : Ln + TEXT(" ") + Wo;
			if (!Ln.IsEmpty() && D.TextW(Try, Small) > X + Wd - 12.0f - L) { Lines.Add(Ln); Ln = Wo; } else { Ln = Try; }
		}
		if (!Ln.IsEmpty()) { Lines.Add(Ln); }
		for (const FString& Li : Lines) { RowText(D, L, Y, 18.0f, Li, Small, P->Text3); Y += 18.0f; }
	}
	Y += 8.0f;
	return Y - Y0;
}

