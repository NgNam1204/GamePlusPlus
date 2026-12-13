#pragma once
// features_io.hpp — Chụp ảnh chuẩn màu C++ (<2ms), Phím tắt động RegisterHotKey,
// Thư viện Preset Cộng đồng, Tự động cập nhật WinHTTP bảo mật P0 (Ed25519 + Fail-Closed + Allowlist Redirect)
// & Tối ưu hệ thống cho Game++ v4.0 (By NgNamm).

#include "common.hpp"
#include "security_core.hpp"
#include "color_engine.hpp"
#include "hud_window.hpp"
#include <winhttp.h>
#include <shellapi.h>
#include <charconv>

namespace gpp {

// ---------------------------------------------------------------------------
// 1. Khởi động cùng Windows (Registry HKCU\...\Run) & Chuột Raw 1:1 Esports
// ---------------------------------------------------------------------------
inline bool get_startup_registry_enabled() {
    HKEY hk = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_READ, &hk) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0, sz = 0;
    LONG st = RegQueryValueExW(hk, L"GamePlusPlus", nullptr, &type, nullptr, &sz);
    RegCloseKey(hk);
    return (st == ERROR_SUCCESS && sz > 0);
}

inline bool set_startup_registry_enabled(bool enable) {
    HKEY hk = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_SET_VALUE, &hk) != ERROR_SUCCESS) {
        return false;
    }
    LONG st = ERROR_SUCCESS;
    if (enable) {
        std::wstring cmd = L"\"" + get_exe_path() + L"\" --minimized";
        st = RegSetValueExW(hk, L"GamePlusPlus", 0, REG_SZ,
                            reinterpret_cast<const BYTE*>(cmd.c_str()),
                            static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
    } else {
        st = RegDeleteValueW(hk, L"GamePlusPlus");
        if (st == ERROR_FILE_NOT_FOUND) st = ERROR_SUCCESS;
    }
    RegCloseKey(hk);
    return st == ERROR_SUCCESS;
}

inline bool is_mouse_raw_precision_1to1() {
    int params[3] = {0, 0, 0};
    if (!SystemParametersInfoW(SPI_GETMOUSE, 0, params, 0)) return false;
    return params[2] == 0;
}

inline bool set_mouse_raw_precision_1to1(bool raw_1to1) {
    int params[3] = {6, 10, raw_1to1 ? 0 : 1};
    SystemParametersInfoW(SPI_GETMOUSE, 0, params, 0);
    if (raw_1to1) {
        params[0] = 0; params[1] = 0; params[2] = 0;
    } else {
        params[0] = 6; params[1] = 10; params[2] = 1;
    }
    return SystemParametersInfoW(SPI_SETMOUSE, 0, params, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE) != 0;
}

inline int trim_working_set_ram_mb() {
    SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));
    return 0;
}

// ---------------------------------------------------------------------------
// 2. Chụp ảnh màn hình chuẩn màu đang bật (True-Filter Screenshot + Clipboard)
// ---------------------------------------------------------------------------
struct ScreenshotResult {
    bool ok = false;
    std::string file_path;
    bool copied_clipboard = false;
    std::string error;
};

inline bool get_png_encoder_clsid(CLSID& out_clsid) {
    UINT num = 0, size = 0;
    Gdiplus::GetImageEncodersSize(&num, &size);
    if (size == 0) return false;
    std::vector<uint8_t> buf(size);
    auto* infos = reinterpret_cast<Gdiplus::ImageCodecInfo*>(buf.data());
    Gdiplus::GetImageEncoders(num, size, infos);
    for (UINT i = 0; i < num; ++i) {
        if (std::wcscmp(infos[i].MimeType, L"image/png") == 0) {
            out_clsid = infos[i].Clsid;
            return true;
        }
    }
    return false;
}

inline std::wstring get_screenshots_folder() {
    wchar_t pic_dir[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_MYPICTURES, nullptr, 0, pic_dir))) {
        std::wstring dir = std::wstring(pic_dir) + L"\\Game++";
        CreateDirectoryW(dir.c_str(), nullptr);
        return dir;
    }
    std::wstring fallback = get_app_dir() + L"\\Screenshots";
    CreateDirectoryW(fallback.c_str(), nullptr);
    return fallback;
}

inline std::wstring get_private_updates_folder() {
    wchar_t local_app[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, local_app))) {
        std::wstring base = std::wstring(local_app) + L"\\GamePlusPlus";
        CreateDirectoryW(base.c_str(), nullptr);
        std::wstring upd = base + L"\\updates";
        CreateDirectoryW(upd.c_str(), nullptr);
        return upd;
    }
    return L"";
}

inline std::wstring pad2_w(int v) {
    wchar_t b[4] = {wchar_t(L'0' + (v / 10) % 10), wchar_t(L'0' + (v % 10)), L'\0', L'\0'};
    return b;
}

inline std::wstring fmt_fixed2_w(float v) {
    int scaled = static_cast<int>(std::lround(v * 100.0f));
    std::wstring s;
    if (scaled < 0) { s.push_back(L'-'); scaled = -scaled; }
    s += std::to_wstring(scaled / 100);
    s.push_back(L'.');
    s += pad2_w(scaled % 100);
    return s;
}

