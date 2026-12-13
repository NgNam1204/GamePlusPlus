"""
scripts/ed25519_sign.py — Công cụ tạo cặp khóa và ký Ed25519 trên mã băm SHA-256 cho Game++ Release.
Yêu cầu: pip install cryptography

Cách dùng:
  1. Tạo khóa mới (chạy 1 lần ở máy cá nhân, KHÔNG commit Private Key lên Git!):
       python scripts/ed25519_sign.py keygen
     -> Lưu Private Key Hex vào GitHub Actions Secret: GPP_ED25519_PRIVATE_KEY
     -> Dán mảng 32 byte Public Key vào GPP_RELEASE_ED25519_PUBKEY trong cpp/security_core.hpp

  2. Ký file trong GitHub Actions Release:
       python scripts/ed25519_sign.py sign dist/Game++.exe dist/Game++.exe.sig
"""

from __future__ import annotations

import hashlib
import os
from pathlib import Path
import sys

from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey


def cmd_keygen() -> int:
    priv = Ed25519PrivateKey.generate()
    pub = priv.public_key()
    priv_raw = priv.private_bytes(
        encoding=serialization.Encoding.Raw,
        format=serialization.PrivateFormat.Raw,
        encryption_algorithm=serialization.NoEncryption(),
    )
    pub_raw = pub.public_bytes(
        encoding=serialization.Encoding.Raw,
        format=serialization.PublicFormat.Raw,
    )

    print("=== GIỮ BÍ MẬT TUYỆT ĐỐI — LƯU VÀO GITHUB SECRET: GPP_ED25519_PRIVATE_KEY ===")
    print(priv_raw.hex())
    print("\n=== NHÚNG VÀO cpp/security_core.hpp -> GPP_RELEASE_ED25519_PUBKEY ===")
    rows = []
    for i in range(0, 32, 8):
        rows.append("    " + ", ".join(f"0x{b:02x}" for b in pub_raw[i : i + 8]))
    print("inline constexpr std::array<uint8_t, 32> GPP_RELEASE_ED25519_PUBKEY = {\n" + ",\n".join(rows) + "\n};")
    return 0


def cmd_sign(target_path: Path, sig_path: Path) -> int:
    priv_hex = os.environ.get("GPP_ED25519_PRIVATE_KEY", "").strip()
    if len(priv_hex) != 64:
        print("ERROR: GPP_ED25519_PRIVATE_KEY phải là chuỗi 64 ký tự hex (32 byte).", file=sys.stderr)
        return 2

    priv = Ed25519PrivateKey.from_private_bytes(bytes.fromhex(priv_hex))
    digest = hashlib.sha256(target_path.read_bytes()).digest()
    sig = priv.sign(digest)

    # Tự kiểm chứng chữ ký ngay lập tức
    priv.public_key().verify(sig, digest)
    sig_path.write_bytes(sig)
    print(f"Signed {target_path.name} (SHA-256={digest.hex()}) -> {sig_path.name} ({len(sig)} bytes)")
    return 0


def main() -> int:
    if len(sys.argv) >= 2 and sys.argv[1] == "keygen":
        return cmd_keygen()
    if len(sys.argv) == 4 and sys.argv[1] == "sign":
        return cmd_sign(Path(sys.argv[2]), Path(sys.argv[3]))
    print("Usage: ed25519_sign.py keygen | sign <input.exe> <output.sig>", file=sys.stderr)
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
