#pragma once
// security_core.hpp — Lõi bảo mật P0 cho Game++ v4.0 (By NgNamm)
// 1. Chống DLL Hijacking (SetDefaultDllDirectories + LoadLibraryExW LOAD_LIBRARY_SEARCH_SYSTEM32).
// 2. Xác thực mật mã: Windows CNG (bcrypt.dll) SHA-256/SHA-512 + Ed25519 chuẩn RFC 8032 (0 thư viện ngoài).
// 3. Kiểm soát chặt Allowlist domain HTTPS cho WinHTTP Redirect & trình duyệt ngoài.

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "common.hpp"
#include <bcrypt.h>
#include <winhttp.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <span>
#include <string>
#include <string_view>
#include <thread>

namespace gpp::sec {

// ---------------------------------------------------------------------------
// 1. Chống DLL Hijacking toàn tiến trình & RAII SecureLibrary
// ---------------------------------------------------------------------------
inline void init_process_dll_mitigations() noexcept {
    // Chỉ tìm kiếm DLL từ System32 mặc định (loại bỏ hoàn toàn thư mục Downloads / Current Working Directory)
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    SetSearchPathMode(BASE_SEARCH_PATH_ENABLE_SAFE_SEARCHMODE | BASE_SEARCH_PATH_PERMANENT);
}

inline bool is_trusted_absolute_dll_path(std::wstring_view path) noexcept {
    if (path.size() < 8 || path[1] != L':' || (path[2] != L'\\' && path[2] != L'/')) return false;
    if (path.find(L"..") != std::wstring_view::npos) return false;

    auto starts_with_icase = [](std::wstring_view full, std::wstring_view prefix) -> bool {
        if (prefix.empty() || full.size() < prefix.size()) return false;
        for (size_t i = 0; i < prefix.size(); ++i) {
            wchar_t a = full[i];
            wchar_t b = prefix[i];
            if (a >= L'A' && a <= L'Z') a = wchar_t(a - L'A' + L'a');
            if (b >= L'A' && b <= L'Z') b = wchar_t(b - L'A' + L'a');
            if (a != b) return false;
        }
        return true;
    };

    const wchar_t* env_vars[] = {L"SystemRoot", L"ProgramFiles", L"ProgramFiles(x86)", L"LOCALAPPDATA"};
    wchar_t buf[MAX_PATH * 2];
    for (const wchar_t* var : env_vars) {
        DWORD n = GetEnvironmentVariableW(var, buf, MAX_PATH * 2);
        if (n > 0 && n < MAX_PATH * 2) {
            if (starts_with_icase(path, std::wstring_view(buf, n))) return true;
        }
    }
    return false;
}

class SecureLibrary {
public:
    SecureLibrary() = default;
    ~SecureLibrary() { reset(); }

    SecureLibrary(const SecureLibrary&) = delete;
    SecureLibrary& operator=(const SecureLibrary&) = delete;
    SecureLibrary(SecureLibrary&& o) noexcept : h_(o.h_) { o.h_ = nullptr; }
    SecureLibrary& operator=(SecureLibrary&& o) noexcept {
        if (this != &o) { reset(); h_ = o.h_; o.h_ = nullptr; }
        return *this;
    }

