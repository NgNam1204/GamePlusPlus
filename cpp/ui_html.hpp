#pragma once
// ui_html.hpp — Trình nạp & giải nén giao diện Settings UI từ Win32 RCDATA (ID 101)
// Sử dụng Windows Compression API gốc (cabinet.dll / COMPRESS_ALGORITHM_MSZIP):
// - Nén 92 KB HTML/CSS/JS xuống ~20 KB trong .exe, giải nén trong < 0.3 ms chỉ khi mở Cài đặt (0 KB zlib ngoài).

#include "common.hpp"
#include <compressapi.h>

namespace gpp {

inline std::string build_settings_html() {
    HMODULE hMod = GetModuleHandleW(nullptr);
    HRSRC hRes = FindResourceW(hMod, MAKEINTRESOURCEW(101), RT_RCDATA);
    if (!hRes) return "";

    DWORD comp_size = SizeofResource(hMod, hRes);
    HGLOBAL hGlob = LoadResource(hMod, hRes);
    if (!hGlob || comp_size == 0) return "";

    void* comp_ptr = LockResource(hGlob);
    if (!comp_ptr) return "";

    DECOMPRESSOR_HANDLE hDecomp = nullptr;
    if (!CreateDecompressor(COMPRESS_ALGORITHM_MSZIP, nullptr, &hDecomp) || !hDecomp) {
        return "";
    }

    std::string out;
    SIZE_T uncomp_size = 0;
    Decompress(hDecomp, comp_ptr, comp_size, nullptr, 0, &uncomp_size);
    if (uncomp_size > 0 && uncomp_size <= 2 * 1024 * 1024) {
        out.resize(uncomp_size);
        SIZE_T actual_size = 0;
        if (Decompress(hDecomp, comp_ptr, comp_size, out.data(), uncomp_size, &actual_size)) {
            out.resize(actual_size);
        } else {
            out.clear();
        }
    }

    CloseDecompressor(hDecomp);
    return out;
}

} // namespace gpp
