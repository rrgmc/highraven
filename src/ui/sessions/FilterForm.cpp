#include "ui/sessions/FilterForm.h"

#include "protocol/NoticeText.h"
#include "ui/data/CollectorData.h"
#include "ui/data/OldProjects.h"
#include "ui/data/Texts.h"
#include "ui/rows/FilterIcons.h"
#include "ui/rows/RowDrawing.h"
#include "ui/sessions/ValueChip.h"
#include "ui/style/FlowLayout.h"

#include <QComboBox>
#include <QLabel>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

QStringList valuesOf(const CollectorData &collector, QString Session::*member)
{
    QSet<QString> values;
    for (const SessionPointer &known : collector.sessions())
        values.insert(known->session.*member);
    QStringList sorted = values.values();
    std::ranges::sort(sorted, [](const QString &a, const QString &b) {
        return QString::localeAwareCompare(a, b) < 0;
    });
    return sorted;
}

} // namespace

FilterForm::FilterForm(const CollectorData &collector, const SessionFilter &filter, QWidget *parent)
    : FilterForm(collector, filter, nullptr, Part::All, parent)
{
}

FilterForm::FilterForm(const CollectorData &collector, const SessionFilter &filter, Part part,
                       QWidget *parent)
    : FilterForm(collector, filter, nullptr, part, parent)
{
}

FilterForm::FilterForm(const CollectorData &collector, const SessionFilter &filter,
                       SessionFilter::Field SessionFilter::*only, QWidget *parent)
    : FilterForm(collector, filter, only, Part::All, parent)
{
}

FilterForm::FilterForm(const CollectorData &collector, const SessionFilter &filter,
                       SessionFilter::Field SessionFilter::*only, Part part, QWidget *parent)
    : CardForm(parent), m_filter(filter), m_collector(collector), m_only(only), m_part(part)
{
    QList<Value> statuses;
    using Kind = SessionStatus::Kind;
    for (const Kind kind :
         {Kind::NeedsYou, Kind::Failed, Kind::Working, Kind::Background, Kind::Waiting,
          Kind::Finished, Kind::Idle, Kind::SetAside, Kind::Ended, Kind::Unknown}) {
        // The symbols are those of the rows.
        statuses.append({toText(kind), texts::status(kind), colorOf(kind),
                         kind == Kind::SetAside ? Symbol::Square : Symbol::Circle});
        if (kind == Kind::NeedsYou) { // and a part of it
            const QString approval = QString::fromLatin1(kNeedsApproval);
            statuses.append({approval, texts::statusValue(approval), colorOf(kind), Symbol::Lock});
        }
    }
    addField(tr("Status"), u"filterStatus"_s, statuses, &SessionFilter::status);
    addField(tr("Right now"), u"filterActive"_s,
             {{QString::fromLatin1(kActiveNow), texts::activeNow(), {}}}, &SessionFilter::active);

    addAttention(collector.attention());

    QList<Value> categories;
    for (const Category &category : collector.categories().categories)
        categories.append({category.name, category.name, QColor(category.color)});
    categories.append({QString(), texts::uncategorized(), {}});
    addField(tr("Category"), u"filterCategory"_s, categories, &SessionFilter::category);

    const auto add = [&](const QString &name, const QString &objectName, QString Session::*of,
                         SessionFilter::Field SessionFilter::*member, const QString &none) {
        QList<Value> values;
        QStringList known = valuesOf(collector, of);
        if (member == &SessionFilter::project) {
            const QSet<QString> old =
                oldProjects(collector.sessions(), collector.looks(), collector.asOf());
            const SessionFilter::Field &chosen = m_filter.*member;
            known.removeIf([&](const QString &value) {
                return old.contains(value) && !chosen.include.contains(value) &&
                       !chosen.exclude.contains(value);
            });
        }
        // On its own it is also for the panel with the computers, which has those without a session
        // too.
        if (m_only == &SessionFilter::machine) {
            for (const MachineLoad &load : collector.machineLoads()) {
                if (!known.contains(load.machine))
                    known.append(load.machine);
            }
        }
        for (const QString &value : known)
            values.append({value, value.isEmpty() ? none : value, {}});
        addField(name, objectName, values, member);
    };
    add(tr("Project"), u"filterProject"_s, &Session::project, &SessionFilter::project,
        tr("No project"));
    add(tr("Machine"), u"filterMachine"_s, &Session::machine, &SessionFilter::machine,
        tr("No machine"));
    add(tr("Account"), u"filterAccount"_s, &Session::account, &SessionFilter::account,
        tr("No account"));
    const QStringList agents = valuesOf(collector, &Session::agent);
    if (agents.size() > 1 || !filter.agent.isEmpty()) {
        QList<Value> values;
        for (const QString &agent : agents)
            values.append({agent, texts::agent(agent), {}});
        addField(tr("Agent"), u"filterAgent"_s, values, &SessionFilter::agent);
    }

    if (!m_only && m_part != Part::Place)
        addAge();
}

