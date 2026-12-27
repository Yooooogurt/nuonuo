// Native macOS frontend for NuonuoPet (Cocoa / CoreGraphics / CoreText).
// Reuses the exact portable C++17 simulation engine (src/pet_state.h & src/quotes.h)
// for 1:1 feature parity with Windows: ultra-low ~0% idle CPU, 60 FPS active motion,
// Retina HiDPI rendering, full-color Apple Color Emoji bubbles, interactive hair-tie
// fetch & solo ambush hunting, Hollow-Knight wall-kick & low-belly skid-drift, and
// native macOS Menu Bar status item.

#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>

#include <fcntl.h>
#include <mach/mach_time.h>
#include <sys/file.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <random>
#include <string>

#include "pet_state.h"
#include "quotes.h"

namespace {

constexpr double kPi = 3.14159265358979323846;

uint32_t MakeHighEntropySeed() {
    uint64_t mix = static_cast<uint64_t>(mach_absolute_time()) ^
                   (static_cast<uint64_t>(std::time(nullptr)) << 19) ^
                   (static_cast<uint64_t>(getpid()) * 0x9E3779B97F4A7C15ULL);
    try {
        std::random_device rd;
        mix ^= (static_cast<uint64_t>(rd()) << 32) ^ static_cast<uint64_t>(rd());
    } catch (...) {
    }
    mix ^= (mix >> 33);
    mix *= 0xFF51AFD7ED558CCDULL;
    mix ^= (mix >> 33);
    return static_cast<uint32_t>(mix ^ (mix >> 32));
}

float SpriteHeadTopRatio(nuonuo::SpriteId id) {
    if (id == nuonuo::SpriteId::FlopSleep) return 0.42f;
    if (id >= nuonuo::SpriteId::EatBowl1 && id <= nuonuo::SpriteId::EatBowl6) return 0.44f;
    if (id == nuonuo::SpriteId::StalkCrouch) return 0.36f;
    if (id == nuonuo::SpriteId::SkidDrift) return 0.36f;
    if (id == nuonuo::SpriteId::PounceBite1 || id == nuonuo::SpriteId::PounceBite2) return 0.36f;
    if (id == nuonuo::SpriteId::NibbleChaos) return 0.34f;
    if (id >= nuonuo::SpriteId::Run1 && id <= nuonuo::SpriteId::Run12) return 0.24f;
    if (id >= nuonuo::SpriteId::Walk1 && id <= nuonuo::SpriteId::Walk12) return 0.20f;
    return 0.10f;
}

CGFloat PrimaryScreenHeight() {
    NSArray<NSScreen*>* screens = [NSScreen screens];
    if (screens.count == 0) return 1080.0;
    return screens[0].frame.size.height;
}

nuonuo::WorkArea WorkAreaFromScreen(NSScreen* screen) {
    if (!screen) {
        NSArray<NSScreen*>* screens = [NSScreen screens];
        screen = (screens.count > 0) ? screens[0] : [NSScreen mainScreen];
    }
    if (!screen) return nuonuo::WorkArea{0, 0, 1440, 900};

    CGFloat ph = PrimaryScreenHeight();
    NSRect vf = screen.visibleFrame;
    nuonuo::WorkArea area;
    area.left   = static_cast<int>(std::round(vf.origin.x));
    area.top    = static_cast<int>(std::round(ph - (vf.origin.y + vf.size.height)));
    area.right  = static_cast<int>(std::round(vf.origin.x + vf.size.width));
    area.bottom = static_cast<int>(std::round(ph - vf.origin.y));
    return area;
}

nuonuo::WorkArea QueryPrimaryWorkArea() {
    NSArray<NSScreen*>* screens = [NSScreen screens];
    return WorkAreaFromScreen(screens.count > 0 ? screens[0] : [NSScreen mainScreen]);
}

nuonuo::WorkArea QueryWorkAreaForTopLeftPoint(double x, double y) {
    CGFloat ph = PrimaryScreenHeight();
    NSPoint cocoaPt = NSMakePoint(static_cast<CGFloat>(x), ph - static_cast<CGFloat>(y));
    NSArray<NSScreen*>* screens = [NSScreen screens];
    for (NSScreen* s in screens) {
        if (NSPointInRect(cocoaPt, s.frame)) {
            return WorkAreaFromScreen(s);
        }
    }
    // Nearest screen fallback
    NSScreen* best = (screens.count > 0) ? screens[0] : [NSScreen mainScreen];
    double bestDist = 1e18;
    for (NSScreen* s in screens) {
        double cx = s.frame.origin.x + s.frame.size.width * 0.5;
        double cy = s.frame.origin.y + s.frame.size.height * 0.5;
        double d = std::hypot(cocoaPt.x - cx, cocoaPt.y - cy);
        if (d < bestDist) {
            bestDist = d;
            best = s;
        }
    }
    return WorkAreaFromScreen(best);
}

NSPoint CocoaOriginFromTopLeft(int x, int y, int h) {
    return NSMakePoint(static_cast<CGFloat>(x),
                       PrimaryScreenHeight() - static_cast<CGFloat>(y + h));
}

NSPoint TopLeftFromCocoaPoint(NSPoint cocoaPt) {
    return NSMakePoint(cocoaPt.x, PrimaryScreenHeight() - cocoaPt.y);
}

// Draws the crisp comic black braided hair tie loop in flipped (top-left origin) CGContext.
void DrawComicHairTieCG(CGContextRef ctx, CGFloat cx, CGFloat cy, CGFloat rx, CGFloat ry, CGFloat strokeW) {
    CGContextSaveGState(ctx);
    CGContextSetShouldAntialias(ctx, true);

    // Shadow
    CGContextSetRGBStrokeColor(ctx, 24.0 / 255.0, 20.0 / 255.0, 28.0 / 255.0, 70.0 / 255.0);
    CGContextSetLineWidth(ctx, strokeW + 1.0);
    CGContextStrokeEllipseInRect(ctx, CGRectMake(cx - rx, cy - ry + 2.0, rx * 2.0, ry * 2.0));

    // Main black braided band
    CGContextSetRGBStrokeColor(ctx, 34.0 / 255.0, 30.0 / 255.0, 38.0 / 255.0, 1.0);
    CGContextSetLineWidth(ctx, strokeW);
    CGContextStrokeEllipseInRect(ctx, CGRectMake(cx - rx, cy - ry, rx * 2.0, ry * 2.0));

    // Soft elastic highlight
    CGContextSetRGBStrokeColor(ctx, 108.0 / 255.0, 102.0 / 255.0, 124.0 / 255.0, 165.0 / 255.0);
    CGContextSetLineWidth(ctx, std::max<CGFloat>(1.2, strokeW * 0.28));
    CGContextStrokeEllipseInRect(ctx, CGRectMake(cx - rx + 0.6, cy - ry + 0.4, rx * 2.0 - 1.2, ry * 2.0 - 1.2));

    CGContextRestoreGState(ctx);
}

// LaunchAgent auto-start helpers (standard macOS ~/Library/LaunchAgents)
NSString* LaunchAgentPlistPath() {
    NSString* dir = [NSHomeDirectory() stringByAppendingPathComponent:@"Library/LaunchAgents"];
    return [dir stringByAppendingPathComponent:@"com.nuonuo.pet.plist"];
}

bool IsAutoStartEnabledMac() {
    return [[NSFileManager defaultManager] fileExistsAtPath:LaunchAgentPlistPath()];
}

void SetAutoStartEnabledMac(bool enable) {
    NSString* plistPath = LaunchAgentPlistPath();
    NSFileManager* fm = [NSFileManager defaultManager];
    if (!enable) {
        [fm removeItemAtPath:plistPath error:nil];
        return;
    }
    NSString* dir = [plistPath stringByDeletingLastPathComponent];
    [fm createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil];

    NSString* exePath = [[NSBundle mainBundle] executablePath];
    if (exePath.length == 0) return;

    NSDictionary* plist = @{
        @"Label": @"com.nuonuo.pet",
        @"ProgramArguments": @[exePath],
        @"RunAtLoad": @YES,
        @"KeepAlive": @NO,
    };
    [plist writeToFile:plistPath atomically:YES];
}

// Locate assets directory (works both inside NuonuoPet.app bundle AND loose repo build!)
NSString* ResolveAssetsDir() {
    NSFileManager* fm = [NSFileManager defaultManager];
    NSString* resPath = [[NSBundle mainBundle] resourcePath];
    if (resPath.length > 0) {
        NSString* bundled = [resPath stringByAppendingPathComponent:@"assets"];
        if ([fm fileExistsAtPath:[bundled stringByAppendingPathComponent:@"idle_sit.png"]]) {
            return bundled;
        }
    }
    NSString* exeDir = [[[NSBundle mainBundle] executablePath] stringByDeletingLastPathComponent];
    NSString* besideExe = [exeDir stringByAppendingPathComponent:@"assets"];
    if ([fm fileExistsAtPath:[besideExe stringByAppendingPathComponent:@"idle_sit.png"]]) {
        return besideExe;
    }
    NSString* cwdAssets = [[fm currentDirectoryPath] stringByAppendingPathComponent:@"assets"];
    if ([fm fileExistsAtPath:[cwdAssets stringByAppendingPathComponent:@"idle_sit.png"]]) {
        return cwdAssets;
    }
    return besideExe;
}

// Locate quotes.txt prioritizing user-edited copy or side-by-side repo copy before bundle default.
NSString* ResolveQuotesReadPath() {
    NSFileManager* fm = [NSFileManager defaultManager];

    // 1. User Application Support override (if user edited quotes from an installed .app)
    NSString* appSupDir = [NSHomeDirectory() stringByAppendingPathComponent:@"Library/Application Support/NuonuoPet"];
    NSString* userQuotes = [appSupDir stringByAppendingPathComponent:@"quotes.txt"];
    if ([fm fileExistsAtPath:userQuotes]) {
        return userQuotes;
    }

    // 2. Directly beside .app bundle (e.g., extracted NuonuoPet-macOS folder or cloned repo)
    NSString* bundleParent = [[[NSBundle mainBundle] bundlePath] stringByDeletingLastPathComponent];
    NSString* besideBundle = [bundleParent stringByAppendingPathComponent:@"quotes.txt"];
    if ([fm fileExistsAtPath:besideBundle]) {
        return besideBundle;
    }

    // 3. Beside raw executable (loose CLI binary in repo root)
    NSString* exeDir = [[[NSBundle mainBundle] executablePath] stringByDeletingLastPathComponent];
    NSString* besideExe = [exeDir stringByAppendingPathComponent:@"quotes.txt"];
    if ([fm fileExistsAtPath:besideExe]) {
        return besideExe;
    }

    // 4. Inside .app/Contents/Resources/quotes.txt
    NSString* resPath = [[NSBundle mainBundle] resourcePath];
    if (resPath.length > 0) {
        NSString* bundled = [resPath stringByAppendingPathComponent:@"quotes.txt"];
        if ([fm fileExistsAtPath:bundled]) {
            return bundled;
        }
    }

    return [[fm currentDirectoryPath] stringByAppendingPathComponent:@"quotes.txt"];
}

// Returns a guaranteed-writable quotes.txt path for the "Edit quotes.txt" menu item.
NSString* ResolveQuotesEditablePath() {
    NSFileManager* fm = [NSFileManager defaultManager];
    NSString* current = ResolveQuotesReadPath();
    NSString* resPath = [[NSBundle mainBundle] resourcePath];
    bool insideBundle = (resPath.length > 0 && [current hasPrefix:resPath]);
    if (!insideBundle && [fm isWritableFileAtPath:current]) {
        return current;
    }

    NSString* appSupDir = [NSHomeDirectory() stringByAppendingPathComponent:@"Library/Application Support/NuonuoPet"];
    [fm createDirectoryAtPath:appSupDir withIntermediateDirectories:YES attributes:nil error:nil];
    NSString* userQuotes = [appSupDir stringByAppendingPathComponent:@"quotes.txt"];
    if (![fm fileExistsAtPath:userQuotes] && [fm fileExistsAtPath:current]) {
        [fm copyItemAtPath:current toPath:userQuotes error:nil];
    }
    return userQuotes;
}

} // namespace

