#include "Ui/WbUi.h"
#include "Ui/WbUiLang.h"
#include "WbAudioEvents.h"   // sound
#include "WbCommon.h"

#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

// ------------------------------------------------------------------------------------------------ formats

FString WbFmt::Int(int64 N)
{
	const bool bNeg = N < 0;
	FString Digits = FString::Printf(TEXT("%lld"), bNeg ? -N : N), Out;
	for (int32 i = 0; i < Digits.Len(); ++i)
	{
		if (i > 0 && (Digits.Len() - i) % 3 == 0) { Out += TEXT(","); }
		Out += Digits[i];
	}
	return bNeg ? FString(TEXT("−")) + Out : Out;
}

FString WbFmt::Money(int64 N, bool bSigned)
{
	return FString(N < 0 ? TEXT("−") : (bSigned && N > 0) ? TEXT("+") : TEXT("")) + TEXT("£") + Int(N < 0 ? -N : N);
}

FString WbFmt::Compact(int64 N, bool bSigned)
{
	const int64 A = N < 0 ? -N : N;
	if (A < 100000) { return Money(N, bSigned); }
	const FString Sign = N < 0 ? TEXT("−") : (bSigned && N > 0) ? TEXT("+") : TEXT("");
	if (A < 1000000) { return Sign + TEXT("£") + FString::Printf(TEXT("%dk"), FMath::RoundToInt(double(A) / 1000.0)); }
	return Sign + TEXT("£") + (A < 10000000 ? FString::Printf(TEXT("%.2fm"), double(A) / 1e6) : FString::Printf(TEXT("%.1fm"), double(A) / 1e6));
}

FString WbFmt::Pct(float N) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(N)); }

FString WbFmt::Date(int32 Day, int32 Month1, int32 Year)
{
	static const TCHAR* Names[] = { TEXT("Jan"), TEXT("Feb"), TEXT("Mar"), TEXT("Apr"), TEXT("May"), TEXT("Jun"), TEXT("Jul"), TEXT("Aug"), TEXT("Sep"), TEXT("Oct"), TEXT("Nov"), TEXT("Dec") };
	static const TCHAR* NamesNl[] = { TEXT("jan"), TEXT("feb"), TEXT("mrt"), TEXT("apr"), TEXT("mei"), TEXT("jun"), TEXT("jul"), TEXT("aug"), TEXT("sep"), TEXT("okt"), TEXT("nov"), TEXT("dec") };
	return FString::Printf(TEXT("%d %s %d"), Day, (WbLanguage() == TEXT("nl") ? NamesNl : Names)[FMath::Clamp(Month1 - 1, 0, 11)], Year);
}

// ------------------------------------------------------------------------------------------------ stand-in state

namespace
{
	FString JS(const TSharedPtr<FJsonObject>& O, const TCHAR* F) { FString S; if (O.IsValid()) { O->TryGetStringField(F, S); } return S; }
	double JN(const TSharedPtr<FJsonObject>& O, const TCHAR* F, double D = 0.0) { double V = D; if (O.IsValid()) { O->TryGetNumberField(F, V); } return V; }
	bool JB(const TSharedPtr<FJsonObject>& O, const TCHAR* F) { bool V = false; if (O.IsValid()) { O->TryGetBoolField(F, V); } return V; }
	const TArray<TSharedPtr<FJsonValue>>& JA(const TSharedPtr<FJsonObject>& O, const TCHAR* F)
	{
		static const TArray<TSharedPtr<FJsonValue>> Empty;
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		return O.IsValid() && O->TryGetArrayField(F, A) ? *A : Empty;
	}
	TSharedPtr<FJsonObject> JO(const TSharedPtr<FJsonObject>& O, const TCHAR* F)
	{
		const TSharedPtr<FJsonObject>* P = nullptr;
		return O.IsValid() && O->TryGetObjectField(F, P) ? *P : TSharedPtr<FJsonObject>();
	}
	FWbVmWhy ReadWhy(const TSharedPtr<FJsonObject>& O, const FString& Subject)
	{
		FWbVmWhy W;
		W.Subject = Subject; W.Cause = JS(O, TEXT("cause")); W.Detail = JS(O, TEXT("detail"));
		for (const TSharedPtr<FJsonValue>& V : JA(O, TEXT("fixes")))
		{
			const TSharedPtr<FJsonObject> F = V->AsObject();
			FWbVmFix Fix;
			Fix.Label = JS(F, TEXT("label")); Fix.Icon = JS(F, TEXT("icon")); Fix.Cost = JS(F, TEXT("cost")); Fix.Toast = JS(F, TEXT("toast")); Fix.bPrimary = JB(F, TEXT("primary"));
			const TArray<TSharedPtr<FJsonValue>>& Open = JA(F, TEXT("open"));
			if (Open.Num() > 0) { Fix.OpenKind = Open[0]->AsString(); }
			if (Open.Num() > 1) { Fix.OpenKey = Open[1]->AsString(); }
			W.Fixes.Add(Fix);
		}
		return W;
	}
}

