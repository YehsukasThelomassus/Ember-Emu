// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QColor>
#include <QString>

// Ember's look: warm charcoal and one flame orange, the colours of the website. Every colour of
// the program's own windows is in this one table. style.qss names them as @name.
namespace EmberTheme {

inline const QColor Ground{0x14, 0x0f, 0x0d};        ///< the window
inline const QColor Rail{0x0e, 0x0a, 0x08};          ///< the left rail and the status bar
inline const QColor Raised{0x21, 0x18, 0x14};        ///< menus, cards
inline const QColor Field{0x1b, 0x13, 0x10};         ///< text fields and lists
inline const QColor Button{0x29, 0x1e, 0x19};
inline const QColor ButtonHover{0x36, 0x28, 0x21};
inline const QColor ButtonPressed{0x40, 0x2f, 0x26};
inline const QColor Line{0x3d, 0x2c, 0x24};
inline const QColor LineSoft{0x2c, 0x20, 0x1a};
inline const QColor LineHover{0x5f, 0x45, 0x38};
inline const QColor Scroll{0x45, 0x33, 0x2a};
inline const QColor Text{0xf8, 0xeb, 0xe2};
inline const QColor TextSoft{0xdc, 0xc9, 0xbd};
inline const QColor TextSecondary{0xb3, 0x9f, 0x93};
inline const QColor TextDisabled{0x73, 0x60, 0x55};
inline const QColor IconIdle{0x9a, 0x84, 0x78};
inline const QColor Accent{0xff, 0x8a, 0x4c};
inline const QColor AccentHover{0xff, 0xa2, 0x6e};
inline const QColor AccentPressed{0xee, 0x6f, 0x30};
inline const QColor AccentDeep{0xff, 0x5a, 0x1f};    ///< the lower end of the flame's gradient
inline const QColor AccentLight{0xff, 0xb0, 0x2e};   ///< its upper end
inline const QColor OnAccent{0x1c, 0x0a, 0x04};      ///< text and icons on the accent
inline const QColor Selected{0x46, 0x28, 0x1b};
inline const QColor SelectedPressed{0x5a, 0x33, 0x22};
inline const QColor Checked{0x30, 0x1c, 0x13};
inline const QColor Warning{0xff, 0xd1, 0x66};
inline const QColor Error{0xff, 0x7d, 0x92};         ///< pink rather than red: orange is the accent
inline const QColor Shadow{0x06, 0x04, 0x03};

/// The same colour, see-through (0 to 255).
[[nodiscard]] QColor Alpha(const QColor& color, int alpha);

/// Puts the colours in place of the @names of a stylesheet. An unknown name is logged and left.
[[nodiscard]] QString Fill(const QString& css);

} // namespace EmberTheme
