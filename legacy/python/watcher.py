"""
watcher.py
Bộ quản lý cấu hình thế hệ mới (Per-Game Profiles), Registry khởi động và luồng theo dõi cửa sổ
chạy ngầm mỗi 400ms cho Game++ (< 0.1% CPU).

TUÂN THỦ AN TOÀN CHỐNG GIAN LẬN (ANTI-CHEAT SAFE):
- Chỉ sử dụng win32gui.GetForegroundWindow(), win32process.GetWindowThreadProcessId()
  và psutil.Process(pid).name() ở chế độ chỉ đọc (read-only OS metadata).
- Tuyệt đối KHÔNG gọi OpenProcess đọc/ghi bộ nhớ tiến trình game.
"""

from __future__ import annotations

import copy
import json
import logging
import os
from pathlib import Path
import sys
import threading
from typing import Any, Callable, Dict, List, Optional, Tuple
import winreg

import psutil
import pywintypes
import win32gui
import win32process

from color_matrix import (
    BRIGHTNESS_DEFAULT,
    BRIGHTNESS_MAX,
    BRIGHTNESS_MIN,
    BRIGHTNESS_NEUTRAL,
    CONTRAST_DEFAULT,
    CONTRAST_MAX,
    CONTRAST_MIN,
    CONTRAST_NEUTRAL,
    SATURATION_DEFAULT,
    SATURATION_MAX,
    SATURATION_MIN,
    SATURATION_NEUTRAL,
    WARMTH_MAX,
    WARMTH_MIN,
    WARMTH_NEUTRAL,
    ColorMatrixController,
    clamp,
)
from hud_overlay import DEFAULT_HUD_ITEMS, VALID_HUD_POSITIONS
from i18n import SUPPORTED_LANGUAGES
from optimizer import DEFAULT_HOTKEYS, normalize_hotkey_string
from updater import APP_VERSION, DEFAULT_GITHUB_REPO

logger = logging.getLogger(__name__)

APP_NAME = "GamePlusPlus"
DISPLAY_NAME = "Game++"
LEGACY_APP_NAME = "GameColorFilter"
RUN_REGISTRY_PATH = r"Software\Microsoft\Windows\CurrentVersion\Run"

VALID_THEMES = ("cyber_dark", "valorant_crimson", "discord_dark", "arctic_light")
_LEGACY_THEME_MAP = {
    "midnight_oled": "cyber_dark",
    "discord_light": "arctic_light",
}
VALID_HUD_MODES = ("always", "in_game", "off")

DEFAULT_CONFIG: Dict[str, Any] = {
    "app_name": DISPLAY_NAME,
    "version": APP_VERSION,
    "author": "NgNamm",
    "language": "vi",
    "theme": "cyber_dark",
    "saturation": SATURATION_DEFAULT,
    "contrast": CONTRAST_DEFAULT,
    "brightness": BRIGHTNESS_DEFAULT,
    "whitelist": ["VALORANT-Win64-Shipping.exe"],
    "profiles": {
        "VALORANT-Win64-Shipping.exe": {
            "use_custom": False,
            "saturation": 1.70,
            "contrast": 1.06,
            "brightness": 0.02,
        }
    },
    "night_warmth_enabled": False,
    "night_warmth": 0.35,
    "hud_mode": "always",
    "hud_position": "top_center",
    "hud_opacity": 0.92,
    "hud_items": copy.deepcopy(DEFAULT_HUD_ITEMS),
    "screenshot_watermark": True,
    "screenshot_clipboard": True,
    "thermal_alert_enabled": True,
    "gpu_temp_limit_c": 85.0,
    "cpu_temp_limit_c": 92.0,
    "hotkeys_enabled": True,
    "hotkeys": copy.deepcopy(DEFAULT_HOTKEYS),
    "auto_check_updates": True,
    "github_repo": DEFAULT_GITHUB_REPO,
    "start_with_windows": False,
    "poll_interval_ms": 400,
}

