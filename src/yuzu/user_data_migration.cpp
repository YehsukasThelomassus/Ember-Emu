// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// Copyright Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <array>
#include <chrono>
#include <exception>
#include <filesystem>
#include <functional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEventLoop>
#include <QFileDialog>
#include <QFont>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QProgressDialog>
#include <QPushButton>
#include <QString>
#include <QStringList>
#include <QThread>
#include <QUrl>
#include <QVBoxLayout>
#include <fmt/format.h>
#include "common/fs/fs_paths.h"
#include "common/fs/path_util.h"
#include "common/fs/profile_migration.h"
#include "common/logging.h"
#include "frontend_common/profile_import.h"
#include "yuzu/user_data_migration.h"

namespace {
namespace fs = std::filesystem;
namespace Migration = Common::FS::ProfileMigration;
using FrontendCommon::ImportPart;
using FrontendCommon::ProfileFolders;
using FrontendCommon::ProfileImportChoice;
using FrontendCommon::ProfileImportPlan;

QString PathText(const fs::path& path) {
    return QString::fromStdString(Common::FS::PathToUTF8String(path));
}

struct OldProfile {
    QString name;
    fs::path user;
    fs::file_time_type used{fs::file_time_type::min()};
};

fs::file_time_type LastUsed(const fs::path& config) {
    std::error_code ec;
    const auto time = fs::last_write_time(config / "qt-config.ini", ec);
    return ec ? fs::file_time_type::min() : time;
}

/// When the profile last saved a game: its newest save file (falling back to qt-config.ini).
fs::file_time_type LastSaved(const fs::path& user, const fs::path& config) {
    auto newest = fs::file_time_type::min();
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(user / NAND_DIR / "user" / "save", ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        std::error_code entry_ec;
        if (it->is_regular_file(entry_ec)) {
            const auto time = it->last_write_time(entry_ec);
            if (!entry_ec) {
                newest = (std::max)(newest, time);
            }
        }
    }
    return newest != fs::file_time_type::min() ? newest : LastUsed(config);
}

/// Every known emulator's data folder there is, the one to suggest first: the last played of
/// Fritchii, Lichii and Eden, then of the older emulators.
std::vector<OldProfile> ListOldProfiles() {
    using namespace Common::FS;
    struct Candidate {
        const char* name;
        EmuPath user;
        EmuPath config;
        int rank; ///< 0: Fritchii, Lichii and Eden, 1: the older emulators
    };
    constexpr std::array candidates{
        Candidate{"Fritchii", FritchiiDir, FritchiiConfigDir, 0},
        Candidate{"Lichii", LichiiDir, LichiiConfigDir, 0},
        Candidate{"Eden", LegacyEdenDir, LegacyEdenConfigDir, 0},
        Candidate{"Citron", CitronDir, CitronConfigDir, 1},
        Candidate{"Sudachi", SudachiDir, SudachiConfigDir, 1},
        Candidate{"Suyu", SuyuDir, SuyuConfigDir, 1},
        Candidate{"Yuzu", YuzuDir, YuzuConfigDir, 1},
    };
    std::vector<std::pair<int, OldProfile>> found;
    for (const auto& candidate : candidates) {
        const auto& user = GetLegacyPath(candidate.user);
        std::error_code ec;
        if (!fs::is_directory(user, ec)) {
            continue;
        }
        found.emplace_back(candidate.rank,
                           OldProfile{QString::fromLatin1(candidate.name), user,
                                      LastSaved(user, GetLegacyPath(candidate.config))});
    }
    std::ranges::stable_sort(found, [](const auto& a, const auto& b) {
        return a.first != b.first ? a.first < b.first : a.second.used > b.second.used;
    });
    std::vector<OldProfile> result;
    for (auto& [rank, profile] : found) {
        result.push_back(std::move(profile));
    }
    return result;
}

QString LastPlayedText(fs::file_time_type time) {
    if (time == fs::file_time_type::min()) {
        return {};
    }
    const auto system = std::chrono::clock_cast<std::chrono::system_clock>(time);
    const auto seconds =
        std::chrono::duration_cast<std::chrono::seconds>(system.time_since_epoch()).count();
    return QLocale().toString(QDateTime::fromSecsSinceEpoch(seconds).date(), QLocale::ShortFormat);
}

/// "850 MB" or "2.4 GB".
QString SizeText(std::uintmax_t bytes) {
    if (bytes < (std::uintmax_t{1} << 30)) {
        return QObject::tr("%1 MB").arg((std::max)(std::uintmax_t{1}, (bytes + (1 << 19)) >> 20));
    }
    return QObject::tr("%1 GB").arg(
        QString::number(static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0), 'f', 1));
}

