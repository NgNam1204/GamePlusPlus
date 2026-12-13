"""
color_matrix.py
Module giao tiếp trực tiếp với Windows Magnification API (Magnification.dll) ở cấp độ DWM cho Game++.
Tính toán và áp dụng ma trận biến đổi màu đồng nhất 5x5 kết hợp:
  - Saturation (Độ bão hòa màu)
  - Contrast (Độ tương phản quanh điểm giữa 0.5)
  - Brightness (Độ sáng tịnh tiến)
  - Warmth (Độ ấm màu / Lọc ánh sáng xanh bảo vệ mắt ngoài Desktop, tự ngắt khi vào Game)
Không dùng overlay làm giảm FPS, không hook DirectX/OpenGL/Vulkan, an toàn tuyệt đối với Anti-Cheat.
"""

from __future__ import annotations

import ctypes
from ctypes import wintypes
import logging
import math
import queue
import threading
from typing import Any, Callable, List, Optional, Sequence, Tuple

logger = logging.getLogger(__name__)

# Dải giới hạn và thông số mặc định cho Game++
SATURATION_MIN = 1.0
SATURATION_MAX = 2.2
SATURATION_DEFAULT = 1.65
SATURATION_NEUTRAL = 1.0

CONTRAST_MIN = 0.8
CONTRAST_MAX = 1.5
CONTRAST_DEFAULT = 1.05
CONTRAST_NEUTRAL = 1.0

BRIGHTNESS_MIN = -0.2
BRIGHTNESS_MAX = 0.2
BRIGHTNESS_DEFAULT = 0.02
BRIGHTNESS_NEUTRAL = 0.0

# Độ ấm lọc ánh sáng xanh (0.0 = 6500K chuẩn gốc, 1.0 = ~3400K dịu mắt ban đêm)
WARMTH_MIN = 0.0
WARMTH_MAX = 1.0
WARMTH_NEUTRAL = 0.0

# Trọng số độ chói chuẩn sRGB / ITU-R BT.709 (tổng = 1.0000)
LUMA_R = 0.2126
LUMA_G = 0.7152
LUMA_B = 0.0722


class MAGCOLOREFFECT(ctypes.Structure):
    """
    Cấu trúc MAGCOLOREFFECT của Windows Magnification.h:
    [R', G', B', A', 1] = [R, G, B, A, 1] * transform
    """

    _fields_ = [("transform", (ctypes.c_float * 5) * 5)]

    @classmethod
    def from_matrix(cls, matrix: Sequence[Sequence[float]]) -> "MAGCOLOREFFECT":
        if len(matrix) != 5 or any(len(row) != 5 for row in matrix):
            raise ValueError("Ma trận màu bắt buộc phải có kích thước 5x5.")
        effect = cls()
        for r in range(5):
            for c in range(5):
                effect.transform[r][c] = float(matrix[r][c])
        return effect

    def to_list(self) -> List[List[float]]:
        return [[float(self.transform[r][c]) for c in range(5)] for r in range(5)]


def clamp(value: float, low: float, high: float) -> float:
    """Giới hạn giá trị số thực nằm trong đoạn [low, high]."""
    return max(low, min(high, float(value)))


def warmth_to_rgb_gains(warmth: float) -> Tuple[float, float, float]:
    """
    Chuyển đổi độ ấm lọc ánh sáng xanh [0.0 .. 1.0] sang hệ số nhân kênh (R, G, B).
    - warmth = 0.0 (~6500K): (1.0, 1.0, 1.0) giữ nguyên màu chuẩn.
    - warmth = 1.0 (~3400K): giảm mạnh tia xanh lam và dịu nhẹ kênh lục theo đường cong tự nhiên.
    """
    w = clamp(float(warmth), WARMTH_MIN, WARMTH_MAX)
    if w <= 1e-6:
        return (1.0, 1.0, 1.0)
    r_gain = 1.0
    g_gain = 1.0 - 0.18 * w
    b_gain = 1.0 - 0.48 * w
    return (r_gain, g_gain, b_gain)


