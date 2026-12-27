#pragma once

#include "quotes.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <string>

namespace nuonuo {

enum class SpriteId {
    IdleSit = 0,
    IdleBlink,
    GrandpaSit,
    FlopSleep,
    SquishPet,
    Walk1, Walk2, Walk3, Walk4, Walk5, Walk6,
    Walk7, Walk8, Walk9, Walk10, Walk11, Walk12,
    Run1, Run2, Run3, Run4, Run5, Run6,
    Run7, Run8, Run9, Run10, Run11, Run12,
    WallKick,
    SkidDrift,
    StalkCrouch,
    PounceBite1,
    PounceBite2,
    EatBowl1, EatBowl2, EatBowl3, EatBowl4, EatBowl5, EatBowl6,
    TalkAbsurd,
    GrabbedDangle,
    NibbleChaos,
    Count
};

enum class FeederSpriteId {
    Empty = 0,
    Dispense1,
    Dispense2,
    Full,
    Half,
    Count
};

enum class RoamMode {
    TaskbarOnly = 0, // 贴任务栏上方左右跑
    FullScreen = 1,  // 全屏幕自由瞎跑
    StayPut = 2      // 留在原地不乱跑
};

enum class BehaviorStory {
    None = 0,
    Begging,          // 走两步 -> 举爪喵你要吃的 -> (被点:傲娇满足 / 被无视:翻肚皮撒娇 -> 委屈大叔坐或睡觉)
    Parkour,          // 压低蓄力 -> 冲墙跳起蹬墙反跳(空洞骑士) -> 反向全速冲刺 -> 急刹漂移 -> 回血
    HairTieFetch,     // 叼皮筋来找你 -> 放脚边等你扔 -> 你扔后极速追猎按住啃咬 -> 叼回来继续让你扔(超时转独自捕猎!)
    HairTieSoloHunt,  // 把皮筋放原地 -> 溜到远处躲好 -> 压低身子伺机而动 -> 暴起冲刺飞扑按住啃咬!
    FeederRush,       // 霍曼Real自动喂食器出粮 -> 最高优先级中断一切动作全速飞奔 -> 全身趴地埋头猛吃!
    PatrolAndPonder,  // 巡街溜达 -> 停下坐正眨眼盯你 -> 大叔坐思考猫生
    NapTime           // 慢走找位置 -> 眯眼打瞌睡 -> 瘫平深睡 -> 睡醒发呆
};

enum class PetState {
    IdleSit = 0,
    DrowsySit,
    GrandpaSit,
    FlopSleep,
    Walk,
    ParkourCrouch,    // Anticipation spring crouch before leaping!
    Zoomies,          // Full continuous parkour sprint (charges at screen walls!)
    WallApproachLeap, // Jumping upward toward screen edge right before wall cling!
    WallKickCling,    // Hollow-Knight wall cling & kick off screen edge!
    WallKickLaunch,   // Parabolic reverse leap launching away from the wall!
    SkidDrift,        // Braking slide/drift with locked legs & forward momentum!
    SettleToTaskbar,  // Soft gravity landing back onto taskbar after drag
    BegMeow,          // Stopped raising paw asking for snacks
    BegFlopActCute,   // Ignored! Flops belly-up acting cute & rolling
    CarryTie,         // Trotting while carrying black hair tie in mouth
    WaitForThrow,     // Dropped hair tie at paws, staring at user waiting for throw!
    SoloStalk,        // Crouched low stalking the hair tie from across the desktop!
    ChaseTie,         // Full-speed hunting sprint toward flying/landed hair tie!
    PounceBite,       // Front paws pinning hair tie down & chewing/nibbling it!
    RushToFeeder,     // Highest-priority turbo sprint to Homerunpet Real feeder!
    EatFromFeeder,    // Whole body flat on ground, head buried below butt height gobbling kibble!
    TalkAbsurd,
    SquishPet,
    NibbleChaos,
    Grabbed
};

enum class HairTieMode {
    Hidden = 0,
    InMouth,
    OnFloorWaiting, // Interactive on floor/taskbar waiting for user to click or drag-throw!
    Flying,         // Real 2D parabolic physics with wall & floor bounce!
    SoloTarget,     // Placed on floor as Nuonuo's solo-hunt prey (still throwable by user!)
    PinnedUnderPaws // Hidden as separate window because PounceBite sprite draws it under paws
};

enum class EffectKind {
    None = 0,
    WallKickBurst,
    SkidDust
};

struct WorkArea {
    int left = 0;
    int top = 0;
    int right = 1920;
    int bottom = 1040;
};

struct HairTieSnapshot {
    bool visible = false;
    bool interactive = false;
    int x = 0;
    int y = 0;
    int size = 44;
    float rot_deg = 0.0f;
    float squash_x = 1.0f;
    float squash_y = 1.0f;
};

struct FeederSnapshot {
    bool visible = false;
    int x = 0;
    int y = 0;
    int size = 156;
    bool facing_left = true; // true: tower on right, ceramic bowl opens left
    FeederSpriteId sprite = FeederSpriteId::Empty;
};

struct PetRenderSnapshot {
    int x = 0;
    int y = 0;
    SpriteId sprite = SpriteId::IdleSit;
    SpriteId prev_sprite = SpriteId::IdleSit;
    float blend_alpha = 1.0f;
    bool facing_right = true;
    int hop_offset_y = 0;
    float scale_x = 1.0f;
    float scale_y = 1.0f;
    float tilt_deg = 0.0f;
    bool show_mouth_tie = false;
    EffectKind effect = EffectKind::None;
    float effect_phase = 0.0f;
    bool bubble_visible = false;
    std::string bubble_text;
};

class PetEngine {
public:
    explicit PetEngine(uint32_t seed = 0x51A7C0DEu) : rng_(seed) {}

    void SetWorkArea(WorkArea area) {
        area_ = area;
        ClampPosition();
        ClampTiePosition();
        ClampFeederPosition();
        if (roam_mode_ == RoamMode::TaskbarOnly && !IsAirborneState(state_) && state_ != PetState::Grabbed) {
            double floor_y = TaskbarY();
            if (std::abs(y_ - floor_y) > 2.0) {
                y_ = floor_y;
                dirty_pos_ = true;
            }
        }
    }

    void SetPetSize(int size_px) {
        bool was_on_taskbar = (std::abs(y_ - TaskbarY()) < 6.0);
        pet_size_ = std::max(80, std::min(340, size_px));
        tie_size_ = std::max(30, static_cast<int>(std::round(pet_size_ * 0.25)));
        feeder_size_ = std::max(78, static_cast<int>(std::round(pet_size_ * 0.98)));
        if (was_on_taskbar || roam_mode_ == RoamMode::TaskbarOnly) {
            if (!IsAirborneState(state_) && state_ != PetState::Grabbed) {
                y_ = TaskbarY();
            }
        }
        ClampPosition();
        ClampTiePosition();
        ClampFeederPosition();
        dirty_pos_ = true;
        dirty_visual_ = true;
        dirty_tie_ = true;
        dirty_feeder_ = true;
    }

    int PetSize() const { return pet_size_; }

    void SetPosition(double x, double y) {
        x_ = x;
        y_ = y;
        ClampPosition();
        dirty_pos_ = true;
    }

    void SetRoamMode(RoamMode mode) {
        if (roam_mode_ == mode) return;
        roam_mode_ = mode;
        if (roam_mode_ == RoamMode::StayPut) {
            endless_parkour_ = false;
            story_ = BehaviorStory::None;
            HideHairTie();
            if (IsMovingState(state_)) {
                EnterState(PetState::IdleSit, 5.0);
            }
        } else if (roam_mode_ == RoamMode::TaskbarOnly) {
            if (state_ != PetState::Grabbed && !IsAirborneState(state_) && std::abs(y_ - TaskbarY()) > 4.0) {
                vy_ = 0.0;
                EnterState(PetState::SettleToTaskbar, 3.5);
            } else if (state_ == PetState::Walk || state_ == PetState::Zoomies || state_ == PetState::CarryTie) {
                target_y_ = TaskbarY();
            }
        }
    }

    RoamMode GetRoamMode() const { return roam_mode_; }

    void SetEndlessParkour(bool enable) {
        endless_parkour_ = enable;
        if (endless_parkour_) {
            if (roam_mode_ == RoamMode::StayPut) {
                roam_mode_ = RoamMode::TaskbarOnly;
            }
            HideHairTie();
            StartParkourStory(true);
        } else if (state_ == PetState::Zoomies) {
            wall_kicks_left_ = 0;
        }
    }

    bool EndlessParkour() const { return endless_parkour_; }

    void SetMuteBubbles(bool mute) {
        mute_bubbles_ = mute;
        if (mute_bubbles_ && bubble_timer_ > 0.0) {
            bubble_timer_ = 0.0;
            bubble_text_.clear();
            dirty_bubble_ = true;
        }
    }

    bool MuteBubbles() const { return mute_bubbles_; }

    QuoteBank& Quotes() { return quotes_; }
    const QuoteBank& Quotes() const { return quotes_; }

    PetState State() const { return state_; }
    BehaviorStory Story() const { return story_; }
    HairTieMode GetHairTieMode() const { return tie_mode_; }

    bool NeedsSmoothMotionTick() const {
        if (transition_alpha_ < 0.999f || squash_timer_ > 0.0 || effect_timer_ > 0.0) return true;
        if (tie_mode_ == HairTieMode::Flying || tie_squash_timer_ > 0.0) return true;
        if (feeder_dispense_timer_ > 0.0) return true;
        switch (state_) {
            case PetState::Walk:
            case PetState::Zoomies:
            case PetState::WallApproachLeap:
            case PetState::WallKickCling:
            case PetState::WallKickLaunch:
            case PetState::SkidDrift:
            case PetState::ParkourCrouch:
            case PetState::SettleToTaskbar:
            case PetState::BegFlopActCute:
            case PetState::NibbleChaos:
            case PetState::Grabbed:
            case PetState::SquishPet:
            case PetState::BegMeow:
            case PetState::CarryTie:
            case PetState::SoloStalk:
            case PetState::ChaseTie:
            case PetState::PounceBite:
            case PetState::RushToFeeder:
            case PetState::EatFromFeeder:
                return true;
            default:
                return false;
        }
    }

    int RecommendedTickMs() const {
        return NeedsSmoothMotionTick() ? 16 : 250;
    }

    void InitSpawn() {
        // Place Homerunpet Real automatic feeder cleanly near the right corner of taskbar/Dock!
        if (!feeder_pos_initialized_) {
            feeder_x_ = static_cast<double>(area_.right - feeder_size_ - 22);
            feeder_y_ = FeederFloorY();
            feeder_pos_initialized_ = true;
            ClampFeederPosition();
        }
        next_auto_dispense_in_ = RandRange(65.0, 115.0);

        x_ = area_.right - pet_size_ - feeder_size_ - 140;
        y_ = TaskbarY();
        ClampPosition();
        facing_right_ = false;
        story_ = BehaviorStory::None;
        story_step_ = 0;
        HideHairTie();
        EnterState(PetState::IdleSit, 2.8, false);
        next_auto_quote_in_ = RandRange(7.0, 13.0);
        std::string intro = quotes_.Pick(QuoteCategory::Any, rng_, 0.0);
        ShowBubble(intro, EstimateBubbleDuration(intro));
        dirty_pos_ = true;
        dirty_visual_ = true;
        dirty_bubble_ = true;
        dirty_feeder_ = true;
    }

    // === Homerunpet Real Automatic Feeder Controls ===

    void SetFeederEnabled(bool enable) {
        if (feeder_enabled_ == enable) return;
        feeder_enabled_ = enable;
        if (!feeder_enabled_) {
            feeder_dispense_timer_ = 0.0;
            feeder_food_level_ = 0.0;
            feeder_pending_rush_ = false;
            if (story_ == BehaviorStory::FeederRush) {
                story_ = BehaviorStory::None;
                EnterState(PetState::IdleSit, 2.0);
            }
        } else {
            ClampFeederPosition();
            next_auto_dispense_in_ = RandRange(55.0, 100.0);
        }
        dirty_feeder_ = true;
    }

    bool FeederEnabled() const { return feeder_enabled_; }

