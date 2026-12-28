#include "ui/CollectorMenu.h"

#include "platform/channel/Channel.h"
#include "platform/channel/Foreground.h"
#include "platform/channel/SharedMenu.h"

#include <QDeadlineTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>

#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

constexpr auto kConnectTime = 200ms;

void ask(QLocalSocket &socket, const QJsonObject &request)
{
    socket.write(QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n');
    socket.flush();
}

// Asks for a window of the app, and says whether there is an app to ask.
bool send(const AppPaths &paths, const QJsonObject &request, QObject *parent)
{
    auto *socket = new QLocalSocket(parent);
    if (!connectToProgram(*socket, paths, App::Watcher, kConnectTime)) {
        delete socket;
        return false;
    }
    QObject::connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
    allowForeground(serverProcessOf(*socket)); // for the window that opens there
    ask(*socket, request);
    return true;
}

// macOS would move an entry with a name such as "Settings..." into the app's own menu.
void keepHere(QAction *action)
{
    action->setMenuRole(QAction::NoRole);
}

} // namespace

CollectorMenu::CollectorMenu(const AppPaths &paths, QWidget *parent,
                             std::chrono::milliseconds lookTime)
    : QMenu(tr("&Collector"), parent), m_paths(paths), m_lookTime(lookTime)
{
    setObjectName(u"collectorMenu"_s);
    showNoApp(); // never empty, as macOS would not open it
    connect(this, &QMenu::aboutToShow, this, &CollectorMenu::look);
}

CollectorMenu::~CollectorMenu()
{
    stopLooking();
}

void CollectorMenu::look()
{
    stopLooking();
    auto *socket = new QLocalSocket(this);
    if (!connectToProgram(*socket, m_paths, App::Watcher, kConnectTime)) {
        delete socket;
        showNoApp();
        return;
    }
    m_looking = socket;
    connect(socket, &QLocalSocket::readyRead, this, &CollectorMenu::read);
    connect(socket, &QLocalSocket::disconnected, this, [this] {
        stopLooking();
        showNoApp();
    });
    ask(*socket, {{"do"_L1, "menu"_L1}});
    const QDeadlineTimer deadline(m_lookTime);
    while (m_looking && !deadline.hasExpired()) {
        if (!m_looking->waitForReadyRead(static_cast<int>(deadline.remainingTime())))
            break;
    }
    if (m_looking) {
        clear();
        showLine(tr("Waiting for the collector's app..."));
    }
}

void CollectorMenu::read()
{
    if (!m_looking || (!m_looking->canReadLine() && m_looking->bytesAvailable() <= kLongestAnswer))
        return;
    const QJsonObject answer = QJsonDocument::fromJson(m_looking->readLine()).object();
    stopLooking();
    // A headless Watcher has no menu.
    if (const QJsonValue menu = answer.value("menu"_L1); menu.isObject())
        showMenu(sharedMenuFrom(menu.toObject()));
    else
        showNoApp();
}

void CollectorMenu::stopLooking()
{
    if (QLocalSocket *socket = std::exchange(m_looking, nullptr)) {
        socket->disconnect(this);
        socket->abort();
        socket->deleteLater();
    }
}

void CollectorMenu::showMenu(const SharedMenu &menu)
{
    clear();
    for (const QString &line : menu.lines)
        showLine(line);
    addSeparator();
    // Lines between what opens a window, the switches and the stop, as in the icon's menu.
    bool inSwitches = false;
    for (const SharedMenu::Entry &entry : menu.entries) {
        if (entry.on.has_value() != inSwitches) {
            inSwitches = !inSwitches;
            addSeparator();
        }
        QAction *action = addAction(entry.text);
        keepHere(action);
        action->setEnabled(entry.enabled);
        action->setCheckable(entry.on.has_value());
        action->setChecked(entry.on.value_or(false));
        connect(action, &QAction::triggered, this, [this, id = entry.id](bool on) { run(id, on); });
    }
}

void CollectorMenu::showNoApp()
{
    clear();
    showLine(tr("The collector's app is not running"));
}

void CollectorMenu::showLine(const QString &text)
{
    QAction *action = addAction(QString(text).replace(u'&', u"&&"_s));
    keepHere(action);
    action->setEnabled(false);
}

void CollectorMenu::run(int id, bool on)
{
    // Without the app nothing happens: it has ended since, which the menu says when it opens next.
    send(m_paths, {{"do"_L1, "runEntry"_L1}, {"id"_L1, id}, {"on"_L1, on}}, this);
}

bool CollectorMenu::openSettings(const AppPaths &paths, const QString &page, QObject *parent)
{
    return send(paths, {{"do"_L1, "settings"_L1}, {"page"_L1, page}}, parent);
}

} // namespace highraven