bool FWbUiModel::LoadStandIn(const FString& InEra, FString& OutError)
{
	FString Text;
	const FString Path = FWbUiTheme::Dir() / TEXT("proto.json");
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		OutError = TEXT("cannot read ") + Path;
		return false;
	}
	const TSharedPtr<FJsonObject> G = JO(JO(Root, TEXT("eras")), *InEra);
	if (!G.IsValid())
	{
		OutError = TEXT("proto.json has no era ") + InEra;
		return false;
	}
	*this = FWbUiModel();
	Era = InEra;
	const TSharedPtr<FJsonObject> Places = JO(G, TEXT("places"));
	const TSharedPtr<FJsonObject> Co = JO(G, TEXT("company"));
	Company.Name = JS(Co, TEXT("name")); Company.Balance = int64(JN(Co, TEXT("balance"))); Company.YearChange = int64(JN(Co, TEXT("yearChange")));
	const TSharedPtr<FJsonObject> Dt = JO(G, TEXT("date"));
	Clock.Day = int32(JN(Dt, TEXT("d"))); Clock.Month = int32(JN(Dt, TEXT("m"))) + 1; Clock.Year = int32(JN(Dt, TEXT("y")));
	Clock.YearFrac = float(JN(G, TEXT("yearFrac"))); Clock.Season = JS(G, TEXT("season")); Clock.NextSeason = JS(G, TEXT("nextSeason")); Clock.Speed = 1;
	const TSharedPtr<FJsonObject> Gl = JO(G, TEXT("goal"));
	Goal.Title = JS(Gl, TEXT("title")); Goal.Done = int32(JN(Gl, TEXT("done"))); Goal.Of = int32(JN(Gl, TEXT("of"))); Goal.Reward = int64(JN(Gl, TEXT("reward"))); Goal.bThousands = JB(Gl, TEXT("unitK"));
	for (const TSharedPtr<FJsonValue>& V : JA(Gl, TEXT("steps"))) { Goal.Steps.Add(V->AsString()); }
	SpeedUnit = JS(JO(G, TEXT("unit")), TEXT("speed")); PowerUnit = JS(JO(G, TEXT("unit")), TEXT("power"));
	for (const TSharedPtr<FJsonValue>& V : JA(G, TEXT("lines")))
	{
		const TSharedPtr<FJsonObject> L = V->AsObject();
		FWbVmLine Ln;
		Ln.Id = JS(L, TEXT("id")); Ln.Code = JS(L, TEXT("code")); Ln.Name = JS(L, TEXT("name")); Ln.Cargo = JS(L, TEXT("cargo")); Ln.Mode = JS(L, TEXT("mode")); Ln.Issue = JS(L, TEXT("issue"));
		Ln.Colour = int32(JN(L, TEXT("colour"), 12)); Ln.Vehicles = int32(JN(L, TEXT("vehicles"))); Ln.Headway = int32(JN(L, TEXT("headway"))); Ln.Load = float(JN(L, TEXT("load"))); Ln.Profit = int64(JN(L, TEXT("profit")));
		for (const TSharedPtr<FJsonValue>& T : JA(L, TEXT("trend"))) { Ln.Trend.Add(float(T->AsNumber())); }
		for (const TSharedPtr<FJsonValue>& S : JA(L, TEXT("stops"))) { const FString Name = JS(Places, *S->AsString()); Ln.Stops.Add(Name.IsEmpty() ? S->AsString() : Name); }
		Lines.Add(Ln);
	}
	const TSharedPtr<FJsonObject> Vs = JO(G, TEXT("vehicles"));
	if (Vs.IsValid())
	{
		for (const auto& KV : Vs->Values)
		{
			const TSharedPtr<FJsonObject> O = KV.Value->AsObject();
			FWbVmVehicle Veh;
			Veh.Id = JS(O, TEXT("id")); Veh.Name = JS(O, TEXT("name")); Veh.Kind = JS(O, TEXT("kind")); Veh.Model = JS(O, TEXT("model")); Veh.LineId = JS(O, TEXT("line"));
			Veh.State = JS(O, TEXT("state")); Veh.StateText = JS(O, TEXT("stateText")); Veh.Eta = JS(O, TEXT("eta")); Veh.Unit = JS(O, TEXT("unit"));
			Veh.Speed = int32(JN(O, TEXT("speed"))); Veh.MaxSpeed = int32(JN(O, TEXT("maxSpeed"))); Veh.Load = int32(JN(O, TEXT("load"))); Veh.Cap = int32(JN(O, TEXT("cap")));
			Veh.Income = int64(JN(O, TEXT("income"))); Veh.Costs = int64(JN(O, TEXT("costs"))); Veh.ProfitLast = int64(JN(O, TEXT("profitLast")));
			Veh.Reliability = int32(JN(O, TEXT("reliability"))); Veh.Age = int32(JN(O, TEXT("age"))); Veh.Life = int32(JN(O, TEXT("life")));
			Veh.Leg = int32(JN(O, TEXT("leg"))); Veh.LegPos = float(JN(O, TEXT("legPos")));
			for (const TSharedPtr<FJsonValue>& C : JA(O, TEXT("consist")))
			{
				const TSharedPtr<FJsonObject> CO = C->AsObject();
				FWbVmConsist Car;
				Car.Type = JS(CO, TEXT("t")); Car.Name = JS(CO, TEXT("name")); Car.Width = float(JN(CO, TEXT("w"), 30.0)); Car.Load = int32(JN(CO, TEXT("load"))); Car.Cap = int32(JN(CO, TEXT("cap")));
				Veh.Consist.Add(Car);
			}
			for (const TSharedPtr<FJsonValue>& C : JA(O, TEXT("cargo")))
			{
				const TSharedPtr<FJsonObject> CO = C->AsObject();
				FWbVmCargoOnBoard Cg;
				Cg.Cargo = JS(CO, TEXT("cargo")); Cg.Amount = int32(JN(CO, TEXT("amount"))); Cg.To = JS(CO, TEXT("to"));
				Veh.Cargo.Add(Cg);
			}
			for (const TSharedPtr<FJsonValue>& C : JA(O, TEXT("history")))
			{
				const TSharedPtr<FJsonObject> CO = C->AsObject();
				FWbVmYear Y;
				Y.Year = int32(JN(CO, TEXT("y"))); Y.Profit = int64(JN(CO, TEXT("profit"))); Y.bPartial = JB(CO, TEXT("partial"));
				Veh.History.Add(Y);
			}
			for (const TSharedPtr<FJsonValue>& C : JA(O, TEXT("log")))
			{
				const TArray<TSharedPtr<FJsonValue>>& Row = C->AsArray();
				if (Row.Num() == 2) { Veh.Log.Add(TPair<FString, FString>(Row[0]->AsString(), Row[1]->AsString())); }
			}
			Veh.Why = ReadWhy(JO(O, TEXT("why")), Veh.Name);
			Vehicles.Add(Veh);
		}
	}
	const TSharedPtr<FJsonObject> St = JO(G, TEXT("station"));
	Station.Id = JS(St, TEXT("id")); Station.Name = JS(St, TEXT("name")); Station.Town = JS(St, TEXT("town")); Station.Built = int32(JN(St, TEXT("built"))); Station.Platforms = int32(JN(St, TEXT("platforms")));
	for (const TSharedPtr<FJsonValue>& V : JA(St, TEXT("lines"))) { Station.Lines.Add(V->AsString()); }
	for (const TSharedPtr<FJsonValue>& V : JA(St, TEXT("accepts"))) { Station.Accepts.Add(V->AsString()); }
	for (const TSharedPtr<FJsonValue>& V : JA(St, TEXT("cargo")))
	{
		const TSharedPtr<FJsonObject> C = V->AsObject();
		FWbVmStationCargo Cg;
		Cg.Cargo = JS(C, TEXT("cargo")); Cg.Name = JS(C, TEXT("name")); Cg.Unit = JS(C, TEXT("unit")); Cg.Waiting = int32(JN(C, TEXT("waiting")));
		Cg.Rating = C->HasTypedField<EJson::Number>(TEXT("rating")) ? int32(JN(C, TEXT("rating"))) : -1;
		Cg.Was = C->HasTypedField<EJson::Number>(TEXT("was")) ? int32(JN(C, TEXT("was"))) : -1;
		for (const TSharedPtr<FJsonValue>& Cause : JA(C, TEXT("causes")))
		{
			const TArray<TSharedPtr<FJsonValue>>& Row = Cause->AsArray();
			if (Row.Num() == 2) { Cg.Causes.Add(TPair<FString, int32>(Row[0]->AsString(), int32(Row[1]->AsNumber()))); }
		}
		Station.Cargo.Add(Cg);
	}
	Station.Why = ReadWhy(JO(St, TEXT("why")), Station.Name);
	for (const TSharedPtr<FJsonValue>& V : JA(G, TEXT("labels")))
	{
		const TSharedPtr<FJsonObject> L = V->AsObject();
		FWbVmLabel Label;
		Label.Kind = JS(L, TEXT("kind")); Label.Icon = JS(L, TEXT("icon")); Label.Text = JS(L, TEXT("text")); Label.N = JS(L, TEXT("n")); Label.LineId = JS(L, TEXT("code")); Label.Tip = JS(L, TEXT("tip"));
		Label.bWarn = JB(L, TEXT("warn")); Label.U = float(JN(L, TEXT("u"))); Label.V = float(JN(L, TEXT("v")));
		const TArray<TSharedPtr<FJsonValue>>& Open = JA(L, TEXT("open"));
		if (Open.Num() > 0) { Label.OpenKind = Open[0]->AsString(); }
		if (Open.Num() > 1) { Label.OpenKey = Open[1]->AsString(); }
		Labels.Add(Label);
	}
	const TSharedPtr<FJsonObject> Call = JO(G, TEXT("callout"));
	if (Call.IsValid()) { Callout.bValid = true; Callout.Text = JS(Call, TEXT("text")); Callout.Why = JS(Call, TEXT("why")); Callout.U = float(JN(Call, TEXT("u"))); Callout.V = float(JN(Call, TEXT("v"))); }
	auto ReadTools = [&](const TCHAR* Field, TArray<FWbVmTool>& Out)
	{
		for (const TSharedPtr<FJsonValue>& V : JA(Root, Field))
		{
			const TSharedPtr<FJsonObject> T = V->AsObject();
			FWbVmTool Tool;
			Tool.Id = JS(T, TEXT("id")); Tool.Icon = JS(T, TEXT("icon")); Tool.Name = JS(T, TEXT("name")); Tool.Key = JS(T, TEXT("key")); Tool.Desc = JS(T, TEXT("desc")); Tool.Unit = JS(T, TEXT("unit")); Tool.Price = int64(JN(T, TEXT("price")));
			for (const TSharedPtr<FJsonValue>& O : JA(T, TEXT("options")))
			{
				const TArray<TSharedPtr<FJsonValue>>& Row = O->AsArray();
				if (Row.Num() == 3) { FWbVmToolOption Opt; Opt.Icon = Row[0]->AsString(); Opt.Name = Row[1]->AsString(); Opt.Desc = Row[2]->AsString(); Tool.Options.Add(Opt); }
			}
			Out.Add(Tool);
		}
	};
	ReadTools(TEXT("tools"), Tools);
	ReadTools(TEXT("panels"), Panels);
	for (const TSharedPtr<FJsonValue>& V : JA(Root, TEXT("optKeys"))) { OptionKeys.Add(V->AsString()); }
	const TSharedPtr<FJsonObject> Nw = JO(G, TEXT("news"));
	const TArray<TSharedPtr<FJsonValue>>& Stories = JA(Nw, TEXT("stories"));
	if (Stories.Num() > 0) { News.Headline = JS(Stories[0]->AsObject(), TEXT("headline")); }
	News.Kicker = TEXT("The Gazette · ") + WbFmt::Date(Clock.Day, Clock.Month, Clock.Year);
	News.Picture = TEXT("news_") + InEra;
	CatalogueTitle = JS(G, TEXT("catalogueTitle")); PullUnit = JS(G, TEXT("pullUnit"));
	for (const TSharedPtr<FJsonValue>& V : JA(G, TEXT("catalogue")))
	{
		const TSharedPtr<FJsonObject> C = V->AsObject();
		FWbVmCatalogueItem It;
		It.Id = JS(C, TEXT("id")); It.Name = JS(C, TEXT("name")); It.Role = JS(C, TEXT("role")); It.Price = int64(JN(C, TEXT("price"))); It.Running = int64(JN(C, TEXT("running")));
		It.Speed = int32(JN(C, TEXT("speed"))); It.Power = int32(JN(C, TEXT("power"))); It.Pull = int32(JN(C, TEXT("pull"))); It.Reliability = int32(JN(C, TEXT("reliability")));
		It.Life = int32(JN(C, TEXT("life"))); It.Since = int32(JN(C, TEXT("since"))); It.Owned = int32(JN(C, TEXT("owned"))); It.Thumb = int32(JN(C, TEXT("thumb"))); It.bNew = JB(C, TEXT("isNew"));
		Catalogue.Add(It);
	}
	const TSharedPtr<FJsonObject> Fin = JO(G, TEXT("finance"));
	for (const TSharedPtr<FJsonValue>& V : JA(Fin, TEXT("years"))) { Finance.Years.Add(int32(V->AsNumber())); }
	for (const TSharedPtr<FJsonValue>& V : JA(Fin, TEXT("balance"))) { Finance.Balance.Add(int64(V->AsNumber())); }
	for (const TSharedPtr<FJsonValue>& V : JA(Fin, TEXT("rows")))
	{
		const TArray<TSharedPtr<FJsonValue>>& Row = V->AsArray();
		if (Row.Num() == 3)
		{
			FWbVmFinanceRow R;
			R.Label = Row[0]->AsString(); R.bIncome = Row[2]->AsString() == TEXT("in");
			for (const TSharedPtr<FJsonValue>& A : Row[1]->AsArray()) { R.Amounts.Add(int64(A->AsNumber())); }
			Finance.Rows.Add(R);
		}
	}
	Finance.Loan = int64(JN(Co, TEXT("loan"))); Finance.MaxLoan = int64(JN(Co, TEXT("maxLoan"))); Finance.Value = int64(JN(Co, TEXT("value"))); Finance.Interest = int32(JN(Co, TEXT("interest")));
	StandIns.Add(TEXT("everything: the prototype's stand-in state, era ") + InEra);
	return true;
}

