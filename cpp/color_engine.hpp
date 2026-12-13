#pragma once
// color_engine.hpp — Lõi xử lý màu Hybrid C++20 + SIMD AVX2/SSE2 cho Game++ v4.0 (By NgNamm)
// 1. DWM 5x5 GPU Color Matrix qua Magnification.dll trên luồng TLS chuyên biệt (tự phục hồi sau Sleep/Unlock/DisplayChange).
// 2. NVAPI Hardware Digital Vibrance (nvapi64.dll) tùy chọn cho PC cắm màn hình trực tiếp vào card rời NVIDIA.
// 3. Vector hóa SIMD AVX2 (8 pixel/lệnh) & SSE2 (4 pixel/lệnh) với runtime CPUID fallback (< 0.4 ms @ 1080p, < 0.9 ms @ 4K).
// 4. Phát hiện xung đột Windows HDR (CCD DisplayConfig) & Windows Night Light.

#include "common.hpp"
#include "security_core.hpp"
#include <immintrin.h>
#if defined(_MSC_VER)
#include <intrin.h>
#else
#include <cpuid.h>
#endif
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <thread>

namespace gpp {

struct ColorMatrix5x5 {
    float m[5][5] = {};

    static ColorMatrix5x5 identity() noexcept {
        ColorMatrix5x5 res{};
        for (int i = 0; i < 5; ++i) res.m[i][i] = 1.0f;
        return res;
    }

    static ColorMatrix5x5 build(float sat, float con, float bri, float warmth = 0.0f) noexcept {
        sat    = safe_clampf(sat,    0.80f, 2.20f, 1.0f);
        con    = safe_clampf(con,    0.80f, 1.50f, 1.0f);
        bri    = safe_clampf(bri,   -0.20f, 0.20f, 0.0f);
        warmth = safe_clampf(warmth, 0.00f, 1.00f, 0.0f);

        constexpr float Lr = 0.2126f;
        constexpr float Lg = 0.7152f;
        constexpr float Lb = 0.0722f;

        float sr0 = (1.0f - sat) * Lr;
        float sr1 = (1.0f - sat) * Lg;
        float sr2 = (1.0f - sat) * Lb;

        ColorMatrix5x5 out{};
        out.m[0][0] = (sr0 + sat) * con;
        out.m[0][1] = sr0 * con;
        out.m[0][2] = sr0 * con;

        out.m[1][0] = sr1 * con;
        out.m[1][1] = (sr1 + sat) * con;
        out.m[1][2] = sr1 * con;

        out.m[2][0] = sr2 * con;
        out.m[2][1] = sr2 * con;
        out.m[2][2] = (sr2 + sat) * con;

        out.m[3][3] = 1.0f;

        float t = 0.5f * (1.0f - con) + bri;
        out.m[4][0] = t;
        out.m[4][1] = t;
        out.m[4][2] = t;
        out.m[4][4] = 1.0f;

        if (warmth > 0.001f) {
            float wr = 1.0f + 0.04f * warmth;
            float wg = 1.0f - 0.06f * warmth;
            float wb = 1.0f - 0.28f * warmth;
            for (int r : {0, 1, 2, 4}) {
                out.m[r][0] *= wr;
                out.m[r][1] *= wg;
                out.m[r][2] *= wb;
            }
        }
        return out;
    }

    bool approx_equal(const ColorMatrix5x5& o, float eps = 1e-4f) const noexcept {
        for (int r = 0; r < 5; ++r)
            for (int c = 0; c < 5; ++c)
                if (std::fabs(m[r][c] - o.m[r][c]) > eps) return false;
        return true;
    }
};

// ---------------------------------------------------------------------------
// P2.2: Vector hóa SIMD (AVX2 / SSE2 + Runtime CPUID Fallback) cho ảnh BGRA
// Hệ số Fixed-Point Q7.8 (nhân 256): làn thứ 4 đặt hằng số 128, t_q = round(t * 255 * 2)
// ---------------------------------------------------------------------------
struct FixedMatrixQ8 {
    // Thứ tự 4 làn int16 cho mỗi pixel [B, G, R, 128]: [m2c (B), m1c (G), m0c (R), tc (offset*2)]
    int16_t coeff_b[4];
    int16_t coeff_g[4];
    int16_t coeff_r[4];

