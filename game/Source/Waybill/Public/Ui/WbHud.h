// The interface of step 1a (docs/steps/1a section 11, sketch art/2d/reboot/ui_top_light): one slim light bar at the
// top (Rail, Land, Train, Undo, Redo, the three speeds, New map, Settings), the active group's tools in a strip under
// it, tooltips with hotkeys, the tag at the pointer, the hint line at the bottom, the tile under the pointer outlined,
// the plain main menu and Settings. Drawn with the interface's draw list (WbUiCore.h) in reference pixels; every text
// goes through the language table at the draw layer.
#pragma once

#include "CoreMinimal.h"
#include "Ui/WbUiCore.h"
#include "Ui/WbUiGlyphs.h"

class UWbGame;
class FSlateWindowElementList;

class WAYBILL_API FWbHud
{
public:
	explicit FWbHud(UWbGame* InGame) : Game(InGame) {}
	bool Init(FString& OutError);
	/** One frame: lays out and draws everything (device size in pixels), then hands the list to Slate. */
	void Paint(FSlateWindowElementList& Out, int32& Layer, const FVector2f& Origin, const FVector2f& DeviceSize, float Dt);

	/** True when the pointer (device pixels) is over a part of the interface (the world must not take a press there). */
	bool WantsPointer(const FVector2f& DevicePx) const;
	/** Mouse on the interface: Kind 1 down, 2 up. True when it took it. */
	bool Mouse(int32 Kind, int32 Btn, const FVector2f& DevicePx);
	/** A control's centre by its id, in device pixels (scripts: "xmouse ui:tool_track"). */
	bool ControlAt(FName Id, FVector2f& OutDevicePx) const;
	float GetScale() const { return Scale; }
	/** Interface size from Settings (percent). */
	void SetUserScale(int32 Pct) { UserScale = FMath::Clamp(Pct, 90, 140) / 100.0f; }
	bool bHidden = false;       // scripts: no interface at all (the clean picture of F8 uses its own switch)
	bool bClean = false;        // F8's clean shot: nothing but the world
	FWbDraw D;
	float W = 0, H = 0;          // reference pixels

	/** A short message over the hint line (Undone, Saved), seconds to show. */
	void Toast(const FString& Text, float Seconds = 2.5f) { ToastText = Text; ToastLeft = Seconds; }
	/** The price of a build rises from where it was built as small text and fades (as TTD shows a cost). World: Unreal units. */
	void AddFloat(const FString& Text, const FVector& World) { Floats.Add({ Text, World, 0.0f }); if (Floats.Num() > 12) { Floats.RemoveAt(0); } }

private:
	struct FCtl { FName Id; FWbRect R; };
	struct FTip { FString Title, Key, Text; };
	bool Button(FName Id, const FWbRect& R, FName Icon, const FString& Label, bool bOn, bool bEnabled, const FTip& Tip, bool bLabelBelow);
	void Bar();
	void Strip();
	void Pointer();
	void HintLine();
	void Menu();
	void Settings();
	void Tooltip();
	void Panel(const FWbRect& R, float Radius = 0.0f);
	float AutoScale(float ViewH) const;

	UWbGame* Game = nullptr;
	FWbUiTheme Theme;
	FWbUiFonts Fonts;
	FWbUiIcons Icons;
	FWbUiImages Images;
	FWbUiGlyphs Glyphs;
	float Scale = 1.0f, UserScale = 1.0f;
	double Now = 0.0;
	TArray<FCtl> Ctls, PrevCtls;
	TArray<FWbRect> Panes, PrevPanes;
	FVector2f MouseRef = FVector2f(-1000, -1000);    // reference pixels
	FName Pressed;
	FName HoverId;
	double HoverSince = 0.0;
	FTip HoverTip;
	FWbRect HoverRect;
	bool bHoverTip = false;
	struct FFloat { FString Text; FVector World; float Age = 0.0f; };
	TArray<FFloat> Floats;
	void FloatTexts(float Dt);
	FString ToastText;
	float ToastLeft = 0.0f;
	float BarBottom = 0.0f;
};