    void SetFeederPosX(int x) {
        feeder_x_ = static_cast<double>(x);
        feeder_y_ = FeederFloorY();
        feeder_pos_initialized_ = true;
        ClampFeederPosition();
        dirty_feeder_ = true;
    }

    int FeederPosX() const { return static_cast<int>(std::round(feeder_x_)); }

    void BeginDragFeeder() {
        feeder_dragging_ = true;
    }

    void DragFeederTo(int x, int /*y*/) {
        feeder_dragging_ = true;
        feeder_x_ = static_cast<double>(x);
        feeder_y_ = FeederFloorY();
        feeder_pos_initialized_ = true;
        ClampFeederPosition();
        dirty_feeder_ = true;
        // If Nuonuo is actively eating while user slides the feeder, keep her nose aligned in the bowl!
        if (state_ == PetState::EatFromFeeder) {
            x_ = ComputeFeederEatX();
            y_ = TaskbarY();
            facing_right_ = feeder_facing_left_;
            ClampPosition();
            dirty_pos_ = true;
            dirty_visual_ = true;
        }
    }

    void EndDragFeeder() {
        feeder_dragging_ = false;
        ClampFeederPosition();
        dirty_feeder_ = true;
    }

    // Dispense fresh kibble from Homerunpet Real!
    // HIGHEST-PRIORITY INTERRUPT: No matter what Nuonuo is doing (sleeping, parkour, chasing hair tie,
    // begging, grandpa sit...), she IMMEDIATELY drops everything and sprints full-speed to bury her head in the bowl!
    void TriggerFeederDispense() {
        feeder_enabled_ = true;
        if (!feeder_pos_initialized_) {
            feeder_x_ = static_cast<double>(area_.right - feeder_size_ - 22);
            feeder_y_ = FeederFloorY();
            feeder_pos_initialized_ = true;
        }
        ClampFeederPosition();
        feeder_dispense_timer_ = 1.05;
        feeder_dispense_anim_ = 0.0;
        feeder_food_level_ = 1.0;
        next_auto_dispense_in_ = RandRange(75.0, 130.0);
        dirty_feeder_ = true;

        if (state_ == PetState::Grabbed) {
            feeder_pending_rush_ = true;
            return;
        }
        StartFeederRush();
    }

    void TriggerSpeakNow() {
        QuoteCategory cat = CategoryForCurrentState();
        std::string line = quotes_.Pick(cat, rng_, cat == QuoteCategory::Any ? 0.0 : 0.65);
        ShowBubble(line, EstimateBubbleDuration(line));
        if (state_ == PetState::IdleSit) {
            story_ = BehaviorStory::None;
            EnterState(PetState::TalkAbsurd, 2.4);
            TriggerSquash(1.06f, 0.94f, 0.22);
        }
    }

    void TriggerBeggingStory() {
        endless_parkour_ = false;
        HideHairTie();
        StartBeggingStory();
    }

    void TriggerZoomies() {
        if (roam_mode_ == RoamMode::StayPut) {
            roam_mode_ = RoamMode::TaskbarOnly;
        }
        HideHairTie();
        StartParkourStory(true);
    }

    // Menu action: instantly toss a black hair tie for Nuonuo to chase, catch, chew & bring back!
    void TriggerThrowHairTieNow() {
        endless_parkour_ = false;
        if (roam_mode_ == RoamMode::StayPut) {
            roam_mode_ = RoamMode::TaskbarOnly;
        }
        // Spawn hair tie near Nuonuo and fling it far across the screen!
        PlaceTieInFrontOfPet();
        ClickThrowHairTie();
    }

    // Menu action: Nuonuo places the hair tie, sneaks away, stalks & pounces by herself!
    void TriggerSoloHuntStory() {
        endless_parkour_ = false;
        if (roam_mode_ == RoamMode::StayPut) {
            roam_mode_ = RoamMode::TaskbarOnly;
        }
        StartHairTieSoloHunt(true);
    }

    void TriggerGrandpaSit() {
        endless_parkour_ = false;
        HideHairTie();
        story_ = BehaviorStory::None;
        EnterState(PetState::GrandpaSit, RandRange(7.5, 12.0));
        if (!mute_bubbles_) {
            std::string line = quotes_.Pick(QuoteCategory::Grandpa, rng_, 0.45);
            ShowBubble(line, EstimateBubbleDuration(line));
        }
    }

    void TriggerSleep() {
        endless_parkour_ = false;
        HideHairTie();
        story_ = BehaviorStory::None;
        EnterState(PetState::FlopSleep, RandRange(10.0, 18.0));
        if (!mute_bubbles_) {
            std::string line = quotes_.Pick(QuoteCategory::Sleep, rng_, 0.45);
            ShowBubble(line, EstimateBubbleDuration(line));
        }
    }

    // === Interactive Hair-Tie Controls (called by HairTieWindow when user clicks or drags/flings!) ===

    void BeginDragHairTie() {
        if (tie_mode_ == HairTieMode::Hidden || tie_mode_ == HairTieMode::InMouth) return;
        tie_dragging_ = true;
        tie_vx_ = 0.0;
        tie_vy_ = 0.0;
        // Nuonuo turns excitedly watching the user hold the hair tie!
        facing_right_ = ((tie_x_ + tie_size_ * 0.5) >= (x_ + pet_size_ * 0.5));
        if (state_ == PetState::WaitForThrow || state_ == PetState::SoloStalk) {
            state_remaining_ = std::max(state_remaining_, 6.0);
        }
        dirty_visual_ = true;
    }

    void DragHairTieTo(int x, int y) {
        if (!tie_dragging_) BeginDragHairTie();
        tie_x_ = static_cast<double>(x);
        tie_y_ = static_cast<double>(y);
        ClampTiePosition();
        facing_right_ = ((tie_x_ + tie_size_ * 0.5) >= (x_ + pet_size_ * 0.5));
        dirty_tie_ = true;
        dirty_visual_ = true;
    }

    void ReleaseHairTieWithVelocity(double vx, double vy) {
        tie_dragging_ = false;
        endless_parkour_ = false;
        if (roam_mode_ == RoamMode::StayPut) {
            roam_mode_ = RoamMode::TaskbarOnly;
        }
        double sf = SizeFactor();
        double speed = std::hypot(vx, vy);
        // Clamp extreme throws safely, give gentle drop a slight bounce
        double max_v = 1650.0 * sf;
        if (speed > max_v) {
            vx = (vx / speed) * max_v;
            vy = (vy / speed) * max_v;
        }
        // Record where user threw from so Nuonuo brings it right back!
        fetch_return_x_ = std::max(static_cast<double>(area_.left + 40),
                                   std::min(static_cast<double>(area_.right - pet_size_ - 40), x_));
        tie_vx_ = vx;
        tie_vy_ = vy;
        tie_mode_ = HairTieMode::Flying;
        dirty_tie_ = true;

        StartChaseThrownTie();
    }

    // Convenient 1-click toss (launches hair tie far away from Nuonuo in a fun high arc!)
    void ClickThrowHairTie() {
        tie_dragging_ = false;
        endless_parkour_ = false;
        if (roam_mode_ == RoamMode::StayPut) {
            roam_mode_ = RoamMode::TaskbarOnly;
        }
        double sf = SizeFactor();
        double mid_x = (area_.left + area_.right) * 0.5;
        double dir = (x_ + pet_size_ * 0.5 > mid_x) ? -1.0 : 1.0;
        fetch_return_x_ = std::max(static_cast<double>(area_.left + 40),
                                   std::min(static_cast<double>(area_.right - pet_size_ - 40), x_));
        tie_vx_ = dir * RandRange(720.0, 1080.0) * sf;
        tie_vy_ = -RandRange(480.0, 660.0) * sf;
        tie_mode_ = HairTieMode::Flying;
        dirty_tie_ = true;

        StartChaseThrownTie();
    }

    void OnPetClicked() {
        // Never interrupt frantic gobbling when her head is buried in the Homerunpet Real bowl!
        if (state_ == PetState::EatFromFeeder) {
            if (!mute_bubbles_) {
                std::string line = quotes_.Pick(QuoteCategory::FeederEat, rng_, 0.15);
                ShowBubble(line, EstimateBubbleDuration(line));
            }
            return;
        }
        if (state_ == PetState::BegMeow || state_ == PetState::BegFlopActCute) {
            story_ = BehaviorStory::None;
            story_step_ = 0;
            EnterState(PetState::SquishPet, 2.3);
            TriggerSquash(1.14f, 0.84f, 0.32);
            if (!mute_bubbles_) {
                std::string line = quotes_.Pick(QuoteCategory::BegRewarded, rng_, 0.30);
                ShowBubble(line, EstimateBubbleDuration(line));
            }
            return;
        }
        if (state_ == PetState::WaitForThrow) {
            // Clicking Nuonuo while she waits at the hair tie conveniently reminds / tosses!
            ClickThrowHairTie();
            return;
        }

        ++recent_pet_clicks_;
        pet_combo_reset_timer_ = 4.0;
        if (recent_pet_clicks_ >= 4) {
            recent_pet_clicks_ = 0;
            endless_parkour_ = false;
            HideHairTie();
            story_ = BehaviorStory::None;
            EnterState(PetState::NibbleChaos, 3.6);
            TriggerSquash(1.12f, 0.86f, 0.28);
            if (!mute_bubbles_) {
                std::string line = quotes_.Pick(QuoteCategory::Pet, rng_, 0.45);
                ShowBubble(line, EstimateBubbleDuration(line));
            }
            return;
        }
        story_ = BehaviorStory::None;
        HideHairTie();
        EnterState(PetState::SquishPet, 1.9);
        TriggerSquash(1.15f, 0.83f, 0.30);
        if (!mute_bubbles_) {
            std::string line = quotes_.Pick(QuoteCategory::Pet, rng_, 0.45);
            ShowBubble(line, EstimateBubbleDuration(line));
        }
    }

    void OnDoubleClicked() {
        if (roam_mode_ != RoamMode::StayPut) {
            HideHairTie();
            StartParkourStory(true);
        } else {
            TriggerBeggingStory();
        }
    }

    void BeginDrag() {
        if (state_ != PetState::Grabbed) {
            story_ = BehaviorStory::None;
            HideHairTie();
            EnterState(PetState::Grabbed, 9999.0);
            TriggerSquash(0.92f, 1.10f, 0.22);
            if (!mute_bubbles_) {
                std::string line = quotes_.Pick(QuoteCategory::Grab, rng_, 0.40);
                ShowBubble(line, EstimateBubbleDuration(line));
            }
        }
    }

    void DragTo(int x, int y) {
        if (state_ != PetState::Grabbed) {
            BeginDrag();
        }
        double dx = static_cast<double>(x) - x_;
        if (std::abs(dx) > 3.0) {
            facing_right_ = (dx > 0.0);
            tilt_deg_ = static_cast<float>(std::max(-14.0, std::min(14.0, -dx * 0.65)));
            dirty_visual_ = true;
        }
        x_ = static_cast<double>(x);
        y_ = static_cast<double>(y);
        ClampPosition();
        dirty_pos_ = true;
    }

    void EndDrag() {
        if (state_ == PetState::Grabbed) {
            tilt_deg_ = 0.0f;
            if (feeder_enabled_ && (feeder_pending_rush_ || feeder_food_level_ > 0.05)) {
                feeder_pending_rush_ = false;
                StartFeederRush();
                return;
            }
            if (roam_mode_ == RoamMode::TaskbarOnly && std::abs(y_ - TaskbarY()) > 4.0) {
                vy_ = 0.0;
                EnterState(PetState::SettleToTaskbar, 4.0);
            } else {
                EnterState(PetState::IdleSit, RandRange(2.2, 4.2));
                TriggerSquash(1.10f, 0.88f, 0.24);
            }
        }
    }

