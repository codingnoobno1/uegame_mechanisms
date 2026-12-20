#pragma once

#include "CoreMinimal.h"

namespace TricitySaveThumbnail
{
	/** Reads the game viewport (the 3D view; Slate UI is composited later, so menus aren't in it) and encodes a centred crop as PNG. */
	bool CaptureViewportPng(const FIntPoint& Size, TArray<uint8>& OutPng);
}
