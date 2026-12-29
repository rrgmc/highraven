#include "ui/QuickFilters.h"

#include "dialogs/AppStyle.h"
#include "dialogs/PlainText.h"
#include "platform/gui/Desktop.h"
#include "ui/data/CollectorData.h"
#include "ui/data/PanelSettings.h"
#include "ui/data/Texts.h"
#include "ui/sessions/FilterForm.h"
#include "ui/style/Icons.h"
#include "ui/style/PopupFrame.h"

#include <QHBoxLayout>
#include <QHideEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPointer>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollArea>
#include <QShowEvent>
#include <QStyle>
#include <QStyleOptionToolButton>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kSpacing = 4;
constexpr int kIcon = 16;
constexpr int kWidestText = 150;
constexpr QSize kPopup{380, 420}; // at most this high

// A field of the filter that has a button.
struct QuickField {
    SessionFilter::Field SessionFilter::*member;
    QString id; // as it is saved
    QString name;
    icons::Icon icon;
    // For a field of one value: a click goes on from "any" to "only this" to "not this", with no
    // list to open.
    QString onlyValue = {};
    QString hint = {}; // what it means, for the tooltip
};

QuickField fieldOf(GroupLevel level, icons::Icon icon)
{
    return {filterFieldOf(level), toText(level), nameOf(level), icon};
}

// The values of one field. Each click counts at once.
class QuickFilterPopup : public PopupFrame
{
public:
    QuickFilterPopup(CollectorData &data, const QuickField &field, QToolButton *button)
        : PopupFrame(button), m_button(button)
    {
        setObjectName(u"quickFilterPopup"_s);
        setWindowTitle(field.name);
        setAttribute(Qt::WA_DeleteOnClose);
        auto *content = new QWidget;
        auto *column = new QVBoxLayout(content);
        column->setContentsMargins(10, 10, 10, 10);
        auto *hint = new QLabel(QuickFilters::tr("Click a value to show only its sessions. Click "
                                                 "it again to leave them out."),
                                content);
        hint->setWordWrap(true);
        hint->setForegroundRole(QPalette::PlaceholderText);
        column->addWidget(hint);
        auto *form = new FilterForm(data, data.quickFilter(), field.member, content);
        connect(form, &FilterForm::changed, this,
                [&data, form] { data.setQuickFilter(form->filter()); });
        column->addWidget(form);
        column->addStretch(1);

        auto *scroll = new QScrollArea(this);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setWidget(content);
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(1, 1, 1, 1); // the edge
        layout->addWidget(scroll);

        const QSize room = button->screen()->availableGeometry().size();
        const int width = std::min(kPopup.width(), room.width());
        // The width of the scroll bar too: with it the values need more lines.
        const int height = column->totalHeightForWidth(width - 2) + 2;
        resize(width, std::min({height, kPopup.height(), room.height()}));
        placeUnder(button);
    }

protected:
    void showEvent(QShowEvent *event) override
    {
        m_button->setDown(true);
        PopupFrame::showEvent(event);
    }

    void hideEvent(QHideEvent *event) override
    {
        m_button->setDown(false);
        PopupFrame::hideEvent(event);
    }

    // A click on the button closes it. Without this the same click would open it again.
    void mousePressEvent(QMouseEvent *event) override
    {
        const QPoint at = m_button->mapFromGlobal(event->globalPosition().toPoint());
        setAttribute(Qt::WA_NoMouseReplay, m_button->rect().contains(at));
        PopupFrame::mousePressEvent(event);
    }

private:
    QToolButton *m_button;
};

} // namespace

