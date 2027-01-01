#include "ui/data/SessionListModel.h"

#include "protocol/NoticeText.h"
#include "ui/data/Texts.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMimeData>
#include <QUrl>

#include <algorithm>
#include <limits>
#include <map>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

const QString kMime = QStringLiteral("application/x-highraven-sessions");

// The order of the status groups: what needs me first, then what goes on without me. The kinds are
// in this order, and leave room after each for a group that is no status.
int rankOf(SessionStatus::Kind kind)
{
    return int(kind) * 2;
}

// By status, a session whose level keeps it out of the way is in a group of that level, after those
// that I set aside.
int statusRankOf(const Session &session)
{
    if (session.archived)
        return std::numeric_limits<int>::max(); // what I hid is last
    return session.isApart() ? rankOf(SessionStatus::Kind::SetAside) + 1
                             : rankOf(session.status.kind);
}

// Whether it counts among those that need input: not one that I set aside, or whose level leaves it
// out.
bool countsAsNeedingInput(const Session &session)
{
    return session.state == SessionState::NeedsInput && !session.isLeftOut();
}

// The parts of a list with what needs input first.
int needsInputPart(const Session &session)
{
    if (session.state == SessionState::Ended)
        return 5;
    if (session.isApart())
        return 4;
    // As a question that can wait.
    if (session.state == SessionState::NeedsInput && session.isLeftOut())
        return 2;
    return session.mayNeedInput()                      ? 1 // after what is certain
           : session.state == SessionState::NeedsInput ? 0
           : session.asksMeanwhile()                   ? 2
                                                       : 3;
}

// The part of the list that it is in, whatever the order.
int partOf(const Session &session, const SessionListSettings &settings)
{
    if (settings.heldLast && session.isPutOff())
        return 12; // after the ended ones
    const int part = settings.needsInputFirst ? 2 * needsInputPart(session) : 6;
    // Before all those that do not need input, also when it ended.
    const bool isRaised = settings.favoritesFirst && session.isFavorite() && !session.isApart();
    return isRaised ? std::min(part, 5) : part;
}

// Whether there is nothing left to do in it, for me or for the agent.
bool isFinished(SessionStatus::Kind kind)
{
    return kind == SessionStatus::Kind::Finished || kind == SessionStatus::Kind::Idle ||
           kind == SessionStatus::Kind::Ended;
}

class Order
{
public:
    Order(const SessionListSettings &settings, Time now) : m_settings(settings), m_now(now) {}

    bool operator()(const SessionPointer &left, const SessionPointer &right) const
    {
        const Session &a = left->session;
        const Session &b = right->session;
        const int partOfA = partOf(a, m_settings);
        const int partOfB = partOf(b, m_settings);
        if (partOfA != partOfB)
            return partOfA < partOfB;
        if (a.isApart() != b.isApart()) // after the others in any order
            return b.isApart();
        if (const int compared = compare(a, b))
            return compared < 0;
        if (a.lastEventAt != b.lastEventAt)
            return a.lastEventAt > b.lastEventAt;
        return a.id < b.id;
    }

private:
    // Below 0 when `a` goes first, and 0 when they are alike.
    int compare(const Session &a, const Session &b) const
    {
        if (canReverse(m_settings.order))
            return compareEitherWay(m_settings.order, m_settings.reversed, a, b);
        const int compared =
            m_settings.order == SessionOrder::Status ? compareStatus(a, b) : compareTimeLeft(a, b);
        return compared != 0 ? compared
                             : compareEitherWay(m_settings.thenBy, m_settings.thenReversed, a, b);
    }

    int compareStatus(const Session &a, const Session &b) const
    {
        if (a.archived != b.archived)
            return b.archived ? -1 : 1;
        if (m_settings.finished != FinishedPlace::ByStatus &&
            isFinished(a.status.kind) != isFinished(b.status.kind))
            return isFinished(a.status.kind) == (m_settings.finished == FinishedPlace::First) ? -1
                                                                                              : 1;
        if (a.status.kind != b.status.kind)
            return rankOf(a.status.kind) < rankOf(b.status.kind) ? -1 : 1;
        if (a.mayNeedInput() != b.mayNeedInput())
            return b.mayNeedInput() ? -1 : 1; // after what is certain
        return 0;
    }