bool FilterForm::has(SessionFilter::Field SessionFilter::*member) const
{
    if (m_only)
        return member == m_only;
    const bool isStatus = member == &SessionFilter::status || member == &SessionFilter::active ||
                          member == &SessionFilter::attention || member == &SessionFilter::switches;
    return m_part == Part::All || isStatus == (m_part == Part::Status);
}

// What there is to choose is the collector's to say. Until it has, a field shows only while the
// filter has it.
void FilterForm::addAttention(const AttentionChoices &choices)
{
    QList<Value> levels;
    for (const AttentionChoice &level : choices.levels) {
        const QString id = level.isDefault ? QString() : level.id;
        levels.append({id, texts::level(choices, id), {}});
    }
    if (!levels.isEmpty() || !m_filter.attention.isEmpty()) {
        addField(tr("Attention"), u"filterAttention"_s, levels, &SessionFilter::attention,
                 [&choices](const QString &id) { return texts::level(choices, id); });
    }
    QList<Value> switches;
    for (const AttentionChoice &one : choices.switches)
        switches.append({one.id, texts::switchName(choices, one.id), {}});
    if (!switches.isEmpty() || !m_filter.switches.isEmpty()) {
        addField(tr("Marked as"), u"filterSwitches"_s, switches, &SessionFilter::switches,
                 [&choices](const QString &id) { return texts::switchName(choices, id); });
    }
}

void FilterForm::addAge()
{
    m_age = new QComboBox(this);
    m_age->setObjectName(u"filterAge"_s);
    QList<qint64> ages{0, 3600, 4 * 3600, 24 * 3600, 3 * 86400, 7 * 86400, 30 * 86400};
    const qint64 age = m_filter.maxAge.count();
    if (!ages.contains(age)) {
        ages.append(age);
        std::ranges::sort(ages);
    }
    for (const qint64 seconds : ages) {
        const QString text = texts::maxAge(std::chrono::seconds(seconds));
        m_age->addItem(text.left(1).toUpper() + text.mid(1), seconds);
    }
    m_age->setCurrentIndex(int(ages.indexOf(age)));
    m_age->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    connect(m_age, &QComboBox::currentIndexChanged, this, &FilterForm::changed);
    addRow(tr("Last active"), m_age);
}

