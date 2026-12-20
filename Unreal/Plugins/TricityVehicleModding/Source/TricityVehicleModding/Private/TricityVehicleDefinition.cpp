#include "TricityVehicleDefinition.h"

#include "Animation/AnimInstance.h"
#include "Animation/Skeleton.h"
#include "Engine/SkeletalMesh.h"
#include "PhysicsEngine/PhysicsAsset.h"

namespace
{
    void AddIssue(TArray<FTricityVehicleValidationIssue>& Out, FName Code, const FString& Message, bool bError = true)
    {
        FTricityVehicleValidationIssue& Issue = Out.AddDefaulted_GetRef();
        Issue.Code = Code;
        Issue.Message = Message;
        Issue.bError = bError;
    }
}

FPrimaryAssetId UTricityVehicleDefinition::GetPrimaryAssetId() const
{
    return FPrimaryAssetId(TEXT("TricityVehicleDefinition"), VehicleId.IsNone() ? GetFName() : VehicleId);
}

TArray<FTricityVehicleValidationIssue> UTricityVehicleDefinition::ValidateDefinition(bool bLoadAssets) const
{
    TArray<FTricityVehicleValidationIssue> Issues;
    if (VehicleId.IsNone()) AddIssue(Issues, TEXT("VehicleId.Missing"), TEXT("VehicleId is required."));
    if (SchemaVersion != 1) AddIssue(Issues, TEXT("Schema.Unsupported"), FString::Printf(TEXT("Schema version %d is unsupported."), SchemaVersion));
    if (SkeletalMesh.IsNull()) AddIssue(Issues, TEXT("Mesh.Missing"), TEXT("A skeletal mesh is required."));
    if (VehiclePawnClass.IsNull()) AddIssue(Issues, TEXT("PawnClass.Missing"), TEXT("A vehicle pawn class is required."));
    if (SeatProfile.IsNull()) AddIssue(Issues, TEXT("SeatProfile.Missing"), TEXT("A seat/door profile is required."));
    if (WheelbaseCm <= 0 || TrackWidthCm <= 0) AddIssue(Issues, TEXT("Dimensions.Invalid"), TEXT("Wheelbase and track width must be positive."));
    if (Bones.WheelBones.Num() < 2) AddIssue(Issues, TEXT("Bones.Wheels"), TEXT("At least two wheel bones are required."));

    USkeletalMesh* Mesh = bLoadAssets ? SkeletalMesh.LoadSynchronous() : SkeletalMesh.Get();
    if (Mesh)
    {
        const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
        auto CheckBone = [&Issues, &Ref](FName Bone, bool bRequired)
        {
            if (!Bone.IsNone() && Ref.FindBoneIndex(Bone) == INDEX_NONE)
            {
                AddIssue(Issues, TEXT("Bone.NotFound"), FString::Printf(TEXT("Bone '%s' is not present in the mesh."), *Bone.ToString()), bRequired);
            }
        };
        CheckBone(Bones.Root, true);
        CheckBone(Bones.Chassis, true);
        for (FName Bone : Bones.WheelBones) CheckBone(Bone, true);
        for (FName Bone : Bones.DoorHingeBones) CheckBone(Bone, true);
        CheckBone(Bones.SteeringWheel, false);
        CheckBone(Bones.GearShifter, false);
        for (FName Bone : Bones.OptionalBones) CheckBone(Bone, false);

        TArray<FName> RequiredSockets;
        RequiredSockets.Append(Sockets.SeatSockets);
        RequiredSockets.Append(Sockets.DoorApproachSockets);
        RequiredSockets.Append(Sockets.ExteriorHandleSockets);
        for (FName Socket : RequiredSockets)
        {
            if (!Socket.IsNone() && !Mesh->FindSocket(Socket))
            {
                AddIssue(Issues, TEXT("Socket.NotFound"), FString::Printf(TEXT("Socket '%s' is missing."), *Socket.ToString()));
            }
        }
    }
    else if (bLoadAssets)
    {
        AddIssue(Issues, TEXT("Mesh.LoadFailed"), TEXT("The skeletal mesh could not be loaded."));
    }

    TSet<FGameplayTag> SeenFeatures;
    for (const FTricityVehicleFeatureSpec& Feature : Features)
    {
        if (!Feature.FeatureTag.IsValid()) AddIssue(Issues, TEXT("Feature.TagMissing"), TEXT("Every feature requires a gameplay tag."));
        else if (SeenFeatures.Contains(Feature.FeatureTag)) AddIssue(Issues, TEXT("Feature.Duplicate"), Feature.FeatureTag.ToString());
        else SeenFeatures.Add(Feature.FeatureTag);
        if (Feature.bRequired && Feature.ComponentClass.IsNull()) AddIssue(Issues, TEXT("Feature.ClassMissing"), Feature.FeatureTag.ToString());
    }
    return Issues;
}

bool UTricityVehicleDefinition::IsDefinitionValid() const
{
    for (const FTricityVehicleValidationIssue& Issue : ValidateDefinition(false))
    {
        if (Issue.bError) return false;
    }
    return true;
}