    // Advance simulation by dt seconds. Returns true if anything changed.
    bool Update(double dt) {
        if (dt <= 0.0) return false;
        dt = std::min(dt, 0.08);

        SpriteId prev_sprite = current_sprite_;
        float prev_blend = transition_alpha_;
        bool prev_facing = facing_right_;
        int prev_hop = hop_offset_y_;
        float prev_sx = scale_x_;
        float prev_sy = scale_y_;
        float prev_tilt = tilt_deg_;
        EffectKind prev_eff = effect_;
        float prev_eff_ph = effect_phase_;
        int prev_ix = static_cast<int>(std::round(x_));
        int prev_iy = static_cast<int>(std::round(y_));

        if (pet_combo_reset_timer_ > 0.0) {
            pet_combo_reset_timer_ -= dt;
            if (pet_combo_reset_timer_ <= 0.0) recent_pet_clicks_ = 0;
        }

        // Advance cross-fade
        if (transition_alpha_ < 1.0f) {
            transition_alpha_ = std::min(1.0f, transition_alpha_ + static_cast<float>(dt / transition_duration_));
        }

        // Advance elastic squash-stretch spring
        if (squash_timer_ > 0.0) {
            squash_timer_ = std::max(0.0, squash_timer_ - dt);
            double u = 1.0 - (squash_timer_ / squash_duration_);
            double env = std::exp(-3.6 * u) * std::cos(u * kPi * 1.5);
            scale_x_ = 1.0f + static_cast<float>((squash_target_x_ - 1.0f) * env);
            scale_y_ = 1.0f + static_cast<float>((squash_target_y_ - 1.0f) * env);
            if (squash_timer_ <= 0.0) {
                scale_x_ = 1.0f;
                scale_y_ = 1.0f;
            }
        } else {
            scale_x_ = 1.0f;
            scale_y_ = 1.0f;
        }

        // Advance manga VFX (wall-kick burst / skid dust)
        if (effect_timer_ > 0.0) {
            effect_timer_ = std::max(0.0, effect_timer_ - dt);
            effect_phase_ = static_cast<float>(1.0 - (effect_timer_ / std::max(0.05, effect_duration_)));
            if (effect_timer_ <= 0.0) {
                effect_ = EffectKind::None;
                effect_phase_ = 0.0f;
            }
        }

        // Advance hair-tie 2D physics & Homerunpet Real feeder schedule/dispense animation
        UpdateHairTiePhysics(dt);
        UpdateFeeder(dt);

        // Update speech bubble lifetime
        if (bubble_timer_ > 0.0) {
            bubble_timer_ -= dt;
            if (bubble_timer_ <= 0.0) {
                bubble_timer_ = 0.0;
                bubble_text_.clear();
                dirty_bubble_ = true;
            }
        }

        // Ambient autonomous quotes (avoid clobbering scripted beats)
        bool in_scripted = (state_ == PetState::BegMeow || state_ == PetState::BegFlopActCute ||
                            state_ == PetState::WaitForThrow || state_ == PetState::SoloStalk ||
                            state_ == PetState::PounceBite || state_ == PetState::WallKickCling ||
                            state_ == PetState::RushToFeeder || state_ == PetState::EatFromFeeder);
        if (!mute_bubbles_ && !in_scripted && state_ != PetState::Grabbed) {
            next_auto_quote_in_ -= dt;
            if (next_auto_quote_in_ <= 0.0) {
                next_auto_quote_in_ = RandRange(12.0, 24.0);
                if (bubble_timer_ <= 0.0) {
                    QuoteCategory cat = CategoryForCurrentState();
                    std::string line = quotes_.Pick(cat, rng_, cat == QuoteCategory::Any ? 0.0 : 0.65);
                    ShowBubble(line, EstimateBubbleDuration(line));
                    if (state_ == PetState::IdleSit && story_ == BehaviorStory::None) {
                        EnterState(PetState::TalkAbsurd, 2.3);
                    }
                }
            }
        }

        state_elapsed_ += dt;
        state_remaining_ -= dt;
        anim_timer_ += dt;

        switch (state_) {
            case PetState::IdleSit:
                tilt_deg_ = 0.0f;
                UpdateIdleSit(dt);
                break;
            case PetState::DrowsySit:
                tilt_deg_ = 0.0f;
                hop_offset_y_ = 0;
                current_sprite_ = (std::fmod(anim_timer_, 1.1) < 0.78) ? SpriteId::IdleBlink : SpriteId::IdleSit;
                break;
            case PetState::GrandpaSit:
                tilt_deg_ = 0.0f;
                current_sprite_ = SpriteId::GrandpaSit;
                hop_offset_y_ = 0;
                break;
            case PetState::FlopSleep:
                tilt_deg_ = 0.0f;
                current_sprite_ = SpriteId::FlopSleep;
                hop_offset_y_ = 0;
                break;
            case PetState::TalkAbsurd:
                tilt_deg_ = 0.0f;
                current_sprite_ = SpriteId::TalkAbsurd;
                hop_offset_y_ = 0;
                break;
            case PetState::BegMeow:
                current_sprite_ = SpriteId::TalkAbsurd;
                {
                    double pulse = std::sin(anim_timer_ * 4.2);
                    hop_offset_y_ = -static_cast<int>(std::round(std::max(0.0, pulse) * 3.0));
                    tilt_deg_ = static_cast<float>(std::sin(anim_timer_ * 2.6) * 2.5);
                }
                break;
            case PetState::BegFlopActCute:
            case PetState::NibbleChaos:
                current_sprite_ = SpriteId::NibbleChaos;
                {
                    double w = std::sin(anim_timer_ * 5.2);
                    tilt_deg_ = static_cast<float>(w * 6.5);
                    hop_offset_y_ = -static_cast<int>(std::round(std::abs(w) * 3.5));
                }
                break;
            case PetState::SquishPet:
                tilt_deg_ = 0.0f;
                current_sprite_ = SpriteId::SquishPet;
                hop_offset_y_ = 0;
                break;
            case PetState::Grabbed:
                current_sprite_ = SpriteId::GrabbedDangle;
                hop_offset_y_ = 0;
                tilt_deg_ *= static_cast<float>(std::exp(-8.0 * dt));
                if (std::abs(tilt_deg_) < 0.25f) tilt_deg_ = 0.0f;
                break;
            case PetState::ParkourCrouch:
                UpdateParkourCrouch();
                break;
            case PetState::SettleToTaskbar:
                UpdateSettleToTaskbar(dt);
                break;
            case PetState::Walk:
            case PetState::CarryTie:
                UpdateWalkOrCarry(dt);
                break;
            case PetState::Zoomies:
                UpdateParkourSprint(dt);
                break;
            case PetState::WallApproachLeap:
                UpdateWallApproachLeap(dt);
                break;
            case PetState::WallKickCling:
                UpdateWallKickCling();
                break;
            case PetState::WallKickLaunch:
                UpdateWallKickLaunch(dt);
                break;
            case PetState::SkidDrift:
                UpdateSkidDrift(dt);
                break;
            case PetState::WaitForThrow:
                UpdateWaitForThrow(dt);
                break;
            case PetState::SoloStalk:
                UpdateSoloStalk();
                break;
            case PetState::ChaseTie:
                UpdateChaseTie(dt);
                break;
            case PetState::PounceBite:
                UpdatePounceBite();
                break;
            case PetState::RushToFeeder:
                UpdateRushToFeeder(dt);
                break;
            case PetState::EatFromFeeder:
                UpdateEatFromFeeder(dt);
                break;
        }

        if (state_ != PetState::Grabbed && state_remaining_ <= 0.0) {
            AdvanceStoryOrPickNext();
        }

        int new_ix = static_cast<int>(std::round(x_));
        int new_iy = static_cast<int>(std::round(y_));

        if (new_ix != prev_ix || new_iy != prev_iy || hop_offset_y_ != prev_hop) {
            dirty_pos_ = true;
        }
        if (current_sprite_ != prev_sprite ||
            facing_right_ != prev_facing ||
            std::abs(transition_alpha_ - prev_blend) > 0.01f ||
            std::abs(scale_x_ - prev_sx) > 0.004f ||
            std::abs(scale_y_ - prev_sy) > 0.004f ||
            std::abs(tilt_deg_ - prev_tilt) > 0.25f ||
            effect_ != prev_eff ||
            std::abs(effect_phase_ - prev_eff_ph) > 0.02f) {
            dirty_visual_ = true;
        }

        return dirty_pos_ || dirty_visual_ || dirty_bubble_ || dirty_tie_ || dirty_feeder_;
    }

    bool ConsumeDirtyPos() { bool v = dirty_pos_; dirty_pos_ = false; return v; }
    bool ConsumeDirtyVisual() { bool v = dirty_visual_; dirty_visual_ = false; return v; }
    bool ConsumeDirtyBubble() { bool v = dirty_bubble_; dirty_bubble_ = false; return v; }
    bool ConsumeDirtyTie() { bool v = dirty_tie_; dirty_tie_ = false; return v; }
    bool ConsumeDirtyFeeder() { bool v = dirty_feeder_; dirty_feeder_ = false; return v; }

    PetRenderSnapshot Snapshot() const {
        PetRenderSnapshot s;
        s.x = static_cast<int>(std::round(x_));
        s.y = static_cast<int>(std::round(y_)) + hop_offset_y_;
        s.sprite = current_sprite_;
        s.prev_sprite = prev_sprite_;
        s.blend_alpha = transition_alpha_;
        s.facing_right = facing_right_;
        s.hop_offset_y = hop_offset_y_;
        s.scale_x = scale_x_;
        s.scale_y = scale_y_;
        s.tilt_deg = tilt_deg_;
        s.show_mouth_tie = (tie_mode_ == HairTieMode::InMouth);
        s.effect = effect_;
        s.effect_phase = effect_phase_;
        s.bubble_visible = (bubble_timer_ > 0.0 && !bubble_text_.empty());
        s.bubble_text = bubble_text_;
        return s;
    }

    HairTieSnapshot HairTie() const {
        HairTieSnapshot t;
        t.visible = (tie_mode_ == HairTieMode::OnFloorWaiting ||
                     tie_mode_ == HairTieMode::Flying ||
                     tie_mode_ == HairTieMode::SoloTarget);
        t.interactive = t.visible;
        t.x = static_cast<int>(std::round(tie_x_));
        t.y = static_cast<int>(std::round(tie_y_));
        t.size = tie_size_;
        t.rot_deg = tie_rot_deg_;
        t.squash_x = tie_squash_x_;
        t.squash_y = tie_squash_y_;
        return t;
    }

    FeederSnapshot Feeder() const {
        FeederSnapshot f;
        f.visible = feeder_enabled_;
        f.x = static_cast<int>(std::round(feeder_x_));
        f.y = static_cast<int>(std::round(feeder_y_));
        f.size = feeder_size_;
        f.facing_left = feeder_facing_left_;
        f.sprite = CurrentFeederSprite();
        return f;
    }

private:
    static constexpr double kPi = 3.14159265358979323846;

    WorkArea area_;
    int pet_size_ = 160;
    double x_ = 200.0;
    double y_ = 200.0;
    double target_x_ = 400.0;
    double target_y_ = 200.0;
    double vx_ = 0.0;
    double vy_ = 0.0;
    double max_speed_px_ = 120.0;
    double current_speed_px_ = 0.0;
    double stride_accum_px_ = 0.0;

    // Wall-kick & Parkour tracking
    bool parkour_charging_wall_ = false;
    bool wall_is_left_ = true;
    int wall_kicks_left_ = 0;
    bool skid_after_sprint_ = false;

    // Hair-tie prop physics & fetch state
    HairTieMode tie_mode_ = HairTieMode::Hidden;
    int tie_size_ = 42;
    double tie_x_ = 300.0;
    double tie_y_ = 300.0;
    double tie_vx_ = 0.0;
    double tie_vy_ = 0.0;
    float tie_rot_deg_ = 0.0f;
    float tie_squash_x_ = 1.0f;
    float tie_squash_y_ = 1.0f;
    double tie_squash_timer_ = 0.0;
    bool tie_dragging_ = false;
    double fetch_return_x_ = 500.0;
    int solo_hunt_rounds_left_ = 0;

    // Homerunpet Real automatic feeder state
    bool feeder_enabled_ = true;
    bool feeder_pos_initialized_ = false;
    bool feeder_dragging_ = false;
    bool feeder_facing_left_ = true;
    int feeder_size_ = 156;
    double feeder_x_ = 1600.0;
    double feeder_y_ = 880.0;
    double feeder_dispense_timer_ = 0.0;
    double feeder_dispense_anim_ = 0.0;
    double feeder_food_level_ = 0.0; // 0 = empty, 0.5 = half, 1.0 = full
    double next_auto_dispense_in_ = 85.0;
    bool feeder_pending_rush_ = false;
    FeederSpriteId last_feeder_sprite_ = FeederSpriteId::Empty;

