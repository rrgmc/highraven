// One icon for two programs: the UI's menu in the icon of the collector's app.
#include "FakeTrayPlace.h"
#include "platform/channel/Channel.h"
#include "platform/channel/ProgramChannel.h"
#include "platform/channel/SharedIcon.h"
#include "support/Wait.h"
#include "tray/Tray.h"
#include "tray/TrayGuest.h"

#include <QDialog>
#include <QLocalServer>
#include <QLocalSocket>
#include <QSignalSpy>
#include <QTemporaryDir>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

QStringList texts(const QMenu &menu)
{
    QStringList texts;
    const QList<QAction *> actions = menu.actions();
    for (const QAction *action : actions) {
        if (action->isVisible())
            texts << (action->isSeparator() ? u"-"_s : action->text());
    }
    return texts;
}

QAction *entry(const QMenu &menu, const QString &text)
{
    const QList<QAction *> actions = menu.actions();
    for (QAction *action : actions) {
        if (action->text() == text)
            return action;
    }
    qFatal("no entry %s", qPrintable(text));
    return nullptr;
}

// The app with the icon, without its Watcher.
struct IconApp {
    IconApp(const AppPaths &paths, bool withIcon)
        : channel(paths, App::Watcher,
                  [this](const QJsonObject &, const ProgramChannel::Answer &done) {
                      ++refused;
                      done({{"ok"_L1, false}, {"error"_L1, "unknown"_L1}});
                  })
    {
        if (!channel.listen(nullptr))
            qFatal("cannot listen");
        if (withIcon)
            showIcon();
    }

    void showIcon()
    {
        host = std::make_unique<IconHost>(channel);
        Tray::Program program;
        program.app = App::Watcher;
        program.name = u"Collector"_s;
        program.look = [] {
            return TrayView{.health = TrayView::Health::Good, .lines = {u"home: connected"_s}};
        };
        program.openUi = [this] { ++opened; };
        program.commands = {{.text = u"Settings"_s, .run = [] {}}};
        program.stopText = u"Stop"_s;
        program.stop = [] {};
        program.host = host.get();
        Tray::Timing timing;
        timing.retry = 5ms;
        timing.giveUp = 1h;
        tray = std::make_unique<Tray>(std::move(program), place.place(), timing);
    }

    int refused = 0;
    int opened = 0;
    FakeTrayPlace place;
    ProgramChannel channel;
    std::unique_ptr<IconHost> host;
    std::unique_ptr<Tray> tray;
};

} // namespace

class SharedTrayTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        m_folder = std::make_unique<QTemporaryDir>();
        m_paths = std::make_unique<AppPaths>(m_folder->path());
        m_lines.clear();
        m_problem.clear();
        m_on = false;
        m_settings = m_quits = 0;
    }
    void oneMenu();
    void clicks();
    void switchThatFails();
    void looksWhenTheMenuOpens();
    void comesToTheFront();
    void waitsForTheIcon();
    void withoutAnIcon();
    void theAppEnds();
    void theUiEnds();
    void anAppThatSaysNothing();

private:
    std::unique_ptr<TrayGuest> guest()
    {
        Tray::Program program;
        program.app = App::Ui;
        program.name = u"High Raven"_s;
        program.look = [this] {
            return TrayView{.health = TrayView::Health::Good, .lines = m_lines};
        };
        program.commands = {{.text = u"Settings"_s,
                             .run = [this] { ++m_settings; },
                             .textBeside = u"Its settings"_s},
                            {.text = {}, .run = [] {}, .changingText = [] { return QString(); }}};
        program.switches = {{.text = u"Switch"_s,
                             .state = [this] { return m_on; },
                             .set =
                                 [this](bool on) {
                                     if (m_problem.isEmpty())
                                         m_on = on;
                                     return m_problem;
                                 }}};
        program.stopText = u"Quit"_s;
        program.stop = [this] { ++m_quits; };
        program.stopTextBeside = u"Quit it"_s;
        IconGuest::Timing timing;
        timing.first = 0ms; // the app is in this thread, so it cannot answer meanwhile
        timing.answer = m_answerTime;
        timing.retry = 5ms;
        return std::make_unique<TrayGuest>(std::move(program), *m_paths, timing);
    }

    std::unique_ptr<QTemporaryDir> m_folder;
    std::unique_ptr<AppPaths> m_paths;
    std::chrono::milliseconds m_answerTime = 1h;
    QStringList m_lines;
    QString m_problem;
    std::optional<bool> m_on;
    int m_settings = 0;
    int m_quits = 0;
};

void SharedTrayTest::oneMenu()
{
    IconApp app(*m_paths, true);
    m_lines = {u"A & B"_s};
    const auto ui = guest();
    ui->start();
    QTRY_VERIFY(app.host->menu());
    QVERIFY(ui->isJoined());
    QCOMPARE(
        texts(app.tray->menu()),
        (QStringList{u"High Raven"_s, u"A && B"_s, u"-"_s, u"&Open High Raven"_s, u"Its settings"_s,
                     u"-"_s, u"Switch"_s, u"-"_s, u"Quit it"_s, u"-"_s, u"Collector"_s,
                     u"home: connected"_s, u"-"_s, u"Settings"_s, u"-"_s, u"Stop"_s}));
    QVERIFY(!entry(app.tray->menu(), u"High Raven"_s)->isEnabled());
    QVERIFY(!entry(app.tray->menu(), u"Collector"_s)->isEnabled());
    QCOMPARE(app.tray->menu().defaultAction(), entry(app.tray->menu(), u"&Open High Raven"_s));
    QVERIFY(entry(app.tray->menu(), u"Switch"_s)->isCheckable());
    QVERIFY(!entry(app.tray->menu(), u"Its settings"_s)->isCheckable());
}

