"""
telemetry.py
Hệ thống giám sát phần cứng & FPS siêu nhẹ, 100% an toàn Anti-Cheat (Riot Vanguard / FACEIT / VAC) cho Game++:
- WDDM Kernel VidPnSource FPS Sensor (gdi32.dll D3DKMTQueryStatistics, hProcess=NULL):
  Đọc trực tiếp bộ đếm khung hình phần cứng GlobalInformation.Frame từ Windows Graphics Kernel (dxgkrnl)
  mà KHÔNG cần quyền Admin, KHÔNG chạm vào tiến trình game (hProcess=NULL), KHÔNG bị kẹt ở 1 FPS khi game
  chạy chế độ DirectX Independent Flip / Fullscreen, và đo chính xác cả mức FPS vượt trần Hz màn hình (170–400+ FPS).
- Hỗ trợ song song ETW PresentMon (nếu chạy quyền Admin / Performance Log Users).
- GPU Sensor: Đọc trực tiếp NVIDIA NVML (nvml.dll qua nvidia-ml-py) — nhiệt độ (°C), tải (%), VRAM, điện năng (W).
- CPU & RAM Sensor: Đọc native Win32 PDH (Thermal Zone Information) + psutil — hoàn toàn User-mode.
- Session Recorder: Lưu biểu đồ Sparkline 90 giây và báo cáo tổng kết hiệu năng phiên chơi game.
"""

from __future__ import annotations

from collections import deque
import ctypes
from ctypes import wintypes
from dataclasses import dataclass, field
from datetime import datetime
import logging
from pathlib import Path
import shutil
import subprocess
import threading
import time
from typing import Callable, Deque, Dict, List, Optional, Tuple
import winsound

import psutil
import win32api
import win32con
import win32pdh

logger = logging.getLogger(__name__)

try:
    import pynvml  # type: ignore

    HAS_PYNVML = True
except Exception:
    pynvml = None  # type: ignore
    HAS_PYNVML = False


# ----------------------------------------------------------------------
# Cấu trúc WDDM D3DKMT (gdi32.dll) cho bộ đếm khung hình VidPnSource
# ----------------------------------------------------------------------
D3DKMT_QUERYSTATISTICS_VIDPNSOURCE = 7


class _LUID(ctypes.Structure):
    _fields_ = [
        ("LowPart", wintypes.DWORD),
        ("HighPart", wintypes.LONG),
    ]


class _D3DKMT_ADAPTERINFO(ctypes.Structure):
    _fields_ = [
        ("hAdapter", wintypes.UINT),
        ("AdapterLuid", _LUID),
        ("NumOfSources", wintypes.ULONG),
        ("bPresentMoveRegionsPreferred", wintypes.BOOL),
    ]


class _D3DKMT_ENUMADAPTERS2(ctypes.Structure):
    _fields_ = [
        ("NumAdapters", wintypes.ULONG),
        ("pAdapters", ctypes.POINTER(_D3DKMT_ADAPTERINFO)),
    ]


class _D3DKMT_CLOSEADAPTER(ctypes.Structure):
    _fields_ = [
        ("hAdapter", wintypes.UINT),
    ]


@dataclass
class TelemetrySnapshot:
    timestamp: float = field(default_factory=time.time)
    fps: float = 0.0
    fps_1pct_low: float = 0.0
    frametime_ms: float = 0.0
    fps_source: str = "WDDM"
    refresh_hz: float = 60.0

    cpu_temp_c: Optional[float] = None
    cpu_load_pct: float = 0.0
    cpu_freq_ghz: float = 0.0

    gpu_name: str = "GPU"
    gpu_temp_c: Optional[float] = None
    gpu_load_pct: Optional[float] = None
    gpu_vram_used_mb: Optional[float] = None
    gpu_vram_total_mb: Optional[float] = None
    gpu_power_w: Optional[float] = None

    ram_used_gb: float = 0.0
    ram_total_gb: float = 0.0
    ram_pct: float = 0.0

    thermal_warning: bool = False


@dataclass
class MatchSummary:
    game_exe: str
    started_at: str
    ended_at: str
    duration_sec: int
    avg_fps: float
    fps_1pct_low: float
    max_fps: float
    peak_cpu_temp_c: Optional[float]
    peak_gpu_temp_c: Optional[float]


