#pragma once
// hud_window.hpp — Cửa sổ HUD Per-Pixel Alpha GDI+ (UpdateLayeredWindow) tối ưu P2 cho Game++ v4.0 (By NgNamm)
// - P2.2: Khởi tạo 1 lần và tái sử dụng toàn bộ tài nguyên GDI+ (Font, StringFormat, Brush, Pen, DIBSection, MemDC).
// - Dirty-check chặt: 0 syscall GDI/User32 khi nội dung chữ trên thanh HUD không đổi.

#include "common.hpp"
#include "telemetry_engine.hpp"
#include <objidl.h>
namespace Gdiplus {
    using std::min;
    using std::max;
}
#include <gdiplus.h>

namespace gpp {

class LayeredHudWindow {
public:
    LayeredHudWindow() = default;
    ~LayeredHudWindow() { destroy(); }

    bool create(HINSTANCE hInst) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = wnd_proc;
        wc.hInstance = hInst;
        wc.lpszClassName = L"GamePlusPlus_NativeHud_v4";
        RegisterClassExW(&wc);

        DWORD ex_style = WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST;
        hwnd_ = CreateWindowExW(ex_style, wc.lpszClassName, L"Game++ HUD",
                                WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, hInst, this);
        return hwnd_ != nullptr;
    }

    void destroy() {
        release_dib();
        measure_gfx_.reset();
        measure_bmp_.reset();
        sep_pen_.reset();
        border_off_pen_.reset();
        border_on_pen_.reset();
        lbl_brush_.reset();
        dot_off_brush_.reset();
        dot_on_brush_.reset();
        str_fmt_.reset();
        font_lbl_.reset();
        font_bold_.reset();
        font_fam_.reset();

        if (hwnd_) {
            DestroyWindow(hwnd_);
            hwnd_ = nullptr;
        }
    }

    void hide_temporarily(bool hide) {
        temp_hidden_ = hide;
        if (hwnd_ && hide && visible_) {
            ShowWindow(hwnd_, SW_HIDE);
            visible_ = false;
            last_sig_.clear();
        }
    }

    void invalidate() { last_sig_.clear(); }