    static SecureLibrary load_system(const wchar_t* dll_name) noexcept {
        SecureLibrary lib;
        if (dll_name && dll_name[0] != L'\0') {
            lib.h_ = LoadLibraryExW(dll_name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        }
        return lib;
    }

    static SecureLibrary load_trusted_absolute(const wchar_t* full_path) noexcept {
        SecureLibrary lib;
        if (full_path && is_trusted_absolute_dll_path(full_path)) {
            lib.h_ = LoadLibraryExW(full_path, nullptr,
                                    LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        }
        return lib;
    }

    void reset() noexcept {
        if (h_) {
            FreeLibrary(h_);
            h_ = nullptr;
        }
    }

    HMODULE handle() const noexcept { return h_; }
    explicit operator bool() const noexcept { return h_ != nullptr; }

    template <typename Fn>
    Fn get_proc(const char* name) const noexcept {
        if (!h_ || !name) return nullptr;
        return reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(h_, name)));
    }

private:
    HMODULE h_ = nullptr;
};

// ---------------------------------------------------------------------------
// 2. Windows CNG (bcrypt.dll) SHA-256 & SHA-512 — Không cần thư viện ngoài
// ---------------------------------------------------------------------------
namespace detail {
inline bool cng_hash_chunks(LPCWSTR alg_id,
                            std::initializer_list<std::span<const uint8_t>> chunks,
                            std::span<uint8_t> out) noexcept {
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_HASH_HANDLE hHash = nullptr;
    if (BCryptOpenAlgorithmProvider(&hAlg, alg_id, nullptr, 0) < 0) return false;

    bool ok = false;
    DWORD hash_len = 0, cb_res = 0;
    if (BCryptGetProperty(hAlg, BCRYPT_HASH_LENGTH, reinterpret_cast<PUCHAR>(&hash_len), sizeof(hash_len), &cb_res, 0) >= 0 &&
        hash_len == out.size()) {
        if (BCryptCreateHash(hAlg, &hHash, nullptr, 0, nullptr, 0, 0) >= 0) {
            ok = true;
            for (auto c : chunks) {
                if (!c.empty()) {
                    if (BCryptHashData(hHash, const_cast<PUCHAR>(c.data()), static_cast<ULONG>(c.size()), 0) < 0) {
                        ok = false;
                        break;
                    }
                }
            }
            if (ok && BCryptFinishHash(hHash, out.data(), static_cast<ULONG>(out.size()), 0) < 0) {
                ok = false;
            }
            BCryptDestroyHash(hHash);
        }
    }
    BCryptCloseAlgorithmProvider(hAlg, 0);
    return ok;
}
} // namespace detail

inline bool cng_sha256(std::span<const uint8_t> data, std::array<uint8_t, 32>& out) noexcept {
    return detail::cng_hash_chunks(BCRYPT_SHA256_ALGORITHM, {data}, out);
}

inline bool cng_sha512(std::initializer_list<std::span<const uint8_t>> chunks, std::array<uint8_t, 64>& out) noexcept {
    return detail::cng_hash_chunks(BCRYPT_SHA512_ALGORITHM, chunks, out);
}

inline std::string bytes_to_hex(std::span<const uint8_t> data) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(data.size() * 2);
    for (uint8_t b : data) {
        out.push_back(kHex[b >> 4]);
        out.push_back(kHex[b & 0x0F]);
    }
    return out;
}

