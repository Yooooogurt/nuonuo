#include "../src/pet_state.h"
#include "../src/quotes.h"

#include <cassert>
#include <cmath>
#include <iostream>
#include <set>
#include <string>

using namespace nuonuo;

static void TestHollowKnightWallKickAndSkidDrift() {
    PetEngine engine(404);
    engine.SetWorkArea({0, 0, 1920, 1040});
    engine.SetPetSize(160);
    engine.SetRoamMode(RoamMode::TaskbarOnly);
    engine.InitSpawn();

    engine.TriggerZoomies();
    assert(engine.State() == PetState::ParkourCrouch);

    bool saw_approach_leap = false;
    bool saw_wall_cling = false;
    int max_cling_run = 0;
    int cur_cling_run = 0;
    bool saw_wall_launch = false;
    bool saw_skid_drift = false;
    double drift_slide_px = 0.0;
    int prev_x = engine.Snapshot().x;

    for (int i = 0; i < 1500; ++i) {
        engine.Update(0.016);
        auto st = engine.State();
        auto snap = engine.Snapshot();
        if (st == PetState::WallApproachLeap) saw_approach_leap = true;
        if (st == PetState::WallKickCling) {
            saw_wall_cling = true;
            ++cur_cling_run;
            if (cur_cling_run > max_cling_run) max_cling_run = cur_cling_run;
            assert(snap.sprite == SpriteId::WallKick);
            assert(snap.x == 0 || snap.x == 1920 - 160); // Clinging right onto screen edge!
        } else {
            cur_cling_run = 0;
        }
        if (st == PetState::WallKickLaunch) {
            assert(saw_wall_cling);
            saw_wall_launch = true;
        }
        if (st == PetState::SkidDrift) {
            saw_skid_drift = true;
            assert(snap.sprite == SpriteId::SkidDrift);
            drift_slide_px += std::abs(snap.x - prev_x);
        }
        prev_x = snap.x;
        if (saw_skid_drift && (st == PetState::FlopSleep || st == PetState::GrandpaSit || st == PetState::IdleSit)) {
            break;
        }
    }
    assert(saw_approach_leap && saw_wall_cling && saw_wall_launch && saw_skid_drift);
    assert(max_cling_run <= 5); // Ultra-snappy spring wall-kick (<=80ms, zero sticky stall!)
    assert(drift_slide_px > 200.0); // Long, sleek low-belly drift across the floor!
    std::cout << "[PASS] TestHollowKnightWallKickAndSkidDrift (cling=" << max_cling_run << " ticks, drift slide=" << drift_slide_px << " px)\n";
}

static void TestHairTieFetchThrowChaseBiteAndReturn() {
    PetEngine engine(707);
    engine.SetWorkArea({0, 0, 1920, 1040});
    engine.SetPetSize(160);
    engine.SetRoamMode(RoamMode::TaskbarOnly);
    engine.InitSpawn();

    // Toss a hair tie!
    engine.TriggerThrowHairTieNow();
    assert(engine.GetHairTieMode() == HairTieMode::Flying);
    assert(engine.HairTie().visible);

    bool saw_chase = false;
    bool saw_bite = false;
    bool saw_carry_back = false;
    bool saw_returned_wait = false;

    for (int i = 0; i < 1400; ++i) {
        engine.Update(0.016);
        auto st = engine.State();
        auto snap = engine.Snapshot();
        if (st == PetState::ChaseTie) saw_chase = true;
        if (st == PetState::PounceBite) {
            assert(saw_chase);
            assert(snap.sprite == SpriteId::PounceBite1 || snap.sprite == SpriteId::PounceBite2);
            assert(!engine.HairTie().visible); // Pinned inside bite sprite (no duplicate!)
            saw_bite = true;
        }
        if (st == PetState::CarryTie) {
            assert(saw_bite);
            assert(snap.show_mouth_tie); // Carrying tie in mouth!
            saw_carry_back = true;
        }
        if (saw_carry_back && st == PetState::WaitForThrow) {
            assert(engine.HairTie().visible); // Dropped back at paws ready for user's next throw!
            saw_returned_wait = true;
            break;
        }
    }
    assert(saw_chase && saw_bite && saw_carry_back && saw_returned_wait);
    std::cout << "[PASS] TestHairTieFetchThrowChaseBiteAndReturn\n";
}

