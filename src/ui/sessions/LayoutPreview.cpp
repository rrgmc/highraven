#include "ui/sessions/LayoutPreview.h"

#include "mirante/look/Card.h"
#include "protocol/Account.h"
#include "ui/data/SessionContext.h"
#include "ui/data/SessionListModel.h"
#include "ui/rows/RowListView.h"
#include "ui/rows/SessionDelegate.h"
#include "ui/rows/SessionLines.h"
#include "ui/sessions/PreviewSessions.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QRadioButton>
#include <QScrollArea>
#include <QUrl>
#include <QVBoxLayout>

#include <optional>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kNarrow = 480; // enough for every number beside the pills

} // namespace

// The time is that of its making, so that the ages stay as they are.
class LayoutPreview::Context : public SessionContext
{
public:
    Context(PillLooks looks, QObject *parent) : SessionContext(parent), m_looks(std::move(looks)) {}

    Time asOf() const override { return m_now; }
    bool isLive() const override { return true; }
    const PillLooks &looks() const override { return m_looks; }
    const AttentionChoices &attention() const override { return m_attention; }
    const GroupColors &groupColors() const override { return m_colors; }
    const Notice *noticeOf(const QString & /*session*/) const override { return nullptr; }

private:
    const Time m_now = currentTime();
    const PillLooks m_looks;
    const AttentionChoices m_attention; // no preview has a level
    const GroupColors m_colors;
};

// In one list without groups, whose names would hide their pills. The newest session first, and not
// the last active one, which has a highlight only where its place does not tell it.
class LayoutPreview::Model : public SessionRowModel
{
public:
    Model(Time now, const RowsLook &rows, QObject *parent) : SessionRowModel(parent), m_now(now)
    {
        m_rowsLook = rows;
        m_settings.group.clear();
        m_settings.order = SessionOrder::Start;
        for (const SessionPointer &known : previewSessions(now))
            m_sessions.insert(known->session.id, known);
        fill();
    }

    void setLook(const SessionLook &look)
    {
        if (look == m_look)
            return;
        m_look = look;
        fill();
        emit lookChanged();
    }

private:
    void fill()
    {
        SessionRows built = rowsOf(m_sessions, {}, m_settings, {}, m_now);
        takeFields(built, m_look, m_settings.group, m_accounts);
        setRows(std::move(built.rows));
    }

    const Time m_now;
    // Two, as of one alone there is no pill, and its choice would seem to do nothing.
    const QList<Account> m_accounts{{.id = u"1"_s, .agent = {}, .name = u"1"_s, .places = {}},
                                    {.id = u"2"_s, .agent = {}, .name = u"2"_s, .places = {}}};
    QHash<QString, SessionPointer> m_sessions;
};

namespace
{

// The pull requests are invented too, so none of them opens.
class PreviewDelegate : public SessionDelegate
{
public:
    using SessionDelegate::SessionDelegate;

    RowDrawing arrange(const QModelIndex &index, int width, int viewWidth,
                       const RowStyle &style) const override
    {
        RowDrawing drawing = SessionDelegate::arrange(index, width, viewWidth, style);
        for (RowPart &part : drawing.parts)
            part.link.clear();
        return drawing;
    }

protected:
    // Its time stands still, and its sessions were last active minutes ago.
    bool fadesHighlight() const override { return false; }
};

} // namespace

LayoutPreview::LayoutPreview(const PillLooks &looks, const RowsLook &rows, QWidget *parent)
    : QWidget(parent),
      m_context(new Context(looks, this)),
      m_model(new Model(m_context->asOf(), rows, this))
{
    setObjectName(u"layoutPreview"_s);
    m_list = new RowListView(m_model, new PreviewDelegate(*m_model, *m_context, this), this);
    m_list->setObjectName(u"previewList"_s);
    m_list->setAccessibleName(tr("Preview"));
    m_list->setAccessibleDescription(
        tr("Invented sessions, as a list with this layout shows them"));
    m_list->setSelectionMode(QAbstractItemView::NoSelection);
    m_list->setContextMenuPolicy(Qt::PreventContextMenu);
    m_list->setFrameShape(QFrame::StyledPanel);
    // One row can make the columns of all wider.
    connect(m_model, &RowModel::updated, m_list, [this] { m_list->viewport()->update(); });
    connect(m_model, &SessionRowModel::lookChanged, m_list, &RowListView::placeAgain);

    // Where the window has less room than the wide form needs, it scrolls sideways.
    auto *scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    scroll->setFocusPolicy(Qt::NoFocus);
    scroll->setWidget(m_list);

    m_wide = new QRadioButton(tr("Wide"), this);
    m_wide->setObjectName(u"previewWide"_s);
    auto *narrow = new QRadioButton(tr("Narrow"), this);
    narrow->setObjectName(u"previewNarrow"_s);
    narrow->setToolTip(tr("As in a narrower panel"));
    m_wide->setChecked(true);
    connect(m_wide, &QRadioButton::toggled, this, &LayoutPreview::placeList);

    auto *head = new QHBoxLayout;
    head->addWidget(mirante::Card::makeHeading(tr("Preview"), this));
    head->addStretch(1);
    head->addWidget(m_wide);
    head->addWidget(narrow);
    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);
    column->addLayout(head);
    column->addWidget(scroll, 1);
    placeList();
}

void LayoutPreview::setLook(const SessionLook &look)
{
    m_model->setLook(look);
    placeList();
}

int LayoutPreview::wideFrom(const SessionLook &look)
{
    const std::optional<int> column = sessionlines::progressColumnFrom(look);
    if (!column)
        return SessionDelegate::kWideFrom;
    // The pill of the account shows here, which a list has only with several.
    using Field = SessionLook::Field;
    const int account = look.isTitleBelow()           ? 0
                        : look.account == Field::Name ? 100
                        : look.account == Field::Icon ? 40
                                                      : 0;
    return *column + account;
}

void LayoutPreview::placeList()
{
    const bool isWide = m_wide->isChecked();
    m_wide->setToolTip(
        tr("As in a panel that is at least %1 pixels wide").arg(wideFrom(m_model->look())));
    m_list->setMinimumWidth(isWide ? wideFrom(m_model->look()) : kNarrow);
    m_list->setMaximumWidth(isWide ? QWIDGETSIZE_MAX : kNarrow);
}

} // namespace highraven