// ------------------------------------------------------------------------------------------------ context

bool FWbUi::Init(FString& OutError)
{
	if (!Theme.Load(OutError)) { return false; }
	P = &Theme.P();
	Fonts.Init();
	if (!Icons.Load(Theme, OutError)) { return false; }
	if (!Images.Load(Theme, OutError)) { return false; }
	Glyphs.Init();      // optional: without it text falls back to Slate's whole-pixel glyphs
	if (!Model.LoadStandIn(TEXT("1905"), OutError)) { return false; }
	RegisterWindows();
	if (!bCapture) { LoadLayout(); }      // scripted runs start from the defaults, whatever the player stored
	return true;
}

float FWbUi::AutoScale(float ViewH) const
{
	// 100 % at 1440 lines, in proportion to the screen height, in steps of 5 %, never below 85 % or above 200 %.
	return FMath::Clamp(FMath::RoundToFloat(ViewH / 1440.0f / 0.05f) * 0.05f, 0.85f, 2.0f);
}

void FWbUi::SetUserScale(float Pct)
{
	UserScale = FMath::Clamp(FMath::RoundToFloat(Pct / 5.0f) * 5.0f, 75.0f, 150.0f) / 100.0f;
}

bool FWbUi::WantsMouse(const FVector2f& DevicePos) const
{
	if (Active != 0 || DragWin != 0) { return true; }
	const FVector2f Ref = DevicePos / FMath::Max(Scale, 0.01f);
	for (const FSurface& S : Surfaces)      // the frame last drawn (asked between frames, by the input processor)
	{
		if (S.R.Contains(Ref)) { return true; }
	}
	return false;
}