# Bỏ qua các tiến trình hệ thống Windows khi liệt kê cửa sổ đang mở cho người dùng chọn nhanh
_SYSTEM_EXCLUDED_EXES = {
    "explorer.exe",
    "searchhost.exe",
    "startmenuexperiencehost.exe",
    "shellexperiencehost.exe",
    "applicationframehost.exe",
    "textinputhost.exe",
    "systemsettings.exe",
    "taskmgr.exe",
    "lockapp.exe",
    "widgets.exe",
    "dwm.exe",
    "csrss.exe",
    "python.exe",
    "pythonw.exe",
    "game++.exe",
    "gameplusplus.exe",
    "gamecolorfilter.exe",
}


def get_app_dir() -> Path:
    """Trả về thư mục gốc chứa ứng dụng (chuẩn xác cho cả script Python và PyInstaller .exe)."""
    if getattr(sys, "frozen", False):
        return Path(sys.executable).resolve().parent
    return Path(__file__).resolve().parent


def normalize_exe_name(name: str) -> str:
    """Chuẩn hóa tên file thực thi (.exe)."""
    cleaned = os.path.basename(name.strip().strip('"').strip("'"))
    if not cleaned:
        return ""
    if not cleaned.lower().endswith(".exe"):
        cleaned = f"{cleaned}.exe"
    return cleaned


class StartupRegistryManager:
    """Quản lý tự khởi động cùng Windows qua HKCU\\...\\CurrentVersion\\Run cho Game++."""

    @staticmethod
    def build_startup_command(entry_script: Optional[Path] = None) -> str:
        if getattr(sys, "frozen", False):
            exe_path = Path(sys.executable).resolve()
            return f'"{exe_path}"'

        python_exe = Path(sys.executable).resolve()
        pythonw_exe = python_exe.with_name("pythonw.exe")
        runner = pythonw_exe if pythonw_exe.exists() else python_exe

        target_script = (entry_script or (get_app_dir() / "main.py")).resolve()
        return f'"{runner}" "{target_script}"'

    @classmethod
    def is_enabled(cls) -> bool:
        try:
            with winreg.OpenKey(
                winreg.HKEY_CURRENT_USER,
                RUN_REGISTRY_PATH,
                0,
                winreg.KEY_READ,
            ) as key:
                val, _ = winreg.QueryValueEx(key, APP_NAME)
                return bool(isinstance(val, str) and val.strip())
        except FileNotFoundError:
            return False
        except OSError as exc:
            logger.warning("Không thể đọc khóa Registry khởi động: %s", exc)
            return False

    @classmethod
    def set_enabled(cls, enabled: bool, entry_script: Optional[Path] = None) -> bool:
        try:
            with winreg.OpenKey(
                winreg.HKEY_CURRENT_USER,
                RUN_REGISTRY_PATH,
                0,
                winreg.KEY_SET_VALUE,
            ) as key:
                # Dọn dẹp khóa tên cũ nếu có từ phiên bản trước
                try:
                    winreg.DeleteValue(key, LEGACY_APP_NAME)
                except FileNotFoundError:
                    pass

                if enabled:
                    cmd = cls.build_startup_command(entry_script)
                    winreg.SetValueEx(key, APP_NAME, 0, winreg.REG_SZ, cmd)
                else:
                    try:
                        winreg.DeleteValue(key, APP_NAME)
                    except FileNotFoundError:
                        pass
            return True
        except OSError as exc:
            logger.error("Không thể cập nhật khóa Registry khởi động: %s", exc)
            return False


