#pragma once
// common.hpp — Cấu trúc dữ liệu cốt lõi, trình đọc/ghi JSON gọn nhẹ, chuẩn hóa đường dẫn UTF-8/UTF-16
// và bộ mã hóa/giải mã GPP-Code cho Game++ v4.0 Native (By NgNamm).

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <shlobj.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <functional>
#include <iomanip>
#include <map>
#include <mutex>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace gpp {

constexpr const char* APP_VERSION = "4.0.0";
constexpr const char* AUTHOR_CREDIT = "By NgNamm";
constexpr const char* DEFAULT_GITHUB_REPO = "NgNam1204/GamePlusPlus";

inline float clampf(float v, float lo, float hi) {
    return std::max(lo, std::min(hi, v));
}

inline std::wstring utf8_to_wide(const std::string& str) {
    if (str.empty()) return L"";
    int sz = MultiByteToWideChar(CP_UTF8, 0, str.data(), (int)str.size(), nullptr, 0);
    if (sz <= 0) return L"";
    std::wstring out(sz, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, str.data(), (int)str.size(), out.data(), sz);
    return out;
}

inline std::string wide_to_utf8(const std::wstring& wstr) {
    if (wstr.empty()) return "";
    int sz = WideCharToMultiByte(CP_UTF8, 0, wstr.data(), (int)wstr.size(), nullptr, 0, nullptr, nullptr);
    if (sz <= 0) return "";
    std::string out(sz, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wstr.data(), (int)wstr.size(), out.data(), sz, nullptr, nullptr);
    return out;
}

inline std::string to_lower_ascii(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    }
    return s;
}

inline std::string trim_str(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ') ++a;
    while (b > a && (unsigned char)s[b - 1] <= ' ') --b;
    return s.substr(a, b - a);
}

inline std::string normalize_exe_name(const std::string& raw) {
    std::string s = trim_str(raw);
    while (!s.empty() && (s.front() == '"' || s.front() == '\'')) s.erase(s.begin());
    while (!s.empty() && (s.back() == '"' || s.back() == '\'')) s.pop_back();
    size_t slash = s.find_last_of("/\\");
    if (slash != std::string::npos) s = s.substr(slash + 1);
    s = trim_str(s);
    if (s.empty()) return "";
    std::string low = to_lower_ascii(s);
    if (low.size() < 4 || low.substr(low.size() - 4) != ".exe") {
        s += ".exe";
    }
    return s;
}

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

inline std::string json_escape(const std::string& s) {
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
                    char hex[8];
                    std::snprintf(hex, sizeof(hex), "\\u%04x", (unsigned)c);
                    out += hex;
                } else {
                    out.push_back((char)c);
                }
        }
    }
    return out;
}

// ---------------------------------------------------------------------------
// Minimal Recursive-Descent JSON Value (Zero external library needed!)
// ---------------------------------------------------------------------------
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
    explicit JsonParser(const std::string& src) : s_(src), i_(0) {}

    bool parse(JsonVal& out) {
        skip_ws();
        if (!parse_val(out)) return false;
        skip_ws();
        return true;
    }