    void render(const AppConfig& cfg, const TelemetrySnapshot& snap, bool filter_active) {
        if (!hwnd_ || temp_hidden_) return;

        bool should_show = (cfg.hud_mode == "always") ||
                           (cfg.hud_mode == "in_game" && snap.in_whitelisted_game);
        if (!should_show) {
            if (visible_) {
                ShowWindow(hwnd_, SW_HIDE);
                visible_ = false;
                last_sig_.clear();
            }
            return;
        }

        struct Segment {
            std::wstring label;
            std::wstring value;
            Gdiplus::Color val_color;
        };
        std::vector<Segment> segs;
        segs.reserve(9);

        const auto& hi = cfg.hud_items;
        if (hi.brand) {
            segs.push_back({L"", L"GAME++", Gdiplus::Color(255, 165, 180, 252)});
        }
        if (hi.fps) {
            Gdiplus::Color c = (snap.fps >= 120) ? Gdiplus::Color(255, 52, 211, 153)
                             : (snap.fps >= 60)  ? Gdiplus::Color(255, 251, 191, 36)
                                                 : Gdiplus::Color(255, 251, 113, 133);
            segs.push_back({L"FPS ", std::to_wstring(snap.fps), c});
        }
        if (hi.fps_low) {
            segs.push_back({L"1%L ", std::to_wstring(snap.fps_1p_low), Gdiplus::Color(255, 147, 197, 253)});
        }
        if (hi.frametime) {
            segs.push_back({L"", utf8_to_wide(fmt_float(snap.frametime_ms, 1)) + L"ms", Gdiplus::Color(255, 203, 213, 225)});
        }
        if (hi.gpu_temp && snap.gpu_temp > 0.0f) {
            Gdiplus::Color c = (snap.gpu_temp >= cfg.gpu_temp_limit_c) ? Gdiplus::Color(255, 251, 113, 133)
                             : (snap.gpu_temp >= cfg.gpu_temp_limit_c - 7.0f) ? Gdiplus::Color(255, 251, 191, 36)
                                                                              : Gdiplus::Color(255, 241, 245, 249);
            segs.push_back({L"GPU ", std::to_wstring(static_cast<int>(std::lround(snap.gpu_temp))) + L"°C", c});
        }
        if (hi.gpu_load) {
            segs.push_back({(hi.gpu_temp && snap.gpu_temp > 0.0f) ? L"" : L"GPU ",
                            std::to_wstring(static_cast<int>(std::lround(snap.gpu_load))) + L"%",
                            Gdiplus::Color(255, 196, 181, 253)});
        }
        if (hi.cpu_temp && snap.cpu_temp > 0.0f) {
            Gdiplus::Color c = (snap.cpu_temp >= cfg.cpu_temp_limit_c) ? Gdiplus::Color(255, 251, 113, 133)
                             : (snap.cpu_temp >= cfg.cpu_temp_limit_c - 8.0f) ? Gdiplus::Color(255, 251, 191, 36)
                                                                              : Gdiplus::Color(255, 241, 245, 249);
            segs.push_back({L"CPU ", std::to_wstring(static_cast<int>(std::lround(snap.cpu_temp))) + L"°C", c});
        }
        if (hi.cpu_load) {
            segs.push_back({(hi.cpu_temp && snap.cpu_temp > 0.0f) ? L"" : L"CPU ",
                            std::to_wstring(static_cast<int>(std::lround(snap.cpu_load))) + L"%",
                            Gdiplus::Color(255, 125, 211, 252)});
        }
        if (hi.ram) {
            segs.push_back({L"RAM ", utf8_to_wide(fmt_float(snap.ram_used_gb, 1)) + L"G", Gdiplus::Color(255, 203, 213, 225)});
        }
        if (segs.empty()) {
            segs.push_back({L"", L"GAME++", Gdiplus::Color(255, 165, 180, 252)});
        }

        int scr_w = GetSystemMetrics(SM_CXSCREEN);
        int scr_h = GetSystemMetrics(SM_CYSCREEN);

        std::wstring sig = utf8_to_wide(cfg.hud_position) + L"|" + std::to_wstring(static_cast<int>(cfg.hud_opacity * 100))
                         + (filter_active ? L"|1|" : L"|0|") + std::to_wstring(scr_w) + L"x" + std::to_wstring(scr_h) + L"|";
        for (const auto& s : segs) {
            sig += s.label;
            sig += s.value;
            sig.push_back(L';');
        }

        HWND cur_fg = GetForegroundWindow();
        if (visible_ && sig == last_sig_) {
            if (cur_fg != last_fg_hwnd_) {
                last_fg_hwnd_ = cur_fg;
                SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            }
            return;
        }
        last_sig_ = std::move(sig);
        last_fg_hwnd_ = cur_fg;

        ensure_gdiplus_resources();

        float total_w = 24.0f;
        std::vector<float> lbl_w(segs.size(), 0.0f);
        std::vector<float> val_w(segs.size(), 0.0f);

        for (size_t i = 0; i < segs.size(); ++i) {
            Gdiplus::RectF r1, r2;
            if (!segs[i].label.empty()) {
                measure_gfx_->MeasureString(segs[i].label.c_str(), -1, font_lbl_.get(), Gdiplus::PointF(0, 0), str_fmt_.get(), &r1);
                lbl_w[i] = std::ceil(r1.Width);
            }
            measure_gfx_->MeasureString(segs[i].value.c_str(), -1, font_bold_.get(), Gdiplus::PointF(0, 0), str_fmt_.get(), &r2);
            val_w[i] = std::ceil(r2.Width);
            total_w += lbl_w[i] + val_w[i];
            if (i + 1 < segs.size()) total_w += 15.0f;
        }
        total_w += 14.0f;

        int w = std::max(84, static_cast<int>(std::ceil(total_w)));
        constexpr int h = 30;

        ScreenDcRelease scr_dc(GetDC(nullptr));
        if (!ensure_dib_capacity(scr_dc.hdc, w, h)) return;

        // Xóa nhanh vùng bộ nhớ DIB thay vì gọi GDI+ Clear tốn kém
        std::memset(dib_bits_, 0, static_cast<size_t>(cap_w_) * static_cast<size_t>(cap_h_) * 4);

        {
            Gdiplus::Graphics g(mem_dc_);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);

            BYTE bg_a = static_cast<BYTE>(std::lround(clampf(cfg.hud_opacity, 0.40f, 1.0f) * 238.0f));
            Gdiplus::GraphicsPath path;
            constexpr float rad = 14.0f;
            float rf = static_cast<float>(w) - 1.5f;
            float bf = static_cast<float>(h) - 1.5f;
            path.AddArc(0.5f, 0.5f, rad * 2, rad * 2, 180.0f, 90.0f);
            path.AddArc(rf - rad * 2, 0.5f, rad * 2, rad * 2, 270.0f, 90.0f);
            path.AddArc(rf - rad * 2, bf - rad * 2, rad * 2, rad * 2, 0.0f, 90.0f);
            path.AddArc(0.5f, bf - rad * 2, rad * 2, rad * 2, 90.0f, 90.0f);
            path.CloseFigure();

            Gdiplus::SolidBrush bgBrush(Gdiplus::Color(bg_a, 11, 15, 25));
            g.FillPath(&bgBrush, &path);
            g.DrawPath(filter_active ? border_on_pen_.get() : border_off_pen_.get(), &path);
            g.FillEllipse(filter_active ? dot_on_brush_.get() : dot_off_brush_.get(), 10.0f, 11.0f, 7.5f, 7.5f);

            float x = 23.5f;
            for (size_t i = 0; i < segs.size(); ++i) {
                if (!segs[i].label.empty()) {
                    g.DrawString(segs[i].label.c_str(), -1, font_lbl_.get(), Gdiplus::PointF(x, 8.5f), str_fmt_.get(), lbl_brush_.get());
                    x += lbl_w[i];
                }
                Gdiplus::SolidBrush valBrush(segs[i].val_color);
                g.DrawString(segs[i].value.c_str(), -1, font_bold_.get(), Gdiplus::PointF(x, 7.5f), str_fmt_.get(), &valBrush);
                x += val_w[i];

                if (i + 1 < segs.size()) {
                    float sx = x + 7.5f;
                    g.DrawLine(sep_pen_.get(), sx, 8.0f, sx, 21.0f);
                    x += 15.0f;
                }
            }
        }

