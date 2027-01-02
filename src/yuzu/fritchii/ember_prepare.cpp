// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/ember_prepare.h"

#include <QMessageBox>
#include <QObject>
#include <QPushButton>

#include "common/logging.h"
#include "video_core/nx2_first_list.h"

namespace EmberPrepare {

u64 OfferOnce(QWidget* parent) {
    const u64 title = VideoCommon::Nx2Predict::GetFirstList().TakeReady();
    if (title == 0) {
        return 0;
    }
    QMessageBox box(QMessageBox::Information, QObject::tr("Prepare this game's shaders"),
                    QObject::tr("Ember has now seen enough of this game to prepare its other "
                                "shaders ahead of time."),
                    QMessageBox::NoButton, parent);
    box.setInformativeText(QObject::tr(
        "It happens once, at the next start, and can take a while on a small processor. Places "
        "you visit for the first time should stutter less afterwards. \"Play now\" on that "
        "screen skips the wait."));
    auto* now = box.addButton(QObject::tr("Start and prepare"), QMessageBox::AcceptRole);
    box.addButton(QObject::tr("Next time I play"), QMessageBox::RejectRole);
    box.setDefaultButton(now);
    box.exec();
    const bool start = box.clickedButton() == now;
    LOG_INFO(Frontend, "Ember: first shader list offered, {}", start ? "starting" : "later");
    return start ? title : 0;
}

} // namespace EmberPrepare