inline bool hex_to_bytes(std::string_view hex, std::span<uint8_t> out) noexcept {
    if (hex.size() != out.size() * 2) return false;
    auto nib = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (size_t i = 0; i < out.size(); ++i) {
        int hi = nib(hex[i * 2]);
        int lo = nib(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = static_cast<uint8_t>((hi << 4) | lo);
    }
    return true;
}

// ---------------------------------------------------------------------------
// 3. Xác thực chữ ký số Ed25519 chuẩn RFC 8032 (Thuần C++20 + CNG SHA-512)
//    Tham chiếu toán học Public Domain (TweetNaCl / Curve25519 Twisted Edwards)
// ---------------------------------------------------------------------------
namespace ed25519 {

using gf = int64_t[16];

inline constexpr gf D  = {0x78a3, 0x1359, 0x4dca, 0x75eb, 0xd8ab, 0x4141, 0x0a4d, 0x0070,
                          0xe898, 0x7779, 0x4079, 0x8cc7, 0xfe73, 0x2b6f, 0x6cee, 0x5203};
inline constexpr gf D2 = {0xf159, 0x26b2, 0x9b94, 0xebd6, 0xb156, 0x8283, 0x149a, 0x00e0,
                          0xd130, 0xeef3, 0x80f2, 0x198e, 0xfce7, 0x56df, 0xd9dc, 0x2406};
inline constexpr gf X  = {0xd51a, 0x8f25, 0x2d60, 0xc956, 0xa7b2, 0x9525, 0xc760, 0x692c,
                          0xdc5c, 0xfdd6, 0xe231, 0xc0a4, 0x53fe, 0xcd6e, 0x36d3, 0x2169};
inline constexpr gf Y  = {0x6658, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666,
                          0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666};
inline constexpr gf I  = {0xa0b0, 0x4a0e, 0x1b27, 0xc4ee, 0xe478, 0xad2f, 0x1806, 0x2f43,
                          0xd7a7, 0x3dfb, 0x0099, 0x2b4d, 0xdf0b, 0x4fc1, 0x2480, 0x2b83};

inline constexpr uint8_t L_ORDER[32] = {
    0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10
};

inline void set25519(gf r, const gf a) noexcept {
    for (int i = 0; i < 16; ++i) r[i] = a[i];
}

inline void car25519(gf o) noexcept {
    for (int i = 0; i < 16; ++i) {
        o[i] += (1LL << 16);
        int64_t c = o[i] >> 16;
        o[(i + 1) * (i < 15)] += c - 1 + 37 * (c - 1) * (i == 15);
        o[i] -= c << 16;
    }
}

inline void sel25519(gf p, gf q, int b) noexcept {
    int64_t c = ~(b - 1);
    for (int i = 0; i < 16; ++i) {
        int64_t t = c & (p[i] ^ q[i]);
        p[i] ^= t;
        q[i] ^= t;
    }
}

inline void pack25519(uint8_t o[32], const gf n) noexcept {
    gf m, t;
    for (int i = 0; i < 16; ++i) t[i] = n[i];
    car25519(t); car25519(t); car25519(t);
    for (int j = 0; j < 2; ++j) {
        m[0] = t[0] - 0xffed;
        for (int i = 1; i < 15; ++i) {
            m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1);
            m[i - 1] &= 0xffff;
        }
        m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
        int b = static_cast<int>((m[15] >> 16) & 1);
        m[14] &= 0xffff;
        sel25519(t, m, 1 - b);
    }
    for (int i = 0; i < 16; ++i) {
        o[2 * i]     = static_cast<uint8_t>(t[i] & 0xff);
        o[2 * i + 1] = static_cast<uint8_t>(t[i] >> 8);
    }
}

inline void unpack25519(gf o, const uint8_t n[32]) noexcept {
    for (int i = 0; i < 16; ++i) o[i] = n[2 * i] + (static_cast<int64_t>(n[2 * i + 1]) << 8);
    o[15] &= 0x7fff;
}

inline void A(gf o, const gf a, const gf b) noexcept { for (int i = 0; i < 16; ++i) o[i] = a[i] + b[i]; }
inline void Z(gf o, const gf a, const gf b) noexcept { for (int i = 0; i < 16; ++i) o[i] = a[i] - b[i]; }

inline void M(gf o, const gf a, const gf b) noexcept {
    int64_t t[31] = {};
    for (int i = 0; i < 16; ++i)
        for (int j = 0; j < 16; ++j)
            t[i + j] += a[i] * b[j];
    for (int i = 0; i < 15; ++i) t[i] += 38 * t[i + 16];
    for (int i = 0; i < 16; ++i) o[i] = t[i];
    car25519(o); car25519(o);
}

inline void S(gf o, const gf a) noexcept { M(o, a, a); }

inline void inv25519(gf o, const gf i) noexcept {
    gf c;
    set25519(c, i);
    for (int a = 253; a >= 0; --a) {
        S(c, c);
        if (a != 2 && a != 4) M(c, c, i);
    }
    set25519(o, c);
}

inline void pow2523(gf o, const gf i) noexcept {
    gf c;
    set25519(c, i);
    for (int a = 250; a >= 0; --a) {
        S(c, c);
        if (a != 1) M(c, c, i);
    }
    set25519(o, c);
}

inline int neq25519(const gf a, const gf b) noexcept {
    uint8_t c[32], d[32];
    pack25519(c, a);
    pack25519(d, b);
    uint32_t diff = 0;
    for (int i = 0; i < 32; ++i) diff |= static_cast<uint32_t>(c[i] ^ d[i]);
    return diff != 0;
}

inline uint8_t par25519(const gf a) noexcept {
    uint8_t d[32];
    pack25519(d, a);
    return d[0] & 1;
}

inline void add(gf p[4], gf q[4]) noexcept {
    gf a, b, c, d, t, e, f, g, h;
    Z(a, p[1], p[0]); Z(t, q[1], q[0]); M(a, a, t);
    A(b, p[0], p[1]); A(t, q[0], q[1]); M(b, b, t);
    M(c, p[3], q[3]); M(c, c, D2);
    M(d, p[2], q[2]); A(d, d, d);
    Z(e, b, a); Z(f, d, c); A(g, d, c); A(h, b, a);
    M(p[0], e, f); M(p[1], h, g); M(p[2], g, f); M(p[3], e, h);
}

inline void cswap(gf p[4], gf q[4], uint8_t b) noexcept {
    for (int i = 0; i < 4; ++i) sel25519(p[i], q[i], b);
}

inline void pack(uint8_t r[32], gf p[4]) noexcept {
    gf tx, ty, zi;
    inv25519(zi, p[2]);
    M(tx, p[0], zi);
    M(ty, p[1], zi);
    pack25519(r, ty);
    r[31] ^= static_cast<uint8_t>(par25519(tx) << 7);
}

inline void scalarmult(gf p[4], gf q[4], const uint8_t s[32]) noexcept {
    gf gf0 = {0}, gf1 = {1};
    set25519(p[0], gf0); set25519(p[1], gf1); set25519(p[2], gf1); set25519(p[3], gf0);
    for (int i = 255; i >= 0; --i) {
        uint8_t b = (s[i / 8] >> (i & 7)) & 1;
        cswap(p, q, b);
        add(q, p);
        add(p, p);
        cswap(p, q, b);
    }
}

inline void scalarbase(gf p[4], const uint8_t s[32]) noexcept {
    gf gf1 = {1};
    gf q[4];
    set25519(q[0], X); set25519(q[1], Y); set25519(q[2], gf1); M(q[3], X, Y);
    scalarmult(p, q, s);
}

inline void reduce(uint8_t r[64]) noexcept {
    int64_t x[64] = {};
    for (int i = 0; i < 64; ++i) x[i] = r[i];
    for (int i = 63; i >= 32; --i) {
        int64_t carry = 0;
        for (int j = i - 32; j < i - 12; ++j) {
            x[j] += carry - 16 * x[i] * L_ORDER[j - (i - 32)];
            carry = (x[j] + 128) >> 8;
            x[j] -= carry << 8;
        }
        x[i - 12] += carry;
        x[i] = 0;
    }
    int64_t carry = 0;
    for (int j = 0; j < 32; ++j) {
        x[j] += carry - (x[31] >> 4) * L_ORDER[j];
        carry = x[j] >> 8;
        x[j] &= 255;
    }
    for (int j = 0; j < 32; ++j) x[j] -= carry * L_ORDER[j];
    for (int i = 0; i < 32; ++i) {
        x[i + 1] += x[i] >> 8;
        r[i] = static_cast<uint8_t>(x[i] & 255);
    }
}

inline bool unpackneg(gf r[4], const uint8_t p[32]) noexcept {
    gf gf0 = {0}, gf1 = {1};
    gf t, chk, num, den, den2, den4, den6;
    set25519(r[2], gf1);
    unpack25519(r[1], p);
    S(num, r[1]);
    M(den, num, D);
    Z(num, num, r[2]);
    A(den, r[2], den);

    S(den2, den);
    S(den4, den2);
    M(den6, den4, den2);
    M(t, den6, num);
    M(t, t, den);

    pow2523(t, t);
    M(t, t, num);
    M(t, t, den);
    M(t, t, den);
    M(r[0], t, den);

    S(chk, r[0]);
    M(chk, chk, den);
    if (neq25519(chk, num)) M(r[0], r[0], I);

    S(chk, r[0]);
    M(chk, chk, den);
    if (neq25519(chk, num)) return false;

    if (par25519(r[0]) == (p[31] >> 7)) Z(r[0], gf0, r[0]);
    M(r[3], r[0], r[1]);
    return true;
}

inline bool scalar_is_canonical(const uint8_t s[32]) noexcept {
    for (int i = 31; i >= 0; --i) {
        if (s[i] < L_ORDER[i]) return true;
        if (s[i] > L_ORDER[i]) return false;
    }
    return false; // s == L_ORDER không hợp lệ
}

inline bool verify(std::span<const uint8_t> msg,
                   std::span<const uint8_t, 64> sig,
                   std::span<const uint8_t, 32> pk) noexcept {
    // Chặn chữ ký biến thể (non-canonical S >= L) theo chuẩn RFC 8032
    if (!scalar_is_canonical(sig.data() + 32)) return false;

    gf p[4], q[4];
    if (!unpackneg(q, pk.data())) return false;

    std::array<uint8_t, 64> h{};
    if (!cng_sha512({sig.first<32>(), pk, msg}, h)) return false;
    reduce(h.data());

    scalarmult(p, q, h.data());
    scalarbase(q, sig.data() + 32);
    add(p, q);

    uint8_t t[32];
    pack(t, p);

    uint32_t diff = 0;
    for (int i = 0; i < 32; ++i) diff |= static_cast<uint32_t>(t[i] ^ sig[i]);
    return diff == 0;
}

} // namespace ed25519

