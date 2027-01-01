// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/home.h"

#include <algorithm>
#include <set>
#include <vector>

#include <QApplication>
#include <QBoxLayout>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QLabel>
#include <QLinearGradient>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRadialGradient>
#include <QStandardItemModel>
#include <QTimer>
#include <QToolButton>

#include "qt_common/game_list/game_list_p.h"
#include "yuzu/fritchii/ember_theme.h"
#include "yuzu/fritchii/fritchii_ui.h"
#include "yuzu/fritchii/saves_window.h"

namespace FritchiiUi {
namespace {

constexpr u64 OcarinaOfTime = 0x0400486024DEC000ULL;
constexpr int CoverSize = 200;
constexpr int TileIcon = 72;
constexpr int MaxTiles = 7;

struct Game {
    QString title;
    QString path;
    u64 program_id = 0;
    QPixmap icon;
};

QPixmap Rounded(const QPixmap& source, int size, int radius) {
    const qreal ratio = qApp->devicePixelRatio();
    QPixmap out(QSize(size, size) * ratio);
    out.setDevicePixelRatio(ratio);
    out.fill(Qt::transparent);
    {
        QPainter painter(&out);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        QPainterPath clip;
        clip.addRoundedRect(QRectF(0, 0, size, size), radius, radius);
        painter.setClipPath(clip);
        if (source.isNull()) {
            painter.fillRect(QRect(0, 0, size, size), EmberTheme::Button);
        } else {
            painter.drawPixmap(QRect(0, 0, size, size), source);
        }
    }
    return out;
}

/// True for a missing or fully transparent icon (some dumps have none).
bool IsBlank(const QPixmap& pixmap) {
    if (pixmap.isNull()) {
        return true;
    }
    const QImage image = pixmap.toImage();
    const int step_x = std::max(1, image.width() / 16);
    const int step_y = std::max(1, image.height() / 16);
    for (int y = 0; y < image.height(); y += step_y) {
        for (int x = 0; x < image.width(); x += step_x) {
            if (qAlpha(image.pixel(x, y)) != 0) {
                return false;
            }
        }
    }
    return true;
}

/// A cover the player put next to the game file: "<file name>.png" or "icon.png" (the same files
/// Game Settings > Detect Icon looks at first). Read only; the game file is never changed.
QPixmap LocalCover(const QString& game_path) {
    const QFileInfo info(game_path);
    const QDir dir = info.absoluteDir();
    for (const QString& base : {info.completeBaseName(), QStringLiteral("icon")}) {
        for (const char* ext : {".png", ".jpg", ".jpeg", ".webp"}) {
            const QFileInfo candidate(dir.filePath(base + QLatin1String(ext)));
            if (!candidate.isFile() || candidate.size() > 16 * 1024 * 1024) {
                continue;
            }
            QPixmap pixmap;
            if (pixmap.load(candidate.filePath())) {
                return pixmap;
            }
        }
    }
    return {};
}

std::vector<Game> CollectGames(QStandardItemModel* model, const QPixmap& fallback) {
    std::vector<Game> games;
    std::set<QString> seen;
    if (!model) {
        return games;
    }
    const auto add = [&](const QStandardItem* item) {
        if (item->data(GameListItem::TypeRole).toInt() !=
            static_cast<int>(GameListItemType::Game)) {
            return;
        }
        const QString path = item->data(GameListItemPath::FullPathRole).toString();
        if (path.isEmpty() || !seen.insert(path).second) {
            return;
        }
        Game game;
        game.path = path;
        game.program_id = item->data(GameListItemPath::ProgramIdRole).toULongLong();
        game.title = item->data(GameListItemPath::TitleRole).toString();
        if (game.title.isEmpty()) {
            game.title = QFileInfo(path).completeBaseName();
        }
        const QByteArray icon_data = item->data(GameListItemPath::IconDataRole).toByteArray();
        if (!game.icon.loadFromData(icon_data)) {
            game.icon = item->data(Qt::DecorationRole).value<QPixmap>();
        }
        if (IsBlank(game.icon)) {
            game.icon = LocalCover(path);
        }
        if (IsBlank(game.icon)) {
            // No icon in the dump and none next to it: Ember's own icon, not an empty square.
            game.icon = fallback;
        }
        games.push_back(std::move(game));
    };
    for (int row = 0; row < model->rowCount(); ++row) {
        const QStandardItem* top = model->item(row);
        if (!top) {
            continue;
        }
        if (top->hasChildren()) {
            for (int child = 0; child < top->rowCount(); ++child) {
                add(top->child(child));
            }
        } else {
            add(top);
        }
    }
    return games;
}

} // namespace

/// The panel behind the game: its cover, blurred until only its light is left, under a glow of
/// embers from below. Drawn once per size and cover, not on every repaint.
class HeroPanel final : public QWidget {
public:
    explicit HeroPanel(QWidget* parent) : QWidget(parent) {}

