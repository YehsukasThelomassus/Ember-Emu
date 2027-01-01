// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/ember_mouse.h"

#include "common/settings.h"

#if defined(_WIN32) || defined(EMBER_MOUSE_X11)

#include <algorithm>
#include <array>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string_view>

#ifdef _WIN32
#include <windows.h>
#endif

#include <QApplication>
#include <QCheckBox>
#include <QCoreApplication>
#include <QDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QMessageBox>
#include <QPushButton>
#include <QSlider>
#include <QStatusBar>
#include <QTimer>
#include <QVBoxLayout>

#include "common/fs/path_util.h"
#include "common/logging.h"
#include "common/mouse_play.h"
#include "common/param_package.h"
#include "core/core.h"
#include "hid_core/hid_core.h"
#include "input_common/main.h"
#include "qt_common/gui_settings.h"
#include "qt_common/qt_common.h"
#include "yuzu/fritchii/ember_mouse_desktop.h"
#include "yuzu/fritchii/ember_mouse_input.h"
#include "yuzu/fritchii/ember_mouse_layout.h"

namespace EmberMouse {
namespace {

using namespace Common::MousePlay;
using Ember::Bindings;
using Ember::MouseInput;
using Ember::MouseOverlay;

constexpr u64 OcarinaOfTime = 0x0400486024DEC000ULL;

int QtKeyAt(int place) {
    switch (place) {
    case Ember::PlaceShift:
        return Qt::Key_Shift;
    case Ember::PlaceTab:
        return Qt::Key_Tab;
    case Ember::PlaceSpace:
        return Qt::Key_Space;
    default:
        return Ember::CharacterAt(place);
    }
}

/// "[W]" as it stands on this keyboard.
std::wstring Cap(int place) {
    return L"[" + std::wstring{static_cast<wchar_t>(Ember::CharacterAt(place))} + L"]";
}

MouseOverlay::Keys KeyNames() {
    using namespace Ember;
    return {.move = Cap(PlaceW) + Cap(PlaceA) + Cap(PlaceS) + Cap(PlaceD),
            .talk = Cap(PlaceF),
            .quick = Cap(PlaceQ) + Cap(PlaceE),
            .map = Cap(PlaceC),
            .hide = Cap(PlaceH),
            .help = Cap(PlaceK)};
}

bool SwitchedOff() {
    const char* const value = std::getenv("FRITCHII_EMBER_MOUSE");
    return value != nullptr && std::string_view{value} == "0";
}

/// The standalone helper, by the names of its two windows, if it serves a program with this name.
bool HelperRunning() {
#ifdef _WIN32
    static const bool serves = Ember::HelperServes(
        QFileInfo(QCoreApplication::applicationFilePath()).fileName().toStdString());
    return serves && (FindWindowW(L"ZeldaMouseMessage", nullptr) || FindWindowW(L"ZeldaMouseOverlay", nullptr));
#else
    return false; // it exists for Windows only
#endif
}

/// Whether this program's windows are ones the system side can work with. On Linux that is X11,
/// which every desktop and Steam's gaming mode offer; the program uses native Wayland windows
/// unless it is told otherwise.
bool WindowsServe() {
#ifdef _WIN32
    return true;
#else
    return QGuiApplication::platformName() == QStringLiteral("xcb");
#endif
}

Ember::BindingsBackup Backup() {
    return Ember::BindingsBackup{Common::FS::GetEdenPath(Common::FS::EdenPath::ConfigDir)};
}

Bindings Current() {
    const auto& player = Settings::values.players.GetValue()[0];
    Bindings bindings;
    std::copy_n(player.buttons.begin(), bindings.buttons.size(), bindings.buttons.begin());
    bindings.sticks = player.analogs;
    return bindings;
}

Bindings Recommended() {
    return Ember::RecommendedLayout(&QtKeyAt);
}

void Put(const Bindings& bindings) {
    auto& player = Settings::values.players.GetValue()[0];
    std::ranges::copy(bindings.buttons, player.buttons.begin());
    player.analogs = bindings.sticks;
    player.connected = true;
    if (QtCommon::system != nullptr) {
        QtCommon::system->HIDCore().ReloadInputDevices();
    }
}

/// Everything between the main window and the input thread.
class Session final : public QObject {
public:
    Session(QMainWindow* window_, Hooks hooks_) : QObject(window_), hooks{std::move(hooks_)}, window{window_} {
        timer.setInterval(100);
        connect(&timer, &QTimer::timeout, this, &Session::Tick);
        timer.start();
        save_timer.setSingleShot(true);
        save_timer.setInterval(1000);
        connect(&save_timer, &QTimer::timeout, this, [this] { hooks.save(); });
        connect(qApp, &QCoreApplication::aboutToQuit, this, [this] { Stop(); });
        Tick();
    }
    ~Session() override { // the render window may be gone already
        SetConnected(false);
    }