// Public Key Ed25519 chính thức để xác thực bản cập nhật (32 byte).
// Giá trị toàn 0 = chưa cấu hình khóa phát hành (Updater áp dụng chính sách Fail-Closed,
// từ chối cài tự động và chỉ mở trang GitHub Release trên trình duyệt).
inline constexpr std::array<uint8_t, 32> GPP_RELEASE_ED25519_PUBKEY = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

inline bool is_release_pubkey_configured(std::span<const uint8_t, 32> pk = GPP_RELEASE_ED25519_PUBKEY) noexcept {
    for (uint8_t b : pk) {
        if (b != 0) return true;
    }
    return false;
}

// Xác minh chữ ký Ed25519 trên mã băm SHA-256 (32 byte) của file binary tải về
inline bool verify_binary_ed25519_sha256(std::span<const uint8_t> binary_bytes,
                                         std::span<const uint8_t, 64> sig,
                                         std::span<const uint8_t, 32> pk = GPP_RELEASE_ED25519_PUBKEY) noexcept {
    if (!is_release_pubkey_configured(pk)) return false;
    std::array<uint8_t, 32> digest{};
    if (!cng_sha256(binary_bytes, digest)) return false;
    return ed25519::verify(digest, sig, pk);
}

// ---------------------------------------------------------------------------
// 4. Kiểm soát Allowlist URL HTTPS cho WinHTTP Redirect & Trình duyệt ngoài
// ---------------------------------------------------------------------------
struct ParsedHttpsUrl {
    bool valid = false;
    std::wstring host;
    std::wstring path;
};