inline ScreenshotResult capture_true_filter_screenshot(
    const AppConfig& cfg,
    const HybridColorEngine& color_engine,
    LayeredHudWindow* hud_wnd,
    int current_fps
) {
    ScreenshotResult res;
    if (hud_wnd) {
        hud_wnd->hide_temporarily(true);
        Sleep(25);
    }

    int w = GetSystemMetrics(SM_CXSCREEN);
    int h = GetSystemMetrics(SM_CYSCREEN);
    if (w <= 0 || h <= 0) {
        if (hud_wnd) hud_wnd->hide_temporarily(false);
        res.error = "Invalid screen size";
        return res;
    }

    HDC hdcScreen = GetDC(nullptr);
    HDC hdcMem = CreateCompatibleDC(hdcScreen);

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP hbm = CreateDIBSection(hdcScreen, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!hbm || !bits) {
        if (hbm) DeleteObject(hbm);
        DeleteDC(hdcMem);
        ReleaseDC(nullptr, hdcScreen);
        if (hud_wnd) hud_wnd->hide_temporarily(false);
        res.error = "CreateDIBSection failed";
        return res;
    }

    HGDIOBJ oldObj = SelectObject(hdcMem, hbm);
    BitBlt(hdcMem, 0, 0, w, h, hdcScreen, 0, 0, SRCCOPY);

    if (hud_wnd) hud_wnd->hide_temporarily(false);

    const size_t total_px = static_cast<size_t>(w) * static_cast<size_t>(h);
    auto pixel_span = std::span<uint8_t>(static_cast<uint8_t*>(bits), total_px * 4);

    if (color_engine.is_filter_applied()) {
        ColorMatrix5x5 mat = color_engine.active_visual_matrix();
        apply_color_matrix_bgra(pixel_span, mat);
    }

    for (size_t i = 0; i < total_px; ++i) pixel_span[i * 4 + 3] = 255;

    if (cfg.screenshot_watermark) {
        Gdiplus::Graphics g(hdcMem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);

        std::wstring wtext = L"GAME++ · By NgNamm  |  ";
        if (current_fps > 0) {
            wtext += std::to_wstring(current_fps) + L" FPS  |  ";
        }
        wtext += L"S:" + fmt_fixed2_w(cfg.saturation) + L"  C:" + fmt_fixed2_w(cfg.contrast);

        Gdiplus::FontFamily fam(L"Segoe UI");
        Gdiplus::Font font(&fam, 13.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::RectF box;
        g.MeasureString(wtext.c_str(), -1, &font, Gdiplus::PointF(0, 0), &box);

        float bw = box.Width + 24.0f;
        float bh = 30.0f;
        float bx = static_cast<float>(w) - bw - 18.0f;
        float by = static_cast<float>(h) - bh - 18.0f;

        Gdiplus::SolidBrush bg(Gdiplus::Color(195, 11, 15, 25));
        Gdiplus::Pen brd(Gdiplus::Color(110, 99, 102, 241), 1.0f);
        g.FillRectangle(&bg, bx, by, bw, bh);
        g.DrawRectangle(&brd, bx, by, bw, bh);

        Gdiplus::SolidBrush fg(Gdiplus::Color(245, 241, 245, 249));
        g.DrawString(wtext.c_str(), -1, &font, Gdiplus::PointF(bx + 12.0f, by + 6.5f), &fg);
    }

    SYSTEMTIME st{};
    GetLocalTime(&st);
    std::wstring fname = L"\\GamePP_" + std::to_wstring(st.wYear) + pad2_w(st.wMonth) + pad2_w(st.wDay)
                       + L"_" + pad2_w(st.wHour) + pad2_w(st.wMinute) + pad2_w(st.wSecond) + L".png";
    std::wstring full_path = get_screenshots_folder() + fname;

    CLSID pngClsid{};
    if (get_png_encoder_clsid(pngClsid)) {
        Gdiplus::Bitmap bmp(w, h, w * 4, PixelFormat32bppARGB, static_cast<BYTE*>(bits));
        if (bmp.Save(full_path.c_str(), &pngClsid, nullptr) == Gdiplus::Ok) {
            res.ok = true;
            res.file_path = wide_to_utf8(full_path);
        }
    }

    if (cfg.screenshot_clipboard) {
        size_t row_bytes = static_cast<size_t>(w) * 4;
        size_t img_bytes = row_bytes * static_cast<size_t>(h);
        HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, sizeof(BITMAPINFOHEADER) + img_bytes);
        if (hMem) {
            uint8_t* dst = static_cast<uint8_t*>(GlobalLock(hMem));
            if (dst) {
                BITMAPINFOHEADER bih = bmi.bmiHeader;
                bih.biHeight = h;
                std::memcpy(dst, &bih, sizeof(bih));
                uint8_t* dst_px = dst + sizeof(bih);
                const uint8_t* src_px = static_cast<const uint8_t*>(bits);
                for (int y = 0; y < h; ++y) {
                    std::memcpy(dst_px + static_cast<size_t>(h - 1 - y) * row_bytes,
                                src_px + static_cast<size_t>(y) * row_bytes, row_bytes);
                }
                GlobalUnlock(hMem);
                if (OpenClipboard(nullptr)) {
                    EmptyClipboard();
                    if (SetClipboardData(CF_DIB, hMem)) {
                        res.copied_clipboard = true;
                        hMem = nullptr;
                    }
                    CloseClipboard();
                }
            }
            if (hMem) GlobalFree(hMem);
        }
    }

    SelectObject(hdcMem, oldObj);
    DeleteObject(hbm);
    DeleteDC(hdcMem);
    ReleaseDC(nullptr, hdcScreen);

    if (res.ok) MessageBeep(MB_OK);
    return res;
}

