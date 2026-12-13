"""
publish_github.py
Kịch bản đẩy mã nguồn Game++ v4.0.0 Native C++20 Edition (P0–P3 hoàn chỉnh), cập nhật
GitHub Pages và tùy chọn phát hành bản Release qua GitHub CLI (`gh`).
"""

from __future__ import annotations

import base64
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from typing import List, Optional

GH_BIN = r"C:\Program Files\GitHub CLI\gh.exe"
REPO_NAME = "GamePlusPlus"
RELEASE_TAG = "v4.0.0"

FILES_TO_PUBLISH: List[str] = [
    "README.md",
    "LICENSE",
    ".gitignore",
    "CMakeLists.txt",
    "config.example.json",
    "build_native.bat",
    "build_native.ps1",
    "community_presets.json",
    "game_plus_plus.ico",
    "publish_github.py",
    ".github/workflows/ci.yml",
    ".github/workflows/release.yml",
    "scripts/ed25519_sign.py",
    "scripts/pack_ui_resource.py",
    "ui/settings.html",
    "packaging/winget/NgNam1204.GamePlusPlus.yaml",
    "packaging/winget/NgNam1204.GamePlusPlus.installer.yaml",
    "packaging/winget/NgNam1204.GamePlusPlus.locale.en-US.yaml",
    "packaging/scoop/gameplusplus.json",
    "assets/logo.png",
    "assets/banner.png",
    "docs/.nojekyll",
    "docs/logo.png",
    "docs/index.html",
    "cpp/app_icon.rc",
    "cpp/common.hpp",
    "cpp/security_core.hpp",
    "cpp/color_engine.hpp",
    "cpp/telemetry_engine.hpp",
    "cpp/hud_window.hpp",
    "cpp/features_io.hpp",
    "cpp/ui_html.hpp",
    "cpp/webview2_host.hpp",
    "cpp/settings_webview.hpp",
    "cpp/main.cpp",
    "cpp/WebView2.h",
    "legacy/python/README.md",
    "legacy/python/main.py",
    "legacy/python/color_matrix.py",
    "legacy/python/watcher.py",
    "legacy/python/telemetry.py",
    "legacy/python/hud_overlay.py",
    "legacy/python/screenshot.py",
    "legacy/python/optimizer.py",
    "legacy/python/presets.py",
    "legacy/python/i18n.py",
    "legacy/python/updater.py",
    "legacy/python/tray_ui.py",
    "legacy/python/test_smoke.py",
    "legacy/python/requirements.txt",
    "legacy/python/Game++.spec",
]


def run_gh(args: List[str], input_text: Optional[str] = None) -> subprocess.CompletedProcess[str]:
    if input_text is not None and len(input_text) > 32768:
        with tempfile.NamedTemporaryFile("w", encoding="utf-8", suffix=".json", delete=False) as tf:
            tf.write(input_text)
            tmp_path = Path(tf.name)
        try:
            patched = [str(tmp_path) if a == "-" else a for a in args]
            return subprocess.run([GH_BIN] + patched, capture_output=True, text=True, encoding="utf-8")
        finally:
            tmp_path.unlink(missing_ok=True)

    return subprocess.run(
        [GH_BIN] + args,
        input=input_text,
        capture_output=True,
        text=True,
        encoding="utf-8",
    )


def get_logged_in_user() -> Optional[str]:
    res = run_gh(["api", "user", "--jq", ".login"])
    if res.returncode == 0 and res.stdout.strip():
        return res.stdout.strip()
    return None


