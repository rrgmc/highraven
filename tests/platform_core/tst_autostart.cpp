// Starting at logon, for all three systems on whichever this runs on. What belongs to a system is
// a fake: no test changes the real one.
#include "platform/core/LaunchAgentAutostart.h"
#include "platform/core/RunKeyAutostart.h"
#include "platform/core/SystemChanges.h"
#include "platform/core/XdgAutostart.h"

#include <QDir>
#include <QMap>
#include <QTemporaryDir>
#include <QTest>
#include <QXmlStreamReader>

using namespace highraven;
using namespace Qt::StringLiterals;
using State = Autostart::State;

namespace
{

struct Values {
    QMap<QString, QString> texts;
    QMap<QString, QByteArray> binaries;
    bool refuses = false;
};

class FakeRegistry : public UserRegistry
{
public:
    explicit FakeRegistry(Values &values) : m_values(values) {}

    QString text(const QString &key, const QString &name) const override
    {
        return m_values.texts.value(key + u'|' + name);
    }
    QByteArray binary(const QString &key, const QString &name) const override
    {
        return m_values.binaries.value(key + u'|' + name);
    }
    bool setText(const QString &key, const QString &name, const QString &value,
                 QString *error) override
    {
        if (m_values.refuses) {
            *error = u"refused"_s;
            return false;
        }
        m_values.texts.insert(key + u'|' + name, value);
        return true;
    }
    bool remove(const QString &key, const QString &name, QString *) override
    {
        m_values.texts.remove(key + u'|' + name);
        m_values.binaries.remove(key + u'|' + name);
        return true;
    }

private:
    Values &m_values;
};

// launchd, as far as launchctl shows it.
struct FakeLaunchd {
    bool loaded = false;
    bool running = false;
    bool disabled = false;
    int slowToEnd = 0;    // how often it still finds a job that was booted out
    int slowToStart = 0;  // how often bootstrap fails first
    QStringList commands; // all but the questions

    LaunchAgentAutostart::Answer operator()(const QStringList &arguments)
    {
        const QString command = arguments.value(0);
        if (command == "print"_L1) {
            if (!loaded && slowToEnd > 0) {
                --slowToEnd;
                return {true, u"state = not running"_s};
            }
            return {loaded, running ? u"\tpid = 42\n"_s : u"\tstate = not running\n"_s};
        }
        if (command == "print-disabled"_L1)
            return {true, u"disabled services = {\n\t\"com.example.other\" => disabled\n"
                          "\t\"com.example.watcher\" => %1\n}"_s.arg(disabled ? u"disabled"_s
                                                                              : u"enabled"_s)};
        commands << arguments.join(u' ');
        if (command == "enable"_L1)
            disabled = false;
        if (command == "bootout"_L1)
            loaded = running = false;
        if (command == "bootstrap"_L1) {
            if (slowToStart > 0) {
                --slowToStart;
                return {false, u"Bootstrap failed: 5: Input/output error"_s};
            }
            loaded = running = true;
        }
        return {true, {}};
    }
};

AutostartEntry entry(const QString &program)
{
    return {u"com.example.watcher"_s, u"Example Watcher"_s, program};
}

} // namespace

class AutostartTest : public QObject
{
    Q_OBJECT

private slots:
    void testsStayOffTheSystem();
    void uiEntryPassesHidden();
    void windows();
    void windowsQuotesArguments();
    void windowsSaysWhatWentWrong();
    void linuxDesktop();
    void linuxQuotes_data();
    void linuxQuotes();
    void linuxRefusesControlCharacters();
    void mac();
    void macLeavesARunningProgramAlone();
    void macWaitsForLaunchd();
    void macGivesUp();
    void macWritesAPropertyList();
};

// The guard that every test runs under. An installed copy, without --data, gets nothing either.
void AutostartTest::testsStayOffTheSystem()
{
    QVERIFY(qEnvironmentVariableIsSet("HIGHRAVEN_NO_SYSTEM"));
    QVERIFY(!maySetUpSystem(AppPaths()));
    QVERIFY(!systemAutostart(AppPaths(), App::Watcher));
    QVERIFY(!systemAutostart(AppPaths(), App::Ui));
    const QTemporaryDir folder;
    QVERIFY(!systemAutostart(AppPaths(folder.path()), App::Collector));
}

