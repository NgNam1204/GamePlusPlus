#pragma once
// common.hpp — Nền tảng C++20 tinh gọn cho Game++ v4.0 (By NgNamm)
// - P2: Không phụ thuộc <iostream>/<sstream>/<fstream>/<iomanip> (giảm ~1 MB static libstdc++).
// - Tích hợp RAII Handles dùng chung, đọc/ghi file nguyên tử qua Win32 API, JsonParser/JsonBuilder & GPP-Code.

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <shlobj.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace gpp {

constexpr const char* APP_VERSION = "4.0.0";
constexpr const char* AUTHOR_CREDIT = "By NgNamm";
constexpr const char* DEFAULT_GITHUB_REPO = "NgNam1204/GamePlusPlus";

// ---------------------------------------------------------------------------
// 1. Bộ quản lý tài nguyên Win32 RAII dùng chung (~40 dòng, 0 overhead)
// ---------------------------------------------------------------------------
struct KernelHandleCloser {
    void operator()(HANDLE h) const noexcept {
        if (h && h != INVALID_HANDLE_VALUE) CloseHandle(h);
    }
};
using UniqueHandle = std::unique_ptr<void, KernelHandleCloser>;

struct RegKeyCloser {
    void operator()(HKEY h) const noexcept {
        if (h) RegCloseKey(h);
    }
};
using UniqueRegKey = std::unique_ptr<std::remove_pointer_t<HKEY>, RegKeyCloser>;

struct GdiObjectDeleter {
    void operator()(HGDIOBJ h) const noexcept {
        if (h) DeleteObject(h);
    }
};
using UniqueGdiObj = std::unique_ptr<void, GdiObjectDeleter>;

struct MemDcDeleter {
    void operator()(HDC h) const noexcept {
        if (h) DeleteDC(h);
    }
};
using UniqueMemDc = std::unique_ptr<std::remove_pointer_t<HDC>, MemDcDeleter>;

struct ScreenDcRelease {
    HDC hdc = nullptr;
    explicit ScreenDcRelease(HDC h) noexcept : hdc(h) {}
    ~ScreenDcRelease() { if (hdc) ReleaseDC(nullptr, hdc); }
    ScreenDcRelease(const ScreenDcRelease&) = delete;
    ScreenDcRelease& operator=(const ScreenDcRelease&) = delete;
};

// ---------------------------------------------------------------------------
// 2. Toán học biên an toàn & Chuyển đổi chuỗi UTF-8 <-> UTF-16 dùng chung
// ---------------------------------------------------------------------------
inline float clampf(float v, float lo, float hi) noexcept {
    if (!std::isfinite(v)) return lo;
    return std::max(lo, std::min(hi, v));
}

inline float safe_clampf(float v, float lo, float hi, float fallback) noexcept {
    if (!std::isfinite(v)) return std::max(lo, std::min(hi, fallback));
    return std::max(lo, std::min(hi, v));
}

inline std::wstring utf8_to_wide(std::string_view str) {
    if (str.empty()) return L"";
    int sz = MultiByteToWideChar(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), nullptr, 0);
    if (sz <= 0) return L"";
    std::wstring out(static_cast<size_t>(sz), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), out.data(), sz);
    return out;
}

inline std::string wide_to_utf8(std::wstring_view wstr) {
    if (wstr.empty()) return "";
    int sz = WideCharToMultiByte(CP_UTF8, 0, wstr.data(), static_cast<int>(wstr.size()), nullptr, 0, nullptr, nullptr);
    if (sz <= 0) return "";
    std::string out(static_cast<size_t>(sz), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wstr.data(), static_cast<int>(wstr.size()), out.data(), sz, nullptr, nullptr);
    return out;
}

inline std::string to_lower_ascii(std::string_view sv) {
    std::string s(sv);
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    }
    return s;
}

inline std::string trim_str(std::string_view s) {
    size_t a = 0, b = s.size();
    while (a < b && static_cast<unsigned char>(s[a]) <= ' ') ++a;
    while (b > a && static_cast<unsigned char>(s[b - 1]) <= ' ') --b;
    return std::string(s.substr(a, b - a));
}

inline std::string normalize_exe_name(std::string_view raw) {
    std::string s = trim_str(raw);
    while (!s.empty() && (s.front() == '"' || s.front() == '\'')) s.erase(s.begin());
    while (!s.empty() && (s.back() == '"' || s.back() == '\'')) s.pop_back();
    size_t slash = s.find_last_of("/\\");
    if (slash != std::string::npos) s = s.substr(slash + 1);
    s = trim_str(s);
    if (s.empty() || s.size() > 128) return "";
    std::string low = to_lower_ascii(s);
    if (low.size() < 4 || low.substr(low.size() - 4) != ".exe") {
        s += ".exe";
    }
    return s;
}