    int compareTimeLeft(const Session &a, const Session &b) const
    {
        const auto leftOfA = finishOf(a);
        const auto leftOfB = finishOf(b);
        return leftOfA == leftOfB ? 0 : leftOfA < leftOfB ? -1 : 1;
    }

    // What ends, then what only begins after a wait that nobody knows the end of, then those that
    // show no time left. Each by that time, of a guess by its middle.
    std::pair<int, std::chrono::seconds> finishOf(const Session &session) const
    {
        const auto shown = session.shownLeft(m_now);
        if (!shown)
            return {2, {}};
        return {shown->leftAfter.isEmpty() ? 0 : 1,
                shown->leftFrom ? (*shown->leftFrom + *shown->left) / 2 : *shown->left};
    }

    static int compareEitherWay(SessionOrder order, bool reversed, const Session &a,
                                const Session &b)
    {
        if (reversed)
            return compareEitherWay(order, false, b, a);
        if (order == SessionOrder::Title)
            return a.title.compare(b.title, Qt::CaseInsensitive);
        const Time timeOfA = order == SessionOrder::Start ? a.startedAt : a.lastEventAt;
        const Time timeOfB = order == SessionOrder::Start ? b.startedAt : b.lastEventAt;
        return timeOfA == timeOfB ? 0 : timeOfA > timeOfB ? -1 : 1;
    }

    const SessionListSettings &m_settings;
    Time m_now; // of the order of what may finish soonest
};

struct Group {
    SessionRow header;
    int rank = 0; // at a level with an order of its own
    std::vector<SessionPointer> sessions;
};

class Builder
{
public:
    enum class Rows { All, Groups };

    Builder(const SessionListSettings &settings, const Categories &categories,
            const AttentionChoices &attention, const PillLooks &looks, Rows wanted = Rows::All)
        : m_settings(settings),
          m_attention(attention),
          m_looks(looks),
          m_areGroupsAlone(wanted == Rows::Groups),
          m_groupsCategory(settings.group.contains(GroupLevel::Category))
    {
        int rank = 0;
        for (const Category &category : categories.categories)
            m_categoryRanks.insert(category.id, rank++);
    }

    std::vector<SessionRow> rows;

    void add(const std::vector<SessionPointer> &sessions, qsizetype level, const QString &path,
             std::optional<qint64> category)
    {
        if (level == m_settings.group.size()) {
            if (m_areGroupsAlone)
                return;
            const SessionPointer latest = m_settings.marksLatest() ? latestOf(sessions) : nullptr;
            for (const SessionPointer &session : sessions) {
                rows.push_back(rowFor(session, int(level), category));
                rows.back().isLatest = session == latest;
            }
            return;
        }
        for (Group &group : groupsOf(sessions, m_settings.group.at(level), path)) {
            group.header.depth = int(level);
            if (group.header.level != GroupLevel::Category)
                group.header.category = category;
            rows.push_back(group.header);
            if (!group.header.isCollapsed)
                add(group.sessions, level + 1, group.header.path, group.header.category);
        }
    }

private:
    // Null for a single one, which needs no mark to be found.
    static SessionPointer latestOf(const std::vector<SessionPointer> &sessions)
    {
        if (sessions.size() < 2)
            return nullptr;
        return *std::ranges::max_element(
            sessions, {}, [](const SessionPointer &known) { return known->session.lastEventAt; });
    }

    SessionRow rowFor(const SessionPointer &known, int depth, std::optional<qint64> category) const
    {
        const Session &session = known->session;
        SessionRow row;
        row.key = session.id;
        row.depth = depth;
        row.session = known;
        for (const GroupLevel pill : kPillLevels) {
            SessionField field = fieldOf(session, pill);
            if (!field.text.isEmpty())
                row.fields.push_back(std::move(field));
        }
        row.showsCategory = !m_groupsCategory;
        row.category = category;
        return row;
    }

