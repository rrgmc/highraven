#pragma once

#include "../collector/TestServer.h"
#include "RealPanels.h"
#include "support/Wait.h"
#include "ui/data/RowModel.h"
#include "ui/rows/RowListView.h"
#include "ui/style/AppStyle.h"

#include <QAction>
#include <QApplication>
#include <QMenu>
#include <QTimeZone>

#include <memory>

namespace highraven::testing
{

// A time zone of whole hours in which `time` is about noon (11:30 to 12:30), so that what a test
// puts hours before it falls on the same day.
inline QTimeZone noonZone(Time time)
{
    using namespace std::chrono;
    const milliseconds ofDay = time.time_since_epoch() % days(1);
    const hours ahead = round<hours>(12h - ofDay); // from -12 h to 12 h
    return QTimeZone::fromSecondsAheadOfUtc(static_cast<int>(seconds(ahead).count()));
}

// The panels over the real collector, in this process. Its clock stands at the time when the test
// began, so that the ages are right. Its days are those of a time zone where that is about noon, so
// that today's Hours have the work of the hours before, whenever the test runs.
struct LivePanels {
    // `config` is what the collector's config.json says.
    explicit LivePanels(const TestServer::Config &config = {}) : LivePanels(config, currentTime())
    {
    }
    LivePanels(const TestServer::Config &config, Time startedAt)
        : timeZone(noonZone(startedAt)),
          server(config, timeZone),
          panels(server.place(), kToken, TestServer::identity().fingerprint())
    {
        server.board.setTime(startedAt);
    }

    Board &board() { return *server.board; }
    CollectorData &data() { return panels.data; }
    Time now() const { return server.board.time(); }
    // False when the collector did not answer.
    bool connect()
    {
        panels.data.start();
        return waitUntil([this] { return panels.data.isLive(); },
                         std::chrono::seconds(30)); // a busy computer
    }
    std::unique_ptr<PanelWidget> make(const QString &type, const QJsonObject &settings = {})
    {
        std::unique_ptr<PanelWidget> panel(panels.registry.type(type).createWidget(nullptr));
        panel->setSaved(settings);
        panel->setSettings(settings);
        return panel;
    }

    QTimeZone timeZone; // of the collector's days and hours
    TestServer server;
    RealPanels panels;
};

// The row of the session or the group with this title, or -1.
inline int rowOf(const QAbstractItemView *view, const QString &text)
{
    for (int row = 0; row < view->model()->rowCount(); ++row) {
        if (view->model()->index(row, 0).data().toString() == text)
            return row;
    }
    return -1;
}

inline QModelIndex indexOf(const QAbstractItemView *view, const QString &text)
{
    const int row = rowOf(view, text);
    return row < 0 ? QModelIndex() : view->model()->index(row, 0);
}

inline QPoint middleOf(const QAbstractItemView *view, const QString &text)
{
    return view->visualRect(indexOf(view, text)).center();
}

// The action with this text in a menu or in the menus in it.
inline QAction *actionOf(const QMenu &menu, const QString &text)
{
    for (QAction *action : menu.actions()) {
        if (action->text() == text)
            return action;
        if (action->menu()) {
            if (QAction *inner = actionOf(*action->menu(), text))
                return inner;
        }
    }
    return nullptr;
}

// A top-level window by its object name, such as a dialog that is open.
inline QWidget *windowNamed(const QString &name)
{
    for (QWidget *widget : QApplication::topLevelWidgets()) {
        if (widget->objectName() == name && widget->isVisible())
            return widget;
    }
    return nullptr;
}

// Does something with a dialog once it is open, while its exec() waits. Gives up after a while, so
// that a test fails instead of hanging.
template <typename Does>
void inDialog(const QString &name, Does does)
{
    auto *timer = new QTimer(qApp);
    QObject::connect(timer, &QTimer::timeout, qApp, [=, tries = 0]() mutable {
        QWidget *dialog = windowNamed(name);
        if (!dialog && ++tries < 500)
            return;
        timer->deleteLater();
        timer->stop();
        if (dialog)
            does(dialog);
    });
    timer->start(10);
}

} // namespace highraven::testing