class ConfigManager:
    """
    Quản lý config.json an toàn đa luồng, hỗ trợ Per-Game Profiles, Theme Discord,
    HUD Top-Center, Night Warmth và tự động nâng cấp cấu hình từ phiên bản cũ.
    """

    def __init__(self, config_path: Optional[Path] = None) -> None:
        self._lock = threading.RLock()
        self.path: Path = (config_path or (get_app_dir() / "config.json")).resolve()
        self._data: Dict[str, Any] = copy.deepcopy(DEFAULT_CONFIG)
        self.load()

    @staticmethod
    def _sanitize(raw: Any) -> Tuple[Dict[str, Any], bool]:
        if not isinstance(raw, dict):
            return copy.deepcopy(DEFAULT_CONFIG), True

        repaired = False
        clean: Dict[str, Any] = {
            "app_name": DISPLAY_NAME,
            "version": APP_VERSION,
            "author": "NgNamm",
        }

        lang = raw.get("language", "vi")
        if lang not in SUPPORTED_LANGUAGES:
            lang = "vi"
            repaired = True
        clean["language"] = lang

        def _parse_float(key: str, default: float, low: float, high: float) -> float:
            nonlocal repaired
            if key not in raw:
                repaired = True
                return default
            try:
                val = float(raw[key])
                clamped = round(clamp(val, low, high), 4)
                if clamped != round(val, 4):
                    repaired = True
                return clamped
            except (TypeError, ValueError):
                repaired = True
                return default

        def _parse_bool(key: str, default: bool) -> bool:
            nonlocal repaired
            val = raw.get(key)
            if isinstance(val, bool):
                return val
            repaired = True
            return default

        theme = raw.get("theme", "cyber_dark")
        if isinstance(theme, str) and theme in _LEGACY_THEME_MAP:
            theme = _LEGACY_THEME_MAP[theme]
            repaired = True
        if theme not in VALID_THEMES:
            theme = "cyber_dark"
            repaired = True
        clean["theme"] = theme

        clean["saturation"] = _parse_float(
            "saturation", SATURATION_DEFAULT, SATURATION_MIN, SATURATION_MAX
        )
        clean["contrast"] = _parse_float(
            "contrast", CONTRAST_DEFAULT, CONTRAST_MIN, CONTRAST_MAX
        )
        clean["brightness"] = _parse_float(
            "brightness", BRIGHTNESS_DEFAULT, BRIGHTNESS_MIN, BRIGHTNESS_MAX
        )

        # Whitelist
        raw_wl = raw.get("whitelist")
        if not isinstance(raw_wl, list):
            clean["whitelist"] = list(DEFAULT_CONFIG["whitelist"])
            repaired = True
        else:
            seen_lower = set()
            sanitized_wl: List[str] = []
            for item in raw_wl:
                if not isinstance(item, str):
                    repaired = True
                    continue
                norm = normalize_exe_name(item)
                if not norm:
                    repaired = True
                    continue
                low_key = norm.lower()
                if low_key not in seen_lower:
                    seen_lower.add(low_key)
                    sanitized_wl.append(norm)
            clean["whitelist"] = sanitized_wl

        # Per-Game Profiles
        raw_profiles = raw.get("profiles")
        clean_profiles: Dict[str, Dict[str, Any]] = {}
        if isinstance(raw_profiles, dict):
            for k, p_val in raw_profiles.items():
                norm_k = normalize_exe_name(str(k))
                if not norm_k or not isinstance(p_val, dict):
                    continue
                try:
                    p_sat = round(
                        clamp(
                            float(p_val.get("saturation", clean["saturation"])),
                            SATURATION_MIN,
                            SATURATION_MAX,
                        ),
                        4,
                    )
                    p_con = round(
                        clamp(
                            float(p_val.get("contrast", clean["contrast"])),
                            CONTRAST_MIN,
                            CONTRAST_MAX,
                        ),
                        4,
                    )
                    p_bri = round(
                        clamp(
                            float(p_val.get("brightness", clean["brightness"])),
                            BRIGHTNESS_MIN,
                            BRIGHTNESS_MAX,
                        ),
                        4,
                    )
                except (TypeError, ValueError):
                    p_sat, p_con, p_bri = (
                        clean["saturation"],
                        clean["contrast"],
                        clean["brightness"],
                    )
                clean_profiles[norm_k] = {
                    "use_custom": bool(p_val.get("use_custom", False)),
                    "saturation": p_sat,
                    "contrast": p_con,
                    "brightness": p_bri,
                }
        else:
            repaired = True

        # Đảm bảo mọi game trong whitelist đều có sẵn mục profile tương ứng
        existing_prof_lower = {pk.lower(): pk for pk in clean_profiles}
        for exe in clean["whitelist"]:
            if exe.lower() not in existing_prof_lower:
                clean_profiles[exe] = {
                    "use_custom": False,
                    "saturation": clean["saturation"],
                    "contrast": clean["contrast"],
                    "brightness": clean["brightness"],
                }
        clean["profiles"] = clean_profiles

        # Night Warmth
        clean["night_warmth_enabled"] = _parse_bool("night_warmth_enabled", False)
        clean["night_warmth"] = _parse_float("night_warmth", 0.35, WARMTH_MIN, WARMTH_MAX)

        # HUD, Screenshot & Telemetry Alerts
        hud_mode = raw.get("hud_mode", "always")
        if hud_mode not in VALID_HUD_MODES:
            hud_mode = "always"
            repaired = True
        clean["hud_mode"] = hud_mode

        hud_pos = raw.get("hud_position", "top_center")
        if hud_pos not in VALID_HUD_POSITIONS:
            hud_pos = "top_center"
            repaired = True
        clean["hud_position"] = hud_pos

        clean["hud_opacity"] = _parse_float("hud_opacity", 0.92, 0.40, 1.0)

        raw_hud_items = raw.get("hud_items")
        clean_hud_items: Dict[str, bool] = copy.deepcopy(DEFAULT_HUD_ITEMS)
        if isinstance(raw_hud_items, dict):
            for ik, default_iv in DEFAULT_HUD_ITEMS.items():
                val_i = raw_hud_items.get(ik)
                if isinstance(val_i, bool):
                    clean_hud_items[ik] = val_i
                else:
                    clean_hud_items[ik] = default_iv
                    repaired = True
        else:
            repaired = True
        clean["hud_items"] = clean_hud_items

        clean["screenshot_watermark"] = _parse_bool("screenshot_watermark", True)
        clean["screenshot_clipboard"] = _parse_bool("screenshot_clipboard", True)
        clean["thermal_alert_enabled"] = _parse_bool("thermal_alert_enabled", True)
        clean["gpu_temp_limit_c"] = _parse_float("gpu_temp_limit_c", 85.0, 60.0, 105.0)
        clean["cpu_temp_limit_c"] = _parse_float("cpu_temp_limit_c", 92.0, 60.0, 110.0)

        # Hotkeys & Startup
        clean["hotkeys_enabled"] = _parse_bool("hotkeys_enabled", True)
        raw_hks = raw.get("hotkeys")
        clean_hks: Dict[str, str] = copy.deepcopy(DEFAULT_HOTKEYS)
        if isinstance(raw_hks, dict):
            for act_k, default_hk in DEFAULT_HOTKEYS.items():
                if act_k in raw_hks and isinstance(raw_hks[act_k], str):
                    norm_hk = normalize_hotkey_string(raw_hks[act_k])
                    if norm_hk is not None:
                        clean_hks[act_k] = norm_hk
                    else:
                        clean_hks[act_k] = default_hk
                        repaired = True
        else:
            repaired = True
        clean["hotkeys"] = clean_hks

        clean["auto_check_updates"] = _parse_bool("auto_check_updates", True)
        raw_repo = raw.get("github_repo", DEFAULT_GITHUB_REPO)
        if isinstance(raw_repo, str) and "/" in raw_repo.strip():
            clean["github_repo"] = raw_repo.strip().strip("/")
        else:
            clean["github_repo"] = DEFAULT_GITHUB_REPO
            repaired = True

        clean["start_with_windows"] = _parse_bool("start_with_windows", False)

        try:
            poll_ms = int(raw.get("poll_interval_ms", 400))
            if poll_ms < 100 or poll_ms > 5000:
                poll_ms = int(clamp(poll_ms, 100, 5000))
                repaired = True
            clean["poll_interval_ms"] = poll_ms
        except (TypeError, ValueError):
            clean["poll_interval_ms"] = 400
            repaired = True

        return clean, repaired

    def load(self) -> Dict[str, Any]:
        with self._lock:
            if not self.path.exists():
                self._data = copy.deepcopy(DEFAULT_CONFIG)
                self.save()
                return copy.deepcopy(self._data)

            try:
                raw_text = self.path.read_text(encoding="utf-8")
                raw_json = json.loads(raw_text)
                clean, needed_repair = self._sanitize(raw_json)
                self._data = clean
                if needed_repair:
                    self.save()
            except (OSError, json.JSONDecodeError) as exc:
                logger.warning("config.json bị lỗi (%s). Đang khôi phục mặc định.", exc)
                self._data = copy.deepcopy(DEFAULT_CONFIG)
                self.save()

            return copy.deepcopy(self._data)

    def save(self) -> bool:
        with self._lock:
            try:
                self.path.parent.mkdir(parents=True, exist_ok=True)
                tmp_path = self.path.with_suffix(".json.tmp")
                tmp_path.write_text(
                    json.dumps(self._data, indent=2, ensure_ascii=False) + "\n",
                    encoding="utf-8",
                )
                os.replace(tmp_path, self.path)
                return True
            except OSError as exc:
                logger.error("Không thể lưu config.json: %s", exc)
                return False

    def get_snapshot(self) -> Dict[str, Any]:
        with self._lock:
            return copy.deepcopy(self._data)

    def update_fields(self, save_now: bool = True, **kwargs: Any) -> None:
        with self._lock:
            for k, v in kwargs.items():
                self._data[k] = v
            if save_now:
                self.save()

    def get_filter_params(self, exe_name: Optional[str] = None) -> Tuple[float, float, float]:
        """
        Lấy bộ 3 thông số (saturation, contrast, brightness).
        Nếu truyền exe_name và game đó bật 'use_custom', trả về thông số riêng của game đó;
        ngược lại trả về thông số mặc định chung.
        """
        with self._lock:
            if exe_name:
                target_low = exe_name.lower()
                for pk, pdata in self._data.get("profiles", {}).items():
                    if pk.lower() == target_low and pdata.get("use_custom", False):
                        return (
                            float(pdata["saturation"]),
                            float(pdata["contrast"]),
                            float(pdata["brightness"]),
                        )
            return (
                float(self._data["saturation"]),
                float(self._data["contrast"]),
                float(self._data["brightness"]),
            )

    def set_filter_params(
        self, saturation: float, contrast: float, brightness: float, save_now: bool = True
    ) -> None:
        with self._lock:
            self._data["saturation"] = round(
                clamp(saturation, SATURATION_MIN, SATURATION_MAX), 4
            )
            self._data["contrast"] = round(
                clamp(contrast, CONTRAST_MIN, CONTRAST_MAX), 4
            )
            self._data["brightness"] = round(
                clamp(brightness, BRIGHTNESS_MIN, BRIGHTNESS_MAX), 4
            )
            if save_now:
                self.save()

    def get_game_profile(self, exe_name: str) -> Dict[str, Any]:
        norm = normalize_exe_name(exe_name)
        with self._lock:
            for pk, pdata in self._data.get("profiles", {}).items():
                if pk.lower() == norm.lower():
                    return copy.deepcopy(pdata)
            return {
                "use_custom": False,
                "saturation": float(self._data["saturation"]),
                "contrast": float(self._data["contrast"]),
                "brightness": float(self._data["brightness"]),
            }

    def set_game_profile(
        self,
        exe_name: str,
        use_custom: bool,
        saturation: float,
        contrast: float,
        brightness: float,
        save_now: bool = True,
    ) -> None:
        norm = normalize_exe_name(exe_name)
        if not norm:
            return
        with self._lock:
            target_key = norm
            for pk in list(self._data["profiles"].keys()):
                if pk.lower() == norm.lower():
                    target_key = pk
                    break
            self._data["profiles"][target_key] = {
                "use_custom": bool(use_custom),
                "saturation": round(clamp(saturation, SATURATION_MIN, SATURATION_MAX), 4),
                "contrast": round(clamp(contrast, CONTRAST_MIN, CONTRAST_MAX), 4),
                "brightness": round(clamp(brightness, BRIGHTNESS_MIN, BRIGHTNESS_MAX), 4),
            }
            if save_now:
                self.save()

    def get_whitelist(self) -> List[str]:
        with self._lock:
            return list(self._data["whitelist"])

    def add_to_whitelist(self, exe_name: str) -> Tuple[bool, str]:
        norm = normalize_exe_name(exe_name)
        if not norm:
            return False, ""
        with self._lock:
            existing_lower = {item.lower() for item in self._data["whitelist"]}
            if norm.lower() in existing_lower:
                return False, norm
            self._data["whitelist"].append(norm)
            if norm.lower() not in {k.lower() for k in self._data["profiles"]}:
                self._data["profiles"][norm] = {
                    "use_custom": False,
                    "saturation": float(self._data["saturation"]),
                    "contrast": float(self._data["contrast"]),
                    "brightness": float(self._data["brightness"]),
                }
            self.save()
            return True, norm

    def remove_from_whitelist(self, exe_name: str) -> bool:
        target = exe_name.strip().lower()
        with self._lock:
            before = len(self._data["whitelist"])
            self._data["whitelist"] = [
                item for item in self._data["whitelist"] if item.lower() != target
            ]
            if len(self._data["whitelist"]) != before:
                self.save()
                return True
            return False

    def set_start_with_windows(self, enabled: bool) -> None:
        with self._lock:
            self._data["start_with_windows"] = bool(enabled)
            self.save()


