#pragma once
// settings_webview.hpp — Trình quản lý cửa sổ Cài đặt On-Demand (P2 Lean Edition)
// - Sử dụng LeanWebViewWindow (ComPtr) + JsonBuilder (0 <sstream>/<iomanip>) + UI giải nén từ RCDATA (cabinet.dll).
// - Hủy hoàn toàn WebView2 Controller & trim Working Set RAM ngay khi đóng về System Tray.

#include "common.hpp"
#include "security_core.hpp"
#include "color_engine.hpp"
#include "telemetry_engine.hpp"
#include "hud_window.hpp"
#include "features_io.hpp"
#include "ui_html.hpp"
#include "webview2_host.hpp"

#include <commdlg.h>
#include <dwmapi.h>
#include <psapi.h>

namespace gpp {

enum class FilterMode { Auto = 0, ForceOn = 1, ForceOff = 2 };

inline std::string filter_mode_to_str(FilterMode m) {
    if (m == FilterMode::ForceOn) return "force_on";
    if (m == FilterMode::ForceOff) return "force_off";
    return "auto";
}

inline FilterMode str_to_filter_mode(std::string_view s) {
    if (s == "force_on") return FilterMode::ForceOn;
    if (s == "force_off") return FilterMode::ForceOff;
    return FilterMode::Auto;
}

inline bool is_allowed_ipc_action(std::string_view act) noexcept {
    static constexpr std::string_view kAllowed[] = {
        "set_theme", "set_language", "set_filter_mode", "update_color",
        "copy_text", "apply_gpp_code", "sync_presets", "refresh_running_apps",
        "normalize_and_add_exe", "browse_exe", "save_whitelist", "save_hud",
        "save_crosshair", "save_hotkeys", "take_screenshot", "open_screenshots_dir",
        "save_system", "save_pro_features", "reset_all_defaults",
        "set_mouse_raw", "trim_ram", "check_update", "install_update", "open_url"
    };
    for (std::string_view a : kAllowed) {
        if (act == a) return true;
    }
    return false;
}

inline float current_process_ram_mb() {
    PROCESS_MEMORY_COUNTERS pmc{};
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
        return static_cast<float>(static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0));
    }
    return 0.0f;
}

inline void sync_win11_window_chrome(HWND hwnd, bool is_dark) {
    if (!hwnd) return;
    BOOL dark_flag = is_dark ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, 20, &dark_flag, sizeof(dark_flag));
    DWORD corner = 2;
    DwmSetWindowAttribute(hwnd, 33, &corner, sizeof(corner));
    COLORREF cap_col = is_dark ? RGB(15, 22, 36) : RGB(255, 255, 255);
    COLORREF txt_col = is_dark ? RGB(248, 250, 252) : RGB(15, 23, 42);
    DwmSetWindowAttribute(hwnd, 35, &cap_col, sizeof(cap_col));
    DwmSetWindowAttribute(hwnd, 36, &txt_col, sizeof(txt_col));
}

inline bool copy_utf8_to_clipboard(std::string_view text) {
    if (text.size() > 4096) text = text.substr(0, 4096);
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
        presets_ = load_local_or_builtin_presets(br_.cfg_mgr ? br_.cfg_mgr->storage_dir() : get_appdata_gpp_dir());
    }

    ~OnDemandSettingsWindow() { close_and_wait(); }

    bool is_open() const noexcept { return is_open_.load(); }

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
        if (br_.telemetry) br_.telemetry->set_ui_active(true);
        worker_ = std::thread([this]() { run_ui_session(); });
    }

    void close_and_wait() {
        HWND h = hwnd_.load();
        if (h && IsWindow(h)) PostMessageW(h, WM_CLOSE, 0, 0);
        std::lock_guard<std::mutex> lk(thread_mu_);
        if (worker_.joinable()) worker_.join();
    }

