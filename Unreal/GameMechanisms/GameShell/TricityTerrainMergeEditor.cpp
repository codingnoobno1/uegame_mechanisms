#include "TricityTerrainEditorLibrary.h"

#if WITH_EDITOR
#include "Landscape.h"
#include "LandscapeComponent.h"
#include "LandscapeInfo.h"
#include "LandscapeEdit.h"
#include "LandscapeSubsystem.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/SpotLight.h"
#include "Engine/PointLight.h"
#include "Editor.h"
#include "UnrealEdGlobals.h"
#include "Subsystems/EditorActorSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "StaticMeshCompiler.h"
#include "PhysicsEngine/BodySetup.h"
#include "Physics/Experimental/PhysScene_Chaos.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#endif

bool UTricityTerrainEditorLibrary::FlushEditorCollisionQueries(UObject* Context)
{
#if WITH_EDITOR
    UWorld* World = Context ? Context->GetWorld() : nullptr;
    if (!World || !World->GetPhysicsScene()) return false;
    FStaticMeshCompilingManager::Get().FinishAllCompilation();
    World->GetPhysicsScene()->Flush();
    return true;
#else
    return false;
#endif
}

FString UTricityTerrainEditorLibrary::RefreshRoadCollisionForWorld(UObject* Context)
{
#if WITH_EDITOR
    UWorld* World = Context ? Context->GetWorld() : nullptr;
    if (!World) return TEXT("no world");
    FStaticMeshCompilingManager::Get().FinishAllCompilation();
    TArray<TSharedPtr<FJsonValue>> Rows;
    for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
    {
        if (!It->GetActorLabel().Contains(TEXT("RoadCol_")) && !It->GetActorLabel().Contains(TEXT("LegacyCol_"))) continue;
        UStaticMeshComponent* Component = It->GetStaticMeshComponent();
        UStaticMesh* Mesh = Component ? Component->GetStaticMesh() : nullptr;
        UBodySetup* Body = Mesh ? Mesh->GetBodySetup() : nullptr;
        if (!Body) continue;
        auto Row = MakeShared<FJsonObject>();
        Row->SetStringField(TEXT("actor"), It->GetActorLabel());
        Row->SetBoolField(TEXT("never_needs_cooked_collision"), Body->bNeverNeedsCookedCollisionData);
        Row->SetBoolField(TEXT("created_before"), Body->bCreatedPhysicsMeshes);
        Row->SetBoolField(TEXT("failed_before"), Body->bFailedToCreatePhysicsMeshes);
        Row->SetNumberField(TEXT("tri_meshes_before"), Body->ChaosTriMeshes.Num());
        Row->SetBoolField(TEXT("physics_state_before"), Component->IsPhysicsStateCreated());
        Body->bNeverNeedsCookedCollisionData = false;
        Body->InvalidatePhysicsData();
        Body->CreatePhysicsMeshes();
        Component->RecreatePhysicsState();
        Row->SetNumberField(TEXT("tri_meshes_after"), Body->ChaosTriMeshes.Num());
        Row->SetBoolField(TEXT("physics_state_after"), Component->IsPhysicsStateCreated());
        Rows.Add(MakeShared<FJsonValueObject>(Row));
    }
    FString Text;
    FJsonSerializer::Serialize(Rows, TJsonWriterFactory<>::Create(&Text));
    return Text;
#else
    return TEXT("[]");
#endif
}

