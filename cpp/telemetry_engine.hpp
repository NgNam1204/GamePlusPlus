#pragma once
// telemetry_engine.hpp — Bộ đo đạc phần cứng & tiến trình C++20 siêu nhẹ cho Game++ v4.0 (By NgNamm)
// - Đếm FPS thực tế không giới hạn (Uncapped Present FPS + 1% Low + Frametime) qua WDDM D3DKMTQueryStatistics
//   (hProcess = NULL, an toàn tuyệt đối 100% với Riot Vanguard / VAC / FACEIT / EAC).
// - Đọc GPU NVIDIA trực tiếp qua nvml.dll (Nhiệt độ, Tải %, VRAM, Điện năng W).
// - Đọc CPU % qua GetSystemTimes, RAM qua GlobalMemoryStatusEx, Nhiệt độ CPU qua Windows PDH Thermal Zone (không cần Admin).
// - Theo dõi cửa sổ Foreground chỉ đọc (PROCESS_QUERY_LIMITED_INFORMATION) + lưu thống kê phiên chơi (Post-Match Summary).

#include "common.hpp"
#include <pdh.h>
#include <pdhmsg.h>
#include <tlhelp32.h>
#include <atomic>
#include <chrono>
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
        hgdi_ = GetModuleHandleW(L"gdi32.dll");
        if (!hgdi_) hgdi_ = LoadLibraryW(L"gdi32.dll");
        if (!hgdi_) return;

        fn_enum_  = reinterpret_cast<EnumAdapters2_t>(GetProcAddress(hgdi_, "D3DKMTEnumAdapters2"));
        fn_close_ = reinterpret_cast<CloseAdapter_t>(GetProcAddress(hgdi_, "D3DKMTCloseAdapter"));
        fn_query_ = reinterpret_cast<QueryStats_t>(GetProcAddress(hgdi_, "D3DKMTQueryStatistics"));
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

    HMODULE hgdi_ = nullptr;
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
        hmod_ = LoadLibraryW(L"nvml.dll");
        if (!hmod_) {
            hmod_ = LoadLibraryW(L"C:\\Program Files\\NVIDIA Corporation\\NVSMI\\nvml.dll");
        }
        if (!hmod_) return;

        fn_init_  = reinterpret_cast<Init_t>(GetProcAddress(hmod_, "nvmlInit_v2"));
        fn_shut_  = reinterpret_cast<Shut_t>(GetProcAddress(hmod_, "nvmlShutdown"));
        fn_hnd_   = reinterpret_cast<GetHandle_t>(GetProcAddress(hmod_, "nvmlDeviceGetHandleByIndex_v2"));
        fn_name_  = reinterpret_cast<GetName_t>(GetProcAddress(hmod_, "nvmlDeviceGetName"));
        fn_temp_  = reinterpret_cast<GetTemp_t>(GetProcAddress(hmod_, "nvmlDeviceGetTemperature"));
        fn_util_  = reinterpret_cast<GetUtil_t>(GetProcAddress(hmod_, "nvmlDeviceGetUtilizationRates"));
        fn_mem_   = reinterpret_cast<GetMem_t>(GetProcAddress(hmod_, "nvmlDeviceGetMemoryInfo"));
        fn_pwr_   = reinterpret_cast<GetPwr_t>(GetProcAddress(hmod_, "nvmlDeviceGetPowerUsage"));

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
        if (hmod_) FreeLibrary(hmod_);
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

    HMODULE hmod_ = nullptr;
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
// PdhCpuTempReader — Đọc nhiệt độ CPU qua Thermal Zone Windows PDH (Không cần Admin)
// ---------------------------------------------------------------------------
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

    float read_celsius() {
        if (!query_ || (!has_high_prec_ && !has_kelvin_)) return -1.0f;
        if (PdhCollectQueryData(query_) != ERROR_SUCCESS) return -1.0f;

        DWORD buf_sz = 0, item_cnt = 0;
        PDH_STATUS st = PdhGetFormattedCounterArrayW(counter_, PDH_FMT_DOUBLE, &buf_sz, &item_cnt, nullptr);
        if (st != PDH_MORE_DATA || buf_sz == 0 || item_cnt == 0) return -1.0f;

        std::vector<uint8_t> buf(buf_sz);
        auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buf.data());
        if (PdhGetFormattedCounterArrayW(counter_, PDH_FMT_DOUBLE, &buf_sz, &item_cnt, items) != ERROR_SUCCESS) {
            return -1.0f;
        }

        float best_c = -1.0f;
        for (DWORD i = 0; i < item_cnt; ++i) {
            if (items[i].FmtValue.CStatus != ERROR_SUCCESS) continue;
            double raw = items[i].FmtValue.doubleValue;
            double c = has_high_prec_ ? (raw / 10.0 - 273.15) : (raw - 273.15);
            if (c >= 15.0 && c <= 115.0 && (float)c > best_c) {
                best_c = (float)c;
            }
        }
        return best_c;
    }

