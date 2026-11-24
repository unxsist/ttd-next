#include "Ui/WbUiGlyphs.h"
#include "WbCommon.h"

#include "Engine/Texture2D.h"
#include "Misc/FileHelper.h"
#include "TextureResource.h"

#if WITH_FREETYPE
#if PLATFORM_COMPILER_HAS_GENERIC_KEYWORD
	#define generic __identifier(generic)
#endif
THIRD_PARTY_INCLUDES_START
#include "ft2build.h"
#include FT_FREETYPE_H
#include FT_OUTLINE_H
THIRD_PARTY_INCLUDES_END
#if PLATFORM_COMPILER_HAS_GENERIC_KEYWORD
	#undef generic
#endif
#endif

struct FWbUiGlyphs::FImpl
{
#if WITH_FREETYPE
	FT_Library Library = nullptr;
	FT_Face Faces[int32(EWbFace::Num)] = {};
#endif
	TArray<uint8> Files[int32(EWbFace::Num)];
};

FWbUiGlyphs::FWbUiGlyphs() : Impl(new FImpl()) {}

FWbUiGlyphs::~FWbUiGlyphs()
{
#if WITH_FREETYPE
	for (FT_Face& Face : Impl->Faces) { if (Face) { FT_Done_Face(Face); Face = nullptr; } }
	if (Impl->Library) { FT_Done_FreeType(Impl->Library); }
#endif
	delete Impl;
}

bool FWbUiGlyphs::Init()
{
#if WITH_FREETYPE
	if (FT_Init_FreeType(&Impl->Library) != 0) { return false; }
	for (int32 i = 0; i < int32(EWbFace::Num); ++i)
	{
		const FString Path = FWbUiTheme::Dir() / TEXT("Fonts") / WbFaceFile(EWbFace(i));     // ticket: the type in force
		if (!FFileHelper::LoadFileToArray(Impl->Files[i], *Path) || FT_New_Memory_Face(Impl->Library, Impl->Files[i].GetData(), FT_Long(Impl->Files[i].Num()), 0, &Impl->Faces[i]) != 0)
		{
			UE_LOG(LogWb, Warning, TEXT("LogWb: interface glyphs: cannot open %s"), *Path);
			return false;
		}
	}
	Reset();
	bReady = true;
	return true;
#else
	return false;
#endif
}

bool FWbUiGlyphs::Reload()
{
#if WITH_FREETYPE
	if (!Impl->Library) { return Init(); }
	for (FT_Face& Face : Impl->Faces) { if (Face) { FT_Done_Face(Face); Face = nullptr; } }
	bReady = false;
	for (int32 i = 0; i < int32(EWbFace::Num); ++i)
	{
		const FString Path = FWbUiTheme::Dir() / TEXT("Fonts") / WbFaceFile(EWbFace(i));
		Impl->Files[i].Reset();
		if (!FFileHelper::LoadFileToArray(Impl->Files[i], *Path) || FT_New_Memory_Face(Impl->Library, Impl->Files[i].GetData(), FT_Long(Impl->Files[i].Num()), 0, &Impl->Faces[i]) != 0) { return false; }
	}
	Reset();
	bReady = true;
	return true;
#else
	return false;
#endif
}

void FWbUiGlyphs::Reset()
{
	Slots.Reset();
	Pixels.SetNumUninitialized(AtlasW * AtlasH * 4);
	// White with zero alpha: the colour of a glyph is its tint, the bitmap is coverage only.
	for (int32 i = 0; i < AtlasW * AtlasH; ++i) { Pixels[i * 4 + 0] = 255; Pixels[i * 4 + 1] = 255; Pixels[i * 4 + 2] = 255; Pixels[i * 4 + 3] = 0; }
	PenX = 1; PenY = 1; RowH = 0;
	bDirty = true;
	bFull = false;
	bNeedFull = true;
}

