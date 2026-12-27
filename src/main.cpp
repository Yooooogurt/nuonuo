#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <mmsystem.h>
#include <objidl.h>
#include <gdiplus.h>
#include <d2d1.h>
#include <dwrite.h>
#include <shellapi.h>
#include <shlwapi.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "pet_state.h"
#include "quotes.h"
#include "resource.h"

namespace {

constexpr UINT WM_TRAYICON = WM_APP + 1;
constexpr UINT_PTR TIMER_TICK = 1;
constexpr wchar_t kPetClassName[] = L"NuonuoDesktopPetWindowClass";
constexpr wchar_t kBubbleClassName[] = L"NuonuoDesktopPetBubbleClass";
constexpr wchar_t kHairTieClassName[] = L"NuonuoDesktopPetHairTieClass";
constexpr wchar_t kFeederClassName[] = L"NuonuoDesktopPetFeederClass";
constexpr wchar_t kMutexName[] = L"Local\\NuonuoDesktopPet_SingleInstance_v1";
constexpr wchar_t kAutoStartValueName[] = L"NuonuoDesktopPet";
constexpr wchar_t kRunRegKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";

std::wstring Utf8ToWide(const std::string& utf8) {
    if (utf8.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), &out[0], needed);
    return out;
}

std::wstring GetExeDirectory() {
    wchar_t buf[MAX_PATH] = {};
    DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return L".";
    std::wstring path(buf, len);
    size_t slash = path.find_last_of(L"\\/");
    return (slash == std::wstring::npos) ? L"." : path.substr(0, slash);
}

std::wstring GetExeFullPath() {
    wchar_t buf[MAX_PATH] = {};
    DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return {};
    return std::wstring(buf, len);
}

void EnableDpiAwareness() {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        using SetDpiCtxFn = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
        void* raw = reinterpret_cast<void*>(
            GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
        auto fn = reinterpret_cast<SetDpiCtxFn>(raw);
        if (fn && fn(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) {
            return;
        }
    }
    SetProcessDPIAware();
}

float QueryWindowDpiScale(HWND hwnd) {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
        void* raw = reinterpret_cast<void*>(GetProcAddress(user32, "GetDpiForWindow"));
        auto fn = reinterpret_cast<GetDpiForWindowFn>(raw);
        if (fn && hwnd) {
            UINT dpi = fn(hwnd);
            if (dpi >= 96 && dpi <= 480) {
                return static_cast<float>(dpi) / 96.0f;
            }
        }
    }
    HDC dc = GetDC(nullptr);
    int dpi_x = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
    if (dc) ReleaseDC(nullptr, dc);
    return std::max(1.0f, static_cast<float>(dpi_x) / 96.0f);
}

float SpriteHeadTopRatio(nuonuo::SpriteId id) {
    if (id == nuonuo::SpriteId::FlopSleep) return 0.42f;
    if (id >= nuonuo::SpriteId::EatBowl1 && id <= nuonuo::SpriteId::EatBowl6) return 0.44f;
    if (id == nuonuo::SpriteId::StalkCrouch) return 0.36f;
    if (id == nuonuo::SpriteId::NibbleChaos) return 0.34f;
    if (id == nuonuo::SpriteId::PounceBite1 || id == nuonuo::SpriteId::PounceBite2) return 0.36f;
    if (id == nuonuo::SpriteId::SkidDrift) return 0.36f;
    if (id >= nuonuo::SpriteId::Run1 && id <= nuonuo::SpriteId::Run12) return 0.24f;
    if (id >= nuonuo::SpriteId::Walk1 && id <= nuonuo::SpriteId::Walk12) return 0.20f;
    return 0.10f;
}

nuonuo::WorkArea QueryPrimaryWorkArea() {
    RECT rc = {};
    if (!SystemParametersInfoW(SPI_GETWORKAREA, 0, &rc, 0)) {
        rc.left = 0;
        rc.top = 0;
        rc.right = GetSystemMetrics(SM_CXSCREEN);
        rc.bottom = GetSystemMetrics(SM_CYSCREEN);
    }
    return nuonuo::WorkArea{rc.left, rc.top, rc.right, rc.bottom};
}

nuonuo::WorkArea QueryWorkAreaForPoint(int x, int y) {
    POINT pt = {x, y};
    HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    if (mon && GetMonitorInfoW(mon, &mi)) {
        return nuonuo::WorkArea{mi.rcWork.left, mi.rcWork.top, mi.rcWork.right, mi.rcWork.bottom};
    }
    return QueryPrimaryWorkArea();
}

bool IsAutoStartEnabled() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunRegKey, 0, KEY_READ, &key) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0;
    DWORD size = 0;
    LONG res = RegQueryValueExW(key, kAutoStartValueName, nullptr, &type, nullptr, &size);
    RegCloseKey(key);
    return (res == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ) && size > sizeof(wchar_t));
}

void SetAutoStartEnabled(bool enable) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunRegKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
        return;
    }
    if (enable) {
        std::wstring cmd = L"\"" + GetExeFullPath() + L"\"";
        RegSetValueExW(
            key,
            kAutoStartValueName,
            0,
            REG_SZ,
            reinterpret_cast<const BYTE*>(cmd.c_str()),
            static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
    } else {
        RegDeleteValueW(key, kAutoStartValueName);
    }
    RegCloseKey(key);
}

HBITMAP CreateLayeredDib(int w, int h, void** bits_out = nullptr) {
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC screen = GetDC(nullptr);
    HBITMAP hbm = CreateDIBSection(screen, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screen);
    if (bits_out) *bits_out = bits;
    return hbm;
}