void SharedTrayTest::clicks()
{
    IconApp app(*m_paths, true);
    const auto ui = guest();
    ui->start();
    QTRY_VERIFY(app.host->menu());
    QAction *change = entry(app.tray->menu(), u"Switch"_s);
    change->trigger();
    QTRY_COMPARE(m_on, true);
    QTRY_COMPARE(app.host->menu()->entries.at(1).on, true);
    QVERIFY(change->isChecked()); // still the same entry
    change->trigger();
    QTRY_COMPARE(m_on, false);
    entry(app.tray->menu(), u"Quit it"_s)->trigger();
    QTRY_COMPARE(m_quits, 1);
    QCOMPARE(m_settings, 0);
    QCOMPARE(app.opened, 0);
}

void SharedTrayTest::switchThatFails()
{
    IconApp app(*m_paths, true);
    const auto ui = guest();
    ui->start();
    QTRY_VERIFY(app.host->menu());
    m_problem = u"it did not work"_s;
    entry(app.tray->menu(), u"Switch"_s)->trigger();
    QTRY_VERIFY(texts(app.tray->menu()).contains(m_problem));
    QVERIFY(!entry(app.tray->menu(), u"Switch"_s)->isChecked());
}

void SharedTrayTest::looksWhenTheMenuOpens()
{
    IconApp app(*m_paths, true);
    const auto ui = guest();
    ui->start();
    QTRY_VERIFY(app.host->menu());
    m_on.reset();
    m_lines = {u"new"_s};
    emit app.tray->menu().aboutToShow();
    QTRY_VERIFY(texts(app.tray->menu()).contains(u"new"_s));
    QVERIFY(!entry(app.tray->menu(), u"Switch"_s)->isEnabled());
}

void SharedTrayTest::comesToTheFront()
{
    IconApp app(*m_paths, true);
    const auto ui = guest();
    ui->start();
    QTRY_VERIFY(app.host->menu());
    entry(app.tray->menu(), u"Its settings"_s)->trigger();
    QTRY_COMPARE(app.opened, 1);
    QCOMPARE(m_settings, 1);
    // Quit under a dialog brings that up.
    QDialog dialog;
    dialog.setModal(true);
    dialog.show();
    entry(app.tray->menu(), u"Quit it"_s)->trigger();
    QTRY_COMPARE(app.opened, 2);
}

void SharedTrayTest::waitsForTheIcon()
{
    IconApp app(*m_paths, false);
    app.place.isThere = false;
    app.showIcon();
    const auto ui = guest();
    ui->start();
    QVERIFY(staysFalse([&] { return ui->isJoined(); }, 100ms));
    app.place.isThere = true;
    QTRY_VERIFY(ui->isJoined());
}

// A headless Watcher, or one of an older version.
void SharedTrayTest::withoutAnIcon()
{
    IconApp app(*m_paths, false);
    const auto ui = guest();
    QSignalSpy left(ui.get(), &TrayGuest::left);
    ui->start();
    QTRY_VERIFY(app.refused > 2);
    QVERIFY(!ui->isJoined());
    QCOMPARE(left.size(), 0);
}

void SharedTrayTest::theAppEnds()
{
    auto app = std::make_unique<IconApp>(*m_paths, true);
    const auto ui = guest();
    QSignalSpy left(ui.get(), &TrayGuest::left);
    ui->start();
    QTRY_VERIFY(ui->isJoined());
    app.reset();
    QTRY_COMPARE(left.size(), 1);
    QVERIFY(!ui->isJoined());
    app = std::make_unique<IconApp>(*m_paths, true);
    QTRY_VERIFY(ui->isJoined());
}

void SharedTrayTest::theUiEnds()
{
    IconApp app(*m_paths, true);
    auto ui = guest();
    ui->start();
    QTRY_VERIFY(app.host->menu());
    ui.reset();
    QTRY_VERIFY(!app.host->menu());
    QCOMPARE(texts(app.tray->menu()),
             (QStringList{u"Collector"_s, u"home: connected"_s, u"-"_s, u"&Open High Raven"_s,
                          u"Settings"_s, u"-"_s, u"Stop"_s}));
    QCOMPARE(app.tray->menu().defaultAction(), entry(app.tray->menu(), u"&Open High Raven"_s));
}

void SharedTrayTest::anAppThatSaysNothing()
{
    QLocalServer silent;
    QVERIFY(listenForPrograms(silent, *m_paths, App::Watcher, nullptr));
    int asked = 0;
    connect(&silent, &QLocalServer::newConnection, this, [&] {
        while (silent.nextPendingConnection())
            ++asked;
    });
    m_answerTime = 20ms;
    const auto ui = guest();
    m_answerTime = 1h;
    ui->start();
    QTRY_VERIFY(asked > 2);
    QVERIFY(!ui->isJoined());
    stopListening(silent);
}

QTEST_MAIN(SharedTrayTest)
#include "tst_sharedtray.moc"
