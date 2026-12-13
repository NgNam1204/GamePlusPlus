"""
main.py
Điểm khởi chạy chính của hệ sinh thái Game++:
- Bật chế độ High-DPI sắc nét trên Windows 10/11.
- Chống chạy trùng lặp nhiều instance bằng Windows Named Mutex.
- Điều phối đồng bộ: ColorMatrixController (DWM 5x5), TelemetryEngine (FPS + CPU/GPU Temp),
  TopCenterGamingHUD, WindowWatcher (Per-Game Profiles), GlobalHotkeyManager (RegisterHotKey)
  và giao diện Discord CustomTkinter + System Tray.
- Đảm bảo khôi phục màu màn hình, Power Plan và tần số quét (Hz) trong mọi tình huống thoát app.
"""

from __future__ import annotations

import atexit
import ctypes
from ctypes import wintypes
import logging
import signal
import sys
import threading
from typing import Optional

from color_matrix import ColorMatrixController
from optimizer import (
    ACTION_SAT_DOWN,
    ACTION_SAT_UP,
    ACTION_SCREENSHOT,
    ACTION_TOGGLE_FILTER,
    ACTION_TOGGLE_HUD,
    DEFAULT_HOTKEYS,
    GlobalHotkeyManager,
)
from telemetry import TelemetryEngine
from tray_ui import TrayAndSettingsApp
from watcher import (
    DISPLAY_NAME,
    ConfigManager,
    StartupRegistryManager,
    WindowWatcher,
)

ERROR_ALREADY_EXISTS = 183
MB_OK = 0x00000000
MB_ICONINFORMATION = 0x00000040
MUTEX_NAME = "Local\\GamePlusPlus_SingleInstance_Mutex_v2"

logging.basicConfig(
    level=logging.WARNING,
    format="%(asctime)s [%(levelname)s] %(name)s: %(message)s",
)
logger = logging.getLogger(__name__)


def enable_windows_dpi_awareness() -> None:
    """Kích hoạt High-DPI để HUD và giao diện CustomTkinter sắc nét trên mọi độ phân giải."""
    try:
        ctypes.windll.shcore.SetProcessDpiAwareness(1)
    except Exception:
        try:
            ctypes.windll.user32.SetProcessDPIAware()
        except Exception:
            pass


class SingleInstanceMutex:
    """Quản lý Windows Named Mutex đảm bảo chỉ một tiến trình Game++ chạy tại một thời điểm."""

    def __init__(self, mutex_name: str = MUTEX_NAME) -> None:
        self._mutex_name = mutex_name
        self._handle: Optional[int] = None

        self._kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
        self._kernel32.CreateMutexW.argtypes = [
            wintypes.LPVOID,
            wintypes.BOOL,
            wintypes.LPCWSTR,
        ]
        self._kernel32.CreateMutexW.restype = wintypes.HANDLE

        self._kernel32.CloseHandle.argtypes = [wintypes.HANDLE]
        self._kernel32.CloseHandle.restype = wintypes.BOOL

    def acquire(self) -> bool:
        ctypes.set_last_error(0)
        handle = self._kernel32.CreateMutexW(None, False, self._mutex_name)
        err = ctypes.get_last_error()

        if not handle:
            logger.error("CreateMutexW thất bại (WinError=%s).", err)
            return False

        self._handle = handle
        if err == ERROR_ALREADY_EXISTS:
            self.release()
            return False
        return True

    def release(self) -> None:
        if self._handle:
            try:
                self._kernel32.CloseHandle(self._handle)
            except Exception:
                pass
            self._handle = None


def show_already_running_notice() -> None:
    try:
        user32 = ctypes.WinDLL("user32", use_last_error=True)
        user32.MessageBoxW.argtypes = [
            wintypes.HWND,
            wintypes.LPCWSTR,
            wintypes.LPCWSTR,
            wintypes.UINT,
        ]
        user32.MessageBoxW.restype = wintypes.INT
        user32.MessageBoxW(
            None,
            f"{DISPLAY_NAME} (By NgNamm) đã đang hoạt động dưới khay hệ thống (System Tray ở góc phải Taskbar).\n\n"
            "• Nhấp chuột vào biểu tượng Game++ ở khay hệ thống để mở Trung tâm điều khiển.\n"
            "• Alt + F10 : Ẩn/Hiện thanh HUD  |  Alt + F12 : Chụp màn hình Đúng Màu Đã Lọc.",
            f"{DISPLAY_NAME} · By NgNamm",
            MB_OK | MB_ICONINFORMATION,
        )
    except Exception:
        pass


