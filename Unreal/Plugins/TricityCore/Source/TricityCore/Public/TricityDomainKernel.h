#pragma once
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