// ============================================================================
// Non-activating borderless floating window (never steals focus from work!)
// ============================================================================
@interface NuonuoOverlayWindow : NSWindow
@end

@implementation NuonuoOverlayWindow
- (BOOL)canBecomeKeyWindow { return NO; }
- (BOOL)canBecomeMainWindow { return NO; }
@end

// Forward declaration of main controller
@class NuonuoAppController;

// ============================================================================
// Pet Sprite View (Retina HiDPI, smooth crossfade, mouth tie, manga VFX)
// ============================================================================
@interface NuonuoPetView : NSView {
@public
    NSImage* sprites_[static_cast<size_t>(nuonuo::SpriteId::Count)];
    nuonuo::PetRenderSnapshot snapshot_;
    int petSize_;
    __weak NuonuoAppController* controller_;

    BOOL mouseDown_;
    BOOL dragging_;
    NSPoint dragStartGlobal_;
    NSPoint dragOffset_;
}
- (void)loadSpritesFromDir:(NSString*)assetsDir;
- (void)updateSnapshot:(const nuonuo::PetRenderSnapshot&)snap petSize:(int)sz;
@end

// ============================================================================
// Interactive Black Hair-Tie View (drag-fling with velocity OR 1-click toss!)
// ============================================================================
@interface NuonuoHairTieView : NSView {
@public
    nuonuo::HairTieSnapshot snapshot_;
    __weak NuonuoAppController* controller_;

    BOOL mouseDown_;
    BOOL dragging_;
    NSPoint startGlobal_;
    NSPoint grabOffset_;
    NSPoint lastGlobal_;
    CFTimeInterval lastTime_;
    double smoothVx_;
    double smoothVy_;
}
- (void)updateSnapshot:(const nuonuo::HairTieSnapshot&)snap;
@end

// ============================================================================
// Interactive Homerunpet Real Feeder View (click to dispense, drag along Dock!)
// ============================================================================
@interface NuonuoFeederView : NSView {
@public
    NSImage* feederSprites_[static_cast<size_t>(nuonuo::FeederSpriteId::Count)];
    nuonuo::FeederSnapshot snapshot_;
    __weak NuonuoAppController* controller_;

    BOOL mouseDown_;
    BOOL dragging_;
    NSPoint startGlobal_;
    NSPoint grabOffset_;
}
- (void)loadSpritesFromDir:(NSString*)assetsDir;
- (void)updateSnapshot:(const nuonuo::FeederSnapshot&)snap;
@end

// ============================================================================
// Comic Speech Bubble View (Native CoreText + Full-Color Apple Color Emoji!)
// ============================================================================
@interface NuonuoBubbleView : NSView {
@public
    NSAttributedString* attributedText_;
    BOOL flipBelow_;
    CGFloat tailX_;
    CGFloat boxW_;
    CGFloat boxH_;
    CGFloat padX_;
    CGFloat padY_;
    CGFloat tailH_;
    CGFloat shadowPad_;
}
@end

// ============================================================================
// Main Application Controller
// ============================================================================
@interface NuonuoAppController : NSObject <NSApplicationDelegate, NSMenuDelegate> {
@public
    nuonuo::PetEngine engine_;
    NuonuoOverlayWindow* petWindow_;
    NuonuoPetView* petView_;

    NuonuoOverlayWindow* tieWindow_;
    NuonuoHairTieView* tieView_;
    BOOL tieVisible_;

    NuonuoOverlayWindow* feederWindow_;
    NuonuoFeederView* feederView_;
    BOOL feederVisible_;

    NuonuoOverlayWindow* bubbleWindow_;
    NuonuoBubbleView* bubbleView_;
    BOOL bubbleVisible_;
    std::string lastBubbleText_;
    BOOL lastBubbleFlipBelow_;
    int lastBubbleTailX_;

    NSStatusItem* statusItem_;
    NSMenu* statusMenu_;
    NSTimer* timer_;
    int activeTimerMs_;
    CFTimeInterval lastTickTime_;

    BOOL topmost_;
    BOOL savedEndlessParkour_;
    int savedFeederX_;
    int logicalSize_;
}
- (void)syncVisualsForceAll:(BOOL)forceAll;
- (void)updateTimerInterval;
- (void)showContextMenuAtEvent:(NSEvent*)event;
- (void)saveConfig;
- (void)populateMenu:(NSMenu*)menu;
@end

// ----------------------------------------------------------------------------
// NuonuoPetView Implementation
// ----------------------------------------------------------------------------
@implementation NuonuoPetView

- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent*)event { (void)event; return YES; }

- (void)loadSpritesFromDir:(NSString*)assetsDir {
    static const char* kFiles[static_cast<size_t>(nuonuo::SpriteId::Count)] = {
        "idle_sit.png",
        "idle_blink.png",
        "grandpa_sit.png",
        "flop_sleep.png",
        "squish_pet.png",
        "walk_1.png", "walk_2.png", "walk_3.png", "walk_4.png", "walk_5.png", "walk_6.png",
        "walk_7.png", "walk_8.png", "walk_9.png", "walk_10.png", "walk_11.png", "walk_12.png",
        "run_1.png", "run_2.png", "run_3.png", "run_4.png", "run_5.png", "run_6.png",
        "run_7.png", "run_8.png", "run_9.png", "run_10.png", "run_11.png", "run_12.png",
        "wall_kick.png",
        "skid_drift.png",
        "stalk_crouch.png",
        "pounce_bite_1.png",
        "pounce_bite_2.png",
        "eat_bowl_1.png", "eat_bowl_2.png", "eat_bowl_3.png",
        "eat_bowl_4.png", "eat_bowl_5.png", "eat_bowl_6.png",
        "talk_absurd.png",
        "grabbed_dangle.png",
        "nibble_chaos.png",
    };

    constexpr size_t kSpriteCount = static_cast<size_t>(nuonuo::SpriteId::Count);
    for (size_t i = 0; i < kSpriteCount; ++i) {
        NSString* name = [NSString stringWithUTF8String:kFiles[i]];
        NSString* full = [assetsDir stringByAppendingPathComponent:name];
        NSImage* img = [[NSImage alloc] initWithContentsOfFile:full];
        sprites_[i] = img;
    }
}