    // Coherent behavior story state
    BehaviorStory story_ = BehaviorStory::None;
    int story_step_ = 0;

    PetState state_ = PetState::IdleSit;
    SpriteId current_sprite_ = SpriteId::IdleSit;
    SpriteId prev_sprite_ = SpriteId::IdleSit;
    float transition_alpha_ = 1.0f;
    double transition_duration_ = 0.16;

    bool facing_right_ = true;
    int hop_offset_y_ = 0;

    // Elastic squash-stretch & tilt
    float scale_x_ = 1.0f;
    float scale_y_ = 1.0f;
    float squash_target_x_ = 1.0f;
    float squash_target_y_ = 1.0f;
    double squash_timer_ = 0.0;
    double squash_duration_ = 0.25;
    float tilt_deg_ = 0.0f;

    // Lightweight manga VFX
    EffectKind effect_ = EffectKind::None;
    double effect_timer_ = 0.0;
    double effect_duration_ = 0.22;
    float effect_phase_ = 0.0f;

    double state_elapsed_ = 0.0;
    double state_remaining_ = 4.0;
    double anim_timer_ = 0.0;

    // Natural blinking while sitting idle
    double blink_cooldown_ = 3.0;
    double blink_hold_ = 0.0;

    // Speech bubble state
    std::string bubble_text_;
    double bubble_timer_ = 0.0;
    double next_auto_quote_in_ = 12.0;

    // User modes & interaction state
    RoamMode roam_mode_ = RoamMode::TaskbarOnly;
    bool endless_parkour_ = false;
    bool mute_bubbles_ = false;
    int recent_pet_clicks_ = 0;
    double pet_combo_reset_timer_ = 0.0;

    // Dirty flags
    bool dirty_pos_ = true;
    bool dirty_visual_ = true;
    bool dirty_bubble_ = false;
    bool dirty_tie_ = false;
    bool dirty_feeder_ = true;

    QuoteBank quotes_;
    std::mt19937 rng_;

    double SizeFactor() const { return static_cast<double>(pet_size_) / 160.0; }

    static bool IsMovingState(PetState st) {
        return st == PetState::Walk || st == PetState::Zoomies ||
               st == PetState::WallApproachLeap || st == PetState::WallKickCling ||
               st == PetState::WallKickLaunch || st == PetState::SkidDrift ||
               st == PetState::ParkourCrouch || st == PetState::SettleToTaskbar ||
               st == PetState::CarryTie || st == PetState::ChaseTie ||
               st == PetState::RushToFeeder;
    }

    static bool IsAirborneState(PetState st) {
        return st == PetState::WallApproachLeap || st == PetState::WallKickCling ||
               st == PetState::WallKickLaunch || st == PetState::SettleToTaskbar;
    }

    double TaskbarY() const {
        return static_cast<double>(std::max(area_.top, area_.bottom - pet_size_));
    }

    double TieFloorY() const {
        return static_cast<double>(std::max(area_.top, area_.bottom - tie_size_ - 2));
    }

    double FeederFloorY() const {
        return static_cast<double>(std::max(area_.top, area_.bottom - feeder_size_));
    }

    void ClampFeederPosition() {
        double min_x = static_cast<double>(area_.left + 8);
        double max_x = static_cast<double>(std::max(area_.left + 8, area_.right - feeder_size_ - 8));
        feeder_x_ = std::max(min_x, std::min(max_x, feeder_x_));
        feeder_y_ = FeederFloorY();
        double mid_x = (area_.left + area_.right) * 0.5;
        bool new_facing_left = ((feeder_x_ + feeder_size_ * 0.5) >= mid_x);
        if (new_facing_left != feeder_facing_left_) {
            feeder_facing_left_ = new_facing_left;
            dirty_feeder_ = true;
        }
    }

    // Exact X coordinate where Nuonuo's buried head sits dead-center inside the white ceramic bowl!
    double ComputeFeederEatX() const {
        double bowl_cx = feeder_facing_left_
            ? (feeder_x_ + feeder_size_ * 0.29)
            : (feeder_x_ + feeder_size_ * 0.71);
        double eat_x = feeder_facing_left_
            ? (bowl_cx - pet_size_ * 0.81)
            : (bowl_cx - pet_size_ * 0.19);
        double max_x = static_cast<double>(std::max(area_.left, area_.right - pet_size_));
        return std::max(static_cast<double>(area_.left), std::min(max_x, eat_x));
    }

    FeederSpriteId CurrentFeederSprite() const {
        if (feeder_dispense_timer_ > 0.0) {
            int phase = static_cast<int>(feeder_dispense_anim_ / 0.14) % 2;
            return (phase == 0) ? FeederSpriteId::Dispense1 : FeederSpriteId::Dispense2;
        }
        if (feeder_food_level_ > 0.52) return FeederSpriteId::Full;
        if (feeder_food_level_ > 0.05) return FeederSpriteId::Half;
        return FeederSpriteId::Empty;
    }

    double RandRange(double lo, double hi) {
        std::uniform_real_distribution<double> d(lo, hi);
        return d(rng_);
    }

    int RandInt(int lo, int hi) {
        std::uniform_int_distribution<int> d(lo, hi);
        return d(rng_);
    }

    void ClampPosition() {
        double max_x = static_cast<double>(std::max(area_.left, area_.right - pet_size_));
        double max_y = static_cast<double>(std::max(area_.top, area_.bottom - pet_size_));
        x_ = std::max(static_cast<double>(area_.left), std::min(max_x, x_));
        y_ = std::max(static_cast<double>(area_.top), std::min(max_y, y_));
    }

    void ClampTiePosition() {
        double max_x = static_cast<double>(std::max(area_.left, area_.right - tie_size_));
        double max_y = static_cast<double>(std::max(area_.top, area_.bottom - tie_size_));
        tie_x_ = std::max(static_cast<double>(area_.left), std::min(max_x, tie_x_));
        tie_y_ = std::max(static_cast<double>(area_.top), std::min(max_y, tie_y_));
    }

    void HideHairTie() {
        if (tie_mode_ != HairTieMode::Hidden) {
            tie_mode_ = HairTieMode::Hidden;
            tie_dragging_ = false;
            tie_vx_ = 0.0;
            tie_vy_ = 0.0;
            dirty_tie_ = true;
            dirty_visual_ = true;
        }
    }

    void PlaceTieInFrontOfPet() {
        double offset = facing_right_ ? (pet_size_ * 0.78) : (-tie_size_ + pet_size_ * 0.22);
        tie_x_ = x_ + offset;
        tie_y_ = (roam_mode_ == RoamMode::TaskbarOnly)
            ? TieFloorY()
            : std::min(TieFloorY(), y_ + pet_size_ - tie_size_ - 2);
        ClampTiePosition();
        tie_vx_ = 0.0;
        tie_vy_ = 0.0;
        tie_rot_deg_ = 0.0f;
        dirty_tie_ = true;
    }

    static double EstimateBubbleDuration(const std::string& utf8) {
        double chars = static_cast<double>(utf8.size()) / 2.6;
        return std::max(3.8, std::min(6.8, 2.5 + chars * 0.16));
    }

    void ShowBubble(const std::string& text, double seconds) {
        if (mute_bubbles_) return;
        bubble_text_ = text;
        bubble_timer_ = seconds;
        dirty_bubble_ = true;
    }

    void TriggerSquash(float sx, float sy, double duration_sec) {
        squash_target_x_ = sx;
        squash_target_y_ = sy;
        squash_duration_ = std::max(0.08, duration_sec);
        squash_timer_ = squash_duration_;
        dirty_visual_ = true;
    }

    void TriggerEffect(EffectKind eff, double duration_sec) {
        effect_ = eff;
        effect_duration_ = std::max(0.08, duration_sec);
        effect_timer_ = effect_duration_;
        effect_phase_ = 0.0f;
        dirty_visual_ = true;
    }

    QuoteCategory CategoryForCurrentState() const {
        switch (state_) {
            case PetState::GrandpaSit: return QuoteCategory::Grandpa;
            case PetState::WallKickCling:
            case PetState::WallKickLaunch:
            case PetState::SkidDrift: return QuoteCategory::WallKick;
            case PetState::Zoomies:
            case PetState::ParkourCrouch: return QuoteCategory::Run;
            case PetState::FlopSleep: return QuoteCategory::Sleep;
            case PetState::BegMeow: return QuoteCategory::Beg;
            case PetState::BegFlopActCute: return QuoteCategory::BegIgnored;
            case PetState::WaitForThrow: return QuoteCategory::TieBring;
            case PetState::SoloStalk: return QuoteCategory::TieStalk;
            case PetState::PounceBite: return QuoteCategory::TieBite;
            case PetState::RushToFeeder: return QuoteCategory::FeederDispense;
            case PetState::EatFromFeeder: return QuoteCategory::FeederEat;
            case PetState::SquishPet:
            case PetState::NibbleChaos: return QuoteCategory::Pet;
            case PetState::Grabbed: return QuoteCategory::Grab;
            default: return QuoteCategory::Any;
        }
    }

    void EnterState(PetState st, double duration, bool smooth_crossfade = true) {
        SpriteId old_sprite = current_sprite_;
        state_ = st;
        state_elapsed_ = 0.0;
        state_remaining_ = duration;
        anim_timer_ = 0.0;
        hop_offset_y_ = 0;

        switch (st) {
            case PetState::IdleSit:
            case PetState::WaitForThrow:
                current_sprite_ = SpriteId::IdleSit;
                current_speed_px_ = 0.0;
                blink_cooldown_ = RandRange(2.0, 4.4);
                blink_hold_ = 0.0;
                break;
            case PetState::DrowsySit:
                current_sprite_ = SpriteId::IdleBlink;
                current_speed_px_ = 0.0;
                break;
            case PetState::GrandpaSit:
                current_sprite_ = SpriteId::GrandpaSit;
                current_speed_px_ = 0.0;
                break;
            case PetState::FlopSleep:
                current_sprite_ = SpriteId::FlopSleep;
                current_speed_px_ = 0.0;
                break;
            case PetState::TalkAbsurd:
            case PetState::BegMeow:
                current_sprite_ = SpriteId::TalkAbsurd;
                current_speed_px_ = 0.0;
                break;
            case PetState::SquishPet:
                current_sprite_ = SpriteId::SquishPet;
                current_speed_px_ = 0.0;
                break;
            case PetState::BegFlopActCute:
            case PetState::NibbleChaos:
                current_sprite_ = SpriteId::NibbleChaos;
                current_speed_px_ = 0.0;
                break;
            case PetState::Grabbed:
                current_sprite_ = SpriteId::GrabbedDangle;
                current_speed_px_ = 0.0;
                break;
            case PetState::ParkourCrouch:
                current_sprite_ = SpriteId::Run10;
                current_speed_px_ = 0.0;
                break;
            case PetState::WallApproachLeap:
                current_sprite_ = SpriteId::Run3;
                break;
            case PetState::WallKickCling:
                current_sprite_ = SpriteId::WallKick;
                break;
            case PetState::WallKickLaunch:
                current_sprite_ = SpriteId::Run3;
                break;
            case PetState::SkidDrift:
                current_sprite_ = SpriteId::SkidDrift;
                break;
            case PetState::SettleToTaskbar:
                current_sprite_ = SpriteId::Run5;
                break;
            case PetState::SoloStalk:
                current_sprite_ = SpriteId::StalkCrouch;
                current_speed_px_ = 0.0;
                break;
            case PetState::PounceBite:
                current_sprite_ = SpriteId::PounceBite1;
                current_speed_px_ = 0.0;
                break;
            case PetState::EatFromFeeder:
                current_sprite_ = SpriteId::EatBowl1;
                current_speed_px_ = 0.0;
                break;
            case PetState::Walk:
            case PetState::CarryTie:
                current_sprite_ = SpriteId::Walk1;
                stride_accum_px_ = 0.0;
                break;
            case PetState::Zoomies:
            case PetState::ChaseTie:
            case PetState::RushToFeeder:
                current_sprite_ = SpriteId::Run1;
                stride_accum_px_ = 0.0;
                break;
        }

        bool fast_snap = (st == PetState::WallKickCling || st == PetState::WallKickLaunch ||
                          st == PetState::SkidDrift || st == PetState::PounceBite ||
                          st == PetState::EatFromFeeder || st == PetState::RushToFeeder);
        if (smooth_crossfade && !fast_snap && old_sprite != current_sprite_) {
            prev_sprite_ = old_sprite;
            transition_alpha_ = 0.0f;
            transition_duration_ = (st == PetState::Zoomies || st == PetState::ChaseTie) ? 0.10 : 0.18;
        } else {
            prev_sprite_ = current_sprite_;
            transition_alpha_ = 1.0f;
        }
        dirty_visual_ = true;
    }