QString PartText(ImportPart part) {
    switch (part) {
    case ImportPart::Settings:
        return QObject::tr("Settings and controls");
    case ImportPart::Saves:
        return QObject::tr("Saves");
    case ImportPart::System:
        return QObject::tr("System files");
    case ImportPart::Updates:
        return QObject::tr("Installed updates and DLC");
    case ImportPart::Mods:
        return QObject::tr("Mods");
    case ImportPart::Shaders:
        return QObject::tr("Shader cache");
    }
    return {};
}

void Untick(ProfileImportChoice& choice, ImportPart part) {
    switch (part) {
    case ImportPart::Settings:
        choice.settings = false;
        break;
    case ImportPart::Saves:
        choice.saves = false;
        break;
    case ImportPart::System:
        choice.system = false;
        break;
    case ImportPart::Updates:
        choice.updates = false;
        break;
    case ImportPart::Mods:
        choice.mods = false;
        break;
    case ImportPart::Shaders:
        choice.shaders = false;
        break;
    }
}

/// Lines for LogImport.
std::vector<std::string>& PendingLogLines() {
    static std::vector<std::string> lines;
    return lines;
}

/// Runs `work` on another thread behind a box that says `text`. Returns what went wrong, or an
/// empty text.
QString RunBehindProgress(QWidget* parent, const QString& text, const std::function<void()>& work) {
    QProgressDialog progress(parent);
    progress.setWindowTitle(QStringLiteral("Ember"));
    progress.setLabelText(text);
    progress.setRange(0, 0);
    progress.setCancelButton(nullptr);
    progress.setWindowFlag(Qt::WindowCloseButtonHint, false);
    progress.setWindowModality(Qt::ApplicationModal);
    QEventLoop loop;
    bool done = false;
    // Esc closes the box, but the work can't be stopped: show it again.
    QObject::connect(&progress, &QDialog::rejected, &progress, [&progress, &done] {
        if (!done) {
            progress.show();
        }
    });
    QString failure;
    QThread* thread = QThread::create([&] {
        try {
            work();
        } catch (const std::exception& exception) {
            failure = QString::fromUtf8(exception.what());
            if (failure.isEmpty()) {
                failure = QStringLiteral("?");
            }
        }
    });
    QObject::connect(thread, &QThread::finished, &loop, [&] {
        done = true;
        loop.quit();
    });
    thread->start();
    progress.show();
    loop.exec();
    thread->wait();
    delete thread;
    progress.close();
    return failure;
}

enum class NewerAnswer { Replace, Keep, Cancel };

NewerAnswer AskAboutNewer(QWidget* parent, const QStringList& parts) {
    QMessageBox box(QMessageBox::Question, QStringLiteral("Ember"),
                    QObject::tr("Ember has newer data than the other folder for:\n\n%1\n\n"
                                "Replace it? What Ember has now is kept as a backup.")
                        .arg(parts.join(QLatin1Char('\n'))),
                    QMessageBox::NoButton, parent);
    auto* replace = box.addButton(QObject::tr("Replace"), QMessageBox::AcceptRole);
    auto* keep = box.addButton(QObject::tr("Keep Ember's"), QMessageBox::ActionRole);
    auto* cancel = box.addButton(QObject::tr("Cancel Import"), QMessageBox::RejectRole);
    box.setDefaultButton(keep);
    box.setEscapeButton(cancel);
    box.exec();
    if (box.clickedButton() == replace) {
        return NewerAnswer::Replace;
    }
    return box.clickedButton() == keep ? NewerAnswer::Keep : NewerAnswer::Cancel;
}

