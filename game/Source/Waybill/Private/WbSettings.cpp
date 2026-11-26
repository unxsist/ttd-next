#include "WbSettings.h"
#include "WbCommon.h"
#include "WbTune.h"

#include "Dom/JsonObject.h"
#include "HAL/IConsoleManager.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RHI.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

FString FWbSettings::File()
{
	// A scripted run keeps its own settings file, so a test never changes what the player chose.
	const bool bScript = FParse::Param(FCommandLine::Get(), TEXT("wbscript")) || FCString::Strifind(FCommandLine::Get(), TEXT("wbscript=")) != nullptr;
	return FPaths::ProjectSavedDir() / TEXT("Settings") / (bScript ? TEXT("settings.script.json") : TEXT("settings.json"));
}

void FWbSettings::Load()
{
	// Until the player picks one, the preset follows the graphics card (the player played the night build of 2026-11-22 on High
	// without knowing: every picture the player had been shown was Top).
	Preset = WbGraphics::DefaultPreset();
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *File())) { return; }
	TSharedPtr<FJsonObject> J;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) || !J.IsValid()) { return; }
	int32 V = 0;
	if (J->TryGetNumberField(TEXT("preset"), V)) { Preset = FMath::Clamp(V, 0, 3); }
	J->TryGetStringField(TEXT("language"), Language);
	J->TryGetBoolField(TEXT("allow_90"), bAllow90);
	J->TryGetBoolField(TEXT("steps_off"), bStepsOff);
	J->TryGetBoolField(TEXT("ui_motion"), bUiMotion);     // ui-alive
	J->TryGetBoolField(TEXT("adjust_land"), bAdjustLand);
	if (J->TryGetNumberField(TEXT("ui_scale_pct"), V)) { UiScalePct = FMath::Clamp(V, 90, 140); }
	if (J->TryGetNumberField(TEXT("volume_pct"), V)) { VolumePct = FMath::Clamp(V, 0, 100); }
	J->TryGetBoolField(TEXT("muted"), bMuted);
	if (J->TryGetNumberField(TEXT("music_pct"), V)) { MusicPct = FMath::Clamp(V, 0, 100); }
}

void FWbSettings::Save() const
{
	TSharedRef<FJsonObject> J = MakeShared<FJsonObject>();
	J->SetNumberField(TEXT("preset"), Preset);
	J->SetStringField(TEXT("language"), Language);
	J->SetBoolField(TEXT("allow_90"), bAllow90);
	J->SetBoolField(TEXT("steps_off"), bStepsOff);
	J->SetBoolField(TEXT("ui_motion"), bUiMotion);     // ui-alive
	J->SetBoolField(TEXT("adjust_land"), bAdjustLand);
	J->SetNumberField(TEXT("ui_scale_pct"), UiScalePct);
	J->SetNumberField(TEXT("volume_pct"), VolumePct);
	J->SetBoolField(TEXT("muted"), bMuted);
	J->SetNumberField(TEXT("music_pct"), MusicPct);
	FString Text;
	FJsonSerializer::Serialize(J, TJsonWriterFactory<>::Create(&Text));
	FFileHelper::SaveStringToFile(Text, *File());
}

FString FWbSettings::EffectiveLanguage() const
{
	if (Language == TEXT("en") || Language == TEXT("nl")) { return Language; }
	const FString Sys = FInternationalization::Get().GetCurrentLanguage()->GetTwoLetterISOLanguageName();
	return Sys == TEXT("nl") ? FString(TEXT("nl")) : FString(TEXT("en"));
}

int32 WbGraphics::DefaultPreset()
{
	// By the card's own memory: Top (Lumen) where there is room for it, Medium on a small card. -wbpreset=N overrides.
	int32 Forced = -1;
	if (FParse::Value(FCommandLine::Get(), TEXT("wbpreset="), Forced)) { return FMath::Clamp(Forced, 0, 3); }
	FTextureMemoryStats Stats;
	RHIGetTextureMemoryStats(Stats);
	const int64 Mb = Stats.DedicatedVideoMemory > 0 ? Stats.DedicatedVideoMemory / (1024 * 1024) : 0;
	const int32 P = Mb >= 10000 ? 3 : Mb >= 5500 ? 2 : Mb > 0 ? 1 : 2;
	UE_LOG(LogWb, Display, TEXT("LogWb: graphics card memory %lld MB, default preset %s"), Mb, PresetName(P));
	return P;
}

