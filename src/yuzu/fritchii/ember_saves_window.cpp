// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/ember_saves_window.h"

#include <ctime>
#include <exception>
#include <filesystem>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#ifdef _WIN32
#include <array>
#include <windows.h>
#else
#include <unistd.h>
#endif

#include <QCheckBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>

#include "common/fs/path_util.h"
#include "common/logging.h"
#include "core/core.h"
#include "core/loader/loader.h"
#include "qt_common/config/uisettings.h"
#include "qt_common/qt_common.h"
#include "yuzu/fritchii/ember_saves.h"
#include "yuzu/fritchii/ember_settings.h"

namespace EmberSaves {
namespace {

using namespace Ember;
namespace fs = std::filesystem;

/// This many games that ended by themselves, one after the other, are worth a question.
constexpr int WorthAsking = 2;

fs::path Saves() {
    return Common::FS::GetEdenPath(Common::FS::EdenPath::SaveDir) / "user" / "save" /
           "0000000000000000";
}
fs::path RunningFile() {
    return Common::FS::GetEdenPath(Common::FS::EdenPath::ConfigDir) / "ember-running.txt";
}

bool On() {
    return qgetenv("FRITCHII_EMBER_SAVE_COPIES") != "0" &&
           UISettings::values.ember_save_copies.GetValue();
}

#ifdef _WIN32
std::wstring ProgramOf(HANDLE process) {
    std::array<wchar_t, 1024> path{};
    DWORD length = static_cast<DWORD>(path.size());
    return QueryFullProcessImageNameW(process, 0, path.data(), &length)
               ? std::wstring{path.data(), length}
               : std::wstring{};
}
u64 ThisProcess() {
    return GetCurrentProcessId();
}
/// Process numbers are used again: only this same program counts.
bool Runs(u64 process) {
    if (process == 0 || process == ThisProcess()) {
        return false;
    }
    const HANDLE handle =
        OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(process));
    if (handle == nullptr) {
        return false;
    }
    DWORD code{};
    const bool runs = GetExitCodeProcess(handle, &code) && code == STILL_ACTIVE &&
                      ProgramOf(handle) == ProgramOf(GetCurrentProcess());
    CloseHandle(handle);
    return runs;
}
#else
u64 ThisProcess() {
    return static_cast<u64>(getpid());
}
bool Runs(u64 process) {
    if (process == 0 || process == ThisProcess()) {
        return false;
    }
    std::error_code none, error;
    const fs::path other = fs::read_symlink("/proc/" + std::to_string(process) + "/exe", error);
    return !error && other == fs::read_symlink("/proc/self/exe", none);
}
#endif

struct Game {
    u64 title{};
    std::string name;
};
/// The game that was started last, for its end: the system no longer knows it by then.
std::optional<Game> g_game;

void Copy(const char* when) {
    if (!g_game || !On()) {
        return;
    }
    try {
        const auto kept = SaveCopies::Keep(Saves(), g_game->title, g_game->name, std::time(nullptr));
        LOG_INFO(Frontend, "Ember save copy {}: {}", when,
                 kept == SaveCopies::Kept::New        ? "made"
                 : kept == SaveCopies::Kept::Same     ? "the newest one is the same"
                 : kept == SaveCopies::Kept::NoSave   ? "the game has no saves yet"
                 : kept == SaveCopies::Kept::TooLarge ? "not made, the saves are too large"
                                                      : "failed");
    } catch (const std::exception&) {
        LOG_ERROR(Frontend, "Ember save copy {}: failed", when);
    }
}

QString When(const SaveCopies::Copy& copy) {
    const QDateTime when = QDateTime::fromString(QString::fromStdString(copy.folder).left(17),
                                                 QStringLiteral("yyyy-MM-dd HHmmss"));
    return QLocale().toString(when, QStringLiteral("ddd d MMM yyyy, HH:mm"));
}
QString NameOf(u64 title, const std::string& game) {
    return game.empty() ? QStringLiteral("%1").arg(title, 16, 16, QLatin1Char('0')).toUpper()
                        : QString::fromStdString(game);
}

QLabel* Text(const QString& text, const char* name) {
    auto* label = new QLabel(text);
    label->setObjectName(QString::fromLatin1(name));
    label->setWordWrap(true);
    return label;
}

} // Anonymous namespace

void GameStarting() {
    Game game;
    game.title = QtCommon::system->GetApplicationProcessProgramID();
    if (QtCommon::system->GetGameName(game.name) != Loader::ResultStatus::Success) {
        game.name.clear();
    }
    g_game = game;
    Copy("before the game");
    LastGame::Started(RunningFile(), game.title, game.name, ThisProcess());
}

void GameStopping() {
    LastGame::Ended(RunningFile());
}

void GameStopped() {
    LastGame::Ended(RunningFile());
    Copy("after the game");
    g_game.reset();
}

