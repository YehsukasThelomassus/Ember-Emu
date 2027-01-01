// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/ember_theme.h"

#include <array>
#include <utility>

#include <QApplication>
#include <QBuffer>
#include <QFile>
#include <QFont>
#include <QFontDatabase>
#include <QIcon>
#include <QImageReader>
#include <QLatin1String>
#include <QPalette>
#include <QPixmap>
#include <QProxyStyle>
#include <QStringView>
#include <QStyleFactory>

#include "common/logging.h"
#include "yuzu/fritchii/fritchii_ui.h"

namespace EmberTheme {

QColor Alpha(const QColor& color, int alpha) {
    QColor out = color;
    out.setAlpha(alpha);
    return out;
}

QString Fill(const QString& css) {
    static const std::array<std::pair<QLatin1String, QColor>, 27> names{{
        {QLatin1String{"ground"}, Ground},
        {QLatin1String{"rail"}, Rail},
        {QLatin1String{"raised"}, Raised},
        {QLatin1String{"field"}, Field},
        {QLatin1String{"button"}, Button},
        {QLatin1String{"button-hover"}, ButtonHover},
        {QLatin1String{"button-pressed"}, ButtonPressed},
        {QLatin1String{"line"}, Line},
        {QLatin1String{"line-soft"}, LineSoft},
        {QLatin1String{"line-hover"}, LineHover},
        {QLatin1String{"scroll"}, Scroll},
        {QLatin1String{"text"}, Text},
        {QLatin1String{"text-soft"}, TextSoft},
        {QLatin1String{"text-secondary"}, TextSecondary},
        {QLatin1String{"text-disabled"}, TextDisabled},
        {QLatin1String{"accent"}, Accent},
        {QLatin1String{"accent-hover"}, AccentHover},
        {QLatin1String{"accent-pressed"}, AccentPressed},
        {QLatin1String{"accent-deep"}, AccentDeep},
        {QLatin1String{"accent-light"}, AccentLight},
        {QLatin1String{"on-accent"}, OnAccent},
        {QLatin1String{"selected"}, Selected},
        {QLatin1String{"selected-pressed"}, SelectedPressed},
        {QLatin1String{"checked"}, Checked},
        {QLatin1String{"warning"}, Warning},
        {QLatin1String{"error"}, Error},
        {QLatin1String{"shadow"}, Shadow},
    }};
    const auto in_name = [](QChar c) {
        return c == QLatin1Char('-') || (c >= QLatin1Char('a') && c <= QLatin1Char('z'));
    };
    QString out;
    out.reserve(css.size() + css.size() / 8);
    for (qsizetype i = 0; i < css.size();) {
        if (css[i] != QLatin1Char('@')) {
            out += css[i++];
            continue;
        }
        qsizetype end = i + 1;
        while (end < css.size() && in_name(css[end])) {
            ++end;
        }
        const QStringView name = QStringView{css}.mid(i + 1, end - i - 1);
        bool found = false;
        for (const auto& [known, color] : names) {
            if (name == known) {
                out += color.name();
                found = true;
                break;
            }
        }
        if (!found) {
            LOG_ERROR(Frontend, "The theme has no colour named '{}'", name.toString().toStdString());
            out += QStringView{css}.mid(i, end - i);
        }
        i = end;
    }
    return out;
}

} // namespace EmberTheme