    void SetCover(const QPixmap& cover) {
        // Down to a few pixels and smoothly up again: a wide blur for next to nothing.
        light = cover.isNull() ? QImage{}
                               : cover.toImage()
                                     .scaled(12, 12, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                                     .scaled(160, 160, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        drawn = {};
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        const qreal ratio = devicePixelRatioF();
        if (drawn.isNull() || drawn.size() != size() * ratio) {
            Draw(ratio);
        }
        QPainter(this).drawPixmap(0, 0, drawn);
    }

private:
    void Draw(qreal ratio) {
        using namespace EmberTheme;
        drawn = QPixmap(size() * ratio);
        drawn.setDevicePixelRatio(ratio);
        drawn.fill(Qt::transparent);
        QPainter painter(&drawn);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        const QRectF area = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        QPainterPath shape;
        shape.addRoundedRect(area, 20, 20);
        painter.setClipPath(shape);
        painter.fillRect(rect(), Raised);
        if (!light.isNull()) {
            painter.setOpacity(0.34);
            painter.drawImage(QRectF(0, height() / 2.0 - width() / 2.0, width(), width()), light);
            painter.setOpacity(1.0);
        }
        // Dark on the left, where the text stands.
        QLinearGradient shade(0, 0, width(), 0);
        shade.setColorAt(0.0, Alpha(Ground, 205));
        shade.setColorAt(0.65, Alpha(Ground, 150));
        shade.setColorAt(1.0, Alpha(Ground, 40));
        painter.fillRect(rect(), shade);
        // Embers below.
        QRadialGradient glow(QPointF(width() * 0.78, height() * 1.12), width() * 0.5);
        glow.setColorAt(0.0, Alpha(AccentDeep, 150));
        glow.setColorAt(0.45, Alpha(AccentDeep, 46));
        glow.setColorAt(1.0, Alpha(AccentDeep, 0));
        painter.fillRect(rect(), glow);
        painter.setClipping(false);
        painter.setPen(QPen(Alpha(Text, 22), 1));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(shape);
    }

    QImage light;
    QPixmap drawn;
};

Home::Home(QMainWindow* window_, QBoxLayout* central, QWidget* game_list_, QWidget* placeholder_,
           HomeHooks hooks_)
    : QObject(window_), window{window_}, game_list{game_list_}, placeholder{placeholder_},
      hooks{std::move(hooks_)} {
    // The classic menus live behind the rail's menu button. A zero-height bar keeps every
    // shortcut working and stays out of the way when fullscreen shows the bar again.
    window->menuBar()->setFixedHeight(0);

    rail = MakeRail();
    page = MakePage();
    central->insertWidget(0, rail);
    central->addWidget(page, 1);

    game_list->installEventFilter(this);
    placeholder->installEventFilter(this);

    refresh_timer = new QTimer(this);
    refresh_timer->setSingleShot(true);
    refresh_timer->setInterval(150);
    connect(refresh_timer, &QTimer::timeout, this, &Home::Refresh);
    if (hooks.model) {
        const auto later = [this] { refresh_timer->start(); };
        connect(hooks.model, &QAbstractItemModel::rowsInserted, this, later);
        connect(hooks.model, &QAbstractItemModel::rowsRemoved, this, later);
        connect(hooks.model, &QAbstractItemModel::modelReset, this, later);
        connect(hooks.model, &QAbstractItemModel::dataChanged, this, later);
    }
    QTimer::singleShot(0, this, &Home::Restore);
}

QToolButton* Home::RailButton(const QString& icon, const QString& tip) {
    auto* button = new QToolButton(rail);
    button->setObjectName(QStringLiteral("FritchiiRailButton"));
    button->setIcon(Icon(icon, 22));
    button->setIconSize(QSize(22, 22));
    button->setToolTip(tip);
    button->setCursor(Qt::PointingHandCursor);
    button->setFocusPolicy(Qt::NoFocus);
    return button;
}

QWidget* Home::MakeRail() {
    rail = new QWidget;
    rail->setObjectName(QStringLiteral("FritchiiRail"));
    rail->setAttribute(Qt::WA_StyledBackground);
    rail->setFixedWidth(64);
    auto* layout = new QVBoxLayout(rail);
    layout->setContentsMargins(11, 16, 11, 16);
    layout->setSpacing(8);

    library_button = RailButton(QStringLiteral("library"), tr("Library"));
    library_button->setCheckable(true);
    connect(library_button, &QToolButton::clicked, this, &Home::ShowHome);

    QToolButton* settings = RailButton(QStringLiteral("settings"), tr("Settings"));
    connect(settings, &QToolButton::clicked, this, [this] { hooks.open_settings(); });

    QToolButton* help = RailButton(QStringLiteral("help"), tr("Help"));
    connect(help, &QToolButton::clicked, this, [this, help] {
        if (hooks.help_menu) {
            hooks.help_menu->exec(help->mapToGlobal(QPoint(help->width() + 8, 0)));
        }
    });

    auto* classic = new QMenu(rail);
    for (QMenu* menu : hooks.classic_menus) {
        classic->addMenu(menu);
    }
    QToolButton* menu_button = RailButton(QStringLiteral("menu"), tr("Menu"));
    connect(menu_button, &QToolButton::clicked, this, [classic, menu_button] {
        const QSize size = classic->sizeHint();
        classic->exec(menu_button->mapToGlobal(
            QPoint(menu_button->width() + 8, menu_button->height() - size.height())));
    });

    // Discord and Donate are on the home page itself (MakePage), with their names.
    layout->addWidget(library_button);
    layout->addWidget(settings);
    layout->addWidget(help);
    layout->addStretch(1);
    layout->addWidget(menu_button);
    return rail;
}

QWidget* Home::MakePage() {
    page = new QWidget;
    page->setObjectName(QStringLiteral("FritchiiHome"));
    page->setAttribute(Qt::WA_StyledBackground);
    page->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(page, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        if (hero_path.isEmpty()) {
            return;
        }
        // The game list's full menu (modders use its folders and dumps), then Delete Shader Cache.
        QMenu menu;
        if (hooks.game_menu) {
            hooks.game_menu(menu, hero_id, hero_path.toStdString());
        } else {
            menu.addAction(tr("Game Settings..."), &menu, [this] {
                hooks.game_settings(hero_id, hero_path.toStdString());
            });
        }
        menu.addSeparator();
        menu.addAction(tr("Delete Shader Cache..."), &menu,
                       [this] { hooks.delete_shader_cache(hero_id); });
        menu.exec(page->mapToGlobal(pos));
    });

    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(40, 22, 40, 24);
    layout->setSpacing(0);

    // The links in plain sight at the top right, with their names (2026-11-10: the rail's bare icons
    // were easy to miss).
    auto* links = new QHBoxLayout;
    links->setSpacing(10);
    auto* flame = new QLabel(page);
    flame->setPixmap(window->windowIcon().pixmap(QSize(30, 30), page->devicePixelRatioF()));
    links->addWidget(flame);
    auto* wordmark = new QLabel(QStringLiteral("Ember"), page);
    wordmark->setObjectName(QStringLiteral("EmberWordmark"));
    links->addWidget(wordmark);
    links->addStretch(1);
    const auto link = [this](const QString& icon, const QString& text, void (*open)()) {
        auto* button = new QPushButton(Icon(icon, 18), QLatin1Char(' ') + text, page);
        button->setObjectName(QStringLiteral("FritchiiLink"));
        button->setIconSize(QSize(18, 18));
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::NoFocus);
        connect(button, &QPushButton::clicked, this, [open] { open(); });
        return button;
    };
    // v5.8.3: the Saves window (export, import, copy between Fritchii, Eden and Lichii).
    auto* saves = new QPushButton(Icon(QStringLiteral("list"), 18), QLatin1Char(' ') + tr("Saves"), page);
    saves->setObjectName(QStringLiteral("FritchiiLink"));
    saves->setIconSize(QSize(18, 18));
    saves->setCursor(Qt::PointingHandCursor);
    saves->setFocusPolicy(Qt::NoFocus);
    connect(saves, &QPushButton::clicked, this, [this] {
        ShowSavesWindow(window, hooks.emulation_running);
    });
    links->addWidget(saves);
    links->addWidget(link(QStringLiteral("community"), tr("Report a problem"), &OpenIssues));
    layout->addLayout(links);
    layout->addSpacing(20);

