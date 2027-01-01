#include "../notices/FakeNotifier.h"
#include "../platform_gui/FakeHotkey.h"
#include "../tray/FakeTrayPlace.h"
#include "FakePanels.h"
#include "RealPanels.h"
#include "mirante/dashboard/DashboardStore.h"
#include "mirante/dashboard/panels/PanelRegistry.h"
#include "notices/Notices.h"
#include "paired/CollectorWatch.h"
#include "platform/channel/ProgramChannel.h"
#include "platform/channel/SharedIcon.h"
#include "platform/core/Autostart.h"
#include "support/Wait.h"
#include "tray/Tray.h"
#include "ui/Banner.h"
#include "ui/MainWindow.h"
#include "ui/SettingsDialog.h"
#include "ui/UiSettings.h"
#include "ui/dashboard/DetachedWindow.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTimer>

#include <functional>

using namespace highraven;

namespace
{

// Whether `what` ends the program, whose event loop runs meanwhile: without one, nothing quits.
bool endsTheProgram(const std::function<void()> &what)
{
    // Takes the request before the windows close.
    class Catcher : public QObject
    {
    public:
        Catcher() { qApp->installEventFilter(this); }

    protected:
        bool eventFilter(QObject *watched, QEvent *event) override
        {
            if (watched != qApp || event->type() != QEvent::Quit)
                return false;
            QCoreApplication::exit(1);
            return true;
        }
    };
    const Catcher catcher;
    QTimer::singleShot(0, qApp, what);
    QTimer::singleShot(300, &catcher, [] { QCoreApplication::exit(0); });
    return QApplication::exec() == 1;
}

const QKeySequence key("Alt+Shift+H");
const UiSettings allOff{.closeToTray = false};

struct FakeAutostartState {
    Autostart::State state = Autostart::State::Off;
    QString error;
    int changes = 0;
};

class FakeAutostart : public Autostart
{
public:
    explicit FakeAutostart(FakeAutostartState &data) : m_data(data) {}

    State state() const override { return m_data.state; }
    bool setOn(bool on, QString *error) override
    {
        ++m_data.changes;
        if (!m_data.error.isEmpty()) {
            if (error)
                *error = m_data.error;
            return false;
        }
        m_data.state = on ? State::On : State::Off;
        return true;
    }

private:
    FakeAutostartState &m_data;
};

} // namespace