// One field: its name, or the values that are chosen.
class QuickFilterButton : public QToolButton
{
public:
    QuickFilterButton(CollectorData &data, QuickField field, ToolBarLook look, QWidget *parent)
        : QToolButton(parent), m_data(data), m_field(std::move(field))
    {
        setObjectName(u"quickFilter-"_s + m_field.id);
        setIcon(icons::icon(m_field.icon));
        setIconSize(QSize(kIcon, kIcon));
        setAutoRaise(true);
        if (look == ToolBarLook::Names)
            AppStyle::setRaised(this);
        setFocusPolicy(Qt::TabFocus);
        connect(this, &QToolButton::clicked, this, [this] {
            if (!m_field.onlyValue.isEmpty()) {
                chooseNext();
                return;
            }
            if (!m_popup)
                m_popup = new QuickFilterPopup(m_data, m_field, this);
            m_popup->show();
        });
        showChosen();
    }

    bool isChosen() const { return !(m_data.quickFilter().*m_field.member).isEmpty(); }

    void showChosen()
    {
        SessionFilter alone;
        alone.*m_field.member = m_data.quickFilter().*m_field.member;
        const QString &name = m_field.name;
        const QString chosen = texts::filter(alone, m_data.attention());
        const QString shown = isChosen() ? chosen : name;
        // A name can have an "&", which is no key here.
        setText(
            fontMetrics().elidedText(shown, Qt::ElideRight, kWidestText).replace(u'&', "&&"_L1));
        setAccessibleName(isChosen() ? QuickFilters::tr("Quick filter, %1: %2").arg(name, chosen)
                                     : QuickFilters::tr("Quick filter, %1").arg(name));
        const QString whole = texts::filter(alone, m_data.attention(), texts::ProjectNames::Full);
        QString tip = isChosen() ? QuickFilters::tr("%1: %2").arg(name, whole) : name;
        if (!m_field.hint.isEmpty())
            tip += u'\n' + m_field.hint;
        setToolTip(dialogs::plainToolTip(tip));
        update();
    }

