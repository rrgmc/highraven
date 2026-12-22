#pragma once

// The programs of tests with several collectors, all as the real programs, on loopback and in
// folders of the test: a collector, and a laptop with its Watcher and commands.
#include "platform/channel/ProgramChannel.h"
#include "platform/core/InstanceLock.h"
#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"
#include "secure/LocalPairing.h"
#include "support/AskCollector.h"
#include "support/Program.h"
#include "support/TestFolder.h"
#include "support/Wait.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSqlDatabase>
#include <QSqlQuery>

#include <algorithm>
#include <memory>

namespace highraven::testing
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

inline bool write(const QString &file, const QJsonObject &json)
{
    return ensurePrivateFolder(QFileInfo(file).path()) &&
           writePrivateFile(file, QJsonDocument(json).toJson());
}

// The collector program with a data folder of its own.
class CollectorProgram
{
public:
    explicit CollectorProgram(const QString &name, const QString &folder = {})
        : m_data(folder.isEmpty() ? m_folder.path() : folder), m_paths(m_data), m_name(name)
    {
    }

    // Also when a test fails, as only a collector that stops takes its key out of Windows' store.
    ~CollectorProgram()
    {
        if (m_program && m_program->process().state() == QProcess::Running)
            m_program->stop();
    }
    Q_DISABLE_COPY_MOVE(CollectorProgram)

    // More of its config.json, as a secondary's role and primary.
    QJsonObject extra;

    const AppPaths &paths() const { return m_paths; }
    quint16 port() const { return m_port; }
    QString place() const { return u"127.0.0.1:%1"_s.arg(m_port); }

    // At the port that it had, or the first time at a free one of the system's choice: another
    // program can take one that was only seen to be free.
    bool start()
    {
        QJsonObject config{{"name"_L1, m_name}, {"listen"_L1, "127.0.0.1"_L1}, {"port"_L1, m_port}};
        // In a machine's folder, Watcher's app would take it for its own: on macOS "start" starts
        // the app, whose first start keeps a collector that runs as the primary, and stops it as it
        // ends. "off" leaves it to the test; the collector runs whatever its role.
        if (m_data != m_folder.path())
            config.insert("role"_L1, "off"_L1);
        for (auto it = extra.begin(); it != extra.end(); ++it)
            config.insert(it.key(), it.value());
        return write(m_paths.configFile(App::Collector), config) && startAsItIs();
    }
    // With its config.json as it is, as another program changed it.
    bool startAsItIs()
    {
        m_program =
            std::make_unique<Program>(u"highraven-collector"_s, command({u"run"_s, u"storing"_s}));
        m_program->start();
        QString error;
        std::optional<LocalPairing> local;
        if (m_program->waitForOutput("running for"))
            local = LocalPairing::read(m_paths.dataFolder(App::Collector), &error);
        if (!local) {
            qWarning("%s %s", qPrintable(error), m_program->errorOutput().constData());
            return false;
        }
        m_port = local->port;
        return true;
    }
    bool startAt(quint16 port)
    {
        m_port = port;
        return start();
    }
    bool stop()
    {
        const bool hasEnded = m_program->stop();
        const bool done = hasEnded && m_program->process().exitCode() == 0;
        if (!done) // or nobody learns why, as with what a sanitizer found
            qWarning("The collector %s:\n%s",
                     hasEnded ? qPrintable(u"ended with %1"_s.arg(m_program->process().exitCode()))
                              : "did not end",
                     m_program->errorOutput().constData());
        m_program.reset();
        return done;
    }
    QStringList command(const QStringList &arguments) const
    {
        return QStringList{u"--data"_s, m_data} + arguments;
    }

    // The sessions of the events that it has, in their order, from its database.
    QStringList events() const
    {
        QStringList ids;
        {
            QSqlDatabase database = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"look"_s);
            database.setDatabaseName(m_paths.dataFolder(App::Collector) + u"/collector.db"_s);
            database.setConnectOptions(u"QSQLITE_OPEN_READONLY"_s);
            if (!database.open())
                return {u"cannot open"_s};
            QSqlQuery query(database);
            query.exec(u"SELECT session_id FROM events ORDER BY time, number"_s);
            while (query.next())
                ids.append(query.value(0).toString().section(u':', 1));
        }
        QSqlDatabase::removeDatabase(u"look"_s);
        return ids;
    }
    // What it says of itself on its program channel.
    QJsonObject status() const
    {
        return askProgram(m_paths, App::Collector, {{"do"_L1, "status"_L1}}, 2s)
            .value_or(QJsonObject());
    }
    QJsonObject ask(const QByteArray &method, const QByteArray &path,
                    const QJsonObject &body = {}) const
    {
        return testing::askCollector(m_paths, method, path, body).json().value_or(QJsonObject());
    }
    QJsonArray machines() const
    {
        return testing::askCollector(m_paths, "GET", "/machines")
            .json()
            .value_or(QJsonObject())["machines"_L1]
            .toArray();
    }

private:
    const TestFolder m_folder;
    const QString m_data;
    const AppPaths m_paths;
    const QString m_name;
    quint16 m_port = 0;
    std::unique_ptr<Program> m_program;
};

// The laptop: its hooks, its Watcher and the commands of that.
class Machine
{
public:
    explicit Machine(const QString &name) : m_name(name)
    {
        QDir().mkpath(m_folder.filePath(u"home"_s));
        write(paths().configFile(App::Watcher),
              {{"machine"_L1, name}, {"heartbeat_seconds"_L1, 0}});
    }
    ~Machine()
    {
        if (isRunning())
            killProcess(status()["pid"_L1].toInteger());
        forgetProgram(m_watcher);
    }