- (void)updateSnapshot:(const nuonuo::PetRenderSnapshot&)snap petSize:(int)sz {
    snapshot_ = snap;
    petSize_ = sz;
    [self setNeedsDisplay:YES];
}

- (NSImage*)resolveSprite:(nuonuo::SpriteId)sid {
    constexpr size_t kSpriteCount = static_cast<size_t>(nuonuo::SpriteId::Count);
    size_t idx = static_cast<size_t>(sid);
    if (idx < kSpriteCount && sprites_[idx] != nil) {
        return sprites_[idx];
    }
    return sprites_[0];
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    CGContextRef ctx = [[NSGraphicsContext currentContext] CGContext];
    if (!ctx) return;

    CGFloat sz = static_cast<CGFloat>(std::max(1, petSize_));
    CGContextClearRect(ctx, self.bounds);
    CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);

    // Body transform around bottom-center paws (identical to Windows GDI+)
    CGContextSaveGState(ctx);
    CGFloat anchorX = sz * 0.5;
    CGFloat anchorY = sz * 0.94;
    CGContextTranslateCTM(ctx, anchorX, anchorY);
    if (std::abs(snapshot_.tilt_deg) >= 0.25f) {
        CGContextRotateCTM(ctx, static_cast<CGFloat>(snapshot_.tilt_deg) * (kPi / 180.0));
    }
    CGContextScaleCTM(ctx, snapshot_.scale_x, snapshot_.scale_y);
    CGContextTranslateCTM(ctx, -anchorX, -anchorY);

    auto drawSpriteAlpha = [&](nuonuo::SpriteId sid, CGFloat alpha) {
        NSImage* img = [self resolveSprite:sid];
        if (!img || alpha <= 0.001) return;
        CGContextSaveGState(ctx);
        if (!snapshot_.facing_right) {
            CGContextTranslateCTM(ctx, sz, 0.0);
            CGContextScaleCTM(ctx, -1.0, 1.0);
        }
        [img drawInRect:NSMakeRect(0, 0, sz, sz)
               fromRect:NSZeroRect
              operation:NSCompositingOperationSourceOver
               fraction:alpha
         respectFlipped:YES
                  hints:@{NSImageHintInterpolation: @(NSImageInterpolationHigh)}];
        CGContextRestoreGState(ctx);
    };

    bool noBlend = (snapshot_.blend_alpha >= 0.999f || snapshot_.prev_sprite == snapshot_.sprite);
    if (!noBlend) {
        float t = std::max(0.0f, std::min(1.0f, snapshot_.blend_alpha));
        float smooth = t * t * (3.0f - 2.0f * t);
        drawSpriteAlpha(snapshot_.prev_sprite, 1.0f - smooth);
        drawSpriteAlpha(snapshot_.sprite, smooth);
    } else {
        drawSpriteAlpha(snapshot_.sprite, 1.0);
    }

    // Black braided hair tie clamped right inside Nuonuo's exact mouth & hanging below chin!
    if (snapshot_.show_mouth_tie) {
        CGFloat mouthX = snapshot_.facing_right ? (sz * 0.879) : (sz * 0.121);
        CGFloat mouthY = sz * 0.566;
        CGFloat rx = sz * 0.044;
        CGFloat ry = sz * 0.064;
        CGFloat mx = mouthX + (snapshot_.facing_right ? (sz * 0.008) : -(sz * 0.008));
        CGFloat my = mouthY + ry - sz * 0.006;
        CGFloat sw = std::max<CGFloat>(2.6, sz * 0.022);
        DrawComicHairTieCG(ctx, mx, my, rx, ry, sw);
    }

    CGContextRestoreGState(ctx);

    // Lightweight manga VFX (Explosive Hollow-Knight wall-kick burst + speed streaks / Skid-Drift dust!)
    if (snapshot_.effect == nuonuo::EffectKind::WallKickBurst) {
        float p = std::max(0.0f, std::min(1.0f, snapshot_.effect_phase));
        CGFloat alpha = (1.0f - p) * (245.0 / 255.0);
        if (alpha > 0.03) {
            CGFloat wx = snapshot_.facing_right ? (sz * 0.06) : (sz * 0.94);
            CGFloat wy = sz * 0.56;
            CGFloat dir = snapshot_.facing_right ? 1.0 : -1.0;
            CGFloat r0 = sz * (0.03 + p * 0.11);
            CGFloat r1 = sz * (0.19 + p * 0.24);

            CGContextSaveGState(ctx);
            CGContextSetLineCap(ctx, kCGLineCapRound);
            const CGFloat angles[5] = {-0.80, -0.38, 0.0, 0.38, 0.80};
            for (CGFloat a : angles) {
                CGFloat x0 = wx + dir * std::cos(a) * r0;
                CGFloat y0 = wy + std::sin(a) * r0;
                CGFloat x1 = wx + dir * std::cos(a) * r1;
                CGFloat y1 = wy + std::sin(a) * r1;

                CGContextSetRGBStrokeColor(ctx, 58.0 / 255.0, 45.0 / 255.0, 39.0 / 255.0, alpha);
                CGContextSetLineWidth(ctx, std::max<CGFloat>(3.2, sz * 0.024));
                CGContextBeginPath(ctx);
                CGContextMoveToPoint(ctx, x0, y0);
                CGContextAddLineToPoint(ctx, x1, y1);
                CGContextStrokePath(ctx);

                CGContextSetRGBStrokeColor(ctx, 1.0, 250.0 / 255.0, 224.0 / 255.0, alpha);
                CGContextSetLineWidth(ctx, std::max<CGFloat>(1.8, sz * 0.012));
                CGContextBeginPath(ctx);
                CGContextMoveToPoint(ctx, x0, y0);
                CGContextAddLineToPoint(ctx, x1, y1);
                CGContextStrokePath(ctx);
            }
            CGContextRestoreGState(ctx);
        }
    } else if (snapshot_.effect == nuonuo::EffectKind::SkidDust) {
        float p = std::max(0.0f, std::min(1.0f, snapshot_.effect_phase));
        CGFloat alpha = (1.0f - p) * (210.0 / 255.0);
        if (alpha > 0.03) {
            CGFloat dir = snapshot_.facing_right ? -1.0 : 1.0;
            CGFloat bx = snapshot_.facing_right ? (sz * 0.24) : (sz * 0.76);
            CGFloat by = sz * 0.90;

            CGContextSaveGState(ctx);
            CGContextSetLineWidth(ctx, std::max<CGFloat>(1.5, sz * 0.010));
            for (int k = 0; k < 3; ++k) {
                CGFloat fk = static_cast<CGFloat>(k);
                CGFloat px = bx + dir * (p * sz * 0.14 + fk * sz * 0.055);
                CGFloat py = by - p * sz * (0.04 + fk * 0.025) - fk * sz * 0.015;
                CGFloat rad = sz * (0.032 + (1.0 - fk * 0.22) * 0.024 * (0.5 + p * 0.6));
                CGRect puff = CGRectMake(px - rad, py - rad, rad * 2.0, rad * 1.6);

                CGContextSetRGBFillColor(ctx, 250.0 / 255.0, 246.0 / 255.0, 238.0 / 255.0, alpha);
                CGContextFillEllipseInRect(ctx, puff);
                CGContextSetRGBStrokeColor(ctx, 76.0 / 255.0, 64.0 / 255.0, 58.0 / 255.0, alpha);
                CGContextStrokeEllipseInRect(ctx, puff);
            }
            CGContextRestoreGState(ctx);
        }
    }
}

- (void)mouseDown:(NSEvent*)event {
    NuonuoAppController* ctrl = controller_;
    if (!ctrl) return;
    if (event.modifierFlags & NSEventModifierFlagControl) {
        [ctrl showContextMenuAtEvent:event];
        return;
    }
    mouseDown_ = YES;
    dragging_ = NO;
    dragStartGlobal_ = TopLeftFromCocoaPoint([NSEvent mouseLocation]);
    nuonuo::PetRenderSnapshot snap = ctrl->engine_.Snapshot();
    dragOffset_ = NSMakePoint(dragStartGlobal_.x - snap.x, dragStartGlobal_.y - snap.y);
}

