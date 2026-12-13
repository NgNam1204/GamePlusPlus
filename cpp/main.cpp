// main.cpp — Điểm vào trung tâm của Game++ v4.0.0 Native C++20 Edition (By NgNamm)
// - Khay hệ thống Win32 thuần (Shell_NotifyIconW) + Tự khôi phục khi Explorer khởi động lại.
// - Bộ điều phối tự động theo Game Whitelist + Chống kẹt màu 4 lớp bảo vệ khi tắt máy/thoát app.
// - Chế độ tự kiểm tra nhanh (--self-test) và chạy ngầm tiết kiệm RAM (--minimized).

#include "common.hpp"
#include "security_core.hpp"
#include "color_engine.hpp"
#include "telemetry_engine.hpp"
#include "hud_window.hpp"
#include "features_io.hpp"
#include "settings_webview.hpp"

#include <shellapi.h>
#include <csignal>
#include <limits>

namespace {

gpp::HybridColorEngine* g_emergency_color = nullptr;
gpp::GameEnvironmentBooster* g_emergency_booster = nullptr;
gpp::TelemetryEngine* g_fg_hook_telemetry = nullptr;

void emergency_reset_color() {
    if (g_emergency_color) {
        g_emergency_color->reset_to_identity(true);
    }
    if (g_emergency_booster) {
        g_emergency_booster->restore_all();
    }
}

void CALLBACK fg_win_event_proc(HWINEVENTHOOK, DWORD event, HWND hwnd, LONG idObject, LONG idChild, DWORD, DWORD) {
    if (event == EVENT_SYSTEM_FOREGROUND && idObject == OBJID_WINDOW && idChild == CHILDID_SELF && g_fg_hook_telemetry) {
        g_fg_hook_telemetry->notify_foreground_changed(hwnd);
    }
}

BOOL WINAPI console_ctrl_handler(DWORD) {
    emergency_reset_color();
    return FALSE;
}

template <size_t N>
void copy_wide_trunc(wchar_t (&dst)[N], std::wstring_view src) noexcept {
    if (N == 0) return;
    size_t n = std::min(src.size(), N - 1);
    std::memcpy(dst, src.data(), n * sizeof(wchar_t));
    dst[n] = L'\0';
}

constexpr UINT WM_TRAYICON      = WM_APP + 1;
constexpr UINT WM_RECOMPUTE_CLR = WM_APP + 2;
constexpr UINT WM_HOTKEY_ACTION = WM_APP + 3;
constexpr UINT WM_SHOW_BALLOON  = WM_APP + 4;
constexpr UINT WM_DEEP_LINK     = WM_APP + 5;

enum TrayCmdId : UINT {
    CMD_OPEN_SETTINGS = 1001,
    CMD_MODE_AUTO     = 1002,
    CMD_MODE_ON       = 1003,
    CMD_MODE_OFF      = 1004,
    CMD_TOGGLE_HUD    = 1005,
    CMD_TOGGLE_XHAIR  = 1007,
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
    gpp::StaticCrosshairWindow crosshair_wnd;
    gpp::GameEnvironmentBooster env_booster;
    std::unique_ptr<gpp::HotkeyManager> hotkeys;
    std::unique_ptr<gpp::OnDemandSettingsWindow> settings_ui;
    std::unique_ptr<gpp::sec::SameUserPipeServer> pipe_server;
    HWINEVENTHOOK fg_hook = nullptr;

    std::atomic<gpp::FilterMode> filter_mode{gpp::FilterMode::Auto};
    std::wstring pending_balloon_title;
    std::wstring pending_balloon_body;
    std::mutex balloon_mu;
    std::string pending_deeplink_code;
    std::mutex deeplink_mu;