    QString name() const { return m_name; }
    AppPaths paths() const { return AppPaths(data()); }
    QString data() const { return m_folder.filePath(u"data"_s); }
    // "run", "start", "stop" and "status" are of the part that watches: a test runs the other
    // itself.
    std::unique_ptr<Program> command(QStringList arguments) const
    {
        if (QStringList{u"run"_s, u"start"_s, u"stop"_s, u"status"_s}.contains(arguments.value(0)))
            arguments.insert(1, u"watching"_s);
        return std::make_unique<Program>(u"highraven-collector"_s,
                                         QStringList{u"--data"_s, data()} + arguments,
                                         m_folder.filePath(u"home"_s));
    }
    QString say(const QStringList &arguments) const
    {
        const auto program = command(arguments);
        program->run();
        return QString::fromUtf8(program->output() + program->errorOutput());
    }
    bool isRunning() const
    {
        InstanceLock lock(paths(), App::Watcher);
        return lock.take() == InstanceLock::Result::AlreadyRunning;
    }
    // The watcher, which "start" starts on its own, is ended with the test from the first time that
    // it says who it is.
    QJsonObject status() const
    {
        QJsonObject status =
            askProgram(paths(), App::Watcher, {{"do"_L1, "status"_L1}}, 2s).value_or(QJsonObject());
        if (const qint64 id = status["pid"_L1].toInteger(); id > 0 && id != m_watcher) {
            forgetProgram(m_watcher);
            m_watcher = id;
            endWithTheTest(id);
        }
        return status;
    }
    // What Watcher says of the collector with this name.
    QJsonObject collector(const QString &name) const
    {
        const QJsonArray all = status()["collectors"_L1].toArray();
        for (const QJsonValue &one : all) {
            if (one["name"_L1] == name)
                return one.toObject();
        }
        return {};
    }
    // One event of a new session, from the hook program. The hook's own time in milliseconds.
    qint64 work(const QString &session) const
    {
        Program hook(u"highraven-hook"_s, {u"--data"_s, data(), u"--agent"_s, u"claude"_s},
                     m_folder.filePath(u"home"_s));
        QProcessEnvironment environment = hook.process().processEnvironment();
        for (const QString &variable : environment.keys()) { // of a session that runs this test
            if (variable.startsWith("CLAUDE"_L1) || variable.startsWith("HIGHRAVEN"_L1))
                environment.remove(variable);
        }
        hook.process().setProcessEnvironment(environment);
        const QJsonObject input{{"hook_event_name"_L1, "UserPromptSubmit"_L1},
                                {"session_id"_L1, session},
                                {"cwd"_L1, m_folder.filePath(u"home"_s)}};
        QElapsedTimer timer;
        timer.start();
        hook.run(QJsonDocument(input).toJson());
        return timer.elapsed();
    }

private:
    const TestFolder m_folder{u"data"_s};
    const QString m_name;
    mutable qint64 m_watcher = 0;
};

// What the user types. On Unix QProcess only keeps it until that program has its turn, so waiting
// for another one would leave it unsent.
inline bool type(Program &program, const QByteArray &text)
{
    return program.process().write(text) == text.size() && program.process().waitForBytesWritten();
}

inline QByteArray numberIn(const QByteArray &output)
{
    static const QRegularExpression six(u"\\d{6}"_s);
    const qsizetype at = output.indexOf("number");
    return six.match(QString::fromUtf8(output.mid(at))).captured().toLatin1();
}

// What Watcher says of itself and has logged, for a wait that was in vain.
inline QByteArray storyOf(const Machine &machine)
{
    QFile log(machine.paths().dataFolder(App::Watcher) + u"/watcher.log"_s);
    QByteArray lines = "no log";
    if (log.open(QIODevice::ReadOnly))
        lines = log.readAll();
    return QJsonDocument(machine.status()).toJson() + lines.last(std::min(lines.size(), 8000LL));
}

// Both commands, each with its user. `choice` is what the machine's user types to choose.
inline void pairWith(const Machine &machine, const CollectorProgram &collector,
                     const QStringList &arguments, const QByteArray &choice = {}, bool agree = true)
{
    Program there(u"highraven-collector"_s, collector.command({u"pair"_s}));
    there.start();
    QVERIFY2(there.waitForOutput("Open for pairing"), there.errorOutput().constData());
    QVERIFY(!there.output().contains('\x1b')); // no QR code, nor colours, where nobody looks
    const auto here = machine.command(QStringList{u"connect"_s} + arguments);
    here->start();
    if (!choice.isEmpty()) {
        QVERIFY2(here->waitForOutput("Type its number"), here->output().constData());
        QVERIFY(type(*here, choice));
    }
    QVERIFY2(here->waitForOutput("(y/n)"), here->errorOutput().constData());
    QVERIFY2(there.waitForOutput("(y/n)"), there.errorOutput().constData());
    QCOMPARE(numberIn(here->output()).size(), 6);
    QCOMPARE(numberIn(here->output()), numberIn(there.output()));
    QVERIFY(there.output().contains(u"\"%1\" wants to connect"_s.arg(machine.name()).toUtf8()));
    QVERIFY(type(there, agree ? "y\n" : "n\n"));
    if (!agree) {
        QVERIFY(here->process().waitForFinished());
        QCOMPARE(here->process().exitCode(), 1);
        QVERIFY(there.kill());
        return;
    }
    QVERIFY(type(*here, "y\n"));
    QVERIFY(here->process().state() == QProcess::NotRunning || here->process().waitForFinished());
    QVERIFY2(here->process().exitCode() == 0, here->errorOutput().constData());
    QVERIFY(there.process().state() == QProcess::NotRunning || there.process().waitForFinished());
    QVERIFY2(there.process().exitCode() == 0, there.errorOutput().constData());
}

} // namespace highraven::testing