- (void)mouseDragged:(NSEvent*)event {
    (void)event;
    NuonuoAppController* ctrl = controller_;
    if (!ctrl || !mouseDown_) return;
    NSPoint cur = TopLeftFromCocoaPoint([NSEvent mouseLocation]);
    CGFloat dx = cur.x - dragStartGlobal_.x;
    CGFloat dy = cur.y - dragStartGlobal_.y;
    if (!dragging_ && (dx * dx + dy * dy >= 36.0)) {
        dragging_ = YES;
        ctrl->engine_.BeginDrag();
    }
    if (dragging_) {
        ctrl->engine_.SetWorkArea(QueryWorkAreaForTopLeftPoint(cur.x, cur.y));
        ctrl->engine_.DragTo(static_cast<int>(std::round(cur.x - dragOffset_.x)),
                             static_cast<int>(std::round(cur.y - dragOffset_.y)));
        [ctrl syncVisualsForceAll:NO];
        [ctrl updateTimerInterval];
    }
}

- (void)mouseUp:(NSEvent*)event {
    NuonuoAppController* ctrl = controller_;
    if (!ctrl || !mouseDown_) return;
    mouseDown_ = NO;
    if (dragging_) {
        dragging_ = NO;
        ctrl->engine_.EndDrag();
    } else if (event.clickCount >= 2) {
        ctrl->engine_.OnDoubleClicked();
    } else {
        ctrl->engine_.OnPetClicked();
    }
    [ctrl syncVisualsForceAll:NO];
    [ctrl updateTimerInterval];
}

- (void)rightMouseDown:(NSEvent*)event {
    NuonuoAppController* ctrl = controller_;
    if (ctrl) {
        [ctrl showContextMenuAtEvent:event];
    }
}

@end

// ----------------------------------------------------------------------------
// NuonuoHairTieView Implementation
// ----------------------------------------------------------------------------
@implementation NuonuoHairTieView

- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent*)event { (void)event; return YES; }

- (void)updateSnapshot:(const nuonuo::HairTieSnapshot&)snap {
    snapshot_ = snap;
    [self setNeedsDisplay:YES];
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    CGContextRef ctx = [[NSGraphicsContext currentContext] CGContext];
    if (!ctx) return;

    CGFloat sz = static_cast<CGFloat>(std::max(32, snapshot_.size));
    CGContextClearRect(ctx, self.bounds);

    // Subtle soft clickable halo so grabbing the thin loop is effortless
    CGContextSetRGBFillColor(ctx, 60.0 / 255.0, 120.0 / 255.0, 210.0 / 255.0, 22.0 / 255.0);
    CGContextFillEllipseInRect(ctx, CGRectMake(sz * 0.08, sz * 0.14, sz * 0.84, sz * 0.72));

    CGFloat cx = sz * 0.5;
    CGFloat cy = sz * 0.52;
    CGContextSaveGState(ctx);
    CGContextTranslateCTM(ctx, cx, cy);
    CGContextRotateCTM(ctx, static_cast<CGFloat>(snapshot_.rot_deg) * (kPi / 180.0));
    CGContextScaleCTM(ctx, snapshot_.squash_x, snapshot_.squash_y);
    CGContextTranslateCTM(ctx, -cx, -cy);
    DrawComicHairTieCG(ctx, cx, cy, sz * 0.34, sz * 0.21, std::max<CGFloat>(4.0, sz * 0.12));
    CGContextRestoreGState(ctx);
}

- (void)mouseDown:(NSEvent*)event {
    (void)event;
    NuonuoAppController* ctrl = controller_;
    if (!ctrl) return;
    mouseDown_ = YES;
    dragging_ = NO;
    startGlobal_ = TopLeftFromCocoaPoint([NSEvent mouseLocation]);
    lastGlobal_ = startGlobal_;
    lastTime_ = CACurrentMediaTime();
    smoothVx_ = 0.0;
    smoothVy_ = 0.0;

    nuonuo::HairTieSnapshot t = ctrl->engine_.HairTie();
    grabOffset_ = NSMakePoint(startGlobal_.x - t.x, startGlobal_.y - t.y);
}

- (void)mouseDragged:(NSEvent*)event {
    (void)event;
    NuonuoAppController* ctrl = controller_;
    if (!ctrl || !mouseDown_) return;
    NSPoint cur = TopLeftFromCocoaPoint([NSEvent mouseLocation]);
    CGFloat dx0 = cur.x - startGlobal_.x;
    CGFloat dy0 = cur.y - startGlobal_.y;
    if (!dragging_ && (dx0 * dx0 + dy0 * dy0 >= 36.0)) {
        dragging_ = YES;
        ctrl->engine_.BeginDragHairTie();
    }
    if (dragging_) {
        CFTimeInterval now = CACurrentMediaTime();
        double dt = now - lastTime_;
        if (dt > 0.002) {
            double instVx = (cur.x - lastGlobal_.x) / dt;
            double instVy = (cur.y - lastGlobal_.y) / dt;
            smoothVx_ = smoothVx_ * 0.45 + instVx * 0.55;
            smoothVy_ = smoothVy_ * 0.45 + instVy * 0.55;
            lastGlobal_ = cur;
            lastTime_ = now;
        }
        ctrl->engine_.DragHairTieTo(static_cast<int>(std::round(cur.x - grabOffset_.x)),
                                    static_cast<int>(std::round(cur.y - grabOffset_.y)));
        [ctrl syncVisualsForceAll:NO];
        [ctrl updateTimerInterval];
    }
}

- (void)mouseUp:(NSEvent*)event {
    (void)event;
    NuonuoAppController* ctrl = controller_;
    if (!ctrl || !mouseDown_) return;
    mouseDown_ = NO;
    if (dragging_) {
        dragging_ = NO;
        double idleDt = CACurrentMediaTime() - lastTime_;
        if (idleDt > 0.14) {
            smoothVx_ = 0.0;
            smoothVy_ = 40.0;
        }
        ctrl->engine_.ReleaseHairTieWithVelocity(smoothVx_, smoothVy_);
    } else {
        ctrl->engine_.ClickThrowHairTie();
    }
    [ctrl syncVisualsForceAll:NO];
    [ctrl updateTimerInterval];
}

@end

// ----------------------------------------------------------------------------
// NuonuoFeederView Implementation (Homerunpet Real Automatic Cat Feeder)
// ----------------------------------------------------------------------------
@implementation NuonuoFeederView

- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent*)event { (void)event; return YES; }

- (void)loadSpritesFromDir:(NSString*)assetsDir {
    static const char* kFiles[static_cast<size_t>(nuonuo::FeederSpriteId::Count)] = {
        "feeder_empty.png",
        "feeder_dispense_1.png",
        "feeder_dispense_2.png",
        "feeder_full.png",
        "feeder_half.png",
    };
    constexpr size_t kCnt = static_cast<size_t>(nuonuo::FeederSpriteId::Count);
    for (size_t i = 0; i < kCnt; ++i) {
        NSString* full = [assetsDir stringByAppendingPathComponent:[NSString stringWithUTF8String:kFiles[i]]];
        feederSprites_[i] = [[NSImage alloc] initWithContentsOfFile:full];
    }
}

- (void)updateSnapshot:(const nuonuo::FeederSnapshot&)snap {
    snapshot_ = snap;
    [self setNeedsDisplay:YES];
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    CGContextRef ctx = [[NSGraphicsContext currentContext] CGContext];
    if (!ctx) return;

    CGFloat sz = static_cast<CGFloat>(std::max(72, snapshot_.size));
    CGContextClearRect(ctx, self.bounds);
    CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);

    constexpr size_t kCnt = static_cast<size_t>(nuonuo::FeederSpriteId::Count);
    size_t idx = std::min(static_cast<size_t>(snapshot_.sprite), kCnt - 1);
    NSImage* img = feederSprites_[idx] ? feederSprites_[idx] : feederSprites_[0];
    if (!img) return;

    CGContextSaveGState(ctx);
    if (!snapshot_.facing_left) {
        CGContextTranslateCTM(ctx, sz, 0.0);
        CGContextScaleCTM(ctx, -1.0, 1.0);
    }
    [img drawInRect:NSMakeRect(0, 0, sz, sz)
           fromRect:NSZeroRect
          operation:NSCompositingOperationSourceOver
           fraction:1.0
     respectFlipped:YES
              hints:@{NSImageHintInterpolation: @(NSImageInterpolationHigh)}];
    CGContextRestoreGState(ctx);
}

- (void)mouseDown:(NSEvent*)event {
    NuonuoAppController* ctrl = controller_;
    if (!ctrl) return;
    if (event.modifierFlags & NSEventModifierFlagControl) {
        [ctrl showContextMenuAtEvent:event];
        return;
    }
    mouseDown_ = YES;
    dragging_ = NO;
    startGlobal_ = TopLeftFromCocoaPoint([NSEvent mouseLocation]);
    nuonuo::FeederSnapshot f = ctrl->engine_.Feeder();
    grabOffset_ = NSMakePoint(startGlobal_.x - f.x, startGlobal_.y - f.y);
}

