#include "TricityUIStyle.h"

#if !UE_SERVER
#include "Engine/Texture2D.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "TextureResource.h"

FTricityRuntimeTextureCache& FTricityRuntimeTextureCache::Get()
{
	static FTricityRuntimeTextureCache Instance;
	return Instance;
}

const FSlateBrush* FTricityRuntimeTextureCache::LoadPngBrushFromDisk(const FString& AbsolutePngPath)
{
	if (IsRunningDedicatedServer() || AbsolutePngPath.IsEmpty())
	{
		return nullptr;
	}
	const FString NormPath = FPaths::ConvertRelativePathToFull(AbsolutePngPath);
	if (const FCachedEntry* Existing = Entries.Find(NormPath))
	{
		return Existing->Brush.Get();
	}

	TArray<uint8> RawBytes;
	if (!FFileHelper::LoadFileToArray(RawBytes, *NormPath) || RawBytes.Num() == 0)
	{
		return nullptr;
	}

	IImageWrapperModule& ImgMod = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	EImageFormat Fmt = ImgMod.DetectImageFormat(RawBytes.GetData(), RawBytes.Num());
	if (Fmt == EImageFormat::Invalid)
	{
		Fmt = EImageFormat::PNG;
	}
	TSharedPtr<IImageWrapper> Wrapper = ImgMod.CreateImageWrapper(Fmt);
	if (!Wrapper.IsValid() || !Wrapper->SetCompressed(RawBytes.GetData(), RawBytes.Num()))
	{
		return nullptr;
	}

	TArray<uint8> UncompressedBGRA;
	if (!Wrapper->GetRaw(ERGBFormat::BGRA, 8, UncompressedBGRA))
	{
		return nullptr;
	}

	const int32 W = Wrapper->GetWidth();
	const int32 H = Wrapper->GetHeight();
	if (W <= 0 || H <= 0) return nullptr;

	UTexture2D* Tex = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8);
	if (!Tex || !Tex->GetPlatformData() || Tex->GetPlatformData()->Mips.Num() == 0)
	{
		return nullptr;
	}

	void* MipData = Tex->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(MipData, UncompressedBGRA.GetData(), UncompressedBGRA.Num());
	Tex->GetPlatformData()->Mips[0].BulkData.Unlock();
	Tex->SRGB = true;
	Tex->UpdateResource();

	TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
	Brush->SetResourceObject(Tex);
	Brush->ImageSize = FVector2D(static_cast<float>(W), static_cast<float>(H));
	Brush->DrawAs = ESlateBrushDrawType::Image;

	FCachedEntry Entry;
	Entry.Texture.Reset(Tex);
	Entry.Brush = Brush;
	Entries.Add(NormPath, MoveTemp(Entry));
	return Entries[NormPath].Brush.Get();
}

void FTricityRuntimeTextureCache::ClearCache()
{
	Entries.Reset();
}
#endif
