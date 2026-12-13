"""
updater.py
Hệ thống Tự động Kiểm tra & Nâng cấp Phiên bản mới (Auto-Updater) qua GitHub Releases API cho Game++ (By NgNamm):
- So sánh phiên bản Semantic Versioning (ví dụ v3.0.0 -> v3.1.0).
- Tải file Game++.exe từ tài sản phát hành (Release Asset) trên GitHub HTTPS chính thức,
  kiểm tra chữ ký header thực thi 'MZ' an toàn trước khi tráo đổi.
- Hỗ trợ tự thay thế file .exe đang chạy thông qua kịch bản cập nhật nền nhẹ nhàng rồi tự khởi động lại.
"""

from __future__ import annotations

from dataclasses import dataclass
import json
import logging
import os
from pathlib import Path
import re
import subprocess
import sys
from typing import Callable, Optional, Tuple
from urllib.parse import urlparse
import urllib.request
import webbrowser

logger = logging.getLogger(__name__)

APP_VERSION = "3.0.0"
DEFAULT_GITHUB_REPO = "NgNam1204/GamePlusPlus"

_TRUSTED_UPDATE_HOSTS = {
    "github.com",
    "objects.githubusercontent.com",
    "release-assets.githubusercontent.com",
    "codeload.github.com",
}


@dataclass
class UpdateCheckResult:
    checked_ok: bool
    has_update: bool
    current_version: str
    latest_version: str
    release_url: str = ""
    download_url: str = ""
    release_notes: str = ""
    error_message: str = ""


def parse_semver(ver_str: str) -> Tuple[int, int, int]:
    """Chuyển đổi chuỗi phiên bản 'v3.1.2' -> (3, 1, 2)."""
    nums = re.findall(r"\d+", ver_str or "")
    parts = [int(x) for x in nums[:3]]
    while len(parts) < 3:
        parts.append(0)
    return (parts[0], parts[1], parts[2])


def is_newer_version(latest_str: str, current_str: str = APP_VERSION) -> bool:
    return parse_semver(latest_str) > parse_semver(current_str)


def is_trusted_github_url(url: str) -> bool:
    try:
        parsed = urlparse(url)
        if parsed.scheme.lower() != "https":
            return False
        host = (parsed.hostname or "").lower()
        return host in _TRUSTED_UPDATE_HOSTS or host.endswith(".githubusercontent.com")
    except Exception:
        return False


def check_github_update(
    repo_slug: str = DEFAULT_GITHUB_REPO,
    current_version: str = APP_VERSION,
    timeout: float = 5.0,
) -> UpdateCheckResult:
    """Truy vấn GitHub Releases API để kiểm tra phiên bản phát hành mới nhất."""
    slug = (repo_slug or DEFAULT_GITHUB_REPO).strip().strip("/")
    if "/" not in slug:
        return UpdateCheckResult(
            checked_ok=False,
            has_update=False,
            current_version=current_version,
            latest_version=current_version,
            error_message="Cấu hình tên kho GitHub chưa hợp lệ.",
        )

    api_url = f"https://api.github.com/repos/{slug}/releases/latest"
    req = urllib.request.Request(
        api_url,
        headers={
            "Accept": "application/vnd.github+json",
            "User-Agent": f"GamePlusPlus-Updater/{current_version}",
        },
    )
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            data = json.loads(resp.read().decode("utf-8"))

        tag_name = str(data.get("tag_name", "")).lstrip("vV").strip() or current_version
        html_url = str(data.get("html_url", f"https://github.com/{slug}/releases"))
        body = str(data.get("body", "")).strip()

        exe_asset_url = ""
        for asset in data.get("assets", []) or []:
            if not isinstance(asset, dict):
                continue
            name = str(asset.get("name", "")).lower()
            dl_url = str(asset.get("browser_download_url", ""))
            if name.endswith(".exe") and is_trusted_github_url(dl_url):
                exe_asset_url = dl_url
                break

        newer = is_newer_version(tag_name, current_version)
        return UpdateCheckResult(
            checked_ok=True,
            has_update=newer,
            current_version=current_version,
            latest_version=tag_name,
            release_url=html_url,
            download_url=exe_asset_url,
            release_notes=body[:400],
        )
    except urllib.error.HTTPError as exc:
        if exc.code == 404:
            return UpdateCheckResult(
                checked_ok=True,
                has_update=False,
                current_version=current_version,
                latest_version=current_version,
                release_url=f"https://github.com/{slug}/releases",
            )
        if exc.code in (403, 429):
            # Dự phòng khi người dùng bật Cloudflare WARP / VPN bị giới hạn IP trên api.github.com:
            # Đọc trực tiếp URL chuyển hướng (302 Location) từ trang releases/latest (không giới hạn rate-limit)
            try:
                web_url = f"https://github.com/{slug}/releases/latest"
                wreq = urllib.request.Request(
                    web_url,
                    headers={"User-Agent": f"GamePlusPlus-Updater/{current_version}"},
                )
                with urllib.request.urlopen(wreq, timeout=timeout) as wresp:
                    final_url = wresp.geturl()
                if "/releases/tag/" in final_url:
                    raw_tag = final_url.rsplit("/releases/tag/", 1)[-1].split("?")[0].strip("/")
                    clean_ver = raw_tag.lstrip("vV") or current_version
                    dl_url = f"https://github.com/{slug}/releases/download/{raw_tag}/Game%2B%2B.exe"
                    return UpdateCheckResult(
                        checked_ok=True,
                        has_update=is_newer_version(clean_ver, current_version),
                        current_version=current_version,
                        latest_version=clean_ver,
                        release_url=final_url,
                        download_url=dl_url,
                    )
            except Exception:
                pass
        return UpdateCheckResult(
            checked_ok=False,
            has_update=False,
            current_version=current_version,
            latest_version=current_version,
            error_message=f"HTTP {exc.code}",
        )
    except Exception as exc:
        return UpdateCheckResult(
            checked_ok=False,
            has_update=False,
            current_version=current_version,
            latest_version=current_version,
            error_message=str(exc),
        )