    std::vector<Group> groupsOf(const std::vector<SessionPointer> &sessions, GroupLevel level,
                                const QString &path) const
    {
        std::map<QString, Group> byValue;
        for (const SessionPointer &known : sessions) {
            const QString value = valueOf(level, known->session);
            const auto [it, isNew] = byValue.try_emplace(value);
            Group &group = it->second;
            if (isNew)
                describe(group, level, value, known->session, path);
            group.sessions.push_back(known);
            ++group.header.count;
            group.header.needsInput += countsAsNeedingInput(known->session) ? 1 : 0;
            group.header.surelyNeedsMe += known->session.surelyNeedsMe() ? 1 : 0;
            group.header.stuck += known->session.stuck && !known->session.isLeftOut() ? 1 : 0;
        }
        std::vector<Group> groups;
        groups.reserve(byValue.size());
        for (auto &[value, group] : byValue)
            groups.push_back(std::move(group));
        const bool hasOrder = level == GroupLevel::Category || level == GroupLevel::Status ||
                              level == GroupLevel::Attention;
        // A column or a tab stays in its place: one that moves sideways is lost from sight.
        const bool needsInputFirst =
            !m_areGroupsAlone && !m_settings.isColumn(level) && !m_settings.isTab(level);
        std::ranges::sort(groups, [hasOrder, needsInputFirst](const Group &a, const Group &b) {
            if (a.header.isPinned != b.header.isPinned)
                return a.header.isPinned;
            if (hasOrder) {
                if (a.rank != b.rank)
                    return a.rank < b.rank;
            } else {
                if (needsInputFirst && (a.header.needsInput > 0) != (b.header.needsInput > 0))
                    return a.header.needsInput > 0;
                if (a.header.value.isEmpty() != b.header.value.isEmpty())
                    return b.header.value.isEmpty();
            }
            const int compared = a.header.label.compare(b.header.label, Qt::CaseInsensitive);
            return compared != 0 ? compared < 0 : a.header.value < b.header.value;
        });
        return groups;
    }

    static QString valueOf(GroupLevel level, const Session &session)
    {
        switch (level) {
        case GroupLevel::Category:
            return session.category.name;
        case GroupLevel::Project:
            return session.project;
        case GroupLevel::Machine:
            return session.machine;
        case GroupLevel::Account:
            return session.account;
        case GroupLevel::Status:
            if (session.archived)
                return kHiddenStatus;
            // No status has a name like this.
            return session.isApart() ? "attention:"_L1 + session.attention->level
                                     : toText(session.status.kind);
        case GroupLevel::Attention:
            return session.attention ? session.attention->level : QString();
        case GroupLevel::Agent:
            break;
        }
        return session.agent;
    }

    void describe(Group &group, GroupLevel level, const QString &value, const Session &session,
                  const QString &path) const
    {
        constexpr int kLast = std::numeric_limits<int>::max();
        SessionRow &header = group.header;
        header.isGroup = true;
        header.level = level;
        header.value = value;
        header.label = value;
        switch (level) {
        case GroupLevel::Category:
            header.category = session.category.id;
            header.color = session.category.color;
            group.rank = session.category.id == 0
                             ? kLast
                             : m_categoryRanks.value(session.category.id, kLast - 1);
            if (value.isEmpty())
                header.label = texts::uncategorized();
            break;
        case GroupLevel::Status:
            if (session.archived)
                header.label = texts::hiddenStatus();
            else if (session.isApart())
                nameByLevel(header, session);
            else
                header.label = texts::status(session.status.kind);
            group.rank = statusRankOf(session);
            break;
        case GroupLevel::Attention: {
            nameByLevel(header, session);
            const qsizetype at = m_attention.indexOf(session.attention); // as in the menu
            group.rank = at < 0 ? kLast : int(at);
            break;
        }
        case GroupLevel::Agent:
            header.label = texts::agent(value);
            break;
        case GroupLevel::Project:
            header.label =
                value.isEmpty()
                    ? SessionListModel::tr("(no project)")
                    : m_looks.of(toText(level), value).headingFor(projectShortName(value));
            break;
        case GroupLevel::Machine:
            if (value.isEmpty())
                header.label = SessionListModel::tr("(no machine)");
            break;
        case GroupLevel::Account:
            if (value.isEmpty())
                header.label = SessionListModel::tr("(no account)");
            break;
        }
        // "project=example%2Fshop/machine=laptop"
        if (!path.isEmpty())
            header.path = path + "/"_L1;
        header.path += toText(level) + "="_L1 + QString::fromLatin1(QUrl::toPercentEncoding(value));
        header.key = "/"_L1 + header.path; // no session's ID begins like this
        // A tab is closed by going to another one. In the list the group is as it was.
        header.isCollapsed = !m_settings.isTab(level) && m_settings.collapsed.contains(header.path);
        header.isPinned = m_settings.pinned.contains(header.path);
    }

