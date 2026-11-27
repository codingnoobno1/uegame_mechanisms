#pragma once
#include "CoreMinimal.h"

#if !UE_SERVER
#include "Styling/SlateBrush.h"
#include "Styling/CoreStyle.h"
#include "Fonts/SlateFontInfo.h"
#endif

/**
 * Tricity Phase 3E Production Visual Identity Tokens
 * Derived directly from user-provided Tricity Main Menu, HUD/Phone/Inventory, and Loading Screen visual references.
 */
namespace TricityUIStyle
{
	// Core Palette
	inline const FLinearColor ObsidianGlass(0.055f, 0.065f, 0.082f, 0.88f);      // #0E1015 @ 88%
	inline const FLinearColor ObsidianSolid(0.040f, 0.048f, 0.062f, 0.96f);      // #0A0C10 @ 96%
	inline const FLinearColor ObsidianCard(0.082f, 0.096f, 0.120f, 0.86f);       // #15181F @ 86%
	inline const FLinearColor ChandigarhGold(0.957f, 0.722f, 0.000f, 1.00f);     // #F4B800
	inline const FLinearColor ChandigarhGoldDim(0.957f, 0.722f, 0.000f, 0.25f);
	inline const FLinearColor TricolorSaffron(1.000f, 0.600f, 0.200f, 1.00f);    // #FF9933
	inline const FLinearColor TricolorWhite(0.970f, 0.975f, 0.985f, 1.00f);      // #F7F9FB
	inline const FLinearColor TricolorGreen(0.075f, 0.533f, 0.031f, 1.00f);      // #138808
	inline const FLinearColor TextPrimary(0.960f, 0.965f, 0.975f, 1.00f);
	inline const FLinearColor TextSecondary(0.660f, 0.700f, 0.760f, 1.00f);
	inline const FLinearColor TextDarkOnGold(0.050f, 0.055f, 0.070f, 1.00f);
	inline const FLinearColor StatusConnected(0.180f, 0.800f, 0.443f, 1.00f);    // #2ECC71
	inline const FLinearColor StatusWarning(0.953f, 0.612f, 0.071f, 1.00f);      // #F39C12
	inline const FLinearColor StatusDanger(0.906f, 0.298f, 0.235f, 1.00f);       // #E74C3C
	inline const FLinearColor BorderSubtle(1.000f, 1.000f, 1.000f, 0.14f);

	// Rarity Colors (matches Image 2 Backpack & Equipped Loadout)
	inline FLinearColor GetRarityColor(const FString& RarityLabel)
	{
		if (RarityLabel.Equals(TEXT("UNCOMMON"), ESearchCase::IgnoreCase)) return FLinearColor(0.180f, 0.800f, 0.443f, 1.0f);
		if (RarityLabel.Equals(TEXT("RARE"), ESearchCase::IgnoreCase))     return FLinearColor(0.176f, 0.549f, 1.000f, 1.0f);
		if (RarityLabel.Equals(TEXT("EPIC"), ESearchCase::IgnoreCase))     return FLinearColor(0.608f, 0.349f, 0.714f, 1.0f);
		if (RarityLabel.Equals(TEXT("KEY"), ESearchCase::IgnoreCase))      return ChandigarhGold;
		return FLinearColor(0.482f, 0.518f, 0.580f, 1.0f); // COMMON
	}

#if !UE_SERVER
	inline FSlateFontInfo MakeBoldFont(int32 Size) { return FCoreStyle::GetDefaultFontStyle("Bold", Size); }
	inline FSlateFontInfo MakeRegularFont(int32 Size) { return FCoreStyle::GetDefaultFontStyle("Regular", Size); }
	inline FSlateFontInfo MakeItalicFont(int32 Size) { return FCoreStyle::GetDefaultFontStyle("BoldItalic", Size); }
#endif
}

#if !UE_SERVER
class UTexture2D;

/** Cached on-demand PNG-to-SlateBrush loader so UI backdrops, real map tiles, and icons load ONCE (zero tick allocation). */
class TRICITYUI_API FTricityRuntimeTextureCache
{
public:
	static FTricityRuntimeTextureCache& Get();
	const FSlateBrush* LoadPngBrushFromDisk(const FString& AbsolutePngPath);
	void ClearCache();

private:
	struct FCachedEntry
	{
		TStrongObjectPtr<UTexture2D> Texture;
		TSharedPtr<FSlateBrush> Brush;
	};
	TMap<FString, FCachedEntry> Entries;
};
#endif