def get_foreground_process_info() -> Tuple[Optional[str], Optional[int]]:
    """
    Trả về (exe_name, pid) của cửa sổ đang active trên màn hình ở chế độ CHỈ ĐỌC.
    Chỉ sử dụng win32gui.GetForegroundWindow(), win32process.GetWindowThreadProcessId()
    và psutil.Process(pid).name().
    """
    try:
        hwnd = win32gui.GetForegroundWindow()
        if not hwnd:
            return (None, None)

        _, pid = win32process.GetWindowThreadProcessId(hwnd)
        if not pid or pid <= 0:
            return (None, None)

        return (psutil.Process(pid).name(), int(pid))
    except (
        psutil.NoSuchProcess,
        psutil.AccessDenied,
        psutil.ZombieProcess,
        pywintypes.error,
        OSError,
        ValueError,
    ):
        return (None, None)


def get_foreground_process_name() -> Optional[str]:
    """Hàm tương thích gọn chỉ trả về tên tiến trình .exe đang focus."""
    exe_name, _ = get_foreground_process_info()
    return exe_name


def list_running_window_processes() -> List[Tuple[str, str]]:
    """
    Liệt kê các tiến trình đang có cửa sổ hiển thị trên màn hình [(exe_name, window_title), ...]
    bằng API chỉ đọc để người dùng chọn thêm game chỉ bằng 1 cú click.
    """
    found: Dict[str, Tuple[str, str]] = {}

    def _enum_cb(hwnd: int, _extra: object) -> bool:
        try:
            if not win32gui.IsWindowVisible(hwnd):
                return True
            title = win32gui.GetWindowText(hwnd).strip()
            if not title:
                return True
            _, pid = win32process.GetWindowThreadProcessId(hwnd)
            if not pid or pid <= 0:
                return True
            exe = psutil.Process(pid).name()
            if not exe or exe.lower() in _SYSTEM_EXCLUDED_EXES:
                return True
            low = exe.lower()
            if low not in found:
                short_title = title if len(title) <= 42 else f"{title[:39]}..."
                found[low] = (exe, short_title)
        except Exception:
            pass
        return True

    try:
        win32gui.EnumWindows(_enum_cb, None)
    except Exception:
        pass

    return sorted(found.values(), key=lambda item: item[0].lower())


