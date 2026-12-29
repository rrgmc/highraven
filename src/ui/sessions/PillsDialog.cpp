#include "ui/sessions/PillsDialog.h"

#include "dialogs/DialogParts.h"
#include "ui/data/CollectorChoice.h"
#include "ui/data/OldProjects.h"
#include "ui/rows/FieldPills.h"
#include "ui/rows/RowDelegate.h"
#include "ui/sessions/PillLookEditor.h"

#include <QDialogButtonBox>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPointer>
#include <QPushButton>
#include <QSet>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <algorithm>
#include <iterator>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// Sessions change all the time, and seldom what they belong to.
constexpr auto kRefresh = 500ms;

constexpr int kLevelRole = Qt::UserRole; // none for a heading
constexpr int kValueRole = Qt::UserRole + 1;
constexpr int kChangedRole = Qt::UserRole + 2;
constexpr int kOldRole = Qt::UserRole + 3;

QString headingOf(GroupLevel level)
{
    switch (level) {
    case GroupLevel::Agent:
        return PillsDialog::tr("Agents");
    case GroupLevel::Machine:
        return PillsDialog::tr("Machines");
    case GroupLevel::Account:
        return PillsDialog::tr("Accounts");
    default:
        return PillsDialog::tr("Projects");
    }
}

QString nameOf(const SessionField &field)
{
    return FieldPills::faceOf(field, {}).text; // as with no look
}

// With its account, which tells two projects of the same name apart.
QString fullName(const SessionField &field)
{
    return field.level == GroupLevel::Project ? field.text : nameOf(field);
}

std::optional<SessionField> fieldAt(const QModelIndex &index)
{
    const QVariant level = index.data(kLevelRole);
    if (!level.isValid())
        return std::nullopt;
    return SessionField{GroupLevel(level.toInt()), index.data(kValueRole).toString()};
}

QString collectorOf(CollectorData &data)
{
    const auto current = data.choice().current();
    return current ? current->id : QString();
}

// The name, and the pill at the right. Their tooltips have the full name.
class PillRows : public RowDelegate
{
public:
    PillRows(const PillLooks &looks, QObject *parent) : RowDelegate(parent), m_looks(looks) {}

    int heightOf(const QModelIndex & /*index*/, int /*viewWidth*/,
                 const RowStyle &style) const override
    {
        return style.lineHeight() + 2 * kPadding;
    }

    RowDrawing arrange(const QModelIndex &index, int width, int viewWidth,
                       const RowStyle &style) const override
    {
        RowDrawing drawing;
        drawing.height = heightOf(index, viewWidth, style);
        RowLine line(drawing, style, kLeft, width - kLeft, kPadding, style.lineHeight());
        const auto field = fieldAt(index);
        const QString text = index.data().toString();
        if (!field) {
            drawing.isHeading = true;
            line.text(text, Look::Strong);
            return drawing;
        }
        const int column = width * 2 / 5;
        const QString name = fullName(*field);
        if (RowPart *pill = line.pillInColumn(FieldPills::faceOf(*field, m_looks), column))
            pill->toolTip = name;
        const bool isChanged = index.data(kChangedRole).toBool();
        const QString changed = isChanged ? PillsDialog::tr("changed") : QString();
        const int kept = isChanged ? line.textWidth(changed, Look::SmallDim) + RowLine::kGap : 0;
        line.reserve(kept);
        line.skip(kIndent);
        if (RowPart *part = line.text(text, Look::Plain))
            part->toolTip = name;
        line.reserve(-kept);
        line.text(changed, Look::SmallDim);
        return drawing;
    }

private:
    static constexpr int kPadding = 4;
    static constexpr int kLeft = 10;
    static constexpr int kIndent = 8;

    const PillLooks &m_looks;
};

} // namespace

