<div align="center">

<img src="assets/banner.png" alt="Game++ Pro Gaming Suite Banner" width="100%" />

<br />

# ⚡ Game++ v4.0 — Native C++20 Pro Gaming Display, HUD & Telemetry Suite

**1.56 MB Standalone C++20 Binary • ~2–4 MB In-Game RAM • Hybrid DWM 5×5 & NVAPI Color Engine • GDI+ Click-Through HUD • WDDM Kernel Uncapped FPS**

*Designed & Crafted **By NgNamm***

[![Platform](https://img.shields.io/badge/Platform-Windows%2010%20%7C%2011%20(x64)-00D4FF?style=for-the-badge&logo=windows&logoColor=white)](#)
[![Core](https://img.shields.io/badge/Core-Native%20C%2B%2B20%20(1.56%20MB)-00599C?style=for-the-badge&logo=cplusplus&logoColor=white)](#)
[![RAM](https://img.shields.io/badge/In--Game%20RAM-~2--4%20MB-10B981?style=for-the-badge)](#)
[![Anti-Cheat](https://img.shields.io/badge/Anti--Cheat-100%25%20Safe%20(Vanguard%20%2F%20FACEIT%20%2F%20VAC)-FF4655?style=for-the-badge)](#)
[![License](https://img.shields.io/badge/License-MIT-6366F1?style=for-the-badge)](LICENSE)

[**🌐 Trang Chủ Website (Live Demo & Tải Nhanh)**](https://ngnam1204.github.io/GamePlusPlus/) • [**🇻🇳 Giới Thiệu (Tiếng Việt)**](#-giới-thiệu-tiếng-việt) • [**🇬🇧 Overview (English)**](#-overview-english) • [**📥 Tải Bản `Game++.exe` v4.0.0**](../../releases/latest) • [**🔗 Mã Màu Mẫu (`GPP-Code`)**](#-mã-màu-chuẩn-thi-đấu-sample-gpp-codes)

</div>

---

## 🇻🇳 Giới Thiệu (Tiếng Việt)

**Game++ v4.0.0 (Native C++20 Edition)** *(phát triển bởi **NgNamm**)* là bước lột xác toàn diện từ nguyên mẫu Python sang **kiến trúc C++20 gốc siêu nhẹ**:
- **Dung lượng độc lập chỉ `1.56 MB`** (nhỏ hơn **92%** so với bản v3.0 `19.2 MB`), chạy ngay lập tức không cần cài đặt bất kỳ thư viện phụ trợ nào.
- **Chỉ tốn `~1.8 – 4.1 MB RAM` khi chiến Game:** Giao diện bảng điều khiển sử dụng cơ chế **On-Demand Lifecycle** — chỉ khởi tạo khi bạn mở cài đặt và **tự động hủy toàn bộ tiến trình giao diện (`0` tiến trình phụ) + giải phóng bộ nhớ đệm ngay khi bấm đóng (`X`) xuống khay hệ thống**.
- **Hệ thống giao diện đồng bộ tương phản cao (`Obsidian Pro Dark` & `Daylight Studio Light`):** Đồng bộ màu thanh tiêu đề gốc Windows 11 (`DWM Immersive Theme`) và chuẩn hóa độ tương phản chữ WCAG AAA ở cả chế độ Sáng lẫn Tối — dịu mắt, rõ nét tuyệt đối trên mọi màn hình.

### ✨ Đột Phá Công Nghệ Ở Phiên Bản v4.0.0

| Hạng mục | Công nghệ C++20 Native trong Game++ v4.0 |
| :--- | :--- |
| 🎨 **Lõi màu Hybrid: DWM 5×5 + NVAPI** | Mặc định dùng **DWM 5×5 GPU Color Matrix** (`Magnification.dll` trên luồng TLS chuyên biệt — tương thích 100% Laptop Gaming Optimus xuất hình qua iGPU Intel/AMD lẫn mọi card đồ họa), đồng thời tích hợp **NVAPI Hardware Digital Vibrance** (`nvapi64.dll`) tùy chọn cho PC cắm màn hình trực tiếp vào card rời NVIDIA. |
| 🖥️ **Thanh HUD GDI+ Per-Pixel Alpha** | Vẽ trực tiếp bằng Win32 `UpdateLayeredWindow` (`ULW_ALPHA`) khử răng cưa mượt tuyệt đối (loại bỏ hoàn toàn viền răng cưa color-key cũ), **xuyên chuột 100%** (`WS_EX_TRANSPARENT`), 6 góc neo & 9 chỉ số độc lập, tốn `0.00% CPU` khi khung hình ổn định. |
| 📊 **Đo FPS Phần Cứng WDDM Kernel** | Truy vấn trực tiếp `D3DKMTQueryStatistics` (`VIDPNSOURCE`, `hProcess = NULL`) không cần quyền Admin — đo chuẩn FPS thực tế vượt trần tần số quét (`144–500+ FPS`) cả trong chế độ *DirectX Independent Flip*, kèm `1% Low`, `Frametime`, GPU `NVML` và nhiệt độ CPU `PDH`. |
| 📸 **Chụp Ảnh Chuẩn Màu `< 2ms`** | Bộ biến đổi điểm ảnh cố định C++20 (`10-bit Fixed-Point`) nhân trực tiếp ma trận màu 5×5 đang bật lên toàn bộ khung hình Full HD chỉ trong **`< 2 mili-giây`**, xuất file `.PNG` kèm Watermark tinh tế và chép thẳng `CF_DIB` vào Clipboard để `Ctrl + V` lên Discord ngay. |
| 🔗 **Kho Preset & Mã `GPP-Code`** | Chia sẻ cấu hình màu qua chuỗi mã gọn nhẹ (VD: `GPP1-VALPRO-S175-C108-B+02-W00`), tích hợp sẵn 8 Preset chuẩn Esports/AAA và đồng bộ đám mây qua `WinHTTP`. |
| ⌨️ **Phím Tắt Động & Tự Cập Nhật** | Bộ thu phím trực tiếp (`RegisterHotKey` — không hook bàn phím cấp thấp), khóa bảo vệ phím `WASD`, chuẩn chuột `1:1 Raw Esports` và tự cập nhật 1 chạm từ GitHub Releases. |

---

## 🔗 Mã Màu Chuẩn Thi Đấu (Sample `GPP-Codes`)

Sao chép bất kỳ mã nào dưới đây $\rightarrow$ Mở **Game++** $\rightarrow$ Dán vào ô **GPP-Code** và nhấn **`✨ Áp dụng mã`**:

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

**Game++ v4.0.0 (Native C++20 Edition)** *(crafted **By NgNamm**)* is an ultra-lean Windows display enhancer, per-pixel alpha GDI+ hardware HUD, and WDDM kernel FPS telemetry suite built for competitive gamers.

- **Ultra-Lean Native Footprint:** `1.56 MB` standalone 64-bit C++20 executable consuming just **`~1.8–4.1 MB` RAM** in-game thanks to its On-Demand WebView2 Settings architecture (destroys UI controller & trims working set automatically when closed to System Tray).
- **Hybrid Color Engine (`DWM 5×5` + `NVAPI`):** Works universally on Intel/AMD Optimus Gaming Laptops via OS-level `Magnification.dll` 5×5 GPU matrices while also supporting direct hardware Digital Vibrance via `nvapi64.dll` on desktop NVIDIA GPUs.
- **Unified High-Contrast UI (`Obsidian Pro Dark` & `Daylight Studio Light`):** WCAG AAA readability in both Dark and Light modes, seamlessly synchronized with native Windows 11 DWM titlebar theming.
- **100% Anti-Cheat Safe:** Read-only window metadata (`PROCESS_QUERY_LIMITED_INFORMATION`) and kernel-thunk display statistics (`D3DKMTQueryStatistics` with `hProcess = NULL`). Zero memory reading, zero DirectX/Vulkan hooks, zero kernel drivers (`WinRing0`).

---

## 🏗️ Kiến Trúc Hệ Thống v4.0 (Native C++20 Architecture)

```mermaid
flowchart LR
    TRAY["Win32 System Tray Host\n(~1.8 MB Cold Footprint)"]
    UI["On-Demand Settings UI\n(WebView2 · Dark/Light · VI/EN)"]
    HK["Dynamic Hotkey Thread\n(Win32 RegisterHotKey)"]
    COLOR["Hybrid Color Engine\n(DWM 5x5 TLS + NVAPI DVC)"]
    TELEM["WDDM & Sensor Engine\n(D3DKMT · NVML · PDH)"]
    HUD["GDI+ Per-Pixel Alpha HUD\n(UpdateLayeredWindow · Click-Through)"]
    IO["<2ms Fixed-Point PNG Capture &\nWinHTTP GitHub Auto-Updater"]

    TRAY -->|Open / Destroy on Close| UI
    UI --> COLOR
    HK --> TRAY
    TELEM --> TRAY
    TELEM --> HUD
    TRAY --> COLOR
    IO --> TRAY
```

---

## 🚀 Cài Đặt & Biên Dịch (Installation & Native Build)

### Cách 1: Tải bản `Game++.exe` chạy ngay (Khuyên dùng)
1. Tải trực tiếp **`Game++.exe`** (`1.56 MB`) mới nhất tại mục [**Releases**](../../releases/latest).
2. Mở chạy ngay trên Windows 10/11 (x64). Khi đóng cửa sổ cài đặt (`X`), ứng dụng tự thu gọn xuống Khay hệ thống (System Tray) góc phải Taskbar và giải phóng hoàn toàn RAM giao diện.

### Cách 2: Tự biên dịch từ mã nguồn C++20 (`cpp/`)
Yêu cầu trình biên dịch **MinGW-w64 GCC 13+ (x86_64 UCRT/POSIX)**:
```powershell
git clone https://github.com/NgNam1204/GamePlusPlus.git
cd GamePlusPlus

# Biên dịch thành 1 file dist\Game++.exe độc lập (~1.56 MB):
.\build_native.bat

# Chạy kiểm thử tự động các mô-đun lõi C++20:
.\dist\Game++.exe --self-test
```

---

## 🛡️ Cam Kết An Toàn Chống Gian Lận (Anti-Cheat Safety Guarantee)

- **KHÔNG** can thiệp chuột/bàn phím tự động, **KHÔNG** quét pixel mục tiêu.
- **KHÔNG** đọc/ghi bộ nhớ tiến trình trò chơi, **KHÔNG** tiêm DLL hay hook DirectX/OpenGL/Vulkan, **KHÔNG** dùng `WH_KEYBOARD_LL` hay `WinRing0.sys`.
- Luôn khôi phục màn hình về ma trận màu gốc chuẩn (`Identity 1.0`) qua **4 lớp bảo vệ** (`WM_QUERYENDSESSION`, `WM_DESTROY`, `SetConsoleCtrlHandler`, `atexit`) ngay khi thoát ứng dụng hoặc tắt máy.

---

<div align="center">

**⚡ Game++ v4.0 Native Pro Gaming Suite** — *Designed & Developed with ❤️ **By NgNamm***

Released under the [MIT License](LICENSE).

</div>