class NvidiaGpuSensor:
    """Đọc thông số GPU NVIDIA qua NVML (không cần quyền Admin, < 0.05ms mỗi lần đọc)."""

    def __init__(self) -> None:
        self._available = False
        self._handle = None
        self._name = "Integrated / Generic GPU"
        if HAS_PYNVML and pynvml is not None:
            try:
                pynvml.nvmlInit()
                self._handle = pynvml.nvmlDeviceGetHandleByIndex(0)
                raw_name = pynvml.nvmlDeviceGetName(self._handle)
                self._name = (
                    raw_name.decode("utf-8", errors="ignore")
                    if isinstance(raw_name, bytes)
                    else str(raw_name)
                )
                self._available = True
            except Exception as exc:
                logger.debug("NVML không khả dụng trên hệ thống này: %s", exc)
                self._available = False

    @property
    def is_available(self) -> bool:
        return self._available

    @property
    def gpu_name(self) -> str:
        return self._name

    def read(
        self,
    ) -> Tuple[
        Optional[float],
        Optional[float],
        Optional[float],
        Optional[float],
        Optional[float],
    ]:
        if not self._available or self._handle is None or pynvml is None:
            return (None, None, None, None, None)

        temp_c: Optional[float] = None
        load_pct: Optional[float] = None
        vram_used: Optional[float] = None
        vram_total: Optional[float] = None
        power_w: Optional[float] = None

        try:
            temp_c = float(
                pynvml.nvmlDeviceGetTemperature(
                    self._handle, pynvml.NVML_TEMPERATURE_GPU
                )
            )
        except Exception:
            pass

        try:
            util = pynvml.nvmlDeviceGetUtilizationRates(self._handle)
            load_pct = float(util.gpu)
        except Exception:
            pass

        try:
            mem = pynvml.nvmlDeviceGetMemoryInfo(self._handle)
            vram_used = round(float(mem.used) / (1024.0 * 1024.0), 0)
            vram_total = round(float(mem.total) / (1024.0 * 1024.0), 0)
        except Exception:
            pass

        try:
            power_mw = pynvml.nvmlDeviceGetPowerUsage(self._handle)
            power_w = round(float(power_mw) / 1000.0, 1)
        except Exception:
            pass

        return (temp_c, load_pct, vram_used, vram_total, power_w)

    def shutdown(self) -> None:
        if self._available and pynvml is not None:
            try:
                pynvml.nvmlShutdown()
            except Exception:
                pass
            self._available = False


class SafeCpuAndRamSensor:
    """
    Đọc tải CPU, xung nhịp, RAM và nhiệt độ CPU thông qua Win32 PDH Thermal Zone Information.
    Tuyệt đối an toàn với Vanguard (không nạp kernel driver ngoài).
    """

    def __init__(self) -> None:
        self._query = None
        self._counters: List[Tuple[object, bool]] = []
        psutil.cpu_percent(interval=None)
        self._init_pdh_thermal()

    def _init_pdh_thermal(self) -> None:
        try:
            _, instances = win32pdh.EnumObjectItems(
                None,
                None,
                "Thermal Zone Information",
                win32pdh.PERF_DETAIL_WIZARD,
            )
            if not instances:
                return
            self._query = win32pdh.OpenQuery()
            for inst in instances:
                for counter_name in ("High Precision Temperature", "Temperature"):
                    try:
                        path = win32pdh.MakeCounterPath(
                            (
                                None,
                                "Thermal Zone Information",
                                inst,
                                None,
                                0,
                                counter_name,
                            )
                        )
                        hc = win32pdh.AddCounter(self._query, path)
                        self._counters.append(
                            (hc, counter_name == "High Precision Temperature")
                        )
                        break
                    except Exception:
                        continue
        except Exception as exc:
            logger.debug("Không khởi tạo được bộ đếm nhiệt độ PDH: %s", exc)
            self._query = None
            self._counters.clear()

    def read_cpu_temp_c(self) -> Optional[float]:
        if self._query is None or not self._counters:
            return None
        try:
            win32pdh.CollectQueryData(self._query)
            valid_temps: List[float] = []
            for hc, is_high_prec in self._counters:
                try:
                    _, raw = win32pdh.GetFormattedCounterValue(hc, win32pdh.PDH_FMT_LONG)
                    if is_high_prec and raw > 2000:
                        celsius = float(raw) / 10.0 - 273.15
                    elif not is_high_prec and raw > 200:
                        celsius = float(raw) - 273.15
                    else:
                        continue
                    if 15.0 <= celsius <= 115.0:
                        valid_temps.append(celsius)
                except Exception:
                    continue
            if valid_temps:
                return round(max(valid_temps), 1)
        except Exception:
            pass
        return None

    def read_all(
        self,
    ) -> Tuple[Optional[float], float, float, float, float, float]:
        temp_c = self.read_cpu_temp_c()
        load_pct = round(float(psutil.cpu_percent(interval=None)), 1)

        freq_ghz = 0.0
        try:
            freq = psutil.cpu_freq()
            if freq and freq.current:
                freq_ghz = round(float(freq.current) / 1000.0, 2)
        except Exception:
            pass

        vm = psutil.virtual_memory()
        ram_used_gb = round(float(vm.used) / (1024.0**3), 1)
        ram_total_gb = round(float(vm.total) / (1024.0**3), 1)
        ram_pct = round(float(vm.percent), 1)

        return (temp_c, load_pct, freq_ghz, ram_used_gb, ram_total_gb, ram_pct)

    def shutdown(self) -> None:
        if self._query is not None:
            try:
                win32pdh.CloseQuery(self._query)
            except Exception:
                pass
            self._query = None
            self._counters.clear()


