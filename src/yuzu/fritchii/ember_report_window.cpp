// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/ember_report_window.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <functional>
#include <utility>

#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QToolTip>
#include <QVBoxLayout>

#include "common/fs/atomic_file.h"
#include "common/fs/file.h"
#include "common/fs/path_util.h"
#include "common/logging.h"
#include "qt_common/config/uisettings.h"
#include "yuzu/fritchii/ember_report.h"

namespace EmberReport {
namespace {

using Ember::PlayReport;

std::filesystem::path FilePath() {
    return Common::FS::GetEdenPath(Common::FS::EdenPath::ConfigDir) / "ember-sessions.ini";
}

std::vector<PlayReport> Load() {
    return Ember::ParseReports(
        Common::FS::ReadStringFromFile(FilePath(), Common::FS::FileType::BinaryFile));
}

QString When(const PlayReport& report) {
    return QLocale().toString(QDateTime::fromSecsSinceEpoch(report.when), QLocale::ShortFormat);
}

/// Frame times through the session: the average as a line, the slowest frames as light bars, the
/// goal dashed. Lower is better. All colours are the palette's.
class Graph : public QWidget {
public:
    explicit Graph(QWidget* parent) : QWidget(parent) {
        setMinimumHeight(110);
        setMouseTracking(true);
    }
    void Show(const PlayReport& report) {
        columns = report.graph;
        goal = report.goal_ms;
        // One long freeze must not flatten the rest: bars over the top are cut off there.
        top = std::max(goal, 1000.0 / 60) * 3;
        for (const auto& [average, worst] : columns) {
            top = std::max(top, average * 1.3);
        }
        setVisible(columns.size() >= 2);
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF area = Area();
        const auto y = [&](double ms) {
            return area.bottom() - std::min(ms / top, 1.0) * area.height();
        };
        const double step = area.width() / static_cast<double>(columns.size());
        const QColor accent = palette().color(QPalette::Highlight);

        QColor light = accent;
        light.setAlphaF(0.35f);
        QPainterPath line;
        for (size_t i = 0; i < columns.size(); ++i) {
            const auto& [average, worst] = columns[i];
            const double x = area.left() + step * static_cast<double>(i);
            painter.fillRect(QRectF(QPointF(x, y(worst)),
                                    QPointF(x + std::max(step - 2, 1.0), area.bottom())),
                             light);
            const QPointF point(x + step / 2, y(average));
            i == 0 ? line.moveTo(point) : line.lineTo(point);
        }
        if (goal > 0) {
            painter.setPen(QPen(palette().color(QPalette::PlaceholderText), 1, Qt::DashLine));
            painter.drawLine(QPointF(area.left(), y(goal)), QPointF(area.right(), y(goal)));
            painter.drawText(QRectF(0, y(goal) - 10, area.left() - 8, 20),
                             Qt::AlignRight | Qt::AlignVCenter,
                             QObject::tr("%1 ms").arg(goal, 0, 'f', 1));
        }
        painter.setPen(QPen(accent, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawPath(line);
    }
    void mouseMoveEvent(QMouseEvent* event) override {
        const QRectF area = Area();
        const double place = (event->position().x() - area.left()) / area.width();
        if (place < 0 || place >= 1 || columns.empty()) {
            QToolTip::hideText();
            return;
        }
        const auto& [average, worst] =
            columns[static_cast<size_t>(place * static_cast<double>(columns.size()))];
        QToolTip::showText(event->globalPosition().toPoint(),
                           QObject::tr("Average %1 ms, slowest %2 ms")
                               .arg(static_cast<double>(average), 0, 'f', 1)
                               .arg(static_cast<double>(worst), 0, 'f', 1),
                           this);
    }

private:
    [[nodiscard]] QRectF Area() const {
        return QRectF(rect()).adjusted(64, 4, -4, -4);
    }

    std::vector<std::pair<float, float>> columns;
    double goal{};
    double top{1};
};

QLabel* Label(const QString& text, const char* object_name) {
    auto* label = new QLabel(text);
    label->setObjectName(QLatin1String(object_name));
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    return label;
}

} // Anonymous namespace

bool Wanted() {
    return qgetenv("FRITCHII_EMBER_REPORT") != "0" && UISettings::values.ember_report.GetValue();
}

void Keep(std::vector<PlayReport> parts) {
    if (!Wanted()) {
        return;
    }
    std::vector<PlayReport> reports = Load();
    bool added = false;
    for (PlayReport& part : parts) {
        added |= Ember::AddReport(reports, std::move(part));
    }
    if (added &&
        !Common::FS::ReplaceFileContents(FilePath(), Ember::SerializeReports(reports))) {
        LOG_WARNING(Frontend, "Performance report: the session could not be saved");
    }
}

bool ShowWindow(QWidget* parent, bool game_running) {
    std::vector<PlayReport> reports = Load();
    std::ranges::reverse(reports); // newest first

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("EmberReport"));
    dialog.setWindowTitle(QObject::tr("Performance Report"));
    dialog.setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    dialog.resize(760, 720);
    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(40, 34, 40, 30);
    layout->setSpacing(14);
    layout->addWidget(Label(QObject::tr("How Ocarina of Time ran"), "FritchiiDialogTitle"));
    layout->addWidget(Label(
        reports.empty() ? QObject::tr("Nothing yet. Play for a few minutes, stop the game and "
                                      "look here again.")
        : game_running  ? QObject::tr("The game you are playing now is added when you stop it.")
                        : QObject::tr("Only real play counts: no menus, no loading, not while the "
                                      "controller lies idle. Everything stays on this PC."),
        "FritchiiLead"));

