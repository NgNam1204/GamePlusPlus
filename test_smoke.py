"""
test_smoke.py
Bộ kiểm thử tự động toàn diện cho Game++ (By NgNamm):
1. color_matrix.py: Ma trận đơn vị, Saturation/Contrast/Brightness, Night Warmth và TLS Magnification.dll.
2. telemetry.py: WDDM VidPnSource FPS, CPU Temp/Load, GPU Temp/Load (NVML) và Post-Match Summary.
3. hud_overlay.py: Tùy chỉnh 6 vị trí neo (Top/Bottom, Left/Center/Right), tự co giãn kích thước khi chọn
   thông số hiển thị và cờ xuyên chuột Win32 (WS_EX_TRANSPARENT).
4. screenshot.py: Chụp ảnh True-Filter trùng khớp 100% RGB với ma trận DWM & đóng dấu watermark By NgNamm.
5. tray_ui.py & main.py: Biểu tượng Esports Game++ (.ico), 4 chủ đề Gaming (Cyber/Valorant/Discord/Arctic),
   GlobalHotkeys (Alt+F9/F10/F12) & SingleInstanceMutex.
"""

from __future__ import annotations

import ctypes
from pathlib import Path
import tempfile
import threading
import time
import tkinter as tk
import unittest
from unittest.mock import patch

from PIL import Image

from color_matrix import (
    BRIGHTNESS_NEUTRAL,
    CONTRAST_NEUTRAL,
    SATURATION_NEUTRAL,
    WARMTH_NEUTRAL,
    ColorMatrixController,
    build_color_matrix,
    build_identity_matrix,
    is_identity_matrix,
    transform_rgb_sample,
)
from hud_overlay import (
    GWL_EXSTYLE,
    SM_CXSCREEN,
    WS_EX_LAYERED,
    WS_EX_NOACTIVATE,
    WS_EX_TRANSPARENT,
    TopCenterGamingHUD,
)
from main import SingleInstanceMutex
from i18n import SUPPORTED_LANGUAGES, tr
from optimizer import (
    ACTION_SCREENSHOT,
    ACTION_TOGGLE_HUD,
    HOTKEY_ID_SCREENSHOT,
    HOTKEY_ID_TOGGLE_HUD,
    GlobalHotkeyManager,
    is_mouse_acceleration_enabled,
    normalize_hotkey_string,
    parse_hotkey_string,
)
from presets import BUILTIN_PRESETS, decode_gpp_share_code, encode_gpp_share_code
from screenshot import apply_color_matrix_to_image, draw_watermark_badge
from telemetry import TelemetryEngine, TelemetrySnapshot
from tray_ui import (
    AUTHOR_CREDIT,
    TrayAndSettingsApp,
    create_game_plus_icon,
    export_app_ico_file,
)
from updater import APP_VERSION, is_newer_version, is_trusted_github_url, parse_semver
from watcher import (
    ConfigManager,
    WindowWatcher,
    get_foreground_process_name,
    list_running_window_processes,
)


class TestColorMatrixAndWarmth(unittest.TestCase):
    def test_default_is_exact_identity(self) -> None:
        matrix = build_color_matrix(
            SATURATION_NEUTRAL, CONTRAST_NEUTRAL, BRIGHTNESS_NEUTRAL, WARMTH_NEUTRAL
        )
        self.assertTrue(is_identity_matrix(matrix))
        self.assertEqual(matrix, build_identity_matrix())

    def test_night_warmth_reduces_blue_channel_smoothly(self) -> None:
        warm_matrix = build_color_matrix(1.0, 1.0, 0.0, warmth=0.5)
        r_out, g_out, b_out = transform_rgb_sample((1.0, 1.0, 1.0), warm_matrix)
        self.assertAlmostEqual(r_out, 1.0, places=4)
        self.assertLess(g_out, 1.0)
        self.assertLess(b_out, g_out)

    def test_cross_thread_magnification_api_lifecycle(self) -> None:
        ctrl = ColorMatrixController()
        results = []
        try:
            self.assertTrue(ctrl.initialize())

            def worker_task() -> None:
                results.append(ctrl.apply_filter(1.65, 1.05, 0.02, warmth=0.0))
                results.append(ctrl.reset_to_default())

            t = threading.Thread(target=worker_task)
            t.start()
            t.join(timeout=3.0)
            self.assertEqual(results, [True, True])
        finally:
            ctrl.shutdown()
            self.assertFalse(ctrl.is_initialized)


