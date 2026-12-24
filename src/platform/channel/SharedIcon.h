#pragma once

#include "platform/core/AppPaths.h"
#include "platform/core/Pace.h"

#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTimer>

#include <chrono>
#include <functional>
#include <optional>

class QJsonObject;
class QLocalSocket;

namespace highraven
{

class ProgramChannel;

// How the UI puts its menu into the icon of the collector's app, so that a computer with both shows
// one icon (docs/design.md, "One icon for both"). The UI asks {"do":"shareIcon"} over the channel
// of Watcher (ProgramChannel.h), and with the yes the connection stays open. From then on each side
// sends lines of JSON:
//
//   UI:   {"menu":{"lines":[...],"entries":[{"id":0,"text":"...","enabled":true,"on":false}]}}
//   UI:   {"front":true}          the window is to come to the front
//   App:  {"look":true}           the menu opens: how is it now?
//   App:  {"run":0,"on":true}     that entry was clicked; "on" is what a switch becomes
//
// The connection is what holds them together: when it ends, however that comes, the UI shows an
// icon of its own again, as a hidden window would be lost without one.

// What the UI adds to the menu.
struct SharedMenu {
    struct Entry {
        int id = 0;
        QString text;
        bool enabled = true;
        std::optional<bool> on = {}; // a switch, and how it is

        bool operator==(const Entry &) const = default;
    };
    QStringList lines;
    QList<Entry> entries;

    bool operator==(const SharedMenu &) const = default;
};

// The end of the app that has the icon.
class IconHost : public QObject
{
    Q_OBJECT

public:
    // How long the opening menu waits for the UI to say how it is now.
    static constexpr std::chrono::milliseconds kLookTime{200};

    explicit IconHost(ProgramChannel &channel, QObject *parent = nullptr);
    ~IconHost() override;

    // Whether the icon shows. Without it a UI is refused, or sent away.
    void setShown(bool shown);
    // Nothing without a UI.
    const std::optional<SharedMenu> &menu() const { return m_menu; }
    // Asks how the menu is now, and waits kLookTime for it at most.
    void look();
    // `on` is for a switch: what it becomes.
    void run(int id, bool on);

signals:
    // Also when the UI came or went.
    void menuChanged();
    void frontWanted();

private:
    bool take(QLocalSocket *socket);
    void read(QLocalSocket *socket);
    void drop();

    QPointer<ProgramChannel> m_channel;
    QPointer<QLocalSocket> m_guest;
    std::optional<SharedMenu> m_menu;
    bool m_shown = false;
    bool m_looked = false; // a menu came since the last look()
};

// The end of the UI.
class IconGuest : public QObject
{
    Q_OBJECT

public:
    struct Does {
        std::function<SharedMenu()> menu;
        std::function<void(int id, bool on)> run;
    };
    struct Timing {
        // How long start() waits for a yes, before the UI shows an icon of its own meanwhile.
        std::chrono::milliseconds first{500};
        // An app that has not answered by then is asked again later.
        std::chrono::milliseconds answer{5000};
        std::chrono::milliseconds retry = paced(std::chrono::seconds(5));
    };

    IconGuest(const AppPaths &paths, Does does, const Timing &timing, QObject *parent = nullptr);
    ~IconGuest() override;

    // Asks now, and again whenever there is no icon to share.
    void start();
    bool isJoined() const { return m_joined; }
    void askForFront();

signals:
    void joined();
    void left();

private:
    void ask();
    void read();
    void leave();
    void sendMenu();
    void send(const QJsonObject &message);

    const AppPaths m_paths;
    const Does m_does;
    const Timing m_timing;
    QPointer<QLocalSocket> m_socket;
    bool m_joined = false;
    QTimer m_retry;
    QTimer m_answer;
};

} // namespace highraven