    void PickWaypoint(bool taskbar_locked, double min_dist_ratio, double max_dist_ratio, bool prefer_center = false) {
        int min_x = area_.left + 14;
        int max_x = std::max(min_x, area_.right - pet_size_ - 14);
        int min_y = area_.top + 68;
        int max_y = std::max(min_y, area_.bottom - pet_size_);

        double span_x = static_cast<double>(std::max(1, max_x - min_x));
        double min_dist = span_x * min_dist_ratio;
        double max_dist = span_x * max_dist_ratio;

        for (int tries = 0; tries < 10; ++tries) {
            double tx = 0.0;
            if (prefer_center) {
                int c0 = min_x + static_cast<int>(span_x * 0.25);
                int c1 = min_x + static_cast<int>(span_x * 0.75);
                tx = static_cast<double>(RandInt(std::min(c0, c1), std::max(c0, c1)));
            } else {
                tx = static_cast<double>(RandInt(min_x, max_x));
            }
            double ty = taskbar_locked
                ? TaskbarY()
                : static_cast<double>(RandInt(min_y, max_y));
            double dist = std::hypot(tx - x_, ty - y_);
            if ((dist >= min_dist && dist <= max_dist) || tries == 9) {
                target_x_ = tx;
                target_y_ = ty;
                break;
            }
        }
        facing_right_ = (target_x_ >= x_);
    }

    // === Coherent Cat Behavior Storylines ===

    void StartBeggingStory() {
        story_ = BehaviorStory::Begging;
        if (roam_mode_ == RoamMode::StayPut) {
            story_step_ = 2;
            EnterState(PetState::BegMeow, 5.0);
            TriggerSquash(1.06f, 0.94f, 0.20);
            if (!mute_bubbles_) {
                std::string line = quotes_.Pick(QuoteCategory::Beg, rng_, 0.35);
                ShowBubble(line, EstimateBubbleDuration(line));
            }
            return;
        }
        story_step_ = 0;
        bool taskbar_only = (roam_mode_ == RoamMode::TaskbarOnly);
        if (taskbar_only) y_ = TaskbarY();
        PickWaypoint(taskbar_only, 0.10, 0.28, true);
        max_speed_px_ = RandRange(115.0, 150.0) * SizeFactor();
        current_speed_px_ = max_speed_px_ * 0.25;
        double dist = std::hypot(target_x_ - x_, target_y_ - y_);
        EnterState(PetState::Walk, std::max(1.4, dist / max_speed_px_ + 0.9));
    }

    // Hollow-Knight Wall-Kick + Skid-Drift Parkour Story!
    void StartParkourStory(bool announce_quote) {
        story_ = BehaviorStory::Parkour;
        story_step_ = 0;
        bool taskbar_only = (roam_mode_ == RoamMode::TaskbarOnly);
        if (taskbar_only) y_ = TaskbarY();

        // Pick the FARTHER screen edge wall to charge full-speed into for a dramatic Hollow-Knight wall-kick!
        double dist_left = x_ - area_.left;
        double dist_right = (area_.right - pet_size_) - x_;
        wall_is_left_ = (dist_left >= dist_right);
        target_x_ = wall_is_left_ ? static_cast<double>(area_.left)
                                  : static_cast<double>(area_.right - pet_size_);
        target_y_ = taskbar_only ? TaskbarY() : y_;
        facing_right_ = !wall_is_left_;
        parkour_charging_wall_ = true;
        wall_kicks_left_ = endless_parkour_ ? 999 : RandInt(1, 2);
        skid_after_sprint_ = false;

        EnterState(PetState::ParkourCrouch, 0.36);
        if (announce_quote && !mute_bubbles_) {
            std::string line = quotes_.Pick(QuoteCategory::Run, rng_, 0.45);
            ShowBubble(line, EstimateBubbleDuration(line));
        }
    }

    void StartHairTieFetchStory() {
        story_ = BehaviorStory::HairTieFetch;
        story_step_ = 0;
        bool taskbar_only = (roam_mode_ == RoamMode::TaskbarOnly);
        if (taskbar_only) y_ = TaskbarY();
        tie_mode_ = HairTieMode::InMouth;
        dirty_tie_ = true;
        dirty_visual_ = true;

        // Carry the hair tie proudly toward the center area to present it to the user!
        PickWaypoint(taskbar_only, 0.12, 0.35, true);
        max_speed_px_ = RandRange(135.0, 175.0) * SizeFactor();
        current_speed_px_ = max_speed_px_ * 0.30;
        double dist = std::hypot(target_x_ - x_, target_y_ - y_);
        EnterState(PetState::CarryTie, std::max(1.2, dist / max_speed_px_ + 0.8));
    }

    void StartChaseThrownTie() {
        story_ = BehaviorStory::HairTieFetch;
        story_step_ = 2; // Chasing user-thrown tie!
        facing_right_ = ((tie_x_ + tie_size_ * 0.5) >= (x_ + pet_size_ * 0.5));
        EnterState(PetState::ParkourCrouch, 0.16); // Snappy instant hunting launch!
    }

    void StartHairTieSoloHunt(bool fresh_place) {
        story_ = BehaviorStory::HairTieSoloHunt;
        story_step_ = 0;
        solo_hunt_rounds_left_ = RandInt(1, 2);

        if (fresh_place || tie_mode_ == HairTieMode::Hidden || tie_mode_ == HairTieMode::InMouth) {
            PlaceTieInFrontOfPet();
        }
        tie_mode_ = HairTieMode::SoloTarget;
        dirty_tie_ = true;

        if (!mute_bubbles_) {
            std::string line = quotes_.Pick(QuoteCategory::TieSoloStart, rng_, 0.30);
            ShowBubble(line, EstimateBubbleDuration(line));
        }

        // Retreat to a distant hiding spot across the screen!
        BeginSoloRetreat();
    }

    void BeginSoloRetreat() {
        bool taskbar_only = (roam_mode_ == RoamMode::TaskbarOnly);
        if (taskbar_only) y_ = TaskbarY();
        double min_x = static_cast<double>(area_.left + 20);
        double max_x = static_cast<double>(std::max(area_.left + 20, area_.right - pet_size_ - 20));
        double span = std::max(100.0, max_x - min_x);
        // Move to the opposite side from the placed hair tie (at least 35% of screen away!)
        double tie_cx = tie_x_ + tie_size_ * 0.5;
        double mid_x = (min_x + max_x) * 0.5;
        if (tie_cx > mid_x) {
            target_x_ = min_x + RandRange(0.05, 0.35) * span;
        } else {
            target_x_ = min_x + RandRange(0.65, 0.95) * span;
        }
        target_y_ = taskbar_only ? TaskbarY() : y_;
        facing_right_ = (target_x_ >= x_);
        max_speed_px_ = RandRange(130.0, 175.0) * SizeFactor();
        current_speed_px_ = max_speed_px_ * 0.30;
        double dist = std::hypot(target_x_ - x_, target_y_ - y_);
        EnterState(PetState::Walk, std::max(1.4, dist / max_speed_px_ + 0.9));
    }

    void StartPatrolAndPonderStory() {
        story_ = BehaviorStory::PatrolAndPonder;
        if (roam_mode_ == RoamMode::StayPut) {
            story_step_ = 1;
            EnterState(PetState::IdleSit, RandRange(2.5, 4.5));
            return;
        }
        story_step_ = 0;
        bool taskbar_only = (roam_mode_ == RoamMode::TaskbarOnly);
        if (taskbar_only) y_ = TaskbarY();
        PickWaypoint(taskbar_only, 0.15, 0.42, false);
        max_speed_px_ = RandRange(105.0, 145.0) * SizeFactor();
        current_speed_px_ = max_speed_px_ * 0.25;
        double dist = std::hypot(target_x_ - x_, target_y_ - y_);
        EnterState(PetState::Walk, std::max(2.0, dist / max_speed_px_ + 1.0));
    }

    void StartNapStory() {
        story_ = BehaviorStory::NapTime;
        if (roam_mode_ == RoamMode::StayPut) {
            story_step_ = 1;
            EnterState(PetState::DrowsySit, 2.3);
            return;
        }
        story_step_ = 0;
        bool taskbar_only = (roam_mode_ == RoamMode::TaskbarOnly);
        if (taskbar_only) y_ = TaskbarY();
        PickWaypoint(taskbar_only, 0.08, 0.24, false);
        max_speed_px_ = RandRange(85.0, 115.0) * SizeFactor();
        current_speed_px_ = max_speed_px_ * 0.25;
        double dist = std::hypot(target_x_ - x_, target_y_ - y_);
        EnterState(PetState::Walk, std::max(1.5, dist / max_speed_px_ + 0.8));
    }

    void LaunchParkourSprint() {
        double sf = SizeFactor();
        max_speed_px_ = RandRange(520.0, 620.0) * sf;
        current_speed_px_ = max_speed_px_ * 0.80;
        EnterState(PetState::Zoomies, 9.0);
        TriggerSquash(0.90f, 1.12f, 0.18);
    }

    void BeginSkidDrift(double initial_vx) {
        vx_ = initial_vx;
        vy_ = 0.0;
        facing_right_ = (vx_ >= 0.0);
        EnterState(PetState::SkidDrift, 2.5, false);
        TriggerEffect(EffectKind::SkidDust, 0.55);
        TriggerSquash(1.10f, 0.88f, 0.24);
    }

    void StartFeederRush() {
        HideHairTie();
        story_ = BehaviorStory::FeederRush;
        story_step_ = 0;
        vx_ = 0.0;
        vy_ = 0.0;
        tilt_deg_ = 0.0f;
        target_x_ = ComputeFeederEatX();
        target_y_ = TaskbarY();
        facing_right_ = (std::abs(target_x_ - x_) > 4.0) ? (target_x_ >= x_) : feeder_facing_left_;
        if (!mute_bubbles_) {
            std::string line = quotes_.Pick(QuoteCategory::FeederDispense, rng_, 0.25);
            ShowBubble(line, EstimateBubbleDuration(line));
        }
        // If already standing right beside the bowl, dive straight in! Otherwise snappy spring -> turbo sprint!
        if (std::hypot(target_x_ - x_, target_y_ - y_) <= 28.0 * SizeFactor()) {
            BeginEatingFromFeeder();
        } else {
            EnterState(PetState::ParkourCrouch, 0.12, false);
        }
    }

    void BeginEatingFromFeeder() {
        x_ = ComputeFeederEatX();
        y_ = TaskbarY();
        ClampPosition();
        facing_right_ = feeder_facing_left_;
        hop_offset_y_ = 0;
        tilt_deg_ = 0.0f;
        story_step_ = 2;
        EnterState(PetState::EatFromFeeder, RandRange(5.6, 7.2), false);
        TriggerSquash(1.10f, 0.88f, 0.22);
        if (!mute_bubbles_) {
            std::string line = quotes_.Pick(QuoteCategory::FeederEat, rng_, 0.25);
            ShowBubble(line, EstimateBubbleDuration(line));
        }
    }

