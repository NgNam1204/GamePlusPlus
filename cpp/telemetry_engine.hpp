#pragma once
// telemetry_engine.hpp — Bộ đo đạc phần cứng & tiến trình C++20 siêu nhẹ cho Game++ v4.0 (By NgNamm)
// - Đếm FPS thực tế không giới hạn (Uncapped Present FPS + 1% Low + Frametime) qua WDDM D3DKMTQueryStatistics
//   (hProcess = NULL, an toàn tuyệt đối 100% với Riot Vanguard / VAC / FACEIT / EAC).
// - Đọc GPU NVIDIA trực tiếp qua nvml.dll (Nhiệt độ, Tải %, VRAM, Điện năng W).
// - Đọc CPU % qua GetSystemTimes, RAM qua GlobalMemoryStatusEx, Nhiệt độ CPU qua Windows PDH Thermal Zone (không cần Admin).
// - Theo dõi cửa sổ Foreground chỉ đọc (PROCESS_QUERY_LIMITED_INFORMATION) + lưu thống kê phiên chơi (Post-Match Summary).

#include "common.hpp"
#include "security_core.hpp"
#include "color_engine.hpp"
#include <pdh.h>
#include <pdhmsg.h>
#include <wmistr.h>
#include <evntrace.h>
#include <evntcons.h>
#include <tlhelp32.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <thread>
#include <unordered_map>

namespace gpp {

struct TelemetrySnapshot {
    int fps = 0;
    int fps_1p_low = 0;
    float frametime_ms = 0.0f;

    float cpu_load = 0.0f;
    float cpu_temp = -1.0f; // < 0 nếu máy không có cảm biến ACPI/PDH

    std::string gpu_name = "GPU";
    float gpu_load = 0.0f;
    float gpu_temp = -1.0f;
    int vram_used_mb = 0;
    int vram_total_mb = 0;
    float gpu_power_w = 0.0f;

    float ram_used_gb = 0.0f;
    float ram_total_gb = 0.0f;
    float ram_percent = 0.0f;

    int refresh_rate_hz = 60;
    std::string foreground_exe;
    bool in_whitelisted_game = false;
    bool hdr_active = false;
    bool night_light_active = false;
    bool etw_active = false;
    std::string etw_status = "off"; // off | active | access_denied | unavailable
};

struct HistoryPoint {
    int fps = 0;
    float cpu_load = 0.0f;
    float gpu_load = 0.0f;
    float cpu_temp = 0.0f;
    float gpu_temp = 0.0f;
};

struct SessionSummary {
    bool has_data = false;
    std::string game_exe;
    int duration_sec = 0;
    int avg_fps = 0;
    int max_fps = 0;
    int low_1p_fps = 0;
    float max_gpu_temp = 0.0f;
    float max_cpu_temp = 0.0f;
    std::string ended_at;
};

// ---------------------------------------------------------------------------
// WDDM Kernel Present Counter (gdi32.dll D3DKMTQueryStatistics — Type 7 VIDPNSOURCE)
// ---------------------------------------------------------------------------
class WddmFpsSampler {
public:
    WddmFpsSampler() {
        gdi_lib_ = sec::SecureLibrary::load_system(L"gdi32.dll");
        if (!gdi_lib_) return;

        fn_enum_  = gdi_lib_.get_proc<EnumAdapters2_t>("D3DKMTEnumAdapters2");
        fn_close_ = gdi_lib_.get_proc<CloseAdapter_t>("D3DKMTCloseAdapter");
        fn_query_ = gdi_lib_.get_proc<QueryStats_t>("D3DKMTQueryStatistics");
        if (!fn_enum_ || !fn_close_ || !fn_query_) return;

        rescan_adapters();
    }

    void rescan_adapters() {
        if (!fn_enum_ || !fn_close_ || !fn_query_) return;
        AdapterInfo raw_list[16] = {};
        EnumAdapters2 arg{};
        arg.num_adapters = 16;
        arg.adapters = raw_list;
        if (fn_enum_(&arg) != 0 || arg.num_adapters == 0) return;

        luids_.clear();
        for (uint32_t i = 0; i < arg.num_adapters && i < 16; ++i) {
            luids_.push_back(raw_list[i].luid);
            if (raw_list[i].handle) {
                CloseAdapter ca{raw_list[i].handle};
                fn_close_(&ca);
            }
        }

        // Tự động dò byte offset của VidPnSourceId trên mọi bản build Windows 10/11
        if (!calibrated_ && !luids_.empty()) {
            alignas(8) uint8_t buf[2048] = {};
            for (const auto& luid : luids_) {
                std::memset(buf, 0, sizeof(buf));
                put_u32(buf, 0, 7); // D3DKMT_QUERYSTATISTICS_VIDPNSOURCE
                put_luid(buf, 4, luid);
                if (fn_query_(buf) == 0) {
                    for (size_t off = 720; off <= 1080; off += 4) {
                        std::memset(buf, 0, sizeof(buf));
                        put_u32(buf, 0, 7);
                        put_luid(buf, 4, luid);
                        put_u32(buf, off, 99); // VidPnSourceId không hợp lệ -> trả về NTSTATUS != 0
                        if (fn_query_(buf) != 0) {
                            vidpn_offset_ = off;
                            calibrated_ = true;
                            break;
                        }
                    }
                }
                if (calibrated_) break;
            }
        }
        prev_counts_.clear();
        ok_ = !luids_.empty();
    }

    // Gọi mỗi ~100ms để lấy số khung hình mới được lật lên màn hình
    void tick_100ms() {
        if (!ok_ || !fn_query_) return;
        auto now = std::chrono::steady_clock::now();
        if (!initialized_time_) {
            last_tick_ = now;
            initialized_time_ = true;
            sample_max_delta();
            return;
        }
        double dt = std::chrono::duration<double>(now - last_tick_).count();
        if (dt < 0.04) return;
        last_tick_ = now;

        uint32_t dframes = sample_max_delta();
        samples_.push_back({now, dt, dframes});
        while (!samples_.empty() && std::chrono::duration<double>(now - samples_.front().t).count() > 1.25) {
            samples_.pop_front();
        }

        if (dframes == 0) {
            idle_ticks_++;
            if (idle_ticks_ >= 150) { // 15s không có khung hình -> quét lại đầu xuất màn hình
                idle_ticks_ = 0;
                rescan_adapters();
            }
        } else {
            idle_ticks_ = 0;
        }
    }