def perform_self_update(
    update_info: UpdateCheckResult,
    on_progress: Optional[Callable[[int], None]] = None,
) -> Tuple[bool, str, bool]:
    """
    Thực hiện tải và cập nhật phiên bản mới:
    - Trả về (success, message, should_exit_for_swap).
    - Nếu đang chạy bản đóng gói .exe và có asset .exe trên GitHub Release:
      Tải về file tạm, xác thực chữ ký PE 'MZ', tạo script tráo đổi nguyên tử sau khi app đóng.
    - Nếu chạy bằng mã nguồn Python hoặc không đính kèm .exe: mở trang GitHub Release trên trình duyệt.
    """
    if not getattr(sys, "frozen", False) or not update_info.download_url:
        target_url = update_info.release_url or update_info.download_url
        if target_url and target_url.startswith("https://"):
            webbrowser.open(target_url)
            return (True, "Đã mở trang tải phiên bản mới trên GitHub!", False)
        return (False, "Không tìm thấy đường dẫn tải hợp lệ.", False)

    if not is_trusted_github_url(update_info.download_url):
        return (False, "Từ chối cập nhật từ tên miền không thuộc GitHub HTTPS.", False)

    current_exe = Path(sys.executable).resolve()
    staged_exe = current_exe.with_suffix(".exe.new")
    updater_cmd = current_exe.parent / "_update_gameplusplus.cmd"

    try:
        req = urllib.request.Request(
            update_info.download_url,
            headers={"User-Agent": f"GamePlusPlus-Updater/{APP_VERSION}"},
        )
        with urllib.request.urlopen(req, timeout=30.0) as resp:
            total = int(resp.headers.get("Content-Length", "0") or 0)
            downloaded = 0
            chunks = []
            while True:
                buf = resp.read(65536)
                if not buf:
                    break
                chunks.append(buf)
                downloaded += len(buf)
                if total > 0 and on_progress is not None:
                    on_progress(min(99, int(downloaded * 100 / total)))

        binary = b"".join(chunks)
        # Xác thực header thực thi Windows PE ('MZ') và dung lượng tối thiểu (> 1MB)
        if len(binary) < 1_000_000 or binary[:2] != b"MZ":
            return (False, "File tải về không phải gói thực thi hợp lệ.", False)

        staged_exe.write_bytes(binary)
        if on_progress is not None:
            on_progress(100)

        # Tạo kịch bản batch chờ tiến trình hiện tại đóng & trả màu gốc xong rồi tráo file .exe và mở lại
        pid = os.getpid()
        script_content = (
            "@echo off\r\n"
            "chcp 65001 >nul\r\n"
            f":waitloop\r\n"
            f'tasklist /FI "PID eq {pid}" 2>nul | find "{pid}" >nul\r\n'
            "if not errorlevel 1 (\r\n"
            "    timeout /t 1 /nobreak >nul\r\n"
            "    goto waitloop\r\n"
            ")\r\n"
            f'move /Y "{staged_exe}" "{current_exe}" >nul\r\n'
            f'start "" "{current_exe}"\r\n'
            'del "%~f0"\r\n'
        )
        updater_cmd.write_text(script_content, encoding="utf-8")

        subprocess.Popen(
            ["cmd.exe", "/c", str(updater_cmd)],
            creationflags=subprocess.CREATE_NO_WINDOW,
            close_fds=True,
        )
        return (True, "Đã tải xong! Đang khởi động lại lên phiên bản mới...", True)
    except Exception as exc:
        logger.error("Lỗi khi tự động cập nhật: %s", exc)
        try:
            if staged_exe.exists():
                staged_exe.unlink()
        except Exception:
            pass
        return (False, f"Cập nhật thất bại: {exc}", False)
