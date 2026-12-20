#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "TricityCityLifeTypes.generated.h"

UENUM(BlueprintType)
enum class ETricityNpcArchetype : uint8
{
    PreschoolChild, PrimaryStudent, SecondaryStudent, CollegeStudent, UniversityStudent,
    CoachingStudent, ExamAspirant, HostelResident, Teacher, SchoolTeacher, Professor,
    ResearchScholar, Librarian, Principal, SchoolBusAttendant,
    OfficeIntern, OfficeWorker, TeamLead, Manager, Executive, Receptionist, SecurityGuard,
    GovernmentClerk, BankEmployee, Accountant, Lawyer, Doctor, Nurse, Pharmacist,
    ShopCustomer, Shopkeeper, StreetVendor, VegetableVendor, FruitVendor, TeaVendor,
    RestaurantCustomer, Waiter, Cook, Chef, DhabaOwner, DeliveryRider, CourierWorker,
    ConstructionLabourer, SkilledTradesperson, Electrician, Plumber, Carpenter, Mechanic,
    AutoRickshawDriver, TaxiDriver, BusDriver, Conductor, SanitationWorker, Gardener,
    DomesticWorker, FactoryWorker, WarehouseWorker, FarmerVisitor,
    PoliceConstable, TrafficPoliceOfficer, PoliceInspector, HonestOfficer, CorruptOfficial,
    CivilVolunteer, Paramedic, Firefighter, Journalist, Photographer, Tourist, Jogger,
    Cyclist, SeniorCitizen, ParentWithChild, ReligiousVisitor, WeddingGuest,
    NightlifePatron, NightShiftWorker, StreetResident, Beggar, SocialWorker,
    SmallBusinessOwner, PropertyDealer, FinancialBroker, MoneyLaunderingSuspect,
    GangAssociate, GangLeader, Informant, Pickpocket, Smuggler, SexWorkerAdult,
    AdultCompanion, LocalPolitician, PoliticalWorker, Protester, Musician, Performer,
    ParkVisitor, LakeVisitor, DogWalker, UnemployedAdult, Socialite, ReturningResident,
    Count UMETA(Hidden)
};

UENUM(BlueprintType)
enum class ETricityAgeBand : uint8 { Child, Teen, YoungAdult, Adult, MiddleAge, Senior };
UENUM(BlueprintType)
enum class ETricityNpcPresentation : uint8 { Masculine, Feminine, Androgynous };
UENUM(BlueprintType)
enum class ETricityFaithPresentation : uint8 { Unspecified, Sikh, Hindu, Muslim, Christian, Jain, Buddhist, Other };
UENUM(BlueprintType)
enum class ETricityClothingStyle : uint8
{
    Everyday, SchoolUniform, CollegeCasual, OfficeFormal, Workwear, PoliceUniform,
    MedicalUniform, HospitalityUniform, Sportswear, TraditionalPunjabi, Turbaned,
    Headscarf, Hijab, Burqa, Ceremonial, Nightlife, WeatherProtective
};

UENUM(BlueprintType)
enum class ETricityNpcLifeState : uint8
{
    Inactive, Spawning, FollowingSchedule, Travelling, Working, Studying, Shopping,
    Socializing, Eating, Resting, Waiting, Reacting, Fleeing, Investigating,
    CommittingCrime, Detained, Injured, Sleeping, Despawning
};

UENUM(BlueprintType)
enum class ETricityNpcNeed : uint8 { Hunger, Thirst, Energy, Toilet, Social, Safety, Comfort, Purpose, Entertainment };

UENUM(BlueprintType)
enum class ETricityNpcAction : uint8
{
    Idle, WalkTo, Wait, Sit, Talk, PhoneCall, TextPhone, Eat, Drink, Shop, Browse,
    Work, Study, Teach, ServeCustomer, Cook, Clean, Repair, Carry, Drive, BoardTransit,
    Exercise, Pray, Perform, Beg, Patrol, DirectTraffic, Investigate, Question,
    ReportCrime, Arrest, AcceptBribe, OfferBribe, Pickpocket, ExchangeContraband,
    LaunderMoney, SolicitAdultClient, Flee, Hide, CallEmergency, HelpInjured,
    Protest, Celebrate, Photograph, WatchEvent, ReturnHome, Sleep
};

USTRUCT(BlueprintType)
struct TRICITYCITYLIFE_API FTricityNpcNeedValue
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite) ETricityNpcNeed Need = ETricityNpcNeed::Hunger;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", ClampMax="1")) float Value01 = 0.0f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) float GrowthPerGameHour = 0.05f;
};

USTRUCT(BlueprintType)
struct TRICITYCITYLIFE_API FTricityNpcScheduleEntry
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", ClampMax="24")) float StartHour = 8.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", ClampMax="24")) float EndHour = 17.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) ETricityNpcAction Action = ETricityNpcAction::Work;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FGameplayTag LocationTag;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName DialogueContext;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", ClampMax="1")) float AttendanceProbability = 1.0f;
};

USTRUCT(BlueprintType)
struct TRICITYCITYLIFE_API FTricityNpcUtilityBehavior
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) ETricityNpcAction Action = ETricityNpcAction::Idle;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) ETricityNpcNeed SatisfiesNeed = ETricityNpcNeed::Comfort;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float BaseScore = 0.1f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float NeedWeight = 1.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float CooldownGameMinutes = 0.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FGameplayTagContainer RequiredTags;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FGameplayTagContainer BlockedTags;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bAdultOnly = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bIllegal = false;
};

USTRUCT(BlueprintType)
struct TRICITYCITYLIFE_API FTricityDemographicWeights
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName DatasetId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<ETricityFaithPresentation, float> FaithWeights;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<ETricityNpcPresentation, float> PresentationWeights;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<ETricityAgeBand, float> AgeWeights;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TMap<ETricityClothingStyle, float> ClothingWeights;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString SourceCitation;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString ReviewDate;
};

USTRUCT(BlueprintType)
struct TRICITYCITYLIFE_API FTricityNpcIdentity
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) FGuid PersistentId;
    UPROPERTY(BlueprintReadOnly) FName ProfileId;
    UPROPERTY(BlueprintReadOnly) ETricityNpcArchetype Archetype = ETricityNpcArchetype::OfficeWorker;
    UPROPERTY(BlueprintReadOnly) ETricityAgeBand AgeBand = ETricityAgeBand::Adult;
    UPROPERTY(BlueprintReadOnly) ETricityNpcPresentation Presentation = ETricityNpcPresentation::Masculine;
    UPROPERTY(BlueprintReadOnly) ETricityFaithPresentation FaithPresentation = ETricityFaithPresentation::Unspecified;
    UPROPERTY(BlueprintReadOnly) ETricityClothingStyle Clothing = ETricityClothingStyle::Everyday;
    UPROPERTY(BlueprintReadOnly) int32 RandomSeed = 0;
};
