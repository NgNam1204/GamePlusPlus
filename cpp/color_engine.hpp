#pragma once
// color_engine.hpp — Lõi xử lý màu Hybrid C++20 cho Game++ v4.0 (By NgNamm)
// 1. DWM 5x5 GPU Color Matrix qua Magnification.dll trên luồng TLS chuyên biệt (Mặc định, hỗ trợ mọi GPU & Laptop Optimus).
// 2. NVAPI Hardware Digital Vibrance (nvapi64.dll) tùy chọn cho PC cắm màn hình trực tiếp vào card rời NVIDIA.
// 3. Bộ biến đổi điểm ảnh cố định (Fixed-Point 10-bit) tốc độ cực cao (<2ms @ 1080p) cho tính năng Chụp Ảnh Chuẩn Màu.

#include "common.hpp"
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <thread>

namespace gpp {

struct ColorMatrix5x5 {
    float m[5][5] = {};

    static ColorMatrix5x5 identity() {
        ColorMatrix5x5 res{};
        for (int i = 0; i < 5; ++i) res.m[i][i] = 1.0f;
        return res;
    }

    static ColorMatrix5x5 build(float sat, float con, float bri, float warmth = 0.0f) {
        sat = clampf(sat, 0.0f, 3.0f);
        con = clampf(con, 0.5f, 2.0f);
        bri = clampf(bri, -0.5f, 0.5f);
        warmth = clampf(warmth, 0.0f, 1.0f);

        // Trọng số độ chói chuẩn Rec.709 (BT.709)
        constexpr float Lr = 0.2126f;
        constexpr float Lg = 0.7152f;
        constexpr float Lb = 0.0722f;

        // Magnification.dll nhân vector hàng bên trái: [R', G', B', A', 1] = [R, G, B, A, 1] * M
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

        // Ánh sáng vàng dịu mắt ban đêm (Night Warmth)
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

    bool approx_equal(const ColorMatrix5x5& o, float eps = 1e-4f) const {
        for (int r = 0; r < 5; ++r)
            for (int c = 0; c < 5; ++c)
                if (std::fabs(m[r][c] - o.m[r][c]) > eps) return false;
        return true;
    }
};

// Áp dụng ma trận 5x5 trực tiếp lên bộ đệm ảnh BGRA 32-bit (dùng cho Chụp Ảnh Chuẩn Màu F12)
inline void apply_color_matrix_bgra(uint8_t* bgra, size_t pixel_count, const ColorMatrix5x5& mat) {
    if (!bgra || pixel_count == 0) return;
    const int32_t m00 = (int32_t)std::lround(mat.m[0][0] * 1024.0f);
    const int32_t m01 = (int32_t)std::lround(mat.m[0][1] * 1024.0f);
    const int32_t m02 = (int32_t)std::lround(mat.m[0][2] * 1024.0f);

    const int32_t m10 = (int32_t)std::lround(mat.m[1][0] * 1024.0f);
    const int32_t m11 = (int32_t)std::lround(mat.m[1][1] * 1024.0f);
    const int32_t m12 = (int32_t)std::lround(mat.m[1][2] * 1024.0f);

    const int32_t m20 = (int32_t)std::lround(mat.m[2][0] * 1024.0f);
    const int32_t m21 = (int32_t)std::lround(mat.m[2][1] * 1024.0f);
    const int32_t m22 = (int32_t)std::lround(mat.m[2][2] * 1024.0f);

    const int32_t t0 = (int32_t)std::lround(mat.m[4][0] * 255.0f * 1024.0f) + 512;
    const int32_t t1 = (int32_t)std::lround(mat.m[4][1] * 255.0f * 1024.0f) + 512;
    const int32_t t2 = (int32_t)std::lround(mat.m[4][2] * 255.0f * 1024.0f) + 512;

    for (size_t i = 0; i < pixel_count; ++i) {
        int32_t b = bgra[i * 4 + 0];
        int32_t g = bgra[i * 4 + 1];
        int32_t r = bgra[i * 4 + 2];

        int32_t nr = (r * m00 + g * m10 + b * m20 + t0) >> 10;
        int32_t ng = (r * m01 + g * m11 + b * m21 + t1) >> 10;
        int32_t nb = (r * m02 + g * m12 + b * m22 + t2) >> 10;

        bgra[i * 4 + 0] = (uint8_t)(nb < 0 ? 0 : (nb > 255 ? 255 : nb));
        bgra[i * 4 + 1] = (uint8_t)(ng < 0 ? 0 : (ng > 255 ? 255 : ng));
        bgra[i * 4 + 2] = (uint8_t)(nr < 0 ? 0 : (nr > 255 ? 255 : nr));
    }
}

// ---------------------------------------------------------------------------
// NVAPI Dynamic Hardware Digital Vibrance Wrapper (Optional Desktop NVIDIA)
// ---------------------------------------------------------------------------
class NvApiVibrance {
public:
    NvApiVibrance() {
        hmod_ = LoadLibraryW(L"nvapi64.dll");
        if (!hmod_) return;

        using QueryInterface_t = void* (__cdecl*)(uint32_t);
        auto qi = reinterpret_cast<QueryInterface_t>(GetProcAddress(hmod_, "nvapi_QueryInterface"));
        if (!qi) return;

        fn_init_     = reinterpret_cast<Init_t>(qi(0x0150E828));
        fn_unload_   = reinterpret_cast<Unload_t>(qi(0xD22BDD7E));
        fn_enum_disp_= reinterpret_cast<EnumDisp_t>(qi(0x9ABDD40D));
        fn_get_dvc_  = reinterpret_cast<GetDvcEx_t>(qi(0x0E45002D));
        fn_set_dvc_  = reinterpret_cast<SetDvcEx_t>(qi(0x4A82C2B1));

        if (!fn_init_ || !fn_enum_disp_ || !fn_get_dvc_ || !fn_set_dvc_) return;
        if (fn_init_() != 0) return;
        initialized_ = true;

        // Quét các đầu xuất màn hình cắm trực tiếp vào GPU NVIDIA
        for (uint32_t idx = 0; idx < 8; ++idx) {
            void* hdisp = nullptr;
            if (fn_enum_disp_(idx, &hdisp) != 0 || !hdisp) break;
            DvcInfoEx info{};
            info.version = sizeof(DvcInfoEx) | (1u << 16);
            if (fn_get_dvc_(hdisp, 0, &info) == 0 && info.max_level > info.default_level) {
                DisplaySlot slot;
                slot.handle = hdisp;
                slot.orig_level = info.current_level;
                slot.min_level = info.min_level;
                slot.max_level = info.max_level;
                slot.default_level = info.default_level;
                displays_.push_back(slot);
            }
        }
        supported_ = !displays_.empty();
    }

