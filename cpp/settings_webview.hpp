#pragma once
// settings_webview.hpp — Trình quản lý cửa sổ Cài đặt On-Demand cho Game++ v4.0 (By NgNamm)
// - Chỉ khởi tạo WebView2 khi người dùng mở bảng điều khiển.
// - Đồng bộ thanh tiêu đề gốc Windows 11 (DWM Immersive Dark/Light + Caption Color) khớp 100% với giao diện bên trong.
// - Khi đóng cửa sổ (X): hủy hoàn toàn WebView2 Controller & giải phóng Working Set RAM về mức ~5 MB chạy ngầm!

#include "common.hpp"
#include "color_engine.hpp"
#include "telemetry_engine.hpp"
#include "hud_window.hpp"
#include "features_io.hpp"
#include "ui_html.hpp"

#include <commdlg.h>
#include <dwmapi.h>
#include <psapi.h>
#include "webview.h"

namespace gpp {

enum class FilterMode { Auto = 0, ForceOn = 1, ForceOff = 2 };

inline std::string filter_mode_to_str(FilterMode m) {
    if (m == FilterMode::ForceOn) return "force_on";
    if (m == FilterMode::ForceOff) return "force_off";
    return "auto";
}

inline FilterMode str_to_filter_mode(const std::string& s) {
    if (s == "force_on") return FilterMode::ForceOn;
    if (s == "force_off") return FilterMode::ForceOff;
    return FilterMode::Auto;
}

inline double current_process_ram_mb() {
    PROCESS_MEMORY_COUNTERS pmc{};
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
        return (double)pmc.WorkingSetSize / (1024.0 * 1024.0);
    }
    return 0.0;
}

inline void sync_win11_window_chrome(HWND hwnd, bool is_dark) {
    if (!hwnd) return;
    BOOL dark_flag = is_dark ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &dark_flag, sizeof(dark_flag));

    // Bo góc chuẩn Windows 11 (DWMWCP_ROUND = 2)
    DWORD corner = 2;
    DwmSetWindowAttribute(hwnd, 33 /*DWMWA_WINDOW_CORNER_PREFERENCE*/, &corner, sizeof(corner));

    // Đồng bộ màu thanh tiêu đề tiệp 100% với nền Sidebar (#0F1624 ở Dark, #FFFFFF ở Light)
    COLORREF cap_col = is_dark ? RGB(15, 22, 36) : RGB(255, 255, 255);
    COLORREF txt_col = is_dark ? RGB(248, 250, 252) : RGB(15, 23, 42);
    DwmSetWindowAttribute(hwnd, 35 /*DWMWA_CAPTION_COLOR*/, &cap_col, sizeof(cap_col));
    DwmSetWindowAttribute(hwnd, 36 /*DWMWA_TEXT_COLOR*/, &txt_col, sizeof(txt_col));
}

inline bool copy_utf8_to_clipboard(const std::string& text) {
    std::wstring w = utf8_to_wide(text);
    size_t bytes = (w.size() + 1) * sizeof(wchar_t);
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!hMem) return false;
    void* ptr = GlobalLock(hMem);
    if (!ptr) { GlobalFree(hMem); return false; }
    std::memcpy(ptr, w.c_str(), bytes);
    GlobalUnlock(hMem);

    if (OpenClipboard(nullptr)) {
        EmptyClipboard();
        if (SetClipboardData(CF_UNICODETEXT, hMem)) {
            CloseClipboard();
            return true;
        }
        CloseClipboard();
    }
    GlobalFree(hMem);
    return false;
}

struct AppRuntimeBridge {
    ConfigManager* cfg_mgr = nullptr;
    HybridColorEngine* color = nullptr;
    TelemetryEngine* telemetry = nullptr;
    LayeredHudWindow* hud = nullptr;
    HotkeyManager* hotkeys = nullptr;

    std::function<FilterMode()> get_filter_mode;
    std::function<void(FilterMode)> set_filter_mode;
    std::function<void()> recompute_color;
    std::function<void()> request_quit;
};