class TestTrueFilterScreenshotAndIcon(unittest.TestCase):
    def test_true_filter_image_transform_matches_dwm_math_and_watermark(self) -> None:
        raw = Image.new("RGB", (320, 180), (180, 90, 60))
        filtered = apply_color_matrix_to_image(raw, 1.70, 1.08, 0.03, warmth=0.15)
        m = build_color_matrix(1.70, 1.08, 0.03, warmth=0.15)
        exp = tuple(int(round(c * 255)) for c in transform_rgb_sample((180 / 255, 90 / 255, 60 / 255), m))
        self.assertEqual(filtered.getpixel((10, 10)), exp)

        stamped = draw_watermark_badge(filtered, fps=168.0, context_label="VALORANT")
        self.assertEqual(stamped.size, (320, 180))

    def test_esports_icon_and_ico_export(self) -> None:
        self.assertEqual(AUTHOR_CREDIT, "By NgNamm")
        img = create_game_plus_icon(128)
        self.assertEqual(img.size, (128, 128))
        self.assertEqual(img.mode, "RGBA")

        with tempfile.TemporaryDirectory() as tmp_dir:
            ico_file = Path(tmp_dir) / "game_plus_plus.ico"
            out = export_app_ico_file(ico_file)
            self.assertIsNotNone(out)
            self.assertTrue(ico_file.exists())
            self.assertGreater(ico_file.stat().st_size, 1000)


class TestTelemetryAndSessionAnalytics(unittest.TestCase):
    def test_live_hardware_sensors_and_match_summary(self) -> None:
        engine = TelemetryEngine()
        try:
            time.sleep(0.06)
            snap = engine.sample_once()
            self.assertGreaterEqual(snap.fps, 0.0)
            self.assertGreater(snap.ram_total_gb, 0.0)
            self.assertTrue(snap.cpu_temp_c is None or 15.0 <= snap.cpu_temp_c <= 115.0)
            self.assertTrue(snap.gpu_temp_c is None or 15.0 <= snap.gpu_temp_c <= 115.0)

            engine.notify_game_session("VALORANT-Win64-Shipping.exe")
            engine._session_start_ts -= 10.0
            time.sleep(0.06)
            engine.sample_once()
            engine.notify_game_session(None)
            summary = engine.last_match_summary
            self.assertIsNotNone(summary)
            assert summary is not None
            self.assertEqual(summary.game_exe, "VALORANT-Win64-Shipping.exe")
        finally:
            engine.stop()