    void compute_metrics(int& out_fps, int& out_1p_low, float& out_frametime_ms) const {
        if (samples_.empty()) {
            out_fps = 0; out_1p_low = 0; out_frametime_ms = 0.0f;
            return;
        }
        double total_dt = 0.0;
        uint64_t total_frames = 0;
        std::vector<double> inst_rates;
        inst_rates.reserve(samples_.size());

        for (const auto& s : samples_) {
            total_dt += s.dt;
            total_frames += s.frames;
            if (s.dt > 0.01 && s.frames > 0) {
                inst_rates.push_back((double)s.frames / s.dt);
            }
        }
        if (total_dt <= 0.05 || total_frames == 0) {
            out_fps = 0; out_1p_low = 0; out_frametime_ms = 0.0f;
            return;
        }

        double fps_f = (double)total_frames / total_dt;
        out_fps = (int)std::lround(fps_f);
        out_frametime_ms = (fps_f > 0.5) ? (float)(1000.0 / fps_f) : 0.0f;

        if (!inst_rates.empty()) {
            std::sort(inst_rates.begin(), inst_rates.end());
            out_1p_low = std::min(out_fps, (int)std::lround(inst_rates.front()));
        } else {
            out_1p_low = out_fps;
        }
    }

private:
    struct AdapterInfo {
        uint32_t handle;
        LUID luid;
        uint32_t num_sources;
        uint32_t pad;
    };
    struct EnumAdapters2 {
        uint32_t num_adapters;
        uint32_t pad;
        AdapterInfo* adapters;
    };
    struct CloseAdapter {
        uint32_t handle;
    };
    struct SubSample {
        std::chrono::steady_clock::time_point t;
        double dt;
        uint32_t frames;
    };

    using EnumAdapters2_t = int32_t(WINAPI*)(EnumAdapters2*);
    using CloseAdapter_t  = int32_t(WINAPI*)(const CloseAdapter*);
    using QueryStats_t    = int32_t(WINAPI*)(void*);

    static void put_u32(uint8_t* b, size_t off, uint32_t v) {
        std::memcpy(b + off, &v, sizeof(v));
    }
    static uint32_t get_u32(const uint8_t* b, size_t off) {
        uint32_t v = 0;
        std::memcpy(&v, b + off, sizeof(v));
        return v;
    }
    static void put_luid(uint8_t* b, size_t off, const LUID& l) {
        std::memcpy(b + off, &l, sizeof(LUID));
    }

    uint32_t sample_max_delta() {
        alignas(8) uint8_t buf[2048];
        uint32_t best_delta = 0;

        for (size_t ai = 0; ai < luids_.size(); ++ai) {
            uint32_t max_src = calibrated_ ? 4u : 1u;
            for (uint32_t sid = 0; sid < max_src; ++sid) {
                std::memset(buf, 0, sizeof(buf));
                put_u32(buf, 0, 7); // VIDPNSOURCE
                put_luid(buf, 4, luids_[ai]);
                // hProcess ở offset 16 luôn giữ NULL (0) — không mở bất kỳ tiến trình game nào!
                if (calibrated_) put_u32(buf, vidpn_offset_, sid);

                if (fn_query_(buf) == 0) {
                    // QueryResult.VidPnSourceInformation.GlobalInformation: Frame (offset 24) + CancelledFrame (offset 28)
                    uint32_t total_f = get_u32(buf, 24) + get_u32(buf, 28);
                    uint64_t key = ((uint64_t)ai << 8) | sid;
                    auto it = prev_counts_.find(key);
                    if (it != prev_counts_.end()) {
                        uint32_t d = (total_f >= it->second) ? (total_f - it->second) : 0;
                        if (d < 2000 && d > best_delta) best_delta = d;
                    }
                    prev_counts_[key] = total_f;
                }
            }
        }
        return best_delta;
    }

    sec::SecureLibrary gdi_lib_;
    EnumAdapters2_t fn_enum_ = nullptr;
    CloseAdapter_t fn_close_ = nullptr;
    QueryStats_t fn_query_ = nullptr;

    std::vector<LUID> luids_;
    size_t vidpn_offset_ = 800;
    bool calibrated_ = false;
    bool ok_ = false;
    bool initialized_time_ = false;
    int idle_ticks_ = 0;
    std::chrono::steady_clock::time_point last_tick_;
    std::unordered_map<uint64_t, uint32_t> prev_counts_;
    std::deque<SubSample> samples_;
};

// ---------------------------------------------------------------------------
// NVML Dynamic GPU Reader (nvml.dll — Không tốn tiến trình phụ nvidia-smi)
// ---------------------------------------------------------------------------
class NvmlReader {
public:
    NvmlReader() {
        nvml_lib_ = sec::SecureLibrary::load_system(L"nvml.dll");
        if (!nvml_lib_) {
            nvml_lib_ = sec::SecureLibrary::load_trusted_absolute(L"C:\\Program Files\\NVIDIA Corporation\\NVSMI\\nvml.dll");
        }
        if (!nvml_lib_) return;

        fn_init_  = nvml_lib_.get_proc<Init_t>("nvmlInit_v2");
        fn_shut_  = nvml_lib_.get_proc<Shut_t>("nvmlShutdown");
        fn_hnd_   = nvml_lib_.get_proc<GetHandle_t>("nvmlDeviceGetHandleByIndex_v2");
        fn_name_  = nvml_lib_.get_proc<GetName_t>("nvmlDeviceGetName");
        fn_temp_  = nvml_lib_.get_proc<GetTemp_t>("nvmlDeviceGetTemperature");
        fn_util_  = nvml_lib_.get_proc<GetUtil_t>("nvmlDeviceGetUtilizationRates");
        fn_mem_   = nvml_lib_.get_proc<GetMem_t>("nvmlDeviceGetMemoryInfo");
        fn_pwr_   = nvml_lib_.get_proc<GetPwr_t>("nvmlDeviceGetPowerUsage");

        if (!fn_init_ || !fn_hnd_ || fn_init_() != 0) return;
        inited_ = true;
        if (fn_hnd_(0, &dev_) == 0 && dev_) {
            ok_ = true;
            char nbuf[96] = {};
            if (fn_name_ && fn_name_(dev_, nbuf, sizeof(nbuf) - 1) == 0) {
                gpu_name_ = nbuf;
            }
        }
    }