// Hiding to the tray (docs/design.md).
class HidingTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        folder = std::make_unique<QTemporaryDir>();
        registry = std::make_unique<mirante::PanelRegistry>();
        for (const char *type : {"sessions", "activity", "notifications", "hours"})
            registry->add(std::make_unique<FakePanelType>(type));
        place.isThere = true;
        keys.ofAnother = {};
        nextKeys.ofAnother = {};
        autostart = {};
    }

    void cleanup()
    {
        window.reset();
        registry.reset();
    }

    // Nothing is set yet: it goes on in the tray, where the notifications come from.
    void staysAtFirst()
    {
        start({});
        QVERIFY(place.icon);
        QVERIFY(!endsTheProgram([this] { window->close(); }));
        QVERIFY(!window->isVisible());
        emit place.icon->triggered();
        QVERIFY(window->isVisible());
    }

    void withAllOff()
    {
        start(allOff);
        QVERIFY(!place.icon);
        QVERIFY(endsTheProgram([this] { window->close(); }));
        QVERIFY(!window->isVisible());
        start(allOff);
        window->showMinimized();
        QCoreApplication::processEvents();
        QVERIFY(window->isVisible());
    }

    void closing()
    {
        start({.closeToTray = true});
        QVERIFY(place.icon);
        const QString id = window->current();
        window->detach(id);
        QPointer<DetachedWindow> other = detached();
        QVERIFY(other->isVisible());
        QVERIFY(!endsTheProgram([this] { window->close(); }));
        QVERIFY(!window->isVisible());
        QVERIFY(other && !other->isVisible()); // it hides, and is not put back
        QCOMPARE(window->detached(), QStringList{id});
        // A message that closes while nothing else shows does not end the program.
        QVERIFY(!endsTheProgram([] {
            QWidget message;
            message.show();
            message.close();
        }));

        emit place.icon->triggered();
        QVERIFY(window->isVisible());
        QVERIFY(other->isVisible());
    }

    // A monitor that leaves while the app is hidden makes the system push the hidden windows
    // onto the screens left, and when it returns the system moves back only the shown ones.
    void comingBackWhereTheyHid()
    {
        start({.closeToTray = true, .minimizeToTray = true, .globalKey = key});
        window->detach(window->current());
        QPointer<DetachedWindow> other = detached();
        QVERIFY(testing::waitForWindowExposed(other));
        const QRect available = window->screen()->availableGeometry();
        const QRect mainPlace(available.topLeft() + QPoint(120, 90), QSize(700, 500));
        const QRect otherPlace(available.topLeft() + QPoint(300, 200), QSize(400, 300));
        window->setGeometry(mainPlace);
        other->setGeometry(otherPlace);
        QTRY_COMPARE(window->geometry(), mainPlace);
        QTRY_COMPARE(other->geometry(), otherPlace);

        window->hideApp();
        QVERIFY(!window->isVisible() && !other->isVisible());
        // Where the system pushes them.
        window->setGeometry(mainPlace.translated(-100, -80));
        other->setGeometry(otherPlace.translated(-250, -150));
        keys.press();
        QVERIFY(window->isVisible() && other->isVisible());
        QTRY_COMPARE(window->geometry(), mainPlace);
        QTRY_COMPARE(other->geometry(), otherPlace);

        // Minimized to the tray, alone.
        window->showMinimized();
        QTRY_VERIFY(!window->isVisible());
        QVERIFY(other->isVisible());
        window->setGeometry(mainPlace.translated(-100, -80));
        emit place.icon->triggered();
        QVERIFY(window->isVisible() && !window->isMinimized());
        QTRY_COMPARE(window->geometry(), mainPlace);
    }

    // The icon is there for something else, so closing still ends the program.
    void closingEndsItOtherwise()
    {
        start({.closeToTray = false, .minimizeToTray = true});
        QVERIFY(endsTheProgram([this] { window->close(); }));
    }

    void quittingWhileHidden()
    {
        start({.closeToTray = true});
        const QString id = window->current();
        window->detach(id);
        window->close();
        QTimer::singleShot(0, qApp, &QApplication::quit);
        QCOMPARE(QApplication::exec(), 0);
        start({.closeToTray = true});
        QCOMPARE(window->detached(), QStringList{id});
        QVERIFY(window->isVisible());
    }

    void withoutAPlaceForTheIcon()
    {
        place.isThere = false;
        start({.closeToTray = true, .minimizeToTray = true, .globalKey = key});
        QVERIFY(QApplication::quitOnLastWindowClosed());
        window->hideApp();
        QCoreApplication::processEvents();
        QVERIFY(window->isVisible()); // in the taskbar
        QVERIFY(window->isMinimized());
        window->close();
        QVERIFY(!window->isVisible());
    }

    void minimizing()
    {
        start({.closeToTray = false, .minimizeToTray = true});
        window->detach(window->current());
        window->showMinimized();
        QTRY_VERIFY(!window->isVisible());
        QVERIFY(detached()->isVisible()); // it has a minimize button of its own
        window->showInFront();
        QVERIFY(window->isVisible());
        QVERIFY(!window->isMinimized());
    }

    void theKey()
    {
        start({.closeToTray = false, .globalKey = key});
        QCOMPARE(keys.taken, key);
        QVERIFY(place.icon); // something to hide to
        window->activateWindow();
        QVERIFY(testing::waitForWindowActive(window.get()));
        keys.press();
        QVERIFY(!window->isVisible());
        keys.press();
        QVERIFY(window->isVisible());
        // Behind another program's window it comes to the front.
        window->showMinimized();
        keys.press();
        QVERIFY(window->isVisible() && !window->isMinimized());
    }

    void aDialogStays()
    {
        start({.closeToTray = true, .globalKey = key});
        bool isSeen = false;
        QTimer::singleShot(0, this, [&] {
            auto *dialog = window->findChild<SettingsDialog *>();
            QVERIFY(dialog);
            keys.press();
            isSeen = dialog->isVisible() && window->isVisible();
            dialog->reject();
        });
        window->showSettings();
        QVERIFY(isSeen);
    }

    void theKeyForTheNextSession()
    {
        const QKeySequence next("Alt+Shift+N");
        start({.closeToTray = false, .nextKey = next});
        QCOMPARE(nextKeys.taken, next);
        QVERIFY(keys.taken.isEmpty());
        QVERIFY(!place.icon); // it hides nothing
        const QSignalSpy wanted(window.get(), &MainWindow::nextWanted);
        nextKeys.press();
        QCOMPARE(wanted.size(), 1);
        QVERIFY(window->isVisible());

        const auto setKeys = [this](const QKeySequence &app, const QKeySequence &other) {
            QString problem;
            QTimer::singleShot(0, this, [&, app, other] {
                auto *dialog = window->findChild<SettingsDialog *>();
                dialog->findChild<QKeySequenceEdit *>("globalKey")->setKeySequence(app);
                dialog->findChild<QKeySequenceEdit *>("nextKey")->setKeySequence(other);
                dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
                if (dialog->isVisible()) {
                    problem = dialog->findChild<QLabel *>("problem")->text();
                    dialog->reject();
                }
            });
            window->showSettings();
            return problem;
        };
        QCOMPARE(setKeys(next, next), "The two keys must not be the same.");
        QCOMPARE(nextKeys.taken, next);
        QVERIFY(keys.taken.isEmpty());
        // Each may take what the other had.
        QCOMPARE(setKeys(key, next), QString());
        QCOMPARE(setKeys(next, key), QString());
        QCOMPARE(keys.taken, next);
        QCOMPARE(nextKeys.taken, key);
        // When one is refused, both stay as they were.
        nextKeys.ofAnother = QKeySequence("Ctrl+Alt+K");
        QVERIFY(setKeys(key, nextKeys.ofAnother).contains("another program"));
        QCOMPARE(keys.taken, next);
        QCOMPARE(nextKeys.taken, key);
        QCOMPARE(UiSettings::load(file()).nextKey, key);
    }

    void aKeyThatIsTaken()
    {
        keys.ofAnother = key;
        start({.closeToTray = true, .globalKey = key});
        QVERIFY(window->findChild<Banner *>()->isVisible());
        QVERIFY(window->findChild<Banner *>()->text().contains("another program"));
        QVERIFY(place.icon); // the rest works
    }

    void settings()
    {
        start(allOff);
        keys.ofAnother = QKeySequence("Ctrl+Alt+K");
        bool isDone = false;
        QTimer::singleShot(0, this, [&] {
            auto *dialog = window->findChild<SettingsDialog *>();
            QVERIFY(dialog);
            auto *problem = dialog->findChild<QLabel *>("problem");
            auto *edit = dialog->findChild<QKeySequenceEdit *>("globalKey");
            auto *ok = dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
            keepInTray(dialog, "When its window closes");
            edit->setKeySequence(keys.ofAnother);
            ok->click();
            QVERIFY(dialog->isVisible());
            QVERIFY(problem->isVisible());
            QVERIFY(!place.icon); // nothing has changed
            edit->setKeySequence(key);
            ok->click();
            QVERIFY(!dialog->isVisible());
            isDone = true;
        });
        window->findChild<QAction *>("settings")->trigger();
        QVERIFY(isDone);
        QVERIFY(place.icon);
        QCOMPARE(keys.taken, key);
        const UiSettings wanted{.closeToTray = true, .globalKey = key};
        QCOMPARE(UiSettings::load(file()), wanted);

        // All off: the icon goes.
        QTimer::singleShot(0, this, [&] {
            auto *dialog = window->findChild<SettingsDialog *>();
            keepInTray(dialog, "Never");
            dialog->findChild<QKeySequenceEdit *>("globalKey")->clear();
            dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        window->showSettings();
        QTRY_VERIFY(!place.icon);
        QVERIFY(keys.taken.isEmpty());
        QVERIFY(QApplication::quitOnLastWindowClosed());
    }

    void checkForUpdatesSetting()
    {
        start(allOff);
        QVERIFY(window->checksForUpdates());
        QTimer::singleShot(0, this, [this] {
            auto *dialog = window->findChild<SettingsDialog *>();
            dialog->findChild<QCheckBox *>("checkForUpdates")->click();
            dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        window->showSettings();
        QVERIFY(!window->checksForUpdates());
        QVERIFY(!UiSettings::load(file()).checkForUpdates);
        QSignalSpy asked(window.get(), &MainWindow::checkForUpdatesRequested);
        window->findChild<QAction *>("checkForUpdates")->trigger();
        QCOMPARE(asked.count(), 1);
        QSignalSpy changelog(window.get(), &MainWindow::changelogRequested);
        window->findChild<QAction *>("changelog")->trigger();
        QCOMPARE(changelog.count(), 1);
    }

    void startAtSignInSetting()
    {
        // Without an Autostart (a test copy), the switch is disabled.
        start(allOff);
        bool isDisabled = false;
        QTimer::singleShot(0, this, [&] {
            auto *dialog = window->findChild<SettingsDialog *>();
            auto *box = dialog->findChild<QCheckBox *>("startAtSignIn");
            isDisabled = box && !box->isEnabled() && !box->isChecked();
            dialog->reject();
        });
        window->showSettings();
        QVERIFY(isDisabled);

        // With an Autostart, it reflects the system's state and changes it on OK.
        start(allOff, true);
        QTimer::singleShot(0, this, [&] {
            auto *dialog = window->findChild<SettingsDialog *>();
            auto *box = dialog->findChild<QCheckBox *>("startAtSignIn");
            QVERIFY(box->isEnabled() && !box->isChecked());
            box->click();
            dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        window->showSettings();
        QCOMPARE(autostart.state, Autostart::State::On);
        QCOMPARE(autostart.changes, 1);

        // Failure keeps the dialog open and reverts the other changes.
        autostart.error = QStringLiteral("denied");
        bool stayedOpen = false;
        QTimer::singleShot(0, this, [&] {
            auto *dialog = window->findChild<SettingsDialog *>();
            auto *box = dialog->findChild<QCheckBox *>("startAtSignIn");
            auto *problem = dialog->findChild<QLabel *>("problem");
            QVERIFY(box->isChecked());
            keepInTray(dialog, "When it closes or is minimized");
            box->click();
            dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
            stayedOpen =
                dialog->isVisible() && problem->isVisible() && problem->text().contains("denied");
            dialog->reject();
        });
        window->showSettings();
        QVERIFY(stayedOpen);
        QTRY_VERIFY(!place.icon);
        QCOMPARE(autostart.state, Autostart::State::On);
    }

    void notificationSettings()
    {
        const AppPaths paths(folder->path());
        CollectorWatch watch(paths, TokenKind::Ui);
        testing::Shown shown;
        Notices notices(paths, watch, std::make_unique<testing::FakeNotifier>(shown), {},
                        Notices::Options());
        notices.start();
        start({}, false, &notices);
        const auto inSettings = [this](const std::function<void(SettingsDialog *)> &what) {
            bool isDone = false;
            QTimer::singleShot(0, this, [&] {
                auto *dialog = window->findChild<SettingsDialog *>();
                QVERIFY(dialog);
                what(dialog);
                dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
                isDone = !dialog->isVisible();
            });
            window->showSettings();
            return isDone;
        };
        QVERIFY(inSettings([](SettingsDialog *dialog) {
            auto *notify = dialog->findChild<QCheckBox *>("notify");
            auto *onlyInUse = dialog->findChild<QCheckBox *>("onlyInUse");
            QVERIFY(notify->isChecked() && onlyInUse->isChecked());
            notify->setChecked(false);
            QVERIFY(!onlyInUse->isEnabled());
            auto *questions = dialog->findChild<QComboBox *>("soundOfQuestions");
            auto *tryIt = dialog->findChild<QPushButton *>("soundOfQuestionsTry");
            QCOMPARE(questions->currentText(), "Default");
            QVERIFY(!questions->isEnabled() && !tryIt->isEnabled());
            notify->setChecked(true);
            onlyInUse->setChecked(false);
            questions->setCurrentIndex(2); // the first of the system's list
            tryIt->click();
            auto *others = dialog->findChild<QComboBox *>("soundOfOthers");
            QCOMPARE(others->currentText(), "None");
            others->setCurrentText("Default");
            dialog->findChild<QComboBox *>("soundOfFailures")->setCurrentText("None");
        }));
        QVERIFY(notices.isOn());
        const QString first = systemSounds().first().name;
        QCOMPARE(notices.sounds(),
                 (NoticeSounds{.questions = first, .failures = {}, .others = kDefaultSound}));
        QTRY_COMPARE(shown.titles(), QStringList{"An example"});
        {
            const QMutexLocker lock(&shown.mutex);
            QCOMPARE(shown.sounds, QStringList{first});
        }
        QCOMPARE(notices.machines(), QStringList());
        // Those that are chosen are offered, also with no session of theirs.
        QVERIFY(notices.setMachines({"laptop", "desk", "attic"}));
        QVERIFY(inSettings([](SettingsDialog *dialog) {
            const auto machines = dialog->findChildren<QCheckBox *>("machine");
            QCOMPARE(machines.size(), 3);
            for (QCheckBox *machine : machines)
                machine->setChecked(false);
            auto *ok = dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
            ok->click();
            QVERIFY(dialog->isVisible()); // none at all is no choice
            QVERIFY(dialog->findChild<QWidget *>("whichMachines")->isVisible());
            for (QCheckBox *machine : machines)
                machine->setChecked(machine->text() != "attic");
        }));
        QVERIFY(notices.isOn());
        QVERIFY(!notices.isOnlyInUse());
        QCOMPARE(notices.machines(), (QStringList{"desk", "laptop"}));

        // The same switch in the menu of the icon.
        QAction *inMenu = nullptr;
        for (QAction *action : place.icon->menu->actions()) {
            if (action->text().remove('&') == "Show notifications")
                inMenu = action;
        }
        QVERIFY(inMenu && inMenu->isChecked());
        inMenu->trigger();
        QVERIFY(!notices.isOn());
        QVERIFY(inSettings([](SettingsDialog *dialog) {
            QVERIFY(!dialog->findChild<QCheckBox *>("notify")->isChecked());
            dialog->findChild<QCheckBox *>("notify")->setChecked(true);
        }));
        QVERIFY(notices.isOn());
        QCOMPARE(notices.machines(), (QStringList{"desk", "laptop"}));

        shown.setting = Notifier::Setting::Off;
        QTRY_COMPARE(notices.system(), Notifier::Setting::Off);
        QVERIFY(inSettings([](const SettingsDialog *dialog) {
            QVERIFY(dialog->findChild<QLabel *>("offInSystem"));
        }));
        window.reset(); // before the notices
    }

    void withoutNotifications()
    {
        const AppPaths paths(folder->path());
        CollectorWatch watch(paths, TokenKind::Ui);
        Notices notices(paths, watch, nullptr, "a test", Notices::Options());
        start({}, false, &notices);
        QTimer::singleShot(0, this, [&] {
            auto *dialog = window->findChild<SettingsDialog *>();
            QVERIFY(!dialog->findChild<QCheckBox *>("notify")->isEnabled());
            QVERIFY(dialog->findChild<QLabel *>("whyNone")->text().contains("a test"));
            dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        window->showSettings();
        QVERIFY(notices.isOn()); // the switch was not the user's word
        window.reset();
    }

    void startsHiddenWhenTrayIsInUse()
    {
        // First detach a dashboard and save state.
        start({.closeToTray = true});
        const QString id = window->current();
        window->detach(id);
        window->save();

        // Starting with --hidden keeps the main and detached windows hidden.
        startHidden({.closeToTray = true});
        QVERIFY(place.icon);
        QVERIFY(!window->isVisible());
        QVERIFY(!detached());
        // Saving while still hidden keeps the detached dashboard in state.
        window->save();

        // Clicking the tray icon brings back both main and detached windows.
        emit place.icon->triggered();
        QVERIFY(window->isVisible());
        QVERIFY(detached() && detached()->isVisible());
        QCOMPARE(window->detached(), QStringList{id});
    }

    // The icon of the collector's app has the menu, and this one comes back when that goes.
    void inTheCollectorsIcon()
    {
        const AppPaths paths(folder->path());
        testing::FakeTrayPlace other;
        ProgramChannel channel(paths, App::Watcher,
                               [](const QJsonObject &, const ProgramChannel::Answer &) {});
        QVERIFY(channel.listen(nullptr));
        IconHost host(channel);
        Tray::Program program{.app = App::Watcher, .name = "Collector"};
        program.look = [] { return TrayView(); };
        program.openUi = [] {};
        program.host = &host;
        auto icon = std::make_unique<Tray>(program, other.place(), Tray::Timing());
        start({.closeToTray = true});
        QTRY_VERIFY(host.menu());
        QTRY_VERIFY(!place.icon);
        window->close();
        QVERIFY(!window->isVisible());
        const auto last = host.menu()->entries.last();
        QCOMPARE(last.text, QString("&Quit High Raven"));

        icon.reset();
        QTRY_VERIFY(place.icon);
        QVERIFY(!window->isVisible());
        emit place.icon->triggered();
        QVERIFY(window->isVisible());
    }

    // It went while the window was hidden, and there is no place for another.
    void theCollectorsIconGoesForGood()
    {
        const AppPaths paths(folder->path());
        ProgramChannel channel(paths, App::Watcher,
                               [](const QJsonObject &, const ProgramChannel::Answer &) {});
        QVERIFY(channel.listen(nullptr));
        auto host = std::make_unique<IconHost>(channel);
        host->setShown(true);
        Tray::Timing timing;
        timing.retry = std::chrono::milliseconds(2);
        timing.giveUp = std::chrono::milliseconds(6);
        start({.closeToTray = true}, false, nullptr, timing);
        QTRY_VERIFY(host->menu());
        QTRY_VERIFY(!place.icon);
        place.isThere = false;
        window->close();
        QVERIFY(!window->isVisible());
        host.reset();
        QTRY_VERIFY(window->isVisible());
    }

    void startsVisibleWithoutTrayOptions()
    {
        startHidden(allOff);
        QVERIFY(window->isVisible());
    }

    // Two settings that are one choice. One that config.json alone can make stays.
    void staysInTheTray()
    {
        UiSettings applied;
        const auto apply = [&applied](const UiSettings &settings, bool) {
            applied = settings;
            return QString();
        };
        SettingsDialog usual({.closeToTray = true}, {}, apply);
        QCOMPARE(usual.findChild<QComboBox *>("keepInTray")->count(), 3);
        keepInTray(&usual, "When it closes or is minimized");
        usual.okButton()->click();
        QVERIFY(applied.closeToTray && applied.minimizeToTray);
        SettingsDialog odd({.closeToTray = false, .minimizeToTray = true}, {}, apply);
        odd.okButton()->click();
        QVERIFY(!applied.closeToTray && applied.minimizeToTray);
    }

    // Only a program that shows pages has their settings.
    void settingsOfPages()
    {
        UiSettings applied;
        const auto apply = [&applied](const UiSettings &settings, bool) {
            applied = settings;
            return QString();
        };
        const UiSettings before{.pages = {.loaded = 3}, .animatesWork = false};
        SettingsDialog without(before, {}, apply);
        QVERIFY(!without.findChild<QSpinBox *>("pagesLoaded"));
        without.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        QCOMPARE(applied.pages, before.pages);
        QVERIFY(!applied.animatesWork);

        testing::RealPanels panels;
        panels.data.setShowsPages(true);
        SettingsDialog dialog(before, {.data = &panels.data}, apply);
        QCOMPARE(dialog.findChild<QSpinBox *>("pagesLoaded")->value(), 3);
        QCOMPARE(dialog.findChild<QSpinBox *>("unloadPagesAfter")->value(), 1);
        QVERIFY(!dialog.findChild<QCheckBox *>("animatesWork")->isChecked());
        dialog.findChild<QCheckBox *>("animatesWork")->click();
        dialog.findChild<QSpinBox *>("pagesLoaded")->setValue(8);
        dialog.findChild<QSpinBox *>("unloadPagesAfter")->setValue(0);
        dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        QCOMPARE(applied.pages.loaded, 8);
        QCOMPARE(applied.pages.unloadAfter.count(), 0);
        QVERIFY(applied.animatesWork);
    }

private:
    QString file() const { return folder->filePath("ui/config.json"); }

    void start(const UiSettings &settings, bool withAutostart = false, Notices *notices = nullptr,
               const Tray::Timing &timing = {})
    {
        window.reset();
        QVERIFY(settings.save(file()));
        window = std::make_unique<MainWindow>(AppPaths(folder->path()), *registry);
        window->useTray(place.place(), keys.hotkey(), nextKeys.hotkey(),
                        withAutostart ? std::make_unique<FakeAutostart>(autostart) : nullptr,
                        notices, timing);
        window->start();
        QVERIFY(testing::waitForWindowExposed(window.get()));
    }
    void startHidden(const UiSettings &settings)
    {
        window.reset();
        QVERIFY(settings.save(file()));
        window = std::make_unique<MainWindow>(AppPaths(folder->path()), *registry);
        window->useTray(place.place(), keys.hotkey(), nextKeys.hotkey(),
                        std::make_unique<FakeAutostart>(autostart));
        window->start(true);
    }
    static void keepInTray(const SettingsDialog *dialog, const QString &choice)
    {
        auto *box = dialog->findChild<QComboBox *>("keepInTray");
        QVERIFY(box->findText(choice) >= 0);
        box->setCurrentIndex(box->findText(choice));
    }
    static DetachedWindow *detached()
    {
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (auto *window = qobject_cast<DetachedWindow *>(widget))
                return window;
        }
        return nullptr;
    }

    std::unique_ptr<QTemporaryDir> folder;
    std::unique_ptr<mirante::PanelRegistry> registry;
    testing::FakeTrayPlace place;
    testing::FakeHotkeys keys;
    testing::FakeHotkeys nextKeys;
    FakeAutostartState autostart;
    std::unique_ptr<MainWindow> window;
};

QTEST_MAIN(HidingTest)
#include "tst_hiding.moc"