- (void)mouseDragged:(NSEvent*)event {
    (void)event;
    NuonuoAppController* ctrl = controller_;
    if (!ctrl || !mouseDown_) return;
    NSPoint cur = TopLeftFromCocoaPoint([NSEvent mouseLocation]);
    CGFloat dx0 = cur.x - startGlobal_.x;
    CGFloat dy0 = cur.y - startGlobal_.y;
    if (!dragging_ && (dx0 * dx0 + dy0 * dy0 >= 36.0)) {
        dragging_ = YES;
        ctrl->engine_.BeginDragFeeder();
    }
    if (dragging_) {
        ctrl->engine_.DragFeederTo(static_cast<int>(std::round(cur.x - grabOffset_.x)),
                                   static_cast<int>(std::round(cur.y - grabOffset_.y)));
        [ctrl syncVisualsForceAll:NO];
    }
}

- (void)mouseUp:(NSEvent*)event {
    (void)event;
    NuonuoAppController* ctrl = controller_;
    if (!ctrl || !mouseDown_) return;
    mouseDown_ = NO;
    if (dragging_) {
        dragging_ = NO;
        ctrl->engine_.EndDragFeeder();
        [ctrl saveConfig];
    } else {
        ctrl->engine_.TriggerFeederDispense();
    }
    [ctrl syncVisualsForceAll:NO];
    [ctrl updateTimerInterval];
}

- (void)rightMouseDown:(NSEvent*)event {
    NuonuoAppController* ctrl = controller_;
    if (ctrl) {
        [ctrl showContextMenuAtEvent:event];
    }
}

@end

// ----------------------------------------------------------------------------
// NuonuoBubbleView Implementation (Full-Color Apple Color Emoji via CoreText!)
// ----------------------------------------------------------------------------
@implementation NuonuoBubbleView

- (BOOL)isFlipped { return YES; }

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    CGContextRef ctx = [[NSGraphicsContext currentContext] CGContext];
    if (!ctx || !attributedText_) return;

    CGContextClearRect(ctx, self.bounds);
    CGContextSetShouldAntialias(ctx, true);

    CGFloat boxX = shadowPad_ - 1.0;
    CGFloat boxY = flipBelow_ ? (shadowPad_ + tailH_ - 1.0) : (shadowPad_ - 1.0);
    CGFloat radius = 15.0;

    // Soft comic drop shadow
    NSBezierPath* shadowPath = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(boxX + 3.0, boxY + 3.5, boxW_, boxH_)
                                                               xRadius:radius
                                                               yRadius:radius];
    [[NSColor colorWithRed:42.0 / 255.0 green:34.0 / 255.0 blue:28.0 / 255.0 alpha:52.0 / 255.0] setFill];
    [shadowPath fill];

    // Warm cream rounded bubble + crisp ink border
    NSBezierPath* boxPath = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(boxX, boxY, boxW_, boxH_)
                                                            xRadius:radius
                                                            yRadius:radius];
    NSColor* fillCol = [NSColor colorWithRed:1.0 green:252.0 / 255.0 blue:245.0 / 255.0 alpha:250.0 / 255.0];
    NSColor* inkCol  = [NSColor colorWithRed:58.0 / 255.0 green:45.0 / 255.0 blue:39.0 / 255.0 alpha:1.0];

    [fillCol setFill];
    [boxPath fill];

    [inkCol setStroke];
    boxPath.lineWidth = 2.4;
    boxPath.lineJoinStyle = NSLineJoinStyleRound;
    [boxPath stroke];

    // Triangular speech pointer tail
    NSPoint p0, p1, p2;
    if (!flipBelow_) {
        CGFloat baseY = boxY + boxH_ - 2.5;
        p0 = NSMakePoint(tailX_ - 8.5, baseY);
        p1 = NSMakePoint(tailX_ + 8.5, baseY);
        p2 = NSMakePoint(tailX_, baseY + tailH_ + 1.5);
    } else {
        CGFloat baseY = boxY + 2.5;
        p0 = NSMakePoint(tailX_ - 8.5, baseY);
        p1 = NSMakePoint(tailX_ + 8.5, baseY);
        p2 = NSMakePoint(tailX_, baseY - tailH_ - 1.5);
    }
    NSBezierPath* tailFill = [NSBezierPath bezierPath];
    [tailFill moveToPoint:p0];
    [tailFill lineToPoint:p1];
    [tailFill lineToPoint:p2];
    [tailFill closePath];
    [fillCol setFill];
    [tailFill fill];

    NSBezierPath* tailStroke = [NSBezierPath bezierPath];
    [tailStroke moveToPoint:p0];
    [tailStroke lineToPoint:p2];
    [tailStroke lineToPoint:p1];
    tailStroke.lineWidth = 2.4;
    tailStroke.lineJoinStyle = NSLineJoinStyleRound;
    [inkCol setStroke];
    [tailStroke stroke];

    // Nuonuo sapphire-blue accent dot
    NSBezierPath* dot = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(boxX + 8.0, boxY + 8.0, 5.0, 5.0)];
    [[NSColor colorWithRed:74.0 / 255.0 green:134.0 / 255.0 blue:214.0 / 255.0 alpha:235.0 / 255.0] setFill];
    [dot fill];

    // Crisp Chinese text + native full-color Apple Color Emoji!
    NSRect textRect = NSMakeRect(boxX + padX_, boxY + padY_, boxW_ - padX_ * 2.0 + 4.0, boxH_ - padY_ * 2.0 + 4.0);
    [attributedText_ drawWithRect:textRect
                          options:(NSStringDrawingUsesLineFragmentOrigin | NSStringDrawingUsesFontLeading)];
}

@end

// ----------------------------------------------------------------------------
// NuonuoAppController Implementation
// ----------------------------------------------------------------------------
@implementation NuonuoAppController

- (instancetype)init {
    self = [super init];
    if (self) {
        engine_ = nuonuo::PetEngine(MakeHighEntropySeed());
        topmost_ = YES;
        savedEndlessParkour_ = NO;
        savedFeederX_ = -1;
        logicalSize_ = 160;
        activeTimerMs_ = 0;
        tieVisible_ = NO;
        feederVisible_ = NO;
        bubbleVisible_ = NO;
        lastBubbleFlipBelow_ = NO;
        lastBubbleTailX_ = 0;
        lastTickTime_ = CACurrentMediaTime();
    }
    return self;
}

- (void)loadConfig {
    NSUserDefaults* ud = [NSUserDefaults standardUserDefaults];
    NSInteger roam = [ud integerForKey:@"RoamMode"];
    if (roam == 1) engine_.SetRoamMode(nuonuo::RoamMode::FullScreen);
    else if (roam == 2) engine_.SetRoamMode(nuonuo::RoamMode::StayPut);
    else engine_.SetRoamMode(nuonuo::RoamMode::TaskbarOnly);

    savedEndlessParkour_ = [ud boolForKey:@"EndlessParkour"];

    NSInteger sz = [ud integerForKey:@"LogicalSize"];
    if (sz == 120 || sz == 160 || sz == 210) {
        logicalSize_ = static_cast<int>(sz);
    }

    if ([ud objectForKey:@"Topmost"] != nil) {
        topmost_ = [ud boolForKey:@"Topmost"];
    } else {
        topmost_ = YES;
    }

    engine_.SetMuteBubbles([ud boolForKey:@"MuteBubbles"] != NO);
    if ([ud objectForKey:@"ShowFeeder"] != nil) {
        engine_.SetFeederEnabled([ud boolForKey:@"ShowFeeder"] != NO);
    } else {
        engine_.SetFeederEnabled(true);
    }
    if ([ud objectForKey:@"FeederPosX"] != nil) {
        savedFeederX_ = static_cast<int>([ud integerForKey:@"FeederPosX"]);
    }
}

- (void)saveConfig {
    NSUserDefaults* ud = [NSUserDefaults standardUserDefaults];
    [ud setInteger:static_cast<NSInteger>(engine_.GetRoamMode()) forKey:@"RoamMode"];
    [ud setBool:(engine_.EndlessParkour() ? YES : NO) forKey:@"EndlessParkour"];
    [ud setInteger:logicalSize_ forKey:@"LogicalSize"];
    [ud setBool:topmost_ forKey:@"Topmost"];
    [ud setBool:(engine_.MuteBubbles() ? YES : NO) forKey:@"MuteBubbles"];
    [ud setBool:(engine_.FeederEnabled() ? YES : NO) forKey:@"ShowFeeder"];
    [ud setInteger:engine_.FeederPosX() forKey:@"FeederPosX"];
    [ud synchronize];
}

- (NuonuoOverlayWindow*)createOverlayWindowWithSize:(NSSize)sz ignoresMouse:(BOOL)ignoresMouse {
    NuonuoOverlayWindow* win = [[NuonuoOverlayWindow alloc]
        initWithContentRect:NSMakeRect(0, 0, sz.width, sz.height)
                  styleMask:NSWindowStyleMaskBorderless
                    backing:NSBackingStoreBuffered
                      defer:NO];
    win.opaque = NO;
    win.backgroundColor = [NSColor clearColor];
    win.hasShadow = NO;
    win.ignoresMouseEvents = ignoresMouse;
    win.level = topmost_ ? NSFloatingWindowLevel : NSNormalWindowLevel;
    win.collectionBehavior =
        NSWindowCollectionBehaviorCanJoinAllSpaces |
        NSWindowCollectionBehaviorFullScreenAuxiliary |
        NSWindowCollectionBehaviorStationary;
    win.releasedWhenClosed = NO;
    return win;
}