    auto* session = new QComboBox;
    auto* other = new QComboBox;
    other->addItem(QObject::tr("Nothing"));
    for (const PlayReport& report : reports) {
        const QString text = QObject::tr("%1, %2 min of play")
                                 .arg(When(report))
                                 .arg(std::lround(report.play_seconds / 60));
        session->addItem(text);
        other->addItem(text);
    }
    auto* const picks = new QWidget;
    auto* pick_row = new QHBoxLayout(picks);
    pick_row->setContentsMargins(0, 0, 0, 0);
    pick_row->setSpacing(10);
    pick_row->addWidget(Label(QObject::tr("Session"), "FritchiiSection"));
    pick_row->addWidget(session, 1);
    pick_row->addWidget(Label(QObject::tr("Compare with"), "FritchiiSection"));
    pick_row->addWidget(other, 1);
    picks->setVisible(!reports.empty());
    layout->addWidget(picks);

    auto* graph = new Graph(&dialog);
    auto* graph_text = Label(QObject::tr("Time per frame, from start to end. Line: average. Light "
                                         "bars: slowest frame. Lower is better."),
                             "FritchiiSection");
    layout->addWidget(graph);
    layout->addWidget(graph_text);

    auto* scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    layout->addWidget(scroll, 1);

    const auto show = [&, scroll, graph, graph_text, session, other] {
        auto* content = new QWidget;
        auto* grid = new QGridLayout(content);
        grid->setContentsMargins(0, 0, 12, 0);
        grid->setHorizontalSpacing(24);
        grid->setVerticalSpacing(10);
        int row = 0;
        const auto add = [&](const std::vector<std::string>& cells, bool heading = false) {
            for (size_t i = 0; i < cells.size(); ++i) {
                grid->addWidget(Label(QString::fromStdString(cells[i]),
                                      i == 0 || heading ? "FritchiiSection" : "FritchiiLead"),
                                row, static_cast<int>(i), Qt::AlignTop);
            }
            ++row;
        };
        graph->setVisible(false);
        if (const int first = session->currentIndex(); first >= 0) {
            const PlayReport& report = reports[static_cast<size_t>(first)];
            if (const int second = other->currentIndex(); second <= 0) {
                for (const Ember::Row& line : Ember::Describe(report)) {
                    add({line.name, line.value});
                }
                add({QObject::tr("Picture settings").toStdString(), ""});
                for (const auto& [name, value] : report.settings) {
                    add({name, value});
                }
                grid->setColumnStretch(1, 1);
                graph->Show(report);
            } else {
                const PlayReport& compared = reports[static_cast<size_t>(second - 1)];
                const Ember::Comparison comparison = Ember::Compare(report, compared);
                for (const std::string& note : comparison.notes) {
                    grid->addWidget(Label(QString::fromStdString(note), "FritchiiLead"), row++, 0,
                                    1, 4);
                }
                add({"", When(report).toStdString(), When(compared).toStdString(),
                     QObject::tr("Second against first").toStdString()},
                    true);
                for (const Ember::ComparedRow& line : comparison.rows) {
                    add({line.name, line.first, line.second, line.difference});
                }
            }
        }
        graph_text->setVisible(graph->isVisibleTo(graph->parentWidget()));
        grid->setRowStretch(row, 1);
        scroll->setWidget(content);
    };
    QObject::connect(session, &QComboBox::currentIndexChanged, &dialog, show);
    QObject::connect(other, &QComboBox::currentIndexChanged, &dialog, show);
    show();

    auto* measure = new QCheckBox(QObject::tr("Keep a report of each session"));
    measure->setChecked(UISettings::values.ember_report.GetValue());
    layout->addWidget(measure);

    auto* row = new QHBoxLayout;
    row->setSpacing(10);
    auto* copy = new QPushButton(QObject::tr("Copy as Text"));
    copy->setAutoDefault(false);
    copy->setEnabled(!reports.empty());
    QObject::connect(copy, &QPushButton::clicked, &dialog, [&, copy, session, other] {
        const PlayReport& report = reports[static_cast<size_t>(session->currentIndex())];
        const int second = other->currentIndex();
        const std::string text =
            second <= 0
                ? Ember::AsText(report, When(report).toStdString())
                : Ember::AsText(report, When(report).toStdString(),
                                reports[static_cast<size_t>(second - 1)],
                                When(reports[static_cast<size_t>(second - 1)]).toStdString());
        QGuiApplication::clipboard()->setText(QString::fromStdString(text));
        copy->setText(QObject::tr("Copied"));
    });
    auto* close = new QPushButton(QObject::tr("Close"));
    close->setDefault(true);
    QObject::connect(close, &QPushButton::clicked, &dialog, &QDialog::accept);
    row->addWidget(copy);
    row->addStretch(1);
    row->addWidget(close);
    layout->addLayout(row);

    dialog.exec();
    if (measure->isChecked() == UISettings::values.ember_report.GetValue()) {
        return false;
    }
    UISettings::values.ember_report = measure->isChecked();
    return true;
}

} // namespace EmberReport
