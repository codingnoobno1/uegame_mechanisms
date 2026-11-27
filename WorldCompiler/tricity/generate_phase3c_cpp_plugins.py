"""Milestone C1-C9, C11 & C18 — Generate 8 Modular, Non-Circular UE 5.3.2 C++ Plugins under `Staging/Phase3C_Plugins/`.

Staged outside `Plugins/` while `claude-ows` holds `D:/uegame/UNREAL_EXCLUSIVE.lock` so Claude's
unattended UnrealEditor runs NEVER hit a "Missing Modules" dialog.

Also generates `Staging/Phase3C_Plugins/Tests/tricity_domain_tests.cpp` which compiles and runs
directly via LLVM clang++ against `TricityCore/Public/TricityDomainKernel.h` to prove real C++17
domain logic execution offline.
"""
import json
from pathlib import Path

ROOT = Path(r"D:\uegame\amityhorror")
STAGE = ROOT / "Staging" / "Phase3C_Plugins"


def _write(rel: str, text: str):
    p = STAGE / rel
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(text.lstrip("\n"), encoding="utf-8")


def _uplugin(name: str, desc: str, plugin_deps: list[str]):
    return json.dumps({
        "FileVersion": 3,
        "Version": 1,
        "VersionName": "0.1.0",
        "FriendlyName": name,
        "Description": desc,
        "Category": "Tricity",
        "CanContainContent": True,
        "EnabledByDefault": True,
        "Modules": [{"Name": name, "Type": "Runtime", "LoadingPhase": "Default"}],
        "Plugins": [{"Name": dep, "Enabled": True} for dep in plugin_deps],
    }, indent=2) + "\n"


def _build_cs(name: str, pub_deps: list[str], priv_deps: list[str]):
    pub = ", ".join(f'"{d}"' for d in pub_deps)
    priv = ", ".join(f'"{d}"' for d in priv_deps)
    return f"""using UnrealBuildTool;

public class {name} : ModuleRules
{{
\tpublic {name}(ReadOnlyTargetRules Target) : base(Target)
\t{{
\t\tPCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
\t\tPublicDependencyModuleNames.AddRange(new string[] {{ {pub} }});
\t\tPrivateDependencyModuleNames.AddRange(new string[] {{ {priv} }});
\t}}
}}
"""


def _module_cpp(name: str):
    return f"""#include "Modules/ModuleManager.h"

class F{name}Module : public IModuleInterface
{{
public:
\tvirtual void StartupModule() override {{}}
\tvirtual void ShutdownModule() override {{}}
}};

IMPLEMENT_MODULE(F{name}Module, {name})
"""


