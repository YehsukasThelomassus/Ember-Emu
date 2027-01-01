// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include "common/settings_input.h"

// The ready-made keyboard and mouse layout for Ocarina of Time and the way back to the player's own
// bindings. The layout is the one the ZeldaMouse helper's README recommends. No Qt, no Windows
// (tests/yuzu/ember_mouse.cpp); ember_mouse.cpp puts the result into Player 1.
namespace Ember {

/// Player 1's buttons (up to the d-pad) and sticks, as the settings hold them.
struct Bindings {
    static constexpr size_t Buttons = Settings::NativeButton::DDown + 1;
    std::array<std::string, Buttons> buttons;
    std::array<std::string, Settings::NativeAnalog::NumAnalogs> sticks;
    bool operator==(const Bindings&) const = default;
};

/// Places on the keyboard (scan codes, set 1).
enum Place : int {
    Place1 = 0x02, Place2 = 0x03, Place3 = 0x04, Place4 = 0x05,
    PlaceTab = 0x0F, PlaceQ = 0x10, PlaceW = 0x11, PlaceE = 0x12,
    PlaceA = 0x1E, PlaceS = 0x1F, PlaceD = 0x20, PlaceF = 0x21, PlaceH = 0x23, PlaceK = 0x25,
    PlaceShift = 0x2A, PlaceC = 0x2E, PlaceSpace = 0x39,
};

/// WASD, Shift A, Space X, left click Y, right click ZR, back side button ZL, forward side button
/// B, Q/E, 1234 the d-pad, Tab +, C -, wheel click and H the stick clicks. `key_at` gives the code
/// a key at a place sends on this keyboard, so the layout stays in place on other languages.
[[nodiscard]] Bindings RecommendedLayout(const std::function<int(int place)>& key_at);

/// For a keyboard that works as a gamepad, or keys of the player's own: only Y, ZR, ZL, B and the
/// right stick's click go to the mouse. Whatever still points at the helper program's network
/// controller moves too: A, X, + and the d-pad to `pad` (the gamepad's own) or else to the recommended keys,
/// and the right stick to nothing.
struct PadButtons {
    std::string a, x, plus, up, down, left, right;
};
[[nodiscard]] Bindings MouseButtonsOnly(Bindings current, const std::optional<PadButtons>& pad,
                                        const Bindings& recommended);
/// A binding of the helper program (a network controller on this PC, port 26760).
[[nodiscard]] bool PointsAtHelper(std::string_view binding);
/// Whether the helper program serves an emulator with this file name. It goes by how the name
/// starts and does not know "ember": its buttons then never arrive, though it is running.
[[nodiscard]] bool HelperServes(std::string_view program);
[[nodiscard]] bool UsesKeyboard(const Bindings& bindings);
/// The same buttons, whatever order a settings page wrote their parts in.
[[nodiscard]] bool SameButtons(const Bindings& a, const Bindings& b);

/// The player's bindings from before, in a text file of their own.
class BindingsBackup {
public:
    explicit BindingsBackup(std::filesystem::path folder);

    /// Before a layout replaces `current`. Nothing is lost: with a backup already there, bindings
    /// that are only a changed version of the layout do not take its place but go to the "older"
    /// file; others (a controller bound since) take its place, and it becomes the older one.
    /// False: nothing could be written, so nothing may be replaced.
    [[nodiscard]] bool Keep(const Bindings& current, const Bindings& layout) const;
    [[nodiscard]] std::optional<Bindings> Load() const;
    /// The bindings are back: the backup becomes the older one.
    void Done() const;

private:
    std::filesystem::path file, older;
};

[[nodiscard]] std::string WriteBindings(const Bindings& bindings);
[[nodiscard]] std::optional<Bindings> ReadBindings(std::string_view text);

} // namespace Ember