def build_identity_matrix() -> List[List[float]]:
    """Trả về ma trận đơn vị 5x5 (màu gốc mặc định của màn hình)."""
    return [
        [1.0, 0.0, 0.0, 0.0, 0.0],
        [0.0, 1.0, 0.0, 0.0, 0.0],
        [0.0, 0.0, 1.0, 0.0, 0.0],
        [0.0, 0.0, 0.0, 1.0, 0.0],
        [0.0, 0.0, 0.0, 0.0, 1.0],
    ]


def build_color_matrix(
    saturation: float = SATURATION_NEUTRAL,
    contrast: float = CONTRAST_NEUTRAL,
    brightness: float = BRIGHTNESS_NEUTRAL,
    warmth: float = WARMTH_NEUTRAL,
) -> List[List[float]]:
    """
    Tính toán ma trận màu 5x5 kết hợp chuẩn xác Saturation -> Contrast -> Brightness -> Warmth
    theo chuẩn vector hàng của Windows Magnification API:
        [R', G', B', A', 1] = [R, G, B, A, 1] * M
    """
    s = float(saturation)
    c = float(contrast)
    b = float(brightness)
    r_gain, g_gain, b_gain = warmth_to_rgb_gains(warmth)
    gains = (r_gain, g_gain, b_gain)

    sr = (1.0 - s) * LUMA_R
    sg = (1.0 - s) * LUMA_G
    sb = (1.0 - s) * LUMA_B

    # Tích hợp Contrast, Brightness và hệ số lọc ánh sáng xanh (gains) cho từng kênh cột R', G', B'
    translate_base = 0.5 * (1.0 - c) + b

    row0 = [c * (sr + s) * gains[0], c * sr * gains[1],       c * sr * gains[2],       0.0, 0.0]
    row1 = [c * sg * gains[0],       c * (sg + s) * gains[1], c * sg * gains[2],       0.0, 0.0]
    row2 = [c * sb * gains[0],       c * sb * gains[1],       c * (sb + s) * gains[2], 0.0, 0.0]
    row3 = [0.0,                     0.0,                     0.0,                     1.0, 0.0]
    row4 = [
        translate_base * gains[0],
        translate_base * gains[1],
        translate_base * gains[2],
        0.0,
        1.0,
    ]
    return [row0, row1, row2, row3, row4]


def is_identity_matrix(
    matrix: Sequence[Sequence[float]], rel_tol: float = 1e-6, abs_tol: float = 1e-6
) -> bool:
    """Kiểm tra xem ma trận 5x5 có tương đương với ma trận đơn vị hay không."""
    identity = build_identity_matrix()
    if len(matrix) != 5 or any(len(row) != 5 for row in matrix):
        return False
    for r in range(5):
        for c in range(5):
            if not math.isclose(
                float(matrix[r][c]), identity[r][c], rel_tol=rel_tol, abs_tol=abs_tol
            ):
                return False
    return True


def transform_rgb_sample(
    rgb: Tuple[float, float, float],
    matrix: Sequence[Sequence[float]],
    clamp_output: bool = True,
) -> Tuple[float, float, float]:
    """Áp dụng ma trận 5x5 cho bộ màu mẫu (R, G, B) trong đoạn [0.0, 1.0] (phục vụ kiểm thử)."""
    vec = [float(rgb[0]), float(rgb[1]), float(rgb[2]), 1.0, 1.0]
    out = [0.0, 0.0, 0.0]
    for col in range(3):
        val = sum(vec[row] * float(matrix[row][col]) for row in range(5))
        if clamp_output:
            val = clamp(val, 0.0, 1.0)
        out[col] = val
    return (out[0], out[1], out[2])


