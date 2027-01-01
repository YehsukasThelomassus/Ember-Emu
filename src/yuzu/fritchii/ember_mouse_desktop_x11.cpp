// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

// The X11 side of mouse and keyboard play. It has a connection of its own, through xcb: there a
// window that is gone is an answer like any other, while Xlib would end the program.
// The mouse's counts are XInput 2's raw values, before any acceleration. XWayland fills them from
// the compositor's relative pointer, and turns the warps of a hidden pointer into a pointer lock.

#include "yuzu/fritchii/ember_mouse_desktop.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include <poll.h>

#include <xcb/xcb.h>
#include <xcb/xinput.h>

namespace Ember {
namespace {

struct Freed {
    void operator()(void* memory) const {
        std::free(memory);
    }
};
template <typename T>
using Reply = std::unique_ptr<T, Freed>;

/// Key codes: the kernel's + 8. For the main block the kernel's are the places (scan codes, set 1).
constexpr int Base = 8;
constexpr int KeyEsc = 1, KeyEnter = 28, KeyLeftCtrl = 29, KeyLeftShift = 42, KeyRightShift = 54,
              KeyLeftAlt = 56, KeypadEnter = 96, KeyRightCtrl = 97, KeyRightAlt = 100, KeyUp = 103,
              KeyPageUp = 104, KeyLeft = 105, KeyRight = 106, KeyDown = 108, KeyPageDown = 109,
              KeyF13 = 183, KeyF14 = 184;

/// How often the server is asked for keys, pointer and focus while the game has the mouse. Its
/// movements come by themselves.
constexpr u32 AskEvery = 4;

xcb_screen_t* Screen(xcb_connection_t* connection, int number) {
    auto it = xcb_setup_roots_iterator(xcb_get_setup(connection));
    for (; number > 0 && it.rem > 1; --number) {
        xcb_screen_next(&it);
    }
    return it.data;
}

} // Anonymous namespace

struct Desktop::Own {
    std::function<void(int, int)> moved;
    xcb_connection_t* connection{};
    xcb_window_t root{};
    u16 screen_width{}, screen_height{};
    u8 xinput{};

    bool held{};
    std::array<u8, 32> keys{};
    std::optional<Point> pointer;
    bool click{};
    xcb_window_t focus{};
    u32 asked{};
    double rest_x{}, rest_y{};

    struct Seen { ///< whether a window has the focus
        xcb_window_t window, focus;
        bool front;
        u32 when;
    };
    std::array<Seen, 2> seen{}; // the picture and the game list
    size_t next_seen{};

    /// A pointing device that says where it is instead of how far it moved (tablets, virtual
    /// machines): its range, and where it was.
    struct Axis {
        bool absolute{}, known{};
        double least{}, range{1}, last{};
    };
    std::unordered_map<u16, std::array<Axis, 2>> devices;

    template <typename Ask, typename Get, typename... Args>
    auto Ask1(Ask ask, Get get, Args... args) {
        auto* const reply = get(connection, ask(connection, args...), nullptr);
        return Reply<std::remove_pointer_t<decltype(reply)>>{reply};
    }

    void Refresh() {
        // All three at once: one way to the server and back.
        const auto keymap = xcb_query_keymap(connection);
        const auto place = xcb_query_pointer(connection, root);
        const auto input_focus = xcb_get_input_focus(connection);
        if (Reply<xcb_query_keymap_reply_t> r{xcb_query_keymap_reply(connection, keymap, nullptr)}) {
            std::copy_n(r->keys, keys.size(), keys.begin());
        }
        pointer.reset();
        click = false;
        if (Reply<xcb_query_pointer_reply_t> r{xcb_query_pointer_reply(connection, place, nullptr)}) {
            click = r->mask & XCB_BUTTON_MASK_1;
            if (r->same_screen) pointer = Point{r->root_x, r->root_y};
        }
        focus = 0;
        if (Reply<xcb_get_input_focus_reply_t> r{
                xcb_get_input_focus_reply(connection, input_focus, nullptr)}) {
            focus = r->focus;
        }
        asked = Milliseconds();
    }