    void Tick() {
        const auto& values = Settings::values;
        if (!values.mouse_play.GetValue() || SwitchedOff() || !WindowsServe()) {
            Stop();
            return;
        }
        if (!input) {
            Start();
        }
        if (++ticks % 10 == 1 && !helper_seen && HelperRunning()) {
            helper_seen = true;
            Tell(QObject::tr("ZeldaMouse is running, so Ember's own mouse support stays off"));
        }
        const bool in_game = hooks.in_game();
        QWidget* const render = hooks.render();
        const bool ocarina = in_game && QtCommon::system != nullptr &&
                             QtCommon::system->GetApplicationProcessProgramID() == OcarinaOfTime;
        const bool camera = ocarina && GetPatch() != CameraPatch::None;
        if (ocarina && !camera && !told_why && !helper_seen && render->isVisible()) {
            told_why = true;
            Tell(QObject::tr("The mouse camera is off: %1").arg(QString::fromStdString(WhyNoPatch())));
        }
        SetConnected(camera && !helper_seen);
        SetMotionAim(values.mouse_play_aim.GetValue());
        const bool free = QApplication::activeModalWidget() == nullptr &&
                          QApplication::activePopupWidget() == nullptr;
        input->SetHost({
            .picture = ocarina && render->isVisible() ? static_cast<Ember::WindowId>(render->winId()) : 0,
            .list = !in_game && free && !helper_seen ? static_cast<Ember::WindowId>(window->winId()) : 0,
            .aspect = mc_aspect(static_cast<int>(values.aspect_ratio.GetValue())),
            .allowed = Connected() && hooks.running() && free,
            .second_a = second_a,
            .keys_are_game = keys_are_game,
            .talk_keys = values.mouse_play_keys.GetValue(),
            .invert = values.mouse_play_invert.GetValue(),
            .aim_speed = values.mouse_play_aim_speed.GetValue() / 100.0,
            .click_shoots = values.mouse_play_fire.GetValue(),
        });
    }

    void GameStarting() {
        helper_seen = false;
        told_why = false;
        LookAtBindings();
        WarnOfDeadButtons();
        if (input) {
            input->NewGame();
        }
    }

    void GameStopping() {
        told_why = true; // the patch goes with the game: nothing to tell
        SetConnected(false);
        SetPatch(CameraPatch::None);
        ForgetCtx();
        Tick();
    }

    /// After the settings or the bindings changed.
    void Refresh() {
        LookAtBindings();
        if (input) {
            input->SetFeel(Settings::values.mouse_play_speed.GetValue() - 1,
                           Settings::values.mouse_play_acceleration.GetValue());
        }
        Tick();
    }

    bool ToggleFree() {
        if (!input || !Connected()) {
            return false;
        }
        input->ToggleFree();
        return true;
    }

    Hooks hooks;

private:
    void Start() {
        LookAtBindings();
        // Both turn the camera by themselves; together they would do it twice.
        Settings::values.mouse_panning = false;
        input = std::make_unique<MouseInput>(
            MouseInput::Keys{.w = Ember::KeyCodeAt(Ember::PlaceW), .a = Ember::KeyCodeAt(Ember::PlaceA),
                             .s = Ember::KeyCodeAt(Ember::PlaceS), .d = Ember::KeyCodeAt(Ember::PlaceD),
                             .f = Ember::KeyCodeAt(Ember::PlaceF), .k = Ember::KeyCodeAt(Ember::PlaceK)},
            KeyNames(), Settings::values.mouse_play_speed.GetValue() - 1,
            Settings::values.mouse_play_acceleration.GetValue(),
            MouseInput::Events{
                .captured =
                    [this](bool on) {
                        QMetaObject::invokeMethod(this, [this, on] { ShowPointer(!on); });
                    },
                .changed =
                    [this](int level, bool acceleration) {
                        QMetaObject::invokeMethod(this, [this, level, acceleration] {
                            Settings::values.mouse_play_speed.SetValue(static_cast<u8>(level + 1));
                            Settings::values.mouse_play_acceleration.SetValue(acceleration);
                            save_timer.start();
                        });
                    },
                .close =
                    [this](bool ask) {
                        QMetaObject::invokeMethod(this, [this, ask] { hooks.close(ask); },
                                                  Qt::QueuedConnection);
                    },
            });
    }