    void apply_validated_deeplink_code(const std::string& canonical_code) {
        gpp::DecodedGppCode dec = gpp::decode_gpp_code(canonical_code);
        if (!dec.valid) return;
        cfg_mgr.update([&](gpp::AppConfig& c) {
            c.saturation = dec.saturation;
            c.contrast   = dec.contrast;
            c.brightness = dec.brightness;
            if (dec.warmth > 0.005f) {
                c.night_warmth_enabled = true;
                c.night_warmth = dec.warmth;
            } else {
                c.night_warmth_enabled = false;
            }
        }, true);
        filter_mode.store(gpp::FilterMode::ForceOn);
        recompute_and_apply_color(true);

        gpp::AppConfig cfg = cfg_mgr.snapshot();
        std::wstring msg = (cfg.language == "en")
            ? (L"Applied preset from Deep Link: " + gpp::utf8_to_wide(dec.canonical))
            : (L"Đã áp trực tiếp mã màu từ Deep Link: " + gpp::utf8_to_wide(dec.canonical));
        show_balloon(L"Game++ Deep Link", msg);
    }

    void recompute_and_apply_color(bool force = false) {
        gpp::AppConfig cfg = cfg_mgr.snapshot();
        gpp::TelemetrySnapshot t = telemetry ? telemetry->snapshot() : gpp::TelemetrySnapshot{};
        gpp::FilterMode mode = filter_mode.load();

        // P3.2: Đồng bộ tùy chọn Auto Refresh Rate (Hz) & Power Plan theo trạng thái vào/thoát game
        env_booster.sync(t.in_whitelisted_game, cfg.auto_boost_hz, cfg.target_game_hz, cfg.auto_power_plan);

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
            color_engine.apply(s, c, b, w, cfg.color_backend, force);
            return;
        }

        // Chế độ Tự Động (Auto)
        if (t.in_whitelisted_game) {
            float s, c, b;
            resolve_game_params(s, c, b);
            color_engine.apply(s, c, b, 0.0f, cfg.color_backend, force);
        } else if (cfg.night_warmth_enabled && cfg.night_warmth > 0.005f) {
            color_engine.apply(1.0f, 1.0f, 0.0f, cfg.night_warmth, "dwm", force);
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
        copy_wide_trunc(nid.szTip, L"Game++ v4.0 Native (By NgNamm)");
        tray_added = (Shell_NotifyIconW(NIM_ADD, &nid) != FALSE);
    }

