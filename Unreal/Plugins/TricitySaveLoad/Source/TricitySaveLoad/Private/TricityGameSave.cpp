#include "TricityGameSave.h"

#include "Dom/JsonObject.h"
#include "JsonObjectConverter.h"
#include "Misc/Crc.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

const FName UTricityGameSave::NewGameSectionId(TEXT("newgame"));

uint32 UTricityGameSave::ComputePayloadCrc() const
{
	TArray<FName> Keys;
	Sections.GetKeys(Keys);
	Keys.Sort(FNameLexicalLess());
	uint32 Crc = 0;
	for (const FName& Key : Keys)
	{
		const FTricitySaveSection& Section = Sections.FindChecked(Key);
		const FString Line = FString::Printf(TEXT("%s\n%d\n%s\n"), *Key.ToString(), Section.Version, *Section.Json);
		const FTCHARToUTF8 Utf8(*Line);
		Crc = FCrc::MemCrc32(Utf8.Get(), Utf8.Length(), Crc);
	}
	return Crc;
}

void UTricityGameSave::SetSection(FName Id, int32 Version, const TSharedRef<FJsonObject>& Object)
{
	FString Json;
	const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Json);
	FJsonSerializer::Serialize(Object, Writer);
	FTricitySaveSection& Section = Sections.FindOrAdd(Id);
	Section.Version = Version;
	Section.Json = MoveTemp(Json);
}

TSharedPtr<FJsonObject> UTricityGameSave::GetSection(FName Id, int32* OutVersion) const
{
	const FTricitySaveSection* Section = Sections.Find(Id);
	if (!Section)
	{
		return nullptr;
	}
	TSharedPtr<FJsonObject> Object;
	const TSharedRef<TJsonReader<TCHAR>> Reader = TJsonReaderFactory<TCHAR>::Create(Section->Json);
	if (!FJsonSerializer::Deserialize(Reader, Object) || !Object.IsValid())
	{
		return nullptr;
	}
	if (OutVersion)
	{
		*OutVersion = Section->Version;
	}
	return Object;
}

void UTricityGameSave::SetNewGameRequest(const FTricityNewGameRequest& Request)
{
	const TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
	FJsonObjectConverter::UStructToJsonObject(FTricityNewGameRequest::StaticStruct(), &Request, Object);
	SetSection(NewGameSectionId, 1, Object);
}

bool UTricityGameSave::GetNewGameRequest(FTricityNewGameRequest& Out) const
{
	const TSharedPtr<FJsonObject> Object = GetSection(NewGameSectionId);
	return Object.IsValid() && FJsonObjectConverter::JsonObjectToUStruct(Object.ToSharedRef(), FTricityNewGameRequest::StaticStruct(), &Out);
}