    hero_panel = new HeroPanel(page);
    hero_panel->setMinimumHeight(CoverSize + 56);
    auto* hero = new QHBoxLayout(hero_panel);
    hero->setContentsMargins(30, 28, 30, 28);
    hero->setSpacing(32);
    cover = new QLabel;
    cover->setFixedSize(CoverSize, CoverSize);
    hero->addWidget(cover, 0, Qt::AlignVCenter);

    auto* side = new QVBoxLayout;
    side->setSpacing(0);
    side->addStretch(1);
    title = new QLabel;
    title->setObjectName(QStringLiteral("FritchiiHeroTitle"));
    title->setWordWrap(true);
    title->setMaximumWidth(680);
    side->addWidget(title);
    subtitle = new QLabel(tr("Choose the folder with your own game files. Ember finds the games in "
                             "it and never changes them."));
    subtitle->setObjectName(QStringLiteral("EmberHeroText"));
    subtitle->setWordWrap(true);
    subtitle->setMaximumWidth(560);
    side->addSpacing(6);
    side->addWidget(subtitle);
    side->addSpacing(24);
    play = new QPushButton;
    play->setObjectName(QStringLiteral("FritchiiPlay"));
    play->setCursor(Qt::PointingHandCursor);
    play->setIconSize(QSize(18, 18));
    connect(play, &QPushButton::clicked, this, [this] {
        if (hero_path.isEmpty()) {
            hooks.add_folder();
        } else {
            hooks.play(hero_path, hero_id);
        }
    });
    side->addWidget(play, 0, Qt::AlignLeft);
    side->addStretch(1);
    hero->addLayout(side, 1);
    layout->addWidget(hero_panel);