TArray<AActor*> UTricityTerrainEditorLibrary::DuplicateGeographicMapActors(UObject* Context, const FString& SourceMapPath)
{
    TArray<AActor*> Result;
#if WITH_EDITOR
    if (!GUnrealEd) return Result; // Actor copy requires a full editor, not a Python commandlet.
    UWorld* Destination = Context ? Context->GetWorld() : nullptr;
    UWorld* Source = LoadObject<UWorld>(nullptr, *SourceMapPath);
    UEditorActorSubsystem* Actors = GEditor ? GEditor->GetEditorSubsystem<UEditorActorSubsystem>() : nullptr;
    if (!Destination || !Source || !Source->PersistentLevel || Source == Destination || !Actors) return Result;
    TArray<AActor*> Selected;
    auto InstanceCount = [](const TArray<AActor*>& List)
    {
        int64 Count = 0;
        for (const AActor* Actor : List)
        {
            TInlineComponentArray<UInstancedStaticMeshComponent*> Components(Actor);
            for (const auto* Component : Components) Count += Component->GetInstanceCount();
        }
        return Count;
    };
    for (AActor* Actor : Source->PersistentLevel->Actors)
        if (Actor && (Actor->GetClass() == AActor::StaticClass() || Actor->IsA<AStaticMeshActor>() ||
            Actor->IsA<ASpotLight>() || Actor->IsA<APointLight>())) Selected.Add(Actor);
    Result = Actors->DuplicateActors(Selected, Destination, FVector::ZeroVector);
    if (Result.Num() != Selected.Num() || InstanceCount(Result) != InstanceCount(Selected))
    {
        UE_LOG(LogTemp, Error, TEXT("Geographic map copy failed actor/instance preservation for %s"), *SourceMapPath);
        for (AActor* Actor : Result) Actors->DestroyActor(Actor);
        Result.Reset();
    }
#endif
    return Result;
}

bool UTricityTerrainEditorLibrary::PartitionLandscapeForWorld(ALandscape* Landscape, int32 ComponentsPerCell)
{
#if WITH_EDITOR
    if (!Landscape || !Landscape->GetLandscapeInfo() || !Landscape->GetWorld() || !Landscape->GetWorld()->GetWorldPartition()) return false;
    ULandscapeSubsystem* Subsystem = Landscape->GetWorld()->GetSubsystem<ULandscapeSubsystem>();
    if (!Subsystem) return false;
    Subsystem->ChangeGridSize(Landscape->GetLandscapeInfo(), FMath::Clamp(ComponentsPerCell, 1, 8));
    return true;
#else
    return false;
#endif
}

