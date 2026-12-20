#include "reporter/TrackingPause.h"

#include "platform/core/AppPaths.h"
#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr auto kDisabled = "disabled"_L1;

QJsonObject settings(const AppPaths &paths)
{
    QFile file(paths.hookSettingsFile());
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object()
                                          : QJsonObject();
}

} // namespace

// The hook decides the same (hook/HookSettings.h).
bool isTrackingPaused(const AppPaths &paths)
{
    return settings(paths).value(kDisabled).toBool();
}

bool setTrackingPaused(const AppPaths &paths, bool paused, QString *error)
{
    if (paused == isTrackingPaused(paths))
        return true;
    QJsonObject json = settings(paths);
    json.insert(kDisabled, paused);
    return ensurePrivateFolder(paths.dataFolder(App::Reporter), error) &&
           writePrivateFile(paths.hookSettingsFile(),
                            QJsonDocument(json).toJson(QJsonDocument::Compact), error);
}

} // namespace highraven
