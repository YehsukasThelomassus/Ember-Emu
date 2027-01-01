// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include <iostream>

#include <QApplication>
#include <QBuffer>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QSlider>
#include <QStandardItemModel>
#include <QStatusBar>
#include <QTabWidget>
#include <QTimer>

#include "qt_common/game_list/game_list_p.h"
#include "yuzu/fritchii/fritchii_ui.h"
#include "yuzu/fritchii/home.h"
#include "yuzu/fritchii/saves_window.h"

// The rest of the program, as far as these windows call it.
namespace FritchiiUi {
bool Enabled() {
    return true;
}
void OpenIssues() {}
void OpenDonate() {}
void ShowSavesWindow(QWidget*, const std::function<bool()>&) {}
} // namespace FritchiiUi

namespace {

/// A made-up cover: hills under a sky. No game's picture.
QPixmap Cover(const QColor& sky, const QColor& hill) {
    QPixmap pixmap(256, 256);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    QLinearGradient air(0, 0, 0, 256);
    air.setColorAt(0, sky);
    air.setColorAt(1, sky.lighter(165));
    painter.fillRect(pixmap.rect(), air);
    painter.setPen(Qt::NoPen);
    painter.setBrush(hill);
    painter.drawEllipse(-60, 150, 260, 220);
    painter.setBrush(hill.darker(135));
    painter.drawEllipse(90, 176, 280, 220);
    return pixmap;
}

void AddGame(QStandardItemModel& model, const QString& title, u64 id, const QPixmap& cover) {
    auto* item = new QStandardItem;
    item->setData(static_cast<int>(GameListItemType::Game), GameListItem::TypeRole);
    item->setData(title, GameListItemPath::TitleRole);
    item->setData(QStringLiteral("/games/%1").arg(title), GameListItemPath::FullPathRole);
    item->setData(QVariant::fromValue<qulonglong>(id), GameListItemPath::ProgramIdRole);
    QByteArray png;
    QBuffer buffer(&png);
    cover.save(&buffer, "PNG");
    item->setData(png, GameListItemPath::IconDataRole);
    model.appendRow(item);
}

QWidget* Named(QWidget* widget, const char* name) {
    widget->setObjectName(QLatin1String(name));
    return widget;
}

QWidget* Gallery() {
    auto* window = new QWidget;
    auto* grid = new QGridLayout(window);
    grid->setContentsMargins(28, 24, 28, 24);
    grid->setSpacing(18);
    grid->addWidget(Named(new QLabel(QStringLiteral("Set up Ocarina of Time for this PC")),
                          "FritchiiDialogTitle"), 0, 0, 1, 3);
    grid->addWidget(Named(new QLabel(QStringLiteral("The text of a dialog, one size up.")),
                          "FritchiiLead"), 1, 0, 1, 3);
    auto* choices = new QGroupBox(QStringLiteral("Choices"));
    auto* rows = new QVBoxLayout(choices);
    for (int i = 0; i < 3; ++i) {
        auto* radio = new QRadioButton(QStringLiteral("Choice %1").arg(i + 1));
        radio->setChecked(i == 0);
        rows->addWidget(radio);
    }
    for (int i = 0; i < 3; ++i) {
        auto* check = new QCheckBox(QStringLiteral("Switch %1").arg(i + 1));
        check->setChecked(i != 1);
        check->setEnabled(i != 2);
        rows->addWidget(check);
    }
    grid->addWidget(choices, 2, 0);
    auto* fields = new QGroupBox(QStringLiteral("Fields"));
    auto* column = new QVBoxLayout(fields);
    auto* combo = new QComboBox;
    combo->addItems({QStringLiteral("Vulkan"), QStringLiteral("OpenGL")});
    column->addWidget(combo);
    auto* edit = new QLineEdit;
    edit->setPlaceholderText(QStringLiteral("Search"));
    column->addWidget(edit);
    auto* slider = new QSlider(Qt::Horizontal);
    slider->setValue(60);
    column->addWidget(slider);
    auto* bar = new QProgressBar;
    bar->setValue(42);
    column->addWidget(bar);
    grid->addWidget(fields, 2, 1);
    auto* list = Named(new QListWidget, "selectorList");
    static_cast<QListWidget*>(list)->addItems(
        {QStringLiteral("General"), QStringLiteral("Graphics"), QStringLiteral("Controls")});
    static_cast<QListWidget*>(list)->setCurrentRow(1);
    grid->addWidget(list, 2, 2);
    auto* tabs = new QTabWidget;
    tabs->addTab(new QLabel(QStringLiteral("  A page with a <a href='#'>link</a>")),
                 QStringLiteral("Picture"));
    tabs->addTab(new QWidget, QStringLiteral("Advanced"));
    grid->addWidget(tabs, 3, 0, 1, 2);
    auto* buttons = new QHBoxLayout;
    buttons->addWidget(new QPushButton(QStringLiteral("Cancel")));
    auto* off = new QPushButton(QStringLiteral("Not now"));
    off->setEnabled(false);
    buttons->addWidget(off);
    auto* main = new QPushButton(QStringLiteral("Use these settings"));
    main->setDefault(true);
    buttons->addWidget(main);
    grid->addLayout(buttons, 4, 0, 1, 3);
    return window;
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    if (argc != 2) {
        std::cerr << "usage: ember_preview <folder>\n";
        return 2;
    }
    const QDir out(QString::fromLocal8Bit(argv[1]));
    FritchiiUi::ApplyTheme();
    int failed = 0;
    const auto shot = [&](QWidget& widget, const char* name) {
        QApplication::processEvents();
        if (!widget.grab().save(out.filePath(QString::fromLatin1(name)))) {
            ++failed;
        }
    };
    const auto home = [&](bool games, QSize size, const char* name,
                          const char* title = "The Legend of Zelda: Ocarina of Time") {
        QMainWindow window;
        window.setWindowIcon(QIcon(QStringLiteral(EMBER_ICON)));
        auto* central = new QWidget;
        auto* box = new QHBoxLayout(central);
        box->setContentsMargins(0, 0, 0, 0);
        box->setSpacing(0);
        window.setCentralWidget(central);
        auto* list = new QWidget(central);
        auto* placeholder = new QWidget(central);
        list->hide();
        placeholder->hide();
        QStandardItemModel model;
        if (games) {
            AddGame(model, QString::fromUtf8(title),
                    0x0400486024DEC000ULL, Cover(QColor(0x3c, 0x7f, 0xc4), QColor(0x3f, 0x8a, 0x4a)));
            AddGame(model, QStringLiteral("Another game"), 1, Cover(QColor(0x8a, 0x4f, 0xb4), QColor(0x2b, 0x3c, 0x66)));
            AddGame(model, QStringLiteral("A third one"), 2, Cover(QColor(0xc4, 0x8a, 0x3c), QColor(0x6a, 0x3a, 0x22)));
        }
        QMenu help;
        const auto text = [](const char* value) {
            return [value] { return QString::fromLatin1(value); };
        };
        FritchiiUi::HomeHooks hooks;
        hooks.game_list_empty = [] { return true; };
        hooks.single_window = [] { return true; };
        hooks.emulation_running = [] { return false; };
        hooks.model = &model;
        hooks.help_menu = &help;
        hooks.cards = {
            {QStringLiteral("mouse"), QStringLiteral("Mouse and keyboard"),
             text("On. Look around with the mouse, as in a PC game."), [] {}},
            {QStringLiteral("gauge"), QStringLiteral("Performance"),
             text("Measures while you play and suggests what would help."), [] {}},
            {QStringLiteral("wand"), QStringLiteral("Auto Setup"),
             text("Done for this PC. Run it again any time."), [] {}}};
        FritchiiUi::Home page(&window, box, list, placeholder, hooks);
        window.statusBar()->addWidget(new QLabel(QStringLiteral("Ember 1.0")));
        window.resize(size);
        window.show();
        QApplication::processEvents();
        shot(window, name);
    };
    home(true, {1280, 760}, "home.png");
    home(true, {1280, 640}, "site.png", "Your game"); // site/home.png
    home(true, {900, 620}, "home-small.png");
    home(false, {1280, 760}, "home-empty.png");
    QWidget* const gallery = Gallery();
    gallery->resize(900, 560);
    gallery->show();
    shot(*gallery, "gallery.png");
    delete gallery;
    return failed;
}