PillsDialog::PillsDialog(CollectorData &collector, std::vector<SessionField> first, QWidget *parent)
    : QDialog(parent),
      m_data(collector),
      m_first(std::move(first)),
      m_collector(collectorOf(collector)),
      m_archived(collector.needArchived())
{
    setObjectName(u"pillsDialog"_s);
    setWindowTitle(tr("Customize Pills"));
    auto *intro = dialogs::makeText(
        this, u"intro"_s,
        tr("How the pills look in the lists of sessions, on every computer. Their "
           "tooltips always have the full name."));
    m_search = new QLineEdit(this);
    m_search->setObjectName(u"search"_s);
    m_search->setPlaceholderText(tr("Search by name"));
    m_search->setClearButtonEnabled(true);
    m_list = new QListWidget(this);
    m_list->setObjectName(u"pills"_s);
    m_list->setAccessibleName(tr("Pills"));
    m_list->setItemDelegate(new PillRows(m_shown, m_list));
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setResizeMode(QListView::Adjust);
    m_none = dialogs::makeText(this, u"none"_s);
    m_editor = new PillLookEditor(this);
    m_copied = dialogs::makeText(this, u"copied"_s);
    m_copied->hide();
    m_problem = dialogs::makeText(this, u"problem"_s);
    m_problem->hide();
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_ok = buttons->button(QDialogButtonBox::Ok);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(intro);
    layout->addWidget(m_search);
    layout->addWidget(m_list, 1);
    layout->addWidget(m_none);
    layout->addWidget(m_editor);
    layout->addWidget(m_copied);
    layout->addWidget(m_problem);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &PillsDialog::save);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_search, &QLineEdit::textChanged, this, &PillsDialog::filter);
    connect(m_list, &QListWidget::currentItemChanged, this, &PillsDialog::showCurrent);
    connect(m_editor, &PillLookEditor::changed, this, &PillsDialog::change);
    m_refresh.setSingleShot(true);
    m_refresh.setInterval(kRefresh);
    connect(&m_refresh, &QTimer::timeout, this, &PillsDialog::fill);
    connect(&collector, &CollectorData::sessionsChanged, this, [this] {
        if (!m_refresh.isActive())
            m_refresh.start();
    });
    connect(&collector, &CollectorData::reloaded, this, [this] {
        if (collectorOf(m_data) != m_collector)
            startOver();
        fill();
    });
    connect(&collector, &CollectorData::looksChanged, this, [this] {
        showLooks();
        fill();
    });
    connect(&collector, &CollectorData::stateChanged, this, &PillsDialog::update);
    connect(&collector, &CollectorData::copiedFromChanged, this, &PillsDialog::update);

    showLooks();
    fill();
    if (!m_first.empty())
        select(m_first.front());
    resize(560, 560);
    dialogs::fit(this);
}

PillsDialog::Key PillsDialog::keyOf(const SessionField &field)
{
    return {toText(field.level), field.text};
}

std::vector<PillsDialog::Row> PillsDialog::rows() const
{
    QMap<QString, QSet<QString>> known; // the names of each level
    for (const SessionPointer &session : m_data.sessions()) {
        for (const SessionField &field : FieldPills::fieldsOf(session->session))
            known[toText(field.level)].insert(field.text);
    }
    // Also of what no session has any more, so that its look can be taken away.
    for (const ChosenLook &chosen : m_data.looks().all())
        known[chosen.field].insert(chosen.value);
    for (auto it = m_drafts.cbegin(); it != m_drafts.cend(); ++it)
        known[it.key().first].insert(it.key().second);

    QSet<QString> old = oldProjects(m_data.sessions(), m_data.looks(), m_data.asOf());
    for (const SessionField &field : m_first) {
        if (field.level == GroupLevel::Project)
            old.remove(field.text);
    }

    std::vector<Row> rows;
    if (m_first.size() > 1) {
        rows.push_back({tr("This Session"), {}});
        for (const SessionField &field : m_first) {
            known[toText(field.level)].remove(field.text);
            //: The kind of a pill and its name, such as "Machine: laptop"
            rows.push_back({tr("%1: %2").arg(highraven::nameOf(field.level), nameOf(field)),
                            SessionField{field.level, field.text}});
        }
    } else if (!m_first.empty()) {
        known[toText(m_first.front().level)].insert(m_first.front().text);
    }
    for (const GroupLevel level : kPillLevels) {
        std::vector<Row> found;
        for (const QString &value : std::as_const(known[toText(level)])) {
            const SessionField field{level, value};
            const bool isOld = level == GroupLevel::Project && old.contains(value);
            found.push_back({nameOf(field), field, isOld});
        }
        if (found.empty())
            continue;
        std::ranges::sort(found, [](const Row &left, const Row &right) {
            const int order = left.text.compare(right.text, Qt::CaseInsensitive);
            return order != 0 ? order < 0 : left.field->text < right.field->text;
        });
        rows.push_back({headingOf(level), {}});
        std::ranges::move(found, std::back_inserter(rows));
    }
    return rows;
}