    void AdvanceStoryOrPickNext() {
        // FeederRush has absolute top priority even over EndlessParkour!
        if (story_ == BehaviorStory::FeederRush) {
            if (state_ == PetState::ParkourCrouch) {
                double sf = SizeFactor();
                max_speed_px_ = RandRange(580.0, 660.0) * sf;
                current_speed_px_ = max_speed_px_ * 0.85;
                EnterState(PetState::RushToFeeder, 8.0, false);
                TriggerSquash(0.88f, 1.14f, 0.16);
                return;
            } else if (state_ == PetState::RushToFeeder) {
                BeginEatingFromFeeder();
                return;
            } else if (state_ == PetState::EatFromFeeder) {
                feeder_food_level_ = 0.0;
                dirty_feeder_ = true;
                story_ = BehaviorStory::None;
                story_step_ = 0;
                // After gobbling the whole bowl, settle happily (or resume endless parkour if enabled!)
                if (endless_parkour_ && roam_mode_ != RoamMode::StayPut) {
                    StartParkourStory(false);
                } else if (RandRange(0.0, 1.0) < 0.55) {
                    EnterState(PetState::GrandpaSit, RandRange(5.5, 9.0));
                    TriggerSquash(1.06f, 0.94f, 0.22);
                } else {
                    EnterState(PetState::FlopSleep, RandRange(7.5, 12.0));
                    TriggerSquash(1.10f, 0.90f, 0.24);
                }
                return;
            }
        }

        // Endless Parkour override: keep charging walls, Hollow-Knight wall-kicking, and drifting!
        if (endless_parkour_ && roam_mode_ != RoamMode::StayPut) {
            if (state_ == PetState::ParkourCrouch) {
                LaunchParkourSprint();
            } else if (state_ == PetState::WallKickCling) {
                ExecuteWallKickLaunch();
            } else {
                StartParkourStory(RandRange(0.0, 1.0) < 0.35);
            }
            return;
        }

        switch (story_) {
            case BehaviorStory::Parkour:
                if (state_ == PetState::ParkourCrouch) {
                    LaunchParkourSprint();
                    return;
                } else if (state_ == PetState::WallKickCling) {
                    ExecuteWallKickLaunch();
                    return;
                } else if (state_ == PetState::SkidDrift) {
                    // Finished dramatic braking drift -> catch breath (GrandpaSit or FlopSleep)!
                    story_step_ = 9;
                    if (RandRange(0.0, 1.0) < 0.55) {
                        EnterState(PetState::FlopSleep, RandRange(7.0, 11.5));
                        TriggerSquash(1.10f, 0.90f, 0.24);
                        if (!mute_bubbles_ && bubble_timer_ <= 0.0) {
                            std::string line = quotes_.Pick(QuoteCategory::Sleep, rng_, 0.45);
                            ShowBubble(line, EstimateBubbleDuration(line));
                        }
                    } else {
                        EnterState(PetState::GrandpaSit, RandRange(5.5, 9.0));
                        if (!mute_bubbles_ && bubble_timer_ <= 0.0) {
                            std::string line = quotes_.Pick(QuoteCategory::Grandpa, rng_, 0.45);
                            ShowBubble(line, EstimateBubbleDuration(line));
                        }
                    }
                    return;
                } else {
                    story_ = BehaviorStory::None;
                    EnterState(PetState::IdleSit, 2.2);
                    return;
                }

            case BehaviorStory::HairTieFetch:
                if (state_ == PetState::CarryTie) {
                    // Arrived in front of user! Drop the black hair tie cleanly & wait for throw!
                    PlaceTieInFrontOfPet();
                    tie_mode_ = HairTieMode::OnFloorWaiting;
                    dirty_tie_ = true;
                    dirty_visual_ = true;
                    EnterState(PetState::WaitForThrow, 8.5);
                    TriggerSquash(1.06f, 0.94f, 0.18);
                    if (!mute_bubbles_) {
                        QuoteCategory cat = (story_step_ == 4) ? QuoteCategory::TieReturn : QuoteCategory::TieBring;
                        std::string line = quotes_.Pick(cat, rng_, 0.30);
                        ShowBubble(line, EstimateBubbleDuration(line));
                    }
                    return;
                } else if (state_ == PetState::WaitForThrow) {
                    // User was too busy to throw within 8.5s -> Nuonuo plays SOLO AMBUSH HUNT by herself!!
                    StartHairTieSoloHunt(false);
                    return;
                } else if (state_ == PetState::ParkourCrouch) {
                    // Launch straight into hunting sprint toward thrown hair tie!
                    max_speed_px_ = RandRange(440.0, 540.0) * SizeFactor();
                    current_speed_px_ = max_speed_px_ * 0.72;
                    EnterState(PetState::ChaseTie, 8.0);
                    TriggerSquash(0.90f, 1.12f, 0.18);
                    return;
                } else if (state_ == PetState::PounceBite) {
                    // Finished pinning & chewing the hair tie! Pick it up in mouth and trot back to user!
                    story_step_ = 4; // Returning!
                    tie_mode_ = HairTieMode::InMouth;
                    dirty_tie_ = true;
                    dirty_visual_ = true;
                    target_x_ = fetch_return_x_;
                    target_y_ = (roam_mode_ == RoamMode::TaskbarOnly) ? TaskbarY() : y_;
                    facing_right_ = (target_x_ >= x_);
                    max_speed_px_ = RandRange(155.0, 200.0) * SizeFactor();
                    current_speed_px_ = max_speed_px_ * 0.35;
                    double dist = std::hypot(target_x_ - x_, target_y_ - y_);
                    EnterState(PetState::CarryTie, std::max(1.0, dist / max_speed_px_ + 0.8));
                    return;
                } else {
                    story_ = BehaviorStory::None;
                    HideHairTie();
                    EnterState(PetState::IdleSit, 2.2);
                    return;
                }

            case BehaviorStory::HairTieSoloHunt:
                if (state_ == PetState::Walk) {
                    // Reached distant hiding spot! Turn toward the hair tie & crouch low stalking it!
                    facing_right_ = ((tie_x_ + tie_size_ * 0.5) >= (x_ + pet_size_ * 0.5));
                    EnterState(PetState::SoloStalk, RandRange(2.6, 3.5));
                    TriggerSquash(1.10f, 0.86f, 0.24);
                    if (!mute_bubbles_) {
                        std::string line = quotes_.Pick(QuoteCategory::TieStalk, rng_, 0.35);
                        ShowBubble(line, EstimateBubbleDuration(line));
                    }
                    return;
                } else if (state_ == PetState::SoloStalk) {
                    // AMBUSH! Explode straight out of low stalking crouch into a hunting charge!
                    facing_right_ = ((tie_x_ + tie_size_ * 0.5) >= (x_ + pet_size_ * 0.5));
                    max_speed_px_ = RandRange(450.0, 560.0) * SizeFactor();
                    current_speed_px_ = max_speed_px_ * 0.80;
                    EnterState(PetState::ChaseTie, 6.0);
                    TriggerSquash(0.88f, 1.14f, 0.20);
                    return;
                } else if (state_ == PetState::PounceBite) {
                    --solo_hunt_rounds_left_;
                    if (solo_hunt_rounds_left_ > 0) {
                        // Playfully bat the hair tie a little bit away and stalk it one more time!
                        double sf = SizeFactor();
                        double dir = facing_right_ ? 1.0 : -1.0;
                        PlaceTieInFrontOfPet();
                        tie_vx_ = dir * RandRange(240.0, 380.0) * sf;
                        tie_vy_ = -RandRange(220.0, 320.0) * sf;
                        tie_mode_ = HairTieMode::Flying;
                        dirty_tie_ = true;
                        BeginSoloRetreat();
                    } else {
                        // Satisfied after hunting her hair tie -> hide prop & settle happily!
                        HideHairTie();
                        story_ = BehaviorStory::None;
                        if (RandRange(0.0, 1.0) < 0.55) {
                            EnterState(PetState::FlopSleep, RandRange(7.0, 12.0));
                        } else {
                            EnterState(PetState::IdleSit, 3.0);
                        }
                    }
                    return;
                } else {
                    HideHairTie();
                    story_ = BehaviorStory::None;
                    EnterState(PetState::IdleSit, 2.2);
                    return;
                }

            case BehaviorStory::Begging:
                if (story_step_ == 0) {
                    story_step_ = 1;
                    EnterState(PetState::IdleSit, 0.65);
                    TriggerSquash(1.07f, 0.93f, 0.20);
                    return;
                } else if (story_step_ == 1) {
                    story_step_ = 2;
                    EnterState(PetState::BegMeow, 5.0);
                    TriggerSquash(0.95f, 1.06f, 0.22);
                    if (!mute_bubbles_) {
                        std::string line = quotes_.Pick(QuoteCategory::Beg, rng_, 0.35);
                        ShowBubble(line, EstimateBubbleDuration(line));
                    }
                    return;
                } else if (story_step_ == 2) {
                    story_step_ = 3;
                    EnterState(PetState::BegFlopActCute, 5.2);
                    TriggerSquash(1.14f, 0.85f, 0.28);
                    if (!mute_bubbles_) {
                        std::string line = quotes_.Pick(QuoteCategory::BegIgnored, rng_, 0.35);
                        ShowBubble(line, EstimateBubbleDuration(line));
                    }
                    return;
                } else if (story_step_ == 3) {
                    story_step_ = 4;
                    if (RandRange(0.0, 1.0) < 0.58) {
                        EnterState(PetState::GrandpaSit, RandRange(6.5, 9.5));
                        if (!mute_bubbles_) {
                            std::string line = quotes_.Pick(QuoteCategory::Grandpa, rng_, 0.45);
                            ShowBubble(line, EstimateBubbleDuration(line));
                        }
                    } else {
                        EnterState(PetState::FlopSleep, RandRange(8.5, 13.0));
                        if (!mute_bubbles_) {
                            std::string line = quotes_.Pick(QuoteCategory::Sleep, rng_, 0.45);
                            ShowBubble(line, EstimateBubbleDuration(line));
                        }
                    }
                    return;
                } else {
                    story_ = BehaviorStory::None;
                    EnterState(PetState::IdleSit, 2.0);
                    return;
                }

            case BehaviorStory::PatrolAndPonder:
                if (story_step_ == 0) {
                    story_step_ = 1;
                    EnterState(PetState::IdleSit, RandRange(2.4, 4.2));
                    TriggerSquash(1.06f, 0.94f, 0.20);
                    return;
                } else if (story_step_ == 1) {
                    story_step_ = 2;
                    EnterState(PetState::GrandpaSit, RandRange(6.0, 9.5));
                    if (!mute_bubbles_ && bubble_timer_ <= 0.0 && RandRange(0.0, 1.0) < 0.75) {
                        std::string line = quotes_.Pick(QuoteCategory::Grandpa, rng_, 0.50);
                        ShowBubble(line, EstimateBubbleDuration(line));
                    }
                    return;
                } else {
                    story_ = BehaviorStory::None;
                    EnterState(PetState::IdleSit, 1.8);
                    return;
                }

            case BehaviorStory::NapTime:
                if (story_step_ == 0) {
                    story_step_ = 1;
                    EnterState(PetState::DrowsySit, 2.4);
                    return;
                } else if (story_step_ == 1) {
                    story_step_ = 2;
                    EnterState(PetState::FlopSleep, RandRange(10.0, 16.0));
                    TriggerSquash(1.10f, 0.90f, 0.26);
                    if (!mute_bubbles_ && bubble_timer_ <= 0.0 && RandRange(0.0, 1.0) < 0.45) {
                        std::string line = quotes_.Pick(QuoteCategory::Sleep, rng_, 0.45);
                        ShowBubble(line, EstimateBubbleDuration(line));
                    }
                    return;
                } else {
                    story_ = BehaviorStory::None;
                    EnterState(PetState::IdleSit, 2.4);
                    return;
                }

            case BehaviorStory::None:
            default:
                PickNextStory();
                return;
        }
    }

    void PickNextStory() {
        double r = RandRange(0.0, 1.0);
        if (roam_mode_ == RoamMode::StayPut) {
            if (r < 0.38) StartBeggingStory();
            else if (r < 0.70) StartPatrolAndPonderStory();
            else StartNapStory();
            return;
        }
        // Rich variety featuring ALL signature Nuonuo stories!
        if (r < 0.28) {
            StartHairTieFetchStory();    // 28%: 叼橡皮筋来找你扔 -> 超时自动变身独自伏击捕猎!
        } else if (r < 0.56) {
            StartParkourStory(RandRange(0.0, 1.0) < 0.72); // 28%: 冲墙空洞骑士爬墙跳 + 急刹漂移!
        } else if (r < 0.76) {
            StartBeggingStory();         // 20%: 走两步举爪喵要吃的 -> 不给就翻肚皮撒娇!
        } else if (r < 0.90) {
            StartPatrolAndPonderStory(); // 14%: 巡街 -> 坐着慢眨眼 -> 大叔坐思考猫生
        } else {
            StartNapStory();             // 10%: 找风水宝地 -> 打瞌睡 -> 0% CPU 深睡
        }
    }