    static FixedMatrixQ8 from(const ColorMatrix5x5& mat) noexcept {
        FixedMatrixQ8 q{};
        auto c16 = [](float v) -> int16_t {
            int32_t r = static_cast<int32_t>(std::lround(v * 256.0f));
            return static_cast<int16_t>(std::max(-32000, std::min(32000, r)));
        };
        auto t16 = [](float v) -> int16_t {
            int32_t r = static_cast<int32_t>(std::lround(v * 255.0f * 2.0f));
            return static_cast<int16_t>(std::max(-32000, std::min(32000, r)));
        };
        // Kênh đầu ra B (cột 2), G (cột 1), R (cột 0)
        q.coeff_b[0] = c16(mat.m[2][2]); q.coeff_b[1] = c16(mat.m[1][2]); q.coeff_b[2] = c16(mat.m[0][2]); q.coeff_b[3] = t16(mat.m[4][2]);
        q.coeff_g[0] = c16(mat.m[2][1]); q.coeff_g[1] = c16(mat.m[1][1]); q.coeff_g[2] = c16(mat.m[0][1]); q.coeff_g[3] = t16(mat.m[4][1]);
        q.coeff_r[0] = c16(mat.m[2][0]); q.coeff_r[1] = c16(mat.m[1][0]); q.coeff_r[2] = c16(mat.m[0][0]); q.coeff_r[3] = t16(mat.m[4][0]);
        return q;
    }
};

inline bool cpu_supports_avx2() noexcept {
    static const bool has_avx2 = []() noexcept -> bool {
#if defined(_MSC_VER)
        int info[4] = {};
        __cpuid(info, 0);
        if (info[0] < 7) return false;
        __cpuid(info, 1);
        bool osxsave = (info[2] & (1 << 27)) != 0;
        bool avx     = (info[2] & (1 << 28)) != 0;
        if (!osxsave || !avx) return false;
        unsigned long long xcr0 = _xgetbv(0);
        if ((xcr0 & 0x6ull) != 0x6ull) return false;
        __cpuidex(info, 7, 0);
        return (info[1] & (1 << 5)) != 0;
#else
        unsigned int eax = 0, ebx = 0, ecx = 0, edx = 0;
        if (!__get_cpuid(1, &eax, &ebx, &ecx, &edx)) return false;
        if ((ecx & (1u << 27)) == 0 || (ecx & (1u << 28)) == 0) return false;
        uint32_t xcr0_lo = 0, xcr0_hi = 0;
        __asm__ volatile("xgetbv" : "=a"(xcr0_lo), "=d"(xcr0_hi) : "c"(0));
        if ((xcr0_lo & 0x6u) != 0x6u) return false;
        if (!__get_cpuid_count(7, 0, &eax, &ebx, &ecx, &edx)) return false;
        return (ebx & (1u << 5)) != 0;
#endif
    }();
    return has_avx2;
}

inline void apply_color_matrix_bgra_scalar(std::span<uint8_t> bgra, const ColorMatrix5x5& mat) noexcept {
    const size_t n = bgra.size() / 4;
    if (n == 0) return;
    const FixedMatrixQ8 q = FixedMatrixQ8::from(mat);
    uint8_t* p = bgra.data();
    for (size_t i = 0; i < n; ++i) {
        int32_t b = p[i * 4 + 0];
        int32_t g = p[i * 4 + 1];
        int32_t r = p[i * 4 + 2];

        int32_t nb = (b * q.coeff_b[0] + g * q.coeff_b[1] + r * q.coeff_b[2] + 128 * q.coeff_b[3] + 128) >> 8;
        int32_t ng = (b * q.coeff_g[0] + g * q.coeff_g[1] + r * q.coeff_g[2] + 128 * q.coeff_g[3] + 128) >> 8;
        int32_t nr = (b * q.coeff_r[0] + g * q.coeff_r[1] + r * q.coeff_r[2] + 128 * q.coeff_r[3] + 128) >> 8;

        p[i * 4 + 0] = static_cast<uint8_t>(nb < 0 ? 0 : (nb > 255 ? 255 : nb));
        p[i * 4 + 1] = static_cast<uint8_t>(ng < 0 ? 0 : (ng > 255 ? 255 : ng));
        p[i * 4 + 2] = static_cast<uint8_t>(nr < 0 ? 0 : (nr > 255 ? 255 : nr));
    }
}

// SSE2: Xử lý 4 pixel (16 byte) mỗi chu kỳ — có sẵn trên 100% CPU x86-64
inline void apply_color_matrix_bgra_sse2(std::span<uint8_t> bgra, const ColorMatrix5x5& mat) noexcept {
    const size_t n = bgra.size() / 4;
    if (n == 0) return;
    const FixedMatrixQ8 q = FixedMatrixQ8::from(mat);

    const __m128i wb = _mm_setr_epi16(q.coeff_b[0], q.coeff_b[1], q.coeff_b[2], q.coeff_b[3],
                                      q.coeff_b[0], q.coeff_b[1], q.coeff_b[2], q.coeff_b[3]);
    const __m128i wg = _mm_setr_epi16(q.coeff_g[0], q.coeff_g[1], q.coeff_g[2], q.coeff_g[3],
                                      q.coeff_g[0], q.coeff_g[1], q.coeff_g[2], q.coeff_g[3]);
    const __m128i wr = _mm_setr_epi16(q.coeff_r[0], q.coeff_r[1], q.coeff_r[2], q.coeff_r[3],
                                      q.coeff_r[0], q.coeff_r[1], q.coeff_r[2], q.coeff_r[3]);

    const __m128i zero = _mm_setzero_si128();
    const __m128i mask_rgb16 = _mm_setr_epi16(-1, -1, -1, 0, -1, -1, -1, 0);
    const __m128i lane3_128  = _mm_setr_epi16(0, 0, 0, 128, 0, 0, 0, 128);
    const __m128i round_128  = _mm_set1_epi32(128);
    const __m128i max_255    = _mm_set1_epi32(255);
    const __m128i alpha_mask = _mm_set1_epi32(static_cast<int>(0xFF000000u));

    auto eval_chan4 = [&](__m128i lo16, __m128i hi16, __m128i w) -> __m128i {
        __m128i m01 = _mm_madd_epi16(lo16, w); // [p0a, p0b, p1a, p1b]
        __m128i m23 = _mm_madd_epi16(hi16, w); // [p2a, p2b, p3a, p3b]
        __m128i even = _mm_castps_si128(_mm_shuffle_ps(_mm_castsi128_ps(m01), _mm_castsi128_ps(m23), _MM_SHUFFLE(2, 0, 2, 0)));
        __m128i odd  = _mm_castps_si128(_mm_shuffle_ps(_mm_castsi128_ps(m01), _mm_castsi128_ps(m23), _MM_SHUFFLE(3, 1, 3, 1)));
        __m128i sum  = _mm_srai_epi32(_mm_add_epi32(_mm_add_epi32(even, odd), round_128), 8);
        // Clamp [0..255] thuần SSE2 qua pack signed 32->16 rồi pack unsigned 16->8->32
        __m128i p16  = _mm_packs_epi32(sum, sum);
        __m128i p8   = _mm_packus_epi16(p16, p16);
        __m128i u16  = _mm_unpacklo_epi8(p8, zero);
        (void)max_255;
        return _mm_unpacklo_epi16(u16, zero);
    };

    uint8_t* ptr = bgra.data();
    size_t i = 0;
    for (; i + 4 <= n; i += 4) {
        __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(ptr + i * 4));
        __m128i a_orig = _mm_and_si128(v, alpha_mask);

        __m128i lo16 = _mm_or_si128(_mm_and_si128(_mm_unpacklo_epi8(v, zero), mask_rgb16), lane3_128);
        __m128i hi16 = _mm_or_si128(_mm_and_si128(_mm_unpackhi_epi8(v, zero), mask_rgb16), lane3_128);

        __m128i nb = eval_chan4(lo16, hi16, wb);
        __m128i ng = _mm_slli_epi32(eval_chan4(lo16, hi16, wg), 8);
        __m128i nr = _mm_slli_epi32(eval_chan4(lo16, hi16, wr), 16);

        __m128i out = _mm_or_si128(_mm_or_si128(nb, ng), _mm_or_si128(nr, a_orig));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(ptr + i * 4), out);
    }
    if (i < n) {
        apply_color_matrix_bgra_scalar(bgra.subspan(i * 4), mat);
    }
}