class WindowWatcher:
    """
    Bộ điều phối chạy ngầm mỗi 400ms của Game++:
    - Nhận diện cửa sổ game trong Whitelist -> áp dụng Per-Game Profile (ngắt lọc vàng Night Warmth).
    - Tự động kích hoạt Power Plan & Max Refresh Rate (Hz) khi vào game nếu được bật.
    - Alt+Tab ra ngoài hoặc đóng game -> khôi phục tức thì về màu gốc (hoặc Night Warmth dịu mắt)
      và trả lại Power Plan / Refresh Rate ban đầu.
    """

    def __init__(
        self,
        config_manager: ConfigManager,
        color_controller: ColorMatrixController,
        on_state_change: Optional[Callable[[bool, str, Optional[str]], None]] = None,
    ) -> None:
        self._config = config_manager
        self._color = color_controller
        self._on_state_change = on_state_change

        self._lock = threading.RLock()
        self._wake_event = threading.Event()
        self._thread: Optional[threading.Thread] = None
        self._running = False

        self._paused = False
        self._force_enabled = False
        self._live_preview_active = False
        self._live_preview_params: Tuple[float, float, float, float] = (
            SATURATION_DEFAULT,
            CONTRAST_DEFAULT,
            BRIGHTNESS_DEFAULT,
            WARMTH_NEUTRAL,
        )

        self._last_foreground_exe: Optional[str] = None
        self._last_foreground_pid: Optional[int] = None
        self._in_whitelisted_game = False
        self._last_active_flag: Optional[bool] = None
        self._last_status_reason: str = "Mặc định"
        self._last_active_game: Optional[str] = None

    @property
    def is_paused(self) -> bool:
        with self._lock:
            return self._paused

    @property
    def is_force_enabled(self) -> bool:
        with self._lock:
            return self._force_enabled

    @property
    def is_live_preview_active(self) -> bool:
        with self._lock:
            return self._live_preview_active

    @property
    def is_in_game(self) -> bool:
        with self._lock:
            return self._in_whitelisted_game

    @property
    def last_foreground_exe(self) -> Optional[str]:
        with self._lock:
            return self._last_foreground_exe

    @property
    def last_foreground_pid(self) -> Optional[int]:
        with self._lock:
            return self._last_foreground_pid

    @property
    def status_reason(self) -> str:
        with self._lock:
            return self._last_status_reason

    def start(self) -> None:
        with self._lock:
            if self._running and self._thread and self._thread.is_alive():
                return
            self._running = True
            self._wake_event.clear()
            self._thread = threading.Thread(
                target=self._run_loop,
                name="GamePlusPlus_WindowWatcher",
                daemon=True,
            )
            self._thread.start()

    def stop(self) -> None:
        with self._lock:
            self._running = False
            self._live_preview_active = False
            self._force_enabled = False
            self._wake_event.set()
            thread_to_join = self._thread
            self._thread = None

        if (
            thread_to_join
            and thread_to_join.is_alive()
            and thread_to_join is not threading.current_thread()
        ):
            thread_to_join.join(timeout=2.0)

        self._color.reset_to_default()

    def toggle_force(self) -> bool:
        with self._lock:
            self._force_enabled = not self._force_enabled
            new_state = self._force_enabled
        self.evaluate_now()
        return new_state

    def set_force(self, enabled: bool) -> None:
        with self._lock:
            self._force_enabled = bool(enabled)
        self.evaluate_now()

    def toggle_pause(self) -> bool:
        with self._lock:
            self._paused = not self._paused
            new_state = self._paused
        self.evaluate_now()
        return new_state

    def set_pause(self, paused: bool) -> None:
        with self._lock:
            self._paused = bool(paused)
        self.evaluate_now()

    def nudge_saturation(self, delta: float) -> float:
        """Tăng/giảm nhanh Độ bão hòa màu bằng phím tắt toàn cục (Ctrl+Alt+Up/Down)."""
        fg_exe = self.last_foreground_exe
        wl_lower = {w.lower() for w in self._config.get_whitelist()}
        if fg_exe and fg_exe.lower() in wl_lower:
            prof = self._config.get_game_profile(fg_exe)
            if prof.get("use_custom", False):
                new_sat = round(
                    clamp(float(prof["saturation"]) + delta, SATURATION_MIN, SATURATION_MAX), 2
                )
                self._config.set_game_profile(
                    fg_exe,
                    True,
                    new_sat,
                    float(prof["contrast"]),
                    float(prof["brightness"]),
                )
                self.evaluate_now()
                return new_sat

        sat, con, bri = self._config.get_filter_params()
        new_sat = round(clamp(sat + delta, SATURATION_MIN, SATURATION_MAX), 2)
        self._config.set_filter_params(new_sat, con, bri)
        self.evaluate_now()
        return new_sat

    def update_live_preview(
        self,
        saturation: float,
        contrast: float,
        brightness: float,
        warmth: float = WARMTH_NEUTRAL,
    ) -> None:
        with self._lock:
            self._live_preview_active = True
            self._live_preview_params = (
                float(saturation),
                float(contrast),
                float(brightness),
                float(warmth),
            )
        self.evaluate_now()

    def stop_live_preview(self) -> None:
        with self._lock:
            self._live_preview_active = False
        self.evaluate_now()

    def evaluate_now(self) -> None:
        self._evaluate_step()
        self._wake_event.set()

    def _evaluate_step(self) -> None:
        fg_exe, fg_pid = get_foreground_process_info()
        snap_cfg = self._config.get_snapshot()

        callback_payload: Optional[Tuple[bool, str, Optional[str]]] = None
        active_game_for_boost: Optional[str] = None

        with self._lock:
            self._last_foreground_exe = fg_exe
            self._last_foreground_pid = fg_pid

            whitelist_lower = {w.lower(): w for w in snap_cfg.get("whitelist", [])}
            matched_game = (
                whitelist_lower.get(fg_exe.lower()) if fg_exe is not None else None
            )
            prev_in_game = self._in_whitelisted_game
            in_game = bool(matched_game is not None and not self._paused)
            self._in_whitelisted_game = in_game
            active_game_for_boost = matched_game if in_game else None

            if self._live_preview_active:
                sat, con, bri, warmth = self._live_preview_params
                should_filter = True
                reason = "Xem trước trực tiếp (Live Preview)"
            elif self._force_enabled:
                sat, con, bri = self._config.get_filter_params(matched_game)
                warmth = WARMTH_NEUTRAL
                should_filter = True
                reason = "Bật thủ công (Force Toggle)"
            elif in_game and matched_game is not None:
                sat, con, bri = self._config.get_filter_params(matched_game)
                warmth = WARMTH_NEUTRAL  # Tự ngắt lọc vàng để lên màu chuẩn thi đấu
                should_filter = True
                reason = f"Đang trong game ({matched_game})"
            else:
                sat, con, bri = (
                    SATURATION_NEUTRAL,
                    CONTRAST_NEUTRAL,
                    BRIGHTNESS_NEUTRAL,
                )
                if snap_cfg.get("night_warmth_enabled", False) and not self._paused:
                    warmth = float(snap_cfg.get("night_warmth", 0.35))
                    should_filter = False
                    reason = "Màn hình Desktop (Lọc ấm dịu mắt)"
                else:
                    warmth = WARMTH_NEUTRAL
                    should_filter = False
                    reason = (
                        "Đã tạm dừng tự động nhận diện"
                        if self._paused
                        else "Màn hình mặc định (Ngoài game)"
                    )

            entering_game = bool(in_game and not prev_in_game)
            self._color.apply_filter(sat, con, bri, warmth, force_refresh=entering_game)

            if (
                should_filter != self._last_active_flag
                or reason != self._last_status_reason
                or active_game_for_boost != self._last_active_game
            ):
                self._last_active_flag = should_filter
                self._last_status_reason = reason
                self._last_active_game = active_game_for_boost
                if self._on_state_change is not None:
                    callback_payload = (should_filter, reason, active_game_for_boost)

        if callback_payload is not None and self._on_state_change is not None:
            try:
                self._on_state_change(*callback_payload)
            except Exception as exc:
                logger.debug("Lỗi trong callback on_state_change: %s", exc)

    def _run_loop(self) -> None:
        try:
            while True:
                with self._lock:
                    if not self._running:
                        break
                    poll_ms = self._config.get_snapshot().get("poll_interval_ms", 400)

                try:
                    self._evaluate_step()
                except Exception as exc:
                    logger.exception("Lỗi không mong muốn trong chu kỳ watcher: %s", exc)

                self._wake_event.wait(timeout=max(0.1, float(poll_ms) / 1000.0))
                self._wake_event.clear()
        finally:
            try:
                self._color.reset_to_default()
            except Exception as exc:
                logger.error("Không thể reset trạng thái khi kết thúc watcher: %s", exc)