    ~NvApiVibrance() {
        reset();
        if (initialized_ && fn_unload_) fn_unload_();
        if (hmod_) FreeLibrary(hmod_);
    }

    bool is_supported() const { return supported_; }
    bool has_nvidia_dll() const { return initialized_; }

    // Áp dụng độ rực phần cứng NVAPI (sat: 1.0 -> default, 2.2 -> max_level)
    bool apply_saturation(float sat) {
        if (!supported_) return false;
        float norm = clampf((sat - 1.0f) / 1.2f, 0.0f, 1.0f);
        bool ok = true;
        for (auto& d : displays_) {
            int32_t target = d.default_level + (int32_t)std::lround(norm * (d.max_level - d.default_level));
            target = std::max(d.min_level, std::min(d.max_level, target));
            if (target != d.last_applied) {
                if (fn_set_dvc_(d.handle, 0, target) == 0) {
                    d.last_applied = target;
                } else {
                    ok = false;
                }
            }
        }
        active_ = true;
        return ok;
    }

    void reset() {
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

    HMODULE hmod_ = nullptr;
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

// ---------------------------------------------------------------------------
// HybridColorEngine — Điều phối DWM TLS Thread + NVAPI Hardware Vibrance
// ---------------------------------------------------------------------------
class HybridColorEngine {
public:
    HybridColorEngine() {
        current_matrix_ = ColorMatrix5x5::identity();
        desired_matrix_ = ColorMatrix5x5::identity();
        worker_ = std::thread([this]() { tls_worker_loop(); });
    }

    ~HybridColorEngine() {
        shutdown();
    }

    bool nvapi_supported() const { return nvapi_.is_supported(); }
    bool nvapi_dll_present() const { return nvapi_.has_nvidia_dll(); }
    bool dwm_ready() const { return dwm_ok_.load(); }

    ColorMatrix5x5 active_visual_matrix() const {
        std::lock_guard<std::mutex> lk(mu_);
        return effective_capture_matrix_;
    }

    bool is_filter_applied() const {
        return filter_active_.load();
    }

    // Áp dụng bộ thông số màu (backend: "dwm" hoặc "nvapi")
    void apply(float sat, float con, float bri, float warmth, const std::string& backend, bool force = false) {
        ColorMatrix5x5 full_mat = ColorMatrix5x5::build(sat, con, bri, warmth);
        bool is_identity = full_mat.approx_equal(ColorMatrix5x5::identity());

        if (backend == "nvapi" && nvapi_.is_supported()) {
            if (is_identity) {
                nvapi_.reset();
                enqueue_dwm(ColorMatrix5x5::identity(), force);
            } else {
                nvapi_.apply_saturation(sat);
                // Phần Contrast / Brightness / Warmth vẫn được bù mượt qua DWM (Saturation = 1.0 vì NVAPI đã gánh phần cứng)
                ColorMatrix5x5 residual = ColorMatrix5x5::build(1.0f, con, bri, warmth);
                enqueue_dwm(residual, force);
            }
        } else {
            nvapi_.reset();
            enqueue_dwm(full_mat, force);
        }

        {
            std::lock_guard<std::mutex> lk(mu_);
            // Nếu dùng NVAPI phần cứng, desktop framebuffer đã có hay chưa có DVC?
            // DVC diễn ra ở Display Scanout (sau framebuffer), nên ảnh BitBlt cần nhân full_mat ở cả 2 chế độ!
            effective_capture_matrix_ = full_mat;
        }
        filter_active_.store(!is_identity);
    }

    void reset_to_identity(bool synchronous = false) {
        nvapi_.reset();
        enqueue_dwm(ColorMatrix5x5::identity(), true);
        {
            std::lock_guard<std::mutex> lk(mu_);
            effective_capture_matrix_ = ColorMatrix5x5::identity();
        }
        filter_active_.store(false);

        if (synchronous) {
            std::unique_lock<std::mutex> lk(mu_);
            cv_done_.wait_for(lk, std::chrono::milliseconds(350), [this]() {
                return !pending_update_;
            });
        }
    }

    void shutdown() {
        bool expected = false;
        if (!stopping_.compare_exchange_strong(expected, true)) return;
        nvapi_.reset();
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
        HMODULE hMag = LoadLibraryW(L"Magnification.dll");
        using MagInit_t = BOOL(WINAPI*)();
        using MagUninit_t = BOOL(WINAPI*)();
        using MagSetEffect_t = BOOL(WINAPI*)(ColorMatrix5x5*);

        MagInit_t fnInit = hMag ? reinterpret_cast<MagInit_t>(GetProcAddress(hMag, "MagInitialize")) : nullptr;
        MagUninit_t fnUninit = hMag ? reinterpret_cast<MagUninit_t>(GetProcAddress(hMag, "MagUninitialize")) : nullptr;
        MagSetEffect_t fnSet = hMag ? reinterpret_cast<MagSetEffect_t>(GetProcAddress(hMag, "MagSetFullscreenColorEffect")) : nullptr;

        bool mag_inited = (fnInit && fnSet && fnUninit && fnInit());
        dwm_ok_.store(mag_inited);

        while (true) {
            ColorMatrix5x5 target;
            bool do_force = false;
            bool should_exit = false;
            {
                std::unique_lock<std::mutex> lk(mu_);
                cv_.wait(lk, [this]() { return pending_update_ || stopping_.load(); });
                target = desired_matrix_;
                do_force = force_next_;
                pending_update_ = false;
                force_next_ = false;
                should_exit = stopping_.load();
            }

            if (mag_inited && (do_force || !target.approx_equal(current_matrix_))) {
                ColorMatrix5x5 copy = target;
                if (fnSet(&copy)) {
                    current_matrix_ = target;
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
        if (hMag) FreeLibrary(hMag);
    }

    NvApiVibrance nvapi_;
    mutable std::mutex mu_;
    std::condition_variable cv_;
    std::condition_variable cv_done_;
    std::thread worker_;

    ColorMatrix5x5 current_matrix_;
    ColorMatrix5x5 desired_matrix_;
    ColorMatrix5x5 effective_capture_matrix_;
    bool pending_update_ = false;
    bool force_next_ = false;
    std::atomic<bool> stopping_{false};
    std::atomic<bool> dwm_ok_{false};
    std::atomic<bool> filter_active_{false};
};

} // namespace gpp