enum class UrlPolicy {
    GitHubUpdateOnly,
    GitHubPresetsOnly
};

inline std::wstring to_lower_wide_ascii(std::wstring_view s) {
    std::wstring out(s);
    for (wchar_t& c : out) {
        if (c >= L'A' && c <= L'Z') c = wchar_t(c - L'A' + L'a');
    }
    return out;
}

inline bool is_allowed_github_host(std::wstring_view host_lower, UrlPolicy policy) noexcept {
    if (policy == UrlPolicy::GitHubPresetsOnly) {
        return host_lower == L"raw.githubusercontent.com";
    }
    return host_lower == L"api.github.com" ||
           host_lower == L"github.com" ||
           host_lower == L"objects.githubusercontent.com" ||
           host_lower == L"release-assets.githubusercontent.com";
}

inline ParsedHttpsUrl parse_and_validate_https_url(std::wstring_view raw_url, UrlPolicy policy) {
    ParsedHttpsUrl res;
    if (raw_url.size() < 12 || raw_url.size() > 2048) return res;

    URL_COMPONENTSW uc{};
    uc.dwStructSize = sizeof(uc);
    uc.dwHostNameLength = static_cast<DWORD>(-1);
    uc.dwUrlPathLength = static_cast<DWORD>(-1);
    uc.dwExtraInfoLength = static_cast<DWORD>(-1);
    uc.dwUserNameLength = static_cast<DWORD>(-1);
    uc.dwPasswordLength = static_cast<DWORD>(-1);

    std::wstring url_copy(raw_url);
    if (!WinHttpCrackUrl(url_copy.c_str(), static_cast<DWORD>(url_copy.size()), 0, &uc)) {
        return res;
    }
    if (uc.nScheme != INTERNET_SCHEME_HTTPS || uc.nPort != INTERNET_DEFAULT_HTTPS_PORT) return res;
    if (uc.dwUserNameLength != 0 || uc.dwPasswordLength != 0) return res;
    if (!uc.lpszHostName || uc.dwHostNameLength == 0) return res;

    std::wstring host_lower = to_lower_wide_ascii(std::wstring_view(uc.lpszHostName, uc.dwHostNameLength));
    if (!is_allowed_github_host(host_lower, policy)) return res;

    std::wstring full_path;
    if (uc.lpszUrlPath && uc.dwUrlPathLength > 0) {
        full_path.assign(uc.lpszUrlPath, uc.dwUrlPathLength);
    } else {
        full_path = L"/";
    }
    if (uc.lpszExtraInfo && uc.dwExtraInfoLength > 0) {
        full_path.append(uc.lpszExtraInfo, uc.dwExtraInfoLength);
    }

    res.valid = true;
    res.host = std::move(host_lower);
    res.path = std::move(full_path);
    return res;
}

