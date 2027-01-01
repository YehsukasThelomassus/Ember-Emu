// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/ember_history_window.h"

#include <atomic>
#include <ctime>
#include <filesystem>
#include <utility>

#include <QCheckBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDialog>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QMetaObject>
#include <QPushButton>
#include <QScrollArea>
#include <QStringList>
#include <QTimer>
#include <QVBoxLayout>

#include "common/fs/path_util.h"
#include "common/logging.h"
#include "core/core.h"
#include "qt_common/config/uisettings.h"
#include "qt_common/qt_common.h"
#include "yuzu/fritchii/ember_settings.h"

namespace EmberHistory {
namespace {

using namespace Ember::SettingsHistory;

constexpr const char* OcarinaOfTime = "0400486024DEC000";
constexpr const char* MaxResolution = "Max Resolution (built-in)";
constexpr int MostLines = 30;

/// A settings file was written since the last copy.
std::atomic<bool> g_changed{};
By g_next{By::Player};

bool On() {
    return qgetenv("FRITCHII_EMBER_HISTORY") != "0" && UISettings::values.ember_history.GetValue();
}

std::filesystem::path ConfigDir() {
    return Common::FS::GetEdenPath(Common::FS::EdenPath::ConfigDir);
}

void SaveIfChanged() {
    if (g_changed) {
        SaveNow();
    }
}

QString When(const Copy& copy) {
    const QDateTime when = QDateTime::fromString(QString::fromStdString(copy.folder),
                                                 QStringLiteral("yyyy-MM-dd HHmmss"));
    return QLocale().toString(when, QStringLiteral("d MMM yyyy, HH:mm"));
}

QString ByText(By by) {
    switch (by) {
    case By::Player:
        return QObject::tr("Changed by you");
    case By::Start:
        return QObject::tr("Found when Ember started");
    case By::AutoSetup:
        return QObject::tr("Ember Auto Setup");
    case By::AdaptiveTuning:
        return QObject::tr("Ember Adaptive Tuning");
    case By::Reset:
        return QObject::tr("Reset to Defaults");
    case By::Restore:
        return QObject::tr("Restored");
    default:
        return QObject::tr("Saved by an older version");
    }
}

QString ChangeText(const Change& change) {
    QString name;
    QString before = EmberSettings::ValueOf(change.label, change.before);
    QString after = EmberSettings::ValueOf(change.label, change.after);
    switch (change.kind) {
    case Kind::Setting:
        name = EmberSettings::NameOf(change.label);
        break;
    case Kind::Mod:
        name = change.label == MaxResolution
                   ? QObject::tr("Max Resolution")
                   : QObject::tr("Mod \"%1\"").arg(QString::fromStdString(change.label));
        after = change.after == "true" ? QObject::tr("on") : QObject::tr("off");
        before = change.after == "true" ? QObject::tr("off") : QObject::tr("on");
        break;
    case Kind::Controls:
        name = QObject::tr("Controls");
        break;
    case Kind::Shortcuts:
        name = QObject::tr("Keyboard shortcuts");
        break;
    case Kind::Folders:
        name = QObject::tr("Folders");
        break;
    default:
        name = QObject::tr("Online settings");
        break;
    }
    if (change.kind != Kind::Mod && !change.game.empty()) {
        name = (change.game == OcarinaOfTime ? QObject::tr("%1 (Ocarina of Time only)")
                                             : QObject::tr("%1 (one game only)"))
                   .arg(name);
    }
    if (after.isEmpty()) {
        return QObject::tr("%1: changed").arg(name);
    }
    return before.isEmpty() ? QObject::tr("%1: now %2").arg(name, after)
                            : QObject::tr("%1: %2 \u2192 %3").arg(name, before, after);
}

QString ChangeList(const std::vector<Change>& changes) {
    QStringList lines;
    for (const Change& change : changes) {
        if (lines.size() == MostLines) {
            lines << QObject::tr("and %1 more").arg(static_cast<int>(changes.size()) - MostLines);
            break;
        }
        lines << ChangeText(change);
    }
    return lines.join(QLatin1Char('\n'));
}

QLabel* Label(const QString& text, const char* object_name) {
    auto* label = new QLabel(text);
    label->setObjectName(QLatin1String(object_name));
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    return label;
}

} // Anonymous namespace

QString SaveNow(const QString& name) {
    g_changed = false;
    const SaveResult result = Save(ConfigDir(), std::exchange(g_next, By::Player),
                                   name.toStdString(), std::time(nullptr));
    if (result.saved == Saved::Failed) {
        LOG_WARNING(Frontend, "Settings history: the settings could not be copied");
        return {};
    }
    if (result.saved == Saved::New) {
        LOG_INFO(Frontend, "Settings history: copy {} saved", result.folder);
    }
    return QString::fromStdString(result.folder);
}

void Watch() {
    if (On()) {
        g_next = By::Start;
        SaveNow();
    }
    QObject::connect(qApp, &QCoreApplication::aboutToQuit, qApp, SaveIfChanged);
}

void Changed() {
    if (!On() || g_changed.exchange(true)) {
        return;
    }
    QMetaObject::invokeMethod(
        qApp, [] { QTimer::singleShot(2000, qApp, SaveIfChanged); }, Qt::QueuedConnection);
}

void NextIs(By by) {
    SaveIfChanged();
    if (On()) {
        g_next = by;
    }
}

bool Restore(const QString& folder) {
    const Restored result =
        Ember::SettingsHistory::Restore(ConfigDir(), folder.toStdString(), std::time(nullptr));
    LOG_INFO(Frontend, "Settings history: restoring {}: {}", folder.toStdString(),
             result == Restored::Done         ? "done"
             : result == Restored::NotSaved   ? "the current settings could not be copied first"
             : result == Restored::Unreadable ? "the copy can't be read"
                                              : "failed, the settings were put back");
    return result == Restored::Done;
}

QString ShowWindow(QWidget* parent) {
    SaveIfChanged();
    std::vector<Copy> copies = List(ConfigDir());
    const bool running = QtCommon::system != nullptr && QtCommon::system->IsPoweredOn();

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("EmberHistory"));
    dialog.setWindowTitle(QObject::tr("Settings History"));
    dialog.setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    dialog.resize(860, 620);
    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(40, 34, 40, 30);
    layout->setSpacing(14);
    layout->addWidget(Label(QObject::tr("Settings History"), "FritchiiDialogTitle"));
    layout->addWidget(Label(QObject::tr("Your settings are copied when they change. Pick a copy to "
                                        "go back to it. Your settings now are saved first. Game "
                                        "saves are never touched."),
                            "FritchiiLead"));

