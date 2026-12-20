#pragma once

#include "CoreMinimal.h"
#include "TricityCityLifeTypes.h"
#include "TricityPopulationTypes.generated.h"

UENUM(BlueprintType)
enum class ETricityPopulationDensity : uint8
{
    VeryLow,
    Low,
    Moderate,
    High,
    VeryHigh,
    IndianScale
};

UENUM(BlueprintType)
enum class ETricityPopulationRepresentation : uint8
{
    FullActor,
    LightweightIndividual,
    DistrictAggregate
};

UENUM(BlueprintType)
enum class ETricityRegionalBackground : uint8
{
    Unspecified,
    ChandigarhTricity,
    PunjabMalwa,
    PunjabDoaba,
    PunjabMajha,
    Haryana,
    Himachal,
    Jammu,
    KashmirValley,
    Kerala,
    Bihar,
    UttarPradesh,
    Rajasthan,
    DelhiNCR,
    Uttarakhand,
    Bengal,
    Maharashtra,
    Gujarat,
    NorthEastIndia,
    International
};

UENUM(BlueprintType)
enum class ETricityLanguage : uint8
{
    Punjabi,
    Hindi,
    English,
    Haryanvi,
    Malayalam,
    Kashmiri,
    Urdu,
    Bhojpuri,
    Dogri,
    Pahari,
    Bengali,
    Marathi,
    Gujarati,
    Other
};

UENUM(BlueprintType)
enum class ETricityVoiceTone : uint8
{
    Soft,
    Warm,
    Bright,
    Deep,
    Raspy,
    Formal,
    Energetic,
    Reserved,
    Melodic,
    Direct
};

UENUM(BlueprintType)
enum class ETricityPersonalityTrait : uint8
{
    Curious,
    Studious,
    Social,
    Shy,
    Ambitious,
    Practical,
    Creative,
    Athletic,
    Rebellious,
    Compassionate,
    Humorous,
    Romantic,
    RiskTaking,
    Disciplined,
    Opportunistic,
    StreetSmart,
    Nerdy,
    Charismatic,
    Anxious,
    Calm
};

UENUM(BlueprintType)
enum class ETricitySkillDomain : uint8
{
    Academic,
    Language,
    Technology,
    Commerce,
    Leadership,
    Social,
    Driving,
    Mechanical,
    Cooking,
    Healthcare,
    Athletics,
    Arts,
    Music,
    Investigation,
    StreetKnowledge,
    Craft,
    Agriculture
};

USTRUCT(BlueprintType)
struct TRICITYCITYLIFE_API FTricitySkillRating
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) ETricitySkillDomain Domain = ETricitySkillDomain::Academic;
    UPROPERTY(BlueprintReadOnly, meta=(ClampMin="0", ClampMax="1")) float Proficiency01 = 0.0f;
};

USTRUCT(BlueprintType)
struct TRICITYCITYLIFE_API FTricityGeneratedPerson
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly) FGuid PersistentId;
    UPROPERTY(BlueprintReadOnly) int32 DeterministicSeed = 0;
    UPROPERTY(BlueprintReadOnly) ETricityNpcArchetype Archetype = ETricityNpcArchetype::UniversityStudent;
    UPROPERTY(BlueprintReadOnly) ETricityPopulationRepresentation Representation = ETricityPopulationRepresentation::LightweightIndividual;
    UPROPERTY(BlueprintReadOnly) ETricityRegionalBackground RegionalBackground = ETricityRegionalBackground::ChandigarhTricity;
    UPROPERTY(BlueprintReadOnly) ETricityFaithPresentation FaithPresentation = ETricityFaithPresentation::Unspecified;
    UPROPERTY(BlueprintReadOnly) ETricityAgeBand AgeBand = ETricityAgeBand::YoungAdult;
    UPROPERTY(BlueprintReadOnly) ETricityNpcPresentation Presentation = ETricityNpcPresentation::Masculine;
    UPROPERTY(BlueprintReadOnly) TArray<ETricityLanguage> Languages;
    UPROPERTY(BlueprintReadOnly) ETricityVoiceTone VoiceTone = ETricityVoiceTone::Warm;
    UPROPERTY(BlueprintReadOnly, meta=(ClampMin="0", ClampMax="1")) float SkinMelanin01 = 0.5f;
    UPROPERTY(BlueprintReadOnly, meta=(ClampMin="0", ClampMax="1")) float AcademicAptitude01 = 0.5f;
    UPROPERTY(BlueprintReadOnly, meta=(ClampMin="0", ClampMax="1")) float EmotionalAwareness01 = 0.5f;
    UPROPERTY(BlueprintReadOnly, meta=(ClampMin="0", ClampMax="1")) float StreetAwareness01 = 0.5f;
    UPROPERTY(BlueprintReadOnly) TArray<ETricityPersonalityTrait> PersonalityTraits;
    UPROPERTY(BlueprintReadOnly) TArray<FTricitySkillRating> Skills;
    UPROPERTY(BlueprintReadOnly) FName HomeDistrictId;
    UPROPERTY(BlueprintReadOnly) FName InstitutionId;
    UPROPERTY(BlueprintReadOnly) FName VoiceSetId;
    UPROPERTY(BlueprintReadOnly) FName AppearanceSetId;
};

USTRUCT(BlueprintType)
struct TRICITYCITYLIFE_API FTricityPopulationBudget
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) int64 StatisticalPopulation = 0;
    UPROPERTY(BlueprintReadOnly) int32 LightweightIndividuals = 0;
    UPROPERTY(BlueprintReadOnly) int32 MaximumFullActors = 0;
    UPROPERTY(BlueprintReadOnly) int32 MaximumVisibleCrowd = 0;
};

USTRUCT(BlueprintType)
struct TRICITYCITYLIFE_API FTricityPopulationCohort
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) FName CohortId;
    UPROPERTY(BlueprintReadOnly) ETricityNpcArchetype Archetype = ETricityNpcArchetype::OfficeWorker;
    UPROPERTY(BlueprintReadOnly) int64 StatisticalCount = 0;
    UPROPERTY(BlueprintReadOnly) TArray<FTricityGeneratedPerson> Individuals;
};
