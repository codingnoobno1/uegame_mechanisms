#pragma once

#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"

class UTexture2D;
struct FSlateBrush;

/** PNG panels for one open comic. The textures live as long as this object, so closing the comic frees them. */
class FTricityComicImages
{
public:
	/** Null when the file can't be read or decoded. */
	const FSlateBrush* Load(const FString& AbsolutePath);
	void Reset() { Entries.Reset(); }

private:
	struct FEntry
	{
		TStrongObjectPtr<UTexture2D> Texture;
		TSharedPtr<FSlateBrush> Brush;
	};
	TMap<FString, FEntry> Entries;
};
