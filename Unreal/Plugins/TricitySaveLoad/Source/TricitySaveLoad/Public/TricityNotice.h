// Short on-screen notices ("Saved", "Objective: ...") stacked near the top of the screen. Drawn above the restore
// veil so they read during a sleep fade.

#pragma once

#include "CoreMinimal.h"

namespace TricityNotice
{
	enum class EKind : uint8
	{
		Info,
		Success,
		Warning,
		Story
	};

	TRICITYSAVELOAD_API void Show(const FText& Title, const FText& Body = FText::GetEmpty(), EKind Kind = EKind::Info, float Seconds = 3.5f);
	TRICITYSAVELOAD_API void ClearAll();
}
