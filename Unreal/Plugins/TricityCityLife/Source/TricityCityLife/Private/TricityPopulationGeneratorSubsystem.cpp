#include "TricityPopulationGeneratorSubsystem.h"
#include "Dom/JsonObject.h"
#include "JsonObjectConverter.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

template<typename TEnum>
TEnum UTricityPopulationGeneratorSubsystem::ParseEnum(FName Name, TEnum Fallback) const
{
    const UEnum* Enum = StaticEnum<TEnum>();
    const int64 Value = Enum ? Enum->GetValueByName(Name) : INDEX_NONE;
    return Value == INDEX_NONE ? Fallback : static_cast<TEnum>(Value);
}

bool UTricityPopulationGeneratorSubsystem::LoadDatasetFromProjectConfig(FString RelativeFilename)
{
    const FString FullPath = FPaths::Combine(FPaths::ProjectConfigDir(), RelativeFilename);
    FString Json;
    if (!FFileHelper::LoadFileToString(Json, *FullPath)) return false;
    FTricityPopulationDataset Parsed;
    if (!FJsonObjectConverter::JsonObjectStringToUStruct(Json, &Parsed, 0, 0)) return false;
    if (Parsed.Schema != TEXT("tricity-population-v1") || Parsed.DatasetId.IsEmpty()) return false;
    Dataset = MoveTemp(Parsed); LoadedDatasetId = Dataset.DatasetId; return true;
}

void UTricityPopulationGeneratorSubsystem::SetDensity(ETricityPopulationDensity NewDensity) { Density = NewDensity; }

FTricityPopulationBudget UTricityPopulationGeneratorSubsystem::GetBudget() const
{
    FTricityPopulationBudget B;
    switch (Density)
    {
        case ETricityPopulationDensity::VeryLow: B.StatisticalPopulation = 25000; B.LightweightIndividuals = 500; B.MaximumFullActors = 24; B.MaximumVisibleCrowd = 50; break;
        case ETricityPopulationDensity::Low: B.StatisticalPopulation = 100000; B.LightweightIndividuals = 2000; B.MaximumFullActors = 48; B.MaximumVisibleCrowd = 100; break;
        case ETricityPopulationDensity::Moderate: B.StatisticalPopulation = 500000; B.LightweightIndividuals = 10000; B.MaximumFullActors = 96; B.MaximumVisibleCrowd = 220; break;
        case ETricityPopulationDensity::High: B.StatisticalPopulation = 1500000; B.LightweightIndividuals = 25000; B.MaximumFullActors = 160; B.MaximumVisibleCrowd = 400; break;
        case ETricityPopulationDensity::VeryHigh: B.StatisticalPopulation = 10000000; B.LightweightIndividuals = 50000; B.MaximumFullActors = 256; B.MaximumVisibleCrowd = 700; break;
        case ETricityPopulationDensity::IndianScale: B.StatisticalPopulation = 1500000000LL; B.LightweightIndividuals = 100000; B.MaximumFullActors = 384; B.MaximumVisibleCrowd = 1200; break;
    }
    return B;
}

FName UTricityPopulationGeneratorSubsystem::PickWeighted(const TArray<FTricityWeightedName>& Options, FRandomStream& Random, FName Fallback) const
{
    float Total = 0.0f; for (const FTricityWeightedName& O : Options) Total += FMath::Max(0.0f, O.Weight);
    if (Total <= 0.0f) return Fallback;
    float Pick = Random.FRandRange(0.0f, Total);
    for (const FTricityWeightedName& O : Options) { Pick -= FMath::Max(0.0f, O.Weight); if (Pick <= 0.0f) return O.Name; }
    return Fallback;
}

TArray<ETricityLanguage> UTricityPopulationGeneratorSubsystem::GenerateLanguages(ETricityRegionalBackground Region, FRandomStream& Random) const
{
    TArray<ETricityLanguage> Out;
    const FString RegionName = StaticEnum<ETricityRegionalBackground>()->GetNameStringByValue(static_cast<int64>(Region));
    const FTricityWeightedList* List = Dataset.LanguagesByRegion.Find(RegionName);
    if (List)
    {
        Out.Add(ParseEnum<ETricityLanguage>(PickWeighted(List->Options, Random, TEXT("Hindi")), ETricityLanguage::Hindi));
        if (Random.FRand() < 0.65f) Out.AddUnique(ETricityLanguage::Hindi);
        if (Random.FRand() < 0.55f) Out.AddUnique(ETricityLanguage::English);
    }
    else Out = { ETricityLanguage::Hindi, ETricityLanguage::English };
    return Out;
}

void UTricityPopulationGeneratorSubsystem::GenerateIndependentTraits(FTricityGeneratedPerson& P, FRandomStream& Random) const
{
    P.AcademicAptitude01 = FMath::Clamp(Random.FRandRange(0.15f, 0.95f), 0.0f, 1.0f);
    P.EmotionalAwareness01 = FMath::Clamp(Random.FRandRange(0.1f, 0.95f), 0.0f, 1.0f);
    P.StreetAwareness01 = FMath::Clamp(Random.FRandRange(0.05f, 0.95f), 0.0f, 1.0f);
    const int32 TraitCount = Random.RandRange(2, 5);
    for (int32 I = 0; I < TraitCount; ++I)
    {
        const FName Pick = PickWeighted(Dataset.PersonalityTraits, Random, TEXT("Practical"));
        P.PersonalityTraits.AddUnique(ParseEnum<ETricityPersonalityTrait>(Pick, ETricityPersonalityTrait::Practical));
    }
    const int32 SkillCount = Random.RandRange(2, 5);
    for (int32 I = 0; I < SkillCount; ++I)
    {
        FTricitySkillRating Skill;
        Skill.Domain = static_cast<ETricitySkillDomain>(Random.RandRange(0, static_cast<int32>(ETricitySkillDomain::Agriculture)));
        Skill.Proficiency01 = Random.FRandRange(0.15f, 0.9f);
        if (!P.Skills.ContainsByPredicate([&](const FTricitySkillRating& S) { return S.Domain == Skill.Domain; })) P.Skills.Add(Skill);
    }
}