    void Stop() {
        if (input) {
            SetConnected(false);
            input.reset();
            ShowPointer(true);
        }
    }

    void ShowPointer(bool show) {
        if (QWidget* const render = hooks.render()) {
            if (show) {
                render->unsetCursor();
            } else {
                render->setCursor(QCursor(Qt::BlankCursor));
            }
        }
    }

    /// Buttons that wait for the helper while it does not serve this program: nothing would happen
    /// when they are pressed, not even on the title screen.
    void WarnOfDeadButtons() {
        if (HelperRunning() || !std::ranges::any_of(Current().buttons, [](const std::string& b) {
                return Ember::PointsAtHelper(b);
            })) {
            return;
        }
        LOG_WARNING(Frontend, "Mouse and keyboard: some buttons of Player 1 belong to the ZeldaMouse "
                              "helper, which does not serve this program");
        auto* const box = new QMessageBox(
            QMessageBox::Warning, QStringLiteral("Ember"),
            QObject::tr("Some of Player 1's buttons will not work."), QMessageBox::Ok, window);
        box->setInformativeText(
            QObject::tr("They come from the ZeldaMouse helper, which is not running or does not know "
                        "this program.\n\nStop the game, open Mouse and Keyboard and choose a "
                        "layout. Your bindings are kept and can be restored there."));
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->setModal(false);
        box->show();
    }

    void LookAtBindings() {
        const Bindings now = Current();
        second_a = Ember::SameButtons(now, Recommended());
        keys_are_game = Ember::UsesKeyboard(now);
    }

    void Tell(const QString& text) {
        LOG_INFO(Frontend, "Mouse and keyboard: {}", text.toStdString());
        window->statusBar()->showMessage(text, 8000);
        input->Say(text.toStdString(), 5000);
    }