        int pos_x = (scr_w - w) / 2;
        int pos_y = 10;
        const std::string& p = cfg.hud_position;
        if (p == "top_left")          { pos_x = 14; pos_y = 10; }
        else if (p == "top_center")   { pos_x = (scr_w - w) / 2; pos_y = 10; }
        else if (p == "top_right")    { pos_x = scr_w - w - 14; pos_y = 10; }
        else if (p == "bottom_left")  { pos_x = 14; pos_y = scr_h - h - 52; }
        else if (p == "bottom_center"){ pos_x = (scr_w - w) / 2; pos_y = scr_h - h - 52; }
        else if (p == "bottom_right") { pos_x = scr_w - w - 14; pos_y = scr_h - h - 52; }

        POINT ptDst{pos_x, pos_y};
        SIZE szWnd{w, h};
        POINT ptSrc{0, 0};
        BLENDFUNCTION blend{};
        blend.BlendOp = AC_SRC_OVER;
        blend.SourceConstantAlpha = 255;
        blend.AlphaFormat = AC_SRC_ALPHA;

        UpdateLayeredWindow(hwnd_, scr_dc.hdc, &ptDst, &szWnd, mem_dc_, &ptSrc, 0, &blend, ULW_ALPHA);

        if (!visible_) {
            ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
            visible_ = true;
        }
        SetWindowPos(hwnd_, HWND_TOPMOST, pos_x, pos_y, w, h, SWP_NOACTIVATE);
    }

