// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/ember_mouse_layout.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <system_error>
#include <vector>

#include "common/fs/atomic_file.h"

namespace Ember {
namespace {

using namespace Settings::NativeButton;

constexpr std::string_view Empty = "[empty]"; // ParamPackage's word for "not bound"
constexpr std::string_view Header = "Ember: Player 1's bindings before the keyboard and mouse layout";

std::string Key(int code) {
    return "engine:keyboard,code:" + std::to_string(code) + ",toggle:0";
}

/// InputCommon::MouseButton: 0 left, 1 right, 2 wheel, 3 back side button, 4 forward side button.
std::string Mouse(int button) {
    return "engine:mouse,button:" + std::to_string(button) + ",toggle:0";
}

/// A binding inside a binding (ParamPackage's escapes).
std::string Inside(const std::string& binding) {
    std::string out;
    for (const char c : binding) {
        out += c == ':' ? "$0" : c == ',' ? "$1" : c == '$' ? "$2" : std::string{c};
    }
    return out;
}

void PutMouseButtons(Bindings& to) {
    to.buttons[Y] = Mouse(0);
    to.buttons[ZR] = Mouse(1);
    to.buttons[RStick] = Mouse(2);
    to.buttons[ZL] = Mouse(3);
    to.buttons[B] = Mouse(4);
}

std::vector<std::string_view> Parts(std::string_view binding) {
    std::vector<std::string_view> parts;
    for (size_t start = 0; start <= binding.size();) {
        const size_t end = std::min(binding.find(',', start), binding.size());
        parts.push_back(binding.substr(start, end - start));
        start = end + 1;
    }
    std::ranges::sort(parts);
    return parts;
}

} // Anonymous namespace

Bindings RecommendedLayout(const std::function<int(int)>& key_at) {
    Bindings layout;
    const auto key = [&](int place) { return Key(key_at(place)); };
    layout.buttons[A] = key(PlaceShift);
    layout.buttons[X] = key(PlaceSpace);
    PutMouseButtons(layout);
    layout.buttons[L] = key(PlaceQ);
    layout.buttons[R] = key(PlaceE);
    layout.buttons[DUp] = key(Place1);
    layout.buttons[DLeft] = key(Place2);
    layout.buttons[DRight] = key(Place3);
    layout.buttons[DDown] = key(Place4);
    layout.buttons[Plus] = key(PlaceTab);
    layout.buttons[Minus] = key(PlaceC);
    layout.buttons[LStick] = key(PlaceH);
    // No modifier key for walking: Shift is A here.
    layout.sticks[Settings::NativeAnalog::LStick] =
        "engine:analog_from_button,up:" + Inside(key(PlaceW)) + ",down:" + Inside(key(PlaceS)) +
        ",left:" + Inside(key(PlaceA)) + ",right:" + Inside(key(PlaceD));
    layout.sticks[Settings::NativeAnalog::RStick] = Empty; // the mouse
    return layout;
}

Bindings MouseButtonsOnly(Bindings bindings, const std::optional<PadButtons>& pad,
                          const Bindings& recommended) {
    PutMouseButtons(bindings);
    const auto free = [&](int button, const std::string PadButtons::*own) {
        if (PointsAtHelper(bindings.buttons[button])) {
            bindings.buttons[button] =
                pad && !((*pad).*own).empty() ? (*pad).*own : recommended.buttons[button];
        }
    };
    free(A, &PadButtons::a);
    free(X, &PadButtons::x);
    free(Plus, &PadButtons::plus);
    free(DUp, &PadButtons::up);
    free(DDown, &PadButtons::down);
    free(DLeft, &PadButtons::left);
    free(DRight, &PadButtons::right);
    auto& right = bindings.sticks[Settings::NativeAnalog::RStick];
    if (PointsAtHelper(right)) {
        right = Empty;
    }
    return bindings;
}

bool PointsAtHelper(std::string_view binding) {
    return binding.find("engine:cemuhookudp") != std::string_view::npos &&
           binding.find("port:26760") != std::string_view::npos &&
           binding.find("7f000001") != std::string_view::npos;
}

bool HelperServes(std::string_view program) {
    // mc_is_emulator() in the helper's mouse_capture.h
    static constexpr std::array<std::string_view, 9> names{
        "lichii", "fritchii", "eden", "yuzu", "citron", "sudachi", "suyu", "torzu", "eglantine"};
    std::string lower{program};
    std::ranges::transform(lower, lower.begin(), [](char c) {
        return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    });
    return std::ranges::any_of(names, [&](std::string_view name) { return lower.starts_with(name); });
}

bool UsesKeyboard(const Bindings& bindings) {
    const auto keyboard = [](const std::string& binding) {
        return binding.find("keyboard") != std::string::npos;
    };
    return std::ranges::any_of(bindings.buttons, keyboard) ||
           std::ranges::any_of(bindings.sticks, keyboard);
}

bool SameButtons(const Bindings& a, const Bindings& b) {
    return std::ranges::equal(a.buttons, b.buttons, [](const std::string& x, const std::string& y) {
        return Parts(x) == Parts(y);
    });
}

std::string WriteBindings(const Bindings& bindings) {
    std::string text{Header};
    text += '\n';
    for (const auto& binding : bindings.buttons) text += binding + '\n';
    for (const auto& binding : bindings.sticks) text += binding + '\n';
    return text + "end\n";
}

std::optional<Bindings> ReadBindings(std::string_view text) {
    std::vector<std::string> lines;
    for (size_t start = 0; start < text.size();) {
        const size_t end = std::min(text.find('\n', start), text.size());
        std::string line{text.substr(start, end - start)};
        if (line.ends_with('\r')) line.pop_back();
        lines.push_back(std::move(line));
        start = end + 1;
    }
    Bindings bindings;
    const size_t count = bindings.buttons.size() + bindings.sticks.size();
    if (lines.size() != count + 2 || lines.front() != Header || lines.back() != "end") {
        return std::nullopt;
    }
    std::copy_n(lines.begin() + 1, bindings.buttons.size(), bindings.buttons.begin());
    std::copy_n(lines.begin() + 1 + static_cast<std::ptrdiff_t>(bindings.buttons.size()),
                bindings.sticks.size(), bindings.sticks.begin());
    return bindings;
}

BindingsBackup::BindingsBackup(std::filesystem::path folder)
    : file{folder / "ember-bindings.txt"}, older{folder / "ember-bindings-older.txt"} {}

bool BindingsBackup::Keep(const Bindings& current, const Bindings& layout) const {
    if (current == layout) {
        return true;
    }
    if (const auto kept = Load()) {
        if (*kept == current) {
            return true;
        }
        // Mostly the layout's buttons: the player changed a few of its keys.
        const auto same = [&] {
            size_t n = 0;
            for (size_t i = 0; i < Bindings::Buttons; ++i) {
                n += Parts(current.buttons[i]) == Parts(layout.buttons[i]);
            }
            return n;
        }();
        if (same * 2 > Bindings::Buttons) {
            return Common::FS::ReplaceFileContents(older, WriteBindings(current));
        }
        if (!Common::FS::ReplaceFileContents(older, WriteBindings(*kept))) {
            return false;
        }
    }
    return Common::FS::ReplaceFileContents(file, WriteBindings(current));
}

std::optional<Bindings> BindingsBackup::Load() const {
    std::ifstream in{file, std::ios::binary};
    if (!in) {
        return std::nullopt;
    }
    return ReadBindings(std::string{std::istreambuf_iterator<char>{in}, {}});
}

void BindingsBackup::Done() const {
    std::error_code error;
    std::filesystem::rename(file, older, error);
}

} // namespace Ember
