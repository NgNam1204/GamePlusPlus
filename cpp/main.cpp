// main.cpp — Điểm vào trung tâm của Game++ v4.0.0 Native C++20 Edition (By NgNamm)
// - Khay hệ thống Win32 thuần (Shell_NotifyIconW) + Tự khôi phục khi Explorer khởi động lại.
// - Bộ điều phối tự động theo Game Whitelist + Chống kẹt màu 4 lớp bảo vệ khi tắt máy/thoát app.
// - Chế độ tự kiểm tra nhanh (--self-test) và chạy ngầm tiết kiệm RAM (--minimized).

#include "common.hpp"
#include "color_engine.hpp"
#include "telemetry_engine.hpp"
#include "hud_window.hpp"
#include "features_io.hpp"
#include "settings_webview.hpp"

#include <shellapi.h>
#include <csignal>

namespace {

gpp::HybridColorEngine* g_emergency_color = nullptr;

void emergency_reset_color() {
    if (g_emergency_color) {
        g_emergency_color->reset_to_identity(true);
    }
}

BOOL WINAPI console_ctrl_handler(DWORD) {
    emergency_reset_color();
    return FALSE;
}

constexpr UINT WM_TRAYICON      = WM_APP + 1;
constexpr UINT WM_RECOMPUTE_CLR = WM_APP + 2;
constexpr UINT WM_HOTKEY_ACTION = WM_APP + 3;
constexpr UINT WM_SHOW_BALLOON  = WM_APP + 4;

enum TrayCmdId : UINT {
    CMD_OPEN_SETTINGS = 1001,
    CMD_MODE_AUTO     = 1002,
    CMD_MODE_ON       = 1003,
    CMD_MODE_OFF      = 1004,
    CMD_TOGGLE_HUD    = 1005,
    CMD_SCREENSHOT    = 1006,
    CMD_EXIT_APP      = 1009
};

struct TrayAppContext {
    HINSTANCE hInst = nullptr;
    HWND hwnd = nullptr;
    UINT msg_taskbar_created = 0;
    UINT msg_show_settings_ipc = 0;
    NOTIFYICONDATAW nid{};
    bool tray_added = false;

    gpp::ConfigManager cfg_mgr;
    gpp::HybridColorEngine color_engine;
    std::unique_ptr<gpp::TelemetryEngine> telemetry;
    gpp::LayeredHudWindow hud_wnd;
    std::unique_ptr<gpp::HotkeyManager> hotkeys;
    std::unique_ptr<gpp::OnDemandSettingsWindow> settings_ui;

    std::atomic<gpp::FilterMode> filter_mode{gpp::FilterMode::Auto};
    std::wstring pending_balloon_title;
    std::wstring pending_balloon_body;
    std::mutex balloon_mu;

    void recompute_and_apply_color() {
        gpp::AppConfig cfg = cfg_mgr.snapshot();
        gpp::TelemetrySnapshot t = telemetry ? telemetry->snapshot() : gpp::TelemetrySnapshot{};
        gpp::FilterMode mode = filter_mode.load();

        if (mode == gpp::FilterMode::ForceOff) {
            color_engine.reset_to_identity(false);
            return;
        }

        auto resolve_game_params = [&](float& s, float& c, float& b) {
            s = cfg.saturation;
            c = cfg.contrast;
            b = cfg.brightness;
            if (t.in_whitelisted_game && !t.foreground_exe.empty()) {
                for (const auto& kv : cfg.profiles) {
                    if (gpp::to_lower_ascii(kv.first) == gpp::to_lower_ascii(t.foreground_exe) && kv.second.use_custom) {
                        s = kv.second.saturation;
                        c = kv.second.contrast;
                        b = kv.second.brightness;
                        break;
                    }
                }
            }
        };

        if (mode == gpp::FilterMode::ForceOn) {
            float s, c, b;
            resolve_game_params(s, c, b);
            float w = (!t.in_whitelisted_game && cfg.night_warmth_enabled) ? cfg.night_warmth : 0.0f;
            color_engine.apply(s, c, b, w, cfg.color_backend, false);
            return;
        }

        // Chế độ Tự Động (Auto)
        if (t.in_whitelisted_game) {
            float s, c, b;
            resolve_game_params(s, c, b);
            color_engine.apply(s, c, b, 0.0f, cfg.color_backend, false);
        } else if (cfg.night_warmth_enabled && cfg.night_warmth > 0.005f) {
            color_engine.apply(1.0f, 1.0f, 0.0f, cfg.night_warmth, "dwm", false);
        } else {
            color_engine.reset_to_identity(false);
        }
    }