/// Copies what the player picked and says what it did in one box. Returns whether it copied.
bool RunImport(QWidget* parent, ProfileImportChoice choice, bool has_data) {
    const auto state_dir = FrontendCommon::ProfileImportStateDirectory();
    const auto own = FrontendCommon::OwnProfileFolders();
    const auto from =
        FrontendCommon::FindProfileFolder(fs::path{Common::FS::ToU8String(choice.folder)});
    const QString folder = QString::fromStdString(choice.folder);
    const auto inform = [&](const QString& text) {
        QMessageBox::information(parent, QStringLiteral("Ember"), text);
    };
    if (!from || FrontendCommon::OverlapsOwnProfile(*from, own)) {
        inform(QObject::tr("There is no emulator data to import in\n%1").arg(folder));
        return false;
    }

    ProfileImportPlan plan;
    const auto make_plan = [&] {
        return RunBehindProgress(parent, QObject::tr("Looking at what there is to copy..."), [&] {
            plan = FrontendCommon::PlanProfileImport(*from, own, state_dir, choice);
        });
    };
    QString failure = make_plan();

    if (failure.isEmpty()) {
        QStringList newer;
        for (const auto& part : plan.parts) {
            if (part.own_newer) {
                newer << PartText(part.part);
            }
        }
        if (!newer.isEmpty()) {
            const auto answer = AskAboutNewer(parent, newer);
            if (answer == NewerAnswer::Cancel) {
                return false;
            }
            if (answer == NewerAnswer::Keep) {
                for (const auto& part : plan.parts) {
                    if (part.own_newer) {
                        Untick(choice, part.part);
                    }
                }
                failure = make_plan();
            }
        }
    }
    if (failure.isEmpty() && plan.parts.empty()) {
        inform(QObject::tr("There was nothing to copy. Nothing was changed."));
        return false;
    }
    if (failure.isEmpty()) {
        if (const auto shortage = FrontendCommon::FindSpaceShortage(plan)) {
            inform(QObject::tr("There is not enough free disk space to import your data.\n\n"
                               "Needed: %1\nFree: %2\nFolder: %3\n\nNothing was copied. Free some "
                               "space or pick fewer parts, then choose Help > Import from Another "
                               "Emulator Folder.")
                       .arg(SizeText(shortage->needed), SizeText(shortage->available),
                            PathText(shortage->folder)));
            return false;
        }
    }

    FrontendCommon::ShaderCacheCopyResult shaders;
    const auto run = [&] {
        // The other emulator still running would change files while they are copied.
        const auto used = LastUsed(from->config);
        if (used != fs::file_time_type::min() &&
            fs::file_time_type::clock::now() - used < std::chrono::seconds{3}) {
            return QObject::tr("Another emulator seems to be using that folder.");
        }
        return RunBehindProgress(
            parent, QObject::tr("Copying your data to Ember (%1)...").arg(SizeText(plan.bytes)),
            [&] { shaders = FrontendCommon::RunProfileImport(plan); });
    };
    if (failure.isEmpty()) {
        failure = run();
        if (!failure.isEmpty()) {
            // Everything was put back; one more try (a file another program held, say).
            QThread::sleep(3);
            if (Migration::GetState(state_dir) == Migration::State::Pending) {
                Migration::Recover(state_dir);
            }
            failure = run();
        }
    }

    if (failure.isEmpty()) {
        QStringList lines;
        for (const auto& part : plan.parts) {
            auto files = part.files;
            auto bytes = part.bytes;
            if (part.part == ImportPart::Shaders) {
                files = shaders.files;
                bytes = shaders.bytes;
            }
            lines << QObject::tr("%1: %2 files, %3")
                         .arg(PartText(part.part))
                         .arg(files)
                         .arg(SizeText(bytes));
            PendingLogLines().push_back(fmt::format("Import: {} files ({} MiB) copied for part {}",
                                                    files, bytes >> 20,
                                                    static_cast<int>(part.part)));
        }
        if (shaders.failed != 0) {
            PendingLogLines().push_back(fmt::format("Import: {} shader cache files failed: {}",
                                                    shaders.failed, shaders.first_error));
        }
        QString text = QObject::tr("Your data was copied to Ember's own folder:\n%1\n\n%2\n\n"
                                   "The other folder was not changed:\n%3")
                           .arg(PathText(own.user), lines.join(QLatin1Char('\n')),
                                PathText(from->user));
        if (has_data) {
            text += QObject::tr("\n\nWhat Ember had before is kept next to the new data, in "
                                "folders ending in \".backup\".");
        }
        QMessageBox box(QMessageBox::Information, QStringLiteral("Ember"), text, QMessageBox::Ok,
                        parent);
        auto* open = box.addButton(QObject::tr("Open Folder"), QMessageBox::ActionRole);
        box.exec();
        if (box.clickedButton() == open) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(PathText(own.user)));
        }
        return true;
    }

    if (Migration::GetState(state_dir) == Migration::State::Pending) {
        Migration::Recover(state_dir);
    }
    QMessageBox box(QMessageBox::Warning, QStringLiteral("Ember"),
                    QObject::tr("The data in\n%1\ncould not be copied. Nothing was changed.\n\n%2"
                                "\n\nClose any emulator or program using it, then try again.")
                        .arg(folder, failure),
                    QMessageBox::NoButton, parent);
    auto* later = box.addButton(QObject::tr("Close and Try Again Later"), QMessageBox::AcceptRole);
    box.addButton(QObject::tr("Start Without It"), QMessageBox::RejectRole);
    box.exec();
    if (box.clickedButton() == later) {
        FrontendCommon::RequestProfileImport(choice);
        throw std::runtime_error("The import will be tried again on the next launch.");
    }
    return false;
}

} // namespace

