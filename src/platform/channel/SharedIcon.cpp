#include "platform/channel/SharedIcon.h"

#include "platform/channel/Channel.h"
#include "platform/channel/ProgramChannel.h"

#include <QDeadlineTimer>
#include <QJsonArray>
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

constexpr auto kAction = "shareIcon"_L1;
constexpr auto kConnectTime = 500ms;
// Far more than there are.
constexpr qsizetype kMostLines = 8;
constexpr qsizetype kMostEntries = 32;
constexpr qsizetype kLongestText = 200;

QByteArray line(const QJsonObject &json)
{
    return QJsonDocument(json).toJson(QJsonDocument::Compact) + '\n';
}

QJsonObject toJson(const SharedMenu &menu)
{
    QJsonArray entries;
    for (const SharedMenu::Entry &entry : menu.entries) {
        QJsonObject json{
            {"id"_L1, entry.id}, {"text"_L1, entry.text}, {"enabled"_L1, entry.enabled}};
        if (entry.on)
            json.insert("on"_L1, *entry.on);
        entries.append(json);
    }
    return {{"lines"_L1, QJsonArray::fromStringList(menu.lines)}, {"entries"_L1, entries}};
}

SharedMenu menuFrom(const QJsonObject &json)
{
    SharedMenu menu;
    const QJsonArray lines = json.value("lines"_L1).toArray();
    for (const QJsonValue &text : lines) {
        if (menu.lines.size() == kMostLines)
            break;
        menu.lines << text.toString().left(kLongestText);
    }
    const QJsonArray entries = json.value("entries"_L1).toArray();
    for (const QJsonValue &value : entries) {
        if (menu.entries.size() == kMostEntries)
            break;
        const QJsonObject from = value.toObject();
        SharedMenu::Entry entry{.id = from.value("id"_L1).toInt(),
                                .text = from.value("text"_L1).toString().left(kLongestText),
                                .enabled = from.value("enabled"_L1).toBool(true)};
        if (const QJsonValue on = from.value("on"_L1); on.isBool())
            entry.on = on.toBool();
        menu.entries << entry;
    }
    return menu;
}

// The next whole line that has come, if any. One that is too long ends the connection.
std::optional<QJsonObject> nextLine(QLocalSocket &socket)
{
    if (socket.canReadLine())
        return QJsonDocument::fromJson(socket.readLine()).object();
    if (socket.bytesAvailable() > kLongestRequest)
        socket.abort();
    return std::nullopt;
}

} // namespace

IconHost::IconHost(ProgramChannel &channel, QObject *parent) : QObject(parent), m_channel(&channel)
{
    channel.setKeeper(kAction, [this](QLocalSocket *socket) { return take(socket); });
}

IconHost::~IconHost()
{
    if (m_channel)
        m_channel->setKeeper(kAction, {});
    if (m_guest) {
        m_guest->disconnect(this);
        m_guest->abort();
    }
}

void IconHost::setShown(bool shown)
{
    m_shown = shown;
    if (!shown)
        drop();
}

bool IconHost::take(QLocalSocket *socket)
{
    if (!m_shown)
        return false;
    // One UI runs at a time, so an older one has ended.
    drop();
    m_guest = socket;
    connect(socket, &QLocalSocket::readyRead, this, [this, socket] { read(socket); });
    connect(socket, &QLocalSocket::disconnected, this, [this, socket] {
        if (m_guest == socket)
            drop();
    });
    socket->write(line({{"ok"_L1, true}}));
    socket->flush();
    read(socket); // the menu may be here already
    return true;
}

void IconHost::read(QLocalSocket *socket)
{
    while (m_guest == socket) {
        const auto message = nextLine(*socket);
        if (!message)
            return;
        if (const QJsonValue menu = message->value("menu"_L1); menu.isObject()) {
            m_menu = menuFrom(menu.toObject());
            m_looked = true;
            emit menuChanged();
        } else if (message->value("front"_L1).toBool()) {
            emit frontWanted();
        }
    }
}