    void nameByLevel(SessionRow &header, const Session &session) const
    {
        header.label =
            texts::level(m_attention, session.attention ? session.attention->level : QString());
        const AttentionChoice *level = m_attention.levelOf(session.attention);
        header.icon = level ? level->icon : QString();
    }

    const SessionListSettings &m_settings;
    const AttentionChoices &m_attention;
    const PillLooks &m_looks;
    const bool m_areGroupsAlone;
    const bool m_groupsCategory;
    QHash<qint64, int> m_categoryRanks;
};

SessionLook::Field choiceOf(const SessionLook &look, GroupLevel level)
{
    switch (level) {
    case GroupLevel::Project:
        return look.project;
    case GroupLevel::Account:
        return look.account;
    case GroupLevel::Agent:
        return look.agent;
    case GroupLevel::Machine:
        return look.machine;
    case GroupLevel::Category:
    case GroupLevel::Status:
    case GroupLevel::Attention:
        break; // these have badges
    }
    return SessionLook::Field::Name;
}

} // namespace

bool isPillLevel(GroupLevel level)
{
    return std::ranges::find(kPillLevels, level) != kPillLevels.end();
}

SessionField fieldOf(const Session &session, GroupLevel level)
{
    switch (level) {
    case GroupLevel::Project:
        return {level, session.project};
    case GroupLevel::Account:
        return {level, session.account};
    case GroupLevel::Agent:
        return {level, session.agent, session.agentVersion};
    case GroupLevel::Machine:
        return {level, session.machine};
    case GroupLevel::Category:
    case GroupLevel::Status:
    case GroupLevel::Attention:
        break; // these have badges
    }
    return {level, {}};
}

namespace
{

// The sessions of a list, in no order.
struct Shown {
    std::vector<SessionPointer> sessions;
    int needsInputCount = 0;
};

Shown shownOf(const QHash<QString, SessionPointer> &sessions, const SessionListSettings &settings,
              const SessionSearch &search, Time now, const SessionFilter &outer)
{
    // Asked for alone, "Hidden" is one of the statuses that the filter wants.
    SessionFilter ofArchived = settings.filter;
    if (settings.onlyArchived)
        ofArchived.status.include.clear();
    const bool isArchivedOnly = settings.onlyArchived && settings.filter.status.include.isEmpty();
    const auto letsIn = [&](const Session &session) {
        if (session.archived)
            return settings.archived && ofArchived.matches(session, now);
        return !isArchivedOnly && settings.filter.matches(session, now);
    };
    Shown shown;
    shown.sessions.reserve(size_t(sessions.size()));
    for (const SessionPointer &known : sessions) {
        const Session &session = known->session;
        if (!letsIn(session) || !outer.matches(session, now) || !search.matches(session))
            continue;
        shown.sessions.push_back(known);
        shown.needsInputCount += countsAsNeedingInput(session) ? 1 : 0;
    }
    return shown;
}

} // namespace

SessionRows rowsOf(const QHash<QString, SessionPointer> &sessions, const Categories &categories,
                   const SessionListSettings &settings, const SessionSearch &search, Time now,
                   const SessionFilter &outer, const AttentionChoices &attention,
                   const PillLooks &looks)
{
    Shown shown = shownOf(sessions, settings, search, now, outer);
    std::ranges::sort(shown.sessions, Order(settings, now));
    Builder builder(settings, categories, attention, looks);
    builder.add(shown.sessions, 0, {}, std::nullopt);
    return {std::move(builder.rows), int(shown.sessions.size()), shown.needsInputCount};
}

SessionRows groupsOf(const QHash<QString, SessionPointer> &sessions, const Categories &categories,
                     const PanelFilter &filter, const QList<GroupLevel> &group,
                     const SessionSearch &search, Time now, const SessionFilter &outer,
                     const AttentionChoices &attention, const PillLooks &looks)
{
    SessionListSettings settings;
    settings.filter = filter.filter;
    settings.archived = filter.archived;
    settings.onlyArchived = filter.onlyArchived;
    settings.group = group;
    const Shown shown = shownOf(sessions, settings, search, now, outer);
    Builder builder(settings, categories, attention, looks, Builder::Rows::Groups);
    builder.add(shown.sessions, 0, {}, std::nullopt);
    return {std::move(builder.rows), int(shown.sessions.size()), shown.needsInputCount};
}

