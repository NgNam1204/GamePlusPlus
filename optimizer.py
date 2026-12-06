"""
optimizer.py
Module Quản lý Phím Tắt Toàn Cục Tùy Chỉnh (Dynamic Global Hotkeys) & Tiện ích Chuột cho Game++ (By NgNamm):
1. GlobalHotkeyManager:
   - Đăng ký phím tắt cấp hệ điều hành bằng Win32 RegisterHotKey / UnregisterHotKey
     (TUYỆT ĐỐI KHÔNG dùng SetWindowsHookEx WH_KEYBOARD_LL để tránh input lag & tránh xung đột Anti-Cheat).
   - Hỗ trợ người dùng tự chọn tổ hợp phím bất kỳ, nạp lại nóng (Hot-Reload) qua PostThreadMessageW
     ngay trên luồng Win32 sở hữu hàng đợi thông điệp mà không cần khởi động lại ứng dụng.
   - Phát hiện xung đột phím tắt (ví dụ trùng với NVIDIA ShadowPlay / Discord) và báo trạng thái chi tiết.
2. Kiểm tra / tắt nhanh Gia tốc chuột Windows (Enhance Pointer Precision) chuẩn thi đấu FPS.
"""

from __future__ import annotations

import ctypes
from ctypes import wintypes
import logging
import threading
from typing import Callable, Dict, List, Optional, Tuple

logger = logging.getLogger(__name__)

# Hằng số Win32 cho RegisterHotKey / PostThreadMessageW
WM_HOTKEY = 0x0312
WM_QUIT = 0x0012
WM_RELOAD_HOTKEYS = 0x8001  # WM_APP + 1

MOD_ALT = 0x0001
MOD_CONTROL = 0x0002
MOD_SHIFT = 0x0004
MOD_NOREPEAT = 0x4000

VK_SHIFT = 0x10
VK_CONTROL = 0x11
VK_MENU = 0x12  # Alt
VK_LWIN = 0x5B
VK_RWIN = 0x5C
VK_ESCAPE = 0x1B

VK_F9 = 0x78
VK_F10 = 0x79
VK_F12 = 0x7B
VK_UP = 0x26
VK_DOWN = 0x28

# Mã định danh hành động phím tắt
ACTION_TOGGLE_FILTER = "toggle_filter"
ACTION_TOGGLE_HUD = "toggle_hud"
ACTION_SCREENSHOT = "screenshot"
ACTION_SAT_UP = "sat_up"
ACTION_SAT_DOWN = "sat_down"

HOTKEY_ID_TOGGLE_FILTER = 101
HOTKEY_ID_TOGGLE_HUD = 102
HOTKEY_ID_SAT_UP = 103
HOTKEY_ID_SAT_DOWN = 104
HOTKEY_ID_SCREENSHOT = 105

ACTION_TO_ID: Dict[str, int] = {
    ACTION_TOGGLE_FILTER: HOTKEY_ID_TOGGLE_FILTER,
    ACTION_TOGGLE_HUD: HOTKEY_ID_TOGGLE_HUD,
    ACTION_SAT_UP: HOTKEY_ID_SAT_UP,
    ACTION_SAT_DOWN: HOTKEY_ID_SAT_DOWN,
    ACTION_SCREENSHOT: HOTKEY_ID_SCREENSHOT,
}
ID_TO_ACTION: Dict[int, str] = {v: k for k, v in ACTION_TO_ID.items()}

DEFAULT_HOTKEYS: Dict[str, str] = {
    ACTION_TOGGLE_FILTER: "Alt+F9",
    ACTION_TOGGLE_HUD: "Alt+F10",
    ACTION_SCREENSHOT: "Alt+F12",
    ACTION_SAT_UP: "Ctrl+Alt+Up",
    ACTION_SAT_DOWN: "Ctrl+Alt+Down",
}