static void TestHairTieIgnoredTransitionsToSoloAmbushHunt() {
    PetEngine engine(909);
    engine.SetWorkArea({0, 0, 1920, 1040});
    engine.SetPetSize(160);
    engine.SetRoamMode(RoamMode::TaskbarOnly);
    engine.InitSpawn();

    engine.TriggerSoloHuntStory();
    assert(engine.Story() == BehaviorStory::HairTieSoloHunt);
    assert(engine.HairTie().visible); // Hair tie placed on desktop!

    bool saw_retreat_walk = false;
    bool saw_stalk = false;
    bool saw_ambush_charge = false;
    bool saw_pounce_bite = false;

    for (int i = 0; i < 1500; ++i) {
        engine.Update(0.016);
        auto st = engine.State();
        if (st == PetState::Walk) saw_retreat_walk = true;
        if (st == PetState::SoloStalk) {
            assert(saw_retreat_walk);
            assert(engine.Snapshot().sprite == SpriteId::StalkCrouch);
            saw_stalk = true;
        }
        if (saw_stalk && st == PetState::ChaseTie) saw_ambush_charge = true;
        if (saw_ambush_charge && st == PetState::PounceBite) {
            saw_pounce_bite = true;
            break;
        }
    }
    assert(saw_retreat_walk && saw_stalk && saw_ambush_charge && saw_pounce_bite);
    std::cout << "[PASS] TestHairTieIgnoredTransitionsToSoloAmbushHunt\n";
}

static void TestBeggingStoryAndLowCpuIdle() {
    PetEngine engine(101);
    engine.SetWorkArea({0, 0, 1920, 1040});
    engine.SetPetSize(160);
    engine.SetRoamMode(RoamMode::TaskbarOnly);
    engine.InitSpawn();

    engine.TriggerBeggingStory();
    bool saw_beg = false, saw_flop = false;
    for (int i = 0; i < 900; ++i) {
        engine.Update(0.016);
        if (engine.State() == PetState::BegMeow) saw_beg = true;
        if (engine.State() == PetState::BegFlopActCute) { saw_flop = true; break; }
    }
    assert(saw_beg && saw_flop);

    // Sleep drops cleanly back to 250ms 0% CPU idle
    engine.TriggerSleep();
    for (int i = 0; i < 30; ++i) engine.Update(0.016);
    assert(!engine.NeedsSmoothMotionTick());
    assert(engine.RecommendedTickMs() == 250);
    std::cout << "[PASS] TestBeggingStoryAndLowCpuIdle\n";
}

