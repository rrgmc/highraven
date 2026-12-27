#pragma once

#include "TestBoard.h"
#include "collector/Api.h"
#include "collector/ClaimDesk.h"
#include "collector/ForgePoller.h"
#include "collector/ForgeSettings.h"
#include "collector/LiveStream.h"
#include "collector/Machines.h"
#include "collector/PairingDesk.h"
#include "collector/PhoneDesk.h"
#include "collector/QtHttpServer.h"
#include "collector/SettingsDesk.h"
#include "collector/StepDown.h"
#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"
#include "secure/TestServer.h"
#include "secure/Tls.h"

#include <QEventLoop>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QTemporaryDir>

#include <optional>

namespace highraven::testing
{

// Of the one machine that is paired with it, and that has the ID 1.
inline const QString kToken = QStringLiteral("a-token-for-tests"); // the UI's
inline const QString kWatcherToken = QStringLiteral("a-watcher-token-for-tests");
// Of the collector's own user, on its own computer.
inline const QString kOwnerToken = QStringLiteral("an-owner-token-for-tests");

// The fingerprint of the primary that a secondary of the tests copies from.
inline const QString kPrimaryFingerprint = QString(64, QLatin1Char('a'));

// The whole collector but its start, over HTTPS on a free port, or on the one given.
class TestServer
{
public:
    struct Config {
        QByteArray json = {}; // what its config.json says as it starts
        AttentionTable attention = AttentionTable::builtIn();
    };
    // That of a secondary of "Home". The machine of the tests is another computer, which it
    // refuses unless it takes other computers (docs/one-app.md, "A secondary for other computers").
    static Config secondary(const QByteArray &more = {}, bool takesOthers = true)
    {
        return {R"({"role": "secondary", "primary": {"name": "Home", "fingerprint": ")" +
                kPrimaryFingerprint.toLatin1() + R"("}, "other_computers": )" +
                (takesOthers ? "true" : "false") + more + "}"};
    }

    explicit TestServer(const LiveStream::Timing &timing = {},
                        const QTimeZone &timeZone = QTimeZone::UTC,
                        const QtHttpServer::Limits &limits = {}, quint16 port = 0,
                        const CollectorIdentity &key = identity(), const NoticeRules &notices = {})
        : TestServer(Config(), timing, timeZone, limits, port, key, notices)
    {
    }
    explicit TestServer(const Config &config, const QTimeZone &timeZone = QTimeZone::UTC)
        : TestServer(config, {}, timeZone, {}, 0, identity(), {})
    {
    }

private:
    TestServer(const Config &config, const LiveStream::Timing &timing, const QTimeZone &timeZone,
               const QtHttpServer::Limits &limits, quint16 port, const CollectorIdentity &key,
               const NoticeRules &notices)
        : board({}, timeZone, notices, config.attention),
          stream(*board, timing),
          machines(board.store(), [this] { return board.time(); }),
          pairing(key.fingerprint(), QStringLiteral("Home"), machines),
          claims(ClaimDesk::Timing{.gather = std::chrono::milliseconds(50),
                                   .collect = std::chrono::milliseconds(50),
                                   .askAgain = std::chrono::milliseconds(10)},
                 [this] { return claimTime ? *claimTime : std::chrono::steady_clock::now(); }),
          phones(*board, notices,
                 PhoneDesk::Timing{.firstClaim = std::chrono::milliseconds(200),
                                   .gather = std::chrono::milliseconds(50)},
                 [this] { return claimTime ? *claimTime : std::chrono::steady_clock::now(); }),
          m_hasConfig(write(paths, config)),
          forges(*board, board.store(),
                 ForgePoller::Settings{.config = {}, .clock = [this] { return board.time(); }}),
          m_forgeSettings(paths, forges),
          settings(
              paths, *board, board.store(), runningConfig(paths),
              SettingsDesk::Hooks{.whyNotAt = [](const CollectorConfig &) { return QString(); },
                                  .apply =
                                      [this](const CollectorConfig &now) {
                                          board->setRules(now.rules, now.notices);
                                          phones.setRules(now.notices);
                                      }}),
          stepDown(
              paths, machines, settings.running(), [this] { return board.time(); },
              StepDown::Timing()),
          m_api(*board, stream, machines, pairing, claims, phones, m_forgeSettings, settings,
                stepDown, QStringLiteral("Home")),
          server([this](const HttpRequest &request) { return m_api.answer(request); },
                 [this](const RequestHead &head, const QHostAddress &from) {
                     return m_api.admit(head, from);
                 },
                 serverTls(key), limits)
    {
        machines.add({QStringLiteral("laptop"), TokenHash::of(kWatcherToken.toUtf8()),
                      TokenHash::of(kToken.toUtf8()), false});
        machines.setOwner(TokenHash::of(kOwnerToken.toUtf8()));
        QObject::connect(&machines, &Machines::removed, &stream, &LiveStream::dismiss);
        QObject::connect(&machines, &Machines::removed, &board->usage(), &AccountUsage::forget);
        QObject::connect(&machines, &Machines::removed, &board->loads(), &MachineLoads::forget);
        QObject::connect(&machines, &Machines::secondaryRevoked, &stream, &LiveStream::revoke);
        QObject::connect(&machines, &Machines::successorsChanged, &stream,
                         &LiveStream::tellSuccessors);
        QObject::connect(&settings, &SettingsDesk::changed, &stream, &LiveStream::tellSettings);
        QObject::connect(&stepDown, &StepDown::steppedDown, &stream,
                         [this] { stream.moveAway(stepDown.movedTo()); });
        m_network.setProxy(QNetworkProxy::NoProxy);
        if (!server.listen(QHostAddress::LocalHost, port))
            qFatal("cannot listen: %s", qPrintable(server.errorString()));
    }