// ---------------------------------------------------------------------------
// 3. Trình quản lý Phím tắt toàn cục động (RegisterHotKey — Không Hook Bàn Phím)
// ---------------------------------------------------------------------------
class HotkeyManager {
public:
    explicit HotkeyManager(ConfigManager& cfg_mgr, std::function<void(const std::string&)> on_trigger)
        : cfg_mgr_(cfg_mgr), on_trigger_(std::move(on_trigger)) {
        worker_ = std::thread([this]() { loop(); });
    }

    ~HotkeyManager() { stop(); }

    void reload() {
        DWORD tid = thread_id_.load();
        if (tid != 0) PostThreadMessageW(tid, WM_APP + 10, 0, 0);
    }

    void reload_sync() {
        uint64_t target_gen = reload_gen_.load() + 1;
        reload();
        std::unique_lock<std::mutex> lk(mu_);
        cv_reloaded_.wait_for(lk, std::chrono::milliseconds(150), [this, target_gen]() {
            return reload_gen_.load() >= target_gen;
        });
    }

    void stop() {
        bool exp = false;
        if (!stopping_.compare_exchange_strong(exp, true)) return;
        DWORD tid = thread_id_.load();
        if (tid != 0) PostThreadMessageW(tid, WM_QUIT, 0, 0);
        if (worker_.joinable()) worker_.join();
    }

    std::map<std::string, std::string> statuses() const {
        std::lock_guard<std::mutex> lk(mu_);
        return status_map_;
    }

    static bool parse_combo(std::string_view raw, UINT& out_mods, UINT& out_vk) {
        out_mods = 0;
        out_vk = 0;
        std::string s = trim_str(raw);
        if (s.empty() || s.size() > 64) return false;

        std::vector<std::string> parts;
        std::string_view sv(s);
        while (!sv.empty()) {
            size_t pos = sv.find('+');
            std::string_view tok = (pos == std::string_view::npos) ? sv : sv.substr(0, pos);
            std::string t = trim_str(tok);
            if (!t.empty()) parts.push_back(std::move(t));
            if (pos == std::string_view::npos) break;
            sv.remove_prefix(pos + 1);
        }
        if (parts.empty()) return false;

        for (size_t i = 0; i + 1 < parts.size(); ++i) {
            std::string m = to_lower_ascii(parts[i]);
            if (m == "ctrl" || m == "control") out_mods |= MOD_CONTROL;
            else if (m == "alt") out_mods |= MOD_ALT;
            else if (m == "shift") out_mods |= MOD_SHIFT;
            else if (m == "win" || m == "meta") out_mods |= MOD_WIN;
            else return false;
        }

        std::string k = to_lower_ascii(parts.back());
        if (k.size() == 1) {
            char c = k[0];
            if (c >= 'a' && c <= 'z') out_vk = static_cast<UINT>(c - 'a' + 'A');
            else if (c >= '0' && c <= '9') out_vk = static_cast<UINT>(c);
        } else if (k[0] == 'f' && k.size() <= 3) {
            int fn = 0;
            auto [ptr, ec] = std::from_chars(k.data() + 1, k.data() + k.size(), fn);
            if (ec == std::errc() && ptr == k.data() + k.size() && fn >= 1 && fn <= 24) {
                out_vk = static_cast<UINT>(VK_F1 + fn - 1);
            }
        } else if (k == "up" || k == "arrowup") out_vk = VK_UP;
        else if (k == "down" || k == "arrowdown") out_vk = VK_DOWN;
        else if (k == "left" || k == "arrowleft") out_vk = VK_LEFT;
        else if (k == "right" || k == "arrowright") out_vk = VK_RIGHT;
        else if (k == "pageup" || k == "pgup") out_vk = VK_PRIOR;
        else if (k == "pagedown" || k == "pgdn") out_vk = VK_NEXT;
        else if (k == "home") out_vk = VK_HOME;
        else if (k == "end") out_vk = VK_END;
        else if (k == "insert" || k == "ins") out_vk = VK_INSERT;
        else if (k == "delete" || k == "del") out_vk = VK_DELETE;
        else if (k == "pause") out_vk = VK_PAUSE;
        else if (k == "printscreen" || k == "prtsc") out_vk = VK_SNAPSHOT;

        if (out_vk == 0) return false;
        if (out_mods == 0 && !(out_vk >= VK_F1 && out_vk <= VK_F24) && out_vk != VK_PAUSE && out_vk != VK_INSERT) {
            return false;
        }
        return true;
    }

private:
    static constexpr int kPanicHotkeyId = 99;