UserDataMigrator::UserDataMigrator(QMainWindow* main_window) {
    // NOTE: Logging is not initialized yet, do not produce logs here.
    const auto state_dir = FrontendCommon::ProfileImportStateDirectory();
    const bool has_data =
        fs::exists(Common::FS::GetEdenPath(Common::FS::EdenPath::ConfigDir) / "qt-config.ini");

    // Help > Import from Another Emulator Folder left a request and restarted Ember.
    if (const auto request = FrontendCommon::TakeProfileImportRequest()) {
        if (!RunImport(main_window, *request, has_data)) {
            Migration::MarkFresh(state_dir);
        }
        return;
    }
    if (!FrontendCommon::NeedsLegacyProfileImport()) {
        return;
    }
    if (Migration::GetState(state_dir) == Migration::State::Pending) {
        Migration::Recover(state_dir); // an import that a crash or power cut interrupted
        if (has_data) {
            QMessageBox::information(
                main_window, QStringLiteral("Ember"),
                QObject::tr("The last import did not finish. Ember's own data was put back.\n"
                            "To try again, choose Help > Import from Another Emulator Folder."));
        }
    }
    // Data that is already there is never replaced without a request from the Help menu.
    if (fs::exists(Common::FS::GetEdenPath(Common::FS::EdenPath::ConfigDir) / "qt-config.ini")) {
        Migration::MarkFresh(state_dir);
        return;
    }
    const auto choice = AskImport(main_window, false);
    if (!choice || !RunImport(main_window, *choice, false)) {
        Migration::MarkFresh(state_dir); // the Help menu can still import later
    }
}