FWbUiGlyphs::FGlyph FWbUiGlyphs::Get(EWbFace Face, float DevicePx, uint32 GlyphIndex, int32 Quarter)
{
	const uint32 SizeKey = uint32(FMath::RoundToInt(DevicePx * 16.0f));
	const uint64 Key = (uint64(uint32(Face)) << 60) | (uint64(SizeKey & 0xFFFF) << 34) | (uint64(Quarter & 3) << 32) | uint64(GlyphIndex);
	if (const FGlyph* Found = Slots.Find(Key)) { return *Found; }
	FGlyph Out;
#if WITH_FREETYPE
	FT_Face F = Impl->Faces[int32(Face)];
	if (!bReady || !F || bFull) { return Out; }
	// The em in device pixels, unhinted outlines, moved right by a quarter-pixel step before rendering.
	FT_Set_Char_Size(F, 0, FT_F26Dot6(FMath::RoundToInt(float(SizeKey) * 4.0f)), 72, 72);
	if (FT_Load_Glyph(F, GlyphIndex, FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP) != 0) { return Slots.Add(Key, Out); }
	if (F->glyph->format == FT_GLYPH_FORMAT_OUTLINE) { FT_Outline_Translate(&F->glyph->outline, FT_Pos((Quarter & 3) * 16), 0); }
	if (FT_Render_Glyph(F->glyph, FT_RENDER_MODE_NORMAL) != 0) { return Slots.Add(Key, Out); }
	const FT_Bitmap& Bm = F->glyph->bitmap;
	const int32 W = int32(Bm.width), H = int32(Bm.rows);
	Out.bValid = true;
	Out.Left = int16(F->glyph->bitmap_left); Out.Top = int16(F->glyph->bitmap_top);
	Out.W = int16(W); Out.H = int16(H);
	if (W > 0 && H > 0 && Bm.pixel_mode == FT_PIXEL_MODE_GRAY)
	{
		if (PenX + W + 1 > AtlasW) { PenX = 1; PenY += RowH + 1; RowH = 0; }
		if (PenY + H + 1 > AtlasH)
		{
			UE_LOG(LogWb, Warning, TEXT("LogWb: interface glyph atlas is full (%d glyphs)"), Slots.Num());
			bFull = true;
			Out.bValid = false;
			return Out;
		}
		for (int32 y = 0; y < H; ++y)
		{
			const uint8* Src = Bm.buffer + y * Bm.pitch;
			uint8* Dst = Pixels.GetData() + ((PenY + y) * AtlasW + PenX) * 4;
			for (int32 x = 0; x < W; ++x) { Dst[x * 4 + 3] = Src[x]; }
		}
		Out.UV = FBox2f(FVector2f(float(PenX) / AtlasW, float(PenY) / AtlasH), FVector2f(float(PenX + W) / AtlasW, float(PenY + H) / AtlasH));
		PenX += W + 1;
		RowH = FMath::Max(RowH, H);
		bDirty = true;
		DirtyY0 = FMath::Min(DirtyY0, PenY);
		DirtyY1 = FMath::Max(DirtyY1, PenY + H);
	}
#endif
	return Slots.Add(Key, Out);
}

void FWbUiGlyphs::Upload()
{
	if (!bDirty || !bReady) { return; }
	bDirty = false;
	if (!Atlas.IsValid())
	{
		UTexture2D* T = UTexture2D::CreateTransient(AtlasW, AtlasH, PF_B8G8R8A8, TEXT("WbUiGlyphAtlas"));
		T->SRGB = true;
		T->Filter = TF_Nearest;      // drawn texel for pixel
		T->LODGroup = TEXTUREGROUP_UI;
		T->NeverStream = true;
		Atlas.Reset(T);
	}
	// first-view (night of 2026-11-22): the whole atlas (8 MB) only when it is made or reset; afterwards only the rows
	// new glyphs went into. Re-making the texture for every new glyph cost a 20-30 ms frame each time new text came
	// into sight (a town's name, a price, a station's sign): measured with tools/game/scripts/perf_first.txt.
	UTexture2D* T = Atlas.Get();
	if (T && (bNeedFull || !T->GetResource()))
	{
		FTexture2DMipMap& Mip = T->GetPlatformData()->Mips[0];
		void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Data, Pixels.GetData(), Pixels.Num());
		Mip.BulkData.Unlock();
		T->UpdateResource();
		bNeedFull = false;
	}
	else if (T && DirtyY1 > DirtyY0)
	{
		const int32 Y0 = FMath::Clamp(DirtyY0, 0, AtlasH - 1), Rows = FMath::Clamp(DirtyY1, Y0 + 1, AtlasH) - Y0;
		uint8* Copy = static_cast<uint8*>(FMemory::Malloc(SIZE_T(AtlasW) * Rows * 4));
		FMemory::Memcpy(Copy, Pixels.GetData() + SIZE_T(Y0) * AtlasW * 4, SIZE_T(AtlasW) * Rows * 4);
		FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, Y0, 0, 0, AtlasW, Rows);
		T->UpdateTextureRegions(0, 1, Region, uint32(AtlasW * 4), 4, Copy, [](uint8* Src, const FUpdateTextureRegion2D* R) { FMemory::Free(Src); delete R; });
	}
	DirtyY0 = MAX_int32;
	DirtyY1 = -1;
}