void FWbUi::BeginSurface(uint32 Id, const FWbRect& R)
{
	FSurface S;
	S.Id = Id; S.R = R;
	Surfaces.Add(S);
	CurSurface = Id;
}

void FWbUi::EndSurface() { CurSurface = 0; }

bool FWbUi::Hover(const FWbRect& R) const
{
	if (Active != 0 || DragWin != 0) { return false; }
	return CurSurface != 0 && HotSurface == CurSurface && R.Contains(In.Mouse) && (!bHitClip || HitClip.Contains(In.Mouse));
}

bool FWbUi::Click(uint32 Id, const FWbRect& R, bool* bOutHover, bool* bOutHeld, int32 Button)
{
	const bool bOver = CurSurface != 0 && HotSurface == CurSurface && R.Contains(In.Mouse) && DragWin == 0 && (!bHitClip || HitClip.Contains(In.Mouse));
	bool bHover = bOver && (Active == 0 || Active == Id);
	bool bClicked = false;
	if (bOver && Active == 0 && In.Pressed[Button])
	{
		Active = Id;
		ActiveSurface = CurSurface;
	}
	const bool bHeld = Active == Id;
	if (bHeld && In.Released[Button])
	{
		bClicked = bOver;
		Active = 0;
	}
	if (Button == 0 && CurSurface != 0 && CurSurface == FocusSurface)
	{
		Focusables.Add(Id);
		if (FocusId == Id && bFocusVisible)
		{
			// Focus: a 2 px accent ring with a 1 px gap in the pane colour.
			D.Stroke(R.Inset(-1.0f), P->PaneFlat, 5.0f, 1.0f, false);
			D.Stroke(R.Inset(-3.0f), P->Accent, 7.0f, 2.0f, false);
			if (FocusActivate == Id) { FocusActivate = 0; bClicked = true; }
		}
	}
	if (bHover) { Cursor = EWbCursor::Hand; }
	if (bHover) { WbAudio::Hover(Id); }              // sound
	if (bClicked) { WbAudio::Ui(EWbSound::Click); }  // sound
	if (bOutHover) { *bOutHover = bHover; }
	if (bOutHeld) { *bOutHeld = bHeld && bOver; }
	return bClicked;
}

