#include <cmath>
#include <iostream>
#include <string>
#include <vector>

#include "TricityDomainKernel.h"

namespace
{
int g_failures = 0;

void Check(bool cond, const char* expr, int line)
{
    if (!cond)
    {
        std::cerr << "[FAIL] line " << line << ": " << expr << "\n";
        ++g_failures;
    }
}

#define EXPECT_TRUE(x) Check((x), #x, __LINE__)
#define EXPECT_EQ(a, b) Check(((a) == (b)), #a " == " #b, __LINE__)

void TestInventoryEngine()
{
    using namespace tricity::domain;
    InventoryEngine inv(/*max_slots=*/3, /*max_weight_kg=*/10.0);
    inv.RegisterItem({"item.ammo.9mm", "9mm Ammo", "ammo", 30, 0.05, "", false});
    inv.RegisterItem({"item.weapon.carbine", "Mk-4 Carbine", "weapon", 1, 3.2, "primary", false});
    inv.RegisterItem({"item.heavy.crate", "Heavy Crate", "misc", 1, 9.0, "", false});

    // Stackable add + idempotent nonce protection
    auto r1 = inv.AddItem("item.ammo.9mm", 45, "tx-001");
    EXPECT_TRUE(r1.ok);
    EXPECT_EQ(inv.CountItem("item.ammo.9mm"), 45);
    EXPECT_EQ(inv.UsedSlots(), 2);

    auto r1_dup = inv.AddItem("item.ammo.9mm", 45, "tx-001");
    EXPECT_TRUE(!r1_dup.ok);
    EXPECT_EQ(r1_dup.code, std::string("DUPLICATE_REQUEST_NONCE"));
    EXPECT_EQ(inv.CountItem("item.ammo.9mm"), 45);

    // Weight cap enforcement (atomic, no partial mutation)
    auto r_heavy = inv.AddItem("item.heavy.crate", 1, "tx-heavy");
    EXPECT_TRUE(!r_heavy.ok);
    EXPECT_EQ(r_heavy.code, std::string("WEIGHT_EXCEEDED"));
    EXPECT_EQ(inv.UsedSlots(), 2);

    // Equip + slot limit enforcement
    auto r_wep = inv.AddItem("item.weapon.carbine", 1, "tx-wep");
    EXPECT_TRUE(r_wep.ok);
    EXPECT_EQ(inv.UsedSlots(), 3);
    EXPECT_TRUE(inv.Equip(r_wep.affected_uid).ok);

    // Full inventory blocks split
    auto r_split_fail = inv.SplitStack(r1.affected_uid, 5);
    EXPECT_TRUE(!r_split_fail.ok);
    EXPECT_EQ(r_split_fail.code, std::string("INVENTORY_FULL"));

    // Transfer between players + rollback safety + round-trip serialization
    InventoryEngine dst(/*max_slots=*/4, /*max_weight_kg=*/20.0);
    dst.RegisterItem({"item.ammo.9mm", "9mm Ammo", "ammo", 30, 0.05, "", false});
    auto r_xfer = inv.TransferTo(r1.affected_uid, 10, dst, "xfer-1");
    EXPECT_TRUE(r_xfer.ok);
    EXPECT_EQ(inv.CountItem("item.ammo.9mm"), 35);
    EXPECT_EQ(dst.CountItem("item.ammo.9mm"), 10);

    auto r_xfer_dup = inv.TransferTo(r1.affected_uid, 5, dst, "xfer-1");
    EXPECT_TRUE(!r_xfer_dup.ok);
    EXPECT_EQ(r_xfer_dup.code, std::string("DUPLICATE_TRANSFER_NONCE"));

    auto saved = inv.Serialize();
    InventoryEngine restored(/*max_slots=*/3, /*max_weight_kg=*/10.0);
    restored.RegisterItem({"item.ammo.9mm", "9mm Ammo", "ammo", 30, 0.05, "", false});
    restored.RegisterItem({"item.weapon.carbine", "Mk-4 Carbine", "weapon", 1, 3.2, "primary", false});
    EXPECT_TRUE(restored.LoadFrom(saved));
    EXPECT_EQ(restored.CountItem("item.ammo.9mm"), 35);
    EXPECT_EQ(restored.CountItem("item.weapon.carbine"), 1);
}

void TestAdaptiveQualityController()
{
    using namespace tricity::domain;
    AdaptiveQualityController qc(/*target_ms=*/16.67, /*down_hold_s=*/3.0, /*up_hold_s=*/8.0, /*cooldown_s=*/10.0);
    EXPECT_EQ(qc.ScreenPct(), 100);

    // Sustained overload > 3s drops screen percentage by 5%
    for (int i = 0; i < 3; ++i)
    {
        qc.Update(1.0, 22.0, 12.0, 0.6);
    }
    EXPECT_EQ(qc.ScreenPct(), 95);

    // Cooldown prevents rapid oscillation even under continued overload
    for (int i = 0; i < 5; ++i)
    {
        qc.Update(1.0, 25.0, 15.0, 0.95);
    }
    EXPECT_EQ(qc.ScreenPct(), 95);

    // After cooldown clears + 8s ample headroom, recovers back to 100%
    for (int i = 0; i < 20; ++i)
    {
        qc.Update(1.0, 9.0, 7.0, 0.4);
    }
    EXPECT_EQ(qc.ScreenPct(), 100);
}

void TestWeaponStateAuthority()
{
    using namespace tricity::domain;
    WeaponState w;
    w.weapon_id = "wep.tricity_carbine";
    w.mag_ammo = 2;
    w.max_mag = 30;
    w.cooldown_s = 0.12;

    EXPECT_TRUE(w.TryFire(1.00));
    EXPECT_EQ(w.mag_ammo, 1);
    EXPECT_TRUE(!w.TryFire(1.05)); // blocked by fire cooldown
    EXPECT_TRUE(w.TryFire(1.13));
    EXPECT_EQ(w.mag_ammo, 0);
    EXPECT_TRUE(!w.TryFire(1.50)); // empty mag

    int32_t consumed = 0;
    EXPECT_TRUE(w.StartReload(2.0, 1.5, 20, consumed));
    EXPECT_EQ(consumed, 20);
    EXPECT_EQ(w.mag_ammo, 20);
    EXPECT_TRUE(!w.TryFire(3.0)); // still reloading
    EXPECT_TRUE(w.TryFire(3.6));  // reload finished
    EXPECT_EQ(w.mag_ammo, 19);
}

void TestCallSessionLifecycle()
{
    using namespace tricity::domain;
    CallSession s;
    s.call_id = "call-100";
    EXPECT_TRUE(s.Transition(CallState::Ringing));
    EXPECT_TRUE(!s.Transition(CallState::Connected)); // cannot skip Accepted/Connecting
    EXPECT_TRUE(s.Transition(CallState::Accepted));
    EXPECT_TRUE(s.Transition(CallState::Connecting));
    EXPECT_TRUE(s.Transition(CallState::Connected));

    // Handoff commit + invalid-token rejection + rollback
    EXPECT_TRUE(s.BeginHandoff("mobile_companion", "tok-abc"));
    EXPECT_TRUE(!s.CompleteHandoff("wrong-tok", true));
    EXPECT_EQ(s.active_endpoint, std::string("pc_game"));
    EXPECT_TRUE(s.CompleteHandoff("tok-abc", true));
    EXPECT_EQ(s.active_endpoint, std::string("mobile_companion"));

    EXPECT_TRUE(s.BeginHandoff("pc_game", "tok-def"));
    EXPECT_TRUE(!s.CompleteHandoff("tok-def", false)); // rollback
    EXPECT_EQ(s.active_endpoint, std::string("mobile_companion"));

    EXPECT_TRUE(s.Transition(CallState::Ended));
    EXPECT_TRUE(!s.Transition(CallState::Connected)); // terminal state
}
} // namespace

int main()
{
    TestInventoryEngine();
    TestAdaptiveQualityController();
    TestWeaponStateAuthority();
    TestCallSessionLifecycle();

    if (g_failures == 0)
    {
        std::cout << "[PASS] All 4 TricityDomainKernel C++17 suites passed (0 failures).\n";
        return 0;
    }
    std::cerr << "[FAIL] TricityDomainKernel C++17 suites had " << g_failures << " failure(s).\n";
    return 1;
}