void takeFields(SessionRows &built, const SessionLook &look, const QList<GroupLevel> &group,
                const QList<Account> &accounts)
{
    using Field = SessionLook::Field;
    const bool hasSeveralAccounts = areSeveral(accounts);
    const auto isHidden = [&](const SessionField &field) {
        return choiceOf(look, field.level) == Field::Hidden || group.contains(field.level) ||
               (field.level == GroupLevel::Account && !hasSeveralAccounts);
    };
    using Place = SessionLook::ProjectPlace;
    for (SessionRow &row : built.rows) {
        const auto project =
            std::ranges::find(row.fields, GroupLevel::Project, &SessionField::level);
        // The picture shows also when the pill is hidden.
        if (look.projectPlace == Place::Picture && project != row.fields.end() &&
            !group.contains(GroupLevel::Project))
            row.projectAtTitle = *project;
        std::erase_if(row.fields, isHidden);
        for (SessionField &field : row.fields)
            field.isIcon = choiceOf(look, field.level) == Field::Icon;
        // It is the first one.
        if (look.projectPlace == Place::AfterTitle && !row.fields.empty() &&
            row.fields.front().level == GroupLevel::Project) {
            row.projectAtTitle = std::move(row.fields.front());
            row.fields.erase(row.fields.begin());
        }
    }
}

SessionListModel::SessionListModel(CollectorData &data, QObject *parent)
    : SessionRowModel(parent), m_data(data)
{
    connect(&data, &CollectorData::reloaded, this, &SessionListModel::refresh);
    connect(&data, &CollectorData::sessionsChanged, this, &SessionListModel::refresh);
    // Their order, and the names that the filter asks for.
    connect(&data, &CollectorData::categoriesChanged, this, &SessionListModel::refresh);
    connect(&data, &CollectorData::attentionChanged, this, &SessionListModel::refresh);
    connect(&data, &CollectorData::accountsChanged, this, &SessionListModel::refresh);
    connect(&data, &CollectorData::looksChanged, this, &SessionListModel::refresh);
    connect(&data, &CollectorData::searchChanged, this, &SessionListModel::refresh);
    connect(&data, &CollectorData::foldsBranchesChanged, this, &SessionListModel::refreshLook);
    connect(&data, &CollectorData::foldsSummariesChanged, this, &SessionListModel::refreshLook);
    connect(&data.layouts(), &SessionLayouts::changed, this, &SessionListModel::refreshLook);
    connect(&data, &CollectorData::clockTicked, this, [this] {
        if (settingsInUse().filter.goesByTime() || m_outerFilter.goesByTime() ||
            m_settings.order == SessionOrder::Finish)
            refresh();
    });
    takeLook();
    refresh();
}

void SessionListModel::setSettings(const SessionListSettings &settings)
{
    m_settings = settings;
    takeArchived();
    const bool isNew = takeLook();
    refresh();
    if (isNew)
        emit lookChanged();
}

void SessionListModel::refreshLook()
{
    if (!takeLook())
        return;
    refresh(); // the rows have the fields that show
    emit lookChanged();
}

bool SessionListModel::takeLook()
{
    const SessionLayoutSet &layouts = m_data.layouts().set();
    SessionLook look = layouts.used(m_settings.layout).look;
    if (m_data.foldsBranches())
        look.branches = SessionLook::Branches::Hidden;
    if (m_data.foldsSummaries())
        look.summary = false;
    if (look == m_look && layouts.rows() == m_rowsLook)
        return false;
    m_look = look;
    m_rowsLook = layouts.rows();
    return true;
}

SessionListSettings SessionListModel::settingsInUse() const
{
    SessionListSettings settings = m_settings;
    if (m_takenFilter) {
        settings.filter = m_takenFilter->filter;
        settings.archived = m_takenFilter->archived;
        settings.onlyArchived = m_takenFilter->onlyArchived;
    }
    return settings;
}