class DualEngineFpsCollector:
    """
    Bộ thu thập FPS chính xác cao, 100% an toàn với Riot Vanguard / FACEIT:
    1. WDDM D3DKMTQueryStatistics (VIDPNSOURCE, hProcess=NULL):
       Đọc trực tiếp bộ đếm khung hình phần cứng từ nhân đồ họa Windows (dxgkrnl) trên mọi card
       (cả iGPU xuất hình lẫn dGPU NVIDIA/AMD chạy Independent Flip). Hoạt động NGAY LẬP TỨC
       không cần quyền Admin, lấy mẫu sub-tick 100ms để tính chuẩn cả Avg FPS (vượt trần 144Hz+) và 1% Low FPS.
    2. ETW PresentMon (nếu người dùng chạy quyền Admin / thuộc nhóm Performance Log Users):
       Đo thêm độ trễ phần khung hình theo đúng PID tiến trình.
    """

    def __init__(
        self, target_pid_provider: Optional[Callable[[], Optional[int]]] = None
    ) -> None:
        self._target_pid_provider = target_pid_provider
        self._lock = threading.RLock()

        # 1. Khởi tạo WDDM D3DKMT VidPnSource Engine (gdi32.dll)
        self._gdi32 = ctypes.WinDLL("gdi32")
        self._sources: List[Tuple[_LUID, int]] = []
        self._vidpn_id_offset: int = 800
        self._last_source_frames: Dict[int, int] = {}
        self._last_subtick_ts: Optional[float] = None
        self._zero_delta_streak: int = 0
        # Lưu các mẫu sub-tick (timestamp, dt, frames) trong cửa sổ 5 giây gần nhất
        self._wddm_subticks: Deque[Tuple[float, float, int]] = deque(maxlen=60)
        self._refresh_hz: float = self._query_display_hz()

        self._init_d3dkmt_sources()
        self.poll_subtick()

        # 2. Khởi tạo tùy chọn ETW PresentMon (nếu có quyền đọc ETW)
        self._etw_proc: Optional[subprocess.Popen[str]] = None
        self._etw_thread: Optional[threading.Thread] = None
        self._etw_active = False
        self._etw_samples: Deque[Tuple[float, int, float]] = deque(maxlen=600)
        self._try_start_etw_presentmon()

    @staticmethod
    def _query_display_hz() -> float:
        try:
            dm = win32api.EnumDisplaySettings(None, win32con.ENUM_CURRENT_SETTINGS)
            if 24 <= int(dm.DisplayFrequency) <= 540:
                return float(dm.DisplayFrequency)
        except Exception:
            pass
        return 60.0

    def _init_d3dkmt_sources(self) -> None:
        """Liệt kê tất cả (AdapterLuid, VidPnSourceId) và giải phóng ngay handle adapter."""
        try:
            ea = _D3DKMT_ENUMADAPTERS2(0, None)
            if self._gdi32.D3DKMTEnumAdapters2(ctypes.byref(ea)) != 0 or ea.NumAdapters == 0:
                return

            arr = (_D3DKMT_ADAPTERINFO * ea.NumAdapters)()
            ea.pAdapters = arr
            if self._gdi32.D3DKMTEnumAdapters2(ctypes.byref(ea)) != 0:
                return

            sources: List[Tuple[_LUID, int]] = []
            first_luid_with_src: Optional[_LUID] = None
            for i in range(ea.NumAdapters):
                info = arr[i]
                luid_copy = _LUID(info.AdapterLuid.LowPart, info.AdapterLuid.HighPart)
                num_src = int(info.NumOfSources)
                if info.hAdapter:
                    close_req = _D3DKMT_CLOSEADAPTER(info.hAdapter)
                    self._gdi32.D3DKMTCloseAdapter(ctypes.byref(close_req))

                if 0 < num_src <= 16:
                    if first_luid_with_src is None:
                        first_luid_with_src = luid_copy
                    for src_id in range(num_src):
                        sources.append((luid_copy, src_id))

            self._sources = sources

            # Tự động dò chính xác vị trí byte của QueryVidPnSource.VidPnSourceId trên mọi bản Windows 10/11
            if first_luid_with_src is not None:
                for off in range(720, 1080, 4):
                    buf = (ctypes.c_ubyte * 1200)()
                    ctypes.cast(buf, ctypes.POINTER(ctypes.c_uint32))[0] = (
                        D3DKMT_QUERYSTATISTICS_VIDPNSOURCE
                    )
                    ctypes.memmove(
                        ctypes.byref(buf, 4), ctypes.byref(first_luid_with_src), 8
                    )
                    ctypes.cast(ctypes.byref(buf, off), ctypes.POINTER(ctypes.c_uint32))[
                        0
                    ] = 99
                    if self._gdi32.D3DKMTQueryStatistics(ctypes.byref(buf)) != 0:
                        self._vidpn_id_offset = off
                        break
        except Exception as exc:
            logger.debug("Không khởi tạo được D3DKMT VidPnSource: %s", exc)

    def _read_single_vidpn_frames(self, luid: _LUID, src_id: int) -> Optional[int]:
        buf = (ctypes.c_ubyte * 1200)()
        ctypes.cast(buf, ctypes.POINTER(ctypes.c_uint32))[0] = (
            D3DKMT_QUERYSTATISTICS_VIDPNSOURCE
        )
        ctypes.memmove(ctypes.byref(buf, 4), ctypes.byref(luid), 8)
        ctypes.cast(
            ctypes.byref(buf, self._vidpn_id_offset), ctypes.POINTER(ctypes.c_uint32)
        )[0] = src_id

        if self._gdi32.D3DKMTQueryStatistics(ctypes.byref(buf)) != 0:
            return None

        # GlobalInformation bắt đầu tại byte offset 24:
        # u32[0] = Frame, u32[1] = CancelledFrame
        u32 = ctypes.cast(ctypes.byref(buf, 24), ctypes.POINTER(ctypes.c_uint32))
        return int((u32[0] + u32[1]) & 0xFFFFFFFF)

    def poll_subtick(self) -> None:
        """
        Lấy mẫu nhanh (~10 micro-giây) mỗi 100ms để đo chính xác cả FPS tức thời
        và 1% Low FPS (phát hiện tụt khung hình cục bộ).
        """
        if not self._sources:
            return

        now = time.perf_counter()
        cur_counts: Dict[int, int] = {}
        for idx, (luid, src_id) in enumerate(self._sources):
            val = self._read_single_vidpn_frames(luid, src_id)
            if val is not None:
                cur_counts[idx] = val

        with self._lock:
            if self._last_subtick_ts is not None and self._last_source_frames:
                dt = now - self._last_subtick_ts
                if dt >= 0.015:
                    best_delta = 0
                    for idx, cur_val in cur_counts.items():
                        prev_val = self._last_source_frames.get(idx)
                        if prev_val is not None:
                            delta = (cur_val - prev_val) & 0xFFFFFFFF
                            # Bỏ qua nhiễu tràn số bất thường (> 1000 frame trong 0.1s)
                            if 0 <= delta <= 2000 and delta > best_delta:
                                best_delta = delta
                    if best_delta == 0:
                        self._zero_delta_streak += 1
                    else:
                        self._zero_delta_streak = 0
                    self._wddm_subticks.append((now, dt, best_delta))

            self._last_subtick_ts = now
            self._last_source_frames = cur_counts

        # Tự làm mới danh sách VidPnSource nếu cắm thêm màn hình rời hoặc chuyển MUX Switch trên Laptop
        if self._zero_delta_streak >= 150:
            self._zero_delta_streak = 0
            self._init_d3dkmt_sources()

    @staticmethod
    def _find_presentmon_binary() -> Optional[Path]:
        candidates = [
            Path(__file__).resolve().parent / "PresentMon_x64.exe",
            Path(__file__).resolve().parent / "PresentMon.exe",
            Path(
                r"C:\Program Files\NVIDIA Corporation\FrameViewSDK\bin\PresentMon_x64.exe"
            ),
        ]
        for path in candidates:
            if path.exists():
                return path
        found = shutil.which("PresentMon_x64") or shutil.which("PresentMon")
        return Path(found) if found else None

    def _try_start_etw_presentmon(self) -> None:
        exe = self._find_presentmon_binary()
        if exe is None:
            return
        try:
            proc = subprocess.Popen(
                [
                    str(exe),
                    "--session_name",
                    "GamePlusPlus_ETW",
                    "--stop_existing_session",
                    "--output_stdout",
                    "--no_console_stats",
                ],
                stdout=subprocess.PIPE,
                stderr=subprocess.DEVNULL,
                stdin=subprocess.DEVNULL,
                text=True,
                bufsize=1,
                creationflags=subprocess.CREATE_NO_WINDOW,
            )
            self._etw_proc = proc
            self._etw_thread = threading.Thread(
                target=self._read_presentmon_stdout,
                name="GamePlusPlus_PresentMonReader",
                daemon=True,
            )
            self._etw_thread.start()
        except Exception:
            self._etw_proc = None

    def _read_presentmon_stdout(self) -> None:
        proc = self._etw_proc
        if proc is None or proc.stdout is None:
            return

        pid_idx = -1
        ms_idx = -1
        try:
            for line in proc.stdout:
                stripped = line.strip()
                if not stripped:
                    continue
                cols = stripped.split(",")
                if pid_idx < 0:
                    lower_cols = [c.strip().lower() for c in cols]
                    if "processid" in lower_cols:
                        pid_idx = lower_cols.index("processid")
                    for candidate in ("msbetweenpresents", "frametime"):
                        if candidate in lower_cols:
                            ms_idx = lower_cols.index(candidate)
                            break
                    if pid_idx >= 0 and ms_idx >= 0:
                        with self._lock:
                            self._etw_active = True
                    continue

                if len(cols) <= max(pid_idx, ms_idx):
                    continue
                try:
                    row_pid = int(cols[pid_idx])
                    ms_between = float(cols[ms_idx])
                    if 0.2 <= ms_between <= 1000.0:
                        with self._lock:
                            self._etw_samples.append(
                                (time.perf_counter(), row_pid, ms_between)
                            )
                except ValueError:
                    continue
        except Exception:
            pass
        finally:
            try:
                proc.stdout.close()
            except Exception:
                pass
            with self._lock:
                self._etw_active = False

    def read_fps(self) -> Tuple[float, float, float, str, float]:
        """Trả về (fps, fps_1pct_low, frametime_ms, source_name, refresh_hz)."""
        self.poll_subtick()
        target_pid = (
            self._target_pid_provider() if self._target_pid_provider is not None else None
        )
        now = time.perf_counter()

        with self._lock:
            # 1. Nếu ETW PresentMon đang cấp dữ liệu chi tiết theo PID
            if self._etw_active and self._etw_samples:
                recent = [
                    ms
                    for (ts, pid, ms) in self._etw_samples
                    if (now - ts) <= 1.5 and (target_pid is None or pid == target_pid)
                ]
                if len(recent) >= 3:
                    avg_ms = sum(recent) / len(recent)
                    fps = 1000.0 / max(0.2, avg_ms)
                    sorted_ms = sorted(recent)
                    p99_idx = min(len(sorted_ms) - 1, max(0, int(len(sorted_ms) * 0.99)))
                    low_1pct = 1000.0 / max(0.2, sorted_ms[p99_idx])
                    return (
                        round(fps, 0),
                        round(low_1pct, 0),
                        round(avg_ms, 2),
                        "ETW PresentMon",
                        self._refresh_hz,
                    )

            # 2. Đọc từ WDDM VidPnSource Kernel Counter (chính xác 100% cả trong Fullscreen / Flip)
            win_1s = [(dt, f) for (ts, dt, f) in self._wddm_subticks if (now - ts) <= 1.15]
            if not win_1s and self._wddm_subticks:
                _, dt_last, f_last = self._wddm_subticks[-1]
                win_1s = [(dt_last, f_last)]

            total_dt = sum(dt for dt, _ in win_1s)
            total_frames = sum(f for _, f in win_1s)
            fps = (float(total_frames) / total_dt) if total_dt > 0.02 else 0.0

            # Tính 1% Low FPS từ phân bố tốc độ khung hình trên các lát cắt 100ms trong 4 giây gần nhất
            bucket_rates = [
                float(f) / dt
                for (ts, dt, f) in self._wddm_subticks
                if (now - ts) <= 4.0 and dt >= 0.05 and f > 0
            ]
            if bucket_rates:
                sorted_rates = sorted(bucket_rates)
                low_idx = max(0, int(len(sorted_rates) * 0.05))
                low_1pct = min(fps, sorted_rates[low_idx])
            else:
                low_1pct = fps

            ft_ms = 1000.0 / fps if fps >= 1.0 else 0.0
            return (
                round(fps, 0),
                round(low_1pct, 0),
                round(ft_ms, 2),
                "WDDM Kernel",
                self._refresh_hz,
            )

    def shutdown(self) -> None:
        proc = self._etw_proc
        self._etw_proc = None
        if proc is not None:
            try:
                proc.terminate()
                proc.wait(timeout=1.0)
            except Exception:
                try:
                    proc.kill()
                except Exception:
                    pass
            finally:
                if proc.stdout is not None:
                    try:
                        proc.stdout.close()
                    except Exception:
                        pass


