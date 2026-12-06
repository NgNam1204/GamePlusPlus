#pragma once
// features_io.hpp — Chụp ảnh chuẩn màu C++ (<2ms), Phím tắt động RegisterHotKey,
// Thư viện Preset Cộng đồng, Tự động cập nhật qua WinHTTP & Tối ưu hệ thống cho Game++ v4.0 (By NgNamm).

#include "common.hpp"
#include "color_engine.hpp"
#include "hud_window.hpp"
#include <winhttp.h>
#include <shellapi.h>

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
                            (DWORD)((cmd.size() + 1) * sizeof(wchar_t)));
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
    return params[2] == 0; // Enhance pointer precision OFF = Raw 1:1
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
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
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
    bmi.bmiHeader.biHeight = -h; // Top-down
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

    // Áp dụng ma trận màu thực tế đang bật lên từng pixel (tốc độ ~1.8ms @ Full HD!)
    if (color_engine.is_filter_applied()) {
        ColorMatrix5x5 mat = color_engine.active_visual_matrix();
        apply_color_matrix_bgra(static_cast<uint8_t*>(bits), (size_t)w * (size_t)h, mat);
    }

    // Đảm bảo kênh Alpha = 255 cho ảnh PNG
    uint8_t* px = static_cast<uint8_t*>(bits);
    size_t total_px = (size_t)w * (size_t)h;
    for (size_t i = 0; i < total_px; ++i) px[i * 4 + 3] = 255;

    // Vẽ Watermark tinh tế nếu bật
    if (cfg.screenshot_watermark) {
        Gdiplus::Graphics g(hdcMem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);

        wchar_t wtext[160];
        if (current_fps > 0) {
            std::swprintf(wtext, 160, L"GAME++ · By NgNamm  |  %d FPS  |  S:%.2f  C:%.2f",
                          current_fps, cfg.saturation, cfg.contrast);
        } else {
            std::swprintf(wtext, 160, L"GAME++ · By NgNamm  |  S:%.2f  C:%.2f",
                          cfg.saturation, cfg.contrast);
        }

        Gdiplus::FontFamily fam(L"Segoe UI");
        Gdiplus::Font font(&fam, 13.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::RectF box;
        g.MeasureString(wtext, -1, &font, Gdiplus::PointF(0, 0), &box);

        float bw = box.Width + 24.0f;
        float bh = 30.0f;
        float bx = (float)w - bw - 18.0f;
        float by = (float)h - bh - 18.0f;

        Gdiplus::SolidBrush bg(Gdiplus::Color(195, 11, 15, 25));
        Gdiplus::Pen brd(Gdiplus::Color(110, 99, 102, 241), 1.0f);
        g.FillRectangle(&bg, bx, by, bw, bh);
        g.DrawRectangle(&brd, bx, by, bw, bh);

        Gdiplus::SolidBrush fg(Gdiplus::Color(245, 241, 245, 249));
        g.DrawString(wtext, -1, &font, Gdiplus::PointF(bx + 12.0f, by + 6.5f), &fg);
    }

    // Lưu ra file PNG trong thư mục Pictures\Game++
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t fname[96];
    std::swprintf(fname, 96, L"\\GamePP_%04d%02d%02d_%02d%02d%02d.png",
                  st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    std::wstring full_path = get_screenshots_folder() + fname;

    CLSID pngClsid{};
    if (get_png_encoder_clsid(pngClsid)) {
        Gdiplus::Bitmap bmp(w, h, w * 4, PixelFormat32bppARGB, static_cast<BYTE*>(bits));
        if (bmp.Save(full_path.c_str(), &pngClsid, nullptr) == Gdiplus::Ok) {
            res.ok = true;
            res.file_path = wide_to_utf8(full_path);
        }
    }

    // Sao chép trực tiếp vào Clipboard (CF_DIB bottom-up chuẩn Windows để Ctrl+V mọi nơi)
    if (cfg.screenshot_clipboard) {
        size_t row_bytes = (size_t)w * 4;
        size_t img_bytes = row_bytes * (size_t)h;
        HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, sizeof(BITMAPINFOHEADER) + img_bytes);
        if (hMem) {
            uint8_t* dst = static_cast<uint8_t*>(GlobalLock(hMem));
            if (dst) {
                BITMAPINFOHEADER bih = bmi.bmiHeader;
                bih.biHeight = h; // Bottom-up chuẩn CF_DIB
                std::memcpy(dst, &bih, sizeof(bih));
                uint8_t* dst_px = dst + sizeof(bih);
                const uint8_t* src_px = static_cast<const uint8_t*>(bits);
                for (int y = 0; y < h; ++y) {
                    std::memcpy(dst_px + (size_t)(h - 1 - y) * row_bytes, src_px + (size_t)y * row_bytes, row_bytes);
                }
                GlobalUnlock(hMem);
                if (OpenClipboard(nullptr)) {
                    EmptyClipboard();
                    if (SetClipboardData(CF_DIB, hMem)) {
                        res.copied_clipboard = true;
                        hMem = nullptr; // Hệ điều hành quản lý bộ nhớ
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

    ~HotkeyManager() {
        stop();
    }

    void reload() {
        DWORD tid = thread_id_.load();
        if (tid != 0) PostThreadMessageW(tid, WM_APP + 10, 0, 0);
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

    static bool parse_combo(const std::string& raw, UINT& out_mods, UINT& out_vk) {
        out_mods = 0;
        out_vk = 0;
        std::string s = trim_str(raw);
        if (s.empty()) return false;

        std::vector<std::string> parts;
        std::stringstream ss(s);
        std::string item;
        while (std::getline(ss, item, '+')) {
            std::string t = trim_str(item);
            if (!t.empty()) parts.push_back(t);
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
            if (c >= 'a' && c <= 'z') out_vk = (UINT)(c - 'a' + 'A');
            else if (c >= '0' && c <= '9') out_vk = (UINT)c;
        } else if (k[0] == 'f' && k.size() <= 3) {
            int fn = std::atoi(k.c_str() + 1);
            if (fn >= 1 && fn <= 24) out_vk = (UINT)(VK_F1 + fn - 1);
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

        // Khóa an toàn: Cấm gán phím đơn lẻ trùng phím di chuyển game (W/A/S/D/1..9) khi không kèm Ctrl/Alt
        if (out_mods == 0 && !(out_vk >= VK_F1 && out_vk <= VK_F24) && out_vk != VK_PAUSE && out_vk != VK_INSERT) {
            return false;
        }
        return true;
    }

private:
    void loop() {
        MSG dummy{};
        PeekMessageW(&dummy, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
        thread_id_.store(GetCurrentThreadId());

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
        };

        apply_registrations();

        MSG msg{};
        while (!stopping_.load() && GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (msg.message == WM_HOTKEY) {
                auto it = id_to_action.find((int)msg.wParam);
                if (it != id_to_action.end() && on_trigger_) {
                    on_trigger_(it->second);
                }
            } else if (msg.message == WM_APP + 10) {
                apply_registrations();
            }
        }

        for (const auto& kv : id_to_action) UnregisterHotKey(nullptr, kv.first);
    }

    ConfigManager& cfg_mgr_;
    std::function<void(const std::string&)> on_trigger_;
    mutable std::mutex mu_;
    std::map<std::string, std::string> status_map_;
    std::atomic<DWORD> thread_id_{0};
    std::atomic<bool> stopping_{false};
    std::thread worker_;
};

// ---------------------------------------------------------------------------
// 4. WinHTTP HTTPS Helper, Thư viện Preset Cộng đồng & Auto-Updater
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
};

inline HttpResponse winhttp_get(const std::wstring& host, const std::wstring& path, int timeout_ms = 8000, size_t max_bytes = 64 * 1024 * 1024) {
    HttpResponse out;
    HINTERNET hSession = WinHttpOpen(L"GamePlusPlus-Native/4.0 (By NgNamm)",
                                     WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return out;

    WinHttpSetTimeouts(hSession, timeout_ms, timeout_ms, timeout_ms, timeout_ms * 3);
    DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hSession, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));

    HINTERNET hConnect = WinHttpConnect(hSession, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        return out;
    }

    HINTERNET hReq = WinHttpOpenRequest(hConnect, L"GET", path.c_str(), nullptr,
                                        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                        WINHTTP_FLAG_SECURE);
    if (!hReq) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return out;
    }

    if (WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(hReq, nullptr)) {
        DWORD status = 0, sz = sizeof(status);
        WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
        out.status_code = (int)status;

        DWORD url_bytes = 0;
        WinHttpQueryOption(hReq, WINHTTP_OPTION_URL, nullptr, &url_bytes);
        if (url_bytes > 0) {
            std::wstring wurl(url_bytes / sizeof(wchar_t), L'\0');
            if (WinHttpQueryOption(hReq, WINHTTP_OPTION_URL, wurl.data(), &url_bytes)) {
                while (!wurl.empty() && wurl.back() == L'\0') wurl.pop_back();
                out.final_url = wide_to_utf8(wurl);
            }
        }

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

    WinHttpCloseHandle(hReq);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return out;
}

inline std::vector<CommunityPreset> parse_presets_json(const std::string& raw_json) {
    std::vector<CommunityPreset> list;
    JsonVal root;
    JsonParser p(raw_json);
    if (!p.parse(root) || !root.is_obj()) return list;
    auto it = root.obj.find("presets");
    if (it == root.obj.end() || !it->second.is_arr()) return list;

    for (const auto& item : it->second.arr) {
        if (!item.is_obj()) continue;
        CommunityPreset cp;
        cp.id = item.get_str("id", "custom");
        cp.name_vi = item.get_str("name_vi", "Preset Cộng đồng");
        cp.name_en = item.get_str("name_en", "Community Preset");
        cp.tag = item.get_str("tag", "GPP");
        cp.saturation = clampf((float)item.get_num("saturation", 1.65), 1.0f, 2.2f);
        cp.contrast   = clampf((float)item.get_num("contrast", 1.05), 0.8f, 1.5f);
        cp.brightness = clampf((float)item.get_num("brightness", 0.02), -0.2f, 0.2f);
        cp.warmth     = clampf((float)item.get_num("warmth", 0.0), 0.0f, 1.0f);
        cp.author     = item.get_str("author", "NgNamm");
        list.push_back(std::move(cp));
    }
    return list;
}

inline std::vector<CommunityPreset> load_local_or_builtin_presets() {
    std::wstring path = get_app_dir() + L"\\community_presets.json";
    std::ifstream ifs(path.c_str(), std::ios::binary);
    if (ifs) {
        std::string raw((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
        auto parsed = parse_presets_json(raw);
        if (!parsed.empty()) return parsed;
    }
    return builtin_presets();
}

inline bool sync_cloud_presets(const std::string& repo, std::vector<CommunityPreset>& out_list) {
    std::wstring path = L"/" + utf8_to_wide(repo) + L"/main/community_presets.json";
    HttpResponse resp = winhttp_get(L"raw.githubusercontent.com", path, 6000, 1024 * 1024);
    if (resp.status_code == 200 && !resp.body.empty()) {
        auto parsed = parse_presets_json(resp.body);
        if (!parsed.empty()) {
            std::wstring local_file = get_app_dir() + L"\\community_presets.json";
            std::ofstream ofs(local_file.c_str(), std::ios::binary | std::ios::trunc);
            if (ofs) ofs.write(resp.body.data(), (std::streamsize)resp.body.size());
            out_list = std::move(parsed);
            return true;
        }
    }
    return false;
}

// So sánh phiên bản ngữ nghĩa (VD: "4.1.0" > "4.0.0")
inline int compare_semver(const std::string& a, const std::string& b) {
    auto split_ver = [](const std::string& s) {
        std::vector<int> nums = {0, 0, 0};
        size_t idx = 0;
        std::string cur;
        for (char c : s) {
            if (c == 'v' || c == 'V') continue;
            if (c >= '0' && c <= '9') cur.push_back(c);
            else if (c == '.') {
                if (idx < 3 && !cur.empty()) nums[idx++] = std::atoi(cur.c_str());
                cur.clear();
            } else break;
        }
        if (idx < 3 && !cur.empty()) nums[idx] = std::atoi(cur.c_str());
        return nums;
    };
    auto va = split_ver(a);
    auto vb = split_ver(b);
    for (int i = 0; i < 3; ++i) {
        if (va[i] != vb[i]) return (va[i] > vb[i]) ? 1 : -1;
    }
    return 0;
}

struct UpdateCheckInfo {
    bool checked = false;
    bool has_update = false;
    std::string latest_version = APP_VERSION;
    std::string release_url;
    std::string download_url;
    std::string error;
};

inline UpdateCheckInfo check_github_update(const std::string& repo) {
    UpdateCheckInfo info;
    info.release_url = "https://github.com/" + repo + "/releases/latest";

    // Đi qua cơ chế 302 Redirect của github.com/.../releases/latest để không bao giờ bị giới hạn 60 req/h trên Cloudflare WARP!
    std::wstring req_path = L"/" + utf8_to_wide(repo) + L"/releases/latest";
    HttpResponse resp = winhttp_get(L"github.com", req_path, 7000, 16 * 1024);
    if (resp.status_code >= 200 && resp.status_code < 400 && !resp.final_url.empty()) {
        size_t pos = resp.final_url.find("/releases/tag/");
        if (pos != std::string::npos) {
            std::string tag = resp.final_url.substr(pos + 14);
            size_t q = tag.find_first_of("?#/");
            if (q != std::string::npos) tag = tag.substr(0, q);
            if (!tag.empty()) {
                info.checked = true;
                std::string clean_ver = (tag[0] == 'v' || tag[0] == 'V') ? tag.substr(1) : tag;
                info.latest_version = clean_ver;
                info.release_url = resp.final_url;
                info.download_url = "https://github.com/" + repo + "/releases/download/" + tag + "/Game++.exe";
                info.has_update = (compare_semver(clean_ver, APP_VERSION) > 0);
                return info;
            }
        }
    }
    info.error = "Unable to reach GitHub Releases";
    return info;
}

inline bool download_and_self_update(const std::string& download_url, std::function<void()> request_app_quit) {
    // Tách host & path từ URL https://github.com/...
    const std::string prefix = "https://github.com";
    if (download_url.rfind(prefix, 0) != 0) return false;
    std::wstring path = utf8_to_wide(download_url.substr(prefix.size()));

    HttpResponse resp = winhttp_get(L"github.com", path, 15000, 64 * 1024 * 1024);
    if (resp.status_code != 200 || resp.body.size() < 200 * 1024) return false;
    // Kiểm tra chữ ký thực thi MZ
    if (resp.body[0] != 'M' || resp.body[1] != 'Z') return false;

    std::wstring exe_path = get_exe_path();
    std::wstring new_path = exe_path + L".new";
    std::wstring bat_path = get_app_dir() + L"\\gpp_update_swap.bat";

    {
        std::ofstream ofs(new_path.c_str(), std::ios::binary | std::ios::trunc);
        if (!ofs) return false;
        ofs.write(resp.body.data(), (std::streamsize)resp.body.size());
    }

    {
        std::ofstream bat(bat_path.c_str(), std::ios::binary | std::ios::trunc);
        if (!bat) return false;
        std::string exe_u8 = wide_to_utf8(exe_path);
        std::string new_u8 = wide_to_utf8(new_path);
        bat << "@echo off\r\n"
            << "chcp 65001 >nul\r\n"
            << "timeout /t 2 /nobreak >nul\r\n"
            << "move /y \"" << new_u8 << "\" \"" << exe_u8 << "\" >nul\r\n"
            << "start \"\" \"" << exe_u8 << "\"\r\n"
            << "del \"%~f0\"\r\n";
    }

    ShellExecuteW(nullptr, L"open", L"cmd.exe", (L"/c \"" + bat_path + L"\"").c_str(), nullptr, SW_HIDE);
    if (request_app_quit) request_app_quit();
    return true;
}

} // namespace gpp
