#include "TricitySaveThumbnail.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/App.h"
#include "Modules/ModuleManager.h"
#include "UnrealClient.h"

bool TricitySaveThumbnail::CaptureViewportPng(const FIntPoint& Size, TArray<uint8>& OutPng)
{
	OutPng.Reset();
	if (!FApp::CanEverRender() || !GEngine || !GEngine->GameViewport || !GEngine->GameViewport->Viewport)
	{
		return false;
	}
	FViewport* Viewport = GEngine->GameViewport->Viewport;
	const FIntPoint Src = Viewport->GetSizeXY();
	const FIntPoint Dst(FMath::Clamp(Size.X, 16, 1024), FMath::Clamp(Size.Y, 9, 1024));
	if (Src.X < Dst.X || Src.Y < Dst.Y)
	{
		return false;
	}
	TArray<FColor> Pixels;
	if (!Viewport->ReadPixels(Pixels) || Pixels.Num() != Src.X * Src.Y)
	{
		return false;
	}

	// centred crop to the thumbnail aspect, then a box filter down to the thumbnail size
	const double DstAspect = double(Dst.X) / double(Dst.Y);
	int32 CropW = Src.X;
	int32 CropH = FMath::RoundToInt(CropW / DstAspect);
	if (CropH > Src.Y)
	{
		CropH = Src.Y;
		CropW = FMath::RoundToInt(CropH * DstAspect);
	}
	const int32 X0 = (Src.X - CropW) / 2;
	const int32 Y0 = (Src.Y - CropH) / 2;

	TArray<FColor> Out;
	Out.SetNumUninitialized(Dst.X * Dst.Y);
	for (int32 Y = 0; Y < Dst.Y; ++Y)
	{
		const int32 SY0 = Y0 + (Y * CropH) / Dst.Y;
		const int32 SY1 = FMath::Max(SY0 + 1, Y0 + ((Y + 1) * CropH) / Dst.Y);
		for (int32 X = 0; X < Dst.X; ++X)
		{
			const int32 SX0 = X0 + (X * CropW) / Dst.X;
			const int32 SX1 = FMath::Max(SX0 + 1, X0 + ((X + 1) * CropW) / Dst.X);
			uint32 R = 0, G = 0, B = 0, N = 0;
			for (int32 SY = SY0; SY < SY1; ++SY)
			{
				const FColor* Row = Pixels.GetData() + SY * Src.X;
				for (int32 SX = SX0; SX < SX1; ++SX)
				{
					R += Row[SX].R;
					G += Row[SX].G;
					B += Row[SX].B;
					++N;
				}
			}
			N = FMath::Max<uint32>(N, 1);
			Out[Y * Dst.X + X] = FColor(uint8(R / N), uint8(G / N), uint8(B / N), 255);
		}
	}

	IImageWrapperModule& ImageWrapperModule = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	const TSharedPtr<IImageWrapper> Png = ImageWrapperModule.CreateImageWrapper(EImageFormat::PNG);
	if (!Png.IsValid() || !Png->SetRaw(Out.GetData(), Out.Num() * sizeof(FColor), Dst.X, Dst.Y, ERGBFormat::BGRA, 8))
	{
		return false;
	}
	const TArray64<uint8>& Compressed = Png->GetCompressed();
	OutPng.Append(Compressed.GetData(), static_cast<int32>(Compressed.Num()));
	return OutPng.Num() > 0;
}