#if !defined(_MSC_VER)
__attribute__((target("avx2")))
#endif
inline void apply_color_matrix_bgra_avx2(std::span<uint8_t> bgra, const ColorMatrix5x5& mat) noexcept {
    const size_t n = bgra.size() / 4;
    if (n == 0) return;
    const FixedMatrixQ8 q = FixedMatrixQ8::from(mat);

    const __m256i wb = _mm256_setr_epi16(
        q.coeff_b[0], q.coeff_b[1], q.coeff_b[2], q.coeff_b[3], q.coeff_b[0], q.coeff_b[1], q.coeff_b[2], q.coeff_b[3],
        q.coeff_b[0], q.coeff_b[1], q.coeff_b[2], q.coeff_b[3], q.coeff_b[0], q.coeff_b[1], q.coeff_b[2], q.coeff_b[3]);
    const __m256i wg = _mm256_setr_epi16(
        q.coeff_g[0], q.coeff_g[1], q.coeff_g[2], q.coeff_g[3], q.coeff_g[0], q.coeff_g[1], q.coeff_g[2], q.coeff_g[3],
        q.coeff_g[0], q.coeff_g[1], q.coeff_g[2], q.coeff_g[3], q.coeff_g[0], q.coeff_g[1], q.coeff_g[2], q.coeff_g[3]);
    const __m256i wr = _mm256_setr_epi16(
        q.coeff_r[0], q.coeff_r[1], q.coeff_r[2], q.coeff_r[3], q.coeff_r[0], q.coeff_r[1], q.coeff_r[2], q.coeff_r[3],
        q.coeff_r[0], q.coeff_r[1], q.coeff_r[2], q.coeff_r[3], q.coeff_r[0], q.coeff_r[1], q.coeff_r[2], q.coeff_r[3]);

    const __m256i zero       = _mm256_setzero_si256();
    const __m256i lane3_128  = _mm256_set1_epi64x(0x0080000000000000ll);
    const __m256i round_128  = _mm256_set1_epi32(128);
    const __m256i max_255    = _mm256_set1_epi32(255);
    const __m256i alpha_mask = _mm256_set1_epi32(static_cast<int>(0xFF000000u));

    uint8_t* ptr = bgra.data();
    size_t i = 0;
    for (; i + 8 <= n; i += 8) {
        __m256i v = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(ptr + i * 4));
        __m256i a_orig = _mm256_and_si256(v, alpha_mask);

        __m256i lo16 = _mm256_blend_epi16(_mm256_unpacklo_epi8(v, zero), lane3_128, 0x88);
        __m256i hi16 = _mm256_blend_epi16(_mm256_unpackhi_epi8(v, zero), lane3_128, 0x88);

        __m256i sb = _mm256_srai_epi32(_mm256_add_epi32(_mm256_hadd_epi32(_mm256_madd_epi16(lo16, wb), _mm256_madd_epi16(hi16, wb)), round_128), 8);
        __m256i nb = _mm256_min_epi32(_mm256_max_epi32(sb, zero), max_255);

        __m256i sg = _mm256_srai_epi32(_mm256_add_epi32(_mm256_hadd_epi32(_mm256_madd_epi16(lo16, wg), _mm256_madd_epi16(hi16, wg)), round_128), 8);
        __m256i ng = _mm256_slli_epi32(_mm256_min_epi32(_mm256_max_epi32(sg, zero), max_255), 8);

        __m256i sr = _mm256_srai_epi32(_mm256_add_epi32(_mm256_hadd_epi32(_mm256_madd_epi16(lo16, wr), _mm256_madd_epi16(hi16, wr)), round_128), 8);
        __m256i nr = _mm256_slli_epi32(_mm256_min_epi32(_mm256_max_epi32(sr, zero), max_255), 16);

        __m256i out = _mm256_or_si256(_mm256_or_si256(nb, ng), _mm256_or_si256(nr, a_orig));
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(ptr + i * 4), out);
    }
    _mm256_zeroupper();
    if (i < n) {
        apply_color_matrix_bgra_sse2(bgra.subspan(i * 4), mat);
    }
}

inline void apply_color_matrix_bgra(std::span<uint8_t> bgra, const ColorMatrix5x5& mat) noexcept {
    if (bgra.size() < 4) return;
    if (cpu_supports_avx2()) {
        apply_color_matrix_bgra_avx2(bgra, mat);
    } else {
        apply_color_matrix_bgra_sse2(bgra, mat);
    }
}

// ---------------------------------------------------------------------------
// P3.2: Interface trừu tượng Hardware Vibrance (NVAPI / AMD ADLX / Intel IGCL)
// Tất cả DLL đều nạp qua SecureLibrary::load_system (LOAD_LIBRARY_SEARCH_SYSTEM32).
// ---------------------------------------------------------------------------
class IHardwareColorBackend {
public:
    virtual ~IHardwareColorBackend() = default;
    virtual const char* id() const noexcept = 0;
    virtual const char* display_name() const noexcept = 0;
    virtual bool is_supported() const noexcept = 0;
    virtual bool dll_present() const noexcept = 0;
    virtual bool apply_saturation(float sat) = 0;
    virtual void reset() = 0;
};

// 1) NVIDIA NVAPI Hardware Digital Vibrance (nvapi64.dll)
class NvApiVibrance final : public IHardwareColorBackend {
public:
    NvApiVibrance() {
        lib_ = sec::SecureLibrary::load_system(L"nvapi64.dll");
        if (!lib_) return;

        using QueryInterface_t = void* (__cdecl*)(uint32_t);
        auto qi = lib_.get_proc<QueryInterface_t>("nvapi_QueryInterface");
        if (!qi) return;

        fn_init_      = reinterpret_cast<Init_t>(qi(0x0150E828));
        fn_unload_    = reinterpret_cast<Unload_t>(qi(0xD22BDD7E));
        fn_enum_disp_ = reinterpret_cast<EnumDisp_t>(qi(0x9ABDD40D));
        fn_get_dvc_   = reinterpret_cast<GetDvcEx_t>(qi(0x0E45002D));
        fn_set_dvc_   = reinterpret_cast<SetDvcEx_t>(qi(0x4A82C2B1));

        if (!fn_init_ || !fn_enum_disp_ || !fn_get_dvc_ || !fn_set_dvc_) return;
        if (fn_init_() != 0) return;
        initialized_ = true;

        for (uint32_t idx = 0; idx < 8; ++idx) {
            void* hdisp = nullptr;
            if (fn_enum_disp_(idx, &hdisp) != 0 || !hdisp) break;
            DvcInfoEx info{};
            info.version = sizeof(DvcInfoEx) | (1u << 16);
            if (fn_get_dvc_(hdisp, 0, &info) == 0 && info.max_level > info.default_level) {
                displays_.push_back({hdisp, info.current_level, info.min_level, info.max_level, info.default_level, -9999});
            }
        }
        supported_ = !displays_.empty();
    }

