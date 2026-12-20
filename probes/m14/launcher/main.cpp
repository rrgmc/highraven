// Throwaway program for M14 (docs/milestones.md): an app that starts the headless collector as its
// child, the way the one app will, and logs what happens to both. See ../README.md.
//
//   m14-launcher --data <scratch folder> [--collector <program>] [--leave]
//
// --leave: at the end of the session, do not ask the collector to stop first.
#include <QApplication>
#include <QCommandLineParser>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSessionManager>
#include <QVBoxLayout>
#include <QWidget>

namespace
{

class Launcher : public QWidget
{
public:
    Launcher(QString collector, QString data, bool leave)
        : m_collector(std::move(collector)), m_data(std::move(data)), m_leave(leave),
          m_log(QDir(m_data).filePath(QStringLiteral("m14-launcher.log")))
    {
        setWindowTitle(QStringLiteral("High Raven M14"));
        if (!m_log.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
            qWarning("cannot write %s", qPrintable(m_log.fileName()));
        auto *layout = new QVBoxLayout(this);
        layout->addWidget(new QLabel(QStringLiteral("Collector: %1\nData: %2\nAt the end: %3")
                                         .arg(QDir::toNativeSeparators(m_collector),
                                              QDir::toNativeSeparators(m_data),
                                              m_leave ? QStringLiteral("leave it running")
                                                      : QStringLiteral("stop it first"))));
        auto *start = new QPushButton(QStringLiteral("Start the collector"));
        auto *stop = new QPushButton(QStringLiteral("Stop the collector"));
        layout->addWidget(start);
        layout->addWidget(stop);
        connect(start, &QPushButton::clicked, this, &Launcher::startCollector);
        connect(stop, &QPushButton::clicked, this, [this] { stopCollector(QStringLiteral("button")); });
#ifdef Q_OS_MACOS
        auto *remove = new QPushButton(QStringLiteral("Remove the old collector's sign-in entry"));
        layout->addWidget(remove);
        connect(remove, &QPushButton::clicked, this, &Launcher::removeOldEntry);
#endif
        m_view = new QPlainTextEdit;
        m_view->setReadOnly(true);
        layout->addWidget(m_view);
        resize(640, 420);

        m_process.setProgram(m_collector);
        m_process.setArguments({QStringLiteral("--data"), m_data, QStringLiteral("run")});
        // A file and not a pipe: the collector must not depend on this program staying.
        const QString out = QDir(m_data).filePath(QStringLiteral("m14-collector.out"));
        m_process.setStandardOutputFile(out, QIODevice::Append);
        m_process.setStandardErrorFile(out, QIODevice::Append);
        connect(&m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
            log(QStringLiteral("the collector ended: code %1, %2")
                    .arg(code)
                    .arg(status == QProcess::NormalExit ? QStringLiteral("normal")
                                                        : QStringLiteral("crashed")));
        });
        connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
            log(QStringLiteral("the collector: %1").arg(m_process.errorString()));
        });

        connect(qApp, &QGuiApplication::commitDataRequest, this, [this](QSessionManager &) {
            log(QStringLiteral("the system ends the session (commitDataRequest)"));
            if (!m_leave)
                stopCollector(QStringLiteral("end of the session"));
        });
        connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
            log(QStringLiteral("aboutToQuit"));
            if (!m_leave)
                stopCollector(QStringLiteral("the app ends"));
        });
        log(QStringLiteral("started, process %1").arg(QCoreApplication::applicationPid()));
        startCollector();
    }