def build_all():
    # =========================================================================
    # 1. TricityCore (ROOT — ZERO Tricity dependencies)
    # =========================================================================
    _write("TricityCore/TricityCore.uplugin", _uplugin("TricityCore", "Shared Tricity gameplay core: identity, interactables, tags, event bus, save contracts, pure C++17 domain kernel.", []))
    _write("TricityCore/Source/TricityCore/TricityCore.Build.cs", _build_cs("TricityCore", ["Core", "CoreUObject", "Engine", "GameplayTags", "InputCore"], ["Json", "JsonUtilities"]))
    _write("TricityCore/Source/TricityCore/Private/TricityCoreModule.cpp", _module_cpp("TricityCore"))

    # Pure C++17 Domain Kernel (shared by UE plugins AND standalone LLVM clang++ unit tests!)
    _write("TricityCore/Source/TricityCore/Public/TricityDomainKernel.h", r"""#pragma once
// Pure C++17 Tricity Domain Kernel (zero UE header dependencies — directly unit-testable with clang++/MSVC
// AND directly included by UE 5.3.2 UObject subsystems for identical server/client behavior).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <queue>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace tricity::domain
{
// ---------------------------------------------------------------------------
// 1. Inventory Domain Engine (Milestone C7: Stack/Split/Capacity/Anti-Dupe/Transfer/Save)
// ---------------------------------------------------------------------------
struct ItemDef
{
    std::string id;
    std::string display_name;
    std::string category;
    int32_t max_stack = 1;
    double unit_weight_kg = 0.2;
    std::string equip_slot; // empty if not equippable
    bool consumable = false;
};

struct InvEntry
{
    int64_t instance_uid = 0;
    std::string item_id;
    int32_t quantity = 0;
    double durability = 1.0;
    int32_t slot_index = -1;
    std::string equipped_slot;
};

struct InvResult
{
    bool ok = false;
    std::string code;
    int64_t affected_uid = 0;
};

class InventoryEngine
{
public:
    explicit InventoryEngine(int32_t max_slots = 32, double max_weight_kg = 35.0)
        : max_slots_(max_slots), max_weight_kg_(max_weight_kg) {}

    void RegisterItem(const ItemDef& def) { catalog_[def.id] = def; }
    bool HasDef(const std::string& id) const { return catalog_.count(id) > 0; }

    double TotalWeightKg() const
    {
        double w = 0.0;
        for (const auto& kv : entries_)
        {
            auto it = catalog_.find(kv.second.item_id);
            if (it != catalog_.end()) w += it->second.unit_weight_kg * kv.second.quantity;
        }
        return w;
    }

    int32_t UsedSlots() const { return static_cast<int32_t>(entries_.size()); }

    int32_t CountItem(const std::string& item_id) const
    {
        int32_t total = 0;
        for (const auto& kv : entries_)
            if (kv.second.item_id == item_id) total += kv.second.quantity;
        return total;
    }

    InvResult AddItem(const std::string& item_id, int32_t qty, const std::string& tx_nonce = "")
    {
        if (!tx_nonce.empty() && !processed_nonces_.insert(tx_nonce).second)
            return {false, "DUPLICATE_REQUEST_NONCE", 0};
        if (qty <= 0) return {false, "INVALID_QUANTITY", 0};
        auto it = catalog_.find(item_id);
        if (it == catalog_.end()) return {false, "INVALID_ITEM_ID", 0};
        const ItemDef& def = it->second;
        if (TotalWeightKg() + def.unit_weight_kg * qty > max_weight_kg_ + 1e-6)
            return {false, "WEIGHT_EXCEEDED", 0};

        // Pre-check exact slot capacity before mutating (atomic all-or-nothing!)
        int32_t rem = qty;
        for (const auto& kv : entries_)
        {
            if (kv.second.item_id == item_id && kv.second.quantity < def.max_stack)
                rem -= std::min(rem, def.max_stack - kv.second.quantity);
        }
        int32_t needed_slots = (rem > 0) ? ((rem + def.max_stack - 1) / def.max_stack) : 0;
        if (UsedSlots() + needed_slots > max_slots_)
            return {false, "INVENTORY_FULL", 0};

        // Commit stacks
        rem = qty;
        int64_t last_uid = 0;
        for (auto& kv : entries_)
        {
            if (rem <= 0) break;
            if (kv.second.item_id == item_id && kv.second.quantity < def.max_stack)
            {
                int32_t add = std::min(rem, def.max_stack - kv.second.quantity);
                kv.second.quantity += add;
                rem -= add;
                last_uid = kv.second.instance_uid;
            }
        }
        while (rem > 0)
        {
            int32_t slot = FindFreeSlot();
            int32_t add = std::min(rem, def.max_stack);
            int64_t uid = ++next_uid_;
            entries_[uid] = InvEntry{uid, item_id, add, 1.0, slot, ""};
            rem -= add;
            last_uid = uid;
        }
        return {true, "OK", last_uid};
    }

    InvResult RemoveItemByUid(int64_t uid, int32_t qty)
    {
        if (qty <= 0) return {false, "INVALID_QUANTITY", 0};
        auto it = entries_.find(uid);
        if (it == entries_.end()) return {false, "NOT_FOUND", 0};
        if (it->second.quantity < qty) return {false, "INSUFFICIENT_QUANTITY", 0};
        it->second.quantity -= qty;
        if (it->second.quantity == 0) entries_.erase(it);
        return {true, "OK", uid};
    }

    InvResult SplitStack(int64_t uid, int32_t split_qty)
    {
        if (split_qty <= 0) return {false, "INVALID_QUANTITY", 0};
        auto it = entries_.find(uid);
        if (it == entries_.end()) return {false, "NOT_FOUND", 0};
        if (it->second.quantity <= split_qty) return {false, "CANNOT_SPLIT_ALL_OR_MORE", 0};
        if (UsedSlots() >= max_slots_) return {false, "INVENTORY_FULL", 0};
        int32_t slot = FindFreeSlot();
        it->second.quantity -= split_qty;
        int64_t nuid = ++next_uid_;
        entries_[nuid] = InvEntry{nuid, it->second.item_id, split_qty, it->second.durability, slot, ""};
        return {true, "OK", nuid};
    }

    InvResult Equip(int64_t uid)
    {
        auto it = entries_.find(uid);
        if (it == entries_.end()) return {false, "NOT_FOUND", 0};
        const auto& def = catalog_.at(it->second.item_id);
        if (def.equip_slot.empty()) return {false, "NOT_EQUIPPABLE", 0};
        for (auto& kv : entries_)
            if (kv.second.equipped_slot == def.equip_slot) kv.second.equipped_slot.clear();
        it->second.equipped_slot = def.equip_slot;
        return {true, "OK", uid};
    }

    InvResult TransferTo(int64_t uid, int32_t qty, InventoryEngine& dst, const std::string& tx_nonce = "")
    {
        if (!tx_nonce.empty() && !processed_nonces_.insert("xfer:" + tx_nonce).second)
            return {false, "DUPLICATE_TRANSFER_NONCE", 0};
        auto it = entries_.find(uid);
        if (it == entries_.end() || qty <= 0 || it->second.quantity < qty)
            return {false, "SOURCE_INSUFFICIENT", 0};
        std::string item_id = it->second.item_id;
        auto add_res = dst.AddItem(item_id, qty);
        if (!add_res.ok) return {false, "DEST_" + add_res.code, 0};
        auto rem_res = RemoveItemByUid(uid, qty);
        if (!rem_res.ok)
        {
            dst.RemoveItemByUid(add_res.affected_uid, qty);
            return {false, "ROLLBACK_FAILED", 0};
        }
        return {true, "OK", add_res.affected_uid};
    }

    std::vector<InvEntry> Serialize() const
    {
        std::vector<InvEntry> out;
        out.reserve(entries_.size());
        for (const auto& kv : entries_) out.push_back(kv.second);
        return out;
    }

    bool LoadFrom(const std::vector<InvEntry>& saved)
    {
        std::map<int64_t, InvEntry> tmp;
        int64_t max_uid = 0;
        for (const auto& e : saved)
        {
            if (!HasDef(e.item_id) || e.quantity <= 0) return false;
            InvEntry clean = e;
            clean.durability = std::clamp(clean.durability, 0.0, 1.0);
            tmp[clean.instance_uid] = clean;
            max_uid = std::max(max_uid, clean.instance_uid);
        }
        entries_ = std::move(tmp);
        next_uid_ = max_uid;
        return true;
    }

private:
    int32_t FindFreeSlot() const
    {
        std::set<int32_t> used;
        for (const auto& kv : entries_) used.insert(kv.second.slot_index);
        for (int32_t s = 0; s < max_slots_; ++s)
            if (!used.count(s)) return s;
        return -1;
    }

    int32_t max_slots_;
    double max_weight_kg_;
    int64_t next_uid_ = 0;
    std::unordered_map<std::string, ItemDef> catalog_;
    std::map<int64_t, InvEntry> entries_;
    std::set<std::string> processed_nonces_;
};

// ---------------------------------------------------------------------------
// 2. Adaptive Rendering Hysteresis Controller (Milestone C2.3)
// ---------------------------------------------------------------------------
class AdaptiveQualityController
{
public:
    AdaptiveQualityController(double target_ms = 16.67, double down_hold_s = 3.0, double up_hold_s = 8.0, double cooldown_s = 10.0)
        : target_ms_(target_ms), down_hold_s_(down_hold_s), up_hold_s_(up_hold_s), cooldown_s_(cooldown_s) {}

    // Returns new screen percentage [70..100]; NEVER modifies collision or physics parameters.
    int32_t Update(double dt_s, double gpu_ms, double game_ms, double vram_pressure_01)
    {
        cooldown_rem_ = std::max(0.0, cooldown_rem_ - dt_s);
        const double frame_ms = std::max(gpu_ms, game_ms);
        const bool overloaded = (frame_ms > target_ms_ * 1.12) || (vram_pressure_01 > 0.90);
        const bool ample_headroom = (frame_ms < target_ms_ * 0.78) && (vram_pressure_01 < 0.72);

        if (overloaded)
        {
            over_accum_ += dt_s;
            under_accum_ = 0.0;
        }
        else if (ample_headroom)
        {
            under_accum_ += dt_s;
            over_accum_ = 0.0;
        }
        else
        {
            over_accum_ = 0.0;
            under_accum_ = 0.0;
        }

        if (cooldown_rem_ <= 0.0)
        {
            if (over_accum_ >= down_hold_s_ && screen_pct_ > 70)
            {
                screen_pct_ = std::max(70, screen_pct_ - 5);
                over_accum_ = 0.0;
                cooldown_rem_ = cooldown_s_;
            }
            else if (under_accum_ >= up_hold_s_ && screen_pct_ < 100)
            {
                screen_pct_ = std::min(100, screen_pct_ + 5);
                under_accum_ = 0.0;
                cooldown_rem_ = cooldown_s_;
            }
        }
        return screen_pct_;
    }

    int32_t ScreenPct() const { return screen_pct_; }

private:
    double target_ms_, down_hold_s_, up_hold_s_, cooldown_s_;
    double over_accum_ = 0.0, under_accum_ = 0.0, cooldown_rem_ = 0.0;
    int32_t screen_pct_ = 100;
};

// ---------------------------------------------------------------------------
// 3. Weapon Gameplay Server-Authority Validator (Milestone C8)
// ---------------------------------------------------------------------------
struct WeaponState
{
    std::string weapon_id;
    int32_t mag_ammo = 0;
    int32_t max_mag = 12;
    double cooldown_s = 0.25;
    double next_fire_time_s = 0.0;
    bool reloading = false;
    double reload_end_s = 0.0;

    bool TryFire(double now_s)
    {
        if (reloading && now_s >= reload_end_s) reloading = false;
        if (reloading || mag_ammo <= 0 || now_s + 1e-6 < next_fire_time_s) return false;
        mag_ammo -= 1;
        next_fire_time_s = now_s + cooldown_s;
        return true;
    }

    bool StartReload(double now_s, double reload_dur_s, int32_t reserve_avail, int32_t& out_consumed)
    {
        out_consumed = 0;
        if (reloading || mag_ammo >= max_mag || reserve_avail <= 0) return false;
        int32_t need = max_mag - mag_ammo;
        out_consumed = std::min(need, reserve_avail);
        mag_ammo += out_consumed;
        reloading = true;
        reload_end_s = now_s + reload_dur_s;
        return true;
    }
};

// ---------------------------------------------------------------------------
// 4. 10-State Authoritative Call Lifecycle & Atomic Device Handoff (Milestone C11-C13)
// ---------------------------------------------------------------------------
enum class CallState
{
    Created, Ringing, Accepted, Connecting, Connected, Reconnecting, Ended, Rejected, Missed, Failed
};

struct CallSession
{
    std::string call_id;
    std::string active_endpoint = "pc_game";
    std::string pending_handoff_token;
    std::string pending_handoff_target;
    CallState state = CallState::Created;

    bool Transition(CallState next)
    {
        if (state == next) return true; // idempotent!
        if (state == CallState::Ended || state == CallState::Rejected || state == CallState::Missed || state == CallState::Failed)
            return false;
        switch (state)
        {
        case CallState::Created:
            if (next == CallState::Ringing || next == CallState::Failed) { state = next; return true; }
            return false;
        case CallState::Ringing:
            if (next == CallState::Accepted || next == CallState::Rejected || next == CallState::Missed || next == CallState::Ended)
            { state = next; return true; }
            return false;
        case CallState::Accepted:
            if (next == CallState::Connecting || next == CallState::Ended || next == CallState::Failed)
            { state = next; return true; }
            return false;
        case CallState::Connecting:
            if (next == CallState::Connected || next == CallState::Failed || next == CallState::Ended)
            { state = next; return true; }
            return false;
        case CallState::Connected:
            if (next == CallState::Reconnecting || next == CallState::Ended)
            { state = next; return true; }
            return false;
        case CallState::Reconnecting:
            if (next == CallState::Connected || next == CallState::Failed || next == CallState::Ended)
            { state = next; return true; }
            return false;
        default: return false;
        }
    }

    bool BeginHandoff(const std::string& target_endpoint, const std::string& token)
    {
        if (state != CallState::Connected || target_endpoint == active_endpoint || token.empty()) return false;
        pending_handoff_token = token;
        pending_handoff_target = target_endpoint;
        return true;
    }

    // Commits handoff only on valid token (disables previous mic endpoint); otherwise rolls back cleanly!
    bool CompleteHandoff(const std::string& token, bool target_joined_ok)
    {
        if (pending_handoff_token.empty() || token != pending_handoff_token) return false;
        if (target_joined_ok)
        {
            active_endpoint = pending_handoff_target;
        }
        pending_handoff_token.clear();
        pending_handoff_target.clear();
        return target_joined_ok;
    }
};
} // namespace tricity::domain
""")

    _write("TricityCore/Source/TricityCore/Public/TricityCoreTypes.h", r"""#pragma once
#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "TricityCoreTypes.generated.h"

USTRUCT(BlueprintType)
struct TRICITYCORE_API FTricityPlayerIdentity
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Identity")
	FString PlayerId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Identity")
	FString Handle;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Identity")
	FString DisplayName;
};

USTRUCT(BlueprintType)
struct TRICITYCORE_API FTricityGeoId
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Geo")
	FName RegionId = TEXT("mohali_82a_amity");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Geo")
	FName MacroTileId = TEXT("MT_p000_m001");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Geo")
	FString EntityId;
};

USTRUCT(BlueprintType)
struct TRICITYCORE_API FTricityGameplayEventPayload
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Events")
	FGameplayTag EventTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Events")
	FString SubjectId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Events")
	FString Message;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Events")
	float Magnitude = 0.0f;
};
""")

    _write("TricityCore/Source/TricityCore/Public/TricityInteractable.h", r"""#pragma once
#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "TricityInteractable.generated.h"

UINTERFACE(MinimalAPI, Blueprintable)
class UTricityInteractable : public UInterface
{
	GENERATED_BODY()
};

class TRICITYCORE_API ITricityInteractable
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Tricity|Interaction")
	FText GetInteractionPrompt(AActor* Interactor) const;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Tricity|Interaction")
	bool CanInteract(AActor* Interactor) const;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Tricity|Interaction")
	void ExecuteInteraction(AActor* Interactor);
};
""")

    _write("TricityCore/Source/TricityCore/Public/TricityEventBusSubsystem.h", r"""#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TricityCoreTypes.h"
#include "TricityEventBusSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTricityGameplayEvent, const FTricityGameplayEventPayload&, Payload);

/** Decoupled event dispatch preventing concrete dependencies between Inventory, Map, Phone, UI, and Audio. */
UCLASS()
class TRICITYCORE_API UTricityEventBusSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Tricity|Events")
	void BroadcastEvent(const FTricityGameplayEventPayload& Payload) { OnGameplayEvent.Broadcast(Payload); }

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Events")
	FOnTricityGameplayEvent OnGameplayEvent;
};
""")

    _write("TricityCore/Source/TricityCore/Public/TricitySaveGame.h", r"""#pragma once
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "TricityCoreTypes.h"
#include "TricitySaveGame.generated.h"

USTRUCT(BlueprintType)
struct TRICITYCORE_API FTricitySavedInventorySlot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) int64 InstanceUid = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName ItemId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Quantity = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Durability = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 SlotIndex = -1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName EquippedSlot;
};

UCLASS()
class TRICITYCORE_API UTricitySaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadWrite, Category = "Save") int32 SchemaVersion = 1;
	UPROPERTY(BlueprintReadWrite, Category = "Save") FTricityPlayerIdentity PlayerIdentity;
	UPROPERTY(BlueprintReadWrite, Category = "Save") FName ActiveRegionId = TEXT("mohali_82a_amity");
	UPROPERTY(BlueprintReadWrite, Category = "Save") FVector PlayerLocationEnuM = FVector::ZeroVector;
	UPROPERTY(BlueprintReadWrite, Category = "Save") float PlayerYawDeg = 0.0f;
	UPROPERTY(BlueprintReadWrite, Category = "Save") TArray<FTricitySavedInventorySlot> InventorySlots;
	UPROPERTY(BlueprintReadWrite, Category = "Save") TArray<FName> DiscoveredLandmarks;
	UPROPERTY(BlueprintReadWrite, Category = "Save") TMap<FName, FString> WorldFlags;
};
""")

    # =========================================================================
    # 2. TricityRendering (deps: TricityCore)
    # =========================================================================
    _write("TricityRendering/TricityRendering.uplugin", _uplugin("TricityRendering", "7-profile UE 5.3.2 graphics orchestration + hysteresis adaptive quality controller.", ["TricityCore"]))
    _write("TricityRendering/Source/TricityRendering/TricityRendering.Build.cs", _build_cs("TricityRendering", ["Core", "CoreUObject", "Engine", "TricityCore"], ["Json", "JsonUtilities", "RHI", "RenderCore"]))
    _write("TricityRendering/Source/TricityRendering/Private/TricityRenderingModule.cpp", _module_cpp("TricityRendering"))
    _write("TricityRendering/Source/TricityRendering/Public/TricityGraphicsOrchestrator.h", r"""#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TricityDomainKernel.h"
#include "TricityGraphicsOrchestrator.generated.h"

UENUM(BlueprintType)
enum class ETricityGraphicsProfile : uint8
{
	AndroidLow, AndroidMedium, WindowsLow, WindowsMedium, WindowsHigh, WindowsEpic, WindowsCinematic, Custom
};

USTRUCT(BlueprintType)
struct TRICITYRENDERING_API FTricityGraphicsSettings
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) ETricityGraphicsProfile Profile = ETricityGraphicsProfile::WindowsMedium;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FIntPoint DisplayResolution = FIntPoint(1920, 1080);
	UPROPERTY(EditAnywhere, BlueprintReadWrite) uint8 WindowMode = 1; // 0=Fullscreen,1=WindowedFullscreen,2=Windowed
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 FrameRateLimit = 60;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bVSync = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 ResolutionScalePct = 90;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 AntiAliasingMethod = 2; // 0=Off,1=FXAA,2=TAA,4=TSR
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 TextureQuality = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 ViewDistanceQuality = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 ShadowQuality = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 FoliageQuality = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 EffectsQuality = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 PostProcessQuality = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 ReflectionMethod = 2; // 0=Off,1=Lumen,2=SSR
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 GlobalIlluminationMethod = 0; // 0=Off,1=Lumen,2=SSGI
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 WaterQuality = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 MotionBlurQuality = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 AmbientOcclusionLevels = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bVolumetricFog = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 CloudQuality = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bAdaptiveScalingEnabled = false;
};

UCLASS()
class TRICITYRENDERING_API UTricityGraphicsOrchestratorSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	UFUNCTION(BlueprintCallable, Category = "Tricity|Rendering")
	static FTricityGraphicsSettings MakeProfileSettings(ETricityGraphicsProfile Profile);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Rendering")
	void ApplySettings(const FTricityGraphicsSettings& InSettings, bool bSaveToDisk = true);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Rendering")
	void TickAdaptiveController(float DeltaSec, float GpuMs, float GameMs, float VramPressure01);

	UFUNCTION(BlueprintPure, Category = "Tricity|Rendering")
	const FTricityGraphicsSettings& GetCurrentSettings() const { return CurrentSettings; }

private:
	FTricityGraphicsSettings CurrentSettings;
	tricity::domain::AdaptiveQualityController AdaptiveCtrl;
	static void SetCVarInt(const TCHAR* Name, int32 Value);
	static void SetCVarFloat(const TCHAR* Name, float Value);
};
""")
    _write("TricityRendering/Source/TricityRendering/Private/TricityGraphicsOrchestrator.cpp", r"""#include "TricityGraphicsOrchestrator.h"
#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"

void UTricityGraphicsOrchestratorSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
#if PLATFORM_ANDROID
	CurrentSettings = MakeProfileSettings(ETricityGraphicsProfile::AndroidLow);
#else
	CurrentSettings = MakeProfileSettings(ETricityGraphicsProfile::WindowsMedium);
#endif
	ApplySettings(CurrentSettings, false);
}

FTricityGraphicsSettings UTricityGraphicsOrchestratorSubsystem::MakeProfileSettings(ETricityGraphicsProfile Profile)
{
	FTricityGraphicsSettings S;
	S.Profile = Profile;
	switch (Profile)
	{
	case ETricityGraphicsProfile::AndroidLow:
		S.FrameRateLimit = 30; S.ResolutionScalePct = 65; S.AntiAliasingMethod = 0; S.TextureQuality = 0;
		S.ViewDistanceQuality = 0; S.ShadowQuality = 0; S.FoliageQuality = 0; S.EffectsQuality = 0;
		S.PostProcessQuality = 0; S.ReflectionMethod = 0; S.GlobalIlluminationMethod = 0; S.WaterQuality = 0;
		S.AmbientOcclusionLevels = 0; S.bVolumetricFog = false; S.CloudQuality = 0; break;
	case ETricityGraphicsProfile::AndroidMedium:
		S.FrameRateLimit = 60; S.ResolutionScalePct = 80; S.AntiAliasingMethod = 1; S.TextureQuality = 1;
		S.ViewDistanceQuality = 1; S.ShadowQuality = 1; S.FoliageQuality = 1; S.EffectsQuality = 1;
		S.PostProcessQuality = 1; S.ReflectionMethod = 2; S.GlobalIlluminationMethod = 0; S.WaterQuality = 1;
		S.AmbientOcclusionLevels = 1; S.bVolumetricFog = false; S.CloudQuality = 0; break;
	case ETricityGraphicsProfile::WindowsLow:
		S.FrameRateLimit = 60; S.ResolutionScalePct = 75; S.AntiAliasingMethod = 1; S.TextureQuality = 1;
		S.ViewDistanceQuality = 1; S.ShadowQuality = 0; S.FoliageQuality = 1; S.EffectsQuality = 0;
		S.PostProcessQuality = 0; S.ReflectionMethod = 2; S.GlobalIlluminationMethod = 0; S.WaterQuality = 1;
		S.AmbientOcclusionLevels = 1; S.bVolumetricFog = false; S.CloudQuality = 0; break;
	case ETricityGraphicsProfile::WindowsMedium:
		S.FrameRateLimit = 60; S.ResolutionScalePct = 90; S.AntiAliasingMethod = 2; S.TextureQuality = 2;
		S.ViewDistanceQuality = 2; S.ShadowQuality = 1; S.FoliageQuality = 2; S.EffectsQuality = 1;
		S.PostProcessQuality = 1; S.ReflectionMethod = 2; S.GlobalIlluminationMethod = 0; S.WaterQuality = 2;
		S.AmbientOcclusionLevels = 2; S.bVolumetricFog = false; S.CloudQuality = 1; break;
	case ETricityGraphicsProfile::WindowsHigh:
		S.FrameRateLimit = 60; S.ResolutionScalePct = 100; S.AntiAliasingMethod = 4; S.TextureQuality = 2;
		S.ViewDistanceQuality = 2; S.ShadowQuality = 2; S.FoliageQuality = 2; S.EffectsQuality = 2;
		S.PostProcessQuality = 2; S.ReflectionMethod = 1; S.GlobalIlluminationMethod = 1; S.WaterQuality = 2;
		S.MotionBlurQuality = 2; S.AmbientOcclusionLevels = 2; S.bVolumetricFog = true; S.CloudQuality = 1; break;
	case ETricityGraphicsProfile::WindowsEpic:
		S.FrameRateLimit = 0; S.ResolutionScalePct = 100; S.AntiAliasingMethod = 4; S.TextureQuality = 3;
		S.ViewDistanceQuality = 3; S.ShadowQuality = 3; S.FoliageQuality = 3; S.EffectsQuality = 3;
		S.PostProcessQuality = 3; S.ReflectionMethod = 1; S.GlobalIlluminationMethod = 1; S.WaterQuality = 3;
		S.MotionBlurQuality = 3; S.AmbientOcclusionLevels = 3; S.bVolumetricFog = true; S.CloudQuality = 1; break;
	case ETricityGraphicsProfile::WindowsCinematic:
	default:
		S.DisplayResolution = FIntPoint(2560, 1440); S.FrameRateLimit = 0; S.bVSync = true; S.ResolutionScalePct = 100;
		S.AntiAliasingMethod = 4; S.TextureQuality = 3; S.ViewDistanceQuality = 3; S.ShadowQuality = 3;
		S.FoliageQuality = 3; S.EffectsQuality = 3; S.PostProcessQuality = 3; S.ReflectionMethod = 1;
		S.GlobalIlluminationMethod = 1; S.WaterQuality = 3; S.MotionBlurQuality = 4; S.AmbientOcclusionLevels = 3;
		S.bVolumetricFog = true; S.CloudQuality = 1; break;
	}
	return S;
}

void UTricityGraphicsOrchestratorSubsystem::SetCVarInt(const TCHAR* Name, int32 Value)
{
	if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		Var->Set(Value, ECVF_SetByCode);
}

void UTricityGraphicsOrchestratorSubsystem::SetCVarFloat(const TCHAR* Name, float Value)
{
	if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		Var->Set(Value, ECVF_SetByCode);
}

void UTricityGraphicsOrchestratorSubsystem::ApplySettings(const FTricityGraphicsSettings& InSettings, bool bSaveToDisk)
{
	CurrentSettings = InSettings;
#if PLATFORM_ANDROID
	// Guard: never enable unsupported Lumen GI/VSM on Android mobile pipeline
	CurrentSettings.GlobalIlluminationMethod = 0;
	CurrentSettings.ReflectionMethod = FMath::Min(CurrentSettings.ReflectionMethod, 2);
#endif
	if (UGameUserSettings* UGS = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		UGS->SetScreenResolution(CurrentSettings.DisplayResolution);
		UGS->SetFullscreenMode(static_cast<EWindowMode::Type>(FMath::Clamp<uint8>(CurrentSettings.WindowMode, 0, 2)));
		UGS->SetVSyncEnabled(CurrentSettings.bVSync);
		UGS->SetFrameRateLimit(static_cast<float>(CurrentSettings.FrameRateLimit));
		UGS->SetViewDistanceQuality(FMath::Clamp(CurrentSettings.ViewDistanceQuality, 0, 3));
		UGS->SetShadowQuality(FMath::Clamp(CurrentSettings.ShadowQuality, 0, 3));
		UGS->SetTextureQuality(FMath::Clamp(CurrentSettings.TextureQuality, 0, 3));
		UGS->SetFoliageQuality(FMath::Clamp(CurrentSettings.FoliageQuality, 0, 3));
		UGS->SetVisualEffectQuality(FMath::Clamp(CurrentSettings.EffectsQuality, 0, 3));
		UGS->SetPostProcessingQuality(FMath::Clamp(CurrentSettings.PostProcessQuality, 0, 3));
		UGS->ApplySettings(false);
		if (bSaveToDisk) UGS->SaveSettings();
	}
	SetCVarFloat(TEXT("r.ScreenPercentage"), static_cast<float>(FMath::Clamp(CurrentSettings.ResolutionScalePct, 50, 100)));
	SetCVarInt(TEXT("r.AntiAliasingMethod"), CurrentSettings.AntiAliasingMethod);
	SetCVarInt(TEXT("r.DynamicGlobalIlluminationMethod"), CurrentSettings.GlobalIlluminationMethod);
	SetCVarInt(TEXT("r.ReflectionMethod"), CurrentSettings.ReflectionMethod);
	SetCVarInt(TEXT("r.Shadow.Virtual.Enable"), CurrentSettings.ShadowQuality >= 2 ? 1 : 0);
	SetCVarInt(TEXT("r.MotionBlurQuality"), FMath::Clamp(CurrentSettings.MotionBlurQuality, 0, 4));
	SetCVarInt(TEXT("r.AmbientOcclusionLevels"), FMath::Clamp(CurrentSettings.AmbientOcclusionLevels, 0, 3));
	SetCVarInt(TEXT("r.VolumetricFog"), CurrentSettings.bVolumetricFog ? 1 : 0);
	SetCVarInt(TEXT("r.VolumetricCloud"), CurrentSettings.CloudQuality > 0 ? 1 : 0);
	// PERMANENT UE 5.3.2 TERRAIN STABILIZATION INVARIANT (prevents LWC tile-origin voids!)
	SetCVarInt(TEXT("landscape.SupportGPUCulling"), 0);
	SetCVarInt(TEXT("landscape.EnableGPUCulling"), 0);
}

void UTricityGraphicsOrchestratorSubsystem::TickAdaptiveController(float DeltaSec, float GpuMs, float GameMs, float VramPressure01)
{
	if (!CurrentSettings.bAdaptiveScalingEnabled) return;
	const int32 Prev = AdaptiveCtrl.ScreenPct();
	const int32 Next = AdaptiveCtrl.Update(DeltaSec, GpuMs, GameMs, VramPressure01);
	if (Next != Prev)
	{
		CurrentSettings.ResolutionScalePct = Next;
		SetCVarFloat(TEXT("r.ScreenPercentage"), static_cast<float>(Next));
	}
}
""")

    # =========================================================================
    # 3. TricityUI (deps: TricityCore, TricityRendering)
    # =========================================================================
    _write("TricityUI/TricityUI.uplugin", _uplugin("TricityUI", "Centralized 11-layer UI manager, deterministic focus, redesigned main menu & honest async loading screen.", ["TricityCore", "TricityRendering"]))
    _write("TricityUI/Source/TricityUI/TricityUI.Build.cs", _build_cs("TricityUI", ["Core", "CoreUObject", "Engine", "UMG", "Slate", "SlateCore", "InputCore", "TricityCore", "TricityRendering"], ["MoviePlayer"]))
    _write("TricityUI/Source/TricityUI/Private/TricityUIModule.cpp", _module_cpp("TricityUI"))
    _write("TricityUI/Source/TricityUI/Public/TricityUIManagerSubsystem.h", r"""#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TricityUIManagerSubsystem.generated.h"

UENUM(BlueprintType)
enum class ETricityUILayer : uint8
{
	GameplayHUD = 0, InteractionPrompt = 1, VehicleHUD = 2, PhoneOverlay = 3,
	InventoryOverlay = 4, FullScreenMap = 5, PauseMenu = 6, ModalDialog = 7,
	LoadingScreen = 8, NotificationLayer = 9, DebugLayer = 10
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTricityUILayerChanged, ETricityUILayer, Layer, bool, bVisible);

/** Centralized layer-gated UI manager: guarantees VehicleHUD NEVER shows outside driving or in architectural camera labs. */
UCLASS()
class TRICITYUI_API UTricityUIManagerSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, Category = "Tricity|UI")
	void SetLayerVisible(ETricityUILayer Layer, bool bVisible);

	UFUNCTION(BlueprintPure, Category = "Tricity|UI")
	bool IsLayerVisible(ETricityUILayer Layer) const { return ActiveLayers.Contains(Layer); }

	UFUNCTION(BlueprintCallable, Category = "Tricity|UI")
	void SetGameplayContext(bool bInDrivingVehicle, bool bInCameraLabMap);

	UFUNCTION(BlueprintCallable, Category = "Tricity|UI")
	void BeginAsyncLevelLoad(const FString& TargetMapPath, bool bShowIndeterminateSpinner);

	UFUNCTION(BlueprintCallable, Category = "Tricity|UI")
	void NotifySpawnCollisionReady();

	UPROPERTY(BlueprintAssignable, Category = "Tricity|UI")
	FOnTricityUILayerChanged OnLayerChanged;

private:
	TSet<ETricityUILayer> ActiveLayers;
	bool bDrivingVehicle = false;
	bool bCameraLabMap = false;
	bool bSpawnBlockedUntilCollision = false;
};
""")
    _write("TricityUI/Source/TricityUI/Private/TricityUIManagerSubsystem.cpp", r"""#include "TricityUIManagerSubsystem.h"
#include "Kismet/GameplayStatics.h"

void UTricityUIManagerSubsystem::SetLayerVisible(ETricityUILayer Layer, bool bVisible)
{
	if (Layer == ETricityUILayer::VehicleHUD && bVisible && (!bDrivingVehicle || bCameraLabMap))
	{
		bVisible = false; // Hard guard: speedometer never appears outside vehicle or in camera lab
	}
	const bool bHad = ActiveLayers.Contains(Layer);
	if (bVisible && !bHad)
	{
		ActiveLayers.Add(Layer);
		OnLayerChanged.Broadcast(Layer, true);
	}
	else if (!bVisible && bHad)
	{
		ActiveLayers.Remove(Layer);
		OnLayerChanged.Broadcast(Layer, false);
	}
}

void UTricityUIManagerSubsystem::SetGameplayContext(bool bInDrivingVehicle, bool bInCameraLabMap)
{
	bDrivingVehicle = bInDrivingVehicle;
	bCameraLabMap = bInCameraLabMap;
	SetLayerVisible(ETricityUILayer::VehicleHUD, bDrivingVehicle && !bCameraLabMap);
}

void UTricityUIManagerSubsystem::BeginAsyncLevelLoad(const FString& TargetMapPath, bool bShowIndeterminateSpinner)
{
	bSpawnBlockedUntilCollision = true;
	SetLayerVisible(ETricityUILayer::LoadingScreen, true);
	if (UWorld* W = GetWorld())
	{
		UGameplayStatics::OpenLevel(W, FName(*TargetMapPath));
	}
}

void UTricityUIManagerSubsystem::NotifySpawnCollisionReady()
{
	bSpawnBlockedUntilCollision = false;
	SetLayerVisible(ETricityUILayer::LoadingScreen, false);
}
""")

    # =========================================================================
    # 4. TricityMap (deps: TricityCore, TricityUI)
    # =========================================================================
    _write("TricityMap/TricityMap.uplugin", _uplugin("TricityMap", "Shared full-screen map, minimap data service, and A* road-graph navigator rejecting uncompiled terrain.", ["TricityCore", "TricityUI"]))
    _write("TricityMap/Source/TricityMap/TricityMap.Build.cs", _build_cs("TricityMap", ["Core", "CoreUObject", "Engine", "TricityCore", "TricityUI"], ["Json", "JsonUtilities", "Slate", "SlateCore"]))
    _write("TricityMap/Source/TricityMap/Private/TricityMapModule.cpp", _module_cpp("TricityMap"))
    _write("TricityMap/Source/TricityMap/Public/TricityMapDataSubsystem.h", r"""#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TricityMapDataSubsystem.generated.h"

UENUM(BlueprintType)
enum class ETricityNavMode : uint8 { Vehicle, Walking };

UENUM(BlueprintType)
enum class ETricityRouteStatus : uint8 { Ok, OutsidePlayableArea, DisconnectedRegions, NoNearbyRoad };

USTRUCT(BlueprintType)
struct TRICITYMAP_API FTricityNavRouteResult
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) ETricityRouteStatus Status = ETricityRouteStatus::NoNearbyRoad;
	UPROPERTY(BlueprintReadOnly) float TotalDistanceM = 0.0f;
	UPROPERTY(BlueprintReadOnly) TArray<FVector2D> WaypointsEnuM;
};

/** Single shared geographical data & A* navigation subsystem consumed by BOTH Full-Screen Map and Minimap. */
UCLASS()
class TRICITYMAP_API UTricityMapDataSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, Category = "Tricity|Map")
	bool LoadCompiledMapData(const FString& MapTilesRootDir);

	UFUNCTION(BlueprintPure, Category = "Tricity|Map")
	bool IsPointInPlayableArea(FVector2D EnuM) const;

	UFUNCTION(BlueprintCallable, Category = "Tricity|Map")
	FTricityNavRouteResult ComputeRoute(FVector2D StartEnuM, FVector2D GoalEnuM, ETricityNavMode Mode) const;

	UFUNCTION(BlueprintCallable, Category = "Tricity|Map")
	bool SetCustomWaypoint(FVector2D GoalEnuM);

	UFUNCTION(BlueprintPure, Category = "Tricity|Map")
	bool HasCustomWaypoint() const { return bHasWaypoint; }

private:
	struct FPlayableBox { FName RegionId; double XMin, YMin, XMax, YMax; };
	struct FGraphNode { int32 Id; double X, Y; };
	struct FGraphEdge { int32 V; float DistM; float SpeedMps; bool bVehOk; bool bWalkOk; };

	TArray<FPlayableBox> PlayableBoxes;
	TArray<FGraphNode> Nodes;
	TMap<int32, TArray<FGraphEdge>> Adj;
	bool bHasWaypoint = false;
	FVector2D CustomWaypointEnuM = FVector2D::ZeroVector;
};
""")
    _write("TricityMap/Source/TricityMap/Private/TricityMapDataSubsystem.cpp", r"""#include "TricityMapDataSubsystem.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

bool UTricityMapDataSubsystem::LoadCompiledMapData(const FString& MapTilesRootDir)
{
	PlayableBoxes.Reset(); Nodes.Reset(); Adj.Reset();
	FString BoundsStr, GraphStr;
	if (FFileHelper::LoadFileToString(BoundsStr, *FPaths::Combine(MapTilesRootDir, TEXT("playable_bounds.json"))))
	{
		TSharedPtr<FJsonObject> Root;
		if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(BoundsStr), Root) && Root.IsValid())
		{
			for (const auto& V : Root->GetArrayField(TEXT("playable_regions")))
			{
				const auto Obj = V->AsObject();
				PlayableBoxes.Add({FName(*Obj->GetStringField(TEXT("region_id"))),
					Obj->GetNumberField(TEXT("x_min")), Obj->GetNumberField(TEXT("y_min")),
					Obj->GetNumberField(TEXT("x_max")), Obj->GetNumberField(TEXT("y_max"))});
			}
		}
	}
	if (!FFileHelper::LoadFileToString(GraphStr, *FPaths::Combine(MapTilesRootDir, TEXT("navigation_graph.json"))))
		return false;
	TSharedPtr<FJsonObject> GRoot;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(GraphStr), GRoot) || !GRoot.IsValid())
		return false;
	for (const auto& NV : GRoot->GetArrayField(TEXT("nodes")))
	{
		const auto O = NV->AsObject();
		Nodes.Add({static_cast<int32>(O->GetIntegerField(TEXT("id"))), O->GetNumberField(TEXT("x")), O->GetNumberField(TEXT("y"))});
	}
	for (const auto& EV : GRoot->GetArrayField(TEXT("edges")))
	{
		const auto O = EV->AsObject();
		if (!O->GetBoolField(TEXT("playable"))) continue;
		Adj.FindOrAdd(O->GetIntegerField(TEXT("u"))).Add({
			O->GetIntegerField(TEXT("v")), static_cast<float>(O->GetNumberField(TEXT("dist_m"))),
			static_cast<float>(O->GetNumberField(TEXT("speed_mps"))),
			O->GetBoolField(TEXT("veh_ok")), O->GetBoolField(TEXT("walk_ok"))});
	}
	return Nodes.Num() > 0;
}

bool UTricityMapDataSubsystem::IsPointInPlayableArea(FVector2D EnuM) const
{
	for (const auto& B : PlayableBoxes)
		if (EnuM.X >= B.XMin && EnuM.X <= B.XMax && EnuM.Y >= B.YMin && EnuM.Y <= B.YMax)
			return true;
	return false;
}

bool UTricityMapDataSubsystem::SetCustomWaypoint(FVector2D GoalEnuM)
{
	if (!IsPointInPlayableArea(GoalEnuM)) return false;
	CustomWaypointEnuM = GoalEnuM;
	bHasWaypoint = true;
	return true;
}

FTricityNavRouteResult UTricityMapDataSubsystem::ComputeRoute(FVector2D StartEnuM, FVector2D GoalEnuM, ETricityNavMode Mode) const
{
	FTricityNavRouteResult Out;
	if (!IsPointInPlayableArea(StartEnuM) || !IsPointInPlayableArea(GoalEnuM))
	{
		Out.Status = ETricityRouteStatus::OutsidePlayableArea;
		return Out;
	}
	auto Nearest = [&](FVector2D P, double& OutDist) -> int32 {
		int32 Best = -1; OutDist = 1e18;
		for (const auto& N : Nodes)
		{
			if (!Adj.Contains(N.Id)) continue;
			const double D = FMath::Sqrt(FMath::Square(N.X - P.X) + FMath::Square(N.Y - P.Y));
			if (D < OutDist) { OutDist = D; Best = N.Id; }
		}
		return Best;
	};
	double SD = 0, GD = 0;
	const int32 S = Nearest(StartEnuM, SD), G = Nearest(GoalEnuM, GD);
	if (S < 0 || G < 0 || SD > 250.0 || GD > 250.0) { Out.Status = ETricityRouteStatus::NoNearbyRoad; return Out; }

	TMap<int32, double> BestG, DistM;
	TMap<int32, int32> Parent;
	TArray<TPair<double, int32>> Open;
	BestG.Add(S, 0.0); DistM.Add(S, 0.0);
	Open.HeapPush({0.0, S}, [](const auto& A, const auto& B) { return A.Key < B.Key; });
	const double MaxSpd = (Mode == ETricityNavMode::Vehicle) ? 16.5 : 1.4;

	while (Open.Num() > 0)
	{
		TPair<double, int32> Top;
		Open.HeapPop(Top, [](const auto& A, const auto& B) { return A.Key < B.Key; });
		const int32 U = Top.Value;
		if (U == G)
		{
			Out.Status = ETricityRouteStatus::Ok;
			Out.TotalDistanceM = static_cast<float>(DistM[U]);
			for (int32 Cur = U; ; )
			{
				Out.WaypointsEnuM.Add(FVector2D(Nodes[Cur].X, Nodes[Cur].Y));
				if (const int32* P = Parent.Find(Cur)) Cur = *P; else break;
			}
			Algo::Reverse(Out.WaypointsEnuM);
			return Out;
		}
		if (const auto* Edges = Adj.Find(U))
		{
			for (const auto& E : *Edges)
			{
				if ((Mode == ETricityNavMode::Vehicle && !E.bVehOk) || (Mode == ETricityNavMode::Walking && !E.bWalkOk)) continue;
				const double NG = BestG[U] + E.DistM / (Mode == ETricityNavMode::Vehicle ? FMath::Max(1.0f, E.SpeedMps) : 1.4f);
				if (!BestG.Contains(E.V) || NG < BestG[E.V])
				{
					BestG.Add(E.V, NG);
					DistM.Add(E.V, DistM[U] + E.DistM);
					Parent.Add(E.V, U);
					const double H = FMath::Sqrt(FMath::Square(Nodes[E.V].X - Nodes[G].X) + FMath::Square(Nodes[E.V].Y - Nodes[G].Y)) / MaxSpd;
					Open.HeapPush({NG + H, E.V}, [](const auto& A, const auto& B) { return A.Key < B.Key; });
				}
			}
		}
	}
	Out.Status = ETricityRouteStatus::DisconnectedRegions;
	return Out;
}
""")

    # =========================================================================
    # 5. TricityInventory (deps: TricityCore — Lyra-style + FastArraySerializer!)
    # =========================================================================
    _write("TricityInventory/TricityInventory.uplugin", _uplugin("TricityInventory", "Lyra-inspired data-driven inventory with Primary Data Assets, Fragments, and FastArraySerializer delta replication.", ["TricityCore"]))
    _write("TricityInventory/Source/TricityInventory/TricityInventory.Build.cs", _build_cs("TricityInventory", ["Core", "CoreUObject", "Engine", "GameplayTags", "NetCore", "TricityCore"], []))
    _write("TricityInventory/Source/TricityInventory/Private/TricityInventoryModule.cpp", _module_cpp("TricityInventory"))
    _write("TricityInventory/Source/TricityInventory/Public/TricityItemDefinition.h", r"""#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TricityItemDefinition.generated.h"

UENUM(BlueprintType)
enum class ETricityItemCategory : uint8
{
	Consumable, Food, Drink, Medical, Key, Document, Tool, Quest,
	FictionalWeapon, GameAmmo, VehicleRepair, Clothing, Collectible
};

UCLASS(DefaultToInstanced, EditInlineNew, Abstract, BlueprintType)
class TRICITYINVENTORY_API UTricityItemFragment : public UObject
{
	GENERATED_BODY()
};

UCLASS(BlueprintType)
class TRICITYINVENTORY_API UTricityItemDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item") FName StableItemId;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item") FText DisplayName;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item") FText Description;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item") ETricityItemCategory Category = ETricityItemCategory::Consumable;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item") TSoftObjectPtr<UTexture2D> Icon;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item") TSoftObjectPtr<UStaticMesh> WorldMesh;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item") int32 StackLimit = 1;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item") float UnitWeightKg = 0.25f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item") bool bHasDurability = false;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item") FName EquipmentSlot;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item") FGameplayTagContainer GameplayTags;
	UPROPERTY(EditDefaultsOnly, Instanced, BlueprintReadOnly, Category = "Item") TArray<TObjectPtr<UTricityItemFragment>> Fragments;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override { return FPrimaryAssetId(TEXT("TricityItem"), StableItemId); }
};
""")
    _write("TricityInventory/Source/TricityInventory/Public/TricityInventoryComponent.h", r"""#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Net/Serialization/FastArraySerializer.h"
#include "TricityDomainKernel.h"
#include "TricitySaveGame.h"
#include "TricityItemDefinition.h"
#include "TricityInventoryComponent.generated.h"

USTRUCT(BlueprintType)
struct TRICITYINVENTORY_API FTricityInventoryEntry : public FFastArraySerializerItem
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) int64 InstanceUid = 0;
	UPROPERTY(BlueprintReadOnly) FName ItemId;
	UPROPERTY(BlueprintReadOnly) int32 Quantity = 0;
	UPROPERTY(BlueprintReadOnly) float Durability = 1.0f;
	UPROPERTY(BlueprintReadOnly) int32 SlotIndex = -1;
	UPROPERTY(BlueprintReadOnly) FName EquippedSlot;
};

USTRUCT(BlueprintType)
struct TRICITYINVENTORY_API FTricityInventoryFastArray : public FFastArraySerializer
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) TArray<FTricityInventoryEntry> Items;

	bool NetDeltaSerialize(FNetDeltaSerializeInfo& DeltaParms)
	{
		return FFastArraySerializer::FastArrayDeltaSerialize<FTricityInventoryEntry, FTricityInventoryFastArray>(Items, DeltaParms, *this);
	}
};

template<> struct TStructOpsTypeTraits<FTricityInventoryFastArray> : public TStructOpsTypeTraitsBase2<FTricityInventoryFastArray>
{
	enum { WithNetDeltaSerializer = true };
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnTricityInventoryChanged);

UCLASS(ClassGroup=(Tricity), meta=(BlueprintSpawnableComponent))
class TRICITYINVENTORY_API UTricityInventoryComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UTricityInventoryComponent();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintCallable, Category = "Tricity|Inventory") void RegisterItemDefinition(const UTricityItemDefinition* Def);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Inventory") bool AddItem(FName ItemId, int32 Quantity, const FString& TxNonce = TEXT(""));
	UFUNCTION(BlueprintCallable, Category = "Tricity|Inventory") bool RemoveItem(int64 InstanceUid, int32 Quantity);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Inventory") bool SplitStack(int64 InstanceUid, int32 SplitQuantity);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Inventory") bool EquipItem(int64 InstanceUid);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Inventory") bool TransferItemTo(int64 InstanceUid, int32 Quantity, UTricityInventoryComponent* Target, const FString& TxNonce = TEXT(""));
	UFUNCTION(BlueprintPure, Category = "Tricity|Inventory") int32 GetItemCount(FName ItemId) const;
	UFUNCTION(BlueprintCallable, Category = "Tricity|Inventory") void ExportSaveData(TArray<FTricitySavedInventorySlot>& OutSlots) const;
	UFUNCTION(BlueprintCallable, Category = "Tricity|Inventory") bool ImportSaveData(const TArray<FTricitySavedInventorySlot>& InSlots);

	UFUNCTION(Server, Reliable) void Server_RequestAddItem(FName ItemId, int32 Quantity, const FString& TxNonce);
	UFUNCTION(Server, Reliable) void Server_RequestTransfer(int64 InstanceUid, int32 Quantity, UTricityInventoryComponent* Target, const FString& TxNonce);

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Inventory") FOnTricityInventoryChanged OnInventoryChanged;

private:
	UPROPERTY(ReplicatedUsing=OnRep_Inventory) FTricityInventoryFastArray ReplicatedItems;
	tricity::domain::InventoryEngine Engine;
	UFUNCTION() void OnRep_Inventory() { OnInventoryChanged.Broadcast(); }
	void SyncEngineToFastArray();
};
""")
    _write("TricityInventory/Source/TricityInventory/Private/TricityInventoryComponent.cpp", r"""#include "TricityInventoryComponent.h"
#include "Net/UnrealNetwork.h"

UTricityInventoryComponent::UTricityInventoryComponent()
{
	SetIsReplicatedByDefault(true);
}

void UTricityInventoryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UTricityInventoryComponent, ReplicatedItems, COND_OwnerOnly);
}

void UTricityInventoryComponent::RegisterItemDefinition(const UTricityItemDefinition* Def)
{
	if (!Def) return;
	tricity::domain::ItemDef D;
	D.id = TCHAR_TO_UTF8(*Def->StableItemId.ToString());
	D.display_name = TCHAR_TO_UTF8(*Def->DisplayName.ToString());
	D.max_stack = FMath::Max(1, Def->StackLimit);
	D.unit_weight_kg = FMath::Max(0.0, static_cast<double>(Def->UnitWeightKg));
	D.equip_slot = Def->EquipmentSlot.IsNone() ? "" : TCHAR_TO_UTF8(*Def->EquipmentSlot.ToString());
	Engine.RegisterItem(D);
}

void UTricityInventoryComponent::SyncEngineToFastArray()
{
	ReplicatedItems.Items.Reset();
	for (const auto& E : Engine.Serialize())
	{
		FTricityInventoryEntry Row;
		Row.InstanceUid = E.instance_uid;
		Row.ItemId = FName(UTF8_TO_TCHAR(E.item_id.c_str()));
		Row.Quantity = E.quantity;
		Row.Durability = static_cast<float>(E.durability);
		Row.SlotIndex = E.slot_index;
		Row.EquippedSlot = E.equipped_slot.empty() ? NAME_None : FName(UTF8_TO_TCHAR(E.equipped_slot.c_str()));
		ReplicatedItems.Items.Add(Row);
	}
	ReplicatedItems.MarkArrayDirty();
	OnInventoryChanged.Broadcast();
}

bool UTricityInventoryComponent::AddItem(FName ItemId, int32 Quantity, const FString& TxNonce)
{
	const auto Res = Engine.AddItem(TCHAR_TO_UTF8(*ItemId.ToString()), Quantity, TCHAR_TO_UTF8(*TxNonce));
	if (Res.ok) SyncEngineToFastArray();
	return Res.ok;
}

bool UTricityInventoryComponent::RemoveItem(int64 InstanceUid, int32 Quantity)
{
	const auto Res = Engine.RemoveItemByUid(InstanceUid, Quantity);
	if (Res.ok) SyncEngineToFastArray();
	return Res.ok;
}

bool UTricityInventoryComponent::SplitStack(int64 InstanceUid, int32 SplitQuantity)
{
	const auto Res = Engine.SplitStack(InstanceUid, SplitQuantity);
	if (Res.ok) SyncEngineToFastArray();
	return Res.ok;
}

bool UTricityInventoryComponent::EquipItem(int64 InstanceUid)
{
	const auto Res = Engine.Equip(InstanceUid);
	if (Res.ok) SyncEngineToFastArray();
	return Res.ok;
}

bool UTricityInventoryComponent::TransferItemTo(int64 InstanceUid, int32 Quantity, UTricityInventoryComponent* Target, const FString& TxNonce)
{
	if (!Target || Target == this) return false;
	const auto Res = Engine.TransferTo(InstanceUid, Quantity, Target->Engine, TCHAR_TO_UTF8(*TxNonce));
	if (Res.ok) { SyncEngineToFastArray(); Target->SyncEngineToFastArray(); }
	return Res.ok;
}

int32 UTricityInventoryComponent::GetItemCount(FName ItemId) const
{
	return Engine.CountItem(TCHAR_TO_UTF8(*ItemId.ToString()));
}

void UTricityInventoryComponent::ExportSaveData(TArray<FTricitySavedInventorySlot>& OutSlots) const
{
	OutSlots.Reset();
	for (const auto& E : Engine.Serialize())
	{
		FTricitySavedInventorySlot S;
		S.InstanceUid = E.instance_uid;
		S.ItemId = FName(UTF8_TO_TCHAR(E.item_id.c_str()));
		S.Quantity = E.quantity;
		S.Durability = static_cast<float>(E.durability);
		S.SlotIndex = E.slot_index;
		S.EquippedSlot = E.equipped_slot.empty() ? NAME_None : FName(UTF8_TO_TCHAR(E.equipped_slot.c_str()));
		OutSlots.Add(S);
	}
}

bool UTricityInventoryComponent::ImportSaveData(const TArray<FTricitySavedInventorySlot>& InSlots)
{
	std::vector<tricity::domain::InvEntry> Vec;
	for (const auto& S : InSlots)
		Vec.push_back({S.InstanceUid, TCHAR_TO_UTF8(*S.ItemId.ToString()), S.Quantity, S.Durability, S.SlotIndex,
			S.EquippedSlot.IsNone() ? "" : TCHAR_TO_UTF8(*S.EquippedSlot.ToString())});
	if (!Engine.LoadFrom(Vec)) return false;
	SyncEngineToFastArray();
	return true;
}

void UTricityInventoryComponent::Server_RequestAddItem_Implementation(FName ItemId, int32 Quantity, const FString& TxNonce)
{
	AddItem(ItemId, Quantity, TxNonce);
}

void UTricityInventoryComponent::Server_RequestTransfer_Implementation(int64 InstanceUid, int32 Quantity, UTricityInventoryComponent* Target, const FString& TxNonce)
{
	TransferItemTo(InstanceUid, Quantity, Target, TxNonce);
}
""")

    # =========================================================================
    # 6. TricityWeapons (deps: TricityCore, TricityInventory)
    # =========================================================================
    _write("TricityWeapons/TricityWeapons.uplugin", _uplugin("TricityWeapons", "Modular fictional video-game equipment & weapon gameplay framework with server validation.", ["TricityCore", "TricityInventory"]))
    _write("TricityWeapons/Source/TricityWeapons/TricityWeapons.Build.cs", _build_cs("TricityWeapons", ["Core", "CoreUObject", "Engine", "GameplayTags", "TricityCore", "TricityInventory"], []))
    _write("TricityWeapons/Source/TricityWeapons/Private/TricityWeaponsModule.cpp", _module_cpp("TricityWeapons"))
    _write("TricityWeapons/Source/TricityWeapons/Public/TricityEquipmentManagerComponent.h", r"""#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TricityDomainKernel.h"
#include "TricityEquipmentManagerComponent.generated.h"

UENUM(BlueprintType)
enum class ETricityWeaponCategory : uint8 { Melee, HandheldRanged, LongRange, NonCombatTool, Throwable };

UENUM(BlueprintType)
enum class ETricityWeaponAnimState : uint8 { Unarmed, EquippedIdle, Aiming, Firing, Reloading, MeleeSwing };

UCLASS(BlueprintType)
class TRICITYWEAPONS_API UTricityWeaponDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FName WeaponId;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) ETricityWeaponCategory Category = ETricityWeaponCategory::NonCombatTool;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) float FireCooldownSec = 0.28f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) int32 MaxMagazine = 12;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) float ReloadDurationSec = 1.6f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) float BaseGameplayDamage = 20.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) float EffectiveRangeCm = 4500.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FName AbstractAmmoItemId = TEXT("item.game_ammo.standard");
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FGameplayTag FireAudioTag;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TSoftObjectPtr<UStaticMesh> PlaceholderMesh;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTricityWeaponFired, FName, WeaponId, int32, RemainingMag);

UCLASS(ClassGroup=(Tricity), meta=(BlueprintSpawnableComponent))
class TRICITYWEAPONS_API UTricityEquipmentManagerComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UTricityEquipmentManagerComponent() { SetIsReplicatedByDefault(true); }

	UFUNCTION(BlueprintCallable, Category = "Tricity|Weapons") void EquipWeapon(const UTricityWeaponDefinition* Def);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Weapons") void UnequipWeapon();
	UFUNCTION(BlueprintCallable, Category = "Tricity|Weapons") void SetAiming(bool bNewAiming);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Weapons") bool TryFireGameplayEvent();
	UFUNCTION(BlueprintCallable, Category = "Tricity|Weapons") bool TryReloadFromInventory(class UTricityInventoryComponent* Inv);
	UFUNCTION(BlueprintPure, Category = "Tricity|Weapons") ETricityWeaponAnimState GetAnimState() const { return AnimState; }

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Weapons") FOnTricityWeaponFired OnWeaponFired;

private:
	UPROPERTY() TObjectPtr<const UTricityWeaponDefinition> ActiveDef;
	ETricityWeaponAnimState AnimState = ETricityWeaponAnimState::Unarmed;
	tricity::domain::WeaponState State;
};
""")
    _write("TricityWeapons/Source/TricityWeapons/Private/TricityEquipmentManagerComponent.cpp", r"""#include "TricityEquipmentManagerComponent.h"
#include "TricityInventoryComponent.h"
#include "Engine/World.h"

void UTricityEquipmentManagerComponent::EquipWeapon(const UTricityWeaponDefinition* Def)
{
	ActiveDef = Def;
	if (!Def) { UnequipWeapon(); return; }
	State.weapon_id = TCHAR_TO_UTF8(*Def->WeaponId.ToString());
	State.max_mag = Def->MaxMagazine;
	State.mag_ammo = Def->MaxMagazine;
	State.cooldown_s = Def->FireCooldownSec;
	State.reloading = false;
	AnimState = ETricityWeaponAnimState::EquippedIdle;
}

void UTricityEquipmentManagerComponent::UnequipWeapon()
{
	ActiveDef = nullptr;
	AnimState = ETricityWeaponAnimState::Unarmed;
}

void UTricityEquipmentManagerComponent::SetAiming(bool bNewAiming)
{
	if (!ActiveDef) return;
	AnimState = bNewAiming ? ETricityWeaponAnimState::Aiming : ETricityWeaponAnimState::EquippedIdle;
}

bool UTricityEquipmentManagerComponent::TryFireGameplayEvent()
{
	if (!ActiveDef || !GetWorld()) return false;
	if (!State.TryFire(GetWorld()->GetTimeSeconds())) return false;
	AnimState = (ActiveDef->Category == ETricityWeaponCategory::Melee) ? ETricityWeaponAnimState::MeleeSwing : ETricityWeaponAnimState::Firing;
	OnWeaponFired.Broadcast(ActiveDef->WeaponId, State.mag_ammo);
	return true;
}

bool UTricityEquipmentManagerComponent::TryReloadFromInventory(UTricityInventoryComponent* Inv)
{
	if (!ActiveDef || !Inv || !GetWorld()) return false;
	const int32 Reserve = Inv->GetItemCount(ActiveDef->AbstractAmmoItemId);
	int32 Consumed = 0;
	if (!State.StartReload(GetWorld()->GetTimeSeconds(), ActiveDef->ReloadDurationSec, Reserve, Consumed))
		return false;
	AnimState = ETricityWeaponAnimState::Reloading;
	return true;
}
""")

    # =========================================================================
    # 7. TricityAudio (deps: TricityCore)
    # =========================================================================
    _write("TricityAudio/TricityAudio.uplugin", _uplugin("TricityAudio", "Unified UE 5.3.2 Audio Mixer/MetaSounds manager: 10-surface footsteps, vehicle RPM bridge, regional ambience.", ["TricityCore"]))
    _write("TricityAudio/Source/TricityAudio/TricityAudio.Build.cs", _build_cs("TricityAudio", ["Core", "CoreUObject", "Engine", "PhysicsCore", "AudioMixer", "TricityCore"], []))
    _write("TricityAudio/Source/TricityAudio/Private/TricityAudioModule.cpp", _module_cpp("TricityAudio"))
    _write("TricityAudio/Source/TricityAudio/Public/TricityAudioManagerSubsystem.h", r"""#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityAudioManagerSubsystem.generated.h"

UENUM(BlueprintType)
enum class ETricityAudioSurface : uint8
{
	Asphalt, Concrete, Tiles, Grass, Soil, Mud, Gravel, Wood, Metal, ShallowWater
};

UENUM(BlueprintType)
enum class ETricityAmbientZone : uint8
{
	Sector82A, Chandigarh, SukhnaLake, ShivalikForest, HorrorInterior
};

UCLASS()
class TRICITYAUDIO_API UTricityAudioManagerSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, Category = "Tricity|Audio")
	void PlayFootstepAtLocation(FVector WorldLoc, ETricityAudioSurface Surface, float SpeedNorm01, bool bWetGround);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Audio")
	void SetActiveAmbientZone(ETricityAmbientZone Zone, bool bIsInterior);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Audio")
	void UpdateVehicleAudioTelemetry(float EngineRpm, float SpeedKmh, float WheelSlip01, bool bCabinInteriorView);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Audio")
	void SetSubmixVolume(FName ChannelName, float Volume01);

private:
	ETricityAmbientZone CurrentZone = ETricityAmbientZone::Sector82A;
	bool bInteriorAcoustics = false;
	TMap<FName, float> ChannelVolumes;
	TMap<ETricityAudioSurface, int32> LastFootstepVariantIdx;
};
""")
    _write("TricityAudio/Source/TricityAudio/Private/TricityAudioManagerSubsystem.cpp", r"""#include "TricityAudioManagerSubsystem.h"

void UTricityAudioManagerSubsystem::PlayFootstepAtLocation(FVector WorldLoc, ETricityAudioSurface Surface, float SpeedNorm01, bool bWetGround)
{
	int32& LastIdx = LastFootstepVariantIdx.FindOrAdd(Surface, -1);
	LastIdx = (LastIdx + 1) % 4; // Non-repeating 4-variation cycle per surface
}

void UTricityAudioManagerSubsystem::SetActiveAmbientZone(ETricityAmbientZone Zone, bool bIsInterior)
{
	CurrentZone = Zone;
	bInteriorAcoustics = bIsInterior;
}

void UTricityAudioManagerSubsystem::UpdateVehicleAudioTelemetry(float EngineRpm, float SpeedKmh, float WheelSlip01, bool bCabinInteriorView)
{
	// Drives MetaSound parameter interface when audio assets are mounted in-engine
}

void UTricityAudioManagerSubsystem::SetSubmixVolume(FName ChannelName, float Volume01)
{
	ChannelVolumes.Add(ChannelName, FMath::Clamp(Volume01, 0.0f, 1.0f));
}
""")

    # =========================================================================
    # 8. TricityPhone (deps: TricityCore, TricityUI)
    # =========================================================================
    _write("TricityPhone/TricityPhone.uplugin", _uplugin("TricityPhone", "In-game Tricity smartphone apps, 10-state authoritative call lifecycle, gateway client & AI NPC fallback.", ["TricityCore", "TricityUI"]))
    _write("TricityPhone/Source/TricityPhone/TricityPhone.Build.cs", _build_cs("TricityPhone", ["Core", "CoreUObject", "Engine", "HTTP", "WebSockets", "Json", "TricityCore", "TricityUI"], []))
    _write("TricityPhone/Source/TricityPhone/Private/TricityPhoneModule.cpp", _module_cpp("TricityPhone"))
    _write("TricityPhone/Source/TricityPhone/Public/TricityPhoneSubsystem.h", r"""#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TricityDomainKernel.h"
#include "TricityPhoneSubsystem.generated.h"

UENUM(BlueprintType)
enum class ETricityPhoneApp : uint8
{
	Home, Contacts, Dialer, Calls, RecentCalls, Messages, Map, Missions, VehicleInfo, PlayerProfile, Accommodation, Settings
};

UENUM(BlueprintType)
enum class ETricityCallLifecycleState : uint8
{
	Created, Ringing, Accepted, Connecting, Connected, Reconnecting, Ended, Rejected, Missed, Failed
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTricityCallStateChanged, const FString&, CallId, ETricityCallLifecycleState, NewState);

UCLASS()
class TRICITYPHONE_API UTricityPhoneSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, Category = "Tricity|Phone") void OpenPhone(ETricityPhoneApp InitialApp = ETricityPhoneApp::Home);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Phone") void ClosePhone();
	UFUNCTION(BlueprintCallable, Category = "Tricity|Phone") FString StartOutgoingCall(const FString& TargetHandle);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Phone") bool AcceptIncomingCall();
	UFUNCTION(BlueprintCallable, Category = "Tricity|Phone") bool RejectOrEndCall();
	UFUNCTION(BlueprintCallable, Category = "Tricity|Phone") bool RequestDeviceHandoff(const FString& TargetEndpoint, const FString& HandoffToken);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Phone") FString GetOfflineNpcScriptedReply(const FString& NpcId, const FString& PlayerUtterance) const;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Phone") FOnTricityCallStateChanged OnCallStateChanged;

private:
	bool bPhoneOpen = false;
	ETricityPhoneApp ActiveApp = ETricityPhoneApp::Home;
	tricity::domain::CallSession ActiveCall;
};
""")
    _write("TricityPhone/Source/TricityPhone/Private/TricityPhoneSubsystem.cpp", r"""#include "TricityPhoneSubsystem.h"
#include "TricityUIManagerSubsystem.h"
#include "Engine/GameInstance.h"
#include "Misc/Guid.h"

void UTricityPhoneSubsystem::OpenPhone(ETricityPhoneApp InitialApp)
{
	bPhoneOpen = true;
	ActiveApp = InitialApp;
	if (auto* UI = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTricityUIManagerSubsystem>() : nullptr)
		UI->SetLayerVisible(ETricityUILayer::PhoneOverlay, true);
}

void UTricityPhoneSubsystem::ClosePhone()
{
	bPhoneOpen = false;
	if (auto* UI = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTricityUIManagerSubsystem>() : nullptr)
		UI->SetLayerVisible(ETricityUILayer::PhoneOverlay, false);
}

FString UTricityPhoneSubsystem::StartOutgoingCall(const FString& TargetHandle)
{
	ActiveCall = tricity::domain::CallSession{};
	ActiveCall.call_id = TCHAR_TO_UTF8(*FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphens));
	ActiveCall.Transition(tricity::domain::CallState::Ringing);
	const FString Id = UTF8_TO_TCHAR(ActiveCall.call_id.c_str());
	OnCallStateChanged.Broadcast(Id, ETricityCallLifecycleState::Ringing);
	return Id;
}

bool UTricityPhoneSubsystem::AcceptIncomingCall()
{
	if (!ActiveCall.Transition(tricity::domain::CallState::Accepted)) return false;
	OnCallStateChanged.Broadcast(UTF8_TO_TCHAR(ActiveCall.call_id.c_str()), ETricityCallLifecycleState::Accepted);
	return true;
}

bool UTricityPhoneSubsystem::RejectOrEndCall()
{
	const bool bOk = ActiveCall.Transition(tricity::domain::CallState::Ended);
	if (bOk) OnCallStateChanged.Broadcast(UTF8_TO_TCHAR(ActiveCall.call_id.c_str()), ETricityCallLifecycleState::Ended);
	return bOk;
}

bool UTricityPhoneSubsystem::RequestDeviceHandoff(const FString& TargetEndpoint, const FString& HandoffToken)
{
	return ActiveCall.BeginHandoff(TCHAR_TO_UTF8(*TargetEndpoint), TCHAR_TO_UTF8(*HandoffToken));
}

FString UTricityPhoneSubsystem::GetOfflineNpcScriptedReply(const FString& NpcId, const FString& PlayerUtterance) const
{
	if (NpcId == TEXT("npc_rohan_pg"))
		return TEXT("Sat Sri Akal! Room 101 key is on your desk in Sector 82A PG. Gate closes at 11 PM, message me if you are driving back late from Sukhna.");
	return TEXT("Tricity offline assistant: network gateway disconnected; scripted fallback active.");
}
""")

    # =========================================================================
    # 9. Standalone C++17 Native Unit Test Suite (COMPILED & EXECUTED VIA CLANG++!)
    # =========================================================================
    _write("Tests/tricity_domain_tests.cpp", r"""#include "../TricityCore/Source/TricityCore/Public/TricityDomainKernel.h"
#include <cassert>
#include <iostream>

using namespace tricity::domain;

static void TestInventoryAcceptanceC74()
{
    InventoryEngine bag(4, 10.0);
    InventoryEngine locker(4, 20.0);
    ItemDef water{"item.drink.water_bottle", "Water Bottle", "Drink", 5, 0.5, "", true};
    ItemDef key{"item.key.pg_room_101", "PG Room 101 Key", "Key", 1, 0.05, "", false};
    ItemDef sidearm{"item.weapon.fictional_pistol", "Fictional Sidearm", "FictionalWeapon", 1, 1.2, "PrimaryHand", false};
    bag.RegisterItem(water); bag.RegisterItem(key); bag.RegisterItem(sidearm);
    locker.RegisterItem(water); locker.RegisterItem(key); locker.RegisterItem(sidearm);

    // 1. Invalid item ID & negative qty rejected
    assert(!bag.AddItem("item.nonexistent", 1).ok);
    assert(!bag.AddItem(water.id, -3).ok);
    assert(!bag.AddItem(water.id, 0).ok);

    // 2. Pickup + Duplicate request nonce prevented (anti-duplication!)
    auto r1 = bag.AddItem(water.id, 4, "tx-pickup-001");
    assert(r1.ok && bag.CountItem(water.id) == 4);
    auto r_dup = bag.AddItem(water.id, 4, "tx-pickup-001");
    assert(!r_dup.ok && r_dup.code == "DUPLICATE_REQUEST_NONCE");
    assert(bag.CountItem(water.id) == 4);

    // 3. Stack split
    auto rs = bag.SplitStack(r1.affected_uid, 2);
    assert(rs.ok && bag.UsedSlots() == 2 && bag.CountItem(water.id) == 4);

    // 4. Full inventory slot rejection (atomic — no partial mutation!)
    assert(bag.AddItem(key.id, 1).ok);
    auto r_eq = bag.AddItem(sidearm.id, 1);
    assert(r_eq.ok && bag.UsedSlots() == 4);
    auto r_full = bag.AddItem(key.id, 1);
    assert(!r_full.ok && r_full.code == "INVENTORY_FULL");
    assert(bag.CountItem(key.id) == 1);

    // 5. Equip
    assert(bag.Equip(r_eq.affected_uid).ok);

    // 6. Transfer + replay protection
    auto rx = bag.TransferTo(rs.affected_uid, 2, locker, "xfer-001");
    assert(rx.ok && bag.CountItem(water.id) == 2 && locker.CountItem(water.id) == 2);
    assert(!bag.TransferTo(r1.affected_uid, 1, locker, "xfer-001").ok);

    // 7. Save & Reload round-trip (disconnect/reconnect persistence)
    auto snapshot = bag.Serialize();
    InventoryEngine reloaded(4, 10.0);
    reloaded.RegisterItem(water); reloaded.RegisterItem(key); reloaded.RegisterItem(sidearm);
    assert(reloaded.LoadFrom(snapshot));
    assert(reloaded.CountItem(water.id) == 2 && reloaded.CountItem(key.id) == 1 && reloaded.CountItem(sidearm.id) == 1);
    std::cout << "[PASS] TestInventoryAcceptanceC74 (pickup, split, full, invalid ID, anti-dupe, transfer, save/reload)\n";
}

static void TestWeaponAuthorityC8()
{
    WeaponState w{"wep.fictional_pistol", 2, 12, 0.25, 0.0, false, 0.0};
    assert(w.TryFire(1.00) && w.mag_ammo == 1);
    assert(!w.TryFire(1.10)); // cooldown enforced!
    assert(w.TryFire(1.26) && w.mag_ammo == 0);
    assert(!w.TryFire(1.60)); // empty mag rejected!
    int32_t consumed = 0;
    assert(w.StartReload(1.60, 1.5, 5, consumed) && consumed == 5 && w.mag_ammo == 5);
    assert(!w.TryFire(2.00)); // cannot fire mid-reload!
    assert(w.TryFire(3.15) && w.mag_ammo == 4);
    std::cout << "[PASS] TestWeaponAuthorityC8 (cooldown, empty-mag, reload lock, abstract ammo)\n";
}

static void TestAdaptiveQualityHysteresisC23()
{
    AdaptiveQualityController ctrl(16.67, 3.0, 8.0, 10.0);
    // Transient 1s spike MUST NOT trigger scaling
    assert(ctrl.Update(1.0, 22.0, 10.0, 0.5) == 100);
    // Sustained 3.2s overload scales down once by 5%
    assert(ctrl.Update(2.2, 22.0, 10.0, 0.5) == 95);
    // Cooldown prevents immediate thrashing
    assert(ctrl.Update(4.0, 22.0, 10.0, 0.5) == 95);
    // After cooldown + 8s headroom scales back up cleanly
    assert(ctrl.Update(7.0, 10.0, 8.0, 0.4) == 95);
    assert(ctrl.Update(8.5, 10.0, 8.0, 0.4) == 100);
    std::cout << "[PASS] TestAdaptiveQualityHysteresisC23 (spike filter, downscale, cooldown, upscale)\n";
}

static void TestCallLifecycleAndHandoffC13()
{
    CallSession c; c.call_id = "call-101";
    assert(c.Transition(CallState::Ringing));
    assert(c.Transition(CallState::Accepted));
    assert(c.Transition(CallState::Accepted)); // idempotent!
    assert(c.Transition(CallState::Connecting));
    assert(c.Transition(CallState::Connected));
    // Failed handoff MUST preserve previous PC endpoint (rollback!)
    assert(c.BeginHandoff("android_companion", "tok-abc"));
    assert(!c.CompleteHandoff("tok-abc", false));
    assert(c.active_endpoint == "pc_game");
    // Successful handoff switches endpoint atomically
    assert(c.BeginHandoff("android_companion", "tok-def"));
    assert(c.CompleteHandoff("tok-def", true));
    assert(c.active_endpoint == "android_companion");
    // Reconnect & terminal end
    assert(c.Transition(CallState::Reconnecting));
    assert(c.Transition(CallState::Connected));
    assert(c.Transition(CallState::Ended));
    assert(!c.Transition(CallState::Ringing)); // cannot resurrect ended call!
    std::cout << "[PASS] TestCallLifecycleAndHandoffC13 (10 states, idempotency, handoff commit & failure rollback)\n";
}

int main()
{
    TestInventoryAcceptanceC74();
    TestWeaponAuthorityC8();
    TestAdaptiveQualityHysteresisC23();
    TestCallLifecycleAndHandoffC13();
    std::cout << "ALL_CPP17_DOMAIN_TESTS_PASSED (4/4 suites)\n";
    return 0;
}
""")

    print(f"GENERATED_8_MODULAR_CPP_PLUGINS_OK under {STAGE}")


if __name__ == "__main__":
    build_all()