    ~NvApiVibrance() override {
        reset();
        if (initialized_ && fn_unload_) fn_unload_();
    }

    const char* id() const noexcept override { return "nvapi"; }
    const char* display_name() const noexcept override { return "NVIDIA NVAPI"; }
    bool is_supported() const noexcept override { return supported_; }
    bool dll_present() const noexcept override { return initialized_; }

    bool apply_saturation(float sat) override {
        if (!supported_) return false;
        float norm = clampf((sat - 1.0f) / 1.2f, 0.0f, 1.0f);
        bool ok = true;
        for (auto& d : displays_) {
            int32_t target = d.default_level + static_cast<int32_t>(std::lround(norm * (d.max_level - d.default_level)));
            target = std::max(d.min_level, std::min(d.max_level, target));
            if (target != d.last_applied) {
                if (fn_set_dvc_(d.handle, 0, target) == 0) d.last_applied = target;
                else ok = false;
            }
        }
        active_ = true;
        return ok;
    }

    void reset() override {
        if (!supported_ || !active_) return;
        for (auto& d : displays_) {
            fn_set_dvc_(d.handle, 0, d.orig_level);
            d.last_applied = d.orig_level;
        }
        active_ = false;
    }

private:
    struct DvcInfoEx {
        uint32_t version;
        int32_t current_level;
        int32_t min_level;
        int32_t max_level;
        int32_t default_level;
    };
    struct DisplaySlot {
        void* handle = nullptr;
        int32_t orig_level = 0;
        int32_t min_level = 0;
        int32_t max_level = 100;
        int32_t default_level = 50;
        int32_t last_applied = -9999;
    };

    using Init_t     = int32_t(__cdecl*)();
    using Unload_t   = int32_t(__cdecl*)();
    using EnumDisp_t = int32_t(__cdecl*)(uint32_t, void**);
    using GetDvcEx_t = int32_t(__cdecl*)(void*, uint32_t, DvcInfoEx*);
    using SetDvcEx_t = int32_t(__cdecl*)(void*, uint32_t, int32_t);

    sec::SecureLibrary lib_;
    Init_t fn_init_ = nullptr;
    Unload_t fn_unload_ = nullptr;
    EnumDisp_t fn_enum_disp_ = nullptr;
    GetDvcEx_t fn_get_dvc_ = nullptr;
    SetDvcEx_t fn_set_dvc_ = nullptr;

    bool initialized_ = false;
    bool supported_ = false;
    bool active_ = false;
    std::vector<DisplaySlot> displays_;
};

// 2) AMD ADLX Hardware Custom Color Saturation (amdadlx64.dll — GPUOpen ADLX C-ABI)
class AmdAdlxVibrance final : public IHardwareColorBackend {
public:
    AmdAdlxVibrance() {
        lib_ = sec::SecureLibrary::load_system(L"amdadlx64.dll");
        if (!lib_) return;

        auto fn_ver  = lib_.get_proc<QueryVer_t>("ADLXQueryFullVersion");
        auto fn_init = lib_.get_proc<Init_t>("ADLXInitialize");
        fn_term_     = lib_.get_proc<Term_t>("ADLXTerminate");
        if (!fn_ver || !fn_init || !fn_term_) return;

        uint64_t ver = 0;
        if (fn_ver(&ver) != 0) return;
        if (fn_init(ver, &sys_) != 0 || !sys_ || !sys_->pVtbl) return;
        initialized_ = true;

        if (sys_->pVtbl->GetDisplaysServices(sys_, &disp_svc_) != 0 || !disp_svc_ || !disp_svc_->pVtbl) return;

        AdlxDisplayList* list = nullptr;
        if (disp_svc_->pVtbl->GetDisplays(disp_svc_, &list) != 0 || !list || !list->pVtbl) return;

        uint32_t count = list->pVtbl->Size(list);
        for (uint32_t i = 0; i < count && i < 8; ++i) {
            AdlxDisplay* disp = nullptr;
            if (list->pVtbl->At_DisplayList(list, i, &disp) != 0 || !disp) continue;

            AdlxCustomColor* cc = nullptr;
            if (disp_svc_->pVtbl->GetCustomColor(disp_svc_, disp, &cc) == 0 && cc && cc->pVtbl) {
                uint8_t sat_sup = 0;
                AdlxIntRange rng{};
                int32_t cur = 100;
                if (cc->pVtbl->IsSaturationSupported(cc, &sat_sup) == 0 && sat_sup &&
                    cc->pVtbl->GetSaturationRange(cc, &rng) == 0 && rng.maxValue > rng.minValue &&
                    cc->pVtbl->GetSaturation(cc, &cur) == 0) {
                    slots_.push_back({cc, cur, rng.minValue, rng.maxValue, std::max(1, rng.step), -99999});
                } else {
                    cc->pVtbl->Release(cc);
                }
            }
            if (disp->pVtbl) disp->pVtbl->Release(disp);
        }
        list->pVtbl->Release(list);
        supported_ = !slots_.empty();
    }

    ~AmdAdlxVibrance() override {
        reset();
        for (auto& s : slots_) {
            if (s.cc && s.cc->pVtbl) s.cc->pVtbl->Release(s.cc);
        }
        slots_.clear();
        if (disp_svc_ && disp_svc_->pVtbl) {
            disp_svc_->pVtbl->Release(disp_svc_);
            disp_svc_ = nullptr;
        }
        if (initialized_ && fn_term_) fn_term_();
    }

    const char* id() const noexcept override { return "adlx"; }
    const char* display_name() const noexcept override { return "AMD ADLX"; }
    bool is_supported() const noexcept override { return supported_; }
    bool dll_present() const noexcept override { return initialized_; }

    bool apply_saturation(float sat) override {
        if (!supported_) return false;
        float norm = clampf((sat - 1.0f) / 1.2f, 0.0f, 1.0f);
        bool ok = true;
        for (auto& s : slots_) {
            int32_t mid = (s.min_v + s.max_v) / 2;
            int32_t target = mid + static_cast<int32_t>(std::lround(norm * (s.max_v - mid)));
            target = std::max(s.min_v, std::min(s.max_v, target));
            if (s.step > 1) target = s.min_v + ((target - s.min_v) / s.step) * s.step;
            if (target != s.last_applied) {
                if (s.cc->pVtbl->SetSaturation(s.cc, target) == 0) s.last_applied = target;
                else ok = false;
            }
        }
        active_ = true;
        return ok;
    }