    QMainWindow* window;
    std::unique_ptr<MouseInput> input;
    QTimer timer, save_timer;
    u32 ticks{};
    bool helper_seen{}, told_why{}, second_a{}, keys_are_game{};
};

Session* g_session{};

QLabel* Label(const QString& text, const char* object_name) {
    auto* label = new QLabel(text);
    label->setObjectName(QLatin1String(object_name));
    label->setWordWrap(true);
    return label;
}

/// The gamepad's own A, X and +, for bindings that still point at the helper program. Its keys
/// follow an Xbox controller's names, like the helper's.
std::optional<Ember::PadButtons> OwnPad(const Bindings& now) {
    using namespace Settings::NativeButton;
    for (const std::string& binding : now.buttons) {
        const Common::ParamPackage param{binding};
        if (param.Get("engine", "") != "sdl" || g_session == nullptr || !g_session->hooks.input) {
            continue;
        }
        const auto map = g_session->hooks.input->GetButtonMappingForDevice(param);
        const auto at = [&map](int button) {
            const auto it = map.find(static_cast<Settings::NativeButton::Values>(button));
            return it == map.end() ? std::string{} : it->second.Serialize();
        };
        // The automatic mapping goes by place: the lower button (Xbox A) is the Switch's B.
        const Ember::PadButtons pad{.a = at(B), .x = at(Y), .plus = at(Plus), .up = at(DUp),
                                    .down = at(DDown), .left = at(DLeft), .right = at(DRight)};
        if (!pad.a.empty() && !pad.x.empty() && !pad.plus.empty()) {
            return pad;
        }
    }
    return std::nullopt;
}

enum class Layout { Keyboard, MouseOnly };

/// False: the old bindings could not be kept, so nothing was changed.
bool Use(Layout which) {
    const Bindings now = Current(), recommended = Recommended();
    const Bindings layout = which == Layout::Keyboard
                                ? recommended
                                : Ember::MouseButtonsOnly(now, OwnPad(now), recommended);
    if (!Backup().Keep(now, recommended)) {
        LOG_ERROR(Frontend, "Mouse and keyboard: the old bindings could not be saved");
        return false;
    }
    Put(layout);
    return true;
}

bool Restore() {
    const auto backup = Backup().Load();
    if (!backup) {
        return false;
    }
    Put(*backup);
    Backup().Done();
    return true;
}

QWidget* KeyTable() {
    const MouseOverlay::Keys names = KeyNames();
    const auto cap = [](const std::wstring& name) {
        return QString::fromStdWString(name).replace(QStringLiteral("]["), QStringLiteral(" "))
            .remove(QLatin1Char('[')).remove(QLatin1Char(']'));
    };
    const std::array<std::pair<QString, QString>, 20> rows{{
        {cap(names.move), QObject::tr("Move")},
        {QObject::tr("Mouse"), QObject::tr("Camera")},
        {QObject::tr("%1 or Shift").arg(cap(names.talk)), QObject::tr("A: talk, dash, roll")},
        {QObject::tr("Left click"), QObject::tr("Y: attack")},
        {QObject::tr("Space"), QObject::tr("X: jump")},
        {QObject::tr("Right click"), QObject::tr("ZR: use item, hold to aim, left click shoots")},
        {cap(names.quick), QObject::tr("L, R: quick select")},
        {QObject::tr("Back side button"), QObject::tr("ZL: target, shield")},
        {QStringLiteral("1 2 3 4"), QObject::tr("D-pad: accessory, ocarina, Navi, boots")},
        {QObject::tr("Front side button"), QObject::tr("B: back, put away")},
        {QObject::tr("Tab"), QObject::tr("+: menu")},
        {QObject::tr("Wheel click"), QObject::tr("Reset camera")},
        {cap(names.map), QObject::tr("-: map")},
        {QObject::tr("Page Up"), QObject::tr("Camera faster (hold)")},
        {cap(names.hide), QObject::tr("Hide")},
        {QObject::tr("Page Down"), QObject::tr("Slower (hold), tap: acceleration")},
        {cap(names.help), QObject::tr("All keys, in the game")},
        {QObject::tr("Esc"), QObject::tr("Menu, or back in menus")},
        {QStringLiteral("Ctrl+F9"), QObject::tr("Free the mouse, or take it")},
        {QObject::tr("Shift+Esc, Esc"), QObject::tr("Quit")},
    }};
    auto* table = new QWidget;
    auto* grid = new QGridLayout(table);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(14);
    grid->setVerticalSpacing(4);
    for (size_t i = 0; i < rows.size(); ++i) {
        const int row = static_cast<int>(i / 2), column = static_cast<int>(i % 2) * 2;
        auto* key = new QLabel(QStringLiteral("<b>%1</b>").arg(rows[i].first.toHtmlEscaped()));
        grid->addWidget(key, row, column);
        grid->addWidget(Label(rows[i].second, "FritchiiLead"), row, column + 1);
    }
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(3, 1);
    return table;
}

} // Anonymous namespace

void Install(QMainWindow* window, Hooks hooks) {
    g_session = new Session(window, std::move(hooks));
    QObject::connect(g_session, &QObject::destroyed, [] { g_session = nullptr; });
}

void GameStarting() {
    if (g_session) g_session->GameStarting();
}

void GameStopping() {
    if (g_session) g_session->GameStopping();
}

bool ToggleFree() {
    return g_session && g_session->ToggleFree();
}

void ShowWindow(QWidget* parent) {
    auto& values = Settings::values;
    const bool playing = g_session && g_session->hooks.in_game();
    const auto refresh = [] {
        if (g_session) g_session->Refresh();
    };

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("EmberMouse"));
    dialog.setWindowTitle(QObject::tr("Mouse and Keyboard"));
    dialog.setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    dialog.setMinimumWidth(680);
    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(40, 34, 40, 30);
    layout->setSpacing(12);
    layout->addWidget(Label(QObject::tr("Mouse and Keyboard"), "FritchiiDialogTitle"));
    layout->addWidget(Label(QObject::tr("For Ocarina of Time, version 2.0.0. The mouse turns the "
                                        "camera, and aims while the item button is held. The "
                                        "system's own mouse settings stay as they are."),
                            "FritchiiLead"));

    auto* on = new QCheckBox(QObject::tr("Play with the mouse"));
    on->setChecked(values.mouse_play.GetValue());
    layout->addWidget(on);
    auto* note = Label({}, "FritchiiLead");
    note->hide();
    layout->addWidget(note);