// ---------------------------------------------------------------------------
// 3. Đọc / Ghi file Win32 gốc (Thay hoàn toàn <fstream>)
// ---------------------------------------------------------------------------
inline std::wstring get_exe_path() {
    wchar_t buf[MAX_PATH * 2] = {};
    DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH * 2);
    return std::wstring(buf, len);
}

inline std::wstring get_app_dir() {
    std::wstring exe = get_exe_path();
    size_t pos = exe.find_last_of(L"/\\");
    return (pos != std::wstring::npos) ? exe.substr(0, pos) : L".";
}

inline bool file_exists_w(const std::wstring& path) noexcept {
    DWORD attr = GetFileAttributesW(path.c_str());
    return (attr != INVALID_FILE_ATTRIBUTES) && ((attr & FILE_ATTRIBUTE_DIRECTORY) == 0);
}

inline bool read_file_bytes(const std::wstring& path, std::string& out, size_t max_bytes = 2 * 1024 * 1024) {
    UniqueHandle h(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!h || h.get() == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(h.get(), &sz) || sz.QuadPart < 0 || static_cast<uint64_t>(sz.QuadPart) > max_bytes) {
        return false;
    }
    out.resize(static_cast<size_t>(sz.QuadPart));
    if (out.empty()) return true;
    DWORD read = 0;
    if (!ReadFile(h.get(), out.data(), static_cast<DWORD>(out.size()), &read, nullptr) || read != out.size()) {
        out.clear();
        return false;
    }
    return true;
}

inline bool write_file_bytes(const std::wstring& path, std::span<const uint8_t> data) {
    UniqueHandle h(CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!h || h.get() == INVALID_HANDLE_VALUE) return false;
    if (data.empty()) return true;
    DWORD written = 0;
    return WriteFile(h.get(), data.data(), static_cast<DWORD>(data.size()), &written, nullptr) &&
           written == data.size();
}

inline bool write_file_atomic(const std::wstring& path, std::string_view content) {
    std::wstring tmp = path + L".tmp";
    auto sp = std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(content.data()), content.size());
    if (!write_file_bytes(tmp, sp)) return false;
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    return true;
}

inline std::wstring get_appdata_gpp_dir() {
    wchar_t buf[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, buf)) && buf[0] != L'\0') {
        std::wstring dir = std::wstring(buf) + L"\\GamePlusPlus";
        CreateDirectoryW(dir.c_str(), nullptr);
        return dir;
    }
    return get_app_dir();
}

inline std::wstring resolve_storage_dir(const std::wstring& app_dir, const std::wstring& appdata_dir, bool& out_is_portable) {
    if (file_exists_w(app_dir + L"\\portable.flag") || file_exists_w(app_dir + L"\\config.json")) {
        out_is_portable = true;
        return app_dir;
    }
    out_is_portable = false;
    return appdata_dir;
}

// ---------------------------------------------------------------------------
// 4. Định dạng số & JSON Builder / Parser gọn nhẹ (Không dùng std::locale)
// ---------------------------------------------------------------------------
inline std::string fmt_int(int64_t v) {
    char buf[24];
    auto [ptr, ec] = std::to_chars(buf, buf + sizeof(buf), v);
    return (ec == std::errc()) ? std::string(buf, ptr) : "0";
}

inline std::string fmt_float(float v, int decimals = 2) {
    if (!std::isfinite(v)) return "0.0";
    int scale = (decimals == 1) ? 10 : ((decimals == 0) ? 1 : 100);
    int64_t r = std::llround(static_cast<double>(v) * scale);
    if (decimals == 0) return fmt_int(r);

    std::string out;
    if (r < 0) { out.push_back('-'); r = -r; }
    out += fmt_int(r / scale);
    out.push_back('.');
    int64_t frac = r % scale;
    if (decimals == 2 && frac < 10) out.push_back('0');
    out += fmt_int(frac);
    return out;
}

inline std::string json_escape(std::string_view s) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    out += "\\u00";
                    out.push_back(kHex[c >> 4]);
                    out.push_back(kHex[c & 0x0F]);
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    return out;
}

class JsonBuilder {
public:
    explicit JsonBuilder(size_t reserve_bytes = 512) { s_.reserve(reserve_bytes); }

    void raw(std::string_view sv) { s_.append(sv); }
    void ch(char c) { s_.push_back(c); }
    void comma_if(bool cond) { if (cond) s_.push_back(','); }