class OnDemandSettingsWindow {
public:
    explicit OnDemandSettingsWindow(AppRuntimeBridge bridge) : br_(std::move(bridge)) {
        presets_ = load_local_or_builtin_presets();
    }

    ~OnDemandSettingsWindow() {
        close_and_wait();
    }

    bool is_open() const { return is_open_.load(); }

    void open_or_focus() {
        HWND existing = hwnd_.load();
        if (is_open_.load() && existing && IsWindow(existing)) {
            if (IsIconic(existing)) ShowWindow(existing, SW_RESTORE);
            ShowWindow(existing, SW_SHOW);
            SetForegroundWindow(existing);
            return;
        }

        std::lock_guard<std::mutex> lk(thread_mu_);
        if (is_open_.load()) return;
        if (worker_.joinable()) worker_.join();

        is_open_.store(true);
        worker_ = std::thread([this]() { run_ui_session(); });
    }

    void close_and_wait() {
        HWND h = hwnd_.load();
        if (h && IsWindow(h)) {
            PostMessageW(h, WM_CLOSE, 0, 0);
        }
        std::lock_guard<std::mutex> lk(thread_mu_);
        if (worker_.joinable()) worker_.join();
    }

private:
    static std::string serialize_telemetry(const TelemetrySnapshot& t) {
        char buf[640];
        std::snprintf(
            buf, sizeof(buf),
            "{\"fps\":%d,\"fps_1p_low\":%d,\"frametime_ms\":%.2f,"
            "\"cpu_load\":%.1f,\"cpu_temp\":%.1f,"
            "\"gpu_name\":\"%s\",\"gpu_load\":%.1f,\"gpu_temp\":%.1f,"
            "\"vram_used_mb\":%d,\"vram_total_mb\":%d,\"gpu_power_w\":%.1f,"
            "\"ram_used_gb\":%.2f,\"ram_total_gb\":%.2f,\"ram_percent\":%.0f,"
            "\"refresh_rate_hz\":%d,\"foreground_exe\":\"%s\",\"in_whitelisted_game\":%s}",
            t.fps, t.fps_1p_low, t.frametime_ms,
            t.cpu_load, t.cpu_temp,
            json_escape(t.gpu_name).c_str(), t.gpu_load, t.gpu_temp,
            t.vram_used_mb, t.vram_total_mb, t.gpu_power_w,
            t.ram_used_gb, t.ram_total_gb, t.ram_percent,
            t.refresh_rate_hz, json_escape(t.foreground_exe).c_str(),
            t.in_whitelisted_game ? "true" : "false"
        );
        return buf;
    }

    static std::string serialize_history(const std::vector<HistoryPoint>& hist) {
        std::ostringstream o;
        o << "[";
        for (size_t i = 0; i < hist.size(); ++i) {
            if (i > 0) o << ",";
            char b[128];
            std::snprintf(b, sizeof(b), "{\"fps\":%d,\"cpu_load\":%.1f,\"gpu_temp\":%.1f}",
                          hist[i].fps, hist[i].cpu_load, hist[i].gpu_temp);
            o << b;
        }
        o << "]";
        return o.str();
    }

    static std::string serialize_session(const SessionSummary& s) {
        if (!s.has_data) return "{\"has_data\":false}";
        char b[384];
        std::snprintf(
            b, sizeof(b),
            "{\"has_data\":true,\"game_exe\":\"%s\",\"duration_sec\":%d,"
            "\"avg_fps\":%d,\"max_fps\":%d,\"low_1p_fps\":%d,"
            "\"max_gpu_temp\":%.1f,\"max_cpu_temp\":%.1f,\"ended_at\":\"%s\"}",
            json_escape(s.game_exe).c_str(), s.duration_sec,
            s.avg_fps, s.max_fps, s.low_1p_fps,
            s.max_gpu_temp, s.max_cpu_temp, json_escape(s.ended_at).c_str()
        );
        return b;
    }

