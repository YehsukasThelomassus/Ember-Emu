// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <string>
#include <vector>
#include <QWidget>
#include "common/common_types.h"

class QBoxLayout;
class QHBoxLayout;
class QLabel;
class QMainWindow;
class QMenu;
class QPushButton;
class QStandardItemModel;
class QTimer;
class QToolButton;

namespace FritchiiUi {

class HeroPanel;

/// One of the home page's cards: what it is, how it stands now, and the window behind it.
struct HomeCard {
    QString icon;
    QString title;
    std::function<QString()> text; ///< asked each time the page is shown
    std::function<void()> open;
};

/// What the home screen asks the main window to do.
struct HomeHooks {
    std::function<void(const QString& path, u64 program_id)> play;
    std::function<void()> add_folder;
    std::function<void()> open_settings;
    std::function<void(u64 program_id, const std::string& path)> game_settings;
    std::function<void(u64 program_id)> delete_shader_cache; ///< after a confirmation
    /// Fills a menu with the game list's own right-click entries for the game (mod folders,
    /// dumps, Remove, Verify Integrity, Configure Game...).
    std::function<void(QMenu& menu, u64 program_id, const std::string& path)> game_menu;
    std::function<bool()> game_list_empty;
    std::function<bool()> single_window;
    std::function<bool()> emulation_running;
    QStandardItemModel* model = nullptr;
    QMenu* help_menu = nullptr;
    std::vector<HomeCard> cards;  ///< in a row under the game
    QList<QMenu*> classic_menus;  ///< File, Game, View, Tools, Help behind the rail's menu button
};

/// The main screen: a left icon rail (Library, Settings, Help, and the classic menus behind a
/// button) and a home page with Ocarina of Time (or the first game) in a panel lit by its own
/// cover, the cards for what Ember looks after, and the other games in a small row. The classic game list stays one click away
/// ("All games"); the main window keeps managing it as before.
class Home : public QObject {
    Q_OBJECT
public:
    Home(QMainWindow* window, QBoxLayout* central, QWidget* game_list, QWidget* placeholder,
         HomeHooks hooks);

    /// A game is starting in the main window: the render view takes the space.
    void OnEmulationStarting();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void ShowHome();
    void ShowList();
    void Restore();
    void Refresh();

    QWidget* MakeRail();
    QWidget* MakePage();
    QWidget* MakeCards();
    void RefreshCards();
    QToolButton* RailButton(const QString& icon, const QString& tip);

    QMainWindow* window;
    QWidget* game_list;
    QWidget* placeholder;
    HomeHooks hooks;

    QWidget* rail = nullptr;
    QWidget* page = nullptr;
    QToolButton* library_button = nullptr;
    HeroPanel* hero_panel = nullptr;
    std::vector<QLabel*> card_texts;
    QLabel* games_title = nullptr;
    QLabel* cover = nullptr;
    QLabel* title = nullptr;
    QLabel* subtitle = nullptr;
    QPushButton* play = nullptr;
    QHBoxLayout* row = nullptr;
    QWidget* row_box = nullptr;
    QTimer* refresh_timer = nullptr;

    bool list_mode = false;
    QString hero_path;
    u64 hero_id = 0;
};

} // namespace FritchiiUi