    auto* middle = new QHBoxLayout;
    middle->setSpacing(24);
    auto* list = new QListWidget;
    middle->addWidget(list, 2);
    auto* details = new QWidget;
    auto* detail_rows = new QVBoxLayout(details);
    detail_rows->setContentsMargins(0, 0, 12, 0);
    auto* changed_title = Label(QObject::tr("What changed then"), "FritchiiSection");
    auto* changed = Label({}, "FritchiiLead");
    auto* restore_title = Label(QObject::tr("Restoring it changes"), "FritchiiSection");
    auto* restores = Label({}, "FritchiiLead");
    for (QLabel* const label : {changed_title, changed, restore_title, restores}) {
        detail_rows->addWidget(label);
    }
    detail_rows->addStretch(1);
    auto* scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setWidget(details);
    middle->addWidget(scroll, 3);
    layout->addLayout(middle, 1);

    auto* keep = new QCheckBox(QObject::tr("Copy the settings whenever they change"));
    keep->setToolTip(QObject::tr("The last %1 copies are kept. Copies with a name stay longest.")
                         .arg(static_cast<int>(KeptCopies)));
    keep->setChecked(UISettings::values.ember_history.GetValue());
    layout->addWidget(keep);

    auto* row = new QHBoxLayout;
    row->setSpacing(10);
    auto* save = new QPushButton(QObject::tr("Name the Current Settings..."));
    save->setAutoDefault(false);
    auto* close = new QPushButton(QObject::tr("Close"));
    close->setAutoDefault(false);
    auto* restore = new QPushButton(QObject::tr("Restore"));
    restore->setDefault(true);
    row->addWidget(save);
    row->addStretch(1);
    row->addWidget(close);
    row->addWidget(restore);
    layout->addLayout(row);

    const std::optional<Files> now = Read(ConfigDir());
    const auto fill = [&copies, list] {
        list->clear();
        for (const Copy& copy : copies) {
            list->addItem(When(copy) + QLatin1Char('\n') +
                          (copy.name.empty() ? ByText(copy.by)
                                             : QString::fromStdString(copy.name)));
        }
    };
    const auto show = [&, list, changed_title, changed, restores, restore] {
        restore->setEnabled(false);
        const int index = list->currentRow();
        if (index < 0) {
            changed->setText(QObject::tr("No copies yet."));
            restores->setText({});
            return;
        }
        const Copy& copy = copies[static_cast<size_t>(index)];
        changed_title->setText(QObject::tr("What changed then (%1)").arg(ByText(copy.by)));
        changed->setText(copy.changes.empty() ? QObject::tr("Not known for this copy.")
                                              : ChangeList(copy.changes));
        const auto files = Read(ConfigDir() / "backups" / copy.folder);
        if (!files || !now) {
            restores->setText(QObject::tr("This copy can't be read."));
            return;
        }
        const auto changes = Difference(*now, *files);
        restores->setText(changes.empty() ? QObject::tr("Nothing. These are your settings now.")
                                          : ChangeList(changes));
        restore->setEnabled(!changes.empty() && !running);
        restore->setToolTip(running ? QObject::tr("Stop the game first.") : QString{});
    };
    QObject::connect(list, &QListWidget::currentRowChanged, &dialog, show);
    fill();
    list->setCurrentRow(copies.empty() ? -1 : 0);
    show();

    QObject::connect(save, &QPushButton::clicked, &dialog, [&, list] {
        bool ok = false;
        const QString name = QInputDialog::getText(&dialog, QObject::tr("Settings History"),
                                                   QObject::tr("Name for your settings now:"),
                                                   QLineEdit::Normal, {}, &ok)
                                 .trimmed();
        if (!ok || name.isEmpty()) {
            return;
        }
        if (SaveNow(name).isEmpty()) {
            QMessageBox::warning(&dialog, QObject::tr("Settings History"),
                                 QObject::tr("The settings could not be saved."));
        }
        copies = List(ConfigDir());
        fill();
        list->setCurrentRow(copies.empty() ? -1 : 0);
    });
    QString chosen;
    QObject::connect(restore, &QPushButton::clicked, &dialog, [&, list] {
        chosen = QString::fromStdString(copies[static_cast<size_t>(list->currentRow())].folder);
        dialog.accept();
    });
    QObject::connect(close, &QPushButton::clicked, &dialog, &QDialog::reject);

    dialog.exec();
    UISettings::values.ember_history = keep->isChecked();
    return chosen;
}

} // namespace EmberHistory