    void key(std::string_view k) {
        s_.push_back('"');
        s_.append(json_escape(k));
        s_.append("\":");
    }
    void kv_str(std::string_view k, std::string_view v, bool comma = true) {
        key(k); s_.push_back('"'); s_.append(json_escape(v)); s_.push_back('"');
        if (comma) s_.push_back(',');
    }
    void kv_bool(std::string_view k, bool v, bool comma = true) {
        key(k); s_.append(v ? "true" : "false");
        if (comma) s_.push_back(',');
    }
    void kv_int(std::string_view k, int64_t v, bool comma = true) {
        key(k); s_.append(fmt_int(v));
        if (comma) s_.push_back(',');
    }
    void kv_float(std::string_view k, float v, int dec = 2, bool comma = true) {
        key(k); s_.append(fmt_float(v, dec));
        if (comma) s_.push_back(',');
    }
    void kv_raw(std::string_view k, std::string_view raw_json, bool comma = true) {
        key(k); s_.append(raw_json);
        if (comma) s_.push_back(',');
    }

    std::string take() { return std::move(s_); }
private:
    std::string s_;
};

struct JsonVal {
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    bool b = false;
    double num = 0.0;
    std::string str;
    std::vector<JsonVal> arr;
    std::map<std::string, JsonVal> obj;

    bool is_obj() const { return type == Object; }
    bool is_arr() const { return type == Array; }
    bool is_str() const { return type == String; }
    bool is_bool() const { return type == Bool; }
    bool is_num() const { return type == Number; }

    double get_num(const std::string& k, double def) const {
        auto it = obj.find(k);
        return (it != obj.end() && it->second.is_num()) ? it->second.num : def;
    }
    bool get_bool(const std::string& k, bool def) const {
        auto it = obj.find(k);
        return (it != obj.end() && it->second.is_bool()) ? it->second.b : def;
    }
    std::string get_str(const std::string& k, const std::string& def) const {
        auto it = obj.find(k);
        return (it != obj.end() && it->second.is_str()) ? it->second.str : def;
    }
};

class JsonParser {
public:
    explicit JsonParser(std::string_view src) : s_(src), i_(0) {}

    bool parse(JsonVal& out) {
        if (s_.size() > 1024 * 1024) return false;
        skip_ws();
        if (!parse_val(out, 0)) return false;
        skip_ws();
        return true;
    }

private:
    static constexpr int kMaxDepth = 16;
    std::string_view s_;
    size_t i_;

    void skip_ws() {
        while (i_ < s_.size() && static_cast<unsigned char>(s_[i_]) <= ' ') ++i_;
    }

    bool parse_val(JsonVal& v, int depth) {
        if (depth > kMaxDepth) return false;
        skip_ws();
        if (i_ >= s_.size()) return false;
        char c = s_[i_];
        if (c == '{') return parse_obj(v, depth + 1);
        if (c == '[') return parse_arr(v, depth + 1);
        if (c == '"') { v.type = JsonVal::String; return parse_str(v.str); }
        if (c == 't' && s_.substr(i_, 4) == "true")  { v.type = JsonVal::Bool; v.b = true;  i_ += 4; return true; }
        if (c == 'f' && s_.substr(i_, 5) == "false") { v.type = JsonVal::Bool; v.b = false; i_ += 5; return true; }
        if (c == 'n' && s_.substr(i_, 4) == "null")  { v.type = JsonVal::Null; i_ += 4; return true; }
        if (c == '-' || (c >= '0' && c <= '9')) {
            size_t end_idx = i_;
            while (end_idx < s_.size()) {
                char ch = s_[end_idx];
                if ((ch >= '0' && ch <= '9') || ch == '-' || ch == '+' || ch == '.' || ch == 'e' || ch == 'E') ++end_idx;
                else break;
            }
            if (end_idx == i_ || end_idx - i_ > 64) return false;
            std::string num_tok(s_.substr(i_, end_idx - i_));
            char* endp = nullptr;
            double d = std::strtod(num_tok.c_str(), &endp);
            if (endp == num_tok.c_str() || !std::isfinite(d)) return false;
            v.type = JsonVal::Number;
            v.num = d;
            i_ += static_cast<size_t>(endp - num_tok.c_str());
            return true;
        }
        return false;
    }

