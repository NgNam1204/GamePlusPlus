<div align="center">

<img src="assets/banner.png" alt="Game++ Pro Gaming Suite Banner" width="100%" />

<br />

# ⚡ Game++ — Pro Gaming Display, HUD & Telemetry Suite

**Zero-FPS-Drop Color Vibrance • Click-Through Esports HUD • WDDM Kernel FPS & Thermal Telemetry • Shareable Preset Ecosystem**

*Designed & Crafted **By NgNamm***

[![Platform](https://img.shields.io/badge/Platform-Windows%2010%20%7C%2011%20(x64)-00D4FF?style=for-the-badge&logo=windows&logoColor=white)](#)
[![Python](https://img.shields.io/badge/Python-3.10%2B-3776AB?style=for-the-badge&logo=python&logoColor=white)](#)
[![FPS Impact](https://img.shields.io/badge/FPS%20Drop-0.0%25%20(OS%20DWM%205x5)-00F5A0?style=for-the-badge)](#)
[![Anti-Cheat](https://img.shields.io/badge/Anti--Cheat-100%25%20Safe%20(Vanguard%20%2F%20FACEIT%20%2F%20VAC)-FF4655?style=for-the-badge)](#)
[![License](https://img.shields.io/badge/License-MIT-6366F1?style=for-the-badge)](LICENSE)

[**🌐 Trang Chủ Website (Live Demo & Tải Nhanh)**](https://ngnam1204.github.io/GamePlusPlus/) • [**🇻🇳 Giới Thiệu (Tiếng Việt)**](#-giới-thiệu-tiếng-việt) • [**🇬🇧 Overview (English)**](#-overview-english) • [**📥 Tải Bản `.exe` (Releases)**](../../releases) • [**🔗 Mã Màu Mẫu (Preset Codes)**](#-mã-màu-chuẩn-thi-đấu-sample-gpp-codes)

</div>

---

## 🇻🇳 Giới Thiệu (Tiếng Việt)

**Game++** *(phát triển bởi **NgNamm**)* là bộ công cụ tối ưu hiển thị màu sắc và giám sát phần cứng thế hệ mới dành riêng cho game thủ Windows (đặc biệt tối ưu cho cả **PC rời** lẫn **Laptop Gaming xuất hình qua iGPU Intel/AMD Optimus** — nơi NVIDIA Control Panel thường ẩn mất mục *Digital Vibrance*).

Khác với các bộ lọc shader nặng nề gây tụt khung hình hoặc trễ chuột (*Input Lag*), **Game++** giao tiếp trực tiếp với nhân hiển thị **Windows DWM (`Magnification.dll`)** và **Windows Graphics Kernel (`D3DKMTQueryStatistics`)**:
- **0% Giảm FPS — 0ms Độ trễ đầu vào:** Áp dụng phép biến đổi ma trận màu đồng nhất 5×5 ngay ở tầng ghép kênh hệ điều hành.
- **100% An toàn với Riot Vanguard, FACEIT AC, VAC, EAC & BattlEye:** Tuyệt đối **không** tiêm DLL (*No DLL Injection*), **không** hook DirectX/OpenGL/Vulkan, **không** gọi `OpenProcess` đọc bộ nhớ game và **không** nạp kernel driver nhạy cảm (`WinRing0`).

### ✨ Tính Năng Nổi Bật (v3.0.0)

| Nhóm tính năng | Chi tiết công nghệ |
| :--- | :--- |
| 🎨 **Bộ lọc màu tự động theo từng Game** | Tự động bật **Saturation, Contrast, Brightness** khi cửa sổ game (VD: *Valorant, CS2, PUBG, Apex*) được focus và **trả về màu gốc ngay tức khắc** khi `Alt + Tab` ra ngoài. Hỗ trợ **Per-Game Profiles** riêng cho từng trò chơi. |
| 🔗 **Hệ sinh thái Chia sẻ Mã Màu (`GPP-Code`)** | Xuất/nhập cấu hình màu chỉ bằng 1 mã ngắn gọn (giống mã tâm ngắm Valorant, VD: `GPP1-VALPRO-S175-C108-B+02-W00`). Tự bóc tách mã kể cả khi dán cả câu chat Discord + đồng bộ **Kho Preset Cộng Đồng**. |
| 🎯 **Thanh HUD Esports Tùy Biến Toàn Diện** | Tự do chọn **6 vị trí neo** trên màn hình & **bật/tắt độc lập 9 thông số** (*FPS, 1% Low, Frametime, CPU °C/%, GPU °C/%, RAM*). Khung viên thuốc tự co giãn vừa khít và **xuyên chuột 100%** (`WS_EX_TRANSPARENT`). |
| 📊 **Đo FPS Vượt Trần Hz & Nhiệt Độ Không Cần Admin** | Đọc trực tiếp bộ đếm khung hình phần cứng `D3DKMTQueryStatistics` (`hProcess=NULL`) đo chính xác FPS cả trong chế độ *DirectX Independent Flip* (>144–400+ FPS), kết hợp cảm biến GPU `NVML` & CPU `PDH` cùng **Báo cáo tổng kết sau trận đấu**. |
| 📸 **Chụp Màn Hình Đúng Màu Đã Lọc (`True-Filter`)** | Khắc phục lỗi `PrintScreen` ra ảnh nhạt màu gốc: tái tạo chính xác 100% ma trận màu DWM bằng nhân C của Pillow trong `~12ms`, tự lưu `.PNG` và **chép thẳng vào Clipboard** để `Ctrl + V` vào Discord ngay. |
| ⌨️ **Tự Chọn Phím Tắt (`Keybind Recorder`)** | Cho phép bấm gán lại mọi phím tắt toàn cục (`RegisterHotKey`), nạp nóng không cần khởi động lại app, tự cảnh báo nếu trùng phím với NVIDIA ShadowPlay/Discord và khóa bảo vệ không cho gán nhầm phím `WASD` trần. |
| 🌙 **Bảo Vệ Mắt Ban Đêm Thông Minh** | Lọc ánh sáng xanh dịu mắt khi làm việc ngoài màn hình Desktop, **tự động ngắt lọc vàng ngay khi vào Game** để giữ chuẩn màu sắc thi đấu. |
| 🌐 **4 Chủ Đề Gaming + Đa Ngôn Ngữ + Auto-Update** | Chuyển tức thì giữa *Cyber Neon*, *Valorant Tactical*, *Discord Nitro Dark*, *Arctic Light*; hỗ trợ song ngữ **Tiếng Việt / English** và tự động kiểm tra/nâng cấp phiên bản mới từ **GitHub Releases**. |

---

## 🔗 Mã Màu Chuẩn Thi Đấu (Sample `GPP-Codes`)

Copy bất kỳ mã nào dưới đây $\rightarrow$ Mở **Game++** $\rightarrow$ Nhấn **`📥 Dán Mã (Clipboard)`**:

| Tựa Game / Mục đích | Mã Chia Sẻ (`GPP-Code`) | Thông số (`Sat / Con / Bri`) |
| :--- | :--- | :---: |
| **Valorant — Pro Esports Vibrance** | `GPP1-VALPRO-S175-C108-B+02-W00` | `1.75` / `1.08` / `+0.02` |
| **Valorant — Sáng Góc Khuất (Bind / Lotus)** | `GPP1-VALDARK-S170-C112-B+05-W00` | `1.70` / `1.12` / `+0.05` |
| **Valorant — Chống Chói Nắng (Breeze / Abyss)** | `GPP1-VALSUN-S160-C104-B-02-W00` | `1.60` / `1.04` / `-0.02` |
| **Counter-Strike 2 — Max Enemy Visibility** | `GPP1-CS2PRO-S182-C110-B+03-W00` | `1.82` / `1.10` / `+0.03` |
| **PUBG / Battle Royale — Foliage Spotter** | `GPP1-PUBG-S162-C114-B+04-W00` | `1.62` / `1.14` / `+0.04` |
| **AAA Story / Black Myth: Wukong — Cinema** | `GPP1-CINEMA-S130-C112-B-01-W00` | `1.30` / `1.12` / `-0.01` |

---

## 🇬🇧 Overview (English)

**Game++** *(crafted **By NgNamm**)* is an ultra-lightweight Windows desktop display enhancer, click-through hardware HUD, and performance analytics suite built for competitive gamers.

- **Zero FPS Loss & Laptop Optimus Ready:** Uses native OS Desktop Window Manager composition (`Magnification.dll` `MagSetFullscreenColorEffect`) on a dedicated TLS thread — works seamlessly on both desktop GPUs and Optimus laptops where NVIDIA Digital Vibrance is unavailable.
- **100% Anti-Cheat Safe:** Strictly read-only foreground PID inspection (`GetForegroundWindow` + `psutil`) and kernel-thunk display statistics (`D3DKMTQueryStatistics` with `hProcess = NULL`). Zero memory reading, zero graphics API hooks, zero vulnerable kernel drivers.
- **Customizable HUD, Keybind Recorder, Bilingual UI (VI/EN) & Self-Updater:** Tailor every metric and screen corner, share `GPP1-...` color presets on Discord, capture true-filtered screenshots Directly to Clipboard, and stay updated via GitHub Releases.

---

## 🏗️ Kiến Trúc Hệ Thống (System Architecture)

```mermaid
flowchart LR
    UI["Game++ Control Center\n(CustomTkinter · 4 Themes · VI/EN)"]
    HK["Custom Global Hotkeys\n(Win32 RegisterHotKey · Live Reload)"]
    WATCH["Smart Window Watcher\n(400ms Read-Only Foreground PID)"]
    COLOR["DWM 5x5 Color Engine\n(Magnification.dll Dedicated TLS)"]
    TELEM["Hardware & WDDM FPS Engine\n(D3DKMT VidPnSource · NVML · PDH)"]
    HUD["Customizable Click-Through HUD\n(6 Anchors · 9 Dynamic Metrics)"]
    CLOUD["GPP-Code Preset Hub &\nGitHub Releases Auto-Updater"]

    UI --> WATCH
    HK --> WATCH
    HK --> HUD
    WATCH --> COLOR
    TELEM --> HUD
    TELEM --> UI
    CLOUD --> UI
```

---

## 🚀 Cài Đặt & Sử Dụng (Installation & Build)

### Cách 1: Tải bản `.exe` chạy ngay (Khuyên dùng cho người dùng phổ thông)
1. Tải file **`Game++.exe`** mới nhất tại mục [**Releases**](../../releases).
2. Chạy trực tiếp `Game++.exe` (ứng dụng sẽ nằm gọn dưới khay hệ thống góc phải Taskbar và hiện thanh HUD trên màn hình).

### Cách 2: Chạy từ mã nguồn Python (For Developers)
```powershell
git clone https://github.com/NgNam1204/GamePlusPlus.git
cd GamePlusPlus
python -m pip install -r requirements.txt

# Chạy kiểm thử tự động (14/14 Unit & Integration Tests)
python test_smoke.py

# Khởi chạy ẩn cửa sổ Console
pythonw main.py
```

### Đóng gói thành 1 file `Game++.exe` độc lập bằng PyInstaller
```powershell
python -m pip install pyinstaller
python -m PyInstaller --noconfirm --noconsole --onefile --collect-all customtkinter --icon "game_plus_plus.ico" --name "Game++" main.py
```

---

## 🛡️ Cam Kết An Toàn Chống Gian Lận (Anti-Cheat Safety Guarantee)

- **KHÔNG** can thiệp chuột/bàn phím tự động, **KHÔNG** quét pixel mục tiêu.
- **KHÔNG** gọi `OpenProcess` vào tiến trình trò chơi, **KHÔNG** tiêm DLL hay hook DirectX/Vulkan.
- Luôn khôi phục màn hình về ma trận màu đơn vị chuẩn (`Saturation=1.0, Contrast=1.0, Brightness=0.0`) thông qua 4 lớp bảo vệ (`try...finally`, `atexit`, `signal`, `SetConsoleCtrlHandler`) ngay khi đóng ứng dụng.

---

<div align="center">

**⚡ Game++ Pro Gaming Suite** — *Designed & Developed with ❤️ **By NgNamm***

Released under the [MIT License](LICENSE).

</div>