    void add_or_restore_tray_icon() {
        std::memset(&nid, 0, sizeof(nid));
        nid.cbSize = sizeof(nid);
        nid.hWnd = hwnd;
        nid.uID = 1;
        nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
        nid.uCallbackMessage = WM_TRAYICON;
        nid.hIcon = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                      GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
        if (!nid.hIcon) nid.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
        wcscpy_s(nid.szTip, L"Game++ v4.0 Native (By NgNamm)");
        tray_added = (Shell_NotifyIconW(NIM_ADD, &nid) != FALSE);
    }

    void show_balloon(const std::wstring& title, const std::wstring& body) {
        if (!tray_added) return;
        NOTIFYICONDATAW b = nid;
        b.uFlags = NIF_INFO;
        b.dwInfoFlags = NIIF_INFO;
        wcsncpy_s(b.szInfoTitle, title.c_str(), _TRUNCATE);
        wcsncpy_s(b.szInfo, body.c_str(), _TRUNCATE);
        Shell_NotifyIconW(NIM_MODIFY, &b);
    }

    void show_tray_context_menu() {
        gpp::AppConfig cfg = cfg_mgr.snapshot();
        bool en = (cfg.language == "en");
        gpp::FilterMode m = filter_mode.load();

        HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING, CMD_OPEN_SETTINGS,
                    en ? L"Open Game++ Dashboard" : L"Mở bảng điều khiển Game++");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

        AppendMenuW(menu, MF_STRING | (m == gpp::FilterMode::Auto ? MF_CHECKED : 0), CMD_MODE_AUTO,
                    en ? L"Auto Mode (Game Whitelist)" : L"Chế độ Tự Động (Theo Game)");
        AppendMenuW(menu, MF_STRING | (m == gpp::FilterMode::ForceOn ? MF_CHECKED : 0), CMD_MODE_ON,
                    en ? L"Force Color Filter ON" : L"Bật Màu Rực Rỡ Ngay");
        AppendMenuW(menu, MF_STRING | (m == gpp::FilterMode::ForceOff ? MF_CHECKED : 0), CMD_MODE_OFF,
                    en ? L"Disable Filter (Native Color)" : L"Tắt Bộ Lọc (Màu Gốc)");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

        AppendMenuW(menu, MF_STRING | (cfg.hud_mode != "off" ? MF_CHECKED : 0), CMD_TOGGLE_HUD,
                    en ? L"Toggle Telemetry HUD" : L"Ẩn / Hiện Thanh HUD");
        AppendMenuW(menu, MF_STRING, CMD_SCREENSHOT,
                    en ? L"Capture True-Filter Screenshot" : L"Chụp Ảnh Màn Hình Chuẩn Màu");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

        AppendMenuW(menu, MF_STRING, CMD_EXIT_APP,
                    en ? L"Exit Game++ & Restore Native Color" : L"Thoát Game++ & Trả Màu Gốc");

        SetMenuDefaultItem(menu, CMD_OPEN_SETTINGS, FALSE);

