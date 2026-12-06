#pragma once
// ui_html.hpp — Giao diện người dùng đồng bộ thế hệ mới cho Game++ v4.0 Native (By NgNamm)
// Thiết kế hệ thống Token kép chuẩn WCAG AA/AAA:
// - Obsidian Pro Dark: Nền tối sâu dịu mắt khi chơi đêm, điểm nhấn sắc nét không chói.
// - Daylight Studio Light: Khắc phục triệt để lỗi chữ mờ ở bản 3.0 — sử dụng mực Slate đậm (#0F172A / #334155 / #475569),
//   viền phân tách rõ (#CBD5E1 / #94A3B8) và bảng màu nhấn đậm tương phản cao (#4338CA / #047857 / #B45309 / #BE123C).

#include <string>

namespace gpp {

inline std::string build_settings_html() {
    std::string html;
    html.reserve(68000);

    html += R"GPPHTML(<!DOCTYPE html>
<html lang="vi" data-theme="dark">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>Game++ v4.0 — By NgNamm</title>
<style>
/* =========================================================================
   1. UNIFIED DESIGN TOKENS — HIGH CONTRAST IN BOTH DARK & LIGHT MODES
   ========================================================================= */
:root, [data-theme="dark"] {
  color-scheme: dark;
  --bg-app: #0B0F19;
  --bg-sidebar: #0F1624;
  --bg-topbar: rgba(15, 22, 36, 0.92);
  --bg-card: #131C2E;
  --bg-subtle: #19243A;
  --bg-hover: #21304C;
  --bg-input: #0D1422;

  --border-subtle: #22304A;
  --border-strong: #354A70;
  --shadow-card: 0 4px 16px rgba(0, 0, 0, 0.28);

  --text-primary: #F8FAFC;    /* Contrast 18.1:1 */
  --text-secondary: #CBD5E1;  /* Contrast 12.2:1 */
  --text-muted: #94A3B8;      /* Contrast 6.4:1 */
  --text-on-accent: #FFFFFF;

  --accent: #6366F1;
  --accent-hover: #4F46E5;
  --accent-text: #A5B4FC;
  --accent-soft: rgba(99, 102, 241, 0.16);
  --accent-border: rgba(129, 140, 248, 0.38);

  --ok-text: #34D399;
  --ok-bg: rgba(16, 185, 129, 0.15);
  --ok-border: rgba(52, 211, 153, 0.35);

  --warn-text: #FBBF24;
  --warn-bg: rgba(245, 158, 11, 0.16);
  --warn-border: rgba(251, 191, 36, 0.36);

  --err-text: #FB7185;
  --err-bg: rgba(244, 63, 94, 0.16);
  --err-border: rgba(251, 113, 133, 0.36);

  --info-text: #38BDF8;
  --chart-grid: rgba(148, 163, 184, 0.14);
  --chart-fps: #34D399;
  --chart-gpu: #F59E0B;
  --chart-cpu: #60A5FA;
  --slider-track: #263654;
  --scrollbar-thumb: #2D3F61;
}

[data-theme="light"] {
  color-scheme: light;
  --bg-app: #EEF2F6;
  --bg-sidebar: #FFFFFF;
  --bg-topbar: rgba(255, 255, 255, 0.95);
  --bg-card: #FFFFFF;
  --bg-subtle: #F1F5F9;
  --bg-hover: #E2E8F0;
  --bg-input: #F8FAFC;

  --border-subtle: #CBD5E1;
  --border-strong: #94A3B8;
  --shadow-card: 0 2px 8px rgba(15, 23, 42, 0.06);

  --text-primary: #0F172A;    /* Contrast 17.4:1 — cực kỳ sắc nét */
  --text-secondary: #334155;  /* Contrast 10.1:1 — dễ đọc tuyệt đối */
  --text-muted: #475569;      /* Contrast 7.0:1  — không bao giờ mờ nhạt */
  --text-on-accent: #FFFFFF;

  --accent: #4F46E5;
  --accent-hover: #4338CA;
  --accent-text: #3730A3;     /* Contrast 9.4:1 trên nền sáng */
  --accent-soft: #EEF2FF;
  --accent-border: #A5B4FC;

  --ok-text: #065F46;         /* Xanh ngọc đậm rõ nét trên nền sáng */
  --ok-bg: #D1FAE5;
  --ok-border: #6EE7B7;

  --warn-text: #92400E;       /* Vàng hổ phách đậm rõ nét */
  --warn-bg: #FEF3C7;
  --warn-border: #FCD34D;

  --err-text: #9F1239;        /* Đỏ hồng đậm rõ nét */
  --err-bg: #FFE4E6;
  --err-border: #FDA4AF;

  --info-text: #0369A1;
  --chart-grid: rgba(15, 23, 42, 0.10);
  --chart-fps: #059669;
  --chart-gpu: #D97706;
  --chart-cpu: #2563EB;
  --slider-track: #CBD5E1;
  --scrollbar-thumb: #94A3B8;
}

/* =========================================================================
   2. RESET & BASE TYPOGRAPHY
   ========================================================================= */
* { box-sizing: border-box; margin: 0; padding: 0; user-select: none; }
input, textarea, code, .selectable { user-select: text; }

html, body {
  width: 100%; height: 100%; overflow: hidden;
  font-family: "Segoe UI Variable Text", "Segoe UI", system-ui, -apple-system, sans-serif;
  font-size: 13.5px; line-height: 1.45;
  background: var(--bg-app); color: var(--text-primary);
  -webkit-font-smoothing: antialiased;
  transition: background-color 0.16s ease, color 0.16s ease;
}

::-webkit-scrollbar { width: 7px; height: 7px; }
::-webkit-scrollbar-track { background: transparent; }
::-webkit-scrollbar-thumb { background: var(--scrollbar-thumb); border-radius: 99px; }

/* =========================================================================
   3. SHELL LAYOUT (SIDEBAR + TOPBAR + MAIN SCROLL VIEW)
   ========================================================================= */
.app-shell {
  display: grid;
  grid-template-columns: 228px 1fr;
  width: 100vw; height: 100vh;
}

.sidebar {
  background: var(--bg-sidebar);
  border-right: 1px solid var(--border-subtle);
  display: flex; flex-direction: column;
  padding: 18px 12px 14px;
  gap: 6px;
}

.brand-box {
  display: flex; align-items: center; gap: 11px;
  padding: 6px 10px 16px;
  border-bottom: 1px solid var(--border-subtle);
  margin-bottom: 8px;
}
.brand-logo {
  width: 38px; height: 38px; border-radius: 10px;
  background: linear-gradient(135deg, #4F46E5 0%, #06B6D4 100%);
  color: #FFF; font-weight: 800; font-size: 15px; letter-spacing: -0.5px;
  display: flex; align-items: center; justify-content: center;
  box-shadow: 0 3px 10px rgba(79, 70, 229, 0.32);
  flex-shrink: 0;
}
.brand-title { font-size: 16.5px; font-weight: 800; color: var(--text-primary); letter-spacing: -0.3px; line-height: 1.15; }
.brand-sub { font-size: 11.5px; font-weight: 600; color: var(--accent-text); margin-top: 2px; }

.nav-item {
  display: flex; align-items: center; gap: 10px;
  width: 100%; padding: 10px 12px;
  border: 1px solid transparent; border-radius: 9px;
  background: transparent; color: var(--text-secondary);
  font-size: 13.5px; font-weight: 600; text-align: left;
  cursor: pointer; transition: all 0.14s ease;
}
.nav-item:hover { background: var(--bg-subtle); color: var(--text-primary); }
.nav-item.active {
  background: var(--accent-soft);
  color: var(--accent-text);
  border-color: var(--accent-border);
  font-weight: 700;
}
.nav-icon { width: 18px; height: 18px; display: inline-flex; align-items: center; justify-content: center; flex-shrink: 0; font-size: 15px; }

.sidebar-footer {
  margin-top: auto;
  padding: 12px 10px 4px;
  border-top: 1px solid var(--border-subtle);
  display: flex; flex-direction: column; gap: 8px;
}
.ram-pill {
  display: flex; align-items: center; justify-content: space-between;
  font-size: 11.5px; font-weight: 600; color: var(--text-muted);
  background: var(--bg-subtle); border: 1px solid var(--border-subtle);
  padding: 6px 10px; border-radius: 8px;
  font-variant-numeric: tabular-nums;
}
.credit-line {
  font-size: 11.5px; color: var(--text-muted); text-align: center; font-weight: 600;
}
.credit-line span { color: var(--accent-text); font-weight: 700; cursor: pointer; }
.credit-line span:hover { text-decoration: underline; }

/* MAIN AREA */
.main-col {
  display: flex; flex-direction: column;
  height: 100vh; overflow: hidden;
}

.topbar {
  height: 58px; flex-shrink: 0;
  background: var(--bg-topbar);
  border-bottom: 1px solid var(--border-subtle);
  padding: 0 22px;
  display: flex; align-items: center; justify-content: space-between; gap: 12px;
}
.status-cluster { display: flex; align-items: center; gap: 10px; min-width: 0; }
.status-badge {
  display: inline-flex; align-items: center; gap: 7px;
  padding: 5px 11px; border-radius: 99px;
  font-size: 12px; font-weight: 700;
  border: 1px solid var(--border-subtle);
  background: var(--bg-subtle); color: var(--text-secondary);
  white-space: nowrap;
}
.status-badge.active { background: var(--ok-bg); color: var(--ok-text); border-color: var(--ok-border); }
.status-dot { width: 8px; height: 8px; border-radius: 50%; background: currentColor; }

.topbar-actions { display: flex; align-items: center; gap: 8px; flex-shrink: 0; }

/* Segmented Mode Switch */
.seg-group {
  display: inline-flex; background: var(--bg-subtle);
  border: 1px solid var(--border-subtle); border-radius: 9px; padding: 3px; gap: 2px;
}
.seg-btn {
  border: none; background: transparent; color: var(--text-secondary);
  font-size: 12px; font-weight: 700; padding: 5px 10px; border-radius: 6px;
  cursor: pointer; transition: all 0.12s ease; white-space: nowrap;
}
.seg-btn:hover { color: var(--text-primary); }
.seg-btn.active {
  background: var(--accent); color: var(--text-on-accent);
  box-shadow: 0 1px 4px rgba(0, 0, 0, 0.18);
}

.icon-chip {
  display: inline-flex; align-items: center; gap: 5px;
  height: 32px; padding: 0 11px; border-radius: 8px;
  border: 1px solid var(--border-subtle);
  background: var(--bg-card); color: var(--text-primary);
  font-size: 12px; font-weight: 700; cursor: pointer;
  transition: all 0.12s ease;
}
.icon-chip:hover { background: var(--bg-hover); border-color: var(--border-strong); }

/* CONTENT SCROLL */
.content-scroll {
  flex: 1; overflow-y: auto; padding: 20px 24px 28px;
}
.tab-pane { display: none; flex-direction: column; gap: 16px; max-width: 980px; margin: 0 auto; }
.tab-pane.active { display: flex; }

/* =========================================================================
   4. CARDS, GRIDS, BUTTONS, INPUTS, SLIDERS & SWITCHES
   ========================================================================= */
.card {
  background: var(--bg-card);
  border: 1px solid var(--border-subtle);
  border-radius: 12px;
  padding: 18px 20px;
  box-shadow: var(--shadow-card);
}
.card-header {
  display: flex; align-items: flex-start; justify-content: space-between; gap: 12px;
  margin-bottom: 14px;
}
.card-title { font-size: 15px; font-weight: 700; color: var(--text-primary); display: flex; align-items: center; gap: 8px; }
.card-desc { font-size: 12.5px; color: var(--text-muted); margin-top: 3px; font-weight: 500; }

.grid-2 { display: grid; grid-template-columns: 1fr 1fr; gap: 14px; }
.grid-4 { display: grid; grid-template-columns: repeat(4, 1fr); gap: 12px; }
@media (max-width: 820px) {
  .grid-2 { grid-template-columns: 1fr; }
  .grid-4 { grid-template-columns: repeat(2, 1fr); }
}

/* KPI Cards */
.kpi-card {
  background: var(--bg-subtle);
  border: 1px solid var(--border-subtle);
  border-radius: 10px; padding: 12px 14px;
  font-variant-numeric: tabular-nums;
}
.kpi-label { font-size: 11.5px; font-weight: 700; color: var(--text-muted); text-transform: uppercase; letter-spacing: 0.4px; }
.kpi-val { font-size: 23px; font-weight: 800; color: var(--text-primary); margin-top: 3px; line-height: 1.15; }
.kpi-sub { font-size: 11.5px; font-weight: 600; color: var(--text-secondary); margin-top: 4px; }

/* Buttons */
.btn {
  display: inline-flex; align-items: center; justify-content: center; gap: 6px;
  height: 35px; padding: 0 14px; border-radius: 8px;
  font-size: 12.5px; font-weight: 700; cursor: pointer;
  border: 1px solid var(--border-strong);
  background: var(--bg-subtle); color: var(--text-primary);
  transition: all 0.12s ease; white-space: nowrap;
}
.btn:hover { background: var(--bg-hover); }
.btn-primary {
  background: var(--accent); color: var(--text-on-accent);
  border-color: var(--accent);
}
.btn-primary:hover { background: var(--accent-hover); border-color: var(--accent-hover); }
.btn-ok { background: var(--ok-bg); color: var(--ok-text); border-color: var(--ok-border); }
.btn-danger { background: var(--err-bg); color: var(--err-text); border-color: var(--err-border); }
.btn-sm { height: 29px; padding: 0 10px; font-size: 12px; border-radius: 7px; }

/* Inputs & Selects */
.input, .select {
  height: 36px; padding: 0 12px; border-radius: 8px;
  border: 1px solid var(--border-strong);
  background: var(--bg-input); color: var(--text-primary);
  font-size: 13px; font-weight: 600; outline: none;
  font-family: inherit;
}
.input:focus, .select:focus { border-color: var(--accent); box-shadow: 0 0 0 2px var(--accent-soft); }
.input::placeholder { color: var(--text-muted); font-weight: 500; }

/* Slider Rows */
.slider-row {
  display: flex; flex-direction: column; gap: 6px;
  padding: 10px 12px; border-radius: 9px;
  background: var(--bg-subtle); border: 1px solid var(--border-subtle);
}
.slider-top { display: flex; align-items: center; justify-content: space-between; }
.slider-lbl { font-size: 13px; font-weight: 700; color: var(--text-primary); }
.slider-val {
  font-size: 12.5px; font-weight: 800; color: var(--accent-text);
  background: var(--accent-soft); border: 1px solid var(--accent-border);
  padding: 2px 8px; border-radius: 6px; font-variant-numeric: tabular-nums;
}
input[type="range"] {
  -webkit-appearance: none; appearance: none;
  width: 100%; height: 6px; border-radius: 99px;
  background: var(--slider-track); outline: none; cursor: pointer;
}
input[type="range"]::-webkit-slider-thumb {
  -webkit-appearance: none; appearance: none;
  width: 17px; height: 17px; border-radius: 50%;
  background: var(--accent); border: 2px solid #FFFFFF;
  box-shadow: 0 1px 4px rgba(0,0,0,0.32); cursor: pointer;
}

/* Toggle Switch Row */
.toggle-row {
  display: flex; align-items: center; justify-content: space-between; gap: 14px;
  padding: 11px 14px; border-radius: 9px;
  background: var(--bg-subtle); border: 1px solid var(--border-subtle);
}
.toggle-title { font-size: 13px; font-weight: 700; color: var(--text-primary); }
.toggle-sub { font-size: 12px; color: var(--text-muted); margin-top: 2px; font-weight: 500; }

.switch { position: relative; width: 42px; height: 23px; flex-shrink: 0; display: inline-block; }
.switch input { opacity: 0; width: 0; height: 0; }
.switch-slider {
  position: absolute; inset: 0; cursor: pointer;
  background: var(--slider-track); border: 1px solid var(--border-strong);
  border-radius: 99px; transition: 0.16s;
}
.switch-slider::before {
  content: ""; position: absolute; width: 17px; height: 17px;
  left: 2px; top: 2px; border-radius: 50%;
  background: #FFFFFF; box-shadow: 0 1px 3px rgba(0,0,0,0.3); transition: 0.16s;
}
.switch input:checked + .switch-slider { background: var(--accent); border-color: var(--accent); }
.switch input:checked + .switch-slider::before { transform: translateX(19px); }

/* Visual Color Preview Scene */
.preview-strip {
  display: grid; grid-template-columns: 1fr 1fr; gap: 10px; margin-bottom: 14px;
}
.preview-box {
  position: relative; height: 92px; border-radius: 10px; overflow: hidden;
  border: 1px solid var(--border-strong);
  background:
    radial-gradient(circle at 76% 32%, #FF4655 0%, rgba(255,70,85,0.0) 34%),
    radial-gradient(circle at 26% 62%, #10B981 0%, rgba(16,185,129,0.0) 42%),
    linear-gradient(125deg, #1E293B 0%, #334155 46%, #0F172A 100%);
  display: flex; align-items: flex-end; justify-content: space-between; padding: 8px 11px;
}
.preview-swatch-bar {
  display: flex; gap: 5px;
}
.swatch-dot { width: 14px; height: 14px; border-radius: 4px; border: 1px solid rgba(255,255,255,0.4); }
.preview-tag {
  font-size: 11px; font-weight: 800; padding: 3px 8px; border-radius: 6px;
  background: rgba(11, 15, 25, 0.82); color: #F8FAFC; border: 1px solid rgba(255,255,255,0.18);
}

/* Preset Grid */
.preset-grid { display: grid; grid-template-columns: repeat(2, 1fr); gap: 9px; }
@media (max-width: 780px) { .preset-grid { grid-template-columns: 1fr; } }
.preset-btn {
  display: flex; align-items: center; justify-content: space-between; gap: 8px;
  padding: 10px 12px; border-radius: 9px;
  background: var(--bg-subtle); border: 1px solid var(--border-subtle);
  color: var(--text-primary); cursor: pointer; text-align: left;
  transition: all 0.12s ease;
}
.preset-btn:hover { background: var(--bg-hover); border-color: var(--accent-border); }
.preset-name { font-size: 12.5px; font-weight: 700; color: var(--text-primary); }
.preset-meta { font-size: 11px; font-weight: 700; color: var(--accent-text); font-variant-numeric: tabular-nums; white-space: nowrap; }

/* Whitelist List */
.exe-list { display: flex; flex-direction: column; gap: 7px; margin-top: 10px; }
.exe-item {
  display: flex; align-items: center; justify-content: space-between; gap: 10px;
  padding: 9px 12px; border-radius: 8px;
  background: var(--bg-subtle); border: 1px solid var(--border-subtle);
}
.exe-item.selected { border-color: var(--accent); background: var(--accent-soft); }
.exe-name { font-size: 13px; font-weight: 700; color: var(--text-primary); cursor: pointer; flex: 1; }

/* 6-Anchor HUD Position Grid */
.anchor-grid {
  display: grid; grid-template-columns: repeat(3, 1fr); gap: 8px;
  padding: 10px; border-radius: 10px;
  background: var(--bg-input); border: 1px solid var(--border-subtle);
}
.anchor-btn {
  height: 36px; border-radius: 7px; border: 1px solid var(--border-subtle);
  background: var(--bg-subtle); color: var(--text-secondary);
  font-size: 12px; font-weight: 700; cursor: pointer;
}
.anchor-btn:hover { border-color: var(--border-strong); color: var(--text-primary); }
.anchor-btn.active { background: var(--accent); color: #FFF; border-color: var(--accent); }

/* Checkbox Pills */
.check-grid { display: grid; grid-template-columns: repeat(3, 1fr); gap: 8px; }
.check-pill {
  display: flex; align-items: center; gap: 8px;
  padding: 8px 11px; border-radius: 8px; cursor: pointer;
  background: var(--bg-subtle); border: 1px solid var(--border-subtle);
  font-size: 12.5px; font-weight: 700; color: var(--text-primary);
}
.check-pill input { width: 15px; height: 15px; accent-color: var(--accent); cursor: pointer; }

/* Keybind Recorder */
.hk-row {
  display: flex; align-items: center; justify-content: space-between; gap: 12px;
  padding: 10px 12px; border-radius: 9px;
  background: var(--bg-subtle); border: 1px solid var(--border-subtle);
}
.hk-btn {
  min-width: 148px; height: 33px; padding: 0 12px; border-radius: 7px;
  border: 1px solid var(--border-strong); background: var(--bg-input);
  color: var(--text-primary); font-size: 12.5px; font-weight: 800;
  cursor: pointer; font-family: "Cascadia Code", "Consolas", monospace;
}
.hk-btn.recording {
  border-color: var(--accent); background: var(--accent-soft); color: var(--accent-text);
  animation: pulseBorder 1s infinite;
}
@keyframes pulseBorder { 50% { opacity: 0.68; } }

.badge-pill {
  font-size: 11px; font-weight: 800; padding: 3px 8px; border-radius: 99px;
  border: 1px solid var(--border-subtle);
}
.badge-ok { background: var(--ok-bg); color: var(--ok-text); border-color: var(--ok-border); }
.badge-warn { background: var(--warn-bg); color: var(--warn-text); border-color: var(--warn-border); }
.badge-err { background: var(--err-bg); color: var(--err-text); border-color: var(--err-border); }

/* Toast */
.toast {
  position: fixed; right: 22px; bottom: 20px; z-index: 999;
  padding: 10px 16px; border-radius: 10px;
  background: var(--bg-card); color: var(--text-primary);
  border: 1px solid var(--accent-border);
  box-shadow: 0 8px 24px rgba(0,0,0,0.28);
  font-size: 12.5px; font-weight: 700;
  transform: translateY(20px); opacity: 0; pointer-events: none;
  transition: all 0.2s ease;
}
.toast.show { transform: translateY(0); opacity: 1; }
</style>
</head>
<body>
<!-- Bộ lọc SVG thực tế mô phỏng chính xác Ma trận màu 5x5 ngay trên cửa sổ xem trước -->
<svg width="0" height="0" style="position:absolute">
  <defs>
    <filter id="gppLiveMatrix" color-interpolation-filters="sRGB">
      <feColorMatrix id="feMatNode" type="matrix" values="1 0 0 0 0  0 1 0 0 0  0 0 1 0 0  0 0 0 1 0"/>
    </filter>
  </defs>
</svg>

<div class="app-shell">
  <!-- SIDEBAR -->
  <aside class="sidebar">
    <div class="brand-box">
      <div class="brand-logo">G++</div>
      <div>
        <div class="brand-title">Game++ <small style="font-size:11px;opacity:0.75">v4.0</small></div>
        <div class="brand-sub">Native C++20 · By NgNamm</div>
      </div>
    </div>

    <button class="nav-item active" data-tab="color" onclick="switchTab('color')">
      <span class="nav-icon">🎨</span> <span data-i18n="nav_color">Màu Sắc &amp; Preset</span>
    </button>
    <button class="nav-item" data-tab="games" onclick="switchTab('games')">
      <span class="nav-icon">🎯</span> <span data-i18n="nav_games">Hồ Sơ Game</span>
    </button>
    <button class="nav-item" data-tab="hud" onclick="switchTab('hud')">
      <span class="nav-icon">📊</span> <span data-i18n="nav_hud">HUD &amp; Hiệu Năng</span>
    </button>
    <button class="nav-item" data-tab="hotkeys" onclick="switchTab('hotkeys')">
      <span class="nav-icon">⌨️</span> <span data-i18n="nav_hotkeys">Phím Tắt &amp; Chụp Ảnh</span>
    </button>
    <button class="nav-item" data-tab="system" onclick="switchTab('system')">
      <span class="nav-icon">⚙️</span> <span data-i18n="nav_system">Hệ Thống &amp; Cập Nhật</span>
    </button>

    <div class="sidebar-footer">
      <div class="ram-pill">
        <span>⚡ Native RAM</span>
        <strong id="lblRamFootprint">-- MB</strong>
      </div>
      <div class="credit-line">
        Phát triển bởi <span onclick="openExt('https://github.com/NgNam1204/GamePlusPlus')">NgNamm ↗</span>
      </div>
    </div>
  </aside>

  <!-- MAIN AREA -->
  <div class="main-col">
    <!-- TOPBAR -->
    <header class="topbar">
      <div class="status-cluster">
        <div id="statusBadge" class="status-badge">
          <span class="status-dot"></span>
          <span id="statusText">Đang chờ Game...</span>
        </div>
        <span id="engineBadge" class="badge-pill badge-ok" title="Color Backend">DWM 5×5 GPU</span>
      </div>

      <div class="topbar-actions">
        <div class="seg-group" role="group">
          <button class="seg-btn active" id="modeAuto" onclick="setFilterMode('auto')" data-i18n="mode_auto">Tự Động</button>
          <button class="seg-btn" id="modeOn" onclick="setFilterMode('force_on')" data-i18n="mode_on">Bật Ngay</button>
          <button class="seg-btn" id="modeOff" onclick="setFilterMode('force_off')" data-i18n="mode_off">Tắt</button>
        </div>
        <button class="icon-chip" id="btnLang" onclick="toggleLang()" title="Đổi ngôn ngữ VI / EN">🌐 VI</button>
        <button class="icon-chip" id="btnTheme" onclick="toggleTheme()" title="Đổi giao diện Sáng / Tối">☀️ Sáng</button>
      </div>
    </header>

    <!-- MAIN SCROLLPANE -->
    <main class="content-scroll">
)GPPHTML";

    html += R"GPPHTML(
      <!-- ===============================================================
           TAB 1: MÀU SẮC & PRESET CỘNG ĐỒNG
           =============================================================== -->
      <section class="tab-pane active" id="tab-color">
        <div class="card">
          <div class="card-header">
            <div>
              <div class="card-title" data-i18n="color_title"> Tinh Chỉnh Ma Trận Màu 5×5 &amp; Lõi Hiển Thị</div>
              <div class="card-desc" data-i18n="color_desc">Tăng độ rực rỡ (Digital Vibrance), tách nền kẻ địch và cân bằng ánh sáng mượt mà 0 độ trễ — tự trả màu gốc 100% khi Alt+Tab.</div>
            </div>
            <button class="btn btn-sm" onclick="resetDefaultColors()" data-i18n="btn_reset_color">↺ Mặc định</button>
          </div>

          <!-- So sánh trực quan Gốc vs Game++ -->
          <div class="preview-strip">
            <div class="preview-box">
              <div class="preview-swatch-bar">
                <span class="swatch-dot" style="background:#EF4444"></span>
                <span class="swatch-dot" style="background:#22C55E"></span>
                <span class="swatch-dot" style="background:#3B82F6"></span>
                <span class="swatch-dot" style="background:#EAB308"></span>
              </div>
              <span class="preview-tag" data-i18n="prev_orig">Màu gốc (1.00x)</span>
            </div>
            <div class="preview-box" style="filter: url(#gppLiveMatrix);">
              <div class="preview-swatch-bar">
                <span class="swatch-dot" style="background:#EF4444"></span>
                <span class="swatch-dot" style="background:#22C55E"></span>
                <span class="swatch-dot" style="background:#3B82F6"></span>
                <span class="swatch-dot" style="background:#EAB308"></span>
              </div>
              <span class="preview-tag" id="prevActiveTag">Game++ (1.65x)</span>
            </div>
          </div>

          <!-- Chọn Color Backend (DWM 5x5 vs NVAPI) -->
          <div class="toggle-row" style="margin-bottom:12px">
            <div>
              <div class="toggle-title" data-i18n="backend_lbl">Lõi xử lý màu (Color Engine Backend)</div>
              <div class="toggle-sub" id="nvapiHintText">DWM 5×5 GPU Matrix tương thích 100% mọi màn hình Laptop Optimus, NVIDIA, AMD &amp; Intel.</div>
            </div>
            <select id="selBackend" class="select" onchange="onColorSliderChange(true)">
              <option value="dwm">DWM 5×5 GPU Matrix (Khuyên dùng)</option>
              <option value="nvapi" id="optNvapi">NVAPI Hardware Vibrance (PC NVIDIA)</option>
            </select>
          </div>

          <div class="grid-2">
            <div class="slider-row">
              <div class="slider-top">
                <span class="slider-lbl" data-i18n="lbl_sat">Độ Rực Màu (Saturation / Vibrance)</span>
                <span class="slider-val" id="valSat">165% (1.65x)</span>
              </div>
              <input type="range" id="rngSat" min="100" max="220" step="1" value="165" oninput="onColorSliderChange(false)" onchange="onColorSliderChange(true)">
            </div>

            <div class="slider-row">
              <div class="slider-top">
                <span class="slider-lbl" data-i18n="lbl_con">Độ Tương Phản (Contrast)</span>
                <span class="slider-val" id="valCon">105% (1.05x)</span>
              </div>
              <input type="range" id="rngCon" min="80" max="150" step="1" value="105" oninput="onColorSliderChange(false)" onchange="onColorSliderChange(true)">
            </div>

            <div class="slider-row">
              <div class="slider-top">
                <span class="slider-lbl" data-i18n="lbl_bri">Độ Sáng Vùng Tối (Brightness Offset)</span>
                <span class="slider-val" id="valBri">+2%</span>
              </div>
              <input type="range" id="rngBri" min="-20" max="20" step="1" value="2" oninput="onColorSliderChange(false)" onchange="onColorSliderChange(true)">
            </div>

            <div class="slider-row">
              <div class="slider-top">
                <span class="slider-lbl" data-i18n="lbl_warm">Ánh Vàng Dịu Mắt Ban Đêm (Warmth)</span>
                <div style="display:flex;align-items:center;gap:8px">
                  <span class="slider-val" id="valWarm">35%</span>
                  <label class="switch" title="Bật/Tắt lọc ánh sáng xanh ngoài game">
                    <input type="checkbox" id="chkWarm" onchange="onColorSliderChange(true)">
                    <span class="switch-slider"></span>
                  </label>
                </div>
              </div>
              <input type="range" id="rngWarm" min="0" max="100" step="1" value="35" oninput="onColorSliderChange(false)" onchange="onColorSliderChange(true)">
            </div>
          </div>
        </div>

        <!-- Preset Cộng đồng & GPP-Code -->
        <div class="card">
          <div class="card-header">
            <div>
              <div class="card-title" data-i18n="preset_title"> Hệ Sinh Thái Preset &amp; Mã Chia Sẻ GPP-Code</div>
              <div class="card-desc" data-i18n="preset_desc">Chọn nhanh cấu hình chuẩn Esports hoặc sao chép/dán chuỗi mã GPP1-... để chia sẻ cùng bạn bè trên Discord, Facebook.</div>
            </div>
            <button class="btn btn-sm" onclick="syncCloudPresets()" data-i18n="btn_sync_cloud">☁️ Đồng bộ Cloud</button>
          </div>

          <div style="display:flex;gap:8px;flex-wrap:wrap;margin-bottom:14px">
            <input type="text" id="inpGppCode" class="input" style="flex:1;min-width:240px;font-family:Consolas,monospace" placeholder="GPP1-VALPRO-S175-C108-B+02-W00">
            <button class="btn" onclick="copyCurrentGppCode()" data-i18n="btn_copy_code">📋 Copy mã hiện tại</button>
            <button class="btn btn-primary" onclick="applyPastedGppCode()" data-i18n="btn_apply_code">✨ Áp dụng mã</button>
          </div>

          <div class="preset-grid" id="presetContainer"></div>
        </div>
      </section>

      <!-- ===============================================================
           TAB 2: HỒ SƠ GAME (WHITELIST & PER-GAME PROFILES)
           =============================================================== -->
      <section class="tab-pane" id="tab-games">
        <div class="card">
          <div class="card-header">
            <div>
              <div class="card-title" data-i18n="games_title"> Danh Sách Game Tự Động Kích Hoạt (Whitelist)</div>
              <div class="card-desc" data-i18n="games_desc">Khi cửa sổ thuộc danh sách này đang mở phía trước, Game++ tự động nạp hồ sơ màu riêng và trả lại màu chuẩn ngay khi bạn Alt+Tab ra ngoài.</div>
            </div>
          </div>

          <div style="display:flex;gap:8px;flex-wrap:wrap;margin-bottom:10px">
            <select id="selRunningApps" class="select" style="flex:1;min-width:220px"></select>
            <button class="btn" onclick="refreshRunningApps()" title="Làm mới">🔄</button>
            <button class="btn btn-primary" onclick="addSelectedRunningApp()" data-i18n="btn_add_running">+ Thêm cửa sổ đang mở</button>
          </div>

          <div style="display:flex;gap:8px;flex-wrap:wrap">
            <input type="text" id="inpCustomExe" class="input" style="flex:1;min-width:200px" placeholder="VD: cs2.exe, VALORANT-Win64-Shipping.exe">
            <button class="btn" onclick="addTypedExe()" data-i18n="btn_add_exe">+ Thêm tên .exe</button>
            <button class="btn" onclick="browseExeDialog()" data-i18n="btn_browse_exe">📂 Chọn file .exe...</button>
          </div>

          <div class="exe-list" id="exeListContainer"></div>
        </div>

        <div class="card" id="profileEditorCard">
          <div class="card-header">
            <div>
              <div class="card-title"><span data-i18n="prof_edit_lbl">Hồ sơ màu riêng cho:</span> <span id="lblSelectedGame" style="color:var(--accent-text)">--</span></div>
              <div class="card-desc" data-i18n="prof_edit_desc">Bật tùy chỉnh riêng nếu bạn muốn mỗi tựa game (Valorant, CS2, PUBG...) có độ rực và độ sáng khác nhau.</div>
            </div>
            <label class="switch">
              <input type="checkbox" id="chkGameCustom" onchange="saveSelectedGameProfile()">
              <span class="switch-slider"></span>
            </label>
          </div>

          <div class="grid-2" id="gameSlidersWrap">
            <div class="slider-row">
              <div class="slider-top">
                <span class="slider-lbl" data-i18n="lbl_sat">Độ Rực Màu</span>
                <span class="slider-val" id="valGameSat">170%</span>
              </div>
              <input type="range" id="rngGameSat" min="100" max="220" step="1" value="170" oninput="updateGameSliderLabels()" onchange="saveSelectedGameProfile()">
            </div>
            <div class="slider-row">
              <div class="slider-top">
                <span class="slider-lbl" data-i18n="lbl_con">Độ Tương Phản</span>
                <span class="slider-val" id="valGameCon">106%</span>
              </div>
              <input type="range" id="rngGameCon" min="80" max="150" step="1" value="106" oninput="updateGameSliderLabels()" onchange="saveSelectedGameProfile()">
            </div>
            <div class="slider-row">
              <div class="slider-top">
                <span class="slider-lbl" data-i18n="lbl_bri">Độ Sáng Vùng Tối</span>
                <span class="slider-val" id="valGameBri">+2%</span>
              </div>
              <input type="range" id="rngGameBri" min="-20" max="20" step="1" value="2" oninput="updateGameSliderLabels()" onchange="saveSelectedGameProfile()">
            </div>
          </div>
        </div>
      </section>

      <!-- ===============================================================
           TAB 3: HUD & HIỆU NĂNG PHẦN CỨNG
           =============================================================== -->
      <section class="tab-pane" id="tab-hud">
        <div class="grid-4">
          <div class="kpi-card">
            <div class="kpi-label">WDDM PRESENT FPS</div>
            <div class="kpi-val" id="kpiFps" style="color:var(--chart-fps)">--</div>
            <div class="kpi-sub" id="kpiFpsSub">1% Low: -- · -- ms</div>
          </div>
          <div class="kpi-card">
            <div class="kpi-label" id="kpiGpuName">GPU</div>
            <div class="kpi-val" id="kpiGpu">--°C</div>
            <div class="kpi-sub" id="kpiGpuSub">Load: --% · VRAM: --</div>
          </div>
          <div class="kpi-card">
            <div class="kpi-label">CPU TELEMETRY</div>
            <div class="kpi-val" id="kpiCpu">--%</div>
            <div class="kpi-sub" id="kpiCpuSub">Temp: --°C</div>
          </div>
          <div class="kpi-card">
            <div class="kpi-label">SYSTEM RAM</div>
            <div class="kpi-val" id="kpiRam">-- GB</div>
            <div class="kpi-sub" id="kpiRamSub">-- / -- GB (--%)</div>
          </div>
        </div>

        <div class="card">
          <div class="card-header">
            <div>
              <div class="card-title" data-i18n="chart_title"> Biểu Đồ Thời Gian Thực (90 Giây Gần Nhất)</div>
              <div class="card-desc" id="sessionSummaryText">Chưa có phiên chơi game nào kết thúc trong phiên chạy này.</div>
            </div>
            <div style="display:flex;gap:12px;font-size:12px;font-weight:700">
              <span style="color:var(--chart-fps)">● FPS</span>
              <span style="color:var(--chart-gpu)">● GPU °C</span>
              <span style="color:var(--chart-cpu)">● CPU %</span>
            </div>
          </div>
          <canvas id="telemetryCanvas" style="width:100%;height:165px;display:block;border-radius:8px;background:var(--bg-input);border:1px solid var(--border-subtle)"></canvas>
        </div>

        <div class="card">
          <div class="card-header">
            <div>
              <div class="card-title" data-i18n="hud_cfg_title"> Thiết Lập Thanh HUD GDI+ Xuyên Chuột Trong Suốt</div>
              <div class="card-desc" data-i18n="hud_cfg_desc">Hiển thị bằng lớp cửa sổ Windows UpdateLayeredWindow khử răng cưa mượt mà — không hook game, không chặn click chuột.</div>
            </div>
          </div>

          <div class="grid-2" style="margin-bottom:14px">
            <div class="slider-row">
              <div class="slider-top">
                <span class="slider-lbl" data-i18n="hud_mode_lbl">Chế độ hiển thị HUD</span>
              </div>
              <select id="selHudMode" class="select" onchange="saveHudSettings()">
                <option value="always" data-i18n="hud_always">Luôn hiển thị trên màn hình</option>
                <option value="in_game" data-i18n="hud_ingame">Chỉ hiện khi vào Game Whitelist</option>
                <option value="off" data-i18n="hud_off">Tắt hoàn toàn HUD</option>
              </select>
            </div>

            <div class="slider-row">
              <div class="slider-top">
                <span class="slider-lbl" data-i18n="hud_opa_lbl">Độ đậm nền HUD (Opacity)</span>
                <span class="slider-val" id="valHudOpa">92%</span>
              </div>
              <input type="range" id="rngHudOpa" min="45" max="100" step="1" value="92" oninput="document.getElementById('valHudOpa').textContent=this.value+'%'" onchange="saveHudSettings()">
            </div>
          </div>

          <div style="margin-bottom:14px">
            <div style="font-size:12.5px;font-weight:700;color:var(--text-secondary);margin-bottom:7px" data-i18n="hud_pos_lbl">Vị trí neo trên màn hình (6 góc):</div>
            <div class="anchor-grid">
              <button class="anchor-btn" data-pos="top_left" onclick="setHudPos('top_left')">↖ Trên Trái</button>
              <button class="anchor-btn active" data-pos="top_center" onclick="setHudPos('top_center')">↑ Giữa Trên</button>
              <button class="anchor-btn" data-pos="top_right" onclick="setHudPos('top_right')">↗ Trên Phải</button>
              <button class="anchor-btn" data-pos="bottom_left" onclick="setHudPos('bottom_left')">↙ Dưới Trái</button>
              <button class="anchor-btn" data-pos="bottom_center" onclick="setHudPos('bottom_center')">↓ Giữa Dưới</button>
              <button class="anchor-btn" data-pos="bottom_right" onclick="setHudPos('bottom_right')">↘ Dưới Phải</button>
            </div>
          </div>

          <div>
            <div style="font-size:12.5px;font-weight:700;color:var(--text-secondary);margin-bottom:7px" data-i18n="hud_items_lbl">Các thông số bật trên thanh HUD:</div>
            <div class="check-grid">
              <label class="check-pill"><input type="checkbox" id="hi_brand" onchange="saveHudSettings()"> Nhãn GAME++</label>
              <label class="check-pill"><input type="checkbox" id="hi_fps" onchange="saveHudSettings()"> FPS Thực Tế</label>
              <label class="check-pill"><input type="checkbox" id="hi_fps_low" onchange="saveHudSettings()"> 1% Low FPS</label>
              <label class="check-pill"><input type="checkbox" id="hi_frametime" onchange="saveHudSettings()"> Frametime (ms)</label>
              <label class="check-pill"><input type="checkbox" id="hi_gpu_temp" onchange="saveHudSettings()"> Nhiệt độ GPU</label>
              <label class="check-pill"><input type="checkbox" id="hi_gpu_load" onchange="saveHudSettings()"> Tải GPU (%)</label>
              <label class="check-pill"><input type="checkbox" id="hi_cpu_temp" onchange="saveHudSettings()"> Nhiệt độ CPU</label>
              <label class="check-pill"><input type="checkbox" id="hi_cpu_load" onchange="saveHudSettings()"> Tải CPU (%)</label>
              <label class="check-pill"><input type="checkbox" id="hi_ram" onchange="saveHudSettings()"> RAM Đang Dùng</label>
            </div>
          </div>
        </div>
      </section>

      <!-- ===============================================================
           TAB 4: PHÍM TẮT ĐỘNG & CHỤP ẢNH CHUẨN MÀU
           =============================================================== -->
      <section class="tab-pane" id="tab-hotkeys">
        <div class="card">
          <div class="card-header">
            <div>
              <div class="card-title" data-i18n="hk_title"> Phím Tắt Toàn Cục Tùy Chỉnh (RegisterHotKey)</div>
              <div class="card-desc" data-i18n="hk_desc">Bấm vào ô phím để thu tổ hợp phím mới theo sở thích. Tự động chặn gán nhầm các phím di chuyển W/A/S/D đơn lẻ.</div>
            </div>
            <div style="display:flex;align-items:center;gap:10px">
              <button class="btn btn-sm" onclick="resetDefaultHotkeys()" data-i18n="btn_reset_hk">↺ Mặc định</button>
              <label class="switch">
                <input type="checkbox" id="chkHotkeysMaster" onchange="saveHotkeysConfig()">
                <span class="switch-slider"></span>
              </label>
            </div>
          </div>

          <div style="display:flex;flex-direction:column;gap:8px" id="hotkeyRowsWrap"></div>
        </div>

        <div class="card">
          <div class="card-header">
            <div>
              <div class="card-title" data-i18n="shot_title"> Chụp Màn Hình Giữ Nguyên Màu Rực Rỡ (&lt;2ms C++)</div>
              <div class="card-desc" data-i18n="shot_desc">Khắc phục việc PrintScreen mặc định chỉ ra ảnh nhạt gốc: Game++ nhân trực tiếp Ma trận 5×5 lên ảnh PNG và chép sẵn vào Clipboard.</div>
            </div>
            <div style="display:flex;gap:8px">
              <button class="btn" onclick="openScreenshotsFolder()" data-i18n="btn_open_shots">📂 Mở thư mục ảnh</button>
              <button class="btn btn-primary" onclick="takeScreenshotNow()" data-i18n="btn_shot_now">📸 Chụp ngay</button>
            </div>
          </div>

          <div class="grid-2">
            <div class="toggle-row">
              <div>
                <div class="toggle-title" data-i18n="shot_clip_lbl">Tự chép ảnh vào Clipboard</div>
                <div class="toggle-sub" data-i18n="shot_clip_sub">Chụp xong bấm Ctrl+V gửi ngay lên Discord / Messenger / Facebook.</div>
              </div>
              <label class="switch"><input type="checkbox" id="chkShotClip" onchange="saveShotAndSysSettings()"><span class="switch-slider"></span></label>
            </div>
            <div class="toggle-row">
              <div>
                <div class="toggle-title" data-i18n="shot_wm_lbl">Đóng dấu thông số góc ảnh (Watermark)</div>
                <div class="toggle-sub" data-i18n="shot_wm_sub">Ghi nhãn tinh tế GAME++ · By NgNamm · FPS &amp; thông số màu.</div>
              </div>
              <label class="switch"><input type="checkbox" id="chkShotWm" onchange="saveShotAndSysSettings()"><span class="switch-slider"></span></label>
            </div>
          </div>
        </div>
      </section>

      <!-- ===============================================================
           TAB 5: HỆ THỐNG, CẢNH BÁO NHIỆT & TỰ CẬP NHẬT
           =============================================================== -->
      <section class="tab-pane" id="tab-system">
        <div class="card">
          <div class="card-header">
            <div>
              <div class="card-title" data-i18n="sys_title"> Tối Ưu Hệ Thống An Toàn &amp; Bảo Vệ Nhiệt Độ</div>
              <div class="card-desc" data-i18n="sys_desc">100% API chuẩn người dùng của Microsoft Windows — không can thiệp sâu Registry trái phép, an toàn tuyệt đối với Anti-Cheat.</div>
            </div>
          </div>

          <div style="display:flex;flex-direction:column;gap:10px">
            <div class="toggle-row">
              <div>
                <div class="toggle-title" data-i18n="sys_startup_lbl">Khởi động ngầm cùng Windows</div>
                <div class="toggle-sub" data-i18n="sys_startup_sub">Tự thu gọn xuống khay hệ thống (System Tray) chỉ tốn ~5 MB RAM khi bật máy.</div>
              </div>
              <label class="switch"><input type="checkbox" id="chkStartup" onchange="saveShotAndSysSettings()"><span class="switch-slider"></span></label>
            </div>

            <div class="toggle-row">
              <div>
                <div class="toggle-title" data-i18n="sys_mouse_lbl">Chuột Chuẩn Thi Đấu Esports 1:1 (Tắt Gia Tốc Windows)</div>
                <div class="toggle-sub" data-i18n="sys_mouse_sub">Tắt Enhance Pointer Precision để vẩy tâm Valorant / CS2 chính xác tuyệt đối theo cơ tay.</div>
              </div>
              <label class="switch"><input type="checkbox" id="chkRawMouse" onchange="toggleRawMouse()"><span class="switch-slider"></span></label>
            </div>

            <div class="toggle-row">
              <div>
                <div class="toggle-title" data-i18n="sys_therm_lbl">Cảnh báo âm thanh khi GPU / CPU quá nhiệt</div>
                <div class="toggle-sub" data-i18n="sys_therm_sub">Phát tiếng bíp nhắc nhở nhẹ (tối đa 1 lần/phút) khi vượt ngưỡng an toàn bên dưới.</div>
              </div>
              <label class="switch"><input type="checkbox" id="chkThermal" onchange="saveShotAndSysSettings()"><span class="switch-slider"></span></label>
            </div>

            <div class="grid-2">
              <div class="slider-row">
                <div class="slider-top">
                  <span class="slider-lbl">Ngưỡng cảnh báo GPU (°C)</span>
                  <span class="slider-val" id="valGpuLim">85°C</span>
                </div>
                <input type="range" id="rngGpuLim" min="65" max="100" step="1" value="85" oninput="document.getElementById('valGpuLim').textContent=this.value+'°C'" onchange="saveShotAndSysSettings()">
              </div>
              <div class="slider-row">
                <div class="slider-top">
                  <span class="slider-lbl">Ngưỡng cảnh báo CPU (°C)</span>
                  <span class="slider-val" id="valCpuLim">92°C</span>
                </div>
                <input type="range" id="rngCpuLim" min="70" max="105" step="1" value="92" oninput="document.getElementById('valCpuLim').textContent=this.value+'°C'" onchange="saveShotAndSysSettings()">
              </div>
            </div>
          </div>
        </div>

        <div class="card">
          <div class="card-header">
            <div>
              <div class="card-title">🚀 Game++ v4.0.0 Native C++20 Edition · By NgNamm</div>
              <div class="card-desc" id="lblUpdateStatus">Kiến trúc 100% C++20 gốc siêu nhẹ + Giao diện On-Demand giải phóng hoàn toàn RAM khi đóng cửa sổ về khay hệ thống.</div>
            </div>
            <div style="display:flex;gap:8px">
              <button class="btn" onclick="checkUpdatesManual()" data-i18n="btn_check_upd">🔍 Kiểm tra bản mới</button>
              <button class="btn btn-primary" id="btnInstallUpd" style="display:none" onclick="installUpdateNow()">⬇️ Cập nhật ngay</button>
            </div>
          </div>

          <div style="display:flex;gap:10px;flex-wrap:wrap">
            <button class="btn btn-sm" onclick="openExt('https://ngnam1204.github.io/GamePlusPlus/')">🌐 Trang chủ Game++</button>
            <button class="btn btn-sm" onclick="openExt('https://github.com/NgNam1204/GamePlusPlus')">⭐ GitHub Repository</button>
            <button class="btn btn-sm" onclick="trimRamNow()">🧹 Giải phóng RAM đệm ngay</button>
          </div>
        </div>
      </section>
    </main>
  </div>
</div>

<div id="toast" class="toast"></div>
)GPPHTML";

    html += R"GPPHTML(
<script>
/* =========================================================================
   STATE, BILINGUAL I18N & RPC LOGIC
   ========================================================================= */
let S = {
  cfg: null,
  presets: [],
  history: [],
  selectedGame: "",
  recordingKey: null,
  filterMode: "auto",
  filterActive: false,
  nvapiSupported: false,
  nvapiDll: false,
  latestUpdate: null
};

const I18N = {
  vi: {
    nav_color: "Màu Sắc & Preset",
    nav_games: "Hồ Sơ Game",
    nav_hud: "HUD & Hiệu Năng",
    nav_hotkeys: "Phím Tắt & Chụp Ảnh",
    nav_system: "Hệ Thống & Cập Nhật",
    mode_auto: "Tự Động",
    mode_on: "Bật Ngay",
    mode_off: "Tắt",
    color_title: "🎨 Tinh Chỉnh Ma Trận Màu 5×5 & Lõi Hiển Thị",
    color_desc: "Tăng độ rực rỡ (Digital Vibrance), tách nền kẻ địch và cân bằng ánh sáng mượt mà 0 độ trễ — tự trả màu gốc 100% khi Alt+Tab.",
    btn_reset_color: "↺ Mặc định",
    prev_orig: "Màu gốc (1.00x)",
    backend_lbl: "Lõi xử lý màu (Color Engine Backend)",
    lbl_sat: "Độ Rực Màu (Saturation / Vibrance)",
    lbl_con: "Độ Tương Phản (Contrast)",
    lbl_bri: "Độ Sáng Vùng Tối (Brightness)",
    lbl_warm: "Ánh Vàng Dịu Mắt Ban Đêm (Warmth)",
    preset_title: "🌐 Hệ Sinh Thái Preset & Mã Chia Sẻ GPP-Code",
    preset_desc: "Chọn nhanh cấu hình chuẩn Esports hoặc sao chép/dán chuỗi mã GPP1-... để chia sẻ cùng bạn bè.",
    btn_sync_cloud: "☁️ Đồng bộ Cloud",
    btn_copy_code: "📋 Copy mã hiện tại",
    btn_apply_code: "✨ Áp dụng mã",
    games_title: "🎯 Danh Sách Game Tự Động Kích Hoạt (Whitelist)",
    games_desc: "Khi cửa sổ thuộc danh sách này đang mở phía trước, Game++ tự động nạp hồ sơ màu riêng và trả lại màu chuẩn ngay khi Alt+Tab.",
    btn_add_running: "+ Thêm cửa sổ đang mở",
    btn_add_exe: "+ Thêm tên .exe",
    btn_browse_exe: "📂 Chọn file .exe...",
    prof_edit_lbl: "Hồ sơ màu riêng cho:",
    prof_edit_desc: "Bật công tắc bên phải nếu muốn game này dùng thông số màu riêng biệt thay vì màu chung.",
    chart_title: "📈 Biểu Đồ Thời Gian Thực (90 Giây Gần Nhất)",
    hud_cfg_title: "🖥️ Thiết Lập Thanh HUD GDI+ Xuyên Chuột Trong Suốt",
    hud_cfg_desc: "Hiển thị bằng lớp cửa sổ Windows UpdateLayeredWindow khử răng cưa mượt mà — không hook game, không chặn click chuột.",
    hud_mode_lbl: "Chế độ hiển thị HUD",
    hud_always: "Luôn hiển thị trên màn hình",
    hud_ingame: "Chỉ hiện khi vào Game Whitelist",
    hud_off: "Tắt hoàn toàn HUD",
    hud_opa_lbl: "Độ đậm nền HUD (Opacity)",
    hud_pos_lbl: "Vị trí neo trên màn hình (6 góc):",
    hud_items_lbl: "Các thông số bật trên thanh HUD:",
    hk_title: "⌨️ Phím Tắt Toàn Cục Tùy Chỉnh (RegisterHotKey)",
    hk_desc: "Bấm vào ô phím để nhấn tổ hợp phím mới. Tự động chặn gán nhầm các phím di chuyển W/A/S/D đơn lẻ.",
    btn_reset_hk: "↺ Mặc định",
    shot_title: "📸 Chụp Màn Hình Giữ Nguyên Màu Rực Rỡ (<2ms C++)",
    shot_desc: "Nhân trực tiếp Ma trận màu 5×5 đang bật lên ảnh PNG và chép sẵn vào Clipboard để dán ngay.",
    btn_open_shots: "📂 Mở thư mục ảnh",
    btn_shot_now: "📸 Chụp ngay",
    shot_clip_lbl: "Tự chép ảnh vào Clipboard",
    shot_clip_sub: "Chụp xong bấm Ctrl+V gửi ngay lên Discord / Messenger / Facebook.",
    shot_wm_lbl: "Đóng dấu thông số góc ảnh (Watermark)",
    shot_wm_sub: "Ghi nhãn tinh tế GAME++ · By NgNamm · FPS & thông số màu.",
    sys_title: "🛡️ Tối Ưu Hệ Thống An Toàn & Bảo Vệ Nhiệt Độ",
    sys_desc: "100% API chuẩn người dùng của Microsoft Windows — an toàn tuyệt đối với Riot Vanguard, VAC, FACEIT, EAC.",
    sys_startup_lbl: "Khởi động ngầm cùng Windows",
    sys_startup_sub: "Tự thu gọn xuống khay hệ thống (System Tray) chỉ tốn ~5 MB RAM khi bật máy.",
    sys_mouse_lbl: "Chuột Chuẩn Thi Đấu Esports 1:1 (Tắt Gia Tốc Windows)",
    sys_mouse_sub: "Tắt Enhance Pointer Precision để vẩy tâm Valorant / CS2 chính xác tuyệt đối theo cơ tay.",
    sys_therm_lbl: "Cảnh báo âm thanh khi GPU / CPU quá nhiệt",
    sys_therm_sub: "Phát tiếng bíp nhắc nhở nhẹ (tối đa 1 lần/phút) khi vượt ngưỡng an toàn.",
    btn_check_upd: "🔍 Kiểm tra bản mới"
  },
  en: {
    nav_color: "Color & Presets",
    nav_games: "Game Profiles",
    nav_hud: "HUD & Telemetry",
    nav_hotkeys: "Hotkeys & Capture",
    nav_system: "System & Updates",
    mode_auto: "Auto Game",
    mode_on: "Force ON",
    mode_off: "Force OFF",
    color_title: "🎨 5×5 GPU Color Matrix & Display Engine",
    color_desc: "Boost Digital Vibrance, enemy visibility, and shadow clarity with zero frame latency — restores 100% native colors on Alt+Tab.",
    btn_reset_color: "↺ Reset",
    prev_orig: "Native (1.00x)",
    backend_lbl: "Color Engine Backend",
    lbl_sat: "Digital Vibrance (Saturation)",
    lbl_con: "Contrast",
    lbl_bri: "Shadow Brightness Offset",
    lbl_warm: "Night Eye-Care Warmth",
    preset_title: "🌐 Community Presets & Shareable GPP-Codes",
    preset_desc: "Pick curated Esports presets or copy/paste GPP1-... codes to share instantly on Discord.",
    btn_sync_cloud: "☁️ Cloud Sync",
    btn_copy_code: "📋 Copy Code",
    btn_apply_code: "✨ Apply Code",
    games_title: "🎯 Auto-Trigger Game Whitelist",
    games_desc: "Game++ activates your color profile automatically when a whitelisted game is focused and resets instantly on Alt+Tab.",
    btn_add_running: "+ Add Running App",
    btn_add_exe: "+ Add .exe",
    btn_browse_exe: "📂 Browse .exe...",
    prof_edit_lbl: "Per-Game Profile for:",
    prof_edit_desc: "Enable the switch to assign custom vibrance/contrast/brightness specifically for this game.",
    chart_title: "📈 Real-Time Telemetry History (Last 90s)",
    hud_cfg_title: "🖥️ Click-Through GDI+ Layered Pill HUD",
    hud_cfg_desc: "Rendered via native per-pixel alpha UpdateLayeredWindow — zero game hooks, 100% click-through.",
    hud_mode_lbl: "HUD Visibility Mode",
    hud_always: "Always Visible",
    hud_ingame: "Only Inside Whitelisted Games",
    hud_off: "Hidden (Off)",
    hud_opa_lbl: "HUD Background Opacity",
    hud_pos_lbl: "Screen Anchor Position (6 Corners):",
    hud_items_lbl: "Displayed HUD Metrics:",
    hk_title: "⌨️ Custom Global Hotkeys (RegisterHotKey)",
    hk_desc: "Click any keybind box to record a new shortcut. Solo W/A/S/D keys are safely blocked.",
    btn_reset_hk: "↺ Defaults",
    shot_title: "📸 True-Filter C++ Screenshot (<2ms)",
    shot_desc: "Applies your active 5×5 color matrix directly onto saved PNGs and copies straight to Clipboard.",
    btn_open_shots: "📂 Open Folder",
    btn_shot_now: "📸 Capture Now",
    shot_clip_lbl: "Auto-Copy to Clipboard",
    shot_clip_sub: "Press Ctrl+V immediately in Discord / Messenger after capturing.",
    shot_wm_lbl: "Corner Stats Watermark",
    shot_wm_sub: "Subtle GAME++ · By NgNamm · FPS & Color badge.",
    sys_title: "🛡️ Anti-Cheat Safe System Tweaks & Thermal Guard",
    sys_desc: "100% documented user-mode Win32 APIs — safe with Riot Vanguard, VAC, FACEIT, and EAC.",
    sys_startup_lbl: "Start Minimized with Windows",
    sys_startup_sub: "Runs quietly in System Tray using ~5 MB RAM.",
    sys_mouse_lbl: "1:1 Raw Esports Mouse Precision",
    sys_mouse_sub: "Disables Windows Enhance Pointer Precision for muscle-memory aim.",
    sys_therm_lbl: "Thermal Overheat Audio Alert",
    sys_therm_sub: "Plays a gentle warning beep (max once/min) if GPU/CPU exceeds limits.",
    btn_check_upd: "🔍 Check Updates"
  }
};

const HK_ACTIONS = [
  { key: "toggle_filter", vi: "Bật / Tắt nhanh Bộ lọc màu", en: "Quick Toggle Color Filter" },
  { key: "toggle_hud",    vi: "Ẩn / Hiện nhanh Thanh HUD",  en: "Quick Toggle HUD Overlay" },
  { key: "screenshot",    vi: "Chụp ảnh màn hình chuẩn màu", en: "Capture True-Filter Screenshot" },
  { key: "sat_up",        vi: "Tăng nhanh Độ rực màu (+5%)", en: "Increase Vibrance (+5%)" },
  { key: "sat_down",      vi: "Giảm nhanh Độ rực màu (-5%)", en: "Decrease Vibrance (-5%)" }
];

function toast(msg) {
  const el = document.getElementById("toast");
  el.textContent = msg;
  el.classList.add("show");
  clearTimeout(window._toastTimer);
  window._toastTimer = setTimeout(() => el.classList.remove("show"), 2600);
}

function switchTab(name) {
  document.querySelectorAll(".nav-item").forEach(b => b.classList.toggle("active", b.dataset.tab === name));
  document.querySelectorAll(".tab-pane").forEach(p => p.classList.toggle("active", p.id === "tab-" + name));
  if (name === "hud") drawTelemetryChart();
}

function applyThemeAndLangUI() {
  if (!S.cfg) return;
  const th = S.cfg.theme === "light" ? "light" : "dark";
  document.documentElement.setAttribute("data-theme", th);

  const lang = S.cfg.language === "en" ? "en" : "vi";
  const dict = I18N[lang];
  document.querySelectorAll("[data-i18n]").forEach(el => {
    const k = el.getAttribute("data-i18n");
    if (dict[k]) el.textContent = dict[k];
  });

  document.getElementById("btnLang").textContent = lang === "en" ? "🌐 EN" : "🌐 VI";
  if (th === "light") {
    document.getElementById("btnTheme").textContent = lang === "en" ? "🌙 Dark" : "🌙 Tối";
  } else {
    document.getElementById("btnTheme").textContent = lang === "en" ? "☀️ Light" : "☀️ Sáng";
  }

  // Cập nhật gợi ý NVAPI rõ ràng
  const hintEl = document.getElementById("nvapiHintText");
  const optNv = document.getElementById("optNvapi");
  if (S.nvapiSupported) {
    optNv.disabled = false;
    hintEl.textContent = lang === "en"
      ? "Direct NVIDIA display detected! Both DWM 5×5 Matrix and NVAPI Hardware Vibrance are ready."
      : "Phát hiện màn hình cắm trực tiếp card rời NVIDIA! Hỗ trợ đầy đủ cả DWM 5×5 và NVAPI Phần cứng.";
  } else {
    optNv.disabled = true;
    hintEl.textContent = lang === "en"
      ? (S.nvapiDll ? "Optimus Laptop (display wired via iGPU) — Auto-using 100% accurate DWM 5×5 GPU Matrix." : "Non-NVIDIA display output — Using universal DWM 5×5 GPU Matrix.")
      : (S.nvapiDll ? "Laptop Optimus (màn hình nối qua iGPU) — Tự động dùng DWM 5×5 GPU Matrix chuẩn xác 100%." : "Đầu xuất màn hình tích hợp — Đang dùng DWM 5×5 GPU Matrix tương thích mọi GPU.");
  }

  renderPresets();
  renderHotkeyRows({});
  drawTelemetryChart();
}

async function toggleTheme() {
  if (!S.cfg) return;
  S.cfg.theme = (S.cfg.theme === "light") ? "dark" : "light";
  applyThemeAndLangUI();
  await gppInvoke("set_theme", { theme: S.cfg.theme });
}

async function toggleLang() {
  if (!S.cfg) return;
  S.cfg.language = (S.cfg.language === "en") ? "vi" : "en";
  applyThemeAndLangUI();
  await gppInvoke("set_language", { language: S.cfg.language });
}

/* Cập nhật bộ lọc SVG xem trước trực tiếp */
function updateLivePreviewSvg(sat, con, bri, warm) {
  const Lr = 0.2126, Lg = 0.7152, Lb = 0.0722;
  const sr0 = (1 - sat) * Lr, sr1 = (1 - sat) * Lg, sr2 = (1 - sat) * Lb;
  // Lưu ý: SVG feColorMatrix nhân vector cột bên phải, tức là chuyển vị của ma trận hàng Magnification!
  let r0 = (sr0 + sat) * con, r1 = sr1 * con,       r2 = sr2 * con;
  let g0 = sr0 * con,         g1 = (sr1 + sat)*con, g2 = sr2 * con;
  let b0 = sr0 * con,         b1 = sr1 * con,       b2 = (sr2 + sat) * con;
  let t = 0.5 * (1 - con) + bri;
  let tr = t, tg = t, tb = t;
  if (warm > 0.001) {
    const wr = 1 + 0.04 * warm, wg = 1 - 0.06 * warm, wb = 1 - 0.28 * warm;
    r0 *= wr; r1 *= wr; r2 *= wr; tr *= wr;
    g0 *= wg; g1 *= wg; g2 *= wg; tg *= wg;
    b0 *= wb; b1 *= wb; b2 *= wb; tb *= wb;
  }
  const vals = [
    r0.toFixed(4), r1.toFixed(4), r2.toFixed(4), 0, tr.toFixed(4),
    g0.toFixed(4), g1.toFixed(4), g2.toFixed(4), 0, tg.toFixed(4),
    b0.toFixed(4), b1.toFixed(4), b2.toFixed(4), 0, tb.toFixed(4),
    0, 0, 0, 1, 0
  ].join(" ");
  document.getElementById("feMatNode").setAttribute("values", vals);
  document.getElementById("prevActiveTag").textContent = `Game++ (${sat.toFixed(2)}x)`;
}

function makeGppCode(sat, con, bri, warm, tag="CUSTOM") {
  const s = Math.round(sat * 100).toString().padStart(3, "0");
  const c = Math.round(con * 100).toString().padStart(3, "0");
  const bi = Math.round(bri * 100);
  const bStr = (bi >= 0 ? "+" : "-") + Math.abs(bi).toString().padStart(2, "0");
  const w = Math.round(warm * 100).toString().padStart(2, "0");
  return `GPP1-${tag}-S${s}-C${c}-B${bStr}-W${w}`;
}

async function onColorSliderChange(persist) {
  const sat = parseInt(document.getElementById("rngSat").value, 10) / 100;
  const con = parseInt(document.getElementById("rngCon").value, 10) / 100;
  const bri = parseInt(document.getElementById("rngBri").value, 10) / 100;
  const warm = parseInt(document.getElementById("rngWarm").value, 10) / 100;
  const warmOn = document.getElementById("chkWarm").checked;
  const backend = document.getElementById("selBackend").value;

  document.getElementById("valSat").textContent = `${Math.round(sat*100)}% (${sat.toFixed(2)}x)`;
  document.getElementById("valCon").textContent = `${Math.round(con*100)}% (${con.toFixed(2)}x)`;
  document.getElementById("valBri").textContent = `${bri >= 0 ? '+' : ''}${Math.round(bri*100)}%`;
  document.getElementById("valWarm").textContent = `${Math.round(warm*100)}%`;
  document.getElementById("inpGppCode").value = makeGppCode(sat, con, bri, warmOn ? warm : 0);

  updateLivePreviewSvg(sat, con, bri, warmOn ? warm : 0);

  S.cfg.saturation = sat;
  S.cfg.contrast = con;
  S.cfg.brightness = bri;
  S.cfg.night_warmth = warm;
  S.cfg.night_warmth_enabled = warmOn;
  S.cfg.color_backend = backend;

  await gppInvoke("update_color", {
    saturation: sat, contrast: con, brightness: bri,
    night_warmth_enabled: warmOn, night_warmth: warm,
    color_backend: backend, save: !!persist
  });
}

async function resetDefaultColors() {
  document.getElementById("rngSat").value = 165;
  document.getElementById("rngCon").value = 105;
  document.getElementById("rngBri").value = 2;
  document.getElementById("rngWarm").value = 35;
  document.getElementById("chkWarm").checked = false;
  await onColorSliderChange(true);
  toast(S.cfg.language === "en" ? "Restored balanced color defaults" : "Đã khôi phục thông số màu chuẩn");
}

function renderPresets() {
  const box = document.getElementById("presetContainer");
  box.innerHTML = "";
  const lang = S.cfg.language === "en" ? "en" : "vi";
  S.presets.forEach(p => {
    const btn = document.createElement("button");
    btn.className = "preset-btn";
    const nm = lang === "en" ? p.name_en : p.name_vi;
    btn.innerHTML = `<span class="preset-name">${nm}</span><span class="preset-meta">S:${p.saturation.toFixed(2)} · C:${p.contrast.toFixed(2)}</span>`;
    btn.onclick = async () => {
      document.getElementById("rngSat").value = Math.round(p.saturation * 100);
      document.getElementById("rngCon").value = Math.round(p.contrast * 100);
      document.getElementById("rngBri").value = Math.round(p.brightness * 100);
      if (p.warmth > 0.01) {
        document.getElementById("rngWarm").value = Math.round(p.warmth * 100);
        document.getElementById("chkWarm").checked = true;
      }
      await onColorSliderChange(true);
      document.getElementById("inpGppCode").value = makeGppCode(p.saturation, p.contrast, p.brightness, p.warmth, p.tag || "PRESET");
      toast((lang === "en" ? "Applied preset: " : "Đã áp dụng: ") + nm);
    };
    box.appendChild(btn);
  });
}

async function copyCurrentGppCode() {
  const code = document.getElementById("inpGppCode").value.trim();
  if (!code) return;
  await gppInvoke("copy_text", { text: code });
  toast(S.cfg.language === "en" ? "Copied GPP-Code to Clipboard!" : "Đã chép mã màu GPP-Code vào Clipboard!");
}

async function applyPastedGppCode() {
  const raw = document.getElementById("inpGppCode").value.trim();
  const res = await gppInvoke("apply_gpp_code", { code: raw });
  if (res && res.ok) {
    document.getElementById("rngSat").value = Math.round(res.saturation * 100);
    document.getElementById("rngCon").value = Math.round(res.contrast * 100);
    document.getElementById("rngBri").value = Math.round(res.brightness * 100);
    if (res.warmth > 0.01) {
      document.getElementById("rngWarm").value = Math.round(res.warmth * 100);
      document.getElementById("chkWarm").checked = true;
    }
    await onColorSliderChange(true);
    document.getElementById("inpGppCode").value = res.canonical;
    toast(S.cfg.language === "en" ? "Applied GPP-Code successfully!" : "Đã áp dụng mã màu thành công!");
  } else {
    toast(S.cfg.language === "en" ? "Invalid GPP1-... code format" : "Mã màu không hợp lệ (Chuẩn: GPP1-TAG-S175-C108-B+02)");
  }
}

async function syncCloudPresets() {
  toast(S.cfg.language === "en" ? "Syncing presets from GitHub..." : "Đang đồng bộ kho Preset từ GitHub...");
  const res = await gppInvoke("sync_presets", {});
  if (res && res.ok && res.presets) {
    S.presets = res.presets;
    renderPresets();
    toast(S.cfg.language === "en" ? `Synced ${res.presets.length} presets!` : `Đã cập nhật ${res.presets.length} Preset cộng đồng!`);
  } else {
    toast(S.cfg.language === "en" ? "Using offline built-in presets" : "Đang dùng bộ Preset tích hợp sẵn");
  }
}

async function setFilterMode(mode) {
  S.filterMode = mode;
  document.getElementById("modeAuto").classList.toggle("active", mode === "auto");
  document.getElementById("modeOn").classList.toggle("active", mode === "force_on");
  document.getElementById("modeOff").classList.toggle("active", mode === "force_off");
  await gppInvoke("set_filter_mode", { mode });
}

/* =========================================================================
   TAB 2: WHITELIST & PER-GAME PROFILES
   ========================================================================= */
function renderRunningAppsDropdown(apps) {
  const sel = document.getElementById("selRunningApps");
  sel.innerHTML = "";
  if (!apps || apps.length === 0) {
    const opt = document.createElement("option");
    opt.value = ""; opt.textContent = "-- Không có cửa sổ ứng dụng --";
    sel.appendChild(opt);
    return;
  }
  apps.forEach(a => {
    const opt = document.createElement("option");
    opt.value = a.exe;
    opt.textContent = `${a.exe}  —  ${a.title}`;
    sel.appendChild(opt);
  });
}

async function refreshRunningApps() {
  const res = await gppInvoke("refresh_running_apps", {});
  if (res && res.apps) renderRunningAppsDropdown(res.apps);
}

function renderExeList() {
  const box = document.getElementById("exeListContainer");
  box.innerHTML = "";
  const list = S.cfg.whitelist || [];
  if (!S.selectedGame && list.length > 0) S.selectedGame = list[0];

  list.forEach(exe => {
    const row = document.createElement("div");
    row.className = "exe-item" + (S.selectedGame === exe ? " selected" : "");
    const gp = (S.cfg.profiles && S.cfg.profiles[exe]) || { use_custom: false };
    const badge = gp.use_custom
      ? `<span class="badge-pill badge-ok">S:${gp.saturation.toFixed(2)} C:${gp.contrast.toFixed(2)}</span>`
      : `<span class="badge-pill">Màu chung</span>`;

    row.innerHTML = `<span class="exe-name">🎮 ${exe}</span>${badge}<button class="btn btn-sm btn-danger">✕</button>`;
    row.querySelector(".exe-name").onclick = () => { S.selectedGame = exe; renderExeList(); loadSelectedGameProfileUI(); };
    row.querySelector("button").onclick = async () => {
      S.cfg.whitelist = S.cfg.whitelist.filter(x => x !== exe);
      if (S.selectedGame === exe) S.selectedGame = S.cfg.whitelist[0] || "";
      renderExeList(); loadSelectedGameProfileUI();
      await gppInvoke("save_whitelist", { whitelist: S.cfg.whitelist, profiles: S.cfg.profiles });
    };
    box.appendChild(row);
  });
  loadSelectedGameProfileUI();
}

function loadSelectedGameProfileUI() {
  const card = document.getElementById("profileEditorCard");
  if (!S.selectedGame) {
    card.style.opacity = "0.5";
    document.getElementById("lblSelectedGame").textContent = "--";
    return;
  }
  card.style.opacity = "1";
  document.getElementById("lblSelectedGame").textContent = S.selectedGame;
  if (!S.cfg.profiles[S.selectedGame]) {
    S.cfg.profiles[S.selectedGame] = { use_custom: false, saturation: S.cfg.saturation, contrast: S.cfg.contrast, brightness: S.cfg.brightness };
  }
  const gp = S.cfg.profiles[S.selectedGame];
  document.getElementById("chkGameCustom").checked = !!gp.use_custom;
  document.getElementById("rngGameSat").value = Math.round(gp.saturation * 100);
  document.getElementById("rngGameCon").value = Math.round(gp.contrast * 100);
  document.getElementById("rngGameBri").value = Math.round(gp.brightness * 100);
  document.getElementById("gameSlidersWrap").style.opacity = gp.use_custom ? "1" : "0.48";
  updateGameSliderLabels();
}

function updateGameSliderLabels() {
  const s = parseInt(document.getElementById("rngGameSat").value, 10);
  const c = parseInt(document.getElementById("rngGameCon").value, 10);
  const b = parseInt(document.getElementById("rngGameBri").value, 10);
  document.getElementById("valGameSat").textContent = s + "%";
  document.getElementById("valGameCon").textContent = c + "%";
  document.getElementById("valGameBri").textContent = (b >= 0 ? "+" : "") + b + "%";
}

async function saveSelectedGameProfile() {
  if (!S.selectedGame) return;
  const gp = {
    use_custom: document.getElementById("chkGameCustom").checked,
    saturation: parseInt(document.getElementById("rngGameSat").value, 10) / 100,
    contrast: parseInt(document.getElementById("rngGameCon").value, 10) / 100,
    brightness: parseInt(document.getElementById("rngGameBri").value, 10) / 100
  };
  S.cfg.profiles[S.selectedGame] = gp;
  document.getElementById("gameSlidersWrap").style.opacity = gp.use_custom ? "1" : "0.48";
  renderExeList();
  await gppInvoke("save_whitelist", { whitelist: S.cfg.whitelist, profiles: S.cfg.profiles });
}

async function addExeCommon(raw) {
  if (!raw) return;
  const res = await gppInvoke("normalize_and_add_exe", { exe: raw });
  if (res && res.ok) {
    S.cfg.whitelist = res.whitelist;
    S.cfg.profiles = res.profiles;
    S.selectedGame = res.added;
    renderExeList();
    toast((S.cfg.language === "en" ? "Added to whitelist: " : "Đã thêm vào Whitelist: ") + res.added);
  }
}

function addSelectedRunningApp() { addExeCommon(document.getElementById("selRunningApps").value); }
function addTypedExe() {
  const inp = document.getElementById("inpCustomExe");
  addExeCommon(inp.value); inp.value = "";
}
async function browseExeDialog() {
  const res = await gppInvoke("browse_exe", {});
  if (res && res.ok && res.exe) addExeCommon(res.exe);
}

/* =========================================================================
   TAB 3: HUD & TELEMETRY CANVAS
   ========================================================================= */
function setHudPos(pos) {
  S.cfg.hud_position = pos;
  document.querySelectorAll(".anchor-btn").forEach(b => b.classList.toggle("active", b.dataset.pos === pos));
  saveHudSettings();
}

async function saveHudSettings() {
  S.cfg.hud_mode = document.getElementById("selHudMode").value;
  S.cfg.hud_opacity = parseInt(document.getElementById("rngHudOpa").value, 10) / 100;
  const keys = ["brand","fps","fps_low","frametime","gpu_temp","gpu_load","cpu_temp","cpu_load","ram"];
  keys.forEach(k => { S.cfg.hud_items[k] = document.getElementById("hi_" + k).checked; });
  await gppInvoke("save_hud", {
    hud_mode: S.cfg.hud_mode,
    hud_position: S.cfg.hud_position,
    hud_opacity: S.cfg.hud_opacity,
    hud_items: S.cfg.hud_items
  });
}

function drawTelemetryChart() {
  const cv = document.getElementById("telemetryCanvas");
  if (!cv || cv.clientWidth === 0) return;
  const dpr = window.devicePixelRatio || 1;
  const w = cv.clientWidth, h = cv.clientHeight;
  if (cv.width !== Math.round(w * dpr) || cv.height !== Math.round(h * dpr)) {
    cv.width = Math.round(w * dpr); cv.height = Math.round(h * dpr);
  }
  const ctx = cv.getContext("2d");
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  ctx.clearRect(0, 0, w, h);

  const st = getComputedStyle(document.documentElement);
  const cGrid = st.getPropertyValue("--chart-grid").trim();
  const cFps  = st.getPropertyValue("--chart-fps").trim();
  const cGpu  = st.getPropertyValue("--chart-gpu").trim();
  const cCpu  = st.getPropertyValue("--chart-cpu").trim();
  const cTxt  = st.getPropertyValue("--text-muted").trim();

  ctx.strokeStyle = cGrid; ctx.lineWidth = 1;
  for (let i = 1; i <= 3; i++) {
    const y = (h / 4) * i;
    ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(w, y); ctx.stroke();
  }

  const pts = S.history || [];
  if (pts.length < 2) return;

  let maxFps = 160;
  pts.forEach(p => { if (p.fps > maxFps) maxFps = p.fps + 20; });

  function plotLine(getter, maxVal, color) {
    ctx.strokeStyle = color; ctx.lineWidth = 2.1; ctx.lineJoin = "round";
    ctx.beginPath();
    for (let i = 0; i < pts.length; i++) {
      const x = (i / Math.max(1, 89)) * (w - 16) + 8;
      const v = Math.max(0, Math.min(maxVal, getter(pts[i])));
      const y = h - 10 - (v / maxVal) * (h - 22);
      if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
    }
    ctx.stroke();
  }

  plotLine(p => p.cpu_load, 100, cCpu);
  plotLine(p => p.gpu_temp, 105, cGpu);
  plotLine(p => p.fps, maxFps, cFps);

  ctx.fillStyle = cTxt; ctx.font = "600 11px Segoe UI";
  ctx.fillText(`Scale FPS: 0–${maxFps}  |  Temp/Load: 0–100`, 10, 15);
}

/* =========================================================================
   TAB 4: HOTKEYS RECORDER & SCREENSHOT
   ========================================================================= */
function renderHotkeyRows(statuses) {
  const wrap = document.getElementById("hotkeyRowsWrap");
  wrap.innerHTML = "";
  const lang = S.cfg.language === "en" ? "en" : "vi";

  HK_ACTIONS.forEach(act => {
    const combo = (S.cfg.hotkeys && S.cfg.hotkeys[act.key]) || "";
    const st = (statuses && statuses[act.key]) || "ok";
    let badgeCls = "badge-ok", badgeTxt = "OK";
    if (!S.cfg.hotkeys_enabled || st === "disabled") { badgeCls = ""; badgeTxt = lang === "en" ? "OFF" : "Đã tắt"; }
    else if (st === "conflict") { badgeCls = "badge-err"; badgeTxt = lang === "en" ? "Conflict" : "Trùng phím"; }
    else if (st === "invalid") { badgeCls = "badge-warn"; badgeTxt = lang === "en" ? "Invalid" : "Không hợp lệ"; }

    const row = document.createElement("div");
    row.className = "hk-row";
    row.innerHTML = `
      <span style="font-weight:700;color:var(--text-primary)">${lang === "en" ? act.en : act.vi}</span>
      <div style="display:flex;align-items:center;gap:8px">
        <span class="badge-pill ${badgeCls}" id="hkst_${act.key}">${badgeTxt}</span>
        <button class="hk-btn" id="hkbtn_${act.key}">${combo || "---"}</button>
      </div>`;
    const btn = row.querySelector("button");
    btn.onclick = () => {
      S.recordingKey = act.key;
      document.querySelectorAll(".hk-btn").forEach(b => b.classList.remove("recording"));
      btn.classList.add("recording");
      btn.textContent = lang === "en" ? "Press keys..." : "Nhấn tổ hợp phím...";
    };
    wrap.appendChild(row);
  });
}

window.addEventListener("keydown", async (e) => {
  if (!S.recordingKey) return;
  e.preventDefault(); e.stopPropagation();
  if (e.key === "Escape") {
    S.recordingKey = null;
    renderHotkeyRows(S.lastHkStatus);
    return;
  }
  if (["Control","Alt","Shift","Meta"].includes(e.key)) return;

  const mods = [];
  if (e.ctrlKey) mods.push("Ctrl");
  if (e.altKey) mods.push("Alt");
  if (e.shiftKey) mods.push("Shift");

  let keyName = e.key;
  if (keyName.length === 1) keyName = keyName.toUpperCase();
  else if (keyName === "ArrowUp") keyName = "Up";
  else if (keyName === "ArrowDown") keyName = "Down";
  else if (keyName === "ArrowLeft") keyName = "Left";
  else if (keyName === "ArrowRight") keyName = "Right";

  const isFn = /^F([1-9]|1[0-9]|2[0-4])$/i.test(keyName);
  if (mods.length === 0 && !isFn && keyName !== "Pause" && keyName !== "Insert") {
    toast(S.cfg.language === "en" ? "Please combine with Alt / Ctrl / Shift (protects WASD)" : "Vui lòng kèm phím Alt / Ctrl / Shift (bảo vệ phím di chuyển game)");
    return;
  }

  const combo = [...mods, keyName].join("+");
  S.cfg.hotkeys[S.recordingKey] = combo;
  S.recordingKey = null;
  await saveHotkeysConfig();
});

async function saveHotkeysConfig() {
  S.cfg.hotkeys_enabled = document.getElementById("chkHotkeysMaster").checked;
  const res = await gppInvoke("save_hotkeys", {
    hotkeys_enabled: S.cfg.hotkeys_enabled,
    hotkeys: S.cfg.hotkeys
  });
  if (res && res.statuses) S.lastHkStatus = res.statuses;
  renderHotkeyRows(S.lastHkStatus);
}

async function resetDefaultHotkeys() {
  S.cfg.hotkeys = {
    toggle_filter: "Alt+F9",
    toggle_hud: "Alt+F10",
    screenshot: "Alt+F12",
    sat_up: "Ctrl+Alt+Up",
    sat_down: "Ctrl+Alt+Down"
  };
  document.getElementById("chkHotkeysMaster").checked = true;
  await saveHotkeysConfig();
  toast(S.cfg.language === "en" ? "Restored default hotkeys" : "Đã khôi phục phím tắt mặc định");
}

async function takeScreenshotNow() {
  const res = await gppInvoke("take_screenshot", {});
  if (res && res.ok) {
    toast(S.cfg.language === "en" ? "Saved PNG & copied to Clipboard!" : "Đã lưu ảnh chuẩn màu & chép vào Clipboard!");
  } else {
    toast("Screenshot error");
  }
}
function openScreenshotsFolder() { gppInvoke("open_screenshots_dir", {}); }

/* =========================================================================
   TAB 5: SYSTEM & AUTO-UPDATE
   ========================================================================= */
async function saveShotAndSysSettings() {
  S.cfg.screenshot_clipboard = document.getElementById("chkShotClip").checked;
  S.cfg.screenshot_watermark = document.getElementById("chkShotWm").checked;
  S.cfg.start_with_windows = document.getElementById("chkStartup").checked;
  S.cfg.thermal_alert_enabled = document.getElementById("chkThermal").checked;
  S.cfg.gpu_temp_limit_c = parseInt(document.getElementById("rngGpuLim").value, 10);
  S.cfg.cpu_temp_limit_c = parseInt(document.getElementById("rngCpuLim").value, 10);
  await gppInvoke("save_system", {
    screenshot_clipboard: S.cfg.screenshot_clipboard,
    screenshot_watermark: S.cfg.screenshot_watermark,
    start_with_windows: S.cfg.start_with_windows,
    thermal_alert_enabled: S.cfg.thermal_alert_enabled,
    gpu_temp_limit_c: S.cfg.gpu_temp_limit_c,
    cpu_temp_limit_c: S.cfg.cpu_temp_limit_c
  });
}

async function toggleRawMouse() {
  const raw = document.getElementById("chkRawMouse").checked;
  const res = await gppInvoke("set_mouse_raw", { raw });
  if (res && res.ok) {
    toast(raw
      ? (S.cfg.language === "en" ? "Enabled 1:1 Raw Mouse Precision!" : "Đã bật Chuột 1:1 Chuẩn Esports!")
      : (S.cfg.language === "en" ? "Restored standard Windows pointer curve" : "Đã trả về gia tốc chuột mặc định Windows"));
  }
}

async function trimRamNow() {
  const res = await gppInvoke("trim_ram", {});
  if (res && res.ram_mb !== undefined) {
    document.getElementById("lblRamFootprint").textContent = res.ram_mb.toFixed(1) + " MB";
    toast(S.cfg.language === "en" ? "Trimmed working set memory!" : "Đã tối ưu bộ nhớ đệm gọn nhẹ!");
  }
}

async function checkUpdatesManual() {
  const lbl = document.getElementById("lblUpdateStatus");
  lbl.textContent = S.cfg.language === "en" ? "Checking GitHub Releases..." : "Đang kiểm tra phiên bản mới trên GitHub...";
  const res = await gppInvoke("check_update", {});
  if (res && res.checked) {
    if (res.has_update) {
      S.latestUpdate = res;
      lbl.textContent = (S.cfg.language === "en" ? "New version available: v" : "Đã có phiên bản mới: v") + res.latest_version;
      document.getElementById("btnInstallUpd").style.display = "inline-flex";
      toast("Game++ v" + res.latest_version + " available!");
    } else {
      lbl.textContent = S.cfg.language === "en"
        ? `You are running the latest version (v${res.latest_version} Native C++20).`
        : `Bạn đang sử dụng phiên bản mới nhất (v${res.latest_version} Native C++20).`;
      toast(S.cfg.language === "en" ? "Already up to date!" : "Đang ở bản mới nhất!");
    }
  } else {
    lbl.textContent = S.cfg.language === "en" ? "Could not reach GitHub right now." : "Tạm thời chưa kết nối được tới GitHub Releases.";
  }
}

async function installUpdateNow() {
  if (!S.latestUpdate || !S.latestUpdate.download_url) return;
  toast(S.cfg.language === "en" ? "Downloading update & restarting..." : "Đang tải bản cập nhật và tự khởi động lại...");
  await gppInvoke("install_update", { url: S.latestUpdate.download_url });
}

function openExt(url) { gppInvoke("open_url", { url }); }

/* =========================================================================
   LIVE POLLING & BOOTSTRAP
   ========================================================================= */
function applyLiveTelemetry(d) {
  if (!d) return;
  const t = d.telemetry;
  if (t) {
    document.getElementById("kpiFps").textContent = t.fps > 0 ? t.fps : "--";
    document.getElementById("kpiFpsSub").textContent = `1% Low: ${t.fps_1p_low || '--'} · ${t.frametime_ms ? t.frametime_ms.toFixed(1) : '--'} ms · ${t.refresh_rate_hz}Hz`;
    document.getElementById("kpiGpuName").textContent = t.gpu_name || "GPU";
    document.getElementById("kpiGpu").textContent = t.gpu_temp > 0 ? `${Math.round(t.gpu_temp)}°C` : `${Math.round(t.gpu_load)}%`;
    document.getElementById("kpiGpuSub").textContent = `Load: ${Math.round(t.gpu_load)}% · VRAM: ${t.vram_used_mb}/${t.vram_total_mb} MB`;
    document.getElementById("kpiCpu").textContent = `${Math.round(t.cpu_load)}%`;
    document.getElementById("kpiCpuSub").textContent = t.cpu_temp > 0 ? `Temp: ${Math.round(t.cpu_temp)}°C` : "Temp: ACPI Ready";
    document.getElementById("kpiRam").textContent = `${t.ram_used_gb.toFixed(1)} GB`;
    document.getElementById("kpiRamSub").textContent = `${t.ram_used_gb.toFixed(1)} / ${t.ram_total_gb.toFixed(1)} GB (${Math.round(t.ram_percent)}%)`;

    const badge = document.getElementById("statusBadge");
    const stTxt = document.getElementById("statusText");
    const lang = S.cfg.language === "en" ? "en" : "vi";
    badge.classList.toggle("active", !!d.filter_active);
    if (d.filter_active) {
      stTxt.textContent = t.in_whitelisted_game
        ? (lang === "en" ? `Active in ${t.foreground_exe}` : `Đang kích hoạt: ${t.foreground_exe}`)
        : (lang === "en" ? "Color Matrix Active" : "Đang bật Bộ lọc màu");
    } else {
      stTxt.textContent = lang === "en" ? "Standby (Native Colors)" : "Chế độ chờ (Màu gốc chuẩn)";
    }
  }

  if (d.ram_mb !== undefined) {
    document.getElementById("lblRamFootprint").textContent = d.ram_mb.toFixed(1) + " MB";
  }
  if (d.engine_label) {
    document.getElementById("engineBadge").textContent = d.engine_label;
  }
  if (d.filter_mode && d.filter_mode !== S.filterMode) {
    S.filterMode = d.filter_mode;
    document.getElementById("modeAuto").classList.toggle("active", d.filter_mode === "auto");
    document.getElementById("modeOn").classList.toggle("active", d.filter_mode === "force_on");
    document.getElementById("modeOff").classList.toggle("active", d.filter_mode === "force_off");
  }
  if (d.session && d.session.has_data) {
    const s = d.session;
    document.getElementById("sessionSummaryText").textContent =
      `🏆 Phiên gần nhất (${s.game_exe}, ${Math.round(s.duration_sec/60)}p): TB ${s.avg_fps} FPS · Đỉnh ${s.max_fps} FPS · 1% Low ${s.low_1p_fps} · GPU Max ${Math.round(s.max_gpu_temp)}°C`;
  }
  if (d.history) {
    S.history = d.history;
    if (document.getElementById("tab-hud").classList.contains("active")) drawTelemetryChart();
  }
  // Đồng bộ thanh kéo nếu người dùng bấm phím tắt tăng/giảm độ rực
  if (d.live_sat !== undefined && Math.abs(d.live_sat - S.cfg.saturation) > 0.005) {
    S.cfg.saturation = d.live_sat;
    document.getElementById("rngSat").value = Math.round(d.live_sat * 100);
    document.getElementById("valSat").textContent = `${Math.round(d.live_sat*100)}% (${d.live_sat.toFixed(2)}x)`;
    updateLivePreviewSvg(S.cfg.saturation, S.cfg.contrast, S.cfg.brightness, S.cfg.night_warmth_enabled ? S.cfg.night_warmth : 0);
  }
}

async function initApp() {
  const init = await gppGetInitialPayload();
  S.cfg = init.config;
  S.presets = init.presets || [];
  S.history = init.history || [];
  S.nvapiSupported = !!init.nvapi_supported;
  S.nvapiDll = !!init.nvapi_dll;
  S.lastHkStatus = init.hotkey_status || {};

  // Điền giá trị vào Controls
  document.getElementById("selBackend").value = (S.nvapiSupported && S.cfg.color_backend === "nvapi") ? "nvapi" : "dwm";
  document.getElementById("rngSat").value = Math.round(S.cfg.saturation * 100);
  document.getElementById("rngCon").value = Math.round(S.cfg.contrast * 100);
  document.getElementById("rngBri").value = Math.round(S.cfg.brightness * 100);
  document.getElementById("rngWarm").value = Math.round(S.cfg.night_warmth * 100);
  document.getElementById("chkWarm").checked = !!S.cfg.night_warmth_enabled;

  document.getElementById("valSat").textContent = `${Math.round(S.cfg.saturation*100)}% (${S.cfg.saturation.toFixed(2)}x)`;
  document.getElementById("valCon").textContent = `${Math.round(S.cfg.contrast*100)}% (${S.cfg.contrast.toFixed(2)}x)`;
  document.getElementById("valBri").textContent = `${S.cfg.brightness >= 0 ? '+' : ''}${Math.round(S.cfg.brightness*100)}%`;
  document.getElementById("valWarm").textContent = `${Math.round(S.cfg.night_warmth*100)}%`;
  document.getElementById("inpGppCode").value = makeGppCode(S.cfg.saturation, S.cfg.contrast, S.cfg.brightness, S.cfg.night_warmth_enabled ? S.cfg.night_warmth : 0);
  updateLivePreviewSvg(S.cfg.saturation, S.cfg.contrast, S.cfg.brightness, S.cfg.night_warmth_enabled ? S.cfg.night_warmth : 0);

  document.getElementById("selHudMode").value = S.cfg.hud_mode;
  document.getElementById("rngHudOpa").value = Math.round(S.cfg.hud_opacity * 100);
  document.getElementById("valHudOpa").textContent = Math.round(S.cfg.hud_opacity * 100) + "%";
  document.querySelectorAll(".anchor-btn").forEach(b => b.classList.toggle("active", b.dataset.pos === S.cfg.hud_position));
  ["brand","fps","fps_low","frametime","gpu_temp","gpu_load","cpu_temp","cpu_load","ram"].forEach(k => {
    document.getElementById("hi_" + k).checked = !!S.cfg.hud_items[k];
  });

  document.getElementById("chkHotkeysMaster").checked = !!S.cfg.hotkeys_enabled;
  document.getElementById("chkShotClip").checked = !!S.cfg.screenshot_clipboard;
  document.getElementById("chkShotWm").checked = !!S.cfg.screenshot_watermark;
  document.getElementById("chkStartup").checked = !!init.startup_enabled;
  document.getElementById("chkRawMouse").checked = !!init.raw_mouse;
  document.getElementById("chkThermal").checked = !!S.cfg.thermal_alert_enabled;
  document.getElementById("rngGpuLim").value = Math.round(S.cfg.gpu_temp_limit_c);
  document.getElementById("valGpuLim").textContent = Math.round(S.cfg.gpu_temp_limit_c) + "°C";
  document.getElementById("rngCpuLim").value = Math.round(S.cfg.cpu_temp_limit_c);
  document.getElementById("valCpuLim").textContent = Math.round(S.cfg.cpu_temp_limit_c) + "°C";

  renderRunningAppsDropdown(init.running_apps || []);
  renderExeList();
  applyThemeAndLangUI();
  applyLiveTelemetry(init);

  window.addEventListener("resize", () => drawTelemetryChart());
  setInterval(async () => {
    try {
      const live = await gppPollLive();
      applyLiveTelemetry(live);
    } catch (_) {}
  }, 1000);
}

window.addEventListener("DOMContentLoaded", initApp);
</script>
</body>
</html>
)GPPHTML";

    return html;
}

} // namespace gpp
