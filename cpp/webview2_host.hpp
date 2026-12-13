#pragma once
// webview2_host.hpp — Host WebView2 thuần Win32 + Microsoft::WRL::ComPtr siêu gọn nhẹ (~250 dòng)
// Thay thế hoàn toàn thư viện đa nền tảng webview.h (2.685 dòng), dùng chung UTF-8/UTF-16, JsonParser & SecureLibrary.
// Tương thích 100% với cờ tắt RTTI (-fno-rtti / /GR-) và đầy đủ khóa bảo mật P0.

#include "common.hpp"
#include "security_core.hpp"
#include <objbase.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <wrl/client.h>
#include <atomic>
#include "WebView2.h"

namespace gpp::wv2 {

using Microsoft::WRL::ComPtr;

namespace detail {

inline constexpr IID kIID_EnvCompleted{0x4E8A3389, 0xC9D8, 0x4BD2, {0xB6, 0xB5, 0x12, 0x4F, 0xEE, 0x6C, 0xC1, 0x4D}};
inline constexpr IID kIID_CtrlCompleted{0x6C4819F3, 0xC9B7, 0x4260, {0x81, 0x27, 0xC9, 0xF5, 0xBD, 0xE7, 0xF6, 0x8C}};
inline constexpr IID kIID_MsgReceived{0x57213F19, 0x00E6, 0x49FA, {0x8E, 0x07, 0x89, 0x8E, 0xA0, 0x1E, 0xCB, 0xD2}};
inline constexpr IID kIID_PermRequested{0x15E1C6A3, 0xC72A, 0x4DF3, {0x91, 0xD7, 0xD0, 0x97, 0xFB, 0xEC, 0x6B, 0xFD}};
inline constexpr IID kIID_NavStarting{0x9ADBE429, 0xF36D, 0x432B, {0x9D, 0xDC, 0xF8, 0x88, 0x1F, 0xBD, 0x76, 0xE3}};
inline constexpr IID kIID_NewWndReq{0xD4C185FE, 0xC81C, 0x4989, {0x97, 0xAF, 0x2D, 0x3F, 0xA7, 0xAB, 0x56, 0x51}};

inline std::wstring find_installed_ebwebview_dll() {
    constexpr const wchar_t* kSubKey =
        L"SOFTWARE\\Microsoft\\EdgeUpdate\\ClientState\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}";
    for (HKEY root : {HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER}) {
        HKEY hk = nullptr;
        if (RegOpenKeyExW(root, kSubKey, 0, KEY_READ | KEY_WOW64_32KEY, &hk) != ERROR_SUCCESS) continue;
        UniqueRegKey guard(hk);
        wchar_t buf[MAX_PATH * 2] = {};
        DWORD sz = sizeof(buf), type = 0;
        if (RegQueryValueExW(hk, L"EBWebView", nullptr, &type, reinterpret_cast<LPBYTE>(buf), &sz) == ERROR_SUCCESS &&
            buf[0] != L'\0') {
            std::wstring path(buf);
            while (!path.empty() && path.back() == L'\0') path.pop_back();
            if (!path.empty() && path.back() != L'\\' && path.back() != L'/') path.push_back(L'\\');
            path += L"EBWebView\\x64\\EmbeddedBrowserWebView.dll";
            if (file_exists_w(path)) return path;
        }
    }
    return L"";
}

class ComBridgeHandler final
    : public ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler,
      public ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,
      public ICoreWebView2WebMessageReceivedEventHandler,
      public ICoreWebView2PermissionRequestedEventHandler,
      public ICoreWebView2NavigationStartingEventHandler,
      public ICoreWebView2NewWindowRequestedEventHandler {
public:
    using ReadyFn = std::function<void(ICoreWebView2Controller*, ICoreWebView2*)>;
    using MsgFn   = std::function<void(const std::string&)>;

    ComBridgeHandler(HWND hwnd, MsgFn on_msg, ReadyFn on_ready)
        : hwnd_(hwnd), on_msg_(std::move(on_msg)), on_ready_(std::move(on_ready)) {}

    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = --refs_;
        if (r == 0) delete this;
        return r;
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, LPVOID* ppv) override {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, kIID_EnvCompleted)) {
            *ppv = static_cast<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*>(this);
        } else if (IsEqualIID(riid, kIID_CtrlCompleted)) {
            *ppv = static_cast<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler*>(this);
        } else if (IsEqualIID(riid, kIID_MsgReceived)) {
            *ppv = static_cast<ICoreWebView2WebMessageReceivedEventHandler*>(this);
        } else if (IsEqualIID(riid, kIID_PermRequested)) {
            *ppv = static_cast<ICoreWebView2PermissionRequestedEventHandler*>(this);
        } else if (IsEqualIID(riid, kIID_NavStarting)) {
            *ppv = static_cast<ICoreWebView2NavigationStartingEventHandler*>(this);
        } else if (IsEqualIID(riid, kIID_NewWndReq)) {
            *ppv = static_cast<ICoreWebView2NewWindowRequestedEventHandler*>(this);
        } else {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Invoke(HRESULT res, ICoreWebView2Environment* env) override {
        if (SUCCEEDED(res) && env) {
            if (SUCCEEDED(env->CreateCoreWebView2Controller(hwnd_, this))) return S_OK;
        }
        on_ready_(nullptr, nullptr);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Invoke(HRESULT res, ICoreWebView2Controller* ctrl) override {
        if (FAILED(res) || !ctrl) {
            on_ready_(nullptr, nullptr);
            return S_OK;
        }
        ComPtr<ICoreWebView2> wv;
        ctrl->get_CoreWebView2(&wv);
        if (wv) {
            EventRegistrationToken tok{};
            wv->add_WebMessageReceived(this, &tok);
            wv->add_PermissionRequested(this, &tok);
            wv->add_NavigationStarting(this, &tok);
            wv->add_NewWindowRequested(this, &tok);
        }
        on_ready_(ctrl, wv.Get());
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) override {
        LPWSTR msg = nullptr;
        if (SUCCEEDED(args->TryGetWebMessageAsString(&msg)) && msg) {
            on_msg_(wide_to_utf8(msg));
            CoTaskMemFree(msg);
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2*, ICoreWebView2PermissionRequestedEventArgs* args) override {
        args->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) override {
        LPWSTR uri = nullptr;
        if (SUCCEEDED(args->get_Uri(&uri)) && uri) {
            std::wstring_view u(uri);
            bool internal_ok = (u == L"about:blank" || u.rfind(L"data:text/html", 0) == 0);
            if (!internal_ok) {
                args->put_Cancel(TRUE);
                std::string u8 = wide_to_utf8(u);
                if (sec::is_allowed_external_browser_url(u8)) {
                    ShellExecuteW(nullptr, L"open", uri, nullptr, nullptr, SW_SHOWNORMAL);
                }
            }
            CoTaskMemFree(uri);
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* args) override {
        args->put_Handled(TRUE);
        return S_OK;
    }

private:
    HWND hwnd_;
    MsgFn on_msg_;
    ReadyFn on_ready_;
    std::atomic<ULONG> refs_{1};
};

} // namespace detail

class LeanWebViewWindow {
public:
    using SyncRpcFn = std::function<std::string(const std::string&)>;

    explicit LeanWebViewWindow(bool debug = false) {
        HRESULT hr_com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        com_inited_ = (hr_com == S_OK || hr_com == S_FALSE);
        if (!com_inited_) return;

        // Bật Per-Monitor DPI v2 nếu khả dụng
        auto u32 = sec::SecureLibrary::load_system(L"user32.dll");
        using SetDpiCtx_t = BOOL(WINAPI*)(HANDLE);
        if (auto fn = u32.get_proc<SetDpiCtx_t>("SetProcessDpiAwarenessContext")) {
            fn(reinterpret_cast<HANDLE>(static_cast<intptr_t>(-4)));
        }

        std::wstring dll_path = detail::find_installed_ebwebview_dll();
        if (dll_path.empty()) return;

        HINSTANCE hInst = GetModuleHandleW(nullptr);
        HICON iconLg = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                                     GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR));
        HICON iconSm = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                                     GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));

        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.hInstance = hInst;
        wc.lpszClassName = L"GamePlusPlus_LeanWV2_v4";
        wc.hIcon = iconLg ? iconLg : LoadIconW(nullptr, IDI_APPLICATION);
        wc.hIconSm = iconSm ? iconSm : wc.hIcon;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = CreateSolidBrush(RGB(11, 15, 25)); // Nền tối chống chớp trắng khi khởi tạo WebView2
        wc.lpfnWndProc = wnd_proc;
        RegisterClassExW(&wc);

