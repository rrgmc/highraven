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
    const bool collector = app == App::Collector;
    return {collector ? QStringLiteral("com.rangelreale.highraven.collector")
                      : QStringLiteral("com.rangelreale.highraven.reporter"),
            collector ? QStringLiteral("High Raven Collector")
                      : QStringLiteral("High Raven Reporter"),
            trayProgram(app)};
}

std::unique_ptr<Autostart> systemAutostart(const AppPaths &paths, App app)
{
    return maySetUpSystem(paths) ? makeAutostart(autostartEntry(app)) : nullptr;
}

} // namespace highraven