private:
    static std::string serialize_telemetry(const TelemetrySnapshot& t) {
        JsonBuilder jb(384);
        jb.ch('{');
        jb.kv_int("fps", t.fps);
        jb.kv_int("fps_1p_low", t.fps_1p_low);
        jb.kv_float("frametime_ms", t.frametime_ms, 2);
        jb.kv_float("cpu_load", t.cpu_load, 1);
        jb.kv_float("cpu_temp", t.cpu_temp, 1);
        jb.kv_str("gpu_name", t.gpu_name);
        jb.kv_float("gpu_load", t.gpu_load, 1);
        jb.kv_float("gpu_temp", t.gpu_temp, 1);
        jb.kv_int("vram_used_mb", t.vram_used_mb);
        jb.kv_int("vram_total_mb", t.vram_total_mb);
        jb.kv_float("gpu_power_w", t.gpu_power_w, 1);
        jb.kv_float("ram_used_gb", t.ram_used_gb, 2);
        jb.kv_float("ram_total_gb", t.ram_total_gb, 2);
        jb.kv_float("ram_percent", t.ram_percent, 0);
        jb.kv_int("refresh_rate_hz", t.refresh_rate_hz);
        jb.kv_str("foreground_exe", t.foreground_exe);
        jb.kv_bool("in_whitelisted_game", t.in_whitelisted_game);
        jb.kv_bool("hdr_active", t.hdr_active);
        jb.kv_bool("night_light_active", t.night_light_active);
        jb.kv_bool("etw_active", t.etw_active);
        jb.kv_str("etw_status", t.etw_status, false);
        jb.ch('}');
        return jb.take();
    }

    static std::string serialize_history(const std::vector<HistoryPoint>& hist) {
        JsonBuilder jb(hist.size() * 48 + 16);
        jb.ch('[');
        for (size_t i = 0; i < hist.size(); ++i) {
            jb.comma_if(i > 0);
            jb.ch('{');
            jb.kv_int("fps", hist[i].fps);
            jb.kv_float("cpu_load", hist[i].cpu_load, 1);
            jb.kv_float("gpu_temp", hist[i].gpu_temp, 1, false);
            jb.ch('}');
        }
        jb.ch(']');
        return jb.take();
    }

    static std::string serialize_session(const SessionSummary& s) {
        if (!s.has_data) return "{\"has_data\":false}";
        JsonBuilder jb(256);
        jb.ch('{');
        jb.kv_bool("has_data", true);
        jb.kv_str("game_exe", s.game_exe);
        jb.kv_int("duration_sec", s.duration_sec);
        jb.kv_int("avg_fps", s.avg_fps);
        jb.kv_int("max_fps", s.max_fps);
        jb.kv_int("low_1p_fps", s.low_1p_fps);
        jb.kv_float("max_gpu_temp", s.max_gpu_temp, 1);
        jb.kv_float("max_cpu_temp", s.max_cpu_temp, 1);
        jb.kv_str("ended_at", s.ended_at, false);
        jb.ch('}');
        return jb.take();
    }

    static std::string serialize_presets(const std::vector<CommunityPreset>& list) {
        JsonBuilder jb(list.size() * 180 + 16);
        jb.ch('[');
        for (size_t i = 0; i < list.size(); ++i) {
            jb.comma_if(i > 0);
            const auto& p = list[i];
            jb.ch('{');
            jb.kv_str("id", p.id);
            jb.kv_str("name_vi", p.name_vi);
            jb.kv_str("name_en", p.name_en);
            jb.kv_str("tag", p.tag);
            jb.kv_float("saturation", p.saturation);
            jb.kv_float("contrast", p.contrast);
            jb.kv_float("brightness", p.brightness);
            jb.kv_float("warmth", p.warmth, 2, false);
            jb.ch('}');
        }
        jb.ch(']');
        return jb.take();
    }

    static std::string serialize_hk_statuses(const std::map<std::string, std::string>& st) {
        JsonBuilder jb(160);
        jb.ch('{');
        size_t i = 0;
        for (const auto& kv : st) {
            jb.comma_if(i++ > 0);
            jb.kv_str(kv.first, kv.second, false);
        }
        jb.ch('}');
        return jb.take();
    }

    static std::string serialize_running_apps(const std::vector<RunningAppEntry>& apps) {
        JsonBuilder jb(apps.size() * 80 + 16);
        jb.ch('[');
        for (size_t i = 0; i < apps.size(); ++i) {
            jb.comma_if(i > 0);
            jb.ch('{');
            jb.kv_str("exe", apps[i].exe);
            jb.kv_str("title", apps[i].title, false);
            jb.ch('}');
        }
        jb.ch(']');
        return jb.take();
    }

    std::string build_engine_badge_label(const AppConfig& cfg) const {
        return br_.color->active_backend_label(cfg.color_backend);
    }

    void run_ui_session() {
        {
            wv2::LeanWebViewWindow w(false);
            HWND hwnd = w.hwnd();
            if (!hwnd) {
                is_open_.store(false);
                if (br_.telemetry) br_.telemetry->set_ui_active(false);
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
            w.set_min_and_initial_size(860, 580, 1060, 700);

            w.bind("gppGetInitialPayload", [this](const std::string&) -> std::string {
                AppConfig cfg = br_.cfg_mgr->snapshot();
                JsonBuilder jb(4096);
                jb.ch('{');
                jb.kv_raw("config", br_.cfg_mgr->to_json_string());
                jb.kv_raw("telemetry", serialize_telemetry(br_.telemetry->snapshot()));
                jb.kv_raw("history", serialize_history(br_.telemetry->history()));
                jb.kv_raw("session", serialize_session(br_.telemetry->last_session()));
                jb.kv_raw("presets", serialize_presets(presets_));
                jb.kv_raw("running_apps", serialize_running_apps(list_running_window_apps()));
                jb.kv_raw("hotkey_status", serialize_hk_statuses(br_.hotkeys->statuses()));
                jb.kv_bool("nvapi_supported", br_.color->nvapi_supported());
                jb.kv_bool("nvapi_dll", br_.color->nvapi_dll_present());
                jb.kv_bool("adlx_supported", br_.color->adlx_supported());
                jb.kv_bool("adlx_dll", br_.color->adlx_dll_present());
                jb.kv_bool("igcl_supported", br_.color->igcl_supported());
                jb.kv_bool("igcl_dll", br_.color->igcl_dll_present());
                jb.kv_bool("deeplink_registered", is_gamepp_uri_scheme_registered());
                {
                    auto hz_list = enumerate_supported_refresh_rates();
                    jb.key("available_hz");
                    jb.ch('[');
                    for (size_t i = 0; i < hz_list.size(); ++i) {
                        jb.comma_if(i > 0);
                        jb.raw(fmt_int(hz_list[i]));
                    }
                    jb.raw("],");
                }
                jb.kv_bool("startup_enabled", get_startup_registry_enabled());
                jb.kv_bool("raw_mouse", is_mouse_raw_precision_1to1());
                jb.kv_str("filter_mode", filter_mode_to_str(br_.get_filter_mode()));
                jb.kv_bool("filter_active", br_.color->is_filter_applied());
                jb.kv_str("engine_label", build_engine_badge_label(cfg));
                jb.kv_bool("is_portable", br_.cfg_mgr->is_portable());
                jb.kv_str("config_path", wide_to_utf8(br_.cfg_mgr->config_path()));
                jb.kv_float("ram_mb", current_process_ram_mb(), 1, false);
                jb.ch('}');
                return jb.take();
            });

            w.bind("gppPollLive", [this](const std::string&) -> std::string {
                AppConfig cfg = br_.cfg_mgr->snapshot();
                JsonBuilder jb(2048);
                jb.ch('{');
                jb.kv_raw("telemetry", serialize_telemetry(br_.telemetry->snapshot()));
                jb.kv_raw("history", serialize_history(br_.telemetry->history()));
                jb.kv_raw("session", serialize_session(br_.telemetry->last_session()));
                jb.kv_str("filter_mode", filter_mode_to_str(br_.get_filter_mode()));
                jb.kv_bool("filter_active", br_.color->is_filter_applied());
                jb.kv_str("engine_label", build_engine_badge_label(cfg));
                jb.kv_float("live_sat", cfg.saturation, 2);
                jb.kv_float("ram_mb", current_process_ram_mb(), 1, false);
                jb.ch('}');
                return jb.take();
            });

            w.bind("gppInvoke", [this, hwnd](const std::string& req) -> std::string {
                if (req.size() > 65536) return "{\"ok\":false,\"err\":\"payload_too_large\"}";
                JsonVal arr;
                if (!JsonParser(req).parse(arr) || !arr.is_arr() || arr.arr.empty() || !arr.arr[0].is_str()) {
                    return "{\"ok\":false}";
                }
                const std::string& act = arr.arr[0].str;
                if (!is_allowed_ipc_action(act)) return "{\"ok\":false,\"err\":\"action_not_allowed\"}";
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
                        c.saturation = clampf(static_cast<float>(p.get_num("saturation", c.saturation)), 1.0f, 2.2f);
                        c.contrast   = clampf(static_cast<float>(p.get_num("contrast", c.contrast)), 0.8f, 1.5f);
                        c.brightness = clampf(static_cast<float>(p.get_num("brightness", c.brightness)), -0.2f, 0.2f);
                        c.night_warmth_enabled = p.get_bool("night_warmth_enabled", c.night_warmth_enabled);
                        c.night_warmth = clampf(static_cast<float>(p.get_num("night_warmth", c.night_warmth)), 0.0f, 1.0f);
                        std::string cb = p.get_str("color_backend", c.color_backend);
                        if (cb == "nvapi" || cb == "adlx" || cb == "igcl" || cb == "auto_hw" || cb == "dwm") {
                            c.color_backend = cb;
                        } else {
                            c.color_backend = "dwm";
                        }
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
                    JsonBuilder jb(160);
                    jb.ch('{');
                    jb.kv_bool("ok", true);
                    jb.kv_float("saturation", dec.saturation);
                    jb.kv_float("contrast", dec.contrast);
                    jb.kv_float("brightness", dec.brightness);
                    jb.kv_float("warmth", dec.warmth);
                    jb.kv_str("canonical", dec.canonical, false);
                    jb.ch('}');
                    return jb.take();
                }
                if (act == "sync_presets") {
                    std::vector<CommunityPreset> fresh;
                    if (sync_cloud_presets(fresh, br_.cfg_mgr->storage_dir())) {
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
                        if (!exists && c.whitelist.size() < 128) c.whitelist.push_back(norm);
                        if (c.profiles.find(norm) == c.profiles.end()) {
                            c.profiles[norm] = GameProfile{false, c.saturation, c.contrast, c.brightness};
                        }
                    }, true);
                    br_.recompute_color();
                    AppConfig snap = br_.cfg_mgr->snapshot();
                    JsonBuilder jb(512);
                    jb.ch('{');
                    jb.kv_bool("ok", true);
                    jb.kv_str("added", norm);
                    jb.key("whitelist"); jb.ch('[');
                    for (size_t i = 0; i < snap.whitelist.size(); ++i) {
                        jb.comma_if(i > 0);
                        jb.ch('"'); jb.raw(json_escape(snap.whitelist[i])); jb.ch('"');
                    }
                    jb.raw("],");
                    jb.key("profiles"); jb.ch('{');
                    size_t pi = 0;
                    for (const auto& kv : snap.profiles) {
                        jb.comma_if(pi++ > 0);
                        jb.key(kv.first); jb.ch('{');
                        jb.kv_bool("use_custom", kv.second.use_custom);
                        jb.kv_float("saturation", kv.second.saturation);
                        jb.kv_float("contrast", kv.second.contrast);
                        jb.kv_float("brightness", kv.second.brightness, 2, false);
                        jb.ch('}');
                    }
                    jb.raw("}}");
                    return jb.take();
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
                                if (c.whitelist.size() >= 128) break;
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
                                std::string k = normalize_exe_name(kv.first);
                                if (k.empty()) continue;
                                GameProfile gp;
                                gp.use_custom = kv.second.get_bool("use_custom", false);
                                gp.saturation = clampf(static_cast<float>(kv.second.get_num("saturation", c.saturation)), 1.0f, 2.2f);
                                gp.contrast   = clampf(static_cast<float>(kv.second.get_num("contrast", c.contrast)), 0.8f, 1.5f);
                                gp.brightness = clampf(static_cast<float>(kv.second.get_num("brightness", c.brightness)), -0.2f, 0.2f);
                                c.profiles[k] = gp;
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
                        if (hp == "top_left" || hp == "top_center" || hp == "top_right" ||
                            hp == "bottom_left" || hp == "bottom_center" || hp == "bottom_right") {
                            c.hud_position = hp;
                        }
                        c.hud_opacity = clampf(static_cast<float>(p.get_num("hud_opacity", c.hud_opacity)), 0.40f, 1.0f);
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
                    if (br_.telemetry) br_.telemetry->notify_config_changed();
                    return "{\"ok\":true}";
                }
                if (act == "save_crosshair") {
                    br_.cfg_mgr->update([&](AppConfig& c) {
                        c.crosshair.enabled = p.get_bool("enabled", c.crosshair.enabled);
                        c.crosshair.only_in_game = p.get_bool("only_in_game", c.crosshair.only_in_game);
                        std::string xs = p.get_str("style", c.crosshair.style);
                        if (xs == "cross" || xs == "dot" || xs == "t_cross" || xs == "circle_dot") c.crosshair.style = xs;
                        c.crosshair.color_hex = sanitize_hex_color(p.get_str("color_hex", c.crosshair.color_hex));
                        c.crosshair.size = static_cast<int>(clampf(static_cast<float>(p.get_num("size", c.crosshair.size)), 2.0f, 24.0f));
                        c.crosshair.thickness = static_cast<int>(clampf(static_cast<float>(p.get_num("thickness", c.crosshair.thickness)), 1.0f, 6.0f));
                        c.crosshair.gap = static_cast<int>(clampf(static_cast<float>(p.get_num("gap", c.crosshair.gap)), 0.0f, 16.0f));
                        c.crosshair.center_dot = p.get_bool("center_dot", c.crosshair.center_dot);
                        c.crosshair.outline = p.get_bool("outline", c.crosshair.outline);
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
                                    kv.second = f->second.str.substr(0, 48);
                                }
                            }
                        }
                    }, true);
                    br_.hotkeys->reload_sync();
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
                        c.gpu_temp_limit_c = clampf(static_cast<float>(p.get_num("gpu_temp_limit_c", 85.0)), 60.0f, 105.0f);
                        c.cpu_temp_limit_c = clampf(static_cast<float>(p.get_num("cpu_temp_limit_c", 92.0)), 60.0f, 110.0f);
                    }, true);
                    return "{\"ok\":true}";
                }
                if (act == "save_pro_features") {
                    bool want_dl = p.get_bool("deep_link_enabled", true);
                    register_gamepp_uri_scheme(want_dl);
                    br_.cfg_mgr->update([&](AppConfig& c) {
                        c.pro_etw_telemetry = p.get_bool("pro_etw_telemetry", c.pro_etw_telemetry);
                        c.auto_boost_hz     = p.get_bool("auto_boost_hz", c.auto_boost_hz);
                        c.target_game_hz    = static_cast<int>(clampf(static_cast<float>(p.get_num("target_game_hz", c.target_game_hz)), 0.0f, 540.0f));
                        c.auto_power_plan   = p.get_bool("auto_power_plan", c.auto_power_plan);
                        c.deep_link_enabled = want_dl;
                    }, true);
                    if (br_.telemetry) br_.telemetry->notify_config_changed();
                    br_.recompute_color();
                    return std::string("{\"ok\":true,\"deeplink_registered\":") +
                           (is_gamepp_uri_scheme_registered() ? "true}" : "false}");
                }
                if (act == "reset_all_defaults") {
                    br_.cfg_mgr->reset_to_defaults();
                    set_startup_registry_enabled(false);
                    register_gamepp_uri_scheme(true);
                    if (br_.hotkeys) br_.hotkeys->reload_sync();
                    if (br_.set_filter_mode) br_.set_filter_mode(FilterMode::Auto);
                    if (br_.telemetry) br_.telemetry->notify_config_changed();
                    if (br_.hud) br_.hud->invalidate();
                    if (br_.recompute_color) br_.recompute_color();
                    sync_win11_window_chrome(hwnd, true);
                    return "{\"ok\":true}";
                }
                if (act == "set_mouse_raw") {
                    return set_mouse_raw_precision_1to1(p.get_bool("raw", true)) ? "{\"ok\":true}" : "{\"ok\":false}";
                }
                if (act == "trim_ram") {
                    trim_working_set_ram_mb();
                    return "{\"ok\":true,\"ram_mb\":" + fmt_float(current_process_ram_mb(), 1) + "}";
                }
                if (act == "check_update") {
                    UpdateCheckInfo u = check_github_update();
                    {
                        std::lock_guard<std::mutex> lk(upd_mu_);
                        last_update_info_ = u;
                    }
                    JsonBuilder jb(220);
                    jb.ch('{');
                    jb.kv_bool("checked", u.checked);
                    jb.kv_bool("has_update", u.has_update);
                    jb.kv_str("latest_version", u.latest_version);
                    jb.kv_str("release_url", u.release_url, false);
                    jb.ch('}');
                    return jb.take();
                }
                if (act == "install_update") {
                    UpdateCheckInfo snap_upd;
                    {
                        std::lock_guard<std::mutex> lk(upd_mu_);
                        snap_upd = last_update_info_;
                    }
                    std::thread([this, snap_upd]() {
                        download_and_self_update(snap_upd, br_.request_quit);
                    }).detach();
                    return "{\"ok\":true}";
                }
                if (act == "open_url") {
                    std::string url = p.get_str("url", "");
                    if (sec::is_allowed_external_browser_url(url)) {
                        ShellExecuteW(nullptr, L"open", utf8_to_wide(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                        return "{\"ok\":true}";
                    }
                    return "{\"ok\":false,\"err\":\"url_not_allowed\"}";
                }
                return "{\"ok\":false}";
            });

            w.set_html(build_settings_html());
            w.run();
        }

        hwnd_.store(nullptr);
        is_open_.store(false);
        if (br_.telemetry) br_.telemetry->set_ui_active(false);
        trim_working_set_ram_mb();
    }

    AppRuntimeBridge br_;
    std::vector<CommunityPreset> presets_;
    std::mutex upd_mu_;
    UpdateCheckInfo last_update_info_;
    std::mutex thread_mu_;
    std::thread worker_;
    std::atomic<HWND> hwnd_{nullptr};
    std::atomic<bool> is_open_{false};
};

} // namespace gpp