        hwnd_ = CreateWindowExW(0, wc.lpszClassName, L"Game++", WS_OVERLAPPEDWINDOW,
                                CW_USEDEFAULT, CW_USEDEFAULT, 1060, 700,
                                nullptr, nullptr, hInst, this);
        if (!hwnd_) return;

        if (!embed_webview2(dll_path, debug)) {
            DestroyWindow(hwnd_);
            hwnd_ = nullptr;
            return;
        }

        ShowWindow(hwnd_, SW_SHOW);
        UpdateWindow(hwnd_);
        if (controller_) {
            controller_->put_IsVisible(TRUE);
            resize_bounds();
            controller_->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
        }
    }

    ~LeanWebViewWindow() {
        if (controller_) {
            controller_->Close();
            controller_.Reset();
        }
        webview_.Reset();
        if (com_inited_) CoUninitialize();
    }

    LeanWebViewWindow(const LeanWebViewWindow&) = delete;
    LeanWebViewWindow& operator=(const LeanWebViewWindow&) = delete;

    HWND hwnd() const noexcept { return hwnd_; }

    void set_title(std::string_view title) {
        if (hwnd_) SetWindowTextW(hwnd_, utf8_to_wide(title).c_str());
    }

    void set_min_and_initial_size(int min_w, int min_h, int init_w, int init_h) {
        if (!hwnd_) return;
        UINT dpi = 96;
        auto u32 = sec::SecureLibrary::load_system(L"user32.dll");
        using GetDpi_t = UINT(WINAPI*)(HWND);
        if (auto fn = u32.get_proc<GetDpi_t>("GetDpiForWindow")) dpi = fn(hwnd_);

        auto scale = [dpi](int v) { return (v * static_cast<int>(dpi)) / 96; };
        min_pt_ = {scale(min_w), scale(min_h)};

        RECT r{0, 0, scale(init_w), scale(init_h)};
        AdjustWindowRectEx(&r, static_cast<DWORD>(GetWindowLongW(hwnd_, GWL_STYLE)), FALSE, 0);
        int fw = r.right - r.left;
        int fh = r.bottom - r.top;
        int sx = (GetSystemMetrics(SM_CXSCREEN) - fw) / 2;
        int sy = std::max(24, (GetSystemMetrics(SM_CYSCREEN) - fh) / 2);
        SetWindowPos(hwnd_, nullptr, sx, sy, fw, fh, SWP_NOZORDER | SWP_NOACTIVATE);
        resize_bounds();
    }

    void bind(const std::string& name, SyncRpcFn fn) {
        bindings_[name] = std::move(fn);
        std::string js = "(function(){var n='" + name + "';"
            "var R=window._rpc=(window._rpc||{nextSeq:1});"
            "window[n]=function(){var s=R.nextSeq++;"
            "var p=new Promise(function(ok,er){R[s]={resolve:ok,reject:er};});"
            "window.chrome.webview.postMessage(JSON.stringify({id:s,method:n,params:Array.prototype.slice.call(arguments)}));"
            "return p;};})();";
        if (webview_) {
            std::wstring wjs = utf8_to_wide(js);
            webview_->AddScriptToExecuteOnDocumentCreated(wjs.c_str(), nullptr);
            webview_->ExecuteScript(wjs.c_str(), nullptr);
        }
    }

    void set_html(std::string_view html) {
        if (webview_) webview_->NavigateToString(utf8_to_wide(html).c_str());
    }

    void run() {
        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

private:
    bool embed_webview2(const std::wstring& dll_path, bool debug) {
        wchar_t local_app[MAX_PATH] = {};
        if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, local_app))) return false;
        std::wstring user_data = std::wstring(local_app) + L"\\GamePlusPlus\\WebView2Data";

        eb_lib_ = sec::SecureLibrary::load_trusted_absolute(dll_path.c_str());
        if (!eb_lib_) return false;

        using CreateEnvInternal_t = HRESULT(STDMETHODCALLTYPE*)(
            bool, int, PCWSTR, IUnknown*, ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*);
        auto fn_create = eb_lib_.get_proc<CreateEnvInternal_t>("CreateWebViewEnvironmentWithOptionsInternal");
        if (!fn_create) return false;

        bool done = false;
        auto* handler = new detail::ComBridgeHandler(
            hwnd_,
            [this](const std::string& m) { on_ipc_message(m); },
            [this, &done](ICoreWebView2Controller* ctrl, ICoreWebView2* wv) {
                if (ctrl && wv) {
                    controller_ = ctrl;
                    webview_ = wv;
                }
                done = true;
            }
        );

        HRESULT hr = fn_create(true, 0 /*installed*/, user_data.c_str(), nullptr, handler);
        handler->Release();
        if (FAILED(hr)) return false;

        MSG msg{};
        while (!done && GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!controller_ || !webview_) return false;

        ComPtr<ICoreWebView2Settings> settings;
        if (SUCCEEDED(webview_->get_Settings(&settings)) && settings) {
            settings->put_AreDevToolsEnabled(debug ? TRUE : FALSE);
            settings->put_AreDefaultContextMenusEnabled(debug ? TRUE : FALSE);
            settings->put_IsStatusBarEnabled(FALSE);
            settings->put_IsZoomControlEnabled(FALSE);
        }
        return true;
    }

    static std::string serialize_json_val(const JsonVal& v) {
        switch (v.type) {
            case JsonVal::Null: return "null";
            case JsonVal::Bool: return v.b ? "true" : "false";
            case JsonVal::Number: return fmt_float(static_cast<float>(v.num), 4);
            case JsonVal::String: return "\"" + json_escape(v.str) + "\"";
            case JsonVal::Array: {
                std::string s = "[";
                for (size_t i = 0; i < v.arr.size(); ++i) {
                    if (i > 0) s.push_back(',');
                    s += serialize_json_val(v.arr[i]);
                }
                s.push_back(']');
                return s;
            }
            case JsonVal::Object: {
                std::string s = "{";
                size_t i = 0;
                for (const auto& kv : v.obj) {
                    if (i++ > 0) s.push_back(',');
                    s += "\"" + json_escape(kv.first) + "\":" + serialize_json_val(kv.second);
                }
                s.push_back('}');
                return s;
            }
        }
        return "null";
    }

    void on_ipc_message(const std::string& raw_msg) {
        if (!webview_ || raw_msg.size() > 65536) return;
        JsonVal root;
        if (!JsonParser(raw_msg).parse(root) || !root.is_obj()) return;

        auto it_id = root.obj.find("id");
        if (it_id == root.obj.end() || !it_id->second.is_num()) return;
        int64_t seq_num = static_cast<int64_t>(it_id->second.num);
        if (seq_num <= 0) return;
        std::string seq = fmt_int(seq_num); // Đảm bảo 100% chỉ gồm chữ số

        std::string method = root.get_str("method", "");
        auto found = bindings_.find(method);
        if (found == bindings_.end()) return;

        std::string params_json = "[]";
        auto it_p = root.obj.find("params");
        if (it_p != root.obj.end() && it_p->second.is_arr()) {
            params_json = serialize_json_val(it_p->second);
        }

        std::string result = found->second(params_json);
        if (result.empty()) result = "null";

        std::string js = "window._rpc[" + seq + "].resolve(" + result + ");delete window._rpc[" + seq + "];";
        webview_->ExecuteScript(utf8_to_wide(js).c_str(), nullptr);
    }

    void resize_bounds() {
        if (!controller_ || !hwnd_) return;
        RECT rc{};
        GetClientRect(hwnd_, &rc);
        controller_->put_Bounds(rc);
    }

    static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        LeanWebViewWindow* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<LPCREATESTRUCTW>(lp);
            self = static_cast<LeanWebViewWindow*>(cs->lpCreateParams);
            self->hwnd_ = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        } else {
            self = reinterpret_cast<LeanWebViewWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        if (!self) return DefWindowProcW(hwnd, msg, wp, lp);

        switch (msg) {
            case WM_SIZE:
                if (wp != SIZE_MINIMIZED) self->resize_bounds();
                return 0;
            case WM_EXITSIZEMOVE:
                self->resize_bounds();
                return 0;
            case WM_DPICHANGED: {
                auto* suggested = reinterpret_cast<const RECT*>(lp);
                if (suggested) {
                    SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                                 suggested->right - suggested->left, suggested->bottom - suggested->top,
                                 SWP_NOZORDER | SWP_NOACTIVATE);
                }
                self->resize_bounds();
                return 0;
            }
            case WM_GETMINMAXINFO: {
                auto* mmi = reinterpret_cast<LPMINMAXINFO>(lp);
                if (self->min_pt_.x > 0 && self->min_pt_.y > 0) mmi->ptMinTrackSize = self->min_pt_;
                return 0;
            }
            case WM_CLOSE:
                DestroyWindow(hwnd);
                return 0;
            case WM_DESTROY:
                PostQuitMessage(0);
                return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    bool com_inited_ = false;
    HWND hwnd_ = nullptr;
    POINT min_pt_{0, 0};
    sec::SecureLibrary eb_lib_;
    ComPtr<ICoreWebView2Controller> controller_;
    ComPtr<ICoreWebView2> webview_;
    std::map<std::string, SyncRpcFn> bindings_;
};

} // namespace gpp::wv2