    auto* feel = new QWidget;
    auto* feel_layout = new QVBoxLayout(feel);
    feel_layout->setContentsMargins(0, 0, 0, 0);
    feel_layout->setSpacing(10);
    auto* speed_row = new QHBoxLayout;
    auto* speed = new QSlider(Qt::Horizontal);
    speed->setRange(1, STAGES);
    speed->setPageStep(1);
    speed->setValue(values.mouse_play_speed.GetValue());
    auto* speed_text = new QLabel;
    const auto show_speed = [speed_text](int step) {
        speed_text->setText(QObject::tr("Camera speed %1 of %2").arg(step).arg(STAGES));
    };
    show_speed(speed->value());
    speed_row->addWidget(speed_text);
    speed_row->addWidget(speed, 1);
    feel_layout->addLayout(speed_row);
    const auto check = [&](const QString& text, Settings::Setting<bool>& setting) {
        auto* box = new QCheckBox(text);
        box->setChecked(setting.GetValue());
        QObject::connect(box, &QCheckBox::toggled, &dialog, [&setting, refresh](bool value) {
            setting.SetValue(value);
            refresh();
        });
        feel_layout->addWidget(box);
    };
    check(QObject::tr("Mouse acceleration, like Windows' \"Enhance pointer precision\" (off: exactly 1:1)"),
          values.mouse_play_acceleration);
    check(QObject::tr("Invert up and down"), values.mouse_play_invert);
    check(QObject::tr("Esc opens the menu and goes back; Space and left click continue conversations"),
          values.mouse_play_keys);
    check(QObject::tr("Aim directly with the mouse: slingshot, bow, hookshot (needs the game's option "
                      "\"Aim with Motion Controls\")"),
          values.mouse_play_aim);
    check(QObject::tr("Left click shoots while you aim with right click"), values.mouse_play_fire);
    auto* aim_row = new QHBoxLayout;
    auto* aim = new QSlider(Qt::Horizontal);
    aim->setRange(5, 60); // steps of 5%
    aim->setPageStep(2);
    aim->setValue(values.mouse_play_aim_speed.GetValue() / 5);
    auto* aim_text = new QLabel;
    const auto show_aim = [aim_text](int step) {
        aim_text->setText(QObject::tr("Aim speed %1% of the camera's").arg(step * 5));
    };
    show_aim(aim->value());
    aim_row->addWidget(aim_text);
    aim_row->addWidget(aim, 1);
    feel_layout->addLayout(aim_row);
    QObject::connect(aim, &QSlider::valueChanged, &dialog, [&, show_aim, refresh](int step) {
        show_aim(step);
        values.mouse_play_aim_speed.SetValue(static_cast<u16>(step * 5));
        refresh();
    });
    feel->setEnabled(on->isChecked());
    layout->addWidget(feel);
    QObject::connect(speed, &QSlider::valueChanged, &dialog, [&, show_speed, refresh](int step) {
        show_speed(step);
        values.mouse_play_speed.SetValue(static_cast<u8>(step));
        refresh();
    });
    QObject::connect(on, &QCheckBox::toggled, &dialog, [&, feel, note, refresh](bool value) {
        values.mouse_play.SetValue(value);
        feel->setEnabled(value);
        refresh();
        const bool later = value && playing && GetPatch() == CameraPatch::None;
        note->setText(QObject::tr("It starts with the next start of the game."));
#ifdef EMBER_MOUSE_X11
        if (value && !WindowsServe()) {
            GraphicsBackend::SetForceX11(true);
            note->setText(QObject::tr("Close and start Ember once more: its windows have to use X11 for this."));
            note->show();
            return;
        }
#endif
        note->setVisible(later);
    });
    if (SwitchedOff()) {
        on->setEnabled(false);
        feel->setEnabled(false);
        note->setText(QObject::tr("Switched off by FRITCHII_EMBER_MOUSE=0."));
        note->show();
    }