namespace
{
	void CVar(const TCHAR* Name, const TCHAR* Value)
	{
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name)) { V->Set(Value, ECVF_SetByCode); }
	}
}

const TCHAR* WbGraphics::PresetName(int32 Preset)
{
	static const TCHAR* Names[] = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Top") };
	return Names[FMath::Clamp(Preset, 0, 3)];
}

void WbGraphics::ApplyPreset(int32 Preset)
{
	Preset = FMath::Clamp(Preset, 0, 3);
	// Light: Top uses Lumen (software tracing, no hardware ray tracing); everything else a plain sky light with
	// screen-space ambient occlusion, which a mid-range card runs at 60 fps at 3440 x 1440.
	CVar(TEXT("r.DynamicGlobalIlluminationMethod"), Preset >= 3 ? TEXT("1") : TEXT("0"));
	CVar(TEXT("r.ReflectionMethod"), Preset >= 3 ? TEXT("1") : TEXT("2"));
	CVar(TEXT("r.Lumen.HardwareRayTracing"), TEXT("0"));
	CVar(TEXT("r.AmbientOcclusionLevels"), Preset >= 1 ? TEXT("-1") : TEXT("0"));
	CVar(TEXT("r.SSR.Quality"), Preset >= 2 ? TEXT("2") : Preset == 1 ? TEXT("1") : TEXT("0"));
	// Shadows: virtual shadow maps from High, cascades below.
	CVar(TEXT("r.Shadow.Virtual.Enable"), Preset >= 2 ? TEXT("1") : TEXT("0"));
	CVar(TEXT("r.Shadow.CSM.MaxCascades"), Preset >= 1 ? TEXT("4") : TEXT("2"));
	CVar(TEXT("r.Shadow.MaxResolution"), Preset >= 1 ? TEXT("2048") : TEXT("1024"));
	CVar(TEXT("r.Shadow.DistanceScale"), Preset >= 1 ? TEXT("1.0") : TEXT("0.6"));
	// Anti-aliasing: TSR (4) from Medium, TAA (2) on Low; full resolution except Low (85 %).
	CVar(TEXT("r.AntiAliasingMethod"), Preset >= 1 ? TEXT("4") : TEXT("2"));
	CVar(TEXT("r.ScreenPercentage"), Preset >= 1 ? TEXT("100") : TEXT("85"));
	CVar(TEXT("r.PostProcessAAQuality"), Preset >= 1 ? TEXT("4") : TEXT("3"));
	// s3b-sharp (the notes of step 3b): TSR clamps the history of a pixel that moves a pixel a frame or more to
	// r.TSR.Velocity.WeightClampingSampleCount samples, and every frame's reprojection of that history softens it: a moving
	// wagon loses its chains, stake edges and log ends while a standing one keeps them. 2 keeps them, but shows the
	// butterflies (sprites without motion vectors) as smudges where a wagon has just passed; 3 measured no gain with the
	// steam on. So the engine's 4 stays; fix.tsr_motion_samples overrides it, F7's third step tries 2 (UWbGame::CycleMotionCheck).
	CVar(TEXT("r.TSR.Velocity.WeightClampingSampleCount"), *FString::SanitizeFloat(FWbTune::Get().F(TEXT("fix.tsr_motion_samples"), 4.0f)));
	CVar(TEXT("r.ViewDistanceScale"), Preset >= 2 ? TEXT("1.0") : TEXT("0.7"));
	// The sky (art helper): volumetric clouds, whose shadows drift over the map, from Medium; Lumen bounce light and
	// reflections (the water's) at Top.
	CVar(TEXT("r.VolumetricCloud"), Preset >= 1 ? TEXT("1") : TEXT("0"));
	CVar(TEXT("r.Lumen.Reflections.Allow"), TEXT("1"));
	// look-b: the model-photograph tilt-shift (depth of field, WbSky) from High; Medium and Low keep everything sharp
	CVar(TEXT("r.DepthOfFieldQuality"), Preset >= 2 ? TEXT("2") : TEXT("0"));
	// Look overrides from tune.txt (cvar.<name> = value) win over the preset.
	FWbTune::Get().ForEachPrefixedText(TEXT("cvar."), [](const FString& Name, const FString& Text) { CVar(*Name, *Text); });
	UE_LOG(LogWb, Display, TEXT("LogWb: graphics preset %s"), PresetName(Preset));
}