void SessionListModel::takeArchived()
{
    if (!(m_takenFilter ? m_takenFilter->archived : m_settings.archived))
        m_archived.reset();
    else if (!m_archived)
        m_archived = m_data.needArchived();
}

void SessionListModel::setTakenFilter(const std::optional<PanelFilter> &filter)
{
    if (filter == m_takenFilter)
        return;
    m_takenFilter = filter;
    takeArchived();
    refresh();
}

void SessionListModel::setOuterFilter(const SessionFilter &filter)
{
    if (filter == m_outerFilter)
        return;
    m_outerFilter = filter;
    refresh();
}

void SessionListModel::setCollapsed(const QString &path, bool isCollapsed)
{
    m_settings.setCollapsed(path, isCollapsed);
    refresh();
}

void SessionListModel::setAllCollapsed(bool areCollapsed)
{
    m_settings.collapsed.clear();
    if (areCollapsed) {
        // The inner ones too, so that opening one shows only its groups.
        for (const SessionRow &row : build()) {
            if (row.isGroup && !m_settings.isTab(row.level))
                m_settings.setCollapsed(row.path, true);
        }
    }
    refresh();
}

void SessionListModel::setPinned(const QString &path, bool isPinned)
{
    m_settings.setPinned(path, isPinned);
    refresh();
}

void SessionListModel::setActive(bool active)
{
    m_active = active;
    if (active && m_isOld)
        refresh();
}

void SessionListModel::setCounting(bool isCounting)
{
    m_isCounting = isCounting;
    if (isCounting && m_isOld)
        count();
}

// The rows stay old.
void SessionListModel::count()
{
    const Shown shown =
        shownOf(m_data.sessions(), settingsInUse(), m_data.search(), m_data.asOf(), m_outerFilter);
    const int sessionCount = int(shown.sessions.size());
    if (sessionCount == m_sessionCount && shown.needsInputCount == m_needsInputCount)
        return;
    m_sessionCount = sessionCount;
    m_needsInputCount = shown.needsInputCount;
    emit countsChanged();
}

void SessionListModel::refresh()
{
    m_isOld = !m_active;
    if (!m_active) {
        if (m_isCounting)
            count();
        return;
    }
    setRows(build());
    emit countsChanged();
}

bool SessionListModel::letsIn(const QString &session) const
{
    const SessionPointer known = m_data.find(session);
    return known && rowsOf({{session, known}}, m_data.categories(), settingsInUse(),
                           m_data.search(), m_data.asOf(), m_outerFilter)
                            .sessionCount > 0;
}

QString SessionListModel::keyShowing(const QString &session) const
{
    const SessionPointer known = m_data.find(session);
    if (!known)
        return {};
    // Alone in a list, the last row is its own, or the closed group that ends the list.
    const SessionRows alone = rowsOf({{session, known}}, m_data.categories(), settingsInUse(),
                                     m_data.search(), m_data.asOf(), m_outerFilter);
    return alone.rows.empty() ? QString() : alone.rows.back().key;
}

bool SessionListModel::expandTo(const QString &session)
{
    const SessionPointer known = m_data.find(session);
    if (!known)
        return false;
    // Alone in a list with nothing closed, all the groups there are its own.
    SessionListSettings settings = settingsInUse();
    settings.collapsed.clear();
    const SessionRows alone = rowsOf({{session, known}}, m_data.categories(), settings,
                                     m_data.search(), m_data.asOf(), m_outerFilter);
    bool hasChanged = false;
    for (const SessionRow &row : alone.rows) {
        if (row.isGroup && m_settings.collapsed.contains(row.path)) {
            m_settings.setCollapsed(row.path, false);
            hasChanged = true;
        }
    }
    refresh(); // also when nothing changed: the session can be newer than the rows
    return hasChanged;
}

std::vector<SessionRow> SessionListModel::build()
{
    m_attention = m_data.attention();
    SessionRows built =
        rowsOf(m_data.sessions(), m_data.categories(), settingsInUse(), m_data.search(),
               m_data.asOf(), m_outerFilter, m_attention, m_data.looks());
    takeFields(built, m_look, m_settings.group, m_data.accounts());
    if (m_settings.groupColoring == GroupColoring::Each) {
        for (const SessionRow &row : built.rows) {
            // The others have a color of their own already.
            if (row.isGroup && !row.value.isEmpty() && isPillLevel(row.level))
                m_data.giveGroupColor(row.level, row.value);
        }
    }
    m_sessionCount = built.sessionCount;
    m_needsInputCount = built.needsInputCount;
    return std::move(built.rows);
}