void AutostartTest::uiEntryPassesHidden()
{
    const AutostartEntry ui = autostartEntry(App::Ui);
    QCOMPARE(ui.id, u"com.rangelreale.highraven"_s);
    QCOMPARE(ui.name, u"High Raven"_s);
    QCOMPARE(ui.arguments, QStringList{u"--hidden"_s});

    Values values;
    RunKeyAutostart win({ui.id, ui.name, u"C:/My Apps/highraven.exe"_s, ui.arguments},
                        std::make_unique<FakeRegistry>(values));
    QString error;
    QVERIFY(win.setOn(true, &error));
    QCOMPARE(values.texts.value(RunKeyAutostart::kRunKey + u"|High Raven"_s),
             u"\"C:\\My Apps\\highraven.exe\" --hidden"_s);
    QCOMPARE(win.state(), State::On);

    const QTemporaryDir folder;
    XdgAutostart xdg({ui.id, ui.name, u"/opt/highraven/highraven"_s, ui.arguments}, folder.path());
    QVERIFY(xdg.setOn(true, &error));
    QCOMPARE(xdg.state(), State::On);
    QFile desktop(xdg.file());
    QVERIFY(desktop.open(QIODevice::ReadOnly));
    QVERIFY(desktop.readAll().contains("\nExec=\"/opt/highraven/highraven\" --hidden\n"));

    FakeLaunchd launchd;
    LaunchAgentAutostart mac(
        {ui.id, ui.name, u"/Applications/High Raven.app/Contents/MacOS/highraven"_s, ui.arguments},
        {.folder = folder.filePath(u"LaunchAgents"_s), .home = u"/Users/me"_s, .user = 501},
        [&](const QStringList &arguments) { return launchd(arguments); });
    QVERIFY2(mac.setOn(true, &error), qPrintable(error));
    QCOMPARE(mac.state(), State::On);
    QVERIFY(mac.plist().contains("<string>--hidden</string>"));
}

void AutostartTest::windows()
{
    Values values;
    RunKeyAutostart autostart(entry(u"C:/My Apps/watcher.exe"_s),
                              std::make_unique<FakeRegistry>(values));
    const QString run = RunKeyAutostart::kRunKey + u"|Example Watcher"_s;
    const QString approved = RunKeyAutostart::kApprovedKey + u"|Example Watcher"_s;
    QCOMPARE(autostart.state(), State::Off);
    QString error;
    QVERIFY(autostart.setOn(true, &error));
    QCOMPARE(values.texts.value(run), u"\"C:\\My Apps\\watcher.exe\""_s);
    QCOMPARE(autostart.state(), State::On);

    // Task Manager turned it off, and on again.
    values.binaries[approved] = QByteArray::fromHex("030000001122334455667788");
    QCOMPARE(autostart.state(), State::Refused);
    values.binaries[approved] = QByteArray::fromHex("020000000000000000000000");
    QCOMPARE(autostart.state(), State::On);
    values.binaries[approved] = QByteArray::fromHex("030000001122334455667788");
    QVERIFY(autostart.setOn(true, &error));
    QCOMPARE(autostart.state(), State::On);

    values.texts[run] = u"\"D:\\old\\watcher.exe\""_s;
    QCOMPARE(autostart.state(), State::Other);
    QVERIFY(autostart.setOn(true, &error));
    QCOMPARE(autostart.state(), State::On);

    QVERIFY(autostart.setOn(false, &error));
    QCOMPARE(autostart.state(), State::Off);
    QVERIFY(values.texts.isEmpty());
    QVERIFY(values.binaries.isEmpty());
}

void AutostartTest::windowsQuotesArguments()
{
    Values values;
    AutostartEntry one = entry(u"C:/watcher.exe"_s);
    one.arguments = {u"--data"_s, uR"(D:\my data\)"_s, uR"(a\"b)"_s, u""_s, uR"(D:\plain\)"_s};
    RunKeyAutostart autostart(one, std::make_unique<FakeRegistry>(values));
    QString error;
    QVERIFY(autostart.setOn(true, &error));
    const QString wanted = uR"("C:\watcher.exe" --data "D:\my data\\" "a\\\"b" "" D:\plain\)"_s;
    QCOMPARE(values.texts.value(RunKeyAutostart::kRunKey + u"|Example Watcher"_s), wanted);
    QCOMPARE(autostart.state(), State::On);
}

