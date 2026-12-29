#pragma once

#include "support/Wait.h"
#include "ui/data/CollectorData.h"

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QMenu>
#include <QModelIndex>
#include <QPoint>
#include <QTabWidget>
#include <QTimeZone>

#include <chrono>
#include <utility>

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

// Brings the tab with this title to the front. A panel loads nothing while its tab is behind
// another.
inline bool showTab(const QWidget *window, const QString &title)
{
    for (QTabWidget *tabs : window->findChildren<QTabWidget *>()) {
        for (int index = 0; index < tabs->count(); ++index) {
            if (tabs->tabText(index) == title) {
                tabs->setCurrentIndex(index);
                return true;
            }
        }
    }
    return false;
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

// Does something with a dialog once it is open, while its exec() waits. Gives up after waitLimit(),
// so that a test fails instead of hanging.
template <typename Does>
void inDialog(const QString &name, Does does)
{
    onDialogShown(name, std::move(does));
}

// The state in words beside the status, then the title, and the pills at the right. Full has them
// on two lines, with the state as a symbol.
inline SessionLook onOneLine(SessionLook look = {.status = SessionLook::Status::Label})
{
    look.title = SessionLook::Title::Beside;
    look.pills = SessionLook::Pills::Right;
    return look;
}

// So, with every pill and number, also those that a new layout leaves out.
inline SessionLook everyPart()
{
    return onOneLine({.status = SessionLook::Status::Label, .workingTime = true});
}

// Of one account alone there is no pill.
inline void useTwoAccounts(CollectorData &data)
{
    data.setAccounts({{.id = QStringLiteral("1"),
                       .agent = QStringLiteral("claude"),
                       .name = QStringLiteral("work"),
                       .places = {}},
                      {.id = QStringLiteral("2"),
                       .agent = QStringLiteral("claude"),
                       .name = QStringLiteral("home"),
                       .places = {}}});
}

// Every list that has chosen no layout looks like this.
inline void useLook(CollectorData &data, const SessionLook &look, const RowsLook &rows = {})
{
    SessionLayoutSet set;
    set.setDefault(look == SessionLook() ? QString(SessionLayoutSet::kFull)
                                         : set.add(QStringLiteral("Test"), look));
    set.setRows(rows);
    data.layouts().change(set);
}

inline void useRows(CollectorData &data, const RowsLook &rows)
{
    useLook(data, {}, rows);
}

} // namespace highraven::testing