    void loop() {
        MSG dummy{};
        PeekMessageW(&dummy, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
        thread_id_.store(GetCurrentThreadId());

        // Phím tắt khẩn cấp luôn hoạt động: Ctrl+Alt+Shift+R -> lập tức đưa ma trận màu về Identity 1.0
        RegisterHotKey(nullptr, kPanicHotkeyId, MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_NOREPEAT, 'R');

        std::map<int, std::string> id_to_action;
        auto apply_registrations = [&]() {
            for (const auto& kv : id_to_action) UnregisterHotKey(nullptr, kv.first);
            id_to_action.clear();

            AppConfig cfg = cfg_mgr_.snapshot();
            std::map<std::string, std::string> st;

            if (!cfg.hotkeys_enabled) {
                for (const auto& kv : cfg.hotkeys) st[kv.first] = "disabled";
                std::lock_guard<std::mutex> lk(mu_);
                status_map_ = std::move(st);
                return;
            }

            int next_id = 100;
            for (const auto& kv : cfg.hotkeys) {
                const std::string& act = kv.first;
                const std::string& combo = kv.second;
                if (trim_str(combo).empty()) {
                    st[act] = "empty";
                    continue;
                }
                UINT mods = 0, vk = 0;
                if (!parse_combo(combo, mods, vk)) {
                    st[act] = "invalid";
                    continue;
                }
                int id = next_id++;
                if (RegisterHotKey(nullptr, id, mods | MOD_NOREPEAT, vk)) {
                    id_to_action[id] = act;
                    st[act] = "ok";
                } else {
                    st[act] = "conflict";
                }
            }
            std::lock_guard<std::mutex> lk(mu_);
            status_map_ = std::move(st);
            reload_gen_.fetch_add(1);
            cv_reloaded_.notify_all();
        };

        apply_registrations();

        MSG msg{};
        while (!stopping_.load() && GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (msg.message == WM_HOTKEY) {
                if (static_cast<int>(msg.wParam) == kPanicHotkeyId) {
                    if (on_trigger_) on_trigger_("panic_reset");
                    continue;
                }
                auto it = id_to_action.find(static_cast<int>(msg.wParam));
                if (it != id_to_action.end() && on_trigger_) {
                    on_trigger_(it->second);
                }
            } else if (msg.message == WM_APP + 10) {
                apply_registrations();
            }
        }

        UnregisterHotKey(nullptr, kPanicHotkeyId);
        for (const auto& kv : id_to_action) UnregisterHotKey(nullptr, kv.first);
    }

    ConfigManager& cfg_mgr_;
    std::function<void(const std::string&)> on_trigger_;
    mutable std::mutex mu_;
    std::condition_variable cv_reloaded_;
    std::atomic<uint64_t> reload_gen_{0};
    std::map<std::string, std::string> status_map_;
    std::atomic<DWORD> thread_id_{0};
    std::atomic<bool> stopping_{false};
    std::thread worker_;
};

// ---------------------------------------------------------------------------
// 4. WinHTTP HTTPS Hardened Client, Preset Cộng Đồng & Auto-Updater Ed25519
// ---------------------------------------------------------------------------
struct CommunityPreset {
    std::string id;
    std::string name_vi;
    std::string name_en;
    std::string tag;
    float saturation = 1.65f;
    float contrast = 1.05f;
    float brightness = 0.02f;
    float warmth = 0.0f;
    std::string author = "NgNamm";
};

inline std::vector<CommunityPreset> builtin_presets() {
    return {
        {"val_pro", "Valorant — Thi Đấu Rực Nét (Pro Esports)", "Valorant — Pro Competitive Vibrance", "VALPRO", 1.75f, 1.08f, 0.02f, 0.0f, "NgNamm"},
        {"val_dark_map", "Valorant — Sáng Góc Khuất (Bind / Lotus / Omen)", "Valorant — Dark Corners Boost (Bind / Lotus)", "VALDARK", 1.70f, 1.12f, 0.05f, 0.0f, "NgNamm"},
        {"val_antiglare", "Valorant — Chống Chói Nắng (Breeze / Abyss)", "Valorant — Anti-Glare Balanced (Breeze / Abyss)", "VALSUN", 1.60f, 1.04f, -0.02f, 0.0f, "NgNamm"},
        {"cs2_vibrance", "Counter-Strike 2 — Tách Nền Địch Cực Đại", "Counter-Strike 2 — Max Enemy Visibility", "CS2PRO", 1.82f, 1.10f, 0.03f, 0.0f, "NgNamm"},
        {"pubg_foliage", "PUBG / Battle Royale — Nhìn Rõ Trong Cỏ & Bóng Râm", "PUBG / Battle Royale — Foliage & Shadow Spotter", "PUBG", 1.62f, 1.14f, 0.04f, 0.0f, "NgNamm"},
        {"apex_track", "Apex Legends — Tương Phản Tốc Độ Cao", "Apex Legends — High-Speed Tracking", "APEX", 1.68f, 1.07f, 0.02f, 0.0f, "NgNamm"},
        {"aaa_cinema", "Game AAA / Wukong — Điện Ảnh Sâu Màu (Cinema)", "AAA Story / Wukong — Deep Cinema Contrast", "CINEMA", 1.30f, 1.12f, -0.01f, 0.0f, "NgNamm"},
        {"night_chill", "Đọc Tài Liệu / Ban Đêm — Dịu Mắt Chống Mỏi", "Night Reading / Coding — Warm Eye Comfort", "NIGHT", 1.00f, 0.96f, -0.02f, 0.42f, "NgNamm"}
    };
}

struct HttpResponse {
    int status_code = 0;
    std::string final_url;
    std::string body;
    bool redirect_blocked = false;
};

// Thực hiện HTTPS GET với kiểm tra chứng chỉ OS mặc định & duyệt Allowlist trên TỪNG bước Redirect!
inline HttpResponse winhttp_get_strict(
    std::wstring_view initial_url,
    sec::UrlPolicy policy,
    int timeout_ms = 8000,
    size_t max_bytes = 32 * 1024 * 1024
) {
    HttpResponse out;
    std::wstring current_url(initial_url);

    HINTERNET hSession = WinHttpOpen(L"GamePlusPlus-Native/4.0 (By NgNamm)",
                                     WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return out;

    WinHttpSetTimeouts(hSession, timeout_ms, timeout_ms, timeout_ms, timeout_ms * 3);
    // Tắt tự động redirect để tự tay xác thực domain HTTPS trên mọi hop 301/302/307/308
    DWORD no_redir = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    WinHttpSetOption(hSession, WINHTTP_OPTION_REDIRECT_POLICY, &no_redir, sizeof(no_redir));

    // Ép TLS 1.2 / 1.3 nếu hệ điều hành hỗ trợ
    DWORD tls_protos = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | 0x00002000 /*TLS 1.3*/;
    WinHttpSetOption(hSession, WINHTTP_OPTION_SECURE_PROTOCOLS, &tls_protos, sizeof(tls_protos));

    constexpr int kMaxRedirects = 5;
    for (int hop = 0; hop <= kMaxRedirects; ++hop) {
        auto parsed = sec::parse_and_validate_https_url(current_url, policy);
        if (!parsed.valid) {
            out.redirect_blocked = (hop > 0);
            out.status_code = 0;
            out.body.clear();
            break;
        }

        HINTERNET hConnect = WinHttpConnect(hSession, parsed.host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
        if (!hConnect) break;

        HINTERNET hReq = WinHttpOpenRequest(hConnect, L"GET", parsed.path.c_str(), nullptr,
                                            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                            WINHTTP_FLAG_SECURE);
        if (!hReq) {
            WinHttpCloseHandle(hConnect);
            break;
        }

        bool hop_redirect = false;
        std::wstring next_loc;

        if (WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(hReq, nullptr)) {
            DWORD status = 0, sz = sizeof(status);
            WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
            out.status_code = static_cast<int>(status);
            out.final_url = wide_to_utf8(current_url);

            if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
                DWORD loc_bytes = 0;
                WinHttpQueryHeaders(hReq, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX,
                                    nullptr, &loc_bytes, WINHTTP_NO_HEADER_INDEX);
                if (GetLastError() == ERROR_INSUFFICIENT_BUFFER && loc_bytes > 0 && loc_bytes <= 4096) {
                    std::wstring loc(loc_bytes / sizeof(wchar_t), L'\0');
                    if (WinHttpQueryHeaders(hReq, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX,
                                            loc.data(), &loc_bytes, WINHTTP_NO_HEADER_INDEX)) {
                        while (!loc.empty() && loc.back() == L'\0') loc.pop_back();
                        if (!loc.empty() && loc[0] == L'/') {
                            next_loc = L"https://" + parsed.host + loc;
                        } else {
                            next_loc = loc;
                        }
                        hop_redirect = true;
                    }
                }
            } else if (status == 200) {
                out.body.clear();
                DWORD avail = 0;
                while (WinHttpQueryDataAvailable(hReq, &avail) && avail > 0) {
                    if (out.body.size() + avail > max_bytes) break;
                    size_t cur = out.body.size();
                    out.body.resize(cur + avail);
                    DWORD read = 0;
                    if (!WinHttpReadData(hReq, out.body.data() + cur, avail, &read)) {
                        out.body.resize(cur);
                        break;
                    }
                    out.body.resize(cur + read);
                }
            }
        }

        WinHttpCloseHandle(hReq);
        WinHttpCloseHandle(hConnect);

        if (hop_redirect && !next_loc.empty()) {
            current_url = std::move(next_loc);
            continue;
        }
        break;
    }

    WinHttpCloseHandle(hSession);
    return out;
}

inline std::vector<CommunityPreset> parse_presets_json(std::string_view raw_json) {
    std::vector<CommunityPreset> list;
    JsonVal root;
    JsonParser p(raw_json);
    if (!p.parse(root) || !root.is_obj()) return list;
    auto it = root.obj.find("presets");
    if (it == root.obj.end() || !it->second.is_arr()) return list;

    constexpr size_t kMaxPresets = 64;
    for (const auto& item : it->second.arr) {
        if (list.size() >= kMaxPresets) break;
        if (!item.is_obj()) continue;
        CommunityPreset cp;
        cp.id      = item.get_str("id", "custom").substr(0, 32);
        cp.name_vi = item.get_str("name_vi", "Preset Cộng đồng").substr(0, 96);
        cp.name_en = item.get_str("name_en", "Community Preset").substr(0, 96);
        cp.tag     = item.get_str("tag", "GPP").substr(0, 12);
        cp.saturation = clampf(static_cast<float>(item.get_num("saturation", 1.65)), 1.0f, 2.2f);
        cp.contrast   = clampf(static_cast<float>(item.get_num("contrast", 1.05)), 0.8f, 1.5f);
        cp.brightness = clampf(static_cast<float>(item.get_num("brightness", 0.02)), -0.2f, 0.2f);
        cp.warmth     = clampf(static_cast<float>(item.get_num("warmth", 0.0)), 0.0f, 1.0f);
        cp.author     = item.get_str("author", "NgNamm").substr(0, 32);
        list.push_back(std::move(cp));
    }
    return list;
}

inline std::vector<CommunityPreset> load_local_or_builtin_presets(const std::wstring& storage_dir = get_appdata_gpp_dir()) {
    const std::wstring candidates[] = {
        storage_dir + L"\\community_presets.json",
        get_app_dir() + L"\\community_presets.json"
    };
    for (const auto& path : candidates) {
        std::string raw;
        if (read_file_bytes(path, raw)) {
            auto parsed = parse_presets_json(raw);
            if (!parsed.empty()) return parsed;
        }
    }
    return builtin_presets();
}

inline bool sync_cloud_presets(std::vector<CommunityPreset>& out_list, const std::wstring& storage_dir = get_appdata_gpp_dir()) {
    std::wstring url = L"https://raw.githubusercontent.com/" + utf8_to_wide(DEFAULT_GITHUB_REPO) + L"/main/community_presets.json";
    HttpResponse resp = winhttp_get_strict(url, sec::UrlPolicy::GitHubPresetsOnly, 6000, 512 * 1024);
    if (resp.status_code == 200 && !resp.body.empty()) {
        auto parsed = parse_presets_json(resp.body);
        if (!parsed.empty()) {
            write_file_atomic(storage_dir + L"\\community_presets.json", resp.body);
            out_list = std::move(parsed);
            return true;
        }
    }
    return false;
}

inline int compare_semver(std::string_view a, std::string_view b) {
    auto split_ver = [](std::string_view s) {
        std::array<int, 3> nums = {0, 0, 0};
        if (!s.empty() && (s.front() == 'v' || s.front() == 'V')) s.remove_prefix(1);
        size_t idx = 0;
        while (!s.empty() && idx < 3) {
            size_t dot = s.find('.');
            std::string_view part = (dot == std::string_view::npos) ? s : s.substr(0, dot);
            int val = 0;
            std::from_chars(part.data(), part.data() + part.size(), val);
            nums[idx++] = std::max(0, val);
            if (dot == std::string_view::npos) break;
            s.remove_prefix(dot + 1);
        }
        return nums;
    };
    auto va = split_ver(a);
    auto vb = split_ver(b);
    for (int i = 0; i < 3; ++i) {
        if (va[i] != vb[i]) return (va[i] > vb[i]) ? 1 : -1;
    }
    return 0;
}

inline bool is_valid_release_tag(std::string_view tag) noexcept {
    if (tag.empty() || tag.size() > 24) return false;
    size_t i = (tag[0] == 'v' || tag[0] == 'V') ? 1 : 0;
    if (i >= tag.size()) return false;
    int dots = 0;
    for (; i < tag.size(); ++i) {
        char c = tag[i];
        if (c == '.') { ++dots; continue; }
        if (c < '0' || c > '9') return false;
    }
    return dots >= 1 && dots <= 2;
}

struct UpdateCheckInfo {
    bool checked = false;
    bool has_update = false;
    std::string latest_version = APP_VERSION;
    std::string tag;
    std::string release_url;
    std::string download_url;
    std::string sig_url;
    std::string error;
};

inline UpdateCheckInfo check_github_update() {
    UpdateCheckInfo info;
    const std::string repo = DEFAULT_GITHUB_REPO;
    info.release_url = "https://github.com/" + repo + "/releases/latest";

    std::wstring url = L"https://github.com/" + utf8_to_wide(repo) + L"/releases/latest";
    HttpResponse resp = winhttp_get_strict(url, sec::UrlPolicy::GitHubUpdateOnly, 7000, 16 * 1024);
    if (!resp.redirect_blocked && resp.status_code >= 200 && resp.status_code < 400 && !resp.final_url.empty()) {
        size_t pos = resp.final_url.find("/releases/tag/");
        if (pos != std::string::npos) {
            std::string tag = resp.final_url.substr(pos + 14);
            size_t q = tag.find_first_of("?#/");
            if (q != std::string::npos) tag = tag.substr(0, q);
            if (is_valid_release_tag(tag)) {
                info.checked = true;
                info.tag = tag;
                std::string clean_ver = (tag[0] == 'v' || tag[0] == 'V') ? tag.substr(1) : tag;
                info.latest_version = clean_ver;
                info.release_url = "https://github.com/" + repo + "/releases/tag/" + tag;
                info.download_url = "https://github.com/" + repo + "/releases/download/" + tag + "/Game++.exe";
                info.sig_url = "https://github.com/" + repo + "/releases/download/" + tag + "/Game++.exe.sig";
                info.has_update = (compare_semver(clean_ver, APP_VERSION) > 0);
                return info;
            }
        }
    }
    info.error = resp.redirect_blocked ? "Blocked untrusted redirect host" : "Unable to reach GitHub Releases";
    return info;
}

struct UpdateInstallResult {
    bool ok = false;
    std::string reason;
};

// Fail-Closed Ed25519 + SHA-256 Verified Updater (Lưu tại %LOCALAPPDATA%\GamePlusPlus\updates\, không dùng cmd.exe/.bat)
inline UpdateInstallResult download_and_self_update(
    const UpdateCheckInfo& verified_info,
    std::function<void()> request_app_quit
) {
    UpdateInstallResult out;
    if (!verified_info.checked || !verified_info.has_update || !is_valid_release_tag(verified_info.tag)) {
        out.reason = "invalid_update_metadata";
        return out;
    }

    auto open_release_page = [&]() {
        if (sec::is_allowed_external_browser_url(verified_info.release_url)) {
            ShellExecuteW(nullptr, L"open", utf8_to_wide(verified_info.release_url).c_str(),
                          nullptr, nullptr, SW_SHOWNORMAL);
        }
    };

    // Chính sách Fail-Closed: chưa có khóa công khai Ed25519 -> từ chối tự cài, mở trang Release kiểm tra SHA-256
    if (!sec::is_release_pubkey_configured()) {
        out.reason = "pubkey_not_configured_opened_release";
        open_release_page();
        return out;
    }

    std::wstring updates_dir = get_private_updates_folder();
    if (updates_dir.empty()) {
        out.reason = "updates_dir_unavailable";
        open_release_page();
        return out;
    }

    // 1. Tải chữ ký Ed25519 (.sig) trước
    HttpResponse sig_resp = winhttp_get_strict(utf8_to_wide(verified_info.sig_url),
                                               sec::UrlPolicy::GitHubUpdateOnly, 8000, 4096);
    if (sig_resp.status_code != 200 || sig_resp.body.empty()) {
        out.reason = "missing_ed25519_signature";
        open_release_page();
        return out;
    }

    std::array<uint8_t, 64> sig_bytes{};
    bool sig_parsed = false;
    if (sig_resp.body.size() == 64) {
        std::memcpy(sig_bytes.data(), sig_resp.body.data(), 64);
        sig_parsed = true;
    } else {
        std::string trimmed = trim_str(sig_resp.body);
        if (trimmed.size() == 128 && sec::hex_to_bytes(trimmed, sig_bytes)) {
            sig_parsed = true;
        }
    }
    if (!sig_parsed) {
        out.reason = "malformed_ed25519_signature";
        open_release_page();
        return out;
    }

    // 2. Tải binary Game++.exe vào %LOCALAPPDATA%\GamePlusPlus\updates\Game++.exe.part
    HttpResponse bin_resp = winhttp_get_strict(utf8_to_wide(verified_info.download_url),
                                               sec::UrlPolicy::GitHubUpdateOnly, 15000, 32 * 1024 * 1024);
    if (bin_resp.status_code != 200 || bin_resp.body.size() < 128 * 1024 ||
        bin_resp.body[0] != 'M' || bin_resp.body[1] != 'Z') {
        out.reason = "invalid_binary_download";
        open_release_page();
        return out;
    }

    std::wstring part_path = updates_dir + L"\\Game++.exe.part";
    std::wstring verified_path = updates_dir + L"\\Game++.exe.verified";
    DeleteFileW(part_path.c_str());

    auto bin_span = std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(bin_resp.body.data()), bin_resp.body.size());
    if (!write_file_bytes(part_path, bin_span)) {
        out.reason = "write_staging_failed";
        return out;
    }

    // 3. Xác minh chữ ký Ed25519 trên mã băm SHA-256 (Fail-Closed: sai chữ ký -> xóa file ngay lập tức!)
    if (!sec::verify_binary_ed25519_sha256(bin_span, sig_bytes)) {
        DeleteFileW(part_path.c_str());
        DeleteFileW(verified_path.c_str());
        out.reason = "signature_verification_failed";
        open_release_page();
        return out;
    }

    if (!MoveFileExW(part_path.c_str(), verified_path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(part_path.c_str());
        out.reason = "staging_move_failed";
        return out;
    }

    // 4. Khởi chạy trực tiếp bản binary đã xác thực với cờ --apply-update (Không qua cmd.exe/.bat!)
    std::wstring current_exe = get_exe_path();
    std::wstring cmdline = L"\"" + verified_path + L"\" --apply-update \"" + current_exe + L"\" "
                         + std::to_wstring(GetCurrentProcessId());
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(verified_path.c_str(), cmdline.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, updates_dir.c_str(), &si, &pi)) {
        out.reason = "launch_updater_helper_failed";
        return out;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    if (request_app_quit) request_app_quit();
    out.ok = true;
    out.reason = "updating";
    return out;
}

// ---------------------------------------------------------------------------
// P3.2: Tùy chọn tự chuyển Refresh Rate (Hz) & Power Plan khi vào/thoát game
// (Mặc định tắt; luôn lưu cấu hình gốc để khôi phục ngay khi thoát game/app)
// ---------------------------------------------------------------------------
inline std::vector<int> enumerate_supported_refresh_rates() {
    std::vector<int> rates;
    DEVMODEW cur{};
    cur.dmSize = sizeof(cur);
    if (!EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &cur)) return rates;

    DEVMODEW dm{};
    dm.dmSize = sizeof(dm);
    for (DWORD i = 0; EnumDisplaySettingsW(nullptr, i, &dm); ++i) {
        if (dm.dmPelsWidth == cur.dmPelsWidth &&
            dm.dmPelsHeight == cur.dmPelsHeight &&
            dm.dmBitsPerPel == cur.dmBitsPerPel &&
            dm.dmDisplayFrequency >= 30 && dm.dmDisplayFrequency <= 540) {
            int hz = static_cast<int>(dm.dmDisplayFrequency);
            if (std::find(rates.begin(), rates.end(), hz) == rates.end()) {
                rates.push_back(hz);
            }
        }
    }
    std::sort(rates.begin(), rates.end());
    return rates;
}

class GameEnvironmentBooster {
public:
    GameEnvironmentBooster() {
        powr_ = sec::SecureLibrary::load_system(L"powrprof.dll");
        if (powr_) {
            fn_get_scheme_ = powr_.get_proc<PowerGetActiveScheme_t>("PowerGetActiveScheme");
            fn_set_scheme_ = powr_.get_proc<PowerSetActiveScheme_t>("PowerSetActiveScheme");
        }
    }