class ColorMatrixController:
    """
    Bộ điều khiển an toàn đa luồng & TLS-safe quản lý vòng đời Magnification.dll
    trên một luồng thực thi chuyên biệt duy nhất (0% CPU khi nghỉ).
    """

    def __init__(self) -> None:
        self._lock = threading.RLock()
        self._mag_dll = None
        self._initialized = False
        self._worker_alive = False
        self._current_params: Tuple[float, float, float, float] = (
            SATURATION_NEUTRAL,
            CONTRAST_NEUTRAL,
            BRIGHTNESS_NEUTRAL,
            WARMTH_NEUTRAL,
        )
        self._cmd_queue: "queue.Queue[Optional[Tuple[Callable[[], Any], threading.Event, List[Any]]]]" = (
            queue.Queue()
        )
        self._worker_thread: Optional[threading.Thread] = None
        self._load_dll()
        self._ensure_worker_started()

    def _load_dll(self) -> None:
        try:
            dll = ctypes.WinDLL("Magnification.dll", use_last_error=True)

            dll.MagInitialize.argtypes = []
            dll.MagInitialize.restype = wintypes.BOOL

            dll.MagUninitialize.argtypes = []
            dll.MagUninitialize.restype = wintypes.BOOL

            dll.MagSetFullscreenColorEffect.argtypes = [ctypes.POINTER(MAGCOLOREFFECT)]
            dll.MagSetFullscreenColorEffect.restype = wintypes.BOOL

            dll.MagGetFullscreenColorEffect.argtypes = [ctypes.POINTER(MAGCOLOREFFECT)]
            dll.MagGetFullscreenColorEffect.restype = wintypes.BOOL

            self._mag_dll = dll
        except OSError as exc:
            logger.error("Không thể nạp Magnification.dll: %s", exc)
            self._mag_dll = None

    def _ensure_worker_started(self) -> None:
        with self._lock:
            if self._mag_dll is None:
                return
            if self._worker_thread is not None and self._worker_thread.is_alive():
                return
            self._worker_alive = True
            self._worker_thread = threading.Thread(
                target=self._worker_loop,
                name="GamePlusPlus_MagnificationThread",
                daemon=True,
            )
            self._worker_thread.start()

    def _worker_loop(self) -> None:
        while True:
            item = self._cmd_queue.get()
            if item is None:
                break
            fn, done_evt, box = item
            try:
                box.append(fn())
            except Exception as exc:
                logger.exception("Lỗi trong luồng MagnificationAPIThread: %s", exc)
                box.append(False)
            finally:
                done_evt.set()

    def _run_on_mag_thread(self, fn: Callable[[], Any], default: Any = False) -> Any:
        if self._mag_dll is None:
            return default
        if threading.current_thread() is self._worker_thread:
            return fn()
        with self._lock:
            if (
                not self._worker_alive
                or self._worker_thread is None
                or not self._worker_thread.is_alive()
            ):
                self._ensure_worker_started()
            worker = self._worker_thread
            if worker is None or not worker.is_alive():
                return default
            done_evt = threading.Event()
            box: List[Any] = []
            self._cmd_queue.put((fn, done_evt, box))

        if done_evt.wait(timeout=2.5) and box:
            return box[0]
        return default

    @property
    def is_initialized(self) -> bool:
        with self._lock:
            return self._initialized

    @property
    def current_params(self) -> Tuple[float, float, float, float]:
        with self._lock:
            return self._current_params

    @property
    def is_filter_active(self) -> bool:
        with self._lock:
            s, c, b, w = self._current_params
            return not (
                math.isclose(s, SATURATION_NEUTRAL, abs_tol=1e-4)
                and math.isclose(c, CONTRAST_NEUTRAL, abs_tol=1e-4)
                and math.isclose(b, BRIGHTNESS_NEUTRAL, abs_tol=1e-4)
                and math.isclose(w, WARMTH_NEUTRAL, abs_tol=1e-4)
            )

    def _init_impl(self) -> bool:
        if self._initialized:
            return True
        if self._mag_dll is None:
            return False
        ctypes.set_last_error(0)
        ok = bool(self._mag_dll.MagInitialize())
        if ok:
            self._initialized = True
        else:
            err = ctypes.get_last_error()
            logger.warning("MagInitialize thất bại (WinError=%s).", err)
        return ok

    def initialize(self) -> bool:
        with self._lock:
            if self._initialized:
                return True
        return bool(self._run_on_mag_thread(self._init_impl, default=False))

    def apply_filter(
        self,
        saturation: float,
        contrast: float,
        brightness: float,
        warmth: float = WARMTH_NEUTRAL,
        force_refresh: bool = False,
    ) -> bool:
        """Áp dụng bộ lọc màu 4 thông số (Saturation, Contrast, Brightness, Warmth) lên DWM."""
        target = (
            round(float(saturation), 4),
            round(float(contrast), 4),
            round(float(brightness), 4),
            round(float(warmth), 4),
        )

        with self._lock:
            if self._initialized and not force_refresh and target == self._current_params:
                return True

        def _do_apply() -> bool:
            if not self._initialized and not self._init_impl():
                return False
            matrix = build_color_matrix(*target)
            effect = MAGCOLOREFFECT.from_matrix(matrix)
            ctypes.set_last_error(0)
            ok = bool(self._mag_dll.MagSetFullscreenColorEffect(ctypes.byref(effect)))
            if ok:
                with self._lock:
                    self._current_params = target
            else:
                err = ctypes.get_last_error()
                logger.warning("MagSetFullscreenColorEffect thất bại (WinError=%s).", err)
            return ok

        return bool(self._run_on_mag_thread(_do_apply, default=False))

    def get_current_fullscreen_matrix(self) -> Optional[List[List[float]]]:
        def _do_get() -> Optional[List[List[float]]]:
            if not self._initialized and not self._init_impl():
                return None
            effect = MAGCOLOREFFECT()
            if bool(self._mag_dll.MagGetFullscreenColorEffect(ctypes.byref(effect))):
                return effect.to_list()
            return None

        return self._run_on_mag_thread(_do_get, default=None)

    def reset_to_default(self) -> bool:
        return self.apply_filter(
            SATURATION_NEUTRAL,
            CONTRAST_NEUTRAL,
            BRIGHTNESS_NEUTRAL,
            WARMTH_NEUTRAL,
            force_refresh=True,
        )

    def shutdown(self) -> None:
        if self._mag_dll is None:
            return

        def _do_shutdown() -> bool:
            try:
                if self._initialized:
                    identity = MAGCOLOREFFECT.from_matrix(build_identity_matrix())
                    self._mag_dll.MagSetFullscreenColorEffect(ctypes.byref(identity))
                    with self._lock:
                        self._current_params = (
                            SATURATION_NEUTRAL,
                            CONTRAST_NEUTRAL,
                            BRIGHTNESS_NEUTRAL,
                            WARMTH_NEUTRAL,
                        )
            finally:
                if self._initialized:
                    try:
                        self._mag_dll.MagUninitialize()
                    finally:
                        with self._lock:
                            self._initialized = False
            return True

        with self._lock:
            worker = self._worker_thread

        if worker is not None and worker.is_alive():
            self._run_on_mag_thread(_do_shutdown, default=False)
            with self._lock:
                self._worker_alive = False
                self._cmd_queue.put(None)
                self._worker_thread = None
            if worker is not threading.current_thread():
                worker.join(timeout=1.5)
        else:
            try:
                if bool(self._mag_dll.MagInitialize()):
                    try:
                        identity = MAGCOLOREFFECT.from_matrix(build_identity_matrix())
                        self._mag_dll.MagSetFullscreenColorEffect(ctypes.byref(identity))
                    finally:
                        self._mag_dll.MagUninitialize()
            except Exception:
                pass
            finally:
                with self._lock:
                    self._initialized = False
                    self._current_params = (
                        SATURATION_NEUTRAL,
                        CONTRAST_NEUTRAL,
                        BRIGHTNESS_NEUTRAL,
                        WARMTH_NEUTRAL,
                    )
