#include "dialogs/AppStyle.h"
#include "notices/Notices.h"
#include "platform/channel/AutostartCommand.h"
#include "platform/channel/SessionLink.h"
#include "platform/channel/StopProgram.h"
#include "platform/channel/UiChannel.h"
#include "platform/core/Autostart.h"
#include "platform/core/Console.h"
#include "platform/core/EcAppLog.h"
#include "platform/core/InstanceLock.h"
#include "platform/core/StartOptions.h"
#include "platform/core/StopSignals.h"
#include "platform/core/SystemChanges.h"
#include "platform/gui/Desktop.h"
#include "platform/gui/GlobalHotkey.h"
#include "platform/gui/GuiApplication.h"
#include "platform/gui/TrayIcon.h"
#include "platform/notify/Notifier.h"
#include "secure/Tls.h"
#include "ui/MainWindow.h"
#include "ui/SettledNotices.h"
#include "ui/UpdateNotifier.h"
#include "ui/data/CollectorData.h"
#include "ui/data/PairedChoice.h"
#include "ui/panels/DataPanelTypes.h"
#include "ui/panels/PanelRegistry.h"
#include "ui/rows/NoticePicture.h"
#include "ui/rows/NoticeStrip.h"
#include "ui/sessions/NextSession.h"
#include "ui/sessions/SessionCommands.h"
#include "ui/sessions/SessionWindows.h"
#include "ui/style/IconLibrary.h"
#ifdef HIGHRAVEN_WEB
#include "web/SessionPages.h"
#endif

#include <QApplication>
#include <QDeadlineTimer>
#include <QMessageBox>
#include <QMutex>
#include <QScreen>
#include <QTimer>

#include <memory>
#include <optional>
#include <utility>

using namespace highraven;

namespace
{

constexpr int answerMs = 1000;
constexpr int startMs = 10000;

int fail(const QString &message)
{
    printErrorLine(message);
    QMessageBox::critical(nullptr, QApplication::applicationDisplayName(), message);
    return 1;
}

// The looks of the pills, set in the main thread and read in the one that shows the notifications.
class SharedLooks
{
public:
    void set(const PillLooks &looks)
    {
        const QMutexLocker lock(&m_mutex);
        m_looks = looks;
    }
    PillLooks get() const
    {
        const QMutexLocker lock(&m_mutex);
        return m_looks;
    }

private:
    mutable QMutex m_mutex;
    PillLooks m_looks;
};

// Makes this the one UI of its user and data folder, or sends the one that runs `request`: then
// gives the exit code. Without a request (as with --hidden), a running one is left alone. The
// other one may be ending, or only starting, so both are tried for a while.
std::optional<int> takeThePlace(InstanceLock &lock, const AppPaths &paths,
                                const std::optional<QJsonObject> &request)
{
    const QDeadlineTimer deadline(startMs);
    do {
        switch (lock.take()) {
        case InstanceLock::Result::Taken:
            return std::nullopt;
        case InstanceLock::Result::Failed:
            return fail(lock.errorString());
        case InstanceLock::Result::AlreadyRunning:
            if (!request)
                return 0;
            break;
        }
        const auto answer = uichannel::send(paths, *request, answerMs);
        if (answer != uichannel::Answer::NoUi)
            return 0;
    } while (!deadline.hasExpired());
    return fail(QApplication::translate("main", "High Raven is already running, but it does not "
                                                "answer."));
}

} // namespace