    ~GameEnvironmentBooster() { restore_all(); }

    void sync(bool in_game, bool want_hz, int target_hz, bool want_power) {
        std::lock_guard<std::mutex> lk(mu_);

        // 1. Refresh Rate (Hz)
        if (in_game && want_hz) {
            if (!hz_boosted_) {
                DEVMODEW cur{};
                cur.dmSize = sizeof(cur);
                if (EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &cur)) {
                    int desired_hz = target_hz;
                    auto rates = enumerate_supported_refresh_rates();
                    if (desired_hz <= 0 && !rates.empty()) desired_hz = rates.back();
                    if (desired_hz > static_cast<int>(cur.dmDisplayFrequency) &&
                        std::find(rates.begin(), rates.end(), desired_hz) != rates.end()) {
                        orig_dm_ = cur;
                        DEVMODEW next = cur;
                        next.dmFields = DM_DISPLAYFREQUENCY;
                        next.dmDisplayFrequency = static_cast<DWORD>(desired_hz);
                        if (ChangeDisplaySettingsExW(nullptr, &next, nullptr, 0, nullptr) == DISP_CHANGE_SUCCESSFUL) {
                            hz_boosted_ = true;
                        }
                    }
                }
            }
        } else if (hz_boosted_) {
            restore_hz_unlocked();
        }

