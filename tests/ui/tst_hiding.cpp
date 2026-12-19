#include "../platform_gui/FakeHotkey.h"
#include "../tray/FakeTrayPlace.h"
#include "FakePanels.h"
#include "ui/Banner.h"
#include "ui/MainWindow.h"
#include "ui/SettingsDialog.h"
#include "ui/UiSettings.h"
#include "ui/dashboard/DashboardStore.h"
#include "ui/dashboard/DetachedWindow.h"
#include "ui/panels/PanelRegistry.h"

#include <QAction>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTest>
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

} // namespace

// Hiding to the tray (docs/design.md).
class HidingTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        folder = std::make_unique<QTemporaryDir>();
        registry = std::make_unique<PanelRegistry>();
        for (const char *type : {"sessions", "activity", "hours"})
            registry->add(std::make_unique<FakePanelType>(type));
        place.isThere = true;
        keys.ofAnother = {};
    }

    void cleanup()
    {
        window.reset();
        registry.reset();
    }

    void offAtFirst()
    {
        start({});
        QVERIFY(!place.icon);
        QVERIFY(endsTheProgram([this] { window->close(); }));
        QVERIFY(!window->isVisible());
        start({});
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

    // The icon is there for something else, so closing still ends the program.
    void closingEndsItOtherwise()
    {
        start({.minimiseToTray = true});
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
        start({.closeToTray = true, .minimiseToTray = true, .globalKey = key});
        QVERIFY(QApplication::quitOnLastWindowClosed());
        window->hideApp();
        QCoreApplication::processEvents();
        QVERIFY(window->isVisible()); // in the taskbar
        QVERIFY(window->isMinimized());
        window->close();
        QVERIFY(!window->isVisible());
    }

    void minimising()
    {
        start({.minimiseToTray = true});
        window->detach(window->current());
        window->showMinimized();
        QTRY_VERIFY(!window->isVisible());
        QVERIFY(detached()->isVisible()); // it has a minimise button of its own
        window->showInFront();
        QVERIFY(window->isVisible());
        QVERIFY(!window->isMinimized());
    }

    void theKey()
    {
        start({.globalKey = key});
        QCOMPARE(keys.taken, key);
        QVERIFY(place.icon); // something to hide to
        window->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(window.get()));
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
        start({});
        keys.ofAnother = QKeySequence("Ctrl+Alt+K");
        bool isDone = false;
        QTimer::singleShot(0, this, [&] {
            auto *dialog = window->findChild<SettingsDialog *>();
            QVERIFY(dialog);
            auto *problem = dialog->findChild<QLabel *>("problem");
            auto *edit = dialog->findChild<QKeySequenceEdit *>("globalKey");
            auto *ok = dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
            dialog->findChild<QCheckBox *>("closeToTray")->click();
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
            dialog->findChild<QCheckBox *>("closeToTray")->click();
            dialog->findChild<QKeySequenceEdit *>("globalKey")->clear();
            dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        window->showSettings();
        QTRY_VERIFY(!place.icon);
        QVERIFY(keys.taken.isEmpty());
        QVERIFY(QApplication::quitOnLastWindowClosed());
    }

private:
    QString file() const { return folder->filePath("ui/config.json"); }

    void start(const UiSettings &settings)
    {
        window.reset();
        QVERIFY(settings.save(file()));
        window = std::make_unique<MainWindow>(AppPaths(folder->path()), *registry);
        window->useTray(place.place(), keys.hotkey());
        window->start();
        QVERIFY(QTest::qWaitForWindowExposed(window.get()));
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
    std::unique_ptr<PanelRegistry> registry;
    testing::FakeTrayPlace place;
    testing::FakeHotkeys keys;
    std::unique_ptr<MainWindow> window;
};

QTEST_MAIN(HidingTest)
#include "tst_hiding.moc"