public:
    // What a collector would start with in that folder.
    static CollectorConfig runningConfig(const AppPaths &paths)
    {
        QString error;
        const auto config = CollectorConfig::load(paths, error);
        if (!config)
            qFatal("no config: %s", qPrintable(error));
        return *config;
    }

    static const CollectorIdentity &identity()
    {
        static const bool hasTls = useSystemTls();
        if (!hasTls)
            qFatal("this system has no TLS");
        return testIdentity();
    }

    QUrl url(const QString &path) const
    {
        return QUrl(QStringLiteral("https://127.0.0.1:%1%2").arg(server.port()).arg(path));
    }

    QString place() const { return QStringLiteral("127.0.0.1:%1").arg(server.port()); }

    QNetworkRequest request(const QString &path) const
    {
        QNetworkRequest request(url(path));
        request.setRawHeader("Authorization", "Bearer " + kToken.toUtf8());
        request.setRawHeader("Highraven-Protocol", "1");
        return request;
    }

    struct Answer {
        int status = 0;
        QJsonObject json;
        QNetworkReply *reply = nullptr;
    };

    Answer send(const QByteArray &method, const QNetworkRequest &request, const QByteArray &body)
    {
        QNetworkRequest typed = request;
        typed.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        QNetworkReply *reply = m_network.sendCustomRequest(typed, method, body);
        reply->setParent(&m_network);
        reply->ignoreSslErrors(); // PinnedClient has tests of its own for the key
        QEventLoop loop;
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        loop.exec();
        return {reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(),
                QJsonDocument::fromJson(reply->readAll()).object(), reply};
    }

    Answer send(const QByteArray &method, const QString &path, const QJsonObject &body = {})
    {
        return send(method, request(path),
                    body.isEmpty() ? QByteArray() : QJsonDocument(body).toJson());
    }

    Answer get(const QString &path) { return send("GET", path); }

    TestBoard board;
    LiveStream stream;
    Machines machines;
    PairingDesk pairing;
    // The clock of the claims and of what waits for them, for a test that moves it itself.
    std::optional<ClaimDesk::Time> claimTime;
    ClaimDesk claims;
    PhoneDesk phones;
    // For config.json.
    const QTemporaryDir folder;
    const AppPaths paths{folder.path()};

private:
    static bool write(const AppPaths &paths, const Config &config)
    {
        QString error;
        if (!config.json.isEmpty() &&
            (!ensurePrivateFolder(paths.dataFolder(App::Collector), &error) ||
             !writePrivateFile(paths.configFile(App::Collector), config.json, &error)))
            qFatal("cannot write the config: %s", qPrintable(error));
        return !config.json.isEmpty();
    }

    [[maybe_unused]] const bool m_hasConfig; // written before the settings read it

public:
    ForgePoller forges; // which never ticks by itself

private:
    ForgeSettings m_forgeSettings;

public:
    SettingsDesk settings;
    StepDown stepDown;

private:
    Api m_api;

public:
    QtHttpServer server;

private:
    QNetworkAccessManager m_network;
};

// With another token than that of the machine's UI, or with none.
inline TestServer::Answer withToken(TestServer &server, const QByteArray &token,
                                    const QByteArray &method, const QString &path,
                                    const QJsonObject &body = {})
{
    QNetworkRequest request = server.request(path);
    request.setRawHeader("Authorization", token.isEmpty() ? QByteArray() : "Bearer " + token);
    return server.send(method, request,
                       body.isEmpty() ? QByteArray() : QJsonDocument(body).toJson());
}

inline TestServer::Answer asOwner(TestServer &server, const QByteArray &method, const QString &path,
                                  const QJsonObject &body = {})
{
    return withToken(server, kOwnerToken.toUtf8(), method, path, body);
}

// What its config.json says now.
inline QJsonObject fileOf(const TestServer &server)
{
    QFile file(server.paths.configFile(App::Collector));
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object()
                                          : QJsonObject();
}

} // namespace highraven::testing