    void reset() override {
        if (!supported_ || !active_) return;
        for (auto& s : slots_) {
            if (s.cc && s.cc->pVtbl) {
                s.cc->pVtbl->SetSaturation(s.cc, s.orig_v);
                s.last_applied = s.orig_v;
            }
        }
        active_ = false;
    }

private:
    struct AdlxIntRange { int32_t minValue; int32_t maxValue; int32_t step; };
    struct AdlxIfaceVtbl {
        long(__stdcall* Acquire)(void*);
        long(__stdcall* Release)(void*);
        int32_t(__stdcall* QueryInterface)(void*, const wchar_t*, void**);
    };
    struct AdlxDisplay { const AdlxIfaceVtbl* pVtbl; };
    struct AdlxDisplayListVtbl {
        long(__stdcall* Acquire)(void*);
        long(__stdcall* Release)(void*);
        int32_t(__stdcall* QueryInterface)(void*, const wchar_t*, void**);
        uint32_t(__stdcall* Size)(void*);
        uint8_t(__stdcall* Empty)(void*);
        uint32_t(__stdcall* Begin)(void*);
        uint32_t(__stdcall* End)(void*);
        int32_t(__stdcall* At)(void*, uint32_t, void**);
        int32_t(__stdcall* Clear)(void*);
        int32_t(__stdcall* Remove_Back)(void*);
        int32_t(__stdcall* Add_Back)(void*, void*);
        int32_t(__stdcall* At_DisplayList)(void*, uint32_t, AdlxDisplay**);
        int32_t(__stdcall* Add_Back_DisplayList)(void*, AdlxDisplay*);
    };
    struct AdlxDisplayList { const AdlxDisplayListVtbl* pVtbl; };
    struct AdlxCustomColorVtbl {
        long(__stdcall* Acquire)(void*);
        long(__stdcall* Release)(void*);
        int32_t(__stdcall* QueryInterface)(void*, const wchar_t*, void**);
        int32_t(__stdcall* IsHueSupported)(void*, uint8_t*);
        int32_t(__stdcall* GetHueRange)(void*, AdlxIntRange*);
        int32_t(__stdcall* GetHue)(void*, int32_t*);
        int32_t(__stdcall* SetHue)(void*, int32_t);
        int32_t(__stdcall* IsSaturationSupported)(void*, uint8_t*);
        int32_t(__stdcall* GetSaturationRange)(void*, AdlxIntRange*);
        int32_t(__stdcall* GetSaturation)(void*, int32_t*);
        int32_t(__stdcall* SetSaturation)(void*, int32_t);
    };
    struct AdlxCustomColor { const AdlxCustomColorVtbl* pVtbl; };
    struct AdlxDisplayServicesVtbl {
        long(__stdcall* Acquire)(void*);
        long(__stdcall* Release)(void*);
        int32_t(__stdcall* QueryInterface)(void*, const wchar_t*, void**);
        int32_t(__stdcall* GetNumberOfDisplays)(void*, uint32_t*);
        int32_t(__stdcall* GetDisplays)(void*, AdlxDisplayList**);
        void* pad[11]; // Get3DLUT..GetPixelFormat (11 slots in IDisplays.h)
        int32_t(__stdcall* GetCustomColor)(void*, AdlxDisplay*, AdlxCustomColor**);
    };
    struct AdlxDisplayServices { const AdlxDisplayServicesVtbl* pVtbl; };
    struct AdlxSystemVtbl {
        void* GetHybridGraphicsType;
        void* GetGPUs;
        void* QueryInterface;
        int32_t(__stdcall* GetDisplaysServices)(void*, AdlxDisplayServices**);
    };
    struct AdlxSystem { const AdlxSystemVtbl* pVtbl; };

    struct Slot {
        AdlxCustomColor* cc = nullptr;
        int32_t orig_v = 100;
        int32_t min_v = 0;
        int32_t max_v = 200;
        int32_t step = 1;
        int32_t last_applied = -99999;
    };

    using QueryVer_t = int32_t(__cdecl*)(uint64_t*);
    using Init_t     = int32_t(__cdecl*)(uint64_t, AdlxSystem**);
    using Term_t     = int32_t(__cdecl*)();

    sec::SecureLibrary lib_;
    Term_t fn_term_ = nullptr;
    AdlxSystem* sys_ = nullptr;
    AdlxDisplayServices* disp_svc_ = nullptr;
    std::vector<Slot> slots_;
    bool initialized_ = false;
    bool supported_ = false;
    bool active_ = false;
};

// 3) Intel IGCL Hardware 3x3 CSC Pixel Transformation (ControlLib.dll — Intel Control Library C-ABI)
class IntelIgclVibrance final : public IHardwareColorBackend {
public:
    IntelIgclVibrance() {
        lib_ = sec::SecureLibrary::load_system(L"ControlLib.dll");
        if (!lib_) return;

        auto fn_init    = lib_.get_proc<CtlInit_t>("ctlInit");
        fn_close_       = lib_.get_proc<CtlClose_t>("ctlClose");
        auto fn_enum_d  = lib_.get_proc<CtlEnumDev_t>("ctlEnumerateDevices");
        auto fn_enum_o  = lib_.get_proc<CtlEnumOut_t>("ctlEnumerateDisplayOutputs");
        auto fn_get_ptx = lib_.get_proc<CtlGetPixTx_t>("ctlPixelTransformationGetConfig");
        fn_set_ptx_     = lib_.get_proc<CtlSetPixTx_t>("ctlPixelTransformationSetConfig");
        if (!fn_init || !fn_close_ || !fn_enum_d || !fn_enum_o || !fn_get_ptx || !fn_set_ptx_) return;

        CtlInitArgs init_args{};
        init_args.Size = sizeof(CtlInitArgs);
        init_args.Version = 0;
        init_args.AppVersion = (1u << 16) | 1u; // IGCL 1.1
        if (fn_init(&init_args, &api_handle_) != 0 || !api_handle_) return;
        initialized_ = true;

        uint32_t dev_count = 0;
        if (fn_enum_d(api_handle_, &dev_count, nullptr) != 0 || dev_count == 0) return;
        std::vector<void*> devs(std::min(dev_count, 8u), nullptr);
        dev_count = static_cast<uint32_t>(devs.size());
        if (fn_enum_d(api_handle_, &dev_count, devs.data()) != 0) return;

        for (uint32_t d = 0; d < dev_count; ++d) {
            uint32_t out_count = 0;
            if (fn_enum_o(devs[d], &out_count, nullptr) != 0 || out_count == 0) continue;
            std::vector<void*> outs(std::min(out_count, 8u), nullptr);
            out_count = static_cast<uint32_t>(outs.size());
            if (fn_enum_o(devs[d], &out_count, outs.data()) != 0) continue;

            for (uint32_t o = 0; o < out_count; ++o) {
                CtlPixTxPipeGetConfig q{};
                q.Size = sizeof(CtlPixTxPipeGetConfig);
                q.Version = 0;
                q.QueryType = 1; // CTL_PIXTX_CONFIG_QUERY_TYPE_CAPABILITY
                if (fn_get_ptx(outs[o], &q) != 0 || q.NumBlocks == 0 || q.NumBlocks > 16) continue;
                std::vector<CtlPixTxBlockConfig> blocks(q.NumBlocks);
                for (auto& b : blocks) { b.Size = sizeof(CtlPixTxBlockConfig); b.Version = 0; }
                q.pBlockConfigs = blocks.data();
                if (fn_get_ptx(outs[o], &q) != 0) continue;

                for (const auto& b : blocks) {
                    if (b.BlockType == 3 /*3X3_MATRIX*/ || b.BlockType == 4 /*3X3_MATRIX_AND_OFFSETS*/) {
                        outputs_.push_back({outs[o], b.BlockId, b.BlockType, -1.0f});
                        break;
                    }
                }
            }
        }
        supported_ = !outputs_.empty();
    }