QVariant SessionRowModel::data(const QModelIndex &index, int role) const
{
    const SessionRow *row = at(index);
    if (!row)
        return {};
    switch (role) {
    case Qt::DisplayRole: // for finding one by typing its first letters
        return row->isGroup ? row->label : row->session->session.title;
    case Qt::AccessibleTextRole: {
        if (row->isGroup)
            return row->count == 1
                       ? tr("%1, 1 session").arg(row->fullLabel())
                       : tr("%1, %2 sessions").arg(row->fullLabel(), QString::number(row->count));
        const Session &session = row->session->session;
        QStringList said{session.title, texts::status(session)};
        if (session.isRenamed)
            said << texts::renamed(session);
        if (session.isUnseen())
            said << texts::unseen(); // the badge "New"
        if (session.attention)
            said << texts::attention(m_attention, *session.attention, currentTime());
        for (const QString &id : session.switches)
            said << texts::switchName(m_attention, id);
        return said.join(u", "_s);
    }
    default:
        return {};
    }
}

Qt::ItemFlags SessionListModel::flags(const QModelIndex &index) const
{
    const SessionRow *row = at(index);
    if (!row)
        return Qt::NoItemFlags;
    Qt::ItemFlags flags = Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemNeverHasChildren;
    if (!row->isGroup)
        flags |= Qt::ItemIsDragEnabled;
    if (row->category)
        flags |= Qt::ItemIsDropEnabled;
    return flags;
}

QStringList SessionListModel::mimeTypes() const
{
    return {kMime};
}

QMimeData *SessionListModel::mimeData(const QModelIndexList &indexes) const
{
    QJsonArray ids;
    for (const QModelIndex &index : indexes) {
        if (const SessionRow *row = at(index); row && !row->isGroup)
            ids.append(row->key);
    }
    if (ids.isEmpty())
        return nullptr;
    const QJsonObject json{{"pid"_L1, QCoreApplication::applicationPid()}, {"sessions"_L1, ids}};
    auto *mime = new QMimeData;
    mime->setData(kMime, QJsonDocument(json).toJson(QJsonDocument::Compact));
    return mime;
}

QStringList SessionListModel::draggedSessions(const QMimeData *mime)
{
    const QJsonObject json = QJsonDocument::fromJson(mime->data(kMime)).object();
    if (json.value("pid"_L1).toInteger() != QCoreApplication::applicationPid())
        return {};
    QStringList ids;
    const QJsonArray sessions = json.value("sessions"_L1).toArray();
    for (const auto &id : sessions)
        ids << id.toString();
    return ids;
}

bool SessionListModel::hasCategoryGroups() const
{
    return settings().group.contains(GroupLevel::Category);
}

std::optional<qint64> SessionListModel::categoryToDrop(int row, const QModelIndex &parent) const
{
    // On a row, or between two of them: then the group is that of the one above.
    const SessionRow *target = parent.isValid() ? at(parent) : at(row - 1);
    return target ? target->category : std::nullopt;
}

bool SessionListModel::canDropMimeData(const QMimeData *mime, Qt::DropAction action, int row,
                                       int /*column*/, const QModelIndex &parent) const
{
    if (action != Qt::MoveAction || !mime->hasFormat(kMime))
        return false;
    const auto category = categoryToDrop(row, parent);
    return category && std::ranges::any_of(draggedSessions(mime), [&](const QString &id) {
               const SessionPointer known = m_data.find(id);
               return known && known->session.category.id != *category;
           });
}

bool SessionListModel::dropMimeData(const QMimeData *mime, Qt::DropAction action, int row,
                                    int column, const QModelIndex &parent)
{
    if (!canDropMimeData(mime, action, row, column, parent))
        return false;
    const qint64 category = *categoryToDrop(row, parent);
    const QStringList ids = draggedSessions(mime);
    for (const QString &id : ids) {
        const SessionPointer known = m_data.find(id);
        if (known && known->session.category.id != category)
            m_data.setCategory(id, category);
    }
    return true;
}

} // namespace highraven
