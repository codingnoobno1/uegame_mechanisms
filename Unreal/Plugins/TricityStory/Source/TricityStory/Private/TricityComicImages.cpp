#include "TricityComicImages.h"

#include "Engine/Texture2D.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/FileHelper.h"
#include "Modules/ModuleManager.h"
#include "Styling/SlateBrush.h"
#include "TextureResource.h"
#include "TricityComicTypes.h"

const FSlateBrush* FTricityComicImages::Load(const FString& AbsolutePath)
{
	if (const FEntry* Existing = Entries.Find(AbsolutePath))
	{
		return Existing->Brush.Get();
	}
	FEntry& Entry = Entries.Add(AbsolutePath);

	TArray<uint8> Compressed;
	if (!FFileHelper::LoadFileToArray(Compressed, *AbsolutePath) || Compressed.Num() == 0)
	{
		UE_LOG(LogTricityStory, Warning, TEXT("[TricityComic] can't read %s"), *AbsolutePath);
		return nullptr;
	}
	IImageWrapperModule& ImageWrapperModule = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	const EImageFormat Format = ImageWrapperModule.DetectImageFormat(Compressed.GetData(), Compressed.Num());
	const TSharedPtr<IImageWrapper> Wrapper = Format == EImageFormat::Invalid ? nullptr : ImageWrapperModule.CreateImageWrapper(Format);
	TArray<uint8> Bgra;
	if (!Wrapper.IsValid() || !Wrapper->SetCompressed(Compressed.GetData(), Compressed.Num()) || !Wrapper->GetRaw(ERGBFormat::BGRA, 8, Bgra))
	{
		UE_LOG(LogTricityStory, Warning, TEXT("[TricityComic] can't decode %s"), *AbsolutePath);
		return nullptr;
	}
	const int32 Width = static_cast<int32>(Wrapper->GetWidth());
	const int32 Height = static_cast<int32>(Wrapper->GetHeight());
	UTexture2D* Texture = Width > 0 && Height > 0 ? UTexture2D::CreateTransient(Width, Height, PF_B8G8R8A8) : nullptr;
	if (!Texture || !Texture->GetPlatformData() || Texture->GetPlatformData()->Mips.Num() == 0 || Bgra.Num() != Width * Height * 4)
	{
		UE_LOG(LogTricityStory, Warning, TEXT("[TricityComic] can't make a %dx%d texture for %s"), Width, Height, *AbsolutePath);
		return nullptr;
	}
	FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];
	FMemory::Memcpy(Mip.BulkData.Lock(LOCK_READ_WRITE), Bgra.GetData(), Bgra.Num());
	Mip.BulkData.Unlock();
	Texture->SRGB = true;
	Texture->NeverStream = true;
	Texture->Filter = TF_Bilinear;
	Texture->UpdateResource();

	Entry.Texture.Reset(Texture);
	Entry.Brush = MakeShared<FSlateBrush>();
	Entry.Brush->SetResourceObject(Texture);
	Entry.Brush->ImageSize = FVector2D(Width, Height);
	Entry.Brush->DrawAs = ESlateBrushDrawType::Image;
	return Entry.Brush.Get();
}