- (void)setupStatusBarItemWithAssetsDir:(NSString*)assetsDir {
    statusItem_ = [[NSStatusBar systemStatusBar] statusItemWithLength:NSVariableStatusItemLength];
    NSStatusBarButton* btn = statusItem_.button;
    if (btn) {
        NSImage* icon = [[NSImage alloc] initWithContentsOfFile:[assetsDir stringByAppendingPathComponent:@"nuonuo_icon.png"]];
        if (!icon) {
            icon = [[NSImage alloc] initWithContentsOfFile:[assetsDir stringByAppendingPathComponent:@"idle_sit.png"]];
        }
        if (icon) {
            icon.size = NSMakeSize(20, 20);
            btn.image = icon;
        } else {
            btn.title = @"🐱";
        }
    }
    statusMenu_ = [[NSMenu alloc] initWithTitle:@"糯糯桌宠"];
    statusMenu_.autoenablesItems = NO;
    statusMenu_.delegate = self;
    statusItem_.menu = statusMenu_;
    [self updateStatusTooltip];
}

- (void)updateStatusTooltip {
    if (!statusItem_.button) return;
    NSString* tip = [NSString stringWithFormat:@"糯糯桌宠 (已加载 %zu 条语录) - 点击打开菜单",
                                               engine_.Quotes().TotalCount()];
    statusItem_.button.toolTip = tip;
}

- (void)menuNeedsUpdate:(NSMenu*)menu {
    [self populateMenu:menu];
}

- (void)applicationDidFinishLaunching:(NSNotification*)notification {
    (void)notification;
    [self loadConfig];

    NSString* assetsDir = ResolveAssetsDir();
    NSString* quotesPath = ResolveQuotesReadPath();
    if (quotesPath.length > 0) {
        engine_.Quotes().LoadFromUtf8File(std::string(quotesPath.UTF8String));
    }

    engine_.SetWorkArea(QueryPrimaryWorkArea());
    engine_.SetPetSize(logicalSize_);

    // 1. Pet floating window
    petWindow_ = [self createOverlayWindowWithSize:NSMakeSize(logicalSize_, logicalSize_) ignoresMouse:NO];
    petView_ = [[NuonuoPetView alloc] initWithFrame:NSMakeRect(0, 0, logicalSize_, logicalSize_)];
    petView_->controller_ = self;
    petView_->petSize_ = logicalSize_;
    [petView_ loadSpritesFromDir:assetsDir];
    petWindow_.contentView = petView_;

    // 2. Interactive hair-tie window
    tieWindow_ = [self createOverlayWindowWithSize:NSMakeSize(44, 44) ignoresMouse:NO];
    tieView_ = [[NuonuoHairTieView alloc] initWithFrame:NSMakeRect(0, 0, 44, 44)];
    tieView_->controller_ = self;
    tieWindow_.contentView = tieView_;

    // 2b. Interactive Homerunpet Real automatic feeder window
    feederWindow_ = [self createOverlayWindowWithSize:NSMakeSize(156, 156) ignoresMouse:NO];
    feederView_ = [[NuonuoFeederView alloc] initWithFrame:NSMakeRect(0, 0, 156, 156)];
    feederView_->controller_ = self;
    [feederView_ loadSpritesFromDir:assetsDir];
    feederWindow_.contentView = feederView_;

    // 3. Speech bubble window (click-through)
    bubbleWindow_ = [self createOverlayWindowWithSize:NSMakeSize(120, 60) ignoresMouse:YES];
    bubbleView_ = [[NuonuoBubbleView alloc] initWithFrame:NSMakeRect(0, 0, 120, 60)];
    bubbleWindow_.contentView = bubbleView_;

    // 4. Native macOS Menu Bar icon
    [self setupStatusBarItemWithAssetsDir:assetsDir];

    // Watch screen/Dock resolution changes
    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(onScreenParamsChanged:)
                                                 name:NSApplicationDidChangeScreenParametersNotification
                                               object:nil];

    engine_.InitSpawn();
    if (savedFeederX_ >= 0) {
        engine_.SetFeederPosX(savedFeederX_);
    }
    if (savedEndlessParkour_) {
        engine_.SetEndlessParkour(true);
    }

    [self syncVisualsForceAll:YES];
    [petWindow_ orderFrontRegardless];
    if (feederVisible_) {
        [feederWindow_ orderWindow:NSWindowBelow relativeTo:petWindow_.windowNumber];
    }

    lastTickTime_ = CACurrentMediaTime();
    [self updateTimerInterval];
}

- (void)applicationWillTerminate:(NSNotification*)notification {
    (void)notification;
    [timer_ invalidate];
    timer_ = nil;
    if (statusItem_) {
        [[NSStatusBar systemStatusBar] removeStatusItem:statusItem_];
        statusItem_ = nil;
    }
}

- (void)onScreenParamsChanged:(NSNotification*)notification {
    (void)notification;
    engine_.SetWorkArea(QueryPrimaryWorkArea());
    [self syncVisualsForceAll:YES];
}

- (void)updateTimerInterval {
    int desiredMs = engine_.RecommendedTickMs();
    if (desiredMs == activeTimerMs_ && timer_ != nil) return;
    activeTimerMs_ = desiredMs;

    [timer_ invalidate];
    NSTimeInterval interval = static_cast<NSTimeInterval>(desiredMs) / 1000.0;
    timer_ = [NSTimer timerWithTimeInterval:interval
                                     target:self
                                   selector:@selector(onTick:)
                                   userInfo:nil
                                    repeats:YES];
    // Allow generous timer coalescing during 250ms idle so macOS keeps CPU at ~0.0%!
    timer_.tolerance = (desiredMs >= 200) ? 0.08 : 0.002;
    [[NSRunLoop mainRunLoop] addTimer:timer_ forMode:NSRunLoopCommonModes];
}

- (void)onTick:(NSTimer*)t {
    (void)t;
    CFTimeInterval now = CACurrentMediaTime();
    double dt = now - lastTickTime_;
    lastTickTime_ = now;
    if (dt <= 0.0) dt = 0.016;

    if (engine_.Update(dt)) {
        [self syncVisualsForceAll:NO];
    }
    [self updateTimerInterval];
}

- (void)computeBubblePlacementForPetX:(int)petX
                                 petY:(int)petY
                                headY:(int)headY
                              petSize:(int)petSize
                                 area:(const nuonuo::WorkArea&)area
                                   bw:(int)bw
                                   bh:(int)bh
                                 outX:(int&)outX
                                 outY:(int&)outY
                            flipBelow:(BOOL&)flipBelow
                                tailX:(int&)tailX {
    int petCx = petX + petSize / 2;
    outX = petCx - bw / 2;
    int minX = area.left + 8;
    int maxX = std::max(minX, area.right - bw - 8);
    outX = std::max(minX, std::min(maxX, outX));

    int aboveY = headY - bh + 6;
    if (aboveY >= area.top + 6) {
        outY = aboveY;
        flipBelow = NO;
    } else {
        outY = std::min(area.bottom - bh - 6, petY + petSize - 6);
        flipBelow = YES;
    }
    tailX = std::max(28, std::min(bw - 28, petCx - outX));
}

