#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "TricityAmbientNpc.generated.h"
class UWidgetComponent;

/** A quiet pedestrian: strolls and pauses, speaks only when the director asks, and can be run down by the player's car. */
UCLASS()
class TRICITYWORLDPOPULATION_API ATricityAmbientNpc : public ACharacter
{
    GENERATED_BODY()
public:
    ATricityAmbientNpc();
    void InitializeAmbientNpc(int32 Seed);
    /** Walk back and forth along a sidewalk. Fewer than two points means stand at the first point. */
    void SetSidewalkRoute(const TArray<FVector>& Points);
    /** For maps without a navigation mesh: walk in straight lines, checking the ground ahead, instead of path finding. */
    void EnableGroundWalk() { bGroundWalk = true; }
    /** A stall holder stands still. */
    void SetVendor();
    bool IsVendor() const { return bVendor; }
    bool IsAlive() const { return Health > 0.f; }
    void StopWalking() { bHasTarget = false; }
    /** Stand where you are and do not set off again (stall holder, test fixtures). */
    void HoldStill();
    /** Play one recorded line from this character (falls off with distance; at most two lines at once in the world). */
    void Say(const TCHAR* SoundPath);
    virtual void Tick(float DeltaSeconds) override;
protected:
    virtual void BeginPlay() override;
private:
    FRandomStream Random;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UWidgetComponent> HealthBar;
    float Health = 100.0f;
    bool bGroundWalk = false; bool bHasTarget = false; bool bVendor = false;
    FVector WalkTarget = FVector::ZeroVector;
    TArray<FVector> RoutePoints;
    int32 RouteCursor = 0;
    bool bRouteForward = true;
    float Heading = 0.0f;
    float NextGroundCheck = 0.0f; float StuckSeconds = 0.0f; float NextSenseTime = 0.0f; float HitImmuneSeconds = 0.0f;
    FTimerHandle MoveTimer;
    UFUNCTION() void ChooseNextDestination();
    void AdvanceRoute();
    bool HasGroundAhead(const FVector& Direction) const;
    void CheckCarHit();
    void TakeCarHit(float SpeedKmh, const FVector& CarVelocity);
};