    bool parse_str(std::string& out) {
        if (i_ >= s_.size() || s_[i_] != '"') return false;
        ++i_;
        out.clear();
        while (i_ < s_.size()) {
            char c = s_[i_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (i_ >= s_.size()) return false;
                char esc = s_[i_++];
                switch (esc) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        if (i_ + 4 > s_.size()) return false;
                        unsigned code = 0;
                        auto [ptr, ec] = std::from_chars(s_.data() + i_, s_.data() + i_ + 4, code, 16);
                        if (ec != std::errc() || ptr != s_.data() + i_ + 4) return false;
                        i_ += 4;
                        if (code < 0x80) out.push_back(static_cast<char>(code));
                        else if (code < 0x800) {
                            out.push_back(static_cast<char>(0xC0 | (code >> 6)));
                            out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
                        } else {
                            out.push_back(static_cast<char>(0xE0 | (code >> 12)));
                            out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
                            out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
                        }
                        break;
                    }
                    default: out.push_back(esc); break;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool parse_arr(JsonVal& v, int depth) {
        v.type = JsonVal::Array;
        v.arr.clear();
        ++i_;
        skip_ws();
        if (i_ < s_.size() && s_[i_] == ']') { ++i_; return true; }
        while (i_ < s_.size()) {
            JsonVal elem;
            if (!parse_val(elem, depth)) return false;
            v.arr.push_back(std::move(elem));
            skip_ws();
            if (i_ < s_.size() && s_[i_] == ',') { ++i_; continue; }
            if (i_ < s_.size() && s_[i_] == ']') { ++i_; return true; }
            return false;
        }
        return false;
    }

    bool parse_obj(JsonVal& v, int depth) {
        v.type = JsonVal::Object;
        v.obj.clear();
        ++i_;
        skip_ws();
        if (i_ < s_.size() && s_[i_] == '}') { ++i_; return true; }
        while (i_ < s_.size()) {
            skip_ws();
            std::string key;
            if (!parse_str(key)) return false;
            skip_ws();
            if (i_ >= s_.size() || s_[i_] != ':') return false;
            ++i_;
            JsonVal val;
            if (!parse_val(val, depth)) return false;
            v.obj[key] = std::move(val);
            skip_ws();
            if (i_ < s_.size() && s_[i_] == ',') { ++i_; continue; }
            if (i_ < s_.size() && s_[i_] == '}') { ++i_; return true; }
            return false;
        }
        return false;
    }
};

// ---------------------------------------------------------------------------
// 5. Cấu trúc Hồ sơ Game, GPP-Code & ConfigManager
// ---------------------------------------------------------------------------
struct GameProfile {
    bool use_custom = false;
    float saturation = 1.70f;
    float contrast = 1.06f;
    float brightness = 0.02f;
};

struct HudItems {
    bool brand = true;
    bool fps = true;
    bool fps_low = false;
    bool frametime = false;
    bool cpu_temp = true;
    bool cpu_load = true;
    bool gpu_temp = true;
    bool gpu_load = true;
    bool ram = false;
};

struct CrosshairConfig {
    bool enabled = false;
    bool only_in_game = false;
    std::string style = "cross";     // cross | dot | t_cross | circle_dot
    std::string color_hex = "#00F5A0";
    int size = 8;                    // 2..24 px
    int thickness = 2;               // 1..6 px
    int gap = 3;                     // 0..16 px
    bool center_dot = true;
    bool outline = true;
};

inline std::string sanitize_hex_color(std::string_view raw, std::string_view fallback = "#00F5A0") {
    if (raw.size() == 7 && raw[0] == '#') {
        bool ok = true;
        for (size_t i = 1; i < 7; ++i) {
            char c = raw[i];
            if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f'))) {
                ok = false; break;
            }
        }
        if (ok) return std::string(raw);
    }
    return std::string(fallback);
}

struct AppConfig {
    std::string language = "vi";
    std::string theme = "dark";
    std::string color_backend = "dwm"; // dwm | auto_hw | nvapi | adlx | igcl

    float saturation = 1.65f;
    float contrast = 1.05f;
    float brightness = 0.02f;

    std::vector<std::string> whitelist = {"VALORANT-Win64-Shipping.exe"};
    std::map<std::string, GameProfile> profiles;

    bool night_warmth_enabled = false;
    float night_warmth = 0.35f;

    std::string hud_mode = "always";
    std::string hud_position = "top_center";
    float hud_opacity = 0.92f;
    HudItems hud_items;
    CrosshairConfig crosshair;

    bool screenshot_watermark = true;
    bool screenshot_clipboard = true;

    bool thermal_alert_enabled = true;
    float gpu_temp_limit_c = 85.0f;
    float cpu_temp_limit_c = 92.0f;

    bool hotkeys_enabled = true;
    std::map<std::string, std::string> hotkeys = {
        {"toggle_filter", "Alt+F9"},
        {"toggle_hud", "Alt+F10"},
        {"screenshot", "Alt+F12"},
        {"sat_up", "Ctrl+Alt+Up"},
        {"sat_down", "Ctrl+Alt+Down"}
    };

    bool auto_check_updates = true;
    std::string github_repo = DEFAULT_GITHUB_REPO;
    bool start_with_windows = false;
    int poll_interval_ms = 400;

    // P3.2: Tùy chọn nâng cao (mặc định tắt để giữ an toàn & không can thiệp hệ thống khi chưa được phép)
    bool pro_etw_telemetry = false;
    bool auto_boost_hz = false;
    int target_game_hz = 0; // 0 = Tự chọn tần số quét cao nhất hỗ trợ ở độ phân giải hiện tại
    bool auto_power_plan = false;
    bool deep_link_enabled = true;
};

inline std::string encode_gpp_code(float sat, float con, float bri, float warmth = 0.0f, std::string_view raw_tag = "CUSTOM") {
    std::string tag;
    for (char c : raw_tag) {
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) tag.push_back(c);
        else if (c >= 'a' && c <= 'z') tag.push_back(char(c - 'a' + 'A'));
    }
    if (tag.size() < 2) tag = "CUSTOM";
    if (tag.size() > 10) tag.resize(10);

