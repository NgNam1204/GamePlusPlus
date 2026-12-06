"""
hud_overlay.py
Thanh Gaming HUD thế hệ mới của Game++ (By NgNamm):
- Cho phép tùy chỉnh linh hoạt 6 vị trí trên màn hình (Giữa-Trên, Trái-Trên, Phải-Trên,
  Giữa-Dưới, Trái-Dưới, Phải-Dưới).
- Cho phép bật/tắt độc lập từng thông số cần hiện (Logo GAME++, FPS, 1% Low, Frametime,
  Nhiệt độ CPU, % CPU, Nhiệt độ GPU, % GPU, RAM) — khung viên thuốc tự động co giãn chiều rộng
  vừa khít tuyệt đối, không thừa khoảng trống.
- Xuyên chuột 100% (WS_EX_TRANSPARENT | WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW).
"""

from __future__ import annotations

import ctypes
from ctypes import wintypes
import logging
import tkinter as tk
from typing import Dict, List, Optional, Tuple

from telemetry import TelemetrySnapshot

logger = logging.getLogger(__name__)

# Hằng số Win32 Extended Window Styles
GWL_EXSTYLE = -20
WS_EX_LAYERED = 0x00080000
WS_EX_TRANSPARENT = 0x00000020
WS_EX_TOOLWINDOW = 0x00000080
WS_EX_NOACTIVATE = 0x08000000
WS_EX_TOPMOST = 0x00000008

LWA_COLORKEY = 0x00000001
LWA_ALPHA = 0x00000002

HWND_TOPMOST = -1
SWP_NOSIZE = 0x0001
SWP_NOMOVE = 0x0002
SWP_NOACTIVATE = 0x0010
SWP_SHOWWINDOW = 0x0040

SM_CXSCREEN = 0
SM_CYSCREEN = 1
SPI_GETWORKAREA = 0x0030

CHROMA_HEX = "#010203"
CHROMA_COLORREF = 0x00030201

VALID_HUD_POSITIONS = (
    "top_center",
    "top_left",
    "top_right",
    "bottom_center",
    "bottom_left",
    "bottom_right",
)

DEFAULT_HUD_ITEMS: Dict[str, bool] = {
    "brand": True,
    "fps": True,
    "fps_low": False,
    "frametime": False,
    "cpu_temp": True,
    "cpu_load": True,
    "gpu_temp": True,
    "gpu_load": True,
    "ram": False,
}


def _temp_color(temp_c: Optional[float], normal_hex: str = "#E8ECF4") -> str:
    if temp_c is None:
        return "#8A94A6"
    if temp_c >= 85.0:
        return "#FF4655"  # Esports Red
    if temp_c >= 75.0:
        return "#F59E0B"  # Gaming Amber
    return normal_hex