void FilterForm::addField(const QString &name, const QString &objectName, QList<Value> values,
                          SessionFilter::Field SessionFilter::*member,
                          const std::function<QString(const QString &)> &nameOf)
{
    if (!has(member))
        return;
    // Categories are matched whatever their case.
    const auto isSame = [&](const QString &a, const QString &b) {
        return a.compare(b, member == &SessionFilter::category ? Qt::CaseInsensitive
                                                               : Qt::CaseSensitive) == 0;
    };
    const SessionFilter::Field &field = m_filter.*member;
    const qsizetype known = values.size();
    for (const QString &value : field.include + field.exclude) {
        if (std::ranges::none_of(values,
                                 [&](const Value &other) { return isSame(other.value, value); }))
            values.append({value, nameOf ? nameOf(value) : value, {}});
    }
    if (member == &SessionFilter::project) {
        for (Value &project : values) {
            if (project.value.isEmpty())
                continue;
            project.text = projectShortName(project.value);
            project.fullText = project.value;
        }
        // Those that no session has stay at the end.
        std::stable_sort(values.begin(), values.begin() + known,
                         [](const Value &a, const Value &b) {
                             return a.value.isEmpty() != b.value.isEmpty()
                                        ? a.value.isEmpty()
                                        : QString::localeAwareCompare(a.text, b.text) < 0;
                         });
    }
    auto *box = new QWidget(this);
    box->setObjectName(objectName);
    auto *flow = new FlowLayout(box, 6);
    Field made{member, {}};
    for (qsizetype i = 0; i < values.size(); ++i) {
        auto *chip = new ValueChip(values[i].value, values[i].text, box);
        const auto has = [&](const QStringList &list) {
            return std::ranges::any_of(
                list, [&](const QString &value) { return isSame(value, values[i].value); });
        };
        chip->setFullText(values[i].fullText);
        chip->setDot(values[i].dot, values[i].symbol);
        chip->setPillIcon(filtericons::faceOf(member, values[i].value, m_collector.looks(),
                                              m_collector.attention()));
        chip->setGone(i >= known);
        chip->setChoice(has(field.exclude)   ? ValueChip::Choice::Not
                        : has(field.include) ? ValueChip::Choice::Only
                                             : ValueChip::Choice::Any);
        connect(chip, &ValueChip::choiceChanged, this, &FilterForm::changed);
        flow->addWidget(chip);
        made.chips.append(chip);
    }
    if (values.isEmpty()) {
        auto *none = new QLabel(tr("none yet"), box);
        none->setForegroundRole(QPalette::PlaceholderText);
        flow->addWidget(none);
    }
    QSizePolicy policy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    policy.setHeightForWidth(true);
    box->setSizePolicy(policy);
    if (m_only)
        addRow(box);
    else
        addRow(name, box);
    m_fields.append(made);
}

SessionFilter FilterForm::filter() const
{
    SessionFilter filter = m_filter; // with the fields that are not offered
    writeTo(filter);
    return filter;
}

void FilterForm::offerArchived(ValueChip::Choice choice)
{
    const auto status = std::ranges::find(m_fields, &SessionFilter::status, &Field::member);
    if (status == m_fields.end())
        return;
    QWidget *box = status->chips.front()->parentWidget();
    m_archived = new ValueChip(u"archived"_s, texts::hiddenStatus(), box);
    m_archived->setDot(colorOf(SessionStatus::Kind::Ended));
    m_archived->setChoice(choice);
    connect(m_archived, &ValueChip::choiceChanged, this, &FilterForm::changed);
    box->layout()->addWidget(m_archived);
}

ValueChip::Choice FilterForm::archived() const
{
    return m_archived ? m_archived->choice() : ValueChip::Choice::Not;
}

bool FilterForm::isEmpty() const
{
    if (archived() == ValueChip::Choice::Only)
        return false;
    SessionFilter chosen;
    writeTo(chosen);
    return chosen.isEmpty();
}

void FilterForm::writeTo(SessionFilter &filter) const
{
    for (const Field &field : m_fields) {
        SessionFilter::Field chosen;
        for (const ValueChip *chip : field.chips) {
            if (chip->choice() == ValueChip::Choice::Only)
                chosen.include << chip->value();
            else if (chip->choice() == ValueChip::Choice::Not)
                chosen.exclude << chip->value();
        }
        filter.*field.member = chosen;
    }
    if (m_age)
        filter.maxAge = std::chrono::seconds(m_age->currentData().toLongLong());
}

void FilterForm::clear()
{
    for (const Field &field : std::as_const(m_fields)) {
        for (ValueChip *chip : field.chips)
            chip->setChoice(ValueChip::Choice::Any);
    }
    if (archived() == ValueChip::Choice::Only)
        m_archived->setChoice(ValueChip::Choice::Not);
    if (m_age)
        m_age->setCurrentIndex(0);
    emit changed();
}

} // namespace highraven
