<div align="center">

<img src="assets/banner.png" alt="Game++ Pro Gaming Suite Banner" width="100%" />

<br />

# ⚡ Game++ v4.0 — Native C++20 Pro Gaming Display, HUD & Telemetry Suite

**469 KB Standalone C++20 Binary • ~2–4 MB In-Game RAM • Hybrid DWM 5×5 + NVAPI/ADLX/IGCL • GDI+ HUD & Crosshair • WDDM/ETW FPS • Deep Link `gamepp://`**

*Designed & Crafted **By NgNamm***

[![Platform](https://img.shields.io/badge/Platform-Windows%2010%20%7C%2011%20(x64)-00D4FF?style=for-the-badge&logo=windows&logoColor=white)](#)
[![Core](https://img.shields.io/badge/Core-Native%20C%2B%2B20%20(469%20KB)-00599C?style=for-the-badge&logo=cplusplus&logoColor=white)](#)
[![RAM](https://img.shields.io/badge/In--Game%20RAM-~2--4%20MB-10B981?style=for-the-badge)](#)
[![Anti-Cheat](https://img.shields.io/badge/Anti--Cheat-100%25%20Safe%20(Vanguard%20%2F%20FACEIT%20%2F%20VAC)-FF4655?style=for-the-badge)](#)
[![License](https://img.shields.io/badge/License-MIT-6366F1?style=for-the-badge)](LICENSE)

[**🌐 Trang Chủ Website (Live Demo & Tải Nhanh)**](https://ngnam1204.github.io/GamePlusPlus/) • [**🇻🇳 Giới Thiệu (Tiếng Việt)**](#-giới-thiệu-tiếng-việt) • [**🇬🇧 Overview (English)**](#-overview-english) • [**📥 Tải Bản `Game++.exe` v4.0.0**](../../releases/latest) • [**🔗 Mã Màu Mẫu (`GPP-Code`)**](#-mã-màu-chuẩn-thi-đấu-sample-gpp-codes)

</div>

---

## 🇻🇳 Giới Thiệu (Tiếng Việt)

**Game++ v4.0.0 (Native C++20 Edition)** *(phát triển bởi **NgNamm**)* là bước lột xác toàn diện từ nguyên mẫu Python sang **kiến trúc C++20 gốc siêu nhẹ**:
- **Dung lượng độc lập chỉ `469 KB` (bản phát hành chính thức MSVC x64 / `663.5 KB` bản tự build MinGW static):** Giảm **70%** so với bản v4.0 đầu tiên (`1.56 MB`), nén giao diện bằng `cabinet.dll` MSZIP, không dùng UPX và kèm chứng thực **SLSA Build Provenance**.
- **Chỉ tốn `~1.8 – 4.1 MB RAM` & `< 0.1% CPU` khi chiến Game:** Giao diện bảng điều khiển sử dụng cơ chế **On-Demand Lifecycle** (`Microsoft::WRL::ComPtr` WebView2) và chuyển đổi hồ sơ game thuần sự kiện qua `SetWinEventHook` (`0% CPU` polling).
- **Hệ thống giao diện đồng bộ tương phản cao (`Obsidian Pro Dark` & `Daylight Studio Light`):** Đồng bộ màu thanh tiêu đề gốc Windows 11 (`DWM Immersive Theme`) và chuẩn hóa độ tương phản chữ WCAG AAA ở cả chế độ Sáng lẫn Tối — dịu mắt, rõ nét tuyệt đối trên mọi màn hình.

### ✨ Đột Phá Công Nghệ Ở Phiên Bản v4.0.0

| Hạng mục | Công nghệ C++20 Native trong Game++ v4.0 |
| :--- | :--- |
| 🎨 **Lõi màu Hybrid đa hãng GPU** | Mặc định dùng **DWM 5×5 GPU Color Matrix** (`Magnification.dll` trên luồng TLS chuyên biệt — tương thích 100% Laptop Gaming Optimus), đồng thời tích hợp **NVIDIA NVAPI** (`nvapi64.dll`), **AMD ADLX** (`amdadlx64.dll`) và **Intel IGCL** (`ControlLib.dll`) qua interface trừu tượng `IHardwareColorBackend`. |
| 🖥️ **HUD GDI+ & Tâm Ngắm Tĩnh (Crosshair)** | Vẽ trực tiếp bằng Win32 `UpdateLayeredWindow` (`ULW_ALPHA`), tái sử dụng toàn bộ tài nguyên GDI+ với dirty-check chặt (`0` syscall khi tĩnh), **xuyên chuột 100%**, 6 góc neo, 9 chỉ số & **Static Crosshair 64×64** tùy biến (`0% CPU`). |
| 📊 **WDDM Kernel + Tùy chọn Pro ETW FPS** | Truy vấn `D3DKMTQueryStatistics` (`VIDPNSOURCE`, `hProcess = NULL`) không cần Admin, kèm tùy chọn **Pro Telemetry (ETW `Microsoft-Windows-DxgKrnl`)** đo chính xác `1% Low` & `Frametime` riêng theo từng tiến trình game (tự fallback về WDDM nếu thiếu quyền). |
| 📸 **Chụp Ảnh SIMD AVX2 (`0.88 ms` @ 1080p)** | Vector hóa phép nhân ma trận 5×5 fixed-point bằng **AVX2 / SSE2** với runtime `CPUID`/`XGETBV` fallback (nhanh hơn **7.4×**), lưu PNG gốc GDI+ và chép thẳng `CF_DIB` vào Clipboard. |
| 🔗 **Deep Link `gamepp://` & Mã `GPP-Code`** | Bấm 1 nút trên Website để áp thẳng mã màu vào Game++ đang chạy qua URI `HKCU\Software\Classes\gamepp` + **Named Pipe khóa theo User SID** (không cần Admin), hỗ trợ chia sẻ qua URL `?code=GPP1-...`. |
| ⚙️ **Tự Động Hóa & Bảo Mật Chuỗi Cung Ứng** | Tùy chọn tự tăng **tần số quét (Hz)** & **High Performance Power Plan** khi vào game (tự khôi phục khi thoát), chống DLL Hijacking (`LOAD_LIBRARY_SEARCH_SYSTEM32`), xác thực cập nhật **Ed25519** (Fail-Closed) + phím khẩn cấp `Ctrl+Alt+Shift+R`. |

---

## 🔗 Mã Màu Chuẩn Thi Đấu (Sample `GPP-Codes`)

Sao chép bất kỳ mã nào dưới đây $\rightarrow$ Mở **Game++** $\rightarrow$ Dán vào ô **GPP-Code** và nhấn **`✨ Áp dụng mã`**:

| Tựa Game / Mục đích | Mã Chia Sẻ (`GPP-Code`) | Thông số (`Sat / Con / Bri / Warm`) |
| :--- | :--- | :---: |
| **Valorant — Pro Esports Vibrance** | `GPP1-VALPRO-S175-C108-B+02-W00` | `1.75` / `1.08` / `+0.02` / `0.00` |
| **Valorant — Sáng Góc Khuất (Bind / Lotus)** | `GPP1-VALDARK-S170-C112-B+05-W00` | `1.70` / `1.12` / `+0.05` / `0.00` |
| **Valorant — Chống Chói Nắng (Breeze / Abyss)** | `GPP1-VALSUN-S160-C104-B-02-W00` | `1.60` / `1.04` / `-0.02` / `0.00` |
| **Counter-Strike 2 — Max Enemy Visibility** | `GPP1-CS2PRO-S182-C110-B+03-W00` | `1.82` / `1.10` / `+0.03` / `0.00` |
| **PUBG / Battle Royale — Foliage Spotter** | `GPP1-PUBG-S162-C114-B+04-W00` | `1.62` / `1.14` / `+0.04` / `0.00` |
| **Apex Legends — High-Speed Tracking** | `GPP1-APEX-S168-C107-B+02-W00` | `1.68` / `1.07` / `+0.02` / `0.00` |
| **AAA Story / Black Myth: Wukong — Cinema** | `GPP1-CINEMA-S130-C112-B-01-W00` | `1.30` / `1.12` / `-0.01` / `0.00` |
| **Đọc Tài Liệu / Ban Đêm — Dịu Mắt Chống Mỏi** | `GPP1-NIGHT-S100-C096-B-02-W42` | `1.00` / `0.96` / `-0.02` / `0.42` |

---

## 🇬🇧 Overview (English)

**Game++ v4.0.0 (Native C++20 Edition)** *(crafted **By NgNamm**)* is an ultra-lean Windows display enhancer, per-pixel alpha GDI+ hardware HUD, and WDDM kernel FPS telemetry suite built for competitive gamers.

- **Ultra-Lean Native Footprint:** `469 KB` official MSVC x64 standalone C++20 executable (`663.5 KB` local MinGW static) consuming just **`~1.8–4.1 MB` RAM** and **`< 0.1% CPU`** in-game thanks to its On-Demand WebView2 Settings architecture and event-driven `SetWinEventHook` profile switcher.
- **Multi-Vendor Hybrid Color Engine (`DWM 5×5` + `NVAPI` / `AMD ADLX` / `Intel IGCL`):** Works universally on Optimus Gaming Laptops via OS-level `Magnification.dll` 5×5 GPU matrices while also supporting direct hardware color backends on NVIDIA, AMD, and Intel GPUs.
- **Closed-Loop Ecosystem & Pro Micro-Utilities:** Interactive web simulator with Before/After split slider, local custom image preview, `gamepp://apply/<GPP-Code>` deep links (Same-User SID Named Pipe IPC), Static Crosshair overlay, optional Pro ETW FPS telemetry, and opt-in Auto Hz / Power Plan switching.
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

### Cách 1: Tải bản `Game++.exe` hoặc cài qua WinGet / Scoop (Khuyên dùng)
1. Tải trực tiếp **`Game++.exe`** mới nhất kèm mã `SHA256SUMS.txt` tại mục [**Releases**](../../releases/latest).
2. Hoặc cài nhanh bằng Package Manager (manifest nằm trong thư mục `packaging/`):
```powershell
# WinGet (sau khi manifest được duyệt vào winget-pkgs):
winget install NgNam1204.GamePlusPlus

# Scoop (chạy trực tiếp từ manifest của repo):
scoop install https://raw.githubusercontent.com/NgNam1204/GamePlusPlus/main/packaging/scoop/gameplusplus.json
```

### Cách 2: Tự biên dịch từ mã nguồn C++20 (`CMakeLists.txt` — MSVC / Clang-CL / MinGW-w64)
```powershell
git clone https://github.com/NgNam1204/GamePlusPlus.git
cd GamePlusPlus

# Biên dịch thành 1 file dist\Game++.exe độc lập + tự chạy kiểm thử:
.\build_native.bat

# Chạy kiểm thử bảo mật & lõi tự động:
.\dist\Game++.exe --self-test --ci
```

---

## 📌 Lưu Ý Kỹ Thuật Minh Bạch & Cơ Chế Lưu Cấu Hình (Technical Notes)

1. **Chế độ hiển thị HUD (`Borderless` & `DXGI Flip Model` vs `FSE`):**
   - Thanh HUD GDI+ `UpdateLayeredWindow` hiển thị mượt trên chế độ **Borderless Windowed (Cửa sổ không viền)** và **DXGI Flip Model / Fullscreen Optimizations** (mặc định của *Valorant, CS2, Apex* trên Windows 10/11).
   - Do thiết kế **tuyệt đối không hook DirectX/OpenGL/Vulkan** để đảm bảo an toàn 100% với Anti-Cheat, thanh HUD sẽ không vẽ đè lên các tựa game ép chạy ở chế độ *Fullscreen Exclusive (FSE)* truyền thống cũ (trong khi bộ lọc màu DWM/NVAPI vẫn hoạt động bình thường).
2. **Độ chính xác bộ đếm FPS `D3DKMTQueryStatistics (VIDPNSOURCE)`:**
   - Để không mở handle vào tiến trình trò chơi (`hProcess = NULL`), Game++ đo tốc độ lật khung hình ở cấp nguồn xuất màn hình (`VIDPNSOURCE`), tiêu thụ **`< 0.1% CPU`**.
   - Các chỉ số `1% Low` và `Frametime` có thể dao động nhẹ nếu có trình duyệt/ứng dụng nền đang phát video trên cùng màn hình hoặc khi bật *VRR / G-Sync / FreeSync*.
3. **Tự phục hồi màu sắc & Phát hiện xung đột môi trường:**
   - Tự động khởi tạo lại `Magnification.dll` khi đổi độ phân giải/tần số quét (`WM_DISPLAYCHANGE`), máy thức dậy từ chế độ Sleep (`WM_POWERBROADCAST`) hoặc mở khóa màn hình `Win + L` (`WTS_SESSION_UNLOCK`).
   - Tự động cảnh báo trên giao diện nếu phát hiện **Windows HDR** hoặc **Windows Night Light** đang bật gây chồng chéo màu sắc, đồng thời tự động lọc bỏ các cảm biến nhiệt độ CPU `PDH` ảo/đứng yên (như hằng số ACPI `27.8°C`).
4. **Vị trí lưu cấu hình (`%APPDATA%` & `Portable Mode`):**
   - **Mặc định:** Cấu hình cá nhân được lưu sạch sẽ tại `%APPDATA%\GamePlusPlus\config.json` (tệp mẫu tham khảo tại `config.example.json`).
   - **Chế độ Portable (USB / Thư mục di động):** Chỉ cần tạo một tệp rỗng tên `portable.flag` (hoặc đặt sẵn `config.json`) ngay cạnh `Game++.exe`, ứng dụng sẽ tự động chuyển sang đọc/ghi trực tiếp tại thư mục chứa `.exe`.
   - Mã nguồn nguyên mẫu Python bản cũ (`v3.0.0`) được lưu trữ riêng tại thư mục `legacy/python/`.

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