class TopCenterGamingHUD:
    """
    Thanh HUD viên thuốc (Cyber Pill Bar) tùy biến toàn diện vị trí & thành phần hiển thị.
    Giữ tên lớp TopCenterGamingHUD (kèm bí danh CustomizableGamingHUD) để tương thích ngược.
    """

    HUD_HEIGHT = 34
    TOP_MARGIN = 8
    SIDE_MARGIN = 14
    BOTTOM_MARGIN = 12

    def __init__(
        self,
        master: tk.Misc,
        opacity: float = 0.92,
        position: str = "top_center",
        items_config: Optional[Dict[str, bool]] = None,
    ) -> None:
        self._master = master
        self._opacity = max(0.35, min(1.0, float(opacity)))
        self._position = position if position in VALID_HUD_POSITIONS else "top_center"
        self._items_cfg: Dict[str, bool] = dict(DEFAULT_HUD_ITEMS)
        if items_config:
            for k, v in items_config.items():
                if k in self._items_cfg:
                    self._items_cfg[k] = bool(v)

        self._visible = False
        self._filter_active = False
        self._current_width = 486
        self._last_snap = TelemetrySnapshot()
        self._layout_signature: Optional[Tuple[Any, ...]] = None
        self._text_item_ids: List[int] = []

        self._win = tk.Toplevel(master)
        self._win.withdraw()
        self._win.overrideredirect(True)
        self._win.configure(bg=CHROMA_HEX)
        self._win.attributes("-topmost", True)

        self._canvas = tk.Canvas(
            self._win,
            width=self._current_width,
            height=self.HUD_HEIGHT,
            bg=CHROMA_HEX,
            highlightthickness=0,
            bd=0,
        )
        self._canvas.pack(fill=tk.BOTH, expand=True)

        self._hwnd: Optional[int] = None
        self._render_pill()
        self._reposition()
        self._apply_win32_clickthrough()

    @property
    def HUD_WIDTH(self) -> int:
        return self._current_width

    @property
    def is_visible(self) -> bool:
        return self._visible

    @property
    def hwnd(self) -> Optional[int]:
        return self._hwnd

    @property
    def position(self) -> str:
        return self._position

    @property
    def items_config(self) -> Dict[str, bool]:
        return dict(self._items_cfg)

    def set_position(self, position: str) -> None:
        if position in VALID_HUD_POSITIONS:
            self._position = position
            self._reposition()

    def set_items_config(self, items_config: Dict[str, bool]) -> None:
        for k, v in items_config.items():
            if k in self._items_cfg:
                self._items_cfg[k] = bool(v)
        self._render_pill()
        self._reposition()

    def _build_segments(self) -> List[Tuple[str, str, bool]]:
        """Trả về danh sách [(text, hex_color, is_brand), ...] dựa trên lựa chọn người dùng."""
        s = self._last_snap
        cfg = self._items_cfg
        segs: List[Tuple[str, str, bool]] = []

        if cfg.get("brand", True):
            segs.append(("GAME++", "#FFFFFF", True))

        if cfg.get("fps", True):
            fps_v = int(round(s.fps))
            fps_col = (
                "#00F5A0"
                if fps_v >= 60
                else ("#F59E0B" if fps_v >= 30 else "#94A3B8")
            )
            segs.append((f"{fps_v:3d} FPS", fps_col, False))

        if cfg.get("fps_low", False):
            segs.append((f"1%L {int(round(s.fps_1pct_low)):d}", "#38BDF8", False))

        if cfg.get("frametime", False):
            segs.append((f"{s.frametime_ms:.1f} ms", "#A5B4FC", False))

        # Gộp thông minh CPU Temp & CPU Load
        show_ct = cfg.get("cpu_temp", True)
        show_cl = cfg.get("cpu_load", True)
        if show_ct or show_cl:
            ct_str = f"{s.cpu_temp_c:.0f}°C" if s.cpu_temp_c is not None else "N/A"
            cl_str = f"{s.cpu_load_pct:2.0f}%"
            if show_ct and show_cl:
                cpu_txt = f"CPU {ct_str} · {cl_str}"
            elif show_ct:
                cpu_txt = f"CPU {ct_str}"
            else:
                cpu_txt = f"CPU {cl_str}"
            segs.append((cpu_txt, _temp_color(s.cpu_temp_c if show_ct else None), False))

        # Gộp thông minh GPU Temp & GPU Load
        show_gt = cfg.get("gpu_temp", True)
        show_gl = cfg.get("gpu_load", True)
        if show_gt or show_gl:
            gt_str = f"{s.gpu_temp_c:.0f}°C" if s.gpu_temp_c is not None else "N/A"
            gl_str = f"{s.gpu_load_pct:2.0f}%" if s.gpu_load_pct is not None else "--%"
            if show_gt and show_gl:
                gpu_txt = f"GPU {gt_str} · {gl_str}"
            elif show_gt:
                gpu_txt = f"GPU {gt_str}"
            else:
                gpu_txt = f"GPU {gl_str}"
            segs.append((gpu_txt, _temp_color(s.gpu_temp_c if show_gt else None), False))

        if cfg.get("ram", False):
            segs.append((f"RAM {s.ram_used_gb:.1f}G", "#C084FC", False))

        # Nếu người dùng tắt toàn bộ checkbox, giữ lại nhãn tối thiểu để biết HUD còn đang bật
        if not segs:
            segs.append(("GAME++ HUD", "#00E5FF", True))

        return segs

    @staticmethod
    def _draw_rounded_poly(
        canvas: tk.Canvas,
        x1: int,
        y1: int,
        x2: int,
        y2: int,
        radius: int,
        fill: str,
        outline: str,
        width: int = 1,
    ) -> None:
        r = radius
        pts = [
            x1 + r, y1,
            x2 - r, y1,
            x2, y1,
            x2, y1 + r,
            x2, y2 - r,
            x2, y2,
            x2 - r, y2,
            x1 + r, y2,
            x1, y2,
            x1, y2 - r,
            x1, y1 + r,
            x1, y1,
        ]
        canvas.create_polygon(
            pts, smooth=True, splinesteps=24, fill=fill, outline=outline, width=width
        )

    def _render_pill(self) -> None:
        segs = self._build_segments()

        seg_widths: List[int] = []
        for text, _col, is_brand in segs:
            char_w = len(text) * 7 + (22 if is_brand else 8)
            seg_widths.append(max(58, char_w))

        pad_outer = 14
        sep_gap = 16
        total_w = max(
            110,
            int(
                pad_outer * 2
                + sum(seg_widths)
                + max(0, len(segs) - 1) * sep_gap
            ),
        )

        # Chỉ vẽ lại khung nền khi cấu trúc số mục, bề rộng hoặc trạng thái lọc màu thay đổi;
        # còn lại chỉ cập nhật nội dung chữ & màu tại chỗ (tiết kiệm >90% cấp phát GDI/Tk trong phiên chơi dài).
        sig = (
            total_w,
            self._filter_active,
            tuple(sw for sw in seg_widths),
            tuple(is_b for (_t, _c, is_b) in segs),
        )
        if sig == self._layout_signature and len(self._text_item_ids) == len(segs):
            for item_id, (text, col, _is_b) in zip(self._text_item_ids, segs):
                self._canvas.itemconfigure(item_id, text=text, fill=col)
            return

        self._layout_signature = sig
        self._text_item_ids.clear()
        self._canvas.delete("all")

        h = self.HUD_HEIGHT
        width_changed = total_w != self._current_width
        self._current_width = total_w
        if width_changed:
            self._canvas.configure(width=total_w, height=h)

        border_col = "#00F5A0" if self._filter_active else "#3B4256"
        accent_line_col = "#00F5A0" if self._filter_active else "#00E5FF"

        self._draw_rounded_poly(
            self._canvas,
            2,
            2,
            total_w - 2,
            h - 2,
            radius=15,
            fill="#0B0E14",
            outline=border_col,
            width=1,
        )
        self._canvas.create_line(
            22, 3, total_w - 22, 3, fill=accent_line_col, width=1
        )

        cy = h // 2
        cur_x = pad_outer
        for idx, ((text, col, is_brand), sw) in enumerate(zip(segs, seg_widths)):
            if is_brand:
                dot_col = "#00F5A0" if self._filter_active else "#00E5FF"
                self._canvas.create_oval(
                    cur_x + 2, cy - 4, cur_x + 10, cy + 4, fill=dot_col, outline=""
                )
                tid = self._canvas.create_text(
                    cur_x + 16,
                    cy,
                    anchor="w",
                    text=text,
                    fill=col,
                    font=("Segoe UI", 9, "bold"),
                )
            else:
                tid = self._canvas.create_text(
                    cur_x + sw // 2,
                    cy,
                    anchor="center",
                    text=text,
                    fill=col,
                    font=("Consolas", 9, "bold"),
                )
            self._text_item_ids.append(tid)
            cur_x += sw
            if idx < len(segs) - 1:
                sep_x = cur_x + sep_gap // 2
                self._canvas.create_line(
                    sep_x, 8, sep_x, h - 8, fill="#232938", width=1
                )
                cur_x += sep_gap

        if width_changed:
            self._reposition()

    def _get_screen_bounds(self) -> Tuple[int, int, int]:
        """Trả về (screen_width, screen_height, workarea_bottom)."""
        try:
            user32 = ctypes.windll.user32
            sw = int(user32.GetSystemMetrics(SM_CXSCREEN))
            sh = int(user32.GetSystemMetrics(SM_CYSCREEN))
            rect = wintypes.RECT()
            if user32.SystemParametersInfoW(SPI_GETWORKAREA, 0, ctypes.byref(rect), 0):
                work_bottom = int(rect.bottom)
            else:
                work_bottom = sh - 48
            if sw > 0 and sh > 0:
                return (sw, sh, work_bottom)
        except Exception:
            pass
        sw = self._win.winfo_screenwidth()
        sh = self._win.winfo_screenheight()
        return (sw, sh, sh - 48)

    def _reposition(self) -> None:
        sw, _sh, work_bottom = self._get_screen_bounds()
        w = self._current_width
        h = self.HUD_HEIGHT
        pos = self._position

        if "left" in pos:
            x = self.SIDE_MARGIN
        elif "right" in pos:
            x = max(0, sw - w - self.SIDE_MARGIN)
        else:
            x = max(0, (sw - w) // 2)

        if pos.startswith("bottom"):
            y = max(0, work_bottom - h - self.BOTTOM_MARGIN)
        else:
            y = self.TOP_MARGIN

        self._win.geometry(f"{w}x{h}+{x}+{y}")

    def _apply_win32_clickthrough(self) -> None:
        try:
            self._win.update_idletasks()
            user32 = ctypes.windll.user32
            raw_id = int(self._win.winfo_id())
            parent_id = int(user32.GetParent(raw_id))
            hwnd = parent_id if parent_id != 0 else raw_id
            self._hwnd = hwnd

            ex_style = int(user32.GetWindowLongW(hwnd, GWL_EXSTYLE))
            new_style = (
                ex_style
                | WS_EX_LAYERED
                | WS_EX_TRANSPARENT
                | WS_EX_TOOLWINDOW
                | WS_EX_NOACTIVATE
                | WS_EX_TOPMOST
            )
            user32.SetWindowLongW(hwnd, GWL_EXSTYLE, new_style)

            alpha_byte = int(round(self._opacity * 255))
            user32.SetLayeredWindowAttributes(
                hwnd,
                CHROMA_COLORREF,
                alpha_byte,
                LWA_COLORKEY | LWA_ALPHA,
            )
        except Exception as exc:
            logger.debug("Không thể gắn thuộc tính xuyên chuột Win32 cho HUD: %s", exc)

    def set_opacity(self, opacity: float) -> None:
        self._opacity = max(0.35, min(1.0, float(opacity)))
        if self._hwnd is not None:
            try:
                alpha_byte = int(round(self._opacity * 255))
                ctypes.windll.user32.SetLayeredWindowAttributes(
                    self._hwnd,
                    CHROMA_COLORREF,
                    alpha_byte,
                    LWA_COLORKEY | LWA_ALPHA,
                )
            except Exception:
                pass

    def set_filter_indicator(self, active: bool) -> None:
        if self._filter_active != bool(active):
            self._filter_active = bool(active)
            self._render_pill()

    def update_metrics(
        self, snap: TelemetrySnapshot, filter_active: Optional[bool] = None
    ) -> None:
        self._last_snap = snap
        if filter_active is not None:
            self._filter_active = bool(filter_active)
        self._render_pill()

        if self._visible and self._hwnd is not None:
            try:
                ctypes.windll.user32.SetWindowPos(
                    self._hwnd,
                    HWND_TOPMOST,
                    0,
                    0,
                    0,
                    0,
                    SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE,
                )
            except Exception:
                pass

    def show(self) -> None:
        if self._visible:
            return
        self._reposition()
        self._win.deiconify()
        self._apply_win32_clickthrough()
        if self._hwnd is not None:
            try:
                ctypes.windll.user32.SetWindowPos(
                    self._hwnd,
                    HWND_TOPMOST,
                    0,
                    0,
                    0,
                    0,
                    SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW,
                )
            except Exception:
                pass
        self._visible = True

    def hide(self) -> None:
        if not self._visible:
            return
        self._visible = False
        try:
            self._win.withdraw()
        except Exception:
            pass

    def destroy(self) -> None:
        self._visible = False
        try:
            self._win.destroy()
        except Exception:
            pass


CustomizableGamingHUD = TopCenterGamingHUD