private:
    void log(const QString &text)
    {
        const QString line =
            QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz  ")) + text;
        m_log.write(line.toUtf8() + '\n');
        m_log.flush();
        if (m_view)
            m_view->appendPlainText(line);
    }

    void startCollector()
    {
        if (m_process.state() != QProcess::NotRunning) {
            log(QStringLiteral("the collector runs already"));
            return;
        }
        m_process.start();
        if (m_process.waitForStarted(10000))
            log(QStringLiteral("the collector started, process %1").arg(m_process.processId()));
    }

    // As every program beside the collector does it: its own "stop" command, over the local socket.
    void stopCollector(const QString &why)
    {
        if (m_process.state() == QProcess::NotRunning)
            return;
        QElapsedTimer timer;
        timer.start();
        QProcess stop;
        stop.start(m_collector, {QStringLiteral("--data"), m_data, QStringLiteral("stop")});
        const bool answered = stop.waitForFinished(10000);
        const bool ended = m_process.waitForFinished(10000);
        log(QStringLiteral("stop (%1): command %2, collector %3, after %4 ms")
                .arg(why, answered ? QString::fromUtf8(stop.readAllStandardOutput().trimmed())
                                   : QStringLiteral("no answer"),
                     ended ? QStringLiteral("ended") : QStringLiteral("still runs"))
                .arg(timer.elapsed()));
    }

#ifdef Q_OS_MACOS
    // What the one app would do at its first start: take away the entry that the collector's own
    // app made (packaging/macos, src/platform/core/LaunchAgentAutostart.cpp).
    void removeOldEntry()
    {
        const QString label = QStringLiteral("com.rangelreale.highraven.collector");
        QProcess id;
        id.start(QStringLiteral("/usr/bin/id"), {QStringLiteral("-u")});
        id.waitForFinished();
        const QString job =
            QStringLiteral("gui/%1/%2").arg(QString::fromUtf8(id.readAllStandardOutput().trimmed()), label);
        QProcess bootout;
        bootout.setProcessChannelMode(QProcess::MergedChannels);
        bootout.start(QStringLiteral("/bin/launchctl"), {QStringLiteral("bootout"), job});
        bootout.waitForFinished();
        log(QStringLiteral("launchctl bootout %1: exit %2 %3")
                .arg(job)
                .arg(bootout.exitCode())
                .arg(QString::fromUtf8(bootout.readAll().trimmed())));
        const QString file = QDir::homePath() + QStringLiteral("/Library/LaunchAgents/") + label +
                             QStringLiteral(".plist");
        const bool there = QFileInfo::exists(file);
        log(QStringLiteral("%1: %2").arg(file, !there              ? QStringLiteral("not there")
                                               : QFile::remove(file) ? QStringLiteral("removed")
                                                                     : QStringLiteral("NOT removed")));
    }
#endif

    QString m_collector;
    QString m_data;
    bool m_leave;
    QFile m_log;
    QPlainTextEdit *m_view = nullptr;
    // Never deleted: QProcess kills its program when deleted, and the collector outlives the app.
    QProcess &m_process = *new QProcess;
};

} // namespace

int main(int argc, char *argv[])
{
    QApplication application(argc, argv);
    QApplication::setQuitOnLastWindowClosed(true);
    QCommandLineParser parser;
    parser.addHelpOption();
    const QCommandLineOption data(QStringLiteral("data"), QStringLiteral("A scratch folder."),
                                  QStringLiteral("folder"));
    const QCommandLineOption collector(QStringLiteral("collector"),
                                       QStringLiteral("highraven-collector, if not beside this one."),
                                       QStringLiteral("program"));
    const QCommandLineOption leave(QStringLiteral("leave"),
                                   QStringLiteral("Do not stop the collector at the end."));
    parser.addOptions({data, collector, leave});
    parser.process(application);
    if (!parser.isSet(data))
        parser.showHelp(1);
    QDir().mkpath(parser.value(data));
    QString program = parser.value(collector);
    if (program.isEmpty()) {
#ifdef Q_OS_WIN
        program = QCoreApplication::applicationDirPath() + QStringLiteral("/highraven-collector.exe");
#else
        program = QCoreApplication::applicationDirPath() + QStringLiteral("/highraven-collector");
#endif
    }
    Launcher launcher(QFileInfo(program).absoluteFilePath(), QFileInfo(parser.value(data)).absoluteFilePath(),
                      parser.isSet(leave));
    launcher.show();
    return QApplication::exec();
}
