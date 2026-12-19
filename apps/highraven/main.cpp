#include "platform/channel/UiChannel.h"
#include "platform/core/Console.h"
#include "platform/core/InstanceLock.h"
#include "platform/core/StartOptions.h"
#include "platform/core/StopSignals.h"
#include "platform/gui/Desktop.h"
#include "platform/gui/GuiApplication.h"
#include "secure/Tls.h"
#include "ui/MainWindow.h"
#include "ui/data/CollectorData.h"
#include "ui/data/PairedChoice.h"
#include "ui/panels/DataPanelTypes.h"
#include "ui/panels/PanelRegistry.h"
#include "ui/sessions/SessionWindows.h"
#include "ui/style/AppStyle.h"

#include <QApplication>
#include <QDeadlineTimer>
#include <QMessageBox>

#include <optional>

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

// Makes this the one UI of its user and data folder, or asks the one that runs to show its window:
// then gives the exit code. The other one may be ending, or only starting, so both are tried for a
// while.
std::optional<int> takeThePlace(InstanceLock &lock, const AppPaths &paths)
{
    const QDeadlineTimer deadline(startMs);
    do {
        switch (lock.take()) {
        case InstanceLock::Result::Taken:
            return std::nullopt;
        case InstanceLock::Result::Failed:
            return fail(lock.errorString());
        case InstanceLock::Result::AlreadyRunning:
            break;
        }
        const auto answer = uichannel::send(paths, uichannel::request(uichannel::show), answerMs);
        if (answer != uichannel::Answer::NoUi)
            return 0;
    } while (!deadline.hasExpired());
    return fail(QApplication::translate("main", "High Raven is already running, but it does not "
                                                "answer."));
}

} // namespace

int main(int argc, char *argv[])
{
    const StartOptions options = StartOptions::parse(programArguments(argc, argv));
    if (const auto code = options.answer(QStringLiteral("highraven")))
        return *code;

    const QApplication application(argc, argv);
    const AppPaths paths(options.dataFolder);
    setUpGuiApplication(paths, App::Ui);
    QApplication::setStyle(new AppStyle);
    desktop::install();

    if (!useSystemTls())
        return fail(QApplication::translate("main", "This system has no TLS that Qt can use."));

    InstanceLock lock(paths, App::Ui);
    if (const auto code = takeThePlace(lock, paths))
        return *code;

    PairedChoice choice(paths);
    CollectorData data(choice);
    SessionWindows sessions(data);
    PanelRegistry registry;
    addDataPanels(registry, {data, sessions});
    MainWindow window(paths, registry, &data);
    sessions.setAppActions(window.appActions());

    UiChannelServer channel(paths, [&](const QString &action, const QJsonObject &request) {
        const QString session = request.value(QLatin1String("id")).toString();
        if (action == QLatin1String(uichannel::openSession) && !session.isEmpty()) {
            sessions.open(session);
            return true;
        }
        window.showInFront();
        return action == QLatin1String(uichannel::show);
    });
    if (!channel.listen())
        printErrorLine(channel.errorString()); // only a second start misses it

    const StopSignals signals_;
    QObject::connect(&signals_, &StopSignals::stopRequested, &window, [&window] {
        window.save();
        QApplication::exit(0);
    });

    data.start();
    window.start();
    return QApplication::exec();
}