float FWbUi::Anim(uint32 Id, float Target, float Ms)
{
	if (bCapture || Ms <= 0.0f) { Anims.Add(Id, Target); return Target; }
	float* V = Anims.Find(Id);
	if (!V) { Anims.Add(Id, Target); return Target; }
	const float Step = Dt * 1000.0f / Ms;
	*V = *V < Target ? FMath::Min(Target, *V + Step) : FMath::Max(Target, *V - Step);
	return *V;
}

void FWbUi::Tip(const FWbRect& R, const FWbTip& T)
{
	if (T.Title.IsEmpty()) { return; }
	bTipWant = true;
	TipWant = T;
	TipWantRect = R;
	TipWantKey = HashCombine(GetTypeHash(T.Title), GetTypeHash(FMath::RoundToInt(R.X) * 4096 + FMath::RoundToInt(R.Y)));
}

void FWbUi::HLine(float X, float Y, float Wd, const FWbCol& C) { D.Fill(FWbRect(X, Y, Wd, 1.0f / Scale), C); }
void FWbUi::VLine(float X, float Y, float Ht, const FWbCol& C) { D.Fill(FWbRect(X, Y, 1.0f / Scale, Ht), C); }

FName FWbUi::IconName(const FString& Name, float Size)
{
	if (Size <= 16.0f)
	{
		const FName Small(*(Name + TEXT("_s")));
		if (Icons.Has(Small)) { return Small; }
	}
	return FName(*Name);
}

FWbCol FWbUi::StateColour(const FString& State, bool bOnImage) const
{
	if (State == TEXT("running")) { return bOnImage ? FWbCol::Hex(0x7BE5A8) : P->Pos; }
	if (State == TEXT("waiting")) { return bOnImage ? FWbCol::Hex(0xFFB27A) : P->Warn; }
	if (State == TEXT("broken") || State == TEXT("lost")) { return P->Neg; }
	return bOnImage ? P->OnImageText : P->Text2;
}

const TCHAR* FWbUi::StateIcon(const FString& State) const
{
	return State == TEXT("running") ? TEXT("running") : State == TEXT("waiting") ? TEXT("waiting") : State == TEXT("loading") ? TEXT("loading") : State == TEXT("broken") ? TEXT("broken") : TEXT("lost");
}

// ------------------------------------------------------------------------------------------------ components

void FWbUi::Pane(const FWbRect& R, bool bOver, float Radius, bool bDeepShadow)
{
	const TArray<FWbShadowLayer>& Shadows = (bOver || bDeepShadow) ? P->ShadowPop : P->Shadow;
	for (const FWbShadowLayer& L : Shadows) { D.Shadow(R, L); }
	D.Stroke(R.Inset(-1.0f), P->EdgeLo, Radius > 0.0f ? Radius + 1.0f : 0.0f, 1.0f, false);
	if (!bOver && bBlur) { D.Blur(R, Radius, Theme.Px(TEXT("blur"), 22.0f)); }
	D.Fill(R, bOver ? P->PaneOver : bBlur ? P->Pane : P->PaneFlat, Radius);
	D.Stroke(R, P->LineStrong, Radius, 1.0f, false);
	HLine(R.X + 1.0f + Radius * 0.5f, R.Y + 1.0f, R.W - 2.0f - Radius, P->EdgeHi);
}

float FWbUi::KeyChipWidth(const FString& Key) const
{
	return FMath::Max(16.0f, D.TextW(Key, Key.Len() == 1 ? FWbFont::W(700, 11.0f) : FWbFont::Tight(10.0f, 0.02f)) + 10.0f);
}

void FWbUi::KeyChip(float X, float Y, const FString& Key, bool bOnAccent)
{
	const float Wd = KeyChipWidth(Key);
	const FWbRect R(X, Y, Wd, 15.0f);
	D.Fill(R, bOnAccent ? FWbCol(0.0f, 0.0f, 0.0f, 0.16f) : P->Well, 2.0f);
	if (!bOnAccent) { D.Stroke(R, P->Line, 2.0f); }
	// Barlow, not the condensed face: at 10 px the condensed Q loses its tail and reads as a nought.
	const FWbFont F = Key.Len() == 1 ? FWbFont::W(700, 11.0f) : FWbFont::Tight(10.0f, 0.02f);
	D.Text(X + Wd * 0.5f, Y + 11.5f, Key, F, bOnAccent ? P->TextOnAccent.MulA(0.8f) : P->Text2, 0.5f);
}

float FWbUi::BtnWidth(const FString& Label, const TCHAR* Icon, const TCHAR* Key, int32 Size) const
{
	const float Pad = Size == 0 ? 8.0f : Size == 2 ? 16.0f : 10.0f;
	const FWbFont F = FWbFont::W(500, Size == 0 ? 11.0f : Size == 2 ? 13.0f : 12.0f);
	float Wd = 2.0f + Pad * 2.0f + D.TextW(Label, F);
	if (Icon) { Wd += 16.0f + 6.0f; }
	if (Key) { Wd += 6.0f + KeyChipWidth(Key) - 4.0f; }
	return Wd;
}