# Bảng ánh xạ tên phím chuẩn <-> mã Win32 Virtual-Key (VK)
_SPECIAL_NAME_TO_VK: Dict[str, int] = {
    "Up": 0x26,
    "Down": 0x28,
    "Left": 0x25,
    "Right": 0x27,
    "Home": 0x24,
    "End": 0x23,
    "PageUp": 0x21,
    "PageDown": 0x22,
    "Insert": 0x2D,
    "Delete": 0x2E,
    "Space": 0x20,
    "Tab": 0x09,
    "Backspace": 0x08,
    "Pause": 0x13,
    "ScrollLock": 0x91,
    "Num0": 0x60,
    "Num1": 0x61,
    "Num2": 0x62,
    "Num3": 0x63,
    "Num4": 0x64,
    "Num5": 0x65,
    "Num6": 0x66,
    "Num7": 0x67,
    "Num8": 0x68,
    "Num9": 0x69,
    "NumAdd": 0x6B,
    "NumSub": 0x6D,
    "NumMul": 0x6A,
    "NumDiv": 0x6F,
    "Minus": 0xBD,
    "Equals": 0xBB,
    "BracketLeft": 0xDB,
    "BracketRight": 0xDD,
    "Backslash": 0xDC,
    "Semicolon": 0xBA,
    "Quote": 0xDE,
    "Comma": 0xBC,
    "Period": 0xBE,
    "Slash": 0xBF,
    "Grave": 0xC0,
}

NAME_TO_VK: Dict[str, int] = {}
for _i in range(1, 25):
    NAME_TO_VK[f"F{_i}"] = 0x6F + _i
for _ch_code in range(ord("A"), ord("Z") + 1):
    NAME_TO_VK[chr(_ch_code)] = _ch_code
for _d_code in range(ord("0"), ord("9") + 1):
    NAME_TO_VK[chr(_d_code)] = _d_code
NAME_TO_VK.update(_SPECIAL_NAME_TO_VK)

LOWER_NAME_TO_CANONICAL: Dict[str, str] = {k.lower(): k for k in NAME_TO_VK}
VK_TO_NAME: Dict[int, str] = {v: k for k, v in NAME_TO_VK.items()}

# Các phím được phép gán đơn lẻ (không bắt buộc kèm Ctrl/Alt/Shift) để không khóa phím di chuyển WASD
_SOLO_ALLOWED_VKS = (
    set(range(0x70, 0x88))  # F1..F24
    | {0x13, 0x91, 0x2D, 0x2E, 0x24, 0x23, 0x21, 0x22}  # Pause, ScrollLock, Ins, Del, Home, End, PgUp, PgDn
    | set(range(0x60, 0x70))  # Numpad keys
)

_MODIFIER_ONLY_VKS = {
    VK_SHIFT,
    VK_CONTROL,
    VK_MENU,
    VK_LWIN,
    VK_RWIN,
    0xA0,
    0xA1,
    0xA2,
    0xA3,
    0xA4,
    0xA5,
}

SPI_GETMOUSE = 0x0003
SPI_SETMOUSE = 0x0004
SPIF_SENDCHANGE = 0x0002


def parse_hotkey_string(hotkey_str: str) -> Optional[Tuple[int, int, str]]:
    """
    Phân tích chuỗi phím tắt (ví dụ 'ctrl + alt + up' hoặc 'F8') sang
    (win32_modifiers, vk_code, canonical_string).
    Trả về None nếu chuỗi rỗng hoặc không hợp lệ.
    """
    if not isinstance(hotkey_str, str):
        return None
    cleaned = hotkey_str.strip()
    if not cleaned:
        return None

    parts = [p.strip() for p in cleaned.split("+") if p.strip()]
    if not parts:
        return None

    mod_mask = 0
    mod_names: List[str] = []
    key_canonical: Optional[str] = None
    vk_code: Optional[int] = None

    for p in parts:
        low = p.lower()
        if low in ("ctrl", "control"):
            if not (mod_mask & MOD_CONTROL):
                mod_mask |= MOD_CONTROL
                mod_names.append("Ctrl")
        elif low == "alt":
            if not (mod_mask & MOD_ALT):
                mod_mask |= MOD_ALT
                mod_names.append("Alt")
        elif low == "shift":
            if not (mod_mask & MOD_SHIFT):
                mod_mask |= MOD_SHIFT
                mod_names.append("Shift")
        else:
            if key_canonical is not None:
                return None  # Không cho phép 2 phím chính cùng lúc
            canon = LOWER_NAME_TO_CANONICAL.get(low)
            if canon is None:
                return None
            key_canonical = canon
            vk_code = NAME_TO_VK[canon]

    if key_canonical is None or vk_code is None:
        return None

    # Không cho gán phím chữ/số/mũi tên đơn lẻ không có Ctrl/Alt/Shift để tránh kẹt phím bắn game
    if mod_mask == 0 and vk_code not in _SOLO_ALLOWED_VKS:
        return None

    ordered_mods = [m for m in ("Ctrl", "Alt", "Shift") if m in mod_names]
    canonical_full = "+".join(ordered_mods + [key_canonical])
    return (mod_mask | MOD_NOREPEAT, vk_code, canonical_full)