    ~IntelIgclVibrance() override {
        reset();
        if (initialized_ && api_handle_ && fn_close_) {
            fn_close_(api_handle_);
            api_handle_ = nullptr;
        }
    }

    const char* id() const noexcept override { return "igcl"; }
    const char* display_name() const noexcept override { return "Intel IGCL"; }
    bool is_supported() const noexcept override { return supported_; }
    bool dll_present() const noexcept override { return initialized_; }

    bool apply_saturation(float sat) override {
        if (!supported_ || !fn_set_ptx_) return false;
        sat = safe_clampf(sat, 0.80f, 2.20f, 1.0f);
        constexpr double Lr = 0.2126, Lg = 0.7152, Lb = 0.0722;
        double inv = 1.0 - static_cast<double>(sat);

        bool ok = true;
        for (auto& out : outputs_) {
            if (std::fabs(out.last_sat - sat) < 0.005f) continue;
            CtlPixTxBlockConfig blk{};
            blk.Size = sizeof(CtlPixTxBlockConfig);
            blk.Version = 0;
            blk.BlockId = out.block_id;
            blk.BlockType = out.block_type;
            blk.Config.MatrixConfig.Size = sizeof(CtlPixTxMatrixConfig);
            blk.Config.MatrixConfig.Version = 0;
            blk.Config.MatrixConfig.Matrix[0][0] = inv * Lr + sat;
            blk.Config.MatrixConfig.Matrix[0][1] = inv * Lg;
            blk.Config.MatrixConfig.Matrix[0][2] = inv * Lb;
            blk.Config.MatrixConfig.Matrix[1][0] = inv * Lr;
            blk.Config.MatrixConfig.Matrix[1][1] = inv * Lg + sat;
            blk.Config.MatrixConfig.Matrix[1][2] = inv * Lb;
            blk.Config.MatrixConfig.Matrix[2][0] = inv * Lr;
            blk.Config.MatrixConfig.Matrix[2][1] = inv * Lg;
            blk.Config.MatrixConfig.Matrix[2][2] = inv * Lb + sat;

            CtlPixTxPipeSetConfig sc{};
            sc.Size = sizeof(CtlPixTxPipeSetConfig);
            sc.Version = 0;
            sc.OperationType = 2; // CTL_PIXTX_CONFIG_OPERTAION_TYPE_SET_CUSTOM
            sc.Flags = 0;
            sc.NumBlocks = 1;
            sc.pBlockConfigs = &blk;
            if (fn_set_ptx_(out.handle, &sc) == 0) out.last_sat = sat;
            else ok = false;
        }
        active_ = true;
        return ok;
    }

    void reset() override {
        if (!supported_ || !active_ || !fn_set_ptx_) return;
        for (auto& out : outputs_) {
            CtlPixTxPipeSetConfig sc{};
            sc.Size = sizeof(CtlPixTxPipeSetConfig);
            sc.Version = 0;
            sc.OperationType = 1; // CTL_PIXTX_CONFIG_OPERTAION_TYPE_RESTORE_DEFAULT
            sc.Flags = 0;
            sc.NumBlocks = 0;
            sc.pBlockConfigs = nullptr;
            fn_set_ptx_(out.handle, &sc);
            out.last_sat = -1.0f;
        }
        active_ = false;
    }

private:
    struct CtlAppId { uint32_t d1; uint16_t d2; uint16_t d3; uint8_t d4[8]; };
    struct CtlInitArgs {
        uint32_t Size;
        uint8_t Version;
        uint32_t AppVersion;
        uint32_t flags;
        uint32_t SupportedVersion;
        CtlAppId ApplicationUID;
    };
    struct CtlPixTx1dLutConfig {
        uint32_t Size;
        uint8_t Version;
        uint32_t SamplingType;
        uint32_t NumSamplesPerChannel;
        uint32_t NumChannels;
        double* pSampleValues;
        double* pSamplePositions;
    };
    struct CtlPixTx3dLutConfig {
        uint32_t Size;
        uint8_t Version;
        uint32_t NumSamplesPerChannel;
        void* pSampleValues;
    };
    struct CtlPixTxMatrixConfig {
        uint32_t Size;
        uint8_t Version;
        double PreOffsets[3];
        double PostOffsets[3];
        double Matrix[3][3];
    };
    union CtlPixTxConfig {
        CtlPixTx1dLutConfig OneDLutConfig;
        CtlPixTx3dLutConfig ThreeDLutConfig;
        CtlPixTxMatrixConfig MatrixConfig;
    };
    struct CtlPixTxBlockConfig {
        uint32_t Size;
        uint8_t Version;
        uint32_t BlockId;
        uint32_t BlockType;
        CtlPixTxConfig Config;
    };
    struct CtlPixTxPipeGetConfig {
        uint32_t Size;
        uint8_t Version;
        uint32_t QueryType;
        uint32_t InputPixelFormat;
        uint32_t OutputPixelFormat;
        uint32_t NumBlocks;
        CtlPixTxBlockConfig* pBlockConfigs;
    };
    struct CtlPixTxPipeSetConfig {
        uint32_t Size;
        uint8_t Version;
        uint32_t OperationType;
        uint32_t Flags;
        uint32_t NumBlocks;
        CtlPixTxBlockConfig* pBlockConfigs;
    };