bool FWbUi::Btn(uint32 Id, const FWbRect& R, const FString& Label, const TCHAR* Icon, EWbBtn Style, const FWbTip* T, const TCHAR* Key, int32 Size, bool bOn, bool bDisabled)
{
	bool bHover = false, bHeld = false;
	Marks.Add(Label, R);
	const bool bClicked = !bDisabled && Click(Id, R, &bHover, &bHeld);
	if (bHover && T) { Tip(R, *T); }
	const float Hv = Anim(Id, bHover ? 1.0f : 0.0f, Theme.Ms(TEXT("t-hover"), 80.0f));
	const float Dim = bDisabled ? 0.38f : 1.0f;
	FWbRect B = R;
	if (bHeld) { B.Y += 1.0f; }
	FWbCol Bg = P->Raise, Border = P->Line, Ink = P->Text, IconInk = FWbCol::Mix(P->Text2, P->Text, Hv);
	int32 Weight = 500;
	if (Style == EWbBtn::Primary)
	{
		Bg = bHeld ? P->Accent : FWbCol::Mix(P->Accent, P->AccentHi, Hv); Border = FWbCol(); Ink = P->TextOnAccent; IconInk = P->TextOnAccent; Weight = 600;
	}
	else if (bOn)
	{
		Bg = P->Select; Border = FWbCol(); Ink = P->AccentText; IconInk = P->AccentText;
	}
	else
	{
		if (Style == EWbBtn::Ghost) { Bg = FWbCol(1, 1, 1, 0); Border = FWbCol(); }
		Bg = bHeld ? P->Press : FWbCol::Mix(Bg.A > 0.0f ? Bg : P->Hover.WithA(0.0f), P->Hover, Hv);
		if (Style != EWbBtn::Ghost) { Border = FWbCol::Mix(P->Line, P->LineStrong, Hv); }
		if (Style == EWbBtn::Danger) { Ink = FWbCol::Mix(P->Text, P->Neg, Hv); IconInk = FWbCol::Mix(P->Text2, P->Neg, Hv); }
	}
	D.Fill(B, Bg.MulA(Dim), 4.0f);
	if (Border.A > 0.0f) { D.Stroke(B, Border.MulA(Dim), 4.0f); }
	const float Pad = Size == 0 ? 8.0f : Size == 2 ? 16.0f : 10.0f;
	const float Fs = Size == 0 ? 11.0f : Size == 2 ? 13.0f : 12.0f;
	const FWbFont F = FWbFont::W(Weight, Fs);
	float X = B.X + 1.0f + Pad;
	if (Icon)
	{
		Ico(Icon, X, B.Y + (B.H - 16.0f) * 0.5f, 16.0f, IconInk.MulA(Dim));
		X += 16.0f + 6.0f;
	}
	// line-height: 1: the line box is as high as the font size and centred in the control.
	X += D.Text(X, FWbDraw::Baseline(B.Y + (B.H - Fs) * 0.5f, Fs, Fs), Label, F, Ink.MulA(Dim));
	if (Key) { KeyChip(X + 6.0f, B.Y + (B.H - 15.0f) * 0.5f, Key, Style == EWbBtn::Primary && !bDisabled); }
	return bClicked;
}

bool FWbUi::IconBtn(uint32 Id, const FWbRect& R, const TCHAR* Icon, bool bOn, const FWbTip* T, bool bOnImage, const TCHAR* Badge)
{
	bool bHover = false, bHeld = false;
	const bool bClicked = Click(Id, R, &bHover, &bHeld);
	if (bHover && T) { Tip(R, *T); }
	const float Hv = Anim(Id, bHover ? 1.0f : 0.0f, Theme.Ms(TEXT("t-hover"), 80.0f));
	const float IconSize = R.W >= 28.0f ? 20.0f : 16.0f;
	FWbCol Bg, Ink;
	if (bOnImage)
	{
		Bg = FWbCol::Mix(P->OnImage, FWbCol(40 / 255.0f, 46 / 255.0f, 56 / 255.0f, 0.85f), Hv);
		Ink = bOn ? P->Accent : P->OnImageText;
	}
	else if (bOn)
	{
		Bg = P->Select; Ink = P->AccentText;
	}
	else
	{
		Bg = bHeld ? P->Press : P->Hover.MulA(Hv);
		Ink = FWbCol::Mix(P->Text2, P->Text, Hv);
	}
	D.Fill(R, Bg, 4.0f);
	Ico(Icon, R.X + (R.W - IconSize) * 0.5f, R.Y + (R.H - IconSize) * 0.5f, IconSize, Ink);
	if (Badge)
	{
		const float Tw = D.TextW(Badge, FWbFont(EWbFace::TightSemiBold, 10.0f));
		const float Bw = FMath::Max(14.0f, Tw + 6.0f);
		const FWbRect Dot(R.R() - 1.0f - Bw, R.Y + 1.0f, Bw, 14.0f);
		D.Fill(Dot.Inset(-1.5f), P->PaneFlat, 8.5f);
		D.Fill(Dot, P->Accent, 7.0f);
		D.Text(Dot.X + Bw * 0.5f, Dot.Y + 11.0f, Badge, FWbFont(EWbFace::TightSemiBold, 10.0f), P->TextOnAccent, 0.5f);
	}
	return bClicked;
}

float FWbUi::PillWidth(const FString& Name) const { return 12.0f + D.TextW(Name, FWbFont::W(600, 11.0f)); }

bool FWbUi::Pill(uint32 Id, float X, float Y, const FWbVmLine& L, bool bClick)
{
	const FWbRect R(X, Y, PillWidth(L.Name), 16.0f);
	bool bHover = false;
	const bool bClicked = bClick && Click(Id, R, &bHover);
	const bool bDark = Theme.DarkInk(L.Colour);
	FWbCol Bg = Theme.Line(L.Colour);
	if (bHover) { Bg = FWbCol(FMath::Min(1.0f, Bg.R * 1.12f), FMath::Min(1.0f, Bg.G * 1.12f), FMath::Min(1.0f, Bg.B * 1.12f), 1.0f); }
	D.Fill(R, Bg, 3.0f);
	D.Stroke(R, bDark ? FWbCol(0, 0, 0, 0.14f) : FWbCol(1, 1, 1, 0.14f), 3.0f);
	D.Text(X + 6.0f, Y + 12.0f, L.Name, FWbFont::W(600, 11.0f), bDark ? FWbCol::Hex(0x14181E) : FWbCol(1, 1, 1, 1));
	return bClicked;
}

