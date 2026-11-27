#include "LiftCallPanel.h"
#include "GameFramework/Character.h"

ALiftCallPanel::ALiftCallPanel()
{
    PrimaryActorTick.bCanEverTick = false;

    PanelMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PanelMesh"));
    RootComponent = PanelMesh;

    ButtonMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ButtonMesh"));
    ButtonMesh->SetupAttachment(PanelMesh);

    InteractTrigger = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractTrigger"));
    InteractTrigger->SetupAttachment(PanelMesh);
    InteractTrigger->SetBoxExtent(FVector(60.0f, 60.0f, 60.0f));
    InteractTrigger->SetCollisionProfileName(TEXT("Trigger"));
}

void ALiftCallPanel::BeginPlay()
{
    Super::BeginPlay();

    InteractTrigger->OnComponentBeginOverlap.AddDynamic(
        this, &ALiftCallPanel::OnInteractOverlap);

    // Create dynamic material for button glow
    if (ButtonMesh->GetMaterial(0))
    {
        ButtonMID = ButtonMesh->CreateDynamicMaterialInstance(0);
    }

    SetButtonLit(false);
}

void ALiftCallPanel::OnInteractOverlap(UPrimitiveComponent* Overlapped,
                                        AActor* OtherActor,
                                        UPrimitiveComponent* OtherComp,
                                        int32 OtherBodyIndex,
                                        bool bFromSweep,
                                        const FHitResult& Hit)
{
    // Only the player character triggers the call
    if (!OtherActor || !OtherActor->IsA<ACharacter>()) return;
    if (!LiftCabin) return;

    LiftCabin->RequestFloor(ThisFloor);
    SetButtonLit(true);
}

void ALiftCallPanel::SetButtonLit(bool bLit)
{
    if (!ButtonMID) return;
    // assumes button material exposes an "EmissiveStrength" scalar param
    ButtonMID->SetScalarParameterValue(TEXT("EmissiveStrength"), bLit ? 5.0f : 0.2f);
}