int main(int argc, char *argv[])
{
    StartOptions options = StartOptions::parse(programArguments(argc, argv));
    // Windows starts it with a session's address when a notification is clicked.
    QString session;
    if (options.rest.size() == 1 && isSessionLink(options.rest.first())) {
        session = sessionOfLink(options.rest.first());
        options.rest.clear();
    }
    // Started at sign-in: stays in the tray when it is in use.
    const bool startHidden = options.rest == QStringList{QStringLiteral("--hidden")};
    if (startHidden)
        options.rest.clear();
    // For a setup that replaces the program.
    const bool isToQuit = options.rest == QStringList{QStringLiteral("quit")};
    if (isToQuit)
        options.rest.clear();
    QStringList autostartArguments;
    if (!options.rest.isEmpty() && options.rest.first() == QLatin1String("autostart"))
        autostartArguments = std::exchange(options.rest, {});
    if (const auto code = options.answer(QStringLiteral("highraven")))
        return *code;
    if (!autostartArguments.isEmpty()) {
        const QCoreApplication application(argc, argv);
        const AppPaths paths(options.dataFolder);
        const auto autostart = systemAutostart(paths, App::Ui);
        return runAutostartCommand(QStringLiteral("highraven"), paths, App::Ui, autostartArguments,
                                   autostart.get());
    }
    if (isToQuit) {
        const QCoreApplication application(argc, argv);
        QString error;
        if (stopUi(AppPaths(options.dataFolder), &error))
            return 0;
        printErrorLine(QStringLiteral("highraven: ") + error);
        return 1;
    }

#ifdef HIGHRAVEN_WEB
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts); // Qt WebEngine asks for it
#endif
    const QApplication application(argc, argv);
    const AppPaths paths(options.dataFolder);
    setUpGuiApplication(paths, App::Ui);
    QApplication::setStyle(new AppStyle);
    desktop::install();

    if (!useSystemTls())
        return fail(QApplication::translate("main", "This system has no TLS that Qt can use."));

    const std::optional<QJsonObject> request =
        startHidden
            ? std::nullopt
            : std::optional<QJsonObject>(
                  session.isEmpty() ? uichannel::request(uichannel::show)
                                    : uichannel::request(uichannel::openSession,
                                                         {{QStringLiteral("id"), session}}));
    InstanceLock lock(paths, App::Ui);
    if (const auto code = takeThePlace(lock, paths, request))
        return *code;

    EcAppLogScope ecAppLog;
    if (QString ecAppLogError;
        const auto settings = EcAppLogSettings::loadFile(paths.configFile(App::Ui), ecAppLogError))
        ecAppLog.start(*settings, QStringLiteral("highraven"), QStringLiteral("ui"));
    else
        qWarning("ecapplog: %s", qPrintable(ecAppLogError));

    PairedChoice choice(paths);
    // Before the event loop runs: on macOS a click on a notification can have started the program,
    // and is told at once.
    QString whyNone;
    auto notifier = systemNotifier(paths, &whyNone);
    const auto looks = std::make_shared<SharedLooks>(); // of the collector that the windows show
    if (notifier) {
        NoticeStrip::Look look;
        look.font = QApplication::font();
        look.scale = QApplication::primaryScreen()->devicePixelRatio();
        notifier->setPicture([folder = paths.cacheFolder(App::Ui) + QStringLiteral("/notices"),
                              look,
                              looks](const Notice &notice, Notifier::PictureShape shape) mutable {
            if (shape == Notifier::PictureShape::Square)
                return NoticePicture::write(folder, notice, looks->get());
            look.looks = looks->get();
            look.dark = desktop::systemIsDark();
            return NoticeStrip::write(folder, notice, look);
        });
    }
    Notices notices(paths, *choice.watch(), std::move(notifier), whyNone, Notices::Options());
    CollectorData data(choice);
    QObject::connect(&data, &CollectorData::looksChanged, &data, [&data, looks] {
        // First of all who listen, as they paint with them.
        iconlibrary::addImages(data.looks());
        looks->set(data.looks());
    });
    const SettledNotices settled(data, notices);
    SessionWindows sessions(data);
    PanelRegistry registry;
    addDataPanels(registry, {data, sessions});
    MainWindow window(paths, registry, &data);
    sessions.setAppActions(window.appActions());
#ifdef HIGHRAVEN_WEB
    const SessionPages pages(paths, data, window.pageTabs());
#endif

    const auto quit = [&window] {
        window.save();
        QApplication::exit(0);
    };
    sessions.setSelectInList([&window](const QString &id) { return window.selectSession(id); });
    const auto openSession = [&sessions](const QString &id) {
        // While the app is hidden, its window would have no menu bar and no icon in the Dock.
        desktop::setInDock(true);
        sessions.open(id);
    };
    QObject::connect(&notices, &Notices::clicked, &window, [&](const QString &id) {
        if (id.isEmpty())
            window.showInFront();
        else
            sessions.show(id);
    });
    NextSession next(data);
    QObject::connect(&window, &MainWindow::nextWanted, &window, [&] {
        const QString id = next.take();
        if (id.isEmpty())
            window.showInFront(); // none waits, which it shows
        else if (!SessionCommands::openAtMiddleClick(data, id, Qt::NoModifier))
            openSession(id);
    });
    UiChannelServer channel(paths, [&](const QString &action, const QJsonObject &message) {
        const QString id = message.value(QLatin1String("id")).toString();
        if (action == QLatin1String(uichannel::openSession) && !id.isEmpty()) {
            sessions.show(id);
            return true;
        }
        if (action == QLatin1String(uichannel::quit)) {
            // Once the answer is on its way.
            QTimer::singleShot(50, &window, quit);
            return true;
        }
        window.showInFront();
        return action == QLatin1String(uichannel::show);
    });
    if (!channel.listen())
        printErrorLine(channel.errorString()); // only a second start misses it

    const StopSignals signals_;
    QObject::connect(&signals_, &StopSignals::stopRequested, &window, quit);

    // Where the window is in sight, a click on the Dock icon changes nothing.
    desktop::whenReopened([&window] {
        if (!window.isVisible() || window.isMinimized())
            window.showInFront();
    });

    data.start();
    notices.start();
    window.useTray(systemTray(), std::make_unique<GlobalHotkey>(), std::make_unique<GlobalHotkey>(),
                   systemAutostart(paths, App::Ui), &notices);
    UpdateNotifier updates({.file = paths.dataFolder(App::Ui) + QStringLiteral("/updates.json"),
                            .isOn = [&window] { return window.checksForUpdates(); }},
                           &window);
    QObject::connect(&window, &MainWindow::checkForUpdatesRequested, &updates,
                     &UpdateNotifier::checkNow);
    QObject::connect(&window, &MainWindow::changelogRequested, &updates,
                     &UpdateNotifier::showChangelog);
    if (maySetUpSystem()) // a test never asks GitHub
        updates.start();
    window.start(startHidden);
    if (!session.isEmpty())
        sessions.show(session);
    return QApplication::exec();
}