    struct OutputSlot {
        void* handle = nullptr;
        uint32_t block_id = 0;
        uint32_t block_type = 3;
        float last_sat = -1.0f;
    };

    using CtlInit_t     = int32_t(__cdecl*)(CtlInitArgs*, void**);
    using CtlClose_t    = int32_t(__cdecl*)(void*);
    using CtlEnumDev_t  = int32_t(__cdecl*)(void*, uint32_t*, void**);
    using CtlEnumOut_t  = int32_t(__cdecl*)(void*, uint32_t*, void**);
    using CtlGetPixTx_t = int32_t(__cdecl*)(void*, CtlPixTxPipeGetConfig*);
    using CtlSetPixTx_t = int32_t(__cdecl*)(void*, CtlPixTxPipeSetConfig*);

    sec::SecureLibrary lib_;
    CtlClose_t fn_close_ = nullptr;
    CtlSetPixTx_t fn_set_ptx_ = nullptr;
    void* api_handle_ = nullptr;
    std::vector<OutputSlot> outputs_;
    bool initialized_ = false;
    bool supported_ = false;
    bool active_ = false;
};

// ---------------------------------------------------------------------------
// HybridColorEngine — Điều phối DWM TLS Thread + NVAPI / AMD ADLX / Intel IGCL
// ---------------------------------------------------------------------------
class HybridColorEngine {
public:
    HybridColorEngine() {
        current_matrix_ = ColorMatrix5x5::identity();
        desired_matrix_ = ColorMatrix5x5::identity();
        effective_capture_matrix_ = ColorMatrix5x5::identity();
        worker_ = std::thread([this]() { tls_worker_loop(); });
    }

    ~HybridColorEngine() { shutdown(); }

    bool nvapi_supported() const noexcept { return nvapi_.is_supported(); }
    bool nvapi_dll_present() const noexcept { return nvapi_.dll_present(); }
    bool adlx_supported() const noexcept { return adlx_.is_supported(); }
    bool adlx_dll_present() const noexcept { return adlx_.dll_present(); }
    bool igcl_supported() const noexcept { return igcl_.is_supported(); }
    bool igcl_dll_present() const noexcept { return igcl_.dll_present(); }
    bool dwm_ready() const noexcept { return dwm_ok_.load(); }
    bool is_filter_applied() const noexcept { return filter_active_.load(); }

    IHardwareColorBackend* resolve_hw_backend(std::string_view req) noexcept {
        if (req == "nvapi") return nvapi_.is_supported() ? &nvapi_ : nullptr;
        if (req == "adlx")  return adlx_.is_supported()  ? &adlx_  : nullptr;
        if (req == "igcl")  return igcl_.is_supported()  ? &igcl_  : nullptr;
        if (req == "auto_hw") {
            if (nvapi_.is_supported()) return &nvapi_;
            if (adlx_.is_supported())  return &adlx_;
            if (igcl_.is_supported())  return &igcl_;
        }
        return nullptr;
    }

    std::string active_backend_label(std::string_view req) const {
        if (req == "nvapi" && nvapi_.is_supported()) return "NVIDIA NVAPI";
        if (req == "adlx"  && adlx_.is_supported())  return "AMD ADLX";
        if (req == "igcl"  && igcl_.is_supported())  return "Intel IGCL";
        if (req == "auto_hw") {
            if (nvapi_.is_supported()) return "NVIDIA NVAPI";
            if (adlx_.is_supported())  return "AMD ADLX";
            if (igcl_.is_supported())  return "Intel IGCL";
        }
        return "DWM 5×5 GPU";
    }

    ColorMatrix5x5 active_visual_matrix() const {
        std::lock_guard<std::mutex> lk(mu_);
        return effective_capture_matrix_;
    }

    void reset_all_hw_except(IHardwareColorBackend* keep = nullptr) {
        if (keep != &nvapi_) nvapi_.reset();
        if (keep != &adlx_)  adlx_.reset();
        if (keep != &igcl_)  igcl_.reset();
    }

    void apply(float sat, float con, float bri, float warmth, std::string_view backend, bool force = false) {
        ColorMatrix5x5 full_mat = ColorMatrix5x5::build(sat, con, bri, warmth);
        bool is_identity = full_mat.approx_equal(ColorMatrix5x5::identity());

        IHardwareColorBackend* hw = resolve_hw_backend(backend);
        reset_all_hw_except(hw);

        if (hw) {
            if (is_identity) {
                hw->reset();
                enqueue_dwm(ColorMatrix5x5::identity(), force);
            } else {
                hw->apply_saturation(sat);
                enqueue_dwm(ColorMatrix5x5::build(1.0f, con, bri, warmth), force);
            }
        } else {
            enqueue_dwm(full_mat, force);
        }

        {
            std::lock_guard<std::mutex> lk(mu_);
            effective_capture_matrix_ = full_mat;
        }
        filter_active_.store(!is_identity);
    }

    void reset_to_identity(bool synchronous = false) {
        reset_all_hw_except(nullptr);
        enqueue_dwm(ColorMatrix5x5::identity(), true);
        {
            std::lock_guard<std::mutex> lk(mu_);
            effective_capture_matrix_ = ColorMatrix5x5::identity();
        }
        filter_active_.store(false);

        if (synchronous) {
            std::unique_lock<std::mutex> lk(mu_);
            cv_done_.wait_for(lk, std::chrono::milliseconds(350), [this]() { return !pending_update_; });
        }
    }

    void force_reinit_and_reapply() {
        {
            std::lock_guard<std::mutex> lk(mu_);
            reinit_requested_ = true;
            force_next_ = true;
            pending_update_ = true;
        }
        cv_.notify_one();
    }

