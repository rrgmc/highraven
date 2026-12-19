// The menus of the two programs, over the real Reporter and the real collector.
#include "../reporter/FakeNotifier.h"
#include "FakeTrayPlace.h"
#include "collector/Collector.h"
#include "platform/channel/UiChannel.h"
#include "reporter/Notices.h"
#include "reporter/Reporter.h"
#include "support/TestFolder.h"
#include "tray/CollectorTray.h"
#include "tray/ReporterTray.h"

#include <QJsonDocument>
#include <QTest>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;

namespace
{

class FakeAutostart : public Autostart
{
public:
    State state() const override { return m_state; }
    bool setOn(bool on, QString *) override
    {
        m_state = on ? State::On : State::Off;
        return true;
    }

private:
    State m_state = State::Off;
};

QAction *entry(const QMenu &menu, const QString &part)
{
    const QList<QAction *> actions = menu.actions();
    for (QAction *action : actions) {
        if (action->text().remove(u'&').contains(part))
            return action;
    }
    qFatal("no entry %s", qPrintable(part));
    return nullptr;
}

} // namespace

class ProgramTraysTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        m_folder = std::make_unique<TestFolder>();
        m_paths = std::make_unique<AppPaths>(m_folder->path());
    }
    void reporter();
    void reporterOfATestCopy();
    void aClickOpensTheSession();
    void collector();

private:
    std::unique_ptr<TestFolder> m_folder;
    std::unique_ptr<AppPaths> m_paths;
};

void ProgramTraysTest::reporter()
{
    Shown shown;
    Reporter::Options options;
    options.tray = true;
    options.notifier = std::make_unique<FakeNotifier>(shown);
    options.autostart = std::make_unique<FakeAutostart>();
    Reporter reporter(*m_paths, std::move(options));
    QCOMPARE(reporter.start(), InstanceLock::Result::Taken);
    QCOMPARE(reporter.status().value("tray"_L1), QJsonValue(true));
    FakeTrayPlace place;
    Tray tray(reporterTray(reporter, *m_paths), place.place(), Tray::Timing());
    QVERIFY(place.icon->toolTip.contains("No collector is set"_L1));
    QVERIFY(tray.menu().actions().first()->text() != "High Raven Reporter"_L1); // a test copy

    QAction *notifications = entry(tray.menu(), u"Show notifications"_s);
    QVERIFY(notifications->isChecked());
    notifications->trigger();
    QVERIFY(!reporter.notices().isOn());
    QVERIFY(!notifications->isChecked());

    // Hooks start what the logon entry starts.
    QAction *autostart = entry(tray.menu(), u"sign in"_s);
    QVERIFY(!autostart->isChecked());
    QVERIFY(!QFile::exists(m_paths->reporterStartFile()));
    autostart->trigger();
    QVERIFY(autostart->isChecked());
    QFile file(m_paths->reporterStartFile());
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QString program = QJsonDocument::fromJson(file.readAll())["program"_L1].toString();
    QVERIFY2(program.contains("highraven-reporter-tray"_L1), qPrintable(program));
    file.close();
    autostart->trigger();
    QVERIFY(!QFile::exists(m_paths->reporterStartFile()));
}

void ProgramTraysTest::reporterOfATestCopy()
{
    Reporter reporter(*m_paths, Reporter::systemOptions(*m_paths, true));
    QCOMPARE(reporter.start(), InstanceLock::Result::Taken);
    FakeTrayPlace place;
    Tray tray(reporterTray(reporter, *m_paths), place.place(), Tray::Timing());
    QVERIFY(!entry(tray.menu(), u"Show notifications"_s)->isEnabled());
    QVERIFY(!entry(tray.menu(), u"sign in"_s)->isEnabled());
}

// From the notification to the window of the UI that runs.
void ProgramTraysTest::aClickOpensTheSession()
{
    QJsonObject got;
    UiChannelServer ui(*m_paths, [&got](const QString &, const QJsonObject &request) {
        got = request;
        return true;
    });
    QVERIFY(ui.listen());
    Shown shown;
    Reporter::Options options;
    options.notifier = std::make_unique<FakeNotifier>(shown);
    options.startUi = [](const AppPaths &, QString *) { return false; };
    Reporter reporter(*m_paths, std::move(options));
    QCOMPARE(reporter.start(), InstanceLock::Result::Taken);
    shown.click(u"claude:0f"_s);
    QTRY_COMPARE(got.value("id"_L1).toString(), u"claude:0f"_s);
    QCOMPARE(got.value("do"_L1).toString(), u"openSession"_s);
}

void ProgramTraysTest::collector()
{
    Collector::Options options;
    options.tray = true;
    options.autostart = std::make_unique<FakeAutostart>();
    Collector collector(*m_paths, std::move(options));
    QCOMPARE(collector.start(), InstanceLock::Result::Taken);
    FakeTrayPlace place;
    Tray tray(collectorTray(collector, *m_paths), place.place(), Tray::Timing());
    QVERIFY(place.icon->toolTip.contains("Listening at"_L1));
    QVERIFY(!entry(tray.menu(), u"No token"_s)->isEnabled());
    QAction *autostart = entry(tray.menu(), u"sign in"_s);
    autostart->trigger();
    QVERIFY(autostart->isChecked());
    QCOMPARE(collector.autostart()->state(), Autostart::State::On);
}

QTEST_MAIN(ProgramTraysTest)
#include "tst_programtrays.moc"