bool AfterCrash(QWidget* parent, const Ways& ways) {
    const auto last = LastGame::Look(RunningFile(), &Runs);
    if (!last) {
        return false;
    }
    LOG_WARNING(Frontend, "Ember: the last game did not end properly, {} in a row",
                last->in_a_row);
    if (last->in_a_row < WorthAsking) {
        return false;
    }
    LastGame::Asked(RunningFile());
    QMessageBox box(QMessageBox::Information, QObject::tr("The game ended by itself"),
                    QObject::tr("%1 ended by itself the last %2 times.")
                        .arg(NameOf(last->title, last->game))
                        .arg(last->in_a_row),
                    QMessageBox::NoButton, parent);
    box.setInformativeText(
        QObject::tr("Did it start after a change of settings? Settings History takes you back to "
                    "the ones that worked. If a save no longer loads, Earlier Saves has copies "
                    "from before.\n\nA log helps to find the cause if you report it."));
    auto* history = box.addButton(QObject::tr("Settings History..."), QMessageBox::ActionRole);
    auto* saves = box.addButton(QObject::tr("Earlier Saves..."), QMessageBox::ActionRole);
    auto* log = box.addButton(QObject::tr("Export Log..."), QMessageBox::ActionRole);
    box.setDefaultButton(box.addButton(QObject::tr("Not now"), QMessageBox::RejectRole));
    box.exec();
    if (box.clickedButton() == history) {
        ways.settings_history();
    } else if (box.clickedButton() == saves) {
        ShowWindow(parent, {});
    } else if (box.clickedButton() == log) {
        ways.export_log();
    }
    return true;
}

void ShowWindow(QWidget* parent, const std::function<bool()>& emulation_running) {
    std::vector<SaveCopies::Copy> copies = SaveCopies::List(Saves());

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("EmberSaves"));
    dialog.setWindowTitle(QObject::tr("Earlier Saves"));
    dialog.setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    dialog.resize(640, 560);
    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(40, 34, 40, 30);
    layout->setSpacing(14);
    layout->addWidget(Text(QObject::tr("Earlier Saves"), "FritchiiDialogTitle"));
    layout->addWidget(Text(QObject::tr("Ember copies a game's saves when you start it and when you "
                                       "close it. Pick one to go back to it. The saves there now "
                                       "are copied first. Everything stays on this PC."),
                           "FritchiiLead"));
    auto* list = new QListWidget;
    layout->addWidget(list, 1);
    auto* keep = new QCheckBox(QObject::tr("Copy the saves by itself"));
    keep->setToolTip(QObject::tr("The last %1 copies of each game are kept, and one of each of the "
                                 "last %2 days it was played.")
                         .arg(SaveCopies::KeptNewest)
                         .arg(SaveCopies::KeptDays));
    keep->setChecked(UISettings::values.ember_save_copies.GetValue());
    layout->addWidget(keep);

    auto* row = new QHBoxLayout;
    row->setSpacing(10);
    auto* folder = new QPushButton(QObject::tr("Open Folder"));
    folder->setAutoDefault(false);
    auto* close = new QPushButton(QObject::tr("Close"));
    close->setDefault(true);
    auto* restore = new QPushButton(QObject::tr("Restore..."));
    restore->setAutoDefault(false);
    row->addWidget(folder);
    row->addStretch(1);
    row->addWidget(close);
    row->addWidget(restore);
    layout->addLayout(row);

    const auto fill = [&] {
        list->clear();
        for (const auto& copy : copies) {
            list->addItem(When(copy) + QLatin1Char('\n') + NameOf(copy.title, copy.game) +
                          (copy.before_restore ? QObject::tr(" (before an earlier save came back)")
                                               : QString{}));
        }
        list->setCurrentRow(copies.empty() ? -1 : 0);
        restore->setEnabled(!copies.empty());
        folder->setEnabled(!copies.empty());
    };
    fill();
    if (copies.empty()) {
        list->addItem(QObject::tr("No copies yet. The first one is made when you start a game "
                                  "that has saves."));
        list->setEnabled(false);
    }

    QObject::connect(folder, &QPushButton::clicked, &dialog, [] {
        const std::u8string path = SaveCopies::Store(Saves()).u8string();
        QDesktopServices::openUrl(QUrl::fromLocalFile(
            QString::fromUtf8(reinterpret_cast<const char*>(path.data()),
                              static_cast<qsizetype>(path.size()))));
    });
    QObject::connect(close, &QPushButton::clicked, &dialog, &QDialog::accept);
    QObject::connect(restore, &QPushButton::clicked, &dialog, [&] {
        const int index = list->currentRow();
        if (index < 0 || static_cast<size_t>(index) >= copies.size()) {
            return;
        }
        if (emulation_running && emulation_running()) {
            QMessageBox::information(&dialog, QObject::tr("Earlier Saves"),
                                     QObject::tr("Close the game first."));
            return;
        }
        const SaveCopies::Copy copy = copies[static_cast<size_t>(index)];
        if (QMessageBox::question(
                &dialog, QObject::tr("Earlier Saves"),
                QObject::tr("Go back to the saves of %1 from %2?\n\nWhat you played since is kept "
                            "as a copy in this list.")
                    .arg(NameOf(copy.title, copy.game), When(copy)),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
            return;
        }
        bool done = false;
        try {
            done = SaveCopies::Restore(Saves(), copy, std::time(nullptr));
        } catch (const std::exception&) {
        }
        LOG_INFO(Frontend, "Ember: an earlier save {}", done ? "came back" : "could not be restored");
        QMessageBox::information(
            &dialog, QObject::tr("Earlier Saves"),
            done ? QObject::tr("Done. The game continues from there.")
                 : QObject::tr("That didn't work. Your saves are as they were. Is the disk full, or "
                               "another program using them?"));
        copies = SaveCopies::List(Saves());
        fill();
    });

    dialog.exec();
    UISettings::values.ember_save_copies = keep->isChecked();
}

} // namespace EmberSaves