    if (!hooks.cards.empty()) {
        layout->addSpacing(16);
        layout->addWidget(MakeCards());
    }

    layout->addSpacing(24);
    games_title = new QLabel(tr("Your games"), page);
    games_title->setObjectName(QStringLiteral("FritchiiSection"));
    layout->addWidget(games_title);
    layout->addSpacing(8);
    row_box = new QWidget;
    row = new QHBoxLayout(row_box);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(8);
    row->setAlignment(Qt::AlignLeft);
    layout->addWidget(row_box);
    layout->addStretch(1);
    return page;
}

QWidget* Home::MakeCards() {
    auto* box = new QWidget(page);
    auto* cards = new QHBoxLayout(box);
    cards->setContentsMargins(0, 0, 0, 0);
    cards->setSpacing(14);
    for (const HomeCard& card : hooks.cards) {
        // A real button, so the keyboard and screen readers reach it; the labels only draw.
        auto* button = new QPushButton(box);
        button->setObjectName(QStringLiteral("EmberCard"));
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::TabFocus);
        button->setMinimumSize(190, 100);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        connect(button, &QPushButton::clicked, this, [this, open = card.open] {
            open();
            RefreshCards();
        });
        auto* inside = new QHBoxLayout(button);
        inside->setContentsMargins(16, 12, 14, 12);
        inside->setSpacing(14);
        auto* icon = new QLabel(button);
        icon->setPixmap(IconTinted(card.icon, EmberTheme::Accent, 26).pixmap(26, 26));
        inside->addWidget(icon, 0, Qt::AlignTop);
        auto* words = new QVBoxLayout;
        words->setSpacing(3);
        auto* heading = new QLabel(card.title, button);
        heading->setObjectName(QStringLiteral("EmberCardTitle"));
        words->addWidget(heading);
        auto* text = new QLabel(button);
        text->setObjectName(QStringLiteral("EmberCardText"));
        text->setWordWrap(true);
        text->setAlignment(Qt::AlignTop | Qt::AlignLeft);
        words->addWidget(text, 1);
        inside->addLayout(words, 1);
        for (QLabel* label : {icon, heading, text}) {
            label->setAttribute(Qt::WA_TransparentForMouseEvents);
        }
        button->setAccessibleName(card.title);
        card_texts.push_back(text);
        cards->addWidget(button, 1);
    }
    return box;
}

void Home::RefreshCards() {
    for (size_t i = 0; i < card_texts.size(); ++i) {
        const QString text = hooks.cards[i].text ? hooks.cards[i].text() : QString{};
        card_texts[i]->setText(text);
        if (QWidget* button = card_texts[i]->parentWidget()) {
            button->setAccessibleDescription(text);
        }
    }
}