static void TestQuoteRandomnessAndGlobalDedup() {
    QuoteBank bank;
    // Regression test: MUST succeed with FULL Unicode/Chinese Windows path (previously failed via std::ifstream!)
#ifdef _WIN32
    wchar_t cwd_buf[MAX_PATH] = {};
    DWORD cwd_len = GetCurrentDirectoryW(MAX_PATH, cwd_buf);
    assert(cwd_len > 0 && cwd_len < MAX_PATH);
    std::wstring full_wpath = std::wstring(cwd_buf, cwd_len) + L"\\quotes.txt";
    size_t loaded_wide = bank.LoadFromWideFile(full_wpath);
    assert(loaded_wide >= 140);

    // Also test LoadFromUtf8File with full UTF-8 Chinese path!
    int u8len = WideCharToMultiByte(CP_UTF8, 0, full_wpath.data(), static_cast<int>(full_wpath.size()), nullptr, 0, nullptr, nullptr);
    assert(u8len > 0);
    std::string full_u8path(static_cast<size_t>(u8len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, full_wpath.data(), static_cast<int>(full_wpath.size()), &full_u8path[0], u8len, nullptr, nullptr);
    QuoteBank u8_bank;
    size_t loaded = u8_bank.LoadFromUtf8File(full_u8path);
    assert(loaded == loaded_wide);
#else
    size_t loaded = bank.LoadFromUtf8File("quotes.txt");
    assert(loaded >= 140);
#endif

    // Verify real quotes.txt lines (NOT hardcoded 17-line fallback defaults!) are actually present & reachable
    std::mt19937 rng_all(20261227);
    std::set<std::string> all_any;
    for (int i = 0; i < 75; ++i) {
        all_any.insert(bank.Pick(QuoteCategory::Any, rng_all, 0.0));
    }
    assert(all_any.size() == 75); // All 75 consecutive Any picks are strictly unique quotes from quotes.txt!

    std::mt19937 rng1(123456);
    std::mt19937 rng2(987654);

    // 1. Pulling 30 consecutive quotes across mixed & tiny categories must produce 30 unique lines (zero repeats!)
    std::set<std::string> seen;
    const QuoteCategory cats[] = {
        QuoteCategory::Beg, QuoteCategory::TieBite, QuoteCategory::WallKick,
        QuoteCategory::Grandpa, QuoteCategory::Any, QuoteCategory::Pet,
        QuoteCategory::Sleep, QuoteCategory::Run, QuoteCategory::TieBring
    };
    for (int i = 0; i < 30; ++i) {
        QuoteCategory c = cats[i % 9];
        std::string q = bank.Pick(c, rng1, 0.40);
        assert(!q.empty());
        assert(seen.insert(q).second); // Every single one of the 30 picks is strictly unique!
    }

    // 2. Repeatedly hitting the SAME small category (e.g. TieBite) must spill smoothly into fresh Any quotes instead of looping the same 4 lines!
    std::set<std::string> same_cat_seen;
    for (int i = 0; i < 20; ++i) {
        std::string q = bank.Pick(QuoteCategory::TieBite, rng1, 0.35);
        assert(same_cat_seen.insert(q).second);
    }

    // 3. Different seeds produce genuinely different opening sequences
    QuoteBank bankA, bankB;
    bankA.LoadFromUtf8File("quotes.txt");
    bankB.LoadFromUtf8File("quotes.txt");
    int diffs = 0;
    for (int i = 0; i < 10; ++i) {
        if (bankA.Pick(QuoteCategory::Any, rng1, 0.0) != bankB.Pick(QuoteCategory::Any, rng2, 0.0)) {
            ++diffs;
        }
    }
    assert(diffs >= 8);
    std::cout << "[PASS] TestQuoteRandomnessAndGlobalDedup (wide+utf8 Chinese path loaded=" << loaded << ", 75/75 Any unique, 30/30 mixed unique, 20/20 same-cat unique)\n";
}

static void TestHomerunFeederUrgentInterruptAndEat() {
    PetEngine engine(2026);
    engine.SetWorkArea({0, 0, 1920, 1040});
    engine.SetPetSize(160);
    engine.SetRoamMode(RoamMode::TaskbarOnly);
    engine.InitSpawn();

    // Put Nuonuo into deep sleep far on the left side while feeder sits on the right!
    engine.SetPosition(80, 1040 - 160);
    engine.TriggerSleep();
    assert(engine.State() == PetState::FlopSleep);

    // Trigger Homerunpet Real dispense -> MUST interrupt sleep immediately!
    engine.TriggerFeederDispense();
    assert(engine.Story() == BehaviorStory::FeederRush);
    assert(engine.Feeder().visible);
    assert(engine.Feeder().sprite == FeederSpriteId::Dispense1 || engine.Feeder().sprite == FeederSpriteId::Dispense2);

    bool saw_rush = false;
    bool saw_eat = false;
    std::set<int> eat_frames_seen;
    bool saw_bowl_half = false;
    bool saw_finished_empty = false;

    for (int i = 0; i < 1200; ++i) {
        engine.Update(0.016);
        auto st = engine.State();
        auto snap = engine.Snapshot();
        auto f = engine.Feeder();
        if (st == PetState::RushToFeeder) saw_rush = true;
        if (st == PetState::EatFromFeeder) {
            assert(saw_rush);
            saw_eat = true;
            if (snap.sprite >= SpriteId::EatBowl1 && snap.sprite <= SpriteId::EatBowl6) {
                eat_frames_seen.insert(static_cast<int>(snap.sprite));
            }
            if (f.sprite == FeederSpriteId::Half) saw_bowl_half = true;
        }
        if (saw_eat && st != PetState::EatFromFeeder) {
            assert(f.sprite == FeederSpriteId::Empty);
            saw_finished_empty = true;
            break;
        }
    }
    assert(saw_rush && saw_eat && eat_frames_seen.size() == 6 && saw_bowl_half && saw_finished_empty);

    // Also verify EndlessParkour is IMMEDIATELY interrupted when Homerunpet Real dispenses!
    engine.SetEndlessParkour(true);
    engine.Update(0.5);
    engine.TriggerFeederDispense();
    assert(engine.Story() == BehaviorStory::FeederRush);
    std::cout << "[PASS] TestHomerunFeederUrgentInterruptAndEat\n";
}

int main() {
    TestHollowKnightWallKickAndSkidDrift();
    TestHairTieFetchThrowChaseBiteAndReturn();
    TestHairTieIgnoredTransitionsToSoloAmbushHunt();
    TestBeggingStoryAndLowCpuIdle();
    TestQuoteRandomnessAndGlobalDedup();
    TestHomerunFeederUrgentInterruptAndEat();
    std::cout << "ALL TESTS PASSED!\n";
    return 0;
}
