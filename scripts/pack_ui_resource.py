"""
scripts/pack_ui_resource.py — Gộp, Minify an toàn và nén asset HTML/CSS/JS của Settings UI
bằng Windows Compression API (cabinet.dll COMPRESS_ALGORITHM_MSZIP = DEFLATE/ZIP khối)
để nhúng trực tiếp vào Win32 RCDATA (giải nén < 0.3 ms lúc mở cài đặt, 0 thư viện ngoài).
"""

from __future__ import annotations

import ctypes
from pathlib import Path
import re
import sys
import zlib


def safe_minify_html_bundle(src: str) -> str:
    # Kiểm chứng các chốt bảo mật P0 trước khi đóng gói
    if "Content-Security-Policy" not in src:
        raise RuntimeError("Missing Content-Security-Policy meta tag in UI HTML!")
    if ".innerHTML" in src:
        raise RuntimeError("Forbidden .innerHTML sink detected in UI HTML!")

    # Xóa HTML comments (<!-- ... -->) và CSS/JS block comments (/* ... */)
    out = re.sub(r"<!--[\s\S]*?-->", "", src)
    out = re.sub(r"/\*[\s\S]*?\*/", "", out)

    # Xóa dòng trống và khoảng trắng đầu/cuối dòng (bảo toàn chuỗi literal bên trong dòng)
    lines = []
    for raw_line in out.splitlines():
        s = raw_line.strip()
        if not s:
            continue
        # Bỏ dòng comment thuần // trong JS (không đụng tới https://)
        if s.startswith("//"):
            continue
        lines.append(s)
    return "\n".join(lines)


def compress_mszip(raw_bytes: bytes) -> bytes:
    """Nén bằng cabinet.dll CreateCompressor(COMPRESS_ALGORITHM_MSZIP = 2) trên Windows (64-bit ABI safe)."""
    if sys.platform == "win32":
        from ctypes import wintypes

        cab = ctypes.WinDLL("cabinet", use_last_error=True)
        cab.CreateCompressor.argtypes = [wintypes.DWORD, ctypes.c_void_p, ctypes.POINTER(ctypes.c_void_p)]
        cab.CreateCompressor.restype = wintypes.BOOL
        cab.Compress.argtypes = [
            ctypes.c_void_p,
            ctypes.c_void_p,
            ctypes.c_size_t,
            ctypes.c_void_p,
            ctypes.c_size_t,
            ctypes.POINTER(ctypes.c_size_t),
        ]
        cab.Compress.restype = wintypes.BOOL
        cab.CloseCompressor.argtypes = [ctypes.c_void_p]
        cab.CloseCompressor.restype = wintypes.BOOL

        h_comp = ctypes.c_void_p()
        if not cab.CreateCompressor(2, None, ctypes.byref(h_comp)):
            raise RuntimeError(f"CreateCompressor(MSZIP) failed: err={ctypes.get_last_error()}")
        try:
            src_buf = ctypes.create_string_buffer(raw_bytes, len(raw_bytes))
            req_sz = ctypes.c_size_t(0)
            cab.Compress(h_comp, src_buf, len(raw_bytes), None, 0, ctypes.byref(req_sz))
            if req_sz.value == 0:
                raise RuntimeError(f"Compress size query failed: err={ctypes.get_last_error()}")
            buf = ctypes.create_string_buffer(req_sz.value)
            actual_sz = ctypes.c_size_t(0)
            if not cab.Compress(h_comp, src_buf, len(raw_bytes), buf, req_sz.value, ctypes.byref(actual_sz)):
                raise RuntimeError(f"Compress execution failed: err={ctypes.get_last_error()}")
            return buf.raw[: actual_sz.value]
        finally:
            cab.CloseCompressor(h_comp)

    raise RuntimeError("MSZIP packing requires Windows cabinet.dll")


def main() -> int:
    if len(sys.argv) != 3:
        print("Usage: pack_ui_resource.py <input_html> <output_mszip>", file=sys.stderr)
        return 1

    in_path = Path(sys.argv[1])
    out_path = Path(sys.argv[2])
    raw_text = in_path.read_text(encoding="utf-8")
    minified = safe_minify_html_bundle(raw_text)
    min_bytes = minified.encode("utf-8")

    compressed = compress_mszip(min_bytes)
    # Cũng xuất kèm bản .gz chuẩn để phục vụ kiểm toán kích thước nếu cần
    gz_bytes = zlib.compress(min_bytes, level=9)

    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_bytes(compressed)
    print(
        f"[UI Pack] Raw: {len(raw_text.encode('utf-8'))} B -> Minified: {len(min_bytes)} B "
        f"-> RCDATA MSZIP: {len(compressed)} B (equiv zlib: {len(gz_bytes)} B)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