        POINT pt{};
        GetCursorPos(&pt);
        SetForegroundWindow(hwnd);
        TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, hwnd, nullptr);
        PostMessageW(hwnd, WM_NULL, 0, 0);
        DestroyMenu(menu);
    }

    void handle_hotkey_action(int code) {
        gpp::AppConfig cfg = cfg_mgr.snapshot();
        if (code == 1) { // toggle_filter
            gpp::FilterMode cur = filter_mode.load();
            if (color_engine.is_filter_applied()) {
                filter_mode.store(gpp::FilterMode::ForceOff);
            } else {
                filter_mode.store(cur == gpp::FilterMode::ForceOff ? gpp::FilterMode::ForceOn : gpp::FilterMode::ForceOn);
            }
            recompute_and_apply_color();
            MessageBeep(MB_OK);
        } else if (code == 2) { // toggle_hud
            cfg_mgr.update([](gpp::AppConfig& c) {
                c.hud_mode = (c.hud_mode == "off") ? "always" : "off";
            }, true);
        } else if (code == 3) { // screenshot
            gpp::TelemetrySnapshot t = telemetry->snapshot();
            auto sr = gpp::capture_true_filter_screenshot(cfg, color_engine, &hud_wnd, t.fps);
            if (sr.ok) {
                show_balloon(
                    L"Game++ Screenshot",
                    cfg.language == "en"
                        ? L"Saved vibrant PNG to Pictures\\Game++ & copied to Clipboard!"
                        : L"Đã lưu ảnh chuẩn màu vào Pictures\\Game++ & chép vào Clipboard!"
                );
            }
        } else if (code == 4) { // sat_up
            cfg_mgr.update([](gpp::AppConfig& c) {
                c.saturation = gpp::clampf(std::round((c.saturation + 0.05f) * 100.0f) / 100.0f, 1.0f, 2.2f);
            }, true);
            recompute_and_apply_color();
        } else if (code == 5) { // sat_down
            cfg_mgr.update([](gpp::AppConfig& c) {
                c.saturation = gpp::clampf(std::round((c.saturation - 0.05f) * 100.0f) / 100.0f, 1.0f, 2.2f);
            }, true);
            recompute_and_apply_color();
        }
    }
};