private:
    void ensure_gdiplus_resources() {
        if (font_bold_) return;
        font_fam_  = std::make_unique<Gdiplus::FontFamily>(L"Segoe UI");
        font_bold_ = std::make_unique<Gdiplus::Font>(font_fam_.get(), 12.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        font_lbl_  = std::make_unique<Gdiplus::Font>(font_fam_.get(), 11.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        str_fmt_   = std::make_unique<Gdiplus::StringFormat>(Gdiplus::StringFormat::GenericTypographic());
        str_fmt_->SetFormatFlags(str_fmt_->GetFormatFlags() | Gdiplus::StringFormatFlagsMeasureTrailingSpaces);

        dot_on_brush_  = std::make_unique<Gdiplus::SolidBrush>(Gdiplus::Color(255, 16, 185, 129));
        dot_off_brush_ = std::make_unique<Gdiplus::SolidBrush>(Gdiplus::Color(255, 129, 140, 248));
        lbl_brush_     = std::make_unique<Gdiplus::SolidBrush>(Gdiplus::Color(225, 148, 163, 184));
        border_on_pen_ = std::make_unique<Gdiplus::Pen>(Gdiplus::Color(115, 99, 102, 241), 1.0f);
        border_off_pen_= std::make_unique<Gdiplus::Pen>(Gdiplus::Color(70, 148, 163, 184), 1.0f);
        sep_pen_       = std::make_unique<Gdiplus::Pen>(Gdiplus::Color(55, 148, 163, 184), 1.0f);

        measure_bmp_ = std::make_unique<Gdiplus::Bitmap>(1, 1, PixelFormat32bppPARGB);
        measure_gfx_ = std::make_unique<Gdiplus::Graphics>(measure_bmp_.get());
        measure_gfx_->SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    }

    bool ensure_dib_capacity(HDC screen_dc, int req_w, int req_h) {
        if (mem_dc_ && dib_bm_ && dib_bits_ && req_w <= cap_w_ && req_h <= cap_h_) {
            return true;
        }
        release_dib();
        cap_w_ = std::max(req_w + 48, 320); // Cấp dư 48px để số chữ số FPS thay đổi không phải cấp phát lại DIB
        cap_h_ = req_h;

        mem_dc_ = CreateCompatibleDC(screen_dc);
        if (!mem_dc_) return false;

        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = cap_w_;
        bmi.bmiHeader.biHeight = -cap_h_;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        dib_bm_ = CreateDIBSection(screen_dc, &bmi, DIB_RGB_COLORS, &dib_bits_, nullptr, 0);
        if (!dib_bm_ || !dib_bits_) {
            release_dib();
            return false;
        }
        old_bm_ = SelectObject(mem_dc_, dib_bm_);
        return true;
    }

    void release_dib() {
        if (mem_dc_ && old_bm_) {
            SelectObject(mem_dc_, old_bm_);
            old_bm_ = nullptr;
        }
        if (dib_bm_) {
            DeleteObject(dib_bm_);
            dib_bm_ = nullptr;
        }
        if (mem_dc_) {
            DeleteDC(mem_dc_);
            mem_dc_ = nullptr;
        }
        dib_bits_ = nullptr;
        cap_w_ = 0;
        cap_h_ = 0;
    }

    static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == WM_NCHITTEST) return HTTRANSPARENT;
        if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    HWND hwnd_ = nullptr;
    HWND last_fg_hwnd_ = nullptr;
    bool visible_ = false;
    bool temp_hidden_ = false;
    std::wstring last_sig_;

    // Tài nguyên DIB & GDI+ được cache tái sử dụng xuyên suốt vòng đời
    HDC mem_dc_ = nullptr;
    HBITMAP dib_bm_ = nullptr;
    HGDIOBJ old_bm_ = nullptr;
    void* dib_bits_ = nullptr;
    int cap_w_ = 0;
    int cap_h_ = 0;

    std::unique_ptr<Gdiplus::FontFamily> font_fam_;
    std::unique_ptr<Gdiplus::Font> font_bold_;
    std::unique_ptr<Gdiplus::Font> font_lbl_;
    std::unique_ptr<Gdiplus::StringFormat> str_fmt_;
    std::unique_ptr<Gdiplus::SolidBrush> dot_on_brush_;
    std::unique_ptr<Gdiplus::SolidBrush> dot_off_brush_;
    std::unique_ptr<Gdiplus::SolidBrush> lbl_brush_;
    std::unique_ptr<Gdiplus::Pen> border_on_pen_;
    std::unique_ptr<Gdiplus::Pen> border_off_pen_;
    std::unique_ptr<Gdiplus::Pen> sep_pen_;
    std::unique_ptr<Gdiplus::Bitmap> measure_bmp_;
    std::unique_ptr<Gdiplus::Graphics> measure_gfx_;
};