    int widthWith(bool hasName) const
    {
        QStyleOptionToolButton option;
        initStyleOption(&option);
        return AppStyle::toolButtonWidth(*this, option, hasName);
    }
    void showName(bool isShown)
    {
        setToolButtonStyle(isShown ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
    }

    QSize sizeHint() const override
    {
        return {widthWith(toolButtonStyle() == Qt::ToolButtonTextBesideIcon),
                QToolButton::sizeHint().height()};
    }

protected:
    void initStyleOption(QStyleOptionToolButton *option) const override
    {
        QToolButton::initStyleOption(option);
        if (m_field.onlyValue.isEmpty())
            option->features |= QStyleOptionToolButton::HasMenu; // the arrow
        if (isChosen())
            option->state |= QStyle::State_On;
    }

    // With its window, such as when that goes to the tray.
    void hideEvent(QHideEvent *event) override
    {
        if (m_popup)
            m_popup->close();
        QToolButton::hideEvent(event);
    }

private:
    void chooseNext()
    {
        SessionFilter filter = m_data.quickFilter();
        SessionFilter::Field &field = filter.*m_field.member;
        const QStringList one{m_field.onlyValue};
        if (field.isEmpty())
            field.include = one;
        else if (field.exclude.isEmpty())
            field = {{}, one};
        else
            field = {};
        m_data.setQuickFilter(filter);
    }

    CollectorData &m_data;
    const QuickField m_field;
    QPointer<QuickFilterPopup> m_popup;
};

ToolBarLook systemToolBarLook()
{
    return desktop::macLook() ? ToolBarLook::IconsOnly : ToolBarLook::Names;
}

QuickFilters::QuickFilters(CollectorData &data, ToolBarLook look, QWidget *parent)
    : QWidget(parent), m_data(data), m_look(look)
{
    setObjectName(u"quickFilters"_s);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(kSpacing);
    const auto add = [&](const QuickField &field) {
        auto *button = new QuickFilterButton(data, field, look, this);
        row->addWidget(button);
        m_buttons.append(button);
        return button;
    };
    add(fieldOf(GroupLevel::Project, icons::Icon::Project));
    add(fieldOf(GroupLevel::Machine, icons::Icon::Machine));
    add(fieldOf(GroupLevel::Account, icons::Icon::Account));
    add(fieldOf(GroupLevel::Category, icons::Icon::Category));
    add(fieldOf(GroupLevel::Status, icons::Icon::Status));
    add({&SessionFilter::active, u"active"_s, texts::activeNow(), icons::Icon::ActiveNow,
         QString::fromLatin1(kActiveNow),
         tr("It works on a turn, a subagent runs, or its task in the background was heard of in "
            "the last 10 minutes.\nClick to show only these. Click again to leave them out.")});
    m_marks = add({&SessionFilter::switches, u"switches"_s, tr("Marked as"), icons::Icon::Marks});
    m_agents = add(fieldOf(GroupLevel::Agent, icons::Icon::Agent));
    m_clear = new QToolButton(this);
    m_clear->setObjectName(u"clearQuickFilters"_s);
    m_clear->setIcon(icons::icon(icons::Icon::FilterClear));
    m_clear->setIconSize(QSize(kIcon, kIcon));
    m_clear->setAutoRaise(true);
    if (look == ToolBarLook::Names)
        AppStyle::setRaised(m_clear);
    m_clear->setFocusPolicy(Qt::TabFocus);
    m_clear->setToolTip(tr("Clear Quick Filters"));
    m_clear->setAccessibleName(m_clear->toolTip());
    row->addWidget(m_clear);
    row->addStretch(1);

    connect(m_clear, &QToolButton::clicked, this, [this] { m_data.setQuickFilter({}); });
    connect(&data, &CollectorData::quickFilterChanged, this, &QuickFilters::showChosen);
    connect(&data, &CollectorData::attentionChanged, this, &QuickFilters::showChosen);
    connect(&data, &CollectorData::reloaded, this, &QuickFilters::showOffered);
    connect(&data, &CollectorData::sessionsChanged, this, &QuickFilters::showOffered);
    showChosen();
}

void QuickFilters::showChosen()
{
    for (QuickFilterButton *button : std::as_const(m_buttons))
        button->showChosen();
    m_clear->setEnabled(!m_data.quickFilter().isEmpty()); // in its place, so that nothing moves
    showOffered();
    updateGeometry();
    fit();
}

void QuickFilters::showOffered()
{
    const auto &sessions = m_data.sessions();
    const bool areSeveral =
        !sessions.isEmpty() &&
        std::ranges::any_of(
            sessions, [first = (*sessions.begin())->session.agent](const SessionPointer &known) {
                return known->session.agent != first;
            });
    bool isSame = true;
    const auto offer = [&isSame](QuickFilterButton *button, bool isOfUse) {
        const bool isShown = isOfUse || button->isChosen();
        if (isShown == !button->isHidden())
            return;
        button->setVisible(isShown);
        isSame = false;
    };
    offer(m_marks, !m_data.attention().switches.isEmpty());
    offer(m_agents, areSeveral);
    if (isSame)
        return;
    updateGeometry();
    fit();
}

int QuickFilters::widthWith(Names names) const
{
    int width = m_clear->sizeHint().width() + kSpacing;
    for (const QuickFilterButton *button : m_buttons) {
        if (!button->isHidden())
            width += kSpacing + button->widthWith(names == Names::All ||
                                                  (names == Names::Chosen && button->isChosen()));
    }
    return width;
}

// Where icons go alone, what is chosen must be seen.
QSize QuickFilters::sizeHint() const
{
    return {widthWith(m_look == ToolBarLook::IconsOnly ? Names::Chosen : Names::All),
            m_clear->sizeHint().height()};
}

QSize QuickFilters::minimumSizeHint() const
{
    return {widthWith(Names::None), m_clear->sizeHint().height()};
}

void QuickFilters::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    fit();
}

void QuickFilters::fit()
{
    Names names = Names::None;
    if (m_look == ToolBarLook::Names && width() >= widthWith(Names::All))
        names = Names::All;
    else if (width() >= widthWith(Names::Chosen))
        names = Names::Chosen;
    for (QuickFilterButton *button : std::as_const(m_buttons))
        button->showName(names == Names::All || (names == Names::Chosen && button->isChosen()));
}

} // namespace highraven