def update_repo_metadata(repo_slug: str) -> None:
    desc_payload = json.dumps(
        {
            "description": (
                "⚡ Game++ v4.0 (Native C++20) — Ultra-Lean Zero-FPS-Drop Digital Vibrance (DWM 5x5 / NVAPI / AMD ADLX / Intel IGCL), "
                "GDI+ Click-Through HUD & Crosshair, WDDM/ETW FPS & gamepp:// Deep Links (~2–4MB RAM) | By NgNamm"
            ),
            "homepage": f"https://{repo_slug.split('/')[0].lower()}.github.io/{REPO_NAME}/",
        }
    )
    run_gh(["api", "-X", "PATCH", f"repos/{repo_slug}", "--input", "-"], input_text=desc_payload)

    topics_payload = json.dumps(
        {
            "names": [
                "cpp20",
                "windows",
                "gaming",
                "valorant",
                "cs2",
                "digital-vibrance",
                "nvapi",
                "amd-adlx",
                "intel-igcl",
                "fps-counter",
                "esports",
                "hud",
                "crosshair",
                "webview2",
            ]
        }
    )
    run_gh(
        [
            "api",
            "-X",
            "PUT",
            f"repos/{repo_slug}/topics",
            "-H",
            "Accept: application/vnd.github+json",
            "--input",
            "-",
        ],
        input_text=topics_payload,
    )


def push_all_files_atomic(root: Path, repo_slug: str, commit_msg: str) -> str:
    ref_res = run_gh(["api", f"repos/{repo_slug}/git/ref/heads/main"])
    if ref_res.returncode != 0:
        raise RuntimeError(f"Không đọc được nhánh main: {ref_res.stderr}")
    base_commit_sha = json.loads(ref_res.stdout)["object"]["sha"]

    tree_entries = []
    for rel_path in FILES_TO_PUBLISH:
        file_path = root / rel_path
        if not file_path.exists():
            continue
        raw_bytes = file_path.read_bytes()
        b64_data = base64.b64encode(raw_bytes).decode("ascii")
        blob_payload = json.dumps({"content": b64_data, "encoding": "base64"})
        blob_res = run_gh(
            ["api", "-X", "POST", f"repos/{repo_slug}/git/blobs", "--input", "-"],
            input_text=blob_payload,
        )
        if blob_res.returncode != 0:
            raise RuntimeError(f"Lỗi tải blob {rel_path}: {blob_res.stderr}")
        blob_sha = json.loads(blob_res.stdout)["sha"]
        tree_entries.append(
            {
                "path": rel_path.replace("\\", "/"),
                "mode": "100644",
                "type": "blob",
                "sha": blob_sha,
            }
        )
        print(f"  ✓ Blob: {rel_path} ({len(raw_bytes)} B)")

    # Tạo tree mới sạch sẽ (loại bỏ triệt để file cũ ở root đã dọn vào legacy/python/)
    tree_payload = json.dumps({"tree": tree_entries})
    new_tree_res = run_gh(
        ["api", "-X", "POST", f"repos/{repo_slug}/git/trees", "--input", "-"],
        input_text=tree_payload,
    )
    if new_tree_res.returncode != 0:
        raise RuntimeError(f"Lỗi tạo Git tree: {new_tree_res.stderr}")
    new_tree_sha = json.loads(new_tree_res.stdout)["sha"]

    new_commit_payload = json.dumps(
        {
            "message": commit_msg,
            "tree": new_tree_sha,
            "parents": [base_commit_sha],
        }
    )
    create_commit_res = run_gh(
        ["api", "-X", "POST", f"repos/{repo_slug}/git/commits", "--input", "-"],
        input_text=new_commit_payload,
    )
    if create_commit_res.returncode != 0:
        raise RuntimeError(f"Lỗi tạo commit: {create_commit_res.stderr}")
    new_commit_sha = json.loads(create_commit_res.stdout)["sha"]

    upd_ref_payload = json.dumps({"sha": new_commit_sha, "force": False})
    upd_ref_res = run_gh(
        ["api", "-X", "PATCH", f"repos/{repo_slug}/git/refs/heads/main", "--input", "-"],
        input_text=upd_ref_payload,
    )
    if upd_ref_res.returncode != 0:
        raise RuntimeError(f"Lỗi cập nhật nhánh main: {upd_ref_res.stderr}")
    return new_commit_sha


