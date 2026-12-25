#include "ui/UiSettings.h"

#include "platform/core/PrivateFiles.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <algorithm>
#include <chrono>

namespace highraven
{

namespace
{

const QString CloseToTrayKey = QStringLiteral("closeToTray");
const QString MinimizeToTrayKey = QStringLiteral("minimiseToTray");
const QString GlobalKeyKey = QStringLiteral("globalKey");
const QString NextKeyKey = QStringLiteral("nextKey");
const QString StateAsCircleKey = QStringLiteral("stateAsCircle");
const QString StatusAsSquareKey = QStringLiteral("statusAsSquare");
const QString TitlesBelowKey = QStringLiteral("titlesBelow");
const QString DockKey = QStringLiteral("dock");
const QString CheckForUpdatesKey = QStringLiteral("checkForUpdates");
const QString ConfirmCloseTabKey = QStringLiteral("confirmCloseTab");
const QString PagesLoadedKey = QStringLiteral("pagesLoaded");
const QString UnloadPagesAfterKey = QStringLiteral("unloadPagesAfter"); // in minutes
const QString LinkTemplatesKey = QStringLiteral("linkTemplates");
const QString MiddleClickCustomKey = QStringLiteral("middleClickCustomLink");
const QString WindowColorKey = QStringLiteral("windowColor");
const QString GroupColorsKey = QStringLiteral("groupColours");

QJsonObject read(const QString &file)
{
    QFile input(file);
    return input.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(input.readAll()).object()
                                           : QJsonObject();
}

} // namespace

UiSettings UiSettings::load(const QString &file)
{
    const QJsonObject json = read(file);
    UiSettings settings;
    settings.closeToTray = json.value(CloseToTrayKey).toBool(settings.closeToTray);
    settings.minimizeToTray = json.value(MinimizeToTrayKey).toBool();
    settings.globalKey =
        QKeySequence::fromString(json.value(GlobalKeyKey).toString(), QKeySequence::PortableText);
    settings.nextKey =
        QKeySequence::fromString(json.value(NextKeyKey).toString(), QKeySequence::PortableText);
    settings.dock = DockCounts::fromJson(json.value(DockKey).toObject());
    settings.checkForUpdates = json.value(CheckForUpdatesKey).toBool(settings.checkForUpdates);
    settings.confirmCloseTab = json.value(ConfirmCloseTabKey).toBool(settings.confirmCloseTab);
    settings.pages.loaded = std::max(1, json.value(PagesLoadedKey).toInt(settings.pages.loaded));
    settings.pages.unloadAfter = std::chrono::minutes(std::max(
        0,
        json.value(UnloadPagesAfterKey)
            .toInt(int(duration_cast<std::chrono::minutes>(settings.pages.unloadAfter).count()))));
    settings.linkTemplates = LinkTemplates::fromJson(json.value(LinkTemplatesKey).toObject());
    settings.middleClickCustom =
        json.value(MiddleClickCustomKey).toBool(settings.middleClickCustom);
    settings.windowColor = QColor(json.value(WindowColorKey).toString());
    settings.groupColors = GroupColors::fromJson(json.value(GroupColorsKey).toObject());
    return settings;
}

SessionLook UiSettings::oldSessionLook(const QString &file)
{
    const QJsonObject json = read(file);
    SessionLook look;
    if (json.value(StateAsCircleKey).toBool())
        look.state = SessionLook::Mark::Symbol;
    if (json.value(StatusAsSquareKey).toBool())
        look.status = SessionLook::Mark::Symbol;
    if (json.value(TitlesBelowKey).toBool())
        look.title = SessionLook::Title::Below;
    return look;
}

bool UiSettings::save(const QString &file, QString *error) const
{
    if (!ensurePrivateFolder(QFileInfo(file).path(), error))
        return false;
    QJsonObject json = read(file);
    json.insert(CloseToTrayKey, closeToTray);
    json.insert(MinimizeToTrayKey, minimizeToTray);
    json.insert(GlobalKeyKey, globalKey.toString(QKeySequence::PortableText));
    json.insert(NextKeyKey, nextKey.toString(QKeySequence::PortableText));
    json.insert(DockKey, dock.toJson(json.value(DockKey).toObject()));
    json.insert(CheckForUpdatesKey, checkForUpdates);
    json.insert(ConfirmCloseTabKey, confirmCloseTab);
    json.insert(PagesLoadedKey, pages.loaded);
    json.insert(UnloadPagesAfterKey,
                int(duration_cast<std::chrono::minutes>(pages.unloadAfter).count()));
    json.insert(LinkTemplatesKey, linkTemplates.toJson());
    json.insert(MiddleClickCustomKey, middleClickCustom);
    json.insert(WindowColorKey, windowColor.isValid() ? windowColor.name() : QString());
    json.insert(GroupColorsKey, groupColors.toJson());
    const QByteArray data = QJsonDocument(json).toJson();
    QSaveFile output(file);
    if (output.open(QIODevice::WriteOnly) && output.write(data) == data.size() && output.commit())
        return true;
    if (error)
        *error = output.errorString();
    return false;
}

} // namespace highraven