void PillsDialog::fill()
{
    std::vector<Row> now = rows();
    if (now != m_rows) {
        const auto current = fieldAt(m_list->currentIndex());
        m_rows = std::move(now);
        {
            const QSignalBlocker quiet(m_list);
            m_list->clear();
            for (const Row &row : m_rows) {
                auto *item = new QListWidgetItem(row.text, m_list);
                if (row.field) {
                    item->setData(kLevelRole, int(row.field->level));
                    item->setData(kValueRole, row.field->text);
                    item->setData(kOldRole, row.isOld);
                    item->setData(Qt::AccessibleTextRole, fullName(*row.field));
                } else {
                    item->setFlags(Qt::NoItemFlags);
                }
            }
        }
        m_search->setPlaceholderText(std::ranges::any_of(m_rows, &Row::isOld)
                                         ? tr("Search by name, also in old projects")
                                         : tr("Search by name"));
        showLooks();
        if (current)
            select(*current);
    }
    filter();
}

void PillsDialog::filter()
{
    const QString wanted = m_search->text().trimmed();
    QListWidgetItem *heading = nullptr;
    QListWidgetItem *best = nullptr;
    for (int row = 0; row < m_list->count(); ++row) {
        QListWidgetItem *item = m_list->item(row);
        const auto field = fieldAt(m_list->indexFromItem(item));
        if (!field) {
            heading = item;
            heading->setHidden(true); // until it has something
            continue;
        }
        // One that was found and changed stays when the search goes.
        const bool isLeftOut =
            wanted.isEmpty() && item->data(kOldRole).toBool() && !m_drafts.contains(keyOf(*field));
        const bool isFound = !isLeftOut && fullName(*field).contains(wanted, Qt::CaseInsensitive);
        item->setHidden(!isFound);
        if (!isFound)
            continue;
        heading->setHidden(false);
        if (!best)
            best = item;
    }
    // Never one that nobody sees.
    const QListWidgetItem *current = m_list->currentItem();
    if (!current || current->isHidden())
        m_list->setCurrentItem(best);
    m_none->setText(best             ? QString()
                    : m_rows.empty() ? tr("There are no sessions yet.")
                                     : tr("No name matches."));
    m_none->setVisible(!best);
    showCurrent();
}

void PillsDialog::select(const SessionField &field)
{
    for (int row = 0; row < m_list->count(); ++row) {
        const auto one = fieldAt(m_list->model()->index(row, 0));
        if (one && keyOf(*one) == keyOf(field)) {
            m_list->setCurrentRow(row);
            m_list->scrollToItem(m_list->item(row));
            return;
        }
    }
}

// Only now it is known how much of the list shows.
void PillsDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    layout()->activate();
    m_list->scrollToTop();
    if (QListWidgetItem *current = m_list->currentItem())
        m_list->scrollToItem(current);
}

// After a change of the collector's looks or of the drafts.
void PillsDialog::showLooks()
{
    m_shown = m_data.looks();
    m_drafts.removeIf([this](const auto &draft) {
        return m_data.looks().of(draft.key().first, draft.key().second) == draft.value();
    });
    for (auto it = m_drafts.cbegin(); it != m_drafts.cend(); ++it)
        m_shown.set(it.key().first, it.key().second, *it);
    for (int row = 0; row < m_list->count(); ++row) {
        if (const auto field = fieldAt(m_list->model()->index(row, 0)))
            m_list->item(row)->setData(kChangedRole, m_drafts.contains(keyOf(*field)));
    }
    m_list->viewport()->update();
}