void Home::Refresh() {
    RefreshCards();
    const std::vector<Game> games = CollectGames(hooks.model, window->windowIcon().pixmap(256));

    // The hero: the game picked last, else Ocarina of Time, else the first game.
    const Game* hero = nullptr;
    for (const Game& game : games) {
        if (!hero_path.isEmpty() && game.path == hero_path) {
            hero = &game;
            break;
        }
    }
    if (!hero) {
        for (const Game& game : games) {
            if (game.program_id == OcarinaOfTime) {
                hero = &game;
                break;
            }
        }
    }
    if (!hero && !games.empty()) {
        hero = &games.front();
    }

    if (hero) {
        hero_path = hero->path;
        hero_id = hero->program_id;
        cover->setPixmap(Rounded(hero->icon, CoverSize, 18));
        cover->show();
        hero_panel->SetCover(hero->icon);
        title->setText(hero->title);
        subtitle->hide();
        // The space keeps the icon off the word.
        play->setText(QLatin1Char(' ') + tr("Play"));
        play->setIcon(Glyph(QStringLiteral("play"), EmberTheme::OnAccent.rgb(), 18));
    } else {
        hero_path.clear();
        hero_id = 0;
        cover->hide();
        hero_panel->SetCover({});
        title->setText(tr("Add your games"));
        subtitle->show();
        play->setText(QLatin1Char(' ') + tr("Add Folder"));
        play->setIcon(Glyph(QStringLiteral("plus"), EmberTheme::OnAccent.rgb(), 18));
    }

    // The small row: the other games, then "All games" and "Add folder".
    // deleteLater: a tile's own click can land here.
    while (QLayoutItem* item = row->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
    const auto tile = [this](const QIcon& icon, const QString& text) {
        auto* button = new QToolButton(row_box);
        button->setObjectName(QStringLiteral("FritchiiTile"));
        button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        button->setIcon(icon);
        button->setIconSize(QSize(TileIcon, TileIcon));
        button->setFixedWidth(TileIcon + 40);
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::NoFocus);
        const QFontMetrics metrics(button->font());
        button->setText(metrics.elidedText(text, Qt::ElideRight, TileIcon + 24));
        button->setToolTip(text);
        row->addWidget(button);
        return button;
    };
    games_title->setVisible(!games.empty());
    int shown = 0;
    for (const Game& game : games) {
        if (game.path == hero_path || shown == MaxTiles) {
            continue;
        }
        ++shown;
        QToolButton* button = tile(QIcon(Rounded(game.icon, TileIcon, 12)), game.title);
        connect(button, &QToolButton::clicked, this,
                [this, path = game.path, id = game.program_id] {
                    hero_path = path;
                    hero_id = id;
                    Refresh();
                });
    }
    if (!games.empty()) {
        QToolButton* all = tile(Icon(QStringLiteral("list"), 40), tr("All games"));
        all->setIconSize(QSize(40, 40));
        all->setMinimumHeight(TileIcon + 44);
        connect(all, &QToolButton::clicked, this, &Home::ShowList);
    }
    if (games.empty()) {
        return; // the big button adds the first folder
    }
    QToolButton* add = tile(Icon(QStringLiteral("plus"), 40), tr("Add folder"));
    add->setIconSize(QSize(40, 40));
    add->setMinimumHeight(TileIcon + 44);
    connect(add, &QToolButton::clicked, this, [this] { hooks.add_folder(); });
}

void Home::ShowHome() {
    list_mode = false;
    game_list->hide();
    placeholder->hide();
    rail->show();
    page->show();
    library_button->setChecked(true);
    Refresh();
}

void Home::ShowList() {
    list_mode = true;
    page->hide();
    rail->show();
    library_button->setChecked(false);
    if (hooks.game_list_empty()) {
        placeholder->show();
    } else {
        game_list->show();
    }
}

void Home::Restore() {
    // A restart shows the list for a moment, and nothing may cover a running game.
    if (hooks.single_window() && hooks.emulation_running()) {
        return;
    }
    if (list_mode) {
        rail->show();
        page->hide();
    } else {
        ShowHome();
    }
}

void Home::OnEmulationStarting() {
    if (!hooks.single_window()) {
        return;
    }
    rail->hide();
    page->hide();
}

bool Home::eventFilter(QObject* watched, QEvent* event) {
    // The main window shows its game list (start up, a game stopped, the list filled): show the
    // home page instead, unless the player asked for the full list.
    if (event->type() == QEvent::Show && (watched == game_list || watched == placeholder)) {
        QTimer::singleShot(0, this, &Home::Restore);
    }
    return QObject::eventFilter(watched, event);
}

} // namespace FritchiiUi