    ~NvmlReader() {
        if (inited_ && fn_shut_) fn_shut_();
    }

    bool available() const { return ok_; }
    const std::string& name() const { return gpu_name_; }

    void read(float& temp_c, float& load_pct, int& vram_used_mb, int& vram_total_mb, float& power_w) {
        if (!ok_) return;
        if (fn_temp_) {
            uint32_t t = 0;
            if (fn_temp_(dev_, 0, &t) == 0 && t > 0 && t < 130) temp_c = (float)t;
        }
        if (fn_util_) {
            Util u{};
            if (fn_util_(dev_, &u) == 0) load_pct = (float)u.gpu;
        }
        if (fn_mem_) {
            MemInfo m{};
            if (fn_mem_(dev_, &m) == 0 && m.total > 0) {
                vram_total_mb = (int)(m.total / (1024ull * 1024ull));
                vram_used_mb  = (int)(m.used  / (1024ull * 1024ull));
            }
        }
        if (fn_pwr_) {
            uint32_t mw = 0;
            if (fn_pwr_(dev_, &mw) == 0) power_w = mw / 1000.0f;
        }
    }

private:
    struct Util { uint32_t gpu; uint32_t memory; };
    struct MemInfo { uint64_t total; uint64_t free; uint64_t used; };

    using Init_t      = int(__cdecl*)();
    using Shut_t      = int(__cdecl*)();
    using GetHandle_t = int(__cdecl*)(uint32_t, void**);
    using GetName_t   = int(__cdecl*)(void*, char*, uint32_t);
    using GetTemp_t   = int(__cdecl*)(void*, int, uint32_t*);
    using GetUtil_t   = int(__cdecl*)(void*, Util*);
    using GetMem_t    = int(__cdecl*)(void*, MemInfo*);
    using GetPwr_t    = int(__cdecl*)(void*, uint32_t*);

    sec::SecureLibrary nvml_lib_;
    Init_t fn_init_ = nullptr;
    Shut_t fn_shut_ = nullptr;
    GetHandle_t fn_hnd_ = nullptr;
    GetName_t fn_name_ = nullptr;
    GetTemp_t fn_temp_ = nullptr;
    GetUtil_t fn_util_ = nullptr;
    GetMem_t fn_mem_ = nullptr;
    GetPwr_t fn_pwr_ = nullptr;

    void* dev_ = nullptr;
    bool inited_ = false;
    bool ok_ = false;
    std::string gpu_name_ = "NVIDIA GPU";
};

// ---------------------------------------------------------------------------
// P1.2: Bộ kiểm định tính hợp lệ cảm biến nhiệt độ CPU PDH
// Phát hiện và tự động ẩn các giá trị ACPI giả/chết (như 27.8°C = 301.0K cố định trên nhiều bo mạch chủ)
// ---------------------------------------------------------------------------
struct CpuTempSanityValidator {
    float anchor_temp = -1000.0f;
    int invariant_count = 0;
    float min_load_in_window = 100.0f;
    float max_load_in_window = 0.0f;
    bool marked_frozen = false;

    static bool is_known_acpi_dummy_celsius(float c) noexcept {
        // Các hằng số Kelvin tĩnh phổ biến trong bảng DSDT ACPI không nối cảm biến thực:
        // 301.0K (27.85°C), 303.0K (29.85°C), 298.2K (25.05°C), 293.2K (20.05°C), 273.2K (0.05°C)
        constexpr float kDummies[] = {27.85f, 29.85f, 25.05f, 20.05f};
        for (float d : kDummies) {
            if (std::fabs(c - d) <= 0.16f) return true;
        }
        return false;
    }

    float filter(float raw_celsius, float current_cpu_load) noexcept {
        if (!std::isfinite(raw_celsius) || raw_celsius < 16.0f || raw_celsius > 115.0f) {
            return -1.0f;
        }
        if (anchor_temp < -500.0f || std::fabs(raw_celsius - anchor_temp) >= 0.08f) {
            // Cảm biến có dao động thực tế -> hợp lệ hoàn toàn!
            anchor_temp = raw_celsius;
            invariant_count = 1;
            min_load_in_window = current_cpu_load;
            max_load_in_window = current_cpu_load;
            marked_frozen = false;
            return raw_celsius;
        }

        ++invariant_count;
        min_load_in_window = std::min(min_load_in_window, current_cpu_load);
        max_load_in_window = std::max(max_load_in_window, current_cpu_load);

        // Nếu trùng hằng số ACPI giả (VD: 27.85°C) và đứng yên bất biến qua >= 4 chu kỳ -> ẩn ngay
        if (is_known_acpi_dummy_celsius(raw_celsius) && invariant_count >= 4) {
            marked_frozen = true;
            return -1.0f;
        }
        // Nếu bất kỳ giá trị nào đứng yên tuyệt đối suốt >= 20 chu kỳ trong khi tải CPU có biến thiên >= 12%
        if (invariant_count >= 20 && (max_load_in_window - min_load_in_window >= 12.0f)) {
            marked_frozen = true;
            return -1.0f;
        }
        return marked_frozen ? -1.0f : raw_celsius;
    }
};

class PdhCpuTempReader {
public:
    PdhCpuTempReader() {
        if (PdhOpenQueryW(nullptr, 0, &query_) == ERROR_SUCCESS) {
            if (PdhAddEnglishCounterW(query_, L"\\Thermal Zone Information(*)\\High Precision Temperature", 0, &counter_) == ERROR_SUCCESS) {
                PdhCollectQueryData(query_);
                has_high_prec_ = true;
            } else if (PdhAddEnglishCounterW(query_, L"\\Thermal Zone Information(*)\\Temperature", 0, &counter_) == ERROR_SUCCESS) {
                PdhCollectQueryData(query_);
                has_kelvin_ = true;
            }
        }
    }