def publish_release_exe(root: Path, repo_slug: str) -> None:
    exe_file = root / "dist" / "Game++.exe"
    if not exe_file.exists():
        raise RuntimeError("Không tìm thấy dist/Game++.exe để đính kèm vào Release.")

    sha = hashlib.sha256(exe_file.read_bytes()).hexdigest()
    kb = round(exe_file.stat().st_size / 1024.0, 1)
    sums_file = root / "dist" / "SHA256SUMS.txt"
    sums_file.write_text(f"{sha}  Game++.exe", encoding="ascii")

    release_notes = (
        f"## ⚡ Game++ {RELEASE_TAG} — Hardened Native C++20 Edition (*By NgNamm*)\n\n"
        f"- 🪶 **Siêu gọn nhẹ (`{kb} KB`):** Nén UI MSZIP RCDATA, chỉ tốn `~1.8–4.1 MB RAM` & `< 0.1% CPU` khi chơi game.\n"
        f"- 🎨 **Hybrid đa hãng GPU:** DWM 5×5 + NVIDIA NVAPI / AMD ADLX / Intel IGCL + 4 lớp khôi phục màu & `Ctrl+Alt+Shift+R`.\n"
        f"- 🎯 **HUD GDI+ & Static Crosshair**, **WDDM + Pro ETW FPS**, **SIMD AVX2 `<1ms` capture**, **Deep Link `gamepp://`**, **Auto Hz/Power Plan**.\n\n"
        f"### 🔐 Xác minh tính toàn vẹn\n"
        f"- **SHA-256 (`Game++.exe`):** `{sha}`\n"
        f"- **VirusTotal:** https://www.virustotal.com/gui/file/{sha}\n"
    )

    chk_rel = run_gh(["release", "view", RELEASE_TAG, "--repo", repo_slug])
    if chk_rel.returncode == 0:
        up = run_gh(["release", "upload", RELEASE_TAG, str(exe_file), str(sums_file), "--clobber", "--repo", repo_slug])
        if up.returncode != 0:
            raise RuntimeError(f"Lỗi upload asset: {up.stderr}")
    else:
        cr = run_gh(
            [
                "release",
                "create",
                RELEASE_TAG,
                str(exe_file),
                str(sums_file),
                "--repo",
                repo_slug,
                "--title",
                f"⚡ Game++ {RELEASE_TAG} — Hardened Native C++20 Pro Gaming Suite (By NgNamm)",
                "--notes",
                release_notes,
            ]
        )
        if cr.returncode != 0:
            raise RuntimeError(f"Lỗi tạo release: {cr.stderr}")


def main() -> int:
    root = Path(__file__).resolve().parent
    push_only = "--push-only" in sys.argv
    user = get_logged_in_user()
    if not user:
        print("NOT_AUTHENTICATED")
        return 2

    repo_slug = f"{user}/{REPO_NAME}"
    commit_msg = (
        "feat(v4.0): Complete P0-P3 Hardening, Lean C++20 Optimization & Ecosystem Upgrade\n\n"
        "- P0: DLL hijack mitigations, Fail-Closed Ed25519 WinHTTP updater, WebView2 CSP/Zero-XSS/IPC allowlist, PE hardening & CI/CD\n"
        "- P1: Archive legacy Python v3.0, %APPDATA%/Portable config, DWM Sleep/Unlock/HDR/Night Light recovery, PDH thermal sanity filter\n"
        "- P2: Remove iostream/webview.h, MSZIP RCDATA UI compression, AVX2/SSE2 SIMD capture (<1ms @ 1080p), HUD resource reuse & adaptive telemetry\n"
        "- P3: Before-After Split Slider & local image preview web, gamepp:// Deep Link (Same-User SID Named Pipe), SetWinEventHook 0% CPU profiles, AMD ADLX & Intel IGCL, opt-in Pro ETW, Static Crosshair, Auto Hz/Power Plan, WinGet & Scoop manifests"
    )
    print(f"🚀 Syncing repository: https://github.com/{repo_slug}")
    update_repo_metadata(repo_slug)
    sha = push_all_files_atomic(root, repo_slug, commit_msg)
    print(f"✅ Pushed atomic commit to main: {sha}")
    if not push_only:
        publish_release_exe(root, repo_slug)
        print(f"🎉 Published Release {RELEASE_TAG}: https://github.com/{repo_slug}/releases/tag/{RELEASE_TAG}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
