#include "platform/core/EcAppLog.h"
#include "support/Wait.h"

#include <QByteArray>
#include <QFile>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QMutex>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtEndian>

#include <utility>
#include <vector>

using namespace highraven;
using namespace Qt::StringLiterals;

namespace
{

Q_LOGGING_CATEGORY(ecTestLog, "highraven.test")

struct WireFrame {
    quint8 command = 0;
    QByteArray payload;
};

// Reads ECAppLog frames (<uint8 command><uint32 big-endian length><payload>) from `buffer`,
// removing consumed bytes.
void drainFrames(QByteArray &buffer, std::vector<WireFrame> &frames)
{
    while (buffer.size() >= 5) {
        const auto command = static_cast<quint8>(buffer.at(0));
        const quint32 length = qFromBigEndian<quint32>(buffer.constData() + 1);
        if (buffer.size() < 5 + static_cast<qsizetype>(length))
            break;
        frames.push_back({command, buffer.mid(5, static_cast<qsizetype>(length))});
        buffer.remove(0, 5 + static_cast<qsizetype>(length));
    }
}

QMutex s_chainedMutex;
QStringList s_chainedMessages;
QtMessageHandler s_originalHandler = nullptr;

void recordChained(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    {
        const QMutexLocker locker(&s_chainedMutex);
        s_chainedMessages.append(message);
    }
    if (s_originalHandler)
        s_originalHandler(type, context, message);
}

QJsonValue parseValue(const QByteArray &json)
{
    const QJsonDocument doc = QJsonDocument::fromJson("{\"v\":" + json + "}");
    return doc.object().value("v"_L1);
}

} // namespace

class EcAppLogTest : public QObject
{
    Q_OBJECT

private slots:
    void parses_data();
    void parses();
    void rejectsMalformed_data();
    void rejectsMalformed();
    void loadsFromFile();
    void offDoesNotConnect();
    void sendsBannerAndLogsOverTcp();
};

void EcAppLogTest::parses_data()
{
    QTest::addColumn<QJsonValue>("json");
    QTest::addColumn<EcAppLogSettings>("expected");
    const auto row = [](const char *name, const QJsonValue &json, bool enabled,
                        const QString &address, int port, const QString &app = {}) {
        EcAppLogSettings settings;
        settings.enabled = enabled;
        settings.address = address;
        settings.port = quint16(port);
        settings.appName = app;
        QTest::newRow(name) << json << settings;
    };
    const QString here = u"127.0.0.1"_s;
    row("not said", QJsonValue(QJsonValue::Undefined), false, here, 13991);
    row("null", QJsonValue(), false, here, 13991);
    row("off", false, false, here, 13991);
    row("an empty object", QJsonObject(), false, here, 13991);
    row("on", true, true, here, 13991);
    row("a host", u"192.0.2.5"_s, true, u"192.0.2.5"_s, 13991);
    row("a host and a port", u"192.0.2.5:14000"_s, true, u"192.0.2.5"_s, 14000);
    row("IPv6 and a port", u"[::1]:14001"_s, true, u"::1"_s, 14001);
    row("IPv6", u"::1"_s, true, u"::1"_s, 13991);
    row("an object that is off",
        parseValue(R"({"enabled": false, "address": "192.0.2.5", "port": 14002})"), false,
        u"192.0.2.5"_s, 14002);
    row("an object with all",
        parseValue(R"({"enabled": true, "address": "192.0.2.5", "port": 14002, "app": "My App"})"),
        true, u"192.0.2.5"_s, 14002, u"My App"_s);
}

void EcAppLogTest::parses()
{
    QFETCH(QJsonValue, json);
    QFETCH(EcAppLogSettings, expected);
    QString error;
    const auto settings = EcAppLogSettings::fromJson(json, error);
    QVERIFY2(settings, qPrintable(error));
    QCOMPARE(settings->enabled, expected.enabled);
    QCOMPARE(settings->address, expected.address);
    QCOMPARE(settings->port, expected.port);
    QCOMPARE(settings->appName, expected.appName);
}