void AddRoundedRectPath(Gdiplus::GraphicsPath& path, float x, float y, float w, float h, float r) {
    float d = r * 2.0f;
    path.AddArc(x, y, d, d, 180.0f, 90.0f);
    path.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    path.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    path.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

// Draws a crisp hand-inked comic black braided hair tie loop!
void DrawComicHairTie(Gdiplus::Graphics& g, float cx, float cy, float rx, float ry, float stroke_w) {
    Gdiplus::Pen shadow_pen(Gdiplus::Color(70, 24, 20, 28), stroke_w + 1.0f);
    Gdiplus::Pen body_pen(Gdiplus::Color(255, 34, 30, 38), stroke_w);
    Gdiplus::Pen hi_pen(Gdiplus::Color(165, 108, 102, 124), std::max(1.2f, stroke_w * 0.28f));

    g.DrawEllipse(&shadow_pen, cx - rx, cy - ry + 2.0f, rx * 2.0f, ry * 2.0f);
    g.DrawEllipse(&body_pen, cx - rx, cy - ry, rx * 2.0f, ry * 2.0f);
    g.DrawEllipse(&hi_pen, cx - rx + 0.6f, cy - ry + 0.4f, rx * 2.0f - 1.2f, ry * 2.0f - 1.2f);
}

class SpriteCache {
public:
    ~SpriteCache() { ClearBaked(); }

    bool LoadOriginals(const std::wstring& assets_dir) {
        assets_dir_ = assets_dir;
        static const wchar_t* kFiles[static_cast<size_t>(nuonuo::SpriteId::Count)] = {
            L"idle_sit.png",
            L"idle_blink.png",
            L"grandpa_sit.png",
            L"flop_sleep.png",
            L"squish_pet.png",
            L"walk_1.png", L"walk_2.png", L"walk_3.png", L"walk_4.png", L"walk_5.png", L"walk_6.png",
            L"walk_7.png", L"walk_8.png", L"walk_9.png", L"walk_10.png", L"walk_11.png", L"walk_12.png",
            L"run_1.png", L"run_2.png", L"run_3.png", L"run_4.png", L"run_5.png", L"run_6.png",
            L"run_7.png", L"run_8.png", L"run_9.png", L"run_10.png", L"run_11.png", L"run_12.png",
            L"wall_kick.png",
            L"skid_drift.png",
            L"stalk_crouch.png",
            L"pounce_bite_1.png",
            L"pounce_bite_2.png",
            L"eat_bowl_1.png", L"eat_bowl_2.png", L"eat_bowl_3.png",
            L"eat_bowl_4.png", L"eat_bowl_5.png", L"eat_bowl_6.png",
            L"talk_absurd.png",
            L"grabbed_dangle.png",
            L"nibble_chaos.png",
        };
        size_t ok_count = 0;
        for (size_t i = 0; i < static_cast<size_t>(nuonuo::SpriteId::Count); ++i) {
            std::wstring full = assets_dir + L"\\" + kFiles[i];
            HANDLE fh = CreateFileW(full.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (fh == INVALID_HANDLE_VALUE) continue;
            DWORD sz = GetFileSize(fh, nullptr);
            if (sz > 0 && sz < 32 * 1024 * 1024) {
                std::vector<BYTE> buf(sz);
                DWORD read = 0;
                if (ReadFile(fh, buf.data(), sz, &read, nullptr) && read == sz) {
                    IStream* stream = SHCreateMemStream(buf.data(), read);
                    if (stream) {
                        auto bmp = std::make_unique<Gdiplus::Bitmap>(stream);
                        if (bmp && bmp->GetLastStatus() == Gdiplus::Ok) {
                            auto mem_bmp = std::unique_ptr<Gdiplus::Bitmap>(
                                bmp->Clone(0, 0, static_cast<INT>(bmp->GetWidth()), static_cast<INT>(bmp->GetHeight()), PixelFormat32bppPARGB));
                            if (mem_bmp && mem_bmp->GetLastStatus() == Gdiplus::Ok) {
                                originals_[i] = std::move(mem_bmp);
                                ++ok_count;
                            }
                        }
                        stream->Release();
                    }
                }
            }
            CloseHandle(fh);
        }
        return ok_count > 0;
    }

    void BakeForSize(int size_px) {
        if (baked_size_ == size_px && baked_right_[0] != nullptr) return;
        if (!originals_[0] && !assets_dir_.empty()) {
            LoadOriginals(assets_dir_);
        }
        ClearBaked();
        baked_size_ = size_px;

        for (size_t i = 0; i < static_cast<size_t>(nuonuo::SpriteId::Count); ++i) {
            Gdiplus::Bitmap* src = ResolveSource(i);
            baked_right_[i] = BakeSingle(src, size_px, false, &bits_right_[i]);
            baked_left_[i] = BakeSingle(src, size_px, true, &bits_left_[i]);
        }

        // Release full-size decoded originals right after baking so RAM stays ultra-low (~13 MB)!
        for (auto& o : originals_) o.reset();

        scratch_hbm_ = CreateLayeredDib(size_px, size_px, &scratch_bits_);
        if (scratch_hbm_ && scratch_bits_) {
            scratch_surface_ = std::make_unique<Gdiplus::Bitmap>(
                size_px, size_px, size_px * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(scratch_bits_));
        }
    }

    HBITMAP GetStatic(nuonuo::SpriteId id, bool facing_right) const {
        size_t idx = SafeIdx(id);
        return facing_right ? baked_right_[idx] : baked_left_[idx];
    }

    HBITMAP RenderSnapshot(const nuonuo::PetRenderSnapshot& snap) {
        bool identity_xform =
            std::abs(snap.scale_x - 1.0f) < 0.004f &&
            std::abs(snap.scale_y - 1.0f) < 0.004f &&
            std::abs(snap.tilt_deg) < 0.25f;
        bool no_blend = (snap.blend_alpha >= 0.999f || snap.prev_sprite == snap.sprite);
        bool no_overlays = (!snap.show_mouth_tie && snap.effect == nuonuo::EffectKind::None);

        if (identity_xform && no_blend && no_overlays) {
            return GetStatic(snap.sprite, snap.facing_right);
        }

        if (!scratch_hbm_ || !scratch_bits_ || !scratch_surface_) {
            return GetStatic(snap.sprite, snap.facing_right);
        }

        const int sz = baked_size_;
        std::memset(scratch_bits_, 0, static_cast<size_t>(sz) * static_cast<size_t>(sz) * 4);

        Gdiplus::Graphics g(scratch_surface_.get());
        g.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
        g.SetInterpolationMode(Gdiplus::InterpolationModeBilinear);
        g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);

        // Save state for body transform
        Gdiplus::GraphicsState saved = g.Save();
        float anchor_x = static_cast<float>(sz) * 0.5f;
        float anchor_y = static_cast<float>(sz) * 0.94f;
        g.TranslateTransform(anchor_x, anchor_y);
        if (std::abs(snap.tilt_deg) >= 0.25f) {
            g.RotateTransform(snap.tilt_deg);
        }
        g.ScaleTransform(snap.scale_x, snap.scale_y);
        g.TranslateTransform(-anchor_x, -anchor_y);

        auto draw_sprite_alpha = [&](nuonuo::SpriteId id, float alpha) {
            size_t idx = SafeIdx(id);
            void* src_bits = snap.facing_right ? bits_right_[idx] : bits_left_[idx];
            if (!src_bits) return;
            Gdiplus::Bitmap src_view(sz, sz, sz * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(src_bits));
            if (alpha >= 0.999f) {
                g.DrawImage(&src_view, 0, 0, sz, sz);
            } else {
                Gdiplus::ColorMatrix cm = {
                    1, 0, 0, 0, 0,
                    0, 1, 0, 0, 0,
                    0, 0, 1, 0, 0,
                    0, 0, 0, alpha, 0,
                    0, 0, 0, 0, 1
                };
                Gdiplus::ImageAttributes ia;
                ia.SetColorMatrix(&cm, Gdiplus::ColorMatrixFlagsDefault, Gdiplus::ColorAdjustTypeBitmap);
                g.DrawImage(
                    &src_view,
                    Gdiplus::Rect(0, 0, sz, sz),
                    0, 0, sz, sz,
                    Gdiplus::UnitPixel,
                    &ia);
            }
        };

        if (!no_blend) {
            float t = std::max(0.0f, std::min(1.0f, snap.blend_alpha));
            float smooth = t * t * (3.0f - 2.0f * t);
            draw_sprite_alpha(snap.prev_sprite, 1.0f - smooth);
            draw_sprite_alpha(snap.sprite, smooth);
        } else {
            draw_sprite_alpha(snap.sprite, 1.0f);
        }

        // Draw black braided hair tie clamped right inside Nuonuo's mouth & dangling cleanly below chin!
        if (snap.show_mouth_tie) {
            float mouth_x = snap.facing_right ? (sz * 0.879f) : (sz * 0.121f);
            float mouth_y = sz * 0.566f;
            float rx = sz * 0.044f;
            float ry = sz * 0.064f;
            float mx = mouth_x + (snap.facing_right ? (sz * 0.008f) : -(sz * 0.008f));
            float my = mouth_y + ry - sz * 0.006f;
            float sw = std::max(2.6f, sz * 0.022f);
            DrawComicHairTie(g, mx, my, rx, ry, sw);
        }

        g.Restore(saved);

        // Draw lightweight manga VFX (Explosive Hollow-Knight wall-kick burst + speed streaks / Skid-Drift dust!)
        if (snap.effect == nuonuo::EffectKind::WallKickBurst) {
            float p = std::max(0.0f, std::min(1.0f, snap.effect_phase));
            int alpha = static_cast<int>((1.0f - p) * 245.0f);
            if (alpha > 8) {
                // Burst sits right at the wall kick-off side with expanding shockwave + crisp speed streaks!
                float wx = snap.facing_right ? (sz * 0.06f) : (sz * 0.94f);
                float wy = sz * 0.56f;
                float dir = snap.facing_right ? 1.0f : -1.0f;
                float r0 = sz * (0.03f + p * 0.11f);
                float r1 = sz * (0.19f + p * 0.24f);

                Gdiplus::Pen outer_pen(Gdiplus::Color(static_cast<BYTE>(alpha), 58, 45, 39), std::max(3.2f, sz * 0.024f));
                Gdiplus::Pen inner_pen(Gdiplus::Color(static_cast<BYTE>(alpha), 255, 250, 224), std::max(1.8f, sz * 0.012f));
                outer_pen.SetStartCap(Gdiplus::LineCapRound);
                outer_pen.SetEndCap(Gdiplus::LineCapRound);
                inner_pen.SetStartCap(Gdiplus::LineCapRound);
                inner_pen.SetEndCap(Gdiplus::LineCapRound);

                const float angles[5] = {-0.80f, -0.38f, 0.0f, 0.38f, 0.80f};
                for (float a : angles) {
                    float x0 = wx + dir * std::cos(a) * r0;
                    float y0 = wy + std::sin(a) * r0;
                    float x1 = wx + dir * std::cos(a) * r1;
                    float y1 = wy + std::sin(a) * r1;
                    g.DrawLine(&outer_pen, x0, y0, x1, y1);
                    g.DrawLine(&inner_pen, x0, y0, x1, y1);
                }
            }
        } else if (snap.effect == nuonuo::EffectKind::SkidDust) {
            float p = std::max(0.0f, std::min(1.0f, snap.effect_phase));
            int alpha = static_cast<int>((1.0f - p) * 210.0f);
            if (alpha > 8) {
                float dir = snap.facing_right ? -1.0f : 1.0f; // Trailing behind sliding paws!
                float bx = snap.facing_right ? (sz * 0.24f) : (sz * 0.76f);
                float by = sz * 0.90f;
                Gdiplus::SolidBrush puff_fill(Gdiplus::Color(static_cast<BYTE>(alpha), 250, 246, 238));
                Gdiplus::Pen puff_ink(Gdiplus::Color(static_cast<BYTE>(alpha), 76, 64, 58), std::max(1.5f, sz * 0.010f));

                for (int k = 0; k < 3; ++k) {
                    float fk = static_cast<float>(k);
                    float px = bx + dir * (p * sz * 0.14f + fk * sz * 0.055f);
                    float py = by - p * sz * (0.04f + fk * 0.025f) - fk * sz * 0.015f;
                    float rad = sz * (0.032f + (1.0f - fk * 0.22f) * 0.024f * (0.5f + p * 0.6f));
                    g.FillEllipse(&puff_fill, px - rad, py - rad, rad * 2.0f, rad * 1.6f);
                    g.DrawEllipse(&puff_ink, px - rad, py - rad, rad * 2.0f, rad * 1.6f);
                }
            }
        }

        return scratch_hbm_;
    }

    int BakedSize() const { return baked_size_; }

private:
    static constexpr size_t kCount = static_cast<size_t>(nuonuo::SpriteId::Count);

    std::wstring assets_dir_;
    std::array<std::unique_ptr<Gdiplus::Bitmap>, kCount> originals_;
    std::array<HBITMAP, kCount> baked_right_ = {};
    std::array<HBITMAP, kCount> baked_left_ = {};
    std::array<void*, kCount> bits_right_ = {};
    std::array<void*, kCount> bits_left_ = {};

    HBITMAP scratch_hbm_ = nullptr;
    void* scratch_bits_ = nullptr;
    std::unique_ptr<Gdiplus::Bitmap> scratch_surface_;
    int baked_size_ = 0;

    static size_t SafeIdx(nuonuo::SpriteId id) {
        size_t idx = static_cast<size_t>(id);
        return (idx < kCount) ? idx : 0;
    }

    Gdiplus::Bitmap* ResolveSource(size_t i) const {
        if (originals_[i]) return originals_[i].get();
        return originals_[0].get();
    }

    void ClearBaked() {
        scratch_surface_.reset();
        if (scratch_hbm_) { DeleteObject(scratch_hbm_); scratch_hbm_ = nullptr; scratch_bits_ = nullptr; }
        for (size_t i = 0; i < kCount; ++i) {
            if (baked_right_[i]) { DeleteObject(baked_right_[i]); baked_right_[i] = nullptr; bits_right_[i] = nullptr; }
            if (baked_left_[i]) { DeleteObject(baked_left_[i]); baked_left_[i] = nullptr; bits_left_[i] = nullptr; }
        }
    }

    static HBITMAP BakeSingle(Gdiplus::Bitmap* src, int size_px, bool flip_x, void** out_bits) {
        void* bits = nullptr;
        HBITMAP hbm = CreateLayeredDib(size_px, size_px, &bits);
        if (out_bits) *out_bits = bits;
        if (!hbm || !bits) return nullptr;
        std::memset(bits, 0, static_cast<size_t>(size_px) * static_cast<size_t>(size_px) * 4);

        {
            Gdiplus::Bitmap surface(
                size_px, size_px, size_px * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(bits));
            Gdiplus::Graphics g(&surface);
            g.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
            g.SetCompositingQuality(Gdiplus::CompositingQualityHighQuality);
            g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
            g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
            g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

            if (src) {
                if (flip_x) {
                    g.TranslateTransform(static_cast<Gdiplus::REAL>(size_px), 0.0f);
                    g.ScaleTransform(-1.0f, 1.0f);
                }
                g.DrawImage(src, 0, 0, size_px, size_px);
            }
        }
        return hbm;
    }
};

// Interactive desktop black hair-tie prop window!
// Users can drag & flick-throw it with real physics, OR simply click it for a 1-click toss!
class HairTieWindow {
public:
    struct Callbacks {
        std::function<void()> on_begin_drag;
        std::function<void(int, int)> on_drag_to;
        std::function<void(double, double)> on_throw_vel;
        std::function<void()> on_click_toss;
    };

    ~HairTieWindow() {
        ClearDib();
        if (hwnd_) DestroyWindow(hwnd_);
        if (mem_dc_) DeleteDC(mem_dc_);
    }

    bool Create(HINSTANCE hinst, bool topmost, Callbacks cbs) {
        cbs_ = std::move(cbs);
        mem_dc_ = CreateCompatibleDC(nullptr);
        QueryPerformanceFrequency(&qpc_freq_);

        DWORD ex = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
        if (topmost) ex |= WS_EX_TOPMOST;
        hwnd_ = CreateWindowExW(
            ex,
            kHairTieClassName,
            L"",
            WS_POPUP,
            0, 0, 48, 48,
            nullptr, nullptr, hinst, this);
        return hwnd_ != nullptr;
    }

    void SetTopmost(bool topmost) {
        if (!hwnd_) return;
        SetWindowPos(hwnd_, topmost ? HWND_TOPMOST : HWND_NOTOPMOST,
                     0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }

    void Sync(const nuonuo::HairTieSnapshot& snap) {
        if (!hwnd_) return;
        if (!snap.visible) {
            if (visible_) {
                ShowWindow(hwnd_, SW_HIDE);
                visible_ = false;
            }
            return;
        }

        int sz = std::max(32, snap.size);
        bool shape_changed =
            (sz != dib_size_) ||
            !visible_ ||
            std::abs(snap.rot_deg - last_rot_) > 2.5f ||
            std::abs(snap.squash_x - last_sx_) > 0.01f ||
            std::abs(snap.squash_y - last_sy_) > 0.01f;

        if (shape_changed) {
            EnsureDib(sz);
            RenderTie(sz, snap.rot_deg, snap.squash_x, snap.squash_y);
            last_rot_ = snap.rot_deg;
            last_sx_ = snap.squash_x;
            last_sy_ = snap.squash_y;

            HGDIOBJ old = SelectObject(mem_dc_, dib_hbm_);
            POINT pt_dst = {snap.x, snap.y};
            SIZE wnd_sz = {sz, sz};
            POINT pt_src = {0, 0};
            BLENDFUNCTION blend = {};
            blend.BlendOp = AC_SRC_OVER;
            blend.SourceConstantAlpha = 255;
            blend.AlphaFormat = AC_SRC_ALPHA;
            HDC screen = GetDC(nullptr);
            UpdateLayeredWindow(hwnd_, screen, &pt_dst, &wnd_sz, mem_dc_, &pt_src, 0, &blend, ULW_ALPHA);
            ReleaseDC(nullptr, screen);
            SelectObject(mem_dc_, old);

            if (!visible_) {
                ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
                SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
                visible_ = true;
            }
        } else {
            POINT pt_dst = {snap.x, snap.y};
            UpdateLayeredWindow(hwnd_, nullptr, &pt_dst, nullptr, nullptr, nullptr, 0, nullptr, 0);
        }
    }

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        HairTieWindow* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            self = reinterpret_cast<HairTieWindow*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            self->hwnd_ = hwnd;
        } else {
            self = reinterpret_cast<HairTieWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        return self ? self->HandleMessage(msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
    }

private:
    HWND hwnd_ = nullptr;
    HDC mem_dc_ = nullptr;
    HBITMAP dib_hbm_ = nullptr;
    void* dib_bits_ = nullptr;
    int dib_size_ = 0;
    bool visible_ = false;
    float last_rot_ = 0.0f;
    float last_sx_ = 1.0f;
    float last_sy_ = 1.0f;
    Callbacks cbs_;

    // Drag & throw velocity tracking
    bool mouse_down_ = false;
    bool dragging_ = false;
    POINT start_pt_ = {};
    POINT grab_offset_ = {};
    POINT last_pt_ = {};
    LARGE_INTEGER qpc_freq_ = {};
    LARGE_INTEGER last_qpc_ = {};
    double smooth_vx_ = 0.0;
    double smooth_vy_ = 0.0;

    void ClearDib() {
        if (dib_hbm_) { DeleteObject(dib_hbm_); dib_hbm_ = nullptr; dib_bits_ = nullptr; dib_size_ = 0; }
    }

    void EnsureDib(int sz) {
        if (dib_size_ == sz && dib_hbm_) return;
        ClearDib();
        dib_hbm_ = CreateLayeredDib(sz, sz, &dib_bits_);
        dib_size_ = sz;
    }

    void RenderTie(int sz, float rot_deg, float sx, float sy) {
        if (!dib_bits_) return;
        std::memset(dib_bits_, 0, static_cast<size_t>(sz) * static_cast<size_t>(sz) * 4);
        Gdiplus::Bitmap surface(sz, sz, sz * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(dib_bits_));
        Gdiplus::Graphics g(&surface);
        g.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
        g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);

        // Subtle interactive clickable glow area (barely-visible soft halo so grabbing thin loop is effortless!)
        Gdiplus::SolidBrush hit_halo(Gdiplus::Color(22, 60, 120, 210));
        g.FillEllipse(&hit_halo, sz * 0.08f, sz * 0.14f, sz * 0.84f, sz * 0.72f);

        float cx = sz * 0.5f;
        float cy = sz * 0.52f;
        g.TranslateTransform(cx, cy);
        g.RotateTransform(rot_deg);
        g.ScaleTransform(sx, sy);
        g.TranslateTransform(-cx, -cy);

        DrawComicHairTie(g, cx, cy, sz * 0.34f, sz * 0.21f, std::max(4.0f, sz * 0.12f));
    }

    LRESULT HandleMessage(UINT msg, WPARAM wp, LPARAM lp) {
        switch (msg) {
            case WM_LBUTTONDOWN: {
                SetCapture(hwnd_);
                mouse_down_ = true;
                dragging_ = false;
                GetCursorPos(&start_pt_);
                last_pt_ = start_pt_;
                QueryPerformanceCounter(&last_qpc_);
                smooth_vx_ = 0.0;
                smooth_vy_ = 0.0;
                RECT rc = {};
                GetWindowRect(hwnd_, &rc);
                grab_offset_.x = start_pt_.x - rc.left;
                grab_offset_.y = start_pt_.y - rc.top;
                return 0;
            }
            case WM_MOUSEMOVE:
                if (mouse_down_) {
                    POINT cur = {};
                    GetCursorPos(&cur);
                    int dx0 = cur.x - start_pt_.x;
                    int dy0 = cur.y - start_pt_.y;
                    if (!dragging_ && (dx0 * dx0 + dy0 * dy0 >= 36)) {
                        dragging_ = true;
                        if (cbs_.on_begin_drag) cbs_.on_begin_drag();
                    }
                    if (dragging_) {
                        LARGE_INTEGER now = {};
                        QueryPerformanceCounter(&now);
                        double dt = (qpc_freq_.QuadPart > 0)
                            ? static_cast<double>(now.QuadPart - last_qpc_.QuadPart) / static_cast<double>(qpc_freq_.QuadPart)
                            : 0.016;
                        if (dt > 0.002) {
                            double inst_vx = static_cast<double>(cur.x - last_pt_.x) / dt;
                            double inst_vy = static_cast<double>(cur.y - last_pt_.y) / dt;
                            smooth_vx_ = smooth_vx_ * 0.45 + inst_vx * 0.55;
                            smooth_vy_ = smooth_vy_ * 0.45 + inst_vy * 0.55;
                            last_pt_ = cur;
                            last_qpc_ = now;
                        }
                        if (cbs_.on_drag_to) cbs_.on_drag_to(cur.x - grab_offset_.x, cur.y - grab_offset_.y);
                    }
                    return 0;
                }
                break;
            case WM_LBUTTONUP:
                if (mouse_down_) {
                    ReleaseCapture();
                    mouse_down_ = false;
                    if (dragging_) {
                        dragging_ = false;
                        // Check if mouse paused before release
                        LARGE_INTEGER now = {};
                        QueryPerformanceCounter(&now);
                        double idle_dt = (qpc_freq_.QuadPart > 0)
                            ? static_cast<double>(now.QuadPart - last_qpc_.QuadPart) / static_cast<double>(qpc_freq_.QuadPart)
                            : 0.0;
                        if (idle_dt > 0.14) {
                            smooth_vx_ = 0.0;
                            smooth_vy_ = 40.0;
                        }
                        if (cbs_.on_throw_vel) cbs_.on_throw_vel(smooth_vx_, smooth_vy_);
                    } else {
                        if (cbs_.on_click_toss) cbs_.on_click_toss();
                    }
                    return 0;
                }
                break;
            case WM_CAPTURECHANGED:
                if (mouse_down_ || dragging_) {
                    mouse_down_ = false;
                    if (dragging_) {
                        dragging_ = false;
                        if (cbs_.on_throw_vel) cbs_.on_throw_vel(0.0, 40.0);
                    }
                }
                return 0;
        }
        return DefWindowProcW(hwnd_, msg, wp, lp);
    }
};

// Interactive Homerunpet Real (霍曼 Real) automatic cat feeder prop window!
// Click to dispense kibble immediately; drag horizontally to reposition along taskbar; right-click for menu.
class FeederWindow {
public:
    struct Callbacks {
        std::function<void()> on_dispense_click;
        std::function<void()> on_begin_drag;
        std::function<void(int, int)> on_drag_to;
        std::function<void()> on_end_drag;
        std::function<void()> on_right_click;
    };

    ~FeederWindow() {
        ClearBaked();
        if (hwnd_) DestroyWindow(hwnd_);
        if (mem_dc_) DeleteDC(mem_dc_);
    }

    HWND Hwnd() const { return hwnd_; }

    bool Create(HINSTANCE hinst, bool topmost, const std::wstring& assets_dir, Callbacks cbs) {
        assets_dir_ = assets_dir;
        cbs_ = std::move(cbs);
        mem_dc_ = CreateCompatibleDC(nullptr);

        DWORD ex = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
        if (topmost) ex |= WS_EX_TOPMOST;
        hwnd_ = CreateWindowExW(
            ex,
            kFeederClassName,
            L"",
            WS_POPUP,
            0, 0, 156, 156,
            nullptr, nullptr, hinst, this);
        return hwnd_ != nullptr;
    }

    void SetTopmost(bool topmost, HWND pet_hwnd) {
        if (!hwnd_) return;
        HWND after = pet_hwnd ? pet_hwnd : (topmost ? HWND_TOPMOST : HWND_NOTOPMOST);
        SetWindowPos(hwnd_, after, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }

    void Sync(const nuonuo::FeederSnapshot& snap, HWND pet_hwnd) {
        if (!hwnd_) return;
        if (!snap.visible) {
            if (visible_) {
                ShowWindow(hwnd_, SW_HIDE);
                visible_ = false;
            }
            return;
        }

        int sz = std::max(72, snap.size);
        if (sz != baked_size_ || baked_left_[0] == nullptr) {
            BakeForSize(sz);
        }

        bool visual_changed = !visible_ || (snap.sprite != last_sprite_) ||
                              (snap.facing_left != last_facing_left_) || (sz != last_sz_);
        if (visual_changed) {
            size_t idx = std::min(static_cast<size_t>(snap.sprite), kCount - 1);
            HBITMAP hbm = snap.facing_left ? baked_left_[idx] : baked_right_[idx];
            if (hbm) {
                HGDIOBJ old = SelectObject(mem_dc_, hbm);
                POINT pt_dst = {snap.x, snap.y};
                SIZE wnd_sz = {sz, sz};
                POINT pt_src = {0, 0};
                BLENDFUNCTION blend = {};
                blend.BlendOp = AC_SRC_OVER;
                blend.SourceConstantAlpha = 255;
                blend.AlphaFormat = AC_SRC_ALPHA;
                HDC screen = GetDC(nullptr);
                UpdateLayeredWindow(hwnd_, screen, &pt_dst, &wnd_sz, mem_dc_, &pt_src, 0, &blend, ULW_ALPHA);
                ReleaseDC(nullptr, screen);
                SelectObject(mem_dc_, old);
            }
            last_sprite_ = snap.sprite;
            last_facing_left_ = snap.facing_left;
            last_sz_ = sz;

            if (!visible_) {
                ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
                visible_ = true;
            }
            // Keep Homerunpet Real feeder right BEHIND Nuonuo so her head buries cleanly into the ceramic bowl!
            if (pet_hwnd) {
                SetWindowPos(hwnd_, pet_hwnd, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            }
        } else {
            POINT pt_dst = {snap.x, snap.y};
            UpdateLayeredWindow(hwnd_, nullptr, &pt_dst, nullptr, nullptr, nullptr, 0, nullptr, 0);
        }
    }

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        FeederWindow* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            self = reinterpret_cast<FeederWindow*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            self->hwnd_ = hwnd;
        } else {
            self = reinterpret_cast<FeederWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        return self ? self->HandleMessage(msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
    }

private:
    static constexpr size_t kCount = static_cast<size_t>(nuonuo::FeederSpriteId::Count);

    HWND hwnd_ = nullptr;
    HDC mem_dc_ = nullptr;
    std::wstring assets_dir_;
    std::array<HBITMAP, kCount> baked_left_ = {};
    std::array<HBITMAP, kCount> baked_right_ = {};
    int baked_size_ = 0;

    bool visible_ = false;
    nuonuo::FeederSpriteId last_sprite_ = nuonuo::FeederSpriteId::Count;
    bool last_facing_left_ = true;
    int last_sz_ = 0;
    Callbacks cbs_;

    bool mouse_down_ = false;
    bool dragging_ = false;
    POINT start_pt_ = {};
    POINT grab_offset_ = {};

    void ClearBaked() {
        for (size_t i = 0; i < kCount; ++i) {
            if (baked_left_[i]) { DeleteObject(baked_left_[i]); baked_left_[i] = nullptr; }
            if (baked_right_[i]) { DeleteObject(baked_right_[i]); baked_right_[i] = nullptr; }
        }
        baked_size_ = 0;
    }

    static HBITMAP BakeOne(Gdiplus::Bitmap* src, int size_px, bool flip_x) {
        void* bits = nullptr;
        HBITMAP hbm = CreateLayeredDib(size_px, size_px, &bits);
        if (!hbm || !bits) return nullptr;
        std::memset(bits, 0, static_cast<size_t>(size_px) * static_cast<size_t>(size_px) * 4);
        Gdiplus::Bitmap surface(size_px, size_px, size_px * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(bits));
        Gdiplus::Graphics g(&surface);
        g.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
        g.SetCompositingQuality(Gdiplus::CompositingQualityHighQuality);
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
        if (src) {
            if (flip_x) {
                g.TranslateTransform(static_cast<Gdiplus::REAL>(size_px), 0.0f);
                g.ScaleTransform(-1.0f, 1.0f);
            }
            g.DrawImage(src, 0, 0, size_px, size_px);
        }
        return hbm;
    }

    void BakeForSize(int size_px) {
        ClearBaked();
        baked_size_ = size_px;
        static const wchar_t* kFiles[kCount] = {
            L"feeder_empty.png",
            L"feeder_dispense_1.png",
            L"feeder_dispense_2.png",
            L"feeder_full.png",
            L"feeder_half.png",
        };
        for (size_t i = 0; i < kCount; ++i) {
            std::wstring full = assets_dir_ + L"\\" + kFiles[i];
            HANDLE fh = CreateFileW(full.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (fh == INVALID_HANDLE_VALUE) continue;
            DWORD sz = GetFileSize(fh, nullptr);
            if (sz > 0 && sz < 16 * 1024 * 1024) {
                std::vector<BYTE> buf(sz);
                DWORD read = 0;
                if (ReadFile(fh, buf.data(), sz, &read, nullptr) && read == sz) {
                    IStream* stream = SHCreateMemStream(buf.data(), read);
                    if (stream) {
                        auto bmp = std::make_unique<Gdiplus::Bitmap>(stream);
                        if (bmp && bmp->GetLastStatus() == Gdiplus::Ok) {
                            baked_left_[i] = BakeOne(bmp.get(), size_px, false);
                            baked_right_[i] = BakeOne(bmp.get(), size_px, true);
                        }
                        stream->Release();
                    }
                }
            }
            CloseHandle(fh);
        }
    }

    LRESULT HandleMessage(UINT msg, WPARAM wp, LPARAM lp) {
        switch (msg) {
            case WM_LBUTTONDOWN: {
                SetCapture(hwnd_);
                mouse_down_ = true;
                dragging_ = false;
                GetCursorPos(&start_pt_);
                RECT rc = {};
                GetWindowRect(hwnd_, &rc);
                grab_offset_.x = start_pt_.x - rc.left;
                grab_offset_.y = start_pt_.y - rc.top;
                return 0;
            }
            case WM_MOUSEMOVE:
                if (mouse_down_) {
                    POINT cur = {};
                    GetCursorPos(&cur);
                    int dx0 = cur.x - start_pt_.x;
                    int dy0 = cur.y - start_pt_.y;
                    if (!dragging_ && (dx0 * dx0 + dy0 * dy0 >= 36)) {
                        dragging_ = true;
                        if (cbs_.on_begin_drag) cbs_.on_begin_drag();
                    }
                    if (dragging_ && cbs_.on_drag_to) {
                        cbs_.on_drag_to(cur.x - grab_offset_.x, cur.y - grab_offset_.y);
                    }
                    return 0;
                }
                break;
            case WM_LBUTTONUP:
                if (mouse_down_) {
                    ReleaseCapture();
                    mouse_down_ = false;
                    if (dragging_) {
                        dragging_ = false;
                        if (cbs_.on_end_drag) cbs_.on_end_drag();
                    } else if (cbs_.on_dispense_click) {
                        cbs_.on_dispense_click();
                    }
                    return 0;
                }
                break;
            case WM_CAPTURECHANGED:
                if (mouse_down_ || dragging_) {
                    mouse_down_ = false;
                    if (dragging_) {
                        dragging_ = false;
                        if (cbs_.on_end_drag) cbs_.on_end_drag();
                    }
                }
                return 0;
            case WM_RBUTTONUP:
                if (cbs_.on_right_click) cbs_.on_right_click();
                return 0;
        }
        return DefWindowProcW(hwnd_, msg, wp, lp);
    }
};

class BubbleWindow {
public:
    ~BubbleWindow() {
        if (d2d_brush_) { d2d_brush_->Release(); d2d_brush_ = nullptr; }
        if (d2d_rt_) { d2d_rt_->Release(); d2d_rt_ = nullptr; }
        if (dwrite_factory_) { dwrite_factory_->Release(); dwrite_factory_ = nullptr; }
        if (d2d_factory_) { d2d_factory_->Release(); d2d_factory_ = nullptr; }
        if (hwnd_) DestroyWindow(hwnd_);
    }

    bool Create(HINSTANCE hinst, bool topmost) {
        InitDirectWrite();
        DWORD ex = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE;
        if (topmost) ex |= WS_EX_TOPMOST;
        hwnd_ = CreateWindowExW(
            ex,
            kBubbleClassName,
            L"",
            WS_POPUP,
            0, 0, 10, 10,
            nullptr, nullptr, hinst, nullptr);
        return hwnd_ != nullptr;
    }

    void SetTopmost(bool topmost) {
        if (!hwnd_) return;
        SetWindowPos(
            hwnd_,
            topmost ? HWND_TOPMOST : HWND_NOTOPMOST,
            0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }

    void Hide() {
        if (hwnd_ && visible_) {
            ShowWindow(hwnd_, SW_HIDE);
            visible_ = false;
            last_text_.clear();
        }
    }

    void ShowOrUpdate(
        const std::string& utf8_text,
        int pet_x,
        int pet_y,
        int pet_size,
        float head_top_ratio,
        float dpi_scale,
        const nuonuo::WorkArea& area,
        bool force_redraw) {
        if (!hwnd_ || utf8_text.empty()) {
            Hide();
            return;
        }

        int head_y = pet_y + static_cast<int>(std::round(pet_size * head_top_ratio));

        bool text_changed = (utf8_text != last_text_) || (std::abs(dpi_scale - last_dpi_scale_) > 0.05f) || force_redraw || !visible_;
        if (text_changed) {
            MeasureAndRender(utf8_text, pet_x, pet_y, head_y, pet_size, dpi_scale, area);
            last_text_ = utf8_text;
            last_dpi_scale_ = dpi_scale;
            if (!visible_) {
                ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
                SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
                visible_ = true;
            }
        } else {
            int bx = 0, by = 0;
            bool flip_below = false;
            int tail_x = 0;
            ComputePlacement(pet_x, pet_y, head_y, pet_size, area, width_, height_, bx, by, flip_below, tail_x);
            if (flip_below != last_flip_below_ || std::abs(tail_x - last_tail_x_) > 18) {
                MeasureAndRender(utf8_text, pet_x, pet_y, head_y, pet_size, dpi_scale, area);
            } else {
                SetWindowPos(hwnd_, nullptr, bx, by, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
        }
    }

private:
    HWND hwnd_ = nullptr;
    bool visible_ = false;
    std::string last_text_;
    int width_ = 0;
    int height_ = 0;
    bool last_flip_below_ = false;
    int last_tail_x_ = 0;
    float last_dpi_scale_ = 1.0f;

    // Lightweight Direct2D software DC target + DirectWrite for crisp full-color Emoji (🍺🔥🐱...)!
    ID2D1Factory* d2d_factory_ = nullptr;
    IDWriteFactory* dwrite_factory_ = nullptr;
    ID2D1DCRenderTarget* d2d_rt_ = nullptr;
    ID2D1SolidColorBrush* d2d_brush_ = nullptr;

    void InitDirectWrite() {
        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &d2d_factory_)) || !d2d_factory_) {
            return;
        }
        if (FAILED(DWriteCreateFactory(
                DWRITE_FACTORY_TYPE_SHARED,
                __uuidof(IDWriteFactory),
                reinterpret_cast<IUnknown**>(&dwrite_factory_))) || !dwrite_factory_) {
            return;
        }
        D2D1_RENDER_TARGET_PROPERTIES props = {};
        props.type = D2D1_RENDER_TARGET_TYPE_SOFTWARE;
        props.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
        props.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
        props.dpiX = 96.0f;
        props.dpiY = 96.0f;
        if (SUCCEEDED(d2d_factory_->CreateDCRenderTarget(&props, &d2d_rt_)) && d2d_rt_) {
            d2d_rt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
            D2D1_COLOR_F ink = {44.0f / 255.0f, 35.0f / 255.0f, 31.0f / 255.0f, 1.0f};
            d2d_rt_->CreateSolidColorBrush(ink, &d2d_brush_);
        }
    }

    static void ComputePlacement(
        int pet_x,
        int pet_y,
        int head_y,
        int pet_size,
        const nuonuo::WorkArea& area,
        int bw,
        int bh,
        int& out_x,
        int& out_y,
        bool& out_flip_below,
        int& out_tail_x) {
        int pet_cx = pet_x + pet_size / 2;
        out_x = pet_cx - bw / 2;
        int min_x = area.left + 8;
        int max_x = std::max(min_x, area.right - bw - 8);
        out_x = std::max(min_x, std::min(max_x, out_x));

        int above_y = head_y - bh + 6;
        if (above_y >= area.top + 6) {
            out_y = above_y;
            out_flip_below = false;
        } else {
            out_y = std::min(area.bottom - bh - 6, pet_y + pet_size - 6);
            out_flip_below = true;
        }

        out_tail_x = std::max(28, std::min(bw - 28, pet_cx - out_x));
    }

    void MeasureAndRender(
        const std::string& utf8_text,
        int pet_x,
        int pet_y,
        int head_y,
        int pet_size,
        float dpi_scale,
        const nuonuo::WorkArea& area) {
        std::wstring text = Utf8ToWide(utf8_text);
        if (text.empty()) return;

        float s = std::max(1.0f, std::min(2.5f, dpi_scale));

        float max_text_w = 248.0f * s;
        float pad_x = 16.0f * s;
        float pad_y = 11.0f * s;
        float tail_h = 11.0f * s;
        float shadow_pad = 6.0f * s;

        // Measure via DirectWrite (handles multi-line wrapping & full-color emoji widths accurately!)
        IDWriteTextFormat* dw_fmt = nullptr;
        IDWriteTextLayout* dw_layout = nullptr;
        float measured_w = 0.0f;
        float measured_h = 0.0f;
        bool use_dwrite = (dwrite_factory_ && d2d_rt_ && d2d_brush_);
        if (use_dwrite) {
            if (SUCCEEDED(dwrite_factory_->CreateTextFormat(
                    L"Microsoft YaHei UI",
                    nullptr,
                    DWRITE_FONT_WEIGHT_BOLD,
                    DWRITE_FONT_STYLE_NORMAL,
                    DWRITE_FONT_STRETCH_NORMAL,
                    14.5f * s,
                    L"zh-CN",
                    &dw_fmt)) && dw_fmt) {
                dw_fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
                if (SUCCEEDED(dwrite_factory_->CreateTextLayout(
                        text.c_str(),
                        static_cast<UINT32>(text.size()),
                        dw_fmt,
                        max_text_w,
                        400.0f * s,
                        &dw_layout)) && dw_layout) {
                    DWRITE_TEXT_METRICS tm = {};
                    dw_layout->GetMetrics(&tm);
                    measured_w = std::max(tm.width, tm.widthIncludingTrailingWhitespace);
                    measured_h = tm.height;
                }
            }
            if (!dw_layout) use_dwrite = false;
        }

        Gdiplus::FontFamily family(L"Microsoft YaHei UI");
        Gdiplus::FontFamily fallback(L"SimHei");
        const Gdiplus::FontFamily& use_family =
            (family.GetLastStatus() == Gdiplus::Ok) ? family : fallback;
        Gdiplus::Font font(&use_family, 14.5f * s, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::StringFormat fmt;
        fmt.SetAlignment(Gdiplus::StringAlignmentNear);
        fmt.SetLineAlignment(Gdiplus::StringAlignmentNear);

        if (!use_dwrite) {
            Gdiplus::RectF measured;
            HDC tmp_dc = GetDC(nullptr);
            Gdiplus::Graphics mg(tmp_dc);
            mg.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
            Gdiplus::RectF layout(0, 0, max_text_w, 400.0f * s);
            mg.MeasureString(text.c_str(), static_cast<INT>(text.size()), &font, layout, &fmt, &measured);
            ReleaseDC(nullptr, tmp_dc);
            measured_w = measured.Width;
            measured_h = measured.Height;
        }

        float box_w = std::max(96.0f * s, std::ceil(measured_w) + pad_x * 2.0f);
        float box_h = std::max(38.0f * s, std::ceil(measured_h) + pad_y * 2.0f);

        int total_w = static_cast<int>(std::ceil(box_w + shadow_pad * 2.0f));
        int total_h = static_cast<int>(std::ceil(box_h + tail_h + shadow_pad * 2.0f));

        int bx = 0, by = 0, tail_x = 0;
        bool flip_below = false;
        ComputePlacement(pet_x, pet_y, head_y, pet_size, area, total_w, total_h, bx, by, flip_below, tail_x);

        width_ = total_w;
        height_ = total_h;
        last_flip_below_ = flip_below;
        last_tail_x_ = tail_x;

        void* bits = nullptr;
        HBITMAP hbm = CreateLayeredDib(total_w, total_h, &bits);
        if (!hbm || !bits) {
            if (dw_layout) dw_layout->Release();
            if (dw_fmt) dw_fmt->Release();
            return;
        }
        std::memset(bits, 0, static_cast<size_t>(total_w) * static_cast<size_t>(total_h) * 4);

        float box_x = shadow_pad - 1.0f;
        float box_y = flip_below ? (shadow_pad + tail_h - 1.0f) : (shadow_pad - 1.0f);

        {
            Gdiplus::Bitmap surface(
                total_w, total_h, total_w * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(bits));
            Gdiplus::Graphics g(&surface);
            g.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
            g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
            g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);

            float radius = 15.0f * s;

            {
                Gdiplus::GraphicsPath shadow_path;
                AddRoundedRectPath(shadow_path, box_x + 3.0f * s, box_y + 3.5f * s, box_w, box_h, radius);
                Gdiplus::SolidBrush shadow_brush(Gdiplus::Color(52, 42, 34, 28));
                g.FillPath(&shadow_brush, &shadow_path);
            }

            Gdiplus::GraphicsPath box_path;
            AddRoundedRectPath(box_path, box_x, box_y, box_w, box_h, radius);
            Gdiplus::SolidBrush fill_brush(Gdiplus::Color(250, 255, 252, 245));
            Gdiplus::Pen border_pen(Gdiplus::Color(255, 58, 45, 39), 2.4f * s);
            border_pen.SetLineJoin(Gdiplus::LineJoinRound);

            g.FillPath(&fill_brush, &box_path);
            g.DrawPath(&border_pen, &box_path);

            Gdiplus::PointF tail_pts[3];
            float tx = static_cast<float>(tail_x);
            if (!flip_below) {
                float base_y = box_y + box_h - 2.5f * s;
                tail_pts[0] = Gdiplus::PointF(tx - 8.5f * s, base_y);
                tail_pts[1] = Gdiplus::PointF(tx + 8.5f * s, base_y);
                tail_pts[2] = Gdiplus::PointF(tx, base_y + tail_h + 1.5f * s);
            } else {
                float base_y = box_y + 2.5f * s;
                tail_pts[0] = Gdiplus::PointF(tx - 8.5f * s, base_y);
                tail_pts[1] = Gdiplus::PointF(tx + 8.5f * s, base_y);
                tail_pts[2] = Gdiplus::PointF(tx, base_y - tail_h - 1.5f * s);
            }
            g.FillPolygon(&fill_brush, tail_pts, 3);
            g.DrawLine(&border_pen, tail_pts[0], tail_pts[2]);
            g.DrawLine(&border_pen, tail_pts[1], tail_pts[2]);

            Gdiplus::SolidBrush accent_brush(Gdiplus::Color(235, 74, 134, 214));
            g.FillEllipse(&accent_brush, box_x + 8.0f * s, box_y + 8.0f * s, 5.0f * s, 5.0f * s);

            if (!use_dwrite) {
                Gdiplus::SolidBrush text_brush(Gdiplus::Color(255, 44, 35, 31));
                Gdiplus::RectF text_rect(box_x + pad_x, box_y + pad_y, box_w - pad_x * 2.0f + 4.0f * s, box_h - pad_y * 2.0f + 4.0f * s);
                g.DrawString(text.c_str(), static_cast<INT>(text.size()), &font, text_rect, &fmt, &text_brush);
            }
        }

        HDC mem_dc = CreateCompatibleDC(nullptr);
        HGDIOBJ old = SelectObject(mem_dc, hbm);

        if (use_dwrite && dw_layout) {
            RECT rc_bind = {0, 0, total_w, total_h};
            if (SUCCEEDED(d2d_rt_->BindDC(mem_dc, &rc_bind))) {
                d2d_rt_->BeginDraw();
                D2D1_POINT_2F origin = {box_x + pad_x, box_y + pad_y};
                // 0x00000004 = D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT (full-color Windows 10/11 Emoji!)
                d2d_rt_->DrawTextLayout(origin, dw_layout, d2d_brush_, static_cast<D2D1_DRAW_TEXT_OPTIONS>(0x00000004));
                d2d_rt_->EndDraw();
            }
        }

        if (dw_layout) dw_layout->Release();
        if (dw_fmt) dw_fmt->Release();

        POINT pt_dst = {bx, by};
        SIZE sz = {total_w, total_h};
        POINT pt_src = {0, 0};
        BLENDFUNCTION blend = {};
        blend.BlendOp = AC_SRC_OVER;
        blend.SourceConstantAlpha = 255;
        blend.AlphaFormat = AC_SRC_ALPHA;

        HDC screen = GetDC(nullptr);
        UpdateLayeredWindow(hwnd_, screen, &pt_dst, &sz, mem_dc, &pt_src, 0, &blend, ULW_ALPHA);
        ReleaseDC(nullptr, screen);

        SelectObject(mem_dc, old);
        DeleteDC(mem_dc);
        DeleteObject(hbm);
    }
};

uint32_t MakeHighEntropySeed() {
    LARGE_INTEGER qpc = {};
    QueryPerformanceCounter(&qpc);
    uint64_t mix = static_cast<uint64_t>(qpc.QuadPart) ^
                   (static_cast<uint64_t>(GetTickCount64()) << 17) ^
                   (static_cast<uint64_t>(GetCurrentProcessId()) * 0x9E3779B97F4A7C15ULL);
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

class PetApp {
public:
    PetApp() : engine_(MakeHighEntropySeed()) {
        QueryPerformanceFrequency(&qpc_freq_);
        QueryPerformanceCounter(&qpc_last_);
    }

    ~PetApp() {
        SetHighResTimer(false);
        RemoveTrayIcon();
        if (mem_dc_) DeleteDC(mem_dc_);
        if (tray_icon_) DestroyIcon(tray_icon_);
    }

    bool Init(HINSTANCE hinst) {
        hinst_ = hinst;
        exe_dir_ = GetExeDirectory();
        quotes_path_ = exe_dir_ + L"\\quotes.txt";
        assets_dir_ = exe_dir_ + L"\\assets";
        config_path_ = exe_dir_ + L"\\config.ini";

        LoadConfig();
        engine_.Quotes().LoadFromWideFile(quotes_path_);

        sprites_.LoadOriginals(assets_dir_);
        engine_.SetWorkArea(QueryPrimaryWorkArea());
        dpi_scale_ = QueryWindowDpiScale(nullptr);
        engine_.SetPetSize(ScaledPetPx(logical_size_));
        sprites_.BakeForSize(engine_.PetSize());

        mem_dc_ = CreateCompatibleDC(nullptr);
        if (!mem_dc_) return false;

        WNDCLASSEXW wc_pet = {};
        wc_pet.cbSize = sizeof(wc_pet);
        wc_pet.style = CS_DBLCLKS;
        wc_pet.lpfnWndProc = PetWndProc;
        wc_pet.hInstance = hinst_;
        wc_pet.hCursor = LoadCursorW(nullptr, IDC_HAND);
        wc_pet.lpszClassName = kPetClassName;
        wc_pet.hIcon = LoadIconW(hinst_, MAKEINTRESOURCEW(IDI_APP_ICON));
        wc_pet.hIconSm = wc_pet.hIcon;
        if (!RegisterClassExW(&wc_pet)) return false;

        WNDCLASSEXW wc_bubble = {};
        wc_bubble.cbSize = sizeof(wc_bubble);
        wc_bubble.lpfnWndProc = DefWindowProcW;
        wc_bubble.hInstance = hinst_;
        wc_bubble.lpszClassName = kBubbleClassName;
        if (!RegisterClassExW(&wc_bubble)) return false;

        WNDCLASSEXW wc_tie = {};
        wc_tie.cbSize = sizeof(wc_tie);
        wc_tie.lpfnWndProc = HairTieWindow::WndProc;
        wc_tie.hInstance = hinst_;
        wc_tie.hCursor = LoadCursorW(nullptr, IDC_HAND);
        wc_tie.lpszClassName = kHairTieClassName;
        if (!RegisterClassExW(&wc_tie)) return false;

        WNDCLASSEXW wc_feeder = {};
        wc_feeder.cbSize = sizeof(wc_feeder);
        wc_feeder.lpfnWndProc = FeederWindow::WndProc;
        wc_feeder.hInstance = hinst_;
        wc_feeder.hCursor = LoadCursorW(nullptr, IDC_HAND);
        wc_feeder.lpszClassName = kFeederClassName;
        if (!RegisterClassExW(&wc_feeder)) return false;

        DWORD ex = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
        if (topmost_) ex |= WS_EX_TOPMOST;
        hwnd_ = CreateWindowExW(
            ex,
            kPetClassName,
            L"糯糯桌宠",
            WS_POPUP,
            0, 0, engine_.PetSize(), engine_.PetSize(),
            nullptr, nullptr, hinst_, this);
        if (!hwnd_) return false;

        if (!bubble_.Create(hinst_, topmost_)) return false;

        HairTieWindow::Callbacks tie_cbs;
        tie_cbs.on_begin_drag = [this]() {
            engine_.BeginDragHairTie();
            SyncVisuals(false);
            UpdateTimerInterval();
        };
        tie_cbs.on_drag_to = [this](int x, int y) {
            engine_.DragHairTieTo(x, y);
            SyncVisuals(false);
            UpdateTimerInterval();
        };
        tie_cbs.on_throw_vel = [this](double vx, double vy) {
            engine_.ReleaseHairTieWithVelocity(vx, vy);
            SyncVisuals(false);
            UpdateTimerInterval();
        };
        tie_cbs.on_click_toss = [this]() {
            engine_.ClickThrowHairTie();
            SyncVisuals(false);
            UpdateTimerInterval();
        };
        if (!hair_tie_.Create(hinst_, topmost_, std::move(tie_cbs))) return false;

        FeederWindow::Callbacks feeder_cbs;
        feeder_cbs.on_dispense_click = [this]() {
            engine_.TriggerFeederDispense();
            SyncVisuals(false);
            UpdateTimerInterval();
        };
        feeder_cbs.on_begin_drag = [this]() {
            engine_.BeginDragFeeder();
        };
        feeder_cbs.on_drag_to = [this](int x, int y) {
            engine_.DragFeederTo(x, y);
            SyncVisuals(false);
        };
        feeder_cbs.on_end_drag = [this]() {
            engine_.EndDragFeeder();
            SaveConfig();
            SyncVisuals(false);
        };
        feeder_cbs.on_right_click = [this]() {
            ShowContextMenu();
        };
        if (!feeder_.Create(hinst_, topmost_, assets_dir_, std::move(feeder_cbs))) return false;

        AddTrayIcon();

        engine_.InitSpawn();
        if (saved_feeder_x_ >= 0) {
            engine_.SetFeederPosX(saved_feeder_x_);
        }
        if (saved_endless_parkour_) {
            engine_.SetEndlessParkour(true);
        }
        SyncVisuals(true);
        ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
        SetWindowPos(hwnd_, topmost_ ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        feeder_.SetTopmost(topmost_, hwnd_);

        QueryPerformanceCounter(&qpc_last_);
        UpdateTimerInterval();
        return true;
    }

    int RunLoop() {
        MSG msg = {};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        return static_cast<int>(msg.wParam);
    }

private:
    HINSTANCE hinst_ = nullptr;
    HWND hwnd_ = nullptr;
    HDC mem_dc_ = nullptr;
    HICON tray_icon_ = nullptr;
    bool tray_added_ = false;

    std::wstring exe_dir_;
    std::wstring quotes_path_;
    std::wstring assets_dir_;
    std::wstring config_path_;

    nuonuo::PetEngine engine_;
    SpriteCache sprites_;
    BubbleWindow bubble_;
    HairTieWindow hair_tie_;
    FeederWindow feeder_;

    bool topmost_ = true;
    bool saved_endless_parkour_ = false;
    int saved_feeder_x_ = -1;
    float dpi_scale_ = 1.0f;
    int logical_size_ = 160;
    int active_timer_ms_ = 0;
    bool high_res_timer_active_ = false;
    LARGE_INTEGER qpc_freq_ = {};
    LARGE_INTEGER qpc_last_ = {};

    bool mouse_down_ = false;
    bool dragging_ = false;
    POINT drag_start_screen_ = {};
    POINT drag_offset_ = {};

    int ScaledPetPx(int logical_px) const {
        return std::max(96, std::min(340, static_cast<int>(std::round(logical_px * dpi_scale_))));
    }

    void SetHighResTimer(bool enable) {
        if (enable == high_res_timer_active_) return;
        if (enable) {
            timeBeginPeriod(4);
            high_res_timer_active_ = true;
        } else {
            timeEndPeriod(4);
            high_res_timer_active_ = false;
        }
    }

    void LoadConfig() {
        int roam = GetPrivateProfileIntW(L"Settings", L"RoamMode", 0, config_path_.c_str());
        if (roam == 1) engine_.SetRoamMode(nuonuo::RoamMode::FullScreen);
        else if (roam == 2) engine_.SetRoamMode(nuonuo::RoamMode::StayPut);
        else engine_.SetRoamMode(nuonuo::RoamMode::TaskbarOnly);

        saved_endless_parkour_ = (GetPrivateProfileIntW(L"Settings", L"EndlessParkour", 0, config_path_.c_str()) != 0);

        int sz = GetPrivateProfileIntW(L"Settings", L"LogicalSize", 160, config_path_.c_str());
        if (sz == 120 || sz == 160 || sz == 210) logical_size_ = sz;

        topmost_ = (GetPrivateProfileIntW(L"Settings", L"Topmost", 1, config_path_.c_str()) != 0);
        engine_.SetMuteBubbles(GetPrivateProfileIntW(L"Settings", L"MuteBubbles", 0, config_path_.c_str()) != 0);
        engine_.SetFeederEnabled(GetPrivateProfileIntW(L"Settings", L"ShowFeeder", 1, config_path_.c_str()) != 0);
        saved_feeder_x_ = GetPrivateProfileIntW(L"Settings", L"FeederPosX", -1, config_path_.c_str());
    }

    void SaveConfig() {
        int roam = static_cast<int>(engine_.GetRoamMode());
        WritePrivateProfileStringW(L"Settings", L"RoamMode", std::to_wstring(roam).c_str(), config_path_.c_str());
        WritePrivateProfileStringW(L"Settings", L"EndlessParkour", engine_.EndlessParkour() ? L"1" : L"0", config_path_.c_str());
        WritePrivateProfileStringW(L"Settings", L"LogicalSize", std::to_wstring(logical_size_).c_str(), config_path_.c_str());
        WritePrivateProfileStringW(L"Settings", L"Topmost", topmost_ ? L"1" : L"0", config_path_.c_str());
        WritePrivateProfileStringW(L"Settings", L"MuteBubbles", engine_.MuteBubbles() ? L"1" : L"0", config_path_.c_str());
        WritePrivateProfileStringW(L"Settings", L"ShowFeeder", engine_.FeederEnabled() ? L"1" : L"0", config_path_.c_str());
        WritePrivateProfileStringW(L"Settings", L"FeederPosX", std::to_wstring(engine_.FeederPosX()).c_str(), config_path_.c_str());
    }

    void AddTrayIcon() {
        tray_icon_ = static_cast<HICON>(LoadImageW(
            hinst_, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR));
        if (!tray_icon_) {
            tray_icon_ = LoadIconW(nullptr, IDI_APPLICATION);
        }

        NOTIFYICONDATAW nid = {};
        nid.cbSize = sizeof(nid);
        nid.hWnd = hwnd_;
        nid.uID = 1;
        nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
        nid.uCallbackMessage = WM_TRAYICON;
        nid.hIcon = tray_icon_;
        std::wstring tip = L"糯糯桌宠 (已加载 " + std::to_wstring(engine_.Quotes().TotalCount()) + L" 条语录) - 右键玩皮筋/跑酷";
        lstrcpynW(nid.szTip, tip.c_str(), ARRAYSIZE(nid.szTip));
        tray_added_ = Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
    }

    void UpdateTrayTooltip() {
        if (!tray_added_ || !hwnd_) return;
        NOTIFYICONDATAW nid = {};
        nid.cbSize = sizeof(nid);
        nid.hWnd = hwnd_;
        nid.uID = 1;
        nid.uFlags = NIF_TIP;
        std::wstring tip = L"糯糯桌宠 (已加载 " + std::to_wstring(engine_.Quotes().TotalCount()) + L" 条语录) - 右键玩皮筋/跑酷";
        lstrcpynW(nid.szTip, tip.c_str(), ARRAYSIZE(nid.szTip));
        Shell_NotifyIconW(NIM_MODIFY, &nid);
    }

    void RemoveTrayIcon() {
        if (!tray_added_ || !hwnd_) return;
        NOTIFYICONDATAW nid = {};
        nid.cbSize = sizeof(nid);
        nid.hWnd = hwnd_;
        nid.uID = 1;
        Shell_NotifyIconW(NIM_DELETE, &nid);
        tray_added_ = false;
    }

    void UpdateTimerInterval() {
        bool smooth = engine_.NeedsSmoothMotionTick();
        SetHighResTimer(smooth);
        int desired = engine_.RecommendedTickMs();
        if (desired != active_timer_ms_) {
            active_timer_ms_ = desired;
            SetTimer(hwnd_, TIMER_TICK, static_cast<UINT>(desired), nullptr);
        }
    }

    void SyncVisuals(bool force_all) {
        bool pos_dirty = engine_.ConsumeDirtyPos() || force_all;
        bool vis_dirty = engine_.ConsumeDirtyVisual() || force_all;
        bool bub_dirty = engine_.ConsumeDirtyBubble() || force_all;
        bool tie_dirty = engine_.ConsumeDirtyTie() || force_all;
        bool feeder_dirty = engine_.ConsumeDirtyFeeder() || force_all;

        if (!pos_dirty && !vis_dirty && !bub_dirty && !tie_dirty && !feeder_dirty) {
            return;
        }

        nuonuo::PetRenderSnapshot snap = engine_.Snapshot();
        int sz_px = engine_.PetSize();

        if (vis_dirty) {
            HBITMAP hbm = sprites_.RenderSnapshot(snap);
            if (hbm) {
                HGDIOBJ old = SelectObject(mem_dc_, hbm);
                POINT pt_dst = {snap.x, snap.y};
                SIZE sz = {sz_px, sz_px};
                POINT pt_src = {0, 0};
                BLENDFUNCTION blend = {};
                blend.BlendOp = AC_SRC_OVER;
                blend.SourceConstantAlpha = 255;
                blend.AlphaFormat = AC_SRC_ALPHA;

                HDC screen = GetDC(nullptr);
                UpdateLayeredWindow(hwnd_, screen, &pt_dst, &sz, mem_dc_, &pt_src, 0, &blend, ULW_ALPHA);
                ReleaseDC(nullptr, screen);
                SelectObject(mem_dc_, old);
            }
        } else if (pos_dirty) {
            POINT pt_dst = {snap.x, snap.y};
            UpdateLayeredWindow(hwnd_, nullptr, &pt_dst, nullptr, nullptr, nullptr, 0, nullptr, 0);
        }

        if (tie_dirty) {
            hair_tie_.Sync(engine_.HairTie());
        }
        if (feeder_dirty) {
            feeder_.Sync(engine_.Feeder(), hwnd_);
        }

        if (snap.bubble_visible) {
            if (bub_dirty || pos_dirty || vis_dirty) {
                bubble_.ShowOrUpdate(
                    snap.bubble_text,
                    snap.x,
                    snap.y,
                    sz_px,
                    SpriteHeadTopRatio(snap.sprite),
                    QueryWindowDpiScale(hwnd_),
                    QueryWorkAreaForPoint(snap.x + sz_px / 2, snap.y + sz_px / 2),
                    bub_dirty);
            }
        } else if (bub_dirty) {
            bubble_.Hide();
        }
    }

    void OnTick() {
        LARGE_INTEGER now = {};
        QueryPerformanceCounter(&now);
        double dt = (qpc_freq_.QuadPart > 0)
            ? static_cast<double>(now.QuadPart - qpc_last_.QuadPart) / static_cast<double>(qpc_freq_.QuadPart)
            : 0.016;
        qpc_last_ = now;

        if (engine_.Update(dt)) {
            SyncVisuals(false);
        }
        UpdateTimerInterval();
    }

    void ApplySize(int new_logical_size) {
        logical_size_ = new_logical_size;
        dpi_scale_ = QueryWindowDpiScale(hwnd_);
        engine_.SetPetSize(ScaledPetPx(logical_size_));
        sprites_.BakeForSize(engine_.PetSize());
        SaveConfig();
        SyncVisuals(true);
    }

    void ApplyTopmost(bool enable) {
        topmost_ = enable;
        SetWindowPos(
            hwnd_,
            topmost_ ? HWND_TOPMOST : HWND_NOTOPMOST,
            0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        bubble_.SetTopmost(topmost_);
        hair_tie_.SetTopmost(topmost_);
        feeder_.SetTopmost(topmost_, hwnd_);
        SaveConfig();
    }

    void ShowContextMenu() {
        HMENU menu = CreatePopupMenu();
        if (!menu) return;

        AppendMenuW(menu, MF_STRING, IDM_SPEAK_NOW, L"💬 来一句抽象话");
        AppendMenuW(menu, MF_STRING, IDM_FEEDER_DISPENSE, L"🥣 霍曼Real喂食器出粮！");
        AppendMenuW(menu, MF_STRING, IDM_THROW_TIE, L"➰ 扔一根皮筋逗糯糯");
        AppendMenuW(menu, MF_STRING, IDM_SOLO_HUNT, L"🎯 看糯糯独自伏击捕猎皮筋");
        AppendMenuW(menu, MF_STRING, IDM_STORY_BEG, L"🍖 触发讨食撒娇剧情");
        AppendMenuW(menu, MF_STRING, IDM_ZOOMIES, L"⚡ 触发跑酷（爬墙跳+漂移）");
        AppendMenuW(menu, MF_STRING, IDM_GRANDPA_SIT, L"🧘 大叔坐沉思");
        AppendMenuW(menu, MF_STRING, IDM_SLEEP, L"💤 瘫倒睡大觉");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

        nuonuo::RoamMode rm = engine_.GetRoamMode();
        AppendMenuW(menu, MF_STRING | (rm == nuonuo::RoamMode::TaskbarOnly ? MF_CHECKED : 0),
                    IDM_ROAM_TASKBAR, L"▬ 贴任务栏左右跑");
        AppendMenuW(menu, MF_STRING | (rm == nuonuo::RoamMode::FullScreen ? MF_CHECKED : 0),
                    IDM_ROAM_FULLSCREEN, L"🖥️ 全屏幕自由瞎跑");
        AppendMenuW(menu, MF_STRING | (rm == nuonuo::RoamMode::StayPut ? MF_CHECKED : 0),
                    IDM_ROAM_STAYPUT, L"📍 留在原地（暂不乱跑）");
        AppendMenuW(menu, MF_STRING | (engine_.EndlessParkour() ? MF_CHECKED : 0),
                    IDM_ENDLESS_PARKOUR, L"🔥 一直跑酷（持续爬墙跳）");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

        AppendMenuW(menu, MF_STRING | (engine_.FeederEnabled() ? MF_CHECKED : 0), IDM_TOGGLE_FEEDER, L"🏠 显示霍曼Real喂食器");
        AppendMenuW(menu, MF_STRING | (engine_.MuteBubbles() ? MF_CHECKED : 0), IDM_MUTE_BUBBLES, L"🔇 静音气泡");
        AppendMenuW(menu, MF_STRING | (topmost_ ? MF_CHECKED : 0), IDM_TOPMOST, L"📌 始终置顶");

        HMENU size_menu = CreatePopupMenu();
        AppendMenuW(size_menu, MF_STRING | (logical_size_ == 120 ? MF_CHECKED : 0), IDM_SIZE_SMALL, L"小巧");
        AppendMenuW(size_menu, MF_STRING | (logical_size_ == 160 ? MF_CHECKED : 0), IDM_SIZE_MEDIUM, L"标准（推荐）");
        AppendMenuW(size_menu, MF_STRING | (logical_size_ == 210 ? MF_CHECKED : 0), IDM_SIZE_LARGE, L"大只糯糯");
        AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(size_menu), L"🔍 调整大小");

        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, IDM_EDIT_QUOTES, L"📝 编辑抽象话语录 (quotes.txt)");
        AppendMenuW(menu, MF_STRING, IDM_RELOAD_QUOTES, L"🔄 重载语录");
        AppendMenuW(menu, MF_STRING | (IsAutoStartEnabled() ? MF_CHECKED : 0), IDM_AUTOSTART, L"🚀 开机自动启动");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, IDM_EXIT, L"❌ 退出糯糯");

        POINT pt = {};
        GetCursorPos(&pt);
        SetForegroundWindow(hwnd_);
        TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN | TPM_LEFTALIGN, pt.x, pt.y, 0, hwnd_, nullptr);
        PostMessageW(hwnd_, WM_NULL, 0, 0);
        DestroyMenu(menu);
    }

    void OnCommand(WORD id) {
        switch (id) {
            case IDM_SPEAK_NOW:
                engine_.SetMuteBubbles(false);
                engine_.TriggerSpeakNow();
                break;
            case IDM_FEEDER_DISPENSE:
                engine_.TriggerFeederDispense();
                SaveConfig();
                break;
            case IDM_TOGGLE_FEEDER:
                engine_.SetFeederEnabled(!engine_.FeederEnabled());
                SaveConfig();
                break;
            case IDM_THROW_TIE:
                engine_.TriggerThrowHairTieNow();
                SaveConfig();
                break;
            case IDM_SOLO_HUNT:
                engine_.TriggerSoloHuntStory();
                SaveConfig();
                break;
            case IDM_STORY_BEG:
                engine_.TriggerBeggingStory();
                SaveConfig();
                break;
            case IDM_ZOOMIES:
                engine_.TriggerZoomies();
                break;
            case IDM_GRANDPA_SIT:
                engine_.TriggerGrandpaSit();
                SaveConfig();
                break;
            case IDM_SLEEP:
                engine_.TriggerSleep();
                SaveConfig();
                break;
            case IDM_ROAM_TASKBAR:
                engine_.SetRoamMode(nuonuo::RoamMode::TaskbarOnly);
                SaveConfig();
                break;
            case IDM_ROAM_FULLSCREEN:
                engine_.SetRoamMode(nuonuo::RoamMode::FullScreen);
                SaveConfig();
                break;
            case IDM_ROAM_STAYPUT:
                engine_.SetRoamMode(nuonuo::RoamMode::StayPut);
                SaveConfig();
                break;
            case IDM_ENDLESS_PARKOUR:
                engine_.SetEndlessParkour(!engine_.EndlessParkour());
                SaveConfig();
                break;
            case IDM_MUTE_BUBBLES:
                engine_.SetMuteBubbles(!engine_.MuteBubbles());
                SaveConfig();
                break;
            case IDM_TOPMOST:
                ApplyTopmost(!topmost_);
                return;
            case IDM_SIZE_SMALL:
                ApplySize(120);
                return;
            case IDM_SIZE_MEDIUM:
                ApplySize(160);
                return;
            case IDM_SIZE_LARGE:
                ApplySize(210);
                return;
            case IDM_EDIT_QUOTES:
                ShellExecuteW(nullptr, L"open", quotes_path_.c_str(), nullptr, exe_dir_.c_str(), SW_SHOWNORMAL);
                return;
            case IDM_RELOAD_QUOTES: {
                size_t n = engine_.Quotes().LoadFromWideFile(quotes_path_);
                UpdateTrayTooltip();
                engine_.SetMuteBubbles(false);
                if (n > 0) {
                    engine_.TriggerSpeakNow();
                }
                break;
            }
            case IDM_AUTOSTART:
                SetAutoStartEnabled(!IsAutoStartEnabled());
                return;
            case IDM_EXIT:
                DestroyWindow(hwnd_);
                return;
            default:
                return;
        }
        SyncVisuals(false);
        UpdateTimerInterval();
    }

    LRESULT HandleMessage(UINT msg, WPARAM wp, LPARAM lp) {
        switch (msg) {
            case WM_TIMER:
                if (wp == TIMER_TICK) {
                    OnTick();
                    return 0;
                }
                break;

            case WM_LBUTTONDOWN: {
                SetCapture(hwnd_);
                mouse_down_ = true;
                dragging_ = false;
                GetCursorPos(&drag_start_screen_);
                nuonuo::PetRenderSnapshot snap = engine_.Snapshot();
                drag_offset_.x = drag_start_screen_.x - snap.x;
                drag_offset_.y = drag_start_screen_.y - snap.y;
                return 0;
            }

            case WM_MOUSEMOVE:
                if (mouse_down_) {
                    POINT cur = {};
                    GetCursorPos(&cur);
                    int dx = cur.x - drag_start_screen_.x;
                    int dy = cur.y - drag_start_screen_.y;
                    if (!dragging_ && (dx * dx + dy * dy >= 36)) {
                        dragging_ = true;
                        engine_.BeginDrag();
                    }
                    if (dragging_) {
                        engine_.SetWorkArea(QueryWorkAreaForPoint(cur.x, cur.y));
                        engine_.DragTo(cur.x - drag_offset_.x, cur.y - drag_offset_.y);
                        SyncVisuals(false);
                        UpdateTimerInterval();
                    }
                    return 0;
                }
                break;

            case WM_LBUTTONUP:
                if (mouse_down_) {
                    ReleaseCapture();
                    mouse_down_ = false;
                    if (dragging_) {
                        dragging_ = false;
                        engine_.EndDrag();
                    } else {
                        engine_.OnPetClicked();
                    }
                    SyncVisuals(false);
                    UpdateTimerInterval();
                    return 0;
                }
                break;

            case WM_CAPTURECHANGED:
                if (mouse_down_ || dragging_) {
                    mouse_down_ = false;
                    if (dragging_) {
                        dragging_ = false;
                        engine_.EndDrag();
                        SyncVisuals(false);
                        UpdateTimerInterval();
                    }
                }
                return 0;

            case WM_LBUTTONDBLCLK:
                engine_.OnDoubleClicked();
                SyncVisuals(false);
                UpdateTimerInterval();
                return 0;

            case WM_RBUTTONUP:
                ShowContextMenu();
                return 0;

            case WM_TRAYICON:
                if (lp == WM_RBUTTONUP || lp == WM_CONTEXTMENU) {
                    ShowContextMenu();
                } else if (lp == WM_LBUTTONUP) {
                    engine_.SetMuteBubbles(false);
                    engine_.TriggerSpeakNow();
                    SyncVisuals(false);
                    UpdateTimerInterval();
                }
                return 0;

            case WM_COMMAND:
                OnCommand(LOWORD(wp));
                return 0;

            case WM_DISPLAYCHANGE:
            case WM_SETTINGCHANGE:
                engine_.SetWorkArea(QueryPrimaryWorkArea());
                SyncVisuals(true);
                return 0;

            case WM_DESTROY:
                SetHighResTimer(false);
                KillTimer(hwnd_, TIMER_TICK);
                RemoveTrayIcon();
                PostQuitMessage(0);
                return 0;
        }
        return DefWindowProcW(hwnd_, msg, wp, lp);
    }

    static LRESULT CALLBACK PetWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        PetApp* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            self = reinterpret_cast<PetApp*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            self->hwnd_ = hwnd;
        } else {
            self = reinterpret_cast<PetApp*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        return self ? self->HandleMessage(msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
    }
};

} // namespace

int WINAPI wWinMain(HINSTANCE hinst, HINSTANCE, PWSTR, int) {
    EnableDpiAwareness();
    HRESULT co_hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    HANDLE mutex = CreateMutexW(nullptr, TRUE, kMutexName);
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(mutex);
        if (SUCCEEDED(co_hr)) CoUninitialize();
        return 0;
    }

    Gdiplus::GdiplusStartupInput gdip_in;
    ULONG_PTR gdip_token = 0;
    if (Gdiplus::GdiplusStartup(&gdip_token, &gdip_in, nullptr) != Gdiplus::Ok) {
        if (mutex) CloseHandle(mutex);
        if (SUCCEEDED(co_hr)) CoUninitialize();
        return 1;
    }

    int exit_code = 0;
    {
        PetApp app;
        if (app.Init(hinst)) {
            exit_code = app.RunLoop();
        } else {
            exit_code = 2;
        }
    }

    Gdiplus::GdiplusShutdown(gdip_token);
    if (mutex) CloseHandle(mutex);
    if (SUCCEEDED(co_hr)) CoUninitialize();
    return exit_code;
}