inline bool is_allowed_external_browser_url(std::string_view url) noexcept {
    if (url.size() < 12 || url.size() > 512) return false;
    if (url.rfind("https://", 0) != 0) return false;
    for (char c : url) {
        if (static_cast<unsigned char>(c) <= 0x20 || c == '"' || c == '\'' || c == '<' || c == '>' || c == '`') {
            return false;
        }
    }
    return url.rfind("https://github.com/NgNam1204/GamePlusPlus", 0) == 0 ||
           url.rfind("https://ngnam1204.github.io/GamePlusPlus", 0) == 0 ||
           url.rfind("https://www.virustotal.com/", 0) == 0 ||
           url.rfind("https://go.microsoft.com/fwlink/", 0) == 0;
}

// ---------------------------------------------------------------------------
// 5. P3.2: Deep Link gamepp://apply/<GPP-Code> + Same-User ACL Named Pipe IPC
// ---------------------------------------------------------------------------
inline std::string parse_gamepp_deep_link_uri(std::string_view raw_uri) {
    // Chỉ chấp nhận đúng dạng: gamepp://apply/<GPP-Code> (không khoảng trắng, không metachar)
    if (raw_uri.size() < 28 || raw_uri.size() > 112) return "";
    auto lo = [](char c) { return (c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : c; };
    constexpr std::string_view kPrefix = "gamepp://apply/";
    if (raw_uri.size() <= kPrefix.size()) return "";
    for (size_t i = 0; i < kPrefix.size(); ++i) {
        if (lo(raw_uri[i]) != kPrefix[i]) return "";
    }

    std::string_view payload = raw_uri.substr(kPrefix.size());
    while (!payload.empty() && payload.back() == '/') payload.remove_suffix(1);
    if (payload.size() < 22 || payload.size() > 64) return "";

    for (char c : payload) {
        bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                  (c >= '0' && c <= '9') || c == '-' || c == '+' || c == '_';
        if (!ok) return "";
    }

    DecodedGppCode d = decode_gpp_code(payload);
    return d.valid ? d.canonical : "";
}

inline std::wstring current_user_sid_string() {
    HANDLE hTok = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hTok) || !hTok) return L"";
    UniqueHandle tok_guard(hTok);

    DWORD needed = 0;
    GetTokenInformation(hTok, TokenUser, nullptr, 0, &needed);
    if (needed == 0 || needed > 4096) return L"";
    std::vector<uint8_t> buf(needed);
    if (!GetTokenInformation(hTok, TokenUser, buf.data(), needed, &needed)) return L"";

    auto* tu = reinterpret_cast<const TOKEN_USER*>(buf.data());
    auto adv = SecureLibrary::load_system(L"advapi32.dll");
    using ConvertSid_t = BOOL(WINAPI*)(PSID, LPWSTR*);
    auto fn = adv.get_proc<ConvertSid_t>("ConvertSidToStringSidW");
    if (!fn) return L"";

    LPWSTR sid_str = nullptr;
    if (!fn(tu->User.Sid, &sid_str) || !sid_str) return L"";
    std::wstring res(sid_str);
    LocalFree(sid_str);
    return res;
}