class TestCustomizableHUDPositionsAndItems(unittest.TestCase):
    def test_hud_positions_dynamic_width_and_clickthrough(self) -> None:
        root = tk.Tk()
        root.withdraw()
        hud = TopCenterGamingHUD(root, opacity=0.92, position="top_center")
        try:
            hud.show()
            hud.update_metrics(
                TelemetrySnapshot(
                    fps=172.0,
                    fps_1pct_low=148.0,
                    frametime_ms=5.8,
                    cpu_temp_c=74.0,
                    cpu_load_pct=38.0,
                    gpu_temp_c=58.0,
                    gpu_load_pct=44.0,
                    ram_used_gb=18.2,
                ),
                filter_active=True,
            )
            root.update_idletasks()

            screen_w = int(ctypes.windll.user32.GetSystemMetrics(SM_CXSCREEN))
            expected_center_x = max(0, (screen_w - hud.HUD_WIDTH) // 2)
            self.assertEqual(hud._win.winfo_x(), expected_center_x)
            self.assertEqual(hud._win.winfo_y(), hud.TOP_MARGIN)

            # Kiểm tra đổi vị trí sang Góc Trái-Trên & Góc Phải-Trên
            hud.set_position("top_left")
            root.update_idletasks()
            self.assertEqual(hud._win.winfo_x(), hud.SIDE_MARGIN)

            hud.set_position("top_right")
            root.update_idletasks()
            self.assertEqual(hud._win.winfo_x(), max(0, screen_w - hud.HUD_WIDTH - hud.SIDE_MARGIN))

            # Kiểm tra tự co giãn chiều rộng khi bật đầy đủ vs chỉ hiện FPS
            hud.set_items_config({k: True for k in hud.items_config})
            full_w = hud.HUD_WIDTH
            hud.set_items_config(
                {
                    "brand": False,
                    "fps": True,
                    "fps_low": False,
                    "frametime": False,
                    "cpu_temp": False,
                    "cpu_load": False,
                    "gpu_temp": False,
                    "gpu_load": False,
                    "ram": False,
                }
            )
            mini_w = hud.HUD_WIDTH
            self.assertLess(mini_w, full_w)

            ex_style = int(ctypes.windll.user32.GetWindowLongW(hud.hwnd, GWL_EXSTYLE))
            self.assertTrue(bool(ex_style & WS_EX_TRANSPARENT))
            self.assertTrue(bool(ex_style & WS_EX_LAYERED))
            self.assertTrue(bool(ex_style & WS_EX_NOACTIVATE))
        finally:
            hud.destroy()
            root.destroy()


class TestPerGameProfilesAndWatcher(unittest.TestCase):
    def test_foreground_and_process_picker_are_safe(self) -> None:
        fg = get_foreground_process_name()
        self.assertTrue(fg is None or isinstance(fg, str))
        self.assertIsInstance(list_running_window_processes(), list)

    def test_per_game_profiles_and_night_warmth_cutoff_in_game(self) -> None:
        with tempfile.TemporaryDirectory() as tmp_dir:
            cfg = ConfigManager(Path(tmp_dir) / "config.json")
            cfg.set_filter_params(1.60, 1.05, 0.01)
            cfg.add_to_whitelist("cs2.exe")
            cfg.set_game_profile("cs2.exe", use_custom=True, saturation=1.85, contrast=1.12, brightness=0.04)
            cfg.update_fields(night_warmth_enabled=True, night_warmth=0.40)

            applied = []
            mock_color = ColorMatrixController()
            try:
                with patch.object(
                    mock_color,
                    "apply_filter",
                    side_effect=lambda s, c, b, w=0.0, force_refresh=False: applied.append(
                        (round(s, 2), round(c, 2), round(b, 2), round(w, 2))
                    )
                    or True,
                ):
                    watcher = WindowWatcher(cfg, mock_color)
                    with patch("watcher.get_foreground_process_info", return_value=("chrome.exe", 1234)):
                        watcher.evaluate_now()
                        self.assertEqual(applied[-1], (1.0, 1.0, 0.0, 0.40))
                    with patch("watcher.get_foreground_process_info", return_value=("cs2.exe", 3333)):
                        watcher.evaluate_now()
                        self.assertEqual(applied[-1], (1.85, 1.12, 0.04, 0.0))
            finally:
                mock_color.shutdown()


class TestPresetsI18nAndUpdater(unittest.TestCase):
    def test_gpp_share_code_encode_decode_and_discord_chat_extract(self) -> None:
        code = encode_gpp_share_code(1.75, 1.08, 0.02, warmth=0.0, tag="VALPRO")
        self.assertEqual(code, "GPP1-VALPRO-S175-C108-B+02-W00")

        # Trích xuất thành công ngay cả khi dán cả câu tin nhắn trên Discord
        chat_msg = f"Anh em thử mã màu nét căng này đi: {code} bắn bao dính!"
        parsed = decode_gpp_share_code(chat_msg)
        self.assertIsNotNone(parsed)
        assert parsed is not None
        self.assertAlmostEqual(float(parsed["saturation"]), 1.75, places=2)
        self.assertAlmostEqual(float(parsed["contrast"]), 1.08, places=2)
        self.assertAlmostEqual(float(parsed["brightness"]), 0.02, places=2)
        self.assertGreaterEqual(len(BUILTIN_PRESETS), 6)

    def test_bilingual_i18n_and_updater_semver(self) -> None:
        self.assertIn("vi", SUPPORTED_LANGUAGES)
        self.assertIn("en", SUPPORTED_LANGUAGES)
        self.assertIn("Chụp", tr("vi", "top_shot_btn", hk="Alt+F12"))
        self.assertIn("True-Shot", tr("en", "top_shot_btn", hk="Alt+F12"))

        self.assertEqual(parse_semver("v3.1.2"), (3, 1, 2))
        self.assertTrue(is_newer_version("v3.1.0", APP_VERSION))
        self.assertFalse(is_newer_version(APP_VERSION, APP_VERSION))
        self.assertTrue(is_trusted_github_url("https://github.com/NgNamm/GamePlusPlus/releases/download/v3.0.0/Game++.exe"))
        self.assertFalse(is_trusted_github_url("http://evil.example.com/Game++.exe"))


class TestHotkeysMutexAndModernGamingUI(unittest.TestCase):
    def test_custom_hotkey_parsing_guardrails_and_hot_reload(self) -> None:
        # Chấp nhận tổ hợp Ctrl/Alt/Shift + Phím và phím F1..F12 đơn lẻ
        self.assertEqual(normalize_hotkey_string("ctrl + shift + g"), "Ctrl+Shift+G")
        self.assertEqual(normalize_hotkey_string("f8"), "F8")
        self.assertEqual(normalize_hotkey_string(""), "")

        # Chặn gán phím di chuyển đơn lẻ như 'W', 'Space' để bảo vệ thao tác trong game
        self.assertIsNone(parse_hotkey_string("W"))
        self.assertIsNone(parse_hotkey_string("Space"))

        hk = GlobalHotkeyManager(
            callbacks={
                ACTION_TOGGLE_HUD: lambda: None,
                ACTION_SCREENSHOT: lambda: None,
            },
            hotkey_map={
                ACTION_TOGGLE_HUD: "Ctrl+Shift+F10",
                ACTION_SCREENSHOT: "Ctrl+Shift+F11",
            },
            enabled=True,
        )
        hk.start()
        try:
            st1 = hk.get_statuses()
            self.assertIn(ACTION_TOGGLE_HUD, st1)

            # Kiểm tra Hot-Reload đổi phím trực tiếp và tắt toàn cục
            st2 = hk.update_bindings(
                {ACTION_TOGGLE_HUD: "Ctrl+Alt+F8", ACTION_SCREENSHOT: ""},
                enabled=True,
            )
            self.assertEqual(st2[ACTION_SCREENSHOT], (True, "Không gán phím"))

            st_off = hk.update_bindings(
                {ACTION_TOGGLE_HUD: "Ctrl+Alt+F8", ACTION_SCREENSHOT: ""},
                enabled=False,
            )
            self.assertFalse(st_off[ACTION_TOGGLE_HUD][0])
        finally:
            hk.stop()

    def test_hotkeys_and_mutex(self) -> None:
        self.assertIsInstance(is_mouse_acceleration_enabled(), bool)
        hk = GlobalHotkeyManager(
            {HOTKEY_ID_TOGGLE_HUD: lambda: None, HOTKEY_ID_SCREENSHOT: lambda: None}
        )
        hk.start()
        hk.stop()

        m1 = SingleInstanceMutex("Local\\GamePlusPlus_Test_Mutex_v3")
        m2 = SingleInstanceMutex("Local\\GamePlusPlus_Test_Mutex_v3")
        try:
            self.assertTrue(m1.acquire())
            self.assertFalse(m2.acquire())
        finally:
            m1.release()
            m2.release()

    def test_full_gaming_ui_4_themes_and_hud_studio(self) -> None:
        with tempfile.TemporaryDirectory() as tmp_dir:
            cfg = ConfigManager(Path(tmp_dir) / "config.json")
            color = ColorMatrixController()
            watcher = WindowWatcher(cfg, color)
            telem = TelemetryEngine(target_pid_provider=lambda: watcher.last_foreground_pid)
            app = TrayAndSettingsApp(cfg, watcher, telem, color_controller=color, on_exit_cleanup=color.shutdown)
            watcher._on_state_change = app.notify_watcher_state_changed
            telem._on_snapshot = app.notify_telemetry_snapshot

            observed_hud = []

            def driver() -> None:
                deadline = time.time() + 5.0
                while not watcher._running and time.time() < deadline:
                    time.sleep(0.05)
                time.sleep(0.2)
                observed_hud.append(app._is_hud_currently_shown())
                app.request_open_settings()
                time.sleep(0.35)
                if app._root is not None:
                    app._root.after(0, lambda: app._switch_tab("hud"))
                    time.sleep(0.1)
                    app._root.after(0, lambda: app._on_hud_position_selected("top_right"))
                    app._root.after(0, app._apply_minimal_hud_preset)
                    time.sleep(0.12)
                    for th in ("Valorant Tactical", "Discord Nitro Dark", "Arctic Gaming Light", "Cyber Neon (Dark)"):
                        app._root.after(0, lambda t=th: app._on_theme_selected(t))
                        time.sleep(0.1)
                    app._root.after(0, lambda: app._on_language_selected("English (EN)"))
                    time.sleep(0.1)
                    app._root.after(0, lambda: app._on_language_selected("Tiếng Việt (VI)"))
                    time.sleep(0.1)
                    app._root.after(0, lambda: app._switch_tab("optimizer"))
                    time.sleep(0.1)
                    app._root.after(0, lambda: app._clear_single_hotkey(ACTION_SCREENSHOT))
                    app._root.after(0, app._on_reset_default_hotkeys)
                    time.sleep(0.1)
                    app._root.after(0, app._hide_settings_window)
                time.sleep(0.25)
                observed_hud.append(app._is_hud_currently_shown())
                app.request_exit()

            threading.Thread(target=driver, daemon=True).start()
            app.run()

            self.assertEqual(observed_hud, [True, True])
            self.assertFalse(color.is_filter_active)


if __name__ == "__main__":
    unittest.main(verbosity=2)
