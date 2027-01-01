// SPDX-FileCopyrightText: Copyright 2026 exgde
// SPDX-FileCopyrightText: Copyright 2026 YehsukasThelomassus
// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later AND MIT

#include "yuzu/fritchii/ember_mouse_overlay.h"

#include <algorithm>
#include <cwchar>

#include "common/mouse_play.h"

namespace Ember {
namespace {

// The colours of ember_theme.h, which needs Qt.
constexpr COLORREF Ground = RGB(0x14, 0x0f, 0x0d), Text = RGB(0xf8, 0xeb, 0xe2);
constexpr COLORREF Accent = RGB(0xff, 0x8a, 0x4c), Unlit = RGB(0x3d, 0x2c, 0x24);

constexpr wchar_t ClassName[] = L"EmberMouseOverlay";
constexpr UINT ShowMessage = WM_APP + 1, Quit = WM_APP + 2;
constexpr int Stages = Common::MousePlay::STAGES;

HFONT Font(int px, DWORD quality = ANTIALIASED_QUALITY) {
    return CreateFontW(-px, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, quality, 0,
                       L"Segoe UI");
}

struct Selected { ///< a font while it is in use
    Selected(HDC dc_, HFONT font_) : dc{dc_}, font{font_}, old{SelectObject(dc, font)} {}
    ~Selected() {
        SelectObject(dc, old);
        DeleteObject(font);
    }
    HDC dc;
    HFONT font;
    HGDIOBJ old;
};

void Fill(HDC dc, const RECT& area, COLORREF color) {
    const HBRUSH brush = CreateSolidBrush(color);
    FillRect(dc, &area, brush);
    DeleteObject(brush);
}

/// One line; [text] is drawn as a key. Returns the width.
int Line(HDC d, const std::wstring& line, int x, int y, int h, bool draw) {
    const int x0 = x;
    const wchar_t* t = line.c_str();
    while (*t) {
        const bool cap = *t == L'[';
        const wchar_t* e = cap ? std::wcschr(++t, L']') : std::wcschr(t, L'[');
        const int n = e ? static_cast<int>(e - t) : static_cast<int>(std::wcslen(t));
        SIZE z;
        GetTextExtentPoint32W(d, t, n, &z);
        if (cap) {
            const int w = std::max<int>(z.cx + h * 5 / 10, h);
            if (draw) {
                const HBRUSH b = CreateSolidBrush(RGB(240, 238, 228));
                const HPEN p = CreatePen(PS_SOLID, 1, RGB(150, 146, 132));
                const HGDIOBJ ob = SelectObject(d, b), op = SelectObject(d, p);
                RoundRect(d, x, y, x + w, y + h, h / 3, h / 3);
                SelectObject(d, ob);
                SelectObject(d, op);
                DeleteObject(b);
                DeleteObject(p);
                SetTextColor(d, RGB(24, 24, 28));
                TextOutW(d, x + (w - z.cx) / 2, y + (h - z.cy) / 2, t, n);
            }
            x += w + h / 6;
            t += n + (e != nullptr);
        } else {
            if (draw) {
                SetTextColor(d, Text);
                TextOutW(d, x + h / 8, y + (h - z.cy) / 2, t, n);
            }
            x += z.cx + h / 8;
            t += n;
        }
    }
    return x - x0;
}

} // Anonymous namespace

void MouseOverlay::FillTexts(const Keys& keys) {
    const std::wstring help = keys.help.substr(1, keys.help.size() - 2);
    strip = keys.move + L" or [Arrows] choose   " + keys.talk +
            L" or [Enter] confirm   [Esc] back   [Tab] menu   " + keys.help + L" all keys";
    title = L"All keys  -  " + help + L" closes this";
    rows = {
        {keys.move, L"Move"},            {L"[Mouse]", L"Camera"},
        {keys.talk, L"Talk, confirm"},   {L"[Left click]", L"Attack, continue talk"},
        {L"[Shift]", L"Dash, roll"},     {L"[Right click]", L"Use item, hold to aim"},
        {L"[Space]", L"Jump, continue talk"}, {L"[Side rear]", L"Target, shield (hold)"},
        {keys.quick, L"Quick select"},   {L"[Side front]", L"Back, put away"},
        {L"[1]", L"Accessory"},          {L"[Wheel click]", L"Reset camera"},
        {L"[2]", L"Ocarina, song keys"}, {L"[Page Up]", L"Camera faster (hold)"},
        {L"[3]", L"Navi"},               {L"[Page Down]", L"Slower (hold), tap: acceleration"},
        {L"[4]", L"Boots"},              {L"[Esc]", L"Menu, or back in menus"},
        {keys.map, L"Map"},              {L"[Tab]", L"Menu"},
        {keys.hide, L"Hide"},            {L"[Ctrl][F9]", L"Free the mouse, or take it"},
        {L"[Arrows][Enter]", L"Choose in menus"}, {L"[Shift][Esc]", L"Quit the game, then Esc"},
    };
}

MouseOverlay::MouseOverlay(const Keys& keys) {
    FillTexts(keys);
    const HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    thread = std::thread{[this, ready] { Run(ready); }};
    WaitForSingleObject(ready, INFINITE);
    CloseHandle(ready);
}

MouseOverlay::~MouseOverlay() {
    PostMessageW(windows[0], Quit, 0, 0);
    thread.join();
}

void MouseOverlay::Message(const std::string& utf8, int bars_, DWORD ms, const RECT& picture) {
    std::wstring wide(utf8.size(), L'\0');
    wide.resize(static_cast<size_t>(MultiByteToWideChar(CP_UTF8, 0, utf8.data(),
                                                        static_cast<int>(utf8.size()), wide.data(),
                                                        static_cast<int>(wide.size()))));
    {
        std::scoped_lock lock{mutex};
        text = std::move(wide);
        bars = bars_;
        text_picture = picture;
    }
    PostMessageW(windows[0], ShowMessage, ms, 0);
}

void MouseOverlay::Show(const State& now) {
    std::scoped_lock lock{mutex};
    state = now;
}

void MouseOverlay::Draw(HDC d, const RECT& c, int kind) {
    SetBkMode(d, TRANSPARENT);
    if (kind == 0) {
        std::wstring t;
        int lit;
        {
            std::scoped_lock lock{mutex};
            t = text;
            lit = bars;
        }
        Fill(d, c, Ground);
        const Selected font{d, Font(c.bottom * (lit > 0 ? 36 : 38) / 100, CLEARTYPE_QUALITY)};
        SetTextColor(d, Text);
        RECT line = c;
        if (lit > 0) line.bottom = c.bottom * 66 / 100;
        DrawTextW(d, t.c_str(), -1, &line, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        for (int i = 0, w = c.right / (Stages + 4); lit > 0 && i < Stages; ++i) {
            Fill(d, {w * 2 + i * w + 2, c.bottom * 72 / 100, w * 3 + i * w - 2, c.bottom * 84 / 100},
                 i < lit ? Accent : Unlit);
        }
        return;
    }
    Fill(d, c, Ground);
    if (kind == 1) {
        const int k = c.bottom * 64 / 100;
        const Selected font{d, Font(k * 62 / 100)};
        Line(d, strip, c.bottom / 2, (c.bottom - k) / 2, k, true);
        return;
    }
    const int lines = static_cast<int>(rows.size()) / 2;
    const int row = c.bottom / (lines + 2), k = row * 68 / 100;
    const Selected font{d, Font(k * 62 / 100)};
    RECT t{0, 0, c.right, row * 3 / 2};
    SetTextColor(d, Accent);
    DrawTextW(d, title.c_str(), -1, &t, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    for (int i = 0; i < lines * 2; ++i) {
        const int key = c.right * (i % 2 ? 44 : 3) / 100, what = c.right * (i % 2 ? 64 : 22) / 100;
        const int y = row * 3 / 2 + i / 2 * row;
        Line(d, rows[static_cast<size_t>(i)].first, key, y, k, true);
        Line(d, rows[static_cast<size_t>(i)].second, what, y, k, true);
    }
}

void MouseOverlay::PlaceMessage() {
    const HWND h = windows[0];
    RECT r;
    std::wstring t;
    {
        std::scoped_lock lock{mutex};
        r = text_picture;
        t = text;
    }
    const int H = (r.bottom - r.top) / 14;
    int W = H * 6;
    const HDC d = GetDC(h);
    {
        const Selected font{d, Font(H * 38 / 100)};
        SIZE z;
        GetTextExtentPoint32W(d, t.c_str(), static_cast<int>(t.size()), &z);
        W = std::max<int>(W, z.cx + H);
    }
    ReleaseDC(h, d);
    SetWindowPos(h, HWND_TOPMOST, (r.left + r.right - W) / 2, r.top + (r.bottom - r.top) / 12, W, H,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    SetWindowRgn(h, CreateRoundRectRgn(0, 0, W + 1, H + 1, H / 3, H / 3), FALSE);
    SetLayeredWindowAttributes(h, 0, 225, LWA_ALPHA);
    InvalidateRect(h, nullptr, FALSE);
    UpdateWindow(h);
}

void MouseOverlay::Place(int kind, bool show, BYTE alpha) {
    const HWND h = windows[kind];
    if (!show) {
        if (IsWindowVisible(h)) ShowWindow(h, SW_HIDE);
        return;
    }
    RECT r;
    {
        std::scoped_lock lock{mutex};
        r = state.picture;
    }
    const int P = r.bottom - r.top, PW = r.right - r.left;
    int H, W, x, y;
    if (kind == 2) {
        H = P * 62 / 100;
        W = PW * 66 / 100;
        x = r.left + (PW - W) / 2;
        y = r.top + (P - H) / 2;
    } else {
        H = std::max(P / 22, 20);
        const int k = H * 64 / 100;
        const HDC d = GetDC(h);
        {
            const Selected font{d, Font(k * 62 / 100)};
            W = Line(d, strip, 0, 0, k, false) + H;
        }
        ReleaseDC(h, d);
        x = r.left + (PW - W) / 2;
        y = r.top + P / 90;
    }
    const RECT q{x, y, x + W, y + H};
    if (!EqualRect(&q, &placed[kind])) {
        placed[kind] = q;
        SetWindowPos(h, HWND_TOPMOST, x, y, W, H, SWP_NOACTIVATE);
        const int round = H < 200 ? H / 3 : 24;
        SetWindowRgn(h, CreateRoundRectRgn(0, 0, W + 1, H + 1, round, round), TRUE);
    }
    if (!IsWindowVisible(h)) {
        SetLayeredWindowAttributes(h, 0, alpha, LWA_ALPHA);
        SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        InvalidateRect(h, nullptr, FALSE);
    }
}

void MouseOverlay::Tick() {
    State now;
    {
        std::scoped_lock lock{mutex};
        now = state;
    }
    LASTINPUTINFO last{sizeof(last), 0};
    const bool recent = GetLastInputInfo(&last) && GetTickCount() - last.dwTime < 8000;
    Place(1, now.active && now.strip && !now.help && recent, 225);
    Place(2, now.active && now.help, 238);
}

LRESULT MouseOverlay::OnMessage(HWND h, UINT m, WPARAM w, LPARAM l) {
    const int kind = h == windows[1] ? 1 : h == windows[2] ? 2 : 0;
    switch (m) {
    case ShowMessage:
        PlaceMessage();
        until = GetTickCount() + static_cast<DWORD>(w);
        SetTimer(h, 1, 30, nullptr);
        return 0;
    case WM_TIMER:
        if (w == 2) {
            Tick();
        } else if (const int left = static_cast<int>(until - GetTickCount()); left <= -250) {
            KillTimer(h, 1);
            ShowWindow(h, SW_HIDE);
        } else if (left < 0) {
            SetLayeredWindowAttributes(h, 0, static_cast<BYTE>(225 * (250 + left) / 250), LWA_ALPHA);
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT p;
        RECT c;
        const HDC s = BeginPaint(h, &p);
        GetClientRect(h, &c);
        const HDC d = CreateCompatibleDC(s);
        const HBITMAP bitmap = CreateCompatibleBitmap(s, c.right, c.bottom);
        const HGDIOBJ old = SelectObject(d, bitmap);
        Draw(d, c, kind);
        BitBlt(s, 0, 0, c.right, c.bottom, d, 0, 0, SRCCOPY);
        SelectObject(d, old);
        DeleteObject(bitmap);
        DeleteDC(d);
        EndPaint(h, &p);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case Quit:
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(h, m, w, l);
    }
}

LRESULT CALLBACK MouseOverlay::Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCCREATE) {
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(
                                                reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
    }
    auto* const self = reinterpret_cast<MouseOverlay*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    return self ? self->OnMessage(h, m, w, l) : DefWindowProcW(h, m, w, l);
}

void MouseOverlay::Run(HANDLE ready) {
    const HINSTANCE module = GetModuleHandleW(nullptr);
    WNDCLASSW c{};
    c.lpfnWndProc = &Proc;
    c.hInstance = module;
    c.lpszClassName = ClassName;
    RegisterClassW(&c);
    for (HWND& window : windows) {
        window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT |
                                     WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                                 ClassName, L"", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, module,
                                 this);
    }
    SetTimer(windows[0], 2, 250, nullptr);
    SetEvent(ready);
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        DispatchMessageW(&m);
    }
    for (HWND& window : windows) {
        DestroyWindow(window);
    }
}

} // namespace Ember