    ~PdhCpuTempReader() {
        if (query_) PdhCloseQuery(query_);
    }

    float read_celsius(float current_cpu_load = 0.0f) {
        if (!query_ || (!has_high_prec_ && !has_kelvin_)) return -1.0f;
        if (PdhCollectQueryData(query_) != ERROR_SUCCESS) return -1.0f;

        DWORD buf_sz = 0, item_cnt = 0;
        PDH_STATUS st = PdhGetFormattedCounterArrayW(counter_, PDH_FMT_DOUBLE, &buf_sz, &item_cnt, nullptr);
        if (static_cast<DWORD>(st) != PDH_MORE_DATA || buf_sz == 0 || item_cnt == 0) return -1.0f;

        std::vector<uint8_t> buf(buf_sz);
        auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buf.data());
        if (PdhGetFormattedCounterArrayW(counter_, PDH_FMT_DOUBLE, &buf_sz, &item_cnt, items) != ERROR_SUCCESS) {
            return -1.0f;
        }

        if (validators_.size() < item_cnt) {
            validators_.resize(item_cnt);
        }

        float best_c = -1.0f;
        for (DWORD i = 0; i < item_cnt; ++i) {
            if (items[i].FmtValue.CStatus != ERROR_SUCCESS) continue;
            double raw = items[i].FmtValue.doubleValue;
            float c = static_cast<float>(has_high_prec_ ? (raw / 10.0 - 273.15) : (raw - 273.15));
            float checked = validators_[i].filter(c, current_cpu_load);
            if (checked > best_c) {
                best_c = checked;
            }
        }
        return best_c;
    }

private:
    PDH_HQUERY query_ = nullptr;
    PDH_HCOUNTER counter_ = nullptr;
    bool has_high_prec_ = false;
    bool has_kelvin_ = false;
    std::vector<CpuTempSanityValidator> validators_;
};

// ---------------------------------------------------------------------------
// Tiện ích nhận diện tiến trình Foreground & liệt kê cửa sổ ứng dụng đang chạy
// (100% Read-Only Metadata — Tuyệt đối không đụng bộ nhớ game)
// ---------------------------------------------------------------------------
inline std::string query_exe_name_by_pid(DWORD pid) {
    if (pid == 0) return "";
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (h) {
        wchar_t buf[MAX_PATH * 2] = {};
        DWORD sz = MAX_PATH * 2;
        BOOL ok = QueryFullProcessImageNameW(h, 0, buf, &sz);
        CloseHandle(h);
        if (ok && sz > 0) {
            return normalize_exe_name(wide_to_utf8(std::wstring(buf, sz)));
        }
    }
    // Dự phòng qua Toolhelp32 Snapshot nếu tiến trình có cờ bảo vệ cao
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W pe{};
        pe.dwSize = sizeof(pe);
        if (Process32FirstW(snap, &pe)) {
            do {
                if (pe.th32ProcessID == pid) {
                    CloseHandle(snap);
                    return normalize_exe_name(wide_to_utf8(pe.szExeFile));
                }
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
    }
    return "";
}

struct RunningAppEntry {
    std::string exe;
    std::string title;
};

inline std::vector<RunningAppEntry> list_running_window_apps() {
    struct Ctx {
        DWORD self_pid;
        std::map<std::string, RunningAppEntry> found;
    } ctx{GetCurrentProcessId(), {}};

    EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
        auto* c = reinterpret_cast<Ctx*>(lp);
        if (!IsWindowVisible(hwnd)) return TRUE;
        int len = GetWindowTextLengthW(hwnd);
        if (len <= 0) return TRUE;

        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        if (pid == 0 || pid == c->self_pid) return TRUE;

        std::wstring wtitle(len + 1, L'\0');
        GetWindowTextW(hwnd, wtitle.data(), len + 1);
        wtitle.resize(len);
        std::string title = trim_str(wide_to_utf8(wtitle));
        if (title.empty() || title == "Program Manager" || title == "Windows Input Experience") return TRUE;

        std::string exe = query_exe_name_by_pid(pid);
        if (exe.empty()) return TRUE;
        std::string low = to_lower_ascii(exe);
        if (low == "explorer.exe" || low == "applicationframehost.exe" || low == "textinputhost.exe" || low == "searchhost.exe") {
            return TRUE;
        }
        if (c->found.find(low) == c->found.end()) {
            if (title.size() > 52) title = title.substr(0, 49) + "...";
            c->found[low] = RunningAppEntry{exe, title};
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&ctx));

    std::vector<RunningAppEntry> out;
    out.reserve(ctx.found.size());
    for (auto& kv : ctx.found) out.push_back(std::move(kv.second));
    return out;
}

// ---------------------------------------------------------------------------
// P3.2: Optional Pro Telemetry (ETW Microsoft-Windows-DxgKrnl Present Consumer)
// - Chỉ kích hoạt khi người dùng chủ động bật (pro_etw_telemetry = true).
// - Không đụng bộ nhớ game, chỉ đọc sự kiện DXGI Present từ kernel ETW theo Foreground PID.
// - Nếu thiếu quyền (Performance Log Users / Admin), báo "access_denied" & fallback WDDM.
// ---------------------------------------------------------------------------
class EtwPresentFpsSampler {
public:
    EtwPresentFpsSampler() {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        qpc_freq_ = (f.QuadPart > 0) ? static_cast<double>(f.QuadPart) : 10000000.0;
    }

    ~EtwPresentFpsSampler() { stop(); }

    void set_enabled(bool enable) {
        if (enable == desired_.load()) return;
        desired_.store(enable);
        if (enable) start();
        else stop();
    }

    void set_target_pid(DWORD pid) noexcept {
        DWORD prev = target_pid_.exchange(pid);
        if (prev != pid) {
            std::lock_guard<std::mutex> lk(mu_);
            frame_dts_ms_.clear();
            last_qpc_ = 0;
        }
    }

    bool is_active() const noexcept { return active_.load(); }

    std::string status() const {
        std::lock_guard<std::mutex> lk(mu_);
        return status_;
    }

