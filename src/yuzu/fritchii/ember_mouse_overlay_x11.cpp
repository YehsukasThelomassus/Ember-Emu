// SPDX-FileCopyrightText: Copyright 2026 exgde
// SPDX-FileCopyrightText: Copyright 2026 YehsukasThelomassus
// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later AND MIT

// The overlay for X11: the pictures of ember_mouse_overlay.cpp, painted by Qt into memory and shown
// in windows the window manager does not manage and clicks pass through.

#include "yuzu/fritchii/ember_mouse_overlay.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <string_view>
#include <utility>
#include <vector>

#include <QFont>
#include <QFontMetrics>
#include <QImage>
#include <QPainter>
#include <QString>

#include <xcb/shape.h>
#include <xcb/xcb.h>

#include "yuzu/fritchii/ember_mouse_desktop.h"

namespace Ember {
namespace {

// The colours of ember_theme.h, as on Windows.
constexpr QRgb Ground = qRgb(0x14, 0x0f, 0x0d), Text = qRgb(0xf8, 0xeb, 0xe2);
constexpr QRgb Accent = qRgb(0xff, 0x8a, 0x4c), Unlit = qRgb(0x3d, 0x2c, 0x24);
constexpr int Stages = Common::MousePlay::STAGES;

QFont Font(int px) {
    QFont font;
    font.setPixelSize(std::max(px, 1));
    font.setWeight(QFont::DemiBold);
    return font;
}

/// One line; [text] is drawn as a key. Returns the width. Without a painter it only measures.
int Line(QPainter* painter, const QFontMetrics& size, const std::wstring& line, int x, int y, int h) {
    const int from = x;
    std::wstring_view left{line};
    while (!left.empty()) {
        const bool cap = left.front() == L'[';
        if (cap) left.remove_prefix(1);
        const size_t end = std::min(left.find(cap ? L']' : L'['), left.size());
        const QString text = QString::fromWCharArray(left.data(), static_cast<qsizetype>(end));
        const int width = size.horizontalAdvance(text);
        if (cap) {
            const int w = std::max(width + h * 5 / 10, h);
            if (painter) {
                painter->setPen(QColor{150, 146, 132});
                painter->setBrush(QColor{240, 238, 228});
                painter->drawRoundedRect(x, y, w, h, h / 6.0, h / 6.0);
                painter->setPen(QColor{24, 24, 28});
                painter->drawText(QRect{x, y, w, h}, Qt::AlignCenter, text);
            }
            x += w + h / 6;
        } else {
            if (painter) {
                painter->setPen(QColor{Text});
                painter->drawText(QRect{x + h / 8, y, width + 1, h}, Qt::AlignVCenter, text);
            }
            x += width + h / 8;
        }
        left.remove_prefix(std::min(end + (cap ? 1 : 0), left.size()));
    }
    return x - from;
}

/// One of the three windows.
struct Pane {
    xcb_window_t window{};
    QImage image;
    QRect place;
    bool shown{};
};

struct Panes {
    xcb_connection_t* c{};
    xcb_screen_t* screen{};
    xcb_gcontext_t gc{};
    xcb_atom_t opacity{};
    std::array<Pane, 3> panes; ///< 0 the message, 1 the strip, 2 the panel

    bool Open() {
        int number = 0;
        c = xcb_connect(nullptr, &number);
        if (xcb_connection_has_error(c)) return false;
        auto it = xcb_setup_roots_iterator(xcb_get_setup(c));
        for (; number > 0 && it.rem > 1; --number) xcb_screen_next(&it);
        screen = it.data;
        if (screen->root_depth != 24 && screen->root_depth != 30) return false;
        constexpr std::string_view name = "_NET_WM_WINDOW_OPACITY";
        if (auto* const r = xcb_intern_atom_reply(
                c, xcb_intern_atom(c, 0, static_cast<u16>(name.size()), name.data()), nullptr)) {
            opacity = r->atom;
            std::free(r);
        }
        gc = xcb_generate_id(c);
        xcb_create_gc(c, gc, screen->root, 0, nullptr);
        for (Pane& pane : panes) {
            pane.window = xcb_generate_id(c);
            const std::array<u32, 3> values{Ground & 0xFFFFFF, 1, XCB_EVENT_MASK_EXPOSURE};
            xcb_create_window(c, XCB_COPY_FROM_PARENT, pane.window, screen->root, 0, 0, 10, 10, 0,
                              XCB_WINDOW_CLASS_INPUT_OUTPUT, screen->root_visual,
                              XCB_CW_BACK_PIXEL | XCB_CW_OVERRIDE_REDIRECT | XCB_CW_EVENT_MASK,
                              values.data());
            // No part of it takes the mouse.
            xcb_shape_rectangles(c, XCB_SHAPE_SO_SET, XCB_SHAPE_SK_INPUT, XCB_CLIP_ORDERING_UNSORTED,
                                 pane.window, 0, 0, 0, nullptr);
        }
        return true;
    }