    layout->addSpacing(6);
    auto* row = new QHBoxLayout;
    row->setSpacing(10);
    auto* use = new QPushButton(QObject::tr("Use the recommended layout"));
    auto* mouse_only = new QPushButton(QObject::tr("Only the mouse buttons"));
    mouse_only->setToolTip(QObject::tr("Keeps your keys or your controller. For an analog keyboard "
                                       "that works as a gamepad."));
    auto* restore = new QPushButton(QObject::tr("Restore my bindings"));
    for (QPushButton* button : {use, mouse_only, restore}) {
        button->setAutoDefault(false);
        row->addWidget(button);
        if (playing) {
            button->setEnabled(false);
            button->setToolTip(QObject::tr("Stop the game first."));
        }
    }
    row->addStretch(1);
    layout->addLayout(row);
    auto* state = Label({}, "FritchiiLead");
    layout->addWidget(state);
    const auto show_state = [=](const QString& done) {
        const Bindings now = Current();
        QString text = done;
        if (text.isEmpty()) {
            text = Ember::SameButtons(now, Recommended())
                       ? QObject::tr("The recommended layout is in use.")
                       : QObject::tr("Your own bindings for Player 1 are in use.");
            if (std::ranges::any_of(now.buttons, [](const std::string& b) { return Ember::PointsAtHelper(b); })) {
                text = QObject::tr("Some of Player 1's buttons still belong to the ZeldaMouse helper "
                                   "and do nothing without it. Either button above gives them back.");
            }
        }
        state->setText(text);
        restore->setEnabled(!playing && Backup().Load().has_value());
    };
    show_state({});
    const QString failed = QObject::tr("Your bindings could not be saved, so nothing was changed.");
    QObject::connect(use, &QPushButton::clicked, &dialog, [=] {
        show_state(Use(Layout::Keyboard) ? QObject::tr("Done. Your bindings from before are kept.") : failed);
        refresh();
    });
    QObject::connect(mouse_only, &QPushButton::clicked, &dialog, [=] {
        show_state(Use(Layout::MouseOnly)
                       ? QObject::tr("Done. Your keys are as they were; attack, item, target, back "
                                     "and camera reset are on the mouse.")
                       : failed);
        refresh();
    });
    QObject::connect(restore, &QPushButton::clicked, &dialog, [=] {
        show_state(Restore() ? QObject::tr("Your bindings from before are back.") : QString{});
        refresh();
    });

    layout->addSpacing(6);
    layout->addWidget(Label(QObject::tr("The recommended layout"), "FritchiiLead"));
    layout->addWidget(KeyTable());
    auto* link = Label(QObject::tr("Button pictures for these keys: see <a href=\"%1\">the project this "
                                   "is based on</a>.")
                           .arg(QStringLiteral("https://github.com/YehsukasThelomassus/oot-fritchii-mouse-camera")),
                       "FritchiiLead");
    link->setOpenExternalLinks(true);
    layout->addWidget(link);

    auto* close_row = new QHBoxLayout;
    close_row->addStretch(1);
    auto* close = new QPushButton(QObject::tr("Close"));
    close->setDefault(true);
    QObject::connect(close, &QPushButton::clicked, &dialog, &QDialog::accept);
    close_row->addWidget(close);
    layout->addLayout(close_row);
    dialog.exec();
    if (g_session) g_session->hooks.save();
}

QString StatusText() {
    if (!Settings::values.mouse_play.GetValue() || SwitchedOff()) {
        return QObject::tr("Off. Look around in Ocarina of Time with the mouse.");
    }
    return Ember::SameButtons(Current(), Recommended())
               ? QObject::tr("On, with the recommended keys.")
               : QObject::tr("On, with your own bindings.");
}

void Choose(bool mouse_and_keyboard) {
    auto& on = Settings::values.mouse_play;
    if (on.GetValue() == mouse_and_keyboard) {
        return;
    }
    if (mouse_and_keyboard) {
        if (!Use(Layout::Keyboard)) {
            return;
        }
    } else if (Ember::SameButtons(Current(), Recommended())) {
        Restore();
    }
    on.SetValue(mouse_and_keyboard);
#ifdef EMBER_MOUSE_X11
    if (mouse_and_keyboard && !WindowsServe()) GraphicsBackend::SetForceX11(true); // from the next start on
#endif
    if (g_session) g_session->Refresh();
}

} // namespace EmberMouse

#else

namespace EmberMouse {

void Install(QMainWindow*, Hooks) {}
void GameStarting() {}
void GameStopping() {}
bool ToggleFree() {
    return false;
}
void ShowWindow(QWidget*) {}
QString StatusText() {
    return {};
}
void Choose(bool) {}

} // namespace EmberMouse

#endif