private:
    const std::string& s_;
    size_t i_;

    void skip_ws() {
        while (i_ < s_.size() && (unsigned char)s_[i_] <= ' ') ++i_;
    }

    bool parse_val(JsonVal& v) {
        skip_ws();
        if (i_ >= s_.size()) return false;
        char c = s_[i_];
        if (c == '{') return parse_obj(v);
        if (c == '[') return parse_arr(v);
        if (c == '"') {
            v.type = JsonVal::String;
            return parse_str(v.str);
        }
        if (c == 't' && s_.compare(i_, 4, "true") == 0) {
            v.type = JsonVal::Bool; v.b = true; i_ += 4; return true;
        }
        if (c == 'f' && s_.compare(i_, 5, "false") == 0) {
            v.type = JsonVal::Bool; v.b = false; i_ += 5; return true;
        }
        if (c == 'n' && s_.compare(i_, 4, "null") == 0) {
            v.type = JsonVal::Null; i_ += 4; return true;
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            const char* start = s_.c_str() + i_;
            char* endp = nullptr;
            double d = std::strtod(start, &endp);
            if (endp == start) return false;
            v.type = JsonVal::Number;
            v.num = d;
            i_ = (size_t)(endp - s_.c_str());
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
                        unsigned code = (unsigned)std::strtoul(s_.substr(i_, 4).c_str(), nullptr, 16);
                        i_ += 4;
                        if (code < 0x80) out.push_back((char)code);
                        else if (code < 0x800) {
                            out.push_back((char)(0xC0 | (code >> 6)));
                            out.push_back((char)(0x80 | (code & 0x3F)));
                        } else {
                            out.push_back((char)(0xE0 | (code >> 12)));
                            out.push_back((char)(0x80 | ((code >> 6) & 0x3F)));
                            out.push_back((char)(0x80 | (code & 0x3F)));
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

    bool parse_arr(JsonVal& v) {
        v.type = JsonVal::Array;
        v.arr.clear();
        ++i_;
        skip_ws();
        if (i_ < s_.size() && s_[i_] == ']') { ++i_; return true; }
        while (i_ < s_.size()) {
            JsonVal elem;
            if (!parse_val(elem)) return false;
            v.arr.push_back(std::move(elem));
            skip_ws();
            if (i_ < s_.size() && s_[i_] == ',') { ++i_; continue; }
            if (i_ < s_.size() && s_[i_] == ']') { ++i_; return true; }
            return false;
        }
        return false;
    }

    bool parse_obj(JsonVal& v) {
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
            if (!parse_val(val)) return false;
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
// Cấu trúc Hồ sơ Game & Cấu hình ứng dụng v4.0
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

struct AppConfig {
    std::string language = "vi";        // "vi" | "en"
    std::string theme = "dark";         // "dark" | "light"
    std::string color_backend = "dwm";  // "dwm" | "nvapi"

    float saturation = 1.65f;
    float contrast = 1.05f;
    float brightness = 0.02f;

    std::vector<std::string> whitelist = {"VALORANT-Win64-Shipping.exe"};
    std::map<std::string, GameProfile> profiles;

    bool night_warmth_enabled = false;
    float night_warmth = 0.35f;

    std::string hud_mode = "always";        // "always" | "in_game" | "off"
    std::string hud_position = "top_center";// 6 anchors
    float hud_opacity = 0.92f;
    HudItems hud_items;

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
};

// ---------------------------------------------------------------------------
// Mã hóa & Giải mã GPP-Code (VD: GPP1-VALPRO-S175-C108-B+02-W00)
// ---------------------------------------------------------------------------
inline std::string encode_gpp_code(float sat, float con, float bri, float warmth = 0.0f, const std::string& raw_tag = "CUSTOM") {
    std::string tag;
    for (char c : raw_tag) {
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) tag.push_back(c);
        else if (c >= 'a' && c <= 'z') tag.push_back(char(c - 'a' + 'A'));
    }
    if (tag.size() < 2) tag = "CUSTOM";
    if (tag.size() > 10) tag.resize(10);

    int s_i = (int)std::lround(clampf(sat, 1.0f, 2.2f) * 100.0f);
    int c_i = (int)std::lround(clampf(con, 0.8f, 1.5f) * 100.0f);
    int b_i = (int)std::lround(clampf(bri, -0.2f, 0.2f) * 100.0f);
    int w_i = (int)std::lround(clampf(warmth, 0.0f, 1.0f) * 100.0f);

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

inline DecodedGppCode decode_gpp_code(const std::string& text) {
    DecodedGppCode res;
    static const std::regex re(R"(GPP1-([A-Za-z0-9_]{2,14})-S(\d{3})-C(\d{3})-B([+-]\d{2})(?:-W(\d{2}))?)", std::regex::icase);
    std::smatch m;
    if (!std::regex_search(text, m, re)) return res;

    res.valid = true;
    res.tag = m[1].str();
    res.saturation = std::round(clampf(std::stoi(m[2].str()) / 100.0f, 1.0f, 2.2f) * 100.0f) / 100.0f;
    res.contrast   = std::round(clampf(std::stoi(m[3].str()) / 100.0f, 0.8f, 1.5f) * 100.0f) / 100.0f;
    res.brightness = std::round(clampf(std::stoi(m[4].str()) / 100.0f, -0.2f, 0.2f) * 100.0f) / 100.0f;
    res.warmth     = m[5].matched ? (std::round(clampf(std::stoi(m[5].str()) / 100.0f, 0.0f, 1.0f) * 100.0f) / 100.0f) : 0.0f;
    res.canonical  = encode_gpp_code(res.saturation, res.contrast, res.brightness, res.warmth, res.tag);
    return res;
}

// ---------------------------------------------------------------------------
// ConfigManager (Đọc/ghi nguyên tử config.json + tương thích hoàn toàn bản v3)
// ---------------------------------------------------------------------------
class ConfigManager {
public:
    ConfigManager() {
        path_ = get_app_dir() + L"\\config.json";
        load();
    }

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

        std::ifstream ifs(path_.c_str(), std::ios::binary);
        if (!ifs) {
            write_unlocked();
            return;
        }
        std::string raw((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
        ifs.close();

        JsonVal root;
        JsonParser parser(raw);
        if (!parser.parse(root) || !root.is_obj()) {
            write_unlocked();
            return;
        }

        std::string lang = root.get_str("language", "vi");
        cfg_.language = (lang == "en") ? "en" : "vi";

        std::string th = root.get_str("theme", "dark");
        if (th == "arctic_light" || th == "discord_light" || th == "light") cfg_.theme = "light";
        else cfg_.theme = "dark";

        std::string cb = root.get_str("color_backend", "dwm");
        cfg_.color_backend = (cb == "nvapi") ? "nvapi" : "dwm";

        cfg_.saturation = clampf((float)root.get_num("saturation", 1.65), 1.0f, 2.2f);
        cfg_.contrast   = clampf((float)root.get_num("contrast", 1.05), 0.8f, 1.5f);
        cfg_.brightness = clampf((float)root.get_num("brightness", 0.02), -0.2f, 0.2f);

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
                gp.saturation = clampf((float)kv.second.get_num("saturation", cfg_.saturation), 1.0f, 2.2f);
                gp.contrast   = clampf((float)kv.second.get_num("contrast", cfg_.contrast), 0.8f, 1.5f);
                gp.brightness = clampf((float)kv.second.get_num("brightness", cfg_.brightness), -0.2f, 0.2f);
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
        cfg_.night_warmth = clampf((float)root.get_num("night_warmth", 0.35), 0.0f, 1.0f);

        std::string hm = root.get_str("hud_mode", "always");
        cfg_.hud_mode = (hm == "in_game" || hm == "off") ? hm : "always";

        std::string hp = root.get_str("hud_position", "top_center");
        if (hp == "top_left" || hp == "top_center" || hp == "top_right" ||
            hp == "bottom_left" || hp == "bottom_center" || hp == "bottom_right") {
            cfg_.hud_position = hp;
        }
        cfg_.hud_opacity = clampf((float)root.get_num("hud_opacity", 0.92), 0.40f, 1.0f);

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

        cfg_.screenshot_watermark = root.get_bool("screenshot_watermark", true);
        cfg_.screenshot_clipboard = root.get_bool("screenshot_clipboard", true);
        cfg_.thermal_alert_enabled = root.get_bool("thermal_alert_enabled", true);
        cfg_.gpu_temp_limit_c = clampf((float)root.get_num("gpu_temp_limit_c", 85.0), 60.0f, 105.0f);
        cfg_.cpu_temp_limit_c = clampf((float)root.get_num("cpu_temp_limit_c", 92.0), 60.0f, 110.0f);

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
        std::string repo = trim_str(root.get_str("github_repo", DEFAULT_GITHUB_REPO));
        if (repo.find('/') != std::string::npos) cfg_.github_repo = repo;
        cfg_.start_with_windows = root.get_bool("start_with_windows", false);
        cfg_.poll_interval_ms = (int)clampf((float)root.get_num("poll_interval_ms", 400), 100.0f, 5000.0f);
    }

    bool save() {
        std::lock_guard<std::mutex> lk(mu_);
        return write_unlocked();
    }

private:
    mutable std::mutex mu_;
    std::wstring path_;
    AppConfig cfg_;

    static std::string fmt_f(float v) {
        char b[32];
        std::snprintf(b, sizeof(b), "%.2f", v);
        return b;
    }

    static std::string serialize(const AppConfig& c) {
        std::ostringstream o;
        o << "{\n";
        o << "  \"app_name\": \"Game++\",\n";
        o << "  \"version\": \"" << APP_VERSION << "\",\n";
        o << "  \"author\": \"NgNamm\",\n";
        o << "  \"language\": \"" << json_escape(c.language) << "\",\n";
        o << "  \"theme\": \"" << json_escape(c.theme) << "\",\n";
        o << "  \"color_backend\": \"" << json_escape(c.color_backend) << "\",\n";
        o << "  \"saturation\": " << fmt_f(c.saturation) << ",\n";
        o << "  \"contrast\": " << fmt_f(c.contrast) << ",\n";
        o << "  \"brightness\": " << fmt_f(c.brightness) << ",\n";

        o << "  \"whitelist\": [\n";
        for (size_t i = 0; i < c.whitelist.size(); ++i) {
            o << "    \"" << json_escape(c.whitelist[i]) << "\"" << (i + 1 < c.whitelist.size() ? "," : "") << "\n";
        }
        o << "  ],\n";

        o << "  \"profiles\": {\n";
        size_t pi = 0;
        for (const auto& kv : c.profiles) {
            o << "    \"" << json_escape(kv.first) << "\": { "
              << "\"use_custom\": " << (kv.second.use_custom ? "true" : "false") << ", "
              << "\"saturation\": " << fmt_f(kv.second.saturation) << ", "
              << "\"contrast\": " << fmt_f(kv.second.contrast) << ", "
              << "\"brightness\": " << fmt_f(kv.second.brightness) << " }"
              << (++pi < c.profiles.size() ? "," : "") << "\n";
        }
        o << "  },\n";

        o << "  \"night_warmth_enabled\": " << (c.night_warmth_enabled ? "true" : "false") << ",\n";
        o << "  \"night_warmth\": " << fmt_f(c.night_warmth) << ",\n";
        o << "  \"hud_mode\": \"" << json_escape(c.hud_mode) << "\",\n";
        o << "  \"hud_position\": \"" << json_escape(c.hud_position) << "\",\n";
        o << "  \"hud_opacity\": " << fmt_f(c.hud_opacity) << ",\n";

        o << "  \"hud_items\": {\n"
          << "    \"brand\": " << (c.hud_items.brand ? "true" : "false") << ",\n"
          << "    \"fps\": " << (c.hud_items.fps ? "true" : "false") << ",\n"
          << "    \"fps_low\": " << (c.hud_items.fps_low ? "true" : "false") << ",\n"
          << "    \"frametime\": " << (c.hud_items.frametime ? "true" : "false") << ",\n"
          << "    \"cpu_temp\": " << (c.hud_items.cpu_temp ? "true" : "false") << ",\n"
          << "    \"cpu_load\": " << (c.hud_items.cpu_load ? "true" : "false") << ",\n"
          << "    \"gpu_temp\": " << (c.hud_items.gpu_temp ? "true" : "false") << ",\n"
          << "    \"gpu_load\": " << (c.hud_items.gpu_load ? "true" : "false") << ",\n"
          << "    \"ram\": " << (c.hud_items.ram ? "true" : "false") << "\n"
          << "  },\n";

        o << "  \"screenshot_watermark\": " << (c.screenshot_watermark ? "true" : "false") << ",\n";
        o << "  \"screenshot_clipboard\": " << (c.screenshot_clipboard ? "true" : "false") << ",\n";
        o << "  \"thermal_alert_enabled\": " << (c.thermal_alert_enabled ? "true" : "false") << ",\n";
        o << "  \"gpu_temp_limit_c\": " << fmt_f(c.gpu_temp_limit_c) << ",\n";
        o << "  \"cpu_temp_limit_c\": " << fmt_f(c.cpu_temp_limit_c) << ",\n";
        o << "  \"hotkeys_enabled\": " << (c.hotkeys_enabled ? "true" : "false") << ",\n";

        o << "  \"hotkeys\": {\n";
        size_t hi = 0;
        for (const auto& kv : c.hotkeys) {
            o << "    \"" << json_escape(kv.first) << "\": \"" << json_escape(kv.second) << "\""
              << (++hi < c.hotkeys.size() ? "," : "") << "\n";
        }
        o << "  },\n";

        o << "  \"auto_check_updates\": " << (c.auto_check_updates ? "true" : "false") << ",\n";
        o << "  \"github_repo\": \"" << json_escape(c.github_repo) << "\",\n";
        o << "  \"start_with_windows\": " << (c.start_with_windows ? "true" : "false") << ",\n";
        o << "  \"poll_interval_ms\": " << c.poll_interval_ms << "\n";
        o << "}\n";
        return o.str();
    }

    bool write_unlocked() {
        std::wstring tmp = path_ + L".tmp";
        std::ofstream ofs(tmp.c_str(), std::ios::binary | std::ios::trunc);
        if (!ofs) return false;
        std::string data = serialize(cfg_);
        ofs.write(data.data(), (std::streamsize)data.size());
        ofs.close();
        return MoveFileExW(tmp.c_str(), path_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    }
};

} // namespace gpp
