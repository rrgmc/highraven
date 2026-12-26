#include "ui/data/SessionLayouts.h"

#include "platform/core/PrivateFiles.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUuid>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kVersion = 1;
constexpr qsizetype kLongestName = 80;

QString cleanName(const QString &name)
{
    return name.simplified().left(kLongestName).trimmed();
}

// Without the number that freeName() gives.
QString baseOf(const QString &name)
{
    static const QRegularExpression ending(QStringLiteral(" [0-9]{1,3}\\z"));
    return QString(name).remove(ending);
}

// Much in few lines: a session with many branches takes three.
SessionLook compactLook()
{
    SessionLook look;
    look.state = SessionLook::Mark::Symbol;
    look.status = SessionLook::Mark::Symbol;
    look.progress = SessionLook::Progress::Count;
    look.summary = false;
    look.repositories = SessionLook::Repositories::AtMost;
    look.mostRepositories = 2;
    look.checks = SessionLook::Checks::UnlessPassed;
    look.context = SessionLook::Context::Number;
    return look;
}

// What matters now: a title, and one quiet line under it. A pull request with a problem is told by
// the status, whose name stays in words.
SessionLook calmLook()
{
    SessionLook look;
    look.state = SessionLook::Mark::Symbol;
    look.project = SessionLook::Field::UnlessGrouped;
    look.account = look.agent = look.machine = SessionLook::Field::Hidden;
    look.progress = SessionLook::Progress::Hidden;
    look.repositories = SessionLook::Repositories::Hidden;
    look.pulls = SessionLook::Pulls::Hidden;
    look.context = SessionLook::Context::From80;
    look.spacing = SessionLook::Spacing::Medium;
    look.highlightsLatest = false;
    return look;
}

// The branches and their checks, those with a problem first.
SessionLook pullRequestsLook()
{
    SessionLook look;
    look.state = SessionLook::Mark::Symbol;
    look.project = SessionLook::Field::UnlessGrouped;
    look.account = look.agent = look.machine = SessionLook::Field::Hidden;
    look.progress = SessionLook::Progress::Hidden;
    look.summary = false;
    look.repositories = SessionLook::Repositories::AtMost;
    look.mostRepositories = 5;
    look.context = SessionLook::Context::Hidden;
    look.highlightsLatest = false;
    return look;
}

struct BuiltIn {
    QLatin1StringView id;
    const char *name;
    SessionLook look;
};

const std::vector<BuiltIn> &builtIn()
{
    static const std::vector<BuiltIn> all{
        {SessionLayoutSet::kFull, QT_TR_NOOP("Full"), {}},
        {SessionLayoutSet::kCompact, QT_TR_NOOP("Compact"), compactLook()},
        {SessionLayoutSet::kCalm, QT_TR_NOOP("Calm"), calmLook()},
        {SessionLayoutSet::kPullRequests, QT_TR_NOOP("Pull requests"), pullRequestsLook()},
    };
    return all;
}

// Null for a layout that is not built in.
const BuiltIn *builtInWith(const QString &id)
{
    const auto found =
        std::ranges::find_if(builtIn(), [&id](const BuiltIn &one) { return one.id == id; });
    return found == builtIn().end() ? nullptr : &*found;
}

QString newLayoutId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

} // namespace

QJsonObject SessionLayout::choices() const
{
    return look.toJson(stored.value("choices"_L1).toObject());
}

bool SessionLayout::isChanged() const
{
    const BuiltIn *original = isBuiltIn ? builtInWith(id) : nullptr;
    return original && choices() != original->look.toJson();
}

SessionLayout SessionLayout::fromJson(const QJsonObject &json)
{
    SessionLayout layout;
    layout.id = json.value("id"_L1).toString();
    layout.name = cleanName(json.value("name"_L1).toString());
    if (layout.name.isEmpty())
        layout.name = SessionLayouts::tr("Layout");
    layout.look = SessionLook::fromJson(json.value("choices"_L1).toObject());
    layout.stored = json;
    return layout;
}

QJsonObject SessionLayout::toJson() const
{
    QJsonObject json = stored;
    json.insert("id"_L1, id);
    json.insert("name"_L1, name);
    json.insert("choices"_L1, choices());
    return json;
}