    // === Per-State Update Loops ===

    void UpdateHairTiePhysics(double dt) {
        if (tie_squash_timer_ > 0.0) {
            tie_squash_timer_ = std::max(0.0, tie_squash_timer_ - dt);
            double u = 1.0 - (tie_squash_timer_ / 0.18);
            double env = std::exp(-4.0 * u) * std::cos(u * kPi * 1.5);
            tie_squash_x_ = 1.0f + static_cast<float>(0.24 * env);
            tie_squash_y_ = 1.0f - static_cast<float>(0.22 * env);
            if (tie_squash_timer_ <= 0.0) {
                tie_squash_x_ = 1.0f;
                tie_squash_y_ = 1.0f;
            }
            dirty_tie_ = true;
        }

        if (tie_mode_ != HairTieMode::Flying || tie_dragging_) return;

        double sf = SizeFactor();
        double gravity = 1580.0 * sf;
        tie_vy_ += gravity * dt;
        tie_x_ += tie_vx_ * dt;
        tie_y_ += tie_vy_ * dt;
        tie_rot_deg_ = std::fmod(tie_rot_deg_ + static_cast<float>(tie_vx_ * dt * 0.9), 360.0f);

        // Bounce off left & right screen walls!
        double min_x = static_cast<double>(area_.left + 4);
        double max_x = static_cast<double>(std::max(area_.left + 4, area_.right - tie_size_ - 4));
        if (tie_x_ <= min_x) {
            tie_x_ = min_x;
            tie_vx_ = std::abs(tie_vx_) * 0.72;
            tie_squash_timer_ = 0.18;
        } else if (tie_x_ >= max_x) {
            tie_x_ = max_x;
            tie_vx_ = -std::abs(tie_vx_) * 0.72;
            tie_squash_timer_ = 0.18;
        }

        // Bounce off ceiling
        if (tie_y_ < area_.top + 4) {
            tie_y_ = area_.top + 4;
            tie_vy_ = std::abs(tie_vy_) * 0.55;
        }

        // Bounce & settle on floor/taskbar
        double floor_y = TieFloorY();
        if (tie_y_ >= floor_y) {
            tie_y_ = floor_y;
            if (std::abs(tie_vy_) > 110.0 * sf) {
                tie_vy_ = -std::abs(tie_vy_) * 0.46;
                tie_vx_ *= 0.76;
                tie_squash_timer_ = 0.18;
            } else {
                tie_vy_ = 0.0;
                tie_vx_ *= std::exp(-7.5 * dt);
                if (std::abs(tie_vx_) < 18.0 * sf) {
                    tie_vx_ = 0.0;
                    tie_mode_ = (story_ == BehaviorStory::HairTieSoloHunt)
                        ? HairTieMode::SoloTarget
                        : HairTieMode::OnFloorWaiting;
                }
            }
        }
        dirty_tie_ = true;
    }

    void UpdateIdleSit(double dt) {
        hop_offset_y_ = 0;
        if (blink_hold_ > 0.0) {
            blink_hold_ -= dt;
            current_sprite_ = (blink_hold_ > 0.0) ? SpriteId::IdleBlink : SpriteId::IdleSit;
        } else {
            blink_cooldown_ -= dt;
            if (blink_cooldown_ <= 0.0) {
                blink_hold_ = 0.24;
                blink_cooldown_ = RandRange(2.4, 5.2);
                current_sprite_ = SpriteId::IdleBlink;
            } else {
                current_sprite_ = SpriteId::IdleSit;
            }
        }
    }

    void UpdateWaitForThrow(double dt) {
        // Sit staring directly at the hair tie / user waiting for a throw
        facing_right_ = ((tie_x_ + tie_size_ * 0.5) >= (x_ + pet_size_ * 0.5));
        UpdateIdleSit(dt);
    }

    void UpdateSoloStalk() {
        current_sprite_ = SpriteId::StalkCrouch;
        facing_right_ = ((tie_x_ + tie_size_ * 0.5) >= (x_ + pet_size_ * 0.5));
        hop_offset_y_ = 0;
        // Iconic cat hunting butt-wiggle! Builds up intensity right before pouncing!
        double intensity = 0.4 + 0.6 * std::min(1.0, state_elapsed_ / 2.2);
        double wig = std::sin(anim_timer_ * 14.0) * intensity;
        scale_x_ = 1.0f + static_cast<float>(wig * 0.045);
        scale_y_ = 1.0f - static_cast<float>(wig * 0.035);
        tilt_deg_ = static_cast<float>(wig * 2.2);
    }

    void UpdatePounceBite() {
        hop_offset_y_ = 0;
        // Alternate PounceBite1 (crouched low biting) <-> PounceBite2 (head pulling elastic tie taut, body anchored low!)
        double cycle = std::fmod(anim_timer_, 0.48) / 0.48;
        current_sprite_ = (cycle < 0.48) ? SpriteId::PounceBite1 : SpriteId::PounceBite2;
        double chomp = std::sin(cycle * 2.0 * kPi);
        scale_y_ = 1.0f - static_cast<float>(chomp * 0.025);
        scale_x_ = 1.0f + static_cast<float>(chomp * 0.020);
        tilt_deg_ = static_cast<float>(chomp * 0.8 * (facing_right_ ? 1.0 : -1.0));
    }

    void UpdateParkourCrouch() {
        current_sprite_ = SpriteId::Run10;
        hop_offset_y_ = 0;
        double u = std::min(1.0, state_elapsed_ / std::max(0.12, state_elapsed_ + state_remaining_));
        scale_y_ = static_cast<float>(1.0 - 0.13 * std::sin(u * kPi * 0.5));
        scale_x_ = static_cast<float>(1.0 + 0.12 * std::sin(u * kPi * 0.5));
        tilt_deg_ = facing_right_ ? -3.0f : 3.0f;
    }

    void UpdateSettleToTaskbar(double dt) {
        double floor_y = TaskbarY();
        if (y_ >= floor_y - 1.0) {
            y_ = floor_y;
            hop_offset_y_ = 0;
            tilt_deg_ = 0.0f;
            vy_ = 0.0;
            EnterState(PetState::IdleSit, RandRange(2.0, 3.8));
            TriggerSquash(1.14f, 0.84f, 0.28);
            return;
        }
        vy_ = std::min(1050.0, vy_ + 1650.0 * dt);
        y_ = std::min(floor_y, y_ + vy_ * dt);
        current_sprite_ = (floor_y - y_ < 55.0) ? SpriteId::Run8 : SpriteId::Run5;
        tilt_deg_ = facing_right_ ? 6.0f : -6.0f;
        hop_offset_y_ = 0;
        dirty_pos_ = true;
    }

    void UpdateWalkOrCarry(double dt) {
        bool taskbar_only = (roam_mode_ == RoamMode::TaskbarOnly);
        if (taskbar_only) {
            target_y_ = TaskbarY();
            y_ = TaskbarY();
        }
        double dx = target_x_ - x_;
        double dy = target_y_ - y_;
        double dist = std::hypot(dx, dy);

        double sf = SizeFactor();
        double brake_dist = 56.0 * sf;
        double desired_speed = max_speed_px_;
        if (dist < brake_dist) {
            desired_speed = max_speed_px_ * std::max(0.24, dist / brake_dist);
        }
        double accel = 520.0 * sf;
        if (current_speed_px_ < desired_speed) {
            current_speed_px_ = std::min(desired_speed, current_speed_px_ + accel * dt);
        } else {
            current_speed_px_ = std::max(desired_speed, current_speed_px_ - accel * 1.15 * dt);
        }

        double step = current_speed_px_ * dt;
        if (dist <= step + 3.0) {
            x_ = target_x_;
            y_ = target_y_;
            ClampPosition();
            hop_offset_y_ = 0;
            tilt_deg_ = 0.0f;
            state_remaining_ = 0.0;
            return;
        }

        x_ += (dx / dist) * step;
        y_ += (dy / dist) * step;
        ClampPosition();
        if (std::abs(dx) > 1.0) facing_right_ = (dx > 0.0);

        stride_accum_px_ += step;
        double stride_len = 118.0 * sf;
        double cycle_phase = std::fmod(stride_accum_px_, stride_len) / stride_len;
        int frame = static_cast<int>(cycle_phase * 12.0) % 12;
        current_sprite_ = static_cast<SpriteId>(static_cast<int>(SpriteId::Walk1) + frame);
        double bob = std::abs(std::sin(cycle_phase * 2.0 * kPi));
        hop_offset_y_ = -static_cast<int>(std::round(bob * 1.5 * sf));
        tilt_deg_ = 0.0f;
    }

    // === Hollow-Knight Wall-Kick & Parkour Sprint Physics ===

    void UpdateParkourSprint(double dt) {
        double sf = SizeFactor();
        bool taskbar_only = (roam_mode_ == RoamMode::TaskbarOnly);
        if (taskbar_only) {
            target_y_ = TaskbarY();
            y_ = TaskbarY();
        }

        double dx = target_x_ - x_;
        double dy = target_y_ - y_;
        double dist = std::hypot(dx, dy);

        double accel = 1450.0 * sf;
        if (current_speed_px_ < max_speed_px_) {
            current_speed_px_ = std::min(max_speed_px_, current_speed_px_ + accel * dt);
        }

        // Case 1: Charging at the screen wall -> explosive steep leap UP onto the wall!
        if (parkour_charging_wall_) {
            double wall_x = wall_is_left_ ? static_cast<double>(area_.left)
                                          : static_cast<double>(area_.right - pet_size_);
            double dist_to_wall = std::abs(x_ - wall_x);
            if (dist_to_wall <= 165.0 * sf) {
                // Fast diagonal leap into wall so Nuonuo strikes high with crisp speed!
                vx_ = (wall_is_left_ ? -1.0 : 1.0) * std::max(current_speed_px_ * 1.12, 560.0 * sf);
                vy_ = -560.0 * sf;
                facing_right_ = !wall_is_left_;
                EnterState(PetState::WallApproachLeap, 1.2, false);
                TriggerSquash(0.86f, 1.16f, 0.14);
                return;
            }
        }

        // Case 2: Post-wall-kick sprint away from the wall -> trigger long low-crouch SKID DRIFT stop!
        if (skid_after_sprint_ && dist <= 320.0 * sf) {
            double signed_vx = (dx >= 0.0 ? 1.0 : -1.0) * std::max(current_speed_px_ * 1.08, 520.0 * sf);
            BeginSkidDrift(signed_vx);
            return;
        }

        double step = current_speed_px_ * dt;
        if (dist <= step + 4.0) {
            x_ = target_x_;
            y_ = target_y_;
            ClampPosition();
            if (parkour_charging_wall_) {
                EnterWallKickCling();
            } else {
                BeginSkidDrift((facing_right_ ? 1.0 : -1.0) * 480.0 * sf);
            }
            return;
        }

        x_ += (dx / dist) * step;
        y_ += (dy / dist) * step;
        ClampPosition();
        if (std::abs(dx) > 1.0) facing_right_ = (dx > 0.0);

        AdvanceRunCycle(step);
    }

    void UpdateWallApproachLeap(double dt) {
        double sf = SizeFactor();
        double gravity = 1850.0 * sf;
        vy_ += gravity * dt;
        x_ += vx_ * dt;
        y_ += vy_ * dt;

        // Smooth airborne pitch tilt following jump arc
        double pitch = std::atan2(vy_, std::max(140.0, std::abs(vx_))) * (180.0 / kPi) * 0.42;
        tilt_deg_ = static_cast<float>(facing_right_ ? pitch : -pitch);
        current_sprite_ = (vy_ < 0.0) ? SpriteId::Run3 : SpriteId::Run5;

        double left_wall = static_cast<double>(area_.left);
        double right_wall = static_cast<double>(area_.right - pet_size_);
        if ((wall_is_left_ && x_ <= left_wall + 2.0) || (!wall_is_left_ && x_ >= right_wall - 2.0)) {
            x_ = wall_is_left_ ? left_wall : right_wall;
            y_ = std::max(static_cast<double>(area_.top + 20), std::min(TaskbarY() - 45.0 * sf, y_));
            EnterWallKickCling();
            return;
        }

        // Safety fallback if landed before wall
        if (y_ >= TaskbarY()) {
            y_ = TaskbarY();
            EnterWallKickCling();
        }
    }