void PillsDialog::showCurrent()
{
    const auto field = fieldAt(m_list->currentIndex());
    const PillLook look = field ? m_shown.of(toText(field->level), field->text) : PillLook();
    // What is being written stays as it is.
    if (m_editor->look() != look || !field)
        m_editor->setLook(look);
    m_editor->setFolder(field ? folderOf(*field) : QString());
    update();
}

QString PillsDialog::folderOf(const SessionField &field) const
{
    const QString machine = m_data.choice().machine();
    if (field.level != GroupLevel::Project || machine.isEmpty())
        return {};
    // The shortest one: others are folders in it, or worktrees.
    QString shortest;
    for (const SessionPointer &known : m_data.sessions()) {
        const Session &session = known->session;
        if (session.project == field.text && session.machine == machine && !session.cwd.isEmpty() &&
            (shortest.isEmpty() || session.cwd.size() < shortest.size()) &&
            QFileInfo(session.cwd).isDir())
            shortest = session.cwd;
    }
    return shortest;
}

void PillsDialog::update()
{
    const bool canChange = m_data.hasLooks() && m_data.canChangeSettings() && m_waiting == 0;
    m_editor->setEnabled(canChange && fieldAt(m_list->currentIndex()));
    m_ok->setEnabled(m_waiting == 0 && (canChange || m_drafts.isEmpty()));
    if (m_copied->text() != m_data.whyCopied()) {
        m_copied->setText(m_data.whyCopied());
        m_copied->setVisible(m_data.isCopy());
        dialogs::fit(this);
    }
}

void PillsDialog::change()
{
    const auto field = fieldAt(m_list->currentIndex());
    if (!field)
        return;
    say({});
    m_drafts.insert(keyOf(*field), m_editor->look());
    showLooks(); // without it, when it is as before
    update();
}

void PillsDialog::save()
{
    if (m_waiting > 0)
        return;
    if (m_drafts.isEmpty()) {
        accept();
        return;
    }
    say({});
    m_failed.clear();
    m_waiting = int(m_drafts.size());
    ++m_round;
    update();
    const QMap<Key, PillLook> drafts = m_drafts;
    for (auto it = drafts.cbegin(); it != drafts.cend(); ++it) {
        m_data.setLook({it.key().first, it.key().second, *it},
                       [self = QPointer(this), key = it.key(),
                        round = m_round](const CollectorClient::Answer &answer) {
                           if (self && self->m_round == round)
                               self->saved(key, answer.error);
                       });
    }
}

void PillsDialog::saved(const Key &key, const QString &error)
{
    if (!error.isEmpty())
        m_failed.append({key, error});
    if (--m_waiting > 0)
        return;
    if (m_failed.isEmpty()) {
        accept();
        return;
    }
    // Those that failed stay marked as changed. The others go as the collector tells of them.
    for (const Row &row : m_rows) {
        if (row.field && keyOf(*row.field) == m_failed.first().first) {
            m_search->clear();
            select(*row.field);
            break;
        }
    }
    say(tr("%n pill(s) could not be saved. %1", "", int(m_failed.size()))
            .arg(m_failed.first().second));
    update();
}

// The dashboard went on to another collector, which has looks of its own.
void PillsDialog::startOver()
{
    m_collector = collectorOf(m_data);
    const bool hadDrafts = !m_drafts.isEmpty();
    m_drafts.clear();
    m_waiting = 0;
    ++m_round;
    showLooks();
    if (hadDrafts)
        say(tr("The dashboard shows another collector now. What you changed was not saved."));
}

void PillsDialog::say(const QString &text)
{
    m_problem->setText(text);
    m_problem->setVisible(!text.isEmpty());
    dialogs::fit(this);
}

} // namespace highraven