void FWbUi::Code(float X, float Y, const FWbVmLine& L)
{
	const FWbFont F = FWbFont::Tight(10.0f);
	const float Tw = D.TextW(L.Code, F);
	const float Wd = FMath::Max(18.0f, Tw + 6.0f);
	D.Fill(FWbRect(X, Y, Wd, 14.0f), Theme.Line(L.Colour), 2.0f);
	D.Text(X + Wd * 0.5f, Y + 11.0f, L.Code, F, Theme.DarkInk(L.Colour) ? FWbCol::Hex(0x14181E) : FWbCol(1, 1, 1, 1), 0.5f);
}

float FWbUi::BadgeWidth(const FString& Text) const { return 8.0f + D.TextW(Text.ToUpper(), FWbFont::Tight(10.0f, 0.05f)); }

void FWbUi::Badge(float X, float Y, const FString& Text, int32 Kind)
{
	const FWbCol Ink = Kind == 1 ? P->Pos : Kind == 2 ? P->Neg : Kind == 3 ? P->Warn : Kind == 4 ? P->Text2 : P->AccentText;
	const FWbCol Bg = Kind == 0 ? P->Select : Kind == 4 ? P->Raise : Ink.Wash(0.16f);
	D.Fill(FWbRect(X, Y, BadgeWidth(Text), 14.0f), Bg, 2.0f);
	D.Text(X + 4.0f, Y + 11.0f, Text.ToUpper(), FWbFont::Tight(10.0f, 0.05f), Ink);
}

void FWbUi::Bar(const FWbRect& R, float Pct, int32 Kind, bool bTall)
{
	const float Rad = bTall ? 3.0f : 2.0f;
	D.Fill(R, P->Well, Rad);
	D.Stroke(R, P->Line, Rad);
	const float Wd = R.W * FMath::Clamp(Pct, 0.0f, 100.0f) / 100.0f;
	if (Wd > 0.01f)
	{
		const FWbCol C = Kind == 1 ? P->Accent : Kind == 2 ? P->Pos : Kind == 3 ? P->Neg : Kind == 4 ? P->Warn : P->Text2;
		D.Fill(FWbRect(R.X, R.Y, Wd, R.H), C, 2.0f);
	}
}

void FWbUi::Spark(float X, float Y, const TArray<float>& Values, int32 Kind, bool bZero, float Wd, float Ht)
{
	if (Values.Num() < 2) { return; }
	float Lo = Values[0], Hi = Values[0];
	for (float V : Values) { Lo = FMath::Min(Lo, V); Hi = FMath::Max(Hi, V); }
	if (bZero) { Lo = FMath::Min(Lo, 0.0f); Hi = FMath::Max(Hi, 0.0f); }
	const float Span = (Hi - Lo) != 0.0f ? (Hi - Lo) : 1.0f;
	const int32 N = Values.Num() - 1;
	TArray<FVector2f> Pts;
	for (int32 i = 0; i <= N; ++i)
	{
		Pts.Add(FVector2f(X + (float(i) / N) * (Wd - 3.0f) + 1.0f, Y + Ht - 2.0f - ((Values[i] - Lo) / Span) * (Ht - 4.0f)));
	}
	const FWbCol Stroke = Kind == 1 ? P->Pos : Kind == 2 ? P->Neg : P->Text2;
	const FVector2f End = Pts.Last();
	D.Lines(Pts, Stroke, 1.25f);
	D.Fill(FWbRect(End.X - 1.6f, End.Y - 1.6f, 3.2f, 3.2f), Kind == 0 ? P->Text : Stroke, 1.6f);
}

bool FWbUi::Check(uint32 Id, float X, float Y, bool bOn)
{
	const FWbRect R(X, Y, 14.0f, 14.0f);
	bool bHover = false;
	const bool bClicked = Click(Id, R, &bHover);
	D.Fill(R, bOn ? P->Accent : P->Well, 3.0f);
	if (!bOn) { D.Stroke(R, bHover ? P->Text3 : P->LineStrong, 3.0f); }
	if (bOn) { Ico(TEXT("check"), X + 1.0f, Y + 1.0f, 12.0f, P->TextOnAccent); }
	return bClicked;
}

int32 FWbUi::Tabs(uint32 Id, float X, float Y, float Wd, const TArray<FString>& Labels, int32 Current, bool bMini)
{
	const float RowH = bMini ? 24.0f : 28.0f, TabH = bMini ? 24.0f : 27.0f, Pad = bMini ? 6.0f : 8.0f, Fs = bMini ? 11.0f : 12.0f;
	if (!bMini) { HLine(X, Y + RowH - 1.0f, Wd, P->Line); }
	float Tx = X + (bMini ? 2.0f : 8.0f);
	int32 Result = Current;
	for (int32 i = 0; i < Labels.Num(); ++i)
	{
		const bool bOn = i == Current;
		const FWbFont F = FWbFont::W(bOn ? 600 : 500, Fs);
		const float Tw = D.TextW(Labels[i], F);
		const FWbRect R(Tx, Y, Tw + Pad * 2.0f, TabH);
		bool bHover = false, bHeld = false;
		if (Click(MakeId(Id, uint32(i + 1)), R, &bHover, &bHeld) && !bOn) { Result = i; }
		const float Hv = Anim(MakeId(Id, uint32(i + 100)), bHover ? 1.0f : 0.0f, Theme.Ms(TEXT("t-hover"), 80.0f));
		if (Hv > 0.0f) { D.FillR(R, (bHeld ? P->Hover : P->Raise).MulA(Hv), FVector4f(4.0f, 4.0f, 0.0f, 0.0f)); }
		// The label's 20 px line box is centred in the tab.
		D.Text(Tx + Pad, FWbDraw::Baseline(Y + (TabH - 20.0f) * 0.5f, 20.0f, Fs), Labels[i], F, bOn ? P->Text : FWbCol::Mix(P->Text2, P->Text, Hv));
		const float Un = Anim(MakeId(Id, uint32(i + 200)), bOn ? 1.0f : 0.0f, Theme.Ms(TEXT("t-open"), 140.0f));
		if (Un > 0.0f)
		{
			const float E = Theme.Ease(TEXT("ease-out"), Un);
			const float Full = R.W - Pad * 2.0f, Wn = Full * E;
			D.Fill(FWbRect(Tx + Pad + (Full - Wn) * 0.5f, bMini ? Y + TabH - 3.0f : Y + TabH - 1.0f, Wn, 2.0f), P->Accent, 1.0f);
		}
		Tx += R.W + 2.0f;
	}
	return Result;
}

