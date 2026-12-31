#include "ui/dashboard/DashboardStore.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>

#include <algorithm>

namespace highraven
{

namespace
{

constexpr int writeDelayMs = 500;
constexpr std::size_t historySize = 100;
const QString suffix = QStringLiteral(".json");

// An ID becomes the name of a file, and may come from one that somebody wrote by hand.
bool isSafeId(const QString &id)
{
    static const QRegularExpression safe(QStringLiteral("\\A[A-Za-z0-9_-]{1,64}\\z"));
    return safe.match(id).hasMatch();
}

} // namespace

DashboardStore::DashboardStore(const QString &folder, const DashboardRules &rules,
                               FolderMaker &makeFolder, QObject *parent)
    : QObject(parent), m_folder(folder), m_rules(rules), m_makeFolder(makeFolder)
{
    m_write.setSingleShot(true);
    m_write.setInterval(writeDelayMs);
    connect(&m_write, &QTimer::timeout, this, &DashboardStore::flush);
}

DashboardStore::~DashboardStore()
{
    flush();
}

QString DashboardStore::fileOf(const QString &id) const
{
    return m_folder + QLatin1Char('/') + id + suffix;
}

void DashboardStore::load()
{
    const QDir folder(m_folder);
    for (const QString &name : folder.entryList({QLatin1Char('*') + suffix}, QDir::Files)) {
        const auto refuse = [&](const QString &why) {
            m_unreadable << QStringLiteral("%1: %2").arg(name, why);
        };
        QFile file(folder.filePath(name));
        if (!file.open(QIODevice::ReadOnly)) {
            refuse(file.errorString());
            continue;
        }
        QString error;
        std::optional<Dashboard> dashboard = dashboardFromJson(file.readAll(), m_rules, &error);
        if (!dashboard) {
            refuse(error);
            continue;
        }
        // The name of the file decides: a copy made by hand has the ID of the first one inside.
        const QString id = name.chopped(suffix.size());
        if (!isSafeId(id)) {
            refuse(tr("Its name cannot be used."));
            continue;
        }
        dashboard->id = id;
        m_dashboards.push_back(std::move(*dashboard));
    }
    std::ranges::stable_sort(m_dashboards, {}, &Dashboard::order);
}

Dashboard *DashboardStore::findForChange(const QString &id)
{
    const auto found = std::ranges::find(m_dashboards, id, &Dashboard::id);
    return found == m_dashboards.end() ? nullptr : &*found;
}

const Dashboard *DashboardStore::find(const QString &id) const
{
    return const_cast<DashboardStore *>(this)->findForChange(id);
}

const LayoutNode *DashboardStore::layout(const QString &id) const
{
    const Dashboard *dashboard = find(id);
    return dashboard ? &dashboard->layout : nullptr;
}

void DashboardStore::changed(const QString &id)
{
    m_dirty.insert(id);
    m_write.start();
}

void DashboardStore::renumber()
{
    for (std::size_t i = 0; i < m_dashboards.size(); ++i) {
        if (m_dashboards[i].order == int(i))
            continue;
        m_dashboards[i].order = int(i);
        changed(m_dashboards[i].id);
    }
}

QString DashboardStore::add(Dashboard dashboard)
{
    if (!isSafeId(dashboard.id) || find(dashboard.id) || QFile::exists(fileOf(dashboard.id)))
        dashboard.id = newId();
    dashboard.layout = layout::normalize(dashboard.layout);
    const QString id = dashboard.id;
    m_dashboards.push_back(std::move(dashboard));
    changed(id);
    renumber();
    emit added(id);
    return id;
}

QString DashboardStore::duplicate(const QString &id)
{
    const Dashboard *original = find(id);
    if (!original)
        return {};
    Dashboard copy = withNewIds(*original, m_rules);
    copy.name = freeName(copy.name);
    QStringList after; // the copy, and those that were behind the original
    for (auto it = m_dashboards.rbegin(); it->id != original->id; ++it)
        after.prepend(it->id);
    const QString made = add(std::move(copy));
    after.prepend(made);
    reorder(after);
    return made;
}

QString DashboardStore::freeName(const QString &name) const
{
    const auto isFree = [this](const QString &wanted) {
        return std::ranges::find(m_dashboards, wanted, &Dashboard::name) == m_dashboards.end();
    };
    if (isFree(name))
        return name;
    // After "Work 2" comes "Work 3", not "Work 2 2".
    static const QRegularExpression ending(QStringLiteral(" [0-9]{1,3}\\z"));
    const QString base = QString(name).remove(ending);
    for (int number = 2;; ++number) {
        const QString numbered = QStringLiteral("%1 %2").arg(base, QString::number(number));
        if (isFree(numbered))
            return numbered;
    }
}

void DashboardStore::remove(const QString &id)
{
    const auto found = std::ranges::find(m_dashboards, id, &Dashboard::id);
    if (found == m_dashboards.end())
        return;
    const QString gone = id; // id may be the one that goes
    m_dashboards.erase(found);
    m_history.erase(gone);
    m_dirty.remove(gone);
    QFile file(fileOf(gone));
    if (file.exists() && !file.remove())
        emit failed(tr("A dashboard could not be deleted: %1").arg(file.errorString()));
    renumber();
    emit removed(gone);
}

void DashboardStore::setDetails(const QString &id, const QString &name, const QString &color)
{
    Dashboard *dashboard = findForChange(id);
    if (!dashboard || (dashboard->name == name && dashboard->color == color))
        return;
    dashboard->name = name;
    dashboard->color = color;
    changed(id);
    emit detailsChanged(id);
}

void DashboardStore::setFilter(const QString &id, const QJsonObject &filter)
{
    Dashboard *dashboard = findForChange(id);
    if (!dashboard || dashboard->filter == filter)
        return;
    dashboard->filter = filter;
    changed(id);
    emit filterChanged(id);
}

void DashboardStore::reorder(const QStringList &ids)
{
    std::vector<std::size_t> places;
    std::vector<Dashboard> moved;
    for (const QString &id : ids) {
        const auto found = std::ranges::find(m_dashboards, id, &Dashboard::id);
        if (found == m_dashboards.end())
            continue;
        places.push_back(std::size_t(found - m_dashboards.begin()));
        moved.push_back(*found);
    }
    if (std::ranges::is_sorted(places))
        return;
    std::ranges::sort(places);
    for (std::size_t i = 0; i < places.size(); ++i)
        m_dashboards[places[i]] = std::move(moved[i]);
    renumber();
    emit orderChanged();
}

void DashboardStore::setLayout(const QString &id, const LayoutNode &tree)
{
    setLayouts({{id, tree}});
}

void DashboardStore::setLayouts(const std::vector<std::pair<QString, LayoutNode>> &trees)
{
    ++m_lastStep;
    QStringList ids;
    for (const auto &[id, tree] : trees) {
        Dashboard *dashboard = findForChange(id);
        if (!dashboard)
            continue;
        LayoutNode normal = layout::normalize(tree);
        if (!layout::sameLayout(dashboard->layout, normal)) {
            History &history = m_history[id];
            history.redo.clear();
            history.undo.push_back({dashboard->layout, m_lastStep});
            if (history.undo.size() > historySize)
                history.undo.erase(history.undo.begin());
        }
        dashboard->layout = std::move(normal);
        changed(id);
        ids << id;
    }
    // After all of them are stored: whoever listens may look at the other ones.
    for (const QString &id : std::as_const(ids))
        emit layoutChanged(id);
}

void DashboardStore::setPanel(const QString &dashboard, const Panel &panel)
{
    Dashboard *target = findForChange(dashboard);
    if (!target)
        return;
    bool isChanged = false;
    layout::forEachPanel(target->layout, [&](Panel &stored) {
        if (stored.id != panel.id)
            return;
        isChanged |= stored.title != panel.title || stored.color != panel.color ||
                     stored.hidesHeader != panel.hidesHeader ||
                     stored.background != panel.background || stored.settings != panel.settings;
        stored.title = panel.title;
        stored.color = panel.color;
        stored.hidesHeader = panel.hidesHeader;
        stored.background = panel.background;
        stored.settings = panel.settings;
    });
    if (!isChanged)
        return;
    changed(dashboard);
    emit layoutChanged(dashboard);
}

bool DashboardStore::canUndo(const QString &id) const
{
    const auto found = m_history.find(id);
    return found != m_history.end() && !found->second.undo.empty();
}

bool DashboardStore::canRedo(const QString &id) const
{
    const auto found = m_history.find(id);
    return found != m_history.end() && !found->second.redo.empty();
}

void DashboardStore::undo(const QString &id)
{
    if (canUndo(id))
        step(id, true);
}

void DashboardStore::redo(const QString &id)
{
    if (canRedo(id))
        step(id, false);
}

// Also steps the other dashboard that the same edit changed, when that was its last one too.
void DashboardStore::step(const QString &id, bool back)
{
    const History &history = m_history[id];
    const quint64 number = (back ? history.undo : history.redo).back().number;
    QStringList ids;
    for (Dashboard &dashboard : m_dashboards) {
        const auto found = m_history.find(dashboard.id);
        if (found == m_history.end())
            continue;
        const std::vector<Step> &steps = back ? found->second.undo : found->second.redo;
        if (steps.empty() || steps.back().number != number)
            continue;
        stepOne(dashboard, back);
        changed(dashboard.id);
        ids << dashboard.id;
    }
    for (const QString &changedId : std::as_const(ids))
        emit layoutChanged(changedId);
}

void DashboardStore::stepOne(Dashboard &dashboard, bool back)
{
    History &history = m_history[dashboard.id];
    std::vector<Step> &from = back ? history.undo : history.redo;
    std::vector<Step> &to = back ? history.redo : history.undo;
    Step step = std::move(from.back());
    from.pop_back();

    layout::forEachPanel(step.layout, [&dashboard](Panel &panel) {
        if (const Panel *now = layout::findPanel(dashboard.layout, panel.id))
            panel = *now;
    });
    std::swap(dashboard.layout, step.layout);
    to.push_back(std::move(step));
}

bool DashboardStore::flush()
{
    m_write.stop();
    if (m_dirty.isEmpty())
        return true;
    QString error;
    if (!m_makeFolder(m_folder, &error)) {
        emit failed(tr("The dashboards could not be saved: %1").arg(error));
        return false;
    }
    bool ok = true;
    const QSet<QString> dirty = m_dirty;
    for (const QString &id : dirty) {
        const Dashboard *dashboard = find(id);
        if (!dashboard) {
            m_dirty.remove(id);
            continue;
        }
        QSaveFile file(fileOf(id));
        const QByteArray json = QJsonDocument(dashboardToJson(*dashboard)).toJson();
        if (file.open(QIODevice::WriteOnly) && file.write(json) == json.size() && file.commit()) {
            m_dirty.remove(id);
            continue;
        }
        ok = false;
        emit failed(tr("The dashboard \"%1\" could not be saved: %2")
                        .arg(dashboard->name, file.errorString()));
    }
    return ok;
}

} // namespace highraven