LRESULT CALLBACK tray_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* ctx = reinterpret_cast<TrayAppContext*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<LPCREATESTRUCTW>(lp);
        ctx = static_cast<TrayAppContext*>(cs->lpCreateParams);
        ctx->hwnd = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(ctx));
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    if (!ctx) return DefWindowProcW(hwnd, msg, wp, lp);

    if (ctx->msg_taskbar_created != 0 && msg == ctx->msg_taskbar_created) {
        ctx->add_or_restore_tray_icon();
        return 0;
    }
    if (ctx->msg_show_settings_ipc != 0 && msg == ctx->msg_show_settings_ipc) {
        if (ctx->settings_ui) ctx->settings_ui->open_or_focus();
        return 0;
    }

    switch (msg) {
        case WM_TIMER: {
            if (wp == 1 && ctx->telemetry) {
                gpp::AppConfig cfg = ctx->cfg_mgr.snapshot();
                gpp::TelemetrySnapshot snap = ctx->telemetry->snapshot();
                ctx->hud_wnd.render(cfg, snap, ctx->color_engine.is_filter_applied());
            }
            return 0;
        }
        case WM_RECOMPUTE_CLR:
            ctx->recompute_and_apply_color();
            return 0;

        case WM_HOTKEY_ACTION:
            ctx->handle_hotkey_action((int)wp);
            return 0;

        case WM_SHOW_BALLOON: {
            std::wstring t, b;
            {
                std::lock_guard<std::mutex> lk(ctx->balloon_mu);
                t = ctx->pending_balloon_title;
                b = ctx->pending_balloon_body;
            }
            ctx->show_balloon(t, b);
            return 0;
        }

        case WM_TRAYICON: {
            UINT ev = LOWORD(lp);
            if (ev == WM_LBUTTONDBLCLK || ev == WM_LBUTTONUP) {
                if (ctx->settings_ui) ctx->settings_ui->open_or_focus();
            } else if (ev == WM_RBUTTONUP || ev == WM_CONTEXTMENU) {
                ctx->show_tray_context_menu();
            }
            return 0;
        }

        case WM_COMMAND: {
            switch (LOWORD(wp)) {
                case CMD_OPEN_SETTINGS:
                    if (ctx->settings_ui) ctx->settings_ui->open_or_focus();
                    break;
                case CMD_MODE_AUTO:
                    ctx->filter_mode.store(gpp::FilterMode::Auto);
                    ctx->recompute_and_apply_color();
                    break;
                case CMD_MODE_ON:
                    ctx->filter_mode.store(gpp::FilterMode::ForceOn);
                    ctx->recompute_and_apply_color();
                    break;
                case CMD_MODE_OFF:
                    ctx->filter_mode.store(gpp::FilterMode::ForceOff);
                    ctx->recompute_and_apply_color();
                    break;
                case CMD_TOGGLE_HUD:
                    ctx->handle_hotkey_action(2);
                    break;
                case CMD_SCREENSHOT:
                    ctx->handle_hotkey_action(3);
                    break;
                case CMD_EXIT_APP:
                    DestroyWindow(hwnd);
                    break;
            }
            return 0;
        }

        case WM_QUERYENDSESSION:
            emergency_reset_color();
            return TRUE;

        case WM_ENDSESSION:
            if (wp) emergency_reset_color();
            return 0;

        case WM_DESTROY: {
            KillTimer(hwnd, 1);
            if (ctx->tray_added) {
                Shell_NotifyIconW(NIM_DELETE, &ctx->nid);
                ctx->tray_added = false;
            }
            if (ctx->settings_ui) ctx->settings_ui->close_and_wait();
            ctx->hud_wnd.destroy();
            if (ctx->hotkeys) ctx->hotkeys->stop();
            if (ctx->telemetry) ctx->telemetry->stop();
            ctx->color_engine.shutdown();
            PostQuitMessage(0);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int run_automated_self_test() {
    // Kiểm thử toàn bộ các mô-đun lõi C++20 trong <1.5 giây
    gpp::DecodedGppCode d = gpp::decode_gpp_code("GPP1-VALPRO-S175-C108-B+02-W00");
    if (!d.valid || std::fabs(d.saturation - 1.75f) > 0.01f || std::fabs(d.contrast - 1.08f) > 0.01f) return 10;

    gpp::ColorMatrix5x5 m = gpp::ColorMatrix5x5::build(1.75f, 1.08f, 0.02f, 0.0f);
    // Kiểm tra điểm xám trung tính [128,128,128] không bị ám màu
    uint8_t px[4] = {128, 128, 128, 255};
    gpp::apply_color_matrix_bgra(px, 1, m);
    if (std::abs((int)px[0] - (int)px[1]) > 1 || std::abs((int)px[1] - (int)px[2]) > 1) return 11;

    gpp::ConfigManager cfg;
    gpp::HybridColorEngine ce;
    Sleep(80);
    if (!ce.dwm_ready()) return 12;
    ce.apply(1.50f, 1.05f, 0.0f, 0.0f, "dwm", true);
    Sleep(40);
    ce.reset_to_identity(true);
    ce.shutdown();

    gpp::WddmFpsSampler wddm;
    wddm.tick_100ms();
    Sleep(120);
    wddm.tick_100ms();

    std::string html = gpp::build_settings_html();
    if (html.size() < 20000) return 13;
    return 0;
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR lpCmdLine, int) {
    std::wstring cmd_args = lpCmdLine ? lpCmdLine : L"";
    if (cmd_args.find(L"--self-test") != std::wstring::npos) {
        return run_automated_self_test();
    }
    bool start_minimized = (cmd_args.find(L"--minimized") != std::wstring::npos);

    UINT ipc_show_msg = RegisterWindowMessageW(L"GamePlusPlus_ShowSettings_Msg");
    HANDLE hMutex = CreateMutexW(nullptr, TRUE, L"Local\\GamePlusPlus_SingleInstance_Mutex_v2");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (ipc_show_msg != 0) {
            PostMessageW(HWND_BROADCAST, ipc_show_msg, 0, 0);
        }
        if (hMutex) CloseHandle(hMutex);
        return 0;
    }

    // Khởi tạo GDI+ cho toàn tiến trình
    Gdiplus::GdiplusStartupInput gdiplusStartupInput;
    ULONG_PTR gdiplusToken = 0;
    Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusStartupInput, nullptr);

    int exit_code = 0;
    {
        TrayAppContext ctx;
        ctx.hInst = hInst;
        ctx.msg_taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
        ctx.msg_show_settings_ipc = ipc_show_msg;

        g_emergency_color = &ctx.color_engine;
        SetConsoleCtrlHandler(console_ctrl_handler, TRUE);
        std::atexit(emergency_reset_color);

        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = tray_wnd_proc;
        wc.hInstance = hInst;
        wc.lpszClassName = L"GamePlusPlus_TrayHost_v4";
        RegisterClassExW(&wc);

        HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Game++ Host", WS_OVERLAPPEDWINDOW,
                                    0, 0, 0, 0, nullptr, nullptr, hInst, &ctx);

        ctx.hud_wnd.create(hInst);
        ctx.add_or_restore_tray_icon();

        ctx.telemetry = std::make_unique<gpp::TelemetryEngine>(
            ctx.cfg_mgr,
            [hwnd](const std::string& /*exe*/, bool /*in_game*/) {
                PostMessageW(hwnd, WM_RECOMPUTE_CLR, 0, 0);
            }
        );

        ctx.hotkeys = std::make_unique<gpp::HotkeyManager>(
            ctx.cfg_mgr,
            [hwnd](const std::string& act) {
                int code = 0;
                if (act == "toggle_filter") code = 1;
                else if (act == "toggle_hud") code = 2;
                else if (act == "screenshot") code = 3;
                else if (act == "sat_up") code = 4;
                else if (act == "sat_down") code = 5;
                if (code > 0) PostMessageW(hwnd, WM_HOTKEY_ACTION, (WPARAM)code, 0);
            }
        );

        gpp::AppRuntimeBridge bridge;
        bridge.cfg_mgr = &ctx.cfg_mgr;
        bridge.color = &ctx.color_engine;
        bridge.telemetry = ctx.telemetry.get();
        bridge.hud = &ctx.hud_wnd;
        bridge.hotkeys = ctx.hotkeys.get();
        bridge.get_filter_mode = [&ctx]() { return ctx.filter_mode.load(); };
        bridge.set_filter_mode = [&ctx](gpp::FilterMode m) {
            ctx.filter_mode.store(m);
            ctx.recompute_and_apply_color();
        };
        bridge.recompute_color = [&ctx]() { ctx.recompute_and_apply_color(); };
        bridge.request_quit = [hwnd]() { PostMessageW(hwnd, WM_CLOSE, 0, 0); };

        ctx.settings_ui = std::make_unique<gpp::OnDemandSettingsWindow>(std::move(bridge));

        ctx.recompute_and_apply_color();
        SetTimer(hwnd, 1, 250, nullptr);

        // Kiểm tra cập nhật nền lịch sự sau 3.5 giây nếu người dùng bật
        if (ctx.cfg_mgr.snapshot().auto_check_updates) {
            std::thread([&ctx, hwnd]() {
                Sleep(3500);
                if (!IsWindow(hwnd)) return;
                auto cfg = ctx.cfg_mgr.snapshot();
                auto upd = gpp::check_github_update(cfg.github_repo);
                if (upd.checked && upd.has_update && IsWindow(hwnd)) {
                    std::lock_guard<std::mutex> lk(ctx.balloon_mu);
                    ctx.pending_balloon_title = L"Game++ v" + gpp::utf8_to_wide(upd.latest_version);
                    ctx.pending_balloon_body = (cfg.language == "en")
                        ? L"A new version of Game++ is ready! Open Settings -> System to update in 1 click."
                        : L"Đã có bản cập nhật mới! Mở Cài đặt -> Hệ thống để nâng cấp tự động.";
                    PostMessageW(hwnd, WM_SHOW_BALLOON, 0, 0);
                }
            }).detach();
        }

        if (!start_minimized) {
            ctx.settings_ui->open_or_focus();
        } else {
            gpp::trim_working_set_ram_mb();
        }

        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        exit_code = (int)msg.wParam;
        g_emergency_color = nullptr;
    }

    Gdiplus::GdiplusShutdown(gdiplusToken);
    if (hMutex) {
        ReleaseMutex(hMutex);
        CloseHandle(hMutex);
    }
    return exit_code;
}