def main() -> int:
    enable_windows_dpi_awareness()

    instance_guard = SingleInstanceMutex()
    if not instance_guard.acquire():
        show_already_running_notice()
        return 0

    color_controller = ColorMatrixController()

    cleanup_lock = threading.Lock()
    cleaned_up = False
    watcher_ref: Optional[WindowWatcher] = None
    telemetry_ref: Optional[TelemetryEngine] = None
    hotkeys_ref: Optional[GlobalHotkeyManager] = None
    app_ref: Optional[TrayAndSettingsApp] = None

    def safe_restore_and_cleanup() -> None:
        """Khôi phục bắt buộc màu gốc màn hình, Power Plan, tần số quét và tài nguyên OS."""
        nonlocal cleaned_up
        with cleanup_lock:
            if cleaned_up:
                return
            cleaned_up = True

        try:
            if hotkeys_ref is not None:
                hotkeys_ref.stop()
        except Exception:
            pass

        try:
            if watcher_ref is not None:
                watcher_ref.stop()
        except Exception as exc:
            logger.error("Lỗi dừng watcher lúc thoát: %s", exc)

        try:
            if telemetry_ref is not None:
                telemetry_ref.stop()
        except Exception as exc:
            logger.error("Lỗi dừng telemetry lúc thoát: %s", exc)

        try:
            color_controller.shutdown()
        finally:
            instance_guard.release()

    atexit.register(safe_restore_and_cleanup)

    def _handle_signal(_signum: int, _frame: object) -> None:
        if app_ref is not None:
            app_ref.request_exit()
        else:
            safe_restore_and_cleanup()
            sys.exit(0)

    for sig_name in ("SIGINT", "SIGTERM", "SIGBREAK"):
        sig = getattr(signal, sig_name, None)
        if sig is not None:
            try:
                signal.signal(sig, _handle_signal)
            except (ValueError, OSError):
                pass

    ctrl_handler_type = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.DWORD)

    def _console_ctrl_handler(_ctrl_type: int) -> bool:
        safe_restore_and_cleanup()
        return False

    c_ctrl_handler = ctrl_handler_type(_console_ctrl_handler)
    try:
        kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
        kernel32.SetConsoleCtrlHandler.argtypes = [ctrl_handler_type, wintypes.BOOL]
        kernel32.SetConsoleCtrlHandler.restype = wintypes.BOOL
        kernel32.SetConsoleCtrlHandler(c_ctrl_handler, True)
    except Exception:
        pass

    try:
        config_mgr = ConfigManager()
        cfg_snap = config_mgr.get_snapshot()
        if cfg_snap.get("start_with_windows", False):
            StartupRegistryManager.set_enabled(True)

        color_controller.initialize()

        watcher_ref = WindowWatcher(
            config_manager=config_mgr,
            color_controller=color_controller,
        )

        telemetry_ref = TelemetryEngine(
            target_pid_provider=lambda: watcher_ref.last_foreground_pid if watcher_ref else None
        )
        telemetry_ref.thermal_alert_enabled = bool(cfg_snap.get("thermal_alert_enabled", True))
        telemetry_ref.gpu_temp_limit_c = float(cfg_snap.get("gpu_temp_limit_c", 85.0))
        telemetry_ref.cpu_temp_limit_c = float(cfg_snap.get("cpu_temp_limit_c", 92.0))

        app_ref = TrayAndSettingsApp(
            config_manager=config_mgr,
            watcher=watcher_ref,
            telemetry=telemetry_ref,
            color_controller=color_controller,
            on_exit_cleanup=safe_restore_and_cleanup,
        )

        watcher_ref._on_state_change = app_ref.notify_watcher_state_changed
        telemetry_ref._on_snapshot = app_ref.notify_telemetry_snapshot

        hotkeys_ref = GlobalHotkeyManager(
            callbacks={
                ACTION_TOGGLE_FILTER: lambda: watcher_ref.toggle_force() if watcher_ref else None,
                ACTION_TOGGLE_HUD: app_ref.request_toggle_hud,
                ACTION_SCREENSHOT: app_ref.request_screenshot,
                ACTION_SAT_UP: lambda: (
                    watcher_ref.nudge_saturation(+0.05),
                    app_ref.notify_hotkey_saturation_changed(),
                )
                if watcher_ref
                else None,
                ACTION_SAT_DOWN: lambda: (
                    watcher_ref.nudge_saturation(-0.05),
                    app_ref.notify_hotkey_saturation_changed(),
                )
                if watcher_ref
                else None,
            },
            hotkey_map=cfg_snap.get("hotkeys", DEFAULT_HOTKEYS),
            enabled=bool(cfg_snap.get("hotkeys_enabled", True)),
        )
        hotkeys_ref.start()
        app_ref.set_hotkey_manager(hotkeys_ref)

        app_ref.run()
        return 0
    except KeyboardInterrupt:
        return 0
    finally:
        safe_restore_and_cleanup()


if __name__ == "__main__":
    sys.exit(main())