    void shutdown() {
        bool expected = false;
        if (!stopping_.compare_exchange_strong(expected, true)) return;
        reset_all_hw_except(nullptr);
        {
            std::lock_guard<std::mutex> lk(mu_);
            desired_matrix_ = ColorMatrix5x5::identity();
            pending_update_ = true;
            force_next_ = true;
        }
        cv_.notify_all();
        if (worker_.joinable()) worker_.join();
    }

private:
    void enqueue_dwm(const ColorMatrix5x5& m, bool force) {
        {
            std::lock_guard<std::mutex> lk(mu_);
            if (!force && m.approx_equal(desired_matrix_)) return;
            desired_matrix_ = m;
            pending_update_ = true;
            if (force) force_next_ = true;
        }
        cv_.notify_one();
    }

    void tls_worker_loop() {
        auto mag_lib = sec::SecureLibrary::load_system(L"Magnification.dll");
        using MagInit_t = BOOL(WINAPI*)();
        using MagUninit_t = BOOL(WINAPI*)();
        using MagSetEffect_t = BOOL(WINAPI*)(ColorMatrix5x5*);

        MagInit_t fnInit = mag_lib.get_proc<MagInit_t>("MagInitialize");
        MagUninit_t fnUninit = mag_lib.get_proc<MagUninit_t>("MagUninitialize");
        MagSetEffect_t fnSet = mag_lib.get_proc<MagSetEffect_t>("MagSetFullscreenColorEffect");

        bool mag_inited = (fnInit && fnSet && fnUninit && fnInit());
        dwm_ok_.store(mag_inited);

        while (true) {
            ColorMatrix5x5 target;
            bool do_force = false;
            bool do_reinit = false;
            bool should_exit = false;
            {
                std::unique_lock<std::mutex> lk(mu_);
                cv_.wait(lk, [this]() { return pending_update_ || stopping_.load(); });
                target = desired_matrix_;
                do_force = force_next_;
                do_reinit = reinit_requested_;
                pending_update_ = false;
                force_next_ = false;
                reinit_requested_ = false;
                should_exit = stopping_.load();
            }

            if (do_reinit && fnInit && fnUninit && fnSet) {
                if (mag_inited) fnUninit();
                mag_inited = (fnInit() != FALSE);
                dwm_ok_.store(mag_inited);
                do_force = true;
            }

            if (mag_inited && (do_force || !target.approx_equal(current_matrix_))) {
                ColorMatrix5x5 copy = target;
                if (fnSet(&copy)) {
                    current_matrix_ = target;
                } else if (fnInit && fnUninit) {
                    fnUninit();
                    mag_inited = (fnInit() != FALSE);
                    dwm_ok_.store(mag_inited);
                    if (mag_inited && fnSet(&copy)) current_matrix_ = target;
                }
            }
            cv_done_.notify_all();
            if (should_exit) break;
        }

        if (mag_inited) {
            ColorMatrix5x5 id = ColorMatrix5x5::identity();
            fnSet(&id);
            fnUninit();
        }
    }

    NvApiVibrance nvapi_;
    AmdAdlxVibrance adlx_;
    IntelIgclVibrance igcl_;
    mutable std::mutex mu_;
    std::condition_variable cv_;
    std::condition_variable cv_done_;
    std::thread worker_;

    ColorMatrix5x5 current_matrix_;
    ColorMatrix5x5 desired_matrix_;
    ColorMatrix5x5 effective_capture_matrix_;
    bool pending_update_ = false;
    bool force_next_ = false;
    bool reinit_requested_ = false;
    std::atomic<bool> stopping_{false};
    std::atomic<bool> dwm_ok_{false};
    std::atomic<bool> filter_active_{false};
};

// ---------------------------------------------------------------------------
// Phát hiện xung đột màu sắc với Windows HDR & Windows Night Light
// ---------------------------------------------------------------------------
struct DisplayConflictStatus {
    bool hdr_active = false;
    bool night_light_active = false;
};

inline bool parse_win_night_light_blob(std::span<const uint8_t> data) noexcept {
    if (data.size() < 25) return false;
    if (data[0] != 0x43 || data[1] != 0x42) return false;
    return (data[18] == 0x15 && data[23] == 0x10 && data[24] == 0x00);
}

inline bool is_windows_night_light_active() noexcept {
    constexpr const wchar_t* kKeyPath =
        L"Software\\Microsoft\\Windows\\CurrentVersion\\CloudStore\\Store\\DefaultAccount\\Current\\"
        L"default$windows.data.bluelightreduction.bluelightreductionstate\\"
        L"windows.data.bluelightreduction.bluelightreductionstate";
    HKEY hk = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kKeyPath, 0, KEY_READ, &hk) != ERROR_SUCCESS) return false;
    UniqueRegKey guard(hk);
    uint8_t buf[128] = {};
    DWORD sz = sizeof(buf), type = 0;
    LONG st = RegQueryValueExW(hk, L"Data", nullptr, &type, buf, &sz);
    if (st != ERROR_SUCCESS || type != REG_BINARY || sz == 0) return false;
    return parse_win_night_light_blob(std::span<const uint8_t>(buf, sz));
}

inline bool is_windows_hdr_active() noexcept {
    UINT32 num_paths = 0, num_modes = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &num_paths, &num_modes) != ERROR_SUCCESS || num_paths == 0) {
        return false;
    }
    std::vector<DISPLAYCONFIG_PATH_INFO> paths(num_paths);
    std::vector<DISPLAYCONFIG_MODE_INFO> modes(num_modes);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &num_paths, paths.data(), &num_modes, modes.data(), nullptr) != ERROR_SUCCESS) {
        return false;
    }

    struct GppAdvancedColorInfo {
        DISPLAYCONFIG_DEVICE_INFO_HEADER header;
        uint32_t value_flags;
        uint32_t color_encoding;
        uint32_t bits_per_color_channel;
    };
    static_assert(sizeof(GppAdvancedColorInfo) == 32, "CCD struct size");

    for (UINT32 i = 0; i < num_paths; ++i) {
        GppAdvancedColorInfo adv{};
        adv.header.type = static_cast<DISPLAYCONFIG_DEVICE_INFO_TYPE>(9);
        adv.header.size = sizeof(GppAdvancedColorInfo);
        adv.header.adapterId = paths[i].targetInfo.adapterId;
        adv.header.id = paths[i].targetInfo.id;
        if (DisplayConfigGetDeviceInfo(&adv.header) == ERROR_SUCCESS && (adv.value_flags & 0x2u) != 0) {
            return true;
        }
    }
    return false;
}

inline DisplayConflictStatus query_display_color_conflicts() noexcept {
    return {is_windows_hdr_active(), is_windows_night_light_active()};
}

} // namespace gpp
