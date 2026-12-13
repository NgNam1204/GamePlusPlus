"""
i18n.py
Bộ từ điển Đa ngôn ngữ (Tiếng Việt / English) cho Game++ (By NgNamm).
Cho phép chuyển đổi ngôn ngữ trực tiếp ngay trong giao diện điều khiển mà không cần khởi động lại.
"""

from __future__ import annotations

from typing import Any, Dict

SUPPORTED_LANGUAGES: Dict[str, str] = {
    "vi": "Tiếng Việt (VI)",
    "en": "English (EN)",
}
LANG_LABEL_TO_CODE: Dict[str, str] = {v: k for k, v in SUPPORTED_LANGUAGES.items()}

STRINGS: Dict[str, Dict[str, str]] = {
    "vi": {
        "nav_color": "🎨   Màu Sắc & Preset",
        "nav_hud": "🎯   Tùy Biến Thanh HUD",
        "nav_telemetry": "📊   FPS & Nhiệt Độ",
        "nav_games": "📸   Game & Chụp Ảnh",
        "nav_optimizer": "⌨️   Hệ Thống & Update",
        "theme_header": "CHỦ ĐỀ & NGÔN NGỮ",
        "status_ready": "● Đang canh cửa sổ Game",
        "top_shot_btn": "📸 Chụp Màu Thực ({hk})",
        "top_hud_btn": "👁️ Ẩn/Hiện HUD",
        "default_profile": "🌐 Mặc định chung (Tất cả Game)",
        # Page 1: Color & Preset Ecosystem
        "p1_title": "BỘ LỌC MÀU DWM 5×5, HỒ SƠ GAME & CHIA SẺ MÃ MÀU",
        "p1_profile_lbl": "Cấu hình cho:",
        "p1_custom_sw": "Thông số riêng",
        "p1_share_title": "🔗 Hệ Sinh Thái Preset Cộng Đồng & Mã Chia Sẻ (GPP-Code):",
        "p1_apply_preset": "Áp dụng",
        "p1_copy_code": "📋 Copy Mã Màu",
        "p1_paste_code": "📥 Dán Mã (Clipboard)",
        "p1_sync_cloud": "☁️ Đồng bộ",
        "p1_sat_title": "Saturation (Độ rực màu / Digital Vibrance)",
        "p1_sat_sub": "1.00 – 2.20 · Thi đấu FPS khuyên dùng: 1.65 – 1.80",
        "p1_con_title": "Contrast (Độ tương phản tách nền địch)",
        "p1_con_sub": "0.80 – 1.50 · Mặc định cân bằng: 1.05",
        "p1_bri_title": "Brightness (Độ sáng rõ góc tối)",
        "p1_bri_sub": "-0.20 – +0.20 · Mặc định: +0.02",
        "p1_live_preview": "Xem trước trực tiếp (Live Preview)",
        "p1_btn_neutral": "Màu gốc (1.0)",
        "p1_btn_darkmap": "Map Tối (+Sáng)",
        "p1_btn_reset": "Reset chuẩn (1.65)",
        "p1_warmth_sw": "Bảo vệ mắt ban đêm ngoài Desktop (Tự động ngắt lọc vàng ngay khi vào Game)",
        "p1_warmth_lbl": "Độ ấm màu Desktop:",
        # Page 2: HUD Studio
        "p2_title": "TÙY BIẾN VỊ TRÍ & THÔNG SỐ HIỂN THỊ TRÊN THANH HUD",
        "p2_mode_lbl": "Chế độ hoạt động HUD (Phím tắt: {hk}):",
        "p2_opacity_lbl": "Độ đậm nền kính HUD:",
        "p2_pos_lbl": "Vị trí neo thanh HUD trên màn hình (Click để di chuyển tức thì):",
        "p2_items_lbl": "Chọn những thông số hiển thị trên HUD (Khung tự co giãn vừa khít):",
        "p2_btn_minimal": "Chế độ Tối Giản",
        "p2_btn_full": "Hiện Đầy Đủ",
        # Page 3: Telemetry
        "p3_title": "GIÁM SÁT PHẦN CỨNG THỜI GIAN THỰC & PHÂN TÍCH TRẬN ĐẤU",
        "p3_c_fps": "TỐC ĐỘ KHUNG HÌNH",
        "p3_c_cpu": "VI XỬ LÝ (CPU)",
        "p3_c_gpu": "ĐỒ HỌA (GPU)",
        "p3_c_ram": "BỘ NHỚ RAM / VRAM",
        "p3_legend": "Biểu đồ 90 giây:",
        "p3_thermal_sw": "Cảnh báo âm thanh thông minh khi máy quá nhiệt kéo dài (GPU ≥ 85°C / CPU ≥ 92°C)",
        "p3_no_match": "★ Phiên chơi gần nhất: Đang chờ ghi nhận trận đấu tiếp theo...",
        # Page 4: Games & Screenshot
        "p4_title": "DANH SÁCH GAME TỰ ĐỘNG & CHỤP ẢNH MÀU THỰC (TRUE-FILTER)",
        "p4_placeholder_exe": "Nhập tên tiến trình .exe (VD: cs2.exe, r5apex.exe, TslGame.exe)...",
        "p4_btn_add_exe": "+ Thêm .exe",
        "p4_btn_remove": "Xóa mục chọn",
        "p4_btn_scan": "🔄 Quét cửa sổ",
        "p4_btn_add_win": "+ Thêm nhanh",
        "p4_shot_hdr": "📸  Chụp Ảnh Màn Hình Đúng Màu Đã Lọc (Phím tắt: {hk})",
        "p4_shot_clip": "Tự động sao chép ảnh vào Clipboard (Bấm Ctrl + V gửi thẳng lên Discord)",
        "p4_shot_wm": "Đóng dấu góc ảnh tinh tế (GAME++ · By NgNamm · FPS)",
        "p4_btn_shot_now": "📸 Chụp Màn Hình Ngay",
        "p4_btn_open_dir": "📂 Mở Thư Mục Ảnh",
        # Page 5: System, Hotkeys & Auto-Updater
        "p5_title": "PHÍM TẮT TÙY CHỈNH, CẬP NHẬT TỰ ĐỘNG & HỆ THỐNG",
        "p5_hk_master": "⌨️  Bật Phím Tắt Toàn Cục (Click vào ô phím để gán phím mới)",
        "p5_hk_reset": "Khôi phục mặc định",
        "p5_hk_tip": "Mẹo: Hỗ trợ F1–F12 hoặc Ctrl/Alt/Shift + Phím. Nhấn Esc để hủy thu phím, bấm ✕ để gỡ.",
        "p5_startup_sw": "Khởi động Game++ cùng Windows (chạy ngầm dưới System Tray)",
        "p5_upd_hdr": "🚀  Cập Nhật Phần Mềm Tự Động (GitHub Releases — Phiên bản v{ver})",
        "p5_upd_auto_sw": "Tự động kiểm tra bản cập nhật mới khi mở ứng dụng",
        "p5_upd_check_btn": "🔄 Kiểm tra cập nhật",
        "p5_upd_install_btn": "⬇️ Tải & Cập nhật ngay",
        # Tray & Toasts
        "tray_open": "Mở trung tâm Game++ (By NgNamm)",
        "tray_shot": "Chụp màn hình Đúng Màu ({hk})",
        "tray_hud": "Hiện / Ẩn thanh HUD ({hk})",
        "tray_filter": "Bật / Tắt bộ lọc màu ({hk})",
        "tray_pause": "Tạm dừng tự động nhận diện (Pause)",
        "tray_exit": "Thoát Game++ (Khôi phục màu gốc)",
        "toast_code_copied": "📋 Đã sao chép Mã Màu: {code}",
        "toast_code_applied": "✓ Đã nhập Mã Màu thành công: {code}",
        "toast_code_invalid": "⚠️ Không tìm thấy mã màu GPP1 hợp lệ trong Clipboard!",
        "toast_preset_synced": "☁️ Đã đồng bộ {count} Preset màu mới nhất!",
        "toast_up_to_date": "✓ Bạn đang dùng phiên bản Game++ mới nhất (v{ver})!",
        "toast_update_avail": "🎉 Có bản mới v{ver}! Vào mục 'Hệ Thống & Update' để nâng cấp.",
    },
    "en": {
        "nav_color": "🎨   Color & Presets",
        "nav_hud": "🎯   HUD Studio",
        "nav_telemetry": "📊   FPS & Thermals",
        "nav_games": "📸   Games & Capture",
        "nav_optimizer": "⌨️   System & Update",
        "theme_header": "THEME & LANGUAGE",
        "status_ready": "● Watching Game Windows",
        "top_shot_btn": "📸 True-Shot ({hk})",
        "top_hud_btn": "👁️ Toggle HUD",
        "default_profile": "🌐 Global Default (All Games)",
        # Page 1: Color & Preset Ecosystem
        "p1_title": "DWM 5×5 COLOR FILTER, PROFILES & SHAREABLE CODES",
        "p1_profile_lbl": "Active Profile:",
        "p1_custom_sw": "Custom Override",
        "p1_share_title": "🔗 Community Preset Hub & Shareable Color Code (GPP-Code):",
        "p1_apply_preset": "Apply",
        "p1_copy_code": "📋 Copy Code",
        "p1_paste_code": "📥 Paste Code",
        "p1_sync_cloud": "☁️ Sync Hub",
        "p1_sat_title": "Saturation (Digital Vibrance)",
        "p1_sat_sub": "1.00 – 2.20 · Recommended for FPS: 1.65 – 1.80",
        "p1_con_title": "Contrast (Target Separation)",
        "p1_con_sub": "0.80 – 1.50 · Balanced Default: 1.05",
        "p1_bri_title": "Brightness (Shadow Visibility)",
        "p1_bri_sub": "-0.20 – +0.20 · Default: +0.02",
        "p1_live_preview": "Real-time Live Preview",
        "p1_btn_neutral": "Neutral (1.0)",
        "p1_btn_darkmap": "Dark Map (+Bright)",
        "p1_btn_reset": "Reset Default (1.65)",
        "p1_warmth_sw": "Desktop Night Eye-Care (Auto-disables warmth inside Games)",
        "p1_warmth_lbl": "Desktop Warmth:",
        # Page 2: HUD Studio
        "p2_title": "CUSTOMIZE HUD POSITION & DISPLAYED METRICS",
        "p2_mode_lbl": "HUD Visibility Mode (Hotkey: {hk}):",
        "p2_opacity_lbl": "HUD Glass Opacity:",
        "p2_pos_lbl": "Screen Anchor Position (Click to move instantly):",
        "p2_items_lbl": "Select HUD Metrics (Pill bar auto-resizes to fit):",
        "p2_btn_minimal": "Minimal Preset",
        "p2_btn_full": "Show All",
        # Page 3: Telemetry
        "p3_title": "REAL-TIME HARDWARE TELEMETRY & MATCH ANALYTICS",
        "p3_c_fps": "FRAME RATE (FPS)",
        "p3_c_cpu": "PROCESSOR (CPU)",
        "p3_c_gpu": "GRAPHICS (GPU)",
        "p3_c_ram": "MEMORY RAM / VRAM",
        "p3_legend": "90s Live Graph:",
        "p3_thermal_sw": "Smart Audio Alert on sustained overheating (GPU ≥ 85°C / CPU ≥ 92°C)",
        "p3_no_match": "★ Latest Match: Waiting for next game session...",
        # Page 4: Games & Screenshot
        "p4_title": "GAME WHITELIST & TRUE-FILTER SCREENSHOT",
        "p4_placeholder_exe": "Enter process .exe name (e.g. cs2.exe, r5apex.exe, TslGame.exe)...",
        "p4_btn_add_exe": "+ Add .exe",
        "p4_btn_remove": "Remove Selected",
        "p4_btn_scan": "🔄 Scan Windows",
        "p4_btn_add_win": "+ Quick Add",
        "p4_shot_hdr": "📸  True-Filter Color Screenshot (Hotkey: {hk})",
        "p4_shot_clip": "Auto-copy screenshot to Clipboard (Press Ctrl + V directly in Discord)",
        "p4_shot_wm": "Add subtle corner badge (GAME++ · By NgNamm · FPS)",
        "p4_btn_shot_now": "📸 Capture Now",
        "p4_btn_open_dir": "📂 Open Folder",
        # Page 5: System, Hotkeys & Auto-Updater
        "p5_title": "CUSTOM HOTKEYS, AUTO-UPDATE & SYSTEM SETTINGS",
        "p5_hk_master": "⌨️  Enable Global Hotkeys (Click any key box below to rebind)",
        "p5_hk_reset": "Reset Defaults",
        "p5_hk_tip": "Tip: Supports F1–F12 or Ctrl/Alt/Shift + Key. Press Esc to cancel, ✕ to unbind.",
        "p5_startup_sw": "Launch Game++ at Windows Startup (minimized to System Tray)",
        "p5_upd_hdr": "🚀  Automatic Software Update (GitHub Releases — Version v{ver})",
        "p5_upd_auto_sw": "Automatically check for updates on startup",
        "p5_upd_check_btn": "🔄 Check for Updates",
        "p5_upd_install_btn": "⬇️ Download & Update",
        # Tray & Toasts
        "tray_open": "Open Game++ Hub (By NgNamm)",
        "tray_shot": "True-Filter Screenshot ({hk})",
        "tray_hud": "Show / Hide HUD ({hk})",
        "tray_filter": "Force Toggle Color Filter ({hk})",
        "tray_pause": "Pause Auto-Detection",
        "tray_exit": "Exit Game++ (Restore Colors)",
        "toast_code_copied": "📋 Copied Color Code: {code}",
        "toast_code_applied": "✓ Applied Color Code: {code}",
        "toast_code_invalid": "⚠️ No valid GPP1 color code found in Clipboard!",
        "toast_preset_synced": "☁️ Synced {count} community color presets!",
        "toast_up_to_date": "✓ You are running the latest Game++ version (v{ver})!",
        "toast_update_avail": "🎉 Update v{ver} available! Open 'System & Update' to install.",
    },
}


def tr(lang: str, key: str, **kwargs: Any) -> str:
    """Tra cứu chuỗi bản địa hóa theo ngôn ngữ ('vi' hoặc 'en') an toàn."""
    table = STRINGS.get(lang, STRINGS["vi"])
    template = table.get(key) or STRINGS["vi"].get(key) or key
    if kwargs:
        try:
            return template.format(**kwargs)
        except Exception:
            return template
    return template