    bool compute_metrics(int& out_fps, int& out_1p_low, float& out_frametime_ms) {
        if (!active_.load()) return false;
        std::lock_guard<std::mutex> lk(mu_);
        const auto now_qpc = now_qpc_ticks();
        // Xóa khung hình cũ quá 2 giây nếu game dừng render
        if (last_qpc_ > 0 && ((now_qpc - last_qpc_) / qpc_freq_) > 1.5) {
            frame_dts_ms_.clear();
            return false;
        }
        if (frame_dts_ms_.size() < 4) return false;

        double sum_ms = 0.0;
        std::vector<float> sorted;
        sorted.reserve(frame_dts_ms_.size());
        for (float dt : frame_dts_ms_) {
            sum_ms += dt;
            sorted.push_back(dt);
        }
        double avg_ms = sum_ms / static_cast<double>(sorted.size());
        if (avg_ms <= 0.1) return false;

        std::sort(sorted.begin(), sorted.end());
        size_t idx_99 = static_cast<size_t>(std::floor(static_cast<double>(sorted.size() - 1) * 0.99));
        float p99_ms = sorted[idx_99];

        out_fps = static_cast<int>(std::lround(1000.0 / avg_ms));
        out_1p_low = (p99_ms > 0.1f) ? static_cast<int>(std::lround(1000.0 / static_cast<double>(p99_ms))) : out_fps;
        out_frametime_ms = static_cast<float>(avg_ms);
        return true;
    }

    void stop() {
        desired_.store(false);
        active_.store(false);

        if (trace_handle_ != INVALID_PROCESSTRACE_HANDLE && trace_handle_ != 0) {
            if (fn_close_trace_) fn_close_trace_(trace_handle_);
            trace_handle_ = INVALID_PROCESSTRACE_HANDLE;
        }
        stop_session_unlocked();
        if (consumer_thread_.joinable()) consumer_thread_.join();

        std::lock_guard<std::mutex> lk(mu_);
        frame_dts_ms_.clear();
        last_qpc_ = 0;
        status_ = "off";
    }

private:
    static constexpr const wchar_t* kSessionName = L"GamePlusPlus_EtwPresent_v4";

    static int64_t now_qpc_ticks() noexcept {
        LARGE_INTEGER li{};
        QueryPerformanceCounter(&li);
        return li.QuadPart;
    }

    void start() {
        stop();
        desired_.store(true);

        if (!advapi_) {
            advapi_ = sec::SecureLibrary::load_system(L"advapi32.dll");
            fn_start_trace_   = advapi_.get_proc<StartTraceW_t>("StartTraceW");
            fn_control_trace_ = advapi_.get_proc<ControlTraceW_t>("ControlTraceW");
            fn_enable_trace_  = advapi_.get_proc<EnableTraceEx2_t>("EnableTraceEx2");
            fn_open_trace_    = advapi_.get_proc<OpenTraceW_t>("OpenTraceW");
            fn_process_trace_ = advapi_.get_proc<ProcessTrace_t>("ProcessTrace");
            fn_close_trace_   = advapi_.get_proc<CloseTrace_t>("CloseTrace");
        }
        if (!fn_start_trace_ || !fn_control_trace_ || !fn_enable_trace_ ||
            !fn_open_trace_ || !fn_process_trace_ || !fn_close_trace_) {
            std::lock_guard<std::mutex> lk(mu_);
            status_ = "unavailable";
            return;
        }

        const size_t name_bytes = (std::wcslen(kSessionName) + 1) * sizeof(wchar_t);
        const size_t buf_sz = sizeof(EVENT_TRACE_PROPERTIES) + name_bytes;
        std::vector<uint8_t> prop_buf(buf_sz, 0);
        auto* props = reinterpret_cast<EVENT_TRACE_PROPERTIES*>(prop_buf.data());
        props->Wnode.BufferSize = static_cast<ULONG>(buf_sz);
        props->Wnode.Flags = WNODE_FLAG_TRACED_GUID;
        props->Wnode.ClientContext = 1; // QPC clock
        props->LogFileMode = EVENT_TRACE_REAL_TIME_MODE;
        props->LoggerNameOffset = sizeof(EVENT_TRACE_PROPERTIES);
        std::memcpy(prop_buf.data() + sizeof(EVENT_TRACE_PROPERTIES), kSessionName, name_bytes);

        // Dọn session cũ bị kẹt (nếu có) trước khi mở mới
        fn_control_trace_(0, kSessionName, props, EVENT_TRACE_CONTROL_STOP);

        std::memset(prop_buf.data(), 0, buf_sz);
        props->Wnode.BufferSize = static_cast<ULONG>(buf_sz);
        props->Wnode.Flags = WNODE_FLAG_TRACED_GUID;
        props->Wnode.ClientContext = 1;
        props->LogFileMode = EVENT_TRACE_REAL_TIME_MODE;
        props->BufferSize = 64;
        props->MinimumBuffers = 2;
        props->MaximumBuffers = 8;
        props->FlushTimer = 1;
        props->LoggerNameOffset = sizeof(EVENT_TRACE_PROPERTIES);
        std::memcpy(prop_buf.data() + sizeof(EVENT_TRACE_PROPERTIES), kSessionName, name_bytes);

        ULONG rc = fn_start_trace_(&session_handle_, kSessionName, props);
        if (rc == ERROR_ACCESS_DENIED) {
            std::lock_guard<std::mutex> lk(mu_);
            status_ = "access_denied";
            return;
        }
        if (rc != ERROR_SUCCESS) {
            std::lock_guard<std::mutex> lk(mu_);
            status_ = "unavailable";
            return;
        }

        // Microsoft-Windows-DxgKrnl {802EC45A-1E99-4B83-9920-87C98277BA9D} — Keyword 0x1 (Base/Present)
        static constexpr GUID kDxgKrnlGuid = {
            0x802EC45Au, 0x1E99u, 0x4B83u, {0x99, 0x20, 0x87, 0xC9, 0x82, 0x77, 0xBA, 0x9D}
        };
        rc = fn_enable_trace_(session_handle_, &kDxgKrnlGuid, EVENT_CONTROL_CODE_ENABLE_PROVIDER,
                              TRACE_LEVEL_INFORMATION, 0x1ull /*DXGKRNL_BASE*/, 0, 0, nullptr);
        if (rc != ERROR_SUCCESS) {
            stop_session_unlocked();
            std::lock_guard<std::mutex> lk(mu_);
            status_ = (rc == ERROR_ACCESS_DENIED) ? "access_denied" : "unavailable";
            return;
        }

        EVENT_TRACE_LOGFILEW logf{};
        logf.LoggerName = const_cast<LPWSTR>(kSessionName);
        logf.ProcessTraceMode = PROCESS_TRACE_MODE_REAL_TIME | PROCESS_TRACE_MODE_EVENT_RECORD;
        logf.EventRecordCallback = &EtwPresentFpsSampler::on_event_record;
        logf.Context = this;

        trace_handle_ = fn_open_trace_(&logf);
        if (trace_handle_ == INVALID_PROCESSTRACE_HANDLE) {
            stop_session_unlocked();
            std::lock_guard<std::mutex> lk(mu_);
            status_ = "unavailable";
            return;
        }

        active_.store(true);
        {
            std::lock_guard<std::mutex> lk(mu_);
            status_ = "active";
        }
        TRACEHANDLE h = trace_handle_;
        consumer_thread_ = std::thread([this, h]() {
            TRACEHANDLE arr[1] = {h};
            if (fn_process_trace_) fn_process_trace_(arr, 1, nullptr, nullptr);
            active_.store(false);
        });
    }