void EcAppLogTest::rejectsMalformed_data()
{
    QTest::addColumn<QByteArray>("json");
    QTest::newRow("number") << QByteArray("123");
    QTest::newRow("array") << QByteArray("[]");
    QTest::newRow("empty string") << QByteArray(R"("")");
    QTest::newRow("whitespace in string") << QByteArray(R"("127.0.0.1 13991")");
    QTest::newRow("port zero") << QByteArray(R"("127.0.0.1:0")");
    QTest::newRow("port too large") << QByteArray(R"("127.0.0.1:70000")");
    QTest::newRow("non-numeric port") << QByteArray(R"("127.0.0.1:abc")");
    QTest::newRow("missing host") << QByteArray(R"(":13991")");
    QTest::newRow("unclosed bracket") << QByteArray(R"("[::1")");
    QTest::newRow("unknown key") << QByteArray(R"({"enabled": true, "extra": 1})");
    QTest::newRow("non-bool enabled") << QByteArray(R"({"enabled": "yes"})");
    QTest::newRow("non-string address") << QByteArray(R"({"address": 42})");
    QTest::newRow("empty address") << QByteArray(R"({"address": ""})");
    QTest::newRow("port in address") << QByteArray(R"({"address": "127.0.0.1:13991"})");
    QTest::newRow("object port zero") << QByteArray(R"({"port": 0})");
    QTest::newRow("object port float") << QByteArray(R"({"port": 13991.5})");
    QTest::newRow("object port string") << QByteArray(R"({"port": "13991"})");
    QTest::newRow("non-string app") << QByteArray(R"({"app": 7})");
    QTest::newRow("multiline app") << QByteArray(R"({"app": "a\nb"})");
}

void EcAppLogTest::rejectsMalformed()
{
    QFETCH(QByteArray, json);
    QString error;
    QVERIFY(!EcAppLogSettings::fromJson(parseValue(json), error));
    QVERIFY2(error.contains("ecapplog"_L1), qPrintable(error));
}

void EcAppLogTest::loadsFromFile()
{
    const QTemporaryDir dir;
    QString error;

    const auto missing = EcAppLogSettings::loadFile(dir.filePath(u"none.json"_s), error);
    QVERIFY2(missing, qPrintable(error));
    QVERIFY(!missing->enabled);

    const QString path = dir.filePath(u"config.json"_s);
    auto write = [&](const QByteArray &data) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QCOMPARE(file.write(data), data.size());
    };

    write(R"({"closeToTray": true, "ecapplog": "127.0.0.1:14500"})");
    const auto loaded = EcAppLogSettings::loadFile(path, error);
    QVERIFY2(loaded, qPrintable(error));
    QVERIFY(loaded->enabled);
    QCOMPARE(loaded->address, u"127.0.0.1"_s);
    QCOMPARE(loaded->port, quint16(14500));

    write(R"({"ecapplog": 99})");
    QVERIFY(!EcAppLogSettings::loadFile(path, error));
    QVERIFY2(error.contains("ecapplog"_L1), qPrintable(error));

    write("{broken");
    QVERIFY(!EcAppLogSettings::loadFile(path, error));
    QVERIFY2(error.contains("config.json"_L1), qPrintable(error));
}

void EcAppLogTest::offDoesNotConnect()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));

    EcAppLogSettings settings;
    settings.enabled = false;
    settings.port = server.serverPort();

    EcAppLogScope scope(settings, u"HighRavenTest"_s, u"testcat"_s);
    QVERIFY(!scope.isActive());
    qInfo("should not connect");
    QTest::qWait(100);
    QVERIFY(!server.hasPendingConnections());
}

void EcAppLogTest::sendsBannerAndLogsOverTcp()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));

    QTcpSocket *clientSocket = nullptr;
    QByteArray buffer;
    std::vector<WireFrame> frames;

    connect(&server, &QTcpServer::newConnection, this, [&] {
        clientSocket = server.nextPendingConnection();
        connect(clientSocket, &QTcpSocket::readyRead, this, [&] {
            buffer.append(clientSocket->readAll());
            drainFrames(buffer, frames);
        });
    });

    {
        const QMutexLocker locker(&s_chainedMutex);
        s_chainedMessages.clear();
    }
    s_originalHandler = qInstallMessageHandler(recordChained);

    {
        EcAppLogSettings settings;
        settings.enabled = true;
        settings.address = u"127.0.0.1"_s;
        settings.port = server.serverPort();
        settings.appName = u"HighRavenTest"_s;

        EcAppLogScope scope(settings, u"ignored-default"_s, u"testcat"_s);
        QVERIFY(scope.isActive());

        qInfo("hello default info");
        qCWarning(ecTestLog) << "hello category warning";

        QTRY_VERIFY_WITH_TIMEOUT(frames.size() >= 3, 5000);
    }

    qInstallMessageHandler(s_originalHandler);
    s_originalHandler = nullptr;

    QCOMPARE(frames.at(0).command, quint8(99));
    QCOMPARE(frames.at(0).payload, QByteArray("ECAPPLOG HighRavenTest"));

    auto findMessage = [&](const QString &text) -> std::optional<QJsonObject> {
        for (std::size_t i = 1; i < frames.size(); ++i) {
            if (frames[i].command != 0)
                continue;
            const QJsonObject obj = QJsonDocument::fromJson(frames[i].payload).object();
            if (obj.value("message"_L1).toString() == text)
                return obj;
        }
        return std::nullopt;
    };

    const auto first = findMessage(u"hello default info"_s);
    QVERIFY(first);
    QCOMPARE(first->value("priority"_L1).toString(), u"INFORMATION"_s);
    QCOMPARE(first->value("category"_L1).toString(), u"testcat"_s);
    QVERIFY(!first->value("time"_L1).toString().isEmpty());

    const auto second = findMessage(u"hello category warning"_s);
    QVERIFY(second);
    QCOMPARE(second->value("priority"_L1).toString(), u"WARNING"_s);
    QCOMPARE(second->value("category"_L1).toString(), u"highraven.test"_s);

    const QMutexLocker locker(&s_chainedMutex);
    QVERIFY(s_chainedMessages.contains(u"hello default info"_s));
    QVERIFY(s_chainedMessages.contains(u"hello category warning"_s));
}

QTEST_GUILESS_MAIN(EcAppLogTest)
#include "tst_ecapplog.moc"
