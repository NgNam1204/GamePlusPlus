#pragma once
// hud_window.hpp — Cửa sổ HUD Per-Pixel Alpha GDI+ (UpdateLayeredWindow) xuyên chuột 100% cho Game++ v4.0 (By NgNamm)
// Khắc phục triệt để viền răng cưa của color-key cũ, không chiếm tiêu điểm bàn phím/chuột, tiêu thụ 0% CPU khi số liệu đứng yên.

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
        hinst_ = hInst;
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = wnd_proc;
        wc.hInstance = hInst;
        wc.lpszClassName = L"GamePlusPlus_NativeHud_v4";
        RegisterClassExW(&wc);

        DWORD ex_style = WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST;
        hwnd_ = CreateWindowExW(
            ex_style, wc.lpszClassName, L"Game++ HUD",
            WS_POPUP, 0, 0, 10, 10,
            nullptr, nullptr, hInst, this
        );
        return hwnd_ != nullptr;
    }

    void destroy() {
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

    void render(const AppConfig& cfg, const TelemetrySnapshot& snap, bool filter_active) {
        if (!hwnd_ || temp_hidden_) return;

        bool should_show = false;
        if (cfg.hud_mode == "always") should_show = true;
        else if (cfg.hud_mode == "in_game") should_show = snap.in_whitelisted_game;

        if (!should_show) {
            if (visible_) {
                ShowWindow(hwnd_, SW_HIDE);
                visible_ = false;
                last_sig_.clear();
            }
            return;
        }

        // Xây dựng danh sách các cụm thông số cần vẽ
        struct Segment {
            std::wstring label;
            std::wstring value;
            Gdiplus::Color val_color;
            bool is_brand = false;
        };
        std::vector<Segment> segs;
        segs.reserve(9);

        const auto& hi = cfg.hud_items;
        if (hi.brand) {
            segs.push_back({L"", L"GAME++", Gdiplus::Color(255, 165, 180, 252), true});
        }
        if (hi.fps) {
            Gdiplus::Color c = (snap.fps >= 120) ? Gdiplus::Color(255, 52, 211, 153)
                             : (snap.fps >= 60)  ? Gdiplus::Color(255, 251, 191, 36)
                                                 : Gdiplus::Color(255, 251, 113, 133);
            wchar_t b[32];
            std::swprintf(b, 32, L"%d", snap.fps);
            segs.push_back({L"FPS ", b, c, false});
        }
        if (hi.fps_low) {
            wchar_t b[32];
            std::swprintf(b, 32, L"%d", snap.fps_1p_low);
            segs.push_back({L"1%L ", b, Gdiplus::Color(255, 147, 197, 253), false});
        }
        if (hi.frametime) {
            wchar_t b[32];
            std::swprintf(b, 32, L"%.1fms", snap.frametime_ms);
            segs.push_back({L"", b, Gdiplus::Color(255, 203, 213, 225), false});
        }
        if (hi.gpu_temp && snap.gpu_temp > 0.0f) {
            Gdiplus::Color c = (snap.gpu_temp >= cfg.gpu_temp_limit_c) ? Gdiplus::Color(255, 251, 113, 133)
                             : (snap.gpu_temp >= cfg.gpu_temp_limit_c - 7.0f) ? Gdiplus::Color(255, 251, 191, 36)
                                                                              : Gdiplus::Color(255, 241, 245, 249);
            wchar_t b[32];
            std::swprintf(b, 32, L"%.0f°C", snap.gpu_temp);
            segs.push_back({L"GPU ", b, c, false});
        }
        if (hi.gpu_load) {
            wchar_t b[32];
            std::swprintf(b, 32, L"%.0f%%", snap.gpu_load);
            segs.push_back({hi.gpu_temp && snap.gpu_temp > 0.0f ? L"" : L"GPU ", b, Gdiplus::Color(255, 196, 181, 253), false});
        }
        if (hi.cpu_temp && snap.cpu_temp > 0.0f) {
            Gdiplus::Color c = (snap.cpu_temp >= cfg.cpu_temp_limit_c) ? Gdiplus::Color(255, 251, 113, 133)
                             : (snap.cpu_temp >= cfg.cpu_temp_limit_c - 8.0f) ? Gdiplus::Color(255, 251, 191, 36)
                                                                              : Gdiplus::Color(255, 241, 245, 249);
            wchar_t b[32];
            std::swprintf(b, 32, L"%.0f°C", snap.cpu_temp);
            segs.push_back({L"CPU ", b, c, false});
        }
        if (hi.cpu_load) {
            wchar_t b[32];
            std::swprintf(b, 32, L"%.0f%%", snap.cpu_load);
            segs.push_back({hi.cpu_temp && snap.cpu_temp > 0.0f ? L"" : L"CPU ", b, Gdiplus::Color(255, 125, 211, 252), false});
        }
        if (hi.ram) {
            wchar_t b[32];
            std::swprintf(b, 32, L"%.1fG", snap.ram_used_gb);
            segs.push_back({L"RAM ", b, Gdiplus::Color(255, 203, 213, 225), false});
        }

        if (segs.empty()) {
            segs.push_back({L"", L"GAME++", Gdiplus::Color(255, 165, 180, 252), true});
        }

        // Kiểm tra chữ ký thay đổi để tránh vẽ lại khi không cần thiết
        std::wstring sig = utf8_to_wide(cfg.hud_position) + L"|" + std::to_wstring((int)(cfg.hud_opacity * 100))
                         + (filter_active ? L"|1|" : L"|0|");
        for (const auto& s : segs) {
            sig += s.label + s.value + L";";
        }
        int scr_w = GetSystemMetrics(SM_CXSCREEN);
        int scr_h = GetSystemMetrics(SM_CYSCREEN);
        sig += std::to_wstring(scr_w) + L"x" + std::to_wstring(scr_h);

        if (visible_ && sig == last_sig_) {
            // Đảm bảo vẫn nổi trên cùng định kỳ mà không kích hoạt vẽ lại
            SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            return;
        }
        last_sig_ = sig;

        // Đo kích thước chữ bằng GDI+
        HDC hdcScreen = GetDC(nullptr);
        HDC hdcMem = CreateCompatibleDC(hdcScreen);

        Gdiplus::FontFamily fam(L"Segoe UI");
        Gdiplus::Font fontBold(&fam, 12.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font fontLabel(&fam, 11.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::StringFormat sf(Gdiplus::StringFormat::GenericTypographic());
        sf.SetFormatFlags(sf.GetFormatFlags() | Gdiplus::StringFormatFlagsMeasureTrailingSpaces);

        float total_w = 24.0f; // Lề trái + chấm trạng thái
        std::vector<float> lbl_w(segs.size(), 0.0f);
        std::vector<float> val_w(segs.size(), 0.0f);

        {
            Gdiplus::Bitmap dummy(1, 1, PixelFormat32bppPARGB);
            Gdiplus::Graphics g(&dummy);
            g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
            for (size_t i = 0; i < segs.size(); ++i) {
                Gdiplus::RectF r1, r2;
                if (!segs[i].label.empty()) {
                    g.MeasureString(segs[i].label.c_str(), -1, &fontLabel, Gdiplus::PointF(0, 0), &sf, &r1);
                    lbl_w[i] = std::ceil(r1.Width);
                }
                g.MeasureString(segs[i].value.c_str(), -1, &fontBold, Gdiplus::PointF(0, 0), &sf, &r2);
                val_w[i] = std::ceil(r2.Width);
                total_w += lbl_w[i] + val_w[i];
                if (i + 1 < segs.size()) total_w += 15.0f;
            }
        }
        total_w += 14.0f; // Lề phải

        int w = std::max(84, (int)std::ceil(total_w));
        int h = 30;

        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = w;
        bmi.bmiHeader.biHeight = -h; // Top-down DIB
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        void* bits = nullptr;
        HBITMAP hbm = CreateDIBSection(hdcScreen, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        HGDIOBJ oldBm = SelectObject(hdcMem, hbm);

        {
            Gdiplus::Graphics g(hdcMem);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
            g.Clear(Gdiplus::Color(0, 0, 0, 0));

            BYTE bg_a = (BYTE)std::lround(clampf(cfg.hud_opacity, 0.40f, 1.0f) * 238.0f);
            Gdiplus::GraphicsPath path;
            float rad = 14.0f;
            float rf = (float)w - 1.5f;
            float bf = (float)h - 1.5f;
            path.AddArc(0.5f, 0.5f, rad * 2, rad * 2, 180.0f, 90.0f);
            path.AddArc(rf - rad * 2, 0.5f, rad * 2, rad * 2, 270.0f, 90.0f);
            path.AddArc(rf - rad * 2, bf - rad * 2, rad * 2, rad * 2, 0.0f, 90.0f);
            path.AddArc(0.5f, bf - rad * 2, rad * 2, rad * 2, 90.0f, 90.0f);
            path.CloseFigure();

            Gdiplus::SolidBrush bgBrush(Gdiplus::Color(bg_a, 11, 15, 25));
            g.FillPath(&bgBrush, &path);

            Gdiplus::Pen borderPen(
                filter_active ? Gdiplus::Color(115, 99, 102, 241) : Gdiplus::Color(70, 148, 163, 184),
                1.0f
            );
            g.DrawPath(&borderPen, &path);

            // Chấm đèn trạng thái (Xanh ngọc khi đang bật màu rực rỡ, Tím dịu khi chờ)
            Gdiplus::SolidBrush dotBrush(
                filter_active ? Gdiplus::Color(255, 16, 185, 129) : Gdiplus::Color(255, 129, 140, 248)
            );
            g.FillEllipse(&dotBrush, 10.0f, 11.0f, 7.5f, 7.5f);

            Gdiplus::SolidBrush lblBrush(Gdiplus::Color(225, 148, 163, 184));
            Gdiplus::Pen sepPen(Gdiplus::Color(55, 148, 163, 184), 1.0f);

            float x = 23.5f;
            float y_val = 7.5f;
            float y_lbl = 8.5f;

            for (size_t i = 0; i < segs.size(); ++i) {
                if (!segs[i].label.empty()) {
                    g.DrawString(segs[i].label.c_str(), -1, &fontLabel, Gdiplus::PointF(x, y_lbl), &sf, &lblBrush);
                    x += lbl_w[i];
                }
                Gdiplus::SolidBrush valBrush(segs[i].val_color);
                g.DrawString(segs[i].value.c_str(), -1, &fontBold, Gdiplus::PointF(x, y_val), &sf, &valBrush);
                x += val_w[i];

                if (i + 1 < segs.size()) {
                    float sx = x + 7.5f;
                    g.DrawLine(&sepPen, sx, 8.0f, sx, 21.0f);
                    x += 15.0f;
                }
            }
        }

        // Tính tọa độ neo 6 vị trí
        int pos_x = (scr_w - w) / 2;
        int pos_y = 10;
        const std::string& p = cfg.hud_position;
        if (p == "top_left")         { pos_x = 14; pos_y = 10; }
        else if (p == "top_center")  { pos_x = (scr_w - w) / 2; pos_y = 10; }
        else if (p == "top_right")   { pos_x = scr_w - w - 14; pos_y = 10; }
        else if (p == "bottom_left") { pos_x = 14; pos_y = scr_h - h - 52; }
        else if (p == "bottom_center"){ pos_x = (scr_w - w) / 2; pos_y = scr_h - h - 52; }
        else if (p == "bottom_right"){ pos_x = scr_w - w - 14; pos_y = scr_h - h - 52; }

        POINT ptDst{pos_x, pos_y};
        SIZE szWnd{w, h};
        POINT ptSrc{0, 0};
        BLENDFUNCTION bf{};
        bf.BlendOp = AC_SRC_OVER;
        bf.SourceConstantAlpha = 255;
        bf.AlphaFormat = AC_SRC_ALPHA;

        UpdateLayeredWindow(hwnd_, hdcScreen, &ptDst, &szWnd, hdcMem, &ptSrc, 0, &bf, ULW_ALPHA);

        if (!visible_) {
            ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
            visible_ = true;
        }
        SetWindowPos(hwnd_, HWND_TOPMOST, pos_x, pos_y, w, h, SWP_NOACTIVATE);

        SelectObject(hdcMem, oldBm);
        DeleteObject(hbm);
        DeleteDC(hdcMem);
        ReleaseDC(nullptr, hdcScreen);
    }

private:
    static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == WM_NCHITTEST) return HTTRANSPARENT;
        if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    HINSTANCE hinst_ = nullptr;
    HWND hwnd_ = nullptr;
    bool visible_ = false;
    bool temp_hidden_ = false;
    std::wstring last_sig_;
};

} // namespace gpp