    void stop_session_unlocked() {
        if (session_handle_ != 0 && fn_control_trace_) {
            const size_t name_bytes = (std::wcslen(kSessionName) + 1) * sizeof(wchar_t);
            const size_t buf_sz = sizeof(EVENT_TRACE_PROPERTIES) + name_bytes;
            std::vector<uint8_t> prop_buf(buf_sz, 0);
            auto* props = reinterpret_cast<EVENT_TRACE_PROPERTIES*>(prop_buf.data());
            props->Wnode.BufferSize = static_cast<ULONG>(buf_sz);
            props->LoggerNameOffset = sizeof(EVENT_TRACE_PROPERTIES);
            std::memcpy(prop_buf.data() + sizeof(EVENT_TRACE_PROPERTIES), kSessionName, name_bytes);
            fn_control_trace_(session_handle_, kSessionName, props, EVENT_TRACE_CONTROL_STOP);
            session_handle_ = 0;
        }
    }

    static void WINAPI on_event_record(PEVENT_RECORD rec) {
        if (!rec || !rec->UserContext) return;
        auto* self = static_cast<EtwPresentFpsSampler*>(rec->UserContext);
        DWORD want_pid = self->target_pid_.load(std::memory_order_relaxed);
        if (want_pid == 0 || rec->EventHeader.ProcessId != want_pid) return;

        // Microsoft-Windows-DxgKrnl Present Start event ID = 184 (hoặc 185 Flip/Blt Present)
        USHORT eid = rec->EventHeader.EventDescriptor.Id;
        if (eid != 184 && eid != 185) return;

        int64_t ts = rec->EventHeader.TimeStamp.QuadPart;
        std::lock_guard<std::mutex> lk(self->mu_);
        if (self->last_qpc_ > 0 && ts > self->last_qpc_) {
            float dt_ms = static_cast<float>((static_cast<double>(ts - self->last_qpc_) * 1000.0) / self->qpc_freq_);
            if (dt_ms >= 0.4f && dt_ms <= 500.0f) {
                self->frame_dts_ms_.push_back(dt_ms);
                while (self->frame_dts_ms_.size() > 180) self->frame_dts_ms_.pop_front();
            }
        }
        self->last_qpc_ = ts;
    }

    using StartTraceW_t   = ULONG(WINAPI*)(PTRACEHANDLE, LPCWSTR, PEVENT_TRACE_PROPERTIES);
    using ControlTraceW_t = ULONG(WINAPI*)(TRACEHANDLE, LPCWSTR, PEVENT_TRACE_PROPERTIES, ULONG);
    using EnableTraceEx2_t= ULONG(WINAPI*)(TRACEHANDLE, LPCGUID, ULONG, UCHAR, ULONGLONG, ULONGLONG, ULONG, PENABLE_TRACE_PARAMETERS);
    using OpenTraceW_t    = TRACEHANDLE(WINAPI*)(PEVENT_TRACE_LOGFILEW);
    using ProcessTrace_t  = ULONG(WINAPI*)(PTRACEHANDLE, ULONG, LPFILETIME, LPFILETIME);
    using CloseTrace_t    = ULONG(WINAPI*)(TRACEHANDLE);

    sec::SecureLibrary advapi_;
    StartTraceW_t fn_start_trace_ = nullptr;
    ControlTraceW_t fn_control_trace_ = nullptr;
    EnableTraceEx2_t fn_enable_trace_ = nullptr;
    OpenTraceW_t fn_open_trace_ = nullptr;
    ProcessTrace_t fn_process_trace_ = nullptr;
    CloseTrace_t fn_close_trace_ = nullptr;

    TRACEHANDLE session_handle_ = 0;
    TRACEHANDLE trace_handle_ = INVALID_PROCESSTRACE_HANDLE;
    std::thread consumer_thread_;
    std::atomic<bool> desired_{false};
    std::atomic<bool> active_{false};
    std::atomic<DWORD> target_pid_{0};
    double qpc_freq_ = 10000000.0;

    mutable std::mutex mu_;
    std::deque<float> frame_dts_ms_;
    int64_t last_qpc_ = 0;
    std::string status_ = "off";
};

// ---------------------------------------------------------------------------
// TelemetryEngine — Luồng nền thu thập thống nhất (Event-Driven Auto-Profile + WDDM/ETW + 1000ms Sensor)
// ---------------------------------------------------------------------------
class TelemetryEngine {
public:
    explicit TelemetryEngine(ConfigManager& cfg_mgr, std::function<void(const std::string&, bool)> on_game_change)
        : cfg_mgr_(cfg_mgr), on_game_change_(std::move(on_game_change)) {
        update_cpu_times();
        worker_ = std::thread([this]() { loop(); });
    }

    ~TelemetryEngine() {
        stop();
    }

    void stop() {
        bool exp = false;
        if (!stopping_.compare_exchange_strong(exp, true)) return;
        etw_.stop();
        cv_wake_.notify_all();
        if (worker_.joinable()) worker_.join();
    }

