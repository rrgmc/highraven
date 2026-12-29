#include "ui/dashboard/UiState.h"

#include "platform/core/PrivateFiles.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>

namespace highraven
{

namespace
{

constexpr int version = 1;

const QString VersionKey = QStringLiteral("version");
const QString OpenKey = QStringLiteral("open");
const QString DetachedKey = QStringLiteral("detached");
const QString CurrentKey = QStringLiteral("current");
const QString ToolbarKey = QStringLiteral("toolbar");
const QString FoldsBranchesKey = QStringLiteral("foldsBranches");
const QString FoldsSummariesKey = QStringLiteral("foldsSummaries");
const QString HidesTitleBarsKey = QStringLiteral("hidesTitleBars");
const QString ShowsHiddenTitleBarsKey = QStringLiteral("showsHiddenTitleBars");
const QString OnTopKey = QStringLiteral("onTop");
const QString WindowsKey = QStringLiteral("windows");
const QString LastKey = QStringLiteral("last"); // the setup a window was saved for last
const QString SetupsKey = QStringLiteral("setups");
const QString RectKey = QStringLiteral("rect");
const QString MaximizedKey = QStringLiteral("maximised");

QStringList strings(const QJsonValue &value)
{
    QStringList result;
    const QJsonArray array = value.toArray();
    for (const QJsonValue &entry : array) {
        if (const QString text = entry.toString(); !text.isEmpty() && !result.contains(text))
            result << text;
    }
    return result;
}

} // namespace

UiState::UiState(const QString &file) : m_file(file) {}

bool UiState::load()
{
    QFile file(m_file);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    if (!document.isObject())
        return false;
    QJsonObject json = document.object();
    open = strings(json.take(OpenKey));
    detached = strings(json.take(DetachedKey));
    current = json.take(CurrentKey).toString();
    toolbar = json.take(ToolbarKey).toBool(true);
    foldsBranches = json.take(FoldsBranchesKey).toBool();
    foldsSummaries = json.take(FoldsSummariesKey).toBool();
    hidesTitleBars = json.take(HidesTitleBarsKey).toBool();
    showsHiddenTitleBars = json.take(ShowsHiddenTitleBarsKey).toBool(true);
    onTop = strings(json.take(OnTopKey));
    m_windows = json.take(WindowsKey).toObject();
    json.remove(VersionKey);
    m_extra = json;
    return true;
}

bool UiState::save(QString *error) const
{
    if (!ensurePrivateFolder(QFileInfo(m_file).path(), error))
        return false;
    QJsonObject json = m_extra;
    json.insert(VersionKey, version);
    json.insert(OpenKey, QJsonArray::fromStringList(open));
    json.insert(DetachedKey, QJsonArray::fromStringList(detached));
    json.insert(CurrentKey, current);
    json.insert(ToolbarKey, toolbar);
    json.insert(FoldsBranchesKey, foldsBranches);
    json.insert(FoldsSummariesKey, foldsSummaries);
    json.insert(HidesTitleBarsKey, hidesTitleBars);
    json.insert(ShowsHiddenTitleBarsKey, showsHiddenTitleBars);
    json.insert(OnTopKey, QJsonArray::fromStringList(onTop));
    json.insert(WindowsKey, m_windows);
    const QByteArray data = QJsonDocument(json).toJson();
    QSaveFile file(m_file);
    if (file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit())
        return true;
    if (error)
        *error = file.errorString();
    return false;
}

std::optional<WindowPlace> UiState::place(const QString &window, const QString &setup) const
{
    const QJsonObject saved = m_windows.value(window).toObject();
    const QJsonObject setups = saved.value(SetupsKey).toObject();
    QJsonObject entry = setups.value(setup).toObject();
    if (entry.isEmpty())
        entry = setups.value(saved.value(LastKey).toString()).toObject();
    const QJsonArray rect = entry.value(RectKey).toArray();
    if (rect.size() != 4)
        return std::nullopt;
    const QRect geometry(rect[0].toInt(), rect[1].toInt(), rect[2].toInt(), rect[3].toInt());
    if (!geometry.isValid())
        return std::nullopt;
    return WindowPlace{geometry, entry.value(MaximizedKey).toBool()};
}

void UiState::setPlace(const QString &window, const QString &setup, const WindowPlace &place)
{
    const QRect &r = place.geometry;
    QJsonObject saved = m_windows.value(window).toObject();
    QJsonObject setups = saved.value(SetupsKey).toObject();
    setups.insert(setup, QJsonObject{{RectKey, QJsonArray{r.x(), r.y(), r.width(), r.height()}},
                                     {MaximizedKey, place.maximized}});
    saved.insert(SetupsKey, setups);
    saved.insert(LastKey, setup);
    m_windows.insert(window, saved);
}

void UiState::forget(const QString &window)
{
    m_windows.remove(window);
    onTop.removeAll(window);
}

} // namespace highraven