SessionLayoutSet::SessionLayoutSet()
{
    for (const BuiltIn &one : builtIn())
        m_layouts.push_back({one.id, SessionLayouts::tr(one.name), one.look, true, {}});
}

const SessionLayout *SessionLayoutSet::find(const QString &id) const
{
    const auto found = std::ranges::find(m_layouts, id, &SessionLayout::id);
    return found == m_layouts.end() ? nullptr : &*found;
}

SessionLayout *SessionLayoutSet::findForChange(const QString &id)
{
    const auto found = std::ranges::find(m_layouts, id, &SessionLayout::id);
    return found == m_layouts.end() ? nullptr : &*found;
}

const SessionLayout &SessionLayoutSet::standard() const
{
    const SessionLayout *chosen = find(m_default);
    return chosen ? *chosen : m_layouts.front();
}

const SessionLayout &SessionLayoutSet::used(const QString &id) const
{
    const SessionLayout *chosen = find(id);
    return chosen ? *chosen : standard();
}

QString SessionLayoutSet::freeName(const QString &name, const QString &id) const
{
    const auto isFree = [&](const QString &wanted) {
        return std::ranges::none_of(m_layouts, [&](const SessionLayout &layout) {
            return layout.name == wanted && layout.id != id;
        });
    };
    if (isFree(name))
        return name;
    // After "Work 2" comes "Work 3", not "Work 2 2".
    const QString base = baseOf(name);
    for (int number = 2;; ++number) {
        const QString numbered = u"%1 %2"_s.arg(base, QString::number(number));
        if (isFree(numbered))
            return numbered;
    }
}

QString SessionLayoutSet::insert(SessionLayout layout)
{
    layout.name = freeName(layout.name, {});
    m_layouts.push_back(std::move(layout));
    return m_layouts.back().id;
}

QString SessionLayoutSet::add(const QString &name, const SessionLook &look)
{
    const QString clean = cleanName(name);
    return insert(
        {newLayoutId(), clean.isEmpty() ? SessionLayouts::tr("Layout") : clean, look, false, {}});
}

QString SessionLayoutSet::duplicate(const QString &id)
{
    const SessionLayout *original = find(id);
    if (!original)
        return {};
    SessionLayout copy = *original;
    copy.id = newLayoutId();
    copy.isBuiltIn = false;
    return insert(std::move(copy));
}

void SessionLayoutSet::rename(const QString &id, const QString &name)
{
    SessionLayout *layout = findForChange(id);
    const QString clean = cleanName(name);
    if (!layout || layout->isBuiltIn || clean.isEmpty() || clean == layout->name)
        return;
    layout->name = freeName(clean, id);
}

void SessionLayoutSet::setLook(const QString &id, const SessionLook &look)
{
    if (SessionLayout *layout = findForChange(id))
        layout->look = look;
}

void SessionLayoutSet::reset(const QString &id)
{
    SessionLayout *layout = findForChange(id);
    const BuiltIn *original = builtInWith(id);
    if (!layout || !original)
        return;
    layout->look = original->look;
    layout->stored = {};
}

void SessionLayoutSet::remove(const QString &id)
{
    if (const SessionLayout *layout = find(id); !layout || layout->isBuiltIn)
        return;
    const QString gone = id; // id may be the one that goes
    std::erase_if(m_layouts, [&gone](const SessionLayout &layout) { return layout.id == gone; });
    if (m_default == gone)
        m_default = kFull;
}

void SessionLayoutSet::setDefault(const QString &id)
{
    if (find(id))
        m_default = id;
}

QString SessionLayoutSet::withLook(const SessionLook &look, const QString &name)
{
    const QJsonObject choices = look.toJson();
    for (const SessionLayout &layout : m_layouts) {
        if (layout.choices() == choices)
            return layout.id;
    }
    return add(name, look);
}