inline std::wstring build_same_user_pipe_name(std::wstring_view suffix = L"v4") {
    std::wstring sid = current_user_sid_string();
    if (sid.empty()) sid = L"local";
    return L"\\\\.\\pipe\\GamePlusPlus_DeepLink_" + std::wstring(suffix) + L"_" + sid;
}

inline bool send_same_user_pipe_message(const std::wstring& pipe_name, std::string_view msg) {
    if (msg.empty() || msg.size() > 160) return false;
    HANDLE h = CreateFileW(pipe_name.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    UniqueHandle guard(h);
    DWORD written = 0;
    return WriteFile(h, msg.data(), static_cast<DWORD>(msg.size()), &written, nullptr) != FALSE &&
           written == msg.size();
}

class SameUserPipeServer {
public:
    using OnMessageFn = std::function<void(const std::string&)>;

    SameUserPipeServer(std::wstring pipe_name, OnMessageFn on_msg)
        : pipe_name_(std::move(pipe_name)), on_msg_(std::move(on_msg)) {}

    ~SameUserPipeServer() { stop(); }

    bool start() {
        if (running_.exchange(true)) return true;
        worker_ = std::thread([this]() { serve_loop(); });
        return true;
    }

    void stop() {
        if (!running_.exchange(false)) return;
        // Gửi tín hiệu đóng lịch sự để đánh thức ConnectNamedPipe ngay lập tức
        send_same_user_pipe_message(pipe_name_, "QUIT");
        if (worker_.joinable()) worker_.join();
    }

private:
    void serve_loop() {
        std::wstring sid = current_user_sid_string();
        std::wstring sddl = sid.empty() ? L"D:(A;;GA;;;OW)" : (L"D:(A;;GA;;;" + sid + L")");

        auto adv = SecureLibrary::load_system(L"advapi32.dll");
        using ConvertSddl_t = BOOL(WINAPI*)(LPCWSTR, DWORD, PSECURITY_DESCRIPTOR*, PULONG);
        auto fn_sddl = adv.get_proc<ConvertSddl_t>("ConvertStringSecurityDescriptorToSecurityDescriptorW");

        PSECURITY_DESCRIPTOR pSD = nullptr;
        SECURITY_ATTRIBUTES sa{};
        SECURITY_ATTRIBUTES* psa = nullptr;
        if (fn_sddl && fn_sddl(sddl.c_str(), 1 /*SDDL_REVISION_1*/, &pSD, nullptr) && pSD) {
            sa.nLength = sizeof(sa);
            sa.lpSecurityDescriptor = pSD;
            sa.bInheritHandle = FALSE;
            psa = &sa;
        }

        while (running_.load()) {
            HANDLE hPipe = CreateNamedPipeW(
                pipe_name_.c_str(),
                PIPE_ACCESS_INBOUND,
                PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
                1, 0, 256, 0, psa
            );
            if (hPipe == INVALID_HANDLE_VALUE) {
                Sleep(200);
                continue;
            }
            BOOL connected = ConnectNamedPipe(hPipe, nullptr) ? TRUE : (GetLastError() == ERROR_PIPE_CONNECTED);
            if (connected && running_.load()) {
                char buf[200] = {};
                DWORD rd = 0;
                if (ReadFile(hPipe, buf, sizeof(buf) - 1, &rd, nullptr) && rd > 0) {
                    std::string msg(buf, rd);
                    if (msg != "QUIT" && on_msg_) on_msg_(msg);
                }
            }
            DisconnectNamedPipe(hPipe);
            CloseHandle(hPipe);
        }

        if (pSD) LocalFree(pSD);
    }

    std::wstring pipe_name_;
    OnMessageFn on_msg_;
    std::atomic<bool> running_{false};
    std::thread worker_;
};

} // namespace gpp::sec