    static std::string serialize_presets(const std::vector<CommunityPreset>& list) {
        std::ostringstream o;
        o << "[";
        for (size_t i = 0; i < list.size(); ++i) {
            if (i > 0) o << ",";
            const auto& p = list[i];
            char b[512];
            std::snprintf(
                b, sizeof(b),
                "{\"id\":\"%s\",\"name_vi\":\"%s\",\"name_en\":\"%s\",\"tag\":\"%s\","
                "\"saturation\":%.2f,\"contrast\":%.2f,\"brightness\":%.2f,\"warmth\":%.2f}",
                json_escape(p.id).c_str(), json_escape(p.name_vi).c_str(),
                json_escape(p.name_en).c_str(), json_escape(p.tag).c_str(),
                p.saturation, p.contrast, p.brightness, p.warmth
            );
            o << b;
        }
        o << "]";
        return o.str();
    }

    static std::string serialize_hk_statuses(const std::map<std::string, std::string>& st) {
        std::ostringstream o;
        o << "{";
        size_t i = 0;
        for (const auto& kv : st) {
            if (i++ > 0) o << ",";
            o << "\"" << json_escape(kv.first) << "\":\"" << json_escape(kv.second) << "\"";
        }
        o << "}";
        return o.str();
    }

    static std::string serialize_running_apps(const std::vector<RunningAppEntry>& apps) {
        std::ostringstream o;
        o << "[";
        for (size_t i = 0; i < apps.size(); ++i) {
            if (i > 0) o << ",";
            o << "{\"exe\":\"" << json_escape(apps[i].exe)
              << "\",\"title\":\"" << json_escape(apps[i].title) << "\"}";
        }
        o << "]";
        return o.str();
    }

    std::string build_engine_badge_label(const AppConfig& cfg) const {
        if (cfg.color_backend == "nvapi" && br_.color->nvapi_supported()) {
            return "NVAPI Hardware";
        }
        return "DWM 5×5 GPU";
    }