    void show_balloon(const std::wstring& title, const std::wstring& body) {
        if (!tray_added) return;
        NOTIFYICONDATAW b = nid;
        b.uFlags = NIF_INFO;
        b.dwInfoFlags = NIIF_INFO;
        copy_wide_trunc(b.szInfoTitle, title);
        copy_wide_trunc(b.szInfo, body);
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
        AppendMenuW(menu, MF_STRING | (cfg.crosshair.enabled ? MF_CHECKED : 0), CMD_TOGGLE_XHAIR,
                    en ? L"Toggle Static Crosshair" : L"Ẩn / Hiện Tâm Ngắm Tĩnh");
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
        } else if (code == 6) { // panic_reset (Ctrl+Alt+Shift+R)
            filter_mode.store(gpp::FilterMode::ForceOff);
            color_engine.reset_to_identity(true);
            MessageBeep(MB_ICONASTERISK);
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
                ctx->crosshair_wnd.render(cfg.crosshair, snap.in_whitelisted_game);
            } else if (wp == 2) {
                // Hẹn giờ phục hồi DWM trễ sau khi tỉnh dậy từ Sleep / Mở khóa màn hình / Đổi màn hình
                KillTimer(hwnd, 2);
                if (ctx->telemetry) ctx->telemetry->request_display_rescan();
                ctx->hud_wnd.invalidate();
                ctx->crosshair_wnd.invalidate();
                ctx->color_engine.force_reinit_and_reapply();
                ctx->recompute_and_apply_color(true);
            }
            return 0;
        }
        case WM_DISPLAYCHANGE: {
            if (ctx->telemetry) ctx->telemetry->request_display_rescan();
            ctx->hud_wnd.invalidate();
            ctx->crosshair_wnd.invalidate();
            ctx->color_engine.force_reinit_and_reapply();
            ctx->recompute_and_apply_color(true);
            SetTimer(hwnd, 2, 900, nullptr);
            return 0;
        }
        case WM_SETTINGCHANGE: {
            if (ctx->telemetry) ctx->telemetry->request_display_rescan();
            ctx->recompute_and_apply_color(true);
            return 0;
        }
        case WM_POWERBROADCAST: {
            if (wp == PBT_APMRESUMEAUTOMATIC || wp == PBT_APMRESUMESUSPEND) {
                ctx->color_engine.force_reinit_and_reapply();
                ctx->recompute_and_apply_color(true);
                SetTimer(hwnd, 2, 1500, nullptr);
            }
            return TRUE;
        }
        case 0x02B1 /*WM_WTSSESSION_CHANGE*/: {
            if (wp == 0x8 /*WTS_SESSION_UNLOCK*/) {
                ctx->color_engine.force_reinit_and_reapply();
                ctx->recompute_and_apply_color(true);
                SetTimer(hwnd, 2, 700, nullptr);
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

        case WM_DEEP_LINK: {
            std::string code;
            {
                std::lock_guard<std::mutex> lk(ctx->deeplink_mu);
                code = std::move(ctx->pending_deeplink_code);
                ctx->pending_deeplink_code.clear();
            }
            if (!code.empty()) ctx->apply_validated_deeplink_code(code);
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
                case CMD_TOGGLE_XHAIR:
                    ctx->cfg_mgr.update([](gpp::AppConfig& c) {
                        c.crosshair.enabled = !c.crosshair.enabled;
                    }, true);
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
            KillTimer(hwnd, 2);
            if (ctx->fg_hook) {
                UnhookWinEvent(ctx->fg_hook);
                ctx->fg_hook = nullptr;
            }
            g_fg_hook_telemetry = nullptr;
            if (ctx->pipe_server) ctx->pipe_server->stop();
            {
                auto wts = gpp::sec::SecureLibrary::load_system(L"wtsapi32.dll");
                using WtsUnreg_t = BOOL(WINAPI*)(HWND);
                if (auto fn = wts.get_proc<WtsUnreg_t>("WTSUnRegisterSessionNotification")) {
                    fn(hwnd);
                }
            }
            if (ctx->tray_added) {
                Shell_NotifyIconW(NIM_DELETE, &ctx->nid);
                ctx->tray_added = false;
            }
            if (ctx->settings_ui) ctx->settings_ui->close_and_wait();
            ctx->crosshair_wnd.destroy();
            ctx->hud_wnd.destroy();
            if (ctx->hotkeys) ctx->hotkeys->stop();
            if (ctx->telemetry) ctx->telemetry->stop();
            ctx->env_booster.restore_all();
            ctx->color_engine.shutdown();
            PostQuitMessage(0);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int run_apply_update_helper(int argc, LPWSTR* argv) {
    if (argc < 4) return 2;
    std::wstring target_exe = argv[2];
    DWORD parent_pid = static_cast<DWORD>(_wtoi(argv[3]));

    if (parent_pid != 0) {
        HANDLE hParent = OpenProcess(SYNCHRONIZE, FALSE, parent_pid);
        if (hParent) {
            WaitForSingleObject(hParent, 10000);
            CloseHandle(hParent);
        }
    }
    Sleep(250);

    std::wstring self_exe = gpp::get_exe_path();
    bool replaced = false;
    for (int attempt = 0; attempt < 20; ++attempt) {
        if (CopyFileW(self_exe.c_str(), target_exe.c_str(), FALSE)) {
            replaced = true;
            break;
        }
        Sleep(250);
    }
    if (!replaced) return 3;

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"\"" + target_exe + L"\"";
    if (CreateProcessW(target_exe.c_str(), cmd.data(), nullptr, nullptr, FALSE,
                       0, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    return 0;
}

int run_automated_self_test(bool ci_headless = false) {
    // 1. Kiểm thử GPP-Code parser & Visual-DoS Safe Clamping (chống NaN/Inf/biên đen)
    gpp::DecodedGppCode d = gpp::decode_gpp_code("GPP1-VALPRO-S175-C108-B+02-W00");
    if (!d.valid || std::fabs(d.saturation - 1.75f) > 0.01f || std::fabs(d.contrast - 1.08f) > 0.01f) return 10;
    if (gpp::decode_gpp_code("GPP1-BAD-S999-C000-B+99").saturation > 2.21f) return 101;
    if (gpp::decode_gpp_code("not_a_code").valid) return 102;
    {
        auto w100 = gpp::decode_gpp_code(gpp::encode_gpp_code(1.50f, 1.00f, 0.00f, 1.00f, "WARMMAX"));
        if (!w100.valid || std::fabs(w100.warmth - 1.00f) > 0.01f) return 102;
    }

    float nan_v = std::numeric_limits<float>::quiet_NaN();
    gpp::ColorMatrix5x5 m_nan = gpp::ColorMatrix5x5::build(nan_v, nan_v, nan_v, nan_v);
    for (int r = 0; r < 5; ++r)
        for (int c = 0; c < 5; ++c)
            if (!std::isfinite(m_nan.m[r][c])) return 103;

    // 2. Kiểm tra điểm xám trung tính [128,128,128] (warmth = 0) & khớp bit giữa Scalar vs SSE2 vs AVX2 (có cả warmth)
    gpp::ColorMatrix5x5 m_neutral = gpp::ColorMatrix5x5::build(1.75f, 1.08f, 0.02f, 0.0f);
    std::array<uint8_t, 4> px = {128, 128, 128, 255};
    gpp::apply_color_matrix_bgra(px, m_neutral);
    if (std::abs(static_cast<int>(px[0]) - static_cast<int>(px[1])) > 1 ||
        std::abs(static_cast<int>(px[1]) - static_cast<int>(px[2])) > 1) return 11;

    gpp::ColorMatrix5x5 m = gpp::ColorMatrix5x5::build(1.75f, 1.08f, 0.02f, 0.25f);

    {
        std::vector<uint8_t> buf_ref(259 * 4);
        for (size_t i = 0; i < 259; ++i) {
            buf_ref[i * 4 + 0] = static_cast<uint8_t>((i * 37) & 0xFF);
            buf_ref[i * 4 + 1] = static_cast<uint8_t>((i * 73 + 19) & 0xFF);
            buf_ref[i * 4 + 2] = static_cast<uint8_t>((i * 131 + 51) & 0xFF);
            buf_ref[i * 4 + 3] = static_cast<uint8_t>((i * 17) & 0xFF);
        }
        std::vector<uint8_t> buf_sse2 = buf_ref;
        std::vector<uint8_t> buf_avx2 = buf_ref;
        gpp::apply_color_matrix_bgra_scalar(buf_ref, m);
        gpp::apply_color_matrix_bgra_sse2(buf_sse2, m);
        for (size_t b = 0; b < buf_ref.size(); ++b) {
            if (std::abs(static_cast<int>(buf_ref[b]) - static_cast<int>(buf_sse2[b])) > 1) return 117;
        }
        if (gpp::cpu_supports_avx2()) {
            gpp::apply_color_matrix_bgra_avx2(buf_avx2, m);
            for (size_t b = 0; b < buf_ref.size(); ++b) {
                if (std::abs(static_cast<int>(buf_ref[b]) - static_cast<int>(buf_avx2[b])) > 1) return 118;
            }
        }
    }

    // 3. Kiểm thử chống Stack Overflow DoS trong JsonParser (độ sâu > 16 phải bị từ chối)
    std::string deep_json(40, '[');
    deep_json.append(40, ']');
    gpp::JsonVal jv;
    if (gpp::JsonParser(deep_json).parse(jv)) return 104;

    // 4. Kiểm thử Windows CNG SHA-256 ("abc")
    const uint8_t abc[] = {'a', 'b', 'c'};
    std::array<uint8_t, 32> sha{};
    if (!gpp::sec::cng_sha256(abc, sha)) return 105;
    if (gpp::sec::bytes_to_hex(sha) != "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") return 106;

    // 5. Kiểm thử Ed25519 chuẩn RFC 8032 Section 7.1 (Test Vector 1: empty msg & Vector 2: 0x72)
    std::array<uint8_t, 32> pk1{}, pk2{};
    std::array<uint8_t, 64> sig1{}, sig2{};
    gpp::sec::hex_to_bytes("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", pk1);
    gpp::sec::hex_to_bytes(
        "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"
        "5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b", sig1);
    if (!gpp::sec::ed25519::verify(std::span<const uint8_t>{}, sig1, pk1)) return 107;

    // Đảo 1 bit chữ ký -> bắt buộc phải từ chối
    sig1[0] ^= 0x01;
    if (gpp::sec::ed25519::verify(std::span<const uint8_t>{}, sig1, pk1)) return 108;

    const uint8_t msg2[] = {0x72};
    gpp::sec::hex_to_bytes("3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c", pk2);
    gpp::sec::hex_to_bytes(
        "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da"
        "085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00", sig2);
    if (!gpp::sec::ed25519::verify(msg2, sig2, pk2)) return 109;

    // Fail-closed khi public key chưa cấu hình (toàn 0)
    if (gpp::sec::verify_binary_ed25519_sha256(abc, sig2)) return 110;

    // 6. Kiểm thử WinHTTP URL & Redirect Allowlist + IPC Allowlist + CSP/Zero-XSS HTML
    if (!gpp::sec::parse_and_validate_https_url(L"https://github.com/NgNam1204/GamePlusPlus/releases/latest", gpp::sec::UrlPolicy::GitHubUpdateOnly).valid) return 111;
    if (!gpp::sec::parse_and_validate_https_url(L"https://release-assets.githubusercontent.com/a/b", gpp::sec::UrlPolicy::GitHubUpdateOnly).valid) return 112;
    if (gpp::sec::parse_and_validate_https_url(L"http://github.com/NgNam1204/GamePlusPlus", gpp::sec::UrlPolicy::GitHubUpdateOnly).valid) return 113;
    if (gpp::sec::parse_and_validate_https_url(L"https://github.com.evil.com/x", gpp::sec::UrlPolicy::GitHubUpdateOnly).valid) return 114;
    if (gpp::is_allowed_ipc_action("run_shell")) return 115;
    if (!gpp::is_allowed_ipc_action("update_color")) return 116;

    std::string html = gpp::build_settings_html();
    if (html.size() < 20000 ||
        html.find("Content-Security-Policy") == std::string::npos ||
        html.find(".innerHTML") != std::string::npos) return 13;

    // 7. Kiểm thử P1: %APPDATA% vs Portable Config, Lọc cảm biến nhiệt độ PDH giả (27.8°C) & Night Light Blob
    {
        wchar_t tmp_dir[MAX_PATH] = {};
        if (GetTempPathW(MAX_PATH, tmp_dir) > 0) {
            std::wstring base = std::wstring(tmp_dir) + L"gpp_p1_test_" + std::to_wstring(GetCurrentProcessId());
            std::wstring fake_app = base + L"\\app";
            std::wstring fake_roam = base + L"\\roaming";
            CreateDirectoryW(base.c_str(), nullptr);
            CreateDirectoryW(fake_app.c_str(), nullptr);
            CreateDirectoryW(fake_roam.c_str(), nullptr);

            // Mặc định không có portable.flag -> lưu vào fake_roam (%APPDATA%)
            {
                gpp::ConfigManager cm_def(fake_app, fake_roam);
                if (cm_def.is_portable() || cm_def.storage_dir() != fake_roam) return 120;
            }
            // Tạo portable.flag cạnh exe -> tự chuyển sang chế độ Portable (fake_app)
            gpp::write_file_atomic(fake_app + L"\\portable.flag", "1");
            {
                gpp::ConfigManager cm_port(fake_app, fake_roam);
                if (!cm_port.is_portable() || cm_port.storage_dir() != fake_app) return 121;
                cm_port.update([](gpp::AppConfig& c) { c.saturation = 2.15f; c.theme = "light"; c.crosshair.enabled = true; }, true);
                if (!cm_port.reset_to_defaults()) return 126;
                auto after = cm_port.snapshot();
                if (after.theme != "dark" || std::fabs(after.saturation - 1.65f) > 0.01f || after.crosshair.enabled) return 127;
            }
            if (!gpp::is_allowed_ipc_action("reset_all_defaults")) return 128;

            DeleteFileW((fake_roam + L"\\config.json").c_str());
            DeleteFileW((fake_app + L"\\config.json").c_str());
            DeleteFileW((fake_app + L"\\portable.flag").c_str());
            RemoveDirectoryW(fake_app.c_str());
            RemoveDirectoryW(fake_roam.c_str());
            RemoveDirectoryW(base.c_str());
        }

        // Cảm biến ACPI chết ở 27.85°C (301.0K) phải bị loại bỏ sau 4 chu kỳ
        gpp::CpuTempSanityValidator val_dummy;
        float out_t = 0.0f;
        for (int i = 0; i < 5; ++i) out_t = val_dummy.filter(27.85f, 15.0f + i * 5.0f);
        if (out_t > 0.0f) return 122;

        // Cảm biến sống có dao động tự nhiên (55.4 -> 56.1°C) phải được giữ nguyên
        gpp::CpuTempSanityValidator val_live;
        if (val_live.filter(55.4f, 20.0f) < 50.0f || val_live.filter(56.1f, 35.0f) < 50.0f) return 123;

        // Kiểm thử giải mã blob Windows Night Light (OFF 41 byte vs ON 43 byte)
        const uint8_t nl_off[41] = {
            0x43,0x42,0x01,0x00,0x0A,0x02,0x01,0x00,0x2A,0x06,0xCC,0xD7,0xD9,0xCE,0x06,0x2A,
            0x2B,0x0E,0x13,0x43,0x42,0x01,0x00,0xD0,0x0A,0x02,0xC6,0x14,0xF7,0xFF,0xE6,0xA0,
            0xF6,0xEC,0xB1,0xEE,0x01,0x00,0x00,0x00,0x00
        };
        const uint8_t nl_on[26] = {
            0x43,0x42,0x01,0x00,0x0A,0x02,0x01,0x00,0x2A,0x06,0xCC,0xD7,0xD9,0xCE,0x06,0x2A,
            0x2B,0x0E,0x15,0x43,0x42,0x01,0x00,0x10,0x00,0xD0
        };
        if (gpp::parse_win_night_light_blob(nl_off)) return 124;
        if (!gpp::parse_win_night_light_blob(nl_on)) return 125;
    }

    // 8. Kiểm thử P3: Deep Link URI Validator, Same-User ACL Named Pipe IPC, Multi-Vendor Backends & Hz Enum
    {
        std::string dl_ok = gpp::sec::parse_gamepp_deep_link_uri("gamepp://apply/GPP1-VALPRO-S175-C108-B+02-W00");
        if (dl_ok != "GPP1-VALPRO-S175-C108-B+02-W00") return 130;
        if (!gpp::sec::parse_gamepp_deep_link_uri("gamepp://exec/cmd.exe").empty()) return 131;
        if (!gpp::sec::parse_gamepp_deep_link_uri("gamepp://apply/GPP1-BAD;calc.exe").empty()) return 132;
        if (gpp::sec::parse_gamepp_deep_link_uri("GAMEPP://APPLY/GPP1-MAX-S999-C999-B+99-W99/").find("S220-C150-B+20") == std::string::npos) return 133;

        // Loopback kiểm thử Named Pipe có Same-User SID DACL
        std::wstring test_pipe = gpp::sec::build_same_user_pipe_name(L"selftest_" + std::to_wstring(GetCurrentProcessId()));
        std::string got_msg;
        std::mutex pipe_mu;
        std::condition_variable pipe_cv;
        gpp::sec::SameUserPipeServer srv(test_pipe, [&](const std::string& m) {
            {
                std::lock_guard<std::mutex> lk(pipe_mu);
                got_msg = m;
            }
            pipe_cv.notify_one();
        });
        srv.start();
        Sleep(40);
        bool sent = false;
        for (int tries = 0; tries < 10 && !sent; ++tries) {
            sent = gpp::sec::send_same_user_pipe_message(test_pipe, "APPLY:" + dl_ok);
            if (!sent) Sleep(25);
        }
        {
            std::unique_lock<std::mutex> lk(pipe_mu);
            pipe_cv.wait_for(lk, std::chrono::milliseconds(500), [&]() { return !got_msg.empty(); });
        }
        srv.stop();
        if (!sent || got_msg != ("APPLY:" + dl_ok)) return 134;

        // Kiểm tra bảng tần số quét màn hình & độ phân giải Crosshair hex sanitizer
        if (gpp::sanitize_hex_color("javascript:alert(1)") != "#00F5A0") return 135;
        if (gpp::sanitize_hex_color("#FF4655") != "#FF4655") return 136;
        (void)gpp::enumerate_supported_refresh_rates();
    }

    // 9. Kiểm thử lõi DWM Magnification TLS & WDDM FPS thực tế (bỏ qua DWM nếu chạy trên runner CI không màn hình)
    gpp::ConfigManager cfg;
    if (!ci_headless) {
        gpp::HybridColorEngine ce;
        Sleep(80);
        if (!ce.dwm_ready()) return 12;
        if (ce.active_backend_label("dwm") != "DWM 5×5 GPU") return 137;
        ce.apply(1.50f, 1.05f, 0.0f, 0.0f, "dwm", true);
        Sleep(40);
        ce.reset_to_identity(true);
        ce.shutdown();
    }

    gpp::WddmFpsSampler wddm;
    wddm.tick_100ms();
    Sleep(120);
    wddm.tick_100ms();
    return 0;
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR lpCmdLine, int) {
    // P0.1: Khóa cứng thứ tự tìm kiếm DLL chỉ trong System32 trước khi nạp bất kỳ mô-đun nào!
    gpp::sec::init_process_dll_mitigations();

    // Bật Per-Monitor DPI v2 ngay từ đầu tiến trình trước khi tạo bất kỳ cửa sổ Win32 nào (tránh lệch kích thước WebView2)
    {
        auto u32 = gpp::sec::SecureLibrary::load_system(L"user32.dll");
        using SetDpiCtx_t = BOOL(WINAPI*)(HANDLE);
        if (auto fn = u32.get_proc<SetDpiCtx_t>("SetProcessDpiAwarenessContext")) {
            fn(reinterpret_cast<HANDLE>(static_cast<intptr_t>(-4)));
        }
    }

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv && argc >= 2 && std::wcscmp(argv[1], L"--apply-update") == 0) {
        int rc = run_apply_update_helper(argc, argv);
        LocalFree(argv);
        return rc;
    }
    std::string startup_deeplink_code;
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            if (std::wcscmp(argv[i], L"--uri") == 0 && i + 1 < argc) {
                startup_deeplink_code = gpp::sec::parse_gamepp_deep_link_uri(gpp::wide_to_utf8(argv[i + 1]));
                break;
            }
            std::string arg_u8 = gpp::wide_to_utf8(argv[i]);
            if (arg_u8.size() > 15 && gpp::to_lower_ascii(arg_u8.substr(0, 9)) == "gamepp://") {
                startup_deeplink_code = gpp::sec::parse_gamepp_deep_link_uri(arg_u8);
                break;
            }
        }
        LocalFree(argv);
    }

    std::wstring cmd_args = lpCmdLine ? lpCmdLine : L"";
    if (cmd_args.find(L"--self-test") != std::wstring::npos) {
        bool ci_mode = (cmd_args.find(L"--ci") != std::wstring::npos);
        return run_automated_self_test(ci_mode);
    }
    bool start_minimized = (cmd_args.find(L"--minimized") != std::wstring::npos);

    UINT ipc_show_msg = RegisterWindowMessageW(L"GamePlusPlus_ShowSettings_Msg");
    std::wstring pipe_name = gpp::sec::build_same_user_pipe_name();
    HANDLE hMutex = CreateMutexW(nullptr, TRUE, L"Local\\GamePlusPlus_SingleInstance_Mutex_v2");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (!startup_deeplink_code.empty()) {
            gpp::sec::send_same_user_pipe_message(pipe_name, "APPLY:" + startup_deeplink_code);
        } else if (ipc_show_msg != 0) {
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
        g_emergency_booster = &ctx.env_booster;
        SetConsoleCtrlHandler(console_ctrl_handler, TRUE);
        std::atexit(emergency_reset_color);

        if (ctx.cfg_mgr.snapshot().deep_link_enabled) {
            gpp::register_gamepp_uri_scheme(true);
        }

        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = tray_wnd_proc;
        wc.hInstance = hInst;
        wc.lpszClassName = L"GamePlusPlus_TrayHost_v4";
        RegisterClassExW(&wc);

        HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Game++ Host", WS_OVERLAPPEDWINDOW,
                                    0, 0, 0, 0, nullptr, nullptr, hInst, &ctx);

        // Đăng ký nhận sự kiện mở khóa màn hình (Win+L -> WTS_SESSION_UNLOCK) để tự phục hồi ma trận màu DWM
        {
            auto wts = gpp::sec::SecureLibrary::load_system(L"wtsapi32.dll");
            using WtsReg_t = BOOL(WINAPI*)(HWND, DWORD);
            if (auto fn = wts.get_proc<WtsReg_t>("WTSRegisterSessionNotification")) {
                fn(hwnd, 0 /*NOTIFY_FOR_THIS_SESSION*/);
            }
        }

        ctx.hud_wnd.create(hInst);
        ctx.crosshair_wnd.create(hInst);
        ctx.add_or_restore_tray_icon();

        ctx.telemetry = std::make_unique<gpp::TelemetryEngine>(
            ctx.cfg_mgr,
            [hwnd](const std::string& /*exe*/, bool /*in_game*/) {
                PostMessageW(hwnd, WM_RECOMPUTE_CLR, 0, 0);
            }
        );

        // P3.2: Per-Game Auto-Profile thuần sự kiện qua SetWinEventHook (EVENT_SYSTEM_FOREGROUND -> 0% CPU polling)
        g_fg_hook_telemetry = ctx.telemetry.get();
        ctx.fg_hook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
                                      fg_win_event_proc, 0, 0,
                                      WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);

        // P3.2: Lắng nghe Deep Link gamepp://apply/<GPP-Code> qua Named Pipe có ACL chỉ cho chính user hiện tại
        ctx.pipe_server = std::make_unique<gpp::sec::SameUserPipeServer>(
            pipe_name,
            [&ctx, hwnd](const std::string& msg) {
                if (msg.rfind("APPLY:", 0) == 0) {
                    std::string code = gpp::sec::parse_gamepp_deep_link_uri("gamepp://apply/" + msg.substr(6));
                    if (!code.empty() && IsWindow(hwnd)) {
                        {
                            std::lock_guard<std::mutex> lk(ctx.deeplink_mu);
                            ctx.pending_deeplink_code = code;
                        }
                        PostMessageW(hwnd, WM_DEEP_LINK, 0, 0);
                    }
                }
            }
        );
        ctx.pipe_server->start();

        ctx.hotkeys = std::make_unique<gpp::HotkeyManager>(
            ctx.cfg_mgr,
            [hwnd](const std::string& act) {
                int code = 0;
                if (act == "toggle_filter") code = 1;
                else if (act == "toggle_hud") code = 2;
                else if (act == "screenshot") code = 3;
                else if (act == "sat_up") code = 4;
                else if (act == "sat_down") code = 5;
                else if (act == "panic_reset") code = 6;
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
        if (!startup_deeplink_code.empty()) {
            ctx.apply_validated_deeplink_code(startup_deeplink_code);
        }
        SetTimer(hwnd, 1, 500, nullptr);

        // Kiểm tra cập nhật nền lịch sự sau 3.5 giây nếu người dùng bật
        if (ctx.cfg_mgr.snapshot().auto_check_updates) {
            std::thread([&ctx, hwnd]() {
                Sleep(3500);
                if (!IsWindow(hwnd)) return;
                auto cfg = ctx.cfg_mgr.snapshot();
                auto upd = gpp::check_github_update();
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
        g_emergency_booster = nullptr;
        g_fg_hook_telemetry = nullptr;
    }

    Gdiplus::GdiplusShutdown(gdiplusToken);
    if (hMutex) {
        ReleaseMutex(hMutex);
        CloseHandle(hMutex);
    }
    return exit_code;
}
