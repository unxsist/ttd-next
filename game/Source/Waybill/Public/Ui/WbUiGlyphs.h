// The interface's own glyph bitmaps: every glyph at the exact device size and at four quarter-pixel
// offsets, in a run-time atlas (the same scheme as the icons).
//
// Why: Slate's font cache holds one bitmap per glyph and places it on a whole pixel. A browser places
// glyphs on quarter pixels, which is what keeps the letter gaps of 11 to 13 px type even at linear
// (unrounded) advances. With these bitmaps FWbDraw puts each glyph where the browser does.
// Shaping (which glyphs, what advances, kerning) still comes from Slate's HarfBuzz: FWbTextRun.
#pragma once

#include "CoreMinimal.h"
#include "Ui/WbUiCore.h"

class UTexture2D;

class WAYBILL_API FWbUiGlyphs
{
public:
	FWbUiGlyphs();
	~FWbUiGlyphs();

	/** Opens the six faces of Content/Ui/Fonts. False when FreeType or a file is missing: Slate's glyphs are used then. */
	bool Init();
	bool IsReady() const { return bReady; }

	struct FGlyph { FBox2f UV = FBox2f(FVector2f::ZeroVector, FVector2f::ZeroVector); int16 Left = 0, Top = 0, W = 0, H = 0; bool bValid = false; };
	/** A glyph (the face's glyph index) at a device size, shifted right by Quarter / 4 of a pixel. Rasterised on first use. */
	FGlyph Get(EWbFace Face, float DevicePx, uint32 GlyphIndex, int32 Quarter);
	/** Sends newly rasterised glyphs to the GPU. Call after the frame's draw list has been flushed. */
	void Upload();
	UTexture2D* Texture() const { return Atlas.Get(); }
	void Reset();
	/** ticket round 2: the faces opened again (the type in force changed) and every glyph made anew. */
	bool Reload();
	int32 NumGlyphs() const { return Slots.Num(); }

private:
	struct FImpl;
	FImpl* Impl = nullptr;
	TMap<uint64, FGlyph> Slots;
	TArray<uint8> Pixels;
	int32 AtlasW = 2048, AtlasH = 1024, PenX = 1, PenY = 1, RowH = 0;
	TStrongObjectPtr<UTexture2D> Atlas;
	bool bReady = false, bDirty = false, bFull = false;
	bool bNeedFull = true;                       // first-view: the whole atlas goes up once, then only new rows
	int32 DirtyY0 = MAX_int32, DirtyY1 = -1;
};