def normalize_hotkey_string(hotkey_str: str) -> Optional[str]:
    """Chuẩn hóa chuỗi phím tắt; trả về '' nếu rỗng (đã tắt), None nếu sai cú pháp."""
    if not isinstance(hotkey_str, str):
        return None
    if not hotkey_str.strip():
        return ""
    parsed = parse_hotkey_string(hotkey_str)
    return parsed[2] if parsed is not None else None


def win32_vk_from_key_event(keycode: int) -> Tuple[str, Optional[str], Optional[str]]:
    """
    Chuyển sự kiện nhấn phím trong bộ thu phím (Keybind Recorder) thành kết quả:
      - ('cancel', None, None) nếu người dùng nhấn Esc.
      - ('modifier_wait', preview_text, None) nếu mới chỉ đang giữ Ctrl/Alt/Shift.
      - ('invalid', None, reason_vi) nếu phím đơn lẻ không an toàn (như W, A, S, D trần).
      - ('ok', canonical_hotkey_str, None) nếu hợp lệ!
    """
    vk = int(keycode) & 0xFF
    if vk == VK_ESCAPE:
        return ("cancel", None, None)

    user32 = ctypes.windll.user32
    ctrl_down = bool(user32.GetAsyncKeyState(VK_CONTROL) & 0x8000)
    alt_down = bool(user32.GetAsyncKeyState(VK_MENU) & 0x8000)
    shift_down = bool(user32.GetAsyncKeyState(VK_SHIFT) & 0x8000)

    mods: List[str] = []
    if ctrl_down:
        mods.append("Ctrl")
    if alt_down:
        mods.append("Alt")
    if shift_down:
        mods.append("Shift")

    if vk in _MODIFIER_ONLY_VKS:
        preview = "+".join(mods) + "+..." if mods else "Nhấn tổ hợp phím..."
        return ("modifier_wait", preview, None)

    key_name = VK_TO_NAME.get(vk)
    if key_name is None:
        return ("invalid", None, "Phím này chưa được hỗ trợ làm phím tắt toàn cục.")

    if not mods and vk not in _SOLO_ALLOWED_VKS:
        return (
            "invalid",
            None,
            f"Phím '{key_name}' cần kết hợp với Ctrl, Alt hoặc Shift (hoặc dùng phím F1–F12) để không khóa phím trong game.",
        )

    combo = "+".join(mods + [key_name])
    return ("ok", combo, None)


def is_mouse_acceleration_enabled() -> bool:
    """Kiểm tra xem tính năng 'Enhance Pointer Precision' (Gia tốc chuột Windows) có đang bật không."""
    try:
        mouse_params = (ctypes.c_int * 3)()
        ok = ctypes.windll.user32.SystemParametersInfoW(
            SPI_GETMOUSE, 0, ctypes.byref(mouse_params), 0
        )
        if ok:
            return bool(mouse_params[2] != 0)
    except Exception as exc:
        logger.debug("Không thể đọc trạng thái gia tốc chuột: %s", exc)
    return False