class TelemetryEngine:
    """
    Bộ điều phối thu thập FPS (lấy mẫu sub-tick 100ms), CPU, GPU, RAM (cập nhật UI mỗi 1000ms),
    lưu lịch sử biểu đồ Sparkline 90 điểm, cảnh báo quá nhiệt và tổng kết phiên chơi game.
    """

    def __init__(
        self,
        target_pid_provider: Optional[Callable[[], Optional[int]]] = None,
        on_snapshot: Optional[Callable[[TelemetrySnapshot], None]] = None,
    ) -> None:
        self._on_snapshot = on_snapshot
        self._lock = threading.RLock()
        self._stop_evt = threading.Event()
        self._thread: Optional[threading.Thread] = None
        self._running = False

        self._gpu_sensor = NvidiaGpuSensor()
        self._cpu_sensor = SafeCpuAndRamSensor()
        self._fps_collector = DualEngineFpsCollector(
            target_pid_provider=target_pid_provider
        )

        self._latest = TelemetrySnapshot(gpu_name=self._gpu_sensor.gpu_name)
        self._history: Deque[TelemetrySnapshot] = deque(maxlen=90)

        self.thermal_alert_enabled: bool = True
        self.gpu_temp_limit_c: float = 85.0
        self.cpu_temp_limit_c: float = 92.0
        self._hot_streak_sec: int = 0
        self._last_beep_ts: float = 0.0

        self._active_game_exe: Optional[str] = None
        self._session_start_ts: float = 0.0
        self._session_start_str: str = ""
        self._session_fps: List[float] = []
        self._session_peak_cpu: Optional[float] = None
        self._session_peak_gpu: Optional[float] = None
        self._last_match_summary: Optional[MatchSummary] = None

    @property
    def latest(self) -> TelemetrySnapshot:
        with self._lock:
            return self._latest

    def get_history(self) -> List[TelemetrySnapshot]:
        with self._lock:
            return list(self._history)

    @property
    def last_match_summary(self) -> Optional[MatchSummary]:
        with self._lock:
            return self._last_match_summary

    def notify_game_session(self, game_exe: Optional[str]) -> None:
        with self._lock:
            if game_exe == self._active_game_exe:
                return
            if self._active_game_exe is not None:
                elapsed = int(max(0.0, time.time() - self._session_start_ts))
                if elapsed >= 5 and self._session_fps:
                    valid_fps = [f for f in self._session_fps if f > 0] or list(self._session_fps)
                    if valid_fps:
                        avg_fps = round(sum(valid_fps) / len(valid_fps), 0)
                        sorted_fps = sorted(valid_fps)
                        idx_1pct = max(0, int(len(sorted_fps) * 0.05))
                        self._last_match_summary = MatchSummary(
                            game_exe=self._active_game_exe,
                            started_at=self._session_start_str,
                            ended_at=datetime.now().strftime("%H:%M:%S"),
                            duration_sec=elapsed,
                            avg_fps=avg_fps,
                            fps_1pct_low=round(sorted_fps[idx_1pct], 0),
                            max_fps=round(max(valid_fps), 0),
                            peak_cpu_temp_c=self._session_peak_cpu,
                            peak_gpu_temp_c=self._session_peak_gpu,
                        )
            self._active_game_exe = game_exe
            if game_exe is not None:
                self._session_start_ts = time.time()
                self._session_start_str = datetime.now().strftime("%H:%M:%S")
                self._session_fps = []
                self._session_peak_cpu = None
                self._session_peak_gpu = None

    def sample_once(self) -> TelemetrySnapshot:
        fps, low_1pct, ft_ms, src, hz = self._fps_collector.read_fps()
        (
            cpu_temp,
            cpu_load,
            cpu_ghz,
            ram_used,
            ram_total,
            ram_pct,
        ) = self._cpu_sensor.read_all()
        (
            gpu_temp,
            gpu_load,
            vram_used,
            vram_total,
            gpu_power,
        ) = self._gpu_sensor.read()

        is_hot = bool(
            (gpu_temp is not None and gpu_temp >= self.gpu_temp_limit_c)
            or (cpu_temp is not None and cpu_temp >= self.cpu_temp_limit_c)
        )
        if is_hot:
            self._hot_streak_sec += 1
        else:
            self._hot_streak_sec = 0

        if (
            self.thermal_alert_enabled
            and self._hot_streak_sec >= 15
            and (time.time() - self._last_beep_ts) >= 60.0
        ):
            self._last_beep_ts = time.time()
            try:
                winsound.MessageBeep(winsound.MB_ICONEXCLAMATION)
            except Exception:
                pass

        snap = TelemetrySnapshot(
            timestamp=time.time(),
            fps=fps,
            fps_1pct_low=low_1pct,
            frametime_ms=ft_ms,
            fps_source=src,
            refresh_hz=hz,
            cpu_temp_c=cpu_temp,
            cpu_load_pct=cpu_load,
            cpu_freq_ghz=cpu_ghz,
            gpu_name=self._gpu_sensor.gpu_name,
            gpu_temp_c=gpu_temp,
            gpu_load_pct=gpu_load,
            gpu_vram_used_mb=vram_used,
            gpu_vram_total_mb=vram_total,
            gpu_power_w=gpu_power,
            ram_used_gb=ram_used,
            ram_total_gb=ram_total,
            ram_pct=ram_pct,
            thermal_warning=is_hot,
        )

        with self._lock:
            self._latest = snap
            self._history.append(snap)
            if self._active_game_exe is not None:
                self._session_fps.append(fps)
                if cpu_temp is not None:
                    self._session_peak_cpu = (
                        cpu_temp
                        if self._session_peak_cpu is None
                        else max(self._session_peak_cpu, cpu_temp)
                    )
                if gpu_temp is not None:
                    self._session_peak_gpu = (
                        gpu_temp
                        if self._session_peak_gpu is None
                        else max(self._session_peak_gpu, gpu_temp)
                    )

        if self._on_snapshot is not None:
            try:
                self._on_snapshot(snap)
            except Exception as exc:
                logger.debug("Lỗi trong callback on_snapshot: %s", exc)
        return snap

    def start(self) -> None:
        with self._lock:
            if self._running and self._thread and self._thread.is_alive():
                return
            self._running = True
            self._stop_evt.clear()
            self._thread = threading.Thread(
                target=self._loop,
                name="GamePlusPlus_TelemetryThread",
                daemon=True,
            )
            self._thread.start()

    def stop(self) -> None:
        with self._lock:
            self._running = False
            self._stop_evt.set()
            thread = self._thread
            self._thread = None
        if thread and thread.is_alive() and thread is not threading.current_thread():
            thread.join(timeout=2.0)
        self.notify_game_session(None)
        self._fps_collector.shutdown()
        self._cpu_sensor.shutdown()
        self._gpu_sensor.shutdown()

    def _loop(self) -> None:
        subtick_counter = 0
        while not self._stop_evt.is_set():
            try:
                if subtick_counter % 10 == 0:
                    self.sample_once()
                else:
                    self._fps_collector.poll_subtick()
            except Exception as exc:
                logger.debug("Lỗi lấy mẫu telemetry: %s", exc)
            subtick_counter += 1
            self._stop_evt.wait(timeout=0.1)
