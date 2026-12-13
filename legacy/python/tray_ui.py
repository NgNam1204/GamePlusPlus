"""
tray_ui.py
Trung tâm điều khiển thế hệ mới của Game++ (By NgNamm):
- Biểu tượng (App Icon) thiết kế mới phong cách Cyber Esports Shield + ký hiệu 'G++' phát sáng Neon,
  tự động xuất kèm file game_plus_plus.ico đa độ phân giải.
- Giao diện chuẩn Gaming Control Center hiện đại (CustomTkinter) với 4 chủ đề:
  1. Cyber Neon (Đen Obsidian + Xanh Điện Tử #00D4FF — Mặc định)
  2. Valorant Tactical (Đen Ám Khói + Đỏ Chiến Thuật #FF4655)
  3. Discord Nitro Dark (#1E1F22 / #313338 + Blurple #5865F2)
  4. Arctic Gaming Light (Trắng Bạc Tinh Tế + Indigo #4F46E5)
- Tích hợp:
  • Studio Tùy biến HUD (chọn 6 vị trí trên màn hình + bật/tắt từng thông số hiển thị).
  • Chụp Ảnh Màn Hình Đúng Màu Đã Lọc (True-Filter Screenshot — Alt+F12 + tự copy Clipboard Discord).
  • Thanh trạng thái Live Telemetry cố định phía trên cùng + Credit chính thức 'By NgNamm'.
"""

from __future__ import annotations

import io
import logging
from pathlib import Path
import queue
import threading
import tkinter as tk
from tkinter import messagebox
from typing import Any, Callable, Dict, List, Optional, Tuple

import customtkinter as ctk
from PIL import Image, ImageDraw, ImageFilter
import pystray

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
    ColorMatrixController,
    clamp,
)
from hud_overlay import DEFAULT_HUD_ITEMS, TopCenterGamingHUD
from i18n import LANG_LABEL_TO_CODE, SUPPORTED_LANGUAGES, tr
from optimizer import (
    ACTION_SAT_DOWN,
    ACTION_SAT_UP,
    ACTION_SCREENSHOT,
    ACTION_TOGGLE_FILTER,
    ACTION_TOGGLE_HUD,
    DEFAULT_HOTKEYS,
    GlobalHotkeyManager,
    disable_mouse_acceleration,
    is_mouse_acceleration_enabled,
    win32_vk_from_key_event,
)
from presets import (
    BUILTIN_PRESETS,
    ColorPreset,
    decode_gpp_share_code,
    encode_gpp_share_code,
    fetch_online_community_presets,
)
from screenshot import capture_true_filter_screenshot, open_screenshots_folder
from telemetry import TelemetryEngine, TelemetrySnapshot
from updater import (
    APP_VERSION,
    DEFAULT_GITHUB_REPO,
    UpdateCheckResult,
    check_github_update,
    perform_self_update,
)
from watcher import (
    APP_NAME,
    DISPLAY_NAME,
    ConfigManager,
    StartupRegistryManager,
    WindowWatcher,
    get_app_dir,
    list_running_window_processes,
    normalize_exe_name,
)

logger = logging.getLogger(__name__)

AUTHOR_CREDIT = "By NgNamm"
DEFAULT_PROFILE_LABEL = "🌐 Mặc định chung (Tất cả Game)"

# 4 bộ giao diện chuẩn Gaming hiện đại
GAMING_THEMES: Dict[str, Dict[str, str]] = {
    "cyber_dark": {
        "label": "Cyber Neon (Dark)",
        "appearance": "dark",
        "sidebar": "#080B11",
        "topbar": "#0B0F17",
        "bg": "#0F141E",
        "card": "#161D2B",
        "card_inner": "#0C1018",
        "border": "#243047",
        "text": "#F8FAFC",
        "subtext": "#B8C4D9",
        "muted": "#6E7E99",
        "accent": "#00D4FF",
        "accent_hover": "#00A8CC",
        "accent_fg": "#05080F",
        "secondary": "#6366F1",
        "nav_active": "#1A2538",
        "nav_hover": "#131C2B",
        "success": "#00F5A0",
        "warning": "#F59E0B",
        "danger": "#FF4655",
    },
    "valorant_crimson": {
        "label": "Valorant Tactical",
        "appearance": "dark",
        "sidebar": "#0B090D",
        "topbar": "#100D13",
        "bg": "#141018",
        "card": "#1D1722",
        "card_inner": "#0F0C12",
        "border": "#362430",
        "text": "#ECE8E1",
        "subtext": "#C4B9B6",
        "muted": "#8C7D82",
        "accent": "#FF4655",
        "accent_hover": "#D93442",
        "accent_fg": "#FFFFFF",
        "secondary": "#00E5FF",
        "nav_active": "#2C1B24",
        "nav_hover": "#21151C",
        "success": "#10B981",
        "warning": "#F59E0B",
        "danger": "#FF4655",
    },
    "discord_dark": {
        "label": "Discord Nitro Dark",
        "appearance": "dark",
        "sidebar": "#1E1F22",
        "topbar": "#232428",
        "bg": "#313338",
        "card": "#2B2D31",
        "card_inner": "#1E1F22",
        "border": "#3F4147",
        "text": "#F2F3F5",
        "subtext": "#B5BAC1",
        "muted": "#949BA4",
        "accent": "#5865F2",
        "accent_hover": "#4752C4",
        "accent_fg": "#FFFFFF",
        "secondary": "#23A55A",
        "nav_active": "#404249",
        "nav_hover": "#35373C",
        "success": "#23A55A",
        "warning": "#F0B232",
        "danger": "#F23F43",
    },
    "arctic_light": {
        "label": "Arctic Gaming Light",
        "appearance": "light",
        "sidebar": "#E2E8F0",
        "topbar": "#EDF2F7",
        "bg": "#F8FAFC",
        "card": "#FFFFFF",
        "card_inner": "#EDF2F7",
        "border": "#CBD5E1",
        "text": "#0F172A",
        "subtext": "#334155",
        "muted": "#64748B",
        "accent": "#4F46E5",
        "accent_hover": "#4338CA",
        "accent_fg": "#FFFFFF",
        "secondary": "#0891B2",
        "nav_active": "#CBD5E1",
        "nav_hover": "#D8E1EC",
        "success": "#059669",
        "warning": "#D97706",
        "danger": "#E11D48",
    },
}

# Tương thích tên gọi cũ
DISCORD_THEMES = GAMING_THEMES
THEME_LABEL_TO_KEY = {v["label"]: k for k, v in GAMING_THEMES.items()}

HUD_MODE_LABELS = {
    "always": "Luôn hiện trên màn hình",
    "in_game": "Chỉ tự hiện khi vào Game",
    "off": "Tắt HUD",
}
HUD_LABEL_TO_MODE = {v: k for k, v in HUD_MODE_LABELS.items()}

HUD_POSITION_SPECS: List[Tuple[str, str]] = [
    ("top_left", "↖ Trái - Trên"),
    ("top_center", "⬆ Chính giữa - Trên"),
    ("top_right", "↗ Phải - Trên"),
    ("bottom_left", "↙ Trái - Dưới"),
    ("bottom_center", "⬇ Chính giữa - Dưới"),
    ("bottom_right", "↘ Phải - Dưới"),
]

HUD_ITEM_SPECS: List[Tuple[str, str]] = [
    ("brand", "Logo GAME++"),
    ("fps", "Chỉ số FPS"),
    ("fps_low", "1% Low FPS"),
    ("frametime", "Frametime (ms)"),
    ("cpu_temp", "Nhiệt độ CPU (°C)"),
    ("cpu_load", "Tải CPU (%)"),
    ("gpu_temp", "Nhiệt độ GPU (°C)"),
    ("gpu_load", "Tải GPU (%)"),
    ("ram", "Bộ nhớ RAM (GB)"),
]

HOTKEY_ACTION_SPECS: List[Tuple[str, str]] = [
    (ACTION_TOGGLE_FILTER, "Bật / Tắt nhanh bộ lọc màu thủ công"),
    (ACTION_TOGGLE_HUD, "Ẩn / Hiện thanh HUD trên màn hình"),
    (ACTION_SCREENSHOT, "Chụp màn hình Đúng Màu Đã Lọc (PNG + Clipboard)"),
    (ACTION_SAT_UP, "Tăng nhanh Độ rực màu (+0.05) trong trận"),
    (ACTION_SAT_DOWN, "Giảm nhanh Độ rực màu (-0.05) trong trận"),
]