    void set_ui_active(bool active) noexcept {
        ui_active_.store(active);
        cv_wake_.notify_one();
    }

    // P3.2: Gọi trực tiếp từ SetWinEventHook (EVENT_SYSTEM_FOREGROUND) -> 0% CPU polling!
    void notify_foreground_changed(HWND fg_hwnd = nullptr) noexcept {
        (void)fg_hwnd;
        fg_event_dirty_.store(true);
        cv_wake_.notify_one();
    }

    void notify_config_changed() noexcept {
        fg_event_dirty_.store(true);
        cv_wake_.notify_one();
    }

    TelemetrySnapshot snapshot() const {
        std::lock_guard<std::mutex> lk(mu_);
        return snap_;
    }

    std::vector<HistoryPoint> history() const {
        std::lock_guard<std::mutex> lk(mu_);
        return std::vector<HistoryPoint>(history_.begin(), history_.end());
    }

    SessionSummary last_session() const {
        std::lock_guard<std::mutex> lk(mu_);
        return last_session_;
    }

    void request_display_rescan() {
        rescan_display_flag_.store(true);
        cv_wake_.notify_one();
    }

private:
    static uint64_t ft_to_u64(const FILETIME& ft) {
        return ((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
    }

    float update_cpu_times() {
        FILETIME idle_ft{}, kern_ft{}, user_ft{};
        if (!GetSystemTimes(&idle_ft, &kern_ft, &user_ft)) return 0.0f;
        uint64_t idle = ft_to_u64(idle_ft);
        uint64_t total = ft_to_u64(kern_ft) + ft_to_u64(user_ft);

        uint64_t didle = idle - prev_idle_;
        uint64_t dtotal = total - prev_total_;
        prev_idle_ = idle;
        prev_total_ = total;
        if (dtotal == 0) return 0.0f;
        float pct = (float)(100.0 * (1.0 - (double)didle / (double)dtotal));
        return clampf(pct, 0.0f, 100.0f);
    }

    std::string resolve_foreground_cached(DWORD& out_pid) {
        HWND fg = GetForegroundWindow();
        if (!fg) { out_pid = 0; return ""; }
        DWORD pid = 0;
        GetWindowThreadProcessId(fg, &pid);
        out_pid = pid;
        if (pid == 0) return "";
        if (pid == last_fg_pid_ && !last_fg_exe_.empty()) return last_fg_exe_;

        std::string exe = query_exe_name_by_pid(pid);
        last_fg_pid_ = pid;
        last_fg_exe_ = exe;
        return exe;
    }

    void loop() {
        auto last_sensor_tp = std::chrono::steady_clock::now() - std::chrono::seconds(2);
        auto last_fg_tp     = std::chrono::steady_clock::now() - std::chrono::seconds(5);
        bool prev_in_game = false;
        std::string prev_game_exe;

        std::chrono::steady_clock::time_point session_start;
        uint64_t sum_fps = 0;
        int fps_samples = 0;
        int max_fps = 0;
        int min_1p = 99999;
        float max_gpu_t = 0.0f;
        float max_cpu_t = 0.0f;
        auto last_beep = std::chrono::steady_clock::now() - std::chrono::seconds(120);

        while (!stopping_.load()) {
            const auto now = std::chrono::steady_clock::now();
            const AppConfig cfg = cfg_mgr_.snapshot();
            const bool need_fast_telem = (cfg.hud_mode != "off") || ui_active_.load() || prev_in_game;

            // Đồng bộ trạng thái bật/tắt Pro Telemetry (ETW) theo cài đặt người dùng
            etw_.set_enabled(cfg.pro_etw_telemetry && need_fast_telem);

            if (need_fast_telem) {
                wddm_.tick_100ms();
            }

            // P3.2: Thuần sự kiện từ SetWinEventHook (fg_event_dirty_) + heartbeat dự phòng 2500ms
            bool fg_triggered = fg_event_dirty_.exchange(false);
            if (fg_triggered || std::chrono::duration_cast<std::chrono::milliseconds>(now - last_fg_tp).count() >= 2500) {
                last_fg_tp = now;
                DWORD fg_pid = 0;
                std::string fg = resolve_foreground_cached(fg_pid);
                etw_.set_target_pid(fg_pid);
                std::string fg_low = to_lower_ascii(fg);

                bool matched = false;
                std::string canonical_exe = fg;
                if (!fg_low.empty()) {
                    for (const auto& w : cfg.whitelist) {
                        if (to_lower_ascii(w) == fg_low) {
                            matched = true;
                            canonical_exe = w;
                            break;
                        }
                    }
                }

                if (matched != prev_in_game || (matched && canonical_exe != prev_game_exe)) {
                    if (prev_in_game && !matched && fps_samples >= 5) {
                        int dur = static_cast<int>(std::chrono::duration_cast<std::chrono::seconds>(now - session_start).count());
                        if (dur >= 10) {
                            SYSTEMTIME st{};
                            GetLocalTime(&st);
                            char tbuf[16];
                            std::snprintf(tbuf, sizeof(tbuf), "%02d:%02d:%02d", st.wHour, st.wMinute, st.wSecond);
                            std::lock_guard<std::mutex> lk(mu_);
                            last_session_.has_data = true;
                            last_session_.game_exe = prev_game_exe;
                            last_session_.duration_sec = dur;
                            last_session_.avg_fps = static_cast<int>(sum_fps / static_cast<uint64_t>(fps_samples));
                            last_session_.max_fps = max_fps;
                            last_session_.low_1p_fps = (min_1p < 99999) ? min_1p : last_session_.avg_fps;
                            last_session_.max_gpu_temp = max_gpu_t;
                            last_session_.max_cpu_temp = max_cpu_t;
                            last_session_.ended_at = tbuf;
                        }
                    }
                    if (matched && !prev_in_game) {
                        session_start = now;
                        sum_fps = 0; fps_samples = 0; max_fps = 0; min_1p = 99999;
                        max_gpu_t = 0.0f; max_cpu_t = 0.0f;
                    }
                    prev_in_game = matched;
                    prev_game_exe = matched ? canonical_exe : "";
                    if (on_game_change_) on_game_change_(canonical_exe, matched);
                }

                std::lock_guard<std::mutex> lk(mu_);
                snap_.foreground_exe = fg;
                snap_.in_whitelisted_game = matched;
                snap_.etw_active = etw_.is_active();
                snap_.etw_status = etw_.status();
            }

            // P2.2: Tách nhịp các cảm biến chậm (NVML, PDH CPU Temp, RAM, DisplayConfig) đúng chu kỳ >= 1000ms
            if (need_fast_telem && std::chrono::duration_cast<std::chrono::milliseconds>(now - last_sensor_tp).count() >= 1000) {
                last_sensor_tp = now;
                if (rescan_display_flag_.exchange(false)) {
                    wddm_.rescan_adapters();
                    env_check_counter_ = 0;
                }

                int fps = 0, low1 = 0;
                float ft_ms = 0.0f;
                // Ưu tiên số đo ETW theo từng tiến trình game nếu user đã chủ động bật & đang hoạt động
                if (!etw_.compute_metrics(fps, low1, ft_ms)) {
                    wddm_.compute_metrics(fps, low1, ft_ms);
                }

                float cpu_pct = update_cpu_times();
                float cpu_t = pdh_temp_.read_celsius(cpu_pct);

                if (env_check_counter_ <= 0) {
                    cached_conflicts_ = query_display_color_conflicts();
                    env_check_counter_ = 3;
                } else {
                    --env_check_counter_;
                }

                float gpu_t = -1.0f, gpu_pct = 0.0f, gpu_w = 0.0f;
                int vram_u = 0, vram_tot = 0;
                nvml_.read(gpu_t, gpu_pct, vram_u, vram_tot, gpu_w);

                MEMORYSTATUSEX ms{};
                ms.dwLength = sizeof(ms);
                GlobalMemoryStatusEx(&ms);
                float ram_tot  = static_cast<float>(static_cast<double>(ms.ullTotalPhys) / (1024.0 * 1024.0 * 1024.0));
                float ram_used = static_cast<float>(static_cast<double>(ms.ullTotalPhys - ms.ullAvailPhys) / (1024.0 * 1024.0 * 1024.0));

                DEVMODEW dm{};
                dm.dmSize = sizeof(dm);
                int hz = 60;
                if (EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 1) {
                    hz = static_cast<int>(dm.dmDisplayFrequency);
                }

                {
                    std::lock_guard<std::mutex> lk(mu_);
                    snap_.fps = fps;
                    snap_.fps_1p_low = low1;
                    snap_.frametime_ms = ft_ms;
                    snap_.cpu_load = cpu_pct;
                    snap_.cpu_temp = cpu_t;
                    if (nvml_.available()) snap_.gpu_name = nvml_.name();
                    snap_.gpu_load = gpu_pct;
                    snap_.gpu_temp = gpu_t;
                    snap_.vram_used_mb = vram_u;
                    snap_.vram_total_mb = vram_tot;
                    snap_.gpu_power_w = gpu_w;
                    snap_.ram_total_gb = ram_tot;
                    snap_.ram_used_gb = ram_used;
                    snap_.ram_percent = static_cast<float>(ms.dwMemoryLoad);
                    snap_.refresh_rate_hz = hz;
                    snap_.hdr_active = cached_conflicts_.hdr_active;
                    snap_.night_light_active = cached_conflicts_.night_light_active;
                    snap_.etw_active = etw_.is_active();
                    snap_.etw_status = etw_.status();

                    history_.push_back(HistoryPoint{
                        fps, cpu_pct, gpu_pct,
                        (cpu_t > 0.0f ? cpu_t : 0.0f),
                        (gpu_t > 0.0f ? gpu_t : 0.0f)
                    });
                    while (history_.size() > 90) history_.pop_front();

                    if (snap_.in_whitelisted_game) {
                        if (fps > 0) {
                            sum_fps += static_cast<uint64_t>(fps);
                            fps_samples++;
                            if (fps > max_fps) max_fps = fps;
                            if (low1 > 0 && low1 < min_1p) min_1p = low1;
                        }
                        if (gpu_t > max_gpu_t) max_gpu_t = gpu_t;
                        if (cpu_t > max_cpu_t) max_cpu_t = cpu_t;
                    }
                }

                if (cfg.thermal_alert_enabled) {
                    bool hot_gpu = (gpu_t > 0.0f && gpu_t >= cfg.gpu_temp_limit_c);
                    bool hot_cpu = (cpu_t > 0.0f && cpu_t >= cfg.cpu_temp_limit_c);
                    if (hot_gpu || hot_cpu) {
                        if (std::chrono::duration_cast<std::chrono::seconds>(now - last_beep).count() >= 60) {
                            last_beep = now;
                            MessageBeep(MB_ICONWARNING);
                        }
                    }
                }
            }

            // Ngủ sâu bằng condition_variable: 200ms khi HUD/UI bật, 2500ms khi chạy nền thuần sự kiện SetWinEventHook (0% CPU!)
            std::unique_lock<std::mutex> wlk(wake_mu_);
            cv_wake_.wait_for(wlk, std::chrono::milliseconds(need_fast_telem ? 200 : 2500),
                              [this]() { return stopping_.load() || fg_event_dirty_.load(); });
        }
    }

    ConfigManager& cfg_mgr_;
    std::function<void(const std::string&, bool)> on_game_change_;

    WddmFpsSampler wddm_;
    EtwPresentFpsSampler etw_;
    NvmlReader nvml_;
    PdhCpuTempReader pdh_temp_;

    uint64_t prev_idle_ = 0;
    uint64_t prev_total_ = 0;
    DWORD last_fg_pid_ = 0;
    std::string last_fg_exe_;

    mutable std::mutex mu_;
    TelemetrySnapshot snap_;
    std::deque<HistoryPoint> history_;
    SessionSummary last_session_;

    std::atomic<bool> stopping_{false};
    std::atomic<bool> ui_active_{false};
    std::atomic<bool> fg_event_dirty_{true};
    std::atomic<bool> rescan_display_flag_{false};
    std::mutex wake_mu_;
    std::condition_variable cv_wake_;
    int env_check_counter_ = 0;
    DisplayConflictStatus cached_conflicts_{};
    std::thread worker_;
};

} // namespace gpp