void AutostartTest::windowsSaysWhatWentWrong()
{
    Values values{.texts = {}, .binaries = {}, .refuses = true};
    RunKeyAutostart autostart(entry(u"C:/watcher.exe"_s), std::make_unique<FakeRegistry>(values));
    QString error;
    QVERIFY(!autostart.setOn(true, &error));
    QCOMPARE(error, u"refused"_s);
    QCOMPARE(autostart.state(), State::Off);
}

void AutostartTest::linuxDesktop()
{
    const QTemporaryDir folder;
    XdgAutostart autostart(entry(u"/opt/example/watcher"_s), folder.filePath(u"new/autostart"_s));
    QCOMPARE(autostart.state(), State::Off);
    QString error;
    QVERIFY2(autostart.setOn(true, &error), qPrintable(error));
    QCOMPARE(autostart.state(), State::On);
    QFile file(autostart.file());
    QVERIFY(file.open(QIODevice::ReadOnly));
    QByteArray text = file.readAll();
    file.close();
    QVERIFY(text.startsWith("[Desktop Entry]\nType=Application\nName=Example Watcher\n"));
    QVERIFY(text.contains("\nExec=\"/opt/example/watcher\"\n"));

    const auto write = [&file](const QByteArray &content) {
        return file.open(QIODevice::WriteOnly) && file.write(content) >= 0 && file.flush() &&
               (file.close(), true);
    };
    QVERIFY(write(text + "X-GNOME-Autostart-enabled=false\n"));
    QCOMPARE(autostart.state(), State::Refused);
    QVERIFY(write(text + "Hidden=true\n"));
    QCOMPARE(autostart.state(), State::Refused);
    QVERIFY(write(text.replace("/opt/example", "/opt/old")));
    QCOMPARE(autostart.state(), State::Other);

    QVERIFY(autostart.setOn(false, &error));
    QCOMPARE(autostart.state(), State::Off);
    QVERIFY(!file.exists());
    QVERIFY(autostart.setOn(false, &error)); // again
}

// Two rules at once: the desktop file's strings, and the quotes of its command.
void AutostartTest::linuxQuotes_data()
{
    QTest::addColumn<QString>("program");
    QTest::addColumn<QStringList>("arguments");
    QTest::addColumn<QByteArray>("line");
    QTest::newRow("the program") << uR"(/opt/a "b" $c\d 100%/watcher)"_s << QStringList()
                                 << QByteArray(R"(Exec="/opt/a \\"b\\" \\$c\\\\d 100%%/watcher")");
    QTest::newRow("its arguments")
        << u"/opt/watcher"_s << QStringList{u"--data"_s, u"/my data/100%u"_s, u"$(id)"_s, u""_s}
        << QByteArray(R"~(Exec="/opt/watcher" --data "/my data/100%%u" "\\$(id)" "")~");
}

void AutostartTest::linuxQuotes()
{
    QFETCH(QString, program);
    QFETCH(QStringList, arguments);
    QFETCH(QByteArray, line);
    const QTemporaryDir folder;
    AutostartEntry one = entry(program);
    one.arguments = arguments;
    XdgAutostart autostart(one, folder.path());
    QString error;
    QVERIFY(autostart.setOn(true, &error));
    QCOMPARE(autostart.state(), State::On);
    QFile file(autostart.file());
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray text = file.readAll();
    QVERIFY2(text.contains(line), text);
}

// A folder's name may hold a line break, which would begin another line of the file.
void AutostartTest::linuxRefusesControlCharacters()
{
    const QTemporaryDir folder;
    AutostartEntry inArgument = entry(u"/opt/watcher"_s);
    inArgument.arguments = {u"a\rb"_s};
    AutostartEntry inName = entry(u"/opt/watcher"_s);
    inName.name = u"Example\nExec=/bin/other"_s;
    for (const AutostartEntry &one : {entry(u"/opt/a\nExec=/bin/other\n/watcher"_s),
                                      entry(u"/opt/a\x1b/watcher"_s), inArgument, inName}) {
        XdgAutostart autostart(one, folder.path());
        QString error;
        QVERIFY(!autostart.setOn(true, &error));
        QVERIFY2(error.contains("control character"_L1), qPrintable(error));
        QVERIFY(!QFile::exists(autostart.file()));
        QCOMPARE(autostart.state(), State::Off);
    }
}

namespace
{

struct Mac {
    explicit Mac(int patienceMs = 10000)
        : autostart(entry(u"/Applications/A & B.app/Contents/MacOS/watcher"_s),
                    {.folder = folder.filePath(u"LaunchAgents"_s),
                     .home = u"/Users/me"_s,
                     .user = 501,
                     .patience = std::chrono::milliseconds(patienceMs)},
                    [this](const QStringList &arguments) { return launchd(arguments); })
    {
    }