        // 2. High Performance Power Plan (GUID_MIN_POWER_SAVINGS: 8c5e7fda-e8bf-4a96-9a85-a6e23a8c635c)
        if (in_game && want_power && fn_get_scheme_ && fn_set_scheme_) {
            if (!power_boosted_) {
                GUID* cur_guid = nullptr;
                if (fn_get_scheme_(nullptr, &cur_guid) == ERROR_SUCCESS && cur_guid) {
                    orig_power_guid_ = *cur_guid;
                    LocalFree(cur_guid);
                    static constexpr GUID kHighPerf = {
                        0x8c5e7fdau, 0xe8bfu, 0x4a96u, {0x9a, 0x85, 0xa6, 0xe2, 0x3a, 0x8c, 0x63, 0x5c}
                    };
                    if (std::memcmp(&orig_power_guid_, &kHighPerf, sizeof(GUID)) != 0) {
                        if (fn_set_scheme_(nullptr, &kHighPerf) == ERROR_SUCCESS) {
                            power_boosted_ = true;
                        }
                    }
                }
            }
        } else if (power_boosted_) {
            restore_power_unlocked();
        }
    }

    void restore_all() {
        std::lock_guard<std::mutex> lk(mu_);
        if (hz_boosted_) restore_hz_unlocked();
        if (power_boosted_) restore_power_unlocked();
    }

private:
    void restore_hz_unlocked() {
        DEVMODEW dm = orig_dm_;
        dm.dmFields = DM_DISPLAYFREQUENCY;
        ChangeDisplaySettingsExW(nullptr, &dm, nullptr, 0, nullptr);
        hz_boosted_ = false;
    }

