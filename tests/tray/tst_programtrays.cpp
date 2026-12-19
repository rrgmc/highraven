// The menus of the two programs, over the real Reporter and the real collector.
#include "../reporter/FakeNotifier.h"
#include "FakeTrayPlace.h"
#include "collector/Collector.h"
#include "collector/PairingDesk.h"
#include "dialogs/ConnectDialog.h"
#include "dialogs/ForgeTokensDialog.h"
#include "dialogs/MachinesDialog.h"
#include "dialogs/PairMachineDialog.h"
#include "paired/CollectorWatch.h"
#include "platform/channel/UiChannel.h"
#include "platform/core/PrivateFiles.h"
#include "reporter/Notices.h"
#include "reporter/Reporter.h"
#include "secure/Tls.h"
#include "support/TestFolder.h"
#include "tray/AgentsDialog.h"
#include "tray/CollectorTray.h"
#include "tray/ReporterTray.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QLineEdit>
#include <QPushButton>
#include <QTest>
#include <QTreeWidget>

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

// A port that was free when the folder was made can be another program's by now.
bool letTheSystemChooseThePort(const AppPaths &paths)
{
    const QString folder = paths.dataFolder(App::Collector);
    if (!ensurePrivateFolder(folder))
        return false;
    QFile file(QDir(folder).filePath(u"config.json"_s));
    const QByteArray config = R"({"listen": "127.0.0.1", "port": 0})";
    return file.open(QIODevice::WriteOnly) && file.write(config) == config.size();
}

// The dialogs of that kind that show.
template <typename Dialog>
QList<Dialog *> shownOf()
{
    QList<Dialog *> shown;
    const QWidgetList windows = QApplication::topLevelWidgets();
    for (QWidget *window : windows) {
        if (auto *dialog = qobject_cast<Dialog *>(window); dialog && dialog->isVisible())
            shown.append(dialog);
    }
    return shown;
}

} // namespace

class ProgramTraysTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QVERIFY(useSystemTls()); }
    void init()
    {
        m_folder = std::make_unique<TestFolder>();
        m_paths = std::make_unique<AppPaths>(m_folder->path());
    }
    void reporter();
    void reporterOfATestCopy();
    void aClickOpensTheSession();
    void collector();
    void pairsFromTheMenus();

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
    QVERIFY(place.icon->toolTip.contains("No collector is paired"_L1));
    QVERIFY(tray.menu().actions().first()->text() != "High Raven Reporter"_L1); // a test copy

    QAction *notifications = entry(tray.menu(), u"Show notifications"_s);
    QVERIFY(notifications->isChecked());
    QAction *onlyInUse = entry(tray.menu(), u"Only when I use this computer"_s);
    QVERIFY(onlyInUse->isChecked());
    onlyInUse->trigger();
    QVERIFY(!reporter.notices().isOnlyInUse());
    QVERIFY(!onlyInUse->isChecked());
    notifications->trigger();
    QVERIFY(!reporter.notices().isOn());
    QVERIFY(!notifications->isChecked());
    QVERIFY(!onlyInUse->isEnabled());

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
    QVERIFY(letTheSystemChooseThePort(*m_paths));
    Collector collector(*m_paths, std::move(options));
    QVERIFY2(collector.start() == InstanceLock::Result::Taken, qPrintable(collector.errorString()));
    FakeTrayPlace place;
    Tray tray(collectorTray(collector, *m_paths), place.place(), Tray::Timing());
    QVERIFY(place.icon->toolTip.contains("Listening at"_L1));
    QVERIFY(!entry(tray.menu(), u"No machine is paired"_s)->isEnabled());
    QAction *autostart = entry(tray.menu(), u"sign in"_s);
    autostart->trigger();
    QVERIFY(autostart->isChecked());
    QCOMPARE(collector.autostart()->state(), Autostart::State::On);
}

// Neither dialog holds up its program, so both can be in this one.
void ProgramTraysTest::pairsFromTheMenus()
{
    const TestFolder other;
    const AppPaths there(other.path());
    QVERIFY(letTheSystemChooseThePort(there));
    Collector collector(there, Collector::Options());
    QVERIFY2(collector.start() == InstanceLock::Result::Taken, qPrintable(collector.errorString()));
    Reporter reporter(*m_paths, Reporter::Options());
    QCOMPARE(reporter.start(), InstanceLock::Result::Taken);
    FakeTrayPlace place;
    auto collectorIcon =
        std::make_unique<Tray>(collectorTray(collector, there), place.place(), Tray::Timing());
    FakeTrayPlace otherPlace;
    Tray reporterIcon(reporterTray(reporter, *m_paths), otherPlace.place(), Tray::Timing());

    entry(collectorIcon->menu(), u"Pair a Machine"_s)->trigger();
    QTRY_VERIFY(collector.pairing().isOpen());
    entry(reporterIcon.menu(), u"Connect to a Collector"_s)->trigger();
    entry(reporterIcon.menu(), u"Connect to a Collector"_s)->trigger(); // the same one again
    QCOMPARE(shownOf<ConnectDialog>().size(), 1);
    QCOMPARE(shownOf<AgentsDialog>().size(), 0); // in no test by itself
    entry(reporterIcon.menu(), u"Coding Agents"_s)->trigger();
    QCOMPARE(shownOf<AgentsDialog>().size(), 1);
    shownOf<AgentsDialog>().first()->close();
    ConnectDialog *connecting = shownOf<ConnectDialog>().first();
    connecting->findChild<QLineEdit *>(u"address"_s)
        ->setText(u"127.0.0.1:%1"_s.arg(collector.port()));
    connecting->findChild<QPushButton *>(u"next"_s)->click();
    PairMachineDialog *allowing = shownOf<PairMachineDialog>().value(0);
    QVERIFY(allowing);
    auto *yes = allowing->findChild<QPushButton *>(u"allow"_s);
    QTRY_VERIFY(yes->isVisible() && yes->isEnabled());
    yes->click();
    connecting->findChild<QPushButton *>(u"next"_s)->click();
    QTRY_COMPARE(shownOf<ConnectDialog>().size(), 0);
    QTRY_COMPARE(reporter.collectors().links().size(), std::size_t(1));
    QTRY_VERIFY(reporter.collectors().links().front()->isAnswering());
    QCOMPARE(collector.status()["machines"_L1].toInteger(), 1);

    entry(collectorIcon->menu(), u"Paired Machines"_s)->trigger();
    QCOMPARE(shownOf<MachinesDialog>().size(), 1);
    const auto *machines = shownOf<MachinesDialog>().first()->findChild<QTreeWidget *>();
    QTRY_COMPARE(machines->topLevelItemCount(), 1);

    entry(collectorIcon->menu(), u"GitHub and GitLab"_s)->trigger();
    QCOMPARE(shownOf<ForgeTokensDialog>().size(), 1);
    const auto *add = shownOf<ForgeTokensDialog>().first()->findChild<QPushButton *>(u"addToken"_s);
    QTRY_VERIFY(add->isEnabled()); // the collector has answered

    // The dialogs go with their icon, before the collector that they speak to.
    collectorIcon.reset();
    QCOMPARE(shownOf<ForgeTokensDialog>().size(), 0);
    QCOMPARE(shownOf<MachinesDialog>().size(), 0);
    QCOMPARE(shownOf<PairMachineDialog>().size(), 0);
}

QTEST_MAIN(ProgramTraysTest)
#include "tst_programtrays.moc"