    ~Panes() {
        if (c) xcb_disconnect(c); // takes the windows with it
    }

    void Alpha(Pane& pane, int alpha) {
        const u32 value = static_cast<u32>(std::clamp(alpha, 0, 255)) * 0x01010101U;
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, pane.window, opacity, XCB_ATOM_CARDINAL, 32, 1,
                            &value);
    }

    /// Round corners are cut into the window, so no transparency is needed for them.
    void Round(Pane& pane, int radius) {
        std::vector<xcb_rectangle_t> rows;
        const int w = pane.place.width(), h = pane.place.height();
        for (int y = 0; y < h; ++y) {
            const int from_edge = std::min(y, h - 1 - y);
            int cut = 0;
            if (from_edge < radius) {
                const double up = radius - from_edge - 0.5;
                cut = radius - static_cast<int>(std::sqrt(radius * radius - up * up));
            }
            rows.push_back({static_cast<s16>(cut), static_cast<s16>(y),
                            static_cast<u16>(std::max(w - 2 * cut, 1)), 1});
        }
        xcb_shape_rectangles(c, XCB_SHAPE_SO_SET, XCB_SHAPE_SK_BOUNDING, XCB_CLIP_ORDERING_YX_BANDED,
                             pane.window, 0, 0, static_cast<u32>(rows.size()), rows.data());
    }

    void Put(const Pane& pane) {
        const QImage& image = pane.image;
        constexpr int Rows = 32; // below every server's limit for one request
        for (int y = 0; y < image.height(); y += Rows) {
            const int rows = std::min(Rows, image.height() - y);
            xcb_put_image(c, XCB_IMAGE_FORMAT_Z_PIXMAP, pane.window, gc,
                          static_cast<u16>(image.width()), static_cast<u16>(rows), 0,
                          static_cast<s16>(y), 0, screen->root_depth,
                          static_cast<u32>(image.bytesPerLine() * rows), image.constScanLine(y));
        }
    }

    void Show(Pane& pane, QImage image, QRect place, int radius, int alpha) {
        pane.image = screen->root_depth == 30 ? image.convertToFormat(QImage::Format_RGB30)
                                              : std::move(image);
        pane.place = place;
        const std::array<u32, 5> at{static_cast<u32>(place.x()), static_cast<u32>(place.y()),
                                    static_cast<u32>(place.width()), static_cast<u32>(place.height()),
                                    XCB_STACK_MODE_ABOVE};
        xcb_configure_window(c, pane.window,
                             XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_WIDTH |
                                 XCB_CONFIG_WINDOW_HEIGHT | XCB_CONFIG_WINDOW_STACK_MODE,
                             at.data());
        Round(pane, radius);
        Alpha(pane, alpha);
        xcb_map_window(c, pane.window);
        Put(pane);
        pane.shown = true;
    }

    void Hide(Pane& pane) {
        if (pane.shown) xcb_unmap_window(c, pane.window);
        pane.shown = false;
        pane.place = {};
    }

    void Events() {
        while (auto* const e = xcb_poll_for_event(c)) {
            if ((e->response_type & 0x7F) == XCB_EXPOSE) {
                const auto* const expose = reinterpret_cast<const xcb_expose_event_t*>(e);
                for (const Pane& pane : panes) {
                    if (pane.window == expose->window && pane.shown && expose->count == 0) Put(pane);
                }
            }
            std::free(e);
        }
    }
};

QImage Blank(int width, int height) {
    QImage image{std::max(width, 1), std::max(height, 1), QImage::Format_RGB32};
    image.fill(Ground);
    return image;
}

} // Anonymous namespace

MouseOverlay::MouseOverlay(const Keys& keys) {
    FillTexts(keys);
    thread = std::thread{[this] { Run(); }};
}

MouseOverlay::~MouseOverlay() {
    {
        std::scoped_lock lock{mutex};
        stop = true;
    }
    wake.notify_all();
    thread.join();
}

void MouseOverlay::Message(const std::string& utf8, int bars_, u32 ms, const Rect& picture) {
    {
        std::scoped_lock lock{mutex};
        text = QString::fromStdString(utf8).toStdWString();
        bars = bars_;
        text_picture = picture;
        until = Milliseconds() + ms;
        new_text = true;
    }
    wake.notify_all();
}

void MouseOverlay::Show(const State& now) {
    std::scoped_lock lock{mutex};
    state = now;
}