    int s_i = static_cast<int>(std::lround(clampf(sat, 1.0f, 2.2f) * 100.0f));
    int c_i = static_cast<int>(std::lround(clampf(con, 0.8f, 1.5f) * 100.0f));
    int b_i = static_cast<int>(std::lround(clampf(bri, -0.2f, 0.2f) * 100.0f));
    int w_i = static_cast<int>(std::lround(clampf(warmth, 0.0f, 1.0f) * 100.0f));

    char buf[96];
    std::snprintf(buf, sizeof(buf), "GPP1-%s-S%03d-C%03d-B%c%02d-W%02d",
                  tag.c_str(), s_i, c_i, (b_i >= 0 ? '+' : '-'), std::abs(b_i), w_i);
    return std::string(buf);
}

struct DecodedGppCode {
    bool valid = false;
    std::string tag;
    float saturation = 1.65f;
    float contrast = 1.05f;
    float brightness = 0.02f;
    float warmth = 0.0f;
    std::string canonical;
};

inline DecodedGppCode decode_gpp_code(std::string_view text) {
    DecodedGppCode res;
    if (text.size() < 22 || text.size() > 2048) return res;

    auto up = [](char c) { return (c >= 'a' && c <= 'z') ? char(c - 'a' + 'A') : c; };
    size_t start = std::string_view::npos;
    for (size_t i = 0; i + 5 <= text.size(); ++i) {
        if (up(text[i]) == 'G' && up(text[i + 1]) == 'P' && up(text[i + 2]) == 'P' &&
            text[i + 3] == '1' && text[i + 4] == '-') {
            start = i;
            break;
        }
    }
    if (start == std::string_view::npos) return res;

    std::string_view sv = text.substr(start + 5);
    size_t d1 = sv.find('-');
    if (d1 == std::string_view::npos || d1 < 2 || d1 > 14) return res;
    std::string_view tag_sv = sv.substr(0, d1);
    for (char c : tag_sv) {
        bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
        if (!ok) return res;
    }

    sv.remove_prefix(d1 + 1);
    auto parse_fixed_int = [](std::string_view tok, int& out) -> bool {
        if (tok.empty()) return false;
        auto [ptr, ec] = std::from_chars(tok.data(), tok.data() + tok.size(), out);
        return ec == std::errc() && ptr == tok.data() + tok.size();
    };

    if (sv.size() < 15) return res;
    if (up(sv[0]) != 'S' || sv[4] != '-' || up(sv[5]) != 'C' || sv[9] != '-' || up(sv[10]) != 'B') return res;
    char b_sign = sv[11];
    if (b_sign != '+' && b_sign != '-') return res;

    int s_i = 0, c_i = 0, b_abs = 0, w_i = 0;
    if (!parse_fixed_int(sv.substr(1, 3), s_i)) return res;
    if (!parse_fixed_int(sv.substr(6, 3), c_i)) return res;
    if (!parse_fixed_int(sv.substr(12, 2), b_abs)) return res;
    int b_i = (b_sign == '-') ? -b_abs : b_abs;

    if (sv.size() >= 18 && sv[14] == '-' && up(sv[15]) == 'W') {
        size_t w_len = 2;
        if (sv.size() >= 19 && sv[18] >= '0' && sv[18] <= '9') w_len = 3;
        if (!parse_fixed_int(sv.substr(16, w_len), w_i)) return res;
    }

    res.valid = true;
    res.tag = std::string(tag_sv);
    res.saturation = std::round(safe_clampf(s_i / 100.0f, 1.0f, 2.2f, 1.65f) * 100.0f) / 100.0f;
    res.contrast   = std::round(safe_clampf(c_i / 100.0f, 0.8f, 1.5f, 1.05f) * 100.0f) / 100.0f;
    res.brightness = std::round(safe_clampf(b_i / 100.0f, -0.2f, 0.2f, 0.0f) * 100.0f) / 100.0f;
    res.warmth     = std::round(safe_clampf(w_i / 100.0f, 0.0f, 1.0f, 0.0f) * 100.0f) / 100.0f;
    res.canonical  = encode_gpp_code(res.saturation, res.contrast, res.brightness, res.warmth, res.tag);
    return res;
}

class ConfigManager {
public:
    ConfigManager() {
        storage_dir_ = resolve_storage_dir(get_app_dir(), get_appdata_gpp_dir(), is_portable_);
        path_ = storage_dir_ + L"\\config.json";
        load();
    }