    /// The window and everything it is a part of, without the root.
    std::vector<xcb_window_t> Line(xcb_window_t window) {
        std::vector<xcb_window_t> line;
        while (window && window != root && line.size() < 32) {
            line.push_back(window);
            const auto r = Ask1(xcb_query_tree, xcb_query_tree_reply, window);
            window = r ? r->parent : 0;
        }
        return line;
    }

    std::array<Axis, 2>& Device(u16 id) {
        const auto [it, fresh] = devices.try_emplace(id);
        if (!fresh) return it->second;
        const auto r = Ask1(xcb_input_xi_query_device, xcb_input_xi_query_device_reply, id);
        if (!r) return it->second;
        for (auto info = xcb_input_xi_query_device_infos_iterator(r.get()); info.rem;
             xcb_input_xi_device_info_next(&info)) {
            for (auto c = xcb_input_xi_device_info_classes_iterator(info.data); c.rem;
                 xcb_input_device_class_next(&c)) {
                if (c.data->type != XCB_INPUT_DEVICE_CLASS_TYPE_VALUATOR) continue;
                const auto& v = *reinterpret_cast<const xcb_input_valuator_class_t*>(c.data);
                if (v.number > 1) continue;
                it->second[v.number] = {.absolute = v.mode == XCB_INPUT_VALUATOR_MODE_ABSOLUTE &&
                                                    v.max.integral > v.min.integral,
                                        .least = static_cast<double>(v.min.integral),
                                        .range = static_cast<double>(v.max.integral) - v.min.integral};
            }
        }
        return it->second;
    }

    void Read(const xcb_input_raw_motion_event_t* e) {
        const u32* const mask = xcb_input_raw_button_press_valuator_mask(e);
        const int words = xcb_input_raw_button_press_valuator_mask_length(e);
        const xcb_input_fp3232_t* value = xcb_input_raw_button_press_axisvalues_raw(e);
        if (words < 1) return;
        auto& axes = Device(e->sourceid);
        double by[2]{};
        for (u32 i = 0; i < 2; ++i) {
            if (!(mask[0] & (1U << i))) continue;
            double v = value->integral + value->frac / 4294967296.0;
            ++value;
            if (Axis& axis = axes[i]; axis.absolute) {
                const double at =
                    (v - axis.least) / axis.range * (i == 0 ? screen_width : screen_height);
                v = axis.known ? at - axis.last : 0;
                axis.last = at;
                axis.known = true;
            }
            by[i] = v;
        }
        if (!held) return;
        // Some devices count in parts; the rest waits for the next report.
        const double x = rest_x + by[0], y = rest_y + by[1];
        const int dx = static_cast<int>(std::trunc(x)), dy = static_cast<int>(std::trunc(y));
        rest_x = x - dx;
        rest_y = y - dy;
        if (dx != 0 || dy != 0) moved(dx, dy);
    }

    void Events() {
        while (Reply<xcb_generic_event_t> e{xcb_poll_for_event(connection)}) {
            if ((e->response_type & 0x7F) != XCB_GE_GENERIC) continue;
            const auto* const generic = reinterpret_cast<const xcb_ge_generic_event_t*>(e.get());
            if (generic->extension != xinput) continue;
            if (generic->event_type == XCB_INPUT_RAW_MOTION) {
                Read(reinterpret_cast<const xcb_input_raw_motion_event_t*>(e.get()));
            } else if (generic->event_type == XCB_INPUT_HIERARCHY) {
                devices.clear(); // a mouse came or went, and numbers are used again
            }
        }
    }

