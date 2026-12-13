"""
presets.py
Hệ sinh thái Chia sẻ Mã Màu (GPP Share Code) & Thư viện Preset Cộng đồng cho Game++ (By NgNamm):
- Chuẩn hóa mã chia sẻ ngắn gọn như mã tâm ngắm Valorant:
    GPP1-VALPRO-S175-C108-B+02-W00
- Tự động trích xuất mã GPP1-... ngay cả khi người dùng copy cả câu tin nhắn chat trên Discord.
- Cung cấp Kho Preset dựng sẵn cho các tựa game Esports/AAA phổ biến và hỗ trợ đồng bộ
  danh sách preset mới trực tuyến từ GitHub.
"""

from __future__ import annotations

from dataclasses import dataclass
import json
import logging
import re
from typing import Dict, List, Optional
import urllib.request

from color_matrix import (
    BRIGHTNESS_MAX,
    BRIGHTNESS_MIN,
    CONTRAST_MAX,
    CONTRAST_MIN,
    SATURATION_MAX,
    SATURATION_MIN,
    WARMTH_MAX,
    WARMTH_MIN,
    clamp,
)

logger = logging.getLogger(__name__)

# Biểu thức chính quy cho phép trích xuất mã GPP1 ngay cả khi nằm lẫn trong đoạn chat Discord
_GPP_CODE_REGEX = re.compile(
    r"GPP1-([A-Z0-9_]{2,14})-S(\d{3})-C(\d{3})-B([+-]\d{2})(?:-W(\d{2}))?",
    re.IGNORECASE,
)


@dataclass
class ColorPreset:
    preset_id: str
    name_vi: str
    name_en: str
    tag: str
    saturation: float
    contrast: float
    brightness: float
    warmth: float = 0.0
    author: str = "NgNamm"

    def to_share_code(self) -> str:
        return encode_gpp_share_code(
            saturation=self.saturation,
            contrast=self.contrast,
            brightness=self.brightness,
            warmth=self.warmth,
            tag=self.tag,
        )

    def display_name(self, lang: str = "vi") -> str:
        title = self.name_en if lang == "en" else self.name_vi
        return f"{title}  [{self.saturation:.2f} / {self.contrast:.2f} / {self.brightness:+.2f}]"


# Kho Preset chuẩn thi đấu Esports & Điện ảnh tích hợp sẵn
BUILTIN_PRESETS: List[ColorPreset] = [
    ColorPreset(
        preset_id="val_pro",
        name_vi="🎯 Valorant — Thi Đấu Rực Nét (Pro Esports)",
        name_en="🎯 Valorant — Pro Competitive Vibrance",
        tag="VALPRO",
        saturation=1.75,
        contrast=1.08,
        brightness=0.02,
        warmth=0.0,
    ),
    ColorPreset(
        preset_id="val_dark_map",
        name_vi="🌑 Valorant — Sáng Góc Khuất (Bind / Lotus / Omen)",
        name_en="🌑 Valorant — Dark Corners Boost (Bind / Lotus)",
        tag="VALDARK",
        saturation=1.70,
        contrast=1.12,
        brightness=0.05,
        warmth=0.0,
    ),
    ColorPreset(
        preset_id="val_antiglare",
        name_vi="☀️ Valorant — Chống Chói Nắng (Breeze / Abyss)",
        name_en="☀️ Valorant — Anti-Glare Balanced (Breeze / Abyss)",
        tag="VALSUN",
        saturation=1.60,
        contrast=1.04,
        brightness=-0.02,
        warmth=0.0,
    ),
    ColorPreset(
        preset_id="cs2_vibrance",
        name_vi="🔫 Counter-Strike 2 — Tách Nền Địch Cực Đại",
        name_en="🔫 Counter-Strike 2 — Max Enemy Visibility",
        tag="CS2PRO",
        saturation=1.82,
        contrast=1.10,
        brightness=0.03,
        warmth=0.0,
    ),
    ColorPreset(
        preset_id="pubg_foliage",
        name_vi="🌿 PUBG / Battle Royale — Nhìn Rõ Trong Cỏ & Bóng Râm",
        name_en="🌿 PUBG / Battle Royale — Foliage & Shadow Spotter",
        tag="PUBG",
        saturation=1.62,
        contrast=1.14,
        brightness=0.04,
        warmth=0.0,
    ),
    ColorPreset(
        preset_id="apex_track",
        name_vi="⚡ Apex Legends — Tương Phản Tốc Độ Cao",
        name_en="⚡ Apex Legends — High-Speed Tracking",
        tag="APEX",
        saturation=1.68,
        contrast=1.07,
        brightness=0.02,
        warmth=0.0,
    ),
    ColorPreset(
        preset_id="aaa_cinema",
        name_vi="🎬 Game AAA / Wukong — Điện Ảnh Sâu Màu (Cinema)",
        name_en="🎬 AAA Story / Wukong — Deep Cinema Contrast",
        tag="CINEMA",
        saturation=1.30,
        contrast=1.12,
        brightness=-0.01,
        warmth=0.0,
    ),
    ColorPreset(
        preset_id="night_chill",
        name_vi="🌙 Đọc Tài Liệu / Ban Đêm — Dịu Mắt Chống Mỏi",
        name_en="🌙 Night Reading / Coding — Warm Eye Comfort",
        tag="NIGHT",
        saturation=1.00,
        contrast=0.96,
        brightness=-0.02,
        warmth=0.42,
    ),
]