    void EnterWallKickCling() {
        // Flip facing AWAY from the wall! Razor-sharp 55ms spring compression (ZERO sticky pause!)
        facing_right_ = wall_is_left_;
        vx_ = 0.0;
        vy_ = 0.0;
        tilt_deg_ = 0.0f;
        EnterState(PetState::WallKickCling, 0.055, false);
        TriggerEffect(EffectKind::WallKickBurst, 0.28);
        TriggerSquash(0.78f, 1.18f, 0.08);
        if (!mute_bubbles_ && bubble_timer_ <= 0.0 && RandRange(0.0, 1.0) < 0.70) {
            std::string line = quotes_.Pick(QuoteCategory::WallKick, rng_, 0.35);
            ShowBubble(line, EstimateBubbleDuration(line));
        }
    }

    void UpdateWallKickCling() {
        current_sprite_ = SpriteId::WallKick;
        hop_offset_y_ = 0;
        tilt_deg_ = 0.0f;
    }

    void ExecuteWallKickLaunch() {
        // EXPLOSIVE Hollow-Knight diagonal rebound kick OFF the wall with high speed & aerodynamic stretch!
        double sf = SizeFactor();
        double away_dir = wall_is_left_ ? 1.0 : -1.0;
        facing_right_ = (away_dir > 0.0);
        vx_ = away_dir * RandRange(780.0, 920.0) * sf;
        vy_ = -RandRange(520.0, 620.0) * sf;
        EnterState(PetState::WallKickLaunch, 2.2, false);
        TriggerEffect(EffectKind::WallKickBurst, 0.24);
        TriggerSquash(1.24f, 0.78f, 0.22);
    }

    void UpdateWallKickLaunch(double dt) {
        double sf = SizeFactor();
        double gravity = 1980.0 * sf;
        vy_ += gravity * dt;
        x_ += vx_ * dt;
        y_ += vy_ * dt;
        ClampPosition();

        // Snappy aerodynamic mid-air arc & stretched flying cat poses!
        double pitch = std::atan2(vy_, std::max(180.0, std::abs(vx_))) * (180.0 / kPi) * 0.42;
        tilt_deg_ = static_cast<float>(facing_right_ ? pitch : -pitch);
        if (vy_ < -140.0 * sf) current_sprite_ = SpriteId::Run2;
        else if (vy_ < 140.0 * sf) current_sprite_ = SpriteId::Run4;
        else current_sprite_ = SpriteId::Run6;

        double floor_y = (roam_mode_ == RoamMode::TaskbarOnly)
            ? TaskbarY()
            : std::min(TaskbarY(), std::max(static_cast<double>(area_.top + 140), target_y_));
        if (y_ >= floor_y) {
            y_ = floor_y;
            vy_ = 0.0;
            tilt_deg_ = 0.0f;
            TriggerSquash(1.16f, 0.82f, 0.20); // Cushioned high-speed landing squash!

            // Carry momentum straight into blazing sprint AWAY from the wall!
            double away_dir = wall_is_left_ ? 1.0 : -1.0;
            if (!endless_parkour_ && wall_kicks_left_ > 0) --wall_kicks_left_;

            if (endless_parkour_ || wall_kicks_left_ > 0) {
                wall_is_left_ = !wall_is_left_;
                parkour_charging_wall_ = true;
                skid_after_sprint_ = false;
                target_x_ = wall_is_left_ ? static_cast<double>(area_.left)
                                          : static_cast<double>(area_.right - pet_size_);
                target_y_ = (roam_mode_ == RoamMode::TaskbarOnly)
                    ? TaskbarY()
                    : RandRange(area_.top + 120.0, TaskbarY());
            } else {
                parkour_charging_wall_ = false;
                skid_after_sprint_ = true;
                double span = static_cast<double>(std::max(240, (area_.right - pet_size_) - area_.left));
                double run_dist = RandRange(0.48, 0.76) * span;
                double edge_pad = std::min(span * 0.25, 110.0 * sf);
                target_x_ = std::max(static_cast<double>(area_.left) + edge_pad,
                                     std::min(static_cast<double>(area_.right - pet_size_) - edge_pad,
                                              x_ + away_dir * run_dist));
                target_y_ = (roam_mode_ == RoamMode::TaskbarOnly) ? TaskbarY() : y_;
            }
            facing_right_ = (target_x_ >= x_);
            max_speed_px_ = RandRange(540.0, 640.0) * sf;
            current_speed_px_ = std::max(std::abs(vx_) * 0.80, 520.0 * sf);
            EnterState(PetState::Zoomies, 6.0, false);
        }
    }

    void UpdateSkidDrift(double dt) {
        double sf = SizeFactor();
        current_sprite_ = SpriteId::SkidDrift;
        hop_offset_y_ = 0;

        // Long, sleek low-belly inertial slide across the taskbar with realistic low floor friction!
        x_ += vx_ * dt;
        ClampPosition();
        vx_ *= std::exp(-1.95 * dt);

        // Stay crouched low & flat along the floor (subtle sleek forward hunker instead of rearing back!)
        double speed_frac = std::min(1.0, std::abs(vx_) / (520.0 * sf));
        tilt_deg_ = static_cast<float>((facing_right_ ? 1.8 : -1.8) * speed_frac);

        // Emit periodic manga skid dust puffs behind crouched paws throughout the long slide
        if (speed_frac > 0.16 && effect_timer_ <= 0.0) {
            TriggerEffect(EffectKind::SkidDust, 0.26);
        }

        // Smoothly come to rest after the long drift!
        if (std::abs(vx_) < 16.0 * sf ||
            x_ <= area_.left + 2.0 ||
            x_ >= area_.right - pet_size_ - 2.0) {
            vx_ = 0.0;
            tilt_deg_ = 0.0f;
            TriggerSquash(1.06f, 0.94f, 0.18);
            state_remaining_ = 0.0;
        }
    }

    void UpdateChaseTie(double dt) {
        double sf = SizeFactor();
        bool taskbar_only = (roam_mode_ == RoamMode::TaskbarOnly);
        if (taskbar_only) y_ = TaskbarY();

        // Aim paws cleanly at the black hair tie!
        double tie_cx = tie_x_ + tie_size_ * 0.5;
        double desired_x = (tie_cx >= x_ + pet_size_ * 0.5)
            ? (tie_cx - pet_size_ * 0.72)
            : (tie_cx - pet_size_ * 0.28);
        desired_x = std::max(static_cast<double>(area_.left),
                             std::min(static_cast<double>(area_.right - pet_size_), desired_x));
        double desired_y = taskbar_only
            ? TaskbarY()
            : std::max(static_cast<double>(area_.top + 60),
                       std::min(TaskbarY(), tie_y_ + tie_size_ - pet_size_ + 4));

        double dx = desired_x - x_;
        double dy = desired_y - y_;
        double dist = std::hypot(dx, dy);

        double accel = 1550.0 * sf;
        current_speed_px_ = std::min(max_speed_px_, current_speed_px_ + accel * dt);

        // Catch the hair tie once close AND hair tie is low enough to pin!
        bool tie_low_enough = (tie_y_ >= TieFloorY() - 90.0 * sf) || !taskbar_only;
        if (dist <= 34.0 * sf && tie_low_enough && !tie_dragging_) {
            x_ = desired_x;
            y_ = desired_y;
            ClampPosition();
            facing_right_ = (tie_cx >= x_ + pet_size_ * 0.5);
            tie_vx_ = 0.0;
            tie_vy_ = 0.0;
            tie_mode_ = HairTieMode::PinnedUnderPaws;
            dirty_tie_ = true;
            EnterState(PetState::PounceBite, RandRange(2.1, 2.7), false);
            TriggerSquash(1.14f, 0.84f, 0.24);
            if (!mute_bubbles_) {
                std::string line = quotes_.Pick(QuoteCategory::TieBite, rng_, 0.35);
                ShowBubble(line, EstimateBubbleDuration(line));
            }
            return;
        }

        double step = std::min(dist, current_speed_px_ * dt);
        if (dist > 1.0) {
            x_ += (dx / dist) * step;
            y_ += (dy / dist) * step;
            ClampPosition();
            if (std::abs(dx) > 2.0) facing_right_ = (dx > 0.0);
        }
        AdvanceRunCycle(std::max(step, 4.0 * sf));
    }

    void UpdateFeeder(double dt) {
        if (!feeder_enabled_) return;

        if (feeder_dispense_timer_ > 0.0) {
            feeder_dispense_timer_ = std::max(0.0, feeder_dispense_timer_ - dt);
            feeder_dispense_anim_ += dt;
        } else if (feeder_food_level_ <= 0.01 &&
                   story_ != BehaviorStory::FeederRush &&
                   state_ != PetState::Grabbed &&
                   !feeder_dragging_) {
            // Periodic automatic dispensing just like a real scheduled Homerunpet Real feeder!
            next_auto_dispense_in_ -= dt;
            if (next_auto_dispense_in_ <= 0.0) {
                TriggerFeederDispense();
            }
        }

        FeederSpriteId cur = CurrentFeederSprite();
        if (cur != last_feeder_sprite_) {
            last_feeder_sprite_ = cur;
            dirty_feeder_ = true;
        }
    }

    void UpdateRushToFeeder(double dt) {
        double sf = SizeFactor();
        double desired_x = ComputeFeederEatX();
        double desired_y = TaskbarY();
        if (roam_mode_ == RoamMode::TaskbarOnly) {
            y_ = desired_y;
        }

        double dx = desired_x - x_;
        double dy = desired_y - y_;
        double dist = std::hypot(dx, dy);

        double accel = 1850.0 * sf;
        current_speed_px_ = std::min(max_speed_px_, current_speed_px_ + accel * dt);
        double step = std::min(dist, current_speed_px_ * dt);

        if (dist <= step + 8.0 * sf) {
            BeginEatingFromFeeder();
            return;
        }

        x_ += (dx / dist) * step;
        y_ += (dy / dist) * step;
        ClampPosition();
        if (std::abs(dx) > 1.5) facing_right_ = (dx > 0.0);
        AdvanceRunCycle(std::max(step, 5.0 * sf));
    }

    void UpdateEatFromFeeder(double dt) {
        (void)dt;
        hop_offset_y_ = 0;
        facing_right_ = feeder_facing_left_;
        // Silky-smooth 6-frame head-buried gobbling cycle (12 FPS continuous munch wave!)
        double cycle = std::fmod(anim_timer_, 0.50) / 0.50;
        int frame = static_cast<int>(cycle * 6.0) % 6;
        current_sprite_ = static_cast<SpriteId>(static_cast<int>(SpriteId::EatBowl1) + frame);
        double munch = std::sin(cycle * 2.0 * kPi);
        scale_x_ = 1.0f + static_cast<float>(munch * 0.012);
        scale_y_ = 1.0f - static_cast<float>(munch * 0.014);
        tilt_deg_ = 0.0f;

        // Steadily deplete kibble mound in the Homerunpet Real ceramic bowl as Nuonuo eats!
        double total_dur = std::max(1.0, state_elapsed_ + state_remaining_);
        double remain_frac = std::max(0.0, std::min(1.0, state_remaining_ / total_dur));
        feeder_food_level_ = remain_frac;
    }

    void AdvanceRunCycle(double step) {
        double sf = SizeFactor();
        stride_accum_px_ += step;
        double stride_len = 190.0 * sf;
        double cycle_phase = std::fmod(stride_accum_px_, stride_len) / stride_len;
        int frame = static_cast<int>(cycle_phase * 12.0) % 12;
        current_sprite_ = static_cast<SpriteId>(static_cast<int>(SpriteId::Run1) + frame);

        double arc = std::sin(cycle_phase * kPi);
        hop_offset_y_ = -static_cast<int>(std::round(arc * 16.0 * sf));
        double pitch = -std::cos(cycle_phase * kPi) * 4.0;
        tilt_deg_ = static_cast<float>(facing_right_ ? pitch : -pitch);
    }
};

} // namespace nuonuo