- (void)updateBubbleWithText:(const std::string&)utf8Text
                        petX:(int)petX
                        petY:(int)petY
                     petSize:(int)petSize
                headTopRatio:(float)headTopRatio
                        area:(const nuonuo::WorkArea&)area
                 forceRedraw:(BOOL)forceRedraw {
    if (utf8Text.empty()) {
        if (bubbleVisible_) {
            [bubbleWindow_ orderOut:nil];
            bubbleVisible_ = NO;
            lastBubbleText_.clear();
        }
        return;
    }

    int headY = petY + static_cast<int>(std::round(petSize * headTopRatio));
    BOOL textChanged = (utf8Text != lastBubbleText_) || forceRedraw || !bubbleVisible_;

    if (!textChanged) {
        int bw = static_cast<int>(std::round(bubbleWindow_.frame.size.width));
        int bh = static_cast<int>(std::round(bubbleWindow_.frame.size.height));
        int bx = 0, by = 0, tailX = 0;
        BOOL flipBelow = NO;
        [self computeBubblePlacementForPetX:petX petY:petY headY:headY petSize:petSize
                                       area:area bw:bw bh:bh outX:bx outY:by flipBelow:flipBelow tailX:tailX];
        if (flipBelow == lastBubbleFlipBelow_ && std::abs(tailX - lastBubbleTailX_) <= 18) {
            [bubbleWindow_ setFrameOrigin:CocoaOriginFromTopLeft(bx, by, bh)];
            return;
        }
    }

    NSString* nsText = [NSString stringWithUTF8String:utf8Text.c_str()];
    if (!nsText || nsText.length == 0) return;

    NSMutableParagraphStyle* para = [[NSMutableParagraphStyle alloc] init];
    para.lineBreakMode = NSLineBreakByWordWrapping;
    para.lineSpacing = 2.0;

    NSFont* font = [NSFont fontWithName:@"PingFangSC-Semibold" size:14.5];
    if (!font) font = [NSFont boldSystemFontOfSize:14.5];
    NSColor* ink = [NSColor colorWithRed:44.0 / 255.0 green:35.0 / 255.0 blue:31.0 / 255.0 alpha:1.0];

    NSAttributedString* attr = [[NSAttributedString alloc] initWithString:nsText attributes:@{
        NSFontAttributeName: font,
        NSForegroundColorAttributeName: ink,
        NSParagraphStyleAttributeName: para,
    }];

    CGFloat maxTextW = 248.0;
    CGFloat padX = 16.0;
    CGFloat padY = 11.0;
    CGFloat tailH = 11.0;
    CGFloat shadowPad = 6.0;

    NSRect measured = [attr boundingRectWithSize:NSMakeSize(maxTextW, 400.0)
                                         options:(NSStringDrawingUsesLineFragmentOrigin | NSStringDrawingUsesFontLeading)];

    CGFloat boxW = std::max<CGFloat>(96.0, std::ceil(measured.size.width) + padX * 2.0);
    CGFloat boxH = std::max<CGFloat>(38.0, std::ceil(measured.size.height) + padY * 2.0);
    int totalW = static_cast<int>(std::ceil(boxW + shadowPad * 2.0));
    int totalH = static_cast<int>(std::ceil(boxH + tailH + shadowPad * 2.0));

    int bx = 0, by = 0, tailX = 0;
    BOOL flipBelow = NO;
    [self computeBubblePlacementForPetX:petX petY:petY headY:headY petSize:petSize
                                   area:area bw:totalW bh:totalH outX:bx outY:by flipBelow:flipBelow tailX:tailX];

    lastBubbleText_ = utf8Text;
    lastBubbleFlipBelow_ = flipBelow;
    lastBubbleTailX_ = tailX;

    bubbleView_->attributedText_ = attr;
    bubbleView_->flipBelow_ = flipBelow;
    bubbleView_->tailX_ = static_cast<CGFloat>(tailX);
    bubbleView_->boxW_ = boxW;
    bubbleView_->boxH_ = boxH;
    bubbleView_->padX_ = padX;
    bubbleView_->padY_ = padY;
    bubbleView_->tailH_ = tailH;
    bubbleView_->shadowPad_ = shadowPad;

    NSPoint origin = CocoaOriginFromTopLeft(bx, by, totalH);
    [bubbleWindow_ setFrame:NSMakeRect(origin.x, origin.y, totalW, totalH) display:YES];
    bubbleView_.frame = NSMakeRect(0, 0, totalW, totalH);
    [bubbleView_ setNeedsDisplay:YES];

    if (!bubbleVisible_) {
        [bubbleWindow_ orderFrontRegardless];
        bubbleVisible_ = YES;
    }
}

- (void)syncVisualsForceAll:(BOOL)forceAll {
    bool posDirty = engine_.ConsumeDirtyPos() || forceAll;
    bool visDirty = engine_.ConsumeDirtyVisual() || forceAll;
    bool bubDirty = engine_.ConsumeDirtyBubble() || forceAll;
    bool tieDirty = engine_.ConsumeDirtyTie() || forceAll;
    bool feederDirty = engine_.ConsumeDirtyFeeder() || forceAll;

    if (!posDirty && !visDirty && !bubDirty && !tieDirty && !feederDirty) return;

    nuonuo::PetRenderSnapshot snap = engine_.Snapshot();
    int szPx = engine_.PetSize();

    if (posDirty || forceAll) {
        NSPoint origin = CocoaOriginFromTopLeft(snap.x, snap.y, szPx);
        if (forceAll || static_cast<int>(std::round(petWindow_.frame.size.width)) != szPx) {
            [petWindow_ setFrame:NSMakeRect(origin.x, origin.y, szPx, szPx) display:YES];
            petView_.frame = NSMakeRect(0, 0, szPx, szPx);
        } else {
            [petWindow_ setFrameOrigin:origin];
        }
    }
    if (visDirty) {
        [petView_ updateSnapshot:snap petSize:szPx];
    }

    if (tieDirty) {
        nuonuo::HairTieSnapshot ts = engine_.HairTie();
        if (!ts.visible) {
            if (tieVisible_) {
                [tieWindow_ orderOut:nil];
                tieVisible_ = NO;
            }
        } else {
            int tsz = std::max(32, ts.size);
            NSPoint tOrigin = CocoaOriginFromTopLeft(ts.x, ts.y, tsz);
            if (!tieVisible_ || static_cast<int>(std::round(tieWindow_.frame.size.width)) != tsz) {
                [tieWindow_ setFrame:NSMakeRect(tOrigin.x, tOrigin.y, tsz, tsz) display:YES];
                tieView_.frame = NSMakeRect(0, 0, tsz, tsz);
            } else {
                [tieWindow_ setFrameOrigin:tOrigin];
            }
            [tieView_ updateSnapshot:ts];
            if (!tieVisible_) {
                [tieWindow_ orderFrontRegardless];
                tieVisible_ = YES;
            }
        }
    }

    if (feederDirty) {
        nuonuo::FeederSnapshot fs = engine_.Feeder();
        if (!fs.visible) {
            if (feederVisible_) {
                [feederWindow_ orderOut:nil];
                feederVisible_ = NO;
            }
        } else {
            int fsz = std::max(72, fs.size);
            NSPoint fOrigin = CocoaOriginFromTopLeft(fs.x, fs.y, fsz);
            if (!feederVisible_ || static_cast<int>(std::round(feederWindow_.frame.size.width)) != fsz) {
                [feederWindow_ setFrame:NSMakeRect(fOrigin.x, fOrigin.y, fsz, fsz) display:YES];
                feederView_.frame = NSMakeRect(0, 0, fsz, fsz);
            } else {
                [feederWindow_ setFrameOrigin:fOrigin];
            }
            [feederView_ updateSnapshot:fs];
            if (!feederVisible_) {
                [feederWindow_ orderWindow:NSWindowBelow relativeTo:petWindow_.windowNumber];
                feederVisible_ = YES;
            }
        }
    }

    if (snap.bubble_visible) {
        if (bubDirty || posDirty || visDirty) {
            nuonuo::WorkArea area = QueryWorkAreaForTopLeftPoint(snap.x + szPx * 0.5, snap.y + szPx * 0.5);
            [self updateBubbleWithText:snap.bubble_text
                                  petX:snap.x
                                  petY:snap.y
                               petSize:szPx
                          headTopRatio:SpriteHeadTopRatio(snap.sprite)
                                  area:area
                           forceRedraw:(bubDirty ? YES : NO)];
        }
    } else if (bubDirty && bubbleVisible_) {
        [bubbleWindow_ orderOut:nil];
        bubbleVisible_ = NO;
        lastBubbleText_.clear();
    }
}

// ============================================================================
// Context Menu & Actions (1:1 parity with Windows right-click / tray menu)
// ============================================================================
- (NSMenuItem*)itemWithTitle:(NSString*)title action:(SEL)sel checked:(BOOL)checked {
    NSMenuItem* it = [[NSMenuItem alloc] initWithTitle:title action:sel keyEquivalent:@""];
    it.target = self;
    it.state = checked ? NSControlStateValueOn : NSControlStateValueOff;
    return it;
}