int32 UTricityTerrainEditorLibrary::LowerLandscapeUnderPatch(ALandscape* Existing, const FString& ManifestPath,
    const FString& PreparedManifestPath, float ClearanceCm, float EdgeBlendCm)
{
#if WITH_EDITOR
    // This operation changes only height data on a non-layered base landscape.
    if (!Existing || Existing->HasLayersContent() || !Existing->GetLandscapeInfo()) return -1;
    FString Text;
    TSharedPtr<FJsonObject> Manifest;
    if (!FFileHelper::LoadFileToString(Text, *ManifestPath) ||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Manifest) || !Manifest) return -1;
    const auto L = Manifest->GetObjectField(TEXT("landscape"));
    const auto& O = L->GetArrayField(TEXT("actor_origin_unreal_cm"));
    const auto& S = L->GetArrayField(TEXT("scale_cm"));
    const FVector Origin(O[0]->AsNumber(), O[1]->AsNumber(), O[2]->AsNumber());
    const FVector Scale(S[0]->AsNumber(), S[1]->AsNumber(), S[2]->AsNumber());
    const int32 Width = L->GetIntegerField(TEXT("vertices_x"));
    const int32 Height = L->GetIntegerField(TEXT("vertices_y"));
    if (Width < 2 || Height < 2 || Scale.X <= 0 || Scale.Y <= 0) return -1;
    TArray<uint8> Raw;
    const FString File = FPaths::Combine(FPaths::GetPath(ManifestPath), Manifest->GetObjectField(TEXT("files"))->GetStringField(TEXT("heightmap_r16")));
    if (!FFileHelper::LoadFileToArray(Raw, *File) || Raw.Num() != int64(Width) * Height * 2) return -1;
    uint16* Patch = reinterpret_cast<uint16*>(Raw.GetData());
    const FVector End = Origin + FVector((Width - 1) * Scale.X, (Height - 1) * Scale.Y, 0);
    const FTransform BaseTransform = Existing->LandscapeActorToWorld();
    if (!BaseTransform.GetRotation().IsIdentity() || BaseTransform.GetScale3D().GetMin() <= 0) return -1;
    const double Blend = FMath::Clamp(double(EdgeBlendCm), 400.0, 10000.0);
    const FVector MinLocal = BaseTransform.InverseTransformPosition(Origin - FVector(Blend, Blend, 0));
    const FVector MaxLocal = BaseTransform.InverseTransformPosition(End + FVector(Blend, Blend, 0));
    const int32 X0 = FMath::FloorToInt(MinLocal.X), Y0 = FMath::FloorToInt(MinLocal.Y);
    const int32 X1 = FMath::CeilToInt(MaxLocal.X), Y1 = FMath::CeilToInt(MaxLocal.Y);
    const int32 NX = X1 - X0 + 1, NY = Y1 - Y0 + 1;
    if (NX <= 0 || NY <= 0 || int64(NX) * NY > 4000000) return -1;
    FHeightmapAccessor<false> Accessor(Existing->GetLandscapeInfo());
    TMap<FIntPoint, uint16> Sparse;
    Accessor.GetDataFast(X0, Y0, X1, Y1, Sparse);
    auto OriginalZ = [&](const FVector& World, double& Z)
    {
        const FVector P = BaseTransform.InverseTransformPosition(World);
        const int32 A = FMath::FloorToInt(P.X), B = FMath::FloorToInt(P.Y);
        const uint16* AA = Sparse.Find(FIntPoint(A, B));
        const uint16* AB = Sparse.Find(FIntPoint(A + 1, B));
        const uint16* BA = Sparse.Find(FIntPoint(A, B + 1));
        const uint16* BB = Sparse.Find(FIntPoint(A + 1, B + 1));
        if (!AA || !AB || !BA || !BB) return false;
        const double V = FMath::Lerp(FMath::Lerp(double(*AA), double(*AB), P.X - A),
            FMath::Lerp(double(*BA), double(*BB), P.X - A), P.Y - B);
        Z = BaseTransform.TransformPosition(FVector(P.X, P.Y, (V - 32768.0) / 128.0)).Z;
        return true;
    };
    // Stitch the incoming patch to the unmodified regional surface over its outer 20 m.
    // Only a derived heightmap is written; source landscape and all source textures remain immutable.
    if (PreparedManifestPath.IsEmpty() || FPaths::IsSamePath(PreparedManifestPath, ManifestPath)) return -1;
    for (int32 Y = 0; Y < Height; ++Y)
    for (int32 X = 0; X < Width; ++X)
    {
        const double Edge = FMath::Min(FMath::Min(X * Scale.X, (Width - 1 - X) * Scale.X),
            FMath::Min(Y * Scale.Y, (Height - 1 - Y) * Scale.Y));
        if (Edge >= Blend) continue;
        double OldZ;
        if (!OriginalZ(Origin + FVector(X * Scale.X, Y * Scale.Y, 0), OldZ)) return -1;
        const double CurrentZ = Origin.Z + (double(Patch[Y * Width + X]) - 32768.0) * Scale.Z / 128.0;
        const double T = FMath::Clamp(Edge / Blend, 0.0, 1.0);
        const double Z = FMath::Lerp(OldZ, CurrentZ, T * T * (3.0 - 2.0 * T));
        Patch[Y * Width + X] = uint16(FMath::Clamp(FMath::RoundToInt((Z - Origin.Z) * 128.0 / Scale.Z + 32768.0), 0, 65535));
    }
    const FString PreparedDir = FPaths::GetPath(PreparedManifestPath);
    IFileManager::Get().MakeDirectory(*PreparedDir, true);
    const auto Files = Manifest->GetObjectField(TEXT("files"));
    Files->SetStringField(TEXT("heightmap_r16"), TEXT("heightmap_stitched.r16"));
    if (!FFileHelper::SaveArrayToFile(Raw, *FPaths::Combine(PreparedDir, TEXT("heightmap_stitched.r16")))) return -1;
    for (const auto& Pair : Files->GetObjectField(TEXT("weightmaps"))->Values)
    {
        const FString Name = Pair.Value->AsObject()->GetStringField(TEXT("file"));
        if (IFileManager::Get().Copy(*FPaths::Combine(PreparedDir, Name), *FPaths::Combine(FPaths::GetPath(ManifestPath), Name)) != COPY_OK) return -1;
    }
    Manifest->SetStringField(TEXT("generator"), TEXT("purv-main-v001: M37 source with 20m regional terrain edge stitch"));
    FString PreparedText;
    FJsonSerializer::Serialize(Manifest.ToSharedRef(), TJsonWriterFactory<>::Create(&PreparedText));
    if (!FFileHelper::SaveStringToFile(PreparedText, *PreparedManifestPath)) return -1;
    TArray<uint16> Values;
    Values.Init(32768, NX * NY);
    int32 Changed = 0;
    for (int32 Y = Y0; Y <= Y1; ++Y)
    for (int32 X = X0; X <= X1; ++X)
    {
        const FVector World = BaseTransform.TransformPosition(FVector(X, Y, 0));
        const double DX = FMath::Max3(Origin.X - World.X, World.X - End.X, 0.0);
        const double DY = FMath::Max3(Origin.Y - World.Y, World.Y - End.Y, 0.0);
        const double Distance = FMath::Sqrt(DX * DX + DY * DY);
        const uint16* Old = Sparse.Find(FIntPoint(X, Y));
        if (!Old) { if (Distance <= 0.001) return -1; else continue; }
        uint16& Value = Values[(Y - Y0) * NX + X - X0];
        Value = *Old;
        if (Distance > 0.001) continue; // Regional terrain outside the patch is untouched.
        const double PX = FMath::Clamp((World.X - Origin.X) / Scale.X, 0.0, double(Width - 1));
        const double PY = FMath::Clamp((World.Y - Origin.Y) / Scale.Y, 0.0, double(Height - 1));
        const int32 A = FMath::FloorToInt(PX), B = FMath::FloorToInt(PY);
        const int32 C = FMath::Min(A + 1, Width - 1), D = FMath::Min(B + 1, Height - 1);
        const double Sample = FMath::Lerp(FMath::Lerp(double(Patch[B * Width + A]), double(Patch[B * Width + C]), PX - A),
            FMath::Lerp(double(Patch[D * Width + A]), double(Patch[D * Width + C]), PX - A), PY - B);
        const double SurfaceZ = Origin.Z + (Sample - 32768.0) * Scale.Z / 128.0;
        const double OldZ = BaseTransform.TransformPosition(FVector(X, Y, (double(*Old) - 32768.0) / 128.0)).Z;
        const double Edge = FMath::Min(FMath::Min(World.X - Origin.X, End.X - World.X),
            FMath::Min(World.Y - Origin.Y, End.Y - World.Y));
        const double T = FMath::Clamp(Edge / Blend, 0.0, 1.0);
        const double Clearance = FMath::Clamp(double(ClearanceCm), 10.0, 200.0) * T * T * (3.0 - 2.0 * T);
        const double NewZ = FMath::Min(OldZ, SurfaceZ - Clearance);
        const double LocalZ = BaseTransform.InverseTransformPosition(FVector(World.X, World.Y, NewZ)).Z;
        Value = uint16(FMath::Clamp(FMath::RoundToInt(LocalZ * 128.0 + 32768.0), 0, 65535));
        Changed += Value != *Old ? 1 : 0;
    }
    Existing->Modify();
    Accessor.SetData(X0, Y0, X1, Y1, Values.GetData());
    Accessor.Flush();
    for (const auto& Pair : Existing->GetLandscapeInfo()->XYtoComponentMap)
        if (Pair.Value && Pair.Value->GetLandscapeProxy()) Pair.Value->GetLandscapeProxy()->MarkPackageDirty();
    Existing->MarkPackageDirty();
    return Changed;