FTricityGeneratedPerson UTricityPopulationGeneratorSubsystem::GeneratePerson(ETricityNpcArchetype Archetype, int32 Seed, FName InstitutionId, FName HomeDistrictId) const
{
    FRandomStream Random(Seed);
    FTricityGeneratedPerson P;
    P.DeterministicSeed = Seed;
    P.PersistentId = FGuid(Random.RandHelper(MAX_int32), Random.RandHelper(MAX_int32), Random.RandHelper(MAX_int32), Random.RandHelper(MAX_int32));
    P.Archetype = Archetype; P.InstitutionId = InstitutionId; P.HomeDistrictId = HomeDistrictId;
    P.Representation = ETricityPopulationRepresentation::LightweightIndividual;
    P.RegionalBackground = ParseEnum<ETricityRegionalBackground>(PickWeighted(Dataset.RegionalBackgrounds, Random, TEXT("ChandigarhTricity")), ETricityRegionalBackground::ChandigarhTricity);
    P.FaithPresentation = ParseEnum<ETricityFaithPresentation>(PickWeighted(Dataset.FaithPresentations, Random, TEXT("Unspecified")), ETricityFaithPresentation::Unspecified);
    P.Presentation = static_cast<ETricityNpcPresentation>(Random.RandRange(0, 2));
    P.AgeBand = Archetype == ETricityNpcArchetype::UniversityStudent || Archetype == ETricityNpcArchetype::CollegeStudent ? ETricityAgeBand::YoungAdult : ETricityAgeBand::Adult;
    P.Languages = GenerateLanguages(P.RegionalBackground, Random);
    P.VoiceTone = ParseEnum<ETricityVoiceTone>(PickWeighted(Dataset.VoiceTones, Random, TEXT("Warm")), ETricityVoiceTone::Warm);
    P.SkinMelanin01 = FMath::Clamp(Random.FRandRange(0.18f, 0.88f), 0.0f, 1.0f);
    P.VoiceSetId = FName(*FString::Printf(TEXT("Voice_%s_%s"), *StaticEnum<ETricityLanguage>()->GetNameStringByValue(static_cast<int64>(P.Languages[0])), *StaticEnum<ETricityVoiceTone>()->GetNameStringByValue(static_cast<int64>(P.VoiceTone))));
    P.AppearanceSetId = FName(*FString::Printf(TEXT("Appearance_%02d"), FMath::FloorToInt(P.SkinMelanin01 * 10.0f)));
    GenerateIndependentTraits(P, Random);
    return P;
}

FTricityPopulationCohort UTricityPopulationGeneratorSubsystem::GenerateCohort(FName CohortId, ETricityNpcArchetype Archetype, int32 IndividualCount, int64 StatisticalCount, int32 Seed, FName InstitutionId)
{
    FTricityPopulationCohort Cohort; Cohort.CohortId = CohortId; Cohort.Archetype = Archetype; Cohort.StatisticalCount = FMath::Max<int64>(StatisticalCount, IndividualCount);
    const int32 Capped = FMath::Clamp(IndividualCount, 0, GetBudget().LightweightIndividuals);
    Cohort.Individuals.Reserve(Capped);
    for (int32 I = 0; I < Capped; ++I) Cohort.Individuals.Add(GeneratePerson(Archetype, HashCombine(Seed, I), InstitutionId));
    Cohorts.Add(Cohort); return Cohort;
}

void UTricityPopulationGeneratorSubsystem::GenerateUniversityPopulation(FName UniversityId, int32 StudentCount, int32 Seed, TArray<FTricityGeneratedPerson>& OutStudents)
{
    OutStudents.Reset(); const int32 Count = FMath::Clamp(StudentCount, 0, GetBudget().LightweightIndividuals); OutStudents.Reserve(Count);
    for (int32 I = 0; I < Count; ++I) OutStudents.Add(GeneratePerson(ETricityNpcArchetype::UniversityStudent, HashCombine(Seed, I), UniversityId));
}

bool UTricityPopulationGeneratorSubsystem::ValidateIndependenceRules(TArray<FString>& OutIssues) const
{
    OutIssues.Reset();
    if (Dataset.DatasetId.IsEmpty()) OutIssues.Add(TEXT("No population dataset loaded."));
    if (Dataset.SourceCitation.IsEmpty()) OutIssues.Add(TEXT("Dataset has no source citation or design provenance."));
    if (Dataset.RegionalBackgrounds.IsEmpty()) OutIssues.Add(TEXT("No regional weights configured."));
    if (Dataset.PersonalityTraits.IsEmpty()) OutIssues.Add(TEXT("No independent personality distribution configured."));
    return OutIssues.IsEmpty();
}