private:
    PDH_HQUERY query_ = nullptr;
    PDH_HCOUNTER counter_ = nullptr;
    bool has_high_prec_ = false;
    bool has_kelvin_ = false;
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
// TelemetryEngine — Luồng nền thu thập thống nhất (100ms FPS + 1000ms Sensor)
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
        if (worker_.joinable()) worker_.join();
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

    std::string resolve_foreground_cached() {
        HWND fg = GetForegroundWindow();
        if (!fg) return "";
        DWORD pid = 0;
        GetWindowThreadProcessId(fg, &pid);
        if (pid == 0) return "";
        if (pid == last_fg_pid_ && !last_fg_exe_.empty()) return last_fg_exe_;

        std::string exe = query_exe_name_by_pid(pid);
        last_fg_pid_ = pid;
        last_fg_exe_ = exe;
        return exe;
    }

    void loop() {
        int sub_tick = 0;
        bool prev_in_game = false;
        std::string prev_game_exe;

        // Bộ cộng dồn phiên chơi game
        std::chrono::steady_clock::time_point session_start;
        uint64_t sum_fps = 0;
        int fps_samples = 0;
        int max_fps = 0;
        int min_1p = 99999;
        float max_gpu_t = 0.0f;
        float max_cpu_t = 0.0f;
        auto last_beep = std::chrono::steady_clock::now() - std::chrono::seconds(120);

        while (!stopping_.load()) {
            wddm_.tick_100ms();
            sub_tick++;

            // Kiểm tra cửa sổ Foreground mỗi ~300ms
            if (sub_tick % 3 == 0) {
                AppConfig cfg = cfg_mgr_.snapshot();
                std::string fg = resolve_foreground_cached();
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
                    // Nếu vừa thoát khỏi phiên chơi game dài >= 10 giây -> lưu báo cáo sau trận!
                    if (prev_in_game && !matched && fps_samples >= 5) {
                        int dur = (int)std::chrono::duration_cast<std::chrono::seconds>(
                            std::chrono::steady_clock::now() - session_start).count();
                        if (dur >= 10) {
                            SYSTEMTIME st{};
                            GetLocalTime(&st);
                            char tbuf[32];
                            std::snprintf(tbuf, sizeof(tbuf), "%02d:%02d:%02d", st.wHour, st.wMinute, st.wSecond);
                            std::lock_guard<std::mutex> lk(mu_);
                            last_session_.has_data = true;
                            last_session_.game_exe = prev_game_exe;
                            last_session_.duration_sec = dur;
                            last_session_.avg_fps = (int)(sum_fps / (uint64_t)fps_samples);
                            last_session_.max_fps = max_fps;
                            last_session_.low_1p_fps = (min_1p < 99999) ? min_1p : last_session_.avg_fps;
                            last_session_.max_gpu_temp = max_gpu_t;
                            last_session_.max_cpu_temp = max_cpu_t;
                            last_session_.ended_at = tbuf;
                        }
                    }
                    if (matched && !prev_in_game) {
                        session_start = std::chrono::steady_clock::now();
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
            }

            // Mỗi 1000ms (10 sub-ticks): tổng hợp cảm biến CPU/GPU/RAM + FPS
            if (sub_tick >= 10) {
                sub_tick = 0;
                int fps = 0, low1 = 0;
                float ft_ms = 0.0f;
                wddm_.compute_metrics(fps, low1, ft_ms);

                float cpu_pct = update_cpu_times();
                float cpu_t = pdh_temp_.read_celsius();

                float gpu_t = -1.0f, gpu_pct = 0.0f, gpu_w = 0.0f;
                int vram_u = 0, vram_tot = 0;
                nvml_.read(gpu_t, gpu_pct, vram_u, vram_tot, gpu_w);

                MEMORYSTATUSEX ms{};
                ms.dwLength = sizeof(ms);
                GlobalMemoryStatusEx(&ms);
                float ram_tot = (float)((double)ms.ullTotalPhys / (1024.0 * 1024.0 * 1024.0));
                float ram_used = (float)((double)(ms.ullTotalPhys - ms.ullAvailPhys) / (1024.0 * 1024.0 * 1024.0));

                DEVMODEW dm{};
                dm.dmSize = sizeof(dm);
                int hz = 60;
                if (EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 1) {
                    hz = (int)dm.dmDisplayFrequency;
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
                    snap_.ram_percent = (float)ms.dwMemoryLoad;
                    snap_.refresh_rate_hz = hz;

                    history_.push_back(HistoryPoint{
                        fps, cpu_pct, gpu_pct,
                        (cpu_t > 0.0f ? cpu_t : 0.0f),
                        (gpu_t > 0.0f ? gpu_t : 0.0f)
                    });
                    while (history_.size() > 90) history_.pop_front();

                    if (snap_.in_whitelisted_game) {
                        if (fps > 0) {
                            sum_fps += (uint64_t)fps;
                            fps_samples++;
                            if (fps > max_fps) max_fps = fps;
                            if (low1 > 0 && low1 < min_1p) min_1p = low1;
                        }
                        if (gpu_t > max_gpu_t) max_gpu_t = gpu_t;
                        if (cpu_t > max_cpu_t) max_cpu_t = cpu_t;
                    }
                }

                // Cảnh báo quá nhiệt bằng âm báo nhẹ (cooldown 60s)
                AppConfig cfg = cfg_mgr_.snapshot();
                if (cfg.thermal_alert_enabled) {
                    bool hot_gpu = (gpu_t > 0.0f && gpu_t >= cfg.gpu_temp_limit_c);
                    bool hot_cpu = (cpu_t > 0.0f && cpu_t >= cfg.cpu_temp_limit_c);
                    if (hot_gpu || hot_cpu) {
                        auto now = std::chrono::steady_clock::now();
                        if (std::chrono::duration_cast<std::chrono::seconds>(now - last_beep).count() >= 60) {
                            last_beep = now;
                            MessageBeep(MB_ICONWARNING);
                        }
                    }
                }
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }

    ConfigManager& cfg_mgr_;
    std::function<void(const std::string&, bool)> on_game_change_;

    WddmFpsSampler wddm_;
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
    std::thread worker_;
};

} // namespace gpp
