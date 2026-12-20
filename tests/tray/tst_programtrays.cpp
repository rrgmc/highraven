// The menus of the two programs, over the real Reporter and the real collector.
#include "../reporter/FakeNotifier.h"
#include "FakeTrayPlace.h"
#include "collector/Collector.h"
#include "collector/CollectorConfig.h"
#include "collector/PairingDesk.h"
#include "dialogs/ConnectDialog.h"
#include "dialogs/DurationField.h"
#include "dialogs/ForgeTokensDialog.h"
#include "dialogs/MachinesDialog.h"
#include "dialogs/PairMachineDialog.h"
#include "paired/CollectorWatch.h"
#include "platform/channel/UiChannel.h"
#include "platform/core/PrivateFiles.h"
#include "reporter/Notices.h"
#include "reporter/Reporter.h"
#include "reporter/TrackingPause.h"
#include "secure/Tls.h"
#include "support/TestFolder.h"
#include "tray/AgentsDialog.h"
#include "tray/CollectorSettingsDialog.h"
#include "tray/CollectorTray.h"
#include "tray/ReporterSettingsDialog.h"
#include "tray/ReporterTray.h"

#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTabWidget>
#include <QTcpServer>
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

template <typename Widget>
Widget *part(const QWidget *dialog, const char *name)
{
    auto *found = dialog->findChild<Widget *>(QString::fromLatin1(name));
    if (!found)
        qFatal("no %s", name);
    return found;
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
    void reporterSettings();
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
    notifications->trigger();
    QVERIFY(!reporter.notices().isOn());
    QVERIFY(!notifications->isChecked());
    notifications->trigger();

    QAction *pause = entry(tray.menu(), u"Pause tracking"_s);
    QVERIFY(!pause->isChecked());
    pause->trigger();
    QVERIFY(pause->isChecked());
    QVERIFY(isTrackingPaused(*m_paths));
    QVERIFY(place.icon->toolTip.contains("Tracking is paused"_L1));
    pause->trigger();
    QVERIFY(!isTrackingPaused(*m_paths));
    QVERIFY(!place.icon->toolTip.contains("paused"_L1));
}