    void run_ui_session() {
        {
            webview::webview w(false, nullptr);
            HWND hwnd = static_cast<HWND>(w.window());
            if (!hwnd) {
                is_open_.store(false);
                int ans = MessageBoxW(
                    nullptr,
                    L"Máy tính chưa cài đặt Microsoft Edge WebView2 Runtime.\n"
                    L"Các tính năng chạy ngầm (Lọc Màu, HUD GDI+, Phím tắt) vẫn đang hoạt động bình thường dưới Khay hệ thống!\n\n"
                    L"Bạn có muốn mở trang tải WebView2 chính thức của Microsoft không?",
                    L"Game++ v4.0 — By NgNamm",
                    MB_YESNO | MB_ICONINFORMATION
                );
                if (ans == IDYES) {
                    ShellExecuteW(nullptr, L"open", L"https://go.microsoft.com/fwlink/p/?LinkId=2124703", nullptr, nullptr, SW_SHOWNORMAL);
                }
                return;
            }

            hwnd_.store(hwnd);
            AppConfig init_cfg = br_.cfg_mgr->snapshot();
            sync_win11_window_chrome(hwnd, init_cfg.theme != "light");

            w.set_title("Game++ v4.0 — Pro Gaming Display & HUD Suite (By NgNamm)");
            w.set_size(860, 580, WEBVIEW_HINT_MIN);
            w.set_size(1060, 700, WEBVIEW_HINT_NONE);

            // Căn giữa cửa sổ trên màn hình chính
            RECT rc{};
            GetWindowRect(hwnd, &rc);
            int ww = rc.right - rc.left;
            int wh = rc.bottom - rc.top;
            int sx = (GetSystemMetrics(SM_CXSCREEN) - ww) / 2;
            int sy = std::max(24, (GetSystemMetrics(SM_CYSCREEN) - wh) / 2);
            SetWindowPos(hwnd, nullptr, sx, sy, 0, 0, SWP_NOSIZE | SWP_NOZORDER);

            // 1. Gói dữ liệu khởi tạo toàn diện
            w.bind("gppGetInitialPayload", [this](const std::string& /*req*/) -> std::string {
                AppConfig cfg = br_.cfg_mgr->snapshot();
                std::ostringstream o;
                o << "{"
                  << "\"config\":" << br_.cfg_mgr->to_json_string() << ","
                  << "\"telemetry\":" << serialize_telemetry(br_.telemetry->snapshot()) << ","
                  << "\"history\":" << serialize_history(br_.telemetry->history()) << ","
                  << "\"session\":" << serialize_session(br_.telemetry->last_session()) << ","
                  << "\"presets\":" << serialize_presets(presets_) << ","
                  << "\"running_apps\":" << serialize_running_apps(list_running_window_apps()) << ","
                  << "\"hotkey_status\":" << serialize_hk_statuses(br_.hotkeys->statuses()) << ","
                  << "\"nvapi_supported\":" << (br_.color->nvapi_supported() ? "true" : "false") << ","
                  << "\"nvapi_dll\":" << (br_.color->nvapi_dll_present() ? "true" : "false") << ","
                  << "\"startup_enabled\":" << (get_startup_registry_enabled() ? "true" : "false") << ","
                  << "\"raw_mouse\":" << (is_mouse_raw_precision_1to1() ? "true" : "false") << ","
                  << "\"filter_mode\":\"" << filter_mode_to_str(br_.get_filter_mode()) << "\","
                  << "\"filter_active\":" << (br_.color->is_filter_applied() ? "true" : "false") << ","
                  << "\"engine_label\":\"" << json_escape(build_engine_badge_label(cfg)) << "\","
                  << "\"ram_mb\":" << std::fixed << std::setprecision(1) << current_process_ram_mb()
                  << "}";
                return o.str();
            });

            // 2. Gói dữ liệu thời gian thực mỗi giây
            w.bind("gppPollLive", [this](const std::string& /*req*/) -> std::string {
                AppConfig cfg = br_.cfg_mgr->snapshot();
                std::ostringstream o;
                o << "{"
                  << "\"telemetry\":" << serialize_telemetry(br_.telemetry->snapshot()) << ","
                  << "\"history\":" << serialize_history(br_.telemetry->history()) << ","
                  << "\"session\":" << serialize_session(br_.telemetry->last_session()) << ","
                  << "\"filter_mode\":\"" << filter_mode_to_str(br_.get_filter_mode()) << "\","
                  << "\"filter_active\":" << (br_.color->is_filter_applied() ? "true" : "false") << ","
                  << "\"engine_label\":\"" << json_escape(build_engine_badge_label(cfg)) << "\","
                  << "\"live_sat\":" << std::fixed << std::setprecision(2) << cfg.saturation << ","
                  << "\"ram_mb\":" << std::fixed << std::setprecision(1) << current_process_ram_mb()
                  << "}";
                return o.str();
            });

            // 3. Điểm điều phối mọi thao tác người dùng
            w.bind("gppInvoke", [this, hwnd](const std::string& req) -> std::string {
                JsonVal arr;
                JsonParser jp(req);
                if (!jp.parse(arr) || !arr.is_arr() || arr.arr.empty() || !arr.arr[0].is_str()) {
                    return "{\"ok\":false}";
                }
                std::string act = arr.arr[0].str;
                JsonVal p = (arr.arr.size() > 1 && arr.arr[1].is_obj()) ? arr.arr[1] : JsonVal{};

                if (act == "set_theme") {
                    std::string th = (p.get_str("theme", "dark") == "light") ? "light" : "dark";
                    br_.cfg_mgr->update([&](AppConfig& c) { c.theme = th; }, true);
                    sync_win11_window_chrome(hwnd, th != "light");
                    return "{\"ok\":true}";
                }
                if (act == "set_language") {
                    std::string lg = (p.get_str("language", "vi") == "en") ? "en" : "vi";
                    br_.cfg_mgr->update([&](AppConfig& c) { c.language = lg; }, true);
                    return "{\"ok\":true}";
                }
                if (act == "set_filter_mode") {
                    br_.set_filter_mode(str_to_filter_mode(p.get_str("mode", "auto")));
                    return "{\"ok\":true}";
                }
                if (act == "update_color") {
                    bool do_save = p.get_bool("save", false);
                    br_.cfg_mgr->update([&](AppConfig& c) {
                        c.saturation = clampf((float)p.get_num("saturation", c.saturation), 1.0f, 2.2f);
                        c.contrast   = clampf((float)p.get_num("contrast", c.contrast), 0.8f, 1.5f);
                        c.brightness = clampf((float)p.get_num("brightness", c.brightness), -0.2f, 0.2f);
                        c.night_warmth_enabled = p.get_bool("night_warmth_enabled", c.night_warmth_enabled);
                        c.night_warmth = clampf((float)p.get_num("night_warmth", c.night_warmth), 0.0f, 1.0f);
                        std::string cb = p.get_str("color_backend", c.color_backend);
                        c.color_backend = (cb == "nvapi" && br_.color->nvapi_supported()) ? "nvapi" : "dwm";
                    }, do_save);
                    br_.recompute_color();
                    return "{\"ok\":true}";
                }
                if (act == "copy_text") {
                    copy_utf8_to_clipboard(p.get_str("text", ""));
                    return "{\"ok\":true}";
                }
                if (act == "apply_gpp_code") {
                    DecodedGppCode dec = decode_gpp_code(p.get_str("code", ""));
                    if (!dec.valid) return "{\"ok\":false}";
                    char b[256];
                    std::snprintf(
                        b, sizeof(b),
                        "{\"ok\":true,\"saturation\":%.2f,\"contrast\":%.2f,\"brightness\":%.2f,\"warmth\":%.2f,\"canonical\":\"%s\"}",
                        dec.saturation, dec.contrast, dec.brightness, dec.warmth, json_escape(dec.canonical).c_str()
                    );
                    return b;
                }
                if (act == "sync_presets") {
                    AppConfig cfg = br_.cfg_mgr->snapshot();
                    std::vector<CommunityPreset> fresh;
                    if (sync_cloud_presets(cfg.github_repo, fresh)) {
                        presets_ = std::move(fresh);
                        return "{\"ok\":true,\"presets\":" + serialize_presets(presets_) + "}";
                    }
                    return "{\"ok\":false}";
                }
                if (act == "refresh_running_apps") {
                    return "{\"ok\":true,\"apps\":" + serialize_running_apps(list_running_window_apps()) + "}";
                }
                if (act == "normalize_and_add_exe") {
                    std::string norm = normalize_exe_name(p.get_str("exe", ""));
                    if (norm.empty()) return "{\"ok\":false}";
                    br_.cfg_mgr->update([&](AppConfig& c) {
                        bool exists = false;
                        for (const auto& x : c.whitelist) {
                            if (to_lower_ascii(x) == to_lower_ascii(norm)) { exists = true; norm = x; break; }
                        }
                        if (!exists) c.whitelist.push_back(norm);
                        if (c.profiles.find(norm) == c.profiles.end()) {
                            c.profiles[norm] = GameProfile{false, c.saturation, c.contrast, c.brightness};
                        }
                    }, true);
                    br_.recompute_color();
                    JsonVal parsed_cfg;
                    JsonParser(br_.cfg_mgr->to_json_string()).parse(parsed_cfg);
                    AppConfig snap = br_.cfg_mgr->snapshot();
                    std::ostringstream o;
                    o << "{\"ok\":true,\"added\":\"" << json_escape(norm) << "\",\"whitelist\":[";
                    for (size_t i = 0; i < snap.whitelist.size(); ++i) {
                        if (i > 0) o << ",";
                        o << "\"" << json_escape(snap.whitelist[i]) << "\"";
                    }
                    o << "],\"profiles\":{";
                    size_t pi = 0;
                    for (const auto& kv : snap.profiles) {
                        if (pi++ > 0) o << ",";
                        char gb[160];
                        std::snprintf(gb, sizeof(gb), "\"%s\":{\"use_custom\":%s,\"saturation\":%.2f,\"contrast\":%.2f,\"brightness\":%.2f}",
                                      json_escape(kv.first).c_str(), kv.second.use_custom ? "true" : "false",
                                      kv.second.saturation, kv.second.contrast, kv.second.brightness);
                        o << gb;
                    }
                    o << "}}";
                    return o.str();
                }
                if (act == "browse_exe") {
                    wchar_t file_buf[MAX_PATH * 2] = {};
                    OPENFILENAMEW ofn{};
                    ofn.lStructSize = sizeof(ofn);
                    ofn.hwndOwner = hwnd;
                    ofn.lpstrFilter = L"Game Executables (*.exe)\0*.exe\0All Files (*.*)\0*.*\0";
                    ofn.lpstrFile = file_buf;
                    ofn.nMaxFile = MAX_PATH * 2;
                    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
                    if (GetOpenFileNameW(&ofn)) {
                        std::string ex = normalize_exe_name(wide_to_utf8(file_buf));
                        return "{\"ok\":true,\"exe\":\"" + json_escape(ex) + "\"}";
                    }
                    return "{\"ok\":false}";
                }
                if (act == "save_whitelist") {
                    br_.cfg_mgr->update([&](AppConfig& c) {
                        auto it_w = p.obj.find("whitelist");
                        if (it_w != p.obj.end() && it_w->second.is_arr()) {
                            c.whitelist.clear();
                            for (const auto& item : it_w->second.arr) {
                                if (item.is_str()) {
                                    std::string n = normalize_exe_name(item.str);
                                    if (!n.empty()) c.whitelist.push_back(n);
                                }
                            }
                        }
                        auto it_pr = p.obj.find("profiles");
                        if (it_pr != p.obj.end() && it_pr->second.is_obj()) {
                            for (const auto& kv : it_pr->second.obj) {
                                if (!kv.second.is_obj()) continue;
                                GameProfile gp;
                                gp.use_custom = kv.second.get_bool("use_custom", false);
                                gp.saturation = clampf((float)kv.second.get_num("saturation", c.saturation), 1.0f, 2.2f);
                                gp.contrast   = clampf((float)kv.second.get_num("contrast", c.contrast), 0.8f, 1.5f);
                                gp.brightness = clampf((float)kv.second.get_num("brightness", c.brightness), -0.2f, 0.2f);
                                c.profiles[kv.first] = gp;
                            }
                        }
                    }, true);
                    br_.recompute_color();
                    return "{\"ok\":true}";
                }
                if (act == "save_hud") {
                    br_.cfg_mgr->update([&](AppConfig& c) {
                        std::string hm = p.get_str("hud_mode", c.hud_mode);
                        c.hud_mode = (hm == "in_game" || hm == "off") ? hm : "always";
                        std::string hp = p.get_str("hud_position", c.hud_position);
                        c.hud_position = hp;
                        c.hud_opacity = clampf((float)p.get_num("hud_opacity", c.hud_opacity), 0.40f, 1.0f);
                        auto it_i = p.obj.find("hud_items");
                        if (it_i != p.obj.end() && it_i->second.is_obj()) {
                            const auto& ho = it_i->second;
                            c.hud_items.brand     = ho.get_bool("brand", true);
                            c.hud_items.fps       = ho.get_bool("fps", true);
                            c.hud_items.fps_low   = ho.get_bool("fps_low", false);
                            c.hud_items.frametime = ho.get_bool("frametime", false);
                            c.hud_items.cpu_temp  = ho.get_bool("cpu_temp", true);
                            c.hud_items.cpu_load  = ho.get_bool("cpu_load", true);
                            c.hud_items.gpu_temp  = ho.get_bool("gpu_temp", true);
                            c.hud_items.gpu_load  = ho.get_bool("gpu_load", true);
                            c.hud_items.ram       = ho.get_bool("ram", false);
                        }
                    }, true);
                    return "{\"ok\":true}";
                }
                if (act == "save_hotkeys") {
                    br_.cfg_mgr->update([&](AppConfig& c) {
                        c.hotkeys_enabled = p.get_bool("hotkeys_enabled", true);
                        auto it_h = p.obj.find("hotkeys");
                        if (it_h != p.obj.end() && it_h->second.is_obj()) {
                            for (auto& kv : c.hotkeys) {
                                auto f = it_h->second.obj.find(kv.first);
                                if (f != it_h->second.obj.end() && f->second.is_str()) {
                                    kv.second = f->second.str;
                                }
                            }
                        }
                    }, true);
                    br_.hotkeys->reload();
                    Sleep(45);
                    return "{\"ok\":true,\"statuses\":" + serialize_hk_statuses(br_.hotkeys->statuses()) + "}";
                }
                if (act == "take_screenshot") {
                    AppConfig cfg = br_.cfg_mgr->snapshot();
                    TelemetrySnapshot t = br_.telemetry->snapshot();
                    auto sr = capture_true_filter_screenshot(cfg, *br_.color, br_.hud, t.fps);
                    return std::string("{\"ok\":") + (sr.ok ? "true" : "false") +
                           ",\"path\":\"" + json_escape(sr.file_path) + "\"}";
                }
                if (act == "open_screenshots_dir") {
                    std::wstring dir = get_screenshots_folder();
                    ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                    return "{\"ok\":true}";
                }
                if (act == "save_system") {
                    bool want_startup = p.get_bool("start_with_windows", false);
                    set_startup_registry_enabled(want_startup);
                    br_.cfg_mgr->update([&](AppConfig& c) {
                        c.screenshot_clipboard = p.get_bool("screenshot_clipboard", true);
                        c.screenshot_watermark = p.get_bool("screenshot_watermark", true);
                        c.start_with_windows   = want_startup;
                        c.thermal_alert_enabled = p.get_bool("thermal_alert_enabled", true);
                        c.gpu_temp_limit_c = clampf((float)p.get_num("gpu_temp_limit_c", 85.0), 60.0f, 105.0f);
                        c.cpu_temp_limit_c = clampf((float)p.get_num("cpu_temp_limit_c", 92.0), 60.0f, 110.0f);
                    }, true);
                    return "{\"ok\":true}";
                }
                if (act == "set_mouse_raw") {
                    bool ok = set_mouse_raw_precision_1to1(p.get_bool("raw", true));
                    return ok ? "{\"ok\":true}" : "{\"ok\":false}";
                }
                if (act == "trim_ram") {
                    trim_working_set_ram_mb();
                    char b[64];
                    std::snprintf(b, sizeof(b), "{\"ok\":true,\"ram_mb\":%.1f}", current_process_ram_mb());
                    return b;
                }
                if (act == "check_update") {
                    AppConfig cfg = br_.cfg_mgr->snapshot();
                    UpdateCheckInfo u = check_github_update(cfg.github_repo);
                    char b[512];
                    std::snprintf(
                        b, sizeof(b),
                        "{\"checked\":%s,\"has_update\":%s,\"latest_version\":\"%s\","
                        "\"release_url\":\"%s\",\"download_url\":\"%s\"}",
                        u.checked ? "true" : "false",
                        u.has_update ? "true" : "false",
                        json_escape(u.latest_version).c_str(),
                        json_escape(u.release_url).c_str(),
                        json_escape(u.download_url).c_str()
                    );
                    return b;
                }
                if (act == "install_update") {
                    std::string url = p.get_str("url", "");
                    std::thread([this, url]() {
                        download_and_self_update(url, br_.request_quit);
                    }).detach();
                    return "{\"ok\":true}";
                }
                if (act == "open_url") {
                    std::string url = p.get_str("url", "");
                    if (url.rfind("https://", 0) == 0) {
                        ShellExecuteW(nullptr, L"open", utf8_to_wide(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                    }
                    return "{\"ok\":true}";
                }
                return "{\"ok\":false}";
            });

            w.set_html(build_settings_html());
            w.run();
        }

        // Ngay sau khi người dùng đóng cửa sổ Cài đặt (X):
        // WebView2 Controller đã Close() và hủy hoàn toàn -> ép giải phóng Working Set RAM về mức tối thiểu (~5 MB)!
        hwnd_.store(nullptr);
        is_open_.store(false);
        Sleep(160);
        trim_working_set_ram_mb();
    }

    AppRuntimeBridge br_;
    std::vector<CommunityPreset> presets_;
    std::mutex thread_mu_;
    std::thread worker_;
    std::atomic<HWND> hwnd_{nullptr};
    std::atomic<bool> is_open_{false};
};

} // namespace gpp