- (void)populateMenu:(NSMenu*)menu {
    [menu removeAllItems];
    menu.autoenablesItems = NO;

    [menu addItem:[self itemWithTitle:@"💬 来一句抽象话" action:@selector(actSpeakNow:) checked:NO]];
    [menu addItem:[self itemWithTitle:@"🥣 霍曼Real喂食器出粮！" action:@selector(actFeederDispense:) checked:NO]];
    [menu addItem:[self itemWithTitle:@"➰ 扔一根皮筋逗糯糯" action:@selector(actThrowTie:) checked:NO]];
    [menu addItem:[self itemWithTitle:@"🎯 看糯糯独自伏击捕猎皮筋" action:@selector(actSoloHunt:) checked:NO]];
    [menu addItem:[self itemWithTitle:@"🍖 触发讨食撒娇剧情" action:@selector(actBegStory:) checked:NO]];
    [menu addItem:[self itemWithTitle:@"⚡ 触发跑酷（爬墙跳+漂移）" action:@selector(actZoomies:) checked:NO]];
    [menu addItem:[self itemWithTitle:@"🧘 大叔坐沉思" action:@selector(actGrandpa:) checked:NO]];
    [menu addItem:[self itemWithTitle:@"💤 瘫倒睡大觉" action:@selector(actSleep:) checked:NO]];
    [menu addItem:[NSMenuItem separatorItem]];

    nuonuo::RoamMode rm = engine_.GetRoamMode();
    [menu addItem:[self itemWithTitle:@"▬ 贴程序坞(Dock)左右跑" action:@selector(actRoamTaskbar:) checked:(rm == nuonuo::RoamMode::TaskbarOnly)]];
    [menu addItem:[self itemWithTitle:@"🖥️ 全屏幕自由瞎跑" action:@selector(actRoamFullscreen:) checked:(rm == nuonuo::RoamMode::FullScreen)]];
    [menu addItem:[self itemWithTitle:@"📍 留在原地（暂不乱跑）" action:@selector(actRoamStayPut:) checked:(rm == nuonuo::RoamMode::StayPut)]];
    [menu addItem:[self itemWithTitle:@"🔥 一直跑酷（持续爬墙跳）" action:@selector(actToggleEndless:) checked:(engine_.EndlessParkour() ? YES : NO)]];
    [menu addItem:[NSMenuItem separatorItem]];

    [menu addItem:[self itemWithTitle:@"🏠 显示霍曼Real喂食器" action:@selector(actToggleFeeder:) checked:(engine_.FeederEnabled() ? YES : NO)]];
    [menu addItem:[self itemWithTitle:@"🔇 静音气泡" action:@selector(actToggleMute:) checked:(engine_.MuteBubbles() ? YES : NO)]];
    [menu addItem:[self itemWithTitle:@"📌 始终置顶" action:@selector(actToggleTopmost:) checked:topmost_]];

    NSMenuItem* sizeRoot = [[NSMenuItem alloc] initWithTitle:@"🔍 调整大小" action:nil keyEquivalent:@""];
    NSMenu* sizeSub = [[NSMenu alloc] initWithTitle:@"调整大小"];
    [sizeSub addItem:[self itemWithTitle:@"小巧" action:@selector(actSizeSmall:) checked:(logicalSize_ == 120)]];
    [sizeSub addItem:[self itemWithTitle:@"标准（推荐）" action:@selector(actSizeMedium:) checked:(logicalSize_ == 160)]];
    [sizeSub addItem:[self itemWithTitle:@"大只糯糯" action:@selector(actSizeLarge:) checked:(logicalSize_ == 210)]];
    sizeRoot.submenu = sizeSub;
    [menu addItem:sizeRoot];

    [menu addItem:[NSMenuItem separatorItem]];
    [menu addItem:[self itemWithTitle:@"📝 编辑抽象话语录 (quotes.txt)" action:@selector(actEditQuotes:) checked:NO]];
    [menu addItem:[self itemWithTitle:@"🔄 重载语录" action:@selector(actReloadQuotes:) checked:NO]];
    [menu addItem:[self itemWithTitle:@"🚀 开机自动启动" action:@selector(actToggleAutostart:) checked:(IsAutoStartEnabledMac() ? YES : NO)]];
    [menu addItem:[NSMenuItem separatorItem]];
    [menu addItem:[self itemWithTitle:@"❌ 退出糯糯" action:@selector(actExit:) checked:NO]];
}

- (void)showContextMenuAtEvent:(NSEvent*)event {
    NSMenu* menu = [[NSMenu alloc] initWithTitle:@"糯糯桌宠"];
    [self populateMenu:menu];
    [NSMenu popUpContextMenu:menu withEvent:event forView:petView_];
}

- (void)refreshAfterAction {
    [self syncVisualsForceAll:NO];
    [self updateTimerInterval];
}

- (void)actSpeakNow:(id)sender {
    (void)sender;
    engine_.SetMuteBubbles(false);
    engine_.TriggerSpeakNow();
    [self refreshAfterAction];
}
- (void)actFeederDispense:(id)sender {
    (void)sender;
    engine_.TriggerFeederDispense();
    [self saveConfig];
    [self refreshAfterAction];
}
- (void)actToggleFeeder:(id)sender {
    (void)sender;
    engine_.SetFeederEnabled(!engine_.FeederEnabled());
    [self saveConfig];
    [self refreshAfterAction];
}
- (void)actThrowTie:(id)sender {
    (void)sender;
    engine_.TriggerThrowHairTieNow();
    [self saveConfig];
    [self refreshAfterAction];
}
- (void)actSoloHunt:(id)sender {
    (void)sender;
    engine_.TriggerSoloHuntStory();
    [self saveConfig];
    [self refreshAfterAction];
}
- (void)actBegStory:(id)sender {
    (void)sender;
    engine_.TriggerBeggingStory();
    [self saveConfig];
    [self refreshAfterAction];
}
- (void)actZoomies:(id)sender {
    (void)sender;
    engine_.TriggerZoomies();
    [self refreshAfterAction];
}
- (void)actGrandpa:(id)sender {
    (void)sender;
    engine_.TriggerGrandpaSit();
    [self saveConfig];
    [self refreshAfterAction];
}
- (void)actSleep:(id)sender {
    (void)sender;
    engine_.TriggerSleep();
    [self saveConfig];
    [self refreshAfterAction];
}
- (void)actRoamTaskbar:(id)sender {
    (void)sender;
    engine_.SetRoamMode(nuonuo::RoamMode::TaskbarOnly);
    [self saveConfig];
    [self refreshAfterAction];
}
- (void)actRoamFullscreen:(id)sender {
    (void)sender;
    engine_.SetRoamMode(nuonuo::RoamMode::FullScreen);
    [self saveConfig];
    [self refreshAfterAction];
}
- (void)actRoamStayPut:(id)sender {
    (void)sender;
    engine_.SetRoamMode(nuonuo::RoamMode::StayPut);
    [self saveConfig];
    [self refreshAfterAction];
}
- (void)actToggleEndless:(id)sender {
    (void)sender;
    engine_.SetEndlessParkour(!engine_.EndlessParkour());
    [self saveConfig];
    [self refreshAfterAction];
}
- (void)actToggleMute:(id)sender {
    (void)sender;
    engine_.SetMuteBubbles(!engine_.MuteBubbles());
    [self saveConfig];
    [self refreshAfterAction];
}
- (void)actToggleTopmost:(id)sender {
    (void)sender;
    topmost_ = !topmost_;
    NSWindowLevel lvl = topmost_ ? NSFloatingWindowLevel : NSNormalWindowLevel;
    petWindow_.level = lvl;
    tieWindow_.level = lvl;
    feederWindow_.level = lvl;
    bubbleWindow_.level = lvl;
    if (feederVisible_) {
        [feederWindow_ orderWindow:NSWindowBelow relativeTo:petWindow_.windowNumber];
    }
    [self saveConfig];
}
- (void)applyLogicalSize:(int)sz {
    logicalSize_ = sz;
    engine_.SetPetSize(logicalSize_);
    [self saveConfig];
    [self syncVisualsForceAll:YES];
}
- (void)actSizeSmall:(id)sender  { (void)sender; [self applyLogicalSize:120]; }
- (void)actSizeMedium:(id)sender { (void)sender; [self applyLogicalSize:160]; }
- (void)actSizeLarge:(id)sender  { (void)sender; [self applyLogicalSize:210]; }

- (void)actEditQuotes:(id)sender {
    (void)sender;
    NSString* path = ResolveQuotesEditablePath();
    [[NSWorkspace sharedWorkspace] openURL:[NSURL fileURLWithPath:path]];
}
- (void)actReloadQuotes:(id)sender {
    (void)sender;
    NSString* path = ResolveQuotesReadPath();
    size_t n = (path.length > 0) ? engine_.Quotes().LoadFromUtf8File(std::string(path.UTF8String)) : 0;
    [self updateStatusTooltip];
    engine_.SetMuteBubbles(false);
    if (n > 0) {
        engine_.TriggerSpeakNow();
    }
    [self refreshAfterAction];
}
- (void)actToggleAutostart:(id)sender {
    (void)sender;
    SetAutoStartEnabledMac(!IsAutoStartEnabledMac());
}
- (void)actExit:(id)sender {
    (void)sender;
    [NSApp terminate:nil];
}

@end

int main(int argc, const char* argv[]) {
    (void)argc;
    (void)argv;

    // Single-instance advisory lock
    int lockFd = open("/tmp/nuonuo_pet_single_instance.lock", O_CREAT | O_RDWR, 0666);
    if (lockFd >= 0 && flock(lockFd, LOCK_EX | LOCK_NB) != 0) {
        close(lockFd);
        return 0;
    }

    @autoreleasepool {
        NSApplication* app = [NSApplication sharedApplication];
        // Accessory app: lives cleanly in Menu Bar + floating pet without cluttering Dock
        [app setActivationPolicy:NSApplicationActivationPolicyAccessory];
        NuonuoAppController* controller = [[NuonuoAppController alloc] init];
        app.delegate = controller;
        [app run];
    }

    if (lockFd >= 0) {
        flock(lockFd, LOCK_UN);
        close(lockFd);
    }
    return 0;
}