int32 FWbUi::Seg(uint32 Id, float X, float Y, const TArray<FString>& Labels, const TArray<FString>& IconNames, int32 Value, bool bQuiet, float* OutWidth, const TArray<FWbTip>* Tips, bool bWarn)
{
	const int32 N = FMath::Max(Labels.Num(), IconNames.Num());
	TArray<float> Widths;
	float Total = 6.0f + float(FMath::Max(0, N - 1));
	const FWbFont F5 = FWbFont::W(500, 12.0f), F6 = FWbFont::W(600, 12.0f);
	for (int32 i = 0; i < N; ++i)
	{
		const bool bIcon = IconNames.IsValidIndex(i) && !IconNames[i].IsEmpty();
		const float Min = bIcon ? 28.0f : 26.0f;
		float Wd = 12.0f + (bIcon ? 16.0f : 0.0f) + (Labels.IsValidIndex(i) ? D.TextW(Labels[i], (i == Value) ? F6 : F5) : 0.0f);
		Wd = FMath::Max(Min, Wd);
		Widths.Add(Wd);
		Total += Wd;
	}
	const FWbRect Track(X, Y, Total, 28.0f);
	D.Fill(Track, P->Well, 4.0f);
	D.Stroke(Track, P->Line, 4.0f);
	int32 Result = Value;
	float Bx = X + 3.0f;
	for (int32 i = 0; i < N; ++i)
	{
		const FWbRect R(Bx, Y + 3.0f, Widths[i], 22.0f);
		bool bHover = false, bHeld = false;
		if (Click(MakeId(Id, uint32(i + 1)), R, &bHover, &bHeld)) { Result = i; }
		if (bHover && Tips && Tips->IsValidIndex(i)) { Tip(R, (*Tips)[i]); }
		const bool bOn = i == Value;
		FWbCol Bg, Ink = P->Text2;
		if (bOn) { Bg = bQuiet ? P->Press : (bWarn ? P->Warn : P->Accent); Ink = bQuiet ? P->Text : P->TextOnAccent; }
		else if (bHeld) { Bg = P->Press; Ink = P->Text; }
		else if (bHover) { Bg = P->Hover; Ink = P->Text; }
		D.Fill(R, Bg, 3.0f);
		float Cx = R.X + (R.W - ((IconNames.IsValidIndex(i) && !IconNames[i].IsEmpty() ? 16.0f : 0.0f) + (Labels.IsValidIndex(i) ? D.TextW(Labels[i], bOn ? F6 : F5) : 0.0f))) * 0.5f;
		if (IconNames.IsValidIndex(i) && !IconNames[i].IsEmpty()) { Ico(IconNames[i], Cx, R.Y + 3.0f, 16.0f, Ink); Cx += 16.0f; }
		if (Labels.IsValidIndex(i) && !Labels[i].IsEmpty()) { D.Text(Cx, FWbDraw::Baseline(R.Y + 1.0f, 20.0f, 12.0f), Labels[i], bOn ? F6 : F5, Ink); }
		Bx += Widths[i] + 1.0f;
	}
	if (OutWidth) { *OutWidth = Total; }
	return Result;
}

float FWbUi::ScrollBar(uint32 Id, const FWbRect& View, float ContentH, float Offset)
{
	const float Max = FMath::Max(0.0f, ContentH - View.H);
	if (Max <= 0.0f) { return 0.0f; }
	if (HotSurface == CurSurface && CurSurface != 0 && View.Contains(In.Mouse) && In.Wheel != 0.0f) { Offset -= In.Wheel * 48.0f; }
	const FWbRect Track(View.R() - 10.0f, View.Y, 10.0f, View.H);
	const float ThumbH = FMath::Max(24.0f, View.H * View.H / ContentH);
	float ThumbY = Track.Y + (Track.H - ThumbH) * FMath::Clamp(Offset / Max, 0.0f, 1.0f);
	const FWbRect Thumb(Track.X, ThumbY, 10.0f, ThumbH);
	bool bHover = false, bHeld = false;
	const bool bWas = Held(Id);
	Click(Id, Thumb, &bHover, &bHeld);
	if (Held(Id))
	{
		if (!bWas) { ScrollGrab = In.Mouse.Y - ThumbY; }
		ThumbY = FMath::Clamp(In.Mouse.Y - ScrollGrab, Track.Y, Track.B() - ThumbH);
		Offset = Max * (ThumbY - Track.Y) / FMath::Max(1.0f, Track.H - ThumbH);
	}
	Offset = FMath::Clamp(Offset, 0.0f, Max);
	ThumbY = Track.Y + (Track.H - ThumbH) * (Offset / Max);
	const bool bWide = bHover || Held(Id) || Hover(Track);
	const float Inset = bWide ? 2.0f : 3.0f;
	D.Fill(FWbRect(Track.X + Inset, ThumbY + Inset, 10.0f - 2.0f * Inset, ThumbH - 2.0f * Inset), Held(Id) ? P->Text2 : bWide ? P->Text3 : P->Hover, 5.0f);
	return Offset;
}