void MouseOverlay::Run() {
    Panes x;
    if (!x.Open()) return;
    while (true) {
        State now_state;
        std::wstring now_text;
        Rect at{};
        int lit = -1;
        bool draw_text = false;
        u32 end = 0;
        {
            std::unique_lock lock{mutex};
            const bool fading = x.panes[0].shown;
            wake.wait_for(lock, std::chrono::milliseconds{fading ? 30 : 250},
                          [this] { return stop || new_text; });
            if (stop) break;
            now_state = state;
            end = until;
            if (std::exchange(new_text, false)) {
                draw_text = true;
                now_text = text;
                at = text_picture;
                lit = bars;
            }
        }
        if (xcb_connection_has_error(x.c)) break;
        const u32 now = Milliseconds();

        if (draw_text) {
            const int h = std::max(static_cast<int>(at.bottom - at.top) / 14, 20);
            const QString line = QString::fromStdWString(now_text);
            const QFont wide = Font(h * 38 / 100), font = lit > 0 ? Font(h * 36 / 100) : wide;
            const int w = std::max(h * 6, QFontMetrics{wide}.horizontalAdvance(line) + h);
            QImage image = Blank(w, h);
            {
                QPainter painter{&image};
                painter.setFont(font);
                painter.setPen(QColor{Text});
                painter.drawText(QRect{0, 0, w, lit > 0 ? h * 66 / 100 : h}, Qt::AlignCenter, line);
                for (int i = 0, step = w / (Stages + 4); lit > 0 && i < Stages; ++i) {
                    painter.fillRect(QRect{QPoint{step * 2 + i * step + 2, h * 72 / 100},
                                           QPoint{step * 3 + i * step - 3, h * 84 / 100}},
                                     QColor{i < lit ? Accent : Unlit});
                }
            }
            x.Show(x.panes[0], std::move(image),
                   {static_cast<int>(at.left + at.right - w) / 2,
                    static_cast<int>(at.top + (at.bottom - at.top) / 12), w, h},
                   h / 6, 225);
        } else if (x.panes[0].shown) {
            const int left = static_cast<int>(end - now);
            if (left <= -250) {
                x.Hide(x.panes[0]);
            } else if (left < 0) {
                x.Alpha(x.panes[0], 225 * (250 + left) / 250);
            }
        }

        const Rect& r = now_state.picture;
        const int height = static_cast<int>(r.bottom - r.top), width = static_cast<int>(r.right - r.left);
        // The strip of keys until Link is first controlled, while somebody is there.
        if (now_state.active && now_state.strip && !now_state.help && now - now_state.used < 8000) {
            const int h = std::max(height / 22, 20), k = h * 64 / 100;
            const QFont font = Font(k * 62 / 100);
            const QFontMetrics size{font};
            const int w = Line(nullptr, size, strip, 0, 0, k) + h;
            const QRect place{static_cast<int>(r.left) + (width - w) / 2,
                              static_cast<int>(r.top) + height / 90, w, h};
            if (place != x.panes[1].place) {
                QImage image = Blank(w, h);
                {
                    QPainter painter{&image};
                    painter.setRenderHint(QPainter::Antialiasing);
                    painter.setFont(font);
                    Line(&painter, size, strip, h / 2, (h - k) / 2, k);
                }
                x.Show(x.panes[1], std::move(image), place, h / 6, 225);
            }
        } else {
            x.Hide(x.panes[1]);
        }
        // The panel with every key.
        if (now_state.active && now_state.help) {
            const int h = height * 62 / 100, w = width * 66 / 100;
            const QRect place{static_cast<int>(r.left) + (width - w) / 2,
                              static_cast<int>(r.top) + (height - h) / 2, w, h};
            if (place != x.panes[2].place) {
                QImage image = Blank(w, h);
                {
                    const int lines = static_cast<int>(rows.size()) / 2;
                    const int row = h / (lines + 2), k = row * 68 / 100;
                    QPainter painter{&image};
                    painter.setRenderHint(QPainter::Antialiasing);
                    const QFont font = Font(k * 62 / 100);
                    const QFontMetrics size{font};
                    painter.setFont(font);
                    painter.setPen(QColor{Accent});
                    painter.drawText(QRect{0, 0, w, row * 3 / 2}, Qt::AlignCenter,
                                     QString::fromStdWString(title));
                    for (int i = 0; i < lines * 2; ++i) {
                        const int key = w * (i % 2 ? 44 : 3) / 100, what = w * (i % 2 ? 64 : 22) / 100;
                        const int y = row * 3 / 2 + i / 2 * row;
                        const auto& [cap, does] = rows[static_cast<size_t>(i)];
                        Line(&painter, size, cap, key, y, k);
                        Line(&painter, size, does, what, y, k);
                    }
                }
                x.Show(x.panes[2], std::move(image), place, h < 200 ? h / 6 : 12, 238);
            }
        } else {
            x.Hide(x.panes[2]);
        }
        x.Events();
        xcb_flush(x.c);
    }
}

} // namespace Ember