QString SessionLayoutSet::take(const QJsonObject &exported)
{
    SessionLayout given = SessionLayout::fromJson(exported);
    if (given.id.isEmpty())
        return {};
    const QJsonObject choices = given.choices();
    // The ID of one that is built into a newer version stays free for that.
    const bool isBuiltInThere = given.stored.take("built_in"_L1).toBool();
    const bool isAsItCame = isBuiltInThere && !given.stored.take("changed"_L1).toBool();
    const SessionLayout *here = find(given.id);
    if (here &&
        (here->choices() == choices || (isAsItCame && here->isBuiltIn && !here->isChanged())))
        return here->id;
    // It can have got a number when it was added before.
    for (const SessionLayout &layout : m_layouts) {
        if (baseOf(layout.name) == baseOf(given.name) && layout.choices() == choices)
            return layout.id;
    }
    if (here || isBuiltInThere)
        given.id = newLayoutId();
    return insert(std::move(given));
}

QJsonObject SessionLayoutSet::toExport(const SessionLayout &layout)
{
    QJsonObject json = layout.toJson();
    if (layout.isBuiltIn)
        json.insert("built_in"_L1, true);
    if (layout.isChanged())
        json.insert("changed"_L1, true);
    return json;
}

SessionLayoutSet SessionLayoutSet::fromJson(const QJsonObject &json)
{
    SessionLayoutSet set;
    set.m_stored = json;
    set.m_default = json.value("default"_L1).toString(kFull);
    const QJsonArray layouts = json.value("layouts"_L1).toArray();
    for (const auto &value : layouts) {
        SessionLayout layout = SessionLayout::fromJson(value.toObject());
        if (SessionLayout *known = set.findForChange(layout.id)) {
            // A built-in one that was changed. The first counts, as with the others.
            if (known->isBuiltIn && known->stored.isEmpty()) {
                known->look = layout.look;
                known->stored = layout.stored;
            }
        } else if (!layout.id.isEmpty()) {
            // One that was made before a built-in one had that name.
            layout.name = set.freeName(layout.name, {});
            set.m_layouts.push_back(std::move(layout));
        }
    }
    return set;
}

QJsonObject SessionLayoutSet::toJson() const
{
    QJsonObject json = m_stored;
    json.insert("version"_L1, kVersion);
    json.insert("default"_L1, m_default);
    QJsonArray layouts;
    for (const SessionLayout &layout : m_layouts) {
        // The other built-in ones look as the version has them.
        if (!layout.isBuiltIn || layout.isChanged())
            layouts.append(layout.toJson());
    }
    json.insert("layouts"_L1, layouts);
    return json;
}

QString SessionLayouts::load(const QString &file)
{
    m_file = file;
    m_unusable.clear();
    m_set = {};
    m_isConverted = false;
    QFile input(file);
    QJsonParseError error;
    if (!input.exists()) {
        // The first start.
    } else if (!input.open(QIODevice::ReadOnly)) {
        m_unusable = input.errorString();
    } else if (const QJsonDocument document = QJsonDocument::fromJson(input.readAll(), &error);
               error.error != QJsonParseError::NoError) {
        m_unusable = error.errorString();
    } else if (document.object().value("version"_L1).toInt(kVersion) > kVersion) {
        m_unusable = tr("A newer version of High Raven made it.");
    } else {
        m_set = SessionLayoutSet::fromJson(document.object());
        m_isConverted = document.object().value("converted"_L1).toBool();
    }
    emit changed();
    return m_unusable;
}

bool SessionLayouts::change(const SessionLayoutSet &set)
{
    if (set == m_set)
        return true;
    m_set = set;
    const bool isSaved = save();
    emit changed();
    return isSaved;
}

void SessionLayouts::setConverted()
{
    m_isConverted = true;
    save();
}

bool SessionLayouts::save()
{
    if (m_file.isEmpty())
        return true;
    const auto fail = [this](const QString &why) {
        emit failed(tr("The session layouts could not be saved: %1").arg(why));
        return false;
    };
    if (!m_unusable.isEmpty())
        return fail(tr("their file cannot be read, and is left as it is (%1)").arg(m_unusable));
    QString error;
    if (!ensurePrivateFolder(QFileInfo(m_file).path(), &error))
        return fail(error);
    QJsonObject json = m_set.toJson();
    json.insert("converted"_L1, m_isConverted);
    const QByteArray data = QJsonDocument(json).toJson();
    QSaveFile output(m_file);
    if (output.open(QIODevice::WriteOnly) && output.write(data) == data.size() && output.commit())
        return true;
    return fail(output.errorString());
}

} // namespace highraven