std::optional<ProfileImportChoice> UserDataMigrator::AskImport(QWidget* parent, bool from_menu) {
    const auto profiles = ListOldProfiles();
    if (profiles.empty() && !from_menu) {
        return std::nullopt;
    }
    QDialog dialog(parent);
    dialog.setWindowTitle(from_menu ? QObject::tr("Import from Another Emulator Folder")
                                    : QStringLiteral("Ember"));
    dialog.setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    auto* layout = new QVBoxLayout(&dialog);
    layout->setSpacing(12);
    QFont big = dialog.font();
    // A font sized in pixels (some Linux desktops) has no point size: scale its pixels.
    if (big.pointSizeF() > 0) {
        big.setPointSizeF(big.pointSizeF() * 1.15);
    } else if (big.pixelSize() > 0) {
        big.setPixelSize(static_cast<int>(big.pixelSize() * 1.15 + 0.5));
    }
    auto* text = new QLabel(
        from_menu ? QObject::tr("Copy your data from another emulator?\nEmber restarts to do it. "
                                "The other folder is not changed,\nand what Ember has now is kept "
                                "as a backup.")
                  : QObject::tr("Welcome to Ember.\nCopy your data from an emulator you already "
                                "use?\nIts folder is not changed."),
        &dialog);
    text->setFont(big);
    layout->addWidget(text);
    auto* source = new QComboBox(&dialog);
    source->setFont(big);
    for (const auto& profile : profiles) {
        const QString played = LastPlayedText(profile.used);
        source->addItem(played.isEmpty()
                            ? profile.name
                            : QObject::tr("%1 (last played %2)").arg(profile.name, played),
                        PathText(profile.user));
    }
    layout->addWidget(source);
    auto* where = new QLabel(&dialog);
    where->setTextFormat(Qt::PlainText);
    where->setWordWrap(true);
    layout->addWidget(where);
    auto* choose = new QPushButton(QObject::tr("Choose Another Folder..."), &dialog);
    choose->setAutoDefault(false);
    layout->addWidget(choose);

    const ProfileImportChoice defaults;
    const auto check = [&](const QString& label, const QString& hint, bool on) {
        auto* box = new QCheckBox(label, &dialog);
        box->setFont(big);
        box->setToolTip(hint);
        box->setChecked(on);
        layout->addWidget(box);
        return box;
    };
    auto* settings = check(PartText(ImportPart::Settings),
                           QObject::tr("Settings, controller profiles and per-game settings"),
                           defaults.settings);
    auto* saves = check(PartText(ImportPart::Saves),
                        QObject::tr("Saved games with their users, and play time"), defaults.saves);
    auto* system = check(QObject::tr("System files (keys and firmware)"),
                         QObject::tr("The keys and firmware you installed in the other emulator"),
                         defaults.system);
    auto* updates = check(PartText(ImportPart::Updates),
                          QObject::tr("Also the emulated SD card. This can be large."),
                          defaults.updates);
    auto* mods = check(PartText(ImportPart::Mods),
                       QObject::tr("Mods made for another emulator can cause problems."),
                       defaults.mods);
    auto* shaders = check(PartText(ImportPart::Shaders),
                          QObject::tr("The shaders your games already built. Ember ignores what it "
                                      "can't use."),
                          defaults.shaders);
    const std::array boxes{settings, saves, system, updates, mods, shaders};

    auto* buttons = new QDialogButtonBox(&dialog);
    auto* copy = buttons->addButton(QObject::tr("Import"), QDialogButtonBox::AcceptRole);
    buttons->addButton(from_menu ? QObject::tr("Cancel") : QObject::tr("Start Fresh"),
                       QDialogButtonBox::RejectRole);
    copy->setDefault(true);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    const auto update = [=] {
        where->setText(source->currentData().toString());
        copy->setEnabled(source->currentIndex() >= 0 &&
                         std::ranges::any_of(boxes, [](auto* box) { return box->isChecked(); }));
    };
    for (auto* box : boxes) {
        QObject::connect(box, &QCheckBox::toggled, &dialog, update);
    }
    QObject::connect(source, &QComboBox::currentIndexChanged, &dialog, update);
    QObject::connect(choose, &QPushButton::clicked, &dialog, [&dialog, source] {
        const QString picked = QFileDialog::getExistingDirectory(
            &dialog, QObject::tr("Choose the other emulator's folder"));
        if (picked.isEmpty()) {
            return;
        }
        const auto found = FrontendCommon::FindProfileFolder(
            fs::path{Common::FS::ToU8String(picked.toStdString())});
        if (!found) {
            QMessageBox::information(
                &dialog, QStringLiteral("Ember"),
                QObject::tr("No emulator data was found in that folder.\n\nChoose the emulator's "
                            "data folder. For a portable emulator that is the \"user\" folder "
                            "beside its program."));
            return;
        }
        if (FrontendCommon::OverlapsOwnProfile(*found, FrontendCommon::OwnProfileFolders())) {
            QMessageBox::information(&dialog, QStringLiteral("Ember"),
                                     QObject::tr("That is the folder Ember uses itself."));
            return;
        }
        const QString path = PathText(found->user);
        int index = source->findData(path);
        if (index < 0) {
            source->addItem(path, path);
            index = source->count() - 1;
        }
        source->setCurrentIndex(index);
    });
    update();
    layout->addWidget(buttons);
    if (dialog.exec() != QDialog::Accepted) {
        return std::nullopt;
    }
    ProfileImportChoice choice;
    choice.folder = source->currentData().toString().toStdString();
    choice.settings = settings->isChecked();
    choice.saves = saves->isChecked();
    choice.system = system->isChecked();
    choice.updates = updates->isChecked();
    choice.mods = mods->isChecked();
    choice.shaders = shaders->isChecked();
    return choice;
}

void UserDataMigrator::LogImport() {
    for (const auto& line : PendingLogLines()) {
        LOG_INFO(Frontend, "{}", line);
    }
    PendingLogLines().clear();
}