    ConfigManager(const std::wstring& custom_app_dir, const std::wstring& custom_appdata_dir) {
        storage_dir_ = resolve_storage_dir(custom_app_dir, custom_appdata_dir, is_portable_);
        path_ = storage_dir_ + L"\\config.json";
        load();
    }

    bool is_portable() const noexcept { return is_portable_; }
    const std::wstring& storage_dir() const noexcept { return storage_dir_; }
    const std::wstring& config_path() const noexcept { return path_; }

    AppConfig snapshot() const {
        std::lock_guard<std::mutex> lk(mu_);
        return cfg_;
    }

    void update(const std::function<void(AppConfig&)>& fn, bool save_now = true) {
        {
            std::lock_guard<std::mutex> lk(mu_);
            fn(cfg_);
        }
        if (save_now) save();
    }

    std::string to_json_string() const {
        std::lock_guard<std::mutex> lk(mu_);
        return serialize(cfg_);
    }

    void load() {
        std::lock_guard<std::mutex> lk(mu_);
        cfg_ = AppConfig{};
        cfg_.profiles["VALORANT-Win64-Shipping.exe"] = GameProfile{false, 1.70f, 1.06f, 0.02f};

        std::string raw;
        if (!read_file_bytes(path_, raw)) {
            write_unlocked();
            return;
        }

        JsonVal root;
        if (!JsonParser(raw).parse(root) || !root.is_obj()) {
            write_unlocked();
            return;
        }

        cfg_.language = (root.get_str("language", "vi") == "en") ? "en" : "vi";
        std::string th = root.get_str("theme", "dark");
        cfg_.theme = (th == "arctic_light" || th == "discord_light" || th == "light") ? "light" : "dark";
        std::string cb = root.get_str("color_backend", "dwm");
        if (cb == "nvapi" || cb == "adlx" || cb == "igcl" || cb == "auto_hw") cfg_.color_backend = cb;
        else cfg_.color_backend = "dwm";

        cfg_.saturation = clampf(static_cast<float>(root.get_num("saturation", 1.65)), 1.0f, 2.2f);
        cfg_.contrast   = clampf(static_cast<float>(root.get_num("contrast", 1.05)), 0.8f, 1.5f);
        cfg_.brightness = clampf(static_cast<float>(root.get_num("brightness", 0.02)), -0.2f, 0.2f);

        auto it_wl = root.obj.find("whitelist");
        if (it_wl != root.obj.end() && it_wl->second.is_arr()) {
            cfg_.whitelist.clear();
            for (const auto& item : it_wl->second.arr) {
                if (!item.is_str()) continue;
                std::string n = normalize_exe_name(item.str);
                if (n.empty()) continue;
                bool dup = false;
                for (const auto& ex : cfg_.whitelist) {
                    if (to_lower_ascii(ex) == to_lower_ascii(n)) { dup = true; break; }
                }
                if (!dup) cfg_.whitelist.push_back(n);
            }
        }

        auto it_pf = root.obj.find("profiles");
        if (it_pf != root.obj.end() && it_pf->second.is_obj()) {
            cfg_.profiles.clear();
            for (const auto& kv : it_pf->second.obj) {
                if (!kv.second.is_obj()) continue;
                std::string k = normalize_exe_name(kv.first);
                if (k.empty()) continue;
                GameProfile gp;
                gp.use_custom = kv.second.get_bool("use_custom", false);
                gp.saturation = clampf(static_cast<float>(kv.second.get_num("saturation", cfg_.saturation)), 1.0f, 2.2f);
                gp.contrast   = clampf(static_cast<float>(kv.second.get_num("contrast", cfg_.contrast)), 0.8f, 1.5f);
                gp.brightness = clampf(static_cast<float>(kv.second.get_num("brightness", cfg_.brightness)), -0.2f, 0.2f);
                cfg_.profiles[k] = gp;
            }
        }

        for (const auto& exe : cfg_.whitelist) {
            bool found = false;
            for (const auto& kv : cfg_.profiles) {
                if (to_lower_ascii(kv.first) == to_lower_ascii(exe)) { found = true; break; }
            }
            if (!found) cfg_.profiles[exe] = GameProfile{false, cfg_.saturation, cfg_.contrast, cfg_.brightness};
        }

        cfg_.night_warmth_enabled = root.get_bool("night_warmth_enabled", false);
        cfg_.night_warmth = clampf(static_cast<float>(root.get_num("night_warmth", 0.35)), 0.0f, 1.0f);

        std::string hm = root.get_str("hud_mode", "always");
        cfg_.hud_mode = (hm == "in_game" || hm == "off") ? hm : "always";

        std::string hp = root.get_str("hud_position", "top_center");
        if (hp == "top_left" || hp == "top_center" || hp == "top_right" ||
            hp == "bottom_left" || hp == "bottom_center" || hp == "bottom_right") {
            cfg_.hud_position = hp;
        }
        cfg_.hud_opacity = clampf(static_cast<float>(root.get_num("hud_opacity", 0.92)), 0.40f, 1.0f);

        auto it_hi = root.obj.find("hud_items");
        if (it_hi != root.obj.end() && it_hi->second.is_obj()) {
            const auto& ho = it_hi->second;
            cfg_.hud_items.brand     = ho.get_bool("brand", true);
            cfg_.hud_items.fps       = ho.get_bool("fps", true);
            cfg_.hud_items.fps_low   = ho.get_bool("fps_low", false);
            cfg_.hud_items.frametime = ho.get_bool("frametime", false);
            cfg_.hud_items.cpu_temp  = ho.get_bool("cpu_temp", true);
            cfg_.hud_items.cpu_load  = ho.get_bool("cpu_load", true);
            cfg_.hud_items.gpu_temp  = ho.get_bool("gpu_temp", true);
            cfg_.hud_items.gpu_load  = ho.get_bool("gpu_load", true);
            cfg_.hud_items.ram       = ho.get_bool("ram", false);
        }

        auto it_xh = root.obj.find("crosshair");
        if (it_xh != root.obj.end() && it_xh->second.is_obj()) {
            const auto& xo = it_xh->second;
            cfg_.crosshair.enabled = xo.get_bool("enabled", false);
            cfg_.crosshair.only_in_game = xo.get_bool("only_in_game", false);
            std::string xs = xo.get_str("style", "cross");
            if (xs == "cross" || xs == "dot" || xs == "t_cross" || xs == "circle_dot") cfg_.crosshair.style = xs;
            cfg_.crosshair.color_hex = sanitize_hex_color(xo.get_str("color_hex", "#00F5A0"));
            cfg_.crosshair.size = static_cast<int>(clampf(static_cast<float>(xo.get_num("size", 8)), 2.0f, 24.0f));
            cfg_.crosshair.thickness = static_cast<int>(clampf(static_cast<float>(xo.get_num("thickness", 2)), 1.0f, 6.0f));
            cfg_.crosshair.gap = static_cast<int>(clampf(static_cast<float>(xo.get_num("gap", 3)), 0.0f, 16.0f));
            cfg_.crosshair.center_dot = xo.get_bool("center_dot", true);
            cfg_.crosshair.outline = xo.get_bool("outline", true);
        }

        cfg_.screenshot_watermark = root.get_bool("screenshot_watermark", true);
        cfg_.screenshot_clipboard = root.get_bool("screenshot_clipboard", true);
        cfg_.thermal_alert_enabled = root.get_bool("thermal_alert_enabled", true);
        cfg_.gpu_temp_limit_c = clampf(static_cast<float>(root.get_num("gpu_temp_limit_c", 85.0)), 60.0f, 105.0f);
        cfg_.cpu_temp_limit_c = clampf(static_cast<float>(root.get_num("cpu_temp_limit_c", 92.0)), 60.0f, 110.0f);

        cfg_.hotkeys_enabled = root.get_bool("hotkeys_enabled", true);
        auto it_hk = root.obj.find("hotkeys");
        if (it_hk != root.obj.end() && it_hk->second.is_obj()) {
            for (auto& kv : cfg_.hotkeys) {
                auto f = it_hk->second.obj.find(kv.first);
                if (f != it_hk->second.obj.end() && f->second.is_str()) {
                    kv.second = f->second.str;
                }
            }
        }

        cfg_.auto_check_updates = root.get_bool("auto_check_updates", true);
        cfg_.github_repo = DEFAULT_GITHUB_REPO;
        cfg_.start_with_windows = root.get_bool("start_with_windows", false);
        cfg_.poll_interval_ms = static_cast<int>(clampf(static_cast<float>(root.get_num("poll_interval_ms", 400)), 100.0f, 5000.0f));
        cfg_.pro_etw_telemetry = root.get_bool("pro_etw_telemetry", false);
        cfg_.auto_boost_hz = root.get_bool("auto_boost_hz", false);
        cfg_.target_game_hz = static_cast<int>(clampf(static_cast<float>(root.get_num("target_game_hz", 0)), 0.0f, 540.0f));
        cfg_.auto_power_plan = root.get_bool("auto_power_plan", false);
        cfg_.deep_link_enabled = root.get_bool("deep_link_enabled", true);
    }