// Declared in fritchii_ui.h. Kept here, apart from the emulator: tools/ember/preview shows the look
// without building all of it.
namespace FritchiiUi {
namespace {

using namespace EmberTheme;

QPalette EmberPalette() {
    QPalette p;
    p.setColor(QPalette::Window, Ground);
    p.setColor(QPalette::WindowText, Text);
    p.setColor(QPalette::Base, Field);
    p.setColor(QPalette::AlternateBase, Raised);
    p.setColor(QPalette::Text, Text);
    p.setColor(QPalette::Button, EmberTheme::Button);
    p.setColor(QPalette::ButtonText, Text);
    p.setColor(QPalette::BrightText, Text);
    p.setColor(QPalette::ToolTipBase, Button);
    p.setColor(QPalette::ToolTipText, Text);
    p.setColor(QPalette::PlaceholderText, IconIdle);
    p.setColor(QPalette::Highlight, Accent);
    p.setColor(QPalette::HighlightedText, OnAccent);
    p.setColor(QPalette::Link, Accent);
    p.setColor(QPalette::LinkVisited, Accent);
    p.setColor(QPalette::Light, Scroll);
    p.setColor(QPalette::Midlight, ButtonHover);
    p.setColor(QPalette::Mid, LineSoft);
    p.setColor(QPalette::Dark, Rail);
    p.setColor(QPalette::Shadow, EmberTheme::Shadow);
    for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) {
        p.setColor(QPalette::Disabled, role, TextDisabled);
    }
    return p;
}

/// Fusion without the always-on mnemonic underlines.
class EmberStyle final : public QProxyStyle {
public:
    EmberStyle() : QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion"))) {}
    int styleHint(StyleHint hint, const QStyleOption* option, const QWidget* widget,
                  QStyleHintReturn* data) const override {
        if (hint == SH_UnderlineShortcut) {
            return 0;
        }
        return QProxyStyle::styleHint(hint, option, widget, data);
    }
};

QPixmap RenderSvg(QByteArray svg, const QColor& color, int px) {
    svg.replace("currentColor", color.name().toLatin1());
    QBuffer buffer(&svg);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer, "svg");
    const qreal ratio = qApp->devicePixelRatio();
    reader.setScaledSize(QSize(px, px) * ratio);
    QPixmap pixmap = QPixmap::fromImage(reader.read());
    pixmap.setDevicePixelRatio(ratio);
    return pixmap;
}

} // namespace

bool ApplyTheme() {
    if (!Enabled()) {
        return false;
    }
    static bool once = false;
    if (!once) {
        once = true;
        QFontDatabase::addApplicationFont(QStringLiteral(":/fritchii/fonts/Inter-Regular.ttf"));
        QFontDatabase::addApplicationFont(QStringLiteral(":/fritchii/fonts/Inter-Medium.ttf"));
        QApplication::setStyle(new EmberStyle);
    }
    QFont font(QStringLiteral("Inter"));
    font.setPixelSize(14);
    QApplication::setFont(font);
    QApplication::setPalette(EmberPalette());
    // Folder and refresh icons come from the dark icon set.
    QIcon::setThemeName(QStringLiteral("colorful_dark"));

    QFile qss(QStringLiteral(":/fritchii/style.qss"));
    if (qss.open(QFile::ReadOnly | QFile::Text)) {
        qApp->setStyleSheet(Fill(QString::fromUtf8(qss.readAll())));
    }
    return true;
}

QIcon IconTinted(const QString& name, const QColor& color, int px) {
    QFile file(QStringLiteral(":/fritchii/icons/%1.svg").arg(name));
    if (!file.open(QFile::ReadOnly)) {
        return {};
    }
    return QIcon(RenderSvg(file.readAll(), color, px));
}

QIcon Icon(const QString& name, int px) {
    QFile file(QStringLiteral(":/fritchii/icons/%1.svg").arg(name));
    if (!file.open(QFile::ReadOnly)) {
        return {};
    }
    const QByteArray svg = file.readAll();
    QIcon icon;
    const QPixmap idle = RenderSvg(svg, IconIdle, px);
    const QPixmap hover = RenderSvg(svg, Text, px);
    const QPixmap on = RenderSvg(svg, Accent, px);
    icon.addPixmap(idle, QIcon::Normal, QIcon::Off);
    icon.addPixmap(hover, QIcon::Active, QIcon::Off);
    icon.addPixmap(on, QIcon::Normal, QIcon::On);
    icon.addPixmap(on, QIcon::Active, QIcon::On);
    return icon;
}

QIcon Glyph(const QString& name, unsigned rgb, int px) {
    QFile file(QStringLiteral(":/fritchii/icons/%1.svg").arg(name));
    if (!file.open(QFile::ReadOnly)) {
        return {};
    }
    return QIcon(RenderSvg(file.readAll(), QColor::fromRgb(rgb), px));
}

const char* LoadingBarStyle() {
    static const QByteArray style = Fill(QStringLiteral(R"(
QProgressBar {
  background-color: rgba(255, 255, 255, 30);
  border: none;
  border-radius: 3px;
  max-height: 6px;
}
QProgressBar::chunk {
  background-color: @accent;
  border-radius: 3px;
})")).toUtf8();
    return style.constData();
}

} // namespace FritchiiUi
