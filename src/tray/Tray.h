#pragma once

#include "platform/core/AppPaths.h"
#include "platform/gui/TrayIcon.h"
#include "tray/TrayView.h"

#include <QIcon>
#include <QList>
#include <QMenu>
#include <QObject>
#include <QTimer>

#include <chrono>
#include <functional>
#include <optional>

class QAction;

namespace highraven
{

class IconHost;

// The icon of a program that runs without a window, with its state and its menu. The program works
// the same without it: where the desktop has no place for icons, it goes on with none.
class Tray : public QObject
{
    Q_OBJECT

public:
    // An entry with a tick.
    struct Switch {
        QString text;
        // Nothing when it cannot be changed, which grays it.
        std::function<std::optional<bool>()> state;
        // Gives what went wrong, or an empty text.
        std::function<QString(bool on)> set;
        // In place of the text, in the menu of the collector's app (TrayGuest.h).
        QString textBeside = {};
    };
    // An entry that does something, such as opening a dialog.
    struct Command {
        QString text;
        std::function<void()> run;
        // In place of the text, looked at again whenever the menu opens. Empty hides the entry.
        std::function<QString()> changingText = {};
        QString textBeside = {}; // as a switch's
    };
    struct Program {
        App app;
        QString name; // "High Raven Collector", with the folder of a test copy
        std::function<TrayView()> look = {};
        std::function<void()> openUi = {};
        QList<Command> commands = {};
        QList<Switch> switches = {};
        QString stopText = {};
        std::function<void()> stop = {};
        // In place of stopText, looked at again whenever the menu opens.
        std::function<QString()> changingStopText = {};
        QString version = {}; // behind the name, in the menu alone: the tool tip has little room
        QString stopTextBeside = {}; // as a switch's
        // Opens its settings with the page of that name in front, for another program.
        std::function<void(const QString &page)> openSettings = {};
        // Takes the UI's menu into this one, while the icon shows. It may be null.
        IconHost *host = nullptr;

        // The name with the version, as over the menu.
        QString title() const { return version.isEmpty() ? name : name + u' ' + version; }
    };
    struct Timing {
        // At sign-in the taskbar may only be starting.
        std::chrono::milliseconds retry{2000};
        std::chrono::milliseconds giveUp{60000};
        std::chrono::milliseconds look{2000};
    };

    Tray(Program program, TrayPlace place, const Timing &timing, QObject *parent = nullptr);
    ~Tray() override;

    bool isShown() const { return m_icon != nullptr; }
    QMenu &menu() { return m_menu; }

signals:
    void shown();
    // The desktop has no place for it.
    void gaveUp();

private:
    void tryToShow();
    QIcon picture() const;
    void look();
    void lookAtSwitches();
    void lookAtCommands();
    void fillMenu();
    void showGuest();
    void showLines(QList<QAction *> &shown, const QStringList &lines, QAction *before);

    const Program m_program;
    const TrayPlace m_place;
    const Timing m_timing;
    std::chrono::milliseconds m_waited{0};
    QMenu m_menu;
    QList<QAction *> m_lines;
    QAction *m_afterLines = nullptr;
    QAction *m_open = nullptr;     // above the UI's entries while they are here
    QList<QAction *> m_guestLines; // the UI's name, and its lines
    QAction *m_afterGuestLines = nullptr;
    QList<QAction *> m_guest;           // the UI's entries, with their IDs as data
    QList<QAction *> m_guestSeparators; // around its switches
    QAction *m_afterGuest = nullptr;
    QList<QAction *> m_commands;
    QList<QAction *> m_switches;
    QAction *m_stop = nullptr;
    QString m_problem; // with the last switch
    std::optional<TrayView> m_view;
    std::unique_ptr<TrayIcon> m_icon; // goes before the menu
    QTimer m_retry;
    QTimer m_look;
};

} // namespace highraven