    void restore_power_unlocked() {
        if (fn_set_scheme_) {
            fn_set_scheme_(nullptr, &orig_power_guid_);
        }
        power_boosted_ = false;
    }

    using PowerGetActiveScheme_t = DWORD(WINAPI*)(HKEY, GUID**);
    using PowerSetActiveScheme_t = DWORD(WINAPI*)(HKEY, const GUID*);

    std::mutex mu_;
    sec::SecureLibrary powr_;
    PowerGetActiveScheme_t fn_get_scheme_ = nullptr;
    PowerSetActiveScheme_t fn_set_scheme_ = nullptr;

    bool hz_boosted_ = false;
    DEVMODEW orig_dm_{};
    bool power_boosted_ = false;
    GUID orig_power_guid_{};
};

// ---------------------------------------------------------------------------
// P3.2: Đăng ký Custom URI Scheme gamepp:// trong HKCU (Không cần quyền Admin)
// ---------------------------------------------------------------------------
inline bool register_gamepp_uri_scheme(bool enable) {
    constexpr const wchar_t* kBaseKey = L"Software\\Classes\\gamepp";
    if (!enable) {
        RegDeleteTreeW(HKEY_CURRENT_USER, kBaseKey);
        return true;
    }

    HKEY hk = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kBaseKey, 0, nullptr, 0, KEY_WRITE, nullptr, &hk, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    UniqueRegKey root_guard(hk);
    const wchar_t* desc = L"URL:Game++ Preset Protocol";
    const wchar_t* empty = L"";
    RegSetValueExW(hk, nullptr, 0, REG_SZ, reinterpret_cast<const BYTE*>(desc),
                   static_cast<DWORD>((std::wcslen(desc) + 1) * sizeof(wchar_t)));
    RegSetValueExW(hk, L"URL Protocol", 0, REG_SZ, reinterpret_cast<const BYTE*>(empty), sizeof(wchar_t));

    HKEY hcmd = nullptr;
    if (RegCreateKeyExW(hk, L"shell\\open\\command", 0, nullptr, 0, KEY_WRITE, nullptr, &hcmd, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    UniqueRegKey cmd_guard(hcmd);
    std::wstring cmd = L"\"" + get_exe_path() + L"\" --uri \"%1\"";
    LONG st = RegSetValueExW(hcmd, nullptr, 0, REG_SZ, reinterpret_cast<const BYTE*>(cmd.c_str()),
                             static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
    return st == ERROR_SUCCESS;
}

inline bool is_gamepp_uri_scheme_registered() {
    HKEY hk = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Classes\\gamepp\\shell\\open\\command", 0, KEY_READ, &hk) != ERROR_SUCCESS) {
        return false;
    }
    UniqueRegKey g(hk);
    wchar_t buf[MAX_PATH * 3] = {};
    DWORD sz = sizeof(buf), type = 0;
    return RegQueryValueExW(hk, nullptr, nullptr, &type, reinterpret_cast<BYTE*>(buf), &sz) == ERROR_SUCCESS &&
           type == REG_SZ && sz > sizeof(wchar_t);
}

} // namespace gpp
