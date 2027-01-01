// SPDX-FileCopyrightText: Copyright 2026 exgde
// SPDX-FileCopyrightText: Copyright 2026 YehsukasThelomassus
// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later AND MIT

#include "yuzu/fritchii/ember_mouse_overlay.h"

namespace Ember {

// The texts for every system. [text] is drawn as a key.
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

} // namespace Ember