#else
    return -1;
#endif
}

// Shivalik D2 (2026-12-11): apply an offline-edited heightmap IN PLACE to a landscape that was imported from BaseManifest.
// Both manifests must describe the same grid as the landscape (same origin, scale and size). Only the window of vertices
// that differ between the two files is touched (raise or lower). Refuses (returns -2) if the landscape inside that window
// no longer matches BaseManifest, i.e. if it was edited after import. The streaming proxies covering the window must be
// loaded. Returns the number of vertices written, or -1 on bad input. bVerifyOnly: write nothing; return how many vertices
// in the window differ from EditedManifest (0 = the edit is in place), or -2 if a proxy is not loaded.
int32 UTricityTerrainEditorLibrary::ApplyHeightmapEditFromManifests(ALandscape* Landscape, const FString& BaseManifestPath,
    const FString& EditedManifestPath, bool bVerifyOnly)
{
#if WITH_EDITOR
    if (!Landscape || Landscape->HasLayersContent() || !Landscape->GetLandscapeInfo()) return -1;
    struct FGrid { FVector Origin, Scale; int32 W = 0, H = 0; TArray<uint8> Raw; };
    auto Load = [](const FString& Path, FGrid& G)
    {
        FString Text; TSharedPtr<FJsonObject> M;
        if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), M) || !M) return false;
        const auto L = M->GetObjectField(TEXT("landscape"));
        const auto& O = L->GetArrayField(TEXT("actor_origin_unreal_cm"));
        const auto& S = L->GetArrayField(TEXT("scale_cm"));
        G.Origin = FVector(O[0]->AsNumber(), O[1]->AsNumber(), O[2]->AsNumber());
        G.Scale = FVector(S[0]->AsNumber(), S[1]->AsNumber(), S[2]->AsNumber());
        G.W = L->GetIntegerField(TEXT("vertices_x")); G.H = L->GetIntegerField(TEXT("vertices_y"));
        const FString File = FPaths::Combine(FPaths::GetPath(Path), M->GetObjectField(TEXT("files"))->GetStringField(TEXT("heightmap_r16")));
        return G.W > 1 && G.H > 1 && FFileHelper::LoadFileToArray(G.Raw, *File) && G.Raw.Num() == int64(G.W) * G.H * 2;
    };
    FGrid Base, Edit;
    if (!Load(BaseManifestPath, Base) || !Load(EditedManifestPath, Edit)) return -1;
    if (Base.W != Edit.W || Base.H != Edit.H || !Base.Origin.Equals(Edit.Origin, 0.01) || !Base.Scale.Equals(Edit.Scale, 0.001)) return -1;
    const FTransform T = Landscape->LandscapeActorToWorld();
    if (!T.GetRotation().IsIdentity() || !T.GetScale3D().Equals(Base.Scale, 0.001) || FMath::Abs(T.GetLocation().Z - Base.Origin.Z) > 0.01) return -1;
    const FVector L0 = T.InverseTransformPosition(Base.Origin);   // landscape-local vertex of file (0,0)
    const int32 OX = FMath::RoundToInt(L0.X), OY = FMath::RoundToInt(L0.Y);
    if (FMath::Abs(L0.X - OX) > 0.001 || FMath::Abs(L0.Y - OY) > 0.001) return -1;
    const uint16* B = reinterpret_cast<const uint16*>(Base.Raw.GetData());
    const uint16* E = reinterpret_cast<const uint16*>(Edit.Raw.GetData());
    int32 X0 = MAX_int32, Y0 = MAX_int32, X1 = -1, Y1 = -1;
    for (int32 Y = 0; Y < Base.H; ++Y)
    for (int32 X = 0; X < Base.W; ++X)
        if (B[Y * Base.W + X] != E[Y * Base.W + X]) { X0 = FMath::Min(X0, X); Y0 = FMath::Min(Y0, Y); X1 = FMath::Max(X1, X); Y1 = FMath::Max(Y1, Y); }
    if (X1 < 0) return 0;
    const int32 NX = X1 - X0 + 1, NY = Y1 - Y0 + 1;
    if (int64(NX) * NY > 4000000) return -1;
    FHeightmapAccessor<false> Accessor(Landscape->GetLandscapeInfo());
    TMap<FIntPoint, uint16> Current;
    Accessor.GetDataFast(OX + X0, OY + Y0, OX + X1, OY + Y1, Current);
    TArray<uint16> Values; Values.SetNumUninitialized(NX * NY);
    int32 Changed = 0;
    for (int32 Y = Y0; Y <= Y1; ++Y)
    for (int32 X = X0; X <= X1; ++X)
    {
        const uint16* Now = Current.Find(FIntPoint(OX + X, OY + Y));
        if (!Now) return -2;                                         // proxy not loaded
        if (bVerifyOnly) { Changed += *Now != E[Y * Base.W + X] ? 1 : 0; continue; }
        if (*Now != B[Y * Base.W + X]) return -2;                    // landscape edited since import
        const uint16 V = E[Y * Base.W + X];
        Values[(Y - Y0) * NX + (X - X0)] = V;
        Changed += V != *Now ? 1 : 0;
    }
    if (bVerifyOnly) return Changed;
    Landscape->Modify();
    Accessor.SetData(OX + X0, OY + Y0, OX + X1, OY + Y1, Values.GetData());
    Accessor.Flush();
    for (const auto& Pair : Landscape->GetLandscapeInfo()->XYtoComponentMap)
        if (Pair.Value && Pair.Value->GetLandscapeProxy()) Pair.Value->GetLandscapeProxy()->MarkPackageDirty();
    Landscape->MarkPackageDirty();
    return Changed;
#else
    return -1;
#endif
}