    QTemporaryDir folder;
    FakeLaunchd launchd;
    LaunchAgentAutostart autostart;
    QString error;
};

} // namespace

void AutostartTest::mac()
{
    Mac mac;
    QCOMPARE(mac.autostart.state(), State::Off);
    QVERIFY2(mac.autostart.setOn(true, &mac.error), qPrintable(mac.error));
    QCOMPARE(mac.autostart.state(), State::On);
    QCOMPARE(mac.launchd.commands, (QStringList{u"enable gui/501/com.example.watcher"_s,
                                                u"bootstrap gui/501 "_s + mac.autostart.file()}));
    QVERIFY(mac.launchd.running);

    mac.launchd.disabled = true;
    QCOMPARE(mac.autostart.state(), State::Refused);
    mac.launchd.disabled = false;

    // The program stopped in order, so launchd has the job and does not run it.
    mac.launchd.running = false;
    mac.launchd.commands.clear();
    QVERIFY(mac.autostart.setOn(false, &mac.error));
    QCOMPARE(mac.launchd.commands, QStringList{u"bootout gui/501/com.example.watcher"_s});
    QCOMPARE(mac.autostart.state(), State::Off);
    QVERIFY(!QFile::exists(mac.autostart.file()));

    QVERIFY(QDir().mkpath(mac.folder.filePath(u"LaunchAgents"_s)));
    QFile other(mac.autostart.file());
    QVERIFY(other.open(QIODevice::WriteOnly));
    other.write("<string>/Applications/Old.app/Contents/MacOS/watcher</string>");
    other.close();
    QCOMPARE(mac.autostart.state(), State::Other);
}

// It is the one that asks: a bootout would end it in the middle of its work.
void AutostartTest::macLeavesARunningProgramAlone()
{
    Mac mac;
    QVERIFY(mac.autostart.setOn(true, &mac.error));
    mac.launchd.commands.clear();
    QVERIFY(mac.autostart.setOn(false, &mac.error));
    QVERIFY(mac.launchd.commands.isEmpty());
    QCOMPARE(mac.autostart.state(), State::Off); // from the next logon on
    QVERIFY(mac.autostart.setOn(true, &mac.error));
    QCOMPARE(mac.launchd.commands, QStringList{u"enable gui/501/com.example.watcher"_s});
    QCOMPARE(mac.autostart.state(), State::On);
}

void AutostartTest::macWaitsForLaunchd()
{
    Mac mac;
    mac.launchd.loaded = true; // an old job that does not run
    mac.launchd.slowToEnd = 2;
    mac.launchd.slowToStart = 1;
    QVERIFY2(mac.autostart.setOn(true, &mac.error), qPrintable(mac.error));
    QCOMPARE(mac.launchd.slowToEnd, 0);
    QCOMPARE(mac.launchd.commands.filter(u"bootstrap"_s).size(), 2);
    QVERIFY(mac.launchd.running);
}

void AutostartTest::macGivesUp()
{
    Mac mac(0);
    mac.launchd.slowToStart = 1000;
    QVERIFY(!mac.autostart.setOn(true, &mac.error));
    QVERIFY2(mac.error.contains("Input/output error"_L1), qPrintable(mac.error));
}

void AutostartTest::macWritesAPropertyList()
{
    const Mac mac;
    QXmlStreamReader xml(mac.autostart.plist());
    QStringList texts;
    while (!xml.atEnd()) {
        if (xml.readNext() == QXmlStreamReader::Characters && !xml.isWhitespace())
            texts << xml.text().toString();
    }
    QVERIFY2(!xml.hasError(), qPrintable(xml.errorString()));
    QVERIFY(texts.contains("/Applications/A & B.app/Contents/MacOS/watcher"_L1));
    const qsizetype keepAlive = texts.indexOf("KeepAlive"_L1);
    QCOMPARE(texts.value(keepAlive + 1), u"SuccessfulExit"_s);
    const QString path = texts.value(texts.indexOf("PATH"_L1) + 1);
    QVERIFY(path.startsWith("/Users/me/.local/bin:/opt/homebrew/bin:"_L1));
}

QTEST_GUILESS_MAIN(AutostartTest)
#include "tst_autostart.moc"