    bool save() {
        std::lock_guard<std::mutex> lk(mu_);
        return write_unlocked();
    }

    bool reset_to_defaults() {
        std::lock_guard<std::mutex> lk(mu_);
        cfg_ = AppConfig{};
        cfg_.profiles["VALORANT-Win64-Shipping.exe"] = GameProfile{false, 1.70f, 1.06f, 0.02f};
        return write_unlocked();
    }

private:
    mutable std::mutex mu_;
    std::wstring storage_dir_;
    std::wstring path_;
    bool is_portable_ = false;
    AppConfig cfg_;

    static std::string serialize(const AppConfig& c) {
        JsonBuilder jb(1536);
        jb.ch('{');
        jb.kv_str("app_name", "Game++");
        jb.kv_str("version", APP_VERSION);
        jb.kv_str("author", "NgNamm");
        jb.kv_str("language", c.language);
        jb.kv_str("theme", c.theme);
        jb.kv_str("color_backend", c.color_backend);
        jb.kv_float("saturation", c.saturation);
        jb.kv_float("contrast", c.contrast);
        jb.kv_float("brightness", c.brightness);

        jb.key("whitelist");
        jb.ch('[');
        for (size_t i = 0; i < c.whitelist.size(); ++i) {
            jb.comma_if(i > 0);
            jb.ch('"'); jb.raw(json_escape(c.whitelist[i])); jb.ch('"');
        }
        jb.raw("],");

        jb.key("profiles");
        jb.ch('{');
        size_t pi = 0;
        for (const auto& kv : c.profiles) {
            jb.comma_if(pi++ > 0);
            jb.key(kv.first);
            jb.ch('{');
            jb.kv_bool("use_custom", kv.second.use_custom);
            jb.kv_float("saturation", kv.second.saturation);
            jb.kv_float("contrast", kv.second.contrast);
            jb.kv_float("brightness", kv.second.brightness, 2, false);
            jb.ch('}');
        }
        jb.raw("},");

        jb.kv_bool("night_warmth_enabled", c.night_warmth_enabled);
        jb.kv_float("night_warmth", c.night_warmth);
        jb.kv_str("hud_mode", c.hud_mode);
        jb.kv_str("hud_position", c.hud_position);
        jb.kv_float("hud_opacity", c.hud_opacity);

        jb.key("hud_items");
        jb.ch('{');
        jb.kv_bool("brand", c.hud_items.brand);
        jb.kv_bool("fps", c.hud_items.fps);
        jb.kv_bool("fps_low", c.hud_items.fps_low);
        jb.kv_bool("frametime", c.hud_items.frametime);
        jb.kv_bool("cpu_temp", c.hud_items.cpu_temp);
        jb.kv_bool("cpu_load", c.hud_items.cpu_load);
        jb.kv_bool("gpu_temp", c.hud_items.gpu_temp);
        jb.kv_bool("gpu_load", c.hud_items.gpu_load);
        jb.kv_bool("ram", c.hud_items.ram, false);
        jb.raw("},");

        jb.key("crosshair");
        jb.ch('{');
        jb.kv_bool("enabled", c.crosshair.enabled);
        jb.kv_bool("only_in_game", c.crosshair.only_in_game);
        jb.kv_str("style", c.crosshair.style);
        jb.kv_str("color_hex", c.crosshair.color_hex);
        jb.kv_int("size", c.crosshair.size);
        jb.kv_int("thickness", c.crosshair.thickness);
        jb.kv_int("gap", c.crosshair.gap);
        jb.kv_bool("center_dot", c.crosshair.center_dot);
        jb.kv_bool("outline", c.crosshair.outline, false);
        jb.raw("},");

        jb.kv_bool("screenshot_watermark", c.screenshot_watermark);
        jb.kv_bool("screenshot_clipboard", c.screenshot_clipboard);
        jb.kv_bool("thermal_alert_enabled", c.thermal_alert_enabled);
        jb.kv_float("gpu_temp_limit_c", c.gpu_temp_limit_c);
        jb.kv_float("cpu_temp_limit_c", c.cpu_temp_limit_c);
        jb.kv_bool("hotkeys_enabled", c.hotkeys_enabled);

        jb.key("hotkeys");
        jb.ch('{');
        size_t hi = 0;
        for (const auto& kv : c.hotkeys) {
            jb.comma_if(hi++ > 0);
            jb.kv_str(kv.first, kv.second, false);
        }
        jb.raw("},");

        jb.kv_bool("auto_check_updates", c.auto_check_updates);
        jb.kv_str("github_repo", c.github_repo);
        jb.kv_bool("start_with_windows", c.start_with_windows);
        jb.kv_int("poll_interval_ms", c.poll_interval_ms);
        jb.kv_bool("pro_etw_telemetry", c.pro_etw_telemetry);
        jb.kv_bool("auto_boost_hz", c.auto_boost_hz);
        jb.kv_int("target_game_hz", c.target_game_hz);
        jb.kv_bool("auto_power_plan", c.auto_power_plan);
        jb.kv_bool("deep_link_enabled", c.deep_link_enabled, false);
        jb.ch('}');
        return jb.take();
    }

    bool write_unlocked() {
        return write_file_atomic(path_, serialize(cfg_));
    }
};

} // namespace gpp