def create_game_plus_icon(size: int = 64) -> Image.Image:
    """
    Thiết kế biểu tượng mới cho Game++ chuẩn Cyber Esports:
    Khung khiên Squircle đen Obsidian viền Neon đa lớp (Cyan -> Indigo -> Crimson),
    tâm huy hiệu hình học 'G++' phát sáng hào quang mềm, sắc nét ở mọi kích cỡ từ 16px đến 256px.
    """
    cs = 256
    base = Image.new("RGBA", (cs, cs), (0, 0, 0, 0))
    draw = ImageDraw.Draw(base)

    # 1. Khung viền ngoài phát sáng chuyển sắc Cyber
    outer_pad = 12
    radius = 62
    draw.rounded_rectangle(
        [outer_pad, outer_pad, cs - outer_pad, cs - outer_pad],
        radius=radius,
        fill=(10, 14, 24, 255),
    )

    # Tạo viền Neon phân mảnh góc cạnh (Cyan góc trái-trên, Crimson góc phải-dưới, Indigo trung gian)
    ring_layer = Image.new("RGBA", (cs, cs), (0, 0, 0, 0))
    rdraw = ImageDraw.Draw(ring_layer)
    rdraw.pieslice([-40, -40, cs + 40, cs + 40], start=135, end=305, fill=(0, 212, 255, 255))
    rdraw.pieslice([-40, -40, cs + 40, cs + 40], start=305, end=35, fill=(99, 102, 241, 255))
    rdraw.pieslice([-40, -40, cs + 40, cs + 40], start=35, end=135, fill=(255, 70, 85, 255))

    mask_outer = Image.new("L", (cs, cs), 0)
    mdraw = ImageDraw.Draw(mask_outer)
    mdraw.rounded_rectangle(
        [outer_pad, outer_pad, cs - outer_pad, cs - outer_pad], radius=radius, fill=255
    )
    inner_pad = 25
    mdraw.rounded_rectangle(
        [inner_pad, inner_pad, cs - inner_pad, cs - inner_pad],
        radius=radius - 10,
        fill=0,
    )
    base.paste(ring_layer, (0, 0), mask_outer)

    # 2. Lõi mặt kính tối + lưới tâm ngắm công nghệ mờ
    core_pad = 26
    draw.rounded_rectangle(
        [core_pad, core_pad, cs - core_pad, cs - core_pad],
        radius=radius - 11,
        fill=(11, 15, 25, 255),
    )
    # Các vạch góc HUD chiến thuật bên trong biểu tượng
    tick_col = (0, 212, 255, 110)
    draw.line([(44, 58), (44, 44), (58, 44)], fill=tick_col, width=4)
    draw.line([(cs - 44, cs - 58), (cs - 44, cs - 44), (cs - 58, cs - 44)], fill=(255, 70, 85, 130), width=4)

    # 3. Hào quang Neon (Glow Layer) phía sau biểu tượng G++
    glow = Image.new("RGBA", (cs, cs), (0, 0, 0, 0))
    gdraw = ImageDraw.Draw(glow)

    # Chữ 'G' hình học góc cạnh bên trái
    gx1, gy1, gx2, gy2 = 48, 76, 136, 180
    g_thick = 22
    gdraw.arc([gx1, gy1, gx2, gy2], start=42, end=330, fill=(0, 212, 255, 220), width=g_thick)
    gdraw.rectangle([94, 122, 136, 142], fill=(0, 212, 255, 220))
    gdraw.rectangle([116, 122, 136, 166], fill=(0, 212, 255, 220))

    # Cặp dấu '++' kép phát sáng bên phải (dấu + trên Xanh Ngọc, dấu + dưới Đỏ/Cyan năng lượng)
    def _draw_plus(d: ImageDraw.ImageDraw, cx: int, cy: int, arm: int, stroke: int, col: Tuple[int, int, int, int]) -> None:
        d.rounded_rectangle([cx - arm, cy - stroke // 2, cx + arm, cy + stroke // 2], radius=4, fill=col)
        d.rounded_rectangle([cx - stroke // 2, cy - arm, cx + stroke // 2, cy + arm], radius=4, fill=col)

    _draw_plus(gdraw, 168, 106, 22, 14, (0, 245, 160, 235))
    _draw_plus(gdraw, 198, 150, 22, 14, (255, 70, 85, 235))

    glow_blurred = glow.filter(ImageFilter.GaussianBlur(radius=8))
    base = Image.alpha_composite(base, glow_blurred)

    # 4. Vẽ lớp sắc nét tiền cảnh cho 'G' và '++'
    fg_draw = ImageDraw.Draw(base)
    fg_draw.arc([gx1, gy1, gx2, gy2], start=42, end=330, fill=(248, 250, 252, 255), width=g_thick - 2)
    fg_draw.rectangle([94, 123, 135, 141], fill=(0, 229, 255, 255))
    fg_draw.rectangle([117, 123, 135, 165], fill=(0, 229, 255, 255))

    _draw_plus(fg_draw, 168, 106, 20, 12, (0, 245, 160, 255))
    _draw_plus(fg_draw, 198, 150, 20, 12, (255, 90, 102, 255))

    if size == cs:
        return base
    return base.resize((size, size), Image.Resampling.LANCZOS)


# Giữ tên hàm tương thích ngược với bộ kiểm thử
create_color_wheel_icon = create_game_plus_icon


def export_app_ico_file(target_path: Optional[Path] = None) -> Optional[Path]:
    """Xuất file game_plus_plus.ico đa kích cỡ chuẩn Windows để dùng cho shortcut & PyInstaller."""
    try:
        ico_path = target_path or (get_app_dir() / "game_plus_plus.ico")
        master_img = create_game_plus_icon(256)
        master_img.save(
            ico_path,
            format="ICO",
            sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)],
        )
        return ico_path
    except Exception as exc:
        logger.debug("Không thể xuất file .ico: %s", exc)
        return None


class TrayAndSettingsApp:
    """
    Trung tâm điều khiển Game++ (By NgNamm):
    - Chạy CustomTkinter hiện đại trên Main Thread.
    - Quản lý thanh CustomizableGamingHUD, chụp màn hình True-Filter (Alt+F12),
      Per-Game Profiles và System Tray (pystray).
    """

    def __init__(
        self,
        config_manager: ConfigManager,
        watcher: WindowWatcher,
        telemetry: TelemetryEngine,
        color_controller: Optional[ColorMatrixController] = None,
        hotkey_manager: Optional[GlobalHotkeyManager] = None,
        on_exit_cleanup: Optional[Callable[[], None]] = None,
    ) -> None:
        self._config = config_manager
        self._watcher = watcher
        self._telemetry = telemetry
        self._color_ctrl = color_controller or watcher._color
        self._hotkey_mgr = hotkey_manager
        self._on_exit_cleanup = on_exit_cleanup

        self._ui_queue: "queue.SimpleQueue[Tuple[str, Any]]" = queue.SimpleQueue()
        self._tray_icon: Optional[pystray.Icon] = None
        self._tray_thread: Optional[threading.Thread] = None

        self._root: Optional[ctk.CTk] = None
        self._tk_icon_photo: Optional[tk.PhotoImage] = None
        self._sidebar_logo_ctk: Optional[ctk.CTkImage] = None
        self._hud: Optional[TopCenterGamingHUD] = None

        self._settings_visible = False
        self._shutting_down = False
        self._suppress_slider_cb = False
        self._save_after_id: Optional[str] = None
        self._toast_after_id: Optional[str] = None
        self._hud_manual_override: Optional[bool] = None

        raw_theme = self._config.get_snapshot().get("theme", "cyber_dark")
        self._theme_key: str = raw_theme if raw_theme in GAMING_THEMES else "cyber_dark"
        raw_lang = self._config.get_snapshot().get("language", "vi")
        self._lang: str = raw_lang if raw_lang in SUPPORTED_LANGUAGES else "vi"

        self._active_tab: str = "color"
        self._selected_profile_key: str = DEFAULT_PROFILE_LABEL
        self._presets_list: List[ColorPreset] = list(BUILTIN_PRESETS)
        self._latest_update_result: Optional[UpdateCheckResult] = None
        self._update_busy = False

        self._themed_frames: List[Tuple[Any, str]] = []
        self._themed_labels: List[Tuple[Any, str]] = []
        self._themed_accent_btns: List[ctk.CTkButton] = []
        self._i18n_widgets: List[Tuple[Any, str]] = []
        self._nav_buttons: Dict[str, ctk.CTkButton] = {}
        self._pos_buttons: Dict[str, ctk.CTkButton] = {}
        self._hud_item_vars: Dict[str, tk.BooleanVar] = {}
        self._pages: Dict[str, ctk.CTkFrame] = {}

        self._chart_canvas: Optional[tk.Canvas] = None
        self._whitelist_listbox: Optional[tk.Listbox] = None
        self._running_apps_menu: Optional[ctk.CTkOptionMenu] = None
        self._profile_menu: Optional[ctk.CTkOptionMenu] = None
        self._last_shot_lbl: Optional[ctk.CTkLabel] = None
        self._shot_quick_btn: Optional[ctk.CTkButton] = None
        self._hud_mode_hdr_lbl: Optional[ctk.CTkLabel] = None
        self._shot_card_hdr_lbl: Optional[ctk.CTkLabel] = None

        # Trạng thái bộ thu phím tắt trực tiếp (Keybind Recorder)
        self._recording_action: Optional[str] = None
        self._hk_record_btns: Dict[str, ctk.CTkButton] = {}
        self._hk_status_lbls: Dict[str, ctk.CTkLabel] = {}
        self._hotkeys_master_var: Optional[tk.BooleanVar] = None
        self._screenshot_busy = False

        # Tham chiếu Preset Hub & Auto-Updater UI
        self._preset_hub_menu: Optional[ctk.CTkOptionMenu] = None
        self._share_code_var: Optional[tk.StringVar] = None
        self._lang_menu: Optional[ctk.CTkOptionMenu] = None
        self._upd_status_lbl: Optional[ctk.CTkLabel] = None
        self._upd_install_btn: Optional[ctk.CTkButton] = None
        self._auto_upd_var: Optional[tk.BooleanVar] = None

        export_app_ico_file()

    def _t(self, key: str, **kwargs: Any) -> str:
        return tr(self._lang, key, **kwargs)

    def _reg_i18n(self, widget: Any, key: str) -> Any:
        self._i18n_widgets.append((widget, key))
        return widget

    def set_hotkey_manager(self, hotkey_manager: GlobalHotkeyManager) -> None:
        self._hotkey_mgr = hotkey_manager
        self._ui_queue.put(("refresh_hotkeys_ui", None))

    def _hk_label(self, action: str) -> str:
        hk = self._config.get_snapshot().get("hotkeys", {}).get(action, "")
        return hk if hk else "Tắt"

    # ------------------------------------------------------------------
    # Lệnh giao tiếp liên luồng an toàn
    # ------------------------------------------------------------------
    def request_exit(self) -> None:
        self._ui_queue.put(("exit", None))

    def request_open_settings(self) -> None:
        self._ui_queue.put(("open_settings", None))

    def request_toggle_hud(self) -> None:
        self._ui_queue.put(("toggle_hud", None))

    def request_screenshot(self) -> None:
        self._ui_queue.put(("take_screenshot", None))

    def notify_watcher_state_changed(
        self, active: bool, reason: str, active_game: Optional[str] = None
    ) -> None:
        self._telemetry.notify_game_session(active_game)
        if self._tray_icon is not None:
            tag = "BẬT" if active else "CHỜ"
            try:
                self._tray_icon.title = f"{DISPLAY_NAME} ({AUTHOR_CREDIT}) [{tag}] - {reason}"
                self._tray_icon.update_menu()
            except Exception:
                pass
        self._ui_queue.put(("watcher_state", (active, reason, active_game)))

    def notify_telemetry_snapshot(self, snap: TelemetrySnapshot) -> None:
        self._ui_queue.put(("telemetry", snap))

    def notify_hotkey_saturation_changed(self) -> None:
        self._ui_queue.put(("sync_sliders", None))

    # ------------------------------------------------------------------
    # System Tray (pystray)
    # ------------------------------------------------------------------
    def _is_hud_currently_shown(self) -> bool:
        return bool(self._hud is not None and self._hud.is_visible)

    def _build_tray_menu(self) -> pystray.Menu:
        return pystray.Menu(
            pystray.MenuItem(
                lambda _item: self._t("tray_open"),
                lambda _i, _m: self.request_open_settings(),
                default=True,
            ),
            pystray.MenuItem(
                lambda _item: self._t("tray_shot", hk=self._hk_label(ACTION_SCREENSHOT)),
                lambda _i, _m: self.request_screenshot(),
            ),
            pystray.MenuItem(
                lambda _item: self._t("tray_hud", hk=self._hk_label(ACTION_TOGGLE_HUD)),
                lambda _i, _m: self.request_toggle_hud(),
                checked=lambda _item: self._is_hud_currently_shown(),
            ),
            pystray.MenuItem(
                lambda _item: self._t("tray_filter", hk=self._hk_label(ACTION_TOGGLE_FILTER)),
                self._on_tray_force_toggle,
                checked=lambda _item: self._watcher.is_force_enabled,
            ),
            pystray.MenuItem(
                lambda _item: self._t("tray_pause"),
                self._on_tray_pause_toggle,
                checked=lambda _item: self._watcher.is_paused,
            ),
            pystray.Menu.SEPARATOR,
            pystray.MenuItem(
                lambda _item: self._t("tray_exit"),
                lambda _i, _m: self.request_exit(),
            ),
        )

    def _on_tray_force_toggle(self, icon: pystray.Icon, _item: object = None) -> None:
        self._watcher.toggle_force()
        icon.update_menu()
        self._ui_queue.put(("refresh_status", None))

    def _on_tray_pause_toggle(self, icon: pystray.Icon, _item: object = None) -> None:
        self._watcher.toggle_pause()
        icon.update_menu()
        self._ui_queue.put(("refresh_status", None))

    def _start_tray_icon(self) -> None:
        icon_img = create_game_plus_icon(64)
        self._tray_icon = pystray.Icon(
            name=APP_NAME,
            icon=icon_img,
            title=f"{DISPLAY_NAME} ({AUTHOR_CREDIT}) - Đang hoạt động",
            menu=self._build_tray_menu(),
        )
        self._tray_thread = threading.Thread(
            target=self._tray_icon.run,
            name="GamePlusPlus_TrayThread",
            daemon=True,
        )
        self._tray_thread.start()

    # ------------------------------------------------------------------
    # Hệ thống giao diện Gaming Control Center (CustomTkinter)
    # ------------------------------------------------------------------
    def _palette(self) -> Dict[str, str]:
        return GAMING_THEMES[self._theme_key]

    def _reg_frame(self, widget: Any, role: str) -> Any:
        self._themed_frames.append((widget, role))
        return widget

    def _reg_label(self, widget: Any, role: str) -> Any:
        self._themed_labels.append((widget, role))
        return widget

    def _reg_accent_btn(self, btn: ctk.CTkButton) -> ctk.CTkButton:
        self._themed_accent_btns.append(btn)
        return btn

    def _build_ui(self) -> None:
        pal = self._palette()
        ctk.set_appearance_mode(pal["appearance"])

        root = ctk.CTk()
        self._root = root
        root.withdraw()
        root.title(f"{DISPLAY_NAME} — Pro Gaming Display & HUD Suite  |  {AUTHOR_CREDIT}")
        root.geometry("980x640")
        root.minsize(920, 600)
        root.configure(fg_color=pal["bg"])
        root.protocol("WM_DELETE_WINDOW", self._hide_settings_window)

        # Đặt icon cửa sổ từ biểu tượng Game++ mới
        try:
            ico_file = get_app_dir() / "game_plus_plus.ico"
            if ico_file.exists():
                root.iconbitmap(default=str(ico_file))
            pil_48 = create_game_plus_icon(48)
            buf = io.BytesIO()
            pil_48.save(buf, format="PNG")
            self._tk_icon_photo = tk.PhotoImage(data=buf.getvalue())
            root.iconphoto(False, self._tk_icon_photo)
        except Exception as exc:
            logger.debug("Không đặt được icon cửa sổ: %s", exc)

        # Khởi tạo thanh HUD đa vị trí & đa thành phần
        cfg_snap = self._config.get_snapshot()
        self._hud = TopCenterGamingHUD(
            master=root,
            opacity=float(cfg_snap.get("hud_opacity", 0.92)),
            position=str(cfg_snap.get("hud_position", "top_center")),
            items_config=cfg_snap.get("hud_items", DEFAULT_HUD_ITEMS),
        )

        # Bố cục chính: Thanh điều hướng Esports bên trái + Khung phải (Top Command Bar + Main Stage)
        root.grid_columnconfigure(0, weight=0)
        root.grid_columnconfigure(1, weight=1)
        root.grid_rowconfigure(0, weight=1)

        # ================== SIDEBAR TRÁI ==================
        sidebar = self._reg_frame(
            ctk.CTkFrame(root, width=240, corner_radius=0, fg_color=pal["sidebar"]),
            "sidebar",
        )
        sidebar.grid(row=0, column=0, sticky="nsew")
        sidebar.grid_propagate(False)
        sidebar.grid_rowconfigure(7, weight=1)

        # Cụm Logo + Thương hiệu GAME++ + Huy hiệu By NgNamm
        hero = self._reg_frame(ctk.CTkFrame(sidebar, fg_color="transparent"), "transparent")
        hero.grid(row=0, column=0, sticky="ew", padx=16, pady=(18, 14))

        logo_pil = create_game_plus_icon(96)
        self._sidebar_logo_ctk = ctk.CTkImage(
            light_image=logo_pil, dark_image=logo_pil, size=(46, 46)
        )
        ctk.CTkLabel(hero, text="", image=self._sidebar_logo_ctk).grid(
            row=0, column=0, rowspan=2, padx=(0, 12), sticky="w"
        )

        self._reg_label(
            ctk.CTkLabel(
                hero,
                text="GAME++",
                font=ctk.CTkFont(family="Segoe UI", size=22, weight="bold"),
                text_color=pal["text"],
            ),
            "text",
        ).grid(row=0, column=1, sticky="w")

        self._credit_pill_lbl = ctk.CTkLabel(
            hero,
            text=f"✦ {AUTHOR_CREDIT}",
            font=ctk.CTkFont(family="Segoe UI", size=11, weight="bold"),
            text_color=pal["accent"],
        )
        self._credit_pill_lbl.grid(row=1, column=1, sticky="w")

        # 5 Kênh điều hướng phong cách Gaming Suite
        nav_defs = [
            ("color", "nav_color"),
            ("hud", "nav_hud"),
            ("telemetry", "nav_telemetry"),
            ("games", "nav_games"),
            ("optimizer", "nav_optimizer"),
        ]
        for idx, (tab_key, i18n_key) in enumerate(nav_defs, start=1):
            btn = self._reg_i18n(
                ctk.CTkButton(
                    sidebar,
                    text=self._t(i18n_key),
                    anchor="w",
                    height=40,
                    corner_radius=8,
                    font=ctk.CTkFont(family="Segoe UI", size=13, weight="bold"),
                    fg_color=pal["nav_active"] if tab_key == self._active_tab else "transparent",
                    hover_color=pal["nav_hover"],
                    text_color=pal["text"] if tab_key == self._active_tab else pal["subtext"],
                    command=lambda k=tab_key: self._switch_tab(k),
                ),
                i18n_key,
            )
            btn.grid(row=idx, column=0, sticky="ew", padx=12, pady=3)
            self._nav_buttons[tab_key] = btn

        # Chân trang Sidebar: Chuyển đổi Theme + Ngôn ngữ + Trạng thái + Credit By NgNamm
        footer_card = self._reg_frame(
            ctk.CTkFrame(
                sidebar,
                corner_radius=10,
                fg_color=pal["card"],
                border_width=1,
                border_color=pal["border"],
            ),
            "card",
        )
        footer_card.grid(row=8, column=0, sticky="ew", padx=12, pady=(8, 14))

        self._reg_i18n(
            self._reg_label(
                ctk.CTkLabel(
                    footer_card,
                    text=self._t("theme_header"),
                    font=ctk.CTkFont(family="Segoe UI", size=10, weight="bold"),
                    text_color=pal["muted"],
                ),
                "muted",
            ),
            "theme_header",
        ).pack(anchor="w", padx=12, pady=(8, 3))

        self._theme_menu = ctk.CTkOptionMenu(
            footer_card,
            values=[v["label"] for v in GAMING_THEMES.values()],
            height=28,
            corner_radius=6,
            fg_color=pal["accent"],
            button_color=pal["accent_hover"],
            button_hover_color=pal["accent_hover"],
            text_color=pal["accent_fg"],
            font=ctk.CTkFont(family="Segoe UI", size=12, weight="bold"),
            command=self._on_theme_selected,
        )
        self._theme_menu.set(pal["label"])
        self._theme_menu.pack(fill="x", padx=12, pady=(0, 6))

        self._lang_menu = ctk.CTkOptionMenu(
            footer_card,
            values=list(SUPPORTED_LANGUAGES.values()),
            height=28,
            corner_radius=6,
            fg_color=pal["card_inner"],
            button_color=pal["secondary"],
            button_hover_color=pal["accent_hover"],
            text_color=pal["text"],
            font=ctk.CTkFont(family="Segoe UI", size=12, weight="bold"),
            command=self._on_language_selected,
        )
        self._lang_menu.set(SUPPORTED_LANGUAGES[self._lang])
        self._lang_menu.pack(fill="x", padx=12, pady=(0, 6))

        self._sidebar_status_lbl = self._reg_label(
            ctk.CTkLabel(
                footer_card,
                text=self._t("status_ready"),
                font=ctk.CTkFont(family="Segoe UI", size=11, weight="bold"),
                text_color=pal["success"],
                wraplength=190,
                justify="left",
            ),
            "status_keep",
        )
        self._sidebar_status_lbl.pack(anchor="w", padx=12, pady=(0, 3))

        self._reg_label(
            ctk.CTkLabel(
                footer_card,
                text=f"Game++ v{APP_VERSION} · {AUTHOR_CREDIT}",
                font=ctk.CTkFont(family="Segoe UI", size=10),
                text_color=pal["muted"],
            ),
            "muted",
        ).pack(anchor="w", padx=12, pady=(0, 8))

        # ================== KHUNG PHẢI (TOP COMMAND BAR + MAIN STAGE) ==================
        right_shell = self._reg_frame(
            ctk.CTkFrame(root, corner_radius=0, fg_color=pal["bg"]), "bg"
        )
        right_shell.grid(row=0, column=1, sticky="nsew")
        right_shell.grid_columnconfigure(0, weight=1)
        right_shell.grid_rowconfigure(1, weight=1)

        # Thanh Top Telemetry & Quick Actions cố định phía trên
        topbar = self._reg_frame(
            ctk.CTkFrame(right_shell, height=52, corner_radius=0, fg_color=pal["topbar"]),
            "topbar",
        )
        topbar.grid(row=0, column=0, sticky="ew")
        topbar.grid_columnconfigure(1, weight=1)

        self._top_live_strip_lbl = ctk.CTkLabel(
            topbar,
            text="⚡ -- FPS   │   CPU --°C   │   GPU --°C",
            font=ctk.CTkFont(family="Consolas", size=13, weight="bold"),
            text_color=pal["success"],
        )
        self._top_live_strip_lbl.grid(row=0, column=0, padx=(20, 10), pady=12, sticky="w")

        self._top_toast_lbl = ctk.CTkLabel(
            topbar,
            text="",
            font=ctk.CTkFont(family="Segoe UI", size=12, weight="bold"),
            text_color=pal["accent"],
        )
        self._top_toast_lbl.grid(row=0, column=1, padx=8, pady=12, sticky="w")

        shot_quick_btn = self._reg_accent_btn(
            ctk.CTkButton(
                topbar,
                text=f"📸 Chụp Màu Thực ({self._hk_label(ACTION_SCREENSHOT)})",
                width=192,
                height=30,
                corner_radius=6,
                fg_color=pal["accent"],
                hover_color=pal["accent_hover"],
                text_color=pal["accent_fg"],
                font=ctk.CTkFont(family="Segoe UI", size=12, weight="bold"),
                command=self._on_take_screenshot_clicked,
            )
        )
        self._shot_quick_btn = shot_quick_btn
        shot_quick_btn.grid(row=0, column=2, padx=(6, 8), pady=11)

        self._reg_i18n(
            ctk.CTkButton(
                topbar,
                text=self._t("top_hud_btn"),
                width=118,
                height=30,
                corner_radius=6,
                fg_color=pal["card"],
                hover_color=pal["nav_hover"],
                text_color=pal["text"],
                font=ctk.CTkFont(family="Segoe UI", size=12, weight="bold"),
                command=self._toggle_hud_manual,
            ),
            "top_hud_btn",
        ).grid(row=0, column=3, padx=(0, 20), pady=11)

        # Vùng trang nội dung
        self._main_stage = self._reg_frame(
            ctk.CTkFrame(right_shell, corner_radius=0, fg_color="transparent"),
            "transparent",
        )
        self._main_stage.grid(row=1, column=0, sticky="nsew")
        self._main_stage.grid_columnconfigure(0, weight=1)
        self._main_stage.grid_rowconfigure(0, weight=1)

        self._build_page_color(self._main_stage)
        self._build_page_hud_studio(self._main_stage)
        self._build_page_telemetry(self._main_stage)
        self._build_page_games_and_shot(self._main_stage)
        self._build_page_optimizer(self._main_stage)

        self._switch_tab("color")
        self._sync_hud_visibility(force_raise=True)

    # ------------------------------------------------------------------
    # Trang 1: Bộ lọc màu DWM, Per-Game Profiles & Hệ sinh thái Chia sẻ Mã Màu (GPP-Code)
    # ------------------------------------------------------------------
    def _build_page_color(self, parent: ctk.CTkFrame) -> None:
        pal = self._palette()
        page = self._reg_frame(
            ctk.CTkScrollableFrame(parent, corner_radius=0, fg_color="transparent"),
            "transparent",
        )
        self._pages["color"] = page
        page.grid_columnconfigure(0, weight=1)

        self._reg_i18n(
            self._reg_label(
                ctk.CTkLabel(
                    page,
                    text=self._t("p1_title"),
                    font=ctk.CTkFont(family="Segoe UI", size=16, weight="bold"),
                    text_color=pal["text"],
                ),
                "text",
            ),
            "p1_title",
        ).grid(row=0, column=0, sticky="w", padx=22, pady=(14, 8))

        # Card 1: Hồ sơ game
        prof_card = self._reg_frame(
            ctk.CTkFrame(page, corner_radius=12, fg_color=pal["card"], border_width=1, border_color=pal["border"]),
            "card",
        )
        prof_card.grid(row=1, column=0, sticky="ew", padx=22, pady=(0, 8))
        prof_card.grid_columnconfigure(1, weight=1)

        self._reg_i18n(
            self._reg_label(
                ctk.CTkLabel(
                    prof_card,
                    text=self._t("p1_profile_lbl"),
                    font=ctk.CTkFont(family="Segoe UI", size=13, weight="bold"),
                    text_color=pal["text"],
                ),
                "text",
            ),
            "p1_profile_lbl",
        ).grid(row=0, column=0, padx=(16, 10), pady=10, sticky="w")

        self._profile_menu = ctk.CTkOptionMenu(
            prof_card,
            values=self._get_profile_choices(),
            height=30,
            fg_color=pal["accent"],
            button_color=pal["accent_hover"],
            text_color=pal["accent_fg"],
            font=ctk.CTkFont(family="Segoe UI", size=12, weight="bold"),
            command=self._on_profile_selected,
        )
        self._profile_menu.set(DEFAULT_PROFILE_LABEL)
        self._profile_menu.grid(row=0, column=1, padx=6, pady=10, sticky="ew")

        self._use_custom_prof_var = tk.BooleanVar(value=False)
        self._use_custom_prof_switch = self._reg_i18n(
            ctk.CTkSwitch(
                prof_card,
                text=self._t("p1_custom_sw"),
                variable=self._use_custom_prof_var,
                progress_color=pal["accent"],
                command=self._on_toggle_custom_profile,
            ),
            "p1_custom_sw",
        )
        self._use_custom_prof_switch.grid(row=0, column=2, padx=(8, 16), pady=10)
        self._use_custom_prof_switch.configure(state="disabled")

        # Card 2: Hệ sinh thái Chia sẻ Mã Màu (GPP-Code) & Chợ Preset Cộng đồng
        share_card = self._reg_frame(
            ctk.CTkFrame(page, corner_radius=12, fg_color=pal["card"], border_width=1, border_color=pal["border"]),
            "card",
        )
        share_card.grid(row=2, column=0, sticky="ew", padx=22, pady=(0, 8))
        share_card.grid_columnconfigure(0, weight=1)

        self._reg_i18n(
            self._reg_label(
                ctk.CTkLabel(
                    share_card,
                    text=self._t("p1_share_title"),
                    font=ctk.CTkFont(family="Segoe UI", size=12, weight="bold"),
                    text_color=pal["text"],
                ),
                "text",
            ),
            "p1_share_title",
        ).grid(row=0, column=0, columnspan=4, sticky="w", padx=16, pady=(10, 4))

        self._preset_hub_menu = ctk.CTkOptionMenu(
            share_card,
            values=[p.display_name(self._lang) for p in self._presets_list],
            height=30,
            fg_color=pal["card_inner"],
            button_color=pal["secondary"],
            text_color=pal["text"],
            font=ctk.CTkFont(family="Segoe UI", size=12),
        )
        self._preset_hub_menu.grid(row=1, column=0, columnspan=2, sticky="ew", padx=(16, 6), pady=4)

        self._reg_i18n(
            self._reg_accent_btn(
                ctk.CTkButton(
                    share_card,
                    text=self._t("p1_apply_preset"),
                    width=105,
                    height=30,
                    fg_color=pal["accent"],
                    hover_color=pal["accent_hover"],
                    text_color=pal["accent_fg"],
                    font=ctk.CTkFont(family="Segoe UI", size=12, weight="bold"),
                    command=self._on_apply_hub_preset,
                )
            ),
            "p1_apply_preset",
        ).grid(row=1, column=2, padx=4, pady=4)

        self._reg_i18n(
            ctk.CTkButton(
                share_card,
                text=self._t("p1_sync_cloud"),
                width=110,
                height=30,
                fg_color=pal["card_inner"],
                hover_color=pal["nav_hover"],
                text_color=pal["subtext"],
                font=ctk.CTkFont(family="Segoe UI", size=11, weight="bold"),
                command=self._on_sync_cloud_presets,
            ),
            "p1_sync_cloud",
        ).grid(row=1, column=3, padx=(4, 16), pady=4)

        sat0, con0, bri0 = self._config.get_filter_params()
        init_code = encode_gpp_share_code(sat0, con0, bri0, 0.0, tag="CUSTOM")
        self._share_code_var = tk.StringVar(value=init_code)

        code_entry = ctk.CTkEntry(
            share_card,
            textvariable=self._share_code_var,
            height=30,
            font=ctk.CTkFont(family="Consolas", size=12, weight="bold"),
        )
        code_entry.grid(row=2, column=0, columnspan=2, sticky="ew", padx=(16, 6), pady=(4, 10))
        code_entry.bind("<Return>", lambda _e: self._on_import_typed_code())

        self._reg_i18n(
            ctk.CTkButton(
                share_card,
                text=self._t("p1_copy_code"),
                width=128,
                height=30,
                fg_color=pal["card_inner"],
                hover_color=pal["nav_hover"],
                text_color=pal["text"],
                font=ctk.CTkFont(family="Segoe UI", size=11, weight="bold"),
                command=self._on_copy_share_code,
            ),
            "p1_copy_code",
        ).grid(row=2, column=2, padx=4, pady=(4, 10))

        self._reg_i18n(
            ctk.CTkButton(
                share_card,
                text=self._t("p1_paste_code"),
                width=148,
                height=30,
                fg_color=pal["success"],
                hover_color="#059669",
                text_color="#05080F",
                font=ctk.CTkFont(family="Segoe UI", size=11, weight="bold"),
                command=self._on_paste_share_code_from_clipboard,
            ),
            "p1_paste_code",
        ).grid(row=2, column=3, padx=(4, 16), pady=(4, 10))

        # Card 3: 3 thanh trượt màu sắc
        sliders_card = self._reg_frame(
            ctk.CTkFrame(page, corner_radius=12, fg_color=pal["card"], border_width=1, border_color=pal["border"]),
            "card",
        )
        sliders_card.grid(row=3, column=0, sticky="ew", padx=22, pady=(0, 8))
        sliders_card.grid_columnconfigure(1, weight=1)

        sat, con, bri = self._config.get_filter_params()
        self._sat_val_var = tk.StringVar(value=f"{sat:.2f}")
        self._con_val_var = tk.StringVar(value=f"{con:.2f}")
        self._bri_val_var = tk.StringVar(value=f"{bri:+.2f}")

        self._sat_slider = self._add_ctk_slider_row(
            sliders_card,
            row=0,
            title="Saturation (Độ rực màu / Digital Vibrance)",
            subtitle="1.00 – 2.20 · Thi đấu FPS khuyên dùng: 1.65 – 1.80",
            min_v=SATURATION_MIN,
            max_v=SATURATION_MAX,
            init_v=sat,
            text_var=self._sat_val_var,
            signed=False,
        )
        self._con_slider = self._add_ctk_slider_row(
            sliders_card,
            row=1,
            title="Contrast (Độ tương phản tách nền địch)",
            subtitle="0.80 – 1.50 · Mặc định cân bằng: 1.05",
            min_v=CONTRAST_MIN,
            max_v=CONTRAST_MAX,
            init_v=con,
            text_var=self._con_val_var,
            signed=False,
        )
        self._bri_slider = self._add_ctk_slider_row(
            sliders_card,
            row=2,
            title="Brightness (Độ sáng rõ góc tối)",
            subtitle="-0.20 – +0.20 · Mặc định: +0.02",
            min_v=BRIGHTNESS_MIN,
            max_v=BRIGHTNESS_MAX,
            init_v=bri,
            text_var=self._bri_val_var,
            signed=True,
        )

        # Hàng Preset nhanh + Live Preview
        preset_row = self._reg_frame(
            ctk.CTkFrame(sliders_card, fg_color="transparent"), "transparent"
        )
        preset_row.grid(row=3, column=0, columnspan=3, sticky="ew", padx=16, pady=(6, 14))
        preset_row.grid_columnconfigure(0, weight=1)

        self._live_preview_var = tk.BooleanVar(value=True)
        ctk.CTkSwitch(
            preset_row,
            text="Xem trước trực tiếp (Live Preview)",
            variable=self._live_preview_var,
            progress_color=pal["success"],
            command=self._on_toggle_live_preview,
        ).grid(row=0, column=0, sticky="w")

        ctk.CTkButton(
            preset_row,
            text="Màu gốc (1.0)",
            width=106,
            height=30,
            fg_color=pal["card_inner"],
            hover_color=pal["nav_hover"],
            text_color=pal["text"],
            command=lambda: self._apply_preset_values(
                SATURATION_NEUTRAL, CONTRAST_NEUTRAL, BRIGHTNESS_NEUTRAL
            ),
        ).grid(row=0, column=1, padx=5)

        ctk.CTkButton(
            preset_row,
            text="Map Tối (+Sáng)",
            width=120,
            height=30,
            fg_color=pal["card_inner"],
            hover_color=pal["nav_hover"],
            text_color=pal["text"],
            command=lambda: self._apply_preset_values(1.72, 1.10, 0.05),
        ).grid(row=0, column=2, padx=5)

        self._reg_accent_btn(
            ctk.CTkButton(
                preset_row,
                text="Reset chuẩn (1.65)",
                width=142,
                height=30,
                fg_color=pal["accent"],
                hover_color=pal["accent_hover"],
                text_color=pal["accent_fg"],
                font=ctk.CTkFont(family="Segoe UI", size=12, weight="bold"),
                command=lambda: self._apply_preset_values(
                    SATURATION_DEFAULT, CONTRAST_DEFAULT, BRIGHTNESS_DEFAULT
                ),
            )
        ).grid(row=0, column=3, padx=(5, 0))

        # Card 4: Lọc ánh sáng xanh ban đêm
        cfg_snap = self._config.get_snapshot()
        warmth_card = self._reg_frame(
            ctk.CTkFrame(page, corner_radius=12, fg_color=pal["card"], border_width=1, border_color=pal["border"]),
            "card",
        )
        warmth_card.grid(row=4, column=0, sticky="ew", padx=22, pady=(0, 12))
        warmth_card.grid_columnconfigure(1, weight=1)

        self._night_warmth_var = tk.BooleanVar(
            value=bool(cfg_snap.get("night_warmth_enabled", False))
        )
        ctk.CTkSwitch(
            warmth_card,
            text="Bảo vệ mắt ban đêm ngoài Desktop (Tự động ngắt lọc vàng ngay khi vào Game)",
            variable=self._night_warmth_var,
            progress_color=pal["warning"],
            command=self._on_warmth_changed,
        ).grid(row=0, column=0, columnspan=3, sticky="w", padx=16, pady=(12, 4))

        self._reg_label(
            ctk.CTkLabel(
                warmth_card,
                text="Độ ấm màu Desktop:",
                font=ctk.CTkFont(family="Segoe UI", size=12),
                text_color=pal["subtext"],
            ),
            "subtext",
        ).grid(row=1, column=0, sticky="w", padx=16, pady=(2, 12))

        init_w = float(cfg_snap.get("night_warmth", 0.35))
        self._warmth_pct_var = tk.StringVar(value=f"{int(round(init_w * 100))}%")
        self._warmth_slider = ctk.CTkSlider(
            warmth_card,
            from_=WARMTH_MIN,
            to=WARMTH_MAX,
            number_of_steps=100,
            button_color=pal["warning"],
            progress_color=pal["warning"],
            command=lambda _v: self._on_warmth_changed(),
        )
        self._warmth_slider.set(init_w)
        self._warmth_slider.grid(row=1, column=1, sticky="ew", padx=10, pady=(2, 12))

        self._reg_label(
            ctk.CTkLabel(
                warmth_card,
                textvariable=self._warmth_pct_var,
                width=52,
                font=ctk.CTkFont(family="Consolas", size=13, weight="bold"),
                text_color=pal["text"],
            ),
            "text",
        ).grid(row=1, column=2, padx=(4, 16), pady=(2, 12))

    def _add_ctk_slider_row(
        self,
        parent: ctk.CTkFrame,
        row: int,
        title: str,
        subtitle: str,
        min_v: float,
        max_v: float,
        init_v: float,
        text_var: tk.StringVar,
        signed: bool,
    ) -> ctk.CTkSlider:
        pal = self._palette()
        info = self._reg_frame(ctk.CTkFrame(parent, fg_color="transparent"), "transparent")
        info.grid(row=row, column=0, sticky="w", padx=(16, 10), pady=7)

        self._reg_label(
            ctk.CTkLabel(
                info,
                text=title,
                font=ctk.CTkFont(family="Segoe UI", size=13, weight="bold"),
                text_color=pal["text"],
            ),
            "text",
        ).pack(anchor="w")
        self._reg_label(
            ctk.CTkLabel(
                info,
                text=subtitle,
                font=ctk.CTkFont(family="Segoe UI", size=11),
                text_color=pal["muted"],
            ),
            "muted",
        ).pack(anchor="w")

        steps = int(round((max_v - min_v) * 100))
        slider = ctk.CTkSlider(
            parent,
            from_=min_v,
            to=max_v,
            number_of_steps=max(20, steps),
            button_color=pal["accent"],
            progress_color=pal["accent"],
            command=lambda _val: self._on_color_slider_dragged(),
        )
        slider.set(init_v)
        slider.grid(row=row, column=1, sticky="ew", padx=8, pady=7)

        entry = ctk.CTkEntry(
            parent,
            textvariable=text_var,
            width=68,
            height=30,
            justify="center",
            font=ctk.CTkFont(family="Consolas", size=13, weight="bold"),
        )
        entry.grid(row=row, column=2, padx=(4, 16), pady=7)

        def _commit(_e: object = None) -> None:
            try:
                val = float(text_var.get().strip())
            except ValueError:
                cur = float(slider.get())
                text_var.set(f"{cur:+.2f}" if signed else f"{cur:.2f}")
                return
            clamped = round(clamp(val, min_v, max_v), 2)
            self._suppress_slider_cb = True
            try:
                slider.set(clamped)
                text_var.set(f"{clamped:+.2f}" if signed else f"{clamped:.2f}")
            finally:
                self._suppress_slider_cb = False
            self._persist_and_preview_sliders()

        entry.bind("<Return>", _commit)
        entry.bind("<FocusOut>", _commit)
        return slider

    # ------------------------------------------------------------------
    # Trang 2 (MỚI - Ý tưởng #10): Studio Tùy Biến Thanh HUD (Vị trí & Thành phần)
    # ------------------------------------------------------------------
    def _build_page_hud_studio(self, parent: ctk.CTkFrame) -> None:
        pal = self._palette()
        cfg_snap = self._config.get_snapshot()
        page = self._reg_frame(
            ctk.CTkFrame(parent, corner_radius=0, fg_color="transparent"), "transparent"
        )
        self._pages["hud"] = page
        page.grid_columnconfigure(0, weight=1)

        self._reg_label(
            ctk.CTkLabel(
                page,
                text="TÙY BIẾN VỊ TRÍ & THÔNG SỐ HIỂN THỊ TRÊN THANH HUD",
                font=ctk.CTkFont(family="Segoe UI", size=16, weight="bold"),
                text_color=pal["text"],
            ),
            "text",
        ).grid(row=0, column=0, sticky="w", padx=22, pady=(16, 8))

        # Card 1: Chế độ hiển thị & Độ trong suốt
        mode_card = self._reg_frame(
            ctk.CTkFrame(page, corner_radius=12, fg_color=pal["card"], border_width=1, border_color=pal["border"]),
            "card",
        )
        mode_card.grid(row=1, column=0, sticky="ew", padx=22, pady=(0, 10))
        mode_card.grid_columnconfigure(1, weight=1)

        self._hud_mode_hdr_lbl = self._reg_label(
            ctk.CTkLabel(
                mode_card,
                text=f"Chế độ hoạt động HUD (Phím tắt: {self._hk_label(ACTION_TOGGLE_HUD)}):",
                font=ctk.CTkFont(family="Segoe UI", size=13, weight="bold"),
                text_color=pal["text"],
            ),
            "text",
        )
        self._hud_mode_hdr_lbl.grid(row=0, column=0, sticky="w", padx=16, pady=(12, 6))

        cur_mode = cfg_snap.get("hud_mode", "always")
        self._hud_mode_menu = ctk.CTkOptionMenu(
            mode_card,
            values=list(HUD_MODE_LABELS.values()),
            height=30,
            fg_color=pal["accent"],
            button_color=pal["accent_hover"],
            text_color=pal["accent_fg"],
            font=ctk.CTkFont(family="Segoe UI", size=12, weight="bold"),
            command=self._on_hud_mode_changed,
        )
        self._hud_mode_menu.set(HUD_MODE_LABELS.get(cur_mode, HUD_MODE_LABELS["always"]))
        self._hud_mode_menu.grid(row=0, column=1, sticky="ew", padx=16, pady=(12, 6))

        self._reg_label(
            ctk.CTkLabel(
                mode_card,
                text="Độ đậm nền kính HUD:",
                font=ctk.CTkFont(family="Segoe UI", size=12),
                text_color=pal["subtext"],
            ),
            "subtext",
        ).grid(row=1, column=0, sticky="w", padx=16, pady=(4, 12))

        init_op = float(cfg_snap.get("hud_opacity", 0.92))
        self._hud_op_slider = ctk.CTkSlider(
            mode_card,
            from_=0.40,
            to=1.0,
            number_of_steps=60,
            button_color=pal["accent"],
            progress_color=pal["accent"],
            command=self._on_hud_opacity_changed,
        )
        self._hud_op_slider.set(init_op)
        self._hud_op_slider.grid(row=1, column=1, sticky="ew", padx=16, pady=(4, 12))

        # Card 2: Sơ đồ 6 vị trí trên màn hình (3 cột x 2 hàng mô phỏng màn hình game)
        pos_card = self._reg_frame(
            ctk.CTkFrame(page, corner_radius=12, fg_color=pal["card"], border_width=1, border_color=pal["border"]),
            "card",
        )
        pos_card.grid(row=2, column=0, sticky="ew", padx=22, pady=(0, 10))
        pos_card.grid_columnconfigure((0, 1, 2), weight=1)

        self._reg_label(
            ctk.CTkLabel(
                pos_card,
                text="Vị trí neo thanh HUD trên màn hình (Click để di chuyển tức thì):",
                font=ctk.CTkFont(family="Segoe UI", size=13, weight="bold"),
                text_color=pal["text"],
            ),
            "text",
        ).grid(row=0, column=0, columnspan=3, sticky="w", padx=16, pady=(12, 8))

        cur_pos = str(cfg_snap.get("hud_position", "top_center"))
        for idx, (pos_key, pos_label) in enumerate(HUD_POSITION_SPECS):
            r = 1 + (idx // 3)
            c = idx % 3
            is_sel = pos_key == cur_pos
            b = ctk.CTkButton(
                pos_card,
                text=pos_label,
                height=38,
                corner_radius=8,
                fg_color=pal["accent"] if is_sel else pal["card_inner"],
                hover_color=pal["accent_hover"] if is_sel else pal["nav_hover"],
                text_color=pal["accent_fg"] if is_sel else pal["text"],
                font=ctk.CTkFont(family="Segoe UI", size=12, weight="bold"),
                command=lambda pk=pos_key: self._on_hud_position_selected(pk),
            )
            pad_l = 16 if c == 0 else 6
            pad_r = 16 if c == 2 else 6
            pad_b = 14 if r == 2 else 6
            b.grid(row=r, column=c, sticky="ew", padx=(pad_l, pad_r), pady=(2, pad_b))
            self._pos_buttons[pos_key] = b

        # Card 3: Lựa chọn từng thông số cần hiện trên HUD (9 công tắc + nút Preset gọn/đầy đủ)
        items_card = self._reg_frame(
            ctk.CTkFrame(page, corner_radius=12, fg_color=pal["card"], border_width=1, border_color=pal["border"]),
            "card",
        )
        items_card.grid(row=3, column=0, sticky="ew", padx=22, pady=(0, 10))
        items_card.grid_columnconfigure((0, 1, 2), weight=1)

        hdr_items = self._reg_frame(
            ctk.CTkFrame(items_card, fg_color="transparent"), "transparent"
        )
        hdr_items.grid(row=0, column=0, columnspan=3, sticky="ew", padx=16, pady=(12, 6))
        hdr_items.grid_columnconfigure(0, weight=1)

        self._reg_label(
            ctk.CTkLabel(
                hdr_items,
                text="Chọn những thông số hiển thị trên HUD (Khung tự co giãn vừa khít):",
                font=ctk.CTkFont(family="Segoe UI", size=13, weight="bold"),
                text_color=pal["text"],
            ),
            "text",
        ).grid(row=0, column=0, sticky="w")

        ctk.CTkButton(
            hdr_items,
            text="Chế độ Tối Giản (Chỉ FPS & Temp)",
            width=205,
            height=26,
            fg_color=pal["card_inner"],
            hover_color=pal["nav_hover"],
            text_color=pal["subtext"],
            font=ctk.CTkFont(family="Segoe UI", size=11, weight="bold"),
            command=self._apply_minimal_hud_preset,
        ).grid(row=0, column=1, padx=(8, 6))

        ctk.CTkButton(
            hdr_items,
            text="Hiện Đầy Đủ",
            width=100,
            height=26,
            fg_color=pal["card_inner"],
            hover_color=pal["nav_hover"],
            text_color=pal["subtext"],
            font=ctk.CTkFont(family="Segoe UI", size=11, weight="bold"),
            command=self._apply_full_hud_preset,
        ).grid(row=0, column=2)

        saved_items = cfg_snap.get("hud_items", DEFAULT_HUD_ITEMS)
        for idx, (item_key, item_label) in enumerate(HUD_ITEM_SPECS):
            r = 1 + (idx // 3)
            c = idx % 3
            var = tk.BooleanVar(value=bool(saved_items.get(item_key, DEFAULT_HUD_ITEMS[item_key])))
            self._hud_item_vars[item_key] = var
            sw = ctk.CTkSwitch(
                items_card,
                text=item_label,
                variable=var,
                progress_color=pal["accent"],
                command=self._on_hud_items_toggled,
            )
            pad_l = 16 if c == 0 else 8
            pad_b = 14 if r == 3 else 6
            sw.grid(row=r, column=c, sticky="w", padx=(pad_l, 8), pady=(4, pad_b))

    # ------------------------------------------------------------------
    # Trang 3: Giám sát FPS, Nhiệt độ CPU/GPU & Lịch sử trận đấu
    # ------------------------------------------------------------------
    def _build_page_telemetry(self, parent: ctk.CTkFrame) -> None:
        pal = self._palette()
        page = self._reg_frame(
            ctk.CTkFrame(parent, corner_radius=0, fg_color="transparent"), "transparent"
        )
        self._pages["telemetry"] = page
        page.grid_columnconfigure((0, 1, 2, 3), weight=1)

        self._reg_label(
            ctk.CTkLabel(
                page,
                text="GIÁM SÁT PHẦN CỨNG THỜI GIAN THỰC & PHÂN TÍCH TRẬN ĐẤU",
                font=ctk.CTkFont(family="Segoe UI", size=16, weight="bold"),
                text_color=pal["text"],
            ),
            "text",
        ).grid(row=0, column=0, columnspan=4, sticky="w", padx=22, pady=(16, 8))

        self._card_fps_big, self._card_fps_sub = self._create_metric_card(
            page, col=0, title="TỐC ĐỘ KHUNG HÌNH", init_big="-- FPS", init_sub="1% Low: -- | -- ms"
        )
        self._card_cpu_big, self._card_cpu_sub = self._create_metric_card(
            page, col=1, title="VI XỬ LÝ (CPU)", init_big="-- °C", init_sub="Load: --% | -- GHz"
        )
        self._card_gpu_big, self._card_gpu_sub = self._create_metric_card(
            page, col=2, title="ĐỒ HỌA (GPU)", init_big="-- °C", init_sub="Load: --% | -- W"
        )
        self._card_ram_big, self._card_ram_sub = self._create_metric_card(
            page, col=3, title="BỘ NHỚ RAM / VRAM", init_big="-- GB", init_sub="VRAM: -- MB"
        )

        # Biểu đồ đa tuyến 90 giây
        chart_card = self._reg_frame(
            ctk.CTkFrame(page, corner_radius=12, fg_color=pal["card"], border_width=1, border_color=pal["border"]),
            "card",
        )
        chart_card.grid(row=2, column=0, columnspan=4, sticky="ew", padx=22, pady=(2, 10))
        chart_card.grid_columnconfigure(0, weight=1)

        legend_bar = self._reg_frame(
            ctk.CTkFrame(chart_card, fg_color="transparent"), "transparent"
        )
        legend_bar.grid(row=0, column=0, sticky="w", padx=16, pady=(12, 4))

        self._reg_label(
            ctk.CTkLabel(
                legend_bar,
                text="Biểu đồ 90 giây:",
                font=ctk.CTkFont(family="Segoe UI", size=12, weight="bold"),
                text_color=pal["subtext"],
            ),
            "subtext",
        ).pack(side="left", padx=(0, 12))

        for dot_color, lbl_txt in (
            ("#00F5A0", "● FPS"),
            ("#00D4FF", "● Nhiệt độ GPU (°C)"),
            ("#F59E0B", "● Nhiệt độ CPU (°C)"),
        ):
            ctk.CTkLabel(
                legend_bar,
                text=lbl_txt,
                font=ctk.CTkFont(family="Segoe UI", size=12, weight="bold"),
                text_color=dot_color,
            ).pack(side="left", padx=(0, 16))

        self._chart_canvas = tk.Canvas(
            chart_card,
            height=175,
            bg=pal["card_inner"],
            highlightthickness=0,
            bd=0,
        )
        self._chart_canvas.grid(row=1, column=0, sticky="ew", padx=16, pady=(2, 14))

        # Cảnh báo quá nhiệt + Tổng kết trận đấu
        cfg_snap = self._config.get_snapshot()
        alert_card = self._reg_frame(
            ctk.CTkFrame(page, corner_radius=12, fg_color=pal["card"], border_width=1, border_color=pal["border"]),
            "card",
        )
        alert_card.grid(row=3, column=0, columnspan=4, sticky="ew", padx=22, pady=(0, 10))

        self._thermal_alert_var = tk.BooleanVar(
            value=bool(cfg_snap.get("thermal_alert_enabled", True))
        )
        ctk.CTkSwitch(
            alert_card,
            text="Cảnh báo âm thanh thông minh khi máy quá nhiệt kéo dài (GPU ≥ 85°C / CPU ≥ 92°C)",
            variable=self._thermal_alert_var,
            progress_color=pal["danger"],
            command=self._on_thermal_alert_toggled,
        ).pack(anchor="w", padx=16, pady=(12, 6))

        self._match_summary_lbl = self._reg_label(
            ctk.CTkLabel(
                alert_card,
                text="★ Phiên chơi gần nhất: Đang chờ ghi nhận trận đấu tiếp theo...",
                font=ctk.CTkFont(family="Segoe UI", size=12, weight="bold"),
                text_color=pal["subtext"],
            ),
            "subtext",
        )
        self._match_summary_lbl.pack(anchor="w", padx=16, pady=(0, 12))

    def _create_metric_card(
        self, parent: ctk.CTkFrame, col: int, title: str, init_big: str, init_sub: str
    ) -> Tuple[ctk.CTkLabel, ctk.CTkLabel]:
        pal = self._palette()
        card = self._reg_frame(
            ctk.CTkFrame(parent, corner_radius=12, fg_color=pal["card"], border_width=1, border_color=pal["border"]),
            "card",
        )
        margin_l = 22 if col == 0 else 5
        margin_r = 22 if col == 3 else 5
        card.grid(row=1, column=col, sticky="nsew", padx=(margin_l, margin_r), pady=(0, 8))

        self._reg_label(
            ctk.CTkLabel(
                card,
                text=title,
                font=ctk.CTkFont(family="Segoe UI", size=10, weight="bold"),
                text_color=pal["muted"],
            ),
            "muted",
        ).pack(anchor="w", padx=14, pady=(10, 2))

        big_lbl = self._reg_label(
            ctk.CTkLabel(
                card,
                text=init_big,
                font=ctk.CTkFont(family="Consolas", size=22, weight="bold"),
                text_color=pal["text"],
            ),
            "text",
        )
        big_lbl.pack(anchor="w", padx=14, pady=0)

        sub_lbl = self._reg_label(
            ctk.CTkLabel(
                card,
                text=init_sub,
                font=ctk.CTkFont(family="Segoe UI", size=11),
                text_color=pal["subtext"],
            ),
            "subtext",
        )
        sub_lbl.pack(anchor="w", padx=14, pady=(2, 10))
        return big_lbl, sub_lbl

    # ------------------------------------------------------------------
    # Trang 4: Danh sách Game & Chụp Ảnh Màn Hình Đúng Màu (Ý tưởng #11)
    # ------------------------------------------------------------------
    def _build_page_games_and_shot(self, parent: ctk.CTkFrame) -> None:
        pal = self._palette()
        cfg_snap = self._config.get_snapshot()
        page = self._reg_frame(
            ctk.CTkFrame(parent, corner_radius=0, fg_color="transparent"), "transparent"
        )
        self._pages["games"] = page
        page.grid_columnconfigure(0, weight=1)

        self._reg_label(
            ctk.CTkLabel(
                page,
                text="DANH SÁCH GAME TỰ ĐỘNG & CHỤP ẢNH MÀU THỰC (TRUE-FILTER)",
                font=ctk.CTkFont(family="Segoe UI", size=16, weight="bold"),
                text_color=pal["text"],
            ),
            "text",
        ).grid(row=0, column=0, sticky="w", padx=22, pady=(16, 8))

        wl_card = self._reg_frame(
            ctk.CTkFrame(page, corner_radius=12, fg_color=pal["card"], border_width=1, border_color=pal["border"]),
            "card",
        )
        wl_card.grid(row=1, column=0, sticky="ew", padx=22, pady=(0, 10))
        wl_card.grid_columnconfigure(0, weight=1)

        self._whitelist_listbox = tk.Listbox(
            wl_card,
            height=6,
            bg=pal["card_inner"],
            fg=pal["text"],
            selectbackground=pal["accent"],
            selectforeground=pal["accent_fg"],
            activestyle="none",
            font=("Consolas", 11),
            relief=tk.FLAT,
            highlightthickness=1,
            highlightbackground=pal["border"],
        )
        self._whitelist_listbox.grid(row=0, column=0, columnspan=3, sticky="ew", padx=16, pady=(12, 8))
        self._whitelist_listbox.bind("<Delete>", lambda _e: self._on_remove_game())

        self._manual_exe_var = tk.StringVar(value="")
        exe_entry = ctk.CTkEntry(
            wl_card,
            textvariable=self._manual_exe_var,
            placeholder_text="Nhập tên tiến trình .exe (VD: cs2.exe, r5apex.exe, TslGame.exe)...",
            height=32,
        )
        exe_entry.grid(row=1, column=0, sticky="ew", padx=(16, 8), pady=(0, 8))
        exe_entry.bind("<Return>", lambda _e: self._on_add_manual_game())

        self._reg_accent_btn(
            ctk.CTkButton(
                wl_card,
                text="+ Thêm .exe",
                width=110,
                height=32,
                fg_color=pal["accent"],
                hover_color=pal["accent_hover"],
                text_color=pal["accent_fg"],
                font=ctk.CTkFont(family="Segoe UI", size=12, weight="bold"),
                command=self._on_add_manual_game,
            )
        ).grid(row=1, column=1, padx=4, pady=(0, 8))

        ctk.CTkButton(
            wl_card,
            text="Xóa mục chọn",
            width=120,
            height=32,
            fg_color=pal["danger"],
            hover_color="#C93033",
            text_color="#FFFFFF",
            command=self._on_remove_game,
        ).grid(row=1, column=2, padx=(4, 16), pady=(0, 8))

        # Chọn nhanh cửa sổ đang mở
        self._running_apps_menu = ctk.CTkOptionMenu(
            wl_card,
            values=["(Nhấn 'Quét cửa sổ' để liệt kê game đang chạy)"],
            height=30,
            fg_color=pal["card_inner"],
            button_color=pal["secondary"],
            text_color=pal["text"],
        )
        self._running_apps_menu.grid(row=2, column=0, sticky="ew", padx=(16, 8), pady=(0, 12))

        ctk.CTkButton(
            wl_card,
            text="🔄 Quét cửa sổ",
            width=110,
            height=30,
            fg_color=pal["card_inner"],
            hover_color=pal["nav_hover"],
            text_color=pal["text"],
            command=self._refresh_running_apps_picker,
        ).grid(row=2, column=1, padx=4, pady=(0, 12))

        ctk.CTkButton(
            wl_card,
            text="+ Thêm nhanh",
            width=120,
            height=30,
            fg_color=pal["success"],
            hover_color="#059669",
            text_color="#05080F",
            font=ctk.CTkFont(family="Segoe UI", size=12, weight="bold"),
            command=self._on_add_picked_app,
        ).grid(row=2, column=2, padx=(4, 16), pady=(0, 12))

        # Card True-Filter Screenshot (Ý tưởng #11)
        shot_card = self._reg_frame(
            ctk.CTkFrame(page, corner_radius=12, fg_color=pal["card"], border_width=1, border_color=pal["border"]),
            "card",
        )
        shot_card.grid(row=2, column=0, sticky="ew", padx=22, pady=(0, 10))
        shot_card.grid_columnconfigure(0, weight=1)

        self._shot_card_hdr_lbl = self._reg_label(
            ctk.CTkLabel(
                shot_card,
                text=f"📸  Chụp Ảnh Màn Hình Đúng Màu Đã Lọc (Phím tắt: {self._hk_label(ACTION_SCREENSHOT)})",
                font=ctk.CTkFont(family="Segoe UI", size=13, weight="bold"),
                text_color=pal["text"],
            ),
            "text",
        )
        self._shot_card_hdr_lbl.grid(row=0, column=0, columnspan=3, sticky="w", padx=16, pady=(12, 4))

        self._shot_clip_var = tk.BooleanVar(
            value=bool(cfg_snap.get("screenshot_clipboard", True))
        )
        ctk.CTkSwitch(
            shot_card,
            text="Tự động sao chép ảnh vào Clipboard (Bấm Ctrl + V gửi thẳng lên Discord)",
            variable=self._shot_clip_var,
            progress_color=pal["accent"],
            command=self._on_shot_options_changed,
        ).grid(row=1, column=0, columnspan=3, sticky="w", padx=16, pady=4)

        self._shot_wm_var = tk.BooleanVar(
            value=bool(cfg_snap.get("screenshot_watermark", True))
        )
        ctk.CTkSwitch(
            shot_card,
            text=f"Đóng dấu góc ảnh tinh tế (GAME++ · {AUTHOR_CREDIT} · FPS)",
            variable=self._shot_wm_var,
            progress_color=pal["accent"],
            command=self._on_shot_options_changed,
        ).grid(row=2, column=0, columnspan=3, sticky="w", padx=16, pady=4)

        shot_btn_row = self._reg_frame(
            ctk.CTkFrame(shot_card, fg_color="transparent"), "transparent"
        )
        shot_btn_row.grid(row=3, column=0, columnspan=3, sticky="ew", padx=16, pady=(6, 12))
        shot_btn_row.grid_columnconfigure(2, weight=1)

        self._reg_accent_btn(
            ctk.CTkButton(
                shot_btn_row,
                text="📸 Chụp Màn Hình Ngay",
                width=175,
                height=32,
                fg_color=pal["accent"],
                hover_color=pal["accent_hover"],
                text_color=pal["accent_fg"],
                font=ctk.CTkFont(family="Segoe UI", size=12, weight="bold"),
                command=self._on_take_screenshot_clicked,
            )
        ).grid(row=0, column=0, padx=(0, 8))

        ctk.CTkButton(
            shot_btn_row,
            text="📂 Mở Thư Mục Ảnh",
            width=150,
            height=32,
            fg_color=pal["card_inner"],
            hover_color=pal["nav_hover"],
            text_color=pal["text"],
            command=open_screenshots_folder,
        ).grid(row=0, column=1, padx=(0, 12))

        self._last_shot_lbl = self._reg_label(
            ctk.CTkLabel(
                shot_btn_row,
                text="Thư mục lưu: Pictures\\Game++",
                font=ctk.CTkFont(family="Segoe UI", size=11),
                text_color=pal["muted"],
            ),
            "muted",
        )
        self._last_shot_lbl.grid(row=0, column=2, sticky="w")

        self._reload_whitelist_ui()

    # ------------------------------------------------------------------
    # Trang 5: Hệ thống, Tùy chỉnh Phím tắt (Keybind Recorder) & Credit By NgNamm
    # ------------------------------------------------------------------
    def _build_page_optimizer(self, parent: ctk.CTkFrame) -> None:
        pal = self._palette()
        cfg_snap = self._config.get_snapshot()
        page = self._reg_frame(
            ctk.CTkScrollableFrame(parent, corner_radius=0, fg_color="transparent"),
            "transparent",
        )
        self._pages["optimizer"] = page
        page.grid_columnconfigure(0, weight=1)

        self._reg_label(
            ctk.CTkLabel(
                page,
                text="CÀI ĐẶT HỆ THỐNG, TÙY CHỈNH PHÍM TẮT & THÔNG TIN TÁC GIẢ",
                font=ctk.CTkFont(family="Segoe UI", size=16, weight="bold"),
                text_color=pal["text"],
            ),
            "text",
        ).grid(row=0, column=0, sticky="w", padx=22, pady=(14, 8))

        # Card 1: Tùy chỉnh Phím tắt Toàn cục (Click để gán phím mới!)
        hk_card = self._reg_frame(
            ctk.CTkFrame(
                page,
                corner_radius=12,
                fg_color=pal["card"],
                border_width=1,
                border_color=pal["border"],
            ),
            "card",
        )
        hk_card.grid(row=1, column=0, sticky="ew", padx=22, pady=(0, 10))
        hk_card.grid_columnconfigure(0, weight=1)

        hk_hdr = self._reg_frame(
            ctk.CTkFrame(hk_card, fg_color="transparent"), "transparent"
        )
        hk_hdr.grid(row=0, column=0, columnspan=4, sticky="ew", padx=16, pady=(12, 4))
        hk_hdr.grid_columnconfigure(0, weight=1)

        self._hotkeys_master_var = tk.BooleanVar(
            value=bool(cfg_snap.get("hotkeys_enabled", True))
        )
        ctk.CTkSwitch(
            hk_hdr,
            text="⌨️  Bật hệ thống Phím Tắt Toàn Cục (Click vào ô phím bên dưới để đổi phím)",
            variable=self._hotkeys_master_var,
            progress_color=pal["accent"],
            font=ctk.CTkFont(family="Segoe UI", size=13, weight="bold"),
            command=self._on_toggle_hotkeys_master,
        ).grid(row=0, column=0, sticky="w")

        ctk.CTkButton(
            hk_hdr,
            text="Khôi phục mặc định",
            width=142,
            height=28,
            fg_color=pal["card_inner"],
            hover_color=pal["nav_hover"],
            text_color=pal["subtext"],
            font=ctk.CTkFont(family="Segoe UI", size=11, weight="bold"),
            command=self._on_reset_default_hotkeys,
        ).grid(row=0, column=1, padx=(8, 0))

        self._reg_label(
            ctk.CTkLabel(
                hk_card,
                text="Mẹo: Hỗ trợ F1–F12 hoặc Ctrl/Alt/Shift + Phím bất kỳ. Nhấn Esc khi đang thu phím để hủy, hoặc bấm ✕ để gỡ phím.",
                font=ctk.CTkFont(family="Segoe UI", size=11),
                text_color=pal["muted"],
            ),
            "muted",
        ).grid(row=1, column=0, columnspan=4, sticky="w", padx=16, pady=(0, 6))

        saved_hks = cfg_snap.get("hotkeys", DEFAULT_HOTKEYS)
        for idx, (act_key, act_desc) in enumerate(HOTKEY_ACTION_SPECS, start=2):
            cur_combo = saved_hks.get(act_key, DEFAULT_HOTKEYS[act_key])

            self._reg_label(
                ctk.CTkLabel(
                    hk_card,
                    text=act_desc,
                    font=ctk.CTkFont(family="Segoe UI", size=12, weight="bold"),
                    text_color=pal["text"],
                ),
                "text",
            ).grid(row=idx, column=0, sticky="w", padx=(16, 8), pady=5)

            st_lbl = ctk.CTkLabel(
                hk_card,
                text="● Đang kiểm tra...",
                font=ctk.CTkFont(family="Segoe UI", size=11, weight="bold"),
                text_color=pal["muted"],
            )
            st_lbl.grid(row=idx, column=1, sticky="e", padx=8, pady=5)
            self._hk_status_lbls[act_key] = st_lbl

            rec_btn = ctk.CTkButton(
                hk_card,
                text=cur_combo if cur_combo else "(Chưa gán)",
                width=148,
                height=30,
                corner_radius=6,
                fg_color=pal["card_inner"],
                hover_color=pal["nav_hover"],
                text_color=pal["accent"] if cur_combo else pal["muted"],
                font=ctk.CTkFont(family="Consolas", size=12, weight="bold"),
                command=lambda ak=act_key: self._start_recording_hotkey(ak),
            )
            rec_btn.grid(row=idx, column=2, padx=(4, 4), pady=5)
            self._hk_record_btns[act_key] = rec_btn

            pad_bottom = 12 if idx == len(HOTKEY_ACTION_SPECS) + 1 else 5
            ctk.CTkButton(
                hk_card,
                text="✕",
                width=32,
                height=30,
                corner_radius=6,
                fg_color=pal["card_inner"],
                hover_color=pal["danger"],
                text_color=pal["muted"],
                command=lambda ak=act_key: self._clear_single_hotkey(ak),
            ).grid(row=idx, column=3, padx=(2, 16), pady=(5, pad_bottom))

        # Card 2: Khởi động cùng Windows & Chuột Esports
        opt_card = self._reg_frame(
            ctk.CTkFrame(
                page,
                corner_radius=12,
                fg_color=pal["card"],
                border_width=1,
                border_color=pal["border"],
            ),
            "card",
        )
        opt_card.grid(row=2, column=0, sticky="ew", padx=22, pady=(0, 10))
        opt_card.grid_columnconfigure(0, weight=1)

        self._startup_var = tk.BooleanVar(value=StartupRegistryManager.is_enabled())
        ctk.CTkSwitch(
            opt_card,
            text=f"Khởi động {DISPLAY_NAME} cùng Windows (chạy ngầm dưới System Tray)",
            variable=self._startup_var,
            progress_color=pal["success"],
            command=self._on_toggle_startup,
        ).grid(row=0, column=0, sticky="w", padx=16, pady=(12, 6))

        mouse_row = self._reg_frame(
            ctk.CTkFrame(opt_card, fg_color="transparent"), "transparent"
        )
        mouse_row.grid(row=1, column=0, sticky="ew", padx=16, pady=(2, 12))
        mouse_row.grid_columnconfigure(0, weight=1)

        accel_on = is_mouse_acceleration_enabled()
        self._mouse_accel_lbl = self._reg_label(
            ctk.CTkLabel(
                mouse_row,
                text=(
                    "⚠️ Gia tốc chuột Windows (Enhance Pointer Precision): ĐANG BẬT (Nên tắt khi chơi FPS)"
                    if accel_on
                    else "✓ Gia tốc chuột Windows (Enhance Pointer Precision): ĐÃ TẮT (Chuẩn thi đấu Esports)"
                ),
                font=ctk.CTkFont(family="Segoe UI", size=12, weight="bold"),
                text_color=pal["warning"] if accel_on else pal["success"],
            ),
            "status_keep",
        )
        self._mouse_accel_lbl.grid(row=0, column=0, sticky="w")

        self._disable_accel_btn = ctk.CTkButton(
            mouse_row,
            text="Tắt gia tốc chuột ngay",
            width=155,
            height=30,
            fg_color=pal["warning"],
            hover_color="#D49B24",
            text_color="#05080F",
            font=ctk.CTkFont(family="Segoe UI", size=12, weight="bold"),
            command=self._on_disable_mouse_accel,
        )
        if accel_on:
            self._disable_accel_btn.grid(row=0, column=1, padx=(8, 0))

        # Card 3: Tự động Kiểm tra & Cập nhật Phiên bản mới (GitHub Releases Auto-Updater)
        upd_card = self._reg_frame(
            ctk.CTkFrame(
                page,
                corner_radius=12,
                fg_color=pal["card"],
                border_width=1,
                border_color=pal["border"],
            ),
            "card",
        )
        upd_card.grid(row=3, column=0, sticky="ew", padx=22, pady=(0, 10))
        upd_card.grid_columnconfigure(2, weight=1)

        self._reg_label(
            ctk.CTkLabel(
                upd_card,
                text=self._t("p5_upd_hdr", ver=APP_VERSION),
                font=ctk.CTkFont(family="Segoe UI", size=13, weight="bold"),
                text_color=pal["text"],
            ),
            "text",
        ).grid(row=0, column=0, columnspan=3, sticky="w", padx=16, pady=(12, 4))

        self._auto_upd_var = tk.BooleanVar(
            value=bool(cfg_snap.get("auto_check_updates", True))
        )
        self._reg_i18n(
            ctk.CTkSwitch(
                upd_card,
                text=self._t("p5_upd_auto_sw"),
                variable=self._auto_upd_var,
                progress_color=pal["accent"],
                command=lambda: self._config.update_fields(
                    auto_check_updates=bool(self._auto_upd_var.get())
                ),
            ),
            "p5_upd_auto_sw",
        ).grid(row=1, column=0, columnspan=3, sticky="w", padx=16, pady=(2, 6))

        self._reg_i18n(
            self._reg_accent_btn(
                ctk.CTkButton(
                    upd_card,
                    text=self._t("p5_upd_check_btn"),
                    width=165,
                    height=30,
                    fg_color=pal["accent"],
                    hover_color=pal["accent_hover"],
                    text_color=pal["accent_fg"],
                    font=ctk.CTkFont(family="Segoe UI", size=12, weight="bold"),
                    command=lambda: self._trigger_update_check(silent=False),
                )
            ),
            "p5_upd_check_btn",
        ).grid(row=2, column=0, padx=(16, 8), pady=(2, 12), sticky="w")

        self._upd_install_btn = self._reg_i18n(
            ctk.CTkButton(
                upd_card,
                text=self._t("p5_upd_install_btn"),
                width=165,
                height=30,
                fg_color=pal["success"],
                hover_color="#059669",
                text_color="#05080F",
                font=ctk.CTkFont(family="Segoe UI", size=12, weight="bold"),
                command=self._on_install_update_clicked,
            ),
            "p5_upd_install_btn",
        )

        self._upd_status_lbl = self._reg_label(
            ctk.CTkLabel(
                upd_card,
                text=f"Phiên bản hiện tại: v{APP_VERSION}",
                font=ctk.CTkFont(family="Segoe UI", size=11),
                text_color=pal["muted"],
            ),
            "muted",
        )
        self._upd_status_lbl.grid(row=2, column=2, padx=(4, 16), pady=(2, 12), sticky="w")

        # Card 4: Credit chính thức By NgNamm
        about_card = self._reg_frame(
            ctk.CTkFrame(
                page,
                corner_radius=12,
                fg_color=pal["card"],
                border_width=1,
                border_color=pal["border"],
            ),
            "card",
        )
        about_card.grid(row=4, column=0, sticky="ew", padx=22, pady=(0, 12))

        self._reg_label(
            ctk.CTkLabel(
                about_card,
                text=f"⚡ GAME++ PRO GAMING SUITE  —  Developed {AUTHOR_CREDIT}",
                font=ctk.CTkFont(family="Segoe UI", size=14, weight="bold"),
                text_color=pal["text"],
            ),
            "text",
        ).pack(anchor="w", padx=16, pady=(12, 2))

        self._reg_label(
            ctk.CTkLabel(
                about_card,
                text=(
                    "Kiến trúc 0% giảm FPS (Windows DWM Magnification 5×5 + WDDM VidPnSource Kernel Telemetry).\n"
                    f"An toàn 100% với Riot Vanguard / FACEIT / VAC / EAC  ·  Crafted {AUTHOR_CREDIT}."
                ),
                justify="left",
                font=ctk.CTkFont(family="Segoe UI", size=11),
                text_color=pal["muted"],
            ),
            "muted",
        ).pack(anchor="w", padx=16, pady=(0, 12))

        self._refresh_hotkeys_ui()

    # ------------------------------------------------------------------
    # Điều hướng Tab & Đổi chủ đề Gaming trực tiếp
    # ------------------------------------------------------------------
    def _switch_tab(self, tab_key: str) -> None:
        self._active_tab = tab_key
        pal = self._palette()
        for key, frame in self._pages.items():
            if key == tab_key:
                frame.grid(row=0, column=0, sticky="nsew")
            else:
                frame.grid_forget()

        for key, btn in self._nav_buttons.items():
            is_sel = key == tab_key
            btn.configure(
                fg_color=pal["nav_active"] if is_sel else "transparent",
                text_color=pal["accent"] if is_sel else pal["subtext"],
            )

        if tab_key == "games":
            self._refresh_running_apps_picker()
        elif tab_key == "telemetry":
            self._redraw_sparkline_chart()

    def _on_theme_selected(self, label: str) -> None:
        key = THEME_LABEL_TO_KEY.get(label, "cyber_dark")
        if key == self._theme_key:
            return
        self._theme_key = key
        self._config.update_fields(theme=key)
        pal = self._palette()
        ctk.set_appearance_mode(pal["appearance"])

        if self._root is not None:
            self._root.configure(fg_color=pal["bg"])

        for widget, role in self._themed_frames:
            if role == "transparent":
                continue
            color = pal.get(role)
            if color:
                try:
                    if role == "card":
                        widget.configure(fg_color=color, border_color=pal["border"])
                    else:
                        widget.configure(fg_color=color)
                except Exception:
                    pass

        for widget, role in self._themed_labels:
            if role == "status_keep":
                continue
            color = pal.get(role)
            if color:
                try:
                    widget.configure(text_color=color)
                except Exception:
                    pass

        for btn in self._themed_accent_btns:
            try:
                btn.configure(
                    fg_color=pal["accent"],
                    hover_color=pal["accent_hover"],
                    text_color=pal["accent_fg"],
                )
            except Exception:
                pass

        for menu in (self._theme_menu, self._profile_menu, self._hud_mode_menu):
            if menu is not None:
                try:
                    menu.configure(
                        fg_color=pal["accent"],
                        button_color=pal["accent_hover"],
                        button_hover_color=pal["accent_hover"],
                        text_color=pal["accent_fg"],
                    )
                except Exception:
                    pass

        if self._credit_pill_lbl is not None:
            self._credit_pill_lbl.configure(text_color=pal["accent"])

        for key_nav, btn in self._nav_buttons.items():
            is_sel = key_nav == self._active_tab
            btn.configure(
                fg_color=pal["nav_active"] if is_sel else "transparent",
                hover_color=pal["nav_hover"],
                text_color=pal["accent"] if is_sel else pal["subtext"],
            )

        self._refresh_pos_buttons_style()
        self._refresh_hotkeys_ui()

        if self._whitelist_listbox is not None:
            self._whitelist_listbox.configure(
                bg=pal["card_inner"],
                fg=pal["text"],
                selectbackground=pal["accent"],
                selectforeground=pal["accent_fg"],
                highlightbackground=pal["border"],
            )

        if self._chart_canvas is not None:
            self._chart_canvas.configure(bg=pal["card_inner"])
            self._redraw_sparkline_chart()

    # ------------------------------------------------------------------
    # Xử lý Profiles & Màu sắc
    # ------------------------------------------------------------------
    def _get_profile_choices(self) -> List[str]:
        return [DEFAULT_PROFILE_LABEL] + self._config.get_whitelist()

    def _on_profile_selected(self, choice: str) -> None:
        self._selected_profile_key = choice
        if choice == DEFAULT_PROFILE_LABEL:
            self._use_custom_prof_switch.configure(state="disabled")
            self._use_custom_prof_var.set(False)
            sat, con, bri = self._config.get_filter_params()
        else:
            self._use_custom_prof_switch.configure(state="normal")
            prof = self._config.get_game_profile(choice)
            self._use_custom_prof_var.set(bool(prof.get("use_custom", False)))
            sat, con, bri = (
                float(prof["saturation"]),
                float(prof["contrast"]),
                float(prof["brightness"]),
            )
        self._load_values_into_sliders(sat, con, bri, preview=True)

    def _on_toggle_custom_profile(self) -> None:
        if self._selected_profile_key == DEFAULT_PROFILE_LABEL:
            return
        self._persist_and_preview_sliders()

    def _load_values_into_sliders(
        self, sat: float, con: float, bri: float, preview: bool = False
    ) -> None:
        self._suppress_slider_cb = True
        try:
            self._sat_slider.set(sat)
            self._con_slider.set(con)
            self._bri_slider.set(bri)
            self._sat_val_var.set(f"{sat:.2f}")
            self._con_val_var.set(f"{con:.2f}")
            self._bri_val_var.set(f"{bri:+.2f}")
        finally:
            self._suppress_slider_cb = False

        if preview and self._settings_visible and self._live_preview_var.get():
            self._watcher.update_live_preview(sat, con, bri)
        self._refresh_share_code_box()

    def _apply_preset_values(self, sat: float, con: float, bri: float) -> None:
        self._live_preview_var.set(True)
        self._load_values_into_sliders(sat, con, bri, preview=False)
        self._persist_and_preview_sliders(immediate_save=True)

    def _on_color_slider_dragged(self) -> None:
        if self._suppress_slider_cb:
            return
        if not self._live_preview_var.get():
            self._live_preview_var.set(True)
        sat = round(float(self._sat_slider.get()), 2)
        con = round(float(self._con_slider.get()), 2)
        bri = round(float(self._bri_slider.get()), 2)
        self._sat_val_var.set(f"{sat:.2f}")
        self._con_val_var.set(f"{con:.2f}")
        self._bri_val_var.set(f"{bri:+.2f}")
        self._persist_and_preview_sliders()

    def _persist_and_preview_sliders(self, immediate_save: bool = False) -> None:
        sat = round(clamp(float(self._sat_slider.get()), SATURATION_MIN, SATURATION_MAX), 2)
        con = round(clamp(float(self._con_slider.get()), CONTRAST_MIN, CONTRAST_MAX), 2)
        bri = round(clamp(float(self._bri_slider.get()), BRIGHTNESS_MIN, BRIGHTNESS_MAX), 2)

        if self._selected_profile_key == DEFAULT_PROFILE_LABEL:
            self._config.set_filter_params(sat, con, bri, save_now=immediate_save)
        else:
            if not self._use_custom_prof_var.get():
                self._use_custom_prof_var.set(True)
            self._config.set_game_profile(
                self._selected_profile_key,
                bool(self._use_custom_prof_var.get()),
                sat,
                con,
                bri,
                save_now=immediate_save,
            )

        if not immediate_save:
            self._schedule_config_save()

        if self._settings_visible and self._live_preview_var.get():
            self._watcher.update_live_preview(sat, con, bri)
        else:
            self._watcher.evaluate_now()
        self._refresh_share_code_box()

    def _on_toggle_live_preview(self) -> None:
        if self._live_preview_var.get() and self._settings_visible:
            sat = float(self._sat_slider.get())
            con = float(self._con_slider.get())
            bri = float(self._bri_slider.get())
            self._watcher.update_live_preview(sat, con, bri)
        else:
            self._watcher.stop_live_preview()

    def _on_warmth_changed(self) -> None:
        enabled = bool(self._night_warmth_var.get())
        w_val = round(float(self._warmth_slider.get()), 2)
        self._warmth_pct_var.set(f"{int(round(w_val * 100))}%")
        self._config.update_fields(
            save_now=False, night_warmth_enabled=enabled, night_warmth=w_val
        )
        self._schedule_config_save()

        if self._settings_visible and enabled:
            self._live_preview_var.set(False)
            self._watcher.update_live_preview(1.0, 1.0, 0.0, warmth=w_val)
        elif not self._live_preview_var.get():
            self._watcher.stop_live_preview()

    def _schedule_config_save(self) -> None:
        if self._root is None:
            self._config.save()
            return
        if self._save_after_id is not None:
            try:
                self._root.after_cancel(self._save_after_id)
            except Exception:
                pass
        self._save_after_id = self._root.after(200, self._flush_config_save)

    def _flush_config_save(self) -> None:
        self._save_after_id = None
        self._config.save()

    # ------------------------------------------------------------------
    # Xử lý Tùy biến Thanh HUD (#10) & Chụp Ảnh Màn Hình Màu Thực (#11)
    # ------------------------------------------------------------------
    def _on_hud_mode_changed(self, label: str) -> None:
        mode = HUD_LABEL_TO_MODE.get(label, "always")
        self._hud_manual_override = None
        self._config.update_fields(hud_mode=mode)
        self._sync_hud_visibility(force_raise=True)

    def _on_hud_opacity_changed(self, val: float) -> None:
        op = round(float(val), 2)
        if self._hud is not None:
            self._hud.set_opacity(op)
        self._config.update_fields(save_now=False, hud_opacity=op)
        self._schedule_config_save()

    def _on_hud_position_selected(self, pos_key: str) -> None:
        self._config.update_fields(hud_position=pos_key)
        if self._hud is not None:
            self._hud.set_position(pos_key)
        self._refresh_pos_buttons_style()
        self._refresh_hotkeys_ui()
        self._sync_hud_visibility(force_raise=True)

    def _refresh_pos_buttons_style(self) -> None:
        pal = self._palette()
        cur_pos = self._config.get_snapshot().get("hud_position", "top_center")
        for pk, btn in self._pos_buttons.items():
            is_sel = pk == cur_pos
            btn.configure(
                fg_color=pal["accent"] if is_sel else pal["card_inner"],
                hover_color=pal["accent_hover"] if is_sel else pal["nav_hover"],
                text_color=pal["accent_fg"] if is_sel else pal["text"],
            )

    def _on_hud_items_toggled(self) -> None:
        items_dict = {k: bool(v.get()) for k, v in self._hud_item_vars.items()}
        self._config.update_fields(hud_items=items_dict)
        if self._hud is not None:
            self._hud.set_items_config(items_dict)

    def _apply_minimal_hud_preset(self) -> None:
        minimal = {
            "brand": False,
            "fps": True,
            "fps_low": False,
            "frametime": False,
            "cpu_temp": True,
            "cpu_load": False,
            "gpu_temp": True,
            "gpu_load": False,
            "ram": False,
        }
        for k, val in minimal.items():
            if k in self._hud_item_vars:
                self._hud_item_vars[k].set(val)
        self._on_hud_items_toggled()

    def _apply_full_hud_preset(self) -> None:
        for k in self._hud_item_vars:
            self._hud_item_vars[k].set(True)
        self._on_hud_items_toggled()

    def _on_shot_options_changed(self) -> None:
        self._config.update_fields(
            screenshot_clipboard=bool(self._shot_clip_var.get()),
            screenshot_watermark=bool(self._shot_wm_var.get()),
        )

    def _on_take_screenshot_clicked(self) -> None:
        if self._screenshot_busy:
            return
        self._screenshot_busy = True
        cfg_snap = self._config.get_snapshot()
        cur_params = self._color_ctrl.current_params
        if not self._color_ctrl.is_filter_active:
            sat, con, bri = self._config.get_filter_params(self._watcher.last_foreground_exe)
            cur_params = (sat, con, bri, 0.0)

        snap = self._telemetry.latest
        game_ctx = self._watcher.last_foreground_exe if self._watcher.is_in_game else None

        def _bg_capture() -> None:
            saved = capture_true_filter_screenshot(
                color_params=cur_params,
                copy_clipboard=bool(cfg_snap.get("screenshot_clipboard", True)),
                add_watermark=bool(cfg_snap.get("screenshot_watermark", True)),
                fps=snap.fps,
                game_name=game_ctx,
                play_sound=True,
            )
            self._ui_queue.put(("screenshot_done", saved))

        threading.Thread(target=_bg_capture, name="GamePlusPlus_ShotWorker", daemon=True).start()

    def _show_top_toast(self, message: str) -> None:
        if self._root is None:
            return
        self._top_toast_lbl.configure(text=message)
        if self._toast_after_id is not None:
            try:
                self._root.after_cancel(self._toast_after_id)
            except Exception:
                pass
        self._toast_after_id = self._root.after(
            3800, lambda: self._top_toast_lbl.configure(text="")
        )

    # ------------------------------------------------------------------
    # Đồng bộ HUD, Biểu đồ Sparkline & Telemetry
    # ------------------------------------------------------------------
    def _on_thermal_alert_toggled(self) -> None:
        enabled = bool(self._thermal_alert_var.get())
        self._telemetry.thermal_alert_enabled = enabled
        self._config.update_fields(thermal_alert_enabled=enabled)

    def _toggle_hud_manual(self) -> None:
        if self._hud is None:
            return
        new_vis = not self._hud.is_visible
        self._hud_manual_override = new_vis
        if new_vis:
            self._hud.show()
        else:
            self._hud.hide()
        if self._tray_icon is not None:
            try:
                self._tray_icon.update_menu()
            except Exception:
                pass

    def _sync_hud_visibility(self, force_raise: bool = False) -> None:
        if self._hud is None or self._shutting_down:
            return
        if self._hud_manual_override is not None:
            should_show = self._hud_manual_override
        else:
            mode = self._config.get_snapshot().get("hud_mode", "always")
            if mode == "always":
                should_show = True
            elif mode == "in_game":
                should_show = self._watcher.is_in_game or self._watcher.is_force_enabled
            else:
                should_show = False

        if should_show:
            if force_raise and self._hud.is_visible:
                self._hud.hide()
            self._hud.show()
        else:
            self._hud.hide()

    def _handle_telemetry_ui_update(self, snap: TelemetrySnapshot) -> None:
        if self._hud is not None:
            self._hud.update_metrics(
                snap,
                filter_active=self._watcher.is_in_game or self._watcher.is_force_enabled,
            )

        if not self._settings_visible:
            return

        cpu_t_short = f"{snap.cpu_temp_c:.0f}°C" if snap.cpu_temp_c is not None else "N/A"
        gpu_t_short = f"{snap.gpu_temp_c:.0f}°C" if snap.gpu_temp_c is not None else "N/A"
        self._top_live_strip_lbl.configure(
            text=f"⚡ {snap.fps:3.0f} FPS   │   CPU {cpu_t_short} · {snap.cpu_load_pct:.0f}%   │   GPU {gpu_t_short}"
        )

        self._card_fps_big.configure(text=f"{snap.fps:.0f} FPS")
        self._card_fps_sub.configure(
            text=f"1% Low: {snap.fps_1pct_low:.0f} | {snap.frametime_ms:.1f} ms"
        )

        cpu_t = f"{snap.cpu_temp_c:.0f} °C" if snap.cpu_temp_c is not None else "N/A"
        self._card_cpu_big.configure(text=cpu_t)
        self._card_cpu_sub.configure(
            text=f"Load: {snap.cpu_load_pct:.0f}% | {snap.cpu_freq_ghz:.2f} GHz"
        )

        gpu_t = f"{snap.gpu_temp_c:.0f} °C" if snap.gpu_temp_c is not None else "N/A"
        gpu_l = f"{snap.gpu_load_pct:.0f}%" if snap.gpu_load_pct is not None else "--%"
        gpu_w = f"{snap.gpu_power_w:.1f} W" if snap.gpu_power_w is not None else snap.gpu_name[:12]
        self._card_gpu_big.configure(text=gpu_t)
        self._card_gpu_sub.configure(text=f"Load: {gpu_l} | {gpu_w}")

        vram_txt = (
            f"VRAM: {snap.gpu_vram_used_mb:.0f}/{snap.gpu_vram_total_mb:.0f} MB"
            if snap.gpu_vram_used_mb is not None and snap.gpu_vram_total_mb is not None
            else f"RAM: {snap.ram_pct:.0f}%"
        )
        self._card_ram_big.configure(text=f"{snap.ram_used_gb:.1f}/{snap.ram_total_gb:.0f} GB")
        self._card_ram_sub.configure(text=vram_txt)

        summary = self._telemetry.last_match_summary
        if summary is not None:
            mins, secs = divmod(summary.duration_sec, 60)
            p_gpu = f"{summary.peak_gpu_temp_c:.0f}°C" if summary.peak_gpu_temp_c else "N/A"
            p_cpu = f"{summary.peak_cpu_temp_c:.0f}°C" if summary.peak_cpu_temp_c else "N/A"
            self._match_summary_lbl.configure(
                text=(
                    f"★ Trận gần nhất ({summary.game_exe} · {mins}p{secs:02d}s): "
                    f"TB {summary.avg_fps:.0f} FPS | 1% Low {summary.fps_1pct_low:.0f} FPS | "
                    f"Đỉnh GPU {p_gpu} · CPU {p_cpu}"
                )
            )

        if self._active_tab == "telemetry":
            self._redraw_sparkline_chart()

    def _redraw_sparkline_chart(self) -> None:
        canvas = self._chart_canvas
        if canvas is None:
            return
        pal = self._palette()
        canvas.delete("all")
        w = max(340, int(canvas.winfo_width()))
        h = max(130, int(canvas.winfo_height()))

        for frac, label in ((0.2, "180 / 85°C"), (0.5, "100 / 60°C"), (0.8, "40 / 35°C")):
            y = int(h * frac)
            canvas.create_line(0, y, w, y, fill=pal["border"], dash=(3, 3))
            canvas.create_text(10, y - 8, anchor="w", text=label, fill=pal["muted"], font=("Consolas", 8))

        hist = self._telemetry.get_history()
        if len(hist) < 2:
            canvas.create_text(
                w // 2,
                h // 2,
                text="Đang thu thập dữ liệu biểu đồ phần cứng thời gian thực...",
                fill=pal["muted"],
                font=("Segoe UI", 10),
            )
            return

        max_fps_scale = max(180.0, max((s.fps for s in hist), default=144.0) * 1.1)
        n = len(hist)
        pad_x = 12
        usable_w = max(20, w - 2 * pad_x)

        def _plot_series(values: List[Optional[float]], v_min: float, v_max: float, color: str) -> None:
            pts: List[float] = []
            for idx, val in enumerate(values):
                if val is None:
                    continue
                x = pad_x + (idx / max(1, n - 1)) * usable_w
                norm = clamp((val - v_min) / max(1.0, v_max - v_min), 0.04, 0.96)
                y = h - norm * h
                pts.extend([x, y])
            if len(pts) >= 4:
                canvas.create_line(*pts, fill=color, width=2, smooth=True)

        _plot_series([s.fps for s in hist], 0.0, max_fps_scale, "#00F5A0")
        _plot_series([s.gpu_temp_c for s in hist], 20.0, 100.0, "#00D4FF")
        _plot_series([s.cpu_temp_c for s in hist], 20.0, 100.0, "#F59E0B")

    # ------------------------------------------------------------------
    # Quản lý Game & Tiện ích Hệ thống
    # ------------------------------------------------------------------
    def _reload_whitelist_ui(self) -> None:
        if self._whitelist_listbox is not None:
            self._whitelist_listbox.delete(0, tk.END)
            for item in self._config.get_whitelist():
                self._whitelist_listbox.insert(tk.END, f"  {item}")

        if self._profile_menu is not None:
            choices = self._get_profile_choices()
            self._profile_menu.configure(values=choices)
            if self._selected_profile_key not in choices:
                self._selected_profile_key = DEFAULT_PROFILE_LABEL
                self._profile_menu.set(DEFAULT_PROFILE_LABEL)

    def _on_add_manual_game(self) -> None:
        raw = self._manual_exe_var.get().strip()
        norm = normalize_exe_name(raw)
        if not norm:
            return
        added, clean = self._config.add_to_whitelist(norm)
        self._manual_exe_var.set("")
        if added:
            self._reload_whitelist_ui()
            self._watcher.evaluate_now()
        else:
            messagebox.showinfo("Đã có sẵn", f"'{clean}' đã nằm trong danh sách Game.", parent=self._root)

    def _on_remove_game(self) -> None:
        if self._whitelist_listbox is None:
            return
        sel = self._whitelist_listbox.curselection()
        if not sel:
            return
        exe = self._whitelist_listbox.get(sel[0]).strip()
        if self._config.remove_from_whitelist(exe):
            self._reload_whitelist_ui()
            self._watcher.evaluate_now()

    def _refresh_running_apps_picker(self) -> None:
        if self._running_apps_menu is None:
            return
        running = list_running_window_processes()
        vals = (
            [f"{exe}  —  {title}" for exe, title in running]
            if running
            else ["(Không tìm thấy cửa sổ ứng dụng nào)"]
        )
        self._running_apps_menu.configure(values=vals)
        self._running_apps_menu.set(vals[0])

    def _on_add_picked_app(self) -> None:
        if self._running_apps_menu is None:
            return
        picked = self._running_apps_menu.get()
        if not picked or picked.startswith("("):
            return
        exe_part = picked.split("  —  ")[0].strip()
        added, clean = self._config.add_to_whitelist(exe_part)
        if added:
            self._reload_whitelist_ui()
            self._watcher.evaluate_now()
        else:
            messagebox.showinfo("Đã có sẵn", f"'{clean}' đã nằm trong danh sách Game.", parent=self._root)

    def _on_toggle_startup(self) -> None:
        desired = bool(self._startup_var.get())
        if StartupRegistryManager.set_enabled(desired):
            self._config.set_start_with_windows(desired)
        else:
            self._startup_var.set(not desired)
            messagebox.showerror(
                "Lỗi Registry",
                "Không thể ghi khóa tự khởi động cùng Windows.",
                parent=self._root,
            )

    def _on_disable_mouse_accel(self) -> None:
        pal = self._palette()
        if disable_mouse_acceleration():
            self._mouse_accel_lbl.configure(
                text="✓ Gia tốc chuột Windows (Enhance Pointer Precision): ĐÃ TẮT (Chuẩn thi đấu Esports)",
                text_color=pal["success"],
            )
            self._disable_accel_btn.grid_forget()

    # ------------------------------------------------------------------
    # Xử lý Bộ thu Phím Tắt Trực Tiếp (Keybind Recorder)
    # ------------------------------------------------------------------
    def _start_recording_hotkey(self, action_key: str) -> None:
        if self._root is None:
            return
        # Nếu bấm lại vào nút đang thu -> hủy thu
        if self._recording_action == action_key:
            self._stop_recording_hotkey()
            return

        self._recording_action = action_key
        if self._hotkey_mgr is not None:
            self._hotkey_mgr.set_recording_mode(True)

        self._refresh_hotkeys_ui()
        btn = self._hk_record_btns.get(action_key)
        pal = self._palette()
        if btn is not None:
            btn.configure(
                text="⌨ Nhấn phím... (Esc)",
                fg_color=pal["warning"],
                text_color="#05080F",
            )
        self._root.bind("<KeyPress>", self._on_recorder_keypress)
        self._root.focus_force()

    def _stop_recording_hotkey(self) -> None:
        self._recording_action = None
        if self._root is not None:
            try:
                self._root.unbind("<KeyPress>")
            except Exception:
                pass
        if self._hotkey_mgr is not None:
            self._hotkey_mgr.set_recording_mode(False)
        self._refresh_hotkeys_ui()

    def _on_recorder_keypress(self, event: tk.Event) -> str:
        act = self._recording_action
        if not act:
            return "break"

        state, combo, err_msg = win32_vk_from_key_event(int(event.keycode))
        if state == "cancel":
            self._stop_recording_hotkey()
            self._show_top_toast("Đã hủy thao tác gán phím.")
            return "break"

        if state == "modifier_wait":
            btn = self._hk_record_btns.get(act)
            if btn is not None and combo:
                btn.configure(text=f"⌨ {combo}")
            return "break"

        if state == "invalid":
            if err_msg:
                self._show_top_toast(f"⚠️ {err_msg}")
            return "break"

        if state == "ok" and combo:
            cfg_snap = self._config.get_snapshot()
            new_hks = dict(cfg_snap.get("hotkeys", DEFAULT_HOTKEYS))
            # Nếu tổ hợp mới đang gắn cho một chức năng khác của Game++, tự động gỡ bên cũ để không trùng
            replaced_old = False
            for other_act, other_hk in list(new_hks.items()):
                if other_act != act and other_hk.lower() == combo.lower():
                    new_hks[other_act] = ""
                    replaced_old = True
            new_hks[act] = combo
            self._config.update_fields(hotkeys=new_hks)
            self._stop_recording_hotkey()
            self._apply_live_hotkeys_and_refresh()
            msg = (
                f"✓ Đã gán phím '{combo}' (đã tự gỡ trùng nội bộ)!"
                if replaced_old
                else f"✓ Đã lưu phím tắt mới: {combo}"
            )
            self._show_top_toast(msg)
        return "break"

    def _clear_single_hotkey(self, action_key: str) -> None:
        self._stop_recording_hotkey()
        new_hks = dict(self._config.get_snapshot().get("hotkeys", DEFAULT_HOTKEYS))
        new_hks[action_key] = ""
        self._config.update_fields(hotkeys=new_hks)
        self._apply_live_hotkeys_and_refresh()
        self._show_top_toast("Đã gỡ phím tắt cho mục vừa chọn.")

    def _on_toggle_hotkeys_master(self) -> None:
        if self._hotkeys_master_var is None:
            return
        self._stop_recording_hotkey()
        enabled = bool(self._hotkeys_master_var.get())
        self._config.update_fields(hotkeys_enabled=enabled)
        self._apply_live_hotkeys_and_refresh()

    def _on_reset_default_hotkeys(self) -> None:
        self._stop_recording_hotkey()
        if self._hotkeys_master_var is not None:
            self._hotkeys_master_var.set(True)
        self._config.update_fields(
            hotkeys_enabled=True, hotkeys=dict(DEFAULT_HOTKEYS)
        )
        self._apply_live_hotkeys_and_refresh()
        self._show_top_toast("✓ Đã khôi phục bộ phím tắt mặc định!")

    def _apply_live_hotkeys_and_refresh(self) -> None:
        snap = self._config.get_snapshot()
        hks = snap.get("hotkeys", DEFAULT_HOTKEYS)
        enabled = bool(snap.get("hotkeys_enabled", True))
        if self._hotkey_mgr is not None:
            self._hotkey_mgr.update_bindings(hks, enabled=enabled)
        if self._tray_icon is not None:
            try:
                self._tray_icon.update_menu()
            except Exception:
                pass
        self._refresh_hotkeys_ui()

    def _refresh_hotkeys_ui(self) -> None:
        pal = self._palette()
        snap = self._config.get_snapshot()
        hks = snap.get("hotkeys", DEFAULT_HOTKEYS)
        statuses = self._hotkey_mgr.get_statuses() if self._hotkey_mgr is not None else {}

        for act_key, _desc in HOTKEY_ACTION_SPECS:
            combo = hks.get(act_key, "")
            btn = self._hk_record_btns.get(act_key)
            if btn is not None and self._recording_action != act_key:
                btn.configure(
                    text=combo if combo else "(Chưa gán)",
                    fg_color=pal["card_inner"],
                    text_color=pal["accent"] if combo else pal["muted"],
                )
            st_lbl = self._hk_status_lbls.get(act_key)
            if st_lbl is not None:
                if not snap.get("hotkeys_enabled", True):
                    st_lbl.configure(text="○ Đã tắt", text_color=pal["muted"])
                elif not combo:
                    st_lbl.configure(text="○ Trống", text_color=pal["muted"])
                elif act_key in statuses:
                    ok, reason = statuses[act_key]
                    st_lbl.configure(
                        text=f"✓ {reason}" if ok else f"⚠️ {reason}",
                        text_color=pal["success"] if ok else pal["warning"],
                    )
                else:
                    st_lbl.configure(text="✓ Sẵn sàng", text_color=pal["success"])

        # Đồng bộ nhãn phím tắt động lên Topbar & các thẻ hướng dẫn
        if self._shot_quick_btn is not None:
            self._shot_quick_btn.configure(
                text=self._t("top_shot_btn", hk=self._hk_label(ACTION_SCREENSHOT))
            )
        if self._hud_mode_hdr_lbl is not None:
            self._hud_mode_hdr_lbl.configure(
                text=self._t("p2_mode_lbl", hk=self._hk_label(ACTION_TOGGLE_HUD))
            )
        if self._shot_card_hdr_lbl is not None:
            self._shot_card_hdr_lbl.configure(
                text=self._t("p4_shot_hdr", hk=self._hk_label(ACTION_SCREENSHOT))
            )

    # ------------------------------------------------------------------
    # Hệ sinh thái Mã Màu GPP, Đa ngôn ngữ (VI/EN) & Tự động Cập nhật
    # ------------------------------------------------------------------
    def _refresh_share_code_box(self) -> None:
        if self._share_code_var is None:
            return
        sat = round(float(self._sat_slider.get()), 2)
        con = round(float(self._con_slider.get()), 2)
        bri = round(float(self._bri_slider.get()), 2)
        w = (
            round(float(self._warmth_slider.get()), 2)
            if self._night_warmth_var.get()
            else 0.0
        )
        tag = (
            "GLOBAL"
            if self._selected_profile_key == DEFAULT_PROFILE_LABEL
            else self._selected_profile_key.replace(".exe", "")[:8]
        )
        self._share_code_var.set(encode_gpp_share_code(sat, con, bri, w, tag=tag))

    def _on_apply_hub_preset(self) -> None:
        if self._preset_hub_menu is None:
            return
        picked_lbl = self._preset_hub_menu.get()
        for preset in self._presets_list:
            if preset.display_name(self._lang) == picked_lbl:
                if preset.warmth > 0:
                    self._night_warmth_var.set(True)
                    self._warmth_slider.set(preset.warmth)
                    self._warmth_pct_var.set(f"{int(round(preset.warmth * 100))}%")
                    self._config.update_fields(
                        night_warmth_enabled=True, night_warmth=preset.warmth
                    )
                self._apply_preset_values(
                    preset.saturation, preset.contrast, preset.brightness
                )
                self._show_top_toast(
                    self._t("toast_code_applied", code=preset.to_share_code())
                )
                return

    def _on_sync_cloud_presets(self) -> None:
        repo = self._config.get_snapshot().get("github_repo", DEFAULT_GITHUB_REPO)

        def _worker() -> None:
            presets = fetch_online_community_presets(repo)
            self._ui_queue.put(("presets_synced", presets))

        threading.Thread(target=_worker, daemon=True).start()

    def _on_copy_share_code(self) -> None:
        if self._root is None or self._share_code_var is None:
            return
        self._refresh_share_code_box()
        code = self._share_code_var.get().strip()
        self._root.clipboard_clear()
        self._root.clipboard_append(code)
        self._root.update_idletasks()
        self._show_top_toast(self._t("toast_code_copied", code=code))

    def _on_import_typed_code(self) -> None:
        if self._share_code_var is None:
            return
        self._apply_raw_gpp_code_text(self._share_code_var.get())

    def _on_paste_share_code_from_clipboard(self) -> None:
        if self._root is None:
            return
        raw = ""
        try:
            raw = str(self._root.clipboard_get())
        except Exception:
            if self._share_code_var is not None:
                raw = self._share_code_var.get()
        self._apply_raw_gpp_code_text(raw)

    def _apply_raw_gpp_code_text(self, raw_text: str) -> None:
        parsed = decode_gpp_share_code(raw_text)
        if parsed is None:
            self._show_top_toast(self._t("toast_code_invalid"))
            return
        sat = float(parsed["saturation"])
        con = float(parsed["contrast"])
        bri = float(parsed["brightness"])
        warmth = float(parsed["warmth"])
        if warmth > 0:
            self._night_warmth_var.set(True)
            self._warmth_slider.set(warmth)
            self._warmth_pct_var.set(f"{int(round(warmth * 100))}%")
            self._config.update_fields(night_warmth_enabled=True, night_warmth=warmth)
        self._apply_preset_values(sat, con, bri)
        if self._share_code_var is not None:
            self._share_code_var.set(str(parsed["code"]))
        self._show_top_toast(self._t("toast_code_applied", code=parsed["code"]))

    def _on_language_selected(self, label: str) -> None:
        new_lang = LANG_LABEL_TO_CODE.get(label, "vi")
        if new_lang == self._lang:
            return
        self._lang = new_lang
        self._config.update_fields(language=new_lang)

        for widget, key in self._i18n_widgets:
            try:
                widget.configure(text=self._t(key))
            except Exception:
                pass

        if self._preset_hub_menu is not None and self._presets_list:
            vals = [p.display_name(self._lang) for p in self._presets_list]
            self._preset_hub_menu.configure(values=vals)
            self._preset_hub_menu.set(vals[0])

        self._refresh_hotkeys_ui()
        if self._tray_icon is not None:
            try:
                self._tray_icon.update_menu()
            except Exception:
                pass

    def _trigger_update_check(self, silent: bool = False) -> None:
        if self._update_busy:
            return
        self._update_busy = True
        repo = self._config.get_snapshot().get("github_repo", DEFAULT_GITHUB_REPO)
        if not silent and self._upd_status_lbl is not None:
            self._upd_status_lbl.configure(text="⏳ Đang kiểm tra GitHub Releases...")

        def _worker() -> None:
            res = check_github_update(repo_slug=repo, current_version=APP_VERSION)
            self._ui_queue.put(("update_checked", (res, silent)))

        threading.Thread(target=_worker, name="GamePlusPlus_UpdateCheck", daemon=True).start()

    def _on_install_update_clicked(self) -> None:
        info = self._latest_update_result
        if info is None or self._update_busy:
            return
        self._update_busy = True
        if self._upd_status_lbl is not None:
            self._upd_status_lbl.configure(text="⬇️ Đang tải bản cập nhật từ GitHub...")

        def _worker() -> None:
            ok, msg, should_exit = perform_self_update(info)
            self._ui_queue.put(("update_installed", (ok, msg, should_exit)))

        threading.Thread(target=_worker, name="GamePlusPlus_SelfUpdate", daemon=True).start()

    # ------------------------------------------------------------------
    # Hiển thị / Thu gọn cửa sổ & Vòng lặp sự kiện
    # ------------------------------------------------------------------
    def _show_settings_window(self) -> None:
        if self._root is None or self._shutting_down:
            return

        self._startup_var.set(StartupRegistryManager.is_enabled())
        self._reload_whitelist_ui()
        self._on_profile_selected(self._selected_profile_key)

        self._settings_visible = True
        if self._live_preview_var.get():
            sat = float(self._sat_slider.get())
            con = float(self._con_slider.get())
            bri = float(self._bri_slider.get())
            self._watcher.update_live_preview(sat, con, bri)

        self._handle_telemetry_ui_update(self._telemetry.latest)

        sw = self._root.winfo_screenwidth()
        sh = self._root.winfo_screenheight()
        x = max(0, (sw - 980) // 2)
        y = max(36, (sh - 640) // 2)
        self._root.geometry(f"980x640+{x}+{y}")

        self._root.deiconify()
        self._root.lift()
        try:
            self._root.focus_force()
        except Exception:
            pass
        self._sync_hud_visibility(force_raise=True)

    def _hide_settings_window(self) -> None:
        self._stop_recording_hotkey()
        self._flush_config_save()
        self._settings_visible = False
        self._watcher.stop_live_preview()
        if self._root is not None:
            self._root.withdraw()
        self._sync_hud_visibility(force_raise=True)

    def _poll_ui_queue(self) -> None:
        if self._shutting_down or self._root is None:
            return
        try:
            while True:
                cmd, payload = self._ui_queue.get_nowait()
                if cmd == "open_settings":
                    self._show_settings_window()
                elif cmd == "toggle_hud":
                    self._toggle_hud_manual()
                elif cmd == "take_screenshot":
                    self._on_take_screenshot_clicked()
                elif cmd == "screenshot_done":
                    self._screenshot_busy = False
                    saved_path = payload
                    if saved_path is not None:
                        if self._last_shot_lbl is not None:
                            self._last_shot_lbl.configure(
                                text=f"✓ Đã lưu: {saved_path.name} (Đã copy Clipboard)"
                            )
                        self._show_top_toast(
                            "✓ Đã chụp Màu Thực & Copy Clipboard (Ctrl+V vào Discord)!"
                        )
                    else:
                        self._show_top_toast("⚠️ Không thể chụp màn hình lúc này.")
                elif cmd == "refresh_hotkeys_ui":
                    self._refresh_hotkeys_ui()
                elif cmd == "presets_synced":
                    self._presets_list = payload
                    if self._preset_hub_menu is not None and self._presets_list:
                        vals = [p.display_name(self._lang) for p in self._presets_list]
                        self._preset_hub_menu.configure(values=vals)
                        self._preset_hub_menu.set(vals[0])
                    self._show_top_toast(
                        self._t("toast_preset_synced", count=len(self._presets_list))
                    )
                elif cmd == "update_checked":
                    self._update_busy = False
                    res, silent = payload
                    self._latest_update_result = res
                    pal = self._palette()
                    if res.checked_ok and res.has_update:
                        if self._upd_status_lbl is not None:
                            self._upd_status_lbl.configure(
                                text=f"🎉 Đã có bản v{res.latest_version}!",
                                text_color=pal["success"],
                            )
                        if self._upd_install_btn is not None:
                            self._upd_install_btn.grid(
                                row=2, column=1, padx=(0, 8), pady=(2, 12), sticky="w"
                            )
                        self._show_top_toast(
                            self._t("toast_update_avail", ver=res.latest_version)
                        )
                    elif res.checked_ok:
                        if self._upd_status_lbl is not None:
                            self._upd_status_lbl.configure(
                                text=f"✓ Đang ở bản mới nhất (v{APP_VERSION})",
                                text_color=pal["success"],
                            )
                        if not silent:
                            self._show_top_toast(self._t("toast_up_to_date", ver=APP_VERSION))
                    else:
                        if self._upd_status_lbl is not None and not silent:
                            self._upd_status_lbl.configure(
                                text=f"⚠️ Không kết nối được GitHub ({res.error_message})",
                                text_color=pal["warning"],
                            )
                elif cmd == "update_installed":
                    self._update_busy = False
                    ok, msg, should_exit = payload
                    self._show_top_toast(msg)
                    if self._upd_status_lbl is not None:
                        self._upd_status_lbl.configure(text=msg)
                    if ok and should_exit:
                        self._root.after(600, self._perform_exit)
                elif cmd == "watcher_state":
                    active, reason, _game = payload
                    pal = self._palette()
                    self._sidebar_status_lbl.configure(
                        text=f"● {reason}",
                        text_color=pal["success"] if active else pal["muted"],
                    )
                    self._sync_hud_visibility()
                elif cmd == "telemetry":
                    self._handle_telemetry_ui_update(payload)
                elif cmd == "sync_sliders":
                    if self._settings_visible:
                        self._on_profile_selected(self._selected_profile_key)
                elif cmd == "refresh_status":
                    self._sync_hud_visibility()
                elif cmd == "exit":
                    self._perform_exit()
                    return
        except queue.Empty:
            pass

        if not self._shutting_down and self._root is not None:
            self._root.after(80, self._poll_ui_queue)

    def _perform_exit(self) -> None:
        if self._shutting_down:
            return
        self._shutting_down = True
        self._settings_visible = False

        self._flush_config_save()

        if self._hud is not None:
            self._hud.destroy()
            self._hud = None

        try:
            self._watcher.stop()
        except Exception as exc:
            logger.error("Lỗi dừng watcher: %s", exc)

        try:
            self._telemetry.stop()
        except Exception as exc:
            logger.error("Lỗi dừng telemetry: %s", exc)

        if self._on_exit_cleanup is not None:
            try:
                self._on_exit_cleanup()
            except Exception as exc:
                logger.error("Lỗi trong callback dọn dẹp: %s", exc)

        if self._tray_icon is not None:
            try:
                self._tray_icon.stop()
            except Exception:
                pass

        if self._root is not None:
            try:
                for after_id in self._root.tk.call("after", "info"):
                    try:
                        self._root.after_cancel(after_id)
                    except Exception:
                        pass
                self._root.quit()
                self._root.destroy()
            except Exception:
                pass
            self._root = None

    def run(self) -> None:
        self._build_ui()
        self._start_tray_icon()
        self._telemetry.start()
        self._watcher.start()

        assert self._root is not None
        self._root.after(50, lambda: self._sync_hud_visibility(force_raise=True))
        if self._config.get_snapshot().get("auto_check_updates", True):
            self._root.after(3500, lambda: self._trigger_update_check(silent=True))
        self._root.after(80, self._poll_ui_queue)
        self._root.mainloop()