def _sanitize_tag(raw_tag: str) -> str:
    clean = re.sub(r"[^A-Za-z0-9]", "", raw_tag or "").upper()
    return clean[:10] if len(clean) >= 2 else "CUSTOM"


def encode_gpp_share_code(
    saturation: float,
    contrast: float,
    brightness: float,
    warmth: float = 0.0,
    tag: str = "CUSTOM",
) -> str:
    """
    Mã hóa bộ thông số màu thành chuỗi GPP1 chuẩn để chia sẻ nhanh qua Discord/Facebook:
    Ví dụ: GPP1-VALPRO-S175-C108-B+02-W00
    """
    s = clamp(float(saturation), SATURATION_MIN, SATURATION_MAX)
    c = clamp(float(contrast), CONTRAST_MIN, CONTRAST_MAX)
    b = clamp(float(brightness), BRIGHTNESS_MIN, BRIGHTNESS_MAX)
    w = clamp(float(warmth), WARMTH_MIN, WARMTH_MAX)

    s_int = int(round(s * 100))
    c_int = int(round(c * 100))
    b_int = int(round(b * 100))
    w_int = int(round(w * 100))
    b_sign = "+" if b_int >= 0 else "-"

    clean_tag = _sanitize_tag(tag)
    return f"GPP1-{clean_tag}-S{s_int:03d}-C{c_int:03d}-B{b_sign}{abs(b_int):02d}-W{w_int:02d}"


def decode_gpp_share_code(raw_text: str) -> Optional[Dict[str, float | str]]:
    """
    Giải mã chuỗi mã màu GPP1 (hỗ trợ bóc tách tự động kể cả khi dán cả câu chat Discord).
    Trả về dict {'tag', 'saturation', 'contrast', 'brightness', 'warmth', 'code'} hoặc None nếu sai.
    """
    if not isinstance(raw_text, str) or not raw_text.strip():
        return None

    match = _GPP_CODE_REGEX.search(raw_text.strip())
    if not match:
        return None

    tag_raw, s_str, c_str, b_str, w_str = match.groups()
    try:
        sat = round(
            clamp(int(s_str) / 100.0, SATURATION_MIN, SATURATION_MAX), 2
        )
        con = round(
            clamp(int(c_str) / 100.0, CONTRAST_MIN, CONTRAST_MAX), 2
        )
        bri = round(
            clamp(int(b_str) / 100.0, BRIGHTNESS_MIN, BRIGHTNESS_MAX), 2
        )
        warmth = (
            round(clamp(int(w_str) / 100.0, WARMTH_MIN, WARMTH_MAX), 2)
            if w_str is not None
            else 0.0
        )
        tag = _sanitize_tag(tag_raw)
        canonical = encode_gpp_share_code(sat, con, bri, warmth, tag=tag)
        return {
            "tag": tag,
            "saturation": sat,
            "contrast": con,
            "brightness": bri,
            "warmth": warmth,
            "code": canonical,
        }
    except ValueError:
        return None


def fetch_online_community_presets(repo_slug: str, timeout: float = 4.0) -> List[ColorPreset]:
    """
    Tải danh sách community_presets.json mới nhất từ nhánh main trên GitHub của dự án.
    Nếu không có mạng hoặc kho chưa có file mới, tự động trả về BUILTIN_PRESETS an toàn.
    """
    if not repo_slug or "/" not in repo_slug:
        return list(BUILTIN_PRESETS)

    url = f"https://raw.githubusercontent.com/{repo_slug}/main/community_presets.json"
    req = urllib.request.Request(
        url,
        headers={"User-Agent": "GamePlusPlus-PresetSync/3.0"},
    )
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            payload = json.loads(resp.read().decode("utf-8"))
        items = payload.get("presets", []) if isinstance(payload, dict) else []
        loaded: List[ColorPreset] = []
        for item in items:
            if not isinstance(item, dict):
                continue
            loaded.append(
                ColorPreset(
                    preset_id=str(item.get("id", "custom")),
                    name_vi=str(item.get("name_vi", "Preset Cộng đồng")),
                    name_en=str(item.get("name_en", "Community Preset")),
                    tag=_sanitize_tag(str(item.get("tag", "COMM"))),
                    saturation=round(
                        clamp(float(item.get("saturation", 1.65)), SATURATION_MIN, SATURATION_MAX),
                        2,
                    ),
                    contrast=round(
                        clamp(float(item.get("contrast", 1.05)), CONTRAST_MIN, CONTRAST_MAX),
                        2,
                    ),
                    brightness=round(
                        clamp(float(item.get("brightness", 0.02)), BRIGHTNESS_MIN, BRIGHTNESS_MAX),
                        2,
                    ),
                    warmth=round(
                        clamp(float(item.get("warmth", 0.0)), WARMTH_MIN, WARMTH_MAX),
                        2,
                    ),
                    author=str(item.get("author", "NgNamm")),
                )
            )
        return loaded if loaded else list(BUILTIN_PRESETS)
    except Exception as exc:
        logger.debug("Sử dụng Preset tích hợp sẵn (không tải mới từ mạng: %s)", exc)
        return list(BUILTIN_PRESETS)