void IconHost::drop()
{
    if (const QPointer<QLocalSocket> guest = std::exchange(m_guest, nullptr)) {
        guest->disconnect(this);
        guest->abort(); // the channel deletes it then
    }
    if (std::exchange(m_menu, std::nullopt))
        emit menuChanged();
}

void IconHost::look()
{
    if (!m_guest)
        return;
    m_looked = false;
    m_guest->write(line({{"look"_L1, true}}));
    m_guest->flush();
    const QDeadlineTimer deadline(kLookTime);
    while (m_guest && !m_looked && !deadline.hasExpired()) {
        if (!m_guest->waitForReadyRead(int(deadline.remainingTime())))
            return;
        if (m_guest)
            read(m_guest);
    }
}

void IconHost::run(int id, bool on)
{
    if (!m_guest)
        return;
    m_guest->write(line({{"run"_L1, id}, {"on"_L1, on}}));
    m_guest->flush();
}

IconGuest::IconGuest(const AppPaths &paths, Does does, const Timing &timing, QObject *parent)
    : QObject(parent), m_paths(paths), m_does(std::move(does)), m_timing(timing)
{
    m_retry.setSingleShot(true);
    m_retry.setInterval(m_timing.retry);
    connect(&m_retry, &QTimer::timeout, this, &IconGuest::ask);
    m_answer.setSingleShot(true);
    m_answer.setInterval(m_timing.answer);
    connect(&m_answer, &QTimer::timeout, this, &IconGuest::leave);
}

IconGuest::~IconGuest()
{
    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->abort();
    }
}

void IconGuest::start()
{
    ask();
    const QDeadlineTimer deadline(m_timing.first);
    while (m_socket && !m_joined && !deadline.hasExpired()) {
        if (!m_socket->waitForReadyRead(int(deadline.remainingTime())))
            return; // it can still say yes later
        read();
    }
}

void IconGuest::ask()
{
    auto *socket = new QLocalSocket(this);
    if (!connectToProgram(*socket, m_paths, App::Watcher, kConnectTime)) {
        delete socket;
        m_retry.start();
        return;
    }
    m_socket = socket;
    connect(socket, &QLocalSocket::readyRead, this, &IconGuest::read);
    connect(socket, &QLocalSocket::disconnected, this, &IconGuest::leave);
    m_answer.start();
    send({{"do"_L1, kAction}});
}

void IconGuest::read()
{
    while (m_socket) {
        const auto message = nextLine(*m_socket);
        if (!message)
            return;
        if (!m_joined) {
            // A headless Watcher, or one of an older version, says no.
            if (!message->value("ok"_L1).toBool()) {
                leave();
                return;
            }
            m_answer.stop();
            m_joined = true;
            sendMenu();
            emit joined();
        } else if (message->value("look"_L1).toBool()) {
            sendMenu();
        } else if (const QJsonValue id = message->value("run"_L1); id.isDouble()) {
            m_does.run(id.toInt(), message->value("on"_L1).toBool());
            sendMenu();
        }
    }
}

void IconGuest::leave()
{
    m_answer.stop();
    if (QLocalSocket *socket = std::exchange(m_socket, nullptr)) {
        socket->disconnect(this);
        socket->abort();
        socket->deleteLater();
    }
    m_retry.start();
    if (std::exchange(m_joined, false))
        emit left();
}

void IconGuest::askForFront()
{
    if (m_joined)
        send({{"front"_L1, true}});
}

void IconGuest::sendMenu()
{
    if (m_joined)
        send({{"menu"_L1, toJson(m_does.menu())}});
}

void IconGuest::send(const QJsonObject &message)
{
    if (!m_socket)
        return;
    m_socket->write(line(message));
    if (m_socket)
        m_socket->flush();
}

} // namespace highraven