void ProgramTraysTest::reporterSettings()
{
    Shown shown;
    Reporter::Options options;
    options.tray = true;
    options.notifier = std::make_unique<FakeNotifier>(shown);
    options.autostart = std::make_unique<FakeAutostart>();
    Reporter reporter(*m_paths, std::move(options));
    QCOMPARE(reporter.start(), InstanceLock::Result::Taken);
    FakeTrayPlace place;
    Tray tray(reporterTray(reporter, *m_paths), place.place(), Tray::Timing());
    const auto open = [&tray] {
        entry(tray.menu(), u"Settings"_s)->trigger();
        return shownOf<ReporterSettingsDialog>().value(0);
    };

    // Nothing is written for a look.
    ReporterSettingsDialog *dialog = open();
    QVERIFY(dialog);
    part<QPushButton>(dialog, "ok")->click();
    QVERIFY(!dialog->isVisible());
    QVERIFY(!QFile::exists(m_paths->configFile(App::Reporter)));
    QVERIFY(!QFile::exists(m_paths->reporterStartFile()));

    dialog = open();
    auto *notify = part<QCheckBox>(dialog, "notify");
    auto *onlyInUse = part<QCheckBox>(dialog, "onlyInUse");
    QVERIFY(notify->isChecked() && onlyInUse->isChecked());
    notify->setChecked(false);
    QVERIFY(!onlyInUse->isEnabled());
    notify->setChecked(true);
    onlyInUse->setChecked(false);
    part<QLineEdit>(dialog, "machines")->setText(u" laptop, ,desk "_s);
    part<QCheckBox>(dialog, "automatic")->setChecked(true);
    part<QSpinBox>(dialog, "interval")->setValue(0);
    part<QSpinBox>(dialog, "heartbeat")->setValue(5);
    auto *claude = part<QLineEdit>(dialog, "claude");
    claude->setText(u"nowhere/claude"_s);
    part<QPushButton>(dialog, "ok")->click();
    QVERIFY(dialog->isVisible()); // there is no such program, and so nothing has changed
    QVERIFY(claude->isVisible()); // its page is in front
    QVERIFY(part<QLabel>(dialog, "problem")->isVisible());
    QVERIFY(!QFile::exists(m_paths->configFile(App::Reporter)));
    claude->clear();
    part<QPushButton>(dialog, "ok")->click();
    QVERIFY(!dialog->isVisible());

    QVERIFY(!reporter.notices().isOnlyInUse());
    QVERIFY(reporter.notices().isOn());
    QCOMPARE(reporter.config().notifications.machines, (QStringList{u"laptop"_s, u"desk"_s}));
    QCOMPARE(reporter.config().heartbeat, std::chrono::seconds(5));
    QCOMPARE(reporter.status()["summaries"_L1]["automatic"_L1], QJsonValue(true));
    QString error;
    const auto written = ReporterConfig::load(*m_paths, error);
    QVERIFY2(written, qPrintable(error));
    QCOMPARE(*written, reporter.config());

    // Cancel leaves everything, and so does Escape on a page that is a dialog itself.
    dialog = open();
    part<QCheckBox>(dialog, "automatic")->setChecked(false);
    dialog->showPage(ReporterSettingsDialog::kAgentsPage);
    auto *agents = dialog->findChild<AgentsDialog *>();
    QVERIFY(agents && agents->isVisible());
    QTest::keyClick(agents, Qt::Key_Escape);
    QVERIFY(!dialog->isVisible());
    QVERIFY(reporter.config().summaries.automatic);

    // Hooks start what the logon entry starts.
    dialog = open();
    part<QCheckBox>(dialog, "startAtSignIn")->setChecked(true);
    part<QPushButton>(dialog, "ok")->click();
    QCOMPARE(reporter.autostart()->state(), Autostart::State::On);
    QFile file(m_paths->reporterStartFile());
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QString program = QJsonDocument::fromJson(file.readAll())["program"_L1].toString();
    QVERIFY2(program.contains("highraven-reporter-tray"_L1), qPrintable(program));
    file.close();
    dialog = open();
    part<QCheckBox>(dialog, "startAtSignIn")->setChecked(false);
    part<QPushButton>(dialog, "ok")->click();
    QVERIFY(!QFile::exists(m_paths->reporterStartFile()));
}