def disable_mouse_acceleration() -> bool:
    """Tắt gia tốc chuột 'Enhance Pointer Precision' theo yêu cầu của người dùng."""
    try:
        mouse_params = (ctypes.c_int * 3)()
        if not ctypes.windll.user32.SystemParametersInfoW(
            SPI_GETMOUSE, 0, ctypes.byref(mouse_params), 0
        ):
            return False
        mouse_params[2] = 0
        return bool(
            ctypes.windll.user32.SystemParametersInfoW(
                SPI_SETMOUSE, 0, ctypes.byref(mouse_params), SPIF_SENDCHANGE
            )
        )
    except Exception as exc:
        logger.error("Không thể tắt gia tốc chuột: %s", exc)
        return False


class GlobalHotkeyManager:
    """
    Quản lý phím tắt toàn cục tùy chỉnh bằng Win32 RegisterHotKey trên luồng message-loop riêng.
    Hỗ trợ tương thích cả khởi tạo theo ID số (cũ) lẫn theo tên hành động + bản đồ phím động (mới).
    """

    def __init__(
        self,
        callbacks: Dict[int | str, Callable[[], None]],
        hotkey_map: Optional[Dict[str, str]] = None,
        enabled: bool = True,
    ) -> None:
        self._lock = threading.RLock()
        self._action_callbacks: Dict[str, Callable[[], None]] = {}
        for k, cb in callbacks.items():
            if isinstance(k, int) and k in ID_TO_ACTION:
                self._action_callbacks[ID_TO_ACTION[k]] = cb
            elif isinstance(k, str) and k in ACTION_TO_ID:
                self._action_callbacks[k] = cb

        self._hotkey_map: Dict[str, str] = dict(DEFAULT_HOTKEYS)
        if hotkey_map:
            for act, hk_str in hotkey_map.items():
                if act in ACTION_TO_ID and isinstance(hk_str, str):
                    norm = normalize_hotkey_string(hk_str)
                    if norm is not None:
                        self._hotkey_map[act] = norm

        self._enabled = bool(enabled)
        self._suspended_for_recording = False

        self._thread: Optional[threading.Thread] = None
        self._thread_id: Optional[int] = None
        self._running = False
        self._ready_evt = threading.Event()
        self._reload_done_evt = threading.Event()

        self._registered_ids: List[int] = []
        self._statuses: Dict[str, Tuple[bool, str]] = {}

        self._user32 = ctypes.WinDLL("user32", use_last_error=True)
        self._kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)

    @property
    def registered_hotkey_ids(self) -> List[int]:
        with self._lock:
            return list(self._registered_ids)

    def get_statuses(self) -> Dict[str, Tuple[bool, str]]:
        """Trả về {action: (is_ok, status_text_vi)} để giao diện hiển thị xung đột rõ ràng."""
        with self._lock:
            return dict(self._statuses)

    def get_hotkey_map(self) -> Dict[str, str]:
        with self._lock:
            return dict(self._hotkey_map)

    def set_recording_mode(self, recording: bool) -> None:
        """Tạm ngưng kích hoạt lệnh trong lúc người dùng đang bấm phím để gán phím mới."""
        with self._lock:
            self._suspended_for_recording = bool(recording)

    def update_bindings(
        self, hotkey_map: Dict[str, str], enabled: bool = True
    ) -> Dict[str, Tuple[bool, str]]:
        """
        Cập nhật danh sách phím tắt mới ngay lập tức (Hot-Reload) không cần khởi động lại app.
        """
        with self._lock:
            self._enabled = bool(enabled)
            for act in ACTION_TO_ID:
                if act in hotkey_map:
                    norm = normalize_hotkey_string(hotkey_map[act])
                    if norm is not None:
                        self._hotkey_map[act] = norm
            tid = self._thread_id
            alive = bool(self._running and self._thread and self._thread.is_alive())

        if alive and tid is not None:
            self._reload_done_evt.clear()
            try:
                self._user32.PostThreadMessageW(
                    wintypes.DWORD(tid), WM_RELOAD_HOTKEYS, 0, 0
                )
                self._reload_done_evt.wait(timeout=1.5)
            except Exception as exc:
                logger.debug("Lỗi gửi tín hiệu nạp lại phím tắt: %s", exc)
        return self.get_statuses()

    def start(self) -> None:
        if self._running and self._thread and self._thread.is_alive():
            return
        self._running = True
        self._ready_evt.clear()
        self._thread = threading.Thread(
            target=self._loop,
            name="GamePlusPlus_HotkeyThread",
            daemon=True,
        )
        self._thread.start()
        self._ready_evt.wait(timeout=1.5)

    def stop(self) -> None:
        self._running = False
        tid = self._thread_id
        if tid is not None:
            try:
                self._user32.PostThreadMessageW(wintypes.DWORD(tid), WM_QUIT, 0, 0)
            except Exception:
                pass
        if (
            self._thread
            and self._thread.is_alive()
            and self._thread is not threading.current_thread()
        ):
            self._thread.join(timeout=1.5)
        self._thread = None
        self._thread_id = None

    def _apply_registrations_on_worker_thread(self) -> None:
        """Hủy đăng ký cũ và đăng ký lại bảng phím mới ngay trên luồng sở hữu message queue."""
        with self._lock:
            old_ids = list(self._registered_ids)
            self._registered_ids.clear()
            enabled = self._enabled
            hk_map = dict(self._hotkey_map)
            cbs = dict(self._action_callbacks)

        for hk_id in old_ids:
            try:
                self._user32.UnregisterHotKey(None, hk_id)
            except Exception:
                pass

        new_statuses: Dict[str, Tuple[bool, str]] = {}
        new_reg_ids: List[int] = []
        seen_combos: Dict[str, str] = {}

        if not enabled:
            for act in ACTION_TO_ID:
                new_statuses[act] = (False, "Đã tắt toàn cục")
            with self._lock:
                self._statuses = new_statuses
            return

        for act, hk_id in ACTION_TO_ID.items():
            if act not in cbs:
                continue
            hk_str = hk_map.get(act, "").strip()
            if not hk_str:
                new_statuses[act] = (True, "Không gán phím")
                continue

            parsed = parse_hotkey_string(hk_str)
            if parsed is None:
                new_statuses[act] = (False, "Tổ hợp không hợp lệ")
                continue

            modifiers, vk, canon = parsed
            if canon in seen_combos:
                new_statuses[act] = (False, f"Trùng nội bộ ({canon})")
                continue
            seen_combos[canon] = act

            if bool(self._user32.RegisterHotKey(None, hk_id, modifiers, vk)):
                new_reg_ids.append(hk_id)
                new_statuses[act] = (True, "Đang hoạt động")
            else:
                new_statuses[act] = (False, "Trùng với ứng dụng khác (VD: NVIDIA/Discord)")

        with self._lock:
            self._registered_ids = new_reg_ids
            self._statuses = new_statuses

    def _loop(self) -> None:
        self._thread_id = int(self._kernel32.GetCurrentThreadId())
        # Đảm bảo luồng đã tạo Win32 message queue trước khi PostThreadMessageW
        msg = wintypes.MSG()
        self._user32.PeekMessageW(ctypes.byref(msg), None, 0, 0, 0)

        self._apply_registrations_on_worker_thread()
        self._ready_evt.set()

        try:
            while self._running:
                ret = self._user32.GetMessageW(ctypes.byref(msg), None, 0, 0)
                if ret <= 0:
                    break
                if msg.message == WM_RELOAD_HOTKEYS:
                    self._apply_registrations_on_worker_thread()
                    self._reload_done_evt.set()
                elif msg.message == WM_HOTKEY:
                    with self._lock:
                        if self._suspended_for_recording:
                            continue
                        hk_id = int(msg.wParam)
                        act = ID_TO_ACTION.get(hk_id)
                        cb = self._action_callbacks.get(act) if act else None
                    if cb is not None:
                        try:
                            cb()
                        except Exception as exc:
                            logger.error("Lỗi thực thi callback phím tắt %s: %s", act, exc)
        finally:
            with self._lock:
                ids_to_free = list(self._registered_ids)
                self._registered_ids.clear()
            for hk_id in ids_to_free:
                try:
                    self._user32.UnregisterHotKey(None, hk_id)
                except Exception:
                    pass
