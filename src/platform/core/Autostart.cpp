#include "platform/core/Autostart.h"

#include "platform/core/Programs.h"
#include "platform/core/SystemChanges.h"

namespace highraven
{

QString toText(Autostart::State state)
{
    switch (state) {
    case Autostart::State::On:
        return QStringLiteral("on");
    case Autostart::State::Other:
        return QStringLiteral("other");
    case Autostart::State::Refused:
        return QStringLiteral("refused");
    case Autostart::State::Off:
        break;
    }
    return QStringLiteral("off");
}

AutostartEntry autostartEntry(App app)
{
    switch (app) {
    case App::Ui:
        return {QStringLiteral("com.rangelreale.highraven"),
                QStringLiteral("High Raven"),
                programFile(QStringLiteral("highraven")),
                {QStringLiteral("--hidden")}};
    case App::Collector: // its own app of 0.4.0, which the app takes away at its first start
        return {QStringLiteral("com.rangelreale.highraven.collector"),
                QStringLiteral("High Raven Collector"),
                programFile(QStringLiteral("highraven-collector-tray"))};
    case App::Reporter:
        return {QStringLiteral("com.rangelreale.highraven.reporter"),
                QStringLiteral("High Raven Reporter"), trayProgram()};
    }
    return {};
}

std::unique_ptr<Autostart> systemAutostart(const AppPaths &paths, App app)
{
    return maySetUpSystem(paths) ? makeAutostart(autostartEntry(app)) : nullptr;
}

} // namespace highraven