void ProgramTraysTest::reporterOfATestCopy()
{
    Reporter reporter(*m_paths, Reporter::systemOptions(*m_paths, true));
    QCOMPARE(reporter.start(), InstanceLock::Result::Taken);
    FakeTrayPlace place;
    Tray tray(reporterTray(reporter, *m_paths), place.place(), Tray::Timing());
    QVERIFY(!entry(tray.menu(), u"Show notifications"_s)->isEnabled());
    entry(tray.menu(), u"Settings"_s)->trigger();
    const ReporterSettingsDialog *dialog = shownOf<ReporterSettingsDialog>().value(0);
    QVERIFY(dialog);
    QVERIFY(!part<QCheckBox>(dialog, "startAtSignIn")->isEnabled());
    QVERIFY(!part<QCheckBox>(dialog, "notify")->isEnabled());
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

    const auto open = [&tray] {
        entry(tray.menu(), u"Settings"_s)->trigger();
        return shownOf<CollectorSettingsDialog>().value(0);
    };
    const QSignalSpy restarts(&collector, &Collector::restartWanted);
    const auto file = [this] {
        QFile in(m_paths->configFile(App::Collector));
        return in.open(QIODevice::ReadOnly) ? in.readAll() : QByteArray();
    };
    const QByteArray asItWas = file();
    CollectorSettingsDialog *dialog = open();
    QVERIFY(dialog);
    part<QPushButton>(dialog, "ok")->click();
    QVERIFY(!dialog->isVisible());
    QCOMPARE(file(), asItWas);

    // These count at once.
    dialog = open();
    part<QCheckBox>(dialog, "startAtSignIn")->setChecked(true);
    part<QCheckBox>(dialog, "error")->setChecked(true);
    part<DurationField>(dialog, "after")->setValue(std::chrono::seconds(90));
    part<DurationField>(dialog, "stuckLimit")->setValue(std::chrono::hours(1));
    part<DurationField>(dialog, "archiveIdle")->setValue({});
    part<QLineEdit>(dialog, "ntfy")->setText(u"no address"_s);
    part<QPushButton>(dialog, "ok")->click();
    QVERIFY(dialog->isVisible());
    QVERIFY(part<QLineEdit>(dialog, "ntfy")->isVisible()); // its page is in front
    QVERIFY(part<QLabel>(dialog, "problem")->text().contains("ntfy"_L1));
    QCOMPARE(file(), asItWas);
    part<QLineEdit>(dialog, "ntfy")->setText(u"https://ntfy.example/topic"_s);
    part<QLineEdit>(dialog, "ntfyToken")->setText(u"tk_example"_s);
    part<QPushButton>(dialog, "ok")->click();
    QVERIFY(!dialog->isVisible());
    QCOMPARE(collector.autostart()->state(), Autostart::State::On);
    QVERIFY(collector.config().notices.error);
    QCOMPARE(collector.config().ntfy.address(), u"https://ntfy.example/topic"_s);
    const QJsonObject expected{
        {"listen"_L1, "127.0.0.1"_L1},
        {"port"_L1, 0},
        {"notify"_L1, QJsonObject{{"error"_L1, true}, {"after"_L1, "90s"_L1}}},
        {"rules"_L1, QJsonObject{{"stuck"_L1, "1h"_L1}, {"archive_idle"_L1, "0"_L1}}},
        {"ntfy"_L1, QJsonObject{{"address"_L1, "https://ntfy.example/topic"_L1},
                                {"token"_L1, "tk_example"_L1}}}};
    QCOMPARE(QJsonDocument::fromJson(file()).object(), expected);
    QCOMPARE(restarts.count(), 0);

    // A port that is taken would leave no collector.
    QTcpServer other;
    QVERIFY(other.listen(QHostAddress::LocalHost));
    dialog = open();
    const QByteArray before = file();
    auto *ok = part<QPushButton>(dialog, "ok");
    QVERIFY(!part<QLabel>(dialog, "restart")->isVisible());
    part<QSpinBox>(dialog, "port")->setValue(other.serverPort());
    QVERIFY(part<QLabel>(dialog, "restart")->isVisible());
    ok->click();
    QVERIFY(dialog->isVisible());
    QCOMPARE(file(), before);
    QCOMPARE(restarts.count(), 0);
    part<QSpinBox>(dialog, "port")->setValue(0);
    QVERIFY(!part<QLabel>(dialog, "restart")->isVisible());
    part<QLineEdit>(dialog, "name")->setText(u"Attic"_s);
    ok->click();
    QVERIFY(!dialog->isVisible());
    QCOMPARE(restarts.count(), 1);
    QCOMPARE(QJsonDocument::fromJson(file())["name"_L1].toString(), u"Attic"_s);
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
    QCOMPARE(shownOf<ReporterSettingsDialog>().size(), 0); // in no test by itself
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

    entry(collectorIcon->menu(), u"Settings"_s)->trigger();
    const CollectorSettingsDialog *settings = shownOf<CollectorSettingsDialog>().value(0);
    QVERIFY(settings);
    auto *pages = settings->findChild<QTabWidget *>();
    const auto *machines = settings->findChild<MachinesDialog *>();
    QVERIFY(machines);
    pages->setCurrentIndex(pages->indexOf(machines));
    QTRY_COMPARE(machines->findChild<QTreeWidget *>()->topLevelItemCount(), 1);
    const auto *tokens = settings->findChild<ForgeTokensDialog *>();
    QVERIFY(tokens);
    pages->setCurrentIndex(pages->indexOf(tokens));
    QTRY_VERIFY(part<QPushButton>(tokens, "addToken")->isEnabled()); // the collector has answered

    // The dialogs go with their icon, before the collector that they speak to.
    collectorIcon.reset();
    QCOMPARE(shownOf<CollectorSettingsDialog>().size(), 0);
    QCOMPARE(shownOf<PairMachineDialog>().size(), 0);
}

QTEST_MAIN(ProgramTraysTest)
#include "tst_programtrays.moc"