// ---------------------------------------------------------------------------
// P3.2: Tâm ngắm tĩnh (Static Crosshair) vẽ trên lớp Layered GDI+ xuyên chuột
// - Tách cửa sổ nhỏ 64x64 tại tâm màn hình -> 0% CPU khi chơi game (chỉ vẽ lại khi cấu hình đổi).
// ---------------------------------------------------------------------------
class StaticCrosshairWindow {
public:
    StaticCrosshairWindow() = default;
    ~StaticCrosshairWindow() { destroy(); }

    bool create(HINSTANCE hInst) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = wnd_proc;
        wc.hInstance = hInst;
        wc.lpszClassName = L"GamePlusPlus_Crosshair_v4";
        RegisterClassExW(&wc);

        DWORD ex_style = WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST;
        hwnd_ = CreateWindowExW(ex_style, wc.lpszClassName, L"Game++ Crosshair",
                                WS_POPUP, 0, 0, 64, 64, nullptr, nullptr, hInst, this);
        return hwnd_ != nullptr;
    }

    void destroy() {
        if (hwnd_) {
            DestroyWindow(hwnd_);
            hwnd_ = nullptr;
        }
        visible_ = false;
        last_sig_.clear();
    }

    void invalidate() { last_sig_.clear(); }

    void render(const CrosshairConfig& xh, bool in_game) {
        if (!hwnd_) return;
        bool should_show = xh.enabled && (!xh.only_in_game || in_game);
        if (!should_show) {
            if (visible_) {
                ShowWindow(hwnd_, SW_HIDE);
                visible_ = false;
                last_sig_.clear();
            }
            return;
        }

        int scr_w = GetSystemMetrics(SM_CXSCREEN);
        int scr_h = GetSystemMetrics(SM_CYSCREEN);

        std::string sig = xh.style + "|" + xh.color_hex + "|" + fmt_int(xh.size) + "|" +
                          fmt_int(xh.thickness) + "|" + fmt_int(xh.gap) + "|" +
                          (xh.center_dot ? "1" : "0") + "|" + (xh.outline ? "1" : "0") + "|" +
                          fmt_int(scr_w) + "x" + fmt_int(scr_h);

        HWND cur_fg = GetForegroundWindow();
        if (visible_ && sig == last_sig_) {
            if (cur_fg != last_fg_hwnd_) {
                last_fg_hwnd_ = cur_fg;
                SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            }
            return;
        }
        last_sig_ = std::move(sig);
        last_fg_hwnd_ = cur_fg;

        constexpr int kCanvas = 64;
        ScreenDcRelease scr_dc(GetDC(nullptr));
        UniqueMemDc mem_dc(CreateCompatibleDC(scr_dc.hdc));
        if (!mem_dc) return;

        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = kCanvas;
        bmi.bmiHeader.biHeight = -kCanvas;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        void* bits = nullptr;
        UniqueGdiObj dib(CreateDIBSection(scr_dc.hdc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0));
        if (!dib || !bits) return;
        std::memset(bits, 0, kCanvas * kCanvas * 4);

        HGDIOBJ old_bm = SelectObject(mem_dc.get(), dib.get());

        auto hex_byte = [](char hi, char lo) -> BYTE {
            auto v = [](char c) -> int {
                if (c >= '0' && c <= '9') return c - '0';
                if (c >= 'A' && c <= 'F') return c - 'A' + 10;
                if (c >= 'a' && c <= 'f') return c - 'a' + 10;
                return 0;
            };
            return static_cast<BYTE>((v(hi) << 4) | v(lo));
        };
        std::string hex = sanitize_hex_color(xh.color_hex);
        Gdiplus::Color col(245, hex_byte(hex[1], hex[2]), hex_byte(hex[3], hex[4]), hex_byte(hex[5], hex[6]));
        Gdiplus::Color out_col(205, 4, 7, 14);

        {
            Gdiplus::Graphics g(mem_dc.get());
            g.SetSmoothingMode(Gdiplus::SmoothingModeNone);
            const int cx = kCanvas / 2;
            const int cy = kCanvas / 2;
            const int sz = std::max(2, std::min(24, xh.size));
            const int th = std::max(1, std::min(6, xh.thickness));
            const int gp = std::max(0, std::min(16, xh.gap));

            Gdiplus::SolidBrush fill_b(col);
            Gdiplus::SolidBrush out_b(out_col);

            auto draw_rect = [&](int x, int y, int w, int h) {
                if (xh.outline) g.FillRectangle(&out_b, x - 1, y - 1, w + 2, h + 2);
                g.FillRectangle(&fill_b, x, y, w, h);
            };

            if (xh.style == "dot") {
                int r = std::max(2, th + 1);
                draw_rect(cx - r / 2, cy - r / 2, r, r);
            } else if (xh.style == "circle_dot") {
                g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                int rad = std::max(5, sz);
                if (xh.outline) {
                    Gdiplus::Pen op(out_col, static_cast<float>(th + 2));
                    g.DrawEllipse(&op, cx - rad, cy - rad, rad * 2, rad * 2);
                }
                Gdiplus::Pen fp(col, static_cast<float>(th));
                g.DrawEllipse(&fp, cx - rad, cy - rad, rad * 2, rad * 2);
                if (xh.center_dot) {
                    int d = std::max(2, th);
                    draw_rect(cx - d / 2, cy - d / 2, d, d);
                }
            } else {
                // cross hoặc t_cross
                int half_t = th / 2;
                // Trái & Phải
                draw_rect(cx - gp - sz, cy - half_t, sz, th);
                draw_rect(cx + gp + 1,  cy - half_t, sz, th);
                // Dưới
                draw_rect(cx - half_t, cy + gp + 1, th, sz);
                // Trên (ẩn nếu là kiểu T-Cross)
                if (xh.style != "t_cross") {
                    draw_rect(cx - half_t, cy - gp - sz, th, sz);
                }
                if (xh.center_dot) {
                    int d = std::max(2, th);
                    draw_rect(cx - d / 2, cy - d / 2, d, d);
                }
            }
        }

        POINT ptDst{(scr_w - kCanvas) / 2, (scr_h - kCanvas) / 2};
        SIZE szWnd{kCanvas, kCanvas};
        POINT ptSrc{0, 0};
        BLENDFUNCTION blend{};
        blend.BlendOp = AC_SRC_OVER;
        blend.SourceConstantAlpha = 255;
        blend.AlphaFormat = AC_SRC_ALPHA;

        UpdateLayeredWindow(hwnd_, scr_dc.hdc, &ptDst, &szWnd, mem_dc.get(), &ptSrc, 0, &blend, ULW_ALPHA);
        SelectObject(mem_dc.get(), old_bm);

        if (!visible_) {
            ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
            visible_ = true;
        }
        SetWindowPos(hwnd_, HWND_TOPMOST, ptDst.x, ptDst.y, kCanvas, kCanvas, SWP_NOACTIVATE);
    }

private:
    static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == WM_NCHITTEST) return HTTRANSPARENT;
        if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    HWND hwnd_ = nullptr;
    HWND last_fg_hwnd_ = nullptr;
    bool visible_ = false;
    std::string last_sig_;
};

} // namespace gpp