    void Select(bool on) {
        struct {
            xcb_input_event_mask_t head;
            u32 mask;
        } which{{XCB_INPUT_DEVICE_ALL_MASTER, 1},
                on ? u32{XCB_INPUT_XI_EVENT_MASK_RAW_MOTION} : 0U};
        xcb_input_xi_select_events(connection, root, 1, &which.head);
        which.head.deviceid = XCB_INPUT_DEVICE_ALL;
        which.mask = on ? u32{XCB_INPUT_XI_EVENT_MASK_HIERARCHY} : 0U;
        xcb_input_xi_select_events(connection, root, 1, &which.head);
        xcb_flush(connection);
    }
};

Desktop::Desktop(std::function<void(int, int)> moved) : own{std::make_unique<Own>()} {
    own->moved = std::move(moved);
    int number = 0;
    xcb_connection_t* const connection = xcb_connect(nullptr, &number);
    const auto* const extension = xcb_connection_has_error(connection)
                                      ? nullptr
                                      : xcb_get_extension_data(connection, &xcb_input_id);
    if (!extension || !extension->present) {
        xcb_disconnect(connection);
        return;
    }
    own->connection = connection;
    own->xinput = extension->major_opcode;
    // 2.1 and later send raw events also while another program has grabbed the pointer.
    (void)own->Ask1(xcb_input_xi_query_version, xcb_input_xi_query_version_reply, u16{2}, u16{2});
    const xcb_screen_t* const screen = Screen(connection, number);
    own->root = screen->root;
    own->screen_width = screen->width_in_pixels;
    own->screen_height = screen->height_in_pixels;
}

Desktop::~Desktop() {
    Hold(std::nullopt);
    if (own->connection) xcb_disconnect(own->connection);
}

void Desktop::Wait(bool held) {
    if (own->connection && xcb_connection_has_error(own->connection)) { // the server is gone
        xcb_disconnect(own->connection);
        own->connection = nullptr;
        own->keys = {};
        own->pointer.reset();
        own->click = own->held = false;
        own->focus = 0;
    }
    if (!held || !own->connection) {
        std::this_thread::sleep_for(std::chrono::milliseconds{20});
    } else {
        pollfd file{xcb_get_file_descriptor(own->connection), POLLIN, 0};
        (void)poll(&file, 1, 1);
    }
    if (!own->connection) return;
    own->Events();
    if (!held || Milliseconds() - own->asked >= AskEvery) {
        own->Refresh();
        own->Events(); // what came with the answers
    }
}

bool Desktop::DownAt(int code) {
    return code > 0 && code < 256 && (own->keys[static_cast<size_t>(code) / 8] >> (code % 8) & 1);
}

bool Desktop::Down(Key key) {
    const auto any = [this](auto... codes) { return (DownAt(codes + Base) || ...); };
    switch (key) {
    case Key::Alt: return any(KeyLeftAlt, KeyRightAlt);
    case Key::Ctrl: return any(KeyLeftCtrl, KeyRightCtrl);
    case Key::Shift: return any(KeyLeftShift, KeyRightShift);
    case Key::Esc: return any(KeyEsc);
    case Key::Up: return any(KeyUp);
    case Key::Right: return any(KeyRight);
    case Key::Down: return any(KeyDown);
    case Key::Left: return any(KeyLeft);
    case Key::Enter: return any(KeyEnter, KeypadEnter);
    case Key::Faster: return any(KeyPageUp, KeyF13);
    case Key::Slower: return any(KeyPageDown, KeyF14);
    case Key::Click: return own->click;
    }
    return false;
}

std::optional<Desktop::Rect> Desktop::Place(WindowId window) {
    if (!window || !own->connection) return std::nullopt;
    const auto id = static_cast<xcb_window_t>(window);
    const auto size = own->Ask1(xcb_get_geometry, xcb_get_geometry_reply, id);
    const auto at = own->Ask1(xcb_translate_coordinates, xcb_translate_coordinates_reply, id,
                              own->root, s16{0}, s16{0});
    if (!size || !at || !at->same_screen) return std::nullopt;
    return Rect{at->dst_x, at->dst_y, at->dst_x + size->width, at->dst_y + size->height};
}

bool Desktop::InFront(WindowId window) {
    const auto id = static_cast<xcb_window_t>(window);
    if (!id || !own->connection || own->focus <= XCB_INPUT_FOCUS_POINTER_ROOT) return false;
    const u32 now = Milliseconds();
    for (const auto& s : own->seen) {
        if (s.window == id && s.focus == own->focus && now - s.when < 200) return s.front;
    }
    // Both may be parts of one window: the window manager's frame, or the program's main window.
    const auto mine = own->Line(id), focused = own->Line(own->focus);
    const bool front = std::ranges::any_of(
        mine, [&](xcb_window_t part) { return std::ranges::find(focused, part) != focused.end(); });
    auto it = std::ranges::find(own->seen, id, &Own::Seen::window);
    if (it == own->seen.end()) {
        it = own->seen.begin() + static_cast<std::ptrdiff_t>(own->next_seen++ % own->seen.size());
    }
    *it = {id, own->focus, front, now};
    return front;
}

bool Desktop::InMenu(WindowId) {
    return false; // the program itself knows its menus, and frames take the focus or the pointer
}

int Desktop::Dpi(WindowId) {
    return 96;
}

std::optional<Desktop::Point> Desktop::Pointer() {
    return own->pointer;
}

void Desktop::Hold(const std::optional<Rect>& picture) {
    if (!own->connection) return;
    if (!picture) {
        if (std::exchange(own->held, false)) own->Select(false);
        return;
    }
    if (!own->held) {
        own->held = true;
        own->rest_x = own->rest_y = 0;
        own->devices.clear();
        own->Select(true);
    }
    const Point middle{(picture->left + picture->right) / 2, (picture->top + picture->bottom) / 2};
    if (own->pointer && own->pointer->x == middle.x && own->pointer->y == middle.y) return;
    // The raw counts do not include this. No grab: the clicks must reach the program's window.
    xcb_warp_pointer(own->connection, XCB_NONE, own->root, 0, 0, 0, 0, static_cast<s16>(middle.x),
                     static_cast<s16>(middle.y));
    xcb_flush(own->connection);
    own->pointer = middle; // until the next look
}

int KeyCodeAt(int place) {
    return place + Base;
}

int CharacterAt(int place) {
    // A US keyboard from place 0 on, should the server not tell.
    static constexpr char UsKeys[] = "  1234567890-=  QWERTYUIOP[]  ASDFGHJKL;'` \\ZXCVBNM,./";
    const int fallback =
        place >= 0 && place < static_cast<int>(sizeof(UsKeys)) - 1 ? UsKeys[place] : ' ';
    xcb_connection_t* const connection = xcb_connect(nullptr, nullptr);
    int found = fallback;
    if (!xcb_connection_has_error(connection)) {
        const auto code = static_cast<xcb_keycode_t>(KeyCodeAt(place));
        const xcb_window_t root = Screen(connection, 0)->root;
        const auto ask_keys = xcb_get_keyboard_mapping(connection, code, 1);
        const auto ask_state = xcb_query_pointer(connection, root);
        const Reply<xcb_get_keyboard_mapping_reply_t> keys{
            xcb_get_keyboard_mapping_reply(connection, ask_keys, nullptr)};
        const Reply<xcb_query_pointer_reply_t> state{
            xcb_query_pointer_reply(connection, ask_state, nullptr)};
        if (keys) {
            // Two signs for each of the first two languages; the one in use comes first.
            const xcb_keysym_t* const signs = xcb_get_keyboard_mapping_keysyms(keys.get());
            const int count = xcb_get_keyboard_mapping_keysyms_length(keys.get());
            const int language = state && (state->mask >> 13 & 3) == 1 ? 1 : 0;
            for (const int at : {language * 2, 2 - language * 2}) {
                const xcb_keysym_t sign = at < count ? signs[at] : 0;
                if (sign > 0x20 && sign <= 0xFF && sign != 0x7F) { // Latin-1, as Qt numbers keys
                    const bool small = (sign >= 'a' && sign <= 'z') ||
                                       (sign >= 0xE0 && sign <= 0xFE && sign != 0xF7);
                    found = static_cast<int>(small ? sign - 0x20 : sign);
                    break;
                }
            }
        }
    }
    xcb_disconnect(connection);
    return found;
}

u32 Milliseconds() {
    return static_cast<u32>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                std::chrono::steady_clock::now().time_since_epoch())
                                .count());
}

} // namespace Ember
